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

| ID | State | Task | Owner | Branch | Files | Done when |
| --- | --- | --- | --- | --- | --- | --- |
| D0.1 | `done` | Establish the documentation map, status, roadmap, workflow and UI contract | integrator | `docs/*` | `docs/`, root indexes | The new documents exist, root docs point to them, and no duplicated status claim remains |
| S1 | `done` | Bound the sample arena, registry and bank, and send the last WAV half-word (audit P1.5) | Buffy | `electribeos` | `eos_sample_arena.*`, `eos_sample_bank.h`, `eos_wav.c`, `eos_app_sample.c`, `test_sample.c` | A bad header or registry entry is refused, a 3-frame mono WAV sends two words, and the host suite passes |
| S2 | `done` | Make storage mount failures visible and recover every backup (audit P1.6) | Buffy | `electribeos` | `eos_storage.*`, `eos_storage_fatfs.*`, `eos_panel_actions.*`, `eos_app_panel.c`, `eos_app_sample.c`, `test_storage.c`, `test_actions.c`, `usermanual.md`, `ELECTRIBEOS.md`, `docs/UI.md`, `TODO.md` | A missing card, a non-FAT card and a mount failure each show their own dialog; recovery restores more than eight backups; a failed repair fails the mount; the host suite passes |
| S3 | `done` | Drive the NULL-storage save, load and sample routes on the host (S2 follow-up) | Buffy | `electribeos` | `test/Makefile`, `test/test_eos.c`, `test/test_app_routes.c`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | The host suite links `eos_app_panel.c` and `eos_app_sample.c`, calls the panel save, load and sample routes with NULL storage, and checks each mount dialog |
| S4 | `done` | Validate patch files semantically (audit P1.7) | Buffy | `electribeos` | `eos_patch.*`, `eos_seq.h`, `eos_proto.h`, `eos_ui.h`, `eos_storage.*`, `test_proto.c`, `test_storage.c`, `docs/TASKS.md`, `docs/STATUS.md`, `ELECTRIBEOS.md` | A well-formed file with an out-of-range part, step, scene, master or chain field is refused with a distinct error; the live pattern stays; boundary values still load; the host suite passes |
| D0.2 | `ready` | Reconcile the manual, control map and TODO with the new authorities | docs | — | `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `TODO.md`, `README.md` | No contradiction on scene count, voice budget, workspace names or status words |
| P1.1 | `ready` | Boot log from the kernel, startup, panel and DSP tasks | platform | — | `cpu/src/kernel/`, boot docs | A serial log shows the scheduler and task creation; failures are named |
| P1.2 | `ready` | DSP ready handshake and bounded retry | platform/DSP | — | `svc_dsp`, `svc_cpu`, `dev_dsp`, `main.c` | A loader failure and a missing ready message both produce a visible fault |
| P1.3 | `ready` | Measure the real DSP clock and block cost | DSP | — | DSP profiling path, `ELECTRIBEOS.md` | A target measurement replaces or labels the 400 MHz/1 IPC assumptions |
| P2.1 | `ready` | Implement the UI frame contract | UI | — | `eos_gfx`, `eos_screen`, screen tests | Every workspace has a reference bitmap and the five-row contract |
| P2.2 | `ready` | PERFORM grid with live data | UI | — | `eos_screen`, `eos_app_panel`, `test_screen` | Part grid, meters, selection, mute/solo and dirty mark are live |
| P2.3 | `ready` | SEQUENCE grid and inline detail | UI/sequencer | — | `eos_screen`, `eos_ui`, `eos_seq`, tests | Step grid, playhead, focus, record and locks have route tests |
| P2.4 | `ready` | SOUND pages with graph | UI/DSP | — | `eos_screen`, parameter registry, tests | Six pages, eight cells and a graph; every parameter has one home |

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

- Claim commit `546d005`; implementation and tests are in `5a6a925`; this
  evidence and the status updates are in the follow-up commit.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1573 logic,
  61 queue and 188 render checks, all pass.
- `eos_patch_read` validates after the CRC: part channel/pad/scale/root,
  step note/velocity/gate/flags/probability/micro/ratchet/locks, master
  values, scene mute/solo bits and chain slots. A bad field returns
  `EOS_PATCH_E_INVALID`; a card load maps it to `EOS_STORAGE_E_FORMAT`.
- `test_proto` adds 36 boundary, rejection and direct-validator checks;
  `test_storage` adds a CRC-valid file with a bad MIDI channel, checks the
  bad-file result and that the live pattern is unchanged (4 checks).
- Not target-verified: no card load or power cycle has run.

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
