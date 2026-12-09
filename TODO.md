# TODO

In the order they should be done. Each item says why it is here and what
makes it done; a number without a measurement behind it does not belong in
this file.

## P0 gates

No release or "firmware ready" claim holds until each of these has recorded
evidence, because nothing in this repository has run on an Electribe 2.

- [x] The cross build links: `./build.sh firmware` produces both images,
      measured at 1,094,181 and 44,932 bytes.
- [ ] The kernel boots and the DSP completes its start up handshake.
- [ ] A pattern plays with no dropout at 48 kHz, with the clock and the cycle
      cost measured rather than assumed.
- [ ] A pattern saves, loads and survives a power cycle on the card.
- [ ] A WAV imports and plays.
- [ ] MIDI notes arrive from a controller.

The ordered list below is the engineering work; the gates above are what a
release depends on.

## 1. Check the DSP boot handshake

The image fix is in: `CMakeLists.txt` now sets `dsp_ldr_header` before
`kernel_source_deps`, the checked-in `cpu/src/resources/bfin_ldr.h` is gone,
and the build rejects it if it comes back. `bfin_ldr_len` is 44,932, the
depfile names `build/generated/resources/bfin_ldr.h`, and `kernel.bin` grew
from 1,059,857 to 1,094,181 bytes, exactly the 34,324-byte difference between
the two loaders.

`bootloader-mess` waits on `_dsp_spi_wait_boot_ena()` around each byte of the
transfer; our `dev_dsp_spi_boot` has that wait commented out and sends the
whole buffer in one blocking call. One of the two is wrong for the BF523, and
the board will say which.

Done when a scope or the DSP handshake shows the 44,932 bytes arriving and
the DSP reaches its ready message.

## 2. Close the loop seam

A looped head wraps at `head->frames`, not at `head->end`
(`common/apps/electribeos/eos_sample_bank.c:246-249`), so a trimmed loop
plays one frame of the tail at its seam. The same read path computes a far
position below the loop start: `start - ((start - pos) % span)` at
`:225-230`; any nonzero remainder lands below `start` instead of above
`end`. That read is public, not the voice path, but the seam is audible.

Done when a head with a 4..12 loop inside a 16-frame sample reads `start`
for the second half at the seam, a non-divisible span lands inside
`[start, end)`, and both have tests.

## 3. Erase a slot that has only a backup

`eos_storage_erase` removes the pattern first and returns `E_IO` when that
fails (`cpu/src/apps/electribeos/eos_storage.c:324`). FatFS returns
`FR_NO_FILE` for a missing pattern, so a slot with a backup and no pattern
cannot be erased. If the pattern goes but the backup remove fails at
`:340-342`, recovery restores the erased pattern at the next mount. The RAM
backend hides this because it reports success for a missing file
(`test/test_eos.c:1191-1207`).

Done when erase tolerates a missing pattern and removes or repairs the
backup, and a test backend that returns a missing-file error proves both
orders.

## 4. Take the float arithmetic down

17.5% of a block is float (316,160 instructions at 32 voices) and the DSP has
no FPU, so each of those is library code on the target. The envelopes
(`_amp_stage` and the pitch and filter stages) and the filter state
(`_filter`) are the places to convert to fixed point, in that order. Keep one
conversion per stage, not one per operation.

The sampler's read is no longer one of these: a prepared head took it from 81
instructions a frame to 46, and what is left is mostly the call to
`eos_sample_head_next` and the interpolation itself, not arithmetic worth
converting.

Done when the instruction count at 32 voices is under the 1.07 million cycle
budget in the document's model, with the render tests still passing at the
same pitch and envelope shapes.

## 5. Table the last control rate library calls

128 `powf`-class calls a block remain at idle, in `_apply_cutoff`
(`30 * 1000^cutoff`) and `_note_hz` (`440 * 2^(n/12)`), plus a `sqrtf` for the
filter's stability limit. A 1024 entry exponential table with interpolation,
indexed by cutoff or note, removes them; the sine table already in the engine
shows the shape of the change.

Done when a `BENCH_VOICES=0` count shows no `powf` in the profile and the
filter sweep test still tracks the measured cutoff. The `system23` branch's
`cpu/src/apps/system23/lookup_tables.h` has a 12-TET note table in Q16.16
fixed point, which covers the `_note_hz` half.

## 6. Put it on a board

Nothing in this repository has run on an Electribe 2. The firmware links now:
`./build.sh firmware` produces a 1,094,181 byte `build/kernel/kernel.bin` and a
44,932 byte `build/dsp/boot.ldr`. The images have never been flashed and the
two assumptions the whole budget rests on (a 400 MHz clock, one instruction
per cycle) have never been timed. OpenOCD and the debug presets are there for
the rest.

The task plane is part of this: `knl_tasks.c` starts the panel, display and
DSP tasks and `usr_main` pumps the events they post, and none of it has run.
The panel task polls on a 4 ms ceiling because `dev_mcu` raises no receive
notification; replacing that with a notification is part of the same boot.
The first boot log should say whether the scheduler starts at all, whether the
startup task deletes itself cleanly, and whether the panel task's packets
arrive in the user task. The priority comment also disagrees with the
constants (`KNL_PRIO_DSP=5` is above `KNL_PRIO_PANEL=4`); fix the comment or
the numbers when the first log is read.

Before the SBL is on the device, the old branches run a kernel from RAM:
`deploy.sh` builds a module and calls
`hacktribe/scripts/execute_freetribe.py cpu/build/cpu.bin`. That needs
Hacktribe installed first, but it is a way to see this kernel run without
flashing sector 0. It has not been tried with our `kernel.bin`.

Done when a boot log comes back over serial, the DSP reports its start up
version handshake, and a measured loop replaces the two assumptions in
`ELECTRIBEOS.md`.

## 7. SD card, on the card

FatFS is wired up and the file formats have host tests, but every storage
path has only been exercised against a stream backend. The card's timing,
the block size and the write pattern are all unknown.

Done when a pattern saves, loads and survives a power cycle on hardware, and
a WAV imports.

## 8. MIDI, and the card over USB

The USB stack and the MIDI parser exist in the kernel; nothing drives them
from the sequencer yet, and thread stack depths on the ARM side were chosen
without a measurement of the deepest call path. `svc_usb.c` is three stubs
that return `false` (`svc_usb_ready`, `svc_usb_mounted`,
`svc_usb_init_failed`) and the task it describes is never created, so the
"filesystem through USB" the user asked for does not exist at all.

It is two jobs, and they are different: USB MIDI is the device class the
panel already speaks, and a mass storage class export is a second way to
reach the same FatFS volume. For the second, the shape is: TinyUSB's MSC
device class over the bootloader's controller, a read/write window into the
card's sectors that takes `knl_fs_lock` for the length of a transfer, and
FatFS unmounted from the kernel side while the host owns it - two writers on
one FAT volume corrupt it, which is why this has to be a mode the user
enters, not a background service. A second `FATFS` object mounted on the USB
volume is *not* the design. `enorrmann/dev-usb` has a mass storage app on the
raw AM1808 controller (`cpu/src/apps/usbstorage/usbstorage.c`); read its
mount, unmount and sector-window order before writing ours. The `usbr24` app
in the same branch is a vendor-specific bulk device, not USB audio.

The DSP request timeout is wired (`dev_dsp_guard`): 100 ms without a reply
and the state machine aborts the DMA channel. Like everything else here it
has only run on the host, and 100 ms is a judgement, not a measurement - the
first boot log should say how long the DSP actually takes to answer.

Done when a host mounts the card while the ElectribeOS is in USB mode, writes
a WAV, and the ElectribeOS sees it after leaving USB mode; and notes arrive
from a controller into the live ring. The stack part needs
`INCLUDE_uxTaskGetStackHighWaterMark` set to 1
(`cpu/src/kernel/system/rtos/FreeRTOSConfig.h:656`); it is 0 now, so the boot
log can print each task's mark only after that change.

## 9. Sample streaming

Samples live in a fixed arena; the bank caches what fits. Streaming from SD
inside the render path is not possible, so the policy for what is resident
and what is reloaded belongs in a pre-roll step. `enorrmann/dv-sdcard-ipc` has
a DSP module that moves sample blocks from a CPU buffer into an SDRAM ring
over `dev_cpu_ipc_transfer()`; its callback was never observed to fire, so
read it as a prototype, not a design.

Done when a kit larger than the arena plays without a dropout in a recorded
pass.

## 10. Make the bootloader build

`cmake --build build --target bootloader` stops before it compiles: the
source list names `cpu/src/kernel/service/svc_delay.c`, which is gone, and
`main.c` calls `dev_delay_init` and `dev_delay_block_us` while
`cpu/src/kernel/device/dev_delay.c` is not in the list. The Docker and CI
jobs build only `kernel` and `dsp`, so nothing has produced a bootloader
image.

Done when `build/bootloader/bootloader.bin` builds, its size passes the
linker's 128 KiB boot-section asserts, and CI builds the target.

## 11. Power on into the kernel

The bootloader always opens its SD file browser. "Boot from flash" is an
item the user selects, and `main` has no timer, so every power-on needs a
button press before the kernel can start.

Done when a power cycle reaches the kernel and the DSP handshake with no
input, and one named control held at power-on stops in the browser.

## 12. Check the image before it runs

`kernel.bin` ends in a 64 byte trailer (`FTKERNL1`, a version, the payload
size and the first 32 bits of its SHA-256) written by
`cmake/kernel_bin_checksum.cmake`. Nothing reads it: "Boot from flash"
copies 2 MiB from flash address 0x20000 to 0xC0000000 and jumps, and
`program_loader.c` accepts only ELF and KORG VSB files, so the build output
cannot be booted from the card either. The `bootloader-mess` branch has
`service/boot_image.c`, which classifies exactly these formats; its
`boot_image.h` names the sizes: a 256-byte VSB header, a 2 MiB factory
payload and a 64-byte `FTKERNL1` trailer.

Done when the handoff verifies the trailer and refuses a bad image with a
message, and the file browser boots `build/kernel/kernel.bin` from SD.

## 13. Survive a bad install

`install_sbl_to_flash` builds a 128 KiB AIS block and writes it over flash
address 0 with a 16-bit checksum and three retries; `flashio_write_safe`
keeps a DDR copy to repair a failed write. DDR does not survive power loss,
so a power cut inside the write can leave the bootloader itself corrupt.
DFU staging and kernel writes have the same window. `bootloader-mess` also
has `verify_bootsection()`: it reads 128 KiB back from flash into DDR and
accepts the section when the 16-bit sum is zero. Our installer writes and
retries but never reads back.

Done when an install interrupted at three points still starts, or the
device has a second boot slot to fall back to, with the recovery steps
written down.

## 14. Watch the running kernel

`per_timer2_service_watchdog()` exists in
`cpu/src/kernel/peripheral/per_timer2.c` and has no caller. A task deadlock,
or a kernel that never reaches its loop, leaves the device hung with the
power on. The stack overflow hook
(`cpu/src/kernel/system/rtos/freertos_heap.c:14-22`) disables interrupts and
spins forever with no message, so the likely failure would not say what
caused it.

Done when the kernel starts the watchdog and an idle hook feeds it, a
deliberate hang resets within a measured time, a deliberate stack overflow
names its task through `fatal_error`, and a measured render and control run
does not reset.

## 15. Start from a known memory state

`boot_sanitize_ddr_and_caches()` in `cpu/src/bootloader/cmd/handoff.c` is
inside `#if 0`, so the kernel starts with whatever the bootloader, the
previous program and the DFU staging left in DDR. Only the caches are
cleaned.

Done when a warm reset leaves no stale data behind, or the code says why
the sanitise step is not needed.

## 16. Count the control events the queue drops

The panel, DSP and MIDI API call `knl_post_user_event()` and cast the result
to void (`svc_panel.c:527`, `svc_dsp.c:543/573/597`,
`cpu/src/api/freetribe.c:376`); the queue depth is
`KNL_USER_EVENT_QUEUE_LENGTH` (`knl_tasks.h`), so a full queue loses a knob,
button or note event with no count. Done when drops are counted and logged,
or the producer waits for room.

## 17. Split the host suite by concern

`test/test_eos.c` is 3,985 lines: engine, play head, storage, protocol and
sample bank checks in one file. A failure should point at its area, and two
changes should not merge in the same file.

Done when the suite is split by concern, the 1034 checks and 167 render
checks are unchanged, and `make -C test` still runs every file.

## 18. Split the DSP engine by concern

`dsp/src/modules/electribeos/electribeos.c` is 1,643 lines and holds voices,
oscillators, filter, envelopes, effect hookup and the sequencer clock. It is
the file every DSP change touches, so a bug fix and a feature cannot land
without a conflict.

Done when each concern has its own source file with a stated boundary, the
render checks are unchanged, and the instruction count at 32 voices moves by
less than the run-to-run spread.

## 19. Split the ARM product file by concern

`cpu/src/apps/electribeos/electribeos.c` is 776 lines: panel callbacks,
sample import, save and load, and the boot sequence. The boot path has never
run, so it should not share a file with the menus.

Done when the boot sequence, the sample import and the panel handling are
separate files, and the host checks and the kernel link are unchanged.

## 20. Two effects from the system23 branch

The branch has `dsp/src/modules/system23/fx/ott.c` and
`schroeder_reverb.c`. Both are `fract32`, so they follow the no FPU rule. Its
OTT is an envelope-follower compressor with a different character from ours,
and the reverb is a comb and allpass pair that may be cheaper than the plate
and hall.

Done when each is a selectable effect, the render suites check its output,
and the cost table in `ELECTRIBEOS.md` has measured numbers for both.

## 21. Keep the documents true

Every increment ends with `README.md`, `ELECTRIBEOS.md` and
`ELECTRIBEOS-CONTROLS.md` matching the code, every number traceable to a
measurement in this repository, and every assumption labelled as one.
