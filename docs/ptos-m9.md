# ParaMac on pt/OS m68k with an MMU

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
configuration. The headless test launches the 68k slice of a fat application,
checks Toolbox calls and exit status, then launches a PowerPC-only PEF. The PEF checks a
big-endian memory access and calls `SysBeep` through a CFM import. The
desktop tests exercise independent Mac and GEM windows, the legacy
framebuffer, input, menus, and the native TeraDesk document association.

## Macintosh memory on pt/OS

On m68k, ARM and x32, ParaMac links above the guest RAM range and tries
to place Macintosh RAM at virtual address zero using a private anonymous
`Mmap` with `MAP_FIXED_NOREPLACE`. The process owns the backing, including
the page containing Macintosh globals such as `KeyMap` at `0x174`.
`LM()`, syn68k and PowerCore use the same bytes. An older kernel or a
guest size that does not fit the low window uses the translated layout.
The kernel still requires a nonzero buffer address for file I/O.
[pTOS #1232](https://github.com/kelihlodversson/ptOS/issues/1232)

## Direct 68k guest execution

On MMU m68k, `paramac.app app.bin` and `paramac-headless.ttp app.bin` run
32-bit clean Macintosh 68k code directly when the identity mapping is available.
Use this mode with applications you trust because their code runs in ParaMac's
own pTOS process. Pass `--emulate-68k` to use syn68k for compatibility, or
`--native-68k` to require the identity mapping at startup.

A fat application with classic 68k `CODE` resources and a PowerPC CFM
fragment starts from its 68k code. PowerPC-only applications use PowerCore.
Pass `--ppc` to explicitly select the PowerPC fragment of a fat application.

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

The 68k slice of the QEMU headless fixture reads and writes `KeyMap` with
absolute-short instructions and invokes `SysBeep` through the address
returned by `GetToolTrapAddress`. It also exercises `Delay` and `ExitToShell`.
A second launch of the fat fixture verifies `--emulate-68k`.
