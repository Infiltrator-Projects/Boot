/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common_v2_core.h"


/* memory */
#define PAGE ((size_t)4096)
#define MASK (BOOT_V2_MEM_RP|BOOT_V2_MEM_RO|BOOT_V2_MEM_XP)

static int authenticate(void *ctx,const void *p,size_t n)
{
    BootV2Memory *m=ctx;
    if(!m || m->allocated || m->quarantined || !p || !n) return -1;
    return m->authenticate(m->trust_context,p,n);
}
static int contains(const BootV2Memory *m,uintptr_t p,size_t n)
{
    return m && m->allocated && n && !(p%PAGE) && !(n%PAGE) &&
        p>=m->base && p-m->base<=m->bytes && n<=m->bytes-(p-m->base);
}
/* Transition through NX before allowing writes or changing read protection.
 * RX is granted only after RO is set. No transition grants W+X, and final
 * permissions are read back from the backend, not inferred from set success. */
static int apply(BootV2Memory *m,uintptr_t p,size_t n,unsigned want)
{
    BootV2MemoryBackend *b=&m->backend;
    unsigned actual=0;
    if(b->set(b->context,p,n,BOOT_V2_MEM_XP)) return -1;
    if(want&BOOT_V2_MEM_RO) {
        if(b->set(b->context,p,n,BOOT_V2_MEM_RO)) return -1;
    }
    if(!(want&BOOT_V2_MEM_RP)) {
        if(b->clear(b->context,p,n,BOOT_V2_MEM_RP)) return -1;
    }
    if(!(want&BOOT_V2_MEM_RO)) {
        if(b->clear(b->context,p,n,BOOT_V2_MEM_RO)) return -1;
    }
    if(want&BOOT_V2_MEM_RP) {
        if(b->set(b->context,p,n,BOOT_V2_MEM_RP)) return -1;
    }
    if(!(want&BOOT_V2_MEM_XP)) {
        if(b->clear(b->context,p,n,BOOT_V2_MEM_XP)) return -1;
    }
    if(b->get(b->context,p,n,&actual) || (actual&MASK)!=want) return -1;
    return 0;
}
static void release(void *ctx,void *p,size_t n)
{
    BootV2Memory *m=ctx;
    if(!m || !m->allocated || (uintptr_t)p!=m->base || n!=m->bytes) return;
    /* Firmware may clear freed pages. Restore RW/NX before releasing them.
     * If this cannot be proved, quarantine the reservation rather than hand
     * inaccessible memory to firmware or accidentally reuse a live mapping. */
    if(apply(m,m->base,m->bytes,BOOT_V2_MEM_XP) ||
       m->backend.free(m->backend.context,m->base,m->bytes)) {
        m->quarantined=1; return;
    }
    m->base=0; m->bytes=0; m->allocated=0; m->quarantined=0;
}
static void *reserve(void *ctx,size_t n)
{
    BootV2Memory *m=ctx; uintptr_t p=0;
    if(!m || m->allocated || m->quarantined || !n || n%PAGE || n>m->maximum_bytes ||
       m->backend.allocate(m->backend.context,n,&p)) return NULL;
    m->base=p; m->bytes=n; m->allocated=1;
    if(!p || p%PAGE || p>UINTPTR_MAX-n) {
        /* This violates the backend allocation contract; do not apply page
         * permissions to an invalid range. Return it through the allocator. */
        if(m->backend.free(m->backend.context,p,n)) m->quarantined=1;
        else { m->base=0; m->bytes=0; m->allocated=0; }
        return NULL;
    }
    if(apply(m,p,n,BOOT_V2_MEM_XP)) { release(m,(void *)p,n); return NULL; }
    return (void *)p;
}
static int protect(void *ctx,void *p,size_t n,unsigned flags)
{
    BootV2Memory *m=ctx; unsigned want;
    if(!contains(m,(uintptr_t)p,n) || m->quarantined) return -1;
    switch(flags) {
    case 0: want=MASK; break;
    case BOOT_V2_ELF_R: want=BOOT_V2_MEM_RO|BOOT_V2_MEM_XP; break;
    case BOOT_V2_ELF_R|BOOT_V2_ELF_W: want=BOOT_V2_MEM_XP; break;
    case BOOT_V2_ELF_R|BOOT_V2_ELF_X: want=BOOT_V2_MEM_RO; break;
    default: return -1;
    }
    return apply(m,(uintptr_t)p,n,want);
}
int boot_v2_memory_host(BootV2Memory *m,const BootV2MemoryBackend *b,void *trust,
                        int (*auth)(void *,const void *,size_t),BootV2ElfHost *out)
{
    if(!m || m->allocated || m->quarantined || !b || !b->allocate || !b->free ||
       !b->set || !b->clear || !b->get || !auth || !out) return -1;
    m->backend=*b; m->trust_context=trust; m->authenticate=auth;
    m->maximum_bytes=SIZE_MAX;
    *out=(BootV2ElfHost){m,authenticate,reserve,protect,release};
    return 0;
}

/* storage */
static int power2(uint32_t n) { return n && !(n & (n - 1)); }
/* Read-only Disk I/O needs logical alignment, not physical alignment.
 * A zero or unusable ratio means only the logical granularity is known. */
uint32_t boot_v2_read_granularity(uint32_t logical,uint32_t ratio)
{
    if(logical<512||logical>65536||!power2(logical))return 0;
    if(!ratio||!power2(ratio)||ratio>65536U/logical)return logical;
    return logical*ratio;
}
static int valid_geometry(const BootV2Geometry *g)
{
    return g->present == 1 && g->read_only <= 1 &&
        g->logical_bytes >= 512 && g->logical_bytes <= 65536 && power2(g->logical_bytes) &&
        g->physical_bytes >= g->logical_bytes && g->physical_bytes <= 65536 &&
        power2(g->physical_bytes) && !(g->physical_bytes % g->logical_bytes) &&
        g->last_block < UINT64_MAX / g->logical_bytes;
}
static int same_geometry(const BootV2Geometry *a, const BootV2Geometry *b)
{
    return a->media_id==b->media_id && a->last_block==b->last_block &&
        a->logical_bytes==b->logical_bytes && a->physical_bytes==b->physical_bytes &&
        a->read_only==b->read_only && a->present==b->present;
}
int boot_v2_storage_init(BootV2Storage *s, const BootV2Backend *b, uint32_t max, int write)
{
    BootV2Geometry g={0};
    if (!s || s->active || s->allocations || !b || !b->geometry || !b->read || !b->allocate || !b->release ||
        b->geometry(b->context,&g) || !valid_geometry(&g) || max<g.logical_bytes) return -1;
    if (write && (g.read_only || !b->write || !b->flush || !b->check_write_lease ||
        b->check_write_lease(b->context,g.media_id))) return -1;
    s->backend=*b; s->geometry=g;
    s->volume_bytes=(g.last_block+1)*g.logical_bytes;
    s->maximum_transfer=max-max%g.logical_bytes;
    s->writable=!!write; s->stale=0; s->active=1;
    return 0;
}
void boot_v2_storage_close(BootV2Storage *s)
{
    /* Allocation release remains available for late cleanup, but no storage
     * or new allocations are permitted after the volume's lifetime ends. */
    if (s) { s->active=0; s->writable=0; }
}
static int live(BootV2Storage *s, int write)
{
    BootV2Geometry now={0};
    if (!s || !s->active || s->stale) return 0;
    if (s->backend.geometry(s->backend.context,&now) || !valid_geometry(&now) ||
        !same_geometry(&s->geometry,&now)) {
        /* Once the mounted media identity is lost, never silently resume
         * the old filesystem session even if an identifier is reused. */
        s->stale=1; return 0;
    }
    return !write || (s->writable && !now.read_only &&
        !s->backend.check_write_lease(s->backend.context,now.media_id));
}
static int range(const BootV2Storage *s, uint64_t off, const void *p, uint32_t n)
{
    return (!n || p) && off<=s->volume_bytes && n<=s->volume_bytes-off &&
        n<=s->maximum_transfer && !(off%s->geometry.logical_bytes) && !(n%s->geometry.logical_bytes);
}
int boot_v2_storage_read(void *ctx, uint64_t off, void *p, uint32_t n)
{
    BootV2Storage *s=ctx;
    if (!live(s,0) || !range(s,off,p,n)) return -1;
    return n ? s->backend.read(s->backend.context,s->geometry.media_id,off,p,n) : 0;
}
int boot_v2_storage_write(void *ctx, uint64_t off, const void *p, uint32_t n)
{
    BootV2Storage *s=ctx;
    if (!live(s,1) || !range(s,off,p,n)) return -1;
    return n ? s->backend.write(s->backend.context,s->geometry.media_id,off,p,n) : 0;
}
int boot_v2_storage_flush(void *ctx)
{
    BootV2Storage *s=ctx;
    return live(s,1) ? s->backend.flush(s->backend.context,s->geometry.media_id) : -1;
}
void *boot_v2_storage_allocate(void *ctx, size_t n)
{
    BootV2Storage *s=ctx;
    void *p;
    if (!s || !s->active || s->stale || !n || s->allocations==SIZE_MAX) return NULL;
    p=s->backend.allocate(s->backend.context,n);
    if (p) ++s->allocations;
    return p;
}
void boot_v2_storage_release(void *ctx, void *p)
{
    BootV2Storage *s=ctx;
    if (s && s->backend.release && p && s->allocations) {
        s->backend.release(s->backend.context,p); --s->allocations;
    }
}
