# ElectribeOS User Manual

ElectribeOS is a clean-room operating system for the Korg Electribe 2.
This manual describes the instrument as a finished music product: what each
control does, what each screen shows, and how a sound or a pattern is made.

It is also the design contract. The firmware is not finished. Some screens
below exist, some are partial, and some are the target design. Each chapter
starts with one of these tags:

| Tag | Meaning |
| --- | --- |
| **BUILT** | The code exists and the host tests cover the logic. |
| **WIRED** | The code exists but the screen or control is not reachable or not complete. |
| **TARGET** | This is the specified design. The code does not do it yet. |

Every gap has an `M` number. The register at the end of `TODO.md` says what
is missing and what "done" means. Nothing here has run on an Electribe 2.

---

## Contents

1. The instrument
2. The panel and the display
3. First boot and the home screen
4. The part editor
5. Oscillators
6. The filter
7. Envelopes
8. LFOs and the modulation matrix
9. Effects
10. The sequencer
11. Patterns and chains
12. Scenes
13. Samples
14. System, MIDI and USB
15. Saving, loading and recovery
16. Workflows
17. Input reference
18. Status and gaps
19. Glossary

---

## 1. The instrument

ElectribeOS is a 16 part synth and sampler groovebox. The Blackfin DSP owns
the audio clock and the musical time. The ARM runs the panel, the screen,
the card and the pattern editor.

```
16 parts
  each part: OSC1 + OSC2 + OSC3
             -> filter (7 models)
             -> amp envelope
             -> insert effect
  all parts  -> master effect
             -> audio output
```

The fixed numbers:

| Item | Number |
| --- | --- |
| Parts | 16 |
| Voices | 32 |
| Steps per part | 1 to 128 |
| Step resolution | 16th notes |
| Scenes | 8 |
| Patterns on the card | 250 |
| Sample slots | 64 |
| Sample memory | 15 MiB |
| Sample format | 16 bit PCM, mono or stereo |
| Pattern tempo | 20 to 300 BPM |
| Parts in a chain | up to 64 entries |

A part is one sound. A pattern is the 16 parts, their steps, the scenes and
the chain. A scene is a mute, solo and trim snapshot of the 16 parts.
A sample is a WAV file loaded into the sample memory and assigned to one
sample slot.

### What the instrument is not

It is not a DAW. It has no audio recording, no plugin host, no song arranger
and no undo history. The chain is the only arrangement tool. `M22`, `M23`.

---

## 2. The panel and the display

### 2.1 The display

The panel is 128 by 64 pixels. ElectribeOS uses a 3 by 5 pixel uppercase
font at double size. That gives **6 rows of 18 characters**. The last four
pixels at the bottom are unused.

The font has letters, digits and this punctuation:

```
- _ . ! ? / + * ( ) #
```

It has no colon, comma, equal sign, square bracket or percent sign. The
interface uses spaces, `.` and `-` instead. Lowercase is folded to uppercase.
Anything outside the font is blank.

Screens use a fixed status row and five content rows:

```
S1 P01 120 PLAY B1
```

| Field | Meaning |
| --- | --- |
| `S1` | Scene 1 to 8 |
| `P01` | Selected part, 01 to 16 |
| `120` | Tempo in BPM |
| `PLAY` | `STOP`, `PLAY` or `REC` |
| `B1` | Bar 1 to 8 of the current step page |

The status row is **TARGET**. Today the panel only prints `SCENE n` and the
scene name. `M3`.

### 2.2 The five encoders

The encoders turn, they do not click. A turn sends a relative step. The
display names the value while you turn, then returns to the previous screen.

| Encoder | Turn | Hold `SHIFT` and turn |
| --- | --- | --- |
| `MAIN` | Master volume | Master volume, fine |
| `OSC` | Oscillator type of the current oscillator page | Select OSC1, OSC2 or OSC3 |
| `FILTER` | Cutoff | Filter model, all 7 |
| `MOD` | Depth of the selected matrix slot | Select matrix slot 1 to 8 |
| `INSERT` | Insert effect type | Insert effect mix |

`MAIN` and `INSERT` have no confirmed input index in the panel service yet.
The other three are wired. `M5`.

`OSC`, `FILTER` and `MOD` are the fast path. `OSC` changes the character,
`FILTER` changes the tone, `MOD` changes the movement. None of them needs a
menu.

### 2.3 The eleven knobs

The knobs are one row above the pads. They send 0 to 255; the engine scales
that to 0 to 1023. A fast turn moves eight steps, a slow turn moves one.
Hold `SHIFT` for one step per click.

The printed labels are:

```
LEVEL  PAN  PITCH  RESONANCE  EG  MOD DEPTH  ATTACK  IFX EDIT  DECAY  OSC EDIT  MOD SPEED
```

On **page 1** the labels are the truth. On pages 2 to 6 the knobs are edit
knobs and the display names the target when you turn one. This keeps the
labels useful in performance and still reaches every parameter. `M4`.

Turning a knob shows this overlay for 1.5 seconds:

```
S1 P01 120 PLAY B1
P2 OSC1 SHAPE
511
####......
RANGE 0-1023
SHIFT FINE
```

The bar is ten `#` characters. The value line is the raw parameter value.
For time, level and frequency the overlay shows the musical value instead.

### 2.4 The pads and the bars

There are 16 pads. Each pad has a red and a blue LED. Pads send velocity
1 to 127. The red LED is the main state; the blue LED is the second state.
The exact meaning depends on the layer and is listed for each screen.

There are four bar buttons. In the sequencer they select step pages 1 to 8
with `SHIFT`. In the pattern browser they select slots. In a scene they
select the scene.

### 2.5 The buttons

The button names below are the names printed on the panel.

| Button | Tap | Hold `SHIFT` |
| --- | --- | --- |
| `PLAY` | Start from step 1 | Start from the current step |
| `STOP` | Stop and hold | Stop and return to step 1 |
| `RECORD` | Arm live record | Step record |
| `TAP` | Tap tempo | Reset the tap average |
| `STEP_JUMP` | Jump to the next bar | Jump to the next chain entry |
| `GATE_ARP` | Hold notes retrigger each beat | Arpeggiator setup |
| `CHORD` | Latch played notes | Chord memory setup |
| `TOUCH_SCALE` | Performance controls in `PERFORM`; fill edit in `SEQ` | - |
| `MASTER_FX` | Master effect screen; slide edit in `SEQ` | System settings |
| `MFX_HOLD` | Master FX knobs on or off | Reset the master effect |
| `MFX_SEND` | Cycle the master effect | Select the previous master effect |
| `LEFT` / `RIGHT` | Move one step, slot or page | Move one bar |
| `ENTER` | Open, load or confirm | Second function of the screen |
| `EXIT` | Back one level | Back to performance |
| `WRITE` | Save | Save as |
| `PART_PREV` / `PART_NEXT` | Select the part | Select the part, wrap around |
| `PART_MUTE` | Arm the mute layer | - |
| `PART_ERASE` | Clear the focused thing | Clear the whole part |
| `SEQUENCER` | Sequencer layer | Sequencer setup |
| `KEYBOARD` | Part and keyboard layer | Sample manager |
| `PATTERN_SET` | Pattern browser | Chain editor |
| `LPF` / `HPF` / `BPF` | Filter model shortcut | Filter model shortcut, fine |
| `TRIGGER` | Next part page | Previous part page |
| `AMP_EG` | Amp and filter envelopes | Pitch envelope |
| `IFX_ON` | Insert effect on or off | Insert effect edit |
| `SHIFT` | Second function; play fill in `PERFORM` | - |

`M3`, `M5`, `M12`, `M16`. The table is the contract for the target; today
only a subset is handled.

### 2.6 Layers

Exactly one layer is active. A layer button lights its LED. Pressing the lit
button again returns to `PERFORM`.

| Layer | Enter | Pads mean |
| --- | --- | --- |
| `PERFORM` | `EXIT` from anywhere | Select a part |
| `PART` | `ENTER` on a part | Play the part chromatically |
| `SEQ` | `SEQUENCER` | Toggle steps |
| `PATTERN` | `PATTERN_SET` | Select a slot |
| `SCENE` | `PART_MUTE` | Mute or solo a part |
| `SAMPLE` | `SHIFT` + `KEYBOARD` | Select a sample slot |
| `SYSTEM` | `SHIFT` + `MASTER_FX` | Change a setting |
| `DIALOG` | Any command that needs a yes or no | No or yes |

`SHIFT` is never a layer. It is the second function of the control under
your finger.

### 2.7 What the LEDs show

| LED | Meaning |
| --- | --- |
| Layer button | The active layer |
| Pad red | Step active, part selected, slot occupied, sample used |
| Pad blue | Fill, slide, mute state, current slot, chain entry |
| Bar red | Current step page 1 to 4, or scene 1 to 4 |
| Bar blue | Current page 5 to 8, scene 5 to 8, or page has data |
| `PLAY` | Transport running |
| `REC` | Record armed |
| `PART_MUTE` | Mute layer armed |
| `TOUCH_SCALE` | Performance controls armed |
| Encoder LEDs | The encoder was moved last; this is the edit focus |

`M3`, `M12`, `M13`.

---

## 3. First boot and the home screen

**TARGET**

### 3.1 Boot

Fit a card with the `/EOS` folder. Power on.

```
ELECTRIBEOS
VERSION 0.1
CHECKING CARD
LOAD PATTERN 001
READY
```

If there is no card, the boot continues in memory:

```
NO CARD
RUNNING IN MEMORY
SAVE IS DISABLED
EXIT TO START
```

If the last save was interrupted, the recovery message is:

```
RECOVERING SLOT 001
BACKUP RESTORED
```

The boot never waits for a button. If a card is present and pattern 1
exists, it loads. If not, it starts with an empty pattern. `M12`.

### 3.2 Home

```
S1 P01 120 PLAY B1
PART 01 SYNTH
CUTOFF 640
RES 220
MFX HALL 40
SEQ 1-16
```

The four lower lines are a monitor, not a menu. They show the selected
part, its cutoff and resonance, the master effect and the step page.
Turning a knob replaces the last two lines with the parameter overlay.

### 3.3 Transport

| Action | Control |
| --- | --- |
| Play from step 1 | `PLAY` |
| Play from the current step | `SHIFT` + `PLAY` |
| Stop and hold | `STOP` |
| Stop and return to step 1 | `SHIFT` + `STOP` |
| Jump to the next bar | `STEP_JUMP` |
| Jump to the next chain entry | `SHIFT` + `STEP_JUMP` |
| Set tempo by tapping | `TAP` four times |
| Set tempo by number | `SHIFT` + `MASTER_FX`, then tempo |

`PLAY` always restarts at step 1 today. The `SHIFT` behaviour is the target.
`M14`.

Tap tempo averages the last four intervals. Taps more than two seconds
apart start a new run. The accepted range is 20 to 300 BPM. The display
shows the new tempo. Today the code accepts three seconds and prints only
to the serial console. `M14`.

---

## 4. The part editor

**WIRED**

A part is a complete sound. Press `ENTER` on the home screen to edit the
selected part. `EXIT` returns to the home screen with the sound intact.
Today `ENTER` copies the part and the editor is reached with `KEYBOARD`.
`M4`.

### 4.1 The six pages

`TRIGGER` steps through the pages. `AMP_EG` jumps to page 4. The bar LEDs
show the page: red bars 1 to 4, blue bars 5 and 6.

| Page | Name | Knobs 1 to 11 |
| --- | --- | --- |
| 1 | `SOUND` | Level, pan, pitch, resonance, filter EG, mod depth, amp attack, IFX edit, amp decay, OSC edit, mod speed |
| 2 | `OSC1` | Type, level, pitch, detune, shape, FM ratio, FM depth, phase, OSC2 type, OSC2 level, level |
| 3 | `OSC2 3` | OSC2 pitch, detune, shape, FM ratio, FM depth, OSC3 type, level, pitch, detune, mode, level |
| 4 | `ENV` | Amp A, D, S, R, filter A, D, S, R, pitch attack, pitch decay, level |
| 5 | `MOD` | Pitch depth, amp velocity, LFO1 type, rate, depth, LFO2 type, rate, depth, IFX type, IFX mix, level |
| 6 | `SAMPLE` | Slot, start, end, loop, tune, IFX A, B, C, master send, (reserved), level |

Page 1 is the performance page. It follows the printed labels. Pages 2 to 6
are edit pages. The display names the knob when you turn it. `M4`.

### 4.2 Page 1 in detail

```
S1 P01 120 PLAY B1
SOUND PAGE 1/6
PAN 511  GLIDE 0
VMODE POLY VCAP 32
FTYPE LPF CUT 640
RES 220  DRIVE 0
```

The overview shows eight of the eleven values. `LEFT` and `RIGHT` move the
window by one row. The last knob is always part level.

| Knob | Parameter | Range | Notes |
| --- | --- | --- | --- |
| 1 | Level | 0 to 1023 | Part output level |
| 2 | Pan | 0 to 1023 | 511 is centre |
| 3 | Pitch | -24 to +24 semitones | Part transpose |
| 4 | Resonance | 0 to 1023 | Filter feedback |
| 5 | Filter EG | -1023 to 1023 | Envelope amount |
| 6 | Mod depth | -1023 to 1023 | Selected matrix slot |
| 7 | Attack | 1 to 4001 ms | Amp attack |
| 8 | IFX edit | 0 to 1023 | Insert parameter A |
| 9 | Decay | 1 to 4001 ms | Amp decay |
| 10 | OSC edit | 0 to 1023 | Shape of the current oscillator |
| 11 | Mod speed | 0.05 to 20.05 Hz | LFO1 rate |

The pitch range is never more than about ±24 semitones after modulation.
`M18`.

### 4.3 Voice mode, voice cap and glide

| Parameter | Values | Behaviour |
| --- | --- | --- |
| Voice mode | `POLY`, `MONO`, `LEGATO` | How a new note takes a voice |
| Voice cap | 1 to 32 | Maximum voices this part may use |
| Glide | 0 to 1023 | Portamento time for slide steps and legato |

`MONO` and `LEGATO` must differ: `LEGATO` does not retrigger the envelopes
when a note is held. Today both reset the envelopes and glide works only on
slide steps. `M18`.

### 4.4 Copy, paste and initialise

| Action | Control |
| --- | --- |
| Copy the part | `ENTER` |
| Paste onto another part | Select the part, `SHIFT` + `ENTER` |
| Initialise the part | `SHIFT` + `PART_ERASE`, then `ENTER` to confirm |
| Rename the part | `SHIFT` + `PART_PREV` (name editor) |

The copy is a full part: parameters, matrix, name and engine type. The
clipboard holds one part. `M4`.

---

## 5. Oscillators

**BUILT, with gaps**

Each part has three oscillator slots. OSC1 and OSC2 are full voices.
OSC3 adds a third layer with a simpler control set. The oscillator types
are shared by all three slots.

| Type | What it makes | Main controls |
| --- | --- | --- |
| `ANALOG` | Saw to sine to square | Shape, pitch, detune |
| `WAVE` | Sine plus third harmonic | Shape |
| `FM` | Two operator phase modulation | Ratio, depth |
| `PHASED` | Casio style phase distortion | Shape |
| `NOISE` | White noise | Level |
| `SAMPLE` | A sample slot | Slot, start, end, loop, tune |
| `KARPLUS` | Plucked string, 512 tap delay | Pitch, decay |

### 5.1 Analog

`SHAPE` moves the wave from saw at 0, through sine at the middle, to square
at full. On a bass, keep it below the middle for a saw; on a lead, move it
past the middle for a hollow square.

```
S1 P01 120 PLAY B1
OSC1 ANALOG
SHAPE 511
####......
PITCH 0  DET 0
EXIT DONE
```

### 5.2 Wave

A sine mixed with its third harmonic. At shape 0 it is a pure sine. At full
it is a hollow, organ-like tone. This is not a wavetable oscillator yet;
there is no table selection. `M6`.

### 5.3 FM

Two operators. OSC1 is the carrier. The modulator uses OSC2's pitch. `FM
DEPTH` sets the index. `FM RATIO` is stored and shown but is not read by the
DSP yet; the ratio must be selectable for bells, metal and bass. `M6`.

```
S1 P01 120 PLAY B1
OSC1 FM
RATIO 2.00
DEPTH 300
####......
EXIT DONE
```

### 5.4 Phase distortion

`SHAPE` bends the phase around the middle of the cycle. Low values are
soft; high values are bright and vocal. Pitch stays the same.

### 5.5 Noise

White noise from a shift register. It is the source for hats, snares and
textures. Pitch and shape do nothing today. The target adds a colour
control from dark to bright. `M6`.

### 5.6 Sample

The sample oscillator plays one of the 64 sample slots. Only OSC1 can play
a sample today; OSC2 and OSC3 return silence. The target allows a sample in
any slot and shows the slot name on the part page. `M11`.

The controls are the sample slot, start, end, loop, tune and root note.
Tune is about 0.5x to 1.5x. Start and end are read when the note starts;
moving them does not change a note that is already sounding.

### 5.7 Karplus

A plucked string with a 512 tap delay line. The note sets the pitch. The
filter and the amp envelope shape the body. Today OSC pitch, detune and
glide do not reach it; the target connects them. `M6`.

### 5.8 OSC2, OSC3 and the mix

OSC2 has the full control set. OSC3 is a layer with type, level, pitch,
detune and mode. The mode choices are `TRACK`, `SUB` and `FIFTH`:

| Mode | Pitch |
| --- | --- |
| `TRACK` | Same note as OSC1 |
| `SUB` | One octave down |
| `FIFTH` | Seven semitones up |

`OSC3 MODE` is stored but not read today. `M6`.

The three levels are mixed before the filter. A good starting point is
OSC1 at 700, OSC2 at 0 and OSC3 at 0. Add OSC2 detuned by a few cents for
width, or OSC3 one octave down for weight.

There is no unison or supersaw stack and no dedicated drum model. The
engine type `DRUM` exists in the file format but has no sound. `M24`.

### 5.9 Oscillator workflows

**Fat saw.** OSC1 `ANALOG`, shape 0, level 700. OSC2 `ANALOG`, shape 0,
level 500, detune +8. Filter `LPF`, cutoff 500, resonance 200.

**FM bell.** OSC1 `FM`, ratio 3.5, depth 500, level 700. Amp attack 1 ms,
decay 900 ms, sustain 0, release 600 ms. Filter `LPF`, cutoff 900.

**Plucked string.** OSC1 `KARPLUS`, level 800. Amp attack 1 ms, decay 400
ms, sustain 0. Filter `LPF` at 700.

---

## 6. The filter

**BUILT, with gaps**

One filter per part. Seven models share a state variable core today. The
three filter keys are shortcuts; the target uses the same seven models with
their own character. `M7`.

| Model | Character | Best for |
| --- | --- | --- |
| `LPF` | 2 pole low pass | Warm leads, pads |
| `HPF` | 2 pole high pass | Thin hats, sweeps |
| `BPF` | Band pass | Vocal, phaser-like |
| `NOTCH` | Band reject | Hollow sweeps |
| `LADDER` | 4 pole low pass with drive | Acid, bass |
| `ACID` | 3 pole with resonance compensation | Squelch |
| `COMB` | Tuned short delay | Plucks, metallic |

### 6.1 Controls

| Control | Range | Notes |
| --- | --- | --- |
| Cutoff | 30 Hz to 20 kHz | Exponential |
| Resonance | 0 to 1023 | No self-oscillation today |
| Drive | 0 to 1023 | Ladder only; not read today |
| Keytrack | 0 to 1023 | Cutoff follows the note; not read today |
| Filter EG | -1023 to 1023 | About ±4 octaves |

The keys `LPF`, `HPF` and `BPF` set those three models. To reach `NOTCH`,
`LADDER`, `ACID` or `COMB`, hold `SHIFT` and turn the `FILTER` encoder, or
use page 1 knob 5. The current code has no path to the last four models.
`M7`.

```
S1 P01 120 PLAY B1
FILTER LADDER
CUTOFF 480
####......
RES 300  DRIVE 200
EXIT DONE
```

### 6.2 Filter envelope

The filter envelope is a full A/D/S/R envelope. The amount is bipolar: a
negative amount closes the filter as the envelope rises. At full amount the
cutoff moves about four octaves.

### 6.3 Filter workflows

**Acid bass.** `LADDER`, cutoff 300, resonance 700, drive 400, filter EG
600, decay 250 ms, sustain 0. Play short notes with slide on some steps.

**Closed hat.** `HPF`, cutoff 900, resonance 100. Noise oscillator, amp
decay 60 ms, sustain 0.

---

## 7. Envelopes

**BUILT, with gaps**

Each part has three envelopes.

| Envelope | Stages | Controls |
| --- | --- | --- |
| Amp | A, D, S, R | Attack, decay, sustain, release |
| Filter | A, D, S, R | Attack, decay, sustain, release |
| Pitch | A, D | Attack, decay |

Times run from 1 ms to 4001 ms. Sustain is 0 to 1.

| Stage | Meaning |
| --- | --- |
| Attack | Time to reach the peak |
| Decay | Time to reach sustain |
| Sustain | Level held while the note is held |
| Release | Time to fall to zero after note off |

The amp release is fixed at 100 ms today. Page 4 knob 4 and the part menu
change the value, but the voice ignores it. `M18`.

The pitch envelope has no sustain. It falls from the peak to zero over the
decay time. The depth is set by `PITCH DEPTH` on page 5. The source is not
connected to the matrix yet, so pitch modulation from the envelope does
not work. `M8`.

```
S1 P01 120 PLAY B1
AMP EG
A 1    D 400
S 0    R 100
####......
EXIT DONE
```

---

## 8. LFOs and the modulation matrix

**WIRED**

### 8.1 The two LFOs

Each part has two low frequency oscillators. They run at control rate and
are free running.

| LFO | Types | Rate | Depth |
| --- | --- | --- | --- |
| LFO1 | Sine, triangle, saw, square, random, sample and hold | 0.05 to 20.05 Hz | 0 to 1023 |
| LFO2 | Same | 0.05 to 20.05 Hz | 0 to 1023 |

Today LFO1 is always a sine and LFO2 is always a triangle. The type and
depth parameters are stored but not read by the DSP. The only amount that
works is the matrix depth. `M8`.

The target adds:

- tempo sync with note divisions from 1/1 to 1/64, including triplets;
- retrigger per note or free run;
- fade in over 0 to 5 seconds;
- phase reset on note on.

```
S1 P01 120 PLAY B1
LFO1 SINE
RATE 2.0HZ
DEPTH 200
SYNC OFF RETRIG ON
EXIT DONE
```

### 8.2 The modulation matrix

Eight slots per part. Each slot has a source, a destination and a depth.

| Source | What it is |
| --- | --- |
| `LFO1`, `LFO2` | The two LFOs |
| `AMP EG` | Amp envelope |
| `FILT EG` | Filter envelope |
| `PITCH EG` | Pitch envelope |
| `VEL` | Note velocity |
| `KEY` | Note number |
| `MOD WHL` | Performance mod wheel |
| `AFTERTCH` | Performance aftertouch |
| `STEP VAL` | Step velocity value |
| `STEP RND` | Random value per step |

| Destination | Status |
| --- | --- |
| Cutoff | Works |
| OSC1 pitch (all three oscillators) | Works |
| Amp level | Works |
| Pan | Not applied |
| Resonance | Not applied |
| LFO1 rate | Not applied |
| LFO2 rate | Not applied |
| Filter EG amount | Not applied |
| Pulse width or shape | Not applied |

`M8`.

The editor is page 5 of the part. Turn the `MOD` encoder to select a slot.
`LEFT` and `RIGHT` choose the source or destination field. Knobs 1 and 2
set the source and destination. Knob 3 sets the depth from -1023 to 1023.
`ENTER` turns the slot on or off.

```
S1 P01 120 PLAY B1
MOD 1/8
SRC LFO1 DST CUT
DEPTH +200
LEFT RIGHT FIELD
ENTER ON
```

A depth of 1023 is one full parameter range. A small depth is often more
musical: 100 to 300 for vibrato, 200 to 500 for filter movement.

The pitch envelope is not filled into the source array today, so `PITCH EG`
always reads zero. `M8`.

### 8.3 Performance controls

Hold `TOUCH_SCALE` in `PERFORM` to give knob 1 to the mod wheel and knob 2
to aftertouch. The screen shows:

```
S1 P01 120 PLAY B1
SCENE1
TOUCH CTL ON
1 MOD WHEEL 0
2 AFTERTOUCH 0
EXIT LEAVES
```

The touch strip is not connected today. The target uses X for mod depth
and Y for mod speed of the selected part. `M17`.

---

## 9. Effects

**WIRED**

There are two effect stages.

```
part -> insert effect -> master effect -> output
```

The insert effect is per part and shapes the tone. The master effect is on
the summed bus and adds space or movement.

### 9.1 Insert effects

| Effect | A | B | C |
| --- | --- | --- | --- |
| `OVERDRIVE` | Drive | Tone | Level |
| `WAVEFOLD` | Fold | Symmetry | Level |
| `BITCRUSH` | Bits | Rate | Level |
| `DECIMATOR` | Rate | Jitter | Level |
| `RING MOD` | Frequency | Depth | Level |
| `COMPRESSOR` | Threshold | Ratio | Makeup |

Only these six are offered as inserts. Time based effects belong on the
master bus. Today the insert list can select the time based models and they
return the dry signal. `M9`.

`IFX_ON` bypasses the insert. Hold `SHIFT` and turn `INSERT` to change the
mix. The part page 5 knobs 9 and 10 set the type and mix.

```
S1 P01 120 PLAY B1
IFX OVERDRIVE
DRIVE 400 TONE 500
LEVEL 700
IFX ON BYPASS OFF
EXIT DONE
```

### 9.2 Master effects

| Effect | A | B | C | Tempo sync |
| --- | --- | --- | --- | --- |
| `CHORUS` | Rate | Depth | Mix | Yes |
| `FLANGER` | Rate | Depth | Feedback | Yes |
| `PHASER` | Rate | Depth | Feedback | Yes |
| `TREMOLO` | Rate | Depth | Shape | Yes |
| `DELAY` | Time | Feedback | Tone | Yes |
| `PINGPONG` | Time | Feedback | Width | Yes |
| `TAPE ECHO` | Time | Feedback | Wow | Yes |
| `PLATE` | Size | Damp | Predelay | No |
| `HALL` | Size | Damp | Predelay | No |
| `SPRING` | Size | Damp | Drive | No |

The master effect has a mix, A, B and C. `MFX_SEND` cycles the type.
`MFX_HOLD` gives knobs 1 to 4 to mix, A, B and C. The screen shows:

```
S1 P01 120 PLAY B1
MFX HALL
MIX 40  SIZE 600
DAMP 300 PREDLY 0
MFX HOLD KNOBS
EXIT DONE
```

Every part has a master send. Today the send is stored but never read, so
the master effect always receives the full mix. `M9`.

The effect parameter labels and the DSP do not agree today: several B and C
controls are ignored, some A controls are ignored, and the reverb damp
control acts as feedback. `M9`. This manual describes the intended
behaviour. The engine must be fixed to match it before the labels are
trusted.

### 9.3 Effect workflows

**Wide pad.** Chorus, mix 30, rate 0.3 Hz, depth 600. Then Hall, mix 20,
size 700, damp 400.

**Dub delay.** Tape echo, time 375 ms (dotted eighth at 120 BPM), feedback
500, tone 300. Send only the lead part.

**Destroyed drum.** Bitcrush, bits 6, rate 300, level 700, mix 100.

## 10. The sequencer

**WIRED**

Each part has its own step pattern. A pattern holds 16 parts, so one
pattern can drive 16 different rhythms at the same time. All parts share
the tempo, but each part can have its own length, direction and shuffle.

### 10.1 The step screen

Press `SEQUENCER`. The pads become steps 1 to 16 of the current page.

```
S1 P01 120 PLAY B1
SEQ 1-16 STEP 05
NOTE C3 VEL 100
GATE 50 TIE OFF
PROB 100 RAT 1
MICRO 0 LOCKS 2
```

| Field | Meaning |
| --- | --- |
| `SEQ 1-16` | The visible page, steps 1 to 16 |
| `STEP 05` | The focused step |
| `NOTE C3` | Note for the focused step |
| `VEL 100` | Velocity |
| `GATE 50` | Gate length, 0 to 255 |
| `TIE OFF` | The step holds into the next one |
| `PROB 100` | Chance the step plays, 0 to 127 |
| `RAT 1` | Ratchets per step, 1 to 4 |
| `MICRO 0` | Timing offset, -24 to +24 ticks |
| `LOCKS 2` | Parameter locks on this step |

A red pad is an active step. A blue pad is a fill step. A pad with both
is active and a fill. The focused step blinks. `M2`.

| Control | Action |
| --- | --- |
| Pads | Toggle a step on or off |
| `SHIFT` + pad | Select the part instead of toggling a step |
| `BAR_0` to `BAR_3` | Steps 1 to 64 |
| `SHIFT` + bar | Steps 65 to 128 |
| `LEFT` / `RIGHT` | Move the focused step one step |
| `SHIFT` + `LEFT` / `RIGHT` | Move the focused step one bar |
| `ENTER` | Open the step detail |
| `PART_ERASE` | Clear the focused step |
| `MFX_HOLD` | Copy the step's locks |
| `SHIFT` + `MFX_HOLD` | Paste the locks |
| `TOUCH_SCALE` | Fill edit: pads mark fill steps |
| `MASTER_FX` | Slide edit: pads mark slide steps |
| `SHIFT` + `SEQUENCER` | Sequencer setup |

### 10.2 Step detail

`ENTER` on a step opens the detail. The pads become a keyboard for the
selected part, so a note is played in, not typed.

```
S1 P01 120 PLAY B1
STEP 05 PART 01
NOTE C3
VEL 100 GATE 50
PROB 100 RAT 1
MICRO 0 TIE OFF
```

| Knob | Parameter | Range |
| --- | --- | --- |
| 1 | Note | C0 to G10, or `OFF` |
| 2 | Velocity | 1 to 127 |
| 3 | Gate | 1 to 255 |
| 4 | Probability | 0 to 127 |
| 5 | Ratchet | 1 to 4 |
| 6 | Micro timing | -24 to +24 ticks |
| 7 | Tie | On or off |
| 8 | Fill | On or off |

A pad press sets the note and auditions it. `ENTER` keeps the step and
returns to the step screen. `EXIT` returns without changing the note.
Today every active step is fixed to note 60, velocity 100 and gate 200,
and there is no detail screen. `M1`, `M2`.

### 10.3 Live record

1. Select the part.
2. Press `RECORD`. The status row shows `REC`.
3. Press `PLAY`.
4. Play the pads. Each press writes a note at the nearest step, with the
   pad's velocity.
5. Press `STOP` when done. The pattern keeps the last take.

A note starts at the step it lands on. A note held across a step boundary
sets a tie on the first step. To remove a wrong note, focus the step and
press `PART_ERASE`. It clears the note, its locks and its flags. `M1`.

Record is not implemented today: it only lights the LED. `M1`.

### 10.4 Parameter locks

A lock stores one parameter value on one step. It is the main way to make
a pattern move without automation lanes.

1. In the sequencer, press a pad to focus the step.
2. Turn any knob. The value is written to that step, not to the part.
3. The display shows `LOCK` and the parameter name.
4. Press `PART_ERASE` to clear the step, including its locks.
5. `MFX_HOLD` copies the locks, `SHIFT` + `MFX_HOLD` pastes them.

A step holds up to 8 locks. The part sound returns to its own value on
the next step without a lock. The lock ring is shared by all parts today
and holds 64 entries, so a busy step can lose a lock. `M19`.

A focused step is the lock edit. The display shows `LOCK EDIT` and the
parameter name while a knob moves. The current UI writes the lock but has
no focus mark and no `LOCK EDIT` text. `M2`.

### 10.5 Fill, slide and tie

| Flag | What it does | How to set it |
| --- | --- | --- |
| Fill | The step plays only while fill is armed | `TOUCH_SCALE`, then pad |
| Slide | The note glides to the next step | `MASTER_FX`, then pad |
| Tie | The note holds into the next step | Step detail, knob 7 |
| Ratchet | The step retriggers 1 to 4 times | Step detail, knob 5 |
| Probability | The step may not play | Step detail, knob 4 |
| Micro | The step plays early or late | Step detail, knob 6 |

`TOUCH_SCALE` toggles fill edit while the sequencer is lit. The pads then
mark fill steps and the blue LED shows the flag. Fill steps sound while
`SHIFT` is held in `PERFORM`; release it to return to the pattern. In
`PERFORM` the same button arms the performance controls. One button, one
meaning per layer. `M2`.

Negative micro timing is stored but the playhead clamps it to zero today,
so notes can only be late. `M19`.

### 10.6 Part length, direction and shuffle

`SHIFT` + `SEQUENCER` opens the setup page.

```
S1 P01 120 PLAY B1
SEQ SETUP
LENGTH 16
PLAY FWD
SHUFFLE 0
EXIT DONE
```

| Field | Values | Meaning |
| --- | --- | --- |
| Length | 1 to 128 | Steps in this part before it repeats |
| Play | `FWD`, `REV`, `PING`, `RND` | Direction |
| Shuffle | 0 to 127 | Per part swing |

The part length follows the highest active step today. It can grow but
not shrink. `M20`.

The global swing is in the system menu. 50 is the centre. The current
default of 50 delays every odd step by 25 percent of a step, so a new
pattern is already swung. The target default is 0. `M14`, `M19`.

### 10.7 Transport details

- `PLAY` starts at step 1. `SHIFT` + `PLAY` starts at the current step.
- `STEP_JUMP` moves to the next bar at the next step boundary.
- `TAP` sets the tempo from four taps.
- The DSP owns the clock, so a tempo change lands on the next step, never
  in the middle of one.

---

## 11. Patterns and chains

**WIRED**

A pattern is one complete song section: 16 parts, their steps, 8 scenes,
and a chain list. The card holds 250 patterns.

### 11.1 The browser

Press `PATTERN_SET`.

```
S1 P01 120 PLAY B1
SLOT 001 EMPTY
PATTERN 001
ENTER LOAD
WRITE SAVE
SHIFT ENTER CHAIN
```

The pads select slots 1 to 16 of the page. `LEFT` and `RIGHT` move one
page. The 16 pages hold 250 slots; the last page has 10.

| LED | Meaning |
| --- | --- |
| Red | The slot holds a pattern |
| Blue | The selected slot |
| Both | Selected and occupied |
| Off | Empty |

The browser must show occupancy. Today every pad on a non-zero page is
blue, so the user cannot see what is on the card. `M12`.

### 11.2 Load, save and save as

| Action | Control |
| --- | --- |
| Load the selected slot | `ENTER` |
| Save the current pattern to the selected slot | `WRITE` |
| Save as a new slot | `SHIFT` + `WRITE` |
| Erase the selected slot | `PART_ERASE`, then `ENTER` |
| Rename the current pattern | `SHIFT` + `PART_ERASE` |
| New empty pattern | `SHIFT` + `STOP`, then `ENTER` |

Save and load always ask when work would be lost:

```
S1 P01 120 PLAY B1
OVERWRITE SLOT 001
PATTERN 001
ENTER YES
EXIT NO
```

A load replaces the live pattern, so it asks if the live pattern is
dirty. A chain load does the same at a bar boundary; if the user cancels,
the chain stops. `M12`, `M16`.

Today `WRITE` saves to the last browsed slot, which starts at slot 1.
A save from the home screen can overwrite slot 1 with no warning. `M12`.

### 11.3 The chain

A chain is a list of up to 64 entries. Each entry is a pattern slot and a
length of 1 to 4 bars. Chaining is stored inside the pattern, which is a
design flaw: loading the next pattern replaces the chain. The target
stores the chain with the set, not with each pattern. `M16`.

`SHIFT` + `PATTERN_SET` opens the chain editor.

```
S1 P01 120 PLAY B1
CHAIN ON
001 PAT 001 4
002 PAT 004 2
003 EMPTY
SHIFT BAR LENGTH
```

| Control | Action |
| --- | --- |
| Pads | Select an entry |
| `ENTER` | Add the selected pattern to the end |
| `SHIFT` + `ENTER` | Chain on or off |
| `BAR_1` to `BAR_4` | Length of the selected entry |
| `PART_ERASE` | Remove the selected entry |
| `EXIT` | Back |

A chain advances at the bar boundary. Missing slots are skipped with a
message, not silently. `M16`.

---

## 12. Scenes

**WIRED**

A scene is a snapshot of the 16 part mutes, solos and trims, plus a name.
There are 8 scenes per pattern. Switching a scene fades the part gains
over one beat, so a mute is a performance move, not a click.

### 12.1 Mute and solo

Press `PART_MUTE`. The layer lights.

```
S1 P01 120 PLAY B1
SCENE 1 LIVE
PAD MUTES
ENTER COPY
SHIFT ENTER PASTE
ERASE CLEAR
```

| Control | Action |
| --- | --- |
| Pads | Mute or unmute a part |
| `SHIFT` + pad | Solo a part; press again to clear |
| `BAR_1` to `BAR_4` | Scene 1 to 4 |
| `SHIFT` + bar | Scene 5 to 8 |
| `PART_PREV` / `PART_NEXT` | Select a part for trim |
| `LEVEL` | Trim the selected part |
| `ENTER` | Copy the scene |
| `SHIFT` + `ENTER` | Paste the scene |
| `PART_ERASE` | Clear the scene |
| `SHIFT` + `PART_ERASE` | Rename the scene |
| `EXIT` | Back to performance |

A muted part is dark. A soloed part is blue. The scene name is on row 1.

Today the scene fade is fixed at four steps and ignores the trim. Solo
has no control. The scene count is 8; `ELECTRIBEOS-CONTROLS.md` still says
16. `M13`.

### 12.2 Scene copy and clear

`ENTER` copies the whole scene: mutes, solos, trims and name. `SHIFT` +
`ENTER` pastes it onto the selected scene. `PART_ERASE` clears the scene
to every part audible at unity trim.

A paste replaces the target scene, so it asks first if the target is not
empty. `M13`.

---

## 13. Samples

**WIRED**

The sample memory holds 64 slots and 15 MiB of PCM. A sample is a 16 bit
PCM WAV, mono or stereo. The card holds the WAV files; the memory holds the
PCM for playback.

### 13.1 The sample manager

Select the part, then hold `SHIFT` and press `KEYBOARD`. The sample list
opens. `ENTER` on part page 6 still copies the part.

```
S1 P01 120 PLAY B1
SAMPLES 01-08
01 KICK 02 SNARE
03 HAT 04 CLAP
05 06 07 08
ENTER OPEN
```

| Control | Action |
| --- | --- |
| Pads | Select a sample slot |
| `LEFT` / `RIGHT` | Previous or next page of 8 |
| `ENTER` | Open the slot detail |
| `WRITE` | Import the WAV for this slot |
| `SHIFT` + `WRITE` | Assign the slot to the selected part |
| `PART_ERASE` | Delete the slot, then confirm |
| `EXIT` | Back |

A slot is either empty or holds a sample. The pad LED is red when the slot
is used and blue when it is selected.

### 13.2 Slot detail

```
S1 P01 120 PLAY B1
SAMPLE 01 KICK
FRAMES 24000
RATE 48000 MONO
LOOP FWD ROOT C3
ENTER AUDITION
```

| Knob | Parameter | Notes |
| --- | --- | --- |
| 1 | Start | Frame inside the sample |
| 2 | End | Frame inside the sample |
| 3 | Loop | `OFF`, `FWD`, `PING`, `REV` |
| 4 | Root note | The note that plays at 1x |
| 5 | Tune | About 0.5x to 1.5x |
| 6 | Assign | Part 1 to 16 |

`ENTER` auditions the sample. The keyboard layer plays it across the
pads. `EXIT` returns to the list.

Loop modes `PING` and `REV` behave like `FWD` today, and the slot's own
loop points are ignored; the part start and end become the loop. `M19`.

### 13.3 Import

1. Select an empty slot.
2. Press `WRITE`.
3. The manager looks for `/EOS/SMP_nnn.wav`, where `nnn` is the slot
   number.
4. It checks the WAV: 16 bit PCM, 1 or 2 channels, at most 1,048,576
   frames.
5. It copies the PCM into the arena and shows the result.

```
S1 P01 120 PLAY B1
IMPORT SAMPLE 01
/EOS/SMP_001.WAV
READ 24000 FRAMES
ENTER START
EXIT CANCEL
```

Errors are dialogs, not serial text:

| Error | Message |
| --- | --- |
| File missing | `NO FILE` |
| Not a WAV | `NOT A WAV` |
| Wrong format | `NEED 16 BIT PCM` |
| Too long | `SAMPLE TOO LONG` |
| Arena full | `NO SAMPLE MEMORY` |
| CRC bad | `FILE CORRUPT` |

Today import is hidden on `SHIFT` + `WRITE` in the pattern layer, imports
only the selected part's slot, and reports to the serial console. There
is no list, trim, audition or delete. `M11`.

### 13.4 Limits

The arena is 15 MiB. A 48 kHz mono sample of 1,048,576 frames takes 2 MiB.
Stereo takes twice the space. The manager shows used and free memory on
the list screen.

```
S1 P01 120 PLAY B1
SAMPLES 01-08
USED 6.2 MB
FREE 8.8 MB
ENTER OPEN
```

Decimal MB is a display convention. `M11`.

### 13.5 Missing samples

A pattern stores the sample slot numbers, not the samples. If a WAV is
missing at boot, the part is silent and the manager marks the slot
`MISSING`. A pattern copied to another card must bring its WAVs. The
target adds a collect function to copy them. `M11`, `M22`.

---

## 14. System, MIDI and USB

**TARGET**

### 14.1 System settings

Hold `SHIFT` and press `MASTER_FX`.

```
S1 P01 120 PLAY B1
SYSTEM 1/2
TEMPO 120 SWING 0
MIDI CH 01
CLOCK INT USB MIDI
EXIT DONE
```

| Knob | Setting | Values |
| --- | --- | --- |
| 1 | Tempo | 20 to 300 BPM |
| 2 | Swing | 0 to 100 |
| 3 | MIDI channel | 1 to 16, or `ALL` |
| 4 | Clock source | `INT`, `MIDI`, `USB` |
| 5 | USB mode | `MIDI`, `MSC`, `OFF` |

`RIGHT` opens page 2.

```
S1 P01 120 PLAY B1
SYSTEM 2/2
METRO OFF LEVEL 0
VEL CURVE NORMAL
SCENE FADE 1 BEAT
EXIT DONE
```

| Knob | Setting | Values |
| --- | --- | --- |
| 1 | Metronome | `OFF`, `ON` |
| 2 | Metronome level | 0 to 100 |
| 3 | Pad velocity curve | `SOFT`, `NORMAL`, `HARD`, `FIXED` |
| 4 | Scene fade | 0 to 8 beats |

Settings are stored in `/EOS/SYS.CFG` and load at boot. They are not part
of a pattern. `M15`.

### 14.2 MIDI

```
S1 P01 120 PLAY B1
MIDI
IN CH 01 OUT CH 01
CLOCK EXT
USB MIDI
EXIT DONE
```

| Message | Behaviour |
| --- | --- |
| Note on and off | Plays the selected part, velocity 1 to 127 |
| Clock | Follows the selected clock source |
| Start, stop, continue | Starts, stops and resumes the transport |
| Program change | Loads a pattern slot, 1 to 250 |
| Control change 1 | Mod wheel |
| Channel aftertouch | Aftertouch |
| Pitch bend | Not assigned yet; target is ±2 semitones |

Each part has its own MIDI channel. The default is part number, 1 to 16.
The system channel is for the transport and program change. `M15`.

### 14.3 USB

USB has two modes and only one can be active.

**MIDI mode.** The ElectribeOS appears as a MIDI device. Notes, clock and
program change work as above. The card is not visible to the host.

**MSC mode.** The card appears as a disk. The firmware unmounts FatFS
before the host mounts it, and the screen says:

```
S1 P01 120 PLAY B1
USB MODE MSC
CARD OWNED BY HOST
EXIT TO UNMOUNT
```

While the card is owned by the host, the instrument cannot save or load.
`EXIT` returns to the instrument, unmounts the host volume and remounts
FatFS. Pulling the cable while the host is writing can corrupt the card;
the same recovery rules as a power cut apply. `M15`.

USB audio is not supported. It would need a USB audio class device, a
second audio clock and a change to the DSP budget. It is not in this
plan.

---

## 15. Saving, loading and recovery

**BUILT, with gaps**

### 15.1 The save

A save is one transaction:

1. Write `/EOS/PAT_nnn.tmp`.
2. Close it and check the write.
3. Move the old pattern to `/EOS/PAT_nnn.bak`.
4. Rename the temporary over the real name.
5. Remove the backup.

Every prefix leaves either the old pattern, the new pattern or a backup
that recovery can restore. The card must support rename. `BUILT`.

### 15.2 Boot recovery

At mount, the firmware collects backups and temporaries, closes the
directory, then repairs. A backup with no pattern is restored. A stale
backup is removed. An orphan temporary is removed.

```
S1 P01 120 PLAY B1
RECOVERED
SLOT 001 RESTORED
CHECK THE PATTERN
EXIT DONE
```

A file that fails the header, version or CRC check is not loaded. The
live pattern stays unchanged.

### 15.3 Errors

```
S1 P01 120 PLAY B1
SAVE FAILED
CARD WRITE ERROR
SLOT 001 UNCHANGED
EXIT DONE
```

```
S1 P01 120 PLAY B1
LOAD FAILED
BAD FILE OR CARD
KEPT PATTERN 001
EXIT DONE
```

| Error | Cause | What to do |
| --- | --- | --- |
| `NO CARD` | No card or no `/EOS` | Fit a FAT32 card |
| `CARD FULL` | No space for the temporary | Delete a pattern |
| `WRITE ERROR` | Card removed or bad block | Reinsert, retry |
| `BAD FILE` | Wrong magic, version or CRC | Keep the old pattern |
| `NO FILE` | Slot is empty | Choose another slot |
| `NO SAMPLE MEMORY` | Arena is full | Delete a sample |

Today save and load results go to the serial console only. `M3`, `M12`.

### 15.4 What a pattern does not contain

A pattern does not contain the samples. It stores slot numbers. It does
not contain the system settings. It does contain the scenes and the
chain. A pattern copied to another card without its WAVs plays silence on
the sample parts. `M22`.

---

## 16. Workflows

These are the test cases for the whole design. If a step needs a screen
that does not exist, the design is not finished.

### 16.1 Make a beat from scratch

1. Power on. The last pattern loads, or an empty pattern starts.
2. Press `SEQUENCER`.
3. Select part 1 with `PART_NEXT` or a pad while holding `SHIFT`.
4. Press pads 1, 5, 9 and 13 to make a four on the floor.
5. Press `ENTER` on step 1. Set note to the kick, velocity 110, gate 40.
6. Select part 2. Program the snare on steps 5 and 13.
7. Select part 3. Program closed hats on every other step.
8. Press `PLAY`. Adjust tempo with `TAP` or the system menu.
9. Press `STOP`. Press `WRITE` to save to the selected slot.

### 16.2 Record a melody

1. Select the part and press `KEYBOARD`.
2. Press `RECORD`, then `PLAY`.
3. Play the pads. The notes land on the nearest step.
4. Press `STOP`.
5. Open the step detail on a wrong note and fix its pitch or velocity.

### 16.3 Shape a sound

1. Select the part and press `ENTER`.
2. Page 1: set level, pan, filter cutoff and resonance.
3. Page 2: choose the OSC1 type and shape.
4. Page 4: set the amp and filter envelopes.
5. Page 5: choose an LFO and set the matrix depth.
6. Page 6: choose the insert effect and mix.
7. Press `MASTER_FX` to open the master effect, then `MFX_SEND` to choose
   one and `MFX_HOLD` to edit it.
8. `EXIT` to the home screen. The sound is live.

### 16.4 Build a scene performance

1. Press `PART_MUTE`.
2. Mute the parts you do not want in scene 1.
3. Select scene 2 with `BAR_2`. Unmute the lead and mute the drums.
4. Select scene 3. Solo the bass.
5. Name each scene with `SHIFT` + `PART_ERASE`.
6. `EXIT`. Press the bars while the pattern plays to move through the
   scenes. The parts fade over one beat.

### 16.5 Chain a set

1. Press `SHIFT` + `PATTERN_SET`.
2. Add pattern 1, length 4 bars.
3. Add pattern 4, length 2 bars.
4. Add pattern 7, length 4 bars.
5. `SHIFT` + `ENTER` turns the chain on.
6. Press `PLAY`. `SHIFT` + `STEP_JUMP` skips to the next entry.
7. Save. The chain is part of the pattern today, which is why the target
   moves it to a set file. `M16`.

### 16.6 Import a sample and play it

1. Hold `SHIFT` and press `KEYBOARD` to open the sample manager.
2. Select an empty slot.
3. Press `WRITE`. The manager imports `/EOS/SMP_nnn.wav`.
4. Open the slot. Set root note, start, end and loop.
5. Assign the slot to a part.
6. On the part, set OSC1 type to `SAMPLE`.
7. Press `KEYBOARD` and play the pads.
8. Save the pattern. The WAV stays on the card; the pattern keeps the
   slot number. `M11`.

### 16.7 Move a pattern to another card

1. Save the pattern.
2. Copy `/EOS/PAT_nnn.eospat` and every referenced `/EOS/SMP_nnn.wav`.
3. On the other card, keep the same folder names and slot numbers.
4. Boot. The pattern loads and the samples import.

The target adds a collect command that copies the WAVs for you. `M22`.

---

## 17. Input reference

### 17.1 PERFORM

| Control | Action |
| --- | --- |
| Pads | Select part 1 to 16 |
| `PART_PREV` / `PART_NEXT` | Previous or next part |
| `LEFT` / `RIGHT` | Part -4 or +4 |
| Knobs | Page 1 parameters |
| `OSC`, `FILTER`, `MOD`, `INSERT`, `MAIN` encoders | As section 2.2 |
| `TRIGGER` | Next part page |
| `AMP_EG` | Envelope page |
| `LPF` / `HPF` / `BPF` | Filter model |
| `IFX_ON` | Insert bypass |
| `PART_MUTE` | Scene layer |
| `ENTER` | Part editor |
| `SHIFT` + `ENTER` | Paste part |
| `PART_ERASE` | Clear part, then confirm |
| `SHIFT` + `PART_ERASE` | Initialise part, then confirm |
| `SHIFT` + `PART_PREV` | Rename part |
| `KEYBOARD` | Keyboard layer |
| `SEQUENCER` | Sequencer |
| `PATTERN_SET` | Pattern browser |
| `MASTER_FX` | Master FX screen |
| `SHIFT` + `MASTER_FX` | System |
| `MFX_SEND` | Cycle master FX |
| `MFX_HOLD` | Master FX knobs |
| `TOUCH_SCALE` | Performance controls |
| Touch strip | Mod depth and speed `M17` |

### 17.2 PART

| Control | Action |
| --- | --- |
| Pads | Play the part from C3 |
| Knobs | Current page parameters |
| `TRIGGER` | Next page |
| `SHIFT` + `TRIGGER` | Previous page |
| `AMP_EG` | Envelopes or back to sound |
| `SHIFT` + `AMP_EG` | Pitch envelope |
| `ENTER` | Copy part |
| `SHIFT` + `ENTER` | Paste part |
| `PART_ERASE` | Reset the touched parameter |
| `SHIFT` + `PART_ERASE` | Initialise part |
| `EXIT` | Back to performance |

### 17.3 SEQUENCER

| Control | Action |
| --- | --- |
| Pads | Toggle step or focus it |
| `SHIFT` + pad | Select part |
| `BAR_0` to `BAR_3` | Pages 1 to 4 |
| `SHIFT` + bar | Pages 5 to 8 |
| `LEFT` / `RIGHT` | Focus -1 or +1 step |
| `SHIFT` + `LEFT` / `RIGHT` | Focus -16 or +16 steps |
| Knobs | Write a lock on the focused step |
| `ENTER` | Open the step detail |
| `MFX_HOLD` | Copy locks |
| `SHIFT` + `MFX_HOLD` | Paste locks |
| `PART_ERASE` | Clear step |
| `TOUCH_SCALE` | Fill edit |
| `MASTER_FX` | Slide edit |
| `SHIFT` + `SEQUENCER` | Setup |
| `RECORD` | Arm live record |
| `PLAY` / `STOP` | Transport |
| `TAP` | Tempo |
| `STEP_JUMP` | Next bar |

### 17.4 PATTERN

| Control | Action |
| --- | --- |
| Pads | Select slot |
| `LEFT` / `RIGHT` | Previous or next page |
| `ENTER` | Load |
| `WRITE` | Save |
| `SHIFT` + `WRITE` | Save as |
| `PART_ERASE` | Erase, then confirm |
| `SHIFT` + `PART_ERASE` | Rename |
| `SHIFT` + `ENTER` | Chain on or off |
| `SHIFT` + `PATTERN_SET` | Chain editor |
| `SHIFT` + `STOP` (in `PATTERN`) | New pattern, then confirm |
| `EXIT` | Back |

### 17.5 SAMPLE

| Control | Action |
| --- | --- |
| Pads | Select slot |
| `LEFT` / `RIGHT` | Page of 8 |
| `ENTER` | Open or audition |
| `WRITE` | Import |
| `SHIFT` + `WRITE` | Assign |
| `PART_ERASE` | Delete, then confirm |
| Knobs 1 to 6 | Start, end, loop, root, tune, assign |
| `EXIT` | Back |

### 17.6 SCENE

| Control | Action |
| --- | --- |
| Pads | Mute |
| `SHIFT` + pad | Solo |
| `BAR_0` to `BAR_3` | Scenes 1 to 4 |
| `SHIFT` + bar | Scenes 5 to 8 |
| `PART_PREV` / `PART_NEXT` | Select part for trim |
| `LEVEL` | Trim |
| `ENTER` | Copy |
| `SHIFT` + `ENTER` | Paste |
| `PART_ERASE` | Clear |
| `SHIFT` + `PART_ERASE` | Rename |
| `EXIT` | Back |

### 17.7 SYSTEM and DIALOG

| Control | Action |
| --- | --- |
| Knobs | Edit the row under the display cursor |
| `RIGHT` / `LEFT` | Page 1 or 2 |
| `ENTER` | Confirm |
| `EXIT` | Cancel or back |
| Any other button | Ignored while a dialog is open |

---

## 18. Status and gaps

### 18.1 What exists today

| Area | Status |
| --- | --- |
| DSP engine, 16 parts, 32 voices | Built, host tested |
| Pattern format, CRC, atomic save | Built, host tested |
| Sequencer timing, playhead | Built, host tested |
| Scene model, copy, name | Built, host tested |
| Sample import from WAV | Wired, one hidden path |
| Panel layer state machine | Built, host tested |
| Display | Built, but only three screens |
| Part editor | Wired, no visible parameter pages |
| Note entry and record | Missing |
| Sample manager | Missing |
| MIDI and USB | Missing or stubbed |
| System menu | Missing |
| Hardware boot | Never run |

### 18.2 The gap register

Each gap is tracked in `TODO.md` under the same number.

| ID | Gap |
| --- | --- |
| `M1` | Live record and step note entry |
| `M2` | Step detail, focus and lock feedback |
| `M3` | Screen framework: status row, overlays, dialogs |
| `M4` | Part editor entry, page map and labels |
| `M5` | Encoder roles and encoder LEDs |
| `M6` | Oscillator controls and models |
| `M7` | Filter models, drive and keytrack |
| `M8` | LFO type, depth, sync and retrigger |
| `M9` | Matrix editor and the missing destinations |
| `M10` | Effect split, labels and parameters |
| `M11` | Sample manager and sample limits |
| `M12` | Pattern browser and storage commands |
| `M13` | Scene solo, trim, fade and count |
| `M14` | Tempo, swing, metronome and count in |
| `M15` | MIDI clock, channels, USB and settings |
| `M16` | Chain ownership and dirty handling |
| `M17` | Touch strip, velocity and performance controls |
| `M18` | Voice and audio correctness |
| `M19` | Sequencer data limits |
| `M20` | Dead code and file splits |
| `M21` | Undo, dirty indicator and auto save |
| `M22` | Self contained pattern and sample export |
| `M23` | Host tests for screens and workflows |
| `M24` | Unison, supersaw and drum models |

### 18.3 The first fix order

1. `M3`: no workflow is usable without a status row and dialogs.
2. `M1`, `M2`: no melody can be entered today.
3. `M12`: saving from the home screen can overwrite slot 1.
4. `M11`: samples cannot be managed.
5. `M4`, `M5`, `M10`: the sound controls must agree with the labels.
6. The rest, in the order the manual uses them.

### 18.4 What is not verified

Nothing here has run on an Electribe 2. The screen layouts are drawings,
not photographs. The button names come from the firmware's input table.
The sample limits come from the shared memory layout. The timing and the
sound quality are host measurements and assumptions, not hardware
measurements.

---

## 19. Glossary

| Term | Meaning |
| --- | --- |
| Part | One sound, with three oscillators, a filter and an insert effect |
| Pattern | 16 parts, their steps, 8 scenes and a chain |
| Scene | A mute, solo and trim snapshot |
| Step | One 16th note position in a part |
| Lock | A parameter value stored on one step |
| Fill | A step that plays only when fill is armed |
| Slide | A step that glides into the next |
| Tie | A step that holds into the next |
| Ratchet | A step that retriggers up to four times |
| Micro | A step played early or late |
| Chain | A list of patterns and bar lengths |
| Arena | The 15 MiB sample memory |
| Insert | The per part effect |
| Master effect | The effect on the summed bus |
| DSP | The Blackfin that runs the voices and owns the clock |
| ARM | The processor that runs the panel, card and screen |

---

End of manual.
