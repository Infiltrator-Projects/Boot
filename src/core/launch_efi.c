/*
 * BOOT / EFI image handoff
 *
 * Classifying a loader's file header, authenticating its executable and
 * starting the EFI child are separate operations.
 *
 * A child image may return after changing protocol bindings, variables or
 * the display. BOOT must preserve its caller-owned resources and restore its
 * presentation before resuming selection.
 */

#include "global.h"
#include "boot_ui.h"
#include "boot_services.h"
#include "mok.h"
#include "boot_services.h"
#include "boot_services.h"
#include "../include/boot_call_wrapper.h"
#include "boot_loaders.h"
#include "boot_services.h"
#include "boot_loaders.h"

#ifdef __MAKEWITH_GNUEFI
#ifndef EFI_SECURITY_VIOLATION
#define EFI_SECURITY_VIOLATION    EFIERR (26)
#endif
#endif

#if defined (EFIX64)
#define EFI_STUB_ARCH           0x0000866400004550
#elif defined (EFI32)
#define EFI_STUB_ARCH           0x0000014c00004550
#elif defined (EFIAARCH64)
#define EFI_STUB_ARCH           0x0000aa6400004550
#else
#endif
UINT64 PESig = EFI_STUB_ARCH;

#define FAT_ARCH                0x0ef1fab9  

#define EFI_HEADER_SIZE 4096

/*
 * Explains a firmware security rejection without weakening the platform's
 * trust requirements or silently enrolling an executable.
 */
static VOID WarnSecureBootError(CHAR16 *Name, BOOLEAN Verbose) {
    if (Name == NULL)
        Name = L"the loader";

    boot_call2_wrapper(ST->ConOut->SetAttribute, ST->ConOut, ATTR_ERROR);
    Print(L"Secure Boot validation failure loading %s!\n", Name);
    boot_call2_wrapper(ST->ConOut->SetAttribute, ST->ConOut, ATTR_BASIC);
    if (Verbose && secure_mode()) {
        Print(L"\nThis computer is configured with Secure Boot active, but\n%s has failed validation.\n", Name);
        Print(L"\nYou can:\n * Launch another boot loader\n");
        Print(L" * Disable Secure Boot in your firmware\n");
        Print(L" * Sign %s with a machine owner key (MOK)\n", Name);
        Print(L" * Use a MOK utility (often present on the second row) to add a MOK with which\n");
        Print(L"   %s has already been signed.\n", Name);
        Print(L" * Use a MOK utility to register %s (\"enroll its hash\") without\n", Name);
        Print(L"   signing it.\n");
        Print(L"\nSee https://github.com/Infiltrator-Projects/Bootsecureboot.html for more information\n");
        PauseForKey();
    }  
}  

/**
 * Classify candidates during scanning. The native check requires a complete
 * 4096-byte probe and recognises either the MZ/PE signature and target machine or
 * the fat-image magic. With gzip enabled a matching two-byte gzip signature
 * selects the decoder path. LoadImage performs the later firmware load decision.
 *
 * Known implementation limitations (not validations): the 4096-byte header
 * allocation occurs before RootDir/FileName validation; both early returns
 * for missing arguments and failed Open currently bypass its release. The
 * PE-offset field is also read before LoadedSize has been checked, so a short
 * successful read does not establish that those bytes were initialised.
 * Caller-provided names and file records must therefore not be described as
 * memory-safe or fully validated solely by this classifier. Neither an EFI
 * signature match nor a gzip magic match authenticates the image.
 *
 * Error semantics are asymmetric: a NULL RootDir/FileName currently returns
 * LOADER_TYPE_EFI without opening an image, while an Open failure returns
 * LOADER_TYPE_INVALID. The former is a classification result, not evidence
 * that a file was opened, checked or found. The 0x3c PE-offset read requires
 * at least 0x40 initialised bytes independently of the later 4096-byte test.
 * These are observed contracts and defects, not approved input-validation
 * behaviour; callers must not use this routine as an authentication gate.
 */
UINTN IsValidLoader(EFI_FILE_PROTOCOL *RootDir, CHAR16 *FileName) {
    UINTN           LoaderType = LOADER_TYPE_EFI;
#if defined (EFIX64) | defined (EFI32) | defined (EFIAARCH64)
    BOOLEAN         IsValid;
    EFI_STATUS      Status;
    EFI_FILE_HANDLE FileHandle;
    CHAR8           *Header;
    CHAR16          *TypeDesc = L"a valid";
    UINTN           LoadedSize = EFI_HEADER_SIZE;
    UINTN           SignaturePos;

    Header = AllocatePool(EFI_HEADER_SIZE);
    if (!Header) {
        LOG(1, LOG_LINE_NORMAL, L"Unable to allocate memory in IsValidLoader()!");
        return LOADER_TYPE_INVALID;
    }
    if ((RootDir == NULL) || (FileName == NULL)) {

        return LOADER_TYPE_EFI;
    }  

    Status = boot_call5_wrapper(RootDir->Open, RootDir, &FileHandle, FileName, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(Status))
        return LOADER_TYPE_INVALID;

    Status = boot_call3_wrapper(FileHandle->Read, FileHandle, &LoadedSize, Header);
    boot_call1_wrapper(FileHandle->Close, FileHandle);

    if (EFI_ERROR(Status)) {
        MyFreePool(Header);
        LOG(1, LOG_LINE_NORMAL, L"Error reading %s to determine if it's a valid loader!", FileName);
        return LOADER_TYPE_INVALID;
    }
    SignaturePos = *(UINT32 *)&Header[0x3c];
    LOG(4, LOG_LINE_NORMAL, L"In IsValidLoader(), LoadedSize is %llu, SignaturePos is %llu",
        (UINT64) LoadedSize, (UINT64) SignaturePos);

    IsValid = (LoadedSize == EFI_HEADER_SIZE) &&
              ((Header[0] == 'M' && Header[1] == 'Z' &&
               (SignaturePos < (EFI_HEADER_SIZE - 8)) &&
               (CompareMem(&Header[SignaturePos], &PESig, 6) == 0)) ||
              (*(UINT32 *)Header == FAT_ARCH));
    if (!IsValid) {

        if ((Header[0] == (CHAR8) 0x1F && Header[1] == (CHAR8) 0x8B) && GlobalConfig.GzippedLoaders) {
            LoaderType = LOADER_TYPE_GZIP;
            TypeDesc = L"a gzipped";
        } else {
            LoaderType = LOADER_TYPE_INVALID;
            TypeDesc = L"an invalid";
        }
    }
    LOG(1, LOG_LINE_NORMAL, L"'%s' is %s loader file", FileName, TypeDesc);
    MyFreePool(Header);
#endif
    return LoaderType;
}  

/**
 * Native images reach LoadImage by device path. Gzip inputs are read into memory
 * and decoded into a bounded pool allocation. Firmware receives the exact number
 * of output bytes from a successful gunzip call. The current allocation policy
 * allows ten times the compressed size, up to 512 MiB.
 *
 * Once firmware supplies a child handle, its LoadedImage protocol borrows the
 * option string until StartImage returns. BOOT closes its own open volume handles
 * before transfer, then reacquires them on return. Returning applications are
 * unloaded, while drivers remain resident for their protocol bindings.
 *
 * Security and failure boundaries: IsValidLoader is a type/format gate, not
 * cryptographic authentication; firmware LoadImage and the active Secure Boot
 * policy determine whether the image can be accepted. Decompression refuses
 * a zero-length input or one exceeding 512 MiB / 10 before multiplication.
 * The output buffer capacity is ten times compressed length, not the length
 * asserted by gzip metadata, and decoded length is supplied to LoadImage only
 * after a successful decoder result. A return from StartImage is not evidence
 * that the operating system started successfully.
 *
 * Callers supply borrowed Volume/Filename/LoadOptions pointers. The function
 * duplicates LoadOptions for the child LoadedImage protocol and must retain
 * that allocation until StartImage or unwind has finished. Firmware handles
 * and protocol pointers are not caller-owned pool allocations.
 */
EFI_STATUS StartEFIImage(IN BOOT_VOLUME *Volume,
                         IN CHAR16 *Filename,
                         IN CHAR16 *LoadOptions,
                         IN CHAR16 *ImageTitle,
                         IN CHAR8 OSType,
                         IN BOOLEAN Verbose,
                         IN BOOLEAN IsDriver)
{
    EFI_STATUS              Status, ReturnStatus;
    EFI_HANDLE              ChildImageHandle, ChildImageHandle2;
    EFI_DEVICE_PATH         *DevicePath;
    EFI_LOADED_IMAGE        *ChildLoadedImage = NULL;
    CHAR16                  *ErrorInfo;
    CHAR16                  *FullLoadOptions = NULL;
    CHAR16                  *EspGUID;
    UINT8                   *gzData = NULL, *ImageData = NULL;
    UINTN                   gzSize, ImageCapacity, DecodedSize;
    UINTN                   LoaderType;
    int                     gzStatus;
    EFI_GUID                SystemdGuid = SYSTEMD_GUID_VALUE;

    if (!Volume || !Volume->RootDir || !Filename)
        return EFI_INVALID_PARAMETER;

    if (LoadOptions != NULL) {
        FullLoadOptions = StrDuplicate(LoadOptions);
        if (OSType == 'M') {
            MergeStrings(&FullLoadOptions, L" ", 0);

        }  
    }  
    LOG(1, LOG_LINE_NORMAL, L"Starting %s", ImageTitle);
    LOG(1, LOG_LINE_NORMAL, L"Using load options '%s'", FullLoadOptions ? FullLoadOptions : L"");
    if (IsDriver)
        LOG(1, LOG_LINE_NORMAL, L"Note: %s is a driver", ImageTitle);
    if (Verbose)
        Print(L"Starting %s\nUsing load options '%s'\n", ImageTitle, FullLoadOptions ? FullLoadOptions : L"");

    ReturnStatus = Status = EFI_NOT_FOUND;   

    LoaderType = IsValidLoader(Volume->RootDir, Filename);
    if ((LoaderType == LOADER_TYPE_EFI) || (LoaderType == LOADER_TYPE_GZIP)) {
        DevicePath = FileDevicePath(Volume->DeviceHandle, Filename);

        if (LoaderType == LOADER_TYPE_EFI) {

            ReturnStatus = Status = boot_call6_wrapper(BS->LoadImage, FALSE, SelfImageHandle, DevicePath,
                                                        NULL, 0, &ChildImageHandle);
        } else {
            Status = egLoadFile(Volume->RootDir, Filename, &gzData, &gzSize);
            if (!EFI_ERROR(Status)) {

                if (!gzSize || gzSize > (UINTN)(512U * 1024U * 1024U / 10U)) {
                    LOG(1, LOG_LINE_NORMAL, L"Gzip EFI image is too large");
                    ReturnStatus = Status = EFI_OUT_OF_RESOURCES;
                } else {
                    ImageCapacity = gzSize * 10;
                    ImageData = AllocateZeroPool(ImageCapacity);
                    if (!ImageData) {
                        ReturnStatus = Status = EFI_OUT_OF_RESOURCES;
                    } else {
                        gzStatus = gunzip(gzData, gzSize, NULL, NULL,
                                         ImageData, ImageCapacity, &DecodedSize);
                        LOG(1, LOG_LINE_NORMAL, L"gunzip status %d, decoded %lu bytes",
                            gzStatus, (UINT64)DecodedSize);
                        if (gzStatus == 0 && DecodedSize > 0 &&
                            DecodedSize <= ImageCapacity) {
                            ReturnStatus = Status = boot_call6_wrapper(
                                BS->LoadImage, FALSE, SelfImageHandle,
                                DevicePath, ImageData, DecodedSize,
                                &ChildImageHandle);
                        } else {
                            LOG(1, LOG_LINE_NORMAL, L"Invalid gzip EFI image size or content");
                            ReturnStatus = Status = EFI_LOAD_ERROR;
                        }
                    }
                }
            }
        }
        if (secure_mode() && ShimLoaded() && !EFI_ERROR(Status)) {

            LOG(3, LOG_LINE_NORMAL, L"Employing Shim LoadImage() hack");
            boot_call6_wrapper(BS->LoadImage, FALSE, SelfImageHandle, GlobalConfig.SelfDevicePath,
                                NULL, 0, &ChildImageHandle2);
        }
    } else {
        Print(L"Invalid loader file!\n");
        LOG(1, LOG_LINE_NORMAL, L"Invalid loader file!");
        ReturnStatus = EFI_LOAD_ERROR;
    }
    if ((Status == EFI_ACCESS_DENIED) || (Status == EFI_SECURITY_VIOLATION)) {
        LOG(1, LOG_LINE_NORMAL, L"Secure boot error while loading '%s'; Status = %d", ImageTitle, Status);
        WarnSecureBootError(ImageTitle, Verbose);
        goto bailout;
    }
    ErrorInfo = PoolPrint(L"while loading %s", ImageTitle);
    if (CheckError(Status, ErrorInfo)) {
        MyFreePool(ErrorInfo);
        goto bailout;
    }
    MyFreePool(ErrorInfo);

    ReturnStatus = Status = boot_call3_wrapper(BS->HandleProtocol, ChildImageHandle, &LoadedImageProtocol,
                                                (VOID **) &ChildLoadedImage);
    if (CheckError(Status, L"while getting a LoadedImageProtocol handle")) {
        goto bailout_unload;
    }
    /*
     * LoadedImage borrows the option buffer for StartImage. Its size is in
     * bytes and includes the UTF-16 terminator. BOOT keeps the buffer until
     * the call returns or the launch unwinds.
     */
    ChildLoadedImage->LoadOptions = (VOID *)FullLoadOptions;
    ChildLoadedImage->LoadOptionsSize = FullLoadOptions ? ((UINT32)StrLen(FullLoadOptions) + 1) * sizeof(CHAR16) : 0;

    if ((GlobalConfig.WriteSystemdVars) && ((OSType == 'L') || (OSType == 'E') || (OSType == 'G'))) {

        EspGUID = GuidAsString(&(SelfVolume->PartGuid));
        LOG(1, LOG_LINE_NORMAL, L"Setting systemd's LoaderDevicePartUUID variable to %s", EspGUID);
        Status = EfivarSetRaw(&SystemdGuid, L"LoaderDevicePartUUID", (CHAR8 *) EspGUID,
                              StrLen(EspGUID) * 2 + 2, FALSE);
        if (EFI_ERROR(Status)) {
            LOG(1, LOG_LINE_NORMAL,
                L"Error %d when trying to set LoaderDevicePartUUID EFI variable", Status);
        }
        MyFreePool(EspGUID);
    }  

    LOG(1, LOG_LINE_NORMAL, L"Launching '%s'", ImageTitle);
    /*
     * Release BOOT's open filesystem handles before handing control to the
     * child. A returning child may have changed controller bindings, so the
     * return path reacquires BOOT's handles. Started drivers are kept
     * resident for subsequent protocol calls.
     */
    UninitBootLib();

    ReturnStatus = Status = boot_call3_wrapper(BS->StartImage, ChildImageHandle, NULL, NULL);

    ErrorInfo = PoolPrint(L"returned from %s", ImageTitle);
    CheckError(Status, ErrorInfo);
    MyFreePool(ErrorInfo);
    if (IsDriver) {
        /* Only a successfully started EFI image that installed Driver
         * Binding may manage BOOT's virtual LVM volumes. */
        if (!EFI_ERROR(ReturnStatus))
            RegisterBootFilesystemDriver(ChildImageHandle, ImageTitle);
        /*
         * Do not bind a newly loaded driver to every Disk I/O handle here.
         * LoadDrivers invokes the signature-gated storage connection pass
         * after registering the drivers. The former eager rebind path could
         * probe unsupported partitions before their signatures were checked.
         */
    }

    ReinitBootLib();
    LOG(1, LOG_LINE_NORMAL, L"Program has returned %d", Status);

bailout_unload:

    if (!IsDriver)
        Status = boot_call1_wrapper(BS->UnloadImage, ChildImageHandle);

bailout:
    MyFreePool(gzData);
    MyFreePool(ImageData);
    MyFreePool(FullLoadOptions);
    if (!IsDriver)
        FinishExternalScreen();

    LOG(1, LOG_LINE_THIN_SEP, L"Next loader");
    return ReturnStatus;
}  

/*
 * Request entry to firmware setup through the 64-bit OsIndications variable
 * before a cold reset. The read path dereferences only the first CHAR8 of the
 * returned buffer. Existing indication bits in higher bytes are therefore not
 * carried into the new value.
 */
EFI_STATUS RebootIntoFirmware(VOID) {
    CHAR8 *b;
    UINTN size;
    UINT64 osind;
    EFI_STATUS err;

    osind = EFI_OS_INDICATIONS_BOOT_TO_FW_UI;

    err = EfivarGetRaw(&GlobalGuid, L"OsIndications", &b, &size);
    if (err == EFI_SUCCESS)
        osind |= (UINT64)*b;
    MyFreePool(b);

    err = EfivarSetRaw(&GlobalGuid, L"OsIndications", (CHAR8 *)&osind, sizeof(UINT64), TRUE);
    if (err != EFI_SUCCESS)
        return err;

    LOG(1, LOG_LINE_SEPARATOR, L"Rebooting into the computer's firmware");
    UninitBootLib();
    boot_call4_wrapper(RT->ResetSystem, EfiResetCold, EFI_SUCCESS, 0, NULL);
    ReinitBootLib();
    LOG(1, LOG_LINE_NORMAL, L"Error calling ResetSystem: %r", err);
    Print(L"Error calling ResetSystem: %r\n", err);
    PauseForKey();
    return err;
}  

/**
 * Write the selected UINT16 Boot#### number to BootNext, save the menu title and
 * request a cold reset. A failure writing BootNext returns before the reset. If
 * ResetSystem returns unexpectedly, reopen the BOOT library handles before
 * reporting the failure.
 */
VOID RebootIntoLoader(LOADER_ENTRY *Entry) {
    EFI_STATUS Status;

    LOG(1, LOG_LINE_SEPARATOR, L"Rebooting into EFI loader '%s' (Boot%04x)",
        Entry->Title, Entry->EfiBootNum);
    Status = EfivarSetRaw(&GlobalGuid, L"BootNext", (CHAR8*) &(Entry->EfiBootNum), sizeof(UINT16), TRUE);
    if (EFI_ERROR(Status)) {
        LOG(1, LOG_LINE_NORMAL, L"Error: %d", Status);
        Print(L"Error: %d\n", Status);
        return;
    }
    StoreLoaderName(Entry->me.Title);
    LOG(1, LOG_LINE_NORMAL, L"Attempting to reboot....", Entry->Title, Entry->EfiBootNum);
    UninitBootLib();
    boot_call4_wrapper(RT->ResetSystem, EfiResetCold, EFI_SUCCESS, 0, NULL);
    ReinitBootLib();
    LOG(1, LOG_LINE_NORMAL, L"Error calling ResetSystem: %r", Status);
    Print(L"Error calling ResetSystem: %r\n", Status);
    PauseForKey();
}  

/*
 * On x86, manipulates IA32_FEATURE_CONTROL (MSR 0x3a) before image dispatch.
 * Its lock bit is effectively irreversible until reset on supported CPUs;
 * this is a firmware/processor side effect, not merely a menu preference.
 * The caller gates this behaviour behind EnableAndLockVMX.
 */
static VOID DoEnableAndLockVMX(VOID) {
#if defined (EFIX64) | defined (EFI32)
    UINT32 msr = 0x3a;
    UINT32 low_bits = 0, high_bits = 0;

    LOG(1, LOG_LINE_NORMAL, L"Attempting to enable and lock VMX");

    __asm__ volatile ("rdmsr" : "=a" (low_bits), "=d" (high_bits) : "c" (msr));

    if ((low_bits & 1) == 0) {
        high_bits = 0;
        low_bits = 0x05;
        msr = 0x3a;
        __asm__ volatile ("wrmsr" : : "c" (msr), "a" (low_bits), "d" (high_bits));
    }
#endif
}  

/*
 * Transfers control to the selected EFI loader. Successful image dispatch
 * and successful operating-system startup are different observations.
 */
VOID StartLoader(LOADER_ENTRY *Entry, CHAR16 *SelectionName) {
    CHAR16 *LoaderPath;

    LOG(1, LOG_LINE_SEPARATOR, L"Launching '%s'", SelectionName);
    if (GlobalConfig.EnableAndLockVMX) {
        DoEnableAndLockVMX();
    }

    LoaderPath = Basename(Entry->LoaderPath);
    BeginExternalScreen(Entry->UseGraphicsMode, L"Booting OS");
    StoreLoaderName(SelectionName);
    StartEFIImage(Entry->Volume, Entry->LoaderPath, Entry->LoadOptions,
                  LoaderPath, Entry->OSType, !Entry->UseGraphicsMode, FALSE);
    MyFreePool(LoaderPath);
}  

/*
 * Uses the same EFI image-launch boundary as operating-system entries but
 * presents the selected item as an external utility. Its return to BOOT is
 * permissible and does not imply that firmware restarted the machine.
 */
VOID StartTool(IN LOADER_ENTRY *Entry) {
    CHAR16 *LoaderPath;

    LOG(1, LOG_LINE_SEPARATOR, L"Starting '%s'", Entry->me.Title);
    BeginExternalScreen(Entry->UseGraphicsMode, Entry->me.Title + 6);   
    StoreLoaderName(Entry->me.Title);
    LoaderPath = Basename(Entry->LoaderPath);
    StartEFIImage(Entry->Volume, Entry->LoaderPath, Entry->LoadOptions,
                  LoaderPath, Entry->OSType, TRUE, FALSE);
    MyFreePool(LoaderPath);
}

/*
 * BOOT / Apple firmware interoperability
 *
 * Apple-specific firmware interoperability. Inspects vendor protocols and
 * CSR/SIP state where firmware provides them. These interfaces are optional
 * outside Apple platforms.
 */

#include "global.h"
#include "boot_loaders.h"
#include "boot_services.h"
#include "boot_ui.h"
#include "boot_loaders.h"
#include "boot_services.h"
#include "boot_services.h"
#include "../include/boot_call_wrapper.h"

CHAR16 gCsrStatus[512];

/*
 * Reads the firmware-side CSR state when the relevant Apple interface
 * exists. An unavailable variable is not proof that security is disabled.
 */
EFI_STATUS GetCsrStatus(UINT32 *CsrStatus) {
    UINT32     *ReturnValue = NULL;
    UINTN      CsrLength;
    EFI_GUID   CsrGuid = CSR_GUID;
    EFI_STATUS Status = EFI_INVALID_PARAMETER;

    if (CsrStatus) {
        Status = EfivarGetRaw(&CsrGuid, L"csr-active-config", (CHAR8**) &ReturnValue, &CsrLength);
        if (Status == EFI_SUCCESS) {
            if (CsrLength == 4) {
                *CsrStatus = *ReturnValue;
            } else {
                Status = EFI_BAD_BUFFER_SIZE;
                SPrint(gCsrStatus, 255, L" Unknown System Integrity Protection version");
            }
            MyFreePool(ReturnValue);
        } else if ((Status == EFI_NOT_FOUND) && (StriSubCmp(L"Apple", ST->FirmwareVendor))) {
            *CsrStatus = SIP_ENABLED;
            Status = EFI_SUCCESS;
        }  
    }  
    return Status;
}  

/*
 * Translate the vendor-specific CSR mask into user-visible status text.
 * The output is a diagnostic label and optional timed message; this
 * routine does not change SIP policy or any firmware variable.
 */
VOID RecordgCsrStatus(UINT32 CsrStatus, BOOLEAN DisplayMessage) {
    EG_PIXEL    BGColor = COLOR_LIGHTBLUE;

    switch (CsrStatus) {
        case SIP_ENABLED:
            SPrint(gCsrStatus, 255, L" System Integrity Protection is enabled (0x%02x)", CsrStatus);
            break;
        case SIP_DISABLED_10:
            SPrint(gCsrStatus, 255, L" System Integrity Protection is disabled for OS X 10.x (0x%02x)",
                   CsrStatus);
            break;
        case SIP_DISABLED_11:
            SPrint(gCsrStatus, 255, L" System Integrity Protection is disabled (0x%02x)", CsrStatus);
            break;
        default:
            SPrint(gCsrStatus, 255, L" System Integrity Protection status: 0x%02x", CsrStatus);
    }  
    if (DisplayMessage) {
        egDisplayMessage(gCsrStatus, &BGColor, CENTER);
        PauseSeconds(3);
    }  
}  

/**
 * Advance from the current four-byte csr-active-config value to the next
 * configured mask. A missing match or the end of the list selects its head.
 * Refresh the displayed status only after the persistent variable write succeeds.
 */
VOID RotateCsrValue(VOID) {
    UINT32       CurrentValue, TargetCsr;
    UINT32_LIST  *ListItem;
    EFI_GUID     CsrGuid = CSR_GUID;
    EFI_STATUS   Status;

    LOG(1, LOG_LINE_SEPARATOR, L"Rotating CSR value");
    Status = GetCsrStatus(&CurrentValue);
    if ((Status == EFI_SUCCESS) && GlobalConfig.CsrValues) {
        ListItem = GlobalConfig.CsrValues;
        while ((ListItem != NULL) && (ListItem->Value != CurrentValue))
            ListItem = ListItem->Next;
        if (ListItem == NULL || ListItem->Next == NULL) {
            TargetCsr = GlobalConfig.CsrValues->Value;
        } else {
            TargetCsr = ListItem->Next->Value;
        }
        LOG(1, LOG_LINE_NORMAL, L"CSR value was 0x%04x; setting to 0x%04x", CurrentValue, TargetCsr);
        Status = EfivarSetRaw(&CsrGuid, L"csr-active-config", (CHAR8 *) &TargetCsr, 4, TRUE);
        if (Status == EFI_SUCCESS) {
            RecordgCsrStatus(TargetCsr, TRUE);
            LOG(2, LOG_LINE_NORMAL, L"Successful setting of CSR value of 0x%04x", TargetCsr);
        } else {
            SPrint(gCsrStatus, 255, L" Error setting System Integrity Protection code.");
            LOG(1, LOG_LINE_NORMAL, gCsrStatus);
        }
    } else {
        LOG(1, LOG_LINE_NORMAL, L"Could not retrieve CSR value or csr_values not set");
    }  
}  

#define EFI_APPLE_SET_OS_PROTOCOL_GUID  \
  { 0xc5c5da95, 0x7d5c, 0x45e6, \
    { 0xb2, 0xf1, 0x3f, 0xd5, 0x2b, 0xb1, 0x00, 0x77 } \
  }

typedef struct EfiAppleSetOsInterface {
    UINT64 Version;
    EFI_STATUS EFIAPI (*SetOsVersion) (IN CHAR8 *Version);
    EFI_STATUS EFIAPI (*SetOsVendor) (IN CHAR8 *Vendor);
} EfiAppleSetOsInterface;

/**
 * An absent Apple protocol is a successful no-op so a single launch path works
 * across firmware vendors. A configured version enables the ASCII OS name call.
 * Protocol revision 2 or later also accepts the vendor name after the version
 * call succeeds.
 */
EFI_STATUS SetAppleOSInfo() {
    CHAR16 *AppleOSVersion = NULL;
    CHAR8 *AppleOSVersion8 = NULL;
    EFI_STATUS Status;
    EFI_GUID apple_set_os_guid = EFI_APPLE_SET_OS_PROTOCOL_GUID;
    EfiAppleSetOsInterface *SetOs = NULL;

    LOG(1, LOG_LINE_NORMAL, L"Setting Apple OS information, if applicable");
    Status = boot_call3_wrapper(BS->LocateProtocol, &apple_set_os_guid, NULL, (VOID**) &SetOs);

    if ((Status != EFI_SUCCESS) || (!SetOs)) {
        LOG(2, LOG_LINE_NORMAL, L"Not a Mac; not setting Apple OS information");
        return EFI_SUCCESS;
    }

    if ((SetOs->Version != 0) && GlobalConfig.SpoofOSXVersion) {
        AppleOSVersion = StrDuplicate(L"Mac OS X");
        MergeStrings(&AppleOSVersion, GlobalConfig.SpoofOSXVersion, ' ');
        if (AppleOSVersion) {
            LOG(2, LOG_LINE_NORMAL, L"Setting Apple OS information to '%s'", AppleOSVersion);
            AppleOSVersion8 = AllocateZeroPool((StrLen(AppleOSVersion) + 1) * sizeof(CHAR8));
            UnicodeStrToAsciiStr(AppleOSVersion, AppleOSVersion8);
            if (AppleOSVersion8) {
                Status = boot_call1_wrapper (SetOs->SetOsVersion, AppleOSVersion8);
                if (!EFI_ERROR(Status))
                    Status = EFI_SUCCESS;
                MyFreePool(AppleOSVersion8);
            } else {
                Status = EFI_OUT_OF_RESOURCES;
                Print(L"Out of resources in SetAppleOSInfo!\n");
            }
            if ((Status == EFI_SUCCESS) && (SetOs->Version >= 2))
                Status = boot_call1_wrapper (SetOs->SetOsVendor, (CHAR8 *) "Apple Inc.");
            MyFreePool(AppleOSVersion);
        }  
    }  
    if (Status != EFI_SUCCESS)
        Print(L"Unable to set firmware boot type!\n");

    return (Status);
}
