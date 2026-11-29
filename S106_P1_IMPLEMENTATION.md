# S106 P1 — Generators: implementation schedule (revision 2)

**Date:** 2026-11-28. **Branch:** `dev-ph7-alkaline`. **Base tree:** `1d2e42ca`. The source
at `adfdb720` is identical (those commits add only the plan and this schedule), so every
line number below holds on either.
**Status:** schedule. No source is changed by this document. The design is
`S106_P1_GENERATORS_PLAN.md` (revision 5, every question answered).

**Revision 2 (2026-11-28)** follows a first implementation that was reverted. What went
wrong is recorded in `S106_P1x_FAILED_IMPLEMENTATION.md`; read it before step 0. This
revision corrects the schedule defects that run exposed. §0.6 lists every changed entry,
and §0.7 holds the rules the implementer must follow.

**Decisions in force:** the plan's G1–G43, its §14 decision table (FQ1–FQ12), and
RAM approved at ≈ 5,483 B (Q13). §0.4 lists the schedule-level decisions this dive had
to make where the plan was silent or the code forced a choice. **Please confirm them**,
the RAM delta (§0.3) above all.

---

## 0. How to use this schedule

### 0.1 Conventions

- **Line numbers** are for the clean tree at `1d2e42ca`. Every entry also quotes an
  anchor (a line to search for), because earlier edits in the same file shift the
  numbers. **Within one file, apply entries bottom-up** (highest line first), or find
  each anchor by text.
- **Action:** **Add** (new code at the place named), **Modify** (replace the quoted
  lines with the new form shown), **Remove** (delete the quoted range), **New file**.
- **Comment blocks:** every change carries one. The block is paste-ready documentation
  for the code beside it. Following the S084 rule, a comment never cites a schedule
  entry ID (T-3, M-12 …); it may cite the session (`S106 P1`) and plan rules (G-numbers
  are plan section labels, so comments cite the plan as "S106 P1 plan §x").
- **Code** is complete where it is new. For a Modify, the entry shows the new form of
  the lines it replaces.
- **No entry edits `MEMORY.md` or `knowledge_files/`.** §12 lists the statements made out
  of date.

### 0.2 Order of work (each step: build, host tests, gates; then the next)

| Step | Entries | Why this order |
|---|---|---|
| 0 | B-1 | Baseline before any edit |
| 1 | F-1 .. F-7 | 64-bit Scene automation mask; the new targets depend on it. F-7 is its test |
| 2 | T-1 .. T-13 | Scene target table: shuffle rows out, 28 lane rows in. T-13 is its test |
| 3 | S-1 .. S-20 | Scene settings, setters, AutoSave v4, `sceneset.scg`, identity, copy, the stage cache (S-19). S-20 is its test |
| 4 | G-1 .. G-13 | `GeneratorEngine` with `off` only; hooks; service; switch-time build. G-13 is its test |
| 5 | R-1 .. R-11 | Sequencer read routing and the `ato` gate. R-11 is its test |
| 6 | M-1 .. M-30 | Menu, buttons, LEDs, MIDI Learn fields |
| 7 | K-1 .. K-6 | Roll values `leg` / `sus` / `l+s` (encoding only) |
| 8 | A-1 .. A-11 | The Arpeggiator, `MNM_ARP` and the live arp. A-10 and A-11 are its tests |
| 9 | L-1 .. L-15 | Colloid legato/sustain; the live-record `leg` rule; silent hits (L-15). L-14 and L-15 hold its tests |
| 10 | C-1 .. C-6 | The commit job |

**After each step** (§0.7 makes each item a stop condition):
- `make all && make img`;
- `make -C tools/dsp_test -k all`: only the known failures may remain. B-1 recorded
  exactly 15: `voice_control` 14 and `alkaline` AL-OD0;
- the step's own host laws (§11.1), written in the same step, passing, with each break
  proof caught;
- `make -C tools/dsp_test elf_p4_check` and `elf_s099_check` (B-1 baselines), plus the
  `elf_symdump.py --compare` of the four bodies, against §11.2's expectation for the
  step;
- the step's flash, ITCM and SRAM1 `.bss` from `link_budget.py` and
  `arm-none-eabi-size -A build/lxr02.elf`, recorded as a delta from the previous step in
  `S106_P1_NOTES.md` (§0.7 R5). Never record them in this schedule.

### 0.3 RAM

The approved table (plan §8) is reproduced with the rows this dive measured or added.
**The bold rows are new beyond the approved ≈ 5,483 B and need your sign-off (+30 B).**

| Row | Owner | Region | Bytes | Object |
|---|---|---|---:|---|
| S | `GeneratorEngine.c` | SRAM1 | 112 | `gen_trig[7][16]` |
| S | `GeneratorEngine.c` | SRAM1 | 3,584 | `gen_spec[7][128][4]` |
| R | `GeneratorEngine.c` + `GeneratorArp.c` | SRAM1 | 166 | runtime state (G-2, A-3). In `GeneratorEngine.c`: masks 5 + request 1, built type 7, built lanes 28, built length 7, overrides 28 + 4, Scene-dirty 4, check cursor 1. In `GeneratorArp.c`: live arp 7 × 11 = 77 and its RNG 4. Sum 85 + 81 = 166. Plan: 228; the live arp is computed, not tabled (−62 B). |
| C | `SceneData.c` | SRAM1 | 1,530 | 90 B × 17 `scene_t`: `scenes[16]` + `scene_background`. Measured in the first run; `scene_settings_t` grows 91 B, but `scene_t` grows 90 B because existing padding absorbs 1 |
| F1 | `sequencer.c` | SRAM1 | +4 | `seq_scene_automation_dirty` 32 → 64 bit |
| M | `menuGenerator.c` | SRAM1 | 6 | browse candidate, edit flag, Morph view, commit state, LED cache valid, last type |
| **L** | **`InstrumentManager.c`** | **SRAM1** | **+6** | **`instrumentManager_gateHold[6]`, the sustain hold request (L-4)** |
| **L** | **`MidiNoteModes.c`** | **SRAM1** | **+21** | **`midiNoteMode_held[7]` (keys held per track, normal mode), `midiNoteMode_legPend[7]`, `midiNoteMode_legNote[7]` (the candidate's own key, L-10)** |
| **L** | **`LiveRecord.c`** | **SRAM1** | **+7** | **`liveRec_lastHitStep[7]`, the step a hit was placed on (L-12)** |
| **M** | **`MidiLearn.c`** | **SRAM1** | **+1** | **`midiLearn_targetField`, the field of a waiting generator Learn (M-28)** |
| **A** | **`GeneratorEngine.c`** | **SRAM1** | **+2** | **`gen_freezeMask`, `gen_uiChanged` (C-4, M-24)** |
| **FS** | **`filesystem.c`** | **SRAM1** | **+88** | **`fs_stage_workspace`: `FS_STAGE_CACHE_BYTES` 2,048 → 2,136 (S-19). Forced: the stage-cache static assert (`filesystem.c:1189`) fails once `scene_settings_t` is 166 B. 2,136 is the smallest value both asserts accept (verified with the target flags: 2,135 fails)** |
| | | **Total** | **≈ 5,527 B** | in symbols, against the approved ≈ 5,483 (+44 B). The first run also measured 24 B of section padding (`.bss` alignment +12, `.data` +12), so expect ≈ 5,551 B in `arm-none-eabi-size -A` |

The total is above the approved figure because of the forced stage-cache growth (+88)
and the legato key byte (+7). The bold rows are new or enlarged objects, and each needs
your sign-off. If the measured `.bss` + `.data` delta after step 10 exceeds 5,560 B,
stop and report the symbol-by-symbol difference (§0.7 R4).

### 0.4 Schedule decisions needing your confirmation

| # | Decision | Why the dive made it |
|---|---|---|
| SD1 | **The Generator page uses the generic static-page geometry:** SELECT 1 = `gen in1 in2 in3` / `oct dir vel stp` (two halves), SELECT 2 = `nln ato cmt`. The plan put `nln ato cmt` on a third screen of SELECT 1. | Static pages have two four-cell halves per SELECT (`menu_switchSubPage()`, `menu.c:19697–19741`). A third screen needs the Effect page's private screen machinery (`menuEffects.c`), about 30 more `menu.c` branches. |
| SD2 | **Generator settings are shown and edited for the active Scene** (`scene_getActiveIndex()`), fanned out through `bank_editTargetMask()` like every other Scene setting. A commit requires the active Scene to be the track's played Scene. The plan said "viewed Scene". | Scene-setting cells already work this way (`menu.c:5558–5620`, Kit/Scene cells). The viewed Pattern is a Pattern concept. |
| SD3 | **The STEP `shu` cell loses MIDI Learn and NRPN** as well as step automation. | Learn rows and NRPN address Scene target IDs (`MidiLearn.c:112–116`); shuffle no longer has one. |
| SD4 | **`MNM_ARP` records each note-on as a plain hit into the Pattern** (the arp's input) and does not trigger the voice directly. | G30: live record writes the Pattern only. The recorded input is what the arp replays. |
| SD5 | **Live erase on a generator track erases the Pattern step only.** The generated trigger on that step still plays until the rebuild. | The plan's "acts on the Pattern, gated by the Pattern's own bit" (§4.5); the generated output follows at the next rebuild. |
| SD6 | **A generator lane is never MIDI-writable as a raw byte:** `menu_commitTargetEdit()` refuses `GEN_LANE` IDs, and field Learn rows are the only MIDI route. The file token is `scn,<lane>,<type>:<field>` (for example `scn,1g1,arp:in1`). | FQ11. A raw NRPN write would land on two fields at once. |
| SD7 | **Legato skips only the three envelope stage restarts.** The LFO retrigger, velocity nodes, per-note random draws and oscillator retargets run as for any trigger. | G37 names only attack-decay. |
| SD8 | **The sustain hold renews the Colloid gate to the step length plus 64 samples (two blocks)**, so the release lands after the step boundary, not on the block before it. | `gateLeft` counts whole 32-sample blocks (`ColloidVoice.h:439–481`); a renewal of exactly one step can expire a block early. |
| SD9 | **`clear track … all` does not reset the generator.** | Not in the plan; flagged in case you want it. |
| SD10 | **A track's rebuilds are frozen while its commit job runs.** | The commit's own Pattern writes would otherwise request rebuilds that change the store it is reading. |
| SD11 | **Tracks 6 and 7 share one held-key group** (slot 5) in `MidiNoteModes`, as paraphonic Colloid already does. | The note-mode pools are keyed by slot (`MidiNoteModes.c:122–126`, `:205`). Two arp tracks on slot 5 fed on one channel see one held set. |
| SD12 | **`mixer_calcNextSampleBlock`'s body changes at step 9** (≈ +25 instructions, per block, measured in the first run). Its per-sample loops stay exact (`elf_p4_check` 37/37, `elf_s099_check` 16/16). | The sustain-hold consumption (L-8) sits in `instrumentManager_calcSlotAsync()`, which LTO inlines into the mixer. It is control work, once per slot per block: under 1 instruction per sample by the S093 rule. Any slot-side consumer of a TIM3 request lands there. |
| SD13 | **`FS_STAGE_CACHE_BYTES` grows 2,048 → 2,136 (+88 B SRAM1, S-19).** | Forced by the stage-cache static assert once `scene_settings_t` is 166 B. The plan and the first schedule missed it. |
| SD14 | **A live-record hit that did not sound places no echo mark and cancels no pending trigger** (L-15). In S106 that means every `MNM_ARP` note-on. | The echo mark exists to stop a double hit from a live note that already played. An arp key never triggers the voice (SD4), so a mark would silence the arp's own note on that step. This is plan R6's "echo marks" item. |
| SD15 | **A commit the job refuses at its start shows `--`, like a request refused at the click** (M-11). `--` lasts until the cell is clicked again, the track changes, or the page is re-entered. | FQ2/FQ4 say a refusal is shown. The job's CLAIM phase can refuse after the click was accepted (the Scene switched, or the type changed while the job was queued). |

### 0.5 Corrections to the plan found in the dive

| Plan | Code | Schedule |
|---|---|---|
| F1 lists four sites | Five: `seq_clearSceneAutomationBit()` refuses `index >= 32u` (`sequencer.c:1693`) | F-4 |
| `seq_stepFires()` + `seq_stepSpecials()` (§4.5) | The live arp must advance exactly once per step event | One reader `seq_stepRead(track, step, advanceLive, &sp)` called once per step event and reused (R-1, R-4) |
| The recording fired bit routed | G30: live record works on the Pattern only | `rec_fired` stays Pattern-based on generator tracks, evaluated with the side-effect-free `seq_conditionPassesPure()` (R-4) |
| `ato` gate at several sites | `seq_fireDeferred()` also queues automation (`sequencer.c:6739`) | The gate sits inside `seq_queueStepAutomations()` (R-7) and a counted wrapper (R-8, R-9) |
| Live arp `sequence[16]` (§3.3) | `u-d` with 3 intervals and +3 octaves is 18 entries | The note is computed from `{root, intervals, R, dir, pos}` (A-2 `arp_noteAt()`) |
| Keep-mask fields added to `PRESET_TRACK_SETTINGS_FIELDS(X)` | The macro indexes `f[track]` (`presetManager.c:3672–3674`); `gen_lane[7][4]` is 2-D | A row macro with `memcmp`/`memcpy` (S-14 .. S-16) |
| `Colloid_triggerVoice()` gains `legato` | 64 host-test calls (`tools/dsp_test/modules/colloid.c`) | A twin `Colloid_triggerVoiceLegato()` over a shared static body (L-6) |
| The legato rule detected at note-on | The release usually arrives after the new note-on; `MNM_NORMAL` keeps no held state (`MidiNoteModes.c:654–664`) | Held state per track in `MidiNoteModes`, decided at the release, applied by `liveRec_markLegato()` (L-10 .. L-13) |
| `gen_builtScene[7]` | Rebuild requests use the played Scene; nothing reads the built Scene | Dropped (−7 B) |
| Scene targets "1 spare" | 42 − 7 + 28 = 63 | Unchanged; the spare stays free (FQ12) |
| §1.9 "Loads … reach `pat_markSceneDirty()`" is enough to rebuild | A root Scene Load assigns `target->settings` directly (`filesystem.c:18531`), calls no SceneData setter and makes no switch. The Pattern-dirty signal is the only notice the engine gets. | `gen_service()` requests every track that plays a dirty Scene, whatever its type; the rebuild refreshes the masks first (G-2). Otherwise an `off` → `arp` load is never seen. |
| §6.1 lists `nln` as `fil` + 16 values | G28 gives `nln` 4 bits with 16 values (`1 … 100`); 17 values do not fit | G28 holds: 16 values, no `fil`, default index 15 = `100` (A-3) |
| R6 lists echo marks among the interactions to confirm | `liveRec_commitHit()` places an echo mark or cancels a pending trigger for every recorded hit (`LiveRecord.c:1218–1221`) | L-15, SD14 |
| §6.6 "the first note plays at the track's next step" | The live arp is read through `gen_readStep()`, whose ready test (G10) would silence a hold on a track that was just switched | The live branch comes before the ready test (A-4) |

### 0.6 What revision 2 changes (against the schedule of the first run)

| Entry | Change | Why (`S106_P1x_FAILED_IMPLEMENTATION.md`) |
|---|---|---|
| §0.2, §0.7 | Each step's gates are stop conditions; tests are written in their own step; measurements go to `S106_P1_NOTES.md` | F-T1, F-P1 |
| §0.3 | RAM rows: Scene measured 1,530; MidiNoteModes +21; stage cache +88; total ≈ 5,527 | F-R1 |
| G-2 | `gen_refreshMasks()` also clears `gen_liveMask` for an `off` type. `gen_service()` requests every track on a dirty Scene, not only active ones | F-B1, F-M2 |
| S-19 (new) | `FS_STAGE_CACHE_BYTES` 2,136 and its comment | F-R1 |
| A-3 | `nln` has no `fil` (16 values, G28) | F-M4 |
| A-4 | The live branch comes before the ready test | F-M1 |
| A-8 | The arp group's slot is mapped back to its track(s); slot 5 checks tracks 6 and 7 | F-B3 |
| K-1, K-6 | The trigger branch moves into two extractable helpers (`seq_fireStepTrigger()`, `seq_firePlainStep()`). `seq_rolltypes` compiles the extracted firmware code and the real macros | F-T2 |
| L-3, L-5 | Call the K-1 helpers instead of open-coding the branch | F-T2 |
| L-10 | The `leg` rule remembers the candidate's own key; only another key's release marks `leg` | F-B4 |
| L-15 (new) | A hit that did not sound places no echo mark (SD14) | F-B2 |
| M-10, M-11, M-24 | The held edit computes one field value and writes it into each held step's own lanes; the commit refusal shows `--` (SD15) | F-B5, F-M3 |
| C-2 | The dispatch keeps the existing ternary and adds one `if`; the commit executor is `noinline` | F-F1 |
| §11 | Every host test is specified with its harness, extracted functions, stubs and break proof. §11.2 states SD12 | F-T1, F-T2, F-G1 |

### 0.7 Rules for the implementer (binding for this schedule)

- **R1 — No step without its gates.** A step is done only when everything in §0.2's
  "After each step" list passes, including that step's §11.1 laws and break proofs. If a
  gate fails, stop and report; never carry a failing or unwritten gate to the next step.
  "Host tests not yet written" is not a valid step outcome.
- **R2 — Tests exercise the firmware.** The code under test is always the firmware's own
  text. It is extracted at build time with `tools/dsp_test/extract.py` (`--func`,
  `--object`, `--typedef`, `--macro`, or `--body` for a whole file without its quoted
  includes), or compiled from the source file with a host-test include switch (the
  `MIDI_NOTEMODE_HOST_TEST` pattern). The rules:
  - Hand-written host stand-ins (a `*_host.h`, as `tools/midi_test/notemode_host.h`)
    may provide only the *dependencies* the code calls or reads: other modules'
    functions, platform intrinsics (`__get_PRIMASK()` …), and types or constants the
    extractor cannot reach.
  - A test never hand-copies a function, macro, table or type that belongs to the change
    under test. The first run's `seq_rolltypes` redefined `SEQ_ROLL_*` and tested only
    its own copy.
  - A break proof seds the extracted firmware text (under `build/`) and must fail a named
    law. A break proof that patches the test file is not a break proof.
- **R3 — Only the listed changes.** Change only what an entry names. If the build forces
  anything else (a static assert, a size, a new include), stop and report it with its
  byte cost. S-19 exists because the first run grew a buffer silently.
- **R4 — RAM.** After steps 3, 4, 8, 9 and 10, compare the `.bss` + `.data` delta from
  B-1 with §0.3, using `arm-none-eabi-nm -S` symbol sizes. Any object not in §0.3, or
  any row more than 8 B over, stops the work for sign-off.
- **R5 — Flash.** After every step, record the flash delta from the previous step in
  `S106_P1_NOTES.md`. The first run grew +22,332 B against an estimate of +10..14 KB.
  If the cumulative delta passes **+14,000 B**, stop and report the per-symbol
  difference (`arm-none-eabi-nm -S --size-sort`, base vs now) before continuing.
- **R6 — Shapes that move LTO inlining.** Do not convert an existing dispatch, ternary
  or call shape into another form unless an entry shows the new form. C-2 is the known
  case: the first run's `switch` merged `ccCopy_runJob()` and `ccClear_runJob()` into a
  9,012 B `ccSvc_tick()`. After step 10, `arm-none-eabi-nm build/lxr02.elf` must still
  list `ccCopy_runJob` and `ccClear_runJob` as separate symbols.
- **R7 — Notes go elsewhere.** Implementation notes, measurements and deviations go to
  `S106_P1_NOTES.md` (new, repository root). This schedule is not edited during
  implementation.
- **R8 — Exit report.** State each gate's result as measured: suite failures by name,
  each loop-gate line, each body-compare line, flash, ITCM, `.bss`, `.data`. Never
  report "gates pass" without the numbers.

---

## B. Baseline

### B-1 — record the baseline — **no code**

```
make all && make img            # link_budget.py runs at the end (Makefile:278)
make -C tools/dsp_test elf_p4_snapshot   P4BASE=baselines/s106p1/p4base
make -C tools/dsp_test elf_s099_snapshot S099BASE=baselines/s106p1/engines
python3 tools/dsp_test/elf_symdump.py --elf build/lxr02.elf \
    --sym TIM3_IRQHandler --sym audio_check_and_render \
    --sym voiceControl_processPending --sym mixer_calcNextSampleBlock \
    --out tools/dsp_test/baselines/s106p1/isr.txt
make -C tools/dsp_test -k all > tools/dsp_test/baselines/s106p1/host_suite.txt 2>&1
```

- Copy the `link_budget.py` lines (flash, ITCM, SRAM1 `.bss`) into
  `tools/dsp_test/baselines/s106p1/link_budget.txt`.
- Record the section and symbol baselines that R4 and R5 compare against (§0.7):

  ```
  arm-none-eabi-size -A build/lxr02.elf > tools/dsp_test/baselines/s106p1/sections.txt
  arm-none-eabi-nm -S --size-sort build/lxr02.elf > tools/dsp_test/baselines/s106p1/symbols.txt
  ```

  Expected at `1d2e42ca` (measured): flash 710,780 B used (headroom 42,884), ITCM 15,424,
  `.bss` 289,052, `.data` 460. A different figure means the base is not clean: stop.
- `host_suite.txt` must show exactly the 15 known failures (`voice_control` 14, `alkaline`
  AL-OD0).
- If `tools/dsp_test/baselines/s106p1/` survives from the first run, delete it and
  record it again. Baselines are taken only from the clean base.
- The RAM rows of §0.3 are checked against the after-step-3 and after-step-10 figures.
- **The gates after each step:**
  - `make -C tools/dsp_test elf_p4_check P4BASE=baselines/s106p1/p4base`
    (oscillator and mixer loops exact);
  - `elf_s099_check S099BASE=baselines/s106p1/engines` (engine loops exact);
  - `elf_symdump.py --compare` of the four bodies above.
- The symbol list is the S099/S104 practice. A body that LTO splits into `.part`/
  `.constprop` clones is matched by base name (`elf_symdump.py` header).

---

## 1. The 64-bit Scene automation mask (F1)

Every entry is in `Core/Sequencer/sequencer.c`. Apply bottom-up.

### F-6 — `sequencer.c:4183` — **Modify** (the set in `seq_applySceneAutomation()`)

Anchor: `seq_scene_automation_dirty |= (1u << index);`

Replace the line with a call:

```c
	seq_markSceneAutomationBit(index);   /* S106 P1: 64-bit, see the helper */
```

and add the helper directly after `seq_clearSceneAutomationBit()` (F-4), so the host test
can extract the set and the clear together:

```c
/*
 * Set one bit in the Scene-automation restore bitmap (S106 P1).
 *
 * What: marks Scene target index `index` (0..63) for the transport restore.
 * Why: the Scene target table has up to 64 rows (SceneModTargets.c static
 * assert), so the former 32-bit shift by an index of 32..63 was undefined; on
 * Cortex-M7 the register LSL gave 0 and the targets at indices 32..41 (tracks
 * 5-7 scale, all shuffle before S106) never set their bit. The generator lanes
 * (indices 35..62) depend on this. Context: foreground (the automation drain).
 * Affiliates: seq_clearSceneAutomationBit(), seq_restoreAllSceneAutomation().
 */
static void seq_markSceneAutomationBit(uint8_t index)
{
    if (index >= 64u)
        return;
    seq_scene_automation_dirty |= (1ull << index);
}
```

Forward-declare it beside `seq_clearSceneAutomationBit()`'s prototype if a caller precedes
the definition. `seq_applySceneAutomation()` (`:4090`) comes after it, so none does.

### F-5 — `sequencer.c:1773`, `:1804` — **Modify** (`seq_restoreAllSceneAutomation()`)

Anchor: `uint32_t mask = seq_scene_automation_dirty;` (inside `seq_restoreAllSceneAutomation`)

```c
    uint64_t mask = seq_scene_automation_dirty;   /* S106 P1: 64-bit */
```

and inside the `while (mask)` loop (anchor
`uint8_t index = (uint8_t)__builtin_ctz(mask);`, `:1804`):

```c
        uint8_t index = (uint8_t)__builtin_ctzll(mask);   /* S106 P1: 64-bit */
```

The loop's last statement `mask &= (mask - 1u);` (`:1841`) is unchanged: the arithmetic is
done in the 64-bit type of `mask`.

### F-4 — `sequencer.c:1691–1696` — **Modify** (`seq_clearSceneAutomationBit()`)

```c
void seq_clearSceneAutomationBit(uint8_t index)
{
    /*
     * S106 P1: the bitmap covers the whole 64-row Scene target block
     * (SceneModTargets.c asserts SCENE_MOD_TARGET_COUNT <= 64). The former
     * `index >= 32` guard silently refused the R12 clear for indices 32..41.
     */
    if (index >= 64u)
        return;
    seq_scene_automation_dirty &= ~(1ull << index);
}
```

### F-3 — `sequencer.c:1674` — **Modify** (in `seq_clearSceneAutomationDirtyFor()`)

Anchor: `seq_scene_automation_dirty &= (uint32_t)~(1u << index);`

```c
            seq_scene_automation_dirty &= ~(1ull << index);   /* S106 P1 */
```

### F-2 — `sequencer.c:1634`, `:1640` — **Modify** (the same function)

```c
    uint64_t mask = seq_scene_automation_dirty;   /* S106 P1: 64-bit */
```

```c
        uint8_t index = (uint8_t)__builtin_ctzll(mask);
```

`mask &= mask - 1u;` at `:1645` is unchanged.

### F-1 — `sequencer.c:1552–1563` — **Modify** (the declaration and its comment)

```c
/*
 * Scene-target step-automation restore bitmap (8 B normal SRAM1; S106 P1).
 *
 * What: one bit per Scene target-table entry, indexed by
 * sceneModTarget_indexFromId(). Why: Scene-target step values are runtime
 * overlays, so transport restore must know which retained values need to be
 * re-applied without serializing or dirtying them. S106 P1: 64 bits, the
 * full Scene block (the table holds up to 64 rows, SceneModTargets.c); the
 * 32-bit form lost indices 32..41. Lifetime: static until the next
 * restore/clear. Owner: Sequencer. Context: set and cleared in the
 * foreground drain and menu paths; no TIM3 access. Affiliates:
 * seq_applySceneAutomation(), seq_restoreAllSceneAutomation(),
 * seq_clearSceneAutomationDirtyFor(), seq_clearSceneAutomationBit(), and the
 * kind-specific Preset/InstrumentManager/GeneratorEngine runtime overlays.
 */
static uint64_t seq_scene_automation_dirty;
```

The zero assignments at `:1578` and `:1600` need no change.

### F-7 — host test `seq_scenemask` — **New file** `tools/dsp_test/modules/seq_scenemask.c` and a Makefile rule

**Extraction** (verified: `extract.py` finds each selector):

```make
# S106 P1: the 64-bit Scene restore bitmap (F1). Break: the 32-bit shift must
# fail SM-1.
seq_scenemask: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_clearSceneAutomationBit --func seq_markSceneAutomationBit \
	  --out $(GEN)/seq_scenemask_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/seq_scenemask.c -o build/seq_scenemask -lm
	./build/seq_scenemask
	mkdir -p build/break_scenemask
	sed 's/seq_scene_automation_dirty |= (1ull << index);/seq_scene_automation_dirty |= (uint32_t)(1u << index);/' \
	  $(GEN)/seq_scenemask_funcs.c > build/break_scenemask/seq_scenemask_funcs.c
	@grep -q '(uint32_t)(1u << index)' build/break_scenemask/seq_scenemask_funcs.c || \
	  { echo "seq_scenemask_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_scenemask $(HOSTFLAGS) modules/seq_scenemask.c \
	  -o build/seq_scenemask_break -lm
	@if ./build/seq_scenemask_break >/dev/null 2>&1; then \
	  echo "seq_scenemask_break: FAILED (the 32-bit shift was not caught)"; \
	  exit 1; else echo "seq_scenemask_break: caught (SM-1 fails as expected)"; fi
```

Add `seq_scenemask` to the `all:` list (`tools/dsp_test/Makefile:66`).

**The test file** owns the one static the functions touch, then includes the extracted
text:

```c
#include <stdint.h>
#include <stdio.h>
static uint64_t seq_scene_automation_dirty;    /* the sequencer.c static */
#include "seq_scenemask_funcs.c"
```

The index is read through a `volatile uint8_t`, so the shift happens at run time, as
in the firmware.

**Laws:**
- **SM-1:** from 0, mark 41 then 62: the mask is exactly `(1ull << 41) | (1ull << 62)`.
- **SM-2:** then clear 41: the mask is exactly `1ull << 62`.
- **SM-3:** mark 64 and clear 64 leave the mask unchanged.
- **SM-4:** marking each index 0..63 in turn gives all 64 bits, popcount 64.

The break build's 32-bit shift sets bit 9 for index 41 (a 5-bit shift count on both
x86-64 and arm64), so SM-1 fails.

---

## 2. Scene targets: shuffle out, 28 generator lanes in (G5, G7)

### T-1 — `Core/Bank/Scene/SceneModTargets.h:63` — **Modify** (append a kind)

Anchor: `    SCENE_MOD_TARGET_KIND_TRACK_SHUFFLE` (the last enumerator)

```c
    SCENE_MOD_TARGET_KIND_TRACK_SHUFFLE,
    /*
     * Generator lane (S106 P1).
     *
     * What: one 7-bit automatable lane of the generator on track
     * `voice_slot` (0..6); `param` is the lane 0..3. A lane is a packed byte:
     * the track's generator type decides which fields its bits hold
     * (GeneratorEngine.h gen_field_desc_t). Why: generators have four
     * step-automatable, morphable parameters per track (S106 P1 plan G5);
     * the Scene target namespace is Scene-wide, so a lane may be automated
     * from any track's steps, exactly as `3ln` names track 3.
     * Uses: USE_AUTOMATION only (no velocity, no LFO). TRACK_SHUFFLE stays in
     * the enum after shuffle lost its rows, so no enumerator value moves (the
     * value is never stored).
     * Affiliates: SceneModTargets.c rows 35..62, seq_applySceneAutomation(),
     * gen_setStepOverride(), menuGenerator.c.
     */
    SCENE_MOD_TARGET_KIND_GEN_LANE
```

### T-2 — `SceneModTargets.h` — **Modify** (the descriptor struct: append `param`)

Anchor: `    const char *short_name;` followed by `} scene_mod_target_descriptor_t;`

```c
    const char *short_name;
    /*
     * Sub-index within the kind (S106 P1): the lane 0..3 of a
     * SCENE_MOD_TARGET_KIND_GEN_LANE row; 0 for every other kind. Appended
     * last so the positional initialisers of the existing rows (which stop at
     * short_name) leave it zero.
     */
    uint8_t param;
} scene_mod_target_descriptor_t;
```

### T-3 — `SceneModTargets.h` after the `sceneModTarget_slot6DecayId()` prototype (`:148`) — **Add**

```c
/*
 * Resolve the Scene target ID of one generator lane (S106 P1).
 *
 * Inputs: track 0..6, lane 0..3. Output: the canonical ID (1g1 = 419 ..
 * 7g4 = 446 today) found by kind/track/lane, so callers do not depend on
 * table order; INSTRUMENT_PARAM_INVALID for an invalid track or lane.
 * Clients: menuGenerator.c (held-step writes, underline search, field
 * Learn), the commit job, MIDI Learn.
 */
uint16_t sceneModTarget_genLaneId(uint8_t track, uint8_t lane);
```

### T-4 — `Core/Bank/Scene/SceneModTargets.c:115–163` — **Modify** (shuffle rows out, lane rows in)

Replace the comment at `:115–121` (anchor `S078 §5.5: per-track step-automation targets`)
with the block below. Keep rows `:122–149` (IDs 21..34, length and scale). Remove the
seven shuffle rows `:150–163` (from
`{ SCENE_MOD_TARGET_ID(35u), SCENE_MOD_TARGET_KIND_TRACK_SHUFFLE, 0u,` to the
`"7 Shuf", "7sh" },` row) and put the lane rows in their place.

```c
    /*
     * S078 §5.5: per-track step-automation targets for the morphable timing
     * parameters. IDs 405..411 are length and 412..418 scale; voice_slot
     * carries the track index for seq_applySceneAutomation(). Only the
     * automation flag is offered: these are pattern-timing values, not
     * velocity/LFO modulation destinations.
     * S106 P1: shuffle is no longer step-automatable (its Morph endpoint and
     * menu edit stay); its seven rows (IDs 419..425) are removed to make room
     * for the generator lanes below. No migration: a stored entry with one of
     * those IDs now addresses the lane that took the ID.
     */
```

The lane rows, after the `"7 Scale", "7sc" },` row:

```c
    /*
     * Generator lanes (S106 P1; IDs 419..446, indices 35..62).
     *
     * What: four 7-bit lanes per track, grouped by track (1g1..1g4, 2g1 ..
     * 7g4). voice_slot = the track whose generator the lane drives; param =
     * the lane. Range 0..127: the type packs its fields into the byte, so the
     * full range is meaningful. Only USE_AUTOMATION is set (plan G5: step
     * automation and Morph, no LFO, no velocity). Why grouped by track: the
     * automation picker walks this table in order, so one track's four lanes
     * sit together. 63 rows leave one ID of the 64-ID block free (FQ12).
     * Affiliates: sceneModTarget_genLaneId(), SCENE_MOD_TARGET_KIND_GEN_LANE.
     */
#define SCENE_GEN_LANE_ROW(index_, track_, lane_, long_, short_) \
    { SCENE_MOD_TARGET_ID(index_), SCENE_MOD_TARGET_KIND_GEN_LANE, (track_), \
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", long_, short_, \
      (lane_) }
    SCENE_GEN_LANE_ROW(35u, 0u, 0u, "1 Gen 1", "1g1"),
    SCENE_GEN_LANE_ROW(36u, 0u, 1u, "1 Gen 2", "1g2"),
    SCENE_GEN_LANE_ROW(37u, 0u, 2u, "1 Gen 3", "1g3"),
    SCENE_GEN_LANE_ROW(38u, 0u, 3u, "1 Gen 4", "1g4"),
    SCENE_GEN_LANE_ROW(39u, 1u, 0u, "2 Gen 1", "2g1"),
    SCENE_GEN_LANE_ROW(40u, 1u, 1u, "2 Gen 2", "2g2"),
    SCENE_GEN_LANE_ROW(41u, 1u, 2u, "2 Gen 3", "2g3"),
    SCENE_GEN_LANE_ROW(42u, 1u, 3u, "2 Gen 4", "2g4"),
    SCENE_GEN_LANE_ROW(43u, 2u, 0u, "3 Gen 1", "3g1"),
    SCENE_GEN_LANE_ROW(44u, 2u, 1u, "3 Gen 2", "3g2"),
    SCENE_GEN_LANE_ROW(45u, 2u, 2u, "3 Gen 3", "3g3"),
    SCENE_GEN_LANE_ROW(46u, 2u, 3u, "3 Gen 4", "3g4"),
    SCENE_GEN_LANE_ROW(47u, 3u, 0u, "4 Gen 1", "4g1"),
    SCENE_GEN_LANE_ROW(48u, 3u, 1u, "4 Gen 2", "4g2"),
    SCENE_GEN_LANE_ROW(49u, 3u, 2u, "4 Gen 3", "4g3"),
    SCENE_GEN_LANE_ROW(50u, 3u, 3u, "4 Gen 4", "4g4"),
    SCENE_GEN_LANE_ROW(51u, 4u, 0u, "5 Gen 1", "5g1"),
    SCENE_GEN_LANE_ROW(52u, 4u, 1u, "5 Gen 2", "5g2"),
    SCENE_GEN_LANE_ROW(53u, 4u, 2u, "5 Gen 3", "5g3"),
    SCENE_GEN_LANE_ROW(54u, 4u, 3u, "5 Gen 4", "5g4"),
    SCENE_GEN_LANE_ROW(55u, 5u, 0u, "6 Gen 1", "6g1"),
    SCENE_GEN_LANE_ROW(56u, 5u, 1u, "6 Gen 2", "6g2"),
    SCENE_GEN_LANE_ROW(57u, 5u, 2u, "6 Gen 3", "6g3"),
    SCENE_GEN_LANE_ROW(58u, 5u, 3u, "6 Gen 4", "6g4"),
    SCENE_GEN_LANE_ROW(59u, 6u, 0u, "7 Gen 1", "7g1"),
    SCENE_GEN_LANE_ROW(60u, 6u, 1u, "7 Gen 2", "7g2"),
    SCENE_GEN_LANE_ROW(61u, 6u, 2u, "7 Gen 3", "7g3"),
    SCENE_GEN_LANE_ROW(62u, 6u, 3u, "7 Gen 4", "7g4"),
#undef SCENE_GEN_LANE_ROW
```

The `:167` assert (`<= 64u`) is unchanged and now holds at 63. Add one assert after it:

```c
/* S106 P1: 42 rows - 7 shuffle + 28 generator lanes. */
_Static_assert(SCENE_MOD_TARGET_COUNT == 63u,
               "Scene target table: 35 base rows + 28 generator lanes");
```

### T-5 — `SceneModTargets.c` after `sceneModTarget_slot6DecayId()` (ends `:298`) — **Add**

```c
/*
 * Resolve one generator lane's Scene target ID (S106 P1).
 *
 * What: finds the GEN_LANE row whose voice_slot is `track` and param is
 * `lane`. Why: callers (menuGenerator, the commit job, MIDI Learn) must not
 * hard-code row numbers. Inputs: track 0..6, lane 0..3. Output: the
 * canonical ID or INSTRUMENT_PARAM_INVALID. Cost: one walk of 63 rows;
 * foreground only.
 */
uint16_t sceneModTarget_genLaneId(uint8_t track, uint8_t lane)
{
    uint8_t i;

    for (i = 0u; i < SCENE_MOD_TARGET_COUNT; i++)
        if (scene_mod_targets[i].kind == SCENE_MOD_TARGET_KIND_GEN_LANE &&
            scene_mod_targets[i].voice_slot == track &&
            scene_mod_targets[i].param == lane)
            return scene_mod_targets[i].id;
    return INSTRUMENT_PARAM_INVALID;
}
```

### T-6 — `Core/Sequencer/sequencer.c:4134–4176` — **Modify** (`seq_applySceneAutomation()`: shuffle out, lane in)

Replace the three-kind `TRACK_LENGTH/SCALE/SHUFFLE` case with:

```c
	case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
	case SCENE_MOD_TARGET_KIND_TRACK_SCALE: {
		/*
		 * Per-track timing step automation (S078 §5.5; S106 P1: length and
		 * scale only - shuffle lost its step targets).
		 *
		 * What: routes the 7-bit Pattern value to a runtime-only overlay for
		 * the target track's length or scale. Why: the overlay is consumed by
		 * the effective track getters, so step automation changes playback
		 * without overwriting the retained Pattern Normal values or raising a
		 * Pattern dirty bit. Inputs: descriptor->voice_slot carries the track
		 * index. Outputs: presetMorph overlay set; the effective cache is
		 * written so the next DDA tick plays it (S078 §5.10).
		 * Affiliates: presetMorph_setTrackParamStepOverride(),
		 * seq_restoreAllSceneAutomation() (the transport clear).
		 */
		const presetMorph_trackParam_t param =
			(descriptor->kind == SCENE_MOD_TARGET_KIND_TRACK_LENGTH)
			? PRESETMORPH_TRACK_LENGTH : PRESETMORPH_TRACK_SCALE;

		if (descriptor->voice_slot >= NUM_TRACKS)
			return 0u;
		presetMorph_setTrackParamStepOverride(descriptor->voice_slot,
		                                      param, value);
		if (param == PRESETMORPH_TRACK_LENGTH)
			seq_effectiveTrackLength[descriptor->voice_slot] = value;
		else
			seq_effectiveTrackScale[descriptor->voice_slot] = value;
		break; }
	case SCENE_MOD_TARGET_KIND_GEN_LANE:
		/*
		 * Generator lane step automation (S106 P1).
		 *
		 * What: hands the 7-bit packed lane to GeneratorEngine as the lane's
		 * step overlay. Why: the overlay takes precedence over Normal/Morph
		 * for that lane until the transport or a Pattern restore clears it,
		 * the same contract as the track timing overlays above; the engine's
		 * service sees the new effective lane and rebuilds the store (plan
		 * §4.3; it may play stale until then, G11). Inputs:
		 * descriptor->voice_slot (track), descriptor->param (lane 0..3).
		 * Outputs: gen_setStepOverride(); the restore bit set below.
		 * Context: foreground drain (seq_drainPendingAutomationTo()).
		 * Affiliates: gen_clearAllStepOverrides() in
		 * seq_restoreAllSceneAutomation().
		 */
		if (descriptor->voice_slot >= NUM_TRACKS || descriptor->param > 3u)
			return 0u;
		gen_setStepOverride(descriptor->voice_slot, descriptor->param, value);
		break;
```

Add `#include "GeneratorEngine.h"` to the include block, after `#include "SceneModTargets.h"`
(`:63`).

### T-7 — `sequencer.c:1659–1665` — **Modify** (`seq_clearSceneAutomationDirtyFor()`)

```c
            case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
            case SCENE_MOD_TARGET_KIND_TRACK_SCALE:
            /* S106 P1: a generator lane belongs to its track like the timing
             * targets: a kept track keeps its lane restore duty. */
            case SCENE_MOD_TARGET_KIND_GEN_LANE:
                if (descriptor->voice_slot < NUM_TRACKS)
                    drop = (uint8_t)((track_mask >> descriptor->voice_slot) &
                                     1u);
                break;
```

### T-8 — `sequencer.c:1796` and `:1830–1834` — **Modify** (`seq_restoreAllSceneAutomation()`)

After `presetMorph_clearAllTrackParamStepOverrides();` (`:1796`) **Add**:

```c
    /*
     * S106 P1: drop every generator lane overlay before the retained pass,
     * for the same reason as the track timing overlays: the engine reads the
     * overlays directly when it computes effective lanes. Each cleared lane
     * requests a rebuild of its track (gen_clearAllStepOverrides()).
     */
    gen_clearAllStepOverrides();
```

In the `switch`, replace the timing cases (`:1832–1834`):

```c
            /* S078 §5.5 / S106 P1: track timing and generator lane overlays
             * are cleared above. */
            case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
            case SCENE_MOD_TARGET_KIND_TRACK_SCALE:
            case SCENE_MOD_TARGET_KIND_GEN_LANE:
```

### T-9 — `Core/Menu/menu.c` — **Modify** (the shuffle sites)

**(a) `:2559–2568` `va_seqTrackSearchBit()`**: remove the shuffle case.

```c
    switch (descriptor->kind) {
    case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
        return VA_SEARCH_SCENE_TRACK_BIT(0u);
    case SCENE_MOD_TARGET_KIND_TRACK_SCALE:
        return VA_SEARCH_SCENE_TRACK_BIT(1u);
    /* S106 P1: shuffle (cell 2) has no step target any more. */
    default:
        return 0u;
    }
```

**(b) `:4353–4370` `menu_seqCellToTrackTarget()`**: cell 2 is no longer automatable.

```c
    /*
     * S106 P1: only length (cell 0) and scale (cell 1) have step targets;
     * shuffle's seven Scene targets were removed to make room for the
     * generator lanes (plan G7). Cell 2 therefore resolves to invalid, which
     * every caller (held-step writes, search, LEDs, pot clear, MIDI target)
     * treats as "not automatable".
     */
    switch (cell_position) {
    case 0u: base = INSTRUMENT_VOICE_ID_COUNT + 21u; break; /* length */
    case 1u: base = INSTRUMENT_VOICE_ID_COUNT + 28u; break; /* scale  */
    default: return INSTRUMENT_PARAM_INVALID;
    }
    id = (instrument_param_id_t)(base + track);
    descriptor = sceneModTarget_descriptor(id);
    if (!descriptor || descriptor->voice_slot != track)
        return INSTRUMENT_PARAM_INVALID;
    if ((cell_position == 0u &&
         descriptor->kind != SCENE_MOD_TARGET_KIND_TRACK_LENGTH) ||
        (cell_position == 1u &&
         descriptor->kind != SCENE_MOD_TARGET_KIND_TRACK_SCALE))
        return INSTRUMENT_PARAM_INVALID;
    return id;
```

**(c) `:5964–5996` `menu_commitTrackTimingTarget()`**: shuffle is no longer reached.
Header comment:

```c
/*
 * Track timing target from MIDI (S083 C2; plan 3.5 Scene targets; S106 P1:
 * length and scale only).
 *
 * What: writes length or scale of track `d->voice_slot` in the active Scene
 * (Pattern data: never fanned out, edit-mask rule), clears that track's step
 * override and Scene automation bit like a STEP menu edit (S081 5.2), and
 * refreshes the STEP mirrors when that track and Scene are on screen. Inputs:
 * descriptor (LENGTH or SCALE kind), 7-bit value. Output: 1.
 */
```

The `switch (d->kind)` at `:5983–5996` becomes:

```c
    if (d->kind == SCENE_MOD_TARGET_KIND_TRACK_LENGTH) {
        pat_setTrackLength(scene, track, value);
        menu_clearTrackTimingOverrideFor(track, 0u, PRESETMORPH_TRACK_LENGTH);
    } else {
        pat_setTrackScale(scene, track, value);
        menu_clearTrackTimingOverrideFor(track, 1u, PRESETMORPH_TRACK_SCALE);
    }
```

**(d) `:6099–6103` `menu_commitTargetEdit()`**: remove shuffle and refuse a raw lane.

```c
        case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
        case SCENE_MOD_TARGET_KIND_TRACK_SCALE:
            (void)menu_commitTrackTimingTarget(d, value);
            break;
        /*
         * S106 P1: a generator lane is a packed byte of several fields, so a
         * raw MIDI write would move two fields at once. MIDI reaches a
         * generator only through field Learn rows (MidiLearn.c; plan FQ11),
         * never through the lane ID.
         */
        case SCENE_MOD_TARGET_KIND_GEN_LANE:
            return 0u;
```

Update the header line `:6019–6020` to "track len/scl through
menu_commitTrackTimingTarget() (S106 P1: shuffle has no target; a generator lane is
refused)".

**(e) `:17787–17795` `menu_cellMidiTarget()`**: comment only. The shuffle cell resolves
to invalid through (b).

```c
            /* STEP len/scl of the active track (cell positions 0/1). S106
             * P1: shuffle (cell 2) resolves to invalid, so it has no MIDI
             * address (no Learn, NRPN or TX). */
```

### T-10 — `Core/MIDI/MidiControl.c:134–145`, `:256–271` — **Modify**

`midiControl_targetOnChannel()`:

```c
		case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
		case SCENE_MOD_TARGET_KIND_TRACK_SCALE:
		/* S106 P1: a generator lane is per track like the timing targets;
		 * this decides whether a `v` field Learn row on a voice channel
		 * moves the lane's track (F50). */
		case SCENE_MOD_TARGET_KIND_GEN_LANE: {
```

`midiControl_targetValue7()`:

```c
		case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
		case SCENE_MOD_TARGET_KIND_TRACK_SCALE: {
			const pat_scene_region_t *r = pat_sceneRegion(scene_index);

			if (!r || slot >= NUM_TRACKS)
				return 0u;
			return (d->kind == SCENE_MOD_TARGET_KIND_TRACK_LENGTH)
			       ? (uint8_t)((r->track_length[slot] > 127u)
			                   ? 127u : r->track_length[slot])
			       : r->track_scale[slot];
		}
		/* S106 P1: a lane's retained Normal byte. */
		case SCENE_MOD_TARGET_KIND_GEN_LANE:
			return scene_getGenLane(scene_index, slot, d->param);
```

### T-11 — `Core/Sequencer/LiveRecord.c:666–674` — **Modify** (`liveRec_targetValue7()`)

```c
        case SCENE_MOD_TARGET_KIND_TRACK_SCALE: {
            const pat_scene_region_t *r = pat_sceneRegion(a);

            if (!r || slot >= NUM_TRACKS)
                return 0u;
            return r->track_scale[slot];
        }
        /*
         * S106 P1: a generator lane recorded in LATCH takes the origin Scene's
         * retained Normal lane byte, as every Scene target takes its retained
         * value (shuffle has no target any more).
         */
        case SCENE_MOD_TARGET_KIND_GEN_LANE:
            return scene_getGenLane(a, slot, d->param);
```

### T-12 — `Core/MIDI/MidiLearn.c:638–656` — **Modify** (refuse raw lane rows on load)

In the `scn` branch, after `if (i >= n) return 0u;` **Add**:

```c
		/*
		 * S106 P1: a generator lane is never Learnable as a raw byte (plan
		 * FQ11). A 4-field `scn` row naming a lane is refused; the 5-field
		 * form with a `<type>:<field>` token is the field row (below).
		 */
		if (sceneModTarget_descriptor(sceneModTarget_idFromIndex(i))->kind ==
		        SCENE_MOD_TARGET_KIND_GEN_LANE)
			return 0u;
```

The field-row form is M-28.

**Not changed, verified:**
- `presetMorphEngine.c/.h`: `PRESETMORPH_TRACK_SHUFFLE` keeps its overlay slot. Nothing
  sets it any more, and the Morph endpoint path (`presetMorph_getTrackEffectiveShuffle()`,
  `presetMorphEngine.c:1164`) is unchanged.
- `copyOps.c:399` and `menu.c:15068` iterate the table by count and pick the rows up.
- `InstrumentManager.c:1740` and `MidiLearn.c:115` use the index API and need no change.

### T-13 — host test `scene_targets` — **New file** `tools/dsp_test/modules/scene_targets.c` and a Makefile rule

**Extraction** (prototyped on the first run's tree: it compiles and gives 63 rows, no
shuffle row, `1g1` = 419, `7g4` = 446):

```make
# S106 P1: the Scene target table after shuffle out / 28 lanes in. Break: a
# swapped lane must fail ST-1.
scene_targets: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.h \
	  --macro INSTRUMENT_VOICE_ID_COUNT --macro INSTRUMENT_PARAM_INVALID \
	  --out $(GEN)/st_im.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneModTargets.h \
	  --typedef scene_mod_target_kind_t --typedef scene_mod_target_use_t \
	  --typedef scene_mod_target_descriptor_t --out $(GEN)/st_types.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneModTargets.c \
	  --macro SCENE_MOD_TARGET_BASE --macro SCENE_MOD_TARGET_ID \
	  --object scene_mod_targets --macro SCENE_MOD_TARGET_COUNT \
	  --func sceneModTarget_genLaneId --out $(GEN)/st_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/scene_targets.c -o build/scene_targets -lm
	./build/scene_targets
	mkdir -p build/break_targets
	sed 's/SCENE_GEN_LANE_ROW(36u, 0u, 1u,/SCENE_GEN_LANE_ROW(36u, 0u, 2u,/' \
	  $(GEN)/st_funcs.c > build/break_targets/st_funcs.c
	@grep -q 'SCENE_GEN_LANE_ROW(36u, 0u, 2u,' build/break_targets/st_funcs.c || \
	  { echo "scene_targets_break: sed did not apply"; exit 1; }
	cp $(GEN)/st_im.h $(GEN)/st_types.h build/break_targets/
	$(HOSTCC) -Ibuild/break_targets $(HOSTFLAGS) modules/scene_targets.c \
	  -o build/scene_targets_break -lm
	@if ./build/scene_targets_break >/dev/null 2>&1; then \
	  echo "scene_targets_break: FAILED (a swapped lane was not caught)"; \
	  exit 1; else echo "scene_targets_break: caught (ST-1 fails as expected)"; fi
```

**The test file's head.** `scene_mod_target_id_t` is a one-line `typedef` that the
extractor cannot reach (verified: `--typedef` reports it not found), so the test declares
it, as R2 allows:

```c
#include <stdint.h>
#include <stdio.h>
#include "st_im.h"
typedef uint16_t scene_mod_target_id_t;   /* SceneModTargets.h:7, not extractable */
#include "st_types.h"
#include "st_funcs.c"
```

**Laws:**
- **ST-1:** `SCENE_MOD_TARGET_COUNT == 63`. For every track t 0..6 and lane l 0..3,
  `sceneModTarget_genLaneId(t, l) == 419 + 4t + l`, and the row at index 35 + 4t + l has:
  - kind `GEN_LANE`;
  - `voice_slot` t and `param` l;
  - `min_value` 0 and `max_value` 127;
  - `use_flags == SCENE_MOD_TARGET_USE_AUTOMATION`.
- **ST-2:** no row has kind `SCENE_MOD_TARGET_KIND_TRACK_SHUFFLE`.
- **ST-3:** `genLaneId(7, 0)` and `genLaneId(0, 4)` are `INSTRUMENT_PARAM_INVALID`.
- **ST-4:** for every row i, `id == 384 + i`, so no earlier ID moved. Rows 0..34 keep
  `param` 0.

---

## 3. Scene settings, persistence, identity and copy

### S-1 — `Core/Bank/Scene/SceneData.h:284` — **Add** (four fields at the end of `scene_settings_t`, after `chain_next[]`)

Anchor: `    uint8_t chain_next[SCENE_CHAIN_SLOT_COUNT];`

```c
    /*
     * Per-track generators (S106 P1; plan §3.1).
     *
     * What: one generator per track, all Scene parameters:
     *  - gen_type[t]: bits 0..6 the type id (GEN_TYPE_OFF 0, GEN_TYPE_ARP 1,
     *    GeneratorEngine.h), bit 7 the type-independent `ato` switch (read
     *    the track's Pattern automation while the type is not off; plan G3);
     *  - gen_lane[t][4]: the four 7-bit automatable lanes, Normal. The type
     *    packs its fields into them (gen_field_desc_t);
     *  - gen_lane_morph[t][4]: their Morph endpoints, interpolated field by
     *    field at the slot's resolved Morph amount (track 7 on slot 6);
     *  - gen_fixed[t][4]: non-automatable parameters (the arp uses none).
     * Why: the type and its parameters are Scene parameters (plan G4); the
     * device-wide generator store is rebuilt from them and from the track's
     * Pattern (GeneratorEngine.c).
     * Writers: the scene_setGen*() setters only (AutoSave extension rule
     * below), except validated whole-Scene staging and Scene 17's copy.
     * Storage: sceneset.scg keys gen_type / gen_lane / gen_lane_morph /
     * gen_fixed; AutoSave Scene cells 76..166 (Autosave.h).
     * RAM: 91 B per Scene, 1,547 B across the 17 records (approved, S106 P1).
     * Affiliates: GeneratorEngine.c, menuGenerator.c, presetManager.c
     * identity lists (PRESET_TRACK_SETTINGS_*), copyClearService.c track paste.
     */
    uint8_t gen_type[NUM_TRACKS];
    uint8_t gen_lane[NUM_TRACKS][4];
    uint8_t gen_lane_morph[NUM_TRACKS][4];
    uint8_t gen_fixed[NUM_TRACKS][4];
```

The trailing "Autosave extension rule" comment stays after the new fields.

### S-2 — `SceneData.h:625` — **Add** (prototypes after `scene_getTrackMorphShuffle()`)

```c
/*
 * Per-track generator settings (S106 P1).
 *
 * What: store or read one track's generator type, its `ato` switch, its
 * four lanes (Normal and Morph) and its four fixed parameters. Setters clamp
 * (type to GEN_TYPE_COUNT - 1, ato to 0/1, lanes and fixed bytes to 0..127),
 * commit through scene_storeParameterByte() (one AutoSave cell + the
 * card-clean bit each) and then tell GeneratorEngine
 * (gen_sceneSettingChanged()), which requests a rebuild when the Scene is the
 * track's played Scene. scene_setGenType() keeps the ato bit; it does not
 * reset the lanes (menuGenerator.c does that on a type change, plan Q6).
 * Getters return 0 (off, lane 0) for an invalid Scene/track/lane and are
 * single-byte reads, safe in TIM3.
 * Inputs: Scene 0..16, track 0..6, lane/index 0..3, value. Clients:
 * menuGenerator.c, the AutoSave restore, scene_commitSettings(), the commit
 * job, copyClearService.c track paste.
 */
void scene_setGenType(uint8_t scene_index, uint8_t track, uint8_t type);
uint8_t scene_getGenType(uint8_t scene_index, uint8_t track);
void scene_setGenAto(uint8_t scene_index, uint8_t track, uint8_t on);
uint8_t scene_getGenAto(uint8_t scene_index, uint8_t track);
void scene_setGenLane(uint8_t scene_index, uint8_t track, uint8_t lane,
                      uint8_t value);
uint8_t scene_getGenLane(uint8_t scene_index, uint8_t track, uint8_t lane);
void scene_setGenLaneMorph(uint8_t scene_index, uint8_t track, uint8_t lane,
                           uint8_t value);
uint8_t scene_getGenLaneMorph(uint8_t scene_index, uint8_t track,
                              uint8_t lane);
void scene_setGenFixed(uint8_t scene_index, uint8_t track, uint8_t index,
                       uint8_t value);
uint8_t scene_getGenFixed(uint8_t scene_index, uint8_t track, uint8_t index);
```

### S-3 — `Core/Bank/Scene/SceneData.c:1109` — **Add** (after `scene_getTrackMorphShuffle()`)

Add `#include "GeneratorEngine.h"` to the include block.

```c
/*
 * Per-track generator settings (S106 P1; contract in SceneData.h).
 *
 * What: change-aware setters and plain getters for gen_type (with the ato
 * bit), gen_lane, gen_lane_morph and gen_fixed. Each setter commits one
 * byte through scene_storeParameterByte() with its AutoSave cell
 * (AUTOSAVE_SCENE_PARAM_GEN_*_BASE + index) and then calls
 * gen_sceneSettingChanged(scene, track): the engine refreshes its TIM3 masks
 * and requests a rebuild only when `scene` is the track's played Scene.
 * Why: the AutoSave extension rule (one named index, one getter branch, one
 * change-aware setter per retained byte) and the rebuild trigger of plan
 * G9 ("a generator parameter change") from one place.
 * Context: foreground. The getters are single-byte reads.
 */
static uint8_t scene_genTrackValid(uint8_t track, uint8_t index)
{
    return (uint8_t)(track < NUM_TRACKS && index < 4u);
}

void scene_setGenType(uint8_t scene_index, uint8_t track, uint8_t type)
{
    scene_t *scene = scene_get(scene_index);
    uint8_t value;

    if (!scene || track >= NUM_TRACKS)
        return;
    if ((type & GEN_TYPE_MASK) >= GEN_TYPE_COUNT)
        type = GEN_TYPE_OFF;
    value = (uint8_t)((scene->settings.gen_type[track] & GEN_ATO_BIT) |
                      (type & GEN_TYPE_MASK));
    scene_storeParameterByte(
        scene_index, &scene->settings.gen_type[track],
        (uint8_t)(AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE + track), value);
    gen_sceneSettingChanged(scene_index, track);
}

uint8_t scene_getGenType(uint8_t scene_index, uint8_t track)
{
    const scene_t *scene = scene_getConst(scene_index);
    uint8_t type;

    if (!scene || track >= NUM_TRACKS)
        return GEN_TYPE_OFF;
    type = (uint8_t)(scene->settings.gen_type[track] & GEN_TYPE_MASK);
    return (type < GEN_TYPE_COUNT) ? type : (uint8_t)GEN_TYPE_OFF;
}

void scene_setGenAto(uint8_t scene_index, uint8_t track, uint8_t on)
{
    scene_t *scene = scene_get(scene_index);

    if (!scene || track >= NUM_TRACKS)
        return;
    scene_storeParameterByte(
        scene_index, &scene->settings.gen_type[track],
        (uint8_t)(AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE + track),
        (uint8_t)((scene->settings.gen_type[track] & GEN_TYPE_MASK) |
                  (on ? GEN_ATO_BIT : 0u)));
    gen_sceneSettingChanged(scene_index, track);
}

uint8_t scene_getGenAto(uint8_t scene_index, uint8_t track)
{
    const scene_t *scene = scene_getConst(scene_index);

    if (!scene || track >= NUM_TRACKS)
        return 0u;
    return (uint8_t)((scene->settings.gen_type[track] & GEN_ATO_BIT) != 0u);
}

void scene_setGenLane(uint8_t scene_index, uint8_t track, uint8_t lane,
                      uint8_t value)
{
    scene_t *scene = scene_get(scene_index);

    if (!scene || !scene_genTrackValid(track, lane))
        return;
    scene_storeParameterByte(
        scene_index, &scene->settings.gen_lane[track][lane],
        (uint8_t)(AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE + track * 4u + lane),
        (uint8_t)(value & 0x7Fu));
    gen_sceneSettingChanged(scene_index, track);
}

uint8_t scene_getGenLane(uint8_t scene_index, uint8_t track, uint8_t lane)
{
    const scene_t *scene = scene_getConst(scene_index);

    if (!scene || !scene_genTrackValid(track, lane))
        return 0u;
    return scene->settings.gen_lane[track][lane];
}

void scene_setGenLaneMorph(uint8_t scene_index, uint8_t track, uint8_t lane,
                           uint8_t value)
{
    scene_t *scene = scene_get(scene_index);

    if (!scene || !scene_genTrackValid(track, lane))
        return;
    scene_storeParameterByte(
        scene_index, &scene->settings.gen_lane_morph[track][lane],
        (uint8_t)(AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE + track * 4u + lane),
        (uint8_t)(value & 0x7Fu));
    gen_sceneSettingChanged(scene_index, track);
}

uint8_t scene_getGenLaneMorph(uint8_t scene_index, uint8_t track,
                              uint8_t lane)
{
    const scene_t *scene = scene_getConst(scene_index);

    if (!scene || !scene_genTrackValid(track, lane))
        return 0u;
    return scene->settings.gen_lane_morph[track][lane];
}

void scene_setGenFixed(uint8_t scene_index, uint8_t track, uint8_t index,
                       uint8_t value)
{
    scene_t *scene = scene_get(scene_index);

    if (!scene || !scene_genTrackValid(track, index))
        return;
    scene_storeParameterByte(
        scene_index, &scene->settings.gen_fixed[track][index],
        (uint8_t)(AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE + track * 4u + index),
        (uint8_t)(value & 0x7Fu));
    gen_sceneSettingChanged(scene_index, track);
}

uint8_t scene_getGenFixed(uint8_t scene_index, uint8_t track, uint8_t index)
{
    const scene_t *scene = scene_getConst(scene_index);

    if (!scene || !scene_genTrackValid(track, index))
        return 0u;
    return scene->settings.gen_fixed[track][index];
}
```

### S-4 — `SceneData.c:1196–1211` — **Modify** (`scene_settingsDefaults()`: comment only)

After the track-Morph default block (inside the `for` loop), add:

```c
        /*
         * S106 P1: the generator fields stay zero from the memset above:
         * type off, ato off, lanes/fixed 0. `off` has no fields, so zero is
         * its whole default; a type's own defaults are applied when the type
         * is chosen (menuGenerator.c, gen_typeDefaults()).
         */
```

### S-5 — `SceneData.c:1237–1245` — **Modify** (`scene_commitSettings()`: carry the generator fields)

Inside the per-track loop, after the three `scene_setTrackMorph*()` calls:

```c
        /*
         * S106 P1: copy/clear carry the track's generator (plan Q10a): the
         * type and ato byte, the four lanes, their Morph endpoints and the
         * fixed bytes, each through its change-aware setter.
         */
        {
            uint8_t k;

            scene_setGenType(scene_index, i,
                             (uint8_t)(image.gen_type[i] & GEN_TYPE_MASK));
            scene_setGenAto(scene_index, i,
                            (uint8_t)((image.gen_type[i] & GEN_ATO_BIT) != 0u));
            for (k = 0u; k < 4u; k++) {
                scene_setGenLane(scene_index, i, k, image.gen_lane[i][k]);
                scene_setGenLaneMorph(scene_index, i, k,
                                      image.gen_lane_morph[i][k]);
                scene_setGenFixed(scene_index, i, k, image.gen_fixed[i][k]);
            }
        }
```

### S-6 — `Core/Bank/Scene/Autosave.h:48` — **Modify** (format version)

```c
/*
 * S106 P1: 3 -> 4. The Scene/Effect boundary inside each Scene section moved
 * (AUTOSAVE_SCENE_PARAMETER_ALLOC_BYTES 118 -> 182, AUTOSAVE_EFFECT_OFFSET
 * 128 -> 192) to fit the 91 generator cells. A version-3 record would be
 * misread, so the reader rejects it and builds a fresh baseline (no
 * migration, binding). The record and payload sizes are unchanged.
 */
#define AUTOSAVE_HEADER_FORMAT_VERSION        4u
```

### S-7 — `Autosave.h:64` — **Modify** (Effect section size)

```c
/* S106 P1: 512 -> 448; the Scene parameter allocation took 64 bytes. The
 * Effect's live bytes end at relative 432 (419 parameters + source). */
#define AUTOSAVE_EFFECT_SECTION_BYTES       448u
```

### S-8 — `Autosave.h:176–197` — **Modify** (the Scene geometry block)

The comment block at `:176–187` becomes:

```c
/*
 * One Scene's relative regions and explicit parameter allocation.
 *
 * Scene source occupies bytes 8..9; parameters occupy bytes 10..191 (S106 P1:
 * was 10..127), of which indices 0..166 exist (40 = Effect Morph amount,
 * Session 072; 41..44 = the bus compressor's cmp/cam/ctm/csc, S074; 76..166
 * the generators, S106 P1). The Effect region (192..639; was 128..639) holds a
 * 3-byte type token, an 8-byte name, and 419 live parameter bytes from
 * Effect-relative offset 11, then the 2-byte source at 430..431. Kit begins
 * at 640 (unchanged): source at 8..9, parameters at 10..127, then six
 * 192-byte Instruments, ending at 1,920.
 */
```

and the constants:

```c
#define AUTOSAVE_SCENE_PARAMETER_ALLOC_BYTES  182u  /* S106 P1: was 118 */
#define AUTOSAVE_SCENE_PARAMETER_LIVE_BYTES   167u  /* S106 P1: +91 generator cells (76..166) */
#define AUTOSAVE_EFFECT_OFFSET                192u  /* S106 P1: was 128 */
```

and (`:197`):

```c
#define AUTOSAVE_EFFECT_PARAMETER_ALLOC_BYTES  437u  /* S106 P1: was 501 */
```

`AUTOSAVE_KIT_OFFSET 640u` is unchanged. The asserts at `:361–379` then hold:
- 10 + 182 = 192;
- 192 + 448 = 640;
- 11 + 437 = 448;
- 419 ≤ 437;
- source at 430;
- 432 ≤ 448.

### S-9 — `Autosave.h:275–277` — **Modify** (enum: the generator groups)

```c
    AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE = 72,
    AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE = 74,
    /*
     * S106 P1: per-track generators, appended after the chain cells:
     * gen_type (with the ato bit) 76..82, gen_lane 83..110 (track * 4 +
     * lane), gen_lane_morph 111..138, gen_fixed 139..166. They need the
     * enlarged 182-byte Scene allocation and AutoSave format version 4.
     * Owner: scene_setGen*() (SceneData.c).
     */
    AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE = 76,
    AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE = 83,
    AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE = 111,
    AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE = 139,
    AUTOSAVE_SCENE_PARAM_COUNT = 167
```

### S-10 — `Core/Bank/Scene/Autosave.c:121–124` — **Modify** (the closing group asserts)

```c
_Static_assert(AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE -
                   AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE ==
                   SCENE_CHAIN_SLOT_COUNT,
               "Scene chain next group must cover both slots");
/* S106 P1: the generator groups close the live cells. */
_Static_assert(AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE -
                   AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE == NUM_TRACKS,
               "Scene generator type group must cover every track");
_Static_assert(AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE -
                   AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE == NUM_TRACKS * 4u,
               "Scene generator lane group must cover 7 x 4 lanes");
_Static_assert(AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE -
                   AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE == NUM_TRACKS * 4u,
               "Scene generator lane Morph group must cover 7 x 4 lanes");
_Static_assert(AUTOSAVE_SCENE_PARAM_COUNT -
                   AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE == NUM_TRACKS * 4u,
               "Scene generator fixed group must cover 7 x 4 bytes");
```

### S-11 — `Autosave.c:1081–1089` — **Modify** (`autosave_getSceneParameter()`: the tail)

```c
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE) {
        /* Indices 72..73 are the S080 Scene chain conditions. */
        *value = scene->settings.chain_condition[
            parameter_index - AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE) {
        /* Indices 74..75 are the S080 Scene chain next-scene values. */
        *value = scene->settings.chain_next[
            parameter_index - AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE) {
        /* S106 P1: indices 76..82, the generator type + ato byte. */
        *value = scene->settings.gen_type[
            parameter_index - AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE) {
        /* S106 P1: indices 83..110, the lanes (track * 4 + lane). */
        const uint8_t k = (uint8_t)(parameter_index -
                                    AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE);
        *value = scene->settings.gen_lane[k >> 2u][k & 3u];
    } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE) {
        /* S106 P1: indices 111..138, the lane Morph endpoints. */
        const uint8_t k = (uint8_t)(parameter_index -
                                    AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE);
        *value = scene->settings.gen_lane_morph[k >> 2u][k & 3u];
    } else {
        /* S106 P1: indices 139..166, the fixed parameters. */
        const uint8_t k = (uint8_t)(parameter_index -
                                    AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE);
        *value = scene->settings.gen_fixed[k >> 2u][k & 3u];
    }
    return 1u;
```

The guard at the top of the function (`Autosave.c:1026–1028`,
`parameter_index >= AUTOSAVE_SCENE_PARAM_COUNT` returns 0) bounds the last branch.
`autosave_applyScenePayload()` loops to the same constant (`:1514–1515`).

### S-12 — `Autosave.c:1632–1639` — **Modify** (`autosave_applyScenePayload()`: the tail)

```c
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE) {
            /* Indices 74..75 restore the S080 chain next-scene values. */
            scene_setChainNext(
                scene_index,
                (uint8_t)(parameter_index -
                          AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE),
                value);
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE) {
            /*
             * S106 P1: indices 76..82 restore the generator type + ato byte
             * through the clamping setters (an unknown type restores off).
             */
            const uint8_t t = (uint8_t)(parameter_index -
                                        AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE);

            scene_setGenType(scene_index, t, (uint8_t)(value & GEN_TYPE_MASK));
            scene_setGenAto(scene_index, t,
                            (uint8_t)((value & GEN_ATO_BIT) != 0u));
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE) {
            const uint8_t k = (uint8_t)(parameter_index -
                                        AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE);

            scene_setGenLane(scene_index, (uint8_t)(k >> 2u),
                             (uint8_t)(k & 3u), value);
        } else if (parameter_index < AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE) {
            const uint8_t k = (uint8_t)(parameter_index -
                                        AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE);

            scene_setGenLaneMorph(scene_index, (uint8_t)(k >> 2u),
                                  (uint8_t)(k & 3u), value);
        } else {
            const uint8_t k = (uint8_t)(parameter_index -
                                        AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE);

            scene_setGenFixed(scene_index, (uint8_t)(k >> 2u),
                              (uint8_t)(k & 3u), value);
        }
```

Add `#include "GeneratorEngine.h"` (for `GEN_TYPE_MASK`/`GEN_ATO_BIT`) to `Autosave.c`.

### S-13 — `Core/Hardware/SD/filesystem.c:19159–19164` — **Modify** (`filesystem_nextScenesetLine()`: four lines)

```c
    case 19u:
        return filesystem_formatAssignmentCsvU8Line(
            dst, cap, "chain_next", scene->settings.chain_next,
            SCENE_CHAIN_SLOT_COUNT);
    /*
     * S106 P1: the generator lines, appended after the chain so no earlier
     * writer line moves: gen_type (7 values, bit 7 = ato), gen_lane and
     * gen_lane_morph (28 values each, track-major), gen_fixed (28). The
     * longest line is 127 characters, under FS_TEXT_LINE_MAX (160). Parser:
     * storageTypes.c, the gen_* keys.
     */
    case 20u:
        return filesystem_formatAssignmentCsvU8Line(
            dst, cap, "gen_type", scene->settings.gen_type, NUM_TRACKS);
    case 21u:
        return filesystem_formatAssignmentCsvU8Line(
            dst, cap, "gen_lane", &scene->settings.gen_lane[0][0],
            (uint8_t)(NUM_TRACKS * 4u));
    case 22u:
        return filesystem_formatAssignmentCsvU8Line(
            dst, cap, "gen_lane_morph", &scene->settings.gen_lane_morph[0][0],
            (uint8_t)(NUM_TRACKS * 4u));
    case 23u:
        return filesystem_formatAssignmentCsvU8Line(
            dst, cap, "gen_fixed", &scene->settings.gen_fixed[0][0],
            (uint8_t)(NUM_TRACKS * 4u));
    default:
        return 0u;
```

### S-14 — `filesystem.c:18490–18494` — **Modify** (`filesystem_initSceneStage()`: comment only)

After the track-Morph default loop:

```c
    /*
     * S106 P1: the staged generator fields stay zero from the memset at the
     * top (type off, ato off, lanes/fixed 0), so a sceneset.scg without the
     * gen_* keys loads every track with no generator.
     */
```

### S-15 — `Core/Hardware/SD/storageTypes.c:782` — **Add** (parser keys, before the `fader_setting` branch)

Anchor: `    } else if (storage_streq(key, "fader_setting")) {`

Add `#include "GeneratorEngine.h"` to the include block.

```c
    } else if (storage_streq(key, "gen_type")) {
        /*
         * Parse the per-track generator type bytes (S106 P1).
         *
         * Inputs: seven comma-separated 0..255 values; bits 0..6 the type id,
         * bit 7 ato. Output: staged gen_type[]. An unknown type id loads as
         * off with its ato bit kept, so a file from a later firmware with
         * more types does not reject the Scene. A missing key keeps the
         * zeroed stage (no generator). Writer: filesystem_nextScenesetLine()
         * line 20.
         */
        storage_status_t st;
        uint8_t t;

        if (!target_settings)
            return STORAGE_STATUS_BAD_VALUE;
        st = storage_parseCsvU8(value, target_settings->gen_type, NUM_TRACKS,
                                255u);
        if (st != STORAGE_STATUS_OK)
            return st;
        for (t = 0u; t < NUM_TRACKS; t++)
            if ((target_settings->gen_type[t] & GEN_TYPE_MASK) >= GEN_TYPE_COUNT)
                target_settings->gen_type[t] &= GEN_ATO_BIT;
        return STORAGE_STATUS_OK;
    } else if (storage_streq(key, "gen_lane")) {
        /* S106 P1: 28 lane bytes 0..127, track-major; writer line 21. */
        if (!target_settings)
            return STORAGE_STATUS_BAD_VALUE;
        return storage_parseCsvU8(value, &target_settings->gen_lane[0][0],
                                  (uint8_t)(NUM_TRACKS * 4u), 127u);
    } else if (storage_streq(key, "gen_lane_morph")) {
        /* S106 P1: 28 lane Morph endpoints; writer line 22. */
        if (!target_settings)
            return STORAGE_STATUS_BAD_VALUE;
        return storage_parseCsvU8(value, &target_settings->gen_lane_morph[0][0],
                                  (uint8_t)(NUM_TRACKS * 4u), 127u);
    } else if (storage_streq(key, "gen_fixed")) {
        /* S106 P1: 28 fixed bytes; writer line 23. */
        if (!target_settings)
            return STORAGE_STATUS_BAD_VALUE;
        return storage_parseCsvU8(value, &target_settings->gen_fixed[0][0],
                                  (uint8_t)(NUM_TRACKS * 4u), 127u);
```

`storage_parseCsvU8()`'s token buffer is `char token[4]` (`storageTypes.c:295`): three
digits plus the terminator, enough for 0..255.

### S-16 — `Core/Bank/Scene/Preset/presetManager.c:3554–3566` — **Modify** (identity lists and size assert)

```c
#define PRESET_TRACK_SETTINGS_FIELDS(X) \
    X(midi_channel) X(midi_note) \
    X(track_morph_length) X(track_morph_scale) X(track_morph_shuffle) \
    X(gen_type)
/*
 * S106 P1: per-track settings that are a row of bytes per track (the
 * generator lanes, Morph endpoints and fixed parameters,
 * scene_settings_t.f[track][4]). They are compared with memcmp() and copied
 * with memcpy() by the PM_*_TRACK_ROW macros below, because the scalar
 * X(f) form compares f[track] as a value. A generator track is identical
 * only when its type, ato, lanes, endpoints and fixed bytes are all equal,
 * so a kept track's generator store stays valid across the switch (plan
 * §4.8).
 */
#define PRESET_TRACK_SETTINGS_ROWS(X) \
    X(gen_lane) X(gen_lane_morph) X(gen_fixed)
```

and the assert:

```c
_Static_assert(sizeof(scene_settings_t) == 166u,
               "scene_settings_t changed: classify the new field in the S098 "
               "field lists (presetManager.c), then update 166 (S106 P1: "
               "75 + 91 generator bytes)");
```

If S-1's measured padding makes `sizeof` differ from 166, the assert stops the build.
Record the measured size, and the RAM row of §0.3 with it.

### S-17 — `presetManager.c:3672–3675` and `:4064–4067` — **Modify** (match and Scene 17 copy)

In `preset_trackMatches()`, after `PRESET_TRACK_SETTINGS_FIELDS(PM_MATCH_TRACK_SETTING)`
and its `#undef`:

```c
#define PM_MATCH_TRACK_ROW(f) \
    if (memcmp(sa->settings.f[track], sb->settings.f[track], \
               sizeof(sa->settings.f[track])) != 0) return 0u;
    PRESET_TRACK_SETTINGS_ROWS(PM_MATCH_TRACK_ROW)
#undef PM_MATCH_TRACK_ROW
```

In `preset_copyBackgroundTrack()`, after `PRESET_TRACK_SETTINGS_FIELDS(PM_COPY_TRACK_SETTING)`
and its `#undef`:

```c
    /* S106 P1: the generator rows travel with the track into Scene 17. */
#define PM_COPY_TRACK_ROW(f) \
    memcpy(dst_scene->settings.f[track], src_scene_data->settings.f[track], \
           sizeof(dst_scene->settings.f[track]));
    PRESET_TRACK_SETTINGS_ROWS(PM_COPY_TRACK_ROW)
#undef PM_COPY_TRACK_ROW
```

`presetManager.c` already includes `<string.h>` (it uses `memcmp` at `:3613`).

### S-18 — `Core/Menu/CopyClear/copyClearService.c:878–881` — **Add** (track paste FINISH: carry the generator)

After the `pat_setTrackAutoSmooth(...)` call inside `if (s) {`:

```c
                /*
                 * S106 P1 (plan Q10a): a track copy carries the source
                 * track's generator settings onto the destination track of
                 * this Scene: type, ato, lanes, Morph endpoints and fixed
                 * bytes. They are Scene settings, written through the
                 * change-aware setters (AutoSave marks; the engine requests
                 * a rebuild when this Scene is the track's played Scene).
                 * The Pattern rows above are the generator's input, so the
                 * copied track plays the same generated output.
                 */
                {
                    uint8_t k;
                    const uint8_t st = src->track;

                    scene_setGenType(job->scene, job->track,
                                     scene_getGenType(src->scene, st));
                    scene_setGenAto(job->scene, job->track,
                                    scene_getGenAto(src->scene, st));
                    for (k = 0u; k < 4u; k++) {
                        scene_setGenLane(job->scene, job->track, k,
                                         scene_getGenLane(src->scene, st, k));
                        scene_setGenLaneMorph(job->scene, job->track, k,
                            scene_getGenLaneMorph(src->scene, st, k));
                        scene_setGenFixed(job->scene, job->track, k,
                                          scene_getGenFixed(src->scene, st, k));
                    }
                }
```

Scene copy (`ccCopy_runScene()` / `ccCopy_runSceneSettings()`) reaches
`scene_commitSettings()` and is covered by S-5.

### S-19 — `Core/Hardware/SD/filesystem.c:1041`, `:1056` — **Modify** (the stage cache: forced growth, SD13)

S-1 makes `scene_settings_t` 166 B. The stage-cache assert at `:1189–1195` then fails,
because the cache must hold three 512-cell images, the Scene and Kit settings, six
types and the 420 B Effect reserve. **2,136 is the smallest value both asserts
(`:1189`, `:1197`) accept** (verified with the target flags: 2,135 fails, 2,136
passes). Do not round it up.

```c
#define FS_STAGE_CACHE_BYTES          2136u   /* S106 P1: was 2048 (SD13) */
```

The first line of the comment block above it (`:1041`):

```c
 * What: 2,136 bytes of aligned SRAM for one Kit, one Instrument, or one
 * Scene-with-Kit staging image (S106 P1: was 2,048; +88 B for the 91 B of
 * Scene generator settings, the smallest size the asserts below accept).
```

RAM row FS in §0.3 (+88 B, needs sign-off).

### S-20 — host test `autosave_scene` — **New file** `tools/dsp_test/modules/autosave_scene.c` and a Makefile rule

The getter and the apply loop are extracted from the firmware (verified: every selector
below is found). The test supplies stand-ins for what they call.

```make
# S106 P1: AutoSave v4 Scene cells 76..166 (the generator groups) round trip
# through the real getter and apply loop. Break: a shifted lane base must fail
# AS-2.
autosave_scene: | $(GEN)
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/PatternData.h \
	  --macro NUM_TRACKS --out $(GEN)/as_pd.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.h \
	  --macro INSTRUMENT_SLOT_COUNT --out $(GEN)/as_im.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneData.h \
	  --typedef scene_bus_comp_field_t --macro SCENE_CHAIN_SLOT_COUNT \
	  --typedef scene_settings_t --out $(GEN)/as_sd.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.h \
	  --macro GEN_TYPE_MASK --macro GEN_ATO_BIT --out $(GEN)/as_gen.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Autosave.h \
	  --typedef autosave_scene_parameter_t \
	  --macro AUTOSAVE_SCENE_PARAMETERS_OFFSET --macro AUTOSAVE_SCENE_COUNT \
	  --out $(GEN)/as_h.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Autosave.c \
	  --func autosave_getSceneParameter --func autosave_applyScenePayload \
	  --out $(GEN)/as_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/autosave_scene.c -o build/autosave_scene -lm
	./build/autosave_scene
	mkdir -p build/break_autosave
	sed 's/\*value = scene->settings.gen_lane\[k >> 2u\]\[k & 3u\];/*value = scene->settings.gen_lane[(k + 1u) % 28u >> 2u][((k + 1u) % 28u) \& 3u];/' \
	  $(GEN)/as_funcs.c > build/break_autosave/as_funcs.c
	@grep -q '(k + 1u) % 28u' build/break_autosave/as_funcs.c || \
	  { echo "autosave_scene_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_autosave $(HOSTFLAGS) -I$(GEN) modules/autosave_scene.c \
	  -o build/autosave_scene_break -lm
	@if ./build/autosave_scene_break >/dev/null 2>&1; then \
	  echo "autosave_scene_break: FAILED (a shifted lane base was not caught)"; \
	  exit 1; else echo "autosave_scene_break: caught (AS-2 fails as expected)"; fi
```

The break seds only the getter's `GEN_LANE` read, `*value = scene->settings.gen_lane[k >> 2u][k & 3u];`
(S-11's text), so the getter reads the next lane while the apply loop is unchanged. A sed
on `…GEN_LANE_BASE);` would hit both functions, and the round trip would still pass. On
the first run's text, the getter's lane read was the only line of that form.

**Stand-ins (the test file):**
- `typedef struct { scene_settings_t settings; } scene_t;` and `static scene_t host_scene[16];`.
  The functions read and write only `settings`.
- `scene_get()` and `scene_getConst()` return `&host_scene[i]`.
- One stand-in for each setter the apply loop calls (the extracted text's callee list):
  `scene_setMorphAmount`, `…VoiceMorphAmount`, `…VoiceAudioOut`, `…VoiceFxSendAmount`,
  `…VoiceFxSendMorph`, `…VoiceFaderSetting`, `…TrackMidiChannel`, `…TrackMidiNote`,
  `…TrackMorphLength`, `…TrackMorphScale`, `…TrackMorphShuffle`, `…EffectMorphAmount`,
  `…BusCompSetting`, `…ChainCondition`, `…ChainNext`, `scene_setGenType`,
  `scene_setGenAto`, `scene_setGenLane`, `scene_setGenLaneMorph`, `scene_setGenFixed`.
- Each stand-in stores its value raw into the matching field. The two `gen_type` setters
  keep each other's part of the byte (`GEN_TYPE_MASK` / `GEN_ATO_BIT`), as the firmware
  setters do.

**Laws:**
- **AS-1:** `AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE` is 76, `…GEN_LANE_BASE` 83,
  `…GEN_LANE_MORPH_BASE` 111, `…GEN_FIXED_BASE` 139, and `…COUNT` 167.
- **AS-2:** build a payload where cell `76 + i` holds a distinct value for every i 0..90:
  - the type cells hold `0x81` (`arp`, `ato` on) for odd tracks and `0x01` for even
    tracks;
  - the other cells hold `(i * 5 + 1) & 0x7F`.

  Apply it to Scene 3. Then `autosave_getSceneParameter(&host_scene[3], 76 + i, &v)`
  returns that cell's value for every i, and cells 0..75 return what they did before
  (the earlier groups are unchanged).
- **AS-3:** index 167 returns 0 (out of range).

---

## 4. GeneratorEngine: the store, the masks, the service, the hooks

Step 4 builds with type `off` only. The registry has one entry until step 8 (A-1)
appends the arp. The live arp branch of `gen_readStep()` arrives at step 8 (A-5), and
the commit functions at step 10 (C-3).

### G-1 — `Core/Bank/Scene/Pattern/GeneratorEngine.h` — **New file**

```c
/*
 * Core/Bank/Scene/Pattern/GeneratorEngine.h
 *
 *  Created on: S106 P1 (2026-11-28)
 * -----------------------------------------------------------------------------
 *  Copyright 2026 Brendan Clarke
 * -----------------------------------------------------------------------------
 *  This file is part of the LXR02 Open-Source software.
 * -----------------------------------------------------------------------------
 *
 * GeneratorEngine - per-track pattern generators (S106 P1).
 *
 * What: one generator per track, chosen per Scene (scene_settings_t.gen_*).
 * A track whose generator is not `off` plays its trigger bits and four
 * specials from one device-wide store (gen_trig/gen_spec, 3,696 B) instead of
 * its Pattern. The store is rebuilt in the foreground when the track's
 * played Scene changes, its Pattern changes, one of its effective lanes
 * changes, or (for types that wrap) its effective length changes.
 * Why: plan G1-G11. The store exists once for the device, so a rebuild is a
 * bounded foreground job, never a TIM3 one; TIM3 only reads it.
 * Ownership: this module owns the store and the masks; it reads Patterns only
 * through pat_* and writes them only through the copy/clear commit job
 * (copyClearService.c). SceneData owns the settings; the setters tell this
 * module (gen_sceneSettingChanged()).
 * Contexts: TIM3 reads gen_readStep() and the masks; everything else is
 * foreground. gen_tracksSwitched() and gen_patternChanged() are also safe
 * inside PRIMASK sections and from TIM3.
 * Affiliates: GeneratorArp.c (the first type), menuGenerator.c (the page),
 * sequencer.c (seq_stepRead(), the ato gate, the switch hooks),
 * PatternData.c (pat_markSceneDirty() hook), SceneModTargets.c (lanes).
 */
#ifndef GENERATORENGINE_H_
#define GENERATORENGINE_H_

#include <stdint.h>
#include "PatternData.h"

#define GEN_LANES          4u   /* automatable 7-bit lanes per track */
#define GEN_FIXED_PARAMS   4u   /* non-automatable bytes per track */
#define GEN_SPECIAL_SLOTS  4u   /* specials stored per generated step */
#define GEN_FIELDS_MAX     8u   /* logical fields packed into the lanes */
#define GEN_TYPE_MASK      0x7Fu
#define GEN_ATO_BIT        0x80u

/* Stored type ids: the registry order is the storage schema. Append only. */
enum {
    GEN_TYPE_OFF = 0u,
    GEN_TYPE_ARP = 1u,      /* GeneratorArp.c; registered at step 8 */
    GEN_TYPE_COUNT
};

/* Field flags (gen_field_desc_t.flags). */
#define GEN_FIELD_ORDERED   0x01u  /* Morph steps by index; else switches at 50 % */
#define GEN_FIELD_ZERO_OFF  0x02u  /* index 0 is `off`: Morph to/from it switches */

/* One part of a field: `bits` bits at `shift` in lane `lane` (0..3). */
typedef struct {
    uint8_t lane;
    uint8_t shift;
    uint8_t bits;
} gen_field_part_t;

/*
 * One logical field (a cell on the Generator page).
 *
 * What: its 3-letter and 8-letter names, its value count (1..16) and default
 * index, its Morph rule, its value names or display numbers, and where its
 * bits live. A split field has two parts: part[0] holds the low bits,
 * part[1] the high bits (plan §6.3: in3 and vel). Values are indices
 * 0..count-1; an index above count-1 read from a lane reads as count-1.
 */
typedef struct {
    const char *name3;
    const char *long8;
    uint8_t count;
    uint8_t def;
    uint8_t flags;
    const char (*names)[4];     /* count names, or NULL */
    const uint8_t *numbers;     /* count display numbers, or NULL (index) */
    uint8_t parts;              /* 1 or 2 */
    gen_field_part_t part[2];
} gen_field_desc_t;

/*
 * One generator type (the registry entry).
 *
 * passes(): nonzero when these effective lanes make the type fall through to
 * the track's own steps (plan G22). build(): writes the 128 steps of `track`
 * into `spec` (the store row, written in place) and the trigger image into
 * `trig` (published by the engine afterwards); bounded, foreground.
 * commitStep(): may rewrite one built step's specials before a commit writes
 * it (NULL: write as built). passthrough_bits: specials a commit keeps from
 * the Pattern step (plan G43). wraps_at_length: the build depends on the
 * effective track length, so a length change rebuilds.
 */
typedef struct {
    const char *short3;
    const char *full8;
    uint8_t field_count;
    const gen_field_desc_t *fields;
    uint8_t fixed_count;
    const gen_field_desc_t *fixed;
    uint8_t special_bit[GEN_SPECIAL_SLOTS];
    uint8_t passthrough_bits;
    uint8_t wraps_at_length;
    uint8_t (*passes)(const uint8_t lane[GEN_LANES]);
    void (*build)(uint8_t track, uint8_t scene,
                  const uint8_t lane[GEN_LANES],
                  const uint8_t fixed[GEN_FIXED_PARAMS], uint8_t len,
                  uint8_t trig[PATTERN_TRACK_BYTES],
                  uint8_t spec[NUM_STEPS][GEN_SPECIAL_SLOTS]);
    void (*commitStep)(uint8_t step, uint8_t spec[GEN_SPECIAL_SLOTS]);
} gen_type_desc_t;

/*
 * TIM3-visible masks (bit t = track t). Written in the foreground with
 * single byte stores (or under PRIMASK in the switch paths); read by TIM3.
 *  gen_activeMask  the played Scene's type for t is not off;
 *  gen_readyMask   the store row of t is valid for its played Scene (G10);
 *  gen_passMask    the built lanes fall through to the Pattern (G22);
 *  gen_atoOffMask  active and `ato` off: none of t's automation is read (G3);
 *  gen_liveMask    a MIDI hold drives t's live arp (step 8).
 */
extern volatile uint8_t gen_activeMask;
extern volatile uint8_t gen_readyMask;
extern volatile uint8_t gen_passMask;
extern volatile uint8_t gen_atoOffMask;
extern volatile uint8_t gen_liveMask;

/* Lifecycle and service (foreground). */
void gen_init(void);
void gen_service(void);
void gen_buildNow(uint8_t trackMask);

/* Change notifications. */
void gen_tracksSwitched(uint8_t trackMask);          /* any context */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track);
void gen_patternChanged(uint8_t scene_index);        /* any context */

/* Step-automation lane overlays (foreground drain / restore / R12). */
void gen_setStepOverride(uint8_t track, uint8_t lane, uint8_t value);
void gen_clearStepOverride(uint8_t track, uint8_t lane);
void gen_clearAllStepOverrides(void);

/* Registry and fields (foreground). */
const gen_type_desc_t *gen_typeDesc(uint8_t type);
uint8_t gen_fieldGet(const gen_field_desc_t *f, const uint8_t lane[GEN_LANES]);
uint8_t gen_fieldSet(const gen_field_desc_t *f, uint8_t value,
                     uint8_t lane[GEN_LANES]);
void gen_typeDefaults(uint8_t type, uint8_t lane[GEN_LANES],
                      uint8_t fixed[GEN_FIXED_PARAMS]);
void gen_effectiveLanes(uint8_t track, uint8_t scene,
                        uint8_t out[GEN_LANES]);

/* Readers. gen_readStep(): TIM3 (and foreground); gen_outputBit(): LEDs. */
uint8_t gen_readStep(uint8_t track, uint8_t step, uint8_t advanceLive,
                     pat_step_specials_t *sp);
uint8_t gen_outputBit(uint8_t track, uint8_t step);
uint8_t gen_takeUiChanged(void);

#endif /* GENERATORENGINE_H_ */
```

### G-2 — `Core/Bank/Scene/Pattern/GeneratorEngine.c` — **New file**

```c
/*
 * Core/Bank/Scene/Pattern/GeneratorEngine.c - per-track generators (S106 P1).
 * Contract: GeneratorEngine.h.
 */
#include "stm32f4xx.h"
#include "GeneratorEngine.h"
#include "PatternData.h"
#include "SceneData.h"
#include "sequencer.h"
#include "presetMorphEngine.h"
#include "config.h"
#include <string.h>

/*
 * The generator store (S106 P1; plan §3.2; RAM approved 2026-11-28).
 *
 * What: gen_trig[t] holds the 128 generated trigger bits of track t (bit s
 * of byte s >> 3); gen_spec[t][s] the four special bytes of step s in the
 * built type's slot order (gen_type_desc_t.special_bit). Specials outside
 * the slot map read as the pat_readStepSpecials() defaults.
 * Why: one store for the device (plan G8): a Scene switch rebuilds the rows
 * of the tracks that changed. Tearing: a build writes the specials first and
 * publishes the trigger bytes after, so TIM3 reads at most one torn step
 * (old trigger, new specials), which G11 accepts.
 * RAM: 112 + 3,584 B SRAM1. Writer: gen_rebuildTrack(). Readers:
 * gen_readStep() (TIM3), gen_outputBit(), the commit job.
 */
static uint8_t gen_trig[NUM_TRACKS][PATTERN_TRACK_BYTES];
static uint8_t gen_spec[NUM_TRACKS][NUM_STEPS][GEN_SPECIAL_SLOTS];

volatile uint8_t gen_activeMask;
volatile uint8_t gen_readyMask;
volatile uint8_t gen_passMask;
volatile uint8_t gen_atoOffMask;
volatile uint8_t gen_liveMask;

/*
 * Foreground state (S106 P1; plan §3.3).
 *
 * gen_requestMask: tracks owed a rebuild. gen_builtType[t]: the type the row
 * was built with (TIM3 reads it to map the special slots). gen_builtLane /
 * gen_builtLen: the effective lanes and length it was built from (the
 * change test). gen_stepOverride / gen_overrideMask: step-automation lane
 * overlays (bit t * 4 + lane). gen_patSceneDirty: Scenes whose Pattern
 * changed since the last service pass (bit s, 0..16). gen_freezeMask:
 * tracks whose commit job is running (no rebuild, SD10). gen_uiChanged:
 * tracks rebuilt since the menu last took the mask (Generator page LEDs).
 * gen_checkCursor: the round-robin track of the effective-lane test.
 */
static volatile uint8_t gen_requestMask;
static uint8_t gen_builtType[NUM_TRACKS];
static uint8_t gen_builtLane[NUM_TRACKS][GEN_LANES];
static uint8_t gen_builtLen[NUM_TRACKS];
static uint8_t gen_stepOverride[NUM_TRACKS][GEN_LANES];
static uint32_t gen_overrideMask;
static volatile uint32_t gen_patSceneDirty;
static volatile uint8_t gen_freezeMask;
static volatile uint8_t gen_uiChanged;
static uint8_t gen_checkCursor;

/*
 * The type registry (S106 P1). Index = stored type id. `off` has no fields
 * and no build; the arp joins at GEN_TYPE_ARP in step 8 (GeneratorArp.c).
 */
static const gen_type_desc_t gen_typeOff = {
    "off", "Off     ", 0u, 0, 0u, 0, { 0u, 0u, 0u, 0u }, 0u, 0u, 0, 0, 0
};
static const gen_type_desc_t *const gen_registry[GEN_TYPE_COUNT] = {
    &gen_typeOff,
    0,              /* GEN_TYPE_ARP: &gen_typeArp from step 8 */
};

static uint8_t gen_slotOf(uint8_t track)
{
    return (uint8_t)((track >= 6u) ? 5u : track);
}

const gen_type_desc_t *gen_typeDesc(uint8_t type)
{
    type = (uint8_t)(type & GEN_TYPE_MASK);
    if (type >= GEN_TYPE_COUNT || !gen_registry[type])
        return &gen_typeOff;
    return gen_registry[type];
}

/*
 * Read or write one logical field in a lane image (S106 P1; plan §6.3).
 *
 * What: gen_fieldGet() assembles the field's index from its one or two
 * parts (part[0] low bits, part[1] high bits) and clamps it to count - 1;
 * gen_fieldSet() writes `value` (clamped) back into those bits only, leaving
 * every other bit of the lanes as it was, and returns a mask of the lanes it
 * touched (bit l). Why: the menu shows fields and automation writes lanes;
 * this is the single packing rule both use.
 */
uint8_t gen_fieldGet(const gen_field_desc_t *f, const uint8_t lane[GEN_LANES])
{
    uint8_t v = 0u;
    uint8_t p;
    uint8_t at = 0u;

    if (!f)
        return 0u;
    for (p = 0u; p < f->parts && p < 2u; p++) {
        const gen_field_part_t *pp = &f->part[p];
        const uint8_t m = (uint8_t)((1u << pp->bits) - 1u);

        v = (uint8_t)(v | (uint8_t)(((lane[pp->lane] >> pp->shift) & m) << at));
        at = (uint8_t)(at + pp->bits);
    }
    return (v >= f->count) ? (uint8_t)(f->count - 1u) : v;
}

uint8_t gen_fieldSet(const gen_field_desc_t *f, uint8_t value,
                     uint8_t lane[GEN_LANES])
{
    uint8_t touched = 0u;
    uint8_t p;

    if (!f || f->count == 0u)
        return 0u;
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    for (p = 0u; p < f->parts && p < 2u; p++) {
        const gen_field_part_t *pp = &f->part[p];
        const uint8_t m = (uint8_t)((1u << pp->bits) - 1u);

        lane[pp->lane] = (uint8_t)((lane[pp->lane] & (uint8_t)~(m << pp->shift)) |
                                   (uint8_t)((value & m) << pp->shift));
        lane[pp->lane] &= 0x7Fu;
        touched = (uint8_t)(touched | (uint8_t)(1u << pp->lane));
        value = (uint8_t)(value >> pp->bits);
    }
    return touched;
}

void gen_typeDefaults(uint8_t type, uint8_t lane[GEN_LANES],
                      uint8_t fixed[GEN_FIXED_PARAMS])
{
    const gen_type_desc_t *d = gen_typeDesc(type);
    uint8_t i;

    memset(lane, 0, GEN_LANES);
    memset(fixed, 0, GEN_FIXED_PARAMS);
    for (i = 0u; i < d->field_count; i++)
        (void)gen_fieldSet(&d->fields[i], d->fields[i].def, lane);
    for (i = 0u; i < d->fixed_count && i < GEN_FIXED_PARAMS; i++)
        fixed[i] = d->fixed[i].def;
}

/*
 * Field-wise Morph of two lane images (S106 P1; plan §4.3, Q5).
 *
 * What: out starts as Normal; each field is interpolated at amount 0..255:
 * ordered fields step by index with rounding; a GEN_FIELD_ZERO_OFF field
 * whose either side is 0 (`off`) switches at 50 %, as does every unordered
 * field; equal sides keep their value. Why: halfway between two packed
 * bytes is not halfway between their fields.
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
        if ((f->flags & GEN_FIELD_ORDERED) != 0u &&
            !((f->flags & GEN_FIELD_ZERO_OFF) != 0u && (a == 0u || b == 0u))) {
            const int16_t d16 = (int16_t)((int16_t)b - (int16_t)a);

            v = (uint8_t)((int16_t)a +
                (int16_t)(((int32_t)d16 * (int32_t)amount +
                           ((d16 >= 0) ? 127 : -127)) / 255));
        } else if (amount >= 128u) {
            v = b;
        }
        (void)gen_fieldSet(f, v, out);
    }
}

/*
 * The lanes a track plays now (S106 P1; plan §4.3).
 *
 * What: each lane is its step overlay when one is active, else the
 * field-wise Morph of the Scene's Normal and Morph-endpoint lanes at the
 * slot's resolved Morph amount (track 7 on slot 6). Inputs: track, the
 * track's played Scene. Output: out[4]. Context: foreground (reads the Morph
 * worker's resolved amount, presetMorph_getResolvedVoiceAmount()).
 */
void gen_effectiveLanes(uint8_t track, uint8_t scene, uint8_t out[GEN_LANES])
{
    uint8_t n[GEN_LANES];
    uint8_t m[GEN_LANES];
    uint8_t l;

    for (l = 0u; l < GEN_LANES; l++) {
        n[l] = scene_getGenLane(scene, track, l);
        m[l] = scene_getGenLaneMorph(scene, track, l);
    }
    gen_morphLanes(gen_typeDesc(scene_getGenType(scene, track)), n, m,
                   presetMorph_getResolvedVoiceAmount(scene, gen_slotOf(track)),
                   out);
    for (l = 0u; l < GEN_LANES; l++)
        if ((gen_overrideMask >> (track * GEN_LANES + l)) & 1u)
            out[l] = gen_stepOverride[track][l];
}

/*
 * Refresh one track's TIM3 masks from its played Scene (S106 P1).
 *
 * What: active = the type is not off; atoOff = active and ato off. A track
 * that became off loses ready, pass and live (the live bit too, so a later
 * type change back to arp never finds a stale hold; MidiNoteModes frees the
 * held group at its next service, A-8). The masks are written under PRIMASK
 * because TIM3 reads them.
 */
static void gen_refreshMasks(uint8_t track)
{
    const uint8_t scene = seq_getTrackPlayedScene(track);
    const uint8_t bit = (uint8_t)(1u << track);
    const uint8_t type = scene_getGenType(scene, track);
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    if (type != GEN_TYPE_OFF) {
        gen_activeMask |= bit;
        if (scene_getGenAto(scene, track))
            gen_atoOffMask &= (uint8_t)~bit;
        else
            gen_atoOffMask |= bit;
    } else {
        gen_activeMask &= (uint8_t)~bit;
        gen_atoOffMask &= (uint8_t)~bit;
        gen_readyMask &= (uint8_t)~bit;
        gen_passMask &= (uint8_t)~bit;
        gen_liveMask &= (uint8_t)~bit;
    }
    __set_PRIMASK(primask);
}

/*
 * Rebuild one track's store row (S106 P1; plan §4.4).
 *
 * What: for a non-off type, resolves the effective lanes and length, asks
 * the type whether it passes through (G22) and otherwise builds the 128
 * steps: specials straight into gen_spec[t], triggers into a local image,
 * published byte by byte after. Then records what it was built from, sets
 * ready, and marks the track for the Generator page's LED refresh.
 * Why: the single build path for the service, the switch-time build and
 * the effective-value test. Inputs: track. Cost: the type's build (the arp:
 * one scan of 128 input steps and 128 writes, Est. < 60 µs). Context:
 * foreground; never TIM3. A frozen track (commit running) is skipped.
 */
static void gen_rebuildTrack(uint8_t track)
{
    const uint8_t bit = (uint8_t)(1u << track);
    const uint8_t scene = seq_getTrackPlayedScene(track);
    const uint8_t type = scene_getGenType(scene, track);
    const gen_type_desc_t *d = gen_typeDesc(type);
    uint8_t lane[GEN_LANES];
    uint8_t fixed[GEN_FIXED_PARAMS];
    uint8_t trig[PATTERN_TRACK_BYTES];
    uint8_t len;
    uint8_t i;

    gen_requestMask &= (uint8_t)~bit;
    if ((gen_freezeMask & bit) != 0u)
        return;
    gen_refreshMasks(track);
    if (type == GEN_TYPE_OFF || !d->build)
        return;
    gen_effectiveLanes(track, scene, lane);
    for (i = 0u; i < GEN_FIXED_PARAMS; i++)
        fixed[i] = scene_getGenFixed(scene, track, i);
    len = seq_getEffectiveTrackLength(track);
    if (len < 1u || len > NUM_STEPS)
        len = NUM_STEPS_PER_BAR;
    memcpy(gen_builtLane[track], lane, GEN_LANES);
    gen_builtLen[track] = len;
    gen_builtType[track] = type;
    if (d->passes && d->passes(lane)) {
        gen_passMask |= bit;
        gen_readyMask |= bit;
        gen_uiChanged |= bit;
        return;
    }
    d->build(track, scene, lane, fixed, len, trig, gen_spec[track]);
    for (i = 0u; i < PATTERN_TRACK_BYTES; i++)
        gen_trig[track][i] = trig[i];
    gen_passMask &= (uint8_t)~bit;
    gen_readyMask |= bit;
    gen_uiChanged |= bit;
}

void gen_init(void)
{
    memset(gen_trig, 0, sizeof(gen_trig));
    memset(gen_spec, 0, sizeof(gen_spec));
    gen_activeMask = 0u;
    gen_readyMask = 0u;
    gen_passMask = 0u;
    gen_atoOffMask = 0u;
    gen_liveMask = 0u;
    gen_requestMask = 0x7Fu;      /* the first service passes build the boot Scene */
    gen_overrideMask = 0u;
    gen_patSceneDirty = 0u;
    gen_freezeMask = 0u;
    gen_uiChanged = 0u;
    gen_checkCursor = 0u;
}

/*
 * Tracks moved to another played Scene (S106 P1; plan §4.2, G10).
 *
 * What: for each track in the mask, refreshes its masks from the (already
 * updated) played Scene, clears its ready bit and requests a rebuild. Why: a
 * switched track must not play the old Scene's store; until the rebuild it
 * does not fire (G10). The whole-Scene path calls gen_buildNow() right
 * after, so normally no step is lost (Q12).
 * Context: any; called inside seq_selectActivePattern()'s PRIMASK section,
 * so it uses only byte stores and SceneData byte reads.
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
 * A generator setting of (scene, track) changed (S106 P1; plan G9).
 *
 * What: when `scene` is the track's played Scene, refreshes its masks and
 * requests a rebuild; a type change also clears ready (the old row belongs
 * to the old type). Other Scenes' edits change nothing playing. Context:
 * foreground (the SceneData setters, AutoSave restore, loads, copy).
 */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track)
{
    const uint8_t bit = (uint8_t)(1u << track);

    if (track >= NUM_TRACKS || seq_getTrackPlayedScene(track) != scene_index)
        return;
    gen_refreshMasks(track);
    if (scene_getGenType(scene_index, track) != gen_builtType[track])
        gen_readyMask &= (uint8_t)~bit;
    gen_requestMask |= bit;
}

/*
 * A Scene's Pattern changed (S106 P1; plan §4.2, G9/G11).
 *
 * What: marks the Scene in gen_patSceneDirty; the next service pass requests
 * every generator track that plays it. Ready is kept (a Pattern edit may
 * play stale until the rebuild, G11). Context: any - it is called from
 * pat_markSceneDirty(), which TIM3 reaches through live erase.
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
    if (track >= NUM_TRACKS || lane >= GEN_LANES)
        return;
    gen_stepOverride[track][lane] = (uint8_t)(value & 0x7Fu);
    gen_overrideMask |= (1ul << (track * GEN_LANES + lane));
    gen_requestMask |= (uint8_t)(1u << track);
}

void gen_clearStepOverride(uint8_t track, uint8_t lane)
{
    const uint32_t bit = 1ul << (track * GEN_LANES + lane);

    if (track >= NUM_TRACKS || lane >= GEN_LANES ||
        (gen_overrideMask & bit) == 0u)
        return;
    gen_overrideMask &= ~bit;
    gen_requestMask |= (uint8_t)(1u << track);
}

void gen_clearAllStepOverrides(void)
{
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++)
        if (((gen_overrideMask >> (t * GEN_LANES)) & 0x0Fu) != 0u)
            gen_requestMask |= (uint8_t)(1u << t);
    gen_overrideMask = 0u;
}

/*
 * One bounded foreground pass (S106 P1; plan §4.4).
 *
 * What, in order:
 *  1. Scenes whose Pattern changed request every track that plays them,
 *     whatever its type: a Scene Load replaces the settings directly
 *     (filesystem.c filesystem_commitSceneStage(), no setter), so the
 *     Pattern-dirty mark is the engine's only notice that a type may have
 *     changed. The rebuild refreshes the masks first, so a track whose new
 *     type is `off` costs one mask refresh, and one whose type became `arp`
 *     becomes active (plan G9);
 *  2. one track (round robin) is tested: its effective lanes, or for a
 *     wrapping type its effective length, against what it was built from;
 *  3. at most one requested track is rebuilt.
 * Why: a rebuild is bounded and the service runs at the 500 Hz front-panel
 * cadence (timebase_serviceFrontPanel()), so seven tracks rebuild within
 * 14 ms and no pass blocks the main loop (MEMORY.md: no 1 ms blocking).
 * Context: foreground only.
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
    if (dirty != 0u)
        for (t = 0u; t < NUM_TRACKS; t++)
            if ((dirty >> seq_getTrackPlayedScene(t)) & 1u)
                gen_requestMask |= (uint8_t)(1u << t);

    t = gen_checkCursor;
    gen_checkCursor = (uint8_t)((gen_checkCursor + 1u) % NUM_TRACKS);
    if (((gen_activeMask >> t) & 1u) && ((gen_requestMask >> t) & 1u) == 0u) {
        const uint8_t scene = seq_getTrackPlayedScene(t);
        const gen_type_desc_t *d = gen_typeDesc(scene_getGenType(scene, t));
        uint8_t lane[GEN_LANES];

        gen_effectiveLanes(t, scene, lane);
        if (memcmp(lane, gen_builtLane[t], GEN_LANES) != 0 ||
            (d->wraps_at_length &&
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
 * Rebuild now (S106 P1; plan §4.4, Q12).
 *
 * What: rebuilds every requested track in the mask synchronously. Why: the
 * Scene change executor and the per-track assignment call it right after
 * the switch, so the first step in the new Scene is normally ready.
 * Cost: the type's build x tracks (arp x 7 Est. < 420 µs, under the 1 ms
 * rule). Context: foreground.
 */
void gen_buildNow(uint8_t trackMask)
{
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++)
        if (((trackMask & gen_requestMask) >> t) & 1u)
            gen_rebuildTrack(t);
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
 * Read one generated step (S106 P1; plan §3.2, §4.5).
 *
 * What: *sp starts as the pat_readStepSpecials() defaults (note 63,
 * velocity 100, fill 100, everything else 0) and takes the built type's four
 * slots; the return is the generated trigger. A track not ready returns 0
 * (G10) with defaulted specials, so condition counters stay sane.
 * advanceLive is used by the live arp branch (step 8); without a hold it is
 * ignored. Inputs: track 0..6, step 0..127. Context: TIM3 and foreground;
 * byte reads only. Accessors: seq_stepRead() (sequencer.c), the commit job.
 */
uint8_t gen_readStep(uint8_t track, uint8_t step, uint8_t advanceLive,
                     pat_step_specials_t *sp)
{
    const uint8_t bit = (uint8_t)(1u << track);
    const gen_type_desc_t *d;
    uint8_t k;

    (void)advanceLive;
    sp->note = PAT_DEFAULT_NOTE;
    sp->velocity = PAT_DEFAULT_VELOCITY;
    sp->condition = 0u;
    sp->roll = 0u;
    sp->timing = 0u;
    sp->rhythm = 0u;
    sp->fill = 100u;
    sp->flags = 0u;
    if (track >= NUM_TRACKS || step >= NUM_STEPS ||
        (gen_readyMask & bit) == 0u)
        return 0u;
    d = gen_typeDesc(gen_builtType[track]);
    for (k = 0u; k < GEN_SPECIAL_SLOTS; k++)
        gen_applySpecial(sp, d->special_bit[k], gen_spec[track][step][k]);
    return (uint8_t)((gen_trig[track][step >> 3u] >> (step & 7u)) & 1u);
}

/*
 * The trigger the Generator page shows for one step (S106 P1; plan G29).
 * Output: the generated bit for a ready, non-pass track; the Pattern bit for
 * a pass or off track (what plays). Context: foreground.
 */
uint8_t gen_outputBit(uint8_t track, uint8_t step)
{
    const uint8_t bit = (uint8_t)(1u << track);

    if (track >= NUM_TRACKS || step >= NUM_STEPS)
        return 0u;
    if ((gen_activeMask & bit) == 0u || (gen_passMask & bit) != 0u)
        return pat_isStepActive(track, step, seq_getTrackPlayedScene(track));
    if ((gen_readyMask & bit) == 0u)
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

**Note:** `gen_typeOff`'s positional initialiser follows the struct order of G-1.
`seq_getEffectiveTrackLength()` is G-5.

### G-3 — `Makefile:146` — **Add** (the new source)

```make
  Core/Bank/Scene/Pattern/EuklidGenerator.c \
  Core/Bank/Scene/Pattern/GeneratorEngine.c \
```

`GeneratorArp.c` joins at step 8 (A-8) and `menuGenerator.c` at step 6 (M-30).

### G-4 — `main.c:667` — **Add** (init after `euklid_init();`)

```c
    euklid_init();
    /*
     * S106 P1: the generator store and masks start empty with every track
     * requested, so the first service passes build the boot Scene's
     * generators once the Scene data is resident (scene_initAll() and the
     * boot load run before the main loop's first front-panel service).
     */
    gen_init();
```

Add `#include "GeneratorEngine.h"` to `main.c`'s include block.

### G-5 — `Core/Sequencer/sequencer.h:186` and `sequencer.c:2388` — **Add** (the effective length getter)

`sequencer.h`, after `uint8_t seq_getTrackPlayedScene(uint8_t track);`:

```c
/*
 * The effective (morphed / automated) loop length of a track (S106 P1).
 *
 * What: seq_effectiveTrackLength[track], the value the DDA wraps at
 * (1..NUM_STEPS). Why: generators that wrap their output at the track
 * length (the arp, plan Q1) rebuild when it changes; the cache is static to
 * sequencer.c. Output: 1..128, or NUM_STEPS_PER_BAR for an invalid track.
 * Context: any (one byte read). Accessor: GeneratorEngine.c.
 */
uint8_t seq_getEffectiveTrackLength(uint8_t track);
```

`sequencer.c`, after `seq_getTrackPlayedScene()` (ends `:2387`):

```c
uint8_t seq_getEffectiveTrackLength(uint8_t track)
{
    if (track >= NUM_TRACKS || seq_effectiveTrackLength[track] < 1u)
        return NUM_STEPS_PER_BAR;
    return seq_effectiveTrackLength[track];
}
```

### G-6 — `Core/Hardware/timebase.c:277` — **Add** (the service after `ccSvc_tick();`)

```c
    ccSvc_tick();

    /*
     * S106 P1: one bounded generator pass after copy/clear (GeneratorEngine.c
     * gen_service()): Pattern-dirty requests, one effective-lane test, at
     * most one rebuild. Same 500 Hz foreground cadence, never TIM3.
     */
    gen_service();
```

Add `#include "GeneratorEngine.h"` to `timebase.c`.

### G-7 — `Core/Bank/Scene/Pattern/PatternData.c:99–103` — **Modify** (`pat_markSceneDirty()`: the rebuild hook)

```c
static void pat_markSceneDirty(uint8_t scene_index)
{
    bank_invalidateSdCleanScene(scene_index);
    autosave_markPatternDirty(scene_index);
    /*
     * S106 P1: the single Pattern mutation funnel also tells the generators
     * (plan G9: "the track's pattern data is updated via edit or record").
     * gen_patternChanged() is one PRIMASK-guarded OR, safe from TIM3 (live
     * erase reaches this funnel through pat_setStepActive()).
     */
    gen_patternChanged(scene_index);
}
```

Add `#include "GeneratorEngine.h"` to `PatternData.c`, and update the function's header
comment `Affiliates:` line with "gen_patternChanged() (S106 P1)".

### G-8 — `sequencer.c:2689–2697` — **Add** (`seq_selectActivePattern()`: inside the PRIMASK section)

After the `for (track ...)` loop that writes `seq_perTrackPattern[track] = pattern;` and
before `seq_perTrackActive = 0u;`:

```c
	/*
	 * S106 P1: the changed tracks' generator rows belong to the outgoing
	 * Scene; clear their ready bits and request rebuilds while TIM3 is
	 * masked, so no step of a changed track plays the old row (plan G10).
	 * A kept track is identical in both Scenes, generator settings included
	 * (presetManager.c identity lists), so its row stays valid.
	 */
	gen_tracksSwitched(change);
```

### G-9 — `Core/Menu/menu.c:10675` — **Add** (`menu_perfSceneChangeExecute()`: the switch-time build)

After `seq_selectActivePattern(scene_index, keep, effect_same);`:

```c
    /*
     * S106 P1 (plan Q12): rebuild the changed generator tracks now, in the
     * foreground and before the next TIM3 step can reach them, so the first
     * step in the new Scene is normally ready. Kept tracks were not
     * requested and are skipped.
     */
    gen_buildNow((uint8_t)(~keep & 0x7Fu));
```

Add `#include "GeneratorEngine.h"` to `menu.c`.

### G-10 — `sequencer.c:2269–2290` — **Add** (`seq_setTrackPlayedScene()`: mark)

At the end of the function, after `seq_trackPlayState[track] = 0u;`:

```c
    /*
     * S106 P1: the reassigned track(s) play another Scene's generator
     * settings and Pattern; drop the old rows (plan G10). Tracks 5 and 6
     * moved together above, so both are marked.
     */
    gen_tracksSwitched((uint8_t)((track >= 5u) ? 0x60u : (1u << track)));
```

### G-11 — `sequencer.c:2409–2435` — **Add** (`seq_assignTracksToScene()`: build)

After the `for (track ...)` loop:

```c
	/*
	 * S106 P1 (plan Q12): the per-track assignment builds its generator rows
	 * now, as the whole-Scene change does (menu_perfSceneChangeExecute()).
	 * Foreground: the panel gesture and MIDI PC on a voice channel.
	 */
	gen_buildNow(trackMask);
```

### G-12 — `sequencer.c` four switch paths — **Add** (mark)

Each path below moves `seq_perTrackPattern[]`. Each gets one `gen_tracksSwitched()` call
after its loop, inside the same PRIMASK section where the function has one:

| Function | Anchor (the loop) | Mask passed |
|---|---|---|
| `seq_alignActivePatternToScene()` (`:2811`) | `seq_perTrackPattern[track] = scene_index;` (`:2848`) | `0x7Fu` |
| `seq_clearPerTrackOverrides()` (`:2354`) | `seq_perTrackPattern[track] = seq_activePattern;` (`:2362`) | `changed` (already computed at `:2360`) |
| `seq_switchToBackgroundScene()` (`:2924`) | `seq_perTrackPattern[track] = SCENE_BACKGROUND_INDEX;` (`:2937`) | `0x7Fu` |
| `seq_moveTracksToBackgroundScene()` (`:2975`) | `seq_perTrackPattern[track] = SCENE_BACKGROUND_INDEX;` (`:2986`) | `track_mask` |

The line to add, with the mask from the table:

```c
	/*
	 * S106 P1: these tracks now play another Scene's generator settings and
	 * Pattern; drop their store rows and rebuild in the service (plan G10:
	 * a switched track does not fire until rebuilt).
	 */
	gen_tracksSwitched(mask);
```

These paths do not do a switch-time build:
- the loads that call `seq_alignActivePatternToScene()` (`filesystem.c:15633`, `:15744`,
  `:15955`, `:32133`, `:33454`) realign the transport;
- the Scene 17 moves come from `preset_tickBackgroundBankLoad()` (`presetManager.c:4654`).

The service rebuilds within one to seven passes (2–14 ms), and G10 keeps those tracks silent
in between.

### G-13 — host test `gen_engine` (part 1) — **New files** `tools/dsp_test/gen_host.h`, `tools/dsp_test/modules/gen_engine.c` and a Makefile rule

**Harness.** The engine is compiled from its own text with `--body`, which strips the
quoted includes (verified on the first run's files). `gen_host.h` supplies only what the
text depends on (R2). Generated pieces:

```make
# S106 P1: GeneratorEngine (step 4: masks, fields, Morph, service; step 8 adds
# the arp laws, A-10). Break: GE-4 must catch a lost split-field part.
GEN_SRC := $(ROOT)/Core/Bank/Scene/Pattern
gen_extract: | $(GEN)
	$(EX) --src $(GEN_SRC)/PatternData.h \
	  --macro NUM_TRACKS --macro NUM_STEPS --macro NUM_STEPS_PER_BAR \
	  --macro PATTERN_TRACK_BYTES --typedef pat_step_specials_t \
	  --typedef pat_automation_entry_t --out $(GEN)/gen_pd.h
	$(EX) --src $(ROOT)/config.h --macro PAT_DEFAULT_NOTE \
	  --macro PAT_DEFAULT_VELOCITY --out $(GEN)/gen_cfg.h
	$(EX) --src $(ROOT)/Core/Menu/CopyClear/copyClearService.h \
	  --typedef cc_job_t --out $(GEN)/gen_cc.h
	$(EX) --src $(GEN_SRC)/GeneratorEngine.h --body --out $(GEN)/GeneratorEngine.host.h
	$(EX) --src $(GEN_SRC)/GeneratorEngine.c --body --out $(GEN)/GeneratorEngine.host.c

gen_engine: gen_extract
	$(HOSTCC) $(HOSTFLAGS) -I. -I$(GEN) modules/gen_engine.c -o build/gen_engine -lm
	./build/gen_engine
	mkdir -p build/break_gen
	sed 's/for (p = 0u; p < f->parts && p < 2u; p++) {/for (p = 0u; p < 1u; p++) {/' \
	  $(GEN)/GeneratorEngine.host.c > build/break_gen/GeneratorEngine.host.c
	@grep -q 'for (p = 0u; p < 1u; p++) {' build/break_gen/GeneratorEngine.host.c || \
	  { echo "gen_engine_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen $(HOSTFLAGS) -I. -I$(GEN) modules/gen_engine.c \
	  -o build/gen_engine_break -lm
	@if ./build/gen_engine_break >/dev/null 2>&1; then \
	  echo "gen_engine_break: FAILED (a lost split-field part was not caught)"; \
	  exit 1; else echo "gen_engine_break: caught (GE-4 fails as expected)"; fi
```

Add `gen_engine` to `all:`. The `PAT_SPECIAL_*_BIT`, `PAT_RAW_*` and
`PAT_BLOCK_AUTO_COUNT_MASK` macros, and `CC_JOB_GEN_COMMIT`/`CC_KIND_TRACK`, are added
to the same `--macro` lists. The test's first compile names any that are missing.

**`gen_host.h`** (dependency stand-ins only). The stand-ins are the external symbols the
engine's object references. That list was verified with `arm-none-eabi-nm -u` on the
first run's `GeneratorEngine.o`:
- `ccSvc_enqueue`, `pat_isStepActive`, `pat_rawDecode`, `pat_rawEncode`,
  `pat_rawReadBlock`;
- `presetMorph_getResolvedVoiceAmount`;
- `scene_getActiveIndex`, `scene_getGenType`, `scene_getGenAto`, `scene_getGenLane`,
  `scene_getGenLaneMorph`, `scene_getGenFixed`, `scene_setGenType`;
- `seq_getEffectiveTrackLength`, `seq_getTrackPlayedScene`;
- from step 8: `arp_liveStep`, `gen_typeArp`;
- plus `memset` and the intrinsics `__get_PRIMASK()`, `__disable_irq()` and
  `__set_PRIMASK()` (no-ops on the host).

They are backed by host arrays:
- `host_type[17][7]` (bit 7 = `ato`), `host_lane[17][7][4]`, `host_morph[17][7][4]`,
  `host_fixed[17][7][4]`;
- `host_played[7]`, `host_active`, `host_len[7]`, `host_amount[17][6]`;
- `host_trig[17][7][128]`, `host_spec[17][7][128]` (a `pat_step_specials_t`);
- `host_jobs` (a count of enqueued jobs and the last `cc_job_t`).

`scene_setGenType()` writes `host_type` and calls `gen_sceneSettingChanged()`, as the
firmware setter does (S-3). The pattern stand-ins return `host_trig`/`host_spec`.

**The test file** includes, in order:
1. `gen_host.h`, `gen_pd.h`, `gen_cfg.h`, `gen_cc.h`;
2. `GeneratorEngine.host.h`;
3. `GeneratorEngine.host.c`.

At step 4 the registry's arp slot is `0` (G-2), so `gen_typeDesc(GEN_TYPE_ARP)` falls
back to `off`, and neither `gen_typeArp` nor `arp_liveStep` is referenced yet. A-1 and
A-4 add those references at step 8, and A-10 then compiles the real arp into this test.

**Laws (part 1, written at step 4):**
- **GE-1 (off everywhere):** after `gen_init()` and seven `gen_service()` calls with
  every type `off`:
  - `gen_activeMask`, `gen_readyMask`, `gen_passMask` and `gen_atoOffMask` are all 0;
  - `gen_readStep()` returns 0 with the default specials (63/100/0/0/0/0/100).
- **GE-4 (packing):** with a test field descriptor holding two parts
  `{ {1, 4, 3}, {0, 6, 1} }` (the `in3` shape of §6.3), `gen_fieldSet()` of every value
  0..13 into lanes pre-filled with `0x7F`:
  - `gen_fieldGet()` reads the value back;
  - only bits 4..6 of lane 1 and bit 6 of lane 0 change;
  - the return mask is `0x03`;
  - value 15 is clamped to 13.
- **GE-5 (Morph):** `gen_morphLanes()` is static in the included text, so the test calls
  it directly. With an ordered field 0..15 from 2 to 10:
  - amount 0 → 2, 255 → 10, 128 → 6 (rounding as §4.3);
  - a `GEN_FIELD_ZERO_OFF` field 0 → 5 gives 0 at amount 127 and 5 at 128;
  - an unordered field switches at 128.
- **GE-8 (overrides):** `gen_setStepOverride(2, 1, 0x55)` sets request bit 2, and
  `gen_effectiveLanes(2, s, out)` gives `out[1] == 0x55`. Then
  `gen_clearAllStepOverrides()` sets request bit 2 again, and lane 1 returns to the
  Normal value.

Part 2 (GE-2, GE-3, GE-6, GE-7) needs a building type and is added at step 8 (A-10).

---

## 5. Sequencer read routing and the `ato` gate (`Core/Sequencer/sequencer.c`)

With every generator `off`, each routed read takes its first branch and calls exactly
what the line called before. Gate (§11.2): the TIM3 body changes only at these sites.

### R-1 — `sequencer.c:3504` — **Add** (three helpers before `static void seq_advanceTrackStep(uint8_t track)`)

```c
/*
 * Is the track's playback routed through its generator? (S106 P1)
 *
 * What: 1 when the track's generator is on and either builds output (not
 * passing through) or a MIDI hold drives its live arp; 0 when the track
 * plays its Pattern (no generator, or all intervals off, plan G22). Inputs:
 * the GeneratorEngine TIM3 masks. Context: TIM3 and foreground (byte reads).
 */
static uint8_t seq_trackRouted(uint8_t track)
{
	const uint8_t bit = (uint8_t)(1u << track);

	return (uint8_t)((gen_activeMask & bit) != 0u &&
	                 ((gen_passMask & bit) == 0u ||
	                  (gen_liveMask & bit) != 0u));
}

/*
 * One step of a track as it plays (S106 P1; plan §4.5).
 *
 * What: the trigger bit and specials of step `step` of `track`: from the
 * played Scene's Pattern when the track is not routed, else from the
 * generator store or the live arp (gen_readStep()). advanceLive is 1 only
 * at the track's step event, so the live arp moves on once per step; every
 * re-read of the same step (deferred fire, ramp prediction, muted probe)
 * passes 0. Why: one reader instead of separate trigger and specials calls,
 * so a step is read once per event and the live arp cannot advance twice.
 * Inputs: track 0..6, step 0..127, advanceLive. Output: trigger 0/1, *sp.
 * Context: TIM3 (seq_advanceTrackStep(), seq_fireDeferred(), the ramp
 * prediction).
 */
static uint8_t seq_stepRead(uint8_t track, uint8_t step, uint8_t advanceLive,
                            pat_step_specials_t *sp)
{
	const uint8_t scene = seq_perTrackPattern[track];

	if (!seq_trackRouted(track)) {
		*sp = pat_readStepSpecials(scene, track, step);
		return pat_isStepActive(track, step, scene);
	}
	return gen_readStep(track, step, advanceLive, sp);
}

/*
 * The automation gate (S106 P1; plan G3, FQ5).
 *
 * What: 0 when the track's generator is on (pass-through included) and its
 * `ato` is off: none of the track's step automation is queued, counted or
 * paired. Otherwise the Pattern count as before. Why: "ato = on means read
 * the automation, ato = off means don't" whenever the type is not off. Lanes
 * stored on other tracks' steps still apply (the targets are Scene-wide).
 */
static uint8_t seq_trackReadsAutomation(uint8_t track)
{
	return (uint8_t)((gen_atoOffMask & (uint8_t)(1u << track)) == 0u);
}

static uint8_t seq_stepAutomationCount(uint8_t track, uint8_t step)
{
	if (!seq_trackReadsAutomation(track))
		return 0u;
	return pat_stepAutomationCount(seq_perTrackPattern[track], track, step);
}
```

### R-2 — `sequencer.c:3664–3690` — **Modify** (the muted self-mute probe)

Replace the `if (track_muted) { ... }` block:

```c
		if (track_muted) {
			/*
			 * S106 P1: the probe reads the step as it plays (seq_stepRead(),
			 * advanceLive 0), so a generated condition can bypass the mute
			 * like a Pattern one. A Pattern step without a block reads the
			 * default condition 0, which is not a self-mute condition, so
			 * the result equals the former address-bit pre-test.
			 */
			pat_step_specials_t msp;
			uint8_t cond;
			uint8_t self_mute = 0u;

			(void)seq_stepRead(track, (uint8_t)seq_stepIndex[track], 0u, &msp);
			cond = msp.condition;
			/*
			 * Self-mute conditions (S080 B4; S104 P1 shifts them +1
			 * behind !1-): 28..34 "this voice muted", 35..41 "this
			 * voice not muted", voice = cond - 28 or cond - 35.
			 */
			if (cond >= 28u && cond <= 34u &&
			    (uint8_t)(cond - 28u) == track)
				self_mute = 1u;
			else if (cond >= 35u && cond <= 41u &&
			    (uint8_t)(cond - 35u) == track)
				self_mute = 1u;
			if (self_mute &&
			    seq_evaluateStepCondition(&msp, track))
				process_step = 1u;
		}
```

### R-3 — `sequencer.c:3714–3718` — **No change** (the muted recording track's fired bit)

It keeps reading the Pattern: live record works on the Pattern only (plan G30).

### R-4 — `sequencer.c:3724–3741` — **Modify** (the step read, the fired bit)

Replace from `pat_step_specials_t sp = pat_readStepSpecials(` through the
`rec_fired = (uint8_t)(step_allowed && ... );` statement:

```c
		/*
		 * S106 P1: the step as it plays - Pattern, generator store or live
		 * arp - read once for the whole step event (seq_stepRead(),
		 * advanceLive 1). step_on replaces the three later trigger-bit reads.
		 * The condition is evaluated on the played specials, so a generated
		 * `lst` chain follows its base step (plan G18).
		 */
		pat_step_specials_t sp;
		const uint8_t step_on = seq_stepRead(track,
		    (uint8_t)seq_stepIndex[track], 1u, &sp);
		uint8_t step_allowed = seq_evaluateStepCondition(&sp, track);
		/* Set when this step's own trigger is deferred (A1-3b); the step-allowed
		 * automation block below is then skipped so the entries queue at the
		 * deferred fire instead. */
		uint8_t deferred_this_step = 0u;
		/* Set when this step's stored trigger is suppressed (C-9c). */
		uint8_t trigger_suppressed = 0u;
		/* S106 P1: this step's played trigger fires (roll carry, below). */
		const uint8_t step_fires = (uint8_t)(step_allowed && step_on);

		/*
		 * Fired bit: bit 15 set and the condition passed, known at the step start
		 * whether or not the trigger is deferred (S081 §9.1a, C-9a).
		 * S106 P1: on a routed track the ring reports the Pattern step (live
		 * record works on the Pattern only, plan G30), evaluated without
		 * side effects so the played condition's counters are not touched
		 * twice (seq_conditionPassesPure()).
		 */
		if (seq_trackRouted(track)) {
			pat_step_specials_t psp = pat_readStepSpecials(
			    seq_perTrackPattern[track], track, (uint8_t)seq_stepIndex[track]);

			rec_fired = (uint8_t)(pat_isStepActive(track,
			                          (uint8_t)seq_stepIndex[track],
			                          seq_perTrackPattern[track]) &&
			                      seq_conditionPassesPure(&psp, track));
		} else {
			rec_fired = step_fires;
		}
```

### R-5 — `sequencer.c:3764–3770` — **Modify** (the roll cut)

```c
		if (seq_rollActive[track] && sp.roll == 0u && step_on &&
		    step_allowed) {
			seq_rollActive[track] = 0u;
			seq_rollWindow[track] = 0u;
		}
```

(K-3 changes `sp.roll == 0u` to the rate test at step 7.)

### R-6 — `sequencer.c:3823–3828` — **Modify** (the carry test reads the played trigger)

```c
		if ((seq_rollActive[track] & SEQ_ROLL_CARRY) != 0u &&
		    !(step_fires && !trigger_suppressed &&
		      ((seq_eraseFullMask | seq_eraseSpecialsMask) &
		       (uint8_t)(1u << track)) == 0u &&
		      seq_rollCarries(track, &sp)))
			seq_rollActive[track] &= (uint8_t)~SEQ_ROLL_CARRY;
```

Add to the block comment above it (`:3800–3822`): "S106 P1: `step_fires` (the played
trigger) replaces `rec_fired`, which on a generator track reports the Pattern."

### R-7 — `sequencer.c:3830–3855` — **Modify** (erase and trigger decisions)

Replace the opening `if (pat_isStepActive(...)) {` and the two erase branches, down to
the `} else if (step_allowed && !trigger_suppressed) {` that opens the trigger block,
with:

```c
		/*
		 * Erase and fire decisions (S106 P1, schedule SD5).
		 *
		 * What: on a track that plays its Pattern, nothing changes: an active
		 * step is erased while an erase gesture holds the track, else it fires.
		 * On a routed (generator) track the two are independent: an erase
		 * acts on the Pattern step (the generator's input, gated by the
		 * Pattern's own bit), and the generated trigger still fires; the
		 * output follows at the next rebuild (pat_setStepActive() reaches
		 * pat_markSceneDirty(), which requests it). Why: plan §4.5 - live
		 * erase acts on the Pattern.
		 */
		{
		const uint8_t bit = (uint8_t)(1u << track);
		const uint8_t erase_bits = (uint8_t)((seq_eraseFullMask |
		                                      seq_eraseSpecialsMask) & bit);
		uint8_t erase_now;
		uint8_t fire_now;

		if (seq_trackRouted(track)) {
			erase_now = (uint8_t)(erase_bits != 0u &&
			    pat_isStepActive(track, (uint8_t)seq_stepIndex[track],
			                     seq_perTrackPattern[track]));
			fire_now = step_on;
		} else {
			erase_now = (uint8_t)(erase_bits != 0u && step_on);
			fire_now = (uint8_t)(erase_bits == 0u && step_on);
		}
		if (erase_now) {
			if ((seq_eraseFullMask & bit) != 0u) {
				/* (the existing "Live erase (full)" comment and two calls) */
				pat_setStepActive(seq_perTrackPattern[track], track,
				                  (uint8_t)seq_stepIndex[track], 0u);
				patSvc_enqueueErase(seq_perTrackPattern[track], track,
				                    (uint8_t)seq_stepIndex[track]);
			} else {
				/* S081 G-5: specials erase keeps automation; TIM3 clears bit 15. */
				pat_setStepActive(seq_perTrackPattern[track], track,
				                  (uint8_t)seq_stepIndex[track], 0u);
				patSvc_enqueueEraseSpecials(seq_perTrackPattern[track], track,
				                            (uint8_t)seq_stepIndex[track]);
			}
		}
		if (fire_now && step_allowed && !trigger_suppressed) {
```

The trigger block body (`:3856–3969`) is unchanged, and so is the brace count:
- `:3970`, which closed `} else if (step_allowed && !trigger_suppressed) {`, now closes
  `if (fire_now && ...) {`;
- `:3971`, which closed `if (pat_isStepActive(...)) {`, now closes the new `{` scope
  opened above `const uint8_t bit`.

### R-8 — `sequencer.c:3004` — **Add** (the gate at the top of `seq_queueStepAutomations()`)

After the local declarations:

```c
    /*
     * S106 P1 (plan G3): a generator track with `ato` off reads none of its
     * Pattern automation. Gating here covers every caller (the step event
     * and seq_fireDeferred()).
     */
    if (!seq_trackReadsAutomation(track))
        return;
```

`seq_trackReadsAutomation()` is defined after this function (R-1). Add its prototype to
the forward declarations at `:1849`:

```c
static uint8_t seq_trackReadsAutomation(uint8_t track);   /* S106 P1 */
```

### R-9 — `sequencer.c:4011–4014` — **Modify** (the early-flush count)

```c
            if (seq_trackShufflePending[track] && !deferred_this_step &&
                seq_stepAutomationCount(track,
                                        (uint8_t)seq_stepIndex[track]) != 0u)
                seq_fireDeferred(track);
```

### R-10 — `sequencer.c:4734–4757` and `:6747–6759` — **Modify** (ramp prediction; deferred fire)

`seq_rampPredict()`:

```c
    if (seq_stepAutomationCount(track, (uint8_t)seq_stepIndex[track]) == 0u)
        return;
    if ((seq_mutedTracks & bit) || (seq_eraseFullMask & bit))
        return;
    b = seq_rampNextStep(track, region, &repeatInc);
    if (b < 0 || seq_stepAutomationCount(track, (uint8_t)b) == 0u)
        return;
    {
        /* S106 P1: B as it will play (generator store or Pattern). */
        const uint8_t b_on = seq_stepRead(track, (uint8_t)b, 0u, &spb);

        if (!seq_rampConditionPredict(&spb, track, repeatInc))
            return;
        interval = stepScale_ticksQ8(seq_effectiveTrackScale[track]);
        r = seq_trackAccumulator[track];
        ticksToB = (interval > r) ? (uint16_t)((interval - r + 255u) >> 8u) : 1u;
        /* B's automation is deferred with B's trigger (shuffle + micro-timing). */
        if (b_on && (seq_eraseSpecialsMask & bit) == 0u) {
```

The rest of the function body is unchanged. Close the added `{` before
`ctx->endQ4 = ...`. The local `uint8_t scene` becomes unused; remove it.

`seq_fireDeferred()`, the two re-reads:

```c
	if (roll) {
		/* S106 P1: the deferred step as it plays (advanceLive 0: the live
		 * arp already moved on at the step event). */
		pat_step_specials_t sp;

		(void)seq_stepRead(track, step, 0u, &sp);
		seq_rollBegin(track, &sp);
	} else {
		/* S096 P3: a plain deferred fire starts the step's length window
		 * (re-reads the specials: no stored fill, 0 B). */
		pat_step_specials_t sp;

		(void)seq_stepRead(track, step, 0u, &sp);
		seq_triggerVoice(track, seq_trackShuffleVel[track],
		                 seq_trackShuffleNote[track], 1);
		seq_lenStart(track, sp.fill);
	}
```

Step 7 (K-3) replaces the `seq_triggerVoice()` / `seq_lenStart()` pair with
`seq_firePlainStep(track, sp.roll, seq_trackShuffleVel[track], seq_trackShuffleNote[track], sp.fill)`,
and step 9 (L-3) changes that helper for `leg`/`sus`.

### R-11 — host test `seq_routing` — **New file** `tools/dsp_test/modules/seq_routing.c` and a Makefile rule

```make
# S106 P1: the routed step read and the ato gate (R-1). Break: dropping the
# pass-through test must fail RO-3.
seq_routing: | $(GEN)
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/PatternData.h \
	  --macro NUM_TRACKS --typedef pat_step_specials_t --out $(GEN)/ro_pd.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_trackRouted --func seq_stepRead \
	  --func seq_trackReadsAutomation --func seq_stepAutomationCount \
	  --out $(GEN)/seq_routing_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/seq_routing.c -o build/seq_routing -lm
	./build/seq_routing
	mkdir -p build/break_routing
	sed 's/((gen_passMask & bit) == 0u ||/(1u ||/' \
	  $(GEN)/seq_routing_funcs.c > build/break_routing/seq_routing_funcs.c
	@grep -q '(1u ||' build/break_routing/seq_routing_funcs.c || \
	  { echo "seq_routing_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_routing $(HOSTFLAGS) -I$(GEN) modules/seq_routing.c \
	  -o build/seq_routing_break -lm
	@if ./build/seq_routing_break >/dev/null 2>&1; then \
	  echo "seq_routing_break: FAILED (pass-through was not caught)"; \
	  exit 1; else echo "seq_routing_break: caught (RO-3 fails as expected)"; fi
```

The sed's pattern is R-1's `seq_trackRouted()` line `((gen_passMask & bit) == 0u ||`.

**Stand-ins (the test file):**
- the masks `gen_activeMask`, `gen_passMask`, `gen_liveMask`, `gen_atoOffMask`;
- `seq_perTrackPattern[7]`;
- `pat_readStepSpecials()`, `pat_isStepActive()` and `pat_stepAutomationCount()` over a
  host Pattern image that marks each record "from Pattern";
- `gen_readStep()`, which records `(track, step, advanceLive)` and returns a record
  marked "from generator".

**Laws:**
- **RO-1:** an `off` track (no mask bit) returns the Pattern's trigger and specials, and
  never calls `gen_readStep()`.
- **RO-2:** an active, non-pass track calls `gen_readStep()` exactly once, with the
  `advanceLive` it was given (0 and 1 both tested).
- **RO-3:** an active pass-through track reads the Pattern.
- **RO-4:** an active pass-through track with its live bit set calls `gen_readStep()`.
- **RO-5:** with `gen_atoOffMask` bit t set, `seq_stepAutomationCount(t, s)` is 0 for a
  step whose Pattern count is 3, pass-through included. With the bit clear it is 3.

---

## 6. The Generator page (menu, buttons, LEDs, MIDI Learn)

### M-1 — `Core/Hardware/frontPanel/buttonHandler.h:24` — **Modify** (name mode 0x06)

```c
/*
 * SHIFT+MODE STEP selects the Generator page (S106 P1). Mode 6 was the SOM
 * generator until S097 and unused until S106. The shifted mode arithmetic
 * (mode + 4) & 7 of handleModeButtons() lands here.
 */
#define SELECT_MODE_GEN         0x06
```

### M-2 — `Core/Hardware/frontPanel/buttonHandler.c:2797–2808` — **Remove** (the S097 early return)

Remove the block comment "SHIFT+MODE STEP has no action (S097)" and the two lines
`if (buttonHandler_getShift() && mode == SELECT_MODE_STEP) return;`. The press then
falls through the latched-surface close (`:2809–2819`) and the shifted assignment at
`:2867` sets `SELECT_MODE_GEN`.

### M-3 — `buttonHandler.c:2925` — **Add** (the mode case, after `case SELECT_MODE_FX: ... break;`)

```c
    case SELECT_MODE_GEN:
        /*
         * SHIFT+MODE STEP: the Generator page (S106 P1; plan §5.1).
         *
         * What: clears the step/SELECT rows and opens GENERATOR_PAGE for the
         * active track; the page paints the generated triggers on the SEQ row
         * (menu_switchPage() -> menuGenerator_renderSeqLeds()). Why: plan G12.
         * SHIFT is still held from the chord; the Morph view turns on only on
         * a later SHIFT press (the press handler), so this entry shows Normal
         * values. Affiliates: menuGenerator.c, menu_switchPage().
         */
        led_clearSequencerLeds();
        led_clearSelectLeds();
        menu_switchPage(GENERATOR_PAGE);
        break;
```

### M-4 — `buttonHandler.c:2954` `handleSelectButton()` — **Add** (two cases)

In the SHIFT switch, after `case SELECT_MODE_VOICE: buttonHandler_selectBar(selectNr); break;`:

```c
        case SELECT_MODE_GEN:
            /* S106 P1: SHIFT+SELECT chooses the viewed bar of the generated
             * output (the SEQ row), as in VOICE mode. */
            buttonHandler_selectBar(selectNr);
            menu_generatorRefreshLeds();
            break;
```

In the plain switch, after the `case SELECT_MODE_VOICE:` block:

```c
    case SELECT_MODE_GEN:
        /* S106 P1: SELECT 1/2 choose the page halves (static-page geometry,
         * schedule SD1). */
        menu_switchSubPage(selectNr);
        led_setActiveSelectButton(menu_getSubPage());
        menu_repaintAll();
        break;
```

### M-5 — `buttonHandler.c:2528`, `:2641` — **Add** (SEQ press and release in mode 6)

`buttonHandler_seqButtonPressed()`, plain switch, before `default:`:

```c
        case SELECT_MODE_GEN:
            /*
             * S106 P1 (plan Q16): SEQ buttons select steps for held-step lane
             * automation. A press arms the shared hold timer; at the hold
             * threshold menu_genOverlayHoldExpired() opens the overlay. The
             * press never toggles a step: the Pattern is edited in STEP mode.
             */
            if (menu_voiceAutoOverlayActive())
                buttonHandler_buttonTimerStepNr = TIMER_ACTION_OCCURED;
            else
                buttonHandler_setTimeraction(
                    buttonHandler_visibleStep(seqButtonPressed));
            break;
```

`buttonHandler_seqButtonReleased()`, plain switch, before `default:`:

```c
    case SELECT_MODE_GEN:
        /* S106 P1: an overlay-owned release is consumed; a short tap only
         * clears its timer (no step toggle). */
        if (menu_voiceAutoOverlayActive()) {
            buttonHandler_buttonTimerStepNr = TIMER_ACTION_OCCURED;
            return;
        }
        (void)buttonHandler_TimerActionOccured();
        break;
```

### M-6 — `buttonHandler.c:885–902` — **Add** (`buttonHandler_armTimerActionStep()`: the hold threshold)

After the `SELECT_MODE_FX` branch:

```c
    if (bh_state.selectButtonMode == SELECT_MODE_GEN) {
        /* S106 P1: the hold opens the Generator page's held-step overlay. */
        menu_genOverlayHoldExpired();
        return;
    }
```

### M-7 — `buttonHandler.c:4101` (SHIFT press) and `:4531` (SHIFT release) — **Add**

Press switch, before `case SELECT_MODE_STEP:`:

```c
        case SELECT_MODE_GEN:
            /* S106 P1 (plan §5.3): hold SHIFT on the Generator page to show and
             * edit the lanes' Morph endpoints, field by field. */
            menu_setGenShowMorph(1u);
            break;
```

Release switch, before `case SELECT_MODE_STEP:`:

```c
        case SELECT_MODE_GEN:
            /* S106 P1: SHIFT release returns to the Normal lanes. */
            menu_setGenShowMorph(0u);
            break;
```

### M-8 — `Core/Hardware/frontPanel/ledHandler.c:1243`, `:1416–1418` — **Modify**

```c
    case 6: led_setBlinkLed(LED_MODE3, 1); break;  /* S106 P1: Generator (SHIFT+MODE STEP) */
```

and the chase condition:

```c
        /* S106 P1: the Generator page shows the chase over the generated
         * output (plan G29). */
        if ((menu_activePage < MENU_MIDI_PAGE) ||
            (menu_activePage == SEQ_PAGE) ||
            (menu_activePage == EUKLID_PAGE) ||
            (menu_activePage == GENERATOR_PAGE)) {
```

### M-9 — `Core/Menu/menu.h:89–94` and the prototype block — **Modify / Add**

The page enum:

```c
    /*
     * The Generator page (S106 P1; SHIFT+MODE STEP, select mode 6). It reuses
     * the id of the S097-archived SOM page, so EFFECT_PAGE keeps its value.
     * Cells are resolved by menuGenerator.c, not by the static page table.
     */
    GENERATOR_PAGE,
```

After `uint8_t menu_voiceAutoOverlayActive(void);`:

```c
/*
 * Generator page hooks (S106 P1).
 * menu_genOverlayHoldExpired(): the SEQ hold threshold in mode 6 opens the
 *   held-step lane overlay (ButtonHandler).
 * menu_setGenShowMorph(): SHIFT press/release in mode 6 (the Morph view).
 * menu_generatorRefreshLeds(): repaint the SEQ row with the generated
 *   output of the active track (bar change, track change, rebuild).
 */
void menu_genOverlayHoldExpired(void);
void menu_setGenShowMorph(uint8_t on);
void menu_generatorRefreshLeds(void);
```

`menu.h:94` is the only code use of `SOM_PAGE` (grep of `Core/`); `menuPages.h:28–30`
names it in a comment (M-29).

### M-10 — `Core/Menu/menuGenerator.h` — **New file**

```c
/*
 * Core/Menu/menuGenerator.h - the Generator page owner (S106 P1).
 *
 * What: resolves the Generator page's cells for the active track (the
 * `gen` type cell, the type's field cells, its fixed cells, `ato` and the
 * `cmt` commit cell), their values, names, clamps and commits, the `gen`
 * browse transaction, the SHIFT Morph view, the commit action and the SEQ
 * row (the generated output, plan G29).
 * Why a module: as menuEffects.c, so menu.c keeps only the generic renderer,
 * encoder and pot plumbing and delegates through MENU_CELL_GENERATOR.
 * Layout (schedule SD1): linear cell index L = sub_page * 8 + position;
 * L 0 = gen, 1..F = fields, then fixed, then ato, then cmt. For the arp:
 * SELECT 1 = gen in1 in2 in3 | oct dir vel stp, SELECT 2 = nln ato cmt.
 * Type off shows `gen` only (plan G12).
 * Scene: the active Scene (scene_getActiveIndex()); edits fan out through
 * bank_editTargetMask() to the Scenes whose track has the same type (Q9,
 * schedule SD2). Track: menu_getActiveVoice().
 * Context: foreground only. Affiliates: menu.c (GENERATOR_PAGE branches),
 * GeneratorEngine.c, buttonHandler.c (mode 6), MidiLearn.c (field rows).
 */
#ifndef MENU_GENERATOR_H_
#define MENU_GENERATOR_H_

#include <stdint.h>

typedef enum {
    MENU_GEN_CELL_NONE = 0,
    MENU_GEN_CELL_TYPE,      /* `gen`: browse on click-in, commit on click-out */
    MENU_GEN_CELL_FIELD,     /* index = field 0..field_count-1 */
    MENU_GEN_CELL_FIXED,     /* index = fixed 0..fixed_count-1 */
    MENU_GEN_CELL_ATO,       /* `ato` */
    MENU_GEN_CELL_COMMIT     /* `cmt`: click starts the commit job */
} menuGenerator_cell_kind_t;

typedef struct {
    uint8_t kind;
    uint8_t index;
} menuGenerator_cell_t;

/* menuGenerator_editModeChanged() / _service() action bits. */
#define MENU_GEN_ACT_REPAIR     0x01u   /* layout changed: reset the cursor */
#define MENU_GEN_ACT_EXIT_EDIT  0x02u   /* leave the clicked-in view */
#define MENU_GEN_ACT_REPAINT    0x04u   /* repaint the page */
#define MENU_GEN_ACT_LEDS       0x08u   /* repaint the SEQ row */

void menuGenerator_enter(void);
void menuGenerator_leave(void);
uint8_t menuGenerator_resolveCell(uint8_t sub_page, uint8_t position,
                                  menuGenerator_cell_t *out);
uint16_t menuGenerator_cellValue(const menuGenerator_cell_t *cell);
void menuGenerator_clampValue(const menuGenerator_cell_t *cell, uint16_t *value);
uint8_t menuGenerator_cellCommit(const menuGenerator_cell_t *cell,
                                 uint16_t value, uint8_t panel);
uint8_t menuGenerator_formatValue3(const menuGenerator_cell_t *cell,
                                   uint8_t value, char *dst);
void menuGenerator_shortName(const menuGenerator_cell_t *cell, char *dst);
uint8_t menuGenerator_paintEditView(const menuGenerator_cell_t *cell);
uint8_t menuGenerator_editModeChanged(uint8_t edit_active,
                                      const menuGenerator_cell_t *cell);
void menuGenerator_typeBrowse(int8_t inc);
void menuGenerator_setShowMorph(uint8_t on);
uint8_t menuGenerator_showMorph(void);
uint8_t menuGenerator_service(void);
void menuGenerator_renderSeqLeds(void);
void menuGenerator_onTrackChanged(void);

/*
 * Field lanes and held-step edits (menu.c's gn_* overlay family).
 * menuGenerator_fieldLanes(): the Scene target IDs of a field's one or two
 *   lanes (ids[0] = part 0); returns the count (0 for non-field cells).
 * menuGenerator_heldValue(): the field's new value: its value in the seed
 *   image `seed` (the newest held step's stored lanes, else the effective
 *   lanes) plus `delta`, clamped to the field's range.
 * menuGenerator_heldPut(): writes `value` into the field's bits of one held
 *   step's own lane image `lanes` (that step's stored lanes, else the
 *   effective lanes) and returns the mask of the lanes it touched. The caller
 *   applies it to each held step separately, so a lane shared with another
 *   field keeps that step's own bits of the other field (plan Q16).
 */
uint8_t menuGenerator_fieldLanes(const menuGenerator_cell_t *cell,
                                 uint16_t ids[2]);
uint8_t menuGenerator_heldValue(const menuGenerator_cell_t *cell,
                                const uint8_t seed[4], int16_t delta);
uint8_t menuGenerator_heldPut(const menuGenerator_cell_t *cell, uint8_t value,
                              uint8_t lanes[4]);

/*
 * MIDI Learn of a field (plan G33, FQ11; schedule SD6).
 * menuGenerator_learnTag(): 0x80 | type << 3 | field for a field cell, else
 *   0. MidiLearn stores it in a Scene row's type byte.
 * menuGenerator_commitFieldFromMidi(): a CC on a field row: the 7-bit value
 *   scaled onto the field's range, committed as a menu edit (fan-out, R12,
 *   recording) on `track`; refused when the track's type is not `type`.
 */
uint8_t menuGenerator_learnTag(const menuGenerator_cell_t *cell);
uint8_t menuGenerator_commitFieldFromMidi(uint8_t track, uint8_t type,
                                          uint8_t field, uint8_t value7);

#endif /* MENU_GENERATOR_H_ */
```

### M-11 — `Core/Menu/menuGenerator.c` — **New file**

```c
/*
 * Core/Menu/menuGenerator.c - the Generator page owner (S106 P1).
 * Contract: menuGenerator.h.
 */
#include "menuGenerator.h"
#include "GeneratorEngine.h"
#include "SceneData.h"
#include "SceneModTargets.h"
#include "BankData.h"
#include "LiveRecord.h"
#include "sequencer.h"
#include "ledHandler.h"
#include "buttonHandler.h"
#include "menu.h"
#include "MenuText.h"
#include <string.h>

/*
 * Page state (S106 P1; RAM 6 B SRAM1, approved row M).
 *
 * menuGenerator_typeEdit / _typeCandidate: the open `gen` browse (as the
 * Effect `typ`): the candidate is shown, and committed on click-out only
 * (plan G13). menuGenerator_showMorphView: SHIFT held (plan §5.3).
 * menuGenerator_commitState: 0 idle, 1 running ("..."), 2 refused ("--").
 * A refusal at the click or at the job's start shows "--" until the cell is
 * clicked again, the track changes or the page is entered (schedule SD15).
 * menuGenerator_lastType: the track's type at the last paint (a type change
 * elsewhere repairs the cursor).
 */
static uint8_t menuGenerator_typeEdit;
static uint8_t menuGenerator_typeCandidate;
static uint8_t menuGenerator_showMorphView;
static uint8_t menuGenerator_commitState;
static uint8_t menuGenerator_lastType;
static uint8_t menuGenerator_ledValid;

static uint8_t mg_track(void)  { return menu_getActiveVoice(); }
static uint8_t mg_scene(void)  { return scene_getActiveIndex(); }
static uint8_t mg_type(void)   { return scene_getGenType(mg_scene(), mg_track()); }
static const gen_type_desc_t *mg_desc(void) { return gen_typeDesc(mg_type()); }

static void mg_copyField(char *dst, const char *src, uint8_t width)
{
    uint8_t i = 0u;

    while (src && i < width && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    while (i < width)
        dst[i++] = ' ';
}

/* The lane image shown (Normal, or Morph endpoints while SHIFT is held). */
static void mg_lanes(uint8_t scene, uint8_t track, uint8_t morph,
                     uint8_t out[GEN_LANES])
{
    uint8_t l;

    for (l = 0u; l < GEN_LANES; l++)
        out[l] = morph ? scene_getGenLaneMorph(scene, track, l)
                       : scene_getGenLane(scene, track, l);
}

void menuGenerator_enter(void)
{
    menuGenerator_typeEdit = 0u;
    menuGenerator_showMorphView = 0u;
    menuGenerator_commitState = 0u;
    menuGenerator_lastType = mg_type();
    menuGenerator_ledValid = 0u;
}

void menuGenerator_leave(void)
{
    /* Leaving abandons an open browse and the Morph view (as menuEffects). */
    menuGenerator_typeEdit = 0u;
    menuGenerator_showMorphView = 0u;
}

uint8_t menuGenerator_resolveCell(uint8_t sub_page, uint8_t position,
                                  menuGenerator_cell_t *out)
{
    const gen_type_desc_t *d = mg_desc();
    const uint8_t type = menuGenerator_typeEdit ? menuGenerator_typeCandidate
                                                : mg_type();
    uint16_t at = (uint16_t)(sub_page * 8u + position);

    out->kind = MENU_GEN_CELL_NONE;
    out->index = 0u;
    if (at == 0u) {
        out->kind = MENU_GEN_CELL_TYPE;
        return 1u;
    }
    /* While browsing, or for type off, only `gen` exists (plan G12). */
    if (menuGenerator_typeEdit || type == GEN_TYPE_OFF)
        return 0u;
    at--;
    if (at < d->field_count) {
        out->kind = MENU_GEN_CELL_FIELD;
        out->index = (uint8_t)at;
        return 1u;
    }
    at = (uint16_t)(at - d->field_count);
    if (at < d->fixed_count) {
        out->kind = MENU_GEN_CELL_FIXED;
        out->index = (uint8_t)at;
        return 1u;
    }
    at = (uint16_t)(at - d->fixed_count);
    if (at == 0u) {
        out->kind = MENU_GEN_CELL_ATO;
        return 1u;
    }
    if (at == 1u) {
        out->kind = MENU_GEN_CELL_COMMIT;
        return 1u;
    }
    return 0u;
}

uint16_t menuGenerator_cellValue(const menuGenerator_cell_t *cell)
{
    uint8_t lanes[GEN_LANES];

    switch (cell->kind) {
    case MENU_GEN_CELL_TYPE:
        return menuGenerator_typeEdit ? menuGenerator_typeCandidate : mg_type();
    case MENU_GEN_CELL_FIELD:
        mg_lanes(mg_scene(), mg_track(), menuGenerator_showMorphView, lanes);
        return gen_fieldGet(&mg_desc()->fields[cell->index], lanes);
    case MENU_GEN_CELL_FIXED:
        return scene_getGenFixed(mg_scene(), mg_track(), cell->index);
    case MENU_GEN_CELL_ATO:
        return scene_getGenAto(mg_scene(), mg_track());
    default:
        return 0u;
    }
}

void menuGenerator_clampValue(const menuGenerator_cell_t *cell, uint16_t *value)
{
    uint16_t max = 0u;

    switch (cell->kind) {
    case MENU_GEN_CELL_FIELD:
        max = (uint16_t)(mg_desc()->fields[cell->index].count - 1u);
        break;
    case MENU_GEN_CELL_FIXED:
        max = (uint16_t)(mg_desc()->fixed[cell->index].count - 1u);
        break;
    case MENU_GEN_CELL_ATO:
        max = 1u;
        break;
    case MENU_GEN_CELL_TYPE:
        max = (uint16_t)(GEN_TYPE_COUNT - 1u);
        break;
    default:
        break;
    }
    if (*value > max)
        *value = max;
}

/*
 * Commit a field value (S106 P1; plan §5.2, Q9, R12, G30).
 *
 * What: for every Scene in bank_editTargetMask() whose track has the active
 * Scene's type, rewrites the field's bits in that Scene's Normal lanes (or
 * Morph lanes in the Morph view) through scene_setGenLane*(). Then, for the
 * active Scene's lanes it touched: the R12 clear (the step overlay and its
 * restore bit), and in LATCH/OVERDUB the live-record report of each lane
 * (liveRec_paramIn(), panel source 0 or MIDI), which records to rtk as every
 * menu edit does. Morph-view edits are not recorded (as menu.c's
 * menu_liveRecRecordCell()). Returns nonzero when a byte changed.
 */
static uint8_t mg_commitField(uint8_t track, uint8_t type, uint8_t field,
                              uint8_t value, uint8_t panel)
{
    const gen_type_desc_t *d = gen_typeDesc(type);
    const uint8_t morph = (uint8_t)(panel && menuGenerator_showMorphView);
    const uint32_t mask = bank_editTargetMask();
    uint8_t touchedActive = 0u;
    uint8_t changed = 0u;
    uint8_t m;
    uint8_t l;

    if (field >= d->field_count)
        return 0u;
    for (m = 0u; m < SCENE_SLOT_TOTAL; m++) {
        uint8_t lanes[GEN_LANES];
        uint8_t before[GEN_LANES];
        uint8_t touched;

        if (((mask >> m) & 1u) == 0u || scene_getGenType(m, track) != type)
            continue;
        mg_lanes(m, track, morph, lanes);
        memcpy(before, lanes, GEN_LANES);
        touched = gen_fieldSet(&d->fields[field], value, lanes);
        for (l = 0u; l < GEN_LANES; l++) {
            if (((touched >> l) & 1u) == 0u || lanes[l] == before[l])
                continue;
            if (morph)
                scene_setGenLaneMorph(m, track, l, lanes[l]);
            else
                scene_setGenLane(m, track, l, lanes[l]);
            changed = 1u;
        }
        if (m == mg_scene())
            touchedActive = touched;
    }
    for (l = 0u; l < GEN_LANES; l++) {
        const uint16_t id = sceneModTarget_genLaneId(track, l);
        uint8_t index;

        if (((touchedActive >> l) & 1u) == 0u)
            continue;
        if (!morph) {
            gen_clearStepOverride(track, l);
            if (sceneModTarget_indexFromId(id, &index))
                seq_clearSceneAutomationBit(index);
            liveRec_paramIn(id, panel ? 0u : LIVEREC_SRC_MIDI);
        }
    }
    return changed;
}

uint8_t menuGenerator_cellCommit(const menuGenerator_cell_t *cell,
                                 uint16_t value, uint8_t panel)
{
    const uint8_t track = mg_track();
    const uint32_t mask = bank_editTargetMask();
    uint8_t m;

    switch (cell->kind) {
    case MENU_GEN_CELL_FIELD:
        return mg_commitField(track, mg_type(), cell->index, (uint8_t)value,
                              panel);
    case MENU_GEN_CELL_FIXED:
        for (m = 0u; m < SCENE_SLOT_TOTAL; m++)
            if (((mask >> m) & 1u) && scene_getGenType(m, track) == mg_type())
                scene_setGenFixed(m, track, cell->index, (uint8_t)value);
        return 1u;
    case MENU_GEN_CELL_ATO:
        for (m = 0u; m < SCENE_SLOT_TOTAL; m++)
            if ((mask >> m) & 1u)
                scene_setGenAto(m, track, (uint8_t)(value != 0u));
        return 1u;
    default:
        return 0u;   /* `gen` commits on click-out; `cmt` acts on click */
    }
}

uint8_t menuGenerator_formatValue3(const menuGenerator_cell_t *cell,
                                   uint8_t value, char *dst)
{
    const gen_type_desc_t *d = mg_desc();
    const gen_field_desc_t *f = 0;

    switch (cell->kind) {
    case MENU_GEN_CELL_TYPE:
        mg_copyField(dst, gen_typeDesc(value)->short3, 3u);
        return 1u;
    case MENU_GEN_CELL_ATO:
        mg_copyField(dst, value ? "on" : menuText_off, 3u);
        return 1u;
    case MENU_GEN_CELL_COMMIT:
        mg_copyField(dst, (menuGenerator_commitState == 1u) ? "..." :
                          (menuGenerator_commitState == 2u) ? " --" :
                          menuText_ok, 3u);
        return 1u;
    case MENU_GEN_CELL_FIELD:
        f = &d->fields[cell->index];
        break;
    case MENU_GEN_CELL_FIXED:
        f = &d->fixed[cell->index];
        break;
    default:
        return 0u;
    }
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    if (f->names) {
        mg_copyField(dst, f->names[value], 3u);
    } else {
        numtostrpu(dst, f->numbers ? f->numbers[value] : value, ' ');
    }
    return 1u;
}

void menuGenerator_shortName(const menuGenerator_cell_t *cell, char *dst)
{
    const gen_type_desc_t *d = mg_desc();

    switch (cell->kind) {
    case MENU_GEN_CELL_TYPE:   mg_copyField(dst, "gen", 3u); break;
    case MENU_GEN_CELL_FIELD:  mg_copyField(dst, d->fields[cell->index].name3, 3u); break;
    case MENU_GEN_CELL_FIXED:  mg_copyField(dst, d->fixed[cell->index].name3, 3u); break;
    case MENU_GEN_CELL_ATO:    mg_copyField(dst, "ato", 3u); break;
    case MENU_GEN_CELL_COMMIT: mg_copyField(dst, "cmt", 3u); break;
    default:                   mg_copyField(dst, "", 3u); break;
    }
}

/*
 * The clicked-in view (S106 P1; plan §5.2, G13).
 *
 * `gen`: row 0 "Generatr" / "Type", row 1 the candidate's 8-letter name
 * and its 3-letter name at column 13. A field: row 0 the type's name /
 * the field's long name, row 1 the value text at column 13. `ato`, `cmt`:
 * row 0 "Generatr" / "ReadAuto" or "Commit"; `cmt` shows the Load/Save
 * arrow and `ok` (menu.c:14358-14364 idiom). Returns 1 when painted.
 */
uint8_t menuGenerator_paintEditView(const menuGenerator_cell_t *cell)
{
    const gen_type_desc_t *d = mg_desc();
    char v3[3];

    memset(&editDisplayBuffer[0][0], ' ', 16u);
    memset(&editDisplayBuffer[1][0], ' ', 16u);
    switch (cell->kind) {
    case MENU_GEN_CELL_TYPE: {
        const gen_type_desc_t *c = gen_typeDesc(
            (uint8_t)menuGenerator_cellValue(cell));

        mg_copyField(&editDisplayBuffer[0][0], "Generatr", 8u);
        mg_copyField(&editDisplayBuffer[0][8], "Type", 8u);
        mg_copyField(&editDisplayBuffer[1][0], c->full8, 8u);
        mg_copyField(&editDisplayBuffer[1][13], c->short3, 3u);
        return 1u; }
    case MENU_GEN_CELL_FIELD:
        mg_copyField(&editDisplayBuffer[0][0], d->full8, 8u);
        mg_copyField(&editDisplayBuffer[0][8], d->fields[cell->index].long8, 8u);
        break;
    case MENU_GEN_CELL_FIXED:
        mg_copyField(&editDisplayBuffer[0][0], d->full8, 8u);
        mg_copyField(&editDisplayBuffer[0][8], d->fixed[cell->index].long8, 8u);
        break;
    case MENU_GEN_CELL_ATO:
        mg_copyField(&editDisplayBuffer[0][0], "Generatr", 8u);
        mg_copyField(&editDisplayBuffer[0][8], "ReadAuto", 8u);
        break;
    case MENU_GEN_CELL_COMMIT:
        mg_copyField(&editDisplayBuffer[0][0], "Generatr", 8u);
        mg_copyField(&editDisplayBuffer[0][8], "Commit", 8u);
        editDisplayBuffer[1][13] = ARROW_SIGN;
        mg_copyField(&editDisplayBuffer[1][14], menuText_ok, 2u);
        return 1u;
    default:
        return 0u;
    }
    (void)menuGenerator_formatValue3(cell,
                                     (uint8_t)menuGenerator_cellValue(cell), v3);
    memcpy(&editDisplayBuffer[1][13], v3, 3u);
    return 1u;
}

/*
 * The `gen` transaction and the `cmt` action (S106 P1; plan §5.2, §5.5).
 *
 * `gen`: click-in opens a browse on the current type; turning steps the
 * candidate without wrapping (menuGenerator_typeBrowse()); click-out commits
 * only a changed type. For every Scene in the edit mask it then writes the
 * type (scene_setGenType(); ato kept) and the new type's default lanes,
 * Morph lanes and fixed bytes (plan Q6), and returns REPAIR (the cell list
 * changed). `cmt`: a click-in requests the commit job (gen_requestCommit(),
 * step 10) and returns EXIT_EDIT, so the click is one action; a refusal
 * shows " --" (FQ2/FQ4).
 */
uint8_t menuGenerator_editModeChanged(uint8_t edit_active,
                                      const menuGenerator_cell_t *cell)
{
    if (edit_active) {
        if (cell && cell->kind == MENU_GEN_CELL_TYPE) {
            menuGenerator_typeEdit = 1u;
            menuGenerator_typeCandidate = mg_type();
        } else if (cell && cell->kind == MENU_GEN_CELL_COMMIT) {
            menuGenerator_commitState =
                gen_requestCommit(mg_track(), mg_scene()) ? 1u : 2u;
            return (uint8_t)(MENU_GEN_ACT_EXIT_EDIT | MENU_GEN_ACT_REPAINT);
        }
        return 0u;
    }
    if (!menuGenerator_typeEdit)
        return 0u;
    menuGenerator_typeEdit = 0u;
    if (menuGenerator_typeCandidate == mg_type())
        return MENU_GEN_ACT_REPAIR;
    {
        const uint8_t track = mg_track();
        const uint8_t type = menuGenerator_typeCandidate;
        const uint32_t mask = bank_editTargetMask();
        uint8_t lanes[GEN_LANES];
        uint8_t fixed[GEN_FIXED_PARAMS];
        uint8_t m, l;

        gen_typeDefaults(type, lanes, fixed);
        for (m = 0u; m < SCENE_SLOT_TOTAL; m++) {
            if (((mask >> m) & 1u) == 0u)
                continue;
            scene_setGenType(m, track, type);
            for (l = 0u; l < GEN_LANES; l++) {
                scene_setGenLane(m, track, l, lanes[l]);
                scene_setGenLaneMorph(m, track, l, lanes[l]);
            }
            for (l = 0u; l < GEN_FIXED_PARAMS; l++)
                scene_setGenFixed(m, track, l, fixed[l]);
        }
        menuGenerator_lastType = type;
    }
    return (uint8_t)(MENU_GEN_ACT_REPAIR | MENU_GEN_ACT_LEDS);
}

void menuGenerator_typeBrowse(int8_t inc)
{
    if (!menuGenerator_typeEdit)
        return;
    if (inc > 0 && menuGenerator_typeCandidate + 1u < GEN_TYPE_COUNT)
        menuGenerator_typeCandidate++;
    else if (inc < 0 && menuGenerator_typeCandidate > 0u)
        menuGenerator_typeCandidate--;
}

void menuGenerator_setShowMorph(uint8_t on)  { menuGenerator_showMorphView = (uint8_t)(on != 0u); }
uint8_t menuGenerator_showMorph(void)        { return menuGenerator_showMorphView; }

/*
 * Per-pass page service (S106 P1).
 *
 * What: a rebuild of the active track repaints the SEQ row; a type change
 * from elsewhere (AutoSave restore, MIDI-driven copy, Scene switch) repairs
 * the cursor; a finished commit (gen_commitState(), step 10) clears the
 * "..." state. Output: MENU_GEN_ACT_* bits for menu.c.
 */
uint8_t menuGenerator_service(void)
{
    uint8_t act = 0u;
    const uint8_t type = mg_type();

    if ((gen_takeUiChanged() >> mg_track()) & 1u || !menuGenerator_ledValid)
        act |= MENU_GEN_ACT_LEDS;
    if (type != menuGenerator_lastType && !menuGenerator_typeEdit) {
        menuGenerator_lastType = type;
        act |= (uint8_t)(MENU_GEN_ACT_REPAIR | MENU_GEN_ACT_REPAINT);
    }
    /*
     * A finished commit sets the type off (G42). If the type is still on
     * when the job is gone, the job refused at its start (the Scene switched
     * or the type changed while queued): show "--" (SD15).
     */
    if (menuGenerator_commitState == 1u && !gen_commitRunning()) {
        menuGenerator_commitState = (type == GEN_TYPE_OFF) ? 0u : 2u;
        act |= MENU_GEN_ACT_REPAINT;
    }
    return act;
}

/*
 * The SEQ row: the generated output of the active track for the viewed bar
 * (S106 P1; plan G29, §5.4). Every other mode shows the Pattern (unchanged).
 * The chase is drawn by the ledHandler chase layer (M-8).
 */
void menuGenerator_renderSeqLeds(void)
{
    const uint8_t track = mg_track();
    const uint8_t start = (uint8_t)(menu_currentBar * NUM_STEPS_PER_BAR);
    uint8_t i;

    for (i = 0u; i < NUM_STEPS_PER_BAR; i++)
        led_setValue(gen_outputBit(track, (uint8_t)(start + i)),
                     (uint8_t)(LED_STEP1 + i));
    menuGenerator_ledValid = 1u;
}

void menuGenerator_onTrackChanged(void)
{
    menuGenerator_typeEdit = 0u;
    menuGenerator_commitState = 0u;
    menuGenerator_lastType = mg_type();
    menuGenerator_ledValid = 0u;
}

uint8_t menuGenerator_fieldLanes(const menuGenerator_cell_t *cell,
                                 uint16_t ids[2])
{
    const gen_field_desc_t *f;
    uint8_t p;

    if (!cell || cell->kind != MENU_GEN_CELL_FIELD)
        return 0u;
    f = &mg_desc()->fields[cell->index];
    for (p = 0u; p < f->parts && p < 2u; p++)
        ids[p] = sceneModTarget_genLaneId(mg_track(), f->part[p].lane);
    return f->parts;
}

uint8_t menuGenerator_heldValue(const menuGenerator_cell_t *cell,
                                const uint8_t seed[4], int16_t delta)
{
    const gen_field_desc_t *f;
    int16_t v;

    if (!cell || cell->kind != MENU_GEN_CELL_FIELD)
        return 0u;
    f = &mg_desc()->fields[cell->index];
    v = (int16_t)((int16_t)gen_fieldGet(f, seed) + delta);
    if (v < 0)
        v = 0;
    if (v >= (int16_t)f->count)
        v = (int16_t)(f->count - 1u);
    return (uint8_t)v;
}

uint8_t menuGenerator_heldPut(const menuGenerator_cell_t *cell, uint8_t value,
                              uint8_t lanes[4])
{
    if (!cell || cell->kind != MENU_GEN_CELL_FIELD)
        return 0u;
    return gen_fieldSet(&mg_desc()->fields[cell->index], value, lanes);
}

uint8_t menuGenerator_learnTag(const menuGenerator_cell_t *cell)
{
    if (!cell || cell->kind != MENU_GEN_CELL_FIELD)
        return 0u;
    return (uint8_t)(0x80u | ((mg_type() & 0x0Fu) << 3u) | (cell->index & 7u));
}

uint8_t menuGenerator_commitFieldFromMidi(uint8_t track, uint8_t type,
                                          uint8_t field, uint8_t value7)
{
    const gen_type_desc_t *d = gen_typeDesc(type);

    if (track >= NUM_TRACKS ||
        scene_getGenType(scene_getActiveIndex(), track) != type ||
        field >= d->field_count)
        return 0u;
    /* Scale 0..127 onto 0..count-1 (the field's own range). */
    return mg_commitField(track, type, field,
        (uint8_t)(((uint16_t)value7 * d->fields[field].count) / 128u), 0u);
}
```

`gen_requestCommit()` and `gen_commitRunning()` are added at step 10 (C-3). Until then,
steps 6–9 build with two stubs at the end of `GeneratorEngine.c`. C-3 replaces them:

```c
/* Step 6 stubs, replaced by the commit job at step 10 (S106 P1). */
uint8_t gen_requestCommit(uint8_t track, uint8_t scene) { (void)track; (void)scene; return 0u; }
uint8_t gen_commitRunning(void) { return 0u; }
```

Declare both in `GeneratorEngine.h` (after `gen_takeUiChanged()`):

```c
/* The commit job (step 10): request (0 = refused) and running test. */
uint8_t gen_requestCommit(uint8_t track, uint8_t scene);
uint8_t gen_commitRunning(void);
```

### M-12 — `Core/Menu/menu.c:2197–2259` — **Modify** (cell kind and cell member)

```c
    MENU_CELL_EFFECT,
    /*
     * Generator page cell (S106 P1). Value, format, clamp and commit
     * delegate to menuGenerator.c through cell.gen (the `gen` type cell, a
     * field, a fixed byte, `ato` or `cmt`).
     */
    MENU_CELL_GENERATOR
} menu_cell_kind_t;
```

and in `menu_cell_t`, after `menuEffects_cell_t fx;`:

```c
    /* Generator page cell identity; meaningful only for MENU_CELL_GENERATOR. */
    menuGenerator_cell_t gen;
```

Add `#include "menuGenerator.h"` to `menu.c`'s include block.

### M-13 — `menu.c:4860` — **Add** (`menu_resolveCellAbsolute()`: the Generator branch)

After `if (subPage >= NUM_SUB_PAGES) return cell;`:

```c
    /*
     * S106 P1: the Generator page's cells come from menuGenerator.c. They are
     * resolved here (not in menu_resolveCell()), so has2ndPage(), the
     * populated-column helpers and the generic traversal see them through
     * the same function they use for static pages (schedule SD1).
     */
    if (menu_activePage == GENERATOR_PAGE) {
        if (position < MENU_STATIC_SUBPAGE_CELLS &&
            menuGenerator_resolveCell(subPage, position, &cell.gen))
            cell.kind = MENU_CELL_GENERATOR;
        return cell;
    }
```

### M-14 — `menu.c` five per-cell dispatchers — **Add** (one branch each, beside the `MENU_CELL_EFFECT` branch)

`menu_cellDtype()` (`:5385`):

```c
    /* S106 P1: Generator cells are plain indices; menuGenerator clamps. */
    if (cell->kind == MENU_CELL_GENERATOR)
        return DTYPE_0B127;
```

`menu_cellDisplayValue()` (`:5412`):

```c
    if (cell->kind == MENU_CELL_GENERATOR)
        return menuGenerator_cellValue(&cell->gen);
```

`menu_cellCommitValueEx()` (`:5548`):

```c
    /* S106 P1: Generator cells commit through menuGenerator (fan-out, R12,
     * recording inside); `panel` selects the Morph view and the source. */
    if (cell->kind == MENU_CELL_GENERATOR)
        return menuGenerator_cellCommit(&cell->gen, value, panel);
```

`menu_formatCellValue3()` (`:6823`):

```c
    if (cell && cell->kind == MENU_CELL_GENERATOR &&
        menuGenerator_formatValue3(&cell->gen, value, valueAsText))
        return;
```

`menu_clampCellValue()` (`:7106`):

```c
    if (cell->kind == MENU_CELL_GENERATOR) {
        menuGenerator_clampValue(&cell->gen, value);
        return;
    }
```

### M-15 — `menu.c:15620` and `:15921` — **Add** (`menu_repaintGeneric()`: full view and names)

Edit view, after the Effect `paintEditView` branch:

```c
        /* S106 P1: Generator cells paint their own full view. */
        if (cell.kind == MENU_CELL_GENERATOR &&
            menuGenerator_paintEditView(&cell.gen)) {
            gn_applyMarkers();
            return;
        }
```

Compact name loop, after the `MENU_CELL_EFFECT` short-name branch:

```c
            } else if (cell.kind == MENU_CELL_GENERATOR) {
                menuGenerator_shortName(&cell.gen,
                                        &editDisplayBuffer[0][4u * i]);
```

After `sa_applyTrackMarkers();` (`:15997`) **Add**:

```c
    /* S106 P1: the Generator page's lane underlines (gn_applyMarkers()). */
    gn_applyMarkers();
```

### M-16 — `menu.c:16227–16229` — **Modify** (`menu_moveToMenuItem()`: the cross-sub-page step)

```c
    if (menu_activePage == PERFORMANCE_PAGE ||
        menu_activePage == RECORDING_PAGE ||
        menu_activePage == MENU_MIDI_PAGE ||
        /* S106 P1: SELECT 1 -> SELECT 2 (nln ato cmt) by scrolling. */
        menu_activePage == GENERATOR_PAGE) {
```

### M-17 — `menu.c:16045–16105` — **Add** (`menu_encoderChangeParameter()`: four Generator intercepts)

After the STEP overlay block (`:16045–16051`):

```c
    /*
     * S106 P1 (plan Q16): Generator held-step overlay. A turn on a field
     * writes the field's lane(s) to every held step of the active track.
     */
    if (va_overlayActive && menu_activePage == GENERATOR_PAGE) {
        gn_writeAutomationFromKnob(activeParameter, inc);
        return;
    }
```

Inside the Learn branch (`:16057–16064`), before the generic `menu_cellMidiTargetAt()`
test:

```c
        /* S106 P1 (plan G33): a field Learns as a tagged lane row. */
        if (menu_activePage == GENERATOR_PAGE &&
            gn_learnSelect(activePage, activeParameter))
            return;
```

After the Effect `typ` browse branch (`:16101–16105`):

```c
    /* S106 P1: `gen` browses candidates in its full view; `cmt` is inert. */
    if (cell.kind == MENU_CELL_GENERATOR) {
        if (cell.gen.kind == MENU_GEN_CELL_TYPE) {
            menuGenerator_typeBrowse(inc);
            return;
        }
        if (cell.gen.kind == MENU_GEN_CELL_COMMIT)
            return;
    }
```

The TX block at `:16164–16170` needs no change: `menu_cellMidiTarget()` returns 0 for a
Generator cell (no raw lane TX, SD6).

### M-18 — `menu.c:17608–17619` — **Add** (`menu_parseEncoder()`: the click)

After the Effect click block:

```c
    /*
     * S106 P1: `gen` click-in browses, click-out commits the type; `cmt`
     * click starts the commit job and leaves the full view at once.
     */
    if (btnClicked && menu_activePage == GENERATOR_PAGE) {
        menu_cell_t gen_cell = menu_resolveCell(
            menu_getSubPage(), menuIndex & MASK_PARAMETER);
        const uint8_t act = menuGenerator_editModeChanged(
            editModeActive,
            gen_cell.kind == MENU_CELL_GENERATOR ? &gen_cell.gen : NULL);

        if (act & MENU_GEN_ACT_EXIT_EDIT)
            editModeActive = 0u;
        if (act & MENU_GEN_ACT_REPAIR) {
            menu_resetActiveParameter();
            menu_endlessPotMappingChanged();
        }
        if (act & MENU_GEN_ACT_LEDS)
            menu_generatorRefreshLeds();
        if (btnClicked && va_overlayActive) {
            va_underlineSuppressed = 0u;
            gn_refreshAutomationLeds();
        }
    }
```

### M-19 — `menu.c:18287` and `:18386–18388` — **Add** (`menu_parseKnobDelta()`)

Before the STEP overlay block (`:18287`):

```c
    /*
     * S106 P1 (plan Q16): Generator held-step overlay owns the pots: a field
     * turn writes its lane(s) to the held steps; in a copy/clear clear mode
     * it removes them from the held steps only.
     */
    if (va_overlayActive && menu_activePage == GENERATOR_PAGE &&
        knobNr < ENDLESS_POT_COUNT) {
        const uint8_t pos = (uint8_t)(knobNr +
            (((menuIndex & MASK_PARAMETER) > 3u) ? 4u : 0u));

        if (copyClear_ownsPots()) {
            if (copyClear_isClearMode() && !copyClear_menuVisible())
                gn_clearAutomationFromKnob(pos);
            return;
        }
        gn_writeAutomationFromKnob(pos, delta);
        return;
    }
```

After the Effect `typ` inert line (`:18386–18388`):

```c
    /* S106 P1: the pot over `gen` or `cmt` is inert. */
    if (cell.kind == MENU_CELL_GENERATOR &&
        (cell.gen.kind == MENU_GEN_CELL_TYPE ||
         cell.gen.kind == MENU_GEN_CELL_COMMIT))
        return;
```

Pot clear without held steps (`menu_knobClearTarget()`) returns 0 for a Generator cell
(it resolves no single Pattern target), so a SHIFT+COPY pot turn over a field clears
nothing.

### M-20 — `menu.c` `menu_switchPage()` — **Modify / Add** (`:19918–19924`, `:20086`, `:20206`)

The overlay boundary (`:19918–19920`):

```c
    if ((was_voice_page && !menu_isVoicePage(pageNr)) ||
        (menu_activePage == SEQ_PAGE && pageNr != SEQ_PAGE) ||
        /* S106 P1: leaving the Generator page ends its held-step overlay. */
        (menu_activePage == GENERATOR_PAGE && pageNr != GENERATOR_PAGE))
        va_resetOverlay();
```

After `if (menu_activePage == EFFECT_PAGE && pageNr != EFFECT_PAGE) menuEffects_leave();`:

```c
    if (menu_activePage == GENERATOR_PAGE && pageNr != GENERATOR_PAGE)
        menuGenerator_leave();
```

A new case before `case EFFECT_PAGE: {`:

```c
    case GENERATOR_PAGE:
        /*
         * The Generator page (S106 P1; plan §5.1).
         *
         * What: enters at SELECT 1 / `gen`, resets the browse and Morph view,
         * and on a fresh entry restarts the automation-presence search in
         * Generator geometry (all seven tracks, the active track's lane
         * targets; va_searchRestart() reads menu_activePage, so it is set
         * first). Affiliates: menuGenerator_enter(), gn_applyMarkers().
         */
        menu_instrumentLoadActive = 0u;
        menu_setVoiceModeShowMorph(0u);
        menuGenerator_enter();
        menu_activePage = GENERATOR_PAGE;
        if (old_page != GENERATOR_PAGE)
            va_searchRestart();
        editModeActive = 0u;
        lockPotentiometerFetch();
        menuIndex = 0u;
        break;
```

The LED branch (`:20206`), before `} else {`:

```c
    } else if (pageNr == GENERATOR_PAGE) {
        /* S106 P1: the SEQ row shows the generated output (plan G29). */
        led_setActiveVoiceLeds((uint8_t)(1 << menu_getActiveVoice()));
        led_setActiveSelectButton(menu_getSubPage());
        menuGenerator_renderSeqLeds();
```

### M-21 — `menu.c:20964–20965` — **Modify** (`menu_setActiveVoice()`)

```c
        if (menu_activePage != EFFECT_PAGE)
            va_searchRestart();
        /* S106 P1: the Generator page follows the selected track. */
        if (menu_activePage == GENERATOR_PAGE) {
            menuGenerator_onTrackChanged();
            menu_generatorRefreshLeds();
            menu_repaintAll();
        }
        return;
```

### M-22 — `menu.c:2472–2482`, `:2625–2636`, `:2749–2756`, `:2784` — **Modify** (the presence search in Generator geometry)

`va_searchRestart()`:

```c
    /* S106 P1: the Generator page scans all seven tracks, because its lane
     * targets are Scene-wide and may be stored on any track's steps. */
    va_searchTrack = (menu_activePage == EFFECT_PAGE ||
                      menu_activePage == PERFORMANCE_PAGE ||
                      menu_activePage == GENERATOR_PAGE) ? 0u : menu_activeVoice;
```

`va_searchRecordTarget()`, after the Effect branch:

```c
    /*
     * S106 P1: the Generator page classifies the active track's generator
     * lanes, stored on any track: bit l of va_searchSceneMask (the mask is
     * page-local; gn_applyMarkers() is its reader on this page).
     */
    if (menu_activePage == GENERATOR_PAGE) {
        const scene_mod_target_descriptor_t *descriptor =
            sceneModTarget_descriptor(target);

        if (descriptor && descriptor->kind == SCENE_MOD_TARGET_KIND_GEN_LANE &&
            descriptor->voice_slot == menu_activeVoice)
            va_searchSceneMask |= (uint8_t)(1u << (descriptor->param & 3u));
        return;
    }
```

`va_scanService()`: the seven-track geometry flag at `:2749–2756` and the cursor advance
at `:2784`:

```c
    uint8_t effect_page = (uint8_t)(menu_activePage == EFFECT_PAGE ||
                                    /* S106 P1: same seven-track walk */
                                    menu_activePage == GENERATOR_PAGE);
```

(The Generator page keeps the Effect page's seven-track cursor walk. The page test in
`va_searchRecordTarget()` above runs before the Effect classification, so the shared flag
only selects the walk.)

### M-23 — `menu.c:18632–18638` — **Add** (`menu_serviceRuntimeWidgets()`: Generator services)

After the SEQ_PAGE block:

```c
    /*
     * S106 P1: Generator page services: the held-step poll and debounce (as
     * SEQ_PAGE), the seven-track lane search, and menuGenerator_service()'s
     * actions (LED repaint after a rebuild, cursor repair after an external
     * type change, the end of a commit).
     */
    if (menu_activePage == GENERATOR_PAGE) {
        uint8_t act;

        if (va_overlayActive)
            va_updateHeldState();
        va_scanService();
        if (va_overlayActive)
            va_underlineService();
        act = menuGenerator_service();
        if (act & MENU_GEN_ACT_REPAIR) {
            editModeActive = 0u;
            menu_resetActiveParameter();
            menu_endlessPotMappingChanged();
        }
        if ((act & MENU_GEN_ACT_LEDS) && !va_overlayActive)
            menuGenerator_renderSeqLeds();
        if (act & (MENU_GEN_ACT_REPAINT | MENU_GEN_ACT_REPAIR))
            menu_repaintAll();
    }
```

`va_updateHeldState()` (`:2854`) refreshes LEDs through `sa_refreshAutomationLeds()` on
SEQ_PAGE and `va_refreshAutomationLeds()` otherwise (`:2908–2911`). Make it call
`gn_refreshAutomationLeds()` on GENERATOR_PAGE:

```c
        if (menu_activePage == SEQ_PAGE)
            sa_refreshAutomationLeds();
        else if (menu_activePage == GENERATOR_PAGE)
            gn_refreshAutomationLeds();       /* S106 P1 */
        else
            va_refreshAutomationLeds();
```

### M-24 — `menu.c` after `menu_enterStepTrackAutomationOverlay()` (ends `:4830`) — **Add** (the `gn_*` family)

Add the prototypes beside `sa_*` at `:2412–2415`:

```c
static void gn_writeAutomationFromKnob(uint8_t cellPos, int8_t delta);
static void gn_clearAutomationFromKnob(uint8_t cellPos);
static void gn_refreshAutomationLeds(void);
static void gn_applyMarkers(void);
static uint8_t gn_learnSelect(uint8_t subPage, uint8_t position);
```

The definitions:

```c
/*
 * Generator held-step overlay (S106 P1; plan Q16, G32).
 *
 * What: the SEQ_PAGE sa_* contract for the Generator page's fields. A field
 * is one or two lanes (Scene targets 1g1..7g4 of the active track); a
 * held-step edit writes the field into each held step's own lane bytes
 * (plan Q16):
 *  - value: the field's value in the seed image (each lane from the newest
 *    held step that stores it, va_resolveHeldValue(), else the effective
 *    lane, gen_effectiveLanes()) plus the knob delta, clamped
 *    (menuGenerator_heldValue());
 *  - per held step: that step's own lane image (each lane it stores,
 *    pat_findStepAutomation(), else the effective lane), the field's bits
 *    replaced (menuGenerator_heldPut()), and each touched lane written back
 *    (patSvc_writeStepAutomation()). A lane shared with another field keeps
 *    that step's own bits of the other field.
 * A split field (in3, vel) writes both lanes, so a panel edit is always
 * whole (plan §6.3). Clear removes the field's lane(s) from the held steps
 * and restarts the search. Markers: a field's name underlines when any of
 * its lanes is stored anywhere in the Scene (the seven-track search), in
 * every view and whatever `ato` is (G32); a held value underlines while a
 * held step stores it.
 * Inputs: the absolute cell position on the current sub-page (0..7), delta.
 * Context: foreground. Affiliates: menuGenerator_fieldLanes(),
 * menuGenerator_heldValue(), menuGenerator_heldPut(), va_resolveHeldValue(),
 * va_queueMarkerTransaction().
 */
static uint8_t gn_cellAt(uint8_t cellPos, menu_cell_t *cell)
{
    *cell = menu_resolveCell((uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT),
                             cellPos);
    return (uint8_t)(cell->kind == MENU_CELL_GENERATOR &&
                     cell->gen.kind == MENU_GEN_CELL_FIELD);
}

static void gn_writeAutomationFromKnob(uint8_t cellPos, int8_t delta)
{
    menu_cell_t cell;
    uint16_t ids[2];
    uint8_t eff[GEN_LANES];
    uint8_t seed[GEN_LANES];
    uint8_t n;
    uint8_t value;
    uint8_t l, p, i;
    uint8_t wrote = 0u;

    if (!va_overlayActive || menu_activePage != GENERATOR_PAGE ||
        !gn_cellAt(cellPos, &cell))
        return;
    n = menuGenerator_fieldLanes(&cell.gen, ids);
    gen_effectiveLanes(menu_activeVoice, menu_shownPattern, eff);
    memcpy(seed, eff, GEN_LANES);
    for (p = 0u; p < n; p++) {
        uint8_t v7;
        const scene_mod_target_descriptor_t *d = sceneModTarget_descriptor(ids[p]);

        if (d && va_resolveHeldValue((instrument_param_id_t)ids[p], &v7))
            seed[d->param & 3u] = v7;
    }
    value = menuGenerator_heldValue(&cell.gen, seed, delta);
    for (i = 0u; i < va_heldCount; i++) {
        const uint8_t step = buttonHandler_visibleStep(va_heldOrder[i]);
        uint8_t lanes[GEN_LANES];
        uint8_t touched;

        memcpy(lanes, eff, GEN_LANES);
        for (l = 0u; l < GEN_LANES; l++) {
            uint8_t v7;

            if (pat_findStepAutomation(menu_shownPattern, menu_activeVoice, step,
                                       sceneModTarget_genLaneId(menu_activeVoice, l),
                                       &v7))
                lanes[l] = v7;
        }
        touched = menuGenerator_heldPut(&cell.gen, value, lanes);
        for (l = 0u; l < GEN_LANES; l++) {
            if (((touched >> l) & 1u) == 0u)
                continue;
            if (patSvc_writeStepAutomation(
                    menu_shownPattern, menu_activeVoice, step,
                    sceneModTarget_genLaneId(menu_activeVoice, l), lanes[l]))
                wrote = 1u;
            va_searchSceneMask |= (uint8_t)(1u << l);
        }
    }
    if (wrote) {
        va_lastEditTick = time_sysTick;
        menu_knobs_dirty = 1u;
    }
}

static void gn_clearAutomationFromKnob(uint8_t cellPos)
{
    menu_cell_t cell;
    uint16_t ids[2];
    uint8_t n, p, i;

    if (!va_overlayActive || menu_activePage != GENERATOR_PAGE ||
        !gn_cellAt(cellPos, &cell))
        return;
    n = menuGenerator_fieldLanes(&cell.gen, ids);
    for (p = 0u; p < n; p++)
        for (i = 0u; i < va_heldCount; i++)
            (void)patSvc_removeStepAutomation(
                menu_shownPattern, menu_activeVoice,
                buttonHandler_visibleStep(va_heldOrder[i]), ids[p]);
    va_searchRestart();
    gn_refreshAutomationLeds();
    menu_repaint();
}

static void gn_refreshAutomationLeds(void)
{
    menu_cell_t cell;
    uint16_t ids[2];

    if (menu_activePage != GENERATOR_PAGE)
        return;
    if (va_overlayActive && editModeActive &&
        gn_cellAt((uint8_t)(menuIndex & MASK_PARAMETER), &cell) &&
        menuGenerator_fieldLanes(&cell.gen, ids) > 0u) {
        /* Steps that store the field's first lane, held steps forced on. */
        led_updateAutomationStepView(menu_activeVoice, menu_shownPattern,
                                     (instrument_param_id_t)ids[0], va_heldMask);
        return;
    }
    menuGenerator_renderSeqLeds();
}

/*
 * Generator lane underlines (S106 P1; plan G32). One marker per visible
 * field cell, the SEQ_PAGE rule: a held value (row 1) while a held step
 * stores one of the field's lanes, else the name (row 0) once the
 * seven-track search found one of its lanes. Runs on every frame of the
 * page, with or without held steps, so stale CGRAM marks retire.
 */
static void gn_applyMarkers(void)
{
    uint8_t glyph_probe[8];
    uint8_t desired_base[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_row[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_col[4] = { 0u, 0u, 0u, 0u };
    uint8_t desired_valid = 0u;
    const uint8_t first = (uint8_t)(editModeActive
        ? (menuIndex & MASK_PARAMETER)
        : (((menuIndex & MASK_PARAMETER) > 3u) ? 4u : 0u));
    const uint8_t count = editModeActive ? 1u : 4u;
    uint8_t i;

    if (menu_activePage != GENERATOR_PAGE)
        return;
    for (i = 0u; i < count; i++) {
        menu_cell_t cell;
        uint16_t ids[2];
        uint8_t n, p;
        uint8_t held = 0u;
        uint8_t found = 0u;
        uint8_t v7;

        if (!gn_cellAt((uint8_t)(first + i), &cell))
            continue;
        n = menuGenerator_fieldLanes(&cell.gen, ids);
        for (p = 0u; p < n; p++) {
            const scene_mod_target_descriptor_t *d =
                sceneModTarget_descriptor(ids[p]);

            if (va_overlayActive &&
                va_resolveHeldValue((instrument_param_id_t)ids[p], &v7))
                held = 1u;
            if (va_searchComplete && d &&
                (va_searchSceneMask >> (d->param & 3u)) & 1u)
                found = 1u;
        }
        if (!held && !found)
            continue;
        {
            const uint8_t row = held ? 1u : 0u;
            const uint8_t col = editModeActive
                ? (uint8_t)(held ? 13u : 8u) : (uint8_t)(4u * i);

            if (lcd_underlineGlyph((uint8_t)editDisplayBuffer[row][col],
                                   glyph_probe)) {
                desired_base[i] = (uint8_t)editDisplayBuffer[row][col];
                marker_row[i] = row;
                marker_col[i] = col;
                desired_valid |= (uint8_t)(1u << i);
            }
        }
    }
    va_queueMarkerTransaction(desired_base, desired_valid,
                              marker_row, marker_col);
}

/* S106 P1: the SEQ hold threshold in mode 6 (buttonHandler). */
void menu_genOverlayHoldExpired(void)
{
    if (menu_activePage != GENERATOR_PAGE || buttonHandler_seqHeldMask() == 0u)
        return;
    va_overlayActive = 1u;
    va_underlineSuppressed = 0u;
    gn_refreshAutomationLeds();
    menu_repaint();
}

void menu_setGenShowMorph(uint8_t on)
{
    menuGenerator_setShowMorph(on);
    if (menu_activePage == GENERATOR_PAGE)
        menu_repaintAll();
}

void menu_generatorRefreshLeds(void)
{
    if (menu_activePage == GENERATOR_PAGE && !va_overlayActive)
        menuGenerator_renderSeqLeds();
}

/* S106 P1 (plan G33): Learn on a field selects its tagged lane row. */
static uint8_t gn_learnSelect(uint8_t subPage, uint8_t position)
{
    menu_cell_t cell = menu_resolveCell(subPage, position);
    uint16_t ids[2];

    if (cell.kind != MENU_CELL_GENERATOR ||
        menuGenerator_fieldLanes(&cell.gen, ids) == 0u)
        return 0u;
    midiLearn_selectTargetField(ids[0], menuGenerator_learnTag(&cell.gen));
    return 1u;
}
```

The marker transaction (`va_queueMarkerTransaction()`) owns one call per frame. The VOICE,
Effect, PERF and SEQ passes return at once off their pages, so only one pass queues on the
Generator page (the `:15985–15997` order).

### M-25 — `menu.c:6714–6724` — **Modify** (`menu_learnName()`: LRN on a field)

```c
static uint8_t menu_learnName(const menu_cell_t *cell, char *buf)
{
    uint16_t want = midiLearn_displayTarget();
    uint16_t id;

    if (want == MIDI_TARGET_OFF)
        return 0u;
    /* S106 P1: a Generator field shows LRN/FUL while its tagged row waits. */
    if (cell && cell->kind == MENU_CELL_GENERATOR) {
        uint16_t ids[2];

        if (menuGenerator_fieldLanes(&cell->gen, ids) == 0u ||
            ids[0] != want ||
            midiLearn_displayField() != menuGenerator_learnTag(&cell->gen))
            return 0u;
    } else if (!menu_cellMidiTarget(cell, &id) || id != want) {
        return 0u;
    }
    memcpy(buf, midiLearn_showingFull() ? "FUL" : "LRN", 3);
    return 1u;
}
```

### M-26 — `Core/MIDI/MidiLearn.c:94`, `:211–225` — **Add** (the field byte and its selection)

After `static uint16_t midiLearn_target = MIDI_TARGET_OFF;`:

```c
/*
 * The field tag of a waiting Generator Learn (S106 P1; RAM +1 B SRAM1, row M).
 * 0xFF (MIDI_LEARN_TYPE_NONE) for every other target; else
 * 0x80 | type << 3 | field (menuGenerator_learnTag()). It becomes the stored
 * row's type byte, so one lane can hold rows for different fields.
 */
static uint8_t midiLearn_targetField = MIDI_LEARN_TYPE_NONE;
```

`midiLearn_selectTarget()` sets `midiLearn_targetField = MIDI_LEARN_TYPE_NONE;`. Add after
it:

```c
void midiLearn_selectTargetField(uint16_t id, uint8_t fieldTag)
{
    if (!midiLearn_selectingTarget() || id >= MIDI_TARGET_OFF)
        return;
    midiLearn_target = id;
    midiLearn_targetField = fieldTag;
    midiLearn_state = MIDI_LEARN_WAIT_CC;
    menu_learnDisplayChanged();
}

uint8_t midiLearn_displayField(void)
{
    return midiLearn_targetField;
}
```

Declare both in `MidiLearn.h` after `midiLearn_displayTarget()`:

```c
/* S106 P1: select a Generator field (lane id + tag) / the shown tag. */
void     midiLearn_selectTargetField(uint16_t id, uint8_t fieldTag);
uint8_t  midiLearn_displayField(void);
```

`midiLearn_end()` (`:167–173`) adds `midiLearn_targetField = MIDI_LEARN_TYPE_NONE;`.

### M-27 — `MidiLearn.c:251–271`, `:310` — **Modify** (capture: the tag is the row's type)

In `midiLearn_captureCc()` and `midiLearn_capturePressure()`, after the
`midiLearn_keyOf(...)` call succeeds:

```c
	/* S106 P1: a Generator field row is keyed by its field tag. */
	if (space == MIDI_LEARN_SPACE_SCENE &&
	    midiLearn_targetField != MIDI_LEARN_TYPE_NONE)
		type = midiLearn_targetField;
```

### M-28 — `MidiLearn.c:138–150`, `:391–392`, `:517–523`, `:638–656` — **Modify** (match, apply, file I/O)

`midiLearn_typeMatches()`: a tagged Scene row applies while its track has that type.

```c
	if (space == MIDI_LEARN_SPACE_EFFECT)
		return (uint8_t)((uint8_t)effects_activeType() == e->type);
	/* S106 P1: a Generator field row applies while the lane's track has the
	 * row's type in the active Scene. */
	if (space == MIDI_LEARN_SPACE_SCENE && (e->type & 0x80u) != 0u &&
	    e->type != MIDI_LEARN_TYPE_NONE) {
		const scene_mod_target_descriptor_t *d =
		    sceneModTarget_descriptor(sceneModTarget_idFromIndex(e->index));

		return (uint8_t)(d && d->kind == SCENE_MOD_TARGET_KIND_GEN_LANE &&
		                 scene_getGenType(scene_getActiveIndex(),
		                                  d->voice_slot) ==
		                     (uint8_t)((e->type >> 3u) & 0x0Fu));
	}
	return 1u;
```

`midiLearn_applySource()`: the absolute branch.

```c
		if (mode == MIDI_LEARN_MODE_ABS) {
			/* S106 P1: a Generator field row writes its field, not the lane. */
			if (midiLearn_spaceOf(e) == MIDI_LEARN_SPACE_SCENE &&
			    (e->type & 0x80u) != 0u && e->type != MIDI_LEARN_TYPE_NONE) {
				const scene_mod_target_descriptor_t *d =
				    sceneModTarget_descriptor(id);

				if (d)
					consumed |= menuGenerator_commitFieldFromMidi(
					    d->voice_slot, (uint8_t)((e->type >> 3u) & 0x0Fu),
					    (uint8_t)(e->type & 7u), value7);
			} else {
				consumed |= midiControl_writeTarget(id, value7);
			}
		} else if (instrumentParam_isVoiceParameter(id)) {
```

`midiLearn_formatFileLine()`, the Scene branch: append the field token.

```c
	} else {
		const scene_mod_target_descriptor_t *d = sceneModTarget_descriptor(
		    sceneModTarget_idFromIndex(e->index));

		space = "scn";
		key = d ? d->short_name : 0;
		/*
		 * S106 P1: a Generator field row is written
		 * "learn=<src>,<g|v>,scn,<lane>,<type>:<field>" (schedule SD6), for
		 * example `learn=021,g,scn,1g1,arp:in1`.
		 */
		if (d && (e->type & 0x80u) != 0u && e->type != MIDI_LEARN_TYPE_NONE) {
			const gen_type_desc_t *g = gen_typeDesc((e->type >> 3u) & 0x0Fu);
			const uint8_t f = (uint8_t)(e->type & 7u);

			if (f < g->field_count) {
				genToken[0] = g->short3[0]; genToken[1] = g->short3[1];
				genToken[2] = g->short3[2]; genToken[3] = ':';
				genToken[4] = g->fields[f].name3[0];
				genToken[5] = g->fields[f].name3[1];
				genToken[6] = g->fields[f].name3[2];
				genToken[7] = '\0';
				fieldText = genToken;
			}
		}
	}
```

`genToken` is `char genToken[8]` and `fieldText` is `const char *fieldText = 0;`, both
declared with the function's locals. After the `key` append (`:536`), **Add**:

```c
		if (fieldText) {
			pos = midiLearn_append(dst, cap, pos, ",", 1u);
			pos = midiLearn_append(dst, cap, pos, fieldText, 7u);
		}
```

`midiLearn_parseFileValue()`, the `scn` branch: accept `count == 4` (plain) or
`count == 5` (field).

```c
	} else if (strcmp(field[2], "scn") == 0 && (count == 4u || count == 5u)) {
		/* ... the existing name match on field[3] ... */
		if (count == 5u) {
			/*
			 * S106 P1: "<type>:<field>" names a Generator field of the
			 * lane: resolve the type by its 3-letter name and the field by
			 * its 3-letter name; anything else refuses the row.
			 */
			const scene_mod_target_descriptor_t *d =
			    sceneModTarget_descriptor(sceneModTarget_idFromIndex(i));
			uint8_t gt, gf;

			if (!d || d->kind != SCENE_MOD_TARGET_KIND_GEN_LANE ||
			    strlen(field[4]) != 7u || field[4][3] != ':')
				return 0u;
			for (gt = 1u; gt < GEN_TYPE_COUNT; gt++)
				if (strncmp(gen_typeDesc(gt)->short3, field[4], 3u) == 0)
					break;
			if (gt >= GEN_TYPE_COUNT)
				return 0u;
			for (gf = 0u; gf < gen_typeDesc(gt)->field_count; gf++)
				if (strncmp(gen_typeDesc(gt)->fields[gf].name3,
				            &field[4][4], 3u) == 0)
					break;
			if (gf >= gen_typeDesc(gt)->field_count)
				return 0u;
			type = (uint8_t)(0x80u | (gt << 3u) | gf);
		} else if (sceneModTarget_descriptor(sceneModTarget_idFromIndex(i))->kind ==
		               SCENE_MOD_TARGET_KIND_GEN_LANE) {
			return 0u;   /* T-12: never a raw lane */
		}
```

The field splitter at `:583–589` already yields at most five fields. T-12's check moves
into the `else if` above.

Add `#include "GeneratorEngine.h"`, `#include "menuGenerator.h"` and
`#include "SceneData.h"` to `MidiLearn.c` where they are not already included.

### M-29 — `Core/Menu/menuPages.h:24–36` — **Modify** (comment only)

"Every other page (VOICE1-7, LOAD, SAVE, GENERATOR, EFFECT) resolves its cells elsewhere"
(S106 P1: SOM → GENERATOR; the Generator page resolves through `menuGenerator.c`).

### M-30 — `Makefile:98`, `:260` — **Add** (`menuGenerator.c` in SRCS and COLD_LAST)

```make
  Core/Menu/menuEffects.c \
  Core/Menu/menuGenerator.c \
```

and in `COLD_LAST` after `Core/Menu/menuEffects.c \`:

```make
  Core/Menu/menuGenerator.c \
```

It is a cold UI source, linked after the DSP objects like `menuEffects.c` (`Makefile:243–253`).

---

## 7. Roll values `leg`, `sus`, `l+s` (encoding only; plan §7.1)

### K-1 — `Core/Sequencer/sequencer.h:238` — **Add** (the roll value classes, after `seq_rollRhythmVelocity()`)

```c
/*
 * Step roll values (S106 P1; plan §7).
 *
 * What: the step special `rol` holds 0 (off), 1..9 (the roll rates of
 * seq_rollPpq()), or the gate values 10 `leg`, 11 `sus`, 12 `l+s`. A gate
 * value is never a roll: the step fires as a plain step. Only Colloid acts on
 * the gate values (no attack-decay restart for leg, no release within the
 * step for sus; plan G35-G38); every other engine plays a plain step. The arp
 * reads them on its input steps on every track (window restart, sequence
 * kept; plan G27, FQ9).
 * Why: one classification for every reader (the roll engine, the carry test,
 * the deferral, the arp, live record), so a gate value can never reach
 * seq_rollBegin(), whose ppq 0 would silence the step.
 */
#define SEQ_ROLL_RATE_MAX   9u
#define SEQ_ROLL_LEG       10u
#define SEQ_ROLL_SUS       11u
#define SEQ_ROLL_LSUS      12u
#define SEQ_ROLL_VALUE_MAX 12u
#define SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) >= 1u && (r) <= SEQ_ROLL_RATE_MAX))
#define SEQ_ROLL_IS_GATE(r) ((uint8_t)((r) >= SEQ_ROLL_LEG && (r) <= SEQ_ROLL_LSUS))
#define SEQ_ROLL_HAS_LEG(r) ((uint8_t)((r) == SEQ_ROLL_LEG || (r) == SEQ_ROLL_LSUS))
#define SEQ_ROLL_HAS_SUS(r) ((uint8_t)((r) == SEQ_ROLL_SUS || (r) == SEQ_ROLL_LSUS))
```

### K-2 — `Core/Menu/MenuText.h:551–565` and `Core/Menu/menu.c:7076–7085`, `:13233–13240` — **Modify** (names, clamp, name lookup)

```c
/*
 * Step-roll display names (S081 R17; S106 P1 adds the gate values).
 *
 * What: 13 entries plus the count byte: off, the nine rates, then `leg`,
 * `sus`, `l+s` (SEQ_ROLL_LEG/SUS/LSUS, sequencer.h). Settable on every track
 * from the STEP `rol` cell; only Colloid acts on the gate values (plan G35).
 * The PERF overlay list (perfBtnTypeNames) does not include them (G41).
 * Affiliates: seq_rollPpq, menu_getRollRateName, STEP roll clamp.
 */
static const char stepRollRateNames[][4] = {
    {13},
    {"off"},{"1/8"},{"8tr"},{" 16"},{"16t"},{" 32"},{"32t"},{" 64"},{"64t"},{"128"},
    {"leg"},{"sus"},{"l+s"},
};
```

`menu_clampCellValue()`, the `PAR_STEP_ROLL` branch:

```c
        /*
         * STEP roll clamp (S081 §5.4; S106 P1): 0..9 rates, 10..12 the gate
         * values leg / sus / l+s.
         */
        if (*value > SEQ_ROLL_VALUE_MAX)
            *value = SEQ_ROLL_VALUE_MAX;
```

`menu_getRollRateName()`:

```c
    /* S106 P1: 13 values (off, nine rates, leg, sus, l+s). */
    if (value > SEQ_ROLL_VALUE_MAX)
        value = 0u;
```

### K-3 — `sequencer.c:3378`, `:3764`, `:3931`, `:3954`, `:3963` — **Modify** (rate tests)

`seq_rollCarries()`:

```c
                     SEQ_ROLL_IS_RATE(sp->roll) &&
```

The roll cut (R-5's line):

```c
		if (seq_rollActive[track] && !SEQ_ROLL_IS_RATE(sp.roll) && step_on &&
		    step_allowed) {
```

The deferral record and its carry stretch:

```c
						seq_trackShuffleRoll[track] =
						    SEQ_ROLL_IS_RATE(sp.roll);
```

```c
						if (SEQ_ROLL_IS_RATE(sp.roll) &&
						    seq_rollCarries(track, &sp)) {
```

The trigger branch moves into two small static helpers, so that the host test can extract
the real branch (K-6, §0.7 R2). LTO inlines them back into TIM3, so the change in
`TIM3_IRQHandler` falls at step 7, as §11.2 expects. Add them directly after
`seq_rollBegin()` (its body ends before `seq_advanceTrackStep()`):

```c
/*
 * Fire one plain step (S106 P1; plan §7.1).
 *
 * What: the plain trigger and its length window. `roll` is the step's roll
 * value: at step 7 it is unused, because a gate value (leg/sus/l+s) plays as
 * a plain step; step 9 (L-3) adds the Colloid legato trigger and the sustain
 * rule here, the single place both the step event and the deferred fire use.
 * Context: TIM3. Affiliates: seq_fireStepTrigger(), seq_fireDeferred().
 */
static void seq_firePlainStep(uint8_t track, uint8_t roll, uint8_t vel,
                              uint8_t note, uint8_t fill)
{
	(void)roll;
	seq_triggerVoice(track, vel, note, 1);
	seq_lenStart(track, fill);   /* S096 P3 */
}

/*
 * Fire a step's own trigger (S106 P1).
 *
 * What: a roll rate (1..9) starts the roll engine; every other value, the gate
 * values 10..12 included, fires a plain step. Why: a gate value reaching
 * seq_rollBegin() would hit its ppq 0 return and silence the step.
 * Context: TIM3 (the step event).
 */
static void seq_fireStepTrigger(uint8_t track, const pat_step_specials_t *sp)
{
	if (SEQ_ROLL_IS_RATE(sp->roll)) {
		seq_rollBegin(track, sp);
		return;
	}
	seq_firePlainStep(track, sp->roll, sp->velocity, sp->note, sp->fill);
}
```

The step event's branch (`sequencer.c:3963–3968`, anchor `} else if (sp.roll > 0u) {`)
becomes:

```c
					} else {
						/* S106 P1: only a rate (1..9) starts a roll; a gate
						 * value plays a plain step (seq_fireStepTrigger()). */
						seq_fireStepTrigger(track, &sp);
					}
```

`seq_fireDeferred()`'s plain branch (`:6751–6760`) calls
`seq_firePlainStep(track, sp.roll, seq_trackShuffleVel[track], seq_trackShuffleNote[track], sp.fill)`
in place of its `seq_triggerVoice()` / `seq_lenStart()` pair, with `sp` read by
`seq_stepRead()` (R-10).

### K-4 — `seq_rollBegin()` (`sequencer.c:3434`) — **No change**

Every caller now passes a rate. Its `ppq == 0` early return (`:3442–3446`) stays as the
guard.

### K-5 — LiveRecord, PatternData, copy — **No change** (verified)

- `liveRec_commitHit()` receives rates 1..9 from the overlay (`LiveRecord.c:1537–1557`).
- `pat_recordStep()` stores any nonzero roll with the roll bit (`PatternData.c:886–904`).
- Copy/paste copies the byte (`copyOps.c:588`).

### K-6 — host test `seq_rolltypes` — **New file** `tools/dsp_test/modules/seq_rolltypes.c` and a Makefile rule

The test compiles the firmware's macros and its two helpers. It never defines
`SEQ_ROLL_*` itself; the first run's test did, and proved nothing (§0.7 R2). Every
selector was verified on the first run's tree, except the two new helpers, which K-3
introduces.

```make
# S106 P1: roll values 0..12 through the real trigger helpers. Break: the old
# `roll > 0` test (a gate value reaches the roll engine) must fail RT-1.
seq_rolltypes: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_ROLL_RATE_MAX --macro SEQ_ROLL_LEG --macro SEQ_ROLL_SUS \
	  --macro SEQ_ROLL_LSUS --macro SEQ_ROLL_VALUE_MAX --macro SEQ_ROLL_IS_RATE \
	  --macro SEQ_ROLL_IS_GATE --macro SEQ_ROLL_HAS_LEG --macro SEQ_ROLL_HAS_SUS \
	  --out $(GEN)/rt_macros.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/PatternData.h \
	  --typedef pat_step_specials_t --out $(GEN)/rt_pd.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_firePlainStep --func seq_fireStepTrigger --out $(GEN)/rt_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/seq_rolltypes.c -o build/seq_rolltypes -lm
	./build/seq_rolltypes
	mkdir -p build/break_rolltypes
	sed 's/#define SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) >= 1u && (r) <= SEQ_ROLL_RATE_MAX))/#define SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) > 0u))/' \
	  $(GEN)/rt_macros.h > build/break_rolltypes/rt_macros.h
	@grep -q 'SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) > 0u))' build/break_rolltypes/rt_macros.h || \
	  { echo "seq_rolltypes_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rolltypes $(HOSTFLAGS) -I$(GEN) modules/seq_rolltypes.c \
	  -o build/seq_rolltypes_break -lm
	@if ./build/seq_rolltypes_break >/dev/null 2>&1; then \
	  echo "seq_rolltypes_break: FAILED (a gate value reached the roll engine)"; \
	  exit 1; else echo "seq_rolltypes_break: caught (RT-1 fails as expected)"; fi
```

The break seds the extracted `sequencer.h` macro, not the test (the sed was verified on
macOS sed against the first run's `sequencer.h`).

**The test file** includes `rt_macros.h` and `rt_pd.h`, then defines the callees as
recorders, then includes `rt_funcs.c`:
- `seq_triggerVoice(track, vel, note, reset)` records `{T, track, vel, note, reset}`;
- `seq_lenStart(track, fill)` records `{W, track, fill}`;
- `seq_rollBegin(track, sp)` records `{R, track, sp->roll}`.

From step 9 the file adds `seq_triggerVoiceLegato()` (records `{L, …}`) and
`instrumentManager_requestGateHold()` (records `{H, track}`); see L-14.

**Laws (step 7):**
- **RT-1:** for each roll value 10, 11 and 12, `seq_fireStepTrigger()` records exactly
  `T` then `W` (one plain trigger with the step's velocity and note, then the window
  with its fill), and never `R`.
- **RT-2:** for each value 1..9, it records exactly one `R` with that value, and no `T`.
- **RT-3:** for value 0, it records `T` then `W`.
- **RT-4 (classification, real macros):** `SEQ_ROLL_IS_RATE` holds for exactly 1..9;
  `SEQ_ROLL_IS_GATE` for exactly 10..12; `SEQ_ROLL_HAS_LEG` for exactly {10, 12};
  `SEQ_ROLL_HAS_SUS` for exactly {11, 12}, over 0..255.

The roll cut and the carry (K-3) use the same `SEQ_ROLL_IS_RATE()` that RT-4 checks.
The S084 roll laws in the existing `sequencer` suite must still pass unchanged (§0.2).

---

## 8. The Arpeggiator (`arp`, `Arpegtr`; plan §6)

### A-1 — `GeneratorEngine.c` registry — **Modify**

```c
#include "GeneratorArp.h"
...
static const gen_type_desc_t *const gen_registry[GEN_TYPE_COUNT] = {
    &gen_typeOff,
    &gen_typeArp,     /* S106 P1: GeneratorArp.c */
};
```

### A-2 — `Core/Bank/Scene/Pattern/GeneratorArp.h` — **New file**

```c
/*
 * GeneratorArp - the Arpeggiator generator (S106 P1; plan §6).
 *
 * What: gen_typeArp, the registry entry (fields, packing, slot map, pass
 * test, build), and the live MIDI arp (arp_live*): a held chord on the track
 * plays one note per step from TIM3 while held (plan G20).
 * Contexts: the build and arp_liveSet()/arp_liveRelease() are foreground;
 * arp_liveStep() is TIM3. Affiliates: GeneratorEngine.c (registry,
 * gen_readStep()), MidiNoteModes.c (MNM_ARP), sequencer.c (roll classes).
 */
#ifndef GENERATORARP_H_
#define GENERATORARP_H_

#include <stdint.h>
#include "GeneratorEngine.h"

extern const gen_type_desc_t gen_typeArp;

/*
 * The live arp (S106 P1; plan §6.6).
 * arp_liveSet(): the held set changed. root = the lowest held internal note;
 *   dist[] = the other held keys' distances above it in press order (up to
 *   three used); vel = the newest key's velocity; newHold = 1 on the first
 *   key of a hold (the sequence restarts), else the position is kept.
 * arp_liveRelease(): every key released; the track returns to the store at
 *   its next step.
 * arp_liveStep(): one step of the live arp (TIM3); advance = 1 at the step
 *   event, 0 for a re-read. Returns the trigger and fills *sp.
 */
void arp_liveSet(uint8_t track, uint8_t root, const uint8_t *dist,
                 uint8_t nDist, uint8_t vel, uint8_t newHold);
void arp_liveRelease(uint8_t track);
uint8_t arp_liveStep(uint8_t track, uint8_t advance, pat_step_specials_t *sp);

#endif /* GENERATORARP_H_ */
```

### A-3 — `Core/Bank/Scene/Pattern/GeneratorArp.c` — **New file**

```c
/*
 * GeneratorArp.c - the Arpeggiator (S106 P1; plan §6).
 * Contract: GeneratorArp.h.
 */
#include "stm32f4xx.h"
#include "GeneratorArp.h"
#include "PatternData.h"
#include "SceneData.h"
#include "sequencer.h"
#include "random.h"
#include "config.h"
#include <string.h>

/* Field indices in gen_typeArp.fields (the page order, plan §5.2). */
enum { ARP_F_IN1 = 0, ARP_F_IN2, ARP_F_IN3, ARP_F_OCT, ARP_F_DIR,
       ARP_F_VEL, ARP_F_STP, ARP_F_NLN, ARP_F_COUNT };
enum { ARP_DIR_UP = 0, ARP_DIR_DN, ARP_DIR_UD, ARP_DIR_RND };
enum { ARP_VEL_PLAYED = 0, ARP_VEL_RUP = 11, ARP_VEL_RDN, ARP_VEL_PK,
       ARP_VEL_RND, ARP_VEL_1ST };

/* The `lst` condition value ("previous", MenuText.h conditionNames). */
#define ARP_COND_LST 26u

static const char arpIntervalNames[14][4] = {
    "off", "  0", "  1", "  2", "  3", "  4", "  5", "  6",
    "  7", "  8", "  9", " 10", " 11", " 12" };
static const char arpOctNames[4][4] = { " +0", " +1", " +2", " +3" };
static const char arpDirNames[4][4] = { "up ", "dn ", "u-d", "rnd" };
static const char arpVelNames[16][4] = {
    "---", "1-2", "1-3", "2-3", "1-4", "2-4", "3-4", "1-5",
    "2-5", "3-5", "4-5", "rup", "rdn", "pk ", "rnd", "1st" };
/* plan G27/G28 tables. nln has 16 values and no `fil`: G28 gives it 4 bits;
 * the plan's §6.1 row listing `fil` is the inconsistency (schedule §0.5). */
static const uint8_t arpStepNumbers[16] = {
    1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 12u, 16u, 24u, 32u, 48u, 64u, 128u };
static const uint8_t arpLenNumbers[16] = {
    1u, 2u, 3u, 5u, 8u, 12u, 17u, 23u, 29u, 37u, 45u, 54u, 64u, 75u, 87u, 100u };
/* Velocity patterns 1..10 = the roll "halve" rhythms (menu.c
 * stepRollRhythmBytes[1..10]) decoded by seq_rollRhythmVelocity(). */
static const uint8_t arpHalveRhythm[10] = {
    0x21u, 0x31u, 0x32u, 0x41u, 0x42u, 0x43u, 0x51u, 0x52u, 0x53u, 0x54u };

#define ARP_ORD   GEN_FIELD_ORDERED
#define ARP_IV    (GEN_FIELD_ORDERED | GEN_FIELD_ZERO_OFF)

/*
 * The packing (plan §6.3, Q4; schedule A14 reading).
 *  lane 0 (g1): in1 bits 0..3, oct bits 4..5, in3 bit 3 at bit 6
 *  lane 1 (g2): in2 bits 0..3, in3 bits 0..2 at bits 4..6
 *  lane 2 (g3): nln bits 0..3, dir bits 4..5, vel bit 3 at bit 6
 *  lane 3 (g4): stp bits 0..3, vel bits 0..2 at bits 4..6
 * part[0] of a split field holds its low bits.
 */
static const gen_field_desc_t arpFields[ARP_F_COUNT] = {
    { "in1", "Intervl1", 14u, 0u,  ARP_IV,  arpIntervalNames, 0, 1u, { { 0u, 0u, 4u }, { 0u, 0u, 0u } } },
    { "in2", "Intervl2", 14u, 0u,  ARP_IV,  arpIntervalNames, 0, 1u, { { 1u, 0u, 4u }, { 0u, 0u, 0u } } },
    { "in3", "Intervl3", 14u, 0u,  ARP_IV,  arpIntervalNames, 0, 2u, { { 1u, 4u, 3u }, { 0u, 6u, 1u } } },
    { "oct", "OctRange",  4u, 0u,  ARP_ORD, arpOctNames,      0, 1u, { { 0u, 4u, 2u }, { 0u, 0u, 0u } } },
    { "dir", "Directn ",  4u, 0u,  0u,      arpDirNames,      0, 1u, { { 2u, 4u, 2u }, { 0u, 0u, 0u } } },
    { "vel", "VelPattn", 16u, 0u,  0u,      arpVelNames,      0, 2u, { { 3u, 4u, 3u }, { 2u, 6u, 1u } } },
    { "stp", "ArpSteps", 16u, 7u,  ARP_ORD, 0, arpStepNumbers,   1u, { { 3u, 0u, 4u }, { 0u, 0u, 0u } } },
    { "nln", "NoteLen ", 16u, 15u, ARP_ORD, 0, arpLenNumbers,    1u, { { 2u, 0u, 4u }, { 0u, 0u, 0u } } },
};

/* The decoded fields. iv[] are semitones 0..12 in entered order. */
typedef struct {
    uint8_t iv[3];
    uint8_t nIv;
    uint8_t oct;
    uint8_t dir;
    uint8_t vel;
    uint8_t stp;
    uint8_t nln;
} arp_cfg_t;

static void arp_decode(const uint8_t lane[GEN_LANES], arp_cfg_t *c)
{
    uint8_t f;

    c->nIv = 0u;
    for (f = ARP_F_IN1; f <= ARP_F_IN3; f++) {
        const uint8_t code = gen_fieldGet(&arpFields[f], lane);

        if (code != 0u)
            c->iv[c->nIv++] = (uint8_t)(code - 1u);   /* 1..13 -> 0..12 */
    }
    c->oct = gen_fieldGet(&arpFields[ARP_F_OCT], lane);
    c->dir = gen_fieldGet(&arpFields[ARP_F_DIR], lane);
    c->vel = gen_fieldGet(&arpFields[ARP_F_VEL], lane);
    c->stp = gen_fieldGet(&arpFields[ARP_F_STP], lane);
    c->nln = gen_fieldGet(&arpFields[ARP_F_NLN], lane);
}

/* All three intervals off: the arp is off and the track plays its steps (G22). */
static uint8_t arp_passes(const uint8_t lane[GEN_LANES])
{
    return (uint8_t)(gen_fieldGet(&arpFields[ARP_F_IN1], lane) == 0u &&
                     gen_fieldGet(&arpFields[ARP_F_IN2], lane) == 0u &&
                     gen_fieldGet(&arpFields[ARP_F_IN3], lane) == 0u);
}

/*
 * Sequence length and the note offset at a position (S106 P1; plan §6.4,
 * A12). up: octaves 0..R, intervals in entered order within each; dn:
 * octaves R..0; u-d: up, then octaves R-1..1 (turns not repeated); rnd:
 * positions of the up sequence drawn at random. Computed, not tabled, so the
 * live arp needs no sequence buffer (schedule correction).
 */
static uint8_t arp_seqLen(uint8_t nIv, uint8_t oct, uint8_t dir)
{
    uint8_t n = (uint8_t)(nIv * (oct + 1u));

    if (dir == ARP_DIR_UD && oct >= 2u)
        n = (uint8_t)(n + nIv * (oct - 1u));
    return n;
}

static uint8_t arp_offsetAt(const uint8_t iv[3], uint8_t nIv, uint8_t oct,
                            uint8_t dir, uint8_t pos)
{
    const uint8_t upN = (uint8_t)(nIv * (oct + 1u));
    uint8_t o;
    uint8_t i;

    if (nIv == 0u)
        return 0u;
    if (dir == ARP_DIR_DN) {
        o = (uint8_t)(oct - pos / nIv);
        i = (uint8_t)(pos % nIv);
    } else if (dir == ARP_DIR_UD && pos >= upN) {
        const uint8_t q = (uint8_t)(pos - upN);

        o = (uint8_t)((oct - 1u) - q / nIv);
        i = (uint8_t)(q % nIv);
    } else {
        o = (uint8_t)(pos / nIv);
        i = (uint8_t)(pos % nIv);
    }
    return (uint8_t)(iv[i] + 12u * o);
}

/*
 * The velocity pattern at window position k of L (S106 P1; plan §6.2, Q11).
 * Every pattern scales the input velocity v and never exceeds it; the result
 * is at least 1. rnd draws 50..100 % from `rnd15` (a 15-bit random value the
 * caller supplies: GetRngValue() at build, the live LCG in TIM3).
 */
static uint8_t arp_velocity(uint8_t v, uint8_t pat, uint8_t k, uint8_t L,
                            uint16_t rnd15)
{
    uint16_t pct = 100u;
    const uint8_t last = (uint8_t)((L > 1u) ? (L - 1u) : 1u);

    if (pat == ARP_VEL_PLAYED)
        return v;
    if (pat <= 10u)
        return seq_rollRhythmVelocity(arpHalveRhythm[pat - 1u], v, k);
    switch (pat) {
    case ARP_VEL_RUP: pct = (uint16_t)(25u + (75u * k) / last); break;
    case ARP_VEL_RDN: pct = (uint16_t)(100u - (75u * k) / last); break;
    case ARP_VEL_PK: {
        const uint8_t mid = (uint8_t)(last / 2u);
        const uint8_t dist = (k > mid) ? (uint8_t)(k - mid) : (uint8_t)(mid - k);

        pct = (uint16_t)(100u - (75u * dist) / ((mid > 0u) ? mid : 1u));
        break; }
    case ARP_VEL_RND: pct = (uint16_t)(50u + rnd15 % 51u); break;
    case ARP_VEL_1ST: pct = (k == 0u) ? 100u : 50u; break;
    default: break;
    }
    v = (uint8_t)(((uint16_t)v * pct) / 100u);
    return (v == 0u) ? 1u : v;
}

/*
 * Build the arp from the Pattern (S106 P1; plan §6.4, §6.5).
 *
 * What: every active Pattern step b in 0..len-1 is an input. It opens a
 * window of W = stp steps (b + k) mod len (Q1: wrap), cut at the next input.
 * A plain input restarts the sequence position; a leg/sus/l+s input keeps it
 * (G27, FQ9: read on every track). Output at window position k: trigger;
 * note = input note + sequence offset (clamped 0..127); velocity = the
 * pattern of the input velocity; fill = nln; condition = the input's at
 * k = 0, `lst` after when the input has one (G18), else none. Steps outside
 * every window are off. Input roll rates, timing and rhythm are not carried
 * (Q10b). Slot map: note, velocity, fill, condition.
 * Cost: one pass over len inputs plus at most 128 output writes. Context:
 * foreground (gen_rebuildTrack()).
 */
static void arp_build(uint8_t track, uint8_t scene,
                      const uint8_t lane[GEN_LANES],
                      const uint8_t fixed[GEN_FIXED_PARAMS], uint8_t len,
                      uint8_t trig[PATTERN_TRACK_BYTES],
                      uint8_t spec[NUM_STEPS][GEN_SPECIAL_SLOTS])
{
    arp_cfg_t c;
    uint8_t inputs[NUM_STEPS];
    uint8_t nIn = 0u;
    uint8_t n;
    uint8_t pos = 0u;
    uint8_t b;
    uint8_t i;

    (void)fixed;
    memset(trig, 0, PATTERN_TRACK_BYTES);
    arp_decode(lane, &c);
    n = arp_seqLen(c.nIv, c.oct, c.dir);
    if (n == 0u)
        return;
    for (b = 0u; b < len; b++)
        if (pat_isStepActive(track, b, scene))
            inputs[nIn++] = b;
    for (i = 0u; i < nIn; i++) {
        const uint8_t base = inputs[i];
        const uint8_t gap = (nIn == 1u) ? len
            : (uint8_t)((inputs[(i + 1u) % nIn] + len - base) % len);
        const uint8_t stp = arpStepNumbers[c.stp];
        const uint8_t W = (stp < gap) ? stp : gap;
        const pat_step_specials_t sp = pat_readStepSpecials(scene, track, base);
        uint8_t k;

        if (!SEQ_ROLL_IS_GATE(sp.roll))
            pos = 0u;
        for (k = 0u; k < W; k++) {
            const uint8_t s = (uint8_t)((base + k) % len);
            const uint16_t r = (uint16_t)(GetRngValue() & 0x7FFF);
            const uint8_t idx = (c.dir == ARP_DIR_RND)
                ? (uint8_t)(r % (uint16_t)(c.nIv * (c.oct + 1u))) : pos;
            int16_t note = (int16_t)sp.note +
                (int16_t)arp_offsetAt(c.iv, c.nIv, c.oct, c.dir, idx);

            if (note > 127)
                note = 127;
            spec[s][0] = (uint8_t)note;
            spec[s][1] = arp_velocity(sp.velocity, c.vel, k, W, (uint16_t)(r >> 1u));
            spec[s][2] = arpLenNumbers[c.nln];
            spec[s][3] = (k == 0u) ? sp.condition
                                   : (sp.condition != 0u ? ARP_COND_LST : 0u);
            trig[s >> 3u] |= (uint8_t)(1u << (s & 7u));
            pos = (uint8_t)((pos + 1u) % n);
        }
    }
}

const gen_type_desc_t gen_typeArp = {
    "arp", "Arpegtr ",
    ARP_F_COUNT, arpFields,
    0u, 0,
    { PAT_SPECIAL_NOTE_BIT, PAT_SPECIAL_VEL_BIT, PAT_SPECIAL_FILL_BIT,
      PAT_SPECIAL_COND_BIT },
    0u,              /* passthrough_bits: none (plan G43) */
    1u,              /* wraps at the effective track length (Q1) */
    arp_passes,
    arp_build,
    0                /* commitStep: write as built (the arp's random is
                      * already rolled into the store, G31) */
};

/*
 * The live arp state (S106 P1; plan §6.6; RAM 77 B SRAM1, 7 x 11, in the
 * approved runtime row; schedule §0.3 lists it under GeneratorEngine).
 *
 * root: the lowest held internal note; iv[3]/nIv: the intervals (the held
 * keys' distances, folded, or the lanes' with one key); oct/dir/vel/stp/nln:
 * the effective fields at the last held-set change (oct raised by folding);
 * pos: the sequence position; k: the window position (velocity pattern);
 * vel: the newest key's velocity. Written by arp_liveSet() under PRIMASK;
 * read by arp_liveStep() in TIM3. arp_rng: a 32-bit xorshift for live `rnd`
 * (TIM3 has no hardware RNG read here), seeded at each new hold.
 */
typedef struct {
    uint8_t root;
    uint8_t iv[3];
    uint8_t nIv;
    uint8_t shape;    /* oct (bits 0..1) | dir (bits 2..3) */
    uint8_t vel;
    uint8_t pos;
    uint8_t k;
    uint8_t cfg;      /* velocity pattern (bits 4..7) | nln (bits 0..3) */
    uint8_t stp;      /* window length for the velocity pattern */
} arp_live_t;

static arp_live_t arp_live[NUM_TRACKS];
static uint32_t arp_rng = 0x2545F491u;

static uint16_t arp_rngNext(void)
{
    arp_rng ^= arp_rng << 13u;
    arp_rng ^= arp_rng >> 17u;
    arp_rng ^= arp_rng << 5u;
    return (uint16_t)(arp_rng & 0x7FFFu);
}

void arp_liveSet(uint8_t track, uint8_t root, const uint8_t *dist,
                 uint8_t nDist, uint8_t vel, uint8_t newHold)
{
    uint8_t lane[GEN_LANES];
    arp_cfg_t c;
    arp_live_t L;
    uint8_t i;
    uint32_t primask;

    if (track >= NUM_TRACKS)
        return;
    gen_effectiveLanes(track, seq_getTrackPlayedScene(track), lane);
    arp_decode(lane, &c);
    memset(&L, 0, sizeof(L));
    L.root = root;
    L.oct = 0u;
    if (nDist == 0u) {
        /* One key: the interval lanes on that root (A13). */
        memcpy(L.iv, c.iv, sizeof(L.iv));
        L.nIv = c.nIv;
    } else {
        /*
         * Other keys replace the intervals, in press order, up to three
         * (FQ10). d <= 12 is the interval; d > 12 folds to d mod 12 (12 for
         * exact octaves) and raises the octave range to ceil(d / 12) - 1,
         * capped at +3 ("as much as the parameter limits allow", G20).
         */
        uint8_t oct = c.oct;

        for (i = 0u; i < nDist && i < 3u; i++) {
            uint8_t d = dist[i];
            uint8_t o = 0u;

            if (d > 12u) {
                o = (uint8_t)((d + 11u) / 12u - 1u);
                d = (uint8_t)(d % 12u);
                if (d == 0u)
                    d = 12u;
            }
            if (o > oct)
                oct = o;
            L.iv[i] = d;
        }
        L.nIv = (nDist < 3u) ? nDist : 3u;
        c.oct = (oct > 3u) ? 3u : oct;
    }
    L.shape = (uint8_t)((c.oct & 3u) | ((c.dir & 3u) << 2u));
    L.vel = vel;
    L.cfg = (uint8_t)(((c.vel & 0x0Fu) << 4u) | (c.nln & 0x0Fu));
    L.stp = arpStepNumbers[c.stp];
    primask = __get_PRIMASK();
    __disable_irq();
    if (!newHold) {
        L.pos = arp_live[track].pos;
        L.k = arp_live[track].k;
    } else {
        arp_rng ^= (uint32_t)(uint16_t)GetRngValue() | 1u;
    }
    arp_live[track] = L;
    if (L.nIv > 0u)
        gen_liveMask |= (uint8_t)(1u << track);
    else
        gen_liveMask &= (uint8_t)~(1u << track);
    __set_PRIMASK(primask);
}

void arp_liveRelease(uint8_t track)
{
    uint32_t primask;

    if (track >= NUM_TRACKS)
        return;
    primask = __get_PRIMASK();
    __disable_irq();
    gen_liveMask &= (uint8_t)~(1u << track);
    __set_PRIMASK(primask);
}

/*
 * One live step (S106 P1; plan §6.6). TIM3.
 *
 * What: fires the sequence note at the current position with the velocity
 * pattern and nln; the condition is none. advance 1 moves pos and k on;
 * advance 0 (a re-read of the same step) only reports the fill. Pattern
 * input steps are ignored while held (Q8). Output: 1 (a held arp fires every
 * step), *sp.
 */
uint8_t arp_liveStep(uint8_t track, uint8_t advance, pat_step_specials_t *sp)
{
    arp_live_t *L = &arp_live[track];
    const uint8_t oct = (uint8_t)(L->shape & 3u);
    const uint8_t dir = (uint8_t)((L->shape >> 2u) & 3u);
    const uint8_t n = arp_seqLen(L->nIv, oct, dir);
    uint8_t idx;
    int16_t note;

    sp->fill = arpLenNumbers[L->cfg & 0x0Fu];
    sp->flags |= PAT_SPECIAL_FILL_BIT;
    if (!advance || n == 0u)
        return (uint8_t)(n != 0u);
    idx = (dir == ARP_DIR_RND)
        ? (uint8_t)(arp_rngNext() % (uint16_t)(L->nIv * (oct + 1u))) : L->pos;
    note = (int16_t)L->root + (int16_t)arp_offsetAt(L->iv, L->nIv, oct, dir, idx);
    sp->note = (uint8_t)((note > 127) ? 127 : note);
    sp->velocity = arp_velocity(L->vel, (uint8_t)(L->cfg >> 4u), L->k,
                                L->stp, arp_rngNext());
    sp->flags |= (uint8_t)(PAT_SPECIAL_NOTE_BIT | PAT_SPECIAL_VEL_BIT);
    L->pos = (uint8_t)((L->pos + 1u) % n);
    L->k = (uint8_t)((L->k + 1u) % ((L->stp > 0u) ? L->stp : 1u));
    return 1u;
}
```

`GeneratorEngine.h` must declare `gen_liveMask` writable by GeneratorArp.c (G-1 already
declares it `extern volatile`).

### A-4 — `GeneratorEngine.c` `gen_readStep()` — **Modify** (the live branch)

Split G-2's combined bounds-and-ready test, and put the live branch between the two
halves. It must come **before** the ready test: a hold plays from the track's next step
(plan §6.6), even while the store is not ready after a switch (G10 applies to the store,
not to the live arp).

```c
    if (track >= NUM_TRACKS || step >= NUM_STEPS)
        return 0u;
    /*
     * S106 P1 (plan §6.6): a MIDI hold drives the live arp, ahead of the
     * store and of the ready bit; Pattern input steps are ignored meanwhile.
     */
    if ((gen_liveMask & bit) != 0u)
        return arp_liveStep(track, advanceLive, sp);
    if ((gen_readyMask & bit) == 0u)
        return 0u;
```

Remove the `(void)advanceLive;` line, and add `#include "GeneratorArp.h"`.
`gen_commitStillValid()` (C-3) refuses a commit while the live bit is set, so the
commit never reads the live branch's output.

### A-5 — `Core/MIDI/MidiNoteModes.h:31–37` — **Modify** (the mode)

```c
typedef enum {
    MNM_NORMAL = 0,
    MNM_LAYER4,
    MNM_PARA,
    MNM_POLY,
    /*
     * S106 P1 (plan §6.6, Q8): the track's generator is the arp (not passing
     * through). Every note on the track goes to the arp's held set (press
     * order); no note triggers the voice directly; the live arp plays one
     * note per step. Precedence over MNM_PARA and MNM_LAYER4. Each note-on is
     * still reported to LiveRecord as a plain hit, so recording writes the
     * arp's input (schedule SD4).
     */
    MNM_ARP
} midiNoteMode_t;
```

### A-6 — `Core/MIDI/MidiNoteModes.c:149–163` — **Modify** (`midiNoteMode_trackMode()`)

At the top of the function:

```c
    /* S106 P1 (Q8): an arp generator takes every note on its track. */
    if (track < 7u && scene_getGenType(scene_index, track) == GEN_TYPE_ARP &&
        (gen_passMask & (uint8_t)(1u << track)) == 0u)
        return MNM_ARP;
```

Add `#include "GeneratorEngine.h"` and `#include "GeneratorArp.h"` under the `#else`
(non-host) include block, and the host stubs to `notemode_host.h` (see §11.1).

### A-7 — `MidiNoteModes.c` after `midiNoteMode_paraOff()` (ends `:601`) — **Add** (the arp held set)

```c
/*
 * The arp's held set (S106 P1; plan §6.6, Q8, FQ10; schedule SD11).
 *
 * What: keys held on an MNM_ARP track live in the slot's group (mode
 * MNM_ARP), in press order, exactly as the paraphonic keys do. On every
 * change the root (lowest key) and the other keys' distances in press order
 * go to arp_liveSet(); the first key of a hold restarts the sequence. The
 * last release frees the group and ends the live arp. Each note-on is
 * reported to LiveRecord as a single hit (the input; SD4) and never
 * triggers the voice. Inputs: track, channel, internal note, velocity.
 * Context: foreground (MIDI dispatch, the chromatic keyboard).
 */
static void midiNoteMode_arpPublish(uint8_t track, const midiNoteMode_group_t *g,
                                    uint8_t vel, uint8_t newHold)
{
    uint8_t root = 127u;
    uint8_t rootAt = 0u;
    uint8_t dist[3];
    uint8_t n = 0u;
    uint8_t i;

    for (i = 0u; i < g->count; i++)
        if (g->key[i].note < root) {
            root = g->key[i].note;
            rootAt = i;
        }
    for (i = 0u; i < g->count && n < 3u; i++)
        if (i != rootAt)
            dist[n++] = (uint8_t)(g->key[i].note - root);
    arp_liveSet(track, root, dist, n, vel, newHold);
}

static uint8_t midiNoteMode_arpOn(uint8_t track, uint8_t channel,
                                  uint8_t internal, uint8_t vel, uint16_t ageUs)
{
    const uint8_t slot = midiNoteMode_slotOf(track);
    uint8_t gi = midiNoteMode_groupOfSlot(slot);
    midiNoteMode_group_t *g;
    uint8_t newHold;

    if (gi == 0xFFu) {
        gi = midiNoteMode_newGroup(slot, channel);
        if (gi == 0xFFu)
            return 1u;                    /* pool full: the key is ignored (R12) */
        midiNoteMode_group[gi].mode = MNM_ARP;
    }
    g = &midiNoteMode_group[gi];
    newHold = (uint8_t)(g->count == 0u);
    if (midiNoteMode_findKey(g, internal) < 0 && g->count < MIDI_NOTEMODE_KEYS) {
        g->key[g->count].note = internal;
        g->key[g->count].vel = vel;
        g->key[g->count].owner = 0xFFu;
        g->count++;
    }
    midiNoteMode_arpPublish(track, g, vel, newHold);
    midiNoteMode_report(track, internal, vel, LIVEREC_HIT_SINGLE, ageUs, 0, 0, 0u);
    return 1u;
}

static uint8_t midiNoteMode_arpOff(uint8_t track, uint8_t internal)
{
    const uint8_t gi = midiNoteMode_groupOfSlot(midiNoteMode_slotOf(track));
    midiNoteMode_group_t *g;
    int16_t at;

    if (gi == 0xFFu)
        return 1u;
    g = &midiNoteMode_group[gi];
    at = midiNoteMode_findKey(g, internal);
    if (at >= 0)
        midiNoteMode_removeKey(g, (uint8_t)at);
    if (g->count == 0u) {
        midiNoteMode_freeGroup(gi);
        arp_liveRelease(track);
    } else {
        midiNoteMode_arpPublish(track, g, g->key[g->count - 1u].vel, 0u);
    }
    return 1u;
}
```

In `midiNoteMode_noteOn()` (`:611`), before `if (mode == MNM_PARA)`:

```c
    if (mode == MNM_ARP)
        return midiNoteMode_arpOn(track, channel, internal, vel, ageUs);
```

In `midiNoteMode_noteOff()` (`:658–660`):

```c
    if (track < 7u) {
        const midiNoteMode_t mode =
            midiNoteMode_trackMode(scene_getActiveIndex(), track, channel);

        if (mode == MNM_ARP)
            return midiNoteMode_arpOff(track, internal);   /* S106 P1 */
        if (mode == MNM_PARA)
            return midiNoteMode_paraOff(track, internal);
    }
```

`midiNoteMode_newGroup(slot, channel)` (`:216`) sets `mode = MNM_PARA` (`:225`), so
`midiNoteMode_arpOn()` overwrites it with `MNM_ARP` right after the call.
`midiNoteMode_prepareTrigger()` (`:666`) and the paraphonic paths test `mode == MNM_PARA`,
so an arp group never enters them.

### A-8 — `MidiNoteModes.c:695–735` — **Modify** (`midiNoteMode_service()`: revalidate arp groups)

At the top of the group loop, before `if (g->mode != MNM_PARA) continue;`:

```c
        /*
         * S106 P1: an arp group whose track no longer resolves to MNM_ARP (the
         * type changed, all intervals went off, a Scene change) is freed and
         * its live arp ended; its keys then play nothing until pressed again.
         * The group stores a slot, not a track: slot s < 5 is track s; slot 5
         * is shared by tracks 5 and 6 (zero-based; panel tracks 6 and 7,
         * SD11), so both are checked. Each track that no longer resolves to
         * MNM_ARP has its live arp released. The group is freed when no track
         * on the slot still resolves to MNM_ARP.
         */
        if (g->mode == MNM_ARP) {
            uint8_t s, slot = 0xFFu;
            uint8_t keep = 0u;
            uint8_t t;

            for (s = 0u; s < MIDI_NOTEMODE_GROUPS; s++)
                if ((g->members & (uint8_t)(1u << s)) != 0u) { slot = s; break; }
            if (slot != 0xFFu) {
                const uint8_t last = (slot >= 5u) ? 6u : slot;

                for (t = slot; t <= last; t++) {
                    if (midiNoteMode_trackMode(scene, t, g->channel) == MNM_ARP)
                        keep = 1u;
                    else
                        arp_liveRelease(t);
                }
            }
            if (!keep)
                midiNoteMode_freeGroup(gi);
            continue;
        }
```

The first schedule took the slot index as the track. When the arp ran on zero-based
track 6, that released track 5, and track 6's live arp stayed latched
(`S106_P1x_FAILED_IMPLEMENTATION.md` F-B3).

### A-9 — `Makefile:146` — **Add**

```make
  Core/Bank/Scene/Pattern/GeneratorEngine.c \
  Core/Bank/Scene/Pattern/GeneratorArp.c \
```

### A-10 — host test `gen_engine` (part 2: the arp) — **Modify** `tools/dsp_test/modules/gen_engine.c`, `gen_host.h` and the rule

**Harness change.** The rule also extracts:

```make
	$(EX) --src $(GEN_SRC)/GeneratorArp.h --body --out $(GEN)/GeneratorArp.host.h
	$(EX) --src $(GEN_SRC)/GeneratorArp.c --body --out $(GEN)/GeneratorArp.host.c
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h --macro SEQ_ROLL_RATE_MAX \
	  --macro SEQ_ROLL_LEG --macro SEQ_ROLL_SUS --macro SEQ_ROLL_LSUS \
	  --macro SEQ_ROLL_IS_RATE --macro SEQ_ROLL_IS_GATE --out $(GEN)/gen_roll.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_rollRhythmVelocity --out $(GEN)/gen_rhythm.c
```

The registry now names `&gen_typeArp` (A-1). The test includes `GeneratorArp.host.h`
and `gen_roll.h` after `GeneratorEngine.host.h`,
then `gen_rhythm.c`, `GeneratorArp.host.c` and `GeneratorEngine.host.c`. The arp's extra
externals, verified with `nm -u` on the first run's `GeneratorArp.o`, are
`GetRngValue`, `pat_readStepSpecials` and `seq_rollRhythmVelocity`. `GetRngValue()` gets
a deterministic stand-in: a 16-bit LCG reset by the test.

A second break proves GE-7. It is added to the rule:

```make
	mkdir -p build/break_gen7
	sed 's/            if ((dirty >> seq_getTrackPlayedScene(t)) \& 1u)/            if ((gen_activeMask >> t) \& 1u \&\& ((dirty >> seq_getTrackPlayedScene(t)) \& 1u))/' \
	  $(GEN)/GeneratorEngine.host.c > build/break_gen7/GeneratorEngine.host.c
	@grep -q 'gen_activeMask >> t) & 1u && ((dirty' build/break_gen7/GeneratorEngine.host.c || \
	  { echo "gen_engine_break7: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen7 $(HOSTFLAGS) -I. -I$(GEN) modules/gen_engine.c \
	  -o build/gen_engine_break7 -lm
	@if ./build/gen_engine_break7 >/dev/null 2>&1; then \
	  echo "gen_engine_break7: FAILED (an off-to-arp Scene Load was not caught)"; \
	  exit 1; else echo "gen_engine_break7: caught (GE-7 fails as expected)"; fi
```

**Common set-up** (track 0, played Scene 0, effective length 16, Morph amount 0):
- lanes written with `gen_fieldSet()` on `gen_typeArp.fields[]` (the real descriptors);
- `stp` index 10 (16 steps) and `nln` index 15 (`100`), unless a law says otherwise;
- one active input at step 0: note 60, velocity 100, condition 0, roll 0.

**Engine laws (part 2):**
- **GE-2 (switch, G10):** with `in1 = 0` (code 1), built and ready:
  - `gen_tracksSwitched(0x01)` clears ready, and `gen_readStep(0, s, 0, &sp)` returns 0
    for every s;
  - `gen_buildNow(0x01)` sets ready, and step 0 fires again.
- **GE-3 (Pattern edit, G11):** add an input at step 8 and call `gen_patternChanged(0)`:
  - ready stays set before the service;
  - after one `gen_service()`, step 8 fires with `seq[0]` (a plain input restarts the
    position).
- **GE-6 (`ato`, FQ5):** type `arp` with `ato` off sets `gen_atoOffMask` bit 0 with
  intervals set, and also with all intervals `off` (pass-through). `ato` on clears it.
- **GE-7 (Scene Load, F-B1):**
  - start with track 0 `off` and settled (seven service passes; `gen_activeMask` 0);
  - write `host_type[0][0] = GEN_TYPE_ARP` and `in1 = 0` directly into the host arrays,
    with no setter (a Scene Load), and call `gen_patternChanged(0)`;
  - within seven `gen_service()` calls, `gen_activeMask` bit 0 and `gen_readyMask`
    bit 0 are set, and step 0 fires.

**Arp laws (plan §6.4–§6.6):**
- **GA-1 (sequences):** intervals `0, 4, 7` (codes 1, 5, 8). Steps 0..15 fire notes
  `60 + seq[k mod n]`, with seq as follows (computed from §6.4, `u-d` turns not
  repeated):

  | R | `up` | `dn` | `u-d` |
  |---|---|---|---|
  | 0 | 0 4 7 | 0 4 7 | 0 4 7 |
  | 1 | 0 4 7 12 16 19 | 12 16 19 0 4 7 | 0 4 7 12 16 19 |
  | 2 | 0 4 7 12 16 19 24 28 31 | 24 28 31 12 16 19 0 4 7 | 0 4 7 12 16 19 24 28 31 12 16 19 |
  | 3 | 0 4 7 … 36 40 43 (12) | 36 40 43 24 28 31 12 16 19 0 4 7 | up(12) then 24 28 31 12 16 19 (18) |

  Each output step has velocity 100, fill 100 and condition 0. `rnd` gives only notes
  from the `up` set, and two builds with the same LCG seed are identical.
- **GA-1b (entered order, A8):** intervals `in1 = 7`, `in2 = 0` (codes 8, 1) with R 0
  give `67 60 67 60 …`.
- **GA-2 (windows):** inputs at steps 4 and 12.
  - `stp` 4: steps 4..7 and 12..15 fire, all others are off, and each window starts at
    `seq[0]`.
  - `stp` 16 (`gap` 8): steps 4..11 and 12..15, 0..3 fire; the second window wraps.
- **GA-3 (`leg` input, G27):** as GA-2 with `stp` 4, but the input at step 12 has roll 10
  (`leg`). Step 12 then fires `seq[4 mod n]`, not `seq[0]`. Roll 11 and 12 behave the
  same.
- **GA-4 (conditions, G18):** the step-4 input has condition 5: step 4 carries 5, and
  steps 5..7 carry 26 (`lst`). With condition 0, all carry 0.
- **GA-5 (pass, G22):** all intervals `off` sets `gen_passMask` bit 0 and leaves
  `gen_trig` row 0 unchanged.
- **GA-6 (live folding, FQ10):** `arp_liveSet(0, 60, {13, 24, 36}, 3, 90, 1)` with lane
  `oct` 0 gives intervals `1 12 12` and an octave range of 2 (13 → 1 at +1, 24 → 12 at
  +1, 36 → 12 at +2). With `advance` 1, `arp_liveStep()` then yields notes
  `61 72 72 73 84 84 85 96 96 61 …`. With `nDist` 4, only the first three are used.
- **GA-7 (velocity bound):** for every pattern 0..15, every k < W (W 1..16) and v in
  {1, 64, 127}, `1 <= velocity <= v`.

### A-11 — `tools/midi_test/notemode_test.c` and `notemode_host.h` — **Modify** (the `MNM_ARP` laws)

`notemode_host.h` gains stand-ins:
- `scene_getGenType()` over `host_gen_type[16][7]`;
- `gen_passMask` (a host byte);
- `arp_liveSet()` and `arp_liveRelease()`, which record their arguments;
- `GEN_TYPE_ARP` and `GEN_TYPE_OFF`.

The existing `liveRec_triggerIn()` stand-in records the last `liveRec_trigger_t`,
including the L-15 `silent` byte once step 9 adds it.

Build and run it with `make -C tools/midi_test notemode_test && tools/midi_test/notemode_test`.
That Makefile is separate from `tools/dsp_test`, so this is its own gate line in §0.2.

**Laws:**
- **NM-ARP1 (precedence):** a Colloid track on its own channel (normally `MNM_PARA`)
  and a Tetrakt track (normally `MNM_LAYER4`) both resolve to `MNM_ARP` with type `arp`
  and pass clear. With the pass bit set, they resolve as before.
- **NM-ARP2:** a note-on on an `MNM_ARP` track triggers no voice (the trigger stand-in
  records nothing). `arp_liveSet()` gets root = the lowest held key, the other keys'
  distances in press order, and `newHold` 1 on the first key only.
- **NM-ARP3:** each note-on reports exactly one hit to `liveRec_triggerIn()`, of kind
  `LIVEREC_HIT_SINGLE`. From step 9 it has `silent == 1` (L-15).
- **NM-ARP4:** the last release calls `arp_liveRelease(track)` and frees the group.
- **NM-ARP5 (A-8, F-B3):** an arp group on slot 5 played from zero-based track 6, whose
  type then turns `off`. The next `midiNoteMode_service()` calls `arp_liveRelease(6)`
  and frees the group.

---

## 9. Colloid legato and sustain, and the live-record `leg` rule (plan §7.2, §7.3)

### L-1 — `Core/MIDI/MidiVoiceControl.h:82` and `MidiVoiceControl.c:407` — **Add** (the legato trigger)

Header, after `voiceControl_noteOnLayers()`:

```c
/*
 * Enqueue a legato trigger (S106 P1; plan G37). As voiceControl_noteOn()
 * (pending reset set), with VC_TRIGGER_LEGATO in the ring entry's layers
 * byte. instrumentManager_triggerTrack() strips the bit; a Colloid then
 * triggers without restarting attack-decay; every other type ignores it.
 */
#define VC_TRIGGER_LEGATO 0x80u
void voiceControl_noteOnLegato(uint8_t voice, uint8_t note, uint8_t vel);
```

Source:

```c
void voiceControl_noteOnLegato(uint8_t voice, uint8_t note, uint8_t vel)
{
	uint32_t primask;

	if (voice >= 7u)
		return;
	primask = voiceControl_irqSave();
	active_voices |= (1 << voice);
	voiceControl_enqueueTriggerLocked(voice, note, vel, VC_TRIGGER_LEGATO);
	voiceControl_pendingReset |= (uint8_t)(1u << voice);
	voiceControl_irqRestore(primask);
}
```

### L-2 — `Core/Sequencer/sequencer.h:224` and `sequencer.c:2494` — **Add** (`seq_triggerVoiceLegato()`)

```c
/*
 * A legato step trigger (S106 P1; plan G37): as seq_triggerVoice(voice, vol,
 * note, 1) (hardware trigger, MIDI note-off/on, track MIDI TX) but the voice
 * trigger carries the legato flag (voiceControl_noteOnLegato()).
 */
void seq_triggerVoiceLegato(uint8_t voiceNr, uint8_t vol, uint8_t note);
```

```c
void seq_triggerVoiceLegato(uint8_t voiceNr, uint8_t vol, uint8_t note)
{
	if (voiceNr > 6)
		return;
	if (voiceNr >= 5) {
		trigger_triggerVoice(5, TRIGGER_OFF);
		trigger_triggerVoice(6, TRIGGER_OFF);
	} else {
		trigger_triggerVoice(voiceNr, TRIGGER_OFF);
	}
	voiceControl_noteOff(voiceNr);
	voiceControl_noteOnLegato(voiceNr, note, vol);
	midiOut_trackTrigger(voiceNr, seq_perTrackPattern[voiceNr], note, vol);
}
```

### L-3 — `sequencer.c` `seq_firePlainStep()` (K-3) — **Modify** (the plain trigger: legato, sustain)

The step event and the deferred fire both reach the plain trigger through this one
helper (K-3), so this one body change covers both:

```c
/*
 * Fire one plain step (S106 P1; plan §7.1, §7.2).
 *
 * What: a `leg`/`l+s` step triggers legato (a Colloid keeps its envelope
 * stages); a `sus`/`l+s` step opens no length window, so the fill cannot
 * release the note within the step (the hold at the step event, L-4, does the
 * rest; FQ7: sus wins). Every other value is today's plain trigger and window.
 * Context: TIM3. Affiliates: seq_fireStepTrigger(), seq_fireDeferred().
 */
static void seq_firePlainStep(uint8_t track, uint8_t roll, uint8_t vel,
                              uint8_t note, uint8_t fill)
{
	if (SEQ_ROLL_HAS_LEG(roll))
		seq_triggerVoiceLegato(track, vel, note);
	else
		seq_triggerVoice(track, vel, note, 1);
	if (!SEQ_ROLL_HAS_SUS(roll))
		seq_lenStart(track, fill);   /* S096 P3 */
}
```

### L-4 — `sequencer.c` after R-4's block (the step event) — **Add** (the sustain hold)

After `const uint8_t step_fires = ...;`:

```c
		/*
		 * Sustain on a step (S106 P1; plan G36, FQ8).
		 *
		 * What: a passing step whose roll value is `sus` or `l+s` cancels the
		 * track's running length window (a previous step's fill) and asks the
		 * slot for a gate hold: a Colloid renews its gate past this step and
		 * drops a pending non-forced release, so the note cannot enter its
		 * release during the step. Empty steps count too. Forced releases
		 * (mute, a Scene/track change) still act. Other engines ignore the
		 * request. With `col_sustain` on the note holds anyway.
		 * Context: TIM3. Affiliates: instrumentManager_requestGateHold().
		 */
		if (step_allowed)
			seq_sustainHold(track, sp.roll);
```

The body is a static helper beside `seq_firePlainStep()` (K-3), so the host test can
extract it (L-14):

```c
/* S106 P1 (plan G36): the sustain hold of one passing step; see the step
 * event's comment. Context: TIM3. */
static void seq_sustainHold(uint8_t track, uint8_t roll)
{
	if (!SEQ_ROLL_HAS_SUS(roll))
		return;
	seq_lenWindow[track] = 0u;
	instrumentManager_requestGateHold(track);
}
```

### L-5 — `seq_fireDeferred()` — **No change** beyond K-3

Its plain branch already calls `seq_firePlainStep(track, sp.roll, …)` (K-3), with `sp`
from `seq_stepRead()` (R-10), so L-3 covers it.

### L-6 — `Core/DSP/Instruments/Colloid/ColloidVoice.c:1258–1303` and `ColloidVoice.h:620` — **Modify / Add** (the legato twin)

Rename the body to a static helper with a `legato` argument, and keep the public functions:

```c
/*
 * The Colloid trigger (S095 P2; S096 P3 gate; S106 P1 legato).
 *
 * legato 0: today's trigger, bit-identical (both attacks restart from their
 * levels, the pitch envelope too). legato 1 (plan G37, FQ6 "as written"):
 * the three envelope stages are left as they are, whatever they are; the
 * note, velocity, LFO retrigger, gate and per-note draws are as for any
 * trigger (schedule SD7). Recording never writes `leg` on a note in release
 * (MidiNoteModes.c, G40); a menu-set or automated `leg` applies as written.
 */
static void col_trigger(ColloidVoice *voice, uint8_t source_slot,
                        uint8_t velocity, uint8_t note,
                        uint32_t stepSamples, uint8_t first, uint8_t legato);

void Colloid_triggerVoice(ColloidVoice *voice, const uint8_t source_slot,
                          const uint8_t velocity, const uint8_t note,
                          const uint32_t stepSamples, const uint8_t first)
{
	col_trigger(voice, source_slot, velocity, note, stepSamples, first, 0u);
}

void Colloid_triggerVoiceLegato(ColloidVoice *voice, const uint8_t source_slot,
                                const uint8_t velocity, const uint8_t note,
                                const uint32_t stepSamples)
{
	col_trigger(voice, source_slot, velocity, note, stepSamples, 1u, 1u);
}
```

Inside the body, guard the three stage writes:

```c
	/* both attacks restart from their current levels (S106 P1: not legato) */
	if (!legato) {
		voice->ampEg.stage = COL_EG_ATTACK;
		voice->fltEg.stage = COL_EG_ATTACK;
	}
	...
	if (!legato)
		voice->pitchEg.stage = COL_EG_ATTACK;   /* with the amp and filter (P3b) */
```

Header (`ColloidVoice.h:620`), beside `Colloid_triggerVoice()`:

```c
/* S106 P1: a legato trigger: as a first hit, but no envelope stage restarts. */
void Colloid_triggerVoiceLegato(ColloidVoice *voice, uint8_t source_slot,
                                uint8_t velocity, uint8_t note,
                                uint32_t stepSamples);
```

The 64 host-test calls in `tools/dsp_test/modules/colloid.c` keep compiling unchanged.

### L-7 — `Core/DSP/Instruments/InstrumentManager.c:3338–3341`, `:3405–3419` — **Modify** (`instrumentManager_triggerTrack()`)

At the top of the body:

```c
    /*
     * S106 P1: the legato flag rides in the layers byte (VC_TRIGGER_LEGATO,
     * MidiVoiceControl.h). It is stripped here, so a Tetrakt still sees its
     * layer mask (0 = lon) unchanged, and only the Colloid case reads it.
     */
    const uint8_t legato = (uint8_t)((layers & VC_TRIGGER_LEGATO) != 0u);

    layers = (uint8_t)(layers & (uint8_t)~VC_TRIGGER_LEGATO);
```

The Colloid case:

```c
        if (legato && reset)
            Colloid_triggerVoiceLegato(instrumentManager_colloidRuntime(slot), slot,
                                       velocity, note,
                                       seq_trackStepSamples(trigger_track));
        else
            Colloid_triggerVoice(instrumentManager_colloidRuntime(slot), slot,
                                 velocity, note, seq_trackStepSamples(trigger_track),
                                 reset);
```

**Gate (§11.2):** this function is inlined into the render loop's trigger drain
(`MidiVoiceControl.c:117–131`, the S102 note). The loop gates must stay exact. If a
register moves, keep the strip and branch in a `noinline` helper.

### L-8 — `InstrumentManager.c:415`, `:3014–3021`, `:3548` — **Add** (the sustain hold request)

After `instrumentManager_gateRelease[]`:

```c
/*
 * Per-slot sustain hold request (S106 P1; plan G36; RAM +6 B SRAM1, row L).
 *
 * What: 0 none, else trigger track + 1: the slot's Colloid must not enter
 * release during the current step. Written by TIM3 at a `sus`/`l+s` step
 * (instrumentManager_requestGateHold()); consumed in
 * instrumentManager_calcSlotAsync() before the release request: the gate is
 * renewed to the track's step length + 64 samples (two blocks, schedule
 * SD8), and a pending non-forced release (1) is dropped; a forced one (2)
 * still acts. Only a Colloid slot acts; other types clear it unread.
 */
static volatile uint8_t instrumentManager_gateHold[INSTRUMENT_SLOT_COUNT];
```

In `instrumentManager_calcSlotAsync()`, before `if (instrumentManager_gateRelease[slot]) {`
(`:3014`):

```c
    if (instrumentManager_gateHold[slot]) {
        const uint8_t t = (uint8_t)(instrumentManager_gateHold[slot] - 1u);

        instrumentManager_gateHold[slot] = 0u;
        if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) ==
            INSTRUMENT_TYPE_COL) {
            if (instrumentManager_gateRelease[slot] == 1u)
                instrumentManager_gateRelease[slot] = 0u;
            Colloid_gateRenew(instrumentManager_colloidRuntime(slot),
                              seq_trackStepSamples(t) + 2u * OUTPUT_DMA_SIZE);
        }
    }
```

After `instrumentManager_requestGateRelease()`:

```c
void instrumentManager_requestGateHold(uint8_t trigger_track)
{
    uint8_t slot;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u) : trigger_track;
    instrumentManager_gateHold[slot] = (uint8_t)(trigger_track + 1u);
}
```

Clear the hold beside the two release-request resets (`:2140`, `:2586`). Declare it in
`InstrumentManager.h` beside `instrumentManager_requestGateRelease()` (`:1185`):

```c
/* S106 P1: no release during this step (a `sus` step); any context. */
void instrumentManager_requestGateHold(uint8_t trigger_track);
```

### L-9 — `InstrumentManager.c` after `instrumentManager_renewGate()` (`:3562`) — **Add** (the stage test)

```c
/*
 * Is the slot's Colloid note sounding before release? (S106 P1; plan G40)
 *
 * What: 1 when the slot holds a Colloid whose amp envelope is in attack,
 * decay or sustain (COL_EG_ATTACK..COL_EG_SUSTAIN, ColloidVoice.h:261-265);
 * 0 in release, idle, or for any other type. Why: live record writes `leg`
 * only on a note that is not releasing. Context: foreground; the stage is
 * one byte written in the render context, so the read is atomic.
 */
uint8_t instrumentManager_colloidNoteHeld(uint8_t slot)
{
    uint8_t stage;

    if (slot >= INSTRUMENT_SLOT_COUNT ||
        instrumentManager_typeEngine(instrumentManager_slotType(slot)) !=
            INSTRUMENT_TYPE_COL)
        return 0u;
    stage = instrumentManager_colloidRuntime(slot)->ampEg.stage;
    return (uint8_t)(stage >= COL_EG_ATTACK && stage <= COL_EG_SUSTAIN);
}
```

Declare it in `InstrumentManager.h`.

### L-10 — `MidiNoteModes.c:111` and `:643–664` — **Add / Modify** (normal-mode held state; the `leg` rule)

After `static uint8_t midiNoteMode_epoch;`:

```c
/*
 * Normal-mode held keys and the legato candidate (S106 P1; plan G40;
 * RAM +21 B SRAM1, row L).
 *
 * midiNoteMode_held[t]: keys held on track t in MNM_NORMAL (MIDI and the
 * chromatic keyboard's single keys both arrive here). midiNoteMode_legPend[t]:
 * 0xFF none, else the step a note-on arrived on while other keys were held
 * and the track's Colloid was sounding before release. A release on that
 * same step marks the recorded hit `leg` (liveRec_markLegato()). The decision
 * waits for the release because legato playing releases the old key just
 * after pressing the new one.
 */
static uint8_t midiNoteMode_held[7];
static uint8_t midiNoteMode_legPend[7];
/*
 * midiNoteMode_legNote[t]: the candidate's own key (the internal note of the
 * note-on that set legPend). Only the release of a *different* key marks
 * `leg`: G40 asks for a release of one of the keys held when the new note
 * arrived. Any key pressed later is itself a note-on and replaces the
 * candidate, so "not the candidate's key" is exactly "a key held before it".
 * The first schedule counted releases only; tapping a second key over a held
 * one then marked `leg` on its own release (F-B4).
 */
static uint8_t midiNoteMode_legNote[7];
```

`midiNoteMode_init()` clears `held[]` to 0, `legPend[]` to `0xFF` and `legNote[]` to `0xFF`.

The NORMAL branch of `midiNoteMode_noteOn()` (`:643–651`):

```c
    /*
     * NORMAL (S096 P3: the S083 single trigger, moved here unchanged).
     * S106 P1 (G40): on a Colloid track, a note-on while other keys are held
     * and the note is sounding before release (read before this trigger)
     * becomes a legato candidate for this step.
     */
    {
        const uint8_t slot = midiNoteMode_slotOf(track);
        seq_track_time_t snap;

        midiNoteMode_legPend[track] = 0xFFu;
        if (midiNoteMode_held[track] > 0u &&
            instrumentManager_colloidNoteHeld(slot)) {
            seq_captureTrackTime(track, &snap);
            midiNoteMode_legPend[track] = (uint8_t)snap.stepIndex;
            midiNoteMode_legNote[track] = internal;
        }
        if (midiNoteMode_held[track] < 0xFFu)
            midiNoteMode_held[track]++;
    }
    seq_triggerVoice(track, vel, internal, 1u);
    liveRec_triggerIn(&lr);
```

The NORMAL tail of `midiNoteMode_noteOff()`:

```c
    /*
     * NORMAL and LAYER4: a note-off still ends an overlay roll (handled by
     * MidiNotes before this call); a single trigger ignores it.
     * S106 P1 (G40): on the step of a legato candidate, the release of a key
     * held before it (any key but the candidate's own) marks the recorded hit
     * `leg`. The candidate's own release, or any release on a later step,
     * only ends the candidate.
     */
    if (track < 7u) {
        seq_track_time_t snap;

        if (midiNoteMode_held[track] > 0u)
            midiNoteMode_held[track]--;
        if (midiNoteMode_legPend[track] != 0xFFu) {
            if (internal != midiNoteMode_legNote[track]) {
                seq_captureTrackTime(track, &snap);
                if ((uint8_t)snap.stepIndex == midiNoteMode_legPend[track])
                    liveRec_markLegato(track);
            }
            midiNoteMode_legPend[track] = 0xFFu;
        }
    }
    return 1u;
```

### L-11 — `Core/Sequencer/LiveRecord.c:69`, `:365`, `:1208–1216` — **Add** (the last hit's step)

After `static uint8_t liveRec_target = 0u;`:

```c
/*
 * The step each track's last recorded hit was placed on (S106 P1; plan G40;
 * RAM +7 B SRAM1, row L). 0xFF = none in this take. Writer:
 * liveRec_commitHit(); reader: liveRec_markLegato(); reset by
 * liveRec_newTake().
 */
static uint8_t liveRec_lastHitStep[NUM_TRACKS];
```

`liveRec_newTake()` (`:365`) adds `memset(liveRec_lastHitStep, 0xFF, sizeof(liveRec_lastHitStep));`.

`liveRec_commitHit()`, after a successful `liveRec_writeStep(...)`:

```c
    liveRec_lastHitStep[track] = pl->step;   /* S106 P1 */
```

### L-12 — `LiveRecord.c` after `liveRec_commitHit()` and `LiveRecord.h:125` — **Add** (`liveRec_markLegato()`)

```c
/*
 * Mark the track's last recorded hit legato (S106 P1; plan G40).
 *
 * What: while live record writes the Pattern, the step of the track's last
 * recorded hit gets roll `leg`, or `l+s` when it already holds a menu-set
 * `sus`. A step with a roll rate keeps its rate. Why: MidiNoteModes decided
 * (at the release) that the hit was a legato note-on on a sounding Colloid
 * note. Recording never writes `sus` (FQ8). Inputs: track. Output: one
 * patSvc_setStepRoll() write. Context: foreground (MIDI dispatch).
 */
void liveRec_markLegato(uint8_t track)
{
    uint8_t step;
    pat_step_specials_t sp;

    if (track >= NUM_TRACKS || !liveRec_patternWriting() ||
        liveRec_lastHitStep[track] >= NUM_STEPS)
        return;
    step = liveRec_lastHitStep[track];
    sp = pat_readStepSpecials(liveRec_target, track, step);
    if (SEQ_ROLL_IS_RATE(sp.roll))
        return;
    (void)patSvc_setStepRoll(liveRec_target, track, step,
                             (sp.roll == SEQ_ROLL_SUS) ? SEQ_ROLL_LSUS
                                                       : SEQ_ROLL_LEG);
}
```

Header:

```c
/* S106 P1: mark the track's last recorded hit `leg` (MidiNoteModes, G40). */
void    liveRec_markLegato(uint8_t track);
```

### L-13 — Paraphonic recording — **No change** (verified; FQ8)

`liveRec_writeHitAutomation()` (`LiveRecord.c:1171`) and the paraphonic `col_sustain` queue
(`MidiNoteModes.c:288`, `midiNoteMode_queueSus()`) are unchanged. Nothing in this schedule
writes `sus` from any recording.

### L-14 — host tests — **Modify** `colloid`, `seq_rolltypes`, `notemode_test`

**`tools/dsp_test/modules/colloid.c`** compiles the extracted `ColloidVoice.c` text
(`build/gen/ColloidVoice.host.c`, the existing rule), so the new laws run the firmware's
`Colloid_triggerVoiceLegato()`:
- **CL-LEG1:** for each starting amp/filter/pitch stage in {ATTACK, DECAY, SUSTAIN},
  `Colloid_triggerVoiceLegato(v, 0, 90, 70, 4410)` leaves all three stages unchanged.
- **CL-LEG2:** the same in RELEASE: the stages stay RELEASE.
- **CL-LEG3:** after the call, `v->note == 70` and `v->gateLeft == 4410`, and
  `susBreak` and `changeArm` are 0, exactly as `Colloid_triggerVoice(…, 1)` sets them.
- **CL-LEG4 (control):** `Colloid_triggerVoice(v, 0, 90, 70, 4410, 1)` from DECAY sets
  all three stages to ATTACK.
- **Break:** add a rule in the existing `break_col_*` style. It seds
  `if (!legato) {` to `if (1) {` in the extracted text, guarded by a grep, and CL-LEG1
  must fail.

**`seq_rolltypes` (K-6)** extracts `seq_sustainHold` as well, and the test owns
`seq_lenWindow[7]`. It adds recorders `seq_triggerVoiceLegato()` → `{L, track, vel,
note}` and `instrumentManager_requestGateHold()` → `{H, track}`. The laws replace RT-1
and RT-3's plain expectation for the gate values:
- **RT-LEG:** roll 10 records `L` then `W`; roll 12 records only `L` (no window).
- **RT-SUS:** roll 11 records `T` and no `W`.
- **RT-HOLD:** `seq_sustainHold(t, r)` with `seq_lenWindow[t] = 9`:
  - for r in {11, 12}: records `H t` and leaves the window 0;
  - for every other r 0..12: records nothing and leaves the window 9.
- **RT-1 (revised):** 10..12 still record exactly one trigger (`T` or `L`) and never `R`.
- **Break 2:** sed `if (SEQ_ROLL_HAS_LEG(roll))` to `if (0)` in `rt_funcs.c`, and
  RT-LEG must fail.

**`tools/midi_test/notemode_test.c`** (stand-ins in `notemode_host.h`:
`instrumentManager_colloidNoteHeld()` over a host byte, `seq_captureTrackTime()` over a
host step, and `liveRec_markLegato()`, which counts calls):
- **NM-LEG1:** hold 60, then press 64 with the voice sounding, then release 60 on the
  same step: one `liveRec_markLegato()` call.
- **NM-LEG2:** as NM-LEG1, but 60 is released on the next step: no call.
- **NM-LEG3:** as NM-LEG1 with the voice in release (`colloidNoteHeld` 0): no call.
- **NM-LEG4 (F-B4):** hold 60, then press and release 64 on the same step: no call (the
  candidate's own key). Releasing 60 afterwards on that step also marks nothing,
  because the candidate already ended.
- **NM-LEG5:** a non-Colloid slot (`colloidNoteHeld` 0 by type) never calls it.

### L-15 — `LiveRecord.h:85–99`, `LiveRecord.c:1218–1221`, `MidiNoteModes.c` `midiNoteMode_arpOn()` — **Modify** (a hit that did not sound places no echo mark; SD14, plan R6)

**Why.** For every recorded hit, `liveRec_commitHit()` either places an echo mark
(`seq_suppressStepOnce()`, when the hit is quantised to a later step) or cancels a
pending trigger (`seq_cancelPendingTrigger()`, when it lands on the current step). Both
exist so that a live note that already sounded does not play twice. An `MNM_ARP` key
never sounds (SD4). On an arp track the marked step's trigger is the arp's own, so the
first run silenced the first live-arp note, or the store's note, on that step. The plan
lists echo marks under R6; the first schedule had no entry for them.

`LiveRecord.h`, `liveRec_trigger_t`, after `uint8_t autoValue[4];`:

```c
    /*
     * S106 P1 (schedule SD14): 1 when the hit did not trigger the voice (an
     * MNM_ARP key: the arp plays the step). liveRec_commitHit() then places
     * no echo mark and cancels no pending trigger, because there is no live
     * note to de-duplicate. 0 for every other source (memset by every
     * builder). Stack-only struct: no static RAM.
     */
    uint8_t silent;
```

The base tree has three builders of a `liveRec_trigger_t` (verified with
`grep -rn "liveRec_trigger_t [a-z]*;" Core`):
- `midiNoteMode_report()` (`MidiNoteModes.c:321`) and the NORMAL note-on
  (`MidiNoteModes.c:607`) memset the record, so `silent` is 0 with no edit;
- the button handler's builder (`buttonHandler.c:1025`) sets each field by hand with
  **no memset**. Add, after `t.autoCount = 0u;` (`:1040`):

  ```c
      t.silent = 0u;              /* S106 P1 (SD14): a panel/overlay hit sounds */
  ```

  Without this line, `silent` is uninitialised stack and can suppress echo marks at
  random.

`liveRec_commitHit()`, replacing the four lines after `liveRec_writeHitAutomation(...)`:

```c
    if (!t || !t->silent) {          /* S106 P1 (SD14): a silent hit has no echo */
        if (pl->rel > 0)
            seq_suppressStepOnce(track, pl->step, pl->ahead);
        else if (pl->rel == 0)
            seq_cancelPendingTrigger(track, pl->step);
    }
```

`midiNoteMode_arpOn()` (A-7): replace
`midiNoteMode_report(track, internal, vel, LIVEREC_HIT_SINGLE, ageUs, 0, 0, 0u);` with
the same record, marked silent:

```c
    {
        liveRec_trigger_t lr;

        memset(&lr, 0, sizeof(lr));
        lr.track = track;
        lr.note = internal;
        lr.velocity = vel;
        lr.kind = LIVEREC_HIT_SINGLE;
        lr.source = LIVEREC_SRC_MIDI;
        lr.note_is_default = (uint8_t)(internal == MIDI_NOTEMAP_ROOT_INTERNAL);
        lr.age_us = ageUs;
        lr.silent = 1u;               /* S106 P1 (SD14): the arp plays the step */
        liveRec_triggerIn(&lr);
    }
```

**Host law** (`tools/dsp_test/modules/liverec_echo.c`, new). It extracts
`liveRec_commitHit` from `LiveRecord.c` (verified extractable) and the
`liveRec_trigger_t` typedef from `LiveRecord.h`. Stand-ins:
- `liveRec_writeStep()` returns 1;
- `liveRec_writeHitAutomation()` is a no-op;
- `seq_suppressStepOnce()` and `seq_cancelPendingTrigger()` count their calls;
- `liveRec_lastHitStep[7]` is owned by the test;
- `seq_place_t` is extracted from `sequencer.h` with `--typedef`.

The laws:
- **LE-1:** a non-silent hit with `rel` 1 calls `seq_suppressStepOnce()` once, and one
  with `rel` 0 calls `seq_cancelPendingTrigger()` once.
- **LE-2:** a silent hit calls neither, for `rel` −1, 0 and 1.
- **Break:** sed `if (!t || !t->silent) {` to `if (1) {`, and LE-2 must fail.

---

## 10. The commit job (plan §5.5, G31, G42, G43)

### C-1 — `Core/Menu/CopyClear/copyClearService.h:27–30`, `:127` — **Add** (the job class)

```c
#define CC_JOB_PASTE      0x10u
#define CC_JOB_CLEAR      0x20u
/*
 * S106 P1: rewrite one track's Pattern from its generator (the `cmt` cell,
 * plan §5.5). kind = CC_KIND_TRACK, scene = the track's played Scene,
 * track = the track. Executor: ccSvc_runGeneratorCommit().
 */
#define CC_JOB_GEN_COMMIT 0x30u
```

and after `ccSvc_runRegionReset()`:

```c
/* S106 P1: the generator commit executor (bounded; DONE/WAIT/DROP). */
uint8_t ccSvc_runGeneratorCommit(const cc_job_t *job);
```

### C-2 — `copyClearService.c` after `ccSvc_runPatternClear()` (ends `:1086`), and `:1683–1684` — **Add / Modify**

Dispatch in `ccSvc_tick()` (`:1683–1684`). Keep the existing ternary exactly, and put
one `if` in front of it. Do **not** convert it to a `switch`: in the first run the
`switch` let LTO merge `ccCopy_runJob()` (4,488 B) and `ccClear_runJob()` (3,496 B) into
a 9,012 B `ccSvc_tick()`, and it shuffled their inlined children (`S106_P1x` F-F1, §0.7
R6).

```c
        } else if ((job->op & CC_JOB_CLASS_MASK) == CC_JOB_GEN_COMMIT) {
            /* S106 P1: the generator commit runs in the same service, holding
             * the raw block API exclusively like every Pattern job. */
            r = ccSvc_runGeneratorCommit(job);
        } else {
            r = ((job->op & CC_JOB_CLASS_MASK) == CC_JOB_PASTE)
                    ? ccCopy_runJob(job) : ccClear_runJob(job);
        }
```

(The first `if` of that chain is the existing `ccSvc_jobLoadPending()` drop, unchanged.)
Define the executor `__attribute__((noinline))`, so it stays one out-of-line function
and does not change how the existing runners inline:

```c
__attribute__((noinline)) uint8_t ccSvc_runGeneratorCommit(const cc_job_t *job)
```

**Check after step 10:** `arm-none-eabi-nm -S build/lxr02.elf | grep -E
"ccCopy_runJob|ccClear_runJob|ccSvc_tick|ccSvc_runGeneratorCommit"` must show:
- `ccCopy_runJob` and `ccClear_runJob` as separate symbols, as at B-1 (4,488 B and
  3,496 B, measured at `1d2e42ca`);
- `ccSvc_runGeneratorCommit` as its own symbol;
- no `ccSvc_tick` symbol larger than 2,000 B. At B-1 it has no symbol of its own (it is
  inlined into its caller); the first run's merged one was 9,012 B.

Otherwise stop and report (R6).

In the same function's DROP handling, and in `ccSvc_dropQueued()` for every dropped
queue entry, **Add**:

```c
            /* S106 P1: a dropped commit unfreezes its track. */
            if ((job->op & CC_JOB_CLASS_MASK) == CC_JOB_GEN_COMMIT)
                gen_commitEnd(job->track, job->scene, 0u);
```

The executor:

```c
/*
 * Rewrite one track from its generator (S106 P1; plan §5.5, G31, G42, G43).
 *
 * What, in the paste engine's phases:
 *  sub 0: CLAIM + EVACUATE (ccSvc_claimAndEvacuate());
 *  sub 1: CHECK - for every step, the new block's chunks against the live
 *         block's, against pat_rawFreeChunks(); no room refuses the whole
 *         commit before anything changes (FQ4);
 *  sub 2: PLACE - each step's block from gen_commitBuildStep(): the built
 *         trigger, the type's specials (as built: the last random roll is
 *         fixed data), the specials the type passes through kept from the
 *         Pattern step, every other special cleared, and the step's
 *         automation kept when `ato` is on, removed when it is off; growing
 *         steps use pat_rawPlace() with compaction, shrinking ones
 *         ccSvc_rewriteShrink();
 *  sub 3: FINISH - gen_commitEnd(..., 1) sets the track's generator off
 *         (G42), release, UI refresh.
 * Why: one bounded, publication-safe rewrite through the copy/clear service
 * (MEMORY.md: copy/clear holds the raw block API exclusively). The track is
 * frozen from request to end (schedule SD10), so its own Pattern writes do
 * not rebuild the store it reads.
 * Inputs: the queue-head job. Outputs: the rewritten Pattern track; the
 * generator off. Returns DONE / WAIT / DROP.
 */
uint8_t ccSvc_runGeneratorCommit(const cc_job_t *job)
{
    cc_run_t *run = &ccSvc_runState;
    uint8_t block[PAT_RAW_BLOCK_MAX];
    uint8_t n;

    switch (run->sub) {
    case 0u: {
        const uint8_t r = ccSvc_claimAndEvacuate(job->scene);

        if (r != CC_RUN_DONE)
            return r;
        if (!gen_commitStillValid(job->track, job->scene)) {
            ccSvc_release();
            gen_commitEnd(job->track, job->scene, 0u);
            return CC_RUN_DROP;
        }
        run->cursor = 0u;
        run->aux = pat_rawFreeChunks(job->scene);
        run->sub = 1u;
        return CC_RUN_WAIT; }
    case 1u: /* CHECK */
        for (n = 0u; n < CC_SNAPSHOT_PER_TICK && run->cursor < NUM_STEPS; n++) {
            uint8_t mode;
            uint8_t live[PAT_RAW_BLOCK_MAX];
            uint16_t entry;
            const uint8_t step = (uint8_t)run->cursor++;
            const uint8_t new_c = (uint8_t)(gen_commitBuildStep(
                job->track, step, job->scene, block, &mode) / 4u);
            const uint8_t old_c = (uint8_t)(pat_rawReadBlock(
                job->scene, job->track, step, live, &entry) / 4u);

            if (new_c > old_c) {
                if (run->aux < new_c) {
                    ccSvc_traceDropReason(AUTOSAVE_TRACE_CC_DROP_NO_ROOM, step);
                    ccSvc_release();
                    gen_commitEnd(job->track, job->scene, 0u);
                    return CC_RUN_DROP;
                }
                run->aux = (uint16_t)(run->aux - new_c + old_c);
            } else {
                run->aux = (uint16_t)(run->aux + old_c - new_c);
            }
        }
        if (run->cursor < NUM_STEPS)
            return CC_RUN_WAIT;
        run->sub = 2u;
        run->cursor = 0u;
        run->aux = 0u;
        return CC_RUN_WAIT;
    case 2u: /* PLACE */
        for (n = 0u; n < CC_STEPS_PER_TICK && run->cursor < NUM_STEPS; n++) {
            const uint8_t step = (uint8_t)run->cursor;
            uint8_t mode;
            uint8_t live[PAT_RAW_BLOCK_MAX];
            uint16_t entry;
            uint8_t bytes;
            uint8_t old_bytes;

            if ((run->aux & 1u) != 0u) {
                if (ccSvc_swapReturnPending(job->scene, job->track, step) ==
                    CC_RUN_WAIT)
                    return CC_RUN_WAIT;
                run->cursor++;
                continue;
            }
            bytes = gen_commitBuildStep(job->track, step, job->scene, block,
                                        &mode);
            old_bytes = pat_rawReadBlock(job->scene, job->track, step, live,
                                         &entry);
            if (bytes > old_bytes) {
                if (pat_rawPlace(job->scene, job->track, step, block, mode)) {
                    run->cursor++;
                    continue;
                }
                if (patSvc_exclusiveCompactStep(job->scene))
                    return CC_RUN_WAIT;
                ccTrace_anomaly(AUTOSAVE_TRACE_CC_ANOM_GROW_UNPLACEABLE,
                                job->scene, job->track, step,
                                (uint8_t)(bytes / 4u));
                run->cursor++;
                continue;
            }
            if (ccSvc_rewriteShrink(job->scene, job->track, step, block, bytes,
                                    mode) == CC_RUN_WAIT)
                return CC_RUN_WAIT;
            run->cursor++;
        }
        if (run->cursor < NUM_STEPS)
            return CC_RUN_WAIT;
        run->sub = 3u;
        return CC_RUN_WAIT;
    default: /* FINISH */
        gen_commitEnd(job->track, job->scene, 1u);
        ccSvc_release();
        ccSvc_patternChangedUi(job->scene, job->track);
        return CC_RUN_DONE;
    }
}
```

`ccSvc_patternChangedUi()` (`:218–232`) repaints the STEP row only in VOICE/STEP mode.
**Add** the Generator mode:

```c
    /* S106 P1: the Generator page repaints its output row. */
    if (mode == SELECT_MODE_GEN)
        menu_generatorRefreshLeds();
```

Add `#include "GeneratorEngine.h"` to `copyClearService.c`.

### C-3 — `GeneratorEngine.c` — **Modify / Add** (replace the step-6 stubs with the commit functions)

```c
/*
 * The generator commit (S106 P1; plan §5.5).
 *
 * gen_requestCommit(): refuses unless `scene` is the track's played Scene
 *   and the active Scene (schedule SD2), the track's generator is on, ready,
 *   not passing through and not held live (FQ2), and no commit is running;
 *   then freezes the track (no rebuild, SD10) and queues the copy/clear job.
 *   Returns 1 when queued.
 * gen_commitStillValid(): the same tests at the job's start (a type change
 *   or a Scene switch may have happened while the job was queued).
 * gen_commitBuildStep(): one step's new block: trigger = the built bit;
 *   specials = the built slots (after the type's commitStep()), skipping a
 *   slot equal to its default (note 63, velocity 100, fill 100, condition
 *   0); passthrough specials from the Pattern step; automation kept when
 *   `ato` is on (G43). Returns the block bytes (0 = empty) and the trigger
 *   mode.
 * gen_commitEnd(): ok sets the generator off (G42) and requests the track;
 *   always unfreezes.
 * Context: foreground (the menu, the copy/clear service).
 */
uint8_t gen_requestCommit(uint8_t track, uint8_t scene)
{
    const uint8_t bit = (uint8_t)(1u << track);
    cc_job_t job;

    if (track >= NUM_TRACKS || gen_freezeMask != 0u ||
        scene != scene_getActiveIndex() ||
        !gen_commitStillValid(track, scene))
        return 0u;
    memset(&job, 0, sizeof(job));
    job.op = CC_JOB_GEN_COMMIT;
    job.kind = CC_KIND_TRACK;
    job.scene = scene;
    job.track = track;
    gen_freezeMask |= bit;
    if (ccSvc_enqueue(&job) == 0u) {
        gen_freezeMask &= (uint8_t)~bit;
        return 0u;
    }
    return 1u;
}

uint8_t gen_commitRunning(void)
{
    return (uint8_t)(gen_freezeMask != 0u);
}

uint8_t gen_commitStillValid(uint8_t track, uint8_t scene)
{
    const uint8_t bit = (uint8_t)(1u << track);

    return (uint8_t)(track < NUM_TRACKS &&
                     seq_getTrackPlayedScene(track) == scene &&
                     (gen_activeMask & bit) != 0u &&
                     (gen_readyMask & bit) != 0u &&
                     (gen_passMask & bit) == 0u &&
                     (gen_liveMask & bit) == 0u);
}

uint8_t gen_commitBuildStep(uint8_t track, uint8_t step, uint8_t scene,
                            uint8_t out[PAT_RAW_BLOCK_MAX],
                            uint8_t *trigger_mode)
{
    const gen_type_desc_t *d = gen_typeDesc(gen_builtType[track]);
    const uint8_t on = (uint8_t)((gen_trig[track][step >> 3u] >> (step & 7u)) & 1u);
    pat_step_specials_t live;
    pat_step_specials_t sp;
    pat_automation_entry_t autos[PAT_BLOCK_AUTO_COUNT_MASK];
    uint8_t block[PAT_RAW_BLOCK_MAX];
    uint8_t spec[GEN_SPECIAL_SLOTS];
    uint16_t entry;
    uint8_t count = 0u;
    uint8_t k;

    memset(&live, 0, sizeof(live));
    if (pat_rawReadBlock(scene, track, step, block, &entry) != 0u)
        count = pat_rawDecode(block, &live, autos, PAT_BLOCK_AUTO_COUNT_MASK);
    if (!scene_getGenAto(scene, track))
        count = 0u;                                /* G43: blank automation */
    (void)gen_readStep(track, step, 0u, &sp);     /* defaults + built slots */
    sp.flags = 0u;
    if (on) {
        memcpy(spec, gen_spec[track][step], GEN_SPECIAL_SLOTS);
        if (d->commitStep)
            d->commitStep(step, spec);
        for (k = 0u; k < GEN_SPECIAL_SLOTS; k++) {
            const uint8_t b = d->special_bit[k];
            const uint8_t v = spec[k];
            const uint8_t isDefault =
                (b == PAT_SPECIAL_NOTE_BIT && v == PAT_DEFAULT_NOTE) ||
                (b == PAT_SPECIAL_VEL_BIT && v == PAT_DEFAULT_VELOCITY) ||
                (b == PAT_SPECIAL_FILL_BIT && v >= 100u) ||
                (b == PAT_SPECIAL_COND_BIT && v == 0u);

            gen_applySpecial(&sp, b, v);
            if (isDefault)
                sp.flags &= (uint8_t)~b;
        }
    }
    /* Passthrough specials keep the Pattern step's values (G43). */
    if (d->passthrough_bits & live.flags & PAT_SPECIAL_ROLL_BIT)   sp.roll = live.roll;
    if (d->passthrough_bits & live.flags & PAT_SPECIAL_TIMING_BIT) sp.timing = live.timing;
    if (d->passthrough_bits & live.flags & PAT_SPECIAL_RHYTHM_BIT) sp.rhythm = live.rhythm;
    sp.flags |= (uint8_t)(d->passthrough_bits & live.flags);
    *trigger_mode = on ? PAT_RAW_TRIGGER_ON : PAT_RAW_TRIGGER_OFF;
    if (sp.flags == 0u && count == 0u)
        return 0u;
    return pat_rawEncode(out, sp.flags, &sp, autos, count);
}

void gen_commitEnd(uint8_t track, uint8_t scene, uint8_t ok)
{
    if (track >= NUM_TRACKS)
        return;
    if (ok)
        scene_setGenType(scene, track, GEN_TYPE_OFF);   /* G42 */
    gen_freezeMask &= (uint8_t)~(1u << track);
    gen_requestMask |= (uint8_t)(1u << track);
}
```

Add `#include "copyClearService.h"` and `#include "copyClearSession.h"` (for
`CC_KIND_TRACK`) to `GeneratorEngine.c`. `gen_applySpecial()` is the static from G-2.

`GeneratorEngine.h` gains:

```c
uint8_t gen_commitStillValid(uint8_t track, uint8_t scene);
uint8_t gen_commitBuildStep(uint8_t track, uint8_t step, uint8_t scene,
                            uint8_t out[PAT_RAW_BLOCK_MAX],
                            uint8_t *trigger_mode);
void gen_commitEnd(uint8_t track, uint8_t scene, uint8_t ok);
```

### C-4 — `GeneratorEngine.c` `gen_rebuildTrack()` — **No change** (verified)

The freeze test is already in G-2 (`if ((gen_freezeMask & bit) != 0u) return;`).

### C-5 — `CC_KIND_TRACK` — **No change** (verified)

`CC_KIND_TRACK` is defined in `copyClearSession.h:59`. `copyClearService.h:24` includes
that header, so `GeneratorEngine.c` needs only `#include "copyClearService.h"` (drop the
separate `copyClearSession.h` include named in C-3).

### C-6 — host test `gen_commit` — **New file** `tools/dsp_test/modules/gen_commit.c` and a Makefile rule

**Harness** (each selector verified extractable on the first run's tree). It reuses
`gen_extract` and the A-10 pieces (engine + arp from their `--body` text), and adds:

```make
gen_commit: gen_extract
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/PatternData.c \
	  --func pat_blockChunks --func pat_rawBlockBytes \
	  --func pat_rawEncode --func pat_rawDecode --out $(GEN)/gc_raw.c
	$(EX) --src $(ROOT)/Core/Menu/CopyClear/copyClearService.h \
	  --typedef cc_job_t --typedef cc_run_t --out $(GEN)/gc_cc.h
	$(EX) --src $(ROOT)/Core/Menu/CopyClear/copyClearService.c \
	  --func ccSvc_runGeneratorCommit --out $(GEN)/gc_exec.c
	$(HOSTCC) $(HOSTFLAGS) -I. -I$(GEN) modules/gen_commit.c -o build/gen_commit -lm
	./build/gen_commit
	mkdir -p build/break_commit
	sed 's/                if (run->aux < new_c) {/                if (0) {/' \
	  $(GEN)/gc_exec.c > build/break_commit/gc_exec.c
	@grep -q '                if (0) {' build/break_commit/gc_exec.c || \
	  { echo "gen_commit_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_commit $(HOSTFLAGS) -I. -I$(GEN) modules/gen_commit.c \
	  -o build/gen_commit_break -lm
	@if ./build/gen_commit_break >/dev/null 2>&1; then \
	  echo "gen_commit_break: FAILED (a partial rewrite was not caught)"; \
	  exit 1; else echo "gen_commit_break: caught (GC-6 fails as expected)"; fi
```

All four codec functions are in `PatternData.c` (`pat_blockChunks()` is static at
`:369`); the extraction above was verified. Add the macros `pat_rawEncode()` reads
(`PAT_SPECIAL_*_BIT`, `PAT_SPECIAL_FLAGS_MASK`, `PAT_BLOCK_AUTO_COUNT_MASK`,
`PAT_RAW_BLOCK_MAX`) to `gen_extract`'s `PatternData.h` list.

**Stand-ins:**
- `ccSvc_runState`, the `cc_run_t` the executor uses, owned by the test;
- a host Pattern pool for track 0 of Scene 0: one block per step, a free-chunk count
  `host_free`, and `pat_rawReadBlock()` / `pat_rawPlace()` / `ccSvc_rewriteShrink()` /
  `pat_rawFreeChunks()` over it. Placing a block subtracts its chunks and fails when
  `host_free` is short;
- `ccSvc_claimAndEvacuate()` returns `CC_RUN_DONE`;
- `ccSvc_release()`, `ccSvc_traceDropReason()`, `ccTrace_anomaly()` and
  `ccSvc_patternChangedUi()` record calls;
- `patSvc_exclusiveCompactStep()` returns 0;
- `ccSvc_swapReturnPending()` returns `CC_RUN_DONE`.

The test drives a job by calling `ccSvc_runGeneratorCommit()` until it returns
`CC_RUN_DONE` or `CC_RUN_DROP`, with `run->sub` set to 0 first.

**Set-up:**
- track 0 `arp`, `ato` per law, `in1 = 0` and `in2 = 4`, `stp` 4;
- Pattern inputs at steps 0 and 8, with a roll of 3 and a timing of 20 on step 0, and
  automation entries on steps 0 and 5;
- built and ready.

**Laws:**
- **GC-1 (equal to what played):** before the commit, record
  `gen_readStep(0, s, 0, &sp)` and its trigger for every s. After the job is `DONE`,
  the Pattern block of each step decodes (`pat_rawDecode()`) to the same trigger mode
  and the same note, velocity, fill and condition (absent = the default).
- **GC-2:** with `ato` on, every step's automation entries are as before.
- **GC-3:** with `ato` off, no step has an automation entry.
- **GC-4:** no committed block carries the roll, timing or rhythm flag (the arp passes
  none, G43), including step 0, which had both.
- **GC-5:** after `DONE`, `host_type[0][0] & GEN_TYPE_MASK == GEN_TYPE_OFF`. The `ato`
  bit and the lanes are unchanged, and `gen_freezeMask` is 0.
- **GC-6 (all or nothing):** with `host_free` one chunk short of the rewrite's growth,
  the job returns `DROP`, every Pattern block is byte-identical to before, the type is
  still `arp`, and `gen_freezeMask` is 0.
- **GC-7:** `gen_requestCommit(0, 0)` returns 0 and enqueues nothing:
  - when `scene_getActiveIndex()` is 1 while the played Scene is 0;
  - when the track passes through;
  - when its live bit is set.

  With all preconditions met, it returns 1 and freezes bit 0.

---

## 11. Gates and host tests

### 11.1 Host tests (written in their own step; each a gate under §0.7 R1)

Every rule below goes in `tools/dsp_test/Makefile` and its `all:` list, except
`notemode_test`, which is `tools/midi_test` (run with
`make -C tools/midi_test notemode_test && tools/midi_test/notemode_test`). Each test
compiles firmware text, and each has a break proof that must be caught (R2).

| Test | Entry | Step | Laws | Break proof (fails) |
|---|---|---|---|---|
| `seq_scenemask` | F-7 | 1 | SM-1..SM-4 | 32-bit shift (SM-1) |
| `scene_targets` | T-13 | 2 | ST-1..ST-4 | a swapped lane row (ST-1) |
| `autosave_scene` | S-20 | 3 | AS-1..AS-3 | the getter reads the next lane (AS-2) |
| `gen_engine` part 1 | G-13 | 4 | GE-1, GE-4, GE-5, GE-8 | split field loses its second part (GE-4) |
| `seq_routing` | R-11 | 5 | RO-1..RO-5 | pass-through ignored (RO-3) |
| `seq_rolltypes` | K-6 | 7 | RT-1..RT-4 | the old `roll > 0` rate test (RT-1) |
| `gen_engine` part 2 | A-10 | 8 | GE-2, GE-3, GE-6, GE-7, GA-1..GA-7 | GE-4 as above; the active-only dirty loop (GE-7) |
| `notemode_test` | A-11 | 8 | NM-ARP1..NM-ARP5 | the existing hold break stays caught |
| `colloid` | L-14 | 9 | CL-LEG1..CL-LEG4 | stage writes forced (CL-LEG1) |
| `seq_rolltypes` | L-14 | 9 | RT-LEG, RT-SUS, RT-HOLD, RT-1 revised | legato branch removed (RT-LEG) |
| `notemode_test` | L-14 | 9 | NM-LEG1..NM-LEG5, NM-ARP3 `silent` | — (the laws themselves fail on the first run's L-10) |
| `liverec_echo` | L-15 | 9 | LE-1, LE-2 | the silent test removed (LE-2) |
| `gen_commit` | C-6 | 10 | GC-1..GC-7 | the CHECK pool refusal removed (GC-6) |

All extractor selectors, `--body` extractions and sed patterns were run against the
first run's tree, which holds the same functions. The exceptions are the four helpers
this revision introduces (`seq_markSceneAutomationBit`, `seq_firePlainStep`,
`seq_fireStepTrigger`, `seq_sustainHold`), which do not exist until their entries are
applied.

Step 6 (the menu) has no host test: `menu.c` does not build on the host. Its gate is the
build, the §11.2 gates, and the Generator-page items of §11.3, which you check on the
device before step 7.

### 11.2 ELF gates (after every step; B-1 baselines)

| Gate | Expectation |
|---|---|
| `elf_p4_check P4BASE=baselines/s106p1/p4base` | Every oscillator and mixer hot loop exact at every step (the first run: 37 equal, 0 shrank, 0 grew) |
| `elf_s099_check S099BASE=baselines/s106p1/engines` | Engine loops exact (the first run: 16 of 16). Step 9 changes `Colloid_triggerVoice` (now a wrapper), which is not in the S099 list; `Colloid_calcVoiceAsync` must stay exact |
| `elf_symdump.py --compare` (`isr.txt`) | `TIM3_IRQHandler`: changes at steps 1, 5, 7 and 9 only. `audio_check_and_render`: step 9 only (the legato strip). `voiceControl_processPending` has no symbol of its own at B-1 (inlined); if it appears, report it. **`mixer_calcNextSampleBlock`: exact through step 8; it changes at step 9 by the sustain-hold consumption, ≈ +25 instructions in the first run (SD12). Any other change, or a change at another step, stops the work.** |
| `link_budget.py` | ITCM unchanged (no ITCM code). SRAM1 within §0.3 (R4). Flash: record each step's delta (R5); stop above a cumulative +14,000 B |
| `nm` symbol check | After step 10: `ccCopy_runJob` and `ccClear_runJob` remain separate symbols (C-2, R6) |

### 11.3 Device checks (for you, after step 10)

- SHIFT+MODE STEP opens the page and MODE3 blinks.
- `gen` click-in shows `Generatr Type` / `Arpegtr arp`; click-out commits and the cells
  appear; `off` shows `gen` only.
- With all intervals `off` the track plays its Pattern. `in1` = `0` (root) plays the arp
  of every active step.
- A Scene switch plays the arp from the first step, with none silent.
- Holding SEQ steps and turning `in1`: the automation underlines, and the arp follows on
  playback.
- With `ato` off, the track's own automation (voice parameters) stops; a lane automated
  from another track still applies.
- A MIDI chord on the track plays one note per step; release returns to the Pattern arp.
- On a Colloid track, `leg` and `sus` steps sound as specified, and legato playing
  records `leg`.
- `cmt` → `ok` rewrites the track and sets the generator off; playback is identical.
- **Scene Load (F-B1):** with track 1 `off` in Scene 2 and Scene 2 playing, Scene-Load
  a Scene whose track 1 is `arp` with intervals set into Scene 2. Track 1 arps within a
  bar, with no Scene switch.
- **Recording on an arp track (F-B2):** in OVERDUB, hold a chord on an arp track. The
  first arp note plays at the next step (no gap), and the Pattern gains the input hits.
- **Track 7 arp (F-B3):** an arp on track 7 held from MIDI, then its type set to `off`
  while held. The live arp stops at once and track 7 plays its Pattern.
- **Legato record (F-B4):** on a Colloid track, hold C and tap E (press and release)
  within one step: no `leg` is recorded. Hold C, press E, then release C within the
  step: `leg` is recorded on E's step.
- **Held edit (F-B5):** automate `in1` differently on two steps, hold both and turn `oct`.
  Each step keeps its own `in1`.
- **Commit refusal (SD15):** press `cmt`, then switch Scene before the job runs (or
  press it with a pass-through track). The cell shows `--`.

---

## 12. Statements made out of date (for you to act on)

The plan's §11 list stands. In addition:
- `MIDI_SPEC.md`:
  - Learn rows `scn,<lane>,<type>:<field>` (schedule SD6);
  - `MNM_ARP` records input hits (SD4);
  - the STEP `shu` cell has no MIDI address (SD3).
- `MENU_UI_SPEC.md`:
  - the Generator page's SELECT 1/2 layout (SD1);
  - SHIFT+SELECT selects the viewed bar in mode 6;
  - SEQ press in mode 6 never toggles a step.
- `PATTERN_DYNAMIC_STACK.md` §6.1:
  - the step read is `seq_stepRead()`;
  - `ato` gates `seq_queueStepAutomations()`;
  - the roll value classes (`SEQ_ROLL_IS_RATE()`).
- `COLLOID_MODULE_REFERENCE.md`:
  - `Colloid_triggerVoiceLegato()`;
  - the sustain hold (`instrumentManager_gateHold[]`, +64 samples, SD8).
- `STORAGE_SRAM_MANIFEST.md`: the §0.3 rows, including the new and enlarged objects
  (the stage cache at 2,136 B, SD13; `midiNoteMode_legNote[7]`).
- `PERFORMANCE_RECORD_SPEC.md` §8.6 (echo marks): a silent hit (`liveRec_trigger_t.silent`,
  every `MNM_ARP` key) places no echo mark and cancels no pending trigger (SD14).
- `PATTERN_DYNAMIC_STACK.md` §6.1: the trigger branch is `seq_fireStepTrigger()` /
  `seq_firePlainStep()`, and the sustain hold is `seq_sustainHold()`.
- `FILESYSTEM_SPEC.md`: `FS_STAGE_CACHE_BYTES` 2,136 (SD13).
- `MEMORY.md` §Sequencer/Timing: the F1 fix (the Scene restore bitmap is 64-bit).


---

## 13. Implementation notes (re-run, 2026-11-29)

These notes are kept here at the user's instruction for this session (it replaces §0.7 R7's
`S106_P1_NOTES.md`). The schedule above is not edited; only this section grows.

**Before step 0.** The first run's untracked leftovers (`GeneratorEngine.c/.h`,
`GeneratorArp.c/.h`, `menuGenerator.c/.h`, `tools/dsp_test/modules/seq_rolltypes.c`, the old
`tools/dsp_test/baselines/s106p1/` and the `seq_rolltypes` build outputs) were moved out of
the tree (to the session scratchpad, not deleted). Tracked source was clean at `adfdb720`.

### Step 0 — B-1 baseline

- `make all && make img`: flash 710,780 / 753,664 B (headroom 42,884), ITCM 15,424 B,
  `.bss` 289,052, `.data` 460. All four match the schedule's expected base.
- Recorded into `tools/dsp_test/baselines/s106p1/`: `link_budget.txt`, `sections.txt`,
  `symbols.txt`, `p4base/` (49 loops, mixer), `engines/` (16 loops in 18 symbols), `isr.txt`
  (3 symbols: `voiceControl_processPending` has no symbol of its own, as expected),
  `host_suite.txt`.
- Host suite: exactly 15 failures: `voice_control` 14 (laws 1, 4, 7, 8) and `alkaline`
  AL-OD0 (golden file missing). `make` exits 2 on `alkaline` only.

### Step 1 — F-1 .. F-7 (64-bit Scene automation mask)

- F-1 .. F-6 applied as written in `sequencer.c` (declaration + comment, both 64-bit loops,
  `seq_clearSceneAutomationDirtyFor()` drop, `seq_clearSceneAutomationBit()` guard 64,
  `seq_markSceneAutomationBit()` added directly after it, the drain's set replaced by the
  call). No forward declaration was needed.
- F-7: `tools/dsp_test/modules/seq_scenemask.c` and its rule (added to `all:` and `.PHONY`).
  SM-1..SM-4 pass. Break (32-bit shift) caught: SM-1, SM-2 and SM-4 fail.
- Gates: host suite 15 failures (the B-1 set); every existing break still caught.
  `elf_p4_check`: osc 84/84 exact, mixer 37 hot loops equal, 0 shrank, 0 grew.
  `elf_s099_check`: 16/16 exact. `elf_symdump --compare`: `TIM3_IRQHandler` exact,
  `mixer_calcNextSampleBlock` exact, **`audio_check_and_render.part.0` CHANGED**
  (1,479 → 1,525 lines, 4,304 → 4,436 B).
- **Deviation D1 (gate expectation, reported):** §11.2 expects `audio_check_and_render` to
  change at step 9 only, and `TIM3_IRQHandler` at step 1. Measured: the opposite. The Scene
  automation drain (`voiceControl_processPending()` → `seq_drainPendingAutomationTo()` →
  `seq_applySceneAutomation()`) is fully inlined into `audio_check_and_render` (none of
  these has a symbol at B-1), so F-6's 64-bit set lands there. The normalised diff shows
  the 64-bit variable-shift idiom (`sub #32`/`rsb #32`, `lsl`/`lsr` pairs, two `orrs`,
  the `it cs` of the `>= 64` guard) plus spills and literal loads from the extra register
  pressure. Step 1 changes nothing else, so the whole change is F-6's. Foreground control
  code, once per drained automation entry; no render loop moved (all loop gates exact).
  Work continued with this recorded; it is in the exit report.
- Flash 711,060 B (+280 from B-1). ITCM 15,424 (0). `.bss` 289,060 (+8: the symbol grows
  +4, the 8-byte alignment of `uint64_t` adds 4 of padding). `.data` 460 (0).

### Step 2 — T-1 .. T-13 (Scene targets: shuffle out, 28 lanes in)

- T-1 .. T-5, T-7, T-9 (a)–(e), T-12 applied as written. T-6 (shuffle out of the timing
  case), T-8 (the switch labels), T-10 (the `targetOnChannel` label and the LENGTH/SCALE
  reader) and T-11 (shuffle out of `liveRec_targetValue7()`) applied in part.
- **Deviation D2 (ordering, so each step builds):** four T-entry lines call functions that
  only exist later. They are applied with their callee instead:
  - T-6's `case SCENE_MOD_TARGET_KIND_GEN_LANE:` (`gen_setStepOverride()`) and the
    `#include "GeneratorEngine.h"` → step 4 (G-1);
  - T-8's `gen_clearAllStepOverrides()` call and comment → step 4;
  - T-10's `midiControl_targetValue7()` GEN_LANE case and T-11's `liveRec_targetValue7()`
    GEN_LANE case (`scene_getGenLane()`) → step 3 (S-2/S-3).
  Until then a GEN_LANE automation entry falls to `default: return 0u` in the drain (no
  effect), which is the intended `off` behaviour anyway.
- T-13: `tools/dsp_test/modules/scene_targets.c` and its rule (in `all:` and `.PHONY`).
  ST-1..ST-4 pass. Break (row 36 lane 1 → 2) caught: ST-1 fails (genLaneId(0,1),
  genLaneId(0,2), row 36 param).
- **Note D3 (warnings):** T-2 appends `param` and relies on zero-fill for the 35 existing
  positional rows. That is correct C, but `-Wmissing-field-initializers` now warns once per
  existing row (35 new warnings in `SceneModTargets.c`). Not changed (R3: the rows are not
  listed); a `0u` per row, or a pragma around the table, would silence it if wanted.
- Gates: host 15 failures (B-1 set); SM and ST breaks caught. Loops: osc 84/84, mixer 37
  equal / 0 / 0, engines 16/16. Bodies vs B-1: TIM3 exact, mixer exact,
  `audio_check_and_render` changed (D1; this step it shrank 36 B with the shuffle case gone).
- Flash 711,996 B (+936 from step 1; +1,216 from B-1). Of it `scene_mod_targets` +756
  (42 × 24 B → 63 × 28 B: `param` pads the row to 28). ITCM 15,424 (0). `.bss` 289,060
  (0). `.data` 460 (0).

**Correction to step 2 (found in step 3).** My step-2 edit of the host Makefile put
`scene_targets` into `.PHONY` twice and not into `all:`, so step 2's suite run did not
include it (it had been run on its own: ST-1..ST-4 pass, break caught). Fixed in step 3;
the step-3 suite run below includes `seq_scenemask`, `scene_targets` and
`autosave_scene`.

### Step 3 — S-1 .. S-20 (Scene settings, AutoSave v4, sceneset, identity, copy)

- **Deviation D4 (ordering):** S-3, S-12, S-15 and S-20 need `GEN_TYPE_MASK`,
  `GEN_ATO_BIT`, `GEN_TYPE_COUNT` and `GEN_TYPE_OFF`, which G-1 defines. **G-1
  (`GeneratorEngine.h`) is therefore written in this step**, verbatim from the schedule
  (declarations and constants only; nothing links against it yet). The five
  `gen_sceneSettingChanged(scene_index, track);` lines of S-3's setters call G-2 and are
  added in step 4 with it.
- S-1 .. S-19 applied as written. `#include "GeneratorEngine.h"` added to `SceneData.c`,
  `Autosave.c` and `storageTypes.c` (S-3, S-12, S-15). The S-6 and S-7 comment blocks are
  placed directly above their `#define` (the version-3 comment above S-6 stays as history).
  S-19's new first comment lines replace the old first sentence; the rest of the block is
  unchanged.
- The D2 lines whose callee now exists landed here: T-10's `midiControl_targetValue7()`
  and T-11's `liveRec_targetValue7()` GEN_LANE cases (`scene_getGenLane()`).
- Sizes: `sizeof(scene_settings_t)` = 166 (S-16 assert holds); `scene_t` stride
  1,662 → 1,752 (+90, as §0.3 row C). The stage-cache asserts hold at 2,136.
- S-20: `tools/dsp_test/modules/autosave_scene.c` and its rule (in `all:` and `.PHONY`).
  The test needs `<stddef.h>` for `offsetof` (it pre-fills the pre-generator fields with
  a pattern so AS-2's "cells 0..75 unchanged" compares real values). AS-1..AS-3 pass.
  Break (the getter reads the next lane) caught: AS-2 fails from cell 83.
- Gates: host 15 failures (B-1 set); SM, ST and AS breaks caught. Loops: osc 84/84,
  mixer 37 equal / 0 / 0, engines 16/16. Bodies vs B-1: TIM3 exact;
  `audio_check_and_render` changed (D1); **`mixer_calcNextSampleBlock` changed**.
- **Deviation D5 (gate expectation, reported):** the mixer differs from B-1 in exactly two
  instructions, `movw r2, #1662` → `mov.w r2, #1752` (lines 433 and 468): the `scene_t`
  stride of an inlined `scenes[index]` access, grown by S-1. Instruction count unchanged
  (3,462 both); no loop moved. §11.2 expects the mixer exact through step 8; any growth of
  `scene_t` changes this immediate, so the expectation could not hold once S-1 landed.
  Recorded and continued.
- **R4 RAM after step 3** (symbols vs B-1): `scenes` +1,440 (16 × 90), `scene_background`
  +90, `fs_stage_workspace` +88, `seq_scene_automation_dirty` +4 = +1,622, exactly §0.3
  rows C (1,530), FS (+88) and F1 (+4). Sections: `.bss` 290,676 (+1,624 from B-1; +1,616
  from step 2), `.data` 460 (0).
- Flash 713,756 B (+1,760 from step 2; +2,976 cumulative). ITCM 15,424 (0).

### Step 4 — G-1 .. G-13 (GeneratorEngine: store, masks, service, hooks)

- G-1 was written in step 3 (D4). G-2 (`GeneratorEngine.c`) written verbatim from the
  schedule. G-3 .. G-12 applied as written: Makefile source, `gen_init()` after
  `euklid_init()`, `seq_getEffectiveTrackLength()`, `gen_service()` after `ccSvc_tick()`,
  `pat_markSceneDirty()` hook (+ Affiliates line), `gen_tracksSwitched(change)` inside
  `seq_selectActivePattern()`'s PRIMASK section, `gen_buildNow(~keep & 0x7F)` after it in
  `menu_perfSceneChangeExecute()`, the `seq_setTrackPlayedScene()` mark (placed at the very
  end of the function, after `seq_recomputePerTrackActive()`), `gen_buildNow(trackMask)` in
  `seq_assignTracksToScene()`, and the four G-12 marks (`seq_alignActivePatternToScene()`
  0x7F, `seq_clearPerTrackOverrides()` `changed`, `seq_switchToBackgroundScene()` 0x7F
  inside its PRIMASK section, `seq_moveTracksToBackgroundScene()` `track_mask` inside its
  PRIMASK section). `#include "GeneratorEngine.h"` added to `main.c`, `timebase.c`,
  `PatternData.c`, `sequencer.c` and `menu.c`.
- The deferred lines landed: T-6's GEN_LANE case in `seq_applySceneAutomation()`, T-8's
  `gen_clearAllStepOverrides()` in `seq_restoreAllSceneAutomation()` (D2), and the five
  `gen_sceneSettingChanged()` calls in S-3's setters (D4). `SceneData.c`'s setter block now
  equals the schedule's S-3 text exactly (checked by string comparison).
- G-13: `tools/dsp_test/gen_host.h`, `tools/dsp_test/modules/gen_engine.c`, rules
  `gen_extract` / `gen_engine` (`gen_engine` in `all:`; both in `.PHONY`). The seven
  `PAT_SPECIAL_*_BIT` macros were added to the `gen_pd.h` extraction (the schedule says
  to add them as the compile names them; `PAT_RAW_*`, `PAT_BLOCK_AUTO_COUNT_MASK`,
  `CC_JOB_GEN_COMMIT` and `CC_KIND_TRACK` are not referenced by the step-4 text and join
  when their users do). Harness detail: the generated headers carry no include guards,
  so the test includes `gen_pd.h`, `gen_cfg.h`, `gen_cc.h` first and then `gen_host.h`
  (the schedule lists `gen_host.h` first). `scene_getGenType()` (the `GEN_TYPE_COUNT`
  clamp) and `scene_setGenType()` (which calls `gen_sceneSettingChanged()`) are defined in
  the test after the engine header, because they need its constants; they are stand-ins
  only. GE-1, GE-4, GE-5, GE-8 pass. Break (a split field loses its second part) caught:
  GE-4 fails (touched mask 0x02, values ≥ 2 do not read back).
- Gates: host 15 failures (B-1 set); SM, ST, AS, GE breaks caught. Loops: osc 84/84,
  mixer 37 equal / 0 / 0, engines 16/16. Bodies vs B-1: TIM3 exact; mixer differs by D5
  only (re-checked: the same two immediates); `audio_check_and_render` changed (D1 and the
  stride).
- **R4 RAM after step 4** (symbols vs B-1, total +5,405): step-3 rows +1,622, then
  `gen_spec` 3,584, `gen_trig` 112, `gen_builtLane` 28, `gen_stepOverride` 28,
  `gen_builtType` 7, `gen_builtLen` 7, `gen_patSceneDirty` 4, `gen_overrideMask` 4, and
  9 one-byte objects (`gen_activeMask`, `gen_readyMask`, `gen_passMask`,
  `gen_atoOffMask`, `gen_liveMask`, `gen_requestMask`, `gen_freezeMask`, `gen_uiChanged`,
  `gen_checkCursor`). GeneratorEngine.c objects = 3,783 B,
  exactly §0.3 rows S (3,696) + the engine's share of R (85) + A (`gen_freezeMask`,
  `gen_uiChanged`, 2). The other symbol moves are LTO renames (`.lto_priv`), net 0.
  Sections: `.bss` 294,484 (+5,432 from B-1), `.data` 460 (0).
- Flash 716,764 B (+3,008 from step 3; **+5,984 cumulative**). ITCM 15,424 (0).
- **Finding N1 (R6, reported; to be resolved at step 10):** in this step LTO made
  `ccSvc_tick` a standalone 8,852 B symbol and folded `ccCopy_runJob` (4,492) and
  `ccClear_runJob` (3,496) into it, splitting out `ccCopy_runInstrument` (872) and
  `ccCopy_runMorphTrack` (588) — the shape F-F1 describes. No copy/clear dispatch was
  touched. Cause: at B-1 `ccSvc_tick` was inlined into `main` (via the front-panel
  service); this step's inlining into `main` (the G-6 service call and its neighbours)
  pushed `ccSvc_tick` out of line, and once standalone its two single-call executors were
  inlined into it. So F-F1's attribution to C-2's `switch` was at best partial.
  Experiments (each reverted, rebuilt and re-measured to 716,764 B):
  - `noinline` on `gen_service()`: no effect (still merged, 716,660 B);
  - `noinline` on the definitions of `ccCopy_runJob()` and `ccClear_runJob()`: both
    separate again, `ccSvc_tick` 1,552 B, flash **715,972 B (−792 B)**.
  Not applied (R3: not a listed change). R6's check is after step 10; C-2 touches this
  dispatch and already makes the commit executor `noinline`, so the decision is taken
  there.
- Process note: one experiment's revert build silently did not recompile, because the
  restored sources and their objects carried the same one-second timestamp. Every
  measurement above was re-taken after `touch` + rebuild.

### Step 5 — R-1 .. R-11 (routed step read, the `ato` gate)

- R-1 .. R-10 applied as written. R-7 keeps the existing "Live erase (full)" comment
  block in place of the schedule's placeholder line. R-10: the `{` opened before
  `seq_rampConditionPredict()` closes before `ctx->endQ4`; the shuffle/timing block is
  re-indented one level inside it (text unchanged); the unused `scene` local is removed.
  R-8's prototype sits after `seq_queueStepAutomations()`'s. Firmware builds with no new
  warnings.
- R-11: `tools/dsp_test/modules/seq_routing.c` and its rule (in `all:` and `.PHONY`).
  RO-1..RO-5 pass. Break (pass-through test dropped) caught: RO-3 fails.
- Gates: host suite this run **16** failures: the B-1 15 plus `colloid` CO-PWG
  ("full-slew width clicks"). **CO-PWG is a pre-existing intermittent failure, not a
  regression:** the test is seeded deterministically but its result varies run to run
  (an uninitialised read somewhere in the Colloid test or code); no `Core/DSP` file is
  changed by this session. Measured: 1 of 10 runs fail on this tree, **2 of 10 on a
  clean worktree of `adfdb720`**. B-1's single run happened to pass. Every break caught.
  Loops: osc 84/84, mixer 37 equal / 0 / 0, engines 16/16. Bodies vs B-1:
  `TIM3_IRQHandler` **exact** (670 lines both: the step event is in
  `seq_processSchedulerTick()`, which TIM3 calls, not inlined into it — §11.2's "changes at
  step 5" does not occur, benign); mixer differs by D5 only (2 lines);
  `audio_check_and_render` D1.
- Symbols: `seq_stepRead.isra.0` 384 B became its own function;
  `seq_processSchedulerTick.part.0` −432 B; `seq_queueStepAutomations` +16. No RAM change.
- Flash 716,732 B (−32 from step 4; +5,952 cumulative). ITCM 15,424 (0). `.bss` 294,484
  (0). `.data` 460 (0).

### Step 6 — M-1 .. M-30 (the Generator page) — applied; **work stopped at its gates**

- M-1 .. M-30 applied as written: mode 0x06 (`SELECT_MODE_GEN`), the S097 early return
  removed, the mode case, SHIFT+SELECT (bar) and SELECT (halves), SEQ press/release, the
  hold threshold, SHIFT press/release (Morph view), MODE3 blink and the chase,
  `GENERATOR_PAGE` replacing `SOM_PAGE` (the only code use), the hook prototypes,
  `menuGenerator.h/.c` (verbatim), the two commit stubs in `GeneratorEngine.c/.h`,
  `MENU_CELL_GENERATOR` and `cell.gen`, the resolver branch, the five dispatchers, the edit
  view / names / markers in `menu_repaintGeneric()`, the cross-sub-page step, the four
  encoder intercepts, the click, the pot intercepts, `menu_switchPage()` (overlay boundary,
  leave, the new case, LEDs), `menu_setActiveVoice()`, the seven-track presence search,
  the page service and the held-state LED branch, the `gn_*` family (prototypes beside
  `sa_*`, definitions after `menu_enterStepTrackAutomationOverlay()`), `menu_learnName()`,
  the MidiLearn field byte / selection / capture / match / apply / file I/O, the
  `menuPages.h` comment, and `menuGenerator.c` in SRCS and COLD_LAST.
- Placement details: M-14's commit branch sits directly before the Effect branch; M-17's
  overlay intercept sits after the STEP overlay block (before the Learn comment), its Learn
  test first inside the Learn branch; the M-27 tag line is added in both capture functions
  (in `midiLearn_capturePressure()` it is unreachable, because that function refuses
  Scene rows before it). In M-28's parser the schedule's line `return 0u;   /* T-12: never
  a raw lane */` cites a schedule ID, which §0.1 forbids in comments; it is written
  `/* S106 P1 (plan FQ11): never a raw lane */`.
- Firmware builds with no new warnings. No host test for this step (§11.1). The §11.3
  Generator-page device items are yours, before step 7.
- Gates: host 15 failures (B-1 set; CO-PWG passed this run); all 14 breaks caught. Loops:
  osc 84/84, **mixer 37 hot loops equal / 0 / 0**, engines 16/16. Bodies vs B-1:
  - **`mixer_calcNextSampleBlock` CHANGED beyond D5:** 3,463 → 3,488 lines (+25
    instructions; vs step 5 519 normalised lines differ). Its call set is unchanged except
    that `mixer_addVoice*ToOutput*` and `mixer_probeBegin/End` are now `.lto_priv` copies:
    **the LTO partition boundaries moved**. That is the S097 hazard `COLD_LAST` exists
    for. Step 6 grew sources still linked before the DSP objects (`buttonHandler.c`,
    `ledHandler.c`, `MidiLearn.c`, `menuPages.h` users), not DSP or slot code. The +25 is
    the same size the first run measured at step 9 and blamed on L-8 (SD12); SD12's
    attribution is therefore doubtful too.
  - `TIM3_IRQHandler` CHANGED (670 → 658 lines, −12; literal-pool and branch offsets).
    §11.2 expects TIM3 changes at steps 1, 5, 7, 9 only.
  - `audio_check_and_render` D1.
- RAM: `menuGenerator.c` 6 B (row M, as approved), `midiLearn_targetField` 1 B (`.data`,
  initialised 0xFF; row M +1), the rest LTO renames. `.bss` 294,480 (−4 from step 5:
  section alignment), `.data` 464 (+4: the 1 B plus padding).
- Flash **726,664 B (+9,932 from step 5; +15,884 cumulative from B-1)**. ITCM 15,424 (0).

### STOP (§0.7 R5 and §11.2) — reported, waiting for your decision

Two binding stop conditions hold after step 6:
1. **R5:** cumulative flash +15,884 B passes the +14,000 B line.
2. **§11.2:** the mixer body changed at a step other than 9, beyond the forced `scene_t`
   stride (D5).

The per-symbol report (base vs step 6, LTO suffixes folded) is
`tools/dsp_test/baselines/s106p1/r5_step6_symbols.txt`; net +15,501 B over 278 symbols.
The largest moves are LTO reshaping, not new code:
- `ccSvc_tick` +8,852 / `ccCopy_runJob` −4,488 / `ccClear_runJob` −3,496 /
  `ccCopy_runInstrument` +872 / `ccCopy_runMorphTrack` +588 (finding N1, step 4): net
  +2,328 B for a merge no entry asked for. The step-4 experiment shows `noinline` on the
  two executors removes it (−792 B at step 4, and both symbols back);
- `menu_repaintStepAutomation` 0 → 3,024 with `sa_applyTrackMarkers` −784 (an inlining
  move, also seen in the first run);
- `menu_parseEncoder` +1,368, `menu_switchPage` +348, `menu_parseKnobDelta` +336.
New code proper: `menuGenerator.c` (≈ 3.4 KB: `mg_commitField` 852, `cellValue` 532,
`formatValue3` 508, …), the `gn_*` family (≈ 1.3 KB), GeneratorEngine (≈ 1.6 KB), the
Scene target table +756.

Options for you to choose from (none applied):
- **A.** `noinline` on `ccCopy_runJob()` / `ccClear_runJob()` (N1; also restores R6),
  and re-measure;
- **B.** move the step-6 UI sources that are still linked before the DSP objects
  (`buttonHandler.c`, `ledHandler.c`, `MidiLearn.c`) into `COLD_LAST`, which should put
  the mixer's partition back (S097 P2's rule: "Keep new cold UI/storage sources in this
  list"); re-measure the mixer and TIM3 bodies;
- **C.** raise the R5 line (the first run reached +22,332 B for all ten steps; this run is
  at +15,884 B after six, before the arp, the Colloid work and the commit job).

---

## 14. Assessment of the re-run (2026-11-29)

**Scope:** the working tree on 2026-11-29, checked against this schedule (revision 2), the
plan (revision 5) and every item of `S106_P1x_FAILED_IMPLEMENTATION.md`. All figures below
were re-measured in this assessment unless marked "implementer's". The base for the
per-file measurement was a clean scratch worktree of `1d2e42ca` (removed afterwards).

**Verdict:** steps 0–6 are implemented as scheduled and every step-1–6 gate the tests
cover passes. Steps 7–10 are **not implemented**: the implementer stopped after step 6,
correctly, on two binding stop conditions (R5 flash and the §11.2 mixer body), and
reported them with measurements. Nothing in steps 1–6 needs to be redone. Before step 7
you have five decisions to make (§14.5). Three of the problems found are defects in this
schedule's revision 2, not in the implementation (§14.4).

### 14.1 Status by step

| Step | Entries | State | Gate result (re-measured) |
|---|---|---|---|
| 0 | B-1 | done | the baselines are in `tools/dsp_test/baselines/s106p1/`, and the base figures match the expected 710,780 / 15,424 / 289,052 / 460 (implementer's) |
| 1 | F-1..F-7 | done | `seq_scenemask` SM-1..4 pass; break caught |
| 2 | T-1..T-13 | done | `scene_targets` ST-1..4 pass; break caught |
| 3 | S-1..S-20 | done | `autosave_scene` AS-1..3 pass; break caught; `FS_STAGE_CACHE_BYTES` 2136 with its comment (S-19) |
| 4 | G-1..G-13 | done | `gen_engine` GE-1, GE-4, GE-5, GE-8 pass; break caught |
| 5 | R-1..R-11 | done | `seq_routing` RO-1..5 pass; break caught |
| 6 | M-1..M-30 | done, **stopped at its gates** | no host test (as scheduled); device checks not possible yet (§14.4 S1) |
| 7–10 | K, A, L, C | **not started** | — |

**Measured on this tree:**
- **Build:** `make all` exits 0. Flash 726,664 / 753,664 B (headroom 27,000), ITCM 15,424,
  `.bss` 294,480, `.data` 464. All four equal the implementer's step-6 figures.
- **Host suite:** the 15 B-1 failures and no others (`voice_control` 14, `alkaline`
  AL-OD0). 120 break proofs caught, none failed.
- **Loop gates:** `elf_p4_check` 84/84 oscillator loops exact, mixer 37 hot loops
  equal / 0 shrank / 0 grew. `elf_s099_check` 16/16 exact.
- **Body comparison:** `TIM3_IRQHandler` 669 → 657, `audio_check_and_render` 1,478 →
  1,545, `mixer_calcNextSampleBlock` 3,462 → 3,487.

### 14.2 What was checked, and how

- **New files are verbatim.** Each new file was compared mechanically with its schedule
  code block:
  - `GeneratorEngine.h` vs G-1 and `GeneratorEngine.c` vs G-2: the only differences are
    the two step-6 commit stubs and their prototypes, which M-14/M-11 require until C-3;
  - `menuGenerator.h` vs M-10 and `menuGenerator.c` vs M-11: identical.
- **Revision-2 corrections due by step 6 are present:**
  - G-2's dirty loop requests every track on a dirty Scene (F-B1);
  - `gen_refreshMasks()` clears `gen_liveMask` (F-M2);
  - `menuGenerator_heldValue()`/`heldPut()` and the per-step `gn_writeAutomationFromKnob()`
    (F-B5);
  - the commit-state refusal (F-M3, SD15);
  - S-19 at 2,136 (F-R1).
- **Shuffle and lane users:** no `TRACK_SHUFFLE` row user remains. The `GEN_LANE` users
  are the same eleven sites as the first run's verified set.
- **Tests are real (R2).** Each of the five tests includes only extracted firmware text
  (`--func`, `--object`, `--typedef`, `--macro`, `--body`) plus dependency stand-ins: the
  test's `scene_t` wrapper and `gen_host.h`. The one hand-declared type is the one-line
  `scene_mod_target_id_t`, which the schedule allows. All five break proofs sed a file
  under `build/gen`, never a test file. All five tests are in `all:`.
- **Notes (R8):** the implementer's §13 states every gate line with its numbers, names
  each deviation, and reports the stop with options instead of continuing. This is the
  behaviour §0.7 asked for.

### 14.3 Against the first run's failures

| Item | Re-run |
|---|---|
| F-B1 Scene Load not seen | fixed (G-2). GE-7 covers it, but GE-7 is a step-8 law (A-10), so it is **not yet tested** |
| F-B2 echo marks | step 9 (L-15), not reached |
| F-B3 slot-5 latch | step 8 (A-8), not reached |
| F-B4 `leg` on a tap | step 9 (L-10), not reached |
| F-B5 held edit | fixed (M-24); device check pending |
| F-M1 live arp behind ready | step 8 (A-4), not reached; G-2's combined test is in place as scheduled |
| F-M2 live mask | fixed |
| F-M3 commit refusal | fixed (M-11); reachable only after C-3 |
| F-M4 `nln` | step 8, not reached |
| F-R1 RAM | `fs_stage_workspace` +88 (not 128), reported. §14.6 has the RAM to date |
| F-F1 flash | **the stop**: see §14.4 S2/S3, which also correct F-F1's cause |
| F-G1 mixer | **the stop**: see §14.4 S2, which corrects SD12 |
| F-T1 tests missing | the tests for steps 1–5 exist and run (G-13 part 1 included) |
| F-T2 test copied its subject | not repeated: all five tests compile firmware text |
| F-P1 notes and records | per-step records complete (§13). The location deviates; see §14.5 D4 |

### 14.4 Findings

**S1 — Schedule defect (revision 2): the step-6 device checks cannot be done before step
8, and type 1 silences a track meanwhile.**
- At steps 4–7 the registry's arp slot is `0` (G-2), but `GEN_TYPE_COUNT` is already 2
  (G-1), and the `gen` browse offers both types (`menuGenerator.c:418`).
- Choosing type 1 shows `Off` (the fallback descriptor) and commits it. The track then
  becomes active, but `gen_rebuildTrack()` returns at `!d->build`, so ready is never set.
  The track is routed and not ready, so it **plays nothing** until `gen` is set back to
  `off`.
- §11.1 tells you to run the Generator-page checks "before step 7"; they cannot work
  before step 8.
- **Recommendation:** move those device checks to after step 8 (a schedule edit only, no
  code), and do not select type 1 on the device before then. There is no persistent harm:
  the type is a Scene setting and `off` restores the track.

**S2 — The mixer change is code layout, and SD12's attribution was wrong.**
- `mixer_calcNextSampleBlock` is +25 instructions against B-1 (3,462 → 3,487), on top of
  D5's forced `scene_t` stride immediate (the implementer's D5, confirmed).
- Re-measured breakdown:
  - the call set is identical (same callees, same counts);
  - the instruction-mix delta is `.word` +10 (literal-pool entries), `nop`/`nop.w` +4
    (alignment), and `ldr` +23 against `ldr.w` −13 (about ten more PC-relative literal
    loads), with small `mov`/`str`/`add` changes;
  - every hot loop is exact (`elf_hotloops` 37/37 equal).
- So the compiler now addresses about ten objects through literal-pool loads instead of
  a shared base register. That is what happens when LTO partitions move, as the
  implementer concluded. The cost is on the per-block control path: Est. ≤ 10 loads per
  block, under 0.5 instruction per sample (basis: ten literal loads per 32-sample block,
  outside every loop).
- **It is not L-8.** The same +25 appears here with no step-9 code. SD12 and the failed
  record's F-G1 attributed the first run's identical +25 to the sustain-hold consumption.
  That attribution, made in this session, was wrong, and both entries should read
  "layout change from step 6".
- Under `MEMORY.md`'s S093 rule (per-block work counts), even this small increase is a
  cost to accept or remove (§14.5 D1).

**S3 — N1 is confirmed, and it corrects F-F1.**
- `copyClearService.c` differs from base by S-18's 27 lines only; the ternary dispatch is
  untouched (`:1711`).
- Yet `nm` shows `ccSvc_tick` as an 8,852 B symbol, with no `ccCopy_runJob` or
  `ccClear_runJob` symbol, and `ccCopy_runInstrument` (872) and `ccCopy_runMorphTrack`
  (588) split out.
- The merge therefore happens without C-2's `switch`. F-F1's statement that the `switch`
  caused it is wrong; the cause is LTO's inlining decision once `ccSvc_tick` became
  standalone (the implementer traced this to step 4).
- The implementer measured that `noinline` on the two runners restores them and saves
  792 B at step 4. I did not re-run that experiment.

**S4 — Flash per source file (new measurement).**

| File (no LTO, `.text` + `.rodata`, `-O2` both sides) | Δ bytes |
|---|---:|
| `menuGenerator.c` (new) | +3,671 |
| `menu.c` | +2,649 |
| `GeneratorEngine.c` (new) | +2,609 |
| `SceneData.c` (setters, commit carry) | +1,112 |
| `SceneModTargets.c` (28 rows + names + lookup) | +1,080 |
| `MidiLearn.c` (field Learn) | +584 |
| `sequencer.c` | +344 |
| `Autosave.c` | +252 |
| `storageTypes.c` (4 parser keys) | +204 |
| `copyClearService.c` (paste carry) | +160 |
| `filesystem.c` (4 `sceneset` lines + S-19) | +135 |
| 8 other files | +408 |
| **Total** | **+13,208** |

- The linked LTO build is +15,884 B, so LTO adds ≈ 2.7 KB beyond the code itself. Most
  of that is S3's merge.
- The Generator page is ≈ 6.3 KB (`menuGenerator.c` + the `menu.c` hooks), the engine
  ≈ 2.6 KB, and persistence ≈ 1.9 KB (`SceneData.c`, `Autosave.c`, `storageTypes.c`,
  `filesystem.c`).
- The filesystem's share is +135 B, consistent with the four `sceneset` writer lines.
- The OS-list files build at `-Os` in the real link, so their figures here are upper
  bounds.
- **Projection:** Est. +6..7 KB for steps 7–10, giving ≈ +22 KB at the end. Basis: the
  first run reached +22,332 B for all ten steps with the same design; this run is at
  +15,884 B after six. That would leave ≈ 20.5 KB of headroom, above the 16 KiB warning.
  R5's +14,000 B line was therefore below what the design costs. It was a stop for
  review, not a budget the design could meet.

**S5 — D1, D5 and the TIM3 expectation: §11.2 was wrong, and the implementer recorded
each case correctly.**
- `audio_check_and_render` changes from step 1: the Scene-automation drain is inlined
  into it, and F-6's 64-bit set lands there. That is render-loop control work, per
  drained automation entry, not per sample.
- The mixer's `scene_t` stride immediate (D5) must change once S-1 lands.
- `TIM3_IRQHandler` did not change at step 5 (the step event is in
  `seq_processSchedulerTick()`), and it changed by −12 lines at step 6 (literal-pool and
  offset shifts).
- None of these moved a loop. §11.2 should be revised to say that hot loops must stay
  exact, that body changes are measured and explained, and that a change in the call set
  or in a loop stops the work.

**S6 — D2/D4: schedule ordering defects, handled correctly.**
- T-6, T-8, T-10, T-11 and S-3 contain lines that call functions defined only in G-1/G-2
  or S-2/S-3.
- The implementer applied each line in its callee's step, so every step built, and wrote
  G-1 at step 3 because S-3/S-12/S-15 need its constants.
- The end state equals the schedule: the new files compared verbatim, and the implementer
  checked `SceneData.c`'s setter block by string comparison.

**S7 — D3: 35 new warnings, caused by T-2.** T-2 appends `param` to the descriptor and
leaves the 35 positional rows to zero-fill. That is valid C, but it raises
`-Wmissing-field-initializers` once per row (re-measured: 0 at base, 35 now, all in
`SceneModTargets.c`). The implementer reported it and did not change rows the schedule
did not list (R3), which was correct (§14.5 D3).

**S8 — CO-PWG (implementer's report, not re-verified).** The implementer saw `colloid`
CO-PWG fail in one suite run and measured it as intermittent on a clean `adfdb720`
worktree (2 of 10 runs). It passed in this assessment's run. If confirmed, it is a
pre-existing nondeterminism in the Colloid test or code, outside S106. It should be
logged for its own fix, and B-1's "15 failures" read as "15, plus CO-PWG when it trips".

### 14.5 Decisions for you before step 7

- **D1 — The mixer layout change (S2).** Either accept the per-block literal loads, with
  the S093 sign-off, or have option B tried first. Option B moves `buttonHandler.c`,
  `ledHandler.c` and `MidiLearn.c` into `COLD_LAST`, re-measures the mixer and TIM3
  bodies, and keeps the change only if the mixer returns to D5-only at no flash cost.
  **Recommendation: try B** (a link-order change, measured, reversible); accept the
  change if B does not restore the body.
- **D2 — Flash (S3, S4).**
  - **Recommendation: apply option A** (`noinline` on `ccCopy_runJob()` and
    `ccClear_runJob()`): measured −792 B, and it restores R6's symbols, which C-2's check
    requires anyway.
  - Then replace R5's +14,000 B line with a budget you choose for the whole feature,
    knowing the Est. final cost is ≈ +21..22 KB with A.
  - If that is too much, the largest single item is the Generator page (≈ 6.3 KB). It
    can only be reduced by changing the design: fewer cells, or sharing the Effect
    page's machinery.
- **D3 — The 35 warnings (S7).** Either add an explicit `0u` to each of the 35 existing
  rows (mechanical, no code change; a schedule edit to T-2), or accept them.
  **Recommendation: add the `0u`s**, so the build stays warning-free.
- **D4 — Notes location.** §13 says the notes are in this schedule "at the user's
  instruction for this session", which overrides §0.7 R7. That instruction is not in
  the tree; please confirm it. If it stands, §0.7 R7 should be amended so the next run
  is not told two things.
- **D5 — Device-check staging (S1).** Move the Generator-page device checks to after
  step 8 (recommended), or accept that type 1 is a silent placeholder until then.

### 14.6 RAM to date (measured)

- `.bss` +5,428 (289,052 → 294,480) and `.data` +4 (460 → 464), against B-1.
- By object (implementer's R4 tally, consistent with the sections):
  - `scenes` +1,440, `scene_background` +90 (row C 1,530);
  - `fs_stage_workspace` +88 (FS);
  - `seq_scene_automation_dirty` +4 (F1);
  - the `GeneratorEngine.c` objects 3,783 (rows S, the engine's share of R, A);
  - `menuGenerator.c` 6 (M);
  - `midiLearn_targetField` 1 (M).
- Every object is in §0.3, and none is over its row. Still to come (steps 8–9, per
  §0.3): `arp_live` and `arp_rng` 81, `instrumentManager_gateHold` 6, `midiNoteMode_*`
  21, `liveRec_lastHitStep` 7.
