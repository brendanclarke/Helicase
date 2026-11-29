# S106 P3 — The arpeggiator generator on a track sustain: the plan

**Date:** 2026-11-29. **Branch:** `dev-ph7-alkaline`. **Base:** `adfdb720` (tracked source as at
`1d2e42ca`; both S106 implementation runs are reverted).
**Status:** plan only. P3 has no code.

**Phases:**
- **P3 (this document):** the behaviour, the design and the order for both features, and your
  answers to §12.
- **P4:** the step specials `sus`, `leg`, `s-l` and `rel`, the ninth track setting `sus`
  (sustain mode), and their live recording. P4 runs a deep dive, writes a schedule,
  implements it, and ends with your hardware test.
  - **Now planned in `S106_P4_SUS_LEG_REL.md` (2026-11-29).** That document supersedes §3–§7
    here, and adds your label changes: `rol` → `rlt` "Step" "Roll/Trg", and `fil` → `len`
    "Step" "% Length".
  - P5 (§8) is re-evaluated after P4's hardware test.
- **P5:** the generator and the arpeggiator, built on P4. It starts with its own deep dive
  (§8.10).

**What this plan replaces:**
- In `S106_P2_GENERATORS_ARP_CORRECT_IMPLEMENTATION.md`:
  - G5/G34 (four lanes per track);
  - the arp field table G23–G28 and its `stp` field;
  - OD5 (packing) and OD8 (`leg`/`sus` inputs).
- In `DRAFT_SEQ_SUS_LEGATO_SPECIAL_VALS.md`: §1–§3 (the values and G35–G40). §3–§4 below replace
  them.
- The P1 plan (revision 5) remains the behaviour reference for anything not restated here,
  through P2 §2.

**Treat the earlier documents as suspect.** The P1 plan, the P2 plan and the draft were all
written before two runs broke their gates. Every fact below was re-read from the tree for this
plan. P4's deep dive re-checks the line numbers against its own base.

**Labels:**
- **Code:** read from the tree for this plan, with a location (base `adfdb720`).
- **Measured:** taken from a build, with the source of the number.
- **Est.:** an estimate, with its basis.
- **Verify:** for P4's deep dive. It is used only where the work is a full enumeration the dive
  owns.
- **Proposal:** a behaviour this plan proposes, waiting for your answer in §12.

**Binding rules that apply** (`MEMORY.md`):
- any RAM growth needs your sign-off (§5.1);
- no per-sample DSP cost increase, and per-block work counts (S089 P2, S093);
- the TIM3 order and the step-reset rule do not change;
- no backward compatibility;
- automation priority is unchanged;
- no step edits `MEMORY.md` or `knowledge_files/` (§11 lists what goes out of date).

---

## 0. Summary

- **Sustain first.** P4 builds four roll values (`sus` 10, `leg` 11, `s-l` 12, `rel` 13), a
  per-track sustain mode, and live recording of held notes. The arp then uses a recorded
  `sus`…`rel` span as its gate, so its step-length field goes.
- **The hold reuses the Colloid gate that already exists.**
  - Today a Colloid note holds while `held = susEff || gateLeft > 0`
    (`ColloidVoice.c:1435–1437`). A first trigger sets `gateLeft` to one step.
  - A `sus` trigger passes an open gate instead of the step length.
  - `rel` closes it through the existing release request (`instrumentManager_requestGateRelease()`).
  - Your rule "release only if neither shows a sustain" (D7) is then the existing `||`.
  - The render path gets no new per-block code and no new state (§4.3).
- **Legato** skips the three envelope-stage writes of a Colloid trigger. The flags ride in
  spare bits of the trigger's `layers` byte, which Tetrakt reads only in bits 0..3.
- **The track setting `sus`** is a third per-track mask in the Pattern region, beside `lop`
  and `rmp`, and the same touch points as theirs (+17 B). It sits on a third screen of the
  STEP track-settings page.
- **Recording** reuses live record's held-roll span machinery and its single release entry
  point. MIDI normal mode gains a held-key count (+7 B).
- **P4 cost (Est.):** RAM ≈ +25 B; flash ≈ +2.1..3.4 KB; no per-sample or per-block change.
  The budget is proposed in §5.2.
- **The arp (P5):**
  - five lanes per track: `in1`, `in2`, `in3` (one bipolar lane each), `oct`+`nln`, and
    `dir`+`vel`;
  - no field spans two lanes;
  - the window is the input note's own gate.
- **Five lanes need 35 Scene target IDs.** Shuffle (7) and audio out `1ou`..`6ou` (6) become
  non-automatable (decided 2026-11-29). With the 22 free IDs that gives exactly 35.

---

## 1. Your decisions (2026-11-29) and what follows from each

| # | Decision | What follows |
|---|---|---|
| D1 | Audio out (`1ou`..`6ou`) becomes non-automatable; this gives the generator five automatable parameters. (Your first note said fader mode, which has no target row, §2.1; corrected to audio out on 2026-11-29) | 22 free + 7 shuffle + 6 audio out = 35 = 7 × 5 IDs, exactly. The audio-out setting itself stays (§8.7; ID layout Q-B2) |
| D2 | The arp's step length is not automatable. The gate is a note-on/note-off special on the track itself | `stp` is removed. The arp window runs from a `sus`/`s-l` input step to its `rel` (§8.3) |
| D3 | A ninth track setting `sus` (sustain mode): default `off`, set `on` when the track's generator is set to the arp | §3.6 (storage, cell) in P4; the auto-on lands in P5 (§8.9, Q-B8) |
| D4 | With sustain mode on, a note recorded by MIDI, the PERF overlay (non-roll), or chromatic mode that is held longer than one step is recorded with `sus`, and a `rel` is recorded when everything is released | §3.7 |
| D5 | Four new values under roll: `sus`, `leg`, `s-l`, `rel` | §3.1 |
| D6 | `rel` releases at the end of its step and respects note length | `rel`'s `fil` is the release point within the step; `fil` 100 = the step's end (§3.2) |
| D7 | Colloid releases a note only if neither its own sustain row nor the sustain special shows a sustain | Falls out of the existing gate test (§3.4) |
| D8 | Arp: 7 fields in 5 lanes. Three bipolar full-range intervals, one lane each; `oct` (3 bits) + `nln` (4); `dir` (3) + `vel` (4). Octave and direction grow to 8 options each | §8.1–§8.2 |
| D9 | P3 is a plan with no code; P4 is sustain/release/legato and a hardware test; P5 is the generator | §6, §8 |

---

## 2. What exists (Code)

### 2.1 Scene targets

- **Table and assert:** `SceneModTargets.c:20–165` has 42 rows; ID = 384 + index. The assert
  `SCENE_MOD_TARGET_COUNT <= 64` is at `:167`, so 22 IDs are free.
- **Rows that could be removed:**
  - **Audio out** `1ou`..`6ou`: rows 8..13, IDs 392..397 (`:59–76`), `KIND_AUDIO_OUT`. The
    values 0..5 are St1 St2 L1 R1 L2 R2 (`outputNames`, `MenuText.h:484`).
  - **Shuffle** `1sh`..`7sh`: rows 35..41, IDs 419..425 (`:150–163`).
- **Fader mode is already excluded.** `fader_setting[6]` (`SceneData.h:213–227`,
  pre/pst/fx/xfd) has no row. `va_sceneSearchBitForCell()` (`menu.c:2508`) returns 0 for it
  ("fader mode and malformed/non-Scene cells").
- **Users of the audio-out kind**, which change if the rows go:
  - `MidiControl.c:129`, `:244`;
  - `sequencer.c:1649`, `:1825`, `:4121`;
  - `LiveRecord.c:654`;
  - `InstrumentManager.c:2405`;
  - `copyOps.c:461`;
  - `menu.c:2516`, `:2700`, `:3050`, `:6082`, `:14937`.
- **Hard-coded indices:** `menu_seqCellToTrackTarget()` (`menu.c:4344`) computes the STEP
  overlay targets as `INSTRUMENT_VOICE_ID_COUNT + 21/28/35 + track`. A row moved before
  index 35 breaks this function.

### 2.2 The track-settings page and its storage

- **The page:** SEQ_PAGE sub-page 0 (`menuPages.h:165–168`) has 8 cells: `len scl shf run ch nte
  lop rmp`.
  - It shows them as two four-cell halves. A VOICE re-press toggles the halves
    (`menu_toggleStepTrackSettingsHalf()`, `menu.c:21207`; `buttonHandler.c:3620–3623`).
  - Sub-pages 1 and 2 are the step specials, joined by a scroll chain (`menu.c:16277–16293`,
    S079 fix 1).
- **How `lop` and `rmp` are stored:** as one-byte per-track bit masks in the Pattern region:
  - fields `track_loop_exclude` (`PatternData.h:125`) and `track_auto_smooth` (`:142`);
  - setters `pat_setTrackLoopable()` (`PatternData.c:1447`) and `pat_setTrackAutoSmooth()`
    (`:1486`);
  - region copy `PatternData.c:2360–2362`;
  - identity list `PRESET_TRACK_REGION_BITS` (`presetManager.c:3552`, used at `:3670` and
    `:4062`);
  - PAT4 track-header bytes 4 and 5: writer `filesystem.c:3456–3465`; three readers at
    `:14346–14361`, `:16586–16601` and `:32595–32610`;
  - menu mirrors `PAR_TRACK_LOOPABLE` and `PAR_TRACK_AUTO_SMOOTH` (`ParameterArray.h:292`,
    `:307`).
- **The PAT4 header has room.** It is 160 B: 48 + 7 tracks × 16 (`PatternData.h:175–190`). The
  writer clears it (`memset`, `filesystem.c:3436`) and sets only bytes 0..5 of each track
  header. Byte 6 is therefore zero in every existing file.
- **The region size:** the region tail is 32 B, asserted at three sites (`PatternData.h:147`,
  `PatternData.c:44`, `presetManager.c:3570`). `sizeof(pat_scene_region_t)` is 10,528 B, for 16
  regions plus `pat_background_region` (`PatternData.c:86`).

### 2.3 The roll special

- **Names and limits:**
  - `stepRollRateNames` has 10 entries (`MenuText.h:562`);
  - `seq_rollPpq()` (`sequencer.c:3293`) returns 0 for rate > 9;
  - the STEP clamp is 0..9 (`menu.c:7076–7085`);
  - `menu_getRollRateName()` maps > 9 to `off` (`menu.c:13233–13243`).
- **Every playback test of the roll value is `> 0` or `== 0`:**
  - `seq_rollCarries()` (`:3378`);
  - the roll cut (`:3764`);
  - the deferral's roll flag (`:3931`);
  - the carry stretch (`:3954`);
  - the roll-or-plain branch (`:3963–3967`);
  - the deferred fire, which uses the `:3931` flag (`:6733`, `:6747–6759`).
- **The hazard:** a value 10..13 today enters `seq_rollBegin()`, which returns at `ppq == 0`
  without firing. The step is silent.
- **What does not change:** `perfBtnTypeNames` (`MenuText.h:582`) maps overlay types 6..14 to
  step indices 1..9 only. `copyOps.c:588` copies the byte as data.

### 2.4 Specials on empty steps

- Every step event reads the specials and the condition before it tests the trigger bit
  (`sequencer.c:3724–3730`: "a non-trigger step is still a complete playback step").
- The STEP menu writes specials with no active-step test (`menu_broadcastStepSpecial()`,
  `menu.c:4306`).
- `pat_setStepRoll()` (`PatternData.c:1861`) keeps the trigger bit. So `rel` can live on an
  empty step and is read at its step event.

### 2.5 The note gate, TIM3 to Colloid

- **The length window (TIM3):**
  - `seq_lenStart()` (`sequencer.c:3397`) opens `seq_lenWindow[t]` (`:714`) for `fil` < 100;
    `fil` ≥ 100 opens no window.
  - `seq_processRollTicks()` counts it down and calls `instrumentManager_requestGateRelease(t, 0)`
    (`:6837–6838`).
- **The request:** a per-slot byte, `instrumentManager_gateRelease[]` (`InstrumentManager.c:415`).
  The slot async consumes it before the engine runs (`:3012–3021`). Only a Colloid acts on it;
  every other type clears it unread.
- **The Colloid trigger** (`Colloid_triggerVoice()`, `ColloidVoice.c:1258`):
  - writes the amp, filter and pitch stages to `COL_EG_ATTACK` (`:1282`, `:1283`, `:1303`);
  - with `first` set, sets `gateLeft` to the step length in samples, clamped at 0x7FFFFFFF
    (`:1299–1300`).
- **Per block:** `held = susEff || gateLeft > 0`, where `susEff` = the `sus` row on, no
  `susBreak`, and the transport running or `midiHold` (`:1435–1437`). `gateLeft` then drops by
  32 (`:1443`).
- **The two gate hooks:** `Colloid_gateRelease()` sets `gateLeft = 0`, and with `brk` also
  `susBreak` (`:2274`). `Colloid_gateRenew()` sets one step (`:2281`).

### 2.6 The trigger path

- **The pending trigger:** `{voice, note, vel, layers}` (`MidiVoiceControl.c:91–96`). `layers`
  is a Tetrakt mask in bits 0..3; 0 means the `lon` row.
- **`seq_triggerVoice()`** (`sequencer.c:2452`) drops the voice's queued triggers, enqueues with
  `layers` = 0, and sends track MIDI out. `seq_triggerVoiceLayers()` (`:2506`) keeps the queue
  and sends no MIDI out.
- **The fire path is inlined into `audio_check_and_render()`** (`MidiVoiceControl.c:124`,
  comment). Its single funnel is `instrumentManager_triggerTrack()` (`InstrumentManager.c:3338`):
  - Colloid case `:3406–3418`;
  - Tetrakt passes `layers` on (`:3445–3451`);
  - Alkaline gets the step length for its own 7/12-step gate;
  - Katran has no gate.

### 2.7 What ends a Colloid note today

- the gate running out (one step after a first trigger), or a length or roll window's release
  request;
- mute: `instrumentManager_requestGateRelease(t, 1)` (`sequencer.c:7729`);
- a Scene or track change with no trigger or `sus`-on automation on the first step
  (`Colloid_changeDecide()`, `ColloidVoice.c:2297`).

**Transport stop releases nothing.** `voiceControl_noteOff(0xFF)` (`sequencer.c:7509`) only
drops pending triggers (`MidiVoiceControl.c:432–445`). Notes end because their gate runs out
and `susEff` needs the transport running.

**A once-mode track that finishes** sets `SEQ_PLAY_STATE_STOPPED` (`sequencer.c:3625`) and has
no further step events.

### 2.8 Live record

- **`liveRec_triggerIn()`** (`LiveRecord.c:1402`) places a hit, then `liveRec_commitHit()`
  (`:1208`) writes it through `pat_recordStep()`.
- **What a recorded step looks like:** `pat_recordStep()` always sets the trigger. With roll 0
  it clears roll, `fil` and rhythm (`PatternData.c:885–888`), so a plain recorded hit stores no
  length.
- **The held-roll span is the precedent for recording a held gesture:**
  - a per-track slot `liveRec_roll_t` (8 B × 7, `LiveRecord.c:143–154`);
  - the span writer in the ring drain (`:451`);
  - the end write with the release's own placement (`liveRec_endRoll()`, `:1308`);
  - one release entry, `liveRec_rollRelease()` (`:1620`).
- **Specials-only writes that keep the trigger** exist: `patSvc_setStepRoll()` and
  `patSvc_setStepFill()` (`PatternStackService.c:1797`, `:1830`).

### 2.9 Note sources and their releases

- **MIDI, normal mode:** `midiNoteMode_noteOn()` triggers and reports a single
  (`MidiNoteModes.c:648–650`). `midiNoteMode_noteOff()` ignores normal mode (`:654–664`), and
  no held state exists.
- **Chromatic keyboard singles** go through `midiNoteMode_noteOn()` (`buttonHandler.c:1651`),
  and their key-ups are MIDI note-offs. Chromatic flams and rolls use the overlay.
- **PERF BAR overlay gestures** (panel, overlay MIDI, chromatic flams/rolls) all end in
  `buttonHandler_overlayEndTrack()` (`buttonHandler.c:1263`). It already calls
  `liveRec_rollRelease(track)`.
- **Order on a note-off** (`MidiNotes.c:171–176`): the overlay first, then the note mode.

### 2.10 Track MIDI out

Each note-on ends the track's previous note (`midiOut_trackTrigger()`, `MidiOut.c:273–289`).
Notes end at the next trigger, at stop or at mute. No length window sends a note-off. A `sus`
hold is therefore already transmitted as held.

### 2.11 The tree as found

- **Run-2 leftovers:** `Core/Bank/Scene/Pattern/GeneratorEngine.c/.h`,
  `Core/Menu/menuGenerator.c/.h`, five `tools/dsp_test/modules/` tests, their build outputs and
  `tools/dsp_test/baselines/s106p1/` are untracked. They are not in the `Makefile` or the host
  Makefile, so they do not build.
- **`build/lxr02.elf` is the run-2 tree**, not the base (it has 36 `gen_*`/`menuGenerator_*`
  symbols).
- **Base figures (Measured, run 2's B-1, 2026-11-29, on this source):** flash 710,780 / 753,664
  B (headroom 42,884), ITCM 15,424, `.bss` 289,052, `.data` 460. P4 re-measures them at its
  baseline.
- **Comparable function sizes (Measured,** `arm-none-eabi-nm -S build/lxr02.elf`; run 2 did not
  change these functions**):**

  | Function | Bytes |
  |---|---:|
  | `pat_setTrackLoopable` | 96 |
  | `pat_setTrackAutoSmooth` | 96 |
  | `seq_lenStart` | 100 |
  | `buttonHandler_overlayEndTrack` | 88 |
  | `liveRec_endRoll` | 360 |
  | `Colloid_triggerVoice` | 564 |
  | `liveRec_triggerIn` | 992 |
  | `liveRec_drainRing` | 1,032 |

---

## 3. Behaviour: the sustain specials (P4)

### 3.1 Values

| Roll | Name | Meaning |
|---:|---|---|
| 0 | `off` | plain step (unchanged) |
| 1..9 | rates | the roll engine (unchanged) |
| 10 | `sus` | the step's note holds (no release) until a `rel`, or until something in §3.3 ends it |
| 11 | `leg` | the step's note is legato: no restart of attack and decay. Its gate is normal (one step, or `fil`) |
| 12 | `s-l` | legato, and the note holds as `sus` |
| 13 | `rel` | the held note releases at this step's `fil` point. `fil` 100 = the end of the step |

The order follows your listing (Q-A1). The draft had `leg` 10, `sus` 11, `l+s` 12. No stored
Pattern holds a value ≥ 10, because the clamp has always been 9 (§2.3).

### 3.2 Playback

| Value | On a step with a trigger | On an empty step |
|---|---|---|
| `sus` | trigger with an open gate. `fil` is ignored (`sus` wins, as P1 FQ7) | nothing (Proposal, Q-A4) |
| `leg` | legato trigger. The gate is one step, or the `fil` window | nothing |
| `s-l` | legato trigger with an open gate. `fil` is ignored | nothing |
| `rel` | plain trigger, then release at the `fil` point (`fil` 100: the step's end) | release at the `fil` point |

- **Conditions apply to all four.** A step whose condition fails does nothing.
- **Shuffle and micro-timing** defer a trigger as today. A deferred trigger keeps its value's
  meaning. `rel` on an empty step measures `fil` from the step start.
- **A `rel` window and the next step:** the next step's trigger replaces the window, as any
  trigger replaces a length window today (`sequencer.c:3397`). So a `rel` at `fil` 100 followed
  by a note releases nothing that the new note needs.

### 3.3 What ends a hold

A hold is a note that a `sus` or `s-l` trigger opened.

- the `rel` window's end;
- **any other first trigger on the slot** (plain, `leg`, a roll's first hit, `rel` on an active
  step). That trigger gives the note a normal gate. Proposal (Q-A5): it is what the gate does
  today, and sustain-mode recording never produces this case;
- a new `sus` or `s-l` trigger, which opens a new hold;
- mute (forced, as today);
- a Scene or track change, by the existing rule (`Colloid_changeDecide()`);
- **transport stop (new):** a held track gets `requestGateRelease(t, 0)`. Tracks not holding
  are unchanged (§4.5);
- **once-mode stop (new),** at `sequencer.c:3625`, the same.

A `sus` with no reachable `rel` holds until one of these (Q-A6). There is no release at the
loop wrap, so a hold may wrap (for example `sus` on step 12, `rel` on step 2).

### 3.4 Colloid's `sus` row and the special (D7)

The note holds while the row's effective sustain holds or the gate is open
(`held = susEff || gateLeft > 0`). A `rel` closes only the gate. With `col_sustain` on and the
transport running, the note still holds after `rel`. That is D7 as stated. §10 R8 lists it as a
possible surprise.

### 3.5 Other instruments (P4)

- `sus`, `leg` and `s-l` play as plain steps, and `rel` does nothing, as every non-Colloid type
  already ignores release requests (§2.5).
- Alkaline keeps its own 7/12-step gate and slide (Q-A13).
- The values are recorded on every instrument (§3.7), because the arp uses `sus`…`rel` as its
  gate on any track (§8.3).

### 3.6 The `sus` track setting (sustain mode)

- **Storage (Proposal, Q-A2):** a per-track mask `track_sustain_mode` in `pat_scene_region_t`,
  after `track_auto_smooth`:
  - bit t on = the mode is on for track t;
  - default 0, and a zero-filled region reads `off`;
  - stored in PAT4 track-header byte 6, so old files read `off` and the file version is
    unchanged;
  - every `lop`/`rmp` touch point in §2.2 gets the same one line.
- **Menu (Proposal, Q-A3):** `sus`, `off`/`on`, category "Track", long name "Sustain". It goes
  on a third screen of the STEP track-settings page (SEQ_PAGE sub-page 3, cell 0). It is
  reached:
  - by the VOICE re-press toggle, which cycles first half → second half → `sus` → first half;
  - by scrolling right from `rmp` (and left back), the S079 chain idiom.

  It is not automatable: the STEP held-step overlay maps only positions 0..2
  (`menu_seqCellToTrackTarget()`).
- **What the mode does:** it governs recording only (§3.7), and in Q-A12 the live sound.
  Playback acts on the stored values whatever the mode is, as with every other special.
- **Auto-on with the arp:** P5 (§8.9).

### 3.7 Recording in sustain mode (Proposal, Q-A7..Q-A11, Q-A15)

**Applies when:**
- live record is writing (LATCH or OVERDUB, transport running);
- the track's sustain mode is on in the Scene the track plays;
- the source is one of:
  - a MIDI note in normal or layer mode;
  - a chromatic-keyboard single (a MIDI note);
  - a PERF BAR overlay single;
  - an overlay flam's main hit (Q-A10).

**Not covered:**
- overlay rolls, which are recorded as spans exactly as today;
- paraphonic mode, which keeps its `col_sustain` automation recording (Q-A10).

**Terms:**
- A track's **hold** is open from a key-down with no other key of the track down, until the
  last key-up.
- For MIDI and chromatic singles, a key is a note.
- For the overlay, the one gesture per track is the key.

| # | Event | Written |
|---|---|---|
| R1 | First note of a hold | the hit as today (plain, at its placement). If the hold lasts **longer than one step interval**, from the note's placed position to the release's (Q-A7), the note's step is changed to `sus`. The change is written as soon as that is known: at the first ring boundary after one step interval, or at the release |
| R2 | A note-on while the hold is open | the hit at its placement with `s-l` if the slot is a Colloid whose amp stage is attack, decay or sustain at the note-on (the draft's G40 stage guard); otherwise with `sus` |
| R3a | Last key-up: a single note held for no more than one step | nothing more. The note stays plain |
| R3b | Last key-up inside the step of the hold's latest note (and that note is not the first) | that step's `s-l` becomes `leg` and `sus` becomes plain. Its `fil` = the release point minus the step's micro-timing (at least 1), so the note's own gate ends at the release. No `rel` |
| R3c | Last key-up anywhere else | `rel` on the step containing the release, with `fil` = the release's delay. A release at delay 0 goes on the step before, at `fil` 100. The trigger bit is not changed. If that step holds a trigger, no `rel` is written: that trigger already ends the hold (§3.3) |
| R4 | A take boundary (REC off, Scene change, `rtk` change, position break) with a hold open | the hold ends with no further write, as an open roll does (`liveRec_newTake()`). A start already written `sus` then holds in playback until §3.3 ends it (Q-A15) |

**Common rules:**
- **Placement:** releases use the same quantiser and placement as hits
  (`seq_placeFromSnapshot()`; Q-A8). With quantise `off` they are exact.
- **Non-Colloid tracks:** R2 writes `sus` only, and R3b writes plain with `fil`. `leg` and `s-l`
  are never recorded on a non-Colloid (G35 kept).
- **Outside sustain mode nothing is recorded with these values.** This drops the draft's
  sustain-off `leg` rule G40 (Q-A9).

### 3.8 The live sound in sustain mode (Proposal, Q-A12)

- **The problem without this:** a live MIDI or overlay single on a Colloid plays a one-step gate
  today, whatever the key does. In sustain mode it would be recorded as held, but heard short.
- **Proposal:** with sustain mode on, a live single on a Colloid triggers with the open-gate
  flag (`s-l` per R2 when the hold is open), and the last key-up sends
  `requestGateRelease(t, 0)`. This works with the transport stopped too, which makes the
  Colloid play like a keyboard.
- **Cost:** two call sites (normal-mode `noteOn`/`noteOff`, and the overlay start/end) and no
  RAM beyond §5.1.

### 3.9 Not in P4

- the generator;
- MIDI note-off at `rel` (Q-A14);
- Alkaline acting on the values;
- the PERF overlay type list (unchanged);
- portamento.

---

## 4. Design for P4: reuse first (P2 L1, L2)

| Requirement | Existing mechanism (Code) | P4 change |
|---|---|---|
| Four values, settable from the menu | `stepRollRateNames`, the clamp, the name lookup (§2.3) | +4 names; clamp and lookup bound 13 |
| 10..13 never reach the roll engine | the five `sp.roll` tests | one class macro `SEQ_ROLL_IS_RATE(r)` (1..9); the dispatch moves into two small static helpers (§4.1, L14) |
| A held note | `gateLeft` set at a first trigger | a hold trigger passes the open gate 0x7FFFFFFF as its step length. No new state |
| Release at `rel` | `seq_lenWindow` → `requestGateRelease(t, 0)` | a `rel` window: `fil` 100 = one whole step (§4.4) |
| D7 | `held = susEff \|\| gateLeft > 0` | nothing |
| Legato | none; every trigger writes three stages | one mode bit skips the three writes (§4.3) |
| Moving the flags | `layers`, bits 0..3 Tetrakt | bit 6 = hold, bit 7 = legato; stripped before Tetrakt and MIDI out (§4.2) |
| End-of-playback release | mute and the Scene rule exist; stop and once-stop release nothing | a 1-byte hold mask; stop and once-stop release the held tracks (§4.5) |
| The setting | the `lop`/`rmp` masks | a third mask at the same touch points (§4.6) |
| Recording a held gesture | the held-roll span: slot, end write, `liveRec_rollRelease()` from `buttonHandler_overlayEndTrack()` | a hold kind on the same slot and entry (§4.7) |
| `rel` on an empty step | `patSvc_setStepRoll()` / `patSvc_setStepFill()` | reused (two queued ops, or one combined op: the dive decides) |
| Normal-mode MIDI releases | none | a held count per track; the last key-up calls the release entry |
| The amp stage for `s-l` | none | a read-only accessor: one byte read, "not sounding" for a non-Colloid |

### 4.1 Roll classes and extractable dispatch

- **The class macros:** `SEQ_ROLL_IS_RATE(r)` (1..9), `SEQ_ROLL_HOLDS(r)` (`sus`, `s-l`),
  `SEQ_ROLL_LEGATO(r)` (`leg`, `s-l`) and `SEQ_ROLL_REL` (13), in `sequencer.h`.
- **The rate tests:** the five rate tests of §2.3 become `SEQ_ROLL_IS_RATE()`. Rates 1..9 keep
  identical behaviour.
- **The roll cut (`:3764`)** ends a running roll at any firing step that is not a rate, so a
  firing `sus` cuts a roll as a plain step does.
- **Two helpers hold the dispatch** (L14, so the host test can extract it):
  - `seq_fireStepTrigger(track, &sp)` chooses the roll engine or the plain path;
  - `seq_firePlainStep(track, &sp, vel, note)` picks the trigger flags and the window:
    - `sus`/`s-l`: no window;
    - `rel`: the `rel` window;
    - otherwise `seq_lenStart()`.
- **Both callers use the helpers:** the on-time branch (`:3963–3967`) and
  `seq_fireDeferred()` (`:6747–6759`, which already re-reads the specials).
- **On an empty step,** the step event's no-trigger path calls the `rel` window when the value
  is `rel` and the condition passes.

### 4.2 Trigger flags

- **One flags argument, not one twin per flag (L2):**
  - `seq_triggerVoice()` becomes a wrapper of `seq_triggerVoiceEx(track, vel, note, reset,
    flags)`. That keeps the drop-and-enqueue and MIDI out.
  - `voiceControl_noteOn()` gains an `Ex` form, because the internal enqueue already takes
    `layers`.
  - Run 1's `voiceControl_noteOnLegato()`/`seq_triggerVoiceLegato()` twins are not repeated.
- **In `instrumentManager_triggerTrack()`:**
  - Tetrakt and `midiOut_trackLayers()` get `layers & 0x0F`;
  - Colloid/`clx` gets step length 0x7FFFFFFF when the hold bit is set, and the legato bit in
    `first` (§4.3);
  - every other type ignores both bits.
- **Track 7 on slot 5:** the flags travel with the triggering track (L9). The step length is
  still the triggering track's.

### 4.3 Colloid

- `Colloid_triggerVoice()`'s `first` argument carries a second bit, `COL_TRIG_LEGATO`.
- When it is set, the three stage writes (`:1282`, `:1283`, `:1303`) are skipped.
- Everything else is as for a first hit: note, velocity, gate, LFO retrigger, per-note draws,
  wavetable and PWM starts (draft P1 SD7).
- **No twin and no shared static body** (run 1's `col_trigger` was 644 B under LTO).
- **No per-block change.** The open gate is the existing `gateLeft`, at 13.5 hours of samples.
- **Gate:** the mixer body and the Colloid async are expected exact (§5.3).

### 4.4 The release window

`seq_relStart(track, fill)` is a sibling of `seq_lenStart()`:
- window = step interval × `fil` / 100 in whole ticks, at least 1, so `fil` 100 is one whole
  step;
- the end is the existing countdown and request;
- the end also clears the track's hold bit (§4.5).

The window is opened:
- at the step event for an empty `rel` step;
- by `seq_firePlainStep()` for an active one, on time or deferred.

### 4.5 The hold mask and the end-of-playback releases

- **`seq_holdMask`** (1 B, TIM3-owned):
  - **set** when a `sus` or `s-l` trigger fires, on time or deferred;
  - **cleared** by any other first trigger of the track, its `rel` window's end, mute, stop,
    once-stop, and the per-track and whole-Scene change paths.
- **Its readers:**
  - transport stop (`seq_setRunningEx()`, foreground);
  - once-stop (`sequencer.c:3625`, TIM3).

  Each sends `requestGateRelease(t, 0)` per set bit and clears it.
- **Normal notes keep today's stop behaviour.** Only held tracks change.
- **Tracks 6 and 7:** a bit left set on one of them after the other retriggered slot 5 is
  harmless (a release of an already-closed gate).
- **Live holds (Q-A12)** are foreground. Either they use a second byte, or they update this one
  under PRIMASK. The dive decides.

### 4.6 The track setting

- **The field and its touch points:** `track_sustain_mode` gets the same touch points as
  `track_auto_smooth` (§2.2):
  - the field, and the tail asserts 32 → 33 at all three sites;
  - the setter/getter `pat_setTrackSustain()`/`pat_trackSustain()`, modelled on
    `pat_setTrackAutoSmooth()` (96 B measured);
  - the region copy;
  - the `PRESET_TRACK_REGION_BITS` entry;
  - PAT4 byte 6 in the writer and the three readers;
  - `PAR_TRACK_SUSTAIN`, appended so no Global id is renumbered (the `lop`/`rmp` rule);
  - `pat_applyTrackSettingsToMenu()`;
  - the commit in `menu_cellCommitValue()`.
- **Reuse (L2):** the three PAT4 readers repeat one track-header loop. P4 moves it into one
  static helper that all three call. That shrinks `filesystem.c` and makes the decode testable
  (§5.4 HT6).
- **Verify:**
  - that the AutoSave Pattern path builds its header through `filesystem_patternBuildHeader()`,
    which would carry byte 6 with no further change;
  - that nothing outside these sites assumes 10,528 B or an even region stride (§10 R4).

### 4.7 Live record

- **The hold state:** it reuses the track's `liveRec_roll[]` slot with a new flag. A held roll
  and a hold do not coexist on one track: the overlay takes every note-on while it is active
  (`MidiNotes.c:181–186`), and chromatic keys share one trigger type.
  - **Verify** that claim; if it fails, 5 B × 7 = 35 B, row L in §5.1.
  - The fields: start step and delay, latest note step and micro-timing, and the latest note's
    value.
- **The decision is one pure helper** (L14, tested by HT5). Inputs: start/release placements,
  timing, track length, Colloid stage flag. Output: R1–R3 (§3.7).
- **Writes:**
  - R1/R2 hits go through `liveRec_commitHit()` with the roll value;
  - the R1 change to `sus` and R3b's value and `fil` go through `patSvc_setStepRoll()`/`Fill()`;
  - R3c's `rel` is a specials-only write that keeps the trigger.
- **Release entry:** one entry for every source. `liveRec_rollRelease()` becomes the
  gesture-release entry, ending a held roll or a hold. The overlay already calls it from
  `buttonHandler_overlayEndTrack()`.
- **Normal-mode MIDI:**
  - a per-track held count (7 B), incremented in `midiNoteMode_noteOn()` (normal and layer4)
    and decremented in `midiNoteMode_noteOff()`;
  - clamped at 0 for keys pressed before the count existed;
  - the last key-up calls the release entry.
- **The `s-l` stage read:** `instrumentManager_colloidAmpStage(slot)` reads `ampEg.stage`, one
  byte written by the render context. It returns "not sounding" for a non-Colloid.
- **Silent hits (P2 L8)** do not arise in P4: every sustain-mode hit sounds. The rule returns
  with `MNM_ARP` in P5.

### 4.8 Menu

- The `rol` cell shows the new names.
- `fil` keeps its meaning. On `rel` it is the release point; on `sus`/`s-l` it is ignored.
- The step-edit screen does not change.

---

## 5. P4 cost, gates and tests

### 5.1 RAM (for your sign-off, Q-A16)

| Row | Owner | Region | Bytes | Object |
|---|---|---|---:|---|
| P | `PatternData.c` | SRAM1 | +17 | `track_sustain_mode`: 16 regions + `pat_background_region` |
| H | `sequencer.c` | SRAM1 | +1 | `seq_holdMask` |
| N | `MidiNoteModes.c` | SRAM1 | +7 | held-key count per track |
| L | `LiveRecord.c` | SRAM1 | 0 (or +35) | hold state in `liveRec_roll[]` (or its own 5 B × 7) |
| | | **Total** | **+25 (or +60)** | plus section padding, measured |

Row P makes `pat_scene_region_t` 10,529 B (§10 R4).

### 5.2 Flash (Est., per file without LTO) and the proposed budget

| Item | Est. | Basis |
|---|---:|---|
| Names, clamp, lookup, class macros, five sites, two helpers | 150–250 | the helpers take over inline code; `seq_lenStart` is 100 B measured |
| Flags through the sequencer, voiceControl and InstrumentManager | 100–200 | one wrapper, one `Ex` enqueue, two masks |
| Colloid legato bit | 20–40 | three guarded stores |
| `rel` window, hold mask, stop and once-stop release | 120–200 | `seq_lenStart` 100 B measured |
| Track setting: field, file byte, shared reader helper, copy, identity, setter/getter, PAR id, apply, commit, third screen, toggle, scroll chain | 500–900 | `pat_setTrackAutoSmooth` 96 B measured; menu entries Est.; the reader helper offsets part of it |
| Live record: decision helper, the change to `sus`, `rel`/`leg`/`fil` writes, release entry, held count, stage read | 1,000–1,600 | `liveRec_endRoll` 360 B and `liveRec_triggerIn` 992 B measured; run 1's `leg` recording code |
| Live hold (Q-A12) | 100–200 | two call sites |
| **Total** | **≈ 2,100–3,400** | |

- **LTO:** run 2 linked about 2.7 KB above its per-file code, mostly one merge (P2 §1.1).
- **Proposed budget:** cumulative +4,500 B linked, with per-step lines in §6. Above a line,
  stop and report per symbol (L12, L16).
- **Headroom:** after P4, ≈ 38–40 KB remains for P5.

### 5.3 CPU and the expected body changes

- **Per sample:** none.
- **Per block, render path:** none. P4 changes neither `instrumentManager_calcSlotAsync()` nor
  the Colloid async.
- **Per trigger:** two bit tests and a mask in the fire path, which is inlined into
  `audio_check_and_render()`. That body is expected to change; it is measured and explained.
- **TIM3, per step event:** a class test replaces each `> 0` test; one `rel` test; hold-mask
  writes. The step event is in `seq_processSchedulerTick()` (run 2's S5 finding), so that body
  changes. `TIM3_IRQHandler` may change by layout only.
- **Gates after every step:**
  - `elf_p4_check`: oscillator loops 84/84 exact, mixer hot loops 37 equal / 0 / 0;
  - `elf_s099_check`: 16/16 exact;
  - `elf_symdump --compare` on `mixer_calcNextSampleBlock`, `TIM3_IRQHandler` and
    `audio_check_and_render`: a change in a call set or a loop stops the work. Other body changes
    are measured, explained and reported (P2 L12);
  - `nm -S` symbol comparison with the base, reporting any large merge or split (L16).

### 5.4 Host tests (each compiles extracted firmware text; each break proof seds the extracted text; P2 L13)

| Test | Module | Laws | Break proof |
|---|---|---|---|
| HT1 | new `seq_rollclass` | 0 → plain + `seq_lenStart(fil)`; 1..9 → roll engine; `sus` → hold flag, no window; `leg` → legato flag + length window; `s-l` → both flags, no window; `rel` active → plain + `rel` window; `rel` empty → window, no trigger; the `rel` window is a whole step at `fil` 100 and step × `fil` / 100 below; a firing 10..13 step cuts a running roll; ≥ 14 plays plain | `SEQ_ROLL_IS_RATE` → `r > 0` |
| HT2 | `colloid` (extend) | an open gate holds for N blocks; a release with the row off releases; with the row on and running it holds; a legato trigger leaves all three stages; a plain trigger after an open gate ends it after one step | drop the legato guard |
| HT3 | `instrument_manager` (extend) | Tetrakt gets `layers & 0x0F`; Colloid gets 0x7FFFFFFF for the hold bit and the legato bit in `first`; other types are unchanged | pass `layers` unmasked |
| HT4 | `tools/midi_test/notemode_test` (extend) | the normal held count rises and falls; the last key-up calls the release entry; a stray note-off clamps at 0; the live-hold flag in sustain mode (Q-A12) | drop the decrement |
| HT5 | new `liverec_hold` | the decision helper over R1–R3c: ≤ one step stays plain; > one step gives `sus` + `rel`; a release at delay 0 goes on the step before at `fil` 100; R3b's `fil` subtracts timing; a trigger on the `rel` step writes no `rel`; wrap at the track length; non-Colloid never `leg`/`s-l` | swap R3b and R3c |
| HT6 | new `pat4_trackhdr` | the shared reader helper: byte 6 → mask bit; a zero byte → `off`; bytes 4/5 unchanged | read byte 5 for 6 |

The known failures at the base, which the P4 baseline records: `voice_control` 14, `alkaline`
AL-OD0, and `colloid` CO-PWG when it trips (run 2's S8).

### 5.5 Device checks (your hardware test after P4)

1. Set `sus` on a Colloid step and `rel` four steps later: the note holds, and releases at the
   `rel` step's end. `fil` 50 on `rel` releases halfway through that step.
2. With `col_sustain` on: `rel` does not end the note while running (D7). With it off: it does.
3. `leg` after a held note: the pitch changes with no new attack. `s-l` does the same and keeps
   holding.
4. A plain step inside a hold ends it after one step (Q-A5).
5. Transport stop during a hold releases the note. Normal notes stop as before.
6. Mute during a hold, a Scene change, and a once-mode track finishing all release the note.
7. On a drum, Alkaline, Tetrakt or Katran track, the four values play as plain steps or
   nothing. Nothing goes silent.
8. The track-settings third screen: `sus` reached by VOICE re-press and by scrolling; the value
   survives save/load and copy, and appears in an AutoSave restore.
9. Sustain mode on, MIDI: a short note records plain. A note held two steps records `sus` +
   `rel` at the release point. Overlapping notes on a Colloid record `s-l`. Release inside the
   last note's step gives `leg` + `fil`.
10. The same with the chromatic keyboard and a PERF overlay single. Overlay rolls record as
    before.
11. Sustain mode off: recording is exactly as before.
12. Live hold (if Q-A12 is yes): with the transport stopped, a held MIDI key holds the Colloid
    note until key-up.
13. Tracks 6/7 (slot 5): a hold on 6 and a hit on 7 behave as §10 R3 says.

---

## 6. P4 order

Every step builds when applied (L15). No user-visible option appears before it works (L11).

| Step | Work | Visible to you | Host tests | Flash line (cumulative, linked) |
|---|---|---|---|---|
| P4-0 | Baseline: build, `link_budget.py`, the ELF snapshots, host suite. Move the run-2 leftovers out of the tree first (Q-A17) | — | suite | 0 |
| P4-1 | Class macros, the two helpers, the five sites (rates unchanged; 10..13 not yet settable) | nothing | HT1 (rates and 0) | +400 |
| P4-2 | Flags path, Colloid legato and open gate, `rel` window, hold mask, stop and once-stop release; then names and clamp 13 | the four values, working | HT1 (all), HT2, HT3 | +1,100 |
| P4-3 | Track setting storage: field, file byte, shared reader, copy, identity, PAR id, setter/getter | nothing | HT6 | +1,600 |
| P4-4 | Live record in sustain mode: decision helper, held count, release entry, stage read; then the menu third screen | `sus` setting and recording | HT4, HT5 | +3,600 |
| P4-5 | Live hold (only if Q-A12 is yes) | held live notes | HT4 (hold) | +4,000 |
| — | Your hardware test (§5.5) | | | the total within +4,500 |

The lines are Est.; you set the binding values (Q-A16).

---

## 7. P4 process

- **The deep dive:**
  - re-checks every Code item of §2 against its base;
  - answers each Verify;
  - prices §5.2 with a per-file no-LTO prototype where cheap;
  - brings back any departure from this plan before scheduling.
- **The schedule** follows P1 revision 2's form:
  - entries with file and line, anchors, and complete new code;
  - host tests with extraction commands and break proofs;
  - per step: the flash line, the RAM rows, and the expected body changes with their causes.
- **The implementer** follows P1 revision 2 §0.7 R1–R4 and R6–R8. The flash rule is §6's lines.
- **Notes and measurements** go in `S106_P4_NOTES.md`, never in the schedule (L18; Q-C1). The
  exit report quotes every gate's numbers.

---

## 8. The arpeggiator (design for P5)

### 8.1 Fields and lanes (D8)

| Lane | Bits 6..4 | Bits 3..0 | Fields |
|---|---|---|---|
| g1 | `in1` (all 7 bits) | | Interval 1 |
| g2 | `in2` (all 7 bits) | | Interval 2 |
| g3 | `in3` (all 7 bits) | | Interval 3 |
| g4 | `oct` (3) | `nln` (4) | Octave range, note length |
| g5 | `dir` (3) | `vel` (4) | Direction, velocity pattern |

- **No field spans two lanes,** so P2's OD5 and the split-field case of RE3 are gone. A field
  edit is a masked write of one lane.
- **A chord change is now three automation events,** one per interval (P1 needed two).
- **Cells:** `ato` and `cmt` are as in the P1 plan; `stp` is removed.
- **Page:** `gen` / `in1 in2 in3` / `oct dir vel nln` / `ato cmt`.

### 8.2 Value lists

| Field | Values | Default |
|---|---|---|
| `in1`..`in3` | 0 = `off`; 1..127 = −63..+63 semitones from the step's note (64 = root) (Q-B3) | `off` |
| `oct` (8) | `0`, `+1`, `+2`, `+3`, `-1`, `-2`, `+-1`, `+-2`. Each is the set of octave offsets the sequence repeats over: `+n` = 0..+n, `-n` = −n..0, `+-n` = −n..+n (Q-B4) | `0` |
| `dir` (8) | `up`, `dn`, `u-d` (P1, octave direction, notes as entered, turns not repeated); `d-u` (down then up); `asc` and `dsc` (every note sorted by pitch, which matters now that intervals are bipolar); `pdl` (pedal: the input note between sequence notes); `rnd` (random order, rolled at build) (Q-B5) | `up` |
| `vel` (16) | P1 §6.2, unchanged | `---` |
| `nln` (16) | `1 2 3 5 8 12 17 23 29 37 45 54 64 75 87 100` (% of a step; P1 G28; F-M4: no `fil`) | `100` |

- **All intervals `off` = pass-through** (P1 G22).
- **Sequence length:** at most 3 intervals × 5 octaves = 15 notes; 28 for `u-d`/`d-u`; 30 for
  `pdl`. The build computes positions arithmetically, so no buffer grows.

### 8.3 The gate: windows from `sus` to `rel` (D2)

- **An input step** is an active step of the track's Pattern, with root r (the note special, or
  63), velocity v, condition c and a roll value.
- **An input with `sus` or `s-l`** opens a window from itself to:
  - the first later `rel` step, inclusive;
  - else the next input step, exclusive;
  - else around the loop back to itself (the wrap at the track length, P1 Q1).
- **Any other input** (plain, a rate, `leg`, `rel`) opens a one-step window: one arp note.
- **The last note's length** is min(`nln`, the `rel` step's `fil`) (Q-B6).
- **Not carried:** input roll rates (P1 Q10b). A `rel` with no open window is ignored.

### 8.4 Sequence position (Proposal, Q-B7)

- A plain or `sus` input restarts the sequence at position 0.
- A `leg` or `s-l` input inside an open window keeps the position, and only the root changes.
  This is the draft §6 legato rule, re-read for the new values: a re-attack restarts the arp,
  and legato playing keeps it running.

### 8.5 Output

- **Note:** clamp(r + interval + 12 × octave, 0..127), in the `dir` order.
- **Velocity:** pattern(v, k), at least 1.
- **Fill:** `nln`.
- **Condition:** c at k = 0 and `lst` after (P1 §6.5).
- **Roll:** 0. The store's slot map stays note, velocity, fill and condition, so the store is
  3,696 B, unchanged.
- **A legato option** (`nln` = `tie`, writing `leg`/`s-l` on output notes) needs the roll in the
  store and is not in P5's scope (Q-B11).

### 8.6 Morph (P1 §4.3, adjusted)

- **Intervals:** two set values step by semitone; `off` on one side switches at 50 %.
- **`nln`:** steps by index.
- **`oct`, `dir`, `vel`:** switch at 50 % (`oct` is no longer one ordered scale).

### 8.7 Scene targets: 35 lanes (D1; Q-B2)

- **Which rows go (decided):** shuffle (7) and audio out (6) leave the automatable set. The
  table then has 64 rows exactly (0 spare; 1 if the retired `srt` row 6 were reused, which P1
  FQ12 kept free).
- **What audio out keeps:** the setting itself is unchanged: `audio_out[]`, the VOICE mix `ou`
  cell and its menu edit, AutoSave and `sceneset`. What goes is its target row, step
  automation, held-step automation, the underline bit (`VA_SEARCH_SCENE_AUDIO_OUT_BIT`) and the
  MIDI control target cases. A stored MIDI Learn row on an old `ou` index would now name a
  lane, so it is refused on load, as P1 FQ11 refuses raw lane rows.
- **Layout B (recommended):** the lanes take the freed IDs where they are, 392..397 and
  419..447.
  - Every surviving target keeps its ID, so stored `fx`, `fxm`, `ln` and `sc` automation and
    `menu_seqCellToTrackTarget()`'s 21/28/35 are untouched.
  - A lane's ID is arithmetic: k = 5 × track + lane; ID = 392 + k for k < 6, else 413 + k.
  - Stored audio-out and shuffle automation would drive lanes (the P1 R3 hazard class). Clear
    it before use.
- **Layout A:** contiguous lanes after removing the rows. IDs 398..418 move down by 6, so
  existing `fx`/`fxm`/`ln`/`sc` automation plays as other targets, and the 21/28 indices must
  change. Not recommended.
- **Picker order with B:** six lanes between `7dc` and `1fx`, unless a display-order table is
  added (Est. 64 B; Q-B12).
- **Users to change:** the audio-out list in §2.1, and the P1 shuffle sites (P1 schedule
  T-9..T-12).

### 8.8 Data, RAM and persistence (Est.; P5 re-prices)

| Item | Est. | Basis |
|---|---:|---|
| `scene_settings_t` +77 B (`gen_type` 7, `gen_lane` 35, `gen_lane_morph` 35) × 17 | +1,309 | P1 §3.1 with 5 lanes, without `gen_fixed` (Q-B9) |
| Store `gen_trig` + `gen_spec` | 3,696 | unchanged |
| Engine runtime state | ≈ 242 | P1 §3.3, 228 B, plus the fifth lane's built and override bytes |
| Stage cache 2,048 → 2,122 | +74 | the assert at `filesystem.c:1189` is 1,970 + `sizeof(scene_settings_t)` ≤ cache; 152 B needs 2,122 |
| F1 64-bit Scene automation mask | +8 | measured by run 2 (symbol +4, alignment +4) |
| Menu state | ≈ 8 | P1 row M |
| **Total** | **≈ 5,340** | P1 approved ≈ 5,483 |

**AutoSave:** live Scene cells 76 + 77 = 153. P1's v4 geometry (182 allocated, Effect at 192,
448 B) holds them; the Effect needs 11 + 419 + 2 = 432 B. The `sceneset` keys are `gen_type`,
`gen_lane` and `gen_lane_morph`.

### 8.9 Sustain mode and the arp (D3; Q-B8)

- When the `gen` click-out commits `arp`, the track's sustain mode in that Scene's Pattern is
  set `on`.
- It is a one-time write: you can turn it off afterwards, and changing the type back does not
  clear it.
- The write goes through `pat_setTrackSustain()`, so it reaches `pat_markSceneDirty()` like any
  Pattern edit.

### 8.10 What P5 carries, and what it re-opens

- **Carried from P2:**
  - the lessons L1–L18;
  - the reusable elements RE1–RE6, re-examined against P4's tree;
  - the OD table: OD1, OD2, OD4, OD6, OD7, OD9, OD10, OD11 and OD12 are open again for P5's
    dive.
- **Settled here:**
  - OD3: packing stays, now 35 lanes;
  - OD5: moot, no split fields;
  - OD8: the position rule is §8.4.
- **The measured warning:** run 2 reached +15,884 B linked at its step 6, before the arp. The
  page (≈ 6.3 KB) was the largest item (P2 §1.1). P5's dive prices against P4's measured base.
- **Test input:** with P4 in place, P5 can test the arp on recorded `sus`…`rel` input from its
  first step.

---

## 9. Lessons applied (P2 §1.2)

| Lesson | Where |
|---|---|
| L1 reuse before adding | §4 table: gate, request, window, lop/rmp masks, roll span, release entry, specials-only writes |
| L2 generalise, never copy | one flags argument instead of twins; one shared PAT4 track-header reader instead of three loops |
| L4 check precedents | the open gate is the existing `gateLeft`; the release entry already exists for every overlay end |
| L6 price each requirement | §5.2, §8.8 |
| L7 separate features | sustain is P4 and the generator P5, with a hardware test between them |
| L9 slot ≠ track | §4.2, §4.5, §10 R3 |
| L11 nothing visible before it works | §6: names and clamp land with the behaviour; the menu cell lands with recording |
| L12 gates that match the cost | §5.3, §6 lines; body changes explained, not stops |
| L13 tests compile firmware text | §5.4 |
| L14 extractable logic | the two dispatch helpers, the decision helper, the reader helper |
| L15 every entry builds | §6 order |
| L16 LTO churn | the symbol comparison every step |
| L18 notes outside the schedule | §7 |

---

## 10. Risks

- **R1 Stuck holds.** A `sus` whose `rel` is never reached holds until §3.3 ends it. Ways it
  happens:
  - length automation below the `rel` step;
  - play-mode jumps (`rnd`, `pip`);
  - looper replays;
  - a `rel` whose condition fails;
  - a take boundary during recording (R4).

  Once-stop and transport stop are covered.
- **R2 Overdub over stored notes.** A stored plain trigger inside a recorded hold ends the hold
  in playback (Q-A5).
- **R3 Tracks 6/7 share slot 5.** A trigger on one ends the slot's hold from the other. The hold
  mask is per track; a stale bit causes only a redundant release.
- **R4 Odd region size.** 10,529 B puts regions 1..15 and the background region at odd
  addresses. The struct is `packed`, so the compiler already treats its members as unaligned.
  Verify that no LDRD/LDM or word copy assumes alignment, and that no RAM table quotes 10,528.
  The zero-RAM alternative is bit 7 of `track_play_mode[]` (Q-A2).
- **R5 Layout churn.** The mixer and TIM3 bodies can move without any code change of theirs
  (run 2's S2). They are measured and explained.
- **R6 Holds across a Scene change** end by rule 6, unless the new Scene's first step triggers
  or writes `sus`-on automation.
- **R7 Stop changes only for held tracks** (§4.5).
- **R8 `col_sustain` on overrides `rel`** (D7). That may surprise, but it is the rule as
  stated.
- **R9 A hold longer than the loop** replays its start step while still held. R1's early change
  to `sus` limits this to one pass.
- **R10 Live hold and stop** (Q-A12): with the transport stopped, a live hold ends only at
  key-up or mute. A lost note-off leaves the note held until the next trigger.

---

## 11. Statements made out of date (for you to act on)

**After P4:**
- `MENU_UI_SPEC.md`:
  - `rol` gains `sus`/`leg`/`s-l`/`rel`;
  - the track-settings third screen and the `sus` cell;
  - the VOICE re-press cycle.
- `PERFORMANCE_RECORD_SPEC.md` §3: sustain-mode recording (R1–R4), the sources, and the live
  hold.
- `PATTERN_DYNAMIC_STACK.md` §6.x: roll classes; the `rel` window; the hold mask; the stop and
  once-stop release.
- `COLLOID_MODULE_REFERENCE.md`: the open gate, the legato bit, the amp-stage accessor.
- `MODULE_INTERCHANGE_SPEC.md`: trigger flags in `layers` bits 6/7.
- `MIDI_SPEC.md`: the normal-mode held count.
- `FILESYSTEM_SPEC.md` / `STORAGE_SRAM_MANIFEST.md`: PAT4 track-header byte 6; region size
  10,529 B; the RAM rows.
- `MEMORY.md` §Scene/Bank "pat_background_region (S077; S098 P2): 10,528 B" becomes 10,529 B.
- `DRAFT_SEQ_SUS_LEGATO_SPECIAL_VALS.md`: superseded by §3–§4.

**After P5:** P1 plan §11's list, with 5 lanes and 35 targets; audio out is no longer
step-automatable; `MEMORY.md` §Sequencer "Per-track timing (S078)" (shuffle).

---

## 12. Open questions for you

Each question has a recommendation, so "as recommended, except …" is a complete answer.

### A. Sustain (P4)

| # | Question | Recommendation |
|---|---|---|
| Q-A1 | Value order and names: 10 `sus`, 11 `leg`, 12 `s-l`, 13 `rel`? | Yes (your listing order) |
| Q-A2 | Where sustain mode is stored: (a) a Pattern-region mask beside `lop`/`rmp` (+17 B; region 10,529 B; PAT4 byte 6); (b) bit 7 of `track_play_mode[]` (0 B; every play-mode reader must mask); (c) a Scene setting (+7 B per Scene, AutoSave cells, a `sceneset` key) | (a) |
| Q-A3 | The `sus` cell on a third track-settings screen, reached by a third VOICE re-press and by scrolling right from `rmp`? | Yes |
| Q-A4 | `sus`/`leg`/`s-l` on a step with no trigger do nothing (as a rate does nothing there), while `rel` acts on any step? The alternative, `sus` re-opening a sounding note's gate, needs a new render-path request | Yes, do nothing |
| Q-A5 | A plain trigger, a roll or `leg` inside a hold ends the hold (that note gets a normal gate)? | Yes |
| Q-A6 | A `sus` with no reachable `rel` holds until the next trigger, stop, mute, a Scene change or once-stop, with no release at the loop wrap? | Yes |
| Q-A7 | "Held longer than one step" measured as duration (more than one step interval from the hit's placed position to the release's), not as "released in a later step"? | Duration (your wording) |
| Q-A8 | Releases placed with the same quantiser as hits (exact under `off`)? | Yes |
| Q-A9 | The legato rules R2/R3b (§3.7): a note-on inside an open hold records `s-l` on a Colloid in attack/decay/sustain, else `sus`; a final release inside the latest note's step makes it `leg`/plain with `fil`. And outside sustain mode nothing records `leg` (the draft's G40 dropped)? | Yes to both |
| Q-A10 | Sources: MIDI normal and layer mode, chromatic singles, PERF overlay singles, and a flam's main hit (its grace stays plain). Overlay rolls unchanged. Paraphonic mode unchanged (it keeps recording `col_sustain` automation)? | Yes |
| Q-A11 | Recording on non-Colloid tracks: `sus` and `rel` yes (the arp's gate needs them on any instrument), `leg`/`s-l` never? | Yes |
| Q-A12 | Live hold: with sustain mode on, should a live single on a Colloid hold until the last key-up (transport running or stopped), so what you hear matches what is recorded? | Yes |
| Q-A13 | Alkaline plays the four values as plain steps in P4, with its gate and slide unchanged; acting on them is a later decision? | Yes, later |
| Q-A14 | Should `rel` also send the track's MIDI note-off? Today no length window does, and MIDI out holds each note to the next trigger | Not in P4 |
| Q-A15 | At a take boundary during a hold, no further write (as an open roll), accepting that a start already written `sus` holds in playback until §3.3 ends it? The alternative writes a `rel` at the boundary, which a position break leaves ill-defined | Yes, no write |
| Q-A16 | RAM +25 B (rows P, H, N; +35 B more if row L cannot reuse the roll slot) and flash: a total of +4,500 B linked with §6's step lines? | Approve, or set your own lines |
| Q-A17 | Move run 2's untracked leftovers (§2.11) out of the tree, to the session scratch area and not deleted, before P4's baseline? | Yes |

### B. Arpeggiator (P5)

| # | Question | Recommendation |
|---|---|---|
| Q-B1 | ~~Which six rows leave the automatable set?~~ **Decided 2026-11-29: audio out `1ou`..`6ou`** (D1, §8.7) | — |
| Q-B2 | Lane IDs: layout B (lanes reuse the freed IDs in place; no surviving ID moves) or layout A (contiguous; `fx`/`fxm`/`ln`/`sc` IDs move by 6)? | B |
| Q-B3 | Intervals: 0 = `off`, 1..127 = −63..+63, 64 = root? A 7-bit lane cannot hold ±127, so "full range" is read as ±63 | Yes |
| Q-B4 | Octave options: `0 +1 +2 +3 -1 -2 +-1 +-2`? An alternative ordered scale is −3..+4 | The listed set |
| Q-B5 | Direction options: `up dn u-d d-u asc dsc pdl rnd`? `cnv` (converge by pitch) could replace `pdl` | The listed set |
| Q-B6 | The arp gate (§8.3): `sus`/`s-l` input = window to its `rel` (inclusive) or the next input; any other input = one note; the last note's length = min(`nln`, the `rel` step's `fil`)? | Yes |
| Q-B7 | Position: `leg`/`s-l` inputs keep the sequence position, plain/`sus` inputs restart it? | Yes |
| Q-B8 | Auto-on: setting `gen` to `arp` writes sustain mode `on` once (you may turn it off; it is not a lock), and leaving `arp` does not clear it? | Yes |
| Q-B9 | Drop `gen_fixed` (4 fixed bytes per track for later types) until a type needs it (−28 B per Scene, −476 B in all)? | Drop |
| Q-B10 | Live MIDI arp (P1 G20) and commit (P1 G31): price them in P5's dive and decide then, defaulting to a later phase? | Yes |
| Q-B11 | A `tie` value for `nln` (legato arp notes on Colloid) needs the roll in the store's output. Later? | Later |
| Q-B12 | With layout B, accept six lanes between `7dc` and `1fx` in the target picker, or add a display-order table (Est. 64 B)? | Accept for P5; revisit on the device |

### C. Process

| # | Question | Recommendation |
|---|---|---|
| Q-C1 | P4's notes and measurements go in `S106_P4_NOTES.md`, not in the schedule (P2 D4)? | Yes |
| Q-C2 | Anything to add to the §5.5 hardware test list? | — |
