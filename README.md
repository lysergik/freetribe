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
| **Voices** | 32 slots, about 14 inside the current 48 kHz budget (see ELECTRIBEOS.md), with a per part cap and a mono mode |
| **Oscillators** | 3 slots per part: analog (saw, sine and square, morphing continuously), wavetable (a sine into its third harmonic for now), 2 operator FM, phase distortion, noise, 16 bit sampler, Karplus-Strong |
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
           ├─ patch/file format            ├─ pattern[2] double buf  ├─ 32 slots / ~14 in budget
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

**In Docker**, which needs no toolchain on the host and writes the images into
the checkout:

```sh
docker compose run --rm freetribe        # ./build.sh firmware in the image
docker compose run --rm freetribe bash   # a shell with both compilers
```

`docker build -t electribeos .` and `docker run --rm -v "$PWD:/freetribe"
electribeos ./build.sh firmware` do the same without compose. The first build
unpacks about 100 MB of Blackfin toolchain, so it takes a few minutes. CI
builds this image and runs the same command on every push, so a broken
Dockerfile fails the build.

On Debian and Ubuntu the newlib headers are a separate package,
`libnewlib-dev`, and live apart from the libraries. `./build.sh --install`
adds it and passes both places to CMake as `NEWLIB_INC` and `NEWLIB_LIB`; the
Docker image sets the same two variables.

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
make -C test            # 1180 checks: sequencer, editor, formats, storage, screen, queue
make -C test dsp        # 168 checks: the sound engine, rendered on the host
make -C test sanitize   # all three suites under ASan and UBSan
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
* [usermanual.md](usermanual.md) - the product manual: the visual UI grammar,
  every screen and input, patterns, songs and projects, the sound engine,
  samples, MIDI parameters and the workflows
* [TODO.md](TODO.md) - release gates and ordered work
* [AGENTS.md](AGENTS.md) - the rules and commands for working on the code,
  human or otherwise
* [SKILLS.md](SKILLS.md) - recipes for the changes that come up often

## Status

The portable implementation and host render suites are substantial and useful,
but they do not establish target readiness. The ARM kernel and the DSP now
cross-link. Nothing has booted on an Electribe 2 yet.

Verified today:

- Host sequencing, editor, format, storage, and shared-layout checks.
- DSP algorithm and rendered-output checks on the host compiler.
- ASan/UBSan host coverage and target-source syntax checks.
- Instruction-count and host timing estimates for selected DSP patches.
- The kernel task plane, storage layer and DSP channel parse against stub
  headers built from the real `FreeRTOSConfig.h`.
- The ARM kernel and the DSP cross-link with Debian's `arm-none-eabi-gcc`
  12.2.1 and Analog Devices' `bfin-elf-gcc` 2014R1: `kernel.bin` 1,094,181
  bytes, `dsp.elf` 163,119 bytes, `boot.ldr` 44,932 bytes. That run used the
  Debian packages unpacked on a host; the Dockerfile itself has not been
  built here.

Not verified today:

- Flashing, boot and any behaviour on the device; the Dockerfile itself.
- BF527 clock, cycle cost, cache behavior, codec timing, or audio overrun margin.
- Shared-memory cache/coherency behavior between both processors.
- SD-card save/load/power-cycle/WAV-import behavior on hardware.
- Panel encoders and hardware-specific control mappings.
- USB/MIDI end-to-end behavior.
- ARM stack and heap high-water marks.

Host instruction counts remain an estimate of embedded cost, not an embedded
measurement. The 400 MHz clock, one-instruction-per-cycle model, float-cycle
cost, 32-voice capacity, and worst-case patch voice counts are assumptions until
replaced with BF527 cycle-counter measurements taken at 48 kHz.

The ladder-and-sampler benchmark is reported at roughly 2.00 million host
instructions for 128 frames; the measured host patch costs and assumptions are
documented in [ELECTRIBEOS.md](ELECTRIBEOS.md). Do not translate those numbers
into a hardware voice count or release claim.

No release date or firmware-ready claim is supported until the P0 gates in
[TODO.md](TODO.md) have recorded hardware evidence.

## Licence

See [LICENSE](LICENSE). Third party code lives in the submodules under
`cpu/lib/` and `dsp/lib/` and keeps its own licences.
