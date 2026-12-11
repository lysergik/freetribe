# Roadmap

Status: active order
Owner: integrator
Last reviewed: 2026-12-11

This is the only order work is done in. `TODO.md` holds detailed engineering
notes and historical item numbers; it does not set the order. `docs/TASKS.md`
holds the active claims.

## The one rule

No feature work lands before the previous phase’s exit gate is met. A green
host suite does not open the next phase; the gate names the evidence.

Host-only work that needs no board may land ahead of a hardware gate; it does
not satisfy the gate or change a target claim.

## Current position (2026-12-11)

Host-side, P2.1 to P2.8, P3.1, P3.2, P3.3, P3.4, P3.5, P3.6, P3.7, P3.7a,
P4.2a and P4.2b are done and merged into `electribeos`: the UI frame, PERFORM,
SEQUENCE, SOUND, LIBRARY, the scene overlay, the feedback audit, the sample
manager, the pattern lifecycle, the project container, the performance
controls, the parameter registry, the live SONG and SYSTEM screens, the
transport-free MIDI input router and its task/app bridge. The test-use priorities are in `docs/TASKS.md`; the
owner's planning estimate is in `docs/PROGRESS.md`.

Phase 1 is not done: no board has run the firmware. P1.1, P1.2 and P1.4 to
P1.7 are blocked on hardware, and P1.3 (the audio clock and cost measurement)
has its profile request in but needs a target. The sysex debug channel
(P1.0a), the BF523 primary DSP and the `attenuate` fallback are built, so
P1.1 and P1.2 now wait only on the board; the evidence procedure is `docs/BRINGUP.md`. B1, the SysEx RAM
bootloader and host loader, is built and host-tested on the `bootloader` branch;
it is not merged and has no target run. P3.2 (pattern lifecycle), P3.3a
(song model and file), P3.3b1 (song card path), P3.3b2a (song recovery and
erase), P3.3b2b (LIBRARY song list and editor), P3.3c (song panel route test),
P3.4 (project container), P3.5 (performance controls), P3.6 (parameter
registry and MIDI map), P3.7 (live SONG and SYSTEM screens) and P3.7a
(project page slot match) are done on the host. S6, the project-recovery host
slice of P5.1, S7, the MIDI program-change host slice of P4.2, S8, the
first-run factory-project host slice of P5.4, S9, the MIDI clock input host
slice of P4.2, S10, the MIDI clock output host slice of P4.2, S11, the
clock source and live transport host slice of P4.2, S12, the per-part
master-send host slice of P4.3, and S17, the clock setting and send host
slice of P4.2, are also done; P5.1, P5.4 and the rest of P4.2 (the target
MIDI port, settings persistence and the full MIDI page) remain blocked on
hardware. The next target work is the hardware gates in
Phase 1; host-only slices may continue ahead of them.

## Phase 0 — Truth and control

**Goal:** make the repository safe for several agents to work in at once.

Exit gate:

- `docs/README.md`, `docs/STATUS.md`, `docs/ROADMAP.md`, `docs/TASKS.md` and
  `docs/WORKFLOW.md` exist and agree.
- `main` is documented as unrelated legacy; `electribeos` is the integration
  branch.
- No document claims a percentage complete or a hardware capability that has
  not been observed.
- The control map, manual and UI document agree on scene count, voice budget,
  encoder roles and workspace names.
- A new agent can choose a task from `docs/TASKS.md` without reading the whole
  repository.

## Phase 1 — Boot and sound

**Goal:** the instrument starts, the DSP is alive, a pattern plays, and a
note can be heard on the actual board.

Order:

Before P1.1, the sysex debug channel (P1.0a) is wired: the semihosting log
only works under a debugger, so the first board run captures the TRS sysex
lines.

1. **P1.1 Boot log.** Sysex log over TRS from the kernel, the startup task,
   the panel task and the DSP task. Prove the scheduler starts and the startup
   task deletes itself.
2. **P1.2 DSP handshake.** Loader result, ENA wait, `SYSTEM_READY`, version
   check and a bounded retry. A failure is a panel state, not a false ready.
   The primary and `attenuate` images are built; only the board run remains.
3. **P1.3 Audio clock.** The DSP produces a block at 48 kHz; measure the
   real clock and the real cycle cost. Replace the 400 MHz and one-IPC
   assumptions or mark them unresolved.
4. **P1.4 Pattern playback.** CPU publishes a pattern; DSP playhead walks it;
   PLAY and STOP work from the panel.
5. **P1.5 Panel input.** Pads, buttons, knobs and encoders reach the real
   callbacks; a note plays from a pad; the panel does not block the audio.
6. **P1.6 Card round trip.** Save, load and power cycle one pattern on the
   SD card. A failed save leaves the old pattern readable.
7. **P1.7 WAV round trip.** Import one WAV, assign it, play it, reboot and
   play it again.

Exit gate: a cold boot reaches a playable pattern, a pad sounds, a pattern
survives a power cycle, and a WAV plays. Every failure is visible on the
panel or the sysex log.

## Phase 2 — Playable core

**Goal:** the screen and the controls make the instrument playable without a
manual.

Order:

1. **P2.1 UI frame contract.** The status row, title, body, knob rail and
   footer from `docs/UI.md`; every workspace has a reference bitmap.
2. **P2.2 PERFORM.** Live 4 by 4 part grid, meters, selected part, mute and
   solo feedback; pad selection and `KEYBOARD`.
3. **P2.3 SEQUENCE.** Step grid, playhead, focus, inline detail, live record,
   locks, fill, slide and tie.
4. **P2.4 SOUND.** Six pages, eight cells, graph, knob rail, encoder jumps;
   every parameter has one home.
5. **P2.5 LIBRARY patterns.** Occupancy, load, save, dirty mark, error
   dialogs and a safe load.
6. **P2.6 Scene overlay.** Mute, solo, trim, scene select and fade while the
   transport runs.
7. **P2.7 Feedback audit.** No serial-only result; every failure has a
   dialog; no placeholder data in a shipping screen.

Exit gate: the four workflows in `docs/UI.md` pass as host flow tests, then
on hardware; a new player can make a beat, record a melody, shape a sound and
move a scene without a menu dive.

## Phase 3 — Library and performance

**Goal:** the instrument holds a set, not one pattern.

Order:

1. **P3.1 Sample manager.** List, waveform, start/end/loop, root, tune,
   assign, audition, import, missing sample handling. The arena and
   registry bounds are already host-tested (`docs/TASKS.md`, S1); this task
   is the manager surface above them.
2. **P3.2 Pattern lifecycle.** Save as, temporary save, reload, clear,
   initialise, rename, copy and paste; dirty and recovery rules.
3. **P3.3a Song model and file.** Entries with repeats, transpose, scene and
   bars; bar-clock playback and the song file. Done on the host.
4. **P3.3b Song editor and card path.** LIBRARY songs list, entry editor and
   `SONG_nnn` save/load; chain ownership moves out of the pattern.
5. **P3.4 Project container.** Project file, slots, settings, boot load and
   `COLLECT`.
6. **P3.5 Performance controls.** Touch strip, chord, gate arp, fill, slide,
   scene morph and control-all.
7. **P3.6 Parameter registry and MIDI map.** One record per parameter; pages,
   locks and CC/NRPN generated from it.

Exit gate: a project with patterns, scenes, songs and samples survives a
power cycle, and a controller can change a parameter and load a pattern.

## Phase 4 — Connectivity and depth

**Goal:** the instrument works with the rest of a setup.

1. USB MIDI and mass storage mode.
2. MIDI clock, program change and learn. The clock source, clock send and
   program change are host-tested; the target port, persistence, learn and
   the full MIDI page remain.
3. Effect routing and per-part sends. The per-part send, the insert
   catalog, the insert B/C controls, the master A/B/C controls and tempo
   sync are done on the host; `MFX SEND` semantics remain.
4. Oscillator, filter, LFO and matrix completeness.
5. Voice modes and the measured voice cap.
6. Diagnostics: boot log, panic screen, watchdog, self test.

Exit gate: the P0 release gates in `TODO.md` are met, with hardware evidence.

## Phase 5 — Hardening and release

1. Recovery from interrupted install, save and card pull.
2. Cold-boot stress, one-hour playback, memory high-water marks.
3. Cost table at the shipping voice cap, measured on target.
4. Factory project and first-run experience.
5. Documentation freeze: status, manual, controls, UI and architecture agree.

## Release gates

These are the only release gates. They replace scattered “done” claims.

| Gate | Evidence |
| --- | --- |
| G1 Boot | Cold boot to a playable pattern, 100 times, failures logged |
| G2 DSP | `SYSTEM_READY` observed; version matches; no false ready |
| G3 Audio | 48 kHz, no dropout, measured clock and cycle cost |
| G4 Pattern | A pattern plays from the panel and survives a power cycle |
| G5 Card | Save, load, erase and recovery on a real SD card |
| G6 Sample | WAV imports, plays, survives reboot and a missing file is visible |
| G7 Panel | Every control in the control map reaches its route |
| G8 MIDI | Note, CC and program change from a controller |
| G9 Performance | A song/chain plays through; scene changes do not glitch |
| G10 UI | The four workflows in `docs/UI.md` pass on hardware |
| G11 Stability | One hour at the shipping voice cap, no dropout |
| G12 Recovery | Card pull and power cut leave the last good project loadable |

## Scope guard

Until G1 to G6 pass, do not add:

- a 32-voice shipping claim;
- unison, supersaw, sample streaming or a plugin host;
- new effects before the current insert and master effects are correct;
- a colour UI, cloud, undo history or more than 250 patterns, 32 songs and 64
  sample slots;
- a new screen that is not in `docs/UI.md`.

## Relationship to the old registers

`TODO.md` contains historical `M` and `R` numbers and detailed acceptance
notes. They remain useful as a defect and design archive. They are not the
order and must not be redefined here. When a task is promoted, it gets a
`docs/TASKS.md` entry and a phase above; the old number is referenced, not
copied.
