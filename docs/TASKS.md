# Active tasks

Status: active board
Owner: integrator
Last reviewed: 2026-12-09

This board holds the work that is ready or in progress. The order comes from
`docs/ROADMAP.md`. Detailed history stays in `TODO.md`.

## Rules

- A task is `ready` only when it has a `done when` line and a file list.
- A task is `claimed` only when one agent owns it and has a branch.
- Two tasks must not claim the same file. Split the interface first.
- A task moves to `done` only with evidence and document updates.
- Do not add a task here to bypass the roadmap phase gates.

## Board

| ID | State | Task | Owner | Branch | Files | Done when |
| --- | --- | --- | --- | --- | --- | --- |
| D0.1 | `done` | Establish the documentation map, status, roadmap, workflow and UI contract | integrator | `docs/*` | `docs/`, root indexes | The new documents exist, root docs point to them, and no duplicated status claim remains |
| D0.2 | `ready` | Reconcile the manual, control map and TODO with the new authorities | docs | — | `usermanual.md`, `ELECTRIBEOS-CONTROLS.md`, `TODO.md`, `README.md` | No contradiction on scene count, voice budget, workspace names or status words |
| P1.1 | `ready` | Boot log from the kernel, startup, panel and DSP tasks | platform | — | `cpu/src/kernel/`, boot docs | A serial log shows the scheduler and task creation; failures are named |
| P1.2 | `ready` | DSP ready handshake and bounded retry | platform/DSP | — | `svc_dsp`, `svc_cpu`, `dev_dsp`, `main.c` | A loader failure and a missing ready message both produce a visible fault |
| P1.3 | `ready` | Measure the real DSP clock and block cost | DSP | — | DSP profiling path, `ELECTRIBEOS.md` | A target measurement replaces or labels the 400 MHz/1 IPC assumptions |
| P2.1 | `ready` | Implement the UI frame contract | UI | — | `eos_gfx`, `eos_screen`, screen tests | Every workspace has a reference bitmap and the five-row contract |
| P2.2 | `ready` | PERFORM grid with live data | UI | — | `eos_screen`, `eos_app_panel`, `test_screen` | Part grid, meters, selection, mute/solo and dirty mark are live |
| P2.3 | `ready` | SEQUENCE grid and inline detail | UI/sequencer | — | `eos_screen`, `eos_ui`, `eos_seq`, tests | Step grid, playhead, focus, record and locks have route tests |
| P2.4 | `ready` | SOUND pages with graph | UI/DSP | — | `eos_screen`, parameter registry, tests | Six pages, eight cells and a graph; every parameter has one home |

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
