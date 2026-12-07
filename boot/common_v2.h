/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BOOT_COMMON_V2_H
#define BOOT_COMMON_V2_H
#include "common_v2_core.h"
#include <infiltratr/filesystem_module_v2.h>

/* A validated view borrows the image. The owner must keep that image mapped
 * until all volumes and file handles have been closed and unmounted. */
typedef struct {
    const BootV2ElfImage *image;
    const IfsFsModuleApiV2 *api;
    const IfsFsGroupHeaderV2 *groups[IFS_FS_GROUP_MAX+1];
} BootV2ModuleView;

/* Call only on an authenticated image returned by boot_v2_elf_load.
 * Checks all returned pointers before dereferencing them, snapshots each
 * group once, and never treats declared capabilities as media qualification. */
int boot_v2_module_inspect(const BootV2ElfImage *, const char *expected_id,
                           BootV2ModuleView *);
const IfsFsCoreOpsV2 *boot_v2_module_readable_core(const BootV2ModuleView *);

/* The canonical structure is supplied by Libraries, not duplicated here.
 * The storage object must outlive every callback, including unmount. */
static inline int boot_v2_host_init(IfsFsHostRuntimeV2 *host, BootV2Storage *s)
{
    if (!host || !s || !s->active) return IFS_FS_INVALID;
    *host=(IfsFsHostRuntimeV2){0};
    host->abi_version=IFS_FS_HOST_ABI_V2;
    host->structure_bytes=sizeof(*host);
    host->capabilities=s->writable ? IFS_FS_HOST_EXCLUSIVE|IFS_FS_HOST_DURABLE : IFS_FS_HOST_READ_ONLY;
    host->volume_bytes=s->volume_bytes;
    host->logical_sector_bytes=s->geometry.logical_bytes;
    host->physical_sector_bytes=s->geometry.physical_bytes;
    host->maximum_transfer_bytes=s->maximum_transfer;
    host->context=s;
    host->read_at=boot_v2_storage_read;
    host->allocate=boot_v2_storage_allocate;
    host->release=boot_v2_storage_release;
    if (s->writable) {
        host->write_at=boot_v2_storage_write;
        host->flush=boot_v2_storage_flush;
    }
    return ifs_fs_host_v2_valid(host) ? IFS_FS_OK : IFS_FS_INVALID;
}

#define BOOT_V2_PATH_BYTES 4096u
/* Translate EFI UTF-16 paths to normalized absolute UTF-8 paths. */
int boot_v2_path(const char *,const uint16_t *,char *,size_t);
int boot_v2_utf16(const char *,size_t,uint16_t *,size_t,size_t *);
/* Advance the cursor only after validating one complete non-NUL scalar. */
int boot_v2_utf8_next(const char *,size_t,size_t *,uint32_t *);
/* Resolve only within the supplied mounted volume. Providers that already
 * follow links through CORE retain that behavior. When CORE exposes links
 * and METADATA.READLINK exists, resolve them without format-specific code.
 * The output path is absolute UTF-8 and is valid only on IFS_FS_OK. */
int boot_v2_resolve(const IfsFsCoreOpsV2 *,const IfsFsMetadataOpsV2 *,void *,
                   const char *,char [BOOT_V2_PATH_BYTES],IfsFsEntryV2 *,char [BOOT_V2_PATH_BYTES]);
/* Validate a returned descriptor against the fixed host name buffer. */
int boot_v2_entry_valid(const IfsFsEntryV2 *,const char *,int directory);
int boot_v2_stat_entry(const IfsFsCoreOpsV2 *,void *,const char *,
                       IfsFsEntryV2 *,char [BOOT_V2_PATH_BYTES]);
#endif
