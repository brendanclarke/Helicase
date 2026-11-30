# S106 P8 — Generators and the arpeggiator: completion plan

**Date:** 2026-11-30. **Branch:** `dev-ph7-alkaline`.
**Base:** the P7 working tree as assessed and fixed in `S106_P7_IMPLEMENTATION.md` §14–§15
(uncommitted on `272b0384` when this plan was written; whatever commit you make of it is the
dive's base).
**Status:** plan, expanded 2026-11-30 (no code). The expansion checked the plan against the
tree, closed the Verify items it could, and added what it found: W6 (§6.3), the reworked W4
(§5), the arp's exact rules (§3.4), new risks (§15 R11–R18) and new questions (§17,
Q12–Q28). **Your answers (2026-11-30) are folded in** (§18 lists them): the Generator-mode
SEQ/SELECT/BAR behaviour (Q3), `Arpegitr` (Q10), the freeze (Q11), per-type `ato` and defaults
(Q12), new directions and velocity patterns (Q22–Q24); every other question as recommended.
Next: the deep dive, then the schedule.

**What this document is:**
- the last phase of the generator feature. P7 built every type-agnostic mechanism and shipped
  `off` alone. P8 adds the first type, the arpeggiator, and finishes the paths P7 left for it;
- the single carry-over list. Every item still open from P6, P7 and P5 is listed here (§14), in
  scope or not, so nothing is lost between sessions.

**Reference documents (read these first, in this order):**
1. `S106_P6_GENERATOR_MENU_ARP.md`: the behaviour. **§3.3 (field values) and §4 (arp
   behaviour) are binding for P8**, with AQ1–AQ15 accepted as recommended. Its §3.2 three-screen
   layout is superseded by P7 SD8.
2. `S106_P7_GENERATORS_PRE-IMP.md`: the reuse rules (C1–C8), the measured flash basis (§9.2),
   the P6→P7/P8 map (§10).
3. `S106_P7_IMPLEMENTATION.md`: what was built (§1–§8), the SD decisions (§0.4), the log (§13),
   the assessment (§14) and the device result (§15).

**Labels:**
- **Code:** read from the tree for this plan, with a location. Line numbers are as of this
  plan; the dive re-anchors them.
- **Measured:** taken from a build or a probe, with the method.
- **Verify:** for the deep dive.
- **(Dn), (AQn), (SDn), (Vn), (Gn):** a decision or rule from an earlier S106 document.

**Binding rules that apply** (`MEMORY.md`, P6, P7):
- RAM growth needs your sign-off;
- no per-sample DSP cost increase, and per-block work counts;
- the TIM3 order and the step-reset rule do not change; timing is read only from
  `seq_effectiveTrack*[]`; the Pattern region is never written from Morph or automation (S078);
- automation priority is unchanged: step automation, then menu edit; a MIDI write is a menu edit;
- Scene switch = per-track identity (S098 P1);
- no backward compatibility;
- no 1 ms blocking in the main loop or in any ISR at priority ≤ 4;
- diagnostics never take priority over core functions (S099 P3 §0);
- **reuse first:** a new path reuses an existing mechanism, and flash is priced at the call
  site, never by comparison with the existing function it should reuse (P7 C1);
- **a quoted flash figure is a measurement** (a linked build, or a per-file prototype compiled
  with the firmware flags), never an estimate by analogy;
- no file is created unless you name it (§16 Q1 names the ones this plan proposes);
- **new (P7 §15.4):** any change to the AutoSave format, the `sceneset` keys or the Scene target
  IDs is announced to you **before** you flash, with what is lost;
- no plan, schedule or implementation step edits `MEMORY.md` or `knowledge_files/`. §14.4 lists
  the statements made out of date.

---

## 0. Summary

- **What you get at the end of P8:**
  - `arp` in the Generator page's `gen` browse. Choosing it shows seven fields (`in1` `in2` `in3`
    `oct` `dir` `vel` `nln`) and `ato`, and switches the track's sustain mode on (V9).
  - The track plays the arp built from its Pattern: `sus`/`s-l` … `rel` spans arpeggiate, other
    inputs play one note (P6 §4).
  - The fields are automatable per step through held SEQ buttons on the Generator page, with the
    underline and the Morph view (SD11 wiring, §5).
  - Generator mode's SEQ, SELECT and BAR rows work as in STEP mode, except that the SEQ row is
    read-only and shows the arp's output (Q3, §5).
- **What already exists and needs no new mechanism** (P7, Code): the registry and its flags, the
  field descriptors and the generic Morph, the store, the routed read, the rebuild triggers and
  the budgeted switch-time build, the page with its browse and labels from the table, the V6/V8/
  V9/V10 hooks keyed to type flags, the lane targets, the SEQ output row.
- **What P8 must add:**
  1. **the arp type** (§3): one registry row, one field table, value names, flags, and one
     `build()` function;
  2. **the GEN_LANE value reads** (§6.1): the two `default: 0` arms that would seed and stamp
     lane automation with 0;
  3. **the copy retarget rule for lanes** (§6.2);
  4. **held-step field editing on the Generator page** (§5, SD11);
  5. **the build budget constant** from a measured build (§7);
  6. **the device test** (§9);
  7. **(expansion) the Generator-page field → lane-target arm** (W6, §6.3). Without it a field
     edit cannot be live-recorded, pot-cleared or erased, and W2's LATCH arm is unreachable.
- **The decisions the expansion raised are answered** (§18). The schedule can be written after
  the deep dive.
- **Later, unless you pull them in (§8):** commit (`cmt`) and the live MIDI arp.
- **Flash:** headroom 34,720 B (Measured, P7 §14.6). The `link_budget.py` warning starts at
  16,384 B, so P8's practical ceiling is **18,336 B**. The one measured P8 part, the arp build
  prototype, is **1,840 B** (P7 plan §9.2). The rest is measured in the dive (§11.2).
- **RAM:** no new static row is expected. Row R (approved ≈ 140 B, 90 B linked today) regains
  `gen_builtType`/`gen_builtLen`, which LTO dropped while nothing built (P7 §14.2): 7 + 7 B,
  so row R becomes **104 B** (Code: `GeneratorEngine.c:58`, `:60`, `uint8_t[NUM_TRACKS]`
  each). W4's search bits reuse `va_searchSceneMask` (0 B, §5). The P8-2 build confirms it.
- **Stored formats:** P8 adds no Scene byte, no `sceneset` key and no target ID (Code: the arp
  uses P7's `scene_gen_settings_t` block and the 35 lane rows). The §9 warning rule is not
  triggered: Q12's answer sets `ato` from the type at a type change; it does not change what
  a stored bit means.

---

## 1. Where the tree stands (Measured after P7 §14.6, unless marked)

### 1.1 Build and gates

| Item | Value |
|---|---|
| Flash | **718,944 / 753,664 B**, headroom **34,720 B** |
| Practical P8 ceiling (before the 16,384 B warning) | **18,336 B** |
| ITCM | 15,424 / 16,384 B |
| `text` / `data` / `bss` | 718,480 / 464 / 427,896 |
| SRAM1 `.bss` | 294,256 B (+5,172 in P7 against ≈ 5,221 approved) |
| `elf_p4_check` / `elf_s099_check` | 84/84 exact, mixer 37 equal / 0 / 0; 16/16 exact. Defaults now `baselines/s106p7/` |
| Hot bodies | `TIM3_IRQHandler` 662, `mixer_calcNextSampleBlock` 3,487, `audio_check_and_render.part.0` 1,540 instructions |
| Host suite | only `voice_control` 14 and `alkaline` AL-OD0 (known); 134 break lines caught |
| MIDI suite | PASS, both breaks caught |
| Device | P7 image ran after a card clear: "seems ok" (P7 §15). Item-by-item §11 checks not reported |

### 1.2 The engine as P8 receives it (Code, `Core/Bank/Scene/Pattern/GeneratorEngine.c/.h`)

| Element | Where | P8 use |
|---|---|---|
| `GEN_TYPE_OFF`, `GEN_TYPE_COUNT` ("S106 P8 inserts `GEN_TYPE_ARP` before this") | `.h:54–55` | `GEN_TYPE_ARP` = 1 (registry order is the stored schema; append only) |
| `GEN_BUILD_BUDGET_US` 300 | `.h:50` | set from the measured build (§7) |
| `gen_field_desc_t {name3, long8, names, lane, shift, bits, count, def, flags}`; flags `ORDERED`, `OFF_ZERO`, `SIGNED` | `.h:59–78` | the arp's field table (§3.2) |
| `gen_type_desc_t {short3, full8, fields, field_count, flags, slot_map[4], build}`; flags `PASS_WHEN_EMPTY`, `WRAPS`, `LEGATO_INPUT`, `SUSTAIN_ON` | `.h:81–106` | the arp's row (§3.1) |
| `gen_build_ctx_t {track, scene, len, lane, seed, trig, spec}` | `.h:87–95` | what `build()` receives |
| `gen_registry[]` (firmware: `off` only; host: `gen_hostRegistry[]` with `tst` under `GEN_HOST_TEST`) | `.c:81–90` | add `&gen_typeArp` |
| `gen_readInput()` (one step's root, velocity, condition, `len`, `rlt` and active bit) | `.c:255` | the build's input scan |
| `gen_relMask()` (empty steps holding `rel`, specials-bit pre-test, V2) | `.c:273` | window ends on empty steps |
| `gen_rand8(seed, k)` (repeatable, AQ5 (a)) | `.c:296` | `rnd` direction and `rnd` velocity |
| `gen_morphLanes()` (field-wise Morph from the field flags) | `.c:317` | no arp Morph code (P6 §4.5 is expressed by the flags) |
| `gen_passes()` (`PASS_WHEN_EMPTY`: every `OFF_ZERO` field 0 → play the Pattern) | `.c:403` | all intervals `off` = pass (G22) |
| `gen_rebuildTrack()` (lanes, length, pass test, `build()`, trigger image published after the specials) | `.c:425` | calls the arp build |
| `gen_buildNow()` (TIM2-budgeted) / `gen_service()` (one track per pass) | `.c:649` / `:604` | the budget (§7) |
| `gen_setType()` (lanes reset to defaults; `SUSTAIN_ON` → sustain mode on in the edited Scene, V9; hold release, V10) | `.c:680` | driven by the arp's flags |
| `gen_fieldMergeLane()`, `gen_fieldsOfTarget()`, `gen_laneInUse()` | `.c:149`, `:208`, `:225` | SD11 wiring (§5); `gen_laneInUse()` makes the arp's lanes valid targets the moment the row exists |
| `liveRec_holdNote()` V6 test on `GEN_F_LEGATO_INPUT` | `LiveRecord.c:1823–1849` | set by the flag |

### 1.3 The page as P8 receives it (Code)

- SHIFT+MODE STEP → `SELECT_MODE_GEN` (0x06) → `GENERATOR_PAGE`. Sub-page 0: `gen` + 7 field
  cells; sub-page 1: `ato` (cell 1 reserved for `cmt`) (SD8).
- `PAR_GEN_TYPE`, `PAR_GEN_FIELD0..6`, `PAR_GEN_ATO`, `PAR_GEN_COMMIT` (reserved); tagged
  `DTYPE_0B127` (tag 7 = type, 8..14 = fields, SD9).
- Values read and commit directly to the Scene (SD10): `menu_genCellValue()` `menu.c:5276`,
  `menu_genCellCommit()` `:5307`, `menu_genEditModeChanged()` `:5372`. The browse is live only
  while `menu_genBrowsing && editModeActive` (P7 A2 fix).
- The browse offers only registered types (L11), so `arp` appears when its row is added.
- The SEQ row shows `gen_outputBit()` in mode 6 (G29).
- **Not wired (SD11):** mode 6 SEQ buttons fall to `default: break;`
  (`buttonHandler.c:2623` SHIFT and `:2712` plain, pressed; `:2769` released). The `sa_*`
  held-step family is keyed to `SEQ_PAGE`.
- **SELECT and BAR as P7 left them (Code; Q3 changes SELECT in P8-3):** SELECT 1/2 pick the page's two sub-pages
  (`handleSelectButton()` `buttonHandler.c:3145–3154`, SD8), and the mode entry lights SELECT 1
  as a sub-page (`:3021–3037`). BAR1/BAR2 already move the viewed bar in mode 6 (the generic
  arm, `buttonHandler.c:4086–4089`, `:4125–4129`), and `buttonHandler_selectBar()` already treats
  mode 6 as a bar view (`selectRowShowsBar`). SHIFT+SELECT does nothing in mode 6. Q3 changes
  SELECT (§5).

---

## 2. Decisions already made

| # | Decision | Source |
|---|---|---|
| D1, D2, D3, D8 | audio out / shuffle non-automatable; no arp step-length field (the gate is `sus`/`s-l` … `rel`); `arp` turns sustain mode on; 7 fields in 5 lanes | P3, P6 §2 |
| AQ1–AQ15 | accepted as recommended (static page block; RE1 new arrays only; lanes derived from the index; layout B; `rnd` seeded from the inputs; budgeted switch-time build; no field Learn; commit and live arp later; V6 (c); V3/V4/V5; position rule; V8/V10, no release at pass ↔ non-pass; V9 edited Scene only; the field values; RAM) | P6 §15 |
| P7 PQ1–PQ11 | accepted (the P7 plan's questions) | P7 plan §13 |
| SD1–SD15 | confirmed as built (§16 Q2), except SD8's SELECT 1/2 sub-page navigation, which Q3 replaces with STEP-mode bar selection (§5) | P7 §0.4; §18 |
| P8 Q1–Q28 | answered 2026-11-30: Q3, Q10, Q11, Q12, Q22, Q23, Q24 as you stated them; the rest as recommended | §18 |

---

## 3. W1 — The arp type

### 3.1 The registry row (Code anchors: `GeneratorEngine.h:55`, `.c:81`)

| Member | Value | Basis |
|---|---|---|
| id | `GEN_TYPE_ARP` = 1, before `GEN_TYPE_COUNT` | registry order is the schema |
| `short3` / `full8` | `arp` / `Arpegitr` | Q10 |
| `fields`, `field_count` | §3.2, 7 | D8 |
| `flags` | `PASS_WHEN_EMPTY \| WRAPS \| LEGATO_INPUT \| SUSTAIN_ON \| ATO_ON` | G22; windows wrap at, and inputs are read up to, the effective length (P6 §4.1, §4.4); V6; V9; Q12 (new flag `GEN_F_ATO_ON` 0x10: the type's `ato` default) |
| `slot_map` | `{ PAT_SPECIAL_NOTE_BIT, PAT_SPECIAL_VEL_BIT, PAT_SPECIAL_FILL_BIT, PAT_SPECIAL_COND_BIT }` | P6 §6.2. Code: the names `gen_applySpecial()` decodes (`GeneratorEngine.c:668–674`) |
| `build` | `gen_arpBuild()` (§3.3) | |

**Where the code lives:** §16 Q1. Recommended: a new file
`Core/Bank/Scene/Pattern/GeneratorArp.c` (+ the `Makefile:147` source list). Each later type then
gets its own file, the engine stays type-agnostic, and the host module `gen_arp` extracts one
file.

**Registry wiring (Code):**
- `GeneratorEngine.h:54–55`: `GEN_TYPE_ARP = 1u` before `GEN_TYPE_COUNT`, and
  `extern const gen_type_desc_t gen_typeArp;` beside `gen_typeOff`.
- `GeneratorEngine.c:81–83`: `gen_registry[GEN_TYPE_COUNT] = { &gen_typeOff, &gen_typeArp }`.
- **Host registry:** the host `tst` type is also id 1 (`modules/gen_engine.c:99`). HG4 links
  `GeneratorArp.c` with its own `{ off, arp }` host registry. `gen_engine` and `menu_genfield`
  keep `{ off, tst }`, so their laws do not change (R16).

### 3.2 The field table (P6 §3.3, Code layout `gen_field_desc_t`)

| Index | `name3` | lane | shift | bits | count | def | flags | names |
|---:|---|---:|---:|---:|---:|---:|---|---|
| 0 | `in1` | 0 | 0 | 7 | 128 | 0 (`off`) | `ORDERED \| OFF_ZERO \| SIGNED` | NULL (number; 64 shows 0 = the root) |
| 1 | `in2` | 1 | 0 | 7 | 128 | 0 | the same | NULL |
| 2 | `in3` | 2 | 0 | 7 | 128 | 0 | the same | NULL |
| 3 | `oct` | 3 | 4 | 3 | 8 | 0 (`0`) | — (switches at 50 %) | `0 +1 +2 +3 -1 -2 +-1 +-2` |
| 4 | `dir` | 4 | 4 | 3 | 8 | 0 (`up`) | — | `up dn u-d out in  skp rnd shf` (Q22, Q23; §3.4) |
| 5 | `vel` | 4 | 0 | 4 | 16 | 0 (`---`, as played) | — | `--- h-l l-h hll hhl lhl hl3 tre cin zig zag rup rdn pk  rha rnd` (Q24; §3.4) |
| 6 | `nln` | 3 | 0 | 4 | 16 | 15 (`100`) | `ORDERED` | `1 2 3 5 8 12 17 23 29 37 45 54 64 75 87 100` |

- Page order is P6 §3.2's: `in1 in2 in3` then `oct dir vel nln`.
- `long8` labels are for the dive to propose (e.g. `Intrvl 1`, `Octaves `, `Directn `,
  `Velocity`, `NoteLen `).
- The Morph rules of P6 §4.5 follow from the flags with no arp code: intervals step by semitone,
  `off` on one side switches at 50 %; `nln` steps by index; `oct`, `dir`, `vel` switch at 50 %.
- **Display (Code, `gen_fieldText3()` `GeneratorEngine.c:171–201`):** 0 shows `off`; 1 shows
  `-63`; 64 (the root) shows `+ 0`; 127 shows `+63`. Every value fits three characters. The
  root reads `+ 0`, not `0`.
- **Defaults (Q12):** all intervals `off` (so a new arp passes through), `oct 0`, `nln 100`,
  `vel ---` (as played), `dir up`, `ato on`. Lanes 0–2 = 0; lane 3 = `0x0F`; lane 4 = 0; type
  byte = `0x81`. `nln 100` is one full step, which is 1/16 at the default track scale; the
  arp plays one note per track step, so `nln` follows the scale.
- **Every type change resets everything to the new type's defaults** (Q12): both lane sets (as
  P7 does) and now `ato` too (`gen_setType()` no longer keeps bit 7, §3.5).

### 3.3 The build (P6 §4, binding; AQ10, AQ11, AQ5)

`void gen_arpBuild(const gen_build_ctx_t *ctx)`: writes `ctx->spec[step][slot]` and sets
`ctx->trig` bits for steps 0..`ctx->len`−1. `gen_rebuildTrack()` publishes the triggers after
the specials (G11).

1. **Scan** steps 0..Lt−1 with `gen_readInput()`; take `gen_relMask()` for the empty-step `rel`
   positions (V2).
2. **Windows** (P6 §4.2):
   - `sus`, `s-l` input: to the first later `rel` step inclusive (active or empty); else to the
     next input exclusive; else around the loop to itself;
   - an active `rel` input ends an open window exclusive and opens its own one-step window (V3);
   - a `rel` step's condition is ignored (V4); a `rel` with no open window is ignored;
   - plain, rate, `leg` input: one step, one note;
   - windows wrap at Lt.
3. **Position** (P6 §4.3): plain and `sus` restart at 0; `leg`/`s-l` inside an open window keep
   the position, and only the root changes.
4. **Sequence** (P6 §4.4): the set intervals in `in1 in2 in3` order over the `oct` set, ordered
   by `dir` (§3.4, Q22). Positions are computed arithmetically; no buffer grows. Length ≤ 15,
   28 for `u-d`, 30 for `skp`.
5. **Output note k:** trigger; note = clamp(r + interval + 12 × octave, 0..127); velocity =
   the `vel` pattern of (v, k), at least 1; `len` = min(`nln`, the `rel` step's `len`) for the
   last note of a `sus` window, min(`nln`, the input's `len`) for a one-step window, `nln`
   otherwise (V5); condition = c at k = 0, then `lst` when c ≠ 0; `rlt` = 0.
6. **`rnd`:** `gen_rand8(seed ^ f(input step), k)`, so the same inputs give the same order
   (A4, AQ5 (a)).
7. Steps not covered, and Lt..127, stay off.

**Measured basis:** a prototype of exactly these rules, with every name table, compiled with the
firmware flags: **1,840 B** (`.text` 1,616 + `.rodata` 224; `-Os` 1,464). The prototype was a
session scratch file and is not in the tree; the dive rewrites it against the real
`gen_build_ctx_t` and re-measures it.

### 3.4 The build's exact rules (expansion; Code where marked; decided by §18)

HG4 needs every rule pinned to a law. P6 §4 left these open; §18 settles each one.

**How an output step plays (Code).** A generated step has `rlt` 0, so `seq_stepRead()`
(`sequencer.c:4024`) hands it to `seq_fireStepTrigger()` → `seq_firePlainStep()` (`:3947`):
a plain trigger (reset 1, no `SEQ_TRIG_KEY`), then `seq_lenStart(fill)`. Fill 100 opens no
window (the gate is one step); fill 1..99 opens a window of step × fill / 100 ticks. `nln` is
therefore exactly the stored `len`, with no new playback code. `lst` is condition **26**
(`seq_conditionEval()` `:3633–3637`); it reads and writes `seq_trackLastConditionFired[]`, so
the chain from k = 0 is exact.

**Windows (Q20).** Walking forward from a `sus`/`s-l` input (wrapping at Lt), the window ends at
the **first** of:
- an input step (any active step, an active `rel` included): exclusive;
- an empty step in `gen_relMask()`: inclusive;
- the input itself after a full loop.

Windows never overlap. P6 §4.2's "`rel` inclusive; else the next input" reads as a priority
order, which would let a `sus` window run through later inputs to a far `rel`. This plan reads
it as the first event, which is what recording produces (P3 §3.7 R2/R3c: an overlapping note
writes `s-l` before the `rel`).

**Position (Q21):**

| Input | Position at its first note |
|---|---|
| plain, a rate, active `rel`, `sus` | 0 |
| `leg`, `s-l` that ends an open `sus`/`s-l` window | the ended window's next position |
| `leg`, `s-l` with no open window | 0 |
| a loop of `s-l` inputs only, with no `rel` (no reset point) | 0 at the lowest input step |

The image is periodic in Lt, so the sequence restarts with the loop wherever the loop
restarts its inputs (a wrap-to-itself window restarts at its input).

**Sequence order (Q22, Q23: your answers).** N = (number of set intervals) × (number of
octaves), 1..15.
- **U** is the `up` list: octaves low → high, and within each octave the intervals in
  `in1 in2 in3` order.
- **S** is U sorted by pitch, low → high, with duplicates kept (A6).
- **p** is the sequence position (§3.4 Position: it continues through a `leg`/`s-l` chain).
- **origin** is the input step that set p = 0.
- Random draws are `gen_rand8(seed ^ origin ^ salt, index)`, with a different constant salt
  for each use, so the draws are independent and repeat for the same inputs (AQ5).

| # | `dir` | Note at position p | Period |
|---:|---|---|---:|
| 0 | `up` | U[p mod N] | N |
| 1 | `dn` | U[N − 1 − (p mod N)]: the exact reverse of `up` | N |
| 2 | `u-d` | q = p mod L, L = max(1, 2N − 2): U[q] while q < N, else U[2N − 2 − q]. No turn note repeats | 2N − 2 |
| 3 | `out` | from the middle out, alternating above and below: S[m], S[m+1], S[m−1], S[m+2], S[m−2], …, with m = (N − 1) / 2. Index of the j-th note (j = p mod N): m + ⌈j/2⌉ for odd j, m − j/2 for even j. It covers 0..N−1 exactly for every N | N |
| 4 | `in` | from the outside in, alternating low and high: S[0], S[N−1], S[1], S[N−2], …; index j/2 for even j, N − 1 − (j − 1)/2 for odd j | N |
| 5 | `skp` | two forward, one back: U[0], U[2], U[1], U[3], U[2], U[4], …; index (⌊q/2⌋ + 2 × (q odd)) mod N, q = p mod 2N | 2N |
| 6 | `rnd` | random: an independent pick per note, U[rand(p) mod N]. Repeats are possible | — |
| 7 | `shf` | shuffle: every pass of N notes plays each note of U once, in a new order each pass. Pass c = p / N, j = p mod N: U[(a × j + b) mod N], where a is a rand(c)-chosen value in 1..N that is coprime to N and b = rand(c) mod N. This is a permutation for any a coprime to N, so no buffer is needed | N per pass |

- **Longest sequence:** 30 notes (`skp`, N = 15), then 28 (`u-d`). Positions are computed, so no
  buffer grows (P6 §4.4).
- **Dropped from P6 §4.4 to make room** (the field has 3 bits, 8 values): `d-u`, `asc`, `dsc`,
  `pdl`. `out`/`in` keep the pitch-sorted list that `asc` used.
- **With all intervals `off` the direction does nothing**: the track passes through (G22).

**Velocity (Q24: your answer, biased to alternating high and low).** k = the note's index in its
window, W = the window's note count, H = v (the input's velocity), L = v / 2 (at least 1). Every
result is clamped to 1..127.

| # | `vel` | Pattern from k = 0 (repeats) or formula |
|---:|---|---|
| 0 | `---` | v (as played; the default) |
| 1 | `h-l` | H L |
| 2 | `l-h` | L H (the offbeat accent) |
| 3 | `hll` | H L L |
| 4 | `hhl` | H H L |
| 5 | `lhl` | L H L |
| 6 | `hl3` | H L L L |
| 7 | `tre` | H L L H L L H L (tresillo, 3 + 3 + 2) |
| 8 | `cin` | H L H H L H H L (cinquillo) |
| 9 | `zig` | even k: H; odd k: v × (25 + 75 × k / (W − 1)) / 100, so the low notes climb toward the high notes |
| 10 | `zag` | even k: H; odd k: v × (100 − 75 × k / (W − 1)) / 100, so the gap widens across the window |
| 11 | `rup` | v × (25 + 75 × k / (W − 1)) / 100 |
| 12 | `rdn` | v × (100 − 75 × k / (W − 1)) / 100 |
| 13 | `pk` | `rup` up to the middle note (k ≤ (W − 1) / 2), then `rdn` |
| 14 | `rha` | random accents: k = 0 is H; after that each note is H or L by rand(k) & 1 |
| 15 | `rnd` | v × (50 + rand(k) mod 51) / 100 |

- **One-note windows** (plain-step inputs, R6) play v for every pattern except `rnd`, so a
  plain-step arp keeps the played velocities.
- **Storage:** patterns 1–8 are one 8-entry table of `{length, 8-bit mask}` (16 B `.rodata`).
  The expansion's first proposal (reusing `seq_rollRhythmVelocity()` for ten halve patterns)
  is dropped: one mask table covers the alternating patterns and the new rhythms.

**Not changed by P8:** the seed is as P7 built it (track, Scene, all five lanes,
`GeneratorEngine.c:459–461`), so any field change, Morph movement or lane automation re-rolls
`rnd`, `shf` and `rha` (Q25, accepted).

### 3.5 What the arp makes live at once (Code)

The registry row alone switches on, with no further code:
- `arp` in the browse; the field cells, labels and value names; the Morph view (SHIFT);
- the lanes as valid automation targets (`sceneModTarget_valid()` → `gen_laneInUse()`), so they
  appear in every step-automation picker (STEP held steps, live record `rtk`);
- V6 (`s-l` on overlapping notes), V8 (no echo mark), V9 (sustain on), V10 (hold release);
- the routed read and the store on any non-pass arp track;
- **the `ato` gate.** The expansion found that `gen_setType()` keeps bit 7
  (`GeneratorEngine.c:715–716`), so a new `arp` would start with `ato` off and its track would
  stop reading all its step automation (`seq_stepAutoCount()` `sequencer.c:4040`). **Q12's answer:**
  the type sets `ato`. A new type flag `GEN_F_ATO_ON` (0x10) gives the type's default, and
  `gen_setType()` writes `type | (flags & GEN_F_ATO_ON ? GEN_ATO_BIT : 0)` at **every** type
  change, so `ato` resets with the lanes. `arp` sets the flag, so choosing it changes nothing
  audible: intervals `off` pass through and the track's automation is still read. `off` has no
  flag, and its `ato` is never read. **Host law change:** `gen_engine` GE-11 asserts "type keeps
  ato" (`modules/gen_engine.c:287–294`). It becomes "`ato` comes from the type's flag" (with a
  `tst` variant carrying the flag and one without). Break: keep the old bit → GE-11 fails.

**Therefore W2 (§6.1) lands before or with W1:** once lanes are pickable, the two `default: 0`
arms would seed new lane automation with 0 and stamp 0 during LATCH.

---

## 4. The page in P8

Nothing new is built for the page beyond §5. The dive **Verifies** on the real type:
- the static traversal's `TEXT_EMPTY` scroll stop with 7 fields (Session 025 warning,
  `menuPages.h:51`);
- the browse: click-in, turn, click-out commits only a changed type; the A2 fix holds with two
  types (the candidate is visible now);
- `gen_setType()`: lanes reset to the arp defaults; sustain on in the edited Scene only. The
  STEP mirror needs no extra call (Code): `PAR_TRACK_SUSTAIN` is refreshed by
  `pat_applyTrackSettingsToMenu()` (`PatternData.c:1389`), which runs on every SEQ_PAGE entry
  (`menu.c:20399`), and the Generator page and the STEP page are never shown together;
- sub-page 1: `ato` visible for `arp`; `cmt` stays hidden while commit is out of scope.
- **How sub-page 1 is reached (Q3 changes SD8).** SELECT now selects bars as in STEP mode, so
  `ato` needs another route. Both STEP-mode idioms are reused:
  - **encoder:** scrolling right from the last field (`nln`, cell 7) enters sub-page 1, and
    scrolling left returns. This is STEP's own track-settings chain from `rmp` to `sus`
    (`menu.c:16599–16621`, one more pair of arms);
  - **TRACK re-press:** re-pressing the active TRACK in mode 6 steps first half → second half
    → `ato` → first half, as STEP's re-press does (`buttonHandler.c:3739–3742`,
    `menu_toggleStepTrackSettingsHalf()`).
  - With type `off` only `gen` is shown, so neither route leaves sub-page 0.

---

## 5. W4 — Generator mode's SEQ, SELECT and BAR rows, and held-step field editing (SD11, Q3)

### 5.1 Behaviour (Q3: your answer)

| Situation | SEQ row | Presses |
|---|---|---|
| type `off` | the track's Pattern for the viewed bar, exactly as STEP mode shows it (the chase included) | read-only: a press or hold changes nothing |
| any other type, no step held | the **output** for the viewed bar (G29; a passing arp shows its Pattern, which is what it plays) | — |
| any other type, steps held | **STEP mode's held-step view:** the track's own Pattern steps, with the held steps flashing. While a field cell is clicked in, the row shows the steps that carry that field's lane, with the held steps flashing (STEP's `sa_refreshAutomationLeds()` view) | turning a field writes that field into the lane automation of every held step (W4). The Pattern itself never changes |
| the last step released | back to the output | the field cells show the stored values again |
| a tap | — | nothing: the view lasts only while the button is down |

- **"Restored on release" (this plan's reading of your answer):** a held edit writes only the
  held steps' lane automation. It never writes the stored (Normal or Morph) field values. So
  when the last step is released, the cells show exactly what they showed before the hold,
  and the arp plays those values except on steps that now carry automation (from the next
  step, Q13).
- **No hold timer:** the held view starts at the press. Because a tap does nothing, the timer
  that VOICE mode needs (to tell a tap from a hold) is not needed. This replaces Q15's
  VOICE-timer model; the editing itself is still the shared `va_*`/`sa_*` overlay.
- **SELECT (as STEP mode):**
  - SELECT n views bar n (`buttonHandler_selectBar()`), and the SELECT LEDs show the viewed bar
    with STEP's bar flash;
  - SHIFT+SELECT n sets the active track's length to n bars in the viewed Scene (STEP's arm,
    `buttonHandler.c:3064–3110`). SHIFT is momentary in both modes (the Morph view), so the
    chord behaves the same.
  - SD8's SELECT 1/2 sub-page choice goes; §4 gives the two routes to `ato`.
- **BAR </> (Code: already working):** previous and next bar through the generic arm. The output
  row, the held view and the underline search follow the bar.

### 5.2 What the tree has (Code, expansion)

- **Two held-step models exist:**
  - **VOICE** (`menu_voiceAutoOverlayHoldExpired()` `menu.c:2970`): the overlay starts at the
    hold timer's expiry (`buttonHandler.c:885–893`), on the page already shown;
  - **STEP** (`menu_enterStepTrackAutomationOverlay()` `menu.c:4820`): held steps plus TRACK,
    which switches to SEQ_PAGE (`:4830`).

  Neither entry fits mode 6. The Generator page takes the shared overlay state with a
  press-started entry (§5.3 #4).
- **`buttonHandler_seqHeldMask()` is not mode-gated** (`buttonHandler.c:566`), but **no service
  polls it on GENERATOR_PAGE**. The held-order update, search and debounce run only on voice
  pages and SEQ_PAGE (`menu.c:18938–18975`).
- **STEP's held-step flash** is set at the press and cleared at the release in
  `buttonHandler.c` (S099 P3: `:2664–2670`, `:2731–2735`).
- **The search has no lane classification** (`va_seqTrackSearchBit()` `:2583`). On
  GENERATOR_PAGE, lane l uses bit `1 << l` of the page-scoped `va_searchSceneMask` (0 B RAM).
- **Value domains differ:** a held step stores the lane byte, but the cell edits a field. That
  matters at four `sa_*` sites: the seed, the write loop, the held-value display and the
  working cache.
- **There is no `gen_laneTarget()`;** the encoder is `sceneModTarget_genLaneId()`
  (`SceneModTargets.c:381`). **`gen_fieldsOfTarget()` has no caller yet.**
- **The SEQ-row painter** chooses output or Pattern by mode alone (`ledHandler.c:1521–1523`).

### 5.3 The wiring (Code anchors, `menu.c` unless marked)

| # | Site | Today | P8 change |
|---|---|---|---|
| 1 | `buttonHandler_seqButtonPressed()` non-SHIFT switch, `default:` `buttonHandler.c:2712` | mode 6 does nothing | `case SELECT_MODE_GEN:` for a non-`off` type, flash the pressed step (`led_setBlinkLed(ledNr, 1)`, as STEP). No timer, no Pattern change |
| 2 | `buttonHandler_seqButtonReleased()` `:2718` (STEP's flash stop `:2731–2735`) | mode 6 → `default: break` | stop the released step's flash in mode 6 too. No tap action |
| 3 | hold expiry `:885` | — | unreachable in mode 6 (#1 arms no timer), so the legacy STEP arm (`:903`) cannot fire there. No change |
| 4 | menu service `:18938–18975` | voice pages; SEQ_PAGE | GENERATOR_PAGE: `va_updateHeldState()`; on a non-zero mask with a non-`off` type, set `va_overlayActive` (the press-started entry); `va_scanService()` always; `va_underlineService()` (its page test `:4087–4088` must admit the page) |
| 5 | `va_updateHeldState()` LED dispatch `:2936–2939`; exit path `:2915–2923` | SEQ → `sa_`, else `va_`; the exit paints `led_updatePatternTrackView()` | GENERATOR_PAGE → `sa_refreshAutomationLeds()`. The exit needs no change: in mode 6 the painter shows the output again (#6), which is the restore on release |
| 6 | the SEQ-row painter `ledHandler.c:1521–1523` | mode 6 → `gen_outputBit()` | mode 6 **and no held view** → `gen_outputBit()`; mode 6 with the held view, or type `off` → `pat_isStepActive()` on the viewed Scene (STEP's view). One Menu query, e.g. `menu_genHeldViewActive()` |
| 7 | `sa_writeAutomationFromKnob()` `:4463` (`:4475`), `sa_clearAutomationFromKnob()` `:4550` (`:4556`), `sa_refreshAutomationLeds()` `:4599` (`:4604`), `sa_applyTrackMarkers()` `:4653` (`:4665`) | `menu_activePage != SEQ_PAGE` → return | one shared predicate: SEQ_PAGE, or GENERATOR_PAGE sub-page 0 |
| 8 | `menu_seqCellToTrackTarget()` `:4382` | STEP cells 0/1 → length/scale IDs | on GENERATOR_PAGE: cell p (1..7) → field p − 1 → `sceneModTarget_genLaneId(track, f->lane)`; `gen` (cell 0) → invalid |
| 9 | the `sa_writeAutomationFromKnob()` seed and write loop | target value = cell value | seed = `gen_fieldGet(f, newest held lane byte)`, else the cell value; per held step write `gen_fieldMergeLane(f, that step's lane byte, else the stored Normal lane (Q17), value)` (L10). Never `scene_setGenByte()`: the stored values stay as they were (§5.1) |
| 10 | `sa_applyTrackMarkers()` held-value branch | `va_formatValue3()` of the stored value | `gen_fieldText3(f, gen_fieldGet(f, lane byte))` |
| 11 | `va_searchRecordTarget()` / a twin of `va_seqTrackSearchBit()` | no lane case | on GENERATOR_PAGE, a lane target of the active track sets bit `1 << lane`. Scope: all seven tracks (Q16), the Effect/PERF scan mode (`:2812`) |
| 12 | name underline | — | field cell f is underlined when `gen_fieldsOfTarget()` ∩ the found lanes is non-zero, whatever `ato` is (G32). Fields that share a lane underline together |
| 13 | encoder dispatch `:16348–16355`; pot dispatch `:18620–18640` | `menu_activePage == SEQ_PAGE` | the #7 predicate |
| 14 | the rebuild LED repaint `:18912–18916` | repaints the output row on every rebuild | add `!va_overlayActive` (R13) |
| 15 | the Morph view (SHIFT) with held steps | — | held writes ignore the Morph view: automation stores absolute lane values |
| 16 | `handleSelectButton()` `buttonHandler.c:3145–3154` (plain); the SHIFT switch `:3062–3110` | SELECT 1/2 → sub-pages; SHIFT+SELECT → nothing | plain: `buttonHandler_selectBar(selectNr)`, as `case SELECT_MODE_STEP`; SHIFT: share STEP's length arm (`case SELECT_MODE_STEP: case SELECT_MODE_GEN:`) |
| 17 | mode entry `buttonHandler.c:3021–3037` | `led_setActiveSelectButton(0u)` (sub-page) | `led_setActiveSelectButton(menu_currentBar)`; the row painted with `updateSelectRow` 1 |
| 18 | `menu_voiceAutoOverlayBarChanged()` `:2995` (called by `buttonHandler_selectBar()`) | calls `va_refreshAutomationLeds()` on any page while the overlay is active | dispatch as #5 (GENERATOR_PAGE → `sa_refreshAutomationLeds()`), so a bar change while steps are held repaints the held view |
| 19 | sub-page routes (§4) | — | the encoder chain arms beside STEP's (`:16599–16621`); the TRACK re-press in mode 6 (`buttonHandler.c:3739–3742`) |

**Host test:** `menu_genfield` (HP9) extends to MG-8…MG-11: the target map (#8), the seed and
merge (#9, including "no stored value changes"), the held display (#10), and the search bit
(#11), through the extracted text of the functions those rows change. `sa_*` take `va_*`
statics and `patSvc_*` calls, which the module stubs. Rows #1–#6 and #16–#19 are device checks
(§9 item 7), because `buttonHandler.c` and `ledHandler.c` are not extracted by any module.
**Breaks:** write the field value instead of the merged lane byte → MG-9 fails; commit to the
Scene from the held write → MG-10 ("stored values unchanged") fails.

---

## 6. W2, W3, W6 — Lane value reads, copy retarget, field targets (P7 A6)

### 6.1 W2: the two `GEN_LANE` value arms

| Function | Today | P8 arm |
|---|---|---|
| `liveRec_targetValue7()` `LiveRecord.c:714` (LATCH stamping; reads Scene A, `liveRec_origin`) | `default: return 0u;` | `case SCENE_MOD_TARGET_KIND_GEN_LANE:` the **stored Normal** lane `scene_getGenSettings(a)->lane[track][lane]`, track and lane from `sceneModTarget_genLaneOf()` |
| `menu_stepAutomationCurrentValue()` `menu.c:15184` (the step editor's seed for a new target) | `default: value = 0u;` | the same read on the viewed Scene |

- **Correction to P7 A6:** A6 said "the track's effective lane". Every other arm of both
  functions reads the **Normal endpoint** value the menu shows (voice parameters from the Normal
  image, Morph and FX send from `scene_get*`). The effective lane includes Morph and step
  overrides, so stamping it would record a Morph position as automation. Recommended: the
  stored Normal lane (§16 Q5).
- **`max_value` (Code):** a lane row's `max_value` is 127 (`SCENE_MOD_GEN_LANE_ROW`,
  `SceneModTargets.c:23–26`), so the clamp at `menu.c:15243–15245` passes it unchanged.
- **Reachability (Code, expansion):**
  - the step-editor seed is live as soon as lanes are pickable (P8-2): a new lane entry is
    seeded from it;
  - the LATCH arm is reached only for a **latched** target (`liveRec_stepEnd()`,
    `LiveRecord.c:1029–1037`), and a target is latched only by `liveRec_paramIn()`. No path
    sends a lane there today: the menu's record hook resolves cells through
    `menu_cellClearTarget()`, which has no Generator-page arm, and lanes have no MIDI Learn
    (SD1). W6 (§6.3) makes it reachable; without W6 the LATCH arm is dead code (Q18).
- **One helper for both arms (Q19):** `gen_laneStoredValue(scene, target, &value)` in
  `GeneratorEngine.c` (decode with `sceneModTarget_genLaneOf()`, read
  `scene_getGenSettings(scene)->lane[track][lane]`). Each arm becomes one call, and
  `gen_engine` tests the helper. Neither function is extracted by any host module today.

### 6.2 W3: `ccCopy_retarget()` for lanes (`copyOps.c:411`)

- **Today (Code):** a Scene target whose kind is Voice Morph or FX send, on the source slot,
  follows the copy to the destination slot (`ccCopy_sceneTargetForSlot()`). Every other Scene
  target is unchanged (`return 1u;`), so a lane stays on the source track, as length and scale
  do.
- **Effect:** a track copy carries the generator settings (P6 §6.1) but its lane automation
  keeps driving the **source** track's arp.
- **Recommended (§16 Q6):** a lane whose track is `ctx->src_track` moves to
  `sceneModTarget_genLaneId(ctx->dst_track, lane)`; a lane of another track stays. This matches
  Voice Morph and FX send. Note the lane's `voice_slot` is the **track** (0..6), not the slot
  `ccCopy_slotOf()` returns (track 6 → slot 5). Length and scale keep today's behaviour.
- **Host test (Code):** no module extracts `ccCopy_retarget()` (`grep` of
  `tools/dsp_test/Makefile` and `modules/`). Its other arms need instrument and effect
  descriptors, so extracting it whole means a large stub set. **Recommended (Q19):** the lane
  case as a pure helper `sceneModTarget_genLaneRetarget(id, src_track, dst_track, &out)` in
  `SceneModTargets.c`, called from the Scene-target branch of `ccCopy_retarget()` (`copyOps.c:448–465`)
  and tested in `scene_targets` (ST-8: own-track lane follows; other-track lane stays; break:
  return the source unchanged).
- **Scope check (Code):** Scene copy keeps tracks, so lanes need no retarget there. A lane of
  track A stored on track B's steps stays on A when B is copied, which the helper's
  `src_track` test gives.

### 6.3 W6: the field → lane-target arm (expansion)

- **The gap (Code):** `menu_cellClearTarget()` (`menu.c`, the static-cell branch) is the one
  resolver that turns a cell into a Pattern target. It serves three paths:
  - live record of a menu edit (`menu_liveRecRecordCell()`, `menu.c:18522`);
  - SHIFT+COPY pot clear (`menu_knobClearTarget()` → `copyClear_potTurned()`);
  - live erase by pot (`menu.c:18659–18664`).

  Its static arm knows SEQ_PAGE track cells, PERF Morph cells and `fxm`. On the Generator page
  it returns 0, so none of the three works for a field.
- **The change:** one arm before the SEQ_PAGE arm: on GENERATOR_PAGE, sub-page 0, a field cell
  resolves to `sceneModTarget_genLaneId(active track, f->lane)` (the same map as W4 #7, one
  helper).
- **What follows with no other code:**
  - a field turned during LATCH/OVERDUB records its whole lane byte on `rtk` (G30), stamped
    through W2's arm;
  - SHIFT+COPY plus a pot over a field removes that lane's automation from the viewed Scene;
  - live erase removes it progressively.
- **Exclusions to add in `menu_liveRecRecordCell()`:**
  - the Morph view is already excluded (`menu_patternTrackMorphViewActive()` covers the
    Generator page since P7 M-13);
  - a Generator-page edit is **not** recorded when the viewed Scene is not the active track's
    played Scene, which is the SEQ_PAGE F-1c rule (`:18538–18540`) applied per track (Q18).
- **Packed lanes:** recording `nln` records lane 3, so it also stamps the current `oct` on
  those steps (R14, Q26).
- **Host test:** `menu_genfield` MG-12: a field cell resolves to its lane ID; `gen` and `ato`
  resolve to nothing. Break: resolve every cell → MG-12 fails.

---

## 7. W5 — Build cost and the budget (AQ6 (c), P6 R3)

- **Measure** (DEV image, DWT cycle probe): `gen_rebuildTrack()` for one arp track, worst case
  (Lt = 128, every step an input, `skp` or `shf`, three intervals, `+-2`, `vel rha`), and `gen_buildNow()`
  for seven such tracks, on the worst Scene (Katran/Tetrakt). Report cycles and µs.
- **Set** `GEN_BUILD_BUDGET_US` (`GeneratorEngine.h:50`, today 300) from it. The trade-off: a
  larger budget builds more tracks at the switch (no silent track) but lands more main-loop work
  on the switch pass; a smaller one leaves tracks silent until `gen_service()` builds them, one
  per pass (G10).
- **Rebuild storms (P6 R4):** count rebuilds per bar under a voice-Morph LFO, length automation
  and a recording burst (V11). **Verify** that no rebuild reads a Pattern half-written by queued
  `patSvc_*` operations. Code so far: `gen_service()` runs after `patSvc_tick()` in the same
  500 Hz pass (`GeneratorEngine.c:601–602`), so one pass's queue is applied first. An edit that
  spans passes (one held note can make up to four Pattern edits, V11) can still be read half
  done; the next dirty mark rebuilds it (G11).
- **Service order (Code):** `gen_service()` rebuilds the **lowest-numbered** requested track
  each pass (`:634–639`). Under steady requests on several tracks, track 7 waits up to six
  passes (12 ms). Bounded, not starved: a request clears when built. Measure it with the
  storms above (R15).
- **Lane automation latency (Code, R11):** the step event reads step s's note from the store in
  TIM3 (`seq_stepRead()`), and queues step s's lane automation in the same event. The drain
  (`seq_applySceneAutomation()` → `gen_setStepOverride()`) and the rebuild (`gen_service()`)
  run later in the foreground. **Step s plays the old lanes; the new lanes play from step s + 1**
  (or later, if other tracks' rebuilds come first). Q13.
- **Bears on:** E4 (render cap, undecided) and E7 (Katran G-CPU4 saving, unpriced), §14.2.
- **The probe is DEV only**; the shipped budget is TIM2-based (P7 plan W6).

---

## 8. Later scope (AQ8: decide before the dive)

| Item | What | Basis (run-1 linked measurements, P6 §8) | Default |
|---|---|---|---|
| Commit (`cmt`) | `PAR_GEN_COMMIT` (reserved), sub-page 1 cell 1; a `CC_JOB_GEN_COMMIT` class beside `CC_JOB_PASTE`/`CC_JOB_CLEAR` (`copyClearService.h:27–28`) through the paste executor `ccSvc_runPatternPaste()` (`copyClearService.c:665`) with the store as provider (RE6). Refused whole if the pool cannot hold it, the viewed Scene is not the played Scene, or the track is not ready or passes; then sets the type to `off` (G31, G42, G43, FQ1–FQ4) | run 1: `ccSvc_runGeneratorCommit` 588 B, `gen_commitBuildStep` 748 B | later |
| Live MIDI arp | `MNM_ARP` beside `MNM_PARA`/`MNM_POLY` (`MidiNoteModes.h:33–36`), reusing the group pool, slot/track rule L9, silent-hit rule L8 (G20, FQ10); `gen_live[]` **+140 B RAM** (needs your sign-off) | run 1: `arpPublish` 636 B, plus `arpOn/Off`, `liveSet/liveStep` | later |
| Field MIDI Learn | lanes have NULL names, so Learn skips them (SD1). A Learn row per lane would be the field (AQ7) | — | not planned |

Until the live arp exists, a live note on a non-pass arp track plays the voice directly and is
recorded as input (B9, P6 R8).

---

## 9. Device test (after P8)

**Before flashing:** P8 does not change the AutoSave format, the `sceneset` keys or the target
IDs (Code, §0: no Scene byte, key or ID is added; Q12 sets `ato` at a type change without
changing what bit 7 means; the dive confirms on the final diff). **But:** stored audio-out and
shuffle step automation on IDs 392..397 and 419..425 in saved Patterns becomes lane automation on
any track whose arp uses that lane (P6 R5, P7 plan R7). Clear it, or expect it.

1. **Identity (P7 §11 item 1, repeated):** with every track `off`, a Scene set with
   `sus`/`leg`/`s-l`/`rel` spans, rolls, shuffle, micro-timing, conditions with `lst`, step
   automation and a ramp plays exactly as on the P7 image.
2. **Page:** the browse shows `Arpegitr`/`arp`. Choosing it shows the seven fields at their
   defaults (intervals `off`, `oct 0`, `dir up`, `vel ---`, `nln 100`) and `ato on`, and nothing
   audible changes: the track passes through and keeps reading its automation. Sustain mode
   reads `on` on the STEP third screen in the edited Scene only. Changing the type again resets
   every field and `ato` to that type's defaults. `ato` is reached by scrolling right from `nln`
   and by re-pressing the active TRACK.
3. **Pass:** `arp` with all intervals `off` plays the Pattern exactly, with P4's `sus`/`rel`.
4. **Arp:** `in1` set: plain steps each play one transposed note (P6 R7); a `sus`…`rel` span
   arpeggiates and stops at `rel`'s `len`.
5. Each `dir` value audibly (`up dn u-d out in skp rnd shf`), with 1, 2 and 3 intervals and
   several `oct` values; each `vel` pattern (`h-l` … `rnd`); `nln`. `rnd`, `shf` and `rha`
   repeat across rebuilds while no field changes (Q25).
6. **Record:** held MIDI notes with sustain mode on become arp runs; overlapping notes keep the
   position on a Colloid and a non-Colloid alike (V6).
7. **Generator mode rows and field automation (Q3, SD11):**
   - type `off`: the SEQ row shows the Pattern as STEP mode does; presses change nothing;
   - type `arp`: the row shows the output; a tap does nothing;
   - holding steps: the row shows the Pattern with the held steps flashing; clicked into a
     field, the steps carrying its lane;
   - turning a field while holding writes only the held steps' automation. On release the row
     shows the output and the cells show exactly their values from before the hold;
   - the arp changes from the step **after** each held step (Q13), and the change holds until a
     later automated step or a transport reset (Q14);
   - the underline shows whatever `ato` is (G32); SHIFT edits the Morph endpoint; the global
     Morph moves the arp;
   - SELECT n views bar n with STEP's LEDs; SHIFT+SELECT n sets the track length; BAR </> step
     the bar. The held view, output row and underline follow the bar.
7b. **Field recording (W6):** in LATCH, turn a field: its lane is recorded on `rtk` with the
   stored value (W2); not recorded when the viewed Scene is not the track's played Scene.
   SHIFT+COPY plus a pot over a field clears that lane's automation; live erase removes it.
7c. **STEP mode still works (R8, R18):** STEP held-step `len`/`scl` automation, its underline,
   its pot clear, SELECT bar selection, the SHIFT+SELECT length chord and the held-step flash
   behave as on the P7 image.
8. **Scene change** to a Scene with a different arp: the track is silent until rebuilt, never
   wrong; kept tracks keep playing (S098 P1).
9. **`ato` off:** the track's automation is not read; the underline still shows.
10. **Copy:** a track copy carries the arp and its own-lane automation to the destination (W3).
11. **AutoSave and Scene save/load** keep the generator settings; a type change, copy and clear
    behave per P6 §6.1.
12. **CPU:** the worst Scene (Katran/Tetrakt) with seven arp tracks: no new underruns against
    the same Scene at `off` (R3).
13. **Picker order (Q-B12):** six lanes between `7dc` and `1fx`: acceptable on the device?
14. **P7 items with no reported result (P7 §15.4):** `ou`/`shu` have no automation and no
    underline, edit/save/load/copy; F1 (`6sc` returns on transport reset; R12); E3: a clean boot
    writes no `'y'` record.

**If a freeze occurs:** leave it running about a minute, then copy the card before anything else
(P7 §15.4).

---

## 10. Host tests

| Test | Module | Laws | Break proof |
|---|---|---|---|
| HG4 | **new `gen_arp`** (§16 Q1 names its files) | every `dir` × `oct` × interval count (1–3) against §3.4's formulas: `out`/`in`/`shf` visit each note exactly once per period for N = 1..15, `skp` and `u-d` periods, `rnd`/`shf`/`rha` repeat for the same seed; windows: first event ends a window (Q20), wrap, active `rel` (V3), conditional `rel` (V4), empty-step `rel` (V2); note lengths (V5); position rule (Q21); the `lst` chain; every `vel` pattern including W = 1 → v (except `rnd`); velocity ≥ 1; pass | make `rel` exclusive; drop the coprime test in `shf` (a repeat in a pass) |
| HG4b | `gen_engine` (extend) | the arp row is registered with the §3.1 flags; `gen_laneInUse()` true for lanes 0..4 of an arp track; the generic Morph gives P6 §4.5 on the arp's fields; **GE-11 changed (Q12):** a type change sets `ato` from the new type's `GEN_F_ATO_ON` and resets both lane sets | keep the old `ato` bit → GE-11 fails |
| W2 | `gen_engine` (extend; no module extracts `liveRec_targetValue7()` or `menu_stepAutomationCurrentValue()`, so the arms call one helper, Q19) | `gen_laneStoredValue()`: a lane target returns the stored Normal lane of its (track, lane); a non-lane target returns 0 | return the effective lane |
| W3 | `scene_targets` (extend; no module extracts `ccCopy_retarget()`, Q19) | ST-8: `sceneModTarget_genLaneRetarget()` moves an own-track lane to the destination track, keeps another track's lane, and keeps the lane index | return the source unchanged |
| W4 | `menu_genfield` (extend) | MG-8…MG-11 (§5) | write the field value, not the merged lane byte |
| W6 | `menu_genfield` (extend) | MG-12 (§6.3) | resolve every cell |

Each test compiles extracted firmware text (L13), and each break seds it.

---

## 11. Gates and flash

### 11.1 Gates after every step (unchanged from P7 §10)

- `make all && make img`; `link_budget.py`; the step's line (§11.2). Above a line, stop and
  report per symbol.
- `elf_p4_check` 84/84, mixer 37/0/0; `elf_s099_check` 16/16. **Exact**, no exception. The
  defaults point at `baselines/s106p7/`; P8-0 decides whether a `s106p8` baseline is taken
  (§16 Q7).
- `elf_symdump` on `TIM3_IRQHandler`, `mixer_calcNextSampleBlock`,
  `audio_check_and_render.part.0` (the third was missing from P7's B-1 `bodies.txt`, P7 A4):
  a call-set or loop change stops the work. **Expected:** none of the three changes in P8
  except by layout; the arp build runs in the foreground, and the routed read already exists.
- `nm -S` against the base.
- `make -C tools/dsp_test -k all`: only `voice_control` 14 and `alkaline` AL-OD0;
  `make -C tools/midi_test run`.

### 11.2 Flash

| Part | Basis | Figure |
|---|---|---|
| Headroom at the base | Measured (P7 §14.6) | 34,720 B |
| Practical ceiling | 34,720 − 16,384 | **18,336 B** |
| Arp build with name tables | Measured prototype (P7 plan §9.2) | 1,840 B |
| Registry row, field table, W2 arms, W3 case, W4 (SD11) wiring, W6 arm, budget constant | **the dive measures each** (per-file prototype or linked trial) | — |
| Commit / live arp (if pulled in) | run-1 linked symbols (§8) | — |

The step lines are set from the dive's measurements, not before (§16 Q8). P7 came in at +3,576 B
against a +9,600 B line; that is evidence for the reuse rule, not a basis for P8's figures.

---

## 12. Order (proposed; each step builds and passes its gates on its own)

| Step | Work | Visible | Host tests |
|---|---|---|---|
| P8-0 | Baseline (§16 Q7); re-anchor every Code line of this plan; dive measurements of §11.2 | — | suite |
| P8-1 | W2 (the two `GEN_LANE` value arms through one helper) and W3 (lane retarget helper); `GEN_F_ATO_ON` and `ato` from the type in `gen_setType()` (Q12) | nothing (no lane is valid yet; only `off` is registered) | W2, W3, GE-11 |
| P8-2 | W1: the arp row, field table, value names, `build()` | `arp` in the browse; the arp plays; lanes pickable in STEP | HG4, HG4b |
| P8-3 | W4: Generator mode's SEQ/SELECT/BAR rows and held-step field editing (§5, Q3); the two routes to `ato` (§4); W6: the field → lane-target arm | STEP-style bar selection and held view; held-step field editing; underline; field recording, pot clear, erase | W4, W6 |
| P8-4 | W5: measure the build on the device (DEV), set `GEN_BUILD_BUDGET_US` | — | — |
| — | Your device test (§9) | | |
| later | Commit; live MIDI arp (§8) | | |

P8-1 before P8-2 because P8-2 makes lanes pickable (§3.5). P8-4 needs a device run by you; until
then the budget stays 300 µs.

---

## 13. Process

- **The deep dive:** re-checks every Code item here against its base; answers each Verify;
  measures §11.2 per part; brings back any departure before scheduling.
- **The schedule** (`S106_P8_IMPLEMENTATION.md`, if you name it, §16 Q1): P7's form: entries by
  file, line and add/remove/modify, each with its documentation-in-place comment block; host
  tests with extraction and break proofs; per step the line, the RAM rows and the expected body
  changes.
- **Notes:** P7 kept them in the schedule's log section (§13) at your instruction, instead of a
  separate notes file. Recommended: the same for P8 (§16 Q9).
- **A step-line overrun stops the work** until you answer.
- **Before any image goes to you:** state whether it changes the AutoSave format, the
  `sceneset` keys or the target IDs (the warning rule).

---

## 14. Carried items (in scope or not, so nothing is lost)

### 14.1 Open from P7

| Item | State | Where |
|---|---|---|
| SD1–SD15 confirmation | not confirmed | §16 Q2 |
| SD11 (mode 6 SEQ taps) | open | §5, §16 Q3 |
| A3: GR-3/GR-4 do not exercise `seq_firePlainStep()`/`seq_stepNoTrigger()` dispatch; the step event's erase/trigger restructure has no host law | accepted; device check §9 item 1 is its proof | P7 §14.3 |
| A6: two `default: 0` arms; lane retarget; trivial rebuilds with no type | §6.1, §6.2; the third is moot once the arp builds | P7 §14.3 |
| The P7 first-boot freeze | **resolved** (Q11): AutoSave and boot work now. Reopened only if the post-implementation test shows an AutoSave or boot problem | P7 §15; §18 |
| §11 device checks not reported item by item | repeated in §9 items 1, 14 | P7 §15.4 |
| `GEN_BUILD_BUDGET_US` placeholder | §7 | P7 SD13 |
| Q-B12 picker order | revisit on the device | §9 item 13 |

### 14.2 Not in P8's scope unless you pull them in

| Item | Basis | Note |
|---|---|---|
| E4: the render cap as a production rule | P5 §8 E4 | undecided; bears on R3 |
| E7: Katran G-CPU4 saving (300–400 cycles a block) | P5 §8 E7 | unpriced; bears on R3 and §9 item 12 |
| R-3: `ledHandler.c` to `COLD_LAST` | **−1,064 B measured**, reverted: `TIM3_IRQHandler` +10 instructions, mixer register allocation changed | needs a session that can price the TIM3 change |
| R-3: Scene-target descriptor `id` field | ≈ 256 B `.rodata` (64 rows) | touches the 42 descriptor callers and both formatters |
| R-3: shuffle step-override row (`PRESETMORPH_TRACK_SHUFFLE`, SD3) | not measured | a timing-path change |
| R-3: retired SOM cells (`PAR_SOM_*`, `TEXT_X`..`TEXT_FREQ`) | not measured | menu refactor |
| R-3: four `filesystem_*Directory_tick` functions (16,928 B) | not measured | storage refactor; Load/Save watchdog and AutoSave mandates |
| R-3: `menu_repaint` / `menu_repaintGeneric` (14,648 B) | not measured | menu refactor |
| OD4: move `menuEffects.c` onto the static/registry page form | P6 AQ1 (c) | its own job |

### 14.3 Ambiguities from P6 §13.2 that the arp makes real

- **A2 viewed vs played Scene:** the page edits the viewed Scene; the SEQ output row shows the
  store built for the played Scene. They can differ on screen.
- **A5 pass ↔ non-pass mid-hold:** a hold stays until the arp's first note; only a type change
  releases (AQ12).
- **A6 duplicates in the pitch-sorted list** (`out`, `in`): kept, in sorted order.
- **A7 `pdl`:** moot; `pdl` is not in the direction list (Q22).
- **A8 velocity windows:** `rup`/`rdn`/`pk` span the window; a wrap-to-itself window spans Lt.

**Found by the expansion** (each has a §17 question; all are now settled, §18):
- **A9 window end:** "`rel` inclusive, else the next input" read as the first event (Q20).
- **A10 position for rate, active-`rel` and orphan `leg`/`s-l` inputs:** P6 §4.3 names only
  plain/`sus` and `leg`/`s-l` inside a window (Q21).
- **A11 `dn`/`u-d`/`d-u`:** "octave direction, notes as entered" against the stated 28-note
  maximum (Q22).
- **A12 `rnd` direction:** independent picks or a permutation (Q23).
- **A13 one-note windows:** what `rup`/`rdn`/`pk` give for W = 1 (Q24).
- **A14 "the underline in every mode" (G32):** no field cell exists outside the Generator page.
  Read as: on the Generator page, whatever `ato` is and whatever the transport; no new
  underline elsewhere (Q16).
- **A15 the held-step seed:** P6 §3.2's "else the effective lane" against Q5's Normal reading
  (Q17).
- **A16 what the field cells show while playing:** the stored value (SD10), not the automated
  or Morphed value the arp plays (Q28).

### 14.4 Statements made out of date (for you to act on; no step edits them)

- **P7 §12, all of it** (`MEMORY.md`, `MENU_UI_SPEC.md`, `PATTERN_DYNAMIC_STACK.md`,
  `MODULE_INTERCHANGE_SPEC.md`, `FILESYSTEM_SPEC.md`/`STORAGE_SRAM_MANIFEST.md`,
  `MIDI_SPEC.md`, `DEV_MODES.md`, `PERFORMANCE_RECORD_SPEC.md`, P6 §3.2).
- **P7 §14.6:** `DSP_TEST.md`/the Makefile now default the loop gates to `baselines/s106p7/`.
- **P6 §14, second list (from P4/P5):** `MEMORY.md` flash/ITCM figures; `pat_background_region`
  10,529 B; "`fil` … `rol`" is `len` and `rlt`; the G1/G2 runtime-type rule as a binding-rule
  candidate.
- **New with P8 (when it lands):** `MENU_UI_SPEC.md` (the arp fields; mode 6 SEQ buttons);
  `MODULE_INTERCHANGE_SPEC.md` (the arp type, its file); `PERFORMANCE_RECORD_SPEC.md` (lane
  LATCH value); the copy/clear spec (lane retarget); `MEMORY.md` flash figures;
  `knowledge_files/drafts/GENERATOR_PAGE_SPEC_DRAFT.md` superseded.
- **Process candidate for `MEMORY.md`:** the AutoSave/`sceneset`/target-ID warning rule (P7
  §15.4).
- **Also with P8, from the expansion:** `MENU_UI_SPEC.md` (the mode 6 hold gesture and tap,
  Q15/Q3; the Generator-page underline scope, Q16; packed-lane coupling, Q26);
  `PERFORMANCE_RECORD_SPEC.md` (field edits recorded on `rtk` and the viewed/played refusal,
  W6/Q18); the generator `ato` default (Q12); "lane automation takes effect from the next step"
  (Q13) wherever lane automation is described.

---

## 15. Risks

- **R1 The arp is the first real user of P7's machinery** (P7 plan R1). A fault in the registry,
  the field descriptors, the generic Morph or the page hooks shows up now. `tst` covered every
  path on the host; the device has only ever run `off`.
- **R2 The routed read with real output** (P6 R2). The arp's store never holds `sus`/`rel`, so a
  missed routed read plays input specials on output notes. The looper's read is the least
  certain row (P6 §12).
- **R3 Foreground build cost** on Katran/Tetrakt Scenes already at 100–105 % block maxima. A
  build of 128 inputs reads 128 step-specials; the switch-time build lands on the switch pass.
  §7 measures it; E4 is undecided.
- **R4 Rebuild storms** (P6 R4): Morph LFOs, length automation and recording bursts rebuild per
  pass.
- **R5 Stored `ou`/`shu` automation becomes lane automation** on arp tracks (§9 preamble).
- **R6 Plain-step arps play one note** (P6 R7). A menu-entered Pattern with no spans sounds
  transposed, not arpeggiated.
- **R7 Double notes from live input** until the live arp exists (P6 R8).
- **R8 SD11 touches the most-used held-step code** (`sa_*`). A wrong page predicate breaks STEP
  held-step automation; the gates and the device test must cover STEP mode too.
- **R9 The P7 freeze** is treated as resolved (Q11). The post-implementation test watches for
  an AutoSave or boot problem, and §9's freeze capture still applies.
- **R10 Flash:** only the arp build is measured. Every other P8 figure comes from the dive.

**Found by the expansion:**
- **R11 Lane automation lands one step late** (§7, Q13). Step s's note is read in TIM3 before
  step s's lane automation is drained and rebuilt. Held-step edits on the Generator page change
  the arp from the next step on, and an automated plain input never hears its own value on the
  first pass. With the held rule (Q14), from the second pass on the steps before s also play the
  automated value.
- **R12 `ato` from the type** (§3.5, Q12; was "`ato` defaults to off"). Closed by `GEN_F_ATO_ON`.
  What remains: a user who turns `ato` off on an arp track then gets R12's original effect
  (none of the track's automation is read, P6 R9), as designed.
- **R13 Two writers of the SEQ row on the Generator page** (§5 #13). The rebuild repaint
  (`menu.c:18912`) would overwrite the held-step presence view after every held write.
- **R14 Packed lanes couple their fields** (Q26). Lane 3 is `oct` + `nln`, lane 4 is `dir` +
  `vel`. Automating or recording one field writes the whole byte, so those steps also pin the
  other field's value at that moment, held until transport reset. A later menu edit of the other
  field is undone from the next automated step.
- **R15 Rebuild order favours low tracks** (§7). Bounded at six passes; measured in P8-4.
- **R16 Host type id 1 is `tst`, firmware id 1 is `arp`** (§3.1). A host module that mixes the
  two registries tests the wrong type.
- **R17 Value-domain slips in W4** (§5). Four `sa_*` sites assume cell value = stored value. A
  missed conversion writes a field index as a lane byte (for example `dir` `shf` = 7 written as
  lane 4 = 7 gives `dir up`, `vel tre`). MG-9's break covers the write; the display and the
  seed need their own laws.
- **R18 Generator mode now shares STEP's SELECT and SEQ code** (§5 #1, #2, #6, #16–#19). A wrong
  mode test there changes STEP mode's bar selection, its length chord or its held-step flash.
  §9 item 7c covers STEP mode.

---

## 16. Open questions

**All answered 2026-11-30** (§18). Each had a recommendation, so "as recommended, except …"
was a complete answer.

| # | Question | Recommendation |
|---|---|---|
| Q1 | **Files:** may P8 create `Core/Bank/Scene/Pattern/GeneratorArp.c` (the arp row, fields, names, `build()`), `tools/dsp_test/modules/gen_arp.c` (HG4), and the schedule `S106_P8_IMPLEMENTATION.md`? Or should the arp go into `GeneratorEngine.c`? | Yes to all three. One file per type keeps the engine type-agnostic for the planned types |
| Q2 | **SD1–SD15** (P7 §0.4): confirm as built? | Confirm; SD11 is Q3, SD13's budget is §7 |
| Q3 | **SD11:** a SEQ tap in Generator mode: (a) nothing; (b) toggle the input step; (c) select the step for step edit. A hold edits field automation in every option | (a) |
| Q4 | **Scope (AQ8):** commit and the live MIDI arp stay later? | Yes; decide after P8's measured total |
| Q5 | **W2:** LATCH stamping and the step-editor seed read the **stored Normal** lane (as every other target does), not the effective lane (P7 A6's wording)? | Normal lane |
| Q6 | **W3:** a track copy moves own-track lane automation to the destination track (as Voice Morph and FX send do); length and scale unchanged? | Yes |
| Q7 | **Baseline:** take `tools/dsp_test/baselines/s106p8/` at P8-0 (with `audio_check_and_render.part.0` in `bodies.txt`), or keep gating against `s106p7`? | Keep `s106p7` (P8 should not change the loops); add the third body to the dive's comparison |
| Q8 | **Lines:** set P8's step lines after the dive measures each part (§11.2), with the total under the 18,336 B practical ceiling? | Yes |
| Q9 | **Notes:** in the P8 schedule's log section, as in P7? | Yes |
| Q10 | **Arp display names:** `Arpegtr ` / `arp`, and the `long8` field labels the dive proposes? | Accept; revisit on the device |
| Q11 | **The P7 freeze:** reproduce it deliberately (v3 records back on a card copy, boot untouched, copy the card) before P8, or only capture it if it recurs? | Only if it recurs. The format does not change in P8 |

---

## 17. Open questions from the expansion (2026-11-30)

**All answered 2026-11-30** (§18). These came from checking the plan against the tree. Each had
a recommendation, so "as recommended, except …" was a complete answer. **Blocks** says what cannot be written until it is
answered: the schedule, HG4's laws (the arp build), or only the device check.

### A. Decisions about how the feature works

| # | Question | Recommendation | Blocks |
|---|---|---|---|
| Q12 | **The `ato` default.** Bit 7 set = `ato` on, and a Scene byte starts at 0, so a newly chosen `arp` has `ato` **off**. From then on the track reads none of its own steps' automation, voice parameters included, even while it passes (R12). That breaks P1 Q6's "inaudible until set", and W4's held-step field automation is written to steps that are not read. (a) Keep off (P1 §6.1). (b) `gen_setType()` sets `ato` on when the previous type was `off`; a change between two non-off types keeps it. (c) Invert bit 7's meaning (set = off), so a zero byte reads on | **(b).** One line in `gen_setType()`. The stored meaning does not change, so the warning rule is not triggered. (c) changes what stored bytes mean | schedule |
| Q13 | **Lane automation is one step late** (R11). Step s's arp note is chosen in TIM3 before step s's lane automation reaches the engine. (a) Accept: "a field automated on step s changes the arp from step s + 1", and document it. (b) The build applies the track's own lane automation step by step while it builds (exact for automation on the arp's own steps, still late for automation from other tracks, and it cannot know an automated step's condition result). (c) Move lane automation into TIM3 | **(a)** for P8. (b) is a second automation reader with its own rules; reconsider it if the device test shows the lag is audible as wrong. (c) breaks the foreground-build design | schedule |
| Q14 | **Lane automation is held**, as every Scene target's is: a value set on step s stays until another automated step or a transport reset (`seq_restoreAllSceneAutomation()`), and it wraps into the next pass. Voice parameters instead return to their base value at each step. Accept the held rule for lanes? | **Accept.** It is the existing Scene-target rule (length, scale, Morph, FX send). Write a value on step 1 to restore a field at the loop start | device |
| Q15 | **The held-step gesture in mode 6** (replaces §5's "Verify the overlay entry"). (a) VOICE model: hold a SEQ button past the hold time; the Generator page stays; pots and encoder write the held steps. (b) STEP model: held steps plus a TRACK press, which switches to SEQ_PAGE and so cannot edit fields | **(a).** With Q3 (a), a tap does nothing. Q3 (b) toggle would cost one call in this model (`buttonHandler_setRemoveStep()`, as VOICE), but it edits an input the row does not show | schedule |
| Q16 | **Underline scope.** (a) Search all seven tracks of the viewed Scene for the active track's lanes (G32 "anywhere in the viewed Scene"; the Effect/PERF scan mode, 896 step reads at four per pass). (b) Search only the active track's steps (the SEQ_PAGE precedent). And "in every mode" (G32): read as "on the Generator page, whatever `ato` and the transport are", with no new underline on other pages? | **(a)**, and yes to the reading. Lanes are recorded on `rtk` and written from the STEP editor on any track, so (b) would miss automation that plays | schedule |
| Q17 | **The held-step seed for the other field of a lane.** Each held step keeps its own lane byte; a step with no entry yet starts from (a) the **stored Normal** lane or (b) the effective lane (P6 §3.2 wording, which includes the Morph position and any active override) | **(a)**, for Q5's reason: (b) would write the current Morph position into automation. Same rule as W2 | schedule |
| Q18 | **W6 in P8** (§6.3): one arm in `menu_cellClearTarget()` gives field live-recording (G30), SHIFT+COPY pot clear and live erase. A Generator-page edit is not recorded when the viewed Scene is not the active track's played Scene (SEQ_PAGE's F-1c rule, per track). Without W6, W2's LATCH arm is unreachable and should be dropped from P8-1 | **Yes, in P8-3**, with the refusal rule | schedule |
| Q19 | **Test placement for W2/W3.** No module extracts `liveRec_targetValue7()`, `menu_stepAutomationCurrentValue()` or `ccCopy_retarget()`, and each has a large dependency set. Add two small helpers instead: `gen_laneStoredValue()` in `GeneratorEngine.c` (both W2 arms call it; tested in `gen_engine`) and `sceneModTarget_genLaneRetarget()` in `SceneModTargets.c` (W3 calls it; tested in `scene_targets`). No new file | **Yes.** The arms become one call each, and the laws exercise firmware text (L13) without a new stub set | schedule |

### B. The arp's exact behaviour (HG4's laws)

| # | Question | Recommendation | Blocks |
|---|---|---|---|
| Q20 | **Where a `sus`/`s-l` window ends.** Going forward from the input, at whichever comes first: the next input (exclusive), or an empty `rel` step (inclusive); windows never overlap. The alternative reading of P6 §4.2 ("`rel` first, else the next input") lets a `sus` window run past later inputs to a distant `rel`, so windows overlap | **First event.** Recording writes `s-l` on an overlapping note before the `rel` (P3 R2/R3c), so only this reading gives one window per input | HG4 |
| Q21 | **Position for the inputs P6 §4.3 does not name.** A rate input or an active `rel` input restarts at 0 (as plain). A `leg`/`s-l` that ends an open window continues from that window's next position; with no open window it restarts at 0. A loop of `s-l` inputs with no `rel` and no plain/`sus` input starts at 0 on its lowest step | **As stated** (§3.4 table) | HG4 |
| Q22 | **`dn`, `u-d`, `d-u`.** P6 §4.4 says "octave direction, notes as entered" (a). Under (a), at the default `oct 0`, `up`, `dn`, `u-d` and `d-u` play identical notes, and the longest sequence is 24, not the 28 the same paragraph states. (b) `dn` = the exact reverse of `up`; `u-d` = `up` then `dn` without its first and last note (2N − 2, so 28 at most); `d-u` = the mirror. `asc`, `dsc`, `pdl` (pedal over the `up` order) and `rnd` are the same under both | **(b).** It gives eight distinct directions at every `oct` and matches the stated 28. It changes a binding P6 sentence, so it needs your word | HG4 |
| Q23 | **`rnd` direction.** (a) One independent pick from the `up` sequence per note (repeats possible; no buffer). (b) A shuffled permutation per window (each note once; needs a 15 B stack array) | **(a)**, as P1 §6.4 says ("random entries of `up`") | HG4 |
| Q24 | **Velocity formulas** (§3.4 table): `rup` 25 → 100 % linear over the window's notes; `rdn` the reverse; `pk` up to the middle note, then down; `rnd` 50..100 %; halves through `seq_rollRhythmVelocity()`. **A one-note window plays v for `rup`/`rdn`/`pk`**, because otherwise every plain-step arp note (R6) would play at 25 % | **As stated** | HG4 |
| Q25 | **The `rnd` seed** includes all five lanes (P7, `GeneratorEngine.c:459–461`). So changing `nln` or `vel`, moving the Morph, or lane automation re-rolls a `rnd` order. Keep it, or seed from the intervals and `dir` only? | **Keep it.** It is AQ5 (a) as built; a narrower seed adds per-type knowledge to the engine. Device check 5's "`rnd` repeats" means "with the fields unchanged" | device |

### C. What you see

| # | Question | Recommendation | Blocks |
|---|---|---|---|
| Q26 | **Packed lanes couple their fields** (R14). Automating or recording `nln` also stamps the current `oct` on those steps (lane 3), and `vel` stamps `dir` (lane 4), held until transport reset. Accept as the cost of D8's five lanes? | **Accept**, and state it on the page spec. Splitting the lanes would undo D8 and the 35-target layout | device |
| Q27 | **The STEP automation editor shows a lane as its raw byte** 0..127: intervals as 64 = root, lanes 3 and 4 as packed numbers (the default lane 3 shows 15). Field-aware display there would be a new formatter. Accept raw in P8? | **Accept.** The Generator page is the field-aware editor; the STEP editor stays the expert path | device |
| Q28 | **Field cells show the stored value** (SD10), not what the arp plays under Morph or lane automation. The underline marks automation; the SEQ row shows the result. Keep? | **Keep.** Showing the effective value would need a refresh on every rebuild and would hide what an edit changes | device |

---

## 18. Answers (2026-11-30)

Your answers, as given, and where each is folded in. Every question not listed here is answered
**as recommended**: Q1, Q2, Q4–Q9, Q13, Q14, Q16–Q21, Q25–Q28.

| # | Your answer | Folded into |
|---|---|---|
| Q3 | Generator mode with `off`: the SEQ row shows as in STEP mode, read-only. With another type: the row shows the output; while steps are held, STEP mode's step view, with nothing changed except the generator's own parameters; on release of all steps the generator's parameters are as they were before the hold. A tap does nothing (the step view is a hold). BAR </> work, and SELECT buttons and LEDs work as in STEP mode | §5.1 (with this plan's reading of "restored": held edits write only held-step automation, never the stored values), §5.3 #1–#6 and #16–#19, §4 (the routes to `ato`, which replace SD8's SELECT 1/2), §9 item 7 |
| Q10 | `Arpegitr`, `arp` | §3.1, §9 item 2 |
| Q11 | The freeze is resolved, unless the post-implementation test shows an AutoSave or boot problem; AutoSave and boot work now | §14.1, §15 R9 |
| Q12 | The type sets `ato`; `arp` defaults to `on`. Every generator setting resets to the type's defaults at a type change. `arp` defaults: all intervals `off`, octave 0, note length 1/16, velocity as played, direction up | §3.1 (`GEN_F_ATO_ON`), §3.2 (defaults; `nln 100` = one step = 1/16 at the default scale), §3.5 (`gen_setType()`; GE-11), §10 HG4b, §12 P8-1 |
| Q15 | Superseded by Q3: the held view starts at the press, with no hold timer | §5.1, §5.3 #1–#4 |
| Q22 | Something unique and fun for the extra directions: alternating out from the centre, alternating in, skip 2 and back, cycle, pseudo-random | §3.4: `up dn u-d out in skp rnd shf`; `d-u`, `asc`, `dsc` and `pdl` dropped to fit the 3-bit field |
| Q23 | Random and shuffle are two entries | §3.4: `rnd` (independent picks) and `shf` (each note once per pass, buffer-free) |
| Q24 | Whatever is fun, biased to alternating high and low velocities in sequential patterns | §3.4: `--- h-l l-h hll hhl lhl hl3 tre cin zig zag rup rdn pk rha rnd`; one-note windows play v except `rnd` |
