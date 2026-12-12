# Status and evidence

Status: active ledger
Owner: integrator
Last reviewed: 2026-12-11

This is the only document that says what the project has proven. It is not a
progress percentage and it is not a release claim. For the owner-requested
planning view, see `docs/PROGRESS.md`; it is an estimate and does not change
this ledger.

Status words are defined in `docs/README.md`: `SPEC`, `BUILT-HOST`, `WIRED`,
`TARGET-VERIFIED`, `BLOCKED`, `DEFERRED`.

## Current headline

The portable logic and the DSP render path are well covered on the host. The
ARM application and the DSP kernel have been cross-linked. The SD-card
bootloader has been started on an Electribe 2: it mounted the card, listed
`kernel.bin` and reached the boot action; the kernel jump then appeared to
freeze. The bootloader now writes `EOSBOOT.LOG` to the card and enters the
kernel with the MMU and caches off. The kernel appends its own stages to the
same file, and the B8P15 board-ready wait is bounded so a missing handshake
cannot hide every later stage. No kernel or DSP behaviour is
`TARGET-VERIFIED`. The board procedure and evidence capture for the blocked
P1 tasks are in `docs/BRINGUP.md`.

Last recorded host suite, on the current tree:

| Suite | Count | Meaning |
| --- | ---: | --- |
| Host logic (`test_eos`) | 3548 checks | Portable sequencing, formats, storage, UI model, shared layout, boot policy, panel paint, panel routes, the sample manager, the pattern lifecycle, the performance controls, the parameter registry, the insert effect catalog and its B/C controls, the master effect controls and tempo sync, the transport-free MIDI input router and its task/app bridge, MIDI program-change pattern loading, MIDI clock input and output timing, the clock source and transport bridge, the live SONG and SYSTEM screens, the song model, the song file, the song card path, song recovery, the LIBRARY songs list, the project container, project recovery, and the first-run factory project on an empty card |
| MIDI service (`test_svc_midi`) | 10 checks | The real `svc_midi_process` initialises once, reaches the run state and passes one queued byte to the FSM; stubs replace the FSM and UART |
| DSP render (`make -C test dsp`) | 220 checks | The real DSP engine renders blocks on the host; the BF523 cross-build links |
| Bootloader program loader (`test_program_loader`) | 24 checks | Detects ELF, VSB and the flat `FTKERNL1` kernel image, checks the DDR window and copies segments; no SD card or target register is involved |
| Sanitizers | all host suites | ASan and UBSan pass: 3545 logic, 220 render, 64 queue, 10 MIDI, 24 program loader |
| Syntax | target sources | `-Werror -fsyntax-only`; not a link or a run |

Counts move as tests are added. Do not copy them into five documents. If a
count is needed, link here.

## Area ledger

| Area | What is proven | Evidence | Status | Next gate |
| --- | --- | --- | --- | --- |
| Build and link | ARM kernel and DSP images cross-link with the recorded toolchains; the DSP uses `-mcpu=bf523` | build log: `kernel.bin` 1,102,370 B; primary DSP `boot.ldr` 52,996 B; `attenuate.ldr` 19,764 B | `BUILT-HOST` | A clean build in CI from a fresh checkout |
| Boot and DSP handshake | The loader result, the ready deadline, the bounded retry, the protocol version check, the profile request and the fault reason are host-tested; the state machine is parsed | `test_proto` boot policy and version checks, `svc_dsp` and `dev_dsp` syntax checks; no hardware log | `WIRED`, `BLOCKED` on hardware | Boot log from a board; DSP `SYSTEM_READY` and its version observed; the fault screen seen |
| SD-card bootloader | The second-stage image links at `0x80000000` and keeps code and BSS below the MMU page table; it mounts the card, browses directories and files with the encoder and `ENTER`, and loads ELF, VSB or a flat `FTKERNL1` `.bin` into the DDR window at `0xC0000000`; the host loader sends only the bootloader. A board report shows the first-stage load, SD mount, browser and `kernel.bin` selection working; the kernel jump froze. The bootloader appends `EOSBOOT.LOG` and disables the MMU and caches before the jump. | Board report; `cmake --build build-boot --target bootloader`: 96,848 B `.bin`, 96,848 B OC_RAM; `make -C test test_program_loader`: 24 checks; `make -C tools test` | `WIRED`; `BLOCKED` on the kernel jump | Rebuild, load it through the Hacktribe first stage, select `kernel.bin`, read `EOSBOOT.LOG` and confirm the kernel reaches a visible screen |
| Shared block ABI | Sizes and offsets are pinned by the host suite; version is checked | `test_proto` | `BUILT-HOST` | Both processors running the same version on target |
| DSP engine | Voices, oscillators, filters, envelopes, effects, the per-part master send, tempo sync and the sampler render on the host; the BF523 cross-build links | `make -C test dsp`, 220 checks; `dsp.elf` 178,461 B, `boot.ldr` 52,996 B | `BUILT-HOST` | BF523 cycle count at 48 kHz, no overrun |
| DSP cost | Instruction counts and host timing exist for named patches; the oscillator common/special split is ported | `ELECTRIBEOS.md` measurement tables, `bench_dsp` | `BUILT-HOST` (proxy) | Target cycle counter; replace the 400 MHz and 1 IPC assumptions |
| DSP boot fallback | The boot policy re-arms for a second `.ldr` after a loader, ready or version fault; the protocol-compatible `attenuate` image is the default, the stock BF523 image is second when a local copy exists; the parser resets on every attempt | `test_proto` fallback tests, `svc_dsp` syntax | `BUILT-HOST` | A board run with the primary and the `attenuate` fallback |
| Runtime debug channel | The kernel queues boot, fallback, ready and failure lines; the MIDI task drains them over TRS as `F0 <text> F7` | `test_uevent` task table, `test_svc_midi`, `tools/verify_bringup_log.py` self-test, `svc_debug`, `svc_midi`, `main.c`, `svc_panel.c` and `svc_dsp.c` kernel syntax | `WIRED` | A MIDI monitor sees the boot lines on target |
| Sequencer and playhead | 128 steps, part lengths, swing, micro, ratchet, probability, seek, chains; the CPU publisher feeds the DSP consumer through the shared block | Host suite, `test_dsp` publisher test | `BUILT-HOST` | Play a pattern on target without dropout |
| Pattern playback | The real CPU publisher, shared block, DSP playhead and panel PLAY/STOP routes are host-tested together | `test_dsp` publisher test, `test_app_routes` | `BUILT-HOST`, `BLOCKED` on hardware | A pattern walks and a pad sounds on the instrument |
| Panel routes | Every button, pad, knob and encoder callback reaches the app; the KEYBOARD pad publishes live notes through the shared ring | `test_app_routes` | `BUILT-HOST`, `BLOCKED` on hardware | A panel packet and a pad note while audio runs |
| Parameter locks | Lock scheduling and host routes | Host suite | `BUILT-HOST` | Locks land on the frame of the step on target |
| CPU app and panel | The app panel and sample sources link on the host; the NULL-storage save, load and sample routes, the record pad route, the dirty-pattern load prompt, the card occupancy rescan, the 30 Hz paint throttle, real screen timers and the LED message cache, PLAY/STOP, every button, pad, knob and encoder route and SHIFT + knob control all are host-tested | `make -C test`, `test_app_routes`, `test_panel_led`, `test_actions` | `BUILT-HOST` | Panel packets, LEDs and display on hardware |
| Screen shell | Ten screen kinds and overlays render to a 128 by 64 host buffer; every non-boot screen keeps the status, title, body, knob rail and footer bands; the SEQUENCE grid draws the playhead, focus ring and lock dot; the SOUND pages draw a graph from the part; the LIBRARY pattern grid draws card occupancy, the selected slot and the save state | `test_screen`, `test_panel` | `BUILT-HOST` | Real LCD, no stale frame, frame budget on ARM |
| ARM emulator | The ARM kernel boots under Unicorn to `user init ok`, runs 100,000,000 instructions without a fault, paints a 128 by 64 PBM, and writes a 547-byte sysex boot log; the SWI yield and LCD GPIO path are modelled | `docs/EMULATOR.md`, `python3 tools/emulator/eos_emu.py --max-instructions 100000000 --lcd-out /tmp/electribe.pbm --sysex-raw /tmp/eos-emulator.sysex` | `BUILT-HOST` | A CI smoke run; the emulator still has no Blackfin, codec, SD card or panel MCU |
| UI data wiring | The PERFORM grid, its inspector row, the SEQUENCE grid with playhead, focus ring, record and lock dot, the SOUND pages and their live graph, the LIBRARY pattern grid with card occupancy, selected slot, detail and dirty load prompt, and the unsaved mark are live; the SONG list and editor draw the live song map, entries, length and tempo, the SYSTEM project page draws the loaded project name, tempo, key, scale and counts when the selected slot is the loaded slot, and an explicit empty state for any other slot, the GLOBAL page draws the live swing, card state and shared-block version, the sample detail opens from the SOUND sampler page, draws PCM, edits start/end/loop/tune/root and auditions while ENTER is held, and the sample list opens with SHIFT + KEYBOARD, imports with WRITE, assigns with SHIFT + ENTER and pages with the bars | `test_screen`, `test_app_routes`, `test_actions` | `BUILT-HOST` | Real LCD and a player workflow on hardware |
| Parameter registry and MIDI map | One record per part parameter holds its name, range, default, flags, page, knob and CC; the knob pages, the lock gate and the CC/NRPN lookups read that record; the host test walks all 60 records and checks the factory CC map; the router parses CC and NRPN, and the app bridge applies them to the selected part's MIDI channel, marks the pattern dirty and publishes the parameters; the kernel creates the TRS MIDI task and a successful FSM init reaches its run state | `test_param`, `test_midi`, `test_app_routes`, `test_uevent`, `test_svc_midi` | `WIRED` for the task and app bridge; `BUILT-HOST` for the router and service state; `BLOCKED` on hardware | A controller changes a parameter by CC and by NRPN on target |
| MIDI clock input | The router reports clock, start, continue and stop bytes through a realtime callback without disturbing a CC or NRPN message in progress; a transport-free follower averages 24 half-millisecond intervals into a 20 to 300 BPM result, starts a new window after a zero interval or a gap over 500 ms, and tracks start, continue and stop; clock-source selection, live transport and clock send are not implemented | `test_midi`, `test_midi_clock` | `BUILT-HOST` | A controller clock drives the tempo and transport on target |
| MIDI clock output | A tempo and a half-millisecond timestamp produce the number of `0xF8` bytes due at 24 PPQN; the rate is exact over one second at 20, 60, 120 and 300 BPM, a tempo change keeps phase, stop sends nothing, and a gap over 500 ms drops the backlog; the app loop sends start, 24 ticks per beat and stop from the internal transport through `ft_send_midi_byte`, and the `SYSTEM MIDI` page switches it on and off; no target port is present | `test_midi_clock`, `test_app_routes` | `BUILT-HOST` | A controller or DAW receives clock from the instrument on target |
| MIDI clock source and transport | The app registers the realtime clock, start, continue and stop callbacks; external source follows the 24-tick follower into the live BPM, start and continue set the transport, stop clears it, internal source ignores all four, and following a clock does not dirty the pattern; the `SYSTEM MIDI` page switches `CLOCK INT`/`MIDI` with `ENTER`, and an external source does not echo clock bytes; no target port is present | `test_app_routes`, `test_screen` | `BUILT-HOST` | A controller drives the tempo and transport on target |
| Storage | Save/load/recovery over a stream backend for patterns, songs and projects; project `.tmp`/`.bak` recovery, mount status mapping, more than eight backups, a failed repair, the card dialogs and the NULL-storage save, load and sample routes are host-tested; atomic order modelled | `test_storage`, `test_project`, `test_actions`, `test_app_routes` | `BUILT-HOST` | SD card mount, save, load and power cycle; a real card pull or interrupted install |
| Pattern files | Tagged EOSP sections, CRC32, round trip, truncation and bad magic rejection, semantic validation of part, step, master and chain fields, a lock-count guard, and scene bits masked | `test_proto`, `test_storage` | `BUILT-HOST` | Save, load and power cycle on a card |
| Pattern lifecycle | Save as, temporary save and reload, clear slot, initialise, rename, copy and paste run through the real panel routes against a RAM backend that renames and lists like FatFS; the tests load the stored file back; an occupied slot, a clear and an initialise ask first; the two full-pattern history copies are capped at 192 KiB (0.25% of the 64 MiB external RAM) and a route test proves they stay independent | `test_app_routes`, `test_ui` | `BUILT-HOST` | The same routes on a card and a panel; a target memory high-water measurement |
| Samples | WAV parse/import, whole-frame and arena bounds, bank, loop seam, last half-word padding | `test_sample` | `BUILT-HOST` | WAV import and playback on target |
| MIDI and USB | The transport-free input router parses CC, NRPN and program change; CC 0 selects a bank and a program change loads that pattern slot through the app bridge on the selected channel; the TRS MIDI task is in the kernel task table and reaches its run state; the sysex debug drain uses the same task; no controller, UART or board has run it; the app bridge follows an external clock into the live tempo and transport, and the internal transport sends clock when the `SYSTEM MIDI` page enables it; the USB stack cross-builds but `svc_usb` is a stub | `test_midi`, `test_app_routes`, `test_uevent`, `test_svc_midi`, `svc_debug` syntax | `BUILT-HOST` for the router and program-change bridge; `WIRED` for TRS input and the debug drain; `BLOCKED` on hardware; `SPEC` for USB | A controller changes a parameter, loads a pattern by program change, drives the clock and transport and a MIDI monitor sees the boot lines on target; USB mode |
| Songs | The song model, bar-clock playback (repeats, transpose, scene, bars, loop), the song file format, the chain that belongs to the song, the card save/load with the pattern's atomic order, the recovery/erase pass, the LIBRARY songs list and chain editor draw the live entries; the song list save, load and erase panel routes against the RAM card are host-tested; a pattern no longer holds a chain and version 1 files still load; no card or LCD has run them | `test_song`, `test_ui`, `test_app_routes` | `BUILT-HOST` | Save and load a song on a card; play it on target |
| Projects | A `PRJ_nnn.eosproj` file carries the name, tempo, key root, scale and the pattern, song and sample slot lists with a fixed layout and CRC32; save, overwrite, load, erase, the `PRJ.LAST` pointer, COLLECT, a copied card image, the panel boot load, the retry for a card that mounts after attach, its corrupt-file and bad-CRC stop cases, its give-up after the paint limit, a mounted empty card that gets a default pattern and project in slot 0, the second boot that loads it, an existing pattern that is not claimed, a failed factory save that leaves the live pattern and retries, and the SYSTEM PROJECT page save, load and collect are host-tested; the page draws the loaded project name, tempo, key and counts | `test_project`, `test_app_routes` | `BUILT-HOST` | Boot a blank card to the factory project and power-cycle it |
| Diagnostics | A 32-entry boot log ring records the board, startup, task, panel and DSP stages and names failures; the same lines queue for the TRS sysex drain; a DSP boot fault logs its reason and traps with it; the kernel also appends named board sub-stages, display, panel, DSP and user-task stages to `EOSBOOT.LOG` on the card, and a B8P15 timeout is recorded instead of waiting forever; the semihosting SWI no longer aliases the FreeRTOS yield; the watchdog is still specified | `knl_bootlog.*`, `knl_sdlog.*`, `test_bootlog`, `main.c`, `dev_board.c`, `semihosting.S`, `knl_tasks.c`, `svc_display.c`, `svc_panel.c`, `svc_dsp.c`, `usr_main.c`, `dev_dsp_boot.c`, `svc_debug.c`, `tools/verify_bringup_log.py` self-test; kernel syntax and cross-build | `WIRED` for the log, the fault and the sysex drain; `SPEC` for the watchdog | A sysex or card log from a board; the fault screen seen |
| Hardware | The SD-card bootloader has run from RAM on a board: it mounted the card, listed `kernel.bin` and reached the boot action; the kernel did not reach a visible screen. No kernel, DSP, application panel or card write has run. | Board report; `EOSBOOT.LOG` is the next evidence | `BLOCKED` | Read the boot log, then confirm the kernel screen and the DSP handshake |

## What is not verified

These are the claims that must not be made yet:

- That the kernel boots, or that the DSP completes its handshake.
- That an emulator boot, or an LCD painted by the emulator, means the target
  display and panel paths work.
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
