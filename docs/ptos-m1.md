# ParaMac on pTOS x32

The default CMake configuration selects the native pTOS x32 target and its
headless frontend. ARM, native m68k, and the CUIS/CDIS frontend belong to later
milestones. Use [Executor 2000](https://github.com/autc04/executor) for hosted
runtime builds.

## Build-host generators

Use a native C and C++20 compiler and CMake 3.18 or newer. The runtime build
also runs Ruby with Psych (YAML), Perl and Bison on the build host. The pinned
submodules contain the CPU models, interface definitions, and resource compiler.

```sh
git submodule update --init --recursive
cmake -S . -B build/host-tools -DPARAMAC_HOST_TOOLS_ONLY=ON
cmake --build build/host-tools --parallel
cmake --install build/host-tools --prefix "$PWD/build/host-tools/install"
```

This builds the native map and QuickDraw table generators, syn68k's `syngen`
and PowerCore's `powergenerator`. The target build invokes those executables
from `PARAMAC_HOST_TOOLS_DIR` and runs the script generators with the build-host
interpreters. The generated CPU tables, Multiversal headers and Toolbox
marshallers are compiled by the target compiler. Set `TWENTYFOUR` and
`SYN68K_NONDIRECT` consistently in the two build trees if overriding their
defaults. CMake 4.x may require `-DCMAKE_POLICY_VERSION_MINIMUM=3.10` in the
runtime or host-test tree for older submodule CMake files.

## Cross-build status

The SDK baseline checked here is [pTOS SDK 1.0.3](https://github.com/kelihlodversson/pTOS-toolchain/releases/tag/v1.0.3)
with GCC 16.2.0 and GNU Binutils 2.45. Its x32 package supplies a native C
compiler, startup files and libcmini. It lacks `g++`. The
[pTOS-toolchain source revision c68b2b0](https://github.com/kelihlodversson/pTOS-toolchain/commit/c68b2b0)
adds freestanding C++ compilation and explicitly disables libstdc++ and
threads. ParaMac requires a hosted C++20 library with exceptions and
unwinding for `ExitToShell`. A native C ELF built with SDK 1.0.3 booted and
returned to EmuCON under QEMU. The ParaMac configure check currently stops
before compiling the runtime.

Once a compatible C++ runtime and the adapters below are available, build
with the SDK prefix and native tools from separate directories.

```sh
cmake -S . -B build/ptos-x32 \
  -DPTOS_SDK_ROOT=/path/to/ptos-x32-sdk \
  -DPARAMAC_HOST_TOOLS_DIR="$PWD/build/host-tools/install/bin"
cmake --build build/ptos-x32 --parallel
```

The SDK prefix contains `bin/x86_64-unknown-ptos-elfx32-gcc` and its matching
`g++`. The prefix can be omitted when both drivers are on `PATH`. CMake
checks `__ptos__` and the x86-64 ILP32 ABI and links a C++20 exception probe.
The compiler's sysroot and any target dependency prefixes supplied via
`CMAKE_FIND_ROOT_PATH` are used for headers and libraries. For M1, the
intended output is `build/ptos-x32/paramac.elf`.

### Runtime dependencies

| Area | Remaining work for x32 |
| --- | --- |
| C++20 / startup | Supply the hosted target C++ library and ABI runtime. Verify global constructors, TLS and exceptions across the generated trap dispatch and CPU interpreter. |
| Threads and timers | The pTOS entry path runs the emulator on the initial thread. The inherited emulator still uses synchronization and framebuffer workers, plus `pthread_sigmask`, `setitimer` and `sigsuspend` in `src/time/syncint.cpp`. The SDK lacks their pthread and signal headers. Map this to pTOS timer and interrupt delivery, including guest idle and busy-loop behavior. |
| Guest memory | Validate the x32 process image, stack and heap against syn68k and `src/mman/mman.cpp` guest-address translation. The SDK lacks the `sys/mman.h` and fault-signal interfaces used by hosted paths. Use the pTOS mapping ABI where required and test guest-memory faults separately. |
| Filesystem | Route paths, directory enumeration, file identity, and fork I/O through libcmini/GEMDOS. Boost.Filesystem and Boost.Program_options still require target builds. Verify case and path handling, MacBinary or AppleDouble metadata, writable configuration folders, and the File Manager on a native volume. |
| Hosted subsystems | Select pTOS adapters or build out hosted serial, MacTCP sockets, fault diagnostics and print spool calls. The headless renderer already supplies a memory framebuffer. |
| Persistent file IDs | `PARAMAC_ENABLE_LMDB=OFF` uses session-only IDs for LocalVolume and is the pTOS default. HFS stores CNIDs in its catalog independently. Use a persistent backend with LocalVolume for workloads that reopen aliases or file-ID references across launches. An LMDB port needs its file mapping, locking, and durability primitives. |

Both guest CPU cores stay enabled in M1. syn68k uses its portable interpreter
and its existing `SYN68K_NONDIRECT` switch. `TWENTYFOUR` selects 24-bit guest
addressing for memory-constrained builds. Host networking and the GPL monitor
are opt-in via `PARAMAC_ENABLE_CONTROL` and `PARAMAC_ENABLE_CXMON` respectively.
The host-side CTest suite is opt-in via `PARAMAC_HOST_DEVELOPMENT` or
`PARAMAC_BUILD_TESTS`.

## Test direct launch

The test app is generated by [tests/headless_smoke.py](../tests/headless_smoke.py).
Its MacBinary resource fork contains original 68k code that calls the Toolbox
trap `SysBeep(1)`, then `ExitToShell()`. It requires no Apple ROM, headers or
compiler.

```sh
python3 tests/headless_smoke.py --write-fixture SMOKE.BIN
```

For target acceptance, add the fixture and native ELF to a writable FAT disk
image for a pTOS x86-64 QEMU/OVMF boot. See the upstream
[pTOS x86-64 boot script](https://github.com/kelihlodversson/pTOS/blob/9c9f0df9d/tools/ci-x86_64-boot.sh)
for the machine and firmware configuration. Verify ELF32, machine x86-64, and
program type EXEC with the SDK's `readelf -h`. From EmuCON, launch with
`PARAMAC.ELF --headless --logtraps --logtraps-filter SysBeep,ExitToShell SMOKE.BIN`.
The test requires both guest trap records in order, exit status 0 and a return
to EmuCON. Also check that missing, non-application and damaged input exits
with an error without opening a chooser. This test remains pending on pTOS.

For regression coverage during the port, the host test runs the same fixture
and checks successful and rejected launches. It needs Python 3 and the Boost
Filesystem and Program_options development libraries.

```sh
cmake -S . -B build/host-test -DPARAMAC_HOST_DEVELOPMENT=ON -DFRONT_ENDS=headless
cmake --build build/host-test --parallel
ctest --test-dir build/host-test -LE xfail --output-on-failure
```

## Licenses

| Dependency | License or provenance |
| --- | --- |
| ParaMac / Executor, syn68k, Multiversal | MIT-style terms in `COPYING`, `syn68k/COPYING` and `multiversal/COPYING`. Review the embedded resource notices in `res/about/` as well. |
| PowerCore | The pinned source has no standalone license notice. Confirm redistribution terms with the author before distributing a combined binary. |
| cxmon | GPL-2.0-or-later, `cxmon/COPYING`. It is excluded by default. Enabling it links the monitor into ParaMac and builds the cxmon-based disassembler. |
| LMDB and lmdbxx | OpenLDAP Public License and Unlicense respectively. See `lmdb/libraries/liblmdb/LICENSE` and `lmdbxx/UNLICENSE`. |
| Boost | Boost Software License 1.0. The optional MCP tool also depends on libpng under the PNG Reference Library license. |
| CMakeRC, GoogleTest | MIT and BSD-3-Clause respectively in their submodules. GoogleTest is used by host tests. |
| GCC runtime and libcmini | The SDK package contains the GCC Runtime Library Exception and the LGPL-2.1 text for libcmini. See the [toolchain license](https://github.com/kelihlodversson/pTOS-toolchain/blob/c68b2b0/COPYING) and the [pinned libcmini source](https://github.com/kelihlodversson/libcmini/tree/c85f67a52679b68782c49fd967732d14bfe87841). |
