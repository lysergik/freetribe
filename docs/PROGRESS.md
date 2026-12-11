# Progress estimate

Status: planning estimate (non-authoritative)
Owner: integrator
Last reviewed: 2026-12-11
Requested by: the project owner on 2026-12-10

This is the only document that uses percentages. It exists because the owner
asked for one view of what remains. It is a planning estimate, not a
completion claim, and it never overrides `docs/STATUS.md`. The status words
(`SPEC`, `BUILT-HOST`, `WIRED`, `TARGET-VERIFIED`, `BLOCKED`, `DEFERRED`)
remain the authority.

## Two axes, not one number

A single percentage hides the only distinction that matters here: the code is
host-tested, but **nothing has run on an Electribe 2**. The chart therefore
reports implementation and target evidence separately.

| Area | Weight | Host implementation | Target evidence | Basis |
| --- | ---: | ---: | ---: | --- |
| DSP engine and audio | 16% | 91% | 0% | 220 render checks, including the per-part master send; insert catalog, B/C controls, master controls and tempo sync; BF523 cross-build; no target run |
| Sequencing and playhead | 12% | 95% | 0% | 128 steps, locks, chains; publisher/playhead test |
| Pattern and file formats | 10% | 95% | 0% | CRC, round trip, semantic validation |
| Storage and recovery | 8% | 90% | 0% | mount dialogs, backups, atomic order; no card |
| Sample pipeline and manager | 12% | 90% | 0% | arena, bank, WAV, list, detail, waveform, trim |
| UI shell and screens | 14% | 85% | 0% | ten screens, hashes, live wiring; no LCD |
| Panel and controls | 10% | 90% | 0% | every route host-tested; no panel |
| Boot and DSP handshake | 8% | 70% | 0% | host policy, sysex debug and both DSP images; no target log or ready observation |
| Songs, projects, system menu | 5% | 82% | 0% | song model, tick, file, card, recovery, LIBRARY list and editor; project container, COLLECT, boot load with a late-mount retry and the SYSTEM PROJECT page; the song and project screens draw live state |
| MIDI and USB | 3% | 40% | 0% | registry, CC/NRPN map, program change, clock input and output timing, the external clock and transport bridge, the SYSTEM MIDI clock source and send switches, and the TRS task with sysex drain; no learn, settings persistence, USB or target run |
| Docs and workflow | 2% | 90% | — | this pass |
| **Weighted** | **100%** | **~87%** | **0%** | |

## The chart

    Host implementation   [#################---]  87%
    Target verification   [--------------------]   0%
    Test-use readiness    [#########-----------]  45%

The test-use readiness blends the two axes: the test-use scope (`P0` and `P1`
in `docs/TASKS.md`) is about 90% implemented on the host, but the hardware
gates are 0%, so a 50/50 blend is about 45%. It will move only when a board
runs the code. The blend is a planning convention, not a measurement.

## What remains to test use

| Priority | Work | State |
| --- | --- | --- |
| `P0` | P1.1 boot log, P1.2 DSP handshake, P1.3 audio clock | host-tested; sysex debug and both DSP images built; P1.3 profile request in; one board session in `docs/BRINGUP.md`; blocked on a board |
| `P1` | P1.4 pattern playback, P1.5 panel input, P1.6 card round trip, P1.7 WAV round trip | host-tested, blocked on a board |
| `P2` | P3.3b and P3.3c songs and chain | done on the host; no card or LCD |
| `P3` | Phase 4 and 5 | later |

## How to update

Recompute an area only when its evidence changes; name the test or the
hardware observation that moved it. Do not copy these numbers into another
document. If the owner no longer wants a percentage view, delete this file and
remove the links to it in `docs/README.md` and `README.md`.
