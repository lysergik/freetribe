# UI and interaction design

Status: `SPEC` for the target; the frame contract is `BUILT-HOST` and the
existing shell is `WIRED`
Owner: UI workstream
Last reviewed: 2026-12-11

This document is the design contract for the screen and the controls. It is
deliberately opinionated. `usermanual.md` is the player-facing manual;
`ELECTRIBEOS-CONTROLS.md` is the physical control map. When this document and
those disagree about interaction, this document wins.

## The problem with the current interface

The code can draw a shell. Ten screen kinds exist; the pattern browser,
system, song, sample and boot screens use live state or explicit unknown
values, and save, load, sample and tap results are on the panel. The sample
list and detail have panel routes, a real waveform and start/end/loop/tune/root
editing.

The target is not “more screens”. It is fewer workspaces, each with a strong
visual, a persistent focus and a control rail that tells the player what the
knobs will do before they touch them.

## Design brief

The display is 128 by 64 pixels, monochrome. The font is 3 by 5 pixels, so
the screen is 32 columns by 10 rows at 1x, or 18 by 6 at 2x. The panel has 11
knobs, 5 encoders, 16 pads, 4 bars and a fixed set of buttons. There is no
touch screen and no colour.

The interface must work while the sequencer is running. It must never require
the player to stop the transport to see what is happening.

## Principles

### 1. The screen shows the instrument, not a menu

Each workspace has one mandatory visual:

- PERFORM: the 4 by 4 part grid with level meters.
- SEQUENCE: the step grid with a moving playhead.
- SOUND: the parameter page with a graph of the sound.
- LIBRARY: the pattern/sample/song list with a detail preview.

If a screen contains only text labels, it is not finished.

### 2. Persistent context

The first two rows never disappear:

```
S1 P01 120 PLAY B1 *
PERFORM  KICK
```

The status row says scene, part, tempo, transport and step page. The title row
says the workspace and the focused object. A dirty pattern adds `*`. The
player can look up at any time and know where they are.

### 3. One focus, one edit

Exactly one object is focused: a part, a step, a slot, a sample or a setting.
The focus is inverted. The knobs edit the focused object. `ENTER` opens the
focused object; `EXIT` backs out one level.

There is no second cursor and no hidden “last touched” target.

### 4. The knob rail is the contract

The bottom row of the screen is a rail of 11 two-character labels, one per
physical knob:

```
LV PA PI RS EG MD AT IF DE OS MS
```

The selected label is inverted. Turning a knob updates its label and shows a
value overlay with the full name, value, bar and range for 1.5 seconds.

On PERFORM, the first eight labels are the selected part's current page and
the last three are fixed performance controls: shape, insert mix and master
volume. On SOUND, all eleven labels belong to the current part page. The
player never has to guess which parameter a knob will move.

### 5. Visual language is monochrome geometry

Use shape, inversion, repetition and movement:

| Element | Use |
| --- | --- |
| Inverted cell | Selection, playhead, dialog title |
| Bar or meter | Level, send, memory, velocity |
| Dotted grid | Empty steps, inactive parts |
| Waveform | Sample start/end/loop |
| Envelope curve | Amp, filter and pitch envelope |
| Page dots | `*` current page, `.` other pages |
| Blink | Transport position or record arm, never both |

No information is carried by colour alone. The LEDs mirror the screen; they do
not replace it.

### 6. No dead ends

`EXIT` always backs out one level:

- dialog → workspace
- detail inspector → grid
- workspace → PERFORM
- PERFORM → PERFORM (no-op)

A modal dialog is the only thing that blocks other controls, and it always has
a visible `ENTER` and `EXIT`.

### 7. Performance never waits for the screen

The UI task may redraw, but the audio render path never waits for a frame.
The UI must not allocate, block the DSP task or read the SD card while the
transport is running. A slow card or a missing sample becomes a visible
message, not a stalled instrument.

## Workspaces, not layers

The old model has nine layers (`PERFORM`, `PART`, `SEQ`, `PATTERN`, `SCENE`,
`SAMPLE`, `SYSTEM`, `DIALOG`, plus pad modes). That is too many states to
teach and too many places for an agent to add a special case.

The target has four workspaces and two transient overlays:

| Workspace | Enter | Body | Pads mean |
| --- | --- | --- | --- |
| `PERFORM` | boot, `EXIT` from anywhere | 4 by 4 part grid with meters | select part; `KEYBOARD` turns them into a keyboard |
| `SEQUENCE` | `SEQUENCER` | 16-step grid and inspector | toggle or focus steps |
| `SOUND` | `ENTER` on a part, `KEYBOARD` from PERFORM | 8 parameter cells and a graph | play the part chromatically |
| `LIBRARY` | `PATTERN_SET`, `SHIFT` + `KEYBOARD`, `SHIFT` + `PATTERN_SET` | pattern/sample/song list and preview | select a slot or entry |

Transient overlays:

- `SCENE` overlay: `PART_MUTE`; pads mute, `SHIFT` + pad solos, bars select
  scenes 1..8. `EXIT` returns to the workspace underneath.
- `SYSTEM` overlay: `SHIFT` + `MASTER_FX`; utility pages, dialogs, card and
  MIDI settings. `EXIT` returns.

`DIALOG` is not a workspace. It is a modal overlay on top of the current one.
At most two dialogs stack; a third request is refused with a toast, not a
silent drop.

### Transition table

| Input | From | To | Notes |
| --- | --- | --- | --- |
| `SEQUENCER` | any | `SEQUENCE` | Press again returns to `PERFORM`. |
| `ENTER` on a part | `PERFORM` | `SOUND` | The focused part is kept. |
| `KEYBOARD` | `PERFORM` | `SOUND` with pads as keys | Same part; pads play chromatically. |
| `PATTERN_SET` | any | `LIBRARY/PATTERNS` | Press again returns. |
| `SHIFT` + `KEYBOARD` | any | `LIBRARY/SAMPLES` | |
| `SHIFT` + `PATTERN_SET` | any | `LIBRARY/SONGS` | |
| `PART_MUTE` | any | `SCENE` overlay | Pads become mute/solo. |
| `SHIFT` + `MASTER_FX` | any | `SYSTEM` overlay | |
| `EXIT` | overlay | underlying workspace | |
| `EXIT` | `SOUND`/`SEQUENCE`/`LIBRARY` | `PERFORM` | |
| `ENTER` | focused step | inline step detail | Not a new workspace. |

This table is the mode contract. A new screen is not a new workspace unless it
appears here.

## Screen anatomy

Every workspace uses the same ten rows:

```
row 1   status: S1 P01 120 PLAY B1 *
row 2   title:  workspace and focused object
rows 3-8 body:   the mandatory visual and its inspector
row 9   knob rail: 11 two-character labels
row 10  footer:   two or three actions, in priority order
```

The five bands and the 11-label rail are host-tested in `test_screen.c`, and
every screen keeps a 128 by 64 reference hash.

The footer is not a menu. It names the controls that are live now, for
example `PAD PART  TRIG PAGE  ENTER SOUND`. A control that is not named is
still handled by its physical label; the footer is guidance, not a gate.

### Value overlay

A knob turn replaces rows 3 to 8 for 1.5 seconds:

```
S1 P01 120 PLAY B1
P2 OSC1 SHAPE
511
####......
RANGE 0-1023
SHIFT FINE
```

The overlay names the parameter, the page, the raw value, a ten-cell bar and
the range. The knob rail stays visible so the player can see which knob moved.

### Dialog

A destructive action uses a modal box. The title is inverted and the body
uses at most three rows:

```
! OVERWRITE PATTERN
SLOT A05 HOLDS KICK LOOP
ENTER YES      EXIT NO
```

No other control is live while the dialog is open. A dialog never appears
without a way to say no.

## Workspace: PERFORM

Purpose: play the pattern, choose a part, mute and solo, move a scene.

```
S1 P01 120 PLAY B1 *
PERFORM  KICK
01KIK 02SNR 03HAT 04CLP
05BAS 06LED 07PAD 08KEY
09RID 10TOM 11FX  12VOX
13PRC 14STB 15NOI 16MID
KICK  LVL 82  CUT 640  PAN C
LV PA PI RS EG MD AT IF DE OS MS
PAD PART  TRIG PAGE  ENTER SOUND
```

The 4 by 4 grid is the primary visual. Each cell shows the part number, a
three-character name and a four-pixel level meter. The selected cell is
inverted. A muted part is dashed. A soloed part carries `S`. A playing part
shows a blinking dot. The grid is always live, even while another workspace
is open; returning to PERFORM shows the current state, not a stale copy. The
inspector row under the grid names the selected part and its level, cutoff
and pan.

The first eight knobs edit the selected part's current page. The last three
are fixed: shape, insert mix and master volume. `TRIGGER` changes the page.
`AMP_EG` jumps to the envelope page. The encoders are section jumps:
`OSC`, `FILTER`, `MOD`, `INSERT`; `MAIN` is master volume.

`KEYBOARD` does not open a separate screen. It changes the pad mode to a
chromatic keyboard and keeps the same part and the same knob rail. The title
becomes `PERFORM  KICK  KEYBOARD` and the body shows the current octave and
the last note.

## Workspace: SEQUENCE

Purpose: see the rhythm, move the playhead, edit a step.

```
S1 P01 120 PLAY B1
SEQUENCE KICK 1-16
01# 02. 03# 04. 05# 06. 07# 08.
09# 10. 11# 12. 13# 14. 15# 16.
STEP 05  C5  VEL100 GATE40
PROB100 RAT1 MICRO0 LOCKS2
FILL . SLIDE . TIE .
LV PA PI RS EG MD AT IF DE OS MS
PAD STEP  BAR PAGE  ENTER DETAIL
```

The grid is always two rows of eight. `#` is an active step, `.` is empty,
`F` is fill, `S` is slide, `T` is tie. The playhead is an inverted cell with a
moving marker; the focused step is ringed. The bar buttons select pages 1 to
8; `SHIFT` + bar selects 5 to 8. The lower rows are an inspector for the
focused step, not a separate detail screen.

`ENTER` on a focused step opens the inline detail: the inspector becomes
eight editable fields, the pads become a keyboard, and the knob rail labels
become `NO VE GA PR RA MI TI FI` plus the three fixed controls. `ENTER` or
`EXIT` returns to the grid.

Live record uses the same screen. `RECORD` arms, `PLAY` starts, pads write the
nearest step with their velocity. A recorded note is visible immediately: the
step cell changes, the inspector updates, the dirty mark appears.

Parameter locks are shown on the grid as a small dot in the step cell and in
the inspector as `LOCKS n`. Turning a knob with a focused step writes a lock
and shows `LOCK` in the title; it does not silently change the part.

## Workspace: SOUND

Purpose: shape the selected part with a visible graph.

```
S1 P01 120 PLAY B1
SOUND KICK  FILTER 1/2
CUT RES DRV KEY ENV ATK DEC SUS
640 220 0   0   600 1ms 400 0
   /----\____
  /          \____
 /                \____
LV PA PI RS EG MD AT IF DE OS MS
TRIG PAGE  ENC SECTION  EXIT BACK
```

The body has two rows of eight parameter cells and four rows of graph. The
cell under the last moved knob is inverted. The graph is not decoration: it
follows the part, so the filter page shows the cutoff knee and the resonance
peak, the envelope page the amp attack, decay and sustain, the oscillator
pages the type and shape, the modulation page the eight matrix routes, and
the sample page the start and end of the sample.

The six pages are `SOUND`, `OSC1`, `OSC2`, `ENV`, `MOD`, `SAMPLE`. `TRIGGER`
moves forward, `SHIFT` + `TRIGGER` moves back. `AMP_EG` jumps to `ENV`.
The encoders jump to their section and keep the page context.

The knob rail always names the current page. On page 1 the printed labels are
the truth. On pages 2 to 6 the screen is the truth; the physical labels remain
useful as a coarse map.

## Workspace: LIBRARY

Purpose: find, load, save and preview patterns, songs and samples without
guessing what a slot contains.

```
S1 P01 120 PLAY B1
LIBRARY PATTERNS A
* . * . . * . .
. . . . . . . .
NAME KICK LO LEN 016 TEMPO 120
SAVED SLOT 001 SW 00
LV PA PI RS EG MD AT IF DE OS MS
PAD SLOT  BAR BANK  LOAD
```

`*` is occupied, `.` is empty, and the selected slot is inverted. The grid is
the selected bank's 16 slots in two rows of eight. The detail rows show the
live pattern name, length, tempo and save state, and the selected storage slot;
`DIRTY` replaces `SAVED` while the pattern has unsaved edits. The pad LEDs
mirror the screen: red occupied, blue selected, both current, off empty.

`ENTER` loads the selected slot. If the live pattern is dirty it asks
`LOAD PATTERN / ENTER YES EXIT NO` first, and `EXIT` keeps the live pattern. A
slot that cannot be read reports `NO FILE` or the mount reason and keeps the
live pattern. A save rescans the card so the new occupancy appears at once.

The sample list is four pages of sixteen slots:

```
LIBRARY SAMPLES 1/4
01* 02. 03* 04.
05. 06. 07. 08.
09. 10. 11. 12.
13. 14. 15. 16.
PART 01 SMP 05 SEL 03
ENTER OPEN SH ASSIGN
```

`*` is occupied and `.` is empty. Pads select a slot, bars and arrows page,
`WRITE` imports the selected slot, `SHIFT` + `ENTER` assigns it to the
current part, and `ENTER` opens the detail:

```
SAMPLE 03 KICK
+--------------------------+
|  __/\___/\___/\___/\__   |
|_/                      \_|
+--------------------------+
START 0 END 1023
LOOP Fwd TUNE 512
CH 1 ROOT 60 48K
K1-5 EDIT ENTER AUD
```

The SOUND sampler page opens the same detail for the part's slot. `ENTER`
in the detail auditions the sample while held; `EXIT` returns to the list or
the sampler page. `SHIFT` + `ENTER` assigns the selected slot to the current
part.

The waveform is the real PCM at the sample's arena offset. The rows show the
part's start, end, loop mode and tune, plus the sample's channels, root and
rate. Knobs 1 to 4 edit start, end, loop and tune; knob 5 edits the root note
of the selected sample. A slot opened from the list is a preview until it is
assigned, so its trim knobs do not silently edit another part. A missing file
is `NO SAMPLE` with `WRITE TO IMPORT`; it is never a silent empty slot.

The song view is a list of entries with the playing entry inverted. Each
entry shows its pattern, repeats, transpose, scene and bars. The list shows
the selected slot's saved or empty state, and the loaded song's length and
tempo. The pattern picker is the same pattern grid, used to choose an entry,
not to load the live pattern.

### Pattern lifecycle

The browser edits files, not only the live pattern. The 250 slots are 16 banks
of 16; bank `P` has 10, so the last slot is `P10` at slot index 249. A slot is
occupied when `/EOS/PAT_nnn.eospat` parses as a pattern. The grid and the pad
LEDs show the occupancy from the last directory scan; a save, a clear or a
paste rescans it at once.

| Action | Control | Rule |
| --- | --- | --- |
| Load | `ENTER` | A dirty pattern asks first; a bad file keeps the live pattern |
| Save | `WRITE` | An occupied slot asks first |
| Save as | `SHIFT` + `WRITE` | Same confirm; a good write clears the dirty mark |
| Temporary save | `SHIFT` + `ENTER` | RAM only, no card write; lost on power off |
| Reload | `SHIFT` + `EXIT` | Puts the snapshot back and marks the pattern unsaved |
| Clear slot | `PART_ERASE` | Asks; erases the pattern file and its backup |
| Rename | `SHIFT` + `PART_ERASE` | The pads type the name; 15 characters fit |
| Initialise | `SHIFT` + `STOP` | Asks; the default pattern replaces the live one |
| Copy | `MFX_HOLD` | Copies the live pattern into RAM |
| Paste | `SHIFT` + `MFX_HOLD` | Asks when the selected slot is occupied |

A rename empties the name first. The pads type from the first character,
`PART_ERASE` deletes the last one, the bars pick the character page, `ENTER`
keeps the new name and `EXIT` restores the old one. A full name refuses more
characters; it does not cut them silently.

The temporary snapshot and the clipboard are copies of the live pattern in
RAM, not files: a card pull cannot cost them and a power cut always does.

Chain editing keeps its own keys: `SHIFT` + pad appends the selected slot,
`SHIFT` + bar sets the last entry's length, `GATE_ARP` runs or stops the
chain and `SHIFT` + `GATE_ARP` clears it. The chain data belongs to the
song, not the pattern.

## System overlay

`SHIFT` + `MASTER_FX` opens a utility list, not a fifth workspace. It has six
pages: `GLOBAL`, `MIDI`, `USB`, `CARD`, `INFO`, `PROJECT`. `LEFT`/`RIGHT`
change page; `EXIT` backs out.

The `PROJECT` page works on one of the sixteen project slots. The pads select
the slot; `ENTER` loads it with its settings and first pattern, `WRITE` saves
the working project, and `SHIFT` + `WRITE` collects the card's used patterns,
songs and samples before it saves. A toast names the result. The page shows
the selected slot as `PROJECT nn/16`, the loaded project's name, tempo, key,
scale and pattern, song and sample counts, or `EMPTY` when no project is
loaded. A different slot shows `EMPTY` until it is loaded. The `GLOBAL` page
shows the live swing, card state and shared-block version; no row uses a
placeholder.

The `MIDI` page shows `CLOCK INT` or `CLOCK MIDI` and `SEND ON` or `SEND OFF`.
`ENTER` switches the clock source and `WRITE` switches the clock send; each
change shows a toast. With the internal source and send on, the app sends
start, clock and stop to the MIDI output. The remaining MIDI rows are not
live yet.

A destructive action asks twice. The first dialog names the action and the
object; the second requires `ENTER` again on a different line. A card format
or a project delete never happens on a single press.

## Control contract

### Knobs

- 11 physical knobs, 0 to 1023.
- The screen rail always shows the current target of every knob.
- The last three are fixed on PERFORM: shape, insert mix, master volume.
- On SOUND, all 11 belong to the page.
- `SHIFT` + knob is control all: the same parameter on all 16 parts;
  the overlay reads `CONTROL ALL` and the LIBRARY snapshot can undo the sweep.
- A knob with no target does nothing and shows no overlay.

### Encoders

| Encoder | Turn | `SHIFT` + turn |
| --- | --- | --- |
| `MAIN` | Master volume | Fine volume |
| `OSC` | OSC1/2/3 section page | Select oscillator slot |
| `FILTER` | Filter page | Select filter model |
| `MOD` | Modulation page | Select matrix slot |
| `INSERT` | Insert page | Insert mix |

The last-moved encoder LED is lit. This is edit focus, not workspace state.

### Pads

- PERFORM: select part. `SHIFT` + pad selects parts 1..16 directly.
- SEQUENCE: toggle or focus a step. `SHIFT` + pad selects a part without
  changing the step.
- SOUND: play the part chromatically from the current octave.
- LIBRARY: select a slot or entry.
- SCENE overlay: mute; `SHIFT` + pad solos.

Pads never require a long press. There is no hidden gesture that is not in
this table.

### Bars

- SEQUENCE: page 1..4; `SHIFT` + bar 5..8.
- LIBRARY: bank group or page.
- SCENE: scene 1..4; `SHIFT` + bar 5..8.

## Feedback and errors

| Event | Feedback |
| --- | --- |
| Knob move | Value overlay, knob rail inversion, parameter cell inversion |
| Step toggle | Cell changes, playhead unaffected, dirty mark |
| Record | `REC` in status, blinking record dot, step appears on write |
| Save | Toast `SAVED`; dialog on failure with the reason |
| Load | Toast `LOADED`; dirty load asks first; corrupt file keeps the old pattern |
| Card missing | `NO CARD` dialog, `INSERT A CARD` in the body |
| Card not FAT | `CARD NOT FAT` dialog, `FORMAT ON A PC` in the body |
| Sample missing | `MISSING` in the list, dialog on open, silent part is explained |
| DSP fault | `DSP FAULT` in the status row and a boot/panic screen |
| Queue drop | Counter in the diagnostics page; never silent |

No result is printed only to the serial console. The console is for
diagnostics, not for the player.

## Performance workflows

### 60-second beat

1. Boot to PERFORM; the last pattern is loaded or an empty pattern starts.
2. Press `SEQUENCER`; the step grid is visible.
3. `SHIFT` + pad selects part 1.
4. Pads 1, 5, 9, 13 toggle the kick.
5. `PLAY`; the playhead moves immediately.
6. `ENTER` on step 1 opens the inline detail; pads set the note.
7. `EXIT`, then `WRITE`; the dirty mark clears only after a verified write.

### Live record

1. Select the part in PERFORM or SEQUENCE.
2. `RECORD`, then `PLAY`.
3. Play the pads; each note lands on the nearest step with its velocity.
4. `STOP`; the pattern stays armed and the dirty mark is visible.
5. Open a wrong step inline and fix it without retyping the part.

### Scene move

1. `PART_MUTE`; the SCENE overlay appears over the current workspace.
2. Pads mute; `SHIFT` + pad solos.
3. Bars 1..4 select scenes; `SHIFT` + bar selects 5..8.
4. `EXIT` returns to the workspace; the transport never stopped.

### Sample import and assign

1. `SHIFT` + `KEYBOARD` opens `LIBRARY/SAMPLES`.
2. Select a slot with a pad; bars or arrows page.
3. `WRITE` imports `/EOS/SMP_nnn.wav`; a failed import leaves the old
   sample and shows why.
4. `ENTER` opens the detail; hold `ENTER` there to audition it.
5. `EXIT` returns to the list; `SHIFT` + `ENTER` assigns the slot to the
   current part and selects the sample oscillator.

## Acceptance criteria

The UI is not done until all of these are true:

1. Each workspace renders a 128 by 64 reference bitmap; the host suite hashes
   it and fails on an unintended change.
2. Every control in `ELECTRIBEOS-CONTROLS.md` has a route test through the
   same function the panel calls.
3. No shipping screen contains placeholder text or fake data. A value that is
   not known is `--`, `NO CARD` or `MISSING`.
4. Every action that can fail has a visible dialog with a reason and a way
   out.
5. A full 128 by 64 frame renders in under 16 ms on the ARM target; a dirty
   frame flushes in under 32 ms.
6. The UI task never blocks the audio task and never allocates on the render
   path.
7. A held button cannot leave a stale dialog; `EXIT` always returns one level.
8. The status row is correct in every workspace: scene, part, tempo,
   transport, page and dirty mark.
9. The knob rail always matches the physical knob assignment; a knob with no
   target does nothing.
10. The 60-second beat, live record, scene move and sample import workflows
    pass as host flow tests, then on hardware.

## Open decisions

These need a decision before the UI work is considered settled:

- The input indices for `MAIN` and `INSERT` encoders.
- Scenes are **8**. This document, the manual, the control map and the scene
  model agree, and no document says 16 any more (decision 0002).
- Where a saved song lives is settled: `SONG_nnn.eosong` on the card. The
  project file that collects the songs is built and host-tested; no card or
  LCD has run it.
- Whether the home grid shows 16 parts as 4 by 4 cells with a meter or a
  larger selected-part panel with a smaller grid. The 4 by 4 grid is the
  default because it preserves the performance overview.
- Whether the touch strip is a performance control or a menu shortcut. The
  target is performance only: X = mod depth, Y = mod speed.
- The exact font punctuation; the current set has no colon, comma or percent,
  so the UI must not require them.

## What not to build

- A text console as the primary UI.
- A new screen for every command.
- A menu tree for a parameter a knob can reach.
- Placeholder data in a screen that is presented as working.
- A modal stack deeper than two.
- A colour UI, an animation that hides state, or a gesture not in the control
  contract.
- A screen that reports success before the save is verified.
