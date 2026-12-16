# ParaMac rootless windows on pTOS

Build the [host generators and SDK 1.0.7 toolchain](ptos-m1.md) first.
The CUIS and CDIS headers in the
[CI-pinned pTOS checkout](https://github.com/kelihlodversson/pTOS/tree/610d684f3b48708aa1cc0b70cb7dd98804f0ae9c)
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
`paramac.elf` on a pTOS drive and pass a Macintosh application path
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

QuickDraw's guest screen remains an in-memory drawing source for M3. The
frontend copies visible damaged spans into each retained surface, excluding
higher guest windows. CDIS handles occlusion by native peers. The guest
screen is never presented as a host window. Drawing independently of guest
occlusion, including repainting newly revealed content without the guest
screen, is tracked in M4.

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
at overlapping screen coordinates. It samples the stages for hide, show,
move, resize, disposal, guest exit and GEM cleanup. Pass
`--screenshot /path/to/scene.ppm` to `tests/ptos_rootless.py` to save the
verified three-window scene. Use the [CI workflow](../.github/workflows/build.yml)
for the kernel, GEM peer and runner commands.
