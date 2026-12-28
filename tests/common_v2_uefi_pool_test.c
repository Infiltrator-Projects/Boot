/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the same storage callbacks used by BOOT against a mock page service. */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef uintptr_t UINTN;
typedef uint8_t UINT8;
typedef uint64_t EFI_PHYSICAL_ADDRESS;
typedef struct { struct { int stale; } storage; } BootV2UefiStorage;
static _Alignas(4096) unsigned char pages[34*4096];
static size_t active,errors;
static int fail;
enum { AllocateAnyPages=1, EfiLoaderData=2 };
static int get_pages(unsigned kind,unsigned type,UINTN n,EFI_PHYSICAL_ADDRESS *out)
{
    assert(kind==AllocateAnyPages&&type==EfiLoaderData);
    assert(!active&&n&&n<sizeof(pages)/4096);
    if(fail)return 1;
    memset(pages,0xe2,sizeof(pages));active=n;
    *out=(uintptr_t)pages;
    return 0;
}
static int put_pages(EFI_PHYSICAL_ADDRESS p,UINTN n)
{
    assert(active==n&&p==(uintptr_t)pages);
    for(size_t i=active*4096;i<sizeof(pages);i++)assert(pages[i]==0xe2);
    active=0;
    return fail;
}
#define boot_call4_wrapper(fn,a,b,c,d) get_pages(a,b,c,d)
#define boot_call2_wrapper(fn,a,b) put_pages(a,b)
#define EFI_ERROR(s) ((s)!=0)
#define SetMem(p,n,value) memset((p),(value),(n))
#define LOG(...) (++errors)
#include "../src/core/common_v2_uefi_pool.h"
int main(void)
{
    BootV2UefiStorage volume={0};
    const size_t lengths[]={1,8,63,64,65,511,512,1024,3999,4000,4001,4096,131072};
    assert(!allocate(NULL,1)&&!allocate(&volume,0)&&!allocate(&volume,SIZE_MAX));
    fail=1;assert(!allocate(&volume,64));fail=0;
    for(size_t i=0;i<sizeof(lengths)/sizeof(*lengths);i++){
        size_t n=lengths[i];
        UINT8 *p=allocate(&volume,n);
        assert(p&&((uintptr_t)p%64)==0);
        assert(active*4096>=64+n+32&&(active-1)*4096<64+n+32);
        memset(p,0x37,n);release(&volume,p);
        assert(!volume.storage.stale&&!active&&!errors);
    }
    for(unsigned i=0;i<2;i++){
        UINT8 *p=allocate(&volume,512);
        if(i)p[512]^=1;else p[-1]^=1;
        release(&volume,p);
        assert(volume.storage.stale&&!active&&errors==i+1);
        volume.storage.stale=0;
    }
    UINT8 *p=allocate(&volume,1024);
    V2Allocation *a=(V2Allocation *)(p-V2_GUARD)-1;
    a->complement^=1;
    release(&volume,p);
    assert(active&&volume.storage.stale&&errors==3);
    a->complement^=1;release(&volume,p);assert(!active);
    volume.storage.stale=0;
    p=allocate(&volume,1024);fail=1;release(&volume,p);
    assert(!active&&volume.storage.stale&&errors==4);
    puts("UEFI page isolation, overflow, alignment, boundary and release checks PASS");
    return 0;
}
