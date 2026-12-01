# Session 104 — Tune-ups

```
DATE: 2026-11-25/26
SESSION GOAL: Eight independent feature additions and fixes across the sequencer, MIDI, menu, file system, and DSP layers
COMPLETED: All eight steps implemented, independently assessed, assessment fixes applied, LFO cost reduction applied
VERIFIED ON HARDWARE: No — all device checks outstanding

CHANGES THIS SESSION:
- Core/Sequencer/sequencer.c/h: step condition table renumbering (42 entries), `!1-` dispatch, repeat counter wrap fix (`seq_repeatCountNext()`), centi-BPM tempo (`seq_tempoCenti`/`seq_tempoNudge`/`seq_tempoEff`), float `seq_calcDeltaT()`, `seq_getMasterPosition()`/`seq_jumpMasterTicks()`, track-7 decay drain routing (T7 locks consumed before R12), restore mask (`t6Keep`), `seq_setTempoCenti()`/`seq_setTempoNudge()`/`seq_getBpm()`/`seq_setBpm()`
- Core/Hardware/frontPanel/buttonHandler.c: VOICE track-button preview fix, DJ mode state machine (SHIFT+PLAY+PERF entry, MODE close, COPY tap, BAR nudge ramp, BAR LED suppression), A-4/A-5 fixes
- Core/Menu/menu.c/h: Load/Save pot 1 through encoder path (10 helpers deleted), condition clamp 41, Global `omn` row, `scr` to row 2 col 3, BPM/FINE parse, DJ painter/pot/encoder/close hooks, VOICE7 Tetrakt decay cells (`MENU_KIT_SETTING_T7_LAYER_A..D`), `menu_kitSettingT7Layer()`, Kit cell display/commit/clear-target/held-step/marker for T7 layers, `menu_djIsOpen()` page guard
- Core/Menu/menuPages.h: Global page layout update
- Core/Menu/MenuText.h: 42 condition names, 16 LFO wave names
- Core/MIDI/MidiIn.c/h: Omni channel config (`midiIn_setOmniChannel()`/`omniChannel()`/`omniTrack()`), selected-track routing
- Core/MIDI/MidiNotes.c/h (now MidiNoteModes.c/h): 128-bit held-note bitmap, `midiNotes_omniMap()`/`midiNotes_omniReleaseAll()`, resolve path with one-track map
- Core/MIDI/MidiControl.c: Omni slot/target routing, timing target on selected track, `onG` false on O
- Core/MIDI/MidiProgram.c: PC on O assigns selected track only, CC0 not consumed on O
- Core/DSP/Instruments/lfo.c/h: one-shot waves 8–15, PRE/RUN/DONE state machine, single-switch dispatch (§14), `lfo_retriggerPhase()`, `lfo_osWrap()` reduced, `LFO_WAVE_COUNT` 16
- Core/DSP/Instruments/InstrumentManager.c/h: track-7 decay step overrides (4-bit mask + value[4]), `instrumentManager_setSlot6Track7StepDecayOverride(layer, value)`, clear/clearLayer, `track7DecayIndex()`/`track7DecayLayerOf()`/`track7DecayLayer()`/`track7DecayLocalMask()`, `track7LayerDecays()`, Tetrakt trigger with `altDecay`, `instrumentManager_waveDomainMax()` Tetrakt looped range
- Core/DSP/Instruments/Tetrakt/TetraktVoice.c/h: `TktLayer` pflags (pending/alt/form bits), `decayAlt`/`pendDecayAlt`, T6-pre-empts-T7 pending window, START latch decay/loop transfer, decay source select, looped sample bind (`loopStartPh`/`loopEndPh`), seam prediction (`seamPh`), `tkt_seamClaims()` out-of-line with `!anyStart` guard, six post-loop instances (Store/Add × Plain/A/B), form-parameterised `tkt_layerPost()`, trigger-side s/l split (`TKT_PF_PEND_SLP`)
- Core/DSP/Instruments/Tetrakt/TetraktParameters.h/c: `TETRAKT_PARAM_DECAY_A_INDEX` with static assert
- Core/Bank/Scene/SceneData.c/h: `slot6_track7_decay[4]`/`slot6_track7_morph_decay[4]`, layered getters/setters, `scene_seedTrack7Decays()`/`scene_seedResidentTrack7Decays()`, `SCENE_TRACK7_DECAY_LAYERS`
- Core/Bank/Scene/Preset/presetManager.c: `preset_setSlot6Track7Decay(scene, layer, image, value, record)`, Instrument Load slot 6 seeding
- Core/Bank/Scene/Preset/ParameterArray.h: `PAR_BPM_FINE`, `PAR_MIDI_CHAN_OMNI`
- Core/Bank/Scene/Pattern/GeneratorArp.c: condition renumbering
- Core/Bank/Scene/Pattern/GeneratorEngine.c/h: condition renumbering
- Core/Hardware/SD/filesystem.c: settings keys `bpm_fine`/`midi_chan_omni`, `lines=28`, Kit writer eight track-7 decay lines (2..9), slot block at line 11, Morph-save interpolation for all four layers
- Core/Hardware/SD/storageTypes.c/h: `storage_kitsetTrack7Keys[]` table (8 keys), `storage_kitsetTrack7Key()`/`storage_kitsetTrack7KeyName()`, `storage_kitset_t.seen_t7_mask`, key buffer 24→40 chars
- Core/Sequencer/LiveRecord.c: `liveRec_targetValue7()` Tetrakt layer value
- Core/Menu/CopyClear/copyOps.c: four-layer track-7 copy
- Core/Menu/CopyClear/clearOps.c: four-layer track-7 clear
- Autosave.c/h: live bytes 2→8 (4 layers × 2 images)
- tools/dsp_test/: new host tests (seq_conditions, seq_tempo, omni_map, lfo one-shot laws, TK-T7, TK-LOOP, SQ-T7, SQ-T7R), new breaks, `tetrakt_cpu.py` callee-cost table and two-line gate, `elf_blockpath.py` baseline regex fix

KNOWN ISSUES INTRODUCED:
- Tetrakt CPU margin 0.1 instructions/sample (389.9/390 gate) — any later Tetrakt change must pay for itself
- Colloid CO-PWG flaked once in full-run ordering (pre-existing, not attributed to S104)
- Device checks for all eight steps are outstanding

KNOWN ISSUES RESOLVED:
- M1 (Load/Save pot 1 crossed voices) resolved by L-1..L-4
- Repeat counter uint8_t wrap 255→0 (1:- replayed after 256 passes; X:Y hit twice at the wrap)
- Kit file track-7 key silent truncation (key buffer 24 chars, keys 31–37 chars)
- VOICE7 held-step edits skipped Kit-setting cells (Tetrakt T7 cells had no target)
- T7 hit restored T6's decay locks (the restore now masks the four decay locals)
- tetrakt_cpu.py --baseline regex never matched decimal loops (pre-existing)

NEXT SESSION RECOMMENDED GOAL: Device checks for all eight S104 steps (§9.3), including Kit file round trip, loop seams, and DJ mode

BLOCKERS: Device hardware needed for all S104 device checks

CRITICAL REMINDERS FOR NEXT SESSION:
- Tetrakt margin is 0.1 — candidates for headroom: fold IDLE into seamPh (est. −0.3), cache effective decay at START (est. −0.3)
- No migration for condition renumbering — stored conditions 21..40 now read as one place earlier
- No migration for LFO wave renumbering — waves 8+ from the initial 18-wave build read as the 16-wave list
- The seven pre-existing -Wunused-function warnings in filesystem.c are from the retired #if 0 Bank-tree quarantine block
```

---

## Session goal

Eight independent "tune-up" features requested by the user, each in its own implementation step:

1. Step condition `!1-` (every pass except the first) and the repeat counter wrap fix
2. Track-button preview preserves the selected parameter cursor
3. Load/Save pot 1 limited to the page's own types (resolves open item M1)
4. MIDI Omni channel (selected track, held-note latch)
5. DJ mode on the PERFORMANCE page (centi-BPM, tap tempo, nudge, bar/step jump)
6. Tetrakt four separate track-7 decays with per-track automation routing
7. Tetrakt looped samples with seam handling
8. One-shot LFO waves with start delay

An independent assessment (§12) and two rounds of fixes (§13 assessment fixes, §14 LFO cost reduction) followed the eight steps.

---

## 1. Step conditions `!1-` and repeat counter wrap (C-1..C-12)

### What existed

The condition table had 41 entries (0..40) in `MenuText.h:525`. `1:-` (index 20) passed when `repeatCount == 0`. The repeat counter was a per-track `uint8_t` incremented at each pattern wrap and reset at transport start, Scene change, and per-track Scene change.

**Existing defect:** the counter wrapped 255→0, causing `1:-` to replay after 256 passes and `1:3` to hit twice at the wrap boundary.

### What changed

**New table, 42 entries.** `!1-` inserted at index 21 (passes when `repeatCount != 0`). Indices 21..40 shifted to 22..41. No migration — a stored 21 now reads as `!1-` instead of `fil`.

**Wrap fix.** New `seq_repeatCountNext()` helper wraps 255→4 instead of 255→0, preserving all X:Y modulo sequences (the highest modulus is 4:4 at index 19) while preventing `1:-` from replaying. Five wrap sites (fwd, rev, pip×2, rnd) call it.

**Renumbered constants.** The condition dispatch (`seq_conditionEval()`), self-probe, predictor (`seq_rampConditionPredict()`), and menu clamp all updated: bounds 41; repeat 11..21; fill 22/23; loop 24/25; last 26/27; mute 28..41.

**Host tests.** `tools/dsp_test/modules/seq_conditions.c`: laws SC-1ST (first-pass only), SC-XY (modulo), SC-WRAP (counter wrap at 255), SC-MAP (table mapping), SC-PRED (predictor). Break: plain `c + 1` instead of `seq_repeatCountNext()` — caught.

### Files touched

`sequencer.c/h`, `MenuText.h`, `menu.c`, `GeneratorArp.c`, `GeneratorEngine.c/h`.

---

## 2. Track-button preview (P-1)

### What changed

On a VOICE page, re-pressing the already-selected track button no longer calls `menu_switchPage()`. The preview voice still triggers, but the parameter cursor is preserved. Implemented in `buttonHandler.c`'s VOICE branch: `!(shouldPreviewVoice && menu_activePage == voiceNr)` gates the `menu_switchPage()` call.

### Files touched

`buttonHandler.c`.

---

## 3. Load/Save pot 1 (L-1..L-4)

### What changed

Pot 1 on Load/Save now calls `menu_handleLoadSaveMenu(delta, 0u)` — the same type-step logic the main encoder uses. The busy-lock block above still drops a pot-1 turn while storage is busy.

Ten pot-only helpers deleted: `menu_loadSaveRestoredTypeIndex()`, `menu_instrumentLoadOptionCountForVoice()`, `menu_instrumentLoadOptionAt()`, `menu_instrumentLoadCurrentOptionForVoice()`, `menu_instrumentLoadOptionTotal()`, `menu_loadSaveLogicalPosition()`, `menu_loadSaveLogicalCount()`, `menu_loadSaveSetInstrumentVoiceLed()`, `menu_loadSaveEnterInstrumentLoad()`, `menu_loadSaveEnterInstrumentSave()`. Also `menu_loadSaveEnterTop()` (no caller left after the logical-position helper was removed — deviation from the schedule, confirmed by `-Wall`).

Resolves MEMORY.md open item **M1**.

### Files touched

`menu.c`.

---

## 4. MIDI Omni channel (O-1..O-15)

### What changed

**Parameter and UI.** `PAR_MIDI_CHAN_OMNI` appended to `ParameterArray.h`. `DTYPE_1B16`, labels `omn` / `Omni Ch`. Global row 0 becomes `bpm syn qnt ch omn txf rxf mrt`; `scr` moves to row 2 column 3. Parse case calls `midiIn_setOmniChannel()`.

**Settings persistence.** `filesystem.c`: key `midi_chan_omni` at line 27, `lines=28`. Default 0 (off). Sanitize: >16→0. The recovery check compares declared line count against the file's own, so a pre-S104 `lines=26` still validates.

**MIDI routing.** `MidiIn.c/h`: `omni` in the config struct; `midiIn_setOmniChannel()`/`omniChannel()`/`omniTrack()`. The Omni track is the currently selected track.

**Note handling.** `MidiNotes.c/h` (now `MidiNoteModes.c/h`): a 128-bit held-note bitmap (`midiNotes_omniMap`) latches unresolved notes. On track change, `midiNotes_omniReleaseAll()` sends note-offs for all latched notes. The resolve path uses the one-track map and updates it only on a resolved note. Omni wins over G.

**CC/NRPN/PC.** `MidiControl.c`: slots/targets ask `midiIn_omniTrack()` first; timing targets compare with the selected track; `onG` is false on O. `MidiProgram.c`: PC on O assigns only that track; CC0 on O not consumed.

**Ordering deviation.** O-8 writes `bpm_fine`, which needs `PAR_BPM_FINE`, so D-1/D-2 were applied during this step rather than step 5.

**Host tests.** `tools/midi_test/omni_map.c`: law NM-OMNI (unassigned/rooted/wide, G == O). Break: `map->global = 0u` removed — caught.

### RAM

+18 B SRAM1 (the 128-bit bitmap and config bytes).

### Files touched

`MidiIn.c/h`, `MidiNotes.c/h` (renamed `MidiNoteModes.c/h`), `MidiControl.c`, `MidiProgram.c`, `ParameterArray.h`, `menuPages.h`, `menu.c/h`, `filesystem.c`.

---

## 5. DJ mode (D-1..D-27)

### What changed

**Tempo resolution.** Sequencer tempo widened to 1/100 BPM: `seq_tempoCenti` (uint16_t, 100×BPM), `seq_tempoNudge` (float, ±5 % relative), `seq_tempoEff` (the product). `seq_calcDeltaT()` is float on the effective tempo. `seq_setTempoCenti()`/`seq_setTempoNudge()`/`seq_getBpm()` (rounded base)/`seq_setBpm()` (×100, clamped 655). `seq_trackStepSamples()` uses the ×100 form (AL-T unchanged).

**Master position.** `seq_getMasterPosition()` and `seq_jumpMasterTicks()` under PRIMASK (7 tracks, anchors, realign). Master-tick accounting for bar/step jumps.

**Menu.** `menu_djOpen()`/`djClose()`/`djIsOpen()`/`djSetTempoCenti()`/`djKnob()`. The DJ painter uses a diff-paint hook and 25 ms position repaint. Page-switch closes DJ. Pot intercept, encoder inert. BPM/FINE parse case in settings.

**Buttons.** DJ state machine in `buttonHandler.c`: SHIFT+PLAY+PERF entry, any MODE closes. COPY tap tempo (median-of-three). BAR nudge ramp (±5 %, ramp up while held, ramp down on release). BAR LED suppression in DJ. `math.h` added for `fabsf`.

**Settings.** `settings.cfg` gains `bpm_fine` (line 26) and `midi_chan_omni` (line 27, applied in step 4), `lines=28`.

**Assessment fixes.** A-4: `menu_djIsOpen()` returns `menu_djActive && menu_activePage == PERFORMANCE_PAGE` (prevents DJ mode from activating behind a busy Load/Save exit). A-5: `buttonHandler_djNudgeService()` treats held as `bh_djBar & 0x03u && menu_djIsOpen()` (prevents nudge ramp after DJ exit).

**Host tests.** `seq_tempo` (TP-PERIOD, TP-NUDGE, TP-ROUND); `seq_steplen` updated to `seq_tempoEff`. Breaks caught.

### RAM

+28 B SRAM1.

### Files touched

`sequencer.c/h`, `menu.c/h`, `buttonHandler.c`, `ParameterArray.h`, `menuPages.h`, `filesystem.c`.

---

## 6. One-shot LFO waves (F-1..F-10; §14)

### What changed (initial, F-1..F-10)

Nine one-shot shapes (`os_sin`, `os_tri`, `os_saw`, `os_rec`, `os_rsw`, `os_rmp`, `os_noi`, `os_sq1`, `os_rn1`) plus `xtr` (10 new waves). `LFO_WAVE_COUNT` 18. PRE/RUN/DONE state machine in `lfo.h` (`osState` in padding). Start delay via phase offset: a one-shot stays in PRE until the phase wraps past the offset. `lfo_retriggerPhase()` for voice and Scene retriggers.

### What changed (§14, cost reduction)

User decision: `xtr`/`xt1` dropped after the assessment found the initial +23 a control cost unacceptable and the restructure to a single dispatch did not reduce it. The root cause was the state-step cost, not `xtr`. Final form:

- **Single-switch dispatch** keyed on `2 × waveform + osState + wrap`. `osState` stored pre-scaled (RUN 0, PRE 32, DONE 64). The key costs `ldrb`, `ldrb`, `adc`.
- Every looping wave falls through to its single case in all (state, wrap) keys.
- Each one-shot has PRE (returns start value), RUN (reads its looping twin), DONE (returns end value) cases. No case tests the wrap flag plus does a shape or draw.
- `lfo_shapeAt()` and `lfo_calcOneShot()` removed. `LFO_WRAP_MASK` table removed.
- `rn1` draws on its first RUN control, not at retrigger.
- Synced step taken straight from `phaseInc` (no float round trip).
- `LFO_WAVE_COUNT` 16, one-shots are 8..15.

### Measurements

| Path | Base (pre-S104) | §13 | §14 (final) |
|---|---|---|---|
| `lfo_dispatchNextValue` (control) | 56 | 79 | **55** |
| Stepped block (hand count) | 34 | — | **30** |

Net: −1 on the control, −4 on the stepped block. ≈ −0.25 a sample system-wide.

### Behaviour changes (§14)

- A one-shot with start delay starts its shape one control after the wrap (≤ 1.45 ms)
- `rn1` draws on its first running control, not at retrigger
- `si1` holds exactly 0.5
- Synced LFO steps by exactly `phaseInc`

### Host tests

LF-OS1..5 (five one-shot laws). Waves 0..7 bit-identical to pre-S104 reference. `lfo_break2` retargeted; `lfo_break4` replaced (RUN wrap not entering DONE).

### RAM

0 B.

### Files touched

`lfo.c/h`, `MenuText.h`, `InstrumentManager.c`.

---

## 7. Tetrakt four track-7 decays (T-1..T-33)

### Design

On a Tetrakt in slot 6, tracks 6 and 7 each have their own view of the four layer decays. Track 6 owns the instrument descriptor rows (`tkt_decay_a..d`); track 7 owns Kit-level endpoints stored per layer in `kit_settings_t`. The user's rule: "the track selection is the decider."

Rules:
1. Track-7 automation of `dyA..dyD` routes to the Kit-owned track-7 decay values
2. Track-6 automation of the same rows writes the instrument descriptor (track-6's decays)
3. T6 pre-empts T7: in the one-block START window (0.73 ms), a track-6 trigger takes the layer
4. Layers only one track restarts keep that track's decay

### Data layer (T-1..T-10)

`kit_settings_t` grows from 2 B to 8 B: `uint8_t slot6_track7_decay[4]` and `slot6_track7_morph_decay[4]`. `SCENE_TRACK7_DECAY_LAYERS = 4`. Layered getters/setters: `scene_get/setSlot6Track7Decay(scene, layer)` and `...MorphDecay()`. Reset zeroes all four layers. AutoSave live bytes expand 2→8 (index = 2 × layer + image). The S098 field-list compare/copy works on the arrays whole. KitMrp seeds every layer's Morph endpoint. `preset_setSlot6Track7Decay(scene, layer, image, value, record)`.

### Storage (T-11..T-12)

**Key truncation fix.** The kitset parser's key buffer was `char key[24]`; the track-7 keys are 31–37 characters and were silently truncated, so they never loaded. Buffer widened to 40 B.

**Key table.** `storage_kitsetTrack7Keys[8]` shared between parser and writer. `storage_kitsetTrack7Key()` (parser lookup) and `storage_kitsetTrack7KeyName()` (writer). `storage_kitset_t.seen_t7_mask` records which keys the file carried.

**Seeding.** `scene_seedTrack7Decays(&kit, seen_mask)` at the three Kit commits (Kit Load, boot/Bank reader, Scene stage). Missing layers take slot 6's track-6 decay values. An Instrument Load into slot 6 seeds all four from the new instrument's own decays (`scene_seedResidentTrack7Decays()`).

**Kit writer.** Eight decay lines at indices 2..9 (bit = index − 2 = 2 × layer + image). The slot block starts at line 11 (was 5). Morph save interpolates at slot 6's voice Morph amount per layer.

### Runtime (T-18..T-27)

**Step overrides.** `slot6_track7_decay_step_active` is a 4-bit mask; `slot6_track7_decay_step_value[4]`. Set per layer, cleared per layer (Rule A: menu edit), cleared all (Scene-automation restore, Scene activation). +3 B SRAM1 (was 1+1, now 1+4).

**Helpers.** `instrumentManager_track7DecayIndex(type, layer, *index_out)`: the descriptor index of a type's track-6 decay for layer. `track7DecayLayerOf(type, local)`: inverse for Tetrakt (local 12..15 → 0..3). `track7DecayLayer(scene, id)`: layer from a voice target. `track7DecayLocalMask(scene)`: the four Tetrakt decay locals as a 64-bit slot mask.

**`instrumentManager_track7LayerDecays(out[4])`**: per layer, the step override if set, else (layer 0) the LFO override if active, else the Scene's retained Normal value.

**Trigger.** `Tetrakt_triggerVoice()` gains `const uint8_t *altDecay` (track 7's four decays, NULL for track 6). The T6-pre-empts-T7 pending window: a track-7 trigger leaves alone a layer whose `TKT_PF_PEND` is set without `TKT_PF_PEND_ALT`. `pendDecayAlt` stored; at the START latch, `decayAlt` and `TKT_PF_ALT` transfer from pending to playing. The decay read selects `decayAlt` when `PF_ALT` is set.

**Drain routing.** In `seq_drainPendingAutomationTo()`, before the R12 test: a track-7 entry whose target is one of slot 6's four Tetrakt decay rows sets that layer's step override and is consumed (no row write, no held mark, no ramp).

**Restore mask.** `seq_restoreAutomatedParameters()`: a track-7 trigger of a Tetrakt clears the four step overrides and masks the four decay locals out of the restore (`t6Keep`). Without this, a T7 hit snapped T6's decay locks back to base.

### Menu (T-28..T-31)

`menu_kit_setting_kind_t` gains `T7_LAYER_A..D`. On VOICE7, a Tetrakt's `tkt_decay_a..d` cells resolve to `MENU_CELL_KIT_SETTING` with the layer kind. Display reads `scene_getSlot6Track7(Morph)Decay()`. Commit writes through `preset_setSlot6Track7Decay()`. Clear target returns `instrumentParam_make(5, descriptor_index)` (the slot-6 row on track-7 steps). Held-step edits write the slot-6 descriptor on the held steps. Markers underline from track 7's lanes.

MIDI address: none (the cells have no NRPN; tracks 6 and 7 share slot 6).

### Live recording (T-32)

`liveRec_targetValue7()`: recording on track 7 of a Tetrakt decay row takes the layer's Kit-owned value.

### Copy/clear (T-15..T-16)

Instrument copy slot 6→6 copies all four layers. Normal→Morph copies all four. Clear copies Normal to Morph for all four.

### Host tests (T-33)

**TK-T7:** T7 trigger plays alt decay; T6+T7 on shared layers, T6 wins in both pop orders; T7 alone after START latch. Break: T6-wins `continue;` removed — caught.

**SQ-T7:** drain routing: T7 entry on local 13 → layer 1 override, row not written; T6 entry on local 13 → row written.

**SQ-T7R:** restore mask: T6 lock on local 12 stays held across a T7 trigger restore. Break: no `t6Keep` — caught.

### CPU

Tetrakt: 380.7 printed, 381.9 corrected (before K and assessment fixes). Gate 390 passes.

### RAM

+106 B SRAM1 (Kit settings +96 across 16 Scenes, overrides +3, seen mask +4, padding +3).

### Files touched

`SceneData.c/h`, `presetManager.c`, `Autosave.c/h`, `storageTypes.c/h`, `filesystem.c`, `InstrumentManager.c/h`, `TetraktVoice.c/h`, `TetraktParameters.h/c`, `sequencer.c`, `menu.c`, `LiveRecord.c`, `copyOps.c`, `clearOps.c`, `MidiControl.c`.

---

## 8. Tetrakt looped samples (K-1..K-12)

### Design

Tetrakt sample rows list one-shots (`s00..`) then the same samples looped (`l00..`), capped at 128 values. A seam block (where a looped layer's read can reach the last loop frame) reads exactly with an interpolation slot (form A), or falls back to an early wrap (form B). No-seam blocks run the unchanged one-shot loop.

### Data (K-1..K-4)

`TktLayer` gains `uint32_t loopStartPh, loopEndPh` (Q19.12 phase, cached at every bind from the catalogue entry). 8 B a layer, 32 B a voice. `tkt_bindLayer()` caches a looped (SLP) bind's loop points; a one-shot or a loop under two frames clears them (the "not looped" predicate).

Flags in `pflags`: `TKT_PF_FORM_SHIFT 3`, `TKT_PF_FORM_MASK 0x18`, `TKT_FORM_PLAIN 0`, `TKT_FORM_A 1`, `TKT_FORM_B 2`.

`TktLayer` size: 216 B (was 204; the track-7 bytes in T-25 took 204→212, loops take 212→216). `TetraktVoice` 1,128 B (inside 1,264 B slot reserve).

### Seam prediction (K-5)

In `Tetrakt_calcVoiceAsync()`, after controls: for every looped sounding layer, the block's last read is predicted from phase + 32 × phaseInc. If it reaches `loopEndPh − 4096`, the block holds the seam.

**Assessment fix A-1b:** the prediction only marks seam layers (`seamMask`) and gives them form B. The four claims move to the out-of-line `tkt_seamClaims()`, called only when `seamMask != 0 && !anyStart`. In a restart block a seam takes B.

**Assessment fix A-1c(2):** the seam threshold `loopEndPh − 4096 − 32 × phaseInc` is pre-computed in the control (`seamPh`) after the bind and the step (the only places either changes). The prediction is one compare per layer.

### Seam forms (K-6..K-8)

`tkt_layerPost()` gains a `form` parameter (compile-time constant per instance).

- **Form A (exact):** the read after `loop_end − 1` is `loop_start` (interpolation slot held). Phase wraps at `loopEndPh` by the loop length.
- **Form B (early wrap):** the pass reads `[loop_start, loop_end − 1]` and wraps at `loop_end − 1`. One frame shorter per seam block; inaudible on drum loops, 1 % sharp on a 100-frame cycle.
- **Plain:** the one-shot clamp at the sample end (unchanged).

Step clamped below wrap length (no division; loops shorter than one step alias).

Six instances: `tkt_layerPostStore`, `tkt_layerPostAdd`, `tkt_layerPostStoreSeamA`, `tkt_layerPostAddSeamA`, `tkt_layerPostStoreSeamB`, `tkt_layerPostAddSeamB`. The sync dispatch reads the form from pflags and calls the matching instance.

### Trigger-side split (A-1c(1))

The row value is split at the trigger (foreground, once): `pendSample` is the catalogue index and `TKT_PF_PEND_SLP` (pflags bit 5) says looped. The START latch copies `oscType`/`waveform` with no `sampleMemory_getNumSamples()` call.

### Domain and display (K-9..K-10)

`instrumentManager_waveDomainMax()` Tetrakt branch returns `min(2 × samples, 128) − 1`. Menu formats `sNN` for one-shots, `lNN` for loops.

### CPU gate

`tetrakt_cpu.py` with the callee-cost table (A-1a):

| Line | Value | Gate |
|---|---|---|
| START block | 389.9 | 390 |
| Seam block | 341.2 | — |
| Steady | 335.4 | — |
| Seam-A premium | 3.2 | 45 |

Margin 0.1 instructions/sample.

### Host tests (K-12)

**TK-LOOP:** form A exact across ≥ 5 wraps at rates 1.0, 0.73, 2.6 (double-precision reference); form B early wrap; no-seam bit-identical; row→bind mapping; async form choice; trigger s/l split; `seamPh` decision matches multiply-add test; seam in restart block takes B with a slot free, A the next block.

**Breaks:** `tetrakt_break_seam` (seam select removed), `tetrakt_break_predict` (never predict via `seamPh`), `tetrakt_break_restart` (drop `!anyStart`). All caught.

### RAM

0 B net (inside existing slot reserve). `TktLayer` 216 B, `TetraktVoice` 1,128 B.

### Files touched

`TetraktVoice.c/h`, `InstrumentManager.c`, `menu.c`.

---

## 9. Assessment (§12) and fixes (§13, §14)

### A-1 — Tetrakt worst case over the gate (high, fixed)

`tetrakt_cpu.py` did not count callees `modNode_interpClaim` (36 instr × 4 calls), `sampleMemory_getNumSamples` (3 × 4), `sampleMemory_sampleEntry` (8 × 4), `sampleMemory_getGeneration` (3 × 1). Corrected worst: 395.4 (printed 389.8).

**Fixes:** A-1a: callee-cost table in `tetrakt_cpu.py`. A-1b: claims out-of-line in `tkt_seamClaims()`, only when `!anyStart`. A-1c(1): trigger-side s/l split (−`sampleMemory_getNumSamples()` per control). A-1c(2): pre-computed `seamPh` in control (prediction becomes one compare per layer). A-1c(3): loops under two frames bind as one-shots (no form-B length test).

Result: 389.9/390 (START), 341.2 (seam). Block paths: async 105→163 (was 212 before fix), control 347→376, bind 30→44, `tkt_seamClaims` 46 (seam line only). Per-sample loops 293.5 (unchanged).

### A-2 — One-shot LFO cost (medium, resolved §14)

Measured +23 a control (≈ +2.2 a sample), against the Q31-accepted +0.4. The single-dispatch restructure (§13.2) gave the same 79. Root cause: the state-step cost of one-shots, not the dispatch count. User decision: drop `xtr`. §14 restructured to a single switch keyed on `2 × waveform + osState + wrap`. Result: 55 (base 56). Accepted.

### A-3 — `tetrakt_cpu.py --baseline` regex (medium, pre-existing, fixed)

Regex required integer `loops`; output prints decimal. Fixed to `[0-9.]+`. Missing baseline now stops the tool.

### A-4 — DJ mode opened behind busy Load/Save exit (low, fixed)

`menu_djIsOpen()` now returns `menu_djActive && menu_activePage == PERFORMANCE_PAGE`.

### A-5 — Nudge ramp after DJ exit (low, fixed)

`buttonHandler_djNudgeService()` treats held as `bh_djBar & 0x03u && menu_djIsOpen()`. pflags bit 3 tracks hold-end for ramp-down step.

### A-6 — Seam-A premium check on both instances (low, fixed)

Checks the larger of Store and Add premiums (both 3.2).

### A-7 — Kit writer Morph condition (info, no change)

The Morph line now uses the same `op_kit_save_source_scene < SCENE_COUNT` condition as the Normal line. For a KitMrp save from Scene 17 (index 16), the Morph line is now written raw.

---

## 10. Measurements (end of session)

| Metric | Value |
|---|---|
| Flash | 706,428 B (headroom 47,100 B; +9,252 B over base 697,176) |
| ITCM | 15,424 B (unchanged) |
| SRAM1 `.bss` | +152 B (objects by `nm`; .bss total varies by alignment) |
| Tetrakt CPU (START block) | 389.9 / 390 gate |
| Tetrakt CPU (seam block) | 341.2 |
| Tetrakt CPU (steady) | 335.4 |
| Seam-A premium | 3.2 / 45 charge |
| LFO control | 55 (base 56) |
| LFO stepped block | 30 (base 34) |
| `TetraktVoice` | 1,128 B (1,264 reserve) |
| `TktLayer` | 216 B |
| Host suite | only `voice_control` 14 and `alkaline` AL-OD0 fail (pre-existing) |

### RAM breakdown (SRAM1, +152 B)

| Item | Bytes | Source |
|---|---|---|
| Kit settings (16 Scenes × 6 B) | +96 | `kit_settings_t` 2→8 B per Scene |
| AutoSave live bytes | +6 | 2→8 per side (A/B: +12 total, −6 from removed pair) |
| Omni held bitmap + config | +18 | 128-bit bitmap + channel/track bytes |
| DJ mode state | +28 | tempo centi, nudge, tap buffer, bar state |
| Step overrides | +3 | 1+4 (was 1+1) |
| Kitset seen mask | +1 | `storage_kitset_t.seen_t7_mask` |
| **Total** | **+152** | |

---

## 11. Corrections found during the code dive

These were documented in `S104_P1_IMPLEMENTATION.md` §0.4 and fixed during implementation:

1. **Kit file track-7 key silent truncation.** Key buffer was `char key[24]`; track-7 keys are 31–37 characters. Keys were silently dropped on load. Fixed by widening to 40 (T-11).
2. **VOICE7 held-step edits skipped Kit-setting cells.** Tetrakt T7 cells had no automation target. Fixed by T-29..T-31.
3. **T7 hit restored T6's decay locks.** The restore masked decay locals out of T7 restore (T-23).
4. **Seam prediction cost was 10–12 instructions per looped layer** (not 6 as estimated). The async prediction loop is ≈27 instructions per layer.
5. **One-shot LFO cost was +23 a control** (not +5..+8 as estimated). Fixed by §14.
6. **Tetrakt "simultaneous" window was 1 block** (0.73 ms), not 2.9 ms as the plan stated.

---

## 12. Schedule errors the implementation corrected

- **L-3:** `menu_loadSaveEnterTop()` had no caller once the logical-position helper was removed; the schedule expected other callers.
- **§8.6:** step 7's est. +0.1 was wrong; measured +1.6 printed (+1.9 corrected).
- **§0.4 item 5:** async prediction est. (10–12 a layer) was wrong; measured ≈27, plus the uncounted claim (A-1).
- **§0.4 item 6:** LFO est. +5..+8 a control was wrong; measured +23 (A-2).
- **O-4/D-1 ordering:** `bpm_fine` (O-8) needs `PAR_BPM_FINE`, so D-1/D-2 landed in step 4.

---

## 13. Device checks (outstanding)

All device checks from §9.3 remain outstanding:

| Step | Check |
|---|---|
| 1 (conditions) | `!1-` across Scene change and restart; one condition from each renumbered group; `1:-`/`!1-` after >256 passes |
| 2 (preview) | Audition on every VOICE screen keeps the cursor |
| 3 (pot 1) | Pot 1 on Load, Save, nested Instrument Load and Save |
| 4 (Omni) | O-15 list (resolve, track change, latch, G==O, PC, CC0) |
| 5 (DJ) | D-27 list (entry, screen, pots, tap, nudge, bar/step jump) |
| 6 (LFO) | One-shot shapes, delays and retrigger `off` by ear; delayed one-shot starts on time; `rn1` changes once per retrigger after delay |
| 7 (T7 decays) | VOICE7 `dyA..dyD` differ from VOICE6; T7 step locks; T6+T7 shared layers; T7 during T6 decay lock; Kit Load pre-S104 seeds B–D; Instrument Load seeds; generic types behave as before |
| 8 (loops) | Loop seams at low pitch with interpolation on (A) and off (B); a long drum loop; a single-cycle loop |
| — (Kit file) | Kit round trip with eight distinct T7 values; pre-S104 file seeds B–D |

---

## 14. Decisions made

| Decision | Basis |
|---|---|
| No migration for condition renumbering | User request (Q1–Q3): `!1-` inserted, existing stored conditions shift |
| `!1-` inserted after `1:-` at index 21 | User request (Q1) |
| Repeat counter wraps 255→4 | Preserves all X:Y modulo sequences; highest modulus is 4:4 |
| Pot 1 uses encoder path | Resolves M1; ten helpers deleted |
| Omni wins over G | User design; CC0 not consumed on O |
| Tap tempo on COPY | User request (Q16, was originally BAR) |
| One bar digit in DJ display | User request (Q19) |
| No new names for T7 decay cells | User request (Q23/Q24): "the track selection is the decider" |
| Load seeding from slot 6's track-6 decays | User request (Q24b) |
| Form A with interpolation slot, B as fallback | User request (Q25) |
| `xtr`/`xt1` dropped | User decision after A-2: unacceptable cost increase; restructure did not help |
| RAM +152 B approved | User sign-off |
| A-1 fixes applied (callee costs, no-claim restart, trigger split, seamPh) | Assessment finding; measured 389.9/390 |
| A-2 +2.2 a sample accepted as measured after §14 brought it to −0.25 | User decision on 13.2/14 |

---

## 15. Open items for future sessions

1. **Tetrakt margin 0.1.** Any later Tetrakt change must pay for itself. Candidates: fold IDLE into `seamPh` (est. −0.3); cache effective decay at START latch (est. −0.3).
2. **Device checks.** All eight steps plus the Kit file round trip.
3. **LFO wave renumbering.** No migration. Waves 8+ from the initial 18-wave build (if any saved externally) read as the 16-wave list.
4. **A-7.** Kit writer Morph condition change for Scene 17 source — flagged, no change proposed.
5. **CO-PWG.** Flaked once in full-run ordering; passes standalone. Pre-existing.
