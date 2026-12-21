# Logical QuickDraw screen on pt/OS

The main QuickDraw device already points at the process-local frame buffer.
Using that memory for M8 preserves the `screenBits`, `ScrnBase`, main PixMap,
and display-memory aliases used by existing code. See [the application
contract](../ptos-m8.md).

The raster bridge tracks one last-synchronized image and one desktop image
in the existing guest pixel format. Window Manager snapshots supply the
ordering and exact structure/content regions. Per-row spans assign ownership
once per layout change. Updating a window projects only its damaged spans.
The unchanged full-screen polling path is a single memory comparison.
Event loops scan at most once per 16 ms. Layout changes and QuickDraw
can synchronize immediately.
Projection copies aligned spans in bulk. Packed edges use the same pixel
helpers as the retained rasters so a byte can straddle two owners.

The write path compares the current screen against that last image. Before a
layout operation starts, differences belong to the old layout. Imports are
deferred during nested layout drawing, then the publisher projects the new
layout as a unit. Drawing into a retained raster synchronizes the relevant
rectangle first so a CopyBits source or destination transfer mode can read
pending stores. Menu spans are left available to QuickDraw for menu
save/restore. Their geometry blocks the import from reaching window rasters.
The CDIS publisher continues to read each window's own retained raster.
