# ElectribeOS — control map and workflow

Status: physical control contract
Owner: UI workstream
Last reviewed: 2026-12-10

This is the contract between the panel and the engine. It lists every
control the hardware actually has (from the firmware's own input tables,
`cpu/src/kernel/service/svc_panel.h`) and says what each one does. The
workspace model and screen behaviour are in [`docs/UI.md`](docs/UI.md); the
status ledger is [`docs/STATUS.md`](docs/STATUS.md).

The workspace names are the ones in [`docs/UI.md`](docs/UI.md): `PERFORM`,
`SEQUENCE`, `SOUND` and `LIBRARY`, with the `SCENE` and `SYSTEM` overlays.
The sections below use those names. A screen button still selects a screen;
`KEYBOARD` changes the pad mode without leaving `PERFORM`.

Page 1 of the knobs follows the printed labels. Pages 2 to 6 are edit pages;
the screen names the target and shows the value while the knob moves. A
control that is not reachable without a menu is not a performance control.

## Inventory

### Encoders (turn only)

| # | Name | LED |
| --- | --- | --- |
| 0 | MAIN | `LED_MAIN_ENC` |
| 1 | OSC | `LED_OSC_ENC` |
| 2 | FILTER | `LED_FILTER_ENC` |
| 3 | MOD | `LED_MOD_ENC` |
| 4 | INSERT | `LED_INSERT_ENC` |

Input indices for OSC/FILTER/MOD are 1/2/3; MAIN and INSERT have LEDs and
transport `ENCODER_EVENT` but no index in the firmware's table yet, so the
map below treats index 0 as MAIN and index 4 as INSERT until they are
confirmed on hardware.

### Knobs (0..1023, relative to their current value)

`LEVEL 0x00`, `PAN 0x01`, `PITCH 0x02`, `RESONANCE 0x03`, `EG 0x04`,
`MOD_DEPTH 0x05`, `ATTACK 0x06`, `IFX_EDIT 0x07`, `DECAY 0x08`,
`OSC_EDIT 0x09`, `MOD_SPEED 0x0A`.

They are one physical row of eleven knobs above the pads; their meaning
never changes with the workspace, only their target does. That is the whole
point: the row is the sound.

`TRIGGER` steps the row through three pages, so every part parameter that
matters is one button and one knob away:

| Page | Knobs, left to right |
| --- | --- |
| 1 | Level, pan, OSC1 pitch, resonance, filter EG, FM depth, amp attack, IFX mix, amp decay, OSC1 shape, LFO1 rate |
| 2 | OSC2 level, OSC3 level, OSC1 detune, OSC2 pitch, OSC2 shape, OSC2 FM depth, filter attack, filter decay, filter sustain, filter release, pitch depth |
| 3 | Sample start, sample end, sample tune, sample loop, IFX A, IFX B, IFX C, LFO2 rate, LFO1 depth, LFO2 depth, glide |

### Buttons

Transport and motion: `RECORD 0x00`, `STOP 0x01`, `PLAY 0x02`, `TAP 0x03`,
`GATE_ARP 0x04`, `TOUCH_SCALE 0x05`, `MASTER_FX 0x06`, `MFX_HOLD 0x07`.

Navigation: `LEFT 0x08`, `ENTER 0x09`, `SHIFT 0x0A`, `PART_PREV 0x0B`,
`RIGHT 0x0C`, `EXIT 0x0D`, `WRITE 0x0E`, `PART_NEXT 0x0F`.

Part and screen: `PART_MUTE 0x10`, `PART_ERASE 0x11`, `LPF 0x12`,
`TRIGGER 0x13`, `HPF 0x14`, `SEQUENCER 0x15`, `BPF 0x16`,
`KEYBOARD 0x17`, `CHORD 0x18`, `STEP_JUMP 0x19`, `MFX_SEND 0x1A`,
`PATTERN_SET 0x1B`, `AMP_EG 0x20`, `IFX_ON 0x21`.

Bars: `BAR_0..BAR_3 0x1C..0x1F`, each with a red and a blue LED.

### Performance surfaces

16 pads, each with a red and a blue LED; 4 bar LEDs (red/blue); 4 RGB
LEDs; a touch strip (`XY_PAD_EVENT`) and a touch scale.

## Workspaces and overlays

Exactly one workspace is active, with at most one overlay on top of it.
`SEQUENCER`, `KEYBOARD`, `CHORD`, `PATTERN_SET`, `MASTER_FX` and `IFX_ON`
open a workspace or a screen and light their LED; pressing the lit one again
returns to `PERFORM`. `SHIFT` never changes workspace — it is the second
function of the control under your finger.

### PERFORM (default workspace)

| Control | Action |
| --- | --- |
| Pads | Select the part to edit; `SHIFT` + pad picks parts 1..16 directly |
| `PART_PREV`/`PART_NEXT`, `LEFT`/`RIGHT` | Select part; LEFT/RIGHT jump by 4 |
| Knobs | Level, pan, pitch, resonance, EG, mod depth, attack, IFX edit, decay, OSC edit, mod speed of the selected part |
| Encoder OSC | Cycle oscillator type / wavetable of the selected part |
| Encoder FILTER | Cutoff |
| Encoder MOD | Mod matrix slot depth, over the sources `LFO 1/2`, `Amp Env`, `Filt Env`, `Pitch Env`, `Vel`, `Key`, `Mod Whl`, `Aftertch`, `Step Val` and `Step Rnd` |
| Encoder MAIN | Master volume |
| Encoder INSERT | Insert FX type |
| `PART_MUTE` + pad | Toggle that part's mute in the current scene |
| `PART_MUTE` alone | Arm the `SCENE` overlay: pads show part mute state, blue = audible |
| `MASTER_FX`, `MFX_SEND` | Master FX type / send level |
| Knob 9 on the sampler page (`MFX SEND`) | Per-part master-effect send, 0..100%; the dry signal stays at full and the send feeds the master effect |
| `CHORD` | Latch played notes: a pad keeps sounding until pressed again |
| `GATE_ARP` | Held pads retrigger on every beat while it is lit |
| `SHIFT` (held) | Arms the fill steps |
| `SHIFT` + knob | Control all: edit the same parameter on all 16 parts |
| `TOUCH_SCALE` | In the sequencer, pads mark fill steps instead of active steps; in performance it hands knob 1 to the mod wheel and knob 2 to aftertouch, and stays lit while it does |
| Knob 1 / knob 2 (`TOUCH_SCALE` lit) | Mod wheel 0..127 / aftertouch 0..127, published with the transport for the `Mod Whl` and `Aftertch` matrix sources; the panel shows `TOUCH CTL ON`, `1 MOD WHEEL nnn` and `2 AFTERTOUCH nnn` so the taken knobs and their values are visible |
| `MASTER_FX` | In the sequencer, pads mark slide (glide) steps |
| `MFX_SEND` | Step the master effect through the sixteen models |
| `SHIFT` + `MFX_SEND` | Toggle tempo sync for the master time effects |
| `MFX_HOLD` | Knobs 1..4 edit master mix, A, B and C |
| `ENTER` (part or perform) | Copy the selected part |
| `SHIFT` + `ENTER` (part or perform) | Paste the copied part onto the selected part |
| `LPF`, `HPF`, `BPF` | Select low, high or band pass for the part |
| `IFX_ON` | Bypass the insert effect, press again to restore it |
| Knobs (sequencer) | Write a parameter lock on the focused step |
| `PART_ERASE` (sequencer) | Clear the focused step's locks |
| `ENTER` (sequencer) | Open the focused step's detail |
| `MFX_HOLD` (sequencer) | Copy the focused step's locks |
| `SHIFT` + `MFX_HOLD` (sequencer) | Paste the copied locks onto the focused step |
| `STEP_JUMP` | Jump to the next bar on the DSP's boundary |
| Touch strip | X = mod depth, Y = mod speed of the selected part |

### PERFORM with the pads as a keyboard

| Control | Action |
| --- | --- |
| Pads | Play the selected part chromatically from C4, held until release |
| `RECORD` + pad while playing | Write the nearest step with the pad note and velocity |
| `PART_PREV`/`PART_NEXT` | Choose the part being played |
| Knobs, encoders | Same targets as `PERFORM`, so a sound can be shaped while playing |

Notes are queued for the DSP on press and release rather than waiting for a
step, so a pad sounds on the next audio frame.

### SEQUENCE

| Control | Action |
| --- | --- |
| Pads | Toggle steps 1..16 of the page; held pad + `PART_ERASE` clears locks |
| `RECORD` + pad | While stopped, write the pad note and velocity on the focused step; while playing, write the nearest step |
| `BAR_0..3` | Step page 1..4 (steps 1..64) |
| `SHIFT` + `BAR_0..3` | Step pages 5..8 (steps 65..128) |
| `SHIFT` + pad | Select part (pads stop being steps for that press) |
| Knobs | Same eleven targets as `PERFORM`, but recorded as parameter locks on the last touched step when `RECORD` is lit |
| `STEP_JUMP` | Jump to the next bar; the DSP applies it at the next step boundary |
| `TAP` | Tap tempo: the average of the last four taps, two seconds apart at most, so 20..300 BPM; the red PLAY/TAP area keeps clicking at the new rate |
| `LEFT`/`RIGHT` | Shift the visible page by one bar |
| `WRITE` | Save the pattern to the SD card |

Two rows of bar LEDs show the page (red) and whether the page holds data
(blue), so 128 steps stay reachable without a menu.

`ENTER` on the focused step opens the step detail. Knobs 1..8 edit note
(0 is `OFF`), velocity, gate, probability, ratchet, micro timing, tie and
fill. Pads set the note and audition it. `ENTER` or `EXIT` returns to the
grid; the header shows the step's lock count.

### SOUND (part edit)

Entered by holding `SHIFT` and turning any encoder, or by `ENTER` on a
part. `EXIT` backs out to the previous screen; from `PERFORM` it returns
there with the sound intact.

| Control | Action |
| --- | --- |
| Encoder OSC | Oscillator 1/2/3 type, wavetable, FM depth |
| Encoder FILTER | Cutoff, then `LPF`/`HPF`/`BPF` choose the mode |
| `AMP_EG` | Envelope page: attack, decay, sustain, release on knobs |
| `IFX_ON`, `KNOB_IFX_EDIT` | Insert FX type and its single edit parameter |
| Knobs | Direct to the parameters of the current page; `TRIGGER` steps the page |
| `SHIFT` + knob | Control all: edit the same parameter on all 16 parts |
| `PART_ERASE` | Reset the parameter under the last touched knob |

#### The six knob pages

`TRIGGER` steps through them in this order; `AMP_EG` jumps to page four and
back. The last knob is the part level on every page, and the bar LEDs show
the page: red bars one to four, blue bars five and six.

| Page | Knobs 1..10 |
| --- | --- |
| 1 Sound | pan, glide, voice mode, voice cap, filter type, cutoff, resonance, drive, keytrack, filter EG amount |
| 2 Oscillator 1 | type, level, pitch, detune, shape, FM ratio, FM depth, phase; then oscillator 2 type, level |
| 3 Oscillator 2/3 | osc 2 pitch, detune, shape, FM ratio, FM depth; osc 3 type, level, pitch, detune, mode |
| 4 Envelopes | amp A/D/S/R, filter A/D/S/R, pitch attack, pitch decay |
| 5 Modulation | pitch depth, velocity, LFO 1 type/rate/depth, LFO 2 type/rate/depth, insert type, insert mix |
| 6 Sampler | sample slot, start, end, loop, tune, insert A/B/C, master send |

On page 6, `ENTER` opens the selected part's sample detail. Hold `ENTER`
there to audition the sample; `EXIT` returns to page 6.

Every part parameter is on exactly one page, which the host test suite
asserts, so no sound needs a menu to reach.

### LIBRARY

The `LIBRARY` workspace holds the pattern, song and sample views. This
section is the pattern view; the song and sample views use the same pads,
bars and `ENTER`/`EXIT`.

| Control | Action |
| --- | --- |
| Pads | Select storage slot 1..16 of the current page; the pad lights |
| `BAR_0..3`, `SHIFT` + bar | Pages 1..4, pages 5..8 |
| `LEFT`/`RIGHT` | Step through the sixteen pages, so all 250 slots are reachable |
| `ENTER` | Load the selected slot; a dirty pattern asks first |
| `WRITE` | Save the live pattern into the selected slot; an occupied slot asks |
| `SHIFT` + `WRITE` | Save as into the selected slot, with the same confirm |
| `SHIFT` + `ENTER` | Temporary save in RAM, lost on power off |
| `SHIFT` + `EXIT` | Reload the temporary save |
| `PART_ERASE` | Clear the selected slot, after a confirm |
| `SHIFT` + `PART_ERASE` | Rename the live pattern; the pads type |
| `MFX_HOLD` | Copy the live pattern |
| `SHIFT` + `MFX_HOLD` | Paste the copy into the selected slot |
| `SHIFT` + `STOP` | Initialise a new pattern, after a confirm |
| `SHIFT` + pad | Append the slot to the chain, one bar |
| `SHIFT` + `BAR_1..4` | Length of the last chain entry, 1 to 4 bars |
| `GATE_ARP` | Run or stop the chain |
| `SHIFT` + `GATE_ARP` | Clear the chain |
| `EXIT` | Back to the previous screen |

`SHIFT` + `WRITE` imports a WAV in the SOUND workspace; in this pattern view
it is save as.

### LIBRARY (samples)

`SHIFT` + `KEYBOARD` opens the sample list on the part layer. The list shows
four pages of sixteen slots, occupancy from the shared sample registry, and
the selected slot inverted.

| Control | Action |
| --- | --- |
| Pads | Select slot 1..16 of the current page; the pad lights show occupancy |
| `BAR_0..3` | Select sample page 1..4 |
| `LEFT`/`RIGHT` | Step back or forward one sample page |
| `ENTER` | Open the selected slot's sample detail |
| `SHIFT` + `ENTER` | Assign the selected slot to the current part and select the sample oscillator |
| `WRITE` | Import `/EOS/SMP_nnn.wav` into the selected slot |
| `EXIT` | Back to the previous screen |

The sample detail keeps the selected slot. Hold `ENTER` there to audition the
sample through the live ring; release it to stop. `EXIT` returns to the list.

| Detail control | Action |
| --- | --- |
| Knob 1 | Sample start for the current part |
| Knob 2 | Sample end for the current part |
| Knob 3 | Loop mode for the current part |
| Knob 4 | Sample tune for the current part |
| Knob 5 | Root note of the selected sample |
| `SHIFT` + `ENTER` | Assign the selected slot to the current part |

The detail draws the real PCM from the sample arena and shows the start, end,
loop, tune, channels, root and rate. A slot opened from the list is a preview
until it is assigned; the trim knobs then ask for assignment instead of
editing another part's sampler settings.

### SYSTEM overlay (`SHIFT` + `MASTER_FX`)

| Control | Action |
| --- | --- |
| `LEFT` / `RIGHT` | Previous / next page: `GLOBAL`, `MIDI`, `USB`, `CARD`, `INFO`, `PROJECT` |
| `EXIT` | Close the overlay |
| `ENTER` (`MIDI`) | Switch the clock source: `CLOCK INT` or `CLOCK MIDI` |
| `WRITE` (`MIDI`) | Switch the internal clock send on or off |
| Pads (`PROJECT`) | Select project slot 1..16 |
| `ENTER` (`PROJECT`) | Load the slot: its tempo, key and first pattern |
| `WRITE` (`PROJECT`) | Save the working project into the slot |
| `SHIFT` + `WRITE` (`PROJECT`) | Collect the used patterns, songs and samples from the card, then save |

### SCENE overlay (mute scenes)

`PART_MUTE` opens the overlay over the current workspace. Scenes are 8
pre-made gate masks per pattern (`t_eos_scene`).
`BAR_0..3` selects scenes 1..4, `SHIFT` + bar selects 5..8; each scene
stores mute, solo and per-part trim. Crossfading between scenes is a 40-byte control write, so
mute edits never disturb the DSP's pattern buffer.

With `PART_MUTE` armed the pads edit the scene, so `ENTER` copies the
current scene, `SHIFT` + `ENTER` pastes it onto the selected scene and
`PART_ERASE` asks before it clears the scene back to every part audible at
unity trim; `ENTER` clears and `EXIT` keeps it. Without the `SCENE` overlay
open, `ENTER` still copies the part, so the two clipboards never fight over the
same key. `EXIT` returns to the workspace underneath.

#### Naming a scene

`SHIFT` + `PART_ERASE` with the `SCENE` overlay open opens the name
editor. The
scene's name is emptied and the pads become a keyboard: three character
pages of sixteen, picked with `BAR_0..2` (or `LEFT`/`RIGHT`) and shown on
the bar LEDs. Page one is space and `A`..`O`, page two `P`..`Z` and `0`..`4`,
page three `5`..`9` and `- _ . ! ? / + * ( ) #`.

| Key | Action |
| --- | --- |
| Pads | Type a character; eleven fit, a full name refuses more |
| `BAR_0..2` | Character page |
| `LEFT`/`RIGHT` | Previous or next character page |
| `PART_ERASE` | Delete the last character |
| `ENTER` | Keep the name and close the editor |
| `EXIT` | Close the editor and put the old scene back, mutes and trims included |

The name is drawn on the panel's first two lines, `SCENE n` then the name,
with a cursor while it is being typed.

## Why this order

* The eleven knobs are the sound: six pages reach every parameter, the
  last knob is always the level, and one press of `AMP_EG` is the whole
  envelope section, so a part can be shaped without looking at the screen.
* The pads are the only 16-wide surface, so they take the 16 things of the
  current workspace: notes, steps, patterns or parts. `SHIFT` disambiguates
  when the pads are steps.
* 128 steps need eight pages, so pages live on four bar buttons times two
  shift states — one press, never a menu.
* Everything that must happen *now* (mute, tempo, fill) is a control write
  to shared memory; everything that can wait (pattern edits) is published
  as a full pattern at the next step boundary.
