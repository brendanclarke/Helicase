# S106 P5 — Revisions after P4, before the generator: the plan

**Date:** 2026-11-29. **Branch:** `dev-ph7-alkaline`.
**Tree reviewed:** `68694bb9` plus the uncommitted P4 implementation (`S106_P4_IMPLEMENTATION.md`
§10 records it).
**Status:** revision 4 (2026-11-30). Read **§10 (resume here)** first.
- **P4-6 is implemented** in the working tree: the F1 fix and the F3 fix found while making it
  (§2, §3.2).
- **The Scene-change freeze/crash is diagnosed and fixed** in the working tree (§9). The cause
  is the Morph worker and other descriptor writers writing the new Scene's instrument parameters
  into a slot whose runtime is still the old instrument type. A hardware watchpoint caught the
  write. Two guards are in `InstrumentManager.c`.
- **The fix is confirmed on the device (2026-11-30, §9.9).** The user reports that Scene
  switching works. Card `SD_CARD_106_P4_5` has no fault and no watch hit across two boots and
  10 traced Scene changes, including slot 4's Colloid ↔ Tetrakt change that crashed before.
  The §10.3 clean-up is done: the diagnostic image is deleted.
- The production image with every fix is `build/LXRV2_lxr02.img` (716,328 B payload). A
  scratch rebuild of the tree on 2026-11-30 is byte-identical to it.
- **Next:** flash the production image, then the P4 hardware test (§3.1, items 1–26). The user
  tried sustain on the diagnostic image and reports it "seems ok"; the item-by-item run is still
  owed.

This document:
1. records the state of the tree after P4, re-measured in this session (§1);
2. reports what the code review found (§2), what P4-6 changed and measured (§3.2), and what
   closes P4 (§3);
3. revises the P5 design in `S106_P3_ARP_GENERATOR_SUSTAIN.md` §8 where P4's code changes
   its assumptions (§4, §5);
4. lists the open questions (§8);
5. records the Scene-change crash investigation, its evidence, the fix and its gates (§9);
6. gives the resume checklist and the revert list for the next session (§10), and the
   diagnostic image's complete source and decoder (Appendices A and B).

**Labels:**
- **Code:** read from the post-P4 working tree in this session, with a location.
- **Measured:** taken from a build or test run in this session, with the method.
- **Est.:** an estimate, with its basis.
- **Verify:** for the P5 deep dive, where the work is an enumeration the dive owns.

**Binding rules that apply** (`MEMORY.md`):
- any RAM growth needs your sign-off (§3.2, F1);
- no per-sample DSP cost increase, and per-block work counts;
- the TIM3 order and the step-reset rule do not change;
- no backward compatibility;
- automation priority is unchanged;
- Pattern data never fans out through the edit mask (S075; V9 depends on it);
- no step edits `MEMORY.md` or `knowledge_files/` (§7 lists what goes out of date).

---

## 0. Summary

- **P4 is implemented as scheduled, and every gate reproduces.** A clean build of the working
  tree in a scratch copy gives flash 715,276 B (+4,496 B against B-1), the same host-suite
  result, the same loop gates and the same two changed bodies the notes report (§1.1).
- **The hardware test has not been reported.** P4 is not settled until it is (§3.1).
- **Two behaviour defects, both fixed in P4-6 (§2.1, §2.3, §3.2):**
  - **F1:** a key hold's key-up always sent a release. If any other trigger had replaced the
    held note since the key-down, that note was cut short: a stored step's note on a running
    Pattern, and in P5 every arp note. Fixed with a 1-byte ownership mask and a spare flag bit.
  - **F3** (found while implementing F1): with the PERF overlay active, a **MIDI** note that
    started an overlay single or flam in sustain mode was never released. The open gate held
    until another trigger, mute or a Scene change, and the recording never wrote its `rel`.
- **P4-6 measured** (Measured, §3.2): flash +1,364 B against P4 (716,640 B; headroom
  37,024 B); net RAM −4 B (`seq_keyOwnMask` 1 B, plus layout); every gate passes. About
  +500 B is the fix's own code. The rest is LTO repartitioning of code the fix does not touch
  (P2 L16). The total P4 cost is now +5,860 B against B-1, above the +4,500 B you approved
  (question A2).
- **Three process deviations** need your acceptance or a correction (§1.3):
  - the notes went into the schedule, not `S106_P4_NOTES.md`;
  - two step flash lines were passed without a stop;
  - the schedule's SD1–SD11 have no recorded confirmation.
- **The P5 design needs 14 revisions (V1–V14, §4).** The most important:
  - **V1:** the generator's routed read must replace every Pattern read that P4 made
    roll-sensitive. Otherwise an input step's `sus`/`rel` acts on the arp's output notes.
  - **V2–V6:** the arp build must find `rel` on empty steps. Four arp gate rules are
    undefined for data that P4 now records or allows: active `rel` steps, conditions on `rel`,
    recorded `len` on single notes, and overlapping notes on non-Colloid tracks (which record
    `sus`, never `s-l`).
  - **V12:** after P4-6 the P5 flash base is 716,640 B, with 37,024 B headroom. A P5 as large
    as run 1 (+22,332 B) would end below the `link_budget.py` 16 KiB warning.
- **The Scene-change freeze/crash (§9).** The user's hardware tests froze the device (UI dead,
  continuous buzz) or, under the diagnostic images, rebooted it on some Scene changes.
  - It reproduced on the pre-P4 image too, so P4 is not the cause.
  - It is not CPU overload: the worst measured 1.5 s window averaged 88.3 % of the render budget.
  - **Cause (captured on the device):** `presetMorph_tick()` →
    `instrumentManager_writeRuntimeInternal()` wrote a Colloid descriptor (`fAmount`, offset
    1052, value 1.0) into slot 4 while that slot's runtime was still a Tetrakt. Offset 1052 of a
    `TetraktVoice` is its delay-line pointer `line`, so the next `tkt_spaceOut()` bus-faulted.
  - **Fix (in the tree):** two guards in `InstrumentManager.c`:
    - G1 `instrumentManager_resolveModulationTarget()` refuses when the Scene's type differs from
      the runtime type;
    - G2 `instrumentManager_writeRuntimeInternal()` refuses a descriptor outside the slot's
      runtime-type table.
  - Gates pass. **Confirmed on the device on 2026-11-30 (§9.9).**
- **Order from here (§6, §10):** ~~the confirming run~~ (clean, §9.9) → ~~remove the
  diagnostic artefacts~~ (done, §10.3) → the P4 hardware test (items 1–26) on the production
  image → your answers → the P5 plan and deep dive.

---

## 1. The tree after P4

### 1.1 Gates, re-measured (Measured, this session)

The method: the working tree was copied to the session scratchpad (without `.git`, `build/`,
`SD_CARD_WT/` and `knowledge_files/`) and built and tested there. The working tree itself was
not touched.

| Gate | Result | Matches the §10 notes |
|---|---|---|
| `make all` | flash **715,276 / 753,664 B** (headroom 38,388), ITCM 15,424, `text` 714,816, `data` 460, `bss` 422,728 | yes (B-1 710,780; +4,496) |
| Compiler warnings | none names a P4 function or a P4-changed line. The `PatternData.c:201` packed-member warning is on a line that is unchanged since `HEAD` | — |
| `make -C tools/dsp_test -k all` | only `voice_control` 14 and `alkaline` AL-OD0 (golden file). Every other group 0 failures, CO-PWG included on this run. **123** break lines caught | yes |
| New P4 host tests | `seq_rollclass` 0 (3 breaks caught), `im_trigger` 0 (1), `pat4_trackhdr` 0 (1), `liverec_hold` 0 (1), `vc_strip` 0 (1); `colloid` CO-LEG 0, CO-HOLD 0 | yes |
| `make -C tools/midi_test run` | PASS; `notemap_break_omni`, `notemode_break_hold`, `notemode_break_count` caught | yes |
| `elf_p4_check` | oscillator loops 84/84 exact; mixer hot loops 37 equal / 0 shrank / 0 grew | yes |
| `elf_s099_check` | 16/16 exact | yes |
| Body compare (B-1 `bodies.txt`) | `TIM3_IRQHandler` and `audio_check_and_render.part.0` changed; `mixer_calcNextSampleBlock` unchanged | yes; both changes are named in the schedule's §7.1 |

### 1.2 What P4 delivered (Code)

Every plan item is present, and in the shape the schedule gives:

| Plan item | Where |
|---|---|
| `rlt` values 10..13, the names, the clamp at 13, the count assert, the `rlt`/`len` labels | `MenuText.h:552–567`; `menu.c` clamp and `menu_getRollRateName()`; `MenuLabels.c:43–48`, `:170–172` |
| Roll classes and the dispatch helpers | `sequencer.h` `SEQ_ROLL_*`; `seq_firePlainStep()` (`sequencer.c:3755`), `seq_fireStepTrigger()`, `seq_stepNoTrigger()` |
| Trigger flags in `layers` bits 6/7 | `SEQ_TRIG_*` (`sequencer.h`); `seq_triggerVoiceEx()` (`sequencer.c:2586`); `instrumentManager_triggerTrack()` |
| Colloid open gate, legato bit, SD3 (legato only over a sounding note) | `Colloid_triggerVoice()`, `Colloid_isSounding()` |
| `rel` window, `seq_susHoldMask`, stop / once-stop / mute releases | `seq_relStart()`; `sequencer.c:3964`, `:7881`; `seq_setMute()` |
| Sustain-mode storage: field, PAT4 byte 6, shared header reader, copy/clear, identity, mirror | `PatternData.h/.c`; `filesystem_patternApplyTrackHeader()`; `copyClearService.c:880`, `:1062`; `presetManager.c:3555` |
| Third track-settings screen, the VOICE cycle, the scroll chain, the markers | `menuPages.h:185`; `menu_toggleStepTrackSettingsHalf()`; `menu.c:16354–16363`; `checkScrollSign()` |
| Recording R1–R5, the 500 Hz time test, the decision helpers, the gesture release with source and age | `LiveRecord.c:593` (time test), `:1606` (`liveRec_holdDecide()`), `:2080` (`liveRec_gestureRelease()`) |
| Held-key count, note-off age | `midiNoteMode_held[7]`; `MidiNoteModes.c:624–720`; `MidiNotes.c:176` |
| Key hold and the §5.9 ordering rule | `seq_keyHoldFlags/Begin/End()` (`sequencer.c:2697–2723`); `voiceControl_stripHold()`; `instrumentManager_applyPendingRelease()` |

RAM by symbol (from the notes, consistent with this build's `bss`): `seq_susHoldMask` 1 B,
`midiNoteMode_held` 7 B, region +1 B × 17 (`pat_regions` 168,464 B, `pat_background_region`
10,529 B), and 15 B of section padding. That is +40 B against the approved +25 B plus padding.

### 1.3 Deviations from the schedule's rules

| # | Rule | What happened | Effect |
|---|---|---|---|
| Dv1 | R7 / Q20 / P2 L18: the notes go in `S106_P4_NOTES.md`, and the schedule is not edited | The notes were appended to the schedule as §10. `S106_P4_NOTES.md` does not exist | Records only. Question D1 |
| Dv2 | R5: above a step line, stop and report per symbol | P4-4 ended at +3,864 against its +3,600 line, and P4-5 at +4,496 against its +4,000 line. The work continued. The per-symbol causes are recorded: `liveRec_gestureRelease` 736 B (new), `liveRec_triggerIn` +272 B, and LTO reshapes (`ccSvc_tick` 8,900 B and the copy/clear job runners re-split; `liveRec_service` and `midiNoteMode_service` inlined) | The total is within +4,500 by 4 B. Question A5 |
| Dv3 | Schedule header: "Please confirm SD1–SD11, SD3 and SD4 above all" | No answer is recorded in the tree | Question A4 |
| Dv4 | Plan §5.6 Verify: that sub-page 3 is accepted everywhere a SEQ_PAGE sub-page is tested | Not recorded in the notes. **This session read the guards.** The knob automation write and clear (`menu.c:4444`, `:4525`), the marker pass (`:4634–4637`), the encoder overlay path (`:16095–16096`), the pot overlay path (`:18358–18359`) and the clear-target resolver (`:18175`) all test sub-page 0 explicitly. Sub-pages 1/2 are tested by number (`:13709`, `:13720`, `:16327–16339`) | No code issue found. Device check 9 still covers it |
| Dv5 | P3 §2.11 / P4 §2.11 call run 2's leftovers "untracked" | They are **tracked** since `68694bb9`: `GeneratorEngine.c/.h`, `menuGenerator.c/.h`, the five host modules, `gen_host.h`, `baselines/s106p1/`. Neither Makefile lists them | Removing them is now a tracked deletion (V13) |

---

## 2. Findings from the code review

### 2.1 F1 — A key hold's key-up cuts the note that replaced it (defect, fixed)

**Code:**
- `seq_keyHoldEnd()` (`sequencer.c:2717–2723`) strips the hold bit from the voice's queued
  triggers. When none is queued, it **always** calls `instrumentManager_requestGateRelease(t, 0)`.
- Its callers:
  - the last note-mode key-up (`MidiNoteModes.c:717–718`);
  - every overlay gesture end (`buttonHandler.c:1301–1302`);
  - the `sus` cell's on → off commit (`menu.c:5899`, SD4).
- Nothing records whether the held note is still the one sounding. The plan chose this on
  purpose: "a key hold needs no state of its own" (P4 plan §5.5).
- Every first trigger replaces the note on the slot (P4 plan §4.3). A stored step on a running
  Pattern does this, and so does a roll's first hit or another track's trigger on slot 5.

**Failure:**
1. Colloid track, sustain mode on, transport running.
2. A key goes down. The note holds (key hold).
3. The next stored step fires a plain note with a one-step gate. That note replaces the hold.
4. The key comes up 30 % into that step. The release request closes the **stored note's**
   gate, so it plays 30 % of its step instead of 100 %.

The same happens at every key-up during overdub over existing notes. In P5 it happens to the
arp's note at every key-up on an arp track: sustain mode is on there by default (P3 §8.9), and
until the live arp exists (Q-B10), live notes play the voice directly. A Colloid with
`col_sustain` on and the transport running is not affected (D3).

**What the hardware test would show:** nothing in the §9 list exercises it. Items 10–12 record
over an empty track; item 15 plays with the transport stopped.

**The fix (P4-6, implemented; §3.2 has the measurements): ownership of the sounding note.**
- **`SEQ_TRIG_KEY` 0x20 (bit 5, `sequencer.h`):** marks a trigger that a live key gesture
  started. Bit 5 was documented as unused, and every consumer masks: the Colloid reads only
  bits 6/7, and the Tetrakt and its MIDI TX get `& 0x0F`.
- **`seq_keyOwnMask` (1 B, `sequencer.c`):** `seq_triggerVoiceEx()` updates track t's bit at
  every first trigger (reset 1), in the place where `seq_susHoldMask` is already cleared:
  - set when the trigger carries `SEQ_TRIG_KEY`;
  - cleared by any other first trigger of the track. Tracks 5 and 6 share slot 5, so a first
    trigger of either clears both bits (P2 L9).

  It is also cleared by mute (`seq_setMute()`), by a stopped-transport preview
  (`seq_previewVoice()`, which enqueues without `seq_triggerVoiceEx()`), and by
  `seq_keyHoldEnd()` itself. Every write holds PRIMASK. The writer `seq_keyOwnUpdate()` is
  `noinline`, which made the linked image 128 B smaller.
- **`seq_keyHoldEnd()` acts only when the bit is set** (`seq_keyOwnTake()`). Otherwise another
  trigger owns the note, and the key-up does nothing.
- **Who sets the flag:**
  - `seq_keyHoldFlags()` returns `SEQ_TRIG_HOLD | SEQ_TRIG_KEY`, which covers MIDI and
    chromatic notes, overlay singles and flam mains;
  - the TIM3 flam branch passes both bits;
  - an overlay roll's first hit passes `SEQ_TRIG_KEY` alone, in sustain mode on a Colloid.
- **The strip is unchanged** (a departure from revision 1). Ownership is recorded when the
  trigger is enqueued, so a `SEQ_TRIG_KEY` bit left in a queued entry has no effect when it
  fires. `voiceControl_stripHold()` and HT7 stay as P4 built them.
- **SD2 is kept with no special case:** a roll gesture's key-up still releases, but only while
  the roll still owns the note. The roll's repeats (reset 0) keep ownership; a stored step takes
  it away.
- **SD4 is now precise:** turning `sus` off releases only a note that a key gesture owns. Before
  the fix it released whatever note the track's Colloid played, including a note on a Scene
  other than the viewed one.

### 2.2 F2 — CO-PWG is nondeterministic on the host (test-only)

- **Measured:** the implementation notes record 0, 1 and 2 failures across identical reruns
  (P4-2). It was clean on this session's run.
- **Why it matters:** a law that flips between runs weakens schedule rule R1 ("a failing gate
  stops the work"). Every P5 step will run `colloid` as part of the suite.
- **Probable class (Est.):** state that the host harness does not initialise (an
  uninitialised buffer or a static carried between groups). The schedule's own note says CO-PWG
  stays clean "only when the new laws run after the existing ones" (`S106_P4_IMPLEMENTATION.md`
  §0.7).
- **Cost:** test-only, 0 B firmware. Question A8.

### 2.3 F3 — A MIDI overlay single or flam in sustain mode never released (defect, fixed)

Found while tracing F1's call sites, in P4's code.

**Code (before the fix):**
- `buttonHandler_overlayStart()` set `heldMidiNote = BH_OVERLAY_NO_MIDI_NOTE` at once for a
  single. A flam's drain set it once the main hit had been reported.
- `buttonHandler_overlayMidiNoteOff()` finds the gesture's track through `heldMidiNote` only.
  So a MIDI single or flam whose main had played was never found, and
  `buttonHandler_overlayEndTrack()` (the key-hold end and `liveRec_rollRelease()`) never ran.
- The note-mode path could not end it either. `midiNoteMode_noteOff()` saw a held count of 0,
  because the overlay had taken the note-on.
- Panel overlay presses were not affected: they end through `bh_overlayVoiceMask`.

**Failure (overlay on, a Colloid track in sustain mode, a MIDI note on that track):**
1. The note-on plays an overlay single with the open gate (the key hold).
2. The note-off does nothing, so the note holds until the next trigger, mute or a Scene change.
   Stop does not end key holds (C6).
3. While recording, the overlay-source hold stays open. The R1 time test writes `sus` after one
   step, and no `rel` is ever written, so playback holds as well.

Plan §9 item 12 ("a PERF overlay single") would have shown it only if it was played from MIDI.

**The fix (implemented, `buttonHandler.c`):**
- **In sustain mode** (the track's sustain mode on in its played Scene,
  `buttonHandler_overlaySustainKey()`), a MIDI single keeps its `heldMidiNote`. So does a flam
  after its main has been reported. Outside sustain mode both behave as before.
- **The note-off of such a gesture** (count 0) calls `buttonHandler_overlayEndHold()`: the
  key-hold end (ownership-tested, F1) and `liveRec_rollRelease()`. It drops no queued trigger,
  so a note-on and note-off in one MIDI dispatch still sound; the trigger loses its hold bit
  instead (plan §5.9 rule 1). `buttonHandler_overlayEndTrack()` uses the same helper.
- **A flam whose main is still armed** (count 1) keeps the main (B-12). The new
  `seq_liveFlamClearHold()` strips `SEQ_TRIG_HOLD | SEQ_TRIG_KEY` from it, so it fires with a
  normal gate. When the drain then reports that main with no key holding the gesture, it ends
  the recording hold the main has just opened.
- **One behaviour change in sustain mode:** a MIDI-held single now counts as held when BAR or
  CC2 switches the overlay. Switching it to a roll type starts the roll, as a panel-held single
  always did, and the note-off ends that roll. Before the fix such a single was "judged not
  held", and no roll started (question A9).
- **Not host-tested:** `buttonHandler.c` has no host harness (P4's K-5 had none either). Device
  items 24–26 cover it (§3.1).

### 2.4 Checked and sound (Code)

- `layers` masking: the Tetrakt and `midiOut_trackLayers()` get `& SEQ_TRIG_LAYER_MASK`. The
  Colloid reads bits 6/7 only; the other engines never see `layers`.
- The Colloid gate test is bit 0 (`COL_TRIG_FIRST`). A legato trigger with reset 0 opens no gate.
- `seq_susHoldMask`: foreground writes hold PRIMASK; TIM3 uses plain stores; a received MIDI
  Stop reaches `seq_susHoldReleaseAll()` safely.
- The odd region size: the K7 objdump check was run at P4-3 (notes).
- R1–R5 decisions: `liveRec_holdRelPos()` and `liveRec_holdDecide()` match plan §4.7, including
  Q23's next-step rule, the delay-0 rule and the R1 revert. HT5 covers them, and its break is
  caught.
- The held count clamps at 0. Note-offs of notes the overlay took find no hold of their source
  (Q22).

---

## 3. What closes P4

### 3.1 The hardware test

- **The list:**
  - plan `S106_P4_SUS_LEG_REL.md` §9, items 1–16;
  - schedule `S106_P4_IMPLEMENTATION.md` §7.2, items 17–21;
  - P4-6 adds five (all on a Colloid track with sustain mode on):
    - **22 (F1):** transport running over stored notes. Hold a MIDI key, or a panel overlay
      single, across the next stored step, and release it mid-step: the stored note plays its
      full length. With no stored note in between, the key-up still releases the held note at
      once. Repeat with the transport stopped: the key hold works as in item 15.
    - **23 (SD2 under F1):** an overlay roll still stops at its key-up. A stored step that fires
      during the roll is not cut by the key-up. Mute during a key hold, then key-up: nothing
      else is cut.
    - **24 (F3, MIDI overlay single):** turn the PERF overlay on with a single type, then hold a
      MIDI note on the track. The note holds until the note-off and releases there. Recording in
      LATCH or OVERDUB, a note held over two steps records `sus` plus `rel`. A short note
      records plain (with `len` under quantise off).
    - **25 (F3, MIDI overlay flam):** the same with a flam type. A flam held past its main holds
      until the note-off. A very short MIDI note (released before the main) plays a normal flam
      that does not stick, and records plain.
    - **26 (F3, BAR switch):** hold a MIDI note on an overlay single, then switch BAR (or CC2) to
      a roll type: the roll starts, and the note-off ends it (A9). Sustain mode off: the switch
      starts no roll, as before.
  - Run items 1–26 on the **production** image `build/LXRV2_lxr02.img`. It now carries
    P4-6 and the §9 crash fix (716,328 B payload, 716,344 B file). They have not been run
    yet: this session's hardware time went to the Scene-change crash (§9).
- **Outcomes that would change P5:**
  - item 4 (legato timbre) and item 10 (`s-l` recording) feed V6;
  - item 15 (key hold) feeds V7;
  - item 9 (the third screen and storage) is needed before P5 writes the mode (§8.9 auto-on).

### 3.2 P4-6 — the F1 and F3 fixes (implemented 2026-11-29)

**What changed:**

| File | Change |
|---|---|
| `Core/Sequencer/sequencer.h` | `SEQ_TRIG_KEY` 0x20 and the bit-map comment; `seq_keyHoldFlags()` / `seq_keyHoldEnd()` contracts; `seq_liveFlamClearHold()` |
| `Core/Sequencer/sequencer.c` | `seq_keyOwnMask` (1 B); `seq_keyOwnUpdate()` (`noinline`) and `seq_keyOwnTake()`; the update in `seq_triggerVoiceEx()`; the ownership test in `seq_keyHoldEnd()`; `seq_keyHoldFlags()` returns `HOLD \| KEY`; clears in `seq_setMute()` and `seq_previewVoice()`; the TIM3 flam branch passes `HOLD \| KEY`; `seq_liveFlamClearHold()` |
| `Core/Hardware/frontPanel/buttonHandler.c` | `buttonHandler_overlaySustainKey()`, `buttonHandler_overlayEndHold()` (also used by `_EndTrack()`); the roll's first hit passes `SEQ_TRIG_KEY`; sustain-mode singles and flams keep `heldMidiNote`; the MIDI note-off ends a single's or a fired flam's holds, and strips an armed main's hold; the drain ends the recording hold of a main released early |
| `Core/Menu/menu.c` | comment only (SD4 now acts only on an owned note) |
| `tools/dsp_test/` | `seq_rollclass`: `SEQ_TRIG_KEY` and the two ownership helpers extracted; KH-1 and KH-3 updated; new laws KH-4 (ownership given and taken), KH-5 (slot 5 shared by tracks 5/6), KH-6 (a roll's first hit); new break `seq_rollclass_break_own` (a first trigger without the flag keeps ownership: KH-4 and KH-5 fail). Makefile header and `DSP_TEST.md` row updated |

**Measured (this session; the base is the exact P4 tree rebuilt in the scratchpad, 715,276 B):**

| Gate | Result |
|---|---|
| Flash | **716,640 / 753,664 B** (headroom 37,024): **+1,364 B** against P4; +5,860 B against B-1 |
| Where the bytes are (`nm -S`, by base name) | the fix's own functions +509 B. The largest: `buttonHandler_overlayDrain` +128, `seq_setMute` +112 (now out of line), `buttonHandler_overlayStart` +92, `buttonHandler_overlayMidiNoteOff` +76, `seq_keyOwnUpdate` +72, `seq_keyHoldEnd` +44. Untouched filesystem `_tick` functions +796 B, spread over 12 symbols of +24..+112 B: LTO repartitioning. `seq_processSchedulerTick` +216. Inlining moves in `buttonHandler` (`chromaKeyOn` folded into `processEvents`) −250 B |
| RAM | `.bss` 422,720 (−8), `.data` 464 (+4): net −4 B. `seq_keyOwnMask` 1 B; the rest is section layout |
| ITCM | 15,424 (unchanged) |
| `elf_p4_check` | oscillator loops 84/84 exact; mixer hot loops 37 equal / 0 / 0 |
| `elf_s099_check` | 16/16 exact |
| Bodies against P4 | `TIM3_IRQHandler` 669 → 659 instructions, the same 27 calls. `audio_check_and_render.part.0` 1,492 → 1,492, the same 56 calls. `mixer_calcNextSampleBlock` 3,462 → 3,487, the same 157 calls (five callees renamed `.lto_priv`): +10 literal words, +4 alignment `nop`s, +8 PC-relative loads. This is run 2's layout pattern (P2 L12); the mixer's own work is unchanged |
| Host suite | only `voice_control` 14 and `alkaline` AL-OD0; CO-PWG clean; **124** break lines caught (P4's 123 plus `seq_rollclass_break_own`) |
| MIDI suite | PASS; all three breaks caught |
| Image | `make img`: `build/LXRV2_lxr02.img` 716,640 B written |

**Against the estimate:** revision 1 estimated +100..200 B. The fix's code is +509 B because
F3 was added; the LTO churn is +855 B more. The churn is the P2 L16 effect: adding code to
`sequencer.c` and `buttonHandler.c` moves LTO's partition boundaries. One shape change was
tried: `noinline` on `seq_keyOwnUpdate()` saved 128 B and was kept. Question A2 asks you to
accept the total.

### 3.3 Records

- `S106_P4_NOTES.md` (Q20) does not exist; the notes are in the schedule's §10 (Dv1, D1).
  P4-6's notes and measurements are §3.2 of this document.
- The statements made out of date by P4 and P4-6 are listed in §7 for you to act on.

---

## 4. Revisions to the P5 design (P3 §8)

Each item says what P4's code changed, what P5 must do, and the question it raises, if any.

### V1 — The routed read must cover every roll-sensitive read P4 added

- **P1 plan §4.5:** `seq_stepFires()` / `seq_stepSpecials()` replace the direct Pattern reads
  of the P1 §1.4 table on a non-pass generator track. The store's specials default roll to 0.
- **P4 made more of the step event depend on `sp.roll`.** The current reads and consumers
  (Code, `sequencer.c`):

  | Line | Read or consumer |
  |---|---|
  | `:4009` | the muted self-mute's specials |
  | `:4054–4056` | the muted recording track's fired bit |
  | `:4068` | **the step's specials (`sp`)**: every consumer below reads it |
  | `:4083` | the fired bit |
  | `:4105` | the roll cut (`!SEQ_ROLL_IS_RATE(sp.roll)`) |
  | `:4164–4166` | carry eligibility (`seq_rollCarries(track, &sp)`) |
  | `:4171` | **the trigger test** |
  | `:4272`, `:4295` | the deferral's roll flag and the carry stretch |
  | `:4308` | `seq_fireStepTrigger(track, &sp)`: flags and windows by `sp.roll` |
  | `:4324` | `seq_stepNoTrigger(track, &sp)`: an empty step's `rel` window |
  | `:5096`, `:5103` | ramp pairing (specials and active bit of step b) |
  | `:7102`, `:7110` | the deferred fire's two re-reads; the plain branch passes `sp` to `seq_firePlainStep()` |

- **Rule for P5:** the trigger test (`:4171`) and the specials (`:4068`, and both re-reads at
  `:7102`/`:7110`) are routed **together**. Never route one without the other. A mixed read
  breaks in two ways:
  - an input `rel` on a step where the arp has no note would release the arp's sounding note
    (`seq_stepNoTrigger()`);
  - a shuffled arp step (shuffle defers any odd step, whatever its micro-timing) would fire with
    the input step's `sus` flags and `len` (`seq_fireDeferred()`).
- **Consequences, stated so the dive can test them:** on a non-pass generator track,
  `seq_susHoldMask` is never set (roll 0), and no `rel` window opens. On a pass track
  (G22), P4 playback applies in full.
- **Host test:** HT1 (`seq_rollclass`) gains a routed variant. A track whose store has a plain
  note where the Pattern has `sus`, and an empty store step where the Pattern has `rel`, fires
  plain and opens no `rel` window. Break: route `:4171` only.

### V2 — The arp build must find `rel` on empty steps

- P1 §6.4 step 3 reads only **active** steps. P4's recording writes `rel` mostly on **empty**
  steps (R3c writes no `rel` where a trigger exists), so a build that reads only active steps
  never closes a recorded hold. Every window would run to the next input.
- **Rule:** the build also reads the specials of non-trigger steps 0..Lt−1, to find `rel`.
- **Cost (Est.):** up to 128 `pat_readStepSpecials()` calls per build. Pre-testing the address
  entry's `PAT_ADDR_SPECIALS_BIT`, as the muted self-mute does (`sequencer.c:4003–4008`),
  limits the calls to steps that have specials. The dive measures the build against P1 §4.4's
  < 60 µs.

### V3 — An active `rel` step (menu data only)

- P3 §8.3 makes an active `rel` step two things at once:
  - "any other input … opens a one-step window";
  - the end ("inclusive") of an open `sus` window.

  That puts two arp notes on one step.
- **Recording never writes this** (R3c). The menu can (Q4 allows `rel` on any step).
- **Proposal:** an active `rel` step ends the open window **exclusive**, like any next input,
  and opens its own one-step window. Its note is capped by its `len` (V5). This is what P4
  playback does with it: a plain note, then a release at `len`. Question B1.

### V4 — Conditions on `rel` steps

- P4 applies a `rel` step's condition at play time. A failing `rel` releases nothing, and the
  note keeps holding (P4 plan §4.2, R1).
- The arp build cannot know a condition's outcome; the store is built once per change.
- **Proposal:** the build ignores a `rel` step's condition, so the window always ends there.
  Only the input step's condition reaches the output (`c` at k = 0, `lst` after; P1 §6.5). The
  arp then differs from P4 playback for a conditional `rel`. That case cannot be recorded; only
  the menu can make it. Question B2.

### V5 — Recorded `len` on single-step inputs (refines Q-B6)

- **Q-B6** caps only a hold's last note: min(`nln`, the `rel` step's `len`).
- **P4 records `len` on single notes too.** With quantise off:
  - R3a gives a short single note its held length;
  - R3b gives the latest note of a hold its length.

  P4 playback honours both, but a one-step arp window built from such a note would play the
  full `nln`.
- **Proposal:** a one-step window's note length is min(`nln`, the input's `len`). On `sus`/`s-l`
  inputs `len` stays ignored (sus wins, P1 FQ7). Question B3.

### V6 — Overlapping notes on non-Colloid tracks record `sus`, so the arp restarts (refines Q-B7)

- **Q-B7 (recommended in P3):** `leg`/`s-l` inputs keep the sequence position; plain/`sus`
  inputs restart it.
- **P4 records an overlapping note (R2) as:**
  - `s-l` only on a Colloid whose note still sounds;
  - `sus` everywhere else (Q11).

  So an arp on a drum, Alkaline, Tetrakt or Katran track restarts at every overlapping note.
  On a Colloid it keeps its position. The same playing gives two different arps.
- **Options:**
  - **(a)** accept the difference;
  - **(b)** the arp treats a `sus` input inside a still-open hold window (no `rel` since the
    previous hold input) as legato for position;
  - **(c)** on a track whose generator is the arp (not pass), R2 writes `s-l` on every
    instrument, with no sounding test. This relaxes Q11 for arp tracks only. On a non-Colloid,
    `s-l` still plays as a plain step (§4.5 of the P4 plan), so playback is unchanged.
- **Recommendation: (c).** The recording knows the notes overlapped, and the value then means
  the same on every instrument. Q-B7 stays a rule by value alone. Cost Est. < 40 B: one
  generator-state test in `liveRec_holdNote()`. Question B4.

### V7 — The key hold on a generator track

- **F1 is fixed (P4-6):** a live note on a non-pass arp track holds only until the arp's next
  note. That note's trigger takes ownership away, so the key-up cuts nothing.
- **Rule for P5:** the arp's output triggers go through `seq_triggerVoiceEx()` with reset 1
  and no `SEQ_TRIG_KEY`, like every stored step. The routed read (V1) must keep that call. HT1's
  KH-4 already covers it.
- **Proposal:** leave the key hold as it is on generator tracks. Question B5.

### V8 — Echo marks and pending-trigger cancels on generator tracks

- **Code:** `liveRec_commitHit()` (`LiveRecord.c:1316`) calls `seq_suppressStepOnce()` for a hit
  placed ahead of the playhead. TIM3 then skips that step's trigger once (`sequencer.c:4129–4139`),
  and a write onto the current step cancels a pending deferred trigger.
- **On a non-pass generator track** the trigger that would be skipped is the **arp's** note at
  that step, not the recorded input. The live note sounded as itself (the root), and the arp's
  first note of the new window would be suppressed on its first pass.
- **Proposal:** on a non-pass generator track, a recorded hit places no echo mark and cancels
  no pending trigger. This widens P2's L8 from "silent hits" to "hits on generator tracks".
  The dive also checks the F-P live hold (`seq_liveHoldMask`), which silences a generator
  track's output while a held roll records; P5 keeps that as it is. Question B6.

### V9 — The auto-on and the edit mask (refines Q-B8)

- P1 §4.8: generator edits fan out to the Scenes in the VOICE edit mask.
- Sustain mode is **Pattern data**, and Pattern data never fans out (S075, binding). So setting
  `gen` to `arp` with several Scenes in the mask makes them all arp tracks, but turns sustain
  mode on only in the edited Scene's Pattern.
- **Proposal:** keep the S075 rule. The auto-on writes the edited Scene only. Sustain mode
  governs only recording and the key hold, and recording uses the recording Scene's own bit
  (`liveRec_holdEligible()`).
- **Also:** the auto-on goes through `pat_setTrackSustain()`, which does not refresh the
  `PAR_TRACK_SUSTAIN` mirror. The dive checks that the mirror is re-applied before the STEP
  screen shows it (`pat_applyTrackSettingsToMenu()`). Question B7.

### V10 — A hold at a generator type change

- A pass or `off` track can be holding a note from a `sus` step (`seq_susHoldMask`) when its
  type changes to a non-pass `arp`. The note holds until the arp's first output note. G10 and
  the arp's windows can make that up to a loop away.
- **Proposal:** the `gen` click-out commit releases the track's step hold and key hold, as
  mute does: `seq_susHoldMask` bit, request with `brk` 0. Est. < 40 B. Question B8.

### V11 — Rebuild load while recording in sustain mode

- One held note can write up to four Pattern edits:
  - the hit;
  - R1's `sus` from the time test;
  - up to three release writes, of which R3 uses at most two per note in practice.
- Each edit reaches `pat_markSceneDirty()`, and so requests a rebuild (P1 §4.2).
- `gen_service()` rebuilds one track per pass, and the store may play stale meanwhile (G11).
- **Verify (dive):** a recording burst (four-note chords at 1/16 on a Colloid arp track, quantise
  off) keeps rebuild latency below one step. A rebuild must never read a Pattern half-written by
  the queued `patSvc_*` operations (they are drained in the foreground; the dive states the
  order).

### V12 — Flash base and budget

- **Measured:** base after P4-6 716,640 B, headroom 37,024 B.
- `link_budget.py` warns below 16 KiB. **P5's practical ceiling is about +20,600 B linked.**
  - Run 1 (the whole generator) was +22,332 B.
  - Run 2 reached +15,884 B at step 6 of 10.
  - P4-6 showed the churn again: +855 B of repartitioning for +509 B of code (§3.2).
- **OD11** (`noinline` on `ccCopy_runJob()` / `ccClear_runJob()`, −792 B measured by run 2) is
  more relevant now. P4-4's notes record the same LTO fold again (`ccSvc_tick` 8,900 B), and it
  produced most of P4's step-line overrun. **Proposal:** OD11 is P5's first step, measured on
  its own. Question B10.
- **RAM:** P3 §8.8 ≈ 5,340 B stays within P1's approved ≈ 5,483 B. P4 used none of it.

### V13 — Run 2's leftovers are tracked

- They are tracked since `68694bb9` (Dv5).
- Q26 stands: they may be deleted at any time, and P5 schedules their removal.
- P2 §3 calls run 2's engine core (steps 4–5) "correct", so the dive may read it as reference.
- **Proposal:** each file is deleted in the P5 step that adds its replacement, or at P5-0 if the
  dive does not use it. Question B11.

### V14 — P3's code facts have drifted

- P4 moved most line numbers in `sequencer.c`, `menu.c`, `LiveRecord.c` and `InstrumentManager.c`.
- **Re-checked here and unchanged in substance:**
  - `SceneModTargets.c:167` (`≤ 64` assert; 42 rows);
  - `Autosave.h:48`, `:190–192` (version 3; 118 / 76; Effect at 128);
  - `scene_settings_t` 75 B (`presetManager.c:3566`);
  - the stage-cache assert (`filesystem.c:1189–1196`);
  - `menu_seqCellToTrackTarget()`'s 21/28/35 (`menu.c:4360–4362`).
- **Current audio-out users** (P3 §2.1 list, for §8.7):
  - `MidiControl.c:129`, `:244`;
  - `sequencer.c:1686`, `:1862`, `:4475`;
  - `LiveRecord.c:751`;
  - `InstrumentManager.c:2405`;
  - `copyOps.c:461`;
  - `menu.c:2523`, `:2706–2707`, `:3056–3058`, `:6115`, `:14987`;
  - the underline bit `VA_SEARCH_SCENE_AUDIO_OUT_BIT` (`menu.c:1684`).
- **Verify (dive):** everything else in P3 §2 and P1 §1, by the usual rule.

---

## 5. Changes to the S106 documents

| Document | What changes | By |
|---|---|---|
| `S106_P3_ARP_GENERATOR_SUSTAIN.md` §8.3 | The gate rules gain V2 (empty-step `rel`), V3 (active `rel`), V4 (conditions ignored) and V5 (single-step `len`) | §4 |
| P3 §8.4 / Q-B7 | The position rule, with V6's choice | §4 |
| P3 §8.9 / Q-B8 | The auto-on writes the edited Scene only; the type change releases holds | V9, V10 |
| P3 §8.10 | P5 carries P4's interfaces as built: `SEQ_ROLL_*`, `SEQ_TRIG_*` (with `SEQ_TRIG_KEY` if P4-6), `pat_setTrackSustain()`/`pat_trackSustain()`, `liveRec_holdNote()` | §1.2 |
| P1 §1.4 table | Superseded by V1's table | V1 |
| P1 §4.5 | "Routed together" rule; the P4 consumers | V1 |
| P1 §6.4 step 3 | Reads `rel` on non-trigger steps | V2 |
| P2 §2 (G27 removed) | G27 returns as P3 §8.4 with V6 | V6 |
| P2 L8 | Widened to hits on generator tracks | V8 |
| P3 §2.11, P4 §2.11 | Leftovers are tracked | V13 |
| `S106_P4_IMPLEMENTATION.md` | SD2 and SD4 now act only on an owned note (F1); K-5's overlay key hold ends on a MIDI note-off too (F3). The code comments carry both. Its §10 moves out if D1 says so | F1, F3, D1 |

---

## 6. Order from here

1. ~~**P4-6**~~ (done, §3.2).
2. ~~**The Scene-change crash fix**~~ (done in the tree, §9). ~~Its confirming run~~ (clean,
   2026-11-30, §9.9); ~~remove the diagnostics~~ (done, §10.3).
3. **The P4 hardware test** (§3.1): items 1–26 on the production image `build/LXRV2_lxr02.img`.
   P4 is settled when it passes.
4. **Your answers** to §8.
5. **A consolidated P5 plan** (D2). It folds P3 §8, this document's V1–V14 and the carried
   P1/P2 parts into one document for the dive, as P4's plan did for P3 §3–§7.
6. **The P5 deep dive and schedule.** They price RE1–RE6, the OD table (OD1, OD2, OD4, OD6,
   OD7, OD9, OD10, OD12) and the steps, against the V12 base. OD11 is the first entry (B10).

---

## 7. Statements made out of date (for you to act on)

**From P4** (the plan's §11 and the schedule's §8, restated as a single list):
- `MEMORY.md` §Menu/UI "Step edit (S099 P2) … `fil` … `rol`": now `len` and `rlt`.
- `MEMORY.md` §Scene/Bank "pat_background_region … 10,528 B": now 10,529 B.
- `MENU_UI_SPEC.md`:
  - the `rlt` values;
  - the third track-settings screen and the `sus` cell;
  - the VOICE re-press cycle;
  - the `*` / `<` markers.
- `PERFORMANCE_RECORD_SPEC.md` §3:
  - R1–R5 and the sources;
  - release placement (Q23, Q24, the note-off age);
  - the hold's source (Q22);
  - the key hold and stop (C6);
  - SD2, SD4, SD7;
  - "key hold" beside S081's live hold.
- `PATTERN_DYNAMIC_STACK.md` §6.x:
  - the roll classes and the helpers;
  - `seq_relStart()`;
  - `seq_susHoldMask` and SD1;
  - the stop / once-stop release;
  - R1's time test.
- `COLLOID_MODULE_REFERENCE.md`:
  - `COL_TRIG_FIRST` / `COL_TRIG_LEGATO`;
  - `Colloid_isSounding()` and SD3;
  - "S095 P3 F3: no legato" is now legato through `leg`/`s-l`.
- `MODULE_INTERCHANGE_SPEC.md`:
  - `SEQ_TRIG_*` in `layers` bits 6/7;
  - `voiceControl_stripHold()`;
  - `midiNoteMode_noteOff(…, ageUs)`;
  - `liveRec_trigger_t.keyFlags`;
  - `liveRec_gestureRelease()`.
- `MIDI_SPEC.md`: the normal-mode held count; the note-off age.
- `FILESYSTEM_SPEC.md` / `STORAGE_SRAM_MANIFEST.md`:
  - PAT4 track-header byte 6;
  - `filesystem_patternApplyTrackHeader()`;
  - the RAM rows (`seq_susHoldMask` 1 B, `midiNoteMode_held` 7 B, region +1 B × 17).

**Also found in this session (they predate P4):**
- `MEMORY.md` §Open Items "Flash headroom (S099): 730,936 B (headroom 22,728 B)": the measured
  figures are 715,276 B and 38,388 B after P4, and 716,640 B and 37,024 B after P4-6.
- `MEMORY.md` §DSP "ITCM **15,432** / 16,384 B after S099 … headroom **952 B**":
  `link_budget.py` measures 15,424 B (960 B free), the same at B-1, after P4 and after P4-6.

**From P4-6:**
- `MODULE_INTERCHANGE_SPEC.md`: `SEQ_TRIG_KEY` (bit 5) beside `SEQ_TRIG_*`;
  `seq_liveFlamClearHold()`.
- `PATTERN_DYNAMIC_STACK.md` §6.x: `seq_keyOwnMask` and its writers.
- `PERFORMANCE_RECORD_SPEC.md` §3:
  - a key hold's key-up releases only a note its gesture still owns (F1);
  - SD2 and SD4 as narrowed;
  - in sustain mode a MIDI overlay single or flam keeps its note, and its note-off ends the
    holds (F3);
  - the BAR/CC2 switch of such a single starts a roll (A9).
- `STORAGE_SRAM_MANIFEST.md`: `seq_keyOwnMask` 1 B.

**From the Scene-change crash (§9):** listed in §10.5.

---

## 8. Open questions

Each question has a recommendation, so "as recommended, except …" is a complete answer.

### A. Closing P4

| # | Question | Recommendation |
|---|---|---|
| A1 | The hardware test, items 1–26 (§3.1) on the P4-6 image: which items failed or surprised you? | — (your report) |
| A2 | P4-6 as implemented (§3.2): accept `seq_keyOwnMask` (+1 B SRAM1, owner `sequencer.c`; net RAM −4 B after layout) and flash +1,364 B, which takes P4's total to +5,860 B against the approved +4,500 B? About 855 B of it is LTO churn in untouched code (P2 L16). OD11 (B10) is the planned recovery | Accept |
| A3 | SD2 under F1, as implemented: an overlay roll's key-up still releases while the roll owns the note. Or should rolls go back to ringing their last gate, as before P4? | Keep SD2 (live matches the recorded roll's end) |
| A4 | Confirm the schedule's SD1–SD11 as implemented, especially SD3 (legato only over a sounding note) and SD4 (turning `sus` off releases the held note, narrowed by F1)? | Confirm |
| A5 | Accept the P4-4 (+264 B) and P4-5 (+496 B) step-line overruns, given the total stayed within +4,500 and the causes are recorded per symbol? | Accept |
| A6 | Add K1 (a `sus` deferred past its step by shuffle plus a long micro-timing, followed by a `rel`) to the hardware test? | No; it needs a deferral longer than one step |
| A7 | Are any of the P4 plan §10 risks (R1 stuck holds, R8 `col_sustain` overriding `rel`, R13 quantise, R14 the per-track count) unacceptable after the test? | Decide after the test |
| A8 | F2: fix the CO-PWG nondeterminism as a test-only entry at the start of P5, or keep it as a known failure? | Fix it at P5-0 (0 B firmware) |
| A9 | F3's behaviour change: in sustain mode a MIDI-held overlay single now counts as held, so a BAR/CC2 switch to a roll type starts the roll (as a panel-held single always did), and its note-off ends it. Keep it? | Keep (panel and MIDI behave alike) |

### B. P5 design revisions (§4)

| # | Question | Recommendation |
|---|---|---|
| B1 | V3: an active `rel` step ends the open window exclusive and opens its own one-step window, capped by its `len`? | Yes |
| B2 | V4: the arp build ignores a `rel` step's condition (the window always ends there)? | Yes |
| B3 | V5: a one-step window's note length is min(`nln`, the input's `len`); `len` stays ignored on `sus`/`s-l`? | Yes |
| B4 | V6: (a) accept that non-Colloid arps restart at every overlapping note; (b) a `sus` input inside a still-open hold counts as legato for position; (c) on a non-pass arp track R2 records `s-l` on every instrument, relaxing Q11 for arp tracks only? | (c) |
| B5 | V7: leave the key hold on generator tracks as it is (with P4-6 the arp's next note takes ownership)? | Yes |
| B6 | V8: on a non-pass generator track, a recorded hit places no echo mark and cancels no pending trigger? | Yes |
| B7 | V9: the `arp` auto-on writes sustain mode in the edited Scene only (Pattern data does not fan out, S075)? | Yes |
| B8 | V10: a `gen` type change releases the track's step hold and key hold? | Yes |
| B9 | Until the live MIDI arp exists (Q-B10), a live note on a non-pass arp track plays the voice directly and is recorded as input (today's `MNM_NORMAL`), rather than being silent and only recorded? | Plays directly; revisit with the live arp |
| B10 | V12: OD11 (`noinline` on the two copy/clear runners) as P5's first step, measured on its own, and a provisional P5 ceiling of +19,000 B linked for the dive to price against (about 18 KB headroom stays)? | Yes to both |
| B11 | V13: delete run 2's tracked leftovers in the P5 step that replaces each, or at P5-0 if the dive does not use them? | Yes |

### C. Carried from P3 §12 B (not yet answered)

Q-B1 is decided (audio out leaves the automatable set). The others are restated with their P3
recommendations. B3, B4, B7 and B9 above refine Q-B6, Q-B7, Q-B8 and Q-B10.

| # | Question (P3 §12) | Recommendation |
|---|---|---|
| Q-B2 | Lane IDs: layout B (lanes take the freed IDs in place) or layout A (contiguous; `fx`/`fxm`/`ln`/`sc` move by 6)? | B |
| Q-B3 | Intervals: 0 = `off`, 1..127 = −63..+63, 64 = root? | Yes |
| Q-B4 | Octave options `0 +1 +2 +3 -1 -2 +-1 +-2`? | The listed set |
| Q-B5 | Direction options `up dn u-d d-u asc dsc pdl rnd`? | The listed set |
| Q-B6 | The arp gate (P3 §8.3), with V2–V5 added? | Yes, with B1–B3 |
| Q-B7 | Position: `leg`/`s-l` keep it, plain/`sus` restart it? | Yes, with B4 |
| Q-B8 | The auto-on writes sustain mode `on` once; leaving `arp` does not clear it? | Yes, with B7 |
| Q-B9 | Drop `gen_fixed` until a type needs it? | Drop |
| Q-B10 | Live MIDI arp (G20) and commit (G31): price them in the dive, defaulting to a later phase? | Yes |
| Q-B11 | `nln` = `tie` (legato arp notes) later? | Later |
| Q-B12 | Layout B's picker order (six lanes between `7dc` and `1fx`), or a display-order table (Est. 64 B)? | Accept; revisit on the device |

### D. Process

| # | Question | Recommendation |
|---|---|---|
| D1 | Move `S106_P4_IMPLEMENTATION.md` §10 (the implementation notes) verbatim into `S106_P4_NOTES.md`, leaving a one-line pointer, as Q20 decided? | Yes |
| D2 | After your answers, write one consolidated P5 plan for the dive (P3 §8 + V1–V14 + the carried P1/P2 parts), as `S106_P4_SUS_LEG_REL.md` did for P3 §3–§7? Its file name is yours to give | Yes |
| D3 | P5's notes go in their own file (P2 L18), and a step-line overrun stops the work as R5 says, with no continuation without your answer? | Yes |

### E. The Scene-change crash

E1–E8 are in §10.4, next to the run they depend on.

---

## 9. The Scene-change freeze and crash (investigated and fixed, 2026-11-29)

### 9.1 What the user reported, in order

1. On the P4-6 image: "freeze and crash on a number of scene changes". The UI was completely
   frozen with a continuous buzz from the audio outputs, and only a reboot released it.
2. On the pre-P4 image (`HEAD`'s `build/LXRV2_lxr02.img`, the S105 Katran tree with no S106
   code): it still froze.
3. On the first diagnostic image: the device "is rebooting frequently, usually at a switch from
   scene 7 to scene 5 or 9".
4. Later: switching between Scenes 9 and 13 crashes. Also: "switching between scene 9 and
   scene 13 and then back to 9, Katran doesn't seem to restart on its own" (§9.7).
5. On the watchpoint image (§9.2 image 5): still crashes. That run captured the writer.

The Scene numbers above are the user's (as shown on the device). The trace's SCENE_SWITCH record
prints the 0-based index: for example "Scene 7 -> 11", where the user's report of the same test
said 9 ↔ 13. The mapping was not established, so §9 quotes the trace as printed.

### 9.2 The images flashed in this investigation

All images were built from this session's working tree. The diagnostic ones were built in
scratch copies, so **no diagnostic code was ever in the tree**. Sizes are file sizes (payload +
16 B header).

| # | Image | Contents | Result | Card copy (repository root) |
|---|---|---|---|---|
| 1 | `build/LXRV2_lxr02.img`, 716,656 B | P4 + P4-6 (production) | freezes on Scene changes | `SD_CARD_106_P4/` |
| 2 | `git show HEAD:build/LXRV2_lxr02.img`, 710,796 B, flashed as `build/LXRV2_alt.img` | pre-P4 (S105 Katran, no S106) | still freezes | none |
| 3 | diagnostic v1, 717,292 B | image 1 + a render cap (at most 4 DMA halves per `audio_check_and_render()` call) + a worst-window CPU record + a HardFault handler storing PC/LR/CFSR/HFSR in the SRAM2 `.devwdg_noinit` section, then a software reset | reboots instead of freezing; **no fault record survived** the reset | `SD_CARD_106_P4_2/` |
| 4 | diagnostic v2, 717,252 B | v1 with the record moved to the backup SRAM (`0x40024000`), plus `RCC_CSR` (reset cause) at boot | **fault captured**: PC in `tkt_spaceOut()`, precise bus fault | `SD_CARD_106_P4_3/` |
| 5 | diagnostic v3, 717,620 B | v2 + **G1** (§9.4) + the full capture of Appendix A + a DWT write watch on each Tetrakt slot's `line` | **the writer captured**: `presetMorph_tick()` → `instrumentManager_writeRuntimeInternal()` writing 1.0 at slot 4 + 1052 | `SD_CARD_106_P4_4/` |
| 6 | diagnostic v4 (`build/LXRV2_alt.img`, deleted 2026-11-30 after the run), 717,300 B (payload 717,284) | v3 rebuilt on the tree with **G1 + G2** (Appendix A applies unchanged) | **no fault, no watch hit**; Scene switching works (§9.9) | `SD_CARD_106_P4_5/` |

The production image with G1 + G2 is `build/LXRV2_lxr02.img`: 716,344 B file, 716,328 B
payload.

### 9.3 The analysis path

Each step gives what was done, what it showed, and what it ruled out.

**a. Card 1 (`SD_CARD_106_P4`, image 1).**
- `asavetrc.bin` (10,644,480 B, 56 boots) holds no fault or watchdog record. The startup file
  binds `HardFault_Handler` and the other fault vectors to `Default_Handler`, which spins forever
  (`Core/Src/startup_stm32f765xx.s:142`, `:233–244`). So a fault is a freeze and leaves no
  record.
- The freeze mechanism, from code: `audio_check_and_render()` (`main.c:183`) loops
  `while (audioCodec_queueFreeSlots() > 0)`. A render slower than real time, or a fault, keeps
  the main loop from ever servicing the UI, and the DMA replays its stale buffer (the buzz).
- The CPU probe shows the Katran Scene's worst block at 100–104 % of the 156,705-cycle budget,
  with an average of 86–89 %.

**b. Image 2 (pre-P4) also froze.** P4 and P4-6 are not the cause.

**c. S105 Katran (`1d2e42ca`, "untested"), static review.**
- No unbounded loops.
- Every table index is masked `& 127u`; the oscillator binds (`kat_wtbBind()`,
  `kat_wtbBindB()`) clamp to the installed count; `kat_octave()` clamps to 0..10; the
  delay-ring reads are masked `& KAT_RING_MASK`.
- `fxbuf_arenaView()` is read-only.

**d. S105 Katran, ASan/UBSan fuzz (host, real code).**
- The harness (`scratchpad/katfuzz/katfuzz.c`, not kept) took `tools/dsp_test/modules/katran.c`'s
  stand-ins, compiled the extracted `KatranVoice.c`, `KatranOsc.c` and `KatranTables.c`, and was
  built with `cc -O1 -g -fsanitize=address,undefined` and the `katran` target's include flags.
- It ran 20,000 iterations. Each one optionally re-ran `Katran_initVoice()`, set every row byte
  to edge values or random bytes, called `Katran_setOscType()`/`Katran_setOscBType()` with random
  bytes, changed the wavetable count, frame count and generation and the transport, BPM and tick,
  triggered, requested a fade, and rendered four blocks.
- Result: no out-of-bounds access. The one report was a float-to-int conversion in
  `kat_sat16f()` (`KatranVoice.c:182`), which the M7's `VCVT` saturates.
- **The Katran voice code does not fault from any row value.**

**e. Katran CPU against its gates** (this does not cause the freeze, but it is a finding).
- The S103 P1 device gate G-CPU4 (`S103_P1_IMPLEMENTATION.md` §1.5) is: median ≤ 18.4k cycles
  a block, never above 18.64k (5 % under the 19,620 Basic share).
- S105 checked only the static gate G-CPU1 (380.0 instructions a sample, "exactly the gate";
  `tools/dsp_test/baselines/s105/katran_cpu.txt`). That gate assumed 1.52 cycles an instruction;
  the device runs at about 1.55.
- Device medians in sessions 53–55 were 18,632–18,839 and maxima 18,849–18,929. Earlier
  sessions reached 19,607. **G-CPU4 fails** by about 1–1.5 %. Question E7.

**f. Card 2 (`SD_CARD_106_P4_2`, image 3).**
- 12 boots, no fault record. The worst windows averaged at most **88.3 %**; the render cap
  tripped 215 times in one session without a lock-up. **Not overload.**
- The only reset source in image 3 is its HardFault handler. No other `SYSRESETREQ` or
  `NVIC_SystemReset` exists in the tree, and `DEV_LOGGING_IWDG` is 0 (`config.h:225`). So the
  reboots were faults, and the SRAM2 record did not survive the reset.
- The firmware does not clear SRAM2: the boot memory test is commented out (`main.c:675`), and
  there is no stack paint. The closed vendor bootloader runs before the application on every
  reset (`knowledge_files/specification_reference/STORAGE_SRAM_MANIFEST.md:497`: a closed vendor
  binary); its RAM use is not documented.
- **Why no trace ever shows the crash moment:** a Scene change marks AutoSave pending, and the
  trace flush waits while `filesystem_coreSavePending()` is true
  (`filesystem.c` `filesystem_autosaveTraceFlushSchedule_tick()`). The records from the change
  onward are still in RAM when the crash hits. Evidence of a crash must therefore be kept in
  memory that survives a reset.

**g. Card 3 (`SD_CARD_106_P4_3`, image 4).**
- The record survived in backup SRAM: PC `0x0808205C`, LR `0x00000020`, CFSR `0x00008200`
  (BFSR PRECISERR + BFARVALID), HFSR `0x40000000` (FORCED). `RCC_CSR` read 0 at application
  start (the bootloader probably clears it).
- `arm-none-eabi-addr2line` on that image's ELF: `tkt_spaceOut()` (`TetraktVoice.c`), the
  instruction `ldrsh.w r6, [r0, #2]!`: a read through the delay-line read pointers, which are
  built from `voice->line` (loaded at offset `0x41C`) plus bounded offsets.
- **Ruled out by the code:**
  - the taps: `tkt_spaceControl()` bounds them from bytes (`TKT_TAP_MAX`);
  - `wi`: a `uint16_t`, which stays inside SRAM1 even as garbage;
  - unit size: `FXBUF_VOICE_UNIT_SAMPLES` 2,208 = `TKT_LINE_SAMPLES` (assert,
    `InstrumentManager.c:370`);
  - arena overruns: `runtime_slots[]` is in SRAM1 (`0x20059F28` in images 5/6), not next to the
    DTCM arena;
  - stack overflow: the largest frames are at most 1,984 B, and the render path is a few KB of a
    16 KB stack;
  - the LFO adapters: checked against the runtime type at every write,
    `instrumentManager_lfoAdapterDescriptor()`;
  - the Colloid hooks `changeArm`/`changeDecide`/`gateRelease`/`gateRenew`/`setMidiHold`: all
    type-guarded;
  - the mixer and SRR: the right block is read-only to them;
  - the drum-family Spc unit bind: type-guarded.
- So something else wrote over `voice->line`.
- **Field offsets** (`arm-none-eabi-gcc -g` + DWARF, Appendix B §B.3): `TetraktVoice.line` is
  1052 (`0x41C`) and `vol` is 1056. At 1052 the other types have `ColloidVoice.fAmount` (float)
  and `KatranVoice.bFbK` (int32); no type has `vol` there.
- **A defect found here, G1:** `instrumentManager_resolveModulationTarget()` built a pointer
  from the Scene's descriptor type and the live runtime instance with no type check (§9.4). It
  was fixed, but it did not match this session: "tracks kept: none" with identical types on both
  sides.

**h. Card 4 (`SD_CARD_106_P4_4`, image 5), the watch capture.**
- Two crashing sessions recorded identical captures (Appendix B decodes them). Session 2:
  - kind 2 (watch hit); DFSR `0x00000004` (DWTTRAP); comparator 1 matched;
  - watched address `0x2005B704` = `runtime_slots` `0x20059F28` + 4 × 1,264 + 1052, which is
    **slot 4's `line`**;
  - value there now `0x3F800000` (**1.0f**);
  - comparator 0 (slot 0's `line`, `0x2005A344`) still held a valid pointer, `0x2001EEC0`;
  - registers: r0 `0x2005B2E8` (slot 4's runtime base), r1 `0x2005B704`, r2 `0x0000041C`
    (offset 1052), r3 1, r12 6;
  - PC `0x0801C21C` and LR `0x0801C083`, both `instrumentManager_writeRuntimeInternal`; stack
    word 13 `0x080149C5` = `presetMorph_tick`;
  - runtime types `0x00367806`: slot 0 TKT, 1 DRM, 2 ALX, 3 CLX, 4 TKT, 5 HAT; Scene index 8.
- Session 3 matched, with types `0x00360806` and Scene index 4.
- **The writer is the Morph worker.** `presetMorph_tick()` (`presetMorphEngine.c:554`) takes
  each descriptor from the Scene's image type
  (`instrumentManager_descriptor(instrument->type, local)` with
  `instrument = &scene->kit.instruments[slot]`). It writes through
  `presetMorph_writeRuntimeBase()` → `preset_applyInstrumentRuntimeValueForced()` →
  `instrumentManager_writeRuntimeInternal()`, which applied the descriptor's offset to the slot's
  live runtime with no type check.
- **The mechanism:** a Scene switch changes the active Scene at once. Each changed slot's runtime
  is replaced only when its old voice is quiet (`preset_tickDrumsetApply()` with
  `instrumentManager_ampEnvelopeQuiet()`, or forced after `DRUMSET_APPLY_FORCE_TICKS` or at a
  trigger: `presetManager.c:2380–2410`). Until then the new Scene's parameters are written into
  the old instrument's memory.
- A Katran never goes quiet on its own while `run` is on, and a Tetrakt drone may not either, so
  the window can stay open for long periods. That fits "Katran doesn't restart" and the
  intermittency.
- A float 1.0 at offset 1052 matches Colloid's `fAmount`, the only float field at 1052 in any
  voice. Katran's `bFbK` there is an internal int32, not a descriptor row.

### 9.4 The fix (in the tree, `Core/DSP/Instruments/InstrumentManager.c`)

**G1** — `instrumentManager_resolveModulationTarget()` (definition at `:4273`; the guard at
`:4311–4332`), inserted after the Scene slot lookup:

```c
    if (instrumentManager_slotType(target_slot) != slot->type)
        return 0u;
```

The full comment block is in the tree. It says: no target is resolved while the target slot's
live runtime type (`runtime_slot_type[]`, returned by `instrumentManager_slotType()`) differs
from the active Scene's image type for that slot; a refused target is installed by the rebind
after the slot commits.

**G2** — `instrumentManager_writeRuntimeInternal()` (definition at `:6037`; the guard at
`:6060–6090`), inserted right after `if (!descriptor) return 0u;`:

```c
    if (slot < INSTRUMENT_SLOT_COUNT) {
        const instrument_registry_entry_t *own =
            instrumentManager_registryEntry(instrumentManager_slotType(slot));

        if (!own || descriptor < own->descriptors ||
            descriptor >= own->descriptors + own->descriptor_count)
            return 0u;
    }
```

- **Why a range test:** the registry shares tables between the Basic and Advanced types. `clx`
  uses `colloid_param_descriptors` with `COLLOID_ADV_PARAM_DESCRIPTOR_COUNT`, and `alx` uses
  `alkaline_param_descriptors` with `ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT`
  (`InstrumentManager.c:113–135`). So a Basic row written to its Advanced runtime still passes.
- **A refused write is not lost:** the Morph worker has already stored `morph_interpolation[]`,
  and the slot's reset applies the whole image to the new runtime
  (`preset_resetAndApplyKitVoiceImage()` → `presetMorph_applyVoiceNow()`).

**Coverage (Code):**
- Every descriptor-offset write goes through `writeRuntimeInternal()` after G2: the generic
  write (`:6147` area), and the special writers in `instrumentManager_writeSpecialRuntime()`
  (filter type, run mode, voice chain: `:5490`, `:5745`, `:5780` areas), whose only caller is
  `writeRuntimeInternal()` (`:6136` area).
- The modulation pointer resolution is under G1.
- Stale velocity pointers are detached before every slot reset:
  - the Scene switch, by `instrumentManager_prepareModulationForSlotChange()`;
  - the per-track switch, by `instrumentManager_clearRuntimeModulationTargetsForSlot()` in
    `preset_startSingleVoiceApply()`;
  - Load, boot and copy, by clearing everything.

  A velocity target names only its own slot.
- **Not guarded:** reads such as `instrumentManager_readRuntimeByte()` in the mismatch window.
  They stay inside the slot's memory and cannot crash (question E6).
- **Not touched:** Effect-type changes (the arena share and feed), which a separate mechanism
  handles.

### 9.5 Gates (Measured, this session, on the tree)

| Build | Flash | Host suite | MIDI | Loops |
|---|---|---|---|---|
| P4-6 (before §9) | 716,640 | `voice_control` 14, `alkaline` AL-OD0; 124 breaks caught | PASS | 84/84, 37/0/0, 16/16 |
| + G1 | 716,648 (+8) | the same | PASS | the same |
| + G1 + G2 (**the tree now**) | **716,328** (−320 against G1, LTO) | the same; 124 breaks caught | PASS | 84/84, 37/0/0, 16/16 |

- `make img`: `build/LXRV2_lxr02.img`, 716,328 B payload.
- There are no new host tests for G1 or G2: the functions are not extracted by any host module.
  A law is proposed in question E8.

### 9.6 The diagnostic image (image 6, `build/LXRV2_alt.img`)

The complete source is Appendix A.

- **The render cap:** `audio_check_and_render()` renders at most 4 DMA halves a call
  (`diag_renders`), and counts the calls that stopped while still behind (`diag_capTrips`). An
  overload cannot lock the main loop; audio breaks up instead.
- **The worst window:** an earlier version recorded the dearest 1.5 s window. Images 5 and 6
  drop that, and record the live watch state every window.
- **The fault capture:**
  - `HardFault_Handler` (kind 1) and `DebugMon_Handler` (kind 2) are naked entries that save
    r4–r11, then call `diag_captureC(frame, EXC_RETURN, kind)`;
  - it writes 56 words to the backup SRAM at `0x40024000` (Appendix A word map), only if no
    record is already there, then requests `SYSRESETREQ`;
  - `diag_bootCapture()` (right after `sysclk_init()`) enables PWR and BKPSRAM, reads and clears
    `RCC_CSR`, copies the capsule to `diag_seen[]`, and clears its magic;
  - it then enables the DWT monitor: `DEMCR` |= TRCENA | MON_EN, `DWT_LAR` = `0xC5ACCE55`, and
    the DebugMonitor priority 0 (`0xE000ED20`).
- **The watch:** `diag_watchArmAll()` (in `InstrumentManager.c`) programs up to four DWT
  comparators (`COMPk` = `&runtime_slots[s].tetrakt.line`, `MASKk` = 2, `FUNCk` = 6, write)
  for every slot of type TKT. It runs at the end of `instrumentManager_runtimeInit()` and of
  `instrumentManager_resetRuntimeSlotFromScene()`; both disarm first, because their memset and
  `Tetrakt_initVoice()` write `line` legitimately.
- **The emission:** every CPU-probe window (2,048 blocks = 1.486 s; the first about 3.9 s after a
  reset), `mixer_probeEnd()` records stage `'Z'`:
  - flags `0x30` reset cause, `0x31` arm count, `0x32` armed mask, `0x33` comparator 0's address,
    `0x34` slot types, `0x35` cap trips;
  - and, when a capsule came through the reset, flags `0x40 + i` for its 56 words.
- **Verified in the compiled image:**
  - vector 3 = `HardFault_Handler` `0x0800B219`, vector 12 = `DebugMon_Handler` `0x0800B23D`;
  - `diag_watchArmAll`'s literal pool: DWT `0xE0001000`/`0xE0001020`/`0xE0001028`,
    `runtime_slots + 1052` = `0x2005A344`, a stride of 1,264, the type test `== 6`, `FUNC` 6 and
    `MASK` 2;
  - `diag_captureC` reads `0xE000ED28/2C/30/34/38`;
  - `main()` ORs `0x01010000` into `DEMCR` and writes `0xC5ACCE55` and the priority byte;
  - loop gates 84/84, 37/0/0, 16/16.
- **This is not a watchdog.** The DWT is a debug comparator with no timer. The IWDG
  (`DEV_LOGGING_IWDG`, `config.h:225` = 0) is not used: the user reports that every earlier
  watchdog attempt froze the device.

### 9.7 Katran does not restart after a Scene change (decided: keep as-is)

`Katran_initVoice()` sets `wasRunning = seq_isRunning()` and `armed = 0` ("silent until a kick
or a start (Q3)", `KatranVoice.c:1658–1659`). This dates to `0669d578` ("katran
implementation"), not S105. A Katran rebuilt while the transport runs sees no start edge, and
stays silent until its track triggers it. **User decision (2026-11-29): the rule stays as it
is.**

### 9.8 Mistakes in the evidence chain (so they are not repeated)

1. **The trace-ring size:** I first read the fallback `AUTOSAVE_TRACE_RECORD_COUNT 64u`
   (`Core/Bank/Scene/AutosaveTrace.h:35`). The build uses 2,048 (`config.h:734`, the root `config.h`;
   `Core/config.h` does not exist).
2. **SRAM2 does not survive a reset** on this device for the application's purposes. Use the
   backup SRAM at `0x40024000` (it needs `PWREN`, `DBP` and `BKPSRAMEN`). `RCC_CSR` reads 0 at
   application start.
3. **Image 4's capture stored only PC, LR, CFSR and HFSR.** It should also have stored BFAR and
   the registers, which image 5 then added. Any future capture should store at least Appendix
   A's word map.
4. **Wrong theories that the evidence later ruled out:** sustained CPU overload, the Katran code
   itself, the arena, and stack overflow.
5. **Scene numbering:** the trace prints 0-based indices, and the user's numbers did not map
   one-to-one in this session (§9.1).
6. **Flash estimates for P4-6** were made without a linked measurement. Rule adopted for future
   work: a quoted flash figure is a scratch-build linked measurement.

### 9.9 The confirming run (2026-11-30, card `SD_CARD_106_P4_5`, image 6)

**User report:** Scene switching "seems ok". Sustain was also tried and "seems ok" (on this
image, not the production one; §3.1 still owes the item-by-item test).

**The image (Measured):** the card's `LXRV2_alt.img` is byte-identical (`cmp`) to
`build/LXRV2_alt.img`, image 6 (G1 + G2 + Appendix A).

**The trace (Measured, Appendix B script, records past card 4's 10,802,520 B; card 4's bytes
are an exact prefix):**

| | Session 0 | Session 1 |
|---|---|---|
| Records | 16,042 | 22,372 |
| Probe windows recorded (1.486 s each) | 241 (≥ 6 min, plus dropped stretches) | 724 (≈ 18 min) |
| Scene changes traced (`x`, 0-based target ← outgoing) | 9: 8←6, 6←8, 4←6, 6←4, 10←6, 6←10, 10←6, 8←10, 6←8 | 1: 10←6 |
| Capsule from the previous reset (`Z` 0x40 = "DIAG") | none | **none** (so session 0 ended without a fault or watch hit) |
| Watch arms (`Z` 0x31) / armed mask (0x32) / comparator 0 (0x33) | 60 / 0x1 / `0x2005B704` | 13 / 0x1 / `0x2005B704` |
| Slot types seen (`Z` 0x34) | `0x357806`, `0x350806`, `0x360509` | `0x360509` |
| Window average of the render (`p` flags 6) | 83.5–89.6 %, median 87.5 % | 79.5–88.8 %, median 79.7 % |
| Largest block (`p` flags 7) | 105.5 % | 105.2 % |
| Render-cap trips (`Z` 0x35) | 8,310 | 1,050 |
| Underruns (`f` flags 2) | 2 | 1 |
| Trace records dropped (`G`) | 3 drops: 273, 3,288, 5,733 records | none |
| Dirty-count mismatches (`Z` flags < 0x30) | none | none |

**What it shows:**
- **The crash transition ran with the watch armed, and nothing wrote `line`.** `0x2005B704`
  is slot 4's `line`, the word card 4 caught being overwritten. The types alternate between
  `0x357806`/`0x350806` (slot 4 COL, slot 0 TKT) and `0x360509` (slot 0 KAT, slot 4 TKT). So
  slot 4 went from Colloid to Tetrakt and back several times, which is the change that crashed
  before (a Colloid `fAmount` written into a Tetrakt runtime, §9.3h). Scene indices 8 and 4,
  the two captured crash Scenes, were each reached at least once.
- **No fault anywhere:** neither session carries a capsule. A HardFault or a watch hit at any
  point in session 0 would have shown up as session 1's capsule.
- **The render-cap trips are load, not the fault.** They follow the probe windows with averages
  of 87–89.6 % and block maxima of 100–105 % on the Katran/Tetrakt Scenes. They do not follow
  the Scene changes. The two large jumps (+2,245 and +958) each come after a stretch where the
  trace dropped records, so each one adds up many unrecorded windows (about 60–120 a window
  otherwise). Only 3 underruns in about 24 minutes. Card 2's 215 trips were a shorter session on
  other Scenes. This is the Katran G-CPU4 finding (§9.3e, E7). Without the cap the production
  loop renders until it catches up, and an average below 90 % cannot hold it.
- **Scene numbering:** the indices above are the trace's 0-based ones (4, 6, 8, 10). Their
  mapping to the user's Scene numbers is still not established (§9.1).
- **Every change kept no track** (`x` keep mask 0 on all 10), so each one ran the full per-track
  reset path, the path the guards cover.

**Closing work done (2026-11-30):**
- The tree was re-checked. There is no crash-diagnostic code: the only `diag_` names are the
  existing filesystem callbacks (`fs_hcnames_diag_cb_t`, `fs_boot_substep_diag_cb_t`), and
  `main.c` and `Core/DSPAudio/mixer.c` have no diff against `HEAD`.
- A scratch copy of the tree (without `.git`, `SD_CARD_*`, `build/`, `knowledge_files/`) was
  built with `make all && make img`. The image is **byte-identical** to
  `build/LXRV2_lxr02.img`: payload 716,328 B; flash 716,328 / 753,664 B, headroom 37,336 B;
  ITCM 15,424 / 16,384 B.
- `build/LXRV2_alt.img` was deleted (untracked). The scratch build was removed.

---

## 10. Resume here (the next session)

### 10.1 The tree (uncommitted, branch `dev-ph7-alkaline`, on `68694bb9`)

- **P4** (`S106_P4_IMPLEMENTATION.md`; the files in this session's opening `git status`).
- **P4-6** (§3.2): `Core/Sequencer/sequencer.c/.h`, `Core/Hardware/frontPanel/buttonHandler.c`,
  a `Core/Menu/menu.c` comment; tests `tools/dsp_test/modules/seq_rollclass.c` (KH-4..KH-6),
  `tools/dsp_test/Makefile` (`seq_rollclass_break_own`), and the `tools/dsp_test/DSP_TEST.md`
  row.
- **The §9 crash fix:** G1 and G2 in `Core/DSP/Instruments/InstrumentManager.c`.
- **No diagnostic code is in the tree.** Checked at the end of the session: no `diag_*` symbol,
  no `DebugMon_Handler` or `HardFault_Handler` definition, no `0x40024000`; `main.c` and
  `Core/DSPAudio/mixer.c` have no diff against `HEAD`.
- **Images:**
  - production: `build/LXRV2_lxr02.img`, 716,344 B file, 716,328 B payload (P4 + P4-6 + G1 +
    G2);
  - diagnostic: `build/LXRV2_alt.img`, 717,300 B (§9.6). **Deleted on 2026-11-30** after the
    clean run (§9.9). Appendix A rebuilds it if it is ever needed again.
- **Generated outputs rewritten by the runs** (as in every session): `tools/dsp_test/build/**`,
  `tools/midi_test` binaries and break copies, `tools/dsp_test/build/bodies_now.txt`.
- **Untracked, created this session:**
  - `S106_P5_REVISIONS.md` (this file);
  - `SD_CARD_106_P4/`, `SD_CARD_106_P4_2/`, `SD_CARD_106_P4_3/`, `SD_CARD_106_P4_4/` (the
    user's card copies: evidence), and `SD_CARD_106_P4_5/` (the confirming run, 2026-11-30);
  - P4's untracked host modules and `tools/dsp_test/baselines/s106p4/`, which predate this
    session.

### 10.2 The confirming run and how to read it

**Result (2026-11-30): no reboot, no capture. G1/G2 fixed it.** Card `SD_CARD_106_P4_5`;
the evidence is §9.9. The rest of this section is kept as the procedure for a future capture.

- **Procedure (as given to the user):**
  1. flash `build/LXRV2_alt.img`, renamed to `LXRV2_lxr02.img`;
  2. switch between the Scenes that crashed (user Scenes 9 ↔ 13);
  3. if it reboots, wait 20 s untouched;
  4. copy the card to a new folder.
- **The 20 s:** the first capture record about 3.9 s after a reset (measured: 3.76–4.05 s
  across 11 sessions) plus the 500 ms trace flush, with margin, as long as no AutoSave is
  pending (any edit or Scene change holds the flush).
- **No reboot across many switches:** G1/G2 fixed it. Do the §10.3 clean-up, flash the
  production image, then run the P4 hardware test (§3.1 items 1–26).
- **A reboot:** decode the new records with Appendix B (compare against the previous card's
  `asavetrc.bin` length).
  - Kind 2 (watch hit): the PC/LR and stack words name the writer. Resolve them with
    `arm-none-eabi-addr2line -f -i -e <the image's ELF>`.
  - Kind 1 (HardFault): BFAR/CFSR and r0–r12 give the bad access.
  - **The ELF of image 6 lived only in the scratchpad and is gone.** Rebuild it reproducibly:
    apply Appendix A to the same tree, `make all`, and check that the image's bytes equal
    `build/LXRV2_alt.img` (`cmp`). The build is deterministic for the same tree and toolchain
    Verified at the end of this session: a fresh scratch copy of the tree plus Appendix A
    rebuilt an ELF and an image byte-identical to image 6's (`cmp`).

### 10.3 Revert and clean-up after the report

| Item | Action | Status (2026-11-30) |
|---|---|---|
| `build/LXRV2_alt.img` | delete (diagnostic) | **done** (it was untracked) |
| The card's image | replace with the production `build/LXRV2_lxr02.img`. The diagnostic image must not stay on the device: it caps the render loop, keeps the DWT monitor armed and resets on any watched write | **the user's action.** The card copy shows `LXRV2_alt.img` (image 6) on the card. Copy the production `build/LXRV2_lxr02.img` to the card root, flash it, and remove `LXRV2_alt.img` from the card |
| Backup SRAM `0x40024000` | nothing to do. The production firmware never reads it; its contents are lost on a power cut without a backup battery | nothing to do |
| `SD_CARD_106_P4`, `_2`, `_3`, `_4`, `_5` | evidence; keep until the crash is confirmed closed, then the user deletes them. Each holds a full card copy (about 46 MB), including `.Spotlight-V100` | the crash is confirmed closed; the deletion is the user's (E2) |
| Diagnostic source | not in the tree; nothing to revert. Appendix A recreates it if needed | re-checked: none in the tree (§9.9) |
| G1, G2, P4-6 | **keep**: these are the fixes | kept; the production image is byte-identical to a scratch rebuild of the tree |

### 10.4 Questions added by §9

| # | Question | Recommendation |
|---|---|---|
| E1 | The confirming run's result (§10.2) | **Answered 2026-11-30: clean** (Scene switching works; no fault or watch hit, §9.9) |
| E2 | Delete `SD_CARD_106_P4*` (now `_P4` to `_P4_5`) once E1 is clean? E1 is clean | Yes |
| E3 | Keep a permanent fault capture (the Appendix A HardFault handler and backup-SRAM capsule, no watch, no render cap) in `DEV_MODE_LOGGING` builds, so a future crash is never silent? Backup SRAM is not SRAM1, but it is still a RAM use for sign-off | Yes, DEV builds only |
| E4 | Make the render cap a production rule, so an overload breaks the audio but never freezes the UI? It changes core render scheduling (`main.c` rule: the render stays in the main loop) | Decide separately; not now |
| E5 | ~~Katran start rule~~ | Decided: keep as-is (§9.7) |
| E6 | Apply the same type guard to the read path (`instrumentManager_readRuntimeByte()` and its callers) in the mismatch window? | Yes, at P5-0 (small) |
| E7 | Katran fails its device gate G-CPU4 (§9.3e): schedule a saving of about 300–400 cycles a block (the S103/S105 drop ladder) | Price at P5-0 |
| E8 | A host law for G2 (a descriptor from another type's table is refused; an Advanced runtime accepts its Basic rows) by extracting `writeRuntimeInternal()`'s guard into a small helper (L14) | Yes, at P5-0 |

### 10.5 Statements made out of date by §9 (for the user to act on)

- `MEMORY.md` §DSP or §Scene/Bank: a new binding rule candidate. A descriptor write and a
  modulation resolution must use the slot's **runtime** type (`instrumentManager_slotType()`),
  never the Scene image's type alone (G1/G2).
- `MEMORY.md` §Failed Approaches:
  - a fault record in SRAM2 `.devwdg_noinit` does not survive a reset on this device; the
    backup SRAM at `0x40024000` does;
  - `RCC_CSR` reads 0 at application start;
  - the trace cannot show events after a Scene change until AutoSave finishes
    (`filesystem_coreSavePending()` gate).
- `MEMORY.md` §Open Items: the Scene-change crash (fixed in the tree; **confirmed on the
  device 2026-11-30**, §9.9, so it is a closed item, not an open one); the Katran G-CPU4
  failure (E7), which the confirming run's 100–105 % block maxima show again.
- `MEMORY.md` §DSP / §Open Items flash and ITCM figures: the production tree measures
  716,328 / 753,664 B (headroom 37,336 B) and ITCM 15,424 B (2026-11-30 rebuild).
- `INSTRUMENTS_DSP_REFERENCE.md` / `MODULE_INTERCHANGE_SPEC.md` (InstrumentManager): G1 and G2,
  and that a refused Morph or apply write is re-applied at the slot's reset.
- `PRESET_*` / Morph documentation (wherever `presetMorph_tick()` is described): it writes the
  active Scene's image type, which G2 now filters against the runtime type.

---

## Appendix A — The diagnostic image's complete source (image 6)

Apply to the tree as it stood at the end of this session (P4 + P4-6 + G1 + G2).
1. Add the new file `diag_capture.h` at the repository root of a **scratch copy**, never in the
   tree.
2. Apply the patch below to the scratch copy's `main.c`, `Core/DSP/Instruments/InstrumentManager.c`
   and `Core/DSPAudio/mixer.c`.
3. `make all && make img`. The scratch copy needs the whole tree except `.git`, `SD_CARD_*` and
   `build/`; at least `tools/diagnostic_tools/` and `tools/build_lxrv2_img.py` are used by the
   build.
4. Verify that vector 3 = `HardFault_Handler` and vector 12 = `DebugMon_Handler`:
   `arm-none-eabi-objdump -s --start-address=0x0800800c --stop-address=0x08008010` and
   `--start-address=0x08008030 --stop-address=0x08008034` on `build/lxr02.elf`, each against
   `arm-none-eabi-nm`.

Note for the naked handlers: they load `diag_regs` with `movw`/`movt`. A literal
`ldr r2, =diag_regs` fails to assemble ("offset out of range") in a naked function.

### A.1 `diag_capture.h`

```c
/*
 * DIAGNOSTIC (S106 Scene-change crash hunt; scratch image only, never in the
 * tree). One capsule in the 4 KB backup SRAM (0x40024000), kept across the
 * software reset: written by the HardFault handler (kind 1) or by the DWT
 * write-watch on a Tetrakt slot's `line` pointer (DebugMonitor, kind 2).
 * Copied to diag_seen[] at boot and re-recorded to the trace every probe
 * window (stage 'Z', flags 0x40 + word index).
 */
#ifndef DIAG_CAPTURE_H_
#define DIAG_CAPTURE_H_
#include <stdint.h>
#define DIAG_WORDS        56u
#define DIAG_MAGIC        0x44494147u   /* "DIAG" */
#define DIAG_CAPSULE      ((volatile uint32_t *)0x40024000u)
/* word map */
#define DW_MAGIC 0u
#define DW_KIND  1u     /* 1 HardFault, 2 watch hit */
#define DW_EXCRET 2u
#define DW_SP    3u
#define DW_R0    4u     /* r0 r1 r2 r3 r12 lr pc xpsr: 4..11 */
#define DW_CFSR  12u
#define DW_HFSR  13u
#define DW_DFSR  14u
#define DW_BFAR  15u
#define DW_MMFAR 16u
#define DW_MATCH 17u    /* bit k: DWT comparator k matched */
#define DW_WADDR 18u    /* 18..21 the watched addresses */
#define DW_WVAL  22u    /* 22..25 the value at each now */
#define DW_TYPES 26u    /* runtime types, 4 bits a slot */
#define DW_SCENE 27u    /* active Scene at the last arm */
#define DW_TICK  28u
#define DW_R4    29u    /* r4..r11: 29..36 */
#define DW_STACK 37u    /* 16 words of the interrupted stack above the frame: 37..52 */
#define DW_CAPTRIPS 53u
#define DW_ARMS  54u    /* how many times the watch was armed */
#define DW_ARMED 55u    /* comparators armed at the event (bit k) */
extern volatile uint32_t diag_seen[DIAG_WORDS];
extern volatile uint32_t diag_resetCause;
extern volatile uint32_t diag_capTrips;
extern volatile uint32_t diag_watchAddr[4];
extern volatile uint32_t diag_watchArms;
extern volatile uint32_t diag_watchArmed;
extern volatile uint32_t diag_watchTypes;
extern volatile uint32_t diag_watchScene;
void diag_bootCapture(void);
void diag_watchDisarmAll(void);
void diag_watchSet(uint8_t k, uint32_t addr);
#endif
```

### A.2 The patch (unified diff against the tree)

```diff
--- main.c	2026-11-29 13:18:03
+++ diag/main.c	2026-11-29 21:37:32
@@ -35,6 +35,7 @@
  */
 
 #include "config.h"
+#include "diag_capture.h"   /* DIAGNOSTIC */
 #include "clocks.h"
 #include "AudioCodecManager.h"
 #include "mixer.h"
@@ -180,6 +181,135 @@
     return old;
 }
 
+/*
+ * DIAGNOSTIC (scratch only). See diag_capture.h.
+ */
+volatile uint32_t diag_seen[DIAG_WORDS];
+volatile uint32_t diag_resetCause;
+volatile uint32_t diag_capTrips;
+volatile uint32_t diag_watchAddr[4];
+volatile uint32_t diag_watchArms;
+volatile uint32_t diag_watchArmed;
+volatile uint32_t diag_watchTypes;
+volatile uint32_t diag_watchScene;
+volatile uint32_t diag_regs[8];          /* r4..r11 saved by the naked entry */
+#define DWT_COMP(k)  (*(volatile uint32_t *)(0xE0001020u + 16u * (k)))
+#define DWT_MASK(k)  (*(volatile uint32_t *)(0xE0001024u + 16u * (k)))
+#define DWT_FUNC(k)  (*(volatile uint32_t *)(0xE0001028u + 16u * (k)))
+void diag_watchDisarmAll(void)
+{
+    for (uint32_t k = 0u; k < 4u; k++) {
+        DWT_FUNC(k) = 0u;
+        diag_watchAddr[k] = 0u;
+    }
+    diag_watchArmed = 0u;
+}
+void diag_watchSet(uint8_t k, uint32_t addr)
+{
+    if (k >= 4u)
+        return;
+    (void)DWT_FUNC(k);               /* clear MATCHED */
+    DWT_COMP(k) = addr & ~3u;
+    DWT_MASK(k) = 2u;                /* the 4-byte word */
+    DWT_FUNC(k) = 6u;                /* watchpoint on write -> DebugMonitor */
+    diag_watchAddr[k] = addr;
+    diag_watchArmed |= (1u << k);
+}
+__attribute__((used, noinline, externally_visible))
+void diag_captureC(uint32_t *frame, uint32_t exc_return, uint32_t kind)
+{
+    volatile uint32_t *const c = DIAG_CAPSULE;
+    uint32_t k;
+    const uint32_t *above;
+
+    if (c[DW_MAGIC] != DIAG_MAGIC) {     /* keep the first event of a session */
+        for (k = 0u; k < DIAG_WORDS; k++)
+            c[k] = 0u;
+        c[DW_KIND] = kind;
+        c[DW_EXCRET] = exc_return;
+        c[DW_SP] = (uint32_t)frame;
+        for (k = 0u; k < 8u; k++)
+            c[DW_R0 + k] = frame[k];
+        c[DW_CFSR]  = *(volatile uint32_t *)0xE000ED28u;
+        c[DW_HFSR]  = *(volatile uint32_t *)0xE000ED2Cu;
+        c[DW_DFSR]  = *(volatile uint32_t *)0xE000ED30u;
+        c[DW_BFAR]  = *(volatile uint32_t *)0xE000ED38u;
+        c[DW_MMFAR] = *(volatile uint32_t *)0xE000ED34u;
+        for (k = 0u; k < 4u; k++) {
+            if (DWT_FUNC(k) & (1u << 24))
+                c[DW_MATCH] |= (1u << k);
+            c[DW_WADDR + k] = diag_watchAddr[k];
+            c[DW_WVAL + k] = diag_watchAddr[k]
+                ? *(volatile uint32_t *)(diag_watchAddr[k] & ~3u) : 0u;
+        }
+        c[DW_TYPES] = diag_watchTypes;
+        c[DW_SCENE] = diag_watchScene;
+        c[DW_TICK]  = (uint32_t)time_sysTick;
+        for (k = 0u; k < 8u; k++)
+            c[DW_R4 + k] = diag_regs[k];
+        /* the interrupted stack above the frame (26 words with FP state) */
+        above = frame + (((exc_return & 0x10u) != 0u) ? 8u : 26u);
+        if ((uint32_t)above >= 0x2007C000u && (uint32_t)above + 64u <= 0x20080000u)
+            for (k = 0u; k < 16u; k++)
+                c[DW_STACK + k] = above[k];
+        c[DW_CAPTRIPS] = diag_capTrips;
+        c[DW_ARMS] = diag_watchArms;
+        c[DW_ARMED] = diag_watchArmed;
+        c[DW_MAGIC] = DIAG_MAGIC;
+    }
+    __asm volatile("dsb");
+    *(volatile uint32_t *)0xE000ED0Cu = 0x05FA0004u;     /* AIRCR SYSRESETREQ */
+    for (;;) { }
+}
+__attribute__((naked)) void HardFault_Handler(void)
+{
+    __asm volatile(
+        "movw r2, #:lower16:diag_regs \n"
+        "movt r2, #:upper16:diag_regs \n"
+        "stmia r2, {r4-r11}   \n"
+        "tst lr, #4           \n"
+        "ite eq               \n"
+        "mrseq r0, msp        \n"
+        "mrsne r0, psp        \n"
+        "mov r1, lr           \n"
+        "movs r2, #1          \n"
+        "b diag_captureC      \n");
+}
+__attribute__((naked)) void DebugMon_Handler(void)
+{
+    __asm volatile(
+        "movw r2, #:lower16:diag_regs \n"
+        "movt r2, #:upper16:diag_regs \n"
+        "stmia r2, {r4-r11}   \n"
+        "tst lr, #4           \n"
+        "ite eq               \n"
+        "mrseq r0, msp        \n"
+        "mrsne r0, psp        \n"
+        "mov r1, lr           \n"
+        "movs r2, #2          \n"
+        "b diag_captureC      \n");
+}
+void diag_bootCapture(void)
+{
+    volatile uint32_t *const c = DIAG_CAPSULE;
+
+    *(volatile uint32_t *)0x40023840u |= (1u << 28);    /* RCC_APB1ENR PWREN */
+    (void)*(volatile uint32_t *)0x40023840u;
+    *(volatile uint32_t *)0x40007000u |= (1u << 8);     /* PWR_CR1 DBP */
+    *(volatile uint32_t *)0x40023830u |= (1u << 18);    /* RCC_AHB1ENR BKPSRAMEN */
+    (void)*(volatile uint32_t *)0x40023830u;
+    diag_resetCause = *(volatile uint32_t *)0x40023874u; /* RCC_CSR */
+    *(volatile uint32_t *)0x40023874u |= (1u << 24);    /* RMVF */
+    for (uint32_t i = 0u; i < DIAG_WORDS; i++)
+        diag_seen[i] = c[i];
+    c[DW_MAGIC] = 0u;                                    /* consumed */
+    /* the DWT watch: trace on, unlock, monitor mode, DebugMon priority 0 */
+    *(volatile uint32_t *)0xE000EDFCu |= (1u << 24) | (1u << 16);  /* DEMCR TRCENA MON_EN */
+    *(volatile uint32_t *)0xE0001FB0u = 0xC5ACCE55u;    /* DWT_LAR */
+    *(volatile uint8_t *)0xE000ED20u = 0u;              /* SHPR3 PRI_12 DebugMonitor */
+    diag_watchDisarmAll();
+}
+
 static void audio_check_and_render(void)
 {
     /*
@@ -204,7 +334,9 @@
     ** legacy DSP advances in OUTPUT_DMA_SIZE chunks. This keeps EG/LFO/control
     ** cadence aligned with LXR-master even though the F765 codec queue presents
     ** one complete AUDIO_DMA_FRAMES buffer to the I2S DMA layer. */
-    while (audioCodec_queueFreeSlots() > 0) {
+    /* DIAGNOSTIC: at most four DMA halves per call (see diag_capture.h) */
+    uint8_t diag_renders = 0u;
+    while (audioCodec_queueFreeSlots() > 0 && diag_renders++ < 4u) {
         sample_mx_t *buf  = audioCodec_getRenderBuffer();
         sample_mx_t *buf2 = audioCodec_getRenderBuffer2();
 
@@ -237,6 +369,8 @@
          */
         timebase_serviceFrontPanelInput();
     }
+    if (diag_renders > 4u)
+        diag_capTrips++;
 }
 
 /*
@@ -611,6 +745,7 @@
     EXTI_IMR = 0x00000000UL;
 
     sysclk_init();
+    diag_bootCapture();   /* DIAGNOSTIC */
     SCB_VTOR = APP_FLASH_ORIGIN;
     __asm volatile("cpsie i" ::: "memory");
     time_initSysTick();
--- Core/DSP/Instruments/InstrumentManager.c	2026-11-29 21:33:29
+++ diag/Core/DSP/Instruments/InstrumentManager.c	2026-11-29 21:37:32
@@ -1,4 +1,5 @@
 #include "InstrumentManager.h"
+#include "diag_capture.h"   /* DIAGNOSTIC */
 #include "DrumParameters.h"
 #include "SnareParameters.h"
 #include "CymbalParameters.h"
@@ -2109,8 +2110,27 @@
     }
 }
 
+
+/* DIAGNOSTIC: watch every Tetrakt slot's `line` (up to four comparators). */
+static void diag_watchArmAll(void)
+{
+    uint8_t k = 0u;
+    uint32_t types = 0u;
+
+    diag_watchDisarmAll();
+    for (uint8_t slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
+        types |= ((uint32_t)runtime_slot_type[slot] & 15u) << (4u * slot);
+        if (runtime_slot_type[slot] == INSTRUMENT_TYPE_TKT && k < 4u)
+            diag_watchSet(k++, (uint32_t)&runtime_slots[slot].tetrakt.line);
+    }
+    diag_watchTypes = types;
+    diag_watchScene = scene_getActiveIndex();
+    diag_watchArms++;
+}
+
 void instrumentManager_runtimeInit(void)
 {
+    diag_watchDisarmAll();   /* DIAGNOSTIC */
     uint8_t slot;
 
     /*
@@ -2219,6 +2239,7 @@
         /* S099 P1: the mixer's right-block pointer for the new type */
         instrumentManager_slotRightUpdate(slot);
     }
+    diag_watchArmAll();   /* DIAGNOSTIC */
 }
 
 uint8_t instrumentManager_ampEnvelopeQuiet(uint8_t slot)
@@ -2530,6 +2551,7 @@
 
     if (slot >= INSTRUMENT_SLOT_COUNT)
         return;
+    diag_watchDisarmAll();   /* DIAGNOSTIC: the legitimate writes follow */
     incoming = scene_instrumentSlotConst(scene_index, slot);
     memset(&runtime_slots[slot], 0, sizeof(runtime_slots[slot]));
     runtime_slot_type[slot] =
@@ -2587,6 +2609,7 @@
     instrumentManager_overlayClearSlot(slot);
     /* S099 P1: the mixer's right-block pointer for the incoming type */
     instrumentManager_slotRightUpdate(slot);
+    diag_watchArmAll();   /* DIAGNOSTIC */
 }
 
 void instrumentManager_resetRuntimeSlot(uint8_t slot)
--- Core/DSPAudio/mixer.c	2026-11-22 15:17:32
+++ diag/Core/DSPAudio/mixer.c	2026-11-29 21:37:32
@@ -64,6 +64,7 @@
 #include "BusCompressor.h"
 #if DEV_MODE_LOGGING
 #include "AutosaveTrace.h"
+#include "diag_capture.h"   /* DIAGNOSTIC */
 #endif
 // TODO DSP_PORT
 // #include "../Hardware/TriggerOut.h"
@@ -1349,6 +1350,18 @@
 #endif
 	if (++mixer_probe_blocks < MIXER_PROBE_WINDOW)
 		return;
+	/* DIAGNOSTIC: every window (about 1.49 s): the reset cause, the live
+	 * watch state, and the capsule the last reset left (flags 0x40 + word) */
+	autosaveTrace_record((autosave_trace_stage_t)'Z', 0x30u, diag_resetCause);
+	autosaveTrace_record((autosave_trace_stage_t)'Z', 0x31u, diag_watchArms);
+	autosaveTrace_record((autosave_trace_stage_t)'Z', 0x32u, diag_watchArmed);
+	autosaveTrace_record((autosave_trace_stage_t)'Z', 0x33u, diag_watchAddr[0]);
+	autosaveTrace_record((autosave_trace_stage_t)'Z', 0x34u, diag_watchTypes);
+	autosaveTrace_record((autosave_trace_stage_t)'Z', 0x35u, diag_capTrips);
+	if (diag_seen[DW_MAGIC] == DIAG_MAGIC)
+		for (uint8_t i = 0u; i < DIAG_WORDS; i++)
+			autosaveTrace_record((autosave_trace_stage_t)'Z',
+			                     (uint8_t)(0x40u + i), diag_seen[i]);
 	for (uint8_t slot = 0u; slot < 6u; slot++) {
 		autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE,
 				(uint8_t)(slot | ((uint8_t)instrumentManager_runtimeType(slot) << 3)),
```

---

## Appendix B — Decoding the diagnostic records

### B.1 New records only

`asavetrc.bin` is appended across boots. Each record is 8 bytes: stage (1), flags (1), tick16
(2, LE), value32 (4, LE). Take the bytes past the previous card copy's file length, and split
sessions at stage `'m'` records (the MIDI Learn load at each boot).

### B.2 The script used in this session

Set `NEW` and `OLD` to the new and the previous card folders.

```python
import struct
NEW, OLD = 'SD_CARD_106_P4_4', 'SD_CARD_106_P4_3'
d = open(NEW + '/asavetrc.bin', 'rb').read()
o = len(open(OLD + '/asavetrc.bin', 'rb').read())
n = d[o:]
recs = [(n[i], n[i+1], struct.unpack('<H', n[i+2:i+4])[0], struct.unpack('<I', n[i+4:i+8])[0])
        for i in range(0, len(n) - 7, 8)]
boots = [i for i, r in enumerate(recs) if r[0] == ord('m')] + [len(recs)]
names = (['magic','kind','excret','sp','r0','r1','r2','r3','r12','lr','pc','xpsr','CFSR','HFSR',
          'DFSR','BFAR','MMFAR','match','waddr0','waddr1','waddr2','waddr3','wval0','wval1',
          'wval2','wval3','types','scene','tick'] + ['r%d' % i for i in range(4, 12)] +
         ['stk%d' % i for i in range(16)] + ['captrips','arms','armed'])
for s in range(len(boots) - 1):
    seg = recs[boots[s]:boots[s+1]]
    z = {}
    for st, f, t, v in seg:
        if st == ord('Z'):
            z[f] = v
    print('session', s, 'records', len(seg), 'end tick', seg[-1][2],
          'resetCause', hex(z.get(0x30, 0)), 'arms', z.get(0x31), 'armed', hex(z.get(0x32, 0)))
    if z.get(0x40) == 0x44494147:          # "DIAG": a capture came through the reset
        for i, nm in enumerate(names):
            print('   %-8s %08x' % (nm, z.get(0x40 + i, 0)))
```

The capture is reported in the session **after** the one that crashed.

### B.3 Field offsets, kind, types and addresses

- **Slot types** (`types` word): 4 bits a slot, slot 0 lowest. DRM 0, SNR 1, CYM 2, HAT 3, ALK 4,
  COL 5, TKT 6, CLX 7, ALX 8, KAT 9 (`InstrumentManager.h:64–155`).
- **Kind:** 1 HardFault, 2 watch hit. DFSR bit 2 (DWTTRAP) confirms a watch hit. CFSR bit 9
  PRECISERR + bit 15 BFARVALID means BFAR holds the faulting address.
- **The PC on a watch hit** is a few instructions after the store: DWT watchpoints are
  asynchronous. The function is still right; LR and the stack words give the callers.
- **Field offsets of any voice:** compile a file that defines one instance of each voice type
  with `arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -O0 -g
  -std=gnu11` plus every `-I` from the `Makefile`. Read each `DW_TAG_member`'s
  `DW_AT_data_member_location` from `arm-none-eabi-objdump --dwarf=info`. In zsh, expand the
  include list with `${=INC}`.
- **Slot base addresses:** `runtime_slots` from `arm-none-eabi-nm` + slot × 1,264
  (`INSTRUMENT_RUNTIME_SLOT_BYTES`).
