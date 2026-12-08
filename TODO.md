# TODO

In the order they should be done. Each item says why it is here and what
makes it done; a number without a measurement behind it does not belong in
this file.

## 1. Make the sampler read cheaper

`BENCH_SAMPLE=1` costs 327,680 instructions a block: 80 per voice per frame,
inside `eos_sample_bank_read_range`. The interpolation is float and the
position is a float, which is the expensive part on a core with no FPU. A
16.16 fixed point position and a fixed point linear interpolation would do
the same job in a fraction of the work. It is now the largest single cost a
patch can add, bigger than the ladder was before its saturator was fitted.

Done when the read is under 30 instructions, measured the same way.


## 2. Take the float arithmetic down

17.5% of a block is float (316,160 instructions at 32 voices) and the DSP has
no FPU, so each of those is library code on the target. The envelopes
(`_amp_stage` and the pitch and filter stages) and the filter state
(`_filter`) are the places to convert to fixed point, in that order. Keep one
conversion per stage, not one per operation.

Done when the instruction count at 32 voices is under the 1.07 million cycle
budget in the document's model, with the render tests still passing at the
same pitch and envelope shapes.

## 3. Table the last control rate library calls

128 `powf`-class calls a block remain at idle, in `_apply_cutoff`
(`30 * 1000^cutoff`) and `_note_hz` (`440 * 2^(n/12)`), plus a `sqrtf` for the
filter's stability limit. A 1024 entry exponential table with interpolation,
indexed by cutoff or note, removes them; the sine table already in the engine
shows the shape of the change.

Done when a `BENCH_VOICES=0` count shows no `powf` in the profile and the
filter sweep test still tracks the measured cutoff.

## 4. Put it on a board

Nothing in this repository has run on an Electribe 2. The firmware has never
been linked, the images have never been flashed and the two assumptions the
whole budget rests on (a 400 MHz clock, one instruction per cycle) have never
been timed. `./build.sh firmware` produces `build/kernel/kernel.bin` and
`build/dsp/boot.ldr`; OpenOCD and the debug presets are there for the rest.

Done when a boot log comes back over serial, the DSP reports its start up
version handshake, and a measured loop replaces the two assumptions in
`ELECTRIBEOS.md`.

## 5. Make CI build the firmware

The host suites run on every push; the cross compilations have never run
anywhere but a developer's machine. `ubuntu-latest` plus `./build.sh
--install` is enough, with the Blackfin tarball cached between runs.

Done when a red firmware build on a branch is visible on the pull request.

## 6. SD card, on the card

FatFS is wired up and the file formats have host tests, but every storage
path has only been exercised against a stream backend. The card's timing,
the block size and the write pattern are all unknown.

Done when a pattern saves, loads and survives a power cycle on hardware, and
a WAV imports.

## 7. MIDI and USB

The USB stack and the MIDI parser exist in the kernel; nothing drives them
from the sequencer yet, and thread stack depths on the ARM side were chosen
without a measurement of the deepest call path.

Done when notes arrive from a controller into the live ring, and the stack
watermarks have been read out.

## 8. Sample streaming

Samples live in a fixed arena; the bank caches what fits. Streaming from SD
inside the render path is not possible, so the policy for what is resident
and what is reloaded belongs in a pre-roll step.

Done when a kit larger than the arena plays without a dropout in a recorded
pass.

## 9. Keep the documents true

Every increment ends with `README.md`, `ELECTRIBEOS.md` and
`ELECTRIBEOS-CONTROLS.md` matching the code, every number traceable to a
measurement in this repository, and every assumption labelled as one.
