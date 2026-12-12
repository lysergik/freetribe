# SD-card bootloader

Status: built on the host; started on a board
Owner: platform/boot
Last reviewed: 2026-12-11

This is the two-stage path for running the ElectribeOS kernel from RAM without
flashing it:

1. The Hacktribe Freetribe loader copies `sysex_boot` to on-chip RAM at
   `0x80000000` and jumps there.
2. That image is the SD-card bootloader. It mounts the card, shows a file
   browser on the Electribe display, and loads the selected `.bin` into DDR at
   `0xC0000000` before jumping to it.

The kernel is not transferred over MIDI. The first stage loads only the
bootloader; after that the SD card is the source. The bootloader is not a
firmware updater. It does not write flash and it does not survive a power
cycle. A power cycle returns to Hacktribe.

## What the screen does

At startup the bootloader looks for an SD card:

- No card: the browser shows `No SD card detected` and only the flash actions.
- Card present: the browser lists `Boot from flash`, `Install bootloader`,
  `Dump flash to SD`, the parent entry (`..` or `.`), then directories and
  files. Directories sort before files.

The main encoder scrolls. `ENTER` opens a directory or boots the selected
file. Holding the power button shuts down. A selected program is checked by
`cpu/src/bootloader/cmd/program_loader.c`:

- an ELF image with a loadable segment in the DDR window;
- a VSB image;
- a flat `.bin` with the 64-byte `FTKERNL1` trailer that the kernel build
  produces. The trailer carries the ASCII version `00000001` and the payload
  size in hex at offset 16; the loader checks the magic, version, size and
  range before copying.

Copy `build/kernel/kernel.bin` to the card. `build/kernel/kernel.raw.bin` has
no trailer and is rejected. The bootloader does not verify the trailer's
SHA-256 checksum; the size and the short-read check catch a truncated file,
not a corrupt bit.

## Boot log

When the card is mounted, the bootloader appends to `EOSBOOT.LOG` in the card
root. It syncs every line, so the last line survives a reset or a jump that
never returns. A normal boot writes:

```text
boot: bootloader ready
program: /kernel.bin
size: 0x10d222
identify: 3
load: start
load: 0
entry: 0xc0000000
handoff: jump
```

The values are the program-loader status (`0` is `PROGRAM_OK`), the file size
and the entry address. If the file stops at `load: start`, the SD read did
not finish. If it stops after `handoff: jump`, the bootloader reached the
kernel; the next failure is in the kernel or in the hardware state it
inherits. Remove or rename the file to start a fresh log.

The kernel appends its own stages to the same file after it enables its
vectors and mounts the card:

```text
kernel start_boot
kernel main
kernel board pinmux
kernel board aintc
kernel board timer
kernel board delay
kernel board gpio
kernel board hardware
kernel board spi
kernel board
kernel lcd
kernel dsp
kernel scheduler
kernel startup
kernel tasks ok
kernel display task
kernel display reset
kernel display lcd_start
kernel display lcd_ready
kernel display init_ok
kernel display run
kernel panel task
kernel panel init_start
kernel panel ack
kernel dsp task
kernel dsp init
kernel dsp reset
kernel dsp boot
kernel dsp boot_ok
kernel dsp ready
kernel user task
kernel user init_start
kernel user init_ok
```

The task lines after `kernel tasks ok` are written by the tasks themselves,
so their order depends on the scheduler. A busy card drops a line rather
than corrupting the FatFS state; the dropped line is diagnostic loss, not a
boot failure.

`kernel start_boot` means the MMU, caches and high vectors are set. `kernel
main` is the first line from `main`, before the board setup; `kernel board`
is written after `dev_board_init` returns, and the `kernel board <stage>`
lines narrow that function down. If the log stops at `kernel main`, the
board setup is stuck before the first sub-stage. The B8P15 wait there is
bounded at one second and writes `kernel board B8P15 timeout` if the input
never goes high.

If the log stops at `kernel lcd` or `kernel dsp`, the display or DSP setup
did not return. After the scheduler starts, the useful last lines are:

- `kernel display lcd_start` — `dev_lcd_init` did not return.
- `kernel display lcd_ready` without `kernel display init_ok` — LCD page setup hung.
- `kernel display run` — the LCD initialised and the display task is running.
- `kernel panel no_ack` — the panel MCU did not answer within 100 ms.
- `kernel dsp boot` — the DSP loader did not return.
- `kernel dsp boot_fail` or a fault name — the DSP image failed.
- `kernel dsp ready` — the DSP handshake completed.
- `kernel user init_start` without `kernel user init_ok` — application init hung.

A missing `kernel` line at all means the jump did not reach `start_boot` or
the card could not be mounted.

The handoff disables the MMU and caches before `bx` and leaves GPIO, pinmux,
AINTC and the vector table to the kernel. The kernel reset path expects that
physical state; it reconfigures those peripherals itself.

## Memory layout

| Region | Address | Limit |
| --- | --- | --- |
| Bootloader code and data | `0x80000000` | 112 KiB before the MMU page table |
| Bootloader MMU page table | `0x8001C000` | 16 KiB |
| Bootloader stack and vectors | `0xFFFF0000` | 8 KiB |
| Kernel load window | `0xC0000000` to `0xC3C00000` | 60 MiB |
| Kernel entry | `0xC0000000` | exact |

The linker asserts that the bootloader image and BSS stay below the page table.
The production image uses 96,848 bytes of the 112 KiB region and produces a
96,848 byte `.bin`. The bootloader's own BSS lives in `DDR2_RESERVED` at
`0xC3C00000`, outside the program load window.

## First-stage protocol

Requests use the Korg SysEx header:

```text
F0 42 3<channel> 00 01 24 <command> <encoded payload> F7
```

Responses use:

```text
F0 42 30 00 01 <status> F7
```

The search response keeps the Korg search shape:

```text
F0 42 50 01 30 <echo> 24 01 01 00 00 00 00 00 F7
```

| Command | Meaning |
| --- | --- |
| `0x50` | Search device request, `F0 42 50 00 <echo> F7` |
| `0x54` | Write data; the first-stage loader appends it to the image |
| `0x57` | Execute `0x80000000` |
| `0x21` | Acknowledge |

`0x57` carries the entry as two little-endian 32-bit words encoded with the
same 7-bit SysEx codec the rest of the firmware uses. The chunk limit is 1024
bytes. The host loader defaults to 256 bytes because that is the known-working
size for the Hacktribe first-stage loader.

## Build and run

The host loader is a C++ program that uses RtMidi:

```sh
sudo apt-get install -y librtmidi-dev
./build.sh --install
./build.sh firmware
make -C tools
./tools/sysex_boot bin/sysex_boot.bin
```

`build.sh firmware` builds `build/bootloader/bootloader.bin` from the
`electribeos-debug` preset. The checked-in `bin/sysex_boot.bin` is the
production image built with the bootloader install check enabled and the early
debug delay disabled. Either image fits the 112 KiB window.

Run `make -C tools test` for the codec self-test. The loader uses the
first-stage protocol from Hacktribe:

- search the device;
- pivot to the Freetribe loader;
- test its magic word;
- send `sysex_boot` in 256-byte chunks;
- execute `0x80000000`.

It does not send `0x53` set-address commands or a kernel. Those belonged to the
removed second-stage SysEx receiver.

## Limits and unverified parts

- A board report shows the bootloader starting, mounting the card, listing
  `kernel.bin` and reaching the boot action. The kernel jump then froze. The
  bootloader and kernel now both append to `EOSBOOT.LOG`; the kernel also
  bounds the B8P15 wait, records a timeout, and logs board, display, panel,
  DSP and user-task stages. The next test is the card log after selecting
  `kernel.bin`; the kernel screen is not yet target-verified.
- The transfer is RAM only. A power cycle loses the kernel and returns to
  Hacktribe.
- The first-stage Hacktribe loader must be present. The bootloader does not
  replace the factory bootloader or the SD-card firmware update path.
- The card must be FAT-formatted. Without a card the bootloader cannot load a
  kernel; it still offers the flash actions.
- A selected `.bin` must carry the `FTKERNL1` trailer. The loader checks the
  size but not the checksum.
