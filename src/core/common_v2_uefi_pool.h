/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BOOT_COMMON_V2_UEFI_POOL_H
#define BOOT_COMMON_V2_UEFI_POOL_H

/* Keep the buffers used by freestanding drivers and Disk I/O aligned,
 * including on firmware with an eight-byte pool alignment. Do not put
 * driver data immediately against a firmware pool header. Check both
 * boundaries on release and latch damage as a stale volume. */
enum { V2_ALIGN=64, V2_GUARD=32 };
typedef struct {
    void *base;
    size_t size;
    size_t complement;
    BootV2UefiStorage *owner;
} V2Allocation;

static void *allocate(void *ctx, size_t bytes)
{
    const size_t extra=sizeof(V2Allocation)+V2_ALIGN-1+2*V2_GUARD;
    if(!ctx||!bytes||bytes>SIZE_MAX-extra)return NULL;
    UINT8 *base=AllocatePool(bytes+extra);
    if(!base)return NULL;
    UINTN at=(UINTN)(base+sizeof(V2Allocation)+V2_GUARD+V2_ALIGN-1);
    UINT8 *data=(UINT8 *)(at&~(UINTN)(V2_ALIGN-1));
    V2Allocation *a=(V2Allocation *)(data-V2_GUARD)-1;
    *a=(V2Allocation){base,bytes,~bytes,ctx};
    SetMem(data-V2_GUARD,V2_GUARD,0x5a);
    SetMem(data+bytes,V2_GUARD,0x6b);
    return data;
}
static void release(void *ctx, void *p)
{
    BootV2UefiStorage *v=ctx;
    UINT8 *data=p;
    if(!v||!data)return;
    V2Allocation *a=(V2Allocation *)(data-V2_GUARD)-1;
    if(a->owner!=v||a->size!=~a->complement||
       (UINTN)a-(UINTN)a->base>=V2_ALIGN){
        v->storage.stale=1;
        LOG(1,LOG_LINE_NORMAL,L"Common V2 allocation header mismatch");
        return;
    }
    for(UINTN i=0;i<V2_GUARD;i++)
        if((data-V2_GUARD)[i]!=0x5a||data[a->size+i]!=0x6b){
            v->storage.stale=1;
            LOG(1,LOG_LINE_NORMAL,L"Common V2 allocation boundary mismatch");
            break;
        }
    FreePool(a->base);
}

#endif
