# Active tasks

Status: active board
Owner: integrator
Last reviewed: 2026-12-10

This board holds the work that is ready or in progress. The order comes from
`docs/ROADMAP.md`. Detailed history stays in `TODO.md`.

## Rules

- A task is `ready` only when it has a `done when` line and a file list.
- A task is `claimed` only when one agent owns it and has a branch.
- Read the claim rules in `docs/WORKFLOW.md`. A task that is not on this
  board is not claimed.
- Two tasks must not claim the same file. Split the interface first.
- A task moves to `done` only with evidence and document updates.
- Do not add a task here to bypass the roadmap phase gates.

## Board

| ID | State | Task | Owner | Branch | Files | Done when | Blocked by | Next action |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| D0.1 | `done` | Establish the documentation map, status, roadmap, workflow and UI contract | integrator | `docs/*` | `docs/`, root indexes | The new documents exist, root docs point to them, and no duplicated status claim remains | — | — |
| S1 | `done` | Bound the sample arena, registry and bank, and send the last WAV half-word (audit P1.5) | Buffy | `electribeos` | `eos_sample_arena.*`, `eos_sample_bank.h`, `eos_wav.c`, `eos_app_sample.c`, `test_sample.c` | A bad header or registry entry is refused, a 3-frame mono WAV sends two words, and the host suite passes | — | — |
| S2 | `done` | Make storage mount failures visible and recover every backup (audit P1.6) | Buffy | `electribeos` | `eos_storage.*`, `eos_storage_fatfs.*`, `eos_panel_actions.*`, `eos_app_panel.c`, `eos_app_sample.c`, `test_storage.c`, `test_actions.c`, `usermanual.md`, `ELECTRIBEOS.md`, `docs/UI.md`, `TODO.md` | A missing card, a non-FAT card and a mount failure each show their own dialog; recovery restores more than eight backups; a failed repair fails the mount; the host suite passes | — | — |
| S3 | `done` | Drive the NULL-storage save, load and sample routes on the host (S2 follow-up) | Buffy | `electribeos` | `test/Makefile`, `test/test_eos.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | The host suite links `eos_app_panel.c` and `eos_app_sample.c`, calls the panel save, load and sample routes with NULL storage, and checks each mount dialog | — | — |
| S4 | `done` | Validate patch files semantically (audit P1.7) | Buffy | `electribeos` | `eos_patch.*`, `eos_seq.h`, `eos_proto.h`, `eos_ui.h`, `eos_storage.*`, `test_proto.c`, `test_storage.c`, `usermanual.md`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | A well-formed file with an out-of-range channel, pad, scale, root, step, master or chain field is refused with a distinct error; fields the parser can clamp safely are repaired; scene mute/solo bits are masked; the live pattern stays; boundary values still load; the host suite passes | — | — |
| S5 | `done` | Reduce panel and screen work in the 1 kHz loop (audit P1.8) | Buffy | `electribeos` | `eos_app_panel.*`, `eos_app.h`, `electribeos.c`, `svc_panel.*`, `svc_panel_led.*`, `CMakeLists.txt`, `test_app_routes.c`, `test_panel_led.c`, `test_eos.c`, `test/Makefile`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | Panel paint is time-throttled to 30 Hz on the 500 us clock, a repeated LED state sends no MCU message, toast and overlay timers use real elapsed time, and the host suite passes | — | — |
| P1.1 | `blocked` | Boot log from the kernel, startup, panel and DSP tasks | Buffy | `electribeos` | `cpu/src/kernel/main.c`, `knl_tasks.c`, `svc_panel.c`, `svc_dsp.c`, `cpu/src/user/usr_main.c` | A serial log shows the scheduler and task creation; failures are named | `No Electribe 2 board and no serial log; the log and the failure paths are host-tested only.` | Flash the kernel on a board, capture the serial log, and record the task lines and any failure name. |
| P1.2 | `blocked` | DSP ready handshake, protocol version, bounded retry and a visible fault | Buffy | `electribeos` | `svc_dsp`, `svc_dsp.h`, `dev_dsp_boot`, `svc_cpu.c`, `dsp_protocol_version.h`, `test_proto`, `test/Makefile` | A loader failure, a missing ready message and a protocol version mismatch each produce a visible fault | `No board to observe SYSTEM_READY or the fatal screen, and no Blackfin toolchain on this machine to build the DSP image.` | Boot with the DSP held in reset and confirm DSP boot failed: no ready on the screen; then boot an image with another protocol version and confirm the mismatch message. |
| D0.2 | `done` | Reconcile the manual, control map and TODO with the new authorities | Buffy | `electribeos` | `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `ELECTRIBEOS.md`, `TODO.md`, `README.md`, `docs/UI.md` | No contradiction on scene count, voice budget, workspace names or status words | — | — |
| P1.3 | `ready` | Measure the real DSP clock and block cost | DSP | — | DSP profiling path, `ELECTRIBEOS.md` | A target measurement replaces or labels the 400 MHz/1 IPC assumptions | — | — |
| P1.4 | `blocked` | Pattern playback: CPU publishes the pattern, DSP playhead walks it, panel PLAY and STOP drive it | openhands | `platform/p1.4-pattern-playback` | `common/apps/electribeos/eos_publish.*`, `eos_playhead.*`, `cpu/src/apps/electribeos/eos_app_panel.c`, `test/test_dsp.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | Host: publish and playhead agree on step and frame, and the panel PLAY/STOP routes set the transport; board: a pattern walks and a pad sounds on the instrument | `No Electribe 2 board; no pattern has played and no pad has sounded.` | Play a pattern on the instrument and record the step and the audio. |
| P1.5 | `blocked` | Panel input reaches the real callbacks without blocking audio | openhands | `platform/p1.5-panel-routes` | `svc_panel.*`, `cpu/src/apps/electribeos/eos_app_panel.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md` | Host: every button, pad, knob and encoder route has a callback test; board: a pad note and a panel edit are observed while audio runs | `No board to read a panel packet or a pad while audio runs.` | Press a pad and turn an encoder on the instrument while a pattern plays. |
| P1.6 | `blocked` | Save, load and power-cycle one pattern on the SD card | — | — | `eos_storage.*`, `eos_app_panel.c`, `test/test_storage.c`, `test/test_app_routes.c`, `docs/STATUS.md` | Host: save/load and a failed save keep the old pattern; board: a saved pattern survives a power cycle | `No SD card and no board power-cycle run.` | Save a pattern on a card, power-cycle the instrument and load it. |
| P1.7 | `blocked` | Import one WAV, assign it, play it, reboot and play it again | — | — | `eos_wav.*`, `eos_app_sample.c`, `eos_sample_arena.*`, `test/test_sample.c`, `test/test_app_routes.c`, `docs/STATUS.md` | Host: import, registry and assignment bounds pass; board: the assigned WAV plays before and after a reboot | `No board, no card and no sample arena run on target.` | Import a WAV, assign it, play it, reboot and play it again. |
| P2.1 | `ready` | Implement the UI frame contract | UI | — | `eos_gfx`, `eos_screen`, screen tests | Every workspace has a reference bitmap and the five-row contract | — | — |
| P2.2 | `ready` | PERFORM grid with live data | UI | — | `eos_screen`, `eos_app_panel`, `test_screen` | Part grid, meters, selection, mute/solo and dirty mark are live | — | — |
| P2.3 | `ready` | SEQUENCE grid and inline detail | UI/sequencer | — | `eos_screen`, `eos_ui`, `eos_seq`, tests | Step grid, playhead, focus, record and locks have route tests | — | — |
| P2.4 | `ready` | SOUND pages with graph | UI/DSP | — | `eos_screen`, parameter registry, tests | Six pages, eight cells and a graph; every parameter has one home | — | — |

## P1.1 evidence

- The log now names what it did: `kernel tasks starting`, `task <name>
  started`, `kernel service tasks running`, `startup task running`, `user
  task running`, `panel task running`, `dsp task running`, and `user init ok`
  or `user init failed`.
- A failure names its cause: `kernel start failed: user event queue`,
  `kernel start failed: filesystem lock`, `kernel start failed: task <name>`,
  `startup task create failed` and `user task create failed`. A failed
  service start calls `fatal_error_impl` after the log line, so the panel
  gets a trap with the file and line.
- Check: `make -C test clean test` and `make -C test kernel_syntax` pass.
- Not verified: no serial log exists. No board has run this code, so the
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
- Check: `make -C test clean test` (1628 logic and 64 queue checks),
  `make -C test kernel_syntax`, `make -C test syntax` and `make -C test
  sanitize` pass. The boot policy cases cover success, the limit boundary,
  two retries, the timeout, a loader failure, a sticky fault, a late ready,
  zero attempts, the millisecond wrap, a version match, a version mismatch,
  version 0 (an old build), the maximum number and a null state.
- Not verified: the DSP half of the change is in `dsp/src/kernel/service/
  svc_cpu.c`, which no host check parses; the Blackfin toolchain is not on
  this machine. No board has drawn the fatal screen either, so the visible
  fault is `WIRED`, not `TARGET-VERIFIED`. To close it, hold the DSP in
  reset, boot, and confirm the screen shows `DSP boot failed: no ready`.
  Then boot a DSP image built against another protocol version and confirm
  `DSP boot failed: protocol 2, need 1`.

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
