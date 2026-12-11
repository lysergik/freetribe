# Blackfin DSP boot and the fallback image

Status: active design note
Owner: integrator
Last reviewed: 2026-12-10

This document owns the Blackfin model, the DSP boot path and the fallback
image. `ELECTRIBEOS.md` owns the DSP architecture and cost model;
`docs/STATUS.md` owns what has been proven.

## What the hardware is

The Electribe 2 has an AM1802 ARM9, an ADSP-BF523 Blackfin, and a separate
panel MCU. The BF523 owns the audio clock and the real-time DSP work.

The stock firmware boots the BF523 from the ARM over SPI1. The sequence, from
the reverse-engineering evidence, is:

- assert reset on GP6[10] low and hold it for 2100 us;
- release reset, wait 1000 us;
- stream the boot image over SPI1 one byte at a time;
- hold GP2[15] low as the boot chip select;
- before every byte, wait for GP2[12] (HWAIT) low.

The stock image is `0x422A0` bytes at `0xC00F9E10` in `HACKTRIBE.bin`. It has
157 BF52x 16-byte records. The INIT records set the PLL and the 32 MiB
external SDRAM; the FINAL record starts the VDK application, which starts the
audio IO thread and SPORT0. The BF523 has 32 MiB external SDRAM plus L1 data
A/B and L1 instruction SRAM. The AM1802 reaches it through EMIFA CS2 and the
BF523 Host DMA port.

## What the original freetribe does

The DSP image is built from `dsp/src/modules/<MODULE>`. `bfin-elf-ldr` turns
the ELF into `dsp/boot.ldr`, `cmake/bin2c.cmake` embeds it as `bfin_ldr`, and
`svc_dsp.c` streams it after reset.

`MODULE` is a build choice. This tree uses `electribeos`; the upstream tree
also has `attenuate`, `monosynth` and `system23`. That is the "another DSP"
lever: any module that implements the DSP kernel protocol can be the image.

The DSP drivers are based on monome/aleph. The Aleph controller resets a
BF533 and sends a `.ldr` over SPI; the same bus then carries parameters. The
Electribe 2 uses the same model with a BF523.

The upstream `CMakeLists.txt` uses `-mcpu=bf527` and defines
`__ADSPBF523__`. The silicon is BF523. BF527 and BF523 are both BF52x, but
they are not identical. This needs a target run; a BF523-only build is the
safer long-term setting.

## The current local path

- `dev_dsp.c`: SPI1 reset, HWAIT wait, byte stream and the receive ring.
- `dev_dsp_boot.c`: attempts, ready deadline, version check and fault names.
- `svc_dsp.c`: the state machine, the primary `bfin_ldr` image, the
  `SYSTEM_READY` handshake, and the fatal screen on a fault.
- The host tests cover the policy. No board has run it.

## The fallback

The build accepts an optional second image:

    cmake --preset electribeos-debug \
      -DEOS_DSP_FALLBACK_LDR=/absolute/path/to/fallback.ldr

`cmake/bin2c.cmake` embeds it as `bfin_ldr_fallback`. If the option is unset,
the generated header is an empty image and the fallback path compiles but
does nothing.

`svc_dsp.c` tries the primary image. On a loader, ready or version fault it:

1. logs `dsp fallback: <reason>, trying <n> bytes`;
2. resets the DSP and streams the fallback image once;
3. logs `dsp fallback ready` on a good `SYSTEM_READY`;
4. on another fault logs `dsp boot failed: primary <reason>; fallback
   <reason>` and shows both reasons on the fatal screen.

The fallback is one attempt. A fallback that also fails must not loop. With no
fallback image, the log says `dsp fallback: none (<reason>)` and the fatal
screen names the primary fault.

The policy is host-tested in `test_proto.c`: a fallback clears the sticky
fault, has one attempt, keeps its marker after ready, and faults once when it
stays silent.

## Which image to use

1. **A known-good freetribe module.** `attenuate` is the smallest;
   `system23` is the fuller application. Build it with the same DSP kernel and
   protocol, run `bfin-elf-ldr`, and pass the `.ldr` to
   `EOS_DSP_FALLBACK_LDR`. This is the preferred fallback because it speaks
   the same `dsp_protocol`.
2. **The stock BF523 loader.** `bf523/HACKTRIBE_BF523.ldr` in
   `vanasoft23/electribe2-re` is the exact stock stream. Extract it from your
   own `HACKTRIBE.bin`; do not redistribute Korg's binary. It proves the SPI
   boot path with the exact stock image, but the stock CPU protocol is not
   implemented here, so it does not yet give this CPU control of the DSP.
3. **A minimal local safe module.** If neither is available, a tiny module
   that sends `SYSTEM_READY` and passes audio is enough to prove the fallback
   path.

## First boot plan

The first run will use the Hacktribe sysex loader to load this firmware. The
kernel then boots the DSP over SPI1 exactly as the stock application does. If
the primary image fails, the fallback image is tried and both reasons are
logged. Capture the serial log and the fatal screen; the log says which image
failed and why.

## Open questions

- BF527 versus BF523 instruction selection and the `-mcpu` setting.
- The BF523 SPI boot anomaly (a stuck RXS bit at high baud or large blocks)
  and the HWAIT timing.
- Whether the Hacktribe sysex loader leaves the stock BF523 loader in memory;
  if it does, a zero-copy fallback is possible.
- The stock DSP protocol (HostDMA and UART commands) if the stock image is
  used as the fallback.
- Which fallback module is small enough to embed and still produces audio.

## Sources

- `monome/aleph` README: BF533, controller resets the DSP and sends a `.ldr`
  over SPI, then uses the same bus for parameters.
- Analog Devices ADSP-BF52x datasheet: SPI host boot (`BMODE=0x4`) and HWAIT.
- `vanasoft23/electribe2-re`: `bf523/README.md`,
  `docs/architecture/evidence/dsp-boot-and-audio.md`,
  `docs/architecture/evidence/dsp-hostdma-and-uart.md`.
- `vanasoft23/freetribe`: `README.md`, `CMakeLists.txt` (`MODULE`,
  `bfin-elf-ldr`), and the `ipc-driver`, `ipc-driver-2` and `system23`
  branches.
