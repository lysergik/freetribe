# Status and evidence

Status: active ledger
Owner: integrator
Last reviewed: 2026-12-10

This is the only document that says what the project has proven. It is not a
progress percentage and it is not a release claim. For the owner-requested
planning view, see `docs/PROGRESS.md`; it is an estimate and does not change
this ledger.

Status words are defined in `docs/README.md`: `SPEC`, `BUILT-HOST`, `WIRED`,
`TARGET-VERIFIED`, `BLOCKED`, `DEFERRED`.

## Current headline

The portable logic and the DSP render path are well covered on the host. The
ARM application and the DSP kernel have been cross-linked, but **no part of
this firmware has been flashed or run on an Electribe 2**. The instrument is
therefore not `TARGET-VERIFIED` in any area.

Last recorded host suite, on the merged `electribeos` tree:

| Suite | Count | Meaning |
| --- | ---: | --- |
| Host logic (`make -C test`) | 2320 checks | Portable sequencing, formats, storage, UI model, shared layout, boot policy, the DSP fallback policy, panel paint, panel routes, the sample manager, the pattern lifecycle, the performance controls, the song model, the song file, the song card path, song recovery and the LIBRARY songs list |
| Sanitizers | all three suites | ASan and UBSan pass |
| Syntax | target sources | `-Werror -fsyntax-only`; not a link or a run |

Counts move as tests are added. Do not copy them into five documents. If a
count is needed, link here.

## Area ledger

| Area | What is proven | Evidence | Status | Next gate |
| --- | --- | --- | --- | --- |
| Build and link | ARM kernel and DSP images cross-link with the recorded toolchains and sizes; the DSP uses `-mcpu=bf523` | build log: `kernel.bin` 1,100,174 B; primary DSP `boot.ldr` 50,800 B; `attenuate.ldr` 19,764 B | `BUILT-HOST` | A clean build in CI from a fresh checkout |
| Boot and DSP handshake | The loader result, the ready deadline, the bounded retry, the protocol version check, the profile request and the fault reason are host-tested; the state machine is parsed | `test_proto` boot policy and version checks, `svc_dsp` and `dev_dsp` syntax checks; no hardware log | `WIRED`, `BLOCKED` on hardware | Boot log from a board; DSP `SYSTEM_READY` and its version observed; the fault screen seen |
| DSP boot fallback | The boot policy re-arms for a second `.ldr` after a loader, ready or version fault; the protocol-compatible `attenuate` image is the default, the stock BF523 image is second | `test_proto` fallback tests, `svc_dsp` syntax | `BUILT-HOST` | A board run with the primary and the `attenuate` fallback |
| Runtime debug channel | The kernel queues boot, fallback, ready and failure lines; a MIDI task drains them over TRS as `F0 <text> F7` | `test_uevent` task table, `svc_debug` and `svc_midi` kernel syntax | `WIRED` | A MIDI monitor sees the boot lines on target |
| Shared block ABI | Sizes and offsets are pinned by the host suite; version is checked | `test_proto` | `BUILT-HOST` | Both processors running the same version on target |
| DSP engine | Voices, oscillators, filters, envelopes, effects and sampler render on the host; the BF523 cross-build links | `make -C test dsp`, 217 checks; `dsp.elf` 176,381 B, `boot.ldr` 50,800 B | `BUILT-HOST` | BF523 cycle count at 48 kHz, no overrun |
| DSP cost | Instruction counts and host timing exist for named patches; the oscillator common/special split is ported; `.sbss`/`.bss` is in runtime SDRAM | `ELECTRIBEOS.md` measurement tables, `bench_dsp` | `BUILT-HOST` (proxy) | Target cycle counter; replace the 400 MHz and 1 IPC assumptions; re-measure the SDRAM `.bss` |
| Sequencer and playhead | 128 steps, part lengths, swing, micro, ratchet, probability, seek, chains; the CPU publisher feeds the DSP consumer through the shared block | Host suite, `test_dsp` publisher test | `BUILT-HOST` | Play a pattern on target without dropout |
| Pattern playback | The real CPU publisher, shared block, DSP playhead and panel PLAY/STOP routes are host-tested together | `test_dsp` publisher test, `test_app_routes` | `BUILT-HOST`, `BLOCKED` on hardware | A pattern walks and a pad sounds on the instrument |
| Panel routes | Every button, pad, knob and encoder callback reaches the app; the KEYBOARD pad publishes live notes through the shared ring | `test_app_routes` | `BUILT-HOST`, `BLOCKED` on hardware | A panel packet and a pad note while audio runs |
| Parameter locks | Lock scheduling and host routes | Host suite | `BUILT-HOST` | Locks land on the frame of the step on target |
| CPU app and panel | The app panel and sample sources link on the host; the NULL-storage save, load and sample routes, the record pad route, the dirty-pattern load prompt, the card occupancy rescan, the 30 Hz paint throttle, real screen timers and the LED message cache, PLAY/STOP, every button, pad, knob and encoder route and SHIFT + knob control all are host-tested | `make -C test`, `test_app_routes`, `test_panel_led`, `test_actions` | `BUILT-HOST` | Panel packets, LEDs and display on hardware |
| Screen shell | Ten screen kinds and overlays render to a 128 by 64 host buffer; every non-boot screen keeps the status, title, body, knob rail and footer bands; the SEQUENCE grid draws the playhead, focus ring and lock dot; the SOUND pages draw a graph from the part; the LIBRARY pattern grid draws card occupancy, the selected slot and the save state | `test_screen`, `test_panel` | `BUILT-HOST` | Real LCD, no stale frame, frame budget on ARM |
| UI data wiring | The PERFORM grid, its inspector row, the SEQUENCE grid with playhead, focus ring, record and lock dot, the SOUND pages and their live graph, the LIBRARY pattern grid with card occupancy, selected slot, detail and dirty load prompt, and the unsaved mark are live; the SONG, SAMPLE and SYSTEM screens use live state or explicit unknown values, the sample detail opens from the SOUND sampler page, draws PCM, edits start/end/loop/tune/root and auditions while ENTER is held, and the sample list opens with SHIFT + KEYBOARD, imports with WRITE, assigns with SHIFT + ENTER and pages with the bars | `test_screen`, `test_app_routes`, `test_actions` | `WIRED` | `docs/UI.md` workspaces with live data and no placeholders |
| Storage | Save/load/recovery over a stream backend; mount status mapping, more than eight backups, a failed repair, the card dialogs and the NULL-storage save, load and sample routes are host-tested; atomic order modelled | `test_storage`, `test_actions`, `test_app_routes` | `BUILT-HOST` | SD card mount, save, load and power cycle |
| Pattern files | Tagged EOSP sections, CRC32, round trip, truncation and bad magic rejection, semantic validation of part, step, master and chain fields, a lock-count guard, and scene bits masked | `test_proto`, `test_storage` | `BUILT-HOST` | Save, load and power cycle on a card |
| Pattern lifecycle | Save as, temporary save and reload, clear slot, initialise, rename, copy and paste run through the real panel routes against a RAM backend that renames and lists like FatFS; the tests load the stored file back; an occupied slot, a clear and an initialise ask first; the two full-pattern history copies are capped at 192 KiB (0.25% of the 64 MiB external RAM) and a route test proves they stay independent; chain run and clear have route tests | `test_app_routes`, `test_ui` | `BUILT-HOST` | The same routes on a card and a panel; a target memory high-water measurement |
| Samples | WAV parse/import, whole-frame and arena bounds, bank, loop seam, last half-word padding | `test_sample` | `BUILT-HOST` | WAV import and playback on target |
| MIDI and USB | TRS MIDI RX/TX and the sysex debug drain are wired; the USB stack cross-builds, but the service is a stub | `svc_midi`, `svc_debug`, `dev_usb`, `test_uevent` | `WIRED`; USB `BLOCKED` | A MIDI monitor sees the boot lines; USB mode later |
| Songs | The song model, bar-clock playback (repeats, transpose, scene, bars, loop), the song file format, the chain that belongs to the song, the card save/load with the pattern's atomic order, the recovery/erase pass, and the LIBRARY songs list and chain editor are host-tested; a pattern no longer holds a chain and version 1 files still load; no card or LCD has run them | `test_song`, `test_ui` | `BUILT-HOST` | Save and load a song on a card; play it on target |
| Projects | Target design; current files are patterns and songs | `usermanual.md` chapters 11, 15 | `SPEC` | Project container |
| Diagnostics | The boot log runs in the real startup path and names each task and failure; a DSP boot fault logs its reason and traps with it; the watchdog is still specified | `main.c`, `knl_tasks.c`, `svc_panel.c`, `svc_dsp.c`, `dev_dsp_boot.c`; kernel syntax only | `WIRED` for the log and the fault, `SPEC` for the watchdog | A serial log from a board; the fault screen seen |
| Hardware | Nothing flashed, no card touched, no panel input read | — | `BLOCKED` | P0 gates in `docs/ROADMAP.md` |

## What is not verified

These are the claims that must not be made yet:

- That the kernel boots, or that the DSP completes its handshake.
- That a pattern plays at 48 kHz without dropout.
- That the 400 MHz clock and one-instruction-per-cycle model are right.
- That 32 voices fit; the working target is about 14, not 32.
- That the panel, LEDs, encoders, touch strip or display work.
- That a card save survives a power cycle.
- That a WAV imports and plays from the arena.
- That MIDI or USB works.
- That the screen layout is usable by a player; the mockups are drawings.

## How to update this ledger

1. Add or change one row, not a paragraph of history.
2. Name the command, test or hardware observation that produced the evidence.
3. Use the status words exactly.
4. If the evidence is a host test, do not write `WIRED` or
   `TARGET-VERIFIED`.
5. If a number changes, update the owning table and link to it; do not paste
   the number here unless this ledger is the owner.
6. A regression moves the row back. It does not get a footnote.
