# ParaMac rootless windows on pt/OS

Build the [host generators and SDK 1.0.7 toolchain](ptos-m1.md) first.
The CUIS and CDIS headers in the
[CI-pinned ptOS checkout](https://github.com/kelihlodversson/pTOS/tree/610d684f3b48708aa1cc0b70cb7dd98804f0ae9c)
provide the bindings until they are packaged in the SDK. Use the same
revision for the kernel and headers.

```sh
cmake -S . -B build/ptos-arm -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/ptos-arm.cmake \
  -DPTOS_SDK_ROOT=/opt/ptos/arm \
  -DPARAMAC_HOST_TOOLS_DIR="$PWD/build/host-tools/install/bin" \
  -DPTOS_NATIVE_INCLUDE_DIR=/path/to/ptos/include \
  -DFRONT_ENDS="ptos;headless"
cmake --build build/ptos-arm --target executor-ptos executor-headless
```

For x32, select `cmake/ptos-x32.cmake` and `/opt/ptos/x86_64`. Put
`paramac.app` on a ptOS drive and pass a Macintosh application path
in a desktop session with CDIS scanout enabled. The native executable
also accepts `--headless`. A build with only `headless` remains the default.

## Window and surface ownership

ParaMac creates one default CUIS endpoint in the native application process.
Each visible application window, dialog and palette gets one CUIS window
and a shared CDIS mapping. The create call returns the private handle used for
mutations. The public identifier is used to inspect global stacking. Hide
keeps the existing backing, and close destroys the window and releases its
mapping and descriptor. Session teardown releases remaining kernel refs,
including on process exit or fault. ParaMac links directly to the kernel
bindings. The independent GEM client in the test uses libaes and libvdi.

The backing has top-down, 64-byte-aligned rows and XRGB8888_LE pixels in
B, G, R, X byte order. A move keeps the backing. A resize allocates, maps
and populates a replacement before committing the new binding and geometry
under the CUIS display lock. Failure keeps the previous binding and geometry.
The frontend retries on subsequent guest updates. The host tests exercise
allocation, binding and configure failures with an instrumented backend.

QuickDraw paints each window into its own guest-format PixMap. The port
keeps its logical screen origin and Macintosh clipping rules. The raster
origin is relative to the window's content and includes its WDEF frame.
Standard drawing, WDEF callbacks and `CopyBits` resolve their target before
writing pixels. `CopyBits` can read an obscured window without sampling the
window in front of it. Offscreen GWorlds keep their own devices and pixels.

Window Manager operations publish damage after their nested drawing
completes. The frontend converts damaged areas from the corresponding
window's indexed, RGB555 or RGB888 storage into its CDIS mapping. Move and
hide preserve the pixels. Resize preserves the overlap in content
coordinates and initializes the newly allocated area with the window
background. Palette updates repaint the affected mappings and depth
changes convert the retained pixels. CDIS applies physical occlusion and
composes the surfaces with native windows. See [the legacy framebuffer
contract](ptos-m8.md) for direct access to the guest screen.

CUIS currently provides global show and raise operations. ParaMac raises a
new guest front only if its previous front window still leads the global
stack. Inserting a window at an arbitrary relative position among native
peers needs a CUIS API. Shaped windows currently occupy rectangular bounds.
Menu bars, pull-downs and drag outlines lack native surfaces in M3.
Input and control routing are tracked in M5, and menu integration in M6.

## QEMU regression

CI uses the desktop kernel configurations on x32 and ARM. It boots a
native GEM peer that launches the same generated Macintosh application.
The QMP test checks the red and blue Macintosh windows and green GEM window
at overlapping screen coordinates, including a patch copied from the window
below. It samples hide, show, move, resize and a 32-to-16-bit depth change
without asking the application to repaint the retained pixels. It also checks
disposal, guest exit and GEM cleanup. Pass
`--screenshot /path/to/scene.ppm` to `tests/ptos_rootless.py` to save the
verified three-window scene. Use the [CI workflow](../.github/workflows/build.yml)
for the kernel, GEM peer and runner commands.
