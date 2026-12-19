# ParaMac desktop integration

## Installation and launch

Build the pTOS frontend for x32 or ARMv7 using [the SDK instructions](ptos-m1.md).
Install the matching `paramac.elf` as `PARAMAC.PRG` so TeraDesk and libaes
classify the native ELF executable as a graphical application. Each launch
starts a pTOS process running one application. For example, from a pTOS
command shell:

```text
C:\PARAMAC.PRG C:\MAC\PAINT.BIN "C:\ART\Sketch 1.MPT"
```

The first path must refer to a Macintosh application or MPW tool. Following
paths name documents. An application with high-level event support receives
`aevt/odoc` with a list of Macintosh file specifications. Older applications
can read the same startup files through `CountAppFiles` and `GetAppFiles`.
Invalid application or document paths are reported on stderr with exit status
1. Document associations start a new process for each invocation.

In TeraDesk's **Set applications** dialog, install `C:\PARAMAC.PRG` as a
multitasking GEM application. Leave **ARGV** off with the pinned libaes and
keep the expanded command within the classic 125-byte TeraDesk command tail.
Use these command lines and document masks:

| What to open | Command line | Example document mask |
|---|---|---|
| A packaged Macintosh application | `%f` | `*.BIN` for a collection reserved for MacBinary applications |
| A document in a given Macintosh application | `C:\MAC\PAINT.BIN %f` | `*.MPT` |

`%f` expands to the selected full path, including any needed quoting.
Choose masks that match the actual packaging. To install multiple command
lines, give each installation its own executable name, such as `MACPAINT.PRG`
for the document handler.

Set **Local environment** to `HOME=C:\` when running TeraDesk under ParaTOS
with an inherited classic environment that libaes rejects. This supplies an
explicit launch environment. Use the desired home path if ParaMac should
store its settings elsewhere.

Keep MacBinary and AppleSingle containers intact. For AppleDouble files, keep
the data file and its `._name` or `%name` companion together. Pass the data
file's path to ParaMac. The LocalVolume adapter reads the resource fork and
Finder type and creator from the container or companion. HFS volumes use the
existing image adapter and Macintosh volume paths. Preserve companions when
moving files with host or GEM file tools.

## Switching and quitting

ParaMac publishes the guest application name on its CUIS endpoint using the
eight-byte GEM application label convention. Standard libaes
`appl_search` can list it and `appl_control(APC_TOP)` raises its windows
through CUIS. The AES application ID identifies the endpoint independently of
the pTOS PID. Broad GEM messaging and the AV protocol remain unsupported.

ParaMac participates in pTOS's coordinated `AP_TERM` shutdown. At the guest
event loop it sends the application's Quit Apple Event, which lets the
application handle unsaved work. A handler that calls `ExitToShell` completes
normal process shutdown and removes the CUIS endpoint and windows. A missing
handler, a busy modal interaction, or a handler that returns with the process
still running produces a shutdown refusal. For older applications, use the
application's own Quit command.

## Text clipboard

Choose a writable GEM scrap directory with a GEM application's `scrp_write`
setting. ParaMac and GEM share its `SCRAP.TXT`. ParaMac exports Macintosh
`TEXT` as Atari ST bytes with CRLF line endings, converting through Unicode.
It imports GEM CRLF, LF and CR as Macintosh CR. Characters unavailable in the
destination encoding become `?`. Transfer is bounded to 1 MiB.

ParaMac reads the file again on each paste. An empty or removed file clears
shared text, and a GEM replacement takes precedence over the previous
Macintosh copy. While its own publication is current, ParaMac can use the
original MacRoman bytes. TextEdit's private editing scrap is shared when the
application commits it through `PutScrap`, including via `TEToScrap`.
The pinned libaes shares the directory through a boot-scoped RAM file. Its
extended ownership and clipboard APIs are tracked in
[pTOS #886](https://github.com/kelihlodversson/pTOS/issues/886). Rich formats
and drag-and-drop are outside this integration.

## Verification

On both targets, CI runs an original 68k application with two separate Toolbox
windows. A native GEM peer uses the libaes shell and application APIs to launch
it, raise both personalities, exchange non-ASCII text, and request a graceful
quit. The guest checks the document event, Finder type and creator, and a
resource in the AppleDouble companion. The GEM peer compares the original data
and companion files after exit. The same test can also drive the document
association through TeraDesk under ParaTOS:

```sh
python3 tests/ptos_rootless.py arm build/ptos-kernel build/ptos/paramac.elf \
    --integration --paratos /path/to/para.tos --teradesk /path/to/teradesk \
    --screenshot build/ptos/paramac-teradesk-arm.ppm
```
