/* SPDX-License-Identifier: GPL-3.0-or-later
 * Model every possible eight-byte pool alignment without a firmware image.
 * Exercise the actual storage callbacks compiled into BOOT. */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef uintptr_t UINTN;
typedef uint8_t UINT8;
typedef struct { struct { int stale; } storage; } BootV2UefiStorage;

static _Alignas(64) unsigned char pool[131072+512];
static size_t offset, size, active, errors;
static int fail;
static void *AllocatePool(size_t n)
{
    assert(!active && n<=sizeof(pool)-offset);
    if(fail)return NULL;
    memset(pool,0xe2,sizeof(pool));
    size=n;active=1;
    return pool+offset;
}
static void FreePool(void *p)
{
    assert(active&&p==pool+offset);
    for(size_t i=0;i<offset;i++)assert(pool[i]==0xe2);
    for(size_t i=offset+size;i<sizeof(pool);i++)assert(pool[i]==0xe2);
    active=0;
}
#define SetMem(p,n,value) memset((p),(value),(n))
#define LOG(...) (++errors)
#include "../src/core/common_v2_uefi_pool.h"
int main(void)
{
    BootV2UefiStorage volume={0};
    const size_t lengths[]={1,8,63,64,65,511,512,1024,4096,131072};
    assert(!allocate(NULL,1)&&!allocate(&volume,0)&&!allocate(&volume,SIZE_MAX));
    fail=1;assert(!allocate(&volume,64));fail=0;
    for(offset=8;offset<=64;offset+=8){
        for(size_t i=0;i<sizeof(lengths)/sizeof(*lengths);i++){
            size_t n=lengths[i];
            UINT8 *p=allocate(&volume,n);
            assert(p&&((uintptr_t)p%64)==0);
            memset(p,0x37,n);release(&volume,p);
            assert(!volume.storage.stale&&!active&&!errors);
        }
    }
    offset=8;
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
    a->complement^=1;release(&volume,p);
    assert(!active);
    puts("UEFI driver pool alignment, overflow, failure, boundary and header checks PASS");
    return 0;
}
