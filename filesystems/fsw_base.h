/*
 * BOOT / Filesystem portability layer
 *
 * Portability foundation for the filesystem wrapper.
 *
 * Integer widths, endianness and allocation/platform hooks must match the
 * actual firmware build profile; no hosted libc or Linux VFS semantics may
 * be presumed.
 */

#ifndef _FSW_BASE_H_
#define _FSW_BASE_H_

#ifdef __MAKEWITH_TIANO
#include "fsw_efi_base.h"
#endif

#ifdef HOST_POSIX
/*
 * BOOT / POSIX compatibility types
 *
 * Host-platform typedefs and callbacks for the FSW POSIX test harness.
 *
 * Types must preserve on-disk field widths and endian interpretation while
 * separating host file-descriptor lifetime from FSW volume ownership.
 */

#ifndef _FSW_POSIX_BASE_H_
#define _FSW_POSIX_BASE_H_

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

/* FSW host callback annotations are firmware ABI markers. POSIX fixtures
 * deliberately compile both callers and callees using the native host ABI. */
#ifndef EFIAPI
#define EFIAPI
#endif
/*
 * This test host declares little-endian native order. The FSW byte-swap
 * selections follow that declaration when interpreting on-disk multibyte
 * fields.
 */
#define FSW_LITTLE_ENDIAN (1)

typedef int8_t              fsw_s8;
typedef uint8_t             fsw_u8;
typedef int16_t             fsw_s16;
typedef uint16_t            fsw_u16;
typedef int32_t             fsw_s32;
typedef uint32_t            fsw_u32;
typedef int64_t             fsw_s64;
typedef uint64_t            fsw_u64;

#define fsw_alloc(size, ptrptr) (((*(ptrptr) = malloc(size)) == NULL) ? FSW_OUT_OF_MEMORY : FSW_SUCCESS)
#define fsw_free(ptr) free(ptr)

#define fsw_memzero(dest,size) memset(dest,0,size)
#define fsw_memcpy(dest,src,size) memcpy(dest,src,size)
#define fsw_memeq(p1,p2,size) (memcmp(p1,p2,size) == 0)

#define FSW_MSGSTR(s) s
#define FSW_MSGFUNC(str, ...) (fprintf(stderr, str, ##__VA_ARGS__))

#define FSW_U64_SHR(val,shiftbits) ((val) >> (shiftbits))
#define FSW_U64_DIV(val,divisor) ((val) / (divisor))
#define DEBUG(x)

#define RShiftU64(val, shift) ((val) >> (shift))
#define LShiftU64(val, shift) ((val) << (shift))

#endif
#endif

#ifndef FSW_DEBUG_LEVEL

#define FSW_DEBUG_LEVEL 1
#endif
/*
 * The FSW_MSG macros emit diagnostics according to the build's debug level.
 * In particular, a disabled FSW_MSG_ASSERT expands to nothing. Any control
 * flow that rejects bad metadata must be expressed by the calling code.
 */
#if FSW_DEBUG_LEVEL >= 1
#define FSW_MSG_ASSERT(params) FSW_MSGFUNC params
#else
#define FSW_MSG_ASSERT(params)
#endif

#if FSW_DEBUG_LEVEL >= 2
#define FSW_MSG_DEBUG(params) FSW_MSGFUNC params
#else
#define FSW_MSG_DEBUG(params)
#endif

#if FSW_DEBUG_LEVEL >= 3
#define FSW_MSG_DEBUGV(params) FSW_MSGFUNC params
#else
#define FSW_MSG_DEBUGV(params)
#endif

#endif
