# 0002 — One authority per fact

Status: accepted
Date: 2026-12-09
Owner: integrator

## Context

Status, order, controls and UI were repeated across the README, the
architecture document, the manual, the control map, TODO and a code audit.
The copies had already drifted: 1508 versus 1447 checks, 98% complete versus
no hardware boot, 8 versus 16 scenes, and two different names for the same
workspace.

## Decision

1. Each fact has one authority, listed in `docs/README.md`.
2. Other documents link to the authority; they do not copy the fact.
3. Status uses the six words in `docs/README.md`; no percentage complete.
4. `docs/ROADMAP.md` owns order; `docs/TASKS.md` owns active claims;
   `docs/STATUS.md` owns evidence.
5. `TODO.md` is a detailed historical ledger, not the order.
6. `usermanual.md` is target behaviour, not status.
7. An audit is dated and archived; it is not edited to look current.

## Consequences

- A change that alters a fact updates the authority and the links in the same
  change.
- A contradiction is a documentation bug and is fixed immediately.
- A new document must justify why the fact does not already have a home.

## Rejected alternatives

- A single giant document: it would be 5,000 lines and every agent would edit
  the same file.
- A wiki outside the repository: it would drift from the code and the tests.
- Generated documentation only: the design rationale and acceptance criteria
  are not derivable from the code.
