# ARM kernel emulator

Status: `BUILT-HOST`; not target verification
Owner: platform
Last reviewed: 2026-12-11

`tools/emulator/eos_emu.py` runs the ElectribeOS ARM kernel under
[Unicorn](https://www.unicorn-engine.org/). It models enough of the AM1802 to
reach the scheduler, the display task, the panel task and the DSP task. It is
a host-side development aid, not a cycle-accurate AM1802 and not a Blackfin
emulator.

## Build and run

```sh
python3 -m pip install -r tools/emulator/requirements.txt
cmake --preset electribeos-emulator
cmake --build --preset electribeos-emulator
python3 tools/emulator/eos_emu.py
```

The default image is `build-emulator/kernel/kernel.elf`. Useful options:

```sh
python3 tools/emulator/eos_emu.py --trace-main
python3 tools/emulator/eos_emu.py --max-instructions 1000000
python3 tools/emulator/eos_emu.py --lcd-out /tmp/electribe.pbm
python3 tools/emulator/eos_emu.py --panel-hex 8000000000
python3 tools/emulator/eos_emu.py --sysex-raw /tmp/eos-emulator.sysex
```

The default 20,000,000-instruction run reaches the user task but stops before
the storage probe. The 100,000,000-instruction run reaches `user init ok` and
paints the LCD:

```sh
python3 tools/emulator/eos_emu.py \
    --max-instructions 100000000 \
    --lcd-out /tmp/electribe.pbm
```

That takes about two and a half minutes on this machine and writes a PBM. The
same run with `--sysex-raw /tmp/eos-emulator.sysex` writes the boot log as a
547-byte SysEx stream on this tree. The expected `dev_sdcard_init()` failures
come from the model having no SD card.

## Integration split

The emulator defines `FREETRIBE_EMULATOR`. That build keeps the current kernel
tasks and services, but uses two emulator-only choices:

- The debug service uses the direct SysEx logger and initialises TRS in `main`
  before the scheduler. The target keeps the 32-line debug ring and initialises
  it in the startup task after the scheduler.
- The target boot-log ring is not called from the emulator kernel start. The
  emulator still emits the direct `eos boot`, DSP and panel lines.

Both choices are in `main.c`, `knl_tasks.c` and `service/svc_debug.c`.

## What it proves

- The ARM kernel reaches the scheduler and the four service tasks.
- The SWI yield path and the LCD GPIO path can run without a target board.
- The boot log and sysex path can be exercised before a hardware session.

`docs/STATUS.md` owns the current capability row. The detailed usage notes are
in `tools/emulator/README.md`.

## Limits

- No Blackfin, codec, SD card, USB or real panel MCU.
- The tick ISR still bypasses `vTaskSwitchContext`; tasks switch when they
  yield, so the emulator is cooperative. The target preemptive tick switch is
  a separate, still-open bug.
- An emulator boot, and any LCD painted by it, is host evidence only. It does
  not turn P1.4, P1.5 or any target row into `TARGET-VERIFIED`.

The board procedure for the blocked P1 tasks is `docs/BRINGUP.md`.
