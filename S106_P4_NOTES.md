# S106 P4 — Implementation notes

Extracted verbatim from `S106_P4_IMPLEMENTATION.md` §10 (S106 P5 revisions D1).

## 10. Implementation notes (this session, 2026-11-29)

Notes and measurements per step. These are additive: no entry above is edited.

### P4-0 — baseline (B-1)

- `make all`: clean build. Flash **710,780 / 753,664 B** (headroom 42,884), ITCM
  **15,424 / 16,384 B**, DTCM statics 4,392 B, `.bss` **289,052 B**, `.data` **460 B**.
  These match the schedule's expected base figures.
- `make img`: `build/LXRV2_lxr02.img` (710,780 B) written.
- Baselines written under `tools/dsp_test/baselines/s106p4/`: `p4base/osc.txt`
  (84 loops in 56 symbols), `p4base/mixer.txt` (49 loops in 1 symbol), `engines/engines.txt`
  (16 loops in 18 symbols), `bodies.txt` (3 bodies: `TIM3_IRQHandler`,
  `audio_check_and_render.part.0` and `mixer_calcNextSampleBlock`;
  `voiceControl_processPending` is inlined into `audio_check_and_render` on this base),
  `sections.txt`,
  `symbols.txt`, `host_suite.txt`, `midi_suite.txt`, `link_budget.txt`.
- Host suite: only the known failures — `voice_control failures: 14` and
  `alkaline` AL-OD0 ("golden file missing or short"). `colloid` did not trip CO-PWG this run.
- MIDI suite: `PASS (0 failures)` for `notemap_test` and `notemode_test`; both old break
  lines caught (`notemap_break_omni`, `notemode_break_hold`).

### P4-1 — roll classes and the extractable dispatch (C-1 .. C-8)

- Applied C-1 (`SEQ_ROLL_*` classes in `sequencer.h`), C-2 (`seq_rollCarries()`),
  C-3 (the roll cut), C-4 (the deferral flag and the carry stretch), C-5
  (`seq_firePlainStep()` / `seq_fireStepTrigger()`), C-6 (the on-time branch), C-7
  (the deferred plain branch). Each carries its comment block beside it.
- Build: flash **710,812 B** (+32 vs B-1), ITCM 15,424, `.bss` 289,052, `.data` 460.
  Well under the P4-1 line (+400).
- `seq_rollclass` (new, C-8): RC-1..RC-3 **0 failures**; `seq_rollclass_break` caught
  (RC-2 fails as expected).
- Existing `sequencer` suite: all laws pass; `sequencer_break` and `sequencer_break_t7`
  still caught.
- Full host suite: only `voice_control failures: 14` and the known `alkaline` AL-OD0;
  116 break lines caught. `colloid` CO-PWG did not trip.
- `elf_p4_check`: oscillator loops **84/84 exact**, mixer hot loops **37 equal / 0 / 0**.
  `elf_s099_check`: **16/16 exact**.
- Body compare: `TIM3_IRQHandler`, `audio_check_and_render.part.0` and
  `mixer_calcNextSampleBlock` **unchanged** (LTO inlined the two new helpers back, as
  §7.1 allows). `elf_symdump --compare`: 3 baseline symbols, 0 missing/changed/added.
- `nm -S`: no symbol changed by more than 256 B. `seq_lenStart` disappeared as a symbol
  (inlined into its two callers through the new helper); `CSWTCH.559` renumbered to
  `CSWTCH.561` (switch table renumbering). Both expected from the helper shape.

### P4-2 — trigger flags, Colloid legato/open gate, `rel` window, hold mask, names, labels

- Applied T-1 .. T-20 with their comment blocks: `SEQ_TRIG_*` and `seq_triggerVoiceEx()`
  (sequencer.h/.c), `seq_susHoldMask` with `seq_susHoldClear/End/ReleaseAll`, `seq_relStart()`,
  the final `seq_firePlainStep()` + `seq_stepNoTrigger()`, the empty-step call, once-stop,
  the window end's mask clear, stop, mute; the Colloid `COL_TRIG_FIRST/LEGATO`,
  `Colloid_isSounding()`, the legato guard and the bit-0 gate test; the trigger funnel's open
  gate/legato/Tetrakt mask; the `rlt` names, clamp 13, the count assert and the `rlt`/`len`
  labels.
- Build: flash **711,660 B** (+880 vs B-1; line +1,100), ITCM 15,424, `.bss` 289,052,
  `.data` 460 (the +1 B hold mask fits existing `.bss` padding at this step).
- HT1 `seq_rollclass` (RC-1..RC-9): **0 failures**; `seq_rollclass_break` and
  `seq_rollclass_break_hold` caught. `sequencer` suite **0 failures** (SQ-LEN's new
  hold-bit law included); both old sequencer breaks caught.
- HT2 `colloid`: CO-HOLD and CO-LEG **0 failures**; `colloid_break_leg` caught. CO-PWG is
  nondeterministic on this host (observed 0/1/2 failures across identical reruns; the plan
  §2.11 lists it as a known failure when it trips). A run with CO-PWG clean also ran every
  existing colloid break, all caught.
- HT3 `im_trigger` (IT-1..IT-3): **0 failures**; `im_trigger_break` caught.
- `elf_p4_check`: 84/84 oscillator loops exact; mixer 37 equal / 0 / 0. `elf_s099_check`:
  16/16 exact.
- Body compare: `audio_check_and_render.part.0` **changed** (the fire path's Colloid gate/first
  and Tetrakt masks are inlined there, §7.1 allows it); `TIM3_IRQHandler` and
  `mixer_calcNextSampleBlock` unchanged.
- `nm -S` over 256 B: `seq_firePlainStep` appears (+264 B, out of line now; an entry's own
  function); `seq_triggerVoice.part.0` became `seq_triggerVoiceEx.part.0`; `seq_lenStart`
  inlined away; `seq_susHoldMask` got an `lto_priv` clone; switch tables renumbered.
- Full host suite: only `voice_control` 14 and `alkaline` AL-OD0; `colloid` CO-PWG tripped in
  this run (known, see above), so its break builds after the trip did not run here.
  `make -C tools/midi_test run`: PASS, both old breaks caught.

### P4-3 — the sustain-mode storage (S-1 .. S-15)

- Applied S-1 (`PAR_TRACK_SUSTAIN`), S-2 (the region field, the three size asserts
  32 -> 33, `PRESET_TRACK_REGION_BITS`), S-3 (region init), S-4 (whole-region copy),
  S-5 (`pat_setTrackSustain()`/`pat_trackSustain()`), S-6 (the menu mirror),
  S-7 (PAT4 writer byte 6), S-8 (`filesystem_patternApplyTrackHeader()`), S-9..S-11 (the
  three readers now call the shared decode), S-12 (track copy/clear), S-13 (the dtype
  entry), S-14 (the `menu_parseGlobalParam()` mirror case). Each with its comment block.
- Build: flash **711,788 B** (+1,008 vs B-1; line +1,600), ITCM 15,424, `.data` 460,
  `.bss` **289,076 B** (+24: the region's +17, the +1 hold mask and 6 B section padding).
- RAM rows by symbol: `pat_regions` 0x29210 = 168,464 B (16 x 10,529),
  `pat_background_region` 0x2921 = 10,529 B, `seq_susHoldMask` 1 B. Matches §0.3.
- HT6 `pat4_trackhdr` (PH-1..PH-4): **0 failures**; `pat4_trackhdr_break` caught.
- `elf_p4_check`: 84/84 exact; mixer 37 / 0 / 0. `elf_s099_check`: 16/16 exact. Body compare:
  only `audio_check_and_render.part.0` still differs from B-1 (the P4-2 change); TIM3 and the
  mixer unchanged.
- K7 objdump result (after P4-3): the functions taking `pat_scene_region_t *` (`pat_*`,
  `patSvc_*`, `filesystem_pattern*`, `preset_trackMatches`, `preset_copyBackgroundTrack`,
  `copyOps*`) contain no `ldrd`/`strd`/`ldm`/`stm` that addresses region memory. The flagged
  multiword instructions are all `[sp]` stack accesses; the one `ldrd` in
  `filesystem_patternAutosaveBootReaderBlocking.part.0` reads a file handle (`[r7,#4]`), and
  the whole-region move is a `memcpy` of 10,529 B (unaligned-safe).
- `nm -S` over 256 B: `filesystem_scanKits_tick` got an `lto_priv` clone (same 556 B);
  `seq_firePlainStep` remains the 264 B out-of-line helper.
- Full host suite: only `voice_control` 14 and `alkaline` AL-OD0; CO-PWG tripped again
  (known). `pat4_trackhdr` and its break included. MIDI suite PASS, both old breaks caught.

### P4-4 — recording in sustain mode and the third screen (R-1 .. R-24)

- Applied R-1 .. R-14 and R-15 .. R-21 with their comment blocks: `LIVEREC_KEY_*`,
  `keyFlags`, the hold view of `liveRec_roll[]`, `liveRec_holdTick()`, the two pure
  decision helpers, `liveRec_placeCapture()`, `liveRec_holdEligible/Start/Note`, R5, R4,
  the 500 Hz time test, `liveRec_gestureRelease()` with the overlay wrapper, the overlay
  key flag, `instrumentManager_colloidAmpSounding()`, `midiNoteMode_held[]` with the
  note-on/off wiring and the `ageUs` note-off; then `MENU_SEQ_TRACK_SUS_SUBPAGE`,
  `TEXT_TRACK_SUSTAIN`, the third page row, the commit, the three-screen VOICE cycle, the
  scroll chain and the `*`/`<` markers.
- Build: flash **714,644 B** (+3,864 vs B-1). **This is 264 B over the schedule's P4-4 line
  (+3,600)**; the total is still under the approved +4,500. Measured causes (R5):
  `liveRec_gestureRelease` 736 B (new), `liveRec_triggerIn` +272 B (the hold split),
  `liveRec_service` -492 B (inlined), `midiNoteMode_service` -624 B (inlined), plus the LTO
  restructure of the copy-clear job functions (see R6 below). No other overage.
- RAM: `.bss` **289,092 B** (+40 vs B-1: hold mask 1 + `midiNoteMode_held` 7 + regions 17 +
  15 B section padding); `.data` 460. Rows by symbol: `midiNoteMode_held` 7 B,
  `liveRec_roll` 56 B (unchanged, row L 0), `seq_susHoldMask` 1 B, `pat_regions` 168,464,
  `pat_background_region` 10,529.
- HT4 `notemode_test`: NM-KEY1..5 **0 failures**; `notemode_break_count` caught (NM-KEY2).
  HT5 `liverec_hold`: LH-1..15 **0 failures**; `liverec_hold_break` caught (LH-9).
  HT3 extended IT-4: **0 failures**; `im_trigger_break` still caught.
- `elf_p4_check`: 84/84 exact, mixer 37 / 0 / 0. `elf_s099_check`: 16/16 exact.
- Body compare: `TIM3_IRQHandler` changed **only in data offsets** (e.g. 304 -> 316) because
  the new `.bss` objects moved the statics; the same 669 instructions and the same 27 calls.
  `audio_check_and_render.part.0` changed: the same 55 calls in a different order
  (`seq_trackStepSamples` moved past `Colloid_triggerVoice`); no call-set change. Both are LTO
  layout churn, as K8 anticipates. `mixer_calcNextSampleBlock` unchanged.
- `nm -S` over 256 B: the new entry functions (`liveRec_gestureRelease` 736,
  `liveRec_triggerIn` +272) and LTO merges (`liveRec_service`, `midiNoteMode_service` inlined;
  the copy-clear job functions re-split: `ccSvc_tick` 8,900, `ccCopy_runInstrument`,
  `ccCopy_runMorphTrack`, `ccSvc_release`, `ccSvc_runRegister`). All are LTO shape changes of
  existing code, not new feature cost beyond the entries.
- Full host suite: `voice_control` 14 and `alkaline` AL-OD0; CO-PWG tripped (known).
  `liverec_hold`, `pat4_trackhdr`, `im_trigger` and their breaks included. MIDI suite PASS
  with all three break lines caught.

### P4-5 — the key hold and its release ordering (K-1 .. K-8)

- Applied K-1 .. K-7 with their comment blocks: `voiceControl_stripHold()`,
  `instrumentManager_applyPendingRelease()`, `seq_keyHoldFlags/Begin/End()`, the
  `midiNoteMode_noteOn()` key-hold/apply path and the note-off end, the overlay key hold
  (single, flam main) and its end, the TIM3 flam branch's layer/hold mask, and the `sus`
  commit's SD4 release.
- Build: flash **715,276 B** (+4,496 vs B-1), ITCM 15,424, `.bss` 289,092, `.data` 460.
  **The total is within the approved +4,500 (by 4 B), but the P4-4 (+264 over +3,600) and
  P4-5 (+496 over +4,000) step lines are exceeded.** See the per-symbol cause in the P4-4
  note; P4-5 adds only the three key-hold functions (inlined into their callers) and the
  flam branch. No further growth was possible without a real code change.
- HT7 `vc_strip` (VS-1..4): **0 failures**; `vc_strip_break` caught. HT1's KH-1..3: **0
  failures**; `seq_rollclass_break_kh` caught. HT3's IT-5: **0 failures**;
  `im_trigger_break` still caught. HT4's NM-KEY6..8: PASS; `notemode_break_count` caught.
- `elf_p4_check`: 84/84 exact, mixer 37 / 0 / 0. `elf_s099_check`: 16/16 exact.
- Body compare: `TIM3_IRQHandler` changed (the flam branch's mask and `seq_triggerVoiceEx()`,
  as §7.1 expects; 27 calls, unchanged list); `audio_check_and_render.part.0` still differs
  from B-1 only by the same 55-call order shift (`seq_trackStepSamples` position), no call-set
  change; `mixer_calcNextSampleBlock` unchanged.
- `nm -S` over 256 B: no new entry beyond the key-hold functions (inlined); the LTO reshapes
  of the copy-clear job functions, `liveRec_service`, `midiNoteMode_service` and
  `encode_read4` remain as recorded at P4-4. No feature-sized surprise.
- Full host suite (`make -C tools/dsp_test -k all`): only `voice_control` 14 and `alkaline`
  AL-OD0; **123 break lines caught**; `colloid` completed this run (CO-LEG and CO-HOLD 0,
  `colloid_break_leg` caught). `make -C tools/midi_test run`: PASS, all three breaks caught.
- **Test-only deviation (R3):** the pre-existing `colloid_break_roll` sed targeted `if (first)`,
  which T-15 deliberately replaced with the bit-0 test; it now seds
  `if ((first & COL_TRIG_FIRST) != 0u)` and still fails CO-ROLLGATE. No firmware cost.
- Test documentation added per §6.1: the `tools/dsp_test/Makefile` What-lines (five new
  modules and the colloid CO-LEG break), the `DSP_TEST.md` §5 rows, and the `tools/midi_test`
  header comment. `DSP_TEST.md` has no `colloid` row (the colloid detail lives in its own
  Makefile paragraph), so only the paragraph gained CO-LEG.
- `make img`: `build/LXRV2_lxr02.img` (715,276 B) written.

### Final gates (all steps)

- Flash **715,276 / 753,664 B** (headroom 38,388); ITCM 15,424 / 16,384; `.bss` 289,092
  (+40: rows 1 + 7 + 17 + 15 padding); `.data` 460. Cumulative flash delta **+4,496 B**,
  within the approved **+4,500 B**.
- `elf_p4_check` 84/84, mixer 37/0/0; `elf_s099_check` 16/16; the body compare and `nm -S`
  results are those in the P4-1..P4-5 notes.
- Host suite: `voice_control` 14 (known), `alkaline` AL-OD0 (known); `colloid` CO-PWG clean
  on the final run (it is nondeterministic on this host, as recorded). All new laws pass and
  every new break is caught. MIDI suite PASS.
- Device test: §7.2 items 1–21 are handed over.
