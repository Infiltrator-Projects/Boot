/* BOOT / Shim and firmware authentication interfaces. */
#ifndef INFILTRATOR_MOK_H
#define INFILTRATOR_MOK_H
/*
 * BOOT / Shim protocol API
 *
 * Shim lock protocol structures and EFI security interfaces.
 *
 * Function pointer ABI attributes and packed certificate structures must
 * match the implementation exposed by firmware/shim; pointer existence
 * alone does not validate an EFI image.
 */
#include "../include/PeImage.h"
#include "../include/PeImage2.h"

#define SHIM_LOCK_GUID \
   { 0x605dab50, 0xe046, 0x4300, {0xab, 0xb6, 0x3d, 0xd8, 0x10, 0xdd, 0x8b, 0x23} }

/*
 * On x86-64 the shim function pointers here use the System V calling
 * convention. Calling them through a firmware Boot Services wrapper would
 * apply a different argument convention. Preserve the callback types at the
 * protocol boundary.
 */
#if defined (EFIX64)
typedef struct _SHIM_LOCK
{
   EFI_STATUS __attribute__((sysv_abi)) (*shim_verify) (VOID *buffer, UINT32 size);
   EFI_STATUS __attribute__((sysv_abi)) (*generate_hash) (char *data, int datasize,
                                                          GNUEFI_PE_COFF_LOADER_IMAGE_CONTEXT *context, UINT8 *sha256hash,
                                                          UINT8 *sha1hash);
   EFI_STATUS __attribute__((sysv_abi)) (*read_header) (void *data, unsigned int datasize,
                                                        GNUEFI_PE_COFF_LOADER_IMAGE_CONTEXT *context);
} SHIM_LOCK;
#else
typedef struct _SHIM_LOCK
{
   EFI_STATUS (*shim_verify) (VOID *buffer, UINT32 size);
   EFI_STATUS (*generate_hash) (char *data, int datasize, GNUEFI_PE_COFF_LOADER_IMAGE_CONTEXT *context,
                                UINT8 *sha256hash, UINT8 *sha1hash);
   EFI_STATUS (*read_header) (void *data, unsigned int datasize, GNUEFI_PE_COFF_LOADER_IMAGE_CONTEXT *context);
} SHIM_LOCK;
#endif

BOOLEAN ShimLoaded(void);
BOOLEAN ShimValidate (VOID *data, UINT32 size);
BOOLEAN secure_mode (VOID);

/*
 * BOOT / Security policy interface
 *
 * Installation saves firmware's current authentication callbacks before
 * replacing them.
 *
 * Both operations return EFI_STATUS. Restoration can fail after one of the
 * two interfaces has already been restored, so status matters at teardown
 * as well as setup.
 */
EFI_STATUS
security_policy_install(void);
EFI_STATUS
security_policy_uninstall(void);
#endif
