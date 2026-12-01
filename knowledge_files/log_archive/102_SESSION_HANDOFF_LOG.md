# Session 102 — Handoff Log

## End of session block

```
DATE: 2026-11-22/24
SESSION GOAL: Implement a chromatic keyboard overlay on SHIFT+BAR from any
  mode: SEQ row = keyboard on the selected track; each key uses the trigger
  type set for the entry BAR; held while held; recordable; middle C on SEQ1;
  black keys lit; ±3 octaves with BAR; BAR LEDs show octave; one brief pulse
  per note played by the active track; SHIFT+BAR again leaves.
COMPLETED:
  P1: Chromatic keyboard overlay — entry/exit, keyboard layout, octave
      transpose, trigger dispatch, owned-LED composite, note-watch pulse.
      First build ef3d3802.
  Fix 1: Single types played as MIDI notes (midiNoteMode_noteOn/Off) so
      Colloid holds and paraphonic intervals work. Built, device test open.
VERIFIED ON HARDWARE: First build tested — keys did not hold notes (caused
  Fix 1). Fix 1 not yet tested on the device.

CHANGES THIS SESSION:
- Core/Hardware/frontPanel/buttonHandler.c: keyboard state (bh_chroma 10 B,
    bh_chromaNotes 18 B), press/release routers, pulse service, overflow
    reset, three overlay engine touch points (ownership, rhythm), seqHeldMask
    mask-out. Fix 1: single types via midiNoteMode_noteOn/Off, per-key note
    tracking, octave-change note-off, exit/overflow note-off cleanup.
- Core/Hardware/frontPanel/ledHandler.c/.h: led_ownedShow()/led_ownedRelease()
    — the owned-LED composite for SEQ1..16 and both BAR LEDs.
- Core/Hardware/frontPanel/IO/dout.c/.h: dout_ownedMask[5], dout_ownedData[5],
    dout_sw43Owned (1 B); din_dout_exchange() sends
    (outputData & ~ownedMask) | ownedData; dout_setSw43Owned()/
    dout_setSw43Led() gated while SW43 is owned.
- Core/Hardware/frontPanel/IO/din.c: exchange function updated for owned mask.
- Core/MIDI/MidiVoiceControl.c/.h: voiceControl_watchTrack (1 B .data,
    0xFF = none), voiceControl_watchNote (1 B .bss); written at
    voiceControl_enqueueTriggerLocked() (under PRIMASK); taken by
    voiceControl_noteWatch(track).

KNOWN ISSUES INTRODUCED:
- audio_check_and_render: 9 automation-drain / special-writer loops are 1–4
  instructions longer per entry after Fix 1 (control rate; LTO data layout
  change). The code did not change; moving bh_chromaNotes out of bh_chroma
  into its own .bss static did not help. Open.
KNOWN ISSUES RESOLVED: none

NEXT SESSION RECOMMENDED GOAL: Device test Fix 1 (Colloid hold, paraphonic
  intervals, octave-change release, roll/flam types, exit cleanup). Then
  the remaining S102 device test matrix (§8 of S102_P1_CHROMATIC_MODE.md).
BLOCKERS: Fix 1 device test.

CRITICAL REMINDERS FOR NEXT SESSION:
- Fix 1 is uncommitted and built. The image is build/LXRV2_lxr02.img,
  674,520 B payload.
- The 9 control-rate loop regressions in audio_check_and_render are open;
  they did not appear in the first build (note watch at the enqueue), only
  after Fix 1 added bh_chromaNotes.
- RAM: 41 B SRAM1 approved by the user 2026-11-24.
```

---

## 1. Goal

The user's instruction (2026-11-22): chromatic overlay on SHIFT+BAR `<`/`>`
from any mode; SEQ row = keyboard on the selected track; each key uses the
trigger type set for the entry BAR in the SHIFT+REC menu; held while held;
recordable; middle C on SEQ1; black keys lit; ±3 octaves with BAR `<`/`>`;
BAR LEDs show the octave; no chase, one brief pulse per note played by the
active track; nothing else interrupted; SHIFT+BAR again leaves; octave
remembered for the boot session only. "Implement that directly."

Branch `dev-ph7-alkaline`, base `8ca780d1` ("clean up documents and test
scratch").

---

## 2. Behaviour as built

### 2.1 Entry and exit

- **SHIFT+BAR `<` or SHIFT+BAR `>`** in any mode enters the keyboard. The
  BAR used is remembered for the session's trigger type (`which` 1 = `<`,
  2 = `>`).
- **SHIFT+either BAR** while the keyboard is up leaves it.
- On exit the SEQ row and both BAR LEDs show whatever the current mode has
  painted underneath, as it is at that moment (the owned-LED composite,
  §4). No repaint is needed.
- The press is taken before every other routing, so SHIFT+BAR is now always
  the overlay toggle. Nothing used SHIFT+BAR before: the Effect BAR hooks
  are NULL for every type, and the Load/Save name editor ignores SHIFT.

### 2.2 Keyboard layout

- SEQ1 = C, chromatic upwards; SEQ16 = the D# an octave and a third above.
- **Middle C = internal note 60.** The step `nte` cell shows 60 as `C5`.
  The voice's own pitch (the default note) is internal 63, shown `D#5`, so
  a step with no note special pulses SEQ4 at the middle octave.
- Black keys (SEQ 2, 4, 7, 9, 11, 14, 16) are always lit; white keys dark.
- **BAR `<` / `>`** (no SHIFT) step the octave down/up, −3..+3. At a limit
  the press does nothing. BAR LEDs: middle octave both lit; above it only
  `>`; below it only `<`.
- The octave is a plain static: 0 at boot, kept across exits, never saved.

### 2.3 What a key plays

The track is `menu_getActiveVoice()` at the moment of the press, and only
that track.

Every key is played as a received MIDI note on the selected track. The
entry BAR's `pb<` / `pb>` decides how (Fix 1):

- **Single types** (`vmx` `v10` `v64` `v32`, velocity 127/100/64/32): the
  key press is `midiNoteMode_noteOn()` on the track's effective MIDI
  channel and the release is `midiNoteMode_noteOff()`, the same calls a
  received note-on/off makes when no BAR overlay takes it. A Colloid on
  its own channel plays paraphonically and **holds while the key is
  down**; more held keys become intervals, as from a MIDI keyboard. Other
  tracks get the MIDI single trigger (Alkaline: its 7/12-step gate; drums
  and Tetrakt: one-shot), exactly as over MIDI.
- **Flam and roll types** (`flm`, `fls`, the nine roll rates): the overlay
  engine (`buttonHandler_overlayStart()`), as a MIDI note under a BAR
  overlay, with the MIDI note-off rule on release: a roll stops, a flam
  keeps its main hit (B-12). A roll uses the entry BAR's `pv<` / `pv>`.
  One sounding flam/roll key: a second key replaces the first.
- `pn<` / `pn>` are not used: the key is the pitch.

As over MIDI: the PERF BAR overlay, when on, turns the Colloid's
paraphonic mode off; a Colloid on `glb` is not paraphonic.

Each key remembers its note, track and channel, so its release is the
right note-off after an octave or selection change. A key on a newly
selected track first sends note-offs for the old track's held keys.

A muted track stays silent, as for a received MIDI note.

**Recording:** the note modes and the overlay engine report to
`liveRec_triggerIn()` exactly as for MIDI (source `LIVEREC_SRC_MIDI`), so
everything records whenever live record is on (paraphonic `sus` and
intervals as automation, rolls as spans with their `pv` rhythm).

### 2.4 What is not touched

- The PERF BAR overlay (`bh_overlayActive`) is kept as it was. VOICE buttons
  in PERF and received MIDI notes still use it while the keyboard is up.
- BAR presses cannot change `bh_overlayActive` while the keyboard is up
  (they transpose). CC2 on G still can (it is MIDI, not the BAR buttons);
  its BAR LED writes land underneath the keyboard's BAR display.
- Screen, knobs, SELECT, VOICE, MODE, SHIFT, PLAY, REC, COPY: unchanged.
  SHIFT still does its own mode thing on press/release (e.g. the VOICE Morph
  view while held), since SHIFT is part of the chord.
- SEQ keys pressed on the keyboard are removed from
  `buttonHandler_seqHeldMask()`, so turning a knob while playing never
  becomes a held-step automation edit, and the Effect page hold does not see
  them.

### 2.5 Pulse

- No chase light on the keyboard (the chase keeps running underneath and is
  visible again on exit).
- Every trigger enqueued for the selected track (sequencer step, roll hit,
  MIDI, preview, the keyboard itself) inverts its key once for 50 ms (= the
  VOICE LED trigger pulse): a black key goes dark, a white key lights. Notes
  outside the 16 keys show nothing. One pulse at a time: a new note moves
  the pulse at once (one mono track rarely plays two notes within 50 ms; a
  Tetrakt layer chord is one pitch).
- A paraphonic Colloid's second and later held keys set intervals and fire
  no trigger (as over MIDI), so they do not pulse; only the first key's
  trigger does.

### 2.6 Button routing details

- Presses taken: SHIFT+BAR (always), BAR and SEQ (while up). Their releases
  are taken by masks (`barMask`, `keyMask`), so a key pressed on the keyboard
  and released after exit still ends its note, and a SEQ step held before
  entry still gets its normal release.
- A taken BAR press still marks a PERF VOICE hold as "action occurred" and
  ends a SEQ double-click window, as any non-SEQ press does.
- The keyboard intercept runs before live erase, held COPY, the Load Scene
  and VOICE Scene-mask SEQ overlays and the Load/Save BAR text helpers: all
  of those are SEQ/BAR uses, and the keyboard owns SEQ and BAR while up.
- Event-ring overflow and exit: every held note ends (note-offs for MIDI
  keys, the overlay gesture ended) and the masks clear on overflow; the
  overlay stays up on overflow (it is a latch).

---

## 3. Implementation — `buttonHandler.c` keyboard

### 3.1 State

**`bh_chroma`** (10 B, `.data`): `which` (0 = off, 1 = `<`, 2 = `>`),
`octave` (−3..+3), `track` (the entry the keyboard still owns, 0xFF none),
`key` (sounding key index), `keyMask` (uint16_t, bits for held SEQ keys),
`barMask` (uint8_t, bits for held BAR keys), `pulseKey` (key being pulsed),
`pulseEnd` (sysTick deadline).

**`bh_chromaNotes`** (18 B, `.bss`, Fix 1): `noteTrack` (track for which
notes are held), `noteChannel` (channel for held notes), `keyNote[16]`
(note | 0x80 while the key holds a MIDI note). Kept out of `bh_chroma` to
separate `.data` and `.bss` concerns.

### 3.2 Functions

- `buttonHandler_chromaPress()` — first line of `processPress()`.
- `buttonHandler_chromaRelease()` — first line of `processRelease()`.
- `buttonHandler_chromaKeyOn()` (single → `midiNoteMode_noteOn()`, flam/roll
  → `buttonHandler_overlayStart()`).
- `buttonHandler_chromaNotesOff()` — send note-offs for all held keys.
- `buttonHandler_chromaNotesHeld()` — test if any key holds a MIDI note.
- `buttonHandler_chromaEndNote()` — end one key's note.
- `buttonHandler_chromaExit()` — end all notes and release LEDs.
- `buttonHandler_chromaPaint()` — repaint the owned-LED composite.
- `buttonHandler_chromaBaseNote()` — compute the base note for the current
  octave.
- `buttonHandler_chromaPulseService()` — every `buttonHandler_tick()`:
  re-arms the note watch on the selected track, takes the latest note, runs
  the 50 ms pulse.
- `buttonHandler_chromaForceRelease()` — event-ring overflow block.
- `buttonHandler_seqHeldMask()` masks out `keyMask`.

---

## 4. Implementation — overlay engine touch points

The keyboard uses overlay entries with `heldMidiNote` = none and no
`bh_overlayVoiceMask` bit, so `buttonHandler_overlayReconfigure()` (BAR/CC2
change) and `buttonHandler_overlayMidiNoteOff()` never touch a keyboard
note. Ownership is `bh_chroma.track`:

1. `buttonHandler_overlayStart()`: after the old gesture's final drain, a new
   gesture on the keyboard's track clears the ownership (the keyboard sets it
   again after its own call). A PERF VOICE or MIDI gesture on that track
   takes it over cleanly.
2. `buttonHandler_overlayEndTrack()`: clears ownership after the final drain.
3. Rhythm: `buttonHandler_overlayDrain()` reports a keyboard roll's hits with
   the keyboard BAR's `pv`; `buttonHandler_overlayTick()` publishes the
   keyboard BAR's `pv` to the live engine while a keyboard roll is held,
   otherwise the PERF overlay's as before. The live engine has one rhythm,
   so a MIDI/VOICE roll held at the same time as a keyboard roll plays the
   keyboard's rhythm.

---

## 5. Implementation — owned-LED composite

`led_ownedShow(seqBits, bar1, bar2)` / `led_ownedRelease()` in
`ledHandler.c`: compute the physical bits of STEP1..16 and BAR2 (chain)
into `dout_ownedMask[]` / `dout_ownedData[]`, and take the SW43 (BAR1) GPIO
LED with `dout_setSw43Owned()`.

`din_dout_exchange()` sends `(outputData & ~ownedMask) | ownedData`.
`dout_setSw43Led()` is ignored while SW43 is owned; release re-sends
ledHandler's current SW43 state.

Every ledHandler layer (base, chase, blink, flash, pulse, fast blink) and
every mode's painter keep running on the state underneath. That is what
makes exit show "the appropriate display for whatever mode the menu is in"
with no repaint, and why no other LED code needed changing.

All writers and the SPI exchange are the main loop (S101), so no locking.

**RAM:** `dout_ownedMask` 5 B `.bss`, `dout_ownedData` 5 B `.bss`,
`dout_sw43Owned` 1 B `.bss` (all in `dout.c`, written by `ledHandler.c`).

---

## 6. Implementation — note watch (`MidiVoiceControl.c`)

`voiceControl_watchTrack` (0xFF none, 1 B `.data`) /
`voiceControl_watchNote` (note + 1, 1 B `.bss`): written in
`voiceControl_enqueueTriggerLocked()` (already under PRIMASK, TIM3 or
foreground); taken and re-armed by `voiceControl_noteWatch(track)`.

**Why the enqueue, not the fire.** The first build called the hook from
`voiceControl_fireTrigger()`. LTO inlines the whole fire path into
`audio_check_and_render()`; that moved its register allocation and made
nine automation-drain / special-writer loops 1–4 instructions longer per
entry (`elf_hotloops`: 13 equal, 6 shrank, 9 grew). `noinline` on the hook
did not help (3 still grew). At the enqueue the render function is
byte-identical in size and every hot loop is equal.

---

## 7. Fix 1 (2026-11-24): keys did not hold the note

### 7.1 Report

On a Colloid with a MIDI keyboard on the Colloid's channel, holding a MIDI
key sustains; holding a keyboard key did not.

### 7.2 Cause

With the PERF BAR overlay off, a received note on a Colloid on its own
channel goes to `midiNoteMode_noteOn()` → the paraphonic mode, which turns
on `sus` and the slot's MIDI hold until the note-off. The keyboard fired the
overlay engine's one-shot single instead, so nothing held. That broke the
"just as if played over MIDI" instruction.

### 7.3 Fix (`buttonHandler.c`)

- **Single types** (`vmx` `v10` `v64` `v32`): a key press is
  `midiNoteMode_noteOn(track, channel, note, 0, note, velocity, 0)`. The
  channel is the track's effective channel (`midiNoteMap_effectiveChannel()`).
  The velocity is 127/100/64/32. These are the same calls MidiNotes makes for
  a resolved note that no BAR overlay takes. The key's release is
  `midiNoteMode_noteOff()` for the same track, channel and note. So a Colloid
  on its own channel holds, and extra held keys become paraphonic intervals,
  exactly as from the MIDI keyboard. Other tracks get the MIDI single
  trigger, and LiveRecord gets what MIDI reports.
- Each key remembers its note (`bh_chromaNotes.keyNote[]`), so changing the
  octave while holding still releases the right note. A key on a newly
  selected track first sends note-offs for the keys held on the old track.
  Exit and event-ring overflow send note-offs for every held key.
- Flam and roll types keep the overlay engine, now with the MIDI note-off
  rule: a roll ends on release, and a flam keeps its main hit (B-12).
- As over MIDI: the PERF BAR overlay, when it is on, turns the Colloid's
  paraphonic mode off (`midiNoteMode_trackMode()`), and a Colloid on `glb`
  does not go paraphonic.

### 7.4 RAM

+18 B SRAM1 `.bss` (`bh_chromaNotes`: track, channel, 16 notes).
S102 total 41 B, approved by the user 2026-11-24.

### 7.5 Figures

Image 674,520 B (+944 B over HEAD before S102). Mixer hot loops: 41 equal.
`audio_check_and_render`: 9 automation-drain / special-writer loops are
1–4 instructions longer per automation entry (control rate). The code in
that function did not change. LTO's data layout did; moving the new fields
out of `bh_chroma` into their own `.bss` static did not help. Open.

---

## 8. Checks run

### 8.1 First build

- `make all && make img`: clean (only the usual newlib stub warnings).
- Baseline rebuilt from HEAD in a scratch worktree (removed afterwards).
- `elf_loopdump.py` + `elf_hotloops.py --compare`:
  - `mixer_calcNextSampleBlock`: 41 hot loops equal, 0 grew, 0 shrank; size
    0x31b8 both.
  - `audio_check_and_render.part.0`: 28 hot loops equal, 0 grew, 0 shrank;
    size 0x1058 both.
- No DSP file changed. The added control work: one byte compare per
  trigger enqueue; one PRIMASK-guarded byte exchange per `buttonHandler_tick()`
  pass; the 17-LED composite only on enter/transpose/pulse; 5 AND/OR per SPI
  exchange.
- No host test: the feature is panel and LED routing with no host harness.

### 8.2 Fix 1

- `make all && make img`: clean.
- `elf_hotloops.py --compare` against first build:
  - `mixer_calcNextSampleBlock`: 41 equal (size 0x31b8).
  - `audio_check_and_render.part.0`: 9 grew by 1–4 instructions (control
    rate loops), 13 equal, 6 shrank.
- LTO data layout change: `bh_chromaNotes` in `.bss` changes the linker's
  data section addresses, which shifts the register allocator's choices
  inside `audio_check_and_render`. Moving `bh_chromaNotes` out of `bh_chroma`
  into its own `.bss` static did not resolve it.

---

## 9. RAM

| Symbol | Bytes | Region | Owner |
|---|---:|---|---|
| `bh_chroma` | 10 | SRAM1 `.data` | `buttonHandler.c` |
| `dout_ownedMask` | 5 | SRAM1 `.bss` | `dout.c` (written by `ledHandler.c`) |
| `dout_ownedData` | 5 | SRAM1 `.bss` | `dout.c` (written by `ledHandler.c`) |
| `dout_sw43Owned` | 1 | SRAM1 `.bss` | `dout.c` |
| `voiceControl_watchTrack` | 1 | SRAM1 `.data` | `MidiVoiceControl.c` |
| `voiceControl_watchNote` | 1 | SRAM1 `.bss` | `MidiVoiceControl.c` |
| `bh_chromaNotes` | 18 | SRAM1 `.bss` | `buttonHandler.c` (Fix 1) |
| **Total** | **41** | SRAM1 | |

Not from the DTCM or SRAM1 earmarks (delay lines, Pattern data): these are
new statics. Flash +944 B.

Approved by the user 2026-11-24.

---

## 10. Figures

| | Before S102 | First build | With Fix 1 | Δ total |
|---|---:|---:|---:|---:|
| Flash (image payload) | 673,576 B | 673,812 B | 674,520 B | +944 B |
| `.text` | 673,136 B | 673,360 B | 674,072 B | +936 B |
| `.data` | 440 B | 452 B | 448 B | +8 B (section alignment) |
| `.bss` | 422,480 B | 422,496 B | 422,512 B | +32 B (section alignment) |
| ITCM | 15,424 B | 15,424 B | 15,424 B | 0 |
| `mixer_calcNextSampleBlock` hot loops | 41 | 41 equal | 41 equal | 0 |
| `audio_check_and_render` hot loops | 28 | 28 equal | 9 grew by 1–4 (control rate) | open |

---

## 11. Device tests

### 11.1 First build

Tested on the device. Keys did not hold the note on a Colloid (caused
Fix 1, §7).

### 11.2 Fix 1 — open

The following tests are open (from §8 of the task document):

1. SHIFT+BAR `<` in each mode (VOICE, STEP, PERF, FX, Load/Save, SHIFT+REC
   menu open): black keys lit, both BARs lit; screen unchanged.
2. Keys play the selected track at the `pb<` type; repeat entering with
   SHIFT+BAR `>` for `pb>`. Single, flam and roll each: the roll stops at
   release, uses `pv<` / `pv>`; a flam released early still plays its main.
2a. Colloid on its own channel, PERF overlay off, single type: a held
   key sustains and releases on key-up, like the MIDI keyboard; two held keys
   play the interval; a key held across an octave change still releases.
3. BAR `>` ×3: only `>` lit, pitch up 3 octaves; a 4th press does nothing.
   BAR `<` back past the middle: only `<` lit. Exit and re-enter: octave kept.
   Power cycle: middle octave.
4. Running Pattern on the selected track: its notes blink once on the keys
   (default-pitch steps blink SEQ4 at the middle octave); no chase.
5. Live record on: keyboard notes and rolls record onto the selected track.
6. PERF with the PERF overlay `<` on: enter with SHIFT+BAR `>`; VOICE buttons
   still fire the `<` overlay; MIDI notes still use `<`; BAR presses only
   transpose. Exit: BAR `<` LED shows the PERF overlay again.
7. Exit in each mode: the SEQ row (Scenes in PERF, steps in VOICE/STEP, chase
   if running) and BAR LEDs are as the mode shows them.
8. Hold a key, turn a knob in VOICE mode: the knob edits the voice, not a
   held step.
9. Hold a roll key (or a held Colloid key) and exit with SHIFT+BAR: the note
   stops; releasing the key afterwards does nothing.
10. Muted selected track: keys silent.

---

## 12. Decisions taken in the build

- **Q1 Middle C.** Internal 60 (shown `C5`), not 63 (the voice's own pitch,
  shown `D#5`). Range: SEQ1 = 24 at −3, SEQ16 = 111 at +3.
- **Q2 Release.** Superseded by Fix 1 (§7): the release is the MIDI
  note-off (note modes for single types; a roll ends, a flam keeps its main
  under the overlay engine). The first build's panel VOICE rule was wrong.
- **Q3 One live rhythm.** While a keyboard roll is held, other live rolls
  (VOICE, MIDI) use the keyboard BAR's `pv` (the engine has one rhythm
  value).
- **Q4 SHIFT+BAR everywhere.** Including inside Load/Save name editing and
  during live erase, and SEQ is the keyboard even with COPY held or erase on.
- **Q5 Pulse length** 50 ms (the VOICE LED pulse).

---

## 13. Statements this makes out of date

Updated by this session's close-out:

- `MENU_UI_SPEC.md` (buttons, LEDs): SHIFT+BAR, the keyboard, the owned
  SEQ/BAR display.
- `PERFORMANCE_RECORD_SPEC.md` §1/§2 (PERF surface / BAR overlay): BAR
  presses transpose instead of toggling the overlay while the keyboard is up;
  the overlay is kept; the keyboard as a third user of the overlay engine.
- `MODULE_INTERCHANGE_SPEC.md` "BAR overlay trigger engine": a third user
  (the keyboard) with ownership via `bh_chroma.track`; the live rhythm rule;
  buttonHandler keyboard APIs; ledHandler owned composite; MidiVoiceControl
  note watch.
- `MIDI_SPEC.md` (note modes, MidiNoteModes): the keyboard is a second caller
  of `midiNoteMode_noteOn()` / `midiNoteMode_noteOff()` (single types).
- `STORAGE_SRAM_MANIFEST.md` flash/SRAM figures.

---

## 14. Failed approaches

- **Note watch at `voiceControl_fireTrigger()`:** LTO inlines the fire path
  into `audio_check_and_render()`, moving its register allocation and making
  nine hot loops 1–4 instructions longer. `noinline` on the hook did not
  help (3 still grew). Moving the watch to the enqueue restored byte-identity
  of the render function.
- **Single types through the overlay engine's one-shot trigger (first build):**
  did not hold notes on Colloid because the overlay's single is a one-shot,
  not a MIDI note-on that the note mode can sustain. Fixed by routing single
  types through `midiNoteMode_noteOn/Off()` (Fix 1).
