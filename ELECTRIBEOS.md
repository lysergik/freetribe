# ElectribeOS

Status: architecture and measurement reference
Owner: architecture/DSP workstreams
Last reviewed: 2026-12-10

A clean-room Electribe 2 operating system, built on
[vanasoft23/freetribe](https://github.com/vanasoft23/freetribe) for its
hardware work: Blackfin HostDMA, shared memory IPC, SD/FatFS, USB and the
DSP kernel.

The goal is a flexible synth/sampler groovebox with **128 step patterns**,
per part pattern lengths, parameter locks, mute scenes and a workflow that
never sends you into a menu for something a knob can reach.

## Architecture

```
 panel ──► CPU app (electribeos)            shared memory            DSP module (electribeos)
           ├─ pattern editor, scenes       0xC0200000 / 0x00200000   ├─ eos_playhead (owns time)
           ├─ patch/file format            ├─ pattern[2] double buf  ├─ 32 slots / ~14 in budget
           ├─ mod matrix, voice budget     ├─ control (mute/fill/bpm) ├─ per part filter + EG
           └─ EOS publish ───────────────► └─ playhead state ◄───────┘   per part amp
```

* **The DSP owns musical time.** It walks the pattern with `eos_playhead`
  one frame at a time, so timing does not depend on a serial link or on
  control tick jitter. The CPU publishes patterns; it does not schedule
  notes.
* **Patterns travel through shared memory**, double buffered, with the
  sequence number written last. The playhead adopts a new buffer only at a
  step boundary.
* **Mute scenes are a control write, not a pattern transfer**: a 16 bit
  gate mask plus fill and tempo live in `t_eos_control` and are read by the
  DSP every 64 frames.
* **Played notes take the same road**: a 32 entry ring in shared memory,
  drained every frame, so a pad starts on the DSP's next sample instead of
  waiting for a step.
* **Parameter locks** stay on the CPU. The DSP reports step position back
  through `t_eos_playhead_state`, which the CPU uses to apply lock values
  ahead of the boundary.

### Layout

| Path | Contents |
| --- | --- |
| `common/apps/electribeos/` | Shared, hardware free: pattern format, playhead, effect algorithms |
| `cpu/src/apps/electribeos/` | Editor, workspace UI, params, modulation, scenes, patch format, storage, publisher, 3x5 text display and visual shell |
| `dsp/src/modules/electribeos/` | Playhead driven sound engine |
| `test/` | Host tests for everything portable |

### The task plane

The CPU half runs FreeRTOS preemptively: `configUSE_PREEMPTION 1`, a 1 kHz
tick and time slicing on. That was true of the configuration before this
work and not true of the firmware, because the service tasks were written and
never created - the file that would have created them, `knl_main.c`, was
entirely inside `#if 0` and has since been removed - and the one task `main`
did create asked for priority 9 while `configMAX_PRIORITIES` was 5, so
`xTaskCreate` failed and the scheduler was left with nothing to run. The
firmware was one thread and would not have started.

`knl_tasks.c` now creates the three services that exist and deletes the
startup task instead of returning from it:

| task | priority | stack (words) | what it does |
| --- | ---: | ---: | --- |
| display | 2 | 512 | flushes changed framebuffer pages |
| user | 3 | 1024 | sequencer, voices, UI, the product loop |
| panel | 4 | 4096 | reads five byte packets from the panel MCU |
| dsp | 5 | 1024 | Host DMA queue and the DSP boot state machine |
| startup | 6 | 1024 | creates the rest, then `vTaskDelete(NULL)` |

The priorities come from the recovered factory layout, which runs ten tasks
between 0 and 8 with the voice owner at 7 and the sequencer at 2. ElectribeOS
keeps those two in one task on purpose: the shared block's double buffer
exists so the sequencer and the voice state do not need a lock between them.

The stacks come from FreeRTOS's heap, and that heap is a static array in
`.bss` at the bottom of DDR. It was 16 MiB, which is to say the whole window
from `0xC0000000` up, covering both the shared block at `0xC0200000` and the
sample arena at `0xC1000000`: the first malloc would have handed out memory
the DSP was using. It is 512 KiB now, more than the five stacks and the two
queues need, and every fixed window stays clear.

The CPU keeps two full pattern copies in that external RAM: the temporary
snapshot behind `SHIFT` + `ENTER` and the copy clipboard behind `MFX_HOLD`.
The host build reports `sizeof(t_eos_pattern)` as 85,222 bytes, so the pair
is 166.4 KiB, about 0.25% of the 64 MiB window in `cpu/src/kernel/kernel.lds`.
That is not too heavy, so the two stay separate: a temporary save must not
lose a copied pattern, and a copy must not lose the undo point. The pair is
capped at 192 KiB by `EOS_APP_HISTORY_BUDGET` in `eos_app.h`; a compile-time
check refuses a larger copy, and the host route test proves the two buffers
stay independent. No target map or high-water measurement exists yet.

Two things follow from preemption and are handled rather than assumed:

* **Panel events are not delivered in the panel task.** The panel task parses
  packets and posts a `t_panel_user_event` through `knl_post_user_event`; the
  user task runs the registered callbacks in `knl_user_event_process`. The
  editor's state stays owned by one task, which is what it was written for.
  The panel task has no receive notification from `dev_mcu` yet - the only
  caller of the notify path is inside `#if 0` - so it waits on a 4 ms ceiling
  instead of `portMAX_DELAY`. That is 250 passes a second, about 46 bytes at
  115200 baud, well inside the FIFO; a real notification would be better and
  is in `TODO.md`. Initialisation is bounded for the same reason: the panel
  task runs above the product loop, and its old busy-wait for the MCU's first
  packet would have stopped the display and the user loop with no message if
  the MCU never answered. It gives the MCU 100 ms and logs a failure.
* **FatFS is not reentrant.** `FF_FS_REENTRANT` is 0, so every storage call
  takes the recursive kernel filesystem lock (`knl_fs_lock`) before it
  touches the volume, and the backend also hands that lock to the storage
  layer so a whole save is one transaction: without it two tasks saving
  different slots would share `PAT_nnn.tmp`. `configUSE_RECURSIVE_MUTEXES`
  was 0, so the recursive mutex the lock is built on did not exist in the
  kernel at all; it is 1 now. The stub headers under `test/stubs/freertos`
  include the real `FreeRTOSConfig.h`, so the syntax pass sees the same
  gates the build does - turning the option off again fails
  `make -C test kernel_syntax` with the missing declaration.
* **An interrupt mask is also a compiler barrier.** `portDISABLE_INTERRUPTS()`
  and `portENABLE_INTERRUPTS()` change `r0` inside inline assembly. Neither
  said so, so the compiler was free to keep a live value in `r0` across the
  mask, or to move a memory access across it; both now list `r0` and `memory`
  as clobbers. No kernel source includes `portmacro.h` - the stubs replace the
  FreeRTOS tree - so `kernel_syntax` now parses that header directly with GNU
  C. The parse does not assemble the instructions, so the sequence itself is
  still unchecked here.

None of this has been compiled for the target or run. The FreeRTOS kernel is
a submodule that is not checked out here and both cross toolchains are
missing; `make -C test kernel_syntax` parses the kernel sources against
declarations in `test/stubs/freertos`, which catches types and signatures and
proves nothing about behaviour.

### Storage on the card

Patterns are streamed to `/EOS/PAT_nnn.eospat` through a backend interface, so
the same code runs against FatFS on the card and against a memory backend in
the suite.

* **A save replaces, and the replacement can be interrupted.** It writes
  `PAT_nnn.tmp`, closes it, moves the existing pattern to `PAT_nnn.bak`,
  renames the temporary over the real name and removes the backup. The order
  matters twice: `f_rename` returns `FR_EXIST` rather than overwriting, so a
  direct rename would fail on every save after the first, and every prefix of
  the sequence leaves either the old pattern, the new one, or a backup that
  `eos_storage_recover()` turns back into the pattern at mount. A backup the
  previous save could not remove is cleared before the move, so it cannot
  block that slot until remount. The suite models the card's rename - it
  refuses a populated destination - and checks a second save, a write error,
  a failed rename, an orphan backup, a stale backup, erase over a backup and
  a stray temporary. Backends without a rename still work and are simply not
  atomic, which `eos_storage_is_atomic()` says out loud.
* **Recovery collects first, then repairs.** `eos_storage_recover()` lists
  the directory into a small array of eight backups and eight temporaries,
  repairs that batch, and lists again until neither remains; FatFS says
  nothing about what happens to `f_readdir` when the directory it is walking
  changes underneath it. Orphaned temporaries are removed, an orphaned backup takes
  the pattern's name, a stale one goes, and erasing a slot removes its
  temporary and backup as well, so recovery cannot bring an erased pattern
  back. When the pattern is missing and the backup is the only copy, a save
  leaves the backup alone: the earlier order deleted it before checking, so a
  save that then failed took the last copy with it. A stale backup that the
  card refuses to remove fails the save with the live pattern intact, rather
  than racing the rename into `FR_EXIST`.
* **A full card is refused before the file is touched.** The backend reports
  free bytes (`f_getfree` once, then FatFS caches the count) and a save below
  `EOS_STORAGE_MIN_FREE` returns `EOS_STORAGE_E_NOSPACE`.
* **Slots are bounded.** Slot 250 used to fold onto slot 0 through the file
  naming; every entry point refuses it now.
* **The card can come and go.** `eos_storage_fatfs_poll(present)` unmounts
  the volume and drops the open handles when the card is removed and mounts
  again when it returns, so a session outlives a card swap instead of
  returning `FR_DISK_ERR` until reboot. The product loop calls
  `eos_storage_fatfs_poll_present()` once per pass, so it is the slot that is
  polled, not the volume that is assumed.
* **A bad card says why.** The mount result is a status: no card, card not
  FAT, or card error. A save, load or sample import shows the matching
  dialog, so `FR_NO_FILESYSTEM` is never silently ignored. Recovery repeats
  in passes of eight until no backup or temporary remains, so a ninth or
  later one is repaired too; a repair that fails fails the mount and shows
  `CARD ERROR`.
* **Which slots are used** comes from one directory read
  (`eos_storage_pattern_map`), not 250 `f_stat` calls.

The FatFS configuration had `FF_FS_MINIMIZE 1`, which removes `f_stat`,
`f_unlink`, `f_mkdir`, `f_rename` and `f_getfree` - every call the storage
layer makes. It is 0 now. This is the kind of mistake that only shows up when
the image is linked, which is why the kernel targets are parsed in the suite
even though they cannot be built.

### Blackfin model and the fallback image

The stock DSP is an ADSP-BF523. It boots from the ARM over SPI1 with a
271,008-byte loader; the reset, HWAIT and chip-select sequence is in
`docs/DSP.md`. The local DSP is built with `-mcpu=bf523` and
`__ADSPBF523__`; both the primary (52,996-byte `boot.ldr`) and the `attenuate`
fallback (19,764 bytes) cross-build, and the kernel cross-build produces
`kernel.bin` at 1,102,370 bytes. The primary `.sbss`/`.bss` is in runtime
SDRAM; the host cost proxy is unchanged and the target cost is not measured.
`svc_dsp` can embed a second `.ldr` with `EOS_DSP_FALLBACK_LDR` and tries it
once after a loader, ready or version fault, logging both reasons.
`docs/DSP.md` owns the detail. Runtime lines go out as MIDI sysex over TRS;
`docs/DEBUG.md` owns that channel. The USB stack cross-builds, but `svc_usb`
is a stub until P4.1.

### The DSP channel

`dev_dsp_ipc.c` moves 32 bit words over EMIFA CS2 with a header that carries
the operation, length, source and destination. It had two defects worth
naming:

* **Callbacks ran in the interrupt.** A completion handler that took a mutex,
  posted to a FreeRTOS queue or blocked would do it with interrupts
  disabled. Completions are queued now and run from `dev_dsp_ipc_poll()` in
  the DSP task; the queue falls back to an inline call only if it is full.
* **The first bus error locked the driver for good.** `_on_error` set a lock
  flag and nothing ever cleared it, so every later transfer returned
  `IPC_DRIVER_LOCKED` until reboot. A failure now latches `g_failed`, reports
  every queued and in-flight transfer with `IPC_FAILED`, and clears through
  `dev_dsp_ipc_reset()`, which re-arms the peripheral.
* **A reply that never arrives is the other failure**, and the driver had no
  answer to it: the caller's callback waited in the in-flight ring until the
  ring filled and reads started being dropped. `dev_dsp_ipc_abort()` fails
  everything queued or in flight with `IPC_FAILED` and re-arms the bus.
* **The state machine now calls that abort.** `dev_dsp_guard` counts the
  requests `svc_dsp` has sent and not been answered (`MODULE_GET_PARAM_VALUE`,
  `SYSTEM_CHECK_READY`, `SYSTEM_GET_PORT_STATE`, `SYSTEM_GET_PROFILE`) and
  remembers when the latest one went out. Each pass of `svc_dsp_process`
  checks it; past `DSP_RESPONSE_TIMEOUT_MS` (100 ms) the guard fires once,
  clears the count and `dev_dsp_ipc_abort()` clears the DMA side, because a
  DSP that stopped answering the protocol will not finish a queued transfer
  either. A reply that arrives exactly at the limit is in time; the
  comparison is a signed millisecond difference, so the 32 bit counter
  wrapping after 49 days does not fire it. The guard is plain C, so the
  overrun, the limit boundary, two requests with one answer and the wrap are
  host checks.
* **The boot has a deadline and a named fault.** `dev_dsp_boot` counts the
  loader attempts (three), gives the DSP 500 ms after each load to send
  `SYSTEM_READY`, and returns a retry while an attempt remains or a sticky
  fault with its reason (`loader failed`, `no ready`). On a fault `svc_dsp`
  logs the reason and calls the fatal screen, so a DSP that never started is
  not reported as ready. A reset clears the ready flag and the stale receive
  ring. The policy is plain C, so the loader failure, the retry, the timeout,
  the limit boundary and the 49-day counter wrap are host checks.
* **The ready message carries the protocol version.** `DSP_PROTOCOL_VERSION`
  in `common/dsp_protocol_version.h` is the one number both images read; the
  DSP puts it in `SYSTEM_READY` as two little-endian bytes, and so does its
  answer to `SYSTEM_CHECK_READY`. The CPU compares it against its own build
  and refuses a different number, or a message with no version, as a `version
  mismatch` fault. The fault is final: the two images disagree, so reloading
  the same bytes cannot help.

These paths are parsed by `kernel_syntax` and have never run on hardware; the
register sequence in `per_emifa.c` is unchanged.

### Pattern format

`t_eos_dsp_pattern`: 16 parts × 128 steps, 8 bytes a step
(gate, note, velocity, flags, ratchet, micro timing, probability).
Per part: length 1..128, forward/reverse/pingpong/random, shuffle.
About 35 KiB for the whole shared block: two 16 KiB pattern buffers plus the
published state. It is placed 2 MiB into the DDR window, clear of the DSP
boot image and below the sample arena at 16 MiB.

Files use a tagged section format (`EOSP`, CRC32, streamed both ways) so a
newer writer can add sections without breaking older readers. After the CRC
passes, the loader checks the values that reach the engine or name a slot:
MIDI channel, pad, scale, root, step fields, locks and master values
slots. A well-formed file with one of these out of range returns a distinct
error, and the live pattern stays. Fields it can repair safely, such as BPM,
engine, parameter values, pattern length and play mode, are clamped; scene
mute/solo words are masked to real parts.

A song file (`SONG_nnn.eosong`) uses the same `EOSP` header, version and
CRC32, with one `EOS_TAG_SONG` section: entry count, loop flag, a 16 byte
name, then five bytes per entry (pattern slot, repeats, transpose, scene and
bars). The reader requires the song section, so a pattern file is not a song
and a song file is not a pattern. The chain belongs to the song, not the
pattern. The card path writes `SONG_nnn.tmp`, moves the old song to
`SONG_nnn.bak`, renames the temporary over the live name and removes the
backup, the same order as a pattern save. Recovery restores a backup that
has no live song and removes a stale backup or a temporary.

A project file (`PRJ_nnn.eosproj`) starts with `EOSPRJ1`, a 16 bit version and
a fixed 370 byte payload, followed by a CRC32 of the payload. The payload is
the name, tempo, key root and scale, then the pattern, song and sample slot
lists. The referenced pattern, song and sample files stay on the card, so a
project is the manifest of a set, not a copy of it. `PRJ.LAST` is two bytes,
the slot and its complement; the boot load reads that slot, applies the
settings and loads the first pattern in the list. When the card is not ready
at attach, the boot load retries from the 30 Hz paint path for up to ten
seconds. `COLLECT` fills the lists from the file names the card reports. The
SYSTEM `PROJECT` page selects one of the sixteen slots with the pads; `ENTER`
loads it, `WRITE` saves the working project and `SHIFT` + `WRITE` collects
first.

Samples are 16 bit PCM with a 44 byte header (`EOSS`, rate, frames, loop
points, root note, name, CRC32) and travel to the DSP in 4 KiB chunks of
32 bit words, one word per stereo sample pair. A chunk the link refuses
stops the upload at that offset so it can be retried without resending the
whole sample.

## Build

The firmware needs both cross toolchains and the submodules:

```sh
git submodule update --init --recursive
cmake -B build -DAPP=electribeos -DMODULE=electribeos
cmake --build build
```

`APP` and `MODULE` must match so that `common/apps/electribeos` is on both
include paths.

## Tests

The parts that decide when and what to play are plain C, so they are tested
with the host compiler:

```sh
make -C test           # host tests
make -C test dsp       # the DSP engine itself, rendered on the host
make -C test sanitize  # everything under ASan and UBSan
make -C test syntax    # -Werror -fsyntax-only on the target-only sources
```

The host suite covers the clock, tempo changes, tap tempo, 128 step wrap,
polyrhythms, reverse playback, ratchets, micro timing, swing, probability,
mute/fill, double buffer handoff, publishing, file round trip, CRC
rejection and field validation, scene crossfades, knob page coverage of all
60 part parameters,
scene renaming, the 3x5 display drawn into a pixel buffer, the kernel user
event queue's drop count and pump limit, the app panel and sample files
linked into the suite so the NULL-storage save, load and sample routes show
their mount dialogs, the 30 Hz panel paint, real screen timers and the LED
message cache, the LIBRARY pattern grid's occupancy and dirty-load prompt,
and every size and offset in the shared block pinned
against `EOS_SHARED_VERSION`. The current counts live in `docs/STATUS.md`;
they are not repeated here.

Another 220 checks build the real DSP engine for the host, map the shared
block at the address it uses on target, publish a pattern the way the CPU
does and measure what comes out: silence until the transport starts, C4 at
261 Hz, twice the zero crossings an octave up, silence for a muted part,
silence after the release, a mod wheel on pitch lifting the note, an insert
effect rewriting the waveform, a fully wet master delay still sounding after
the voice has gone, a per-part send muting and restoring that echo, every filter
model behaving like its name and staying put at full resonance, the cutoff
knob closing from thirty hertz to wide open over its whole range, a
negative filter envelope amount closing the filter evenly in octaves across
its whole attack and holding it closed, a noise source that steps as far
from sample to sample as it is loud and carries no offset, so a closed
low pass silences it, a wavetable shape walking the fundamental into its
third harmonic, FM adding sidebands without moving the note, the FM ratio
changing the sidebands, a half cycle phase start changing the first
samples, noise colour and pitch changing the source, karplus pitch, detune
and glide moving the string, OSC3 mode moving the layer, phase distortion
changing the waveform and not the pitch, and a plucked string
whose loop is the note's own period to a fraction of a sample, measured
from its own autocorrelation: at C6 the period comes out 45.89 samples
against 45.87 asked for, and at A2 436.36 against 436.36, which a whole
sample delay would miss by 0.13 and 0.36 and does, when the fraction is
taken out, darkening as it travels and dying away at the same rate
whatever the note, slide steps
gliding up from C4 to C5 and down from C5 to C4, a high pass keeping the
tone a low pass at the same cutoff removes, and a sine uploaded to the
sample arena playing from its root note at its own rate, an octave up at
twice the rate, stopping at the end of its play range, repeating only when
it is looped, beginning where the start parameter puts it, stopping where
the end parameter does, and a 44.1 kHz file playing at its own pitch
rather than eight percent sharp.

Every command runs on every push and pull request in
`.github/workflows/tests.yml`.

## What it costs

The DSP gets a frame every 20.8 µs and has to fill it before the next one
arrives. `test/bench_dsp.c` runs the real engine at a chosen load, and
`test/icount.c` single steps one 128 frame block and counts instructions,
because a machine with no performance counters has no profiler to borrow.

Host, x86-64, `-O1`, three oscillator slots per part, an insert effect on
every part and a hall on the master bus, each step counting the whole block
by single stepping it:

| voices | as written | parameters cached | sine table | pitch scale | per frame |
| --- | --- | --- | --- | --- | --- |
| 0 | 330,588 | 281,514 | 281,552 | 284,691 | 2,224 |
| 8 | 1,088,380 | 817,967 | 768,583 | 739,461 | 5,777 |
| 32 | 3,100,621 | 2,166,717 | 1,935,410 | 1,809,838 | 14,139 |

The per-part master send (S12) adds one multiply per part per frame and a
wet-only master return. A 32-voice CPU-time comparison against `e3b0a84`
stayed inside the run-to-run spread; no instruction count is claimed.

The table is the series of measurements that got here, each taken on the build
that made it rather than on today's. The default patch measured about
1,787,800 before M6, 1,812,645 after it, and 1,763,457 after the shared
parameter path merged, and varies by up to about 300 between runs as later
code moves around
in the binary. The figures below are the earlier session's record. The
engine split (item 18) moved the 32 voice block from 1,810,701 to 1,806,278,
0.24% lower: the shared block sync is no longer inlined into
`module_process`, and the render path is unchanged. The control rate tables
(item 5) then took it to 1,787,807, 1.0% lower again. The envelope file
(item 18) leaves it at 1,787,866, 13 above the 1,787,853 baseline and inside
the roughly 300 instruction spread; the first five run set measured
1,787,802. All are five run medians. The oscillator controls (M6) then took
the default patch to 1,812,645 (median of three, 1,812,634..1,812,669),
about 24,800 above it, 1.4% higher. The shared parameter path (3f21556)
then took the merged tree to 1,763,457 (median of three,
1,763,331..1,763,462), 24,343 below the old baseline. With oscillator 1
switched to noise the merged load is 1,787,627 (1,787,565..1,787,743),
24,170 above the default; switched to Karplus it is 1,889,355
(1,889,287..1,889,478), 125,898 above the default, about 3,930 a voice.
Those rows come from `BENCH_OSC`, which the benchmark records. The
common/special oscillator split, ported from the freebuff experiment, then
took the host CPU time at 32 voices from a 148,845 ns/block median to
139,372 ns/block over seven runs each, about 6.4% lower. That is host timing.

The same-tree instruction comparison was measured on this host, three runs
each, with `BENCH_MARK=1 BENCH_VOICES=N ./test/icount ./test/bench_pcs`: the
pre-M6 commit `3f21556` is 1,738,894 (1,738,890..1,738,930) at 32 voices and
the recovered tree is 1,722,524 (1,722,506..1,722,641), 16,370 lower. At 14
voices the recovered tree is 947,953 (947,861..948,015). The default mix, two
common slots and a special third, takes its own path; the other seven
combinations take one switch. Against the pre-change tree `6511bb3`, the
all-analog mask (`BENCH_OSC3=analog`) is 1,622,059 (1,622,052..1,622,169)
against 1,630,361 (1,630,287..1,630,438), 8,302 lower, and the special-heavy
mask (`BENCH_OSC=noise BENCH_OSC2=fm BENCH_OSC3=karplus`) is 1,941,474
(1,941,445..1,941,580) against 1,998,851 (1,998,715..1,998,933), 57,377
lower. The figures above and the 1,763,457 row are from earlier sessions on
other trees and are kept as history; they cannot be compared with a count
from this host.

Caching the parameters took nearly a third of the work with it: `_param` was
646,560 instructions of the 32 voice block, a fifth of it, spent looking up
numbers that only move when a knob, a lock or a mod writes them. The sine
table took another tenth, and the library calls with it, 20,672 a block down
to 4,288. Refreshing the pitch envelope's exponential every eight frames
instead of every frame took a further tenth and its `powf` with it: 704
calls are left, 128 of them the control rate work in `_apply_cutoff`, the
rest one per voice every eight frames.

In that build the table lookups were the largest single block of
instructions left (393,216, a fifth of it) because they are inline
arithmetic, which on a CPU with no FPU is a different kind of expensive:
17.5% of that block was float, against 11% when the block was half as long
again.

The control rate tables (item 5) replaced the cutoff `powf`, `sinf` and
`sqrtf`, the note `powf`, and the control rate pitch scale with table reads,
filled once in `module_init`. The idle block is 279,982 instructions against
285,200 before, and its 32 remaining libm calls are the LFO's `sinf`; a
wrapper trace shows the only `powf` calls are the one-time fill. The tables
cost about 16 KB of SDRAM; the 3,106 call fill's start-up time on the
Blackfin is not measured. The DSP image keeps `.sbss`/`.bss` in runtime SDRAM so the primary image links; the host proxy is unchanged, and the target cost is still unmeasured.

### Did they make it faster?

Instruction counts nearly reproduce - the same binary varies by up to about
three hundred instructions in 1.8 million, 0.02%, between runs - and
wall time on a shared two core machine does not. So the three engines were built side by side and timed against each
other: fifteen rounds, each running all three in turn with 6000 blocks,
pinned to one core, measuring process CPU time rather than elapsed time, and
comparing the medians of the paired differences between rounds.

| build | CPU time per block | against the one before |
| --- | --- | --- |
| A: parameters cached, `sinf` in the oscillator | 250.8 µs | - |
| B: A with the sine table | 241.2 µs | -5.0%, 95% CI -10.4% to +4.2% |
| C: B with the pitch scale cache | 212.7 µs | -14.0%, 95% CI -18.3% to -8.2% |

So the pitch scale cache is worth 14% of a block on this host, better than
its share of the instructions because a `powf` costs far more than its
instruction count, and the sine table is **not measurable**: 10.7% fewer
instructions bought 5% of time with an interval that includes zero.
Something has to pay for the two lookups and the interpolation, and glibc's
`sinf` is fast. On a Blackfin the arithmetic is comparatively cheap and the
library call dear, so the table should be worth more there, but that is an
argument about a part nobody has benchmarked, not a measurement. The honest
statement about this host is that the table is free, not faster.

### Does 32 voices fit?

**No, and two numbers in this estimate are assumptions rather than
measurements.**

- The DSP is a BF523 class part whose clock is **assumed** to be 400 MHz.
  Nothing in this repository states the figure and it has not been read off
  the hardware.
- The model **assumes** one instruction per cycle, which this kind of
  integer code roughly manages on a Blackfin, but again nobody has measured
  it on this board.

### What a patch costs, not just the default one

The figures above are the default patch: low pass filter, three oscillators,
an insert effect on every part. That is the floor, not the ceiling, and the
benchmark can now put the two most expensive things a patch can ask for back
into it. `BENCH_FILTER` picks any of the seven filter models and
`BENCH_SAMPLE=1` turns oscillator 1 into the sampler, fed half a second of
PCM published the way the CPU publishes it.

| 32 voices | instructions | CPU time | against the default |
| --- | --- | --- | --- |
| low pass, three oscillators | 1,810,411 | 243.5 µs | - |
| ladder filter | 1,906,952 | 261.0 µs | +5% instructions, +6.4% time (CI +2.3% to +10.4%) |
| low pass, sampler on oscillator 1 | 1,891,188 | 246.0 µs | +4%, +0.2% (CI -11.3% to +5.9%) |
| ladder and sampler | 1,995,517 | 269.6 µs | +10%, +11.1% (CI +2.6% to +15.4%) |

All four rows come from twelve interleaved pinned rounds in one session, and
the instruction counts from one build, which repeat to within about 300
instructions so the last three digits are noise; the intervals are the paired
difference against the low pass patch in the same round. Absolute times move
between sessions - 270.8 µs for the default patch in one, 243.5 µs here - so
the paired percentages are the part that carries. The sampler on its own is
still inside the noise in time; the ladder no longer is: it costs about 6%
more time than the low pass, close to its 5% more instructions, and with the
sampler on the patch is 11% slower in both currencies.

The ladder was the surprise, and it was one line: `tanhf` on the filter's
output, once per voice per sample, 4,096 calls and 500 thousand instructions
in a block for a saturator whose input never leaves ±2.5. `eos_ladder_sat`
replaces it with an odd polynomial fitted to tanh on that range: worst error
2.2e-4 checked at 80,001 points, no division, twenty four instructions per
sample against the library's hundred and sixty. The coefficients come from
`test/fit_ladder_sat.py`, which will not print a fit that misses the bound,
and `test_dsp.c` pins the curve to that bound and to its shape, so a
coefficient cannot drift without the suite failing. It saves 403 thousand
instructions a block, 17% of the block, and it takes the ladder from 28%
more instructions than the low pass to 5%. Before the fit the ladder cost 48%
more time than the low pass to produce those calls; it now measures +6.4%
(95% CI +2.3% to +10.4% over twelve interleaved rounds), which is the filter
itself rather than the saturator.

Twenty four rather than nineteen because the curve lives in its own file, so
that the tests can call it, and a call costs a few instructions per sample
that inlining hid: 20 thousand in the block, 1% of it. That is the price of
having one copy of the curve that the suite can pin, and it is worth it.

### The sampler, hoisted

The sampler was the largest single thing a patch could add, and it was
spending its per frame time on things that do not change while a note sounds:
clamping the play range to the sample, picking the channel, working out the
wrap distance, checking that the slot still exists, converting a float
position and interpolating in float. Those are decided once now, when the
note starts, into a `t_eos_sample_head`: the channel's first frame, the frame
count, the play range and its wrap distance in 16.16, the step per output
frame, and whether it wraps at all. The per frame path is a load, an
interpolate and an add, plus one compare in the engine for the bank's epoch.

| 32 voices | what the sampler adds | per read |
| --- | --- | --- |
| float read, through two calls | 437 thousand | 80 |
| fixed point, still calling per frame | 351 thousand | 81 |
| prepared head | 81 thousand | 46 |

The middle column is what the sampler adds to the block against the
oscillator it replaces, which is why it is smaller than 4,096 reads of 46
instructions: turning the sampler on takes an oscillator's 107 thousand
instructions away.

The fixed point step on its own was a wash on this host, because a float to
int conversion is one instruction here; what it did was make the hoisting
possible. Hoisting took the read from 81 instructions to 46 and the patch
from +24% to +4%, and in time the sampler is no longer distinguishable from
the low pass patch: +0.2%, 95% CI -11.3% to +5.9%, where it was +25% when it
was first measured.

The bank has an epoch now, bumped whenever a slot changes, and a head
remembers the epoch it was made from. A registry update rebuilds the bank and
hands the arena back to the CPU, so a voice playing a sample stops rather
than reading whatever is there now; before, the voice re-read the slot every
frame and would have played the new sample from its old position. That is a
change in behaviour, and it is deliberate.

The last thing still written per frame was LOOP itself, which `_render`
refreshed from the part every frame even though START, END and TUNE were
already decided at the note start. It is a prepared invariant now too: LOOP
is read when the note starts and toggling it applies to the next note, which
gives back 12 thousand instructions a block and leaves the per frame path as
a load, an interpolate, an add and the epoch compare.

A play range with no frames in it - start at or past the end, which a slot
with `loop_start == loop_end == frames` asks for - used to read the frame
after the range when looped, and the two entry points disagreed about it:
the range read returned nothing while the fixed one played from below the
start. `eos_sample_bank_prepare` refuses such a range now, so every entry
point is silent and no frame outside the sample is read. One known limit is
left alone because it is what the float read always did: with LOOP on and an
end before the sample's end, the last frame of the range blends with the frame
after it rather than with the loop's first frame.

### Does it fit

With the two assumptions above a frame is 8,333 cycles and a 128 frame block
is 1.07 million cycles. The default patch asked for 1.79 million
instructions before M6 and now asks for 1.76 million, so 32 voices are about
1.6 times over budget; the ladder and sampler patch asked for 2.00 million,
which is 1.9 times. Both are before the floating point: 17.6% of the
default block is float on a core with no FPU,
where each one is several cycles of library code rather than one.

At one instruction per cycle the budget covers (1.07 million - 280 thousand
fixed) / 46.4 thousand a voice, about seventeen voices on the default patch and
about fourteen on the ladder and sampler one, against eight and a half at the
start. Fourteen is the number to plan against, and the next thing that moves
it is the fixed point envelopes rather than either of the two costs that
used to dominate a patch. That model flatters the engine, because it prices a float
multiply the same as an integer one: at even five cycles a float operation
the 330,000 float operations in a block are 1.65 million cycles by
themselves. Eight to twelve is still the honest range, and getting 32 needs
the envelope and filter arithmetic in fixed point, not just fewer calls.

Settling it on hardware needs no new tooling: `knl_profile` already times
`module_process` with the CYCLES registers and reports the load to the CPU,
which measures the real clock and the real cost at the same time.

## What the reference image says

The factory firmware is mapped in
[vanasoft23/electribe2-re](https://github.com/vanasoft23/electribe2-re): a
2 MiB ARM image on an AM1802 running a compact priority RTOS with ten tasks
and seven binary mutexes, a BF523 running VDK threads and the audio clock,
Host DMA at `0x60000000` over EMIFA CS2, and SD resources under
`KORG/electribe/` or `KORG/hacktribe/`. Three things in this tree follow
directly from that document:

* the task priorities and the split between the product loop and the
  services, which this kernel had written down but never created;
* `FF_FS_MINIMIZE 0` and the `/EOS` directory, because the recovered update
  and resource paths are ordinary FatFS calls and the minimised build removes
  them;
* the shape of the DSP channel - a serialised Host DMA queue with a mutex in
  the factory image, a completion queue here - and the decision to run
  completions in task context.

Nothing else was copied: the recovered symbols, addresses and record layouts
are not used, and this remains a clean-room implementation.

## Evidence, not a percentage

This document is an architecture and measurement reference. It does not carry
a project-completion percentage. The old table that ended at “about 98%” was
misleading: hardware bring-up was 0%, and a host suite cannot prove a target
behaviour.

The authoritative ledger is [`docs/STATUS.md`](docs/STATUS.md). It records
each area as `SPEC`, `BUILT-HOST`, `WIRED`, `TARGET-VERIFIED`, `BLOCKED` or
`DEFERRED`, with the evidence and the next gate.

## Status

`docs/STATUS.md` is the authority. This section is a historical summary of the
host evidence that existed when the architecture was last reviewed; it is not
a target-readiness claim.

Verified on host:

* 128 step pattern playback and per part lengths
* sample accurate scheduling: swing, micro timing, ratchet, probability
* double buffered CPU → DSP pattern handoff
* parameter lock ring: scheduling, drop on overflow, one schedule per step
* per part step index published for the editor
* all sixteen effects: dry-mix bypass, delay tap timing, pingpong channel
  crossing, reverb tail decay, insert bounds and a stability sweep
* insert controls: the six shaper catalog, the A/B/C paths for tone,
  symmetry, rate, jitter, depth, ratio and makeup, and a time-based insert
  loading as bypass
* master controls: the A/B/C paths for rate, depth, feedback, shape, width,
  wow, damping, predelay, ratio and makeup
* tempo sync: A selects a note division for the master LFOs and delays
* the workspace state machine: pages 1..8, step mapping, part select, scene
  and mute edits, panel LED model
* patch to engine sync: part packing, every-part sweep, master effect
  mapping, clamping, and a missing sink doing nothing
* storage round trip over a stream backend: save, load, existence, erase,
  a refused empty slot and a missing backend
* played notes: queue order, velocity zero as a release, overflow refusing
  the newest event, bad part and note rejection, pad to note mapping
* samples: header packing and parsing, field validation, CRC verification,
  4 KiB chunking with correct addresses, word padding, half-word padding at
  the end of an odd mono file, and resuming after a refused chunk
* the sample bank: slot physics, linear interpolation, looping inside the
  loop points, stereo channel separation, and refusing geometry that would
  read another sample's memory
* the sample arena: first-fit packing and gap reuse, word alignment,
  header and registry entry validation, oversize and out-of-range refusal,
  sequence bumps, rebuilding the playback bank so it reads the PCM at the
  right offset, and a corrupt entry clearing its stale bank slot with a
  refusal count
* WAV import: RIFF walking with a LIST chunk in the way, refusal of 8 bit,
  three channel and partial frame files, streamed packing, CRC matching the
  PCM, half-word padding, and a byte budget truncating cleanly
* seeking: a jump lands on the next boundary, the part index follows it, a
  step in flight is allowed to finish, and the control block publishes the
  request
* modulation: slots sum only into their own destination, depth scales the
  offset, polarity follows the source, and the matrices reach the DSP
* mod scaling: pitch follows 48 semitones over the range with clamps, and amp
  is a clamped linear gain
* step value: the first step of a part is the bottom of the matrix range and
  each step moves up an equal slice, so a slot on cutoff sweeps the pattern;
  the last step and a step past the end clamp, and a zero length counts as one
* mod sources: velocity and key track scale to the matrix range and clamp,
  and a velocity slot on level makes a hard note louder than a soft one
* amp velocity: the part parameter blends a fixed level with linear note
  velocity, so 0 ignores velocity and the maximum follows it fully
* transport stop: every active voice enters release, so no note outlives STOP
* chaining: the starting bar plays out, per-entry bar counts hold and
  advance, the chain wraps, and zero bars means one bar
* chain editing: SHIFT + pad appends a slot to the song, SHIFT + BAR_1..4
  sets its bar count, GATE_ARP runs the song chain and SHIFT + GATE_ARP
  clears it
* sample range: SAMPLE_START/SAMPLE_END trim playback, a loop wraps inside
  the trimmed range, and a one shot stops at its end
* GATE_ARP: arms and disarms, and retriggers the pads that are down on each
  beat
* fill: TOUCH_SCALE in the sequencer switches the pads to fill marking, and
  the flag toggles on the step
* scene fade: the mixed gain is linear from the old scene to the new one, and
  the levels reach the DSP through the shared block
* glide: the ratio is an octave per twelve notes with clamps, and SLIDE steps
  mark and unmark from the sequencer
* filter keys: LPF, HPF and BPF select the part's filter model, and IFX_ON
  bypasses the insert and brings it back
* knob pages: TRIGGER steps the eleven knobs through six pages, the pages
  wrap, and out of range pages and knobs report no target
* registry: one record per part parameter holds its page, knob, CC and flags;
  the knob page, the lock gate and the CC and NRPN lookups come from it, and
  the host test walks every record
* parts: ENTER copies the selected part to a clipboard, SHIFT + ENTER pastes
  it onto another part, and a copy alone changes nothing
* tempo: `TAP` averages the last four taps, restarts after two seconds,
  ignores a double hit below 200 ms and clamps to the 20..300 BPM range
* knobs: six pages hold all 60 part parameters, the last knob is the level
  everywhere, `AMP_EG` toggles the envelope page and blue bars five and six
* scenes: with the `SCENE` overlay open `ENTER` copies a scene, `SHIFT` +
  `ENTER` pastes it and `PART_ERASE` clears it, while a plain `ENTER` still
  copies the part
* names: `SHIFT` + `PART_ERASE` with the `SCENE` overlay open renames the scene
  from three pages of sixteen characters on the pads; `ENTER` keeps, `EXIT`
  restores, `PART_ERASE` deletes and the name is drawn on the panel
* display: the font and lines are drawn into a plain pixel buffer in the
  tests, so glyph shapes, pixel polarity, row placement, clipping and the
  per line cache are checked without the panel
* display text: `SCENE n`, the name with its cursor, `CHARS PAGE n` and the
  `TOUCH CTL ON` header with its two knob lines are built by host-testable
  functions and checked as exact strings
* visual shell: `eos_gfx` draws pixels, lines, boxes, fills, bitmaps and
  1x/2x text into the 1 KiB buffer; `eos_screen` owns one focus stack and
  draws the home, parameter, step, pattern, song, sample, system, boot and
  dialog screens from the live pattern and UI state. Every shell screen has
  the fixed `S1 P01 120 PLAY B1` status row (with `*` when the pattern is
  unsaved), a title, a body, the 11-label knob rail
  (`LV PA PI RS EG MD AT IF DE OS MS`) and a footer; the boot screen has no
  rail or footer. The PERFORM body is the 4 by 4 part grid plus an inspector
  row for the selected part's level, cutoff and pan. The SEQUENCE body is two
  rows of eight step cells with `#`/`.`/`F`/`S`/`T`, the playhead, the focus
  ring and a lock dot, plus the step inspector. The SOUND body is two rows of
  eight parameter cells over a graph that follows the part's filter, envelope,
  oscillator, matrix and sample values. The LIBRARY pattern body is two rows of
  eight storage cells with `*`/`.`, the selected slot inverse, and the live
  name, length, tempo and `SAVED`/`DIRTY` slot line. The name and performance
  text overlays use the same status line. A knob turn shows a 1.5 second overlay
  with the name, value, bar and range, and leaves the rail visible. Dialogs
  stack; the newest is visible and PERFORM clears the stack. Workspace keys
  push their screen, `EXIT` pops the stack and moves the workspace with it.
  The screen suite covers the primitives, the stack, the status row, the five
  bands, the PERFORM grid and inspector, the SEQUENCE grid, playhead, focus
  ring and lock dot, the SOUND pages and their graph, the LIBRARY pattern grid
  and its dirty-load prompt, the dirty mark, the rail and its selected-label
  inversion, the overlay, the dialog stack, a held button, the toast timeout,
  the parameter and utility pages, and a 128 by 64 hash for each screen plus
  the dialog and toast; the panel suite covers the workspace mapping, the
  stack walk, held keys, the modal dialog and the 30 Hz LED cache; the action
  suite runs the real part, master, lock, step-detail and performance knob
  routes, the three encoders and their exact overlays, every save and load
  result, and every sample import result. The utility values and sample header
  are placeholders
* modulation: `TOUCH_SCALE` in performance hands knob 1 to the mod wheel and
  knob 2 to aftertouch; the values are clamped, published in the control
  block and read back as `Mod Whl` and `Aftertch` matrix sources. The key
  LED and a `TOUCH CTL ON` screen with both values show the mode, so the
  first two knobs never stop editing pan and glide without a sign
* memory: the suite also runs under the address and undefined behaviour
  checkers (`make sanitize`), which caught a bad bar LED index in the tests
* shared layout: the size of every published record and the offset of every
  block and transport field are pinned, so the separately built CPU and DSP
  cannot drift without a version bump
* DSP render: the engine runs on the host against the shared block mapped at
  its target address and the output is measured, not just compiled. Twelve
  engine bugs fell out before any hardware: global parameters the engine
  never decoded, a filter coefficient clamped past its stable range, a full
  scale conversion that wrapped the loudest samples to INT32_MIN, insert
  effect edits that never reached the effect, a glide that only ramped
  upward so a downward slide stayed on the old note, sample playback at a
  hundredth of its rate, a one shot that started over inside its step, and
  a coefficient floor that made the bottom quarter of the cutoff knob inert,
  a filter envelope sweep that was linear in hertz and so did all its work
  in the last fifth of the attack, and a noise source that only moved every
  256 frames, so it was a ramp that a closed filter passed as DC, a phase
  distortion that multiplied the pitch instead of bending the waveform, and
  a plucked string with an excitation of zero, which never sounded, a
  plucked string damped with a three point average that ran once per sample
  and so forty six times per lap at C6, which took the note down to nothing
  in a few milliseconds and left it too short to have a period at all, a
  decay scaled by the inverse of the string's length, which rang low notes
  for a second and killed high ones in a few laps, and an excitation spread
  over the whole line, which laid a broadband click over the pluck and hid
  the string's period from the measurement that was meant to check it
* master effect: MFX_SEND reaches every model in turn and wraps back to none,
  MFX_HOLD puts mix, A, B and C on the first four knobs, and the bars show
  which knob page the part is on
* filter envelope: the coefficient ignores it at zero, opens with a positive
  amount, closes with a negative one, is clamped either way, and moves the
  cutoff evenly in octaves so a sweep of the same depth sounds the same
  speed at the top and the bottom of the range
* envelope sources: a closed envelope is zero, a full one is the top of the
  matrix range, and the conversion clamps
* step random: the same step and part give the same value, the next step
  differs, and it stays in the matrix range
* lock modes: reverse, ping pong and forward indices agree with the playhead,
  and a reverse part's locks reach the ring
* lock editing: a focused step takes the knob instead of the part, a repeated
  knob turn updates the same lock, PART_ERASE clears it, ENTER copies the
  step's locks and SHIFT + ENTER pastes them, and `PERFORM` is left
  alone
* patch file format, CRC, truncation, bad magic and out-of-range fields
* scene mute/solo with crossfade gains

The DSP engine builds and renders on the host (`make -C test dsp`), so its
samples are real even though the Blackfin build is not. What is still
unverified for it: building with `bfin-elf-gcc`, the struct layouts that
compiler picks, timing under the kernel and the codec's own path.
The panel and sample files now link into the host suite, and the
NULL-storage save, load and sample routes run there. The rest of the panel
app is syntax checked (`make -C test syntax`, also run by CI), which catches
type and warning mistakes but proves nothing about linking or behaviour:

* `cpu/src/apps/electribeos/electribeos.c` — boot sequence, run loop and publishing
* `cpu/src/apps/electribeos/eos_app_panel.c` — panel callbacks, LEDs and display; the save and load routes, paint cadence and LED message cache are host-tested
* `cpu/src/apps/electribeos/eos_app_sample.c` — WAV import into the arena; the no-card route is host-tested
* `cpu/src/apps/electribeos/eos_panel_actions.c` — knob, storage and sample routes, host-tested

The panel is wired to the workspace state machine: pads, bars, SHIFT,
workspaces, scene and mute edits all go through `eos_ui`, and the app lights
the pads
and bars from the same model it acts on. On boot, and whenever the selected part
changes, the app publishes the part's stored parameters and the master effect
settings through the shared parameter block, so what the pattern holds is
what the DSP plays. The exact publisher and cache path are owned by the
shared-ABI workstream; see `docs/STATUS.md` for what has been observed.

The earlier CPU-clocked sequencer, voice pool and engine (`eos_seq.c`,
`eos_voice.c` and `eos_engine.c`) are gone; nothing called them after the
playhead moved to the DSP. `eos_seq.h` remains because it holds the step
fields, flags and part length that the UI, storage and DSP share.

Patterns are saved to and loaded from the SD card through `eos_storage` and
its FatFS backend (`/EOS/PAT_nnn.eospat`). The `LIBRARY` patterns view is a
browser
over all 250 slots: pads pick a slot on the page, bars pick pages 1..8,
`LEFT`/`RIGHT` walk the sixteen pages, `WRITE` saves and `ENTER` loads.

Samples come in as 16 bit PCM WAV through a streaming importer: the file is
read in 512 byte pieces, checked into a running CRC, packed into 32 bit
words and pushed over the link, so a long stereo file costs a small buffer
rather than megabytes of RAM. The CPU allocates in the 15 MiB arena,
publishes a registry entry, and the DSP rebuilds its bank on every sequence
change. `SHIFT` + `WRITE` imports `/EOS/SMP_nnn.wav` for the selected part's
sample slot: the header sizes the arena allocation, the file streams to the
DSP over the link, and the registry entry is published when it lands.
`CHORD` latches played notes and `STEP_JUMP` jumps to the next bar; both
are functions, not workspaces. Effects
exist and are hosted on both signal paths (a mono insert per part, a
stereo master bus), but only the master bus is reachable from the panel
parameters so far; insert edits are wired through `_update_coefficients`.

Lock behaviour on reverse, pingpong and random parts is an open product and
engineering question. It is tracked in `docs/STATUS.md` and the UI must show
when a part cannot honour a lock; do not treat this historical paragraph as
current behaviour.
