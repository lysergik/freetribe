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
| D0.2 | `done` | Reconcile the manual, control map and TODO with the new authorities | Buffy | `freebuff/6369a704a2d151b9a11154b5` | `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `TODO.md`, `README.md`, `docs/UI.md` | No contradiction on scene count, voice budget, workspace names or status words |
| M6.2 | `done` | Exercise all eight oscillator dispatch masks in the render suite | Buffy | `freebuff/6369a704a2d151b9a11154b5` | `test/test_dsp.c`, `docs/STATUS.md` | Every mask renders sound, differs from the all-common mix and is bounded; the render suite passes |
| M6.1 | `done` | Recover the oscillator control cost against the pre-M6 tree | Buffy | `freebuff/6369a704a2d151b9a11154b5` | `electribeos.c`, `test/bench_dsp.c`, `ELECTRIBEOS.md`, `TODO.md`, `docs/STATUS.md` | Three runs at 32 voices on this tree and on `3f21556`; the five controls still have tests; the count is recorded or the docs say it cannot beat the old count |
| P1.1 | `ready` | Boot log from the kernel, startup, panel and DSP tasks | platform | — | `cpu/src/kernel/`, boot docs | A serial log shows the scheduler and task creation; failures are named |
| P1.2a | `done` | Drive the real DSP service through both boot faults | Buffy | `freebuff/6369a704a2d151b9a11154b5` | `test/test_boot_service.c`, `test/Makefile` | The refused load reaches `PANIC_DSP_BOOT` and three closed windows reach `PANIC_DSP_READY` at the service call sites |
| P1.2 | `done` | DSP ready handshake and bounded retry | Buffy | `freebuff/6369a704a2d151b9a11154b5` | `svc_dsp`, `svc_dsp_boot.*`, `ft_error.h`, `test/test_boot.c` | A loader failure and a missing ready message both produce a visible fault |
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

## D0.2 evidence

- Scenes: `README.md`, `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`,
  `docs/PRODUCT.md` and `docs/UI.md` all say 8; no 16-scene claim remains.
- Voice budget: every document says 32 slots and about 14 in the current
  budget; none describes 32 as a shipping capability.
- Workspaces: `usermanual.md` and `ELECTRIBEOS-CONTROLS.md` now use
  `PERFORM`, `SEQUENCE`, `SOUND` and `LIBRARY`. The old `PART`, `SEQ`,
  `PATTERN` and `PERFORMANCE` layer names are gone. `SCENE`, `SYSTEM` and
  `DIALOG` are named as overlays.
- Status words: the manual's `BUILT` and `TARGET` tags are now `BUILT-HOST`
  and `SPEC`; its legend links to `docs/README.md`. The old section 18.1
  status table is replaced by a link to `docs/STATUS.md`.
- The manual's chapter 17 headings now match the workspace names.

## M6.1 evidence

- `3f21556` and the recovered tree were measured on the same host, three runs
  each, with `BENCH_MARK=1 BENCH_VOICES=32 ./test/icount ./test/bench_pcs`.
  Pre-M6: 1,738,894 (1,738,890..1,738,930). Recovered: 1,722,524
  (1,722,506..1,722,641), 16,370 lower. At 14 voices: 947,953
  (947,861..948,015).
- The change is in `_render`: the default mask (two common slots and a
  special third slot) has its own path; the other seven masks take one
  switch. `bench_dsp` gained `BENCH_OSC2` and `BENCH_OSC3` to select them.
- Against `6511bb3`, three runs each: all-analog is 1,622,059
  (1,622,052..1,622,169) against 1,630,361 (1,630,287..1,630,438), 8,302
  lower; special-heavy (noise, FM, Karplus) is 1,941,474
  (1,941,445..1,941,580) against 1,998,851 (1,998,715..1,998,933), 57,377
  lower. The general path is not slower.
- The five controls keep their render checks: FM ratio, OSC1 phase, OSC3
  mode, noise colour and Karplus pitch, detune and glide. `make -C test dsp`
  passes 211 checks.
- Not target-verified. The 1,763,457 figure is from another host and session
  and is kept as history.

## M6.2 evidence

- `test_dsp.c` adds 23 checks. Mask 0 (all common) must be audible and
  bounded; masks 1 to 7 must be audible, different from mask 0 and bounded.
- The masks put FM on slot 1, noise on slot 2 and Karplus on slot 3, so all
  eight switch cases run.
- `make -C test dsp`: 211 checks, 0 failures.

## P1.2 evidence

- The boot policy is in `svc_dsp_boot.c`: a refused load returns a load
  fault, and a ready window closes after `DSP_READY_TIMEOUT_MS`. Three
  attempts are allowed.
- `svc_dsp.c` panics with `PANIC_DSP_BOOT` when the loader refuses the image
  and with `PANIC_DSP_READY` when the last window closes. The two faults are
  now distinguishable in the panic output.
- `test_boot.c` adds 28 host checks: init, refused load, one window, the
  deadline, retries 1 to 3, a ready inside the window, a late poll with a
  waiting reply, a wrapped tick counter and an idle poll.
- `test_boot_service` drives the real `svc_dsp.c` with fake devices: a
  refused load reaches `PANIC_DSP_BOOT` and three closed ready windows reach
  `PANIC_DSP_READY`. 4 checks pass.
- `make -C test`: 1519 logic and 61 queue checks. `make -C test dsp`: 211
  render checks. Sanitize, syntax and kernel syntax pass.
- Not target-verified: no loader ran, no DSP sent `SYSTEM_READY` and no
  serial or panel output was observed on a board.

## P1.2a evidence

- `test_boot_service` links the real `svc_dsp.c` and replaces the delay,
  SPI, IPC and FreeRTOS calls with fakes.
- A refused loader stops after one boot and reaches `PANIC_DSP_BOOT` (6).
- With the loader fixed, three closed ready windows reach `PANIC_DSP_READY`
  (7). The service makes the three loads the policy allows.
- 4 checks pass. The binary is part of `make -C test` and of the sanitizer
  build.
- Not target-verified: no loader or DSP ran.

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
