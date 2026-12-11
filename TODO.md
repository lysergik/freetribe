# TODO — detailed engineering ledger

Status: historical detail and defect archive
Owner: integrator
Last reviewed: 2026-12-10

This file is not the order of work. The only order is
[`docs/ROADMAP.md`](docs/ROADMAP.md); active claims are in
[`docs/TASKS.md`](docs/TASKS.md); the evidence ledger is
[`docs/STATUS.md`](docs/STATUS.md).

The numbered items, `M` register and `R` register below are kept because they
contain useful engineering detail and acceptance notes. They are historical
labels, not a second roadmap. Do not add a new order here, and do not copy a
status claim from here into another document.

Workspace names in this ledger are the old layer names. The current model is
`PERFORM`, `SEQUENCE`, `SOUND` and `LIBRARY`, with `SCENE` and `SYSTEM` as
overlays; `docs/UI.md` owns the transition table. Treat `PERFORMANCE`, `PART`,
`SEQ`, `PATTERN` and `SAMPLE` here as historical aliases.

Each item says why it existed and what made it done; a number without a
measurement behind it does not belong in this file.

## Fixed counts and names

The authorities own these; this file only uses them:

- 8 scenes per pattern (`EOS_SCENE_COUNT` in `eos_proto.h`), see
  `usermanual.md` chapter 12 and `ELECTRIBEOS-CONTROLS.md`, SCENE overlay.
- 32 voice slots, about 14 inside the budget; see Voice budget below and
  `docs/STATUS.md`.
- Workspaces `PERFORM`, `SEQUENCE`, `SOUND` and `LIBRARY`, with `SCENE` and
  `SYSTEM` overlays (`docs/UI.md`).
- Status words from `docs/README.md`; evidence only in `docs/STATUS.md`.

Older entries below use the names of their time (`PART`, `SEQ`, `PATTERN`,
`SAMPLE`, `PERFORMANCE`). Read those as history, not as a second contract.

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
- [ ] MIDI notes arrive from a controller, and a CC or NRPN changes a
      parameter.
- [ ] A melody is recorded from the pads and plays back on the selected
      part.
- [ ] A song plays through its entries and survives a power cycle.
- [ ] A cold boot succeeds 100 times in a row, with every failure logged on
      the panel.
- [ ] One pattern plays for one hour at the measured voice count with no
      dropout.
- [ ] A card pull during save or playback leaves the project loadable, the
      selected pattern playing, and every used sample found.
- [ ] The panel shows a boot log and a panic screen when start fails.
- [ ] A full 128 by 64 frame renders in under 16 ms and a full dirty frame
      flushes in under 32 ms.

The ordered list below is the historical engineering record. The current
order and the release gates are in `docs/ROADMAP.md`.

## Voice budget

The engine has 32 voice slots. The current 48 kHz model fits about 14 voices
at the 400 MHz and one instruction per cycle assumptions in `ELECTRIBEOS.md`.
`R17` owns the final cap. The cost gates in `R13`, `R14` and `R16` use that
cap, not 32. A 32 voice run is a stress test, not a shipping claim.

## Scope guard

Until the P0 gates pass, do not add these:

- A 32 voice shipping claim. The cap is in Voice budget; 32 slots are a
  stress test.
- Unison, supersaw, audio recording, sample streaming or a plugin host.
- Colour UI, cloud, an undo history, or more than 250 patterns, 32 songs
  and 64 sample slots.
- New effects before the current insert and master effects are correct.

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

The generated `bfin_ldr.h` is `const`, and `dev_dsp_spi_boot` now takes
`const u8 *`, so the kernel syntax pass can parse `svc_dsp.c` without a
discarded-qualifier error. `test/stubs/bfin_ldr.h` stands in for the
generated image when no firmware build has run; it is never linked.

Done when a scope or the DSP handshake shows the 44,932 bytes arriving and
the DSP reaches its ready message.

## 2. Close the loop seam — done

A looped head wraps at `head->frames`, not at `head->end`
(`common/apps/electribeos/eos_sample_bank.c:246-249`), so a trimmed loop
plays one frame of the tail at its seam. The same read path computes a far
position below the loop start: `start - ((start - pos) % span)` at
`:225-230`; any nonzero remainder lands below `start` instead of above
`end`. That read is public, not the voice path, but the seam is audible.

Done when a head with a 4..12 loop inside a 16-frame sample reads `start`
for the second half at the seam, a non-divisible span lands inside
`[start, end)`, and both have tests.

**Done.** `eos_sample_head_next` wraps the interpolation partner at
`head->end`, and the below-start remainder lands at `end - rest`.
`test_sample_loop_seam` covers the 4..12 seam and a 100..106 loop with a
non-divisible span.

## 3. Erase a slot that has only a backup — done

`eos_storage_erase` removes the pattern first and returns `E_IO` when that
fails (`cpu/src/apps/electribeos/eos_storage.c:324`). FatFS returns
`FR_NO_FILE` for a missing pattern, so a slot with a backup and no pattern
cannot be erased. If the pattern goes but the backup remove fails at
`:340-342`, recovery restores the erased pattern at the next mount. The RAM
backend hides this because it reports success for a missing file
(`test/test_storage.c:279-287`).

Done when erase tolerates a missing pattern and removes or repairs the
backup, and a test backend that returns a missing-file error proves the
missing-pattern order while a failed backup remove proves the live-pattern
order.

**Done.** Erase removes the backup before the pattern, so a failed backup
removal leaves the live pattern. A missing pattern is tolerated when
`exists` says it is gone. The call holds the storage lock; an atomic backend
without `exists` is refused. The RAM backend has a `FR_NO_FILE` mode; the
storage tests cover backup-only erase, a failed backup removal with the live
pattern, lock release, and the refusal.

## 4. Take the float arithmetic down — blocked on target measurement

17.6% of a block is float (314,210 instructions at 32 voices) and the DSP has
no FPU, so each of those is library code on the target. The envelopes
(`_amp_stage` and the pitch and filter stages) and the filter state
(`_filter`) are the places to convert to fixed point, in that order. Keep one
conversion per stage, not one per operation.

The sampler's read is no longer one of these: a prepared head took it from 81
instructions a frame to 46, and what is left is mostly the call to
`eos_sample_head_next` and the interpolation itself, not arithmetic worth
converting.

Done when a target measurement shows the fixed point stages pay for
themselves, with the render tests still passing at the same pitch and
envelope shapes. The 1.07 million host count is a proxy; no fixed point
stage has met it.

**Isolated and measured.** Q31 envelopes and the Q12 filter state pass the
168 render checks, but neither stage pays on the host at 32 voices. Five
runs each:

| Variant | 32 voice runs | Median | Float |
| --- | --- | --- | --- |
| Baseline | 1,787,715..1,788,035 | 1,787,853 | 314,210 |
| Q12 filter only | 2,054,207..2,054,277 | 2,054,228 | 298,018 |
| Q31 envelopes only | 1,797,767..1,798,253 | 1,797,946 | 318,946 |
| Combined | 2,064,186..2,064,335 | 2,064,234 | 302,754 |

Float counts are single profiles: baseline at 1,787,897, filter at
2,054,263, envelopes at 1,798,070, combined at 2,064,316.

The filter is the only target candidate: it removes 16,192 float
operations, so at 5 cycles per float operation the break-even is about
16.5 cycles per float operation. The envelopes are rejected: they raise
both the host count and the float count. The combined variant is not a
candidate. The closed filter RMS moved to 0.00116 against the 0.00379 test
bound, so the response is not identical. Item 4 is blocked on a target
measurement of the archived Q12 filter patch. The Q31 envelope and combined
experiments are archived as rejected evidence; all three experiment branches
have been deleted.

## 5. Table the last control rate library calls — done

128 library calls a block remained at idle. `_apply_cutoff`
(`30 * 1000^cutoff`), `_note_hz` (`440 * 2^(n/12)`) and the control rate pitch
scale were the ones this item could remove, plus a `sqrtf` for the filter's
stability limit. A 1024 entry exponential table with interpolation, indexed
by cutoff or note, removes them; the sine table already in the engine shows
the shape of the change.

Done when a `BENCH_VOICES=0` count shows no `powf` in the profile and the
filter sweep test still tracks the measured cutoff. The `system23` branch's
`cpu/src/apps/system23/lookup_tables.h` has a 12-TET note table in Q16.16
fixed point, which covers the `_note_hz` half.

**Done.** `eos_dsp_tables.c` (114 lines) fills `g_cutoff_g`,
`g_filter_limit`, `g_note_ratio`, `g_octave_scale` and `g_pitch_scale` once
in `module_init`; `eos_dsp_tables.h` (75) declares them, about 16 KB in all.
The one-time fill is 3,106 `powf` calls; its start-up cost on the Blackfin is
not measured.
`eos_dsp_apply_cutoff` reads the cutoff and limit tables, `eos_dsp_note_hz`
interpolates the note table, and the DSP pitch scale is a table read. The
idle block is 279,982 instructions (median of five, 279,904..280,005)
against 285,200 (median of five, 285,143..285,311), 5,218 lower, 1.83%. The
32 voice block is 1,787,807 (median of five, 1,787,759..1,788,029) against
1,806,278 (median of five, 1,806,260..1,806,526), 18,471 lower, 1.02%. The
idle profile's libm calls fall from 128 to 32; the 32 that remain are `sinf`
in `_modulate` for the LFOs, and a wrapper trace shows that every `powf`
call in the run is the one-time table fill. The 168 render checks,
including the filter sweep, still pass; the pitch table's edges are pinned
to `eos_mod_pitch_scale` by a host check. The note table's worst relative
error is 5.09e-8 in a host model of the same arithmetic. It lands before
item 4 because it is independent and measurable; item 4 is the larger fixed
point conversion. Nothing here has run on target, and the Blackfin link is
not built on this machine.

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

`cmake --build build --target bootloader` used to stop before it compiled:
the source list named `cpu/src/kernel/service/svc_delay.c`, which is gone,
and `main.c` calls `dev_delay_init` and `dev_delay_block_us` while
`cpu/src/kernel/device/dev_delay.c` was not in the list. Both names are fixed
in `CMakeLists.txt`: `dev_delay.c` is in and `svc_delay.c` is out. This
machine has no `cmake` or `arm-none-eabi-gcc`, so the fix has not been built.
The Docker and CI jobs build only `kernel` and `dsp`, so nothing has produced
a bootloader image yet.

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

## 16. Count the control events the queue drops — done

The panel, DSP and MIDI API call `knl_post_user_event()` and cast the result
to void (`svc_panel.c:527`, `svc_dsp.c:543/573/597`,
`cpu/src/api/freetribe.c:376`); the queue depth is
`KNL_USER_EVENT_QUEUE_LENGTH` (`knl_tasks.h`), so a full queue loses a knob,
button or note event with no count. Done when drops are counted and logged,
or the producer waits for room.

**Done.** `knl_post_user_event` counts every refusal from a full queue in a
critical section; `knl_user_event_drops()` returns the exact total. The first
refusal and every 64th one are logged with `DLOG`, so a queue that stays full
cannot flood the console. `test/test_uevent.c` runs the real `knl_tasks.c`
against a fake FreeRTOS queue: it fills all 32 slots, proves the next post is
refused, counts 64 refusals, checks both log lines and the count in each,
proves a pump runs at most `KNL_USER_EVENT_MAX_PER_PUMP`, drains all 32
events, and shows that a bad handler or an oversized payload is refused but
is not counted as queue pressure. The test also runs under ASan and UBSan.
It is single-threaded: the exact count under two producers rests on the
port's critical section, not on a measurement. The count is not on the panel
yet; that belongs to the diagnostics page in `R12`. Nothing here has run on
target.

## 17. Split the host suite by concern — done

`test/test_eos.c` was 3,985 lines: engine, play head, storage, protocol and
sample bank checks in one file. It is now the entry point; `test_host.c`
holds the shared check counter and `test_host.h` the shared headers. One file
per concern holds the checks: `test_seq.c` for the sequencer, playhead, locks
and chains, `test_engine.c` for voices, effects and modulation,
`test_sample.c` for the sample bank, arena and WAV import, `test_storage.c`
for storage and patch sync, `test_ui.c` for the panel and display, and
`test_proto.c` for the shared block ABI, publisher, patch file, live ring and
DSP guard.

**Done.** A failure now prints its file and line. The 1055 checks in the
`test_eos` binary and 61 queue checks are unchanged (1116 total), the
render checks are untouched, and `make -C test` runs every file. The split moved existing code
without changing a check; nothing here has run on target.

## 18. Split the DSP engine by concern — done

`dsp/src/modules/electribeos/electribeos.c` was 1,643 lines and held voices,
oscillators, filter, envelopes, effect hookup and the sequencer clock. It was
the file every DSP change touched, so a bug fix and a feature could not land
without a conflict.

Done when each concern has its own source file with a stated boundary, the
render checks are unchanged, and the 32 voice instruction count does not
increase by more than the run-to-run spread.

**Done.** The module is now `electribeos.c` (357 lines: the per frame
render loop and the playhead), `eos_dsp_env.h` (149: the amp, filter and
pitch envelope stages as macros), `eos_dsp_module.c` (185: the module API
and the patch defaults), `eos_dsp_clock.c` (230: shared block sync,
modulation and parameter locks), `eos_dsp_voice.c` (465: allocation, start,
release and trigger), `eos_dsp_params.c` (194: parameter cache, cutoff and
note frequency), `eos_dsp_fx.c` (85: effect objects and setup) and
`eos_dsp_osc.c` (57: the sine table). The per sample filter and oscillator
shapes have their own files too: `eos_dsp_filter.h` (79) and
`eos_dsp_osc.h` (210), compiled into the render unit because a cross file
call per voice per frame changes the measured count. `eos_dsp.h` (238)
holds the shared types and state.

The envelope stages are macros, not functions: a function boundary per
voice per frame added 11,983 instructions at 32 voices with forced
inlining (median 1,818,261 against 1,806,278, measured before the control
rate tables). The macros expand in `_render` and keep the count. They
depend on `_render`'s `eos_env_voice_done` label and its `part` and
`pitch_scale` locals; the header states the contract. The 168 render
checks and the host checks pass. The 32 voice block is 1,787,866
instructions, the median of a second five run set from 1,787,649 to
1,787,956; that is 13 above the 1,787,853 baseline and inside the roughly
300 instruction spread. The first set measured 1,787,802, so the exact
figure moves between runs. Float is 314,210, unchanged. The earlier split
moved the block from 1,810,701 to 1,806,278, and item 5 took it to
1,787,807. Nothing here has run on target, and the Blackfin link is not
built on this machine.

## 19. Split the ARM product file by concern — done

`cpu/src/apps/electribeos/electribeos.c` was 776 lines: panel callbacks,
sample import, save and load, and the boot sequence. The boot path has never
run, so it should not share a file with the menus.

Done when the boot sequence, the sample import and the panel handling are
separate files, and the host checks and the kernel syntax pass are
unchanged. The cross link is checked when the toolchain is available.

**Done.** `electribeos.c` (276 lines) owns the live state, the boot
sequence, the run loop and publishing. `eos_app_panel.c` (393 lines) holds
the four panel callbacks, the parameter send, and the LED and display
painting. `eos_app_sample.c` (222 lines) holds the WAV import and the IPC
and file helpers it uses. `eos_app.h` is app-private and shares the six
pieces of live state the files need. The 1055 + 61 host checks, the 168
render checks, `make -C test syntax` and `kernel_syntax` are unchanged. No
cross toolchain is on this machine, so the kernel link is not re-run; the
build discovers the app sources by directory. Nothing here has run on
target.

## 20. Two effects from the system23 branch

The branch has `dsp/src/modules/system23/fx/ott.c` and
`schroeder_reverb.c`. Both are `fract32`, so they follow the no FPU rule. Its
OTT is an envelope-follower compressor with a different character from ours,
and the reverb is a comb and allpass pair that may be cheaper than the plate
and hall.

Done when each is a selectable effect, the render suites check its output,
and the cost table in `ELECTRIBEOS.md` has measured numbers for both. It is
blocked by the scope guard until the current insert and master effects are
correct, and its reverb source is only a commented sketch.

## 21. Build the visual UI shell — shell wired, data placeholders

The manual now defines a real instrument screen: a header, a body and a
footer; a 3 by 5 font at 1x; a part grid; eight parameter cells; a step
grid; waveform and envelope drawings; and modal dialogs (`usermanual.md`
chapter 3). The current display paints three text screens, and every message
goes to the serial console.

Build it in this order:

1. `eos_gfx`: clipping, pixel, line, box, fill, invert, bitmap, 3 by 5 text
   and 3 by 5 text at 2x. The LCD already has a 1 KiB frame buffer, so this
   is a drawing layer, not a new buffer.
2. `eos_screen`: header, footer, page dots, list, dialog and toast. One
   focus stack; `EXIT` always backs out.
3. The home grid and the parameter page. The page is generated from the
   registry in item `R10`, not from a second table.
4. The step grid, pattern browser, song list and sample waveform.

Done when the screens in chapter 3 render from the same data the engine
uses, host tests compare every screen against a 128 by 64 reference, and a
held button cannot leave a stale dialog. Nothing here is verified on the
panel yet.

**Shell wired; data placeholders.** `eos_gfx.c` draws pixels, lines, boxes,
fills, inversions, bitmaps and 1x/2x text into the 1 KiB buffer.
`eos_screen.c` owns one focus stack and draws the home, parameter, step,
pattern, song, sample, system, boot and dialog screens from the live pattern
and UI state. The panel paints the shell for PERFORM, SOUND, SEQUENCE and
LIBRARY;
the name and performance overlays show the same status row. Every screen has
the fixed status row, a knob overlay and a dialog stack. Layer keys push
their screen, `EXIT` pops the stack and moves the layer with it, and a scene
clear asks in a dialog before it changes the scene. `test_screen.c` adds 91
checks for the primitives, the stack, the status row, the knob overlay, a
dialog stack, the toast timeout, every parameter and utility page, the note
labels, and a 128 by 64 hash for each of the nine screen kinds plus the
dialog and toast. `test_panel.c` adds 65 checks for the layer mapping, the
stack walk, held keys, the modal dialog and clearing a dialog stack.
`test_actions.c` adds 105 checks for the real panel routes: the part, master,
lock, step-detail and performance knob paths, the three encoders and their
exact overlays, every save and load result, and every sample import result.
The host suite has grown since this note; the current counts are in
`docs/STATUS.md`. The render suite is separate.
The pattern browser occupancy, the system and song values, the sample header
and the boot screen now use live state or explicit unknown values. The sample
screen has no panel route yet. Nothing has run on the panel.

## 22. Keep the documents true

Every increment ends with `README.md`, `ELECTRIBEOS.md`,
`ELECTRIBEOS-CONTROLS.md` and `usermanual.md` matching the code, every
number traceable to a measurement in this repository, and every assumption
labelled as one.

---

## Product gap register from the user manual

`usermanual.md` is the design contract for the whole instrument. Writing it
exposed these gaps. They are numbered `M1` to `M24`, and the manual uses the
same numbers. This is the product backlog, not the release order above;
the manual's first fix order is `R1`, `R2`, `M1`, `M2`, `R5`, `R6`, `R9`,
`R10` and `R11`.

- [x] **M1 Live record and note entry.** `RECORD` only sets a flag and an
  LED (`eos_ui.c:817-819`, `eos_app_panel.c:108`). Every step is fixed to note
  60, velocity 100 and gate 200 (`eos_ui.c:951-963`). Done when
  `RECORD` + `PLAY` writes pad notes at the nearest step with the pad's
  velocity, and a step's note can be changed without retyping the pattern.

  **Done, host-tested.** `eos_ui_record` is one decision: it takes the layer,
  transport, focus and playhead position, and writes the step. It rounds to
  the nearer step from the frames left, follows the part length and play
  mode, and wraps at the end. `eos_ui_write_step` writes note and velocity,
  unmutes the step, gives a fresh step safe gate, probability and ratchet
  values, and keeps its locks. `KEYBOARD` records the nearest step while
  `PLAY` runs; `SEQUENCER` with the transport stopped writes the focused
  step, so a wrong note is changed without retyping the pattern. The pads
  give sixteen chromatic notes; the detail screen will widen the range
  (`M2`). `test_record.c` adds 50 checks. Nothing here has run on the panel.

- [x] **M2 Step detail, focus and lock feedback.** The model stores note,
  velocity, gate, probability, ratchet, micro timing and tie
  (`eos_seq.h:42-63`), but the UI has no screen for them and no visible
  focus. A knob writes a lock whenever a step is focused, even with
  `RECORD` off (`eos_ui.c:196-280`). Done when the detail screen edits all
  eight fields, the focused step is visible, and the display says `LOCK
  EDIT` while that step takes a lock.

  **Done, host-tested.** `EOS_SCREEN_STEP` draws the eight fields in two
  columns and inverts the selected one. `ENTER` on a focused step opens it;
  `ENTER` or `EXIT` returns. Knobs 1..8 edit note (0 is OFF), velocity,
  gate, probability, ratchet, micro timing, tie and fill. Pads set the note
  and audition it. The step grid highlights the focused step and shows
  `LOCK EDIT`; the detail header shows the lock count. `test_step.c` adds
  80 checks, including the open, edit, pad-note and return route, and
  `test_screen.c` adds 4 note-label and 3 detail checks. Note labels now
  run from C0 to G10 as the manual says; pads start at C4. `MFX_HOLD`
  copies the focused step's locks, matching the manual, since `ENTER` now
  opens the detail. The step detail is mapped to the sequencer layer, so
  `EXIT` cannot drop the workspace to `PERFORM` while the detail stays
  visible. Nothing here has run on the panel.

- [x] **M3 Screen framework.** The paint function has three screens
  (`eos_app_panel.c:122-166`): the scene name, the scene name editor and the
  performance controls. Save, load, sample and tap results go to the serial
  console (`eos_app_panel.c:249`, `eos_app_sample.c:141-218`). Done when
  there is a status
  row, a parameter overlay, a dialog stack and panel error messages, with
  host tests for the exact text.

  **Done, host-tested.** Every shell screen draws the fixed
  `S1 P01 120 PLAY B1` status row above its title; the name and performance
  text overlays use the same status line. A knob turn shows a 1.5 second
  overlay with `P<page>` and the parameter name, the full value, a ten-cell
  bar and the range. Dialogs stack up to four; the newest is visible, a full
  stack refuses another prompt and PERFORM clears the stack.
  Save and load failures, and sample import failures, open a dialog with
  exact text; success and tap use a toast. `test_screen.c` adds status,
  overlay, stack and error checks, `test_panel.c` clears a stacked dialog,
  and `test_actions.c` runs the real knob, storage and sample routes.
  Nothing here has run on the panel.

- [ ] **M4 Part editor entry and page map.** `ENTER` copies the part
  (`eos_ui.c:785-790`); the editor is reached with `KEYBOARD`. Page 1 in the
  code does not follow the printed knob labels (`eos_ui.c:64-115`). Done
  when `ENTER` opens the part, page 1 matches the labels, the display names
  every knob, `SHIFT` + `PART_PREV` renames it, `SHIFT` + `PART_ERASE`
  initialises it, and page, rename and init tests exist.

- [ ] **M5 Encoder roles.** `OSC` changes only OSC1 type modulo 8, `FILTER`
  changes cutoff, `MOD` changes OSC2 detune, and `MAIN` and `INSERT` do
  nothing (`eos_app_panel.c:354-380`). Encoder LEDs are never set. Done when
  the five encoders do what section 2.2 says and the moved encoder lights.

- [x] **M6 Oscillator controls.** `FM RATIO`, `OSC1 PHASE` and `OSC3 MODE`
  are read; the noise oscillator reacts to pitch and shape; Karplus follows
  pitch, detune and glide. `WAVE` still has no table selection because no
  control selects a table; that belongs to `R13`. Done when each control
  in chapter 5 changes the output, and the cost table still fits the 1.07
  million cycle budget.

  **Done.** `FM RATIO` scales the modulator phase from 0.5 to 8.0 times
  the carrier. `OSC1 PHASE` sets the start phase of the voice. `OSC3 MODE`
  multiplies the layer pitch by 0.5 for `SUB` and 1.4983071 for `FIFTH`,
  after pitch and detune. Noise `SHAPE` is a one pole colour and `PITCH`
  below the middle holds each white sample for up to eight frames; each
  oscillator slot has its own noise state and colour filter. Karplus takes
  its base period from OSC1 pitch and detune and divides it by the glide
  factor only while the glide moves. The render suite grew from 168 to 188
  checks, including Karplus pitch, detune and a slide. Measured at 32
  voices, median of three runs each: the M6 tree was 1,812,645
  (1,812,634..1,812,669); after the shared parameter path merged, the
  default is 1,763,457 (1,763,331..1,763,462). OSC1 noise is 1,787,627
  (1,787,565..1,787,743), 24,170 above that default; OSC1 Karplus is
  1,889,355 (1,889,287..1,889,478), 125,898 above it, about 3,930 a
  voice. `bench_dsp` gained `BENCH_OSC=noise` and `BENCH_OSC=karplus` for
  those rows. No target code ran.

  **Ported 2026-12-09.** The common/special split from the freebuff
  experiment is on the integration branch: analog, wavetable and phase
  distortion stay in an inlined `_osc_common`, while FM, noise and Karplus
  take `_osc_special`, selected by a cached `c_special` mask. The host suite
  passes 1554 logic checks, 61 queue checks and 211 render checks, plus ASan,
  UBSan and the syntax pass. `bench_dsp` at 32 voices, seven runs each on the
  same host, moved from a 148,845 ns/block median before the split to
  139,372 ns/block after, about 6.4% lower. The same-tree comparison on this host, three runs each, is: pre-M6
  `3f21556` 1,738,894 (1,738,890..1,738,930) at 32 voices; recovered tree
  1,722,524 (1,722,506..1,722,641), 16,370 lower. At 14 voices the recovered
  tree is 947,953 (947,861..948,015). The default mix takes its own path and
  the other seven masks take one switch. Against `6511bb3`, all-analog is
  1,622,059 (1,622,052..1,622,169) against 1,630,361, and special-heavy is
  1,941,474 (1,941,445..1,941,580) against 1,998,851, so the general path is
  8,302 and 57,377 lower rather than higher. The five controls keep their
  render checks. The figures above are pre-port and are kept as history; they
  cannot be compared with a count from this host. No target code ran.

- [ ] **M7 Filter models.** All seven models are output variants of one
  state variable core, `DRIVE` and `KEYTRACK` are never read, and only
  `LPF`, `HPF` and `BPF` have keys
  (`dsp/src/modules/electribeos/eos_dsp_filter.h:42-77`,
  `dsp/src/modules/electribeos/eos_dsp_params.c:49-88`). Done when
  all seven are selectable and drive, keytrack and the ladder and comb
  characters are measured.

- [ ] **M8 LFO type, depth, sync and retrigger.** LFO1 is always a sine and
  LFO2 always a triangle; type and depth are ignored
  (`dsp/src/modules/electribeos/eos_dsp_clock.c:143-227`).
  The dead CPU LFO copy was removed with `M20`. Done when
  all six shapes, depth, tempo sync, retrigger and fade work.

- [ ] **M9 Matrix editor and destinations.** Only cutoff, OSC1 pitch and
  amp level are applied; `PITCH EG` is never filled into the source array,
  and there is no editor
  (`dsp/src/modules/electribeos/eos_dsp_clock.c:143-227`). Done when eight
  slots
  can be edited, the table in section 8.2 reaches the DSP, and one test per
  destination shows the change.

- [ ] **M10 Effect split, labels and parameters.** The insert catalog offers
  only bypass and the six shaping effects, a time-based insert value clamps
  to bypass, the insert A, B and C controls reach the DSP, the master A, B
  and C controls match their labels, and the master time effects follow
  tempo through the tempo-sync parameter. `MFX SEND` is still read as a
  per-part aux send. Done when `MFX SEND` has its own meaning.

- [ ] **M11 Sample manager.** Import is hidden on `SHIFT` + `WRITE`, only
  OSC1 can play a sample, the registry update stops every sample voice, and
  loop modes and loop points are incomplete (`eos_app_sample.c:61-220`,
  `eos_sample_bank.c`). Done when the manager in chapter 13 imports,
  auditions, trims, assigns and deletes samples, and a missing WAV is a
  visible error.

- [ ] **M12 Pattern browser and storage commands.** Occupancy is not shown,
  `WRITE` from `PERFORM` overwrites the last browsed slot (slot 1 at boot),
  load failure is silent, `erase` has no caller, and slots 250 to 255 can
  enter a chain (`eos_ui.c:1044-1052`, `eos_app_panel.c:253-268`). Boot does
  not load a pattern. A corrupt file used to reset the live pattern to
  defaults; `eos_storage_load_pattern` now parses into a scratch copy and
  swaps only on success. Done when the browser shows occupancy, every
  command in section 11.3 works with a confirmation, errors are on the
  panel, boot loads pattern 1 or the last pattern, the slot range is
  clamped, and a corrupt load test pins the live pattern.

- [ ] **M13 Scene solo, trim and fade.** Solo and trim are stored but never
  applied; the fade is fixed at four steps (`eos_scene.c`,
  `electribeos.c:148-184`). The manual and the control map now both say 8
  scenes. Done when solo and trim edit and sound, and the fade time is
  adjustable.

- [ ] **M14 Tempo, swing, metronome and count in.** There is no BPM display
  or numeric entry, tap accepts 3 seconds while the constant says 2, swing
  defaults to 50 and delays every odd step, and there is no metronome or
  count in (`eos_ui.c:38-43`,
  `common/apps/electribeos/eos_playhead.c:403`). Done when tempo is
  visible and settable, swing defaults to straight, and the metronome and
  count in are audible with a measured latency.

- [ ] **M15 MIDI, USB and settings.** The clock source, clock send and
  program change are host-tested; there is no channel editor, no settings
  file, and `svc_usb.c` is stubs (`svc_usb.c:69-85`). Done when chapter 14
  works and settings survive a power cycle.

- [ ] **M16 Chain ownership and dirty handling.** The chain lives inside
  each pattern, so loading the next pattern replaces it; a chain load can
  discard unsaved work; entries 250 to 255 are allowed
  (`eos_chain.c:60-105`, `eos_ui.c:194-205`). Done when a set owns its
  chain, a dirty load asks first, and the slot range is clamped.

- [ ] **M17 Touch strip and performance controls.** `XY_PAD_EVENT` is never
  registered, pad velocity is not shaped, and `CHORD` and `GATE_ARP` have
  no LED (`eos_app_panel.c:62-70`, `eos_ui.c`). Done when the strip controls
  mod depth and speed, the velocity curve works, and both buttons show their
  state.

- [ ] **M18 Voice and audio correctness.** Amp release is always 100 ms,
  `MONO` and `LEGATO` are identical, glide works only on slide steps, pan
  centre is -6 dB, the master bus is scaled by 0.25 and hard clipped, and
  the table defaults differ from the DSP defaults
  (`dsp/src/modules/electribeos/eos_dsp_voice.c:452-462`, `eos_param.c`).
  Done when each behaviour matches the manual and is
  measured.

- [ ] **M19 Sequencer data limits.** The lock ring holds 64 entries but a
  step can need 128, negative micro timing is clamped to zero, part length
  only grows, and probability, ratchet and tie have no input
  (`eos_lock.c:151-158`, `eos_ui.c:970-973`, `eos_ui.c:959-963`). Done when
  the limits match section 10, negative micro plays early, and length can
  shrink.

- [x] **M20 Dead code and file splits.** `eos_engine.c` was a second
  sequencer, voice pool and LFO implementation with a song bug; nothing
  called it. The DSP engine is split (item 18), the host suite is split (item
  17) and the ARM app is split (item 19). Done when the duplicate is gone
  and the check counts and instruction counts hold.

  **Done.** `eos_engine.c/.h`, its `eos_voice.c/.h` pool and the unused
  `eos_seq.c` event sequencer are removed. `eos_seq.h` keeps the step and
  part-pattern types, flags and `EOS_PROB_ALWAYS` that the UI, tests and
  pattern code still use; the live playhead is `eos_playhead.c` on the DSP.
  The host checks are still 1447, and the DSP source list and render path
  are untouched. No new instruction count was measured for this removal,
  and no target code was run.

- [ ] **M21 Undo, dirty indicator and auto save.** There is no undo, no
  visible unsaved mark, and no auto save; a chain load can discard work
  without a sign. Done when the header shows dirty, `SHIFT` + `EXIT`
  reloads the temporary snapshot, and a power loss loses at most the
  current pattern.

- [ ] **M22 Self contained pattern and sample export.** A pattern stores
  sample slot numbers, not samples; `.eosproj` is defined but unused;
  copying a pattern to another card without the WAVs loses its sound
  (`eos_patch.h:53`). Done when a collect command copies the referenced
  WAVs and the card can be moved without surprises.

- [ ] **M23 Host tests for screens and workflows.** The UI tests cover the
  layer state, not the text, the dialogs or the sample manager. Done when
  every screen in chapter 3 has a render test, every workflow in section
  16 has a host test, and the display renderer is checked against the 32 by 10
  and 18 by 6 grids and the chapter 3 mockups.

- [ ] **M24 Missing instrument models.** The engine type enum has `DRUM`
  but no drum model, and there is no unison or supersaw option
  (`eos_patch.h`). Done when a drum part and a unison stack are selectable,
  or the manual says why they are out of scope for the target budget.

---

## Groovebox revamp register

The manual's revamp chapter defines the product. These items turn the current
pattern player into a groovebox. They follow the M register; each one names
the manual section it must satisfy and the measurement that proves it.

- [ ] **R1 Pixel UI foundation.** Add `eos_gfx`: clipping, pixel, line, box,
  fill, invert, 8 by 8 bitmap, 3 by 5 text at 1x and 2x. The
  LCD frame buffer already exists (`svc_display.c`). No allocation and no
  float. Done when a host renderer produces the chapter 3 screens as 128 by
  64 bitmaps, every draw is clipped, and a full 128 by 64 frame renders in
  under 16 ms on the ARM target. A full dirty frame flushes in under 32 ms.
  The LCD flush is eight 128 byte pages and is measured separately; dirty
  pages are coalesced so a frame is not sent one page per tick.

- [ ] **R2 Screen framework.** Header, footer, page dots, list, dialog,
  toast and one back stack. Every result that now goes to the serial console
  becomes a panel message (`eos_app_panel.c:249`, `eos_app_sample.c:141-218`).
  Done when the
  home, part, step, pattern, song, sample and system screens share the
  framework, `EXIT` never strands a dialog, and host tests cover the stack.

- [ ] **R3 Home grid and parameter pages.** The 4 by 4 part grid with level
  meters, and the eight cell page with three fixed knobs and a graph. The page
  is generated from the registry, so labels, ranges and defaults have one
  source. Done when all 16 parts show level and mute state, every part page
  has a graph, and the cell under the moved knob is inverted.

- [ ] **R4 Sequencer grid.** Sixteen steps, eight pages, a moving playhead,
  step focus, fill, slide and tie marks, and a step detail screen with note,
  velocity, gate, probability, ratchet, micro timing, tie and condition.
  Done when the grid and the detail agree with the model, record writes the
  pad note and velocity, and negative micro timing plays early (`M1`,
  `M2`, `M19`).

- [ ] **R5 Pattern browser.** Banks A to P, 16 slots, occupancy, names,
  tempo and the dirty mark. Pad LEDs mirror the screen. Done when every slot
  is reachable, an empty slot is visibly empty, and a load is one `ENTER`
  plus a confirmation.

- [ ] **R6 Pattern lifecycle.** Quick save, save as, temporary save, reload,
  clear, initialise, rename, copy and paste. The current load already parses
  into a scratch copy. Done when a corrupt file, a full card and a power cut
  each leave the previous pattern playable, and the dirty mark clears only
  after a verified write.

- [ ] **R7 Songs and chains.** Thirty two songs per project, 64 entries,
  pattern, repeats, transpose, scene and length. A chain is a temporary
  song. Done when a song plays through, loops on request, stops at the end,
  saves and loads, and a chain never overwrites the saved arrangement
  (`M16`). The chain list moves out of the pattern.

- [ ] **R8 Project container.** `/EOS/PROJ/Pnn/` holds the project file,
  250 patterns, 32 songs, 64 samples and settings. Boot loads the last
  project; a new card gets the factory project (`R21`). One project owner and
  one storage lock cover every read and write; there is no global path. Done
  when a project copies to another card with `COLLECT`, loads with every
  sample found, and a missing project falls back without losing the card
  (`M22`).

- [ ] **R9 Sample manager.** List, waveform, start, end, loop, root, tune,
  assign, zoom, zero crossing snap, audition, normalise, trim and fade. A
  real file browser replaces the fixed `/EOS/SMP_nnn.wav` name. `COLLECT`
  and `VERIFY` live in the card page. Import is one transaction: write a
  temporary file, check it, then rename it. Done when import, trim and
  collect work on the host, a failed import leaves the arena unchanged, and
  the panel shows missing samples (`M11`).

- [ ] **R10 Parameter registry.** One record per parameter: ID, short and
  long name, range, default, curve, unit, page, index, CC, NRPN and flags.
  Generate the pages, the lock editor and the MIDI map from it. Add reset
  and control all. Done when a new parameter appears in all three places
  without a second table, and a test walks every record. The registry is
  capped at 16 pages of 16 parameters; a page that overflows gets another
  page, and the test fails if it needs a seventeenth.

- [ ] **R11 MIDI parameter map.** Per part channel, global channel, clock,
  transport, program change, CC map, NRPN, learn and pitch bend range. Save
  the map with the project. Done when a controller can change cutoff by CC,
  every parameter by NRPN, load a pattern by bank and program, and the map
  survives a power cycle (`M15`).

- [ ] **R12 Utility and diagnostics.** Global, MIDI, USB, card, info and
  project pages. Card collect, verify, format and speed test. Self test for
  display, pads, knobs, encoders, LEDs and audio. A boot log and a panic
  screen show a failed start on the panel. Done when every row has a value,
  a destructive action needs two confirmations, self test reports pass or
  fail per item, and a forced panic shows the log.

- [ ] **R13 Oscillator update.** Wavetable tables, unison, sync, drum model
  and sample slice. Measure each with
  `make -C test bench_dsp` at the shipping cap (about 14; see Voice budget).
  Done when the chosen set fits the 1.07 million cycle budget at that cap, or
  the over budget models are voice modes with a measured cap (`M6`, `M24`).

- [ ] **R14 Filter update.** Drive, keytrack, true ladder, state variable
  and comb characters, envelope curve and formant. Done when each model has
  a measured response and the shipping cap fits (`M7`).

- [ ] **R15 Envelope, LFO and modulation update.** Envelope curves,
  velocity, loop and delay. LFO 3, tempo sync, retrigger, fade, mod
  envelopes, four macros, every registry destination and per route
  smoothing. Done when the matrix editor edits eight routes and every route
  reaches the DSP with a host test (`M8`, `M9`).

- [ ] **R16 Effect update.** Per part delay and reverb sends, tempo sync,
  chorus ensemble, phaser, flanger, comb resonator and true stereo. Done when
  each effect is selectable, labelled, measured, and the master bus stays the
  only time effect at the shipping cap (`M10`).

- [ ] **R17 Voice and performance update.** Unison, mono, legato, glide,
  pitch bend, aftertouch, control all and scene morph. Own the voice cap: set
  it from the measurement (about 14 at the current budget; see Voice budget),
  with a steal rule and a release tail. Done when mono and legato differ,
  glide follows the voice mode, control all edits 16 parts, one gesture
  returns to the saved values, and no document claims 32 voices as shipping
  (`M18`).

- [ ] **R18 Sequencer update.** Conditions, 16 scales, arp, chord, per step
  velocity and gate, and four MIDI tracks. Done when each condition has a
  test, a scale folds notes, arp and chord run from the clock, and a MIDI
  track sends note and CC (`M1`, `M19`).

- [ ] **R19 Persistence and migration.** Atomic writes for patterns, songs
  and projects; one backup; recovery on boot; a bad file named on the panel.
  Pattern, song and project files carry a version and a CRC. The loader
  accepts the current version and one older, migrates it, and refuses a newer
  file with `FILE VERSION`. A shared struct change bumps the ABI on both
  processors. Recovery repeats in passes until no backup or temporary
  remains, and a failed repair is reported. Done when a fixture of every
  supported version loads, a power cut between writes leaves the old file
  readable, a newer file is refused without a crash, a ninth backup is
  repaired, and a card pull during playback leaves the project loadable.

- [ ] **R20 Revamp tests and documents.** Host render tests for every screen,
  workflow tests for chapters 3, 11, 13 and 14, cost measurements for R13 to
  R16, and updates to the manual and control map. Done when the counts,
  budget table and control map all match the code.

- [ ] **R21 Factory content and first run.** A default project with a named
  pattern, a short song and eight mono 48 kHz samples under 4 MiB total, plus
  a factory reset. Done when a blank card boots to a playable project and
  reset restores it.

---

## 2026-12-10 — branch consolidation and P2.6–P3.1 reintegration

- `electribeos` is the only development branch; `main` is legacy. The
  superseded UI, docs, platform and freebuff branches were deleted after their
  work was merged or archived.
- P2.6 (scene overlay), P2.7 (feedback audit), P2.8 (sample detail) and P3.1
  (sample list and waveform) are merged into `electribeos` as `cb11b72`,
  `60dd466`, `13dc772`, `53b7512` and `16ac01b`.
- Host suite: 1964 logic, 64 queue and 217 render checks; sanitizers and both
  syntax passes clean.
- Snapshot `snapshot/pre-docs-2026-12-10` points at `16ac01b`, before the
  priority and progress pass.
- Nothing here is target evidence: no board has run the firmware.

## Final readiness map

| Area | Where |
| --- | --- |
| Boot, sound, cold boot, one hour | P0 gates, items 1, 6, 10, 11 |
| UI shell and screens | item 21, `R1` to `R3` |
| Patterns, songs, projects | `R5` to `R8`, `R19` |
| Parameter registry and MIDI | `R10`, `R11` |
| Samples | `R9` |
| Engine and voice budget | `R13` to `R17`, `M6` to `M9`, `M18` |
| Refactors: app, engine, storage, queue | items 16 to 19, `R8`, `R10`, `M20` |
| User-facing fixes | `M3`, `M12` to `M19` |
| Factory content | `R21` |
| Release evidence | P0 gates and the scope guard |
