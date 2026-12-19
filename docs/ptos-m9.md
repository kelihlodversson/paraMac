# ParaMac on MMU pTOS/m68k

The m68k host build produces a native pTOS ELF for the headless and
CUIS/CDIS frontends. It runs 68k Macintosh code through syn68k and PowerPC
code through PowerCore. Both cores share the existing translated
Macintosh address space, including its low-memory globals and Toolbox
callbacks.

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

## Direct 68k guest execution

Direct execution of Macintosh instructions remains part of
[M9](https://github.com/kelihlodversson/pt-executor/issues/9). pTOS exposes
process-local A-line dispatch through
[`Psetunimpl`](https://github.com/kelihlodversson/pTOS/blob/beb1cdc614ff7d2f452081badde91008623a8867/doc/psetunimpl.txt).
Its user handler can forward Macintosh traps to ParaMac. Regular
68k memory instructions also access absolute low-memory addresses such as
`KeyMap` at `0x174`. The current public pTOS mapping ABI starts its
m68k private low window at `0x6000`. The range holding those Macintosh
globals is reserved for the kernel and null guard. The interpreter keeps
these globals in process-owned backing through its address translation.
A direct backend needs an equivalent private guest view and a strategy for
entering executable guest code and returning through Toolbox callbacks.
