# ElectribeOS

A clean-room replacement operating system for the **Korg Electribe 2** /
**2S** music production station.

The stock firmware is replaced on both processors: the ARM app that draws the
display, reads the panel and owns the SD card, and the Blackfin DSP program
that makes the sound. The result is a synth and sampler groovebox with 128 step
patterns, parameter locks and a workflow built around the knobs, not menus.

This is not a port of the factory OS. Nothing is copied from Korg's code: the
kernel underneath comes from [freetribe](https://github.com/vanasoft23/freetribe)
(hardware bring-up, HostDMA, shared memory IPC, FatFS, USB), and everything
above it - the pattern engine, sound engine, editor and file formats - is new.

## What it does

| | |
| --- | --- |
| **Parts** | 16, each with its own length (1..128), direction (forward, reverse, pingpong, random) and shuffle |
| **Voices** | 32 allocated dynamically, with a per part voice cap and a mono mode |
| **Oscillators** | 3 slots per part: analog (saw, sine and square, morphing continuously), wavetable (a sine into its third harmonic for now), 2 operator FM, phase distortion, noise, 16 bit sampler, Karplus-Strong plucked string |
| **Filters** | Low pass, high pass, band pass, notch, 4 pole ladder, 3 pole acid, tuned comb |
| **Modulation** | 8 slot matrix, 2 LFOs, amp and filter envelopes, velocity and key track |
| **Effects** | 16: chorus, flanger, phaser, tremolo, delay, ping pong, tape echo, plate, hall, spring, compressor, overdrive, fold, bitcrush, decimator, ring mod |
| **Sequencing** | Swing, micro timing, ratchets, probability, per step parameter locks, glide, gate arp, fill |
| **Performance** | 8 mute scenes with crossfade, 64 entry pattern chain, played notes through a 32 entry ring so a pad sounds on the engine's next sample |
| **Storage** | SD card, patterns and samples, tagged sections with CRC32, WAV import |

## How it fits together

```
 panel ──► CPU app (electribeos)            shared memory            DSP module (electribeos)
           ├─ pattern editor, scenes       0xC0200000 / 0x00200000   ├─ eos_playhead (owns time)
           ├─ patch/file format            ├─ pattern[2] double buf  ├─ 32 voices, 3 OSC slots
           ├─ mod matrix, voice budget     ├─ control (mute/fill/bpm) ├─ per part filter + EG
           └─ EOS publish ───────────────► └─ playhead state ◄───────┘   per part amp
```

The DSP owns musical time: it walks the pattern a frame at a time, so timing
never depends on a serial link or on control tick jitter. The CPU publishes
patterns double buffered and reads back the playhead position, which is what
makes parameter locks land on the step they belong to.

| Path | Contents |
| --- | --- |
| `common/apps/electribeos/` | Hardware free shared code: pattern format, playhead, effects, samples, WAV |
| `cpu/src/apps/electribeos/` | Editor, layers, patch format, storage, publisher, display |
| `dsp/src/modules/electribeos/` | Sound engine |
| `cpu/src/` | Kernel, drivers, bootloader (freetribe) |
| `dsp/src/` | Blackfin DSP kernel (freetribe) |
| `test/` | Host tests for everything portable |

## Building

One script does the whole setup on Debian, Ubuntu, WSL or a GitHub Codespace,
installs what is missing and builds both processors:

```sh
./build.sh --install      # apt packages, then the Blackfin toolchain
./build.sh firmware       # ARM kernel and Blackfin DSP, into build/
```

`./build.sh doctor` reports what is installed before you start, `./build.sh
host` runs the host suites, and `./build.sh` with no arguments does all of it.
The Blackfin toolchain has no Debian package, so the script unpacks Analog
Devices' 2014R1 release under `/opt` (or `~/.local/opt` when it is not root),
which is what the `Dockerfile` does; `.devcontainer/devcontainer.json` builds
that same image for Codespaces, with both toolchains already in it.

**By hand**, it is the submodules and a preset, with `arm-none-eabi-*` and
`bfin-elf-*` on the path:

```sh
git submodule update --init --recursive
cmake --preset electribeos-debug
cmake --build --preset electribeos-kernel
```

`APP` and `MODULE` both default to `electribeos` and must match, so that
`common/apps/electribeos` is on both include paths. The output images are
`build/kernel/kernel.bin` for the ARM and `build/dsp/boot.ldr` for the DSP; the
kernel carries the DSP image inside it.

**Host tests** need nothing but a C compiler:

```sh
make -C test            # 921 checks: sequencer, editor, formats, storage
make -C test dsp        # 149 checks: the sound engine, rendered on the host
make -C test sanitize   # both suites under ASan and UBSan
make -C test syntax     # -Werror -fsyntax-only on the target only sources
make -C test bench      # time a 128 frame block at a chosen load
```

`BENCH_VOICES=8 make -C test bench` runs the engine with eight voices, every
oscillator slot on, an insert effect on each part and a hall on the master
bus. `test/icount.c` single steps one block and counts its instructions,
because this machine has no performance counters to borrow; `test/` has the
report script that turns those counts into per function costs.

The DSP engine is compiled as-is for the host and run against the same shared
block layout it maps on target, and the tests measure what comes out of it:
pitch, filters, envelopes, effects, sample playback, and the period of a
plucked string to a hundredth of a sample. Everything runs on every push.

## Documentation

* [ELECTRIBEOS.md](ELECTRIBEOS.md) - architecture, pattern and file formats, test
  coverage, progress and every bug the tests have caught
* [ELECTRIBEOS-CONTROLS.md](ELECTRIBEOS-CONTROLS.md) - the full control map:
  every knob, button and layer, and the order they are laid out in
* [TODO.md](TODO.md) - what is next, in the order it should be done
* [AGENTS.md](AGENTS.md) - the rules and commands for working on the code,
  human or otherwise
* [SKILLS.md](SKILLS.md) - recipes for the changes that come up often

## Status

The portable half is complete and tested, and the sound engine passes 149
rendered checks, but this has never run on hardware: there is no cross
toolchain or Electribe 2 in the build environment, so the firmware has not been
linked or flashed, and the SD card paths have only been tested against a
stream backend. Treat it as an engine that is ready to be put on a board, not
as a working instrument yet.

It is also still too expensive. Three rounds of work took a 128 frame block
from 3.1 million instructions to 1.81 million at 32 voices: caching the
parameters a voice reads instead of looking them up every sample, replacing
the oscillator's `sinf` with a table, and refreshing the pitch envelope's
exponential every eight frames. Library calls per block went from 20,672 to
704. That is still 1.7 times the 1.07 million cycle budget, and both halves
of that budget are assumptions (a 400 MHz clock and one instruction per
cycle) that only the board can confirm; neither prices the float arithmetic
on a core with no FPU, which is now 17.5% of the block.

And 1.81 million is the default patch, not the worst one: with the ladder
filter and the sampler on, the benchmark measures 2.27 million, 2.1 times the
budget. The ladder's per sample `tanhf` was the reason that patch cost 2.75
million until it was replaced with a fitted polynomial, a 17% saving on the
whole block; what is left is the sampler's read, whose play head is now fixed
point but whose per frame cost is nearly all bookkeeping. The voice count the hardware
can plausibly run is about twelve on that patch and sixteen on the default,
not 32.

One of those changes did not pay off in time, and the documents say so: timed
against each other on this host, the sine table is worth nothing measurable
(5% of CPU time, interval includes zero) while the pitch scale cache is
worth 14%. See [ELECTRIBEOS.md](ELECTRIBEOS.md) for the numbers, the method
and the assumptions.

## Licence

See [LICENSE](LICENSE). Third party code lives in the submodules under
`cpu/lib/` and `dsp/lib/` and keeps its own licences.
