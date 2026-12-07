/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common_v2_internal.h"
#include <efilib.h>
#include "../include/boot_call_wrapper.h"
#include "../security/mok.h"

/* Standard UEFI page allocation. No optional memory-attribute protocol.
 * The ELF core validates its own segment flags and relocation boundaries;
 * these flags describe the image, not guaranteed hardware permissions. */
static int authenticate(void *ctx,const void *p,size_t n)
{
    BootV2UefiMemory *m=ctx;
    return !m||m->memory.allocated||m->memory.quarantined||!p||!n?-1:
        m->memory.authenticate(m->memory.trust_context,p,n);
}
static void release(void *ctx,void *p,size_t n)
{
    BootV2UefiMemory *m=ctx;
    BootV2Memory *v=&m->memory;
    if(!v->allocated||v->base!=(uintptr_t)p||v->bytes!=n)return;
    m->last_status=boot_call2_wrapper(BS->FreePages,v->base,v->bytes/4096);
    if(m->last_status!=EFI_SUCCESS){v->quarantined=1;return;}
    v->base=0;v->bytes=0;v->allocated=0;v->quarantined=0;
}
static void *reserve(void *ctx,size_t n)
{
    BootV2UefiMemory *m=ctx;
    BootV2Memory *v=&m->memory;
    EFI_PHYSICAL_ADDRESS p=0;
    if(v->allocated||v->quarantined||!n||n%4096||n>v->maximum_bytes)return NULL;
    m->last_status=boot_call4_wrapper(BS->AllocatePages,AllocateAnyPages,EfiLoaderCode,n/4096,&p);
    if(m->last_status!=EFI_SUCCESS)return NULL;
    v->base=(uintptr_t)p;v->bytes=n;v->allocated=1;
    if(!p||p%4096||p>UINTPTR_MAX-n){
        release(m,(void *)v->base,n);return NULL;
    }
    return (void *)v->base;
}
static int validate_region(void *ctx,void *p,size_t n,unsigned flags)
{
    BootV2UefiMemory *m=ctx;
    BootV2Memory *v=&m->memory;
    uintptr_t a=(uintptr_t)p;
    if(!v->allocated||v->quarantined||!n||a%4096||n%4096||a<v->base||
       a-v->base>v->bytes||n>v->bytes-(a-v->base))return -1;
    switch(flags){
    case 0: case BOOT_V2_ELF_R: case BOOT_V2_ELF_R|BOOT_V2_ELF_W:
    case BOOT_V2_ELF_R|BOOT_V2_ELF_X:return 0;
    default:return -1;
    }
}
EFI_STATUS BootV2UefiMemoryInit(BootV2UefiMemory *m,void *trust,
                              int (*auth)(void *,const void *,size_t))
{
    if(!m||!auth||m->memory.allocated||m->memory.quarantined)return EFI_INVALID_PARAMETER;
    m->memory.trust_context=trust;m->memory.authenticate=auth;
    m->memory.maximum_bytes=SIZE_MAX;
    m->host=(BootV2ElfHost){m,authenticate,reserve,validate_region,release};
    return EFI_SUCCESS;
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
int BootV2Authenticate(VOID *context,const void *data,size_t bytes)
{
    VOID *db=NULL,*dbx=NULL; UINTN n=0,xn=0; uint8_t digest[32]; int rc=-1;
    const BootV2TrustContext *trust=context;
    UINT8 secure=0; UINTN sn=sizeof(secure);
    EFI_STATUS s;
    if(!data || !bytes || bytes>64U*1024U*1024U)return -1;
    s=boot_call5_wrapper(RT->GetVariable,L"SecureBoot",&global_guid,NULL,&sn,&secure);
    /* Missing SecureBoot is a legacy firmware without Secure Boot support.
     * Unexpected errors or malformed values are not interpreted as disabled. */
    if(s==EFI_NOT_FOUND)return 0;
    if(s!=EFI_SUCCESS||sn!=sizeof(secure)||secure>1)return -1;
    if(!secure)return 0;
    if(!user_mode())return -1;
    if(read_db(L"dbx",&dbx,&xn))goto out;
    boot_v2_sha256(data,bytes,digest);
    if(trust&&trust->signature){
        EFI_GUID owner=SHIM_LOCK_GUID;
        UINT8 disabled=0;UINTN dn=1;
        s=boot_call5_wrapper(RT->GetVariable,L"MokSBStateRT",&owner,NULL,&dn,&disabled);
        if((s==EFI_NOT_FOUND||(s==EFI_SUCCESS&&dn==1&&disabled==0))&&
           !boot_v2_digest_not_revoked(dbx,xn,digest)&&
           !boot_v2_signature_matches(trust->signature,trust->signature_bytes,digest)&&
           ShimValidate((VOID *)trust->signature,(UINT32)trust->signature_bytes)&&user_mode())rc=0;
    }else if(!read_db(L"db",&db,&n)&&user_mode())
        rc=boot_v2_trust_digest(db,n,dbx,xn,digest);
out:
    if(db) FreePool(db);
    if(dbx) FreePool(dbx);
    return rc;
}
