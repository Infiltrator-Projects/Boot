/*
 * BOOT / EXT2 read path
 *
 * EXT2-family read-only inode and block mapping.
 *
 * Superblock feature bits select support before directory traversal.
 * Indirect pointers and symlink contents originate from disk metadata.
 */

/*
 * BOOT / EXT2 structures
 *
 * EXT2 FSW backend state, inode and dnode declarations.
 *
 * Filesystem block numbers, indirect pointers and inode geometry are read
 * from disk; callers must not treat these as validated after only checking
 * the superblock magic.
 */

#ifndef _FSW_EXT2_H_
#define _FSW_EXT2_H_

#define VOLSTRUCTNAME fsw_ext2_volume
#define DNODESTRUCTNAME fsw_ext2_dnode
#include "fsw_core.h"

/*
 * BOOT / EXT2 disk format
 *
 * Packed EXT2 on-disk superblock, inode, group descriptor and directory
 * layouts.
 *
 * Field widths and offsets are filesystem ABI, not user-facing data
 * structures. Arithmetic using on-disk counts and block sizes requires
 * validation before allocation, division or physical reads.
 */

#ifndef _FSW_EXT2_DISK_H_
#define _FSW_EXT2_DISK_H_

typedef fsw_s8  __s8;
typedef fsw_u8  __u8;
typedef fsw_s16 __s16;
typedef fsw_u16 __u16;
typedef fsw_s32 __s32;
typedef fsw_u32 __u32;
typedef fsw_s64 __s64;
typedef fsw_u64 __u64;

typedef __u16   __le16;
typedef __u32   __le32;
typedef __u64   __le64;

#define EXT2_BAD_INO             1       
#define EXT2_ROOT_INO            2       
#define EXT2_BOOT_LOADER_INO     5       
#define EXT2_UNDEL_DIR_INO       6       

#define EXT2_SUPER_MAGIC        0xEF53

#define EXT2_MIN_BLOCK_SIZE             1024
#define EXT2_MAX_BLOCK_SIZE             4096
#define EXT2_MIN_BLOCK_LOG_SIZE           10
#define EXT2_BLOCK_SIZE(s)              (EXT2_MIN_BLOCK_SIZE << (s)->s_log_block_size)
#define EXT2_ADDR_PER_BLOCK(s)          (EXT2_BLOCK_SIZE(s) / sizeof (__u32))
#define EXT2_BLOCK_SIZE_BITS(s)         ((s)->s_log_block_size + 10)
#define EXT2_INODE_SIZE(s)      (((s)->s_rev_level == EXT2_GOOD_OLD_REV) ? \
                                 EXT2_GOOD_OLD_INODE_SIZE : \
                                 (s)->s_inode_size)
#define EXT2_FIRST_INO(s)       (((s)->s_rev_level == EXT2_GOOD_OLD_REV) ? \
                                 EXT2_GOOD_OLD_FIRST_INO : \
                                 (s)->s_first_ino)
/*
 * bg_inode_table is the starting filesystem block of the group's inode array.
 * The group's bitmap fields locate allocation data. They are separate from
 * the table address used on the file lookup path.
 */
struct ext2_group_desc
{
    __le32  bg_block_bitmap;         
    __le32  bg_inode_bitmap;         
    __le32  bg_inode_table;          
    __le16  bg_free_blocks_count;    
    __le16  bg_free_inodes_count;    
    __le16  bg_used_dirs_count;      
    __le16  bg_pad;
    __le32  bg_reserved[3];
};

#define EXT2_BLOCKS_PER_GROUP(s)       ((s)->s_blocks_per_group)
#define EXT2_DESC_PER_BLOCK(s)         (EXT2_BLOCK_SIZE(s) / sizeof (struct ext2_group_desc))
#define EXT2_INODES_PER_GROUP(s)       ((s)->s_inodes_per_group)

#define EXT2_NDIR_BLOCKS                12
#define EXT2_IND_BLOCK                  EXT2_NDIR_BLOCKS
#define EXT2_DIND_BLOCK                 (EXT2_IND_BLOCK + 1)
#define EXT2_TIND_BLOCK                 (EXT2_DIND_BLOCK + 1)
#define EXT2_N_BLOCKS                   (EXT2_TIND_BLOCK + 1)

#define EXT2_SECRM_FL                   0x00000001  
#define EXT2_UNRM_FL                    0x00000002  
#define EXT2_COMPR_FL                   0x00000004  
#define EXT2_SYNC_FL                    0x00000008  
#define EXT2_IMMUTABLE_FL               0x00000010  
#define EXT2_APPEND_FL                  0x00000020  
#define EXT2_NODUMP_FL                  0x00000040  
#define EXT2_NOATIME_FL                 0x00000080  

#define EXT2_DIRTY_FL                   0x00000100
#define EXT2_COMPRBLK_FL                0x00000200  
#define EXT2_NOCOMP_FL                  0x00000400  
#define EXT2_ECOMPR_FL                  0x00000800  

#define EXT2_BTREE_FL                   0x00001000  
#define EXT2_INDEX_FL                   0x00001000  
#define EXT2_IMAGIC_FL                  0x00002000  
#define EXT2_JOURNAL_DATA_FL            0x00004000  
#define EXT2_NOTAIL_FL                  0x00008000  
#define EXT2_DIRSYNC_FL                 0x00010000  
#define EXT2_TOPDIR_FL                  0x00020000  
#define EXT2_RESERVED_FL                0x80000000  

#define EXT2_FL_USER_VISIBLE            0x0003DFFF  
#define EXT2_FL_USER_MODIFIABLE         0x000380FF  

struct ext2_inode {
    __le16  i_mode;          
    __le16  i_uid;           
    __le32  i_size;          
    __le32  i_atime;         
    __le32  i_ctime;         
    __le32  i_mtime;         
    __le32  i_dtime;         
    __le16  i_gid;           
    __le16  i_links_count;   
    __le32  i_blocks;        
    __le32  i_flags;         
    union {
        struct {
            __le32  l_i_reserved1;
        } linux1;
        struct {
            __le32  h_i_translator;
        } hurd1;
        struct {
            __le32  m_i_reserved1;
        } masix1;
    } osd1;                          
    __le32  i_block[EXT2_N_BLOCKS]; 
    __le32  i_generation;    
    __le32  i_file_acl;      
    __le32  i_dir_acl;       
    __le32  i_faddr;         
    union {
        struct {
            __u8    l_i_frag;        
            __u8    l_i_fsize;       
            __u16   i_pad1;
            __le16  l_i_uid_high;    
            __le16  l_i_gid_high;    
            __u32   l_i_reserved2;
        } linux2;
        struct {
            __u8    h_i_frag;        
            __u8    h_i_fsize;       
            __le16  h_i_mode_high;
            __le16  h_i_uid_high;
            __le16  h_i_gid_high;
            __le32  h_i_author;
        } hurd2;
        struct {
            __u8    m_i_frag;        
            __u8    m_i_fsize;       
            __u16   m_pad1;
            __u32   m_i_reserved2[2];
        } masix2;
    } osd2;                          
};

#define i_size_high     i_dir_acl

struct ext2_super_block {
    __le32  s_inodes_count;          
    __le32  s_blocks_count;          
    __le32  s_r_blocks_count;        
    __le32  s_free_blocks_count;     
    __le32  s_free_inodes_count;     
    __le32  s_first_data_block;      
    __le32  s_log_block_size;        
    __le32  s_log_frag_size;         
    __le32  s_blocks_per_group;      
    __le32  s_frags_per_group;       
    __le32  s_inodes_per_group;      
    __le32  s_mtime;                 
    __le32  s_wtime;                 
    __le16  s_mnt_count;             
    __le16  s_max_mnt_count;         
    __le16  s_magic;                 
    __le16  s_state;                 
    __le16  s_errors;                
    __le16  s_minor_rev_level;       
    __le32  s_lastcheck;             
    __le32  s_checkinterval;         
    __le32  s_creator_os;            
    __le32  s_rev_level;             
    __le16  s_def_resuid;            
    __le16  s_def_resgid;            

    __le32  s_first_ino;             
    __le16  s_inode_size;            
    __le16  s_block_group_nr;        
    __le32  s_feature_compat;        
    __le32  s_feature_incompat;      
    __le32  s_feature_ro_compat;     
    __u8    s_uuid[16];              
    char    s_volume_name[16];       
    char    s_last_mounted[64];      
    __le32  s_algorithm_usage_bitmap;  

    __u8    s_prealloc_blocks;       
    __u8    s_prealloc_dir_blocks;   
    __u16   s_padding1;

    __u8    s_journal_uuid[16];      
    __u32   s_journal_inum;          
    __u32   s_journal_dev;           
    __u32   s_last_orphan;           
    __u32   s_hash_seed[4];          
    __u8    s_def_hash_version;      
    __u8    s_reserved_char_pad;
    __u16   s_reserved_word_pad;
    __le32  s_default_mount_opts;
    __le32  s_first_meta_bg;         
    __u32   s_reserved[190];         
};

#define EXT2_GOOD_OLD_REV       0        
#define EXT2_DYNAMIC_REV        1        

#define EXT2_CURRENT_REV        EXT2_GOOD_OLD_REV
#define EXT2_MAX_SUPP_REV       EXT2_DYNAMIC_REV

#define EXT2_GOOD_OLD_INODE_SIZE 128

#define EXT2_HAS_COMPAT_FEATURE(sb,mask)                        \
        ( EXT2_SB(sb)->s_es->s_feature_compat & cpu_to_le32(mask) )
#define EXT2_HAS_RO_COMPAT_FEATURE(sb,mask)                     \
        ( EXT2_SB(sb)->s_es->s_feature_ro_compat & cpu_to_le32(mask) )
#define EXT2_HAS_INCOMPAT_FEATURE(sb,mask)                      \
        ( EXT2_SB(sb)->s_es->s_feature_incompat & cpu_to_le32(mask) )
#define EXT2_SET_COMPAT_FEATURE(sb,mask)                        \
        EXT2_SB(sb)->s_es->s_feature_compat |= cpu_to_le32(mask)
#define EXT2_SET_RO_COMPAT_FEATURE(sb,mask)                     \
        EXT2_SB(sb)->s_es->s_feature_ro_compat |= cpu_to_le32(mask)
#define EXT2_SET_INCOMPAT_FEATURE(sb,mask)                      \
        EXT2_SB(sb)->s_es->s_feature_incompat |= cpu_to_le32(mask)
#define EXT2_CLEAR_COMPAT_FEATURE(sb,mask)                      \
        EXT2_SB(sb)->s_es->s_feature_compat &= ~cpu_to_le32(mask)
#define EXT2_CLEAR_RO_COMPAT_FEATURE(sb,mask)                   \
        EXT2_SB(sb)->s_es->s_feature_ro_compat &= ~cpu_to_le32(mask)
#define EXT2_CLEAR_INCOMPAT_FEATURE(sb,mask)                    \
        EXT2_SB(sb)->s_es->s_feature_incompat &= ~cpu_to_le32(mask)

#define EXT2_FEATURE_COMPAT_DIR_PREALLOC        0x0001
#define EXT2_FEATURE_COMPAT_IMAGIC_INODES       0x0002
#define EXT3_FEATURE_COMPAT_HAS_JOURNAL         0x0004
#define EXT2_FEATURE_COMPAT_EXT_ATTR            0x0008
#define EXT2_FEATURE_COMPAT_RESIZE_INO          0x0010
#define EXT2_FEATURE_COMPAT_DIR_INDEX           0x0020
#define EXT2_FEATURE_COMPAT_ANY                 0xffffffff

#define EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER     0x0001
#define EXT2_FEATURE_RO_COMPAT_LARGE_FILE       0x0002
#define EXT2_FEATURE_RO_COMPAT_BTREE_DIR        0x0004
#define EXT2_FEATURE_RO_COMPAT_ANY              0xffffffff

#define EXT2_FEATURE_INCOMPAT_COMPRESSION       0x0001
#define EXT2_FEATURE_INCOMPAT_FILETYPE          0x0002
#define EXT3_FEATURE_INCOMPAT_RECOVER           0x0004
#define EXT3_FEATURE_INCOMPAT_JOURNAL_DEV       0x0008
#define EXT2_FEATURE_INCOMPAT_META_BG           0x0010
#define EXT2_FEATURE_INCOMPAT_ANY               0xffffffff

#define EXT2_NAME_LEN 255

struct ext2_dir_entry {
    __le32  inode;                   
    __le16  rec_len;                 
    __u8    name_len;                
    __u8    file_type;
    char    name[EXT2_NAME_LEN];     
};

enum {
    EXT2_FT_UNKNOWN,
    EXT2_FT_REG_FILE,
    EXT2_FT_DIR,
    EXT2_FT_CHRDEV,
    EXT2_FT_BLKDEV,
    EXT2_FT_FIFO,
    EXT2_FT_SOCK,
    EXT2_FT_SYMLINK,
    EXT2_FT_MAX
};

#endif

#define EXT2_SUPERBLOCK_BLOCKSIZE  1024

#define EXT2_SUPERBLOCK_BLOCKNO       1

struct fsw_ext2_volume {
    struct fsw_volume g;             

    struct ext2_super_block *sb;     
    /*
     * One entry per block group gives the physical start of its inode table.
     * inode_size then determines both which table block contains an inode and
     * its byte offset within that block.
     */
    fsw_u32     *inotab_bno;         
    fsw_u32     ind_bcnt;            
    fsw_u32     dind_bcnt;           
    fsw_u32     inode_size;          
};

struct fsw_ext2_dnode {
    struct fsw_dnode g;              

    struct ext2_inode *raw;          
};

#endif

static fsw_status_t fsw_ext2_volume_mount(struct fsw_ext2_volume *vol);
static void         fsw_ext2_volume_free(struct fsw_ext2_volume *vol);
static fsw_status_t fsw_ext2_volume_stat(struct fsw_ext2_volume *vol, struct fsw_volume_stat *sb);

static fsw_status_t fsw_ext2_dnode_fill(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno);
static void         fsw_ext2_dnode_free(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno);
/* Translate inode block accounting, timestamps and mode into generic FSW
 * statistics. EXT2 i_blocks counts 512-byte sectors, regardless of mounted
 * filesystem block size. No separate allocation bitmap audit is performed.
 */
static fsw_status_t fsw_ext2_dnode_stat(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                        struct fsw_dnode_stat *sb);
static fsw_status_t fsw_ext2_get_extent(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                        struct fsw_extent *extent);

static fsw_status_t fsw_ext2_dir_lookup(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                        struct fsw_string *lookup_name, struct fsw_ext2_dnode **child_dno);
static fsw_status_t fsw_ext2_dir_read(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                      struct fsw_shandle *shand, struct fsw_ext2_dnode **child_dno);
static fsw_status_t fsw_ext2_read_dentry(struct fsw_shandle *shand, struct ext2_dir_entry *entry);

static fsw_status_t fsw_ext2_readlink(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                      struct fsw_string *link);

struct fsw_fstype_table   FSW_FSTYPE_TABLE_NAME(ext2) = {
    { FSW_STRING_TYPE_ISO88591, 4, 4, "ext2" },
    sizeof(struct fsw_ext2_volume),
    sizeof(struct fsw_ext2_dnode),

    fsw_ext2_volume_mount,
    fsw_ext2_volume_free,
    fsw_ext2_volume_stat,
    fsw_ext2_dnode_fill,
    fsw_ext2_dnode_free,
    fsw_ext2_dnode_stat,
    fsw_ext2_get_extent,
    fsw_ext2_dir_lookup,
    fsw_ext2_dir_read,
    fsw_ext2_readlink,
};

/*
 * Checks EXT2 superblock signature/revision and incompatible features,
 * then obtains inode-group table locations and creates the root dnode.
 * Validate on-disk block size and inode allocation-group geometry before
 * computing the inode-group count or dividing by the inode record size.
 * Malformed superblock fields must fail the mount, not reach arithmetic with
 * a zero divisor or an invalid shift count.
 */
static fsw_status_t fsw_ext2_volume_mount(struct fsw_ext2_volume *vol)
{
    fsw_status_t    status;
    void            *buffer;
    fsw_u32         blocksize;
    fsw_u32         groupcnt, groupno, gdesc_per_block, gdesc_bno, gdesc_index;
    struct ext2_group_desc *gdesc;
    int             i;
    struct fsw_string s;

    status = fsw_alloc(sizeof(struct ext2_super_block), &vol->sb);
    if (status)
        return status;

    fsw_set_blocksize(vol, EXT2_SUPERBLOCK_BLOCKSIZE, EXT2_SUPERBLOCK_BLOCKSIZE);
    status = fsw_block_get(vol, EXT2_SUPERBLOCK_BLOCKNO, 0, &buffer);
    if (status)
        return status;
    fsw_memcpy(vol->sb, buffer, sizeof(struct ext2_super_block));
    fsw_block_release(vol, EXT2_SUPERBLOCK_BLOCKNO, buffer);

    if (vol->sb->s_magic != EXT2_SUPER_MAGIC)
        return FSW_UNSUPPORTED;
    if (vol->sb->s_rev_level != EXT2_GOOD_OLD_REV &&
        vol->sb->s_rev_level != EXT2_DYNAMIC_REV)
        return FSW_UNSUPPORTED;
    if (vol->sb->s_rev_level == EXT2_DYNAMIC_REV &&
        (vol->sb->s_feature_incompat & ~(EXT2_FEATURE_INCOMPAT_FILETYPE | EXT3_FEATURE_INCOMPAT_RECOVER)))
        return FSW_UNSUPPORTED;

    // EXT2 supports 1, 2 and 4 KiB blocks in this implementation. Check
    // the exponent before the EXT2_BLOCK_SIZE macro shifts by that amount.
    if (vol->sb->s_log_block_size > 2)
        return FSW_UNSUPPORTED;

    if (vol->sb->s_inodes_per_group == 0 ||
        vol->sb->s_inodes_count < EXT2_ROOT_INO)
        return FSW_VOLUME_CORRUPTED;

    blocksize = EXT2_BLOCK_SIZE(vol->sb);
    vol->inode_size = EXT2_INODE_SIZE(vol->sb);
    if (vol->inode_size < EXT2_GOOD_OLD_INODE_SIZE ||
        vol->inode_size > blocksize ||
        (blocksize % vol->inode_size) != 0)
        return FSW_VOLUME_CORRUPTED;

    fsw_set_blocksize(vol, blocksize, blocksize);

    vol->ind_bcnt = EXT2_ADDR_PER_BLOCK(vol->sb);
    vol->dind_bcnt = vol->ind_bcnt * vol->ind_bcnt;

    for (i = 0; i < 16; i++)
        if (vol->sb->s_volume_name[i] == 0)
            break;
    s.type = FSW_STRING_TYPE_ISO88591;
    s.size = s.len = i;
    s.data = vol->sb->s_volume_name;
    status = fsw_strdup_coerce(&vol->g.label, vol->g.host_string_type, &s);
    if (status)
        return status;

    groupcnt = ((vol->sb->s_inodes_count - 2) / vol->sb->s_inodes_per_group) + 1;
    gdesc_per_block = (vol->g.phys_blocksize / sizeof(struct ext2_group_desc));

    status = fsw_alloc(sizeof(fsw_u32) * groupcnt, &vol->inotab_bno);
    if (status)
        return status;
    for (groupno = 0; groupno < groupcnt; groupno++) {

        gdesc_bno = (vol->sb->s_first_data_block + 1) + groupno / gdesc_per_block;
        gdesc_index = groupno % gdesc_per_block;
        status = fsw_block_get(vol, gdesc_bno, 1, (void **)&buffer);
        if (status)
            return status;
        gdesc = ((struct ext2_group_desc *)(buffer)) + gdesc_index;
        vol->inotab_bno[groupno] = gdesc->bg_inode_table;
        fsw_block_release(vol, gdesc_bno, buffer);
    }

    status = fsw_dnode_create_root(vol, EXT2_ROOT_INO, &vol->g.root);
    if (status)
        return status;

    FSW_MSG_DEBUG((FSW_MSGSTR("fsw_ext2_volume_mount: success, blocksize %d\n"), blocksize));

    return FSW_SUCCESS;
}

static void fsw_ext2_volume_free(struct fsw_ext2_volume *vol)
{
    if (vol->sb)
        fsw_free(vol->sb);
    if (vol->inotab_bno)
        fsw_free(vol->inotab_bno);
}

/*
 * Convert superblock total/free block counters to bytes using the
 * active block size. This does not check allocation bitmap consistency.
 */
static fsw_status_t fsw_ext2_volume_stat(struct fsw_ext2_volume *vol, struct fsw_volume_stat *sb)
{
    sb->total_bytes = (fsw_u64)vol->sb->s_blocks_count      * vol->g.log_blocksize;
    sb->free_bytes  = (fsw_u64)vol->sb->s_free_blocks_count * vol->g.log_blocksize;
    return FSW_SUCCESS;
}

/**
 * Inode numbers are one-based. Subtract one before dividing by
 * s_inodes_per_group, then divide the group-relative index by the number of
 * inodes per physical block. Duplicate the selected inode record while its table
 * block is pinned. Only that private copy may survive fsw_block_release.
 */
static fsw_status_t fsw_ext2_dnode_fill(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno)
{
    fsw_status_t    status;
    fsw_u32         groupno, ino_in_group, ino_bno, ino_index;
    fsw_u8          *buffer;

    if (dno->raw)
        return FSW_SUCCESS;

    FSW_MSG_DEBUG((FSW_MSGSTR("fsw_ext2_dnode_fill: inode %d\n"), dno->g.dnode_id));

    groupno = (fsw_u32) (dno->g.dnode_id - 1) / vol->sb->s_inodes_per_group;
    ino_in_group = (fsw_u32) (dno->g.dnode_id - 1) % vol->sb->s_inodes_per_group;
    ino_bno = vol->inotab_bno[groupno] +
        ino_in_group / (vol->g.phys_blocksize / vol->inode_size);
    ino_index = ino_in_group % (vol->g.phys_blocksize / vol->inode_size);
    status = fsw_block_get(vol, ino_bno, 2, (void **)&buffer);
    if (status)
        return status;

    status = fsw_memdup((void **)&dno->raw, buffer + ino_index * vol->inode_size, vol->inode_size);
    fsw_block_release(vol, ino_bno, buffer);
    if (status)
        return status;

    dno->g.size = dno->raw->i_size;

    if (S_ISREG(dno->raw->i_mode))
        dno->g.type = FSW_DNODE_TYPE_FILE;
    else if (S_ISDIR(dno->raw->i_mode))
        dno->g.type = FSW_DNODE_TYPE_DIR;
    else if (S_ISLNK(dno->raw->i_mode))
        dno->g.type = FSW_DNODE_TYPE_SYMLINK;
    else
        dno->g.type = FSW_DNODE_TYPE_SPECIAL;

    return FSW_SUCCESS;
}

static void fsw_ext2_dnode_free(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno)
{
    if (dno->raw)
        fsw_free(dno->raw);
}

static fsw_status_t fsw_ext2_dnode_stat(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                        struct fsw_dnode_stat *sb)
{
    sb->used_bytes = dno->raw->i_blocks * 512;    
    fsw_store_time_posix(sb, FSW_DNODE_STAT_CTIME, dno->raw->i_ctime);
    fsw_store_time_posix(sb, FSW_DNODE_STAT_ATIME, dno->raw->i_atime);
    fsw_store_time_posix(sb, FSW_DNODE_STAT_MTIME, dno->raw->i_mtime);
    fsw_store_attr_posix(sb, dno->raw->i_mode);

    return FSW_SUCCESS;
}

/**
 * For 4-KiB blocks a 32-bit indirect table holds 1024 pointers. Logical blocks 0
 * through 11 are direct, block 12 uses indirect slot 0, and block 1036 starts the
 * double-indirect range. Subtract each preceding range before quotient/remainder
 * decomposition.
 *
 * A zero pointer at any level produces a sparse run. Contiguous physical
 * neighbours can extend a result only within the current pointer array. The
 * second coalescing bound uses a bit mask on the rounded byte size, so file_bcnt
 * is not a general rounded-up count of file blocks.
 */
static fsw_status_t fsw_ext2_get_extent(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                        struct fsw_extent *extent)
{
    fsw_status_t    status;
    fsw_u32         bno, release_bno, buf_bcnt, file_bcnt;
    fsw_u32         *buffer;
    int             path[5], i;

    extent->type = FSW_EXTENT_TYPE_PHYSBLOCK;
    extent->log_count = 1;
    bno = extent->log_start;
    /*
     * After subtracting the direct region, a pointer block contributes
     * ind_bcnt entries. Quotient and remainder select successive levels of
     * indirection. The negative terminator tells the walker when the current
     * pointer names data.
     */
    if (bno < EXT2_NDIR_BLOCKS) {
        path[0] = bno;
        path[1] = -1;
    } else {
        bno -= EXT2_NDIR_BLOCKS;

        if (bno < vol->ind_bcnt) {
            path[0] = EXT2_IND_BLOCK;
            path[1] = bno;
            path[2] = -1;
        } else {
            bno -= vol->ind_bcnt;

            if (bno < vol->dind_bcnt) {
                path[0] = EXT2_DIND_BLOCK;
                path[1] = bno / vol->ind_bcnt;
                path[2] = bno % vol->ind_bcnt;
                path[3] = -1;
            } else {
                bno -= vol->dind_bcnt;

                path[0] = EXT2_TIND_BLOCK;
                path[1] = bno / vol->dind_bcnt;
                path[2] = (bno / vol->ind_bcnt) % vol->ind_bcnt;
                path[3] = bno % vol->ind_bcnt;
                path[4] = -1;
            }
        }
    }

    /*
     * The inode owns the first pointer array. Subsequent arrays are pinned
     * cache blocks with a release_bno. A zero pointer at any level maps the
     * requested block to a hole without reading block zero.
     */
    buffer = dno->raw->i_block;
    buf_bcnt = EXT2_NDIR_BLOCKS;
    release_bno = 0;
    for (i = 0; ; i++) {
        bno = buffer[path[i]];
        if (bno == 0) {
            extent->type = FSW_EXTENT_TYPE_SPARSE;
            if (release_bno)
                fsw_block_release(vol, release_bno, buffer);
            return FSW_SUCCESS;
        }
        if (path[i+1] < 0)
            break;

        if (release_bno)
            fsw_block_release(vol, release_bno, buffer);
        status = fsw_block_get(vol, bno, 1, (void **)&buffer);
        if (status)
            return status;
        release_bno = bno;
        buf_bcnt = vol->ind_bcnt;
    }
    extent->phys_start = bno;

    file_bcnt = (fsw_u32)((dno->g.size + vol->g.log_blocksize - 1) & (vol->g.log_blocksize - 1));
    while (path[i]           + extent->log_count < buf_bcnt &&     
           extent->log_start + extent->log_count < file_bcnt) {    
        if (buffer[path[i] + extent->log_count] == buffer[path[i] + extent->log_count - 1] + 1)
            extent->log_count++;
        else
            break;
    }

    if (release_bno)
        fsw_block_release(vol, release_bno, buffer);
    return FSW_SUCCESS;
}

/*
 * Look up a name by scanning on-disk directory records. The name
 * storage aliases the current record until node creation duplicates it;
 * a private stream is closed before returning.
 */
static fsw_status_t fsw_ext2_dir_lookup(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                        struct fsw_string *lookup_name, struct fsw_ext2_dnode **child_dno_out)
{
    fsw_status_t    status;
    struct fsw_shandle shand;
    fsw_u32         child_ino;
    struct ext2_dir_entry entry;
    struct fsw_string entry_name;

    entry_name.type = FSW_STRING_TYPE_ISO88591;

    status = fsw_shandle_open(dno, &shand);
    if (status)
        return status;

    child_ino = 0;
    while (child_ino == 0) {

        status = fsw_ext2_read_dentry(&shand, &entry);
        if (status)
            goto errorexit;
        if (entry.inode == 0) {

            status = FSW_NOT_FOUND;
            goto errorexit;
        }

        entry_name.len = entry_name.size = entry.name_len;
        entry_name.data = entry.name;
        if (fsw_streq(lookup_name, &entry_name)) {
            child_ino = entry.inode;
            break;
        }
    }

    status = fsw_dnode_create(dno, child_ino, FSW_DNODE_TYPE_UNKNOWN, &entry_name, child_dno_out);

errorexit:
    fsw_shandle_close(&shand);
    return status;
}

/*
 * Reads filesystem directory records into dnodes. Record length and name
 * bounds are disk-controlled and must be checked before iteration.
 */
static fsw_status_t fsw_ext2_dir_read(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                      struct fsw_shandle *shand, struct fsw_ext2_dnode **child_dno_out)
{
    fsw_status_t    status;
    struct ext2_dir_entry entry;
    struct fsw_string entry_name;

    while (1) {

        status = fsw_ext2_read_dentry(shand, &entry);
        if (status)
            return status;
        if (entry.inode == 0)    
            return FSW_NOT_FOUND;

        if ((entry.name_len == 1 && entry.name[0] == '.') ||
            (entry.name_len == 2 && entry.name[0] == '.' && entry.name[1] == '.'))
            continue;
        break;
    }

    entry_name.type = FSW_STRING_TYPE_ISO88591;
    entry_name.len = entry_name.size = entry.name_len;
    entry_name.data = entry.name;

    status = fsw_dnode_create(dno, entry.inode, FSW_DNODE_TYPE_UNKNOWN, &entry_name, child_dno_out);

    return status;
}

/* Read a variable-length directory entry using the eight-byte fixed header
 * followed by its counted name. Deleted entries retain rec_len bytes and are
 * skipped without publishing an inode. rec_len must contain the name and
 * advance the stream; a truncated name is filesystem corruption, not EOF.
 */
static fsw_status_t fsw_ext2_read_dentry(struct fsw_shandle *shand, struct ext2_dir_entry *entry)
{
    fsw_status_t    status;
    fsw_u32         buffer_size;

    while (1) {

        buffer_size = 8;
        status = fsw_shandle_read(shand, &buffer_size, entry);
        if (status)
            return status;

        if (buffer_size < 8 || entry->rec_len == 0) {

            entry->inode = 0;
            return FSW_SUCCESS;
        }
        if (entry->rec_len < 8)
            return FSW_VOLUME_CORRUPTED;
        if (entry->inode != 0) {

            if (entry->rec_len < 8 + entry->name_len)
                return FSW_VOLUME_CORRUPTED;
            break;
        }

        /*
         * The eight-byte header has already moved the stream cursor. A
         * deleted entry still occupies its full record on disk, so advancing
         * by its name length would land the next read inside that record.
         */
        shand->pos += entry->rec_len - 8;
    }

    buffer_size = entry->name_len;
    status = fsw_shandle_read(shand, &buffer_size, entry->name);
    if (status)
        return status;
    if (buffer_size < entry->name_len)
        return FSW_VOLUME_CORRUPTED;

    shand->pos += entry->rec_len - (8 + entry->name_len);

    return FSW_SUCCESS;
}

/*
 * Extracts symlink content from inode or data blocks without confusing
 * link targets with already resolved, trusted loader paths.
 */
static fsw_status_t fsw_ext2_readlink(struct fsw_ext2_volume *vol, struct fsw_ext2_dnode *dno,
                                      struct fsw_string *link_target)
{
    fsw_status_t    status;
    int             ea_blocks;
    struct fsw_string s;

    if ((dno->g.size > FSW_PATH_MAX) || (dno->g.size > sizeof(dno->raw->i_block)))
        return FSW_VOLUME_CORRUPTED;

    ea_blocks = dno->raw->i_file_acl ? (vol->g.log_blocksize >> 9) : 0;
    /*
     * An external attribute block can account for allocated sectors even when
     * the link text lives inside i_block. Discount those sectors before
     * choosing between the inline bytes and the file-data path.
     */
    if (dno->raw->i_blocks - ea_blocks == 0) {

        s.type = FSW_STRING_TYPE_ISO88591;
        s.size = s.len = (int)dno->g.size;
        s.data = dno->raw->i_block;
        status = fsw_strdup_coerce(link_target, vol->g.host_string_type, &s);
    } else {

        status = fsw_dnode_readlink_data(dno, link_target);
    }

    return status;
}
