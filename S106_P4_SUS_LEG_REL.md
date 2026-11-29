# S106 P4 — The sustain, legato and release step specials: the plan

**Date:** 2026-11-29. **Branch:** `dev-ph7-alkaline`. **Base:** `adfdb720` (tracked source as at
`1d2e42ca`).
**Status:** plan, revision 2. No code. §13 is answered (2026-11-29). A separate session will:
1. ~~answer §13~~ (done: Q1–Q21 as recommended; Q22–Q26 added after a code check and answered);
2. run the deep dive against this plan;
3. write the schedule and implement it;
4. hand over for your hardware test (§9).

**Revision 2 (2026-11-29).** A check of the plan against the tree at the base found three assumptions
that do not hold and six corrections. Your answers and the corrections are folded in:

| Change | Where |
|---|---|
| Q22: an overlay gesture that starts on a held track ends the hold with no write (R5); row L stays 0 B | §4.7, §5.7, §6.1 |
| Q23: releases are quantised; a quantised note lasts at least one step | §4.7 |
| Q24: a short note records its `len` with quantise off (R3a) | §4.7 |
| Q25: a legato trigger also keeps the per-note draws and the wavetable, scan and PWM starts | §5.3 |
| Q26: run 2's leftovers stay in place; P5 schedules their removal | §2.11, §7 P4-0, §12 |
| C1: a key-up and the next key-down in one render pass cut the new note; ordering rule | §2.8, §5.9 |
| C2: R1's early change uses a time test, not the boundary ring | §2.7, §5.7 |
| C3: four `rmp` touch points added to the new setting's list | §2.1, §5.6 |
| C4: `voiceControl_noteOnLayers()` is the flags enqueue; Colloid's gate tests bit 0 | §2.5, §5.2, §5.3 |
| C5: Q12's feature is the **key hold**; the mask is `seq_susHoldMask` (S081's "live hold" is a different thing) | §4.8, §5.5 |
| C6: stop does not end a key hold | §4.3, §5.5 |

P5, the generator and the arpeggiator, is decided after that test (`S106_P3_ARP_GENERATOR_SUSTAIN.md`
§8).

**Source:** `S106_P3_ARP_GENERATOR_SUSTAIN.md` §3–§7, which this document supersedes. It adds
your two label changes (§3). It also supersedes `DRAFT_SEQ_SUS_LEGATO_SPECIAL_VALS.md`.

**Names in this document:**
- `rlt` is the roll special (shown as `rol` today).
- `len` is the step length special (shown as `fil` today).
- The internal identifiers do not change (§3).

**Labels:**
- **Code:** read from the tree, with a location (base `adfdb720`). The deep dive re-checks line
  numbers against its own base.
- **Measured:** taken from a build, with the source.
- **Est.:** an estimate, with its basis.
- **Verify:** for the deep dive. Used only where the work is an enumeration the dive owns.
- **(Qn):** a behaviour you decided in §13. (Revision 1 marked these "Proposal".)

**Binding rules** (`MEMORY.md`):
- RAM growth needs your sign-off (§6.1);
- no per-sample DSP cost increase, and per-block work counts (S089 P2, S093);
- the TIM3 order and the step-reset rule do not change;
- no backward compatibility;
- automation priority is unchanged;
- no step edits `MEMORY.md` or `knowledge_files/` (§11).

---

## 0. Summary

- **Four new `rlt` values:** `sus` 10, `leg` 11, `s-l` 12, `rel` 13. They are settable from the
  STEP menu on every track. Colloid acts on them; every other instrument plays them as plain
  steps.
- **The hold reuses the Colloid gate.**
  - A Colloid note already holds while `held = susEff || gateLeft > 0`
    (`ColloidVoice.c:1435–1437`).
  - A `sus` trigger passes an open gate instead of the step length.
  - `rel` closes the gate through the existing release request.
  - Your rule "release only if neither shows a sustain" is then that existing `||`.
  - The render path gets no new per-block code and no new state.
- **Legato** skips the three envelope-stage writes of a Colloid trigger, and also the per-note
  draws and the wavetable, scan and PWM starts (Q25). The flags ride in spare bits 6/7 of the
  trigger's `layers` byte; Tetrakt reads only bits 0..3.
- **The `sus` track setting** (sustain mode):
  - a third per-track mask in the Pattern region, beside `lop` and `rmp`, with the same touch
    points (+17 B);
  - on a third screen of the STEP track-settings page;
  - default `off`. P5 sets it `on` when a track's generator becomes the arp.
- **Recording in sustain mode** reuses live record's held-roll slot and its single release entry
  point. MIDI normal mode gains a held-key count (+7 B). A note held longer than one step
  records `sus`, and the final release records `rel`.
  - Releases are quantised by the quantise setting; with quantise on a recorded note lasts at
    least one step (Q23). With quantise off a short note records its `len` (Q24).
  - An overlay gesture that starts on a held track ends the hold with no write (Q22).
- **Key hold (Q12):** in sustain mode a live single on a Colloid holds until the last key-up.
  Its release is ordered against the next note (§5.9).
- **Labels:** `rol` becomes `rlt` "Step" "Roll/Trg", and `fil` becomes `len` "Step" "% Length".
  These are two string changes and 0 B.
- **Cost (Est.):** RAM +25 B; flash ≈ +2.3..3.9 KB; no per-sample or per-block change. The
  approved budget is +4,500 B linked (§6.2, Q16).

---

## 1. Decisions already made (you, 2026-11-29)

| # | Decision |
|---|---|
| D1 | Four new values under the roll special: `sus`, `leg`, `s-l`, `rel` |
| D2 | `rel` releases at the end of its step and respects note length (`len`) |
| D3 | Colloid respects both its own automatable sustain row and the sustain special: it releases a note only if neither shows a sustain |
| D4 | A ninth track setting `sus` sets the track's sustain mode. The default is `off`; it is set `on` when the track's generator is set to the arpeggiator (that part is P5) |
| D5 | With sustain mode on, a note recorded by MIDI, the PERF overlay (non-roll), or chromatic mode that is held longer than one step is recorded with `sus` and held until a `rel`. The `rel` is recorded when all MIDI notes and trigger events are released |
| D6 | The roll special reads `rlt` / "Step" / "Roll/Trg", to document its two uses |
| D7 | The step special shown as `fil` reads `len` / "Step" / "% Length" |
| D8 | P4 is implemented and tested on hardware before P5 is evaluated |

---

## 2. What exists (Code)

### 2.1 The track-settings page and its storage

- **The page:** SEQ_PAGE sub-page 0 (`menuPages.h:165–168`) has 8 cells: `len scl shf run ch nte
  lop rmp` (this `len` is the track length).
  - It shows them as two four-cell halves. A VOICE re-press toggles the halves
    (`menu_toggleStepTrackSettingsHalf()`, `menu.c:21207`; `buttonHandler.c:3620–3623`).
  - Sub-pages 1 and 2 are the step specials (`menuPages.h:176`, `:179`), joined by a scroll
    chain (`menu.c:16277–16293`, S079 fix 1).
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
    `:307`), appended so no Global id is renumbered;
  - **(revision 2, C3)** four more `rmp` sites:
    - the region init (`PatternData.c:1040`);
    - the menu dtype table (`menu.c:1350`, `DTYPE_ON_OFF`);
    - the mirror case in `menu_parseGlobalParam()`, which keeps the settings-load replay from
      writing Pattern data (`menu.c:20530`);
    - track copy and track clear (`copyClearService.c:879`, `:1060`).
- **The PAT4 header has room.** It is 160 B: 48 + 7 tracks × 16 (`PatternData.h:175–190`). The
  writer clears it (`memset`, `filesystem.c:3436`) and sets only bytes 0..5 of each track
  header. Byte 6 is therefore zero in every existing file.
- **The region size:** the region tail is 32 B, asserted at three sites (`PatternData.h:147`,
  `PatternData.c:44`, `presetManager.c:3570`). `sizeof(pat_scene_region_t)` is 10,528 B, for 16
  regions plus `pat_background_region` (`PatternData.c:86`).

### 2.2 The roll special

- **Names and limits:**
  - `stepRollRateNames` has 10 entries (`MenuText.h:562`);
  - `seq_rollPpq()` (`sequencer.c:3293`) returns 0 for rate > 9;
  - the STEP clamp is 0..9 (`menu.c:7076–7085`);
  - `menu_getRollRateName()` maps > 9 to `off` (`menu.c:13233–13243`).
- **Every playback test of the value is zero or non-zero:**
  - `seq_rollCarries()` (`:3378`);
  - the roll cut (`:3764`);
  - the deferral's roll flag (`:3931`);
  - the carry stretch (`:3954`);
  - the roll-or-plain branch (`:3963–3967`);
  - the deferred fire, which uses the `:3931` flag (`:6733`, `:6747–6759`).
- **The hazard:** a value 10..13 today enters `seq_rollBegin()`, which returns at `ppq == 0`
  without firing. The step is silent.
- **No stored Pattern holds a value ≥ 10,** because the clamp has always been 9 or lower.
- **What does not change:** `perfBtnTypeNames` (`MenuText.h:582`) maps overlay types 6..14 to
  step indices 1..9 only. `copyOps.c:588` copies the byte as data.

### 2.3 Specials on empty steps

- Every step event reads the specials and the condition before it tests the trigger bit
  (`sequencer.c:3724–3730`: "a non-trigger step is still a complete playback step").
- The STEP menu writes specials with no active-step test (`menu_broadcastStepSpecial()`,
  `menu.c:4306`).
- `pat_setStepRoll()` (`PatternData.c:1861`) keeps the trigger bit.

### 2.4 The note gate, TIM3 to Colloid

- **The length window (TIM3):**
  - `seq_lenStart()` (`sequencer.c:3397`) opens `seq_lenWindow[t]` (`:714`) for `len` < 100;
    `len` ≥ 100 opens no window.
  - `seq_processRollTicks()` counts it down and calls `instrumentManager_requestGateRelease(t, 0)`
    (`:6837–6838`).
  - A track's next trigger replaces the window.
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
  `susBreak` (`:2274`). `Colloid_gateRenew()` sets one step (`:2281`). Both are foreground calls
  (main loop or render context, never TIM3; `:2271`).
- **When a release request is consumed (revision 2, C1):**
  - the slot async reads it (`InstrumentManager.c:3014`) after the render pass has fired its
    triggers (`MidiVoiceControl.c:559`, step 4 of `voiceControl_processPending()`);
  - no trigger clears it (`instrumentManager_triggerTrack()`, `InstrumentManager.c:3338`).

  A request and a trigger that are both pending at the start of one pass therefore act as
  trigger-then-release: the new note's gate is closed in its first block.
- **What else a first hit restarts** (`Colloid_triggerVoice()`, `:1268–1333`):
  - the LFO retrigger, which follows each LFO's own retrigger selector (`lfo.c:437`);
  - velocity modulation;
  - one random draw per oscillator (`rnd[]`, `:1307–1310`);
  - the wavetable frame latch (`col_wtbTrigger()`; "a held note never steps between frames",
    C-D4, `:706`), or for `wts` a rejoin (`oscLive = 0`);
  - for PWM, the widths placed on their targets with no glide (`:1318–1332`).

  The async binds a changed wavetable on its own (`:1502–1503`).

### 2.5 The trigger path

- **The pending trigger:** `{voice, note, vel, layers}` (`MidiVoiceControl.c:91–96`). `layers`
  is a Tetrakt mask in bits 0..3; 0 means the `lon` row.
- **`seq_triggerVoice()`** (`sequencer.c:2452`) drops the voice's queued triggers, enqueues with
  `layers` = 0, and sends track MIDI out. `seq_triggerVoiceLayers()` (`:2506`) keeps the queue
  and sends no MIDI out.
- **`voiceControl_noteOnLayers()`** (`MidiVoiceControl.c:394`, revision 2, C4) already enqueues
  `{voice, note, vel, layers}` with the pending-reset bit, without dropping the queue.
- **The reset flag:** only the first popped trigger of a voice in a pass gets the reset
  (`voiceControl_popPendingBatch()`, `:216`). It reaches the Colloid as `first`.
- **The fire path is inlined into `audio_check_and_render()`** (`MidiVoiceControl.c:124`,
  comment). Its single funnel is `instrumentManager_triggerTrack()` (`InstrumentManager.c:3338`):
  - Colloid case `:3406–3418`;
  - Tetrakt passes `layers` on (`:3445–3451`);
  - Alkaline gets the step length for its own 7/12-step gate;
  - Katran has no gate.

### 2.6 What ends a Colloid note today

- the gate running out (one step after a first trigger), or a length or roll window's release
  request;
- mute: `instrumentManager_requestGateRelease(t, 1)` (`sequencer.c:7729`);
- a Scene or track change with no trigger or `sus`-on automation on the first step
  (`Colloid_changeDecide()`, `ColloidVoice.c:2297`).

**Transport stop releases nothing.** `voiceControl_noteOff(0xFF)` (`sequencer.c:7509`) only
drops pending triggers (`MidiVoiceControl.c:432–445`).

**A once-mode track that finishes** sets `SEQ_PLAY_STATE_STOPPED` (`sequencer.c:3625`) and has
no further step events.

### 2.7 Live record

- **`liveRec_triggerIn()`** (`LiveRecord.c:1402`) places a hit, then `liveRec_commitHit()`
  (`:1208`) writes it through `pat_recordStep()`.
- **What a recorded step looks like:** `pat_recordStep()` always sets the trigger. With roll 0
  it clears roll, `len` and rhythm (`PatternData.c:885–888`), so a plain recorded hit stores no
  length.
- **The held-roll span is the precedent for recording a held gesture:**
  - a per-track slot `liveRec_roll_t` (8 B × 7, `LiveRecord.c:143–154`);
  - the span writer in the ring drain (`:451`);
  - the end write with the release's own placement (`liveRec_endRoll()`, `:1308`);
  - one release entry, `liveRec_rollRelease()` (`:1620`).
- **Where hits and releases are placed (revision 2):**
  - a hit is quantised by the quantise setting (`seq_quantiseTick()`, `LiveRecord.c:1483`), then
    placed by `seq_placeFromSnapshot()`, with the MIDI arrival-time correction (`age_us`);
  - the held-roll end is **not** quantised: it passes the raw sub-tick fraction (`:1326`). P4's
    releases follow the hits instead (Q8, Q23).
- **The boundary ring reaches few tracks (revision 2, C2).** `seq_recRingPush()` pushes only for
  the recording track `rtk` and tracks with a live-hold bit (`sequencer.c:1369–1371`). Live record
  records any track that plays the target Scene, so most tracks get no ring entries.
- **The S081 "live hold"** (F-P): `seq_setLiveHold()` / `seq_liveHoldMask` (`sequencer.c:1442`,
  `:1258`) is set while a held roll records; TIM3 then skips the track's stored triggers. Only the
  roll start sets it (`LiveRecord.c:1545`). It is not the key hold of §4.8.
- **Specials-only writes that keep the trigger** exist: `patSvc_setStepRoll()` and
  `patSvc_setStepFill()` (`PatternStackService.c:1797`, `:1830`).

### 2.8 Note sources and their releases

- **MIDI, normal mode:** `midiNoteMode_noteOn()` triggers and reports a single
  (`MidiNoteModes.c:648–650`). `midiNoteMode_noteOff()` ignores normal mode (`:654–664`), and
  no held state exists.
- **Chromatic keyboard singles** go through `midiNoteMode_noteOn()` (`buttonHandler.c:1651`),
  and their key-ups are MIDI note-offs. Chromatic flams and rolls use the overlay.
- **PERF BAR overlay gestures** (panel, overlay MIDI, chromatic flams/rolls) all end in
  `buttonHandler_overlayEndTrack()` (`buttonHandler.c:1263`). It already calls
  `liveRec_rollRelease(track)`.
- **Order on a note-off** (`MidiNotes.c:171–176`): the overlay first, then the note mode. The
  overlay takes every note-on while it is active (`:181–186`).
  - **Every** note-off reaches `midiNoteMode_noteOff()`, including notes the overlay took.
  - A note-on for a muted track returns before both (`:178`).
- **The overlay key-up drops the voice's queued triggers** (`voiceControl_noteOff(track)`,
  `buttonHandler.c:1271`). `midiNoteMode_noteOff()` drops nothing.
- **All buffered MIDI is dispatched in one main-loop call** (`midi_service()`, `main.c:292`),
  between two render passes (revision 2, C1). A note-off and the next note-on sent at the same
  timestamp (an external sequencer at full gate) reach the same pass.

### 2.9 Track MIDI out

Each note-on ends the track's previous note (`midiOut_trackTrigger()`, `MidiOut.c:273–289`).
Notes end at the next trigger, at stop or at mute. No length window sends a note-off.

### 2.10 Labels

- **Static cells take their three labels through `valueNames[]`** (`menu.c:1367`), from the
  pools in `MenuLabels.c`:

  | Cell | Row in `valueNames[]` | Today |
  |---|---|---|
  | roll | `{SHORT_ROLL_RATE, CAT_STEP, LONG_ROLL_RATE}` (`menu.c:1481`) | `rol` / "Step" / "RollRate" |
  | step length | `{SHORT_ROLL_FILL, CAT_STEP, LONG_ROLL_FILL}` (`menu.c:1483`) | `fil` / "Step" / "Fill" |

  The strings are at `MenuLabels.c:45` (short) and `:168` (long).
- **`SHORT_ROLL_RATE` has a second user:** the retired `TEXT_ROLL_SPEED` row (`menu.c:1408`).
  It has no cell in any page table (S081 A3-5).
- **Display only:** the only short-name readers outside the menu are the Effect descriptors
  (`menuEffects.c:578`, `EffectsManager.c:530`), which do not use these entries. No file or
  MIDI format stores these labels.
- **Widths:** short names are 3 characters and long names 8 (`longNames[][10]`). "Roll/Trg" and
  "% Length" are 8 each.
- **Existing entries:** `len` already exists as `SHORT_LENGTH` (`MenuLabels.c:22`), the track
  length. `sus` and "Sustain" exist in the descriptor pools (`:66`, `:188`), as Colloid's row.
- **The condition `fil`/`!fl`** (`MenuText.h:547`, fill mode) is a different item and keeps its
  name.

### 2.11 The tree as found

- **Run-2 leftovers:** `Core/Bank/Scene/Pattern/GeneratorEngine.c/.h`,
  `Core/Menu/menuGenerator.c/.h`, five `tools/dsp_test/modules/` tests (`autosave_scene`,
  `gen_engine`, `scene_targets`, `seq_routing`, `seq_scenemask`), `tools/dsp_test/gen_host.h`,
  their build outputs and `tools/dsp_test/baselines/s106p1/` are untracked. They are not in the
  `Makefile` or the host Makefile: both list their sources explicitly (host `all`,
  `tools/dsp_test/Makefile:66`), and no tracked file includes them. P4 leaves them in place (Q26).
- **`build/lxr02.elf` is the run-2 tree**, not the base.
- **Base figures (Measured, run 2's B-1, 2026-11-29, on this source):** flash 710,780 / 753,664
  B (headroom 42,884), ITCM 15,424, `.bss` 289,052, `.data` 460.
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

- **Known host failures at the base:** `voice_control` 14, `alkaline` AL-OD0, and `colloid`
  CO-PWG when it trips (`S106_P1_IMPLEMENTATION.md` §14.4 S8).

---

## 3. Labels (D6, D7)

| Cell | Short | Category | Long | Change |
|---|---|---|---|---|
| Roll special (`PAR_STEP_ROLL`) | `rol` → **`rlt`** | Step | "RollRate" → **"Roll/Trg"** | the strings of `SHORT_ROLL_RATE` and `LONG_ROLL_RATE` |
| Step length (`PAR_STEP_FILL`) | `fil` → **`len`** | Step | "Fill" → **"% Length"** | the strings of `SHORT_ROLL_FILL` and `LONG_ROLL_FILL` |

- **Cost:** 0 B; the pool widths are fixed.
- **The retired `TEXT_ROLL_SPEED` row** shares `SHORT_ROLL_RATE` and would read `rlt` too. It
  has no cell.
- **Unchanged:**
  - identifiers (`PAR_STEP_ROLL`, `PAR_STEP_FILL`, `sp.roll`, `sp.fill`, `PAT_SPECIAL_ROLL_BIT`,
    `PAT_SPECIAL_FILL_BIT`, `seq_lenStart()`, the enum names);
  - the Pattern format and the values;
  - the `fil` condition.

  Q18 asks whether to rename the identifiers too; the recommendation is no.
- **A duplicate short name:** after the change, `len` names both the track length (sub-page 0,
  "Pattern" "Length") and the step length (sub-page 1, "Step" "% Length"). They are on
  different screens, and the full view's category tells them apart (Q19).
- **Code comments:** new code calls the step special `len`. Existing comments that say `fil`
  are not swept.

---

## 4. Behaviour

### 4.1 Values

| `rlt` | Name | Meaning |
|---:|---|---|
| 0 | `off` | plain step (unchanged) |
| 1..9 | rates | the roll engine (unchanged) |
| 10 | `sus` | the step's note holds (no release) until a `rel`, or until something in §4.3 ends it |
| 11 | `leg` | the step's note is legato: no restart of attack and decay. Its gate is normal (one step, or `len`) |
| 12 | `s-l` | legato, and the note holds as `sus` |
| 13 | `rel` | the held note releases at this step's `len` point. `len` 100 = the end of the step |

The `rlt` display list becomes `off 1/8 8tr 16 16t 32 32t 64 64t 128 sus leg s-l rel`. The order
follows your listing (Q1).

### 4.2 Playback

| Value | On a step with a trigger | On an empty step |
|---|---|---|
| `sus` | trigger with an open gate. `len` is ignored (`sus` wins, P1 FQ7) | nothing (Q4) |
| `leg` | legato trigger. The gate is one step, or the `len` window | nothing |
| `s-l` | legato trigger with an open gate. `len` is ignored | nothing |
| `rel` | plain trigger, then release at the `len` point (`len` 100: the step's end) | release at the `len` point |

- **Conditions apply to all four.** A step whose condition fails does nothing.
- **Shuffle and micro-timing** defer a trigger as today. A deferred trigger keeps its value's
  meaning. `rel` on an empty step measures `len` from the step start.
- **A `rel` window and the next step:** the next step's trigger replaces the window, as any
  trigger replaces a length window today. A `rel` at `len` 100 followed by a note therefore
  releases nothing that the new note needs.

### 4.3 What ends a hold

A hold is a note that a `sus` or `s-l` trigger opened.

- the `rel` window's end;
- **any other first trigger on the slot** (plain, `leg`, a roll's first hit, `rel` on an active
  step). That trigger gives the note a normal gate (Q5): it is what the gate does today.
  Sustain-mode recording produces this case only over stored triggers (overdub, §10 R2) and
  when an overlay gesture starts inside a hold (R5, Q22);
- a new `sus` or `s-l` trigger, which opens a new hold;
- mute (forced, as today);
- a Scene or track change, by the existing rule (`Colloid_changeDecide()`);
- **transport stop (new):** a track holding from a `sus` or `s-l` trigger (`seq_susHoldMask`,
  §5.5) gets `requestGateRelease(t, 0)`. Tracks not holding are unchanged. A key hold (§4.8) is
  not ended by stop (C6);
- **once-mode stop (new),** at `sequencer.c:3625`, the same.

A `sus` with no reachable `rel` holds until one of these (Q6). There is no release at the loop
wrap, so a hold may wrap (for example `sus` on step 12, `rel` on step 2).

### 4.4 Colloid's `sus` row and the special (D3)

The note holds while the row's effective sustain holds or the gate is open. A `rel` closes only
the gate. With `col_sustain` on and the transport running, the note still holds after `rel`.

### 4.5 Other instruments

- `sus`, `leg` and `s-l` play as plain steps, and `rel` does nothing, as every non-Colloid type
  already ignores release requests (§2.4).
- Alkaline keeps its own 7/12-step gate and slide (Q13).
- The values are recorded on every instrument (§4.7), because P5's arp uses `sus`…`rel` as its
  gate on any track.

### 4.6 The `sus` track setting (sustain mode)

- **Storage (Q2):** a per-track mask `track_sustain_mode` in `pat_scene_region_t`,
  after `track_auto_smooth`:
  - bit t on = the mode is on for track t;
  - default 0, and a zero-filled region reads `off`;
  - stored in PAT4 track-header byte 6, so old files read `off` and the file version is
    unchanged;
  - every `lop`/`rmp` touch point in §2.1 gets the same one line, including the four added in
    revision 2 (C3).
- **Menu (Q3):** `sus` / "Track" / "Sustain", values `off`/`on`. It may reuse the
  existing `sus`/"Sustain" pool entries (§2.10). It goes on a third screen of the STEP
  track-settings page (SEQ_PAGE sub-page 3, cell 0), reached:
  - by the VOICE re-press toggle, which cycles first half → second half → `sus` → first half;
  - by scrolling right from `rmp` (and left back), the S079 chain idiom.

  It is not automatable: the STEP held-step overlay maps only positions 0..2
  (`menu_seqCellToTrackTarget()`, `menu.c:4344`).
- **What the mode does:** it governs recording (§4.7) and the live sound (the key hold, §4.8,
  Q12). Playback acts on the stored values whatever the mode is.

### 4.7 Recording in sustain mode (Q7–Q11, Q15, Q22–Q24)

**Applies when:**
- live record is writing (LATCH or OVERDUB, transport running);
- the track's sustain mode is on in the Scene the track plays;
- the source is one of:
  - a MIDI note in normal or layer mode;
  - a chromatic-keyboard single (a MIDI note);
  - a PERF BAR overlay single;
  - an overlay flam's main hit (Q10).

**Not covered:**
- overlay rolls, which are recorded as spans exactly as today;
- paraphonic mode, which keeps its `col_sustain` automation recording (Q10).

**Terms:**
- A track's **hold** is open from a key-down with no other key of the track down, until the
  last key-up.
- For MIDI and chromatic singles, a key is a note.
- For the overlay, the one gesture per track is the key.
- A hold's **latest note** is its last note-on; with one note it is the first note.
- A hold's **source** is what opened it: a note-mode key (MIDI, chromatic) or the overlay (Q22).

| # | Event | Written |
|---|---|---|
| R1 | First note of a hold | the hit as today (plain, at its placement). If the hold lasts **longer than one step interval** (Q7), measured from the note's placed position to the release's placed position, the note's step is changed to `sus`. The change is written as soon as the live time passes one step interval after the placed start (a time test, §5.7), or at the release. If the release's placement then gives no more than one step (quantise can round it back, Q23), the release writes the step plain again |
| R2 | A note-on while the hold is open | the hit at its placement with `s-l` if the slot is a Colloid whose amp stage is attack, decay or sustain at the note-on; otherwise with `sus` |
| R3a | Last key-up: a single note whose placed duration is no more than one step | quantise off: the step's `len` = the release point minus the step's micro-timing (at least 1), so playback ends where the key did (Q24). Quantise on: nothing more; the note plays one step (Q23) |
| R3b | Last key-up placed in the step of the hold's latest note (that note is not the first) | that step's `s-l` becomes `leg` and `sus` becomes plain. Quantise off: its `len` = the release point minus the step's micro-timing (at least 1), so the note's own gate ends at the release. Quantise on: no `len`; the note keeps its whole step (Q23). No `rel` |
| R3c | Last key-up anywhere else | `rel` on the step containing the release, with `len` = the release's delay. A release at delay 0 goes on the step before, at `len` 100; if that is the latest note's step, R3a or R3b applies instead, with no `len`. The trigger bit is not changed. If the `rel` step holds a trigger, no `rel` is written: that trigger already ends the hold (§4.3) |
| R4 | A take boundary (REC off, Scene change, `rtk` change, position break) with a hold open | the hold ends with no further write, as an open roll does (`liveRec_newTake()`). A start already written `sus` then holds in playback until §4.3 ends it (Q15) |
| R5 | An overlay gesture starts on a track with an open hold of either source: a single, a flam main, or a roll hit that opens a span (Q22) | the hold ends first with no further write. The gesture's own first hit ends it in playback (§4.3, Q5). This covers a MIDI hold when the overlay is switched on, a held overlay single replaced by a new gesture, and a held single that BAR or CC2 turns into a roll |

**Common rules:**
- **Placement (Q8, Q23):**
  - a release is placed like a hit: quantised by the quantise setting, then placed by
    `seq_placeFromSnapshot()`, with the note-off's MIDI arrival-time correction
    (`midiNotes_ageUs()`; panel and overlay releases have age 0). The held-roll end, which
    places exactly (§2.7), is not the model;
  - with quantise `off`, releases are exact;
  - with quantise on, **a recorded note lasts at least one step**. A release that would be
    placed in its own note's step (on the trigger, or later in that step) is placed at the start
    of the next step instead. Its own note is the hold's latest note.
- **Source (Q22):** only the source that opened a hold can end it with a release write.
  Note-offs of notes the overlay took also reach the note mode (§2.8); they find no hold of their
  source and write nothing.
- **Non-Colloid tracks:** R2 writes `sus` only, and R3a/R3b write plain with `len` (quantise
  off). `leg` and `s-l` are never recorded on a non-Colloid.
- **Outside sustain mode nothing is recorded with these values** (Q9).

### 4.8 The key hold: the live sound in sustain mode (Q12)

- **The name (C5):** "key hold", not "live hold". S081's live hold (`seq_liveHoldMask`, §2.7)
  is the held-roll silencing of stored triggers, and it is unchanged.
- **The problem without it:** a live MIDI or overlay single on a Colloid plays a one-step gate
  today, whatever the key does. In sustain mode it would be recorded as held, but heard short.
- **The rule:** with sustain mode on, a live single on a Colloid (the §4.7 sources) triggers
  with the open-gate flag (`s-l` per R2 when the hold is open). The track's last key-up sends
  `requestGateRelease(t, 0)`. This works with the transport stopped too.
- **Stop does not end a key hold (C6).** A key that is still down keeps its note until its
  key-up, as the paraphonic hold does (Colloid `midiHold`, §2.4).
- **Ordering against the next note (C1).** The key-up's release and the next key-down's trigger
  can reach the same render pass (§2.4, §2.8). §5.9 orders them, so the new note is not cut and a
  very short note does not stick.
- **Short notes:** with quantise off a short note records its `len` (Q24), so playback matches
  what was heard. With quantise on it sounds for its key length but records one step (Q23).

### 4.9 Not in P4

- the generator and the arp;
- removing audio-out automation (P5);
- a MIDI note-off at `rel` (Q14);
- Alkaline acting on the values;
- the PERF overlay type list (unchanged);
- portamento.

---

## 5. Design: reuse first

| Requirement | Existing mechanism (Code) | P4 change |
|---|---|---|
| Four values, settable from the menu | `stepRollRateNames`, the clamp, the name lookup (§2.2) | +4 names; clamp and lookup bound 13 |
| The labels | `valueNames[]`, `MenuLabels.c` | two short and two long strings (§3) |
| 10..13 never reach the roll engine | the five zero tests | one class macro `SEQ_ROLL_IS_RATE(r)` (1..9); the dispatch in two small static helpers (§5.1) |
| A held note | `gateLeft` set at a first trigger | a hold trigger passes the open gate 0x7FFFFFFF as its step length. No new state |
| Release at `rel` | `seq_lenWindow` → `requestGateRelease(t, 0)` | a `rel` window: `len` 100 = one whole step (§5.4) |
| D3 | `held = susEff \|\| gateLeft > 0` | nothing |
| Legato | none; every trigger writes three stages and restarts the per-note draws and the oscillator starts | one mode bit skips the stage writes, the draws and the starts (§5.3, Q25) |
| Moving the flags | `layers`, bits 0..3 Tetrakt; `voiceControl_noteOnLayers()` | bit 6 = hold, bit 7 = legato; stripped before Tetrakt and MIDI out (§5.2) |
| End-of-playback release | mute and the Scene rule exist; stop and once-stop release nothing | a 1-byte mask `seq_susHoldMask`; stop and once-stop release the held tracks (§5.5) |
| The setting | the `lop`/`rmp` masks | a third mask at the same touch points (§5.6) |
| Recording a held gesture | the held-roll slot, end write, `liveRec_rollRelease()` from `buttonHandler_overlayEndTrack()` | a hold kind with its source on the same slot; one release entry that takes the source (§5.7, Q22) |
| R1's early change | none (the ring reaches only `rtk` and live-held tracks, §2.7) | a time test in `liveRec_service()` (§5.7) |
| `rel` on an empty step | `patSvc_setStepRoll()` / `patSvc_setStepFill()` | reused (two queued ops, or one combined op: the dive decides) |
| Normal-mode MIDI releases | none | a held count per track; the last key-up calls the release entry |
| The amp stage for `s-l` | none | a read-only accessor: one byte read, "not sounding" for a non-Colloid |
| A key hold's release vs the next note | none; the request is consumed after the pass's triggers (§2.4) | the ordering rule (§5.9) |

### 5.1 Roll classes and extractable dispatch

- **The class macros:** `SEQ_ROLL_IS_RATE(r)` (1..9), `SEQ_ROLL_HOLDS(r)` (`sus`, `s-l`),
  `SEQ_ROLL_LEGATO(r)` (`leg`, `s-l`) and `SEQ_ROLL_REL` (13), in `sequencer.h`.
- **The rate tests:** the five rate tests of §2.2 become `SEQ_ROLL_IS_RATE()`. Rates 1..9 keep
  identical behaviour.
- **The roll cut (`:3764`)** ends a running roll at any firing step that is not a rate, so a
  firing `sus` cuts a roll as a plain step does.
- **Two helpers hold the dispatch** (L14 of the P2 lessons, so the host test can extract it):
  - `seq_fireStepTrigger(track, &sp)` chooses the roll engine or the plain path;
  - `seq_firePlainStep(track, &sp, vel, note)` picks the trigger flags and the window:
    - `sus`/`s-l`: no window;
    - `rel`: the `rel` window;
    - otherwise `seq_lenStart()`.
- **Both callers use the helpers:** the on-time branch (`:3963–3967`) and `seq_fireDeferred()`
  (`:6747–6759`, which already re-reads the specials).
- **On an empty step,** the step event's no-trigger path calls the `rel` window when the value
  is `rel` and the condition passes.

### 5.2 Trigger flags

- **One flags argument, not one twin per flag:**
  - `seq_triggerVoice()` becomes a wrapper of `seq_triggerVoiceEx(track, vel, note, reset,
    flags)`. That keeps the drop-and-enqueue and MIDI out.
  - Flags are set only on first triggers (reset 1). The enqueue for them is the existing
    `voiceControl_noteOnLayers()` (C4), after the drop. voiceControl gets no new entry.
  - Run 1's `voiceControl_noteOnLegato()`/`seq_triggerVoiceLegato()` twins are not repeated.
- **In `instrumentManager_triggerTrack()`:**
  - Tetrakt and `midiOut_trackLayers()` get `layers & 0x0F`;
  - Colloid/`clx` gets step length 0x7FFFFFFF when the hold bit is set, and the legato bit in
    `first` (§5.3);
  - every other type ignores both bits.
- **Track 7 on slot 5:** the flags travel with the triggering track; the step length is still
  the triggering track's.

### 5.3 Colloid

- `Colloid_triggerVoice()`'s `first` argument carries a second bit, `COL_TRIG_LEGATO`. The gate
  test `if (first)` (`:1299`) becomes a bit-0 test (C4).
- **When the legato bit is set (Q25), these are skipped:**
  - the three stage writes (`:1282`, `:1283`, `:1303`);
  - the per-oscillator draws (`rnd[]`, `:1307–1310`);
  - the oscillator starts: `col_wtbTrigger()`, the `wts` rejoin and the PWM width placement
    (`:1311–1332`).

  The note then changes pitch through `slw` with no new attack and no jump in frames, widths or
  spread (C-D4). A wavetable change on a legato step is still bound by the async (`:1502–1503`),
  so no binding goes stale.
- **Kept, as for a first hit:** note, velocity modulation, gate, `susBreak`/`changeArm` clears,
  and the LFO retrigger. The LFO retrigger follows each LFO's own retrigger selector.
- **No twin and no shared static body** (run 1's `col_trigger` was 644 B under LTO).
- **No per-block change.** The open gate is the existing `gateLeft`, at 13.5 hours of samples.

### 5.4 The release window

`seq_relStart(track, len)` is a sibling of `seq_lenStart()`:
- window = step interval × `len` / 100 in whole ticks, at least 1, so `len` 100 is one whole
  step;
- the end is the existing countdown and request;
- the end also clears the track's hold bit (§5.5).

The window is opened:
- at the step event for an empty `rel` step;
- by `seq_firePlainStep()` for an active one, on time or deferred.

### 5.5 The hold mask and the end-of-playback releases

- **`seq_susHoldMask`** (1 B; the name keeps it apart from S081's `seq_liveHoldMask`, C5):
  - **set** when a step's `sus` or `s-l` trigger fires, on time or deferred (TIM3);
  - **cleared** by any other first trigger of the track, its `rel` window's end, mute, stop,
    once-stop, and the per-track and whole-Scene change paths;
  - every write outside TIM3 (a live trigger through `seq_triggerVoiceEx()`, stop, mute) holds
    PRIMASK.
- **Its readers:**
  - transport stop (`seq_setRunningEx()`, foreground);
  - once-stop (`sequencer.c:3625`, TIM3).

  Each sends `requestGateRelease(t, 0)` per set bit and clears it.
- **Normal notes keep today's stop behaviour.** Only held tracks change.
- **Tracks 6 and 7:** a bit left set on one of them after the other retriggered slot 5 is
  harmless (a release of an already-closed gate).
- **Key holds (§4.8) are not in the mask (C6).** A key hold's trigger sets no bit, so stop
  leaves a key that is still down sounding; its key-up releases it. A key hold needs no state of
  its own: it is open while the track's held count (row N) or its overlay gesture is down.

### 5.6 The track setting

- **The field and its touch points:** `track_sustain_mode` gets the same touch points as
  `track_auto_smooth` (§2.1):
  - the field, and the tail asserts 32 → 33 at all three sites;
  - the setter/getter `pat_setTrackSustain()`/`pat_trackSustain()`, modelled on
    `pat_setTrackAutoSmooth()` (96 B measured);
  - the region copy;
  - the `PRESET_TRACK_REGION_BITS` entry;
  - PAT4 byte 6 in the writer and the three readers;
  - `PAR_TRACK_SUSTAIN`, appended as `PAR_TRACK_LOOPABLE`/`PAR_TRACK_AUTO_SMOOTH` were, so no
    Global id is renumbered;
  - a `TEXT_TRACK_SUSTAIN` label row;
  - `pat_applyTrackSettingsToMenu()`;
  - the commit in `menu_cellCommitValue()`;
  - **(C3)** the region init (`PatternData.c:1040`, off), the dtype entry (`menu.c:1350`,
    `DTYPE_ON_OFF`), the mirror case (`menu.c:20530`, no write from the settings-load replay),
    and track copy and clear (`copyClearService.c:879`, `:1060`; clear sets it off).
- **Reuse:** the three PAT4 readers repeat one track-header loop. P4 moves it into one static
  helper that all three call, which shrinks `filesystem.c` and makes the decode testable (HT6).
- **Menu:**
  - a sub-page 3 row in `menuPages.h`;
  - the toggle cycle in `menu_toggleStepTrackSettingsHalf()`;
  - the scroll chain beside `menu.c:16277–16293`.
- **Checked (revision 2):**
  - every Pattern header, AutoSave's included, is built by `filesystem_patternBuildHeader()`
    (`filesystem.c:3430`; callers `:16735`, `:16902`, `:22029`), so byte 6 needs no further
    change;
  - only the three tail asserts quote the region size. The struct is `packed`, and
    `SCB->CCR.UNALIGN_TRP` is clear (no source sets it);
  - the knob automation write/clear paths act only on sub-page 0 (`menu.c:4438–4440`,
    `:4519–4521`).
- **Verify:**
  - that the linked code has no LDRD/LDM/STRD on a region member (§10 R4);
  - that the endless-pot mapping, the cell resolver, the VOICE re-press handler
    (`buttonHandler.c:3620–3623`) and the step-edit code accept a SEQ_PAGE sub-page 3 that is not
    a step-specials page.

### 5.7 Live record

- **The hold state (Q22: row L stays 0 B).**
  - The hold reuses the track's 8 B `liveRec_roll[]` slot with a new kind flag.
  - Revision 1 claimed a held roll and a hold never coexist on one track. The check found two
    cases where they do (§2.8): a MIDI hold when the overlay is switched on, and a VOICE overlay
    gesture while a MIDI key holds the track.
  - R5 settles both: the overlay gesture's start ends the hold first, so one slot is enough.
  - **The fields fit in 8 B:** flags (kind, source, `sus` written, latest value `sus`/`s-l`),
    start step, start delay, latest note step, latest note micro-timing, and the placed start's
    master tick (low 16 bits, for the time test). The dive picks the layout; a union view of the
    slot is allowed.
  - **The hold sets no `seq_setLiveHold()` bit.** F-P stays roll-only, and stored triggers keep
    playing under a hold (Q5, §10 R2).
- **The R1 time test (C2):**
  - in `liveRec_service()` (500 Hz), for each open hold not yet written `sus`, the live master
    tick is compared with the stored start tick;
  - more than one step interval (the snapshot's `interval`) writes `sus`;
  - it replaces revision 1's "first ring boundary", which most tracks never get (§2.7);
  - a forward-quantised start still in the future gives a negative difference and waits.
- **The decision is one pure helper** (tested by HT5).
  - **Inputs:** start and release placements, timing, track length, the quantise state, the
    Colloid stage flag, whether `sus` was already written.
  - **Output:** R1–R3c (§4.7), including the Q23 next-step rule and the R1 revert.
- **Writes:**
  - R1/R2 hits go through `liveRec_commitHit()` with the `rlt` value;
  - the R1 change to `sus` (and its revert), and R3a/R3b's value and `len`, go through
    `patSvc_setStepRoll()`/`Fill()`;
  - R3c's `rel` is a specials-only write that keeps the trigger.
- **Release entry:** one entry for every source. `liveRec_rollRelease()` becomes the
  gesture-release entry. It takes the source and the release's arrival age, and it ends:
  - a held roll (overlay source);
  - or a hold opened by that source.

  The overlay already calls it from `buttonHandler_overlayEndTrack()`.
  `liveRec_rollRateChange(track, 0, …)` (a BAR or CC2 switch to a single type) ends only a roll,
  never a hold.
- **R5 site:** `liveRec_triggerIn()`, for an overlay-source hit (single, flam main, or a roll hit
  that opens a span) on a track whose slot holds a hold. The hold ends with no write before the
  hit is handled.
- **Normal-mode MIDI:**
  - a per-track held count (7 B), incremented in `midiNoteMode_noteOn()` (normal and layer4)
    and decremented in `midiNoteMode_noteOff()`;
  - clamped at 0 for keys pressed before the count existed, and for note-offs of notes the
    overlay took or a muted track dropped (§2.8);
  - the last key-up calls the release entry with the note-mode source and the note-off's age.
    `midiNoteMode_noteOff()` gains the age argument from `MidiNotes.c` (`midiNotes_ageUs()`,
    `:36`).
- **The `s-l` stage read:** `instrumentManager_colloidAmpStage(slot)` reads `ampEg.stage`, one
  byte written by the render context. It returns "not sounding" for a non-Colloid.
- **Tracks 6/7:** the stage read maps the track to slot 5. The held count and the hold slot are
  per track.

### 5.8 Menu

- The `rlt` cell shows the new names.
- `len` keeps its meaning. On `rel` it is the release point; on `sus`/`s-l` it is ignored.
- The step-edit screen order does not change (`vel nte tim len` / `cdn rlt rtm`).

### 5.9 A key hold's release against the next note (C1)

**The hazard (Code, §2.4, §2.8):**
- note A's key-up and note B's key-down can both be dispatched before one render pass;
- that pass fires B's trigger (open gate), then the async consumes A's release request;
- **B is cut in its first block.** An external sequencer at full gate does this on every note.

**The wrong fix:** clearing a pending release at a trigger. A key-down and key-up in one pass (a
pad, or a zero-length MIDI note) would then leave the note held until the next trigger.

**The rule:** both halves run in the main loop, where Colloid's gate entry points may be called
(§2.4).
1. **At a note-mode key-up** (MIDI, chromatic) that ends a key hold:
   - if a trigger of that voice is still queued, its hold bit (layers bit 6) is cleared under
     PRIMASK and no release is requested. The note fires with today's one-step gate;
   - otherwise `requestGateRelease(t, 0)` as §4.8 says.

   The overlay key-up already drops the voice's queued triggers (`buttonHandler.c:1271`), so it
   only requests the release.
2. **Before a key-hold trigger is enqueued,** a release request still pending for the slot is
   applied at once: read-and-clear under PRIMASK, then `Colloid_gateRelease()` with its `brk`
   flag. The previous note is released exactly as the next async would have done, but before the
   new trigger.

**Cost and scope:**
- One ring scan in `MidiVoiceControl.c` (≤ 32 entries, foreground, at key-up only), and one
  apply function in `InstrumentManager.c`.
- The fire path inlined into `audio_check_and_render()` is not touched (the S102 P1 lesson,
  `MidiVoiceControl.c:118–127`).
- Scope: key holds only. Sequencer triggers and non-sustain live notes keep today's behaviour
  (§10 R12).

---

## 6. Cost, gates and tests

### 6.1 RAM (approved, Q16; row L settled by Q22)

| Row | Owner | Region | Bytes | Object |
|---|---|---|---:|---|
| P | `PatternData.c` | SRAM1 | +17 | `track_sustain_mode`: 16 regions + `pat_background_region` |
| H | `sequencer.c` | SRAM1 | +1 | `seq_susHoldMask` |
| N | `MidiNoteModes.c` | SRAM1 | +7 | held-key count per track |
| L | `LiveRecord.c` | SRAM1 | 0 | hold state in the 8 B `liveRec_roll[]` slot (§5.7, Q22) |
| | | **Total** | **+25** | plus section padding, measured |

The key hold (§4.8) and the ordering rule (§5.9) add no RAM.

### 6.2 Flash (Est., per file without LTO) and the approved budget

| Item | Est. | Basis |
|---|---:|---|
| Labels | 0 | same-width strings |
| Names, clamp, lookup, class macros, five sites, two helpers | 150–250 | the helpers take over inline code; `seq_lenStart` is 100 B measured |
| Flags through the sequencer, voiceControl and InstrumentManager | 80–180 | one wrapper; the enqueue exists (`voiceControl_noteOnLayers()`, C4); two masks |
| Colloid legato bit (Q25) | 40–80 | the guard covers the stage stores, the draw loop and the start block |
| `rel` window, hold mask, stop and once-stop release | 120–200 | `seq_lenStart` 100 B measured |
| Track setting: field, file byte, shared reader helper, copy, identity, setter/getter, PAR id, label, apply, commit, third screen, toggle, scroll chain, the four C3 sites | 520–950 | `pat_setTrackAutoSmooth` 96 B measured; menu entries Est.; the reader helper offsets part of it |
| Live record: decision helper (with Q23, Q24 and the R1 revert), the change to `sus`, `rel`/`leg`/`len` writes, release entry with source and age, R5, the time test, held count, stage read | 1,150–1,850 | `liveRec_endRoll` 360 B and `liveRec_triggerIn` 992 B measured; run 1's `leg` recording code |
| Key hold (Q12) with the ordering rule (§5.9) | 200–350 | the call sites, one ring scan, one apply function |
| **Total** | **≈ 2,250–3,850** | |

- **LTO:** run 2 linked about 2.7 KB above its per-file code, mostly one merge
  (`S106_P2_GENERATORS_ARP_CORRECT_IMPLEMENTATION.md` §1.1).
- **Budget (Q16, approved):** cumulative +4,500 B linked, with the per-step lines in §7. Above a
  line, stop and report per symbol.

### 6.3 CPU and the expected body changes

- **Per sample:** none.
- **Per block, render path:** none. P4 changes neither `instrumentManager_calcSlotAsync()` nor
  the Colloid async.
- **Per trigger:** two bit tests and a mask in the fire path, which is inlined into
  `audio_check_and_render()`, and the Colloid legato guard around the draw and start blocks.
  That body is expected to change; it is measured and explained. §5.9 adds nothing to the fire
  path.
- **TIM3, per step event:** a class test replaces each zero test; one `rel` test; hold-mask
  writes. The step event is in `seq_processSchedulerTick()`, so that body changes.
  `TIM3_IRQHandler` may change by layout only.
- **Gates after every step:**
  - `elf_p4_check`: oscillator loops 84/84 exact, mixer hot loops 37 equal / 0 / 0;
  - `elf_s099_check`: 16/16 exact;
  - `elf_symdump --compare` on `mixer_calcNextSampleBlock`, `TIM3_IRQHandler` and
    `audio_check_and_render`: a change in a call set or a loop stops the work. Other body
    changes are measured, explained and reported;
  - `nm -S` symbol comparison with the base, reporting any large merge or split.

### 6.4 Host tests

Each test compiles extracted firmware text (`tools/dsp_test/extract.py`, or a host-test
include switch). Each break proof seds the extracted text, never a test file.

| Test | Module | Laws | Break proof |
|---|---|---|---|
| HT1 | new `seq_rollclass` | 0 → plain + `seq_lenStart(len)`; 1..9 → roll engine; `sus` → hold flag, no window; `leg` → legato flag + length window; `s-l` → both flags, no window; `rel` active → plain + `rel` window; `rel` empty → window, no trigger; the `rel` window is a whole step at `len` 100 and step × `len` / 100 below; a firing 10..13 step cuts a running roll; ≥ 14 plays plain | `SEQ_ROLL_IS_RATE` → `r > 0` |
| HT2 | `colloid` (extend) | an open gate holds for N blocks; a release with the row off releases; with the row on and running it holds; a legato trigger leaves all three stages, `rnd[]`, `frame[]` and `pwPos[]` unchanged (Q25); a legato trigger with reset 0 opens no gate (bit-0 test, C4); a plain trigger after an open gate ends it after one step | narrow the legato guard to the stage writes |
| HT3 | `instrument_manager` (extend) | Tetrakt gets `layers & 0x0F`; Colloid gets 0x7FFFFFFF for the hold bit and the legato bit in `first`; other types are unchanged; the §5.9 apply releases a pending request on a Colloid and clears it, and clears it unread on other types | pass `layers` unmasked |
| HT4 | `tools/midi_test/notemode_test` (extend) | the normal held count rises and falls; the last key-up calls the release entry with the note-mode source and the note-off's age; a stray note-off clamps at 0; the key-hold flag in sustain mode (Q12); at the last key-up a queued trigger is stripped and no release is requested, otherwise the release is requested (§5.9) | request the release unconditionally |
| HT5 | new `liverec_hold` | the decision helper over R1–R5: ≤ one step stays plain; > one step gives `sus` + `rel`; a release at delay 0 goes on the step before at `len` 100, and onto the latest note's step it hands over to R3a/R3b; quantise off: R3a and R3b write `len` minus timing (Q24); quantise on: a release in its own note's step goes to the next step, so no `len` (Q23); the R1 revert when the placed duration is ≤ one step; a trigger on the `rel` step writes no `rel`; R5 ends a hold with no write; a release of the other source writes nothing; wrap at the track length; non-Colloid never `leg`/`s-l` | swap R3b and R3c |
| HT6 | new `pat4_trackhdr` | the shared reader helper: byte 6 → mask bit; a zero byte → `off`; bytes 4/5 unchanged | read byte 5 for 6 |
| HT7 | `voice_control` (extend) | the §5.9 ring scan clears bit 6 of that voice's queued entries only, leaves bits 0..3 and 7, and reports whether it found one | clear the bit on every voice's entries |

After each step, `make -C tools/dsp_test -k all`. Only the known failures in §2.11 may remain.

---

## 7. Order

Every step builds when applied. No user-visible option appears before it works.

| Step | Work | Visible to you | Host tests | Flash line (cumulative, linked) |
|---|---|---|---|---|
| P4-0 | Baseline: build, `link_budget.py`, the ELF snapshots, host suite, into `tools/dsp_test/baselines/s106p4/`. Run 2's leftovers stay in place, untouched (Q26) | — | suite | 0 |
| P4-1 | Class macros, the two helpers, the five sites (rates unchanged; 10..13 not yet settable) | nothing | HT1 (rates and 0) | +400 |
| P4-2 | Flags path, Colloid legato (Q25) and open gate, `rel` window, `seq_susHoldMask`, stop and once-stop release; then the four names, clamp 13, and the `rlt`/`len` labels | the four values, working; the new labels | HT1 (all), HT2, HT3 | +1,100 |
| P4-3 | Track setting storage: field, file byte, shared reader, copy, identity, PAR id, setter/getter, the C3 sites | nothing | HT6 | +1,600 |
| P4-4 | Live record in sustain mode: decision helper (R1–R5, Q22–Q24), time test, held count, release entry with source and age, stage read; then the menu third screen | the `sus` setting and recording | HT4, HT5 | +3,600 |
| P4-5 | Key hold (Q12) with the ordering rule (§5.9) | held live notes | HT3 (apply), HT4 (hold), HT7 | +4,000 |
| — | Your hardware test (§9) | | | the total within +4,500 |

The lines are the approved values (Q16).

---

## 8. Process

- **The deep dive:**
  - re-checks every Code item of §2 against its base;
  - answers each Verify;
  - prices §6.2 with a per-file no-LTO prototype where cheap;
  - brings back any departure from this plan before scheduling.
- **The schedule** follows `S106_P1_IMPLEMENTATION.md` revision 2's form:
  - entries with file and line, anchors, and complete new code;
  - host tests with extraction commands and break proofs;
  - per step: the flash line, the RAM rows, and the expected body changes with their causes.
- **The implementer** follows that schedule's §0.7 R1–R4 and R6–R8. The flash rule is §7's
  lines.
- **Each entry builds when applied.** An entry that calls a function a later step defines is
  re-ordered in the schedule, not by the implementer.
- **Notes and measurements** go in `S106_P4_NOTES.md`, never in the schedule (Q20). The exit
  report quotes every gate's numbers.

---

## 9. Device checks (your hardware test after P4)

1. **Labels:** the STEP edit screens show `len` "Step % Length" and `rlt` "Step Roll/Trg". The
   `rlt` list ends `… 128 sus leg s-l rel`.
2. **Hold and release:** set `sus` on a Colloid step and `rel` four steps later. The note holds
   and releases at the `rel` step's end. `len` 50 on `rel` releases halfway through that step.
3. **D3:** with `col_sustain` on, `rel` does not end the note while running. With it off, it
   does.
4. **Legato:** `leg` after a held note changes the pitch with no new attack, and with no jump in
   timbre: on `wtb` with `psp` spread, on `pwm` and on `wts`, the frames, widths and spread do
   not step (Q25). `s-l` does the same and keeps holding.
5. **A plain step inside a hold** ends it after one step (Q5).
6. **Stop:** transport stop during a hold releases the note. Normal notes stop as before.
7. **Other endings:** mute during a hold, a Scene change, and a once-mode track finishing all
   release the note.
8. **Other instruments:** on a drum, Alkaline, Tetrakt or Katran track, the four values play as
   plain steps or nothing. Nothing goes silent.
9. **The track setting:** the third screen shows `sus`, reached by VOICE re-press and by
   scrolling. The value survives save/load, copy, and an AutoSave restore.
10. **MIDI recording in sustain mode, quantise off:**
    - a short note records plain with a `len`, and plays back as long as it was held (Q24);
    - a note held two steps records `sus` + `rel` at the release point;
    - overlapping notes on a Colloid record `s-l`;
    - a release inside the last note's step gives `leg` + `len`.
11. **The same with quantise on (Q23):**
    - a short note records plain and plays one step;
    - a release that lands in its own note's step plays to the end of that step;
    - releases sit on the quantise grid.
12. **Other sources:** the same with the chromatic keyboard and a PERF overlay single. Overlay
    rolls record as before.
13. **Overlay inside a hold (Q22):** hold a MIDI key, switch the overlay on and start a roll on
    the same track. The roll records as before; the key's later release writes nothing.
14. **Sustain mode off:** recording is exactly as before.
15. **Key hold (Q12):**
    - with the transport stopped, a held MIDI key holds the Colloid note until key-up;
    - stop with a key still down keeps the note until key-up (C6);
    - an external sequencer at full gate (each note-off and the next note-on on the same tick)
      plays every note at its full length, and a very short note never sticks (§5.9).
16. **Tracks 6/7 (slot 5):** a hold on 6 and a hit on 7 behave as §10 R3 says.

---

## 10. Risks

- **R1 Stuck holds.** A `sus` whose `rel` is never reached holds until §4.3 ends it. Ways it
  happens:
  - length automation below the `rel` step;
  - play-mode jumps (`rnd`, `pip`);
  - looper replays;
  - a `rel` whose condition fails;
  - a take boundary during recording (R4).

  Once-stop and transport stop are covered.
- **R2 Overdub over stored notes.** A stored plain trigger inside a recorded hold ends the hold
  in playback (Q5).
- **R3 Tracks 6/7 share slot 5.** A trigger on one ends the slot's hold from the other. The hold
  mask is per track; a stale bit causes only a redundant release.
- **R4 Odd region size.** 10,529 B puts regions 1..15 and the background region at odd
  addresses.
  - Checked: the struct is `packed`, so the compiler already treats its members as unaligned;
    `UNALIGN_TRP` is clear; only the three asserts quote the size (§5.6).
  - Left to Verify: that no LDRD/LDM or word copy in the linked code assumes alignment.
  - The zero-RAM alternative (bit 7 of `track_play_mode[]`) was not chosen (Q2).
- **R5 Layout churn.** The mixer and TIM3 bodies can move without any code change of theirs
  (`S106_P1_IMPLEMENTATION.md` §14.4 S2). They are measured and explained.
- **R6 Holds across a Scene change** end by rule 6, unless the new Scene's first step triggers
  or writes `sus`-on automation.
- **R7 Stop changes only for held tracks** (§5.5).
- **R8 `col_sustain` on overrides `rel`** (D3). That may surprise, but it is the rule as stated.
- **R9 A hold longer than the loop** replays its start step while still held. R1's early change
  to `sus` limits this to one pass.
- **R10 Key hold and stop** (Q12, C6): with the transport stopped, or after stop with the key
  still down, a key hold ends only at key-up or mute. A lost note-off leaves the note held until
  the next trigger.
- **R11 Two `len` cells.** The track length and the step length share a short name (Q19).
- **R12 A sequencer release in the same pass as the next trigger** still cuts that trigger, as a
  length window does today (§2.4). It needs the release window's end and the next trigger to be
  pending at one pass: a render pass late by more than one master tick. §5.9 covers key holds
  only.
- **R13 Quantise shortens nothing below one step** (Q23). With quantise on, a note played
  shorter than a step is heard short live (key hold) but plays one step back.
- **R14 The held count is per track, not per note.** A key pressed on a muted track is not
  counted, but its note-off is, and clamps at 0. That can end a hold early while another key
  of the track is still down.

---

## 11. Statements made out of date (for you to act on)

- `MEMORY.md` §Menu/UI "Step edit (S099 P2): screen order vel/nte/tim/fil then cdn/rol/rtm.
  `rfl` renamed `fil`": now `len` and `rlt`.
- `MEMORY.md` §Scene/Bank "pat_background_region (S077; S098 P2): 10,528 B" becomes 10,529 B
  (Q2 (a)).
- `MENU_UI_SPEC.md`:
  - §2.1.5 step editing: the `len`/`rlt` labels and the four `rlt` values;
  - the track-settings third screen, the `sus` cell and the VOICE re-press cycle.
- `PERFORMANCE_RECORD_SPEC.md` §3:
  - sustain-mode recording (R1–R5) and the sources;
  - release placement: quantised, with a recorded note at least one step under quantise (Q23),
    exact under `off`, with the MIDI note-off age;
  - R3a's `len` under quantise `off` (Q24);
  - the hold's source and the overlay-start rule (Q22);
  - the key hold (Q12), including that stop does not end it;
  - the name "key hold" beside S081's live hold (F-P).
- `PATTERN_DYNAMIC_STACK.md` §6.x: roll classes; the `rel` window; `seq_susHoldMask`; the stop
  and once-stop release; R1's time test in place of a ring boundary.
- `COLLOID_MODULE_REFERENCE.md`: the open gate; the legato bit and what it skips (Q25; the S095
  P3 F3 "no legato" note becomes "legato through `leg`/`s-l`"); the bit-0 gate test; the
  amp-stage accessor.
- `MODULE_INTERCHANGE_SPEC.md`: trigger flags in `layers` bits 6/7 through
  `voiceControl_noteOnLayers()`; the §5.9 ordering rule (the key-up strip and the apply before a
  key-hold trigger).
- `MIDI_SPEC.md`: the normal-mode held count; the note-off age passed to the note mode.
- `FILESYSTEM_SPEC.md` / `STORAGE_SRAM_MANIFEST.md`: PAT4 track-header byte 6; the region size;
  the RAM rows.
- `DRAFT_SEQ_SUS_LEGATO_SPECIAL_VALS.md` and `S106_P3_ARP_GENERATOR_SUSTAIN.md` §3–§7:
  superseded by this document.

---

## 12. What P4 hands to P5

- **The roll classes** (`SEQ_ROLL_HOLDS`, `SEQ_ROLL_LEGATO`, `SEQ_ROLL_REL`). P5's arp build reads
  them to form its windows (P3 §8.3) and its position rule (P3 §8.4).
- **`pat_setTrackSustain()`,** for the auto-on when `gen` becomes `arp` (D4; P3 §8.9).
- **Recorded `sus`…`rel` input on any instrument,** so P5 can test the arp on real recordings
  from its first step.
- **The measured P4 base,** against which P5's deep dive prices the generator.
- **Run 2's untracked leftovers (§2.11), untouched (Q26).** You do not need them kept. They may
  be deleted or overwritten at any time. P5's plan schedules their removal after its last step
  that uses them as a reference, or at its start if none does.

---

## 13. Questions and answers

All answered on 2026-11-29. Q1–Q21 as recommended. Q22–Q26 were added after revision 1's code
check.

| # | Question | Recommendation | Answer |
|---|---|---|---|
| Q1 | Value order and names: 10 `sus`, 11 `leg`, 12 `s-l`, 13 `rel`? | Yes | Yes |
| Q2 | Where sustain mode is stored: (a) a Pattern-region mask beside `lop`/`rmp` (+17 B; region 10,529 B; PAT4 byte 6); (b) bit 7 of `track_play_mode[]` (0 B; every play-mode reader must mask); (c) a Scene setting (+7 B per Scene, AutoSave cells, a `sceneset` key) | (a) | (a) |
| Q3 | The `sus` cell on a third track-settings screen, reached by a third VOICE re-press and by scrolling right from `rmp`? | Yes | Yes |
| Q4 | `sus`/`leg`/`s-l` on a step with no trigger do nothing (as a rate does nothing there), while `rel` acts on any step? The alternative, `sus` re-opening a sounding note's gate, needs a new render-path request | Yes, do nothing | Yes, do nothing |
| Q5 | A plain trigger, a roll or `leg` inside a hold ends the hold (that note gets a normal gate)? | Yes | Yes |
| Q6 | A `sus` with no reachable `rel` holds until the next trigger, stop, mute, a Scene change or once-stop, with no release at the loop wrap? | Yes | Yes |
| Q7 | "Held longer than one step" measured as duration (more than one step interval from the hit's placed position to the release's), not as "released in a later step"? | Duration (your wording) | Duration |
| Q8 | Releases placed with the same quantiser as hits (exact under `off`)? | Yes | Yes; refined by Q23 |
| Q9 | The legato rules R2/R3b (§4.7): a note-on inside an open hold records `s-l` on a Colloid in attack/decay/sustain, else `sus`; a final release inside the latest note's step makes it `leg`/plain with `len`. And outside sustain mode nothing records `leg` (the draft's G40 dropped)? | Yes to both | Yes to both |
| Q10 | Sources: MIDI normal and layer mode, chromatic singles, PERF overlay singles, and a flam's main hit (its grace stays plain). Overlay rolls unchanged. Paraphonic mode unchanged (it keeps recording `col_sustain` automation)? | Yes | Yes |
| Q11 | Recording on non-Colloid tracks: `sus` and `rel` yes (P5's arp needs them on any instrument), `leg`/`s-l` never? | Yes | Yes |
| Q12 | Key hold (revision 1: "live hold"): with sustain mode on, should a live single on a Colloid hold until the last key-up (transport running or stopped), so what you hear matches what is recorded? | Yes | Yes |
| Q13 | Alkaline plays the four values as plain steps in P4, with its gate and slide unchanged; acting on them is a later decision? | Yes, later | Yes, later |
| Q14 | Should `rel` also send the track's MIDI note-off? Today no length window does, and MIDI out holds each note to the next trigger | Not in P4 | Not in P4 |
| Q15 | At a take boundary during a hold, no further write (as an open roll), accepting that a start already written `sus` holds in playback until §4.3 ends it? The alternative writes a `rel` at the boundary, which a position break leaves ill-defined | Yes, no write | Yes, no write |
| Q16 | RAM +25 B (rows P, H, N; +35 B more if row L cannot reuse the roll slot) and flash: a total of +4,500 B linked with §7's step lines? | Approve, or set your own lines | Approved; row L is 0 B by Q22 |
| Q17 | Move run 2's untracked leftovers (§2.11) out of the tree, to the session scratch area and not deleted, before P4's baseline? | Yes | Replaced by Q26 |
| Q18 | Labels only: keep the identifiers (`PAR_STEP_ROLL`, `PAR_STEP_FILL`, `sp.fill`, `PAT_SPECIAL_FILL_BIT`, `seq_lenStart()`, the enum names) as they are? A rename touches every reader for no behaviour change | Keep | Keep |
| Q19 | Accept two cells with the short name `len` (track length on sub-page 0, "Pattern" "Length"; step length on sub-page 1, "Step" "% Length")? | Accept; the category tells them apart | Accept |
| Q20 | P4's notes and measurements go in `S106_P4_NOTES.md`, not in the schedule? | Yes | Yes |
| Q21 | Anything to add to the §9 hardware test list? | — | Nothing; revision 2 adds items for Q22–Q25 and C1/C6 |
| Q22 | A hold and an overlay gesture on one track (revision 1's claim that they never coexist fails, §5.7): (a) 0 B, an overlay gesture start ends the hold with no write and the slot records the hold's source; (b) +35 B, separate slots | (a); playback is the same either way (Q5) | (a) |
| Q23 | Release placement under quantise: the held-roll end places releases exactly (§2.7), and quantised releases can collapse a note or land on its own step | Exact releases, as the roll end | **Releases are quantised by the setting. A quantised note is always at least one step, so a release that would replace its own trigger goes to the next step.** (§4.7) |
| Q24 | A short note under the key hold sounds for its key length but records one step: should R3a write `len` = the held length, as R3b does? | Yes | Yes (applies with quantise `off`; with quantise on Q23 gives one step) |
| Q25 | A legato trigger: skip only the three stage writes, or also the per-note draws, the wavetable frame latch and the PWM width starts? | Also skip them; keep the LFO retrigger | Yes |
| Q26 | Where run 2's leftovers go: the scratch area is cleared at reboot | A folder beside the repository | **Not needed. They may be deleted or overwritten now, or in the last phase that uses them as a reference.** P4 leaves them in place; P5 schedules their removal (§12) |
