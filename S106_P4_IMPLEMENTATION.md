# S106 P4 — The sustain, legato and release step specials: implementation schedule

**Date:** 2026-11-29. **Branch:** `dev-ph7-alkaline`. **Base tree:** `adfdb720` (tracked source
identical to `1d2e42ca`; the later commits add only planning documents). Every line number
below is for that clean tree.
**Status:** schedule. No source is changed by this document. The design is
`S106_P4_SUS_LEG_REL.md` revision 2 (every question answered, Q1–Q26).

**Decisions in force:** the plan's D1–D8, its §13 answers Q1–Q26, its corrections C1–C6, and
RAM approved at +25 B (Q16, row L 0 B by Q22). §0.4 lists the decisions this dive had to make
where the plan was silent or the code forced a choice. **Please confirm them**, SD3 and SD4
above all.

---

## 0. How to use this schedule

### 0.1 Conventions

- **Line numbers** are for the clean tree at `adfdb720`. Every entry also quotes an anchor (a
  line to search for), because earlier edits in the same file shift the numbers. **Within one
  file, apply entries bottom-up** (highest line first), or find each anchor by text.
- **Action:** **Add** (new code at the place named), **Modify** (replace the quoted lines with
  the new form shown), **Remove** (delete the quoted range), **New file**.
- **Comment blocks:** every change carries one, paste-ready, as documentation beside the code.
  A comment never cites a schedule entry ID (C-3, T-12 …). It may cite the session
  (`S106 P4`) and the plan's sections and questions as "S106 P4 plan §4.7" or "(Q23)".
- **Code** is complete where it is new. For a Modify, the entry shows the new form of the lines
  it replaces.
- **Indentation** follows the function being edited. `sequencer.c` mixes four-space bodies
  (`seq_lenStart()`, `seq_rollBegin()`) with tab bodies (`seq_advanceTrackStep()`,
  `seq_fireDeferred()`); each entry says which.
- **No entry edits `MEMORY.md` or `knowledge_files/`.** §8 lists the statements made out of
  date.

### 0.2 Order of work (each step: build, host tests, gates; then the next)

| Step | Entries | What it does | Visible to you |
|---|---|---|---|
| P4-0 | B-1 | Baseline before any edit | — |
| P4-1 | C-1 .. C-8 | Roll value classes; the five rate tests; the trigger dispatch moves into two extractable helpers. Values 10..13 are not yet settable | nothing |
| P4-2 | T-1 .. T-23 | Trigger flags (`layers` bits 6/7), Colloid legato and open gate, the `rel` window, the hold mask, stop / once-stop / mute release; then the four names, the clamp at 13 and the `rlt` / `len` labels | the four values, working; the new labels |
| P4-3 | S-1 .. S-15 | The sustain-mode mask: field, PAT4 byte 6, shared header reader, copy, identity, init, Pattern copy/clear, setter/getter, `PAR_TRACK_SUSTAIN` and its mirror | nothing |
| P4-4 | R-1 .. R-24 | Live record in sustain mode (R1–R5), the held-key count, the release entry with source and age, the amp-stage read; then the third track-settings screen | the `sus` setting and recording |
| P4-5 | K-1 .. K-8 | The key hold (Q12) with the release ordering rule (plan §5.9) | held live notes |

**After each step** (§0.6 makes each item a stop condition):
- `make all && make img` (the Makefile runs `link_budget.py` at the end);
- `make -C tools/dsp_test -k all`: only the known failures may remain (B-1 records them:
  `voice_control` 14, `alkaline` AL-OD0, and `colloid` CO-PWG on the runs where it trips);
  it rewrites the tracked outputs under `tools/dsp_test/build/` (460 tracked files), as
  every earlier session's runs did;
- from P4-0 on, `make -C tools/midi_test run` passes. **Note:** that Makefile writes its
  binaries and break copies into `tools/midi_test/`, where they are tracked files
  (`git ls-files tools/midi_test`). Rebuilding them changes those tracked files; that is the
  existing practice, and committing them is your decision;
- the step's own host laws (each step's last entry), written in that step, passing, with each
  break proof caught;
- the ELF gates of B-1 (`elf_p4_check`, `elf_s099_check`, the body compare of the four
  symbols) against the step's expectation in §7.1;
- the step's flash, ITCM and SRAM1 `.bss` / `.data` from `link_budget.py` and
  `arm-none-eabi-size -A build/lxr02.elf`, recorded as a delta from the previous step in
  `S106_P4_NOTES.md` (§0.6 R7). Never record them in this schedule.

### 0.3 RAM (approved, Q16)

| Row | Owner | Region | Bytes | Object | Entry |
|---|---|---|---:|---|---|
| P | `PatternData.c` | SRAM1 `.bss` | +17 | `pat_scene_region_t.track_sustain_mode`: 1 B in each of `pat_regions[16]` and `pat_background_region` (region 10,528 → 10,529 B) | S-2 |
| H | `sequencer.c` | SRAM1 `.bss` | +1 | `seq_susHoldMask` | T-2 |
| N | `MidiNoteModes.c` | SRAM1 `.bss` | +7 | `midiNoteMode_held[7]` | R-12 |
| L | `LiveRecord.c` | — | 0 | the hold lives in the existing 8 B `liveRec_roll[]` slot (Q22) | R-2 |
| | | **Total** | **+25** | plus section padding, measured | |

Stack-only growth (no RAM row): `liveRec_trigger_t` +1 B (`keyFlags`, R-1); the decision
helper's in/out structs (11 B + 9 B, on the release path's stack, R-3).

### 0.4 Schedule decisions needing your confirmation

| # | Decision | Why the dive made it |
|---|---|---|
| SD1 | **`seq_susHoldMask` is not cleared at Scene or track changes.** Plan §5.5 listed "the per-track and whole-Scene change paths" among its clears. | Every first trigger of a track rewrites the bit (`seq_triggerVoiceEx()` clears it, `seq_firePlainStep()` sets it for `sus`/`s-l`). After a Scene change either the new Scene's first step triggers (and rewrites the bit) or `Colloid_changeDecide()` releases the note (`ColloidVoice.c:2297`). A bit left set then only sends a release to a gate that is already closed. 0 B and no TIM3 change at the four Scene-change sites. |
| SD2 | **An overlay gesture's key-up requests a release on a Colloid in sustain mode for every gesture type, rolls included.** A live overlay roll's last hit is then cut at the key-up instead of ringing its one-step gate. Sustain mode off: unchanged. | The key hold needs no per-track state (plan §5.5): eligibility (sustain mode on, a Colloid) is tested again at the key-up. A gesture that started as a held single and was switched to a roll by BAR/CC2 still holds the single's open gate, so a "rolls never release" rule would leave that note stuck. A recorded roll already ends at the release point in playback (`liveRec_endRoll()`), so live now matches it. |
| SD3 | **A Colloid applies legato only while its note sounds** (amp envelope in attack, decay or sustain: `Colloid_isSounding()`). A `leg` or `s-l` trigger on a silent or releasing voice restarts like a plain trigger. | Without it, a `leg` step placed after silence (an idle envelope) would never sound: skipping the attack leaves the envelope idle. It is the same "sounding" test R2 uses to record `s-l` (plan §4.7), defined once in `ColloidVoice.c` (T-14, T-15). |
| SD4 | **Switching a track's sustain mode `off` releases a Colloid note held on that track** (the `sus` cell commit calls `seq_keyHoldEnd()`). | Key-hold eligibility is re-tested at the key-up (SD2). A key still down when you turn the mode off would otherwise never get its release, and stop does not end key holds (C6). |
| SD5 | **HT3 and HT7 are new host modules**, `im_trigger` and `vc_strip`, not extensions of `instrument_manager` and `voice_control`. | `instrument_manager` tests the descriptor gate with a header set that conflicts with the trigger funnel's stubs. `voice_control` fails 14 laws at the base, so new laws in it could not be seen passing. |
| SD6 | **The R1 time test measures master ticks from a 16-bit placed start tick stored in the hold slot's `vel`/`hits` bytes.** | One test for every track and play mode. The boundary ring reaches only `rtk` and live-held tracks (C2). `liveRec_layerTick[]` already uses 16-bit master-tick stamps the same way (`LiveRecord.c:1187–1199`). A hold of 65,536 ticks or more (5.7 min at 120 BPM, 1/16) can alias in the release's duration test (§6.2 risk K4). |
| SD7 | **Q23's "next step" is the next step in forward order: `(latest step + 1) mod length`**, whatever the play mode. | `rev`, `pip` and `rnd` have no defined "next step" at record time. The recorded positions are step indices, as every live-record write is. |
| SD8 | **A `rel` on an empty step does not fire a still-pending deferral from the step before.** A previous `sus` trigger deferred past the boundary then fires after the `rel` window opened, and its open gate replaces the window. | The S081 P1B item 23 rule fires a pending deferral early only when the new step queues automation, so long delays are not shortened (`sequencer.c:3998–4014`). The case needs a deferral longer than one step (shuffle plus 99 % micro-timing); listed as risk K1. |
| SD9 | **The trigger flag macros are `SEQ_TRIG_HOLD` 0x40, `SEQ_TRIG_LEGATO` 0x80 and `SEQ_TRIG_LAYER_MASK` 0x0F, in `sequencer.h`.** | `InstrumentManager.c` includes `sequencer.h` but not `MidiVoiceControl.h` (§1 of the dive); every producer and the funnel see `sequencer.h`. |
| SD10 | **`midiNoteMode_noteOff()` gains an `ageUs` argument; its four callers pass it** (`MidiNotes.c:116` Omni release-all 0, `:175` the received note-off's age, `buttonHandler.c:1595` and `:1742` chromatic key-ups 0). | Q8: a release is placed like a hit, with the MIDI arrival-time correction. The plan named two call sites; the tree has four. |
| SD11 | **The amp-stage accessor returns "sounding" (1/0), not the stage:** `instrumentManager_colloidAmpSounding(track)`. | Its only readers ask "attack, decay or sustain?". The COL_EG stage numbers then stay inside the Colloid (`ColloidVoice.h:261–265`). |

### 0.5 Corrections to the plan found in the dive

| Plan | Code | Schedule |
|---|---|---|
| §5.6: the PAT4 shared reader decodes the track-header loop | All three readers also set `pattern_change_bar` / `pattern_next` from bytes 32/33 identically (`filesystem.c:14344–14345`, `:16584–16585`, `:32593–32594`) | The helper takes those two bytes too (S-8) |
| §5.6: the region copy is one site | There are two whole-region copies: `pat_rawRegionCopyBody()` (`PatternData.c:2362`) field by field, and `pat_snapshotScene()` (`:115–121`) by `memcpy` | Only the first needs a line; the `memcpy` carries the byte (S-4) |
| §5.2 / §5.7: `seq_triggerVoice()` is the only producer that needs flags | The flam main fires in TIM3 from `seq_liveLayers[]` (`sequencer.c:6909–6915`) | The key hold's flag rides in that byte for a Colloid flam, and the flam branch masks the layer bits (K-6) |
| §5.7: `liveRec_rollRelease()` "becomes" the gesture-release entry | It has four callers in `buttonHandler.c` (`:1171`, `:1273`, `:1362`) and one in `liveRec_rollRateChange()` | `liveRec_gestureRelease(track, source, ageUs)` is the one implementation; `liveRec_rollRelease(track)` stays as its overlay wrapper, so the callers do not change (R-9) |
| §5.7: placement "like a hit" | The hit placement (arrival age, quantise switch, `seq_placeFromSnapshot()`) is inline in `liveRec_triggerIn()` (`LiveRecord.c:1438–1495`) | It moves into `liveRec_placeCapture()`, which the hit and the release both call; the hit's behaviour is unchanged (R-4) |
| §4.7 R1–R5 are decided "in one pure helper" | R3c's "the `rel` step holds a trigger" needs a Pattern read after the release position is final | Two pure helpers: `liveRec_holdRelPos()` (Q23 and the delay-0 rule) and `liveRec_holdDecide()`; the caller reads the trigger bit between them (R-3, R-9) |
| §6.4 HT4 includes the §5.9 strip law | The strip is `voiceControl_stripHold()` in `MidiVoiceControl.c`; the note mode only calls `seq_keyHoldEnd()` | The strip law is HT7 (`vc_strip`); the strip-or-release choice is HT1 (KH laws); HT4 keeps the count and its break "drop the decrement" |
| §2.4: "Only a Colloid acts on it" (the release request) | Unchanged, but a release applied from the main loop needs the Colloid entry point there: `Colloid_gateRelease()` is a main-loop/render-context call (`ColloidVoice.c:2271`) | The §5.9 apply is `instrumentManager_applyPendingRelease()` (K-2), called from the main loop only |

### 0.6 Rules for the implementer (binding for this schedule)

- **R1 — No step without its gates.** A step is done only when everything in §0.2's "After
  each step" list passes, including that step's host laws and break proofs. If a gate fails,
  stop and report; never carry a failing or unwritten gate to the next step.
- **R2 — Tests exercise the firmware.** The code under test is always the firmware's own
  text: extracted at build time with `tools/dsp_test/extract.py` (`--func`, `--object`,
  `--typedef`, `--macro`, `--body`), or compiled from the source with a host-test include
  switch (`MIDI_NOTEMODE_HOST_TEST`). Hand-written stand-ins provide only dependencies (other
  modules' functions, platform intrinsics such as `__get_PRIMASK()`, and state the extracted
  functions read). A test never hand-copies a function, macro, table or type that belongs to
  the change under test. A break proof seds the extracted firmware text under `build/` (or a
  copy of the source file, as `notemode_break_hold` does) and must fail a named law, with a
  `grep` proving the sed applied.
- **R3 — Only the listed changes.** Change only what an entry names. If the build forces
  anything else (a static assert, a size, a new include, a warning that `-Werror` would turn
  into an error), stop and report it with its byte cost.
- **R4 — RAM.** After steps P4-2, P4-3, P4-4 and P4-5, compare the `.bss` + `.data` delta from
  B-1 with §0.3, using `arm-none-eabi-nm -S` symbol sizes. Any object not in §0.3, or any row
  more than 8 B over, stops the work for sign-off.
- **R5 — Flash.** The approved lines (Q16), cumulative and linked, against B-1: P4-1 +400,
  P4-2 +1,100, P4-3 +1,600, P4-4 +3,600, P4-5 +4,000, and the total within +4,500. Above a
  line, stop and report the per-symbol difference (`arm-none-eabi-nm -S --size-sort`, base
  vs now).
- **R6 — Shapes that move LTO inlining.** Do not convert an existing dispatch, ternary or call
  shape into another form unless an entry shows the new form. After every step,
  `arm-none-eabi-nm -S build/lxr02.elf` is compared with B-1's symbol list; a symbol that
  appears, disappears, or changes size by more than 256 B outside the entries' own functions
  is reported with its cause.
- **R7 — Notes go elsewhere.** Implementation notes, measurements and deviations go to
  `S106_P4_NOTES.md` (new, repository root, approved Q20). This schedule is not edited during
  implementation.
- **R8 — Exit report.** State each gate's result as measured: suite failures by name, each
  loop-gate line, each body-compare line, flash, ITCM, `.bss`, `.data`. Never report "gates
  pass" without the numbers.

### 0.7 What was verified while writing this schedule

- **Read in the tree at `adfdb720`:** every file, line number, anchor, function, macro,
  include chain, Makefile rule and tool option this schedule cites (`extract.py` selectors and
  their output order; `elf_symdump.py --compare` takes two files).
- **Host-compiled in the scratchpad (`cc -Wall -Wextra`), the schedule's own text:**
  - the sequencer code of C-5 (`seq_fireStepTrigger()`), T-3 .. T-6 and K-3, with stand-ins,
    against RC-1 .. RC-9 and KH-1 .. KH-3: 0 failures;
  - the LiveRecord helpers of R-3 against LH-1 .. LH-15: 0 failures.
- **Applied in a temporary git worktree (removed afterwards; your tree is untouched):** T-14,
  T-15 and HT2's laws and break. `make -C tools/dsp_test colloid`: every group 0 failures,
  CO-LEG and CO-HOLD included, every break caught including `colloid_break_leg`. CO-PWG stays
  clean only when the new laws run after the existing ones (T-22 says so).
- **Not compiled:** the firmware with every entry applied; the integration entries in
  LiveRecord (R-4 .. R-9), MidiNoteModes, buttonHandler, the menu and filesystem; the new host
  Makefile rules other than the `colloid` break. The step gates cover them.

---

## B. Baseline (step P4-0)

### B-1 — record the baseline — **no code**

Run 2's untracked leftovers (`Core/Bank/Scene/Pattern/GeneratorEngine.c/.h`,
`Core/Menu/menuGenerator.c/.h`, the five `tools/dsp_test/modules/` tests, `gen_host.h`, their
build outputs, `tools/dsp_test/baselines/s106p1/`) stay where they are (Q26). Neither Makefile
lists them (`Makefile` source lists are explicit; host `all` is `tools/dsp_test/Makefile:66`),
and no tracked file includes them, so they do not enter any build below.

```
make all && make img            # link_budget.py runs at the end
mkdir -p tools/dsp_test/baselines/s106p4
make -C tools/dsp_test elf_p4_snapshot   P4BASE=baselines/s106p4/p4base
make -C tools/dsp_test elf_s099_snapshot S099BASE=baselines/s106p4/engines
python3 tools/dsp_test/elf_symdump.py --elf build/lxr02.elf \
    --sym TIM3_IRQHandler --sym audio_check_and_render \
    --sym voiceControl_processPending --sym mixer_calcNextSampleBlock \
    --out tools/dsp_test/baselines/s106p4/bodies.txt
make -C tools/dsp_test -k all > tools/dsp_test/baselines/s106p4/host_suite.txt 2>&1
make -C tools/midi_test run   > tools/dsp_test/baselines/s106p4/midi_suite.txt 2>&1
arm-none-eabi-size -A build/lxr02.elf > tools/dsp_test/baselines/s106p4/sections.txt
arm-none-eabi-nm -S --size-sort build/lxr02.elf > tools/dsp_test/baselines/s106p4/symbols.txt
```

- Copy the `link_budget.py` lines (flash, ITCM, SRAM1 `.bss`) into
  `tools/dsp_test/baselines/s106p4/link_budget.txt`.
- **Expected at `adfdb720`** (measured by run 2's B-1 on this source, plan §2.11): flash
  710,780 / 753,664 B (headroom 42,884), ITCM 15,424, `.bss` 289,052, `.data` 460. A different
  figure means the base is not clean: stop.
- `host_suite.txt` must show only the known failures: `voice_control` 14 and `alkaline`
  AL-OD0 (and `colloid` CO-PWG if it trips on this run; record whether it did).
- `midi_suite.txt` must end with both break lines "caught".
- **The gates after each later step:**
  - `make -C tools/dsp_test elf_p4_check P4BASE=baselines/s106p4/p4base` (oscillator loops
    84/84 exact; mixer hot loops 37 equal / 0 / 0);
  - `make -C tools/dsp_test elf_s099_check S099BASE=baselines/s106p4/engines` (16/16 exact);
  - the body compare: dump the four symbols to `tools/dsp_test/build/bodies_now.txt` with the
    command above (`--out tools/dsp_test/build/bodies_now.txt`), then
    `python3 tools/dsp_test/elf_symdump.py --compare tools/dsp_test/baselines/s106p4/bodies.txt tools/dsp_test/build/bodies_now.txt`.
    A change in a call set or a loop stops the work unless §7.1 names it for that step;
    other body changes are measured, explained and reported. A body that LTO splits into
    `.part`/`.constprop` clones is matched by base name.

---

## 1. Step P4-1 — roll value classes and the extractable dispatch (plan §5.1)

Nothing is visible after this step: the STEP clamp still stops at 9 (T-17 raises it in P4-2),
and the helpers play every value that is not a rate as a plain step, exactly as `roll == 0`
did. The only behaviour change is internal: a value 10..13 can no longer reach
`seq_rollBegin()`.

### C-1 — `Core/Sequencer/sequencer.h:238` — **Add** (the roll value classes)

Anchor: `uint8_t seq_rollRhythmVelocity(uint8_t rhythm, uint8_t vel, uint8_t pos);`. Add
directly after that line:

```c
/*
 * Step roll values: the rlt special (S106 P4; plan §4.1).
 *
 * What:       the step special shown as `rlt` ("Step" "Roll/Trg"; stored in
 *             pat_step_specials_t.roll under PAT_SPECIAL_ROLL_BIT) holds:
 *               0       off: a plain step;
 *               1..9    a roll rate (seq_rollPpq(): 1/8, 8tr, 16, 16t, 32,
 *                       32t, 64, 64t, 128);
 *               10 sus  a held note: the trigger opens the Colloid gate and no
 *                       length window runs (`len` is ignored); the note holds
 *                       until a `rel`, another first trigger of the track,
 *                       mute, transport stop, once-stop, or a Scene/track
 *                       change (S106 P4 plan §4.3);
 *               11 leg  a legato note: the envelopes, the per-note draws and
 *                       the oscillator starts do not restart while the note
 *                       sounds; the gate is normal (one step, or `len`);
 *               12 s-l  legato and held;
 *               13 rel  the held note releases at this step's `len` point
 *                       (len 100 = the step's end), on a step with or without
 *                       a trigger; with a trigger the step also plays a plain
 *                       note first.
 *             Values 14..255 are never written by the menu (clamp 13); a
 *             corrupt byte plays a plain step.
 * Why:        one classification for every reader (the roll engine, the carry
 *             test, the deferral, the trigger dispatch, live record), so a
 *             value 10..13 can never reach seq_rollBegin(), whose ppq 0 return
 *             would silence the step. Only a Colloid acts on sus, leg, s-l and
 *             rel; every other engine plays them as plain steps and ignores the
 *             release request, because only a Colloid has a note gate (plan
 *             §4.5). The values are recorded on every instrument, because the
 *             S106 P5 arpeggiator uses them as its gate on any track.
 * Affiliates: seq_fireStepTrigger(), seq_firePlainStep(), seq_stepNoTrigger(),
 *             seq_rollCarries(), stepRollRateNames (MenuText.h), the STEP
 *             rlt clamp and name lookup (menu.c), LiveRecord's sustain-mode
 *             recording (liveRec_holdDecide()).
 */
#define SEQ_ROLL_RATE_MAX   9u
#define SEQ_ROLL_SUS       10u
#define SEQ_ROLL_LEG       11u
#define SEQ_ROLL_SL        12u
#define SEQ_ROLL_REL       13u
#define SEQ_ROLL_VALUE_MAX 13u
#define SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) >= 1u && (r) <= SEQ_ROLL_RATE_MAX))
#define SEQ_ROLL_HOLDS(r)   ((uint8_t)((r) == SEQ_ROLL_SUS || (r) == SEQ_ROLL_SL))
#define SEQ_ROLL_LEGATO(r)  ((uint8_t)((r) == SEQ_ROLL_LEG || (r) == SEQ_ROLL_SL))
#define SEQ_ROLL_IS_REL(r)  ((uint8_t)((r) == SEQ_ROLL_REL))
```

### C-2 — `sequencer.c:3378` — **Modify** (`seq_rollCarries()`)

Four-space body. Anchor: `                     sp->roll != 0u &&` (inside `seq_rollCarries()`).

```c
                     SEQ_ROLL_IS_RATE(sp->roll) &&   /* S106 P4: a rate only */
```

Add one sentence at the end of the function's comment block (after "cleared at the next
non-carrying step event)."):

```c
 * S106 P4: the incoming value must be a rate (SEQ_ROLL_IS_RATE()); a
 * sus/leg/s-l/rel step never carries a roll.
```

### C-3 — `sequencer.c:3764` — **Modify** (the roll cut)

Tab body (`seq_advanceTrackStep()`). Anchor: `		if (seq_rollActive[track] && sp.roll == 0u &&`

```c
		if (seq_rollActive[track] && !SEQ_ROLL_IS_RATE(sp.roll) &&
```

Add to the end of the comment block above it (after "neither a retrigger nor a duck nor a
carry follows the plain hit."):

```c
		 * S106 P4: "no roll" is now "not a rate": a firing sus, leg, s-l or
		 * rel step cuts a running roll exactly as a plain step does.
```

### C-4 — `sequencer.c:3930–3931`, `:3954` — **Modify** (the deferral's roll flag and its carry stretch)

Anchors: `						    (uint8_t)(sp.roll > 0u);` and `						if (sp.roll > 0u &&`

```c
						seq_trackShuffleRoll[track] =
						    SEQ_ROLL_IS_RATE(sp.roll);   /* S106 P4: a rate only */
```

```c
						if (SEQ_ROLL_IS_RATE(sp.roll) &&
						    seq_rollCarries(track, &sp)) {
```

`seq_trackShuffleRoll[]` keeps its meaning ("the deferred step starts the roll engine");
`seq_fireDeferred()` reads it unchanged at `:6733`.

### C-5 — `sequencer.c:3480` — **Add** (the two dispatch helpers, after `seq_rollBegin()`)

Four-space bodies, as `seq_rollBegin()`. Anchor: the closing brace of `seq_rollBegin()`, the
line after `    seq_rollStepNote[track] = sp->note;` (`:3479–3480`). Add after that brace, before
the comment block "Advance and service one fixed-grid step for one track.":

```c
/*
 * Fire one plain step: the trigger and its window (S106 P4; plan §5.1).
 *
 * What:       the one plain-trigger path of the step event and of the
 *             deferred fire: a resetting trigger at vel/note, then the step's
 *             length window (seq_lenStart(): len < 100 releases a Colloid at
 *             the len point; len 100 opens no window). `sp` is the step's
 *             resolved specials, read at the step event or re-read at the
 *             deferred fire; vel/note are passed separately because the
 *             deferred fire uses the values captured at the step start.
 * Why:        L14 of the S106 P2 lessons: logic the host test must reach
 *             cannot sit inside seq_advanceTrackStep(). Both callers use this
 *             helper, so the trigger flags and the rel window (S106 P4 step 2)
 *             are added in one place. LTO inlines it back into TIM3.
 * Inputs:     track 0..6, sp (roll, fill), vel, note.
 * Context:    TIM3 (seq_fireStepTrigger(), seq_fireDeferred()).
 * Affiliates: seq_fireStepTrigger(), seq_lenStart(), seq_triggerVoice().
 */
static void seq_firePlainStep(uint8_t track, const pat_step_specials_t *sp,
                              uint8_t vel, uint8_t note)
{
    seq_triggerVoice(track, vel, note, 1);
    seq_lenStart(track, sp->fill);   /* S096 P3 */
}

/*
 * Fire a step's own trigger on time (S106 P4; plan §5.1).
 *
 * What:       a roll rate (SEQ_ROLL_IS_RATE(), 1..9) starts or carries the
 *             roll engine (seq_rollBegin()); every other value, 0 and
 *             sus/leg/s-l/rel included, fires a plain step through
 *             seq_firePlainStep().
 * Why:        before S106 P4 the test was `roll > 0`, so a value 10..13 would
 *             have entered seq_rollBegin(), whose ppq 0 return fires nothing:
 *             the step would be silent.
 * Inputs:     track, the step's resolved specials.
 * Context:    TIM3 (seq_advanceTrackStep(), the undeferred trigger).
 * Affiliates: seq_rollBegin(), seq_firePlainStep(), seq_fireDeferred() (its
 *             roll branch uses seq_trackShuffleRoll[], set by the same class
 *             test).
 */
static void seq_fireStepTrigger(uint8_t track, const pat_step_specials_t *sp)
{
    if (SEQ_ROLL_IS_RATE(sp->roll)) {
        seq_rollBegin(track, sp);
        return;
    }
    seq_firePlainStep(track, sp, sp->velocity, sp->note);
}
```

### C-6 — `sequencer.c:3963–3968` — **Modify** (the on-time trigger branch)

Tab body. Anchor: `					} else if (sp.roll > 0u) {`. Replace these six lines:

```c
					} else if (sp.roll > 0u) {
						seq_rollBegin(track, &sp);
					} else {
						seq_triggerVoice(track, sp.velocity, sp.note, 1);
						seq_lenStart(track, sp.fill);   /* S096 P3 */
					}
```

with:

```c
					} else {
						/* S106 P4: a rate (1..9) starts the roll engine; every
						 * other rlt value plays a plain step with its flags and
						 * window (seq_fireStepTrigger(), plan §5.1). */
						seq_fireStepTrigger(track, &sp);
					}
```

### C-7 — `sequencer.c:6751–6760` — **Modify** (`seq_fireDeferred()`, the plain branch)

Tab body. Anchor: `		/* S096 P3: a plain deferred fire starts the step's length window`. Replace the
`} else { … }` branch (`:6751–6760`) with:

```c
	} else {
		/* S096 P3: a plain deferred fire starts the step's length window
		 * (re-reads the specials: no stored fill, 0 B). S106 P4: through
		 * seq_firePlainStep(), the plain path the on-time step also uses, so
		 * a deferred sus/leg/s-l/rel keeps its meaning (plan §4.2). */
		pat_step_specials_t sp = pat_readStepSpecials(
		    seq_perTrackPattern[track], track, step);

		seq_firePlainStep(track, &sp, seq_trackShuffleVel[track],
		                  seq_trackShuffleNote[track]);
	}
```

`seq_firePlainStep()` (C-5, `:3481`) is defined before `seq_fireDeferred()` (`:6730`); no
forward declaration is needed.

### C-8 — host test `seq_rollclass` — **New file** `tools/dsp_test/modules/seq_rollclass.c` and a Makefile rule (HT1, first laws)

**Makefile** (`tools/dsp_test/Makefile`): add `seq_rollclass` to the `.PHONY:` list (`:57–65`)
and to `all:` after `seq_tempo` (`:66`), and add the rule after the `seq_tempo` rule
(`:453–471`):

```make
# S106 P4: the rlt values (0..13 and corrupt bytes) through the real trigger
# helpers, laws RC-* in modules/seq_rollclass.c. Break: the old `roll > 0`
# rate test must fail RC-2 (a value 10..255 reached the roll engine).
seq_rollclass: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_ROLL_RATE_MAX --macro SEQ_ROLL_SUS --macro SEQ_ROLL_LEG \
	  --macro SEQ_ROLL_SL --macro SEQ_ROLL_REL --macro SEQ_ROLL_VALUE_MAX \
	  --macro SEQ_ROLL_IS_RATE --macro SEQ_ROLL_HOLDS --macro SEQ_ROLL_LEGATO \
	  --macro SEQ_ROLL_IS_REL --out $(GEN)/rc_macros.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/PatternData.h \
	  --typedef pat_step_specials_t --out $(GEN)/rc_pd.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_lenStart --func seq_firePlainStep --func seq_fireStepTrigger \
	  --out $(GEN)/rc_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/seq_rollclass.c $(ROOT)/Core/Sequencer/StepScale.c \
	  -o build/seq_rollclass -lm
	./build/seq_rollclass
	mkdir -p build/break_rollclass
	sed 's/#define SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) >= 1u && (r) <= SEQ_ROLL_RATE_MAX))/#define SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) > 0u))/' \
	  $(GEN)/rc_macros.h > build/break_rollclass/rc_macros.h
	@grep -q 'SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) > 0u))' build/break_rollclass/rc_macros.h || \
	  { echo "seq_rollclass_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rollclass $(HOSTFLAGS) modules/seq_rollclass.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break -lm
	@if ./build/seq_rollclass_break >/dev/null 2>&1; then \
	  echo "seq_rollclass_break: FAILED (a non-rate value reached the roll engine)"; \
	  exit 1; else echo "seq_rollclass_break: caught (RC-2 fails as expected)"; fi
```

The `-Ibuild/break_rollclass` comes before `$(HOSTFLAGS)` (which carries `-I$(GEN)`), so the
broken `rc_macros.h` is found first (the `seq_steplen` rule's pattern, `Makefile:414–431`).

**The test file** (`modules/seq_rollclass.c`, P4-1 form). Header comment in the house form
(What / Why / Inputs / Outputs / Accessors / Affiliates, as `modules/seq_conditions.c`), then:

```c
#include "rc_macros.h"
#include "rc_pd.h"

#define NUM_TRACKS 7u
uint16_t stepScale_ticksQ8(uint8_t cc);           /* Core/Sequencer/StepScale.c */
static uint8_t  seq_effectiveTrackScale[NUM_TRACKS];   /* state the helpers read */
static uint16_t seq_lenWindow[NUM_TRACKS];

/* recorders for the helpers' callees */
enum { EV_T = 1, EV_R };
static struct { uint8_t kind, track, a, b, c; } ev[16];
static unsigned evn;
static void seq_triggerVoice(uint8_t track, uint8_t vol, uint8_t note, uint8_t reset)
{ if (evn < 16u) { ev[evn].kind = EV_T; ev[evn].track = track; ev[evn].a = vol;
                   ev[evn].b = note; ev[evn].c = reset; evn++; } }
static void seq_rollBegin(uint8_t track, const pat_step_specials_t *sp)
{ if (evn < 16u) { ev[evn].kind = EV_R; ev[evn].track = track; ev[evn].a = sp->roll; evn++; } }

#include "rc_funcs.c"
```

`main()` sets `seq_effectiveTrackScale[t] = 76u` (1/16: `stepScale_ticksQ8(76)` = 6,144, one
step = 24 ticks), builds `pat_step_specials_t sp` with `velocity = 90`, `note = 60`,
`fill = 50`, and for each value `v` of 0..255 sets `sp.roll = v`, clears the log and
`seq_lenWindow[]`, and calls `seq_fireStepTrigger(2, &sp)`. Each failure prints its law and
increments a counter; the program prints `seq_rollclass failures: N` and exits 1 when N > 0.

**Laws (P4-1):**
- **RC-1:** for v in 1..9, exactly one `EV_R` with `a == v` and track 2, no `EV_T`, and
  `seq_lenWindow[2] == 0`.
- **RC-2:** for v = 0 and every v in 10..255, exactly one `EV_T` with track 2, vel 90,
  note 60, reset 1, no `EV_R`, and `seq_lenWindow[2] == 12` (fill 50 of 24 ticks; the S096
  window formula).
- **RC-3 (classification, the real macros):** over 0..255, `SEQ_ROLL_IS_RATE` holds exactly
  for 1..9, `SEQ_ROLL_HOLDS` for {10, 12}, `SEQ_ROLL_LEGATO` for {11, 12}, `SEQ_ROLL_IS_REL`
  for {13}; `SEQ_ROLL_VALUE_MAX == 13`.

The roll cut (C-3) and the deferral (C-4) use the same `SEQ_ROLL_IS_RATE()` that RC-3 checks;
they sit inside `seq_advanceTrackStep()` and are not extracted. The existing `sequencer`
suite (S084 roll laws, SQ-LEN) must still pass unchanged.

---

## 2. Step P4-2 — trigger flags, Colloid legato and open gate, the `rel` window, the hold mask; then the names and labels (plan §5.2–§5.5, §3)

Order inside the step: T-1 .. T-15 (playback; still not settable), then T-16 .. T-20 (names,
clamp, labels: the values become settable and visible), then T-21 .. T-23 (tests). Every entry
builds when applied in this order.

### T-1 — `Core/Sequencer/sequencer.h:220` — **Add** (trigger flags and `seq_triggerVoiceEx()`)

Anchor: `void seq_triggerVoice(uint8_t voiceNr, uint8_t vol, uint8_t note, uint8_t reset);`. Add
directly after it:

```c
/*
 * Trigger flags in the voice trigger's layers byte (S106 P4; plan §5.2).
 *
 * What:       a queued trigger's `layers` byte (MidiVoiceControl.c
 *             VoiceTriggerEvent) carries, besides the Tetrakt layer mask in
 *             bits 0..3 (SEQ_TRIG_LAYER_MASK; 0 = the lon row):
 *               SEQ_TRIG_HOLD    bit 6: the note holds (a sus/s-l step, or a
 *                                key hold, Q12): a Colloid gets the open gate
 *                                0x7FFFFFFF as its step length;
 *               SEQ_TRIG_LEGATO  bit 7: a legato note (a leg/s-l step, or a key
 *                                hold's overlapping note): a sounding Colloid
 *                                keeps its envelopes, draws and oscillator
 *                                starts (COL_TRIG_LEGATO).
 *             instrumentManager_triggerTrack() strips bits 6/7 before the
 *             Tetrakt and its MIDI TX; every engine but the Colloid ignores
 *             them. Bits 4/5 are unused.
 * Why:        one flags argument through the existing enqueue
 *             (voiceControl_noteOnLayers()), not one twin function per flag
 *             (run 1's legato twins were not repeated). Defined here, not in
 *             MidiVoiceControl.h, because InstrumentManager.c, buttonHandler.c,
 *             MidiNoteModes.c and MidiVoiceControl.c all include sequencer.h.
 * Affiliates: seq_triggerVoiceEx(), seq_firePlainStep(),
 *             instrumentManager_triggerTrack(), voiceControl_stripHold(),
 *             seq_liveFlamArm() (a key hold's flam main).
 */
#define SEQ_TRIG_LAYER_MASK 0x0Fu
#define SEQ_TRIG_HOLD       0x40u
#define SEQ_TRIG_LEGATO     0x80u
/*
 * seq_triggerVoice() with trigger flags (S106 P4): the same drop of the
 * voice's queued triggers, hardware trigger and track MIDI TX; flags != 0
 * enqueue through voiceControl_noteOnLayers() with the flags in the layers
 * byte, and imply a first trigger (reset 1). Every first trigger (reset 1)
 * ends the track's step hold (seq_susHoldMask, plan §4.3). Context: TIM3 or
 * foreground. The definition in sequencer.c carries the full description.
 */
void seq_triggerVoiceEx(uint8_t voiceNr, uint8_t vol, uint8_t note,
                        uint8_t reset, uint8_t flags);
```

### T-2 — `sequencer.c:714` — **Add** (`seq_susHoldMask`, RAM row H) and **Modify** (the window comment)

Anchor: `static uint16_t seq_lenWindow[NUM_TRACKS];`. In the comment block above it, after the line
`*             next trigger, cleared at the four roll reset sites`, the sentence about the window
gains (insert after "calls instrumentManager_requestGateRelease(t, 0)."):

```c
 *             S106 P4: a rel step's release window (seq_relStart()) uses the
 *             same counter; any window end also clears the track's
 *             seq_susHoldMask bit.
```

Then add after `static uint16_t seq_lenWindow[NUM_TRACKS];`:

```c
/*
 * The step-hold mask (S106 P4; plan §5.5, RAM row H).
 *
 * What:       bit t set while track t's sounding note was opened by a sus or
 *             s-l step trigger (on time or deferred): its Colloid gate is open
 *             and nothing but a release ends it. Set by seq_firePlainStep()
 *             (TIM3); cleared by any other first trigger of the track
 *             (seq_triggerVoiceEx() with reset 1), by any end of its release
 *             window (seq_processRollTicks()), by mute (seq_setMute()), by
 *             transport stop (seq_susHoldReleaseAll()) and by once-stop
 *             (seq_susHoldEnd()).
 * Why:        transport stop and once-stop released nothing before S106 P4
 *             (plan §2.6): an open gate would hold for 13.5 hours. Stop and
 *             once-stop release only the tracks in this mask, so a normal note
 *             keeps today's stop (plan R7). It is not cleared at a Scene or
 *             track change (SD1): the new Scene's first step either triggers
 *             (rewriting the bit) or Colloid_changeDecide() releases the note,
 *             and a bit left set then releases a gate that is already closed.
 *             Key holds (Q12) are not in it (C6): their trigger clears the bit,
 *             and their release is their key-up.
 * Tracks 6/7: the bit is per track; both play slot 5, so a bit left set on
 *             one after the other retriggered the slot only sends a redundant
 *             release (plan R3).
 * RAM:        1 B SRAM1 .bss.
 * Context:    TIM3 sets and clears with plain stores (it is the highest-
 *             priority writer); every foreground or other-context write holds
 *             PRIMASK (seq_susHoldClear(), seq_susHoldReleaseAll()).
 * Affiliates: seq_firePlainStep(), seq_triggerVoiceEx(), seq_susHoldClear(),
 *             seq_susHoldEnd(), seq_susHoldReleaseAll(), seq_processRollTicks().
 */
static volatile uint8_t seq_susHoldMask;
```

### T-3 — `sequencer.c:2435` — **Add** (the hold-mask helpers, before `seq_triggerVoice()`)

Tab bodies. Anchor: the separator line `//------------------------------------------------------------------------------`
directly above the comment "Trigger a voice with optional automation reset (S081 §5.8)."
(`:2435`). Insert before that separator:

```c
/*
 * The step-hold mask's writers outside seq_firePlainStep() (S106 P4; plan
 * §5.5).
 *
 * seq_susHoldClear(track)
 *   What:     clears track's bit when it is set, under PRIMASK, so a clear
 *             from the foreground never loses a TIM3 set of another bit. The
 *             common case (bit already clear) is one load and no PRIMASK.
 *   Callers:  seq_triggerVoiceEx() (every first trigger: a step, a roll's
 *             first hit, a live note, an overlay hit), seq_setMute(). Any
 *             context.
 * seq_susHoldEnd(track)
 *   What:     a set bit is cleared and the track gets
 *             instrumentManager_requestGateRelease(track, 0): the held note
 *             releases (a Colloid whose col_sustain row holds with the
 *             transport running keeps holding, D3).
 *   Callers:  the once-mode stop in seq_advanceTrackStep(). TIM3 only, so the
 *             plain read-modify-write is safe.
 * seq_susHoldReleaseAll()
 *   What:     takes and clears the whole mask under PRIMASK, then requests a
 *             release for every track whose bit was set.
 *   Callers:  the stop branch of seq_setRunningEx() (foreground, or TIM3 for
 *             a received MIDI Stop, MidiTransport.c).
 * Inputs:     track 0..6 (callers validate it).
 * Affiliates: seq_susHoldMask, instrumentManager_requestGateRelease().
 */
static void seq_susHoldClear(uint8_t track)
{
	const uint8_t bit = (uint8_t)(1u << track);
	uint32_t primask;

	if ((seq_susHoldMask & bit) == 0u)
		return;
	primask = __get_PRIMASK();
	__disable_irq();
	seq_susHoldMask &= (uint8_t)~bit;
	__set_PRIMASK(primask);
}

static void seq_susHoldEnd(uint8_t track)
{
	const uint8_t bit = (uint8_t)(1u << track);

	if ((seq_susHoldMask & bit) == 0u)
		return;
	seq_susHoldMask &= (uint8_t)~bit;
	instrumentManager_requestGateRelease(track, 0u);
}

static void seq_susHoldReleaseAll(void)
{
	uint32_t primask;
	uint8_t held;
	uint8_t track;

	primask = __get_PRIMASK();
	__disable_irq();
	held = seq_susHoldMask;
	seq_susHoldMask = 0u;
	__set_PRIMASK(primask);
	for (track = 0u; track < NUM_TRACKS; track++)
		if ((held & (uint8_t)(1u << track)) != 0u)
			instrumentManager_requestGateRelease(track, 0u);
}

```

### T-4 — `sequencer.c:2436–2494` — **Modify** (`seq_triggerVoice()` becomes a wrapper; **Add** `seq_triggerVoiceEx()`)

Tab bodies. In the comment block above `seq_triggerVoice()` (`:2436–2451`), add after "the
buttonHandler overlay start (first hits, foreground), seq_previewVoice.":

```c
 * S106 P4: the body is seq_triggerVoiceEx() with no trigger flags; the
 * wrapper keeps every existing caller unchanged.
```

Replace the function body (`:2452–2494`, from `void seq_triggerVoice(uint8_t voiceNr, uint8_t vol, uint8_t note, uint8_t reset)`
to its closing brace) with:

```c
void seq_triggerVoice(uint8_t voiceNr, uint8_t vol, uint8_t note, uint8_t reset)
{
	seq_triggerVoiceEx(voiceNr, vol, note, reset, 0u);
}

/*
 * Trigger a voice with trigger flags (S106 P4; plan §5.2).
 *
 * What: the former seq_triggerVoice() body: the hardware trigger pulse is
 * turned off, the voice's queued triggers are dropped
 * (voiceControl_noteOff()), the voice is enqueued, and the track's MIDI note
 * goes out. New: (1) every first trigger (reset 1) clears the track's
 * step-hold bit (seq_susHoldClear()): a plain step, a leg step, a roll's first
 * hit, a live note or an overlay hit ends a sus/s-l hold (plan §4.3, Q5);
 * seq_firePlainStep() sets the bit again after this call for a sus/s-l step.
 * (2) flags != 0 (SEQ_TRIG_HOLD / SEQ_TRIG_LEGATO) enqueue through
 * voiceControl_noteOnLayers() with the flags as the layers byte; that enqueue
 * sets the pending-reset bit like voiceControl_noteOn(), so flags imply a first
 * trigger. flags 0 keep the former noteOn / noteOnNoReset choice by reset.
 * Why: one flags argument rather than a twin per flag (plan §5.2); the drop
 * before the enqueue is what keeps a step's trigger from doubling with a
 * queued one (the Layers path alone does not drop, S096 P3 D1).
 * Inputs: voiceNr 0..6, vol, note (internal), reset 0/1, flags.
 * Outputs: one queued trigger; the track's MIDI note-on (MIDI out carries no
 * flags: a sus/rel sends no note-off, Q14); seq_susHoldMask.
 * Context: TIM3 (step events, deferred fires, rolls, the live engine) or
 * foreground (MIDI notes, overlay starts).
 * Affiliates: seq_triggerVoice(), seq_firePlainStep(),
 * voiceControl_noteOnLayers(), instrumentManager_triggerTrack().
 */
void seq_triggerVoiceEx(uint8_t voiceNr, uint8_t vol, uint8_t note,
                        uint8_t reset, uint8_t flags)
{
	if(voiceNr > 6) return;

	/*
	 * Trigger one fixed-grid event.
	 *
	 * Inputs: valid voice plus caller-selected velocity/note. Outputs: synth,
	 * trigger jack, and MIDI note-on are driven. seq_advanceTrackStep() resolves
	 * PatternData defaults/specials before calling this owner; this function
	 * sends the internal note through the track's inverse note map (S083 C-2).
	 */

	//turn the trigger off before sending the next one
	if(voiceNr>=5)
	{
		//hihat channels choke each other
		trigger_triggerVoice(5, TRIGGER_OFF);
		trigger_triggerVoice(6, TRIGGER_OFF);
	} else {
		trigger_triggerVoice(voiceNr, TRIGGER_OFF);
	}

	//--AS if a note is on for that channel send note-off first
	voiceControl_noteOff(voiceNr);

	/* S106 P4: a first trigger ends the track's sus/s-l step hold. */
	if (reset)
		seq_susHoldClear(voiceNr);

	//Trigger internal synth voice
	if (flags != 0u)
		voiceControl_noteOnLayers(voiceNr, note, vol, flags);   /* S106 P4 */
	else if (reset)
		voiceControl_noteOn(voiceNr, note, vol);
	else
		voiceControl_noteOnNoReset(voiceNr, note, vol);

	/*
	 * Track MIDI output (S077 P2 6.5; S083 C-2, C-6, Q4).
	 *
	 * What: the internal note goes out as the note that plays it back on
	 * this track (inverse note map of the Scene the track plays); a pitch
	 * the track's range cannot express sends nothing. Inputs:
	 * seq_perTrackPattern[voiceNr], note, vol. Affiliates:
	 * midiOut_trackTrigger(), MidiNoteMap.
	 */
	midiOut_trackTrigger(voiceNr, seq_perTrackPattern[voiceNr], note, vol);
}
```

### T-5 — `sequencer.c:3408` — **Add** (`seq_relStart()`, after `seq_lenStart()`)

Four-space body. Anchor: the closing brace of `seq_lenStart()` (the line after
`        seq_lenWindow[track] = 1u;`, `:3407–3408`). Add after it:

```c

/*
 * Start a rel step's release window (S106 P4; plan §5.4).
 *
 * What:       the window is step interval x len / 100 in whole master ticks,
 *             rounded from Q8.8 as seq_lenStart() does, at least 1: len 100
 *             is one whole step and len 0 releases on the step's own tick.
 *             Its end is the existing countdown in seq_processRollTicks(): a
 *             release request (instrumentManager_requestGateRelease(t, 0))
 *             and the track's seq_susHoldMask bit cleared. The track's next
 *             trigger replaces the window, as any trigger replaces a length
 *             window, so a rel at len 100 followed by a note releases nothing
 *             the new note needs (plan §4.2).
 * Why:        seq_lenStart() opens no window at len 100, because a plain
 *             note's gate already lasts one step; a rel must release a held
 *             note at its step's end. Both share seq_lenWindow[]: a track has
 *             one note at a time.
 * Results:    1/16 (24 ticks, Q8.8 6,144): len 100 -> 24, 50 -> 12, 0 -> 1.
 *             The countdown runs after the step event on each tick, so the
 *             release reaches the voice on the step's last tick, as a len 99
 *             window does.
 * Inputs:     track 0..6, the step's resolved len (fill 0..100; a larger
 *             byte is treated as 100).
 * Context:    TIM3 (seq_firePlainStep(), seq_stepNoTrigger()).
 * Affiliates: seq_lenStart(), seq_processRollTicks(), seq_susHoldMask.
 */
static void seq_relStart(uint8_t track, uint8_t fill)
{
    const uint8_t f = (uint8_t)((fill > 100u) ? 100u : fill);

    seq_lenWindow[track] = (uint16_t)(((uint32_t)stepScale_ticksQ8(
                               seq_effectiveTrackScale[track]) * f + 12800u)
                               / 25600u);
    if (seq_lenWindow[track] == 0u)
        seq_lenWindow[track] = 1u;
}
```

### T-6 — `seq_firePlainStep()` (C-5) — **Modify** to its final form; **Add** `seq_stepNoTrigger()`

Replace the whole of C-5's `seq_firePlainStep()` (its comment block and body) with:

```c
/*
 * Fire one plain step: the trigger, its flags and its window (S106 P4; plan
 * §5.1, §5.2, §5.4).
 *
 * What:       the one plain-trigger path of the step event and of the
 *             deferred fire. The rlt value picks the trigger flags and the
 *             window:
 *               sus  SEQ_TRIG_HOLD            no window; the step-hold bit set
 *               leg  SEQ_TRIG_LEGATO          the length window (len)
 *               s-l  SEQ_TRIG_HOLD | LEGATO   no window; the step-hold bit set
 *               rel  none                     the release window (seq_relStart())
 *               off and every other value     the length window (seq_lenStart())
 *             A hold clears a window still running from an earlier step, so
 *             it cannot release the new note; `len` is ignored on sus and s-l
 *             (sus wins, S106 P1 FQ7). seq_triggerVoiceEx() clears the
 *             step-hold bit for every first trigger; the bit is set after it
 *             for a hold, so only a hold leaves it set.
 * Why:        L14 of the S106 P2 lessons: logic the host test must reach
 *             cannot sit inside seq_advanceTrackStep(). Both callers use this
 *             helper, so a deferred step keeps its value's meaning (plan
 *             §4.2). LTO inlines it back into TIM3.
 * Inputs:     track 0..6; sp (roll, fill: the step's resolved specials, read
 *             at the step event or re-read at the deferred fire); vel/note
 *             (the deferred fire passes the values captured at the step start).
 * Outputs:    one trigger (seq_triggerVoiceEx()), seq_lenWindow[track],
 *             seq_susHoldMask.
 * Context:    TIM3 (seq_fireStepTrigger(), seq_fireDeferred()).
 * Affiliates: seq_fireStepTrigger(), seq_stepNoTrigger(), seq_lenStart(),
 *             seq_relStart(), seq_susHoldMask, instrumentManager_triggerTrack().
 */
static void seq_firePlainStep(uint8_t track, const pat_step_specials_t *sp,
                              uint8_t vel, uint8_t note)
{
    const uint8_t roll = sp->roll;
    const uint8_t flags = (uint8_t)((SEQ_ROLL_HOLDS(roll) ? SEQ_TRIG_HOLD : 0u) |
                                    (SEQ_ROLL_LEGATO(roll) ? SEQ_TRIG_LEGATO : 0u));

    seq_triggerVoiceEx(track, vel, note, 1u, flags);
    if (SEQ_ROLL_HOLDS(roll)) {
        seq_lenWindow[track] = 0u;
        seq_susHoldMask |= (uint8_t)(1u << track);
    } else if (SEQ_ROLL_IS_REL(roll)) {
        seq_relStart(track, sp->fill);
    } else {
        seq_lenStart(track, sp->fill);   /* S096 P3 */
    }
}
```

`seq_fireStepTrigger()` (C-5) is unchanged. Add after it:

```c

/*
 * An empty step's rlt (S106 P4; plan §4.2, decided Q4).
 *
 * What:       a step with no trigger whose condition passed acts only on
 *             rel: its release window opens at the step start (seq_relStart(),
 *             len measured from the step start). sus, leg, s-l and the rates
 *             do nothing on an empty step.
 * Why:        a rel ends a held note with or without a note of its own (plan
 *             D2); re-opening a sounding note's gate from an empty sus step
 *             would need a new render-path request (Q4).
 * Inputs:     track 0..6, the step's resolved specials.
 * Context:    TIM3 (seq_advanceTrackStep(), the no-trigger path).
 * Affiliates: seq_relStart(), seq_firePlainStep().
 */
static void seq_stepNoTrigger(uint8_t track, const pat_step_specials_t *sp)
{
    if (SEQ_ROLL_IS_REL(sp->roll))
        seq_relStart(track, sp->fill);
}
```

### T-7 — `sequencer.c:3971` — **Modify** (the no-trigger path of the step event)

Tab body. The closing brace of `if (pat_isStepActive(track, (uint8_t)seq_stepIndex[track], seq_perTrackPattern[track])) {`
(opened at `:3829`) is the line `		}` at `:3971`, directly before the blank line and the comment
"Automation follows the conditional gate, not trigger state. Preserve". Replace that one line
with:

```c
		} else if (step_allowed) {
			/*
			 * An empty step's rlt (S106 P4; plan §4.2).
			 *
			 * What: a step with no trigger whose condition passed hands its
			 * specials to seq_stepNoTrigger(), which acts only on rel (its
			 * release window opens now). Why: a rel ends a held note with or
			 * without a note of its own (plan D2). A deferral still pending
			 * from the step before is not fired early here (S081 P1B item 23
			 * keeps long delays, SD8); if it fires after this step's start,
			 * its trigger replaces the window.
			 */
			seq_stepNoTrigger(track, &sp);
		}
```

`step_allowed` and `sp` are in scope (`:3729–3730`). A muted track never reaches this block
(`process_step` is 0, `:3723`).

### T-8 — `sequencer.c:3625–3626` — **Modify** (the once-mode stop)

Tab body. Anchor: `			seq_trackPlayState[track] |= SEQ_PLAY_STATE_STOPPED;` followed by `			return;`.
Insert between them:

```c
			/* S106 P4: a once-mode track that finishes releases a note held
			 * by a sus/s-l step; it has no further step event (plan §4.3). */
			seq_susHoldEnd(track);
```

The side-effect-free mirror `seq_rampNextStep()` is not changed (it triggers nothing).

### T-9 — `sequencer.c:6836–6838` — **Modify** (`seq_processRollTicks()`, the window end)

Tab body. Replace:

```c
		/* S096 P3 C1: the length special's plain-step window. */
		if (seq_lenWindow[track] != 0u && --seq_lenWindow[track] == 0u)
			instrumentManager_requestGateRelease(track, 0u);
```

with:

```c
		/* S096 P3 C1: the length special's plain-step window. S106 P4: also
		 * a rel step's release window (seq_relStart()); either end clears the
		 * track's step-hold bit, because the held note is now released. */
		if (seq_lenWindow[track] != 0u && --seq_lenWindow[track] == 0u) {
			instrumentManager_requestGateRelease(track, 0u);
			seq_susHoldMask &= (uint8_t)~(1u << track);
		}
```

Add to the function's comment block (after "other types ignore it)."):

```c
 * S106 P4: the same countdown serves a rel step's release window, and its end
 * clears the track's seq_susHoldMask bit.
```

### T-10 — `sequencer.c:7509` — **Add** (transport stop)

Tab body (the stop branch of `seq_setRunningEx()`). Anchor: `		voiceControl_noteOff(0xFF);`
(the one inside `seq_setRunningEx()`, followed by `/* S083: Stop ends every transmitted track
note as well. */`). Add after it:

```c
		/* S106 P4: release every note held by a sus/s-l step (plan §4.3,
		 * §5.5). Other tracks keep today's stop (plan R7); a key hold is not
		 * in the mask and ends at its key-up (C6). */
		seq_susHoldReleaseAll();
```

The other `voiceControl_noteOff(0xFF)` (`:5247`, the master-boundary Pattern commit) is not
changed (SD1).

### T-11 — `sequencer.c:7729` — **Add** (mute)

Tab body (`seq_setMute()`). Anchor: `			instrumentManager_requestGateRelease(trackNr, 1u);`. Add
after it:

```c
			/* S106 P4: the forced release above also ends a step hold. */
			seq_susHoldClear(trackNr);
```

### T-12 — `Core/MIDI/MidiVoiceControl.c:378–393` and `MidiVoiceControl.h:78–80` — **Modify** (comments only)

In the comment block above `voiceControl_noteOnLayers()` (`MidiVoiceControl.c`), add after
"RAM: the ring's layers byte, +32 B SRAM1 (plan §8).":

```c
 * S106 P4: also the enqueue of seq_triggerVoiceEx() for a trigger with flags,
 * called there after voiceControl_noteOff() (so it does drop that voice's
 * queued triggers on that path). Bits 6/7 of `layers` are the trigger flags
 * SEQ_TRIG_HOLD / SEQ_TRIG_LEGATO (sequencer.h); bits 0..3 stay the Tetrakt
 * mask. instrumentManager_triggerTrack() separates them.
```

In `MidiVoiceControl.h`, the comment above the prototype becomes:

```c
/* Enqueue a layer trigger with a Tetrakt mask (S096 P3 T1): no drop of the
** voice's queued triggers; the pending-reset bit is set as for a first hit.
** S106 P4: layers bits 6/7 may carry the trigger flags (SEQ_TRIG_HOLD,
** SEQ_TRIG_LEGATO, sequencer.h). See the full contract in MidiVoiceControl.c. */
```

### T-13 — `Core/DSP/Instruments/InstrumentManager.c:3338–3452` — **Modify** (`instrumentManager_triggerTrack()`)

Four-space body. (1) In the function's opening comment (`:3345–3355`), after "(a Tetrakt layer
mask; 0 = the `lon` row, S096 P3).", add:

```c
     * S106 P4: layers bits 6/7 are the trigger flags SEQ_TRIG_HOLD and
     * SEQ_TRIG_LEGATO (sequencer.h). Only the Colloid reads them (the open
     * gate and COL_TRIG_LEGATO); the Tetrakt and its MIDI TX get bits 0..3
     * (SEQ_TRIG_LAYER_MASK); every other engine never sees layers.
```

(2) The Colloid case (`:3405–3419`). Replace the call

```c
        Colloid_triggerVoice(instrumentManager_colloidRuntime(slot), slot,
                             velocity, note, seq_trackStepSamples(trigger_track),
                             reset);
```

with (and add the paragraph to the end of the case's comment, before its `*/`):

```c
         *
         * S106 P4 (plan §5.2, §5.3): SEQ_TRIG_HOLD (a sus/s-l step, or a key
         * hold) passes the open gate 0x7FFFFFFF as the step length, so the
         * note holds until a release request (13.5 hours of samples at
         * most). SEQ_TRIG_LEGATO adds COL_TRIG_LEGATO to `first`; bit 0
         * (COL_TRIG_FIRST) stays the reset flag. Track 7 on slot 5 carries its
         * own flags; the step length is still the triggering track's.
         */
        Colloid_triggerVoice(instrumentManager_colloidRuntime(slot), slot,
                             velocity, note,
                             ((layers & SEQ_TRIG_HOLD) != 0u)
                                 ? 0x7FFFFFFFu
                                 : seq_trackStepSamples(trigger_track),
                             (uint8_t)((reset ? COL_TRIG_FIRST : 0u) |
                                       (((layers & SEQ_TRIG_LEGATO) != 0u)
                                            ? COL_TRIG_LEGATO : 0u)));
```

(3) The Tetrakt case (`:3445–3451`). Replace the `Tetrakt_triggerVoice(…)` call and the
`midiOut_trackLayers(…)` call with:

```c
            /* S106 P4: only the layer bits reach the Tetrakt; a sus/s-l/leg
             * step's flags (bits 6/7) would otherwise read as "no layer". */
            Tetrakt_triggerVoice(instrumentManager_tetraktRuntime(slot), slot,
                                 velocity, note,
                                 (uint8_t)(layers & SEQ_TRIG_LAYER_MASK),
                                 alternate_slot6 ? altDecay : NULL);
        }
        midiOut_trackLayers(trigger_track, seq_getTrackPlayedScene(trigger_track),
                            note, velocity,
                            ((layers & SEQ_TRIG_LAYER_MASK) != 0u)
                                ? (uint8_t)(layers & SEQ_TRIG_LAYER_MASK)
                                : instrumentManager_tetraktRuntime(slot)->layerOn);
```

`SEQ_TRIG_*` come from `sequencer.h` (included at `InstrumentManager.c:25`), `COL_TRIG_*` from
`ColloidVoice.h` (`:20`).

### T-14 — `Core/DSP/Instruments/Colloid/ColloidVoice.h:265`, `:591–599`, `:633` — **Add / Modify** (the `first` bits; `Colloid_isSounding()`)

(1) After `#define COL_EG_RELEASE        4u` (`:265`) add:

```c

/*
 * Colloid_triggerVoice()'s `first` bits (S106 P4; plan §5.3).
 *
 * COL_TRIG_FIRST   the trigger's reset flag (a step's first hit, a live press,
 *                  a MIDI note): the gate is set to stepSamples. A roll
 *                  retrigger 2+ passes 0 and keeps the gate.
 * COL_TRIG_LEGATO  a legato trigger (rlt leg / s-l, or a key hold's
 *                  overlapping note). While the note sounds
 *                  (Colloid_isSounding()) its envelope stages, its per-note
 *                  draws and its oscillator starts are kept; only the note
 *                  (through the slew), the velocity, the LFO retrigger (each
 *                  LFO's own selector) and the gate change. A silent or
 *                  releasing voice triggers normally (S106 P4 SD3).
 * Set by instrumentManager_triggerTrack() from the trigger flags in the ring
 * entry's layers byte (SEQ_TRIG_LEGATO, sequencer.h).
 */
#define COL_TRIG_FIRST   0x01u
#define COL_TRIG_LEGATO  0x02u
```

(2) In the entry-point list (`:591–599`), the `Colloid_triggerVoice()` paragraph gains, after
"first sets the gate to stepSamples; a retrigger keeps it.":

```c
 *                              S106 P4: first is a bit set (COL_TRIG_FIRST,
 *                              COL_TRIG_LEGATO); a legato trigger over a
 *                              sounding note keeps the stages, the draws and
 *                              the oscillator starts.
```

and after the `Colloid_isQuiet()` line add:

```c
 * Colloid_isSounding()         S106 P4: the amp envelope is in attack, decay
 *                              or sustain (legato, sustain-mode recording).
```

(3) After `uint8_t Colloid_isQuiet(const ColloidVoice *voice);` (`:633`) add:

```c
uint8_t Colloid_isSounding(const ColloidVoice *voice);
```

### T-15 — `Core/DSP/Instruments/Colloid/ColloidVoice.c:1258–1334`, `:2241` — **Modify / Add** (`Colloid_triggerVoice()`, `Colloid_isSounding()`)

Tab bodies. (1) Replace `Colloid_triggerVoice()` (`:1258–1334`) with the form below. The lines
from `rng = col_rngSeed(…)` to the end are unchanged; they are shown so the function is
complete.

```c
void Colloid_triggerVoice(ColloidVoice *voice, const uint8_t source_slot,
                          const uint8_t velocity, const uint8_t note,
                          const uint32_t stepSamples, const uint8_t first)
{
	/* the velocity as the modulation system's 0..1 value (Drum: vol/127.f) */
	const float vel = (float)velocity * (1.0f / 127.0f);
	/*
	 * S106 P4: a legato trigger (plan §5.3, S106 P4 SD3).
	 *
	 * What:       COL_TRIG_LEGATO in `first` (an rlt leg / s-l step, or a key
	 *             hold's overlapping note) over a note that still sounds
	 *             (Colloid_isSounding(): amp attack, decay or sustain) keeps
	 *             the three envelope stages, the per-oscillator draws and the
	 *             oscillator starts (the wavetable frame latch, the wts rejoin,
	 *             the pwm width placement). The note glides to its new pitch
	 *             through slw; the velocity, the LFO retrigger and the gate are
	 *             applied as for any trigger.
	 * Why:        re-drawing on a sounding note steps it between wavetable
	 *             frames (against C-D4) and snaps its pwm widths: audible
	 *             jumps (Q25). Over a silent or releasing voice a legato
	 *             trigger restarts normally, so a leg step after silence plays
	 *             (SD3); the same "sounding" test decides s-l in sustain-mode
	 *             recording.
	 */
	const uint8_t legato = (uint8_t)((first & COL_TRIG_LEGATO) != 0u &&
	                                 Colloid_isSounding(voice));
	uint32_t i;
	uint32_t rng;

	/* --- platform part (as Drum/Alkaline): LFO and velocity, per slot --- */
	lfo_retrigger(source_slot);
	modNode_updateValue(&velocityModulators[source_slot], vel);
	instrumentManager_applyVelocityModulationTarget(source_slot, vel);

	/*
	 * S095 P3 F3: no glide mode. The note becomes every oscillator's new
	 * target and the slew carries them there (slw); the voice's first note
	 * after init lands at once (pitchJump 1 -> 2: the next block jumps, then
	 * the flag clears). S106 P4: legato is the rlt leg / s-l trigger above.
	 */
	voice->note = note;
	if (voice->pitchJump)
		voice->pitchJump = 2u;
	/* both attacks restart from their current levels (not on a legato note) */
	if (!legato) {
		voice->ampEg.stage = COL_EG_ATTACK;
		voice->fltEg.stage = COL_EG_ATTACK;
	}
	/*
	 * S096 P3 C1: the gate.
	 *
	 * What:       first (the trigger's reset flag) sets gateLeft to the
	 *             step length in samples; a roll's later hits (first 0) keep
	 *             it, so every hit of a roll ends where its window ends (the
	 *             window end sends a release request). Every trigger clears
	 *             susBreak (a forced release lasts until the next note) and
	 *             changeArm (a step that triggers after a Scene change
	 *             continues the voice as a new note). The three envelopes
	 *             restart their attack from their current levels (rule 5).
	 *             S106 P4: the reset flag is bit 0 (COL_TRIG_FIRST); a hold
	 *             passes stepSamples 0x7FFFFFFF (the open gate).
	 * Inputs:     stepSamples 1..5,292,960 (seq_trackStepSamples()) or
	 *             0x7FFFFFFF, first.
	 * Accessors:  instrumentManager_triggerTrack() (the single trigger
	 *             funnel: sequencer, MIDI, live and preview).
	 */
	if ((first & COL_TRIG_FIRST) != 0u)
		voice->gateLeft = (int32_t)((stepSamples > 0x7FFFFFFFu) ? 0x7FFFFFFFu : stepSamples);
	voice->susBreak = 0u;
	voice->changeArm = 0u;            /* a trigger in the new Scene continues */
	if (legato)
		return;   /* S106 P4: the stages, draws, frames and widths stay */
	voice->pitchEg.stage = COL_EG_ATTACK;   /* with the amp and filter (P3b) */
	/* one hardware read per trigger, salted with a free-running phase (it
	 * differs at every trigger), then one generator value per oscillator:
	 * its top 16 bits are the Q15 draw (-1..+1) */
	rng = col_rngSeed(voice->phase[0] ^ (voice->phase[1] << 7));
#pragma GCC unroll 1
	for (i = 0u; i < COL_OSC_MAX; i++)
		voice->rnd[i] = (int16_t)(col_rngNext(&rng) >> 16);
	if (voice->osc.oscType == OSC_TYPE_WTB) {
		/* S096 P3: wts does not latch frames; every position lands on its
		 * target in the first block (oscLive 0, as a rejoin). */
		if (voice->scan)
			voice->oscLive = 0u;
		else
			col_wtbTrigger(voice);
	} else if (voice->osc.oscType == OSC_TYPE_PWM) {
		/* the widths start on their targets (no slew across a new note);
		 * S096 P2 F5: the pulse width and both glide starts too, so the
		 * note's first block does not glide from the last note's widths */
		const int32_t pos = (int32_t)(voice->osc.position & 127u);
		const float scale = col_pwmScale(voice);
		const uint16_t *const dTab = (voice->osc.waveform == COL_PWM_SAW) ? oscPwmDSaw : oscPwmDRec;

#pragma GCC unroll 1
		for (i = 0u; i < COL_OSC_MAX; i++) {
			voice->pwPos[i] = col_pwmTarget(pos, voice->rnd[i], scale);
			voice->pwPos0[i] = voice->pwPos[i];
			voice->pwD[i] = dTab[voice->pwPos[i] & 127u];
			voice->pwD0[i] = voice->pwD[i];
		}
	}
}
```

A wavetable change on a legato step is still bound: the async binds on a key change
(`ColloidVoice.c:1502–1503`), so skipping `col_wtbTrigger()` leaves no stale binding.

(2) After `Colloid_isQuiet()` (`:2238–2241`) add:

```c

/*
 * Is the note sounding? (S106 P4; plan §4.7 R2, §5.3.)
 *
 * What:       1 while the amp envelope is in attack, decay or sustain (an open
 *             gate, or a held sus); 0 when idle or releasing.
 * Why:        the one definition of "the note sounds" for the legato rule
 *             (Colloid_triggerVoice(): legato only over a sounding note, SD3)
 *             and for sustain-mode recording, which records s-l only when the
 *             track's note still sounds at the next note-on
 *             (instrumentManager_colloidAmpSounding()).
 * Context:    main loop / render context; one byte read.
 */
uint8_t Colloid_isSounding(const ColloidVoice *voice)
{
	return (uint8_t)(voice->ampEg.stage >= COL_EG_ATTACK &&
	                 voice->ampEg.stage <= COL_EG_SUSTAIN);
}
```

The 64 existing `Colloid_triggerVoice(…, 1u)` / `(…, 0u)` calls in
`tools/dsp_test/modules/colloid.c` keep their meaning: 1 is `COL_TRIG_FIRST`.

### T-16 — `Core/Menu/MenuText.h:552–565` — **Modify** (`stepRollRateNames`)

```c
/*
 * Step-roll display names: the rlt special (S081 R17; S106 P4).
 *
 * What: 14 entries plus the count byte: off, the nine rates (S081: " 48"
 * dropped, "64t" and "128" added), then the S106 P4 values sus, leg, s-l, rel
 * (SEQ_ROLL_SUS .. SEQ_ROLL_REL, sequencer.h). Why: the index is the stored
 * rlt byte; the order follows the user's listing (S106 P4 Q1). Settable on
 * every track; only a Colloid acts on the four new values. Inputs: rlt 0..13.
 * Affiliates: seq_rollPpq, menu_getRollRateName (and the count assert beside
 * it), the STEP rlt clamp, perfBtnTypeNames (overlay roll types 6..14 =
 * indices 1..9 only; the overlay list has no sus/leg/s-l/rel).
 */
static const char stepRollRateNames[][4] = {
    {14},
    {"off"},{"1/8"},{"8tr"},{" 16"},{"16t"},{" 32"},{"32t"},{" 64"},{"64t"},{"128"},
    {"sus"},{"leg"},{"s-l"},{"rel"},
};
```

### T-17 — `Core/Menu/menu.c:7076–7085` — **Modify** (the STEP rlt clamp)

Anchor: `        cell->static_param == PAR_STEP_ROLL) {` inside `menu_clampCellValue()`.

```c
        cell->static_param == PAR_STEP_ROLL) {
        /*
         * STEP rlt clamp (S081 §5.4; S106 P4).
         * What: 0 off, 1..9 the roll rates, 10..13 sus / leg / s-l / rel
         * (SEQ_ROLL_VALUE_MAX, sequencer.h). Inputs: value from the encoder
         * or a pot. Outputs: clamped to 0..13. Affiliates: seq_rollPpq table,
         * stepRollRateNames, SEQ_ROLL_* classes.
         */
        if (*value > SEQ_ROLL_VALUE_MAX)
            *value = SEQ_ROLL_VALUE_MAX;
        return;
    }
```

### T-18 — `Core/Menu/menu.c:13225–13244` — **Modify** (`menu_getRollRateName()`) and **Add** (the count assert)

Comment line `:13227` becomes "writes the rlt label (off, the nine rates, sus, leg, s-l, rel)
for values 0..13 (S106 P4) and clamps larger values to 0 (off)." The bound:

```c
    /* S081 §5.4: off and nine rates; S106 P4: and sus/leg/s-l/rel (0..13). */
    if (value > SEQ_ROLL_VALUE_MAX)
        value = 0u;
```

After the function's closing brace add:

```c

/* S106 P4: one name per rlt value 0..SEQ_ROLL_VALUE_MAX, after the count. */
_Static_assert(sizeof(stepRollRateNames) / sizeof(stepRollRateNames[0]) ==
               SEQ_ROLL_VALUE_MAX + 2u,
               "stepRollRateNames must hold the count byte and one name per rlt value");
```

`menu.c` includes `sequencer.h` (`:47`) and `MenuText.h` (`:35`).

### T-19 — `Core/Menu/MenuLabels.c:43–45`, `:167–168` — **Modify** (the two short and two long strings, plan §3)

```c
    /* S079 step-special compact labels: cdn/tim/rol/rtm/rfl (fix 2, P2);
     * S099 P3: rfl is fil ("Step" "Fill"). S106 P4 (D6, D7): rol is rlt (the
     * roll / trigger special, "Step" "Roll/Trg") and fil is len (the step
     * length, "Step" "% Length"); the identifiers are unchanged (Q18). The
     * retired TEXT_ROLL_SPEED row shares SHORT_ROLL_RATE and has no cell. */
    {"cdn"},{"tim"},{"rlt"},{"rtm"},{"len"},
```

```c
    /* S079 step-special long names (fix 2: Conditin, % Delay; P2: Rhythm).
     * S106 P4: Roll/Trg and % Length (were RollRate and Fill). */
    {"Conditin"},{"% Delay"},{"Roll/Trg"},{"Rhythm"},{"% Length"},
```

The pools' widths are fixed (`shortNames[][4]`, `longNames[][10]`), so the strings cost 0 B. The
`{"RollRate"}` at `:146` (LONG_ROLLRATE, the retired row) is not changed.

### T-20 — `Core/Menu/menu.c:1477–1478` — **Modify** (comment only)

```c
    /* S079 step specials: cdn/tim/rol/rtm/rfl on the STEP page (S099 P3: rfl
     * shows as fil, Step Fill, on the first step screen). S106 P4: they show
     * as rlt "Step" "Roll/Trg" and len "Step" "% Length". */
```

### T-21 — `tools/dsp_test/modules/sequencer.c:185` — **Add** (the state `seq_processRollTicks()` now reads)

After `static uint16_t seq_lenWindow[NUM_TRACKS];`:

```c
/* S106 P4: the step-hold mask the window end clears (sequencer.c). */
static volatile uint8_t seq_susHoldMask;
```

and in `test_len()` (`:331–366`), after the "SQ-LEN: the window closes" check, add the law:

```c
	/* S106 P4: a window end also clears the track's step-hold bit */
	seq_susHoldMask = 0x01u;
	seq_lenStart(0u, 50u);
	for (i = 0u; i < 12u; i++)
		seq_processRollTicks();
	expect(seq_susHoldMask == 0u, "SQ-LEN: a window end clears the step-hold bit");
```

(`i` is the function's own counter, `:333`; `half` is 12 at scale 76.)

### T-22 — host tests HT1 (extend), HT2 (extend) — `seq_rollclass`, `colloid`

**HT1 — `seq_rollclass`, the P4-2 form.** The Makefile rule of C-8 changes:
- the macro extraction adds `--macro SEQ_TRIG_LAYER_MASK --macro SEQ_TRIG_HOLD --macro SEQ_TRIG_LEGATO`;
- add `$(EX) --src $(ROOT)/Core/Hardware/triggerJacks.h --typedef triggerMode --out $(GEN)/rc_trig.h`;
- the function extraction becomes, in this order (each callee before its caller):

  ```make
  	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
  	  --func seq_susHoldClear --func seq_susHoldEnd --func seq_susHoldReleaseAll \
  	  --func seq_triggerVoiceEx --func seq_lenStart --func seq_relStart \
  	  --func seq_firePlainStep --func seq_fireStepTrigger --func seq_stepNoTrigger \
  	  --out $(GEN)/rc_funcs.c
  ```

- a second break, after the first:

  ```make
  	mkdir -p build/break_rollclass_hold
  	sed 's/        seq_susHoldMask |= (uint8_t)(1u << track);/        (void)0;/' \
  	  $(GEN)/rc_funcs.c > build/break_rollclass_hold/rc_funcs.c
  	@grep -q '        (void)0;' build/break_rollclass_hold/rc_funcs.c || \
  	  { echo "seq_rollclass_break_hold: sed did not apply"; exit 1; }
  	$(HOSTCC) -Ibuild/break_rollclass_hold $(HOSTFLAGS) modules/seq_rollclass.c \
  	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break_hold -lm
  	@if ./build/seq_rollclass_break_hold >/dev/null 2>&1; then \
  	  echo "seq_rollclass_break_hold: FAILED (a sus step that sets no hold bit)"; \
  	  exit 1; else echo "seq_rollclass_break_hold: caught (RC-4 fails as expected)"; fi
  ```

The test file's stand-ins become (dependencies only; the functions are the extracted text):

```c
#include "rc_macros.h"
#include "rc_pd.h"
#include "rc_trig.h"

#define NUM_TRACKS 7u
uint16_t stepScale_ticksQ8(uint8_t cc);                  /* StepScale.c */
static uint32_t host_primask;
static uint32_t __get_PRIMASK(void) { return host_primask; }
static void __disable_irq(void) { host_primask = 1u; }
static void __set_PRIMASK(uint32_t p) { host_primask = p; }
static uint8_t  seq_effectiveTrackScale[NUM_TRACKS];
static uint16_t seq_lenWindow[NUM_TRACKS];
static uint8_t  seq_perTrackPattern[NUM_TRACKS];
static volatile uint8_t seq_susHoldMask;
/* recorders: kind D (drop), N (noteOn), O (noteOnNoReset), L (noteOnLayers,
 * with layers), M (MIDI TX), G (gate release, with brk), R (roll begin) */
void trigger_triggerVoice(uint8_t voiceNr, uint8_t onOff);   /* no-op */
void voiceControl_noteOff(uint8_t voice);
void voiceControl_noteOn(uint8_t voice, uint8_t note, uint8_t vel);
void voiceControl_noteOnNoReset(uint8_t voice, uint8_t note, uint8_t vel);
void voiceControl_noteOnLayers(uint8_t voice, uint8_t note, uint8_t vel, uint8_t layers);
void midiOut_trackTrigger(uint8_t track, uint8_t scene, uint8_t note, uint8_t vel);
void instrumentManager_requestGateRelease(uint8_t track, uint8_t brk);
static void seq_rollBegin(uint8_t track, const pat_step_specials_t *sp);
void seq_triggerVoiceEx(uint8_t voiceNr, uint8_t vol, uint8_t note,
                        uint8_t reset, uint8_t flags);   /* the header's prototype */
#include "rc_funcs.c"
```

**Laws (P4-2; RC-1 and RC-3 as at P4-1; RC-2 is narrowed):** each law runs with track 2,
scale 76 (24 ticks), velocity 90, note 60, fill 50 unless it says otherwise, a pre-set
`seq_lenWindow[2] = 77` and a pre-set hold bit 2 where it says "pre-set bit".
- **RC-2:** for v = 0 and every v in 14..255: events exactly D, N(vel 90, note 60), M; window
  12; a pre-set bit is cleared.
- **RC-4 (sus 10):** D, L with `layers == SEQ_TRIG_HOLD`, M; window 0; bit 2 set.
- **RC-5 (leg 11):** D, L with `layers == SEQ_TRIG_LEGATO`, M; window 12; a pre-set bit is
  cleared and stays clear.
- **RC-6 (s-l 12):** D, L with `layers == (SEQ_TRIG_HOLD | SEQ_TRIG_LEGATO)`, M; window 0;
  bit 2 set.
- **RC-7 (rel 13 with a trigger):** D, N, M; window = the release window: fill 100 → 24,
  fill 50 → 12, fill 0 → 1, fill 200 → 24; a pre-set bit is cleared.
- **RC-8 (an empty step):** `seq_stepNoTrigger()` with v = 13: no event, window as RC-7's
  values; with every other v of 0..255: no event, window still 77.
- **RC-9 (the mask helpers):** `seq_triggerVoiceEx(2, 90, 60, 0, 0)` gives D, O, M and keeps a
  pre-set bit; `seq_susHoldEnd(2)` on a set bit gives exactly one G(2, brk 0) and clears it, a
  second call gives none; with bits {0, 2, 6} set, `seq_susHoldReleaseAll()` gives exactly
  G(0), G(2), G(6) with brk 0 and leaves the mask 0; PRIMASK is restored (`host_primask` back
  to its value before the call).

**HT2 — `colloid` (extend).** `tools/dsp_test/modules/colloid.c`: append `G_LEG, G_HOLD` before
`G_N` in the group enum (`:149–151`) and `"CO-LEG", "CO-HOLD"` at the end of `g_name[]`
(`:152–157`); add the two functions below beside `test_gate()`, and call them **after the last existing law**,
`test_mono();` in `main()` (`:2251`):

```c
	test_hold();   /* S106 P4: after the existing laws (host RNG order) */
	test_leg();
```

They must run last: each Colloid trigger draws from the host RNG stand-in, and run earlier they
shift the sequence the existing CO-PWG law sees, which then trips (measured on the scratch
build: CO-PWG 1 failure with the calls after `test_change()`, 0 after `test_mono()`). The Colloid source is already compiled whole
(`--body`), so `Colloid_isSounding()` and the `COL_TRIG_*` macros are the firmware's.

```c
/* CO-HOLD (S106 P4, plan §5.3): the open gate holds; a release with the row
 * off releases; with the row on and the transport running it holds (D3);
 * a plain trigger after an open gate gives the note a normal gate (Q5). */
static void test_hold(void)
{
	unsigned b;

	voice_init(); host_running = 1u; V.sustain = 0u;
	V.attack = 0u; V.decay = 0u; V.sustainLevel = 0.5f; V.release = 40u;
	Colloid_triggerVoice(&V, 0u, 100u, 63u, 0x7FFFFFFFu, COL_TRIG_FIRST);
	for (b = 0u; b < 4000u; b++)
		block();
	if (V.ampEg.stage == COL_EG_RELEASE || V.ampEg.stage == COL_EG_IDLE)
		fail(G_HOLD, "the open gate did not hold", V.ampEg.stage, b);
	Colloid_gateRelease(&V, 0u);
	block();
	if (V.ampEg.stage != COL_EG_RELEASE)
		fail(G_HOLD, "a release did not end the open gate", V.ampEg.stage, 0);

	voice_init(); host_running = 1u; V.sustain = 1u;
	V.attack = 0u; V.decay = 0u; V.sustainLevel = 0.5f;
	Colloid_triggerVoice(&V, 0u, 100u, 63u, 0x7FFFFFFFu, COL_TRIG_FIRST);
	for (b = 0u; b < 100u; b++)
		block();
	Colloid_gateRelease(&V, 0u);
	block();
	if (V.ampEg.stage == COL_EG_RELEASE || V.ampEg.stage == COL_EG_IDLE)
		fail(G_HOLD, "col_sustain on did not hold past the release (D3)", V.ampEg.stage, 0);
	host_running = 0u;
	block();
	if (V.ampEg.stage != COL_EG_RELEASE)
		fail(G_HOLD, "stopped, col_sustain alone did not hold", V.ampEg.stage, 0);

	voice_init(); host_running = 1u; V.sustain = 0u;
	V.attack = 0u; V.decay = 0u; V.sustainLevel = 0.5f;
	Colloid_triggerVoice(&V, 0u, 100u, 63u, 0x7FFFFFFFu, COL_TRIG_FIRST);
	for (b = 0u; b < 50u; b++)
		block();
	Colloid_triggerVoice(&V, 0u, 100u, 63u, 64u, COL_TRIG_FIRST);
	block();
	block();
	if (V.ampEg.stage == COL_EG_RELEASE)
		fail(G_HOLD, "a plain trigger's two-block gate ended early", V.ampEg.stage, 2);
	block();
	if (V.ampEg.stage != COL_EG_RELEASE)
		fail(G_HOLD, "a plain trigger after an open gate kept holding", V.ampEg.stage, 3);
}

/* CO-LEG (S106 P4, plan §5.3, Q25, SD3): a legato trigger over a sounding
 * note keeps the stages, the draws and the pwm widths, changes the note and
 * sets the gate; over a silent or releasing voice it restarts; without
 * COL_TRIG_FIRST it keeps the gate. */
static void test_leg(void)
{
	int16_t rnd[COL_OSC_MAX];
	uint8_t pw[COL_OSC_MAX];
	uint8_t a, f, p;
	unsigned b;

	voice_init(); host_running = 1u; V.sustain = 0u;
	Colloid_setOscType(&V, 2u);                       /* pwm */
	V.attack = 0u; V.decay = 0u; V.sustainLevel = 0.5f;
	Colloid_triggerVoice(&V, 0u, 100u, 63u, 200000u, COL_TRIG_FIRST);
	(void)run_until_stage(&V.ampEg, COL_EG_SUSTAIN, 5000u);
	memcpy(rnd, V.rnd, sizeof(rnd));
	memcpy(pw, V.pwPos, sizeof(pw));
	a = V.ampEg.stage; f = V.fltEg.stage; p = V.pitchEg.stage;
	Colloid_triggerVoice(&V, 0u, 90u, 70u, 5514u, COL_TRIG_FIRST | COL_TRIG_LEGATO);
	if (V.ampEg.stage != a || V.fltEg.stage != f || V.pitchEg.stage != p)
		fail(G_LEG, "a legato note restarted an envelope", V.ampEg.stage, a);
	if (memcmp(rnd, V.rnd, sizeof(rnd)) != 0)
		fail(G_LEG, "a legato note re-drew the oscillators", 0, 0);
	if (memcmp(pw, V.pwPos, sizeof(pw)) != 0)
		fail(G_LEG, "a legato note moved the pwm widths", 0, 0);
	if (V.note != 70u || V.gateLeft != 5514)
		fail(G_LEG, "a legato note did not take its note and gate", V.note, V.gateLeft);
	Colloid_triggerVoice(&V, 0u, 90u, 72u, 9999u, COL_TRIG_LEGATO);
	if (V.gateLeft != 5514)
		fail(G_LEG, "a legato trigger without COL_TRIG_FIRST changed the gate", V.gateLeft, 5514);

	voice_init(); host_running = 1u;                  /* amp idle */
	Colloid_triggerVoice(&V, 0u, 90u, 70u, 5514u, COL_TRIG_FIRST | COL_TRIG_LEGATO);
	if (V.ampEg.stage != COL_EG_ATTACK)
		fail(G_LEG, "a legato trigger on a silent voice did not start (SD3)", V.ampEg.stage, 1);

	voice_init(); host_running = 1u; V.sustain = 0u; V.release = 60u;
	Colloid_triggerVoice(&V, 0u, 100u, 63u, 64u, COL_TRIG_FIRST);
	for (b = 0u; b < 3u; b++)
		block();
	if (V.ampEg.stage != COL_EG_RELEASE)
		fail(G_LEG, "setup: the note did not release", V.ampEg.stage, 4);
	Colloid_triggerVoice(&V, 0u, 90u, 70u, 5514u, COL_TRIG_FIRST | COL_TRIG_LEGATO);
	if (V.ampEg.stage != COL_EG_ATTACK)
		fail(G_LEG, "a legato trigger on a releasing voice did not restart", V.ampEg.stage, 1);
}
```

`run_until_stage()` and `block()` are the file's existing helpers (`:483`, `:173–177`);
`V.pwPos` is `uint8_t[COL_OSC_MAX]` and `V.rnd` is `int16_t[COL_OSC_MAX]`
(`ColloidVoice.h:364–366`).

Add a break to the `colloid` rule (`tools/dsp_test/Makefile`, before the `break_col_latch` block, `:939`):

```make
	mkdir -p build/break_col_leg
	sed 's/if (legato)$$/if (0)/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_leg/ColloidVoice.host.c
	@grep -q 'if (0)$$' build/break_col_leg/ColloidVoice.host.c || \
	  { echo "colloid_break_leg: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_leg $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_leg -lm
	@if ./build/colloid_break_leg >/dev/null 2>&1; then \
	  echo "colloid_break_leg: FAILED (a legato note that re-draws not caught)"; exit 1; \
	else echo "colloid_break_leg: caught (law CO-LEG fails as expected)"; fi
```

(`$$` is the Makefile's literal `$`.) The pattern `if (legato)$` matches only the early-return
guard; the stage guard reads `if (!legato) {`. The existing `if (0)` break of
`break_col_slew` greps its own build directory, so the two do not collide.

### T-23 — host test HT3 — **New file** `tools/dsp_test/modules/im_trigger.c` and a Makefile rule (SD5)

Add `im_trigger` to `.PHONY` and to `all:` (after `instrument_manager`), and the rule after the
`instrument_manager` rule:

```make
# S106 P4: the trigger funnel's flags (laws IT-* in modules/im_trigger.c):
# the Colloid's open gate and legato bit, the Tetrakt's layer mask. Break:
# the Tetrakt gets layers unmasked (IT-2 must fail).
im_trigger: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.h \
	  --macro INSTRUMENT_SLOT_COUNT --typedef instrument_type_t --out $(GEN)/imt_types.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneData.h \
	  --macro SCENE_TRACK7_DECAY_LAYERS --out $(GEN)/imt_scene.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_TRIG_LAYER_MASK --macro SEQ_TRIG_HOLD --macro SEQ_TRIG_LEGATO \
	  --out $(GEN)/imt_flags.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Colloid/ColloidVoice.h \
	  --macro COL_TRIG_FIRST --macro COL_TRIG_LEGATO --out $(GEN)/imt_col.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.c \
	  --func instrumentManager_triggerTrack --out $(GEN)/imt_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/im_trigger.c -o build/im_trigger -lm
	./build/im_trigger
	mkdir -p build/break_imt
	sed 's/(uint8_t)(layers & SEQ_TRIG_LAYER_MASK),/layers,/' \
	  $(GEN)/imt_funcs.c > build/break_imt/imt_funcs.c
	@grep -q '^ *layers,$$' build/break_imt/imt_funcs.c || \
	  { echo "im_trigger_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_imt $(HOSTFLAGS) modules/im_trigger.c -o build/im_trigger_break -lm
	@if ./build/im_trigger_break >/dev/null 2>&1; then \
	  echo "im_trigger_break: FAILED (unmasked Tetrakt layers not caught)"; exit 1; \
	else echo "im_trigger_break: caught (IT-2 fails as expected)"; fi
```

**The test file** includes `imt_types.h`, `imt_scene.h`, `imt_flags.h`, `imt_col.h`, then the
stand-ins, then `imt_funcs.c`. Stand-ins (dependencies of the extracted funnel only):
- the state it writes: `static float instrumentManager_gateFade[INSTRUMENT_SLOT_COUNT];` and
  `static float instrumentManager_gateFadeStep[INSTRUMENT_SLOT_COUNT];`;
- `static instrument_type_t host_type[INSTRUMENT_SLOT_COUNT];` and
  `static instrument_type_t instrumentManager_slotType(uint8_t slot) { return host_type[slot]; }`;
- `static void instrumentManager_applySlot6AlternateDecay(uint8_t alt) { (void)alt; }`;
- one opaque runtime type per engine (`typedef struct { int unused; } DrumVoice;` … for
  Drum, Snare, Cymbal, HiHat, Alkaline, Colloid, Katran) and
  `typedef struct { uint8_t layerOn; } TetraktVoice;`, with one static instance each and the
  eight `instrumentManager_*Runtime(uint8_t slot)` accessors returning it (names exactly as in
  the funnel: `instrumentManager_drumRuntime`, `_snareRuntime`, `_cymbalRuntime`,
  `_hihatRuntime`, `_alkalineRuntime`, `_colloidRuntime`, `_tetraktRuntime`,
  `_katranRuntime`);
- recorders for `Drum_triggerVoice`, `Snare_triggerVoice`, `Cymbal_triggerVoice`,
  `HiHat_triggerVoice`, `Alkaline_triggerVoice`, `Colloid_triggerVoice` (records
  `stepSamples` and `first`), `Tetrakt_triggerVoice` (records `layers`), `Katran_triggerVoice`
  and `midiOut_trackLayers` (records its `layers` argument), each with the parameter list of
  the funnel's call;
- `static uint32_t seq_trackStepSamples(uint8_t track) { return 5000u + track; }`,
  `static uint8_t seq_getTrackPlayedScene(uint8_t t) { (void)t; return 0u; }`,
  `static void instrumentManager_track7LayerDecays(uint8_t out[SCENE_TRACK7_DECAY_LAYERS]) { memset(out, 0, SCENE_TRACK7_DECAY_LAYERS); }`.

**Laws:**
- **IT-1 (Colloid, COL and CLX):** with `reset` 1: layers 0 → `stepSamples ==
  seq_trackStepSamples(track)` and `first == COL_TRIG_FIRST`; `SEQ_TRIG_HOLD` → `stepSamples
  == 0x7FFFFFFF`, `first == COL_TRIG_FIRST`; `SEQ_TRIG_LEGATO` → the step length and `first ==
  (COL_TRIG_FIRST | COL_TRIG_LEGATO)`; both → `0x7FFFFFFF` and both bits. With `reset` 0 and
  `SEQ_TRIG_LEGATO`: `first == COL_TRIG_LEGATO`. Track 6 (slot 5) gets
  `seq_trackStepSamples(6)`.
- **IT-2 (Tetrakt):** layers `0x45` → the Tetrakt gets 5 and the MIDI TX gets 5; layers
  `0x40` and `0x80` → the Tetrakt gets 0 and the MIDI TX gets the runtime's `layerOn`
  (set to 9 in the test).
- **IT-3 (every other type):** DRM, SNR, CYM, HAT, ALK, ALX and KAT each get exactly one
  trigger with the given velocity and note, whatever the flags, and the slot's gate fade is
  1.0 after the call.

---

## 3. Step P4-3 — the sustain-mode setting's storage (plan §4.6, §5.6, Q2)

Nothing is visible: the cell arrives in P4-4 (R-15). Every touch point of `track_auto_smooth`
(§2.1 of the plan, plus the four C3 sites) gets its `track_sustain_mode` twin. Entry order is
build order: the parameter id first, then the field with all three size asserts together.

### S-1 — `Core/Bank/Scene/Preset/ParameterArray.h:356`, `:380–381` — **Add** (`PAR_TRACK_SUSTAIN`)

Anchor: `	PAR_BPM_FINE,` followed by a blank line and `	NUM_PARAMS = 384,`. Insert after
`PAR_BPM_FINE,`:

```c

	/*
	 * S106 P4: per-track sustain mode mirror (`sus`, Track, Sustain).
	 *
	 * What: off/on display/edit mirror of the active track's sustain mode in
	 * the viewed Scene's Pattern region (1 = live notes held longer than a
	 * step record as sus/s-l/rel, and a live single on a Colloid holds to its
	 * key-up; S106 P4 plan §4.6). Why: the STEP track page's third screen edits
	 * it. Appended after PAR_BPM_FINE so no established Global id is
	 * renumbered; NUM_PARAMS stays 384. Inputs: pat_applyTrackSettingsToMenu().
	 * Outputs: edits commit through menu_cellCommitValue() to
	 * pat_setTrackSustain(); the bulk Global apply (menu_sendAllGlobals(), the
	 * deferred apply walk) is a no-op for this id; settings.cfg has no key for
	 * it. Affiliates: pat_scene_region_t.track_sustain_mode, SEQ_PAGE sub-page 3
	 * cell 0 (MENU_SEQ_TRACK_SUS_SUBPAGE).
	 */
	PAR_TRACK_SUSTAIN,
```

After the assert at `:380–381` add:

```c
/* S106 P4: the sus mirror also consumes existing parameter_values[] capacity. */
_Static_assert(PAR_TRACK_SUSTAIN < NUM_PARAMS,
               "S106 P4 sus mirror must stay inside NUM_PARAMS");
```

### S-2 — the region field and its three size asserts — **Add / Modify** (RAM row P)

All four edits in one entry: the build fails between them.

(1) `Core/Bank/Scene/Pattern/PatternData.h:142` — after `    uint8_t track_auto_smooth;` add:

```c
    /*
     * Per-track sustain mode (S106 P4, the STEP track setting `sus` / Track /
     * Sustain; plan §4.6, decided Q2).
     *
     * What: bit N set = track N is in sustain mode: a live note held longer
     * than one step records with the rlt values sus / s-l and its release with
     * rel or len (LiveRecord, plan §4.7), and a live single on a Colloid holds
     * until its key-up (the key hold, plan §4.8). 0 = off, the default.
     * Playback acts on the stored rlt values whatever this is. Why: a Pattern
     * setting beside lop and rmp; the S106 P5 arpeggiator sets it on when a
     * track's generator becomes the arp (D4). A zero-filled region and every
     * existing PAT4 file read as "off". Inputs: STEP track page edits
     * (sub-page 3), Scene/Pattern loads, copy/clear. Outputs:
     * pat_trackSustain() (LiveRecord, seq_keyHoldFlags()). Storage: byte 6 of
     * each track's 16-byte PAT4 track header (0/1; the byte was reserved and
     * written as zero, so the file version stays 2). RAM: 1 byte per region
     * (17 B across pat_regions[16] and pat_background_region): the region is
     * 10,529 B. The struct is packed, so the compiler already treats every
     * member as unaligned; SCB->CCR.UNALIGN_TRP is clear. Affiliates:
     * pat_setTrackSustain()/pat_trackSustain(), filesystem.c PAT4 writer and
     * filesystem_patternApplyTrackHeader(), PRESET_TRACK_REGION_BITS.
     */
    uint8_t track_sustain_mode;
```

(2) `PatternData.h:147–150` — the assert:

```c
_Static_assert(sizeof(pat_scene_region_t) ==
               (PAT_STEPS_PER_SCENE * 2u) + (PAT_STACK_SIZE * 32u) +
               512u + 33u,
               "pat_scene_region_t size must match the Pattern budget (S106 P4: +1 B sustain mode)");
```

(3) `Core/Bank/Scene/Pattern/PatternData.c:44–47` — the same assert, the same new form.

(4) `Core/Bank/Scene/Preset/presetManager.c:3552–3553` and `:3570–3574` — the identity list and
its assert:

```c
#define PRESET_TRACK_REGION_BITS(X) \
    X(track_loop_exclude) X(track_auto_smooth) X(track_sustain_mode)
```

```c
_Static_assert(sizeof(pat_scene_region_t) ==
               (PAT_STEPS_PER_SCENE * 2u) + (PAT_STACK_SIZE * 32u) +
               512u + 33u,
               "pat_scene_region_t changed: classify the new field in the "
               "S098 field lists (presetManager.c)");
```

`PRESET_TRACK_REGION_BITS` feeds both the per-track identity match (`:3670`) and the per-track
copy (`:4062`), so the Scene-switch identity rule (S098 P1) and the track copy see the bit with
no further edit. Add to the comment block above the lists (after "copied whole."):

```c
 * S106 P4: track_sustain_mode is a per-track bit like lop and rmp: a track
 * whose sustain mode differs is not identical, and the track copy carries it.
```

### S-3 — `PatternData.c:1040` — **Add** (region init)

After `    region->track_auto_smooth = 0u;` in `pat_initRegion()` (`:989–1041`; reached from `pat_initScene()` and `pat_rawRegionReset()`):

```c
    /* S106 P4: every track starts with sustain mode off. */
    region->track_sustain_mode = 0u;
```

### S-4 — `PatternData.c:2361–2362` — **Add** (the whole-region copy)

In `pat_rawRegionCopyBody()`, after `    dst->track_auto_smooth = src->track_auto_smooth;`:

```c
    /* S106 P4: the sustain mode travels with a Scene copy. */
    dst->track_sustain_mode = src->track_sustain_mode;
```

`pat_snapshotScene()` (`:115–121`) copies the whole struct with `memcpy` and needs nothing.

### S-5 — `PatternData.c:1510` and `PatternData.h:536` — **Add** (setter and getter)

After `pat_trackAutoSmooth()` (its closing brace at `:1510`):

```c

/*
 * Per-track sustain mode setter/getter (S106 P4, `sus`; plan §4.6).
 *
 * What: pat_setTrackSustain() sets (on = 1) or clears the track's bit in the
 * resident region and marks the Scene's Pattern dirty only on change;
 * pat_trackSustain() reports the bit (0 for invalid coordinates, so an
 * unknown Scene is "off"). Why: the flag is Pattern data persisted in the PAT4
 * track header and travelling with Pattern copy/clear, exactly like lop and
 * rmp. Inputs: Scene, track, flag. Outputs: region byte, Pattern AutoSave
 * dirty. Accessors: menu_cellCommitValue() (the sus cell), copyClearService.c,
 * LiveRecord (liveRec_holdEligible()), seq_keyHoldFlags(); the S106 P5
 * arpeggiator's auto-on (D4). Context: foreground. Affiliates:
 * pat_scene_region_t.track_sustain_mode.
 */
void pat_setTrackSustain(uint8_t scene_index, uint8_t track, uint8_t on)
{
    pat_scene_region_t *region = pat_sceneRegionMut(scene_index);
    uint8_t bit;
    uint8_t next;

    if (!region || !pat_trackValid(track))
        return;
    bit = (uint8_t)(1u << track);
    next = on ? (uint8_t)(region->track_sustain_mode | bit)
              : (uint8_t)(region->track_sustain_mode & (uint8_t)~bit);
    if (next == region->track_sustain_mode)
        return;
    region->track_sustain_mode = next;
    pat_markSceneDirty(scene_index);
}

uint8_t pat_trackSustain(uint8_t scene_index, uint8_t track)
{
    const pat_scene_region_t *region = pat_sceneRegion(scene_index);

    if (!region || !pat_trackValid(track))
        return 0u;
    return (uint8_t)((region->track_sustain_mode >> track) & 1u);
}
```

`PatternData.h`, after `uint8_t pat_trackAutoSmooth(uint8_t scene_index, uint8_t track);`:

```c

/*
 * Per-track sustain mode (S106 P4, `sus`): set/clear the bit of one track
 * (marks the Pattern dirty on change); read it (0 when invalid). Clients:
 * Menu STEP track page (sus cell), copy/clear, LiveRecord, seq_keyHoldFlags().
 */
void pat_setTrackSustain(uint8_t scene_index, uint8_t track, uint8_t on);
uint8_t pat_trackSustain(uint8_t scene_index, uint8_t track);
```

### S-6 — `PatternData.c:1381` — **Add** (the menu mirror)

In `pat_applyTrackSettingsToMenu()`, after the `PAR_TRACK_AUTO_SMOOTH` line:

```c
    /* S106 P4: sus mirror (1 = sustain mode on). */
    parameter_values[PAR_TRACK_SUSTAIN] =
        (uint8_t)((region->track_sustain_mode >> track) & 1u);
```

### S-7 — `Core/Hardware/SD/filesystem.c:3463–3465` — **Add** (PAT4 writer, byte 6)

In `filesystem_patternBuildHeader()`, after the byte 5 store
(`            (uint8_t)((region->track_auto_smooth >> track) & 1u);`):

```c
        /* S106 P4: byte 6 stores the sustain mode (1 = on). The byte was
         * reserved and written as zero, so older files read "off" and the
         * PAT4 version stays 2. */
        header[base + 6u] =
            (uint8_t)((region->track_sustain_mode >> track) & 1u);
```

Every Pattern header is built here, AutoSave's included (callers `:16735`, `:16902`, `:22029`).

### S-8 — `filesystem.c:3466` — **Add** (`filesystem_patternApplyTrackHeader()`, after the writer)

After the closing brace of `filesystem_patternBuildHeader()` (`:3466`):

```c

/*
 * Apply a v4 Pattern header's globals and track headers to a region (S106
 * P4; plan §5.6).
 *
 * What:       bytes 32/33 -> pattern_change_bar / pattern_next; for each
 *             track t, the 16-byte track header at 48 + 16 t: byte 0 length,
 *             1 scale, 2 shuffle, 3 play mode, 4 the looper exclusion (bit t of
 *             track_loop_exclude), 5 the automation ramp mode (bit t of
 *             track_auto_smooth), 6 the sustain mode (bit t of
 *             track_sustain_mode). Any nonzero byte 4/5/6 sets the bit; 0
 *             (every file written before the byte existed) reads loopable /
 *             ramps off / sustain off. The three masks are cleared first.
 *             Bytes 7..15 stay reserved.
 * Why:        the three readers (a Pattern Load's phase 47, the Scene/Bank
 *             Pattern stream's phase 8, the AutoSave boot read) repeated this
 *             loop line for line; one decode keeps them equal, shrinks
 *             filesystem.c, and is what the host test checks against
 *             filesystem_patternBuildHeader() (the same byte map).
 * Inputs:     region (not NULL: the callers check it); header: the file's
 *             first PATTERN_FILE_HEADER_BYTES bytes (staging_buf).
 * Outputs:    the region's Pattern globals and per-track settings; the
 *             payload (address, bitmap, pool) is read by the callers.
 * Affiliates: filesystem_patternBuildHeader(), pat_scene_region_t.
 */
static void filesystem_patternApplyTrackHeader(pat_scene_region_t *region,
                                                const uint8_t *header)
{
    uint8_t track;

    region->pattern_change_bar = header[32];
    region->pattern_next = header[33];
    region->track_loop_exclude = 0u;
    region->track_auto_smooth = 0u;
    region->track_sustain_mode = 0u;
    for (track = 0u; track < NUM_TRACKS; track++) {
        const uint16_t base = (uint16_t)(48u +
            track * PATTERN_FILE_TRACK_HEADER_BYTES);

        region->track_length[track] = header[base];
        region->track_scale[track] = header[base + 1u];
        region->track_shuffle[track] = header[base + 2u];
        /* S078 §4.5: byte 3 = play mode (old files zero-filled -> fwd). */
        region->track_play_mode[track] = header[base + 3u];
        /* S080 P2 Defect 8a: byte 4 = looper exclusion (old files 0). */
        if (header[base + 4u] != 0u)
            region->track_loop_exclude |= (uint8_t)(1u << track);
        /* S081 P2: byte 5 = automation ramp mode (old files 0). */
        if (header[base + 5u] != 0u)
            region->track_auto_smooth |= (uint8_t)(1u << track);
        /* S106 P4: byte 6 = sustain mode (old files 0 = off). */
        if (header[base + 6u] != 0u)
            region->track_sustain_mode |= (uint8_t)(1u << track);
    }
}
```

### S-9 — `filesystem.c:14343–14362` — **Modify** (reader 1: phase 47)

Replace the lines from `            uint8_t track;` through the loop's closing brace (`:14343–14362`,
inside `if (op_item_offset >= extension_bytes) {`) with:

```c
            /* S106 P4: the shared decode (byte 6 = sustain mode). */
            filesystem_patternApplyTrackHeader(region, staging_buf);
```

`op_stream_index = 0u; op_phase = 48u; return;` (`:14363–14365`) stay.

### S-10 — `filesystem.c:16581`, `:16584–16602` — **Modify** (reader 2: phase 8)

Remove `            uint8_t track;` (`:16581`). Replace `:16584–16602` (from
`region->pattern_change_bar = staging_buf[32u];` through the loop's closing brace) with:

```c
            /* S106 P4: the shared decode (byte 6 = sustain mode). */
            filesystem_patternApplyTrackHeader(region, staging_buf);
```

The `region` null check (`:16583`) stays before it.

### S-11 — `filesystem.c:32560`, `:32593–32611` — **Modify** (reader 3: `filesystem_bootReaderReadPatternFile()`)

Remove `    uint8_t track;` (`:32560`; the loop was its only use). Replace `:32593–32611` with:

```c
    /* S106 P4: the shared decode (byte 6 = sustain mode). */
    filesystem_patternApplyTrackHeader(region, staging_buf);
```

### S-12 — `Core/Menu/CopyClear/copyClearService.c:879–881`, `:1060` — **Add** (track copy and clear; C3)

After the track-copy `pat_setTrackAutoSmooth(…);` (`:879–881`):

```c
                /* S106 P4: the sustain mode is part of a track copy. */
                pat_setTrackSustain(job->scene, job->track,
                                    pat_trackSustain(src->scene, src->track));
```

After the track-clear `pat_setTrackAutoSmooth(job->scene, job->track, 0u);` (`:1060`):

```c
            /* S106 P4: a cleared track's sustain mode is off again. */
            pat_setTrackSustain(job->scene, job->track, 0u);
```

### S-13 — `Core/Menu/menu.c:1361` — **Add** (the dtype entry; C3)

After `    [PAR_BPM_FINE] = DTYPE_0B127,`:

```c
    /* S106 P4: the STEP track page's sus cell (off/on). */
    [PAR_TRACK_SUSTAIN] = DTYPE_ON_OFF,
```

### S-14 — `menu.c:20529–20543` — **Modify** (the mirror case in `menu_parseGlobalParam()`; C3)

Add `    case PAR_TRACK_SUSTAIN:` after `    case PAR_TRACK_AUTO_SMOOTH:` (`:20530`), and in the case's
comment replace "(lop, chain; S081 P2 rmp)" with "(lop, chain; S081 P2 rmp; S106 P4 sus)".
`menu_sendAllGlobals()` replays every id from `PAR_BEGINNING_OF_GLOBALS` to `NUM_PARAMS`
(`menu.c:20367`), so without this case a settings load would reach the default path with the
mirror's stale value.

### S-15 — host test HT6 `pat4_trackhdr` — **New file** `tools/dsp_test/modules/pat4_trackhdr.c` and a Makefile rule

Add `pat4_trackhdr` to `.PHONY` and `all:` (after `scene_identity`), and the rule after the
`scene_identity` rule (`:472–489`):

```make
# S106 P4: the PAT4 track header, writer against the shared reader (laws PH-*
# in modules/pat4_trackhdr.c). Break: the reader takes byte 5 for byte 6
# (PH-1 must fail).
pat4_trackhdr: | $(GEN)
	$(EX) --src $(ROOT)/config.h --macro PAT_STACK_SIZE --out $(GEN)/ph_cfg.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/PatternData.h \
	  --macro NUM_TRACKS --macro NUM_STEPS --macro PATTERN_FILE_VERSION \
	  --macro PATTERN_FILE_FIXED_HEADER_BYTES --macro PATTERN_FILE_PARAMETER_BYTES \
	  --macro PATTERN_FILE_TRACK_HEADER_BYTES --macro PATTERN_FILE_HEADER_BYTES \
	  --typedef pat_scene_region_t --out $(GEN)/ph_pd.h
	$(EX) --src $(ROOT)/Core/Hardware/SD/filesystem.c \
	  --func filesystem_patternBuildHeader --func filesystem_patternApplyTrackHeader \
	  --out $(GEN)/ph_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/pat4_trackhdr.c -o build/pat4_trackhdr -lm
	./build/pat4_trackhdr
	mkdir -p build/break_ph
	sed 's/if (header\[base + 6u\] != 0u)/if (header[base + 5u] != 0u)/' \
	  $(GEN)/ph_funcs.c > build/break_ph/ph_funcs.c
	@! grep -q 'header\[base + 6u\] != 0u' build/break_ph/ph_funcs.c || \
	  { echo "pat4_trackhdr_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_ph $(HOSTFLAGS) modules/pat4_trackhdr.c \
	  -o build/pat4_trackhdr_break -lm
	@if ./build/pat4_trackhdr_break >/dev/null 2>&1; then \
	  echo "pat4_trackhdr_break: FAILED (byte 6 read from byte 5 not caught)"; exit 1; \
	else echo "pat4_trackhdr_break: caught (PH-1 fails as expected)"; fi
```

**The test file** includes `ph_cfg.h`, `ph_pd.h`, then `ph_funcs.c` (the two functions need only
`memset`, from the prelude). It uses two `static pat_scene_region_t` objects (each 10,529 B,
statics, not stack) and one `uint8_t header[PATTERN_FILE_HEADER_BYTES]`.

**Laws:**
- **PH-1 (round trip):** a region with, per track t, length `t + 1`, scale `70 + t`, shuffle
  `3 t`, play mode `t % 6`, and `track_loop_exclude = 0x55`, `track_auto_smooth = 0x2A`,
  `track_sustain_mode = 0x63`, `pattern_change_bar = 3`, `pattern_next = 9`; build the header,
  apply it to a second region pre-filled with `0xA5`: every one of those fields is equal.
- **PH-2 (byte 6):** after the build, `header[48 + 16 t + 6] == ((0x63 >> t) & 1)` for each t;
  a header whose bytes 6 are all 0 applies `track_sustain_mode == 0` (an older file is "off");
  a byte 6 of `0xFF` sets the bit.
- **PH-3 (bytes 4/5 unchanged; stale bits cleared):** a header with only byte 4 of track 2 and
  byte 5 of track 5 set applies `track_loop_exclude == 0x04`, `track_auto_smooth == 0x20`,
  `track_sustain_mode == 0` onto a region whose three masks were `0x7F`.
- **PH-4 (size):** `sizeof(pat_scene_region_t) == NUM_TRACKS * NUM_STEPS * 2 + PAT_STACK_SIZE *
  32 + 512 + 33` (the extracted typedef, the asserted budget).

---

## 4. Step P4-4 — recording in sustain mode, then the third track-settings screen (plan §4.7, §5.7, §4.6 menu)

Order: R-1 .. R-14 (the recording machinery; still invisible, because no cell can turn the
mode on), then R-15 .. R-21 (the cell: the mode becomes settable and recording visible), then
R-22 .. R-24 (tests). The live sound is unchanged in this step: the key hold is P4-5.

### R-1 — `Core/Sequencer/LiveRecord.h:60–64`, `:85–99`, `:130` — **Add** (key flags, `keyFlags`, `liveRec_gestureRelease()`)

(1) After the trigger-sources enum (`LIVEREC_SRC_MIDI` … `};`, `:60–64`):

```c

/*
 * Sustain-mode key flags of a hit (S106 P4; plan §4.7, Q22).
 *
 * LIVEREC_KEY_NOTE      a note-mode key's note: a MIDI note in normal or layer
 *                       mode, or a chromatic-keyboard single (both through
 *                       midiNoteMode_noteOn()). Its release is the track's
 *                       last note-mode key-up (midiNoteMode_noteOff()).
 * LIVEREC_KEY_OVERLAY   an overlay gesture's held hit: a single, or a flam's
 *                       main hit (buttonHandler_overlayReport()). Its release
 *                       is the gesture's end (liveRec_rollRelease()).
 * LIVEREC_KEY_SOUNDING  with NOTE: the slot is a Colloid whose note sounded
 *                       (amp attack, decay or sustain) at the note-on, so a
 *                       note inside an open hold records s-l (R2).
 * 0: not a sustain-mode key (a roll hit, a flam grace, a paraphonic event).
 * The flags only describe the key; whether a hold opens depends on the
 * track's sustain mode in the recording Scene (liveRec_holdEligible()).
 */
#define LIVEREC_KEY_NOTE      0x01u
#define LIVEREC_KEY_OVERLAY   0x02u
#define LIVEREC_KEY_SOUNDING  0x04u
```

(2) In `liveRec_trigger_t`, after `    uint8_t autoValue[4];` (`:98`) add the field, and append to
the struct's comment block (after "Stack only (+15 B per record)."):

```c
    uint8_t keyFlags;     /* S106 P4: LIVEREC_KEY_* (0 = not a sustain-mode key) */
```

```c
 * S106 P4: keyFlags (LIVEREC_KEY_*) marks a sustain-mode key's hit; every
 * constructor sets it (the overlay report by kind; MidiNoteModes with its
 * memset and the note-mode flags). Stack only (+1 B).
```

(3) After `void    liveRec_rollRelease(uint8_t track);` (`:130`):

```c
/* S106 P4: a held gesture's release, for either source (LIVEREC_KEY_NOTE or
** LIVEREC_KEY_OVERLAY) with its arrival age: ends the track's held roll
** (overlay only) or a hold opened by that source, writing R1/R3 (plan §4.7).
** liveRec_rollRelease(track) is the overlay form with age 0. */
void    liveRec_gestureRelease(uint8_t track, uint8_t source, uint16_t ageUs);
```

### R-2 — `Core/Sequencer/LiveRecord.c:143`, `:154` — **Add** (the hold view of the roll slot; RAM row L 0 B)

After `#define LIVEREC_ROLL_NOTE_DEF  0x04u` (`:143`):

```c
/*
 * The sustain-mode hold view of the same slot (S106 P4; plan §4.7, §5.7;
 * Q22: row L 0 B).
 *
 * What: a track's slot holds either a held roll (LIVEREC_ROLL_HELD) or a hold
 * (LIVEREC_HOLD), never both: an overlay gesture that starts on a track with an
 * open hold ends the hold first (R5), and a hold opens only from a hit that is
 * not a roll on a slot with no roll. For a hold the eight bytes are:
 *   flags       LIVEREC_HOLD, plus LIVEREC_HOLD_OVERLAY (opened by an overlay
 *               single or flam main; else by a note-mode key),
 *               LIVEREC_HOLD_SUS (the first note's step has been written sus,
 *               R1), LIVEREC_HOLD_SL (the latest note was written s-l, else
 *               sus), LIVEREC_HOLD_MULTI (more than one note);
 *   step        the first note's placed step;
 *   startDelay  its placed micro-timing (0..99);
 *   index       the latest note's placed step (the first note's while there is
 *               one note);
 *   rhythm      the latest note's placed micro-timing;
 *   vel, hits   the first note's placed master tick, low and high byte
 *               (liveRec_holdTick()): R1's time test and the release's Q7
 *               duration are 16-bit tick differences, as liveRec_layerTick[]
 *               (SD6);
 *   note        unused (0).
 * Every roll reader tests LIVEREC_ROLL_HELD first (the span writer, the end
 * write, the rate change, the ROLL_HIT count), so none reads a hold's bytes.
 * Why: a held gesture of either kind is the track's one key; one slot keeps the
 * RAM at the approved +25 B. Lifetime: opened by liveRec_holdStart(), ended by
 * liveRec_gestureRelease() (with R1/R3 writes), by R5, and by every take
 * boundary or playhead break (liveRec_endAllRolls(): R4, no write).
 */
#define LIVEREC_HOLD          0x08u
#define LIVEREC_HOLD_OVERLAY  0x10u
#define LIVEREC_HOLD_SUS      0x20u
#define LIVEREC_HOLD_SL       0x40u
#define LIVEREC_HOLD_MULTI    0x80u
```

After `static liveRec_roll_t liveRec_roll[NUM_TRACKS];` (`:154`):

```c

/* S106 P4: a hold's first-note master tick, 16 bits (the slot's vel/hits). */
static uint16_t liveRec_holdTick(const liveRec_roll_t *r)
{
    return (uint16_t)((uint16_t)r->vel | (uint16_t)((uint16_t)r->hits << 8));
}
```

### R-3 — `LiveRecord.c:1383` — **Add** (the two pure decision helpers and their types)

After `liveRec_endAllRolls()` (its closing brace at `:1382`), before the comment "Capture one
live hit and record it":

```c

/*
 * The hold release's decision: input and output (S106 P4; plan §4.7, §5.7).
 *
 * liveRec_holdIn_t   the hold at its last key-up: the track length (1..128),
 *                    whether quantise is on, the slot's LIVEREC_HOLD_* flags,
 *                    whether the placed duration from the first note to the
 *                    release is longer than one step interval (Q7), the first
 *                    and latest notes' placed steps and delays, the release's
 *                    final step and delay (from liveRec_holdRelPos(): delay
 *                    1..100), and whether that step holds a trigger (R3c).
 * liveRec_holdOut_t  up to three Pattern writes; each slot names a step, an
 *                    rlt value and a len, LIVEREC_HOLD_KEEP meaning "do not
 *                    write": [0] the first note's step (R1's sus or its revert,
 *                    R3a's len), [1] the latest note's step (R3b's leg/plain and
 *                    len), [2] the rel step (R3c).
 * Stack only (11 B + 9 B on the release path).
 */
#define LIVEREC_HOLD_KEEP 0xFFu
typedef struct {
    uint8_t len;
    uint8_t quant;
    uint8_t flags;
    uint8_t longHold;
    uint8_t startStep;
    uint8_t startDelay;
    uint8_t latestStep;
    uint8_t latestDelay;
    uint8_t relStep;
    uint8_t relDelay;
    uint8_t relActive;
} liveRec_holdIn_t;

typedef struct {
    uint8_t step[3];
    uint8_t roll[3];
    uint8_t fill[3];
} liveRec_holdOut_t;

/*
 * Where a hold's release lands (S106 P4; Q23, plan §4.7 R3c).
 *
 * What:       two rules on the release's placed position, in this order:
 *             (1) with quantise on, a release placed in its own note's step
 *                 (the hold's latest note: the first while there is one) goes
 *                 to the start of the next step in forward order, (latest + 1)
 *                 mod length (SD7): a quantised note always lasts at least one
 *                 step (Q23);
 *             (2) a release at a step's start (delay 0) is the end of the step
 *                 before: that step at delay 100.
 *             After (1) and (2), a release in the latest note's step means "the
 *             note keeps its step": R3a/R3b then write no len under quantise.
 * Why:        the rel window and a len are measured inside one step (1..100);
 *             a delay-0 release written on its own step would release a step
 *             too late, and under quantise a release can round onto its own
 *             note (Q23).
 * Inputs:     len (track length; 0 treated as 1), quant, latestStep;
 *             *step / *delay: the placement (pl.step, pl.delay 0..99).
 * Outputs:    *step / *delay, delay 1..100.
 * Context:    pure (host test liverec_hold).
 * Affiliates: liveRec_holdDecide(), liveRec_gestureRelease().
 */
static void liveRec_holdRelPos(uint8_t len, uint8_t quant, uint8_t latestStep,
                               uint8_t *step, uint8_t *delay)
{
    uint8_t s = *step;
    uint8_t d = *delay;

    if (len == 0u)
        len = 1u;
    if (quant && s == latestStep) {
        s = (uint8_t)((latestStep + 1u) % len);
        d = 0u;
    }
    if (d == 0u) {
        s = (uint8_t)((s + len - 1u) % len);
        d = 100u;
    }
    *step = s;
    *delay = d;
}

/* A len from a span in hundredths of a step: 1..100 (S106 P4). */
static uint8_t liveRec_holdLen(int16_t span)
{
    return (uint8_t)((span < 1) ? 1 : ((span > 100) ? 100 : span));
}

/*
 * Decide a hold's writes at its release (S106 P4; plan §4.7 R1, R3a-R3c).
 *
 * What:       from the hold and its final release position:
 *             R1  the first note's step: sus if the hold is longer than one
 *                 step and sus was not yet written; back to plain (rlt 0) if
 *                 sus was written early (the time test) but the placed duration
 *                 is no more than one step (quantise rounded it back). Skipped
 *                 when a later note was placed on the first note's step: that
 *                 step then holds the later note's sus/s-l.
 *             R3a one note, no longer than a step: quantise off, the step's len
 *                 = the held span in hundredths (1..99; 100 writes nothing),
 *                 so playback ends where the key did (Q24); quantise on,
 *                 nothing (the note plays one step, Q23).
 *             R3b more than one note, release in the latest note's step: s-l
 *                 becomes leg, sus becomes plain; quantise off, len = the
 *                 release delay minus the latest note's delay (1..100);
 *                 quantise on, no len. No rel.
 *             R3c otherwise: rel on the release step with len = its delay
 *                 (1..100), unless that step holds a trigger (that trigger
 *                 already ends the hold, plan §4.3).
 *             Non-Colloid tracks never have LIVEREC_HOLD_SL (the sounding test
 *             is Colloid-only), so their R3b writes plain: leg and s-l are
 *             never recorded on them (Q11).
 * Why:        one pure function holds every rule, so the host test covers them
 *             (L14); the caller only places the release and applies the writes.
 * Inputs:     *in (see liveRec_holdIn_t).
 * Outputs:    *out, unused slots LIVEREC_HOLD_KEEP.
 * Context:    pure (host test liverec_hold).
 * Affiliates: liveRec_holdRelPos(), liveRec_gestureRelease(), SEQ_ROLL_*.
 */
static void liveRec_holdDecide(const liveRec_holdIn_t *in,
                               liveRec_holdOut_t *out)
{
    const uint8_t multi = (uint8_t)((in->flags & LIVEREC_HOLD_MULTI) != 0u);
    const uint8_t sameStep = (uint8_t)(multi && in->latestStep == in->startStep);
    const uint8_t len = (uint8_t)(in->len ? in->len : 1u);
    uint8_t fill;

    memset(out, LIVEREC_HOLD_KEEP, sizeof(*out));
    if (!sameStep) {
        if (in->longHold && (in->flags & LIVEREC_HOLD_SUS) == 0u) {
            out->step[0] = in->startStep;
            out->roll[0] = SEQ_ROLL_SUS;
        } else if (!in->longHold && (in->flags & LIVEREC_HOLD_SUS) != 0u) {
            out->step[0] = in->startStep;
            out->roll[0] = 0u;
        }
    }
    if (!multi && !in->longHold) {
        if (!in->quant) {
            const uint8_t steps = (uint8_t)((in->relStep + len - in->startStep) % len);

            fill = liveRec_holdLen((int16_t)((int16_t)steps * 100 +
                                             (int16_t)in->relDelay -
                                             (int16_t)in->startDelay));
            if (fill < 100u) {
                out->step[0] = in->startStep;
                out->fill[0] = fill;
            }
        }
        return;
    }
    if (multi && in->relStep == in->latestStep) {
        out->step[1] = in->latestStep;
        out->roll[1] = (in->flags & LIVEREC_HOLD_SL) ? SEQ_ROLL_LEG : 0u;
        if (!in->quant) {
            fill = liveRec_holdLen((int16_t)((int16_t)in->relDelay -
                                             (int16_t)in->latestDelay));
            if (fill < 100u)
                out->fill[1] = fill;
        }
        return;
    }
    if (!in->relActive) {
        out->step[2] = in->relStep;
        out->roll[2] = SEQ_ROLL_REL;
        out->fill[2] = in->relDelay;
    }
}
```

These two functions were compiled and run on the host against the HT5 laws below while this
schedule was written (scratch copy, 15 cases, 0 failures).

### R-4 — `LiveRecord.c` before `liveRec_triggerIn()`, and `:1404–1495` — **Add / Modify** (`liveRec_placeCapture()`)

(1) Add after R-3's helpers:

```c

/*
 * Place a live gesture event: a hit or a release (S081 §8.3, S083 Q6; S106
 * P4).
 *
 * What:       captures the track's live time (seq_captureTrackTime()),
 *             applies the arrival-time correction (the event's age, at most
 *             one step interval), quantises by the quantise setting (1/8..1/64
 *             on the master grid, trk to the track's own steps, off exact) and
 *             places the result on the track's step grid
 *             (seq_placeFromSnapshot()). The body is the former inline block of
 *             liveRec_triggerIn(), with t->age_us as the ageUs argument.
 * Why:        S106 P4 places a hold's release exactly like a hit (Q8, Q23), so
 *             the hit and the release share one placement. The held-roll end
 *             keeps its own exact placement (liveRec_endRoll()).
 * Inputs:     track, ageUs (0 = now).
 * Outputs:    *snap (the capture), *deltaQ8 (the placed offset from the
 *             captured tick before a trk snap; pl->snapQ8 adds the snap), *pl.
 *             Returns 0 when the track has not started (the caller drops).
 * Context:    foreground (LiveRecord).
 * Affiliates: liveRec_triggerIn(), liveRec_gestureRelease(),
 *             seq_quantiseTick(), seq_placeFromSnapshot().
 */
static uint8_t liveRec_placeCapture(uint8_t track, uint16_t ageUs,
                                    seq_track_time_t *snap, int32_t *deltaQ8,
                                    seq_place_t *pl)
{
    uint8_t frac8;
    uint8_t snapToStep = 0u;

    seq_captureTrackTime(track, snap);
    frac8 = liveRec_frac8(snap);
```

then the comment block "Arrival-time correction (S083 Q6)." moved verbatim from `:1442–1456`
(replace "t->age_us" in it with "ageUs"), then the block from `:1457–1491` with these
mechanical changes: `t->age_us` → `ageUs`; `snap.` → `snap->`; `deltaQ8 =` → `*deltaQ8 =`
(three assignments). Then:

```c
    return seq_placeFromSnapshot(track, snap, *deltaQ8, snapToStep, pl);
}
```

(2) In `liveRec_triggerIn()`: remove the locals `uint8_t frac8;` (`:1407`) and
`uint8_t snapToStep = 0u;` (`:1409`), and replace `:1438–1495` (from
`    seq_captureTrackTime(track, &snap);` through the `if (!seq_placeFromSnapshot(…)) { … }`
block) with:

```c
    setFil = seq_fillActive;
    /* S106 P4: the shared placement (the hold release uses it too). */
    if (!liveRec_placeCapture(track, t->age_us, &snap, &deltaQ8, &pl)) {
        liveRec_drop(2u, track, 0u);
        return;
    }
```

No line after `:1495` reads `frac8` or `snapToStep` (verified). The hit's placement is
unchanged; the existing live-record laws and the device behaviour are the gate.

### R-5 — `LiveRecord.c` after R-4's helper — **Add** (open a hold; record a key's note)

```c

/*
 * Does this hit open or continue a sustain-mode hold? (S106 P4; plan §4.7
 * "Applies when".)
 *
 * What:       a single or a flam main of a sustain-mode key (keyFlags NOTE or
 *             OVERLAY) on a track whose sustain mode is on in the recording
 *             Scene. liveRec_triggerIn() has already required LATCH/OVERDUB,
 *             the transport running and the track playing that Scene.
 * Affiliates: pat_trackSustain(), liveRec_holdNote(), liveRec_holdStart().
 */
static uint8_t liveRec_holdEligible(uint8_t track, const liveRec_trigger_t *t)
{
    return (uint8_t)((t->keyFlags & (LIVEREC_KEY_NOTE | LIVEREC_KEY_OVERLAY)) != 0u &&
                     (t->kind == LIVEREC_HIT_SINGLE ||
                      t->kind == LIVEREC_HIT_FLAM_MAIN) &&
                     pat_trackSustain(liveRec_target, track) != 0u);
}

/*
 * Open a hold at its first note's placement (S106 P4; plan §4.7 R1).
 *
 * What:       fills the track's slot (hold view, see LIVEREC_HOLD): the first
 *             and latest note are the placed hit; the first note's master tick
 *             is the capture tick plus the placed offset ((deltaQ8 + snapQ8)
 *             >> 8, floor), kept as 16 bits. The hit itself was written plain.
 * Inputs:     track, the capture, the placed offset and placement, overlay
 *             (1 = opened by an overlay gesture).
 * Context:    foreground. Accessors: liveRec_holdNote(), liveRec_triggerIn()
 *             (a flam main).
 */
static void liveRec_holdStart(uint8_t track, const seq_track_time_t *snap,
                              int32_t deltaQ8, const seq_place_t *pl,
                              uint8_t overlay)
{
    liveRec_roll_t *r = &liveRec_roll[track];
    const uint16_t tick = (uint16_t)(snap->elapsedTick +
        (uint32_t)((deltaQ8 + (int32_t)pl->snapQ8) >> 8));

    r->flags = (uint8_t)(LIVEREC_HOLD | (overlay ? LIVEREC_HOLD_OVERLAY : 0u));
    r->step = pl->step;
    r->startDelay = pl->delay;
    r->index = pl->step;
    r->rhythm = pl->delay;
    r->vel = (uint8_t)tick;
    r->hits = (uint8_t)(tick >> 8);
    r->note = 0u;
}

/*
 * Record a sustain-mode key's single (S106 P4; plan §4.7 R1, R2).
 *
 * What:       with a note-mode hold open on the track (another note-mode key
 *             of the track is down), the note is R2: written at its placement
 *             with rlt s-l when the slot's Colloid note still sounded at the
 *             note-on (LIVEREC_KEY_SOUNDING), else sus; the hold's latest note
 *             moves to it. Otherwise it is R1: written plain, as any hit, and
 *             it opens the hold. A hold of the other source is ended first,
 *             with no write (it cannot normally be open: R5 ends a hold when an
 *             overlay gesture starts, and the overlay owns every note-on while
 *             it is active). On a slot holding a roll the note is written plain
 *             and opens nothing, as before S106 P4.
 * Why:        the first note stays plain until the hold proves longer than a
 *             step (the time test, or the release); a later note of the same
 *             hold is itself held (sus) or legato and held (s-l), so the hold
 *             continues through it.
 * Inputs:     track, the capture, the placed offset and placement, the hit,
 *             setFil.
 * Outputs:    one Pattern write (liveRec_commitHit(), with its echo mark or
 *             pending-trigger cancel); the slot.
 * Context:    foreground. Accessor: liveRec_triggerIn().
 */
static void liveRec_holdNote(uint8_t track, const seq_track_time_t *snap,
                             int32_t deltaQ8, const seq_place_t *pl,
                             const liveRec_trigger_t *t, uint8_t setFil)
{
    liveRec_roll_t *r = &liveRec_roll[track];
    const uint8_t overlay = (uint8_t)((t->keyFlags & LIVEREC_KEY_OVERLAY) != 0u);

    if ((r->flags & LIVEREC_ROLL_HELD) != 0u) {
        (void)liveRec_commitHit(track, pl, t->note, t->note_is_default,
                                t->velocity, 0u, 0u, setFil, t);
        return;
    }
    if ((r->flags & LIVEREC_HOLD) != 0u && !overlay &&
        (r->flags & LIVEREC_HOLD_OVERLAY) == 0u) {
        const uint8_t sl = (uint8_t)((t->keyFlags & LIVEREC_KEY_SOUNDING) != 0u);

        if (liveRec_commitHit(track, pl, t->note, t->note_is_default,
                              t->velocity, sl ? SEQ_ROLL_SL : SEQ_ROLL_SUS,
                              0u, setFil, t)) {
            r->index = pl->step;
            r->rhythm = pl->delay;
            r->flags = (uint8_t)((r->flags & (uint8_t)~LIVEREC_HOLD_SL) |
                                 LIVEREC_HOLD_MULTI |
                                 (sl ? LIVEREC_HOLD_SL : 0u));
        }
        return;
    }
    r->flags = 0u;   /* another source's hold ends with no write */
    if (liveRec_commitHit(track, pl, t->note, t->note_is_default,
                          t->velocity, 0u, 0u, setFil, t))
        liveRec_holdStart(track, snap, deltaQ8, pl, overlay);
}
```

`liveRec_commitHit()` with a nonzero roll writes it with fill 100 (absent) and rhythm 0
(`LiveRecord.c:1213–1215`, `pat_recordStep()` at `PatternData.c:886–904`).

### R-6 — `LiveRecord.c:1496`, `:1567–1573` — **Modify** (`liveRec_triggerIn()`: R5, the flam main, the single)

(1) After R-4's placement block (before `/* S096 P3: automation-only events …`), add:

```c
    /*
     * R5 (S106 P4; plan §4.7, decided Q22): an overlay gesture ends an open
     * hold.
     *
     * What: an overlay gesture's held hit (a single or a flam main: keyFlags
     * LIVEREC_KEY_OVERLAY) or any roll hit (ROLL_START, or a ROLL_HIT, which
     * on a slot holding a hold always opens a span) ends the track's hold with
     * no write. Why: the gesture's own first hit already ends the hold in
     * playback (a new first trigger, Q5), so no rel is needed, and the slot is
     * then free for the roll's span or the new gesture's own hold. Covers a
     * MIDI hold when the overlay is switched on, a held overlay single
     * replaced by a new gesture, and a held single that BAR/CC2 turns into a
     * roll.
     */
    if ((liveRec_roll[track].flags & LIVEREC_HOLD) != 0u &&
        ((t->keyFlags & LIVEREC_KEY_OVERLAY) != 0u ||
         t->kind == LIVEREC_HIT_ROLL_START || t->kind == LIVEREC_HIT_ROLL_HIT))
        liveRec_roll[track].flags = 0u;
```

(2) Replace the flam-main branch and the final single commit (`:1567–1573`, from
`    if (t->kind == LIVEREC_HIT_FLAM_MAIN) {` to the function's closing brace) with:

```c
    if (t->kind == LIVEREC_HIT_FLAM_MAIN) {
        liveRec_placeFlam(track, &snap, &pl, deltaQ8, t, setFil);
        /* S106 P4 R1: an overlay flam's main hit opens a sustain-mode hold
         * (its grace stays plain, Q10). */
        if (liveRec_holdEligible(track, t))
            liveRec_holdStart(track, &snap, deltaQ8, &pl, 1u);
        return;
    }
    /* S106 P4: a sustain-mode key's single (R1, R2). */
    if (liveRec_holdEligible(track, t)) {
        liveRec_holdNote(track, &snap, deltaQ8, &pl, t, setFil);
        return;
    }
    (void)liveRec_commitHit(track, &pl, t->note, t->note_is_default,
                            t->velocity, 0u, 0u, setFil, t);
}
```

Add to the function's comment block (after "seq_placeFromSnapshot(), liveRec_commitHit(), liveRec_placeFlam().", `:1399–1400`):

```c
 * S106 P4: the placement is liveRec_placeCapture() (shared with the hold
 * release); an overlay gesture's hit ends an open hold (R5); in sustain mode a
 * key's single opens or continues a hold (liveRec_holdNote(), R1/R2) and an
 * overlay flam's main opens one (liveRec_holdStart()).
```

### R-7 — `LiveRecord.c:1376–1382` — **Modify** (`liveRec_endAllRolls()`: R4)

```c
static void liveRec_endAllRolls(uint8_t writeEnd)
{
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++) {
        liveRec_endRoll(t, writeEnd);
        /* S106 P4 R4: a take boundary or a playhead break also ends an open
         * hold, with no write (Q15); a start already written sus holds in
         * playback until a plan §4.3 event ends it. */
        if ((liveRec_roll[t].flags & LIVEREC_HOLD) != 0u)
            liveRec_roll[t].flags = 0u;
    }
}
```

Add to its comment: "S106 P4: also every open hold (R4), with no write."

### R-8 — `LiveRecord.c:524`, `:589` — **Add** (R1's time test, and its call)

(1) Before `void liveRec_service(void)` (after `liveRec_syncRing()`, `:518–523`):

```c

/*
 * R1's early change: a hold longer than one step writes its first note sus
 * (S106 P4; plan §4.7 R1, §5.7, C2, SD6).
 *
 * What:       for each track whose slot holds a hold not yet written sus, the
 *             live master tick is compared with the first note's placed tick;
 *             once more than one step interval (the capture's interval, Q8
 *             ticks) has passed, the first note's step gets rlt sus
 *             (patSvc_setStepRoll(): the trigger and the other specials stay)
 *             and LIVEREC_HOLD_SUS is set. Skipped while the first note's step
 *             holds a later note of the same hold (MULTI with the latest note
 *             on the start step: that note's sus/s-l already holds). A start
 *             placed ahead (forward-quantised) gives a negative difference and
 *             waits. Only in LATCH or OVERDUB with the transport running.
 * Why:        written as soon as it is known, so a hold longer than the loop
 *             replays its start as sus, not as a plain step that would cut the
 *             held note (plan R9), and a take boundary before the release still
 *             leaves the held start (Q15). The boundary ring cannot drive it:
 *             it reaches only rtk and live-held tracks (sequencer.c
 *             seq_recRingPush(), C2). The release reverts a change that
 *             quantise rounds back to one step (liveRec_holdDecide()).
 * Inputs:     liveRec_roll[], the live captures. Outputs: one Pattern write per
 *             hold, once.
 * Context:    foreground, from liveRec_service() (500 Hz) after the ring drain;
 *             a pending filesystem replacement returns before it.
 * Affiliates: liveRec_holdStart(), liveRec_gestureRelease(), liveRec_holdTick().
 */
static void liveRec_holdTimeTest(void)
{
    uint8_t t;

    if ((liveRec_modeState != LIVEREC_MODE_LATCH &&
         liveRec_modeState != LIVEREC_MODE_OVERDUB) || !seq_isRunning())
        return;
    for (t = 0u; t < NUM_TRACKS; t++) {
        liveRec_roll_t *r = &liveRec_roll[t];
        seq_track_time_t snap;
        uint16_t elapsed;

        if ((r->flags & (LIVEREC_HOLD | LIVEREC_HOLD_SUS)) != LIVEREC_HOLD)
            continue;
        if ((r->flags & LIVEREC_HOLD_MULTI) != 0u && r->index == r->step)
            continue;
        seq_captureTrackTime(t, &snap);
        elapsed = (uint16_t)((uint16_t)snap.elapsedTick - liveRec_holdTick(r));
        if ((int16_t)elapsed <= 0 ||
            (uint32_t)elapsed * 256u <= (uint32_t)snap.interval)
            continue;
        if (patSvc_setStepRoll(liveRec_target, t, r->step, SEQ_ROLL_SUS))
            r->flags |= LIVEREC_HOLD_SUS;
    }
}
```

(The mode test is written out because `liveRec_patternWriting()` is defined later in the file,
`:1088`, and also counts ERASE.)

(2) In `liveRec_service()`, after `    liveRec_drainRing();` (`:589`):

```c

    /* 5b. S106 P4 R1: a hold longer than one step writes its first note sus. */
    liveRec_holdTimeTest();
```

### R-9 — `LiveRecord.c:1611–1623` — **Modify / Add** (`liveRec_gestureRelease()`; `liveRec_rollRelease()` becomes its overlay form)

Replace the comment block and body of `liveRec_rollRelease()` with:

```c
/*
 * A held gesture was released (S084 P4 rolls; S106 P4 holds; plan §4.7 R3,
 * §5.7, Q22).
 *
 * What: source LIVEREC_KEY_OVERLAY (an overlay gesture's end, the overlay
 * switched off, a gesture replacing a held roll) ends the track's held roll
 * with its end write (liveRec_endRoll(), unchanged) or an overlay-opened hold.
 * Source LIVEREC_KEY_NOTE (a note-mode track's last key-up,
 * midiNoteMode_noteOff()) ends a note-mode hold. A hold of the other source, or
 * no hold, is left alone. For a hold, while recording (LATCH/OVERDUB, running,
 * the track still on the recording Scene):
 *   1. the release is placed like a hit (liveRec_placeCapture(): arrival age,
 *      the quantise setting; Q8);
 *   2. "longer than one step" is the placed duration from the first note, in
 *      16-bit master ticks (Q7);
 *   3. liveRec_holdRelPos() applies Q23 and the delay-0 rule;
 *   4. the trigger bit of the final release step is read (R3c);
 *   5. liveRec_holdDecide() returns the writes, applied with
 *      patSvc_setStepRoll() / patSvc_setStepFill() on the recording target
 *      (both keep the trigger bit and every other special).
 * The slot is then free. When not recording, the hold ends with no write (as
 * R4). Why: plan R1, R3a-R3c; one entry for both sources, so a key-up of one
 * never ends the other's gesture (Q22).
 * Inputs: track, source, ageUs (the note-off's arrival age; 0 for panel,
 * overlay and chromatic releases). Outputs: up to three queued Pattern writes,
 * the slot. Context: foreground. Accessors: liveRec_rollRelease() (the overlay
 * in buttonHandler: _EndTrack(), _Reconfigure() off, _Start() replacing a
 * roll), midiNoteMode_noteOff(). Affiliates: liveRec_holdRelPos(),
 * liveRec_holdDecide(), liveRec_endRoll().
 */
void liveRec_gestureRelease(uint8_t track, uint8_t source, uint16_t ageUs)
{
    liveRec_roll_t *r;
    seq_track_time_t snap;
    seq_place_t pl;
    int32_t deltaQ8;
    liveRec_holdIn_t in;
    liveRec_holdOut_t out;
    uint16_t relTick;
    uint8_t k;

    if (track >= NUM_TRACKS)
        return;
    r = &liveRec_roll[track];
    if (source == LIVEREC_KEY_OVERLAY && (r->flags & LIVEREC_ROLL_HELD) != 0u) {
        liveRec_endRoll(track, 1u);
        return;
    }
    if ((r->flags & LIVEREC_HOLD) == 0u ||
        (uint8_t)((r->flags & LIVEREC_HOLD_OVERLAY) != 0u) !=
            (uint8_t)(source == LIVEREC_KEY_OVERLAY))
        return;
    if ((liveRec_modeState != LIVEREC_MODE_LATCH &&
         liveRec_modeState != LIVEREC_MODE_OVERDUB) || !seq_isRunning() ||
        seq_getTrackPlayedScene(track) != liveRec_target) {
        r->flags = 0u;
        return;
    }
    liveRec_syncRing();
    if ((r->flags & LIVEREC_HOLD) == 0u)
        return;                     /* a playhead break ended it (R4) */
    if (!liveRec_placeCapture(track, ageUs, &snap, &deltaQ8, &pl)) {
        r->flags = 0u;
        liveRec_drop(2u, track, 0u);
        return;
    }
    relTick = (uint16_t)(snap.elapsedTick +
        (uint32_t)((deltaQ8 + (int32_t)pl.snapQ8) >> 8));
    in.len = (uint8_t)(snap.length ? snap.length : 1u);
    in.quant = (uint8_t)(seq_getQuantisation() != NO_QUANTISATION);
    in.flags = r->flags;
    in.longHold = (uint8_t)((uint32_t)(uint16_t)(relTick - liveRec_holdTick(r)) * 256u >
                            (uint32_t)snap.interval);
    in.startStep = r->step;
    in.startDelay = r->startDelay;
    in.latestStep = r->index;
    in.latestDelay = r->rhythm;
    in.relStep = pl.step;
    in.relDelay = pl.delay;
    liveRec_holdRelPos(in.len, in.quant, in.latestStep, &in.relStep, &in.relDelay);
    in.relActive = pat_isStepActive(track, in.relStep, liveRec_target);
    liveRec_holdDecide(&in, &out);
    for (k = 0u; k < 3u; k++) {
        if (out.step[k] == LIVEREC_HOLD_KEEP)
            continue;
        if (out.roll[k] != LIVEREC_HOLD_KEEP)
            (void)patSvc_setStepRoll(liveRec_target, track, out.step[k], out.roll[k]);
        if (out.fill[k] != LIVEREC_HOLD_KEEP)
            (void)patSvc_setStepFill(liveRec_target, track, out.step[k], out.fill[k]);
    }
    r->flags = 0u;
}

/*
 * The overlay's gesture release (S084 P4; S106 P4): liveRec_gestureRelease()
 * with source LIVEREC_KEY_OVERLAY and age 0. For a held roll this is exactly
 * the former body (liveRec_endRoll(track, 1)); it now also ends an
 * overlay-opened hold. Accessors: buttonHandler_overlayEndTrack(),
 * _Reconfigure() (overlay off), _Start() (a new gesture replaces a held roll).
 */
void liveRec_rollRelease(uint8_t track)
{
    liveRec_gestureRelease(track, LIVEREC_KEY_OVERLAY, 0u);
}
```

`liveRec_endRoll()` (`:1308`) and `liveRec_rollRateChange()` (`:1594`) are not changed: both act
only on `LIVEREC_ROLL_HELD`, so a BAR/CC2 switch to a single type ends a roll and never a hold.

### R-10 — `Core/Hardware/frontPanel/buttonHandler.c:1040` — **Add** (the overlay report's key flags)

In `buttonHandler_overlayReport()`, after `    t.autoCount = 0u;`:

```c
    /* S106 P4: an overlay gesture's held hit (a single, or a flam's main) is a
     * sustain-mode key (R1, R5); its grace and its roll hits are not (Q10:
     * rolls record as spans, the grace stays plain). */
    t.keyFlags = (uint8_t)((kind == LIVEREC_HIT_SINGLE ||
                            kind == LIVEREC_HIT_FLAM_MAIN)
                           ? LIVEREC_KEY_OVERLAY : 0u);
```

(`t` is built field by field with no `memset`, `:1025–1041`, so the field must be set here.)

### R-11 — `Core/DSP/Instruments/InstrumentManager.c:3598` and `InstrumentManager.h:1202` — **Add** (`instrumentManager_colloidAmpSounding()`; SD11)

After `instrumentManager_setMidiHold()` (its closing brace at `:3598`):

```c

/*
 * Does the track's slot hold a Colloid whose note sounds? (S106 P4; plan §4.7
 * R2, §4.8, SD11.)
 *
 * What:       1 when the slot (track 6 -> slot 5) runs the Colloid engine
 *             (col or clx) and its amp envelope is in attack, decay or sustain
 *             (Colloid_isSounding()); 0 for every other type, or a silent or
 *             releasing Colloid.
 * Why:        sustain-mode recording writes s-l for a note-on inside an open
 *             hold only if the previous note still sounds (R2), and a key
 *             hold's overlapping note is legato under the same test. Read
 *             before the new trigger is enqueued, it is the previous note's
 *             stage: the trigger fires only in the next render pass.
 * Context:    main loop (MIDI dispatch, the chromatic keyboard); one byte the
 *             render context writes, read in the same loop.
 * Affiliates: Colloid_isSounding(), midiNoteMode_noteOn().
 */
uint8_t instrumentManager_colloidAmpSounding(uint8_t trigger_track)
{
    uint8_t slot;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return 0u;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) != INSTRUMENT_TYPE_COL)
        return 0u;
    return Colloid_isSounding(instrumentManager_colloidRuntime(slot));
}
```

`InstrumentManager.h`, after `void instrumentManager_setMidiHold(uint8_t slot, uint8_t on);`:

```c
/* S106 P4: 1 when the track's slot is a Colloid whose amp envelope is in
** attack, decay or sustain (sustain-mode recording's s-l test, the key hold's
** legato). Main loop. Full contract in InstrumentManager.c. */
uint8_t instrumentManager_colloidAmpSounding(uint8_t trigger_track);
```

### R-12 — `Core/MIDI/MidiNoteModes.c:111`, `:146`, `:621–664` — **Add / Modify** (held-key count; key flags; the release entry; RAM row N)

(1) After `static uint8_t midiNoteMode_epoch;` (`:111`):

```c

/*
 * Keys held per track in the normal and layer modes (S106 P4; plan §4.7,
 * §5.7, RAM row N).
 *
 * What:       midiNoteMode_held[t] counts the track's note-mode keys down: +1
 *             at a MNM_NORMAL or MNM_LAYER4 note-on (a MIDI note, or a
 *             chromatic single), -1 at a note-off of a non-paraphonic track,
 *             clamped at 0 and 255. The 1 -> 0 step is the track's last
 *             key-up: it ends a sustain-mode hold (liveRec_gestureRelease())
 *             and, from S106 P4's key hold, a Colloid's held note. A key held
 *             while the track was muted, or taken by the overlay, is not
 *             counted but its note-off is; the clamp keeps the count from
 *             wrapping (plan R14).
 * Why:        normal mode kept no held state before S106 P4 (its note-off was
 *             ignored). Paraphonic mode keeps its own groups.
 * RAM:        7 B SRAM1 .bss.
 * Context:    main loop (MIDI dispatch, the chromatic keyboard).
 */
static uint8_t midiNoteMode_held[7];
```

(2) In `midiNoteMode_init()`, after `    midiNoteMode_epoch = 0u;` (`:146`):

```c
    memset(midiNoteMode_held, 0, sizeof(midiNoteMode_held));   /* S106 P4 */
```

(3) In `midiNoteMode_noteOn()`, the layer branch: before `        seq_triggerVoiceLayers(track, vel, internal, mask);`
(`:637`) insert:

```c
        /* S106 P4: a held note-mode key (a Tetrakt never sounds legato). */
        if (track < 7u && midiNoteMode_held[track] < 0xFFu)
            midiNoteMode_held[track]++;
        lr.keyFlags = LIVEREC_KEY_NOTE;
```

(4) The normal path (`:643–651`) becomes:

```c
    /*
     * NORMAL (S096 P3: the S083 single trigger, moved here unchanged).
     * One resetting trigger at the note's velocity and resolved pitch,
     * reported to LiveRecord (note_is_default records no note special).
     * S106 P4: the key is counted (midiNoteMode_held[]) and reported as a
     * sustain-mode key; SOUNDING tells LiveRecord the track's Colloid note
     * still sounded (read before this trigger is queued), so a note inside an
     * open hold records s-l (plan §4.7 R2).
     */
    {
        const uint8_t sounding = instrumentManager_colloidAmpSounding(track);

        if (track < 7u && midiNoteMode_held[track] < 0xFFu)
            midiNoteMode_held[track]++;
        lr.keyFlags = (uint8_t)(LIVEREC_KEY_NOTE |
                                (sounding ? LIVEREC_KEY_SOUNDING : 0u));
    }
    seq_triggerVoice(track, vel, internal, 1u);
    liveRec_triggerIn(&lr);
    (void)midiNote;
    return 1u;
}
```

(5) `midiNoteMode_noteOff()` (`:654–664`):

```c
uint8_t midiNoteMode_noteOff(uint8_t track, uint8_t channel,
                             uint8_t internal, uint8_t sub, uint16_t ageUs)
{
    (void)sub;
    if (track < 7u &&
        midiNoteMode_trackMode(scene_getActiveIndex(), track, channel) == MNM_PARA)
        return midiNoteMode_paraOff(track, internal);
    /* NORMAL and LAYER4: a note-off still ends an overlay roll (handled by
     * MidiNotes before this call); a single trigger ignores it. S106 P4: the
     * track's held-key count falls; its last key-up ends a sustain-mode hold
     * (plan §4.7 R3), placed with the note-off's arrival age (Q8). */
    if (track < 7u && midiNoteMode_held[track] != 0u &&
        --midiNoteMode_held[track] == 0u)
        liveRec_gestureRelease(track, LIVEREC_KEY_NOTE, ageUs);
    return 1u;
}
```

### R-13 — `Core/MIDI/MidiNoteModes.h:69–79` — **Modify** (the note-off contract, SD10)

```c
/*
 * Offer one resolved note-on / note-off. Inputs: track, channel, internal
 * note, sub (the place within a wide track's group of four), the MIDI note and
 * velocity, and the arrival age in us (S106 P4: the note-off has one too; 0
 * when there is none). Output: 1 when consumed (the caller does not forward
 * it). S106 P4: a normal or layer track's last note-off ends its sustain-mode
 * hold (liveRec_gestureRelease()). Accessors: midiNotes_handle(), the Omni
 * release-all (MidiNotes.c), the chromatic keyboard (buttonHandler.c).
 * Context: foreground.
 */
uint8_t midiNoteMode_noteOn(uint8_t track, uint8_t channel, uint8_t internal,
                            uint8_t sub, uint8_t midiNote, uint8_t vel,
                            uint16_t ageUs);
uint8_t midiNoteMode_noteOff(uint8_t track, uint8_t channel,
                             uint8_t internal, uint8_t sub, uint16_t ageUs);
```

### R-14 — the four `midiNoteMode_noteOff()` callers — **Modify** (SD10)

- `Core/MIDI/MidiNotes.c:116` (the Omni release-all):
  `(void)midiNoteMode_noteOff(track, o, internal, sub, 0u);`
- `MidiNotes.c:175` (a received note-off; `midiNotes_ageUs()` is `:36`):
  `(void)midiNoteMode_noteOff(track, channel, internal, sub, midiNotes_ageUs(msg->stamp));`
- `Core/Hardware/frontPanel/buttonHandler.c:1595–1596` and `:1742–1743` (chromatic key-ups):
  add `, 0u` after the `0u` sub argument, so each reads
  `…, (uint8_t)(bh_chromaNotes.keyNote[…] & 0x7Fu), 0u, 0u);`

### R-15 — `Core/Menu/menuPages.h:156–164`, `:180` — **Modify** (the SEQ_PAGE sub-page 3 row)

Add to the SEQ_PAGE comment block (after "scrolling reaches every cell through normal traversal."):

```c
 * S106 P4: subpage 3 is the third track-settings screen, cell 0 `sus` (sustain
 * mode, plan §4.6). The VOICE re-press cycles first half -> second half ->
 * sus -> first half (menu_toggleStepTrackSettingsHalf()); scrolling right from
 * rmp enters it and left from sus returns (menu_moveToMenuItem()).
```

Replace the first all-empty row (`:180`, the fourth row of the SEQ_PAGE block) with:

```c
  /* S106 P4: subpage 3, the track-settings third screen: sus. */
  {TEXT_TRACK_SUSTAIN,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY, PAR_TRACK_SUSTAIN,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE},
```

### R-16 — `Core/Menu/menu.h:29`, `:188` and `menu.c:1509` — **Add** (the sub-page constant; `TEXT_TRACK_SUSTAIN` and its labels)

(1) `menu.h`, after `#define PAGE_SHIFT      3`:

```c
/* S106 P4: SEQ_PAGE's track-settings third screen (the `sus` cell). */
#define MENU_SEQ_TRACK_SUS_SUBPAGE 3u
```

(2) `menu.h`, after `    TEXT_MIDI_CHAN_OMNI,` (`:188`):

```c
    /* S106 P4: the STEP track-settings `sus` cell (Track / Sustain), on
     * SEQ_PAGE sub-page 3. Reuses SHORT_SUS / LONG_SUSTAIN (no new label). */
    TEXT_TRACK_SUSTAIN,
```

(3) `menu.c`, after `    {SHORT_OMN,CAT_MIDI,LONG_OMNI_CH},` (`:1509`):

```c
    /* S106 P4: TEXT_TRACK_SUSTAIN, `sus` / Track / Sustain (the Colloid
     * descriptor pool's sus and Sustain strings, plan §4.6). */
    {SHORT_SUS,CAT_TRACK,LONG_SUSTAIN},
```

The pools hold "sus" (`MenuLabels.c:66`) and "Sustain" (`:188`) already: 0 B of strings.

### R-17 — `menu.c:5868` — **Add** (the `sus` cell's commit)

After the `PAR_TRACK_AUTO_SMOOTH` block of `menu_cellCommitValue()` (its closing brace at
`:5868`):

```c
    /*
     * S106 P4: STEP-page sus cell (sub-page 3).
     *
     * What: commits off/on to the viewed Scene's active track via PatternData
     * and refreshes the mirror. Why: PAR_TRACK_SUSTAIN sits in the appended id
     * range that menu_sendAllGlobals() replays on every settings load, so it
     * must not commit through menu_parseGlobalParam() (the lop/rmp precedent).
     * Inputs: clamped 0/1. Outputs: pat_setTrackSustain(). Affiliates:
     * pat_applyTrackSettingsToMenu(), LiveRecord (liveRec_holdEligible()),
     * seq_keyHoldFlags().
     */
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_TRACK_SUSTAIN) {
        pat_setTrackSustain(menu_getViewedPattern(), menu_getActiveVoice(),
                            (uint8_t)(value != 0u));
        parameter_values[PAR_TRACK_SUSTAIN] = (uint8_t)(value != 0u);
        return 1u;
    }
```

### R-18 — `menu.c:21207–21220` — **Modify** (`menu_toggleStepTrackSettingsHalf()`: the three-screen cycle)

```c
void menu_toggleStepTrackSettingsHalf(void)
{
    /*
     * Cycle STEP's track-settings front page through its screens (S106 P4
     * adds the third).
     *
     * Why: repeated VOICE presses in STEP mode should act like a compact page
     * toggle without entering the per-step editor. Inputs: current menuIndex.
     * Output: sub-page 0 first half (cells 0..3: len scl shf run) -> second
     * half (cells 4..7: ch nte lop rmp) -> sub-page 3 (sus, S106 P4 plan
     * §4.6) -> first half. From the step editor (sub-pages 1/2, cells 0..3)
     * a re-press goes to the second half, as before. Endless-pot mappings are
     * refreshed for the newly visible screen.
     */
    const uint8_t sub = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    const uint8_t activeParameter = (uint8_t)(menuIndex & MASK_PARAMETER);

    menu_stepAutomationReset();
    if (sub == MENU_SEQ_TRACK_SUS_SUBPAGE)
        menuIndex = 0u;
    else if (activeParameter < 4u)
        menuIndex = 4u;
    else
        menuIndex = (uint8_t)(MENU_SEQ_TRACK_SUS_SUBPAGE << PAGE_SHIFT);
    menu_endlessPotMappingChanged();
}
```

The caller (`buttonHandler.c:3620–3624`) calls `menu_switchPage(SEQ_PAGE)` after it; that
function does not change `menuIndex` on SEQ_PAGE (`menu.c:20029–20084`) and refreshes the
mirrors through `pat_applyTrackSettingsToMenu()`.

### R-19 — `menu.c:16294` — **Add** (the scroll chain into and out of sub-page 3)

In `menu_moveToMenuItem()`, after the third S079 chain block (the one ending
`        menuIndex = (uint8_t)((1u << PAGE_SHIFT) | 3u);` / `return;` / `}`, `:16289–16293`),
before `    if (menu_stepAutomationPageActive()) {`:

```c
    /*
     * STEP track-settings chain (S106 P4; plan §4.6, Q3).
     *
     * What: scrolling right from the last cell of sub-page 0 (rmp, cell 7)
     * enters the third screen (sub-page 3, cell 0: sus); scrolling left from it
     * returns to rmp. Why: the generic path stops at column 8 and only the MIDI
     * page crosses sub-pages; the S079 chain above is the idiom. Sub-page 3's
     * empty cells stay unreachable (the generic path returns at an empty cell).
     */
    if (menu_activePage == SEQ_PAGE && activePage == 0 &&
        activeParameter == 7 && inc > 0) {
        menuIndex = (uint8_t)(MENU_SEQ_TRACK_SUS_SUBPAGE << PAGE_SHIFT);
        return;
    }
    if (menu_activePage == SEQ_PAGE &&
        activePage == (int8_t)MENU_SEQ_TRACK_SUS_SUBPAGE &&
        activeParameter == 0 && inc < 0) {
        menuIndex = 7u;
        return;
    }
```

### R-20 — `menu.c:13655` — **Add** (the scroll markers)

In `checkScrollSign()`, before the comment "STEP specials lead to the live automation pages on the
right." (`:13653`):

```c
    /*
     * STEP track settings (S106 P4): the second half of sub-page 0 leads both
     * ways ('*': the first half to the left, the sus screen to the right); the
     * sus screen leads back left ('<').
     */
    if (menu_activePage == SEQ_PAGE && activePage == 0u && is2ndPage)
        return '*';
    if (menu_activePage == SEQ_PAGE && activePage == MENU_SEQ_TRACK_SUS_SUBPAGE)
        return '<';
```

### R-21 — `buttonHandler.c:3611–3619` — **Modify** (comment only)

```c
            /*
             * STEP-mode VOICE presses own the track-settings front page.
             *
             * Why: selecting a new track should show the primary settings
             * half, while re-pressing the already selected track steps to the
             * second half (shuffle, lop, rmp) and then, S106 P4, to the third
             * screen (sus). Menu owns menuIndex, so buttonHandler uses Menu
             * helpers instead of editing index bits directly. Output: the
             * active track settings are refreshed and the selected step LED
             * resumes blinking.
             */
```

### R-22 — host test HT4 — **Modify** `tools/midi_test/` (`notemode_host.h`, `notemode_test.c`, `Makefile`)

**Makefile:** add the generated key flags and a break build, and include them in `run` and
`clean`:

```make
# S106 P4: LiveRecord's key flags for the host build, extracted so the
# stand-in header cannot drift from LiveRecord.h.
nm_keys.h: ../../Core/Sequencer/LiveRecord.h
	python3 ../dsp_test/extract.py --src ../../Core/Sequencer/LiveRecord.h \
	    --macro LIVEREC_KEY_NOTE --macro LIVEREC_KEY_OVERLAY \
	    --macro LIVEREC_KEY_SOUNDING --out $@

# S106 P4: the held count's break build. No decrement (the last key-up never
# reaches 0) must fail NM-KEY2.
notemode_break_count: notemode_test.c $(NOTE_SRC) ../../Core/MIDI/MidiNoteModes.h \
	    notemode_host.h nm_keys.h ../../Core/MIDI/MidiNoteMap.h
	mkdir -p break_count
	sed 's/--midiNoteMode_held\[track\] == 0u/midiNoteMode_held[track] == 0u/' \
	    $(NOTE_SRC) > break_count/MidiNoteModes.c
	@! grep -q -- '--midiNoteMode_held\[track\]' break_count/MidiNoteModes.c || \
	  { echo "notemode_break_count: sed did not apply"; exit 1; }
	$(CC) $(CFLAGS) -DMIDI_NOTEMODE_HOST_TEST -I. -I../.. -I../../Core/MIDI \
	    -o $@ notemode_test.c break_count/MidiNoteModes.c
```

Add `nm_keys.h` to the prerequisites of `notemode_test` and `notemode_break_hold`; add
`notemode_break_count` to `run:` with

```make
	@if ./notemode_break_count >/dev/null 2>&1; then \
	  echo "notemode_break_count: FAILED (no decrement not caught)"; exit 1; \
	else echo "notemode_break_count: caught (NM-KEY2 fails as expected)"; fi
```

and `notemode_break_count break_count nm_keys.h` to `clean:`.

**`notemode_host.h`** (dependencies only): `#include "nm_keys.h"` after the system includes;
`uint8_t keyFlags;` appended to its `liveRec_trigger_t` (after `autoValue[4]`, matching
R-1); prototypes:

```c
void liveRec_gestureRelease(uint8_t track, uint8_t source, uint16_t ageUs);
uint8_t instrumentManager_colloidAmpSounding(uint8_t trigger_track);
unsigned host_release_calls(void);
uint8_t host_release_source(void);
uint16_t host_release_age(void);
```

**`notemode_test.c`:** every existing `midiNoteMode_noteOff(…)` call (18) gains `, 0u`. Add the
recorders (`liveRec_gestureRelease()` counts calls and keeps track, source and age;
`instrumentManager_colloidAmpSounding()` returns a `host_sounding` byte) and the laws, on a
Colloid in the global channel (so `midiNoteMode_trackMode()` gives `MNM_NORMAL`) and on a
Tetrakt track:
- **NM-KEY1:** two note-ons on track 2: both reports have `keyFlags & LIVEREC_KEY_NOTE`; with
  `host_sounding = 1` the second also has `LIVEREC_KEY_SOUNDING`, with 0 it has not.
- **NM-KEY2:** two note-offs (age 300 on the second): exactly one `liveRec_gestureRelease()`
  call, after the second, with track 2, `LIVEREC_KEY_NOTE`, age 300.
- **NM-KEY3:** a note-off with no key held calls nothing; a following note-on/note-off pair
  releases once.
- **NM-KEY4:** a Tetrakt (layer mode) note-on/off: `keyFlags == LIVEREC_KEY_NOTE` (no
  SOUNDING) and one release at the last note-off.
- **NM-KEY5:** a Colloid on its own channel (paraphonic): no `keyFlags`, no release call.

### R-23 — host test HT5 — **New file** `tools/dsp_test/modules/liverec_hold.c` and a Makefile rule

Add `liverec_hold` to `.PHONY` and `all:` (after `pat4_trackhdr`), and the rule after
`pat4_trackhdr`'s:

```make
# S106 P4: the sustain-mode hold's release decision (laws LH-* in
# modules/liverec_hold.c). Break: R3b and R3c swapped (LH-9 must fail).
liverec_hold: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_ROLL_SUS --macro SEQ_ROLL_LEG --macro SEQ_ROLL_SL \
	  --macro SEQ_ROLL_REL --out $(GEN)/lh_roll.h
	$(EX) --src $(ROOT)/Core/Sequencer/LiveRecord.c \
	  --macro LIVEREC_HOLD --macro LIVEREC_HOLD_OVERLAY --macro LIVEREC_HOLD_SUS \
	  --macro LIVEREC_HOLD_SL --macro LIVEREC_HOLD_MULTI --macro LIVEREC_HOLD_KEEP \
	  --typedef liveRec_holdIn_t --typedef liveRec_holdOut_t \
	  --func liveRec_holdRelPos --func liveRec_holdLen --func liveRec_holdDecide \
	  --out $(GEN)/lh_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/liverec_hold.c -o build/liverec_hold -lm
	./build/liverec_hold
	mkdir -p build/break_lh
	sed 's/if (multi && in->relStep == in->latestStep) {/if (multi \&\& in->relStep != in->latestStep) {/' \
	  $(GEN)/lh_funcs.c > build/break_lh/lh_funcs.c
	@grep -q 'in->relStep != in->latestStep' build/break_lh/lh_funcs.c || \
	  { echo "liverec_hold_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_lh $(HOSTFLAGS) modules/liverec_hold.c -o build/liverec_hold_break -lm
	@if ./build/liverec_hold_break >/dev/null 2>&1; then \
	  echo "liverec_hold_break: FAILED (R3b/R3c swap not caught)"; exit 1; \
	else echo "liverec_hold_break: caught (LH-9 fails as expected)"; fi
```

`extract.py --macro` matches whole names (`\b`, `extract.py:91–94`), so `LIVEREC_HOLD` does not
pick up `LIVEREC_HOLD_SUS`. In the sed replacement `\&` is a literal `&`.

**The test file** includes `lh_roll.h` and `lh_funcs.c` (they need only `memset`). A helper
`run(&in, &out, step, delay)` sets the placed release, calls `liveRec_holdRelPos()` with
`in.len`, `in.quant`, `in.latestStep`, then `liveRec_holdDecide()`. Unless a law says
otherwise: `len = 16`, `relActive = 0`. Laws (each a case of the scratch run):
- **LH-1 (R3a, off):** one note at (4, 20), `longHold 0`: release (4, 70) → write [0] = step 4,
  fill 50, roll KEEP; nothing else.
- **LH-2 (R3a, off, across the boundary):** release (5, 10) → fill 90.
- **LH-3 (R3a, off, at the next step's start):** release (5, 0) → (4, 100) → fill 80.
- **LH-4 (R3a, on):** quant 1, note at (4, 0), release (4, 0) → no write at all.
- **LH-5 (R1 revert):** quant 1, flags SUS, release (5, 0) → [0] = step 4, roll 0, fill KEEP,
  no rel.
- **LH-6 (R1 + R3c):** quant 0, `longHold 1`, release (6, 40) → [0] roll `SEQ_ROLL_SUS`;
  [2] = step 6, `SEQ_ROLL_REL`, fill 40.
- **LH-7 (delay 0):** `longHold 1`, release (7, 0) → [2] = step 6, fill 100.
- **LH-8 (R1 once; R3c on a trigger):** flags SUS, `longHold 1`: no [0] write; with
  `relActive 1`: no [2] write.
- **LH-9 (R3b, off):** flags HOLD|MULTI|SL|SUS, `longHold 1`, start 2, latest (5, 30), release
  (5, 80) → [1] = step 5, `SEQ_ROLL_LEG`, fill 50; no [2].
- **LH-10 (R3b at the next step's start):** release (6, 0) → [1] fill 70.
- **LH-11 (R3b, on — Q23):** quant 1, latest (5, 0), release (5, 0) → (6, 0) → (5, 100): [1]
  = step 5, `SEQ_ROLL_LEG`, fill KEEP.
- **LH-12 (R3b, a sus latest note / non-Colloid):** flags without SL → [1] roll 0.
- **LH-13 (R3c, multi):** quant 0, release (8, 25) → [2] = step 8, fill 25; no [1].
- **LH-14 (same step):** MULTI with start = latest = 5, release (9, 10) → no [0] write,
  [2] = step 9.
- **LH-15 (wrap):** one note at (14, 0), `longHold 1`, release (1, 50) on 16 steps → [2] =
  step 1, fill 50, and [0] = step 14 `SEQ_ROLL_SUS`.

### R-24 — host test HT3 (extend) — `im_trigger`: the amp-stage accessor

In the `im_trigger` rule (T-23), the `InstrumentManager.c` extraction becomes
`--object instrument_engine_of --func instrumentManager_typeEngine --func instrumentManager_triggerTrack --func instrumentManager_colloidAmpSounding`
(the engine table and `instrumentManager_typeEngine()` are existing code, extracted rather than
stubbed). The test adds the dependency `uint8_t Colloid_isSounding(const ColloidVoice *v)`
returning a settable `host_sounding` (its own law is CO-LEG in HT2).

- **IT-4:** `instrumentManager_colloidAmpSounding(t)`: a COL or CLX slot returns
  `host_sounding` (1 and 0); a DRM, TKT or KAT slot returns 0 whatever `host_sounding` is;
  track 6 reads slot 5; track 7 returns 0.

---

## 5. Step P4-5 — the key hold and its release ordering (plan §4.8, §5.9, Q12, C1, C6)

Order: K-1 and K-2 (the two primitives), K-3 (the sequencer-level key-hold calls that use
them), then the callers K-4 .. K-7, then the tests K-8. Sustain mode off: nothing in this step
changes what you hear.

### K-1 — `Core/MIDI/MidiVoiceControl.c:406` and `MidiVoiceControl.h:82` — **Add** (`voiceControl_stripHold()`)

After `voiceControl_noteOnLayers()` (its closing brace at `:406`):

```c

/*
 * Strip the hold flag from a voice's queued triggers (S106 P4; plan §5.9
 * rule 1, C1).
 *
 * What: under PRIMASK, every trigger of `voice` still in the ring loses
 * SEQ_TRIG_HOLD from its layers byte (the Tetrakt mask and SEQ_TRIG_LEGATO
 * stay); returns 1 when the ring held any trigger of the voice, else 0.
 * Why: a key hold's key-up can arrive before the key-down's trigger has fired
 * (a pad tap, a zero-length MIDI note, both in one MIDI dispatch). That
 * trigger must not keep an open gate that nothing will close: without the hold
 * bit it fires with the normal one-step gate. The caller then requests no
 * release, because a request would be consumed after the trigger in the same
 * render pass and cut it at once.
 * Inputs: voice 0..6. Output: 1/0. Context: foreground (seq_keyHoldEnd());
 * the ring is shared with TIM3, hence PRIMASK.
 * Affiliates: voiceControl_dropPendingLocked() (the same ring walk),
 * voiceControl_noteOnLayers(), seq_keyHoldEnd().
 */
uint8_t voiceControl_stripHold(uint8_t voice)
{
	uint32_t primask;
	uint8_t read;
	uint8_t found = 0u;

	if (voice >= 7u)
		return 0u;
	primask = voiceControl_irqSave();
	for (read = voiceTriggerTail; read != voiceTriggerHead;
	     read = (uint8_t)((read + 1u) & VOICE_TRIGGER_RING_MASK)) {
		if (voiceTriggerRing[read].voice == voice) {
			voiceTriggerRing[read].layers &= (uint8_t)~SEQ_TRIG_HOLD;
			found = 1u;
		}
	}
	voiceControl_irqRestore(primask);
	return found;
}
```

`MidiVoiceControl.h`, after the `voiceControl_noteOnLayers()` prototype (`:81–82`):

```c
/* S106 P4: clear SEQ_TRIG_HOLD on a voice's still-queued triggers; returns 1
** when any trigger of the voice was queued (plan §5.9). Foreground. */
uint8_t voiceControl_stripHold(uint8_t voice);
```

`SEQ_TRIG_HOLD` comes from `sequencer.h` (`MidiVoiceControl.c:64`).

### K-2 — `Core/DSP/Instruments/InstrumentManager.c` after R-11, and `InstrumentManager.h` — **Add** (`instrumentManager_applyPendingRelease()`)

After `instrumentManager_colloidAmpSounding()` (R-11):

```c

/*
 * Apply a slot's pending release now (S106 P4; plan §5.9 rule 2, C1).
 *
 * What:       a release request still waiting for the slot's async
 *             (instrumentManager_gateRelease[]) is taken and, on a Colloid,
 *             applied at once (Colloid_gateRelease(), brk for a forced
 *             request 2); on any other type it is dropped, as the async would.
 * Why:        a key hold's key-up and the next key-down can both be
 *             dispatched before one render pass (midi_service() handles every
 *             buffered message at once; main.c:292). The pass fires the new
 *             trigger first and consumes the release after it
 *             (voiceControl_processPending() step 4, then the slot async), so
 *             the new note's open gate would close in its first block.
 *             Applying the old release before the new trigger is queued keeps
 *             the order the keys had. Clearing it at the trigger instead would
 *             make a zero-length note stick.
 * Race:       TIM3 may store 1 (a window end) between the read and the clear;
 *             that request belonged to the note this key hold replaces, which
 *             is released here anyway. Only the foreground stores 2 (mute). No
 *             PRIMASK is needed, so InstrumentManager.c needs no CMSIS.
 * Context:    main loop only (MIDI dispatch, the overlay, the menu): the
 *             render runs in the same loop and never concurrently, and
 *             Colloid_gateRelease() is a main-loop / render-context entry point
 *             (ColloidVoice.c:2271).
 * Inputs:     visible track 0..6 (track 6 -> slot 5).
 * Affiliates: seq_keyHoldBegin(), instrumentManager_calcSlotAsync() (the
 *             normal consumer), instrumentManager_requestGateRelease().
 */
void instrumentManager_applyPendingRelease(uint8_t trigger_track)
{
    uint8_t slot;
    uint8_t req;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    req = instrumentManager_gateRelease[slot];
    if (req == 0u)
        return;
    instrumentManager_gateRelease[slot] = 0u;
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL)
        Colloid_gateRelease(instrumentManager_colloidRuntime(slot),
                            (uint8_t)(req == 2u));
}
```

`InstrumentManager.h`, after R-11's prototype:

```c
/* S106 P4: apply the slot's pending release request now, before a key hold's
** trigger is queued (plan §5.9). Main loop only. Full contract in
** InstrumentManager.c. */
void instrumentManager_applyPendingRelease(uint8_t trigger_track);
```

### K-3 — `Core/Sequencer/sequencer.h` after T-1, and `sequencer.c:2519` — **Add** (`seq_keyHoldFlags()`, `seq_keyHoldBegin()`, `seq_keyHoldEnd()`)

`sequencer.h`, after `seq_triggerVoiceEx()`'s prototype (T-1):

```c
/*
 * The key hold (S106 P4; plan §4.8, §5.9, Q12). Foreground only.
 *
 * seq_keyHoldFlags(track): SEQ_TRIG_HOLD when a live single on the track holds
 *   to its key-up: the track's slot runs the Colloid engine and its sustain
 *   mode is on in the Scene it plays; else 0.
 * seq_keyHoldBegin(track): before a key hold's trigger is queued: the track's
 *   running length/rel window is cancelled and a release still pending for
 *   the slot is applied (plan §5.9 rule 2).
 * seq_keyHoldEnd(track): at the key hold's key-up: a still-queued trigger of
 *   the track loses its hold bit and no release is requested; otherwise the
 *   track gets instrumentManager_requestGateRelease(track, 0) (rule 1).
 * The definitions in sequencer.c carry the full description.
 */
uint8_t seq_keyHoldFlags(uint8_t track);
void    seq_keyHoldBegin(uint8_t track);
void    seq_keyHoldEnd(uint8_t track);
```

`sequencer.c`, after `seq_triggerVoiceLayers()` (its closing brace at `:2518`), tab bodies:

```c

/*
 * The key hold's three calls (S106 P4; plan §4.8, §5.9, Q12, C1, C6).
 *
 * seq_keyHoldFlags(track)
 *   What:     SEQ_TRIG_HOLD when the track's slot (track 6 -> slot 5) runs the
 *             Colloid engine (col or clx: instrumentManager_runtimeEngine())
 *             and the track's sustain mode is on in its played Scene
 *             (pat_trackSustain()); 0 otherwise, and for track >= 7.
 *   Why:      a live single then triggers with the open gate and holds until
 *             its key-up, so what is heard matches what sustain mode records
 *             (Q12). It is evaluated again at the key-up; switching the mode
 *             off releases the note at once instead (the sus cell, SD4).
 *   Callers:  midiNoteMode_noteOn() / _noteOff(), buttonHandler_overlayStart()
 *             / _EndTrack(), the menu's sus commit.
 * seq_keyHoldBegin(track)
 *   What:     the track's seq_lenWindow[] is cleared (a stored step's len or
 *             rel window no longer owns the note: the live trigger replaces
 *             it, as any trigger replaces a window), then
 *             instrumentManager_applyPendingRelease(track).
 *   Why:      plan §5.9 rule 2: a release already requested (a key-up, or a
 *             window that ended) must act on the old note before the new
 *             trigger is queued; the window is cleared first so it cannot end
 *             after the apply and cut the new note. The 16-bit store is atomic
 *             against TIM3's countdown, which runs entirely inside the ISR.
 * seq_keyHoldEnd(track)
 *   What:     voiceControl_stripHold(track); when it found no queued trigger,
 *             instrumentManager_requestGateRelease(track, 0).
 *   Why:      plan §5.9 rule 1: a key-up before the key-down's trigger fired
 *             leaves that trigger a normal one-step gate; otherwise the held
 *             note is released (a Colloid's col_sustain row with the transport
 *             running still holds it, D3). Stop does not call this: a key that
 *             is still down keeps its note (C6), as the paraphonic hold does.
 * Context:    foreground (main loop) only.
 * Affiliates: seq_triggerVoiceEx(), voiceControl_stripHold(),
 *             instrumentManager_applyPendingRelease(), pat_trackSustain().
 */
uint8_t seq_keyHoldFlags(uint8_t track)
{
	const uint8_t slot = (uint8_t)((track >= 6u) ? 5u : track);

	if (track >= NUM_TRACKS)
		return 0u;
	if (instrumentManager_runtimeEngine(slot) != INSTRUMENT_TYPE_COL ||
	    pat_trackSustain(seq_getTrackPlayedScene(track), track) == 0u)
		return 0u;
	return SEQ_TRIG_HOLD;
}

void seq_keyHoldBegin(uint8_t track)
{
	if (track >= NUM_TRACKS)
		return;
	seq_lenWindow[track] = 0u;
	instrumentManager_applyPendingRelease(track);
}

void seq_keyHoldEnd(uint8_t track)
{
	if (track >= NUM_TRACKS)
		return;
	if (!voiceControl_stripHold(track))
		instrumentManager_requestGateRelease(track, 0u);
}
```

`seq_lenWindow[]` is declared at `:714`, before these. `instrumentManager_runtimeEngine()` is
public (`InstrumentManager.h:1228`); `pat_trackSustain()` reaches `sequencer.c` through
`sequencer.h:12` (`#include "PatternData.h"`).

In the S096 comment block above `seq_lenWindow` (T-2 edited it), the line
`* Context:    seq_lenWindow and seq_changePendingMask TIM3 only; the two` gains, after the
block's Context paragraph:

```c
 *             S106 P4: seq_keyHoldBegin() also clears a track's
 *             seq_lenWindow from the foreground (one 16-bit store, atomic
 *             against the countdown, which runs entirely inside TIM3).
```

### K-4 — `Core/MIDI/MidiNoteModes.c` (R-12's normal path and note-off) — **Modify** (the key hold)

The normal path's block (R-12 (4)) becomes:

```c
    {
        /* S106 P4: the held key, the R2 stage read (plan §4.7) and the key
         * hold (plan §4.8): on a Colloid in sustain mode the single holds to
         * its key-up; a note pressed while another key of the track is down
         * and its note still sounds is legato (s-l, as R2 records it). A
         * release still pending for the slot is applied first (plan §5.9). */
        const uint8_t sounding = instrumentManager_colloidAmpSounding(track);
        const uint8_t heldBefore = (track < 7u) ? midiNoteMode_held[track] : 0u;
        uint8_t flags = seq_keyHoldFlags(track);

        if (track < 7u && heldBefore < 0xFFu)
            midiNoteMode_held[track] = (uint8_t)(heldBefore + 1u);
        lr.keyFlags = (uint8_t)(LIVEREC_KEY_NOTE |
                                (sounding ? LIVEREC_KEY_SOUNDING : 0u));
        if (flags != 0u) {
            if (heldBefore != 0u && sounding)
                flags |= SEQ_TRIG_LEGATO;
            seq_keyHoldBegin(track);
        }
        seq_triggerVoiceEx(track, vel, internal, 1u, flags);
    }
    liveRec_triggerIn(&lr);
    (void)midiNote;
    return 1u;
```

(`seq_triggerVoiceEx()` with flags 0 is exactly the former `seq_triggerVoice(track, vel, internal, 1u)`.)

The note-off's count block (R-12 (5)) becomes:

```c
    if (track < 7u && midiNoteMode_held[track] != 0u &&
        --midiNoteMode_held[track] == 0u) {
        /* S106 P4: the last key-up ends the key hold (plan §4.8, §5.9) */
        if (seq_keyHoldFlags(track) != 0u)
            seq_keyHoldEnd(track);
        liveRec_gestureRelease(track, LIVEREC_KEY_NOTE, ageUs);
    }
```

The layer branch (a Tetrakt) is not changed: `seq_keyHoldFlags()` is 0 there.

### K-5 — `Core/Hardware/frontPanel/buttonHandler.c:1153–1220`, `:1271–1273` — **Modify** (the overlay key hold)

(1) `buttonHandler_overlayStart()`: add the local `uint8_t hold;` after
`    uint8_t isDef = (uint8_t)((note & BH_OVERLAY_NOTE_DEFAULT) != 0u);` (`:1157`). After
`    e->layers = layers;` (`:1179`) add:

```c
    /*
     * S106 P4: the key hold (plan §4.8, Q12). On a Colloid track in sustain
     * mode (seq_keyHoldFlags()), a single's trigger and a flam's main carry
     * SEQ_TRIG_HOLD, so the note holds until this gesture ends
     * (buttonHandler_overlayEndTrack()); a release still pending for the slot
     * is applied first (seq_keyHoldBegin(), plan §5.9). A wide Tetrakt track
     * (layers != 0) never holds; rolls keep their own gates (Q10).
     */
    hold = (layers == 0u && type < BH_OVERLAY_TYPE_ROLL_FIRST)
           ? seq_keyHoldFlags(track) : 0u;
    if (hold != 0u)
        seq_keyHoldBegin(track);
```

In the single branch replace `            seq_triggerVoice(track, singleVel[type], pitch, 1);` with
`            seq_triggerVoiceEx(track, singleVel[type], pitch, 1, hold);`. In the flam branch the
grace stays `seq_triggerVoice(track, 64u, pitch, 1);` (plain, Q10) and the arm becomes:

```c
        /* S106 P4: a key hold's main carries SEQ_TRIG_HOLD in the live
         * engine's layers byte (a Colloid: no layer bits). */
        seq_liveFlamArm(track, pitch, BH_OVERLAY_VEL, BH_FLAM_TICKS,
                        (uint8_t)(layers | hold));
```

(2) `buttonHandler_overlayEndTrack()`: after `    midiOut_trackNoteOff(track);` (`:1272`):

```c
    /* S106 P4: a key hold ends with its gesture (plan §4.8). Every gesture
     * type is released (SD2), so a held single that BAR/CC2 switched to a
     * roll does not keep its open gate. The queued triggers were dropped
     * above, so seq_keyHoldEnd() requests the release. */
    if (seq_keyHoldFlags(track) != 0u)
        seq_keyHoldEnd(track);
```

Add to its comment block (after "midiOut_trackNoteOff()."): "S106 P4: on a Colloid in sustain
mode it also ends the key hold (seq_keyHoldEnd())."

### K-6 — `Core/Sequencer/sequencer.c:6909–6915` and `sequencer.h:251–254` — **Modify** (the flam main in TIM3)

```c
		if (mode == SEQ_LIVE_FLAM) {
			/* S106 P4: seq_liveLayers[] may also carry SEQ_TRIG_HOLD (a key
			 * hold's flam main on a Colloid, no layer bits): only the layer
			 * bits pick the Tetrakt path, and the hold bit rides along to
			 * seq_triggerVoiceEx(). */
			if ((seq_liveLayers[track] & SEQ_TRIG_LAYER_MASK) != 0u)
				seq_triggerVoiceLayers(track, seq_liveVel[track],
				                       seq_liveNote[track],
				                       (uint8_t)(seq_liveLayers[track] &
				                                 SEQ_TRIG_LAYER_MASK));
			else
				seq_triggerVoiceEx(track, seq_liveVel[track],
				                   seq_liveNote[track], 1,
				                   (uint8_t)(seq_liveLayers[track] & SEQ_TRIG_HOLD));
```

The roll branch below it is not changed: `seq_liveRollStart()` stores the gesture's Tetrakt mask
only (`buttonHandler_overlayStart()`, `_Reconfigure()`), never the hold bit.

`sequencer.h`, the `seq_liveFlamArm()` contract (`:251–254`) gains after "decided Q16.":

```c
 * S106 P4: `layers` may also carry SEQ_TRIG_HOLD, the key hold of a Colloid
 * flam main; the flam fire masks it from the layer bits.
```

### K-7 — `Core/Menu/menu.c` (R-17's commit) — **Modify** (SD4)

The `PAR_TRACK_SUSTAIN` block of R-17 becomes:

```c
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_TRACK_SUSTAIN) {
        const uint8_t was = pat_trackSustain(menu_getViewedPattern(),
                                             menu_getActiveVoice());

        pat_setTrackSustain(menu_getViewedPattern(), menu_getActiveVoice(),
                            (uint8_t)(value != 0u));
        parameter_values[PAR_TRACK_SUSTAIN] = (uint8_t)(value != 0u);
        /* S106 P4 SD4: switching the mode off releases the track's held note
         * now; a key still down would no longer see sustain mode at its
         * key-up (seq_keyHoldFlags()), and stop does not end key holds. */
        if (was != 0u && value == 0u)
            seq_keyHoldEnd(menu_getActiveVoice());
        return 1u;
    }
```

and its comment gains: "S106 P4 SD4: an on → off change releases the track's held note
(seq_keyHoldEnd())."

### K-8 — host tests — HT1, HT3, HT4 (extend), HT7 (new)

**HT1 `seq_rollclass` (KH laws).** The function extraction appends
`--func seq_keyHoldFlags --func seq_keyHoldBegin --func seq_keyHoldEnd`; add
`$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.h --typedef instrument_type_t --out $(GEN)/rc_imt.h`
and include `rc_imt.h`. New stand-ins: `pat_trackSustain()` (a `host_sus[7]` byte),
`seq_getTrackPlayedScene()` (0), `instrumentManager_runtimeEngine()` (a
`host_engine[6]`), `voiceControl_stripHold()` (returns `host_strip`, counts calls),
`instrumentManager_applyPendingRelease()` (recorder A, with track). A third break:

```make
	mkdir -p build/break_rollclass_kh
	sed 's/if (!voiceControl_stripHold(track))/if (1)/' \
	  $(GEN)/rc_funcs.c > build/break_rollclass_kh/rc_funcs.c
	@grep -q 'if (1)' build/break_rollclass_kh/rc_funcs.c || \
	  { echo "seq_rollclass_break_kh: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rollclass_kh $(HOSTFLAGS) modules/seq_rollclass.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break_kh -lm
	@if ./build/seq_rollclass_break_kh >/dev/null 2>&1; then \
	  echo "seq_rollclass_break_kh: FAILED (a release over a queued trigger)"; \
	  exit 1; else echo "seq_rollclass_break_kh: caught (KH-3 fails as expected)"; fi
```

- **KH-1:** `seq_keyHoldFlags(t)` is `SEQ_TRIG_HOLD` exactly when `host_engine[slot] ==
  INSTRUMENT_TYPE_COL` and `host_sus[t] != 0`; 0 for a COL with sustain off, a TKT or ALK with
  sustain on, and track 7; track 6 reads `host_engine[5]`.
- **KH-2:** `seq_keyHoldBegin(2)` clears a pre-set `seq_lenWindow[2] = 9` and records exactly
  one A(2); track 7 records nothing.
- **KH-3:** `seq_keyHoldEnd(2)` with `host_strip = 1` records no G; with `host_strip = 0`
  exactly one G(2, brk 0).

**HT3 `im_trigger` (IT-5).** The `InstrumentManager.c` extraction appends
`--func instrumentManager_applyPendingRelease`. The test defines the state it reads,
`static volatile uint8_t instrumentManager_gateRelease[INSTRUMENT_SLOT_COUNT];`, and a recorder
for `Colloid_gateRelease(ColloidVoice *v, uint8_t brk)`.

- **IT-5:** a COL slot with request 1 → one `Colloid_gateRelease(…, 0)` and the request is 0;
  request 2 → brk 1; request 0 → no call; a CLX slot as COL; a TKT slot with request 1 → no
  call and the request is 0; track 6 acts on slot 5.

**HT4 `notemode_test` (NM-KEY6..8).** Makefile: a second generated header

```make
nm_trig.h: ../../Core/Sequencer/sequencer.h
	python3 ../dsp_test/extract.py --src ../../Core/Sequencer/sequencer.h \
	    --macro SEQ_TRIG_LAYER_MASK --macro SEQ_TRIG_HOLD --macro SEQ_TRIG_LEGATO \
	    --out $@
```

added to the prerequisites of `notemode_test`, `notemode_break_hold`, `notemode_break_count`
and to `clean:`. `notemode_host.h` includes `nm_trig.h` and declares
`seq_triggerVoiceEx()`, `seq_keyHoldFlags()`, `seq_keyHoldBegin()`, `seq_keyHoldEnd()` with
the firmware's signatures. In `notemode_test.c` the `seq_triggerVoiceEx()` recorder counts
`normal_calls` exactly as the `seq_triggerVoice()` recorder does (so the existing laws keep
their counts) and keeps the flags; `seq_keyHoldFlags()` returns a `host_keyhold` byte;
`seq_keyHoldBegin()` / `seq_keyHoldEnd()` record the call order with the trigger and the
release (one shared sequence counter).

- **NM-KEY6:** `host_keyhold = SEQ_TRIG_HOLD`: the first note-on calls `seq_keyHoldBegin(2)`
  before `seq_triggerVoiceEx(…, SEQ_TRIG_HOLD)`; a second note-on with `host_sounding = 1`
  passes `SEQ_TRIG_HOLD | SEQ_TRIG_LEGATO`, with `host_sounding = 0` only `SEQ_TRIG_HOLD`.
- **NM-KEY7:** the last note-off calls `seq_keyHoldEnd(2)` once, before
  `liveRec_gestureRelease()`; the first of two note-offs calls neither.
- **NM-KEY8:** `host_keyhold = 0`: flags 0, no `seq_keyHoldBegin()`, no `seq_keyHoldEnd()`.

**HT7 `vc_strip` — New file `tools/dsp_test/modules/vc_strip.c` and a Makefile rule (SD5).** Add
`vc_strip` to `.PHONY` and `all:` (after `voice_control`), and the rule after `voice_control`'s
(`:362–376`):

```make
# S106 P4: the key hold's strip of a voice's queued hold bits (laws VS-* in
# modules/vc_strip.c). Break: the strip touches every voice (VS-1 must fail).
vc_strip: | $(GEN)
	$(EX) --src $(ROOT)/Core/MIDI/MidiVoiceControl.c \
	  --macro VOICE_TRIGGER_RING_SIZE --macro VOICE_TRIGGER_RING_MASK \
	  --typedef VoiceTriggerEvent --out $(GEN)/vcs_types.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_TRIG_LAYER_MASK --macro SEQ_TRIG_HOLD --macro SEQ_TRIG_LEGATO \
	  --out $(GEN)/vcs_flags.h
	$(EX) --src $(ROOT)/Core/MIDI/MidiVoiceControl.c --func voiceControl_stripHold \
	  --rename voiceControl_irqSave=sta_irqSave \
	  --rename voiceControl_irqRestore=sta_irqRestore --out $(GEN)/vcs_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/vc_strip.c -o build/vc_strip -lm
	./build/vc_strip
	mkdir -p build/break_vcs
	sed 's/if (voiceTriggerRing\[read\].voice == voice) {/if (1) {/' \
	  $(GEN)/vcs_funcs.c > build/break_vcs/vcs_funcs.c
	@grep -q 'if (1) {' build/break_vcs/vcs_funcs.c || \
	  { echo "vc_strip_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_vcs $(HOSTFLAGS) modules/vc_strip.c -o build/vc_strip_break -lm
	@if ./build/vc_strip_break >/dev/null 2>&1; then \
	  echo "vc_strip_break: FAILED (another voice's hold bit stripped)"; exit 1; \
	else echo "vc_strip_break: caught (VS-1 fails as expected)"; fi
```

The test file includes `vcs_types.h`, `vcs_flags.h`, defines the state the function reads
(`static VoiceTriggerEvent voiceTriggerRing[VOICE_TRIGGER_RING_SIZE];`,
`static uint8_t voiceTriggerHead, voiceTriggerTail;`) and the host PRIMASK stand-ins
`sta_irqSave()` / `sta_irqRestore()` (as `modules/voice_control.c:105–106`), then includes
`vcs_funcs.c`.

- **VS-1:** a ring of three entries `{voice 2, layers HOLD|LEGATO|0x3}`, `{voice 1, HOLD}`,
  `{voice 2, 0}`: `voiceControl_stripHold(2)` returns 1; the entries' layers become
  `LEGATO|0x3`, `HOLD` (unchanged), `0`.
- **VS-2:** `voiceControl_stripHold(5)` on that ring returns 0 and changes nothing.
- **VS-3:** a wrapped ring (tail 30, head 2: entries at 30, 31, 0, 1, all voice 4 with HOLD):
  returns 1 and clears all four.
- **VS-4:** an empty ring returns 0; voice 7 returns 0.

---

## 6. Test documentation, behaviour notes and risks

### 6.1 Test documentation (each line in the step that adds its test)

- **`tools/dsp_test/Makefile` header (`:4–36`, the "What:" list):** one line per new module,
  in the header's form, for example
  `#               seq_rollclass       modules/seq_rollclass.c (S106 P4: rlt values; + 3 breaks)`,
  and likewise `im_trigger` (+1 break), `pat4_trackhdr` (+1), `liverec_hold` (+1), `vc_strip`
  (+1). The `colloid` paragraph (`:825–852`) gains
  `#             S106 P4: leg  a legato note that re-draws               -> CO-LEG`.
- **`tools/dsp_test/DSP_TEST.md` §5 (the targets table, before the `all` row at `:97`):**

  | Target | What it checks |
  |---|---|
  | `seq_rollclass` | S106 P4: the rlt values through the real trigger helpers (rates to the roll engine, sus/leg/s-l/rel flags and windows, the empty-step rel, the hold mask's writers, the key-hold calls). Three breaks |
  | `im_trigger` | S106 P4: the trigger funnel's flags (the Colloid's open gate and legato bit, the Tetrakt's layer mask), the amp-stage accessor, the pending-release apply. One break |
  | `pat4_trackhdr` | S106 P4: the PAT4 track header written and read back (byte 6 = sustain mode; bytes 4/5 unchanged; the region size). One break |
  | `liverec_hold` | S106 P4: the sustain-mode release decision, R1 and R3a-R3c with Q23/Q24. One break |
  | `vc_strip` | S106 P4: the key hold's strip of a voice's queued hold bits. One break |

  and the `colloid` row (if listed) or §3's colloid line gains "CO-HOLD, CO-LEG (S106 P4)".
- **`tools/midi_test/Makefile` header comment:** "Host test for Core/MIDI/MidiNoteMap.c (S083)"
  becomes "Host tests for Core/MIDI/MidiNoteMap.c (S083) and MidiNoteModes.c (S096 P3; S106 P4
  the held-key count and the key hold)".

### 6.2 Risks and behaviour notes the implementer must keep in view

| # | Risk | What the schedule does |
|---|---|---|
| K1 | **A `rel` right after a deferred `sus`** (SD8): a `sus` deferred past its step boundary by shuffle plus a long micro-timing fires after the next step's `rel` window opened; its open gate replaces the window and the hold stays (plan R1). | Accepted; it needs a deferral longer than one step. Listed for the device test only if you want it checked. |
| K2 | **Stuck holds** (plan R1): length automation below the `rel` step, play-mode jumps, looper replays, a failing `rel` condition, a take boundary (R4), and K1. | Stop and once-stop release them (T-9, T-8); mute does (T-11); a Scene change does (`Colloid_changeDecide()`). |
| K3 | **A sequencer release in the same render pass as the next trigger** still cuts it (plan R12): a len/rel window ending and the next stored trigger pending at one pass, which needs the render to fall behind by more than a master tick. | Unchanged, as today's length windows. The key hold is protected (K-3: `seq_keyHoldBegin()` cancels the window and applies a pending release before its trigger). |
| K4 | **16-bit tick aliasing** (SD6): a hold of 65,536 master ticks or more (5.7 min at 120 BPM) can alias in the release's duration test; with `LIVEREC_HOLD_SUS` already written, an alias within one step interval of a multiple of 65,536 reverts the start to plain. | Accepted (probability interval / 65,536 per hold that long). |
| K5 | **SD2:** in sustain mode, a live overlay roll on a Colloid ends at its key-up. | Matches the recorded roll's end; sustain mode off unchanged. |
| K6 | **The held count is per track** (plan R14): a key pressed on a muted track is not counted, but its note-off is (clamped). | Accepted. |
| K7 | **The odd region size** (plan R4, 10,529 B). | Checked: the struct is `packed`; `SCB->CCR.UNALIGN_TRP` is clear (no source sets it); only the three asserts quote the size; the one plain `uint16_t *` into a region, `patSvc_addressEntry()` (`PatternStackService.c:723–728`), becomes an unaligned halfword access on odd regions, which the M7 supports in normal memory, and it is used inside PRIMASK. No `uint32_t *` cast into a region exists in `Core/Bank/Scene/Pattern`, `filesystem.c`, `copyClear*` or `presetManager.c` (searched). **At P4-3**, the implementer runs `arm-none-eabi-objdump -d build/lxr02.elf` on the functions that take a `pat_scene_region_t *` (`pat_*`, `patSvc_*`, `filesystem_pattern*`, `preset_trackMatches`, `preset_copyBackgroundTrack`, `copyOps*`) and confirms no `ldrd`/`strd`/`ldm`/`stm` addresses region memory; record the result in the notes. |
| K8 | **Layout churn** (plan R5): TIM3 and the mixer can move without a code change of theirs. | §7.1 names each expected change; others are measured, explained and reported. |
| K9 | **`col_sustain` on overrides `rel`** (D3, plan R8). | Unchanged by design (HT2 CO-HOLD checks it). |
| K10 | **SD4:** switching sustain mode off releases the track's held note, a step `sus` note included. | Only on an on → off commit of the cell. |

---

## 7. Gates and device checks

### 7.1 Expected body changes per step (the B-1 body compare)

Per-sample loops never change: after every step `elf_p4_check` reports oscillator loops 84/84
exact and mixer hot loops 37 equal / 0 / 0, and `elf_s099_check` 16/16 exact. A change there
stops the work.

| Step | `TIM3_IRQHandler` | `audio_check_and_render` / `voiceControl_processPending` | `mixer_calcNextSampleBlock` |
|---|---|---|---|
| P4-1 | Body may change (the step event's branch and the deferred fire call the new helpers; LTO is expected to inline them back). A new call to `seq_fireStepTrigger` or `seq_firePlainStep` is allowed and reported | no change | no change |
| P4-2 | Body changes: the flags in the plain path, the rel window and the empty-step call, the window end's mask clear, the once-stop release, `seq_triggerVoice()` → `seq_triggerVoiceEx()`. New calls allowed: `seq_triggerVoiceEx`, `seq_relStart`, `seq_stepNoTrigger`, `seq_susHold*`, `voiceControl_noteOnLayers` (if not inlined) | Body changes: the fire path inlined into them (the Colloid case's gate and `first`, the Tetrakt masks, `Colloid_triggerVoice()`'s legato guard if inlined). A new call to `Colloid_isSounding` is allowed | no change in its own work (`instrumentManager_calcSlotAsync()` is not edited); any body change is layout and must be explained (S106 P2 L12) |
| P4-3 | no change | no change | no change (the region is not read by the render) |
| P4-4 | no change | no change | no change |
| P4-5 | Body changes: the flam branch of `seq_processLiveTicks()` (mask, `seq_triggerVoiceEx()`) | no change | no change |

Any other call-set change stops the work (§0.6 R1, R6).

### 7.2 Device checks (your hardware test after P4-5)

The plan's §9 list (items 1–16) is the test. This schedule adds:

17. **SD3:** a `leg` step after silence (no note sounding) plays a normal note; a `leg` step
    while a note releases restarts it.
18. **SD4:** with a key held on a Colloid in sustain mode, switching `sus` to `off` on the STEP
    page releases the note at once.
19. **SD2:** in sustain mode, an overlay roll on a Colloid stops sounding at its key-up; with
    sustain mode off it behaves as before.
20. **The third screen's markers:** the second half of the track page shows `*`, the `sus`
    screen shows `<`.
21. **Load/Save round trip of the mode:** save a Pattern with `sus` on for one track, load it
    into another Scene: the bit follows; load a Pattern saved before this build: `sus` is off
    on every track.

---

## 8. Statements made out of date (for you to act on)

The plan's §11 list applies unchanged. This schedule adds:

- `MEMORY.md` §Scene/Bank "pat_background_region (S077; S098 P2): 10,528 B" → 10,529 B.
- `MEMORY.md` §Menu/UI "Step edit (S099 P2): … vel/nte/tim/fil then cdn/rol/rtm. `rfl`
  renamed `fil`" → `len` and `rlt`.
- `MODULE_INTERCHANGE_SPEC.md` "Core/MIDI": `midiNoteMode_noteOff()` takes `ageUs`;
  `voiceControl_stripHold()`; the trigger flags `SEQ_TRIG_*` (sequencer.h) in `layers`
  bits 6/7; `liveRec_trigger_t.keyFlags`; `liveRec_gestureRelease()`.
- `PATTERN_DYNAMIC_STACK.md` §6.x: `seq_fireStepTrigger()` / `seq_firePlainStep()` /
  `seq_stepNoTrigger()`, `seq_relStart()`, `seq_susHoldMask` and SD1 (no Scene-change clear).
- `PERFORMANCE_RECORD_SPEC.md` §3: the hold slot (hold view of `liveRec_roll[]`),
  `liveRec_placeCapture()`, R1's 500 Hz time test, R5, SD2, SD4, SD7.
- `COLLOID_MODULE_REFERENCE.md`: `COL_TRIG_FIRST` / `COL_TRIG_LEGATO`, `Colloid_isSounding()`,
  SD3; "S095 P3 F3: no legato" becomes "legato through the rlt leg / s-l trigger".
- `STORAGE_SRAM_MANIFEST.md`: the RAM rows of §0.3 (`seq_susHoldMask` 1 B,
  `midiNoteMode_held` 7 B, the region +1 B × 17).
- `FILESYSTEM_SPEC.md`: PAT4 track-header byte 6; `filesystem_patternApplyTrackHeader()`, the
  one reader of the track headers.
- `MENU_UI_SPEC.md`: `MENU_SEQ_TRACK_SUS_SUBPAGE`, the VOICE re-press cycle, the `*` and `<`
  markers, the scroll chain from `rmp`.

---

## 9. Exit report (the implementer's, R8)

For each step P4-1 .. P4-5:
- `make -C tools/dsp_test -k all`: every failure by name (only the B-1 list may appear), and
  each new law group's pass count;
- `make -C tools/midi_test run`: both old breaks and `notemode_break_count` "caught";
- every new break line ("caught (… fails as expected)");
- `elf_p4_check` and `elf_s099_check` lines;
- the body compare of the four symbols, with the cause of each change against §7.1;
- the `nm -S` symbol differences above 256 B, with causes (R6);
- flash (linked, cumulative vs B-1) against R5's line, ITCM, SRAM1 `.bss`, `.data`;
- after P4-2, P4-3, P4-4, P4-5: the RAM rows against §0.3 by symbol (R4);
- after P4-3: the K7 objdump result.

Then the hand-over for the device test (§7.2).

---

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
