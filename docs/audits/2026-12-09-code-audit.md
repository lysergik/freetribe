# ElectribeOS code audit — 2026-12-09

Status: archived audit; not current status or order
Owner: code audit
Last reviewed: 2026-12-09

Audit date: 2026-12-09
Repository: `/workspace/project/freetribe`
Scope: architecture, shared-memory ABI, DSP render path, CPU/DSP boot and command path, sequencer, parameter locks, samples, storage, patch format, panel/UI, tests and build.

This audit is kept as history. Current status is in
[`docs/STATUS.md`](../STATUS.md); the order is
[`docs/ROADMAP.md`](../ROADMAP.md). Line numbers are from the audited tree and
will drift.

This started as a suggestion document; the implementation status at the end records what has since changed. Line numbers are from the audited tree and will drift as code moves; the named functions and symbols are the durable references.

## Verdict

The repository is much better organised than a typical clean-room firmware: the host suites pass, the shared block has a version, the DSP render path avoids allocation, and the documentation states the cost model honestly.

The instrument is nevertheless **not functional on hardware yet**, and the main reason is not the audio engine. It is that the CPU-to-DSP command path is disconnected. As the tree stands:

- the PLAY button updates the panel and `g_playing`, but the DSP playhead never starts because the transport parameter never reaches the DSP;
- the knobs and encoders write the local pattern, but the DSP keeps its own hard-coded defaults because no part parameter reaches it;
- the master FX knobs and master FX type change the local pattern, but the DSP never receives them;
- the DSP ready flag is raised after the loader is called, whether or not the loader worked, and the DSP never sends a ready message;
- the only path that can currently make sound is the shared live-note ring (pads), using DSP defaults; the pattern block is published but the DSP playhead never runs.

Fix the command path and the boot handshake before adding anything else. The rest of this document is ordered that way.

## Severity

- **P0** blocks the instrument from working or makes a failure silent.
- **P1** is a correctness, stability or data-loss issue that will bite in normal use.
- **P2** is cleanup, performance, diagnostics or maintainability.

## P0 — make it play

### P0.1 Restore the CPU-to-DSP command path

**Evidence**

- `cpu/src/kernel/device/dev_dsp.c:122-134`: `dev_dsp_spi_tx_enqueue()` is entirely commented out. It does not enqueue anything.
- `cpu/src/kernel/service/svc_dsp.c:374-391`: `_transmit_message()` calls `dev_dsp_spi_tx_enqueue()` for every byte. Every CPU-to-DSP message is therefore discarded.
- `cpu/src/kernel/service/svc_dsp.c:223-236`: the `STATE_RUN` receive/poll block is commented out. `dev_dsp_spi_rx_dequeue()` is also commented out (`dev_dsp.c:136-139`) and `dev_dsp_spi_poll()` is empty (`dev_dsp.c:143-151`).
- `cpu/src/apps/electribeos/eos_app_panel.c:254-267`: PLAY and STOP call `ft_set_module_param(0, EOS_DSP_TRANSPORT_PARAM, ...)`.
- `cpu/src/apps/electribeos/eos_sync.c`: part parameters and master FX are sent through `sync->send`, which is `ft_set_module_param()`.
- `dsp/src/modules/electribeos/eos_dsp_module.c:99-159` already implements `module_set_param()` correctly, and `dsp/src/kernel/service/svc_cpu.c:332-348` already calls it. The DSP side is ready; the CPU transport is not.

**Consequence**

`g_transport` stays `0` in the DSP, so `eos_playhead_advance()` is never called and the sequencer never starts. Part parameters stay at the DSP's `module_init()` defaults. Master FX and volume stay at their defaults. The panel shows changes that the audio engine never hears.

**Suggested fix (preferred): put the static state in shared memory**

Do not make the core instrument depend on the SPI message path. Add one shared publish block for parameters, separate from the double-buffered note pattern:

```c
typedef struct {
    uint32_t seq;
    uint16_t part[EOS_PART_COUNT][EOS_PART_PARAM_COUNT];
    uint16_t master[EOS_MASTER_PARAM_COUNT];
    uint16_t volume;            /* add EOS_M_VOLUME to the master enum */
    uint16_t reserved;
} t_eos_param_publish;
```

Add it to `t_eos_shared` in `common/apps/electribeos/eos_proto.h`, bump `EOS_SHARED_VERSION`, and add `eos_publish_params()` to `cpu/src/apps/electribeos/eos_publish.c`:

- copy the whole parameter set;
- `EOS_BARRIER()`;
- `seq++`;
- `EOS_BARRIER()`.

On the DSP, keep a shadow `g_param_seq` and apply the block in `eos_dsp_sync_shared()` when `seq` changes:

- copy into `g_part[].param`;
- call `eos_dsp_cache_part()` and `eos_dsp_update_coefficients()` for every part;
- apply the master FX through `eos_dsp_fx_set_global()`;
- set `g_volume`.

Add `uint8_t playing;` to `t_eos_control` and have `eos_publish_control()` publish it. In `eos_dsp_sync_shared()`, detect the edge and call `eos_playhead_play()` or `eos_playhead_stop()`. Do not call play/stop on every block; only on a change.

Then remove `eos_sync_all()`, `eos_sync_part()` and `eos_sync_master()` from the ElectribeOS app. Keep `eos_sync.c` only if a separate external module API still needs it, and make that path explicit.

**Alternative:** finish the SPI transport instead: uncomment the TX/RX rings, implement `dev_dsp_spi_tx_enqueue()`, `dev_dsp_spi_rx_dequeue()`, `dev_dsp_spi_poll()` and `dev_dsp_spi_transfer()`, poll it from `svc_dsp_process()`, and add framing, length checks, an ACK and a timeout. This is more work and still leaves parameters vulnerable to a busy SPI link. Use it for the public `ft_set_module_param()` API, not for the instrument's own knobs.

**Acceptance**

- Pressing PLAY starts the DSP playhead at step 0 and the panel's step display follows it.
- Pressing STOP stops it and releases or silences active voices.
- Turning a part knob changes the sound on the next audio block, not at the next pattern load.
- Changing master FX type, mix, A/B/C is audible immediately.
- A host test publishes a parameter block and checks that the DSP-side cache and coefficients changed.
- No message or parameter update is silently dropped.

### P0.2 Fix the boot and ready handshake

**Evidence**

- `cpu/src/kernel/service/svc_dsp.c:214-220`: after `_dsp_boot()`, the state moves to `STATE_RUN` and `_dsp_signal_ready()` is called unconditionally.
- `cpu/src/kernel/service/svc_dsp.c:392-401`: `_dsp_boot()` calls `dev_dsp_spi_boot()` and ignores its result. `dev_dsp_spi_boot()` returns `void`, so there is no result to check.
- `cpu/src/kernel/service/svc_dsp.c:552-558`: `_handle_system_ready()` is a no-op; the line that would set `g_dsp_ready` is commented out.
- `dsp/src/kernel/service/svc_cpu.c:143-184`: the DSP service has no handshake; `_cpu_init()` contains a `TODO: Handshake`, and no ready message is sent.
- `dsp/src/kernel/main.c:81-131`: `module_init()` runs, then the DSP enters the audio loop, but nothing tells the CPU it got there.

**Consequence**

The CPU considers the DSP ready immediately after handing it the loader. If the loader failed, the DSP is in reset or running garbage, and every later transfer or parameter write fails without a clear panel message. The ready flag is a statement about the CPU's intent, not about the DSP.

**Suggested fix**

- Change `dev_dsp_spi_boot()` to return `bool` (or a status) and check `per_spi2_tx_blocking()`.
- Change `_dsp_boot()` to return the loader result.
- Do not call `_dsp_signal_ready()` after boot. Signal ready only from `_handle_system_ready()` when the DSP sends `SYSTEM_READY`.
- Implement the DSP side: after `module_init()`, send a `SYSTEM_READY` message (with protocol/version) once. Also answer `SYSTEM_CHECK_READY`.
- Add a boot timeout. If no ready message arrives in, say, 500 ms, set a `g_dsp_fault` state and show it on the panel. Retry the reset/boot a bounded number of times, then stop and display a panic screen.
- Clear `g_dsp_ready` whenever the DSP is reset, the guard aborts, or the loader is retried.
- Make the ready message carry the DSP protocol version and reject a mismatch on the CPU.

**Acceptance**

- A loader failure leaves the panel in a visible fault state, not a false "ready".
- A DSP that never sends ready is detected within the timeout.
- A successful boot shows ready only after the DSP message, not after the loader call.
- A host test can drive the state machine through success, timeout and retry.

### P0.3 Make the SPI loader honour ENA

**Evidence**

- `cpu/src/kernel/device/dev_dsp.c:153-171`: `dev_dsp_spi_boot()` sends the whole LDR with one `per_spi2_tx_blocking()` call. The per-byte `_dsp_spi_wait_boot_ena()` loop is commented out.
- `TODO.md:55-75` already records that `bootloader-mess` waits on `_dsp_spi_wait_boot_ena()` around each byte and that one of the two is wrong for the BF523.

**Consequence**

The loader may overrun the DSP's boot ENA window. The image may arrive truncated or shifted, and the failure looks like a dead DSP rather than a loader bug.

**Suggested fix**

- Implement the loader according to the BF523 boot protocol: wait for `PIN_SPI1_ENA` before each byte or block, with a timeout.
- Or use a DMA/block transfer that the DSP's ENA handshake actually supports, and document why.
- Return a distinct error for "ENA never asserted", "SPI timeout" and "short write".
- Add a test or a host-side model of the ENA state machine if the hardware is not available.
- Do not mark the boot complete until the DSP sends its ready message (P0.2).

### P0.4 Fix message dispatch and the byte parser

**Evidence**

- `cpu/src/kernel/service/svc_dsp.c:462-479`: `_handle_message()` has no `break` after `case MSG_TYPE_MODULE:`. Every module message falls through to `MSG_TYPE_SYSTEM`, then to `default`, which calls `PANIC(PANIC_UNHANDLED_STATE)`.
- `cpu/src/kernel/service/svc_dsp.c:481-497`: `_handle_module_message()` also lacks a `break`, though its fall-through is currently harmless.
- `dsp/src/kernel/service/svc_cpu.c:299-314`: `SYSTEM_SET_PORT_STATE` falls through to `SYSTEM_GET_PROFILE`; a set request gets a profile response.
- `cpu/src/kernel/service/svc_dsp.c:406-455` and `dsp/src/kernel/service/svc_cpu.c:238-264`: the receive parser keeps `count` in a static and does not reset it when a new `MSG_START` arrives. A truncated message can bleed into the next one.
- `dsp/src/kernel/service/svc_cpu.c:316-348`: the module handlers read 4 or 8 payload bytes without checking `length` first. The bytes are inside the static buffer, so this is not an out-of-bounds write, but it consumes stale data and makes malformed messages look valid.
- The protocol has no checksum, no message length bound beyond `u8`, and no resynchronisation rule.

**Consequence**

Once RX is restored, the first DSP module message will panic the CPU. A malformed or truncated message can corrupt the next message. A port-state set request returns the wrong answer.

**Suggested fix**

- Add explicit `break`/`return` to every dispatch case. Treat `-Wimplicit-fallthrough` as an error.
- Check `length` before every payload read; return `false` on a short message.
- Reset `count = 0` and the parser state on `MSG_START`.
- Add a message checksum (even a simple XOR or CRC-8) and a maximum payload length constant.
- On a bad message, drop it and return to `PARSE_START`; do not panic the DSP for a malformed byte stream.
- Add a `SYSTEM_READY` case and a `SYSTEM_CHECK_READY` case on the DSP.
- Add a host test that feeds valid, truncated, noisy and interleaved messages.

### P0.5 Make sample upload ordered and complete

**Evidence**

- `common/apps/electribeos/eos_sample.c:175-212`: `eos_sample_upload()` calls `send()` for each chunk and stops on the first failure. It returns the number of bytes accepted, not a status.
- `common/apps/electribeos/eos_wav.c:170-210`: `eos_wav_import()` streams the data through the same `send()` callback.
- `cpu/src/apps/electribeos/eos_app_sample.c:99-105`: `_ipc_send()` returns true only when `dev_dsp_ipc_transfer()` returns `IPC_SUCCESS`.
- `cpu/src/kernel/device/dev_dsp_ipc.c:50`: the transfer queue is 32 entries. A large WAV is many more than 32 chunks.
- `cpu/src/apps/electribeos/eos_app_sample.c:195-214`: after the import returns, the code registers the sample header if `uploaded > 0`, without checking that the full sample was accepted.
- `dev_dsp_ipc_transfer()` is asynchronous: it queues a transfer and returns. Completion is delivered later through `dev_dsp_ipc_poll()`.

**Consequence**

A WAV can be registered before its chunks have reached DSP memory. A full queue can truncate the upload, and the registry will still describe a sample whose tail is missing or stale. The DSP may start a voice on a partially written arena block.

**Suggested fix**

- Make the import completion-based: wait until every chunk has completed, or use a completion counter and only register after it reaches the expected count.
- Check `uploaded == expected_bytes` before `eos_sample_register()`; on a short upload, unregister the slot and leave the old sample intact.
- If the queue can fill, either block/yield until space is available or size the chunk count to the queue depth and drain between chunks.
- Add a timeout and a user-visible error ("sample upload failed").
- Keep the DSP registry publication last, after all data is in memory.
- Consider writing the sample through the same shared-memory path as parameters if EMIFA transfer proves unreliable, but do not mix "queued" and "complete" semantics.

**Acceptance**

- A WAV larger than the IPC queue imports completely and plays its final frames.
- A deliberately failed chunk leaves the old sample usable and the slot unchanged.
- A host test with a queue-limited fake transport proves the ordering.

### P0.6 Remove the pattern double-buffer race

**Evidence**

- `cpu/src/apps/electribeos/eos_publish.c:80-115`: `eos_publish_pattern()` chooses `pattern[seq & 1]`, writes the whole structure, then publishes `dest->seq`.
- `common/apps/electribeos/eos_playhead.c`: `eos_playhead_offer()` copies from the shared pattern into the DSP's local pattern when it sees a newer `seq`.
- `common/apps/electribeos/eos_pattern.h`: `t_eos_dsp_pattern` and `pattern[2]` exist, and `EOS_ACK_MAGIC` is defined, but no producer/consumer ownership or acknowledgement is used.
- `eos_playhead_ack()` is not used by the CPU publisher.

**Consequence**

The CPU can publish sequence 3 into slot 1 while the DSP is still copying sequence 1 from slot 1. The DSP can then copy a half-old, half-new pattern. The window is small but real, and it grows with pattern size and CPU load.

**Suggested fix**

Choose one and document it:

1. **Acknowledgement ownership:** the CPU may only write a slot the DSP has acknowledged as free. The DSP publishes an ACK after it has finished copying. This is what `EOS_ACK_MAGIC` appears to be for.
2. **Triple buffer:** three slots, with a published index and a claimed index; the producer never writes the slot the consumer is reading.
3. **Sequence-locked copy:** the DSP copies, re-reads `seq`, and retries if it changed; the CPU never reuses a slot until the DSP's observed sequence is at least two behind.

Whichever is chosen, add a host test with a producer thread or a deterministic interleaving hook that fails on the current code and passes after the fix.

## P1 — make it stable and correct

### P1.1 Apply locks on the frame of their step

**Evidence**

- `dsp/src/modules/electribeos/electribeos.c:104-113`: `eos_playhead_advance()` triggers the step, then `_apply_live()` runs, then `eos_dsp_apply_locks(g_last_step)` runs, then `_render()`.
- `dsp/src/modules/electribeos/eos_dsp_clock.c:66-88`: `eos_dsp_apply_locks()` applies entries with `entry->step <= step`, so a lock that arrives after the DSP has passed its target is applied at the next step change, not at the target frame.
- `cpu/src/apps/electribeos/eos_lock.c:106-127`: `eos_lock_service()` schedules `state->step + 1` from the CPU's view of the playhead. If the DSP is already at that step, the lock is late.
- `eos_lock_schedule()` returns a count of pushed locks, but `eos_app.c` ignores it. When the lock ring is full, locks are silently dropped.
- `EOS_LOCK_RING` is 64, while one step can carry up to 16 parts times `EOS_STEP_LOCK_COUNT` locks.

**Suggested fix**

- Apply locks for the new step before triggering the step and before starting live voices. Use the playhead's current step, not a frame count.
- Give the CPU a small lead: schedule step N+1 while the DSP is still on N, and assert the DSP never sees a lock for a step it has already passed.
- If a lock is late, count it and expose the count; do not silently apply it at the wrong time.
- Size the ring for the worst case or drain/backpressure it.
- Add a test that schedules a lock for step 5, advances the DSP, and asserts the parameter is already changed on the first frame of step 5, including reverse and ping-pong modes.

### P1.2 Validate the shared block and honour its sequence numbers

**Evidence**

- `dsp/src/modules/electribeos/eos_dsp_clock.c:90-134`: `eos_dsp_sync_shared()` reads `shared->mods`, `shared->gain`, `shared->control` and `shared->samples` but never checks `shared->magic` or `shared->version`.
- `shared->control.control_seq` is published but not read.
- `shared->mods.seq` is published but not read; `_modulate()` reads the live array every control block.
- `shared->gain.seq` is published but not read; `g_scene_gain[]` is rebuilt from the live array every control block.
- `shared->samples.seq` is read, but the registry contents are not validated against the arena.
- `EOS_SHARED_VERSION` is 2 and must be bumped when the block changes.

**Consequence**

A version mismatch or a torn write becomes audio corruption rather than a rejected block. The `seq` fields exist but do not protect anything.

**Suggested fix**

- On `module_init()`, check `magic` and `version`; refuse to render and report a fault on mismatch.
- Keep shadow `g_mods_seq`, `g_control_seq` and `g_gain_seq`; copy only when the sequence changes, with a barrier around the copy.
- For multi-field blocks, copy into a local snapshot, then re-read `seq`; retry if it changed.
- Validate every sample entry (`offset`, `frames`, `channels`, `rate`, `loop_end`) against `EOS_SAMPLE_ARENA_BYTES` before use.
- Bump `EOS_SHARED_VERSION` for every ABI change and add a host test that rejects a wrong version.

### P1.3 Stop dropping note-offs in the live ring

**Evidence**

- `common/apps/electribeos/eos_live.c:102-126`: `_push()` returns `false` when `eos_live_pending() >= EOS_LIVE_RING`.
- `eos_live_note_off()` uses the same `_push()`, so a full ring drops note-offs first.
- `EOS_LIVE_RING` is 32; a fast pad performance plus a busy control loop can fill it.

**Consequence**

A dropped note-off leaves a voice sounding until its envelope ends, and the key can appear stuck. The failure is silent.

**Suggested fix**

- Give note-offs priority: if the ring is full, overwrite the oldest entry or reserve space for note-offs.
- Or maintain a `held[part]` bitmap and, on overflow, release all held notes for the affected part before dropping.
- Return a status from `eos_live_note_on/off()` and surface a drop counter in diagnostics.
- Add a test that fills the ring and proves every note-off is delivered.

### P1.4 Make velocity sensitivity real

**Evidence**

- `dsp/src/modules/electribeos/eos_dsp_voice.c:267`: `voice->gain = (float)vel / 127.0f;` This is a fixed linear velocity law.
- `EOS_P_AMP_VELOCITY` exists in the parameter table (`common/apps/electribeos/eos_param.c`), is shown on the part page, and is saved in the patch, but no DSP file reads it.
- The mod matrix can route `EOS_SRC_VELOCITY`, but that is a separate modulation path, not the amp velocity control the panel exposes.

**Consequence**

The AMP VELOCITY knob does nothing. Every patch uses the same linear velocity response, and the parameter is another saved value that does not affect the sound.

**Suggested fix**

- Read `EOS_P_AMP_VELOCITY` in `eos_dsp_voice_start()` and combine it with the raw velocity. Define the law explicitly, for example:
  - 0 = velocity ignored (always full gain);
  - 512 = linear;
  - 1023 = strongly velocity-sensitive.
- Keep the calculation in `eos_dsp_voice_start()` so it is not on the per-sample path.
- Add a host test that starts the same note at velocity 32, 64 and 127 with three AMP VELOCITY values and asserts the expected gain ordering.
- If the parameter is not wanted, remove it from the UI and the patch rather than leaving a dead control.

### P1.5 Bound the sample allocator and bank

**Evidence**

- `common/apps/electribeos/eos_sample_arena.c`: `eos_sample_arena_alloc()` accepts a size and searches the registry; it does not reserve or check a header size against the arena before returning an offset.
- `common/apps/electribeos/eos_sample_arena.c`: `eos_sample_register()` computes `eos_sample_bytes(header)` and checks the end against the arena, but the caller can still pass a header whose frames/rate imply more bytes than were uploaded.
- `dsp/src/modules/electribeos/eos_sample_bank.c`: `eos_sample_bank_apply()` trusts `entry->offset`, `frames`, `channels` and `loop_end` from the shared registry.
- `eos_dsp_voice_start()` uses `entry->frames` and `entry->rate` to prepare a read head.

**Suggested fix**

- Give the allocator a `header_bytes` parameter or reserve a fixed header before the first-fit search.
- Validate `offset + frames * channels * 2 <= EOS_SAMPLE_ARENA_BYTES` in the DSP before preparing a head; clear the slot and count an error if not.
- Validate `rate != 0`, `channels` is 1 or 2, and `loop_end <= frames`.
- Make the CPU import path compute the exact byte count and refuse to register if it differs from what was uploaded.
- Add host tests with a zero-length sample, an over-long sample and a bad registry entry.

### P1.6 Make storage failures visible and recoverable

**Evidence**

- `cpu/src/apps/electribeos/eos_storage_fatfs.c:103-139`: `eos_storage_fatfs_mount()` returns `-FRESULT` on failure, but `eos_storage_fatfs()` at `:182-191` simply returns `NULL` when the mount fails.
- There is no `f_mkfs()` path for a card that is present but not FAT-formatted.
- `eos_storage_fatfs_poll()` re-mounts on insertion, but the panel does not report a failed mount.
- `cpu/src/apps/electribeos/eos_storage.c:48`: `EOS_STORAGE_RECOVER_MAX` is 8, so a directory with more than eight interrupted `.tmp` or `.bak` files leaves the rest unresolved.

**Suggested fix**

- Return a specific status from the storage layer and show it on the panel ("no card", "card not FAT", "mount failed").
- Offer a user-confirmed format path, or at minimum a documented recovery instruction; do not silently ignore `FR_NO_FILESYSTEM`.
- Make recovery iterate until no `.tmp`/`.bak` files remain, or raise the cap and report leftovers.
- Add a host test for a card with `FR_NO_FILESYSTEM` and for more than eight backups.

### P1.7 Validate patch files semantically

**Evidence**

- `cpu/src/apps/electribeos/eos_patch.c:785-828`: `_read_parts()` clamps `engine`, but does not clamp `midi_ch`, `pad`, `scale` or `root`.
- `cpu/src/apps/electribeos/eos_patch.c:830-900`: `_read_patterns()` clamps `length` and `play_mode`, but does not clamp `note`, `vel`, `gate`, `prob`, `ratchet` or `micro`.
- `_read_scenes()` reads `mute`/`solo` as raw `u16`; only the low 16 parts are meaningful.
- The CRC protects against corruption, not against a malicious or hand-edited file that is internally consistent.

**Suggested fix**

- Add `eos_patch_validate()` after a successful read:
  - `midi_ch <= 15`, `pad < EOS_PAD_COUNT`, `scale`/`root` within their enums;
  - `note <= 127`, `vel <= 127`, `gate <= 100`, `prob <= 100`;
  - `mute`/`solo` masked to `EOS_PART_COUNT` bits;
  - chain entries point to valid pattern slots.
- On failure, keep the previous pattern and return a distinct error; do not install a half-valid patch.
- Add a fuzz-style host test that mutates every field and asserts no out-of-range value reaches the DSP.

### P1.8 Reduce panel and screen work in the 1 kHz loop

**Evidence**

- `cpu/src/apps/electribeos/eos_app_panel.c:77-122`: `eos_app_panel_paint()` calls `_paint_leds()` on every application loop.
- `_paint_leds()` calls `ft_set_led()` for every pad and bar LED, then `_paint_display()`.
- `cpu/src/kernel/service/svc_panel.c:257-266`: `svc_panel_set_led()` enqueues an MCU message every call; it does not compare against `g_led_current_brightness[]`.
- `_paint_display()` calls `eos_screen_draw()` for the full 128x64 frame and `_flush_gfx()`.
- `eos_app_panel.c:164`: `eos_screen_tick(&g_screen, 16u)` is called on every 1 ms loop, so toast/animation time advances about 16 times faster than wall time.

**Consequence**

The user task spends a large fraction of its budget drawing and enqueueing LED messages that did not change. The MCU queue can fill. Toast messages disappear almost immediately.

**Suggested fix**

- Paint LEDs and the screen at 30-60 Hz, not at the control rate. Use a dirty flag or compare the new LED/display state with the last shown state.
- In `svc_panel_set_led()`, return early when `g_led_current_brightness[led_index] == brightness`.
- Pass the actual elapsed milliseconds to `eos_screen_tick()` (or call it from a 16 ms timer) instead of hard-coding 16.
- Keep the pixel-level diff in `_flush_gfx()`; it is the right idea.
- Measure a full frame and a full dirty flush against the `TODO.md` P0 gate (16 ms render, 32 ms flush).

### P1.9 Add the missing master volume and wire the unimplemented knobs

**Evidence**

- `EOS_DSP_VOLUME_PARAM` is defined (`common/apps/electribeos/eos_proto.h:73`) and handled by the DSP (`dsp/src/modules/electribeos/eos_dsp_module.c:119-121`), but no CPU path sends it.
- There is no `EOS_M_VOLUME` in `eos_master_param`; the master enum is only FX type, mix, A/B/C and tempo sync.
- The following parameters are exposed in the UI/param table but are not read by the DSP:
  - `EOS_P_OSC1_FM_RATIO`, `EOS_P_OSC1_PHASE`
  - `EOS_P_OSC2_FM_RATIO`
  - `EOS_P_OSC3_MODE`
  - `EOS_P_DRIVE`, `EOS_P_KEYTRACK`
  - `EOS_P_LFO1_TYPE`, `EOS_P_LFO1_DEPTH`
  - `EOS_P_LFO2_TYPE`, `EOS_P_LFO2_DEPTH`
  - `EOS_P_MFX_SEND`
- `EOS_P_LFO1_RATE` and `EOS_P_LFO2_RATE` are read, but the LFO shape is fixed to sine/triangle in `_modulate()`; the type and depth knobs do nothing.
- `EOS_M_TEMPO_SYNC` is defined but unused.

**Suggested fix**

- Add `EOS_M_VOLUME` to the master enum, a UI control for it, and publish it with the parameter block. Apply it once per sample in the DSP master stage.
- For each parameter above, either implement it in the DSP or remove it from the UI/param table until it works. A knob that does nothing is worse than an absent knob.
- If the scope is "make it functional", the minimum is to mark unimplemented parameters in `eos_param_info` and hide them; the better fix is to implement drive, keytrack, velocity sensitivity, LFO type/depth and per-part MFX send.
- Add a host test that walks every `EOS_P_*` parameter, changes it, and asserts that at least one DSP observable changes (or that it is explicitly marked unsupported).

### P1.10 Add DSP fault detection and recovery

**Evidence**

- `cpu/src/kernel/service/svc_dsp.c:188-190`: `dev_dsp_guard_overrun()` aborts outstanding transfers, but there is no reset or reboot of the DSP.
- `dsp/src/kernel/main.c:155-158`: `fatal_error()` loops forever with no output and no signal to the CPU.
- `eos_dsp_sync_shared()` updates the playhead state, but the CPU never checks whether it has stopped advancing while `g_playing` is true.

**Suggested fix**

- Add a heartbeat or a playhead-advance counter in the shared block. If it stops changing for a defined period while transport is playing, mark the DSP faulted.
- On fault, stop transport, mute the output, show a panel message, and attempt a bounded DSP reset/reboot.
- Make `fatal_error()` at least toggle a GPIO or write a fault word in the shared block before halting, so the CPU can see it.
- Add a test that simulates a stalled DSP and asserts the CPU leaves the playing state.

## P2 — make it neat

### P2.1 Remove or wire the dead CPU sequencer

`cpu/src/apps/electribeos/eos_engine.c`, `eos_seq.c` and `eos_voice.c` implement a second sequencer/voice allocator that the ElectribeOS app does not use. `eos_engine.c` says it sends only changed parameters, but it is not called from `app_init()` or `app_run()`. `eos_seq.c` is linked into the host suite but has no tests; `eos_engine.c` and `eos_voice.c` are not linked.

Having two sequencers is a maintenance trap: a fix in one will not reach the other. Either delete these files and their headers, or move them under an explicit `legacy/` or `host-only/` directory with a comment saying they are not part of the instrument. Do not leave them as a third source of truth.

### P2.2 Remove or implement unused shared fields

- `t_eos_dsp_pattern.tempo_milli`, `.gate_mask` and `.fill` are written by `eos_publish_pattern()` but the DSP reads the corresponding values from `t_eos_control`. Either remove them from the pattern or make the DSP use them consistently.
- `t_eos_control.control_seq` is published but never read.
- `t_eos_mod_publish.seq` and `t_eos_gain_publish.seq` are published but never read.
- `EOS_ACK_MAGIC` and `eos_playhead_ack()` exist but are unused.
- `t_eos_dsp_part.flags` and `t_eos_dsp_step.pad` are written but not read by the DSP.
- `g_mfx[]` in `eos_dsp_fx.c` is a second copy of the master FX values; after the parameter block is added, keep one owner.

Every unused field in a shared ABI is a future version bump. Remove what is not used, or document why it must stay.

### P2.3 Give parameters real names on the DSP side

`dsp/src/modules/electribeos/eos_dsp_module.c:175-183`: `module_get_param_name()` returns `"P"` for every parameter. `module_get_param_count()` returns only `EOS_PART_PARAM_COUNT` and does not include the global parameters. If `ft_get_module_param()` or a host tool is meant to enumerate parameters, this makes it useless.

Either implement the names from `eos_param_info()` (shared with the CPU) or document that the DSP-side name API is a stub and remove it from the public surface.

### P2.4 Take the remaining library calls off the render path

`TODO.md` item 5 removed most `powf` calls, but the following remain:

- `dsp/src/modules/electribeos/eos_dsp_clock.c:207-211`: `sinf()` and `fabsf()` for the two LFOs, 32 calls per block at 16 parts.
- `common/apps/electribeos/eos_env.c`: `powf()` in the filter-envelope gain.
- `common/apps/electribeos/eos_mod.c`: `powf()` in the pitch-scale helper.
- `common/apps/electribeos/eos_glide.c`: `powf()` on note start.
- `common/apps/electribeos/eos_fx_engine.c`: `tanhf()`, `sinf()` and `powf()` in the effects.

These are not all on the per-sample path, but the DSP has no FPU, so each call is library code. Replace the LFO sine with a table lookup (the oscillator already has a sine table), replace `powf()` with the existing exponential/note tables where possible, and measure with `bench_dsp` and `icount`. Do not convert to fixed point without a target measurement; `TODO.md` item 4 already showed that the host count is not a reliable guide for the envelope conversion.

### P2.5 Add a boot log and a panic screen

`TODO.md` P0 already asks for this. The current code has no persistent fault path: `fatal_error()` is an infinite loop, and `app_init()` returns `false` without a panel message. Add:

- a small boot log ring in RAM (last N messages) shown on the panel when boot fails;
- a panic screen with the fault code and the last message;
- a serial or USB path to dump the same log;
- a way to clear the log and retry.

This is also the fastest way to diagnose the P0 boot handshake on real hardware.

### P2.6 Keep the host suites honest

Add tests for every P0/P1 fix, not just the existing behaviour:

- CPU-to-DSP parameter publication and DSP cache application;
- transport edge (play/stop) and playhead state;
- boot state machine success, timeout and retry;
- message parser valid/truncated/noisy/interleaved;
- pattern double-buffer interleaving;
- lock timing at the first frame of a step, including reverse and ping-pong;
- live-ring overflow with note-offs;
- velocity sensitivity across AMP VELOCITY values;
- pitch modulation on a sounding voice (this already works through `g_mod_pitch[]`; keep it covered);
- sample upload completion and short-upload rejection;
- shared-block version rejection;
- patch field validation;
- storage mount failure and format path;
- LED deduplication and screen tick timebase.

Run:

```sh
make -C test clean test dsp sanitize syntax kernel_syntax
```

and, when the target is available:

```sh
make -C test bench_dsp
BENCH_VOICES=32 ./test/bench_dsp
make -C test bench_pcs icount
BENCH_MARK=1 BENCH_VOICES=32 ./test/icount ./test/bench_pcs > /tmp/pcs.txt
python3 test/icount_report.py bench_pcs /tmp/pcs.txt --top 10
```

Update the cost table in `ELECTRIBEOS.md` only with a measurement, and say which measurement it is.

## Suggested order of work

### Phase 1 — the instrument plays

1. P0.1 shared parameter block and transport in `t_eos_control`; remove `eos_sync` from the app.
2. P0.2 boot result and ready message; P0.3 ENA-aware loader.
3. P0.4 dispatch breaks, length checks and parser reset.
4. P1.9 master volume and the minimum parameter set needed for the default patch to match the DSP.
5. Host tests for transport, parameter apply and boot state machine.

Done when PLAY starts the sequencer, a knob changes the sound, and a loader failure is visible.

### Phase 2 — the instrument stays correct

1. P0.6 pattern ownership/ack.
2. P1.1 lock timing.
3. P1.2 shared sequence validation.
4. P1.3 live note-off handling.
5. P1.4 velocity sensitivity.
6. P1.5 sample bounds.
7. P1.6 storage errors and recovery.
8. P1.7 patch validation.
9. Host tests for each.

Done when a pattern plays, records, saves, loads and survives a card pull without stuck notes or corrupt samples.

### Phase 3 — the instrument feels finished

1. P1.8 panel/screen rate and LED deduplication.
2. P1.10 DSP fault detection.
3. P2.1 dead sequencer removal.
4. P2.2 shared-field cleanup.
5. P2.3 parameter names.
6. P2.4 render-path library calls, with measurements.
7. P2.5 boot log and panic screen.
8. Update `ELECTRIBEOS.md`, `ELECTRIBEOS-CONTROLS.md` and `TODO.md`.

## What not to do yet

- Do not add new effects, unison, audio recording, streaming or a plugin host before the P0 gates pass. `TODO.md` already says this; the command-path bug makes it even more important.
- Do not claim 32-voice polyphony. The repository's own model fits about 14 voices at 48 kHz; 32 is a stress test.
- Do not convert the envelopes to fixed point based on host counts alone. `TODO.md` item 4 showed the host count is a proxy; measure on the target.
- Do not bump `EOS_SHARED_VERSION` without checking both sides and adding a version test.
- Do not make the host suite green by weakening a test. The host suites are the only automated verification this project has.

## One-paragraph summary

The engine and the host tests are in good shape. The instrument is not, because the CPU cannot talk to the DSP: the SPI transmit queue is commented out, the receive path is commented out, the ready flag is raised by the CPU without a DSP message, and the sample upload is asynchronous while the registry is published synchronously. Fix the command path first, preferably by putting the parameter state in the shared block and adding a transport flag, then fix the boot handshake, then the double-buffer, lock timing, live-ring and sample-ordering issues. After that, remove the dead CPU sequencer and take the remaining library calls off the render path with measurements, not guesses.

## Implementation status (2026-12-09)

The audit above is the original review. This tree now carries the following
changes; the source, not this list, is the authority.

- P0.1: parameters and transport travel in the shared block. The app no longer
  calls `eos_sync_*`; `eos_sync` remains as a tested external helper.
- P0.2/P0.3: the loader reports success, the ready wait is bounded and retried,
  the CPU polls the boot SPI while waiting, and the DSP sends `SYSTEM_READY`
  after `module_init()`.
- P0.4: the byte parser resets on a start byte and accepts zero-length
  payloads; unknown messages no longer panic the DSP service.
- P0.6: the DSP copies each new pattern into one of two local SDRAM buffers,
  re-reads its sequence, and never overwrites the buffer the playhead is
  reading.
- P1.1: step locks are applied before the first note of the step, not after it.
- P1.2: the DSP checks magic/version, honours control/mod/gain/parameter
  sequences, stages copies before applying them, and validates the shared
  version in the host suite.
- P1.3: a full live ring replaces the newest event for a release instead of
  dropping the release.
- P1.4: `AMP_VELOCITY` now blends a fixed level with linear velocity.
- P0.5 (partial): a sample replacement keeps the old registry entry until the
  full upload succeeds, and a short upload is rejected. Large files can still
  hit the 32-entry IPC queue; completion-based backpressure is not implemented.

Still open: P1.5 (allocator/bank hardening beyond the existing checks), P1.6
(storage error recovery), P1.7 (deeper semantic patch validation), P1.8 (panel
rate), P1.9 (master volume and the remaining knobs), P1.10 (DSP fault
recovery), and the P2 cleanup items. The host suites pass, but none of this has
run on hardware.
