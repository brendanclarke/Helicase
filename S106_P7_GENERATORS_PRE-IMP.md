# S106 P7 — Generators pre-implementation: groundwork, fixes and flash: the plan

**Date:** 2026-11-30. **Branch:** `dev-ph7-alkaline`. **Base:** `c22a5607` (clean).
**Status:** general plan, revision 2, no code. A deep dive and a schedule follow it, once §13's
questions are answered.

**Revision 2 (2026-11-30): the flash figures are re-derived from measurements.**
- Revision 1's figures were reasoned, not derived. The earlier S106 estimates were 1.5–9×
  below what was later measured (§9.4).
- §9.2 now prices in three classes:
  - **new code is measured:** run 2's engine file (2,613 B) and a prototype of the arp build
    (1,840 B), both compiled with the firmware flags;
  - **reuse is priced only at the call site.** An existing function P7 calls is a reuse
    target, never a size to repeat (§2);
  - **LTO churn** is a range from its measured history.
- Run 2's per-symbol report (`baselines/s106p1/r5_step6_symbols.txt`) shows that about
  8.2 KB of its 9.9 KB page was copies of existing mechanisms and intercepts. P7 does not
  repeat them (§2).
- What changed:
  - W4 drops the generic Scene parameter table (RE1): the existing Scene helpers already are
    the reusable mechanism;
  - W8 gains a reuse rule with a stop condition;
  - §6's lines and §9 are recomputed;
  - PQ3 and PQ6 are revised, and PQ11 is added.

**Where this sits:**
- `S106_P6_GENERATOR_MENU_ARP.md` is the generator plan. You accepted its recommendations on
  2026-11-30: §15 A (AQ1–AQ15) and §15 B as recommended. The F1 additions from the same day
  are also accepted: the `>= 32u` guard, the two casts, and the PRIMASK section on foreground
  writes.
- **P7 (this document)** is a pre-implementation pass. It does all the groundwork the
  generators need, fixes what is already wrong, and recovers flash. Every piece is testable
  before the feature lands.
- **P8 (the feature)** then adds only the arp: its registry entry, build, field names and
  page labels, and the device test. §10 maps every P6 step onto P7 or P8.

**The aim, in your words:** "everything is ready and testable before the feature drops in",
with a focus on "making code reusable and compact where possible so that program flash can be
preserved". You plan more generator types and more effects, so every mechanism P7 builds is
judged by what the **next** type or effect would still have to add.

**Labels:**
- **Code:** read from the tree at `c22a5607`, with a location.
- **Measured:** taken from the committed build (`build/lxr02.elf`, which is HEAD's) or a probe
  in this session, with the method.
- **Est.:** an estimate, with its basis.
- **Verify:** for the deep dive, only where the work is an enumeration the dive owns.

**Binding rules:** as `S106_P6_GENERATOR_MENU_ARP.md`'s header lists them (RAM sign-off; no
per-sample cost; TIM3 order; S078 timing reads; automation priority; S098 P1; S075; no
backward compatibility; no 1 ms blocking; diagnostics last; no step edits `MEMORY.md` or
`knowledge_files/`).

---

## 0. Summary

- **What P7 delivers:** everything the generators need except a generator type.
  - Fixes: F1 (complete, with the R12 guard and the race closed), the read-path type guard
    (E6), a host law for G2 (E8), the CO-PWG test (F2), and a DEV-only fault capture (E3).
  - **Flash recovery first:** OD11 (run 2 measured −792 B), a measured `COLD_LAST` review,
    and a ranked survey of the largest symbols. Each candidate is kept only if a linked build
    shows a saving.
  - **Reusable mechanisms, each with generators as the first user:**
    - the generator Scene data on the existing persistence helpers, through one setter (W4);
    - a "Scene settings replaced" notification for every bulk writer (RE5);
    - a type-agnostic generic lane target kind (RE2);
    - a type-agnostic generator engine (store, rebuild, routed read, budgeted build, shared
      input scan, table-driven Morph);
    - field descriptors (RE3) and a registry-labelled static page (RE4).
  - **Type flags instead of type-specific code:** V6 (`s-l` input) and V9 (sustain auto-on)
    become registry flags, so a later type that wants them sets a bit.
  - **A host-only test type** (`tst`, identity), so the engine, routing, page hooks and
    persistence are tested end to end with no firmware type registered.
- **What you see after P7:**
  - audio out and shuffle no longer offer step automation (D1);
  - `5sc`–`7sc` automation restores at a transport reset (F1);
  - if PQ1 is yes, the Generator page opens on SHIFT+MODE STEP with `gen` = `off`, its only
    value. Otherwise nothing.
  - The sound is unchanged: with no type registered, every track is `off`, and the TIM3 step
    event behaves exactly as at the base (the inert-identity gate, §7.1).
- **What a later generator type then costs:** its registry entry, field table and `build()`
  function, and nothing in the sequencer, menu, AutoSave, `sceneset`, automation or Morph
  (§4). **The arp's build, with all its name tables, measures 1,840 B** (a prototype compiled
  with the firmware flags, §9.2).
- **Cost (revision 2, computed bottom-up from measured parts, §9.2):**
  - P7 flash ≈ **+4.3..8.7 KB** linked, net of OD11;
  - P8 (the arp) ≈ **+2.3..2.8 KB**;
  - headroom after both ≈ **26..31 KB if §9.2 holds**. The defensible range is
    **≈ 19..31 KB** (§9.5): the page (W8) has no measured precedent, and the earlier S106
    estimates ran 1.5–9× low. P7-1b (a throwaway page spike, measured linked) settles it
    before the schedule is written;
  - RAM ≈ +5,340 B SRAM1, P6's figure allocated here (§9.1).

  The figure holds **only if the page is built from existing paths** (W8's reuse rule). Run 2
  spent about 8 KB of its page on duplicates and dispatcher intercepts. There is no
  per-sample change, and TIM3 stays identical while no type is registered.

---

## 1. Principles for P7 (binding on its schedule and implementation)

| # | Principle | How it is checked |
|---|---|---|
| C1 | **One mechanism per job.** A requirement that an existing mechanism covers uses it (P2 L1). A mechanism repeated per instance is generalised once (L2), never copied (L3) | the dive names the mechanism for every row of §5 |
| C2 | **Tables, not code, per type.** Adding a generator type adds data: a registry row, a field table, flag bits, and one `build()`. Morph rules, names, ranges, persistence, automation and menu cells come from the field table | §4's "what a new type adds" list; host test HP7 registers `tst` with no code outside its table and `build()` |
| C3 | **Inert until registered.** With no firmware type registered, the routed read, the hooks and the page are present but no behaviour changes (except D1 and F1) | the inert-identity gate (§7.1) |
| C4 | **Every byte is measured linked.** A quoted figure is a scratch-build linked measurement (P5 §9.8 item 6). Each step reports `nm -S` against the base, and any LTO merge or split over 256 B per symbol (L16) | per step |
| C5 | **Compaction that is not proven is not kept.** A `noinline`, a `COLD_LAST` move or a refactor stays only if a linked build is smaller and every gate passes | the step's report |
| C6 | **No DSP change.** DSP files, the voice render, the mixer and the DSP tables are out of P7's scope. The CPU rule and the oscillator rules apply unchanged | `elf_p4_check`, `elf_s099_check` exact |
| C7 | **Extractable logic** (L14). Every rule a host test needs sits in a small static helper | the extraction commands in the schedule |
| C8 | **Generators are the first user, not the only one.** Each reusable mechanism records the interface a later user (an effect, another type) would call. P7 migrates no existing user unless §13 says so | each W-section's "later users" line |

---

## 2. What the tree offers (Code and Measured, `c22a5607`)

`S106_P6_GENERATOR_MENU_ARP.md` §1 has the full set. These facts drive P7's choices:

- **Flash:** 716,328 / 753,664 B, headroom 37,336 B; ITCM 15,424 B (Measured,
  `link_budget.py`). The warning starts at 16,384 B free.
- **The largest code symbols (Measured, `arm-none-eabi-nm -S --size-sort`):**

  | Symbol | Bytes | Note |
  |---|---:|---|
  | `stockTableRows` | 63,488 | DSP table (out of scope, C6) |
  | `alkSqrTable` | 22,528 | DSP table (out of scope) |
  | `mixer_calcNextSampleBlock` | 11,192 | DSP (out of scope) |
  | `menu_repaintGeneric.lto_priv.0` | 9,636 | menu |
  | `buttonHandler_processEvents` | 9,568 | front panel; not in `COLD_LAST` |
  | `main` | 9,400 | LTO folds into `main` |
  | `ccSvc_tick` | 8,900 | copy/clear; the runners folded in (OD11) |
  | `menu_pollPresetStatus` | 8,788 | menu |
  | `filesystem_tick` | 8,040 | storage |
  | `menu_handleLoadSaveMenu.part.0` | 6,464 | menu |
  | `seq_processSchedulerTick.part.0` | 6,392 | TIM3 step event |
  | `menu_parseEncoder` | 5,596 | run 2 added +516 here |
  | `filesystem_loadSceneDirectory_tick` | 5,160 | storage |
  | `menu_repaint` | 5,012 | menu |
  | `instrumentManager_writeRuntimeInternal` | 4,628 | descriptor writes (G2) |
  | `filesystem_loadBankDirectory_tick` | 4,696 | storage |
  | `filesystem_saveBankDirectory_tick` | 4,064 | storage |
  | `menu_perfSceneChangeExecute.part.0` | 3,616 | Scene change |
  | `menu_cellCommitValueEx` | 3,304 | menu |
  | `midiIn_dispatch` | 3,288 | MIDI |
  | `menu_parseKnobDelta` | 3,184 | run 2 added +368 here |
  | `filesystem_saveSceneDirectory_tick` | 3,008 | storage |

- **Existing functions P7 reuses (Code; sizes Measured, `nm -S` of HEAD's image):** P7 calls
  these. It does not write another copy of any of them, so their size is **not** P7's cost.
  P7 pays only at the call site: a branch, a table row, a key string or a parameter id
  (§9.2).

  | Existing function | Bytes (exists) | What P7 adds to use it |
  |---|---:|---|
  | `scene_storeParameterByte()` (the shared change-aware Scene store) | 124 | one wrapper over the contiguous generator block |
  | `autosave_getSceneParameter()` (a range chain, `Autosave.c:1022`) | — | one range branch for the block |
  | `autosave_applyScenePayload()` | 396 | one range branch |
  | `storage_parseCsvU8()` via `storage_scenesetParseLine()` (`storageTypes.c:646`) | 1,032 (parser) | one key branch per array (3) |
  | `filesystem_formatAssignmentCsvU8Line()` via `filesystem_nextScenesetLine()` (`filesystem.c:19112`) | 298 (writer) | one line case per array (3) |
  | `sceneModTarget_descriptor()` and the two formatters | — | the lane rule in place of 35 rows |
  | `seq_applySceneAutomation()` / `seq_restoreAllSceneAutomation()` | — | one `GEN_LANE` case each |
  | mute's hold release (`seq_setMute()`) | 112 | moves into `seq_releaseTrackHolds()`, which the `gen` commit also calls |
  | the generic menu cell paths (label, dtype, value names, clamp, commit, held-step map, presence search, Morph view, SEQ LED row) | — | one registry hook or one range case per path (W8) |
  | `pat_readStepSpecials()`, `pat_isStepActive()`, `seq_rollRhythmVelocity()` | — | called by the build |

  The Effect page's private owner (all `menuEffects_*` that survive LTO: 3,437 B, including
  its own SEQ row `menuEffects_renderSeqLeds` 360 B) is the model run 2 copied. P7 does not.

- **Run 2's measured steps (linked, `S106_P1_IMPLEMENTATION.md` §13):**

  | Run 2 step | Δ linked | What it contained |
  |---|---:|---|
  | 1 F1 | +280 | the mask |
  | 2 targets | +936 | 28 rows (`scene_mod_targets` +756 data) and the shuffle removal |
  | 3 Scene data | +1,760 | 4 arrays: setters, AutoSave, `sceneset`, keep mask, copy, fan-out |
  | 4 engine core | +3,008 | engine ≈ 1.6 KB of symbols; the copy/clear runner fold (OD11 recovers −792 B, measured) |
  | 5 routing | −32 | the routed read |
  | 6 page | +9,932 | see below |

- **Run 2's page (+9,932 B) by symbol** (its §13 STOP report and `r5_step6_symbols.txt`):

  | Part | Bytes | Kind |
  |---|---:|---|
  | `menuGenerator.c` (`mg_commitField` 852, `cellValue` 532, `formatValue3` 508, …) | ≈ 3,400 | a private cell owner: duplicate of the generic cell paths |
  | the `gn_*` family (`gn_writeAutomationFromKnob` 688, `gn_applyMarkers` 424, …) | ≈ 1,300 | a duplicate of the `sa_*` held-step and marker code |
  | intercepts in existing dispatchers (`menu_parseEncoder` +1,368, `menu_serviceRuntimeWidgets` +412, `menu_switchPage` +348, `menu_parseKnobDelta` +336, `menu_perfSceneChangeExecute` +264, `menu_cellCommitValueEx` +230, `menu_repaintGeneric` +200, `handleSelectButton` +166, `menu_setActiveVoice` +160) | ≈ 3,500 | the private owner's hooks into every event path |
  | MidiLearn field rows (`formatFileLine` +256, `applySource` +212, `typeMatches` +144) | ≈ 600 | dropped (AQ7) |
  | `menu_repaintStepAutomation` +3,024 against `sa_applyTrackMarkers` −784 and `menu_stepAutomationExecuteItem0` −432 | ≈ +1,800 net | an LTO inlining move |

  About 8.2 KB of the 9.9 KB was duplicates, intercepts or Learn. The Morph view, held-step
  editing, the underline and the SEQ row all **already exist**. Run 2 paid for them again
  only because its private owner could not use the existing paths.
- **`COLD_LAST`** (`Makefile:254–264`): `filesystem.c`, `storageTypes.c`, the AsyncFATFS pair,
  `menu.c`, `menuEffects.c`, and the four copy/clear files. Not in it: `buttonHandler.c`,
  `ledHandler.c`, `MidiLearn.c` (P2 L16 suspected these move the mixer's partition).
- **F1 sites** (`sequencer.c`): declaration `:1627`; zeroing `:1642`, `:1664`; copy and walk
  `:1698`; the cast `:1738`; the R12 bit clear `:1755–1760` with `if (index >= 32u) return;`;
  the restore copy `:1837`; the set `:4632`. Contexts: the set runs in the main-loop drain
  without PRIMASK; the R12 clear and the Scene-change clears run in the main loop; the restore
  and zeroing at the master boundary run in TIM3 (`seq_handleMasterBoundary()` →
  `seq_setStepIndexToStart()`, `:5690`).
- **Run 2's F1 test exists:** `tools/dsp_test/modules/seq_scenemask.c` (SM-1..SM-4: bits 41
  and 62; clear; index 64 ignored; all 64 bits). It extracts
  `seq_clearSceneAutomationBit()` and a `seq_markSceneAutomationBit()` helper that the tree
  does not have yet.
- **Scene target descriptor:** `{id, kind, voice_slot, min_value, max_value, use_flags,
  category*, long_name*, short_name*}` (`SceneModTargets.h:79–89`). 42 lookups through
  `sceneModTarget_descriptor()` outside the module. Direct name reads: `MidiLearn.c:522`,
  `:645` (the Learn file key) and `menu.c:15360–15371` (the picker view). The formatters
  `sceneModTarget_formatShort()`/`formatFull()` (`SceneModTargets.c:384`, `:404`) exist.
- **Whole-Scene settings writers (Code; the dive completes the list):** Scene Load
  `filesystem.c:18550`; the boot reader `:32362`; `scene_commitSettings()`
  (`SceneData.c:1217`; callers `copyOps.c:871`, `:903`, `clearOps.c:350`, `:382`); the Scene 17
  paths in `presetManager.c` (`:4026`, `:4090`, Verify); the AutoSave apply (Verify).
- **The read-path type guard site (E6):** `instrumentManager_readRuntimeByte()`
  (`InstrumentManager.c:5944`; callers `:6002`, `:6013`).
- **Parameter ids:** `NUM_PARAMS` 384, last allocated `PAR_TRACK_SUSTAIN` = 84 (Measured,
  probe), so new mirror ids cost 0 B of RAM.
- **The page table:** six static pages in `menuStaticPages[]` (`menuPages.h:39–46`). A new
  block is Est. 192 B. `SOM_PAGE` (`menu.h:96`) has no block.

---

## 3. Work packages

### W0 — Baseline and housekeeping

- Baseline into `tools/dsp_test/baselines/s106p7/`: `make all && make img`, `link_budget.py`,
  the ELF snapshots (`elf_p4_snapshot`, `elf_s099_snapshot`, the three bodies), `nm -S` of
  every symbol, the host suite and the MIDI suite.
- **F2 (A8):** make CO-PWG deterministic (test-only; 0 B firmware). Find the uninitialised
  host state, then prove it with ten identical reruns.
- **D1:** move `S106_P4_IMPLEMENTATION.md` §10 verbatim into `S106_P4_NOTES.md`, leaving a
  one-line pointer. This is a document-only turn.
- **Leftovers (B11):** each run-2 file is deleted in the step that replaces it (§6). Whatever
  is still unused at P7's end goes then.

### W1 — Flash recovery (before anything is added)

- **R-1, OD11:** `noinline` on `ccCopy_runJob()` and `ccClear_runJob()`. Run 2 measured
  −792 B. Measured alone, on the base.
- **R-2, `COLD_LAST` review (L16):** move `buttonHandler.c`, `ledHandler.c` and `MidiLearn.c`
  to `COLD_LAST`, one at a time. For each, measure the flash, the mixer and TIM3 bodies, and
  the loop gates. Keep a move only if it is smaller and the hot bodies are unchanged or
  explained (C5). P7's new cold sources (§W6, §W8) go in `COLD_LAST` from the start, except
  the TIM3 routed read.
- **R-3, a ranked survey (report, then your choice):** for the non-DSP symbols of §2 over
  3 KB, the dive looks for:
  - single-call runners that LTO folds into a large caller (the OD11 pattern), priced with a
    `noinline` trial;
  - near-duplicate bodies (the four directory `_tick` functions of `filesystem.c` total
    16,928 B; `menu_repaint` and `menu_repaintGeneric` total 14,648 B);
  - dead paths left by retired features (SOM cells `menu.c:1443–1446`, `PAR_SOM_*`, Euklid,
    which is compiled out).

  The output is a table of candidates with a measured saving and a risk note. Only `noinline`
  and `COLD_LAST` trials are applied in P7 without asking. A refactor of a working storage or
  menu path comes back to you as a candidate (PQ4).
- **R-4, the page spike (revision 2):** in a scratch git worktree, wire one `PAR_GEN_FIELD0`
  cell through the existing label, dtype, value-name, commit, held-step, underline,
  Morph-view and SEQ-row paths (W8's reuse rule), against a stub engine. Link it, record
  the size and the per-symbol diff, then remove the worktree. Nothing enters the tree. The
  result replaces W8's estimate in §9.2 and sets P7-7's line. If any path fails the reuse
  rule, it is reported then, before scheduling.
- **Recovery is reported as one figure** before W2 starts, so P7's growth is measured against
  the recovered base.

### W2 — Correctness fixes

- **F1 (complete):**
  - `uint64_t seq_scene_automation_dirty`; every copy and walk 64-bit (`:1698`, `:1837`);
    `__builtin_ctzll`; no `(uint32_t)` casts on a clear;
  - the R12 guard `index >= 64u` (`:1757`);
  - one setter `seq_markSceneAutomationBit(index)` (the name run 2's test expects) replaces
    the open-coded `|=` at `:4632`;
  - the foreground writers (the drain's set, the R12 clear, the Scene-change clears) hold
    PRIMASK around the read-modify-write; TIM3's restore and zeroing stay plain;
  - host: `seq_scenemask` is kept and extended (SM-5: the R12 clear of bit 45 works; break
    proofs: the `>= 32u` guard and a kept `(uint32_t)` cast must each fail).
- **E6:** the runtime-type range test of G2 also guards
  `instrumentManager_readRuntimeByte()`. It returns the descriptor's default on a mismatch.
  **Reuse:** G2's range test moves into one static helper,
  `instrumentManager_descriptorOwnedBySlot(slot, descriptor)`, which both the read and the
  write call (C7). The duplicate test is then not repeated.
- **E8:** host law for that helper (a descriptor from another type's table is refused; an
  Advanced runtime accepts its Basic rows; a mismatched slot reads the default).
- **E3 (DEV builds only):** a permanent fault capture: the P5 Appendix A HardFault handler and
  backup-SRAM capsule, without the watch and without the render cap. It writes 56 words at
  `0x40024000` and is emitted once through the trace after a reset. A logging-off build
  allocates and links nothing (`MEMORY.md` §RAM). It does not run while core work is pending
  (S099 P3 §0).

### W3 — Scene targets: the automatable set and a generic lane kind

- **D1 lands here:** audio out (indices 8..13) and shuffle (35..41) leave the automatable set.
  Their rows become reserved placeholders of kind `RETIRED` (`srt`'s idiom), so no ID moves.
  The users of §2 of P6 lose their automation cases:
  - the underline bit;
  - the MIDI control cases;
  - live record;
  - copy;
  - the STEP held-step case 2 (`menu.c:4362`).

  Their settings and menu cells stay.
- **The lane kind is type-agnostic:** `SCENE_MOD_TARGET_KIND_GEN_LANE`, with k = 5 × track +
  lane and index = 8 + k (k < 6) or 29 + k (layout B, P6 §6.4). Its apply, restore and dirty
  bit go through one case in `seq_applySceneAutomation()` and
  `seq_restoreAllSceneAutomation()` (RE2, lanes only, AQ3).
- **Rows: two forms, measured (PQ2):**
  - **(a)** 35 table rows (Est. ≈ 0.9–1.0 KB: 22 more 24 B rows plus 35 names);
  - **(b)** no rows: `sceneModTarget_descriptor()` and the formatters synthesise the lane
    descriptor from the index rule. Est. 200–300 B code plus one 24 B descriptor scratch in
    RAM. The 42 callers must be shown never to hold two lane descriptors at once (Verify), and
    the Learn file key (`MidiLearn.c:522`, `:645`) never names a lane (AQ7 holds).

  (b) is the compact form, and it scales: a later change of lane count is one constant.
- **Not pickable until registered:** the picker, the held-step resolver and MIDI control skip
  a lane whose track's type has no field on it (`gen_laneInUse(track, lane)`). With no type
  registered, every lane is skipped, so nothing user-visible appears (C3).
- **F1 first:** the lanes reach index 63, so W3 follows W2.

### W4 — The generator Scene data (revision 2: no generic RE1 table)

- **Why RE1 is dropped:** the reusable Scene persistence mechanism already exists:
  - `scene_storeParameterByte()`, the shared change-aware store;
  - AutoSave's range chain;
  - the CSV array helpers of `sceneset` (§2).

  A new descriptor table would duplicate them. Every later generator type uses the same three
  arrays, so there is no second generator user to serve.
- **The arrays:** `gen_type[7]` (bit 7 = `ato`), `gen_lane[7][5]` and `gen_lane_morph[7][5]`
  (P6 §6.1: 77 B per Scene, 75 → 152 B). They are contiguous, so:
  - **one** setter, `scene_setGenByte(scene, offset, value)`, covers all 77 bytes. It calls
    `scene_storeParameterByte()` with AutoSave cell `GEN_BASE + offset`, then notifies the
    engine;
  - AutoSave's getter and apply each gain **one** range branch for cells 76..152;
  - `sceneset` gains three key branches (`storage_parseCsvU8()`) and three writer cases
    (`filesystem_formatAssignmentCsvU8Line()`).
- **AutoSave v4** (P6 §6.1: bases 76/83/118, count 153; Effect at 192, 448 B). The stage
  cache goes 2,048 → 2,122 B.
- **Keep mask, fan-out, copy:** the three fields join `PRESET_TRACK_SETTINGS_FIELDS(X)`
  (one macro entry each). Copy and clear already move whole `scene_settings_t` images through
  `scene_commitSettings()`, so they need nothing. Fan-out calls the one setter per masked
  Scene. `clear track` keeps the generator (SD9).
- **Existing fields (PQ3):** they stay where they are (AQ2). With RE1 dropped there is nothing
  to migrate them onto. The 72 B setters already share one store, so a migration would save
  little.
- **Later users:** a later generator type needs no new Scene bytes. An effect's Scene bytes
  use the same existing helpers, at the same call-site cost.

### W5 — "Scene settings replaced" (RE5)

- `scene_settingsReplaced(scene_index)` is called by every whole-Scene writer of §2 after the
  write. It notifies the registered owners (the generator engine in P7; any later owner).
- The dive completes the writer list (`->settings =`, `scene_commitSettings()` callers, the
  Scene 17 copies, the AutoSave apply, Bank Load) and proves it with a grep law in the host
  suite: no `settings =` assignment outside the listed sites.

### W6 — The generator engine, type-agnostic

- **Module:** `Core/Bank/Scene/Pattern/GeneratorEngine.c/.h`, written new to P6's 5-lane
  design. Run 2's file is a reference and is deleted here.
- **Store and state** (P6 §6.2): `gen_trig[7][16]`, `gen_spec[7][128][4]`, the ready, pass and
  request masks, what was built, the lane overlays, the Pattern-dirty mask.
- **Rebuild triggers and switch hooks** (P6 §6.2; the sites are P6 §1.3).
- **The budgeted build (AQ6 (c)):** after a switch, `gen_buildNow(mask)` builds tracks until a
  time budget is spent. The budget is measured on TIM2, the shared 1 µs counter, which runs
  in every build (never reset; unsigned deltas; `MEMORY.md` §MIDI/Clock). The DWT cycle probe
  is DEV-only, so it is used only to measure. The rest go to `gen_service()`, one per pass.
  The budget constant is set in P8 from the arp's measured cost. P7 measures the shared input
  scan on the worst Scene.
- **The routed read** (P6 §6.3, V1): `seq_stepFires()` / `seq_stepSpecials()`, routed
  together, with the per-read decisions of P6 §6.3 and §12. The `ato` gate. TIM3 pays one mask
  test per track while no type is registered.
- **Shared helpers for every type (C2):**
  - `gen_scanInputs(track, scene, len, out)`: one pass over steps 0..Lt−1 that yields the
    active inputs (root, velocity, condition, `len`, `rlt`) and the empty-step `rel` positions
    (V2, with the `PAT_ADDR_SPECIALS_BIT` pre-test). Any Pattern-reading type uses it;
  - `gen_fieldGet()` / `gen_fieldSet()` over a field descriptor (one lane, a shift, a width);
  - `gen_morphLanes()`: field-wise Morph driven by per-field flags (`ORDERED`, `OFF_SWITCH`,
    `SWITCH_50`), so a type supplies no `morph()` code;
  - `gen_defaults()` from the field table;
  - the seeded random source for `rnd` fields (AQ5 (a)): one function of (track, Scene, input
    step, lanes).
- **The registry, data-first:**

  | Member | Meaning |
  |---|---|
  | `short3`, `full8` | names |
  | `fields`, `field_count` | field descriptors: lane, shift, bits, name3, long8, value names or a number format, default, Morph flag |
  | `slot_map[4]` | which specials the store holds (arp: note, velocity, `len`, condition) |
  | `flags` | `GEN_F_LEGATO_INPUT` (V6), `GEN_F_SUSTAIN_ON` (V9), `GEN_F_PASS_WHEN_EMPTY` (G22) |
  | `passes(lanes)` | NULL = the `PASS_WHEN_EMPTY` rule over the fields |
  | `build(ctx)` | the type's only code |

  **In firmware, the registry holds only `off` in P7.**
- **The host-only test type `tst`** (compiled under the host switch, never in firmware;
  PQ5): identity. Output = input, with one field `ofs` that transposes. It exercises the store,
  routing, rebuilds, lanes, Morph, persistence and the page with no arp.

### W7 — Hooks in other modules, inert while no type is registered

| Hook | Where | Rule | Driven by |
|---|---|---|---|
| Echo marks and pending cancels (V8) | `liveRec_commitHit()` → `seq_suppressStepOnce()` | none on a routed track | `gen_trackRoutes(t)` |
| `s-l` for overlapping input (V6) | `liveRec_holdNote()` R2 | `s-l` on every instrument | `gen_trackFlags(t) & GEN_F_LEGATO_INPUT` |
| Hold release at a type change (V10) | the `gen` commit | release the step hold and the key hold, `brk` 0 | one helper `seq_releaseTrackHolds(t)`, which mute also calls, so mute's open-coded release moves into it (C1) |
| Sustain auto-on (V9) | the `gen` commit | `pat_setTrackSustain()` + mirror refresh, edited Scene only | `GEN_F_SUSTAIN_ON` |
| Key hold on routed tracks (V7) | none | arp notes fire with reset 1 and no `SEQ_TRIG_KEY` | the routed read |

### W8 — The Generator page machinery (RE3 + RE4)

- **The reuse rule (revision 2, binding).** The page is ordinary cells on the existing menu
  paths. Every feature it shows already exists elsewhere:
  - cell labels, values, clamps and commits (every static page);
  - the held-step write and the underline (the STEP page's `sa_*` family and the presence
    search);
  - the SHIFT Morph view (the STEP and VOICE Morph views);
  - the SEQ LED row (the Pattern view).

  P7 adds to each path at most one registry hook or one PAR-range case. **Stop condition:**
  if the dive finds that a path cannot take a generator cell without a new per-event
  intercept, a private cell kind, or a copy of an existing family (run 2's `MENU_CELL_GENERATOR`,
  `gn_*` and its dispatcher hooks: ≈ 8.2 KB, §2), the work stops and comes back to you
  with the path named and priced.
- **Entry:** mode `0x06` (`SELECT_MODE_GEN`), `SOM_PAGE` renamed `GENERATOR_PAGE` (same
  value), the `case 6:` MODE3 blink. The page edits the active track in the viewed Scene
  (SD2).
- **One static block** in `menuPages.h` (Est. 192 B) with `PAR_GEN_TYPE`,
  `PAR_GEN_FIELD0..6`, `PAR_GEN_ATO`, `PAR_GEN_COMMIT` (ids above 84; 0 B RAM).
- **One registry hook** in the label, dtype, value-name and clamp paths: a `PAR_GEN_FIELDn`
  cell takes its names and range from the active track's field `n`, and reads as empty beyond
  `field_count`. No per-event dispatcher branch (run 2's three hooks were +1,320 B).
- **Field cells (RE3):** a masked single-lane write as a menu edit (R12); the held-step write
  per held step's own value (L10); the underline search by the lane's target; the SHIFT Morph
  view on `gen_lane_morph`.
- **The `gen` browse cell:** the Effect type's click-in idiom (row 0 "Generatr"/"Type",
  row 1 `full8` with `short3` at column 13), commit on click-out only if changed.
  - **Later users:** the browse is written against `{count, name3(i), name8(i)}`, so the Effect
    page can use it when AQ1 (c) is taken up.
- **The SEQ output row** in Generator mode (G29), from `gen_outputBit()`.
- **The `cmt` action cell** is not built: commit is later (AQ8). Its PAR id is reserved.
- **Visibility (PQ1):** with only `off` registered, the page shows `gen` = `off`.

### W9 — Test infrastructure

- **Extraction, not copies** (L13): every test extracts firmware text with
  `tools/dsp_test/extract.py`, and each break proof seds the extracted text.
- **The test type `tst`** links into the host modules only.
- **A host generator harness** `gen_host.h` (rewritten): the Pattern accessors over a host
  Pattern, a fake TIM3 step loop that calls the extracted step-event read path, and a store
  dump. It replaces run 2's `gen_host.h`.

---

## 4. What a later generator type, or a later effect, adds

**A generator type adds:**
- one registry row (names, flags, slot map);
- one field table (≤ 5 lanes × fields; names, ranges, defaults, Morph flags);
- one `build()` (reading `gen_scanInputs()` if it uses the Pattern);
- its value-name strings;
- a host test that registers it beside `tst`.

**It does not add:** Scene storage, AutoSave cells, `sceneset` keys, automation targets,
Morph code, menu cells, menu dispatch, the routed read, or hooks. A type that needs a
non-automatable parameter uses the existing Scene helpers, at the call-site cost of W4.

**An effect could use (C8; no migration in P7):**
- the existing Scene helpers for its Scene bytes, through a setter of its own;
- the browse cell for its type list (AQ1 (c));
- the field descriptor for packed parameters.

---

## 5. Requirements against existing mechanisms (C1)

| Requirement | Existing mechanism | P7 action |
|---|---|---|
| A bitmask past 32 targets | `seq_scene_automation_dirty`, 32-bit | widen it; one setter; PRIMASK on the foreground writes (W2) |
| A type guard on reads | G2 on writes | one shared helper for both (W2) |
| Automation of a generator byte | per-kind cases | one generic `GEN_LANE` case (W3) |
| Lane names in the picker | 42 static rows with names | synthesised from the index rule, if PQ2 (b) is chosen (W3) |
| Scene bytes for generators | `scene_storeParameterByte()`, AutoSave's range chain, the `sceneset` CSV helpers | one setter over the contiguous block; one range branch; three keys (W4) |
| Bulk Scene writers | none notify | RE5 (W5) |
| Engine, store, routing | none (run 2 is a reference) | W6 |
| Per-type Morph | P1 `morph()` per type | per-field flags (W6) |
| Input scan with `rel` on empty steps | `pat_readStepSpecials()`, the address pre-test of the muted self-mute | `gen_scanInputs()` (W6) |
| Hold release on a type change | mute's release | `seq_releaseTrackHolds()`, shared with mute (W7) |
| Page cells | static table; the Effect private owner | static block + one registry hook (W8) |
| Type browse | `menuEffects.c`'s browse | one browse cell written against a name list (W8) |
| Packed field edits and held steps | Tetrakt `lon` | masked single-lane write (W8) |
| Fault evidence | none in production; P5 Appendix A | DEV-only capture (W2) |

---

## 6. Order

Every step builds when applied (L15). Each step reports its linked flash against the
**recovered** base after R-3 (C4). Each line is the cumulative upper bound of §9.2's A and B
figures plus a 25 % allowance for LTO churn. An overrun means a reuse did not hold or LTO moved
code; either way the work stops and is reported per symbol. You set the final values (PQ6).

| Step | Work | Visible | Host tests | Line (cumulative, linked, from the recovered base) |
|---|---|---|---|---|
| P7-0 | W0: baseline, F2, D1 | — | suite | 0 |
| P7-1 | W1: R-1, R-2 trials, R-3 survey report | — | suite | recovery reported (Est. −0.8..−1.5 KB vs base) |
| P7-1b | W1 R-4: the page spike (scratch worktree, measured, discarded) | — | — | none (nothing enters the tree); W8's figure and P7-7's line are reset from it |
| P7-2 | W2: F1, E6 with the shared helper, E8, E3 (DEV) | `5sc`–`7sc` restore at a reset | HP1, HP2 | +600 |
| P7-3 | W3: D1 removal; `GEN_LANE` kind; rows form (a) or (b) | `ou`/`shu` lose automation | HP3 | +900 |
| P7-4 | W4 + W5: the generator arrays, AutoSave v4, `sceneset`, keep mask, fan-out; RE5 | — | HP4, HP5 | +2,000 |
| P7-5 | W6: engine core, routed read, `ato` gate, budgeted build, shared helpers, `tst` (host) | — | HP6, HP7 | +6,400 |
| P7-6 | W7: the hooks | — | HP8 | +6,700 |
| P7-7 | W8: the page machinery and entry (if PQ1) | the page with `off` (if PQ1) | HP9 | +8,700 |
| — | Your device check (§8) | | | |

Run-2 deletions: `seq_scenemask` is kept (extended at P7-2); `scene_targets` is replaced at
P7-3; `autosave_scene` at P7-4; `GeneratorEngine.c/.h`, `gen_engine`, `seq_routing` and
`gen_host.h` at P7-5; `menuGenerator.c/.h` at P7-7; `baselines/s106p1/` and the tracked
run-2 build outputs under `tools/dsp_test/build/` at P7-0.

---

## 7. Gates

### 7.1 After every step

- `make all && make img`; `link_budget.py`; the step's line (§6). Above a line, stop and
  report per symbol; no continuation without your answer (P5 D3).
- `elf_p4_check` (84/84; 37/0/0) and `elf_s099_check` (16/16), exact.
- `elf_symdump --compare` on `mixer_calcNextSampleBlock`, `TIM3_IRQHandler`,
  `audio_check_and_render`: a change in a call set or a loop stops the work. Body changes from
  layout are measured, explained and reported (L12). `TIM3_IRQHandler` is expected to change at
  P7-2 (F1) and P7-5 (routing).
- `nm -S` against the recovered base: any merge or split over 256 B is reported (C4).
- `make -C tools/dsp_test -k all`: only `voice_control` 14 and `alkaline` AL-OD0 (CO-PWG is
  fixed at P7-0); `make -C tools/midi_test run`.
- **The inert-identity gate (from P7-5):** with only `off` registered, the host step-event
  harness gives the same fires, specials, windows, holds and automation queue as the base text
  for a fixed set of Patterns (sus/rel spans, rolls, shuffle, conditions, `lst` chains). The
  firmware has no path that sets a routed bit.

### 7.2 Host tests

| Test | Module | Laws | Break proof |
|---|---|---|---|
| HP1 | `seq_scenemask` (extend) | SM-1..SM-4; SM-5 the R12 clear of bit 45; the restore walk visits bits 32..63 | the `>= 32u` guard; a kept `(uint32_t)` cast |
| HP2 | new `im_typeguard` | E8 laws: another type's descriptor refused on read and write; Advanced accepts Basic rows; a mismatch reads the default | drop the range test from the read |
| HP3 | new `scene_targets` | 64 IDs; layout B ↔ (track, lane); surviving IDs unchanged; `ou`/`shu` not automatable; a lane is skipped while its track's type has no field on it; form (b): synthesised names equal the expected `1g1`..`7g5` | k → index off by one |
| HP4 | new `scene_gen` | the one setter over the block (offset → cell); AutoSave v4 bases; `sceneset` round trip of the three keys; a missing key loads `off`; fan-out to the masked Scenes | shift `GEN_LANE` by one |
| HP5 | new `scene_replaced` | RE5: every listed writer calls the notify (grep law), and the engine requests every track that plays the Scene | remove one call |
| HP6 | new `gen_routing` | all `off` = the base (the inert gate); `tst` routed: trigger and specials together; a Pattern `sus` under a plain store note fires plain; a Pattern `rel` on an empty store step opens no window; pass reads the Pattern; ready clear = silent; `ato` off queues nothing | route the trigger test only |
| HP7 | new `gen_engine` | rebuild triggers; one track per pass; G10/G11; the budgeted build stops at the budget; `gen_scanInputs()` finds empty-step `rel`; field get/set; Morph flags; seeded `rnd` repeats; `tst` needs no code outside its table and `build()` | ignore the specials pre-test |
| HP8 | `liverec_hold` (extend) | V8: no echo mark on a routed track; V6: `s-l` on a non-Colloid when the flag is set, `sus` when clear; `seq_releaseTrackHolds()` clears both masks and requests the release | test the instrument instead of the flag |
| HP9 | new `menu_genfield` | the registry hook gives `tst`'s names and range; cells beyond `field_count` are empty; a held-step write keeps each step's other fields (L10) | write the effective lane to every held step |

### 7.3 Lessons applied

L1–L4 (§5, C1); L5 (W5); L6 (§6 lines, R-3 measured); L8–L10 (W7, W8); L11 (C3, PQ1); L12
(§7.1); L13 (W9); L14 (C7); L15 (§6); L16 (W1, C4); L17 (PQ2 (b) has no table rows; (a)
initialises every row explicitly); L18 (notes in `S106_P7_NOTES.md`).

---

## 8. Device checks after P7

1. **The sound is unchanged:** a Scene set with sustain/legato/release spans, rolls, shuffle,
   conditions and step automation plays exactly as on the base image.
2. **`ou` and `shu`:** they no longer offer held-step automation or the underline; their
   values still edit, save and load.
3. **F1:** step-automate `6sc`, then reset the transport: the scale returns to its stored
   value. A menu edit of a Scene target after automation survives the reset (R12).
4. **AutoSave v4:** after the first boot, which rejects the v3 record, edits AutoSave and
   restore as before; Scene save/load and copy/clear unchanged.
5. **Scene changes:** the S098 P1 identity and the G1/G2 crash run still pass (switch the
   Scenes that crashed, as in P5 §10.2).
6. **The page (if PQ1):** SHIFT+MODE STEP opens it; MODE3 blinks; `gen` shows `off` and
   cannot change; leaving the page returns as before.
7. **CPU:** the worst Scene shows no new underruns against the base image.
8. **DEV image only (E3):** a forced fault (a DEV-only test gesture, Verify) records a
   capsule, and the next boot's trace shows it once.

---

## 9. Cost

### 9.1 RAM (P6's approved ≈ 5,340 B, allocated here; AQ15)

| Row | Owner | Region | Bytes | Object |
|---|---|---|---:|---|
| S | `GeneratorEngine.c` | SRAM1 | 3,696 | the store |
| R | `GeneratorEngine.c` | SRAM1 | ≈ 242 | runtime state |
| C | `SceneData.c` | SRAM1 | 1,309 | 77 B × 17 Scene records |
| K | `filesystem.c` | SRAM1 | +74 | stage cache 2,048 → 2,122 |
| F1 | `sequencer.c` | SRAM1 | +4 (+4 alignment) | 64-bit mask |
| M | menu | SRAM1 | ≈ 8 | browse candidate, edit flag |
| D | `SceneModTargets.c` | SRAM1 | +24 | the synthesised descriptor scratch (PQ2 (b) only) |
| E3 | DEV fault capture | backup SRAM | 224 | 56 words at `0x40024000`, DEV builds only; none in production |
| | | **Total SRAM1** | **≈ 5,340 (+24 with (b))** | |

The store is allocated in P7, before a firmware type uses it (PQ7).

### 9.2 Flash (revision 2: new code measured, reuse priced at the call site)

**The method:**
- Only code that exists nowhere is priced as code. Its figure is a compile of that code with
  the firmware flags (`-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -O2`, per
  file, no LTO).
- Reuse of an existing function costs only what is added at the call site: a branch, a case,
  a table row, a key string, a parameter id. The size of the reused function is never
  counted.
- LTO churn is added separately, from its measured history.

**A. New code (Measured, per file):**

| Item | Bytes | Method |
|---|---:|---|
| The engine (run 2's `GeneratorEngine.c`, 4 lanes: store service, rebuild, masks, effective lanes and Morph, field get/set, routed step read, output bit) | **2,613** | compiled from the tree's file with the firmware flags (22 functions; the largest `gen_rebuildTrack` 336, `gen_effectiveLanes` 324, `gen_service` 284, `gen_readStep` 228) |
| P7's changes to it: the 5th lane, the time budget, Morph by field flags, the seeded random | +0..+500 | Est.: four small changes to the measured file |
| **P8:** the arp build with every name table (8 `dir`, 8 `oct`, 16 `vel`, 16 `nln`), the input scan with empty-step `rel`, the windows, positions, velocity patterns and conditions | **1,840** (`-Os` 1,464) | a prototype of P6 §4 compiled with the firmware flags (`.text` 1,616 + `.rodata` 224) |

**B. Call-site additions (Est. per site, from the reuse targets of §2):**

| Item | Sites | Est. |
|---|---|---:|
| F1 | the setter, the guard, two walks, PRIMASK on three writers | +150..+350 (run 2's F1 linked +280) |
| E6 + E8 | G2's test moved into one helper, called from the read and the write | +40..+100 |
| W3 removal | ≈ 16 audio-out and shuffle automation cases (§2 of P6) | −150..−400 |
| W3 lane kind | one case in apply, one in restore; the lane rule in the descriptor lookup and the two formatters | +200..+400 (form (b); form (a) adds ≈ +756 of rows, run 2 measured) |
| W4 | one setter over the block; one range branch each in the AutoSave get and apply; three `sceneset` key branches and three writer cases; three keep-mask entries; stage defaults | +350..+700 |
| W5 | one function and ≈ 6 calls | +80..+150 |
| W6 routing and switch hooks | the routed read at the P4 consumers (V1); calls in the 5 switch functions and in `pat_markSceneDirty()` | +150..+450 (run 2's routing linked −32, before P4's consumers) |
| W7 | four tests or calls; mute's release moves into the shared helper | +80..+200 |
| W8 | entry (mode case, LED case) +60..+150; static block 192 (data); mirror apply +80..+150; commit range case +80..+150; one label/dtype/value-name/clamp hook +100..+250; the `gen` browse on an existing enumerated cell +100..+300; held-step map and masked write +100..+200; underline target +20..+60; Morph view source +30..+80; SEQ row branch +40..+100 | +800..+1,630 |

**C. LTO churn (Measured history):** run 2 linked +2.7 KB above its per-file code over six
steps; P4-6 linked +1,364 B for +509 B of code. Allowed: **+1,000..+2,500**.

**Totals:**

| | Low cost | High cost |
|---|---:|---|
| A (P7 part) | 2,613 | 3,113 |
| B | 1,450 | 3,830 |
| C | 1,000 | 2,500 |
| **P7 gross** | **5,063** | **9,443** |
| R-1 OD11 (run 2 measured) | −792 | −792 |
| **P7 net** | **≈ 4.3 KB** | **≈ 8.7 KB** |
| P8: the arp (A) + its registry row and field table (≈ 150) + churn 15–40 % | ≈ 2.3 KB | ≈ 2.8 KB |
| **Headroom after P8** (from 37,336 B) | **≈ 30.8 KB** | **≈ 25.9 KB** |

- **R-2** (`COLD_LAST`) and **R-3** (the survey) can only add headroom; they are not counted.
- **What would break these figures:** B assumes that every reuse in W8 holds (W8's stop
  condition). If the page needs a private owner after all, run 2 measured that design at
  ≈ +8.2 KB more. The stop condition exists so that this cannot happen without your decision.

### 9.3 CPU

- **Per sample and per block (render):** none.
- **TIM3:** one routed-bit test per track per step while no type is registered; the F1
  64-bit walk only at a master-boundary reset.
- **Foreground:** the PRIMASK sections of F1 (a few cycles per Scene-target record); no build
  runs while no type is registered.

### 9.5 How firm each part is, and the sensitivity (revision 2)

| Part | Figure | Firmness |
|---|---:|---|
| Headroom at HEAD | 37,336 B | measured (`link_budget.py`) |
| Engine | 2,613 B | measured per file (run 2's 4-lane file); not linked. Run 2's whole set was +20 % linked against per file, mostly one LTO fold |
| Arp build | 1,840 B | measured per file, but a prototype; the final build may be 30–50 % larger |
| Call sites (B) | 1.45–3.83 KB | estimated. **Precedent:** P4-3 added a per-track setting through 15 existing touch points for **+128 B linked** (`S106_P4_IMPLEMENTATION.md` §10, 711,660 → 711,788) |
| The page (part of B) | 0.8–1.6 KB | **estimated with no precedent.** P4-4's third screen cannot be separated from its recording code; run 2's page (9.9 KB) was a different design |
| LTO churn | 1.0–2.5 KB | a measured range: +128 B (P4-3), +855 B (P4-6), +2.7 KB (run 2) |

| Scenario | P7 + P8 | Headroom after P8 |
|---|---:|---:|
| §9.2 as stated | 6.6–11.5 KB | 26–31 KB |
| B and churn 1.5× low (P4's ratio) | ≈ 8–14.6 KB | ≈ 23–29 KB |
| and the page 3× low | ≈ 10–17.9 KB | ≈ 19–27 KB |
| the page needs run 2's design after all | ≈ 15–20 KB | ≈ 17–22 KB |

The defensible statement is **≈ 19–31 KB after the arp**. Where it lands depends mostly on
the page, which P7-1b measures before scheduling.

### 9.4 Why revision 1's figures are not used (the estimate record)

| Estimate | Figure | Measured | Ratio |
|---|---|---|---|
| P1: the whole generator | +9..12 KB | run 1: +22,332 B linked | ≈ 2× |
| P4: sus/leg/rel | +2.25..3.85 KB | +4,496 B linked | ≈ 1.5× |
| P4-6: the F1/F3 fix | +100..200 B | +1,364 B linked (+509 B of code) | ≈ 9× |
| P7 revision 1 | +6.5..9.5 KB | — | reasoned, not derived |

- The earlier figures priced intentions. Run 2's page shows where they went wrong: it was
  priced as features, but built as copies of existing mechanisms (§2).
- Revision 2 prices only what is measured (A) or counted per call site (B), and it carries
  churn as a measured range (C). The step lines (§6) are set from the upper bounds, so a
  reuse that does not hold shows up as a stop at its own step, not at the end.

---

## 10. P6 steps mapped onto P7 and P8

| P6 step | P7 | P8 (the feature) |
|---|---|---|
| P6-0 baseline, OD11, F2, E6, E8 | P7-0, P7-1, P7-2 | — |
| P6-1 F1 | P7-2 | — |
| P6-2 targets | P7-3 | the arp's field table makes its lanes pickable |
| P6-3 Scene data, AutoSave, RE5 | P7-4 | — |
| P6-4 engine core and routing | P7-5 | the build budget constant from the arp's measurement |
| P6-5 the arp | `tst` only (host) | registry row, fields, `build()`, value names, flags `LEGATO_INPUT` and `SUSTAIN_ON` |
| P6-6 the page | P7-7 (machinery, entry) | `arp` in the browse; its labels come from the table |
| P6-7 V6, V8 | P7-6 (hooks on flags) | set by the arp's flags |
| Hardware test | §8 (identity) | P6 §7.3 (the arp) |

---

## 11. Process

- **The deep dive:**
  - re-checks every Code item of §2 and of P6 §1 against its base;
  - completes the RE5 writer list and the 42 descriptor callers (PQ2);
  - runs R-1/R-2 as linked trials and produces R-3's table;
  - prices §9.2 with per-file no-LTO prototypes where cheap;
  - brings back any departure before scheduling.
- **The schedule** follows `S106_P1_IMPLEMENTATION.md` revision 2's form: entries with file and
  line, anchors, complete new code, extraction commands and break proofs; per step, the line,
  the RAM rows and the expected body changes.
- **Notes and measurements** go in `S106_P7_NOTES.md`, never in the schedule (L18).
- **A step-line overrun stops the work** until you answer.

---

## 12. Risks and ambiguities

### 12.1 Risks

- **R1 Groundwork without its user.** P7 builds mechanisms whose only firmware user arrives in
  P8. A design fault in RE3/RE4 or the registry might show only when the arp's build and page
  land. `tst` exercises every path on the host, but only `off` is on the device. PQ1's
  device-visible page reduces this for the menu.
- **R2 RAM is allocated early.** 3,696 B of store sits unused on the device until P8 (PQ7).
- **R3 AutoSave v4 in P7.** The first boot after P7 rejects the v3 record, so unsaved live
  state is lost once.
- **R4 Synthesised descriptors (PQ2 (b)).** A caller that keeps a lane descriptor pointer
  across a second lookup would read the second lane's data. The dive must clear all 42
  callers; HP3 cannot prove a caller's lifetime.
- **R5 `COLD_LAST` moves shift LTO partitions.** They can change the mixer or TIM3 body by
  layout alone (L12). C5 keeps a move only with the hot bodies unchanged or explained.
- **R6 The F1 PRIMASK sections** sit in the automation drain, which runs per render pass. They
  are a few cycles per Scene-target record, in the main loop, not in the render.
- **R7 Removing D1's automation early.** Stored `ou`/`shu` step automation on your cards stops
  acting at P7-3, and becomes lane automation at P8 for tracks whose type uses that lane (P6
  §13 R5). Clear it before P8.
- **R8 R-3 refactors touch working storage and menu code.** They are proposed, not applied
  (PQ4). Storage paths carry the Load/Save watchdog and AutoSave mandates.
- **R9 The E3 capture** must never block a core function (S099 P3 §0) and must not exist in a
  logging-off build.
- **R10 The flash figures depend on reuse holding** (§9.2 B). The two measured parts (engine
  2,613 B, arp 1,840 B) are firm. The call-site figures hold only if each named reuse works.
  The step lines catch a failed reuse at its own step.

### 12.2 Ambiguities (readings this plan takes)

- **A1 "Recommendations accepted"** is read as P6 §15 A and B as recommended, plus the F1
  additions (the guard, the casts and the PRIMASK sections).
- **A2 "Ready and testable before the feature drops in"** is read as: every mechanism has host
  tests through `tst`, and the device shows identity. It does not mean that a generator plays
  on the device before P8.
- **A3 "Compact where possible"** is read as: no DSP change (C6), and storage/menu refactors
  only with your approval (PQ4). `noinline` and `COLD_LAST` trials that are measured smaller
  are applied without asking.
- **A4 "Other features like additional effects"** is read as a design constraint (C8), not a
  P7 migration. The Effect page and Effect Scene bytes are not moved.

---

## 13. Open questions (needed before the deep dive)

Each has a recommendation, so "as recommended, except …" is a complete answer.

| # | Question | Recommendation |
|---|---|---|
| PQ1 | Should the Generator page entry land in P7, showing `gen` = `off` only, so the page machinery can be checked on the device before the arp (P2 L11: `off` is a working option)? | Yes |
| PQ2 | Lane target rows: (a) 35 static rows (≈ +756 B of rows, run 2 measured, plus names); (b) synthesised from the index rule (Est. +200..400 B, +24 B RAM), kept only if the dive clears the 42 callers | (b), falling back to (a) |
| PQ3 | (Revision 2) Drop the generic Scene parameter table (RE1): the generator arrays use the existing Scene helpers through one setter over the contiguous block, and no existing field moves (W4) | Yes |
| PQ4 | R-3 survey: apply `noinline` and `COLD_LAST` trials that measure smaller without asking; bring any refactor of storage or menu code back as a candidate | Yes |
| PQ5 | A host-only test type `tst` (identity + transpose), never compiled into firmware | Yes |
| PQ6 | Flash: §6's lines (the §9.2 upper bounds + 25 %), ending at +8,700 B linked from the recovered base, with a stop and a per-symbol report at any overrun | Approve, or set your own |
| PQ7 | Allocate the store (3,696 B) in P7, before a firmware type uses it, so routing and the inert gate run on the real layout | Yes |
| PQ8 | E3: a DEV-only fault capture in backup SRAM (224 B, not SRAM1; nothing in a logging-off build) | Approve |
| PQ9 | V6 and V9 as registry flags (`GEN_F_LEGATO_INPUT`, `GEN_F_SUSTAIN_ON`) rather than arp-specific tests | Yes |
| PQ10 | Mute's hold release moves into the shared `seq_releaseTrackHolds()` (behaviour identical; covered by HP8 and the P4 laws) | Yes |
| PQ11 | W8's reuse rule: the page uses only the existing cell, held-step, underline, Morph-view and SEQ-row paths, with at most one hook or range case per path. Any need for a private cell kind, a copied family or a new dispatcher intercept stops the work and comes back to you priced | Yes |
| PQ12 | Run the page spike (P7-1b) in a scratch worktree before the schedule is written, and reset W8's figure and the P7 lines from its linked measurement | Yes |

---

## 14. Statements made out of date (for you to act on)

**After P7:**
- `MEMORY.md` §Sequencer/Timing "Per-track timing (S078)": shuffle is no longer
  step-automatable. Audio out likewise.
- `MENU_UI_SPEC.md`: SHIFT+MODE STEP opens the Generator page (`:440`, `:556`); `SOM_PAGE`
  renamed; MODE3 blinks in mode 6 (if PQ1).
- `PATTERN_DYNAMIC_STACK.md` §6.x: the 64-bit Scene automation mask, its setter and its
  PRIMASK rule; the routed read and the `ato` gate.
- `MODULE_INTERCHANGE_SPEC.md`: `GeneratorEngine` and its registry; `scene_settingsReplaced()`;
  `scene_setGenByte()`; `seq_releaseTrackHolds()`; `instrumentManager_descriptorOwnedBySlot()`.
- `FILESYSTEM_SPEC.md` / `STORAGE_SRAM_MANIFEST.md`: AutoSave v4 (Effect at 192, 448 B); the
  `sceneset` keys `gen_type`, `gen_lane`, `gen_lane_morph`; the RAM rows; the stage cache
  2,122 B.
- `DEV_MODES.md`: the E3 fault capture.
- `MEMORY.md` flash, ITCM and `COLD_LAST` statements, with P7's measured figures.

**Still owed from P4/P5:** `S106_P6_GENERATOR_MENU_ARP.md` §14's second list.
