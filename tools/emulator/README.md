# ARM kernel emulator

`eos_emu.py` runs the ElectribeOS ARM kernel under
[Unicorn](https://www.unicorn-engine.org/). It models enough of the AM1802 to
reach the scheduler, the display task, the panel task and the DSP task. It is a
host-side development aid, not a cycle-accurate AM1802 and not a Blackfin
emulator.

## Install

```sh
python3 -m pip install -r tools/emulator/requirements.txt
```

## Build

From the repository root:

```sh
cmake --preset electribeos-emulator
cmake --build --preset electribeos-emulator
```

This builds only the ARM kernel. The DSP image is not built, and
`FREETRIBE_EMULATOR` selects the host-compatible kernel branches.

## Run

From the repository root:

```sh
python3 tools/emulator/eos_emu.py
```

The default image is `build-emulator/kernel/kernel.elf`. Pass another ELF as
the first argument. Useful options:

```sh
python3 tools/emulator/eos_emu.py --trace-main
python3 tools/emulator/eos_emu.py --max-instructions 1000000
python3 tools/emulator/eos_emu.py --lcd-out /tmp/electribe.pbm
python3 tools/emulator/eos_emu.py --panel-hex 8000000000
```

`--sysex-raw FILE` writes the raw debug SysEx log to a file.

The default 20,000,000-instruction run reaches the user task but stops before
the storage probe. The 100,000,000-instruction run reaches `user init ok`. The
display state machine waits on real millisecond delays, so a painted LCD needs
the longer run too:

```sh
python3 tools/emulator/eos_emu.py \
    --max-instructions 100000000 \
    --lcd-out /tmp/electribe.pbm
```

That takes about two and a half minutes on this machine and writes a PBM.

## Limits

- No Blackfin, codec, SD card, USB or real panel MCU.
- The tick ISR still bypasses `vTaskSwitchContext`; tasks switch when they
  yield, so the emulator is cooperative. The target preemptive tick switch is
  a separate, still-open bug.
- An emulator boot is host evidence only. It is not target verification; see
  `docs/STATUS.md`.
