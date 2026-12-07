/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BOOT_COMMON_V2_INTERNAL_H
#define BOOT_COMMON_V2_INTERNAL_H
#include <efi.h>
#include "common_v2.h"

typedef struct {
    VOID *protocol;
    EFI_STATUS last_status;
    BootV2Memory memory;
    BootV2ElfHost host;
} BootV2UefiMemory;
/* Requires the UEFI Memory Attribute Protocol and an independent, real
 * authentication callback. Unsupported firmware leaves EFI loading intact. */
EFI_STATUS BootV2UefiMemoryInit(BootV2UefiMemory *,void *,
                              int (*)(void *,const void *,size_t));

typedef struct {
    EFI_HANDLE handle;
    EFI_BLOCK_IO *block;
    EFI_DISK_IO *disk;
    EFI_HANDLE parent_handle;
    EFI_BLOCK_IO *parent;
    UINT32 parent_media_id;
    UINT64 parent_last_block, partition_start, partition_blocks;
    BootV2Storage storage;
    IfsFsHostRuntimeV2 host;
} BootV2UefiStorage;
/* The initial firmware adapter is read-only. The caller must prefer an
 * existing Simple File System and retain this object until module unmount. */
EFI_STATUS BootV2UefiStorageInit(BootV2UefiStorage *, EFI_HANDLE);
VOID BootV2UefiStorageClose(BootV2UefiStorage *);

/* Authenticate an exact ELF SHA-256 digest using explicitly enrolled
 * firmware db hash entries, with dbx taking precedence. Never trusts a
 * companion checksum, an unverified MOK file, or Setup Mode variables. */
int BootV2Authenticate(VOID *,const void *,size_t);

typedef struct BootV2Provider {
    struct BootV2Provider *next;
    BootV2UefiMemory memory;
    BootV2ElfImage image;
    BootV2ModuleView module;
    char id[IFS_FS_MAX_FORMAT_ID+1];
    UINTN mounted;
} BootV2Provider;
/* Single boot-session registry, sorted by canonical format ID. Successful
 * providers remain mapped while a volume or EFI file handle may borrow them. */
const BootV2Provider *BootV2DiscoverProviders(VOID);
BootV2Provider *BootV2Providers(VOID);
BOOLEAN BootV2HasProviders(VOID);
EFI_STATUS BootV2ReleaseProviders(VOID);

/* Mount only after the existing EFI drivers have had first refusal.
 * Returns the number of new Simple File System protocols published. */
UINTN BootV2MountVolumes(VOID);
BOOLEAN BootV2OwnsVolume(EFI_HANDLE);
BOOLEAN BootV2HasVolumes(VOID);
/* Called only after BOOT closes its own file handles. A protocol that
 * cannot be safely uninstalled prevents returning from the application. */
EFI_STATUS BootV2Shutdown(VOID);
#endif
