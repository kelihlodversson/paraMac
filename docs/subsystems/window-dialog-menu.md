# Window, Dialog & Menu Managers

> **AI-generated.** This document was produced with the assistance of an AI language model and may contain inaccuracies.

## Purpose

These three managers implement the classic Mac OS user-interface widgets. The Window
Manager owns window creation, sizing, dragging, z-order, and painting. The Dialog
Manager builds modal and modeless dialogs from `DLOG` and `DITL` resources and handles
item tracking. The Menu Manager draws the menu bar, handles pull-down menus, and
dispatches menu selections.

## Window Manager

### Key Concepts

**`WindRecord` / `WindowPeek`**: the in-memory representation of a window. `WindowPeek`
(a pointer to the `WindowRecord` alias) exposes the full private state; `WindowPtr` is
the public opaque pointer. The `windrestype` struct (`wind.h`) mirrors the `WIND`
resource layout used to create windows.

**WDEF** (Window Definition Function): each window style (document window = WDEF 0,
dialog box = WDEF 16, etc.) is implemented by a C++ function called via
`WINDCALL(w, message, param)` → `ROMlib_windcall`. `C_wdef0` and `C_wdef16` implement
the two standard WDEFs.

**Rootless mode**: when `Framebuffer::rootless` is true, emulated windows are composited
by the host rather than drawn into the emulator framebuffer. `ROMlib_rootless_update`
builds the region the host should show (menu bar ∪ visible windows ∪ open menus ∪ any
`extra`) and hands it to `VideoDriver::setRootlessRegion`; the open/close-menu helpers
add and remove menu rectangles (`windRootless.cpp`). That region doubles as the **input
shape**: outside it are "holes" through which the host desktop shows and clicks pass to
the host. Front-ends apply it differently — Qt uses `setMask`, Wayland uses
`set_input_region` — and both make the holes transparent with per-pixel alpha.

**Update region**: `LM(VisRgn)` and per-window update regions control which portions of
a window need repainting after being obscured or revealed.

### Window frontend

`src/vdriver/windowfrontend.h` provides the window-oriented interface for pTOS.
The Window Manager and QuickDraw publish owned, immutable snapshots from the
emulator thread. A frontend can enqueue each snapshot for its UI thread.
`present()` must return promptly and must not call guest APIs or reenter the
publisher. To attach or detach, call `setWindowFrontend()` on the emulator
thread at a quiet point outside guest callbacks and menu or drag tracking.

Each snapshot lists surfaces front to back. Window entries preserve the
Macintosh WindowList order, including hidden windows, and report visible
title-bar highlighting as activation. A new ID is assigned for each window
lifetime. A frontend creates entries for new IDs, updates retained IDs, and
disposes entries missing from the next snapshot. Closing a window
retires its ID before its storage can be reused. Window creation, selection,
visibility and geometry changes are published after the outer Window Manager
operation completes, including nested work by a WDEF. The guest continues to
own WDEF execution and the WindowList.

The snapshots distinguish application windows, dialogs, classic floating
palettes (WDEF 124), the menu bar, open menus and drag outlines. Bounds and
region rectangles use signed guest screen coordinates with exclusive right
and bottom edges. Subtract the origin of `contentBounds` for content-local
coordinates. The structure and content regions describe the WDEF shape.
The update region reflects pending guest repaint requests. Frame damage
reports clipped, conservative pixel repaint hints per visible surface,
including occluded areas. Window lifetime and geometry use these individual
regions and do not depend on the legacy rootless mask.

A frontend returning false or throwing from `present()` is detached. Guest
operations continue, and a replacement frontend receives the current scene
on attachment. Application launch and Window Manager reset retire the old
scene. Headless execution needs no observer. The interface supplies window
state and damage, while CUIS/CDIS window creation and retained backing stores
belong to later milestones.

### Source Files

`src/wind/windDisplay.cpp`, `windMisc.cpp`, `windMouse.cpp`, `windDocdef.cpp`,
`windSize.cpp`, `windUpdate.cpp`, `windColor.cpp`, `windRootless.cpp`, `windInit.cpp`

### Key Traps

`NewWindow`, `DisposeWindow`, `ShowWindow`, `HideWindow`, `SelectWindow`,
`BringToFront`, `SendBehind`, `DrawGrowIcon`, `DragWindow`, `GrowWindow`,
`ZoomWindow`, `SetWTitle`, `GetWTitle`

---

## Dialog Manager

### Key Concepts

**`DialogRecord`**: extends `WindowRecord` with a `DITLHandle` (dialog item list), an
`editField` index, and a filter proc. Dialog items (`DITL` resource) include buttons,
check boxes, radio buttons, static text, editable text, icons, pictures, and user items.

**`itm.h`**: defines the internal dialog item layout — type byte and item rectangle.

**`ModalDialog`**: the blocking event loop that runs while a modal dialog is open. It
calls the application's filter proc on each event and checks for button hits.

**Alert dialogs**: `StopAlert`, `CautionAlert`, `NoteAlert`, and `PlainAlert` read
`ALRT` resources to determine dialog geometry and item layout before calling into the
dialog machinery.

### Source Files

`src/dial/dialCreate.cpp`, `dialHandle.cpp`, `dialItem.cpp`, `dialAlert.cpp`,
`dialDispatch.cpp`, `dialManip.cpp`, `dialInit.cpp`

### Key Traps

`NewDialog`, `DisposeDialog`, `ModalDialog`, `DialogSelect`, `GetDItem`, `SetDItem`,
`GetIText`, `SetIText`, `StopAlert`, `CautionAlert`, `NoteAlert`, `FindDItem`

---

## Menu Manager

### Key Concepts

**`MenuRecord`**: the in-memory representation of a menu. `LM(MenuList)` is the linked
list of all installed menus. The menu bar is drawn from this list by `DrawMenuBar`.

**MDEF** (Menu Definition Function): `stdmdef.cpp` and `stdmbdf.cpp` implement the
standard pull-down and menu bar DragRect procedures.

**Menu tracking**: `MenuSelect` runs the pull-down tracking loop, highlighting items and
returning the selected `(menuID, itemIndex)` packed into a `LONGINT`.

**Apple menu** (`apple.map`): the apple menu bitmap and Desk Accessory enumeration.

### Source Files

`src/menu/menu.cpp`, `menuColor.cpp`, `menuV.cpp`, `stdmdef.cpp`, `stdmbdf.cpp`

### Key Traps

`NewMenu`, `DisposeMenu`, `InsertMenu`, `DeleteMenu`, `DrawMenuBar`, `MenuSelect`,
`MenuKey`, `AppendMenu`, `AddResMenu`, `SetItem`, `GetItem`, `EnableItem`, `DisableItem`,
`CheckItem`, `HiliteMenu`

---

## Design Notes / Gotchas

- **`WINDCALL` macro**: always use the macro rather than calling `ROMlib_windcall`
  directly, so that future changes to the dispatch path are automatically applied.
- **`wmgr_port`**: defined as `guest_cast<GrafPtr>(LM(WMgrCPort))`. All Window Manager
  drawing must go into this port, not the application port.
- **Dialog item types**: item types `0x00`–`0x07` are the standard types; the
  `userItem` type (`0x00` with the control bit clear) requires the application to
  provide a custom draw proc. Executor does not pre-fill these.
- **`ROMlib_firstvisible(w)`**: skips invisible windows at the front of the window list
  to find the topmost visible window; used internally by `SelectWindow`.
- Menu color tables (`menuColor.cpp`) are only populated for Color QuickDraw
  environments. In monochrome mode they are ignored.
- **Rootless mouse capture / desktop dim**: `ROMlib_rootless_drawdesk` erases the
  desktop (`GrayRgn`) to white in rootless mode, and `updateBuffer` maps that white
  backdrop to transparent pixels so the host desktop shows through. When the running
  application stops pumping its event loop,
  `VideoDriver::updateResponsivenessFeedback()` calls `setClickCapture(true)` (the
  front-end widens the mask/input shape to the whole window, so clicks are not lost to
  the host) and dims the backdrop to 50 % black with a fade. Non-white pixels in a hole
  span are **kept**, so feedback an application draws over the desktop without going
  through a window (e.g. `GrowWindow`) stays visible. See
  `docs/ai/2026-10-07-unresponsive-app-detection-plan.md`.
