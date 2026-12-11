# ElectribeOS User Manual

Status: target behaviour and player-facing reference
Owner: product/UI workstream
Last reviewed: 2026-12-11

ElectribeOS is a clean-room operating system for the Korg Electribe 2.
This manual describes the instrument as a finished music product: what each
control does, what each screen shows, and how a sound or a pattern is made.

The interaction contract is [`docs/UI.md`](docs/UI.md); the physical control
contract is [`ELECTRIBEOS-CONTROLS.md`](ELECTRIBEOS-CONTROLS.md); the status
ledger is [`docs/STATUS.md`](docs/STATUS.md). This manual does not own status
or work order. Where a mockup and `docs/UI.md` disagree, the UI document wins.

It is also the player-facing design reference. The firmware is not finished. Some screens
below exist, some are partial, and some are the target design. Each chapter
starts with one of these tags:

| Tag | Status word | Meaning |
| --- | --- | --- |
| **BUILT** | `BUILT-HOST` | The code exists and the host tests cover the logic. |
| **WIRED** | `WIRED` | The code exists and the real panel route reaches it; no hardware proof. |
| **TARGET** | `SPEC` | This is the specified design. The code does not do it yet. |

These are chapter tags, not status claims. The six status words are defined in
[`docs/README.md`](docs/README.md), and [`docs/STATUS.md`](docs/STATUS.md) is
the only evidence ledger.

Every gap has an `M` number. The register at the end of `TODO.md` says what
is missing and what "done" means. Nothing here has run on an Electribe 2.

---

## Contents

1. The instrument
2. The panel and the display
3. The visual interface
4. The part editor
5. Oscillators
6. The filter
7. Envelopes
8. LFOs and the modulation matrix
9. Effects
10. The sequencer
11. Patterns, songs and projects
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
| Voice slots | 32 slots; the working target cap is about 14 at the current budget, not a 32-voice shipping claim |
| Steps per part | 1 to 128 |
| Step resolution | 16th notes |
| Scenes | 8 |
| Patterns per project | 250 |
| Songs per project | 32 |
| Entries per song | up to 64 |
| Sample slots | 64 |
| Sample memory | 15 MiB |
| Sample format | 16 bit PCM, mono or stereo |
| Pattern tempo | 20 to 300 BPM |

A part is one sound. A pattern is 16 part sounds, their steps, the 8 scenes,
the tempo and the swing. A song is a list of patterns. A project holds 250
patterns, 32 songs, 64 samples and the settings. A scene is a mute, solo and
trim snapshot of the 16 parts. A sample is a WAV file loaded into the sample
memory and assigned to one sample slot.

### What the instrument is not

It is not a DAW. It has no audio recording, no plugin host and no undo
history. Songs arrange patterns, and a chain is a temporary song. `M22`,
`M23`.

---

## 2. The panel and the display

### 2.1 The display

The panel is 128 by 64 pixels. The interface uses two text sizes. The 3 by 5
font at 1x gives **32 columns and 10 rows** for labels, lists and the part
grid. The 3 by 5 font at 2x gives **18 columns and 6 rows** for one large
value or a dialog title. The old 18 by 6 text screen remains for diagnostics.

The font has letters, digits and this punctuation:

```
- _ . ! ? / + * ( ) #
```

It has no colon, comma, equal sign, square bracket or percent sign. The
interface uses spaces, `.` and `-` instead. Lowercase is folded to uppercase.
Anything outside the font is blank.

The screen mockups use `+`, `-`, `|` and `/` as drawing characters for boxes
and waveforms. They are pixels, not font glyphs.

Screens use a fixed status row, a title row and seven body rows:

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

The status row is **WIRED**. The shell and the name and performance overlays
show it. `M3`.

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
The exact meaning depends on the workspace or overlay and is listed for each
screen.

There are four bar buttons. In the sequencer they select step pages 1 to 8
with `SHIFT`. In the pattern browser they select the bank group. In a scene
they select the scene.

### 2.5 The buttons

The button names below are the names printed on the panel.

| Button | Tap | Hold `SHIFT` |
| --- | --- | --- |
| `PLAY` | Start from step 1 | Start from the current step |
| `STOP` | Stop and hold | Stop and return to step 1 |
| `RECORD` | Arm live record | Step record |
| `TAP` | Tap tempo | Reset the tap average |
| `STEP_JUMP` | Jump to the next bar | Jump to the next song entry |
| `GATE_ARP` | Hold notes retrigger each beat | Arpeggiator setup |
| `CHORD` | Latch played notes | Chord memory setup |
| `TOUCH_SCALE` | Performance controls in `PERFORM`; fill edit in `SEQUENCE` | - |
| `MASTER_FX` | Master effect screen; slide edit in `SEQUENCE` | System settings |
| `MFX_HOLD` | Master FX knobs on or off | Reset the master effect |
| `MFX_SEND` | Cycle the master effect | Select the previous master effect |
| `LEFT` / `RIGHT` | Move one step, slot or page | Move one bar |
| `ENTER` | Open, load or confirm | Second function of the screen |
| `EXIT` | Back one level | Reload the snapshot in `LIBRARY`; back to `PERFORM` elsewhere |
| `WRITE` | Save | Save as |
| `PART_PREV` / `PART_NEXT` | Select the part | Select the part, wrap around |
| `PART_MUTE` | Open the `SCENE` overlay | - |
| `PART_ERASE` | Clear the focused thing | Clear the whole part |
| `SEQUENCER` | `SEQUENCE` workspace | Sequencer setup |
| `KEYBOARD` | `SOUND` with the pads as keys | `LIBRARY` samples |
| `PATTERN_SET` | `LIBRARY` patterns; hold and press pads for a chain | `LIBRARY` songs |
| `LPF` / `HPF` / `BPF` | Filter model shortcut | Filter model shortcut, fine |
| `TRIGGER` | Next part page | Previous part page |
| `AMP_EG` | Amp and filter envelopes | Pitch envelope |
| `IFX_ON` | Insert effect on or off | Insert effect edit |
| `SHIFT` | Second function; fill with a pad, control all with a knob in `PERFORM` | - |

`M3`, `M5`, `M12`, `M16`. The table is the contract for the target; today
only a subset is handled.

### 2.6 Workspaces and overlays

Work is done in one of four workspaces. A button opens one; `EXIT` returns to
`PERFORM`. The full transition table is in [`docs/UI.md`](docs/UI.md).

| Workspace | Enter | Pads mean |
| --- | --- | --- |
| `PERFORM` | boot, `EXIT` from anywhere | Select a part |
| `SEQUENCE` | `SEQUENCER` | Toggle steps |
| `SOUND` | `ENTER` on a part, or `KEYBOARD` | Play the part chromatically |
| `LIBRARY` | `PATTERN_SET`, `SHIFT` + `PATTERN_SET`, `SHIFT` + `KEYBOARD` | Select a slot or entry |

Two overlays sit on top of the current workspace and do not replace it:

| Overlay | Enter | Pads mean |
| --- | --- | --- |
| `SCENE` | `PART_MUTE` | Mute or solo a part |
| `SYSTEM` | `SHIFT` + `MASTER_FX` | Change a setting |

`DIALOG` is a modal overlay, not a workspace. `SHIFT` is never a workspace or
an overlay: it is the second function of the control under your finger.

### 2.7 What the LEDs show

| LED | Meaning |
| --- | --- |
| Workspace or overlay button | The active workspace or overlay |
| Pad red | Step active, part selected, slot occupied, sample used |
| Pad blue | Fill, slide, mute state, current slot, chain entry |
| Bar red | Current step page 1 to 4, or scene 1 to 4 |
| Bar blue | Current page 5 to 8, scene 5 to 8, or page has data |
| `PLAY` | Transport running |
| `REC` | Record armed |
| `PART_MUTE` | `SCENE` overlay open |
| `TOUCH_SCALE` | Performance controls armed |
| Encoder LEDs | The encoder was moved last; this is the edit focus |

`M3`, `M12`, `M13`.

---

## 3. The visual interface

**WIRED — target interaction is [`docs/UI.md`](docs/UI.md)**

The shell, the font and the screen drawings exist. The panel buttons push
screens and `EXIT` backs out. The live data wiring is not complete. The
workspace model and acceptance criteria in `docs/UI.md` are the target; this
chapter is the player-facing mockup appendix.

The screen is a 128 by 64 pixel instrument panel, not a text console. The
grammar follows the Elektron machines (Digitone, Digitakt and Syntakt),
adapted to eleven knobs: one glance tells you the pattern, the page, the
value and what the knobs do.

### 3.1 Screen anatomy

The display is **32 columns by 10 rows** of the 3 by 5 font at 1x. Each cell
is 4 by 6 pixels: 32 x 4 = 128 and 10 x 6 = 60, with four pixels left at the
bottom. The status row is row 1, the screen title is row 2, the body is rows
3 to 9 and the footer is row 10. The mockups below leave the fixed status
row out; they start at the title.

```
A01 KICK LOOP      120 BPM PLAY>
01 KIK 02 SNR 03 HAT 04 CLP
[####] [###]  [###]  [###]
05 BAS 06 LED 07 PAD 08 KEY
[#####][####] [#####][####]
09 RID 10 TOM 11 FX  12 VOX
[###]  [###]  [####] [###]
13 PRC 14 STB 15 NOI 16 MID
[###]  [####] [###]  [###]
PAD SEL TRIG PAGE 1/6 ENTER ED
```

Every mockup in this chapter is a 32 by 10 cell map. One character is one
font cell, not a pixel. The status row, title row and footer are drawn
inverted on the panel; they are plain text here.

### 3.2 Type and graphics

The display has no grayscale. It has pixels, so the interface uses shape,
inversion and repetition.

| Element | Use |
| --- | --- |
| 3 by 5 font at 1x | Labels, names, values: 32 by 10 cells |
| 3 by 5 font at 2x | One large value or a dialog title: 18 by 6 |
| 8 by 8 icons | Part type, transport, lock, mod, sample, warning |
| 1 px lines | Boxes, grids, envelopes and waveforms |
| Inverted bars | Header, footer, selection and playhead |
| 4 px meters | Level, send and sample memory |
| Page dots | `*` current page, `.` other pages |

The 2x font is used only for one value at a time. The panel never shows
lowercase.

### 3.3 The home screen

The home is a 4 by 4 part grid. Each cell shows the part number, a three
character name and a four pixel level meter. A selected cell is inverted; a
muted part is a dashed cell; a soloed part carries `S`; a playing part shows
a blinking dot.

```
A01 KICK LOOP      120 BPM PLAY>
01 KIK 02 SNR 03 HAT 04 CLP
[####] [###]  [###]  [###]
05 BAS 06 LED 07 PAD 08 KEY
[#####][####] [#####][####]
09 RID 10 TOM 11 FX  12 VOX
[###]  [###]  [####] [###]
13 PRC 14 STB 15 NOI 16 MID
[###]  [####] [###]  [###]
PAD SEL TRIG PAGE 1/6 ENTER ED
```

The eight left knobs edit page 1 of the selected part. The three right knobs
are fixed on every page: shape, insert mix and master volume.

### 3.4 Parameter pages

A part has six sections: `SOUND`, `OSC1`, `OSC2`, `ENV`, `MOD`, `SAMPLE`.
Each section fits on one or two pages. A page shows **eight cells** in one
row, each four cells wide. The cell under the last moved knob is inverted.

```
A01 KICK  FILTER 1/2   PAGE 1/2
CUT RES DRV KEY ENV ATK DEC SUS
640 220 0   0   600 1ms 400 0
   /----\____
  /          \____
 /                \____



PAGE 1/2 * .   KNOB EDIT
```

The last row is a graph: filter curve, envelope, waveform or matrix routing.
The graph is live: it follows the selected part's cutoff and resonance, the
amp envelope times, the oscillator type and shape, the eight matrix routes
and the sample start and end.
The footer shows the page dots and the current page.

`TRIGGER` steps the pages. The `OSC`, `FILTER`, `MOD` and `INSERT` encoders
jump to their section. The three fixed knobs keep a performance control
under the hand when the page changes.

### 3.5 The sequencer

The step screen shows the selected part as a 16 step grid, two rows of eight.
The playhead is an inverted cell; the focused step is ringed.

```
S1 P01 120 PLAY B1
SEQUENCE KICK 1-16
01# 02. 03# 04. 05# 06. 07# 08.
09# 10. 11# 12. 13# 14. 15# 16.
             ^ playhead
STEP 05 NOTE C5 VEL 100 GATE 50
PROB 100 RAT 1 MICRO +00 LOCKS 2



PAD STEP BAR PAGE ENTER DETAIL
```

The grid shows active, fill, slide and tie marks. The bar buttons page 1 to
8. The lower rows show the focused step.

### 3.6 The pattern browser

The browser is one bank of 16 patterns; 16 banks. Occupied is `*`, empty is
`.`, and the selected slot is inverted. Pad LEDs mirror the screen.

```
LIBRARY PATTERNS A
* . * . . * . .
. . . . . . . .
NAME KICK LO LEN 016 TEMPO 120
SAVED SLOT 001 SW 00



PAD SLOT  BAR BANK  LOAD
```

`LEFT` and `RIGHT` move the bank. `BAR` selects the bank group. `ENTER` loads
the selected slot. If the live pattern is dirty, the load asks first; the
dialog is in section 3.10. The footer shows pad, bank and load; `WRITE` saves.

### 3.7 Songs

A song is a list of patterns with repeats, transpose and a scene. The playing
entry is inverted. `ENTER` opens the pattern picker for the selected entry.

```
SONG 01 NIGHT SET   BAR 03/16
01 A01 KICK   x4 +0 S1
02 A05 BREAK  x2 +0 S2
>03 B02 DROP  x8 +0 S1
04 B07 OUTRO  x4 -2 S3
LOOP ON 64 ENTRIES



ENTER ADD KNOB ED ERASE DEL
```

### 3.8 The sample manager

The sample screen is a waveform with start, loop and end markers. The header
shows rate, channels and length.

```
SAMPLE 01 KICK 48k MONO 1.0s
+----------------------------+
|  __/\___/\___/\___/\___    |
|_/                        \_|
| ^START   ^LOOP   ^END      |
+----------------------------+
START 0 END 24000 LOOP FWD
ROOT C3 TUNE +0   96 KB

ENTER AUD WRI IMP SH ASSIGN
```

### 3.9 Utility

Utility is six pages: `GLOBAL`, `MIDI`, `USB`, `CARD`, `INFO` and `PROJECT`.
`LEFT` and `RIGHT` move between pages.

```
SYSTEM GLOBAL 1/6    120 BPM
TEMPO 120.0  SWING 0
METRO OFF    VEL NORMAL
SCENE FADE 1 BEAT
MIDI CH 01   CLOCK INT
USB MIDI     CONTRAST 7
PROJECT 01   CARD 12.4G


KNOB EDIT LEFT RIGHT PAGE
```

```
SYSTEM MIDI 2/6      120 BPM
PART CH 01 02 03 04 05 06
GLOBAL CH 01  CLOCK INT
TRANSPORT IN  NRPN ON
CLOCK INT    SEND OFF
CC MAP FACTORY LEARN OFF
PROG CH ON   PB 2 SEMI



ENTER SRC WRITE SEND
```

`GLOBAL` holds tempo, swing, metronome, velocity curve and scene fade.
`MIDI` holds channels, clock, CC and NRPN, learn and program change. `CARD`
shows free space, collect, verify and format. `INFO` shows firmware, DSP load
and self test. `PROJECT` loads, saves and copies the set.

### 3.10 Dialogs

A destructive action uses a modal box. The title is inverted, and the only
live buttons are `ENTER` and `EXIT`.

```
! OVERWRITE PATTERN
SLOT A05 ALREADY HOLDS
KICK LOOP 2 09 DEC 2026
ENTER YES      EXIT NO






```

### 3.11 Screen map

```
PERFORM
SEQUENCE  GRID  DETAIL
SOUND     SOUND OSC1 OSC2 ENV MOD SAMPLE
LIBRARY   PATTERNS  SONGS  SAMPLES  PROJECT
SCENE     overlay on the workspace underneath
SYSTEM    overlay: GLOBAL MIDI USB CARD INFO PROJECT
```

### 3.12 Boot

```
ELECTRIBEOS
CHECKING CARD
LOAD PROJECT 01
A01 KICK LOOP
READY





```

If no card is present the screen says `NO CARD` and `INSERT A CARD`.
The boot never waits for a button.

## 4. The part editor

**WIRED**

A part is a complete sound. Press `ENTER` on the home screen to edit the
selected part. `EXIT` returns to the home screen with the sound intact.
Today `ENTER` copies the part and the editor is reached with `KEYBOARD`.
`M4`.

### 4.1 The six pages

`TRIGGER` steps through the pages. `AMP_EG` jumps to page 4. The bar LEDs
show the page: red bars 1 to 4, blue bars 5 and 6.

| Page | Name | Eight page knobs |
| --- | --- | --- |
| 1 | `SOUND` | Level, pan, pitch, resonance, filter EG, mod depth, amp attack, amp decay |
| 2 | `OSC1` | Type, level, pitch, detune, shape, FM ratio, FM depth, phase |
| 3 | `OSC2 3` | OSC2 pitch, detune, shape, FM ratio, FM depth, OSC3 type, level, pitch |
| 4 | `ENV` | Amp A, D, S, R, filter A, D, S, R |
| 5 | `MOD` | Pitch depth, amp velocity, LFO1 type, rate, depth, LFO2 type, rate, depth |
| 6 | `SAMPLE` | Slot, start, end, loop, tune, IFX A, B, C |

The left eight knobs edit the page. The three right knobs are fixed on every
page: shape, insert mix and master volume. Page 1 is the performance page;
pages 2 to 6 are edit pages. The display names the knob when you turn it.
`M4`.

### 4.2 Page 1 in detail

The SOUND page follows the grammar in section 3.4; the graph shows the
filter curve from the cutoff, resonance and type.

The page shows eight cells. `LEFT` and `RIGHT` move the focus by one cell.
The last knob is the part level on every page; the two before it are the
page's performance controls.

| Knob | Parameter | Range | Notes |
| --- | --- | --- | --- |
| 1 | Level | 0 to 1023 | Part output level |
| 2 | Pan | 0 to 1023 | 511 is centre |
| 3 | Pitch | -24 to +24 semitones | Part transpose |
| 4 | Resonance | 0 to 1023 | Filter feedback |
| 5 | Filter EG | -1023 to 1023 | Envelope amount |
| 6 | Mod depth | -1023 to 1023 | Selected matrix slot |
| 7 | Attack | 1 to 4001 ms | Amp attack |
| 8 | Decay | 1 to 4001 ms | Amp decay |

The pitch range is never more than about ±24 semitones after modulation.
`M18`.

### 4.3 Voice mode, voice cap and glide

| Parameter | Values | Behaviour |
| --- | --- | --- |
| Voice mode | `POLY`, `MONO`, `LEGATO` | How a new note takes a voice |
| Voice cap | 1 to 32 slots | Maximum voices this part may use; the current budget covers about 14 |
| Glide | 0 to 1023 | Portamento time for slide steps and legato |

`MONO` and `LEGATO` must differ: `LEGATO` does not retrigger the envelopes
when a note is held. Today both reset the envelopes and glide works only on
slide steps. `M18`.

### 4.4 Copy, paste and initialise

| Action | Control |
| --- | --- |
| Copy the part | `MFX_HOLD` |
| Paste onto another part | Select the part, `SHIFT` + `MFX_HOLD` |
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
| `NOISE` | White noise | Level, shape, pitch |
| `SAMPLE` | A sample slot | Slot, start, end, loop, tune |
| `KARPLUS` | Plucked string, 512 tap delay | Pitch, detune, glide |

### 5.1 Analog

`SHAPE` moves the wave from saw at 0, through sine at the middle, to square
at full. On a bass, keep it below the middle for a saw; on a lead, move it
past the middle for a hollow square.

The screen follows the grammar in section 3.1.

### 5.2 Wave

A sine mixed with its third harmonic. At shape 0 it is a pure sine. At full
it is a hollow, organ-like tone. This is not a wavetable oscillator yet;
there is no table control. `R13`.

### 5.3 FM

Two operators. OSC1 is the carrier. The modulator uses OSC2's pitch. `FM
RATIO` sets the modulator's frequency from half the carrier to eight times
it. Low whole ratios are hollow; high ratios are metallic. `FM DEPTH` sets
the index.

The oscillator page follows section 3.4; the graph shows the oscillator
type and shape.

### 5.4 Phase distortion

`SHAPE` bends the phase around the middle of the cycle. Low values are
soft; high values are bright and vocal. Pitch stays the same.

### 5.5 Noise

White noise from a shift register. It is the source for hats, snares and
textures. `SHAPE` sets the colour: at zero the noise is dark, and at full
it is open white. `PITCH` below the middle holds each white
sample for up to eight frames, which lowers its centre.

### 5.6 Sample

The sample oscillator plays one of the 64 sample slots. Only OSC1 can play
a sample today; OSC2 and OSC3 return silence. The target allows a sample in
any slot and shows the slot name on the part page. `M11`.

The controls are the sample slot, start, end, loop, tune and root note.
Tune is about 0.5x to 1.5x. Start and end are read when the note starts;
moving them does not change a note that is already sounding.

### 5.7 Karplus

A plucked string with a 512 tap delay line. OSC1 pitch and detune set the
period, and glide bends it during a slide step. The filter and the amp
envelope shape the body.

### 5.8 OSC2, OSC3 and the mix

OSC2 has the full control set. OSC3 is a layer with type, level, pitch,
detune and mode. The mode choices are `TRACK`, `SUB` and `FIFTH`:

| Mode | Pitch |
| --- | --- |
| `TRACK` | Same note as OSC1 |
| `SUB` | One octave down |
| `FIFTH` | Seven semitones up |

`OSC3 MODE` is applied after pitch and detune, so the layer keeps its
tuning offset.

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

### 5.10 What the revamp adds

The current oscillators are one shape each. The revamp gives each one a
reason to exist:

| Feature | What it adds | Cost gate |
| --- | --- | --- |
| Wavetable | 8 tables of 64 frames, one cycle each | One table read per voice, measured |
| Unison | 2 to 4 detuned copies per oscillator | 2x or 4x oscillator cost; shipping cap must fit |
| Sync | Oscillator 2 resets oscillator 1 | One phase compare per sample |
| FM | Ratio and depth on oscillator 2 | One multiply per sample |
| Drum model | Pitch and noise envelope for kick, snare and hat | One extra envelope per voice |
| Sample slice | Start, end, reverse and loop per note | No new memory; slice table in the pattern |
| Noise colour | Pink, white and metallic | One filter per voice |

`R13`, `M24`. Each row is measured with `make -C test bench_dsp` before it
lands. A feature that takes the shipping cap over budget is cut or made
a voice mode, not shipped on faith.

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

The screen follows the grammar in section 3.1.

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

### 6.4 What the revamp adds

The filter has four controls today. The target keeps those and adds the
parts that make a filter a performance tool:

| Feature | What it adds | Cost gate |
| --- | --- | --- |
| Drive | Saturation before the filter | One saturating multiply |
| Keytrack | Cutoff follows the note | One add per note |
| True models | Ladder, state variable and comb | Per model, measured |
| Envelope curve | Linear, exponential or snappy | Table lookup |
| Formant | Two band pass peaks for vowel tones | Two extra filters per voice |

`R14`, `M7`. The current filter models exist in the DSP but the interface
cannot select or hear all of them. The target makes the model a parameter,
not a compile time choice.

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

The screen follows the grammar in section 3.1.

---

### 7.4 What the revamp adds

| Feature | What it adds |
| --- | --- |
| Curve | Linear, exponential, log and snappy shapes |
| Velocity | Envelope depth follows velocity |
| Loop | The envelope repeats between two points |
| Delay | The envelope waits before it starts |
| Destination | The envelope can drive the matrix |

`R15`, `M7`. The DSP has the envelope code; the missing part is the screen
and the parameter storage. The target uses the same curve table as the
filter envelope so the two never disagree.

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

The modulation page follows section 3.4; the graph shows the eight matrix
routes.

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

The matrix editor follows section 3.4; each route is one row of cells.

A depth of 1023 is one full parameter range. A small depth is often more
musical: 100 to 300 for vibrato, 200 to 500 for filter movement.

The pitch envelope is not filled into the source array today, so `PITCH EG`
always reads zero. `M8`.

### 8.3 Performance controls

Hold `TOUCH_SCALE` in `PERFORM` to give knob 1 to the mod wheel and knob 2
to aftertouch. The screen shows:

The performance overlay uses the header and footer in section 3.1.

The touch strip is not connected today. The target uses X for mod depth
and Y for mod speed of the selected part. `M17`.

---

### 8.4 What the revamp adds

| Feature | What it adds |
| --- | --- |
| LFO 3 | A global LFO shared by all parts |
| Sync | Rate in note divisions, locked to tempo |
| Retrigger | Reset on note, on step or free running |
| Fade | Depth rises over time |
| Mod envelopes | Two one-shot modulators per part |
| Macros | Four performance knobs with eight destinations each |
| Destinations | Every parameter in the registry, not eight |
| Smoothing | A slew per route to stop zipper noise |

`R15`, `M8`, `M9`. The matrix editor is a screen with a source, a
destination, an amount and a sign. It uses the parameter registry, so a new
destination appears without a second table.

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

Only these six are offered as inserts; time based effects belong on the
master bus. A time-based insert value in an older file loads as bypass.
The three insert knobs are A, B and C; the table names what each one does
for the selected effect.

`IFX_ON` bypasses the insert. Hold `SHIFT` and turn `INSERT` to change the
mix. The part page 5 knobs 9 and 10 set the type and mix.

The insert effect page follows section 3.4; the graph shows the effect response.

### 9.2 Master effects

| Effect | A | B | C | Tempo sync |
| --- | --- | --- | --- | --- |
| `CHORUS` | Rate | Depth | Feedback | Yes |
| `FLANGER` | Rate | Depth | Feedback | Yes |
| `PHASER` | Rate | Depth | Feedback | Yes |
| `TREMOLO` | Rate | Depth | Shape | Yes |
| `DELAY` | Time | Feedback | Tone | Yes |
| `PINGPONG` | Time | Feedback | Width | Yes |
| `TAPE ECHO` | Time | Feedback | Wow | Yes |
| `PLATE` | Size | Damp | Predelay | No |
| `HALL` | Size | Damp | Predelay | No |
| `SPRING` | Size | Damp | Predelay | No |

The master effect has a mix, A, B and C. `MFX_SEND` cycles the type.
`SHIFT` + `MFX_SEND` toggles tempo sync. `MFX_HOLD` gives knobs 1 to 4 to
mix, A, B and C. The screen shows:

The master effect page follows section 3.4; the graph shows the effect response.

Every part has a master send. Knob 9 on the sampler page sets it from 0 to
100%. The part's dry signal stays at full; the send feeds the master effect,
and the master mix sets how much of the effect return you hear. The default
send is full, so a newly loaded part is heard by the master effect until you
turn it down.

The effect parameter labels match the DSP. With tempo sync on, A selects a
note division from 1/1 to 1/64, including triplets, for the chorus, flanger,
phaser, tremolo and delay effects. The delay time is clamped by the 0.5 s
delay buffer. Reverbs and the compressor do not follow tempo.

### 9.3 Effect workflows

**Wide pad.** Chorus, mix 30, rate 0.3 Hz, depth 600. Then Hall, mix 20,
size 700, damp 400.

**Dub delay.** Tape echo, time 375 ms (dotted eighth at 120 BPM), feedback
500, tone 300. Send only the lead part.

**Destroyed drum.** Bitcrush, bits 6, rate 300, level 700, mix 100.

### 9.5 What the revamp adds

| Feature | What it adds | Cost gate |
| --- | --- | --- |
| Per part sends | Delay and reverb sends on each part | One multiply per part |
| Tempo sync | Delay and LFO rates in note divisions | One table lookup |
| Chorus ensemble | Two modulated delays | Two delay lines |
| Phaser and flanger | Short modulated delays | Two delay lines |
| Comb resonator | Tuned delay with feedback | One delay line per part |
| True stereo | Separate left and right processing | Twice the delay memory |

`R16`, `M10`. The master bus stays the only place for time effects. Insert
effects stay the six shaping types, because a per part delay would not fit
the DSP budget at the shipping cap. The target fixes the effect labels and makes
every parameter visible before it adds a new model.

## 10. The sequencer

**WIRED**

Each part has its own step pattern. A pattern holds 16 parts, so one
pattern can drive 16 different rhythms at the same time. All parts share
the tempo, but each part can have its own length, direction and shuffle.

### 10.1 The step screen

Press `SEQUENCER`. The pads become steps 1 to 16 of the current page.

The step grid is in section 3.5.

| Field | Meaning |
| --- | --- |
| `SEQUENCE 1-16` | The visible page, steps 1 to 16 |
| `STEP 05` | The focused step |
| `NOTE C5` | Note for the focused step |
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

The step detail uses the grid in section 3.5; the lower rows become eight cells.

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
returns to the step screen. `EXIT` returns to the step screen. Knobs 1..8
edit the eight fields; knob value 0 is `OFF`, and knob values 1 to 255
cover C0 to G10. The detail and step grid show the focused step and its
lock count. `M2`.

### 10.3 Live record

1. Select the part.
2. Press `RECORD`. The status row shows `REC`.
3. Press `PLAY`.
4. Play the pads. Each press writes a note at the nearest step, with the
   pad's velocity.
5. Press `STOP` when done. The pattern keeps the last take.

A note starts at the step it lands on. The step cell, the inspector and the
dirty mark update as soon as the note lands. A held note does not set a tie
yet. To remove a wrong note, focus the step and press `PART_ERASE`. It
clears the note, its locks and its flags. `M1`.

In `KEYBOARD`, a pad while `PLAY` runs writes the nearest step. In
`SEQUENCER` with the transport stopped, a pad writes the focused step:
focus the step first, then press the pad with the note. The write keeps the
step's gate, probability, ratchet and locks. The pads give sixteen chromatic
notes; the step detail will widen the range (`M2`). `M1`.

### 10.4 Parameter locks

A lock stores one parameter value on one step. It is the main way to make
a pattern move without automation lanes.

1. In the sequencer, press a pad to focus the step.
2. Turn any knob. The value is written to that step, not to the part.
3. The display shows `LOCK` and the parameter name. The grid marks the
   step with a dot, and the inspector shows `LOCKS n`.
4. Press `PART_ERASE` to clear the step, including its locks.
5. `MFX_HOLD` copies the locks, `SHIFT` + `MFX_HOLD` pastes them.

A step holds up to 8 locks. The part sound returns to its own value on
the next step without a lock. The lock ring is shared by all parts today
and holds 64 entries, so a busy step can lose a lock. `M19`.

A focused step is the lock edit. The grid shows `LOCK EDIT` and a dot on
each step with locks; the knob overlay shows `LOCK <parameter>` while the
knob moves. `M2`.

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
`SHIFT` is held and a pad is pressed in `PERFORM`; release it to return to
the pattern. In `PERFORM` the same button arms the performance controls. One
button, one meaning per workspace. `M2`.

Negative micro timing is stored but the playhead clamps it to zero today,
so notes can only be late. `M19`.

### 10.6 Part length, direction and shuffle

`SHIFT` + `SEQUENCER` opens the setup page.

The setup page follows section 3.4; it has four rows and no graph.

| Field | Values | Meaning |
| --- | --- | --- |
| Length | 1 to 128 | Steps in this part before it repeats |
| Play | `FWD`, `REV`, `PING`, `RND` | Direction |
| Shuffle | 0 to 127 | Per part swing |

The part length follows the highest active step today. It can grow but
not shrink. `M19`.

The global swing is in the system menu. 0 is straight and 100 is maximum
swing. The current default of 50 delays every odd step by 25 percent of a
step, so a new pattern is already swung. The target default is 0. `M14`,
`M19`.

### 10.7 Transport details

- `PLAY` starts at step 1. `SHIFT` + `PLAY` starts at the current step.
- `STEP_JUMP` moves to the next bar at the next step boundary.
- `TAP` sets the tempo from four taps.
- The DSP owns the clock, so a tempo change lands on the next step, never
  in the middle of one.

---

### 10.8 What the revamp adds

| Feature | What it adds |
| --- | --- |
| Conditions | `1:2`, `1:4`, `FILL`, `NOT FILL`, `PREV` |
| Scales | 16 scales, root note, fold to scale |
| Arp | Up, down, up-down, random, 1 to 4 octaves |
| Chord | 8 chord shapes on one pad |
| Per step velocity | Velocity and gate on every step |
| MIDI tracks | Four tracks that send notes and CC to external gear |

`R18`, `M1`, `M2`, `M19`. The step grid draws a condition as a small mark,
and the detail screen shows the condition in words. A conditional step that
does not fire keeps its locks; it is skipped, not erased.

## 11. Patterns, songs and projects

**WIRED** for the pattern and song files; **TARGET** for projects.

A project is the container. It holds 250 patterns, 32 songs, 64 sample slots
and the system settings. A pattern is one section: 16 part sounds, their
steps, 8 scenes, the tempo and the swing. A song is a list of patterns.

### 11.1 The project

```
/EOS/PROJ/P01/
  PROJ.EOSP      project name, slot map, settings
  PAT_001.EOS    pattern 1
  SONG_01.EOS    song 1
  SMP_001.WAV    sample 1
```

The project is loaded at boot. `SYSTEM > PROJECT` has `LOAD`, `SAVE`,
`SAVE AS`, `NEW` and `RENAME`. A new card gets the factory project. `R21`.
A project load replaces the live set, so it asks first. A project save writes
only the changed files and keeps the old copy until the new one is closed and
checked. `R8`.

Today the card holds pattern files and one system file, with no project
container. `M12`, `M16`.

### 11.2 Pattern banks

The 250 slots are 16 banks of 16. Bank `A` slot `01` is pattern 1; bank `P`
has 10 slots. The header shows `A01` to `P10`.

Press `PATTERN_SET` to open the browser. The screen is in section 3.6.

| Control | Action |
| --- | --- |
| Pads 1 to 16 | Select a slot in the bank |
| `LEFT` / `RIGHT` | Previous or next bank |
| `BAR_1` to `BAR_4` | Bank group: A-D, E-H, I-L, M-P |
| `ENTER` | Load the selected slot |
| `SHIFT` + `ENTER` | Temporary save of the live pattern |
| `EXIT` | Close the browser |

The pad LEDs show the same state as the screen: red for occupied, blue for
selected, both for the current pattern, off for empty. The header carries a
`*` after the name when the live pattern has unsaved changes. `R5`, `M12`.

### 11.3 Load, save and recover

| Action | Control |
| --- | --- |
| Load the selected slot | `ENTER` |
| Save to the current slot | `WRITE` |
| Save as a new slot | `SHIFT` + `WRITE` |
| Temporary save | `SHIFT` + `ENTER` in the browser |
| Reload the temporary save | `SHIFT` + `EXIT` in the browser |
| Clear the selected slot | `PART_ERASE`, then `ENTER` |
| Rename the live pattern | `SHIFT` + `PART_ERASE` |
| Initialise the live pattern | `SHIFT` + `STOP`, then `ENTER` |
| Copy the live pattern | `MFX_HOLD` in the browser |
| Paste into the selected slot | `SHIFT` + `MFX_HOLD` |
| Run or stop the chain | `GATE_ARP` in the browser |
| Clear the chain | `SHIFT` + `GATE_ARP` |

A load asks when the live pattern is dirty. A save asks when the slot is
occupied. The dialog is in section 3.10. `ENTER` confirms and `EXIT` cancels.

The temporary save is the performance tool. It takes a snapshot without
touching the card. `SHIFT` + `EXIT` puts the snapshot back, so a wild edit or
a control all sweep can be undone. The snapshot is lost on power off. `R6`.

A rename empties the name first. The pads type up to fifteen characters,
`PART_ERASE` deletes the last one, the bars pick the character page, `ENTER`
keeps the new name and `EXIT` restores the old one. A full name refuses more
characters rather than cutting them.

A load parses into a scratch buffer and swaps only after the file, close and
CRC checks pass. A corrupt file leaves the live pattern intact and shows
`FILE CORRUPT`. The same rule covers a chain load at a bar boundary: the
chain stops and the current pattern keeps playing. `M12`, `M16`.

### 11.4 Songs

A song is an arrangement. It has 32 songs per project and up to 64 entries.
One entry is:

| Field | Range | Meaning |
| --- | --- | --- |
| Pattern | `A01` to `P10` | The pattern to play |
| Repeats | 1 to 64 | How many times the pattern plays |
| Transpose | -12 to +12 | Semitones for the whole entry |
| Scene | 1 to 8 | The mute, solo and trim at entry start |
| Length | 1 to 8 bars | Optional cut before the next entry |

The song screen is in section 3.7. `SHIFT` + `PATTERN_SET` opens the song
list. `ENTER` opens the selected song and `SHIFT` + `ENTER` creates a new
empty song. `WRITE` saves it, `SHIFT` + `WRITE` saves a copy, `PART_ERASE`
deletes it and `SHIFT` + `PART_ERASE` renames it.

In the song editor:

| Control | Action |
| --- | --- |
| Pads | Select an entry |
| `ENTER` | Open the pattern picker for the selected entry |
| `SHIFT` + `ENTER` | Insert a new entry after the selected one |
| `LEFT` / `RIGHT` | Move the entry focus |
| Knobs | Edit repeats, transpose, scene and length |
| `PART_ERASE` | Delete the entry |
| `PLAY` | Play from the selected entry |
| `SHIFT` + `PLAY` | Loop on or off |
| `STOP` | Stop and return to the first entry |
| `WRITE` | Save the song |

The pattern picker is the bank grid from section 3.6. It sets the pattern
of the selected entry; it does not load the pattern. `R7`.

A song plays through the entries and stops at the end unless loop is on. The
screen inverts the playing entry and shows `BAR 03/16` for the current
pattern. `R7`.

### 11.5 Chains are temporary songs

Hold `PATTERN_SET` and press pads in order to build a chain. Release the
button and the chain plays from the first entry. `SHIFT` + `PLAY` loops it.
`EXIT` ends the chain and returns to the live pattern. A chain is not saved;
use a song for that. This is the same split as the Elektron machines: chain
for the moment, song for the arrangement. `R7`, `M16`.

### 11.6 What a pattern owns

A pattern owns the part sounds, the steps, the 8 scenes, the tempo, the
swing and the sample slot numbers. It does not own the WAV files. A pattern
copied to another card needs the samples; `CARD > COLLECT` copies them. `M22`.

The chain belongs to the song, so loading the next pattern keeps the running
order. A song file (`.eossong`) writes its entries, bar counts, transpose and
scene and reads them back; the card path and the project that collects songs
are host-tested, with no card or LCD. The target stores the chain with the
song, not with the pattern. `M16`, `R8`.

### 11.7 Format versions

Every pattern, song and project file starts with a magic word, a version and
a CRC. The loader accepts the current version and one older version. An older
file is migrated and saved back only after a successful load. A newer file is
refused with `FILE VERSION`; the live set stays loaded.

A change to a shared struct in `eos_proto.h` or `eos_pattern.h` bumps the
shared ABI version and is checked on both processors. A change to the pattern
payload bumps the pattern version. The migration test loads a fixture of every
supported version and checks the decoded values. `R19`.

## 12. Scenes

**WIRED**

A scene is a snapshot of the 16 part mutes, solos and trims, plus a name.
There are 8 scenes per pattern. Switching a scene fades the part gains
over one beat, so a mute is a performance move, not a click.

### 12.1 Mute and solo

Press `PART_MUTE`. The overlay opens.

The scene screen uses the home grid in section 3.3; the pad LEDs show the mutes.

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
| `EXIT` | Back to the workspace underneath |

A muted part is dark. A soloed part is blue. The scene name is on row 1.

The scene fade is four steps. The selected part's `LEVEL` knob sets its
trim while the mute layer is armed. The scene count is 8.

### 12.2 Scene copy and clear

`ENTER` copies the whole scene: mutes, solos, trims and name. `SHIFT` +
`ENTER` pastes it onto the selected scene. `PART_ERASE` clears the scene
to every part audible at unity trim.

A paste replaces the target scene, so it asks first if the target is not
empty. `M13`.

---

## 13. Samples

**WIRED** for import; **TARGET** for the manager.

The sample memory holds 64 slots and 15 MiB of PCM. A sample is a 16 bit
PCM WAV, mono or stereo. The card holds the WAV files; the memory holds the
PCM for playback.

### 13.1 The sample manager

Select the part, then hold `SHIFT` and press `KEYBOARD`. The manager opens
on the list. The screen is in section 3.8.

| Control | Action |
| --- | --- |
| Pads | Select a slot |
| `LEFT` / `RIGHT` | Previous or next page of 16 |
| `BAR_1` to `BAR_4` | Select page 1 to 4 |
| `ENTER` | Open the sample detail |
| `SHIFT` + `ENTER` | Assign the slot to the selected part |
| `WRITE` | Import a WAV into this slot |
| `EXIT` | Back |

A slot is empty or loaded. The pad LED is red when the slot is used and blue
when it is selected. The list shows 64 slots on four pages of 16. Delete,
rename and a memory bar are not implemented yet. `R9`, `M11`.

### 13.2 The waveform

`ENTER` opens the sample detail. The whole sample is drawn once as a min/max
waveform. Start and end trim the playback range; loop selects the loop mode.

| Knob | Parameter | Notes |
| --- | --- | --- |
| 1 | Start | Part playback start, 0 to 1023 |
| 2 | End | Part playback end, 0 to 1023 |
| 3 | Loop | `OFF`, `FWD`, `PING`, `REV` |
| 4 | Tune | Bipolar, centre is 1x |
| 5 | Root note | The note that plays at 1x |

| Control | Action |
| --- | --- |
| `ENTER` | Audition the sample while held |
| `SHIFT` + `ENTER` | Assign the selected slot to the current part |
| `EXIT` | Back to the list |

A slot opened from the list is a preview. Its trim knobs ask for assignment
instead of changing another part's sampler settings. The detail shows the
sample channels, root and rate below the waveform. Zoom, marker snapping,
normalise, trim and fades are not implemented yet. `R9`, `M19`.

### 13.3 Import

1. Select an empty slot.
2. Press `WRITE`. The file browser opens at `/EOS/SAMPLES`.
3. Select a `.WAV` file.
4. The manager checks the file: 16 bit PCM, 1 or 2 channels, at most
   1,048,576 frames.
5. The manager shows a preview waveform and the memory it needs.
6. `ENTER` imports. `EXIT` cancels.

A name that is already in the project gets a suffix, so an import never
overwrites a sample by accident. The import writes to a temporary file and
renames it after the check. `R9`, `M11`.

Errors are dialogs:

| Error | Message |
| --- | --- |
| File missing | `NO FILE` |
| Not a WAV | `NOT A WAV` |
| Wrong format | `NEED 16 BIT PCM` |
| Too long | `SAMPLE TOO LONG` |
| Arena full | `NO SAMPLE MEMORY` |
| CRC bad | `FILE CORRUPT` |

### 13.4 Limits

The arena is 15 MiB. A 48 kHz mono sample of 1,048,576 frames takes 2 MiB,
which is 21.8 seconds. Stereo takes twice the space. The manager shows used
and free memory on the list screen. The whole arena holds 2 minutes 44
seconds of mono 48 kHz audio, or 1 minute 22 seconds stereo, and 7 samples
at the 2 MiB maximum. The 64 slots are available when the samples are
shorter.

Decimal MB is a display convention. `M11`.

### 13.5 Collect and missing samples

A pattern stores sample slot numbers, not the samples. `CARD > COLLECT`
copies every WAV used by the project into the project folder and rewrites
the slot table. `CARD > VERIFY` lists missing files.

If a WAV is missing at boot, the part is silent and the manager marks the
slot `MISSING`. A pattern copied to another card must bring its WAVs. `M11`,
`M22`, `R9`.

### 13.6 What the revamp adds

Waveform editing, zero crossing snap, preview, collect and a real file
browser are in `R9`. Streaming long samples from the card is ordered list
item 9.

## 14. System, MIDI and USB

**TARGET**

### 14.1 Utility pages

Hold `SHIFT` and press `MASTER_FX`. The first page is `GLOBAL`; `LEFT` and
`RIGHT` move between pages. The screens are in section 3.9.

| Page | Contents |
| --- | --- |
| `GLOBAL` | Tempo, swing, metronome, velocity curve, scene fade, contrast, master tune |
| `MIDI` | Part channels, global channel, clock, transport, CC map, NRPN, learn, program change |
| `USB` | MIDI or mass storage mode |
| `CARD` | Free space, collect, verify, format, speed test |
| `INFO` | Firmware, DSP load, CPU load, memory, self test |
| `PROJECT` | Load, save and collect; the page shows the project name, tempo, key and contents |

`KNOB_1` to `KNOB_11` edit the visible rows. `ENTER` opens a row or starts
an action. `SHIFT` + `ENTER` resets the focused row. `WRITE` saves the
system settings. `EXIT` returns to `PERFORM`. `R12`, `M15`.

### 14.2 MIDI

Each part has its own channel, 1 to 16. The global channel carries the
transport, program change and the CC map. The default is part number, so
part 1 is channel 1.

| Message | Behaviour |
| --- | --- |
| Note on and off | Plays the part on that channel, velocity 1 to 127 |
| Clock | Follows the selected clock source |
| Start, stop, continue | Starts, stops and resumes the transport |
| Program change | Loads a pattern slot |
| Control change | The CC map below |
| NRPN | Every parameter on the channel's part |
| Channel aftertouch | Aftertouch amount |
| Pitch bend | ±2 semitones, range 1 to 24 |

Clock is `INT`, `MIDI` or `USB`. Transport is `INT`, `MIDI`, `USB` or
`OFF`. On the `SYSTEM > MIDI` page, `ENTER` switches `CLOCK INT` and
`CLOCK MIDI`, and `WRITE` switches `SEND OFF` and `SEND ON`. With the
internal source and send on, the instrument sends start, 24 clock ticks per
beat and stop to the MIDI output. An external clock does not echo back out.
Program change uses bank select: `CC0` = bank 0 to 15 (A to P), `PC` = slot
1 to 16. Pattern 250 is bank 15, program 10. `R11`, `M15`.

### 14.3 The default CC map

The map is a project setting. These are the factory assignments; every one
can be relearned.

| CC | Parameter |
| --- | --- |
| 7 | Part level |
| 10 | Part pan |
| 71 | Filter resonance |
| 72 | Amp release |
| 73 | Amp attack |
| 74 | Filter cutoff |
| 75 | Amp decay |
| 76 | LFO rate |
| 77 | LFO depth |
| 78 | Filter envelope amount |
| 79 | Mod matrix depth |

CC 79 names a modulation slot depth, which is not a part parameter. The part
registry has no record for it, so the generated part map ends at CC 78.

The map is per part, so the same CC on channel 3 edits part 3. A CC that is
not in the map is ignored, not echoed. `R11`.

### 14.4 NRPN

Every parameter has an NRPN address. The part comes from the channel.

| Field | Value |
| --- | --- |
| NRPN MSB | Page 0 to 15 |
| NRPN LSB | Parameter index 0 to 15 on that page |
| Data entry MSB | Value bits 7 to 13 |
| Data entry LSB | Value bits 0 to 6 |

This gives 256 addresses per part. The registry is capped at 16 pages of 16
parameters; a page that overflows gets another page, and the registry test
fails if it needs a seventeenth. A parameter that needs more resolution uses
the 14 bit value. An NRPN for a parameter that does not exist is ignored.
`R10`, `R11`.

### 14.5 MIDI learn

1. Open `SYSTEM > MIDI` and press `ENTER` on `LEARN`.
2. The parameter picker opens. Choose a page with `LEFT` / `RIGHT`.
3. Choose the parameter with a knob and press `ENTER`.
4. Send a CC from the controller.
5. The screen shows `CC 74 > CUTOFF` and leaves learn mode.

A CC that is already mapped asks before it moves. `SHIFT` + `ENTER` on a
parameter clears its mapping. The map is saved with the project, so two
projects can have different maps. `R11`.

### 14.6 The parameter model

Every parameter has one record:

| Field | Example |
| --- | --- |
| ID | `FILTER_CUTOFF` |
| Short name | `CUTOFF` |
| Long name | `Filter cutoff` |
| Range | 0 to 1023 |
| Default | 640 |
| Curve | Exponential |
| Unit | `Hz` |
| Page and index | `FILTER`, 0 |
| CC and NRPN | 74, MSB 1 LSB 0 |
| Flags | Lockable, mod destination, per part |

The pages are generated from these records, so a new parameter appears on
the screen, in the lock editor and in MIDI at the same time. The value is
stored as an integer; the display converts it to Hz, ms, semitones or percent.

`SHIFT` + `ENTER` resets the focused parameter to its default. Hold `SHIFT`
and turn a knob on the performance screen to change that parameter on all 16
parts. The header shows `CTRL ALL` while it is active. `R10`.

### 14.7 USB

USB has two modes and only one can be active.

**MIDI mode.** The ElectribeOS appears as a MIDI device. Notes, clock, CC,
NRPN and program change work as above. The card is not visible to the host.

**MSC mode.** The card appears as a disk. The firmware unmounts FatFS before
the host mounts it. The screen shows `CARD OWNED BY HOST` and `EXIT TO
UNMOUNT`. While the card is owned by the host, the instrument cannot save or
load. Pulling the cable while the host is writing can corrupt the card; the
screen warns for three seconds before it switches. `M15`.

### 14.8 Card and self test

`CARD` shows free and total space, the project size and the card speed. `COLLECT`
copies the used WAVs into the project. `VERIFY` reads every file and lists a
bad one by name. `FORMAT` needs three confirmations and the word `FORMAT`
shown on the screen; it erases the card. `INFO` shows the firmware version,
DSP load, CPU load, heap and sample memory.

`SELF TEST` checks the display, the 16 pads, the 11 knobs, the 5 encoders,
the 4 bar LEDs and the audio output. It reports one line per test and never
starts the sequencer. `R12`.

## 15. Saving, loading and recovery

**BUILT** for patterns; **TARGET** for songs and projects.

### 15.1 The save transaction

A save writes to the project folder. It is one transaction:

1. Write `PAT_001.TMP`.
2. Close it and check the write.
3. Rename the old file to `PAT_001.BAK`.
4. Rename the temporary over the real name.
5. Remove the backup.

Songs use `SONG_01.TMP` and the project uses `PROJ.TMP`. Every point in the
sequence leaves either the old file, the new file or a backup. The card must
support rename. A full card fails before step 3, so the old file stays.
`M12`, `R19`.

### 15.2 Boot recovery

At mount, the firmware scans the project folder. It closes the directory,
then repairs:

| Found | Action |
| --- | --- |
| A backup with no real file | Restore the backup |
| A backup with a real file | Remove the stale backup |
| A temporary with no real file | Remove the temporary |
| A temporary with a real file | Remove the temporary |

The screen shows `RECOVERED`, the slot and `CHECK THE PATTERN`. It does not
silently replace a file. `R19`.

A file that fails the header, version or CRC check is not loaded. The live
pattern stays unchanged.

### 15.3 Errors

Every error is a dialog, not a serial line. The dialog is in section 3.10.

| Error | Cause | What to do |
| --- | --- | --- |
| `NO CARD` | No card in the slot | Fit a FAT32 card |
| `CARD NOT FAT` | The card has no FAT volume | Copy your files off, format it as FAT32 on a computer, then retry. Formatting erases the card |
| `CARD ERROR` | The card did not mount, or recovery failed | Reinsert or replace the card |
| `CARD FULL` | No space for the temporary | Delete a pattern or sample |
| `WRITE ERROR` | Card removed or bad block | Reinsert, retry |
| `BAD FILE` | Wrong magic, version, CRC or a rejected field | Keep the old pattern |
| `NO FILE` | Slot is empty | Choose another slot |
| `NO SAMPLE MEMORY` | Arena is full | Delete a sample |
| `PROJECT MISSING` | The boot project is absent | Load another or make a new one |

A failed save keeps the old file; a write failure says `SLOT UNCHANGED`. A
failed load keeps the live pattern; a bad file says `KEPT PATTERN`. `M3`,
`M12`.

### 15.4 What a pattern contains

A pattern contains the 16 part sounds, the steps, the 8 scenes, the tempo,
the swing and the pattern name. It does not contain the samples, the songs,
the MIDI map or the system settings. The project contains all of those.

A pattern copied to another card without its WAVs plays silence on the
sample parts. `COLLECT` fixes that; `M22`, `R8`.

### 15.5 Project backup

`SYSTEM > PROJECT > BACKUP` copies the project folder to
`/EOS/BACKUP/P01`. A backup is a normal project; it can be loaded, copied to
another card or restored. `RESTORE` asks twice and keeps the current project
as `P01.OLD` until the next save. `R19`.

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

### 16.5 Build a song

1. Press `SHIFT` + `PATTERN_SET` to open the song list.
2. Press `SHIFT` + `ENTER` to make a new song.
3. Press `ENTER` on the first entry. Pick `A01` in the pattern grid. Set 4
   repeats and scene 1.
4. Press `SHIFT` + `ENTER` to insert the next entry. Pick `A05`; set 2
   repeats and scene 2.
5. Insert `B02`; set 8 repeats and scene 1.
6. Press `PLAY` to hear it from the selected entry.
7. Press `WRITE` to save.
8. For a one-off chain, hold `PATTERN_SET` and press the pattern pads in
   order. The chain is temporary and is not saved. `M16`, `R7`.

### 16.6 Import a sample and play it

1. Hold `SHIFT` and press `KEYBOARD` to open the sample manager.
2. Select an empty slot.
3. Press `WRITE`. The file browser opens at `/EOS/SAMPLES`.
4. Open the slot. Set root note, start, end and loop.
5. Assign the slot to a part.
6. On the part, set OSC1 type to `SAMPLE`.
7. Press `KEYBOARD` and play the pads.
8. Save the pattern. The WAV stays on the card; the pattern keeps the
   slot number. `M11`.

### 16.7 Move a project to another card

1. Save the pattern.
2. Open `SYSTEM > CARD` and run `COLLECT`. It copies every used WAV into
   the project folder.
3. Copy the project folder to the other card.
4. Boot and load the project. The samples are found by name.

The collect command is target work. `M22`, `R8`, `R9`.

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
| `PART_MUTE` | `SCENE` overlay |
| `ENTER` | `SOUND` workspace |
| `MFX_HOLD` | Copy part |
| `SHIFT` + `MFX_HOLD` | Paste part |
| `SHIFT` + knob | Control all: edit the same parameter on 16 parts |
| `SHIFT` + `MASTER_FX` | `SYSTEM` overlay |
| `SHIFT` + `PATTERN_SET` | `LIBRARY` songs |
| `PART_ERASE` | Clear part, then confirm |
| `SHIFT` + `PART_ERASE` | Initialise part, then confirm |
| `SHIFT` + `PART_PREV` | Rename part |
| `KEYBOARD` | Keyboard pad mode |
| `SEQUENCER` | `SEQUENCE` workspace |
| `PATTERN_SET` | `LIBRARY` patterns |
| `MASTER_FX` | Master FX screen |
| `MFX_SEND` | Cycle master FX |
| `MFX_HOLD` | Master FX knobs |
| `TOUCH_SCALE` | Performance controls |
| Touch strip | Mod depth and speed `M17` |

### 17.2 SOUND

| Control | Action |
| --- | --- |
| Pads | Play the part from C4 |
| Knobs | Current page parameters |
| `TRIGGER` | Next page |
| `SHIFT` + `TRIGGER` | Previous page |
| `AMP_EG` | Envelopes or back to sound |
| `SHIFT` + `AMP_EG` | Pitch envelope |
| `MFX_HOLD` | Copy part |
| `SHIFT` + `MFX_HOLD` | Paste part |
| `SHIFT` + knob | Control all: edit the same parameter on 16 parts |
| `SHIFT` + `MASTER_FX` | `SYSTEM` overlay |
| `SHIFT` + `PATTERN_SET` | `LIBRARY` songs |
| `PART_ERASE` | Reset the touched parameter |
| `SHIFT` + `PART_ERASE` | Initialise part |
| `EXIT` | Back to `PERFORM` |

### 17.3 SEQUENCE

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

### 17.4 LIBRARY: patterns and songs

| Control | Action |
| --- | --- |
| Pads | Select a pattern or a song entry |
| `LEFT` / `RIGHT` | Previous or next bank |
| `BAR_1` to `BAR_4` | Bank group A-D, E-H, I-L, M-P |
| `ENTER` | Load the pattern, or open the song |
| `WRITE` | Save the pattern or song |
| `SHIFT` + `WRITE` | Save as |
| `SHIFT` + `ENTER` | Temporary save; insert a song entry; new song in the song list |
| `SHIFT` + `EXIT` | Reload the temporary save |
| `PART_ERASE` | Clear the slot or delete the entry, then confirm |
| `SHIFT` + `PART_ERASE` | Rename the pattern or song |
| `MFX_HOLD` | Copy the pattern |
| `SHIFT` + `MFX_HOLD` | Paste the pattern |
| `GATE_ARP` | Run or stop the chain |
| `SHIFT` + `GATE_ARP` | Clear the chain |
| `SHIFT` + `STOP` | New pattern, then confirm |
| Hold `PATTERN_SET` + pads | Build a temporary chain |
| `SHIFT` + `PATTERN_SET` | `LIBRARY` songs |
| `EXIT` | Back |

### 17.5 LIBRARY: samples

| Control | Action |
| --- | --- |
| Pads | Select slot |
| `LEFT` / `RIGHT` | Page of 16 |
| `BAR_1` to `BAR_4` | Select page 1 to 4 |
| `ENTER` | Open the sample detail |
| `SHIFT` + `ENTER` | Assign the slot to the part |
| `WRITE` | Import a WAV |
| Knobs 1 to 5 | Start, end, loop, tune, root |
| `EXIT` | Back |

### 17.6 SCENE overlay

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

### 17.7 SYSTEM overlay and DIALOG

| Control | Action |
| --- | --- |
| Knobs | Edit the row under the display cursor |
| `RIGHT` / `LEFT` | Next or previous page |
| `ENTER` | Open a row, confirm or start an action |
| `SHIFT` + `ENTER` | Reset the focused row |
| `WRITE` | Save the settings |
| `EXIT` | Cancel or back |
| Any other button | Ignored while a dialog is open |

---

## 18. Status and gaps

### 18.1 What exists today

| Area | Status |
| --- | --- |
| DSP engine, 16 parts, 32 slots; about 14 in budget | `BUILT-HOST` |
| Pattern format, CRC, atomic save | `BUILT-HOST` |
| Sequencer timing, playhead | `BUILT-HOST` |
| Scene model, copy, name | `BUILT-HOST` |
| Sample arena, bank and WAV import model | `BUILT-HOST` |
| Sample import route, one hidden path | `WIRED` |
| Panel state machine | `BUILT-HOST` |
| Display shell and ten screen kinds | `BUILT-HOST` |
| Display live data wiring | `WIRED` |
| Part editor | `WIRED` |
| Note entry and record | `BUILT-HOST` |
| Sample manager | `WIRED`; list, waveform, start/end/loop/tune/root edit, import, assign, detail and audition |
| MIDI and USB | `BUILT-HOST` for the transport-free CC/NRPN input router and the clock source and send page; `SPEC` for USB and the target MIDI port |
| System menu | `SPEC`; the PROJECT and MIDI pages are `BUILT-HOST` |
| Songs and projects | `BUILT-HOST`; the song and project models, files and panel routes are host-tested, no card or LCD |
| Parameter registry and MIDI map | `BUILT-HOST`; the registry, the map data and the transport-free input router are host-tested; USB and the target MIDI task are not started |
| Graphics UI toolkit | `WIRED` |
| Hardware boot | `BLOCKED` |

The status words are defined in [`docs/README.md`](docs/README.md). The
evidence for each row is in [`docs/STATUS.md`](docs/STATUS.md).

### 18.2 The historical gap register

These IDs are kept for traceability with `TODO.md`. They are not the current
order or status. Check [`docs/STATUS.md`](docs/STATUS.md) before treating one
as open.

| ID | Gap |
| --- | --- |
| `M1` | Live record and step note entry (`BUILT-HOST`) |
| `M2` | Step detail, focus and lock feedback (`BUILT-HOST`) |
| `M3` | Screen framework: status row, overlays, dialogs (`WIRED`) |
| `M4` | Part editor entry, page map and labels |
| `M5` | Encoder roles and encoder LEDs |
| `M6` | Oscillator controls and models |
| `M7` | Filter models, drive and keytrack |
| `M8` | LFO type, depth, sync and retrigger |
| `M9` | Matrix editor and the missing destinations |
| `M10` | Effect split, labels and parameters |
| `M11` | Sample manager and sample limits |
| `M12` | Pattern browser and storage commands |
| `M13` | Scene solo, trim and fade; the scene count is 8 |
| `M14` | Tempo, swing, metronome and count in |
| `M15` | MIDI clock, channels, USB and settings |
| `M16` | Chain ownership and dirty handling |
| `M17` | Touch strip, velocity and performance controls |
| `M18` | Voice and audio correctness |
| `M19` | Sequencer data limits |
| `M20` | Dead code and file splits |
| `M21` | Undo, dirty indicator and auto save |
| `M22` | Self contained pattern and sample export |
| `M23` | Host tests for remaining screen workflows |
| `M24` | Unison, supersaw and drum models |

### 18.3 The revamp register

The M and R registers in `TODO.md` are historical defect and product notes.
They are not the order of work. The current order and release gates are in
[`docs/ROADMAP.md`](docs/ROADMAP.md); active claims are in
[`docs/TASKS.md`](docs/TASKS.md). This manual keeps the IDs so old notes stay
traceable, not to create a second roadmap.

### 18.4 The first fix order

The order is [`docs/ROADMAP.md`](docs/ROADMAP.md), not this manual. In
summary, the current order is: make the docs and status truthful; boot the
kernel and DSP; make the screen and the four workspaces playable; then add
the library, projects, MIDI and hardening. The old `R`/`M` order above is
historical.

### 18.5 What is not verified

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
| Pattern | 16 parts, their steps, 8 scenes, tempo and swing |
| Song | An arrangement of patterns with repeats and scenes |
| Project | The 250 patterns, 32 songs, samples and settings |
| Scene | A mute, solo and trim snapshot |
| Step | One 16th note position in a part |
| Lock | A parameter value stored on one step |
| Fill | A step that plays only when fill is armed |
| Slide | A step that glides into the next |
| Tie | A step that holds into the next |
| Ratchet | A step that retriggers up to four times |
| Micro | A step played early or late |
| Chain | A temporary song, not saved |
| Arena | The 15 MiB sample memory |
| Insert | The per part effect |
| Master effect | The effect on the summed bus |
| DSP | The Blackfin that runs the voices and owns the clock |
| ARM | The processor that runs the panel, card and screen |

---

End of manual.
