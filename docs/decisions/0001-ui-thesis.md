# 0001 — The screen is the instrument, not a menu

Status: accepted
Date: 2026-12-09
Owner: UI workstream

## Context

The existing UI grew as a sequence of local additions: a text screen, then a
visual shell, then overlays, then more screens. It has nine screen kinds and
several placeholders. The screen is mostly used to print labels, while the
serial console still receives results that belong on the panel.

The hardware is a 128 by 64 monochrome LCD, 11 knobs, 5 encoders, 16 pads and
4 bars. It is a performance instrument, not a desktop application.

## Decision

1. The UI has four workspaces: `PERFORM`, `SEQUENCE`, `SOUND`, `LIBRARY`.
2. `SCENE` and `SYSTEM` are overlays, not workspaces.
3. Every workspace has a mandatory visual: part grid, step grid, parameter
   graph or waveform.
4. Every screen has the same anatomy: status row, title, body, 11-label knob
   rail, footer.
5. One focus, one edit target. `EXIT` always backs out one level.
6. A screen with placeholder data is not a shipping screen.
7. No result is reported only on the serial console.

## Consequences

- The old layer model is collapsed; the control map must use the new names.
- The UI needs a frame contract and reference bitmaps before more screens are
  added.
- The manual's chapter 3 becomes a target mockup, not a second authority.
- `docs/UI.md` owns the interaction; `ELECTRIBEOS-CONTROLS.md` owns the
  physical controls.

## Rejected alternatives

- Keep adding screens per command: it multiplies states and hides the
  relationships the screen is good at showing.
- Make the screen a pure text console: it wastes the pixel surface and makes
  performance feedback slow.
- A colour or animated UI: the hardware is monochrome and the frame budget is
  already a release gate.
