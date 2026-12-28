/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BOOT_COMMON_V2_UEFI_POOL_H
#define BOOT_COMMON_V2_UEFI_POOL_H

/* Separate provider-owned storage from the firmware pool used for
 * menu strings and file handles. A complete page allocation owns both
 * guards and the saved size, so no provider free touches a pool list.
 * Check both boundaries before returning the pages to boot services. */
enum { V2_ALIGN=64, V2_GUARD=32, V2_PAGE=4096 };
typedef struct {
    void *base;
    size_t size;
    size_t complement;
    BootV2UefiStorage *owner;
} V2Allocation;

static void *allocate(void *ctx, size_t bytes)
{
    const size_t extra=V2_ALIGN+V2_GUARD+V2_PAGE-1;
    if(!ctx||!bytes||bytes>SIZE_MAX-extra)return NULL;
    EFI_PHYSICAL_ADDRESS addr=0;
    UINTN pages=(bytes+extra)/V2_PAGE;
    if(EFI_ERROR(boot_call4_wrapper(BS->AllocatePages,AllocateAnyPages,EfiLoaderData,pages,&addr)))return NULL;
    if(!addr){boot_call2_wrapper(BS->FreePages,addr,pages);return NULL;}
    UINT8 *base=(UINT8 *)(UINTN)addr;
    UINT8 *data=base+V2_ALIGN;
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
       a->base!=data-V2_ALIGN||((UINTN)a->base&(V2_PAGE-1))!=0){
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
    UINTN pages=(a->size+V2_ALIGN+V2_GUARD+V2_PAGE-1)/V2_PAGE;
    if(EFI_ERROR(boot_call2_wrapper(BS->FreePages,(EFI_PHYSICAL_ADDRESS)(UINTN)a->base,pages))){
        v->storage.stale=1;
        LOG(1,LOG_LINE_NORMAL,L"Common V2 allocation release failed");
    }
}

#endif
