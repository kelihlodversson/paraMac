# Video Driver & Screen Refresh

> **AI-generated.** This document was produced with the assistance of an AI language model and may contain inaccuracies.

## Purpose

The video driver subsystem connects Executor's emulated framebuffer to a host display.
It defines an abstract `VideoDriver` interface, implements dirty-rect tracking to avoid
redrawing unchanged pixels, delivers host input events to the emulated keyboard and
mouse, and manages the screen refresh cycle. Platform-specific front-ends live under
`src/config/front-ends/` and subclass `VideoDriver`.

## Key Concepts

**`Framebuffer`**: a plain struct that owns the pixel buffer (`std::shared_ptr<uint8_t>`
for the pixel data) plus geometry (`width`, `height`, `bpp`, `rowBytes`) and metadata
(`grayscale`, `rootless`, `rgbSpec`). QuickDraw writes to this buffer via the low-
memory globals that point into it. The `Framebuffer` constructor allocates correctly-
sized storage.

**`VideoDriver`**: the abstract base class (declared in `vdriver.h`, not shown in full
above). Concrete subclasses implement:
- `setMode(w, h, bpp, grayscale)` — allocate or resize the framebuffer.
- `updateScreen(framebuffer, dirtyRects)` — copy dirty regions to the host window.
- `setCursor(data, mask, hotx, hoty)` — update the hardware cursor.
- `runEventLoop()` / `endEventLoop()` — platform event loop integration.
- `requestUpdate()` — called by the refresh timer to schedule a repaint.

**`DirtyRects`**: a small-capacity (`MAX_DIRTY_RECTS = 5`) fixed-size list of
rectangles that have been modified since the last `updateScreen`. The QuickDraw blitter
calls `dirty_rect_accrue(top, left, bottom, right)` whenever pixels are written.
`DirtyRects::getAndClear()` returns the accumulated rectangles and resets the list.
When more than 5 rects accumulate, they are coalesced into a single bounding rect to
avoid unbounded growth.

**`EventSink`**: implements `IEventListener` and translates host input events (mouse
clicks, key presses, wheel motion, suspend/resume) into entries on the Mac event queue.
It queues the work on the emulator thread through `runOnEmulatorThread()`
(`src/base/emulator_thread.*`), a shared mutex-protected queue drained at the next
interrupt safe point.

**Held input across a focus change**. The ptOS front-end reports losing the
foreground through `IEventListener::suspendEvent()`. Key releases may arrive
after a different window has gained focus. `EventSink::suspendEvent()` therefore clears every bit
still set in `LM(KeyMap)` and releases a held mouse button before the suspend event
reaches the guest. Otherwise a modifier held while the user switched windows stays
down in the guest, and every later click silently becomes a modified click. Caps lock
represents the lock state and stays set. The release reads `LM(KeyMap)`, which
also covers keys injected through the control socket.

With `--no-suspend-events` the guest is not told about the focus change at all, so
an agent driving an interactive session can keep working while Executor sits in
the background and the application does not deactivate its windows. The release
still happens, but now also posts the key-up and mouse-up events: an application
that keeps believing it is frontmost must see them, whereas one that was suspended
would never have received them, so in the default mode only the state is cleared.

**`IEventListener`**: interface consumed by each front-end. Calling
`mouseButtonEvent(down, h, v)` atomically calls `mouseMoved` then `mouseButtonEvent`,
ensuring the event position is always current. `mouseWheelEvent(deltaX, deltaY, h, v)`
uses positive values for wheel-right/wheel-up; passing `-1` for `h` and `v` means the
last guest mouse position. `EventSink` turns wheel motion into `ROMlib_handleWheelEvent()`,
which posts ordinary mouse clicks on the responsible scroll bar (`src/osevent/wheel.cpp`).

**Refresh timer** (`src/vdriver/refresh.cpp`): a VBL-style periodic timer that fires at
the configured refresh rate (default ~60 Hz). On each tick it calls
`VideoDriver::requestUpdate()`, which schedules a `updateScreen` call on the GUI thread.

**Rootless mode**. QuickDraw draws into the guest framebuffer.
`windRootless.cpp` and `windFrontend.cpp` describe the visible windows and
damage. The ptOS front-end copies each window's pixels into its retained CDIS
surface and CUIS manages its native geometry, stacking and input.

## Source Files

| Path | Description |
|------|-------------|
| `src/vdriver/vdriver.h` | `Framebuffer`, `VideoDriver`, `IEventListener`, `EventSink` |
| `src/vdriver/vdriver.cpp` | Non-abstract VideoDriver helpers |
| `src/vdriver/dirtyrect.h` / `.cpp` | `DirtyRects` and `dirty_rect_accrue` |
| `src/vdriver/refresh.h` / `.cpp` | Refresh timer, `set_refresh_rate` |
| `src/vdriver/autorefresh.cpp` | Automatic screen refresh scheduling |
| `src/vdriver/eventsink.cpp` | `EventSink` implementation |
| `src/vdriver/eventrecorder.cpp` | Deterministic event recording/playback for tests |
| `src/config/front-ends/ptos/` | Native CUIS/CDIS front-end |
| `src/config/front-ends/headless/` | Headless front-end for command-line runs and tests |

## Important Data Structures

- **`Framebuffer`**: pixel buffer + geometry. Owned by `VideoDriver` and shared with
  the QuickDraw layer via low-memory globals that point into `Framebuffer::data`.
- **`DirtyRects::Rect`**: `{top, left, bottom, right}` in screen-pixel coordinates.
- **`vdriver_color_t`**: `{red, green, blue}` each 16-bit, for colour table entries
  passed to `updateScreen`.

## Key Functions / Methods

| Symbol | Description |
|--------|-------------|
| `dirty_rect_accrue(t,l,b,r)` | Record a modified rectangle |
| `DirtyRects::getAndClear()` | Retrieve and reset the dirty rect list |
| `captureARGB(rect, out)` | Copy a rectangle of the guest framebuffer out as ARGB8888; emulator thread only |
| `runOnEmulatorThread()` | Queue work for the emulator thread, drained at the next interrupt safe point |
| `EventSink::mouseWheelEvent()` | Marshal a host wheel event to `ROMlib_handleWheelEvent()` |
| `set_refresh_rate(hz)` | Change the screen refresh frequency |
| `PtosVideoDriver::setMode()` | Set the guest framebuffer dimensions and depth |
| `PtosVideoDriver::pollInput()` | Read CUIS input and update the guest event state |

## Design Notes / Gotchas

- **Thread safety**: `EventSink` is the only object in the video subsystem designed
  for cross-thread use. The `Framebuffer` pixel buffer is written exclusively on the
  emulator thread and read on the GUI thread; the dirty-rect list is the synchronisation
  mechanism between the two.
- **Minimum resolution**: `VDRIVER_MIN_SCREEN_WIDTH = 512`, `VDRIVER_MIN_SCREEN_HEIGHT = 342`
  (matching the original 512×342 Mac screen). Front-ends should reject smaller sizes.
- **Screenshots / agent control**: `VideoDriver::captureARGB()` copies raw guest
  pixels (no rootless hole mapping, no desktop dim) and is only ever called from
  an emulator-thread task, so geometry and pixels come from one point in guest
  execution. Input from the `--control` socket goes through `EventSink`, exactly
  like real input. See `docs/ai/2026-11-06-agent-control-design.md`.
- **`EventRecorder`**: records/replays raw input events for regression testing. When
  active it wraps `EventSink` and forwards events to the recorder before passing them
  on.
