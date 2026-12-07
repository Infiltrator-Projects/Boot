/* BOOT / Consolidated display, input and menu interfaces. Original declarations retained. */
#ifndef INFILTRATOR_BOOT_UI_H
#define INFILTRATOR_BOOT_UI_H
#include "global.h"

/*
 * BOOT / Pointer input API
 *
 * UEFI pointer device discovery and cursor interface.
 *
 * Absolute and simple pointer devices are optional inputs. Keyboard
 * navigation does not depend on cursor availability.
 */

#ifndef __BOOT_POINTERDEVICE_H_
#define __BOOT_POINTERDEVICE_H_

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#include "efilib.h"
#else
#include "../include/tiano_includes.h"
#endif

#ifndef _EFI_POINT_H
#include "../EfiLib/AbsolutePointer.h"
#endif

typedef struct PointerStateStruct {
    UINTN X, Y;
    /*
     * Holding describes the current touch or button level. Press is set on
     * its transition from held to released. Menu activation relies on this
     * edge to avoid repeating an action on every sample.
     */
    BOOLEAN Press;
    BOOLEAN Holding;
} POINTER_STATE;

/*
 * Pointer initialisation discovers firmware device protocols and allocates
 * cursor assets. pdCleanup releases those resources; the absence of
 * pointers must not affect keyboard boot-menu input.
 */
VOID pdInitialize();
VOID pdCleanup();
BOOLEAN pdAvailable();
UINTN pdCount();
/*
 * pdCount limits valid event indices. pdUpdateState normalises hardware
 * coordinates, and pdGetState returns a snapshot with a release-edge Press
 * flag; events are firmware-owned.
 */
EFI_EVENT pdWaitEvent(IN UINTN Index);
EFI_STATUS pdUpdateState();
POINTER_STATE pdGetState();

/*
 * Pointer painting borrows the current screen background and may cache
 * covered pixels. Clearing/redrawing the cursor is presentation-only and
 * must track graphics mode transitions.
 */
VOID pdDraw();
VOID pdClear();

#endif

/*
 * BOOT / Menu selection API
 *
 * Menu layout, scroll and selection-result interface.
 *
 * Entry pointers are borrowed; selection results describe UI transitions.
 * Ownership and selected-entry validity follow the active scan.
 */

#ifndef __BOOT_MENU_H_
#define __BOOT_MENU_H_

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#include "efilib.h"
#else
#include "../include/tiano_includes.h"
#endif
#include "global.h"

#include "libeg.h"


#define MENU_EXIT_ENTER   (1)
#define MENU_EXIT_ESCAPE  (2)
#define MENU_EXIT_DETAILS (3)
#define MENU_EXIT_TIMEOUT (4)
#define MENU_EXIT_EJECT   (5)
#define MENU_EXIT_HIDE    (6)

#define TAG_RETURN       (99)
/*
 * CurrentSelection indexes the whole Entries array. FirstVisible and
 * LastVisible describe the displayed interval. Keeping both coordinate
 * systems lets keyboard selection survive scrolling and lets hit testing
 * recover the original entry index.
 */
typedef struct {
   INTN CurrentSelection, PreviousSelection, MaxIndex;
   INTN FirstVisible, LastVisible, MaxVisible;
   INTN FinalRow0, InitialRow1;
   INTN ScrollMode;
   BOOLEAN PaintAll, PaintSelection;
} SCROLL_STATE;

#define SCROLL_LINE_UP    (0)
#define SCROLL_LINE_DOWN  (1)
#define SCROLL_PAGE_UP    (2)
#define SCROLL_PAGE_DOWN  (3)
#define SCROLL_FIRST      (4)
#define SCROLL_LAST       (5)
#define SCROLL_NONE       (6)
#define SCROLL_LINE_RIGHT (7)
#define SCROLL_LINE_LEFT  (8)

#define SCROLL_MODE_TEXT  (0)  
#define SCROLL_MODE_ICONS (1)  

#define POINTER_NO_ITEM     (-1)
#define POINTER_LEFT_ARROW  (-2)
#define POINTER_RIGHT_ARROW (-3)

#define INPUT_KEY         (0)
#define INPUT_POINTER     (1)
#define INPUT_TIMEOUT     (2)
#define INPUT_TIMER_ERROR (3)

#define MAX_LINE_LENGTH 65

struct _boot_menu_screen;

/*
 * Style callbacks share Screen and State across initialisation, repaint,
 * selection changes and cleanup. Entries must outlive this lifecycle; a rescan
 * invalidates pointers and indices.
 */
typedef VOID (*MENU_STYLE_FUNC)(IN BOOT_MENU_SCREEN *Screen, IN SCROLL_STATE *State, IN UINTN Function, IN CHAR16 *ParamText);

/*
 * Append borrowed record pointers, not deep copies. Strings and nested
 * entries must outlive the screen; an entry selected from the old inventory
 * is invalid following ScanForBootloaders. Neither append reports OOM.
 */
VOID AddMenuInfoLine(IN BOOT_MENU_SCREEN *Screen, IN CHAR16 *InfoLine);
VOID AddMenuEntry(IN BOOT_MENU_SCREEN *Screen, IN BOOT_MENU_ENTRY *Entry);
UINTN ComputeRow0PosY(VOID);
VOID MainMenuStyle(IN BOOT_MENU_SCREEN *Screen, IN SCROLL_STATE *State, IN UINTN Function, IN CHAR16 *ParamText);
UINTN RunMenu(IN BOOT_MENU_SCREEN *Screen, OUT BOOT_MENU_ENTRY **ChosenEntry);
VOID DisplaySimpleMessage(CHAR16 *Title, CHAR16 *Message);
VOID TextMenuStyle(IN BOOT_MENU_SCREEN *Screen,
                   IN SCROLL_STATE *State,
                   IN UINTN Function,
                   IN CHAR16 *ParamText);
VOID GraphicsMenuStyle(IN BOOT_MENU_SCREEN *Screen,
                       IN SCROLL_STATE *State,
                       IN UINTN Function,
                       IN CHAR16 *ParamText);
/*
 * Return a MENU_EXIT_* UI action and a pointer borrowed from Screen.
 * DefaultEntryIndex is an array index updated by input/scroll handling; it
 * is not a persistent firmware boot option number.
 */
UINTN RunGenericMenu(IN BOOT_MENU_SCREEN *Screen,
                     IN MENU_STYLE_FUNC StyleFunc,
                     IN OUT INTN *DefaultEntryIndex,
                     OUT BOOT_MENU_ENTRY **ChosenEntry);
VOID ManageHiddenTags(VOID);
CHAR16* ReadHiddenTags(CHAR16 *VarName);
/*
 * Nested menu selection can return a child rather than a top-level entry.
 * The returned pointer belongs to the current scan and its Tag controls
 * downstream EFI application versus firmware-variable dispatch.
 */
UINTN RunMainMenu(IN BOOT_MENU_SCREEN *Screen, IN CHAR16** DefaultSelection, OUT BOOT_MENU_ENTRY **ChosenEntry);
UINTN FindMainMenuItem(IN BOOT_MENU_SCREEN *Screen, IN SCROLL_STATE *State, IN UINTN PosX, IN UINTN PosY);
/*
 * GenerateWaitList allocates the keyboard/pointer event list; WaitForInput
 * supplies a timer where requested. INPUT_* categories describe input source,
 * not a successful loader handoff.
 */
VOID GenerateWaitList();
UINTN WaitForInput(IN UINTN Timeout);

#endif

/*
 * BOOT / Display and console API
 *
 * Firmware console, GOP and display-state interfaces.
 *
 * Graphical resources are invalidated by relevant display-mode changes.
 * Text-mode fallback remains available if rendering fails.
 */

#ifndef __SCREEN_H_
#define __SCREEN_H_

#ifdef __MAKEWITH_GNUEFI
#include "efi.h"
#include "efilib.h"
#else
#include "../include/tiano_includes.h"
#endif

#include "libeg.h"

/*
 * This sentinel leaves firmware's current text mode alone. A numeric mode or
 * a resolution request uses a different path during screen setup.
 */
#define DONT_CHANGE_TEXT_MODE 1024  

#define ATTR_BASIC (EFI_LIGHTGRAY | EFI_BACKGROUND_BLACK)
#define ATTR_ERROR (EFI_YELLOW | EFI_BACKGROUND_BLACK)
#define ATTR_BANNER (EFI_WHITE | EFI_BACKGROUND_BLUE)
#define ATTR_CHOICE_BASIC ATTR_BASIC
#define ATTR_CHOICE_CURRENT (EFI_WHITE | EFI_BACKGROUND_GREEN)
#define ATTR_SCROLLARROW (EFI_LIGHTGREEN | EFI_BACKGROUND_BLACK)

#define LAYOUT_BANNER_YGAP 32

#define CENTER 0
#define BOTTOM 1
#define TOP 2
#define NEXTLINE 3

extern UINTN ConWidth;
extern UINTN ConHeight;
extern CHAR16 *BlankLine;

extern UINTN UGAWidth;
extern UINTN UGAHeight;
extern BOOLEAN AllowGraphicsMode;

extern EG_PIXEL StdBackgroundPixel;
extern EG_PIXEL MenuBackgroundPixel;

/*
 * Screen initialization queries firmware console/GOP and allocates drawing
 * state. BeginExternalScreen and FinishExternalScreen bracket EFI child
 * image execution; the graphics mode and cached dimensions may differ
 * afterward.
 */
/*
 * Temporary graphical progress is controlled solely by the
 * 'startup_diagnostics' directive in boot.conf at runtime.
 */
#define BOOT_PROGRESS_ACTIVE 0
#define BOOT_PROGRESS_OK     1
#define BOOT_PROGRESS_ERROR  2
#define BOOT_PROGRESS_INFO   3
VOID BootStartupProgressBegin(VOID);
VOID BootStartupProgressReport(IN CHAR16 *Message, IN UINTN Result);
VOID BootStartupProgressEnd(VOID);

VOID InitScreen(VOID);
VOID SetupScreen(VOID);
VOID BeginTextScreen(IN CHAR16 *Title);
VOID BeginExternalScreen(IN BOOLEAN UseGraphicsMode, IN CHAR16 *Title);
VOID FinishExternalScreen(VOID);
VOID TerminateScreen(VOID);
VOID DrawScreenHeader(IN CHAR16 *Title);

/*
 * Input and pause helpers operate on ConIn/Boot Services events;
 * PauseSeconds passes microseconds to Stall, while error prompts consume
 * fresh input rather than stale keystrokes.
 */
VOID EndlessIdleLoop(VOID);
BOOLEAN ReadAllKeyStrokes(VOID);
VOID PrintUglyText(IN CHAR16 *Text, UINTN PositionCode);
VOID PauseForKey(VOID);
VOID PauseSeconds(UINTN Seconds);

BOOLEAN CheckFatalError(IN EFI_STATUS Status, IN CHAR16 *where);
BOOLEAN CheckError(IN EFI_STATUS Status, IN CHAR16 *where);

/*
 * Text/graphics switches mutate firmware presentation state, not menu
 * entries or filesystem selection. The image blit inputs are borrowed
 * graphics surfaces; blit status is not exposed through these VOID APIs.
 */
VOID SwitchToText(IN BOOLEAN CursorEnabled);
VOID SwitchToGraphics(VOID);

VOID SwitchToGraphicsAndClear(VOID);
VOID BltClearScreen(IN BOOLEAN ShowBanner);
VOID BltImage(IN EG_IMAGE *Image, IN UINTN XPos, IN UINTN YPos);
VOID BltImageAlpha(IN EG_IMAGE *Image, IN UINTN XPos, IN UINTN YPos, IN EG_PIXEL *BackgroundPixel);

VOID BltImageCompositeBadge(IN EG_IMAGE *BaseImage, IN EG_IMAGE *TopImage, IN EG_IMAGE *BadgeImage, IN UINTN XPos, IN UINTN YPos);

#endif

/*
 * BOOT / Icon resolution API
 *
 * Graphical icon resolution and fallback interface.
 *
 * Embedded and external resources are display metadata only. Missing
 * artwork is handled without suppressing menu entries.
 */

#ifndef __ICNS_H_
#define __ICNS_H_

EG_IMAGE * LoadOSIcon(IN CHAR16 *OSIconName OPTIONAL, IN CHAR16 *FallbackIconName, BOOLEAN BootLogo);

EG_IMAGE * DummyImage(IN UINTN PixelSize);

EG_IMAGE * BuiltinIcon(IN UINTN Id);
/*
 * These numeric IDs index BuiltinIconTable directly. The table determines
 * both the resource basename and which configured icon size to request for
 * this entry.
 */
#define BUILTIN_ICON_FUNC_ABOUT            (0)
#define BUILTIN_ICON_FUNC_RESET            (1)
#define BUILTIN_ICON_FUNC_SHUTDOWN         (2)
#define BUILTIN_ICON_FUNC_EXIT             (3)
#define BUILTIN_ICON_FUNC_FIRMWARE         (4)
#define BUILTIN_ICON_FUNC_CSR_ROTATE       (5)
#define BUILTIN_ICON_FUNC_HIDDEN           (6)
#define BUILTIN_ICON_FUNC_INSTALL          (7)
#define BUILTIN_ICON_FUNC_BOOTORDER        (8)
#define BUILTIN_ICON_TOOL_SHELL            (9)
#define BUILTIN_ICON_TOOL_PART             (10)
#define BUILTIN_ICON_TOOL_RESCUE           (11)
#define BUILTIN_ICON_TOOL_APPLE_RESCUE     (12)
#define BUILTIN_ICON_TOOL_WINDOWS_RESCUE   (13)
#define BUILTIN_ICON_TOOL_MOK_TOOL         (14)
#define BUILTIN_ICON_TOOL_FWUPDATE         (15)
#define BUILTIN_ICON_TOOL_MEMTEST          (16)
#define BUILTIN_ICON_TOOL_NETBOOT          (17)
#define BUILTIN_ICON_VOL_INTERNAL          (18)
#define BUILTIN_ICON_VOL_EXTERNAL          (19)
#define BUILTIN_ICON_VOL_OPTICAL           (20)
#define BUILTIN_ICON_VOL_NET               (21)
#define BUILTIN_ICON_VOL_EFI               (22)
#define BUILTIN_ICON_MOUSE                 (23)
#define BUILTIN_ICON_COUNT                 (24)

#endif

/*
 * BOOT / Line editing API
 *
 * UTF-16 interactive line editor interface.
 *
 * Cursor and viewport bounds are maintained separately from text length.
 * Results are caller-owned edited strings where documented.
 */

#ifndef __LINE_EDIT_H_
#define __LINE_EDIT_H_

BOOLEAN line_edit(CHAR16 *line_in, CHAR16 **line_out, UINTN x_max);

#endif

/*
 * BOOT / Theme rendering API
 *
 * Graphical theme API and image ownership.
 *
 * The background is borrowed from a cache; selection plates are owned.
 * Wordmark composition draws onto its caller-supplied image.
 */

#ifndef INFILTRATOR_BOOT_THEME_H
#define INFILTRATOR_BOOT_THEME_H
#include "global.h"
/* Borrow the size-matched wallpaper; NULL selects the existing UI fallback. */
EG_IMAGE *BootThemeBackground(UINTN Width, UINTN Height);
/* Draw to a borrowed RGBA surface; zero indicates rejected dimensions. */
UINTN BootThemeDrawWordmark(EG_IMAGE *Background);
/* Return caller-owned menu plates; NULL indicates invalid size or OOM. */
EG_IMAGE *BootThemeSelection(UINTN Size);
EG_IMAGE *BootThemeTile(UINTN Size);
#endif
#endif
