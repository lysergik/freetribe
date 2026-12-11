# Runtime debug channel

Status: active design note
Owner: integrator
Last reviewed: 2026-12-10

`LOG` and `DLOG` use semihosting, which only works under a debugger. The
Hacktribe sysex loader starts the app without a debugger, so the first
hardware run needs a channel that survives the boot.

## Sysex log over TRS MIDI

- `svc_debug_log()` formats a short line and queues it in an eight-line ring.
- `svc_midi_task` drains the ring every 10 ms and sends each line as
  `F0 <text> F7` on the TRS MIDI output.
- The task is in the kernel task table at `KNL_PRIO_MIDI` (1024 words,
  priority 4).
- `tools/sysex_monitor.py` prints the text (`mido` and `python-rtmidi`).

Lines currently emitted:

- `eos dsp boot`
- `eos dsp fallback: <reason> (<n> bytes)`
- `eos dsp fallback ready`
- `eos dsp ready <version>`
- `eos dsp failed: primary <reason>; fallback <reason>`
- `eos dsp protocol <seen> need <expected>`

The ring drops a new line when full. It never blocks the DSP task, and the
MIDI task sends the lines at the next 10 ms wake.

## Why not USB

`svc_usb` is a stub: `svc_usb_ready()` returns false and the USB task is
empty. The TinyUSB stack cross-builds after the AM1802 `portYIELD_FROM_ISR`
and port-dir fixes, but no USB service runs. USB MIDI and mass storage are
P4.1/P4.2, after the test-use build. The bootloader's USB stack is not
carried into the app. TRS is the first debug path; USB can become the second
once P4.1 lands.

## SD and USB ordering

- P1.6 and P1.7 (SD save/load/power cycle, WAV import) are P1 test-use tasks
  and are blocked on hardware. The host storage and sample code is done.
- The protocol-compatible `attenuate` fallback is embedded, so the first boot
  does not need SD.
- USB is P4.1/P4.2, after test use. It is not a first-boot dependency.
- The sysex debug channel (P1.0a) is the first hardware prerequisite; P1.1
  and P1.2 depend on seeing its lines. The boot-log ring is forwarded to the
  same channel; `docs/BRINGUP.md` has the capture procedure.

## What is not verified

No board has run the MIDI task or the TRS UART; the 1024-word stack and
priority 4 are unverified on target. The monitor script is untested against
the device. The stock `.ldr` is Korg firmware, stays local and is not tracked; see
`dsp/firmware/README.md`.
