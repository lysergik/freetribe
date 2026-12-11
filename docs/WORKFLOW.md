# Working together

Status: active
Owner: integrator
Last reviewed: 2026-12-10

This repository is developed by several agents at once. The failure mode is
not “an agent cannot write code”. It is two agents writing plausible changes
to the same interface, both updating a different document to say they are
right, and a third agent inheriting the contradiction.

The rules below exist to make parallel work boring.

## The short version

1. Read `docs/README.md`, `docs/STATUS.md` and `docs/ROADMAP.md` before work.
2. Claim one task in `docs/TASKS.md`; name the files you expect to touch.
3. Branch from `electribeos`; never push to `main`.
4. Keep one logical change per branch and one branch per task.
5. Add or update the tests and documents the change requires.
6. Record evidence in `docs/STATUS.md`; do not claim more than the evidence.
7. Fetch, rebase, review, merge. Do not force-push a shared branch.

## Parallel start (2026-12-10)

The integration branch is `electribeos`; the code head before this
documentation pass was `ca6c9bf`. Fetch `origin/electribeos` for the current
head. P1.0a (sysex debug) and P1.2a (the Blackfin fallback) are claimed on
the local `dsp/bf523-fallback` branch and are not pushed. Three ready tasks
remain and
have disjoint primary files:

| Task | Branch | Primary files | Done when |
| --- | --- | --- | --- |
| P3.4 project container | `feat/p3.4-project` | `eos_project.*` (new), `eos_storage.*`, `eos_app_panel.c`, `test/test_project.c` | A project of patterns, scenes, songs and samples survives a power cycle and boots into the last project |
| P3.6 registry and MIDI map | `feat/p3.6-registry` | `eos_param.*`, `eos_ui.*`, `eos_panel_actions.c`, `test/test_param.c` | Every parameter has one record; pages, locks and CC/NRPN are generated from it |
| P3.3c song panel route test | `test/p3.3c-song-routes` | `test/test_app_routes.c`, `test/Makefile` | The panel callbacks load, save and erase a song through the RAM card |

Claim one row in `docs/TASKS.md` before the first edit. If a row needs a file
from another row, stop and split the interface; do not edit across rows.

### The merge loop

    git fetch origin
    git checkout -b <branch> origin/electribeos
    # claim in docs/TASKS.md, then edit
    make -C test clean test dsp sanitize syntax kernel_syntax
    git fetch origin && git rebase origin/electribeos
    git checkout electribeos
    git merge --ff-only <branch>
    git push origin electribeos
    git branch -d <branch>

If `origin/electribeos` moved, rebase and rerun the suite. Resolve a
`docs/TASKS.md` or `docs/STATUS.md` conflict by keeping the other agent's
row and adding your evidence; never force-push `electribeos`.

## Branch model

The repository currently has two unrelated histories:

- `main` is the legacy upstream line.
- `electribeos` is the integration line for this project.

GitHub refuses a pull request from `electribeos` to `main` with “no history in
common”. That is expected. Until a deliberate history bridge is approved:

- feature branch: `fix/<topic>`, `ui/<topic>`, `dsp/<topic>`, `docs/<topic>`;
- base branch: `electribeos`;
- pull request target: `electribeos`;
- `main`: read-only.

A history bridge is a separate decision with its own review. It is not
something a feature branch does on the way past.

### Snapshots

Before a broad documentation, cleanup or branch-deletion pass, create an
annotated tag at the current head and push it:

    git tag -a snapshot/<date> -m "Snapshot before <change>"
    git push origin snapshot/<date>

A snapshot is read-only. Do not move or delete it; it is the point to return
to if the pass goes wrong.

## Workstreams and file ownership

An agent may read anything. An agent may edit only the files its task claims.
If a task needs a file owned by another workstream, the interface is changed
in a small separate task first, or the two owners agree in the task entry.

| Workstream | Owns | Does not own |
| --- | --- | --- |
| Platform/boot | `cpu/src/kernel/`, bootloader, linker, startup, watchdog | DSP engine, UI design |
| DSP engine | `dsp/src/modules/electribeos/`, DSP cost measurements | CPU UI, storage |
| Shared ABI | `common/apps/electribeos/eos_proto.h`, `eos_pattern.h`, shared layout tests | Either side's private code |
| Sequencer/time | `common/apps/electribeos/eos_playhead.*`, `eos_seq.*`, locks, chains | UI drawing |
| CPU app/UI | `cpu/src/apps/electribeos/`, `docs/UI.md`, control routes | DSP algorithms |
| Storage/projects | `eos_storage*`, project and pattern file formats, recovery | UI screens |
| Samples | sample bank, arena, WAV import, sample manager model | DSP oscillator code |
| MIDI/USB | `svc_usb.*`, MIDI parser and map | sequencer timing |
| Tests | `test/` suites and fixtures | production behaviour |
| Docs/integration | `docs/`, `README.md`, `AGENTS.md`, `SKILLS.md`, status and roadmap | product code |

The shared ABI is the highest-risk boundary. A change there is one task, not
a side effect of a feature task. Both processors and the host tests must be
updated together, and `EOS_SHARED_VERSION` must move.

## Task states

Every task in `docs/TASKS.md` has one state:

| State | Meaning |
| --- | --- |
| `proposed` | Idea or defect; no owner, no promise. |
| `ready` | Acceptance criteria, files and dependencies are written. |
| `claimed` | One owner, one branch, one file set. |
| `review` | Pull request open; no new edits except review fixes. |
| `done` | Merged, evidence recorded, documents updated. |
| `blocked` | Cannot progress; the blocker and the next action are named. |

A task may not move to `claimed` without a `done when` line and a list of
expected files. “Improve the UI” is not a task. “Make the PERFORM grid show
live level meters and add a route test” is.

### Priorities

`docs/TASKS.md` carries a `P0`-to-`P3` priority relative to the test-use
milestone. Priority does not replace the roadmap order; it says what the first
usable build needs first. `docs/PROGRESS.md` is the owner-requested estimate;
it is not a status claim.

### Claim rules

- One active claim per agent per workstream.
- Write the claim before the first edit. A claim written after the work is a
  report, not a claim.
- A claim names the branch and the files.
- A claim older than three working days without a push is released after a
  comment in the task entry.
- Two agents must not claim overlapping files. Split the interface first.
- The integrator resolves a disputed claim; an agent does not resolve it by
  pushing over the other branch.

## Change protocol

### Before editing

1. `git fetch origin`.
2. `git status`; the tree must be clean or the changes must be yours.
3. Read the task and the authority document for the area.
4. Check the latest commits on `origin/electribeos` for a concurrent change.
5. Create a branch from `origin/electribeos`, not from a stale local branch.

### While editing

- Keep the change small enough to review in one sitting.
- Do not reformat unrelated code or rename unrelated symbols.
- Do not change a public interface and its callers in different commits on
  the same branch unless the build stays green at every commit.
- Do not edit generated files by hand.
- Do not “fix” a document by copying a number from another document. Link to
  the measurement or the status row.

### Before pushing

- Build and test the smallest target that proves the change, then the host
  suites if the change can affect them.
- If the change affects cost, measure it; do not quote an old number.
- If the change affects a control, update `ELECTRIBEOS-CONTROLS.md`.
- If the change affects a screen, update `docs/UI.md` and the screen test.
- If the change affects a shared struct, bump the ABI and update the layout
  test.
- Update `docs/STATUS.md` only with evidence you actually produced.
- Rebase on the latest `origin/electribeos`; resolve conflicts by preserving
  both intents, not by choosing a side blindly.

### Pull request

A pull request states:

- the task ID;
- the problem and the user-visible result;
- the files and interfaces touched;
- the commands run and their output summary;
- what is not verified;
- the documents updated.

A review checks four things, in this order:

1. Does it do what the task says, and only that?
2. Is the evidence real and reproducible?
3. Does it preserve the interfaces and the performance rules?
4. Are the documents true and linked, without duplicate claims?

An agent does not merge its own pull request unless the task explicitly allows
it. A docs-only change may be reviewed by a second agent or a human; it still
needs a review.

## Evidence protocol

`docs/STATUS.md` is the only place that says what is proven. It uses the
status words from `docs/README.md`.

- A host suite result is `BUILT-HOST`.
- A route reachable from the panel is `WIRED` only when the real callback
  calls it; a unit test of the route is still host evidence.
- `TARGET-VERIFIED` needs a hardware observation, a date and the method.
- An assumption is labelled “assumption”; it is not a measurement.
- A percentage is not evidence. Delete it or replace it with a status row.

When a number changes, update the one table that owns it. Do not update five
documents with five slightly different counts.

## Documentation protocol

Every document that is not a historical audit starts with:

```
Status: ...
Owner: ...
Last reviewed: YYYY-MM-DD
```

The documentation matrix:

| Change | Update |
| --- | --- |
| New or changed parameter | `ELECTRIBEOS-CONTROLS.md`, `usermanual.md` if user-facing, `docs/STATUS.md` if it is a capability |
| New or changed screen | `docs/UI.md`, `usermanual.md` mockup, screen test |
| New or changed control route | `ELECTRIBEOS-CONTROLS.md`, route test |
| Shared struct or file format | `ELECTRIBEOS.md`, layout/migration test, ABI version |
| Cost change | `ELECTRIBEOS.md` measurement table, `docs/STATUS.md` only if it changes a gate |
| Build or test command | `AGENTS.md`, `SKILLS.md` if it is a recipe |
| Roadmap order | `docs/ROADMAP.md`; not every status document |
| Completed task | `docs/TASKS.md`, `docs/STATUS.md`, roadmap phase |

A document with a stale count is a bug. A document that duplicates a fact and
then drifts is worse than no document.

## Handoff template

Use this in the task entry or pull request when handing work over:

```
Task:
State:
Branch:
Files changed:
What works:
Evidence (command and result):
What is not verified:
Known risks:
Next action:
Documents updated:
```

## Common failure modes

| Failure | Countermeasure |
| --- | --- |
| Two agents edit the same file | Claim files in `docs/TASKS.md`; split the interface first |
| A document says 98% while hardware is 0% | Status words, no percentages |
| A screen is a text list with no visual | `docs/UI.md` mandatory visual per workspace |
| A feature lands without a test | Task is not `done` without evidence |
| A test passes but the panel cannot reach the code | `WIRED` requires the real route |
| A cost number is copied from an old build | Re-measure or label it historical |
| A pull request targets `main` and fails | Target `electribeos`; `main` is unrelated |
| An agent “cleans up” another workstream | Stay inside the claimed files |
| A stale line number sends the next agent to the wrong code | Use symbols and file names, not line numbers |
| A feature is added before boot works | Roadmap phase gates; scope guard |

## Definition of done

A task is done only when:

- the acceptance criteria are met;
- the relevant tests pass, or the reason they cannot run is recorded;
- the cost or hardware claim is measured or labelled unverified;
- the documents in the matrix are updated;
- `docs/STATUS.md` says exactly what changed;
- the task is removed from `claimed` and marked `done`;
- no other workstream’s files were changed without a claim.
