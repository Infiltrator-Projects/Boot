/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common_v2_internal.h"
#include "boot_services.h"
#include "../include/boot_call_wrapper.h"

/* discovery */
#define MAX_MODULE_BYTES (64U*1024U*1024U)
#define MAX_MAPPED_BYTES (128U*1024U*1024U)
#define MAX_MODULES 64U
#define MAX_CANDIDATES 256U
static BootV2Provider *providers;
static BOOLEAN scanned;
static BOOLEAN quarantined;
static UINTN mapped_bytes;
static int compare(const char *a,const char *b)
{
    while(*a && *a==*b){++a;++b;}
    return (unsigned char)*a-(unsigned char)*b;
}
static CHAR16 lower(CHAR16 c)
{return c>=L'A' && c<=L'Z'?c+(L'a'-L'A'):c;}
static int format_id(const CHAR16 *name,char id[IFS_FS_MAX_FORMAT_ID+1])
{
    UINTN n=StrLen((CHAR16 *)name),i;
    if(n<4 || n>IFS_FS_MAX_FORMAT_ID+3 || name[n-3]!=L'.' ||
       lower(name[n-2])!=L's' || lower(name[n-1])!=L'o') return 0;
    for(i=0;i<n-3;i++) {
        CHAR16 c=lower(name[i]);
        if(c>127) return 0;
        id[i]=(char)c;
    }
    id[i]=0;return ifs_fs_format_id_valid(id);
}
static VOID *read_module(EFI_FILE_PROTOCOL *dir,EFI_FILE_INFO *entry,UINTN *size)
{
    EFI_FILE_PROTOCOL *file=NULL;VOID *data=NULL;
    UINTN n,extra=1;UINT8 tail;EFI_STATUS s;
    *size=0;
    if(!entry->FileSize || entry->FileSize>MAX_MODULE_BYTES) return NULL;
    n=(UINTN)entry->FileSize;
    s=boot_call5_wrapper(dir->Open,dir,&file,entry->FileName,EFI_FILE_MODE_READ,0);
    if(s!=EFI_SUCCESS || !file) return NULL;
    data=AllocatePool(n);
    if(!data) goto close;
    s=boot_call3_wrapper(file->Read,file,&n,data);
    if(s!=EFI_SUCCESS || n!=entry->FileSize ||
       boot_call3_wrapper(file->Read,file,&extra,&tail)!=EFI_SUCCESS || extra) {
        FreePool(data);data=NULL;goto close;
    }
    *size=n;
close:
    boot_call1_wrapper(file->Close,file);
    return data;
}
/* Discovery decisions are distinct from provider ownership. Only a
 * ready or quarantined result transfers an allocated provider to the list. */
typedef enum {
    PROVIDER_SKIP,
    PROVIDER_STOP,
    PROVIDER_READY,
    PROVIDER_QUARANTINED
} ProviderLoadResult;

/* Load and validate one candidate without editing the discovery list.
 * The caller owns list ordering and the total mapped-byte accounting. */
static ProviderLoadResult load_provider(EFI_FILE_PROTOCOL *dir,EFI_FILE_INFO *entry,
                                        const char *id,UINTN available_bytes,
                                        BootV2Provider **out)
{
    BootV2Provider *p;
    UINTN n;
    VOID *data;
    EFI_STATUS memstatus;
    int mapped,inspected;

    *out=NULL;
    p=AllocateZeroPool(sizeof(*p));
    if(!p)return PROVIDER_STOP;
    for(UINTN i=0;id[i];i++)p->id[i]=id[i];

    memstatus=BootV2UefiMemoryInit(&p->memory,NULL,BootV2Authenticate);
    if(memstatus!=EFI_SUCCESS){
        LOG(1,LOG_LINE_NORMAL,L"Common V2 unavailable: firmware memory attribute protocol status %r",memstatus);
        FreePool(p);
        return PROVIDER_STOP; /* Same firmware protocol for every provider. */
    }

    /* Enforce the aggregate budget before any page allocation, not after
     * mapping. The ELF loader requests the complete aligned reservation. */
    p->memory.memory.maximum_bytes=available_bytes;
    data=read_module(dir,entry,&n);
    if(!data){
        LOG(1,LOG_LINE_NORMAL,L"Common V2 cannot read: %s",entry->FileName);
        FreePool(p);
        return PROVIDER_SKIP;
    }

    mapped=boot_v2_elf_load(&p->memory.host,data,n,&p->image);
    inspected=mapped?
        IFS_FS_INVALID:boot_v2_module_inspect(&p->image,p->id,&p->module);
    FreePool(data);

    if(!mapped&&inspected==IFS_FS_OK&&
       boot_v2_module_readable_core(&p->module)){
        *out=p;
        return PROVIDER_READY;
    }

    LOG(1,LOG_LINE_NORMAL,L"Common V2 validation detail: map=%d descriptor=%d memory=%r",mapped,inspected,p->memory.last_status);
    boot_v2_elf_unload(&p->memory.host,&p->image);
    LOG(1,LOG_LINE_NORMAL,L"Common V2 module rejected: %s",entry->FileName);

    if(p->memory.memory.quarantined){
        /* Preserve the ownership record until reset: the mapping cannot
         * safely be destroyed or counted as an authenticated reader. */
        *out=p;
        return PROVIDER_QUARANTINED;
    }
    FreePool(p);
    return PROVIDER_SKIP;
}

/* Return the insertion link for an ID, retaining deterministic ordering. */
static BootV2Provider **provider_slot(const char *id)
{
    BootV2Provider **at=&providers;
    while(*at&&compare((*at)->id,id)<0)at=&(*at)->next;
    return at;
}

BootV2Provider *BootV2Providers(VOID) {return providers;}

const BootV2Provider *BootV2DiscoverProviders(VOID)
{
    BOOT_DIR_ITER it;
    EFI_FILE_INFO *entry;
    UINTN accepted=0,candidates=0;
    if(scanned)return providers;
    scanned=TRUE;
    if(!SelfDir)return NULL;

    DirIterOpen(SelfDir,L"drivers_x64",&it);
    while(accepted<MAX_MODULES&&candidates<MAX_CANDIDATES&&mapped_bytes<MAX_MAPPED_BYTES&&
          DirIterNext(&it,2,NULL,&entry)){
        BootV2Provider *p,**at;
        char id[IFS_FS_MAX_FORMAT_ID+1];
        ProviderLoadResult decision;

        ++candidates;
        if(!format_id(entry->FileName,id))continue;
        at=provider_slot(id);
        if(*at&&!compare((*at)->id,id))continue;

        decision=load_provider(it.DirHandle,entry,id,MAX_MAPPED_BYTES-mapped_bytes,&p);
        if(decision==PROVIDER_SKIP)continue;
        if(decision==PROVIDER_STOP)break;

        /* Both retained outcomes carry an ownership record. Only a ready
         * provider contributes to the usable count and mapped-byte budget. */
        p->next=*at;
        *at=p;
        if(decision==PROVIDER_QUARANTINED){
            quarantined=TRUE;
            break;
        }
        mapped_bytes+=p->image.bytes;
        ++accepted;
        LOG(1,LOG_LINE_NORMAL,L"Common V2 authenticated reader: %s",entry->FileName);
        /* DirIter owns entry, so the next iteration or Close releases it. */
    }
    DirIterClose(&it);
    return providers;
}
BOOLEAN BootV2HasProviders(VOID) {return providers!=NULL || quarantined;}
EFI_STATUS BootV2ReleaseProviders(VOID)
{
    BootV2Provider **at=&providers;
    EFI_STATUS rc=EFI_SUCCESS;
    while(*at) {
        BootV2Provider *p=*at;
        if(p->mounted || p->memory.memory.quarantined){rc=EFI_ACCESS_DENIED;at=&p->next;continue;}
        mapped_bytes-=p->image.bytes;
        boot_v2_elf_unload(&p->memory.host,&p->image);
        if(p->memory.memory.quarantined){quarantined=TRUE;rc=EFI_DEVICE_ERROR;at=&p->next;continue;}
        *at=p->next;FreePool(p);
    }
    return quarantined?EFI_DEVICE_ERROR:rc;
}

/* volume */
/* Common modules use AMD64 SysV, whereas published EFI protocols must
 * use the firmware Microsoft ABI even when GNU-EFI's EFIAPI is empty. */
#define V2_EFI __attribute__((ms_abi))
#define CALLBACK(field,fn) ((__typeof__(field))(fn))
#define MAX_VOLUMES 128U
#define READ_CHUNK (1024U*1024U)
static EFI_GUID sfs_guid={0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
static EFI_GUID file_guid=EFI_FILE_INFO_ID;
static EFI_GUID fs_guid=EFI_FILE_SYSTEM_INFO_ID;
static EFI_GUID label_guid=EFI_FILE_SYSTEM_VOLUME_LABEL_INFO_ID;
typedef struct V2Volume {
    EFI_FILE_IO_INTERFACE sfs; /* first member: EFI callback owner */
    struct V2Volume *next;
    BootV2UefiStorage storage;
    BootV2Provider *provider;
    const IfsFsCoreOpsV2 *core;
    void *mounted;
    IfsFsVolumeInfoV2 info;
    UINTN opens;
    BOOLEAN published;
} V2Volume;
typedef struct {
    EFI_FILE_PROTOCOL file; /* first member: EFI callback owner */
    V2Volume *volume;
    UINT64 size,position;
    uint32_t type,index;
    char path[BOOT_V2_PATH_BYTES];
} V2File;
static V2Volume *volumes;
static UINTN volume_count;
static EFI_STATUS result(int rc)
{
    switch(rc){
    case IFS_FS_OK:return EFI_SUCCESS;
    case IFS_FS_NOT_FOUND:return EFI_NOT_FOUND;
    case IFS_FS_INVALID:return EFI_INVALID_PARAMETER;
    case IFS_FS_NO_MEMORY:return EFI_OUT_OF_RESOURCES;
    case IFS_FS_NO_SPACE:return EFI_VOLUME_FULL;
    case IFS_FS_ACCESS:return EFI_ACCESS_DENIED;
    case IFS_FS_CORRUPT:return EFI_VOLUME_CORRUPTED;
    case IFS_FS_UNSUPPORTED:return EFI_UNSUPPORTED;
    case IFS_FS_BUSY:return EFI_NOT_READY;
    default:return EFI_DEVICE_ERROR;
    }
}
static BOOLEAN live(V2Volume *v)
{
    /* Zero-length read still validates current device identity; never
     * return cached directory/file metadata for changed media. */
    return v && v->mounted && !boot_v2_storage_read(&v->storage.storage,0,NULL,0);
}
static EFI_STATUS fill_file(UINTN *bytes,VOID *buffer,const IfsFsEntryV2 *entry,
                            const char *name,size_t n)
{
    uint16_t text[BOOT_V2_PATH_BYTES];size_t units;
    UINTN required;
    EFI_FILE_INFO *info=buffer;
    if(!bytes || boot_v2_utf16(name,n,text,BOOT_V2_PATH_BYTES,&units))return EFI_VOLUME_CORRUPTED;
    required=SIZE_OF_EFI_FILE_INFO+(units+1)*sizeof(CHAR16);
    if(*bytes<required){*bytes=required;return EFI_BUFFER_TOO_SMALL;}
    if(!buffer)return EFI_INVALID_PARAMETER;
    SetMem(buffer,required,0);
    info->Size=required;info->FileSize=entry->size_bytes;
    /* V2 CORE does not report allocated physical size or timestamps.
     * Leave these optional values unknown (zero), never infer allocation
     * from logical length. The protocol is always read-only. */
    info->Attribute=EFI_FILE_READ_ONLY|(entry->type==IFS_FS_ENTRY_DIRECTORY?EFI_FILE_DIRECTORY:0);
    for(size_t i=0;i<=units;i++)info->FileName[i]=(CHAR16)text[i];
    *bytes=required;return EFI_SUCCESS;
}
static EFI_STATUS new_file(V2Volume *,const char *,EFI_FILE_PROTOCOL **);
static EFI_STATUS V2_EFI open_file(EFI_FILE_PROTOCOL *this,EFI_FILE_PROTOCOL **out,
                                  CHAR16 *name,UINT64 mode,UINT64 attr)
{
    V2File *f=(V2File *)this;
    char path[BOOT_V2_PATH_BYTES];
    (void)attr;
    if(!out||!name)return EFI_INVALID_PARAMETER;
    *out=NULL;
    if(mode!=EFI_FILE_MODE_READ)return EFI_WRITE_PROTECTED;
    if(!live(f->volume))return EFI_MEDIA_CHANGED;
    if(f->type!=IFS_FS_ENTRY_DIRECTORY)return EFI_UNSUPPORTED;
    if(boot_v2_path(f->path,(const uint16_t *)name,path,sizeof(path)))return EFI_INVALID_PARAMETER;
    return new_file(f->volume,path,out);
}
static EFI_STATUS V2_EFI close_file(EFI_FILE_PROTOCOL *this)
{
    V2File *f=(V2File *)this;
    if(!f||!f->volume||!f->volume->opens)return EFI_INVALID_PARAMETER;
    --f->volume->opens;FreePool(f);return EFI_SUCCESS;
}
static EFI_STATUS V2_EFI delete_file(EFI_FILE_PROTOCOL *this)
{return close_file(this)==EFI_SUCCESS?EFI_WARN_DELETE_FAILURE:EFI_INVALID_PARAMETER;}
/* Directory reads return one EFI_FILE_INFO record. A short buffer must
 * leave the cursor unchanged so firmware can retry the same entry. */
static EFI_STATUS read_directory(V2File *f,UINTN *bytes,VOID *buffer)
{
    V2Volume *v=f->volume;
    char name[BOOT_V2_PATH_BYTES];IfsFsEntryV2 e;
    EFI_STATUS s;int rc;
    if(f->index==UINT32_MAX){*bytes=0;return EFI_VOLUME_CORRUPTED;}
    SetMem(name,sizeof(name),0xff);
    e=(IfsFsEntryV2){.structure_bytes=sizeof(e),.name=name,.name_capacity=sizeof(name)};
    rc=v->core->directory_entry(v->mounted,f->path,f->index,&e);
    if(rc==IFS_FS_END){*bytes=0;return EFI_SUCCESS;}
    if(rc!=IFS_FS_OK){*bytes=0;return result(rc);}
    if(!boot_v2_entry_valid(&e,name,1)){*bytes=0;return EFI_VOLUME_CORRUPTED;}
    s=fill_file(bytes,buffer,&e,name,e.name_bytes);
    if(s==EFI_SUCCESS)++f->index; /* retry short buffer at same entry */
    return s;

}

/* Regular-file reads alone own byte-position advancement and chunking.
 * Preserve the partial byte count if a provider reports an I/O failure. */
static EFI_STATUS read_regular_file(V2File *f,UINTN *bytes,VOID *buffer)
{
    V2Volume *v=f->volume;
    UINTN wanted,done=0;
    wanted=*bytes;*bytes=0;
    if(f->position>=f->size)return EFI_SUCCESS;
    if(wanted>f->size-f->position)wanted=(UINTN)(f->size-f->position);
    while(done<wanted){
        uint32_t n=(uint32_t)((wanted-done)>READ_CHUNK?READ_CHUNK:wanted-done);
        int rc=v->core->read(v->mounted,f->path,f->position,(UINT8 *)buffer+done,n);
        if(rc!=IFS_FS_OK){*bytes=done;return result(rc);}
        f->position+=n;done+=n;
    }
    *bytes=done;return EFI_SUCCESS;
}

/* The EFI callback validates the shared preconditions once, then dispatches
 * to the appropriate operation without mixing cursor semantics. */
static EFI_STATUS V2_EFI read_file(EFI_FILE_PROTOCOL *this,UINTN *bytes,VOID *buffer)
{
    V2File *f=(V2File *)this;
    if(!bytes||(!buffer&&*bytes))return EFI_INVALID_PARAMETER;
    if(!live(f->volume)){*bytes=0;return EFI_MEDIA_CHANGED;}
    if(f->type==IFS_FS_ENTRY_DIRECTORY)return read_directory(f,bytes,buffer);
    return read_regular_file(f,bytes,buffer);
}
static EFI_STATUS V2_EFI write_file(EFI_FILE_PROTOCOL *this,UINTN *bytes,VOID *buffer)
{(void)this;(void)buffer;if(bytes)*bytes=0;return EFI_WRITE_PROTECTED;}
static EFI_STATUS V2_EFI get_position(EFI_FILE_PROTOCOL *this,UINT64 *position)
{
    V2File *f=(V2File *)this;
    if(!position)return EFI_INVALID_PARAMETER;
    if(f->type==IFS_FS_ENTRY_DIRECTORY)return EFI_UNSUPPORTED;
    if(!live(f->volume))return EFI_MEDIA_CHANGED;
    *position=f->position;return EFI_SUCCESS;
}
static EFI_STATUS V2_EFI set_position(EFI_FILE_PROTOCOL *this,UINT64 position)
{
    V2File *f=(V2File *)this;
    if(!live(f->volume))return EFI_MEDIA_CHANGED;
    if(f->type==IFS_FS_ENTRY_DIRECTORY){
        if(position)return EFI_UNSUPPORTED;
        f->index=0;return EFI_SUCCESS;
    }
    f->position=position==UINT64_MAX?f->size:position;return EFI_SUCCESS;
}
static EFI_STATUS volume_info(V2Volume *v,BOOLEAN label_only,UINTN *bytes,VOID *buffer)
{
    const IfsFsVolumeOpsV2 *ops=(const IfsFsVolumeOpsV2 *)v->provider->module.groups[IFS_FS_GROUP_VOLUME];
    char label[BOOT_V2_PATH_BYTES]={0};uint16_t text[BOOT_V2_PATH_BYTES];
    uint32_t n=0;size_t units;UINTN required;CHAR16 *dest;
    if(ops && ops->label){
        int rc=ops->label(v->mounted,label,sizeof(label),&n);
        if(rc!=IFS_FS_OK)return result(rc);
        if(n>=sizeof(label)||label[n])return EFI_VOLUME_CORRUPTED;
    }
    if(boot_v2_utf16(label,n,text,BOOT_V2_PATH_BYTES,&units))return EFI_VOLUME_CORRUPTED;
    required=(label_only?0:SIZE_OF_EFI_FILE_SYSTEM_INFO)+(units+1)*sizeof(CHAR16);
    if(*bytes<required){*bytes=required;return EFI_BUFFER_TOO_SMALL;}
    if(!buffer)return EFI_INVALID_PARAMETER;
    SetMem(buffer,required,0);
    if(label_only)dest=(CHAR16 *)buffer;
    else {
        EFI_FILE_SYSTEM_INFO *i=buffer;
        i->Size=required;i->ReadOnly=TRUE;i->VolumeSize=v->info.total_bytes;
        i->FreeSpace=v->info.free_bytes;i->BlockSize=v->info.block_bytes;dest=i->VolumeLabel;
    }
    for(size_t j=0;j<=units;j++)dest[j]=(CHAR16)text[j];
    *bytes=required;return EFI_SUCCESS;
}
static EFI_STATUS V2_EFI get_info(EFI_FILE_PROTOCOL *this,EFI_GUID *guid,UINTN *bytes,VOID *buffer)
{
    V2File *f=(V2File *)this;
    IfsFsEntryV2 e;char name[BOOT_V2_PATH_BYTES];int rc;
    if(!guid||!bytes)return EFI_INVALID_PARAMETER;
    if(!live(f->volume))return EFI_MEDIA_CHANGED;
    if(!CompareMem(guid,&fs_guid,sizeof(*guid)))return volume_info(f->volume,FALSE,bytes,buffer);
    if(!CompareMem(guid,&label_guid,sizeof(*guid)))return volume_info(f->volume,TRUE,bytes,buffer);
    if(CompareMem(guid,&file_guid,sizeof(*guid)))return EFI_UNSUPPORTED;
    rc=boot_v2_stat_entry(f->volume->core,f->volume->mounted,f->path,&e,name);
    if(rc!=IFS_FS_OK)return result(rc);
    return fill_file(bytes,buffer,&e,name,(f->path[0]=='/'&&!f->path[1])?0:e.name_bytes);
}
static EFI_STATUS V2_EFI set_info(EFI_FILE_PROTOCOL *this,EFI_GUID *g,UINTN n,VOID *p)
{(void)this;(void)g;(void)n;(void)p;return EFI_WRITE_PROTECTED;}
static EFI_STATUS V2_EFI flush_file(EFI_FILE_PROTOCOL *this)
{(void)this;return EFI_WRITE_PROTECTED;}
static EFI_STATUS new_file(V2Volume *v,const char *path,EFI_FILE_PROTOCOL **out)
{
    V2File *f;IfsFsEntryV2 e;char name[BOOT_V2_PATH_BYTES],resolved[BOOT_V2_PATH_BYTES];int rc;size_t i;
    const IfsFsMetadataOpsV2 *meta=(const IfsFsMetadataOpsV2 *)v->provider->module.groups[IFS_FS_GROUP_METADATA];
    if(!out)return EFI_INVALID_PARAMETER;
    *out=NULL;
    if(!live(v))return EFI_MEDIA_CHANGED;
    rc=boot_v2_resolve(v->core,meta,v->mounted,path,resolved,&e,name);
    if(rc!=IFS_FS_OK)return result(rc);
    path=resolved;
    if(e.type!=IFS_FS_ENTRY_DIRECTORY&&e.type!=IFS_FS_ENTRY_FILE)return EFI_UNSUPPORTED;
    if(v->opens==(UINTN)-1)return EFI_OUT_OF_RESOURCES;
    f=AllocateZeroPool(sizeof(*f));if(!f)return EFI_OUT_OF_RESOURCES;
    for(i=0;path[i]&&i+1<sizeof(f->path);i++)f->path[i]=path[i];
    if(path[i]){FreePool(f);return EFI_INVALID_PARAMETER;}
    f->volume=v;f->type=e.type;f->size=e.size_bytes;
    f->file.Revision=EFI_FILE_HANDLE_REVISION;
    f->file.Open=CALLBACK(f->file.Open,open_file);
    f->file.Close=CALLBACK(f->file.Close,close_file);
    f->file.Delete=CALLBACK(f->file.Delete,delete_file);
    f->file.Read=CALLBACK(f->file.Read,read_file);
    f->file.Write=CALLBACK(f->file.Write,write_file);
    f->file.GetPosition=CALLBACK(f->file.GetPosition,get_position);
    f->file.SetPosition=CALLBACK(f->file.SetPosition,set_position);
    f->file.GetInfo=CALLBACK(f->file.GetInfo,get_info);
    f->file.SetInfo=CALLBACK(f->file.SetInfo,set_info);
    f->file.Flush=CALLBACK(f->file.Flush,flush_file);
    ++v->opens;*out=&f->file;return EFI_SUCCESS;
}
static EFI_STATUS V2_EFI open_volume(EFI_FILE_IO_INTERFACE *this,EFI_FILE_PROTOCOL **out)
{return new_file((V2Volume *)this,"/",out);}
BOOLEAN BootV2OwnsVolume(EFI_HANDLE handle)
{
    for(V2Volume *v=volumes;v;v=v->next)
        if(v->published&&v->storage.handle==handle)return TRUE;
    return FALSE;
}
BOOLEAN BootV2HasVolumes(VOID){return volumes!=NULL || BootV2HasProviders();}
static BOOLEAN retained_handle(EFI_HANDLE handle)
{
    for(V2Volume *v=volumes;v;v=v->next)
        if(v->storage.handle==handle)return TRUE;
    return FALSE;
}
static BOOLEAN valid_info(const V2Volume *v,uint32_t variant)
{
    return v->info.structure_bytes==sizeof(v->info)&&v->info.variant==variant&&
        v->info.total_bytes&&v->info.total_bytes<=v->storage.host.volume_bytes&&
        v->info.free_bytes<=v->info.total_bytes&&v->info.block_bytes&&
        v->info.max_name_bytes&&v->info.max_name_bytes<BOOT_V2_PATH_BYTES;
}
static void retain(V2Volume *v)
{v->next=volumes;volumes=v;++volume_count;++v->provider->mounted;}
/* A probe is a temporary host session, not a mounted filesystem. Keep
 * a positive candidate's exact media snapshot until ownership is resolved.
 * A provider that leaks allocations is retained for safety, never mounted. */
static EFI_STATUS discard_candidate(V2Volume *v,EFI_STATUS s)
{
    if(v->storage.storage.allocations){
        retain(v);
        LOG(1,LOG_LINE_NORMAL,L"Common V2 provider retained after allocation leak");
        return EFI_DEVICE_ERROR;
    }
    BootV2UefiStorageClose(&v->storage);FreePool(v);return s;
}
/* The provider borrows these strings for the full mount lifetime.
 * A hint cannot give a provider priority over a competing claim. */
static EFI_STATUS sysv_options(BootV2Provider *p,EFI_GUID *guid,
                               IfsFsHostRuntimeV2 *host,UINT32 *expected)
{
    *expected=0;
    if(compare(p->id,"sysv")!=0)return EFI_SUCCESS;
    for(UINTN i=0;i<GlobalConfig.SysvCount;++i){
        if(!GuidsAreEqual(guid,&GlobalConfig.Sysv[i].Partition))continue;
#ifdef IFS_FS_HOST_V2_OPTIONS_BYTES
        const char *option;
        *expected=GlobalConfig.Sysv[i].Variant;
        switch(*expected){
        case 16:option="pdp-s5-stateless";break;
        case 18:option="xenix-v7-le";break;
        case 19:option="xenix-v7-be";break;
        default:return EFI_ACCESS_DENIED;
        }
        host->options_format_id="sysv";
        host->options_data=option;
        host->options_bytes=0;
        while(option[host->options_bytes])++host->options_bytes;
        LOG(1,LOG_LINE_NORMAL,L"Common V2 explicit SysV partition variant=%d",*expected);
        return EFI_SUCCESS;
#else
        (void)host;
        return EFI_UNSUPPORTED;
#endif
    }
    return EFI_SUCCESS;
}
static EFI_STATUS probe_candidate(EFI_HANDLE handle,EFI_GUID *guid,BootV2Provider *p,
                                  V2Volume **out,uint32_t *variant)
{
    V2Volume *v=AllocateZeroPool(sizeof(*v));EFI_STATUS s;int rc;
    *out=NULL;*variant=0;
    if(!v)return EFI_OUT_OF_RESOURCES;
    v->provider=p;v->core=boot_v2_module_readable_core(&p->module);
    if(!v->core){FreePool(v);return EFI_NOT_FOUND;}
    s=BootV2UefiStorageInit(&v->storage,handle);
    if(s!=EFI_SUCCESS){LOG(1,LOG_LINE_NORMAL,L"Common V2 storage initialization status=%r",s);FreePool(v);return s;}
    UINT32 expected=0;
    s=sysv_options(p,guid,&v->storage.host,&expected);
    if(s!=EFI_SUCCESS)return discard_candidate(v,s);
    rc=v->core->probe(&v->storage.host,variant);
    if(expected&&(rc!=IFS_FS_OK||*variant!=expected))
        return discard_candidate(v,EFI_ACCESS_DENIED);
    LOG(1,LOG_LINE_NORMAL,L"Common V2 probe status=%d variant=%d",rc,*variant);
    if(v->storage.storage.allocations)
        return discard_candidate(v,EFI_DEVICE_ERROR);
    /* Unrecognised, unsupported or invalid format does not establish a
     * claim. A host I/O or resource failure prevents a complete decision. */
    if(rc==IFS_FS_NOT_FOUND||rc==IFS_FS_UNSUPPORTED||rc==IFS_FS_INVALID||rc==IFS_FS_CORRUPT)
        return discard_candidate(v,EFI_NOT_FOUND);
    if(rc!=IFS_FS_OK)return discard_candidate(v,result(rc));
    if(boot_v2_storage_read(&v->storage.storage,0,NULL,0))
        return discard_candidate(v,EFI_MEDIA_CHANGED);
    *out=v;return EFI_SUCCESS;
}
/* Mounting and root validation are independent of firmware protocol
 * publication. On failure the caller still owns the candidate session. */
static EFI_STATUS mount_candidate(V2Volume *v,uint32_t variant)
{
    int rc;
    IfsFsEntryV2 root;
    char name[BOOT_V2_PATH_BYTES];
    if(boot_v2_storage_read(&v->storage.storage,0,NULL,0))
        return EFI_MEDIA_CHANGED;
    v->info.structure_bytes=sizeof(v->info);
    rc=v->core->mount(&v->storage.host,&v->mounted,&v->info);
    LOG(1,LOG_LINE_NORMAL,L"Common V2 mount status=%d variant=%d maxname=%d total=%lx free=%lx",rc,v->info.variant,v->info.max_name_bytes,v->info.total_bytes,v->info.free_bytes);
    if(rc!=IFS_FS_OK||!v->mounted||!valid_info(v,variant))
        return rc==IFS_FS_OK?EFI_VOLUME_CORRUPTED:result(rc);

    rc=boot_v2_stat_entry(v->core,v->mounted,"/",&root,name);
    LOG(1,LOG_LINE_NORMAL,L"Common V2 root stat status=%d type=%d",rc,rc==IFS_FS_OK?root.type:0);
    if(rc!=IFS_FS_OK||root.type!=IFS_FS_ENTRY_DIRECTORY)return EFI_VOLUME_CORRUPTED;
    return EFI_SUCCESS;
}

/* Publication is the only stage that registers a new EFI interface.
 * An existing firmware filesystem always retains priority. */
static EFI_STATUS publish_volume(V2Volume *v)
{
    EFI_HANDLE handle=v->storage.handle;
    EFI_STATUS s;
    VOID *existing=NULL;

    s=boot_call3_wrapper(BS->HandleProtocol,handle,&sfs_guid,&existing);
    if(s==EFI_SUCCESS)return EFI_ALREADY_STARTED;
    if(s!=EFI_UNSUPPORTED&&s!=EFI_NOT_FOUND)return s;

    v->sfs.Revision=EFI_FILE_IO_INTERFACE_REVISION;
    v->sfs.OpenVolume=CALLBACK(v->sfs.OpenVolume,open_volume);
    s=boot_call4_wrapper(BS->InstallProtocolInterface,&handle,&sfs_guid,EFI_NATIVE_INTERFACE,&v->sfs);
    LOG(1,LOG_LINE_NORMAL,L"Common V2 SimpleFS publication status=%r",s);
    if(s==EFI_SUCCESS)v->published=TRUE;
    return s;
}

/* The caller transfers ownership of the candidate to this coordinator.
 * Success retains it as a published volume; failure unwinds the mount
 * and storage session unless the provider still holds resources. */
static EFI_STATUS try_mount(V2Volume *v,uint32_t variant)
{
    EFI_STATUS s=mount_candidate(v,variant);
    if(s==EFI_SUCCESS)s=publish_volume(v);
    if(s==EFI_SUCCESS){
        retain(v);
        return EFI_SUCCESS;
    }
    if(v->mounted&&v->core->unmount(v->mounted)!=IFS_FS_OK){
        /* Do not free a host object still borrowed by provider code. */
        retain(v);
        return EFI_DEVICE_ERROR;
    }
    v->mounted=NULL;
    return discard_candidate(v,s);
}
/* All positive probes must agree on one owner. Do not let sorted module
 * names, a failed mount, or the order of files on the ESP choose a format.
 * A pre-existing EFI filesystem protocol has already had first refusal. */
static EFI_STATUS select_and_mount(EFI_HANDLE handle,EFI_GUID *guid)
{
    V2Volume *selected=NULL;
    uint32_t selected_variant=0;
    for(BootV2Provider *p=BootV2Providers();p;p=p->next){
        V2Volume *candidate=NULL;uint32_t variant=0;EFI_STATUS s;
        if(p->memory.memory.quarantined)continue;
        s=probe_candidate(handle,guid,p,&candidate,&variant);
        if(s==EFI_NOT_FOUND)continue;
        if(s!=EFI_SUCCESS){
            if(selected)discard_candidate(selected,s);
            return s;
        }
        if(selected){
            LOG(1,LOG_LINE_NORMAL,L"Common V2 ambiguous filesystem ownership on handle %lx",(UINT64)(UINTN)handle);
            discard_candidate(candidate,EFI_ACCESS_DENIED);
            discard_candidate(selected,EFI_ACCESS_DENIED);
            return EFI_ACCESS_DENIED;
        }
        selected=candidate;selected_variant=variant;
    }
    return selected?try_mount(selected,selected_variant):EFI_NOT_FOUND;
}
UINTN BootV2MountVolumes(VOID)
{
    UINTN count=0;
    if(!BootV2DiscoverProviders())return 0;
    for(UINTN i=0;i<VolumesCount&&volume_count<MAX_VOLUMES;i++){
        BOOT_VOLUME *vol=Volumes[i];
        if(vol)LOG(1,LOG_LINE_NORMAL,L"Common V2 candidate %d: %s handle=%lx readable=%d partition=%d",i,vol->VolName,(UINT64)(UINTN)vol->DeviceHandle,vol->IsReadable,vol->BlockIO&&vol->BlockIO->Media?vol->BlockIO->Media->LogicalPartition:0);
        if(!vol||!vol->DeviceHandle||vol->IsReadable||!vol->BlockIO||!vol->BlockIO->Media||
           !vol->BlockIO->Media->LogicalPartition||BootVolumeExcluded(vol)||retained_handle(vol->DeviceHandle))continue;
        if(select_and_mount(vol->DeviceHandle,&vol->PartGuid)==EFI_SUCCESS){
            ++count;LOG(1,LOG_LINE_NORMAL,L"Common V2 mounted volume on handle %lx",(UINT64)(UINTN)vol->DeviceHandle);
        }
    }
    return count;
}
/* Tear down one volume in strict dependency order. Each completed stage
 * is recorded, allowing a later shutdown to resume without double release.
 * The caller unlinks/frees the object only after this succeeds. */
static EFI_STATUS release_volume(V2Volume *v)
{
    if(v->opens)return EFI_ACCESS_DENIED;
    if(v->published){
        EFI_STATUS s=boot_call3_wrapper(BS->UninstallProtocolInterface,v->storage.handle,&sfs_guid,&v->sfs);
        if(s!=EFI_SUCCESS)return s;
        v->published=FALSE;
    }
    if(v->mounted){
        if(v->core->unmount(v->mounted)!=IFS_FS_OK)return EFI_DEVICE_ERROR;
        v->mounted=NULL;
    }
    if(v->storage.storage.allocations)return EFI_DEVICE_ERROR;
    BootV2UefiStorageClose(&v->storage);
    return EFI_SUCCESS;
}

EFI_STATUS BootV2Shutdown(VOID)
{
    V2Volume **at=&volumes;
    EFI_STATUS rc=EFI_SUCCESS;
    while(*at){
        V2Volume *v=*at;
        EFI_STATUS s=release_volume(v);
        if(s!=EFI_SUCCESS){
            rc=s;
            at=&v->next;
            continue;
        }
        --v->provider->mounted;
        --volume_count;
        *at=v->next;
        FreePool(v);
    }
    if(rc==EFI_SUCCESS)rc=BootV2ReleaseProviders();
    return rc;
}
