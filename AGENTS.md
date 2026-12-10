# Working in this repository

ElectribeOS is a clean-room replacement OS for the Korg Electribe 2, in two
halves that ship as one image: an ARM AM1802 runs the kernel, the UI and the
samples, and a Blackfin runs the DSP, which owns the audio clock.

- `README.md` what this is and what state it is in
- `ELECTRIBEOS.md` how it works, and what a block costs
- `ELECTRIBEOS-CONTROLS.md` every control on the panel and what it does
- `usermanual.md` the product manual and the design contract for the UI
- `TODO.md` what is next, in the order it should be done

This file is for whoever, or whatever, is changing the code.

## Build and test

    ./build.sh doctor      # what is installed, what is missing
    ./build.sh host        # host suites: no cross toolchain needed
    ./build.sh firmware    # both cross compilations (ARM kernel, Blackfin DSP)
    ./build.sh --install   # apt packages and the Blackfin toolchain first

The host suites are the fast loop and they need nothing but a C compiler:
1508 checks over the engine's logic, the kernel queue, the file formats and the screen shell,
and 188 over what it renders, plus ASan and UBSan builds, plus a syntax-only
pass over the target sources. Run them before you believe anything:

    make -C test            # 1508 checks
    make -C test dsp        # 188 render checks
    make -C test sanitize   # all three suites under ASan and UBSan
    make -C test syntax     # the target sources, compiled for warnings only
    make -C test kernel_syntax  # kernel sources against stubs built from the real config

`./build.sh host` runs the first of those. On a machine with both toolchains,
`./build.sh firmware` configures with `cmake --preset electribeos-debug` and
builds the `electribeos-kernel` preset (targets `kernel` and `dsp`).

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

## Before saying it works

1. `make -C test clean test dsp sanitize syntax` and read the counts.
2. If it changed cost or behaviour, re-measure and update the table in
   `ELECTRIBEOS.md`; if it changed a control, update `ELECTRIBEOS-CONTROLS.md`.
3. Say plainly what was not verified. The firmware links here, but has never
   been flashed or run, the Dockerfile has never been built, no SD card has
   been touched, and the two 400 MHz and one instruction per cycle figures are
   assumptions. Do not let a green host suite imply more than it does.
