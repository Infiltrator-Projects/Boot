/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common_v2_internal.h"
#include <efilib.h>
#include "../include/boot_call_wrapper.h"

/* uefi memory */
/* UEFI 2.10 Memory Attribute Protocol. Private names avoid colliding with
 * GNU-EFI versions that already declare the standard protocol. */
typedef struct BootMemoryAttributeProtocol BootMemoryAttributeProtocol;
struct BootMemoryAttributeProtocol {
    EFI_STATUS (EFIAPI *Get)(BootMemoryAttributeProtocol *,EFI_PHYSICAL_ADDRESS,UINT64,UINT64 *);
    EFI_STATUS (EFIAPI *Set)(BootMemoryAttributeProtocol *,EFI_PHYSICAL_ADDRESS,UINT64,UINT64);
    EFI_STATUS (EFIAPI *Clear)(BootMemoryAttributeProtocol *,EFI_PHYSICAL_ADDRESS,UINT64,UINT64);
};
static EFI_GUID memory_guid={0xf4560cf6,0x40ec,0x4b4a,{0xa1,0x92,0xbf,0x1d,0x57,0xd0,0xb1,0x89}};
#define UEFI_RP 0x0000000000002000ULL
#define UEFI_XP 0x0000000000004000ULL
#define UEFI_RO 0x0000000000020000ULL
static UINT64 to_efi(unsigned mask)
{
    return ((mask&BOOT_V2_MEM_RP)?UEFI_RP:0)|((mask&BOOT_V2_MEM_RO)?UEFI_RO:0)|
        ((mask&BOOT_V2_MEM_XP)?UEFI_XP:0);
}
static int status(BootV2UefiMemory *m,EFI_STATUS s)
{ m->last_status=s; return s==EFI_SUCCESS?0:-1; }
static int allocate(void *ctx,size_t n,uintptr_t *p)
{
    BootV2UefiMemory *m=ctx; EFI_PHYSICAL_ADDRESS addr=0;
    EFI_STATUS s=boot_call4_wrapper(BS->AllocatePages,AllocateAnyPages,EfiLoaderData,n/4096,&addr);
    if(status(m,s)) return -1;
    *p=(uintptr_t)addr; return 0;
}
static int free_pages(void *ctx,uintptr_t p,size_t n)
{
    return status(ctx,boot_call2_wrapper(BS->FreePages,p,n/4096));
}
static int set_attrs(void *ctx,uintptr_t p,size_t n,unsigned mask)
{
    BootV2UefiMemory *m=ctx; BootMemoryAttributeProtocol *a=m->protocol;
    return status(m,boot_call4_wrapper(a->Set,a,p,n,to_efi(mask)));
}
static int clear_attrs(void *ctx,uintptr_t p,size_t n,unsigned mask)
{
    BootV2UefiMemory *m=ctx; BootMemoryAttributeProtocol *a=m->protocol;
    return status(m,boot_call4_wrapper(a->Clear,a,p,n,to_efi(mask)));
}
static int get_attrs(void *ctx,uintptr_t p,size_t n,unsigned *mask)
{
    BootV2UefiMemory *m=ctx; BootMemoryAttributeProtocol *a=m->protocol; UINT64 flags=0;
    if(status(m,boot_call4_wrapper(a->Get,a,p,n,&flags))) return -1;
    *mask=((flags&UEFI_RP)?BOOT_V2_MEM_RP:0)|((flags&UEFI_RO)?BOOT_V2_MEM_RO:0)|
        ((flags&UEFI_XP)?BOOT_V2_MEM_XP:0);
    return 0;
}
EFI_STATUS BootV2UefiMemoryInit(BootV2UefiMemory *m,void *trust,
                              int (*auth)(void *,const void *,size_t))
{
    BootMemoryAttributeProtocol *a=NULL;
    BootV2MemoryBackend b={0}; EFI_STATUS s;
    if(!m || !auth || m->memory.allocated || m->memory.quarantined) return EFI_INVALID_PARAMETER;
    s=boot_call3_wrapper(BS->LocateProtocol,&memory_guid,NULL,(VOID **)&a);
    if(status(m,s)) return s;
    if(!a || !a->Get || !a->Set || !a->Clear) return EFI_UNSUPPORTED;
    m->protocol=a;
    b.context=m; b.allocate=allocate; b.free=free_pages;
    b.set=set_attrs; b.clear=clear_attrs; b.get=get_attrs;
    return boot_v2_memory_host(&m->memory,&b,trust,auth,&m->host)?EFI_UNSUPPORTED:EFI_SUCCESS;
}

/* uefi trust */
static EFI_GUID global_guid={0x8be4df61,0x93ca,0x11d2,{0xaa,0x0d,0x00,0xe0,0x98,0x03,0x2b,0x8c}};
static EFI_GUID security_db_guid={0xd719b2cb,0x3d3a,0x4596,{0xa3,0xbc,0xda,0xd0,0x0e,0x67,0x65,0x6f}};
#define TRUST_ATTRIBUTES 0x27U /* NV | BS | RT | TIME_BASED_AUTHENTICATED_WRITE */
#define MAX_DB (4U*1024U*1024U)
static int user_mode(void)
{
    UINT8 setup=1; UINTN n=sizeof(setup); UINT32 attrs=0;
    EFI_STATUS s=boot_call5_wrapper(RT->GetVariable,L"SetupMode",&global_guid,&attrs,&n,&setup);
    return s==EFI_SUCCESS && n==sizeof(setup) && setup==0;
}
static int read_db(CHAR16 *name,VOID **out,UINTN *bytes)
{
    UINTN n=0,capacity; UINT32 attrs=0; VOID *p;
    EFI_STATUS s=boot_call5_wrapper(RT->GetVariable,name,&security_db_guid,&attrs,&n,NULL);
    *out=NULL;*bytes=0;
    /* Missing or unverifiable dbx is deliberately not an implicit allow.
     * The platform administrator must provision both databases. */
    if(s!=EFI_BUFFER_TOO_SMALL || !n || n>MAX_DB) return -1;
    capacity=n;p=AllocatePool(n);
    if(!p) return -1;
    s=boot_call5_wrapper(RT->GetVariable,name,&security_db_guid,&attrs,&n,p);
    if(s!=EFI_SUCCESS || !n || n>capacity || (attrs&TRUST_ATTRIBUTES)!=TRUST_ATTRIBUTES) {
        FreePool(p);return -1;
    }
    *out=p;*bytes=n;return 0;
}
int BootV2Authenticate(VOID *unused,const void *data,size_t bytes)
{
    VOID *db=NULL,*dbx=NULL; UINTN n=0,xn=0; uint8_t digest[32]; int rc=-1;
    (void)unused;
    if(!data || !bytes || bytes>64U*1024U*1024U || !user_mode()) return -1;
    if(read_db(L"db",&db,&n) || read_db(L"dbx",&dbx,&xn)) goto out;
    boot_v2_sha256(data,bytes,digest);
    if(user_mode()) rc=boot_v2_trust_digest(db,n,dbx,xn,digest);
out:
    if(db) FreePool(db);
    if(dbx) FreePool(dbx);
    return rc;
}
