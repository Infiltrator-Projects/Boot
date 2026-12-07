/*
 * BOOT / EFI ABI compatibility
 *
 * GNU-EFI type and firmware ABI adaptation for the FSW reader.
 *
 * Host callback signatures and on-disk data widths must not be inferred
 * from native desktop word size; this layer is compiled under UEFI
 * constraints.
 */

#ifndef _FSW_EFI_BASE_H_
#define _FSW_EFI_BASE_H_

#ifdef __MAKEWITH_TIANO
/*
 * BOOT / EDK filesystem ABI
 *
 * EDK/Tiano EFI ABI adaptation for filesystem wrappers, distinct from the
 * GNU-EFI profile used by the current published AMD64 build.
 *
 * ABI types and calling conventions must match the target firmware
 * environment.
 */

#ifndef _FSW_EFI_EDK2_BASE_H_
#define _FSW_EFI_EDK2_BASE_H_

# include <Base.h>
# include <Uefi.h>
# include <Library/DebugLib.h>
# include <Library/BaseLib.h>
# include <Protocol/DriverBinding.h>
# include <Library/BaseMemoryLib.h>
# include <Library/UefiRuntimeServicesTableLib.h>
# include <Library/UefiDriverEntryPoint.h>
# include <Library/UefiBootServicesTableLib.h>
# include <Library/MemoryAllocationLib.h>
# include <Library/DevicePathLib.h>
# include <Protocol/DevicePathFromText.h>
# include <Protocol/DevicePathToText.h>
# include <Protocol/DebugPort.h>
# include <Protocol/DebugSupport.h>
# include <Library/PrintLib.h>
# include <Library/UefiLib.h>
# include <Protocol/SimpleFileSystem.h>
# include <Protocol/BlockIo.h>
# include <Protocol/DiskIo.h>
# include <Guid/FileSystemInfo.h>
# include <Guid/FileInfo.h>
# include <Guid/FileSystemVolumeLabelInfo.h>
# include <Protocol/ComponentName.h>

# define BS gBS

# define EFI_FILE_HANDLE_REVISION EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_REVISION
# define SIZE_OF_EFI_FILE_SYSTEM_VOLUME_LABEL_INFO  SIZE_OF_EFI_FILE_SYSTEM_VOLUME_LABEL
# define EFI_FILE_SYSTEM_VOLUME_LABEL_INFO EFI_FILE_SYSTEM_VOLUME_LABEL
# define EFI_SIGNATURE_32(a, b, c, d) SIGNATURE_32(a, b, c, d)
/*
 * This EDK compatibility macro discards the third argument. It serves FSW
 * callers that need only the quotient. Code needing a remainder must select a
 * routine that actually returns it.
 */
# define DivU64x32(x,y,z) DivU64x32((x),(y))

#endif
#else

#include <efi.h>
#include <efilib.h>
#endif

#include "../include/boot_call_wrapper.h"

#define FSW_LITTLE_ENDIAN (1)

typedef INT8    fsw_s8;
typedef UINT8   fsw_u8;
typedef INT16   fsw_s16;
typedef UINT16  fsw_u16;
typedef INT32   fsw_s32;
typedef UINT32  fsw_u32;
typedef INT64   fsw_s64;
typedef UINT64  fsw_u64;
/*
 * Translate an EFI pool allocation into both an FSW status and an output
 * pointer. This double-indirection contract is also used by fsw_memdup when a
 * backend copies metadata out of a pinned block.
 */
#define fsw_alloc(size, ptrptr) (((*(ptrptr) = AllocatePool(size)) == NULL) ? FSW_OUT_OF_MEMORY : FSW_SUCCESS)
#define fsw_free(ptr) FreePool(ptr)

#define fsw_memzero(dest,size) ZeroMem(dest,size)
#ifdef __MAKEWITH_GNUEFI
#define fsw_memcpy(dest,src,size) boot_call3_wrapper(gBS->CopyMem, dest,src,size)
#else
#define fsw_memcpy(dest,src,size) CopyMem(dest,src,size)
#endif
#define fsw_memeq(p1,p2,size) (CompareMem(p1,p2,size) == 0)

#define FSW_MSGSTR(s) L##s
#define FSW_MSGFUNC Print

#define FSW_U64_SHR(val,shiftbits) RShiftU64((val), (shiftbits))
#define FSW_U64_DIV(val,divisor) DivU64x32((val), (divisor), NULL)
#ifdef __MAKEWITH_GNUEFI
#define DivU64x32Remainder DivU64x32
#endif

#endif
