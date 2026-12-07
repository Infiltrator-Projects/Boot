/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BOOT_COMMON_V2_CORE_H
#define BOOT_COMMON_V2_CORE_H
#include <stddef.h>
#include <stdint.h>

/* Restricted AMD64 SysV ELF profile. The host must own the immutable input
 * buffer throughout loading. Authentication must verify that exact buffer
 * against an independently trusted policy, not a digest stored beside it.
 * reserve supplies page-aligned memory; protect validates logical segment
 * permissions and may enforce them on hosts that support this. release
 * destroys the complete reservation, including on partial failure.
 * None of these callbacks is a Common filesystem ABI; this is BOOT-private. */
typedef struct {
    void *context;
    int (*authenticate)(void *, const void *, size_t);
    void *(*reserve)(void *, size_t);
    int (*protect)(void *, void *, size_t, unsigned);
    void (*release)(void *, void *, size_t);
} BootV2ElfHost;

enum { BOOT_V2_ELF_X = 1, BOOT_V2_ELF_W = 2, BOOT_V2_ELF_R = 4 };
#define BOOT_V2_ELF_MAX_SEGMENTS 128u
typedef struct {
    size_t offset, bytes, file_bytes;
    unsigned flags;
} BootV2ElfRegion;
typedef struct {
    void *base;
    size_t bytes;
    void *entry;
    unsigned region_count;
    size_t relro_start, relro_end;
    BootV2ElfRegion regions[BOOT_V2_ELF_MAX_SEGMENTS];
} BootV2ElfImage;
/* Check a pointer against actual loaded segment bytes and final permissions,
 * not just the reservation. Executable checks also exclude BSS and padding.
 * This is logical ELF metadata, not a claim about hardware page attributes. */
int boot_v2_elf_contains(const BootV2ElfImage *, uintptr_t, size_t,
                         unsigned required, unsigned forbidden);

/* Returns zero only after authentication, mapping, relocation, exact export
 * lookup and the host's permission handling. Never calls module code. Caller must still
 * validate the canonical V2 descriptor before exposing a volume. */
int boot_v2_elf_load(const BootV2ElfHost *, const void *, size_t, BootV2ElfImage *);
void boot_v2_elf_unload(const BootV2ElfHost *, BootV2ElfImage *);

/* BOOT-private page protection backend. The firmware implementation maps
 * these three access restrictions to EFI_MEMORY_RP, RO and XP. */
enum { BOOT_V2_MEM_RP=1, BOOT_V2_MEM_RO=2, BOOT_V2_MEM_XP=4 };
typedef struct {
    void *context;
    int (*allocate)(void *,size_t,uintptr_t *);
    int (*free)(void *,uintptr_t,size_t);
    int (*set)(void *,uintptr_t,size_t,unsigned);
    int (*clear)(void *,uintptr_t,size_t,unsigned);
    int (*get)(void *,uintptr_t,size_t,unsigned *);
} BootV2MemoryBackend;
typedef struct {
    BootV2MemoryBackend backend;
    void *trust_context;
    int (*authenticate)(void *,const void *,size_t);
    uintptr_t base;
    size_t bytes, maximum_bytes; /* Hard reservation limit; set before ELF loading. */
    unsigned allocated,quarantined;
} BootV2Memory;
/* One memory context per module. Authentication is mandatory and supplied
 * by the trust policy; absent services disable loading, never weaken it. */
int boot_v2_memory_host(BootV2Memory *,const BootV2MemoryBackend *,void *,
                        int (*)(void *,const void *,size_t),BootV2ElfHost *);

/* BOOT-private device boundary, not a filesystem ABI. Geometry and media
 * identity come from the storage provider, never filesystem metadata. */
typedef struct {
    uint64_t last_block;
    uint32_t media_id, logical_bytes, physical_bytes;
    uint32_t present, read_only;
} BootV2Geometry;
typedef struct {
    void *context;
    int (*geometry)(void *, BootV2Geometry *);
    int (*read)(void *, uint32_t media_id, uint64_t offset, void *, uint32_t);
    int (*write)(void *, uint32_t media_id, uint64_t offset, const void *, uint32_t);
    int (*flush)(void *, uint32_t media_id);
    /* Must revalidate a real exclusive, unmounted device lease and durable
     * backend at each call. A Boolean stored in a descriptor is insufficient. */
    int (*check_write_lease)(void *, uint32_t media_id);
    void *(*allocate)(void *, size_t);
    void (*release)(void *, void *);
} BootV2Backend;
typedef struct {
    BootV2Backend backend;
    BootV2Geometry geometry;
    uint64_t volume_bytes;
    uint32_t maximum_transfer;
    size_t allocations;
    unsigned active, writable, stale;
} BootV2Storage;
/* Caller retains the backend context and prevents concurrent access until
 * the mounted volume has unmounted and all module allocations are released. */
int boot_v2_storage_init(BootV2Storage *, const BootV2Backend *, uint32_t maximum_transfer, int want_write);
void boot_v2_storage_close(BootV2Storage *);
int boot_v2_storage_read(void *, uint64_t, void *, uint32_t);
int boot_v2_storage_write(void *, uint64_t, const void *, uint32_t);
int boot_v2_storage_flush(void *);
void *boot_v2_storage_allocate(void *, size_t);
void boot_v2_storage_release(void *, void *);

/* SHA-256 over exact raw ELF bytes, not a PE Authenticode digest.
 * The database parser expects EFI_SIGNATURE_LIST wire format, not a
 * manifest supplied by an untrusted filesystem. */
void boot_v2_sha256(const void *,size_t,uint8_t digest[32]);
/* Returns 0 only if a valid allow database contains the exact digest
 * and a valid revocation database does not. Unknown signature types are
 * not interpreted as raw SHA-256 hashes. Malformed lists reject entirely. */
int boot_v2_trust_digest(const void *,size_t,const void *,size_t,const uint8_t[32]);
int boot_v2_digest_not_revoked(const void *,size_t,const uint8_t[32]);
int boot_v2_split_signature(const void *,size_t,size_t *,const void **,size_t *);
int boot_v2_signature_matches(const void *,size_t,const uint8_t[32]);
#endif
