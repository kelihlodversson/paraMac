# ParaMac legacy framebuffer

The pTOS front-end exposes one logical Macintosh screen through QuickDraw.
The bitmap contains the guest desktop, visible Macintosh windows in guest
stacking order, and Macintosh menu pixels. Native GEM and TeraDesk windows and
the host pointer are outside that image. The pTOS compositor still receives
independent window surfaces.

| Guest access | Behaviour |
| --- | --- |
| `GetMainDevice()->gdPMap` and `GetPixBaseAddr` | Read or write the logical screen at its current depth. Mask the PixMap's `rowBytes` with `0x3fff` to obtain the stride. Use the Macintosh pixel order. |
| QuickDraw `screenBits.baseAddr` and low-memory `ScrnBase` | Alias the same screen memory. The legacy `screenBits.rowBytes` is nominally monochrome. Use the main PixMap for the physical stride at colour depths. |
| `CopyBits` with `screenBits` or the main display PixMap | Uses screen coordinates and the display format for that operand. A screen source sees the frontmost guest pixels. Screen destinations update the visible window content they touch. Source and destination windows still use their own port coordinates, including when a source window is obscured. |
| Window-port `GetPixel` and `GetCPixel` | Read the owning raster, including the window's hidden content. |

Direct stores are reconciled at event polling and by the emulator's 100 ms
refresh task. They are also reconciled before changes to window geometry,
visibility or stacking and in the area that ordinary QuickDraw will use.
Program order is preserved for a direct store followed by a QuickDraw read
or draw of that area. Explicit screen-destination copies reconcile their
destination immediately. Window contents and the logical screen are kept in
the same pixel format at 1, 2, 4, 8, 16 and 32 bits per pixel.

Each screen coordinate belongs to the frontmost guest surface covering it.
A changed pixel in visible window content updates that window alone. A window
frame blocks writes from reaching a window underneath. The menu bar and
open menus retain their normal QuickDraw painting and save/restore paths.
Updates to exposed guest desktop pixels remain in the logical screen and
have no native desktop surface. Moving, hiding or closing a window restores
the underlying guest pixels.

A raw store carries no port identity. Screen-coordinate writes cannot target
hidden window content or use the current port's clip region. Applications that
require per-window pixels should draw through QuickDraw or a GWorld. Updates
between samples can coalesce. Program code must reacquire screen pointers
and geometry after a display mode change. Applications that depend on a
hardware scanout, on direct display outside windows, or on native windows
appearing in Macintosh screen captures remain outside this support.

## Verification

`tests/ptos_rootless.py` runs the same original 68k application on x32 and
ARMv7. It checks logical screen reads under a foreign GEM window, raw 32-bit
stores, both directions of screen `CopyBits`, preserved hidden pixels, a
write immediately followed by HideWindow, RGB555 writes after switching to
16-bit, and a raw 1-bit write through `screenBits`. The host suite checks
window ownership at a packed-byte boundary shared by two windows and a frame.
