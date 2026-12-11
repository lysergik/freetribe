# Markdown audit — 2026-12-09

Status: archived audit; not current status or order
Owner: integrator
Last reviewed: 2026-12-09

Scope: every tracked Markdown file at the repository root. No source file was
read for this audit. The purpose is to make the documents usable by several
agents working at once, and to give the UI a design contract instead of a
feature list.

Files read:

- `README.md`
- `AGENTS.md`
- `SKILLS.md`
- `ELECTRIBEOS.md`
- `ELECTRIBEOS-CONTROLS.md`
- `TODO.md`
- `usermanual.md`
- `suggestion.md`

## Verdict

The documents contain a great deal of real engineering and a coherent sound
engine story. They do not yet form a product or a working process.

Three problems dominate:

1. **There is no single source of truth.** Status, order, controls, UI and
   acceptance criteria are repeated in four or five places and have already
   drifted.
2. **The UI is a wishlist, not a design.** The manual describes 19 chapters
   and dozens of screens, but the screen is still used as a text console and
   several screens are placeholders. There is no interaction model, no focus
   model, no screen budget and no acceptance test for “pleasant to use”.
3. **There is no multi-agent contract.** No file ownership, no task states, no
   branch policy, no evidence rule. The repository has already accumulated
   several LLM iterations; without a contract, the next iteration will add a
   fourth version of the same status table.

The rest of this document records the evidence and the migration that is now
in `docs/README.md`, `docs/PRODUCT.md`, `docs/UI.md`, `docs/WORKFLOW.md`,
`docs/STATUS.md`, `docs/ROADMAP.md` and `docs/TASKS.md`.

## Findings

### F1. Status is duplicated and already contradictory

| Claim | Where | Contradiction |
| --- | --- | --- |
| 1508 host checks | `README.md`, `AGENTS.md`, `ELECTRIBEOS.md` | Current branch count |
| 1447 host checks | `TODO.md` item 21 | Same suite, older count |
| 1116 host checks | `TODO.md` item 17 | Historical count presented as current |
| “Overall: about 98%” | `ELECTRIBEOS.md` progress table | Hardware bring-up is 0%; no percentage can be meaningful |
| “Display: Built” | `usermanual.md` status | Same manual says the graphics toolkit is missing and several screens are placeholders |
| “Verified today” | `README.md` status | The same section says nothing has booted |
| “Every command runs on every push” | `ELECTRIBEOS.md` tests | True for CI, but not evidence of hardware |

The counts are not the main problem; the duplication is. A number that lives
in five documents will be wrong in four of them within a week.

**Fix:** one status ledger (`docs/STATUS.md`) with status words and evidence.
Counts live in the owning test table or the ledger, not in prose.

### F2. The project claims more than it has observed

`ELECTRIBEOS.md` has a progress table that ends at “Overall: about 98%”, while
its own status section says the firmware has never run on an Electribe 2.
`usermanual.md` tags some chapters `WIRED` and some `TARGET`, but the status
table then says the display is built and the graphics toolkit is missing.

This is not a small wording issue. It changes what an agent believes it can
build on, and it changes what a reader believes the product is.

**Fix:** remove percentages. Use `SPEC`, `BUILT-HOST`, `WIRED`,
`TARGET-VERIFIED`, `BLOCKED`, `DEFERRED`. A host test is `BUILT-HOST`; a real
panel route is `WIRED`; only a board observation is `TARGET-VERIFIED`.

### F3. There is no product thesis, only a feature list

`README.md` says the workflow is “built around the knobs, not menus”.
`usermanual.md` describes a 19-chapter instrument with a system menu, MIDI
pages, USB pages, a sample manager and a project container. Both can be true,
but the documents never say which one wins when they conflict.

The manual is organised by feature area, not by what the player does. It does
not answer: what is the one-screen promise, what must be reachable in one
action, what is allowed to be a menu, and what is out of scope.

**Fix:** `docs/PRODUCT.md` states the promise, the pillars, the non-goals and
the acceptance scenarios. `docs/UI.md` turns the promise into workspaces and
flows.

### F4. The UI is a text console with mockups, not a screen-first instrument

Evidence:

- `usermanual.md` chapter 3 defines a shell, but the same chapter is mostly
  ASCII mockups of text rows.
- `TODO.md` item 21 says the shell is wired but “the pattern browser
  occupancy, the six utility pages' values and the sample header are
  placeholders”.
- `ELECTRIBEOS.md` status lists nine screen kinds and 91 screen checks, but
  the checks are hashes and labels; they do not prove the screen is useful.
- The old layer model has `PERFORM`, `PART`, `SEQ`, `PATTERN`, `SCENE`,
  `SAMPLE`, `SYSTEM` and `DIALOG`, plus pad modes. Nine states is too many to
  teach and too many places for a special case.
- The screen does not consistently show the relationship between things:
  playhead and step, waveform and loop, envelope and sound, part and meter.
  It shows text labels.

**Fix:** `docs/UI.md` defines four workspaces (`PERFORM`, `SEQUENCE`, `SOUND`,
`LIBRARY`) plus two overlays (`SCENE`, `SYSTEM`), a persistent status/title
row, a mandatory visual per workspace, an 11-label knob rail and a focus
model. It also defines UI acceptance, including “no placeholder data” and
“no serial-only result”.

### F5. There are four competing orders of work

The repository currently has:

- `TODO.md` P0 gates;
- `TODO.md` numbered items 1 to 22;
- `TODO.md` M1 to M24 product gaps;
- `TODO.md` R1 to R21 revamp register;
- `usermanual.md` first fix order;
- `README.md` release claims.

They overlap and disagree. For example, the manual’s first fix order starts
with `R1`, `R2`, `M1`, `M2`; `TODO.md` item 21 says the shell is already
wired; the P0 gates start with boot. An agent can justify almost any order by
choosing a different list.

**Fix:** `docs/ROADMAP.md` is the only order. `TODO.md` becomes the detailed
historical ledger and defect archive; its M/R numbers are referenced, not
redefined. `docs/TASKS.md` holds active claims.

### F6. The control documents disagree with each other

Examples:

- `ELECTRIBEOS-CONTROLS.md` says “every knob already points at the parameter
  its label names”; `usermanual.md` says only page 1 labels are the truth and
  pages 2 to 6 are edit pages named on screen.
- `usermanual.md` says scenes are 8; one sentence in the manual says the
  control map still says 16.
- The manual describes `PERFORM`, `PART`, `SEQ`, `PATTERN`, `SCENE`, `SAMPLE`,
  `SYSTEM` and `DIALOG`; the control map uses `PERFORMANCE`, `PART`,
  `SEQUENCER`, `PATTERN_SET`, `KEYBOARD`, `CHORD`, `MASTER_FX`, `IFX_ON`.
- `MAIN` and `INSERT` encoder input indices are explicitly unconfirmed.
- `CHORD` and `STEP_JUMP` are described as layer selectors in one place and
  as performance functions in another.

**Fix:** `ELECTRIBEOS-CONTROLS.md` remains the physical contract;
`docs/UI.md` owns the workspace names and the interaction. The manual links to
both and stops redefining them. The open encoder indices are listed as an open
decision, not hidden in prose.

### F7. The documents are too long and too duplicated for an agent

| Document | Lines | Problem |
| --- | ---: | --- |
| `usermanual.md` | 2044 | Product manual, target spec, status and gap register in one file |
| `TODO.md` | 892 | Release gates, engineering order, defect register, product register and revamp register in one file |
| `ELECTRIBEOS.md` | 740 | Architecture, measurement history, progress and status in one file |
| `suggestion.md` | 578 | Code audit with line references and implementation status at top level |
| `ELECTRIBEOS-CONTROLS.md` | 239 | Control map, layer narrative and design rationale |
| `README.md` | 185 | Product summary, build guide, status and documentation index |
| `SKILLS.md` | 120 | Recipes and test counts |
| `AGENTS.md` | 93 | Rules and commands |

A new agent has no obvious reading order. The manual and TODO are long enough
that an agent will skim and then act on the wrong section.

**Fix:** `docs/README.md` is the map; the authority table says which document
owns which fact. Long historical material stays where it is but is labelled
as history, not as current order.

### F8. Architecture prose has drifted into status prose

`ELECTRIBEOS.md` is strongest as an architecture and measurement document. It
also contains:

- “Overall: about 98%”;
- “Verified today” lists that mix host, CI and target;
- stale implementation statements (`eos_sync` pushing parameters, dead
  `eos_engine.c`, locks only on forward parts) that may no longer match the
  code;
- a long history of each optimisation that belongs in an engineering log, not
  in the current architecture.

This makes the document hard to trust as an architecture reference.

**Fix:** keep architecture and cost in `ELECTRIBEOS.md`; move status to
`docs/STATUS.md`; label historical measurement sessions as historical; prefer
symbols over line numbers; link to the audit archive for the code review.

### F9. There is no branch or PR policy, and the default branch cannot accept a PR

The repository has `main` and `electribeos` with no common ancestor. GitHub
rejects a PR from `electribeos` to `main` with “no history in common”. The
documents do not mention this. An agent following the usual “open a PR to the
default branch” convention will fail and may try to rewrite history to make
it work.

**Fix:** `docs/WORKFLOW.md` and `docs/README.md` state that `electribeos` is
the integration branch and PRs target `electribeos`; `main` is legacy until a
deliberate history bridge.

### F10. There is no multi-agent contract

`AGENTS.md` has code rules and test commands, but not:

- who owns which files;
- how a task is claimed;
- what a task state means;
- what evidence is required;
- how two agents avoid editing the same file;
- how a review decides “done”;
- how documents are updated when behaviour changes.

Without this, the repository’s history is a sequence of plausible local
changes, which is exactly how the current document drift happened.

**Fix:** `docs/WORKFLOW.md` and `docs/TASKS.md`.

### F11. Terminology is inconsistent

The same concepts appear under different names:

| Concept | Names in use |
| --- | --- |
| Performance workspace | `PERFORM`, `PERFORMANCE` |
| Sequencer workspace | `SEQ`, `SEQUENCER` |
| Part editor | `PART`, `SOUND` |
| Pattern browser | `PATTERN`, `PATTERN_SET`, `LIBRARY` |
| Scene count | 8, one stale 16 |
| Voice capacity | 32 slots, 32 voices, about 14 in budget |
| Screen shell | shell, visual shell, graphics toolkit, display |

An agent searching for “PART” or “SEQ” will find different contracts.

**Fix:** `docs/UI.md` fixes the workspace names. `docs/README.md` fixes the
status words. The manual and control map use the same names; a synonym is
introduced only with a definition.

### F12. The audit document is in the wrong place

`suggestion.md` is a code audit with line references and an implementation
status section. It is useful history, but at the repository root it reads like
a current design document and competes with `README.md`.

**Fix:** archived at `docs/audits/2026-12-09-code-audit.md`; root points to
the archive.

## What the new documentation set does

| Document | Job |
| --- | --- |
| `docs/README.md` | Entry point, authority table, status words, branch model, doc rules |
| `docs/PRODUCT.md` | Product thesis, pillars, target player, non-goals, success scenarios |
| `docs/UI.md` | Four workspaces, screen anatomy, focus, knob rail, visual language, workflows, UI acceptance |
| `docs/WORKFLOW.md` | Branch model, workstreams, task states, claims, evidence, review, handoff |
| `docs/STATUS.md` | The only evidence ledger; what is proven and what is not |
| `docs/ROADMAP.md` | The only order; phases, exit gates, release gates, scope guard |
| `docs/TASKS.md` | Active claims with owners, branches, files and done conditions |
| `docs/audits/` | Dated history, never rewritten to look current |
| `TODO.md` | Detailed engineering ledger and defect archive |
| `usermanual.md` | Player-facing target manual; tags, not status authority |
| `ELECTRIBEOS-CONTROLS.md` | Physical control contract |
| `ELECTRIBEOS.md` | Architecture, memory, formats and cost |

## Migration plan

1. **Land the new documents and the root index.** No code change.
2. **Reconcile the root documents.** Fix the stale counts, the 98% claim, the
   scene count, the voice wording and the workspace names. Add front matter
   and links.
3. **Archive `suggestion.md`.** Keep its history; link it from the audit index.
4. **Make `TODO.md` subordinate.** Add a header that says the order is
   `docs/ROADMAP.md` and the active board is `docs/TASKS.md`. Do not delete
   the detailed engineering notes.
5. **Make `usermanual.md` subordinate for status.** Keep the manual; add the
   authority note and the UI link. Do not duplicate the gap register as a
   second roadmap.
6. **Add a documentation check** in a later task: broken relative links, a
   banned percentage-complete phrase, duplicate status counts, and a stale
   “last reviewed” date. This is a task, not a code change in this audit.
7. **Review the UI document with a second agent** before the next screen
   implementation. The UI is the part that needs a product decision, not just
   a code decision.

## What this audit deliberately does not do

- It does not read or change source code.
- It does not decide the final screen pixel layout; `docs/UI.md` sets the
  contract and the acceptance, and a renderer test will settle the pixels.
- It does not claim the new UI is built. It is `SPEC`.
- It does not resolve the `main`/`electribeos` history. It documents the
  current integration model so agents stop failing against `main`.
- It does not preserve every old document unchanged. The old documents stay
  as history, but they stop being the authority for status and order.
