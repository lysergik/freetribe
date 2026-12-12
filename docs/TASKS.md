# Active tasks

Status: active board
Owner: integrator
Last reviewed: 2026-12-11

This board holds the work that is ready or in progress. The order comes from
`docs/ROADMAP.md`. Detailed history stays in `TODO.md`.

## Current state (2026-12-11)

Integration branch: `electribeos`; the code head before this record was
`99cded0`. Fetch `origin/electribeos` for the current head. The BF523 DSP,
the `attenuate` fallback and the local-only stock image, the sysex debug channel and the
DSP parser reset are integrated from the `dsp/bf523-fallback` line. S6
(project recovery), S7 (MIDI program-change load) and S8 (factory project on
an empty card), S9 (MIDI clock input timing), S10 (MIDI clock output timing)
and S11 (MIDI clock source and live transport bridge) are done; S12 (per-part
master-effect send), S13 (insert effect catalog), S14 (insert B and C
parameters), S15 (master effect controls), S16 (tempo sync) and S17 (MIDI
clock setting and send) are done; B1 is merged on `electribeos`; no task is ready.
P3.7a (project page slot match) and P3.7 (live SONG and SYSTEM screens) are
done. P4.2c (fix the MIDI task init result check and test the run
state), P4.2b (wire the MIDI input router to the kernel MIDI task and the app
bridge), P4.2a (transport-free MIDI CC/NRPN input router), P3.3c, P3.4 (with
P3.4a to P3.4d) and P3.6 are done. The Unicorn ARM emulator from
`platform/emulator` is integrated; `docs/EMULATOR.md` owns its build, run and
limits. It is host-only and does not move a target gate. B2 (bootloader
handoff and the SD boot log) and B3 (the kernel stage log and the bounded
B8P15 wait) are done on the host; the board run is the next gate. The next
work is the hardware gates in `docs/ROADMAP.md` and the blocked tasks on this
board. The authoritative host counts are in `docs/STATUS.md`.
The nine blocked tasks share the board procedure and evidence table in
`docs/BRINGUP.md`; a task moves only when that evidence exists.

## Rules

- A task is `ready` only when it has a `done when` line and a file list.
- A task is `claimed` only when one agent owns it and has a branch.
- Read the claim rules in `docs/WORKFLOW.md`. A task that is not on this
  board is not claimed.
- Two tasks must not claim the same file. Split the interface first.
- A task moves to `done` only with evidence and document updates.
- Do not add a task here to bypass the roadmap phase gates.

## Priority key (toward the test-use build)

Priorities are relative to the first build a player can use for a hands-on
test, not to the finished product. The order still comes from
`docs/ROADMAP.md`; the priority says what the test-use milestone needs first.

| Priority | Meaning |
| --- | --- |
| `P0` | Unblocks the board and the audio clock. Nothing can be tested on hardware without it. |
| `P1` | Required for the first test-use build: boot, play, record, save and load a pattern, import and play a sample, every panel control, the core UI. |
| `P2` | Makes the test-use build comfortable: pattern lifecycle, songs and chains, performance controls, sample-detail polish. |
| `P3` | Completes the product after test use: project container, MIDI/USB, effects depth, diagnostics, hardening. |

## Test-use milestone

The first build that is useful to a player, not a demo. It is met when every
`P0` and `P1` task is done and observed on hardware:

- the kernel boots with a visible log, and the DSP reports ready and its
  protocol version;
- a pattern plays, a pad sounds and the panel does not block the audio;
- a pattern survives a card power cycle, and a WAV imports, assigns, plays and
  survives a reboot;
- PERFORM, SEQUENCE, SOUND, LIBRARY, the scene overlay and the sample manager
  are usable;
- every control in `ELECTRIBEOS-CONTROLS.md` reaches its route.

`P2` tasks are what make it fine rather than merely functional.

## Board

| ID | State | Priority | Task | Owner | Branch | Files | Done when | Blocked by | Next action |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| D0.1 | `done` | `P2` | Establish the documentation map, status, roadmap, workflow and UI contract | integrator | `docs/*` | `docs/`, root indexes | The new documents exist, root docs point to them, and no duplicated status claim remains | — | — |
| S1 | `done` | `P1` | Bound the sample arena, registry and bank, and send the last WAV half-word (audit P1.5) | Buffy | `electribeos` | `eos_sample_arena.*`, `eos_sample_bank.h`, `eos_wav.c`, `eos_app_sample.c`, `test_sample.c` | A bad header or registry entry is refused, a 3-frame mono WAV sends two words, and the host suite passes | — | — |
| S2 | `done` | `P1` | Make storage mount failures visible and recover every backup (audit P1.6) | Buffy | `electribeos` | `eos_storage.*`, `eos_storage_fatfs.*`, `eos_panel_actions.*`, `eos_app_panel.c`, `eos_app_sample.c`, `test_storage.c`, `test_actions.c`, `usermanual.md`, `ELECTRIBEOS.md`, `docs/UI.md`, `TODO.md` | A missing card, a non-FAT card and a mount failure each show their own dialog; recovery restores more than eight backups; a failed repair fails the mount; the host suite passes | — | — |
| S3 | `done` | `P1` | Drive the NULL-storage save, load and sample routes on the host (S2 follow-up) | Buffy | `electribeos` | `test/Makefile`, `test/test_eos.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | The host suite links `eos_app_panel.c` and `eos_app_sample.c`, calls the panel save, load and sample routes with NULL storage, and checks each mount dialog | — | — |
| S4 | `done` | `P1` | Validate patch files semantically (audit P1.7) | Buffy | `electribeos` | `eos_patch.*`, `eos_seq.h`, `eos_proto.h`, `eos_ui.h`, `eos_storage.*`, `test_proto.c`, `test_storage.c`, `usermanual.md`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | A well-formed file with an out-of-range channel, pad, scale, root, step, master or chain field is refused with a distinct error; fields the parser can clamp safely are repaired; scene mute/solo bits are masked; the live pattern stays; boundary values still load; the host suite passes | — | — |
| S5 | `done` | `P1` | Reduce panel and screen work in the 1 kHz loop (audit P1.8) | Buffy | `electribeos` | `eos_app_panel.*`, `eos_app.h`, `electribeos.c`, `svc_panel.*`, `svc_panel_led.*`, `CMakeLists.txt`, `test_app_routes.c`, `test_panel_led.c`, `test_eos.c`, `test/Makefile`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | Panel paint is time-throttled to 30 Hz on the 500 us clock, a repeated LED state sends no MCU message, toast and overlay timers use real elapsed time, and the host suite passes | — | — |
| S6 | `done` | `P3` | Recover interrupted project saves (host slice of P5.1) | openhands | `fix/project-recovery` | `cpu/src/apps/electribeos/eos_storage.*`, `test/test_project.c`, `docs/TASKS.md`, `docs/STATUS.md` | A project save interrupted after the old file moved to `.bak` is restored by `eos_storage_recover()`; a stale `.bak` and a `.tmp` are removed; the recovered project loads; more than eight project backups are repaired; the host suite passes | Target card-pull/install observation remains in P5.1 | Run the host recovery tests; leave P5.1 blocked on hardware. |
| S7 | `done` | `P3` | MIDI program-change pattern load (host slice of P4.2) | openhands | `feat/midi-program-change` | `cpu/src/apps/electribeos/eos_midi.*`, `cpu/src/apps/electribeos/eos_app_midi.*`, `test/test_midi.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | A bank-select CC followed by a program change loads the mapped pattern slot; the router reports channel, program and bank; a channel mismatch or an invalid slot loads nothing; the app route test loads a saved pattern through the registered callback; the host suite passes | Target MIDI input remains in P4.2 | Run the host router and app-route tests; leave the target gate blocked. |
| S8 | `done` | `P3` | Factory project on an empty card (host slice of P5.4) | openhands | `feat/factory-project` | `cpu/src/apps/electribeos/eos_app_panel.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | A mounted card with no `PRJ.LAST` and no `PAT_000` gets a default pattern in slot 0 and a project in slot 0; the last pointer is set; a second attach loads it; an existing pattern or project is not overwritten; a failed factory save leaves the defaults; the host suite passes | Target blank-card boot, samples, song content and factory reset remain in P5.4 | Run the host first-run and second-boot tests; leave P5.4 blocked on hardware. |
| S9 | `done` | `P3` | MIDI clock input timing (host slice of P4.2) | openhands | `feat/midi-clock-input` | `cpu/src/apps/electribeos/eos_midi.*`, `cpu/src/apps/electribeos/eos_midi_clock.*`, `test/test_midi.c`, `test/test_midi_clock.c`, `test/Makefile`, `test/test_eos.c`, `docs/TASKS.md`, `docs/STATUS.md` | The router reports clock, start, continue and stop bytes through a callback without disturbing running data; a follower turns 24 half-millisecond ticks into a clamped BPM and tracks running state; jitter, zero intervals and long gaps are handled; the host suite passes | Clock source selection, live transport and clock send remain in P4.2 | Run the router and follower tests; leave the target gate blocked. |
| S10 | `done` | `P3` | MIDI clock output timing (host slice of P4.2) | openhands | `feat/midi-clock-output` | `cpu/src/apps/electribeos/eos_midi_clock.*`, `test/test_midi_clock.c`, `test/test_eos.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md` | A tempo and half-millisecond timestamp produce the number of 0xF8 bytes due; 20 to 300 BPM is exact over one second, a tempo change keeps phase, stop sends nothing, and a gap over 500 ms drops the backlog instead of bursting; the host suite passes | App clock source, live transport and MIDI send remain in P4.2 | Run the output timing tests; leave the target gate blocked. |
| S11 | `done` | `P3` | MIDI clock source and live transport bridge (host slice of P4.2) | openhands | `feat/midi-clock-source` | `cpu/src/apps/electribeos/eos_app_midi.*`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md` | The app registers clock, start, continue and stop callbacks; external source follows the 24-tick follower into the live BPM, start and continue run the transport, stop stops it, internal source ignores all four, and following a clock does not dirty the pattern; the host suite passes | A screen setting, clock send and target port remain in P4.2 | Run the app clock tests; leave the target gate blocked. |
| S12 | `done` | `P3` | Per-part master-effect send (host slice of P4.3) | openhands | `feat/mfx-send` | `dsp/src/modules/electribeos/eos_dsp.h`, `eos_dsp_params.c`, `electribeos.c`, `eos_dsp_module.c`, `common/apps/electribeos/eos_fx_engine.*`, `eos_param.c`, `test/test_dsp.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md` | The render path forms a post-pan send bus scaled by a cached per-part `MFX SEND`, runs it through the master effect as a wet return, and keeps the dry part in the output; the default send is full, so a master effect still hears every part until the parameter is reduced; zero and full send are tested on the host | The remaining P4.3 `MFX SEND` semantics and target verification | Run the DSP send test; leave the target gate blocked. |
| S13 | `done` | `P3` | Restrict the insert menu to bypass and six shaping models (host slice of P4.3) | openhands | `feat/insert-catalog` | `common/apps/electribeos/eos_fx.h`, `eos_fx.c`, `eos_param.c`, `eos_fx_engine.c`, `test/test_host.h`, `test/test_engine.c`, `test/test_param.c`, `test/test_ui.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md`, `docs/ROADMAP.md`, `usermanual.md`, `TODO.md` | The insert catalog exposes bypass plus Overdrive, Wavefold, Bitcrush, Decimator, Ring Mod and Compressor; the type knob and step reach only those; a time-based insert value clamps to bypass; the DSP insert setter refuses a time-based model; the host suite passes | The insert B/C parameters followed in S14, the master labels in S15 and tempo sync in S16; `MFX SEND` semantics and target verification remain in P4.3 | Run the insert catalog and parameter tests; leave the target gate blocked. |
| S14 | `done` | `P3` | Wire insert B and C controls to the DSP (host slice of P4.3) | openhands | `feat/insert-params` | `common/apps/electribeos/eos_fx_engine.h`, `eos_fx_engine.c`, `dsp/src/modules/electribeos/eos_dsp_module.c`, `test/test_engine.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md`, `docs/ROADMAP.md`, `usermanual.md`, `TODO.md` | Overdrive tone, Wavefold symmetry, Bitcrush rate, Decimator jitter, Ring Mod depth and Compressor ratio and makeup reach the audio; the DSP defaults match the registry; the host suite passes | The master effect labels followed in S15 and tempo sync in S16; `MFX SEND` semantics and target verification remain in P4.3 | Run the insert parameter tests; leave the target gate blocked. |
| S15 | `done` | `P3` | Make the master effect A, B and C controls match their labels (host slice of P4.3) | openhands | `feat/master-controls` | `common/apps/electribeos/eos_fx.c`, `eos_fx_engine.c`, `eos_fx_engine.h`, `test/test_engine.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md`, `docs/ROADMAP.md`, `usermanual.md`, `TODO.md` | Chorus, flanger and phaser use A rate, B depth and C feedback; tremolo uses A rate, B depth and C shape; pingpong C is width; tape echo C is wow; reverb B is damp and C is predelay; compressor B is ratio and C is makeup; the host suite passes | Target verification remains in P4.3 | Run the master control tests; leave the target gate blocked. |
| S16 | `done` | `P3` | Follow tempo for the master time effects (host slice of P4.3) | openhands | `electribeos` | `common/apps/electribeos/eos_fx_engine.h`, `eos_fx_engine.c`, `eos_proto.h`, `eos_sync.c`, `cpu/src/apps/electribeos/eos_ui.c`, `eos_patch.c`, `dsp/src/modules/electribeos/eos_dsp.h`, `eos_dsp_fx.c`, `eos_dsp_clock.c`, `test/test_engine.c`, `test/test_storage.c`, `test/test_ui.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md`, `docs/ROADMAP.md`, `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `TODO.md` | `SHIFT` + `MFX_SEND` toggles `EOS_M_TEMPO_SYNC`; A selects a note division from 1/1 to 1/64 including triplets for the chorus, flanger, phaser, tremolo and delays; the DSP receives the sync flag and tempo; the host suite passes | `MFX SEND` semantics and target verification remain in P4.3 | Run the tempo sync tests; leave the target gate blocked. |
| S17 | `done` | `P3` | MIDI clock source setting and clock send (host slice of P4.2) | openhands | `electribeos` | `cpu/src/api/freetribe.c/h`, `cpu/src/apps/electribeos/eos_app_midi.c/h`, `electribeos.c`, `eos_app_panel.c`, `eos_screen.c/h`, `test/test_app_routes.c`, `test/test_screen.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md`, `docs/ROADMAP.md`, `docs/UI.md`, `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `TODO.md` | The `SYSTEM MIDI` page shows `CLOCK INT/MIDI` and `SEND ON/OFF`; `ENTER` switches the source and `WRITE` switches send; an internal transport sends start, 24 clock ticks per beat and stop, while an external source sends nothing; the host suite passes | A target MIDI port, persistence of the settings and the rest of the MIDI page remain in P4.2 | Run the MIDI page and clock send tests; leave the target gate blocked. |
| B1 | `done` | `P1` | SD-card second-stage bootloader and host loader | openhands | `electribeos` | `cpu/bootloader.lds`, `cpu/src/bootloader/core/*`, `cpu/src/bootloader/cmd/program_loader.*`, `cpu/src/bootloader/ui/*`, `cpu/src/bootloader/cmd/handoff.c`, `CMakeLists.txt`, `CMakePresets.json`, `build.sh`, `Dockerfile`, `.github/workflows/tests.yml`, `AGENTS.md`, `README.md`, `.gitignore`, `tools/sysex_boot.cpp`, `tools/Makefile`, `bin/sysex_boot.bin`, `test/test_program_loader.c`, `test/Makefile`, `docs/BOOTLOADER.md`, `docs/README.md`, `docs/TASKS.md`, `docs/STATUS.md` | The bootloader links at `0x80000000` below the MMU page table; the program-loader host test passes; the host loader self-test passes; the bootloader scans the SD card, shows the browser and loads a selected `FTKERNL1` kernel `.bin` at `0xC0000000`; no kernel is sent over SysEx | A board report shows the bootloader starts, mounts the card, lists `kernel.bin` and freezes after the boot action; the kernel jump is not verified | Merged to `electribeos`; read the B2 `EOSBOOT.LOG` before claiming the jump. |
| B2 | `done` | `P1` | Bootloader handoff fix and SD boot log | openhands | `bootloader-handoff-log` | `cpu/src/bootloader/cmd/boot_log.*`, `cpu/src/bootloader/cmd/handoff.c`, `cpu/src/bootloader/ui/ui_controller.c`, `docs/BOOTLOADER.md`, `docs/TASKS.md`, `docs/STATUS.md`, `bin/sysex_boot.bin`, `.gitignore` | The bootloader appends `EOSBOOT.LOG` through the file load and before the jump; the handoff disables the MMU and caches and leaves GPIO, pinmux, AINTC and vectors to the kernel; the production image builds and the host loader self-test passes | The board run after this change; the kernel screen is not yet seen | Load the new image, select `kernel.bin`, read `EOSBOOT.LOG` and report where it stops. |
| B3 | `done` | `P1` | Kernel boot-stage log and bounded B8P15 wait | openhands | `electribeos` | `cpu/src/kernel/knl_sdlog.*`, `cpu/src/kernel/main.c`, `cpu/src/kernel/device/dev_board.c`, `cpu/src/kernel/service/svc_display.c`, `cpu/src/kernel/service/svc_panel.c`, `cpu/src/kernel/service/svc_dsp.c`, `cpu/src/user/usr_main.c`, `cpu/src/kernel/system/startup/startup.c`, `cpu/src/kernel/system/semihosting.S`, `test/Makefile`, `docs/BOOTLOADER.md`, `docs/TASKS.md`, `docs/STATUS.md`, `bin/kernel.bin` | The kernel appends `kernel start_boot`, `main`, `board` and its sub-stages, `lcd`, `dsp`, `scheduler`, `startup`, `tasks`, then display, panel, DSP and user-task stages to `EOSBOOT.LOG`; the B8P15 wait times out after one second and records the reason instead of hanging forever; the semihosting SWI cannot alias the FreeRTOS yield; the kernel cross-builds and the kernel syntax pass is clean | The board run after the handoff log; the screen is not yet seen | Load `bin/kernel.bin`, boot, and report the last `kernel` line in `EOSBOOT.LOG`. |
| P1.0a | `blocked` | `P0` | Sysex debug log over TRS MIDI: ring, MIDI task drain, monitor script | openhands | `electribeos` | `svc_debug.*`, `svc_midi.c/h`, `knl_tasks.*`, `svc_dsp.c`, `main.c`, `svc_panel.c`, `tools/sysex_monitor.py`, `tools/verify_bringup_log.py`, `test/test_uevent.c`, `test/test_svc_midi.c`, `docs/DEBUG.md`, `docs/TASKS.md`, `docs/STATUS.md` | Host: the ring, the drain, the four-service task table and the verifier self-test pass; the boot ring is forwarded to sysex and cross-built; board: a MIDI monitor sees the boot lines | No board or TRS monitor | Follow `docs/BRINGUP.md`, capture the boot log with `tools/sysex_monitor.py` and check it with `tools/verify_bringup_log.py`. |
| P1.2a | `blocked` | `P0` | BF523 fallback image and boot diagnostics: second `.ldr`, one retry, both reasons logged | openhands | `electribeos` | `dev_dsp_boot.*`, `svc_dsp.c`, `CMakeLists.txt`, `dsp/dsp.lds`, `dsp/src/modules/attenuate/*`, `dsp/firmware/*`, `test/test_proto.c`, `docs/DSP.md`, `docs/TASKS.md`, `docs/STATUS.md` | Host: the fallback policy tests pass and the primary and `attenuate` images cross-build; board: the primary and the fallback both boot | No board | Boot the primary and the `attenuate` fallback on target and capture the sysex log. |
| P1.1 | `blocked` | `P0` | Boot log from the kernel, startup, panel and DSP tasks | Buffy | `electribeos` | `cpu/src/kernel/main.c`, `knl_tasks.c`, `knl_bootlog.*`, `svc_panel.c`, `svc_dsp.c`, `cpu/src/user/usr_main.c`, `test/test_bootlog.c`, `tools/verify_bringup_log.py` | A host-tested 32-entry ring records the board, startup, task, panel and DSP stages and names failures; the ring is forwarded to sysex; a board sysex log shows the same | `No Electribe 2 board; the sysex debug channel and the failure paths are host-tested only.` | Flash the kernel on a board, follow `docs/BRINGUP.md`, run `tools/sysex_monitor.py`, and record the task lines and any failure name. |
| P1.2 | `blocked` | `P0` | DSP ready handshake, protocol version, bounded retry and a visible fault | Buffy | `electribeos` | `svc_dsp`, `svc_dsp.h`, `dev_dsp_boot`, `svc_cpu.c`, `dsp_protocol_version.h`, `svc_debug.*`, `svc_midi.c/h`, `dsp/dsp.lds`, `dsp/firmware/*`, `dsp/src/modules/attenuate/*`, `test_proto`, `test/Makefile` | A loader failure, a missing ready message and a protocol version mismatch each produce a visible fault | `No board to observe SYSTEM_READY or the fatal screen; the BF523 primary and `attenuate` fallback images are built.` | Boot with the DSP held in reset and confirm DSP boot failed: no ready on the screen; then boot an image with another protocol version and confirm the mismatch message. |
| D0.2 | `done` | `P2` | Reconcile the manual, control map and TODO with the new authorities | Buffy | `electribeos` | `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `ELECTRIBEOS.md`, `TODO.md`, `README.md`, `docs/UI.md` | No contradiction on scene count, voice budget, workspace names or status words | — | — |
| D0.3 | `done` | `P2` | Documentation truth pass, priority key, test-use milestone and progress chart | openhands | `electribeos` | `docs/TASKS.md`, `docs/PROGRESS.md`, `docs/ROADMAP.md`, `docs/README.md`, `docs/STATUS.md`, `docs/WORKFLOW.md`, `README.md`, `AGENTS.md`, `SKILLS.md`, `TODO.md` | Every authoritative document names the same branch, count, screen count and test-use order; the priority key and progress chart exist | — | — |
| P1.3 | `blocked` | `P0` | Measure the real DSP clock and block cost | openhands | `electribeos` | DSP profiling path, `ELECTRIBEOS.md` | A target measurement replaces or labels the 400 MHz/1 IPC assumptions | — | Run the profile line on a board; the request path is in. |
| P1.4 | `blocked` | `P1` | Pattern playback: CPU publishes the pattern, DSP playhead walks it, panel PLAY and STOP drive it | openhands | `electribeos` | `common/apps/electribeos/eos_publish.*`, `eos_playhead.*`, `cpu/src/apps/electribeos/eos_app_panel.c`, `test/test_dsp.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | Host: publish and playhead agree on step and frame, and the panel PLAY/STOP routes set the transport; board: a pattern walks and a pad sounds on the instrument | `No Electribe 2 board; no pattern has played and no pad has sounded.` | Play a pattern on the instrument and record the step and the audio. |
| P1.5 | `blocked` | `P1` | Panel input reaches the real callbacks without blocking audio | openhands | `electribeos` | `svc_panel.*`, `cpu/src/apps/electribeos/eos_app_panel.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | Host: every button, pad, knob and encoder route has a callback test; board: a pad note and a panel edit are observed while audio runs | `No board to read a panel packet or a pad while audio runs.` | Press a pad and turn an encoder on the instrument while a pattern plays. |
| P1.6 | `blocked` | `P1` | Save, load and power-cycle one pattern on the SD card | — | — | `eos_storage.*`, `eos_app_panel.c`, `test/test_storage.c`, `test/test_app_routes.c`, `docs/STATUS.md` | Host: save/load and a failed save keep the old pattern; board: a saved pattern survives a power cycle | `No SD card and no board power-cycle run.` | Save a pattern on a card, power-cycle the instrument and load it. |
| P1.7 | `blocked` | `P1` | Import one WAV, assign it, play it, reboot and play it again | — | — | `eos_wav.*`, `eos_app_sample.c`, `eos_sample_arena.*`, `test/test_sample.c`, `test/test_app_routes.c`, `docs/STATUS.md` | Host: import, registry and assignment bounds pass; board: the assigned WAV plays before and after a reboot | `No board, no card and no sample arena run on target.` | Import a WAV, assign it, play it, reboot and play it again. |
| P2.1 | `done` | `P1` | Implement the UI frame contract | openhands | `electribeos` | `eos_screen.c`, `eos_screen.h`, `eos_panel_actions.c`, `test/test_screen.c`, `docs/UI.md`, `docs/STATUS.md`, `usermanual.md`, `ELECTRIBEOS.md`, `docs/TASKS.md` | Every workspace has a reference bitmap and the five-row contract | — | — |
| P2.2 | `done` | `P1` | PERFORM grid with live data | openhands | `electribeos` | `eos_screen.c`, `eos_screen.h`, `eos_app_panel.c`, `eos_app.h`, `electribeos.c`, `test/test_screen.c`, `test/test_app_routes.c`, `docs/UI.md`, `usermanual.md`, `docs/STATUS.md`, `ELECTRIBEOS.md`, `docs/TASKS.md` | Part grid, meters, selection, mute/solo and dirty mark are live | — | — |
| P2.3 | `done` | `P1` | SEQUENCE grid and inline detail | openhands | `electribeos` | `eos_screen.c`, `eos_screen.h`, `eos_app_panel.c`, `eos_panel_actions.c`, `test/test_screen.c`, `test/test_step.c`, `test/test_record.c`, `test/test_actions.c`, `test/test_app_routes.c`, `docs/UI.md`, `docs/STATUS.md`, `ELECTRIBEOS.md`, `usermanual.md`, `docs/TASKS.md` | Step grid, playhead, focus, record and locks have route tests | — | — |
| P2.4 | `done` | `P1` | SOUND pages with graph | openhands | `electribeos` | `eos_screen.c`, `eos_screen.h`, `eos_param.c`, `eos_param.h`, `eos_ui.c`, `eos_ui.h`, `eos_panel_actions.c`, `test/test_screen.c`, `test/test_actions.c`, `test/test_step.c`, `docs/UI.md`, `docs/STATUS.md`, `ELECTRIBEOS.md`, `usermanual.md`, `docs/TASKS.md` | Six pages, eight cells and a graph; every parameter has one home | — | — |
| P2.5 | `done` | `P1` | LIBRARY patterns with occupancy and safe load | openhands | `electribeos` | `eos_screen.c`, `eos_screen.h`, `eos_app_panel.c`, `eos_panel_actions.c`, `eos_ui.c`, `eos_ui.h`, `test/test_screen.c`, `test/test_actions.c`, `test/test_app_routes.c`, `test/test_storage.c`, `docs/UI.md`, `docs/STATUS.md`, `ELECTRIBEOS.md`, `usermanual.md`, `docs/TASKS.md` | Occupancy, load, save, dirty mark, error dialogs and a safe load | — | — |
| P2.6 | `done` | `P1` | Scene overlay: mute, solo, trim, scene select and fade while the transport runs | openhands | `electribeos` | `eos_ui`, `eos_panel_actions`, `electribeos.c`, tests | Pads mute, SHIFT + pad solos, LEVEL trims, bars select and the fade uses the trim | — | — |
| P2.7 | `done` | `P1` | Feedback audit: no serial-only result, every failure has a dialog, no placeholder data | openhands | `electribeos` | `eos_screen`, `eos_panel_actions`, `eos_app_*`, tests | Save/load/sample/tap results are on the panel and no shipping screen invents data | — | — |
| P2.8 | `done` | `P2` | Open the sample detail from the SOUND sampler page and audition it | openhands | `electribeos` | `eos_app_panel.c`, `eos_panel_nav.c`, `test_panel.c`, `test_app_routes.c`, docs | ENTER on page 6 opens the part's sample detail; ENTER auditions while held; EXIT returns to the page | — | — |
| P3.1 | `done` | `P1` | Sample manager: list, waveform, start/end/loop, root, tune, import, assign, detail and audition | openhands | `electribeos` | `eos_screen.*`, `eos_ui.*`, `eos_panel_nav.c`, `eos_panel_actions.c`, `eos_app_panel.c`, `eos_app_sample.c`, `eos_sample_arena.*`, `test_screen.c`, `test_panel.c`, `test_actions.c`, `test_app_routes.c`, `test_sample.c`, docs | SHIFT + KEYBOARD opens the list; pads page and select; WRITE imports; SHIFT + ENTER assigns; ENTER opens the detail, draws PCM, edits start/end/loop/tune/root, assigns with SHIFT + ENTER and auditions while held | — | — |
| P3.2 | `done` | `P2` | Pattern lifecycle: save as, temporary save, reload, clear, initialise, rename, copy and paste; dirty and recovery rules | Buffy | `electribeos` | `eos_storage.*`, `eos_app_panel.c`, `eos_app.h`, `eos_panel_actions.*`, `eos_ui.*`, `eos_screen.c`, `test/test_storage.c`, `test/test_actions.c`, `test/test_app_routes.c`, `test/test_ui.c`, `docs/UI.md`, `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/ROADMAP.md` | A pattern can be saved under a new slot, renamed, copied, cleared and reloaded without losing the old file; a failed save keeps the old pattern; the stored file is checked, not the no-card path | — | — |
| P3.3a | `done` | `P2` | Song model: entries with repeats, transpose, scene and bars; bar-clock playback; song file format | openhands | `electribeos` | `eos_song.*`, `eos_patch.*`, `test/test_song.c`, `test/test_eos.c`, `test/Makefile`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | A song plays its entries with repeats and transpose; the song file round trips | — | — |
| P3.3b1 | `done` | `P2` | Song card path: `SONG_nnn.eosong` paths, save, load, has and map with the pattern's atomic and error rules | openhands | `electribeos` | `eos_storage.*`, `test/test_song.c`, `docs/TASKS.md`, `docs/STATUS.md` | A song saves to and loads from the card atomically; a bad or missing file leaves the live song alone | The chain move from Buffy is in. | — |
| P3.3b2a | `done` | `P2` | Song recovery and erase: repair `SONG_nnn.bak`/`.tmp` and remove a song under the storage lock | openhands | `electribeos` | `eos_storage.*`, `test/test_song.c`, `docs/TASKS.md`, `docs/STATUS.md` | A backup with no live song is restored; a stale backup or temporary is removed; a song erases cleanly | — | — |
| P3.3b2b | `done` | `P2` | LIBRARY songs list and editor: list, load, edit and save a song from the card | openhands | `electribeos` | `eos_screen.*`, `eos_app_panel.c`, `eos_ui.*`, `test/test_ui.c`, docs | The LIBRARY songs list loads, edits, saves and plays a song from the card | — | — |
| P3.3c | `done` | `P2` | Song panel route test: drive the LIBRARY song list load, save and erase through the panel callbacks with the RAM card | Buffy | `test/p3.3c-song-routes-buffy` | `test/test_app_routes.c`, `test/Makefile`, `docs/TASKS.md`, `docs/STATUS.md` | The panel callbacks load, save and erase a song through the fake card, and the suite passes | — | — |
| P3.4 | `done` | `P3` | Project container: project file, slots, settings, boot load and `COLLECT` | Buffy | `feat/p3.4-project` | `eos_project.*`, `eos_storage.*`, `eos_app_panel.c`, `eos_app.h`, `test/test_project.c`, `test/test_eos.c`, `test/test_app_routes.c`, `test/Makefile`, docs | A project with patterns, scenes, songs and samples survives a power cycle and boots into the last project | — | — |
| P3.4d | `done` | `P3` | Boot-retry give-up: host test for a card that arrives after the paint limit | Buffy | `test/p3.4a-boot-giveup` | `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | After the limit, a valid project on a mounted card is not loaded and the live pattern stays | `f297328` | The give-up case passes on the host. |
| P3.4c | `done` | `P3` | Boot-retry bad CRC case: host test for a project with a valid header and a bad CRC | Buffy | `test/p3.4a-boot-crc` | `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | The paint path stops on the bad CRC and leaves the live pattern alone | `723706c` | The bad-CRC stop case passes on the host. |
| P3.4b | `done` | `P3` | Boot-retry stop cases: host tests for a card with no `PRJ.LAST` and a corrupt project file | Buffy | `test/p3.4a-boot-stops` | `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | The paint path stops after either stop case and leaves the live pattern alone | `f4e1970` | Both stop cases pass on the host. |
| P3.4a | `done` | `P3` | Project boot retry and SYSTEM PROJECT route: retry a card that mounts after attach; save, load and collect from the page | Buffy | `feat/p3.4a-project-route` | `eos_app_panel.c`, `eos_app.h`, `eos_screen.c`, `eos_screen.h`, `test/test_app_routes.c`, `test/test_screen.c`, `docs/UI.md`, `ELECTRIBEOS-CONTROLS.md`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/PROGRESS.md` | A late card mount still boots the last project, and the page saves, loads and collects a project through the RAM card | `995767c` | Late-mount retry and the RAM-card route tests pass on the host. |
| P3.5 | `done` | `P2` | Performance controls: touch strip, chord, gate arp, fill, slide, scene morph and control-all | openhands | `electribeos` | `eos_panel_actions.c`, `test/test_actions.c`, `docs/TASKS.md`, `docs/STATUS.md`, `docs/UI.md`, `usermanual.md`, `ELECTRIBEOS-CONTROLS.md` | Each performance control changes the live pattern or scene and is visible on the panel | — | — |
| P3.6 | `done` | `P3` | Parameter registry and MIDI map: one record per parameter; pages, locks and CC/NRPN generated from it | Buffy | `electribeos` | `eos_param.*`, `eos_ui.*`, `eos_panel_actions.c`, `test/test_param.c`, `test/test_ui.c`, `test/Makefile`, `test/test_eos.c`, `ELECTRIBEOS.md`, `usermanual.md`, `docs/TASKS.md`, `docs/STATUS.md` | Every parameter has one record; pages, locks and MIDI CC/NRPN are generated from it | — | — |
| P3.7 | `done` | `P2` | Live SONG and SYSTEM screens: draw the song list and editor and the project page from live state; remove the unknown-value fallback | Buffy | `feat/song-project-live` | `eos_screen.*`, `eos_app_panel.c`, `test/test_screen.c`, `docs/UI.md`, `docs/TASKS.md`, `docs/STATUS.md`, `usermanual.md` | The song list and editor draw the live song map and entries; the project page draws the loaded project name, tempo, key, scale and counts, or `EMPTY`; the SYSTEM page shows live swing, card state and version; screen tests cover each; the suite passes | — | — |
| P3.7a | `done` | `P2` | Project page slot match: show the loaded project only on its own slot; a different selected slot is empty | Buffy | `fix/project-slot-match` | `eos_screen.*`, `eos_app_panel.c`, `test/test_screen.c`, `docs/UI.md`, `docs/TASKS.md`, `docs/STATUS.md` | The page shows the loaded project only when the selected slot matches the loaded slot; a different slot shows `EMPTY`; a screen test covers it; the suite passes | — | — |
| P4.2a | `done` | `P3` | Transport-independent MIDI input: parse CC and NRPN, then apply them through the parameter registry | Buffy | `feat/p4.2a-midi-input` | `eos_midi.*` (new), `test/test_midi.c` (new), `test/test_eos.c`, `test/Makefile`, `docs/TASKS.md`, `docs/STATUS.md` | A raw MIDI byte stream changes the target part through the registry on the matching channel; running status, NRPN selection and data entry work; malformed, unknown and channel-mismatched messages do nothing; USB and the target MIDI task are not started; the host suite passes | — | — |
| P4.2b | `done` | `P3` | Wire the MIDI input router to the kernel MIDI task and the app bridge; a CC or NRPN edit marks the pattern dirty and publishes it | Buffy | `feat/p4.2b-midi-wiring` | `cpu/src/apps/electribeos/eos_midi.*`, `cpu/src/apps/electribeos/eos_app_midi.*` (new), `electribeos.c`, `cpu/src/kernel/knl_tasks.*`, `cpu/src/kernel/main.c`, `test/test_midi.c`, `test/test_app_routes.c`, `test/test_uevent.c`, `test/Makefile`, `docs/TASKS.md`, `docs/STATUS.md` | The kernel starts the TRS MIDI task; a CC or NRPN message on the selected part's channel changes that part, marks the pattern dirty and publishes the parameter; a channel mismatch or malformed message changes nothing; USB is unchanged; the host suite passes | — | — |
| P4.2c | `done` | `P3` | Fix the MIDI task init result check and prove the task reaches the run state | Buffy | `fix/p4.2c-midi-init` | `cpu/src/kernel/service/svc_midi.c`, `test/test_svc_midi.c` (new), `test/stubs/freertos/task.h`, `test/Makefile`, `AGENTS.md`, `README.md`, `docs/TASKS.md`, `docs/STATUS.md` | A successful `midi_init_fsm()` enters the run state; one queued byte reaches `midi_receive_byte`; init runs once; USB is unchanged; the host suite passes | — | — |

## Backlog (Phase 4 and 5)

These are ordered by `docs/ROADMAP.md` and are not claimed. They are listed
so the priority key covers the whole product; they do not gate the test-use
build.

| ID | Priority | Task | Done when |
| --- | --- | --- | --- |
| P4.1 | `P3` | USB MIDI and mass storage mode | A controller and a host see the instrument |
| P4.2 | `P3` | MIDI clock, program change and learn | The instrument follows and sends clock, and learns a CC |
| P4.3 | `P3` | Effect routing and per-part sends | Every effect has a route and a measured cost |
| P4.4 | `P3` | Oscillator, filter, LFO and matrix completeness | The engine matches the architecture table |
| P4.5 | `P3` | Voice modes and the measured voice cap | The shipping cap is measured on target |
| P4.6 | `P3` | Diagnostics: watchdog and self test | A hung task is recovered and reported |
| P5.1 | `P3` | Recovery from interrupted install, save and card pull | The last good project loads |
| P5.2 | `P3` | Cold-boot stress, one-hour playback, memory high-water | The stress run is recorded |
| P5.3 | `P3` | Cost table at the shipping cap on target | The table is measured, not assumed |
| P5.4 | `P3` | Factory project and first run | A blank card boots to a playable project |
| P5.5 | `P3` | Documentation freeze | Status, manual, controls, UI and architecture agree |


## Evidence notes

The evidence sections below are historical records: each count is the suite
at that commit. The current count is in `docs/STATUS.md`.

## P3.7a evidence

- Claim `3e2ee5b`; the fix and this record follow on `fix/project-slot-match`.
- The app keeps the loaded project's slot. The project page draws the loaded
  name, tempo, key, scale and counts only when the selected slot matches that
  slot. Any other selected slot draws `EMPTY` and the load and save keys.
- `test_screen` adds 3 checks: the loaded slot shows the project, a different
  slot shows empty, and the different slot matches the empty state. The
  reference hashes do not change.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3265 logic,
  64 queue and 217 render checks, all pass; sanitize is 3262, 217 and 64.
  The host count moves from 3262 to 3265.
- Host only; no LCD. The page is `BUILT-HOST`, not `TARGET-VERIFIED`.

## P3.7 evidence

- Claim `bc22664`; the implementation and this record follow on
  `feat/song-project-live`.
- The LIBRARY song list draws the live song map, the selected slot and, for
  the loaded song, its length and tempo. The song editor draws each entry's
  pattern, repeats, transpose, scene and bars.
- The SYSTEM project page draws the selected slot, the loaded project's name,
  tempo, key, scale and pattern, song and sample counts, or `EMPTY` with the
  load and save keys. The GLOBAL page draws the live swing, card state and
  shared-block version. No `--` placeholder remains.
- `test_screen` adds 9 checks: the song list follows the card map, the
  selected slot and the live length; the editor follows the live entry; the
  project page follows the live tempo and shows the empty state; the system
  page follows swing, the card state and the version. The reference hashes
  for the SONG and SYSTEM screens are updated.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3262 logic,
  64 queue and 217 render checks, all pass; sanitize is 3259, 217 and 64.
  The host count moves from 3253 to 3262.
- Host only; no LCD. The screen is `BUILT-HOST`, not `TARGET-VERIFIED`.

## P4.2a evidence

- Claim `8d61f8a`; the implementation is `427f047`; this record and the
  status update follow on `feat/p4.2a-midi-input`.
- `eos_midi` consumes raw bytes with no transport. It handles running status,
  realtime bytes, system common messages and reset, a channel filter, the
  NRPN address CC 99/98, NRPN data CC 6/38, and the RPN CC 101/100 cancel.
- A direct CC maps 0..127 across the registry range; NRPN maps 0..16383.
  Both use `eos_param_by_cc` or `eos_param_by_nrpn`, the record range and
  `eos_param_clamp`, then write the target part with `eos_patch_set`.
- An optional callback reports the parameter and its clamped value. A future
  transport uses it to mark the pattern dirty and request a publish.
- `test_midi` adds 33 checks: CC minimum and maximum, running status, channel
  mismatch, a note message, a realtime byte, system common, NRPN minimum,
  maximum and midpoint, a parameter with no CC, an unknown NRPN address, RPN
  selection, reset, a data byte with no status and a null target.
- `test/Makefile` links the new source. `CMakeLists.txt` collects the app
  directory, so it needed no edit.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3215 logic,
  64 queue and 217 render checks, all pass; sanitize is 3212, 217 and 64.
  The host count moves from 3182 to 3215.
- Not verified: no transport feeds the router, no app call site marks the
  pattern dirty or publishes, and the kernel MIDI task is not started. USB is
  unchanged. No board or controller ran this code.

## P4.2b evidence

- Claim `ccb0eca`; the implementation is `e59af0f`; this record and the
  status update follow on `feat/p4.2b-midi-wiring`.
- `eos_midi_receive_cc` is the parsed-transport entry point. It applies the
  same channel filter and NRPN selection and data-entry state as the byte
  parser. `eos_midi_set_channel` changes the filter for the selected part.
- `eos_app_midi` registers `EVT_CHAN_CONTROL_CHANGE`. The kernel MIDI task
  parses the TRS bytes and posts the event to the user task. The bridge sets
  the target to the selected part and its `midi_ch`, feeds the router, then
  sets `g_dirty` and `g_unsaved`. The change callback publishes the parameter
  block with `eos_publish_params`, so the edit reaches the DSP without waiting
  for the next full pattern publish.
- `knl_tasks_start` creates `svc_midi_task` in the task table. `main.c` no
  longer lists the MIDI task as a TODO. The task uses the panel UART
  priority and a 1024 word stack. `test_uevent` expects four service tasks and
  the `midi` boot log line.
- `test_midi` adds 7 checks for the parsed entry point and channel change.
  `test_app_routes` adds 13 checks: a CC and an NRPN edit the selected part,
  mark the pattern dirty and unsaved, and advance the published parameter
  block; a channel mismatch changes and publishes nothing.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3253 logic,
  64 queue and 217 render checks, all pass; sanitize is 3250, 217 and 64. The
  host count moves from 3233 to 3253. The app source is in the wildcard, so
  `CMakeLists.txt` needed no edit.
- Not verified: the host test calls the registered callback directly. It does
  not run the kernel MIDI task, the TRS UART or a controller. The queue and
  task table are host stubs, not a scheduler. P4.2c later adds `svc_midi.c` to
  kernel syntax after fixing its callback type. USB is unchanged. Target
  verification stays 0.

## P4.2c evidence

- Claim `61aad57`; the implementation is `382c6e4`; this record and the status
  update follow on `fix/p4.2c-midi-init`.
- `_midi_init` now compares `midi_init_fsm()` with `MIDI_FSM_OK` (zero). The
  old `if (!midi_init_fsm())` treated success as failure, so the service stayed
  in INIT and never consumed a byte. A failed init still leaves it in INIT.
- Sysex registration uses an adapter with the exact callback signature instead
  of a function pointer cast. The unused `_midi_tx_buffer` was removed so the
  file passes the host warning gate.
- New `test_svc_midi` links the real service with FSM and UART stubs. It adds
  10 checks: init runs once, TRS init runs once, the sysex handler registers,
  no byte is parsed during init, the next call reaches the run state and passes
  one byte with the exact value, and an empty run does not init or parse again.
- `test/Makefile` adds the service binary to `test`, `sanitize` and `clean`,
  and adds `svc_midi.c` to kernel syntax. The FreeRTOS task stub now declares
  `vTaskNotifyGiveFromISR`. `AGENTS.md` and `README.md` say `all host suites`
  for the sanitizer target.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3265 logic,
  64 queue, 10 service and 217 render checks, all pass; sanitize is 3262, 217,
  64 and 10. `svc_midi.c` now passes kernel syntax. The final base added 12
  P3.7 logic checks; the service test is a new suite.
- Not verified: the test replaces the FSM and UART with stubs. It does not run
  the FreeRTOS scheduler, a controller, the target UART or a board. USB is
  unchanged. Target verification stays 0.

## P3.3c evidence

- Claim `3f3f643`; the implementation is `5fc83b1`; this record and the
  status update follow on `test/p3.3c-song-routes-buffy`.
- `test_app_routes` opens the song list with SHIFT + PATTERN_SET, saves a
  valid two-entry song to slot 3 with WRITE, and reads the file back through
  `eos_storage_load_song`. ENTER loads it into the song editor, EXIT returns
  to the list, and PART_ERASE removes it; the erased slot no longer loads.
  The block adds 15 checks.
- `test/Makefile` already listed `eos_song.c` for the logic suite, so the
  task needed no Makefile change.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3136 logic,
  64 queue and 217 render checks, all pass; sanitize is 3133, 217 and 64.
  The host count moves from 3121 to 3136.
- Not verified: the card is an in-memory backend, and no panel or board ran
  this route. P3.3c stays host evidence, not target evidence.

## P3.4d evidence

- Test-only follow-up on `test/p3.4a-boot-giveup`, based on `3ebdd16`;
  commit `f297328`.
- Attach with no card, set the live tempo, key and name, then paint 300
  times at the 30 Hz interval with no card. The live pattern does not change.
- Mount a card, save a pattern and project slot 9, and check that the file
  loads directly. The next paint does not load it: the tempo, key and name
  stay live, so the retry has given up.
- `test_app_routes` covers the case. The host count moves from 3225 to 3233.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3233 logic,
  64 queue and 217 render checks; sanitize 3230, 217 and 64; both syntax
  passes are clean.
- Host only; no board, card or LCD. The case is `BUILT-HOST`.

## P3.4c evidence

- Test-only follow-up on `test/p3.4a-boot-crc`, based on `953ef32`;
  commit `723706c`.
- Attach with no card, then mount a card. Save a pattern and project slot 6.
  Flip the last byte of `PRJ_006.eosproj`, which is the stored CRC; the
  header and payload stay valid. The file no longer loads.
- The next paint stops the retry. Tempo, key and name stay live. A good
  project saved after that paint is not loaded.
- `test_app_routes` covers the case. The host count moves from 3215 to 3225.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3225 logic,
  64 queue and 217 render checks; sanitize 3222, 217 and 64; both syntax
  passes are clean.
- Host only; no board, card or LCD. The case is `BUILT-HOST`.

## P3.4b evidence

- Test-only follow-up on `test/p3.4a-boot-stops`, based on `5fa7658`;
  commit `f4e1970`.
- No last project: attach with no card, then mount an empty card. The first
  paint resolves the pending load without a load; tempo, key and name stay
  live. A project saved after that paint is not loaded by the next paint, so
  the retry has stopped.
- Corrupt project: attach with no card, mount a card, save a pattern and
  project slot 3, overwrite `PRJ_003.eosproj` with four bytes, then paint.
  The load fails, the tempo and name stay live, and a good project saved
  after that paint is not loaded.
- `test_app_routes` covers both cases. The host count moves from 3168 to
  3182.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3182 logic,
  64 queue and 217 render checks; sanitize 3179, 217 and 64; both syntax
  passes are clean.
- Host only; no board, card or LCD. Both stop cases are `BUILT-HOST`.

## P3.4a evidence

- Claim and implementation on `feat/p3.4a-project-route`, based on the real
  `electribeos` head `e26e12a`; commit `995767c`.
- At attach the panel starts a pending boot load. The 30 Hz paint path calls
  `_project_boot_try` until the card reports `EOS_STORAGE_MOUNT_OK`, the load
  succeeds, there is no last project, or the file is bad; the cap is 300
  paints (about ten seconds). A manual `eos_app_project_restore`, load or
  save clears the pending flag.
- A held `SHIFT` + `MASTER_FX` opens the six page SYSTEM list; `LEFT` and
  `RIGHT` change page and `EXIT` backs out. The `PROJECT` page uses pads for
  the slot, `ENTER` loads, `WRITE` saves and `SHIFT` + `WRITE` collects the
  card's pattern map, song map and WAV names before it saves.
- `test_screen` checks that slot 0 and slot 1 draw different frames on the
  project page, and that the six pages still differ.
- `test_app_routes` checks a late mount: attach with no card, save a project
  after the card appears, then paint. The tempo, key and first pattern load,
  the slot is selected, and a later paint does not load again. The route
  tests open SYSTEM on the RAM card, collect pattern 4 and song 2, save,
  save again with a new tempo, report `NO FILE` on an empty slot, load slot 1
  and close with `EXIT`.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 3168 logic,
  64 queue and 217 render checks; sanitize 3165, 217 and 64; both syntax
  passes are clean.
- Not verified: no board, card or LCD. The retry timing and the route are
  host-only, so P3.4a is `BUILT-HOST`, not `TARGET-VERIFIED`.

## P3.4 evidence

- Claim `a4f2dc6`; the implementation and this record follow on
  `feat/p3.4-project`, rebased onto the real `electribeos` head `d5fe305`.
- `eos_project` holds the name, tempo, key root and scale and the pattern,
  song and sample slot lists. The file is `EOSPRJ1`, a 16 bit version, a
  fixed 370 byte payload and a CRC32 of the payload. Read resets on every
  error, so a bad file never half loads.
- `eos_storage` writes a project with the same `_save_stream` temporary,
  backup and rename order as a pattern or a song, keeps `/EOS/PRJ.LAST` as
  a two byte slot with its complement, and COLLECT fills the lists from the
  pattern map, the song map and the `SMP_nnn.wav` names.
- `eos_app_project_restore` loads the last project at panel attach, applies
  its tempo, root and scale, and loads its first pattern.
- `test_project` covers the model limits, the fixed file and its header,
  CRC and length errors, save, overwrite, erase, no space, COLLECT, the last
  pointer and a copied card image. `test_app_routes` covers the boot load.
  The host count moves from 2304 to 2466.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 2466 logic,
  64 queue and 217 render checks; sanitize 2463, 217 and 64; both syntax
  passes are clean.
- Not verified: no card and no board. The project file, the last pointer and
  the boot load have not run on target, so P3.4 is `BUILT-HOST`, not
  `TARGET-VERIFIED`. The project names the pattern, song and sample files;
  it does not copy them, so a project survives a power cycle only while
  those files stay on the card.

## P1.1 evidence

- The log now names what it did: `kernel tasks starting`, `task <name>
  started`, `kernel service tasks running`, `startup task running`, `user
  task running`, `panel task running`, `dsp task running`, and `user init ok`
  or `user init failed`.
- `knl_bootlog` keeps 32 named entries for the board, startup, tasks, panel
  and DSP stages with a failure count; `test_bootlog` covers order, failures,
  truncation, ring wrap and formatting.
- A failure names its cause: `kernel start failed: user event queue`,
  `kernel start failed: filesystem lock`, `kernel start failed: task <name>`,
  `startup task create failed` and `user task create failed`. A failed
  service start calls `fatal_error_impl` after the log line, so the panel
  gets a trap with the file and line.
- The ring is forwarded from `main.c` and the panel/DSP tasks into
  `svc_debug`; `tools/verify_bringup_log.py` checks the captured lines and
  its self-test runs in `make -C test docs`.
- Check: `make -C test clean test dsp sanitize syntax kernel_syntax docs`
  passes; `docs/STATUS.md` holds the current counts.
- The same lines queue in `svc_debug` and drain over TRS as `F0 <text> F7`;
  `tools/sysex_monitor.py` prints them.
- Not verified: no sysex log exists. No board has run this code, so the
  order of the lines and the timing between them are unknown. Task P1.1 is
  `blocked` on a board, not done.

## P1.2 evidence

- `dev_dsp_boot` holds the boot policy with no kernel calls: three loader
  attempts, a 500 ms ready deadline per attempt, `DSP_BOOT_RETRY` while an
  attempt remains, and a sticky `DSP_BOOT_FAULT` with the reason `loader
  failed` or `no ready`.
- `svc_dsp` uses it. A refused image faults at once, a silent DSP retries
  twice and then faults, and a fault logs its reason and calls
  `fatal_error_impl("DSP boot failed: <reason>")`, which draws the fatal
  screen. `svc_dsp_fault()` lets any task read the state, and
  `svc_dsp_wait_ready()` returns instead of waiting for ever. Each reset
  clears `g_dsp_ready` and drops the stale receive ring.
- The ready message carries `DSP_PROTOCOL_VERSION`, the one number in
  `common/dsp_protocol_version.h` that both images read. The DSP sends it as
  two little-endian bytes, from its boot announcement only. The old reply to
  `SYSTEM_CHECK_READY` was removed with the dropped second boot policy; the
  message id stays in the protocol and is ignored. The CPU compares it with its own build; a different
  number, or a message with no version, is a `version mismatch` fault at
  once, with no retry, and the fatal screen shows both numbers.
- Merge: the oscillator branch carried a second boot policy,
  `svc_dsp_boot`. It was not merged; `dev_dsp_boot` is the only one, so the
  ready window has one implementation and one set of tests. The panic codes
  it added (`PANIC_DSP_BOOT`, `PANIC_DSP_READY`) are gone too; nothing used
  them.
- The boot frame parser is file scope and resets in `STATE_ASSERT_RESET`, so
  a frame cut short by a reset cannot shift the next attempt's bytes.
- Check: `make -C test clean test dsp sanitize syntax kernel_syntax` passes;
  `docs/STATUS.md` holds the current counts. The boot policy cases cover
  success, the limit boundary, two retries, the timeout, a loader failure, a
  sticky fault, a late ready, zero attempts, the millisecond wrap, a version
  match, a version mismatch, version 0 (an old build), the maximum number and
  a null state.
- The ADI Blackfin toolchain is installed; the BF523 primary `boot.ldr`
  (52,996 bytes) and the `attenuate` fallback (19,764 bytes) cross-build.
- Not verified: no board has drawn the fatal screen, so the visible fault is
  `WIRED`, not `TARGET-VERIFIED`. To close it, hold the DSP in reset, boot,
  and confirm the screen shows `DSP boot failed: no ready`. Then boot a DSP
  image built against another protocol version and confirm
  `DSP boot failed: protocol 2, need 1`.

## P1.3 evidence

- `svc_dsp` requests `SYSTEM_GET_PROFILE` once when it enters `STATE_RUN`
  and logs `dsp profile period=... cycles=...` when the reply arrives. The
  request flag is cleared when the DSP goes back into reset, so a retry or a
  reboot asks again.
- `make -C test kernel_syntax` and `make -C test syntax` pass.
- The host suite and the sanitizers pass; `docs/STATUS.md` holds the current
  count.
- Not verified: no target profile line. The 400 MHz and one-instruction-per-
  cycle figures remain assumptions. Blocked on an Electribe 2.

## D0.2 evidence

State: merged into `electribeos` as `9e7246c`, from the review branch
`freebuff/9df49b21f659f114e7c5ef56`. The reconcile below and the
`ELECTRIBEOS.md` sweep with the `M13` scene-count wording both land in that
merge. No document conflict was left open; the merge needed none.

- Workspace names now match [`docs/UI.md`](UI.md) in both control documents:
  `PERFORM`, `SEQUENCE`, `SOUND`, `LIBRARY`, with `SCENE` and `SYSTEM` as
  overlays. `KEYBOARD` is a pad mode inside `PERFORM`.
- `usermanual.md` section 2.6 was a layer table with nine entries; it is now
  the four workspaces plus two overlays, and section 3.11 and chapter 17 use
  the same names.
- `usermanual.md` chapter tags map to the status words: `BUILT` is
  `BUILT-HOST`, `TARGET` is `SPEC`, `WIRED` is `WIRED`. Section 18.1 and the
  `M1` to `M3` rows use the status words directly and link to
  [`STATUS.md`](STATUS.md).
- Scene count is 8 in every live document; the 8 versus 16 question is closed
  in `docs/UI.md`. `M13` in the manual says "Scene solo, trim and fade; the
  scene count is 8".
- `ELECTRIBEOS.md` was swept too: the layout row, the tested-state list, the
  panel paragraphs and the pattern browser use the workspace names, and
  `CHORD` and `STEP_JUMP` are described as functions, not workspaces.
- Voice wording is unchanged: 32 slots, about 14 in the budget, never a
  32-voice shipping claim. `README.md`, `TODO.md`, `usermanual.md`,
  `PRODUCT.md` and `STATUS.md` agree.
- Check: `grep -rn` for `PERFORMANCE`, `PART layer`, `SEQ layer`,
  `PATTERN layer`, `SAMPLE layer` and `SYSTEM layer` over the root documents
  returns only the audit and decision files, which are historical and not
  edited.
- Not verified: nothing here is a code or hardware claim. The code still uses
  its own `EOS_LAYER_*` enum names.

## S1 evidence

- Code commit `275c89b`, merged as `7ac2261`; the partial-frame fix is in
  the commit that records this row.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1491 logic,
  61 queue and 188 render checks, all pass.
- `test_sample` adds 33 checks for header and registry bounds, the bank
  rejection count, a partial stereo frame, and the WAV half-word.
- This row is a completion record; the next task starts with a `claimed`
  row before the first edit.
- Not target-verified: no WAV has been imported on a board.

## S2 evidence

- Claim commit `62cc478`; implementation `17af037`; review fixes and this
  evidence are in the follow-up commit on `electribeos`.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1516 logic,
  61 queue and 188 render checks, all pass.
- New checks: the mount status mapping (5), more than eight backups (5), a
  failed repair (5), and the three card dialogs plus the ready case (10).
- The FatFS wrapper asserts `FR_NO_FILESYSTEM` equals the stored result.
  Recovery lists in batches of eight until neither backup nor temporary
  remains, and a failed repair fails the mount.
- Not target-verified: the FatFS mount and the card dialogs have not run on a
  card.

## S3 evidence

- Claim commit `016fb32`; route test `aeb33b8`; review fixes and this
  evidence are in the follow-up commit on `electribeos`.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1533 logic,
  61 queue and 188 render checks, all pass.
- `test_app_routes` links `eos_app_panel.c` and `eos_app_sample.c`, captures
  the real button callback, and drives WRITE, ENTER, SHIFT+WRITE and
  `eos_app_sample_import()` with NULL storage. It checks the exact mount
  dialog and that only one dialog opens for each (17 checks).
- The suite supplies only the target services those routes call: the panel
  callback registry, LEDs, print, clock, display pixel and DSP transfer. The
  storage pointer is NULL and the mount status is controlled by the test.
- Not target-verified: the same routes have not run on a panel or a card.

## D0.2 evidence

- Claim `df4fb4e`; implementation `e662c43`; the branch was brought up to
  date with `electribeos` in merge `9edaff0` before this record.
- Workspace names now follow `docs/UI.md`: `PERFORM`, `SEQUENCE`, `SOUND` and
  `LIBRARY`, with `SCENE` and `SYSTEM` as overlays and `DIALOG` modal. The
  manual, control map and README use those names; `TODO.md` marks
  `PERFORMANCE`, `PART`, `SEQ`, `PATTERN` and `SAMPLE` as historical aliases.
- Scene count is 8 in the manual, control map, UI document, README and product
  document. The stale sentence claiming the control map says 16 is gone, and
  the resolved 8-or-16 open decision is removed from `docs/UI.md`.
- Voice budget is 32 slots with about 14 in the current budget, not a
  32-voice shipping claim, in README, manual, TODO, product and status.
- The manual now uses the shared status words `BUILT-HOST`, `WIRED`, `SPEC`
  and `BLOCKED`, links to `docs/README.md` for their definitions, and says
  `TARGET-VERIFIED` is unused because no board has run this code. The old
  `BUILT` and `TARGET` tags are gone.
- Verification: `make -C test clean test` (1529 logic, 61 queue),
  `make -C test dsp` (188 render), `make -C test sanitize` (all three under
  ASan and UBSan), `make -C test syntax` and `make -C test kernel_syntax` all
  pass. Relative markdown link check over the changed documents: 0 missing.
- Docs-only change. No code or hardware verification was added, and
  `docs/STATUS.md` is unchanged because no capability changed.
- Not changed here: control-route semantics such as copy and paste keys and
  encoder turn roles; those are separate control-contract tasks.
- Not target-verified: the workspace model has not run on a panel.

## P2.1 evidence

- Claim `0e13974`; implementation `789afd5`; this record follows on
  `ui/p2.1-frame-contract`.
- Every non-boot screen draws the five bands: status (y 0), title (y 6),
  body (y 12 to 51), knob rail (y 52) and footer (y 58). The boot screen
  keeps the full body and has no rail or footer.
- The rail is the printed 11 labels `LV PA PI RS EG MD AT IF DE OS MS`. The
  inline step detail replaces the first eight with `NO VE GA PR RA MI TI FI`
  and keeps the three fixed labels. The focused knob (index 0 to 10) inverts
  its cell; `eos_panel_knob` now carries the real knob index, so the last
  three knobs invert the right label instead of clamping to the eighth.
- The value overlay and dialog stop at y 51, so the rail stays visible; the
  toast sits at y 44 to 51, above the rail. The sample and system bodies were
  moved up to clear the rail, and the step lock-edit line moved from y 48 to
  46.
- Reference hashes are updated for the nine screens present at that commit, the dialog and the
  toast; the boot hash is unchanged. New checks cover the five bands on every
  screen, the no-rail boot case, and the selected-label inversion at knobs 1,
  2 and 11.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1571 logic,
  61 queue and 188 render checks, all pass under ASan and UBSan; both syntax
  passes are clean.
- Docs updated: `docs/UI.md` (frame status and host-tested note),
  `usermanual.md` (ten-row frame and rail), `docs/STATUS.md` (1571 and the
  screen-shell row) and `ELECTRIBEOS.md` (visual shell).
- Not target-verified: no LCD or panel has drawn this frame. The rail uses
  the printed labels; per-page dynamic labels and the PERFORM last-knob
  highlight wait for P2.4 because the control map and `docs/UI.md` still
  disagree on the page order.
- Merged into `electribeos` in the P2 consolidation.

## P2.2 evidence

- Claim `d9b6a3f`; implementation `d1336f9`; this record follows on
  `ui/p2.2-perform-live`.
- PERFORM draws the workspace title `PERFORM  <part>` (and `  KEYBOARD` in
  the keyboard layer), the 4 by 4 grid at 8 pixels per row and the inspector
  row `KIC  LVL 82  CUT 640  PAN C` for the selected part. The playing dot is
  drawn inside the cell and stays visible on the inverted selection.
- The unsaved mark is a separate app flag, `g_unsaved`, not the publish flag
  `g_dirty`. Pattern edits set it, workspace switches do not, a successful
  save or load clears it, and a failed save leaves it set. The status row
  appends ` *` when it is set.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1580 logic,
  61 queue and 188 render checks, all pass under ASan and UBSan; both syntax
  passes are clean.
- New checks cover the dirty mark and the clean case in the status line, the
  8-pixel grid row, the inspector row, and the edit, layer-switch and
  failed-save routes.
- Docs updated: `docs/UI.md` (inspector row), `usermanual.md` (dirty mark
  row), `docs/STATUS.md` (1580 and the UI wiring row) and `ELECTRIBEOS.md`
  (PERFORM body and dirty mark).
- Not target-verified: no LCD or panel has drawn the grid or the mark. The
  keyboard layer title is drawn, but the keyboard body (octave and last note)
  still needs its own state and is not part of this task.
- Merged into `electribeos` in the P2 consolidation.

## P2.3 evidence

- Claim `13b2660`; implementation `359a240`; this record follows on
  `ui/p2.3-sequence-grid`.
- The SEQUENCE title is `SEQUENCE  <part>  <first>-<last>`. The grid is two
  rows of eight cells with `#` active, `.` empty, `F` fill, `S` slide and
  `T` tie. The playhead cell is inverted with a dark marker, the focused
  step is ringed, and a step with locks carries a dot. The inspector shows
  the signed micro value instead of the internal bias.
- The lock knob overlay says `LOCK <parameter>`; the part value is unchanged.
  The published playhead step is carried in the screen status so the grid
  follows it.
- The record pad route writes the nearest step, focuses it and marks the
  pattern unsaved; the host route test covers the trigger callback.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1638 logic,
  61 queue and 188 render checks, all pass under ASan and UBSan; both syntax
  passes are clean.
- After merging `origin/electribeos` (`58b939e`), the merged tree runs 1701
  logic, 64 queue and 211 render checks; the P2.3 additions are 18 of them.
- New checks cover the focus ring, playhead fill and marker, lock dot,
  fill/slide/tie marks, page range, the lock overlay leaving the part
  unchanged, and the record pad route.
- Docs updated: `docs/UI.md` (rail labels), `usermanual.md` (title, footer,
  micro, record visibility and lock dot), `docs/STATUS.md` (1701 and the UI
  rows) and `ELECTRIBEOS.md` (SEQUENCE body and suite description).
- Not target-verified: no LCD or panel has drawn the grid, the playhead or
  the lock dot.
- Merged into `electribeos` in the P2 consolidation.

## P2.4 evidence

- Claim `59d2ddc`; implementation `60f5e13`; this record follows on
  `ui/p2.4-sound-pages`.
- The six pages (`SOUND`, `OSC1`, `OSC2`, `ENV`, `MOD`, `SAMPLE`), eight
  parameter cells and the 11-label rail were already in place. The graph now
  follows the focused part: the filter cutoff knee and resonance peak, the
  amp attack/decay/sustain envelope, the oscillator type and shape, the eight
  matrix routes and the sample start and end.
- Every part parameter has one home: the 59 page parameters appear exactly
  once across the six by eleven map, and `AMP LEVEL` is the fixed knob 11 on
  every page.
- Tests cover the filter cutoff/resonance, envelope attack, oscillator type,
  matrix route and sample start graph pixels, plus a one-home check for all
  60 part parameters.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1773 logic,
  64 queue and 217 render checks, all pass under ASan and UBSan; both syntax
  passes are clean.
- Docs updated: `docs/UI.md` (graph detail), `usermanual.md` (graph and the
  fixed knobs), `docs/STATUS.md` (1773 and the UI rows) and `ELECTRIBEOS.md`
  (SOUND body and suite description).
- Not target-verified: no LCD has drawn the SOUND graph.
- Merged into `electribeos` in the P2 consolidation.

## P2.5 evidence

- Claim `03cfadb`; implementation `d355e7f`; this record follows on
  `ui/p2.5-library-patterns`.
- The LIBRARY pattern screen now draws the card occupancy from
  `eos_storage_pattern_map`, the selected slot inverse, the live pattern
  name, length and tempo, and the real `SAVED`/`DIRTY` state instead of the
  fixed "SAVED 09 DEC 26" placeholder and the slot-0-only `*`.
- The pad LEDs mirror the screen: red for occupied, blue for selected, both
  for the current slot; the bank letter follows the browse page.
- Loading a dirty pattern asks `LOAD PATTERN / ENTER YES EXIT NO`; `EXIT`
  keeps the live pattern. A missing slot reports `NO FILE`; a failed read
  keeps the pattern and the dirty mark. A save rescans the card so the new
  occupancy appears at once.
- Tests cover the pattern grid's occupancy, dirty state and bank letter, the
  LED mirror, and the dirty-load prompt and cancel.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1901 logic,
  64 queue and 217 render checks, all pass under ASan and UBSan; both syntax
  passes are clean.
- Docs updated: `docs/UI.md` (detail and safe load), `usermanual.md` (3.6 and
  the safe load), `docs/STATUS.md` (1901 and the UI rows) and `ELECTRIBEOS.md`
  (visual shell and suite description).
- Not target-verified: no card, LCD or panel has run this.
- Merged into `electribeos` in the P2 consolidation.

## S4 evidence

- Claim commit `546d005`; initial implementation and tests are in `5a6a925`;
  the audit fixes are in `ebb3d54`; this evidence and the status updates are
  in the follow-up commit.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1636 logic,
  64 queue and 211 render checks, all pass.
- `eos_patch_read` validates after the CRC: part channel/pad/scale/root and
  per-parameter ranges, step note/velocity/gate/flags/probability/micro/
  ratchet/locks, master values and chain slots. A bad field returns
  `EOS_PATCH_E_INVALID`; a card load maps it to `EOS_STORAGE_E_FORMAT`.
  A step claiming more than eight locks is refused before it can shift the
  stream. Scene mute/solo words are masked to real parts.
- `test_proto` adds 44 checks: boundary and rejection values, direct
  validator cases for fields the parser repairs, a crafted CRC-valid file
  with a nine-lock step, and a section walk that checks the writer's meta
  and parts lengths. `test_storage` adds a CRC-valid file with a bad MIDI
  channel, checks the bad-file result and that the live pattern is unchanged
  (4 checks).
- The writer declares the meta (26 bytes) and parts (172 bytes per part)
  section lengths it emits.
- Not target-verified: no card load or power cycle has run.

## S5 evidence

- Claim commit `2d92160`; implementation and tests are in `74c7c9a`; this
  evidence and the status updates are in the follow-up commit.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1655 logic,
  64 queue and 211 render checks, all pass.
- `eos_app_panel_paint(now_half_ms)` paints at most every 66 half-ms (30 Hz).
  It runs after `_publish_all` on publish loops and on every other loop, and
  passes elapsed half-ms divided by two to `eos_screen_tick`.
- `svc_panel_set_led` now lives in `svc_panel_led.c` with one state cache.
  The first state for an LED is sent, a repeat returns before
  `dev_mcu_tx_enqueue`, and toggle uses the same path. `test_panel_led`
  checks the MCU message boundary (9 checks).
- `test_app_routes` adds 10 checks: first paint, skipped frame, 30 Hz
  repaint, unchanged pixels, changed layer, real 33 ms toast, and a 32-bit
  half-ms clock wrap.
- No target timing was measured. The old loop already painted about 31 Hz;
  this change makes the cadence time-based and removes duplicate LED
  messages, so it is not a measured CPU reduction.
- Not target-verified: no panel, display or MCU has run this code.

## P1.4 evidence

- The host DSP suite now links `eos_publish.c` and drives the real CPU
  publisher into the real DSP consumer. `test_cpu_publish` publishes a four
  step editor pattern, parameters, unity gain and the transport, then checks
  that the playhead starts, crosses a step boundary and produces bounded
  audio. It publishes STOP and checks the playhead stops.
- `test_app_routes` drives the real panel callback: PLAY sets the transport
  flag and STOP clears it. The main loop publishes that flag with
  `eos_publish_playing`.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1657 logic,
  64 queue and 217 render checks, all pass.
- Host-only. No pattern has played on a board, no pad has sounded and the
  target cycle budget is unchanged. The task stays `blocked` on the board
  observation.

## P1.5 evidence

- `test_app_routes` registers and drives all four panel callbacks: button,
  trigger, knob and encoder. It presses and releases every button from
  RECORD through IFX ON and checks that each route leaves a valid screen.
- It checks SHIFT hold/release, PART_NEXT, SEQUENCER, KEYBOARD, all sixteen
  pattern pads, all sixteen sequencer pads and the KEYBOARD pad live-note
  ring. It drives every knob and encoder index.
- The KEYBOARD test maps the CPU shared block at its target address so the
  real `eos_live_note_on` and `eos_live_note_off` run. ASan cannot place a
  fixed mapping there, so that one check is skipped under ASan; the route is
  still exercised in the normal host build.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1750 logic,
  64 queue and 217 render checks, all pass. ASan and UBSan pass with 1747
  logic checks.
- Host-only. No panel packet, encoder or pad has been read on a board, and
  audio has not run while a panel edit was made. The task stays `blocked` on
  that observation.

## P2.6 evidence

- `SHIFT` + pad in the scene layer now toggles solo; a plain pad still mutes.
- The last knob is the selected part's trim while the scene layer is armed,
  and the trim is applied during the four-step fade and on live edits.
- Scene selection by bar was already in place; the engine test now covers
  trim scaling.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1638 logic,
  61 queue and 188 render checks, all pass.
- Host-only: no panel or LCD run. The Phase 1 exit gate is still open.

## P2.7 evidence

- The system, song, sample and boot screens no longer invent values; the
  system and song screens use live state, and the sample screen reads the
  shared sample registry.
- A pattern load that leaves a sampler part without its WAV now shows
  `MISSING SAMPLE / PART SILENT`; the result has a panel-action test.
- Save, load, sample import, card mount and tap results already had toasts
  or dialogs; the serial lines remain as diagnostics, not the only result.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1642 logic,
  61 queue and 188 render checks, all pass.
- Host-only: no card, panel or LCD run. The sample screen has no panel route
  yet. The Phase 1 exit gate is still open.

## P2.8 evidence

- `ENTER` on the SOUND sampler page opens `EOS_SCREEN_SAMPLE` for the selected
  part's sample slot; the detail reads the shared registry through the normal
  paint path.
- `eos_panel_follow_layer()` keeps the detail open while the part layer is
  active, and `EXIT` pops it back to the parameter page.
- `ENTER` in the detail auditions the sample through the live ring while held;
  the note is released on key-up or when the detail closes.
- `test_panel` covers the screen-to-layer mapping and the follow-layer rule;
  `test_app_routes` drives the real button callback and checks the slot.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1917 logic,
  64 queue and 217 render checks, all pass.
- Host-only: no panel, LCD or sample playback on target. The Phase 1 exit gate
  is still open.

## P3.1 evidence

- `SHIFT` + `KEYBOARD` opens `EOS_SCREEN_SAMPLES` on the part layer. The list
  shows 16 slots per page, four pages, occupancy from the shared registry and
  the selected slot inverted. `BAR_0..3`, `LEFT` and `RIGHT` page; pads select.
- `WRITE` imports the selected slot through the same mount gate and WAV path
  as `SHIFT` + `WRITE`. `SHIFT` + `ENTER` writes `EOS_P_SAMPLE_SLOT` and
  `EOS_P_OSC1_TYPE` for the selected part, so the list can assign without a
  second screen. `ENTER` opens the detail and keeps the list's slot; `ENTER`
  there auditions while held.
- `test_screen` pins the new list bitmap and checks that real PCM changes the
  detail; `test_panel` covers the layer mapping and follow-layer rule;
  `test_app_routes` drives the real callbacks for open, page, select, import,
  assign and detail, including the preview gate and SHIFT + ENTER assign;
  `test_actions` covers the four sample trim knobs; `test_sample` covers the
  registry root helper and its bounds.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1964 logic,
  64 queue and 217 render checks, all pass.
- The fifth knob's app route calls the tested registry helper; the route
  itself is not host-tested because the shared block is a fixed target
  address. Host-only: no panel, LCD or sample playback on target. The Phase 1
  exit gate is still open.

## P3.2 evidence

- Claim commit `09c2743`; implementation `60ed5b6`; this record follows on
  the same branch.
- `SHIFT` + `WRITE` saves the live pattern into the selected slot and asks
  `OVERWRITE PATTERN` first when the slot holds a file. `WRITE` in the
  browser uses the same confirm, so no save replaces a pattern without a
  question. A failed write keeps the old file, because the save is atomic.
- `SHIFT` + `ENTER` takes a RAM snapshot and toasts `TEMP SAVED`;
  `SHIFT` + `EXIT` puts it back and toasts `RELOADED`, with no card write.
  The snapshot dies with the power.
- `PART_ERASE` asks `CLEAR SLOT`, erases the pattern and its backup, and
  rescans the bank. `SHIFT` + `PART_ERASE` opens the pattern name editor:
  the pads type, `PART_ERASE` deletes, the bars pick the page, `ENTER` keeps
  and `EXIT` restores the old name; 15 characters fit.
- `SHIFT` + `STOP` asks `NEW PATTERN` and replaces the live pattern with the
  defaults. `MFX_HOLD` copies the live pattern into RAM and `SHIFT` +
  `MFX_HOLD` writes it into the selected slot after the same overwrite
  confirm.
- The pattern editor is a second editor beside the scene one and shares its
  character pages and pad keyboard. `docs/UI.md` records the slot, name and
  confirm rules; `usermanual.md` records the name rules.
- Trade-off: the old `SHIFT` + `ENTER` chain toggle and the `PART_ERASE`
  chain clear had to give way, because these controls now mean temporary
  save and clear slot. Chain data stays in the pattern; editing moves to the
  song list with P3.3. `docs/UI.md` records this.
- Check: `make -C test clean test dsp sanitize syntax kernel_syntax`: 2022
  logic, 64 queue and 217 render checks, all pass; ASan and UBSan pass with
  2019 logic; both syntax passes are clean.
- Not target-verified: no card, panel or power cycle has run this. The
  snapshot and the clipboard add two pattern copies in RAM (about 83 KiB
  each); no memory high-water measurement exists.

### P3.2 follow-up evidence

- Review follow-up: the route tests now run against a real in-memory backend
  that opens, renames and lists files the way FatFS does. Save as, the
  overwrite confirm, clear and paste are checked by loading the stored file
  back; `EXIT` on the overwrite dialog keeps the old file and `ENTER`
  replaces it.
- Chain editing has a control again: in the browser `GATE_ARP` starts and
  stops the chain and `SHIFT` + `GATE_ARP` clears it. The rule lives in
  `eos_ui_chain_toggle()` and `eos_ui_chain_clear()`; the old `SHIFT` +
  `ENTER` and `PART_ERASE` chain branches are gone. The manual and the
  control map list the new keys.
- The ENTER load branch now also requires the browser screen, so a load
  prompt cannot fire from another screen while the pattern layer is active.
- Check: 2061 logic, 64 queue and 217 render checks pass; the sanitizer run
  passes with 2058 logic, 217 render and 64 queue; both syntax passes are
  clean.

### P3.2 RAM evidence

- Claim `13335f4`; this record follows on `fix/p3.2-history-ram`.
- The target link puts `.bss` and the FreeRTOS heap in 64 MiB external RAM
  (`cpu/src/kernel/kernel.lds`: `EXT_RAM` at `0xC0000000`, length
  `0x4000000`). The host build reports `sizeof(t_eos_pattern)` as 85,222
  bytes, so the temporary snapshot plus the copy clipboard is 166.4 KiB,
  about 0.25% of that window. Both copies stay.
- `EOS_APP_HISTORY_BUDGET` in `eos_app.h` is 192 KiB. A file-scope typedef in
  `eos_app_panel.c` fails the build when the two copies exceed it, so a
  later change cannot grow them silently.
- The route test copies a pattern, takes a temporary save, pastes the copy
  and loads the stored file back, so the clipboard survives the snapshot. It
  then copies again, reloads the snapshot and checks the live tempo, so the
  snapshot survives a copy. It also checks the pair against the budget.
- `ELECTRIBEOS.md` now records the two copies, their size and the choice to
  keep them separate.
- Check: 2064 logic, 64 queue and 217 render checks pass; sanitize passes
  with 2061 logic, 217 render and 64 queue; both syntax passes are clean.
- Not verified: no target build or memory map was produced here; the sizes
  come from the host build of the same struct. No memory high-water
  measurement exists.

### P3.3b chain ownership evidence

- The chain left `t_eos_pattern`: the chain array, length and active flag
  are gone, `EOS_CHAIN_MAX` is gone, and pattern files are version 2. The
  writer no longer emits `EOS_TAG_CHAIN`; a version 1 file still loads and
  loses only the old chain.
- The browser chain edits the song through `t_eos_ui.chain`; `SHIFT` + pad
  adds an entry, `SHIFT` + `BAR` sets its bar count and `SHIFT` +
  `GATE_ARP` clears it. `GATE_ARP` runs the chain from the song.
- `eos_chain_tick()` takes the song, not the pattern. The SONG screen reads
  `t_eos_screen_status.song`.
- Tests: `test_ui`, `test_seq`, `test_screen` and `test_app_routes` moved to
  the song. `test_song` already covers the song file round trip.
- Check: 2203 logic, 64 queue, 217 render, 0 failures; sanitize and both
  syntax passes are clean.
- Not done: the LIBRARY song editor and the card path for song files.

## Claim template

Copy this into a new row or a task note:

```
ID:
Owner:
Branch:
Task:
Files:
Done when:
Evidence:
Blocked by:
Documents to update:
```

## Handoff

When a task changes hands, keep the same row and append:

```
Handoff: <date>
What works:
What is left:
Evidence:
Risks:
Next action:
```

## D0.3 evidence

- The board now carries a `Priority` column with a `P0`-to-`P3` key tied to
  the test-use milestone, not to the finished product.
- The milestone is defined in `docs/TASKS.md`: boot and DSP ready, a pattern
  plays, the panel does not block audio, a pattern survives a card power
  cycle, a WAV imports and plays, the core screens are usable and every
  control reaches its route.
- `docs/PROGRESS.md` is the owner-requested planning view. It reports host
  implementation and target evidence separately and is explicitly not a
  status claim; `docs/STATUS.md` remains the authority.
- Snapshot tag `snapshot/pre-docs-2026-12-10` points at `16ac01b`, the tree
  before this pass.
- Check: `make -C test clean test` passes on the merged tree; this change is
  documentation only, so the rendered and sanitizer suites are unchanged from
  the `1964`/`217`/`64` counts in `docs/STATUS.md`.

## P3.5 evidence

- The touch strip, chord latch, gate arp, fill edit, slide edit and the
  scene fade were already host-tested in P2.3, P2.6 and S5. The missing
  control was control all.
- `SHIFT` + knob writes the parameter under the knob to all 16 parts, shows
  `CONTROL ALL` in the overlay, marks the pattern dirty and sends the value.
  The next publish carries every part; the LIBRARY snapshot (`SHIFT` +
  `EXIT`) can undo the sweep.
- `test_actions` drives the real `eos_panel_knob` route and checks the
  parameter on every part and the overlay title.
- The control contract now agrees: `docs/UI.md` and
  `ELECTRIBEOS-CONTROLS.md` say `SHIFT` + knob is control all, matching the
  manual's PERFORM and SOUND tables.
- `make -C test clean test dsp`: 2041 logic and 217 render checks, all pass.
- Host-only: no panel or touch strip has been read on target. The Phase 1
  exit gate is still open.

## P3.3a evidence

- Claim commit `4ecaaad`; this record follows on the same branch.
- `eos_song.c` holds one song: up to 64 entries, each with a pattern slot, a
  repeat count, a transpose, a scene and a bar length. Add, remove and set
  validate the ranges; `eos_song_valid` is the same check the file reader
  uses.
- `eos_song_tick` advances at a bar boundary, plays the starting bar out,
  repeats each entry, applies its transpose and scene, and loops or stops at
  the end. `test_song` drives the non-loop and loop sequences.
- `eos_patch.c` writes and reads a song file with the same `EOSP` header,
  version and CRC32 as a pattern, in one `EOS_TAG_SONG` section. A pattern
  file is refused as a song and a song file is refused as a pattern, so the
  two cannot be cross-loaded.
- `make -C test clean test dsp`: 2138 logic, 64 queue and 217 render checks,
  all pass.
- Host-only: no song has been played on target. The chain move is in; the
  card path is P3.3b1 and the LIBRARY editor is P3.3b2.

## P3.3b1 evidence

- Claim commit `7cb50c0`; this record follows on the same branch.
- `eos_storage` has `SONG_nnn.eosong` paths and `save_song`, `load_song`,
  `has_song` and `song_map`. Save and load share the pattern atomic order:
  write `SONG_nnn.tmp`, move the old file to `SONG_nnn.bak`, rename the
  temporary over the live name and remove the backup. A failed rename leaves
  the old song and removes the temporary.
- `test_song` uses a four-file RAM card. It covers the path names, a save and
  load round trip, `has_song`, `song_map`, a corrupt file refused with the
  live song unchanged, a missing slot, the slot bound, a rename failure that
  keeps the old song, and a non-atomic backend.
- `make -C test clean test dsp`: 2251 logic, 64 queue and 217 render checks,
  all pass. `make -C test sanitize syntax kernel_syntax`: pass (2248 logic
  under ASan).
- Not verified: no real card. At this commit song recovery was not wired;
  P3.3b2a adds it. The LIBRARY list and editor are P3.3b2b.

## P3.3b2a evidence

- `eos_storage_recover` runs the pattern pass and then the same pass for
  songs: a `SONG_nnn.bak` with no live song is restored, a stale backup and
  a `SONG_nnn.tmp` are removed. `eos_storage_erase_song` removes the live
  song, its backup and its temporary under the storage lock.
- `test_song` covers a backup-only restore, a stale backup, a temporary, an
  erase with a live song and an erase with only a backup.
- `make -C test clean test dsp`: 2299 logic, 64 queue and 217 render checks,
  all pass. `make -C test sanitize syntax kernel_syntax`: pass (2296 logic
  under ASan).
- Not verified: no real card.

## P3.3b2b evidence

- `SHIFT + PATTERN_SET` toggles the LIBRARY songs list. It shows 32 slots
  over two pages with occupancy from `eos_storage_song_map`.
- `ENTER` loads the selected `SONG_nnn` into `g_chain_song` and opens the
  chain editor; an empty slot starts a new song. `WRITE` saves the chain to
  the selected slot; `PART_ERASE` removes an entry in the editor and erases
  the selected song in the list; `EXIT` returns to the list.
- `test_ui` covers the toggle, the slot reset and the 32-slot mapping. The
  song file, save/load/erase and recovery are covered by `test_song`.
- `make -C test clean test dsp`: 2304 logic, 64 queue and 217 render checks,
  all pass. `make -C test sanitize syntax kernel_syntax`: pass (2301 logic
  under ASan).
- Not verified: no card and no LCD. The new app branches are compiled and the
  screen is drawn, but no host route test drives load/save/erase through the
  panel; the storage and UI pieces are tested separately.

## P3.6 evidence

- Claim `cac654e`; implementation `61d7d35`; this record follows on the same branch.
- `t_eos_param_info` now carries the page, the knob and the MIDI CC beside
  the name, range, default and flags. `EOS_PFLAG_LEVEL` marks the one record
  that is the last knob on every page. NRPN is the record's position: 16
  addresses per page, page in the MSB and index on the page in the LSB, as
  `usermanual.md` section 14.4 states. The old `g_knob_param` page table is
  gone; `eos_ui_knob_param_for()` reads the registry.
- The lock gate reads `EOS_PFLAG_LOCK`. A parameter without the flag cannot
  be locked; the sample slot is the one such part parameter. The panel route
  then edits the part value instead of adding a lock.
- The CC map comes from the factory map in `usermanual.md` section 14.3:
  CC 7 level, 10 pan, 71 resonance, 72 amp release, 73 amp attack, 74 cutoff,
  75 amp decay, 76 LFO rate and 77 LFO depth, and 78 filter envelope amount.
  CC 79 in the manual is a modulation slot depth, not a part parameter, so
  the part registry has no record for it. Every record has an NRPN address.
- `test_param` walks all 60 records: name, range, page and knob round trip,
  unique names and CCs, one NRPN address each, the factory CC map and the
  NRPN bounds. It also checks that the level knob reads back on all six pages,
  that the sampler page keeps an empty cell, and that the lock flag refuses
  the sample slot. `test_ui` now sets the sound page explicitly before its
  lock checks; an earlier test left the page on the sampler.
- Check: `make -C test clean test dsp sanitize syntax kernel_syntax`: 3121
  logic, 64 queue and 217 render checks, all pass; ASan and UBSan pass with
  3118 logic, 64 queue and 217 render checks; both syntax passes are clean.
- Not target-verified: no MIDI input path exists, so no CC or NRPN has been
  received. The map is host data read back by the test. No panel or board has
  used the generated pages.

## S6 evidence

- The project save already used the pattern order: write `PRJ_nnn.tmp`, move
  the old file to `PRJ_nnn.bak`, rename the temporary over the live name and
  remove the backup. `eos_storage_recover()` now runs a third pass for
  projects, so a power cut between those renames restores the last good
  project instead of leaving it unloadable.
- `eos_storage_project_temp_path()` and
  `eos_storage_project_backup_path()` expose the two recovery paths. The
  recovery pass uses the same batch of eight and repeat-until-clean rule as
  patterns and songs.
- `test_project` covers a backup-only project restored and loaded, a stale
  backup beside a live project removed, a temporary removed without becoming
  a project, and ten project backups restored across more than one batch.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3371
  logic, 64 queue, 10 MIDI and 217 render checks pass; sanitize is 3368
  logic, 217 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Host only. No card pull, interrupted install or target boot has been
  observed, so P5.1 remains `BLOCKED` on hardware; this task does not move
  any P1 gate.

## S7 evidence

- `eos_midi` now parses program change, stores CC 0 as a bank 0..15 and
  reports channel, program and bank through a program callback. The byte
  stream, running status and a parsed `eos_midi_receive_program()` call share
  the same path. A channel mismatch does not report.
- `eos_app_midi` registers `EVT_CHAN_PROGRAM_CHANGE`. The selected part's
  channel is checked, program 1..16 maps into the selected bank, and a
  successful load marks the pattern dirty and unsaved and imports its
  samples. Program 0 and out-of-range slots are ignored.
- `test_midi` covers bank plus program, parsed program, running status and a
  channel mismatch. `test_app_routes` saves a pattern in slot 1, sends CC 0
  and program 2 through the registered callbacks, and checks the loaded
  tempo; a mismatched channel and program 0 leave it alone.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3390
  logic, 64 queue, 10 MIDI and 217 render checks pass; sanitize is 3387
  logic, 217 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Host only. No controller, TRS input or board has sent a program change;
  the target gate remains P4.2.

## S8 evidence

- `eos_app_panel.c` now tries `_factory_project()` when a mounted card has no
  `PRJ.LAST`. It refuses when slot 0 already holds a pattern or a project, so
  user files are never overwritten. Otherwise it writes a default pattern
  named `FACTORY` to slot 0, writes a project named `FACTORY` that points at
  that pattern, and the project save sets `PRJ.LAST`.
- The live pattern keeps its tempo, root and scale. The factory save is
  atomic through the existing pattern and project save paths. A failed
  pattern save restores the old live name; a failed project save erases the
  pattern this pass wrote and restores the name, so the next attach can retry
  instead of leaving a half-created project.
- `test_app_routes` adds 13 checks: the first attach writes the last project,
  the pattern and the selected slot; a second attach loads the factory
  project and its `FACTORY` pattern; an existing slot-0 pattern is not
  claimed or overwritten; a failed write leaves no last pointer and no
  pattern and restores the live name; the next attach retries and succeeds.
  The old no-last stop test now asserts the factory result instead of a load
  stop.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3403
  logic, 64 queue, 10 MIDI and 217 render checks pass; sanitize is 3400
  logic, 217 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Host only. No blank card, power cycle or real factory content has run on
  target. The eight samples, short song and factory reset remain in P5.4;
  this slice does not move the P5.4 hardware gate.

## S9 evidence

- `eos_midi.c` now reports `0xF8` clock, `0xFA` start, `0xFB` continue and
  `0xFC` stop through an optional realtime callback. The callback runs
  without clearing the running status, so a clock byte can sit between a CC
  status and its data bytes. Active sensing, system common, reset and
  unknown realtime bytes do not reach the callback.
- `eos_midi_clock.c` is a transport-free follower. The first tick starts a
  window; 24 intervals are summed in half-milliseconds and divided into
  120000, giving BPM without floating point. The result is clamped to 20 to
  300 BPM. A zero interval or a gap over 500 ms starts a new window and keeps
  the last published tempo. Start and continue run the follower and reset
  the timing window; stop clears the running state and keeps the tempo.
- `test_midi` adds five checks: the clock callback runs, the four transport
  bytes reach it in order, active sensing is ignored, and reset is not a
  realtime event. `test_midi_clock` adds 14 checks: 120 and 60 BPM from
  uneven integer intervals, zero interval, long gap, both clamps, stop and
  continue, start keeping the tempo, and null arguments.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3433
  logic, 64 queue, 10 MIDI and 217 render checks pass; sanitize is 3430
  logic, 217 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Host only. No controller has sent clock or transport bytes. The clock
  source selector, the live playhead/transport bridge and clock send remain
  in P4.2; this slice does not move that target gate.

## S10 evidence

- `eos_midi_clock.c` now has an output generator beside the input follower.
  It takes a tempo and a monotonic half-millisecond timestamp and returns the
  number of `0xF8` bytes due. The accumulator holds the fraction of one tick,
  so the rate is exact over time and uses no floating point.
- The rate is `BPM * 24` ticks per minute. A one-second run gives 48 bytes at
  120 BPM, 24 at 60, 120 at 300 and 8 at 20. A tempo change keeps the phase
  and the accumulated fraction. Stop sends nothing. A gap over 500 ms drops
  the backlog rather than emitting a burst.
- `test_midi_clock` adds 14 checks for the output rates, the tempo change,
  stop, the gap and null arguments.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3447
  logic, 64 queue, 10 MIDI and 217 render checks pass; sanitize is 3444
  logic, 217 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Host only. No MIDI port or board has sent a clock byte. Clock source
  selection, the live transport bridge and MIDI send remain in P4.2; this
  slice does not move that target gate.

## S11 evidence

- `eos_app_midi` now registers the realtime clock, start, continue and stop
  callbacks. The clock source is an app setting with an internal default and
  an external mode. There is no screen for it yet.
- In external mode the clock callback feeds the 24-tick follower with
  `clock_get() / 2` and writes the published BPM into the live pattern.
  Start and continue set `g_playing`; stop clears it. The clock path does not
  set `g_dirty` or `g_unsaved`: following a clock is a performance state, not
  a pattern edit. Internal mode ignores all four callbacks.
- `test_app_routes` adds 9 checks: the callbacks are registered, the source
  changes, external start runs, 24 synthetic intervals set 120 BPM, the
  pattern stays clean, stop and continue work, and internal mode ignores the
  external start and tempo.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3456
  logic, 64 queue, 10 MIDI and 217 render checks pass; sanitize is 3453
  logic, 217 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Host only. No controller or board has sent a clock byte. A screen setting,
  clock send and target verification remain in P4.2; this slice does not move
  that target gate.

## S12 evidence

- The render path keeps the dry stereo sum and builds a second, post-pan
  send bus. Each part's contribution is scaled by the cached
  `g_part[part].c_mfx_send`, the send bus runs through the master effect,
  and only its wet return is added back. The dry signal is never removed.
- `EOS_P_MFX_SEND` now defaults to `EOS_PARAM_MAX` in the parameter table and
  in the DSP module defaults, so a master effect still hears every part until
  the parameter is reduced. The parameter is cached in `t_part` on every
  write, like the other per-frame values.
- `test_dsp` adds 3 checks: a master delay with the part send at zero leaves
  no tail after the voice is gone; the same delay at full send leaves one; a
  full send with the master mix at zero leaves none, because the mix is the
  return level. The existing master-bus check now asserts the dry onset is
  present and the echo arrives later, which is the send/return contract.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3456
  logic, 64 queue, 10 MIDI and 220 render checks pass; sanitize is 3453
  logic, 220 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Host only. No BF523 cycle count was taken. The send adds one multiply per
  part per frame; a 32-voice host CPU-time comparison stayed inside the
  run-to-run noise, so no new instruction table row is claimed. The P4.3
  insert split and parameter labels followed; target verification remains.

## S13 evidence

- `eos_fx` now exposes an insert catalog: bypass plus Overdrive, Wavefold,
  Bitcrush, Decimator, Ring Mod and Compressor. `eos_fx_insert_slot()` and
  `eos_fx_insert_type()` round trip, and `eos_fx_is_insert()` rejects every
  time based model. Tremolo is now marked time based, which it always was in
  the render path.
- `eos_param` treats `EOS_P_IFX_TYPE` as a catalog: the type knob and step
  reach only the seven insert choices, and a time-based value is clamped to
  bypass. A file or MIDI message that carries a time-based insert therefore
  loads as bypass instead of selecting a model that returned dry.
- `eos_fx_insert_set()` refuses a time-based model at the DSP boundary, so
  the per-voice state cannot hold one even if a caller bypasses the registry.
- `test_engine` checks the catalog and the setter; `test_param` sweeps every
  knob value and the step and clamp edges; `test_ui` now starts the bypass
  test from Overdrive.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3502
  logic, 64 queue, 10 MIDI and 220 render checks pass; sanitize is 3499
  logic, 220 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Firmware: `kernel.bin` 1,100,622 B, `dsp.elf` 176,633 B, `boot.ldr`
  51,248 B. Host only. No board or target was available; the insert B/C
  parameters followed in S14, master labels in S15 and tempo sync in S16,
  while target verification remains.

## S14 evidence

- `eos_fx_engine` now uses all three insert controls. Overdrive B is a tone
  low pass, Wavefold B shifts the fold symmetry, Bitcrush B sets a sample
  hold rate, Decimator B moves the hold period, Ring Mod B is the carrier
  depth, and Compressor B is the ratio. Overdrive, Wavefold, Bitcrush,
  Decimator and Ring Mod use C as output level; Compressor uses C as makeup.
- `eos_fx_insert_set()` resets the hold, phase, envelope and tone state only
  when the type changes, so turning a knob does not restart the effect.
- `eos_dsp_module` initialises the insert type, mix and A/B/C to the same
  values as the parameter registry, so a part without a pattern load does
  not start with a silent insert.
- `test_engine` checks the tone, symmetry, rate, jitter, depth, ratio and
  makeup paths, plus the dry ring path at depth zero.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3510
  logic, 64 queue, 10 MIDI and 220 render checks pass; sanitize is 3507
  logic, 220 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Firmware: `kernel.bin` 1,101,066 B, `dsp.elf` 177,081 B, `boot.ldr`
  51,692 B. Host only. S15 completed the master controls and S16 completed
  tempo sync; target verification remains.

## S15 evidence

- `eos_fx_master_set()` now takes the LFO rate from A for chorus, flanger,
  phaser and tremolo. The process path uses B as depth, C as feedback for the
  chorus, flanger and phaser, and C as shape for the tremolo.
- Pingpong uses C as the crossfeed width; tape echo uses C as a 2 ms wow
  modulation of the tap; reverb B is a one-pole damping amount and C is a
  predelay up to 50 ms; compressor B is the ratio and C is makeup.
- The master effect labels in `eos_fx.c` and the manual table now match those
  controls. Spring now says `Predelay`, not `Drive`; chorus says `Feedback`,
  not `Mix`.
- `test_engine` checks the four rate controls, tremolo depth and shape,
  chorus, flanger and phaser feedback, pingpong width, tape wow, reverb damp
  and predelay, and compressor ratio and makeup.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3527
  logic, 64 queue, 10 MIDI and 220 render checks pass; sanitize is 3524
  logic, 220 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Firmware: `kernel.bin` 1,101,862 B, `dsp.elf` 177,849 B, `boot.ldr`
  52,488 B. Host only. S16 completed tempo sync; target verification remains.

## S16 evidence

- `EOS_M_TEMPO_SYNC` now reaches the DSP through `EOS_DSP_MFX_SYNC_PARAM`.
  `SHIFT` + `MFX_SEND` toggles it from the panel, and new patterns default it
  to off.
- With sync on, the master chorus, flanger, phaser and tremolo take their LFO
  rate from A as a note division; the delay, pingpong and tape echo take
  their time from A the same way. Divisions run from 1/1 to 1/64, including
  triplets. The delay buffer clamps the longest divisions at 0.5 s.
- The DSP receives the live tempo at control rate and reconfigures the master
  effect when it changes.
- `test_engine` checks whole-note and fastest-division LFO rates, sync off,
  and a tempo-synced delay tap. `test_ui` checks the toggle. `test_storage`
  checks the sixth master parameter and its DSP index.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3537
  logic, 64 queue, 10 MIDI and 220 render checks pass; sanitize is 3534
  logic, 220 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Firmware: `kernel.bin` 1,102,370 B, `dsp.elf` 178,461 B, `boot.ldr`
  52,996 B. Host only. `MFX SEND` semantics and target verification remain.

## S17 evidence

- The `SYSTEM MIDI` page now draws `CLOCK INT` or `CLOCK MIDI` and
  `SEND ON` or `SEND OFF`; `ENTER` toggles the source and `WRITE` toggles
  the send switch, each with a toast.
- `eos_app_midi_tick()` runs from the app loop. With the internal source,
  clock send on and the transport running, it sends `0xFA`, then 24 `0xF8`
  ticks per beat, and `0xFC` on stop. An external source or send off emits
  nothing; changing either stops an output that was running.
- `ft_send_midi_byte()` exposes the existing kernel raw-byte send to the
  app for realtime messages.
- `test_app_routes` checks the start byte, 24 ticks in half a second at
  120 BPM, the stop byte, and that an external source sends nothing.
  `test_screen` checks the MIDI page follows the source and send state.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3548
  logic, 64 queue, 10 MIDI and 220 render checks pass; sanitize is 3545
  logic, 220 render, 64 queue and 10 MIDI; both syntax passes and the 29
  Markdown checks pass.
- Firmware: `kernel.bin` 1,102,370 B, `dsp.elf` 178,461 B, `boot.ldr`
  52,996 B. Host only. The target MIDI port, settings persistence and the
  rest of the MIDI page remain.

## B1 evidence

- `cmake --build build-boot --target bootloader` links `bootloader.elf` at
  `0x80000000`; the production `bootloader.bin` is 96,848 B, OC_RAM uses
  96,848 B of 112 KiB (84.44%), and the linker assertions keep it below the
  16 KiB MMU page table.
- The program loader accepts an ELF image, a VSB image and a flat
  `FTKERNL1` kernel `.bin`, checks the trailer version, size and DDR range,
  and copies the payload to `0xC0000000`. The checked-in `bin/kernel.bin`
  (1,102,370 B) is detected as a 1,102,306 B raw payload.
- `make -C test test_program_loader` passes 24 checks: the raw trailer,
  ELF and VSB detection, the load address, the raw copy and the malformed
  trailer and header cases.
- `make -C tools test` passes the C++ codec self-test.
  `./tools/sysex_boot --dry-run bin/sysex_boot.bin` reports a 96,848 B
  bootloader at entry `0x80000000`; the helper sends no kernel.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs`: 3548
  logic, 64 queue, 10 MIDI, 24 program loader and 220 render checks pass;
  sanitize is 3545 logic, 220 render, 64 queue, 10 MIDI and 24 program
  loader; both syntax passes and the 30 Markdown checks pass.
- A board report shows the first-stage Hacktribe handoff, the SD-card mount,
  the browser and the `kernel.bin` selection working; the kernel jump froze.
  The B2 `EOSBOOT.LOG` and the MMU/cache-off handoff are the next test; the
  kernel screen is not verified.

## B2 evidence

- `cpu/src/bootloader/cmd/boot_log.c` opens `EOSBOOT.LOG` append-only, writes
  the boot, program, size, identify, load, entry and handoff lines, and calls
  `f_sync` after every line.
- `handoff_program` cleans and flushes the caches, drains the write buffer,
  then disables the D-cache, I-cache and MMU before `bx` to the entry. The
  disassembly keeps the entry in `r4` across the CP15 calls.
- The production image is 96,848 B and the debug image is 96,864 B; both fit
  below the 112 KiB bootloader region.
- `make -C test clean test dsp sanitize syntax kernel_syntax docs` passes,
  and `make -C tools test` passes. The board run is not done; read
  `EOSBOOT.LOG` after selecting `kernel.bin`.

## B3 evidence

- `cpu/src/kernel/knl_sdlog.c` appends one synced `kernel <stage>` line to
  `EOSBOOT.LOG` per call, mounting and unmounting the card each time. A
  missing card drops the line and does not block the boot. Calls from tasks
  are serialised; a line that arrives while the card is busy is dropped
  rather than corrupting the FatFS state.
- `main.c` writes `kernel main`, `board`, `lcd`, `dsp` and `scheduler`;
  `startup.c` writes `kernel start_boot` after the MMU, caches and high
  vectors are set; the startup task writes `startup` and `tasks ok` or
  `tasks failed`.
- `dev_board.c` writes `pinmux`, `aintc`, `timer`, `delay`, `gpio`,
  `hardware` and `spi` sub-stages, bounds the B8P15 wait at one second,
  records a failed board stage and writes `kernel board B8P15 timeout` if
  the input never goes high.
- `svc_display.c` writes `task`, `reset`, `lcd_start`, `lcd_ready`, `init_ok`
  and `run`; `svc_panel.c` writes `task`, `init_start`, `ack` or `no_ack`;
  `svc_dsp.c` writes `task`, `init`, `reset`, `boot`, `boot_ok` or
  `boot_fail`, `ready` and a fault name; `usr_main.c` writes `task`,
  `init_start` and `init_ok` or `init_failed`.
- `semihosting.S` sets `r12` to a non-zero value before the debugger SWI, so
  a log call cannot enter the FreeRTOS yield path by accident.
- The ARM kernel cross-builds with the new sources; `make -C test clean test
  dsp sanitize syntax kernel_syntax docs` passes. The board run is not done;
  the screen is not verified.
