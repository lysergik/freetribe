# SysEx bootloader

Status: built on the host
Owner: platform/boot
Last reviewed: 2026-12-11

This is the two-stage path for running the ElectribeOS kernel from RAM without
flashing it:

1. The Hacktribe Freetribe loader copies a small image to on-chip RAM at
   `0x80000000` and jumps there.
2. That image, `sysex_boot`, receives a flat kernel image over TRS MIDI SysEx,
   writes it to DDR at `0xC0000000`, and jumps to the kernel entry.

The bootloader is not a firmware updater. It does not write flash and it does
not survive a power cycle. A power cycle returns to Hacktribe.

## Memory layout

| Region | Address | Limit |
| --- | --- | --- |
| Bootloader code and data | `0x80000000` | 112 KiB before the MMU page table |
| Bootloader MMU page table | `0x8001C000` | 16 KiB |
| Bootloader stack and vectors | `0xFFFF0000` | 8 KiB |
| Kernel load window | `0xC0000000` to `0xC4000000` | 64 MiB |
| Kernel entry | `0xC0000000` | exact |

The linker asserts that the bootloader image and BSS stay below the page table.
The current build uses 9,808 bytes of the 112 KiB region and produces a 6,248
byte `.bin`.

## Protocol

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
| `0x53` | Set write address and length, 8 decoded bytes |
| `0x54` | Write data; the decoded length must equal the length from `0x53` |
| `0x57` | Execute; the decoded address must be `0xC0000000` |
| `0x59` | Bootloader ready, sent once at startup |
| `0x21` | Acknowledge |
| `0x22` | Error |

`0x53` and `0x57` carry two little-endian 32-bit words encoded with the same
7-bit SysEx codec the rest of the firmware uses. `0x54` carries the chunk
directly. A write is accepted only inside the kernel load window; the
bootloader never writes its own RAM or the page table.

The chunk limit is 1024 bytes. The host loader defaults to 256 bytes because
that is the known-working size for the Hacktribe first-stage loader.

## Build and run

The host loader is a C++ program that uses RtMidi:

```sh
sudo apt-get install -y librtmidi-dev
./build.sh --install
./build.sh firmware
make -C tools
./tools/sysex_boot \
    build/sysex_boot/sysex_boot.bin \
    build/kernel/kernel.raw.bin
```

`tools/sysex_boot` also accepts `build/kernel/kernel.bin`. It removes and
verifies the 64-byte `FTKERNL1` trailer before transfer, so the bootloader
receives the same flat image the kernel linker produced. The checked-in
`bin/sysex_boot.bin` is the same image for the first-stage loader.

Run `make -C tools test` for the codec and kernel-trailer self-test.

The loader uses the first-stage protocol from Hacktribe:

- search the device;
- pivot to the Freetribe loader;
- test its magic word;
- send `sysex_boot` in 256-byte chunks;
- execute `0x80000000`;
- wait for the `0x59` ready response;
- send the kernel with `0x53`/`0x54`;
- execute `0xC0000000`.

## Limits and unverified parts

- This has never run on an Electribe 2. The bootloader cross-builds and the
  protocol parser has host tests, but the UART timing, the first-stage handoff
  and the kernel jump are not target-verified.
- The transfer is RAM only. A power cycle loses the kernel and returns to
  Hacktribe.
- The first-stage Hacktribe loader must be present. The bootloader does not
  replace the factory bootloader or the SD-card firmware update path.
- A 1.1 MB kernel at 31,250 baud takes minutes, not seconds. The loader prints
  progress every 100 chunks.
