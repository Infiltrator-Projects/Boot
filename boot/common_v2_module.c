/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common_v2.h"


/* module */
/* AMD64 SysV descriptors contain native eight-byte function pointers.
 * These assertions intentionally fail compilation if Libraries changes
 * the group layout. Only canonical ABI types are used. */
#define CHECK_LAYOUT(type,first,count) \
    _Static_assert(offsetof(type,first)==sizeof(IfsFsGroupHeaderV2) && \
        sizeof(type)==sizeof(IfsFsGroupHeaderV2)+(count)*sizeof(uintptr_t), \
        "Unexpected Common V2 callback layout")
_Static_assert(sizeof(uintptr_t)==8 && sizeof(IfsFsModuleApiEntryV2)==8,
               "AMD64 firmware module profile only");
CHECK_LAYOUT(IfsFsCoreOpsV2,probe,11);
CHECK_LAYOUT(IfsFsHandlesV2,open,9);
CHECK_LAYOUT(IfsFsMetadataOpsV2,get,9);
CHECK_LAYOUT(IfsFsVolumeOpsV2,query,10);
CHECK_LAYOUT(IfsFsDefragOpsV2,map,6);
CHECK_LAYOUT(IfsFsStreamsOpsV2,list,4);
CHECK_LAYOUT(IfsFsSnapshotOpsV2,list,4);
CHECK_LAYOUT(IfsFsAllocationOpsV2,map,1);
CHECK_LAYOUT(IfsFsFormatProfileOpsV2,get_default,1);
#undef CHECK_LAYOUT

static void copy_bytes(void *dst,const void *src,size_t n)
{
    unsigned char *d=dst; const unsigned char *s=src;
    while(n--) *d++=*s++;
}
static int immutable(const BootV2ElfImage *i,uintptr_t p,size_t n)
{
    return boot_v2_elf_contains(i,p,n,BOOT_V2_ELF_R,BOOT_V2_ELF_W|BOOT_V2_ELF_X);
}
static int executable(const BootV2ElfImage *i,uintptr_t p)
{
    return boot_v2_elf_contains(i,p,1,BOOT_V2_ELF_R|BOOT_V2_ELF_X,BOOT_V2_ELF_W);
}
/* Check each character before dereferencing a possibly invalid pointer. */
static int format_matches(const BootV2ElfImage *i,const char *name,const char *expected)
{
    uintptr_t p=(uintptr_t)name;
    unsigned j;
    if(!ifs_fs_format_id_valid(expected) || !p) return 0;
    for(j=0;j<=IFS_FS_MAX_FORMAT_ID;++j) {
        if(p>UINTPTR_MAX-j || !immutable(i,p+j,1)) return 0;
        if(name[j]!=expected[j]) return 0;
        if(!name[j]) return j!=0;
    }
    return 0;
}
static int group_shape(uint32_t id,size_t *bytes,uint64_t *caps)
{
#define SHAPE(type,mask) do { *bytes=sizeof(type); *caps=(mask); return 1; } while(0)
    switch(id) {
    case IFS_FS_GROUP_CORE: SHAPE(IfsFsCoreOpsV2,IFS_FS_CORE_ALL);
    case IFS_FS_GROUP_HANDLES: SHAPE(IfsFsHandlesV2,IFS_FS_HANDLE_ALL);
    case IFS_FS_GROUP_METADATA: SHAPE(IfsFsMetadataOpsV2,IFS_FS_META_ALL);
    case IFS_FS_GROUP_VOLUME: SHAPE(IfsFsVolumeOpsV2,IFS_FS_VOLUME_ALL);
    case IFS_FS_GROUP_DEFRAG: SHAPE(IfsFsDefragOpsV2,IFS_FS_DEFRAG_ALL);
    case IFS_FS_GROUP_STREAMS: SHAPE(IfsFsStreamsOpsV2,IFS_FS_STREAM_ALL);
    case IFS_FS_GROUP_SNAPSHOTS: SHAPE(IfsFsSnapshotOpsV2,IFS_FS_SNAPSHOT_ALL);
    case IFS_FS_GROUP_ALLOCATION: SHAPE(IfsFsAllocationOpsV2,IFS_FS_ALLOCATION_ALL);
    case IFS_FS_GROUP_FORMAT_PROFILE: SHAPE(IfsFsFormatProfileOpsV2,IFS_FS_FORMAT_PROFILE_ALL);
    default: return 0;
    }
#undef SHAPE
}
static int group_valid(const BootV2ElfImage *i,const IfsFsGroupHeaderV2 *g,uint32_t id)
{
    size_t bytes,j; uint64_t caps;
    if(!group_shape(id,&bytes,&caps) ||
       (uintptr_t)g%_Alignof(IfsFsGroupHeaderV2) ||
       !immutable(i,(uintptr_t)g,sizeof(*g)) ||
       !ifs_fs_group_v2_header_valid(g,id,(uint32_t)bytes,caps) ||
       !immutable(i,(uintptr_t)g,g->structure_bytes)) return 0;
    /* All known callback slots must point into executable file-backed
     * segments of this exact authenticated image, or be NULL. */
    for(j=sizeof(*g);j<bytes;j+=sizeof(uintptr_t)) {
        uintptr_t fn=0;
        copy_bytes(&fn,(const unsigned char *)g+j,sizeof(fn));
        if(fn && !executable(i,fn)) return 0;
    }
    return ifs_fs_group_v2_callbacks_valid(g);
}
int boot_v2_module_inspect(const BootV2ElfImage *image,const char *expected,
                           BootV2ModuleView *out)
{
    BootV2ModuleView v={0};
    IfsFsModuleApiEntryV2 entry;
    const IfsFsModuleApiV2 *api;
    const IfsFsGroupHeaderV2 *core,*volume;
    unsigned id;
    const uint64_t required_profiles=IFS_FS_PROFILE_FREESTANDING|IFS_FS_PROFILE_FIRMWARE;
    const uint64_t mount_groups=IFS_FS_GROUP_BIT(IFS_FS_GROUP_HANDLES)|
        IFS_FS_GROUP_BIT(IFS_FS_GROUP_METADATA)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_DEFRAG)|
        IFS_FS_GROUP_BIT(IFS_FS_GROUP_STREAMS)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_SNAPSHOTS)|
        IFS_FS_GROUP_BIT(IFS_FS_GROUP_ALLOCATION);
    if(!out || out->image || out->api || !image ||
       !ifs_fs_format_id_valid(expected) ||
       !executable(image,(uintptr_t)image->entry)) return IFS_FS_INVALID;
    copy_bytes(&entry,&image->entry,sizeof(entry));
    api=entry();
    if((uintptr_t)api%_Alignof(IfsFsModuleApiV2) ||
       !immutable(image,(uintptr_t)api,sizeof(*api)) ||
       api->abi_version!=IFS_FS_COMMON_ABI_V2 || api->structure_bytes<sizeof(*api) ||
       !immutable(image,(uintptr_t)api,api->structure_bytes) ||
       (api->runtime_profiles&required_profiles)!=required_profiles ||
       (api->runtime_profiles&~IFS_FS_PROFILE_ALL) ||
       (api->group_mask&~IFS_FS_GROUP_ALL) ||
       !(api->group_mask&IFS_FS_GROUP_BIT(IFS_FS_GROUP_CORE)) ||
       !format_matches(image,api->format_id,expected) ||
       !executable(image,(uintptr_t)api->query_group)) return IFS_FS_INVALID;
    for(id=1;id<=IFS_FS_GROUP_MAX;++id) {
        if(!(api->group_mask&IFS_FS_GROUP_BIT(id))) continue;
        /* Query exactly once. The canonical callbacks validator operates
         * only after the returned table and every known slot are bounded. */
        v.groups[id]=api->query_group(id,IFS_FS_GROUP_ABI_V2,IFS_FS_GROUP_ABI_V2);
        if(!group_valid(image,v.groups[id],id)) return IFS_FS_INVALID;
    }
    core=v.groups[IFS_FS_GROUP_CORE]; volume=v.groups[IFS_FS_GROUP_VOLUME];
    if(!(core->capabilities&IFS_FS_CORE_PROBE) ||
       ((api->group_mask&mount_groups) && !(core->capabilities&IFS_FS_CORE_MOUNT)) ||
       (volume && (volume->capabilities&~IFS_FS_VOLUME_FORMAT) &&
        !(core->capabilities&IFS_FS_CORE_MOUNT)) ||
       (v.groups[IFS_FS_GROUP_FORMAT_PROFILE] &&
        (!volume || !(volume->capabilities&IFS_FS_VOLUME_FORMAT)))) return IFS_FS_INVALID;
    v.image=image; v.api=api; *out=v;
    return IFS_FS_OK;
}
const IfsFsCoreOpsV2 *boot_v2_module_readable_core(const BootV2ModuleView *v)
{
    const uint64_t needed=IFS_FS_CORE_PROBE|IFS_FS_CORE_MOUNT|IFS_FS_CORE_STAT|
        IFS_FS_CORE_LIST|IFS_FS_CORE_READ;
    const IfsFsGroupHeaderV2 *core;
    if(!v || !v->image || !v->image->entry || !v->api) return NULL;
    core=v->groups[IFS_FS_GROUP_CORE];
    return core && (core->capabilities&needed)==needed ? (const IfsFsCoreOpsV2 *)core : NULL;
}

/* namespace */
/* Paths and namespace resolution share one UTF-8 decoder and one root-
 * confined parent operation. No filesystem metadata is interpreted here. */
static void parent(char *p,size_t *n)
{
    while(*n>1&&p[*n-1]!='/')--*n;
    if(*n>1)--*n;
    p[*n]=0;
}

int boot_v2_utf8_next(const char *text,size_t bytes,size_t *cursor,
                                    uint32_t *scalar)
{
    size_t i=*cursor;
    uint32_t c,min=0;
    unsigned extra=0;

    if(i>=bytes)return -1;
    c=(unsigned char)text[i++];
    if(!c)return -1;
    if(c<0x80){}
    else if(c>=0xc2&&c<=0xdf){c&=31;extra=1;min=0x80;}
    else if(c>=0xe0&&c<=0xef){c&=15;extra=2;min=0x800;}
    else if(c>=0xf0&&c<=0xf4){c&=7;extra=3;min=0x10000;}
    else return -1;
    if(extra>bytes-i)return -1;
    while(extra--){
        unsigned x=(unsigned char)text[i++];
        if((x&0xc0)!=0x80)return -1;
        c=(c<<6)|(x&63);
    }
    if(c<min||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return -1;
    *cursor=i;
    *scalar=c;
    return 0;
}

static int sep(uint16_t c){return c=='/' || c=='\\';}
static int add(char *out,size_t cap,size_t *at,uint32_t c)
{
    unsigned n=c<0x80?1:c<0x800?2:c<0x10000?3:4;
    if(*at>=cap || n>=cap-*at) return -1;
    if(n==1) out[(*at)++]=(char)c;
    else {
        out[(*at)++]=(char)((n==2?0xc0:n==3?0xe0:0xf0)|(c>>(6*(n-1))));
        while(--n) out[(*at)++]=(char)(0x80|((c>>(6*(n-1)))&63));
    }
    out[*at]=0;return 0;
}
int boot_v2_path(const char *base,const uint16_t *name,char *out,size_t cap)
{
    size_t at=0,i=0,components=0;
    if(!base || *base!='/' || !name || !out || cap<2 || cap>BOOT_V2_PATH_BYTES) return -1;
    /* Absolute paths discard the parent; relative paths start at the
     * existing normalized directory. Neither can escape volume root. */
    if(sep(name[0])) {out[0]='/';out[1]=0;at=1;}
    else {
        while(base[at]){
            if(at+1>=cap)return -1;
            out[at]=base[at];++at;
        }
        out[at]=0;
    }
    while(name[i]){
        size_t start,mark;
        while(sep(name[i])) if(++i>=BOOT_V2_PATH_BYTES)return -1;
        if(!name[i])break;
        if(++components>BOOT_V2_PATH_BYTES/2)return -1;
        start=i;
        while(name[i]&&!sep(name[i])) if(++i>=BOOT_V2_PATH_BYTES)return -1;
        if(i-start==1 && name[start]=='.')continue;
        if(i-start==2 && name[start]=='.'&&name[start+1]=='.'){
            parent(out,&at);continue;
        }
        if(at>1 && add(out,cap,&at,'/'))return -1;
        mark=start;
        while(mark<i){
            uint32_t c=name[mark++];
            if(c>=0xd800 && c<=0xdbff){
                uint32_t low;
                if(mark>=i)return -1;
                low=name[mark++];
                if(low<0xdc00||low>0xdfff)return -1;
                c=0x10000+((c-0xd800)<<10)+(low-0xdc00);
            }else if(c>=0xdc00 && c<=0xdfff)return -1;
            if(add(out,cap,&at,c))return -1;
        }
    }
    return 0;
}
int boot_v2_utf16(const char *name,size_t bytes,uint16_t *out,size_t cap,size_t *units)
{
    size_t i=0,n=0;
    if(!name || !out || !cap || !units)return -1;
    while(i<bytes){
        uint32_t c;
        if(boot_v2_utf8_next(name,bytes,&i,&c))return -1;
        if(c>=0x10000){
            if(n>=cap||cap-n<3)return -1;
            c-=0x10000;out[n++]=(uint16_t)(0xd800|(c>>10));out[n++]=(uint16_t)(0xdc00|(c&1023));
        }else{
            if(n>=cap||cap-n<2)return -1;
            out[n++]=(uint16_t)c;
        }
    }
    out[n]=0;*units=n;return 0;
}

#define LINK_LIMIT 32u
static size_t length(const char *p,size_t cap)
{size_t n=0;while(n<cap&&p[n])++n;return n;}
static void copy(char *d,const char *s,size_t n)
{for(size_t i=0;i<n;i++)d[i]=s[i];}

/* Validate the provider's returned descriptor before consuming its name.
 * STAT can describe the root with an empty name; directory enumeration
 * must return a nonempty single EFI-representable component. */
int boot_v2_entry_valid(const IfsFsEntryV2 *e,const char *name,int directory)
{
    size_t at=0;
    if(!e||!name||e->structure_bytes!=sizeof(*e)||e->name!=name||
       e->name_capacity!=BOOT_V2_PATH_BYTES||e->name_bytes>=BOOT_V2_PATH_BYTES||
       name[e->name_bytes]||(directory&&!e->name_bytes)||
       (e->type!=IFS_FS_ENTRY_FILE&&e->type!=IFS_FS_ENTRY_DIRECTORY&&
        e->type!=IFS_FS_ENTRY_LINK))return 0;
    while(at<e->name_bytes){
        uint32_t c;
        if(boot_v2_utf8_next(name,e->name_bytes,&at,&c)||
           (directory&&(c=='/'||c=='\\')))return 0;
    }
    return 1;
}
int boot_v2_stat_entry(const IfsFsCoreOpsV2 *core,void *v,const char *path,
                       IfsFsEntryV2 *e,char name[BOOT_V2_PATH_BYTES])
{
    if(!core||!core->stat||!path||!e||!name)return IFS_FS_INVALID;
    /* Fill the name with nonzero bytes: missing terminators cannot pass
     * by coincidence using stale stack contents or zero-initialization. */
    for(size_t i=0;i<BOOT_V2_PATH_BYTES;i++)name[i]=(char)0xff;
    *e=(IfsFsEntryV2){.structure_bytes=sizeof(*e),.name=name,.name_capacity=BOOT_V2_PATH_BYTES};
    int rc=core->stat(v,path,e);
    return rc==IFS_FS_OK&&!boot_v2_entry_valid(e,name,0)?IFS_FS_CORRUPT:rc;
}
static int link_target_valid(const char *target,size_t n)
{
    /* UTF-8 scalar validation; slash alone separates components. EFI
     * cannot represent a literal Unix backslash within one filename. */
    size_t i=0;
    if(!n||n>=BOOT_V2_PATH_BYTES)return 0;
    while(i<n){
        uint32_t c;
        if(boot_v2_utf8_next(target,n,&i,&c)||c=='\\')return 0;
    }
    return 1;
}
int boot_v2_resolve(const IfsFsCoreOpsV2 *core,const IfsFsMetadataOpsV2 *meta,
                   void *v,const char *path,char out[BOOT_V2_PATH_BYTES],
                   IfsFsEntryV2 *entry,char name[BOOT_V2_PATH_BYTES])
{
    char pending[BOOT_V2_PATH_BYTES],target[BOOT_V2_PATH_BYTES];
    size_t n,at=0,used=1;unsigned links=0;
    int rc;
    if(!path||*path!='/'||!out||!entry||!name)return IFS_FS_INVALID;
    n=length(path,BOOT_V2_PATH_BYTES);
    if(n==BOOT_V2_PATH_BYTES)return IFS_FS_INVALID;
    rc=boot_v2_stat_entry(core,v,path,entry,name);
    if(rc==IFS_FS_OK&&entry->type!=IFS_FS_ENTRY_LINK){copy(out,path,n+1);return rc;}
    if(!meta||!meta->readlink||!(meta->header.capabilities&IFS_FS_META_READLINK))
        return rc==IFS_FS_OK?IFS_FS_UNSUPPORTED:rc;
    if(rc!=IFS_FS_OK&&rc!=IFS_FS_NOT_FOUND&&rc!=IFS_FS_UNSUPPORTED&&rc!=IFS_FS_INVALID)
        return rc;
    /* Restart at root; resolve each component before interpreting '..'.
     * Reinsert a link target ahead of the unconsumed suffix, preserving the
     * containing directory for relative links. No host path operations. */
    copy(pending,path,n+1);out[0]='/';out[1]=0;
    while(at<n){
        size_t start,end,old=used;
        while(at<n&&pending[at]=='/')++at;
        if(at==n)break;
        start=at;
        while(at<n&&pending[at]!='/')++at;
        end=at;
        if(end-start==1&&pending[start]=='.')continue;
        if(end-start==2&&pending[start]=='.'&&pending[start+1]=='.'){
            parent(out,&used);continue;
        }
        if(used>1){
            if(used+1>=BOOT_V2_PATH_BYTES)return IFS_FS_INVALID;
            out[used++]='/';
        }
        if(end-start>=BOOT_V2_PATH_BYTES-used)return IFS_FS_INVALID;
        copy(out+used,pending+start,end-start);used+=end-start;out[used]=0;
        rc=boot_v2_stat_entry(core,v,out,entry,name);
        if(rc!=IFS_FS_OK)return rc;
        if(entry->type==IFS_FS_ENTRY_LINK){
            uint32_t bytes=0;size_t rest=n-at;
            if(++links>LINK_LIMIT)return IFS_FS_CORRUPT;
            rc=meta->readlink(v,out,target,sizeof(target),&bytes);
            if(rc!=IFS_FS_OK)return rc;
            if(!link_target_valid(target,bytes)||bytes>=BOOT_V2_PATH_BYTES-rest)
                return IFS_FS_CORRUPT;
            /* target and pending are distinct; copying the suffix first
             * avoids overlap when the replacement changes its length. */
            copy(target+bytes,pending+at,rest);
            n=bytes+rest;target[n]=0;
            if(target[0]=='/')used=1;else used=old;
            out[used]=0;copy(pending,target,n+1);at=0;
            continue;
        }
        if(at<n&&entry->type!=IFS_FS_ENTRY_DIRECTORY)return IFS_FS_NOT_FOUND;
    }
    rc=boot_v2_stat_entry(core,v,out,entry,name);
    if(rc==IFS_FS_OK&&entry->type==IFS_FS_ENTRY_LINK)return IFS_FS_CORRUPT;
    return rc;
}
