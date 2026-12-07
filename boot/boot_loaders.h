/* BOOT / Consolidated configuration, loader discovery and launch interfaces. Original declarations retained. */
#ifndef INFILTRATOR_BOOT_LOADERS_H
#define INFILTRATOR_BOOT_LOADERS_H
#include "global.h"

/*
 * BOOT / Configuration interface
 *
 * Configuration parser types, defaults and public operations. Scan
 * exclusions affect menu visibility; parsing allocates strings that must be
 * released by the documented token helpers.
 */

#ifndef __CONFIG_H_
#define __CONFIG_H_

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#else
#include "../include/tiano_includes.h"
#endif
/*
 * Configuration text comes from a writable EFI-visible volume. Encoding and
 * cursor units follow BOOT_FILE's byte and CHAR16 boundaries. Configuration
 * governs visibility and preferences; it is not an execution trust grant.
 */
#include "global.h"
/*
 * Both cursor pairs describe the same file buffer. BufferSize is in bytes,
 * while advancing a CHAR16 pointer consumes two bytes. ReadLine selects the
 * pair using the detected encoding and stops at its corresponding end
 * pointer.
 */
typedef struct {
    UINT8   *Buffer;
    UINTN   BufferSize;
    UINTN   Encoding;
    CHAR8   *Current8Ptr;
    CHAR8   *End8Ptr;
    CHAR16  *Current16Ptr;
    CHAR16  *End16Ptr;
} BOOT_FILE;

#define CONFIG_FILE_NAME         L"boot.conf"

#if defined (EFIX64)
#define DONT_SCAN_FILES L"shim.efi,shim-fedora.efi,shim-centos.efi,shimx64.efi,PreLoader.efi,fbx64.efi"
#elif defined(EFI32)
#define DONT_SCAN_FILES L"shim.efi,shim-fedora.efi,shim-centos.efi,shimx64.efi,PreLoader.efi,fbia32.efi"
#elif defined(EFIAARCH64)
#define DONT_SCAN_FILES L"shim.efi,shim-fedora.efi,shim-centos.efi,shimx64.efi,PreLoader.efi,fbaa64.efi"
#else
#define DONT_SCAN_FILES L"shim.efi,shim-fedora.efi,shim-centos.efi,shimx64.efi,PreLoader.efi,fb.efi"
#endif
#define DONT_SCAN_VOLUMES L"LRS_ESP"
#define ALSO_SCAN_DIRS L"boot,@/boot"

/*
 * ReadFile allocates and fills BOOT_FILE from an EFI file, reporting the
 * byte length through size. The token parser returns independently
 * allocated UTF-16 strings; FreeTokenLine releases each string and its
 * pointer array.
 */
EFI_STATUS ReadFile(IN EFI_FILE_HANDLE BaseDir, CHAR16 *FileName, BOOT_FILE *File, UINTN *size);
/*
 * ReadConfig replaces runtime preferences in GlobalConfig;
 * ScanUserConfigured builds loader candidates from the selected
 * configuration file. Neither call establishes an image's authenticity or
 * a writable EFI partition.
 */
VOID ReadStartupDiagnosticsSetting(CHAR16 *FileName);
VOID ReadConfig(CHAR16 *FileName);
VOID ScanUserConfigured(CHAR16 *FileName);
UINTN ReadTokenLine(IN BOOT_FILE *File, OUT CHAR16 ***TokenList);
VOID FreeTokenLine(IN OUT CHAR16 ***TokenList, IN OUT UINTN *TokenCount);
/*
 * ReadLinuxOptionsFile and GetFirstOptionsFromFile inspect the adjacent
 * Linux options file. The resulting BOOT_FILE wrapper and returned
 * command-line string have different lifetimes; options are borrowed from
 * the specified volume only during reading.
 */
BOOT_FILE * ReadLinuxOptionsFile(IN CHAR16 *LoaderPath, IN BOOT_VOLUME *Volume);
CHAR16 * GetFirstOptionsFromFile(IN CHAR16 *LoaderPath, IN BOOT_VOLUME *Volume);

#endif

/*
 * BOOT / Apple firmware API
 *
 * Apple EFI interoperability interface.
 *
 * Vendor protocols and CSR/SIP state are optional platform facilities. No
 * Apple-specific interface is required for ordinary UEFI boot.
 */

#ifndef __APPLE_H_
#define __APPLE_H_

#define CSR_GUID { 0x7c436110, 0xab2a, 0x4bbb, { 0xa8, 0x80, 0xfe, 0x41, 0x99, 0x5c, 0x9f, 0x82 } };
/*
 * Each bit relaxes one SIP restriction. csr-active-config stores the combined
 * 32-bit mask. Rotating the configured values writes a complete mask, so
 * combinations can differ in more than one restriction.
 */
#define CSR_ALLOW_UNTRUSTED_KEXTS            0x01
#define CSR_ALLOW_UNRESTRICTED_FS            0x02
#define CSR_ALLOW_TASK_FOR_PID               0x04
#define CSR_ALLOW_KERNEL_DEBUGGER            0x08
#define CSR_ALLOW_APPLE_INTERNAL             0x10
#define CSR_ALLOW_UNRESTRICTED_DTRACE        0x20
#define CSR_ALLOW_UNRESTRICTED_NVRAM         0x40
#define CSR_ALLOW_DEVICE_CONFIGURATION       0x80
#define CSR_ALLOW_ANY_RECOVERY_OS            0x100
#define CSR_ALLOW_UNAPPROVED_KEXTS           0x200
#define CSR_ALLOW_EXECUTABLE_POLICY_OVERRIDE 0x400
#define CSR_ALLOW_UNAUTHENTICATED_ROOT       0x800
#define CSR_END_OF_LIST                      0xFFFFFFFF

#define SIP_ENABLED  CSR_ALLOW_APPLE_INTERNAL

#define SIP_DISABLED_10 (CSR_ALLOW_UNRESTRICTED_NVRAM | \
                         CSR_ALLOW_UNRESTRICTED_DTRACE | \
                         CSR_ALLOW_APPLE_INTERNAL | \
                         CSR_ALLOW_TASK_FOR_PID | \
                         CSR_ALLOW_UNRESTRICTED_FS | \
                         CSR_ALLOW_UNTRUSTED_KEXTS)

#define SIP_DISABLED_11 (CSR_ALLOW_UNRESTRICTED_NVRAM | \
                         CSR_ALLOW_UNRESTRICTED_DTRACE | \
                         CSR_ALLOW_APPLE_INTERNAL | \
                         CSR_ALLOW_TASK_FOR_PID | \
                         CSR_ALLOW_UNRESTRICTED_FS | \
                         CSR_ALLOW_UNTRUSTED_KEXTS | \
                         CSR_ALLOW_UNAUTHENTICATED_ROOT)
#define CSR_MAX_LEGAL_VALUE (CSR_ALLOW_UNTRUSTED_KEXTS | \
                             CSR_ALLOW_UNRESTRICTED_FS | \
                             CSR_ALLOW_TASK_FOR_PID | \
                             CSR_ALLOW_KERNEL_DEBUGGER | \
                             CSR_ALLOW_APPLE_INTERNAL | \
                             CSR_ALLOW_UNRESTRICTED_DTRACE | \
                             CSR_ALLOW_UNRESTRICTED_NVRAM | \
                             CSR_ALLOW_DEVICE_CONFIGURATION | \
                             CSR_ALLOW_ANY_RECOVERY_OS | \
                             CSR_ALLOW_UNAPPROVED_KEXTS | \
                             CSR_ALLOW_EXECUTABLE_POLICY_OVERRIDE | \
                             CSR_ALLOW_UNAUTHENTICATED_ROOT)

extern CHAR16 gCsrStatus[512];

/*
 * GetCsrStatus queries Apple's csr-active-config; RecordgCsrStatus formats
 * an observed value, while RotateCsrValue may write a new NVRAM mask. A
 * displayed CSR state cannot guarantee SIP enforcement.
 */
EFI_STATUS GetCsrStatus(UINT32 *CsrValue);
VOID RecordgCsrStatus(UINT32 CsrStatus, BOOLEAN DisplayMessage);
VOID RotateCsrValue(VOID);
/*
 * SetAppleOSInfo publishes compatibility metadata through Apple-specific
 * EFI protocols. Its EFI_STATUS represents that operation, not whether
 * macOS can boot from a selected disk.
 */
EFI_STATUS SetAppleOSInfo();

#endif

/*
 * BOOT / Firmware boot option API
 *
 * Firmware boot-option and EFI variable interface.
 *
 * Provides Boot#### inspection, ordering and related firmware operations.
 * Host-side installation onto the ESP is a separate component.
 */

#ifndef __INSTALL_H_
#define __INSTALL_H_

#define EFI_BOOT_OPTION_DO_NOTHING   0
#define EFI_BOOT_OPTION_MAKE_DEFAULT 1
#define EFI_BOOT_OPTION_DELETE       2

#ifdef __MAKEWITH_TIANO
#define DevicePathSize GetDevicePathSize
#endif

typedef struct {
    /*
     * BootNum identifies the Boot#### variable. Size counts the device-path
     * list in bytes. The parser duplicates the UTF-16 label and path
     * separately because their original firmware variable buffer is released.
     */
    UINT16           BootNum;
    UINT32           Options;
    UINT16           Size;
    CHAR16           *Label;
    EFI_DEVICE_PATH  *DevPath;

} EFI_BOOT_ENTRY;

typedef struct _boot_entry_list {
    EFI_BOOT_ENTRY           BootEntry;
    struct _boot_entry_list  *NextBootEntry;
} BOOT_ENTRY_LIST;

/*
 * BackupOldFile renames a writable EFI directory entry to its '-old' sibling.
 * Existing backup names are not overwritten; the opened handle is closed.
 */
EFI_STATUS BackupOldFile(IN EFI_FILE_PROTOCOL *BaseDir, CHAR16 *FileName);
/*
 * Returns a caller-owned list of copied UTF-16 labels and device paths.
 * Invalid firmware records are omitted. NULL means an empty or unreadable list,
 * not an authenticated claim that no Boot#### records exist.
 * DeleteBootOrderEntries releases the list, not the EFI variables.
 */
BOOT_ENTRY_LIST * FindBootOrderEntries(VOID);
VOID DeleteBootOrderEntries(BOOT_ENTRY_LIST *Entries);
/* May change persistent Boot#### and BootOrder; errors appear in the EFI UI. */
VOID ManageBootorder(VOID);

#endif

/*
 * BOOT / EFI dispatch API
 *
 * EFI image loading and child dispatch interface.
 *
 * Separates candidate inspection, loaded-image ownership and StartImage.
 * Returning images may require reopening firmware resources.
 */

#ifndef __BOOT_LAUNCH_EFI_H_
#define __BOOT_LAUNCH_EFI_H_

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#include "efilib.h"
#else
#include "../include/tiano_includes.h"
#endif
#include "global.h"

#ifndef EFI_OS_INDICATIONS_BOOT_TO_FW_UI
#define EFI_OS_INDICATIONS_BOOT_TO_FW_UI 0x0000000000000001ULL
#endif
/*
 * IsValidLoader uses these values to select disk-backed LoadImage or the
 * in-memory gzip path. Image classification happens before firmware
 * authentication and before any entry point can execute.
 */
#define LOADER_TYPE_INVALID 0
#define LOADER_TYPE_EFI     1
#define LOADER_TYPE_GZIP    2

/*
 * Classify then pass an EFI image to firmware LoadImage/StartImage. Pointers
 * are borrowed for the invocation. A valid header and successful file read
 * are not proof of signature acceptance or OS user-space execution.
 */
EFI_STATUS StartEFIImage(IN BOOT_VOLUME *Volume,
                         IN CHAR16 *Filename,
                         IN CHAR16 *LoadOptions,
                         IN CHAR16 *ImageTitle,
                         IN CHAR8 OSType,
                         IN BOOLEAN Verbose,
                         IN BOOLEAN IsDriver);
UINTN IsValidLoader(EFI_FILE_PROTOCOL *RootDir, CHAR16 *FileName);
/*
 * RebootIntoFirmware requests the firmware UI through OsIndications.
 * RebootIntoLoader writes BootNext and resets only after successful write;
 * neither changes persistent BootOrder priority.
 */
EFI_STATUS RebootIntoFirmware(VOID);
VOID StartLoader(LOADER_ENTRY *Entry, CHAR16 *SelectionName);
VOID StartTool(IN LOADER_ENTRY *Entry);
VOID RebootIntoLoader(LOADER_ENTRY *Entry);

#endif

/*
 * BOOT / Legacy dispatch API
 *
 * Legacy BIOS/CSM discovery and handoff interface.
 *
 * Platform-dependent boot hints and entries do not use EFI-stub dispatch.
 * Firmware support governs whether legacy boot paths are available.
 */

#ifndef __LAUNCH_LEGACY_H
#define __LAUNCH_LEGACY_H

#include "global.h"

VOID StartLegacy(IN LEGACY_ENTRY *Entry, IN CHAR16 *SelectionName);
VOID StartLegacyUEFI(LEGACY_ENTRY *Entry, CHAR16 *SelectionName);
VOID ScanLegacyDisc(VOID);
VOID ScanLegacyInternal(VOID);
VOID ScanLegacyExternal(VOID);
VOID FindLegacyBootType(VOID);
VOID WarnIfLegacyProblems(VOID);

#endif

/*
 * BOOT / Linux boot options API
 *
 * Linux EFI-stub candidate and boot-option helpers.
 *
 * Distribution recognition supplies hints, not authoritative OS identity.
 * Initrd discovery and command-line construction are separate stages.
 */

#ifndef __BOOT_LINUX_H_
#define __BOOT_LINUX_H_

/*
 * Returned initrd path and composed options are separately allocated for the
 * caller to free. Selection uses filename/version heuristics, not verified
 * initramfs contents. An existing initrd= option takes precedence; %v can
 * select the discovered initrd version. Neither path proves OS boot success.
 */
CHAR16 * FindInitrd(IN CHAR16 *LoaderPath, IN BOOT_VOLUME *Volume);
CHAR16 *AddInitrdToOptions(CHAR16 *Options, CHAR16 *InitrdPath);
CHAR16 * GetMainLinuxOptions(IN CHAR16 * LoaderPath, IN BOOT_VOLUME *Volume);
/*
 * Linux OS icon guesses use naming and os-release metadata, not on-disk
 * signatures. AddKernelToSubmenu creates children tied to its parent
 * menu/volume lifetime and does not transfer the volume's ownership.
 */
VOID GuessLinuxDistribution(CHAR16 **OSIconName, BOOT_VOLUME *Volume, CHAR16 *LoaderPath);
VOID AddKernelToSubmenu(LOADER_ENTRY * TargetLoader, CHAR16 *FileName, BOOT_VOLUME *Volume);
/*
 * A signed counterpart is detected by a nearby filename lookup. TRUE is a
 * discovery hint rather than a certificate-chain or executable-signature
 * verification.
 */
BOOLEAN HasSignedCounterpart(IN BOOT_VOLUME *Volume, IN CHAR16 *FullName);

#endif

/*
 * BOOT / Loader discovery API
 *
 * Loader discovery and submenu construction interface.
 *
 * Entry records are tied to the current scanned volume inventory.
 * Rebuilding menus invalidates previous entry pointers.
 */

#ifndef __SCAN_H_
#define __SCAN_H_

/*
 * Allocate a loader record, optionally taking initial state from a template.
 * Copied image, submenu and volume pointers do not become independently owned
 * objects; the caller must retain the surrounding discovery inventory.
 */
LOADER_ENTRY *InitializeLoaderEntry(IN LOADER_ENTRY *Entry);
/*
 * Attach subordinate menu choices to the parent loader. Entries may share
 * volume and image pointers with that parent, and become stale on rescan.
 */
BOOT_MENU_SCREEN *InitializeSubScreen(IN LOADER_ENTRY *Entry);
/*
 * Materialise alternate boot options in Entry's submenu. The generated
 * choices share the parent volume/inventory lifetime; GenerateReturn adds a
 * navigation entry. Rebuilding discovery invalidates menu-owned pointers.
 */
VOID GenerateSubScreen(LOADER_ENTRY *Entry, IN BOOT_VOLUME *Volume, IN BOOLEAN GenerateReturn);
/*
 * Derive icons, Linux options and OS labels heuristically from a borrowed
 * path and volume. This does not authenticate an EFI loader. The subsequent
 * scan recreates the menu, invalidating all prior selection pointers.
 */
VOID SetLoaderDefaults(LOADER_ENTRY *Entry, CHAR16 *LoaderPath, IN BOOT_VOLUME *Volume);
/*
 * Append candidates to MainMenu in GlobalConfig.ScanFor order. Hidden-tag
 * exclusions are temporarily merged and then restored; discovery is not
 * necessarily side-effect free (the network path can invoke an EFI image).
 * Shortcut numbers depend on the resulting menu order, not stable OS IDs.
 */
VOID ScanForBootloaders(BOOLEAN ShowMessage);
/*
 * Tool lookup uses comma-separated candidate paths and names. Its current
 * directory-text deduplication is not volume-qualified: a matching directory
 * on a later volume may be skipped. A discovered tool is not yet executed.
 */
VOID FindTool(CHAR16 *Locations, CHAR16 *Names, CHAR16 *Description, UINTN Icon);
/*
 * Append configured built-in actions and EFI utilities to MainMenu. This
 * also extends ExtraToolLocations with BOOT's own directory; finding a tool
 * neither authenticates nor executes it.
 */
VOID ScanForTools(VOID);

#endif
#endif
