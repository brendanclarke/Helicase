# Session 106 -- Pattern Generators, Arpeggiator, Sustain/Legato/Release

```
DATE: 2026-11-29 / 2026-11-30 / 2026-12-01
SESSION GOAL: Design and implement the Pattern Generator system (per-track generator reading Pattern, writing RAM output for TIM3), with the arpeggiator as the first generator type, sustain/legato/release step specials for recording held notes, and all supporting infrastructure (Scene targets, automation, menu, persistence).
COMPLETED: Full implementation across nine phases (P1-P9). The arpeggiator plays from Pattern data and from live held keys (transport running and stopped). Sustain/legato/release step specials record and play back held notes. Five automatable generator lanes per track (35 Scene targets). Generator page on SHIFT+MODE STEP. Scene-change crash diagnosed and fixed. Step Multiple parameter added. Velocity per retrigger, octaves 0..+7, off-in-the-middle interval encoding. 149 host break lines caught, 4 MIDI breaks caught.
VERIFIED ON HARDWARE: Partial. Scene-change crash fix confirmed on device (2026-11-30). P7 image "seems ok". P9 and Step Multiple device tests outstanding.

CHANGES THIS SESSION:
- Core/Bank/Scene/Pattern/GeneratorArp.c (new): arp type registry row, field table, build function, sequence builder, live note source, value tables, step multiple
- Core/Bank/Scene/Pattern/GeneratorEngine.c/.h: type-agnostic engine (store, rebuild, routed read, budgeted build, Morph, field decode, aux accessors, live note type)
- Core/Bank/Scene/SceneData.c/.h: scene_gen_settings_t (77 B per Scene), setter, RE5 notification
- Core/Bank/Scene/SceneModTargets.c/.h: 35 GEN_LANE targets in layout B, lane decode/format/retarget
- Core/Bank/Scene/Preset/ParameterArray.h: PAR_GEN_TYPE through PAR_GEN_AUX
- Core/Sequencer/sequencer.c/.h: routed read (seq_stepRead), live arp clock/mailbox/API, roll classes, sustain hold mask, key ownership, release windows, step multiple per-step decision
- Core/MIDI/MidiNoteModes.c/.h: MNM_ARP mode, held-key set, arp publish, held count, note-off age
- Core/Hardware/frontPanel/buttonHandler.c: overlay singles on arp tracks, overlay sustain-mode fixes (F3), Generator mode entry
- Core/Menu/menu.c/.h/menuPages.h: Generator page (SHIFT+MODE STEP), gen browse, field cells, aux cell, SEQ output row, track-settings third screen, sustain cell, held-step field editing, cursor visibility
- Core/DSP/Instruments/InstrumentManager.c: G1 (modulation target type guard), G2 (descriptor range guard) -- Scene-change crash fix
- Core/Bank/Scene/Pattern/PatternData.c/.h: sustain mode storage (PAT4 byte 6), shared header reader
- Core/Bank/Scene/AutoSave/Autosave.c/.h: v4 format with generator Scene cells
- Core/Bank/Scene/storageTypes.c, filesystem.c: sceneset gen arrays, stage cache, keep mask
- Core/Menu/CopyClear/copyOps.c, copyClearService.c: lane retarget, sustain copy/clear
- Core/MIDI/MidiNotes.c: note-off age
- tools/dsp_test/: 11 host modules updated or created (gen_arp, gen_engine, menu_genfield, scene_targets, seq_rollclass, seq_routing, im_trigger, pat4_trackhdr, liverec_hold, vc_strip, colloid)
- tools/midi_test/: MNM_ARP laws, held-count break, arp break

KNOWN ISSUES INTRODUCED:
- L1: a shuffle-deferred live arp note whose hold ends before the fire re-reads the Pattern
- L4/L5/L9: position wrap at 256 notes; a chord falling to one passing key goes silent
- L10: the ramp predictor reads the current step's decision for the next step (accepted)
- CO-PWG host test was nondeterministic (fixed at P7-0)
- Katran fails device gate G-CPU4 by ~1-1.5% (predates S106; not changed)

KNOWN ISSUES RESOLVED:
- Scene-change freeze/crash: Morph worker wrote cross-type descriptors into mismatched runtime slots (G1/G2 fix, confirmed on device)
- F1 (P5): a key hold's key-up cut whatever note replaced the held note (ownership mask fix)
- F3 (P5): a MIDI overlay single/flam in sustain mode never released (heldMidiNote fix)
- 32-bit automation mask could not address indices 32+ (widened to 64-bit)

NEXT SESSION RECOMMENDED GOAL: Device test of P9 live arp, F1-F3, and Step Multiple. Update specification documents (MEMORY.md, MENU_UI_SPEC.md, MIDI_SPEC.md, PERFORMANCE_RECORD_SPEC.md, PATTERN_DYNAMIC_STACK.md, MODULE_INTERCHANGE_SPEC.md, etc.) with all S106 changes.
BLOCKERS: P9 and Step Multiple device tests not yet run. The P4 item-by-item hardware test (26 items) has not been reported.

CRITICAL REMINDERS FOR NEXT SESSION:
- Flash: 731,780 / 753,664 B (headroom 21,884 B). The link_budget.py warning starts at 16,384 B free.
- ITCM: 15,424 / 16,384 B (unchanged throughout S106).
- AutoSave is now v4. A v3 record is rejected on first boot after flashing P7+.
- Interval bytes changed meaning at F3: re-choose arp on existing arp tracks after flashing.
- The type byte now packs id (bits 0..2), aux (3..6), ato (7). GEN_TYPE_MASK is 0x07.
- No spec document was updated during S106. The out-of-date list is extensive (each phase lists its own).
- 149 host break lines caught, 4 MIDI breaks caught. Known host failures: voice_control 14, alkaline AL-OD0 (golden file).
```

---

## 1. Plan and Scope

**Branch:** `dev-ph7-alkaline`. **Starting base:** `68694bb9` (uncommitted P4 implementation when the session opened on 2026-11-29).

**Plan documents (in order of creation):**
1. `S106_P1_GENERATORS_PLAN.md` -- Full behaviour design revision 5 (rules G1-G43, arp design, Scene targets, data model, architecture, menu)
2. `S106_P1x_FAILED_IMPLEMENTATION.md` -- First failed run (5 behaviour defects, +22,332 B flash, +5,584 B RAM)
3. `S106_P1_IMPLEMENTATION.md` -- Implementation schedule revision 2 (second run, stopped at step 6)
4. `S106_P2_GENERATORS_ARP_CORRECT_IMPLEMENTATION.md` -- Corrected plan with 18 lessons (L1-L18) and 6 reusable elements (RE1-RE6)
5. `S106_P3_ARP_GENERATOR_SUSTAIN.md` -- Combined sustain/arp plan (5 lanes per track, 35 Scene targets, decisions D1-D9)
6. `S106_P4_SUS_LEG_REL.md` -- Full sustain/legato/release plan revision 2 (Q1-Q26 all answered)
7. `S106_P4_IMPLEMENTATION.md` -- P4 implementation schedule (steps P4-0 through P4-5)
8. `S106_P4_NOTES.md` -- P4 implementation measurements
9. `S106_P5_REVISIONS.md` -- Post-P4 revisions, Scene-change crash investigation and fix, V1-V14 design revisions
10. `S106_P6_GENERATOR_MENU_ARP.md` -- Consolidated generator plan (the single reference for the feature)
11. `S106_P7_GENERATORS_PRE-IMP.md` -- Pre-implementation groundwork plan (C1-C8 principles, measured flash basis)
12. `S106_P7_IMPLEMENTATION.md` -- P7 implementation schedule and log (steps P7-0 through P7-7)
13. `S106_P8_GEN_ARP_COMPLETION.md` -- P8 arp completion plan (W1-W6, Q1-Q28 answered)
14. `S106_P8_IMPLEMENTATION.md` -- P8 implementation schedule and log (steps P8-0 through P8-4)
15. `S106_P9_REVISIONS.md` -- Live arp diagnosis, design (W1-W7, Q1-Q11), follow-ups F1-F3, Step Multiple (Q12-Q25)
16. `S106_P9_IMPLEMENTATION.md` -- P9 implementation notes (live arp, F1-F3, Step Multiple)

### 1.1 Session goal

Design and implement the Pattern Generator system: a per-track generator that reads the track's Pattern and writes a RAM output pattern consumed by the TIM3 step event. The arpeggiator is the first generator type. The system includes sustain/legato/release step specials for recording held notes, five automatable lanes per track (35 Scene targets using layout B IDs), a Generator page (SHIFT+MODE STEP), and all persistence (AutoSave v4, sceneset, Morph, copy/clear).

### 1.2 Why nine phases

The feature failed twice (P1 run 1 and P1 run 2) before the approach was restructured. P1 run 1 produced 5 behaviour defects, exceeded flash by 22 KB, and failed 8/9 host tests. P2 extracted 18 lessons and 6 reusable elements. P3 combined sustain and the arp into one plan. P4 implemented sustain/legato/release as a standalone feature, deliverable on its own. P5 discovered and fixed a pre-existing Scene-change crash and revised the arp design for P4's code. P6 consolidated everything into one plan. P7 built every type-agnostic mechanism. P8 added the arp type. P9 added the live arp, velocity per retrigger, octaves 0..+7, off-in-the-middle intervals, and the Step Multiple parameter.

---

## 2. Phase P1 -- Design and Two Failed Implementation Runs

**Date:** 2026-11-29. **Commits:** none (working tree only).

### 2.1 The design (revision 5)

`S106_P1_GENERATORS_PLAN.md` defined:
- **Rules G1-G43:** one generator type per track per Scene; Scene parameters; the generator store (device-wide RAM buffer); the routed read (V1); `ato` (the auto-on gate); browse, output view, underline; commit rules.
- **Arpeggiator (section 6):** intervals, octaves, directions (`up dn u-d d-u asc dsc pdl rnd`), velocity patterns, `nln` (note length as a fill percentage).
- **Sustain/legato/release (section 7):** `sus`/`leg`/`s-l`/`rel` values on the `rlt` parameter.
- **Scene targets (section 1.8):** layout B target IDs, keeping every surviving ID in place.
- **Data model (section 3):** `gen_type[7]`, `gen_lane[7][5]`, `gen_lane_morph[7][5]` = 77 bytes per Scene.
- **Generator store (section 8):** `gen_trig[7][16]` + `gen_spec[7][128][4]` = 3,696 bytes of SRAM1.
- **Defect F1:** the 32-bit `seq_scene_automation_dirty` mask could not address indices 32+.

### 2.2 Run 1 -- failed

`S106_P1x_FAILED_IMPLEMENTATION.md` records:
- **5 behaviour defects (F-B1 through F-B5).**
- **Resource overrun:** +22,332 B flash (the page alone was +9,932 B, mostly duplicated mechanisms), +5,584 B RAM.
- **8/9 host tests unwritten.**
- The private-owner page model (a copy of `menuEffects.c`) was the main cost driver.

### 2.3 Run 2 -- stopped at step 6 of 10

`S106_P1_IMPLEMENTATION.md` (revision 2). Reached +15,884 B flash at step 6 and was stopped. The engine core (steps 4-5) was sound; the page (step 6) repeated the same private-owner pattern as run 1.

### 2.4 Lessons extracted (P2)

`S106_P2_GENERATORS_ARP_CORRECT_IMPLEMENTATION.md` extracted:
- **18 lessons (L1-L18):** L1 reuse existing mechanisms, L2 generalise once, L3 never copy a page owner, L8 no echo marks on generator tracks, L11 browse offers only registered types, L14 extractable logic, L16 LTO repartitioning is real and must be measured, L18 notes go in their own file. All are binding.
- **6 reusable elements (RE1-RE6):** RE1 generic Scene parameter table, RE2 generic lane target kind, RE3 field descriptors, RE4 registry-labelled static page, RE5 "Scene settings replaced" notification, RE6 type-agnostic Morph.
- **Per-file measurements from run 2** and 12 open decisions (OD1-OD12).

---

## 3. Phase P3 -- Combined Sustain/Arp Plan

**Date:** 2026-11-29. **Plan:** `S106_P3_ARP_GENERATOR_SUSTAIN.md`.

Combined sustain and the arp into one plan. Key decisions:
- **D1:** Audio out and shuffle leave the automatable set.
- **D2:** The arp has no step-length field; its gate is the input's `sus`/`s-l` ... `rel` span.
- **D3:** Choosing `arp` turns the track's sustain mode on.
- **D8:** Seven fields in five lanes: `in1`, `in2`, `in3` (one bipolar lane each); `oct` + `nln` (packed); `dir` + `vel` (packed).
- **Layout B (Q-B2):** lanes take the freed IDs in place; existing IDs do not move.
- **35 Scene targets total:** 7 tracks times 5 lanes.

---

## 4. Phase P4 -- Sustain/Legato/Release Implementation

**Date:** 2026-11-29. **Plan:** `S106_P4_SUS_LEG_REL.md` revision 2. **Schedule:** `S106_P4_IMPLEMENTATION.md`.

### 4.1 What P4 delivered

The sustain/legato/release system, implemented as a standalone feature:

| Feature | Location |
|---|---|
| `rlt` values: 10 (sus), 11 (leg), 12 (s-l), 13 (rel); names, clamp, count assert, `rlt`/`len` labels | `MenuText.h`, `menu.c`, `MenuLabels.c` |
| Roll classes and dispatch helpers (`SEQ_ROLL_IS_RATE/HOLDS/LEGATO/REL`) | `sequencer.h`, `sequencer.c` |
| Trigger flags in `layers` bits 6/7 (`SEQ_TRIG_HOLD`, `SEQ_TRIG_LEGATO`) | `sequencer.h`, `sequencer.c` |
| Colloid open gate, legato bit, SD3 (legato only over a sounding note) | `Colloid_triggerVoice()`, `Colloid_isSounding()` |
| `rel` window, `seq_susHoldMask`, stop/once-stop/mute releases | `sequencer.c` |
| Sustain-mode storage: PAT4 byte 6, shared header reader, copy/clear, identity, mirror | `PatternData.c/.h`, `filesystem.c`, `copyClearService.c`, `presetManager.c` |
| Third track-settings screen, the VOICE cycle, the scroll chain, markers | `menuPages.h`, `menu.c` |
| Recording R1-R5, the 500 Hz time test, the decision helpers, the gesture release | `LiveRecord.c` |
| Held-key count, note-off age | `MidiNoteModes.c/.h`, `MidiNotes.c` |
| Key hold: `seq_keyHoldFlags/Begin/End()` with the section 5.9 ordering rule | `sequencer.c`, `voiceControl_stripHold()` |

### 4.2 P4 measurements

| Gate | Result |
|---|---|
| Flash | 715,276 / 753,664 B (+4,496 B against baseline 710,780 B) |
| RAM | `seq_susHoldMask` 1 B, `midiNoteMode_held` 7 B, region +1 B x 17, padding +15 B: total +40 B |
| Host suite | 123 break lines caught |
| New P4 host tests | `seq_rollclass` (3 breaks), `im_trigger` (1), `pat4_trackhdr` (1), `liverec_hold` (1), `vc_strip` (1); `colloid` CO-LEG, CO-HOLD |
| MIDI suite | PASS; 3 breaks caught |
| ELF checks | oscillator loops 84/84 exact; mixer hot loops 37 equal / 0 / 0; 16/16 exact |

### 4.3 Deviations

- Dv1: Notes went into the schedule rather than a separate file.
- Dv2: Flash step lines P4-4 (+264 B) and P4-5 (+496 B) were passed without a stop.
- Dv3: SD1-SD11 confirmation not recorded.

---

## 5. Phase P5 -- Revisions, Scene-Change Crash

**Date:** 2026-11-29 / 2026-11-30. **Document:** `S106_P5_REVISIONS.md` revision 4.

### 5.1 P4-6 -- F1 and F3 fixes

**F1 (key-hold ownership):** A key hold's key-up always sent a release. If another trigger had replaced the held note, that note was cut short. Fixed with `SEQ_TRIG_KEY` (bit 5) and a 1-byte ownership mask (`seq_keyOwnMask`). `seq_keyHoldEnd()` now acts only when the bit is set.

**F3 (MIDI overlay sustain release):** With the PERF overlay active, a MIDI note that started an overlay single or flam in sustain mode was never released. Fixed by keeping `heldMidiNote` for sustain-mode singles and routing the MIDI note-off through a new `buttonHandler_overlayEndHold()`.

**P4-6 measurements:**

| Gate | Result |
|---|---|
| Flash | 716,640 / 753,664 B (+1,364 B against P4; +5,860 B against baseline) |
| RAM | net -4 B (`seq_keyOwnMask` 1 B, rest is layout) |
| Host suite | 124 break lines caught (+1: `seq_rollclass_break_own`) |

### 5.2 The Scene-change freeze and crash

**Symptom:** The UI froze with a continuous buzz, or the device rebooted, on some Scene changes. It reproduced on the pre-P4 image too.

**Investigation (5 diagnostic images, 4 card copies):**
1. **Not CPU overload:** worst measured 1.5 s window averaged 88.3% of render budget.
2. **Not the Katran code:** ASan/UBSan fuzz of 20,000 iterations found no OOB access.
3. **Fault captured in backup SRAM:** PC in `tkt_spaceOut()`, precise bus fault. `voice->line` (offset 1052) was overwritten.
4. **Writer captured by DWT hardware watchpoint:** `presetMorph_tick()` -> `instrumentManager_writeRuntimeInternal()` writing float 1.0 at slot 4 offset 1052. That offset is `ColloidVoice.fAmount` on a Colloid, but the runtime was a Tetrakt (whose offset 1052 is the delay-line pointer `line`).

**Root cause:** The Morph worker writes the new Scene's instrument parameters using the Scene's image type, but the runtime may still be the old instrument type (the slot commits only when the old voice goes quiet). A Colloid descriptor at offset 1052 (a float) overwrote a Tetrakt's `line` pointer, causing a bus fault on the next delay-line read.

**Fix (two guards in `InstrumentManager.c`):**
- **G1:** `instrumentManager_resolveModulationTarget()` refuses when the Scene's type differs from the runtime type.
- **G2:** `instrumentManager_writeRuntimeInternal()` refuses a descriptor outside the slot's runtime-type table (a range test, so a Basic row written to its Advanced runtime still passes).

**Measurements after G1 + G2:** flash 716,328 B (-312 B against P4-6 due to LTO). **Confirmed on the device on 2026-11-30:** no fault or watch hit across two boots and 10 traced Scene changes, including the slot 4 Colloid-to-Tetrakt transition that crashed before.

### 5.3 V1-V14 design revisions

P5 identified 14 revisions to the arp design arising from P4's code:
- **V1 (Routed Read):** The generator's routed read must replace every Pattern read that P4 made roll-sensitive. The trigger test and the specials reads must be routed together.
- **V2:** The arp build must find `rel` on empty steps.
- **V3:** An active `rel` step ends the open window exclusive and opens its own one-step window.
- **V4:** The arp build ignores a `rel` step's condition.
- **V5:** A one-step window's note length is min(`nln`, the input's `len`).
- **V6:** On a non-pass arp track, R2 records `s-l` on every instrument (relaxes Q11 for arp tracks only).
- **V7:** Leave the key hold on generator tracks as-is (P4-6 ownership handles it).
- **V8:** On a non-pass generator track, a recorded hit places no echo mark and cancels no pending trigger.
- **V9:** The `arp` auto-on writes sustain mode in the edited Scene only (S075 rule).
- **V10:** A `gen` type change releases the track's step hold and key hold.
- **V12:** Flash base after P4-6 is 716,640 B with 37,024 B headroom.

### 5.4 Other P5 findings

- **F2 (CO-PWG nondeterminism):** The host test read uninitialised state carried between groups. Fixed at P7-0 (test-only, 0 B firmware).
- **Katran G-CPU4 failure:** Device medians 18,632-18,839 against a gate of 18,640. Fails by about 1-1.5%. Predates S106.
- **Katran restart rule:** Decided to keep as-is (Katran stays silent after a Scene change until triggered).
- **Diagnostic image lessons:** SRAM2 does not survive a reset for the application's purposes; use backup SRAM at 0x40024000. `RCC_CSR` reads 0 at application start.

---

## 6. Phase P6 -- Consolidated Generator Plan

**Date:** 2026-11-30. **Document:** `S106_P6_GENERATOR_MENU_ARP.md`. **Base:** `c22a5607` (clean tree).

The single reference for the generator feature, superseding P3 section 8 and P5 sections 4-6. Key content:

- **What you get:** SHIFT+MODE STEP opens the Generator page. Row 0 is `gen` (`off` by default). Choosing `arp` adds seven fields, `ato`, and (if in scope) `cmt`. A non-off, non-pass track plays from the generator store rebuilt from its Pattern.
- **The arp's input is the Pattern, and its gate is the sustain special.**
- **Five automatable lanes per track, 35 Scene targets.**
- **Three success criteria:** flash (practical ceiling ~20,950 B), the routed read (V1), and foreground build cost on a loaded device.
- **Decisions AQ1-AQ15 all accepted as recommended.** Highlights: static page block, lanes derived from the index, layout B, `rnd` seeded from the inputs, budgeted switch-time build, no field Learn, commit and live arp deferred.
- **Cost estimates:** RAM ~5,340 B, flash priced by the dive against a proposed ceiling of +19,000 B linked, no per-sample DSP change.

### 6.1 Build state entering P6

| Item | Value |
|---|---|
| Flash | 716,328 / 753,664 B, headroom 37,336 B |
| ITCM | 15,424 / 16,384 B |
| Generator symbols linked | 0 |
| Practical ceiling | 20,952 B before the warning |

---

## 7. Phase P7 -- Pre-Implementation Groundwork

**Date:** 2026-11-30. **Plan:** `S106_P7_GENERATORS_PRE-IMP.md` revision 2. **Schedule:** `S106_P7_IMPLEMENTATION.md`. **Steps:** P7-0 through P7-7.

### 7.1 Principles (C1-C8)

| # | Principle |
|---|---|
| C1 | One mechanism per job (reuse, L1) |
| C2 | Tables, not code, per type |
| C3 | Inert until registered |
| C4 | Every byte is measured linked |
| C5 | Compaction that is not proven is not kept |
| C6 | No DSP change |
| C7 | Extractable logic (L14) |
| C8 | Generators are the first user, not the only one |

### 7.2 What P7 built (steps P7-0 through P7-7)

| Step | What |
|---|---|
| P7-0 | Baseline; CO-PWG made deterministic (H-1); P4 notes moved (H-2); run-2 leftovers removed (H-3) |
| P7-1 | OD11 (`noinline` on two copy/clear runners); `COLD_LAST` trials; flash survey |
| P7-1b | Page spike (scratch worktree, measured and discarded, to set P7-7's flash line) |
| P7-2 | F1 complete (64-bit automation mask with R12 guard and race closed); shared type guard on reads/writes (E6, E8); DEV fault capture (E3, HardFault handler with backup-SRAM capsule) |
| P7-3 | Audio out and shuffle leave the automatable set (D1); generic GEN_LANE kind in layout B; dead audio-out override machinery removed (SD2, -12 B RAM) |
| P7-4 | Generator Scene arrays (77 B per Scene), one setter, AutoSave v4, `sceneset`, keep mask, fan-out; RE5 |
| P7-5 | The engine (type-agnostic, `off` only in firmware, `tst` on the host); routed read; `ato` gate; switch hooks; service; lanes pickable when a type has fields |
| P7-6 | Hooks on registry flags: V6 (`s-l`), V8 (echo marks), V10 (`seq_releaseTrackHolds()`), V9 (auto-on helper) |
| P7-7 | Generator page on SHIFT+MODE STEP: entry, LED, static block, registry hook in label/value/commit/visibility paths, gen browse, ato, SEQ output row, Morph view predicate |

### 7.3 Key schedule decisions (SD1-SD15)

- **SD1:** Lane target rows are real `const` rows with NULL name pointers (not synthesised); 13 rows replace audio out / shuffle, 22 appended.
- **SD2:** Audio-out step-override machinery removed (-12 B RAM).
- **SD8:** Sub-page 0 = `gen` + 7 field cells (two halves of four); sub-page 1 = `ato`.
- **SD10:** Generator cells read the Scene directly and commit to the Scene (no parameter mirror).
- **SD11:** Mode 6 SEQ buttons not wired in P7; P8 wires them.
- **SD12:** No `gen_init()`; static initialisers.
- **SD14:** The `ato` gate sits inside `seq_queueStepAutomations()`.

### 7.4 P7 measurements

| Gate | Result |
|---|---|
| Flash | 718,944 / 753,664 B (headroom 34,720 B; +2,616 B against P6 base 716,328) |
| ITCM | 15,424 (unchanged) |
| SRAM1 `.bss` | 294,256 B (+5,172 against baseline; approved ~5,221) |
| Host suite | 134 break lines caught |
| Hot bodies | TIM3 662 instr, mixer 3,487, render 1,540 |
| Loop gates | 84/84 exact, mixer 37/0/0, 16/16 exact |
| Device | "seems ok" after a card clear |

---

## 8. Phase P8 -- The Arpeggiator

**Date:** 2026-11-30. **Plan:** `S106_P8_GEN_ARP_COMPLETION.md` (expanded, all questions answered). **Schedule:** `S106_P8_IMPLEMENTATION.md`. **Steps:** P8-0 through P8-4.

### 8.1 What P8 added

| Item | Description |
|---|---|
| The arp type | `GEN_TYPE_ARP` = 1 in the registry; `GeneratorArp.c` (new file); `arp` / `Arpegitr`; flags `PASS_WHEN_EMPTY | WRAPS | LEGATO_INPUT | SUSTAIN_ON | ATO_ON` |
| The arp build (`gen_arpBuild()`) | Reads the track's Pattern: `sus`/`s-l` ... `rel` spans arpeggiate, other inputs play one note. Notes placed in the store. Measured prototype: 2,601 B at -O2 |
| Field table (7 fields) | `in1`, `in2`, `in3` (intervals, `ORDERED | OFF_ZERO | SIGNED`), `oct` (0 +1 +2 +3 -1 -2 +-1 +-2), `dir` (`up dn u-d d-u asc dsc pdl rnd`), `vel` (h-l l-h rup rdn pk zig zag hll hhl lhl tre --- rha rnd), `nln` (note length) |
| GEN_LANE value reads | `gen_laneStoredValue()` for LATCH stamp and step-editor seed |
| Lane copy retarget | `sceneModTarget_genLaneRetarget()` for track copy |
| Held-step field editing (SD11) | Generator-mode SEQ, SELECT, BAR rows; the `sa_*` held-step family extended to Generator mode |
| Field-to-lane target map (W6) | Enables live recording, pot-clear and erase of field edits |
| `ato` from the type (Q12) | `GEN_F_ATO_ON` flag; a type change resets `ato` to the type's default |
| Build budget | `GEN_BUILD_BUDGET_US` set from measured builds |

### 8.2 Key decisions (Q1-Q28, SD-1 through SD-12)

- **Q3 (Generator-mode SEQ/SELECT/BAR):** SEQ row read-only showing arp output; SELECT picks bars (as in STEP mode); SEQ buttons hold steps for field automation.
- **Q10:** Full name `Arpegitr`.
- **Q12:** Per-type `ato` and defaults; every setting resets at a type change.
- **Q22-Q24:** The listed direction and velocity sets (no new patterns beyond P6).
- **SD-1:** A wrapper `sa_cellTarget()` picks the Generator or STEP cell map.
- **SD-5:** Two 15-entry sequence lists on the stack (U, and U sorted).
- **SD-8:** Type `off` in Generator mode shows the viewed Scene's Pattern.
- **SD-12:** `GeneratorArp.c` compiled at `-O2`.

### 8.3 P8 measurements

| Gate | Result |
|---|---|
| Flash | 727,416 / 753,664 B (headroom 26,248 B; +8,472 B against P7) |
| ITCM | 15,424 (unchanged) |
| RAM | row R re-grew by 14 B (`gen_builtType[7]`, `gen_builtLen[7]`) |
| Host suite | 140 break lines caught |
| TIM3 | Routed read becomes live: `gen_readStep()` inlined into the step event path |
| Loop gates | 84/84 exact, mixer 37/0/0, 16/16 exact |
| Device | Awaiting test |

**Commits during P7-P8:** `272b0384` (P7 pre-implementation), `8b4418f1` (P8 pre-implement).

---

## 9. Phase P9 -- The Live Arp

**Date:** 2026-11-30. **Plan:** `S106_P9_REVISIONS.md`. **Notes:** `S106_P9_IMPLEMENTATION.md`.

### 9.1 What you asked for

After flashing P8, held notes on a Colloid arp track played only the held note itself -- no arp. P8 built only the Pattern arp (input = recorded/entered steps). Live notes (MIDI, chromatic overlay, PERF overlay) still played the voice directly. The live arp (P1 G20, `MNM_ARP`) had been deferred. You specified:
- **N1:** The arp retriggers once per step of the track while something sustains the track.
- **N2:** The arp plays with the transport stopped, at the current BPM.

### 9.2 What P9 built

**MNM_ARP note mode:** `midiNoteMode_trackMode()` returns `MNM_ARP` when the active Scene's generator for the track is `arp`. It takes precedence over `MNM_PARA` and `MNM_LAYER4`. Note-on joins the slot's group (press order); no direct trigger and no key hold. The held count and LiveRecord report stay as normal.

**One key held:** Root = the key; lane intervals, `oct`, `dir`, `vel`, `nln` apply, exactly as the Pattern arp plays one input. All intervals `off` = pass (the key plays itself directly).

**Two or more keys (Q2 (b)):** The first four in press order, sorted low to high; the lowest is the root. `oct`, `dir`, `vel`, `nln` apply; lane intervals do not.

**Transport running (N1):** At the track's step events. The routed read (`seq_stepRead()`) returns the live mailbox's note while the track has a live arp. The existing step machinery applies shuffle, micro-timing deferral, the `nln` window, and the step-reset rule.

**Transport stopped (N2):** A per-track Q8.8 step accumulator in the live engine's tick (`seq_processLiveArpTicks()`). Each master tick subtracts 256. At <= 0 the mailbox note fires and one step length is added.

**First note (Q3 (b)):** Plays on the next master tick after the press (<= one tick, about 5 ms at 120 BPM). Running: a step event inside the next half step plays nothing (no flam). Stopped: the next note comes one step later.

**Overlay singles (Q6):** A non-layer single on an arp track goes to `midiNoteMode_arpKeyOn()`. Flams and rolls unchanged.

### 9.3 P9 measurements

| Gate | Result |
|---|---|
| Flash | 730,180 / 753,664 B (+2,764 B against P8; headroom 23,484 B) |
| ITCM | 15,424 (unchanged) |
| RAM | 61 B SRAM1 (row L: masks 3 B, mailbox 35 B, clock 14 B, positions 7 B, armed 1 B, overlay 1 B) |
| Mixer | All 49 loops identical to P8; per-block slot loop one instruction shorter |
| TIM3 | 663 lines; 3 new calls to `seq_processLiveArpTicks()` |
| Host suite | 143 breaks caught. New: `gen_arp_break_chord`, `gen_engine_break_guard`, `seq_rollclass_break_livearp` |
| MIDI suite | PASS; 4 breaks caught (new: `notemode_break_arp`) |
| New laws | NM-ARP1..8 (note mode); GA-15..18 (gen_arp); GR-8 (gen_engine); LA-1..7 (seq_rollclass) |

### 9.4 Known limits

- **L1:** A shuffle-deferred live arp note whose hold ends before the fire re-reads the Pattern.
- **L2:** A Pattern note deferred before a hold began, firing after, counts as an arp note.
- **L3:** Echo marks on a passing arp track (V8 skips only routed tracks).
- **L4:** Position wrap at 256 notes.
- **L5:** A chord falling to one passing key goes silent.
- **L6:** Overlay MIDI keys are monophonic (unchanged overlay rule).
- **L7:** An arp Tetrakt plays single triggers, not layers.

### 9.5 Implementation decisions

- **I-1:** Live arp state separate from `seq_liveMode[]` (overlay gesture end kills `seq_liveStop()`).
- **I-2:** Fire counted in `seq_firePlainStep()`, not at step event (shuffle-deferred notes counted when they sound).
- **I-5:** First note fires from the live tick, not from the foreground (one fire path; `seq_lenStart()` is TIM3-static).
- **I-8:** Paraphonic revalidation treats an arp track as not paraphonic.

---

## 10. Phase P9 Follow-ups F1-F3

**Date:** 2026-11-30. **Notes:** `S106_P9_IMPLEMENTATION.md` section 9.

### 10.1 F1 -- Velocity per retrigger

Every `vel` pattern now steps once per arp note, scaled from the input velocity as maximum.
- **Live arp:** k = the position p (notes since hold began). `h-l` alternates even with one interval (N = 1).
- **Pattern arp:** k = note's order in the loop. Consecutive plain steps alternate.
- **Ramps** (`rup`, `rdn`, `pk`, odd notes of `zig`/`zag`): run over a fixed 8-retrigger cycle (Q12).
- **Removed:** P8's rule that a one-note window plays v.

### 10.2 F2 -- Octaves 0 to +7

`oct` n plays the interval set in each octave 0 ... +n above the played note. A negative interval stays below its own octave's root. `oct` steps under Morph (Q13).

### 10.3 F3 -- Off in the middle

On each interval, raw 63 is `off`, 0..62 are -63..-1, 64..127 are 0..+63. Turning down from `off` reaches -1, and up reaches 0. The root shows `  0` (Q14). Morph steps intervals in semitones, so -2 to +2 passes through 0 and never through `off`. New field flag `GEN_FIELD_OFF_MID` (0x08).

> **Migration note:** Stored interval bytes changed meaning. An interval stored as `off` (raw 0) now reads -63. Fix: re-choose `arp` on each existing arp track.

### 10.4 F1-F3 measurements

| Gate | Result |
|---|---|
| Flash | 730,732 / 753,664 B (+552 B against P9; headroom 22,932 B) |
| RAM | +4 B `.bss` (layout padding) |
| Host suite | 146 breaks caught (+3: `gen_arp_break_vel`, `gen_arp_break_oct`, `gen_engine_break_offmid`) |
| New laws | GA-19, GA-20, GE-16 |

---

## 11. Phase P9 Step Multiple

**Date:** 2026-12-01. **Plan:** `S106_P9_REVISIONS.md` section 10. **Notes:** `S106_P9_IMPLEMENTATION.md` section 10.

### 11.1 The parameter

`mul` / `StepMult` on the Generator page's sub-page 1 next to `ato`. Seven values in length order: `  1` (1 step, default), ` 2t` (1 1/3), ` 1d` (1 1/2), `  2`, ` 4t` (2 2/3), `  3`, ` 3d` (4 1/2). Not automatable (not a lane). A type change resets it to 1.

### 11.2 Mechanism

**Type byte layout:** bits 0..2 = id (8 types; two exist: `off` and `arp`), bits 3..6 = aux field, bit 7 = `ato`. `GEN_TYPE_MASK` changed from 0x7F to 0x07.

**Live arp, transport running:** Each step event decides once whether a repeat falls in that step, and where. A repeat inside a step plays with micro-timing (tim 34, 50 or 67%) through the existing deferral. Shuffle still applies on odd steps. The phase accumulates in `seq_liveArpPhase[]`.

**Live arp, transport stopped:** The free clock waits M steps between notes.

**Transport start during a hold:** The stopped rhythm continues. The first running note falls where the stopped clock was due, rounded up to the next sixth of a step.

**Pattern arp:** A `sus`...`rel` window repeats every M steps. Each note sits on step floor(k * M), with its position stored in two spare bits of the condition slot (`GEN_SLOT_COND_POS`).

**Stored formats:** Existing arp tracks read Step Multiple 1 (the new bits are 0 in every stored type byte). No AutoSave format, `sceneset` key or target-ID change.

### 11.3 Step Multiple measurements (final S106 build)

| Gate | Result |
|---|---|
| Flash | **731,780 / 753,664 B** (headroom **21,884 B**; +1,048 B against F1-F3) |
| ITCM | 15,424 (unchanged throughout S106) |
| RAM | +35 B new statics (`seq_liveArpMul6/Phase/Tim` 7 each, `Rem` 14 -> 28 B). `.bss` +40 B |
| `elf_p4_check` | 84/84 exact; mixer 37/0/0 |
| `elf_s099_check` | 16/16 exact |
| TIM3 | 664 lines; call set unchanged from P9 |
| Render | Identical to P8 baseline (1,539 lines each) |
| Host suite | **149 breaks caught** (146 + 3 new: `gen_arp_break_pos`, `gen_engine_break_aux`, `seq_rollclass_break_phase`) |
| MIDI suite | PASS; 4 breaks caught |
| New laws | GA-21, GA-22, GE-17, GR-9, LA-8..12, NM-ARP9 |

---

## 12. Flash History Through S106

| Point | Flash (B) | Headroom (B) | Delta |
|---|---|---|---|
| Baseline (B-1, `68694bb9` opening) | 710,780 | 42,884 | -- |
| After P4 | 715,276 | 38,388 | +4,496 |
| After P4-6 (F1/F3 fixes) | 716,640 | 37,024 | +5,860 |
| After G1 + G2 (crash fix, `c22a5607`) | 716,328 | 37,336 | +5,548 |
| After P7 (pre-implementation) | 718,944 | 34,720 | +8,164 |
| After P8 (the arp) | 727,416 | 26,248 | +16,636 |
| After P9 (live arp) | 730,180 | 23,484 | +19,400 |
| After P9 F1-F3 (velocity/octaves/off) | 730,732 | 22,932 | +19,952 |
| After Step Multiple (final) | **731,780** | **21,884** | **+21,000** |

---

## 13. RAM Summary

### 13.1 Generator store and engine (SRAM1 `.bss`)

| Symbol | Bytes | Owner |
|---|---|---|
| `gen_trig[7][16]` | 112 | `GeneratorEngine.c` |
| `gen_spec[7][128][4]` | 3,584 | `GeneratorEngine.c` |
| Engine state (masks, built type/len, lane overlays, dirty mask) | ~104 | `GeneratorEngine.c` |
| **Subtotal** | **~3,800** | |

### 13.2 Scene data (SRAM1 `.bss`)

| Symbol | Bytes | Owner |
|---|---|---|
| `scene_gen_settings_t` in 17 `scene_t` | 1,309 | `SceneData.c` |
| Stage cache growth (2,048 -> 2,122 B) | 74 | `filesystem.c` |
| **Subtotal** | **1,383** | |

### 13.3 Live arp (SRAM1 `.bss`)

| Symbol | Bytes | Owner |
|---|---|---|
| Masks, mailbox, clock, positions, armed, overlay | 61 | `sequencer.c` |
| Step Multiple (Mul6, Phase, Tim, Rem 32-bit) | 35 | `sequencer.c` |
| **Subtotal** | **96** | |

### 13.4 P4 sustain/key hold

| Symbol | Bytes | Owner |
|---|---|---|
| `seq_susHoldMask` | 1 | `sequencer.c` |
| `seq_keyOwnMask` | 1 | `sequencer.c` |
| `midiNoteMode_held[7]` | 7 | `MidiNoteModes.c` |
| `midiNoteMode_arpPos[7]` + `arpArmed` | 8 | `MidiNoteModes.c` |
| Region growth (+1 B x 17) | 17 | `PatternData.c` |
| **Subtotal** | **34** | |

### 13.5 Other

| Change | Bytes |
|---|---|
| `seq_scene_automation_dirty` 32 -> 64 bit | +4 |
| Audio-out step override removed (SD2) | -12 |
| Menu (browse candidate, edit flag) | 2 |
| DEV fault capture (backup SRAM, not SRAM1) | 0 |

**Total SRAM1 `.bss` growth:** approximately +5,300 B (approved ~5,340 B).

---

## 14. Key Architectural Decisions

| Decision | Source | Rationale |
|---|---|---|
| Sustain implemented first (P4) as a standalone feature before the generator | P3 | Delivers value independently; the arp's gate depends on it |
| Tables not code per type (C2) | P7 | Adding a generator type adds data: a registry row, a field table, flag bits, and one `build()` |
| Inert until registered (C3) | P7 | With no firmware type registered, the routed read and hooks are present but no behaviour changes |
| Lane targets as real const rows with NULL names (SD1) | P7 | Avoids a synthesised scratch shared between three contexts (main loop, render, TIM3); NULL names exclude lanes from MIDI Learn with no new code |
| Generator cells read Scene directly (SD10) | P7 | Avoids a mirror that needs refresh at every track/Scene/type/Morph-view change |
| Live arp state separate from overlay engine (I-1) | P9 | `seq_liveStop()` at overlay gesture end would kill the arp |
| Next-note mailbox, not full sequence, in TIM3 (W2) | P9 | TIM3 fires what is in the mailbox; it never computes a sequence |
| Step Multiple stored in aux field of type byte (bits 3..6) | P9 SM | Avoids adding a Scene byte; existing zeros read as `mul = 1` |

---

## 15. Files Changed (Firmware)

| File | Key changes |
|---|---|
| `Core/Bank/Scene/Pattern/GeneratorArp.c` | **New.** Arp registry row, field table, build, sequence builder, live note source, step multiple |
| `Core/Bank/Scene/Pattern/GeneratorEngine.c/.h` | Type-agnostic engine: store, rebuild, routed read, budgeted build, field descriptors, Morph, aux, live note type |
| `Core/Bank/Scene/SceneData.c/.h` | `scene_gen_settings_t` (77 B per Scene), setter, RE5 notification |
| `Core/Bank/Scene/SceneModTargets.c/.h` | 35 `GEN_LANE` targets (layout B), lane decode/format/retarget |
| `Core/Bank/Scene/AutoSave/Autosave.c/.h` | v4 format with generator Scene cells |
| `Core/Bank/Scene/storageTypes.c` | `sceneset` gen arrays |
| `Core/Bank/Scene/Preset/ParameterArray.h` | `PAR_GEN_TYPE` through `PAR_GEN_AUX` |
| `Core/Bank/Scene/Pattern/PatternData.c/.h` | Sustain mode storage (PAT4 byte 6), shared header reader |
| `Core/Sequencer/sequencer.c/.h` | Routed read, live arp clock/mailbox/API, roll classes, sustain hold, key ownership, release windows, step multiple decision |
| `Core/MIDI/MidiNoteModes.c/.h` | `MNM_ARP`, held-key set, arp publish, held count, note-off age |
| `Core/MIDI/MidiNotes.c` | Note-off age |
| `Core/Hardware/frontPanel/buttonHandler.c` | Generator mode entry, overlay arp singles, sustain-mode overlay fixes (F3) |
| `Core/Menu/menu.c/.h` | Generator page, gen browse, field cells, aux cell, SEQ output row, track-settings third screen, sustain cell, held-step editing, cursor visibility |
| `Core/Menu/menuPages.h` | Generator static page block (2 sub-pages) |
| `Core/Menu/MenuText.h` | `rlt` value names, `DTYPE_TAG_GEN_*` tags |
| `Core/Menu/MenuLabels.c` | `rlt`/`len` labels |
| `Core/DSP/Instruments/InstrumentManager.c` | G1 (modulation target type guard), G2 (descriptor range guard) |
| `Core/Menu/CopyClear/copyOps.c` | Lane retarget for track copy |
| `Core/Menu/CopyClear/copyClearService.c` | Sustain copy/clear |
| `Core/Bank/Scene/presetManager.c` | Sustain identity and mirror |
| `filesystem.c` | Stage cache growth, `sceneset` gen keys, `patternApplyTrackHeader()` |

---

## 16. Host Tests Created

### 16.1 DSP test modules (`tools/dsp_test/`)

| Module | Laws | Breaks |
|---|---|---|
| `gen_arp` | GA-1..GA-22 | `gen_arp_break` (exclusive rel), `gen_arp_break_chord` (unsorted), `gen_arp_break_vel` (window-index velocity), `gen_arp_break_oct` (octave from i%nOfs), `gen_arp_break_pos` (position code 0) |
| `gen_engine` | GE-1..GE-17, GR-1..GR-9 | `gen_engine_break` (pass flag), `gen_engine_break_guard` (live arp guard ignored), `gen_engine_break_offmid` (negatives one off), `gen_engine_break_ato` (ato), `gen_engine_break_aux` (aux keeps only ato) |
| `menu_genfield` | MG-1..MG-12 | (P7 breaks) |
| `scene_targets` | ST-1..ST-8 | (P7 breaks) |
| `seq_rollclass` | RC, KH-1..6, LA-1..LA-12 | `seq_rollclass_break_own` (ownership), `seq_rollclass_break_livearp` (step fraction), `seq_rollclass_break_phase` (no phase advance) |
| `im_trigger` | (P4) | 1 break |
| `pat4_trackhdr` | (P4) | 1 break |
| `liverec_hold` | (P4) | 1 break |
| `vc_strip` | (P4) | 1 break |
| `colloid` | CO-LEG, CO-HOLD (P4) | -- |

### 16.2 MIDI test (`tools/midi_test/`)

| Laws | Breaks |
|---|---|
| NM-ARP1..NM-ARP9 | `notemode_break_arp` (arp key also triggers) |
| (existing) `notemode_break_hold`, `notemode_break_count`, `notemap_break_omni` | -- |

### 16.3 Totals

- **149 host break lines caught** (final suite run).
- **4 MIDI breaks caught.**
- Known host failures: `voice_control` 14 and `alkaline` AL-OD0 (golden file, unchanged).

---

## 17. Defects Found and Fixed

| # | Defect | Found | Fixed | Phase |
|---|---|---|---|---|
| F-B1..F-B5 | Five behaviour defects in run 1 | P1 | Discarded with run 1 | P1x |
| F1 | Key hold's key-up cuts the note that replaced it | P5 review | P4-6 | P5 |
| F2 | CO-PWG nondeterministic on the host | P5 review | P7-0 (test-only) | P7 |
| F3 | MIDI overlay single/flam in sustain mode never released | P5 review (while tracing F1) | P4-6 | P5 |
| Crash | Scene-change freeze: Morph worker cross-type descriptor write | P5 investigation | G1 + G2 in `InstrumentManager.c` | P5 |
| F1 (mask) | 32-bit `seq_scene_automation_dirty` could not address indices 32+ | P1 design | P7-2 (64-bit with R12 guard and race closed) | P7 |
| A4 | Generator-page cursor on hidden cell after track change | P8 assessment | P9 (`menu_genKeepCursorVisible()`) | P9 |

---

## 18. Commits

| Hash | Message |
|---|---|
| `68694bb9` | S106 P4 pre-implementation |
| `c22a5607` | S106 P5, check sustain/legato/release special values, fix crash on some buffer-exchange scene switches |
| `272b0384` | S106 P7 pre-implementation |
| `8b4418f1` | S106 P8 pre implement |
| `29ec25ec` | S106 P8 post implementation, check ok, untested |

The working tree contains uncommitted P9 (live arp), F1-F3 (velocity/octaves/off-in-the-middle), and Step Multiple changes.

---

## 19. Open Items

### 19.1 Device tests outstanding

- P4 hardware test items 1-26 (sustain/legato/release, key hold, overlay fixes).
- P9 device test (live arp: running, stopped, overlays, chords, pass).
- P9 F1-F3 device test (velocity per retrigger, octaves 0..+7, off-in-the-middle).
- Step Multiple device test (all seven values, running/stopped, pattern arp, recording).
- Build budget: decode `'p'` n=26..28 from a device run, set `GEN_BUILD_BUDGET_US`.

### 19.2 Specification documents to update

Every phase lists statements made out of date. The combined list:
- `MEMORY.md`: flash figure, ITCM note, TIM3 order, descriptor-write binding rule, failed-approaches notes (SRAM2 vs backup SRAM), open/closed items.
- `MENU_UI_SPEC.md`: the Generator page, `rlt` values, third track-settings screen, sustain cell, VOICE cycle, markers, field values, `mul`.
- `MIDI_SPEC.md`: `MNM_ARP`, held count, note-off age, overlay singles on arp tracks.
- `PERFORMANCE_RECORD_SPEC.md`: R1-R5 recording, release placement, hold source, key hold and stop, SD2/SD4/SD7, overlay sustain.
- `PATTERN_DYNAMIC_STACK.md`: roll classes, `seq_relStart()`, `seq_susHoldMask`, the live arp clock, the routed read's live branch, step multiple decision, `seq_liveArp*`.
- `COLLOID_MODULE_REFERENCE.md`: `COL_TRIG_FIRST`/`LEGATO`, `Colloid_isSounding()`, SD3.
- `MODULE_INTERCHANGE_SPEC.md`: `SEQ_TRIG_*` (all bits), `voiceControl_stripHold()`, `midiNoteMode_noteOff()` age, `liveRec_trigger_t.keyFlags`, `gen_arpLiveNote()`, G1/G2.
- `INSTRUMENTS_DSP_REFERENCE.md`: G1/G2 and refused Morph writes.
- `FILESYSTEM_SPEC.md` / `STORAGE_SRAM_MANIFEST.md`: PAT4 byte 6, track header, RAM rows, AutoSave v4, stage cache.
- `DEV_MODES.md`: the DEV fault capture (E3).

### 19.3 Deferred features

- **Commit (`cmt`):** reserved on sub-page 1 cell 2 (AQ8). Later phase.
- **Live MIDI arp improvements (Q-B10, Q-B11):** priced for a later phase.
- **`nln` = `tie` (legato arp notes):** later.
- **Render cap as a production rule (E4):** decided separately.
- **Katran G-CPU4 saving (E7):** price at the next session's step 0.

---

## 20. Final Build State

```
Flash:    731,780 / 753,664 B  (headroom 21,884 B)
ITCM:     15,424 / 16,384 B   (headroom 960 B)
text:    731,320 B
data:        460 B
bss:     428,040 B
Image:   build/LXRV2_lxr02.img  (731,796 B file, 731,780 B payload)
SHA-256: 55731f22f4cc00a91a7c2ccd9c9a42e67f9c267fc5f9094cf5316d9e8be4b76e

Host breaks caught:  149
MIDI breaks caught:    4
Loop gates:          84/84 exact, mixer 37/0/0, 16/16 exact
Known failures:      voice_control 14, alkaline AL-OD0 (golden file)
```
