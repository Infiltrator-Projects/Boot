/* BOOT / Consolidated firmware and storage services. Original declarations retained. */
#ifndef INFILTRATOR_BOOT_SERVICES_H
#define INFILTRATOR_BOOT_SERVICES_H
#include "global.h"

/*
 * BOOT / Firmware service API
 *
 * Firmware volume, file, variable and device-path interfaces.
 *
 * RootDir identifies a usable EFI file protocol, not merely a disk type.
 * Allocated strings and device paths require paired release.
 */

#ifndef __LIB_H_
#define __LIB_H_

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#include "efilib.h"
#define EFI_DEVICE_PATH_PROTOCOL EFI_DEVICE_PATH
#else
#include "../include/tiano_includes.h"
#endif

#include "global.h"

#include "libeg.h"

/*
 * The iterator can borrow its caller's directory or open a child directory
 * itself. CloseDirHandle records that distinction. LastFileInfo is managed by
 * the iterator and can be replaced by the next read.
 */
typedef struct {
    EFI_STATUS          LastStatus;
    EFI_FILE_HANDLE     DirHandle;
    BOOLEAN             CloseDirHandle;
    EFI_FILE_INFO       *LastFileInfo;
} BOOT_DIR_ITER;

#define DISK_KIND_INTERNAL  (0)
#define DISK_KIND_EXTERNAL  (1)
#define DISK_KIND_OPTICAL   (2)
#define DISK_KIND_NET       (3)

#define VOL_UNREADABLE 999

#define IS_EXTENDED_PART_TYPE(type) ((type) == 0x05 || (type) == 0x0f || (type) == 0x85)

#define GPT_READ_ONLY     0x1000000000000000
#define GPT_NO_AUTOMOUNT  0x8000000000000000

#define IGNORE_PARTITION_NAMES L"Microsoft basic data,Linux filesystem,Apple HFS/HFS+"

extern EFI_GUID gFreedesktopRootGuid;

/*
 * Init borrows the entry image handle and opens firmware-facing volume state.
 * Uninit closes active roots; Reinit restores them if a launched image returns.
 */
EFI_STATUS InitBootLib(IN EFI_HANDLE ImageHandle);
VOID UninitBootLib(VOID);
EFI_STATUS ReinitBootLib(VOID);

/*
 * Success returns a caller-owned EFI pool buffer. The size argument is
 * genuinely optional and output is zeroed on failure when provided.
 * GlobalGuid variables including BootOrder use firmware NVRAM; BootGuid
 * can be configured to use file-backed storage instead.
 * SetRaw may change persistent state; sizes count bytes, not CHAR16 units.
 */
EFI_STATUS EfivarGetRaw(IN EFI_GUID *vendor, IN CHAR16 *name, OUT CHAR8 **buffer, OUT UINTN *size OPTIONAL);
EFI_STATUS EfivarSetRaw(EFI_GUID *vendor, CHAR16 *name, CHAR8 *buf, UINTN size, BOOLEAN persistent);

VOID CleanUpPathNameSlashes(IN OUT CHAR16 *PathName);
CHAR16* SplitDeviceString(IN OUT CHAR16 *InString);
/*
 * List storage is reallocated as a pointer vector. AddListElement cannot
 * report allocation failure (VOID return), so a failed append leaves the
 * old count unchanged. FreeList releases individually owned elements and
 * does not reset the caller's pointer or count.
 */
VOID CreateList(OUT VOID ***ListPtr, OUT UINTN *ElementCount, IN UINTN InitialElementCount);
VOID AddListElement(IN OUT VOID ***ListPtr, IN OUT UINTN *ElementCount, IN VOID *NewElement);
VOID FreeList(IN OUT VOID ***ListPtr, IN OUT UINTN *ElementCount);

VOID SetVolumeBadgeIcon(BOOT_VOLUME *Volume);
/*
 * Rebuild the global Volumes inventory from firmware Block I/O handles and
 * partition metadata. Discovery can produce an unreadable volume record;
 * callers must not equate a recognised filesystem with an open RootDir.
 * Selections referencing a previous inventory require reconsideration.
 */
VOID ScanVolumes(VOID);
/* Check boot.conf's existing dont_scan_volumes selection against a volume's
 * GPT name, filesystem label and partition GUID. Does not perform disk I/O. */
BOOLEAN BootVolumeExcluded(BOOT_VOLUME *Volume);
/* Capability classification from validated on-disk signatures. EFI drivers
 * may be offered only where an actual compiled reader supports this format. */
BOOLEAN BootHasFilesystemReader(UINT32 FsType);
/* Classify a newly published EFI Block I/O handle by a bounded, read-only
 * on-disk signature sample, without trying any filesystem driver. */
UINT32 BootProbeFilesystemType(EFI_HANDLE DeviceHandle);
VOID SetVolumeIcons(VOID);

BOOLEAN FileExists(IN EFI_FILE_PROTOCOL *BaseDir, IN CHAR16 *RelativePath);

/*
 * Advance the supplied firmware directory cursor. FilterMode 1 accepts
 * directories, 2 non-directories, otherwise either. Each call releases the
 * preceding *DirEntry allocation; a successful end-of-directory read may
 * leave *DirEntry NULL. Do not retain that buffer across another call.
 */
EFI_STATUS DirNextEntry(IN EFI_FILE_PROTOCOL *Directory, IN OUT EFI_FILE_INFO **DirEntry, IN UINTN FilterMode);

/*
 * An iterator borrows BaseDir unless it opens a child. A returned DirEntry
 * aliases LastFileInfo: callers freeing that record must advance the iterator
 * or clear the field before closing it to prevent a second free. DirIterClose
 * returns the prior enumeration status, not the firmware Close status.
 */
VOID DirIterOpen(IN EFI_FILE_PROTOCOL *BaseDir, IN CHAR16 *RelativePath OPTIONAL, OUT BOOT_DIR_ITER *DirIter);
BOOLEAN DirIterNext(IN OUT BOOT_DIR_ITER *DirIter, IN UINTN FilterMode, IN CHAR16 *FilePattern OPTIONAL, OUT EFI_FILE_INFO **DirEntry);
EFI_STATUS DirIterClose(IN OUT BOOT_DIR_ITER *DirIter);

/* Caller owns the independent UTF-16 string returned by Basename. */
CHAR16 * Basename(IN CHAR16 *Path);
/* Duplicate FileName and strip a trailing .efi suffix when present; caller frees. */
CHAR16 * StripEfiExtension(CHAR16 *FileName);

INTN FindMem(IN VOID *Buffer, IN UINTN BufferLength, IN VOID *SearchString, IN UINTN SearchStringLength);
VOID ReinitVolumes(VOID);

/*
 * These three helpers return independently allocated UTF-16 strings: a
 * lower-case extension, the last directory component, and the directory
 * prefix respectively. They do not inspect filesystem contents. NULL may
 * indicate absent input or allocation failure depending on the helper.
 */
CHAR16 *FindExtension(IN CHAR16 *Path);
CHAR16 *FindLastDirName(IN CHAR16 *Path);
CHAR16 *FindPath(IN CHAR16* FullPath);
/*
 * WARNING: the implementation frees previous *loader and *DeviceVolume
 * values before assigning outputs. Only pass previously owned allocations
 * to those slots; a borrowed pointer from Volumes must never be passed as
 * *DeviceVolume. Textual device-path matching is not identity validation.
 */
VOID FindVolumeAndFilename(IN EFI_DEVICE_PATH *loadpath, OUT BOOT_VOLUME **DeviceVolume, OUT CHAR16 **loader);
BOOLEAN SplitVolumeAndFilename(IN OUT CHAR16 **Path, OUT CHAR16 **VolName);
VOID SplitPathName(CHAR16 *InPath, CHAR16 **VolName, CHAR16 **Path, CHAR16 **Filename);
BOOLEAN FindVolume(BOOT_VOLUME **Volume, CHAR16 *Identifier);
BOOLEAN VolumeMatchesDescription(BOOT_VOLUME *Volume, CHAR16 *Description);
BOOLEAN FilenameIn(IN BOOT_VOLUME *Volume, IN CHAR16 *Directory, IN CHAR16 *Filename, IN CHAR16 *List);
VOID MyFreePool(IN OUT VOID *Pointer);

#ifdef __MAKEWITH_GNUEFI
#define MyCopyMem(Dest, Src, len) boot_call3_wrapper(gBS->CopyMem, Dest, Src, len)
#else
#define MyCopyMem(Dest, Src, len) CopyMem(Dest, Src, len)
#endif

/*
 * Invoke Apple removable-media Eject on matching firmware handles. TRUE
 * means at least one invocation succeeded, not that every device was ejected.
 */
BOOLEAN EjectMedia(VOID);

/* Compare two non-NULL EFI_GUID objects by their 16-byte representation. */
BOOLEAN GuidsAreEqual(EFI_GUID *Guid1, EFI_GUID *Guid2);

/* Free the linked UINT32_LIST nodes and leave the caller's head NULL. */
VOID EraseUint32List(UINT32_LIST **TheList);

#endif

/*
 * BOOT / String utilities API
 *
 * UTF-16 and device-identifier string utility API.
 *
 * Some comparisons are ASCII-oriented and not locale-aware. Allocated
 * results must be released by their callers.
 */

#ifndef __MYSTRINGS_H_
#define __MYSTRINGS_H_

#ifdef __MAKEWITH_GNUEFI
#include <efi.h>
#include <efilib.h>
#else
#include "../include/tiano_includes.h"
#endif
#include "../EfiLib/GenericBdsLib.h"

typedef struct _string_list {
    CHAR16               *Value;
    struct _string_list  *Next;
} STRING_LIST;

BOOLEAN StriSubCmp(IN CHAR16 *TargetStr, IN CHAR16 *BigStr);
/*
 * Returns a Boolean equality result, so TRUE means the strings matched. The
 * implementation masks one case bit per UTF-16 code unit. It supplies neither
 * lexical ordering nor Unicode case folding.
 */
BOOLEAN MyStriCmp(IN CONST CHAR16 *String1, IN CONST CHAR16 *String2);
CHAR16* MyStrStr (IN CHAR16  *String, IN CHAR16  *StrCharSet);
VOID ToLower(CHAR16 * MyString);
/*
 * MergeStrings/MergeWords can replace caller-owned pool strings; callers
 * pass a mutable pointer and may not retain its old allocation. The
 * resulting string remains UTF-16 and is not Unicode-normalised.
 */
VOID MergeStrings(IN OUT CHAR16 **First, IN CHAR16 *Second, CHAR16 AddChar);
VOID MergeWords(CHAR16 **MergeTo, CHAR16 *InString, CHAR16 AddChar);
BOOLEAN LimitStringLength(CHAR16 *TheString, UINTN Limit);
CHAR16 *FindNumbers(IN CHAR16 *InString);
UINTN NumCharsInCommon(IN CHAR16* String1, IN CHAR16* String2);
/*
 * CSV lookup allocates a separate element for the requested index; IsIn
 * tests complete-element equality, while IsInSubstring matches a prefix.
 * Owned returned elements must be freed, including empty elements.
 */
CHAR16 *FindCommaDelimited(IN CHAR16 *InString, IN UINTN Index);
BOOLEAN DeleteItemFromCsvList(CHAR16 *ToDelete, CHAR16 *List);
BOOLEAN IsIn(IN CHAR16 *SmallString, IN CHAR16 *List);
BOOLEAN IsInSubstring(IN CHAR16 *BigString, IN CHAR16 *List);
/*
 * ReplaceSubstring changes the first occurrence after allocating a
 * complete replacement. A preceding percent sign escapes the substitution;
 * failure leaves the original string allocated and unchanged.
 */
BOOLEAN ReplaceSubstring(IN OUT CHAR16 **MainString, IN CHAR16 *SearchString, IN CHAR16 *ReplString);

/*
 * GUID parsing requires the canonical number of hexadecimal digits and
 * separators. IsValidHex alone also accepts an empty string; StringAsGuid
 * uses a zero-GUID sentinel for invalid input.
 */
BOOLEAN IsValidHex(CHAR16 *Input);
UINT64 StrToHex(CHAR16 *Input, UINTN Position, UINTN NumChars);
BOOLEAN IsGuid(CHAR16 *UnknownString);
CHAR16 * GuidAsString(EFI_GUID *GuidData);
EFI_GUID StringAsGuid(CHAR16 * InString);

CHAR16 *GetTimeString(VOID);
VOID DeleteStringList(STRING_LIST *StringList);

#endif

/*
 * BOOT / Diagnostics API
 *
 * Firmware log levels, output and lifecycle declarations.
 *
 * Log operations may fail independently of the action being traced. Callers
 * retain responsibility for EFI_STATUS handling.
 */

#ifndef __LOG_H_
#define __LOG_H_

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#include "efilib.h"
#define EFI_DEVICE_PATH_PROTOCOL EFI_DEVICE_PATH
#else
#include "../include/tiano_includes.h"
#endif

extern CHAR16           *gLogTemp;

#define LOG_LINE_NORMAL      1
#define LOG_LINE_SEPARATOR   2
#define LOG_LINE_THIN_SEP    3

#define LOGFILE L"boot.log"
#define LOGFILE_OLD L"boot.log-old"
/*
 * Formatting happens inside the level check. Arguments with side effects
 * would therefore execute only when that logging level is enabled. WriteToLog
 * receives the address of the shared temporary string.
 */
#define LOG(level, type, ...) \
    if (level <= GlobalConfig.LogLevel) { \
        gLogTemp = PoolPrint(__VA_ARGS__); \
        WriteToLog(&gLogTemp, type); \
    }

/*
 * StartLogging opens BOOT's own diagnostic file, optionally rotating old
 * logs. StopLogging closes the session; WriteToLog consumes a mutable
 * pointer to the shared formatting buffer. Logging errors must not
 * override image-launch status.
 */
EFI_STATUS StartLogging(BOOLEAN Restart);
VOID StopLogging(VOID);
VOID WriteToLog(CHAR16 **Message, UINTN LogLineType);

/* High-resolution diagnostic timing, explicitly gated by startup_diagnostics. */
VOID BootDiagCalibrateClock(VOID);
UINT64 BootDiagTicks(VOID);
UINT64 BootDiagElapsedMs(UINT64 Begin);
VOID BootDiagFlush(VOID);
VOID BootDiagHandleEnumeration(UINT64 Milliseconds, UINTN Count, EFI_STATUS Status);
VOID BootDiagVolumeTiming(UINTN Index, UINTN Total, CHAR16 *VolumeName, UINT64 Milliseconds);
VOID BootDiagFlushEarlyVolumes(VOID);

#endif

/*
 * BOOT / Checksum API
 *
 * CRC-32 checksum helper interface.
 *
 * Uses the reflected CRC-32 polynomial for binary metadata. A checksum is a
 * corruption check, not executable authentication.
 */

#ifndef __CRC32_H_
#define __CRC32_H_

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#include "efilib.h"
#else
#include "../include/tiano_includes.h"
#endif

UINT32 crc32(UINT32 crc, const VOID *buf, UINTN size);

#endif

/*
 * BOOT / GPT inspection API
 *
 * GPT metadata structures and inspection API.
 *
 * On-disk lengths, UUIDs and table checksums are parsed from raw blocks.
 * The returned partition records are descriptive, not mounted volumes.
 */

#ifndef __GPT_H_
#define __GPT_H_

#include "global.h"

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#include "efilib.h"
#else
#include "../include/tiano_includes.h"
#endif

#pragma pack(1)
typedef struct {
   UINT8   flags;
   UINT8   start_chs[3];
   UINT8   type;
   UINT8   end_chs[3];
   UINT32  start_lba;
   UINT32  size;
} MBR_PART_INFO;

typedef struct {
   UINT8            code[440];
   UINT32           diskSignature;
   UINT16           nulls;
   MBR_PART_INFO    partitions[4];
   UINT16           MBRSignature;
} MBR_RECORD;

typedef struct {
   UINT64  signature;
   UINT32  spec_revision;
   UINT32  header_size;
   /*
    * The checksum covers the header with this field set to zero. The
    * independent entry_crc32 covers the partition entry array and uses the
    * geometry specified later in this header.
    */
   UINT32  header_crc32;
   UINT32  reserved;
   UINT64  header_lba;
   UINT64  alternate_header_lba;
   UINT64  first_usable_lba;
   UINT64  last_usable_lba;
   UINT8   disk_guid[16];
   UINT64  entry_lba;
   UINT32  entry_count;
   UINT32  entry_size;
   UINT32  entry_crc32;
   UINT8   reserved2[420];
} GPT_HEADER;

typedef struct {
   UINT8   type_guid[16];
   UINT8   partition_guid[16];
   UINT64  start_lba;
   UINT64  end_lba;
   UINT64  attributes;
   CHAR16  name[36];
} GPT_ENTRY;

typedef struct _gpt_data {
   MBR_RECORD         *ProtectiveMBR;
   GPT_HEADER         *Header;
   GPT_ENTRY          *Entries;
   struct _gpt_data   *NextEntry;
} GPT_DATA;

#pragma pack(0)

/*
 * ReadGptData returns metadata from a selected volume after GPT structural
 * checks. Its allocated header/entry records belong to the GPT_DATA
 * object; ClearGptData releases that ownership.
 */
VOID ClearGptData(GPT_DATA *Data);
EFI_STATUS ReadGptData(BOOT_VOLUME *Volume, GPT_DATA **Data);

/*
 * Partition-table discovery and cached GUID lookup have scan-generation
 * lifetimes. A returned entry pointer must not be kept across
 * ForgetPartitionTables; checksum validity is not loader authenticity.
 */
GPT_ENTRY * FindPartWithGuid(EFI_GUID *Guid);
VOID ForgetPartitionTables(VOID);
VOID AddPartitionTable(BOOT_VOLUME *Volume);

#endif

/*
 * BOOT / read-only native LVM2 block-volume discovery
 *
 * Returns TRUE when at least one validated linear LVM2 logical volume is
 * published as an EFI Block/Disk I/O handle. Non-LVM machines are a no-op.
 */
#ifndef BOOT_LVM2_H
#define BOOT_LVM2_H
#include "global.h"
BOOLEAN LvmDiscoverVolumes(VOID);
/* Match only virtual EFI Block I/O handles published by BOOT's LVM mapper. */
BOOLEAN LvmIsPublishedHandle(EFI_HANDLE Handle);
#endif

/*
 * BOOT / Driver-binding interface
 *
 * Driver binding and controller classification interface. Handle flags
 * describe observed EFI protocol relationships. Binding can change the
 * handle inventory seen by later scans.
 */

#ifndef _DRIVER_SUPPORT
#define _DRIVER_SUPPORT

#ifdef __MAKEWITH_GNUEFI
#include <efi.h>
#else
#include "../include/tiano_includes.h"
#endif
/*
 * LoadDrivers counts candidate driver names, not successfully started EFI
 * drivers. A positive result triggers controller connection and rescan even
 * when firmware rejects a candidate. Connection can change handle bindings.
 */
#include "global.h"
/*
 * These flags describe observed protocol relationships. Image, driver and
 * controller roles can coexist on a single handle, so classification combines
 * the flags before the connection pass examines them.
 */
#define EFI_HANDLE_TYPE_UNKNOWN                     0x000
#define EFI_HANDLE_TYPE_IMAGE_HANDLE                0x001
#define EFI_HANDLE_TYPE_DRIVER_BINDING_HANDLE       0x002
#define EFI_HANDLE_TYPE_DEVICE_DRIVER               0x004
#define EFI_HANDLE_TYPE_BUS_DRIVER                  0x008
#define EFI_HANDLE_TYPE_DRIVER_CONFIGURATION_HANDLE 0x010
#define EFI_HANDLE_TYPE_DRIVER_DIAGNOSTICS_HANDLE   0x020
#define EFI_HANDLE_TYPE_COMPONENT_NAME_HANDLE       0x040
#define EFI_HANDLE_TYPE_DEVICE_HANDLE               0x080
#define EFI_HANDLE_TYPE_PARENT_HANDLE               0x100
#define EFI_HANDLE_TYPE_CONTROLLER_HANDLE           0x200
#define EFI_HANDLE_TYPE_CHILD_HANDLE                0x400

/*
 * Handle classification returns newly allocated parallel handle and flag
 * arrays. HandleCount applies to both arrays; the caller releases them
 * after connection decisions and must not assume every handle is a
 * controller.
 */
EFI_STATUS
LibScanHandleDatabase (
  EFI_HANDLE  DriverBindingHandle, OPTIONAL
  UINT32      *DriverBindingHandleIndex, OPTIONAL
  EFI_HANDLE  ControllerHandle, OPTIONAL
  UINT32      *ControllerHandleIndex, OPTIONAL
  UINTN       *HandleCount,
  EFI_HANDLE  **HandleBuffer,
  UINT32      **HandleType
  );
/*
 * Bind only a signature-selected filesystem reader, never arbitrary firmware
 * drivers. LoadDrivers indicates candidate names, not confirmed mounts.
 */
EFI_STATUS ConnectAllDriversToAllControllers(VOID);
/* Register a started BOOT EFI reader for physical and virtual volumes.
 * Driver image and its binding remain alive until BOOT exits firmware mode. */
VOID RegisterBootFilesystemDriver(EFI_HANDLE DriverHandle, CHAR16 *DriverName);
BOOLEAN LoadDrivers(VOID);

#endif
#endif
