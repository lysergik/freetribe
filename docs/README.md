# Documentation map

ElectribeOS is large enough that one document cannot be the product, the
manual, the architecture, the status board and the task list at the same time.
This directory is the entry point. It says which document owns which fact, so
two agents cannot both be right about the same thing.

## Read this first

If you are an agent starting work:

1. `docs/STATUS.md` — what is actually proven, and what is not.
2. `docs/ROADMAP.md` — the only order work is done in.
3. `docs/TASKS.md` — the active claims. Do not start unclaimed work.
4. `docs/WORKFLOW.md` — branch, review, evidence and conflict rules.
5. The document for your area, from the table below.

If you want the owner's planning view, read `docs/PROGRESS.md`; it is an
estimate, not a status claim.

Do not read the whole repository before choosing a task. Read the task, then
the documents and files it names.

## Current state (2026-12-11)

The integration branch is `electribeos`. Fetch `origin/electribeos` for the
current head. No task is claimed and no task is `ready`: P3.3c, P3.4 (with
P3.4a and P3.4b), P3.6 and P4.2a (transport-free MIDI input) are done. The
BF523 DSP, the stock and `attenuate` fallback images, the sysex debug channel
and the DSP parser reset are integrated from the `dsp/bf523-fallback` line;
the remaining P1.1/P1.2 work is target observation. The next work is the
hardware gates in `docs/ROADMAP.md` and the blocked tasks in `docs/TASKS.md`.

Claim one task in `docs/TASKS.md` before the first edit. `docs/WORKFLOW.md`
has the branch, test, rebase and merge commands. If a task needs a file owned
by another task, split the interface first.

## Authority table

When two documents disagree, the authority column wins. Fix the other one in
the same change; do not leave the contradiction for the next agent.

| Fact | Authority | Everything else |
| --- | --- | --- |
| Why the instrument exists, who it is for, what it will not become | `docs/PRODUCT.md` | README, manual introduction |
| Screen layout, interaction model, focus, feedback and UI acceptance | `docs/UI.md` | manual chapter 3, control map |
| Blackfin boot, DSP images and fallback | `docs/DSP.md` | `dsp/firmware/README.md`, `ELECTRIBEOS.md` |
| Sysex debug channel and TRS monitor | `docs/DEBUG.md` | `tools/sysex_monitor.py`, `docs/DSP.md` |
| SD-card bootloader, program loader and host loader protocol | `docs/BOOTLOADER.md` | `tools/sysex_boot.cpp`, `tools/Makefile`, `cpu/src/bootloader/` |
| Hardware bring-up and target evidence capture | `docs/BRINGUP.md` | `docs/STATUS.md`, `docs/TASKS.md` |
| ARM kernel emulator | `docs/EMULATOR.md` | `tools/emulator/README.md`, `docs/STATUS.md` |
| Every physical control and what it does in each workspace | `ELECTRIBEOS-CONTROLS.md` | manual chapter 17, UI control rails |
| System architecture, memory map, task plane, DSP channel, file formats, cost model | `ELECTRIBEOS.md` | README diagram, architecture summaries |
| What has been proven, how, and what remains unverified | `docs/STATUS.md` | README status, manual status, TODO prose |
| Order of work and release gates | `docs/ROADMAP.md` | TODO order, manual first-fix order |
| Active task claims and file ownership | `docs/TASKS.md` | GitHub issues, chat messages |
| Detailed historical engineering notes | `TODO.md` | — |
| Target user-facing behaviour | `usermanual.md` | UI mockups |
| Build, test and measurement commands | `AGENTS.md`, `SKILLS.md` | README build section |
| Owner-requested progress estimate (percentages; non-authoritative) | `docs/PROGRESS.md` | `docs/STATUS.md` wins on any conflict |
| Audit history | `docs/audits/` | — |
| Decisions that should not be relitigated casually | `docs/decisions/` | — |

## Status words

Use only these words in status fields. They are deliberately not
percentages.

| Word | Meaning |
| --- | --- |
| `SPEC` | Designed and written down; no implementation claim. |
| `BUILT-HOST` | Code exists and the host suites exercise the logic. |
| `WIRED` | Reachable from the real app or panel route; still no hardware proof. |
| `TARGET-VERIFIED` | Observed on an Electribe 2, with the evidence recorded. |
| `BLOCKED` | Cannot progress; the blocker is named. |
| `DEFERRED` | Deliberately out of scope for this phase. |

A host test is evidence for `BUILT-HOST`, not for `WIRED` and never for
`TARGET-VERIFIED`.

## Branch and integration model

Until the unrelated histories are deliberately bridged:

- `electribeos` is the integration branch.
- Feature branches start from `electribeos` and open pull requests into
  `electribeos`.
- `main` is the legacy upstream history. It has no common ancestor with
  `electribeos`, so a pull request from `electribeos` to `main` is rejected by
  GitHub. Do not treat that rejection as a code problem.
- No agent pushes directly to `main`.
- The repository currently has one development branch, `electribeos`, and
  legacy `main`. Snapshot tags (`snapshot/<date>`) are read-only points kept
  before broad documentation or cleanup passes.

If a history bridge is ever wanted, it is a separate, reviewed decision, not a
side effect of a feature branch.

## Where the old documents fit

- `README.md` — the front door: what the project is and where to go next.
- `ELECTRIBEOS.md` — the engineering reference. It owns architecture and cost,
  not project status.
- `ELECTRIBEOS-CONTROLS.md` — the physical control contract.
- `usermanual.md` — the product manual and target behaviour. Its tags say what
  is built, wired or target; it is not the status authority.
- `TODO.md` — the detailed historical ledger. New work is ordered by
  `docs/ROADMAP.md` and claimed in `docs/TASKS.md`.
- `AGENTS.md` — the short operating rules for any agent or human.
- `SKILLS.md` — repeatable recipes, not project status.
- The old `suggestion.md` audit is archived at
  `docs/audits/2026-12-09-code-audit.md`.
- `docs/audits/2026-12-09-branch-audit.md` — what to collect before deleting
  the extra branches; reference patches live in `docs/audits/patches/`.

## Documentation rules

1. One fact has one home. Link to it; do not copy it.
2. Counts, sizes and timings are evidence, not decoration. Put them in
   `docs/STATUS.md` or the measurement table they belong to, with the command
   that produced them.
3. No percentage-complete claims. They hide the difference between host tests
   and hardware. The single exception is `docs/PROGRESS.md`, which the owner
   requested and which is explicitly a non-authoritative planning estimate.
4. Prefer stable names over line numbers. Line numbers rot; function and file
   names survive.
5. Every design document has a status, an owner and a last-reviewed date.
6. A change that alters behaviour updates the documents in the matrix in
   `docs/WORKFLOW.md`.
7. An audit is dated and archived. It is not rewritten to look current.
