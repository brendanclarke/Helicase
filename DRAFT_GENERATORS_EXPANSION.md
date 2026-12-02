# DRAFT — Generators Expansion: SOM, Rotate, AutoVar

Status: draft for review (2026-12-02). Nothing here is implemented.
Branch context: `dev-ph8-generators`, after S107 P3.

Three new Pattern generator types on the S106 engine
(`pattern_generators/PATTERN_GENERATORS.md`):

| ID | Type | short3 / full8 | Source |
|---|---|---|---|
| 2 | SOM map | `som` / `SOM Map ` | Rebuilt from `archive/som/` (S097 P0) as a generator type |
| 3 | Rotate | `rot` / `Rotate  ` | Replaces the old per-track rotation (removed S043) and extends it |
| 4 | AutoVar | `avr` / `AutoVar ` | New |

The registry order is the storage schema, so these IDs are permanent once
shipped. The 3-bit type ID (`GEN_TYPE_MASK`) leaves IDs 5–7 free afterwards.

---

## 0. Files read for this draft

- `MEMORY.md`; `PATTERN_GENERATORS.md` (whole); `GeneratorEngine.h`;
  `GeneratorEngine.c` (`gen_applySpecial()`, `gen_readStep()`);
  `GeneratorArp.c` (header, field table, aux)
- `archive/som/` (README, `SomGenerator.c/.h`, `SomData.c/.h`)
- `PatternData.h` (special bits, `pat_step_specials_t`)
- `sequencer.h/.c`: rlt values (`SEQ_ROLL_*`), trigger flags
  (`SEQ_TRIG_LAYER_MASK`), `seq_stepRead()`, `seq_queueStepAutomations()`,
  `seq_stepAutoCount()`, `seq_conditionEval()`, `seq_firePlainStep()`,
  `seq_rollBegin()`, `seq_lenStart()`, `seq_triggerVoiceEx()`
- `MenuText.h` `conditionNames[]`; `LiveRecord.c` (the `lon` layer write);
  `TETRAKT_MODULE_REFERENCE.md` / `TETRAKT_MODELLING_REFERENCE.md` (layer mask,
  per-layer retrigger)
- `knowledge_files/drafts/done/GENERATOR_PAGE_SPEC_DRAFT_DONE.md` §4.2–4.3
  (the earlier Rotate/Spread and SOM ideas); S028/S029/S043/S097 logs
  (rotation and SOM history)

Facts this draft depends on:

- Store slots are 4 bytes per step (`GEN_SPECIAL_SLOTS`). The arp uses note,
  velocity, fill, and cond+pos.
- Condition values are 0..41. That fits in 6 bits, so `GEN_SLOT_COND_POS` has
  2 bits spare. Complement pairs: `fil`/`!fl` 22/23, `1:-`/`!1-` 20/21,
  `lop`/`!lp` 24/25, `lst`/`!ls` 26/27, `1:2`/`2:2` 11/12.
- rlt values: 0 = plain. 1..9 are rates 1/8, 8tr, 16, 16t, 32, 32t, 64, 64t,
  128. 10..13 are sus, leg, s-l, rel. All fit in 4 bits.
- A roll's window is `step × fill / 100`, counted from the fire time (after
  micro-timing). A roll carries to the next step only when the rate and
  rhythm are the same and the previous step's fill is 100. Each step's
  velocity is taken again on a carry.
- Pattern step micro-timing `tim` is 0..99 % of the step.
- Tetrakt: a trigger restarts only the layers in its mask. Clear layers keep
  playing. Each layer latches its own trigger velocity. The trigger path
  already has a layer byte (`SEQ_TRIG_LAYER_MASK`, bits 0..3, 0 = the `lon`
  row). Today a Pattern step selects layers only through a `lon`
  step-automation entry.
- Step automation is queued from the step index that the cursor is on
  (`seq_queueStepAutomations(track, step)`). A generator cannot move
  automation today.
- Flash headroom is 21,884 B (S106). The arp type costs about 2.7 KB of code
  plus names.

---

## 1. Shared engine extensions (needed before the types)

Each type is still data plus one `build()`. These changes extend the
type-agnostic engine once, following lesson L2 ("generalize, never copy").
No engine branch depends on a type.

### E1 — `GEN_SLOT_SRC`: source-step routing

**Problem.** A generator that moves or copies steps (Rotate, the AutoVar
ornaments, SOM over a Pattern with p-locks) must take the whole step: note,
velocity, condition, roll, timing, rhythm, fill **and its automation**. Four
slots cannot hold seven specials. A rotated step that leaves its p-locks
behind is wrong.

**Design.** Add a pseudo-slot code `GEN_SLOT_SRC` (for example `0x81`, next to
`GEN_SLOT_COND_POS` `0x80`). Its stored byte is:

| Bits | Meaning |
|---|---|
| 0..6 | Source step 0..127: the Pattern step whose specials this output step inherits |
| 7 | `GEN_SRC_OWN_AUTO`: 0 = automation is read from the source step; 1 = automation stays on the output step's own index |

- `gen_readStep()` gains the Scene argument. `seq_stepRead()` already has it.
  When a type maps a SRC slot, it starts from
  `pat_readStepSpecials(scene, track, src)` instead of the defaults. The other
  slots then override fields. `pat_readStepSpecials()` is already read in TIM3
  through `seq_stepRead()`, so there is no new context risk.
- New TIM3 accessor `gen_autoStep(track, step)`. It returns the step whose
  automation plays: the SRC byte's step when the track routes and bit 7 is
  clear, else `step`. `seq_queueStepAutomations()` (including its
  `step_id` back-reference check), `seq_stepAutoCount()` and the ramp
  predictor's B-step read all go through it. Rule V1 then covers automation
  too: the trigger, the specials and the automation are routed together.
- The arp maps no SRC slot, so it is unchanged.

### E2 — `GEN_SLOT_ARTIC`: articulation index plus layer mask

**Problem.** Flams, drags, ruffs and lead-in rolls need roll, rhythm, fill
**and** timing together. That is four bytes, and they would take every slot.

**Design.** Add a pseudo-slot `GEN_SLOT_ARTIC` (`0x82`) and a new
`gen_type_desc_t` member `artic`. It points to a const table of up to 16
`gen_artic_t` rows. A type that needs none passes NULL.

```c
typedef struct {
    uint8_t mask;    /* PAT_SPECIAL_*_BIT of the fields this row overrides */
    uint8_t roll;    /* rlt 0..13 */
    uint8_t rhythm;  /* packed roll rhythm */
    uint8_t fill;    /* 0..100 */
    uint8_t timing;  /* 0..99 % */
} gen_artic_t;       /* 5 B; 80 B per 16-row table, flash */
```

Stored byte: bits 0..3 = row index (0 = keep what SRC or the defaults gave),
bits 4..7 = **Tetrakt layer mask** (0 = the `lon` row, as today; see E3).
Articulations are type data, like the field tables. The step byte selects one.

### E3 — Per-step Tetrakt layer mask in the step fire

- `pat_step_specials_t` gains `uint8_t layers` (0 = `lon`).
  `pat_readStepSpecials()` writes 0. Only `gen_applySpecial()` sets it, from the
  ARTIC nibble. The struct is only on the stack (no arrays of it exist), so
  this costs no RAM.
- `seq_firePlainStep()` ORs `sp->layers` into the flags it already passes to
  `seq_triggerVoiceEx()`. That function already sends non-zero flags through
  `voiceControl_noteOnLayers()` in the layers byte, and
  `instrumentManager_triggerTrack()` strips bits 4..7 before the Tetrakt.
  Hold and legato bits can sit in the same byte.
- Rolls: `seq_rollBegin()`'s first hit gets the same treatment. The repeats
  (`seq_processRollTicks()`, line ≈7623) need the mask per track:
  **`seq_rollLayers[7]`, +7 B SRAM1 (sign-off needed, owner sequencer.c)**.
  This mirrors `seq_liveLayers[]` in the overlay engine.
- A non-Tetrakt engine ignores bits 0..3 (current behaviour).
- Check at pre-implementation: does `seq_triggerVoiceEx()`'s
  `voiceControl_noteOff()` cut sounding layers on a Tetrakt?
  `seq_triggerVoiceLayers()` avoids that call on purpose (S096 P3 T1). If it
  does cut them, the step fire calls the layered trigger for a non-zero mask.

### E4 — "Keep" values after SRC

A type that inherits through SRC must be able to say "leave it" in an
override slot:

- `PAT_SPECIAL_VEL_BIT` slot value **0** = keep the inherited velocity.
- `PAT_SPECIAL_COND_BIT` or `GEN_SLOT_COND_POS` condition bits value **63**
  (`GEN_COND_KEEP`) = keep the inherited condition.

The arp never writes either: its velocity is ≥ 1 and its conditions are ≤ 41.
`gen_applySpecial()` skips them.

### E5 — Build helper `gen_inputLayers(track, scene, step)`

This returns the Tetrakt layer mask that the input step plays: its `lon`
step-automation value if it has one, else the slot's `lon` row. It returns 0
for any other engine. The track-to-slot mapping follows the existing rule
(track 7 → slot 5 on a Tetrakt; S104 P1). It uses the same target that
`LiveRecord.c` writes (`instrumentParam_make(slot,
TETRAKT_PARAM_LAYER_ON_INDEX)`). It is foreground only, and it joins
`gen_readInput()` / `gen_relMask()` / `gen_rand8()` in the list of allowed
build reads (§19.2).

### E6 — What does not change

Store (3,696 B), Scene bytes (77 B/Scene), AutoSave cells 76–77, sceneset
keys, the lanes, Morph, page cells, the held-step write, the pass rule, the
`ato` gate and the aux mechanism. A new type ID is only a new value in the
existing type byte.

---

## 2. Type 2 — SOM map (`som`)

### 2.1 What the old one was, and what changes

The archived SOM was a global generator. One X/Y position walked a 3×3 grid
of nine "map nodes". Each node held seven 16-point rows (Drum1, Drum2,
Drum3, Snare, Clap, ClHat, OpHat). It bilinearly mixed four nodes, added
hardware-RNG "flux", and fired a voice when the value passed that voice's
threshold. It never ran (`seq_SomModeActive` was never set).

The new SOM is a per-track generator type:

| Old | New |
|---|---|
| One global X/Y, `PAR_POS_X/Y` | Per-track `x`/`y` lanes. They are automatable and Morphable, and the Global Morph moves every track's X/Y together through its Morph endpoints |
| `fabsf(x)` folded the four quadrants together (a legacy bug: −X equals +X) | True bilinear interpolation over the 3×3 grid; the whole X/Y plane is used |
| RNG added per tick in TIM3 | The build is deterministic (`gen_rand8`). Flux becomes **probability conditions** on the borderline steps, so the pattern still changes every pass with no rebuild |
| `som_tick()` on every 8th of 128 sub-steps | 16 map positions per row; `res` sets how they map onto track steps |
| Ignored the Pattern | `mix`: replace, add to, or mask the track's Pattern |
| Data `[9][7][128]`, 93 % zeros (8,064 B) | `[9][7][16]` const, **1,008 B flash** |
| Page `SELECT_MODE_SOM_GEN` and four `PAR_*` | The Generator page; no new PAR, page or button code |

The archived `README.md` restore steps (page, PARs, `som_init()`) are **not**
followed. Only the node data and the interpolation idea are reused.

### 2.2 Fields

| # | name3 | long8 | Lane | Bits | Count | Def | Flags | Values |
|---|---|---|---|---|---|---|---|---|
| 1 | `x` | `X Pos   ` | 0 | 0..6 | 128 | 64 | ORDERED | 0..127 (64 = centre node) |
| 2 | `y` | `Y Pos   ` | 1 | 0..6 | 128 | 64 | ORDERED | 0..127 |
| 3 | `den` | `Density ` | 2 | 0..6 | 128 | 64 | ORDERED, OFF_ZERO | off, 1..127 |
| 4 | `flx` | `Flux    ` | 3 | 0..3 | 16 | 0 | ORDERED | 0..15 |
| 5 | `row` | `MapRow  ` | 3 | 4..6 | 8 | 0 | — | `aut` `D1 ` `D2 ` `D3 ` `Snr` `Clp` `CHt` `OHt` |
| 6 | `mix` | `InputMix` | 4 | 0..1 | 4 | 0 | — | `rpl` `add` `msk` `xor` |
| 7 | `res` | `MapRes  ` | 4 | 2..3 | 4 | 1 | ORDERED | `x2 ` ` x1` ` /2` ` /4` |

Aux (`lyr`, Tetrakt only, §2.5): `one` `kit` `k2 ` `adj`.

Flags: `GEN_F_PASS_WHEN_EMPTY` (`den` off means the Pattern plays),
`GEN_F_WRAPS`, `GEN_F_ATO_ON`.
Slot map: `GEN_SLOT_SRC`, `PAT_SPECIAL_VEL_BIT`, `PAT_SPECIAL_COND_BIT`,
`GEN_SLOT_ARTIC`. The artic table holds row 0 only; the slot carries the
Tetrakt layer nibble.

### 2.3 Build

For each output step `s` in `0..L−1`:

1. Map position `m`. With `x1`, `m = s mod 16`. With `x2`, `m = (2s) mod 16`
   (an 8-step cycle). With `/2` and `/4`, a map point lands on every 2nd or 4th
   step and the steps between are empty.
2. Value `v` (0..254): bilinear in Q7 over the four nodes around
   `(gx, gy) = (x·2/127, y·2/127)`, nodes `n = row·3 + col`, for row `r`
   (`aut` = the track's index; tracks 0..6 map to D1..OHt as in the old map).
3. Threshold `thr = 254 − 2·den`. Flux band `b = 8·flx`.
   - `v > thr + b`: hit, condition 0.
   - `thr < v ≤ thr + b`: hit, condition r60..r95, scaled by distance.
   - `thr − b < v ≤ thr`: hit, condition r10..r50.
   - Otherwise: no SOM hit.
4. Velocity `64 + v/4`, as in the old code (`som_tick()`).
5. Mix with the input hit `i(s)`:
   - `rpl`: SOM hits only.
   - `add`: input ∪ SOM. Input hits keep their own velocity and condition
     (VEL 0 and COND 63, keep).
   - `msk`: input hits survive only where SOM fires, which thins the Pattern.
     Flux gives the survivors probability conditions.
   - `xor`: SOM hits only where the input is empty (fills the gaps).
6. SRC = `s` with automation from the source (bit 7 = 0). Every step,
   including empty ones, inherits the Pattern step's note and p-locks, so a
   pitched or p-locked track keeps them.

Cost: ≤ 128 × (4 node reads + one Q7 lerp), plus one `gen_readInput()` per
step for the add/msk/xor modes.

### 2.4 Notes

- The old map rows describe the original LXR kit roles. On a track playing a
  Colloid or Katran, `row` is just a rhythm source. The names describe the
  map, not the instrument.
- The archived `SomData.c` also holds a second, commented-out map
  (`Node_0..8`, lines 1267–2491). It could be offered as map B for
  +1,008 B (open question S1).

### 2.5 Tetrakt (aux `lyr`)

| Value | Layers |
|---|---|
| `one` | One row (the `row` field). The layer nibble is 0, so `lon` and the input's lon automation decide |
| `kit` | A = D1, B = Snr, C = CHt, D = OHt. Each row is tested on its own; the mask is the rows that fire |
| `k2` | A = D1, B = D2, C = Clp, D = CHt |
| `adj` | A..D = `row`, `row+1`, `row+2`, `row+3` (mod 7) |

There is one trigger per step. The velocity is that of the strongest firing
row, and the flux condition is taken from the strongest firing row. On a
non-Tetrakt track `lyr` is ignored, and the page still shows it.

---

## 3. Type 3 — Rotate (`rot`)

### 3.1 What the old one was

The LXR had a per-track 4-bit rotation in `LengthRotate`. It was transient:
reset on transport start, applied as a cursor offset
(`seq_offsetTrackStepIndexForRotation()`). It was removed with the old
Pattern structures in S043. Euklid's `euklid_rotatePattern()` still exists,
but it is a destructive Pattern edit on the Euklid page.

The new Rotate is a **non-destructive** transform. It is stored per Scene, can
be Morphed, and can be automated per step. It is not a cursor offset, so it
combines with the track's play mode (`fwd`/`rev`/`pip`/`rnd`/`onc`) instead of
competing with it. Because of E1 every moved step takes its specials and
automation with it. A Tetrakt's `lon` locks travel too, so Rotate needs no
Tetrakt special case.

### 3.2 Fields

| # | name3 | long8 | Lane | Bits | Count | Def | Flags | Values |
|---|---|---|---|---|---|---|---|---|
| 1 | `rot` | `Rotate  ` | 0 | 0..6 | 128 | 64 | ORDERED, SIGNED | −64..+63 steps (mod L) |
| 2 | `scl` | `TimeScl ` | 1 | 0..3 | 11 | 5 | ORDERED | `/4 ` `/3 ` `/2 ` `2/3` `3/4` ` x1` `4/3` `3/2` ` x2` ` x3` ` x4` |
| 3 | `fld` | `Fold    ` | 1 | 4..6 | 8 | 0 | — | `off` `rev` `h-m` `h-r` `q-r` `inv` `h-i` `pal` |
| 4 | `ofs` | `SrcStart` | 2 | 0..6 | 128 | 0 | ORDERED | input start step 0..127 |
| 5 | `win` | `SrcLen  ` | 3 | 0..6 | 128 | 0 | ORDERED, OFF_ZERO | off (= L), 1..127 |
| 6 | `slc` | `Slices  ` | 4 | 0..3 | 16 | 0 | — | see §3.4 |
| 7 | `mrg` | `Merge   ` | 4 | 4..5 | 4 | 0 | — | `1st` `lud` `rol` `all` |

No aux. Flags: `GEN_F_WRAPS`, `GEN_F_ATO_ON`. There is no
`GEN_F_PASS_WHEN_EMPTY`, because the pass rule only looks at off-capable
fields and would pass a ×2 track whose `win` is off. At the defaults, Rotate
plays a step-for-step copy of the input.
Slot map: `GEN_SLOT_SRC`, `GEN_SLOT_ARTIC`, none, none.
Artic table: 0 keep, 1 `tim 34`, 2 `tim 50`, 3 `tim 67` (timing only), and
4–6 `rol` rows (rate 32, 32t, 64; fill 100; §3.3 step 5).

### 3.3 Build: output step `s` back to an input step

The transforms are applied in this order. Every step is a pure function, so
the build is O(L).

1. **Rotate:** `p = (s − rot) mod L`.
2. **Fold** (on the output timeline):
   - `rev`: `p = L−1−p`.
   - `h-m`: the 2nd half mirrors the 1st (`p ≥ L/2 → L−1−p`).
   - `h-r`: the 2nd half repeats the 1st.
   - `q-r`: every quarter repeats the 1st quarter.
   - `pal`: palindrome over 2 passes of L (`p` mirrored on odd halves).
   - `inv`: trigger inversion at the end; inverted hits take default
     specials and SRC = the position.
   - `h-i`: `inv` on the 2nd half only.
   The track's play mode still applies on top. `rev` is here because content
   reversal composes with `rot` and `slc`. A cursor reversal does not.
3. **Slices** (`slc`, §3.4): reorder fixed-size blocks of `p`.
4. **Time scale:** input position `q = p × k`, with `k` from `scl` (×2 = twice
   as fast).
   - Compress (`k > 1`): output step `p` covers input `[p·k, (p+1)·k)`. Several
     input hits can fall in one output step. `mrg` decides:
     - `1st`: the first one.
     - `lud`: the loudest.
     - `rol`: a roll whose rate matches the hit spacing (×2 → 32, ×3 → 32t,
       ×4 → 64; artic rows 4–6).
     - `all`: the first one, plus a ghost-roll mark when more hits were merged.
   - Expand (`k < 1`): input step `i` lands at output `i / k`. The fraction is
     0, ⅓, ½ or ⅔ for every listed ratio: ¾ gives ⅓ and ⅔, ⅔ gives ½, and ½,
     ⅓ and ¼ give 0. The fraction becomes artic rows 1–3, so expanded hits play
     on the exact sub-step. Rows 1–3 set only timing; the inherited condition
     stays.
   - An input step that already has its own `tim` keeps it. Where both exist,
     the position row wins (open question R2).
5. **Source window:** input step `= (ofs + (q mod W)) mod 128`, `W = win`
   (off → L). This gives loop-a-region and stutter, and it lets the input be
   longer or shorter than the output. Example: expand a 16-step Pattern ×½
   over a 32-step track with `win 16`. Steps past the track length are valid
   sources (the stored data is there; it just isn't played).
6. **Write:** trigger = the input trigger (inverted by `inv`). SRC = input
   step, bit 7 = 0 (p-locks travel).

### 3.4 Slice orders (`slc`)

`off`; `sw2` `sw4` `sw8` (swap neighbour pairs of 2/4/8-step slices);
`rv4` `rv8` (reverse the slice order); `st2` `st4` `st8` (every 2nd slice
repeats the one before: stutter); `1st` (every 4-step slice plays slice 0);
`rn4` `rn8` (seeded shuffle; `gen_rand8`, fixed until a lane changes);
`skp` (play slices 0, 2, 1, 3: the "skip" order); `gp4` (every 4th slice
silent: a gap); `lst` (the last slice repeats over the final quarter). That
makes 16 values. A slice past L is left as it is.

### 3.5 Behaviour notes

- **Live rotation.** Step automation on lane 0 rotates while the Pattern
  plays (one rebuild within 2 ms). The step-automation restore at bar or stop
  returns to the Scene value. That replaces the old "transient rotation" with
  something that can be recorded.
- **Morph.** `rot`, `scl` and `ofs` are ORDERED, so a Morph sweep walks
  through the rotations, time scales and window starts.
- **Conditions travel with the step.** A moved `1:4` step still plays on the
  first pass, but at its new position.

---

## 4. Type 4 — AutoVar (`avr`)

### 4.1 Concept

AutoVar reads the track's steps and adds musical variation around them. It
adds ghost notes, flams, drags, ruffs, lead-in rolls, anticipations and
phrase-end fills. Most of these are placed with conditions, so the Pattern
changes from pass to pass or only plays when the PERF fill is held. **It
never deletes or moves an input hit unconditionally.** Input hits are
rewritten only to (a) give a hit the opposite condition of a variation that
replaces it, or (b) chain a probabilistic anchor to its lead-in (§4.6).

### 4.2 Fields

| # | name3 | long8 | Lane | Bits | Count | Def | Flags |
|---|---|---|---|---|---|---|---|
| 1 | `amt` | `Amount  ` | 0 | 0..6 | 128 | 0 | ORDERED, OFF_ZERO |
| 2 | `orn` | `Ornament` | 1 | 0..2 | 8 | 0 | — |
| 3 | `plc` | `Placemnt` | 1 | 3..6 | 16 | 1 | — |
| 4 | `led` | `LeadLen ` | 2 | 0..2 | 8 | 0 | ORDERED |
| 5 | `cnd` | `VarCond ` | 2 | 3..6 | 16 | 0 | — |
| 6 | `fil` | `Fill    ` | 3 | 0..3 | 16 | 0 | OFF_ZERO |
| 7 | `fcd` | `FillCond` | 3 | 4..6 | 8 | 0 | — |

Lane 4 is unused, so it is not automatable. Aux: `lyr` (the Tetrakt layer
plan, §4.8).
Flags: `GEN_F_PASS_WHEN_EMPTY` (`amt` off **and** `fil` off means the Pattern
plays), `GEN_F_WRAPS`, `GEN_F_ATO_ON`.
Slot map: `GEN_SLOT_SRC`, `PAT_SPECIAL_VEL_BIT`, `PAT_SPECIAL_COND_BIT`,
`GEN_SLOT_ARTIC`.

**`orn` — what is added:**

| Value | Ornament | Realisation (artic row, §4.5) |
|---|---|---|
| `gst` | Ghost note | one soft, short hit |
| `flm` | Flam | grace hit on step s−1 at `tim` ≈ 88 %, soft, very short |
| `drg` | Drag | 64th roll on s−1 from 50 %: 2 grace hits into the anchor |
| `ruf` | Ruff | 64th roll on s−1 from 25 %: 3 grace hits |
| `r16` | Lead roll 16ths | rate 16 over `led` steps before the anchor, crescendo |
| `r32` | Lead roll 32nds | rate 32 likewise |
| `r3t` | Lead roll 32t | rate 32t likewise |
| `mix` | Mixed | seeded choice: flams on downbeat anchors, ghosts on 16ths, drags on backbeats, rolls on the phrase end |

**`plc` — where ornaments go.** Anchors are input hits. A candidate is an
**empty** input step.

| Value | Rule |
|---|---|
| `pre` | before every hit |
| `pac` | before accents (velocity in the top quarter of the track's input range, or ≥ 100 when all are equal) |
| `pdn` | before downbeats (beats 1 and 3) |
| `pbk` | before backbeats (beats 2 and 4) |
| `p1s` | before the first hit of each bar |
| `pst` | after hits (pickups and echoes) |
| `pa±` | before and after accents |
| `off` | 8th off-beats ("&") that are empty |
| `e-a` | 16th "e"/"a" positions that are empty |
| `gap` | the middle of the longest gaps |
| `syn` | anticipation: a copy of the anchor one 16th early; the anchor gets the opposite condition (§4.6) |
| `lbk` | lay-back: a copy of the anchor at `tim` 34 % (late); the anchor gets the opposite condition |
| `end` | the last beat of every bar |
| `phr` | the last bar of the phrase (L) only |
| `odd` | odd bars only (bar 2, 4 …: call and response) |
| `any` | every empty step, weighted by metric position |

**`led` — lead length** ("rolls ahead of full triggers"): `aut`, `½`, `1`,
`2`, `3`, `4`, `6`, `8` steps. With `aut`, a flam, drag or ruff uses ½ step
(inside s−1), a lead roll uses 2 steps and a ghost uses 1. For `pst`, it is
the distance after the hit.

**`cnd` — when ornaments play:**
`all` `fil` `!fl` `1:2` `2:2` `4:4` `evo` `r30` `r50` `r70` `!1-` `1:-`
`lop` `!lp` `alt` `rnd`.

- `evo` (evolve): each ornament gets one of `1:4` / `2:4` / `3:4` / `4:4` by
  seeded rank, so each of the four repeats sounds different and `4:4` gets the
  largest share.
- `alt`: ornament k alternates `1:2` / `2:2`.
- `rnd`: each ornament gets r30..r70 at random.

**`fil` — phrase-end fill.** Region × style:
`off`; `¼`, `½` or `1` bar × `rol` (roll build), `dns` (every 16th, ghosted),
`stt` (stutter: repeat the region's first beat), `brk` (break: drop the input
hits in the region except the last one before the downbeat); and `crs`
(crescendo 64th roll on the last beat only). That gives 14 values plus 2
spare.

**`fcd` — fill condition:** `fil` (only while the PERF fill is held), `2:2`,
`4:4`, `1:-`, `!1-`, `lop`, `r50`, `all`.

### 4.3 Metric model

- A bar is 16 track steps (`NUM_STEPS_PER_BAR`) and a beat is 4 track steps,
  counted in the track's own steps whatever its scale. The phrase is L. A
  track whose L is not a multiple of 16 has a last bar of `L mod 16` steps,
  and its "phrase end" is that bar's end.
- Position weight: 4 for the bar downbeat, 3 for beat 3, 2 for beats 2 and 4,
  1 for "&", 0 for "e"/"a". It is used for `mix`, `gap`, `any` and the
  selection order.
- Input classification (one `gen_readInput()` per active step): velocity,
  accent, rlt, condition, and the sus window (`gen_relMask()`).

### 4.4 Build

1. Read the input hits, accents and sus windows. On a Tetrakt, also read the
   layer masks (E5).
2. **Anchors and candidates** from `plc`. A candidate must be empty in the
   input and not inside a sus/s-l window (a first trigger would end the hold),
   and it must not be claimed by an earlier candidate.
3. **Selection:** `count = round(amt/127 × candidates)`. Candidates are taken
   in order of the score `weight × 32 + gen_rand8(seed, k)`. The result is
   deterministic, so a commit writes what plays.
4. **Realisation** per `orn` (§4.5):
   - trigger
   - SRC = the anchor, bit 7 = 1 (note and specials from the anchor;
     automation stays on the output step's own index, so an added ghost does
     not repeat the anchor's p-locks one step early)
   - VEL by the rules in §4.7
   - COND from `cnd`
   - ARTIC row plus the layer nibble
5. **Fill** (when `fil` is not off): region = the last ¼, ½ or 1 bar of the
   phrase. The style writes the region's steps under `fcd` (§4.6). Fill steps
   take priority over ornaments in the region.
6. Every untouched step gets SRC = itself (bit 7 = 0) with the "keep" values,
   so the input plays unchanged.

### 4.5 Articulation table (16 rows, `gen_artic_t`)

| Row | Name | Overrides | roll | fill | tim | Use |
|---|---|---|---|---|---|---|
| 0 | keep | — | | | | untouched steps |
| 1 | plain | roll, fill, tim | 0 | 100 | 0 | clears an inherited roll on an added hit |
| 2 | ghost | roll, fill, tim | 0 | 40 | 0 | `gst`, `dns` |
| 3 | grace | roll, fill, tim | 0 | 10 | 88 | `flm` |
| 4 | grace-wide | roll, fill, tim | 0 | 15 | 75 | `flm` when `led` ≥ 1 |
| 5 | drag | roll, rhythm, fill, tim | 64 | 45 | 50 | `drg`: hits at 50 / 75 % |
| 6 | ruff | roll, rhythm, fill, tim | 64 | 70 | 25 | `ruf`: hits at 25 / 50 / 75 % |
| 7–9 | lead 16 / 32 / 32t | roll, rhythm, fill | 16 / 32 / 32t | 100 | 0 | lead rolls; fill 100 so they carry step to step |
| 10 | lead 64 | roll, rhythm, fill | 64 | 100 | 0 | `rol` fill top end, `crs` |
| 11 | push | tim | — | — | 0 | `syn` (its own step; listed for the doc) |
| 12 | lay-back | tim | — | — | 34 | `lbk` |
| 13 | stutter | roll, fill | 32 | 50 | 0 | `stt` |
| 14–15 | spare | | | | | |

The rhythm bytes (bits 7..4 cycle, bit 3 halve/double, bits 2..0 full count)
for drag, ruff and the last lead step are chosen at pre-implementation with
the host roll tests. The aim is grace hits softer than the anchor and lead
rolls whose last hits land double.

Roll mechanics this relies on:
- A lead roll over n steps is n consecutive steps with the same rate and
  rhythm and fill 100, so it carries.
- The anchor is a plain step, so it ends the roll with its own hit.
- Each lead step's VEL is applied on the carry, which builds the crescendo.
- Drag and ruff start late with `tim` and stop before the anchor because of
  their fill.

### 4.6 Conditions: one trigger per step

A store row plays **one** trigger with **one** set of specials. Rules:

- **Ornament on an empty step:** it takes `cnd`. If its anchor is conditional
  and `cnd = all`, it takes the anchor's condition, so a flam's grace never
  plays without its main.
- **Probabilistic anchor** (`r10..r95`) **with a lead-in directly before it:**
  the lead-in takes the anchor's probability and the anchor becomes `lst` (26),
  so both play or neither does. This only applies when no other conditional
  step lies between them.
- **Replacement** (`syn`, `lbk`, fill `brk`, and `stt` where the stutter is
  silent): the input hit gets the opposite of the variation's condition. The
  pairs are `fil`↔`!fl`, `1:2`↔`2:2`, `1:-`↔`!1-` and `lop`↔`!lp`. A
  condition with no opposite (`4:4`, `evo`, `rN`) cannot be undone without
  breaking the `lst` chain: a `!ls` step resets the flag. With such a
  condition, replacement styles fall back to **add only**. The page shows the
  fallback; it is never silent.
- **Where an input hit and a variation hit share a step,** the input's
  specials play.

### 4.7 Velocity rules (fixed; `vel` is not a field, open question A1)

| Event | Velocity |
|---|---|
| ghost | anchor × 3/8, at least 8 |
| flam grace | anchor × 1/2 |
| drag / ruff | anchor × 0.45, with the rhythm doubling the last hit |
| lead roll step j of n | anchor × (0.35 + 0.5·j/n) |
| fill `dns` | 0.4 × the region's mean; beats at 0.7 |
| pushed or laid-back copy | the anchor's velocity |

There is also seeded ±6 humanise on added hits only.

### 4.8 Tetrakt: four layers handled separately (aux `lyr`)

When the track's slot runs a Tetrakt, AutoVar reads each input step's layer
mask (E5). It can then treat the four samples as four sub-voices and send
every added hit to chosen layers through the ARTIC nibble (E2, E3). Layers
outside the mask keep sounding, which is the Tetrakt's own retrigger rule.

| `lyr` | Plan |
|---|---|
| `inp` | Added hits use their anchor's layers (as a one-voice track) |
| `ind` | **Independent:** each layer's own sub-pattern (the input hits whose mask has that layer) is analysed and varied separately, four passes. The results are merged per step |
| `>A` `>B` `>C` `>D` | Every added hit (ornaments and fill) plays on that one layer, for example a rim or ghost sample on D |
| `nxt` | An added hit plays on the layer after the anchor's lowest (A→B→C→D→A). A flam grace and its main are then on different samples, so the grace is not faded out by the main's retrigger |
| `spl` | Ghosts and graces on the next layer; rolls and fills on the anchor's layers |

Rules for merging in `ind` (one trigger per step):
1. An input hit and an added hit on the same step: the layers are combined
   only when the added one is plain (row 1 or 2). It then plays at the input
   hit's velocity. A roll, flam or drag that collides is dropped.
2. Two added hits: the one with the higher position weight wins. Ties go to
   the lower layer.
3. A layer's lead roll uses that layer's own mask on every repeat
   (`seq_rollLayers[]`, E3).

On a non-Tetrakt track the nibble is 0 and `lyr` is ignored. A Tetrakt track
whose input has no `lon` locks reads the slot's `lon` row for every step, so
`ind` sees one shared mask and acts like `inp`.

---

## 5. Costs

| Item | Cost | Region | Owner | Sign-off |
|---|---|---|---|---|
| `seq_rollLayers[7]` (E3) | +7 B | SRAM1 | sequencer.c | **needed** |
| `pat_step_specials_t.layers` (E3) | stack only (8 → 9 B per local) | — | PatternData.h | — |
| SOM node data | +1,008 B (+1,008 B with map B) | flash | GeneratorSom.c | — |
| Artic tables | 80 B per type (Rotate, AutoVar; SOM 5 B) | flash | type files | — |
| `gen_type_desc_t.artic` | +4 B per registry row | flash | GeneratorEngine.h | — |
| Code (estimate from the arp's ≈2.7 KB) | SOM ≈1.5 KB, Rotate ≈2 KB, AutoVar ≈4–5 KB, engine E1–E5 ≈0.8 KB, names ≈0.4 KB | flash | — | — |
| **Flash total (estimate)** | **≈10–11 KB of the 21,884 B headroom** | | | flag |
| Store, Scene bytes, AutoSave | 0 | | | |
| DSP / render | 0 | | | |
| TIM3 | E1: one byte read per step event for a routed track using SRC; E3: one OR | | | |
| Build time | each O(L ≤ 128); AutoVar `ind` four passes plus E5 reads | | | measure against 300 µs with the build probe (trace `p`, n 26) |

---

## 6. Host tests (one module per type, plus engine laws)

The tests compile the production `.c` under `GEN_HOST_TEST` (L13).

- **Engine (`gen_engine.c`, new GE laws):**
  - SRC inherits all seven specials.
  - VEL 0 and COND 63 keep.
  - ARTIC overrides exactly its mask.
  - The layer nibble reaches `sp->layers`.
  - `gen_autoStep()` returns src or self according to bit 7.
  - The arp's output is unchanged (regression).
- **SOM (`gen_som.c`):**
  - x/y at the 9 node centres reproduce each node's row exactly.
  - The interpolation is monotone between nodes.
  - `den` off passes.
  - Flux bands give the right `rN` ranges.
  - The four mix modes on a fixed input.
  - `res` mapping.
  - Tetrakt `kit` masks.
- **Rotate (`gen_rot.c`):**
  - `rot` round trip (`+n` then `−n` gives the identity).
  - Every `fld` and `slc` value on a 16- and a 13-step track.
  - Expand ¾ and ⅔ give exact position rows.
  - Compress `mrg` rules.
  - `win`/`ofs` past L.
  - SRC bit 7 = 0 everywhere.
- **AutoVar (`gen_avr.c`):**
  - No input hit is lost without its opposite condition.
  - Lead rolls carry (same rate and rhythm, fill 100) and end on the plain
    anchor.
  - `amt` 0 with `fil` off passes.
  - `cnd` falls back to add-only for conditions without an opposite.
  - The `lst` chain for probabilistic anchors.
  - Nothing is added inside a sus window.
  - Tetrakt `ind` merge rules.
  - Determinism: the same lanes give the same output.
- **Sequencer (host or device):**
  - A layered step fire.
  - Roll repeats keep their layer mask.
  - Automation routed through `gen_autoStep()`, including the ramp predictor's
    B step.

---

## 7. Suggested phasing

1. **P1, engine:** E1–E5 and the GE laws. The arp regression must be
   bit-identical.
2. **P2, Rotate:** E1 only (SRC, plus position rows). It is the smallest
   check that p-locks travel.
3. **P3, SOM:** node data repacked to `[9][7][16]` by a script under `tools/`
   (from `archive/som/SomData.c`); then the type.
4. **P4, AutoVar:** without Tetrakt (`lyr` fixed to `inp`), then the Tetrakt
   plans and `seq_rollLayers[]`.
5. **Device tests:**
   - Rotate with p-locks and Tetrakt `lon` locks.
   - SOM X/Y Morph sweep.
   - AutoVar `fil` held from PERF.
   - Flam audibility on Tetrakt (same layer vs `nxt`).
   - Build probe worst case.

---

## 8. Open questions

- **S1:** Offer map B (the commented-out second map, +1,008 B)? If yes, where
  does the selector go? SOM's aux holds `lyr`. Options: a `row` value set, or
  `mix` widened to 3 bits taking one `res` bit.
- **S2:** SOM default `mix`. `rpl` is the classic behaviour; `add` is safer
  when choosing the type over an existing Pattern.
- **R1:** Should Rotate's `rot` move by **whole steps only** (as drafted) or
  also by sub-steps through the position rows (⅓, ½ or ⅔ step nudges, which
  spends `fld` bits)?
- **R2:** Expand with an input step that has its own `tim`: should the
  position row win (as drafted) or should the two be added, capped at 99?
- **A1:** AutoVar has 7 fields. Which matters more on the page: `fcd` (a
  separate fill condition) or a `vel` ornament-dynamics field? The draft keeps
  `fcd` and fixes the dynamics by rule.
- **A2:** Should AutoVar's `lyr` also apply to the fill (`rol` hits cycling
  layers A→D per repeat)? That needs a per-hit layer rotation in
  `seq_processRollTicks()`, which is a sequencer behaviour, not a store value.
- **A3:** Two generators on one track (for example Rotate then AutoVar) are
  not possible with one type byte per track. Is that wanted later? It would
  need a chain in the engine. It is out of scope here.
- **E1 check:** the looper and live record on a SRC-routed track. The looper
  captures what plays, and live record writes the input. The pre-implementation
  must confirm neither reads automation by cursor index outside
  `seq_queueStepAutomations()`.
- **E3 check:** whether `voiceControl_noteOff()` in `seq_triggerVoiceEx()` cuts
  sounding Tetrakt layers (§1 E3).

---

## 9. Statements this would make out of date (for the user to update)

- `MEMORY.md`, Binding Rules → Sequencer → **Pattern generators (S106)**: the
  type list, "the routed read routes trigger and specials together" (it now
  also routes automation through SRC), and the allowed build reads.
- `PATTERN_GENERATORS.md`:
  - §1 ("the arpeggiator, the first and currently only non-off type")
  - §3.1 registry table
  - §3.1 `gen_type_desc_t` (new `artic` member)
  - §4 build-context reads (`gen_inputLayers()`)
  - §8 / §8.1 (`gen_readStep()` signature, SRC, ARTIC, keep values)
  - §9.3 (now one of three pseudo-slots)
  - §19.2 constraints list
  - §22 ("Four special slots … cannot be expressed": SRC partly lifts this)
  - §23 constants
- `archive/som/README.md`: "To bring it back" would no longer be the path. The
  data moves into a generator type.
- `PATTERN_DYNAMIC_STACK.md` / `sequencer.h` comments on `pat_step_specials_t`
  (new `layers` byte) and on step-automation queueing (routed through
  `gen_autoStep()`).
- `TETRAKT_MODULE_REFERENCE.md`: a Pattern step can now pick layers without a
  `lon` lock (generator output only).
