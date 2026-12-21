# ParaMac and the shared pt/OS menu bar

`DrawMenuBar` renders into the guest QuickDraw screen. ParaMac copies the
top band to a retained CDIS surface and registers it with CUIS. A height
change stages a new image and commits it with `CUIS_SURFACE_END`. Failed or
contended publication keeps the previous registration in place and retries
on the emulator thread. In-place drawing updates the existing image
without changing ownership. CUIS selects the registered bar on focus
changes and restores a surviving bar when ParaMac exits.

The CUIS top strip consumes pointer gestures separately from window
buttons. ParaMac claims that work and sends a bar press through the guest
event queue. `FindWindow`, `MenuSelect`, `MenuKey`, custom MDEFs and the
Toolbox's result packing stay in the guest. The standard dropdown and
submenu shapes are presented as input-transparent CDIS overlays. A fresh
CUIS mouse grab routes tracking and release to the guest even when the
pointer leaves the bar. Release coordinates determine the selection.
Escape and loss of the native interaction cancel tracking, leaving no
live overlay after the trap unwinds.

## CUIS behavior

A menu-only application can use both pointer and keyboard menus once its
session is active. The current CUIS publication syscall selects the bar
unconditionally on commit, so ParaMac defers a new bar or new height
while a foreign session is active. The app can register when explicitly
activated. TeraDesk discovery and launching are covered by M7.

CUIS currently coalesces top-strip pointer work and supplies a live
snapshot. A full tap between samples may be missed. Native menu overlays
use the owning thread's display scope, as with libaes menus. The scope
ends with the outer Toolbox tracking loop. The short staging scope for a
bar replacement is independent of the menu tracking scope.

## QEMU regression

The x32 and ARMv7 jobs run a generated 68k application and a native GEM
peer with its own menu. The tests drive dropdown and submenu selection,
Escape and Command shortcuts. The GEM peer temporarily holds the display
while the Mac application changes its menu height, then releases it so the
replacement can commit. The tests also switch rapidly between the bars,
activate the Macintosh session with its windows hidden, and verify
restoration of the GEM bar on exit.

```sh
python3 tests/ptos_rootless.py arm build/ptos-kernel build/ptos/paramac.app \
    --menus --screenshot build/ptos/paramac-menus-arm.ppm
```
