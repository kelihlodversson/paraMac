# ParaMac on pTOS x32 and ARM

M1 develops headless ParaMac for x86-64 x32 and ARMv7-A in parallel. CMake
selects x32 by default and provides a toolchain file for ARM. M9 covers native
m68k and the CUIS/CDIS frontend is tracked separately. Use
[Executor 2000](https://github.com/autc04/executor) for hosted runtime builds.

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

[pTOS SDK 1.0.6](https://github.com/kelihlodversson/pTOS-toolchain/releases/tag/v1.0.6)
is the baseline for both targets. It uses GCC 16.2.0, GNU Binutils 2.45
and pt/libc. The hosted C++ component supplies static libstdc++, libsupc++
and libm. SDK 1.0.6 provides native threads and TLS, monotonic timing,
and `std::filesystem` integration.

| Target | Debian packages (matching versions) | Default SDK prefix | CMake toolchain |
| --- | --- | --- | --- |
| x32 | `ptos-sdk-x86-64`, `ptos-cxx-x86-64` | `/opt/ptos/x86_64` | `cmake/ptos-x32.cmake` |
| ARM | `ptos-sdk-arm`, `ptos-cxx-arm` | `/opt/ptos/arm` | `cmake/ptos-arm.cmake` |

The ParaMac build also needs the platform adapters and target dependencies
listed below. Use distinct build directories for x32 and ARM. This command
shows ARM using the SDK's default hard-float ABI.

```sh
cmake -S . -B build/ptos-arm \
  -DCMAKE_TOOLCHAIN_FILE=cmake/ptos-arm.cmake \
  -DPTOS_SDK_ROOT=/opt/ptos/arm \
  -DPARAMAC_HOST_TOOLS_DIR="$PWD/build/host-tools/install/bin"
cmake --build build/ptos-arm --parallel
```

For x32, use `build/ptos-x32`, `cmake/ptos-x32.cmake`, and the x32 SDK prefix
from the table. The prefix can be omitted when both target drivers are on
`PATH`. CMake verifies the pTOS ABI and links its C++20 probe using exceptions,
threads, TLS, a monotonic clock and filesystem operations. It searches the
compiler's sysroot and any target dependency prefixes supplied via
`CMAKE_FIND_ROOT_PATH`. The intended output is `paramac.elf` in the selected
build directory.

### Runtime dependencies

| Area | Remaining work for x32 and ARM |
| --- | --- |
| C++20 / startup | Use the SDK's default native ELF vector entry with a C-linkage `main`. Verify global constructors and exception unwinding through ParaMac's generated trap dispatch and CPU interpreter. |
| Threads and timers | The pTOS entry path runs the emulator on the initial thread. The inherited emulator still uses synchronization and framebuffer workers, plus `pthread_sigmask`, `setitimer` and `sigsuspend` in `src/time/syncint.cpp`. Adapt timer and interrupt delivery to pTOS, including guest idle and busy-loop behavior. Use the SDK's pthread and monotonic clock support where applicable. |
| Guest memory | Validate each target's process image, stack and heap against syn68k and `src/mman/mman.cpp` guest-address translation. The SDK lacks the `sys/mman.h` and fault-signal interfaces used by hosted paths. Use the pTOS mapping ABI where required and test guest-memory faults separately. |
| Filesystem | Route paths, directory enumeration, file identity, and fork I/O through the native filesystem interfaces. The core uses `std::filesystem` and the standard C++ stream library. Verify case and path handling, MacBinary or AppleDouble metadata, writable configuration folders, and the File Manager on a native volume. |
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
image for each pTOS QEMU boot. Use a kernel and EmuCON with native ELF vector
entry, managed threads, and TLS, as in the
[SDK runtime test fixture](https://github.com/kelihlodversson/pTOS/tree/cd651cbde6167a737a28c1fc3f4f65c225a850a0).
The [SDK QEMU runner](https://github.com/kelihlodversson/pTOS-toolchain/blob/v1.0.6/tests/cxx-qemu.py)
shows the x32 UEFI PC and ARM Cortex-A7 `virt` configurations. Verify ELF32,
the corresponding machine type, and program type EXEC with the SDK's
`readelf -h`. From EmuCON, launch with
`PARAMAC.ELF --headless --logtraps --logtraps-filter SysBeep,ExitToShell SMOKE.BIN`.
The test requires both guest trap records in order, exit status 0 and a return
to EmuCON. Also check that missing, non-application and damaged input exits
with an error without opening a chooser. This test remains pending on pTOS.

For regression coverage during the port, the host test runs the same fixture
and checks successful and rejected launches. The test driver needs Python 3.

```sh
cmake -S . -B build/host-test -DPARAMAC_HOST_DEVELOPMENT=ON -DFRONT_ENDS=headless
cmake --build build/host-test --parallel
ctest --test-dir build/host-test -LE xfail --output-on-failure
```

## Continuous integration

[ParaMac CI](../.github/workflows/build.yml) uses Linux build hosts. The headless
regression runs the 68k launch fixture and the CTest suite with LMDB enabled
and disabled. The x32 and ARM jobs install checksummed SDK 1.0.6 Debian
packages, configure ParaMac, link the hosted C++20 probe and generate the
Toolbox, QuickDraw and both guest CPU sources with native tools.

After installing the host generators, reproduce the CI checks with Ninja
using the toolchain and SDK prefix for either target.

```sh
target=arm
sdk_prefix=/opt/ptos/arm
cmake -S . -B "build/ptos-$target" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="cmake/ptos-$target.cmake" \
  -DPTOS_SDK_ROOT="$sdk_prefix" \
  -DPARAMAC_HOST_TOOLS_DIR="$PWD/build/host-tools/install/bin"
cmake --build "build/ptos-$target" --target paramac-generated-sources \
  syn68k/runtime/syn68k.c PowerCore/generated.interpret1.h
```

Full configuration now succeeds on both targets. Compilation first stops in
syn68k because the SDK lacks the `signal.h` interface used by its interrupt
state. The native Macintosh application test in QEMU remains pending.

## Licenses

| Dependency | License or provenance |
| --- | --- |
| ParaMac / Executor, syn68k, Multiversal | MIT-style terms in `COPYING`, `syn68k/COPYING` and `multiversal/COPYING`. Review the embedded resource notices in `res/about/` as well. |
| PowerCore | The pinned source has no standalone license notice. Confirm redistribution terms with the author before distributing a combined binary. |
| cxmon | GPL-2.0-or-later, `cxmon/COPYING`. It is excluded by default. Enabling it links the monitor into ParaMac and builds the cxmon-based disassembler. |
| LMDB and lmdbxx | OpenLDAP Public License and Unlicense respectively. See `lmdb/libraries/liblmdb/LICENSE` and `lmdbxx/UNLICENSE`. |
| Standalone Asio, nlohmann/json and libpng | The optional control tools use Asio (BSL-1.0) and nlohmann/json (MIT). The MCP client also uses libpng under the PNG Reference Library license. |
| CMakeRC, GoogleTest | MIT and BSD-3-Clause respectively in their submodules. GoogleTest is used by host tests. |
| GCC runtime, pt/libc and libm | The SDK carries the GCC Runtime Library Exception and pt/libc's LGPL-2.1-or-later license. The hosted C++ component also includes Newlib's math library and its license notices. See the [SDK packaging guide](https://github.com/kelihlodversson/pTOS-toolchain/blob/v1.0.6/packaging/README.md) and [pinned pt/libc source](https://github.com/kelihlodversson/pt-libc/tree/8e3ffa4487ea9aac33d404fc9abe43beb26d0154). |
