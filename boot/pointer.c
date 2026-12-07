/*
 * BOOT / Pointer input
 *
 * UEFI pointer input and cursor state. Enumerates absolute and relative
 * pointer protocols when available. Keyboard selection remains independent
 * of pointer hardware.
 */

#include "boot_ui.h"
#include "global.h"
#include "boot_ui.h"
#include "boot_ui.h"
#include "../include/boot_call_wrapper.h"
#include "boot_services.h"

EFI_HANDLE* APointerHandles = NULL;
EFI_ABSOLUTE_POINTER_PROTOCOL** APointerProtocol = NULL;
EFI_GUID APointerGuid = EFI_ABSOLUTE_POINTER_PROTOCOL_GUID;
UINTN NumAPointerDevices = 0;

EFI_HANDLE* SPointerHandles = NULL;
EFI_SIMPLE_POINTER_PROTOCOL** SPointerProtocol = NULL;
EFI_GUID SPointerGuid = EFI_SIMPLE_POINTER_PROTOCOL_GUID;
UINTN NumSPointerDevices = 0;

BOOLEAN PointerAvailable = FALSE;

UINTN LastXPos = 0, LastYPos = 0;
EG_IMAGE* MouseImage = NULL;
EG_IMAGE* Background = NULL;

POINTER_STATE State;

/*
 * Probe absolute and relative pointer protocols independently. A firmware
 * handle enumeration may include devices whose OpenProtocol fails. Compact
 * both the handle and protocol arrays at the same successful-open index: the
 * event loop and CloseProtocol must later refer to the same exact handle.
 * A failed pool allocation must leave that input category unavailable rather
 * than passing a NULL output slot to Boot Services.
 */
VOID pdInitialize() {
    pdCleanup();  

    if (!(GlobalConfig.EnableMouse || GlobalConfig.EnableTouch)) return;

    UINTN NumPointerHandles = 0;
    EFI_STATUS handlestatus = boot_call5_wrapper(BS->LocateHandleBuffer, ByProtocol, &APointerGuid, NULL,
                                                  &NumPointerHandles, &APointerHandles);

    if (!EFI_ERROR(handlestatus)) {
        if (NumPointerHandles > 0)
            APointerProtocol = AllocatePool(sizeof(EFI_ABSOLUTE_POINTER_PROTOCOL*) * NumPointerHandles);
        if (APointerProtocol != NULL) {
            UINTN Index;
            for(Index = 0; Index < NumPointerHandles; Index++) {
                EFI_STATUS status = boot_call6_wrapper(BS->OpenProtocol, APointerHandles[Index], &APointerGuid,
                                                        (VOID **) &APointerProtocol[NumAPointerDevices],
                                                        SelfImageHandle, NULL, EFI_OPEN_PROTOCOL_BY_HANDLE_PROTOCOL);
                if (status == EFI_SUCCESS) {
                    APointerHandles[NumAPointerDevices] = APointerHandles[Index];
                    NumAPointerDevices++;
                }
            }
        }
    } else {
        GlobalConfig.EnableTouch = FALSE;
    }

    NumPointerHandles = 0;
    handlestatus = boot_call5_wrapper(BS->LocateHandleBuffer, ByProtocol, &SPointerGuid, NULL,
                                       &NumPointerHandles, &SPointerHandles);

    if(!EFI_ERROR(handlestatus)) {
        if (NumPointerHandles > 0)
            SPointerProtocol = AllocatePool(sizeof(EFI_SIMPLE_POINTER_PROTOCOL*) * NumPointerHandles);
        if (SPointerProtocol != NULL) {
            UINTN Index;
            for(Index = 0; Index < NumPointerHandles; Index++) {
                EFI_STATUS status = boot_call6_wrapper(BS->OpenProtocol, SPointerHandles[Index], &SPointerGuid,
                                                        (VOID **) &SPointerProtocol[NumSPointerDevices],
                                                        SelfImageHandle, NULL, EFI_OPEN_PROTOCOL_BY_HANDLE_PROTOCOL);
                if (status == EFI_SUCCESS) {
                    SPointerHandles[NumSPointerDevices] = SPointerHandles[Index];
                    NumSPointerDevices++;
                }
            }
        }
    } else {
        GlobalConfig.EnableMouse = FALSE;
    }

    PointerAvailable = (NumAPointerDevices + NumSPointerDevices > 0);

    if (PointerAvailable && GlobalConfig.EnableMouse) {
        MouseImage = BuiltinIcon(BUILTIN_ICON_MOUSE);
    }
}

/*
 * Close each protocol on the same handle that opened it. Both lists were
 * compacted together at successful OpenProtocol indices; skipped devices
 * therefore cannot cause a CloseProtocol call on the wrong handle.
 * Reset all image pointers after freeing so another initialization cannot
 * attempt to destroy a previously released cursor image.
 */
VOID pdCleanup() {
    PointerAvailable = FALSE;
    pdClear();

    if(APointerHandles) {
        UINTN Index;
        for(Index = 0; Index < NumAPointerDevices; Index++) {
            boot_call4_wrapper(BS->CloseProtocol, APointerHandles[Index], &APointerGuid, SelfImageHandle, NULL);
        }
        MyFreePool(APointerHandles);
        APointerHandles = NULL;
    }
    if(APointerProtocol) {
        MyFreePool(APointerProtocol);
        APointerProtocol = NULL;
    }
    if(SPointerHandles) {
        UINTN Index;
        for(Index = 0; Index < NumSPointerDevices; Index++) {
            boot_call4_wrapper(BS->CloseProtocol, SPointerHandles[Index], &SPointerGuid, SelfImageHandle, NULL);
        }
        MyFreePool(SPointerHandles);
        SPointerHandles = NULL;
    }
    if(SPointerProtocol) {
        MyFreePool(SPointerProtocol);
        SPointerProtocol = NULL;
    }
    if(MouseImage) {
        egFreeImage(MouseImage);
        MouseImage = NULL;
    }
    NumAPointerDevices = 0;
    NumSPointerDevices = 0;

    LastXPos = UGAWidth / 2;
    LastYPos = UGAHeight / 2;

    State.X = UGAWidth / 2;
    State.Y = UGAHeight / 2;
    State.Press = FALSE;
    State.Holding = FALSE;
}

/*
 * Report cached pointer availability, not the state of every physical
 * device. Keyboard navigation remains independent of this flag.
 */
BOOLEAN pdAvailable() {
    return PointerAvailable;
}

/*
 * Return the sum of absolute and relative pointer protocols discovered
 * during initialisation. This count can become stale if firmware handle
 * topology changes without a fresh pointer scan.
 */
UINTN pdCount() {
    return NumAPointerDevices + NumSPointerDevices;
}

/*
 * Map the combined pointer index to an absolute protocol first, then
 * a relative protocol. Return NULL for disabled or out-of-range input;
 * the returned event belongs to the firmware protocol, not the caller.
 */
EFI_EVENT pdWaitEvent(UINTN Index) {
    if(!PointerAvailable || Index >= NumAPointerDevices + NumSPointerDevices) {
        return NULL;
    }

    if(Index >= NumAPointerDevices) {
        return SPointerProtocol[Index - NumAPointerDevices]->WaitForInput;
    }
    return APointerProtocol[Index]->WaitForInput;
}

/**
 * Poll absolute devices first, then relative devices. The first successful report
 * supplies this pass's coordinates and button state. Relative displacements are
 * scaled by MouseSpeed and hardware resolution, then clipped to screen pixels.
 * Press is the transition from holding to released.
 */
EFI_STATUS pdUpdateState() {
#if defined(EFI32) && defined(__MAKEWITH_GNUEFI)
    return EFI_NOT_READY;
#else
    if(!PointerAvailable) {
        return EFI_NOT_READY;
    }

    EFI_STATUS Status = EFI_NOT_READY;
    EFI_ABSOLUTE_POINTER_STATE APointerState;
    EFI_SIMPLE_POINTER_STATE SPointerState;
    BOOLEAN LastHolding = State.Holding;

    UINTN Index;
    for(Index = 0; Index < NumAPointerDevices; Index++) {
        EFI_STATUS PointerStatus = boot_call2_wrapper(APointerProtocol[Index]->GetState, APointerProtocol[Index], &APointerState);

        if(!EFI_ERROR(PointerStatus) && EFI_ERROR(Status)) {
            Status = EFI_SUCCESS;

#ifdef EFI32
            State.X = (UINTN)DivU64x64Remainder(APointerState.CurrentX * UGAWidth, APointerProtocol[Index]->Mode->AbsoluteMaxX, NULL);
            State.Y = (UINTN)DivU64x64Remainder(APointerState.CurrentY * UGAHeight, APointerProtocol[Index]->Mode->AbsoluteMaxY, NULL);
#else
            State.X = (APointerState.CurrentX * UGAWidth) / APointerProtocol[Index]->Mode->AbsoluteMaxX;
            State.Y = (APointerState.CurrentY * UGAHeight) / APointerProtocol[Index]->Mode->AbsoluteMaxY;
#endif
            State.Holding = (APointerState.ActiveButtons & EFI_ABSP_TouchActive);
        }
    }
    for(Index = 0; Index < NumSPointerDevices; Index++) {
        EFI_STATUS PointerStatus = boot_call2_wrapper(SPointerProtocol[Index]->GetState, SPointerProtocol[Index], &SPointerState);

        if(!EFI_ERROR(PointerStatus) && EFI_ERROR(Status)) {
            Status = EFI_SUCCESS;

            INT32 TargetX = 0;
            INT32 TargetY = 0;

#ifdef EFI32
	    TargetX = State.X + (INTN)DivS64x64Remainder(SPointerState.RelativeMovementX * GlobalConfig.MouseSpeed, SPointerProtocol[Index]->Mode->ResolutionX, NULL);
            TargetY = State.Y + (INTN)DivS64x64Remainder(SPointerState.RelativeMovementY * GlobalConfig.MouseSpeed, SPointerProtocol[Index]->Mode->ResolutionY, NULL);
#else
            TargetX = State.X + SPointerState.RelativeMovementX * GlobalConfig.MouseSpeed / SPointerProtocol[Index]->Mode->ResolutionX;
            TargetY = State.Y + SPointerState.RelativeMovementY * GlobalConfig.MouseSpeed / SPointerProtocol[Index]->Mode->ResolutionY;
#endif

            if(TargetX < 0) {
                State.X = 0;
            } else if(TargetX >= UGAWidth) {
                State.X = UGAWidth - 1;
            } else {
                State.X = TargetX;
            }

            if(TargetY < 0) {
                State.Y = 0;
            } else if(TargetY >= UGAHeight) {
                State.Y = UGAHeight - 1;
            } else { 
                State.Y = TargetY;
            }

            State.Holding = SPointerState.LeftButton;
        }
    }

    State.Press = (LastHolding && !State.Holding);

    return Status;
#endif
}

/*
 * Copy current pointer coordinates and button transitions by value;
 * the caller does not acquire a reference to shared protocol state.
 */
POINTER_STATE pdGetState() {
    return State;
}

/**
 * Capture the screen under the cursor before compositing it. Clip the capture at
 * the right and bottom screen edges and save the coordinates used on this frame.
 * pdClear needs the old coordinates even if input has already moved State.X and
 * State.Y.
 */
VOID pdDraw() {
    if(Background) {
        egFreeImage(Background);
        Background = NULL;
    }
    if(MouseImage) {
        UINTN Width = MouseImage->Width;
        UINTN Height = MouseImage->Height;

        if(State.X + Width > UGAWidth) {
            Width = UGAWidth - State.X;
        }
        if(State.Y + Height > UGAHeight) {
            Height = UGAHeight - State.Y;
        }

        Background = egCopyScreenArea(State.X, State.Y, Width, Height);
        if(Background) {
            BltImageCompositeBadge(Background, MouseImage, NULL, State.X, State.Y);
        }
    }
    LastXPos = State.X;
    LastYPos = State.Y;
}

/**
 * Restore the captured pixels at the last painted position, then release the
 * capture. RunGenericMenu does this before painting the selection so an old
 * cursor background cannot overwrite the new highlight.
 */
VOID pdClear() {
    if (Background) {
        egDrawImage(Background, LastXPos, LastYPos);
        egFreeImage(Background);
        Background = NULL;
    }
}

/*
 * BOOT / Interactive line editor
 *
 * Interactive UTF-16 boot-option editor. Maintains cursor, viewport and
 * allocated text length under keyboard input. Visual cursor positions
 * differ from string offsets.
 */

#include "global.h"
#include "boot_ui.h"
#include "boot_services.h"
#include "../include/boot_call_wrapper.h"

/*
 * Moves the logical cursor or shifts the visible viewport when the cursor
 * already occupies the left edge. Both indices refer to the same editable
 * UTF-16 line and must be advanced consistently.
 */
static void cursor_left(UINTN *cursor, UINTN *first)
{
    if ((*cursor) > 0)
        (*cursor)--;
    else if ((*first) > 0)
        (*first)--;
}

/*
 * Advances within visible columns while preserving the text-line boundary;
 * once the viewport is full, scrolling its origin replaces cursor movement.
 */
static void cursor_right(UINTN *cursor, UINTN *first, UINTN x_max, UINTN len)
{
    if ((*cursor)+2 < x_max)
        (*cursor)++;
    else if ((*first) + (*cursor) < len)
        (*first)++;
}

/**
 * first is the index of the leftmost visible CHAR16 and cursor is its
 * screen-relative column. Editing uses their sum as the offset in the full
 * buffer. The viewport reserves two cells for an erasing space and a terminator.
 *
 * Enter transfers the edited allocation through line_out. Escape returns FALSE
 * and frees the working copy, leaving the caller's prior options available.
 */
BOOLEAN line_edit(CHAR16 *line_in, CHAR16 **line_out, UINTN x_max) {
    CHAR16 *line;
    UINTN size;
    UINTN len;
    UINTN first;
    UINTN y_pos = 3;
    CHAR16 *print;
    UINTN cursor;
    BOOLEAN exit;
    BOOLEAN enter;

    DrawScreenHeader(L"Line Editor");
    boot_call3_wrapper(ST->ConOut->SetCursorPosition, ST->ConOut, (ConWidth - 71) / 2, ConHeight - 1);
    boot_call2_wrapper(ST->ConOut->OutputString, ST->ConOut,
                        L"Use cursor keys to edit, Esc to exit, Enter to boot with edited options");

    if (!line_in)
        line_in = L"";
    size = StrLen(line_in) + 1024;
    line = AllocatePool(size * sizeof(CHAR16));
    StrCpy(line, line_in);
    len = StrLen(line);
    print = AllocatePool(x_max * sizeof(CHAR16));

    boot_call2_wrapper(ST->ConOut->EnableCursor, ST->ConOut, TRUE);

    first = 0;
    cursor = 0;
    enter = FALSE;
    exit = FALSE;
    while (!exit) {
        UINTN index;
        EFI_STATUS err;
        EFI_INPUT_KEY key;
        UINTN i;

        i = len - first;
        if (i >= x_max-2)
            i = x_max-2;
        MyCopyMem(print, line + first, i * sizeof(CHAR16));
        print[i++] = ' ';
        print[i] = '\0';

        boot_call3_wrapper(ST->ConOut->SetCursorPosition, ST->ConOut, 0, y_pos);
        boot_call2_wrapper(ST->ConOut->OutputString, ST->ConOut, print);
        boot_call3_wrapper(ST->ConOut->SetCursorPosition, ST->ConOut, cursor, y_pos);

        boot_call3_wrapper(BS->WaitForEvent, 1, &ST->ConIn->WaitForKey, &index);
        err = boot_call2_wrapper(ST->ConIn->ReadKeyStroke, ST->ConIn, &key);
        if (EFI_ERROR(err))
            continue;

        switch (key.ScanCode) {
        case SCAN_ESC:
            exit = TRUE;
            break;
        case SCAN_HOME:
            cursor = 0;
            first = 0;
            continue;
        case SCAN_END:
            cursor = len;
            if (cursor >= x_max) {
                cursor = x_max-2;
                first = len - (x_max-2);
            }
            continue;
        case SCAN_UP:
            while((first + cursor) && line[first + cursor] == ' ')
                cursor_left(&cursor, &first);
            while((first + cursor) && line[first + cursor] != ' ')
                cursor_left(&cursor, &first);
            while((first + cursor) && line[first + cursor] == ' ')
                cursor_left(&cursor, &first);
            if (first + cursor != len && first + cursor)
                cursor_right(&cursor, &first, x_max, len);
            boot_call3_wrapper(ST->ConOut->SetCursorPosition, ST->ConOut, cursor, y_pos);
            continue;
        case SCAN_DOWN:
            while(line[first + cursor] && line[first + cursor] == ' ')
                cursor_right(&cursor, &first, x_max, len);
            while(line[first + cursor] && line[first + cursor] != ' ')
                cursor_right(&cursor, &first, x_max, len);
            while(line[first + cursor] && line[first + cursor] == ' ')
                cursor_right(&cursor, &first, x_max, len);
            boot_call3_wrapper(ST->ConOut->SetCursorPosition, ST->ConOut, cursor, y_pos);
            continue;
        case SCAN_RIGHT:
            if (first + cursor == len)
                continue;
            cursor_right(&cursor, &first, x_max, len);
            boot_call3_wrapper(ST->ConOut->SetCursorPosition, ST->ConOut, cursor, y_pos);
            continue;
        case SCAN_LEFT:
            cursor_left(&cursor, &first);
            boot_call3_wrapper(ST->ConOut->SetCursorPosition, ST->ConOut, cursor, y_pos);
            continue;
        case SCAN_DELETE:
            if (len == 0)
                continue;
            if (first + cursor == len)
                continue;
            for (i = first + cursor; i < len; i++)
                line[i] = line[i+1];
            line[len-1] = ' ';
            len--;
            continue;
        }

        switch (key.UnicodeChar) {
        case CHAR_LINEFEED:
        case CHAR_CARRIAGE_RETURN:
            *line_out = line;
            line = NULL;
            enter = TRUE;
            exit = TRUE;
            break;
        case CHAR_BACKSPACE:
            if (len == 0)
                continue;
            if (first == 0 && cursor == 0)
                continue;
            for (i = first + cursor-1; i < len; i++)
                line[i] = line[i+1];
            len--;
            if (cursor > 0)
                cursor--;
            if (cursor > 0 || first == 0)
                continue;

            if (len < x_max-2) {
                cursor = first;
                first = 0;
                continue;
            }

            if (first > 10) {
                first -= 10;
                cursor = 10;
            } else {
                cursor = first;
                first = 0;
            }
            continue;
        case '\t':
        case ' ' ... '~':
        case 0x80 ... 0xffff:
            if (len+1 == size)
                continue;
            for (i = len; i > first + cursor; i--)
                line[i] = line[i-1];
            line[first + cursor] = key.UnicodeChar;
            len++;
            line[len] = '\0';
            if (cursor+2 < x_max)
                cursor++;
            else if (first + cursor < len)
                first++;
            continue;
        }
    }

    boot_call2_wrapper(ST->ConOut->EnableCursor, ST->ConOut, FALSE);
    MyFreePool(print);
    MyFreePool(line);
    return enter;
}
