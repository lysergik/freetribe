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

The local build uses `-mcpu=bf523` and defines `__ADSPBF523__`. The installed
ADI GCC 4.3 accepts `bf523`, and both the primary and `attenuate` images
compile and link. The upstream `-mcpu=bf527` choice was unnecessary; the
target run still has to prove the BF523 behavior.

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
CMake prefers `dsp/firmware/attenuate.ldr`, then a local copy of the stock
`dsp/firmware/HACKTRIBE_BF523.ldr` (gitignored, not redistributed). The
`attenuate` image is 19,764 bytes and
speaks this `dsp_protocol`; the stock image is 271,008 bytes and does not.
With neither, the header is empty and the fallback path compiles but does
nothing.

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

1. **The built `attenuate` image.** `dsp/firmware/attenuate.ldr` (19,764
   bytes) is built from the local DSP kernel and the upstream `attenuate`
   module with `-mcpu=bf523`; it is the default. It speaks this protocol.
   `system23` is the fuller alternative.
2. **The stock BF523 loader.** `bf523/HACKTRIBE_BF523.ldr` in
   `vanasoft23/electribe2-re` is the exact stock stream. Extract it from your
   own `HACKTRIBE.bin` and keep a local copy at
   `dsp/firmware/HACKTRIBE_BF523.ldr`; the path is gitignored and Korg's
   binary is not redistributed. It proves the SPI boot path with the exact
   stock image, but the stock CPU protocol is not
   implemented here, so it does not yet give this CPU control of the DSP.
3. **A minimal local safe module.** If neither is available, a tiny module
   that sends `SYSTEM_READY` and passes audio is enough to prove the fallback
   path.

The primary `electribeos` DSP image builds at 51,248 bytes. The kernel
cross-build embeds both and produces `kernel.bin` at 1,100,622 bytes. The
primary image keeps `.sbss`/`.bss` in runtime SDRAM so the large engine state
fits; the host cost proxy is unchanged and the target cost is not measured.

## First boot plan

The first run will use the Hacktribe sysex loader to load this firmware. The
kernel then boots the DSP over SPI1 exactly as the stock application does. If
the primary image fails, the fallback image is tried and both reasons are
logged. Capture the sysex log and the fatal screen; the log says which image
failed and why.

## Open questions

- Target runtime behavior of the BF523 build; the build-level `-mcpu`
  question is resolved.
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
