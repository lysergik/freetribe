# Active tasks

Status: active board
Owner: integrator
Last reviewed: 2026-12-10

This board holds the work that is ready or in progress. The order comes from
`docs/ROADMAP.md`. Detailed history stays in `TODO.md`.

## Rules

- A task is `ready` only when it has a `done when` line and a file list.
- A task is `claimed` only when one agent owns it and has a branch.
- Add the row before you open an editor. A task that is not on this board
  is not claimed.
- Two tasks must not claim the same file. Split the interface first.
- A task moves to `done` only with evidence and document updates.
- Do not add a task here to bypass the roadmap phase gates.

## Board

| ID | State | Task | Owner | Branch | Files | Done when |
| --- | --- | --- | --- | --- | --- | --- |
| D0.1 | `done` | Establish the documentation map, status, roadmap, workflow and UI contract | integrator | `docs/*` | `docs/`, root indexes | The new documents exist, root docs point to them, and no duplicated status claim remains |
| S1 | `done` | Bound the sample arena, registry and bank, and send the last WAV half-word (audit P1.5) | Buffy | `electribeos` | `eos_sample_arena.*`, `eos_sample_bank.h`, `eos_wav.c`, `eos_app_sample.c`, `test_sample.c` | A bad header or registry entry is refused, a 3-frame mono WAV sends two words, and the host suite passes |
| D0.2 | `claimed` | Reconcile the manual, control map and TODO with the new authorities | openhands | `docs/d0.2-reconcile` | `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `TODO.md`, `README.md`, `docs/UI.md` | No contradiction on scene count, voice budget, workspace names or status words |
| P1.1 | `ready` | Boot log from the kernel, startup, panel and DSP tasks | platform | — | `cpu/src/kernel/`, boot docs | A serial log shows the scheduler and task creation; failures are named |
| P1.2 | `ready` | DSP ready handshake and bounded retry | platform/DSP | — | `svc_dsp`, `svc_cpu`, `dev_dsp`, `main.c` | A loader failure and a missing ready message both produce a visible fault |
| P1.3 | `ready` | Measure the real DSP clock and block cost | DSP | — | DSP profiling path, `ELECTRIBEOS.md` | A target measurement replaces or labels the 400 MHz/1 IPC assumptions |
| P2.1 | `ready` | Implement the UI frame contract | UI | — | `eos_gfx`, `eos_screen`, screen tests | Every workspace has a reference bitmap and the five-row contract |
| P2.2 | `ready` | PERFORM grid with live data | UI | — | `eos_screen`, `eos_app_panel`, `test_screen` | Part grid, meters, selection, mute/solo and dirty mark are live |
| P2.3 | `ready` | SEQUENCE grid and inline detail | UI/sequencer | — | `eos_screen`, `eos_ui`, `eos_seq`, tests | Step grid, playhead, focus, record and locks have route tests |
| P2.4 | `ready` | SOUND pages with graph | UI/DSP | — | `eos_screen`, parameter registry, tests | Six pages, eight cells and a graph; every parameter has one home |

## S1 evidence

- Code commit `275c89b`, merged as `7ac2261`.
- `make -C test clean test dsp sanitize syntax kernel_syntax`: 1490 logic,
  61 queue and 188 render checks, all pass.
- `test_sample` adds 32 checks for header and registry bounds, the bank
  rejection count, and the WAV half-word.
- Not target-verified: no WAV has been imported on a board.

## D0.2 evidence

- Workspace names now follow `docs/UI.md`: `PERFORM`, `SEQUENCE`, `SOUND` and
  `LIBRARY`, with `SCENE` and `SYSTEM` as overlays. The manual and control map
  use those names; `TODO.md` marks the old layer names as historical aliases.
- Scene count is 8 in the manual, control map, UI document, README and
  product document. The stale "control map says 16" sentence is gone.
- Voice budget is 32 slots with about 14 in the current budget, not a
  32-voice shipping claim, in README, manual, TODO and STATUS.
- Manual status tags now use `BUILT-HOST`, `WIRED`, `SPEC` and `BLOCKED`;
  the old `BUILT` and `TARGET` tags are gone.
- Markdown link check: 0 missing links.
- Docs-only change. No code or hardware verification was added.
- Implementation complete on `docs/d0.2-reconcile`; awaiting review and merge.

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
