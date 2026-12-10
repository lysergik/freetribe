# Product intent

Status: `SPEC`
Owner: product/UI workstream
Last reviewed: 2026-12-09

## One sentence

ElectribeOS is a 16-part performance groovebox that turns an Electribe 2 into
an instrument you can play immediately, see clearly, and trust with your
patterns.

## The promise

The player should be able to:

- press a pad and hear it;
- press play and hear the pattern;
- change the sound with a knob and see what changed;
- record a part without stopping;
- move between scenes and patterns without a menu dive;
- power off without losing the last save;
- understand a failure from the screen, not from a serial cable.

That is the product. The long feature list in `usermanual.md` is only useful
where it serves those six promises.

## Design pillars

### 1. Play first

The instrument is not a DAW and not a programming exercise. A new pattern
must become audible in one action, and the most common performance controls
must stay under the hands. No primary action lives three menus deep.

### 2. The screen is feedback, not a filing cabinet

The 128 by 64 display is small, but it is the only place that can show
relationships: the playhead moving through steps, the shape of an envelope,
the waveform under a loop marker, which part is loud, which step owns a lock.
Every workspace must use that visual capability. A screen that is only a list
of text labels is a failure of the design, even if the text is correct.

### 3. One focus, one edit

At any moment there is exactly one focused thing: a part, a step, a slot, a
sample or a setting. The screen shows it, the knobs edit it, and `EXIT` takes
you back. The player should never have to remember which hidden page a knob
is on.

### 4. Visible consequence

Every action produces one of: a sound, a moved playhead, a changed value, a
toast, a dialog, or a dirty mark. Silent success and silent failure are both
bugs.

### 5. Performance is a first-class mode

Mute, solo, scene changes, fill, slide and live record are performance
gestures. They must not require the transport to stop, the screen to change
workspace, or the audio to glitch.

### 6. State is safe

A save is a transaction. A corrupt file never replaces a working pattern. A
missing sample is visible. A dirty pattern is marked. A power cut can cost
the current edit, not the last good copy.

### 7. Honest engineering

A host test is not a hardware test. A 32-voice slot count is not a 32-voice
shipping claim. A 98% progress figure is not evidence. The documents say what
was measured and what was assumed.

## Target player

Someone who knows a groovebox and wants a fast, hands-on instrument: a
performer building a set, a producer sketching beats away from a DAW, a
sound designer who wants parameter locks and scenes without a computer.

They do not want a piano-roll editor with a mouse, a plugin host, audio
recording, a colour UI or a cloud account.

## Product shape

| Layer | What it is |
| --- | --- |
| Part | One sound: three oscillators, filter, amp envelope, insert effect |
| Pattern | 16 parts, their steps, 8 scenes, tempo, swing |
| Scene | A mute, solo and trim snapshot of the 16 parts |
| Song | An arrangement of patterns with repeats, transpose and scenes |
| Project | 250 patterns, 32 songs, 64 sample slots and settings |
| Performance | Transport, mute, solo, fill, slide, live record, chain |

The fixed numbers are in `usermanual.md`. The voice budget is the important
one: **32 slots, target shipping cap about 14** at the current assumptions.
No document may describe 32 voices as a shipping capability.

## Non-goals for this phase

- Audio recording, a DAW timeline, a plugin host.
- Colour graphics, animation for its own sake, a touch-first UI.
- Cloud sync, accounts, a companion app.
- Unison, supersaw, sample streaming or new effects before the current
  engine is correct on hardware.
- A menu tree that hides the primary performance controls.
- A 32-voice release claim.

## What “good” looks like

The product is good when a new player can, without reading the manual:

1. make a four-on-the-floor beat in under a minute;
2. record a melody in one pass;
3. shape a sound while the pattern plays;
4. move through two scenes without stopping;
5. save, power cycle, and find the pattern again;
6. plug in a controller and change cutoff with a CC;
7. see a missing card or bad sample on the screen and recover.

These are the acceptance scenarios for the UI and the release gates. They
are not claims that any of them work today. `docs/STATUS.md` says what does.
