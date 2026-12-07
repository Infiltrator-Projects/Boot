/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common_v2_core.h"
#include <elf.h>

/* elf */
/* Bound memory consumption and complexity before allocating firmware pages.
 * This initial profile supports position-independent, dependency-free ELF
 * with RELA relative relocations. TLS, constructors, imported symbols and
 * unsupported dynamic features fail closed rather than being emulated. */
#define PAGE UINT64_C(4096)
#define LIMIT (UINT64_C(64) * 1024 * 1024)
#define ENTRY "infiltrator_filesystem_api_v2"
#define ROUND(x) (((x) + PAGE - 1) & ~(PAGE - 1))

static int span(uint64_t off, uint64_t len, uint64_t total)
{ return off <= total && len <= total - off; }
static void copy(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst; const unsigned char *s = src;
    while (n--) *d++ = *s++;
}
static void zero(void *dst, size_t n)
{ unsigned char *d = dst; while (n--) *d++ = 0; }
static int nameeq(const char *p, size_t n, const char *s)
{
    while (n && *s && *p == *s) { ++p; ++s; --n; }
    return n && !*p && !*s;
}
static Elf64_Phdr ph(const unsigned char *f, const Elf64_Ehdr *e, unsigned i)
{ Elf64_Phdr p; copy(&p, f + e->e_phoff + i * sizeof(p), sizeof(p)); return p; }
static Elf64_Shdr sh(const unsigned char *f, const Elf64_Ehdr *e, unsigned i)
{ Elf64_Shdr s; copy(&s, f + e->e_shoff + i * sizeof(s), sizeof(s)); return s; }

/* A virtual range must lie wholly within one real PT_LOAD, not a hole or
 * page padding. For file-backed data, verify the exact file correspondence. */
static int region(const unsigned char *f, const Elf64_Ehdr *e, uint64_t va,
                  uint64_t n, unsigned flags, int backed, uint64_t off)
{
    unsigned i;
    for (i=0; i<e->e_phnum; ++i) {
        Elf64_Phdr p=ph(f,e,i);
        if (p.p_type != PT_LOAD || (p.p_flags & flags) != flags || va < p.p_vaddr)
            continue;
        if (span(va-p.p_vaddr,n,backed?p.p_filesz:p.p_memsz) &&
            (!backed || off == p.p_offset+va-p.p_vaddr)) return 1;
    }
    return 0;
}

/* GNU ld may round the RELRO memory span to the end of the last page,
 * although the owning PT_LOAD ends a few bytes earlier. Only file-backed
 * RELRO bytes must lie in the actual segment. The rounded protection may
 * include its own page padding but never another segment or an unmapped page. */
static int valid_relro(const unsigned char *f,const Elf64_Ehdr *e,
                       const Elf64_Phdr *relro,uint64_t end)
{
    unsigned i;
    if(!relro->p_memsz || relro->p_filesz>relro->p_memsz ||
       !span(relro->p_vaddr,relro->p_memsz,end) ||
       (relro->p_vaddr+relro->p_memsz)%PAGE) return 0;
    for(i=0;i<e->e_phnum;++i) {
        Elf64_Phdr p=ph(f,e,i);
        if(p.p_type!=PT_LOAD || !(p.p_flags&PF_W) || (p.p_flags&PF_X) ||
           relro->p_vaddr<p.p_vaddr || relro->p_vaddr-p.p_vaddr>=p.p_memsz ||
           !span(relro->p_vaddr-p.p_vaddr,relro->p_filesz,p.p_filesz) ||
           relro->p_offset!=p.p_offset+relro->p_vaddr-p.p_vaddr ||
           relro->p_vaddr+relro->p_memsz>ROUND(p.p_vaddr+p.p_memsz)) continue;
        return 1;
    }
    return 0;
}

int boot_v2_elf_contains(const BootV2ElfImage *image, uintptr_t ptr, size_t bytes,
                         unsigned required, unsigned forbidden)
{
    uintptr_t base;
    size_t offset;
    unsigned i;
    if (!image || !image->base || !image->entry || !bytes ||
        !image->region_count || image->region_count>BOOT_V2_ELF_MAX_SEGMENTS ||
        (required|forbidden)&~7u || required&forbidden) return 0;
    base=(uintptr_t)image->base;
    if (ptr<base || !span(ptr-base,bytes,image->bytes)) return 0;
    offset=ptr-base;
    for(i=0;i<image->region_count;++i) {
        const BootV2ElfRegion *r=&image->regions[i];
        unsigned flags=r->flags;
        if(offset<r->offset || !span(offset-r->offset,bytes,r->bytes)) continue;
        if((required&BOOT_V2_ELF_X) && !span(offset-r->offset,bytes,r->file_bytes)) return 0;
        if(image->relro_end>image->relro_start && offset<image->relro_end &&
           image->relro_start<offset+bytes) {
            /* Reject spans across the permission boundary; callers can
             * query individual ranges without guessing their access. */
            if(offset<image->relro_start || offset+bytes>image->relro_end) return 0;
            flags=BOOT_V2_ELF_R;
        }
        return (flags&required)==required && !(flags&forbidden);
    }
    return 0;
}

void boot_v2_elf_unload(const BootV2ElfHost *h, BootV2ElfImage *out)
{
    if (!out) return;
    if (out->base && h && h->release) h->release(h->context,out->base,out->bytes);
    zero(out,sizeof(*out));
}

/* Parsed metadata stays separate from the mapped image. Validation phases
 * do not allocate pages or mutate the caller's output. */
typedef struct {
    Elf64_Phdr dynamic, relro;
    uint64_t end;
} ElfLayout;

typedef struct {
    uint64_t rela, relasz, symtab, strtab, strsz;
} ElfDynamic;

static int validate_header(const unsigned char *f, size_t n, Elf64_Ehdr *header)
{
    Elf64_Ehdr e;
    copy(&e,f,sizeof(e));
    if (e.e_ident[0]!=ELFMAG0 || e.e_ident[1]!=ELFMAG1 ||
        e.e_ident[2]!=ELFMAG2 || e.e_ident[3]!=ELFMAG3 ||
        e.e_ident[EI_CLASS]!=ELFCLASS64 || e.e_ident[EI_DATA]!=ELFDATA2LSB ||
        e.e_ident[EI_VERSION]!=EV_CURRENT || e.e_version!=EV_CURRENT ||
        e.e_type!=ET_DYN || e.e_machine!=EM_X86_64 || e.e_ehsize!=sizeof(e) ||
        e.e_phentsize!=sizeof(Elf64_Phdr) || !e.e_phnum || e.e_phnum>BOOT_V2_ELF_MAX_SEGMENTS ||
        e.e_shentsize!=sizeof(Elf64_Shdr) || !e.e_shnum || e.e_shnum>4096 ||
        !span(e.e_phoff,(uint64_t)e.e_phnum*sizeof(Elf64_Phdr),n) ||
        !span(e.e_shoff,(uint64_t)e.e_shnum*sizeof(Elf64_Shdr),n)) return -1;
    *header=e;
    return 0;
}

/* Validate every segment and establish the size of the page reservation. */
static int inspect_segments(const unsigned char *f, size_t n,
                            const Elf64_Ehdr *header, ElfLayout *layout)
{
    const Elf64_Ehdr e=*header;
    Elf64_Phdr dyn={0}, relro={0};
    uint64_t end=0, i, j;
    unsigned loads=0;
    for (i=0;i<e.e_phnum;++i) {
        Elf64_Phdr p=ph(f,&e,i);
        if (!span(p.p_offset,p.p_filesz,n)) return -1;
        switch (p.p_type) {
        case PT_LOAD:
            if (!p.p_memsz || p.p_filesz>p.p_memsz || !span(p.p_vaddr,p.p_memsz,LIMIT) ||
                p.p_align!=PAGE || (p.p_vaddr%PAGE)!=(p.p_offset%PAGE) ||
                (p.p_flags & ~(PF_R|PF_W|PF_X)) || !(p.p_flags&PF_R) ||
                (p.p_flags&(PF_W|PF_X))==(PF_W|PF_X)) return -1;
            for(j=0;j<i;++j) {
                Elf64_Phdr q=ph(f,&e,j);
                if(q.p_type==PT_LOAD && (p.p_vaddr&~(PAGE-1))<ROUND(q.p_vaddr+q.p_memsz) &&
                   (q.p_vaddr&~(PAGE-1))<ROUND(p.p_vaddr+p.p_memsz)) return -1;
            }
            if(ROUND(p.p_vaddr+p.p_memsz)>end) end=ROUND(p.p_vaddr+p.p_memsz);
            ++loads; break;
        case PT_DYNAMIC: if(dyn.p_type) return -1; dyn=p; break;
        case PT_GNU_RELRO: if(relro.p_type) return -1; relro=p; break;
        case PT_GNU_STACK: if(p.p_flags&PF_X) return -1; break;
        case PT_NULL: case PT_PHDR: case PT_NOTE: case PT_GNU_EH_FRAME: break;
        default: return -1;
        }
    }
    if(!loads || !dyn.p_filesz || dyn.p_filesz%sizeof(Elf64_Dyn) ||
       !region(f,&e,dyn.p_vaddr,dyn.p_filesz,PF_R,1,dyn.p_offset)) return -1;
    if(relro.p_type && !valid_relro(f,&e,&relro,end)) return -1;
    *layout=(ElfLayout){.dynamic=dyn,.relro=relro,.end=end};
    return 0;
}

/* Parse only dynamic features provided by the restricted firmware profile. */
static int inspect_dynamic(const unsigned char *f, const Elf64_Ehdr *header,
                           const ElfLayout *layout, ElfDynamic *dynamic)
{
    const Elf64_Ehdr e=*header;
    const Elf64_Phdr dyn=layout->dynamic;
    uint64_t rela=0, relasz=0, relaent=0, symtab=0, strtab=0, strsz=0, syment=0;
    uint64_t i, seen=0;
    int terminated=0;
    /* Dynamic tags are an allowlist, not a best-effort Linux linker. */
    for(i=0;i<dyn.p_filesz;i+=sizeof(Elf64_Dyn)) {
        Elf64_Dyn d; unsigned bit=0; uint64_t *slot=0;
        copy(&d,f+dyn.p_offset+i,sizeof(d));
        if(d.d_tag==DT_NULL) { terminated=1; break; }
        switch(d.d_tag) {
        case DT_RELA: bit=1; slot=&rela; break;
        case DT_RELASZ: bit=2; slot=&relasz; break;
        case DT_RELAENT: bit=3; slot=&relaent; break;
        case DT_SYMTAB: bit=4; slot=&symtab; break;
        case DT_STRTAB: bit=5; slot=&strtab; break;
        case DT_STRSZ: bit=6; slot=&strsz; break;
        case DT_SYMENT: bit=7; slot=&syment; break;
        case DT_HASH: case DT_GNU_HASH: case DT_RELACOUNT: case DT_SYMBOLIC:
        case DT_BIND_NOW: break;
        case DT_FLAGS: if(d.d_un.d_val & ~(uint64_t)(DF_SYMBOLIC|DF_BIND_NOW)) return -1; break;
        case DT_FLAGS_1: if(d.d_un.d_val & ~(uint64_t)DF_1_NOW) return -1; break;
        default: return -1;
        }
        if(slot) { if(seen&(UINT64_C(1)<<bit)) return -1; seen|=UINT64_C(1)<<bit; *slot=d.d_un.d_val; }
    }
    if(!terminated || (seen&0xf0)!=0xf0 || !strsz || syment!=sizeof(Elf64_Sym) ||
       ((seen&14)!=0 && ((seen&14)!=14 || relaent!=sizeof(Elf64_Rela) ||
        relasz%sizeof(Elf64_Rela) || !region(f,&e,rela,relasz,PF_R,0,0)))) return -1;
    *dynamic=(ElfDynamic){.rela=rela,.relasz=relasz,.symtab=symtab,
                         .strtab=strtab,.strsz=strsz};
    return 0;
}

/* Resolve exactly one exported Common V2 entry against file-backed code. */
static int resolve_entry(const unsigned char *f, size_t n,
                         const Elf64_Ehdr *header, const ElfDynamic *dynamic,
                         uint64_t *entry_offset)
{
    const Elf64_Ehdr e=*header;
    Elf64_Shdr sym={0}, str={0};
    const uint64_t symtab=dynamic->symtab, strtab=dynamic->strtab, strsz=dynamic->strsz;
    uint64_t entry=0, i;
    unsigned found=0;
    for(i=0;i<e.e_shnum;++i) {
        Elf64_Shdr s=sh(f,&e,i);
        if(s.sh_type!=SHT_NOBITS && !span(s.sh_offset,s.sh_size,n)) return -1;
        if(s.sh_type==SHT_DYNSYM) {
            if(sym.sh_type || s.sh_link>=e.e_shnum || s.sh_entsize!=sizeof(Elf64_Sym) ||
               !s.sh_size || s.sh_size%sizeof(Elf64_Sym)) return -1;
            sym=s; str=sh(f,&e,s.sh_link);
        }
    }
    if(!sym.sh_type || str.sh_type!=SHT_STRTAB || sym.sh_addr!=symtab || str.sh_addr!=strtab ||
       str.sh_size!=strsz || !region(f,&e,symtab,sym.sh_size,PF_R,1,sym.sh_offset) ||
       !region(f,&e,strtab,strsz,PF_R,1,str.sh_offset)) return -1;
    /* ELF string tables begin and end with NUL. This makes every
     * in-range name index safely terminated, including hidden symbols.
     * Symbol zero is reserved and must be entirely empty. */
    if(f[str.sh_offset] || f[str.sh_offset+strsz-1]) return -1;
    for(i=0;i<sizeof(Elf64_Sym);++i) if(f[sym.sh_offset+i]) return -1;
    for(i=sizeof(Elf64_Sym);i<sym.sh_size;i+=sizeof(Elf64_Sym)) {
        Elf64_Sym s; copy(&s,f+sym.sh_offset+i,sizeof(s));
        if(s.st_name>=strsz || s.st_shndx==SHN_UNDEF || ELF64_ST_TYPE(s.st_info)==STT_GNU_IFUNC) return -1;
        if(!nameeq((const char *)f+str.sh_offset+s.st_name,strsz-s.st_name,ENTRY)) {
            /* The firmware profile has one public symbol, not a mixed ABI
             * or another callable entry point. Local symbols are harmless. */
            if(ELF64_ST_BIND(s.st_info)!=STB_LOCAL &&
               (ELF64_ST_VISIBILITY(s.st_other)==STV_DEFAULT ||
                ELF64_ST_VISIBILITY(s.st_other)==STV_PROTECTED)) return -1;
            continue;
        }
        if(++found!=1 || ELF64_ST_TYPE(s.st_info)!=STT_FUNC || ELF64_ST_BIND(s.st_info)!=STB_GLOBAL ||
           ELF64_ST_VISIBILITY(s.st_other)!=STV_DEFAULT || !s.st_shndx || s.st_shndx>=e.e_shnum ||
           !s.st_size || !region(f,&e,s.st_value,s.st_size,PF_X,0,0)) return -1;
        {
            Elf64_Shdr code=sh(f,&e,s.st_shndx);
            if(code.sh_type!=SHT_PROGBITS ||
               (code.sh_flags&(SHF_ALLOC|SHF_EXECINSTR))!=(SHF_ALLOC|SHF_EXECINSTR) ||
               s.st_value<code.sh_addr || !span(s.st_value-code.sh_addr,s.st_size,code.sh_size) ||
               !span(code.sh_offset,code.sh_size,n) ||
               !region(f,&e,s.st_value,s.st_size,PF_X,1,code.sh_offset+s.st_value-code.sh_addr)) return -1;
        }
        entry=s.st_value;
    }
    if(found!=1) return -1;
    *entry_offset=entry;
    return 0;
}

/* Populate an existing RW/NX reservation; no ownership transfer occurs here. */
static void map_segments(const unsigned char *f, const Elf64_Ehdr *header,
                         unsigned char *base, uint64_t end)
{
    const Elf64_Ehdr e=*header;
    uint64_t i;
    zero(base,end);
    for(i=0;i<e.e_phnum;++i) {
        Elf64_Phdr p=ph(f,&e,i);
        if(p.p_type==PT_LOAD) copy(base+p.p_vaddr,f+p.p_offset,p.p_filesz);
    }
}

/* Apply only validated, image-relative relocations from immutable input. */
static int relocate_image(const unsigned char *f, const Elf64_Ehdr *header,
                          const ElfDynamic *dynamic, unsigned char *base)
{
    const Elf64_Ehdr e=*header;
    const uint64_t rela=dynamic->rela, relasz=dynamic->relasz;
    uint64_t i;
    /* Relocations may never target the relocation table or read-only code.
     * Read records from the immutable source, not memory being relocated. */
    if(relasz) {
        uint64_t off=0; int located=0;
        for(i=0;i<e.e_phnum;++i) { Elf64_Phdr p=ph(f,&e,i);
            if(p.p_type==PT_LOAD && rela>=p.p_vaddr && span(rela-p.p_vaddr,relasz,p.p_filesz)) {
                off=p.p_offset+rela-p.p_vaddr; located=1; break;
            }
        }
        if(!located) return -1;
        for(i=0;i<relasz;i+=sizeof(Elf64_Rela)) {
            Elf64_Rela r; uint64_t value; copy(&r,f+off+i,sizeof(r));
            if(ELF64_R_TYPE(r.r_info)!=R_X86_64_RELATIVE || ELF64_R_SYM(r.r_info) ||
               r.r_offset%sizeof(value) || !region(f,&e,r.r_offset,sizeof(value),PF_W,0,0) ||
               (r.r_offset<rela+relasz && rela<r.r_offset+sizeof(value)) ||
               r.r_addend<0 || !region(f,&e,(uint64_t)r.r_addend,1,PF_R,0,0)) return -1;
            value=(uintptr_t)base+(uint64_t)r.r_addend; copy(base+r.r_offset,&value,sizeof(value));
        }
    }
    return 0;
}

/* Establish final permissions and publish the corresponding region metadata. */
static int protect_image(const BootV2ElfHost *h, const unsigned char *f,
                         const Elf64_Ehdr *header, const ElfLayout *layout,
                         BootV2ElfImage *out)
{
    const Elf64_Ehdr e=*header;
    const Elf64_Phdr relro=layout->relro;
    const uint64_t end=layout->end;
    unsigned char *base=out->base;
    uint64_t i;
    /* First remove access to the whole reservation, then grant exactly the
     * segment permissions. Gaps stay inaccessible. RELRO is applied last. */
    if(h->protect(h->context,base,end,0)!=0) return -1;
    for(i=0;i<e.e_phnum;++i) {
        Elf64_Phdr p=ph(f,&e,i); uint64_t start=p.p_vaddr&~(PAGE-1);
        if(p.p_type==PT_LOAD) {
            BootV2ElfRegion *r;
            if(h->protect(h->context,base+start,ROUND(p.p_vaddr+p.p_memsz)-start,p.p_flags)!=0) return -1;
            r=&out->regions[out->region_count++];
            r->offset=p.p_vaddr; r->bytes=p.p_memsz; r->file_bytes=p.p_filesz; r->flags=p.p_flags;
        }
    }
    if(relro.p_type) {
        uint64_t start=relro.p_vaddr&~(PAGE-1);
        if(h->protect(h->context,base+start,ROUND(relro.p_vaddr+relro.p_memsz)-start,PF_R)!=0) return -1;
        out->relro_start=start; out->relro_end=ROUND(relro.p_vaddr+relro.p_memsz);
    }
    return 0;
}

int boot_v2_elf_load(const BootV2ElfHost *h, const void *data, size_t n,
                     BootV2ElfImage *out)
{
    const unsigned char *f=data;
    Elf64_Ehdr e;
    ElfLayout layout;
    ElfDynamic dynamic;
    uint64_t entry;
    unsigned char *base;

    if (!out || out->base || out->entry || out->bytes || out->region_count) return -1;
    if (!h || !h->authenticate || !h->reserve || !h->protect || !h->release ||
        !f || n<sizeof(e) || n>LIMIT || h->authenticate(h->context,f,n)!=0) return -1;

    /* Complete all static metadata validation before reserving firmware pages. */
    if (validate_header(f,n,&e) ||
        inspect_segments(f,n,&e,&layout) ||
        inspect_dynamic(f,&e,&layout,&dynamic) ||
        resolve_entry(f,n,&e,&dynamic,&entry)) return -1;

    base=h->reserve(h->context,layout.end);
    if (!base) return -1;
    out->base=base;
    out->bytes=layout.end;

    /* From this point onward, this function owns the single cleanup path. */
    if ((uintptr_t)base%PAGE || (uintptr_t)base>UINTPTR_MAX-layout.end) goto fail;
    map_segments(f,&e,base,layout.end);
    if (relocate_image(f,&e,&dynamic,base) ||
        protect_image(h,f,&e,&layout,out)) goto fail;

    out->entry=base+entry;
    return 0;
fail:
    boot_v2_elf_unload(h,out);
    return -1;
}

/* trust */
/* FIPS 180-4 SHA-256, independent of libc and firmware hash availability.
 * This is an integrity primitive; only the platform's authenticated db/dbx
 * policy below supplies authority. All arithmetic is unsigned modulo 2^32. */
static const uint32_t k[64]={
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static uint32_t rr(uint32_t x,unsigned n) {return (x>>n)|(x<<(32-n));}
static uint32_t be32(const uint8_t *p)
{return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static void compress(uint32_t h[8],const uint8_t p[64])
{
    uint32_t w[64],a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],z=h[7];
    unsigned i;
    for(i=0;i<16;i++) w[i]=be32(p+4*i);
    for(;i<64;i++) {
        uint32_t x=w[i-15],y=w[i-2];
        w[i]=w[i-16]+(rr(x,7)^rr(x,18)^(x>>3))+w[i-7]+(rr(y,17)^rr(y,19)^(y>>10));
    }
    for(i=0;i<64;i++) {
        uint32_t t1=z+(rr(e,6)^rr(e,11)^rr(e,25))+((e&f)^(~e&g))+k[i]+w[i];
        uint32_t t2=(rr(a,2)^rr(a,13)^rr(a,22))+((a&b)^(a&c)^(b&c));
        z=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
    }
    h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=z;
}
void boot_v2_sha256(const void *data,size_t n,uint8_t out[32])
{
    const uint8_t *p=data;
    uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint8_t tail[64]={0};
    uint64_t bits=(uint64_t)n*8;
    unsigned i;
    while(n>=64) {compress(h,p);p+=64;n-=64;}
    for(i=0;i<n;i++) tail[i]=p[i];
    tail[n]=0x80;
    if(n>=56) {compress(h,tail);for(i=0;i<64;i++) tail[i]=0;}
    for(i=0;i<8;i++) tail[63-i]=(uint8_t)(bits>>(8*i));
    compress(h,tail);
    for(i=0;i<32;i++) out[i]=(uint8_t)(h[i/4]>>(24-8*(i%4)));
}
static uint32_t le32(const uint8_t *p)
{return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static int equal(const uint8_t *a,const uint8_t *b,size_t n)
{
    uint8_t diff=0;while(n--) diff|=*a++^*b++;return !diff;
}
/* EFI_CERT_SHA256_GUID in little-endian EFI_GUID wire order. Each entry
 * comprises a 16-byte owner GUID and the raw 32-byte digest. No unaligned
 * structure reads; checked subtraction prevents integer wrap. */
static const uint8_t sha_type[16]={0x26,0x16,0xc4,0xc1,0x4c,0x50,0x92,0x40,0xac,0xa9,0x41,0xf9,0x36,0x93,0x43,0x28};
static int database(const void *data,size_t n,const uint8_t digest[32])
{
    const uint8_t *p=data;
    int found=0;
    if(!p && n) return -1;
    while(n) {
        uint32_t list,header,entry;
        size_t remain,at;
        int sha;
        if(n<28) return -1;
        list=le32(p+16);header=le32(p+20);entry=le32(p+24);
        if(list<28 || list>n || header>list-28 || entry<16) return -1;
        remain=list-28-header;
        if(!remain || remain%entry) return -1;
        sha=equal(p,sha_type,16);
        if(sha && (header || entry!=48)) return -1;
        if(sha) for(at=28+header;at<list;at+=entry)
            found|=equal(p+at+16,digest,32);
        p+=list;n-=list;
    }
    return found;
}
int boot_v2_trust_digest(const void *db,size_t dbn,const void *dbx,size_t dbxn,const uint8_t digest[32])
{
    if(!digest || database(db,dbn,digest)!=1 || database(dbx,dbxn,digest)!=0) return -1;
    return 0;
}

/* A canonical signed PE envelope binds the exact ELF bytes to the existing
 * EFI/shim signing identity. The envelope is data and is never executed. */
int boot_v2_digest_not_revoked(const void *dbx,size_t n,const uint8_t digest[32])
{
    return digest&&n&&database(dbx,n,digest)==0?0:-1;
}
int boot_v2_signature_matches(const void *buffer,size_t n,const uint8_t digest[32])
{
    static const uint8_t expected[1024]={[0]=0x4d,[1]=0x5a,[60]=0x80,[128]=0x50,[129]=0x45,[132]=0x64,[133]=0x86,[134]=0x1,[148]=0xf0,[150]=0x22,[152]=0xb,[153]=0x2,[157]=0x2,[169]=0x10,[173]=0x10,[178]=0x40,[185]=0x10,[189]=0x2,[209]=0x20,[213]=0x2,[220]=0xa,[226]=0x10,[233]=0x10,[242]=0x10,[249]=0x10,[260]=0x10,[392]=0x2e,[393]=0x74,[394]=0x65,[395]=0x78,[396]=0x74,[400]=0x40,[405]=0x10,[409]=0x2,[413]=0x2,[428]=0x20,[431]=0x60,[512]=0x48,[513]=0xb8,[514]=0x3,[521]=0x80,[522]=0xc3,[528]=0x49,[529]=0x46,[530]=0x53,[531]=0x32,[532]=0x2d,[533]=0x45,[534]=0x4c,[535]=0x46,[536]=0x2d,[537]=0x53,[538]=0x48,[539]=0x41,[540]=0x32,[541]=0x35,[542]=0x36,[543]=0x21};
    const uint8_t *p=buffer;
    uint32_t cert;
    size_t i;
    if(!p||!digest||n<1040||n>65536||n%8||
       le32(p+296)!=1024||le32(p+300)!=n-1024)return -1;
    cert=le32(p+1024);
    if(cert<9||cert>n-1024||((cert+7U)&~7U)!=n-1024||
       le32(p+1028)!=0x00020200U)return -1;
    for(i=1024+cert;i<n;++i)if(p[i])return -1;
    for(i=0;i<1024;++i){
        if((i>=216&&i<220)||(i>=296&&i<304))continue;
        if(p[i]!=(i>=544&&i<576?digest[i-544]:expected[i]))return -1;
    }
    return 0;
}
int boot_v2_split_signature(const void *buffer,size_t n,size_t *elf_bytes,
                            const void **signature,size_t *signature_bytes)
{
    static const uint8_t marker[8]={'I','F','S','V','2','S','I','G'};
    const uint8_t *p=buffer;uint64_t bytes;
    if(!p||!n||!elf_bytes||!signature||!signature_bytes)return -1;
    *elf_bytes=n;*signature=NULL;*signature_bytes=0;
    if(n<16||!equal(p+n-16,marker,8))return 0;
    bytes=le32(p+n-8)|((uint64_t)le32(p+n-4)<<32);
    if(bytes<1040||bytes>65536||bytes>n-16||n-16-bytes<64)return -1;
    *elf_bytes=n-16-(size_t)bytes;
    *signature=p+*elf_bytes;*signature_bytes=(size_t)bytes;
    return 1;
}
