# ParaMac for pt/OS

ParaMac runs classic Macintosh applications alongside GEM applications on the
ptOS desktop. It is derived from Executor 2000 and uses its ROM-free Toolbox
implementation and QuickDraw. Each Macintosh application runs in its own ptOS
process, with native windows and a shared desktop and menu bar through CUIS and
CDIS.

**ParaMac runs exclusively on ptOS.** For Linux, macOS, Windows and other
platforms, use [Executor 2000](https://github.com/autc04/executor).

Report ParaMac issues and follow the [implementation roadmap](https://github.com/kelihlodversson/pt-executor/issues)
in this repository.

License
-------

MIT-Style license, see COPYING.

The GPL-2.0-or-later cxmon monitor is excluded by default. See the [dependency
licenses](docs/ptos-m1.md#licenses) for the other components.

Credits
-------

Executor was originally developped at Abacus Research and Development, Inc (ARDI)
and initially released in 1990. In 2008, Clifford Matthews (https://github.com/ctm)
open-sourced Executor under a MIT license.
The original Executor credits read:

```
Bill Goldman - Browser, Testing
Mat Hostetter - Syn68k, Low Level Graphics, DOS port, more...
Joel Hunter - Low Level DOS Sound
Sam Lantinga - Win32 port
Patrick LoPresti - High Level Sound, Low Level Linux Sound
Cliff Matthews - this credit list (and most things not listed)
Cotton Seed - High Level Graphics, Apple Events, more...
Lauri Pesonen - Low Level Win32 CD-ROM access (Executor 2.1)
Samuel Vincent - Low Level DOS Serial Port Support
and all the engineers and testers who helped us build version 1.x

Windows Appearance:

The windows appearance option uses "Jim's CDEFs" copyright Jim Stout and the "Infinity Windoid" copyright Troy Gaul.

Primary Pre-Beta Testers:

Jon Abbott - Testing, Icon Design
Ziv Arazi - Testing
Edmund Ronald - Advice, Testing
K. Harrison Liang - Testing
Hugh Mclenaghan - Testing
Emilio Moreno - Testing, Spanish Translation + Keyboard, Icon Design
Ernst Oud - Documentation, Testing
```

After Executor's open-sourcing, C.W. Betts (https://github.com/MaddTheSane)
picked it up and ported the whole thing from plain C to C++.
Wolfgang Thaller (https://github.com/autc04) subsequently took over maintenance of Executor 2000.  Other contributors include:

  - David Ludwig (https://github.com/DavidLudwig) - Windows build fixes

## Building and running on pt/OS

ParaMac supports ptOS x32, ARMv7 and MMU-equipped m68k. CMake defaults to x32.
Use `cmake/ptos-arm.cmake` for ARMv7 or `cmake/ptos-m68k.cmake` for m68k.
The [SDK and build guide](docs/ptos-m1.md) covers the host generators, the SDK
and the x32 and ARMv7 cross-builds. The [m68k build guide](docs/ptos-m9.md)
covers the m68k SDK and native execution of Macintosh 68k code.

Build with `-DFRONT_ENDS="ptos;headless"` to get `paramac.app` for the
[rootless CUIS/CDIS frontend](docs/ptos-m3.md) and `paramac-headless.ttp` for
command-line runs. See the [desktop integration guide](docs/ptos-m7.md) for
TeraDesk file associations, application switching and the shared clipboard.

The repository also provides build-host source generators
(`PARAMAC_HOST_TOOLS_ONLY=ON`) and a headless development and test build
(`PARAMAC_HOST_DEVELOPMENT=ON`). With Nix, `nix build` builds the generators
and `nix develop` provides tools for development.

Overview
--------

### Git Submodules

Executor 2000 includes several git submodules, some to include third-party
libraries, and some which are maintained together with Executor.

#### Third party libraries:
- LMDB/lmdb (database library used for filesystem implementation)
- google/googletest
- vector-of-bool/cmrc (the CMake resource compiler, for embedding binaries)

#### Third party library forked with minor fixes and changes:
- autc04/cxmon (low-level debugger from the macemu project)
- autc04/lmdbxx (C++ wrapper for lmdb)

#### Components maintained along with Executor 2000:
- autc04/syn68k (68K emulator core)
- autc04/PowerCore (PowerPC emulator core)
- autc04/multiversal (classic MacOS API definitions plus generator scripts)

### Directories 

- `src/` - main source directory
- `res/` - files that are embedded into the executor binary
    (`System`, `Browser`, etc.)
- `tests/` - automated tests for regression testing and for figuring out how
    MacOS really works
- `packages/go/` - source code for the Browser application. Seems to not 
    exactly match the compiled  Browser binary, and I haven't been able to
    compile it yet.
- `packages/skel/` - System Folder and Freeware apps that used to be shipped
    with Executor.
- `docs/` - some extra documentation
- `docs/outdated/` - Outdated docs that might help understanding the past of
    Executor.
- `util/` - a collection of scripts and helper programs, all obsolete

### The "Multiversal Interfaces"

On classic MacOS, compilers would ship with an Apple-supplied package called
the "Universal Interfaces" that contained C header files for all APIs provided
by MacOS.

The `multiversal` repository, included as a git submodule, contains the
"Multiversal Interfaces", an open source reimplementation that is shared
between Executor 2000 and the Retro68 cross-compiler suite.

The directory `multiversal/defs` contains YAML files that describe (a subset
of) the MacOS API; the ruby scripts in `multiversal`, invoked from
`src/CMakeLists.txt`, generate the C++ headers and the trap entrypoint and
marshaller sources for Executor from those descriptions. You can find the C++
headers in `build/src/api`, the generated entrypoint sources in
`build/src/trap_entries` and the struct descriptions in `build/src/structdump`
after building ParaMac, but you should of course only edit the YAML
files they are generated from. 

There is a JSON schema describing the format of those YAML files in
`multiversal/multiversal.schema.json`. If you happen to be using Visual Studio
Code as your text editor, you can install the YAML extension from Red Hat and
add the following to your workspace settings (`.vscode/settings.json`), and
you'll get some autocompletion and automatic error squiggles as you type:

```json
    "yaml.schemas": {
        "multiversal/multiversal.schema.json": "multiversal/defs/*.yaml"
    }
```

### Inside `src/`

The following inherited layout notes describe Executor 2000 and may change as ParaMac evolves.

The code in `src/` is loosely organized into subdirectories. Each subdirectory
can contain both headers and source files. Some of these headers might be
intended for use from other files in the subdirectory only, while others might
be public. This should be systematically cleaned up at some point. Source files
that didn't fit into any subdirectory have been left at the top level. The
header files corresponding to those `.cpp` files can for historical reasons be
found in `include/rsys/`. I never found out what `rsys` stands for.

