# TODO

In the order they should be done. Each item says why it is here and what
makes it done; a number without a measurement behind it does not belong in
this file.

## P0 gates

No release or "firmware ready" claim holds until each of these has recorded
evidence, because nothing in this repository has run on an Electribe 2.

- [ ] The cross build links: `./build.sh firmware` produces both images.
      It cannot today: the `ft_*` API layer is still `#if 0` (item 0).
- [ ] The kernel boots and the DSP completes its start up handshake.
- [ ] A pattern plays with no dropout at 48 kHz, with the clock and the cycle
      cost measured rather than assumed.
- [ ] A pattern saves, loads and survives a power cycle on the card.
- [ ] A WAV imports and plays.
- [ ] MIDI notes arrive from a controller.

The ordered list below is the engineering work; the gates above are what a
release depends on.

## 0. Make the firmware link

`cpu/src/api/freetribe.c` defines `ft_init()` and nothing else: the body that
implements `ft_register_panel_callback`, `ft_set_led`, `ft_print`, the MIDI
and the DSP calls is inside `#if 0`, written against a
`midi_register_event_handler()` that `svc_midi` no longer has. The ElectribeOS
app calls those symbols, so no amount of kernel or storage work can produce an
image until this is done, and `kernel_syntax` parses the file without seeing
the disabled block.

Done when `ft_*` is implemented against the services as they are, MIDI events
reach the app through `knl_post_user_event` the way panel events already do,
and `./build.sh firmware` links.

## 1. Take the float arithmetic down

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

## 2. Table the last control rate library calls

128 `powf`-class calls a block remain at idle, in `_apply_cutoff`
(`30 * 1000^cutoff`) and `_note_hz` (`440 * 2^(n/12)`), plus a `sqrtf` for the
filter's stability limit. A 1024 entry exponential table with interpolation,
indexed by cutoff or note, removes them; the sine table already in the engine
shows the shape of the change.

Done when a `BENCH_VOICES=0` count shows no `powf` in the profile and the
filter sweep test still tracks the measured cutoff.

## 3. Put it on a board

Nothing in this repository has run on an Electribe 2. The firmware has never
been linked, the images have never been flashed and the two assumptions the
whole budget rests on (a 400 MHz clock, one instruction per cycle) have never
been timed. `./build.sh firmware` produces `build/kernel/kernel.bin` and
`build/dsp/boot.ldr`; OpenOCD and the debug presets are there for the rest.

The task plane is part of this: `knl_tasks.c` starts the panel, display and
DSP tasks and `usr_main` pumps the events they post, and none of it has run.
The panel task polls on a 4 ms ceiling because `dev_mcu` raises no receive
notification; replacing that with a notification is part of the same boot.
The first boot log should say whether the scheduler starts at all, whether the
startup task deletes itself cleanly, and whether the panel task's packets
arrive in the user task.

Done when a boot log comes back over serial, the DSP reports its start up
version handshake, and a measured loop replaces the two assumptions in
`ELECTRIBEOS.md`.

## 4. Make CI build the firmware

The host suites run on every push; the cross compilations have never run
anywhere but a developer's machine. `ubuntu-latest` plus `./build.sh
--install` is enough, with the Blackfin tarball cached between runs.

Done when a red firmware build on a branch is visible on the pull request.

## 5. SD card, on the card

FatFS is wired up and the file formats have host tests, but every storage
path has only been exercised against a stream backend. The card's timing,
the block size and the write pattern are all unknown.

Done when a pattern saves, loads and survives a power cycle on hardware, and
a WAV imports.

## 6. MIDI, and the card over USB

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
volume is *not* the design.

The DSP request timeout is wired (`dev_dsp_guard`): 100 ms without a reply
and the state machine aborts the DMA channel. Like everything else here it
has only run on the host, and 100 ms is a judgement, not a measurement - the
first boot log should say how long the DSP actually takes to answer.

Done when a host mounts the card while the ElectribeOS is in USB mode, writes
a WAV, and the ElectribeOS sees it after leaving USB mode; and notes arrive
from a controller into the live ring with the stack watermarks read out.

## 7. Sample streaming

Samples live in a fixed arena; the bank caches what fits. Streaming from SD
inside the render path is not possible, so the policy for what is resident
and what is reloaded belongs in a pre-roll step.

Done when a kit larger than the arena plays without a dropout in a recorded
pass.

## 8. Keep the documents true

Every increment ends with `README.md`, `ELECTRIBEOS.md` and
`ELECTRIBEOS-CONTROLS.md` matching the code, every number traceable to a
measurement in this repository, and every assumption labelled as one.
