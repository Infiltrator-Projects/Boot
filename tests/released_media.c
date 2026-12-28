/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise one already authenticated hosted Common V2 module. Writes go only to a
 * newly-created regular file. --exchange starts it from a read-only image.
 * Check persistent namespace changes and file contents after closing the writer.
 */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <infiltratr/filesystem_module_v2.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>
#include "released_sysv.h"

typedef struct {
    int fd;
    uint64_t bytes, reads, writes;
    uint32_t sector;
    int violation;
} Disk;

static int transfer(Disk *d,uint64_t at,void *buf,uint32_t n,int writing)
{
    if(!buf || !n || at>d->bytes || n>d->bytes-at || at%d->sector ||
       n%d->sector || n>1048576u) {
        d->violation=1;
        return -1;
    }
    if(writing)++d->writes;else ++d->reads;
    const ssize_t done=writing ? pwrite(d->fd,buf,n,(off_t)at)
                               : pread(d->fd,buf,n,(off_t)at);
    return done==(ssize_t)n?0:-1;
}
static int read_at(void *d,uint64_t at,void *buf,uint32_t n)
{return transfer(d,at,buf,n,0);}
static int write_at(void *d,uint64_t at,const void *buf,uint32_t n)
{return transfer(d,at,(void *)buf,n,1);}
static int flush(void *d){return fdatasync(((Disk *)d)->fd);}
static void *allocate(void *d,size_t n){(void)d;return malloc(n);}
static void release(void *d,void *p){(void)d;free(p);}
static int entropy(void *d,void *buf,uint32_t n)
{
    (void)d;
    unsigned char *p=buf;
    while(n) {
        ssize_t done=getrandom(p,n,0);
        if(done<0 && errno==EINTR)continue;
        if(done<=0)return -1;
        p+=done;n-=(uint32_t)done;
    }
    return 0;
}
static uint64_t now(clockid_t id)
{
    struct timespec t;
    if(clock_gettime(id,&t))abort();
    return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;
}
static uint64_t mono(void *ctx){(void)ctx;return now(CLOCK_MONOTONIC);}
static uint64_t real(void *ctx){(void)ctx;return now(CLOCK_REALTIME);}
#define TRY(name,op) do { int rc_=(op); \
    if(rc_ || d.violation){printf("FAILED:%s:%d:%d\n",name,rc_,d.violation);return 1;} \
    printf("%s ",name); } while(0)
int main(int argc,char **argv)
{
    int exchange=argc>1&&!strcmp(argv[1],"--exchange");
    const char *seed=NULL;
    if(exchange){
        if(argc<9)return 2;
        seed=argv[2];argv+=2;argc-=2;
    }
    if(argc<7 || (argc-5)%2)return 2;
    /* MODULE ID SECTOR NEW_IMAGE [VOLUME_PATH PAYLOAD]... */
    setvbuf(stdout,NULL,_IONBF,0);
    const uint32_t sector=(uint32_t)strtoul(argv[3],NULL,10);
    if(sector!=512 && sector!=4096)return 2;
    const uint32_t physical=!strcmp(argv[3],"512e")?4096u:sector;
    printf("logical=%u physical=%u ",sector,physical);
    void *so=dlopen(argv[1],RTLD_LOCAL|RTLD_NOW);
    if(!so){fprintf(stderr,"%s\n",dlerror());return 2;}
    void *sym=dlsym(so,IFS_FS_COMMON_EXPORT_V2);
    IfsFsModuleApiEntryV2 entry=NULL;
    if(!sym || sizeof entry != sizeof sym)return 2;
    memcpy(&entry,&sym,sizeof entry);
    const IfsFsModuleApiV2 *api=entry();
    if(!ifs_fs_api_v2_valid(api,argv[2])){
        fprintf(stderr,"Unexpected module %s\n",api && api->format_id?api->format_id:"(null)");return 2;
    }
    const IfsFsCoreOpsV2 *c=(const void *)ifs_fs_group_v2(api,IFS_FS_GROUP_CORE);
    const IfsFsVolumeOpsV2 *v=(const void *)ifs_fs_group_v2(api,IFS_FS_GROUP_VOLUME);
    const IfsFsFormatProfileOpsV2 *f=(const void *)ifs_fs_group_v2(api,IFS_FS_GROUP_FORMAT_PROFILE);
    int fd=open(argv[4],O_CREAT|O_EXCL|O_RDWR|O_CLOEXEC,0600);
    if(fd<0){perror(argv[4]);return 2;}
    Disk d={.fd=fd,.sector=sector};
    IfsFsFormatProfileV2 p={.structure_bytes=sizeof p};
    const int can_format=f && f->get_default && v && v->format;
    printf("caps=%" PRIx64 " ",c->header.capabilities);
    if(can_format) {
        TRY("profile",f->get_default(&p));
        if(!ifs_fs_format_profile_v2_valid(&p))return 2;
        d.bytes=p.recommended_bytes;
        if(!strcmp(argv[2],"cpm")){
            const unsigned input=media_variant(argv[2]);
            if(input==2 || input==6)d.bytes=720u*1024u;
        }
        if(getenv("BOOT_LARGE_PAYLOAD")&&d.bytes<(UINT64_C(48)<<20)&&
           (!p.maximum_bytes||p.maximum_bytes>=(UINT64_C(48)<<20)))
            d.bytes=UINT64_C(48)<<20;
        printf("min=%" PRIu64 " bytes=%" PRIu64 " max=%" PRIu64 " ",p.minimum_bytes,d.bytes,p.maximum_bytes);
    }
    if(exchange){
        struct stat st;
        int src=open(seed,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
        if(src<0||fstat(src,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size%sector)return 2;
        d.bytes=(uint64_t)st.st_size;
        unsigned char buf[65536];
        /* New exclusive files read as zero in holes. Preserve sparse
         * disk images and the exact end of the final empty range. */
        static const unsigned char zeros[65536];
        for(uint64_t off=0;off<d.bytes;){
            size_t n=d.bytes-off<sizeof buf?(size_t)(d.bytes-off):sizeof buf;
            if(pread(src,buf,n,(off_t)off)!=(ssize_t)n||
               (memcmp(buf,zeros,n)&&pwrite(fd,buf,n,(off_t)off)!=(ssize_t)n))return 2;
            off+=n;
        }
        if(close(src))return 2;
        printf("seed_bytes=%" PRIu64 " ",d.bytes);
    }
    if(!d.bytes || d.bytes>INT64_MAX || d.bytes%sector ||
       ftruncate(d.fd,(off_t)d.bytes))return 2;
    IfsFsHostRuntimeV2 h={.abi_version=2,.structure_bytes=sizeof h,
        .capabilities=IFS_FS_HOST_READ_ONLY|IFS_FS_HOST_CLOCK,.context=&d,
        .volume_bytes=d.bytes,.logical_sector_bytes=sector,.physical_sector_bytes=physical,
        .maximum_transfer_bytes=1048576,.read_at=read_at,.allocate=allocate,.release=release,
        .monotonic_ns=mono,.realtime_ns=real,.random_bytes=entropy};
    if(!ifs_fs_host_v2_valid(&h))return 2;
    uint32_t variant=0;
    if(exchange){
        TRY("probe-existing",c->probe(&h,&variant));
        if(d.writes)return 1;
    }else{
        int blank=c->probe(&h,&variant);
        if(blank!=IFS_FS_NOT_FOUND || d.writes || d.violation){
            printf("FAILED:blank:%d:%d\n",blank,d.violation);return 1;
        }
        printf("blank=%d reads=%" PRIu64 " ",blank,d.reads);
        if(!can_format){puts("NO_DEFAULT_FORMAT");return 3;}
    }
    h.write_at=write_at;h.flush=flush;
    h.capabilities=IFS_FS_HOST_CLOCK|IFS_FS_HOST_EXCLUSIVE|IFS_FS_HOST_DURABLE;
    const unsigned selector=sysv_selector(argv[2]);
    const unsigned alternate=media_variant(argv[2]);
    /* Stable 16-byte HFS+ formatter-options prefix. Journal length zero
     * selects the native default. Drop the options before first probe. */
    struct { uint32_t size,flags;uint64_t journal_bytes; } hfs={16,0,0};
    if(alternate){
        if(exchange || selector)return 2;
        p.format_variant=alternate;
        p.probe_variant=media_probe_id(argv[2],alternate);
        if(!strcmp(argv[2],"hfsplus") && alternate==5){
            const char *value=getenv("BOOT_TEST_FORMAT_VARIANT");
            if(strchr(value,'j'))hfs.flags|=1u;
            if(strchr(value,'f'))hfs.flags|=2u;
            if(hfs.flags){
                h.options_format_id="hfsplus";
                h.options_data=&hfs;
                h.options_bytes=sizeof hfs;
            }
        }
    }
    if(selector){
        if(exchange)return 2;
        sysv_options(&h,selector);
        p.format_variant=selector;
        p.probe_variant=sysv_probe_id(selector);
        p.flags&=~IFS_FS_FORMAT_ACCEPTS_LABEL;
    }
    if(!exchange){
        TRY("format",v->format(&h,p.format_variant,
                               (p.flags&IFS_FS_FORMAT_ACCEPTS_LABEL)?"QA":NULL,0));
        if(!d.writes)return 1;
        if(alternate==30){
            unsigned char magic[2];
            unsigned expected=!strcmp(argv[2],"minix1")?0x138fu:0x2478u;
            if(pread(fd,magic,sizeof magic,1024+16)!=(ssize_t)sizeof magic||
               (magic[0]|(unsigned)magic[1]<<8)!=expected)return 1;
        }
        if(!strcmp(argv[2],"cpm")){
            unsigned char dir[128];
            const off_t base=(alternate==2||alternate==6)?9216:4608;
            if(pread(fd,dir,sizeof dir,base)!=(ssize_t)sizeof dir||
               dir[0]!=0x20||dir[12]!=(alternate>=5?17:1)||
               dir[96]!=(alternate>=5?0x21:0xe5))return 1;
        }
        if(alternate && !strcmp(argv[2],"hfsplus")){
            unsigned char vh[8];
            if(pread(fd,vh,sizeof vh,1024)!=(ssize_t)sizeof vh || vh[0]!='H' ||
               vh[1]!=(alternate==5?'X':'+') || vh[3]!=alternate ||
               !!(vh[6]&0x20u)!=!!(hfs.flags&1u))return 1;
            h.options_format_id=NULL;
            h.options_data=NULL;
            h.options_bytes=0;
        }
        TRY("probe",c->probe(&h,&variant));
        if(variant!=p.probe_variant)return 1;
    }
    if(!strcmp(api->format_id,"swap") || !strcmp(api->format_id,"swap0")){
        if(c->mount||c->header.capabilities!=IFS_FS_CORE_PROBE||p.layout!=IFS_FS_LAYOUT_NO_NAMESPACE)return 1;
        puts("swap signature PASS");close(fd);return dlclose(so)!=0;
    }
    if((c->header.capabilities&IFS_FS_CORE_ALL)!=IFS_FS_CORE_ALL)return 1;
    IfsFsVolumeInfoV2 info={.structure_bytes=sizeof info};
    void *vol=NULL;
    unsigned char part[65536],actual[sizeof part];
    for(int reading=0;reading<=1;++reading){
        if(reading){
            h.capabilities=IFS_FS_HOST_READ_ONLY|IFS_FS_HOST_CLOCK;
            h.write_at=NULL;
            h.flush=NULL;
        }
        vol=NULL;
        info=(IfsFsVolumeInfoV2){.structure_bytes=sizeof info};
        TRY("mount",c->mount(&h,&vol,&info));
        if(alternate){
            unsigned block=media_block_bytes(argv[2],alternate);
            if(info.variant!=p.probe_variant || (block && info.block_bytes!=block))return 1;
            if(alternate==30&&info.max_name_bytes!=30)return 1;
        }
        /* The signed loader is two levels down on the Amiga PFS and
         * SmartFilesystem profiles. Only initialise freshly formatted media. */
        if(!exchange&&!strcmp(argv[5],"/EFI/BOOT/KERNEL.EFI")){
            if(strcmp(argv[2],"ofs")&&strcmp(argv[2],"ffs")&&
               strcmp(argv[2],"pfs3")&&strcmp(argv[2],"sfs")&&strcmp(argv[2],"sfs2"))return 1;
            const char *dirs[]={"/EFI","/EFI/BOOT"};
            for(unsigned i=0;i<2;i++){
                if(!reading)TRY("mkdir",c->create(vol,dirs[i],IFS_FS_ENTRY_DIRECTORY));
                char dirname[32];
                IfsFsEntryV2 dir={.structure_bytes=sizeof dir,.name=dirname,.name_capacity=sizeof dirname};
                TRY("directory",c->stat(vol,dirs[i],&dir));
                if(dir.type!=IFS_FS_ENTRY_DIRECTORY)return 1;
            }
            /* Resolve the actual EFI payload beyond the first directory
             * block. PFS has 1004 entry bytes per DB and SFS has 4072
             * per OBJC. The preceding entries have 107-byte native names. */
            unsigned preceding=!strcmp(argv[2],"pfs3")?8u:
                (!strcmp(argv[2],"sfs")||!strcmp(argv[2],"sfs2"))?31u:0u;
            if(preceding){
                if(!reading){
                    char path[118]="/EFI/BOOT/";
                    memset(path+10,'X',107);path[117]=0;
                    for(unsigned j=0;j<preceding;j++){
                        path[10]=(char)('A'+j/26);path[11]=(char)('A'+j%26);
                        TRY("directory-growth",c->create(vol,path,IFS_FS_ENTRY_FILE));
                    }
                }else{
                    char leaf[128];
                    IfsFsEntryV2 item={.structure_bytes=sizeof item,.name=leaf,.name_capacity=sizeof leaf};
                    TRY("kernel-position",c->directory_entry(vol,"/EFI/BOOT",preceding,&item));
                    if(item.type!=IFS_FS_ENTRY_FILE||strcmp(leaf,"KERNEL.EFI"))return 1;
                    printf("CHAINED_BOOT_DIRECTORY_PASS %s preceding=%u ",argv[2],preceding);
                }
            }
        }
        for(int i=5;i<argc;i+=2){
            const char *path=argv[i];
            FILE *src=fopen(argv[i+1],"rb");
            if(!src || path[0]!='/')return 2;
            if(!reading){
                if(exchange && i==5){
                    char leaf[1024];
                    IfsFsEntryV2 old={.structure_bytes=sizeof old,.name=leaf,.name_capacity=sizeof leaf};
                    TRY("preexisting",c->stat(vol,path,&old));
                    if(old.type!=IFS_FS_ENTRY_FILE)return 1;
                }else TRY("create",c->create(vol,path,IFS_FS_ENTRY_FILE));
            }
            uint64_t off=0;
            size_t n;
            while((n=fread(part,1,sizeof part,src))){
                int rc=reading ? c->read(vol,path,off,actual,n) :
                    c->write(vol,path,off,part,n);
                if(rc||d.violation||(reading&&memcmp(actual,part,n))){
                    fprintf(stderr,"payload %s at %" PRIu64 " length %zu, %s rc=%d\n",
                        path,off,n,reading?"read":"write",rc);
                    return 1;
                }
                off+=n;
            }
            if(!off||ferror(src)||fclose(src))return 2;
            char name[1024];
            IfsFsEntryV2 e={.structure_bytes=sizeof e,.name=name,.name_capacity=sizeof name};
            TRY("stat",c->stat(vol,path,&e));
            if(e.type!=IFS_FS_ENTRY_FILE||e.size_bytes!=off){
                fprintf(stderr,"length %" PRIu64 " expected %" PRIu64 "\n",e.size_bytes,off);
                return 1;
            }
            if(alternate && !strcmp(argv[2],"hfsplus") && !strcmp(path,"/KERNEL.EFI")){
                IfsFsEntryV2 lower={.structure_bytes=sizeof lower,.name=name,.name_capacity=sizeof name};
                int rc=c->stat(vol,"/kernel.efi",&lower);
                const int folds=alternate==4 || (hfs.flags&2u);
                if(folds ? (rc!=IFS_FS_OK || lower.size_bytes!=off) : rc!=IFS_FS_NOT_FOUND){
                    fprintf(stderr,"HFS name comparison mismatch selector=%u flags=%u rc=%d\n",
                            alternate,hfs.flags,rc);
                    return 1;
                }
            }
            printf("%s=%" PRIu64 " ",path,off);
        }
        TRY("unmount",c->unmount(vol));
        if(!reading && fdatasync(fd))return 2;
    }
    puts("readback PASS");
    return close(fd)||dlclose(so);
}
