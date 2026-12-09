# Recipes

Procedures that come up often enough to be worth writing down once. Each one
ends with the check that says it worked.

## Run everything that can run here

    make -C test clean test dsp sanitize syntax

1180 host checks, 168 render checks, all again under ASan and UBSan, then the
target sources compiled for warnings only. `./build.sh host` runs the first;
the cross compilations need `./build.sh --install` first.

## Add or change a parameter

1. `common/apps/electribeos/eos_proto.h`: the enum, and the default in
   `eos_param.c`'s table.
2. `dsp/src/modules/electribeos/eos_dsp_params.c`: if the voice loop needs
   it, add a `c_` field to `t_part` in `eos_dsp.h` and read it in
   `_cache_part`; read the cached field in `electribeos.c`, never `_param`
   per sample.
3. `eos_dsp_update_coefficients` in the same file if it changes filter or
   amp coefficients.
4. `cpu/src/apps/electribeos/`: the knob, page and label.
5. A default and range check in the host suite, and `test/test_dsp.c` for
   what it does to the audio.
6. `ELECTRIBEOS-CONTROLS.md`, and `ELECTRIBEOS.md` if it has a cost.

Check: `make -C test clean test dsp`, and a fresh block should sound the same
as before at the default value.

## Add a filter model

The models share one state variable core in `_filter` (`eos_dsp_filter.h`),
selected by `EOS_P_FILTER_TYPE`:

1. enum in `eos_proto.h`, a name in the UI's list.
2. `_filter`'s switch: the output tap for the model. Inside the core the
   coefficients come from `eos_dsp_apply_cutoff` (`eos_dsp_params.c`),
   which reads the control rate tables in `eos_dsp_tables.c`.
3. If the model needs more state, add it to `t_voice` (`eos_dsp.h`) and
   reset it in `eos_dsp_voice_start` (`eos_dsp_voice.c`).
4. `test/test_dsp.c`: a render test that pins the model's character (centre
   frequency, resonance peak, or that it stays finite at full resonance).

Check: the instability test in `test_dsp.c` sweeps every filter type at full
resonance; it must stay finite. A nonlinearity in a filter tap runs per voice
per sample, which is where the ladder's `tanhf` cost 500 thousand instructions
a block: it is now `eos_ladder_sat`, an odd polynomial fitted to tanh with a
checked error bound. Fit and measure rather than reaching for a library call,
and measure per sample code before adding it.

## Regenerate a fitted curve

`common/apps/electribeos/eos_sat.c` is generated maths: tanh on 0..2.5 as an
odd polynomial. Do not edit a coefficient by hand.

    python3 test/fit_ladder_sat.py        # prints the coefficients and the C

Paste the body into `eos_sat.c`, run `make -C test dsp`, and commit the script
run and the source together. `test_dsp.c` pins the curve to
`EOS_SAT_BOUND` and checks it is odd, rising and clamped, so a hand edit or a
stale fit fails the suite rather than changing the sound quietly.

## Add an effect

`common/apps/electribeos/eos_fx_engine.c` holds both insert and master
effects behind one process function.

1. enum in `eos_proto.h`, defaults in the engine.
2. A state struct in the effect's slot table, reset on type change.
3. `_process` case, using the three knobs as normalised values.
4. Name in the UI's effect list; `ELECTRIBEOS-CONTROLS.md`.
5. `test/test_engine.c`: dry/wet at 0 and 1, and that the tail decays.

Check: the bench's per-part insert FX are on, so a new effect's cost shows up
in `bench_dsp` immediately.

## Measure a change

Instruction count first, because it nearly reproduces (0.01% between runs):

    make -C test bench_pcs icount
    BENCH_MARK=1 BENCH_VOICES=32 ./test/icount ./test/bench_pcs > /tmp/pcs.txt
    python3 test/icount_report.py bench_pcs /tmp/pcs.txt --top 10

Then time, because the instruction count is not the whole story (a `powf`
costs far more than its instructions):

    BENCH_VOICES=32 BENCH_BLOCKS=6000 ./test/bench_dsp

The default patch is the friendly one. `BENCH_FILTER` takes any of the seven
models (`lp hp bp notch ladder acid comb`) and `BENCH_SAMPLE=1` puts the
sampler on oscillator 1, which is worth a quarter of a block on its own; the
ladder is worth another quarter. Measure the variant a patch would actually
use, and the ladder and sampler one if the change touches either.

Compare two builds by building both and alternating runs, pinned to a core,
comparing process CPU time (`cpu_ns_block`), not elapsed: `ELECTRIBEOS.md`
has the method and the intervals that came out of it. Report an interval, or
say the difference was not measurable.

## Change the shared block

`eos_proto.h` and `eos_pattern.h` are read by the ARM kernel, the Blackfin
module and the host tests. When a struct changes:

1. Bump the version the DSP checks at start-up.
2. Update `test/test_proto.c`, which pins sizes and offsets.
3. Both sides build from the same headers; a mismatch is silent corruption.
4. `ELECTRIBEOS.md`'s memory map.

Check: `test_proto` fails if a size drifts, which is the point of it.

## Keep the documents true

Every increment ends with the three documents: `README.md` for state,
`ELECTRIBEOS.md` for design and cost, `ELECTRIBEOS-CONTROLS.md` for the
panel. A number in a document must come from a measurement in this
repository, and an assumption must be labelled as one.
