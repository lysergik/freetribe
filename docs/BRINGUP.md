# Hardware bring-up and evidence

Status: procedure, not evidence
Owner: integrator
Last reviewed: 2026-12-11

This is the single board session that can close the nine blocked tasks in
`docs/TASKS.md`. The ARM emulator in `docs/EMULATOR.md` is a host aid; it does
not replace this session. It is not a completion claim. The status words stay
`blocked` until the evidence named here exists, and no host test is allowed
to substitute for a board observation.

## What one session covers

| Task | Evidence this session must produce |
| --- | --- |
| P1.0a | A TRS sysex capture with the kernel boot lines |
| P1.1 | The same capture showing the board, startup, task, panel and DSP stages |
| P1.2 | `SYSTEM_READY`, the protocol version, and a visible fatal screen on a forced fault |
| P1.2a | The primary and the `attenuate` fallback both booting, or a named failure |
| P1.3 | The `eos dsp profile period=... cycles=...` line |
| P1.4 | A pattern walks and a pad sounds while PLAY runs |
| P1.5 | A pad and a panel edit while audio runs, with no dropout |
| P1.6 | A saved pattern survives a power cycle and loads |
| P1.7 | A WAV imports, assigns, plays, and plays again after a reboot |

## Preconditions

- An Electribe 2 or 2S board, its power supply, and a way to flash the kernel.
- A TRS MIDI output and a MIDI interface the host can open.
- `mido` and a MIDI backend: `pip install mido python-rtmidi`.
- A FAT-formatted SD card and one known-good WAV.
- A camera or screen capture for the fatal-screen evidence.

Build the images first:

    ./build.sh firmware

The kernel embeds the primary DSP image and the `attenuate` fallback. Confirm
the build produced `build/kernel/kernel.bin`, `build/dsp/boot.ldr` and
`build/dsp/attenuate.ldr`.

## Capture the sysex log

Connect the board's TRS MIDI output to the interface and start the monitor
before powering the board:

    python3 tools/sysex_monitor.py > /tmp/eos-boot.log

The firmware sends each line as `F0 <text> F7`; the monitor prints the text.
Leave it running for the whole session. The checker has a self-test; it also
runs in `make -C test docs`. Keep separate logs for the normal, fault and
fallback runs:

    /tmp/eos-boot.log
    /tmp/eos-fault.log
    /tmp/eos-fallback.log

## Session 1: boot log (P1.0a, P1.1)

1. Flash the kernel and power the board with the DSP in its normal state.
2. Confirm the monitor prints the boot lines. The required set is:

       eos boot
       boot board devices: ok
       boot startup scheduler: ok
       boot tasks display: ok
       boot tasks panel: ok
       boot tasks dsp: ok
       boot tasks midi: ok
       boot tasks services: ok
       boot panel: ok
       boot dsp: ok

3. Run the checker:

       python3 tools/verify_bringup_log.py /tmp/eos-boot.log

A normal boot must report `P1.0a/P1.1 boot log: PASS`, `P1.2 DSP ready:
PASS` and a `P1.3 DSP profile` line. If a line is missing, record which one;
do not mark P1.0a or P1.1 done.

## Session 2: DSP ready, fault, fallback and profile (P1.2, P1.2a, P1.3)

### Normal ready and profile

The normal log must contain:

    eos dsp boot
    eos dsp ready
    eos dsp profile period=<n> cycles=<n>

Record the period and cycle values. P1.3 is complete only when the real
measurement replaces or explicitly labels the 400 MHz and one-IPC
assumptions in `ELECTRIBEOS.md`. Update the measurement table with the
numbers and the command that produced them.

### Forced fault

Hold the DSP in reset (or use the board's reset line) and boot again with a
separate capture:

    python3 tools/sysex_monitor.py > /tmp/eos-fault.log

The fatal screen must name the failure, normally `DSP boot failed: no ready`.
The log should contain an `eos dsp failed` line. Check it with:

    python3 tools/verify_bringup_log.py /tmp/eos-fault.log \
        --require-fault --allow-no-ready

Photograph the fatal screen. A missing fault screen is a real P1.2 failure,
not a pass.

### Fallback

Build a deliberate primary fault (for example a test DSP image built with a
different `DSP_PROTOCOL_VERSION`; do not ship that test image) and keep the
`attenuate` fallback selected. Capture a third log and expect:

    eos dsp fallback: <reason> (<n> bytes)
    eos dsp fallback ready

Check it with:

    python3 tools/verify_bringup_log.py /tmp/eos-fallback.log \
        --require-fallback --allow-no-profile

If the fallback does not reach `eos dsp fallback ready`, record the exact
fault reason and leave P1.2a blocked.

## Session 3: pattern and panel (P1.4, P1.5)

1. Load a pattern from the card, press PLAY, and confirm the step advances.
2. Press a pad and confirm it sounds without stopping the sequence.
3. While the pattern plays, turn an encoder and press a panel button. Confirm
   the parameter changes and the audio does not drop out.
4. Record a short audio capture and note the step and the pad result.

P1.4 and P1.5 are done only when both the audio and the panel observation
exist; the host route tests are not target evidence.

## Session 4: SD card round trip (P1.6)

1. Save one pattern to a card slot.
2. Power the board off and on.
3. Load the same slot and confirm the pattern, tempo and part data survive.
4. Repeat with a deliberately bad or missing card and confirm the panel shows
   the mount or load error rather than a false success.

## Session 5: WAV round trip (P1.7)

1. Import one WAV with WRITE.
2. Assign it to a part with SHIFT + ENTER.
3. Play it before the reboot.
4. Reboot, load the pattern and the sample, and play the same part again.
5. Record the import, assignment and both playback results.

## Evidence record

Fill this in after the session and keep the logs and captures together:

| Task | Evidence | Result |
| --- | --- | --- |
| P1.0a | `/tmp/eos-boot.log`; checker PASS | |
| P1.1 | `/tmp/eos-boot.log`; all stage lines | |
| P1.2 | normal ready plus `/tmp/eos-fault.log`; screen photo | |
| P1.2a | `/tmp/eos-fallback.log`; checker PASS | |
| P1.3 | `eos dsp profile period=... cycles=...` | |
| P1.4 | audio capture; step and pad observed | |
| P1.5 | panel edit and pad while audio ran | |
| P1.6 | save, power cycle, load | |
| P1.7 | WAV import, assign, play, reboot, play | |

## After the session

Update only what the evidence supports:

- `docs/TASKS.md`: move a task from `blocked` to `done` with the evidence
  link, or keep it blocked and record the exact failure.
- `docs/STATUS.md`: add the target observation and its status word.
- `ELECTRIBEOS.md`: replace the clock assumptions with the measured profile.
- `docs/DSP.md` or `docs/DEBUG.md`: record any boot, fallback or sysex detail
  that differed from the procedure.

Do not copy a host-test result into the target ledger. A green host suite
means the logic is ready for the session; it does not mean the session
happened.
