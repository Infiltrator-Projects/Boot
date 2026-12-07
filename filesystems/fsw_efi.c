/*
 * BOOT / EFI filesystem bridge
 *
 * EFI protocol adapter for filesystem-neutral readers.
 *
 * Bridges Block I/O, Disk I/O, Driver Binding and Simple File System.
 * Published protocols and mounted state require paired teardown.
 */

#include "fsw_efi.h"
#include "fsw_core.h"
#ifdef __MAKEWITH_GNUEFI
/*
 * BOOT / EFI driver binding API
 *
 * EDK-compatible EFI Driver Binding protocol interface used by filesystem
 * drivers.
 *
 * The callbacks may install or uninstall controller protocols; these are
 * firmware-visible changes with strict handle/lifetime semantics.
 */

#ifndef _EFI_DRIVER_BINDING_H_
#define _EFI_DRIVER_BINDING_H_

#include <efidevp.h>

#define BOOT_EFI_DRIVER_BINDING_PROTOCOL_GUID \
  { \
    0x18a031ab, 0xb443, 0x4d1a, {0xa5, 0xc0, 0xc, 0x9, 0x26, 0x1e, 0x9f, 0x71} \
  }

#define EFI_FORWARD_DECLARATION(x) typedef struct _##x x

EFI_FORWARD_DECLARATION (BOOT_EFI_DRIVER_BINDING_PROTOCOL);

#pragma pack(1)

typedef struct {
  UINT8 Type;        

  UINT8 SubType;     

  UINT8 Length[2];   

} BOOT_EFI_DEVICE_PATH_PROTOCOL;

#pragma pack()
/*
 * Supported is the probe stage. Start establishes the controller binding and
 * publishes the per-volume filesystem protocol. Stop withdraws that interface
 * before freeing the state embedded around it.
 */
typedef
EFI_STATUS
(EFI_FUNCTION EFIAPI *EFI_DRIVER_BINDING_SUPPORTED) (
  IN BOOT_EFI_DRIVER_BINDING_PROTOCOL            * This,
  IN EFI_HANDLE                             ControllerHandle,
  IN BOOT_EFI_DEVICE_PATH_PROTOCOL               * RemainingDevicePath OPTIONAL
  )

;

typedef
EFI_STATUS
(EFI_FUNCTION EFIAPI *EFI_DRIVER_BINDING_START) (
  IN BOOT_EFI_DRIVER_BINDING_PROTOCOL            * This,
  IN EFI_HANDLE                             ControllerHandle,
  IN BOOT_EFI_DEVICE_PATH_PROTOCOL               * RemainingDevicePath OPTIONAL
  )

;

typedef
EFI_STATUS
(EFI_FUNCTION EFIAPI *EFI_DRIVER_BINDING_STOP) (
  IN BOOT_EFI_DRIVER_BINDING_PROTOCOL            * This,
  IN  EFI_HANDLE                            ControllerHandle,
  IN  UINTN                                 NumberOfChildren,
  IN  EFI_HANDLE                            * ChildHandleBuffer
  )

;

struct _BOOT_EFI_DRIVER_BINDING_PROTOCOL {
  EFI_DRIVER_BINDING_SUPPORTED  Supported;
  EFI_DRIVER_BINDING_START      Start;
  EFI_DRIVER_BINDING_STOP       Stop;
  UINT32                        Version;
  EFI_HANDLE                    ImageHandle;
  EFI_HANDLE                    DriverBindingHandle;
};

extern EFI_GUID gEfiDriverBindingProtocolGuid;

#endif
/*
 * BOOT / EFI component naming
 *
 * EDK driver component-name protocol interfaces used for filesystem driver
 * identity.
 *
 * Strings describe the controller/driver; names are not evidence of
 * successful mount or authenticated image loading.
 */

#ifndef __BOOT_EFI_COMPONENT_NAME_H__
#define __BOOT_EFI_COMPONENT_NAME_H__

#define BOOT_EFI_COMPONENT_NAME_PROTOCOL_GUID \
  { \
    0x107a772c, 0xd5e1, 0x11d4, {0x9a, 0x46, 0x0, 0x90, 0x27, 0x3f, 0xc1, 0x4d } \
  }

typedef struct _BOOT_EFI_COMPONENT_NAME_PROTOCOL  BOOT_EFI_COMPONENT_NAME_PROTOCOL;

/*
 * DriverName receives a pointer to text owned by the driver. The FSW
 * implementation selects its compiled-in name for the three-letter language
 * code eng and returns EFI_UNSUPPORTED for other requests.
 */
typedef
EFI_STATUS
(EFI_FUNCTION EFIAPI *BOOT_EFI_COMPONENT_NAME_GET_DRIVER_NAME)(
  IN BOOT_EFI_COMPONENT_NAME_PROTOCOL    *This,
  IN  CHAR8                                *Language,
  OUT CHAR16                               **DriverName
  );

typedef
EFI_STATUS
(EFI_FUNCTION EFIAPI *BOOT_EFI_COMPONENT_NAME_GET_CONTROLLER_NAME)(
  IN  BOOT_EFI_COMPONENT_NAME_PROTOCOL                      *This,
  IN  EFI_HANDLE                                              ControllerHandle,
  IN  EFI_HANDLE                                              ChildHandle        OPTIONAL,
  IN  CHAR8                                                   *Language,
  OUT CHAR16                                                  **ControllerName
  );

struct _BOOT_EFI_COMPONENT_NAME_PROTOCOL {
  BOOT_EFI_COMPONENT_NAME_GET_DRIVER_NAME      GetDriverName;
  BOOT_EFI_COMPONENT_NAME_GET_CONTROLLER_NAME  GetControllerName;

  CHAR8                                   *SupportedLanguages;
};

extern EFI_GUID gEfiComponentNameProtocolGuid;

#endif
#define gMyEfiSimpleFileSystemProtocolGuid FileSystemProtocol
#else
#define BOOT_EFI_DRIVER_BINDING_PROTOCOL EFI_DRIVER_BINDING_PROTOCOL
#define BOOT_EFI_COMPONENT_NAME_PROTOCOL EFI_COMPONENT_NAME_PROTOCOL
#define BOOT_EFI_COMPONENT_NAME_PROTOCOL_GUID EFI_COMPONENT_NAME_PROTOCOL_GUID
#define BOOT_EFI_DRIVER_BINDING_PROTOCOL_GUID EFI_DRIVER_BINDING_PROTOCOL_GUID
#define BOOT_EFI_DEVICE_PATH_PROTOCOL EFI_DEVICE_PATH_PROTOCOL
#define EFI_FILE_SYSTEM_VOLUME_LABEL_INFO_ID    \
    { 0xDB47D7D3,0xFE81, 0x11d3, {0x9A, 0x35, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D} }
#define gMyEfiSimpleFileSystemProtocolGuid gEfiSimpleFileSystemProtocolGuid
#endif

#include "../include/version.h"

#define DEBUG_LEVEL 0

#ifndef FSTYPE

#define FSTYPE ext2
#endif

EFI_GUID gMyEfiDriverBindingProtocolGuid = BOOT_EFI_DRIVER_BINDING_PROTOCOL_GUID;
EFI_GUID gMyEfiComponentNameProtocolGuid = BOOT_EFI_COMPONENT_NAME_PROTOCOL_GUID;
EFI_GUID gMyEfiDiskIoProtocolGuid = BOOT_EFI_DISK_IO_PROTOCOL_GUID;
EFI_GUID gMyEfiBlockIoProtocolGuid = BOOT_EFI_BLOCK_IO_PROTOCOL_GUID;
EFI_GUID gMyEfiFileInfoGuid = EFI_FILE_INFO_ID;
EFI_GUID gMyEfiFileSystemInfoGuid = EFI_FILE_SYSTEM_INFO_ID;
EFI_GUID gMyEfiFileSystemVolumeLabelInfoIdGuid = EFI_FILE_SYSTEM_VOLUME_LABEL_INFO_ID;

#define FSW_EFI_STRINGIFY(x) #x

#define FSW_EFI_DRIVER_NAME(t) L"BOOT " FSW_EFI_STRINGIFY(t) L" File System Driver"

/* Probe controller eligibility without mounting the filesystem. Acquire
 * Disk I/O with BY_DRIVER, release that claim, then test Block I/O; a
 * successful result establishes protocol accessibility only, not a valid
 * volume signature or a successful driver start.
 */
EFI_STATUS EFIAPI fsw_efi_DriverBinding_Supported(IN BOOT_EFI_DRIVER_BINDING_PROTOCOL  *This,
                                                  IN EFI_HANDLE                          ControllerHandle,
                                                  IN BOOT_EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath);
/*
 * UEFI driver-binding start operation for a filesystem-backed controller.
 * This is a firmware protocol integration layer: the mounted FSW volume
 * becomes visible through EFI Simple File System only when registration
 * completes, and teardown must reverse controller claims and allocations.
 */
EFI_STATUS EFIAPI fsw_efi_DriverBinding_Start(IN BOOT_EFI_DRIVER_BINDING_PROTOCOL  *This,
                                              IN EFI_HANDLE                          ControllerHandle,
                                              IN BOOT_EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath);
EFI_STATUS EFIAPI fsw_efi_DriverBinding_Stop(IN BOOT_EFI_DRIVER_BINDING_PROTOCOL  *This,
                                             IN EFI_HANDLE                          ControllerHandle,
                                             IN UINTN                               NumberOfChildren,
                                             IN EFI_HANDLE                          *ChildHandleBuffer);

EFI_STATUS EFIAPI fsw_efi_ComponentName_GetDriverName(IN  BOOT_EFI_COMPONENT_NAME_PROTOCOL  *This,
                                                      IN  CHAR8                               *Language,
                                                      OUT CHAR16                              **DriverName);
EFI_STATUS EFIAPI fsw_efi_ComponentName_GetControllerName(IN  BOOT_EFI_COMPONENT_NAME_PROTOCOL  *This,
                                                          IN  EFI_HANDLE                          ControllerHandle,
                                                          IN  EFI_HANDLE                          ChildHandle  OPTIONAL,
                                                          IN  CHAR8                               *Language,
                                                          OUT CHAR16                              **ControllerName);

/* Hook invoked when FSW changes its logical or physical geometry. This EFI
 * adapter currently has no per-volume adjustment here; read-cache geometry
 * is handled separately, so callers must not infer that block-size changes
 * automatically invalidate all previously cached bytes.
 */
void EFIAPI fsw_efi_change_blocksize(struct fsw_volume *vol,
                              fsw_u32 old_phys_blocksize, fsw_u32 old_log_blocksize,
                              fsw_u32 new_phys_blocksize, fsw_u32 new_log_blocksize);
fsw_status_t EFIAPI fsw_efi_read_block(struct fsw_volume *vol, fsw_u64 phys_bno, void *buffer);

EFI_STATUS fsw_efi_map_status(fsw_status_t fsw_status, FSW_VOLUME_DATA *Volume);

/* Produce a newly owned EFI_FILE_PROTOCOL root-directory handle from the
 * backend's mounted root dnode. A fresh open clears the global read cache;
 * it does not remount the filesystem or transfer ownership of the volume.
 */
EFI_STATUS EFIAPI fsw_efi_FileSystem_OpenVolume(IN EFI_FILE_IO_INTERFACE *This,
                                                OUT EFI_FILE_PROTOCOL **Root);
EFI_STATUS fsw_efi_dnode_to_FileHandle(IN struct fsw_dnode *dno,
                                       OUT EFI_FILE_PROTOCOL **NewFileHandle);

EFI_STATUS fsw_efi_file_read(IN FSW_FILE_DATA *File,
                             IN OUT UINTN *BufferSize,
                             OUT VOID *Buffer);
EFI_STATUS fsw_efi_file_getpos(IN FSW_FILE_DATA *File,
                               OUT UINT64 *Position);
EFI_STATUS fsw_efi_file_setpos(IN FSW_FILE_DATA *File,
                               IN UINT64 Position);

EFI_STATUS fsw_efi_dir_open(IN FSW_FILE_DATA *File,
                            OUT EFI_FILE_PROTOCOL **NewHandle,
                            IN CHAR16 *FileName,
                            IN UINT64 OpenMode,
                            IN UINT64 Attributes);
EFI_STATUS fsw_efi_dir_read(IN FSW_FILE_DATA *File,
                            IN OUT UINTN *BufferSize,
                            OUT VOID *Buffer);
EFI_STATUS fsw_efi_dir_setpos(IN FSW_FILE_DATA *File,
                              IN UINT64 Position);

EFI_STATUS fsw_efi_dnode_getinfo(IN FSW_FILE_DATA *File,
                                 IN EFI_GUID *InformationType,
                                 IN OUT UINTN *BufferSize,
                                 OUT VOID *Buffer);
EFI_STATUS fsw_efi_dnode_fill_FileInfo(IN FSW_VOLUME_DATA *Volume,
                                       IN struct fsw_dnode *dno,
                                       IN OUT UINTN *BufferSize,
                                       OUT VOID *Buffer);

#define CACHE_SIZE 131072  
struct cache_data {
   fsw_u8            *Cache;
   fsw_u64           CacheStart;
   BOOLEAN           CacheValid;
   FSW_VOLUME_DATA   *Volume;  
};

#define NUM_CACHES 2  
static struct cache_data    Caches[NUM_CACHES];
static int LastRead = -1;

BOOT_EFI_DRIVER_BINDING_PROTOCOL fsw_efi_DriverBinding_table = {
    fsw_efi_DriverBinding_Supported,
    fsw_efi_DriverBinding_Start,
    fsw_efi_DriverBinding_Stop,
    0x10,
    NULL,
    NULL
};

BOOT_EFI_COMPONENT_NAME_PROTOCOL fsw_efi_ComponentName_table = {
    fsw_efi_ComponentName_GetDriverName,
    fsw_efi_ComponentName_GetControllerName,
    (CHAR8*) "eng"
};

struct fsw_host_table   fsw_efi_host_table = {
    FSW_STRING_TYPE_UTF16,

    fsw_efi_change_blocksize,
    fsw_efi_read_block
};

extern struct fsw_fstype_table   FSW_FSTYPE_TABLE_NAME(FSTYPE);

/*
 * Release the two process-global read-ahead windows, clearing their volume
 * identity, start offsets, validity bits and last-use position. Because these
 * windows are shared rather than owned by a single FSW_VOLUME_DATA, invalidation
 * is a global cache operation, not a local dnode close or EFI file flush.
 */
VOID EFIAPI fsw_efi_clear_cache(VOID) {
   int i;

   for (i = 0; i < NUM_CACHES; i++) {
      if (Caches[i].Cache != NULL) {
         FreePool(Caches[i].Cache);
         Caches[i].Cache = NULL;
      }  
            Caches[i].CacheStart = 0;
            Caches[i].CacheValid = FALSE;
            Caches[i].Volume = NULL;
   }
   LastRead = -1;
}  

/*
 * Register this image's Driver Binding and Component Name protocols with UEFI.
 * The first InstallProtocolInterface is published before the second call;
 * a failure of the second returns its status but does not visibly unregister
 * the first. This is a partial-registration failure path, not an atomic
 * driver-start transaction. No filesystem volume is mounted by entry alone.
 */
EFI_STATUS EFIAPI fsw_efi_main(IN EFI_HANDLE         ImageHandle,
                               IN EFI_SYSTEM_TABLE   *SystemTable)
{
    EFI_STATUS  Status;

#ifndef __MAKEWITH_TIANO

    InitializeLib(ImageHandle, SystemTable);
#endif

    fsw_efi_DriverBinding_table.ImageHandle          = ImageHandle;
    fsw_efi_DriverBinding_table.DriverBindingHandle  = ImageHandle;

    Status = boot_call4_wrapper(BS->InstallProtocolInterface, &fsw_efi_DriverBinding_table.DriverBindingHandle,
                                          &gMyEfiDriverBindingProtocolGuid,
                                          EFI_NATIVE_INTERFACE,
                                          &fsw_efi_DriverBinding_table);
    if (EFI_ERROR (Status)) {
        return Status;
    }

    Status = boot_call4_wrapper(BS->InstallProtocolInterface, &fsw_efi_DriverBinding_table.DriverBindingHandle,
                                          &gMyEfiComponentNameProtocolGuid,
                                          EFI_NATIVE_INTERFACE,
                                          &fsw_efi_ComponentName_table);
    if (EFI_ERROR (Status)) {
        return Status;
    }

    return EFI_SUCCESS;
}

#ifdef __MAKEWITH_GNUEFI
EFI_DRIVER_ENTRY_POINT(fsw_efi_main)
#endif

EFI_STATUS EFIAPI fsw_efi_DriverBinding_Supported(IN BOOT_EFI_DRIVER_BINDING_PROTOCOL  *This,
                                                  IN EFI_HANDLE                   ControllerHandle,
                                                  IN BOOT_EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath)
{
    EFI_STATUS          Status;
    EFI_DISK_IO         *DiskIo;

    Status = boot_call6_wrapper(BS->OpenProtocol, ControllerHandle,
                              &gMyEfiDiskIoProtocolGuid,
                              (VOID **) &DiskIo,
                              This->DriverBindingHandle,
                              ControllerHandle,
                              EFI_OPEN_PROTOCOL_BY_DRIVER);
    if (EFI_ERROR(Status))
        return Status;

    boot_call4_wrapper(BS->CloseProtocol, ControllerHandle,
                      &gMyEfiDiskIoProtocolGuid,
                      This->DriverBindingHandle,
                      ControllerHandle);

    Status = boot_call6_wrapper(BS->OpenProtocol, ControllerHandle,
                              &gMyEfiBlockIoProtocolGuid,
                              NULL,
                              This->DriverBindingHandle,
                              ControllerHandle,
                              EFI_OPEN_PROTOCOL_TEST_PROTOCOL);
    return Status;
}

/*
 * Opens a controller's block/disk protocols and mounts a backend before
 * installing Simple File System. An error must unwind the opened protocols.
 * Failure to allocate the volume record closes the Disk I/O protocol
 * acquired by this binding and returns EFI_OUT_OF_RESOURCES before accessing
 * the record. The later mount/protocol-install cleanup remains independent.
 *
 * BlockIo is borrowed using GET_PROTOCOL, while DiskIo is claimed with
 * BY_DRIVER and requires CloseProtocol. Volume owns the FSW mount and the
 * storage of the EFI Simple File System protocol embedded within it. A
 * successful protocol installation transfers no ownership of that storage:
 * it must remain alive until UninstallMultipleProtocolInterfaces succeeds.
 * The empty error branch after installation does not skip cleanup; the
 * following shared failure path unmounts and closes the acquired resources.
 * A successful return implies the mounted FSW volume and installed protocol
 * share one live Volume allocation. Disk I/O remains open BY_DRIVER until Stop
 * removes the protocol and unmounts the FSW backend. The shared cache is
 * cleared at Stop rather than at this installation point. The firmware's
 * controller and media IDs may change independently of this retained state;
 * mounting is not evidence that arbitrary filesystem metadata is validated.
 */
EFI_STATUS EFIAPI fsw_efi_DriverBinding_Start(IN BOOT_EFI_DRIVER_BINDING_PROTOCOL  *This,
                                              IN EFI_HANDLE                   ControllerHandle,
                                              IN BOOT_EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath)
{
    EFI_STATUS          Status;
    EFI_BLOCK_IO        *BlockIo;
    EFI_DISK_IO         *DiskIo;
    FSW_VOLUME_DATA     *Volume;

#if DEBUG_LEVEL
    Print(L"fsw_efi_DriverBinding_Start\n");
#endif

    Status = boot_call6_wrapper(BS->OpenProtocol, ControllerHandle,
                              &gMyEfiBlockIoProtocolGuid,
                              (VOID **) &BlockIo,
                              This->DriverBindingHandle,
                              ControllerHandle,
                              EFI_OPEN_PROTOCOL_GET_PROTOCOL);    
    if (EFI_ERROR(Status)) {

        return Status;
    }

    Status = boot_call6_wrapper(BS->OpenProtocol, ControllerHandle,
                              &gMyEfiDiskIoProtocolGuid,
                              (VOID **) &DiskIo,
                              This->DriverBindingHandle,
                              ControllerHandle,
                              EFI_OPEN_PROTOCOL_BY_DRIVER);
    if (EFI_ERROR(Status)) {
        Print(L"Fsw ERROR: OpenProtocol(DiskIo) returned %x\n", Status);
        return Status;
    }

    Volume = AllocateZeroPool(sizeof(FSW_VOLUME_DATA));
    if (Volume == NULL) {
        boot_call4_wrapper(BS->CloseProtocol, ControllerHandle,
                           &gMyEfiDiskIoProtocolGuid,
                           This->DriverBindingHandle, ControllerHandle);
        return EFI_OUT_OF_RESOURCES;
    }
    Volume->Signature       = FSW_VOLUME_DATA_SIGNATURE;
    Volume->Handle          = ControllerHandle;
    Volume->DiskIo          = DiskIo;
    Volume->MediaId         = BlockIo->Media->MediaId;
    Volume->LastIOStatus    = EFI_SUCCESS;

    Status = fsw_efi_map_status(fsw_mount(Volume, &fsw_efi_host_table,
                                          &FSW_FSTYPE_TABLE_NAME(FSTYPE), &Volume->vol),
                                Volume);
    if (!EFI_ERROR(Status)) {

        Volume->FileSystem.Revision     = EFI_FILE_IO_INTERFACE_REVISION;
        Volume->FileSystem.OpenVolume   = fsw_efi_FileSystem_OpenVolume;
        Status = boot_call4_wrapper(BS->InstallMultipleProtocolInterfaces, &ControllerHandle,
                                                       &gMyEfiSimpleFileSystemProtocolGuid,
                                                       &Volume->FileSystem,
                                                       NULL);
        if (EFI_ERROR(Status)) {

        }
    }

    if (EFI_ERROR(Status)) {
        if (Volume->vol != NULL)
            fsw_unmount(Volume->vol);
        FreePool(Volume);

        boot_call4_wrapper(BS->CloseProtocol, ControllerHandle,
                          &gMyEfiDiskIoProtocolGuid,
                          This->DriverBindingHandle,
                          ControllerHandle);
    }
    return Status;
}

/*
 * Unpublish Simple File System before freeing the embedded protocol's
 * containing volume. If firmware refuses the uninstall, return immediately
 * while that volume is still live. After detachment, unmount FSW, close Disk
 * I/O and clear the read cache.
 */
EFI_STATUS EFIAPI fsw_efi_DriverBinding_Stop(IN  BOOT_EFI_DRIVER_BINDING_PROTOCOL  *This,
                                             IN  EFI_HANDLE                   ControllerHandle,
                                             IN  UINTN                        NumberOfChildren,
                                             IN  EFI_HANDLE                   *ChildHandleBuffer)
{
    EFI_STATUS          Status;
    EFI_FILE_IO_INTERFACE *FileSystem;
    FSW_VOLUME_DATA     *Volume;

#if DEBUG_LEVEL
    Print(L"fsw_efi_DriverBinding_Stop\n");
#endif

    Status = boot_call6_wrapper(BS->OpenProtocol, ControllerHandle,
                              &gMyEfiSimpleFileSystemProtocolGuid,
                              (VOID **) &FileSystem,
                              This->DriverBindingHandle,
                              ControllerHandle,
                              EFI_OPEN_PROTOCOL_GET_PROTOCOL);
    if (EFI_ERROR(Status))
        return EFI_UNSUPPORTED;

    Volume = FSW_VOLUME_FROM_FILE_SYSTEM(FileSystem);

    Status = boot_call4_wrapper(BS->UninstallMultipleProtocolInterfaces, ControllerHandle,
                                                     &gMyEfiSimpleFileSystemProtocolGuid, &Volume->FileSystem,
                                                     NULL);
    if (EFI_ERROR(Status)) {

        return Status;
    }
#if DEBUG_LEVEL
    Print(L"fsw_efi_DriverBinding_Stop: protocol uninstalled successfully\n");
#endif

    if (Volume->vol != NULL)
        fsw_unmount(Volume->vol);
    FreePool(Volume);

    Status = boot_call4_wrapper(BS->CloseProtocol, ControllerHandle,
                               &gMyEfiDiskIoProtocolGuid,
                               This->DriverBindingHandle,
                               ControllerHandle);

    fsw_efi_clear_cache();

    return Status;
}

EFI_STATUS EFIAPI fsw_efi_ComponentName_GetDriverName(IN  BOOT_EFI_COMPONENT_NAME_PROTOCOL  *This,
                                                      IN  CHAR8                        *Language,
                                                      OUT CHAR16                       **DriverName)
{
    if (Language == NULL || DriverName == NULL)
        return EFI_INVALID_PARAMETER;

    if (Language[0] == 'e' && Language[1] == 'n' && Language[2] == 'g' && Language[3] == 0) {
        *DriverName = FSW_EFI_DRIVER_NAME(FSTYPE);
        return EFI_SUCCESS;
    }
    return EFI_UNSUPPORTED;
}

EFI_STATUS EFIAPI fsw_efi_ComponentName_GetControllerName(IN  BOOT_EFI_COMPONENT_NAME_PROTOCOL    *This,
                                                          IN  EFI_HANDLE                     ControllerHandle,
                                                          IN  EFI_HANDLE                     ChildHandle  OPTIONAL,
                                                          IN  CHAR8                          *Language,
                                                          OUT CHAR16                         **ControllerName)
{
    return EFI_UNSUPPORTED;
}

void EFIAPI fsw_efi_change_blocksize(struct fsw_volume *vol,
                              fsw_u32 old_phys_blocksize, fsw_u32 old_log_blocksize,
                              fsw_u32 new_phys_blocksize, fsw_u32 new_log_blocksize)
{

}

/**
 * Translate a physical block number to a byte offset before calling
 * DiskIo.ReadDisk. This EFI adapter has two 128-KiB read-ahead windows in
 * addition to FSW's per-volume pinned block cache. A hit must cover the full
 * requested block and belong to the same volume.
 *
 * A failed wide read or buffer allocation triggers a single-block read, which
 * also permits reads near the end of the device. LastIOStatus records the final
 * firmware result for the status mapper.
 *
 * UNVERIFIED SAFETY CONDITIONS: StartRead multiplies a disk-supplied block
 * number by phys_blocksize without an overflow guard. The cache-hit test adds
 * block size and cache extent endpoints without proving those additions fit
 * UINT64. Successful use therefore presupposes in-range geometry and a request
 * that fits the destination buffer; the current adapter does not establish
 * either condition before DiskIo.ReadDisk/CopyMem. A stale cache window is also
 * observable if cache invalidation is missed during controller/media changes.
 * These are limitations of this implementation, not validation guarantees.
 *
 * Error-domain invariant: this callback returns FSW_SUCCESS or
 * FSW_IO_ERROR, never a raw EFI_STATUS. The exact Disk I/O failure is
 * preserved in Volume->LastIOStatus for mapping to EFI at the call site,
 * including the NULL-buffer failure path.
 * The cache is indexed using Volume and byte positions; the code does not
 * prove that a cache hit is safe following changed media geometry. These
 * facts must be tested and corrected in implementation before documenting a
 * stable public read/error contract.
 */
fsw_status_t EFIAPI fsw_efi_read_block(struct fsw_volume *vol, fsw_u64 phys_bno, void *buffer) {
   int              i, ReadCache = -1;
   FSW_VOLUME_DATA  *Volume = (FSW_VOLUME_DATA *)vol->host_data;
   EFI_STATUS       Status = EFI_SUCCESS;
   BOOLEAN          ReadOneBlock = FALSE;
   UINT64           StartRead = (UINT64) phys_bno * (UINT64) vol->phys_blocksize;

   if (buffer == NULL) {
      Volume->LastIOStatus = EFI_BAD_BUFFER_SIZE;
      return FSW_IO_ERROR;
   }

   if (LastRead < 0) {
      fsw_efi_clear_cache();
   }  

   i = 0;
   do {
      if ((Caches[i].Volume == Volume) &&
          (Caches[i].CacheValid == TRUE) &&
          (StartRead >= Caches[i].CacheStart) &&
          ((StartRead + vol->phys_blocksize) <= (Caches[i].CacheStart + CACHE_SIZE))) {
         ReadCache = i;
      }
      i++;
   } while ((i < NUM_CACHES) && (ReadCache < 0));

   if (ReadCache < 0) {
      if (LastRead == -1)
         LastRead = 1;
      ReadCache = 1 - LastRead;  
      Caches[ReadCache].CacheValid = FALSE;
      if (Caches[ReadCache].Cache == NULL)
         Caches[ReadCache].Cache = AllocatePool(CACHE_SIZE);
      if (Caches[ReadCache].Cache != NULL) {

         Status = boot_call5_wrapper(Volume->DiskIo->ReadDisk, Volume->DiskIo, Volume->MediaId,
                                      StartRead, (UINTN) CACHE_SIZE, (VOID*) Caches[ReadCache].Cache);
         if (!EFI_ERROR(Status)) {
            Caches[ReadCache].CacheStart = StartRead;
            Caches[ReadCache].CacheValid = TRUE;
            Caches[ReadCache].Volume = Volume;
            LastRead = ReadCache;
         } else {
            ReadOneBlock = TRUE;
         }
      } else {
         ReadOneBlock = TRUE;
      }  
   }  

   if (Caches[ReadCache].Cache != NULL && Caches[ReadCache].CacheValid == TRUE && vol->phys_blocksize > 0) {
      boot_call3_wrapper(gBS->CopyMem, buffer,
                          &Caches[ReadCache].Cache[StartRead - Caches[ReadCache].CacheStart],
                          vol->phys_blocksize);
   } else {
      ReadOneBlock = TRUE;
   }

   if (ReadOneBlock) {  
      Status = boot_call5_wrapper(Volume->DiskIo->ReadDisk, Volume->DiskIo, Volume->MediaId,
                                   phys_bno * vol->phys_blocksize,
                                   (UINTN) vol->phys_blocksize,
                                   (VOID*) buffer);
   }
   Volume->LastIOStatus = Status;

   /* EFI_STATUS and fsw_status_t are independent error domains.
    * Retain the precise underlying Disk I/O error in LastIOStatus, and
    * propagate only FSW_IO_ERROR across this filesystem-neutral callback.
    * Passing raw EFI_STATUS caused failures to become EFI_DEVICE_ERROR,
    * concealing whether a virtual volume read actually failed. */
   return EFI_ERROR(Status) ? FSW_IO_ERROR : FSW_SUCCESS;
}  

/*
 * Maps filesystem-neutral errors into EFI_STATUS; translating unsupported
 * or corrupt media into success would expose invalid root handles.
 */
EFI_STATUS fsw_efi_map_status(fsw_status_t fsw_status, FSW_VOLUME_DATA *Volume)
{
    switch (fsw_status) {
        case FSW_SUCCESS:
            return EFI_SUCCESS;
        case FSW_OUT_OF_MEMORY:
            return EFI_VOLUME_CORRUPTED;
        case FSW_IO_ERROR:
            return Volume->LastIOStatus;
        case FSW_UNSUPPORTED:
            return EFI_UNSUPPORTED;
        case FSW_NOT_FOUND:
            return EFI_NOT_FOUND;
        case FSW_VOLUME_CORRUPTED:
            return EFI_VOLUME_CORRUPTED;
        default:
            return EFI_DEVICE_ERROR;
    }
}

EFI_STATUS EFIAPI fsw_efi_FileSystem_OpenVolume(IN EFI_FILE_IO_INTERFACE *This,
                                                OUT EFI_FILE_PROTOCOL **Root)
{
    EFI_STATUS          Status;
    FSW_VOLUME_DATA     *Volume = FSW_VOLUME_FROM_FILE_SYSTEM(This);

#if DEBUG_LEVEL
    Print(L"fsw_efi_FileSystem_OpenVolume\n");
#endif

    fsw_efi_clear_cache();
    Status = fsw_efi_dnode_to_FileHandle(Volume->vol->root, Root);

    return Status;
}

/*
 * Only a directory handle can resolve a relative child in this read-only
 * filesystem protocol. A regular file handle is not a directory iterator;
 * it returns EFI_UNSUPPORTED without allocating a child handle.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_Open(IN EFI_FILE_PROTOCOL *This,
                                          OUT EFI_FILE_PROTOCOL **NewHandle,
                                          IN CHAR16 *FileName,
                                          IN UINT64 OpenMode,
                                          IN UINT64 Attributes)
{
    FSW_FILE_DATA      *File = FSW_FILE_FROM_FILE_HANDLE(This);

    if (File->Type == FSW_EFI_FILE_TYPE_DIR)
        return fsw_efi_dir_open(File, NewHandle, FileName, OpenMode, Attributes);

    return EFI_UNSUPPORTED;
}

/*
 * Closing an EFI file releases the embedded FSW stream, then its containing
 * FSW_FILE_DATA allocation. This invalidates This itself: callers must not
 * access the EFI_FILE_PROTOCOL pointer after a successful close.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_Close(IN EFI_FILE_PROTOCOL *This)
{
    FSW_FILE_DATA      *File = FSW_FILE_FROM_FILE_HANDLE(This);

#if DEBUG_LEVEL
    Print(L"fsw_efi_FileHandle_Close\n");
#endif

    fsw_shandle_close(&File->shand);
    FreePool(File);

    return EFI_SUCCESS;
}

/*
 * This read-only backend can close a handle but cannot delete its backing
 * filesystem node. A successful close is reported as EFI_WARN_DELETE_FAILURE;
 * it must not be interpreted as a successful mutation of media contents.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_Delete(IN EFI_FILE_PROTOCOL *This)
{
    EFI_STATUS          Status;

    Status = boot_call1_wrapper(This->Close, This);
    if (Status == EFI_SUCCESS) {

        Status = EFI_WARN_DELETE_FAILURE;
    }

    return Status;
}

/*
 * Translates EFI file-protocol Read semantics to filesystem-neutral handles;
 * returned buffer sizes and end-of-file state must follow EFI conventions.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_Read(IN EFI_FILE_PROTOCOL *This,
                                          IN OUT UINTN *BufferSize,
                                          OUT VOID *Buffer)
{
    FSW_FILE_DATA      *File = FSW_FILE_FROM_FILE_HANDLE(This);

    if (File->Type == FSW_EFI_FILE_TYPE_FILE)
        return fsw_efi_file_read(File, BufferSize, Buffer);
    else if (File->Type == FSW_EFI_FILE_TYPE_DIR)
        return fsw_efi_dir_read(File, BufferSize, Buffer);
    return EFI_UNSUPPORTED;
}

/*
 * Expose the backend as read-only: no data bytes are written and no output
 * buffer size adjustment is attempted. The error is EFI_WRITE_PROTECTED,
 * not a successful zero-length write or a writable FSW feature flag.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_Write(IN EFI_FILE_PROTOCOL *This,
                                           IN OUT UINTN *BufferSize,
                                           IN VOID *Buffer)
{

    return EFI_WRITE_PROTECTED;
}

/*
 * Expose the independent stream byte cursor only for ordinary file handles;
 * directory enumeration state has a distinct representation and is rejected.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_GetPosition(IN EFI_FILE_PROTOCOL *This,
                                                 OUT UINT64 *Position)
{
    FSW_FILE_DATA      *File = FSW_FILE_FROM_FILE_HANDLE(This);

    if (File->Type == FSW_EFI_FILE_TYPE_FILE)
        return fsw_efi_file_getpos(File, Position);

    return EFI_UNSUPPORTED;
}

/*
 * Dispatch seek operations according to handle type. Files use a byte cursor,
 * while directories use their backend enumeration cursor. The encoded
 * positions are not interchangeable between these two handle classes.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_SetPosition(IN EFI_FILE_PROTOCOL *This,
                                                 IN UINT64 Position)
{
    FSW_FILE_DATA      *File = FSW_FILE_FROM_FILE_HANDLE(This);

    if (File->Type == FSW_EFI_FILE_TYPE_FILE)
        return fsw_efi_file_setpos(File, Position);
    else if (File->Type == FSW_EFI_FILE_TYPE_DIR)
        return fsw_efi_dir_setpos(File, Position);
    return EFI_UNSUPPORTED;
}

/*
 * Delegate EFI information-class and buffer-size negotiation to the dnode
 * adapter. The caller retains ownership of its supplied information buffer;
 * a successful query does not allocate a new EFI file handle.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_GetInfo(IN EFI_FILE_PROTOCOL *This,
                                             IN EFI_GUID *InformationType,
                                             IN OUT UINTN *BufferSize,
                                             OUT VOID *Buffer)
{
    FSW_FILE_DATA      *File = FSW_FILE_FROM_FILE_HANDLE(This);

    return fsw_efi_dnode_getinfo(File, InformationType, BufferSize, Buffer);
}

/*
 * Metadata mutation is not supported by the read-only FSW bridge.
 * A writable-looking information class does not override this rejection.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_SetInfo(IN EFI_FILE_PROTOCOL *This,
                                             IN EFI_GUID *InformationType,
                                             IN UINTN BufferSize,
                                             IN VOID *Buffer)
{

    return EFI_WRITE_PROTECTED;
}

/*
 * No mutable file data are buffered for persistence. This implementation
 * reports EFI_WRITE_PROTECTED, rather than treating Flush as a successful
 * durability or disk-write operation.
 */
EFI_STATUS EFIAPI fsw_efi_FileHandle_Flush(IN EFI_FILE_PROTOCOL *This)
{

    return EFI_WRITE_PROTECTED;
}

/**
 * Fill the node and accept only directories and ordinary files. The returned
 * EFI_FILE_PROTOCOL is embedded in FSW_FILE_DATA, alongside a new stream handle
 * that retains the node and owns its cursor. Closing one EFI handle therefore
 * does not move a second handle on the same inode.
 */
EFI_STATUS fsw_efi_dnode_to_FileHandle(IN struct fsw_dnode *dno,
                                       OUT EFI_FILE_PROTOCOL **NewFileHandle)
{
    EFI_STATUS          Status;
    FSW_FILE_DATA       *File;

    Status = fsw_efi_map_status(fsw_dnode_fill(dno), (FSW_VOLUME_DATA *)dno->vol->host_data);
    if (EFI_ERROR(Status))
        return Status;

    if (dno->type != FSW_DNODE_TYPE_FILE && dno->type != FSW_DNODE_TYPE_DIR)
        return EFI_UNSUPPORTED;

    File = AllocateZeroPool(sizeof(FSW_FILE_DATA));
    if (File == NULL)
        return EFI_OUT_OF_RESOURCES;
    File->Signature = FSW_FILE_DATA_SIGNATURE;
    if (dno->type == FSW_DNODE_TYPE_FILE)
        File->Type = FSW_EFI_FILE_TYPE_FILE;
    else if (dno->type == FSW_DNODE_TYPE_DIR)
        File->Type = FSW_EFI_FILE_TYPE_DIR;

    Status = fsw_efi_map_status(fsw_shandle_open(dno, &File->shand),
                                (FSW_VOLUME_DATA *)dno->vol->host_data);
    if (EFI_ERROR(Status)) {
        FreePool(File);
        return Status;
    }

    File->FileHandle.Revision    = EFI_FILE_HANDLE_REVISION;
    File->FileHandle.Open        = fsw_efi_FileHandle_Open;
    File->FileHandle.Close       = fsw_efi_FileHandle_Close;
    File->FileHandle.Delete      = fsw_efi_FileHandle_Delete;
    File->FileHandle.Read        = fsw_efi_FileHandle_Read;
    File->FileHandle.Write       = fsw_efi_FileHandle_Write;
    File->FileHandle.GetPosition = fsw_efi_FileHandle_GetPosition;
    File->FileHandle.SetPosition = fsw_efi_FileHandle_SetPosition;
    File->FileHandle.GetInfo     = fsw_efi_FileHandle_GetInfo;
    File->FileHandle.SetInfo     = fsw_efi_FileHandle_SetInfo;
    File->FileHandle.Flush       = fsw_efi_FileHandle_Flush;

    *NewFileHandle = &File->FileHandle;
    return EFI_SUCCESS;
}

/**
 * A UINTN-sized EFI request is narrowed to fsw_u32 for the shared reader. Copy
 * that in/out count back to BufferSize on return. A large request is not split
 * into several operations by this adapter.
 */
EFI_STATUS fsw_efi_file_read(IN FSW_FILE_DATA *File,
                             IN OUT UINTN *BufferSize,
                             OUT VOID *Buffer)
{
    EFI_STATUS          Status;
    fsw_u32             buffer_size;

#if DEBUG_LEVEL
    Print(L"fsw_efi_file_read %d bytes\n", *BufferSize);
#endif

    buffer_size = (fsw_u32)*BufferSize;
    Status = fsw_efi_map_status(fsw_shandle_read(&File->shand, &buffer_size, Buffer),
                                (FSW_VOLUME_DATA *)File->shand.dnode->vol->host_data);
    *BufferSize = buffer_size;

    return Status;
}

/*
 * Return the current logical byte offset of this open stream.
 * Independent EFI file handles for the same inode hold separate cursors.
 */
EFI_STATUS fsw_efi_file_getpos(IN FSW_FILE_DATA *File,
                               OUT UINT64 *Position)
{
    *Position = File->shand.pos;
    return EFI_SUCCESS;
}

/*
 * The all-ones UEFI offset selects EOF; other positions are assigned in
 * bytes without performing I/O. Offset validity is deferred until reading.
 */
EFI_STATUS fsw_efi_file_setpos(IN FSW_FILE_DATA *File, IN UINT64 Position)
{
    if (Position == 0xFFFFFFFFFFFFFFFFULL)
        File->shand.pos = File->shand.dnode->size;
    else
        File->shand.pos = Position;
    return EFI_SUCCESS;
}

/**
 * Accept EFI_FILE_MODE_READ. Wrap the caller's CHAR16 path as a counted, borrowed
 * fsw_string. Look up the node using EFI backslash separators, resolve a final
 * symbolic link, and create an EFI handle. Each intermediate node reference is
 * released after the next stage acquires its own.
 */
EFI_STATUS fsw_efi_dir_open(IN FSW_FILE_DATA *File,
                            OUT EFI_FILE_PROTOCOL **NewHandle,
                            IN CHAR16 *FileName,
                            IN UINT64 OpenMode,
                            IN UINT64 Attributes)
{
    EFI_STATUS          Status;
    FSW_VOLUME_DATA     *Volume = (FSW_VOLUME_DATA *)File->shand.dnode->vol->host_data;
    struct fsw_dnode    *dno;
    struct fsw_dnode    *target_dno;
    struct fsw_string   lookup_path;

#if DEBUG_LEVEL
    Print(L"fsw_efi_dir_open: '%s'\n", FileName);
#endif

    if (OpenMode != EFI_FILE_MODE_READ)
        return EFI_WRITE_PROTECTED;

    lookup_path.type = FSW_STRING_TYPE_UTF16;
    lookup_path.len  = (int)StrLen(FileName);
    lookup_path.size = lookup_path.len * sizeof(fsw_u16);
    lookup_path.data = FileName;

    Status = fsw_efi_map_status(fsw_dnode_lookup_path(File->shand.dnode, &lookup_path, '\\', &dno), Volume);
    if (EFI_ERROR(Status))
        return Status;

    Status = fsw_efi_map_status(fsw_dnode_resolve(dno, &target_dno), Volume);
    fsw_dnode_release(dno);
    if (EFI_ERROR(Status))
        return Status;
    dno = target_dno;

    Status = fsw_efi_dnode_to_FileHandle(dno, NewHandle);
    fsw_dnode_release(dno);
    return Status;
}

/**
 * Translate FSW_NOT_FOUND at end of directory into EFI_SUCCESS with zero bytes.
 * A successful backend lookup advances the stream cursor; save its previous
 * position so that a failed EFI_FILE_INFO conversion, including size probing,
 * can be retried without silently skipping the directory entry.
 */
EFI_STATUS fsw_efi_dir_read(IN FSW_FILE_DATA *File,
                            IN OUT UINTN *BufferSize,
                            OUT VOID *Buffer)
{
    EFI_STATUS          Status;
    FSW_VOLUME_DATA     *Volume = (FSW_VOLUME_DATA *)File->shand.dnode->vol->host_data;
    struct fsw_dnode    *dno;
    fsw_u64             SavedPos = File->shand.pos;

#if DEBUG_LEVEL
    Print(L"fsw_efi_dir_read...\n");
#endif

    Status = fsw_efi_map_status(fsw_dnode_dir_read(&File->shand, &dno), Volume);
    if (Status == EFI_NOT_FOUND) {

        *BufferSize = 0;
#if DEBUG_LEVEL
        Print(L"...no more entries\n");
#endif
        return EFI_SUCCESS;
    }
    if (EFI_ERROR(Status))
        return Status;
    Status = fsw_efi_dnode_fill_FileInfo(Volume, dno, BufferSize, Buffer);
    if (EFI_ERROR(Status))
        File->shand.pos = SavedPos;
    fsw_dnode_release(dno);
    return Status;
}

/*
 * UEFI directories support a rewind here. Other numeric positions would
 * expose an internal directory cookie whose interpretation depends on the
 * filesystem.
 */
EFI_STATUS fsw_efi_dir_setpos(IN FSW_FILE_DATA *File, IN UINT64 Position)
{
    if (Position == 0) {
        File->shand.pos = 0;
        return EFI_SUCCESS;
    } else {

        return EFI_UNSUPPORTED;
    }
}

/*
 * Select file or volume information by EFI GUID. A short output buffer
 * receives the required byte count with EFI_BUFFER_TOO_SMALL. Reported
 * attributes and sizes originate from the read-only FSW metadata layer.
 */
EFI_STATUS fsw_efi_dnode_getinfo(IN FSW_FILE_DATA *File,
                                 IN EFI_GUID *InformationType,
                                 IN OUT UINTN *BufferSize,
                                 OUT VOID *Buffer)
{
    EFI_STATUS            Status;
    FSW_VOLUME_DATA       *Volume = (FSW_VOLUME_DATA *)File->shand.dnode->vol->host_data;
    EFI_FILE_SYSTEM_INFO  *FSInfo;
    UINTN                 RequiredSize;
    struct fsw_volume_stat vsb;

    if (CompareGuid(InformationType, &gMyEfiFileInfoGuid)) {
#if DEBUG_LEVEL
        Print(L"fsw_efi_dnode_getinfo: FILE_INFO\n");
#endif

        Status = fsw_efi_dnode_fill_FileInfo(Volume, File->shand.dnode, BufferSize, Buffer);

    } else if (CompareGuid(InformationType, &gMyEfiFileSystemInfoGuid)) {
#if DEBUG_LEVEL
        Print(L"fsw_efi_dnode_getinfo: FILE_SYSTEM_INFO\n");
#endif

        RequiredSize = SIZE_OF_EFI_FILE_SYSTEM_INFO + fsw_efi_strsize(&Volume->vol->label);
        if (*BufferSize < RequiredSize) {
            *BufferSize = RequiredSize;
            return EFI_BUFFER_TOO_SMALL;
        }

        FSInfo = (EFI_FILE_SYSTEM_INFO *)Buffer;
        FSInfo->Size        = RequiredSize;
        FSInfo->ReadOnly    = TRUE;
        FSInfo->BlockSize   = Volume->vol->log_blocksize;
        fsw_efi_strcpy(FSInfo->VolumeLabel, &Volume->vol->label);

        ZeroMem(&vsb, sizeof(struct fsw_volume_stat));
        Status = fsw_efi_map_status(fsw_volume_stat(Volume->vol, &vsb), Volume);
        if (EFI_ERROR(Status))
            return Status;
        FSInfo->VolumeSize  = vsb.total_bytes;
        FSInfo->FreeSpace   = vsb.free_bytes;

        *BufferSize = RequiredSize;
        Status = EFI_SUCCESS;

    } else if (CompareGuid(InformationType, &gMyEfiFileSystemVolumeLabelInfoIdGuid)) {
#if DEBUG_LEVEL
        Print(L"fsw_efi_dnode_getinfo: FILE_SYSTEM_VOLUME_LABEL\n");
#endif

        RequiredSize = SIZE_OF_EFI_FILE_SYSTEM_VOLUME_LABEL_INFO + fsw_efi_strsize(&Volume->vol->label);
        if (*BufferSize < RequiredSize) {
            *BufferSize = RequiredSize;
            return EFI_BUFFER_TOO_SMALL;
        }

        fsw_efi_strcpy(((EFI_FILE_SYSTEM_VOLUME_LABEL_INFO *)Buffer)->VolumeLabel, &Volume->vol->label);

        *BufferSize = RequiredSize;
        Status = EFI_SUCCESS;

    } else {
        Status = EFI_UNSUPPORTED;
    }

    return Status;
}

/* Translate a backend's whole-second time into the corresponding EFI_FILE_INFO
 * time field. The host_data pointer must designate the currently writable
 * EFI_FILE_INFO; unrecognised stat selectors leave the structure untouched.
 */
void fsw_store_time_posix(struct fsw_dnode_stat *sb, int which, fsw_u32 posix_time)
{
    EFI_FILE_INFO       *FileInfo = (EFI_FILE_INFO *)sb->host_data;

    if (which == FSW_DNODE_STAT_CTIME)
        fsw_efi_decode_time(&FileInfo->CreateTime,       posix_time);
    else if (which == FSW_DNODE_STAT_MTIME)
        fsw_efi_decode_time(&FileInfo->ModificationTime, posix_time);
    else if (which == FSW_DNODE_STAT_ATIME)
        fsw_efi_decode_time(&FileInfo->LastAccessTime,   posix_time);
}

/* Project the POSIX owner-write bit into EFI's read-only attribute. This
 * sets a bit without clearing other attributes and is not a complete mapping
 * of POSIX permissions, ownership or filesystem access control.
 */
void fsw_store_attr_posix(struct fsw_dnode_stat *sb, fsw_u16 posix_mode)
{
    EFI_FILE_INFO       *FileInfo = (EFI_FILE_INFO *)sb->host_data;

    if ((posix_mode & S_IWUSR) == 0)
        FileInfo->Attribute |= EFI_FILE_READ_ONLY;
}

/* Merge backend-provided EFI attribute bits into the caller's file-info
 * record; existing bits are preserved. This routine does not authorise
 * writes through the read-only filesystem protocol.
 */
void fsw_store_attr_efi(struct fsw_dnode_stat *sb, fsw_u16 attr)
{
    EFI_FILE_INFO       *FileInfo = (EFI_FILE_INFO *)sb->host_data;

    FileInfo->Attribute |= attr;
}

/**
 * RequiredSize includes the fixed EFI_FILE_INFO prefix and the filename with its
 * CHAR16 terminator. A short buffer receives the required byte count. On success
 * FileSize is the logical length from the node and PhysicalSize is supplied by
 * the backend's used_bytes statistic.
 */
EFI_STATUS fsw_efi_dnode_fill_FileInfo(IN FSW_VOLUME_DATA *Volume,
                                       IN struct fsw_dnode *dno,
                                       IN OUT UINTN *BufferSize,
                                       OUT VOID *Buffer)
{
    EFI_STATUS          Status;
    EFI_FILE_INFO       *FileInfo;
    UINTN               RequiredSize;
    struct fsw_dnode_stat sb;

    Status = fsw_efi_map_status(fsw_dnode_fill(dno), Volume);
    if (EFI_ERROR(Status))
        return Status;

    RequiredSize = SIZE_OF_EFI_FILE_INFO + fsw_efi_strsize(&dno->name);
    if (*BufferSize < RequiredSize) {

#if DEBUG_LEVEL
        Print(L"...BUFFER TOO SMALL\n");
#endif
        *BufferSize = RequiredSize;
        return EFI_BUFFER_TOO_SMALL;
    }

    ZeroMem(Buffer, RequiredSize);
    FileInfo = (EFI_FILE_INFO *)Buffer;
    FileInfo->Size = RequiredSize;
    FileInfo->FileSize          = dno->size;
    FileInfo->Attribute         = 0;
    if (dno->type == FSW_DNODE_TYPE_DIR)
        FileInfo->Attribute    |= EFI_FILE_DIRECTORY;
    fsw_efi_strcpy(FileInfo->FileName, &dno->name);

    ZeroMem(&sb, sizeof(struct fsw_dnode_stat));
    sb.host_data = FileInfo;
    Status = fsw_efi_map_status(fsw_dnode_stat(dno, &sb), Volume);
    if (EFI_ERROR(Status))
        return Status;
    FileInfo->PhysicalSize      = sb.used_bytes;

    *BufferSize = RequiredSize;
#if DEBUG_LEVEL
    Print(L"...returning '%s'\n", FileInfo->FileName);
#endif
    return EFI_SUCCESS;
}

/*
 * BOOT / EFI filesystem utilities
 *
 * String and timestamp conversion helpers for EFI filesystem protocol
 * metadata.
 *
 * EFI_TIME and CHAR16 fields have fixed public layout and cannot be
 * populated by treating POSIX time or on-disk string encodings as native.
 */

#include "fsw_efi.h"

#define SECSPERMIN      60
#define MINSPERHOUR     60
#define HOURSPERDAY     24
#define DAYSPERWEEK     7
#define DAYSPERNYEAR    365
#define DAYSPERLYEAR    366
#define SECSPERHOUR     (SECSPERMIN * MINSPERHOUR)
#define SECSPERDAY      ((long) SECSPERHOUR * HOURSPERDAY)
#define MONSPERYEAR     12

#define EPOCH_YEAR      1970
#define EPOCH_WDAY      TM_THURSDAY

#define isleap(y) (((y) % 4) == 0 && (((y) % 100) != 0 || ((y) % 400) == 0))
#define LEAPS_THRU_END_OF(y)    ((y) / 4 - (y) / 100 + (y) / 400)

static const int mon_lengths[2][MONSPERYEAR] = {
    { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 },
    { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }
};
static const int year_lengths[2] = {
    DAYSPERNYEAR, DAYSPERLYEAR
};

/*
 * Maps integer time data to EFI_TIME fields. Calendar range and epoch
 * assumptions must not be confused with the source filesystem's timestamps.
 */
VOID fsw_efi_decode_time(OUT EFI_TIME *EfiTime, IN UINT32 UnixTime)
{
    long        days, rem;
    int         y, newy, yleap;
    const int   *ip;

    ZeroMem(EfiTime, sizeof(EFI_TIME));

    days = UnixTime / SECSPERDAY;
    rem = UnixTime % SECSPERDAY;

    EfiTime->Hour = (UINT8) (rem / SECSPERHOUR);
    rem = rem % SECSPERHOUR;
    EfiTime->Minute = (UINT8) (rem / SECSPERMIN);
    EfiTime->Second = (UINT8) (rem % SECSPERMIN);

    y = EPOCH_YEAR;
    while (days < 0 || days >= (long) year_lengths[yleap = isleap(y)]) {
        newy = y + days / DAYSPERNYEAR;
        if (days < 0)
            --newy;
        days -= (newy - y) * DAYSPERNYEAR +
            LEAPS_THRU_END_OF(newy - 1) -
            LEAPS_THRU_END_OF(y - 1);
        y = newy;
    }
    EfiTime->Year = (UINT16)y;
    ip = mon_lengths[yleap];
    for (EfiTime->Month = 0; days >= (long) ip[EfiTime->Month]; ++(EfiTime->Month))
        days = days - (long) ip[EfiTime->Month];
    EfiTime->Month++;   
    EfiTime->Day = (UINT8) (days + 1);
}

/*
 * Return the byte capacity required for a NUL-terminated UTF-16 EFI
 * name. FSW string length is counted in code units, whereas UEFI
 * buffer negotiation and allocations use bytes.
 */
UINTN fsw_efi_strsize(struct fsw_string *s)
{
    if (s->type == FSW_STRING_TYPE_EMPTY)
        return sizeof(CHAR16);
    return (s->len + 1) * sizeof(CHAR16);
}

/*
 * The EFI host requests UTF-16 when constructing the FSW volume. CopyMem
 * below therefore copies already-converted bytes. An unexpected encoding
 * produces an empty string.
 */
VOID fsw_efi_strcpy(CHAR16 *Dest, struct fsw_string *src)
{
    if ((src->type == FSW_STRING_TYPE_EMPTY) | (src->size == 0)) {
        Dest[0] = 0;
    } else if (src->type == FSW_STRING_TYPE_UTF16) {
        boot_call3_wrapper(gBS->CopyMem, Dest, src->data, src->size);
        Dest[src->len] = 0;
    } else {

        Dest[0] = 0;
    }
}
