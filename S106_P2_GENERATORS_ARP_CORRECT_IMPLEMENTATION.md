# S106 P2 — Generators and the Arpeggiator: the corrected plan

**Date:** 2026-11-29. **Branch:** `dev-ph7-alkaline`. **Base:** `adfdb720` (source
identical to `1d2e42ca`). Both earlier implementations are reverted.
**Status:** plan. No code. A new session does the code deep dive against this plan and
writes the schedule. This plan does not repeat the P1 schedule; it says what to build,
what to reuse, what to generalise, and what went wrong twice.
**Replaces:** `S106_P1_IMPLEMENTATION.md` as the thing to implement. The behaviour
design of `S106_P1_GENERATORS_PLAN.md` (revision 5) stays in force, except where §2
changes it.
**Moved out:** the step specials `leg` / `sus` / `l+s` and the Colloid legato/sustain
behaviour. They are now `DRAFT_SEQ_SUS_LEGATO_SPECIAL_VALS.md`, for a later phase.
**Evidence:** `S106_P1x_FAILED_IMPLEMENTATION.md` (the first run) and
`S106_P1_IMPLEMENTATION.md` §13–§14 (the second run, stopped after step 6).

**Labels:**
- **Code:** read from the tree, with a location. Line numbers are for the base `adfdb720`.
- **Measured:** taken from a build of the tree, with the method.
- **Est.:** an estimate, with its basis.
- **Verify:** a statement the deep dive must check before scheduling.

---

## 0. Summary

- **Goal:** a per-track generator that reads the track's Pattern and settings and writes
  a RAM output pattern that TIM3 plays. The first type is the Arpeggiator.
- **The core is small.** The engine (store, rebuild, service, routed read) measured
  +2,609 B in run 2 (no LTO), and the sequencer routing +344 B. Almost everything else
  either should come from existing code, or is a plain feature cost (the arp's build,
  live MIDI, commit).
- **Both runs were large because the plan copied per-instance patterns** instead of
  reusing or generalising existing mechanisms:
  - a hand-written setter, AutoSave branch and `sceneset` branch for every Scene byte;
  - a new automation kind with its own overlay store;
  - a private menu cell owner modelled on the Effect page;
  - a duplicate held-step overlay family (`gn_*`) for packed fields.
- **P2 rule:** every requirement first names the existing mechanism that does it. Where
  the existing mechanism is a per-instance pattern, it is **generalised into a reusable
  element** (§4), and the generators are its first new user. New code is written only
  where nothing exists.
- **Reusable elements to design in the deep dive** (§4):
  - **RE1:** a table-driven Scene parameter store (setter, getter, AutoSave cell,
    `sceneset` key, fan-out, copy, change notification);
  - **RE2:** a generic Scene-byte automation target (drain, overlay, restore, effective
    read, Morph);
  - **RE3:** packed sub-field parameters (one target, several fields), following
    Tetrakt `lon`;
  - **RE4:** registry- or condition-driven menu pages built from ordinary cells;
  - **RE5:** a "Scene settings replaced" notification covering every bulk writer;
  - **RE6:** a commit as a copy/clear job fed from a virtual source.
- **Out of scope:** `leg`/`sus`/`l+s` (draft), polyphonic arp, Euklid/SOM.

---

## 1. What the two failures exposed

### 1.1 Facts (measured)

| | Run 1 (all 10 steps) | Run 2 (steps 0–6, stopped) |
|---|---:|---:|
| Flash vs base (LTO link) | +22,332 B | +15,884 B |
| Flash vs base (per file, no LTO, `.text` + `.rodata`, `-O2`) | not measured | +13,208 B |
| RAM (`.bss` + `.data`) | +5,584 B | +5,432 B |
| Host tests for the new code | 1 of 9, and it tested its own copy | 5 of 5 due, real, breaks caught |
| Behaviour defects found afterwards | 5 (F-B1..F-B5) | 0 in steps 1–6; 1 staging defect |

Run 2, per file (no LTO, steps 1–6):

| File | Δ bytes |
|---|---:|
| `menuGenerator.c` | +3,671 |
| `menu.c` | +2,649 |
| `GeneratorEngine.c` | +2,609 |
| `SceneData.c` | +1,112 |
| `SceneModTargets.c` | +1,080 |
| `MidiLearn.c` | +584 |
| `sequencer.c` | +344 |
| `Autosave.c` | +252 |
| `storageTypes.c` | +204 |
| `copyClearService.c` | +160 |
| `filesystem.c` | +135 |
| 8 others | +408 |

Function level (no LTO): the five Scene generator setters cost 128–140 B each.
`menuGenerator_paintEditView` was 804 B, `mg_commitField` 412, `gn_writeAutomationFromKnob`
444 and `gn_applyMarkers` 392. The `menu.c` dispatch hooks were `menu_parseEncoder`
+516, `menu_switchPage` +436 and `menu_parseKnobDelta` +368.

LTO added about 2.7 KB beyond the code. Most of it came from `ccCopy_runJob()` and
`ccClear_runJob()` being folded into a standalone `ccSvc_tick()` (8,852 B), with no change
to the dispatch. The run-2 implementer measured that `noinline` on the two runners
saves 792 B.

### 1.2 Lessons (binding for P2's plan, schedule and implementation)

**Design**

- **L1 — Reuse before adding.** For every requirement, the deep dive names the existing
  code that does the same job. A requirement gets new code only when the dive shows that
  nothing does it. "Morph view", "held-step editing", "underline", "Scene parameters" and
  "automation drain/restore" all already exist; P1 rebuilt variants of each.
- **L2 — Generalise per-instance patterns; never copy them.** If the existing mechanism
  is a pattern repeated per instance (one setter per Scene byte, one drain case and
  overlay store per target kind, one private cell owner per page), P2 turns it into a
  reusable element (§4). The generator is its first new user, and existing users move
  onto it where the deep dive shows it is safe (open decisions OD1/OD2).
- **L3 — Copying the nearest example multiplies size.** P1 modelled the page on the
  Effect page's private owner (`menuEffects.c`) and the held-step code on the SEQ page's
  `sa_*` family. That made the page ≈ 6.3 KB.
- **L4 — No "impossible" without checking precedents.** P1's assessment said that packed
  fields could not use the existing underline. Tetrakt `lon` disproves it: one ordinary
  descriptor row (`ROW_SELECT_ONOFF`, `TetraktParameters.c:185`, 16 named stops) packs
  four layer bits. Live record ORs layer bits into the step's automation value
  (`LiveRecord.c:1195`, `liveRec_writeHitAutomation()`, the `value | old` merge).
- **L5 — Every writer of Scene settings must notify.** A root Scene Load assigns
  `target->settings` directly (`filesystem.c:18526`) and bypasses every setter. That
  caused F-B1. P2 has one notification for all bulk writers (RE5).
- **L6 — Price each requirement before scheduling.** The P1 plan estimated 9–12 KB, and
  nobody priced the individual requirements. The P2 deep dive gives each requirement and
  each reusable element a cost: Est. with a stated basis, measured by a per-file
  no-LTO prototype where it is cheap. You choose the scope against those numbers
  (OD10).
- **L7 — Separate features do not ride along.** `leg`/`sus` was a second feature that
  touched the sequencer, Colloid, InstrumentManager, MidiNoteModes and LiveRecord. It is
  now a draft.

**Behaviour lessons that must survive into P2**

- **L8 — Silent hits.** Any input reported to live record that did not sound (every
  `MNM_ARP` key) must place no echo mark and cancel no pending trigger. Otherwise the
  arp's own note is suppressed (F-B2).
- **L9 — Slot ≠ track.** Tracks 6 and 7 (zero-based 5 and 6) share slot 5. Every
  slot-keyed structure that acts on a track must map back to both tracks (F-B3).
- **L10 — Each held step keeps its own data.** An edit applied to several held steps
  computes one field value, and writes it into each step's own stored value (F-B5). The
  generic masked write in RE3 makes this automatic.
- **L11 — No user-visible option before it works.** In run 2, until the arp existed,
  type 1 was selectable and silenced the track. A type appears in the browse only once
  it is registered (§6 staging).

**Process**

- **L12 — Gates must match the design's real cost.**
  - Flash: a budget per step from the priced plan (L6), and a total you approve.
    Run 2's +14,000 B line was below the design's measured cost and forced a stop at
    step 6 of 10.
  - Render path: hot loops exact (`elf_p4_check`, `elf_s099_check`) and the call set of
    `mixer_calcNextSampleBlock`, `TIM3_IRQHandler` and `audio_check_and_render`
    unchanged, except where a step names a change.
  - Body-size changes from layout (literal pools, stride immediates, partition moves)
    are measured, explained and reported, not treated as stops. Run 2 showed the
    mixer's +25 instructions came from layout (+10 literal words, +4 alignment nops,
    ≈ 10 more PC-relative loads, the same calls). The cause was not L-8, as both
    earlier documents claimed.
- **L13 — Tests compile firmware text.** Extracted with `tools/dsp_test/extract.py`, or
  built under a host-test include switch. Code under test is never hand-copied, and
  break proofs sed the extracted firmware text. Run 2 did this correctly for five tests;
  it is the model.
- **L14 — Logic must be extractable.** Logic that must be tested but would sit inside a
  large function (`seq_advanceTrackStep()`) goes in a small static helper, so the
  extractor can reach it.
- **L15 — Every entry builds when applied.** No entry calls a function a later step
  defines. Run 2 had to re-order T-6, T-8, T-10, T-11 and S-3 by hand (its D2/D4).
- **L16 — LTO churn is a first-class cost.**
  - After each step, compare `nm -S` symbols with the base; a large merge or split is
    reported.
  - Single-call runners that LTO folds into a caller get `noinline` when that measurably
    saves flash.
  - Cold UI sources belong in `COLD_LAST` (Makefile; the S097 P2 rule). Verify: whether
    `buttonHandler.c`, `ledHandler.c` and `MidiLearn.c` belong there; run 2 suspected
    they move the mixer's partition.
- **L17 — Appending a struct field.** Appending a field to a struct that has positional
  initialisers raises `-Wmissing-field-initializers` once per existing row (run 2: 35 in
  `SceneModTargets.c`). The schedule either initialises the field explicitly or avoids
  the append.
- **L18 — Notes outside the schedule.** Implementation notes and measurements go in
  their own file, never in the schedule. The exit report quotes every gate's numbers.

---

## 2. Requirements (carried from the P1 plan, with changes)

The P1 plan's G1–G34, G42 and G43 and its FQ decisions stand, **except**:
- **Removed (to the draft):** G35–G41, FQ6–FQ8, plan §7, the roll values 10..12, and the
  P1 schedule's K and L entries.
- **G27 / FQ9 (the arp reads `leg`/`sus` inputs to keep its position):** no input value
  exists until the draft lands. In P2 every input step restarts the sequence position.
  The draft re-adds the rule (OD8).
- **G5 / G34 (four packed 7-bit lanes per track):** they stay. The packing is forced:
  the 9-bit automation target space is full. Instruments use IDs 0..383, Scene targets
  384..447 (64) and Effects 448..511 (`EFFECT_TARGET_ID_COUNT` 64,
  `EffectTypes.h:146`). Freeing 7 shuffle rows leaves 29 Scene IDs for 56 fields, so
  packing (28 lanes) is the only fit without changing the target encoding (OD3). What
  changes is **how** packed fields are handled: through RE3, not through private code.
- **The page (G12, G13, G29, G32, plan §5):** the behaviour stays. The implementation
  goes through RE4 and ordinary cells (OD4).

Everything else in the P1 plan stands, including:
- §3 data model (91 B per Scene);
- §3.2 the store (3,696 B);
- §4.2–§4.5 the engine, service and routing;
- §5.5 commit;
- §6 the arp, with G27 as above;
- §8 RAM;
- §10 F1, the 64-bit restore mask, which is a defect fix independent of the generators.

---

## 3. Architecture (the pieces, and which already exist)

| Piece | Exists? | P2 action |
|---|---|---|
| Generator store, rebuild, service, routed TIM3 read (`seq_stepRead()`), `ato` gate | no | new core (P1 G-2/R-1 design; run 2's step 4–5 code was correct) |
| Arp build, field descriptors, live arp | no | new (P1 A-3 design, minus the leg/sus input rule) |
| Scene bytes for generator settings | the **storage** exists (Scene settings, AutoSave cells, `sceneset`); the **access** is per-field code | RE1 |
| Notification on Scene setting changes | per setter only; bulk writers bypass it | RE5 |
| Step automation of lanes, overlay, restore, Morph | exists per target kind (length, scale, audio-out, FX send, slot-6 decay), each with its own case and store | RE2 |
| Packed fields in one target, their cells, underline, held-step, Learn | exists for Tetrakt `lon` (`ROW_SELECT_ONOFF`) | RE3, generalising the `lon` model to multi-bit fields |
| Generator page | pages exist; type-driven cell lists exist only in `menuEffects.c`'s private owner | RE4 |
| Held-step overlay, underline search, Morph view (SHIFT) | exist (`va_*`, `sa_*`, the presence search, the Morph views) | reuse through RE3/RE4, with no `gn_*` family |
| MIDI Learn of a field | Learn rows exist per target | RE3 adds a field mask; no new file grammar if avoidable (Verify) |
| `MNM_ARP` note mode and held set | the paraphonic group pool exists (`MidiNoteModes.c`) | reuse the pool; new mode logic only |
| Echo-mark suppression for silent hits | no | small change in `liveRec_commitHit()` (L8) |
| Commit (rewrite the Pattern from the store) | the paste executor exists (`ccSvc_runPatternPaste()`, `copyClearService.c:665`, CHECK/PLACE with all-or-nothing pool accounting) | RE6 |

---

## 4. Reusable elements (to design in the deep dive)

Each element gets, in the deep dive:
- its interface;
- its existing users, and whether they migrate (an OD);
- its cost, as Est. or a prototype measurement;
- its tests (L13).

### RE1 — Table-driven Scene parameter store

- **Today (Code, Verify the details):** each Scene byte has a hand-written change-aware
  setter that calls `scene_storeParameterByte()` with its AutoSave cell, a getter, a
  branch in `autosave_getSceneParameter()`'s if-chain, a call in
  `autosave_applyScenePayload()`, a `sceneset.scg` writer line
  (`filesystem_nextScenesetLine()`) and a parser branch (`storageTypes.c`). This is the
  AutoSave extension rule (`SceneData.h:290`). Run 2: five generator setters at
  128–140 B each, `SceneData.c` +1,112 B, `Autosave.c` +252, `storageTypes.c` +204.
- **Element:** one descriptor table of Scene parameter groups:
  `{ settings offset, count, AutoSave cell base, sceneset key, clamp/range, flags
  (fan-out, keep-mask field, copy), notify callback }`. One generic setter/getter pair,
  one table-driven AutoSave getter/apply range, one table-driven `sceneset` writer and
  parser for array keys.
- **Examine:**
  - which existing setters have side effects that cannot be a table row (bus-compressor
    apply, audio-out routing apply, chain fields, Morph amounts);
  - whether the keep-mask macro (`PRESET_TRACK_SETTINGS_FIELDS`, `presetManager.c:3554`) and
    `scene_commitSettings()` can iterate the table.
- **Open:** OD1 (migrate existing fields, or new fields only).

### RE2 — Generic Scene-byte automation target

- **Today (Code):** `seq_applySceneAutomation()` (`sequencer.c:4090`) switches on target
  kind. Each kind has its own overlay owner (`presetMorph_setTrackParamStepOverride()`
  for length/scale; the Preset audio-out and FX-send overrides; the slot-6 decay), its
  own restore in `seq_restoreAllSceneAutomation()`, and its own effective-value getter.
- **Element:** a kind `SCENE_BYTE` whose descriptor names an RE1 parameter (group,
  index), plus its Morph endpoint. One overlay array, one restore, one dirty bit per
  target (the 64-bit mask, F1), and one "effective value" reader:
  overlay ? overlay : Morph(Normal, Morph endpoint, amount). For a packed byte, Morph is
  field-wise, by RE3's field descriptors. A change notifies the parameter's owner
  (`gen_*` for lanes).
- **Examine:**
  - whether length and scale can move onto it without changing TIM3 timing (S078: timing
    is read only from `seq_effectiveTrack*[]`);
  - whether the R12 menu-edit suppression (`seq_clearSceneAutomationBit()`) generalises
    unchanged;
  - the RAM of one overlay byte per Scene-byte target, against today's per-kind stores.
- **Open:** OD2 (migrate existing kinds, or lanes only).

### RE3 — Packed sub-field parameters (generalising Tetrakt `lon`)

- **Today (Code):** `lon` is one `ROW_SELECT_ONOFF` descriptor row with a 16-name value
  list (`ONOFF_TAG_TKT_LAYERS`, `menu_onoffTagNames()` at `menu.c:12866–12875`). The
  menu, underline, held-step editing and Learn all treat it as one target. Live record
  merges layer bits into the stored step value (`value | old`).
- **Element:** a field descriptor `{ target, parts (lane, shift, bits) ×1–2, count,
  names/numbers, ordered/zero-off flags }`, which the existing machinery understands at
  four points:
  - a cell of kind "field of target T" shows and edits only its bits (read-modify-write);
  - the held-step write is a **masked write**: each held step's own stored value
    (else the effective value), with the field's bits replaced (L10);
  - the underline and presence search use the field's target ID(s), unchanged;
  - a Learn row carries a field reference, and a CC writes the field scaled to its range
    as a menu edit.

  Field-wise Morph (P1 plan §4.3) uses the same descriptors.
- **Examine:**
  - how `lon` flows through `va_resolveHeldValue()`, the held-step write, the underline
    search and Learn;
  - where a mask parameter can be added once, instead of per caller;
  - whether a split field (`in3`, `vel`: two lanes) fits, or whether OD5's re-packing
    removes split fields.
- **Open:** OD5 (packing layout: keep the P1 layout with split fields, or re-pack so no
  field spans two lanes).

### RE4 — Registry- or condition-driven pages from ordinary cells

- **Today (Code, Verify):**
  - static pages are tables of cells in `menuPages.h`, laid out in two four-cell halves
    per SELECT;
  - the Effect page is a private delegated owner (`menuEffects.c`, `MENU_CELL_EFFECT`)
    with its own browse, view and screen machinery;
  - P1 copied that owner model as `MENU_CELL_GENERATOR`, which cost ≈ 6.3 KB with its
    hooks.
- **Element:** a page whose cell list comes from a type registry (or from per-cell
  visibility conditions), and whose cells are ordinary cells:
  - Scene-setting cells (RE1);
  - field cells (RE3);
  - a type-browse cell;
  - an action cell (`cmt`, the Load/Save `OK` idiom).

  The generic dtype/name/edit-view paths draw and edit them. No new dispatcher branches
  per page.
- **Examine:**
  - whether `menuEffects.c` can become the first user of the generic mechanism (it would
    shrink), or only shares its ideas;
  - how Scene-setting cells resolve today (`menu.c:5558–5620`, P1 SD2);
  - whether the Morph view (SHIFT) and the SEQ output row (G29) need anything beyond a
    page flag.
- **Open:** OD4.

### RE5 — "Scene settings replaced" notification

- **Today (Code):** individual setters notify their owners, but bulk writers do not:
  - Scene Load (`filesystem.c:18526`);
  - the boot reader (`filesystem.c:32338`);
  - the Scene 17 copy (`presetManager.c`);
  - copy/clear through `scene_commitSettings()`, which does call setters;
  - the AutoSave apply, which calls setters.
- **Element:** one function every bulk writer calls after replacing a Scene's settings.
  It tells each registered owner (the generator engine today, and later any RE1 owner)
  that Scene s changed wholesale. For the engine it refreshes the masks and requests a
  rebuild of every track that plays s. P1's dirty-loop fix in G-2 is then a fallback,
  not the mechanism.
- **Examine:** the complete list of `settings` writers (`grep "->settings ="`,
  `"settings = "`, `memcpy` of `scene_settings_t`).

### RE6 — Commit as a copy/clear job with a virtual source

- **Today (Code):** the paste executor (`ccSvc_runPatternPaste()`) does CLAIM, CHECK
  (all-or-nothing pool accounting) and PLACE per step. P1 wrote a near-duplicate
  executor (`ccSvc_runGeneratorCommit()`, 588 B LTO) and a block builder
  (`gen_commitBuildStep()`, 748 B LTO).
- **Element:** the paste executor takes a step-block *provider* (source Pattern, or
  generator store), so commit is a paste job whose provider is the generator. The P1
  commit rules (G31, G42, G43, FQ2, FQ4) become provider rules plus a FINISH hook.
- **Examine:** whether the paste executor's per-step path can call a provider without
  changing its loop gates or timing; the freeze rule (P1 SD10).
- **Open:** OD7 (commit in P2, or deferred).

---

## 5. What stays new code (Est., basis: run 1's and run 2's symbols and files)

| Item | Est. (no LTO) | Basis |
|---|---:|---|
| Engine: store, rebuild, service, routing, `ato` gate | ≈ 3.0 KB | run 2 measured 2,609 + 344 |
| Arp build, field table, Morph hooks | ≈ 1.5–2 KB | run 1 LTO symbols: `arp_build` 680, `arp_velocity` 288, `arp_offsetAt` 94, `arp_decode` 116, the field table |
| Live arp and `MNM_ARP` | ≈ 1.5 KB | run 1 LTO: `midiNoteMode_arpPublish` 636, `arpOn`/`arpOff`, `arp_liveSet`/`liveStep` |
| Silent-hit echo rule (L8) | < 100 B | one test in `liveRec_commitHit()` |
| RE1–RE6 | **unknown** | priced in the deep dive (L6). Each may shrink existing code if users migrate |
| The 28 lane rows of the target table | ≈ 0.8 KB, data | run 2 measured 756 B (`param` made every row 24 → 28 B; L17) |

The deep dive replaces this table with priced figures before scheduling.

---

## 6. Staging and order (for the schedule to refine)

The order makes every step build (L15), and makes every user-visible piece work when it
appears (L11):

1. **F1**, the 64-bit restore mask. Independent; keep the P1 F-1..F-7 entries and test.
2. **RE1**, with its existing users if OD1 says so. Then the generator Scene groups as
   its first new rows, and their AutoSave and `sceneset` entries.
3. **RE5**.
4. **Scene targets:** shuffle out, 28 lanes in, as **RE2** targets.
5. **Engine core** (store, service, rebuild, switch hooks, routed read, `ato` gate) with
   **no type registered**. The type browse must not offer unregistered types.
6. **The arp** (registry entry, build, fields through RE3, Morph). From here the page can
   show `arp`.
7. **RE3 and RE4**, then the **Generator page** on them. This is the first step with
   device checks.
8. **Live arp** (`MNM_ARP`), with the silent-hit rule L8 and the slot/track rule L9.
9. **RE6** and commit (if OD7 keeps it in P2).

Each step has its host tests (L13). The schedule gives each step a flash budget from the
priced plan (L6, L12).

---

## 7. Open decisions for you

| # | Decision | Notes |
|---|---|---|
| OD1 | **RE1 scope:** migrate every existing Scene byte onto the table now, or use it only for new fields | Migration should shrink `SceneData.c`/`Autosave.c`/`storageTypes.c`. It touches AutoSave and `sceneset` for every field (no backward compatibility is the standing rule, so formats may move). Riskier, smaller. |
| OD2 | **RE2 scope:** move length/scale/audio-out/FX-send onto the generic Scene-byte target, or lanes only | Length/scale sit on the timing path (S078); a move must keep TIM3 identical |
| OD3 | **Target space:** keep packing (28 lanes in the 64-ID Scene block), or widen the automation target encoding (a Pattern format change) so each field is its own target | Recommendation: keep packing; RE3 makes it cheap |
| OD4 | **Page mechanism:** a generic registry/condition page (RE4) that `menuEffects.c` also moves onto, or one that only the Generator page uses | Moving the Effect page shrinks it and proves the mechanism; it is more work |
| OD5 | **Packing layout:** keep the P1 layout (`in3`, `vel` split across lanes), or re-pack so no field spans two lanes | Re-packing simplifies RE3 (single-part fields) but changes G34; it needs a layout that still fits 28 bits in 4 × 7 |
| OD6 | **Live MIDI arp (G20) in P2**, or a later phase | Est. ≈ 1.5 KB; depends on L8/L9 |
| OD7 | **Commit (G31) in P2**, or a later phase | Cost depends on RE6 |
| OD8 | **G27 (leg/sus inputs keep the arp position)** returns with the draft, not in P2 | Confirm |
| OD9 | **Field MIDI Learn (G33):** a field reference in the existing Learn row (RE3), or no Learn for generator fields in P2 | The P1 file token `scn,<lane>,<type>:<field>` added 328 B of writer/parser |
| OD10 | **Flash budget** for P2 in total, and per step | Set after the deep dive prices RE1–RE6 (L6) |
| OD11 | **`noinline` on `ccCopy_runJob()`/`ccClear_runJob()`** now (run 2 measured −792 B), independent of the generators | Pure LTO fix; it could land first |
| OD12 | **Carried P1 schedule decisions:** SD2 (settings shown for the active Scene), SD3 (`shu` loses Learn/NRPN), SD5 (live erase acts on the Pattern), SD6 (no raw lane MIDI writes), SD9 (`clear track` keeps the generator), SD10 (freeze during commit), SD11 (tracks 6/7 share a held group), SD13 (stage cache +88 B), SD14 (silent hits), SD15 (commit refusal shows `--`). Re-confirm or re-open each | SD1 (page layout) depends on OD4. SD4 holds. SD7, SD8 and SD12 move to the draft; SD12 was wrong (L12) |

## 8. Items that need examination before they can be reusable

- **E1 (RE1):** every Scene setter and its side effects; which can be table rows; the
  AutoSave cell map; the keep-mask macros; `scene_commitSettings()`.
- **E2 (RE5):** every writer of `scene_t.settings`, listed with file and line.
- **E3 (RE2):** every Scene target kind's overlay store, restore and effective getter;
  their contexts (TIM3 or foreground); R12 behaviour.
- **E4 (RE3):** the `lon` path end to end:
  - descriptor → cell → edit;
  - held-step resolve and write;
  - underline search;
  - Learn capture, apply and file;
  - Morph;
  - live-record merge.

  Find the one place each needs a field mask.
- **E5 (RE4):** `menuPages.h` static page tables, `menuEffects.c`'s owner, and how
  Scene-setting cells resolve. Find the smallest generic form of "the cell list depends
  on a type".
- **E6 (RE6):** the paste executor's CHECK/PLACE loop, the swap block, and the trigger
  modes. Find where a provider slots in.
- **E7 (LTO):** which sources belong in `COLD_LAST`; whether the mixer and TIM3 bodies
  return to base when the UI sources move; the `ccSvc_tick` merge.
- **E8 (target table):** the `param` field append and its warnings (L17). Can the lane
  ride in an existing descriptor field instead of a new one?
- **E9 (MidiNoteModes):** reuse the paraphonic group pool for `MNM_ARP`; map slot →
  tracks for slot 5 (L9).
- **E10 (shuffle removal):** every shuffle target user (P1 T-9..T-12) and the
  MIDI Learn/NRPN loss (SD3).

## 9. Process for the next session

- **The deep dive answers §4 and §8 with code locations, and prices §5 and RE1–RE6.**
  It brings back the OD table with a recommendation and a cost for each, before any
  schedule is written.
- **The schedule** follows P1 revision 2's form: entries with file and line, anchors,
  complete code where new, host tests with extraction commands and break proofs. It
  states, per step, the flash budget, the RAM rows, and the expected body changes with
  their causes (L12).
- **The implementer** follows the P1 revision-2 §0.7 rules R1–R4 and R6–R8 unchanged.
  The flash rule R5 is replaced by the per-step budgets.
- **Statements made out of date** are listed for you, as in P1 §11/§12. No step edits
  `MEMORY.md` or `knowledge_files/`.
