# ParaMac on MMU pTOS/m68k

The m68k host build produces `paramac-headless.ttp` for the terminal and
`paramac.app` for the CUIS/CDIS desktop. It supports syn68k and direct CPU execution for 32-bit Macintosh 68k
applications. PowerPC code runs through PowerCore. Both guest CPUs
and the Toolbox share the same Macintosh RAM and low-memory globals.

Use the [host generators](ptos-m1.md#build-host-generators) and install
`ptos-sdk-m68k` and `ptos-cxx-m68k` from the
[SDK 1.0.7 release](https://github.com/kelihlodversson/pTOS-toolchain/releases/tag/v1.0.7).
Use the public headers from the revision of pTOS that CI builds.

```sh
cmake -S . -B build/ptos-m68k -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/ptos-m68k.cmake \
  -DPTOS_SDK_ROOT=/opt/ptos/m68k \
  -DPTOS_NATIVE_INCLUDE_DIR=/path/to/ptos/include \
  -DPARAMAC_HOST_TOOLS_DIR="$PWD/build/host-tools/install/bin" \
  -DFRONT_ENDS="ptos;headless"
cmake --build build/ptos-m68k --target executor-ptos executor-headless
```

CI uses QEMU `virt` with a 68040 and the `virt-m68k-desktop` kernel
configuration. The headless test launches a 68k application, checks Toolbox
calls and exit status, then launches a PowerPC PEF. The PEF checks a
big-endian memory access and calls `SysBeep` through a CFM import. The
desktop tests exercise independent Mac and GEM windows, the legacy
framebuffer, input, menus, and the native TeraDesk document association.

## Macintosh memory on pTOS

On m68k, ARM and x32, ParaMac links above the guest RAM range and tries
to place Macintosh RAM at virtual address zero using a private anonymous
`Mmap` with `MAP_FIXED_NOREPLACE`. The process owns the backing, including
the page containing Macintosh globals such as `KeyMap` at `0x174`.
`LM()`, syn68k and PowerCore use the same bytes. An older kernel or a
guest size that does not fit the low window uses the translated layout.
The kernel still requires a nonzero buffer address for file I/O.
[pTOS #1232](https://github.com/kelihlodversson/ptOS/issues/1232)

## Direct 68k guest execution

Run a 32-bit clean Macintosh application directly on an MMU m68k host
with `paramac.app --native-68k app.bin` or `paramac-headless.ttp --native-68k app.bin`.
This mode requires the identity
mapping. Use it with applications you trust because the Macintosh code
runs in ParaMac's own pTOS process. The default 68k backend is syn68k.

The native entry restores the Macintosh D and A registers, user stack
and condition codes. pTOS redirects A-line exceptions through
`Psetunimpl`. ParaMac passes the captured state to the existing
Toolbox dispatcher, then resumes at the guest continuation. Executable
A-line stubs let guest code call returned Toolbox function pointers
and return to the host. syn68k still executes guest glue stored in the
host image. Loaded CODE resources and the A5 jump table
use the m68k mixed code/data page protection because the classic Mac
layout places writable data beside instructions. Virtual timer events
are dispatched when execution returns to the host at a Toolbox or
callback boundary. Use syn68k for code that relies on privileged
instructions or other emulated CPU behavior. [pTOS trap ABI](https://github.com/kelihlodversson/ptOS/blob/c979882f4a6d9cbac67116b2fe26170a9960d5ba/doc/psetunimpl.txt)

The QEMU headless fixture on m68k reads and writes `KeyMap` with
absolute-short instructions and invokes `SysBeep` through the address
returned by `GetToolTrapAddress`. It also exercises `Delay`,
`ExitToShell` and the separate PowerPC CFM launch.
