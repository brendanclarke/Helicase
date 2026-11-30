# S106 P6 — The Generator page and the arpeggiator: the plan

**Date:** 2026-11-30. **Branch:** `dev-ph7-alkaline`. **Base:** `c22a5607` (clean tree: P4,
P4-6, and the G1/G2 Scene-change crash fix are all committed).
**Status:** general plan, no code. This is the consolidated generator plan that
`S106_P5_REVISIONS.md` D2 asked for. A deep dive and a schedule follow it, once §15's questions
are answered.

**What this document is:**
- one place for the generator feature: the Generator page (the "Generators" menu item, opened
  by SHIFT+MODE STEP) and its first type, the arpeggiator;
- it folds together P1 revision 5 (the behaviour reference), the P2 lessons and reusable
  elements, P3 §8 (the 5-lane arp), P4 as built, and P5's V1–V14;
- where those documents disagree, the later one wins. This document wins over all of them.

**What it supersedes:** `S106_P3_ARP_GENERATOR_SUSTAIN.md` §8, and `S106_P5_REVISIONS.md` §4–§6
for the deep dive. P1 revision 5 is still the reference for anything not restated here. P2's
lessons L1–L18 stay binding.

**Labels:**
- **Code:** read from the tree at `c22a5607` for this plan, with a location.
- **Measured:** taken from a build or a probe in this session, with the method.
- **Est.:** an estimate, with its basis.
- **Verify:** for the deep dive, only where the work is an enumeration the dive owns.
- **(Dn), (Q-xx), (Vn), (Bn):** a decision or a question from an earlier S106 document.

**Binding rules that apply** (`MEMORY.md`):
- RAM growth needs your sign-off (§9.1);
- no per-sample DSP cost increase, and per-block work counts (S089 P2, S093);
- the TIM3 order and the step-reset rule do not change. Timing is read only from
  `seq_effectiveTrack*[]`, and the Pattern region is never written from Morph or automation
  (S078);
- automation priority is unchanged: step automation, then menu edit; a MIDI write is a menu
  edit;
- Scene switch = per-track identity (S098 P1);
- Pattern data never fans out through the edit mask (S075);
- no backward compatibility (AutoSave, Scene target IDs and `sceneset` keys may move);
- no 1 ms blocking in the main loop or in any ISR at priority ≤ 4;
- diagnostics never take priority over core functions (S099 P3 §0);
- no step edits `MEMORY.md` or `knowledge_files/`. §14 lists the statements made out of date.

---

## 0. Summary

- **What you get:**
  - SHIFT+MODE STEP opens the **Generator page**, which edits the active track's generator in
    the viewed Scene.
  - Row 0 is `gen` (`off` by default). Choosing `arp` adds its seven fields, `ato`, and
    (if in scope) `cmt`.
  - A non-`off`, non-pass track plays from a device-wide **generator store** that is rebuilt
    from its Pattern. Its Pattern stays as you entered or recorded it.
- **The arp's input is the Pattern, and its gate is the sustain special.**
  - A `sus`/`s-l` input step opens a window that runs to its `rel` step, to the next input, or
    around the loop (D2).
  - Any other input plays one arp note.
  - With sustain mode on, which `arp` switches on (D3), a held MIDI note records exactly such a
    window (P4).
- **Five automatable lanes per track, 35 Scene targets.**
  - The fields: `in1`, `in2`, `in3` (one bipolar lane each), `oct`+`nln`, and `dir`+`vel`
    (D8). No field spans two lanes.
  - Shuffle and audio out leave the automatable set (D1). Layout B keeps every surviving
    target ID in place (Q-B2).
- **Three things decide whether this run succeeds, where runs 1 and 2 failed:**
  - **Flash.** Headroom is 37,336 B (Measured). The `link_budget.py` warning starts at
    16,384 B, so about +20,950 B is the practical ceiling, and run 1 needed +22,332 B. The plan
    reaches the ceiling only by reusing existing mechanisms (P2 L1–L3). Commit and the live
    MIDI arp are priced separately and default to a later phase (§8, Q-B10).
  - **The routed read (V1).** On a non-pass generator track, the trigger test and every
    roll-sensitive specials read are routed together, so no input `sus`/`rel` acts on the arp's
    output.
  - **Foreground build cost on a loaded device.** The render loop has no free time while
    playing (`MEMORY.md` §Storage, S090 P5). A 7-track switch-time build is Est. < 420 µs.
    That is new main-loop work against a 2.18 ms render budget on Scenes that already reach
    100–105 % block maxima (P5 §9.9). §13 R3 and question AQ6 cover it.
- **Cost (Est.):** RAM ≈ +5,340 B, within P1's approved ≈ 5,483 B. Flash: the dive prices it
  against a proposed ceiling of +19,000 B linked (B10). CPU: no per-sample change. TIM3 gains a
  routed read per track per step, Est. < 40 cycles.

---

## 1. Where the tree stands (Code and Measured, `c22a5607`)

### 1.1 Build

| Item | Value | Method |
|---|---|---|
| Flash | **716,328 / 753,664 B**, headroom **37,336 B** | `link_budget.py arm-none-eabi-nm build/lxr02.elf` (the ELF is the committed production build) |
| ITCM | 15,424 / 16,384 B | the same |
| `text` / `data` / `bss` | 715,864 / 464 / 422,720 | `arm-none-eabi-size` |
| Generator symbols linked | 0 `gen_*` / `menuGenerator_*` | `arm-none-eabi-nm` |
| Practical P6 ceiling | 37,336 − 16,384 = **20,952 B** before the warning | arithmetic |

### 1.2 What P4 and P5 hand over (Code)

| Interface | Where | P6 use |
|---|---|---|
| Roll classes `SEQ_ROLL_IS_RATE/HOLDS/LEGATO/REL` | `sequencer.h` | the arp build forms windows and the position rule from them |
| `seq_fireStepTrigger()`, `seq_firePlainStep()`, `seq_stepNoTrigger()` | `sequencer.c:3884`, `:3850`, `:3907` | the routed read feeds them the store's specials (§6.3) |
| `seq_triggerVoiceEx()`, `SEQ_TRIG_*` (bits 5..7 of `layers`) | `sequencer.c`, `sequencer.h` | arp notes fire with reset 1 and no `SEQ_TRIG_KEY` (V7) |
| `seq_susHoldMask`, `seq_keyOwnMask` | `sequencer.c` | the `gen` type change releases the step hold and the key hold (V10) |
| `pat_setTrackSustain()` / `pat_trackSustain()` | `PatternData.c` | the `arp` auto-on (D3, V9) |
| `liveRec_holdNote()`, `liveRec_holdDecide()` | `LiveRecord.c` | V6: `s-l` on arp tracks |
| `PAR_TRACK_SUSTAIN` and `pat_applyTrackSettingsToMenu()` | `ParameterArray.h:373` | the mirror after an auto-on (V9) |

### 1.3 What the generator touches, as it is today (Code)

- **Entry:** `buttonHandler.h:24`: "0x06 (SHIFT+MODE STEP) was the SOM generator; unused since
  S097". `buttonHandler.c:2898`: "SHIFT+MODE STEP has no action". `ledHandler.c:1243`:
  `case 6: break;`.
- **Page id:** `SOM_PAGE` (`menu.h:96`) is kept so `EFFECT_PAGE` keeps its value. It has no
  row in the compact static table: `menuStaticPageSlot[]` (`menuPages.h:39–46`) lists six
  pages. A new static page costs one block of 8 sub-pages. The comment at `menuPages.h:32`
  says 88 rows were 2,112 B, so a block is Est. 192 B of flash.
- **Category label:** `"Generatr"` (`MenuLabels.c:113`, `CAT_GENERATOR`) exists. Today only
  the retired SOM cells use it (`menu.c:1443–1446`).
- **Parameter ids:** `NUM_PARAMS` is fixed at 384. The last allocated id is
  `PAR_TRACK_SUSTAIN` = 84 (Measured: array-size probe compiled with the firmware flags), so
  menu mirror ids cost 0 B of RAM.
- **Scene targets:** `SceneModTargets.c` has 42 rows (Measured: count of rows 19–166). The
  assert `≤ 64` is at `:167`. The descriptor has no lane field:
  `{id, kind, voice_slot, min, max, uses, category, long, short}` (`:20–23`).
- **Audio-out target users:** `MidiControl.c:129`, `:244`; `menu.c:1684` (the underline bit),
  `:2523`, `:2706–2707`, `:3056–3058`, `:6116`, `:14988`; `LiveRecord.c:751`; `copyOps.c:461`;
  `sequencer.c:1713`, `:1889`, `:4570`; `InstrumentManager.c:2405`.
- **Shuffle target users:** `MidiControl.c:136`, `:258`; `LiveRecord.c:764`;
  `sequencer.c:1725`, `:1898`, `:4585`; `menu.c:2570`, `:4374`, `:6135`.
- **The STEP held-step map** `menu_seqCellToTrackTarget()` (`menu.c:4350`) computes
  `384 + 21/28/35 + track`. It then checks the descriptor's kind and `voice_slot`, so a
  shuffle position that now holds a lane returns `INSTRUMENT_PARAM_INVALID`. Case 2 should
  still be removed, not left to the kind check.
- **F1 is still open:** `seq_scene_automation_dirty` is `uint32_t` (`sequencer.c:1627`).
  Indices already reach 41, and the lanes reach 63.
- **Scene settings:** `scene_settings_t` is 75 B (`presetManager.c:3566`). Its fields end with
  `chain_condition`/`chain_next` (`SceneData.h:176–299`).
- **AutoSave:** version 3 (`Autosave.h:48`); Scene cells 118 allocated / 76 live
  (`:190–191`); Effect at 128 (`:192`), 512 B (`:64`), 501 allocated (`:197`).
- **Stage cache:** `FS_STAGE_CACHE_BYTES` 2,048 (`filesystem.c:1056`). The assert at `:1189`
  includes `sizeof(scene_settings_t)`.
- **The step event's Pattern reads** (current lines, the V1 table re-anchored):

  | Line | Read |
  |---|---|
  | `:4104` | muted self-mute: `pat_readStepSpecials()` |
  | `:4149–4151` | muted recording track: specials and the active bit |
  | `:4163` | **the step's specials (`sp`)** |
  | `:4178`, `:4201` | fired bit; roll cut |
  | `:4266` | **the trigger test** |
  | `:4281`, `:4287` | live erase (`pat_setStepActive(…, 0)`, a TIM3 write) |
  | `:4403`, `:4419` | `seq_fireStepTrigger()` / `seq_stepNoTrigger()` with `sp` |
  | `:4461–4467` | automation count and queue |
  | `:5183–5198` | ramp pairing (count, specials and active bit of step b) |
  | `:7197`, `:7205` | `seq_fireDeferred()`: the two re-reads |

- **Switch hooks:** `seq_selectActivePattern()` `:2916`; `seq_setTrackPlayedScene()` `:2333`;
  `seq_clearPerTrackOverrides()` `:2418`; `seq_alignActivePatternToScene()` `:3111`;
  `seq_switchToBackgroundScene()` `:3224`; `seq_applySceneAutomation()` `:4539`;
  `seq_restoreAllSceneAutomation()` `:1835`. The dirty funnel is `pat_markSceneDirty()`
  (`PatternData.c:99`).
- **The page model to avoid copying:** `menuEffects.c` (1,271 lines) behind `MENU_CELL_EFFECT`
  (`menu.c:2213`). `menu.c` is 21,544 lines.
- **Cold sources:** `COLD_LAST` (`Makefile:254–264`) holds `filesystem.c`, `storageTypes.c`,
  the AsyncFATFS pair, `menu.c`, `menuEffects.c` and the four copy/clear files.

### 1.4 Run 2's leftovers (tracked, not built)

- `Core/Bank/Scene/Pattern/GeneratorEngine.c/.h` (577 lines; the API `gen_init`, `gen_service`,
  `gen_buildNow`, `gen_tracksSwitched`, `gen_patternChanged`, `gen_readStep`, …).
- `Core/Menu/menuGenerator.c/.h` (541 lines; the private-owner page model that L3 rejects).
- Host modules `autosave_scene`, `gen_engine`, `scene_targets`, `seq_routing`,
  `seq_scenemask`; `tools/dsp_test/gen_host.h`; `tools/dsp_test/baselines/s106p1/`; and their
  **tracked** build outputs under `tools/dsp_test/build/`.
- Neither Makefile lists them. P2 §3 calls the engine core (run 2's steps 4–5) correct, so the
  dive may read it as a reference. It is built to run 2's 4-lane layout, so it is not reused as
  is.

---

## 2. Decisions already made

| # | Decision | Source |
|---|---|---|
| D1 | Audio out (`1ou`..`6ou`) and shuffle (`1sh`..`7sh`) become non-automatable. The settings themselves stay | P3 D1, P1 G7 |
| D2 | The arp has no step-length field. Its gate is the input's `sus`/`s-l` … `rel` span | P3 D2 |
| D3 | Choosing `arp` turns the track's sustain mode on | P3 D3, P4 D4 |
| D8 | 7 fields in 5 lanes: `in1`, `in2`, `in3` one lane each; `oct` (3 bits) + `nln` (4); `dir` (3) + `vel` (4) | P3 D8 |
| G1–G4, G10–G13, G15–G19, G22, G29–G33, G42, G43 | the P1 behaviour rules (one type per track; Scene parameters; the store; `ato`; the browse; output view; underline; commit rules) | P1 §2 |
| FQ1–FQ5, FQ10–FQ12 | commit sets `off`; refusal rules; `ato` is the switch; live interval folding; Learn names a field; spare IDs stay free | P1 §14 |
| L1–L18 | the lessons, binding on plan, schedule and implementation | P2 §1.2 |
| Katran | does not restart after a Scene change; unchanged | P5 §9.7 |

---

## 3. What you see: the Generator page

### 3.1 Entry and LEDs (P1 §5.1)

- SHIFT+MODE STEP selects mode `0x06` (`SELECT_MODE_GEN`). `buttonHandler.c:2898`'s early
  return becomes the entry, and the mode switch gains `case SELECT_MODE_GEN:`.
- `SOM_PAGE` is renamed `GENERATOR_PAGE`, keeping its value.
- `ledHandler.c:1243` `case 6:` blinks MODE3.
- The page edits the **active track** (TRACK buttons) in the **viewed Scene** (SD2, the rule
  every Scene-setting cell follows). The first SHIFT release after entry does not toggle the
  Morph view.

### 3.2 Cells

| Screen | `off` | `arp` |
|---|---|---|
| 0 | `gen` | `gen` `in1` `in2` `in3` |
| 1 | — | `oct` `dir` `vel` `nln` |
| 2 | — | `ato` `cmt` (`cmt` only if commit is in scope, §8) |

- **`gen`:** a click-in browse. The view's row 0 is "Generatr"/"Type", and row 1 is the 8-char
  name with the 3-char name at column 13. It commits on click-out only if the type changed.
  - A changed type resets the lanes to the type's defaults (Q6 of P1).
  - Choosing `arp` writes sustain mode `on` in the edited Scene's Pattern, once (D3, V9).
  - Any type change releases the track's step hold and key hold (V10).
  - `gen` itself has no automation, Morph or MIDI.
- **Field cells:**
  - an edit rewrites one lane (no split fields), as a menu edit (R12);
  - a held-step edit writes the lane on each held step: that step's own stored value (else
    the effective lane) with the field's bits replaced (L10);
  - the underline shows when the field's lane has stored automation anywhere in the viewed
    Scene, in every mode and whatever `ato` is (G32);
  - SHIFT shows and edits the Morph endpoint (P1 §5.3).
- **`ato`:** `off`/`on`, bit 7 of `gen_type`. Not automatable.
- **The SEQ row** shows the active track's generated triggers with the chase in Generator mode,
  and the Pattern in every other mode (G29).
- **Only registered types are offered** (L11): `arp` appears in the browse in the step that
  makes it play.

### 3.3 Field values (P3 §8.2, with your D8)

| Field | Lane, bits | Values | Default |
|---|---|---|---|
| `in1` `in2` `in3` | g1, g2, g3, all 7 | 0 = `off`; 1..127 = −63..+63 semitones from the step's note; 64 = the root (Q-B3) | `off` |
| `oct` | g4 bits 6..4 | `0 +1 +2 +3 -1 -2 +-1 +-2`: the set of octave offsets the sequence repeats over (Q-B4) | `0` |
| `nln` | g4 bits 3..0 | `1 2 3 5 8 12 17 23 29 37 45 54 64 75 87 100` (% of a step) | `100` |
| `dir` | g5 bits 6..4 | `up dn u-d d-u asc dsc pdl rnd` (Q-B5) | `up` |
| `vel` | g5 bits 3..0 | P1 §6.2 (`---`, the ten roll halves, `rup rdn pk rnd 1st`) | `---` |

All intervals `off` means pass-through: the track plays its Pattern with all its specials, and
P4 playback applies in full (G22). Automation still follows `ato` (FQ5).

---

## 4. Arp behaviour (consolidated)

### 4.1 Input

An **input step** is an active step 0..Lt−1 of the track's Pattern on its played Scene
(Lt = `seq_effectiveTrackLength[t]`). It carries root r (the note special, else 63),
velocity v, condition c, `len` and its `rlt` value.

### 4.2 Windows (P3 §8.3 with V2–V5)

| Input `rlt` | Window |
|---|---|
| `sus`, `s-l` | from the input to the first later `rel` step, inclusive; else to the next input, exclusive; else around the loop to itself |
| plain, a rate, `leg` | one step, one note |
| `rel` on an active step | it ends an open window exclusive, like any next input, and opens its own one-step window (V3, B1) |

- **`rel` on empty steps is read (V2).** The build reads the specials of non-trigger steps
  too, pre-testing `PAT_ADDR_SPECIALS_BIT` as the muted self-mute does, so only steps with
  specials are read.
- **A `rel` step's condition is ignored by the build** (V4, B2). The window always ends there.
- **Note length:**
  - the last note of a `sus` window: min(`nln`, the `rel` step's `len`);
  - a one-step window: min(`nln`, the input's `len`) (V5, B3);
  - on `sus`/`s-l` inputs, `len` stays ignored (FQ7 of P1).
- **Not carried:** roll rates, micro-timing and rhythm on inputs (Q10b of P1).
- **A `rel` with no open window** is ignored.
- **The rate is one arp note per track step.** The track's scale (`scl`) sets the speed.

### 4.3 Sequence position (P3 §8.4 with V6)

- A plain or `sus` input restarts the sequence at position 0.
- A `leg` or `s-l` input inside an open window keeps the position, and only the root changes.
- **V6 (B4, recommended (c)):** on a non-pass arp track, live record's overlapping-note rule R2
  writes `s-l` on every instrument, with no sounding test. A non-Colloid still plays `s-l` as a
  plain step. So the same playing gives the same arp on every instrument.

### 4.4 Sequence and output

- **Sequence:** the set intervals, in `in1 in2 in3` order, over the `oct` set, ordered by
  `dir`:
  - `up`, `dn`, `u-d`: octave direction, notes as entered, turns not repeated (A12 of P1);
  - `d-u`: down then up;
  - `asc`, `dsc`: every note sorted by pitch;
  - `pdl`: the input note between sequence notes;
  - `rnd`: random order, rolled at build (§13 A4).
- **Length:** at most 3 × 5 = 15 notes, 28 for `u-d`/`d-u`, 30 for `pdl`. Positions are
  computed arithmetically, so no buffer grows.
- **Output note k of a window:**
  - trigger;
  - note = clamp(r + interval + 12 × octave, 0..127);
  - velocity = pattern(v, k), at least 1;
  - `len` = §4.2's note length;
  - condition = c at k = 0, then `lst` when c ≠ 0 (P1 §6.5);
  - `rlt` = 0. The store holds no roll, so it stays 3,696 B.
- **Steps not covered,** and Lt..127, are off.
- **Wrap:** windows wrap at the track length (Q1 of P1).

### 4.5 Morph (P3 §8.6)

- Intervals: two set values step by semitone; `off` on one side switches at 50 %.
- `nln`: steps by index.
- `oct`, `dir`, `vel`: switch at 50 %.

### 4.6 Live input on an arp track (B5, B9; live arp deferred)

- Until the live MIDI arp exists (G20; Q-B10 defaults it to a later phase), a live note on a
  non-pass arp track **plays the voice directly** and is recorded as input (B9).
- The key hold is unchanged. The arp's next note takes ownership through
  `seq_triggerVoiceEx()` with reset 1 and no `SEQ_TRIG_KEY`, so a key-up cuts nothing (V7, B5).
- **Recording on a non-pass generator track places no echo mark and cancels no pending
  trigger** (V8, B6). Otherwise the arp's first note of the new window is suppressed for one
  pass.

---

## 5. Requirements against existing mechanisms (L1)

| Requirement | Existing mechanism (Code) | P6 action |
|---|---|---|
| Entry, mode, LED | mode `0x06` free; `SOM_PAGE` id kept; `case 6:` empty | fill them in (§3.1) |
| Page cells | the static page table (`menuPages.h`, one block Est. 192 B) and `valueNames[]`; the Effect page's private owner | **AQ1:** a static block with registry-labelled generator cells (RE4, minimal form), not a third private owner (L3) |
| Generator Scene bytes | Scene settings + AutoSave cells + `sceneset` keys, accessed per field by hand-written setters (`SceneData.h:290` rule) | **AQ2:** RE1 for the three new arrays (OD1) |
| Bulk Scene writers notify | per setter only; Scene Load, the boot reader and the Scene 17 copy assign `settings` directly | RE5: one "Scene settings replaced" call (L5) |
| Lane automation, overlay, restore | per-kind cases in `seq_applySceneAutomation()` (`:4539`) and `seq_restoreAllSceneAutomation()` (`:1835`) | a `GEN_LANE` kind (RE2, lanes only unless OD2 says more), with F1's 64-bit mask |
| Packed fields | Tetrakt `lon` (`ROW_SELECT_ONOFF`, one row, several bits) | RE3 field descriptors: one lane each (no split fields), so a masked single-lane write |
| Held-step editing, underline, Morph view | `va_*`, `sa_*`, the presence search, the Morph views | reused through RE3/RE4; no `gn_*` family (P2) |
| Field MIDI Learn | `midiLearn_entry_t.type` is `0xFF` for Scene rows | **AQ7:** the field index in `type` (OD9), or no Learn in P6 |
| Rebuild triggers | `pat_markSceneDirty()`; the switch functions of §1.3 | hooks (P1 §4.2) |
| The routed read | the reads of §1.3 | `seq_stepFires()` / `seq_stepSpecials()`, routed together (V1) |
| Sustain auto-on | `pat_setTrackSustain()`, `pat_applyTrackSettingsToMenu()` | one call in the `gen` commit, plus the mirror refresh (V9) |
| Hold release at a type change | `seq_susHoldMask` and `seq_keyOwnMask` writers (mute, P4) | the same release as mute, with `brk` 0 (V10) |
| Echo marks off on generator tracks | `liveRec_commitHit()` → `seq_suppressStepOnce()` (`sequencer.c:1483`) | one generator-state test (V8) |
| `s-l` on arp tracks | `liveRec_holdNote()` R2 | one generator-state test (V6) |
| Commit | the paste executor `ccSvc_runPatternPaste()` (CHECK/PLACE, all-or-nothing) | RE6 with a store provider, **if in scope** (OD7) |
| Live MIDI arp | the `MidiNoteModes` group pool (`MNM_PARA`) | `MNM_ARP` reusing the pool, **if in scope** (OD6) |

---

## 6. Architecture

### 6.1 Data (Est.; the dive re-prices)

| Field | Bytes per Scene | Meaning |
|---|---:|---|
| `gen_type[7]` | 7 | bits 0..6 the type id (0 `off`, 1 `arp`; registry order is the schema, append only); bit 7 = `ato` |
| `gen_lane[7][5]` | 35 | the five lanes, Normal |
| `gen_lane_morph[7][5]` | 35 | their Morph endpoints |
| **total** | **77** | `scene_settings_t` 75 → 152 B |

- `gen_fixed` is dropped until a type needs it (Q-B9, recommended).
- **AutoSave v4:** Scene cells live 76 + 77 = 153. Bases: `GEN_TYPE` 76, `GEN_LANE` 83,
  `GEN_LANE_MORPH` 118, count 153. The P1 geometry keeps 182 allocated, moves the Effect to
  192, and gives it 448 B (437 allocated). The Effect needs 432 B (P3 §8.8). The record and
  payload sizes do not change. The first boot rejects the v3 record (§13 R6).
- **`sceneset.scg` keys:** `gen_type`, `gen_lane`, `gen_lane_morph`. A missing key loads `off`.
- **Keep mask:** the three fields join `PRESET_TRACK_SETTINGS_FIELDS(X)`, and the size assert
  becomes 152.
- **Stage cache:** the `filesystem.c:1189` assert needs 2,048 → 2,122 B (+74 B, P3 §8.8).
  **Verify** against the dive's base.
- **Fan-out and copy:** generator edits fan out to the Scenes in the VOICE edit mask (P1 §4.8).
  The sustain auto-on does not fan out, because it is Pattern data (S075, V9). Track copy
  carries the track's generator settings; Scene copy carries all of them. `clear track` keeps
  the generator (SD9).

### 6.2 Engine (`GeneratorEngine.c/.h`, new; run 2's core as a reference)

- **Store:** `gen_trig[7][16]` (112 B) and `gen_spec[7][128][4]` (3,584 B). The slot map is
  note, velocity, `len`, condition. The TIM3 reader starts from the `pat_readStepSpecials()`
  defaults, so roll, timing and rhythm are 0 on generated steps.
- **Runtime state (Est. ≈ 242 B):** ready, pass and request masks; built Scene, type, lanes
  (5) and length per track; step-automation lane overlays (5 per track) and their mask; the
  32-bit Pattern-dirty Scene mask. The `gen_live[]` row (140 B) exists only if the live arp is
  in scope.
- **Rebuild triggers (P1 §4.2):**
  - a whole-Scene change: changed tracks lose ready and are requested; kept tracks keep the
    store (S098 P1);
  - per-track assignment, align, override clear and Scene 17: lose ready, requested;
  - a Pattern edit or record: `pat_markSceneDirty()` sets a Scene bit (it is reached from TIM3
    too); ready is kept (G11);
  - a setting edit, an effective lane change, an effective length change, a type change.
- **Service:** `gen_service()` rebuilds at most one track per foreground pass. The switch-time
  `gen_buildNow(mask)` runs after `seq_selectActivePattern()` and after a per-track assignment.
  The build writes each step's specials before its trigger bit, so at most one step tears
  (G11). §13 R3 and AQ6 question the switch-time build's cost.
- **Registry:** `{short3, full8, field table, special slot map, passthrough bits, morph(),
  passes(), build(), commitStep()}` (P1 §4.1). `fixed` goes with `gen_fixed`.

### 6.3 The routed read (V1, binding)

- `seq_stepFires(track, step)` and `seq_stepSpecials(track, step)` replace the trigger test
  (`:4266`) and the specials reads (`:4163`, `:7197`, `:7205`) **together**, on a non-`off`,
  non-pass track. Routing one without the other is forbidden:
  - an input `rel` on a step where the arp has no note would release the arp's note
    (`seq_stepNoTrigger()`);
  - a shuffled arp step would fire with the input's `sus` flags and `len`
    (`seq_fireDeferred()`).
- **The remaining reads, decided per read:**
  - the muted self-mute probe (`:4104`) uses `seq_stepSpecials()`;
  - the muted recording track's fired bit (`:4149–4151`) and the live-record ring read the
    **input** (live record writes the Pattern, G30). **Verify** each ring consumer;
  - live erase (`:4281`, `:4287`) acts on the Pattern, gated by the Pattern's own bit;
  - the fired bit and the roll cut (`:4178`, `:4201`) follow the routed trigger;
  - ramp pairing (`:5183–5198`) pairs nothing when `ato` is off (G3), and reads the Pattern
    automation when `ato` is on.
- **A pass track** reads its Pattern as an `off` track does. **A non-pass track with ready
  clear** does not fire (G10).
- **`ato` off** (whenever the type is not `off`): no automation of that track's steps is
  queued (`:4461–4467`). Lanes can still be automated from other tracks' steps.
- **Consequences to test:** on a non-pass track `seq_susHoldMask` is never set and no `rel`
  window opens. Arp notes fire through `seq_triggerVoiceEx()` with reset 1 and no
  `SEQ_TRIG_KEY` (V7).
- **Cost (Est.):** < 40 cycles per track per step in TIM3. An `off` track pays one mask test.

### 6.4 Scene targets (D1, layout B)

- **Rows that leave the automatable set:** audio out (indices 8..13) and shuffle (35..41).
  Their settings, menu cells, Morph endpoints (shuffle), AutoSave and `sceneset` stay. What
  goes:
  - the target rows themselves;
  - step and held-step automation;
  - the underline bit `VA_SEARCH_SCENE_AUDIO_OUT_BIT`;
  - the MIDI control cases;
  - the `shu` STEP held-step case (`menu.c:4362`).
- **The lanes take the freed IDs in place (layout B):** for k = 5 × track + lane (0..34), the
  index is 8 + k for k < 6 and 29 + k otherwise (ID = 384 + index). The table then has exactly
  64 rows and 0 spare (the `srt` row 6 stays reserved, FQ12).
- **Every surviving target keeps its ID.** Stored `fx`, `fxm`, `ln` and `sc` automation, and
  the `21/28` cases of `menu_seqCellToTrackTarget()`, are untouched.
- **Kind `GEN_LANE`:** `voice_slot` = the track; the lane is the index arithmetic above. There
  is no new descriptor field, so L17's 35 initializer warnings do not arise (E8). **AQ3** asks
  whether the lane may be stored in an existing field instead (e.g. `min`).
- **Stored automation on 392..397 and 419..425 now drives lanes** (no migration, §13 R5).
- **F1 lands first:** `seq_scene_automation_dirty` becomes `uint64_t`, with `1ull << index`
  and `__builtin_ctzll` (P1 §10).
- **Picker order:** six lanes sit between `7dc` and `1fx` (Q-B12: accept, revisit on the
  device).

### 6.5 Menu (AQ1)

- **Recommended form (RE4, minimal):**
  - `GENERATOR_PAGE` gets a static block (8 sub-pages, Est. 192 B) whose cells are new PAR
    ids: `PAR_GEN_TYPE`, `PAR_GEN_FIELD0..6`, `PAR_GEN_ATO`, `PAR_GEN_COMMIT`. They come from the
    free range above 84, so they cost 0 B of RAM (§1.3);
  - their labels and values come from the active track's type registry through one hook in the
    label/dtype path;
  - cells beyond the type's field count read as empty, so `off` shows only `gen`;
  - the generic edit, dtype and name paths draw and edit them. No new dispatcher branch per
    event (the run-2 hooks in `menu_parseEncoder`, `menu_switchPage` and `menu_parseKnobDelta`
    were +1,320 B).
- **Not recommended:** a private delegated owner such as `MENU_CELL_EFFECT` (P2 L3: ≈ 6.3 KB in
  run 2). Moving `menuEffects.c` onto the generic form (OD4) is a separate decision with its
  own gain. It is not needed for P6.
- **Verify:** how Scene-setting cells resolve today (the SD2 path); whether the Morph view, the
  held-step write and the underline search accept a PAR id that maps to a lane target without
  a per-page branch; that the static traversal's `TEXT_EMPTY` terminator rule (Session 025
  warning, `menuPages.h:50`) gives the right scroll stop for a variable field count.

### 6.6 Live record and sustain mode on generator tracks

- **V6:** `s-l` for R2 on every instrument, on non-pass arp tracks (B4 (c)).
- **V8:** no echo mark and no pending-trigger cancel on non-pass generator tracks (B6). The
  F-P live hold (`seq_liveHoldMask`) still silences the track's output while a held roll
  records; unchanged.
- **V11:** one held note can make up to four Pattern edits, and each requests a rebuild.
  **Verify:** a recording burst (four-note chords at 1/16, quantise off) keeps rebuild latency
  under one step, and no rebuild reads a Pattern half-written by queued `patSvc_*` operations.
- **G30:** live record writes only the Pattern. Recorded lane automation goes to `rtk`.

### 6.7 Commit and the live arp (scope, OD6/OD7)

- **Commit (G31, G42, G43, FQ1–FQ4):** a copy/clear job whose provider is the store (RE6). It
  is refused whole if the pool cannot hold the rewrite, if the viewed Scene is not the track's
  played Scene, or if the track is not ready or passes through. It then sets the type to `off`.
- **Live MIDI arp (G20, FQ10):** `MNM_ARP` reusing the group pool, with the slot/track rule L9
  and the silent-hit rule L8.
- **Both default to a later phase** (Q-B10). §8 prices them so you can choose.

---

## 7. Gates and tests

### 7.1 Gates after every step (P2 L12, L16)

- `make all && make img`; `link_budget.py`; the step's flash line (§10). Above a line, stop and
  report per symbol (D3 of P5). No continuation without your answer.
- `elf_p4_check`: oscillator loops 84/84 exact; mixer hot loops 37 equal / 0 / 0.
- `elf_s099_check`: 16/16 exact.
- `elf_symdump --compare` on `mixer_calcNextSampleBlock`, `TIM3_IRQHandler`,
  `audio_check_and_render`: a change in a call set or a loop stops the work. Body changes from
  layout are measured, explained and reported.
- `nm -S` against the base: report any large merge or split.
- `make -C tools/dsp_test -k all`: only the known failures (`voice_control` 14, `alkaline`
  AL-OD0; CO-PWG if F2 is not fixed first); `make -C tools/midi_test run`.
- **All-`off` identity:** with every track `off`, the TIM3 step event behaves exactly as at the
  base (host test HG2).

### 7.2 Host tests (L13: each compiles extracted firmware text; each break proof seds it)

| Test | Module | Laws | Break proof |
|---|---|---|---|
| HG1 | `scene_targets` (rewrite) | 64 rows; layout B IDs and k ↔ (track, lane); surviving IDs unchanged; audio-out and shuffle not automatable; F1 sets and restores bit 63 | `1u <<` for `1ull <<` |
| HG2 | `seq_routing` (rewrite) | all `off` = base; pass = Pattern; ready clear = silent; routed trigger + specials together; the V1 cases (Pattern `sus` under a plain store note fires plain; Pattern `rel` on an empty store step opens no window); `ato` off queues nothing | route the trigger test only |
| HG3 | `gen_engine` (rewrite) | rebuild triggers; one track per pass; G10/G11; the lane overlay and restore; the RE5 notification rebuilds every track playing the Scene | drop the bulk-writer notify |
| HG4 | new `gen_arp` | every `dir` × `oct` × interval set; windows: `sus`→`rel` inclusive, next input exclusive, wrap, active `rel` (V3), conditional `rel` (V4), empty-step `rel` (V2); note lengths (V5, Q-B6); position rule (§4.3); the `lst` chain; pass; Morph per field; `rnd` repeatable for the same inputs (§13 A4) | make `rel` exclusive |
| HG5 | `autosave_scene` (rewrite) | v4 geometry; the three arrays round-trip through AutoSave and `sceneset`; a missing key loads `off` | shift `GEN_LANE` by one |
| HG6 | `liverec_hold` (extend) | V6: R2 writes `s-l` on a non-Colloid arp track; V8: no echo mark on a non-pass generator track | drop the generator test |
| HG7 | new `menu_genfield` (if AQ1's form is chosen) | masked single-lane write per held step (L10); the field count hides cells beyond it | write the effective lane to every held step |

Run 2's modules are rewritten, not reused, because they encode the 4-lane layout. Each old file
is deleted in the step that replaces it (B11).

### 7.3 Device checks (after the page step, and at the end)

1. SHIFT+MODE STEP opens the page; MODE3 blinks; `gen` shows `off` alone; the browse shows
   `Arpegtr`/`arp`.
2. `arp` with all intervals `off`: the track plays exactly as before (pass), with P4's
   `sus`/`rel` behaviour.
3. `in1` set: plain steps each play one note transposed by `in1`; a `sus`…`rel` span arps
   through the sequence and stops at `rel`'s `len`.
4. Each `dir` and `oct` value audibly; `vel` patterns; `nln`.
5. Sustain mode reads `on` on the STEP third screen after choosing `arp`, in the edited Scene
   only.
6. Record MIDI held notes with sustain mode on: each held note becomes an arp run of its
   length; overlapping notes keep the position on a Colloid and a non-Colloid alike (V6).
7. Lane automation on a step (held-step edit) changes the arp from that step; the underline
   shows in every mode; SHIFT edits the Morph endpoint; the global Morph moves the arp.
8. A Scene change to a Scene with a different arp: the track is silent until rebuilt, never
   wrong; kept tracks keep playing (S098 P1).
9. `ato` off: the track's automation is not read; the underline still shows.
10. Audio out and shuffle no longer offer automation; their settings still work and save.
11. AutoSave restore and Scene save/load keep the generator settings; a type change, copy and
    clear behave per §6.1.
12. CPU: the worst Scene (Katran/Tetrakt) with seven arp tracks shows no new underruns
    compared with the same Scene at `off` (§13 R3).

---

## 8. Scope options and their prices (for OD6, OD7, OD10)

| Item | Est. linked | Basis | Default |
|---|---:|---|---|
| F1, targets, Scene data, AutoSave v4, RE5 | 2.5–3.5 KB | run 2 per file: `SceneData.c` +1,112, `SceneModTargets.c` +1,080, `Autosave.c` +252, `storageTypes.c` +204; RE1 should cut the setters | in |
| Engine core and routing | 3.0–3.5 KB | run 2 measured 2,609 + 344 (no LTO) | in |
| Arp build, field table, Morph | 2.0–2.5 KB | run 1 LTO: `arp_build` 680, `arp_velocity` 288, `arp_decode` 116, …; P6 adds four directions and the window rules | in |
| Page (AQ1 form) | 2.0–3.5 KB | one static block (Est. 192 B) plus one label/dtype hook and the browse view; run 2's private owner was ≈ 6.3 KB | in |
| V6, V8, V9, V10 | 0.2–0.3 KB | four small tests or calls, each Est. < 40–100 B | in |
| LTO churn | 2–3 KB | run 2 +2.7 KB; P4-6 +855 B for +509 B of code | — |
| **Core total** | **≈ 12–16 KB** | | |
| OD11 (`noinline` on the copy/clear runners) | −0.8 KB | run 2 measured −792 B | in, first (B10) |
| Commit (RE6) | 1.0–1.6 KB | run 1: `ccSvc_runGeneratorCommit` 588, `gen_commitBuildStep` 748 (LTO); RE6 should be less | later |
| Live MIDI arp (`MNM_ARP`) | ≈ 1.5 KB + 140 B RAM | run 1: `arpPublish` 636, `arpOn/Off`, `liveSet/liveStep` | later |

The core fits the proposed +19,000 B ceiling with about 3–7 KB to spare. Both later items
together would bring it close to the ceiling.

---

## 9. Cost

### 9.1 RAM (for your sign-off; P1 approved ≈ 5,483 B)

| Row | Owner | Region | Bytes | Object |
|---|---|---|---:|---|
| S | `GeneratorEngine.c` | SRAM1 | 3,696 | `gen_trig` + `gen_spec` |
| R | `GeneratorEngine.c` | SRAM1 | ≈ 242 | runtime state (§6.2), without `gen_live` |
| C | `SceneData.c` | SRAM1 | 1,309 | 77 B × 17 Scene records |
| K | `filesystem.c` | SRAM1 | +74 | stage cache 2,048 → 2,122 |
| F1 | `sequencer.c` | SRAM1 | +4 (+4 alignment) | the 64-bit dirty mask |
| M | menu | SRAM1 | ≈ 8 | browse candidate, edit flag |
| | | **Total** | **≈ 5,340** | +140 B if the live arp is in scope |

- PAR mirror ids cost 0 B (the fixed 384-entry array).
- No DTCM, ITCM or SRAM2 use.

### 9.2 CPU

- **Per sample:** none. **Per block (render):** none.
- **TIM3:** Est. < 40 cycles per track per step (the routed read). `TIM3_IRQHandler`'s body
  changes; it is measured and explained.
- **Foreground:** one track build per main-loop pass (Est. < 60 µs), and the switch-time build
  (Est. < 420 µs for seven tracks). Both are measured in the dive with the DWT cycle probe
  (DEV only) before the schedule fixes them (§13 R3, AQ6).

---

## 10. Order

Every step builds when applied (L15). No user-visible option appears before it works (L11).
The lines are Est. against the dive's base, for you to set (OD10).

| Step | Work | Visible | Host tests | Line (cumulative, linked) |
|---|---|---|---|---|
| P6-0 | Baseline into `tools/dsp_test/baselines/s106p6/`. OD11 measured on its own (B10). F2 (CO-PWG) test-only fix (A8). E6/E8 if you keep them in (§15 B) | — | suite | −800 |
| P6-1 | F1: the 64-bit Scene automation mask | `5sc`..`7sc` restore at a transport reset (P1 R13) | HG1 (mask) | −700 |
| P6-2 | Scene targets: audio-out and shuffle rows become reserved placeholders (IDs kept); their users lose the automation cases | automation removed from `ou`/`shu` | HG1 | +500 |
| P6-3 | Scene data (RE1 for the three arrays), AutoSave v4, `sceneset`, keep mask, copy/clear, fan-out, RE5 | nothing | HG5, HG3 (notify) | +3,500 |
| P6-4 | Engine core with no type registered; the switch hooks; the routed read; the `ato` gate; the lane rows of kind `GEN_LANE` in the placeholders (not pickable while no type exists) | nothing | HG2, HG3 | +7,500 |
| P6-5 | The arp: registry entry, build, field table, Morph, pass | nothing yet (no page) | HG4 | +10,000 |
| P6-6 | The Generator page: mode `0x06`, LED, static block, registry-labelled cells, browse, held-step write, underline, Morph view, SEQ output row; the auto-on (V9); the hold release (V10); lanes become pickable | the page and the arp | HG7 | +14,000 |
| P6-7 | Live-record rules: V6, V8 | recording on arp tracks | HG6 | +14,300 |
| — | Your hardware test (§7.3) | | | the total within the ceiling you set |
| later | Commit (RE6); live MIDI arp | | | priced in §8 |

Run 2's files are deleted in the step that replaces each: `scene_targets` at P6-2,
`autosave_scene` at P6-3, `GeneratorEngine.c/.h`, `gen_engine`, `seq_routing`,
`seq_scenemask` and `gen_host.h` at P6-4, `menuGenerator.c/.h` at P6-6, and
`baselines/s106p1/` at P6-0 (B11).

---

## 11. Process

- **The deep dive:**
  - re-checks every Code item of §1 and the V1 consumers against its base;
  - answers each Verify;
  - prices §8 with a per-file no-LTO prototype where it is cheap (L6);
  - measures the arp build and the switch-time build with the cycle probe (AQ6);
  - brings back any departure from this plan before scheduling.
- **The schedule** follows `S106_P1_IMPLEMENTATION.md` revision 2's form: entries with file and
  line, anchors and complete new code; host tests with extraction commands and break proofs;
  per step, the flash line, the RAM rows and the expected body changes with their causes.
- **Notes and measurements** go in `S106_P6_NOTES.md`, never in the schedule (L18; P5 Dv1).
- **A quoted flash figure is a linked scratch-build measurement** (P5 §9.8 item 6).
- **A step-line overrun stops the work** until you answer (P5 Dv2, D3).

---

## 12. Interaction checklist (P1 R6, updated for P4)

The dive confirms, for each, whether it reads the input (Pattern) or the output (store):

| Interaction | Reads | Basis |
|---|---|---|
| Trigger test, step specials, deferred fire | output | V1 |
| Muted self-mute probe | output | P1 §4.5 |
| Live-record ring, muted recording fired bit | input | G30 |
| Live erase | input (Pattern bit) | P1 §4.5 |
| Echo marks, pending-trigger cancel | none on non-pass generator tracks | V8 |
| Looper | **Verify:** the looper replays fired events; it should replay the output | `PERFORMANCE_RECORD_SPEC.md` §1.2 |
| `lst` chain (`seq_trackLastConditionFired[]`) | output | P1 §6.5 |
| Ramps | input automation, `ato` on only | G3 |
| Shuffle / micro-timing | output's step; store timing is 0 | §4.4 |
| `seq_susHoldMask`, `seq_keyOwnMask` | output triggers (never set on non-pass) | V1, V7 |
| Copy/clear, Scene 17, Bank Load | input; they request rebuilds through `pat_markSceneDirty()` and RE5 | P1 §4.2 |
| Note modes | unchanged until the live arp (B9) | §4.6 |
| LED SEQ row | output in Generator mode only | G29 |

---

## 13. Risks and ambiguities

### 13.1 Risks

- **R1 Flash is the binding constraint.** The ceiling before the warning is 20,952 B, and the
  core is Est. 12–16 KB with 2–3 KB of LTO churn included. Run 1 needed 22,332 B. If RE1 or
  the page hook does not shrink as planned, the page step is the one that crosses the line.
  OD11 first gives back about 800 B.
- **R2 The routed read is the correctness core.** A missed read plays input specials on
  output notes, and those failures are silent or stuck notes (V1). HG2's break proof and the
  §12 checklist cover it; the looper is the least certain row.
- **R3 Foreground build cost on a loaded device.** The main loop has no free render time while
  playing. A 60 µs build per pass, or a 420 µs switch-time build, lands on the Katran/Tetrakt
  Scenes that already reach 100–105 % block maxima and produced underruns in the P5 confirming
  run. An underrun is audible, and E4 (the render cap) is not decided. AQ6 asks whether the
  switch-time build is split per track across passes (G10 then keeps a switched track silent
  for up to seven passes) or bounded by a time budget.
- **R4 Rebuild storms.** Morph LFOs on voice Morph, length automation and recording bursts
  (V11) can rebuild a track many times per bar. It is bounded per pass, but each rebuild of a
  `rnd` arp may change the sequence (A4).
- **R5 Target ID reuse.** IDs 392..397 and 419..425 become lanes. Stored audio-out and shuffle
  automation on your cards would drive arp lanes on tracks 1–2 and 3–7 (no migration). A
  stored MIDI Learn row on those indices names a lane; it is refused on load (P3 §8.7). Clear
  that automation before use.
- **R6 AutoSave v4.** The first boot rejects the v3 record, so unsaved live state is lost
  once.
- **R7 Plain-step arps play one note.** Under D2 a plain input plays only seq[0]. A Pattern
  entered from the menu with no `sus`…`rel` spans therefore sounds transposed, not
  arpeggiated, until spans are added or recorded. This is the rule as decided; it may surprise
  on the device.
- **R8 Double notes from live input** (B9). On a non-pass arp track a live note plays the
  voice directly while the arp also plays. With the key hold, the arp's next note ends it.
- **R9 `ato` off and `rtk`.** If `rtk` is the arp track and `ato` is off, recorded lane
  automation is not read back (P1 R8). The underline still shows it.
- **R10 Layout churn.** The mixer and TIM3 bodies move without any change of theirs
  (P2 L12). Measured and explained, not stopped on.
- **R11 `menu.c` size.** 21,544 lines. A page hook in the generic label/dtype path touches the
  most-used code in the menu; HG7 and the device checks cover it.

### 13.2 Ambiguities (readings this plan takes; correct any that are wrong)

- **A1 "Generators menu item".** Read as the Generator page on SHIFT+MODE STEP (P1 §5.1), with
  the category label `Generatr` that already exists. No other menu has a generator item.
- **A2 Which Scene the page edits.** Read as the viewed Scene (SD2), like every Scene-setting
  cell. With per-track Scene playback the track may play another Scene. The SEQ output row then
  shows the store built for the **played** Scene. The two can differ on screen.
- **A3 Arp rate.** One note per track step; the track's scale sets the speed. No faster or
  slower arp rate is in P6.
- **A4 When `rnd` re-rolls.** P1 says "rolled at build". Every rebuild then re-rolls, and a
  rebuild happens on unrelated edits (recording, Morph, length automation). The plan reads
  "rolled at build" as **seeded from the input** (track, Scene, input step, lanes), so the
  same inputs give the same order and a commit writes what plays. The alternative is a new
  roll at each rebuild (AQ5).
- **A5 Pass-through and holds.** On a pass track every P4 behaviour applies (holds, `rel`,
  key hold). A change from pass to non-pass (an interval set by automation) mid-hold leaves
  the hold until the arp's first note, unless V10's release also runs on a pass↔non-pass
  change. The plan releases only at a `gen` type change, as V10 says.
- **A6 `asc`/`dsc` with duplicates.** Bipolar intervals can produce equal pitches (`in1` = 0
  with `in2` = +12 under `+1`). The plan keeps duplicates in sorted order, with no removal.
- **A7 `pdl` with one interval.** The sequence alternates root and the interval; `pdl` with
  only an interval of 0 plays the root every step.
- **A8 Velocity patterns over a long window.** `rup`/`rdn`/`pk` span the window's length,
  which the build knows. Over a wrap-to-itself window that is the track length.

---

## 14. Statements made out of date (for you to act on)

**After P6** (the P1 §11 list, with five lanes, 35 targets and audio out):
- `MEMORY.md` §Sequencer/Timing "Per-track timing (S078)" and `PATTERN_DYNAMIC_STACK.md`
  §6.4: shuffle is no longer step-automatable. Audio out is no longer step-automatable.
- `MENU_UI_SPEC.md`: SHIFT+MODE STEP opens the Generator page (`MENU_UI_SPEC.md:440` "SHIFT+MODE
  STEP is only SOM entry" and `:556`); `SOM_PAGE` renamed; MODE3 blinks in mode 6; the SEQ row
  in Generator mode; the underline in every mode; the `cmt` cell if in scope.
- `MIDI_SPEC.md`: field-level Learn rows (if AQ7); `MNM_ARP` if the live arp lands.
- `MODULE_INTERCHANGE_SPEC.md`: `GeneratorEngine`; the routed step reads; the commit job class
  (if in scope).
- `PERFORMANCE_RECORD_SPEC.md`: recording on a generator track writes the Pattern; V6 and V8.
- `FILESYSTEM_SPEC.md` / `STORAGE_SRAM_MANIFEST.md`: AutoSave v4 boundary 192/448; the
  `sceneset` keys; the RAM rows; the stage cache.
- `knowledge_files/drafts/GENERATOR_PAGE_SPEC_DRAFT.md`: superseded.

**Still owed from P4/P5** (`S106_P5_REVISIONS.md` §7 and §10.5, not yet acted on):
- `MEMORY.md` flash and ITCM figures: now 716,328 / 753,664 B (headroom 37,336 B) and 15,424 B
  (Measured, §1.1).
- `MEMORY.md` "pat_background_region … 10,528 B" is 10,529 B; "Step edit … `fil` … `rol`" is
  `len` and `rlt`.
- The G1/G2 runtime-type rule as a binding-rule candidate (P5 §10.5).

---

## 15. Open questions

Each has a recommendation, so "as recommended, except …" is a complete answer.

### A. Architectural questions to answer before implementation starts

| # | Question | Recommendation |
|---|---|---|
| AQ1 | **Page mechanism (OD4):** (a) a static `GENERATOR_PAGE` block whose PAR-id cells take their labels and values from the type registry through one hook (§6.5); (b) a private delegated owner like `MENU_CELL_EFFECT` (run 2's ≈ 6.3 KB); (c) (a), and also move `menuEffects.c` onto it | (a). (c) later, as its own job |
| AQ2 | **RE1 scope (OD1):** a table-driven store for the three new arrays only, or migrate every Scene byte now | New arrays only. Migration touches AutoSave and `sceneset` for every field, which is a risk unrelated to this feature |
| AQ3 | **RE2 scope (OD2) and the lane's descriptor:** lanes only (length/scale/audio-out/FX send stay as they are), with the lane derived from the index (no new field, no L17 warnings)? | Yes to both |
| AQ4 | **Layout B (Q-B2)**, with audio out and shuffle as reserved placeholders until the lanes fill them in P6-4? | Yes |
| AQ5 | **`rnd` (direction and `vel`):** (a) seeded from the inputs, so a rebuild repeats the order and a commit writes what plays; (b) a new roll at every rebuild | (a) |
| AQ6 | **Switch-time build:** (a) all changed tracks at once after the switch (Est. < 420 µs, P1); (b) one track per pass, silent until built (G10); (c) (a) bounded by a cycle budget, the rest per pass. The dive measures the build first | (c), with the budget set from the dive's measurement on the worst Scene |
| AQ7 | **Field MIDI Learn (OD9, G33):** the field index in the Learn row's `type` (P1 FQ11), or no Learn for generator fields in P6 | No Learn in P6; with one field per lane, a lane Learn row could later be the field |
| AQ8 | **Scope (OD6, OD7, OD10):** commit and the live MIDI arp in a later phase, and the ceiling for P6 at +19,000 B linked (B10), with §10's step lines? | Later; +19,000 B; set the lines after the dive |
| AQ9 | **V6 (B4):** (c) `s-l` on every instrument on non-pass arp tracks (relaxing Q11 there only); (a) accept that non-Colloid arps restart; (b) treat a `sus` inside an open hold as legato | (c) |
| AQ10 | **Gate rules V3/V4/V5 (B1–B3, Q-B6):** an active `rel` ends a window exclusive and opens its own note; a `rel` step's condition is ignored; a one-step note is capped by its `len` | Yes to all three |
| AQ11 | **Position rule (Q-B7):** `leg`/`s-l` keep the position; plain/`sus` restart it | Yes |
| AQ12 | **V8 (B6) and V10 (B8):** no echo mark or pending cancel on non-pass generator tracks; a `gen` type change releases the step hold and the key hold. Should a pass ↔ non-pass change release too (A5)? | Yes; yes; no (type change only) |
| AQ13 | **V9 (B7, Q-B8):** the `arp` auto-on writes sustain mode in the edited Scene only, once; leaving `arp` does not clear it | Yes |
| AQ14 | **Field values (Q-B3, Q-B4, Q-B5, Q-B9):** intervals ±63 with 64 = root; `oct` `0 +1 +2 +3 -1 -2 +-1 +-2`; `dir` `up dn u-d d-u asc dsc pdl rnd`; drop `gen_fixed` | Yes to all |
| AQ15 | **RAM (§9.1):** ≈ 5,340 B SRAM1 (+140 B with the live arp), within P1's approved ≈ 5,483 B, including the +74 B stage cache | Approve |

### B. Unanswered items carried from `S106_P5_REVISIONS.md` §8 (not architectural)

These do not block the design, but P6-0 depends on them.

| # | Question | Recommendation |
|---|---|---|
| A1 | The P4 hardware test (items 1–26): you report it complete. Did any item fail or surprise you? Items 4, 9, 10 and 15 feed V6, V9 and V7 | — (your report) |
| A2, A5 | Accept P4-6 (+1 B RAM, +1,364 B) and the step-line overruns, so P4 totals +5,860 B against B-1 | Accept |
| A3, A4, A9 | Keep SD2 under F1; confirm SD1–SD11; keep F3's BAR/CC2 behaviour | Keep / confirm / keep |
| A8 | Fix F2 (CO-PWG nondeterminism) at P6-0, test-only | Yes |
| B11 | Delete run 2's leftovers in the replacing steps (§10) | Yes |
| D1 | Move `S106_P4_IMPLEMENTATION.md` §10 into `S106_P4_NOTES.md` (it does not exist) | Yes (a separate document turn) |
| E2 | Delete the `SD_CARD_106_P4*` evidence copies (the crash is confirmed closed) | Yes, your action |
| E3, E4 | A DEV-only fault capture; the render cap as a production rule | E3 yes; E4 decide separately (it bears on R3) |
| E6, E8 | The read-path type guard; a host law for G2 | At P6-0, if you keep them in this phase |
| E7 | Katran G-CPU4 saving (300–400 cycles a block) | Price separately; it bears on R3 and device check 12 |
