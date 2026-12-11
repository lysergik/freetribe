# ElectribeOS

Status: front door and quick orientation
Owner: integrator
Last reviewed: 2026-12-11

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

## Start here

The repository has several audiences. Read the document that owns your
question, not all of them:

| Question | Document |
| --- | --- |
| Why does this instrument exist, and what is it not? | [docs/PRODUCT.md](docs/PRODUCT.md) |
| How should the screen and controls behave? | [docs/UI.md](docs/UI.md) |
| What is proven, and what is only host-tested? | [docs/STATUS.md](docs/STATUS.md) |
| What order should work be done in? | [docs/ROADMAP.md](docs/ROADMAP.md) |
| What is the owner's planning estimate? | [docs/PROGRESS.md](docs/PROGRESS.md) |
| Who is working on what? | [docs/TASKS.md](docs/TASKS.md) |
| How do several agents work without collisions? | [docs/WORKFLOW.md](docs/WORKFLOW.md) |
| What does every physical control do? | [ELECTRIBEOS-CONTROLS.md](ELECTRIBEOS-CONTROLS.md) |
| How is the system built and measured? | [ELECTRIBEOS.md](ELECTRIBEOS.md) |
| How do I run the ARM kernel without hardware? | [tools/emulator/README.md](tools/emulator/README.md) |
| What is the player-facing manual? | [usermanual.md](usermanual.md) |

`main` is the legacy upstream branch. `electribeos` is the only development
branch: feature branches start from it and are merged back into it. The two
histories are unrelated, so a pull request from `electribeos` to `main` is
rejected by GitHub until a history bridge is deliberately made. Snapshot tags
(`snapshot/<date>`) mark points before broad documentation or cleanup passes.
The test-use milestone and priorities are in [docs/TASKS.md](docs/TASKS.md);
the owner's planning estimate is in [docs/PROGRESS.md](docs/PROGRESS.md).
If you are an agent starting work, read [docs/README.md](docs/README.md)
first; it names the claim procedure and the current integration state.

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
| **Performance** | 8 mute scenes with crossfade, 64 entry song chain, played notes through a 32 entry ring so a pad sounds on the engine's next sample |
| **Storage** | SD card, patterns, songs, projects and samples, tagged sections with CRC32, WAV import |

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
| `cpu/src/apps/electribeos/` | Editor, workspaces, patch format, storage, publisher, display |
| `dsp/src/modules/electribeos/` | Sound engine |
| `cpu/src/` | Kernel, drivers, bootloader (freetribe) |
| `dsp/src/` | Blackfin DSP kernel (freetribe) |
| `test/` | Host tests for everything portable |
| `tools/emulator/` | Unicorn-based ARM kernel emulator and its documentation |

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
`build/kernel/kernel.bin` for the ARM, `build/dsp/boot.ldr` for the DSP and
`build/bootloader/bootloader.bin` for the SD-card bootloader; the kernel
carries the DSP image inside it.

**Host tests** need nothing but a C compiler:

```sh
make -C test            # host logic: sequencer, editor, formats, storage, screen, queue
make -C test dsp        # rendered DSP suite: the sound engine on the host
make -C test sanitize   # all host suites under ASan and UBSan
make -C test syntax     # -Werror -fsyntax-only on the target only sources
make -C test docs       # Markdown links and merge markers
make -C test bench      # time a 128 frame block at a chosen load
```

The C++ SD-card bootloader host loader is separate and needs `librtmidi-dev`:

```sh
make -C tools           # build tools/sysex_boot
make -C tools test      # codec self-test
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

**ARM kernel emulator.** `tools/emulator/` contains a Unicorn-based model of
the AM1802. It runs the ARM kernel far enough to exercise the scheduler, the
display, the panel and the DSP task. It does not emulate the Blackfin, the
codec, the SD card or the real panel MCU, and an emulator boot is host
evidence only:

```sh
python3 -m pip install -r tools/emulator/requirements.txt
cmake --preset electribeos-emulator
cmake --build --preset electribeos-emulator
python3 tools/emulator/eos_emu.py
```

See [tools/emulator/README.md](tools/emulator/README.md) for the options and
current limits.

## Documentation

The full map is [docs/README.md](docs/README.md). The short version:

| Document | Role |
| --- | --- |
| [docs/PRODUCT.md](docs/PRODUCT.md) | Why the instrument exists, its pillars and non-goals |
| [docs/UI.md](docs/UI.md) | The screen-first interaction design and UI acceptance |
| [docs/STATUS.md](docs/STATUS.md) | What is proven, what is host-only, what is unverified |
| [docs/ROADMAP.md](docs/ROADMAP.md) | The only order of work and the release gates |
| [docs/TASKS.md](docs/TASKS.md) | Active task claims and file ownership |
| [docs/WORKFLOW.md](docs/WORKFLOW.md) | How several agents work without collisions |
| [ELECTRIBEOS.md](ELECTRIBEOS.md) | Architecture, memory map, file formats and cost model |
| [ELECTRIBEOS-CONTROLS.md](ELECTRIBEOS-CONTROLS.md) | The physical control contract |
| [usermanual.md](usermanual.md) | The player-facing target manual |
| [TODO.md](TODO.md) | Detailed historical engineering ledger |
| [AGENTS.md](AGENTS.md) | The short operating rules and build commands |
| [SKILLS.md](SKILLS.md) | Repeatable recipes |

## Status

The host suites are substantial: portable sequencing, storage, file formats,
the screen shell and the DSP render path are covered, and the target sources
are syntax-checked. The ARM kernel and the DSP cross-link. **Nothing has
booted or run on an Electribe 2.**

That distinction is the whole status. [docs/STATUS.md](docs/STATUS.md) is the
only evidence ledger; it records each area as `SPEC`, `BUILT-HOST`, `WIRED`,
`TARGET-VERIFIED`, `BLOCKED` or `DEFERRED`. A host test is not a hardware
test, and a green suite is not a release claim.

The voice budget is 32 slots but about 14 voices at the current assumptions.
Do not describe 32 voices as a shipping capability. The 400 MHz clock and the
one-instruction-per-cycle model are still assumptions; the measurements in
[ELECTRIBEOS.md](ELECTRIBEOS.md) are host proxies until a board reports its
own cycle count.

No release date or firmware-ready claim is supported until the gates in
[docs/ROADMAP.md](docs/ROADMAP.md) have hardware evidence.

## Licence

See [LICENSE](LICENSE). Third party code lives in the submodules under
`cpu/lib/` and `dsp/lib/` and keeps its own licences.
