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
- [ ] A melody is recorded from the pads and plays back on the selected
      part.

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

Every increment ends with `README.md`, `ELECTRIBEOS.md`,
`ELECTRIBEOS-CONTROLS.md` and `usermanual.md` matching the code, every
number traceable to a measurement in this repository, and every assumption
labelled as one.

---

## Product gap register from the user manual

`usermanual.md` is the design contract for the whole instrument. Writing it
exposed these gaps. They are numbered `M1` to `M24`, and the manual uses the
same numbers. This is the product backlog, not the release order above;
the manual's first fix order is `M3`, `M1`, `M2`, `M12`, `M11`.

- [ ] **M1 Live record and note entry.** `RECORD` only sets a flag and an
  LED (`eos_ui.c:817-819`, `electribeos.c:322`). Every step is fixed to note
  60, velocity 100 and gate 200 (`eos_ui.c:951-963`). Done when
  `RECORD` + `PLAY` writes pad notes at the nearest step with the pad's
  velocity, and a step's note can be changed without retyping the pattern.

- [ ] **M2 Step detail, focus and lock feedback.** The model stores note,
  velocity, gate, probability, ratchet, micro timing and tie
  (`eos_seq.h:42-63`), but the UI has no screen for them and no visible
  focus. A knob writes a lock whenever a step is focused, even with
  `RECORD` off (`eos_ui.c:196-280`). Done when the detail screen edits all
  eight fields, the focused step is visible, and the display says `LOCK
  EDIT` while that step takes a lock.

- [ ] **M3 Screen framework.** The paint function has three screens
  (`electribeos.c:336-383`): the scene name, the scene name editor and the
  performance controls. Save, load, sample and tap results go to the serial
  console (`electribeos.c:448`, `:700-720`). Done when there is a status
  row, a parameter overlay, a dialog stack and panel error messages, with
  host tests for the exact text.

- [ ] **M4 Part editor entry and page map.** `ENTER` copies the part
  (`eos_ui.c:785-790`); the editor is reached with `KEYBOARD`. Page 1 in the
  code does not follow the printed knob labels (`eos_ui.c:64-115`). Done
  when `ENTER` opens the part, page 1 matches the labels, the display names
  every knob, `SHIFT` + `PART_PREV` renames it, `SHIFT` + `PART_ERASE`
  initialises it, and page, rename and init tests exist.

- [ ] **M5 Encoder roles.** `OSC` changes only OSC1 type modulo 8, `FILTER`
  changes cutoff, `MOD` changes OSC2 detune, and `MAIN` and `INSERT` do
  nothing (`electribeos.c:568-590`). Encoder LEDs are never set. Done when
  the five encoders do what section 2.2 says and the moved encoder lights.

- [ ] **M6 Oscillator controls.** `FM RATIO`, `OSC1 PHASE` and `OSC3 MODE`
  are stored but never read; the noise oscillator ignores pitch and shape;
  Karplus ignores pitch, detune and glide; `WAVE` has no table selection
  (`electribeos.c:1140-1246`). Done when each control in chapter 5 changes
  the output, and the cost table still fits the 1.07 million cycle budget.

- [ ] **M7 Filter models.** All seven models are output variants of one
  state variable core, `DRIVE` and `KEYTRACK` are never read, and only
  `LPF`, `HPF` and `BPF` have keys (`electribeos.c:1248-1331`). Done when
  all seven are selectable and drive, keytrack and the ladder and comb
  characters are measured.

- [ ] **M8 LFO type, depth, sync and retrigger.** LFO1 is always a sine and
  LFO2 always a triangle; type and depth are ignored (`electribeos.c:554-622`).
  A second LFO implementation in `eos_engine.c:700-760` is dead. Done when
  all six shapes, depth, tempo sync, retrigger and fade work, and the dead
  implementation is removed.

- [ ] **M9 Matrix editor and destinations.** Only cutoff, OSC1 pitch and
  amp level are applied; `PITCH EG` is never filled into the source array,
  and there is no editor (`electribeos.c:554-640`). Done when eight slots
  can be edited, the table in section 8.2 reaches the DSP, and one test per
  destination shows the change.

- [ ] **M10 Effect split, labels and parameters.** The insert path silently
  passes time based effects (`eos_fx_engine.c:365-370`); several A, B and C
  labels do not match the DSP; `MFX SEND` is never read. Done when inserts
  offer only the six shaping effects, every label in section 9.2 has an
  effect, the per part send works, and delay times sync to tempo.

- [ ] **M11 Sample manager.** Import is hidden on `SHIFT` + `WRITE`, only
  OSC1 can play a sample, the registry update stops every sample voice, and
  loop modes and loop points are incomplete (`electribeos.c:600-760`,
  `eos_sample_bank.c`). Done when the manager in chapter 13 imports,
  auditions, trims, assigns and deletes samples, and a missing WAV is a
  visible error.

- [ ] **M12 Pattern browser and storage commands.** Occupancy is not shown,
  `WRITE` from `PERFORM` overwrites the last browsed slot (slot 1 at boot),
  load failure is silent, `erase` has no caller, and slots 250 to 255 can
  enter a chain (`eos_ui.c:1044-1052`, `electribeos.c:443-478`). Boot does
  not load a pattern. A corrupt file used to reset the live pattern to
  defaults; `eos_storage_load_pattern` now parses into a scratch copy and
  swaps only on success. Done when the browser shows occupancy, every
  command in section 11.2 works with a confirmation, errors are on the
  panel, boot loads pattern 1 or the last pattern, the slot range is
  clamped, and a corrupt load test pins the live pattern.

- [ ] **M13 Scene solo, trim and fade.** Solo and trim are stored but never
  applied; the fade is fixed at four steps; the manual says 8 scenes while
  `ELECTRIBEOS-CONTROLS.md` says 16 (`eos_scene.c`, `electribeos.c:175-207`).
  Done when solo and trim edit and sound, the fade time is adjustable, and
  every document says 8.

- [ ] **M14 Tempo, swing, metronome and count in.** There is no BPM display
  or numeric entry, tap accepts 3 seconds while the constant says 2, swing
  defaults to 50 and delays every odd step, and there is no metronome or
  count in (`eos_ui.c:38-43`, `eos_seq.c:296-299`). Done when tempo is visible
  and settable, swing defaults to straight, and the metronome and count in
  are audible with a measured latency.

- [ ] **M15 MIDI, USB and settings.** There is no MIDI clock, no channel
  editor, no program change handler, no settings file, and `svc_usb.c` is
  stubs (`svc_usb.c:69-85`). Done when chapter 14 works and settings survive
  a power cycle.

- [ ] **M16 Chain ownership and dirty handling.** The chain lives inside
  each pattern, so loading the next pattern replaces it; a chain load can
  discard unsaved work; entries 250 to 255 are allowed
  (`eos_chain.c:60-105`, `eos_ui.c:194-205`). Done when a set owns its
  chain, a dirty load asks first, and the slot range is clamped.

- [ ] **M17 Touch strip and performance controls.** `XY_PAD_EVENT` is never
  registered, pad velocity is not shaped, and `CHORD` and `GATE_ARP` have
  no LED (`electribeos.c:165-168`, `eos_ui.c`). Done when the strip controls
  mod depth and speed, the velocity curve works, and both buttons show their
  state.

- [ ] **M18 Voice and audio correctness.** Amp release is always 100 ms,
  `MONO` and `LEGATO` are identical, glide works only on slide steps, pan
  centre is -6 dB, the master bus is scaled by 0.25 and hard clipped, and
  the table defaults differ from the DSP defaults (`electribeos.c:1064-1073`,
  `eos_param.c`). Done when each behaviour matches the manual and is
  measured.

- [ ] **M19 Sequencer data limits.** The lock ring holds 64 entries but a
  step can need 128, negative micro timing is clamped to zero, part length
  only grows, and probability, ratchet and tie have no input
  (`eos_lock.c:151-158`, `eos_seq.c:301-318`, `eos_ui.c:959-963`). Done when
  the limits match section 10, negative micro plays early, and length can
  shrink.

- [ ] **M20 Dead code and file splits.** `eos_engine.c` is a second
  sequencer, voice pool and LFO implementation with a song bug; nothing
  calls it. The DSP engine is 1,643 lines, the ARM app 776 and `test_eos.c`
  3,985. Done when the duplicate is gone, the suite is split (item 17), the
  DSP engine is split (item 18), the ARM app is split (item 19), and the
  check counts and instruction counts hold.

- [ ] **M21 Undo, dirty indicator and auto save.** There is no undo, no
  visible unsaved mark, and no auto save; a chord load can discard work
  without a sign. Done when the status row shows dirty, `SHIFT` + `EXIT`
  reverts the last edit or the manual says there is no undo, and a power
  loss loses at most the current pattern.

- [ ] **M22 Self contained pattern and sample export.** A pattern stores
  sample slot numbers, not samples; `.eosproj` is defined but unused;
  copying a pattern to another card without the WAVs loses its sound
  (`eos_patch.h:53`). Done when a collect command copies the referenced
  WAVs and the card can be moved without surprises.

- [ ] **M23 Host tests for screens and workflows.** The UI tests cover the
  layer state, not the text, the dialogs or the sample manager. Done when
  every mockup in the manual has a text test, every workflow in section 16
  has a host test, and the display renderer is checked against the 18 by 6
  grid.

- [ ] **M24 Missing instrument models.** The engine type enum has `DRUM`
  but no drum model, and there is no unison or supersaw option
  (`eos_patch.h`). Done when a drum part and a unison stack are selectable,
  or the manual says why they are out of scope for the target budget.

