/*
 * BOOT / HFS catalog and extents
 *
 * HFS+ and HFSX catalog and extent-tree reader.
 *
 * Recognising an HFS wrapper is not equivalent to supporting plain HFS.
 * B-tree keys, offsets and overflow extents require validation.
 */

/*
 * BOOT / HFS structures
 *
 * HFS+ backend state, catalog/extents B-tree and endian conversion helpers.
 *
 * The reader's key comparison and traversal semantics depend on HFS-family
 * volume properties; recognising a plain HFS wrapper does not create
 * support for reading plain HFS contents. The inline beXX_to_cpu helpers
 * unconditionally swap bytes, assuming the little-endian host used by the
 * current x86-64 firmware profile. A big-endian build must not reuse these
 * conversions unchanged. The packed HFS+ structures remain on-disk
 * definitions, not native aligned records.
 */

#ifndef _FSW_HFS_H_
#define _FSW_HFS_H_

#define VOLSTRUCTNAME fsw_hfs_volume
#define DNODESTRUCTNAME fsw_hfs_dnode

#include "fsw_core.h"

#define HFS_BLOCKSIZE            512

#define HFS_SUPERBLOCK_BLOCKNO   2

#define __APPLE_API_PRIVATE
#define __APPLE_API_UNSTABLE

#define u_int8_t  fsw_u8
#define u_int16_t fsw_u16
#define u_int32_t fsw_u32
#define u_int64_t fsw_u64
#define int8_t    fsw_s8
#define int16_t   fsw_s16
#define int32_t   fsw_s32
#define int64_t   fsw_s64

/*
 * BOOT / HFS disk format
 *
 * HFS-family volume, catalog and extents on-disk definitions.
 *
 * B-tree and Unicode name layouts are external binary formats. These
 * structures must not be confused with an installed OS's bootability or
 * full HFS support.
 */

#ifndef __HFS_FORMAT__
#define __HFS_FORMAT__

#ifdef _MSC_VER
# pragma pack(push,2)
# define HFS_ALIGNMENT
#else
#define HFS_ALIGNMENT __attribute__((aligned(2), packed))
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum {
	kHFSSigWord		= 0x4244,	 
	kHFSPlusSigWord		= 0x482B,	 
	kHFSXSigWord		= 0x4858,	 

	kHFSPlusVersion		= 0x0004,	 
	kHFSXVersion		= 0x0005,	 

	kHFSPlusMountVersion	= 0x31302E30,	 
	kHFSJMountVersion	= 0x4846534a,	 
	kFSKMountVersion	= 0x46534b21	 
};

#ifdef __APPLE_API_PRIVATE

#define HFSPLUSMETADATAFOLDER       "\xE2\x90\x80\xE2\x90\x80\xE2\x90\x80\xE2\x90\x80HFS+ Private Data"
#define HFSPLUS_DIR_METADATA_FOLDER ".HFS+ Private Directory Data\xd"

#define HFS_INODE_PREFIX	"iNode"
#define HFS_DELETE_PREFIX	"temp"

#define HFS_DIRINODE_PREFIX	"dir_"

#define FIRST_LINK_XATTR_NAME	"com.apple.system.hfs.firstlink"
#define FIRST_LINK_XATTR_REC_SIZE (sizeof(HFSPlusAttrData) - 2 + 12)

#endif  

enum {
	kHardLinkFileType = 0x686C6E6B,   
	kHFSPlusCreator   = 0x6866732B    
};

enum {
      kSymLinkFileType  = 0x736C6E6B,  
      kSymLinkCreator   = 0x72686170   
};

#ifndef _HFSUNISTR255_DEFINED_
#define _HFSUNISTR255_DEFINED_

struct HFSUniStr255 {
	u_int16_t	length;		 
	u_int16_t	unicode[255];	 
} HFS_ALIGNMENT;
typedef struct HFSUniStr255 HFSUniStr255;
typedef const HFSUniStr255 *ConstHFSUniStr255Param;
#endif  

enum {
	kHFSMaxVolumeNameChars		= 27,
	kHFSMaxFileNameChars		= 31,
	kHFSPlusMaxFileNameChars	= 255
};

struct HFSExtentKey {
	u_int8_t	keyLength;	 
	u_int8_t	forkType;	 
	u_int32_t	fileID;		 
	u_int16_t	startBlock;	 
} HFS_ALIGNMENT;
typedef struct HFSExtentKey HFSExtentKey;

struct HFSPlusExtentKey {
	u_int16_t	keyLength;		 
	u_int8_t	forkType;		 
	u_int8_t	pad;			 
	u_int32_t	fileID;			 
	u_int32_t	startBlock;		 
} HFS_ALIGNMENT;
typedef struct HFSPlusExtentKey HFSPlusExtentKey;

enum {
	kHFSExtentDensity	= 3,
	kHFSPlusExtentDensity	= 8
};

struct HFSExtentDescriptor {
	u_int16_t	startBlock;		 
	u_int16_t	blockCount;		 
} HFS_ALIGNMENT;
typedef struct HFSExtentDescriptor HFSExtentDescriptor;

struct HFSPlusExtentDescriptor {
	u_int32_t	startBlock;		 
	u_int32_t	blockCount;		 
} HFS_ALIGNMENT;
typedef struct HFSPlusExtentDescriptor HFSPlusExtentDescriptor;

typedef HFSExtentDescriptor HFSExtentRecord[3];

typedef HFSPlusExtentDescriptor HFSPlusExtentRecord[8];

struct FndrFileInfo {
	u_int32_t	fdType;		 
	u_int32_t	fdCreator;	 
	u_int16_t	fdFlags;	 
	struct {
	    int16_t	v;		 
	    int16_t	h;
	} fdLocation;
	int16_t	opaque;
} HFS_ALIGNMENT;
typedef struct FndrFileInfo FndrFileInfo;

struct FndrDirInfo {
	struct {			 
	    int16_t	top;
	    int16_t	left;
	    int16_t	bottom;
	    int16_t	right;
	} frRect;
	unsigned short	frFlags;	 
	struct {
	    u_int16_t	v;		 
	    u_int16_t	h;
	} frLocation;
	int16_t	opaque;
} HFS_ALIGNMENT;
typedef struct FndrDirInfo FndrDirInfo;

struct FndrOpaqueInfo {
	int8_t opaque[16];
} HFS_ALIGNMENT;
typedef struct FndrOpaqueInfo FndrOpaqueInfo;
/*
 * Each fork stores a byte length, a count of allocation blocks and an initial
 * extent record. Once that record is exhausted the reader continues through
 * the extents-overflow tree using the file ID and logical allocation-block
 * index.
 */
struct HFSPlusForkData {
	u_int64_t		logicalSize;	 
	u_int32_t		clumpSize;	 
	u_int32_t		totalBlocks;	 
	HFSPlusExtentRecord	extents;	 
} HFS_ALIGNMENT;
typedef struct HFSPlusForkData HFSPlusForkData;

struct HFSPlusBSDInfo {
	u_int32_t	ownerID;	 
	u_int32_t	groupID;	 
	u_int8_t	adminFlags;	 
	u_int8_t	ownerFlags;	 
	u_int16_t	fileMode;	 
	union {
	    u_int32_t	iNodeNum;	 
	    u_int32_t	linkCount;	 
	    u_int32_t	rawDevice;	 
	} special;
} HFS_ALIGNMENT;
typedef struct HFSPlusBSDInfo HFSPlusBSDInfo;

#define hl_firstLinkID     reserved1          

#define hl_prevLinkID      bsdInfo.ownerID    
#define hl_nextLinkID      bsdInfo.groupID    

#define hl_linkReference   bsdInfo.special.iNodeNum
#define hl_linkCount       bsdInfo.special.linkCount

enum {
	kHFSRootParentID		= 1,	 
	kHFSRootFolderID		= 2,	 
	kHFSExtentsFileID		= 3,	 
	kHFSCatalogFileID		= 4,	 
	kHFSBadBlockFileID		= 5,	 
	kHFSAllocationFileID		= 6,	 
	kHFSStartupFileID		= 7,	 
	kHFSAttributesFileID		= 8,	 
	kHFSAttributeDataFileID         = 13,	 

	kHFSRepairCatalogFileID		= 14,	 
	kHFSBogusExtentFileID		= 15,	 
	kHFSFirstUserCatalogNodeID	= 16
};

struct HFSCatalogKey {
	u_int8_t	keyLength;		 
	u_int8_t	reserved;		 
	u_int32_t	parentID;		 
	u_int8_t	nodeName[kHFSMaxFileNameChars + 1];  
} HFS_ALIGNMENT;
typedef struct HFSCatalogKey HFSCatalogKey;

struct HFSPlusCatalogKey {
	u_int16_t		keyLength;	 
	u_int32_t		parentID;	 
	HFSUniStr255		nodeName;	 
} HFS_ALIGNMENT;
typedef struct HFSPlusCatalogKey HFSPlusCatalogKey;

enum {

	kHFSFolderRecord		= 0x0100,	 
	kHFSFileRecord			= 0x0200,	 
	kHFSFolderThreadRecord		= 0x0300,	 
	kHFSFileThreadRecord		= 0x0400,	 

	kHFSPlusFolderRecord		= 1,		 
	kHFSPlusFileRecord		= 2,		 
	kHFSPlusFolderThreadRecord	= 3,		 
	kHFSPlusFileThreadRecord	= 4		 
};

enum {
	kHFSFileLockedBit	= 0x0000,	 
	kHFSFileLockedMask	= 0x0001,

	kHFSThreadExistsBit	= 0x0001,	 
	kHFSThreadExistsMask	= 0x0002,

	kHFSHasAttributesBit	= 0x0002,	 
	kHFSHasAttributesMask	= 0x0004,

	kHFSHasSecurityBit	= 0x0003,	 
	kHFSHasSecurityMask	= 0x0008,

	kHFSHasFolderCountBit	= 0x0004,	 
	kHFSHasFolderCountMask	= 0x0010,	 

	kHFSHasLinkChainBit	= 0x0005,	 
	kHFSHasLinkChainMask	= 0x0020,

	kHFSHasChildLinkBit	= 0x0006,	 
	kHFSHasChildLinkMask	= 0x0040
};

struct HFSCatalogFolder {
	int16_t		recordType;		 
	u_int16_t		flags;			 
	u_int16_t		valence;		 
	u_int32_t		folderID;		 
	u_int32_t		createDate;		 
	u_int32_t		modifyDate;		 
	u_int32_t		backupDate;		 
	FndrDirInfo		userInfo;		 
	FndrOpaqueInfo		finderInfo;		 
	u_int32_t		reserved[4];		 
} HFS_ALIGNMENT;
typedef struct HFSCatalogFolder HFSCatalogFolder;

struct HFSPlusCatalogFolder {
	int16_t		recordType;		 
	u_int16_t		flags;			 
	u_int32_t		valence;		 
	u_int32_t		folderID;		 
	u_int32_t		createDate;		 
	u_int32_t		contentModDate;		 
	u_int32_t		attributeModDate;	 
	u_int32_t		accessDate;		 
	u_int32_t		backupDate;		 
	HFSPlusBSDInfo		bsdInfo;		 
	FndrDirInfo		userInfo;		 
	FndrOpaqueInfo		finderInfo;		 
	u_int32_t		textEncoding;		 
	u_int32_t		folderCount;		 
} HFS_ALIGNMENT;
typedef struct HFSPlusCatalogFolder HFSPlusCatalogFolder;

struct HFSCatalogFile {
	int16_t		recordType;		 
	u_int8_t		flags;			 
	int8_t			fileType;		 
	FndrFileInfo		userInfo;		 
	u_int32_t		fileID;			 
	u_int16_t		dataStartBlock;		 
	int32_t		dataLogicalSize;	 
	int32_t		dataPhysicalSize;	 
	u_int16_t		rsrcStartBlock;		 
	int32_t			rsrcLogicalSize;	 
	int32_t			rsrcPhysicalSize;	 
	u_int32_t		createDate;		 
	u_int32_t		modifyDate;		 
	u_int32_t		backupDate;		 
	FndrOpaqueInfo		finderInfo;		 
	u_int16_t		clumpSize;		 
	HFSExtentRecord		dataExtents;		 
	HFSExtentRecord		rsrcExtents;		 
	u_int32_t		reserved;		 
} HFS_ALIGNMENT;
typedef struct HFSCatalogFile HFSCatalogFile;

struct HFSPlusCatalogFile {
	int16_t		recordType;		 
	u_int16_t		flags;			 
	u_int32_t		reserved1;		 
	u_int32_t		fileID;			 
	u_int32_t		createDate;		 
	u_int32_t		contentModDate;		 
	u_int32_t		attributeModDate;	 
	u_int32_t		accessDate;		 
	u_int32_t		backupDate;		 
	HFSPlusBSDInfo		bsdInfo;		 
	FndrFileInfo		userInfo;		 
	FndrOpaqueInfo		finderInfo;		 
	u_int32_t		textEncoding;		 
	u_int32_t		reserved2;		 

	HFSPlusForkData	dataFork;		 
	HFSPlusForkData	resourceFork;		 
} HFS_ALIGNMENT;
typedef struct HFSPlusCatalogFile HFSPlusCatalogFile;

struct HFSCatalogThread {
	int16_t	recordType;		 
	int32_t	reserved[2];		 
	u_int32_t	parentID;		 
	u_int8_t	nodeName[kHFSMaxFileNameChars + 1];  
} HFS_ALIGNMENT;
typedef struct HFSCatalogThread HFSCatalogThread;

struct HFSPlusCatalogThread {
	int16_t	recordType;		 
	int16_t	reserved;		 
	u_int32_t	parentID;		 
	HFSUniStr255	nodeName;		 
} HFS_ALIGNMENT;
typedef struct HFSPlusCatalogThread HFSPlusCatalogThread;

#ifdef __APPLE_API_UNSTABLE

enum {
	kHFSPlusAttrInlineData	= 0x10,    
	kHFSPlusAttrForkData	= 0x20,    
	kHFSPlusAttrExtents	= 0x30     
};

struct HFSPlusAttrForkData {
	u_int32_t	recordType;		 
	u_int32_t	reserved;
	HFSPlusForkData theFork;		 
} HFS_ALIGNMENT;
typedef struct HFSPlusAttrForkData HFSPlusAttrForkData;

struct HFSPlusAttrExtents {
	u_int32_t		recordType;	 
	u_int32_t		reserved;
	HFSPlusExtentRecord	extents;	 
} HFS_ALIGNMENT;
typedef struct HFSPlusAttrExtents HFSPlusAttrExtents;

struct HFSPlusAttrData {
	u_int32_t    recordType;    
	u_int32_t    reserved[2];
	u_int32_t    attrSize;      
	u_int8_t     attrData[2];   
} HFS_ALIGNMENT;
typedef struct HFSPlusAttrData HFSPlusAttrData;

struct HFSPlusAttrInlineData {
	u_int32_t	recordType;
	u_int32_t	reserved;
	u_int32_t	logicalSize;
	u_int8_t	userData[2];
} HFS_ALIGNMENT;
typedef struct HFSPlusAttrInlineData HFSPlusAttrInlineData;

union HFSPlusAttrRecord {
	u_int32_t		recordType;
	HFSPlusAttrInlineData	inlineData;    
	HFSPlusAttrData	attrData;
	HFSPlusAttrForkData	forkData;
	HFSPlusAttrExtents	overflowExtents;
};
typedef union HFSPlusAttrRecord HFSPlusAttrRecord;

enum { kHFSMaxAttrNameLen = 127 };
struct HFSPlusAttrKey {
	u_int16_t     keyLength;        
	u_int16_t     pad;	        
	u_int32_t     fileID;           
	u_int32_t     startBlock;       
	u_int16_t     attrNameLen;      
	u_int16_t     attrName[kHFSMaxAttrNameLen];    
} HFS_ALIGNMENT;
typedef struct HFSPlusAttrKey HFSPlusAttrKey;

#define kHFSPlusAttrKeyMaximumLength   (sizeof(HFSPlusAttrKey) - sizeof(u_int16_t))
#define kHFSPlusAttrKeyMinimumLength   (kHFSPlusAttrKeyMaximumLength - kHFSMaxAttrNameLen*sizeof(u_int16_t))

#endif  

enum {
	kHFSPlusExtentKeyMaximumLength = sizeof(HFSPlusExtentKey) - sizeof(u_int16_t),
	kHFSExtentKeyMaximumLength	= sizeof(HFSExtentKey) - sizeof(u_int8_t),
	kHFSPlusCatalogKeyMaximumLength = sizeof(HFSPlusCatalogKey) - sizeof(u_int16_t),
	kHFSPlusCatalogKeyMinimumLength = kHFSPlusCatalogKeyMaximumLength - sizeof(HFSUniStr255) + sizeof(u_int16_t),
	kHFSCatalogKeyMaximumLength	= sizeof(HFSCatalogKey) - sizeof(u_int8_t),
	kHFSCatalogKeyMinimumLength	= kHFSCatalogKeyMaximumLength - (kHFSMaxFileNameChars + 1) + sizeof(u_int8_t),
	kHFSPlusCatalogMinNodeSize	= 4096,
	kHFSPlusExtentMinNodeSize	= 512,
	kHFSPlusAttrMinNodeSize		= 4096
};

enum {

	kHFSVolumeHardwareLockBit	= 7,		 
	kHFSVolumeUnmountedBit		= 8,		 
	kHFSVolumeSparedBlocksBit	= 9,		 
	kHFSVolumeNoCacheRequiredBit = 10,		 
	kHFSBootVolumeInconsistentBit = 11,		 
	kHFSCatalogNodeIDsReusedBit = 12,
	kHFSVolumeJournaledBit = 13,			 
	kHFSVolumeInconsistentBit = 14,			 
	kHFSVolumeSoftwareLockBit	= 15,		 

	kHFSVolumeHardwareLockMask	= 1 << kHFSVolumeHardwareLockBit,
	kHFSVolumeUnmountedMask		= 1 << kHFSVolumeUnmountedBit,
	kHFSVolumeSparedBlocksMask	= 1 << kHFSVolumeSparedBlocksBit,
	kHFSVolumeNoCacheRequiredMask = 1 << kHFSVolumeNoCacheRequiredBit,
	kHFSBootVolumeInconsistentMask = 1 << kHFSBootVolumeInconsistentBit,
	kHFSCatalogNodeIDsReusedMask = 1 << kHFSCatalogNodeIDsReusedBit,
	kHFSVolumeJournaledMask	= 1 << kHFSVolumeJournaledBit,
	kHFSVolumeInconsistentMask = 1 << kHFSVolumeInconsistentBit,
	kHFSVolumeSoftwareLockMask	= 1 << kHFSVolumeSoftwareLockBit,
	kHFSMDBAttributesMask		= 0x8380
};

struct HFSMasterDirectoryBlock {
	u_int16_t		drSigWord;	 
	u_int32_t		drCrDate;	 
	u_int32_t		drLsMod;	 
	u_int16_t		drAtrb;		 
	u_int16_t		drNmFls;	 
	u_int16_t		drVBMSt;	 
	u_int16_t		drAllocPtr;	 
	u_int16_t		drNmAlBlks;	 
	u_int32_t		drAlBlkSiz;	 
	u_int32_t		drClpSiz;	 
	u_int16_t		drAlBlSt;	 
	u_int32_t		drNxtCNID;	 
	u_int16_t		drFreeBks;	 
	u_int8_t		drVN[kHFSMaxVolumeNameChars + 1];   
	u_int32_t		drVolBkUp;	 
	u_int16_t		drVSeqNum;	 
	u_int32_t		drWrCnt;	 
	u_int32_t		drXTClpSiz;	 
	u_int32_t		drCTClpSiz;	 
	u_int16_t		drNmRtDirs;	 
	u_int32_t		drFilCnt;	 
	u_int32_t		drDirCnt;	 
	u_int32_t		drFndrInfo[8];	 
	u_int16_t		drEmbedSigWord;	 
	HFSExtentDescriptor	drEmbedExtent;	 
	u_int32_t		drXTFlSize;	 
	HFSExtentRecord		drXTExtRec;	 
	u_int32_t		drCTFlSize;	 
	HFSExtentRecord	drCTExtRec;	 
} HFS_ALIGNMENT;
typedef struct HFSMasterDirectoryBlock	HFSMasterDirectoryBlock;

#ifdef __APPLE_API_UNSTABLE
#define SET_HFS_TEXT_ENCODING(hint)  \
	(0x656e6300 | ((hint) & 0xff))
#define GET_HFS_TEXT_ENCODING(hint)  \
	(((hint) & 0xffffff00) == 0x656e6300 ? (hint) & 0x000000ff : 0xffffffffU)
#endif  

struct HFSPlusVolumeHeader {
	u_int16_t	signature;		 
	u_int16_t	version;		 
	u_int32_t	attributes;		 
	u_int32_t	lastMountedVersion;	 
	u_int32_t	journalInfoBlock;	 

	u_int32_t	createDate;		 
	u_int32_t	modifyDate;		 
	u_int32_t	backupDate;		 
	u_int32_t	checkedDate;		 

	u_int32_t	fileCount;		 
	u_int32_t	folderCount;		 

	u_int32_t	blockSize;		 
	u_int32_t	totalBlocks;		 
	u_int32_t	freeBlocks;		 

	u_int32_t	nextAllocation;		 
	u_int32_t	rsrcClumpSize;		 
	u_int32_t	dataClumpSize;		 
	u_int32_t	nextCatalogID;		 

	u_int32_t	writeCount;		 
	u_int64_t	encodingsBitmap;	 

	u_int8_t	finderInfo[32];		 

	HFSPlusForkData	 allocationFile;	 
	HFSPlusForkData  extentsFile;		 
	HFSPlusForkData  catalogFile;		 
	HFSPlusForkData  attributesFile;	 
	HFSPlusForkData	 startupFile;		 
} HFS_ALIGNMENT;
typedef struct HFSPlusVolumeHeader HFSPlusVolumeHeader;

enum BTreeKeyLimits{
	kMaxKeyLength	= 520
};

union BTreeKey{
	u_int8_t	length8;
	u_int16_t	length16;
	u_int8_t	rawData [kMaxKeyLength+2];
};
typedef union BTreeKey BTreeKey;

struct BTNodeDescriptor {
	u_int32_t	fLink;			 
	u_int32_t	bLink;			 
	int8_t		kind;			 
	u_int8_t	height;			 
	u_int16_t	numRecords;		 
	u_int16_t	reserved;		 
} HFS_ALIGNMENT;
typedef struct BTNodeDescriptor BTNodeDescriptor;

enum {
	kBTLeafNode	= -1,
	kBTIndexNode	= 0,
	kBTHeaderNode	= 1,
	kBTMapNode	= 2
};

struct BTHeaderRec {
	u_int16_t	treeDepth;		 
	u_int32_t	rootNode;		 
	u_int32_t	leafRecords;		 
	u_int32_t	firstLeafNode;		 
	u_int32_t	lastLeafNode;		 
	u_int16_t	nodeSize;		 
	u_int16_t	maxKeyLength;		 
	u_int32_t	totalNodes;		 
	u_int32_t	freeNodes;		 
	u_int16_t	reserved1;		 
	u_int32_t	clumpSize;		 
	u_int8_t	btreeType;		 
	u_int8_t	keyCompareType;		 
	u_int32_t	attributes;		 
	u_int32_t	reserved3[16];		 
} HFS_ALIGNMENT;
typedef struct BTHeaderRec BTHeaderRec;

enum {
	kBTBadCloseMask		 = 0x00000001,	 
	kBTBigKeysMask		 = 0x00000002,	 
	kBTVariableIndexKeysMask = 0x00000004	 
};

enum {
	kHFSCaseFolding   = 0xCF,   
	kHFSBinaryCompare = 0xBC   
};

struct JournalInfoBlock {
	u_int32_t	flags;
	u_int32_t       device_signature[8];   
	u_int64_t       offset;                
	u_int64_t       size;                  
	u_int32_t	reserved[32];
} HFS_ALIGNMENT;
typedef struct JournalInfoBlock JournalInfoBlock;

enum {
    kJIJournalInFSMask          = 0x00000001,
    kJIJournalOnOtherDeviceMask = 0x00000002,
    kJIJournalNeedInitMask      = 0x00000004
};

#ifdef __cplusplus
}
#endif
#ifdef _MSC_VER
# pragma pack(pop)
#endif

#endif

#undef u_int8_t
#undef u_int16_t
#undef u_int32_t
#undef u_int64_t
#undef int8_t
#undef int16_t
#undef int32_t
#undef int64_t

#pragma pack(1)
#ifdef _MSC_VER

# pragma warning (disable:4201)
# define inline __inline
#endif

struct hfs_dirrec {
    fsw_u8      _dummy;
};

struct fsw_hfs_key
{
  union
  {
    struct HFSPlusExtentKey  ext_key;
    struct HFSPlusCatalogKey cat_key;
    fsw_u16                  key_len;  
  } HFS_ALIGNMENT;
} HFS_ALIGNMENT;

#pragma pack()

typedef enum {

    FSW_HFS_PLAIN = 0,

    FSW_HFS_PLUS,

    FSW_HFS_PLUS_EMB
} fsw_hfs_kind;

struct fsw_hfs_dnode
{
  struct fsw_dnode          g;           
  HFSPlusExtentRecord       extents;
  fsw_u32                   ctime;
  fsw_u32                   mtime;
  fsw_u64                   used_bytes;
};
/*
 * A tree has its own file, root node number and node size. Resolving a node
 * first maps its offset within that file through the data fork's allocation
 * extents. A node number alone is not a disk block address.
 */
struct fsw_hfs_btree
{
    fsw_u32                  root_node;
    fsw_u32                  node_size;
    struct fsw_hfs_dnode*    file;
};

struct fsw_hfs_volume
{
    struct fsw_volume            g;             

    struct HFSPlusVolumeHeader   *primary_voldesc;   
    struct fsw_hfs_btree          catalog_tree;      
    struct fsw_hfs_btree          extents_tree;      
    struct fsw_hfs_dnode          root_file;
    int                           case_sensitive;
    fsw_u32                       block_size_shift;
    fsw_hfs_kind                  hfs_kind;
    fsw_u32                       emb_block_off;
};

static inline fsw_u16
swab16(fsw_u16 x)
{
    return (x<<8 | ((x & 0xff00)>>8));
}

static inline fsw_u32
swab32(fsw_u32 x)
{
    return x<<24 | x>>24 |
            (x & (fsw_u32)0x0000ff00UL)<<8 |
            (x & (fsw_u32)0x00ff0000UL)>>8;
}

static inline fsw_u64
swab64(fsw_u64 x)
{
    return x<<56 | x>>56 |
            (x & (fsw_u64)0x000000000000ff00ULL)<<40 |
            (x & (fsw_u64)0x0000000000ff0000ULL)<<24 |
            (x & (fsw_u64)0x00000000ff000000ULL)<< 8 |
            (x & (fsw_u64)0x000000ff00000000ULL)>> 8 |
            (x & (fsw_u64)0x0000ff0000000000ULL)>>24 |
            (x & (fsw_u64)0x00ff000000000000ULL)>>40;
}

static inline fsw_u16
be16_to_cpu(fsw_u16 x)
{
    return swab16(x);
}

static inline fsw_u16
cpu_to_be16(fsw_u16 x)
{
    return swab16(x);
}

static inline fsw_u32
cpu_to_be32(fsw_u32 x)
{
    return swab32(x);
}

static inline fsw_u32
be32_to_cpu(fsw_u32 x)
{
    return swab32(x);
}

static inline fsw_u64
be64_to_cpu(fsw_u64 x)
{
    return swab64(x);
}

#endif

#ifdef HOST_POSIX
#define DPRINT(x) printf(x)
#define DPRINT2(x,y) printf(x,y)
#define BP(msg)    do { printf("ERROR: %s", msg); asm("int3"); } while (0)
#else
#define CONCAT(x,y) x##y
#define DPRINT(x) Print(CONCAT(L,x))
#define DPRINT2(x,y) Print(CONCAT(L,x), y)
#define BP(msg) DPRINT(msg)
#endif

#if 0
void dump_str(fsw_u16* p, fsw_u32 len, int swap)
{
    int i;

    for (i=0; i<len; i++)
    {
        fprintf(stderr, "%c", swap ? be16_to_cpu(p[i]) : p[i]);
    }
    fprintf(stderr, "\n");
}
#endif

static fsw_status_t fsw_hfs_volume_mount(struct fsw_hfs_volume *vol);
static void         fsw_hfs_volume_free(struct fsw_hfs_volume *vol);
static fsw_status_t fsw_hfs_volume_stat(struct fsw_hfs_volume *vol, struct fsw_volume_stat *sb);

static fsw_status_t fsw_hfs_dnode_fill(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno);
static void         fsw_hfs_dnode_free(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno);
static fsw_status_t fsw_hfs_dnode_stat(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno,
                                           struct fsw_dnode_stat *sb);
static fsw_status_t fsw_hfs_get_extent(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno,
                                           struct fsw_extent *extent);

static fsw_status_t fsw_hfs_dir_lookup(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno,
                                           struct fsw_string *lookup_name, struct fsw_hfs_dnode **child_dno);
/*
 * Enumerate catalog B-tree records whose parent ID equals the requested
 * directory. The empty-name key positions the search before the children;
 * the visitor carries the stream cursor and materialises one child. The
 * case-sensitivity switch and B-tree node ownership follow the mounted HFS+
 * variant, not generic POSIX ordering.
 */
static fsw_status_t fsw_hfs_dir_read(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno,
                                         struct fsw_shandle *shand, struct fsw_hfs_dnode **child_dno);
#if 0
static fsw_status_t fsw_hfs_read_dirrec(struct fsw_shandle *shand, struct hfs_dirrec_buffer *dirrec_buffer);
#endif

/*
 * This backend does not implement link-target decoding. Returning
 * FSW_UNSUPPORTED is a capability boundary; a catalog entry identified as a
 * symlink cannot be resolved by this reader through the generic FSW callback.
 */
static fsw_status_t fsw_hfs_readlink(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno,
                                         struct fsw_string *link);

struct fsw_fstype_table   FSW_FSTYPE_TABLE_NAME(hfs) = {
    { FSW_STRING_TYPE_ISO88591, 4, 4, "hfs" },
    sizeof(struct fsw_hfs_volume),
    sizeof(struct fsw_hfs_dnode),

    fsw_hfs_volume_mount,  
    fsw_hfs_volume_free,   
    fsw_hfs_volume_stat,   
    fsw_hfs_dnode_fill,    
    fsw_hfs_dnode_free,	   
    fsw_hfs_dnode_stat,	  
    fsw_hfs_get_extent,	  
    fsw_hfs_dir_lookup,   
    fsw_hfs_dir_read,	 
    fsw_hfs_readlink,    
};

static const fsw_u16 fsw_latin_case_fold[] =
{
      0xFFFF, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007, 0x0008, 0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x000E, 0x000F,
      0x0010, 0x0011, 0x0012, 0x0013, 0x0014, 0x0015, 0x0016, 0x0017, 0x0018, 0x0019, 0x001A, 0x001B, 0x001C, 0x001D, 0x001E, 0x001F,
      0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027, 0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F,
      0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037, 0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F,
      0x0040, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
      0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078, 0x0079, 0x007A, 0x005B, 0x005C, 0x005D, 0x005E, 0x005F,
      0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
      0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078, 0x0079, 0x007A, 0x007B, 0x007C, 0x007D, 0x007E, 0x007F,
      0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
      0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
      0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
      0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
      0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00E6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
      0x00F0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00F8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00FE, 0x00DF,
      0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
      0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF,
};

static fsw_u16 fsw_to_lower(fsw_u16 ch)
{

    if (ch < 0x0100)
        return fsw_latin_case_fold[ch];

    return ch;
}

/* Map one HFS+ file-logical block to a physical allocation block, copy a
 * requested slice and release the cache pin. The caller must ensure off+len
 * fits that block: this routine does not bound either value before memcpy.
 */
static fsw_s32
fsw_hfs_read_block (struct fsw_hfs_dnode    * dno,
                    fsw_u32                   log_bno,
                    fsw_u32                   off,
                    fsw_s32                   len,
                    fsw_u8                  * buf)
{
    fsw_status_t          status;
    struct fsw_extent     extent;
    fsw_u32               phys_bno;
    fsw_u8*                 buffer;

    extent.log_start = log_bno;
    status = fsw_hfs_get_extent(dno->g.vol, dno, &extent);
    if (status)
        return status;

    phys_bno = extent.phys_start;

    status = fsw_block_get(dno->g.vol, phys_bno, 3, (void **)&buffer);
    if (status)
        return status;

    fsw_memcpy(buf, buffer + off, len);

    fsw_block_release(dno->g.vol, phys_bno, buffer);

    return FSW_SUCCESS;

}

/* Split a file read into block-mapped slices. Position is a byte offset and
 * the return value is a byte count, or -1 for a failed read. Each iteration
 * caps the slice at block_size but does not subtract the starting in-block
 * offset, leaving partial-block requests dependent on the caller's bounds.
 */
static fsw_s32
fsw_hfs_read_file (struct fsw_hfs_dnode    * dno,
                   fsw_u64                   pos,
                   fsw_s32                   len,
                   fsw_u8                  * buf)
{

    fsw_status_t          status;
    fsw_u32               log_bno;
    fsw_u32               block_size_bits = dno->g.vol->block_size_shift;
    fsw_u32               block_size = (1 << block_size_bits);
    fsw_u32               block_size_mask = block_size - 1;
    fsw_s32               read = 0;

    while (len > 0)
    {
        fsw_u32 off = (fsw_u32)(pos & block_size_mask);
        fsw_s32 next_len = len;

        log_bno = (fsw_u32)RShiftU64(pos, block_size_bits);

        if (   next_len >= 0
            && (fsw_u32)next_len >  block_size)
            next_len = block_size;
        status = fsw_hfs_read_block(dno, log_bno, off, next_len, buf);
        if (status)
            return -1;
        buf  += next_len;
        pos  += next_len;
        len  -= next_len;
        read += next_len;
    }

    return read;
}

/*
 * Return the highest set-bit index as a block-size shift. This does not test
 * that size has exactly one set bit: an invalid, non-power-of-two allocation
 * block size is silently rounded down to a shift. The mount subsequently
 * applies that shift to logical block mapping, so malformed geometry needs
 * an explicit rejection regression rather than documentation-only approval.
 */
static fsw_s32
fsw_hfs_compute_shift(fsw_u32 size)
{
    fsw_s32 i;

    for (i=0; i<32; i++)
    {
        if ((size >> i) == 0)
            return i - 1;
    }

    return 0;
}

/*
 * Detects HFS volume layout and initialises HFS+ volume/B-tree metadata.
 * Recognised-but-unsupported plain HFS must return an explicit non-success.
 */
static fsw_status_t fsw_hfs_volume_mount(struct fsw_hfs_volume *vol)
{
    fsw_status_t              status, rv;
    void                      *buffer = NULL;
    HFSPlusVolumeHeader       *voldesc;
    fsw_u32                   blockno;
    struct fsw_string         s;
    HFSMasterDirectoryBlock*  mdb;
    fsw_u32 firstLeafNum;
    fsw_u64 catfOffset;
    fsw_u8 cbuff[sizeof (BTNodeDescriptor) + sizeof (HFSPlusCatalogKey)];

    rv = FSW_UNSUPPORTED;

    vol->primary_voldesc = NULL;
    fsw_set_blocksize(vol, HFS_BLOCKSIZE, HFS_BLOCKSIZE);
    blockno = HFS_SUPERBLOCK_BLOCKNO;

#define CHECK(s)         \
        if (status)  {   \
            rv = status; \
            break;       \
        }

    vol->emb_block_off = 0;
    vol->hfs_kind = 0;
    do {
        fsw_u16       signature;
        BTHeaderRec   tree_header;
        fsw_s32       r;
        fsw_u32       block_size;

        status = fsw_block_get(vol, blockno, 0, &buffer);
        CHECK(status);
        voldesc = (HFSPlusVolumeHeader *)buffer;
        mdb = (HFSMasterDirectoryBlock*)buffer;
        signature = be16_to_cpu(voldesc->signature);

        if ((signature == kHFSPlusSigWord) || (signature == kHFSXSigWord))  
        {
            if (vol->hfs_kind == 0)
            {

                vol->hfs_kind = FSW_HFS_PLUS;
            }
        }
        else if (signature == kHFSSigWord)  
        {
            if (be16_to_cpu(mdb->drEmbedSigWord) == kHFSPlusSigWord)
            {
                DPRINT("found HFS+ inside HFS, untested\n");
                vol->hfs_kind = FSW_HFS_PLUS_EMB;
                vol->emb_block_off = be32_to_cpu(mdb->drEmbedExtent.startBlock);
                blockno += vol->emb_block_off;

                continue;
            }
            else
            {
                DPRINT("found plain HFS, unsupported\n");
                vol->hfs_kind = FSW_HFS_PLAIN;
            }
            rv = FSW_UNSUPPORTED;
            break;
        }
        else
        {
            rv = FSW_UNSUPPORTED;
            break;
        }

        status = fsw_memdup((void **)&vol->primary_voldesc, voldesc,
                            sizeof(*voldesc));
        CHECK(status);

        block_size = be32_to_cpu(voldesc->blockSize);
        vol->block_size_shift = fsw_hfs_compute_shift(block_size);

        fsw_block_release(vol, blockno, buffer);
        buffer = NULL;
        voldesc = NULL;
        fsw_set_blocksize(vol, block_size, block_size);

        s.type = FSW_STRING_TYPE_ISO88591;
        #define kHFSVolumeNameFallback "HFS+ volume"
        s.size = s.len = (sizeof(kHFSVolumeNameFallback) - 1);
        s.data = kHFSVolumeNameFallback;
        status = fsw_strdup_coerce(&vol->g.label, vol->g.host_string_type, &s);
        CHECK(status);

        status = fsw_dnode_create_root(vol, kHFSCatalogFileID, &vol->catalog_tree.file);
        CHECK(status);
        /*
         * The catalog and extents-overflow files are themselves B-trees.
         * Their initial fork extents come from the volume header so that
         * finding the tree roots can proceed before catalog lookup is
         * available.
         */
        fsw_memcpy (vol->catalog_tree.file->extents,
                    vol->primary_voldesc->catalogFile.extents,
                    sizeof vol->catalog_tree.file->extents);
        vol->catalog_tree.file->g.size =
                be64_to_cpu(vol->primary_voldesc->catalogFile.logicalSize);

        status = fsw_dnode_create_root(vol, kHFSExtentsFileID, &vol->extents_tree.file);
        fsw_memcpy (vol->extents_tree.file->extents,
                    vol->primary_voldesc->extentsFile.extents,
                    sizeof vol->extents_tree.file->extents);
        vol->extents_tree.file->g.size =
                be64_to_cpu(vol->primary_voldesc->extentsFile.logicalSize);

        status = fsw_dnode_create_root(vol, kHFSRootFolderID, &vol->g.root);
        CHECK(status);

        r = fsw_hfs_read_file(vol->catalog_tree.file,
                              sizeof (BTNodeDescriptor),
                              sizeof (BTHeaderRec), (fsw_u8 *) &tree_header);
        if (r <= 0)
        {
            status = FSW_VOLUME_CORRUPTED;
            break;
        }
        /*
         * For HFSX the catalog header supplies the comparison rule. Binary
         * ordering selects the case-sensitive comparator, which must agree
         * with the order in which the catalog keys were inserted.
         */
        vol->case_sensitive =
                (signature == kHFSXSigWord) &&
                (tree_header.keyCompareType == kHFSBinaryCompare);
        vol->catalog_tree.root_node = be32_to_cpu (tree_header.rootNode);
        vol->catalog_tree.node_size = be16_to_cpu (tree_header.nodeSize);

        firstLeafNum = be32_to_cpu(tree_header.firstLeafNode);
        catfOffset = firstLeafNum * vol->catalog_tree.node_size;

        r = fsw_hfs_read_file(vol->catalog_tree.file, catfOffset, sizeof (cbuff), cbuff);

        if (r == sizeof (cbuff))
        {
           BTNodeDescriptor* btnd;
           HFSPlusCatalogKey* ck;

           btnd = (BTNodeDescriptor*) cbuff;
           ck = (HFSPlusCatalogKey*) (cbuff + sizeof(BTNodeDescriptor));
           if (btnd->kind == kBTLeafNode && be32_to_cpu (ck->parentID) == kHFSRootParentID)
           {
              struct fsw_string vn;

              vn.type = FSW_STRING_TYPE_UTF16_BE;
              vn.len = be16_to_cpu (ck->nodeName.length);
              vn.size = vn.len * sizeof (fsw_u16);
              vn.data = ck->nodeName.unicode;
              fsw_strfree (&vol->g.label);
              status = fsw_strdup_coerce(&vol->g.label, vol->g.host_string_type, &vn);
              CHECK(status);
           }  
        }  

        r = fsw_hfs_read_file(vol->extents_tree.file,
                              sizeof (BTNodeDescriptor),
                              sizeof (BTHeaderRec), (fsw_u8 *) &tree_header);
        if (r <= 0)
        {
            status = FSW_VOLUME_CORRUPTED;
            break;
        }

        vol->extents_tree.root_node = be32_to_cpu (tree_header.rootNode);
        vol->extents_tree.node_size = be16_to_cpu (tree_header.nodeSize);

        rv = FSW_SUCCESS;
    } while (0);

#undef CHECK

    if (buffer != NULL)
        fsw_block_release(vol, blockno, buffer);

    return rv;
}

static void fsw_hfs_volume_free(struct fsw_hfs_volume *vol)
{
    if (vol->primary_voldesc)
    {
        fsw_free(vol->primary_voldesc);
        vol->primary_voldesc = NULL;
    }
}

/*
 * Expose free and total space calculated from the volume header.
 * These figures are reported metadata rather than a separate bitmap
 * consistency or physical media qualification test.
 */
static fsw_status_t fsw_hfs_volume_stat(struct fsw_hfs_volume *vol, struct fsw_volume_stat *sb)
{
    sb->total_bytes = be32_to_cpu(vol->primary_voldesc->totalBlocks) << vol->block_size_shift;
    sb->free_bytes = be32_to_cpu(vol->primary_voldesc->freeBlocks) << vol->block_size_shift;
    return FSW_SUCCESS;
}

/*
 * No lazy fill is performed for HFS+ dnodes: catalog lookup populates the
 * data needed for later reads. Returning success does not independently
 * re-read or validate on-disk catalog metadata at this point.
 */
static fsw_status_t fsw_hfs_dnode_fill(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno)
{
    return FSW_SUCCESS;
}

/*
 * Release backend-private catalog allocations only. The generic FSW
 * destructor subsequently owns the dnode name, parent reference and
 * node allocation itself.
 */
static void fsw_hfs_dnode_free(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno)
{
}

/*
 * Convert seconds since the 1904 Macintosh epoch to seconds since 1970.
 * Zero stays zero. Nonzero timestamps earlier than 1970 underflow the
 * unsigned 32-bit subtraction; the reported time is not a validated signed
 * POSIX timestamp for that historical range.
 */
static fsw_u32 mac_to_posix(fsw_u32 mac_time)
{

  return mac_time ?  mac_time - 2082844800 : 0;
}

static fsw_status_t fsw_hfs_dnode_stat(struct fsw_hfs_volume *vol,
                                       struct fsw_hfs_dnode  *dno,
                                       struct fsw_dnode_stat *sb)
{
  sb->used_bytes = dno->used_bytes;
  fsw_store_time_posix(sb, FSW_DNODE_STAT_CTIME, mac_to_posix(dno->ctime));
  fsw_store_time_posix(sb, FSW_DNODE_STAT_MTIME, mac_to_posix(dno->mtime));
  fsw_store_time_posix(sb, FSW_DNODE_STAT_ATIME, 0);
  fsw_store_attr_posix(sb, 0700);

  return FSW_SUCCESS;
}

/**
 * Walk the eight extents in a fork record and subtract each allocation block
 * count from the requested logical block. On a hit return startBlock plus the
 * residual index. On a miss write the residual back through lbno so the caller
 * can continue at the extents-overflow record.
 */
static int
fsw_hfs_find_block(HFSPlusExtentRecord * exts,
                   fsw_u32             * lbno,
                   fsw_u32             * pbno)
{
    int i;
    fsw_u32 cur_lbno = *lbno;

    for (i = 0; i < 8; i++)
    {
        fsw_u32 start = be32_to_cpu ((*exts)[i].startBlock);
        fsw_u32 count = be32_to_cpu ((*exts)[i].blockCount);

        if (cur_lbno < count)
        {
            *pbno = start + cur_lbno;
            return 1;
        }

        cur_lbno -= count;
    }

    *lbno = cur_lbno;

    return 0;
}

/**
 * The node's record bodies grow from its front and the 16-bit offset table is
 * indexed backwards from its end. Index zero reads the last two bytes of the
 * node. The big-endian value is a byte offset from the start of this same node.
 */
static fsw_u32
fsw_hfs_btree_recoffset (struct fsw_hfs_btree * btree,
                         BTNodeDescriptor     * node,
                         fsw_u32                index)
{
  fsw_u8 *cnode = (fsw_u8 *) node;
  fsw_u16 *recptr;
  recptr = (fsw_u16 *) (cnode+btree->node_size - index * 2 - 2);
  return be16_to_cpu(*recptr);
}

/* Compute a borrowed key pointer from a B-tree record index and node-local
 * offset table. This wrapper performs no independent node-size or index
 * checks: its pointer is valid only while the node buffer remains pinned.
 */
static BTreeKey *
fsw_hfs_btree_rec (struct fsw_hfs_btree   * btree,
                   BTNodeDescriptor       * node,
                   fsw_u32                  index)
{
  fsw_u8 *cnode = (fsw_u8 *) node;
  fsw_u32 offset;
  offset = fsw_hfs_btree_recoffset (btree, node, index);
  return (BTreeKey *) (cnode + offset);
}

/**
 * Scan records in an index node, retaining the last child whose separator is at
 * or below the search key. A leaf returns an exact match, and the forward link
 * permits continuation beyond its final record. The active build scans each
 * visited node linearly.
 *
 * On a hit, result owns the allocated node and key_offset is the record index
 * within it. On failure the search releases the buffer. Record pointers returned
 * by fsw_hfs_btree_rec remain valid only while that node lives.
 */
static fsw_status_t
/*
 * Searches variable-length catalog/extent records using on-disk node links.
 * Node and key offsets require bounds; malformed trees must not be accepted.
 */
fsw_hfs_btree_search (struct fsw_hfs_btree * btree,
                      BTreeKey             * key,
                      int (*compare_keys) (BTreeKey* key1, BTreeKey* key2),
                      BTNodeDescriptor    ** result,
                      fsw_u32              * key_offset)
{
    BTNodeDescriptor* node;
    fsw_u32 currnode;
    fsw_u32 rec;
    fsw_status_t status;
    fsw_u8* buffer = NULL;

    currnode = btree->root_node;
    status = fsw_alloc(btree->node_size, &buffer);
    if (status)
        return status;
    node = (BTNodeDescriptor*)buffer;

    while (1)
    {
        int cmp = 0;
        int match;
        fsw_u32 count;

    readnode:
        match = 0;

        if (fsw_hfs_read_file (btree->file,
                               (fsw_u64)currnode * btree->node_size,
                               btree->node_size, buffer) <= 0)
        {
            status = FSW_VOLUME_CORRUPTED;
            break;
        }

        if (be16_to_cpu(*(fsw_u16*)(buffer + btree->node_size - 2)) != sizeof(BTNodeDescriptor))
            BP("corrupted node\n");

        count = be16_to_cpu (node->numRecords);

#if 1
        for (rec = 0; rec < count; rec++)
        {
             BTreeKey *currkey;

             currkey = fsw_hfs_btree_rec (btree, node, rec);
             cmp = compare_keys (currkey, key);

             if (node->kind == kBTLeafNode)
             {
               if (cmp == 0)
               {

                 *result = node;
                 *key_offset = rec;

                 status = FSW_SUCCESS;
                 goto done;
               }
             }
             else if (node->kind == kBTIndexNode)
             {
                 fsw_u32 *pointer;

                 if (cmp > 0)
                     break;

                 pointer = (fsw_u32 *) ((char *) currkey
                                        + be16_to_cpu (currkey->length16)
                                        + 2);
                 currnode = be32_to_cpu (*pointer);
                 match = 1;
             }
        }

        if (node->kind == kBTLeafNode && cmp < 0 && node->fLink)
        {
            currnode = be32_to_cpu(node->fLink);
            goto readnode;
        }
        else if (!match)
        {
            status = FSW_NOT_FOUND;
            break;
        }
#else

         fsw_u32 lower = 0;
         fsw_u32 upper = count - 1;
         fsw_s32 cmp = -1;
         BTreeKey *currkey = NULL;

         if (count == 0)
         {
             status = FSW_NOT_FOUND;
             goto done;
         }

         while (lower <= upper)
         {
             fsw_u32 index = (lower + upper) / 2;

             currkey = fsw_hfs_btree_rec (btree, node, index);

             cmp = compare_keys (currkey, key);
             if (cmp < 0)  upper = index - 1;
             if (cmp > 0)  lower = index + 1;
             if (cmp == 0)
             {

                 *result = node;
                 *key_offset = rec;

                 status = FSW_SUCCESS;
                 goto done;
             }
         }

         if (cmp < 0)
             currkey = fsw_hfs_btree_rec (btree, node, upper);

         if (node->kind == kBTIndexNode && currkey)
         {
             fsw_u32 *pointer;

             pointer = (fsw_u32 *) ((char *) currkey
                                    + be16_to_cpu (currkey->length16)
                                    + 2);
             currnode = be32_to_cpu (*pointer);
         }
         else
         {
             status = FSW_NOT_FOUND;
             break;
         }
#endif
    }

  done:
    if (buffer != NULL && status != FSW_SUCCESS)
        fsw_free(buffer);

    return status;
}
typedef struct
{
    fsw_u32                 id;
    fsw_u32                 type;
    struct fsw_string     * name;
    fsw_u64                 size;
    fsw_u64                 used;
    fsw_u32                 ctime;
    fsw_u32                 mtime;
    HFSPlusExtentRecord     extents;
} file_info_t;

typedef struct
{
    fsw_u32                 cur_pos;  
    fsw_u32                 parent;
    struct fsw_hfs_volume * vol;

    struct fsw_shandle *    shandle;  
    file_info_t             file_info;
} visitor_parameter_t;

/*
 * Visit one catalog record within the requested parent directory. The
 * record's encoded key length determines the type/body pointer, which is
 * cast to a folder/file record without an independent available-byte count
 * in this callback. The caller must establish both key and record-body
 * bounds before permitting untrusted B-tree metadata to reach this visitor.
 */
static int
fsw_hfs_btree_visit_node(BTreeKey *record, void* param)
{
    visitor_parameter_t* vp = (visitor_parameter_t*)param;
    fsw_u8* base = (fsw_u8*)record->rawData + be16_to_cpu(record->length16) + 2;
    fsw_u16 rec_type =  be16_to_cpu(*(fsw_u16*)base);
    struct HFSPlusCatalogKey* cat_key = (HFSPlusCatalogKey*)record;
    fsw_u16   name_len;
    fsw_u16   *name_ptr;
    fsw_u32   i;
    struct fsw_string * file_name;

    if (be32_to_cpu(cat_key->parentID) != vp->parent)
        return -1;

    if (vp->shandle->pos != vp->cur_pos++)
        return 0;

    switch (rec_type)
    {
        case kHFSPlusFolderRecord:
        {
            HFSPlusCatalogFolder* folder_info = (HFSPlusCatalogFolder*)base;

            vp->file_info.id = be32_to_cpu(folder_info->folderID);
            vp->file_info.type = FSW_DNODE_TYPE_DIR;
            vp->file_info.size = be32_to_cpu(folder_info->valence);
            vp->file_info.used = be32_to_cpu(folder_info->valence);
            vp->file_info.ctime = be32_to_cpu(folder_info->createDate);
            vp->file_info.mtime = be32_to_cpu(folder_info->contentModDate);
            break;
        }
        case kHFSPlusFileRecord:
        {
            HFSPlusCatalogFile* file_info = (HFSPlusCatalogFile*)base;

            vp->file_info.id = be32_to_cpu(file_info->fileID);
            vp->file_info.type = FSW_DNODE_TYPE_FILE;
            vp->file_info.size = be64_to_cpu(file_info->dataFork.logicalSize);
            vp->file_info.used = LShiftU64(be32_to_cpu(file_info->dataFork.totalBlocks),
                                           vp->vol->block_size_shift);
            vp->file_info.ctime = be32_to_cpu(file_info->createDate);
            vp->file_info.mtime = be32_to_cpu(file_info->contentModDate);
            fsw_memcpy(&vp->file_info.extents, &file_info->dataFork.extents,
                       sizeof vp->file_info.extents);
            break;
        }
        case kHFSPlusFolderThreadRecord:
        case kHFSPlusFileThreadRecord:
        {
            vp->shandle->pos++;
            return 0;
        }
        default:
            BP("unknown file type\n");
            vp->file_info.type = FSW_DNODE_TYPE_UNKNOWN;
            break;
    }

    name_len = be16_to_cpu(cat_key->nodeName.length);

    file_name =  vp->file_info.name;
    file_name->len = name_len;
    fsw_memdup(&file_name->data, &cat_key->nodeName.unicode[0], 2*name_len);
    file_name->size = 2*name_len;
    file_name->type = FSW_STRING_TYPE_UTF16;
    name_ptr = (fsw_u16*)file_name->data;
    for (i=0; i<name_len; i++)
    {
        name_ptr[i] = be16_to_cpu(name_ptr[i]);
    }
    vp->shandle->pos++;

    return 1;
}

/* Iterate remaining catalog records, then follow successive leaf fLinks.
 * The callback returns 1 for a match, -1 to stop without a match and zero
 * to continue. The error return on a failed next-node read bypasses 'done'
 * after allocating buffer, so that path does not release its scratch memory.
 */
static fsw_status_t
fsw_hfs_btree_iterate_node (struct fsw_hfs_btree * btree,
                            BTNodeDescriptor     * first_node,
                            fsw_u32                first_rec,
                            int                    (*callback) (BTreeKey *record, void* param),
                            void                  * param)
{
  fsw_status_t status;

  BTNodeDescriptor*     node = first_node;
  fsw_u8* buffer = NULL;

  status = fsw_alloc(btree->node_size, &buffer);
  if (status)
      return status;

  while (1)
  {
      fsw_u32 i;
      fsw_u32 count =  be16_to_cpu(node->numRecords);
      fsw_u32 next_node;

      for (i = first_rec; i < count; i++)
      {
          int rv = callback(fsw_hfs_btree_rec (btree, node, i), param);

          switch (rv)
          {
              case 1:
                  status = FSW_SUCCESS;
                  goto done;
              case -1:
                  status = FSW_NOT_FOUND;
                  goto done;
          }

      }

      next_node = be32_to_cpu(node->fLink);

      if (!next_node)
      {
          status = FSW_NOT_FOUND;
          break;
      }

      if (fsw_hfs_read_file (btree->file,
                             next_node * btree->node_size,
                             btree->node_size, buffer) <= 0)
      {
          status = FSW_VOLUME_CORRUPTED;
          return 1;
      }

      node = (BTNodeDescriptor*)buffer;
      first_rec = 0;
  }
 done:
  if (buffer)
      fsw_free(buffer);

  return status;
}

#if 0
void deb(fsw_u16* p, int len, int swap)
{
    int i;
    for (i=0; i<len; i++)
    {
      printf("%c", swap ?  be16_to_cpu(p[i]) : p[i]);
    }
    printf("\n");
}
#endif

/* Order extent-overflow keys by file ID, fork type and starting block.
 * The on-disk left operand is byte-swapped, while the right operand is used
 * in host order; this comparator assumes the caller supplied a normalised
 * search key as key2 rather than two raw disk-format keys.
 */
static int
fsw_hfs_cmp_extkey(BTreeKey* key1, BTreeKey* key2)
{
    HFSPlusExtentKey* ekey1 = (HFSPlusExtentKey*)key1;
    HFSPlusExtentKey* ekey2 = (HFSPlusExtentKey*)key2;
    int result;

    result = be32_to_cpu(ekey1->fileID) - ekey2->fileID;

    if (result)
        return result;

    result = ekey1->forkType - ekey2->forkType;

    if (result)
        return result;

    result = be32_to_cpu(ekey1->startBlock) - ekey2->startBlock;
    return result;
}

static int
fsw_hfs_cmp_catkey (BTreeKey *key1, BTreeKey *key2)
{
  HFSPlusCatalogKey *ckey1 = (HFSPlusCatalogKey*)key1;
  HFSPlusCatalogKey *ckey2 = (HFSPlusCatalogKey*)key2;

  int      apos, bpos, lc;
  fsw_u16  ac, bc;
  fsw_u32  parentId1;
  int      key1Len;
  fsw_u16 *p1;
  fsw_u16 *p2;

  parentId1 = be32_to_cpu(ckey1->parentID);

  if (parentId1 > ckey2->parentID)
      return 1;
  if (parentId1 < ckey2->parentID)
      return -1;

  p1 = &ckey1->nodeName.unicode[0];
  p2 = &ckey2->nodeName.unicode[0];
  key1Len = be16_to_cpu (ckey1->nodeName.length);
  apos = bpos = 0;

  while(1)
  {

    for (lc = 0; lc == 0 && apos < key1Len; apos++) {
      ac = be16_to_cpu(p1[apos]);
      lc = ac;
    };
    ac = (fsw_u16)lc;

    for (lc = 0; lc == 0 && bpos < ckey2->nodeName.length; bpos++) {
      bc = p2[bpos];
      lc = bc;
    };
    bc = (fsw_u16)lc;

    if (ac != bc || (ac == 0  && bc == 0))
      return ac - bc;
  }
}

/**
 * Compare parent IDs before names, converting only the on-disk operand from big
 * endian. Within one parent, compare successive folded code units and skip units
 * that fold to zero. This is the comparator used for case-insensitive catalogue
 * ordering.
 */
static int
fsw_hfs_cmpi_catkey (BTreeKey *key1, BTreeKey *key2)
{
  HFSPlusCatalogKey *ckey1 = (HFSPlusCatalogKey*)key1;
  HFSPlusCatalogKey *ckey2 = (HFSPlusCatalogKey*)key2;

  int      apos, bpos, lc;
  fsw_u16  ac, bc;
  fsw_u32  parentId1;
  int      key1Len;
  fsw_u16 *p1;
  fsw_u16 *p2;

  parentId1 = be32_to_cpu(ckey1->parentID);

  if (parentId1 > ckey2->parentID)
      return 1;
  if (parentId1 < ckey2->parentID)
      return -1;

  key1Len = be16_to_cpu (ckey1->nodeName.length);

  if (key1Len == 0 && ckey2->nodeName.length == 0)
      return 0;

  p1 = &ckey1->nodeName.unicode[0];
  p2 = &ckey2->nodeName.unicode[0];

  apos = bpos = 0;

  while(1)
  {

    for (lc = 0; lc == 0 && apos < key1Len; apos++) {
      ac = be16_to_cpu(p1[apos]);
      lc = ac ? fsw_to_lower(ac) : 0;
    };
    ac = (fsw_u16)lc;

    for (lc = 0; lc == 0 && bpos < ckey2->nodeName.length; bpos++) {
      bc = p2[bpos];
      lc = bc ? fsw_to_lower(bc) : 0;
    };
    bc = (fsw_u16)lc;

    if (ac != bc || (ac == 0  && bc == 0))
      return ac - bc;
  }
}

/**
 * Try the eight extents embedded in the fork first. A miss leaves a residual
 * logical block. Its difference from the original request identifies where to
 * search the overflow tree. Add emb_block_off after locating the physical
 * allocation block so an HFS+ volume embedded in a wrapper is addressed from the
 * correct origin.
 */
static fsw_status_t fsw_hfs_get_extent(struct fsw_hfs_volume * vol,
                                       struct fsw_hfs_dnode  * dno,
                                       struct fsw_extent     * extent)
{
    fsw_status_t         status;
    fsw_u32              lbno;
    HFSPlusExtentRecord  *exts;
    BTNodeDescriptor     *node = NULL;

    extent->type = FSW_EXTENT_TYPE_PHYSBLOCK;
    extent->log_count = 1;
    lbno = extent->log_start;

    exts = &dno->extents;

    while (1)
    {
        struct HFSPlusExtentKey* key;
        struct HFSPlusExtentKey  overflowkey;
        fsw_u32                  ptr;
        fsw_u32                  phys_bno;

        if (fsw_hfs_find_block(exts, &lbno, &phys_bno))
        {
            extent->phys_start = phys_bno + vol->emb_block_off;
            status = FSW_SUCCESS;
            break;
        }

        overflowkey.fileID = dno->g.dnode_id;
        /*
         * The overflow key measures allocation blocks already covered by
         * earlier records. lbno is the residual after fsw_hfs_find_block
         * consumes those records. Their difference gives the key even for a
         * request in the middle of a later extent.
         */
        overflowkey.startBlock = extent->log_start - lbno;

        if (node != NULL)
        {
            fsw_free(node);
            node = NULL;
        }

        status = fsw_hfs_btree_search (&vol->extents_tree,
                                       (BTreeKey*)&overflowkey,
                                       fsw_hfs_cmp_extkey,
                                       &node, &ptr);
        if (status)
            break;

        key = (struct HFSPlusExtentKey *)
                fsw_hfs_btree_rec (&vol->extents_tree, node, ptr);
        exts = (HFSPlusExtentRecord*) (key + 1);
    }

    if (node != NULL)
        fsw_free(node);

    return status;
}

static const fsw_u16* g_blacklist[] =
{

    NULL
};

#ifdef HFS_FILE_INJECTION
static struct
{
  const fsw_u16* path;
  const fsw_u16* name;
} g_injectList[] =
{
  {
    L"/System/Library/Extensions",
    L"ApplePS2Controller.kext"
  },
  {
    NULL,
    NULL
  }
};
#endif

/* Materialise a catalog result as a referenced child dnode. File size,
 * timestamps and fork extent records are copied from the parsed catalog
 * record; the temporary visitor data does not outlive this function.
 */
static fsw_status_t
create_hfs_dnode(struct fsw_hfs_dnode  * dno,
                 file_info_t           * file_info,
                 struct fsw_hfs_dnode ** child_dno_out)
{
    fsw_status_t           status;
    struct fsw_hfs_dnode * baby;

    status = fsw_dnode_create(dno, file_info->id, file_info->type,
                              file_info->name, &baby);
    if (status)
        return status;

    baby->g.size = file_info->size;
    baby->used_bytes = file_info->used;
    baby->ctime = file_info->ctime;
    baby->mtime = file_info->mtime;

    if (file_info->type == FSW_DNODE_TYPE_FILE)
    {
        fsw_memcpy(baby->extents, &file_info->extents, sizeof file_info->extents);
    }

    *child_dno_out = baby;

    return FSW_SUCCESS;
}

/*
 * Resolves a directory member by catalog key; Unicode name ordering and
 * case sensitivity depend on the HFS-family volume's own semantics.
 */
static fsw_status_t fsw_hfs_dir_lookup(struct fsw_hfs_volume * vol,
                                       struct fsw_hfs_dnode  * dno,
                                       struct fsw_string     * lookup_name,
                                       struct fsw_hfs_dnode ** child_dno_out)
{
    fsw_status_t               status;
    struct HFSPlusCatalogKey   catkey;
    fsw_u32                    ptr;
    fsw_u16                    rec_type;
    BTNodeDescriptor *         node = NULL;
    struct fsw_string          rec_name;
    int                        free_data = 0, i;
    HFSPlusCatalogKey*         file_key;
    file_info_t                file_info;
    fsw_u8*                    base;

    fsw_memzero(&file_info, sizeof file_info);
    file_info.name = &rec_name;

    catkey.parentID = dno->g.dnode_id;
    catkey.nodeName.length = (fsw_u16)lookup_name->len;

    if (lookup_name->type == FSW_STRING_TYPE_UTF16)
    {
        fsw_memcpy(catkey.nodeName.unicode, lookup_name->data, lookup_name->size);
        rec_name = *lookup_name;
    } else
    {
        status = fsw_strdup_coerce(&rec_name, FSW_STRING_TYPE_UTF16, lookup_name);

        if (status)
            goto done;
        free_data = 1;
        fsw_memcpy(catkey.nodeName.unicode, rec_name.data, rec_name.size);
    }

    for (i = 0; g_blacklist[i]; i++)
    {
        if (fsw_memeq(g_blacklist[i], catkey.nodeName.unicode, catkey.nodeName.length*2))
        {
            DPRINT2("Blacklisted %s\n", g_blacklist[i]);
            status = FSW_NOT_FOUND;
            goto done;
        }
    }

#ifdef HFS_FILE_INJECTION
    if (fsw_hfs_inject(vol,
                       dno,
                       catkey.nodeName.unicode,
                       catkey.nodeName.length,
                       &file_info))
    {
        status = FSW_SUCCESS;
        goto create;
    }
#endif

    catkey.keyLength = (fsw_u16)(5 + rec_name.size);

    status = fsw_hfs_btree_search (&vol->catalog_tree,
                                   (BTreeKey*)&catkey,
                                   vol->case_sensitive ?
                                       fsw_hfs_cmp_catkey : fsw_hfs_cmpi_catkey,
                                   &node, &ptr);
    if (status)
        goto done;

    file_key = (HFSPlusCatalogKey *)fsw_hfs_btree_rec (&vol->catalog_tree, node, ptr);
    /*
     * The catalog key length excludes its own two-byte length field. Step
     * over both before interpreting the record type. Key and payload are
     * contiguous bytes within the node, so using sizeof a maximum-length key
     * would misplace the record.
     */
    base = (fsw_u8*)file_key + be16_to_cpu(file_key->keyLength) + 2;
    rec_type =  be16_to_cpu(*(fsw_u16*)base);

    switch (rec_type)
    {
        case kHFSPlusFolderRecord:
        {
            HFSPlusCatalogFolder* info = (HFSPlusCatalogFolder*)base;

            file_info.id = be32_to_cpu(info->folderID);
            file_info.type = FSW_DNODE_TYPE_DIR;

            file_info.size = be32_to_cpu(info->valence);
            file_info.used = be32_to_cpu(info->valence);
            file_info.ctime = be32_to_cpu(info->createDate);
            file_info.mtime = be32_to_cpu(info->contentModDate);
            break;
        }
        case kHFSPlusFileRecord:
        {
            HFSPlusCatalogFile* info = (HFSPlusCatalogFile*)base;

            file_info.id = be32_to_cpu(info->fileID);
            file_info.type = FSW_DNODE_TYPE_FILE;
            file_info.size = be64_to_cpu(info->dataFork.logicalSize);
            file_info.used = LShiftU64(be32_to_cpu(info->dataFork.totalBlocks), vol->block_size_shift);
            file_info.ctime = be32_to_cpu(info->createDate);
            file_info.mtime = be32_to_cpu(info->contentModDate);
            fsw_memcpy(&file_info.extents, &info->dataFork.extents,
                       sizeof file_info.extents);
            break;
        }
        default:
            BP("unknown file type\n");
            file_info.type = FSW_DNODE_TYPE_UNKNOWN;

            break;
    }
#ifdef HFS_FILE_INJECTION
create:
#endif
    status = create_hfs_dnode(dno, &file_info, child_dno_out);
    if (status)
        goto done;

done:

    if (node != NULL)
        fsw_free(node);

    if (free_data)
        fsw_strfree(&rec_name);

    return status;
}

static fsw_status_t fsw_hfs_dir_read(struct fsw_hfs_volume *vol,
                                     struct fsw_hfs_dnode  *dno,
                                     struct fsw_shandle    *shand,
                                     struct fsw_hfs_dnode  **child_dno_out)
{
    fsw_status_t               status;
    struct HFSPlusCatalogKey   catkey;
    fsw_u32                    ptr;
    BTNodeDescriptor *         node = NULL;

    visitor_parameter_t        param;
    struct fsw_string          rec_name;

    catkey.parentID = dno->g.dnode_id;
    catkey.nodeName.length = 0;

    fsw_memzero(&param, sizeof(param));

    rec_name.type = FSW_STRING_TYPE_EMPTY;
    param.file_info.name = &rec_name;

    status = fsw_hfs_btree_search (&vol->catalog_tree,
                                   (BTreeKey*)&catkey,
                                   vol->case_sensitive ?
                                       fsw_hfs_cmp_catkey : fsw_hfs_cmpi_catkey,
                                   &node, &ptr);
    if (status)
        goto done;

    param.vol = vol;
    param.shandle = shand;
    param.parent = dno->g.dnode_id;
    param.cur_pos = 0;
    status = fsw_hfs_btree_iterate_node (&vol->catalog_tree,
                                         node,
                                         ptr,
                                         fsw_hfs_btree_visit_node,
                                         &param);
    if (status)
      goto done;

    status = create_hfs_dnode(dno, &param.file_info, child_dno_out);

    if (status)
        goto done;

 done:
    fsw_strfree(&rec_name);

    return status;
}

static fsw_status_t fsw_hfs_readlink(struct fsw_hfs_volume *vol, struct fsw_hfs_dnode *dno,
                                     struct fsw_string *link_target)
{
    return FSW_UNSUPPORTED;
}
