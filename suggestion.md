# ElectribeOS audit and change plan

Status: audit and suggestion, not a status claim
Audit date: 2026-12-09
Repository: `/workspace/project/freetribe`
Integration branch: `electribeos`
Audited tree: `ca23c04` plus the emulator work now committed under `tools/emulator/`
Related history: `docs/audits/2026-12-09-code-audit.md`, `docs/audits/2026-12-09-branch-audit.md`

This document is a second-pass audit. It does not replace
`docs/STATUS.md`, `docs/ROADMAP.md` or `docs/TASKS.md`; those remain the
authority for what is proven and what is next. It records what I found in the
current tree and suggests a practical order for making the firmware boot, make
sound, and become usable on the actual Electribe 2.

## Verdict

The codebase is in better shape than most clean-room firmware projects. The
CPU/DSP split is clear, the shared block has a version, the DSP render path
does not allocate, the host suites are real, and the documentation is honest
about what has not run on hardware.

The firmware is nevertheless **not functional on hardware yet**, and the
critical path is not the DSP engine. It is the platform underneath it:

1. the FreeRTOS tick ISR changes `pxCurrentTCB` but does not restore the new
   task's context, so preemptive scheduling cannot work;
2. the bootloader does not auto-boot a validated image, and the kernel handoff
   jumps without checking the image;
3. the display task sends one LCD page every 16 ms, so a full frame takes
   about 128 ms, and the display service has unsafe pixel and fill paths;
4. the new debug SysEx service exposes arbitrary memory read and write over
   MIDI in every build that includes it;
5. the MIDI and USB services exist but are never started;
6. several shipping screens are still hardcoded placeholders, not live data.

Fix the platform items first. Adding features on top of a tick ISR that cannot
switch tasks, or a boot path that cannot validate an image, will only move the
failure somewhere harder to see.

## Baseline evidence

Run on 2026-12-09 in this working tree:

```sh
make -C test test dsp
# 1750 logic checks, 64 queue checks, 217 render checks, 0 failures

make -C test sanitize
# 1747 logic checks, 217 render checks, 64 queue checks, 0 failures

make -C test syntax
make -C test kernel_syntax
# pass

./build.sh doctor
# arm-none-eabi-gcc: ok
# bfin-elf-gcc: MISSING
# bfin-elf-ldr: MISSING
```

The Blackfin toolchain is not present here, so the DSP image cannot be built
or linked on this machine. The host suites prove portable logic and host
rendering; they do not prove the ARM kernel, the Blackfin kernel, the codec,
the panel, the SD card or the DSP link.

The current emulator run:

```sh
python3 tools/emulator/eos_emu.py build-emulator/kernel/kernel.elf
```

reaches the startup, display, panel, DSP and user tasks, prints `user init ok`
and runs to its instruction limit without a fault. A 100,000,000-instruction
run also paints the LCD. The earlier idle-restore fault was an emulator bug:
the emulator jumped to `vPortYield` without switching to SVC mode, so
`portSAVE_CONTEXT` saved a frame on the System stack. It is **not** evidence
that the kernel boots on an Electribe 2.

The emulator source now lives in `tools/emulator/`, with a README and a
requirements file. `build-emulator/` is ignored build output. Keep emulator
commits separate from feature work so a bisect can tell platform changes from
emulator experiments.

## What is already good and should not be disturbed

- `common/apps/electribeos/eos_proto.h` and `eos_pattern.h` are a real ABI,
  with a version and host-pinned offsets. Keep the single-source rule.
- The CPU publisher uses sequence numbers and double buffers; the DSP copies
  a pattern into local SDRAM and re-reads the sequence. This is the right
  shape for a two-core instrument.
- The DSP render path has no `malloc`, no `printf` and no file access.
- The host suites cover sequencing, storage, patch validation, UI routes,
  panel paint and the real DSP renderer.
- The documentation states what is not verified. Preserve that habit.

## P0 — platform work that blocks everything else

### P0.1 The tick ISR cannot switch tasks

**Evidence**

- `cpu/src/kernel/system/rtos/port.S:121-131`:
  `vPortTickISR` pushes `{r4, lr}`, calls `xTaskIncrementTick`, optionally calls
  `vTaskSwitchContext`, then `POP {r4, pc}`.
- `vTaskSwitchContext` only updates `pxCurrentTCB`. It does not restore the new
  task's registers. `POP {r4, pc}` therefore returns to the interrupted task,
  not the task selected by the scheduler.
- `cpu/src/kernel/system/rtos/portmacro.h:52-53` defines
  `portYIELD_FROM_ISR(x)` as `SWI 0`. A `SWI` from IRQ mode enters SVC mode and
  the normal yield path uses an exception-mode `LR`, not the interrupted task's
  return address. It cannot be used as an ISR yield.
- `cpu/src/kernel/service/svc_midi.c:200-205` calls
  `vTaskNotifyGiveFromISR` but never calls `portYIELD_FROM_ISR` with the
  returned `high_prio_task_woken` flag.
- The emulator works around the bug with `configUSE_PREEMPTION 0` in
  `FreeRTOSConfig.h` under `FREETRIBE_EMULATOR`. That is a bring-up aid, not a
  fix. It hides the missing context switch from the host.

**Why it matters**

With preemption enabled, a tick that should switch to a higher-priority task
returns to the old task. The scheduler's ready lists change, but execution
does not. Timers, delays, notifications and the panel/DSP tasks can all appear
alive while the wrong task runs. The emulator now runs past this point because
it bypasses the tick switch and switches only on explicit yields, so it does
not exercise the target preemption path.

**Suggested change**

Use a real ARM926 context switch on IRQ entry and exit, or keep cooperative
scheduling explicitly as a bring-up mode and never ship it.

Preferred implementation:

1. Give the IRQ path one complete task frame. Save the interrupted task's
   `r0-r12`, `sp`, `lr`, `cpsr` and return address on the task stack, not only
   `r0-r3/r12/pc` on the IRQ stack.
2. Call the ISR. The tick ISR should return whether a switch is requested, or
   set a flag read by the IRQ exit.
3. On exit, if a switch is requested, save the current frame to the TCB, call
   `vTaskSwitchContext`, restore the new TCB frame, and return to the new task.
4. Provide `vPortYieldFromISR()` that requests the same IRQ-exit switch. Do
   not implement it as `SWI` from IRQ mode.
5. Re-check `port_context.inc` against the standard FreeRTOS ARM926 port. The
   current save/restore comments and the modified frame are suspicious. The
   emulator now survives explicit yields, but it does not test an IRQ-driven
   switch.

Bring-up alternative, if a board is not available yet:

- Keep `configUSE_PREEMPTION 0` only under `FREETRIBE_EMULATOR`.
- Make every task yield at a known point, and never claim preemption works.
- Remove the workaround as soon as the real IRQ switch is tested.

Also fix the MIDI notification:

```c
vTaskNotifyGiveFromISR(g_midi_task_handle, &high_prio_task_woken);
portYIELD_FROM_ISR(high_prio_task_woken);
```

**Acceptance**

- A host or emulator test runs two tasks at different priorities for at least
  10,000 ticks; each task observes its own stack, `lr` and `cpsr` and they
  alternate according to the scheduler.
- The emulator reaches the idle task, then `user init ok`, and survives
  repeated tick interrupts with no `UC_ERR_INSN_INVALID`.
- A target log shows the idle task running and a higher-priority task waking
  from a delay.
- No task is left starved when preemption is enabled.

### P0.2 The boot path does not auto-boot a validated image

**Evidence**

- `cpu/src/bootloader/main.c:75-100` only runs the USB/browser UI loop. There
  is no timed auto-boot path.
- `cpu/src/bootloader/ui/ui_controller.c:258-264` reads a fixed
  `0x200000` bytes from flash offset `0x20000` and calls
  `handoff_program(0xC0000000)`.
- `cpu/src/bootloader/cmd/handoff.c:150-190` disables interrupts, changes
  pinmux and jumps to the entry address. It does not validate a magic, a
  length, a CRC or an entry point.
- `cpu/src/bootloader/cmd/handoff.c:78-145` contains the old factory and
  FreeTribe handoff code under `#if 0`, including the DDR/cache sanitizer.
- `cpu/src/kernel/device/dev_board.c:165-171` waits forever for `B8P15` to go
  high with no timeout. A board fault or a missing signal hangs the kernel
  before the scheduler starts.

**Why it matters**

A corrupt, truncated or wrong image can be copied over the kernel area and
jumped into. The user sees a black screen or a random crash, with no recovery
path. The bootloader is the only code that can recover from that, so it must
validate before it hands off.

**Suggested change**

- Define a small image header at a fixed offset: magic, header version, image
  length, load address, entry point, build/protocol version and CRC32.
- Have the bootloader validate the header and CRC before copying. Refuse a
  bad image and show the reason on the LCD; keep the old image intact.
- Add a timed auto-boot: wait two or three seconds for a key press, then boot
  the validated flash image. A held key opens the browser.
- Keep a recovery path: USB, SD card, or a documented "hold this button at
  power-on" route.
- Add a watchdog or a bounded wait around `B8P15`, the DSP ENA wait and the
  panel MCU handshake. A missing peripheral must become a visible fault, not
  an infinite loop.
- Re-enable or replace the DDR/cache sanitizer only after its effect on the
  kernel image and the DSP shared block is understood.

**Acceptance**

- A blank flash, a truncated image and an image with a bad CRC each show a
  clear boot error and do not jump.
- A valid image boots without a key press.
- Holding the recovery key still opens the browser/USB path.
- A missing `B8P15` or DSP ENA produces a timeout and a fault screen.

### P0.3 The DSP loader and fault path still need target-grade handling

**Evidence**

- `cpu/src/kernel/device/dev_dsp.c:149-172` waits for `PIN_SPI1_ENA` before and
  after every byte of the loader. `TODO.md` already records that one of the
  two ENA waits may be wrong for the BF523. The code has no distinct result
  for "ENA never asserted", "SPI timeout" or "short write".
- `cpu/src/kernel/service/svc_dsp.c:298-330` calls `fatal_error_impl` from the
  DSP task on a fault. The task stack is 2048 words in `knl_tasks.c`, and
  `fatal_error_impl` uses a 512-byte static buffer, tinyprintf, uGUI and the
  LCD path. A fault is exactly when the stack is least trustworthy.
- `dsp/src/kernel/main.c:155-158` implements `fatal_error` as `while (1) {}`.
  A DSP crash produces no signal to the CPU.
- `svc_dsp.c` `_transmit_message` ignores the result of
  `dev_dsp_spi_tx_enqueue`; a full TX ring drops a parameter or transport
  message silently.

**Why it matters**

The DSP owns the audio clock. If the loader is wrong, the CPU may believe the
DSP is ready, publish a pattern, and hear nothing. If the DSP faults, the CPU
has no way to show why. If a parameter message is dropped, the panel and the
sound disagree with no visible cause.

**Suggested change**

- Verify the ENA protocol against the BF523 boot documentation or a known-good
  factory loader. Make the loader return distinct status codes and check
  every one.
- Add a dedicated fault stack or a `fatal_error` trampoline that switches to a
  static stack before formatting and drawing. Do not format a fatal message on
  a task stack that may have overflowed.
- Publish a DSP heartbeat or fault word in the shared block. On a DSP halt,
  the CPU should stop the transport, mute the output and show `DSP FAULT`.
- Make `svc_dsp_set_module_param` and the transport publish report failure.
  If the SPI ring is full, either block with a bounded wait or mark the
  parameter dirty for the next shared-block publish.
- Enable `INCLUDE_uxTaskGetStackHighWaterMark` and log high-water marks during
  bring-up. A stack size chosen by guesswork is not a budget.

**Acceptance**

- A loader failure, an ENA timeout and a protocol mismatch each produce a
  visible, distinct fault.
- A DSP halt produces a CPU-visible fault within a bounded time.
- A full SPI ring does not silently lose a transport or parameter update.
- No fault path uses an unbounded task stack.

### P0.4 The display path is too slow and has unsafe pixel operations

**Evidence**

- `cpu/src/kernel/service/svc_display.c:62-80` sends one LCD page per task
  invocation and delays 16 ms between invocations.
- `dev_lcd_set_page` sends a 4-byte command and a 128-byte page with blocking
  SPI. Eight pages therefore take about 128 ms per full frame, before any
  application work.
- `docs/UI.md` acceptance criteria ask for a full 128 by 64 frame in under
  16 ms and a dirty frame flush in under 32 ms.
- `svc_display_put_pixel` at `svc_display.c:161-194` computes an index from
  `pos_x` and `pos_y` with no bounds check. An out-of-range UI coordinate
  writes into the adjacent page or past the buffer.
- `svc_display_fill_frame` at `svc_display.c:196-230` has a TODO saying it
  does not work, computes a byte range from `x_start`/`x_end` across pages,
  and does not handle partial bytes.
- `dev_lcd_set_frame` at `cpu/src/kernel/device/dev_lcd.c:96-110` sends every
  page with blocking calls and has a TODO for ping-pong/DMA.

**Why it matters**

A 128 ms frame is visibly laggy for a performance instrument. The display task
also occupies the CPU for long SPI bursts, which competes with the panel and
user tasks. A single out-of-range pixel can corrupt the frame buffer, and the
fill primitive cannot be trusted for clear or scroll operations.

**Suggested change**

- Flush all dirty pages in one display-task pass, or at least send a page every
  2 ms, and measure the real frame time on the ARM target.
- Use DMA for the LCD page transfer if the SPI controller supports it. If not,
  keep the blocking transfer but make it a measured budget item.
- Add bounds checks to `svc_display_put_pixel` and clip in `fill_frame`.
- Rewrite `fill_frame` as a rectangle fill over the page layout, handling the
  first and last partial byte explicitly.
- Add a host test that draws outside the frame and proves no adjacent byte
  changes, and a test that fills a rectangle spanning a page boundary.
- Keep the pixel-level diff in `eos_app_panel.c`; it is the right idea, but it
  only helps if the display service can consume the dirty pages quickly.

**Acceptance**

- A full frame is sent in the target budget, or the actual measured time is
  recorded and the UI contract is adjusted honestly.
- Out-of-range drawing cannot corrupt memory.
- `svc_display_fill_frame` has a host test and no TODO saying it is broken.

### P0.5 The debug SysEx service is an unauthenticated memory backdoor

**Evidence**

- `cpu/src/kernel/service/svc_debug.c:45-65` accepts addresses in
  `0xC0000000..0xC8000000`, `0x80000000..0x80020000` and
  `0xFFFF0000..0xFFFF2000`.
- `svc_debug.c:118-170` implements `EOS_DEBUG_CMD_READ` and
  `EOS_DEBUG_CMD_WRITE`. `WRITE` does `memcpy((void *)address, args + 8, count)`
  with a count up to 1024.
- `cpu/src/kernel/service/svc_sysex.c:78-84` routes any SysEx message whose
  first byte is `0x7D` to `svc_debug_sysex` before the normal Korg parser.
- `svc_debug.c` is compiled into the kernel service set; the
  `FREETRIBE_LOG_SYSEX` define only changes the logging macro. The command
  service is reachable whenever the MIDI/SysEx path is linked, which it will be
  as soon as `svc_midi_task` is started. Link-time garbage collection can hide
  it today only because the MIDI task is not created.

**Why it matters**

Anyone with a MIDI cable can read kernel memory and write arbitrary bytes into
RAM, the shared block, or the high vector table. That is a debug feature, not a
shipping feature. It also lets a malformed or malicious message crash the
instrument in a way that looks like a firmware bug.

**Suggested change**

- Compile the command service only under an explicit debug define, for example
  `FREETRIBE_DEBUG_SYSEX`, and keep it off in release builds.
- If it must ship, require a session unlock: a random challenge, a fixed
  handshake, or a physical button held at boot. Do not accept a write on the
  first message.
- Restrict writes to a whitelist of RAM regions. Never allow writes to the
  vector table, kernel text, the bootloader or the shared ABI header.
- Rate-limit reads and writes and return an error instead of blocking the MIDI
  parser.
- Add a test that a release build rejects `READ` and `WRITE`, and a test that
  a valid debug session still works when the define is on.

**Acceptance**

- A release image cannot read or write arbitrary memory over MIDI.
- A debug image requires an explicit unlock and cannot write executable
  vectors.
- The debug service does not run on the render path and does not block the
  MIDI task.

### P0.6 Keep the emulator honest and separate from target code

**Evidence**

- `CMakeLists.txt:409-411` adds `-DFREETRIBE_EMULATOR` and
  `-DFREETRIBE_LOG_SYSEX` only for the emulator kernel.
- `FreeRTOSConfig.h` disables preemption under `FREETRIBE_EMULATOR`.
- `svc_dsp.c` and `svc_panel.c` have `#ifdef FREETRIBE_EMULATOR` branches that
  pretend the DSP is ready and skip panel polling.
- `startup.c` copies the vector table to address 0 under the emulator.
- The emulator now lives in `tools/emulator/` and reaches `user init ok`, but
  it still bypasses the tick switch and switches only on explicit yields.

**Why it matters**

The emulator is a useful development tool, but every bypass is a place where
the emulator can pass while the target fails. The emulator no longer faults on
an idle restore, but cooperative scheduling still leaves the target's
IRQ-driven switch untested.

**Suggested change**

- Keep the emulator behind its own target and document it in
  `tools/emulator/README.md` with the Unicorn version and the exact command.
- Keep the emulator-only guards in a small, named compatibility layer rather
  than scattered through production services.
- Add an emulator smoke test to CI: build the emulator kernel, boot it for a
  fixed instruction budget, require the task log and no fault.
- Remove the cooperative-scheduling workaround as soon as the real IRQ switch
  is tested. If it stays, label it `EMULATOR ONLY` in the source and in the
  status ledger.
- Never cite an emulator boot as target verification. `docs/STATUS.md` already
  says this; keep it true.

**Acceptance**

- `./build.sh host` and the emulator smoke test run in CI.
- A target build contains no emulator branches.
- The emulator reaches `user init ok` and survives repeated tick interrupts;
  the target tick switch remains unverified.
- The status ledger lists the emulator as `BUILT-HOST` evidence only.

## P1 — correctness and playability

### P1.1 Encoder turns are treated as absolute values

`cpu/src/kernel/service/svc_panel.c:74` declares the encoder callback as
`void (*)(u8 enc, s8 val)`, and `_panel_dispatch_event` casts the value to
`s8`. But `cpu/src/apps/electribeos/eos_app_panel.c:73` and `:578` declare the
callback with `uint8_t value`, and `eos_panel_encoder` in
`cpu/src/apps/electribeos/eos_panel_actions.c:121-165` treats the value as an
absolute 0..255 position.

Consequences:

- a negative turn arrives as 255 and is scaled to a large positive value;
- `EOS_P_OSC1_TYPE` is set to `value % EOS_OSC_COUNT`, so a one-click turn
  jumps to an arbitrary type instead of the next type;
- `MAIN` (0) and `INSERT` (4) fall into `default` and do nothing;
- `MOD` writes `EOS_P_OSC2_DETUNE`, not the mod matrix;
- `FILTER` changes cutoff only; it does not select the filter model.

Fix:

- Change the app callback and `eos_panel_encoder` to take `int8_t delta`.
- Add the delta to the current parameter, clamp, and wrap only for enum
  parameters.
- Map `MAIN` to master volume, `INSERT` to insert FX type, `MOD` to the mod
  matrix slot depth, and `OSC` to the oscillator type/page as the control map
  says.
- Add host route tests for positive and negative turns, all five encoders, and
  the wrap boundaries.

### P1.2 Several shipping screens are still placeholders

`cpu/src/apps/electribeos/eos_screen.c` contains hardcoded data in screens that
are presented as working:

- `_draw_pattern` at `:978-1038` marks only slot 0 as occupied and prints
  `SAVED 09 DEC 26`;
- `_draw_sample` at `:1096-1136` draws a synthetic waveform and hardcoded
  `START 0 END 24000`, `48K MONO 1.0S`, `96 KB`;
- `_draw_system` at `:1138-1168` prints fixed tempo, swing, MIDI, USB, card
  and project values;
- `_draw_boot` at `:1170-1177` prints `READY` unconditionally.

`docs/UI.md` explicitly forbids placeholder data in a shipping screen. These
screens also do not show the real pattern map, sample registry or system
settings.

Fix:

- Pass real storage, sample and system state into the screen model.
- Load the pattern occupancy map with `eos_storage_pattern_map` and show
  occupied/empty slots.
- Show sample rate, channels, frames, bytes, loop points and a waveform from
  the real registry, or `MISSING`/`--` when unknown.
- Show the real tempo, swing, MIDI channel, USB state, card status and project
  name from the settings model.
- Remove the boot screen's unconditional `READY`; show the boot log line or a
  fault.
- Add reference-bitmap hashes and flow tests for each workspace, as the UI
  contract requires.

The home screen also omits the 11-label knob rail from the contract. Either add
the rail or amend the contract; do not leave the document and the pixels
disagreeing.

### P1.3 There is no boot-time project or pattern load

`cpu/src/apps/electribeos/electribeos.c:app_init` calls
`eos_patch_defaults`, publishes defaults and imports samples named by the
default pattern. It never loads the last pattern or a project. The manual says
the instrument boots to the last pattern or an empty pattern; the code always
boots to defaults.

Fix:

- Add a small project/settings record with the last pattern slot, scene,
  tempo and master settings.
- On boot, mount the card, load the last pattern if it exists and is valid,
  and fall back to defaults with a visible `NO FILE` or `BAD FILE` message.
- Make the dirty flag and save state survive a reboot or explicitly reset them.
- Add a host test for "last pattern exists", "last pattern is missing" and
  "last pattern is corrupt".

### P1.4 Audio correctness and cost

Concrete issues in the render path:

- `dsp/src/modules/electribeos/eos_dsp_voice.c:487-498` releases every note
  with a hardcoded 100 ms ramp, ignoring `EOS_P_AMP_RELEASE`. The amp release
  knob does not affect note-off.
- `dsp/src/modules/electribeos/electribeos.c:440-451` uses a linear pan law
  (`1 - pan`, `pan`), so a centered part is 6 dB down, and multiplies the
  master by a fixed `0.25` before a hard clamp. Sixteen parts can still clip,
  and quiet material is unnecessarily quiet.
- `electribeos.c:141-143` converts the output with
  `(double)left * 2147483647.0` per sample per channel. The DSP has no FPU;
  double-precision library calls per frame are exactly what the project rules
  say to avoid. Use a representable float below 2^31 (for example
  `2147483392.0f`, which is 2^31 minus 256) and clamp before the conversion.
  The existing comment about `2147483520` is right: that value rounds up to
  2^31 in float.
- `eos_dsp_clock.c` still uses `sinf` and `fabsf` in control-rate paths. Some
  are per note or per control block, not per sample, but they are still
  library code on a no-FPU core. Use the existing sine and exponential tables
  where possible, and measure before and after. `powf` remains in
  `eos_dsp_tables.c` table construction; keep it off the render path.
- `module_process` uses `g_frame_count % EOS_SYNC_FRAMES` every sample. A
  decrementing counter avoids the divide/modulo.

Fix:

- Read the amp release parameter in `eos_dsp_voice_release` or cache a
  per-part release step at note start.
- Choose a pan law deliberately: constant power is the usual choice for a
  stereo instrument. Document the choice.
- Replace the fixed `0.25` with a master gain and a soft limiter, or keep a
  documented headroom rule.
- Remove the per-sample `double`.
- Add render tests for release time, pan center level and clipping.

### P1.5 Shared-memory ordering is compiler-only

The CPU and DSP are separate cores. `EOS_BARRIER()` in
`cpu/src/apps/electribeos/eos_publish.c` is an empty compiler barrier, and the
DSP side uses `memcpy` plus sequence re-reads but no hardware barrier.

Specific risks:

- `eos_live_drain` in `common/apps/electribeos/eos_live.c:85-115` reads an
  entry and advances `consumer` with no barrier.
- `eos_dsp_sync_shared` reads `shared->samples.seq`, applies the registry
  without re-reading the sequence, and can publish a torn sample registry.
- `eos_dsp_apply_locks` reads lock entries and advances `consumer` with no
  hardware ordering.
- `EOS_LOCK_RING` is 64, while one step can carry 16 parts times 8 locks
  (`EOS_STEP_LOCK_COUNT`), so the producer can fill the ring. The CPU drops
  locks when full, and the drop is not visible to the player.
- `eos_app_sample` writes the shared sample registry directly; the sample path
  has no lock around the registry update.

Fix:

- Add a hardware barrier macro: ARM `DMB`/`DSB`, Blackfin `ssync`, with a
  compiler barrier in the same macro.
- Use it after writing a payload and before publishing a sequence, and after
  reading a sequence and before consuming a payload.
- Re-read `samples.seq` after copying the registry, as the pattern path does.
- Size the lock ring for the worst case or add a visible drop counter and
  backpressure.
- Add host tests that interleave producer and consumer writes, and a target
  test that runs the same pattern under load.

### P1.6 MIDI and USB are not started

`cpu/src/kernel/service/svc_midi.c` has a task and a parser, but
`cpu/src/kernel/knl_tasks.c:79-83` creates only display, panel and DSP tasks.
`svc_midi_task` is never called. `svc_usb.c:69-95` is a set of stubs that
return `false` or `true` without doing anything. `svc_sysex.c` has a partial
Korg parser, and `svc_debug` adds a second manufacturer path.

Consequences:

- TRS MIDI input is never parsed, so note, CC and program changes do nothing.
- USB MIDI and mass storage are absent.
- The debug log can transmit over TRS, but the receive path is not serviced by
  a MIDI task.
- The `svc_midi_task` notification has no yield (P0.1).

Fix:

- Add MIDI to `g_tasks[]`, or create it from the startup task, with a measured
  stack and priority.
- Register the TRS RX callback and drain the ring in the MIDI task.
- Route note on/off to the live ring and CC to the parameter map.
- Decide whether USB is in scope for the first functional release. If it is
  not, remove the stubs from the startup path and mark USB `DEFERRED` in the
  status ledger rather than leaving false `ready` functions.
- Add a host parser test with valid, running-status, truncated and SysEx
  messages.

### P1.7 Storage lifecycle and thread safety

`cpu/src/apps/electribeos/eos_storage.c` has two small but real issues:

- `eos_storage_load_pattern` at `:281-330` parses into a `static
  t_eos_pattern scratch` without taking the filesystem lock itself. The
  comment says the filesystem lock serialises loaders, but the function does
  not acquire it. Two tasks loading at once can corrupt the scratch buffer.
- `eos_storage_save_pattern` checks free space before taking the lock, so a
  concurrent save can change the free-space answer between the check and the
  write.

Fix:

- Take `storage->lock` around the load parse and release it on every path.
- Move the free-space check inside the transaction, or accept that it is an
  advisory check and document it.
- Add a host test with two interleaved loads and a save that fails after the
  free-space check.

### P1.8 Panel and logging hot paths

- `svc_panel.c:_panel_parse` logs every 5-byte panel packet with `DLOG`.
  In a debug build that is a formatted log per packet at 115200 baud, on the
  same UART that carries the panel protocol. It is useful for bring-up, but it
  must be rate-limited or compiled out for performance runs.
- `_panel_init` spins for 100 ms in 1 ms delays and logs every failure. That is
  acceptable for a missing MCU, but the task should not repeat the full
  handshake every loop without a backoff.
- `dev_mcu` has an RX callback hook, but `svc_panel` still polls. Registering a
  notification would remove the 4 ms poll latency and the idle wakeups.
- `svc_debug` uses a 192-byte stack buffer and `tfp_vsnprintf` on every log.
  Do not call it from a hot path or from an ISR.

Fix: rate-limit packet logs, use the MCU RX callback to notify the panel task,
and keep debug logging out of release builds.

### P1.9 Large sample imports can still fill the IPC queue

`cpu/src/kernel/device/dev_dsp_ipc.c:50` defines a 32-entry transfer queue.
`eos_app_sample.c:_ipc_send` returns false when `dev_dsp_ipc_transfer` returns
`IPC_QUEUE_FULL`, and `eos_wav_import` stops on the first failure. The import
then rejects the short upload, which is safe, but a large WAV may never import
even though the DSP could accept it with backpressure.

Fix:

- Wait for completion or retry with a bounded delay when the queue is full.
- Track completed chunks and publish the registry only after every chunk is
  done.
- Add a host test with a queue-limited fake transport and a WAV larger than
  the queue depth.
- Show a visible `SAMPLE IMPORT FAILED` dialog with the reason.

### P1.10 Timing, watchdog and diagnostics

- `cpu/src/kernel/device/dev_delay.c` assumes a 150 MHz TIMER3 input and a
  300 MHz ARM core with a four-cycle loop. `ELECTRIBEOS.md` already labels the
  400 MHz and one-IPC figures as assumptions. Keep the assumptions explicit
  and measure them on target.
- `dev_board.c` has an unbounded `B8P15` wait. Add a timeout and a fault.
- There is no watchdog service in the kernel startup path. `per_timer2`
  supports a watchdog mode; wire it and service it from the idle task or a
  dedicated low-priority task.
- `vApplicationStackOverflowHook` in
  `cpu/src/kernel/system/rtos/freertos_heap.c:14-23` disables interrupts and
  loops forever. It should at least write a fault word, blink an LED or print
  the task name before halting.
- `INCLUDE_uxTaskGetStackHighWaterMark` is 0. Turn it on for bring-up and log
  the high-water marks after the first minute.

## P2 — neatness and maintainability

### P2.1 Documentation counts are stale

- `ELECTRIBEOS.md:294` says 211 render checks; the current tree reports 217.
- `AGENTS.md` no longer carries a count, which is the right choice.
- `docs/STATUS.md` is the owning ledger and already has the current counts.
  Link to it instead of repeating counts in other files.

### P2.2 CI does not run every host gate

`.github/workflows/tests.yml` runs `make -C test clean test`, `dsp`,
`sanitize` and `syntax`, but not `kernel_syntax`. It also does not build the
bootloader or run an emulator smoke test.

Add:

```yaml
- name: Check the kernel sources against the real configuration
  run: make -C test kernel_syntax
```

and, once the emulator is committed:

```yaml
- name: Build and smoke-test the emulator kernel
  run: |
    cmake --preset electribeos-emulator
    cmake --build --preset electribeos-emulator
    python3 tools/emulator/eos_emu.py --max-instructions 20000000 build-emulator/kernel/kernel.elf
```

Also add a bootloader build to the firmware job; today the Docker job builds
the kernel and DSP but not the bootloader, so a bootloader regression can land
unseen.

### P2.3 Dead code and duplicate state

- The old `eos_engine.c`, `eos_seq.c` and `eos_voice.c` sources have been
  removed. Check the remaining `eos_seq.h` declarations; if they are no longer
  used by the live sequencer, delete them so a future reader does not think a
  second engine still exists.
- `eos_sync.c` remains as a tested external helper. Keep it only if a public
  module API still needs it; otherwise remove it and the tests that exist only
  for it.
- `svc_usb.c` is a stub. Remove it from the startup path and mark USB
  `DEFERRED` if it is not in the first release. `svc_fatfs.c` is the real
  FatFS disk I/O layer and should stay.
- `t_eos_dsp_pattern.tempo_milli`, `.gate_mask` and `.fill` are written but
  the DSP reads the control block. Pick one owner.
- `t_eos_dsp_part.flags` and `t_eos_dsp_step.pad` are written but not read.
  Remove them or document why they are reserved.
- `g_mfx[]` in `eos_dsp_fx.c` is a staging copy of master FX state. Document
  that it is a cache and not a second owner, or fold it into the parameter
  block.

Every unused field in a shared ABI is a future version bump. Remove it or
write down why it must stay.

### P2.4 Parameter names and unsupported parameters

`dsp/src/modules/electribeos/eos_dsp_module.c` returns `"P"` for every
parameter name and reports only `EOS_PART_PARAM_COUNT`. If the public
`module_get_param_name()` API is meant to be useful, implement it from
`eos_param_info()` or remove it.

The UI and parameter table expose parameters the DSP does not read. At last
audit these included `EOS_P_OSC1_FM_RATIO`, `EOS_P_OSC1_PHASE`,
`EOS_P_OSC2_FM_RATIO`, `EOS_P_OSC3_MODE`, `EOS_P_DRIVE`, `EOS_P_KEYTRACK`,
`EOS_P_LFO1_TYPE`, `EOS_P_LFO1_DEPTH`, `EOS_P_LFO2_TYPE`,
`EOS_P_LFO2_DEPTH` and `EOS_P_MFX_SEND`. A knob that does nothing is worse
than an absent knob. Either implement the parameter or mark it unsupported and
hide it.

### P2.5 Build and source hygiene

- `CMakeLists.txt` sets `BFIN_GCC` and `BFIN_LDR` to `/bin/true` under
  `EMULATOR`. That is a reasonable shortcut, but the emulator target should
  not silently look like a full firmware build. Name the target
  `kernel-emulator` and keep `firmware` as the target that requires both
  toolchains.
- `FREETRIBE_LOG_SYSEX` and `FREETRIBE_EMULATOR` are compile-time switches
  spread across `ft_log.h`, `startup.c`, `svc_dsp.c`, `svc_panel.c` and
  `FreeRTOSConfig.h`. Put them in one documented build-options header or
  CMake file.
- `AGENTS.md` says tabs and C99; the `eos_*` files use spaces. Do not reformat
  the tree for style alone, but make new code match its neighbours.
- `fatal_error_impl` uses a 512-byte static buffer and `tfp_vsnprintf`; check
  that no caller can re-enter it from an interrupt.

## File-by-file checklist

| Area | Files | Change | Priority |
| --- | --- | --- | --- |
| Tick/context | `cpu/src/kernel/system/rtos/port.S`, `port_context.inc`, `portmacro.h`, `exceptionhandler.S` | Full IRQ save/restore, `vPortYieldFromISR`, remove SWI-from-ISR yield | P0 |
| Bootloader | `cpu/src/bootloader/main.c`, `ui/ui_controller.c`, `cmd/handoff.c`, flash reader | Image header, CRC, auto-boot, recovery key, bounded waits | P0 |
| DSP boot/fault | `dev_dsp.c`, `svc_dsp.c`, `dev_dsp_boot.c`, `dsp/src/kernel/main.c` | ENA result codes, dedicated fault stack, heartbeat/fault word | P0 |
| Display | `svc_display.c`, `dev_lcd.c`, `eos_app_panel.c` | Flush all dirty pages, DMA if possible, bounds and fill fix | P0 |
| Debug service | `svc_debug.c`, `svc_sysex.c`, `ft_log.h` | Compile-time gate, unlock, whitelist | P0 |
| Emulator | `tools/emulator/eos_emu.py`, `CMakeLists.txt`, `CMakePresets.json` | Keep the boot green, add a smoke test, isolate guards | P0 |
| Encoders | `eos_panel_actions.c`, `eos_app_panel.c`, `svc_panel.c` | Signed delta, role map, tests | P1 |
| UI data | `eos_screen.c`, `eos_ui.c`, `eos_app_panel.c` | Real pattern/sample/system data, no placeholders, knob rail | P1 |
| Boot load | `electribeos.c`, `eos_storage.*`, new settings record | Load last pattern/project, visible fallback | P1 |
| Audio | `electribeos.c`, `eos_dsp_voice.c`, `eos_dsp_clock.c`, `eos_dsp_tables.*` | Release parameter, pan law, limiter, remove double, tables | P1 |
| Shared sync | `eos_publish.c`, `eos_live.c`, `eos_dsp_clock.c`, `eos_lock.c` | Hardware barriers, sample sequence recheck, lock ring sizing | P1 |
| MIDI/USB | `knl_tasks.c`, `svc_midi.c`, `svc_usb.c`, `svc_sysex.c` | Start MIDI task, route notes/CC, defer or implement USB | P1 |
| Storage | `eos_storage.c`, `eos_storage_fatfs.c` | Lock load, test interleaving, move or document the free-space check | P1 |
| Timing | `dev_delay.c`, `dev_board.c`, `svc_panel.c` | Timeouts, watchdog, rate-limited logs | P1 |
| Sample IPC | `eos_app_sample.c`, `dev_dsp_ipc.c`, `eos_wav.c` | Completion/backpressure for large WAVs | P1 |
| Docs/CI | `AGENTS.md`, `ELECTRIBEOS.md`, `.github/workflows/tests.yml` | Link counts to STATUS, add `kernel_syntax` and bootloader build | P2 |
| Dead code | `eos_seq.h`, `eos_sync.c`, `svc_usb.c` | Delete unused declarations, keep or remove `eos_sync`, defer USB | P2 |

## Suggested order

### Milestone 1 — boot and schedule

1. Fix the IRQ context switch and `portYIELD_FROM_ISR` (P0.1).
2. Keep the emulator boot green and add a smoke test (P0.6).
3. Add bootloader image validation and timed auto-boot (P0.2).
4. Add bounded waits and a watchdog around board and DSP boot (P0.2/P0.3).
5. Add the dedicated fault stack and DSP fault word (P0.3).

Exit: a cold boot on the emulator and, when a board exists, on hardware reaches
the idle task and a stable scheduler; a bad image is refused visibly.

### Milestone 2 — sound and display

1. Flush the display in the target budget and fix the pixel/fill paths (P0.4).
2. Fix the audio release, pan, limiter and per-sample double (P1.4).
3. Add hardware barriers and sample-registry rechecks (P1.5).
4. Measure the ARM display frame and the DSP block cost; update the cost table
   with the measurement source (P1.10/P2.1).

Exit: a pattern plays without dropout, a pad sounds, the screen updates in the
budget, and the cost table names its measurements.

### Milestone 3 — usable instrument

1. Fix encoder deltas and the five encoder roles (P1.1).
2. Replace the placeholder screens with live pattern, sample and system data
   (P1.2).
3. Load the last pattern/project at boot (P1.3).
4. Start the MIDI task and route notes/CC (P1.6).
5. Fix storage locking and large-WAV backpressure (P1.7/P1.9).

Exit: the four workflows in `docs/UI.md` pass as host flow tests and on
hardware; a player can make a beat, record, shape a sound, move a scene, save,
reboot and load it.

### Milestone 4 — hardening

1. Gate or remove the debug backdoor (P0.5).
2. Add watchdog, stack high-water logging and fault-screen diagnostics
   (P1.10).
3. Remove dead code and duplicate shared fields (P2.3).
4. Update CI, docs and status counts (P2.1/P2.2).
5. Run the release gates G1-G12 from `docs/ROADMAP.md`.

## Tests to add

Add these to the host suites before or with the fix:

- two-task tick/context-switch test (emulator or host port model);
- encoder positive, negative, wrap and all five roles;
- display out-of-bounds pixel and cross-page fill;
- sample registry sequence interleave;
- lock ring full and late lock;
- large WAV import with a queue-limited transport;
- boot image header/CRC accept and reject;
- release build rejects debug SysEx read/write;
- last-pattern load: present, missing, corrupt;
- audio release time and pan center level;
- UI reference bitmaps for each workspace and no placeholder strings.

Run:

```sh
make -C test clean test dsp sanitize syntax kernel_syntax
```

and, when a board is available:

```sh
make -C test bench_dsp
BENCH_VOICES=32 ./test/bench_dsp
make -C test bench_pcs icount
BENCH_MARK=1 BENCH_VOICES=32 ./test/icount ./test/bench_pcs > /tmp/pcs.txt
python3 test/icount_report.py bench_pcs /tmp/pcs.txt --top 10
```

## Open questions

1. **Is cooperative scheduling acceptable for the first hardware bring-up?**
   It can get a log out of a board, but it is not a shipping scheduler. Decide
   explicitly and record the decision.
2. **What is the boot image format and the recovery path?** The bootloader is
   the only code that can recover a bad kernel; it needs a contract.
3. **Is the debug SysEx service needed in release?** If yes, what is the
   unlock and the permitted address range?
4. **Is USB in the first functional release?** If not, remove the false
   `ready` stubs and mark it deferred.
5. **What owns the project/song/chain data?** The UI contract says the project;
   the current files are patterns. Decide before adding the boot load.
6. **What is the shipping voice cap?** Do not claim 32; the current model fits
   about 14 at 48 kHz.

## What not to do

- Do not add new effects, unison, streaming or a plugin host before the boot,
  scheduler, display and DSP handshake gates pass.
- Do not claim 32-voice polyphony. The budget model says about 14.
- Do not convert envelopes or filters to fixed point on host counts alone.
  `TODO.md` item 4 already showed that the host count is not a reliable guide;
  measure on the target.
- Do not bump `EOS_SHARED_VERSION` without checking both sides and adding a
  version test.
- Do not weaken a host test to make a green run. The host suites are the only
  automated verification this project has.
- Do not let an emulator boot, a green host suite or a cross-link stand in for
  a hardware observation. `docs/STATUS.md` is the ledger; keep it honest.

## One-paragraph summary

The DSP engine and the host tests are good enough to build on. The platform
under them is not yet a functional instrument: the tick ISR does not restore
the new task, the bootloader does not validate or auto-boot an image, the
display takes about 128 ms per frame, the debug SysEx service can write
arbitrary memory over MIDI, and MIDI/USB are not started. Fix those first,
then make the screens show live data and the encoders behave, then measure the
target. The fastest route to a neat firmware is to make the boot and scheduler
trustworthy, keep every unverified claim out of the status ledger, and refuse
feature work until a pattern plays and survives a power cycle on the board.
