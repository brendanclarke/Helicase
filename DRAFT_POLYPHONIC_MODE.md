# Polyphonic MIDI mode (`pNN` track channels): design and plan draft

**Date:** 2026-12-02. **Branch:** `dev-ph8-generators` (clean at `6c1f6b6e`).
**Status:** design and implementation plan, **revision 2. Not
implemented**: no source was changed. §12–§13 list the ambiguities and
open questions to answer before implementation starts; §10 shows which
phase each answer blocks.

**History:**
- **revision 1 (2026-12-02):** design, risks K1–K11, ambiguities A1–A6,
  questions Q1–Q19.
- **revision 2 (2026-12-02, your request "do a deeper dive on the risks
  and expand the plan"):**
  - every risk re-checked against the code: where it lives, how it fails,
    what mitigates it and which law tests it (§9); four new risks
    (K12–K15) found in that pass;
  - LiveRecord design worked out to function level (§6);
  - a phased implementation plan with files, functions, host laws, break
    builds and gates (§10), and a hardware test list (§11);
  - questions Q20–Q26 added.

**Your request (2026-12-02):** when the user sets one or more tracks'
MIDI channel to `pNN` (16 new values, `p1`..`p16`: polyphonic mode on
channel NN) in the track settings (STEP mode, first cell `ch` after pressing
a track button twice), those tracks respond together to MIDI input and take
one voice per held note (lowest priority, round robin). Menu edits fan out
to all of them and automation records to all of them; notes are recorded
only to the tracks they trigger.

**Labels:**
- **Code:** read from the tree, with a file and line (this tree, 2026-12-02).
- **Proposed:** this draft's design; open to change by the answers in §13.
- **Est.:** an estimate.

**Binding rules that apply** (`MEMORY.md`, `MIDI_SPEC.md` §19,
`PERFORMANCE_RECORD_SPEC.md` §3):
- a MIDI write is a menu edit (Q1): same priority, R12/R13, recording,
  through `menu_commitTargetEdit()`;
- MIDI code never caches a Scene index; RX resolves on the active Scene,
  TX on the played Scene (C-6);
- edit-mask intent (S075): Scenes in the mask match; child edits fan out;
  **Pattern data never fans out**;
- step reset (S081 §5.8): every live press resets the voice; the
  render-order `voiceControl_processPending` → `seq_rampService` does not
  change;
- live record ownership (`PERFORMANCE_RECORD_SPEC.md` §3.4): a target
  records only where the track plays T and the slot types match in A and T;
- TIM3 ↔ foreground state is single-byte or PRIMASK-published (S081 C-1..C-7);
- no backward compatibility, ever (no migration, aliasing or converters);
- any new or enlarged RAM needs your sign-off (bytes, region, owner);
- CPU ceiling (S089 P2): no per-sample DSP cost may increase;
- no unverified items in a handed-over plan (S093): every name below was
  checked in the tree on 2026-12-02;
- every code change carries an adjacent comment block (standing
  instruction).

No step here edits `MEMORY.md` or `knowledge_files/` (§14 lists what goes
out of date).

---

## 1. Summary

| Item | Proposal |
|---|---|
| **What it is** | A new note mode, `MNM_POLY`, already reserved in `MidiNoteModes.h` (S096 P3) and already provided for in the note-mode pools. A **poly group** = every track in the active Scene whose `ch` is `pNN`, for one NN. The group's tracks are its **voices**. |
| **Setting** | Track `ch` gains `p1`..`p16`. Menu order `off glb 1..16 p1..p16` (menu values 0..33). Stored 18..33; 0 `glb`, 1..16, 17 `off` unchanged. |
| **Notes in** | Every note on NN goes to the group. A note-on takes one voice; its note-off frees it. Free voices are taken round robin; with every voice held, the steal rule applies (§4.4). |
| **Recording** | A note records only on the track it triggered. A steal ends the stolen note's recorded hold at the steal. |
| **Menu edits** | An Instrument edit of a member (panel, CC, NRPN, absolute Learn) is stored on every same-type member slot, across every Scene the edit mask already selects. Learn delta overlays fan out separately (§5.5). |
| **Automation recording** | A recorded change on a member is written to every owned member track, each at its own playing step, on its own slot's target. This needs a per-target **owner track** in LiveRecord and two TIM3 single-track fields widened to masks (§6). |
| **CPU / RAM / flash** | 0 DSP. RAM: **0 B new (Est.)**; every widened field stays one byte (§8). Flash: est. 5–8 KB. Foreground: commit cost × up to 6 slots; step-end work × up to 6 tracks. |
| **Plan** | Seven phases, P0–P6 (§10): settle the answers, storage/menu, note map + allocator, fan-out, LiveRecord, edges (TX, Omni, overlay, CC123), measurement and hardware. Host laws for every phase; break builds for the allocator and LiveRecord owner rule. |
| **Hardest parts** | LiveRecord (K1), mixed-type and LFO-voice rows in fan-out (K2, K12), stuck voices (K4), sustain-mode holds across steals (K13). |

---

## 2. What exists (code)

### 2.1 Track `ch`

- Stored per Scene, per track: 0 `glb`, 1..16, 17 `off`
  (`MIDI_TRACK_CHANNEL_OFF`, `Core/MIDI/MidiDefs.h:230`). Setter and getter
  `scene_setTrackMidiChannel()` / `scene_getTrackMidiChannel()`
  (`Core/Bank/Scene/SceneData.c:289`, `:362`); the setter clamps above 17
  to 17, the getter returns 0 above 17.
- Menu: `PAR_TRACK_MIDI_CHAN` is `DTYPE_1B16` (`Core/Menu/menu.c:1317`);
  names in `menu_getMidiStaticName()` (`menu.c:7427`); conversion
  `menu_trackMidiChanToMenu()` / `FromMenu()` (`menu.c:7460`); commit in
  `menu_parseGlobalParam()` (`menu.c:21572`), which ends the track's
  sounding MIDI note on change (`midiOut_trackNoteOff()`).
- File parse: `midi_channel` CSV, maximum `MIDI_TRACK_CHANNEL_OFF`
  (`Core/Hardware/SD/storageTypes.c:659–667`).
- Raw readers of the byte: `MidiNoteMap.c:339` (`midiNoteMap_load()`),
  `MidiNoteModes.c:249` (`midiNoteMode_effChannel()`), the menu display.
  Every other user goes through the note map's effective channel.

### 2.2 Note map and note entry

- `MidiNoteMap.c` is stateless: `midiNoteMap_load()` (`:331`),
  `midiNoteMap_resolve()` (`:154`), `midiNoteMap_inverse()` (`:253`),
  `midiNoteMap_tracksOnChannel()` (`:76`). Rule 3: a note triggers at most
  one track.
- `midiNotes_handle()` (`MidiNotes.c:125–199`): Learn note/velocity rows,
  the Omni latch, `midiNoteMap_resolve()`, then **for a note-off**
  `buttonHandler_overlayMidiNoteOff(track, …)` and `midiNoteMode_noteOff()`
  on the **resolved track**; **for a note-on** the mute test, the BAR
  overlay (`buttonHandler_overlayMidiNoteOn()`), else
  `midiNoteMode_noteOn()`. Every path assumes the resolved track is known
  at resolution time, which poly breaks (the voice is chosen later).

### 2.3 Note modes and their pools

`midiNoteMode_trackMode()` (`MidiNoteModes.c:193`): `MNM_ARP` first, then
`MNM_LAYER4`, `MNM_PARA`, else `MNM_NORMAL`. The header reserves `MNM_POLY`
"for the polyphonic mode (a later pNN group), which will take precedence
over MNM_PARA".

Pools (`MidiNoteModes.c:25–72`, `config.h:360–368`; 2,380 B + 24 B
approved):
- `midiNoteMode_group[6]`: `mode`, `channel`, `members` (slot mask),
  `count`, `key[128]` in press order, each `{note, vel, owner}`; **owner
  for POLY = voice slot 0..5, 0xFF = stolen**; `vel` "for re-voicing a
  stolen key";
- `midiNoteMode_voice[6]`: `group`, `flags`, `note0` (**POLY: the note
  playing**), `fund`, `age` (**POLY: steal order**), `ivAge[3]` (PARA);
- `midiNoteMode_age` (1 B counter), `midiNoteMode_held[7]` (keys held per
  track, normal/layer modes, S106 P4), `midiNoteMode_relStart[6]`.

The pools are indexed by **slot**; a group needs at least one slot, so six
groups always suffice.

### 2.4 Trigger, key hold and sustain-mode recording

- `seq_triggerVoiceEx()` (`sequencer.c:2821`): drops the voice's queued
  triggers, fires, sends track MIDI TX; flags carry `SEQ_TRIG_HOLD`,
  `SEQ_TRIG_LEGATO`, `SEQ_TRIG_KEY` (`sequencer.h:225–256`).
- Key hold (S106 P4): `seq_keyHoldFlags()` (`:2941`), `seq_keyHoldBegin()`,
  `seq_keyHoldEnd()` (`:2962`), all **per track**; `seq_keyOwnMask` marks
  a track whose note a key gesture owns.
- Normal-mode note-on (`MidiNoteModes.c:807`): counts
  `midiNoteMode_held[track]`; a note while another key of the track is down
  and its Colloid still sounds is **legato** (`SEQ_TRIG_LEGATO`); the last
  key-up calls `seq_keyHoldEnd()` and `liveRec_gestureRelease()`.

### 2.5 Edit fan-out today

`menu_cellCommitValueEx()` (`menu.c:6162`) fans an Instrument cell out over
**Scenes** (`bank_editTargetMask()`, `BankData.c:631`), on **one slot**
(`cell->slot`). R12: `seq_menuOverrideSet(cell->slot, …)` once
(`menu.c:6312`). Then a `typ` row clamps `osc1_wave` in every edited Scene
(`menu.c:6327–6390`). MIDI writes reach it through `menu_commitTargetEdit()`
(`menu.c:6716`) with `panel = 0`.

Rows with slot-relative meaning in the descriptor set:
`INSTRUMENT_BIND_VELOCITY_TARGET` (a token on the **same** source slot),
`INSTRUMENT_BIND_LFO_TARGET_VOICE` / `_VOICE_2` (a **destination voice
number**) and `_LFO_TARGET_PARAM` / `_PARAM_2`
(`InstrumentManager.h:181–194`).

### 2.6 MIDI Learn

`midiLearn_applySource()` (`MidiLearn.c:359`): an **absolute** row writes
through `midiControl_writeTarget()` (a menu edit, so it would fan out); a
**`+`/`−` delta** row writes `instrumentManager_deltaOverlaySet(slot, …)`, a
runtime overlay on **one slot** that never passes the commit, and records
with `liveRec_paramValueIn()` + `seq_menuOverrideSet()`
(`MidiLearn.c:393–406`).

### 2.7 LiveRecord

| Piece | Code | Single-track assumption |
|---|---|---|
| Target bitmaps | `liveRec_latch[64]`, `liveRec_dirty[64]`, `liveRec_erase[64]` (`LiveRecord.c:75–77`) | Per target, shared by all tracks; "dirty" means "**rtk's** current step already has this value" |
| Owner test | `liveRec_targetOwned()` (`:896`) | The track playing the slot must play T = P(rtk) |
| First-change write | `liveRec_paramIn()` (`:2226`) → `liveRec_writeCurrentValue(step, target)` (`:943`) | Writes into **rtk** only; step known from `liveRec_prevFlags[rtk]` |
| Pending first write | `liveRec_writePendingFirst(step)` (`:974`) from `liveRec_drainRing()` (`:457`) | Only when `b.track == liveRec_rtk` |
| Step end | `liveRec_stepEnd(track, …)` (`:1005`) | `if (track != liveRec_rtk) return;` then every latched/dirty target is written/cleared **on rtk's step**; "own Instrument" = rtk's slot (`liveRec_isOwnInstrument()`, `:869`); every other latched target present is **cleared** |
| Ring push | `seq_recRingPush()` (`sequencer.c:1508`, TIM3) | Pushes only `track == seq_recTrack` or live-held tracks. The entry already packs the track (3 bits); `liveRec_prevStep[7]` / `liveRec_prevFlags[7]` are already per track |
| Playback filter | `seq_setAutomationFilter(latch, erase, eraseTrack)` (`sequencer.c:1670`); read at `:5028–5036`, `:5890–5893` | Latch filter is per target, any owner track (fine); **erase filter has one track** |
| Target Scene | `liveRec_service()` (`:620`): T = P(rtk), one Pattern Stack override when T ≠ A | One T for the take |
| Take boundary | `liveRec_newTake()` (`:407`): rtk change, Scene change, mode changes | — |

### 2.8 MIDI out

`midiOut_trackTrigger()` (`MidiOut.c:273`) inverts the map per track;
`midiOut_trackNoteOn()` (`:223`) first sends the **track's** previous note-off
(`midiOut_trackNote[7]`, `midiOut_trackChannel[7]`), then the note-on. A
TX note lasts until that track's next trigger or Stop.

### 2.9 Channel mode messages

`CC_ALL_SOUND_OFF` 120 and `CC_ALL_NOTES_OFF` 123 are defined
(`MidiDefs.h:157–158`) and reserved (`MIDI_SPEC.md` §5.1), but **no code
handles them**: there is no way today to release a stuck held key from a
controller.

---

## 3. The setting

**Proposed.**

| Menu value | Shown | Stored |
|---:|---|---:|
| 0 | `off` | 17 |
| 1 | `glb` | 0 |
| 2..17 | `1`..`16` | 1..16 |
| 18..33 | `p1`..`p16` | 18..33 |

- Helpers in `MidiDefs.h`: `MIDI_TRACK_CHANNEL_POLY_BASE 17u`,
  `midiTrackCh_isPoly(stored)`, `midiTrackCh_channel(stored)` (1..16 for
  both forms, 0 for `glb`/`off`). The two raw readers (`MidiNoteMap.c:339`
  via the settings snapshot, `MidiNoteModes.c:249`) use them.
- `midiNoteMap_settings_t.channel[t]` keeps the raw byte; the struct gains
  no field (stack only).
- Setter clamp and file-parse maximum rise to 33 (`SceneData.c:304`,
  `storageTypes.c:667`); getter returns 0 above 33.
- `PAR_TRACK_MIDI_CHAN` range 0..33; display `p1`..`p16` (3 characters).
- Changing `ch` ends the track's MIDI note (as today) and calls a new
  `midiNoteMode_trackLeft(track)` that unvoices the track's keys and ends
  its hold (§4.6).
- A file written with `p` values is refused by older firmware (no
  backward compatibility).

**Effective channel:** a `pNN` track's effective channel is NN for
CC/NRPN/Learn/PC and TX. It never follows G.

---

## 4. Notes in

### 4.1 Group membership

**Proposed.** Read per message from the active Scene: group(NN) = the
tracks with stored `ch` = 17 + NN, excluding `nte off` tracks (Q8) and arp
tracks (Q9). Voice order is track order. T6 and T7 share slot 5: one voice
(Q6).

### 4.2 The note map

**Proposed.** A new function, not a new resolve output, so every existing
caller keeps its contract:

```c
/* 1 when `channel` has a poly group in this snapshot; *members = track
** mask, *root = the MIDI note that plays the default pitch (Q4). */
uint8_t midiNoteMap_polyGroup(const midiNoteMap_settings_t *s,
                              uint8_t channel, uint8_t *members,
                              uint8_t *root);
```

- `midiNoteMap_resolve()` returns 0 for a note on a channel with a group,
  and never maps a note to a member. Plain-NN and `glb` tracks are
  excluded from NN (Q3).
- `midiNoteMap_effectiveChannel()` returns NN for a member, so
  `midiNoteMap_tracksOnChannel()` (CC/NRPN/PC) includes members.
- `midiNoteMap_inverse()` for a member: channel NN, note
  `root + internal − 63`, 0 when outside 0..127.
- The host test links `MidiNoteMap.c` alone (`MIDI_NOTEMAP_HOST_TEST`), so
  the poly rule is tested without firmware.

### 4.3 The note entry point

**Proposed.** In `midiNotes_handle()`, after the Learn rows and before
`midiNoteMap_resolve()`:

```
if midiNoteMap_polyGroup(map, channel, &members, &root):
    internal = clamp(63 + note - root)
    return on ? midiNoteMode_polyOn(channel, members, internal, note, vel, age)
              : midiNoteMode_polyOff(channel, internal, age)
```

The allocator chooses the voice; the overlay, mute test and LiveRecord
report then run **on the chosen track**, inside `MidiNoteModes`. A note
that resolves to a group is always consumed, even when no voice sounds.

### 4.4 Allocation (`midiNoteMode_polyOn()` / `polyOff()`)

**Proposed**, with existing fields only:

1. **Group:** the group whose `mode == MNM_POLY` and `channel == NN`;
   created at the first key (`members` = the member slots), freed at the
   last key-up.
2. **Key already held:** update `vel`; nothing else.
3. **Free voice:** a member slot whose `voice.group == gi` and that no key
   owns, not muted. Choose the one with the **oldest `voice.age`**
   (wrap-safe: largest `(uint8_t)(midiNoteMode_age − age)`). This is round
   robin with no cursor byte, and it takes the longest-released voice
   first. Stamp `age = ++midiNoteMode_age`.
4. **No free voice (Q1, low-note priority):** find the voiced key with the
   highest pitch. If the new key is lower, steal that voice: old key's
   owner = 0xFF (stays held), new key's owner = the slot. Otherwise the new
   key is held unvoiced (owner 0xFF), consumed, silent.
5. **Trigger:** `midiNoteMode_polyVoice(track, key)`: end the voice's
   previous gesture (§4.5), then mute test, BAR overlay (Q10) or
   `seq_triggerVoiceEx(track, vel, internal, 1, keyHoldFlags)`, **never**
   `SEQ_TRIG_LEGATO`; one LiveRecord report on that track
   (`LIVEREC_KEY_NOTE`, the arrival age).
6. **Note-off:** remove the key. If it owned a voice: end that voice's
   hold (`seq_keyHoldEnd(track)`, `liveRec_gestureRelease(track,
   LIVEREC_KEY_NOTE, age)`, overlay roll end); then, if an unvoiced key is
   still held, the lowest-pitched one takes the voice with a new trigger
   (Q2; age 0, since it is not a fresh arrival). An unvoiced key's note-off
   only removes it.
7. **Track for slot 5:** T6 (Q6).

`midiNoteMode_held[track]` is **not** used by poly tracks: a key's owner,
not a per-track count, decides each voice's key-up (K13).

### 4.5 Steal and the sustain-mode hold

A steal is a new first trigger on a track whose key gesture is still open.
Today a second key on the same track is legato and keeps the hold; for
poly that would be wrong (a different key, not a held-over note). The
steal therefore ends the old gesture first, exactly as its key-up would:
`seq_keyHoldEnd(track)`, `liveRec_gestureRelease(track, LIVEREC_KEY_NOTE,
0)`, then the new trigger opens a new hold. Recording: the stolen note's
step gets its release (R3) at the steal, so the recorded part matches what
was heard (Q20).

### 4.6 Revalidation

`midiNoteMode_service()` gains a POLY branch, every main-loop pass: re-read
group(NN) from the active Scene; a voice whose track left (Scene change,
`ch` edit, arp generator, type change to nothing playable, mute) has its
key unvoiced and its gesture ended (no retrigger elsewhere: Q21); a new
member joins as a free voice; a group with no members frees its keys.
`midiNoteMode_trackLeft(track)` runs the same step at once from the `ch`
commit.

### 4.7 Precedence

`midiNoteMode_trackMode()` returns `MNM_POLY` for a member, after
`MNM_ARP` (Q9) and before `MNM_LAYER4` and `MNM_PARA`. A member Colloid is
never paraphonic; a member Tetrakt plays a normal single (no wide notes).

---

## 5. Menu edits fan out

### 5.1 Where

**Proposed.** One helper used by every fanning path:

```c
/* Slots that an edit of `slot` reaches in the active Scene: bit(slot) plus
** every poly member slot of the same group holding the same type. */
uint8_t midiNoteMode_fanSlots(uint8_t slot);
```

(Pure read of the active Scene's track settings and slot types; lives in
`MidiNoteModes.c` beside the membership rule, so the menu never parses
`ch`.)

### 5.2 Instrument cells (`menu_cellCommitValueEx()`, `menu.c:6162`)

- Compute `fan = midiNoteMode_fanSlots(cell->slot)` once.
- `seq_menuOverrideSet(s, index)` for each slot in `fan`.
- The Scene loop becomes slot × Scene; each store is the existing
  `preset_setInstrumentParameter()` / `preset_setSupplementalParameter()`.
- The `typ` → `osc1_wave` clamp runs per slot. `typ` itself: Q22.
- A bit cell (`bit_plus1`) reads the row mask from the **edited** slot and
  writes that whole row to every slot (members' other bits are overwritten:
  Q23).

### 5.3 Rows with slot-relative meaning (K12)

| Row | Stored meaning | Proposed fan-out |
|---|---|---|
| Velocity target (`INSTRUMENT_BIND_VELOCITY_TARGET`) | A descriptor token on the source slot itself | Copy as is (slot-relative already) |
| LFO destination voice (`_LFO_TARGET_VOICE`, `_VOICE_2`) | An absolute voice number | If it names the edited slot itself, write each member's own slot; otherwise copy as is (Q24) |
| LFO destination parameter (`_LFO_TARGET_PARAM`, `_PARAM_2`) | A descriptor index on the destination voice | Copy as is (paired with the voice row) |

### 5.4 Scene settings and others

`Nvm`, `Nfx`, `Nou`, fader setting: Q7 (recommend fan out, slot × Scene
in the `MENU_CELL_SCENE_SETTING` branch). `7dc` and the Tetrakt T7 decay
layers are slot 5 / track 7 only: never fanned. Effect cells, globals,
track settings, Pattern/step data: never.

### 5.5 Learn delta overlays

A `+`/`−` Learn row (pressure, CC, note, velocity) moves a runtime overlay
on one slot (`instrumentManager_deltaOverlaySet()`), outside the commit.
**Proposed:** in `midiLearn_applySource()`, loop the overlay set and the
R12 over `midiNoteMode_fanSlots(slot)`; the recording call reaches every
member through §6 (one call, the owner rule expands it). Q25.

### 5.6 Display, TX, AutoSave

- The VOICE page shows the viewed slot; a member edit repaints it as
  today. Viewing another member shows the fanned value on its next paint
  (`menu_notifyTargetChanged()` per fanned target, rate-limited).
- TX: the panel hook sends the edited target only (Q13).
- AutoSave: each changed byte marks its own cell, so a fanned edit marks
  up to 6 × as many cells (K3).

---

## 6. Automation recording to all members

### 6.1 The owner track

**Proposed.** One function decides which track's steps hold a target:

```c
/* The track whose steps record `target` in this take: for a voice target of
** a slot that is a poly member in A, the member track playing that slot;
** otherwise rtk. */
static uint8_t liveRec_ownerTrack(uint16_t target);
```

Membership is read from A per call (never cached). Everything that today
says "rtk" for a target says `liveRec_ownerTrack(target)`.

### 6.2 Expansion at the edit

`liveRec_paramIn(target9)` and `liveRec_paramValueIn(target9, v)`: if the
target's slot is a member, loop `midiNoteMode_fanSlots(slot)` and run the
existing body once per translated target
`instrumentParam_make(s, instrumentParam_local(target9))`. Each pass sets
that target's latch/dirty bit and writes the first change into **its owner
track's** live step (`liveRec_writeCurrentValue(track, step, target)`,
the track argument added). Ownership (`liveRec_targetOwned()`) is tested per
translated target: a member that plays another Scene than T, or holds
another type, is skipped (counted drop, cause 2).

### 6.3 Step boundaries for every owner

- **TIM3:** `seq_recTrack` (1 B) becomes `seq_recTrackMask` (1 B, bit per
  track); `seq_recRingPush()` tests the bit. `seq_setRecordTarget(track,
  writing)` becomes `seq_setRecordTracks(mask, writing)`.
  `liveRec_service()` publishes bit(rtk) | the member tracks of every
  group that has a latched or dirty target, else bit(rtk).
- **Ring capacity:** 16 entries drained at 500 Hz. Six tracks at a fast
  scale (Est. 1/64 at 300 BPM ≈ 20 steps/s/track → 120/s, ≈ 0.25 entries
  per 2 ms drain): ample. Overflow is already counted (DEV, cause 5).
- **Drain:** `liveRec_writePendingFirst(track, step)` runs for any track in
  the mask whose step was unknown, writing only targets it owns.
- **Step end:** `liveRec_stepEnd(track, …)` runs for any track in the mask
  and processes only targets with `liveRec_ownerTrack(target) == track`;
  "own Instrument" becomes "the target's slot is this track's slot".
  Effect and Scene targets stay rtk's.
- **Cost:** a step end scans 512 target bits and reads one step's
  automation; up to 6 × as many step ends (Est. well under 1 % of a
  foreground pass at 120 step ends/s; to be measured in P6).

### 6.4 Playback filter

- Latch filter: per target, any owner track (`sequencer.c:5028–5031`):
  works unchanged for translated targets.
- Erase filter: `seq_filterEraseTrack` (1 B) becomes a track mask (1 B);
  the TIM3 tests at `:5034` and `:5892` test the bit. Knob erase on a
  member erases every translated target (Q14).

### 6.5 Target Scene and takes

- T stays P(rtk), one Pattern Stack override. A member whose played Scene
  is not T is not written (existing ownership rule).
- Changing the active track between members changes rtk and starts a new
  take (existing rule); latched member targets are cleared with it (K15).

### 6.6 Notes

Unchanged: `liveRec_triggerIn()` records on the track the key triggered.

---

## 7. Other paths

| Path | Proposal |
|---|---|
| **CC / NRPN on NN** | Members are on NN (§4.2), so their slot IDs are accepted; the write fans out. A controller that sends the same parameter to every member slot produces N × N stores, last value wins (harmless). |
| **CC1 on NN** | Addresses that track's voice Morph; fans out with `Nvm` (Q7). |
| **PC on NN** | Already changes every track on NN; unchanged. |
| **CC123 / CC120 on NN** | New: release every key of the group (Q19, K4). On other channels: unchanged (ignored). |
| **MIDI out** | `midiNoteMap_inverse()` per member; TX note-off per track as today. Duplicate pitches on NN: K14, Q26. |
| **Pattern hits on a member** | The Pattern retriggers the voice; the key keeps its ownership (Q15). |
| **Scene change / transport** | §4.6; Stop unchanged. |
| **Chromatic keyboard (S102)** | On a member, the keyboard plays the group (`midiNoteMode_noteOn()` → poly path); the note-watch pulse follows the voice that played. |
| **Omni (S104)** | Q11. |
| **BAR overlay** | Q10. |

---

## 8. RAM, CPU, flash

| Item | Bytes | Note |
|---|---:|---|
| Poly groups and voices | 0 | Existing pools (§2.3) |
| Round robin | 0 | Oldest `voice.age` (§4.4 step 3) |
| `seq_recTrack` → mask | 0 | Same byte, new meaning |
| `seq_filterEraseTrack` → mask | 0 | Same byte |
| LiveRecord owner | 0 | Computed per call |
| **Total new** | **0 (Est.)** | Any change in P2–P4 that needs a byte comes back for sign-off |

- **CPU:** no DSP change, no ITCM. Foreground per note-on: ≤ 128 key scan
  + ≤ 6 voice scan (as PARA). Per knob step: ≤ 6 × (Scenes in mask)
  stores, ≤ 6 runtime applies (active Scene only), ≤ 6 × AutoSave marks.
  Per step end: ≤ 6 × today's step-end scan.
- **Flash (Est.):** 5–8 KB (map rule, allocator and revalidation, fan-out
  helper and loops, Learn loop, LiveRecord owner rule, TIM3 mask, CC123,
  menu names). Headroom 21,884 B after S106.

---

## 9. Risks (deep dive)

Each risk: **where** (code), **failure** (concrete), **likelihood /
impact**, **mitigation**, **proof** (host law, break build or hardware
test, §10–§11).

### K1 — LiveRecord rework (High / High)

- **Where:** §2.7: the step-end gate (`LiveRecord.c:1005`), the
  first-change write (`:943`), pending first (`:974`, `:457`), the shared
  bitmaps, TIM3 ring push (`sequencer.c:1508`).
- **Failures:**
  1. **Dirty bits cleared on the wrong track's step end.** Today rtk's step
     end clears every dirty bit. With members on different grids (T1 16
     steps at 1/16, T2 12 steps at 1/16t), a member target's bit would be
     cleared at rtk's boundary, so a second edit inside T2's step writes
     again, or one at T2's next step is skipped.
  2. **LATCH clears a member's lane on rtk.** rtk's step end clears every
     latched target that is "not own" and present on rtk's step. Without the
     owner rule, a member target (slot 2) recorded earlier onto T1's steps
     would be erased, and T2's steps never re-stamped.
  3. **Missing step boundaries.** TIM3 pushes only rtk's boundaries, so
     members have no known step: first changes wait forever (dirty with
     no step), LATCH re-stamp never runs.
  4. **TIM3/foreground race** on the widened `seq_recTrackMask`: a
     non-atomic publish would drop or duplicate entries.
- **Mitigation:** the owner function (§6.1) is the single rule; every
  rtk use for a target routes through it; mask is one byte (single-copy
  atomic, as today's `seq_recTrack`); step end filters by owner.
- **Proof:** a LiveRecord host harness (new; see P4) with two tracks on
  different scales: laws LR-POLY1..8 (§10 P4); break build
  `liverec_break_owner` (`liveRec_ownerTrack()` returns rtk) must fail
  LR-POLY2/3/5; hardware test H9–H12.

### K2 — Mixed instrument types in a group (Medium / High)

- **Where:** voice targets are descriptor indices (`MIDI_SPEC.md` §5.4,
  instrument-agnostic).
- **Failure:** T1 Colloid, T2 Drum, both `p3`: turning Colloid row 12
  (filter) would write Drum row 12 (a different parameter) at the same byte.
  `col` vs `clx` share a descriptor array but `clx` has 4 more rows, so a
  Basic edit is safe and an Advanced-only row has no Basic counterpart.
- **Mitigation:** same-exact-type only (`midiNoteMode_fanSlots()`), Q5.
  Recording uses the same helper, so it can never write a different type.
- **Proof:** NM-POLY-FAN2 (a Drum member is skipped); hardware H6.

### K3 — Fan-out cost per knob step (Medium / Medium)

- **Where:** `menu_cellCommitValueEx()` Scene loop; each
  `preset_setInstrumentParameter()` compares, stores, marks AutoSave and, on
  the active Scene, applies the parameter at the resolved Morph amount.
- **Failure:** a pot sweep with 16 Scenes in the edit mask and 6 members:
  96 stores and 6 runtime applies per pot step, at the pot read rate. With
  the render at 96–97 % (S101) the menu lags, or the knob repaint
  coalescing drops intermediate values. The AutoSave Scene drain grows by
  up to 6 × marked cells (designed against the 5 s deadline).
- **Mitigation:** none needed in design if the measurement passes; if it
  fails, fan out the runtime apply at once and the non-active Scenes' stores
  on the next passes (bounded per pass), never dropping the last value.
- **Proof:** P6 measurement: the `cpu` widget and DWT probe
  (`DEV_MODE_LOGGING`) during a pot sweep, 6 members × 16-Scene mask;
  AutoSave drain time after the sweep (trace).

### K4 — Stuck voices (Medium / High)

- **Where:** a key is freed only by its note-off or revalidation.
- **Failures:** cable pulled mid-chord; the controller switches channel
  with keys down; Omni re-latch; a Bank load that drops note messages
  (§10 of MIDI_SPEC drops all but notes and some CCs, so note-offs pass);
  host USB reset. One lost note-off holds one voice forever; a few fill the
  group and every new note is unvoiced (silent).
- **Mitigation:** CC123/CC120 on NN release the group (new; nothing handles
  them today, §2.9); revalidation frees keys of tracks that left; Stop does
  **not** free keys (a held chord survives transport) — Q19 asks whether it
  should; a sustain-mode Colloid voice is audibly stuck, other types only
  lose allocation.
- **Proof:** NM-POLY-CC123, NM-POLY-REVAL1..3; hardware H7.

### K5 — T6/T7 share slot 5 (Low / Medium)

- **Where:** `midiNoteMode_slotOf()`; pools indexed by slot; recording and
  TX by track.
- **Failure:** both members → the allocator sees two voices, triggers T6
  and T7 on the same slot, the second cuts the first; the key-up of one
  ends the other's hold.
- **Mitigation:** the voice is the slot; T6 is the slot's track (Q6); T7's
  membership only adds it to fan-out/recording, not to the voice pool.
- **Proof:** NM-POLY-HH.

### K6 — R12 ends at every note (Low / Medium, by design)

- **Where:** S081 §5.8: every live press resets the voice and ends its R12
  override.
- **Failure:** the user turns a knob while playing chords; each new note
  on a voice re-enables that voice's step automation of the same parameter,
  so the knob seems to work on some voices and not others.
- **Mitigation:** none without changing a binding rule; document it. In
  LATCH, the latch filter hides stored automation of latched targets, so
  recording is unaffected.
- **Proof:** hardware H8 (observe and accept).

### K7 — Pattern + live collisions (Medium / Low)

- **Where:** a Pattern hit on a member calls `seq_triggerVoiceEx()`, which
  drops queued triggers and retriggers.
- **Failure:** a sequenced drum part on T2 while T2 holds a live chord
  note: the note is cut each step; the allocator still lists the key as
  voiced, so it is not given another voice.
- **Mitigation:** Q15 (recommend accept); optional later: Pattern hit
  marks the voice's key stolen and re-voices it elsewhere.
- **Proof:** hardware H13.

### K8 — Small groups cut notes (Low / Low)

Two or three voices with a pad: the 4th note steals (low-note priority
drops high notes). Expected behaviour; documented in the manual entry.

### K9 — Alkaline slide and legato (Low / Low)

Slide and legato are per track; poly spreads keys over tracks, so an
Alkaline member never slides. `SEQ_TRIG_LEGATO` is never set on a poly
trigger (§4.4 step 5). Documented.

### K10 — Binding rules change wording (Low / Medium)

`MIDI_SPEC.md` §19: "Note-mode selection is automatic … there is no user
setting (S096 P3e)" and "one note triggers at most one voice" (still true,
per note). Both need rewording by you (§14); the code comment in
`MidiNoteModes.h` that `MNM_POLY` is never returned changes with P2.

### K11 — Host coverage (Medium / Medium)

`notemode_test.c` and `notemap_test.c` cover the existing modes; there is
**no LiveRecord host harness** today (the existing laws stop at
`liveRec_triggerIn()`, stubbed). P4 needs one, linking `LiveRecord.c` with
the Pattern service, sequencer capture and menu stubbed. **Est.** the
largest test-writing item.

### K12 — Slot-relative rows in fan-out (Medium / High) — new

- **Where:** `INSTRUMENT_BIND_LFO_TARGET_VOICE(_2)` stores an absolute
  voice number (`InstrumentManager.h:182`, `:193`).
- **Failure:** T1's LFO modulates its own filter (voice 1). Fanned as a
  plain byte, T2's LFO now modulates **voice 1's** filter: T1 gets two
  LFOs, T2 none.
- **Mitigation:** §5.3 translation (own voice → each member's own voice).
- **Proof:** NM-POLY-FAN4 (menu-side law, host harness of the fan helper
  with descriptor stubs) and hardware H6.

### K13 — Holds and counts across steals (Medium / High) — new

- **Where:** `midiNoteMode_held[track]`, `seq_keyHold*()`,
  `liveRec_gestureRelease()` are per track; normal-mode note-on sets
  `SEQ_TRIG_LEGATO` when a key of the track is already down.
- **Failures:** if poly reused the normal path: a steal on a Colloid
  sustain-mode voice would be legato (the new note keeps the old
  envelopes); the stolen key's later note-off would decrement the track's
  count and end the **new** note's hold; LiveRecord would record s-l.
- **Mitigation:** poly owns its gesture lifecycle (§4.4–§4.5): ownership by
  key, explicit end-before-steal, no held count, never legato.
- **Proof:** NM-POLY-STEAL2/3, NM-POLY-HOLD1/2; break build
  `notemode_break_polysteal` (remove the end-before-steal call) must fail
  them.

### K14 — Duplicate pitches on TX (Low / Medium) — new

- **Where:** `midiOut_trackNoteOn()` keeps one note per track.
- **Failure:** the Pattern plays C3 on T1 and T2 (both `p3`) on the same
  step: two note-ons of C3 on channel 3; T1's next trigger sends C3 off,
  which ends T2's C3 on the receiving synth.
- **Mitigation:** Q26 (recommend accept: standard MIDI behaviour for
  unison on one channel); or skip TX of a pitch already sounding on NN.

### K15 — Take boundaries when moving between members (Low / Medium) — new

- **Where:** `liveRec_onActiveTrackChanged()` → `liveRec_newTake()`.
- **Failure:** in LATCH, the user selects T1, latches cutoff (fanned to
  T1–T3), then selects T2 to see its page: new take, every latch cleared;
  the lanes stop re-stamping. Correct by today's rule, surprising in poly.
- **Mitigation:** Q12 extension: a move between members of the same group
  could keep the take. Recommend keep today's rule for revision 1 of the
  code.

---

## 10. Implementation plan

Order: P0 → P1 → P2 → P3 → P4 → P5 → P6. P2 and P3 can swap; P4 needs P3's
helper. Each phase builds (`make all && make img`), passes
`make -C tools/midi_test run`, and passes its own laws and break builds
before the next starts. No phase edits `MEMORY.md` or `knowledge_files/`.

### P0 — Answers (no code)

Answer §13. Blocking map: P1 needs Q16; P2 needs Q1–Q4, Q6, Q8–Q11, Q19–Q21,
Q26; P3 needs Q5, Q7, Q13, Q17, Q22–Q25; P4 needs Q12, Q14; P5 needs Q15.

### P1 — Setting and storage

| Step | File / function | Change |
|---|---|---|
| 1.1 | `MidiDefs.h` | `MIDI_TRACK_CHANNEL_POLY_BASE`, `midiTrackCh_isPoly()`, `midiTrackCh_channel()` (static inline, comment block) |
| 1.2 | `SceneData.c:289`, `:362` | Clamp/return up to 33 |
| 1.3 | `storageTypes.c:667` | Parse maximum 33 |
| 1.4 | `menu.c:1317`, `:7427`, `:7460`, `:21572`, `menu_clampCellValue()` | Range 0..33, names `p1`..`p16`, conversion |
| 1.5 | `MidiNoteMap.c` (`midiNoteMap_effectiveChannel()`), `MidiNoteModes.c:249` | Effective channel NN for `pNN` (no poly notes yet: `resolve()` treats members as plain NN until P2) |

**Laws:** NM-MAP-P1 (stored 18..33 ↔ menu 18..33 ↔ channel 1..16, both
directions); NM-MAP-P2 (`effectiveChannel()` = NN; `tracksOnChannel(NN)`
includes members). **Hardware:** H1 (set, save Scene, reload, AutoSave
restore after power cycle).

### P2 — Note map and allocator

| Step | File / function | Change |
|---|---|---|
| 2.1 | `MidiNoteMap.c/h` | `midiNoteMap_polyGroup()`; `resolve()` excludes channels with a group and members; `inverse()` for members |
| 2.2 | `MidiNoteModes.h/.c` | `MNM_POLY` returned by `trackMode()` (precedence §4.7); `midiNoteMode_polyOn()`, `polyOff()`, `polyVoice()`, `trackLeft()`, `releaseChannel(ch)`; POLY branch in `service()`; header comment updated |
| 2.3 | `MidiNotes.c:125` | Poly dispatch before `resolve()` (§4.3); Omni (Q11) |
| 2.4 | `MidiControl.c` (`midiControl_handleCc()`) | CC123/CC120 on a poly channel → `midiNoteMode_releaseChannel()` (consumed) |
| 2.5 | `menu.c:21572` | `ch` change calls `midiNoteMode_trackLeft()` |
| 2.6 | `buttonHandler.c:1806` | Chromatic keyboard on a member enters the poly path |

**Laws** (`notemap_test.c`, `notemode_test.c`, host stand-ins extended in
`notemode_host.h`):
- NM-POLY-MAP1: a note on NN with a group never resolves to a track;
  plain-NN tracks get no notes; G stripe unaffected.
- NM-POLY-MAP2: `inverse()` of each member round-trips through
  `polyGroup()` + root.
- NM-POLY-RR1: four keys, four free voices → four distinct tracks in round
  robin order; release and re-press → the longest-free voice first.
- NM-POLY-RR2: `midiNoteMode_age` wrap (255 → 0) keeps the order.
- NM-POLY-STEAL1: all voices held, a lower key steals the highest voice; a
  higher key is held unvoiced, silent, consumed.
- NM-POLY-STEAL2: a steal ends the stolen gesture (key-hold end and
  `liveRec_gestureRelease` called) **before** the new trigger, and the new
  trigger has no `SEQ_TRIG_LEGATO`.
- NM-POLY-STEAL3: the stolen key's later note-off does not touch the
  voice's new note.
- NM-POLY-REVOICE: a voiced key-up with an unvoiced key held retriggers the
  lowest unvoiced key on that voice (Q2).
- NM-POLY-HOLD1/2: each voice's key-up ends only its own hold.
- NM-POLY-MUTE: a muted member is skipped; unmuting adds it.
- NM-POLY-HH: T6 + T7 members count as one voice (slot 5), played as T6.
- NM-POLY-REVAL1..3: Scene change removing a member, `ch` edit, arp
  generator on a member: keys unvoiced, gestures ended, no retrigger.
- NM-POLY-CC123: every key released, every gesture ended, group freed.
- NM-POLY-PREC: arp beats poly; poly beats layer4 and para.

**Break builds:** `notemode_break_polysteal` (remove the end-before-steal
call; must fail STEAL2/3); `notemode_break_polyrr` (choose the newest
`age`; must fail RR1). Each with the sed-applied check, as the existing
break builds.

**Hardware:** H2–H5, H7, H14–H16.

### P3 — Menu and MIDI fan-out

| Step | File / function | Change |
|---|---|---|
| 3.1 | `MidiNoteModes.c/h` | `midiNoteMode_fanSlots(slot)` (same exact type, active Scene) |
| 3.2 | `menu.c:6162` Instrument branch | slot × Scene loop, R12 per slot, `osc1_wave` clamp per slot, bit cells (Q23), LFO voice translation (§5.3) |
| 3.3 | `menu.c` Scene-setting branch | Per Q7 |
| 3.4 | `MidiLearn.c:393–406` | Delta overlay + R12 per fanned slot (Q25) |
| 3.5 | `menu.c` repaint | `menu_notifyTargetChanged()` for each fanned target |

**Laws:** a host harness for `midiNoteMode_fanSlots()` in
`notemode_test.c` (pure): NM-POLY-FAN1 (members of the same type, the
edited slot always included); NM-POLY-FAN2 (a different type, including
`col` vs `clx`, is skipped); NM-POLY-FAN3 (non-members: bit(slot) only).
The menu loop and LFO translation have no host harness today: covered by
hardware H6 and a DEV trace count of stores per commit.

**Hardware:** H6, H8.

### P4 — LiveRecord

| Step | File / function | Change |
|---|---|---|
| 4.1 | `sequencer.c/h` | `seq_recTrack` → `seq_recTrackMask`; `seq_setRecordTarget()` → `seq_setRecordTracks(mask, writing)`; ring push tests the bit; `seq_filterEraseTrack` → mask, both TIM3 tests updated; comment blocks on each (TIM3-visible, single byte) |
| 4.2 | `LiveRecord.c` | `liveRec_ownerTrack()`; `liveRec_paramIn()` / `paramValueIn()` expansion (§6.2); `liveRec_writeCurrentValue(track, step, target)`; `writePendingFirst(track, step)` filtered by owner; `liveRec_stepEnd()` gate by mask and filter by owner; `liveRec_isOwnInstrument()` per track; `liveRec_service()` publishes the mask; `liveRec_eraseParam()` expansion (Q14) |
| 4.3 | `tools/midi_test/` (or `tools/dsp_test/modules/`) | New LiveRecord host harness with stubs for `patSvc_*`, `pat_*`, `seq_captureTrackTime()`, `seq_takeRecBoundary()`, menu hooks |

**Laws:**
- LR-POLY1: an edit of a member target with three members marks three
  targets latched/dirty and writes three first changes, each on its own
  track's live step.
- LR-POLY2: members on different step grids: each dirty bit clears at its
  own track's step end, never at rtk's.
- LR-POLY3: LATCH re-stamps each member's own target on its own fired
  steps and does not clear member targets on rtk's steps.
- LR-POLY4: a member playing a Scene other than T is not written (drop
  cause 2).
- LR-POLY5: pending first writes go to each member's first known step.
- LR-POLY6: erase on a member removes every translated target on its
  owner's steps only.
- LR-POLY7: non-member targets keep today's behaviour bit for bit (the
  existing LATCH/OVERDUB table, `PERFORMANCE_RECORD_SPEC.md` §3.9).
- LR-POLY8: the published mask equals bit(rtk) when no group has a
  latched or dirty target.

**Break build:** `liverec_break_owner` (`liveRec_ownerTrack()` returns
rtk) must fail LR-POLY1/2/3/5.

**Hardware:** H9–H12.

### P5 — Edges

| Step | Item |
|---|---|
| 5.1 | TX duplicate pitch rule (Q26) in `MidiOut.c` |
| 5.2 | BAR overlay on poly (Q10): overlay start/end via `buttonHandler_overlayMidiNoteOn()` / `…Off()` on the chosen track |
| 5.3 | Pattern collision rule (Q15) if not "accept" |
| 5.4 | Take rule between members (K15) if changed |

**Hardware:** H13, H17, H18.

### P6 — Measurement and regression

- Flash (`link_budget.py`, warns under 16 KiB); record the image size.
- K3: `cpu` widget and DWT cycle probe during a pot sweep with 6 members ×
  16-Scene mask; AutoSave drain completion (trace).
- Step-end cost: DWT around `liveRec_drainRing()` with 6 owner tracks at
  1/64.
- Full existing suites: `make -C tools/midi_test run`, the S106 P4 baseline
  (`tools/dsp_test/baselines/s106p4/midi_suite.txt`).
- Hardware regression list `MIDI_SPEC.md` §17.2 (normal, layer4, para,
  arp, Omni unaffected).

---

## 11. Hardware tests

| # | Test | Pass |
|---|---|---|
| H1 | Set T1–T4 `p3`; save Scene; reload; power cycle | `p3` shown on all four after each |
| H2 | 4 members, play a 4-note chord, then single notes | One note per track; round robin across T1..T4 |
| H3 | 3 members, hold 4 notes low→high | Highest note not heard; release one → it sounds (Q2) |
| H4 | 3 members, hold 3, press a lower note | Highest voice is stolen and plays the new note |
| H5 | Colloid sustain-mode members, hold chord, release one key at a time | Each voice releases at its own key-up; no legato on a steal |
| H6 | Mixed group (Colloid ×2, Drum ×1): turn filter on Colloid T1; LFO own-voice target | Both Colloids move; Drum unchanged; each Colloid's LFO modulates itself |
| H7 | Hold a chord, pull the cable, send CC123 | Voices stay held until CC123, then free |
| H8 | Step automation on members' cutoff; turn the knob while playing chords | Observe K6; accepted or not |
| H9 | LATCH on T1 (member), turn cutoff, run 2 bars | Each member's steps get its own cutoff lane; underline on each |
| H10 | Members with different `len`/`scl` | Each lane follows its own steps; no double writes |
| H11 | OVERDUB on a member | Dirty-only writes on each member |
| H12 | Knob erase on a member | Lane erased on every member, nothing on non-members |
| H13 | Pattern hits on a member while holding a chord | Accepted behaviour per Q15 |
| H14 | Scene change mid-chord where a member leaves | Its note ends; no hang; others keep sounding |
| H15 | Chromatic keyboard on a member track | Plays the group |
| H16 | Two groups `p1` and `p2` at once, plus a plain `glb` stripe on G | No cross-talk |
| H17 | BAR overlay `>` on, chord on NN | Rolls per voice (Q10) |
| H18 | TX to an external synth on NN, sequenced unison | Behaviour per Q26 |

---

## 12. Ambiguities in the request

| # | Phrase | Readings |
|---|---|---|
| **A1** | "lowest priority with round-robin" | (a) **low-note priority**: when voices run out the lowest held notes keep sounding (this draft); (b) steal the oldest note; (c) round robin among free voices only, and the new note is dropped when all are busy. |
| **A2** | "respond collectively to midi input" | Notes only, or also CC/NRPN/Learn/pressure, PC (already collective), CC1 Morph. |
| **A3** | "Menu edits should fan out" | Instrument parameters only, or also per-voice Scene settings, track settings, step edits, Instrument Loads, Copy/Clear. |
| **A4** | "automation should record to all tracks" | Each member gets **its own slot's** parameter on **its own** steps (this draft), or every member's steps get the **edited slot's** target (one lane copied N times; plays back on one slot only, so it would not work). |
| **A5** | "notes are recorded only to tracks on which they trigger" | Clear for first triggers; unclear for re-voiced keys and for the stolen note's recorded length. |
| **A6** | `pNN` vs plain `NN` | Whether a channel can hold both, and which takes notes. |

---

## 13. Open questions

Answer "as recommended" or give another.

| # | Question | Recommendation |
|---|---|---|
| **Q1** | Steal rule when every voice holds a key (A1). | Low-note priority (§4.4 step 4). |
| **Q2** | When a voice frees and an unvoiced key is held, retrigger it? | Yes, lowest pitch first, at its stored velocity; recorded like any trigger. |
| **Q3** | Plain `NN` / `glb` tracks on a channel with a `pNN` group: notes? | No; they keep CC/NRPN/PC. |
| **Q4** | Pitch root. | The lowest member's `nte` if set; `nte on` → MIDI note 63 plays the default pitch. |
| **Q5** | Fan-out across types. | Same exact type only (`col` ≠ `clx`); skipped members silently. |
| **Q6** | T6 and T7 both members. | One voice (slot 5), played as T6; T7 still fans out and records. |
| **Q7** | Fan-out scope (A3). | Instrument parameters, `Nvm`, `Nfx`, `Nou`, fader. Not: track settings, Pattern/step data, Loads, Copy/Clear. |
| **Q8** | A `pNN` track with `nte off`. | Member for fan-out and recording; not a voice. |
| **Q9** | A member with the arp generator. | Arp wins; it leaves the voice pool. |
| **Q10** | BAR overlay on: a note on NN. | The allocator picks the voice; the overlay action plays on it; a roll holds the voice until its note-off. |
| **Q11** | Omni on a selected member. | Omni plays the whole group. |
| **Q12** | Recording when rtk is not a member but the edited slot is. | Write to the members (owner rule). |
| **Q13** | TX of a fanned edit. | Edited target only. |
| **Q14** | Live erase on a member's parameter. | Every member. |
| **Q15** | Pattern hit on a voice a key holds. | Pattern wins; ownership kept; no retrigger after. |
| **Q16** | UI feedback for members. | `pNN` in `ch` only. |
| **Q17** | Edit mask with Scenes where the slot is not a member. | Membership from the active Scene, applied to all masked Scenes. |
| **Q18** | Group size and count. | No limit beyond 6 slots; several groups at once. |
| **Q19** | CC123/CC120; and should Stop free held keys? | Handle both CCs on poly channels; Stop does not free keys. |
| **Q20** *(new)* | A stolen note's recording. | Its hold ends at the steal (release written then). |
| **Q21** *(new)* | A member leaves while voiced: move its key to another voice? | No: the key goes unvoiced and is re-voiced only by Q2. |
| **Q22** *(new)* | `typ` (oscillator type) fans out? | Yes, with the `osc1_wave` clamp per slot. (Instrument **type** never: only by Load.) |
| **Q23** *(new)* | Bit cells (whole row written). | Write the edited slot's whole row to every member. |
| **Q24** *(new)* | LFO destination voice. | Own voice → each member's own voice; any other voice copied as is. |
| **Q25** *(new)* | Learn `+`/`−` delta overlays (pressure etc.). | Fan out to every member, with R12 per slot. |
| **Q26** *(new)* | TX of the same pitch from two members on NN. | Accept (standard unison behaviour). |

---

## 14. Statements this change makes out of date (for you to act on)

- `MIDI_SPEC.md`: §1 (Track channel), §2.2 (values, stored values,
  effects), §4.1 (new rule ahead of rule 1), §4.3 (poly), §5.1/§5.6
  (CC120/123 now handled on poly channels; fan-out scope of a MIDI write),
  §13.12 (POLY no longer reserved), §14.1 (track `ch` conversion), §14.2
  (`seq_setRecordTracks()`), §17.2 (new hardware tests), §18 (pool use),
  §19 (automatic note-mode wording), §20 (new decision row).
- `PERFORMANCE_RECORD_SPEC.md` §3.2–§3.4, §3.8–§3.10 (owner track per
  target; members written at their own steps).
- `PATTERN_DYNAMIC_STACK.md` §6.7 (the ring's track mask).
- `MENU_UI_SPEC.md`: the STEP track settings `ch` value list; the edit
  fan-out across slots.
- `MEMORY.md` §MIDI / Clock Reminders: "Track `ch`/`nte` (S083)" stored
  range 0..17 → 0..33; "Note modes" bullet (add poly).
