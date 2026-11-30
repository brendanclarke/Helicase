# S106 P7 — Generators pre-implementation: implementation schedule

**Date:** 2026-11-30. **Branch:** `dev-ph7-alkaline`. **Base tree:** `c22a5607` (clean). Every
line number below is for that tree.
**Status:** schedule. No source is changed by this document. The design is
`S106_P7_GENERATORS_PRE-IMP.md` revision 2, which builds on `S106_P6_GENERATOR_MENU_ARP.md`.

**Decisions in force:**
- `S106_P6_GENERATOR_MENU_ARP.md` §15 A and B, as recommended (accepted 2026-11-30), and the F1
  additions (the `>= 32u` guard, the casts, the PRIMASK sections).
- `S106_P7_GENERATORS_PRE-IMP.md` §13, PQ1–PQ12. This schedule reads your "ok, do the code deep
  dive" as "as recommended". **If any PQ is answered otherwise, the entries named in §0.4
  change.**
- §0.4 lists the decisions this dive had to make where the plan was silent or the code forced a
  choice. **Please confirm them**, SD1, SD8 and SD11 above all.

**What the dive changed against the plan:**

| Plan | The code | This schedule |
|---|---|---|
| PQ2 (b): synthesise lane descriptors into one scratch | `sceneModTarget_descriptor()` is called from three contexts: the main loop (menu, drain), the render (the LFO and velocity target paths in `InstrumentManager.c:4553`, `:4656`, `:5065`) and TIM3 (`seq_restoreAllSceneAutomation()` via `seq_handleMasterBoundary()`, `sequencer.c:5690`). One shared scratch can be overwritten under a caller | **SD1:** lane rows are real `const` rows (no scratch, no race), with **NULL name pointers**. The two formatters build lane names from the index rule. The 13 rows that audio out and shuffle held become lane rows in place, and 22 rows are appended |
| W3: the D1 automation cases go | `menu_sceneSettingAutomationTarget()` (`menu.c:5311–5330`) hard-codes audio out as ID `384 + 8 + slot`. Those are exactly the IDs the lanes take (layout B). The `ou` cell would write and clear arp lanes | The audio-out arm is removed in the same entry as the rows (T-6). **Not optional** |
| W3: the D1 automation cases go | Once audio out has no target row, the whole audio-out step-override machinery is dead: `audio_out_step_override[6]`, `preset_applyVoiceAudioOutRuntime()`, `preset_setAudioOutStepOverride()`, `preset_clearAllAudioOutStepOverrides()`, `preset_clearAudioOutStepOverride()`, `preset_getEffectiveAudioOut()` | **SD2:** they are removed (−12 B RAM, flash saved). The `ou` display reads the retained route |
| W2/E3: "a logging-off build links nothing" | `DEV_MODE_LOGGING` is `1` in `config.h:88`, so today's images are DEV builds | **SD7:** E3's flash counts in the images you flash. P7-2's line includes it |
| W6: switch hooks at the four P1 switch functions | A fifth path moves tracks to Scene 17: `seq_moveTracksToBackgroundScene()` (`sequencer.c:3275`, caller `presetManager.c:4653`). `seq_clearPerTrackOverrides()` (`:2418`) has no caller | The fifth path gets the hook (E-12). The dead function is listed for the R-3 survey |
| W6: `gen_init()` at boot | Every engine variable can start from a static initialiser | **SD12:** no `gen_init()`, no `main.c` edit. The request mask starts at `0x7F` |
| W8: three screens (`gen in1 in2 in3` / `oct dir vel nln` / `ato cmt`) | Static pages traverse 8 cells per sub-page as two halves (`menu_moveToMenuItem()`, `menu.c:16473–16514`); SELECT picks the sub-page | **SD8:** sub-page 0 = `gen` + the 7 field cells (two halves of four); sub-page 1 = `ato` (`cmt` reserved) |
| W8: held-step field edits, the underline, SEQ held steps on the Generator page | The `sa_*` family is keyed to `SEQ_PAGE` sub-page 0 and to STEP-mode SEQ buttons. What a SEQ **tap** does in Generator mode is not defined (P1 Q16 defines only "held") | **SD11:** P7 builds the pure parts (the field-to-lane target map, the masked merge, the target-to-field map) and host-tests them. The SEQ-button wiring in mode 6 waits for your answer to SD11 and lands in P8, when a type has fields to edit |
| W5: RE5 callers | `scene_commitSettings()` (`SceneData.c:1217`) and the AutoSave apply write through setters, so each changed byte already notifies | RE5 is called only by the three direct whole-Scene writers (S-11) |

---

## 0. How to use this schedule

### 0.1 Conventions

- **Line numbers** are for `c22a5607`. Every entry quotes an anchor (a line to search for),
  because earlier edits shift numbers. **Within one file, apply entries bottom-up**, or find
  each anchor by text.
- **Action:** **Add** (new code at the place named), **Modify** (replace the quoted lines with
  the form shown), **Remove** (delete the quoted range), **New file**, **Delete file**.
- **Comment blocks:** every change carries one, paste-ready, as documentation beside the code.
  A comment never cites a schedule entry ID. It may cite the session (`S106 P7`), the plans'
  sections and questions (`S106 P7 plan W6`, `(PQ9)`), and the P6/P5 items (`V1`, `D1`).
- **Code** is complete where it is new. For a Modify, the entry shows the new form.
- **Indentation** follows the function being edited. `sequencer.c` mixes four-space bodies and
  tab bodies; each entry says which.
- **No entry edits `MEMORY.md` or `knowledge_files/`.** §11 lists the statements made out of
  date.

### 0.2 Order of work (each step: build, host tests, gates; then the next)

| Step | Entries | What it does | Visible to you |
|---|---|---|---|
| P7-0 | B-1, H-1 .. H-3 | Baseline; CO-PWG made deterministic (test-only); P4 notes moved; run-2 baselines and build outputs removed | — |
| P7-1 | R-1 .. R-3 | OD11 (`noinline` on the two copy/clear runners); the `COLD_LAST` trials; the survey report | — |
| P7-1b | R-4 | The page spike: a scratch worktree, measured and discarded. Its figure resets P7-7's line | — |
| P7-2 | F-1 .. F-6, G-1 .. G-3, X-1 .. X-4 | F1 complete; the shared type guard on reads and writes (E6, E8); the DEV fault capture (E3) | `5sc`–`7sc` restore at a transport reset |
| P7-3 | T-1 .. T-14 | Audio out and shuffle leave the automatable set; the generic `GEN_LANE` kind in layout B (not pickable yet); the dead audio-out override machinery removed | `ou` and `shu` lose step automation |
| P7-4 | S-1 .. S-12 | The generator Scene arrays, one setter, AutoSave v4, `sceneset`, keep mask, fan-out; RE5 | — (the first boot rejects the v3 AutoSave record) |
| P7-5 | E-1 .. E-14, Q-1 .. Q-9 | The engine (type-agnostic, `off` only in firmware, `tst` on the host); the routed read; the `ato` gate; the switch hooks; the service; lanes become pickable when a type has fields | — |
| P7-6 | V-1 .. V-4 | Hooks on registry flags: V6 (`s-l`), V8 (echo marks), V10 (`seq_releaseTrackHolds()`, shared with mute), V9 (the auto-on helper) | — |
| P7-7 | M-1 .. M-18 | The Generator page on SHIFT+MODE STEP (PQ1): entry, LED, static block, the registry hook in the label/value/commit/visibility paths, the `gen` browse, `ato`, the SEQ output row, the Morph view predicate | the page, with `gen` = `off` |

**After each step** (§0.6 makes each item a stop condition):
- `make all && make img` (the Makefile runs `link_budget.py` at the end);
- `make -C tools/dsp_test -k all`: only `voice_control` 14 and `alkaline` AL-OD0 may remain
  (CO-PWG is fixed at P7-0). It rewrites tracked outputs under `tools/dsp_test/build/`, as every
  session's runs have;
- `make -C tools/midi_test run` passes (it also rewrites tracked binaries; committing them is
  your decision);
- the step's own host laws (§9), written in that step, passing, with each break proof caught;
- the ELF gates (`elf_p4_check`, `elf_s099_check`, the body compare of
  `mixer_calcNextSampleBlock`, `TIM3_IRQHandler`, `audio_check_and_render.part.0`) against the
  step's expectation in §10;
- the step's flash, ITCM and SRAM1 `.bss` / `.data`, recorded as a delta from the previous step
  in `S106_P7_NOTES.md` (R7). Never in this schedule.

### 0.3 RAM (approved at P6 AQ15, ≈ 5,340 B SRAM1)

| Row | Owner | Region | Bytes | Object | Entry |
|---|---|---|---:|---|---|
| F1 | `sequencer.c` | SRAM1 `.bss` | +4 (+4 alignment) | `seq_scene_automation_dirty` 32 → 64 bit | F-1 |
| AO | `presetManager.c` | SRAM1 `.bss` | **−12** | `audio_out_step_override[6]` removed (SD2) | T-9 |
| C | `SceneData.c` | SRAM1 `.bss` | +1,309 | `scene_gen_settings_t gen` (77 B) in 17 `scene_t` | S-2 |
| K | `filesystem.c` | SRAM1 `.bss` | +74 | stage cache 2,048 → 2,122 B (the assert at `:1189`) | S-9 |
| S | `GeneratorEngine.c` | SRAM1 `.bss` | 3,696 | `gen_trig[7][16]` + `gen_spec[7][128][4]` | E-3 |
| R | `GeneratorEngine.c` | SRAM1 `.bss`/`.data` | ≈ 140 | masks, built lanes/length/type, lane overlays, Pattern-dirty mask (E-3) | E-3 |
| M | `menu.c` | SRAM1 `.bss` | 2 | the `gen` browse candidate and its edit flag | M-12 |
| E3 | `main.c` | backup SRAM | 224 | the fault capsule at `0x40024000` (DEV builds only; not linked RAM) | X-2 |
| | | **Total SRAM1** | **≈ 5,221** | plus section padding, measured | |

R is smaller than P6's ≈ 242 B because `gen_live[]` (the live arp) and `gen_fixed` are not built
(AQ8, Q-B9). Stack-only: `gen_buildNow()`'s 16 B trigger image; the routed read's
`pat_step_specials_t` (8 B) in TIM3, which the step event already holds.

### 0.4 Schedule decisions needing your confirmation

| # | Decision | Why the dive made it |
|---|---|---|
| SD1 | **Lane target rows are real `const` rows with NULL `long_name`/`short_name`; `sceneModTarget_formatShort()`/`formatFull()` build `1g1`..`7g5` / "Track" "1 Gen 1".** The 13 rows that audio out (indices 8..13) and shuffle (35..41) used become lane rows in place; 22 rows are appended (indices 42..63). PQ2's synthesised form (b) is not used | (b) needs one scratch descriptor shared by the main loop, the render and TIM3 (§ header table). Real rows have no lifetime rule. Their cost is the 22 appended rows only (Est. 528 B of rows, no strings). NULL names also exclude lanes from MIDI Learn file I/O with no new code: the writer skips a NULL key (`MidiLearn.c:522`), the parser skips a NULL name (`:645`) |
| SD2 | **The audio-out step-override machinery is removed** (SD header table). The VOICE `ou` cell then shows the retained route | No producer remains after D1. The six functions and the 12 B array would be dead code |
| SD3 | **The shuffle step-override storage stays** (`presetMorphEngine.c` `track_param_override_*[PRESETMORPH_TRACK_SHUFFLE]`); only its producer goes | The storage is shared with length and scale on the S078 timing path. Removing one row of it is a timing-path change for a few bytes; it is listed for the R-3 survey instead |
| SD4 | **On a routed track, the live-record ring's fired bit (`rec_fired`, `sequencer.c:4177–4179`) reads the input Pattern; the roll cut and the trigger read the output** | P6 §12: live record writes and reads the Pattern (G30). LATCH re-stamps own-Instrument values onto steps whose ring entry fired; those are Pattern steps |
| SD5 | **E6 returns 0 for a descriptor that does not belong to the slot's runtime**, as `instrumentManager_readRuntimeByte()` already returns 0 for every unreadable row | `ParamDescriptor` has no default field (`InstrumentManager.h:420–440`); the plan's "the descriptor's default" does not exist |
| SD6 | **E3 is the HardFault capture only:** no DWT watch, no DebugMonitor, no render cap. r4–r11 are pushed on the faulting stack (0 B SRAM1). The capsule is emitted from backup SRAM to the trace once at boot (stage `'y'`, flags = word index), then consumed; no SRAM1 copy. No forced-fault gesture is added | The plan asked for "the Appendix A capture without the watch and without the render cap". Appendix A's `diag_seen[56]` and `diag_regs[8]` (256 B SRAM1) are not needed when the boot emission reads backup SRAM directly. A test gesture would be new UI for a DEV feature |
| SD7 | **E3's flash counts in P7-2's line** (Est. +350..+500 B) | `DEV_MODE_LOGGING` is 1 today (`config.h:88`) |
| SD8 | **Page layout (static model):** sub-page 0 = `gen` + field cells 0..6 in two halves; sub-page 1 = `ato` (cell 1 reserved for `cmt`). A type's fields beyond its count are hidden | §0 header table. P6's three-screen layout needs a private screen model, which W8's reuse rule forbids |
| SD9 | **The `gen` and field cells use a tagged `DTYPE_0B127`:** tag 7 = the type, tags 8..14 = field 0..6. `parameter_dtypes[]` holds them statically; `menu_formatDtype3()` gains one branch | The 4-bit `DTYPE_MENU` id space is full (ids 0..15 used, `MenuText.h:30–45`). Tagged 0..127 is the S099 P2 / S105 P1 precedent |
| SD10 | **Generator cells read the Scene directly** (`menu_cellDisplayValue()` hook) and **commit to the Scene** (`menu_cellCommitValueEx()` hook). No `parameter_values[]` mirror is kept, so no mirror refresh is needed at a track, Scene or type change | A mirror needs an apply at every track, Scene, type and Morph-view change (P4's `pat_applyTrackSettingsToMenu()` pattern). Reading the Scene needs none |
| SD11 | **Mode 6 SEQ buttons and the field held-step overlay are not wired in P7.** P7 builds and host-tests `gen_laneTarget()`, `gen_fieldMergeLane()` and `gen_fieldsOfTarget()`. **Question for you:** in Generator mode, should a SEQ **tap** (a) do nothing (SEQ buttons only hold steps for automation), (b) toggle the input Pattern step as in STEP mode, or (c) select the step for the step-edit screens? | P1 Q16 defines "held" only. In P7 no type has fields, so nothing can be edited on the device. P8 wires mode 6's SEQ buttons into the `sa_*` family once you answer: one page predicate (`SEQ_PAGE` → SEQ or Generator) in the five `sa_*` functions, one dispatch in `menu_seqCellToTrackTarget()`, the per-step merge in the write loop |
| SD12 | **No `gen_init()`**: static initialisers | §0 header table |
| SD13 | **The switch-time build is called at the end of `seq_selectActivePattern()` and `seq_assignTracksToScene()`**, both foreground, time-budgeted (`GEN_BUILD_BUDGET_US`, 300 µs in P7; P8 sets it from the arp's measurement) | P6 AQ6 (c). The two functions are the whole-Scene and per-track entry points (`menu.c:10710`, `sequencer.c:2487`) |
| SD14 | **The `ato` gate sits inside `seq_queueStepAutomations()`** (one test reaches both the on-time and the deferred queue) **and a new `seq_stepAutoCount()`** replaces the three `pat_stepAutomationCount()` calls of the step event and the ramp predictor | One gate per read, not per call site |
| SD15 | **P7-2's line is +1,000 B, P7-3's +1,700 B, P7-7's +9,600 B** (PQ6 recommended +8,700 in total) | E3 (SD7) and the 22 appended lane rows (SD1) were not in the plan's sum. §10 has the per-step basis |

### 0.5 Rules for the implementer (binding for this schedule)

- **R1 — No step without its gates.** A step is done only when everything in §0.2's "After each
  step" list passes, including that step's host laws and break proofs. If a gate fails, stop
  and report; never carry a failing or unwritten gate to the next step.
- **R2 — Tests exercise the firmware.** The code under test is always the firmware's own text:
  extracted with `tools/dsp_test/extract.py` (`--func`, `--object`, `--typedef`, `--enum`,
  `--macro`, `--body`), or compiled from the source under a host-test switch
  (`GEN_HOST_TEST`, as `MIDI_NOTEMODE_HOST_TEST`). Hand-written stand-ins provide only
  dependencies. A test never hand-copies a function, macro, table or type that belongs to the
  change under test. A break proof seds the extracted text under `build/` and must fail a named
  law, with a `grep` proving the sed applied.
- **R3 — Only the listed changes.** If the build forces anything else (a static assert, a
  size, an include, a warning `-Werror` would reject), stop and report it with its byte cost.
- **R4 — RAM.** After P7-2, P7-3, P7-4 and P7-5, compare the `.bss` + `.data` delta from B-1
  with §0.3 by symbol (`arm-none-eabi-nm -S`). An object not in §0.3, or a row more than 8 B
  over, stops the work for sign-off.
- **R5 — Flash.** The lines (§10), cumulative and linked, against the **recovered** base (B-1
  plus R-1/R-2 as kept): P7-2 +1,000, P7-3 +1,700, P7-4 +2,800, P7-5 +7,000, P7-6 +7,300,
  P7-7 +9,600 (P7-7's line is reset by R-4). Above a line, stop and report the per-symbol
  difference. No continuation without your answer.
- **R6 — Shapes that move LTO inlining.** Do not convert an existing dispatch, ternary or call
  shape into another form unless an entry shows it. After every step compare `nm -S` with the
  recovered base; a symbol that appears, disappears or changes by more than 256 B outside the
  entries' own functions is reported with its cause.
- **R7 — Notes go elsewhere.** Notes, measurements and deviations go to `S106_P7_NOTES.md`
  (new, repository root). This schedule is not edited during implementation.
- **R8 — Exit report.** Each gate's result as measured: suite failures by name, each loop-gate
  line, each body-compare line, flash, ITCM, `.bss`, `.data`. Never "gates pass" alone.

---

## 1. Step P7-0 — baseline and housekeeping

### B-1 — baseline (no source change)

In a clean tree at `c22a5607`:
1. `make all && make img`; record `link_budget.py` and `arm-none-eabi-size -A build/lxr02.elf`.
   Expected: flash 716,328 / 753,664 B, ITCM 15,424 B, `text` 715,864, `data` 464, `bss`
   422,720 (measured for this schedule).
2. `make -C tools/dsp_test elf_p4_snapshot elf_s099_snapshot`, the three bodies
   (`python3 tools/dsp_test/elf_symdump.py` on the three symbols), and
   `arm-none-eabi-nm -S --size-sort build/lxr02.elf` → `tools/dsp_test/baselines/s106p7/`.
3. `make -C tools/dsp_test -k all > tools/dsp_test/baselines/s106p7/host_suite.txt 2>&1`;
   `make -C tools/midi_test run`.

### H-1 — CO-PWG made deterministic (F2, A8) — `tools/dsp_test/modules/colloid.c` (test only)

- **Procedure:** run `make -C tools/dsp_test colloid` ten times; record the CO-PWG result of
  each. Then build the module with `-fsanitize=memory` (clang) or with `-O0
  -ftrivial-auto-var-init=pattern`: the law that changes is reading uninitialised host state.
- **The fix** zero-initialises that state at the start of the CO-PWG group (a `memset` of the
  voice or buffer it reads, or a `static` reset between groups), in the **test file only**.
  Firmware text is not touched (R2).
- **Comment block** at the fix:

```c
/*
 * S106 P7 (F2): CO-PWG reads host state the earlier groups leave behind.
 *
 * What: the group starts from a zeroed <object> so its result no longer
 * depends on which laws ran before it. Why: the law passed or failed across
 * identical reruns (S106 P4 notes: 0, 1 and 2 failures), which weakens the
 * "a failing gate stops the work" rule. Inputs: none. Output: CO-PWG is
 * deterministic. Firmware text unchanged.
 */
```

- **Gate:** ten identical reruns give the same CO-PWG result (pass). Recorded in the notes.

### H-2 — the P4 notes move (D1) — documents only

Move `S106_P4_IMPLEMENTATION.md` §10 verbatim into a new `S106_P4_NOTES.md` and leave in §10
the one line: "Moved to `S106_P4_NOTES.md` (S106 P5 revisions D1)." This is a separate,
document-only turn (`MEMORY.md` §Document edits: no other file in the same turn).

### H-3 — run-2 leftovers that nothing replaces — **Delete files**

- `tools/dsp_test/baselines/s106p1/` (the whole directory; tracked);
- the tracked run-2 build outputs:
  `tools/dsp_test/build/{autosave_scene,autosave_scene_break,gen_engine,gen_engine_break,scene_targets,scene_targets_break,seq_routing,seq_routing_break,seq_scenemask,seq_scenemask_break}`,
  `tools/dsp_test/build/gen/{GeneratorEngine.host.c,GeneratorEngine.host.h,seq_routing_funcs.c,seq_scenemask_funcs.c}`,
  `tools/dsp_test/build/break_gen/`, `build/break_routing/`, `build/break_scenemask/`.

The run-2 sources stay until the step that replaces each (§9.3).

---

## 2. Step P7-1 — flash recovery

### R-1 — OD11: `noinline` on the copy/clear runners — **Modify**

`Core/Menu/CopyClear/copyOps.h:184`, anchor `uint8_t ccCopy_runJob(const cc_job_t *job);`:

```c
/*
 * S106 P7 (OD11): kept out of line.
 *
 * What: noinline on the one call site in ccSvc_tick(). Why: LTO folds both
 * job runners into ccSvc_tick() (8,900 B at c22a5607); run 2 measured the
 * attribute at -792 B linked. Kept only if this tree's linked image is
 * smaller (S106 P7 plan C5). Callers: ccSvc_tick() (copyClearService.c).
 */
uint8_t ccCopy_runJob(const cc_job_t *job) __attribute__((noinline));
```

`Core/Menu/CopyClear/clearOps.h:153`, anchor `uint8_t ccClear_runJob(const cc_job_t *job);`: the
same form and comment, with `ccClear_runJob`.

**Gate:** measured alone against B-1. Keep it only if smaller and every ELF gate is unchanged.
Record the saving; it becomes part of the recovered base.

### R-2 — the `COLD_LAST` trials — **Modify** `Makefile:254–264`, one source at a time

For each of `Core/Hardware/frontPanel/buttonHandler.c`, `Core/Hardware/frontPanel/ledHandler.c`
and `Core/MIDI/MidiLearn.c`: add it to `COLD_LAST` (after `copyClearService.c`), build, record
flash, the mixer and TIM3 bodies and the loop gates. **Keep** a move only if flash is smaller
and `mixer_calcNextSampleBlock` and `TIM3_IRQHandler` are unchanged or their change is layout
only (L12). Otherwise revert it. The Makefile comment above `COLD_LAST` (`:245–253`) gains one
line per kept move:

```make
# S106 P7 (R-2): <file> moved here after a linked trial: <saving> B, hot bodies unchanged.
```

### R-3 — the survey report (no source change)

Into `S106_P7_NOTES.md`, a table of candidates, each with a **measured** saving from a scratch
trial (reverted) and a risk note:
- single-call runners that LTO folds into large callers (the OD11 pattern), among the §2 symbols
  of the plan over 3 KB, priced with `noinline` trials;
- `seq_clearPerTrackOverrides()` (`sequencer.c:2418`, no caller) and the retired SOM cells
  (`menu.c:1443–1446`, `PAR_SOM_*`);
- the shuffle step-override row (SD3);
- the Scene target descriptor's redundant `id` field (`id == 384 + index` for every row): one
  field fewer in 64 rows;
- near-duplicate bodies: the four `filesystem_*Directory_tick` functions (16,928 B together),
  `menu_repaint` / `menu_repaintGeneric` (14,648 B).

`noinline` and `COLD_LAST` candidates that measure smaller are applied in R-1/R-2's way. Any
refactor of storage or menu code is only reported (PQ4).

### R-4 — the page spike (P7-1b; nothing enters the tree)

1. `git worktree add ../Helicase-p7spike c22a5607` plus R-1/R-2 as kept.
2. In the worktree apply exactly M-1 .. M-15 of §8, with a **stub** engine:
   `gen_fieldDesc()` returns one fixed field (lane 0, 7 bits) and `gen_setType()` is empty.
3. `make all`; record flash against the recovered base and the per-symbol diff.
4. `git worktree remove ../Helicase-p7spike`.
5. The measured figure, plus 25 %, replaces P7-7's line in R5. If any path needed more than
   the entries show, stop and report it (the W8 stop condition).

---

## 3. Step P7-2 — F1, the shared type guard, the DEV fault capture

All `sequencer.c` entries in this section use **four-space** bodies unless stated.

### F-1 — `Core/Sequencer/sequencer.c:1613–1627` — **Modify** (the mask and its update helper)

Replace the declaration `static uint32_t seq_scene_automation_dirty;` and its comment with:

```c
/*
 * Scene-target step-automation restore bitmap (S106 P7, F1: 64-bit).
 *
 * What: one bit per Scene target-table entry (index 0..63). Why: Scene-target
 * step values are runtime overlays, so a transport restore must know which
 * retained values to re-apply. The table reaches index 63 once the generator
 * lanes fill the 64-ID block (S106 P7 plan W3); the former 32-bit mask lost
 * every index from 32 (a register LSL by 32..63 gives 0 on this core), so
 * 5sc..7sc and the shuffle rows never set their bit and never restored.
 * Writers: seq_sceneAutoUpdate() only. Contexts: the drain's set, the R12
 * clear and the Scene-change clears run in the main loop; the transport
 * restore and zeroing run in TIM3 (seq_handleMasterBoundary()) or the
 * main loop (transport start/stop). A 64-bit read-modify-write is two words,
 * so every write goes through the PRIMASK section below and every walk reads
 * a snapshot (seq_sceneAutoRead()). RAM: 8 B SRAM1 (+4 against 32-bit).
 * Affiliates: seq_applySceneAutomation(), seq_restoreAllSceneAutomation(),
 * seq_clearSceneAutomationBit(), seq_clearSceneAutomationDirtyFor().
 */
static uint64_t seq_scene_automation_dirty;

/*
 * The only writer of seq_scene_automation_dirty (S106 P7, F1).
 *
 * What: mask = (mask & ~clearBits) | setBits, under PRIMASK (nesting-safe:
 * the previous PRIMASK is restored, so a TIM3 caller is unaffected). Why: the
 * main-loop writers raced the TIM3 restore with a plain read-modify-write; a
 * restore that ran between the drain's overlay write and its bit set missed
 * that target once. Inputs: two 64-bit masks. Output: the new mask.
 * Flash: noinline - five call sites would each inline the section (the
 * seq_keyOwnUpdate() precedent, S106 P5 revisions §3.2).
 * Accessors: seq_markSceneAutomationBit(), seq_clearSceneAutomationBit(),
 * seq_clearSceneAutomationDirty(), seq_clearSceneAutomationDirtyFor(),
 * seq_clearAutomationDirty().
 */
static void seq_sceneAutoUpdate(uint64_t clearBits, uint64_t setBits)
    __attribute__((noinline));
static void seq_sceneAutoUpdate(uint64_t clearBits, uint64_t setBits)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    seq_scene_automation_dirty =
        (seq_scene_automation_dirty & ~clearBits) | setBits;
    __set_PRIMASK(primask);
}

/* A consistent copy of the mask for a walk (S106 P7, F1). */
static uint64_t seq_sceneAutoRead(void)
{
    uint32_t primask = __get_PRIMASK();
    uint64_t mask;

    __disable_irq();
    mask = seq_scene_automation_dirty;
    __set_PRIMASK(primask);
    return mask;
}

/*
 * Set one restore bit (S106 P7, F1).
 *
 * Inputs: index 0..63 from sceneModTarget_indexFromId(); larger values are
 * ignored. Output: the bit set. Accessor: seq_applySceneAutomation().
 */
static void seq_markSceneAutomationBit(uint8_t index)
{
    if (index >= 64u)
        return;
    seq_sceneAutoUpdate(0u, 1ull << index);
}
```

### F-2 — `sequencer.c:1642`, `:1664` — **Modify** (the two zeroings)

In `seq_clearAutomationDirty()` (`:1636`): `    seq_scene_automation_dirty = 0u;` becomes

```c
    seq_sceneAutoUpdate(~0ull, 0u);   /* S106 P7 F1: one guarded write */
```

In `seq_clearSceneAutomationDirty()` (`:1662`): the same replacement.

### F-3 — `sequencer.c:1695–1739` — **Modify** (`seq_clearSceneAutomationDirtyFor()`)

`    uint32_t mask = seq_scene_automation_dirty;` → `    uint64_t mask = seq_sceneAutoRead();`
and add `    uint64_t drop_bits = 0u;` after it.
`        uint8_t index = (uint8_t)__builtin_ctz(mask);` →
`        uint8_t index = (uint8_t)__builtin_ctzll(mask);`
`        if (drop)` / `            seq_scene_automation_dirty &= (uint32_t)~(1u << index);` →
`        if (drop)` / `            drop_bits |= 1ull << index;`
and after the loop's closing brace:

```c
    /* S106 P7 F1: one guarded write for every dropped bit. */
    if (drop_bits)
        seq_sceneAutoUpdate(drop_bits, 0u);
```

(T-4 removes this function's audio-out and shuffle case labels in P7-3.)

### F-4 — `sequencer.c:1741–1760` — **Modify** (`seq_clearSceneAutomationBit()`)

```c
/*
 * Clear one bit in the Scene-automation dirty mask (S081 §5.2; S106 P7 F1).
 *
 * What: clears the bit at position `index`. Why: a menu edit of a Scene
 * target clears that target's held bit so the restore path does not revert
 * the edit (R12). S106 P7: the guard is 64, not 32; under the 32 guard a menu
 * edit of a target at index 32..63 (5sc..7sc, every generator lane) left its
 * bit set and the next transport reset put the automated value back.
 * Inputs: index from sceneModTarget_indexFromId(). Outputs: one bit cleared.
 * Affiliates: seq_sceneAutoUpdate(), seq_restoreAllSceneAutomation().
 */
void seq_clearSceneAutomationBit(uint8_t index)
{
    if (index >= 64u)
        return;
    seq_sceneAutoUpdate(1ull << index, 0u);
}
```

### F-5 — `sequencer.c:1835–1890` — **Modify** (`seq_restoreAllSceneAutomation()`)

`    uint32_t mask = seq_scene_automation_dirty;` → `    uint64_t mask = seq_sceneAutoRead();`
`        uint8_t index = (uint8_t)__builtin_ctz(mask);` →
`        uint8_t index = (uint8_t)__builtin_ctzll(mask);`
The loop's last line `        mask &= (mask - 1u);` is unchanged (64-bit arithmetic).

### F-6 — `sequencer.c:4632` — **Modify** (the set, in `seq_applySceneAutomation()`, tab body)

`	seq_scene_automation_dirty |= (1u << index);` →

```c
	/* S106 P7 F1: the guarded 64-bit setter (index 0..63). */
	seq_markSceneAutomationBit(index);
```

**F1 check after F-1..F-6:** `grep -n "seq_scene_automation_dirty" Core/Sequencer/sequencer.c`
shows only F-1's declaration and the two helpers' bodies; `grep -n "(uint32_t)~(1u << index)"`
finds nothing.

### G-1 — `Core/DSP/Instruments/InstrumentManager.c` — **Add** (the shared ownership test)

Before `static uint8_t instrumentManager_readRuntimeByte(` (`:5944`):

```c
/*
 * Does this descriptor belong to the slot's live runtime? (S106 P7, E6/E8)
 *
 * What: nonzero when `descriptor` lies inside the registry table of the type
 * that owns the slot's runtime now (runtime_slot_type). An Advanced type
 * shares its Basic type's table with a longer count, so a Basic row on an
 * Advanced runtime passes. Why: during a deferred Scene switch the active
 * Scene's image can be of another type than the runtime still playing; G2
 * (S106 P5 revisions §9.4) refuses such writes. The test is one helper so the
 * read path (E6) and the write path use the same rule, and so a host law can
 * extract it (E8). Inputs: `own` = the registry entry of the slot's runtime
 * type (NULL refuses), the descriptor. Output: 1/0. Pure; no state.
 * Accessors: instrumentManager_readRuntimeByte(),
 * instrumentManager_writeRuntimeInternal(). Affiliates:
 * instrumentManager_registryEntry(), instrumentManager_slotType().
 */
static uint8_t instrumentManager_descriptorInEntry(
    const instrument_registry_entry_t *own, const ParamDescriptor *descriptor)
{
    return (uint8_t)(own && descriptor &&
                     descriptor >= own->descriptors &&
                     descriptor < own->descriptors + own->descriptor_count);
}
```

### G-2 — `InstrumentManager.c:5944–5953` — **Modify** (E6: the read guard)

In `instrumentManager_readRuntimeByte()`, after the `if (!instance || !descriptor || … ) return
0u;` test add:

```c
    /*
     * S106 P7 (E6, SD5): read only a row of the slot's live runtime type. In
     * the Scene-switch window a descriptor of the incoming type would read an
     * offset of another struct. 0 is the existing "unreadable" answer.
     */
    if (slot < INSTRUMENT_SLOT_COUNT &&
        !instrumentManager_descriptorInEntry(
            instrumentManager_registryEntry(instrumentManager_slotType(slot)),
            descriptor))
        return 0u;
```

### G-3 — `InstrumentManager.c:6081–6088` — **Modify** (G2 uses the helper)

```c
    if (slot < INSTRUMENT_SLOT_COUNT &&
        !instrumentManager_descriptorInEntry(
            instrumentManager_registryEntry(instrumentManager_slotType(slot)),
            descriptor))
        return 0u;
```

replaces the block from `    if (slot < INSTRUMENT_SLOT_COUNT) {` to its closing `    }`. The
comment block above it stays and gains the line: ` * S106 P7: the range test is
instrumentManager_descriptorInEntry(), shared with the read path.`

### X-1 — `Core/Bank/Scene/AutosaveTrace.h:403` — **Add** (E3's stage)

Before `} autosave_trace_stage_t;`:

```c
    /*
     * y: one word of a fault capsule from before the last reset (S106 P7,
     * E3; DEV only). flags = the word index 0..55 (main.c FAULT_W_*), value32
     * = the word. Written once at boot when backup SRAM holds a capsule
     * (magic 'DIAG'); the capsule is then consumed. Producer:
     * faultCapture_bootEmit() (main.c). Consumer: the Appendix B decoder of
     * S106_P5_REVISIONS.md, with stage 'y' for 'Z' 0x40 + index.
     */
    AUTOSAVE_TRACE_STAGE_FAULT_CAPSULE = 'y',
```

### X-2 — `main.c` — **Add** (E3: the capture, DEV only)

After the `#include` block (before `audio_check_and_render()`, `:197`):

```c
#if DEV_MODE_LOGGING
/*
 * Permanent fault capture (S106 P7, E3; DEV_MODE_LOGGING builds only).
 *
 * What: a HardFault stores one 56-word capsule in the 4 KB backup SRAM at
 * 0x40024000 (it survives the software reset; SRAM2 does not on this device,
 * S106 P5 revisions §9.8) and requests a reset. At the next boot the capsule
 * is written to the AutoSave trace, word by word (stage 'y'), and consumed.
 * Why: the S106 Scene-change crash was found only with a scratch image that
 * did this; a future crash must never be silent (P5 question E3). MemManage,
 * BusFault and UsageFault are not enabled separately, so every fault
 * escalates here. No DWT watch, no DebugMonitor, no render cap (those were
 * for one hunt). Layout: the P5 Appendix A word map minus the watch words.
 * RAM: backup SRAM only (not SRAM1); r4..r11 are pushed on the faulting
 * stack. A logging-off build compiles none of this, and the vector stays the
 * startup file's weak Default_Handler.
 * Rule S099 P3 §0: the emission appends to the RAM trace ring at boot and
 * never blocks or reorders core work; the flush is the trace's own.
 */
#define FAULT_CAPSULE      ((volatile uint32_t *)0x40024000u)
#define FAULT_MAGIC        0x44494147u   /* "DIAG" */
#define FAULT_WORDS        56u
#define FAULT_W_MAGIC      0u
#define FAULT_W_KIND       1u   /* 1 = HardFault */
#define FAULT_W_EXCRET     2u
#define FAULT_W_SP         3u
#define FAULT_W_R0         4u   /* r0 r1 r2 r3 r12 lr pc xpsr: 4..11 */
#define FAULT_W_CFSR       12u
#define FAULT_W_HFSR       13u
#define FAULT_W_DFSR       14u
#define FAULT_W_BFAR       15u
#define FAULT_W_MMFAR      16u
#define FAULT_W_TICK       28u
#define FAULT_W_R4         29u  /* r4..r11: 29..36 */
#define FAULT_W_STACK      37u  /* 16 words above the frame: 37..52 */
#define FAULT_W_RCC_CSR    53u  /* the reset cause read at the next boot */

__attribute__((used, noinline, externally_visible))
void faultCapture_store(const uint32_t *frame, uint32_t exc_return,
                        const uint32_t *r4_r11)
{
    volatile uint32_t *const c = FAULT_CAPSULE;
    const uint32_t *above;
    uint32_t k;

    if (c[FAULT_W_MAGIC] != FAULT_MAGIC) {   /* keep the first fault */
        for (k = 0u; k < FAULT_WORDS; k++)
            c[k] = 0u;
        c[FAULT_W_KIND] = 1u;
        c[FAULT_W_EXCRET] = exc_return;
        c[FAULT_W_SP] = (uint32_t)frame;
        for (k = 0u; k < 8u; k++)
            c[FAULT_W_R0 + k] = frame[k];
        c[FAULT_W_CFSR]  = *(volatile uint32_t *)0xE000ED28u;
        c[FAULT_W_HFSR]  = *(volatile uint32_t *)0xE000ED2Cu;
        c[FAULT_W_DFSR]  = *(volatile uint32_t *)0xE000ED30u;
        c[FAULT_W_BFAR]  = *(volatile uint32_t *)0xE000ED38u;
        c[FAULT_W_MMFAR] = *(volatile uint32_t *)0xE000ED34u;
        c[FAULT_W_TICK]  = (uint32_t)time_sysTick;
        for (k = 0u; k < 8u; k++)
            c[FAULT_W_R4 + k] = r4_r11[k];
        /* the interrupted stack above the frame (26 words with FP state) */
        above = frame + (((exc_return & 0x10u) != 0u) ? 8u : 26u);
        if ((uint32_t)above >= 0x2007C000u &&
            (uint32_t)above + 64u <= 0x20080000u)
            for (k = 0u; k < 16u; k++)
                c[FAULT_W_STACK + k] = above[k];
        c[FAULT_W_MAGIC] = FAULT_MAGIC;
    }
    __asm volatile("dsb");
    *(volatile uint32_t *)0xE000ED0Cu = 0x05FA0004u;   /* AIRCR SYSRESETREQ */
    for (;;) { }
}

/*
 * The vector (overrides the weak alias in startup_stm32f765xx.s:233).
 * r0 = the stacked frame (MSP or PSP by EXC_RETURN bit 2), r1 = EXC_RETURN,
 * r2 = the pushed r4..r11. movw/movt are not needed: no literal is loaded.
 */
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile(
        "tst lr, #4          \n"
        "ite eq              \n"
        "mrseq r0, msp       \n"
        "mrsne r0, psp       \n"
        "push {r4-r11}       \n"
        "mov r2, sp          \n"
        "mov r1, lr          \n"
        "b faultCapture_store\n");
}

/*
 * Boot: enable backup SRAM, emit a capsule left by the last reset, consume it
 * (S106 P7, E3). Called once in main() after sysclk_init().
 * Inputs: the capsule and RCC_CSR. Outputs: up to 57 trace records (stage
 * 'y'); RCC_CSR's reset flags cleared (RMVF). Context: boot, before audio.
 */
static void faultCapture_bootEmit(void)
{
    volatile uint32_t *const c = FAULT_CAPSULE;
    uint32_t k;

    *(volatile uint32_t *)0x40023840u |= (1u << 28);   /* RCC_APB1ENR PWREN */
    (void)*(volatile uint32_t *)0x40023840u;
    *(volatile uint32_t *)0x40007000u |= (1u << 8);    /* PWR_CR1 DBP */
    *(volatile uint32_t *)0x40023830u |= (1u << 18);   /* RCC_AHB1ENR BKPSRAMEN */
    (void)*(volatile uint32_t *)0x40023830u;
    if (c[FAULT_W_MAGIC] == FAULT_MAGIC) {
        c[FAULT_W_RCC_CSR] = *(volatile uint32_t *)0x40023874u;
        for (k = 0u; k < FAULT_WORDS; k++)
            autosaveTrace_record(AUTOSAVE_TRACE_STAGE_FAULT_CAPSULE,
                                 (uint8_t)k, c[k]);
        c[FAULT_W_MAGIC] = 0u;                          /* consumed */
    }
    *(volatile uint32_t *)0x40023874u |= (1u << 24);   /* RCC_CSR RMVF */
}
#endif
```

**Verify at implementation** (R3 if it differs): `main.c` already includes
`AutosaveTrace.h` under `DEV_MODE_LOGGING` (`:213–224` use it); `time_sysTick` is visible there.

### X-3 — `main.c:613` — **Add** (the boot call)

After `    sysclk_init();`:

```c
#if DEV_MODE_LOGGING
    /* S106 P7 (E3): emit and consume a fault capsule from before the reset. */
    faultCapture_bootEmit();
#endif
```

### X-4 — vector check (no source change)

After the build: `arm-none-eabi-objdump -s --start-address=0x0800800c --stop-address=0x08008010
build/lxr02.elf` gives the address of `HardFault_Handler` (`arm-none-eabi-nm`), +1 for Thumb.
Recorded in the notes.

---

## 4. Step P7-3 — the automatable set and the generic lane kind (D1, W3, SD1, SD2)

After this step audio out and shuffle are not step-automatable, the 64-ID block holds 35 lane
rows, and no lane is pickable or applied yet (the engine arrives at P7-5). Removing the two kind
constants (T-1) makes the compiler find every site; T-3 .. T-13 are those sites, so **the step
builds only when all of them are applied** (one build after T-13).

### T-1 — `Core/Bank/Scene/SceneModTargets.h:30–31`, `:48–63` — **Modify** (the kinds)

Remove the `SCENE_MOD_TARGET_KIND_AUDIO_OUT` constant and its comment block (`:24–31`). In the
timing group remove `SCENE_MOD_TARGET_KIND_TRACK_SHUFFLE`, and change the group's comment from
"length, scale, or shuffle" / "405..425" to "length or scale" / "405..418". Append after
`SCENE_MOD_TARGET_KIND_TRACK_SCALE`:

```c
    /*
     * Generator lane, one 7-bit lane of one track's generator (S106 P7,
     * layout B; S106 P6 §6.4).
     *
     * What: lane k = 5 x track + lane (track 0..6, lane 0..4) occupies index
     * 8 + k for k < 6 and 29 + k otherwise, the IDs audio out and shuffle held
     * before they left the automatable set (D1). Every other Scene target keeps
     * its ID. voice_slot carries the track; the lane comes from the index
     * (sceneModTarget_genLaneOf()). Rows carry no name strings: the formatters
     * build "1g1".."7g5" and "Track" / "1 Gen 1" (no strings in flash, and a
     * NULL short name keeps lanes out of MIDI Learn files, AQ7). Output: step
     * automation sets a runtime lane overlay in GeneratorEngine
     * (gen_setStepOverride()). A lane is valid for automation only while the
     * track's type has a field on it (gen_laneInUse()), so with no type
     * registered no lane is offered. Type-agnostic: every generator type uses
     * the same 35 lanes. Affiliates: SceneModTargets.c lane rows,
     * seq_applySceneAutomation(), GeneratorEngine.h.
     */
    SCENE_MOD_TARGET_KIND_GEN_LANE
```

After the `scene_mod_target_kind_t` typedef add:

```c
/* S106 P7: generator lanes in the Scene target namespace (layout B). */
#define SCENE_MOD_GEN_LANES        5u   /* lanes per track; = SCENE_GEN_LANES */
#define SCENE_MOD_GEN_LANE_COUNT  35u   /* 7 tracks x 5 */
/*
 * Decode / encode a generator lane ID (S106 P7).
 * sceneModTarget_genLaneOf(): 1 and track/lane for a lane ID, else 0.
 * sceneModTarget_genLaneId(): the ID of (track, lane), or
 * INSTRUMENT_PARAM_INVALID. Pure index arithmetic; any context.
 */
uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *track, uint8_t *lane);
uint16_t sceneModTarget_genLaneId(uint8_t track, uint8_t lane);
```

### T-2 — `Core/Bank/Scene/SceneModTargets.c` — **Modify / Add** (the rows and the formatters)

(1) Before the table (`:19`) add:

```c
/*
 * One generator lane row (S106 P7, layout B).
 *
 * What: the row of lane k at table index `index_`: kind GEN_LANE, track in
 * voice_slot, 0..127, step automation only, no name strings (the formatters
 * build them, SD1). Why: lanes are rows like every other target, so the
 * descriptor pointer has no lifetime rule; the formatters keep 35 name pairs
 * out of flash. Every field is initialised (no -Wmissing-field-initializers,
 * P2 L17).
 */
#define SCENE_MOD_GEN_LANE_ROW(index_, k_) \
    { SCENE_MOD_TARGET_ID(index_), SCENE_MOD_TARGET_KIND_GEN_LANE, \
      (uint8_t)((k_) / SCENE_MOD_GEN_LANES), 0u, 127u, \
      SCENE_MOD_TARGET_USE_AUTOMATION, 0, 0, 0 }
```

(2) Replace the six audio-out rows (`:46–76`, from the comment "Per-voice audio output route
targets" through the `"6ou"` row) with:

```c
    /*
     * S106 P7 (D1, layout B): indices 8..13 were the audio-out targets
     * (1ou..6ou). Audio out is no longer step-automatable; the setting, its
     * cell and its persistence stay. The IDs carry generator lanes k 0..5
     * (track 1 lanes 1..5, track 2 lane 1).
     */
    SCENE_MOD_GEN_LANE_ROW(8u, 0u),  SCENE_MOD_GEN_LANE_ROW(9u, 1u),
    SCENE_MOD_GEN_LANE_ROW(10u, 2u), SCENE_MOD_GEN_LANE_ROW(11u, 3u),
    SCENE_MOD_GEN_LANE_ROW(12u, 4u), SCENE_MOD_GEN_LANE_ROW(13u, 5u),
```

(3) Replace the seven shuffle rows (`:150–163`, `1sh`..`7sh`) and the table's closing `};` with:

```c
    /*
     * S106 P7 (D1, layout B): indices 35..41 were the shuffle targets
     * (1sh..7sh). Shuffle is no longer step-automatable (its Normal value,
     * Morph endpoint and menu edit stay). Indices 35..63 carry generator
     * lanes k 6..34, so the block is full: 64 rows, 0 spare.
     */
    SCENE_MOD_GEN_LANE_ROW(35u, 6u),  SCENE_MOD_GEN_LANE_ROW(36u, 7u),
    SCENE_MOD_GEN_LANE_ROW(37u, 8u),  SCENE_MOD_GEN_LANE_ROW(38u, 9u),
    SCENE_MOD_GEN_LANE_ROW(39u, 10u), SCENE_MOD_GEN_LANE_ROW(40u, 11u),
    SCENE_MOD_GEN_LANE_ROW(41u, 12u), SCENE_MOD_GEN_LANE_ROW(42u, 13u),
    SCENE_MOD_GEN_LANE_ROW(43u, 14u), SCENE_MOD_GEN_LANE_ROW(44u, 15u),
    SCENE_MOD_GEN_LANE_ROW(45u, 16u), SCENE_MOD_GEN_LANE_ROW(46u, 17u),
    SCENE_MOD_GEN_LANE_ROW(47u, 18u), SCENE_MOD_GEN_LANE_ROW(48u, 19u),
    SCENE_MOD_GEN_LANE_ROW(49u, 20u), SCENE_MOD_GEN_LANE_ROW(50u, 21u),
    SCENE_MOD_GEN_LANE_ROW(51u, 22u), SCENE_MOD_GEN_LANE_ROW(52u, 23u),
    SCENE_MOD_GEN_LANE_ROW(53u, 24u), SCENE_MOD_GEN_LANE_ROW(54u, 25u),
    SCENE_MOD_GEN_LANE_ROW(55u, 26u), SCENE_MOD_GEN_LANE_ROW(56u, 27u),
    SCENE_MOD_GEN_LANE_ROW(57u, 28u), SCENE_MOD_GEN_LANE_ROW(58u, 29u),
    SCENE_MOD_GEN_LANE_ROW(59u, 30u), SCENE_MOD_GEN_LANE_ROW(60u, 31u),
    SCENE_MOD_GEN_LANE_ROW(61u, 32u), SCENE_MOD_GEN_LANE_ROW(62u, 33u),
    SCENE_MOD_GEN_LANE_ROW(63u, 34u),
};
```

(4) After the `<= 64u` assert (`:167–168`) add:

```c
/* S106 P7: layout B fills the block exactly; a 65th row has no ID. */
_Static_assert(SCENE_MOD_TARGET_COUNT == 64u,
               "layout B: 29 surviving rows + 35 generator lanes = 64");
```

(5) After `sceneModTarget_idFromIndex()` (`:328`) add the two lane functions:

```c
uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *track, uint8_t *lane)
{
    uint8_t index;
    uint8_t k;

    /*
     * Decode a generator lane ID (S106 P7, layout B).
     *
     * Inputs: any target ID; optional outputs. Output: 1 and track 0..6 /
     * lane 0..4 for a lane ID (index 8..13 -> k 0..5, index 35..63 ->
     * k 6..34), else 0. Pure; any context (TIM3 restore, drain, menu).
     */
    if (!sceneModTarget_indexFromId(id, &index))
        return 0u;
    if (index >= 8u && index <= 13u)
        k = (uint8_t)(index - 8u);
    else if (index >= 35u && index <= 63u)
        k = (uint8_t)(index - 29u);
    else
        return 0u;
    if (track)
        *track = (uint8_t)(k / SCENE_MOD_GEN_LANES);
    if (lane)
        *lane = (uint8_t)(k % SCENE_MOD_GEN_LANES);
    return 1u;
}

uint16_t sceneModTarget_genLaneId(uint8_t track, uint8_t lane)
{
    uint8_t k;

    /* Encode (track, lane) as its lane ID (S106 P7, layout B). */
    if (track >= NUM_TRACKS || lane >= SCENE_MOD_GEN_LANES)
        return INSTRUMENT_PARAM_INVALID;
    k = (uint8_t)(track * SCENE_MOD_GEN_LANES + lane);
    return (uint16_t)(SCENE_MOD_TARGET_BASE + ((k < 6u) ? (8u + k) : (29u + k)));
}
```

(6) `sceneModTarget_valid()` (`:226–240`): before the `return`, add:

```c
    /*
     * S106 P7: a generator lane is offered only while the track's type has a
     * field on it. Until the engine exists (S106 P7 step 5) no lane is valid,
     * so the picker, held-step and MIDI paths offer none (C3).
     */
    if (descriptor && descriptor->kind == SCENE_MOD_TARGET_KIND_GEN_LANE)
        return 0u;
```

(E-13 replaces this test with `gen_laneInUse()`.)

(7) `sceneModTarget_formatShort()` (`:384–401`) and `sceneModTarget_formatFull()` (`:404–425`):
after the `!descriptor` test of each add the lane branch:

```c
    /* S106 P7 (SD1): a lane row has no strings; build "1g1".."7g5". */
    if (descriptor->kind == SCENE_MOD_TARGET_KIND_GEN_LANE) {
        uint8_t track;
        uint8_t lane;

        (void)sceneModTarget_genLaneOf(id, &track, &lane);
        out[0] = (char)('1' + track);
        out[1] = 'g';
        out[2] = (char)('1' + lane);
        return;
    }
```

and, in `formatFull`:

```c
    /* S106 P7 (SD1): "Track" / "1 Gen 1" built from the index rule. */
    if (descriptor->kind == SCENE_MOD_TARGET_KIND_GEN_LANE) {
        uint8_t track;
        uint8_t lane;

        (void)sceneModTarget_genLaneOf(id, &track, &lane);
        sceneModTarget_copyPadded(out_category, "Track", 8u);
        sceneModTarget_copyPadded(out_long, "1 Gen 1", 8u);
        out_long[0] = (char)('1' + track);
        out_long[6] = (char)('1' + lane);
        return;
    }
```

### T-3 — `Core/Menu/menu.c:15353–15376` — **Modify** (the target view reads through the formatter)

Replace the block from `                const scene_mod_target_descriptor_t *scene_descriptor =` to
the closing `                }` of its `else` (the "Invalid" arm stays) with:

```c
                /*
                 * S106 P7 (SD1): Scene target labels come from the formatter,
                 * because generator lane rows carry no strings. Category, a
                 * space, then the long name, trimmed of the formatter's
                 * padding, in 14 columns as before.
                 */
                if (sceneModTarget_descriptor(target)) {
                    char cat8[8];
                    char lng8[8];
                    uint8_t i = 0u;
                    uint8_t j;
                    uint8_t n;

                    sceneModTarget_formatFull(target, cat8, lng8);
                    for (n = 8u; n > 0u && cat8[n - 1u] == ' '; n--)
                        ;
                    for (j = 0u; j < n; j++)
                        editDisplayBuffer[1][2u + i++] = cat8[j];
                    editDisplayBuffer[1][2u + i++] = ' ';
                    for (n = 8u; n > 0u && lng8[n - 1u] == ' '; n--)
                        ;
                    for (j = 0u; j < n && i < 14u; j++)
                        editDisplayBuffer[1][2u + i++] = lng8[j];
                } else {
```

### T-4 — `Core/Sequencer/sequencer.c:1710–1726` — **Modify** (`seq_clearSceneAutomationDirtyFor()`)

Remove the line `            case SCENE_MOD_TARGET_KIND_AUDIO_OUT:` and, in the timing group,
replace `            case SCENE_MOD_TARGET_KIND_TRACK_SHUFFLE:` with
`            case SCENE_MOD_TARGET_KIND_GEN_LANE:` and add to the function's comment block after
"a track timing target of a changed track;": ` *  - S106 P7: a generator lane of a changed track
(voice_slot is the track);`.

### T-5 — `sequencer.c:1855–1857`, `:1887–1894` — **Modify** (`seq_restoreAllSceneAutomation()`)

Remove `    preset_clearAllAudioOutStepOverrides(scene_index);` and its two comment lines' mention of
"Audio routing is restored through its DSP owner" (the comment reads: "Clear the FX send overlay
before retained values are reapplied below; it is consumed by the mixer and ramps back after this
clear."). Remove the `case SCENE_MOD_TARGET_KIND_AUDIO_OUT:` arm with its call, and the
`            case SCENE_MOD_TARGET_KIND_TRACK_SHUFFLE:` label. (Q-9 adds the lane clear.)

### T-6 — `sequencer.c:4568–4616` — **Modify** (`seq_applySceneAutomation()`, tab body)

Remove the `	case SCENE_MOD_TARGET_KIND_AUDIO_OUT:` arm (four lines). The timing arm becomes:

```c
	case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
	case SCENE_MOD_TARGET_KIND_TRACK_SCALE: {
		/*
		 * Per-track timing step automation (S078 §5.5; S106 P7: length and
		 * scale only - shuffle left the automatable set, D1).
		 *
		 * What: routes the 7-bit Pattern value to a runtime-only overlay for
		 * the target track's length or scale. Why: the overlay is consumed by
		 * the effective track getters, so step automation changes playback
		 * without overwriting the retained Pattern Normal values or raising a
		 * Pattern dirty bit. Inputs: descriptor->voice_slot carries the track.
		 * Outputs: presetMorph overlay and the effective cache. Affiliates:
		 * presetMorph_setTrackParamStepOverride(),
		 * seq_restoreAllSceneAutomation() (the transport clear).
		 */
		const presetMorph_trackParam_t param =
			(descriptor->kind == SCENE_MOD_TARGET_KIND_TRACK_LENGTH)
			? PRESETMORPH_TRACK_LENGTH : PRESETMORPH_TRACK_SCALE;

		if (descriptor->voice_slot >= NUM_TRACKS)
			return 0u;
		presetMorph_setTrackParamStepOverride(descriptor->voice_slot,
		                                      param, value);
		/* S078 §5.10: write the effective cache for the next DDA tick. */
		if (param == PRESETMORPH_TRACK_LENGTH)
			seq_effectiveTrackLength[descriptor->voice_slot] = value;
		else
			seq_effectiveTrackScale[descriptor->voice_slot] = value;
		break; }
```

### T-7 — `Core/Menu/menu.c:5299–5330` — **Modify** (`menu_sceneSettingAutomationTarget()`)

Remove the `    case MENU_SCENE_SETTING_AUDIO_OUT:` arm (three lines). Replace the comment's first two
sentences with: "Inputs: resolved Menu cell and its zero-based voice slot. Output: canonical Scene
target ID for fx_send or Voice Morph. S106 P7 (D1): audio out has no target any more - its former
IDs 392..397 are generator lanes, so this arm must not exist; fader_setting, audio_out and
malformed cells return INSTRUMENT_PARAM_INVALID."

### T-8 — `menu.c:5810–5832` — **Modify** (the R12 clear on a Scene-setting commit)

```c
        if (cell->scene_setting == MENU_SCENE_SETTING_FX_SEND_AMOUNT) {
            preset_clearFxSendStepOverride(cell->slot);
        } else {
            return changed;
        }
```

replaces the `AUDIO_OUT` / `FX_SEND` if-chain; the comment block's "audio-out and" and
`preset_clearAudioOutStepOverride` affiliate are removed, and it gains: "S106 P7 (D1): audio out
has no step override any more."

### T-9 — `Core/Bank/Scene/Preset/presetManager.c`, `presetManager.h` — **Remove** (SD2, RAM −12 B)

- `presetManager.c:336–344`: the `audio_out_step_override[INSTRUMENT_SLOT_COUNT]` struct and the
  lines of its comment that describe it;
- `:1244–1260` `preset_applyVoiceAudioOutRuntime()`; `:1262–1278`
  `preset_setAudioOutStepOverride()`; `:1280–1297` `preset_clearAllAudioOutStepOverrides()`;
  `:1299–1313` `preset_getEffectiveAudioOut()`; `:1315–1338` (comment and)
  `preset_clearAudioOutStepOverride()`;
- the calls at `:939` (`preset_init()`), `:1677` (Scene-switch apply) and the two lines at
  `:1449–1450` (`preset_clearSlotStepOverrides()`; its comment's affiliate line too);
- `presetManager.h:497–503` (the runtime-route prototype and comment), `:517–522` (three
  prototypes and the effective getter). The shared comment block at `:504–516` keeps only the
  FX-send sentences.

Add at the top of the remaining FX-send overlay comment (`presetManager.c:346`):

```c
/*
 * S106 P7 (D1, SD2): the audio-out step overlay is gone with audio out's
 * Scene targets; the route is always the retained Scene value
 * (preset_applyKitAudioRouting()). RAM -12 B.
 */
```

### T-10 — `menu.c:5481–5482` — **Modify** (the `ou` display)

`            return preset_getEffectiveAudioOut(scene_index, cell->slot);` →

```c
            /* S106 P7 (D1): no step overlay; the retained route. */
            return scene_getVoiceAudioOut(scene_index, cell->slot);
```

### T-11 — `menu.c` — **Modify / Remove** (the audio-out underline)

- `:1684` remove `#define VA_SEARCH_SCENE_AUDIO_OUT_BIT   0x02u`, and add a comment line in its
  place: `/* 0x02 was the audio-out bit (S106 P7, D1: no longer automatable). */`;
- `:2522–2523` remove the `MENU_SCENE_SETTING_AUDIO_OUT` arm of `va_sceneSearchBitForCell()`;
- `:2706–2708` remove the `AUDIO_OUT` arm of `va_searchRecordTarget()`;
- `:3056–3059` remove the `AUDIO_OUT` arm of `menu_automationTargetCleared()`.

### T-12 — `menu.c` — **Modify** (the shuffle sites)

- `:2570–2571` (`va_seqTrackSearchBit()`): remove the `TRACK_SHUFFLE` arm; its comment "len/
  scl/shf" becomes "len/scl" and gains "S106 P7: shf is not automatable (D1)".
- `:4350–4376` (`menu_seqCellToTrackTarget()`): remove `    case 2u: base = … /* shuffle */`
  and, in the kind test, the `cell_position == 2u` clause. Comment: "S106 P7 (D1): cell 2 `shf`
  has no target; its former IDs are generator lanes."
- `:6113–6122`, `:6131–6135` (`menu_commitTargetEdit()`): remove the `AUDIO_OUT` arm, and the
  `TRACK_SHUFFLE` label in the timing group.
- `:6017–6029` (`menu_commitTrackTimingTarget()`): the switch becomes

```c
    if (d->kind == SCENE_MOD_TARGET_KIND_TRACK_LENGTH) {
        pat_setTrackLength(scene, track, value);
        menu_clearTrackTimingOverrideFor(track, 0u, PRESETMORPH_TRACK_LENGTH);
    } else {
        /* S106 P7 (D1): length and scale only; shuffle has no target. */
        pat_setTrackScale(scene, track, value);
        menu_clearTrackTimingOverrideFor(track, 1u, PRESETMORPH_TRACK_SCALE);
    }
```

- `:14988–14990` (the step-editor value of a Scene target): remove the `AUDIO_OUT` arm.

### T-13 — the other modules — **Modify** (D1 cases)

- `Core/MIDI/MidiControl.c:129` remove `		case SCENE_MOD_TARGET_KIND_AUDIO_OUT:`; `:136` remove the
  `TRACK_SHUFFLE` label; `:243–244` remove the `AUDIO_OUT` return; `:258` (the timing group in
  `midiControl_targetValue7()`): remove the `TRACK_SHUFFLE` label, and its inner
  `default: return r->track_shuffle[slot];` becomes `default: return r->track_scale[slot];`
  with the `TRACK_SCALE` case removed (two values remain: length, else scale).
- `Core/Sequencer/LiveRecord.c:750–751` remove the `AUDIO_OUT` return; `:762–769` the timing arm
  becomes `case SCENE_MOD_TARGET_KIND_TRACK_SCALE: { … return r->track_scale[slot]; }`.
- `Core/Menu/CopyClear/copyOps.c:459–462`: `desc->kind == SCENE_MOD_TARGET_KIND_AUDIO_OUT ||`
  is removed from the per-voice retarget test.
- `Core/DSP/Instruments/InstrumentManager.c:2405`: remove the `AUDIO_OUT` label.

Each removal carries the one-line comment `/* S106 P7 (D1): audio out / shuffle are no longer
Scene targets. */` at the first site in each file.

**After T-13:** `grep -rn "KIND_AUDIO_OUT\|KIND_TRACK_SHUFFLE\|AudioOutStepOverride\|VA_SEARCH_SCENE_AUDIO_OUT_BIT" Core`
is empty.

### T-14 — host test HP3 (§9)

---

## 5. Step P7-4 — the generator Scene data, AutoSave v4, `sceneset`, RE5 (W4, W5)

### S-1 — `Core/Bank/Scene/SceneData.h:176`, `:298` — **Add** (the block type and field)

Before `typedef struct {` of `scene_settings_t` (`:176`):

```c
/*
 * Generator settings of one Scene (S106 P7; S106 P6 §6.1).
 *
 * What: per track, the generator type (bits 0..6; 0 = off, the registry order
 * is the storage schema) with `ato` in bit 7, five 7-bit Normal lanes and
 * their five Morph endpoints. The three arrays are one contiguous 77-byte
 * block, so one setter (scene_setGenByte()) and one AutoSave range cover all
 * of them by byte offset. Why: every generator type uses the same lanes; a
 * type's fields are bit ranges inside them (GeneratorEngine.h field table),
 * so a later type needs no new Scene bytes. Defaults: all zero (off, ato off,
 * lanes 0). Persistence: AutoSave Scene cells 76..152 (v4); sceneset keys
 * gen_type, gen_lane, gen_lane_morph. RAM: 77 B x 17 Scenes. Writers:
 * scene_setGenByte() (menu, AutoSave apply, copy/clear) and the whole-Scene
 * commits (Scene Load, the boot reader, the Scene 17 build). Readers:
 * GeneratorEngine (scene_getGenSettings()). Affiliates:
 * PRESET_TRACK_SETTINGS_FIELDS/ROWS (presetManager.c).
 */
#define SCENE_GEN_LANES           5u
#define SCENE_GEN_OFFSET_TYPE     0u
#define SCENE_GEN_OFFSET_LANE     (NUM_TRACKS)
#define SCENE_GEN_OFFSET_MORPH    (NUM_TRACKS + NUM_TRACKS * SCENE_GEN_LANES)
#define SCENE_GEN_BYTES           (NUM_TRACKS * (1u + 2u * SCENE_GEN_LANES))
typedef struct {
    uint8_t type[NUM_TRACKS];
    uint8_t lane[NUM_TRACKS][SCENE_GEN_LANES];
    uint8_t lane_morph[NUM_TRACKS][SCENE_GEN_LANES];
} scene_gen_settings_t;
```

In `scene_settings_t`, after `    uint8_t chain_next[SCENE_CHAIN_SLOT_COUNT];` (`:288`):

```c
    /* S106 P7: generator type/ato and lanes (scene_gen_settings_t above). */
    scene_gen_settings_t gen;
```

After the struct:

```c
_Static_assert(sizeof(scene_gen_settings_t) == SCENE_GEN_BYTES &&
               SCENE_GEN_BYTES == 77u,
               "the generator block is 77 contiguous bytes (S106 P7)");
```

Prototypes near the other Scene setters:

```c
/*
 * Store one byte of a Scene's generator block (S106 P7).
 * Inputs: Scene, byte offset 0..76 (SCENE_GEN_OFFSET_*), value (lanes are
 * masked to 7 bits; the type byte keeps bit 7 = ato). Output: a changed byte
 * marks AutoSave cell AUTOSAVE_SCENE_PARAM_GEN_BASE + offset and the Scene's
 * card-clean bit (scene_storeParameterByte()), then tells GeneratorEngine.
 */
void scene_setGenByte(uint8_t scene_index, uint8_t offset, uint8_t value);
/* The Scene's generator block, read-only, or NULL (S106 P7). */
const scene_gen_settings_t *scene_getGenSettings(uint8_t scene_index);
/*
 * A Scene's settings were replaced as a whole (S106 P7, RE5).
 * Called after every direct whole-Scene write (Scene/Bank Load, the boot
 * reader, the Scene 17 build); setter writes notify per byte instead.
 */
void scene_settingsReplaced(uint8_t scene_index);
```

### S-2 — `Core/Bank/Scene/Preset/presetManager.c:3556–3575`, `:3674–3677`, `:4066–4069` — **Modify**

```c
#define PRESET_TRACK_SETTINGS_FIELDS(X) \
    X(midi_channel) X(midi_note) \
    X(track_morph_length) X(track_morph_scale) X(track_morph_shuffle) \
    X(gen.type)
/* S106 P7: per-track rows of the generator block (5 lanes each). */
#define PRESET_TRACK_SETTINGS_ROWS(X) X(gen.lane) X(gen.lane_morph)
```

The comment above the lists gains: " * S106 P7: the generator type/ato byte and the two lane rows are
per-track Scene settings: a track whose generator differs is not identical (S098 P1), and the
track copy carries them."
The assert: `_Static_assert(sizeof(scene_settings_t) == 152u, … then update 152");`.
In `preset_trackMatches()` after the `PM_MATCH_TRACK_SETTING` expansion:

```c
#define PM_MATCH_TRACK_ROW(f) \
    if (memcmp(sa->settings.f[track], sb->settings.f[track], \
               sizeof(sa->settings.f[track])) != 0) return 0u;
    PRESET_TRACK_SETTINGS_ROWS(PM_MATCH_TRACK_ROW)
#undef PM_MATCH_TRACK_ROW
```

and in the background track copy after `PM_COPY_TRACK_SETTING`:

```c
#define PM_COPY_TRACK_ROW(f) \
    memcpy(dst_scene->settings.f[track], src_scene_data->settings.f[track], \
           sizeof(dst_scene->settings.f[track]));
    PRESET_TRACK_SETTINGS_ROWS(PM_COPY_TRACK_ROW)
#undef PM_COPY_TRACK_ROW
```

### S-3 — `Core/Bank/Scene/SceneData.c` — **Add** (the setter, getter and RE5 hook)

After `scene_setTrackMidiChannel()` (`:288–309`):

```c
void scene_setGenByte(uint8_t scene_index, uint8_t offset, uint8_t value)
{
    scene_t *scene = scene_get(scene_index);

    /*
     * Store one generator byte (S106 P7; contract in SceneData.h).
     *
     * What: offset < NUM_TRACKS is a type byte (bit 7 = ato, kept); every
     * other offset is a lane or a Morph-endpoint lane, masked to 7 bits.
     * Unknown type ids are stored as given and read as `off` by the engine
     * (gen_typeDesc()), so a file from a later firmware loads safely. Why:
     * one setter for the contiguous block (S106 P7 plan W4) - the AutoSave
     * cell is the offset plus the block base, in the same order as the
     * getter and the apply. Inputs: Scene, offset 0..76, value. Output: the
     * byte, its AutoSave cell, the card-clean bit; the engine is told
     * (S106 P7 step 5). Context: foreground.
     */
    if (!scene || offset >= SCENE_GEN_BYTES)
        return;
    if (offset >= SCENE_GEN_OFFSET_LANE)
        value = (uint8_t)(value & 0x7Fu);
    scene_storeParameterByte(
        scene_index, &((uint8_t *)&scene->settings.gen)[offset],
        (uint8_t)(AUTOSAVE_SCENE_PARAM_GEN_BASE + offset), value);
}

const scene_gen_settings_t *scene_getGenSettings(uint8_t scene_index)
{
    const scene_t *scene = scene_getConst(scene_index);

    /* The generator block, read-only (S106 P7); NULL for a bad index. */
    return scene ? &scene->settings.gen : 0;
}

void scene_settingsReplaced(uint8_t scene_index)
{
    /*
     * RE5 (S106 P7 plan W5): one notice for every direct whole-Scene write.
     * Owners register by a call here; the generator engine is the first
     * (S106 P7 step 5). Setter writes notify their owners per byte instead.
     */
    (void)scene_index;
}
```

### S-4 — `SceneData.c:1217–1256` — **Modify** (`scene_commitSettings()` carries the block)

After the chain loop (before `    return (uint8_t)(memcmp(…`):

```c
    /*
     * S106 P7: copy/clear carry the generator block, byte by byte through
     * its setter (AutoSave cells, card-clean, engine notice). Fan-out is the
     * caller's: copy/clear pass one Scene at a time.
     */
    for (i = 0u; i < SCENE_GEN_BYTES; i++)
        scene_setGenByte(scene_index, i, ((const uint8_t *)&image.gen)[i]);
```

### S-5 — `Core/Bank/Scene/Autosave.h` — **Modify** (v4 geometry)

- `:48` `#define AUTOSAVE_HEADER_FORMAT_VERSION        4u`; its comment gains: "Version 4 (S106
  P7): the Scene parameter allocation grows 118 -> 182 cells (live 76 -> 153, the generator block
  at 76..152) and the Effect region moves 128 -> 192 and shrinks 512 -> 448 (437 parameter
  cells; 419 live). Records and masks keep their size. A v3 record is rejected and a fresh
  baseline is created (no migration)."
- `:64` `#define AUTOSAVE_EFFECT_SECTION_BYTES       448u`
- `:180` comment: "parameters occupy bytes 10..191, of which indices 0..152 exist (… 76..152 =
  the S106 P7 generator block). The Effect region (192..639) holds a 3-byte type token, an 8-byte
  name, and 419 live parameter bytes from Effect-relative offset 11."
- `:190` `#define AUTOSAVE_SCENE_PARAMETER_ALLOC_BYTES  182u`
- `:191` `#define AUTOSAVE_SCENE_PARAMETER_LIVE_BYTES   153u  /* S106 P7: + generator block 76..152 */`
- `:192` `#define AUTOSAVE_EFFECT_OFFSET                192u`
- `:197` `#define AUTOSAVE_EFFECT_PARAMETER_ALLOC_BYTES  437u`
- `:276–277`:

```c
    AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE = 74,
    /*
     * S106 P7: the generator block (scene_gen_settings_t), 77 cells in its
     * byte order: type/ato 76..82, lanes 83..117, Morph lanes 118..152.
     * Owner: scene_setGenByte().
     */
    AUTOSAVE_SCENE_PARAM_GEN_BASE = 76,
    AUTOSAVE_SCENE_PARAM_COUNT = 153
```

### S-6 — `Core/Bank/Scene/Autosave.c` — **Modify** (asserts, getter, apply)

- `:120–123`: the chain-next assert becomes
  `AUTOSAVE_SCENE_PARAM_GEN_BASE - AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE == SCENE_CHAIN_SLOT_COUNT`
  and after it:

```c
/* S106 P7: the generator block closes the live cells. */
_Static_assert(AUTOSAVE_SCENE_PARAM_COUNT - AUTOSAVE_SCENE_PARAM_GEN_BASE ==
                   SCENE_GEN_BYTES,
               "Scene generator group must cover the 77-byte block");
```

- `:1083–1087` (`autosave_getSceneParameter()`): the final `} else {` (chain next) becomes
  `} else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_BASE) {` and after its block:

```c
    } else {
        /* Indices 76..152 are the S106 P7 generator block, in byte order. */
        *value = ((const uint8_t *)&scene->settings.gen)[
            parameter_index - AUTOSAVE_SCENE_PARAM_GEN_BASE];
    }
```

- `:1632–1638` (`autosave_applyScenePayload()`): the same split; the new final arm:

```c
        } else {
            /* Indices 76..152 restore the S106 P7 generator block. */
            scene_setGenByte(scene_index,
                             (uint8_t)(parameter_index -
                                       AUTOSAVE_SCENE_PARAM_GEN_BASE),
                             value);
        }
```

  and the function's comment gains "S106 P7: and the 77-byte generator block (76..152)."

### S-7 — `Core/Hardware/SD/storageTypes.c:775–781` — **Add** (the parser keys)

After the `chain_next` branch:

```c
    } else if (storage_streq(key, "gen_type")) {
        /*
         * S106 P7: generator type (bits 0..6) and ato (bit 7) per track.
         * Unknown ids load as given and play as off (gen_typeDesc()).
         * A missing key keeps the stage default 0 (off). Writer line 20.
         */
        if (!target_settings)
            return STORAGE_STATUS_BAD_VALUE;
        return storage_parseCsvU8(value, target_settings->gen.type,
                                  NUM_TRACKS, 0xFFu);
    } else if (storage_streq(key, "gen_lane")) {
        /* S106 P7: 35 lane bytes, track-major (t0 l0..l4, t1 ...). Line 21. */
        if (!target_settings)
            return STORAGE_STATUS_BAD_VALUE;
        return storage_parseCsvU8(value, &target_settings->gen.lane[0][0],
                                  NUM_TRACKS * SCENE_GEN_LANES, 127u);
    } else if (storage_streq(key, "gen_lane_morph")) {
        /* S106 P7: the 35 Morph-endpoint lanes, same order. Line 22. */
        if (!target_settings)
            return STORAGE_STATUS_BAD_VALUE;
        return storage_parseCsvU8(value, &target_settings->gen.lane_morph[0][0],
                                  NUM_TRACKS * SCENE_GEN_LANES, 127u);
```

**Verify at implementation:** `storage_parseCsvU8()`'s count parameter type holds 35 (it is
`uint8_t` at the existing call sites).

### S-8 — `Core/Hardware/SD/filesystem.c:19188–19191` — **Add** (the writer lines)

After `case 19u:` (chain_next):

```c
    case 20u:
        /*
         * S106 P7: the generator block, appended so no earlier line moves.
         * Parser keys: storageTypes.c gen_type / gen_lane / gen_lane_morph.
         */
        return filesystem_formatAssignmentCsvU8Line(
            dst, cap, "gen_type", scene->settings.gen.type, NUM_TRACKS);
    case 21u:
        return filesystem_formatAssignmentCsvU8Line(
            dst, cap, "gen_lane", &scene->settings.gen.lane[0][0],
            NUM_TRACKS * SCENE_GEN_LANES);
    case 22u:
        return filesystem_formatAssignmentCsvU8Line(
            dst, cap, "gen_lane_morph", &scene->settings.gen.lane_morph[0][0],
            NUM_TRACKS * SCENE_GEN_LANES);
```

Before `filesystem_nextScenesetLine()` (`:19077`):

```c
/*
 * S106 P7: the longest sceneset line is gen_lane_morph with 35 values of up
 * to 3 digits: key, '=', 35 x "127", 34 commas, '\n', NUL = 156 B.
 */
_Static_assert(sizeof("gen_lane_morph=") - 1u + 35u * 3u + 34u + 2u <=
                   FS_TEXT_LINE_MAX,
               "sceneset gen_lane_morph line must fit FS_TEXT_LINE_MAX");
```

### S-9 — `filesystem.c:1056` — **Modify** (the stage cache, RAM row K)

`#define FS_STAGE_CACHE_BYTES          2122u   /* S106 P7: scene_settings_t 75 -> 152 B */`.
**Verify at implementation:** the second assert (`:1199`, the workspace) holds at 2,122; if it
needs more, stop (R3, R4) and report the size.

### S-10 — the stage defaults — no change

`filesystem_initSceneStage()` (`:18478`) and `scene_settingsDefaults()` (`SceneData.c:1194`)
`memset` the settings to 0, which is `off`, `ato` off and lanes 0. A comment line is added to each
after its `memset`: `/* S106 P7: the generator block defaults to 0: off, ato off. */`

### S-11 — RE5 call sites — **Add**

- `filesystem.c:18550` after `        target->settings = fs_stage_workspace.scene_stage.settings;`:
  `        scene_settingsReplaced(scene_index);   /* S106 P7 RE5 */`
- `filesystem.c:32362` after `    scene->settings = fs_stage_workspace.scene_stage.settings;`:
  `    scene_settingsReplaced(scene_index);   /* S106 P7 RE5 (boot reader) */`
- `presetManager.c:4178` after `        *dst = *src;`:
  `        scene_settingsReplaced(SCENE_BACKGROUND_INDEX);   /* S106 P7 RE5 */`

### S-12 — host tests HP4, HP5 (§9)

---

## 6. Step P7-5 — the engine, the routed read, the switch hooks (W6)

The engine is type-agnostic. In firmware its registry holds only `off`, so every track stays
`off`, no build runs and TIM3 reads the Pattern exactly as before (C3; the inert-identity gate,
§10). The host build (`GEN_HOST_TEST`) supplies its own registry with `tst` (PQ5).

### E-1 — `Core/Bank/Scene/Pattern/GeneratorEngine.h` — **Replace file** (run 2's file is overwritten)

```c
/*
 * Core/Bank/Scene/Pattern/GeneratorEngine.h
 *
 *  Created on: S106 P7 (2026-11-30; replaces the S106 P1 run-2 draft)
 * -----------------------------------------------------------------------------
 *  Copyright 2026 Brendan Clarke
 * -----------------------------------------------------------------------------
 *  This file is part of the LXR02 Open-Source software.
 * -----------------------------------------------------------------------------
 *
 * GeneratorEngine - per-track pattern generators (S106 P7; S106 P6 §6).
 *
 * What: one generator per track and Scene (scene_gen_settings_t). A track
 * whose type is not `off` and does not pass through plays its trigger bits
 * and four specials from one device-wide store, rebuilt in the foreground
 * from the track's Pattern (its input). TIM3 only reads the store
 * (gen_readStep(), via sequencer.c seq_stepRead()).
 * Why: plan G1-G11 (S106 P1), with P6's five lanes and P7's reuse rules: a
 * type is data - a registry row, a field table and one build() - and every
 * shared mechanism (Scene bytes, lanes and their automation, Morph, menu
 * cells, the routed read, the hooks) is here or reused, not per type (S106 P7
 * plan C2).
 * Ownership: the store, the masks, the lane overlays. SceneData owns the
 * settings (scene_setGenByte() notifies here); PatternData owns the input.
 * Contexts: TIM3 reads gen_readStep() and the masks. gen_tracksSwitched(),
 * gen_patternChanged() are any-context (PRIMASK, byte stores). Everything
 * else is foreground.
 * Affiliates: sequencer.c (seq_stepRead(), the ato gate, the switch hooks),
 * SceneModTargets.c (GEN_LANE rows), SceneData.c, PatternData.c
 * (pat_markSceneDirty()), menu.c (the Generator page cells), LiveRecord.c
 * (V6, V8), timebase.c (gen_service()).
 */
#ifndef GENERATORENGINE_H_
#define GENERATORENGINE_H_

#include <stdint.h>
#include "PatternData.h"
#include "SceneData.h"

#define GEN_LANES            SCENE_GEN_LANES /* 5 automatable 7-bit lanes */
#define GEN_SPECIAL_SLOTS    4u              /* specials stored per step */
#define GEN_FIELDS_MAX       7u              /* field cells on the page */
#define GEN_TYPE_MASK        0x7Fu
#define GEN_ATO_BIT          0x80u
/*
 * Time budget of one switch-time build (S106 P6 AQ6 (c)): tracks beyond it
 * are built by gen_service(), one per pass. Placeholder until P8 measures
 * the arp's build on the worst Scene. Microseconds on TIM2.
 */
#define GEN_BUILD_BUDGET_US  300u

/* Stored type ids: the registry order is the storage schema. Append only. */
enum {
    GEN_TYPE_OFF = 0u,
    GEN_TYPE_COUNT          /* S106 P8 inserts GEN_TYPE_ARP before this */
};

/* Field flags (gen_field_desc_t.flags). */
#define GEN_FIELD_ORDERED   0x01u  /* Morph steps by index (else switches at 50 %) */
#define GEN_FIELD_OFF_ZERO  0x02u  /* value 0 is `off`: Morph to/from it switches */
#define GEN_FIELD_SIGNED    0x04u  /* shows value - 64 (64 = 0); 0 shows `off` with OFF_ZERO */

/*
 * One field: a page cell and a bit range of one lane (S106 P7, RE3).
 * No field spans two lanes (P6 D8). count 1..128 values 0..count-1;
 * names: count 3-char names, or NULL to show the number (SIGNED: v - 64).
 */
typedef struct {
    const char *name3;
    const char *long8;
    const char (*names)[4];
    uint8_t lane;
    uint8_t shift;
    uint8_t bits;
    uint8_t count;
    uint8_t def;
    uint8_t flags;
} gen_field_desc_t;

/* Type flags (gen_type_desc_t.flags; S106 P7 PQ9). */
#define GEN_F_PASS_WHEN_EMPTY 0x01u /* every OFF_ZERO field 0: play the Pattern (G22) */
#define GEN_F_WRAPS           0x02u /* the build depends on the effective length */
#define GEN_F_LEGATO_INPUT    0x04u /* live record writes s-l for overlapping notes (V6) */
#define GEN_F_SUSTAIN_ON      0x08u /* choosing the type sets sustain mode on (V9) */

/* What a build gets (S106 P7). trig is zeroed; spec rows hold the slot map. */
typedef struct {
    uint8_t track;
    uint8_t scene;
    uint8_t len;                              /* effective length 1..128 */
    const uint8_t *lane;                      /* the effective lanes [GEN_LANES] */
    uint32_t seed;                            /* gen_rand8() seed (AQ5 (a)) */
    uint8_t *trig;                            /* [PATTERN_TRACK_BYTES] */
    uint8_t (*spec)[GEN_SPECIAL_SLOTS];       /* [NUM_STEPS] */
} gen_build_ctx_t;

/* One generator type: data plus its only code, build() (S106 P7 C2). */
typedef struct {
    const char *short3;
    const char *full8;
    const gen_field_desc_t *fields;
    uint8_t field_count;
    uint8_t flags;
    uint8_t slot_map[GEN_SPECIAL_SLOTS];      /* PAT_SPECIAL_*_BIT per slot */
    void (*build)(const gen_build_ctx_t *ctx);
} gen_type_desc_t;

/* One input step as a build reads it (S106 P7, the shared scan). */
typedef struct {
    uint8_t note;       /* the note special, else PAT_DEFAULT_NOTE */
    uint8_t vel;
    uint8_t cond;
    uint8_t len;        /* the step's `len` (stored fill) */
    uint8_t rlt;        /* the roll/trigger value (SEQ_ROLL_*) */
} gen_input_t;

extern const gen_type_desc_t gen_typeOff;

/*
 * TIM3-visible masks (bit t = track t), written in the foreground under
 * PRIMASK: active = the played Scene's type is not off; ready = the store
 * row is valid for the played Scene (G10); pass = the built lanes fall
 * through to the Pattern (G22); atoOff = active and ato off (G3).
 */
extern volatile uint8_t gen_activeMask;
extern volatile uint8_t gen_readyMask;
extern volatile uint8_t gen_passMask;
extern volatile uint8_t gen_atoOffMask;

/* Registry and fields (any foreground context). */
uint8_t gen_typeCount(void);
const gen_type_desc_t *gen_typeDesc(uint8_t type);
const gen_type_desc_t *gen_trackType(uint8_t scene, uint8_t track);
const gen_field_desc_t *gen_fieldDesc(uint8_t scene, uint8_t track,
                                      uint8_t field);
uint8_t gen_fieldGet(const gen_field_desc_t *f, const uint8_t lane[GEN_LANES]);
void gen_fieldSet(const gen_field_desc_t *f, uint8_t value,
                  uint8_t lane[GEN_LANES]);
uint8_t gen_fieldMergeLane(const gen_field_desc_t *f, uint8_t laneByte,
                           uint8_t value);
void gen_fieldText3(const gen_field_desc_t *f, uint8_t value, char out[3]);
uint8_t gen_fieldsOfTarget(uint8_t scene, uint8_t track, uint16_t target);
uint8_t gen_laneInUse(uint8_t track, uint8_t lane);
uint8_t gen_trackRoutes(uint8_t track);
uint8_t gen_typeFlags(uint8_t scene, uint8_t track);

/* Shared build helpers (foreground). */
uint8_t gen_readInput(uint8_t track, uint8_t scene, uint8_t step,
                      gen_input_t *in);
void gen_relMask(uint8_t track, uint8_t scene, uint8_t len,
                 uint8_t mask[PATTERN_TRACK_BYTES]);
uint8_t gen_rand8(uint32_t seed, uint8_t k);

/* Notifications and service. */
void gen_tracksSwitched(uint8_t trackMask);            /* any context */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track);
void gen_sceneReplaced(uint8_t scene_index);
void gen_patternChanged(uint8_t scene_index);          /* any context */
void gen_service(void);
void gen_buildNow(uint8_t trackMask);

/* Step-automation lane overlays (the drain, the restore, R12). */
void gen_setStepOverride(uint8_t track, uint8_t lane, uint8_t value);
void gen_clearStepOverride(uint8_t track, uint8_t lane);
void gen_clearAllStepOverrides(void);
void gen_effectiveLanes(uint8_t track, uint8_t scene, uint8_t out[GEN_LANES]);

/* Readers: gen_readStep() TIM3 and foreground; the rest foreground. */
uint8_t gen_readStep(uint8_t track, uint8_t step, pat_step_specials_t *sp);
uint8_t gen_outputBit(uint8_t track, uint8_t step);
uint8_t gen_takeUiChanged(void);

#endif /* GENERATORENGINE_H_ */
```

### E-2 — `Core/Bank/Scene/Pattern/GeneratorEngine.c` — **Replace file**

```c
/*
 * Core/Bank/Scene/Pattern/GeneratorEngine.c - per-track generators.
 * Contract: GeneratorEngine.h (S106 P7).
 */
#ifndef GEN_HOST_TEST
#include "stm32f4xx.h"
#endif
#include "GeneratorEngine.h"
#include "PatternData.h"
#include "SceneData.h"
#include "SceneModTargets.h"
#include "sequencer.h"
#include "presetMorphEngine.h"
#include "timebase.h"
#include "config.h"
#include <string.h>

_Static_assert(GEN_LANES == SCENE_MOD_GEN_LANES,
               "Scene lanes and target lanes must agree (S106 P7)");

/*
 * The store (S106 P7; S106 P1 §3.2; RAM row S, 3,696 B SRAM1).
 *
 * What: gen_trig[t] holds track t's 128 generated trigger bits (bit s & 7
 * of byte s >> 3); gen_spec[t][s] the four special bytes of step s in the
 * built type's slot order. Specials outside the slot map read as the
 * pat_readStepSpecials() defaults. Why: one store for the device (G8); a
 * switch rebuilds the rows of the tracks that changed. Tearing: a build
 * writes the specials first and the trigger bytes after, so TIM3 reads at
 * most one torn step (G11). Writer: gen_rebuildTrack(). Readers:
 * gen_readStep() (TIM3), gen_outputBit().
 */
static uint8_t gen_trig[NUM_TRACKS][PATTERN_TRACK_BYTES];
static uint8_t gen_spec[NUM_TRACKS][NUM_STEPS][GEN_SPECIAL_SLOTS];

volatile uint8_t gen_activeMask;
volatile uint8_t gen_readyMask;
volatile uint8_t gen_passMask;
volatile uint8_t gen_atoOffMask;

/*
 * Foreground state (S106 P7; RAM row R, about 140 B).
 *
 * gen_requestMask: tracks owed a rebuild; starts at 0x7F so the first
 * service passes build the boot Scene (no init function, SD12).
 * gen_builtType/Lane/Len: what each row was built from (the change test).
 * gen_stepOverride/gen_overrideMask: lane overlays, bit t * 5 + lane.
 * gen_patSceneDirty: Scenes whose Pattern changed (bit s, 0..16).
 * gen_uiChanged: tracks rebuilt since the menu last took the mask.
 * gen_checkCursor: the round-robin track of the effective-lane test.
 */
static volatile uint8_t gen_requestMask = 0x7Fu;
static uint8_t gen_builtType[NUM_TRACKS];
static uint8_t gen_builtLane[NUM_TRACKS][GEN_LANES];
static uint8_t gen_builtLen[NUM_TRACKS];
static uint8_t gen_stepOverride[NUM_TRACKS][GEN_LANES];
static uint64_t gen_overrideMask;
static volatile uint32_t gen_patSceneDirty;
static volatile uint8_t gen_uiChanged;
static uint8_t gen_checkCursor;
/* A transport clear of the lane overlays is owed (set in any context). */
static volatile uint8_t gen_overrideClearPending;

/* `off`: no fields, no build (S106 P7). */
const gen_type_desc_t gen_typeOff = {
    "off", "Off     ", 0, 0u, 0u, { 0u, 0u, 0u, 0u }, 0
};

/*
 * The registry (S106 P7). Index = stored type id; append only. Firmware
 * registers `off` alone until S106 P8. A host build (GEN_HOST_TEST)
 * supplies gen_hostRegistry[] with the test type `tst` (PQ5), so every path
 * is exercised with no firmware type.
 */
#ifndef GEN_HOST_TEST
static const gen_type_desc_t *const gen_registry[GEN_TYPE_COUNT] = {
    &gen_typeOff,
};
#define GEN_REGISTRY_COUNT ((uint8_t)GEN_TYPE_COUNT)
#else
extern const gen_type_desc_t *const gen_hostRegistry[];
extern const uint8_t gen_hostRegistryCount;
#define gen_registry gen_hostRegistry
#define GEN_REGISTRY_COUNT gen_hostRegistryCount
#endif

static uint8_t gen_slotOf(uint8_t track)
{
    return (uint8_t)((track >= 6u) ? 5u : track);
}

uint8_t gen_typeCount(void)
{
    return GEN_REGISTRY_COUNT;
}

const gen_type_desc_t *gen_typeDesc(uint8_t type)
{
    /* An unknown or unregistered id plays as off (a later file, SD). */
    type = (uint8_t)(type & GEN_TYPE_MASK);
    if (type >= GEN_REGISTRY_COUNT || !gen_registry[type])
        return &gen_typeOff;
    return gen_registry[type];
}

/* The type of (scene, track); off for bad coordinates (S106 P7). */
const gen_type_desc_t *gen_trackType(uint8_t scene, uint8_t track)
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);

    if (!g || track >= NUM_TRACKS)
        return &gen_typeOff;
    return gen_typeDesc(g->type[track]);
}

/* Field `field` of the track's type, or NULL beyond its count (S106 P7). */
const gen_field_desc_t *gen_fieldDesc(uint8_t scene, uint8_t track,
                                      uint8_t field)
{
    const gen_type_desc_t *d = gen_trackType(scene, track);

    return (field < d->field_count) ? &d->fields[field] : 0;
}

/*
 * Read, write or merge one field in its lane (S106 P7, RE3).
 *
 * What: gen_fieldGet() returns the field's value (clamped to count - 1);
 * gen_fieldSet() writes `value` (clamped) into its bits only;
 * gen_fieldMergeLane() returns one lane byte with the field replaced - the
 * held-step write (L10): each held step keeps its own other fields.
 * Why: the menu shows fields, automation writes lanes; one packing rule.
 */
uint8_t gen_fieldGet(const gen_field_desc_t *f, const uint8_t lane[GEN_LANES])
{
    uint8_t v;

    if (!f || f->lane >= GEN_LANES)
        return 0u;
    v = (uint8_t)((lane[f->lane] >> f->shift) & ((1u << f->bits) - 1u));
    return (v >= f->count) ? (uint8_t)(f->count - 1u) : v;
}

uint8_t gen_fieldMergeLane(const gen_field_desc_t *f, uint8_t laneByte,
                           uint8_t value)
{
    uint8_t m;

    if (!f || f->count == 0u)
        return laneByte;
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    m = (uint8_t)(((1u << f->bits) - 1u) << f->shift);
    return (uint8_t)(((laneByte & (uint8_t)~m) |
                      (uint8_t)((value << f->shift) & m)) & 0x7Fu);
}

void gen_fieldSet(const gen_field_desc_t *f, uint8_t value,
                  uint8_t lane[GEN_LANES])
{
    if (f && f->lane < GEN_LANES)
        lane[f->lane] = gen_fieldMergeLane(f, lane[f->lane], value);
}

/* Three characters for one field value (S106 P7; the page's value text). */
void gen_fieldText3(const gen_field_desc_t *f, uint8_t value, char out[3])
{
    int16_t n;

    out[0] = out[1] = out[2] = ' ';
    if (!f)
        return;
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    if ((f->flags & GEN_FIELD_OFF_ZERO) && value == 0u) {
        out[0] = 'o'; out[1] = 'f'; out[2] = 'f';
        return;
    }
    if (f->names) {
        memcpy(out, f->names[value], 3);
        return;
    }
    n = (f->flags & GEN_FIELD_SIGNED) ? (int16_t)value - 64 : (int16_t)value;
    if (n < 0) {
        out[0] = '-';
        n = (int16_t)-n;
    } else if (f->flags & GEN_FIELD_SIGNED) {
        out[0] = '+';
    }
    if (n >= 10) {
        out[1] = (char)('0' + n / 10);
        out[2] = (char)('0' + n % 10);
    } else {
        out[2] = (char)('0' + n);
    }
}

/*
 * The fields of (scene, track)'s type that a lane target drives
 * (S106 P7; the underline, SD11). Output: bit f set for each field on the
 * target's lane when the target is a lane of `track`; else 0.
 */
uint8_t gen_fieldsOfTarget(uint8_t scene, uint8_t track, uint16_t target)
{
    const gen_type_desc_t *d = gen_trackType(scene, track);
    uint8_t t;
    uint8_t lane;
    uint8_t f;
    uint8_t mask = 0u;

    if (!sceneModTarget_genLaneOf(target, &t, &lane) || t != track)
        return 0u;
    for (f = 0u; f < d->field_count && f < 8u; f++)
        if (d->fields[f].lane == lane)
            mask = (uint8_t)(mask | (1u << f));
    return mask;
}

/* A lane is automatable while the played type has a field on it (W3). */
uint8_t gen_laneInUse(uint8_t track, uint8_t lane)
{
    const gen_type_desc_t *d;
    uint8_t f;

    if (track >= NUM_TRACKS)
        return 0u;
    d = gen_trackType(seq_getTrackPlayedScene(track), track);
    for (f = 0u; f < d->field_count; f++)
        if (d->fields[f].lane == lane)
            return 1u;
    return 0u;
}

/* The track plays the store now (active, not pass): V8 (S106 P7). */
uint8_t gen_trackRoutes(uint8_t track)
{
    return (uint8_t)(((gen_activeMask & (uint8_t)~gen_passMask) >> track) & 1u);
}

uint8_t gen_typeFlags(uint8_t scene, uint8_t track)
{
    return gen_trackType(scene, track)->flags;
}

/*
 * One input step (S106 P7, the shared scan; P6 §4.1).
 * Output: 1 when the step is active; *in holds its note (the note special,
 * else 63), velocity, condition, len and rlt. Pattern reads only (pat_*).
 */
uint8_t gen_readInput(uint8_t track, uint8_t scene, uint8_t step,
                      gen_input_t *in)
{
    const pat_step_specials_t sp = pat_readStepSpecials(scene, track, step);

    in->note = sp.note;
    in->vel = sp.velocity;
    in->cond = sp.condition;
    in->len = sp.fill;
    in->rlt = sp.roll;
    return pat_isStepActive(track, step, scene);
}

/*
 * The empty steps that hold `rel` (S106 P7; P5 V2). bit s & 7 of byte s >> 3
 * for s < len. The address entry's specials bit is tested first, as the
 * muted self-mute does (sequencer.c), so only steps with specials are read.
 */
void gen_relMask(uint8_t track, uint8_t scene, uint8_t len,
                 uint8_t mask[PATTERN_TRACK_BYTES])
{
    const pat_scene_region_t *r = pat_sceneRegion(scene);
    uint8_t s;

    memset(mask, 0, PATTERN_TRACK_BYTES);
    if (!r || track >= NUM_TRACKS)
        return;
    for (s = 0u; s < len; s++) {
        if ((r->address[track][s] & PAT_ADDR_SPECIALS_BIT) == 0u ||
            pat_isStepActive(track, s, scene))
            continue;
        if (pat_readStepSpecials(scene, track, s).roll == SEQ_ROLL_REL)
            mask[s >> 3] = (uint8_t)(mask[s >> 3] | (1u << (s & 7u)));
    }
}

/*
 * A repeatable random byte (S106 P7; P6 AQ5 (a)): the same seed and k give
 * the same value, so a rebuild repeats a random order and a commit writes
 * what plays. Seed: gen_rebuildTrack() (track, Scene, lanes).
 */
uint8_t gen_rand8(uint32_t seed, uint8_t k)
{
    uint32_t x = seed ^ ((uint32_t)k * 0x9E3779B9u);

    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return (uint8_t)x;
}

/*
 * Field-wise Morph of two lane images (S106 P7; S106 P6 §4.5).
 *
 * What: out starts as Normal; each field moves toward the endpoint by its
 * flags - ORDERED steps by value with rounding; OFF_ZERO with either side 0,
 * and every unordered field, switches at 50 %. Why: half-way between two
 * packed bytes is not half-way between their fields. A type supplies no
 * Morph code (C2).
 */
static void gen_morphLanes(const gen_type_desc_t *d, const uint8_t n[GEN_LANES],
                           const uint8_t m[GEN_LANES], uint8_t amount,
                           uint8_t out[GEN_LANES])
{
    uint8_t i;

    memcpy(out, n, GEN_LANES);
    if (amount == 0u)
        return;
    for (i = 0u; i < d->field_count; i++) {
        const gen_field_desc_t *f = &d->fields[i];
        const uint8_t a = gen_fieldGet(f, n);
        const uint8_t b = gen_fieldGet(f, m);
        uint8_t v = a;

        if (a == b)
            continue;
        if ((f->flags & GEN_FIELD_ORDERED) &&
            !((f->flags & GEN_FIELD_OFF_ZERO) && (a == 0u || b == 0u))) {
            const int16_t d16 = (int16_t)((int16_t)b - (int16_t)a);

            v = (uint8_t)((int16_t)a +
                (int16_t)(((int32_t)d16 * (int32_t)amount +
                           ((d16 >= 0) ? 127 : -127)) / 255));
        } else if (amount >= 128u) {
            v = b;
        }
        gen_fieldSet(f, v, out);
    }
}

/*
 * The lanes a track plays now (S106 P7; S106 P1 §4.3).
 * Each lane is its step overlay when one is active, else the field-wise
 * Morph of the Scene's Normal and Morph lanes at the slot's resolved Morph
 * amount (track 7 on slot 6). Foreground.
 */
void gen_effectiveLanes(uint8_t track, uint8_t scene, uint8_t out[GEN_LANES])
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);
    uint8_t l;

    if (!g || track >= NUM_TRACKS) {
        memset(out, 0, GEN_LANES);
        return;
    }
    gen_morphLanes(gen_typeDesc(g->type[track]), g->lane[track],
                   g->lane_morph[track],
                   presetMorph_getResolvedVoiceAmount(scene, gen_slotOf(track)),
                   out);
    for (l = 0u; l < GEN_LANES; l++)
        if ((gen_overrideMask >> (track * GEN_LANES + l)) & 1u)
            out[l] = gen_stepOverride[track][l];
}

/*
 * Refresh one track's TIM3 masks from its played Scene (S106 P7).
 * active = type not off; atoOff = active and ato off. A track that became
 * off loses ready and pass. Written under PRIMASK (TIM3 reads them).
 */
static void gen_refreshMasks(uint8_t track)
{
    const scene_gen_settings_t *g =
        scene_getGenSettings(seq_getTrackPlayedScene(track));
    const uint8_t bit = (uint8_t)(1u << track);
    const uint8_t raw = g ? g->type[track] : 0u;
    const uint8_t on = (uint8_t)(gen_typeDesc(raw) != &gen_typeOff);
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    if (on) {
        gen_activeMask |= bit;
        if (raw & GEN_ATO_BIT)
            gen_atoOffMask &= (uint8_t)~bit;
        else
            gen_atoOffMask |= bit;
    } else {
        gen_activeMask &= (uint8_t)~bit;
        gen_atoOffMask &= (uint8_t)~bit;
        gen_readyMask &= (uint8_t)~bit;
        gen_passMask &= (uint8_t)~bit;
    }
    __set_PRIMASK(primask);
}

/* Do the effective lanes pass through? (G22, GEN_F_PASS_WHEN_EMPTY) */
static uint8_t gen_passes(const gen_type_desc_t *d, const uint8_t lane[GEN_LANES])
{
    uint8_t i;

    if ((d->flags & GEN_F_PASS_WHEN_EMPTY) == 0u)
        return 0u;
    for (i = 0u; i < d->field_count; i++)
        if ((d->fields[i].flags & GEN_FIELD_OFF_ZERO) &&
            gen_fieldGet(&d->fields[i], lane) != 0u)
            return 0u;
    return 1u;
}

/*
 * Rebuild one track's row (S106 P7; S106 P1 §4.4).
 *
 * What: for a non-off type, resolves the effective lanes and length, tests
 * pass-through (G22), else calls the type's build: specials straight into
 * gen_spec[t], triggers into a local image published byte by byte after.
 * Records what it was built from, sets ready, marks the page's LEDs.
 * Cost: the type's build (P8 measures the arp). Context: foreground only.
 */
static void gen_rebuildTrack(uint8_t track)
{
    const uint8_t bit = (uint8_t)(1u << track);
    const uint8_t scene = seq_getTrackPlayedScene(track);
    const gen_type_desc_t *d = gen_trackType(scene, track);
    uint8_t lane[GEN_LANES];
    uint8_t trig[PATTERN_TRACK_BYTES];
    gen_build_ctx_t ctx;
    uint8_t len;
    uint8_t i;

    gen_requestMask &= (uint8_t)~bit;
    gen_refreshMasks(track);
    if (d == &gen_typeOff || !d->build)
        return;
    gen_effectiveLanes(track, scene, lane);
    len = seq_getEffectiveTrackLength(track);
    if (len < 1u || len > NUM_STEPS)
        len = NUM_STEPS_PER_BAR;
    memcpy(gen_builtLane[track], lane, GEN_LANES);
    gen_builtLen[track] = len;
    gen_builtType[track] = (uint8_t)(scene_getGenSettings(scene)->type[track] &
                                     GEN_TYPE_MASK);
    if (gen_passes(d, lane)) {
        gen_passMask |= bit;
        gen_readyMask |= bit;
        gen_uiChanged |= bit;
        return;
    }
    memset(trig, 0, sizeof(trig));
    ctx.track = track;
    ctx.scene = scene;
    ctx.len = len;
    ctx.lane = lane;
    ctx.seed = ((uint32_t)track << 24) ^ ((uint32_t)scene << 16) ^
               ((uint32_t)lane[0] << 8) ^ lane[1] ^ ((uint32_t)lane[2] << 4) ^
               ((uint32_t)lane[3] << 12) ^ ((uint32_t)lane[4] << 20);
    ctx.trig = trig;
    ctx.spec = gen_spec[track];
    d->build(&ctx);
    for (i = 0u; i < PATTERN_TRACK_BYTES; i++)
        gen_trig[track][i] = trig[i];
    gen_passMask &= (uint8_t)~bit;
    gen_readyMask |= bit;
    gen_uiChanged |= bit;
}

/*
 * Tracks moved to another played Scene (S106 P7; G10).
 * Clears ready, requests a rebuild and refreshes the masks of each track in
 * the mask. Any context (called inside the switch functions' PRIMASK
 * sections): byte stores and SceneData byte reads only.
 */
void gen_tracksSwitched(uint8_t trackMask)
{
    uint8_t t;
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    for (t = 0u; t < NUM_TRACKS; t++) {
        const uint8_t bit = (uint8_t)(1u << t);

        if ((trackMask & bit) == 0u)
            continue;
        gen_readyMask &= (uint8_t)~bit;
        gen_requestMask |= bit;
        gen_refreshMasks(t);
    }
    __set_PRIMASK(primask);
}

/*
 * A generator byte of (scene, track) changed (S106 P7; G9).
 * When `scene` is the track's played Scene: masks refreshed, rebuild
 * requested; a type change also clears ready. Foreground (scene_setGenByte()).
 */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track)
{
    const uint8_t bit = (uint8_t)(1u << track);
    const scene_gen_settings_t *g = scene_getGenSettings(scene_index);

    if (!g || track >= NUM_TRACKS ||
        seq_getTrackPlayedScene(track) != scene_index)
        return;
    gen_refreshMasks(track);
    if ((g->type[track] & GEN_TYPE_MASK) != gen_builtType[track])
        gen_readyMask &= (uint8_t)~bit;
    gen_requestMask |= bit;
}

/* RE5 (S106 P7): every track playing the Scene is as if switched. */
void gen_sceneReplaced(uint8_t scene_index)
{
    uint8_t mask = 0u;
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++)
        if (seq_getTrackPlayedScene(t) == scene_index)
            mask = (uint8_t)(mask | (1u << t));
    if (mask)
        gen_tracksSwitched(mask);
}

/*
 * A Scene's Pattern changed (S106 P7; G9/G11). Ready is kept (an edit may
 * play stale until the rebuild). Any context: pat_markSceneDirty() is
 * reached from TIM3 through live erase.
 */
void gen_patternChanged(uint8_t scene_index)
{
    uint32_t primask;

    if (scene_index >= 32u)
        return;
    primask = __get_PRIMASK();
    __disable_irq();
    gen_patSceneDirty |= (1ul << scene_index);
    __set_PRIMASK(primask);
}

void gen_setStepOverride(uint8_t track, uint8_t lane, uint8_t value)
{
    /* A step's lane automation (the drain, main loop; S106 P7). */
    if (track >= NUM_TRACKS || lane >= GEN_LANES)
        return;
    gen_stepOverride[track][lane] = (uint8_t)(value & 0x7Fu);
    gen_overrideMask |= (1ull << (track * GEN_LANES + lane));
    gen_requestMask |= (uint8_t)(1u << track);
}

void gen_clearStepOverride(uint8_t track, uint8_t lane)
{
    /* R12: a menu edit of a field drops its lane's overlay (S106 P7). */
    uint64_t b;

    if (track >= NUM_TRACKS || lane >= GEN_LANES)
        return;
    b = 1ull << (track * GEN_LANES + lane);
    if ((gen_overrideMask & b) == 0u)
        return;
    gen_overrideMask &= ~b;
    gen_requestMask |= (uint8_t)(1u << track);
}

void gen_clearAllStepOverrides(void)
{
    /*
     * The transport restore (S106 P7). Called in TIM3 (the master boundary)
     * or the main loop: it only sets a one-byte request, so it never
     * read-modify-writes the 64-bit overlay mask or the request mask that
     * the main loop owns. gen_service() applies it at its next pass (within
     * 2 ms): every track with an overlay rebuilds from its retained lanes.
     */
    gen_overrideClearPending = 1u;
}

/* Apply a pending transport clear of the lane overlays (foreground). */
static void gen_applyOverrideClear(void)
{
    uint8_t t;

    if (!gen_overrideClearPending)
        return;
    gen_overrideClearPending = 0u;
    for (t = 0u; t < NUM_TRACKS; t++)
        if (((gen_overrideMask >> (t * GEN_LANES)) & 0x1Full) != 0u)
            gen_requestMask |= (uint8_t)(1u << t);
    gen_overrideMask = 0u;
}

/*
 * One bounded foreground pass (S106 P7; S106 P1 §4.4).
 * 1. Scenes whose Pattern changed request every track that plays them;
 * 2. one track (round robin) compares its effective lanes (and, for a
 *    wrapping type, its length) with what it was built from;
 * 3. at most one requested track is rebuilt.
 * Called at the 500 Hz front-panel cadence after patSvc_tick(), so the
 * Pattern it reads has every queued edit of that pass applied (P5 V11).
 */
void gen_service(void)
{
    uint32_t dirty;
    uint32_t primask;
    uint8_t t;

    primask = __get_PRIMASK();
    __disable_irq();
    dirty = gen_patSceneDirty;
    gen_patSceneDirty = 0u;
    __set_PRIMASK(primask);
    gen_applyOverrideClear();
    if (dirty != 0u)
        for (t = 0u; t < NUM_TRACKS; t++)
            if ((dirty >> seq_getTrackPlayedScene(t)) & 1u)
                gen_requestMask |= (uint8_t)(1u << t);

    t = gen_checkCursor;
    gen_checkCursor = (uint8_t)((gen_checkCursor + 1u) % NUM_TRACKS);
    if (((gen_activeMask >> t) & 1u) && ((gen_requestMask >> t) & 1u) == 0u) {
        const uint8_t scene = seq_getTrackPlayedScene(t);
        uint8_t lane[GEN_LANES];

        gen_effectiveLanes(t, scene, lane);
        if (memcmp(lane, gen_builtLane[t], GEN_LANES) != 0 ||
            ((gen_trackType(scene, t)->flags & GEN_F_WRAPS) &&
             seq_getEffectiveTrackLength(t) != gen_builtLen[t]))
            gen_requestMask |= (uint8_t)(1u << t);
    }

    for (t = 0u; t < NUM_TRACKS; t++) {
        if ((gen_requestMask >> t) & 1u) {
            gen_rebuildTrack(t);
            break;
        }
    }
}

/*
 * Rebuild now, within a time budget (S106 P7; P6 AQ6 (c), SD13).
 * Builds requested tracks of the mask until GEN_BUILD_BUDGET_US has passed
 * on TIM2 (the shared 1 µs counter; unsigned deltas). The rest stay
 * requested for gen_service(), one per pass, and stay silent until built
 * (G10). Foreground.
 */
void gen_buildNow(uint8_t trackMask)
{
    const uint32_t start = timebase_tim2Now();
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++) {
        if ((((trackMask & gen_requestMask) >> t) & 1u) == 0u)
            continue;
        if (timebase_tim2Delta(timebase_tim2Now(), start) >= GEN_BUILD_BUDGET_US)
            break;
        gen_rebuildTrack(t);
    }
}

/* Write one stored special byte into the decoded record. */
static void gen_applySpecial(pat_step_specials_t *sp, uint8_t which,
                             uint8_t value)
{
    switch (which) {
    case PAT_SPECIAL_NOTE_BIT:   sp->note = value;      break;
    case PAT_SPECIAL_VEL_BIT:    sp->velocity = value;  break;
    case PAT_SPECIAL_COND_BIT:   sp->condition = value; break;
    case PAT_SPECIAL_ROLL_BIT:   sp->roll = value;      break;
    case PAT_SPECIAL_TIMING_BIT: sp->timing = value;    break;
    case PAT_SPECIAL_RHYTHM_BIT: sp->rhythm = value;    break;
    case PAT_SPECIAL_FILL_BIT:   sp->fill = value;      break;
    default: return;
    }
    sp->flags |= which;
}

/*
 * Read one generated step (S106 P7; S106 P1 §3.2, P6 §6.3).
 * *sp starts as the pat_readStepSpecials() defaults (note 63, velocity 100,
 * fill 100, the rest 0) and takes the built type's four slots; the return
 * is the generated trigger. Not ready: 0 with defaults (G10).
 * Context: TIM3 (seq_stepRead()) and foreground; byte reads only.
 */
uint8_t gen_readStep(uint8_t track, uint8_t step, pat_step_specials_t *sp)
{
    const gen_type_desc_t *d;
    uint8_t k;

    sp->note = PAT_DEFAULT_NOTE;
    sp->velocity = PAT_DEFAULT_VELOCITY;
    sp->condition = 0u;
    sp->roll = 0u;
    sp->timing = 0u;
    sp->rhythm = 0u;
    sp->fill = 100u;
    sp->flags = 0u;
    if (track >= NUM_TRACKS || step >= NUM_STEPS ||
        ((gen_readyMask >> track) & 1u) == 0u)
        return 0u;
    d = gen_typeDesc(gen_builtType[track]);
    for (k = 0u; k < GEN_SPECIAL_SLOTS; k++)
        gen_applySpecial(sp, d->slot_map[k], gen_spec[track][step][k]);
    return (uint8_t)((gen_trig[track][step >> 3u] >> (step & 7u)) & 1u);
}

/*
 * The trigger the Generator page shows (S106 P7; G29): the generated bit
 * for a routed track (0 while not ready), else the Pattern bit (what plays).
 */
uint8_t gen_outputBit(uint8_t track, uint8_t step)
{
    if (track >= NUM_TRACKS || step >= NUM_STEPS)
        return 0u;
    if (!gen_trackRoutes(track))
        return pat_isStepActive(track, step, seq_getTrackPlayedScene(track));
    if (((gen_readyMask >> track) & 1u) == 0u)
        return 0u;
    return (uint8_t)((gen_trig[track][step >> 3u] >> (step & 7u)) & 1u);
}

uint8_t gen_takeUiChanged(void)
{
    const uint8_t m = gen_uiChanged;

    gen_uiChanged = 0u;
    return m;
}
```

**Verify at implementation:** `SEQ_ROLL_REL` is reachable through `sequencer.h` (the P4 class
macros live there); `PAT_ADDR_SPECIALS_BIT`, `PAT_DEFAULT_NOTE`, `PAT_DEFAULT_VELOCITY` and the
`PAT_SPECIAL_*_BIT` names through `PatternData.h`/`config.h` (as run 2's file used them).

### E-3 — RAM (rows S and R)

E-2's objects: `gen_trig` 112, `gen_spec` 3,584, four TIM3 masks 4, `gen_requestMask` 1,
`gen_builtType` 7, `gen_builtLane` 35, `gen_builtLen` 7, `gen_stepOverride` 35,
`gen_overrideMask` 8, `gen_patSceneDirty` 4, `gen_uiChanged` 1, `gen_checkCursor` 1,
`gen_overrideClearPending` 1.
`gen_requestMask` is `.data` (initialised 0x7F). Checked by R4.

### E-4 — `Makefile:146` — **Modify** (the build list)

After `  Core/Bank/Scene/Pattern/EuklidGenerator.c \` add
`  Core/Bank/Scene/Pattern/GeneratorEngine.c \`. It is not in `COLD_LAST`: `gen_readStep()` is on
the TIM3 path.

### E-5 — `Core/Bank/Scene/SceneData.c` — **Modify** (the two notices)

In `scene_setGenByte()` (S-3) after `scene_storeParameterByte(…);`:

```c
    /* S106 P7: the engine rebuilds a track whose played Scene changed. */
    gen_sceneSettingChanged(scene_index,
                            (uint8_t)((offset < SCENE_GEN_OFFSET_LANE)
                                      ? offset
                                      : ((offset - SCENE_GEN_OFFSET_LANE) %
                                         (NUM_TRACKS * SCENE_GEN_LANES)) /
                                        SCENE_GEN_LANES));
```

In `scene_settingsReplaced()`: `    (void)scene_index;` becomes `    gen_sceneReplaced(scene_index);`.
Add `#include "GeneratorEngine.h"`.

### E-6 — `Core/Bank/Scene/Pattern/PatternData.c:99–103` — **Modify** (`pat_markSceneDirty()`)

```c
static void pat_markSceneDirty(uint8_t scene_index)
{
    bank_invalidateSdCleanScene(scene_index);
    autosave_markPatternDirty(scene_index);
    /* S106 P7: every Pattern edit reaches the generator engine (G9); any
     * context, it only sets a bit (gen_patternChanged()). */
    gen_patternChanged(scene_index);
}
```

and `#include "GeneratorEngine.h"`.

### E-7 — `Core/Sequencer/sequencer.c`, `sequencer.h` — **Add** (the length accessor)

After `seq_refreshTrackEffectiveParams()`'s definition:

```c
/*
 * The effective (Morph- and automation-resolved) length of a track
 * (S106 P7): the value TIM3 wraps at (S078: timing is read only from
 * seq_effectiveTrack*[]). Inputs: track 0..6. Output: 1..128, or 16 for a
 * bad track. Accessor: GeneratorEngine (build and wrap test). Byte read.
 */
uint8_t seq_getEffectiveTrackLength(uint8_t track)
{
    return (track < NUM_TRACKS) ? seq_effectiveTrackLength[track]
                                : (uint8_t)NUM_STEPS_PER_BAR;
}
```

and the prototype in `sequencer.h` after `void seq_refreshTrackEffectiveParams(void);` (`:209`).

### E-8 — `sequencer.c:2916–2990` — **Add** (`seq_selectActivePattern()`, tab body)

Inside the first PRIMASK section, after the `for` loop that sets `seq_perTrackPattern[]` and
calls `seq_resetTrackForSceneChange()`:

```c
	/* S106 P7: the changed tracks' generator rows are stale (G10). */
	gen_tracksSwitched(change);
```

At the end of the function (after the note-off loop):

```c
	/*
	 * S106 P7 (SD13): build the changed generator tracks now, within the
	 * time budget; the rest build at the service cadence and stay silent
	 * until then (G10). Foreground (menu_perfSceneChangeExecute()).
	 */
	gen_buildNow(change);
```

### E-9 — `sequencer.c:2333–2380`, `:2460–2495` — **Add** (per-track assignment)

At the end of `seq_setTrackPlayedScene()`:

```c
	/* S106 P7: the moved track(s) rebuild for the new Scene (G10). */
	gen_tracksSwitched((uint8_t)((track >= 5u) ? 0x60u : (1u << track)));
```

At the end of `seq_assignTracksToScene()`:

```c
	/* S106 P7 (SD13): build the moved tracks now, within the budget. */
	gen_buildNow(trackMask);
```

### E-10 — `sequencer.c:3200–3201` — **Add** (`seq_alignActivePatternToScene()`)

Before `	seq_clearSceneAutomationDirty();`:

```c
	/* S106 P7: Bank Load and boot realign every track (G10). */
	gen_tracksSwitched(0x7Fu);
	gen_buildNow(0x7Fu);
```

### E-11 — `sequencer.c:3224–3248` — **Add** (`seq_switchToBackgroundScene()`)

Inside the PRIMASK section after the `seq_perTrackPattern[]` loop:
`	gen_tracksSwitched(0x7Fu);   /* S106 P7: every track moves to Scene 17 */`
and at the end of the function: `	gen_buildNow(0x7Fu);`

### E-12 — `sequencer.c:3275–3292` — **Add** (`seq_moveTracksToBackgroundScene()`)

Inside the PRIMASK section after its loop: `	gen_tracksSwitched(track_mask);   /* S106 P7 */`
and at the end: `	gen_buildNow(track_mask);`

(`#include "GeneratorEngine.h"` is added to `sequencer.c` with E-8.)

### E-13 — `Core/Bank/Scene/SceneModTargets.c` — **Modify** (lanes become pickable per type)

T-2 (6)'s test becomes:

```c
    /*
     * S106 P7: a generator lane is offered only while the track's played
     * type has a field on it (gen_laneInUse()); with no type registered in
     * firmware none is offered (C3).
     */
    if (descriptor && descriptor->kind == SCENE_MOD_TARGET_KIND_GEN_LANE) {
        uint8_t track;
        uint8_t lane;

        return (uint8_t)(((descriptor->use_flags & (uint8_t)use) != 0u) &&
                         sceneModTarget_genLaneOf(id, &track, &lane) &&
                         gen_laneInUse(track, lane));
    }
```

and `#include "GeneratorEngine.h"`.

### E-14 — `Core/Hardware/timebase.c:270` — **Add** (the service)

After `    patSvc_tick();`:

```c
    /*
     * S106 P7: one bounded generator pass after the Pattern stack service,
     * so a rebuild reads the Pattern with this pass's queued edits applied
     * (S106 P5 V11). With no type registered it only clears the dirty mask.
     */
    gen_service();
```

and `#include "GeneratorEngine.h"`.

### Q-1 — `sequencer.c` — **Add** (the routed read and the automation count)

Before `static void seq_advanceTrackStep(uint8_t track)` (`:3935`):

```c
/*
 * Read one step as the track plays it (S106 P7; S106 P5 V1, P6 §6.3).
 *
 * What: on a routed track (generator active and not passing through) the
 * trigger and the specials come from the generator store together
 * (gen_readStep()); otherwise from the Pattern, as before. Why: V1 - the
 * trigger test and every roll-sensitive specials read are routed together,
 * so an input step's sus/rel never acts on the generator's output notes
 * (seq_stepNoTrigger(), seq_fireDeferred()). Never route one without the
 * other. Inputs: track, the track's played Scene, step. Output: the trigger
 * bit; *sp the specials. Cost on an off track: one mask test. Context: TIM3
 * (the step event, the deferred fire, the ramp predictor). Affiliates:
 * gen_readStep(), pat_readStepSpecials(), pat_isStepActive().
 */
static uint8_t seq_stepRead(uint8_t track, uint8_t scene, uint8_t step,
                            pat_step_specials_t *sp)
{
    if (((gen_activeMask & (uint8_t)~gen_passMask) >> track) & 1u)
        return gen_readStep(track, step, sp);
    *sp = pat_readStepSpecials(scene, track, step);
    return pat_isStepActive(track, step, scene);
}

/*
 * The automation entries a step queues (S106 P7; G3, SD14): 0 on a track
 * whose generator reads no automation (`ato` off), else the Pattern count.
 * TIM3-safe like pat_stepAutomationCount() (address entry and block header
 * only). Accessors: the step event's early-fire test, seq_rampPredict().
 */
static uint8_t seq_stepAutoCount(uint8_t track, uint8_t scene, uint8_t step)
{
    if ((gen_atoOffMask >> track) & 1u)
        return 0u;
    return (uint8_t)pat_stepAutomationCount(scene, track, step);
}
```

**Verify at implementation:** `pat_stepAutomationCount()`'s return type (the existing callers
compare it with `!= 0u` and `== 0u`); keep the helper's return type the same as it.

### Q-2 — `sequencer.c:4096–4105` — **Modify** (the muted self-mute probe, tab body)

```c
		if (track_muted) {
			const pat_scene_region_t *mute_region =
			    pat_sceneRegion(seq_perTrackPattern[track]);
			uint16_t mute_addr = mute_region
			    ? mute_region->address[track][(uint8_t)seq_stepIndex[track]]
			    : PAT_ADDR_SENTINEL;
			/* S106 P7: a routed track's output has its own condition. */
			const uint8_t routed = gen_trackRoutes(track);

			if (routed || (mute_addr & PAT_ADDR_SPECIALS_BIT) != 0u) {
				pat_step_specials_t msp;

				(void)seq_stepRead(track, seq_perTrackPattern[track],
				                   (uint8_t)seq_stepIndex[track], &msp);
```

The rest of the block (`uint8_t cond = msp.condition;` …) is unchanged.

### Q-3 — `sequencer.c:4148–4152` — no change (SD4)

The muted recording track's fired bit keeps its Pattern reads (live record reads the input).

### Q-4 — `sequencer.c:4163–4180`, `:4200–4203`, `:4266`, `:4290–4420` — **Modify** (the step)

(1) `:4163–4164`:

```c
		pat_step_specials_t sp;
		/*
		 * S106 P7 (V1): the trigger and the specials are read once,
		 * together, through seq_stepRead(); every later test of this step
		 * uses step_active. On an off track this is the Pattern, as before.
		 */
		const uint8_t step_active = seq_stepRead(
		    track, seq_perTrackPattern[track], (uint8_t)seq_stepIndex[track],
		    &sp);
		/* SD4: the live-record ring's fired bit reads the input Pattern. */
		const uint8_t pat_active = gen_trackRoutes(track)
		    ? pat_isStepActive(track, (uint8_t)seq_stepIndex[track],
		                       seq_perTrackPattern[track])
		    : step_active;
```

replaces `pat_step_specials_t sp = pat_readStepSpecials(…);`.

(2) `:4177–4179`: `rec_fired = (uint8_t)(step_allowed && pat_isStepActive(…));` →
`rec_fired = (uint8_t)(step_allowed && pat_active);`

(3) `:4200–4202` (the roll cut): `pat_isStepActive(track, …) &&` → `step_active &&`.

(4) `:4266`, the erase/trigger branch. The new outer form, with the three inner bodies kept
**verbatim**:

```c
		/*
		 * S106 P7 (V1): live erase acts on the Pattern, gated by the
		 * Pattern's own bit (P6 §6.3); the trigger fires from what the track
		 * plays (step_active). On an off track pat_active == step_active, so
		 * the branches run exactly as before.
		 */
		if (pat_active &&
		    ((seq_eraseFullMask | seq_eraseSpecialsMask) &
		     (uint8_t)(1u << track)) != 0u) {
			if ((seq_eraseFullMask & (uint8_t)(1u << track)) != 0u) {
				/* … the full-erase body (:4267–4283), unchanged … */
			} else {
				/* … the specials-erase body (:4284–4289), unchanged … */
			}
		} else if (step_active) {
			if (step_allowed && !trigger_suppressed) {
				/* … the trigger-emission body (:4290–4407), unchanged … */
			}
		} else if (step_allowed) {
			/* … seq_stepNoTrigger(track, &sp) and its comment, unchanged … */
		}
```

### Q-5 — `sequencer.c:4459–4463` — **Modify** (the early fire)

`pat_stepAutomationCount(seq_perTrackPattern[track], track, (uint8_t)seq_stepIndex[track]) != 0u`
→ `seq_stepAutoCount(track, seq_perTrackPattern[track], (uint8_t)seq_stepIndex[track]) != 0u`.

### Q-6 — `sequencer.c:3304` — **Add** (`seq_queueStepAutomations()`, the `ato` gate)

As the first statement of the body:

```c
    /*
     * S106 P7 (G3, SD14): a generator track with `ato` off reads none of its
     * steps' automation - on time or deferred (seq_fireDeferred() calls this
     * too). Lanes can still be automated from other tracks' steps.
     */
    if ((gen_atoOffMask >> track) & 1u)
        return;
```

### Q-7 — `sequencer.c:7197–7206` — **Modify** (`seq_fireDeferred()`, tab body)

Both `pat_step_specials_t sp = pat_readStepSpecials(seq_perTrackPattern[track], track, step);`
become:

```c
		pat_step_specials_t sp;

		/* S106 P7 (V1): the deferred fire re-reads what the track plays. */
		(void)seq_stepRead(track, seq_perTrackPattern[track], step, &sp);
```

### Q-8 — `sequencer.c:5183–5198` — **Modify** (`seq_rampPredict()`)

- `:5183` and `:5189`: `pat_stepAutomationCount(scene, track, X)` → `seq_stepAutoCount(track,
  scene, X)` (`ato` off: no ramp pairs, G3).
- `:5191`: `spb = pat_readStepSpecials(scene, track, (uint8_t)b);` →
  `const uint8_t b_active = seq_stepRead(track, scene, (uint8_t)b, &spb);` (declare `b_active`
  with the locals), and `:5198` `if (pat_isStepActive(track, (uint8_t)b, scene) &&` →
  `if (b_active &&`. Comment: `/* S106 P7 (V1): B as the track plays it. */`

### Q-9 — `sequencer.c` — **Add** (the lane kind in apply and restore)

In `seq_applySceneAutomation()` before `	default:`:

```c
	case SCENE_MOD_TARGET_KIND_GEN_LANE: {
		/*
		 * A generator lane step value (S106 P7; RE2, lanes only, AQ3).
		 * What: a runtime overlay of one lane (gen_setStepOverride());
		 * the engine rebuilds the track at its next pass. Retained lanes
		 * are untouched. Inputs: voice_slot = track; the lane from the
		 * index rule. Restore: gen_clearAllStepOverrides().
		 */
		uint8_t lane;

		if (!sceneModTarget_genLaneOf(target, 0, &lane))
			return 0u;
		gen_setStepOverride(descriptor->voice_slot, lane, value);
		break; }
```

In `seq_restoreAllSceneAutomation()`, after `presetMorph_clearAllTrackParamStepOverrides();`:

```c
    /* S106 P7: drop every generator lane overlay; the tracks rebuild. */
    gen_clearAllStepOverrides();
```

and in its switch add `            case SCENE_MOD_TARGET_KIND_GEN_LANE:` to the no-op labels.

**Context note for Q-9's restore:** `seq_restoreAllSceneAutomation()` runs in TIM3 at a master
boundary. `gen_clearAllStepOverrides()` therefore only sets the one-byte
`gen_overrideClearPending` (E-2); `gen_service()` applies the clear in the foreground. The
64-bit overlay mask and the request mask are written only by the main loop (the drain,
`gen_service()`, the menu), except `gen_tracksSwitched()`'s PRIMASK section. A step that plays
between the transport reset and the next service pass (at most 2 ms) still sees the old overlay.

---

## 7. Step P7-6 — hooks on registry flags (W7; V6, V8, V9, V10)

### V-1 — `Core/Sequencer/sequencer.c` (before `seq_setMute()`), `sequencer.h` — **Add / Modify**

```c
/*
 * End a track's held notes (S106 P7; V10, PQ10).
 *
 * What: requests the slot's gate release (brk 1 also sets the Colloid's
 * susBreak, as mute needs), clears the track's step hold (seq_susHoldMask)
 * and its key-gesture ownership (seq_keyOwnMask). Why: mute did this inline;
 * a generator type change needs the same (V10: a pass or off track holding a
 * sus note must not hold into the first arp note). One helper, two callers.
 * Inputs: track 0..6, brk 0/1. Outputs: the release request and the two
 * mask bits. Context: foreground. Accessors: seq_setMute() (brk 1),
 * gen_setType() (brk 0). Affiliates: instrumentManager_requestGateRelease(),
 * seq_susHoldClear(), seq_keyOwnUpdate().
 */
void seq_releaseTrackHolds(uint8_t track, uint8_t brk)
{
	if (track >= NUM_TRACKS)
		return;
	instrumentManager_requestGateRelease(track, brk);
	seq_susHoldClear(track);
	seq_keyOwnUpdate(track, 0u);
}
```

In `seq_setMute()` the three lines `instrumentManager_requestGateRelease(trackNr, 1u);`,
`seq_susHoldClear(trackNr);` and `seq_keyOwnUpdate(trackNr, 0u);` become
`			seq_releaseTrackHolds(trackNr, 1u);` (the comments above them stay, with "S106 P7: through
seq_releaseTrackHolds(), shared with the generator type change." added). Prototype in
`sequencer.h` beside `seq_keyHoldEnd()`.

### V-2 — `Core/Sequencer/LiveRecord.c:1305–1320` — **Modify** (`liveRec_commitHit()`, V8)

```c
    liveRec_writeHitAutomation(track, pl->step, t);
    /*
     * S106 P7 (V8, P6 B6): on a track whose generator plays its output, the
     * stored trigger at the hit's step is the generator's note, not the hit:
     * marking it would silence the generator's first note of the new window
     * for one pass, and cancelling a pending trigger would cut its note. The
     * live note sounded as itself. So no echo mark and no cancel there.
     */
    if (gen_trackRoutes(track))
        return 1u;
    if (pl->rel > 0)
```

and `#include "GeneratorEngine.h"`.

### V-3 — `LiveRecord.c:1825–1826` — **Modify** (`liveRec_holdNote()`, V6)

```c
        /*
         * S106 P7 (V6, P6 B4 (c), PQ9): on a track whose type asks for
         * legato input (GEN_F_LEGATO_INPUT) an overlapping note records s-l
         * on every instrument, so the generator keeps its sequence position
         * whatever the instrument; elsewhere s-l only over a sounding Colloid
         * note (Q11). A non-Colloid still plays s-l as a plain step. The flag
         * is read for the Scene being recorded.
         */
        const uint8_t sl = (uint8_t)(
            (t->keyFlags & LIVEREC_KEY_SOUNDING) != 0u ||
            (gen_typeFlags(liveRec_target, track) & GEN_F_LEGATO_INPUT) != 0u);
```

replaces `const uint8_t sl = (uint8_t)((t->keyFlags & LIVEREC_KEY_SOUNDING) != 0u);`. §9.1 moves
this expression into `liveRec_holdValue()` so HP8 can extract it (L14); apply that form.

### V-4 — `GeneratorEngine.c` / `.h` — **Add** (`gen_setType()`, V9 and V10)

Prototype in `GeneratorEngine.h` after `gen_typeFlags()`:

```c
/*
 * Set a track's generator type in one Scene (S106 P7; V9, V10).
 * primary: 1 for the Scene the edit was made in (the sustain auto-on writes
 * only there, S075 / P6 V9), 0 for the edit-mask fan-out.
 */
void gen_setType(uint8_t scene, uint8_t track, uint8_t type, uint8_t primary);
```

In `GeneratorEngine.c` before `gen_readStep()`:

```c
void gen_setType(uint8_t scene, uint8_t track, uint8_t type, uint8_t primary)
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);
    const gen_type_desc_t *d;
    uint8_t lane[GEN_LANES];
    uint8_t i;

    /*
     * Change a type (S106 P7; S106 P1 Q6, P6 V9/V10).
     *
     * What: an unchanged type does nothing (its lanes are kept). A new type
     * writes the type id (ato kept), resets the five Normal lanes and the
     * five Morph lanes to the type's field defaults, sets the track's sustain
     * mode on in this Scene when the type asks for it (GEN_F_SUSTAIN_ON,
     * primary only: Pattern data never fans out, S075), and, when this is
     * the track's played Scene, ends its held notes (seq_releaseTrackHolds(),
     * brk 0). Why: type-agnostic: the page, and any later caller, gets V9 and
     * V10 from the registry flags (PQ9). Inputs: Scene, track, type id
     * (refused if not registered), primary. Outputs: Scene bytes (AutoSave,
     * card-clean, engine notice through scene_setGenByte()), possibly the
     * sustain mode, a release request. Context: foreground.
     */
    if (!g || track >= NUM_TRACKS || type >= GEN_REGISTRY_COUNT ||
        (g->type[track] & GEN_TYPE_MASK) == type)
        return;
    d = gen_typeDesc(type);
    memset(lane, 0, sizeof(lane));
    for (i = 0u; i < d->field_count; i++)
        gen_fieldSet(&d->fields[i], d->fields[i].def, lane);
    for (i = 0u; i < GEN_LANES; i++) {
        scene_setGenByte(scene, (uint8_t)(SCENE_GEN_OFFSET_LANE +
                                          track * GEN_LANES + i), lane[i]);
        scene_setGenByte(scene, (uint8_t)(SCENE_GEN_OFFSET_MORPH +
                                          track * GEN_LANES + i), lane[i]);
    }
    scene_setGenByte(scene, (uint8_t)(SCENE_GEN_OFFSET_TYPE + track),
                     (uint8_t)((g->type[track] & GEN_ATO_BIT) | type));
    if (primary && (d->flags & GEN_F_SUSTAIN_ON))
        pat_setTrackSustain(scene, track, 1u);
    if (seq_getTrackPlayedScene(track) == scene)
        seq_releaseTrackHolds(track, 0u);
}
```

### V-5 — host test HP8 (§9)

---

## 8. Step P7-7 — the Generator page (W8, PQ1, PQ11, SD8–SD11)

Every entry uses an existing path with one hook or one range case (the W8 reuse rule). R-4 has
measured these entries before this step; its figure is the line.

### M-1 — `Core/Hardware/frontPanel/buttonHandler.h:24` — **Modify**

```c
/*
 * SHIFT+MODE STEP: the Generator page (S106 P7; S106 P6 §3.1). Was the SOM
 * generator until S097. buttonHandler_getMode() reports it; LEDs blink MODE3.
 */
#define SELECT_MODE_GEN         0x06
```

### M-2 — `Core/Menu/menu.h:93–96` — **Modify** (the page id)

```c
    /*
     * The Generator page (S106 P7; SHIFT+MODE STEP). It took SOM_PAGE's slot,
     * so EFFECT_PAGE keeps its value. Cells: menuPages.h's static block, with
     * labels and values from the generator registry (menu.c "Generator page
     * cells").
     */
    GENERATOR_PAGE,
```

and in the `Datatypes` tag defines (after `DTYPE_0B127_KAT_RATE`, `:567`):

```c
/*
 * Tagged DTYPE_0B127 for the Generator page (S106 P7, SD9): tag 7 = the type
 * cell (value = type id, shown by its 3-char name); tags 8..14 = field cell
 * 0..6 (value = the field's value, shown by gen_fieldText3()). Every dtype
 * switch masks the low nibble, so they behave as 0..127 elsewhere.
 */
#define DTYPE_TAG_GEN_TYPE     7u
#define DTYPE_TAG_GEN_FIELD0   8u
```

### M-3 — `Core/Hardware/frontPanel/buttonHandler.c:2896–2906`, `:3033` — **Modify** (entry)

Remove the S097 early return (`if (buttonHandler_getShift() && mode == SELECT_MODE_STEP) return;`
and its comment block). The shifted arithmetic then gives `0x06`. In the mode `switch` before
`	default:` add:

```c
    case SELECT_MODE_GEN:
        /*
         * SHIFT+MODE STEP: the Generator page (S106 P7; S106 P6 §3.1).
         * What: the page edits the active track's generator in the viewed
         * Scene; the SEQ row shows what the track plays (G29). Why: mode
         * 0x06 has been free since S097. Outputs: page, sub-page 0, cursor
         * reset, SEQ/SELECT rows.
         */
        led_clearSequencerLeds();
        led_clearSelectLeds();
        menu_switchPage(GENERATOR_PAGE);
        menu_switchSubPage(0u);
        menu_resetActiveParameter();
        led_setActiveSelectButton(0u);
        led_updatePatternTrackView(menu_getActiveVoice(),
            seq_getTrackPlayedScene(menu_getActiveVoice()), 0u, 0u);
        menu_repaintAll();
        break;
```

### M-4 — `buttonHandler.c:3137` — **Add** (SELECT in mode 6)

Before `    case SELECT_MODE_VOICE:` of the non-shift switch:

```c
    case SELECT_MODE_GEN:
        /* S106 P7 (SD8): SELECT 1/2 pick the page's two sub-pages when the
         * sub-page shows a cell for the active track's type. */
        if (selectNr < 2u && menu_genSubPageVisible(selectNr)) {
            menu_switchSubPage(selectNr);
            menu_resetActiveParameter();
            led_setActiveSelectButton(selectNr);
            menu_repaintAll();
        }
        break;
```

### M-5 — `buttonHandler.c:4201–4208`, `:4630–4634` — **Add** (the SHIFT Morph view in mode 6)

Beside the `SELECT_MODE_STEP` arms of the SHIFT press and release:

```c
        case SELECT_MODE_GEN:
            /* S106 P7: SHIFT shows and edits the Morph-endpoint lanes, as
             * on the STEP page (the same momentary view flag). */
            menu_setPatternTrackMorphEndpoint(1u);
            menu_repaintAll();
            break;
```

and in the release `switch`:

```c
        case SELECT_MODE_GEN:
            menu_setPatternTrackMorphEndpoint(0u);
            menu_repaintAll();
            break;
```

### M-6 — `Core/Hardware/frontPanel/ledHandler.c:1243`, `:1515–1519` — **Modify**

- `    case 6: break;` → `    case 6: led_setBlinkLed(LED_MODE3, 1); break;  /* S106 P7: Generator page */`
- In `led_updatePatternTrackView()` the step loop's read becomes:

```c
        /* S106 P7 (G29): in Generator mode the row shows what the track
         * plays (the generated triggers on a routed track). */
        uint8_t on = (buttonHandler_getMode() == SELECT_MODE_GEN)
            ? gen_outputBit(track, (uint8_t)(start + i))
            : pat_isStepActive(track, (uint8_t)(start + i), pattern);
```

  and `#include "GeneratorEngine.h"`.

### M-7 — `Core/Bank/Scene/Preset/ParameterArray.h:373–378` — **Add** (the page's ids)

After `	PAR_TRACK_SUSTAIN,`:

```c
	/*
	 * S106 P7: the Generator page cells (SHIFT+MODE STEP). Ids only - their
	 * values are read from and written to the viewed Scene's generator block
	 * (SD10), so parameter_values[] carries nothing and settings.cfg has no
	 * key. Appended so no Global id is renumbered; NUM_PARAMS stays 384.
	 * PAR_GEN_FIELD0..6 are the type's fields in order; PAR_GEN_COMMIT is
	 * reserved for the commit cell (later, AQ8).
	 */
	PAR_GEN_TYPE,
	PAR_GEN_FIELD0, PAR_GEN_FIELD1, PAR_GEN_FIELD2, PAR_GEN_FIELD3,
	PAR_GEN_FIELD4, PAR_GEN_FIELD5, PAR_GEN_FIELD6,
	PAR_GEN_ATO,
	PAR_GEN_COMMIT,
```

and after the existing asserts:

```c
_Static_assert(PAR_GEN_COMMIT < NUM_PARAMS,
               "S106 P7 Generator page ids must stay inside NUM_PARAMS");
```

### M-8 — `Core/Menu/menu.h:193`, `:325`, `:438`; `Core/Menu/MenuLabels.c:96`, `:209` — **Add** (labels)

- `menu.h` `NamesEnum`, before `NUM_NAMES`:
  `    /* S106 P7: the Generator page: type, field placeholder, ato. */`
  `    TEXT_GEN_TYPE, TEXT_GEN_FIELD, TEXT_GEN_ATO,`
- `longNamesEnum`, before `LONG_LABEL_COUNT`: `    /* S106 P7 */ LONG_READ_AUTO,`
- `shortNamesEnum`, before `SHORT_LABEL_COUNT`: `    /* S106 P7 */ SHORT_GEN, SHORT_ATO,`
- `MenuLabels.c` `shortNames[]` end: `    /* S106 P7: menu.h SHORT_GEN, SHORT_ATO. */ {"gen"},{"ato"},`
- `MenuLabels.c` `longNames[]` end: `    /* S106 P7: menu.h LONG_READ_AUTO. */ {"ReadAuto"},`

The category is the existing `CAT_GENERATOR` ("Generatr", `MenuLabels.c:113`); the long name
"Type" is `LONG_TYPE`.

### M-9 — `Core/Menu/menu.c:1363`, `:1515` — **Add** (dtypes and label rows)

In `parameter_dtypes[]` after `[PAR_TRACK_SUSTAIN] = DTYPE_ON_OFF,`:

```c
    /* S106 P7 (SD9): the Generator page; labels and values come from the
     * registry (menu.c "Generator page cells"). */
    [PAR_GEN_TYPE]   = (uint8_t)(DTYPE_0B127 | (DTYPE_TAG_GEN_TYPE << 4)),
    [PAR_GEN_FIELD0] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 0u) << 4)),
    [PAR_GEN_FIELD1] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 1u) << 4)),
    [PAR_GEN_FIELD2] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 2u) << 4)),
    [PAR_GEN_FIELD3] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 3u) << 4)),
    [PAR_GEN_FIELD4] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 4u) << 4)),
    [PAR_GEN_FIELD5] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 5u) << 4)),
    [PAR_GEN_FIELD6] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 6u) << 4)),
    [PAR_GEN_ATO]    = DTYPE_ON_OFF,
```

In `valueNames[]` after the `TEXT_TRACK_SUSTAIN` row:

```c
    /* S106 P7: TEXT_GEN_TYPE `gen` / Generatr / Type; TEXT_GEN_FIELD is a
     * placeholder (the registry names each field cell); TEXT_GEN_ATO `ato` /
     * Generatr / ReadAuto. */
    {SHORT_GEN,CAT_GENERATOR,LONG_TYPE},
    {SHORT_GEN,CAT_GENERATOR,LONG_TYPE},
    {SHORT_ATO,CAT_GENERATOR,LONG_READ_AUTO},
```

### M-10 — `Core/Menu/menuPages.h:37–46`, `:246` — **Modify / Add** (the static block, SD8)

`#define MENU_STATIC_PAGE_COUNT 7u` and in `menuStaticPageSlot[]` add
`    [GENERATOR_PAGE]        = 7u,`; the comment above gains "S106 P7: GENERATOR_PAGE has the
seventh block." Before the table's closing `};` (after the `RECORDING_PAGE` block):

```c
/* GENERATOR_PAGE (S106 P7; SD8)
 * Sub-page 0: `gen` and the type's fields 0..6 as two halves of four; a
 * field beyond the type's count reads as empty (menu_genCellVisible()), so
 * `off` shows `gen` alone. Sub-page 1: `ato` (shown when the type is not
 * off); cell 1 is reserved for the commit cell (AQ8). Labels and values come
 * from the generator registry, never from parameter_values[] (SD10).
 */
{
  {TEXT_GEN_TYPE,TEXT_GEN_FIELD,TEXT_GEN_FIELD,TEXT_GEN_FIELD,
   TEXT_GEN_FIELD,TEXT_GEN_FIELD,TEXT_GEN_FIELD,TEXT_GEN_FIELD,
   PAR_GEN_TYPE,PAR_GEN_FIELD0,PAR_GEN_FIELD1,PAR_GEN_FIELD2,
   PAR_GEN_FIELD3,PAR_GEN_FIELD4,PAR_GEN_FIELD5,PAR_GEN_FIELD6},
  {TEXT_GEN_ATO,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,
   PAR_GEN_ATO,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE},
  {TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY, PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE},
  {TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY, PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE},
  {TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY, PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE},
  {TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY, PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE},
  {TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY, PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE},
  {TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY,TEXT_EMPTY, PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE,PAR_NONE},
},
```

### M-11 — `Core/Menu/menu.c` — **Add** (the Generator page cells; RAM row M)

One block, after `menu_cellIsEmpty()` (`:5154–5157`), with forward declarations beside the
other cell prototypes (`:2312–2330`):

```c
/* -----------------------------------------------------------------------
** Generator page cells (S106 P7; S106 P6 §3, P7 plan W8)
**
** The page is a static block (menuPages.h) whose cells take their names,
** visibility, values and commits from the generator registry through the
** hooks below - one per existing menu path (the W8 reuse rule). Values are
** read from and written to the viewed Scene's generator block for the
** active track (SD10). The type cell browses on click-in and commits on
** click-out (G13). Affiliates: GeneratorEngine.h, menuPages.h
** GENERATOR_PAGE, buttonHandler.c SELECT_MODE_GEN.
** --------------------------------------------------------------------- */

/* The type cell's browse: the candidate type while clicked in (RAM row M). */
static uint8_t menu_genBrowsing;
static uint8_t menu_genCandidate;

static uint8_t menu_isGenParam(uint16_t p)
{
    return (uint8_t)(p >= PAR_GEN_TYPE && p <= PAR_GEN_COMMIT);
}

/* Is the cell shown for the active track's type in the viewed Scene? */
static uint8_t menu_genCellVisible(uint16_t p)
{
    const uint8_t scene = menu_getViewedPattern();
    const uint8_t track = menu_getActiveVoice();

    if (p == PAR_GEN_TYPE)
        return 1u;
    if (p >= PAR_GEN_FIELD0 && p <= PAR_GEN_FIELD6)
        return (uint8_t)(gen_fieldDesc(scene, track,
                                       (uint8_t)(p - PAR_GEN_FIELD0)) != 0);
    if (p == PAR_GEN_ATO)
        return (uint8_t)(gen_trackType(scene, track) != &gen_typeOff);
    return 0u;   /* PAR_GEN_COMMIT: later (AQ8) */
}

/* SELECT 1/2 in mode 6: does the sub-page show any cell? (SD8) */
uint8_t menu_genSubPageVisible(uint8_t subPage)
{
    return menu_genCellVisible(subPage == 0u ? PAR_GEN_TYPE : PAR_GEN_ATO);
}

/*
 * A field cell's labels (short / category / long) from the registry.
 * Output: 1 with the three pointers set for a field cell, else 0 (the
 * caller keeps valueNames[]). Accessors: the compact and full views.
 */
static uint8_t menu_genCellLabels(const menu_cell_t *cell, const char **sh,
                                  const char **cat, const char **lng)
{
    const gen_field_desc_t *f;

    if (!cell || cell->kind != MENU_CELL_STATIC ||
        cell->static_param < PAR_GEN_FIELD0 ||
        cell->static_param > PAR_GEN_FIELD6)
        return 0u;
    f = gen_fieldDesc(menu_getViewedPattern(), menu_getActiveVoice(),
                      (uint8_t)(cell->static_param - PAR_GEN_FIELD0));
    if (!f)
        return 0u;
    if (sh)  *sh = f->name3;
    if (cat) *cat = catNames[CAT_GENERATOR];
    if (lng) *lng = f->long8;
    return 1u;
}

/*
 * A generator cell's value (SD10): the type (or the browse candidate), a
 * field of the Normal lanes (the Morph lanes while SHIFT shows the Morph
 * view, menu_patternTrackMorphViewActive()), or ato.
 */
static uint16_t menu_genCellValue(uint16_t p)
{
    const scene_gen_settings_t *g = scene_getGenSettings(menu_getViewedPattern());
    const uint8_t track = menu_getActiveVoice();

    if (!g || track >= NUM_TRACKS)
        return 0u;
    if (p == PAR_GEN_TYPE)
        return menu_genBrowsing ? menu_genCandidate
                                : (uint16_t)(g->type[track] & GEN_TYPE_MASK);
    if (p == PAR_GEN_ATO)
        return (uint16_t)((g->type[track] & GEN_ATO_BIT) != 0u);
    if (p >= PAR_GEN_FIELD0 && p <= PAR_GEN_FIELD6)
        return gen_fieldGet(
            gen_fieldDesc(menu_getViewedPattern(), track,
                          (uint8_t)(p - PAR_GEN_FIELD0)),
            menu_patternTrackMorphViewActive() ? g->lane_morph[track]
                                               : g->lane[track]);
    return 0u;
}

/*
 * Commit a generator cell (SD10). The type cell only moves the browse
 * candidate (clamped to the registered types); click-out commits it
 * (menu_genEditModeChanged()); a pot turn outside the browse changes
 * nothing (G13). A field writes its bits into the Normal lane (or the Morph
 * lane in the Morph view) of the viewed Scene and of every edit-mask Scene
 * whose type is the same (a field means nothing in another type), then
 * drops its lane's step overlay and restore bit (R12). ato flips bit 7 the
 * same way. Output: 1 (handled).
 */
static uint8_t menu_genCellCommit(uint16_t p, uint16_t value)
{
    const uint8_t viewed = menu_getViewedPattern();
    const uint8_t track = menu_getActiveVoice();
    const scene_gen_settings_t *gv = scene_getGenSettings(viewed);
    const uint32_t mask = bank_editTargetMask() |
                          (uint32_t)(1ul << viewed);
    const gen_field_desc_t *f = 0;
    uint8_t type;
    uint8_t s;

    if (!gv || track >= NUM_TRACKS)
        return 1u;
    if (p == PAR_GEN_TYPE) {
        if (menu_genBrowsing)
            menu_genCandidate = (uint8_t)((value < gen_typeCount())
                                          ? value : gen_typeCount() - 1u);
        return 1u;
    }
    type = (uint8_t)(gv->type[track] & GEN_TYPE_MASK);
    if (p >= PAR_GEN_FIELD0 && p <= PAR_GEN_FIELD6) {
        f = gen_fieldDesc(viewed, track, (uint8_t)(p - PAR_GEN_FIELD0));
        if (!f)
            return 1u;
    } else if (p != PAR_GEN_ATO) {
        return 1u;
    }
    for (s = 0u; s <= SCENE_BACKGROUND_INDEX; s++) {
        const scene_gen_settings_t *g = scene_getGenSettings(s);

        if (((mask >> s) & 1u) == 0u || !g ||
            (g->type[track] & GEN_TYPE_MASK) != type)
            continue;
        if (f) {
            const uint8_t morph = menu_patternTrackMorphViewActive();
            const uint8_t off = (uint8_t)((morph ? SCENE_GEN_OFFSET_MORPH
                                                 : SCENE_GEN_OFFSET_LANE) +
                                          track * GEN_LANES + f->lane);
            const uint8_t old = morph ? g->lane_morph[track][f->lane]
                                      : g->lane[track][f->lane];

            scene_setGenByte(s, off, gen_fieldMergeLane(f, old, (uint8_t)value));
        } else {
            scene_setGenByte(s, (uint8_t)(SCENE_GEN_OFFSET_TYPE + track),
                             (uint8_t)((g->type[track] & GEN_TYPE_MASK) |
                                       (value ? GEN_ATO_BIT : 0u)));
        }
    }
    if (f) {
        uint8_t index;

        gen_clearStepOverride(track, f->lane);
        if (sceneModTarget_indexFromId(
                sceneModTarget_genLaneId(track, f->lane), &index))
            seq_clearSceneAutomationBit(index);
    }
    return 1u;
}

/*
 * The type cell's click (G13): click-in starts the browse from the current
 * type; click-out commits a changed candidate to the viewed Scene (primary)
 * and the edit-mask Scenes (gen_setType(): defaults, sustain auto-on, hold
 * release), then resets the cursor because the cell set changed.
 */
static void menu_genEditModeChanged(uint8_t edit)
{
    const uint8_t viewed = menu_getViewedPattern();
    const uint8_t track = menu_getActiveVoice();
    const scene_gen_settings_t *g = scene_getGenSettings(viewed);
    const menu_cell_t cell = menu_resolveCell(menu_getSubPage(),
                                              menuIndex & MASK_PARAMETER);
    uint32_t mask;
    uint8_t s;

    if (cell.kind != MENU_CELL_STATIC || cell.static_param != PAR_GEN_TYPE ||
        !g || track >= NUM_TRACKS)
        return;
    if (edit) {
        menu_genBrowsing = 1u;
        menu_genCandidate = (uint8_t)(g->type[track] & GEN_TYPE_MASK);
        return;
    }
    if (!menu_genBrowsing)
        return;
    menu_genBrowsing = 0u;
    if (menu_genCandidate == (g->type[track] & GEN_TYPE_MASK))
        return;
    mask = bank_editTargetMask() | (uint32_t)(1ul << viewed);
    for (s = 0u; s <= SCENE_BACKGROUND_INDEX; s++)
        if ((mask >> s) & 1u)
            gen_setType(s, track, menu_genCandidate, (uint8_t)(s == viewed));
    menu_resetActiveParameter();
    led_updatePatternTrackView(track, seq_getTrackPlayedScene(track), 0u, 0u);
}

/* The type's 8-character name on the full view's value row (G13). */
static uint8_t menu_genFullValue(const menu_cell_t *cell, uint16_t value)
{
    const gen_type_desc_t *d;

    if (cell->kind != MENU_CELL_STATIC || cell->static_param != PAR_GEN_TYPE)
        return 0u;
    d = gen_typeDesc((uint8_t)value);
    memcpy(&editDisplayBuffer[1][0], d->full8, 8);
    memcpy(&editDisplayBuffer[1][13], d->short3, 3);
    return 1u;
}
```

`menu_genSubPageVisible()` is declared in `menu.h` (buttonHandler calls it). Add
`#include "GeneratorEngine.h"` to `menu.c`. **Verify at implementation:** `catNames` is visible
in `menu.c` (it is used at `:13373`); `SCENE_BACKGROUND_INDEX` is 16 (`bank_editTargetMask()`
names Scene 17 as bit 16).

### M-12 — `menu.c` — **Add** (the hooks; one per existing path)

(1) **Visibility** — `menu_resolveCellAbsolute()` `:4985–4988`, after reading `text_id` and
`static_param` and before `cell.kind = MENU_CELL_STATIC;`:

```c
    /* S106 P7: a Generator cell the active track's type does not have is
     * empty, so traversal, display and pots skip it (SD8). */
    if (menu_isGenParam(cell.static_param) &&
        !menu_genCellVisible(cell.static_param)) {
        cell.text_id = TEXT_EMPTY;
        cell.static_param = PAR_NONE;
        return cell;
    }
```

(2) **Value** — `menu_cellDisplayValue()` static arm (`:5496–5508`), before
`return menu_getParameterDisplayValue(cell->static_param);`:

```c
        /* S106 P7 (SD10): Generator cells read the Scene, not a mirror. */
        if (menu_isGenParam(cell->static_param))
            return menu_genCellValue(cell->static_param);
```

(3) **Commit** — `menu_cellCommitValueEx()`, after the `PAR_TRACK_SUSTAIN` branch (`:5888–5902`):

```c
    /* S106 P7 (SD10): Generator cells commit to the Scene's generator block
     * (the edit-mask Scenes of the same type), never to parameter_values[]. */
    if (cell->kind == MENU_CELL_STATIC && menu_isGenParam(cell->static_param))
        return menu_genCellCommit(cell->static_param, value);
```

(4) **Value text** — `menu_formatDtype3()` `DTYPE_0B127` arm (`:3489–3498`), before `return 0u;`:

```c
        /* S106 P7 (SD9): the Generator page's type and field cells. */
        if ((uint8_t)(dtype >> 4) == DTYPE_TAG_GEN_TYPE) {
            memcpy(out, gen_typeDesc(value)->short3, 3);
            return 1u;
        }
        if ((uint8_t)(dtype >> 4) >= DTYPE_TAG_GEN_FIELD0 &&
            (uint8_t)(dtype >> 4) < DTYPE_TAG_GEN_FIELD0 + GEN_FIELDS_MAX) {
            gen_fieldText3(gen_fieldDesc(menu_getViewedPattern(),
                                         menu_getActiveVoice(),
                                         (uint8_t)((dtype >> 4) -
                                                   DTYPE_TAG_GEN_FIELD0)),
                           value, out);
            return 1u;
        }
```

(5) **Full view labels** — `menu_repaintGeneric()` `:15765–15771` (the static arm):

```c
                const char *cat = catNames[valueNames[cell.text_id].category];
                const char *lng = longNames[valueNames[cell.text_id].longName];
                uint8_t ci;

                /* S106 P7: a Generator field is named by its type. */
                (void)menu_genCellLabels(&cell, 0, &cat, &lng);
```

(6) **Full view value** — `:15872`, the `DTYPE_0B127` arm, first line:

```c
                /* S106 P7 (G13): the type's long and short names. */
                if (menu_genFullValue(&cell, value))
                    break;
```

(7) **Compact labels** — `:15988–15991` (the static arm):

```c
            } else if (cell.kind == MENU_CELL_STATIC) {
                const char *sh = shortNames[valueNames[cell.text_id].shortName];

                /* S106 P7: a Generator field is named by its type. */
                (void)menu_genCellLabels(&cell, &sh, 0, 0);
                memcpy(&editDisplayBuffer[0][4u * i], sh, 3);
```

(8) **Click** — `menu_parseEncoder()` `:17677–17678`, after
`        editModeActive = (uint8_t)(1 - editModeActive);`:

```c
    /* S106 P7 (G13): the `gen` cell browses while clicked in. */
    if (btnClicked && menu_activePage == GENERATOR_PAGE)
        menu_genEditModeChanged(editModeActive);
```

(9) **Settings-load replay** — `menu_parseGlobalParam()` `:20603`, the display-mirror case group:
add `    case PAR_GEN_TYPE: case PAR_GEN_FIELD0: case PAR_GEN_FIELD1: case PAR_GEN_FIELD2:
case PAR_GEN_FIELD3: case PAR_GEN_FIELD4: case PAR_GEN_FIELD5: case PAR_GEN_FIELD6:
case PAR_GEN_ATO: case PAR_GEN_COMMIT:` with the comment `/* S106 P7: Generator ids carry no
value (SD10); the bulk replay must not write anything. */`

### M-13 — `menu.c:954–958` — **Modify** (the Morph view predicate)

```c
static uint8_t menu_patternTrackMorphViewActive(void)
{
    /* S106 P7: the Generator page shares the STEP page's momentary view. */
    return (uint8_t)(menu_patternTrackMorphEndpoint != 0u &&
                     (menu_activePage == SEQ_PAGE ||
                      menu_activePage == GENERATOR_PAGE) &&
                     buttonHandler_getShift() != 0u);
}
```

`menu_patternTrackMorphEndpointActive()` still names only `len`/`scl`/`shf`, so no STEP-page
redirect fires on the Generator page; the Generator cells test the view themselves (M-11).

### M-14 — `menu.c:21021–21030`, `:18642` — **Add** (the SEQ row follows the track and rebuilds)

In `menu_setActiveVoice()`, inside `if (menu_activeVoice != v) {` after `menu_activeVoice = v;`:

```c
        /* S106 P7 (G29): the Generator page's SEQ row shows the new track. */
        if (menu_activePage == GENERATOR_PAGE)
            led_updatePatternTrackView(v, seq_getTrackPlayedScene(v), 0u, 0u);
```

In `menu_serviceRuntimeWidgets()`, after the `menu_storageBusy` early return:

```c
    /* S106 P7 (G29): repaint the SEQ row when the active track rebuilt. */
    if (menu_activePage == GENERATOR_PAGE &&
        ((gen_takeUiChanged() >> menu_activeVoice) & 1u) != 0u)
        led_updatePatternTrackView(menu_activeVoice,
                                   seq_getTrackPlayedScene(menu_activeVoice),
                                   0u, 0u);
```

### M-15 — `menu.h` — **Add** (the one public helper)

```c
/* S106 P7: SELECT in Generator mode - does sub-page 0/1 show a cell? */
uint8_t menu_genSubPageVisible(uint8_t subPage);
```

### M-16 — run 2's page — **Delete files**

`Core/Menu/menuGenerator.c`, `Core/Menu/menuGenerator.h` (not built; the private owner model W8
rejects).

### M-17 — host test HP9 (§9)

### M-18 — `R-4`'s measured figure

R-4 applies M-1 .. M-15 to the spike worktree. Its figure plus 25 % is P7-7's line (R5).

---

## 9. Host tests (R2), the Makefile rules and the deletions

### 9.1 The modules

Each rule goes in `tools/dsp_test/Makefile` with its target added to `.PHONY` and `all` (`:63–77`)
and a line in the header list (`:10–40`) and in `DSP_TEST.md`. `$(EX)` is `python3 extract.py`;
`$(GEN)` is `build/gen`. Every module prints one line per failed law and exits 1 on any.

| Test | Step | Module | Code under test (how) | Laws | Break proof (sed on the extracted text) |
|---|---|---|---|---|---|
| HP1 | P7-2 | `seq_scenemask` (rewrite of run 2's file) | `--func seq_sceneAutoUpdate --func seq_sceneAutoRead --func seq_markSceneAutomationBit --func seq_clearSceneAutomationBit` from `sequencer.c`; the test owns `static uint64_t seq_scene_automation_dirty` and the PRIMASK stubs (as `seq_rollclass.c:60–62`) | SM-1 marks 41 and 62 set exactly those bits; SM-2 clear 41 leaves 62; SM-3 index 64 is refused by both; SM-4 marking 0..63 sets all 64; **SM-5** the R12 clear of bit 45 clears it (the old guard skipped it); **SM-6** a write leaves PRIMASK as it found it (0 and 1) | (a) `index >= 64u` → `index >= 32u` in the clear: SM-5 fails; (b) `1ull << index` → `(uint64_t)(1u << index)` in the mark: SM-1 fails (the host shift wraps) |
| HP2 | P7-2 | `im_typeguard` (new) | `--func instrumentManager_descriptorInEntry` from `InstrumentManager.c`; stand-in `instrument_registry_entry_t` / `ParamDescriptor` with the two members it reads | TG-1 a row of the slot's table passes; TG-2 a row of another type's table is refused; TG-3 an Advanced entry (same table, longer count) accepts a Basic row; TG-4 one past the end is refused; TG-5 a NULL entry or descriptor is refused | `descriptor < own->descriptors + own->descriptor_count` → `<=`: TG-4 fails |
| HP3 | P7-3 | `scene_targets` (rewrite) | `--object scene_mod_targets`, `--func sceneModTarget_*` (all), `--enum scene_mod_target_kind_t`, `--macro SCENE_MOD_GEN_*`, `SCENE_MOD_GEN_LANE_ROW` from `SceneModTargets.[ch]`; stubs: `INSTRUMENT_VOICE_ID_COUNT` 384, `INSTRUMENT_PARAM_INVALID`, `menuText_off`, a switchable `gen_laneInUse()` | ST-1 64 rows, row i has ID 384 + i; ST-2 surviving IDs: morph 384..389, `srt` 390, `7dc` 391, FX send 398..403, `fxm` 404, length 405..411, scale 412..418; ST-3 every k 0..34 encodes and decodes (`genLaneId`/`genLaneOf`) to index 8 + k or 29 + k; ST-4 no row of an audio-out or shuffle kind exists (the enum has none); ST-5 a lane is valid for automation only while `gen_laneInUse()` says so; never for velocity or LFO; ST-6 the formatters give `1g1`..`7g5` and "Track"/"1 Gen 1".."7 Gen 5"; ST-7 lane rows have NULL `short_name` (Learn excludes them) | `index - 29u` → `index - 28u` in `genLaneOf`: ST-3 fails |
| HP4 | P7-4 | `scene_gen` (new) | `--func scene_setGenByte --func scene_storeParameterByte` from `SceneData.c` (stubs: `scene_get()`, `autosave_markSceneParameterDirty()` and `bank_invalidateSdCleanScene()` recording calls, `gen_sceneSettingChanged()` recording calls); `--func autosave_getSceneParameter` from `Autosave.c`; `--func storage_parseCsvU8` (`storageTypes.c`) and `--func filesystem_formatAssignmentCsvU8Line` with its append helpers (`filesystem.c`); `--enum autosave_scene_parameter_t` | SG-1 offset o marks cell 76 + o, 0..76; SG-2 lanes are masked to 7 bits, the type byte keeps bit 7; SG-3 offset 77 is refused; SG-4 the engine notice names the right track for every offset (type, lane, Morph lane); SG-5 the getter returns block byte o at cell 76 + o, and cell 75 is still `chain_next[1]`; SG-6 a 35-value line of 127s is 156 B and parses back to the same bytes; SG-7 a missing key leaves the stage default 0 | `AUTOSAVE_SCENE_PARAM_GEN_BASE = 76` → `= 77`: SG-1 and SG-5 fail |
| HP5 | P7-4 | `scene_replaced` (new; a shell law) | the source text: `grep -rn -e '->settings = ' -e '\.settings = ' Core --include='*.c'` | SR-1 every whole-settings assignment is followed within four lines by `scene_settingsReplaced(`, except the listed initialisers (`filesystem_initSceneStage()`, `scene_settingsDefaults()`, `scene_initAll()`); SR-2 `presetManager.c`'s `*dst = *src;` in the Scene 17 build is followed by it | a copy of `filesystem.c` with the S-11 call deleted: SR-1 fails |
| HP6 | P7-5 | `gen_routing` (new) | `--func seq_stepRead --func seq_stepAutoCount` from `sequencer.c`, linked with `GeneratorEngine.c` built `-DGEN_HOST_TEST` and `gen_host.h`; `seq_firePlainStep`, `seq_fireStepTrigger`, `seq_stepNoTrigger`, `seq_relStart` and their deps extracted as `seq_rollclass` does | GR-1 (the inert gate) with only `off` registered, `seq_stepRead()` returns exactly `pat_isStepActive()` and `pat_readStepSpecials()` for a fixed set of Pattern steps (plain, rates, `sus`/`leg`/`s-l`/`rel`, conditions, `lst`, timing, rhythm); GR-2 `tst` routed: trigger and specials both come from the store; GR-3 a Pattern `sus` under a plain store note fires plain (no hold bit); GR-4 a Pattern `rel` on an empty store step opens no `rel` window; GR-5 pass reads the Pattern; GR-6 ready clear reads 0 with defaults; GR-7 `ato` off: `seq_stepAutoCount()` is 0 | the routed branch returns `pat_isStepActive(track, step, scene)` instead of `gen_readStep(…)`: GR-2 and GR-3 fail |
| HP7 | P7-5, P7-6 | `gen_engine` (rewrite) | `GeneratorEngine.c` built `-DGEN_HOST_TEST` with `gen_host.h` (rewritten: a host Scene block, a host Pattern behind `pat_*`, `seq_getTrackPlayedScene()`, `seq_getEffectiveTrackLength()`, `presetMorph_getResolvedVoiceAmount()`, a scripted `timebase_tim2Now()`, PRIMASK, call recorders for `pat_setTrackSustain()` and `seq_releaseTrackHolds()`) and the test's host registry `{&gen_typeOff, &gen_typeTst}` | GE-1 switch clears ready and requests; a setting change on the played Scene requests, on another Scene does nothing; a type change clears ready; GE-2 one track per `gen_service()` pass; GE-3 `gen_buildNow()` stops at the budget (scripted TIM2) and the rest build in later passes; GE-4 `gen_relMask()` marks empty `rel` steps only; GE-5 field get/set/merge keep other bits; GE-6 `gen_fieldText3()`: `off`, `+12`, `-5`, names; GE-7 Morph: ORDERED steps, OFF_ZERO and unordered switch at 50 %; GE-8 `gen_rand8()` repeats; GE-9 `ofs` 0 passes through (PASS_WHEN_EMPTY); GE-10 overlays set/clear; the transport clear is applied at the next service and requests the track; GE-11 `gen_setType()`: field defaults in both lane sets, ato kept, sustain on for the primary Scene only, holds released only on the played Scene, an unchanged type writes nothing; GE-12 `gen_laneInUse()`, `gen_fieldsOfTarget()`; GE-13 `gen_sceneReplaced()` requests every track playing the Scene; GE-14 `tst` needs no engine code: its row, field table and `build()` live in the test file | `gen_passes()`'s `!= 0u` → `== 0u`: GE-9 fails |
| HP8 | P7-6 | `seq_rollclass` and `liverec_hold` (extend) | `--func seq_releaseTrackHolds` added to `seq_rollclass`'s sequencer extraction; `--func liveRec_holdValue` (see V-3 below) added to `liverec_hold`'s | KH-7 `seq_releaseTrackHolds()` requests the release with the given `brk`, clears both mask bits, and refuses track 7; LH-16 `liveRec_holdValue()` gives `s-l` for a sounding Colloid, `s-l` on any instrument when the flag is set, `sus` otherwise | `GEN_F_LEGATO_INPUT` test removed from `liveRec_holdValue()`: LH-16 fails |
| HP9 | P7-7 | `menu_genfield` (new) | `--func menu_isGenParam --func menu_genCellVisible --func menu_genCellValue --func menu_genCellCommit --object menu_genBrowsing --object menu_genCandidate` from `menu.c`, linked with the `gen_engine` host build; stubs: the viewed Scene, the active track, `bank_editTargetMask()`, `menu_patternTrackMorphViewActive()`, `seq_clearSceneAutomationBit()` and `scene_setGenByte()` (recording) | MG-1 `off`: only `gen` is visible; `tst`: `gen`, field 0 and `ato`; MG-2 the value reads the Normal lanes, or the Morph lanes in the Morph view; MG-3 a field commit merges its bits into each edit-mask Scene of the same type and leaves the other bits of each Scene's lane as they were; a Scene of another type is not written; MG-4 R12: the lane overlay and its restore bit are cleared; MG-5 the type commit moves the candidate only while browsing, clamped to the registered count; MG-6 `ato` flips bit 7 and keeps the type | `gen_fieldMergeLane(f, old, (uint8_t)value)` → `(uint8_t)value`: MG-3 fails |

**V-3 refinement for extraction (L14):** the `sl` expression of V-3 moves into a small static
helper in `LiveRecord.c`, so HP8 can extract it:

```c
/*
 * The rlt value of an overlapping note in a hold (S106 P4 R2; S106 P7 V6).
 * Inputs: track (for the type flag of the recorded Scene), the key flags.
 * Output: SEQ_ROLL_SL for a sounding Colloid note or a type that asks for
 * legato input (GEN_F_LEGATO_INPUT), else SEQ_ROLL_SUS.
 */
static uint8_t liveRec_holdValue(uint8_t track, uint8_t keyFlags)
{
    return (uint8_t)(((keyFlags & LIVEREC_KEY_SOUNDING) != 0u ||
                      (gen_typeFlags(liveRec_target, track) &
                       GEN_F_LEGATO_INPUT) != 0u)
                     ? SEQ_ROLL_SL : SEQ_ROLL_SUS);
}
```

`liveRec_holdNote()` then uses `const uint8_t v = liveRec_holdValue(track, t->keyFlags);`, passes
`v` to `liveRec_commitHit()`, and sets `LIVEREC_HOLD_SL` when `v == SEQ_ROLL_SL`.

### 9.2 The Makefile rules (template; one per module)

```make
# S106 P7: <what>, laws <ids> in modules/<name>.c. Break: <what>; <law> must fail.
<name>: | $(GEN)
	$(EX) --src $(ROOT)/<file> <--func/--object/--enum/--macro ...> --out $(GEN)/<prefix>_funcs.c
	$(HOSTCC) $(HOSTFLAGS) <-DGEN_HOST_TEST -I...> modules/<name>.c <host sources> -o build/<name> -lm
	./build/<name>
	mkdir -p build/break_<name>
	sed '<the break>' $(GEN)/<prefix>_funcs.c > build/break_<name>/<prefix>_funcs.c
	@grep -q '<the broken text>' build/break_<name>/<prefix>_funcs.c || \
	  { echo "<name>_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_<name> $(HOSTFLAGS) <same> modules/<name>.c <host sources> -o build/<name>_break -lm
	@if ./build/<name>_break >/dev/null 2>&1; then \
	  echo "<name>_break: FAILED (<what the break proves>)"; exit 1; \
	  else echo "<name>_break: caught (<law> fails as expected)"; fi
```

For `gen_engine`, `gen_routing` and `menu_genfield`, the code under test is
`$(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c` compiled with `-DGEN_HOST_TEST
-include gen_host.h`; their breaks sed a copy of that file under `build/break_<name>/`, as
`notemode_break_hold` does for `MidiNoteModes.c`.

### 9.3 The run-2 deletions (B11)

| File(s) | Deleted at | Replaced by |
|---|---|---|
| `tools/dsp_test/baselines/s106p1/`, run-2 build outputs | P7-0 (H-3) | — |
| `tools/dsp_test/modules/seq_scenemask.c` | kept, rewritten at P7-2 | HP1 |
| `tools/dsp_test/modules/scene_targets.c` | rewritten at P7-3 | HP3 |
| `tools/dsp_test/modules/autosave_scene.c` | deleted at P7-4 | HP4 (`scene_gen`) |
| `tools/dsp_test/modules/gen_engine.c`, `seq_routing.c`, `tools/dsp_test/gen_host.h` | rewritten / deleted at P7-5 | HP7, HP6 (`gen_routing`); `seq_routing.c` is deleted |
| `Core/Bank/Scene/Pattern/GeneratorEngine.c/.h` | replaced at P7-5 (E-1, E-2) | — |
| `Core/Menu/menuGenerator.c/.h` | deleted at P7-7 (M-16) | the menu.c cells (M-11) |

---

## 10. Gates per step: the lines and the expected body changes

| Step | Line (cumulative, linked, recovered base) | Basis (P7 plan §9.2 A/B upper bounds) | `TIM3_IRQHandler` | `audio_check_and_render.part.0` | `mixer_calcNextSampleBlock` |
|---|---:|---|---|---|---|
| P7-1 | recovery reported | R-1 run 2: −792; R-2 measured | layout only | layout only | layout only (R-2 must keep it) |
| P7-2 | +1,000 | F1 ≤ 350; E6/E8 ≤ 100; E3 ≤ 500 (SD7) | **changes**: the restore walk is 64-bit and calls `seq_sceneAutoRead()`/`Update()` (master boundary) | **changes**: the drain's set calls `seq_markSceneAutomationBit()` | unchanged |
| P7-3 | +1,700 | 22 lane rows 528 (SD1); lane branches ≤ 400; minus the D1 cases and the override machinery | **changes**: the restore loses the audio-out arm and the `preset_clearAllAudioOutStepOverrides()` call | **changes**: `seq_applySceneAutomation()` loses two arms | unchanged (it reads `mixer_audioRouting[]`, which no longer has a step writer; a layout change is explained) |
| P7-4 | +2,800 | W4 ≤ 700; W5 ≤ 150 | layout only | layout only | **stride immediates only**: `scene_t` grows 77 B (run 2's D5: two lines); the call set and loops unchanged |
| P7-5 | +7,000 | engine 2,613 measured + ≤ 500; routing and hooks ≤ 450 | **changes**: `seq_stepRead()` (one mask test per step on an off track), the restructured erase/trigger branch, `seq_stepAutoCount()`, the `ato` gate; the call set gains `gen_readStep` | **changes**: the drain's `GEN_LANE` arm | layout only |
| P7-6 | +7,300 | ≤ 200 | layout only | layout only | layout only |
| P7-7 | +9,600, reset by R-4 | page ≤ 1,630 + 25 % | layout only | layout only | layout only (menu.c is cold; buttonHandler.c / ledHandler.c per R-2) |

Every step also runs `elf_p4_check` (84/84; 37/0/0) and `elf_s099_check` (16/16): **exact**, no
exception (C6). A change in a loop, or a call-set change not named above, stops the work.

**The inert-identity gate (P7-5 on):** HP6 GR-1 at the read level, and §11 item 1 on the device.
The step event's erase/trigger restructure (Q-4 (4)) is identical on an off track by
construction (`pat_active == step_active`); it is inside `seq_advanceTrackStep()` and is not
extracted, so the device check is its proof.

---

## 11. Device checks after P7

1. **The sound is unchanged:** a Scene set with `sus`/`leg`/`s-l`/`rel` spans, rolls, shuffle,
   micro-timing, conditions with `lst`, step automation and a ramp plays exactly as on the base
   image.
2. **`ou` and `shu`:** no held-step automation and no underline; their values edit, save, load
   and copy. The VOICE `ou` cell shows the stored route during playback.
3. **F1:** step-automate `6sc`, reset the transport: the scale returns to its stored value. Edit
   a Scene target from the menu after automation, reset: the edit stays (R12).
4. **AutoSave v4:** the first boot rejects the v3 record (no restore); after that, edits
   AutoSave and restore. Scene save/load, Bank load, copy and clear unchanged; a saved
   `sceneset.scg` has the three `gen_*` lines.
5. **Scene changes:** the S098 P1 identity holds; the P5 crash run passes (switch the Scenes that
   crashed, P5 §10.2).
6. **The page (PQ1):** SHIFT+MODE STEP opens it; MODE3 blinks; `gen` shows `off`; clicking in
   offers only `off`; SELECT 2 does nothing (no `ato` for `off`); SHIFT changes nothing visible;
   the SEQ row shows the active track's Pattern; TRACK buttons change it; leaving the page with
   another MODE button returns as before.
7. **CPU:** the worst Scene (Katran/Tetrakt) shows no new underruns against the base image.
8. **E3 (DEV image):** a clean boot writes no stage-`'y'` record. (No forced-fault gesture, SD6;
   a real fault leaves a capsule that the next boot's trace shows once.)

---

## 12. Statements made out of date (for you to act on)

**After P7:**
- `MEMORY.md` §Sequencer/Timing "Per-track timing (S078)": shuffle is no longer
  step-automatable. Audio out likewise (D1); audio out has no step overlay any more (SD2).
- `MEMORY.md` §Storage/Filesystem (AutoSave statements): the AutoSave format is version 4 (Scene
  parameters 182 cells, Effect at 192, 448 B).
- `MEMORY.md` flash, ITCM and `COLD_LAST` statements, with P7's measured figures and the kept
  R-1/R-2 changes.
- `MENU_UI_SPEC.md`: SHIFT+MODE STEP opens the Generator page (`:440`, `:556`); `SOM_PAGE` is
  `GENERATOR_PAGE`; MODE3 blinks in mode 6; the page's two sub-pages; SELECT 1/2 in mode 6; the
  `gen` browse; SHIFT shows the Morph lanes; the SEQ row shows the output in mode 6; `ou`/`shu`
  lost the underline.
- `PATTERN_DYNAMIC_STACK.md` §6.x: the 64-bit Scene automation mask, its single writer and its
  PRIMASK rule; the routed read (`seq_stepRead()`); `seq_stepAutoCount()` and the `ato` gate;
  the switch hooks and the time-budgeted build.
- `MODULE_INTERCHANGE_SPEC.md`: `GeneratorEngine` (registry, fields, flags, store, masks,
  service, readers); `scene_setGenByte()`, `scene_getGenSettings()`,
  `scene_settingsReplaced()`; `seq_releaseTrackHolds()`; `seq_getEffectiveTrackLength()`;
  `instrumentManager_descriptorInEntry()`; `sceneModTarget_genLaneOf()/Id()`; the removed
  `preset_*AudioOut*` overlay functions.
- `FILESYSTEM_SPEC.md` / `STORAGE_SRAM_MANIFEST.md`: AutoSave v4 geometry; the `sceneset` keys
  `gen_type`, `gen_lane`, `gen_lane_morph` (writer lines 20..22); the RAM rows of §0.3; the stage
  cache 2,122 B.
- `MIDI_SPEC.md`: `ou` and `shu` lost MIDI Learn and NRPN as Scene targets; generator lanes are
  never Learnable (NULL names).
- `DEV_MODES.md`: the E3 fault capture (HardFault only; backup SRAM; trace stage `'y'`).
- `PERFORMANCE_RECORD_SPEC.md`: V6 and V8 on generator tracks.
- `S106_P6_GENERATOR_MENU_ARP.md` §3.2 (three screens) is superseded by SD8.

**Still owed from P4/P5:** `S106_P6_GENERATOR_MENU_ARP.md` §14's second list.

---

## 13. Implementation log (this session, 2026-11-30)

Added at the user's request: notes are kept here as work proceeds (the schedule's
R7 asked for a separate `S106_P7_NOTES.md`; the session instruction takes precedence).

### P7-0 — baseline and housekeeping (B-1, H-1 .. H-3)

- **B-1 (Measured, `make all && make img`):** `text` 715,864, `data` 464,
  `bss` 422,720. Flash **716,328 / 753,664 B** (headroom **37,336 B**), ITCM
  **15,424 / 16,384 B**, DTCM statics 4,392 B, FXBUF 126,656 B (margin 3,776).
  Matches the schedule's expected base exactly.
- **Recorded in `tools/dsp_test/baselines/s106p7/`:** `size_a.txt`,
  `link_budget.txt`, `nm_size.txt` (`nm -S --size-sort`), `p4base/osc.txt`
  + `p4base/mixer.txt` (`elf_p4_snapshot`), `s099/engines.txt`
  (`elf_s099_snapshot`), `bodies.txt` (`elf_symdump` of
  `mixer_calcNextSampleBlock`, `TIM3_IRQHandler`,
  `audio_check_and_render.part.0`), `host_suite.txt`, `midi_suite.txt`.
- **Host suite (`make -C tools/dsp_test -k all`):** only `voice_control
  failures: 14` and `alkaline` AL-OD0 — exactly the two allowed. `colloid`
  clean this run (see H-1).
- **MIDI suite:** PASS, all three break lines caught.
- **H-1 (F2) — root cause found, test-only fix:** the run-to-run flip is not
  merely the group order. `Colloid_initVoice()` salts its initial oscillator
  phase with the voice object's **address**
  (`col_rngSeed((uint32_t)(uintptr_t)voice)`), and the position-independent
  host binary randomises that address per process (ASLR). So even with a fixed
  host RNG seed the trigger's `rnd[]` differed on every launch; the shared
  RNG stream moved it with the group order too. Fix in
  `tools/dsp_test/modules/colloid.c` only: `pwg_run()` now seeds
  `host_rng = 0x1234567u` and sets the six `phase[]`/`motPhase[]` starts to
  fixed values after `voice_init()`. Verified **15/15 identical clean runs**.
  Firmware text untouched.
- **H-2:** `S106_P4_IMPLEMENTATION.md` §10 moved verbatim to the new
  `S106_P4_NOTES.md`; §10 is now a one-line pointer.
- **H-3:** run-2 leftovers removed: `tools/dsp_test/baselines/s106p1/`, the
  ten run-2 build outputs, `build/gen/{GeneratorEngine.host.c,.h,
  seq_routing_funcs.c,seq_scenemask_funcs.c}` and the three
  `build/break_{gen,routing,scenemask}/` directories. Run-2 sources stay until
  the step that replaces each (§9.3).

### P7-1 — flash recovery (R-1 .. R-3)

- **R-1 (OD11, kept):** `ccCopy_runJob()`/`ccClear_runJob()` are
  `noinline`. Flash **716,328 -> 715,504 B** (linked, **−824 B**; run 2
  measured −792). `ccSvc_tick` 8,900 -> **1,552 B**, `ccCopy_runJob`
  4,488 B, `ccClear_runJob` 3,500 B. `elf_p4_check` 84/84 exact, mixer
  37/0/0; `elf_s099_check` 16/16; the three hot bodies unchanged.
- **R-2 (`COLD_LAST` trials, one at a time):**

  | Source | Flash | Hot bodies | Verdict |
  |---|---:|---|---|
  | `buttonHandler.c` | 715,504 (0 B) | `TIM3_IRQHandler` changed | **reverted** (not smaller) |
  | `ledHandler.c` | 714,440 (**−1,064 B**) | `TIM3_IRQHandler` **+10 instructions**, `mixer_calcNextSampleBlock` changed (register allocation) | **reverted** (not layout-only; reported as an R-3 candidate) |
  | `MidiLearn.c` | 715,344 (**−160 B**) | `TIM3_IRQHandler`: data offsets + two literal-pool words only; mixer unchanged; all loop gates exact | **kept** |

  The Makefile `COLD_LAST` comment gained the R-2 line for the kept move.
  **Recovered base = 715,344 B** (headroom 38,320 B); this is the reference
  for every later step's line.
- **R-3 (survey, report only; nothing applied):**

  | Candidate | Size / measured | Risk / note |
  |---|---:|---|
  | `ledHandler.c` to `COLD_LAST` | −1,064 B (measured, reverted) | `TIM3_IRQHandler` gained 10 instructions and the mixer body was reshaped; not layout-only. A candidate for a later session that can price the TIM3 change. |
  | `seq_clearPerTrackOverrides()` | 0 B | Already absent from the image: no symbol in `nm -S`, no call (LTO/gc dropped it). Nothing to remove. |
  | Retired SOM cells (`PAR_SOM_*`, the four `TEXT_X`..`TEXT_FREQ` text rows) | not measured | They are Global ids and `valueNames[]` rows in `menu.c`; removing them is a menu refactor (PQ4). Estimate within a few hundred B of .rodata. |
  | Shuffle step-override row (`PRESETMORPH_TRACK_SHUFFLE`) | not measured | The storage is shared with length/scale on the S078 timing path (SD3); removing one row is a timing-path change. |
  | Scene-target descriptor's `id` field (`id == 384 + index` in all 64 rows) | ≈256 B of `.rodata` | Removing it touches the 42 `sceneModTarget_descriptor()` callers and both formatters; a refactor (candidate). |
  | Four `filesystem_*Directory_tick` functions (16,928 B) | not measured | Near-duplicate bodies; storage refactor (PQ4), Load/Save watchdog and AutoSave mandates apply. |
  | `menu_repaint` / `menu_repaintGeneric` (14,648 B) | not measured | Near-duplicate bodies; menu refactor (candidate). |
  | `noinline` trials on single-call runners | none applicable found | The large single-call symbols in the >3 KB list (`menu_parseEncoder` 5,596 B) are already out of line; the OD11 pattern (inlined helpers) was addressed by R-1. |

- **Gates after P7-1:** `make all && make img` -> image 715,344 B; host suite
  only `voice_control` 14 and `alkaline` AL-OD0 (CO-PWG clean, 124 break
  lines caught); MIDI suite PASS.

### P7-2 — F1, the shared type guard, the DEV fault capture

- **F-1 .. F-6:** `seq_scene_automation_dirty` is `uint64_t`; the only writer
  is `seq_sceneAutoUpdate()` (PRIMASK, noinline; LTO emitted
  `seq_sceneAutoUpdate.lto_priv.0` at 0x34 B and inlined the rest), with
  `seq_sceneAutoRead()` and `seq_markSceneAutomationBit()`. Both walks use
  `__builtin_ctzll`; `seq_clearSceneAutomationDirtyFor()` collects its drops
  into `drop_bits` and writes once; `seq_clearSceneAutomationBit()` guards
  64; all zeroings go through the guarded writer. The F1 grep laws hold
  (`seq_scene_automation_dirty` appears only in the declaration and the two
  helpers; no `(uint32_t)~(1u << index)`).
- **G-1 .. G-3:** `instrumentManager_descriptorInEntry()` is one shared test
  (inlined into both callers; no symbol). The read path returns 0 on a
  mismatch (SD5); the write path calls the same helper.
- **X-1 .. X-4:** trace stage `'y'`; `main.c` gains the DEV-only HardFault
  capsule, `faultCapture_store()` (252 B) and the boot emission after
  `sysclk_init()`. The vector at `0x0800800c` reads `0x0008b195` =
  `HardFault_Handler` (0x0800b194) + Thumb. A logging-off build compiles none
  of it.
- **Build:** flash **715,944 B** (+600 vs the recovered base; line +1,000).
  `.bss` 289,092 (+8: the 64-bit mask +4 and alignment +4); `.data` 464.
- **Gates:** `elf_p4_check` 84/84 exact, mixer 37/0/0; `elf_s099_check`
  16/16; `TIM3_IRQHandler` changed (call set unchanged; the 64-bit restore is
  inside `seq_setStepIndexToStart`), `mixer_calcNextSampleBlock` unchanged.
- **Host:** HP1 `seq_scenemask` SM-1..SM-6 pass; breaks caught (32 guard ->
  SM-5, 32-bit shift -> SM-1). HP2 `im_typeguard` TG-1..TG-5 pass; break
  caught (inclusive range -> TG-4). Full suite: only `voice_control` 14 and
  `alkaline` AL-OD0; 124 -> 126 break lines.

### P7-3 — the automatable set and the generic lane kind

- **T-1/T-2:** `AUDIO_OUT` and `TRACK_SHUFFLE` kinds removed;
  `SCENE_MOD_TARGET_KIND_GEN_LANE` appended (value 7).
  `SCENE_MOD_GEN_LANES` 5, `SCENE_MOD_GEN_LANE_COUNT` 35,
  `SCENE_MOD_GEN_LANE_ROW()`. The 13 audio-out/shuffle rows became lane rows
  in place and 22 were appended: **64 rows exactly** (`_Static_assert`).
  Lane rows have NULL names and 0..127; the formatters build `1g1`..`7g5`
  and `Track` / `1 Gen 1`..`7 Gen 5`. `sceneModTarget_valid()` returns 0
  for every lane until E-13.
- **T-3 .. T-13:** the target view, the R12 clear, the VOICE `ou` display,
  the underline/search bits, the shuffle timing sites, the MIDI/LiveRecord
  value cases, copy retargeting and the InstrumentManager change test all
  dropped their audio-out/shuffle arms. The audio-out step-overlay machinery
  (5 functions + the 12 B table) is gone (SD2); `preset_setVoiceAudioOut()`
  now just stores and calls `preset_applyKitAudioRouting()`. The
  `KIND_AUDIO_OUT|KIND_TRACK_SHUFFLE|AudioOutStepOverride|VA_SEARCH_SCENE_AUDIO_OUT_BIT`
  grep is empty.
- **Build:** flash **716,112 B** (+768 vs the recovered base; line +1,700).
  `.bss` **289,076** (-16: the -12 B overlay row and alignment); `.data`
  464. DTCM statics 4,392 -> 4,396 (+4, alignment of a DTCM object, not an
  SRAM1 row).
- **Gates:** `elf_p4_check` 84/84, mixer 37/0/0; `elf_s099_check` 16/16;
  `TIM3_IRQHandler` changed (restore loses the audio-out arm; call set
  unchanged), mixer unchanged.
- **Host:** HP3 `scene_targets` (rewritten for 64 rows / layout B) ST-1..ST-7
  pass; break caught (`index - 29u` -> `- 28u`, ST-3). Full suite: only
  `voice_control` 14 and `alkaline` AL-OD0; **128 break lines caught**.

### P7-4 — the generator Scene data, AutoSave v4, `sceneset`, RE5

- **S-1 .. S-4:** `scene_gen_settings_t` (`type[7]`, `lane[7][5]`,
  `lane_morph[7][5]`, **77 B**, `_Static_assert`) added to
  `scene_settings_t` after the chain bytes. `scene_setGenByte()`,
  `scene_getGenSettings()` and `scene_settingsReplaced()` added;
  `scene_commitSettings()` carries the block byte by byte through the setter.
- **S-2:** `PRESET_TRACK_SETTINGS_FIELDS` gains `X(gen.type)`;
  `PRESET_TRACK_SETTINGS_ROWS` (`gen.lane`, `gen.lane_morph`) feeds new
  memcmp/memcpy expansions in `preset_trackMatches()`/
  `preset_copyBackgroundTrack()`. The struct assert is now 152.
- **S-5/S-6:** AutoSave **v4**: Scene parameter alloc 182, live 153, Effect at
  192 (448 B, 437 parameter cells). The getter and the apply gain one range
  arm for cells 76..152; the chain-next assert now ends at `GEN_BASE` and a
  new assert ties 77 cells to `SCENE_GEN_BYTES`.
- **S-7/S-8:** the `sceneset` parser gains `gen_type` (max 0xFF),
  `gen_lane` and `gen_lane_morph` (35 x 127); the writer gains cases 20..22;
  the longest line (`gen_lane_morph`, 155 chars + NUL) fits
  `FS_TEXT_LINE_MAX` (static assert).
- **S-9 (measured, not the plan's number):** `FS_STAGE_CACHE_BYTES` must be
  **2,128 B**, not 2,122: `sizeof(filesystem_stage_workspace_t)` grows by 80 B
  (the 77 B block plus alignment), and 2,125 still failed the workspace
  assert. **+80 vs 2,048**, 6 B over the approved +74 row — within R4's 8 B
  tolerance, so kept and recorded. `filesystem_stage_workspace.lto_priv.0` =
  0x850 = 2,128 B.
- **S-11:** RE5 calls added after the two `settings =` assignments in
  `filesystem.c` (Scene Load, boot reader) and after the Scene 17
  `*dst = *src;`.
- **Build:** flash **716,592 B** (+1,248 vs the recovered base; line +2,800).
  `.bss` **290,452** (+1,376: `scenes` +1,292, stage cache +80, 4 B
  padding); `.data` 464. `scenes` = 0x6CA0 = 27,808 B.
- **Gates:** `elf_p4_check` 84/84, mixer 37/0/0; `elf_s099_check` 16/16.
  `mixer_calcNextSampleBlock`: **same 3,487 instructions**, the only two
  changes are the `scene_t` stride immediates `movw r2, #1662` ->
  `#1738` (+76 B per Scene), exactly the expected layout change.
  `TIM3_IRQHandler` changed by data offsets only.
- **Host:** HP4 `scene_gen` SG-1..SG-3, SG-5..SG-7 pass (SG-4 needs
  `gen_sceneSettingChanged()` and lands at P7-5); break caught (cell base
  76 -> 77). HP5 `scene_replaced` (source scan) pass; break caught (the
  filesystem notices deleted). Full suite: only `voice_control` 14 and
  `alkaline` AL-OD0; **130 break lines caught**. The first boot after this
  image rejects the v3 AutoSave record (no migration).

### P7-5 — the engine, the routed read, the switch hooks

- **E-1/E-2:** `GeneratorEngine.h/.c` replaced with the type-agnostic engine
  (store, masks, rebuild/service/budget, fields, Morph, seeded random, the
  routed read, the lane overlays, `gen_setType()`). The firmware registry
  holds only `off`; `gen_hostRegistry` is the host's (`off` + `tst`).
- **E-4 .. E-14, Q-1 .. Q-9:** Makefile source; `scene_setGenByte()` notifies
  the engine and `scene_settingsReplaced()` calls `gen_sceneReplaced()`;
  `pat_markSceneDirty()` calls `gen_patternChanged()`;
  `seq_getEffectiveTrackLength()` added; the five switch paths call
  `gen_tracksSwitched()`/`gen_buildNow()`; `sceneModTarget_valid()` asks
  `gen_laneInUse()`; `timebase.c` calls `gen_service()` after
  `patSvc_tick()`. The routed read is `seq_stepRead()`; the `ato` gate is
  `seq_stepAutoCount()` plus the first line of `seq_queueStepAutomations()`;
  `seq_fireDeferred()` re-reads through `seq_stepRead()`;
  `seq_rampPredict()` uses the same helpers; `GEN_LANE` is applied and
  restored (the restore only sets the one-byte pending clear).
- **PQ7 deviation (kept):** with only `off` registered LTO proves the store
  is never written and dropped both arrays (bss +116 only). `gen_trig` and
  `gen_spec` are marked `__attribute__((used))` so the 3,696 B store is
  allocated now, as PQ7 approved. Measured: `gen_spec` 0xE00 = 3,584,
  `gen_trig` 0x70 = 112.
- **Build:** flash **716,964 B** (+1,620 vs the recovered base; line +7,000).
  `.bss` 427,904 (+3,812: the store 3,696 + state); `.data` 468 (+4,
  `gen_requestMask` initialised to 0x7F).
- **Gates:** `elf_p4_check` 84/84, mixer 37/0/0; `elf_s099_check` 16/16;
  `mixer_calcNextSampleBlock` = the same 3,487 instructions with the
  `scene_t` stride immediates only; `TIM3_IRQHandler` 662 instructions
  (the routed mask test), call set unchanged.
- **Host:** `gen_engine` (HP6 + HP7 in one binary; both need the same engine
  object) GE-1..GE-14 and GR-1..GR-7 pass, with the host-only `tst`; break
  caught (inverted pass rule -> GE-9). HP4's SG-4 now passes.

### P7-6 — hooks on registry flags

- **V-1:** `seq_releaseTrackHolds()` added and `seq_setMute()` now uses it
  (behaviour identical). **V-2:** `liveRec_commitHit()` returns before the
  echo mark and the pending cancel on `gen_trackRoutes()`. **V-3:**
  `liveRec_holdValue()` (extractable) returns `s-l` for a sounding note or
  `GEN_F_LEGATO_INPUT`, else `sus`. **V-4:** `gen_setType()` (field
  defaults in both lane sets, ato kept, sustain auto-on on the primary Scene,
  `seq_releaseTrackHolds()` only on the played Scene). V-1/V-4 were
  implemented with P7-5 because HP7's GE-11 exercises them and the engine
  links them.
- **Build:** flash **716,972 B** (+1,628; line +7,300); `.bss` 427,912.
- **Host:** `seq_rollclass` KH-7 pass; `liverec_hold` LH-16 pass; full
  suite only `voice_control` 14 and `alkaline` AL-OD0.

### P7-7 — the Generator page

- **M-1 .. M-15 applied:** `SELECT_MODE_GEN` 0x06; `SOM_PAGE` renamed
  `GENERATOR_PAGE` (same value); the S097 no-action return removed so
  SHIFT+MODE STEP lands on mode 6; the mode case, SELECT 1/2 sub-pages and
  the SHIFT Morph view in mode 6; MODE3 blinks in mode 6; the SEQ row shows
  `gen_outputBit()` in mode 6; nine `PAR_GEN_*` ids (0 B mirror,
  NUM_PARAMS stays 384); three label rows; the tagged `DTYPE_0B127` tags;
  the seventh static page block (sub-page 0: `gen` + 7 field cells,
  sub-page 1: `ato`); the cell logic block in `menu.c`; one hook in
  each of the label, value, commit, visibility, value-text, click and
  settings-replay paths; the Morph-view predicate; the SEQ-row follow and
  refresh; `menu_genSubPageVisible()`.
- **M-16:** the run-2 `menuGenerator.c/.h` deleted (the private-owner
  design W8 rejects).
- **R-4 (measured in-tree instead of a scratch worktree; deviation noted):**
  the page increment is **+1,948 B linked** (716,972 -> 718,920), not the
  plan's ~9.9 KB private-owner design. The reuse rule held at every path:
  no new dispatcher intercept, no private cell kind, no copied family.
- **Build:** flash **718,920 B** (headroom **34,744 B**), **+3,576 B** from
  the recovered base vs the +9,600 step line. ITCM 15,424. `.bss`
  **427,896** (`gen_trig` 0x70 = 112, `gen_spec` 0xE00 = 3,584,
  `menu_genBrowsing`/`menu_genCandidate` 1 B each); `.data`
  464.
- **Gates:** `elf_p4_check` 84/84, mixer 37/0/0; `elf_s099_check`
  16/16; `TIM3_IRQHandler` unchanged from P7-6 (662 instructions);
  `mixer_calcNextSampleBlock` the same 3,487 instructions with the
  `scene_t` stride only. `nm -S` changes over 256 B: `ccSvc_tick`
  -7,348 (R-1), `scenes` +1,216 (the generator block),
  `scene_mod_targets` +528 (the 22 appended lane rows),
  `menu_parseEncoder` +596 (the click hook), `seq_processSchedulerTick`
  -496 (the routed step event), `ccSvc_runPatternPaste` +420 and
  `menu_repaintGeneric` -340 (LTO shape), all named by an entry.
- **Host:** HP9 `menu_genfield` (MG-1..MG-6) pass; break caught (the
  field merge replaced by an assignment -> MG-3). Full suite: only
  `voice_control` 14 and `alkaline` AL-OD0; **131 break lines
  caught**.

### Final gates (all steps)

- Flash **718,920 / 753,664 B** (headroom **34,744 B**); ITCM 15,424; SRAM1
  `.bss` 427,896; `.data` 464; DTCM statics 4,396; FXBUF 126,656.
- `elf_p4_check` 84/84, mixer 37/0/0; `elf_s099_check` 16/16, exact
  at every step.
- Host suite: only `voice_control` 14 (known) and `alkaline` AL-OD0
  (golden file); CO-PWG deterministic. The new laws: SM-1..SM-6, TG-1..TG-5,
  ST-1..ST-7, SG-1..SG-7, SR-1/SR-2, GE-1..GE-14, GR-1..GR-7, KH-7, LH-16,
  MG-1..MG-6, each with its break caught.
- MIDI suite: PASS, all break lines caught.
- Device checks (§11) are handed over; nothing in this session can run them.

---

## 14. Assessment of the implementation (2026-11-30)

**Scope:** the working tree on 2026-11-30 (uncommitted, on `272b0384`), checked against this
schedule (§0–§12) and the implementation log (§13). Every figure below was re-measured for this
assessment unless marked "log".

**Method:**
- the tree copied to the session scratchpad (without `.git`, `SD_CARD*`, `knowledge_files/`
  and `build/`), then `make all && make img`;
- the committed base (`git archive HEAD`, the same sources as `c22a5607`) built the same way,
  for the per-symbol RAM, the bodies and the warnings;
- `make -C tools/dsp_test -k all`, `make -C tools/midi_test run`, `elf_p4_check` and
  `elf_s099_check` (against `baselines/s106p7/`), `elf_symdump` and a direct `objdump` of the
  three hot bodies;
- a read of every source diff against its entry. The engine files were diffed mechanically
  against E-1/E-2's code blocks.

### 14.1 Verdict

- **P7 is implemented as scheduled.** Every entry from B-1 to M-18 is present and in the shape
  the schedule gives, with the deviations the log records (§14.4).
- **The image reproduces:** the scratch rebuild of the tree is **byte-identical** to
  `build/LXRV2_lxr02.img` (718,920 B).
- **One gate is broken:** the HP3 host module `scene_targets` **does not compile** on the
  delivered tree (§14.3 A1). The log's "full suite: only `voice_control` 14 and `alkaline`
  AL-OD0" is therefore not true after P7-5.
- **Everything else reproduces:** the loop gates, the bodies, RAM by symbol, the other new host
  laws and their breaks, the MIDI suite, and no new compiler warnings.
- **Flash came in below the plan's estimate.** P7 cost **+3,576 B** against the recovered base,
  against the plan's +4.3..8.7 KB (§9.2) and the +9,600 B line. The page cost +1,948 B (log,
  R-4), under W8's 0.8–1.6 KB estimate plus churn. The reuse rule held at every path.

### 14.2 Measured results

| Gate | Result | Agrees with §13 |
|---|---|---|
| `make all && make img` (scratch) | flash **718,920 / 753,664 B**, headroom **34,744 B**; `text` 718,456, `data` 464, `bss` 427,896; image byte-identical to the tree's | yes |
| Against B-1 (716,328 B) | **+2,592 B**; against the recovered base (715,344 B, log) **+3,576 B** | yes |
| Compiler warnings | the same 19 unique warnings as the base build; **none new** | — |
| `elf_p4_check` (`P4BASE=baselines/s106p7/p4base`) | oscillator loops **84/84 exact**; mixer **37 equal / 0 / 0** | yes |
| `elf_s099_check` (`S099BASE=baselines/s106p7/s099`) | **16/16 exact** | yes |
| `mixer_calcNextSampleBlock` | 3,487 → 3,487 instructions, the same 134 calls; the only change is two `movw r2, #1662` → `#1738` (the `scene_t` stride, +76 B) | yes (§10 P7-4) |
| `TIM3_IRQHandler` | 659 → 662 instructions, the same 20 calls; data offsets and branch targets moved | yes (§10 P7-2/P7-5) |
| `audio_check_and_render.part.0` (vs the base build; B-1's `bodies.txt` does not hold it) | 1,493 → 1,540 instructions; calls 44 → 45: **`seq_sceneAutoUpdate` is new** (the F1 guarded writer that the drain's set reaches; the `GEN_LANE` arm is inlined) | named by §10 P7-2 |
| Host suite (scratch) | failures: `voice_control` 14 and `alkaline` AL-OD0 (known); **`scene_targets` compile error** (A1); `special_tags` failed in the scratch copy only, because the copy excluded `SD_CARD/` (in the tree `make_init_alk.py --check` matches 31 + 35 rows) | **no** (A1) |
| New laws (scratch) | SM-1..SM-6, TG-1..TG-5, SG-1..SG-7, SR-1/SR-2, GE-1..GE-14, GR-1..GR-7, KH-7, LH-16, MG-1..MG-6 pass; each break caught (`seq_scenemask_break_guard`/`_shift`, `im_typeguard_break`, `scene_gen_break`, `scene_replaced_break`, `gen_engine_break`, `menu_genfield_break`); `colloid` CO-PWG 0 failures, its two breaks caught | yes, except ST-* (A1) |
| MIDI suite | PASS; `notemode_break_hold`, `notemode_break_count` caught | yes |

**RAM by symbol** (`nm -S`, `.bss`/`.data`, base build vs tree, LTO suffixes folded):

| Object | Δ | §0.3 row |
|---|---:|---|
| `scenes` +1,216, `scene_background` +76 | +1,292 (17 × 76; one byte of old `scene_t` padding absorbed the 77th) | C (+1,309 approved) |
| `gen_spec` 3,584, `gen_trig` 112 | +3,696 | S |
| `gen_builtLane` 35, `gen_stepOverride` 35, `gen_overrideMask` 8, `gen_patSceneDirty` 4, eight 1 B masks and flags | +90 (`gen_builtType`/`gen_builtLen` dropped by LTO: nothing builds) | R (≈ 140) |
| `fs_stage_workspace` 2,048 → 2,128 | +80 | K (+74; **6 B over**, within R4's 8 B) |
| `seq_scene_automation_dirty` 4 → 8 | +4 | F1 |
| `audio_out_step_override` | −12 | AO |
| `menu_genBrowsing`, `menu_genCandidate` | +2 | M |
| **SRAM1 `.bss` 289,084 → 294,256** | **+5,172** | ≈ 5,221 approved |

### 14.3 Findings

**A1 — defect (test): HP3 `scene_targets` no longer compiles.**
- **Code:** E-13 (P7-5) made `sceneModTarget_valid()` call `sceneModTarget_genLaneOf()` and
  `gen_laneInUse()`. `extract.py` emits the functions in `--func` order, so `valid()` comes
  before `genLaneOf()`. `modules/scene_targets.c` declares neither function before it
  includes `scene_targets_funcs.c`. Clang rejects the implicit declaration (three errors), so
  the module, its laws and its break do not run.
- **Evidence:** the tree's `tools/dsp_test/build/scene_targets` binary (12:14) is older than
  its extracted source `build/gen/scene_targets_funcs.c` (12:37). The module was last built at
  P7-3, before E-13.
- **Also:** ST-5 as written tests only "no lane is valid with no type". HP3's scheduled law is
  "a lane is valid only while `gen_laneInUse()` says so", which needs a switchable stub.
- **Fix (test only, 0 B firmware):** in `modules/scene_targets.c`, before the include:
  - a prototype `uint8_t sceneModTarget_genLaneOf(uint16_t, uint8_t *, uint8_t *);`;
  - a host `gen_laneInUse()` returning a test-controlled flag.

  Then ST-5 asserts both states: with the flag clear no lane is valid; with it set, lanes are
  valid for automation and never for velocity or LFO. Re-run the module and
  `scene_targets_break`.

**A2 — minor (P8): leaving the page mid-browse leaves the browse open.**
- **Code:** `menu_switchPage()` clears `editModeActive` in each of its page cases (`menu.c:20329`,
  `:20363`, `:20493`), and `menu_switchSubPage()` (`:19967`) and `menu_restoreMenuIndex()`
  (`:21329`) clear it too. None calls `menu_genEditModeChanged(0)`, so `menu_genBrowsing` stays
  1. (Corrected 2026-11-30: the first version of this finding placed `:19967` in
  `menu_switchPage()`; it is `menu_switchSubPage()`.)
- **Effect:** back on the page, `gen` shows the uncommitted candidate instead of the stored
  type, until the next click-in reseeds it. Nothing is committed and nothing breaks.
- **Not visible in P7:** only `off` exists, so the candidate always equals the stored type.
- **Fix:** applied, §14.6.

**A3 — test strength (accepted, recorded).**
- HP6 is merged into the `gen_engine` module, because both need the same engine object.
- GR-3/GR-4 check that `seq_stepRead()` (extracted firmware text) returns the store's specials
  with `rlt` 0. The schedule asked for them to go through `seq_firePlainStep()` /
  `seq_stepNoTrigger()`. The law is sound because a routed step can carry no `sus`/`rel`, but
  it does not exercise the dispatch.
- The step event's erase/trigger restructure (Q-4 (4)) is not extractable. It has no host law,
  as §10 says. Device check 1 is its proof.

**A4 — baseline gaps (records).**
- B-1's `bodies.txt` holds `TIM3_IRQHandler` and `mixer_calcNextSampleBlock` only, not
  `audio_check_and_render.part.0`. This assessment compared it against a base build (§14.2).
- `tools/dsp_test/Makefile:1949` defaults `P4BASE` to `baselines/s096p1/p4base`. Against that
  default, `elf_p4_check` fails at this tree (89 baseline loops, 68 exact), and it predates P7.
  The P7 figures hold only with `P4BASE=baselines/s106p7/p4base` (and
  `S099BASE=baselines/s106p7/s099`). The defaults should point at the newest baseline, or the
  schedule's gate lines should name the variable.

**A5 — deviations the log records (accepted as recorded):**
- the notes are §13 of this schedule, not `S106_P7_NOTES.md` (R7), at the user's instruction;
- R-4 was measured in the tree instead of a scratch worktree. The page's figure (+1,948 B) is
  real, but P7-7's line was not reset before the step;
- V-1 and V-4 landed with P7-5 (GE-11 needs them);
- `__attribute__((used))` on `gen_trig`/`gen_spec`. Without it LTO drops the never-written
  store, and PQ7 asked for it allocated;
- `FS_STAGE_CACHE_BYTES` is 2,128, not 2,122, because the workspace assert needs it (+6 B over
  row K);
- R-2 kept only `MidiLearn.c` (−160 B). `ledHandler.c` (−1,064 B) was reverted because it
  changed TIM3 and the mixer's register allocation; it is in the R-3 table;
- comments in the engine files lost their backticks. No code difference.

**A6 — observations for P8 (no change needed now):**
- **Mode 6 SEQ buttons fall to `default:` and do nothing** (`buttonHandler.c:2623`, `:2769`), so
  SD11 option (a) is today's behaviour.
- Two paths return 0 for a lane target:
  - `liveRec_targetValue7()` (LATCH stamping);
  - `menu_stepAutomationCurrentValue()` (the step editor's seed).

  Both have a `default: 0` arm. P8 needs a `GEN_LANE` arm in each, reading the track's
  effective lane, before lanes are recordable or editable.
- `ccCopy_retarget()` keeps a lane target on its source track, as it does for length and scale.
  A track copy therefore carries automation that still drives the source track's lanes. That is
  consistent with today's timing targets; P8 decides whether lanes follow the destination.
- `gen_service()` with no type registered: each Pattern edit requests the tracks that play it,
  and each request is one trivial `gen_rebuildTrack()` (masks only) per 500 Hz pass.

### 14.4 Entry-by-entry check (summary)

| Step | Entries | Matches the schedule | Notes |
|---|---|---|---|
| P7-0 | B-1, H-1..H-3 | yes | H-1's cause: the Colloid seeds per-voice phase from the object's address (ASLR on the host); fixed in the test |
| P7-1 | R-1..R-4 | yes | R-4 in-tree (A5) |
| P7-2 | F-1..F-6, G-1..G-3, X-1..X-4 | yes | every F1 site; the F1 grep laws hold; E3's register writes, the reset request and the boot call after `sysclk_init()` are present |
| P7-3 | T-1..T-14 | yes, except HP3 (A1) | the `KIND_AUDIO_OUT`/`KIND_TRACK_SHUFFLE`/`AudioOutStepOverride`/`VA_SEARCH_SCENE_AUDIO_OUT_BIT` grep is empty |
| P7-4 | S-1..S-12 | yes | S-9 at 2,128 (A5) |
| P7-5 | E-1..E-14, Q-1..Q-9 | yes | E-1/E-2 differ from the code blocks only by `used` and stripped backticks; the TIM3 clear is the pending byte |
| P7-6 | V-1..V-5 | yes | `liveRec_holdValue()` as §9.1 |
| P7-7 | M-1..M-18 | yes | A2 |

### 14.5 What closes P7

1. **A1:** fix and re-run `scene_targets` (test-only). Until then, the "only the known failures"
   gate does not hold.
2. **Your device check** (§11, items 1–8) on `build/LXRV2_lxr02.img` (718,920 B). Item 4: the
   first boot rejects the v3 AutoSave record.
3. **Your answers** to §0.4 SD1–SD15, above all SD11 (mode 6 SEQ taps; today they do nothing,
   A6).
4. **A4:** point the ELF gate defaults at `baselines/s106p7/`, or keep passing them explicitly.
5. §12's statements made out of date, and P6 §14's second list, are still yours to act on.

### 14.6 Fixes applied after the assessment (2026-11-30, at your request)

Three findings fixed directly: A1, A2 and A4. A3, A5 and A6 are records and P8 items, unchanged.

**A1 — `scene_targets` compiles again, and ST-5 tests both engine answers (test only).**
- `tools/dsp_test/modules/scene_targets.c`: before the extracted text it declares
  `sceneModTarget_genLaneOf()` (`valid()` is extracted before it) and defines a host
  `gen_laneInUse()` returning the test's `host_laneInUse`. ST-5 now runs the 35 lanes with the
  flag 0 and 1: automatable exactly while in use, never velocity or LFO. The header comment
  states the law.
- `tools/dsp_test/Makefile` (the `scene_targets` rule): a second break,
  `scene_targets_break_inuse`, seds `gen_laneInUse(track, lane))` → `1u)` in the extracted
  `valid()` (with a `grep` proving it applied) and must fail ST-5. The rule's header and the
  `DSP_TEST.md` row name both breaks.
- **Result:** `scene_targets: ST-1..ST-7 pass`; `scene_targets_break: caught (ST-3 …)`;
  `scene_targets_break_inuse: caught (ST-5 fails as expected)` (35 failures in the break).

**A2 — a browse left without a click-out is over (firmware, `menu.c`).**
- **Change:** the browse is live only while edit mode is too: `menu_genCellValue()` shows the
  candidate only when `menu_genBrowsing && editModeActive`, and `menu_genCellCommit()` moves it
  only then. The comment above `menu_genBrowsing` says why.
- **Why this form, not a hook per reset:** edit mode is cleared at five sites (the three page
  cases of `menu_switchPage()`, `menu_switchSubPage()`, `menu_restoreMenuIndex()`). Tying the
  browse to the flag ends it at all of them with no new call site. A stale `menu_genBrowsing`
  is harmless: commit happens only at a click-out, and every click-out on `gen` follows a
  click-in that reseeds the candidate (`menu_genEditModeChanged(1)`).
- **Behaviour:** leaving the page, or changing sub-page, mid-browse abandons the candidate;
  nothing is committed and the cell shows the stored type. No change while `off` is the only
  type.
- **Test (HP9):** `menu_genfield.c` gains `editModeActive` beside the two page statics, MG-5
  sets it with the browse, and **MG-7** checks that an abandoned browse shows the stored type
  and moves no candidate. A second break, `menu_genfield_break_browse`, removes
  `&& editModeActive` from the value read and must fail MG-7. The rule's header and the
  `DSP_TEST.md` row name both breaks.
- **Result:** `menu_genfield: MG-1..MG-7 pass`; both breaks caught.

**A4 — the loop-gate defaults follow the newest baseline (`tools/dsp_test/Makefile`).**
- `P4BASE ?= baselines/s106p7/p4base` (was `s096p1/p4base`) and
  `S099BASE ?= baselines/s106p7/s099` (was `s099p1/pre`), each with a comment.
- **Measured before the change:** both old defaults already failed on the base build at
  `c22a5607` (89 loops, 68 exact; 15 loops, 14 exact), so the bare targets were failing before
  P7.
- **Result:** the bare `make -C tools/dsp_test elf_p4_check elf_s099_check` now passes:
  84/84, 37 equal / 0 / 0, 16/16.

**Gates after the fixes (Measured, in the tree):**

| Gate | Result |
|---|---|
| `make all && make img` | flash **718,944 / 753,664 B** (headroom **34,720 B**), **+24 B** against §14.2 (A2's two `&& editModeActive` tests); ITCM 15,424; `text` 718,480, `data` 464, `bss` 427,896 (unchanged); image 718,944 B written to `build/LXRV2_lxr02.img`. No new compiler warning |
| `elf_p4_check` / `elf_s099_check` (new defaults) | 84/84 exact, mixer 37 equal / 0 / 0; 16/16 exact |
| Hot bodies | `TIM3_IRQHandler` 662, `mixer_calcNextSampleBlock` 3,487, `audio_check_and_render.part.0` 1,540 instructions: unchanged from §14.2 |
| `make -C tools/dsp_test -k all` | only `voice_control` 14 and `alkaline` AL-OD0 (known); **134** break lines caught (§14.2's 131, plus `scene_targets_break` running again, plus the two new breaks) |
| `make -C tools/midi_test run` | PASS; both breaks caught |

**§14.5 after the fixes:** item 1 (A1) and item 4 (A4) are done. P7 closes with your device check
(§11, on the 718,944 B image) and your answers to §0.4. §12's statements made out of date gain
one: `DSP_TEST.md`/Makefile now default the loop gates to `baselines/s106p7/`.

---

## 15. Device result (2026-11-30)

**Image:** `build/LXRV2_lxr02.img`, 718,944 B (§14.6).

### 15.1 What happened

1. **The first boot froze.** It then came up with a different set of Scenes that sounded wrong.
   A Scene loaded from a save sounded correct.
2. **The wrong Scenes are AutoSave v4 rejecting the v3 records, as designed** (S-5, §11 item 4,
   P7 plan R3). With no valid record, the device starts without the live state, and every
   unsaved live edit is lost once. The rule is no backward compatibility, so this is expected.
   **But you should have been warned before you flashed**, not left to find it in the schedule.
   §15.4 makes that a rule.
3. **The freeze is not by design, and its cause is not established.**
4. **You cleared the card and re-tested: "seems ok".**

### 15.2 Evidence (the card copy `SD_CARD_P7/`, `asavetrc.bin`)

- The P7 sessions start at trace record 1,388,729.
- **The frozen boot left no trace records.** Yet the next boot validated a v4 winner at
  **generation 13**. A fresh record starts at generation 1, so the frozen boot read the old
  records, found none valid, and then wrote about 13 v4 records before power was removed.
- Later boots validated v4 winners at generations **18** and **23**. They settled normally, with
  no stall.
- **There are no stage-`'y'` records**, so the E3 capture (DEV) recorded no HardFault.

### 15.3 Reading (hypothesis, not confirmed)

- **The read of the old records is not the hang.** A boot stuck reading would have written
  nothing.
- **The likeliest fit is the "no valid record" recovery path.** It rebuilds AutoSave from
  nothing, and if those writes run back to back:
  - the panel stays locked, because it is locked while storage is busy;
  - the trace never flushes, because diagnostics wait behind core work (S099 P3 §0).
  That looks exactly like a freeze that leaves no trace.
- **What the re-test shows:** after the card was cleared, the device ran normally (your
  report). A cleared card takes the same "no valid record" path on its first boot as a rejected
  record does. So either:
  - the path completed on that boot within the time you waited; or
  - the freeze needs the old records present.
  The card cannot tell which.
- **Not reproduced.** You chose to clear the card rather than reproduce the freeze (put the v3
  `.hcprms1`/`.hcprms2` back, boot, wait untouched).

### 15.4 Carried forward (into `S106_P8_GEN_ARP_COMPLETION.md`)

- **Rule:** any change to the AutoSave format, the `sceneset` keys or the Scene target IDs is
  announced to you **before** you flash, with what is lost.
- **If a freeze recurs:**
  - leave the device running for about a minute before power-cycling;
  - copy the card straight after;
  - the trace, and the AutoSave generation the next boot validates, show whether it was
    writing the whole time.
- **The §11 device checks were not reported item by item.** "Seems ok" is recorded as a general
  result, not as a pass of items 1–8. P8's device test repeats the ones that P8 depends on
  (P8 §9).

**P7 closes** on this result, apart from your answers to §0.4 (SD1–SD15), which P8 carries.
