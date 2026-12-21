# ParaMac input and focus

The native frontend pumps CUIS input on the emulator thread. Toolbox event
polls, including those inside tracking traps, sample an armed endpoint with
a zero timeout. A guest interrupt wait can poll for up to 10 ms. This bounds
focus and wheel latency and lets the guest process an alarm that arrived
just before it entered the syscall. The waiter commits an exact endpoint
binding and registration generation. A timeout keeps that registration
armed. The session teardown disarms it and releases the descriptor.

CUIS owns capture and consumes both edges of an activation gesture on a
background window. ParaMac acknowledges the notice and applies it at a
Toolbox event boundary. It maps the native window to its guest WindowList
entry and uses SelectWindow to run the usual Window Manager activation
path. A modal Toolbox loop restricts activation to its dialog. Native focus
changes feed the EventSink suspend and resume path. Lost focus or a retired
window clears any guest press that was still tracking. Mouse release
coordinates also reach the existing WDEF hit tests for drag, resize, close
and zoom.

ParaMac polls `V:/dev/kbd` alongside the CUIS endpoint and updates the
guest KeyMap from ordered physical snapshots. Atari Alt serves as
Command and the guest's keyboard layout and repeat policy remain in
Executor. Focus cancellation clears guest key state and stops repeat.
Overflow restores held bits without posting new Toolbox key presses.
The frontend uses the session cursor API for guest visibility and the
process-owned wheel callback where the input device supplies wheel events.
The callback accumulates movement atomically for dispatch through EventSink.

## QEMU regression

The x32 and ARMv7 jobs run a generated Macintosh application alongside a
native GEM client. QMP injects button edges, pointer motion, keyboard input
and wheel events. The test checks overlapping held keys through GetKeys, guest activation, modifier translation,
cursor visibility, a title drag released over the GEM peer, grow, modal,
close and zoom traps, GEM focus, and release cleanup when the guest exits
mid-gesture.

Run the same regression while TeraDesk is resident with a native ParaTOS
build linked to the kernel's libaes and libvdi. The ParaTOS source at the
pinned kernel revision uses the legacy AES signatures, so include
`-DAES_LEGACY_API` in its C flags. The TeraDesk directory needs
`desktop.prg`, `desktop.rsc`, `icons.rsc` and `cicons.rsc`.

```sh
python3 tests/ptos_rootless.py arm build/ptos-kernel build/ptos/paramac.app \
    --input --paratos /path/to/para.tos --teradesk /path/to/teradesk \
    --screenshot /path/to/paramac-arm.ppm
```

The optional peer starts TeraDesk as a GEM application and waits for its
AES menu registration before launching ParaMac.

## pt/OS dependencies

- In the current CUIS ABI, showing a managed window assigns keyboard focus.
  Preserving foreign focus during a new or reopened window requires an
  additional CUIS operation. [pTOS #1201](https://github.com/kelihlodversson/ptOS/issues/1201)
- Tracking commits the updated geometry on release. A cross-window
  drag or resize outline needs an input-transparent preview that can
  survive an unlocked wait. [pTOS #1203](https://github.com/kelihlodversson/ptOS/issues/1203)
- Observing the full duration of a held key needs a native physical
  key-state API. [pTOS #1202](https://github.com/kelihlodversson/ptOS/issues/1202)
