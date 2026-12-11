# Working in this repository

Status: active operating rules
Owner: integrator
Last reviewed: 2026-12-11

ElectribeOS is a clean-room replacement OS for the Korg Electribe 2, in two
halves that ship as one image: an ARM AM1802 runs the kernel, the UI and the
samples, and a Blackfin runs the DSP, which owns the audio clock.

- `README.md` what this is and where to start
- `docs/README.md` the documentation map and the authority for each fact
- `docs/STATUS.md` what is proven, host-only or unverified
- `docs/ROADMAP.md` the only order of work
- `docs/PROGRESS.md` the owner-requested planning estimate (non-authoritative)
- `docs/TASKS.md` active claims and file ownership
- `docs/WORKFLOW.md` branch, review, evidence and conflict rules
- `docs/UI.md` the screen-first interaction design
- `docs/DSP.md` the Blackfin boot path, the local-only stock BF523 loader and the fallback image
- `docs/DEBUG.md` the sysex debug channel and why USB is not the first path
- `docs/BRINGUP.md` the single board session that closes the blocked P1 tasks
- `docs/EMULATOR.md` the Unicorn ARM kernel emulator, its build and its limits
- `ELECTRIBEOS.md` how it works, and what a block costs
- `ELECTRIBEOS-CONTROLS.md` every control on the panel and what it does
- `usermanual.md` the player-facing target manual
- `TODO.md` the detailed historical engineering ledger

This file is for whoever, or whatever, is changing the code.

## Current integration state (2026-12-11)

`electribeos` is the integration branch. Fetch `origin/electribeos` for the
current head and branch from it, not from a stale local branch. There are no
active claims and no `ready` task: P3.3c, P3.4 (with P3.4a to P3.4d), P3.6 and
P4.2a to P4.2c (MIDI router, task bridge and service init) are done. The
BF523 DSP, the stock and `attenuate` fallback images, the sysex debug channel
and the DSP parser reset are integrated from the `dsp/bf523-fallback` line;
the remaining P1.1/P1.2 work is target observation. The next work is the
hardware gates in `docs/ROADMAP.md` and the blocked tasks in `docs/TASKS.md`.

The authoritative host and sanitizer counts are in `docs/STATUS.md`; do not
copy them here. Target verification is still 0.

If a new task needs a file owned by another task, split the interface into a
small separate task first. Two agents must not edit the same file.

## Before you start

1. Read `docs/README.md`, `docs/STATUS.md` and `docs/ROADMAP.md`.
2. Claim one task in `docs/TASKS.md`; name the files you expect to touch.
3. Check `git fetch origin` and the latest `origin/electribeos` commits.
4. Work on a feature branch from `electribeos`; pull requests target
   `electribeos`. `main` is unrelated legacy history and cannot accept a PR
   from this line.
5. Do not edit a file owned by another active claim. Split the interface first.
6. Before a broad documentation, cleanup or branch-deletion pass, tag and
   push `snapshot/<date>`.
7. Before merging: `git fetch origin && git rebase origin/electribeos`, run
   `make -C test clean test dsp sanitize syntax kernel_syntax docs`, then
   `git checkout electribeos && git merge --ff-only <branch>`,
   `git push origin electribeos`, and delete the feature branch.

Status words are `SPEC`, `BUILT-HOST`, `WIRED`, `TARGET-VERIFIED`, `BLOCKED`
and `DEFERRED`. A host test is `BUILT-HOST`; it is not hardware evidence.
No document may use a percentage-complete claim; the single exception is
`docs/PROGRESS.md`, the owner-requested non-authoritative planning estimate.

## Build and test

    ./build.sh doctor      # what is installed, what is missing
    ./build.sh host        # host suites: no cross toolchain needed
    ./build.sh firmware    # both cross compilations (ARM kernel, Blackfin DSP)
    ./build.sh --install   # apt packages and the Blackfin toolchain first

The host suites are the fast loop and they need nothing but a C compiler.
They cover the engine's logic, the kernel queue, the file formats and the
screen shell, plus the rendered DSP output, ASan and UBSan builds, and a
syntax-only pass over the target sources. Run them before you believe
anything:

    make -C test            # host logic suite
    make -C test dsp        # rendered DSP suite
    make -C test sanitize   # all host suites under ASan and UBSan
    make -C test syntax     # the target sources, compiled for warnings only
    make -C test kernel_syntax  # kernel sources against stubs built from the real config
    make -C test docs       # Markdown links and merge markers

`./build.sh host` runs the first of those. The C++ SD-card bootloader host
loader is separate and needs `librtmidi-dev`:

    make -C tools
    make -C tools test

On a machine with both toolchains, `./build.sh firmware` configures with
`cmake --preset electribeos-debug` and builds the `electribeos-kernel` preset
(targets `kernel`, `dsp` and `bootloader`).

The ARM kernel also builds for the Unicorn emulator in `tools/emulator/`:

    python3 -m pip install -r tools/emulator/requirements.txt
    cmake --preset electribeos-emulator
    cmake --build --preset electribeos-emulator
    python3 tools/emulator/eos_emu.py

The emulator does not model the Blackfin, the codec, the SD card or the real
panel MCU. Its output is host evidence, never target verification.

## The rules that are not style

- **No FPU on the DSP.** Every float is library code there. Floats are fine
  in the algorithms, but the arithmetic has to earn its place: an increment
  per sample is fine, a `powf` per sample is not, and anything per voice per
  sample is measured before it lands.
- **Never allocate on the render path.** `_render` and everything below it
  runs on a buffer clock; no `malloc`, no `printf`, no file access.
- **The shared block is an ABI between two compilers.** `eos_proto.h` and
  `eos_pattern.h` describe memory both processors map at fixed addresses
  (`EOS_SHARED_DSP_BASE`, sample arena at `0x01000000`). Changing a struct
  means checking both sides and bumping the version field.
- **Parameters are cached on write, not read on a timer.** `g_part[].c_*`
  exists because reading them in the voice loop was a fifth of the block.
  Anything cached must be refreshed wherever parameters are written.
- **Locks are frame exact.** A lock lands on the frame of its step through
  the playhead, not at the next control period.
- **Tests come with the feature.** The host suites are the only automated
  verification this project has; the target has never run this code.
- **Tabs, C99, `-Wall -Wextra -Werror`.** New files go in the directory whose
  README-adjacent role they match; do not add dependencies for convenience.

## Where things live

| path | what |
| --- | --- |
| `dsp/src/modules/electribeos/` | the DSP engine: render core, module API, clock, voices, oscillators, parameters, control rate tables, effects |
| `common/apps/electribeos/eos_*.c` | shared logic: patterns, playhead, live ring, effects, samples, mod matrix |
| `common/apps/electribeos/eos_proto.h` | the shared block ABI, parameters, limits |
| `cpu/src/apps/electribeos/` | the ARM side: UI, storage, sample loading |
| `test/test_*.c` | host suites; `bench_dsp.c`, `icount.c` and `icount_report.py` are the cost tools |
| `tools/emulator/` | Unicorn-based ARM kernel emulator and its usage notes |
| `cmake/` | toolchain files and the link scripts |

## Measuring instead of guessing

Instruction counts are reproducible on this machine and wall time is not, so
quote instructions and say which measurement a number came from:

    make -C test bench_dsp
    BENCH_VOICES=32 ./test/bench_dsp            # CPU and wall time, 2000 blocks
    make -C test bench_pcs icount
    BENCH_MARK=1 BENCH_VOICES=32 ./test/icount ./test/bench_pcs > /tmp/pcs.txt
    python3 test/icount_report.py bench_pcs /tmp/pcs.txt --top 10

Single stepping runs at about 75k instructions a second, so 32 voices takes
twenty five seconds. `ELECTRIBEOS.md` has the current table and the budget
model, including the part where the budget is two assumptions.

## Documentation is part of the change

| Change | Update |
| --- | --- |
| New or changed parameter | `ELECTRIBEOS-CONTROLS.md`; `usermanual.md` if user-facing |
| New or changed screen | `docs/UI.md`, the manual mockup, the screen test |
| Shared struct or file format | `ELECTRIBEOS.md`, layout or migration test, ABI version |
| Cost change | the measurement table in `ELECTRIBEOS.md` |
| Capability or verification | `docs/STATUS.md` |
| Priority or test-use milestone | `docs/TASKS.md`, `docs/PROGRESS.md` |
| Task completed or handed over | `docs/TASKS.md` |
| Order changed | `docs/ROADMAP.md` |

Do not copy a status fact into a second document. Link to the authority in
`docs/README.md`. A stale count or a contradiction is a bug.

## Before saying it works

1. `make -C test clean test dsp sanitize syntax kernel_syntax docs` and read the output.
2. If it changed cost or behaviour, re-measure and update the table in
   `ELECTRIBEOS.md`; if it changed a control, update `ELECTRIBEOS-CONTROLS.md`;
   if it changed a screen, update `docs/UI.md`.
3. Update `docs/STATUS.md` with the evidence you actually produced.
4. Say plainly what was not verified. The firmware links here, but has never
   been flashed or run, the Dockerfile has never been built, no SD card has
   been touched, and the two 400 MHz and one instruction per cycle figures are
   assumptions. Do not let a green host suite imply more than it does.
