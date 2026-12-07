/*
 * BOOT / Secure Boot integration
 *
 * Secure Boot state and shim validation helpers.
 *
 * Firmware variables and shim availability are separate conditions.
 * Executable verification follows the configured security protocol.
 */

#include "global.h"
#include "mok.h"
#include "../include/boot_call_wrapper.h"
#include "../boot/boot_services.h"
#include "../boot/boot_ui.h"

/**
 * Read SecureBoot and SetupMode in the EFI global variable namespace. SecureBoot
 * must be a successful one-byte value of 1. A successful one-byte SetupMode value
 * of 1 disables the result. Other SetupMode read outcomes do not veto a
 * previously accepted SecureBoot value.
 */
BOOLEAN secure_mode (VOID)
{
   EFI_STATUS status;
   EFI_GUID global_var = EFI_GLOBAL_VARIABLE;
   UINTN charsize = sizeof(char);
   UINT8 *sb = NULL, *setupmode = NULL;

   status = EfivarGetRaw(&global_var, L"SecureBoot", (CHAR8 **) &sb, &charsize);

   if (status != EFI_SUCCESS || charsize != sizeof(CHAR8) || *sb != 1) {
      return FALSE;
   }

   status = EfivarGetRaw(&global_var, L"SetupMode", (CHAR8 **) &setupmode, &charsize);
   if (status == EFI_SUCCESS && charsize == sizeof(CHAR8) && *setupmode == 1) {
      return FALSE;
   }

   return TRUE;
}  

/*
 * Test the status of locating shim's lock protocol. This lookup supports the
 * choice of handoff path. Individual images are checked separately, using
 * their actual bytes in ShimValidate.
 */
BOOLEAN ShimLoaded(void) {
   SHIM_LOCK   *shim_lock;
   EFI_GUID    ShimLockGuid = SHIM_LOCK_GUID;

   return (boot_call3_wrapper(BS->LocateProtocol, &ShimLockGuid, NULL, (VOID**) &shim_lock) == EFI_SUCCESS);
}  

/*
 * Look up the shim interface at the time of use. Return TRUE only for a
 * non-null buffer and interface when shim_verify accepts exactly size bytes.
 * A failed protocol lookup and a rejected image both yield FALSE to the
 * caller.
 */
BOOLEAN ShimValidate (VOID *data, UINT32 size)
{
   SHIM_LOCK   *shim_lock;
   EFI_GUID    ShimLockGuid = SHIM_LOCK_GUID;

   if ((data != NULL) && (boot_call3_wrapper(BS->LocateProtocol, &ShimLockGuid, NULL, (VOID**) &shim_lock) == EFI_SUCCESS)) {
      if (!shim_lock)
         return FALSE;

      if (shim_lock->shim_verify(data, size) == EFI_SUCCESS)
         return TRUE;
   }

   return FALSE;
}  