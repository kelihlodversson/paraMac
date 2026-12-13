# pt-executor / ParaMac

ParaMac is a rootless-first Classic Macintosh application personality for [pTOS](https://github.com/kelihlodversson/pTOS), derived from [Executor 2000](https://github.com/autc04/executor). It aims to run Classic Macintosh applications alongside GEM applications on the same desktop, using CUIS for window management and input and CDIS for composition, while retaining Executor's ROM-free Toolbox implementation and QuickDraw.

## Project scope

- pTOS is the only supported runtime platform. For Linux, macOS, Windows or other platforms, use the [parent Executor 2000 project](https://github.com/autc04/executor).
- This is an independently evolving downstream fork. Contributing new features upstream is not a project goal, and maintaining upstream-compatible interfaces or non-pTOS runtime builds is not a requirement.
- Existing host-specific frontends and dependencies may be simplified or removed as appropriate. Build-host generators and useful host-side tests may remain development tools.
- Rootless integration is the primary architecture: independent Macintosh windows, retained CDIS backing stores, a shared desktop and menu bar, and one Macintosh application per pTOS process. An enclosing emulator desktop is not required.
- Macintosh 68k and PowerPC are guest architectures, distinct from supported pTOS host architectures.

The pTOS port is planned and under development; inherited Executor functionality is not a claim that the corresponding feature already works on pTOS. See the [implementation roadmap](https://github.com/kelihlodversson/pt-executor/issues) for milestones and report pTOS-specific issues here.

The original Executor project is available at [ctm/executor](https://github.com/ctm/executor). Executor 2000 is maintained separately at [autc04/executor](https://github.com/autc04/executor).

License
-------

MIT-Style license, see COPYING.

The cxmon monitor, on which Executor's new built-in debugger is based,
is released under GPL v2+, so you are essentially bound by the GPL's terms
for all of Executor; however, cxmon is an optional component, which can easily
be removed should a non-copyleft version of Executor be needed.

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

Building and Running
--------------------

The native pTOS cross-build and headless execution workflow is tracked in [M1](https://github.com/kelihlodversson/pt-executor/issues/1). x32 is the initial target; ARM and native m68k support are planned in [M9](https://github.com/kelihlodversson/pt-executor/issues/9).

Initialize the source dependencies with:

```sh
git submodule update --init --recursive
```

The target toolchain and build-host generators must be kept separate. The inherited build system uses C++20, CMake, Ruby, Perl and Bison, along with other dependencies that will be reviewed as part of the pTOS port. Native pTOS build and installation instructions will be documented as the implementation progresses.

For existing Executor builds on Linux, macOS or Windows, including Qt, SDL, X11, Wayland and Nix instructions, refer to the [parent project documentation](https://github.com/autc04/executor).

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
- `docker/` - used for CI on azure-pipelines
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
once you've built Executor 2000, but you should of course only edit the YAML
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

