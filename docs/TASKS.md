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
| D0.2 | `done` | Reconcile the manual, control map and TODO with the new authorities | openhands | `docs/d0.2-reconcile` | `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `TODO.md`, `README.md`, `docs/UI.md` | No contradiction on scene count, voice budget, workspace names or status words |
| P1.1 | `ready` | Boot log from the kernel, startup, panel and DSP tasks | platform | — | `cpu/src/kernel/`, boot docs | A serial log shows the scheduler and task creation; failures are named |
| P1.2 | `ready` | DSP ready handshake and bounded retry | platform/DSP | — | `svc_dsp`, `svc_cpu`, `dev_dsp`, `main.c` | A loader failure and a missing ready message both produce a visible fault |
| P1.3 | `ready` | Measure the real DSP clock and block cost | DSP | — | DSP profiling path, `ELECTRIBEOS.md` | A target measurement replaces or labels the 400 MHz/1 IPC assumptions |
| P2.1 | `done` | Implement the UI frame contract | openhands | `ui/p2.1-frame-contract` | `eos_screen.c`, `eos_screen.h`, `eos_panel_actions.c`, `test/test_screen.c`, `docs/UI.md`, `docs/STATUS.md`, `usermanual.md`, `ELECTRIBEOS.md`, `docs/TASKS.md` | Every workspace has a reference bitmap and the five-row contract |
| P2.2 | `done` | PERFORM grid with live data | openhands | `ui/p2.2-perform-live` | `eos_screen.c`, `eos_screen.h`, `eos_app_panel.c`, `eos_app.h`, `electribeos.c`, `test/test_screen.c`, `test/test_app_routes.c`, `docs/UI.md`, `usermanual.md`, `docs/STATUS.md`, `ELECTRIBEOS.md`, `docs/TASKS.md` | Part grid, meters, selection, mute/solo and dirty mark are live |
| P2.3 | `done` | SEQUENCE grid and inline detail | openhands | `ui/p2.3-sequence-grid` | `eos_screen.c`, `eos_screen.h`, `eos_app_panel.c`, `eos_panel_actions.c`, `test/test_screen.c`, `test/test_step.c`, `test/test_record.c`, `test/test_actions.c`, `test/test_app_routes.c`, `docs/UI.md`, `docs/STATUS.md`, `ELECTRIBEOS.md`, `usermanual.md`, `docs/TASKS.md` | Step grid, playhead, focus, record and locks have route tests |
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
- Reference hashes are updated for all nine screens, the dialog and the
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
- Not merged: this branch is stacked on the D0.2 branch and is ready for
  integration into `electribeos` after D0.2.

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
- Not merged: this branch is stacked on P2.1 and is ready for integration
  after P2.1.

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
- New checks cover the focus ring, playhead fill and marker, lock dot,
  fill/slide/tie marks, page range, the lock overlay leaving the part
  unchanged, and the record pad route.
- Docs updated: `docs/UI.md` (rail labels), `usermanual.md` (title, footer,
  micro, record visibility and lock dot), `docs/STATUS.md` (1638 and the UI
  rows) and `ELECTRIBEOS.md` (SEQUENCE body and suite description).
- Not target-verified: no LCD or panel has drawn the grid, the playhead or
  the lock dot.
- Not merged: this branch is stacked on P2.2 and is ready for integration
  after P2.2.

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
