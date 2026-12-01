# Pattern Generators Reference

How the per-track pattern generator engine works as firmware on the
LXR-02. This document covers the type-agnostic infrastructure:
the data model, the registry, the engine cycle, the routed read, Scene
targets (layout B), Morph, the Generator page, the step-automation
overlay, the aux field, copy/clear, live input hooks, adding new types,
RAM budget, and reuse lessons from the two failed implementations.

For the arpeggiator, the first and currently only non-off type, see
`ARPEGGIATOR_GENERATOR.md`. For the Pattern system that generators
read as input, see `PATTERN_DYNAMIC_STACK.md`. For Scene automation
that drives the generator lanes, see `MODULE_INTERCHANGE_SPEC.md`.

- **Sessions:** S106 P1 (concept, two failed runs), S106 P6 (consolidated
  design), S106 P7 (pre-implementation, engine build), S106 P8
  (arp type, completing the engine-side hooks), S106 P9 (Step Multiple,
  live arp, follow-ups F1–F3).
- **Files:**

| File | Role |
|---|---|
| `Core/Bank/Scene/Pattern/GeneratorEngine.h` | Engine header: constants, stored type byte layout, type/field descriptor structs, type flags, field flags, `gen_build_ctx_t`, masks, all public API prototypes |
| `Core/Bank/Scene/Pattern/GeneratorEngine.c` | Engine: registry, store, masks, rebuild cycle, service pass, buildNow, routed read (`gen_readStep()`), field get/set/merge/text, Morph (`gen_morphLanes()`), effective lanes, type change (`gen_setType()`), aux accessors, step overlays, build probe |
| `Core/Bank/Scene/Pattern/GeneratorArp.c` | The arpeggiator type: field table, value names, `gen_arpBuild()`, `gen_arpLiveNote()`, registry row `gen_typeArp`, Step Multiple tables |
| `Core/Bank/Scene/SceneData.h` | `scene_gen_settings_t` (the stored generator bytes), `scene_setGenByte()`, `scene_getGenSettings()`, offsets |
| `Core/Bank/Scene/SceneModTargets.h/.c` | Layout B lane target IDs, `sceneModTarget_genLaneOf()` / `genLaneId()` / `genLaneRetarget()`, kind `SCENE_MOD_TARGET_KIND_GEN_LANE` |
| `Core/Sequencer/sequencer.c` | `seq_stepRead()` (the routed read), `gen_tracksSwitched()` calls at Scene switches, the ato gate (`seq_stepAutomationCount()`), live arp state |
| `Core/Menu/menu.c` | Generator page: type cell, field cells, aux cell, step display, held-step editing |
| `Core/Sequencer/LiveRecord.c` | V6 (legato recording on `GEN_F_LEGATO_INPUT` tracks), V8 (echo-mark suppression on routed tracks) |
| `Core/Bank/Scene/presetMorphEngine.c` | Morph amount resolution (the slot's amount for `gen_morphLanes()`) |
| `tools/dsp_test/modules/gen_engine.c` | Host tests GE-* (engine laws) |
| `tools/dsp_test/modules/menu_genfield.c` | Host tests GF-* (field get/set/text) |

---

## 1. Concept

A **pattern generator** is a per-track, per-Scene transform: it reads
the track's Pattern (the **input**) and writes a RAM **output** that
the sequencer plays in place of the Pattern. It lives entirely in the
foreground; TIM3 (the step interrupt) only reads the finished output
through byte loads. The engine is type-agnostic: every shared mechanism
— the Scene bytes, the five automatable lanes, Morph, the menu cells,
the routed read, the notification hooks — is in the engine, never
per-type. A type is data: a registry row, a field table, and one
`build()` function, all in a single source file.

### 1.1 Design Principles

These emerged from S106 P1's two failed implementations and guided the
successful P7 build.

- **Reuse before adding:** every piece of infrastructure that the
  codebase already has (Scene bytes, automation targets, Morph, the
  menu's cell model, the Pattern read, the sequencer's step fire) is
  reused, not duplicated. A generator adds nothing that is already
  provided by another module.
- **Generalize, never copy:** when a mechanism needed adaptation (the
  routed read, the ato gate, the type change), the engine provides one
  copy that every type shares.
- **Data, not code:** a type is a `gen_type_desc_t` row and a
  `gen_field_desc_t` table. The page, the Morph, the pass test, the
  field editing, the target underline, the held-step write, the lane
  automation, the aux field — all type-agnostic. A type supplies only
  `build()` and optionally `aux`.
- **One file per type:** `GeneratorArp.c` contains everything specific
  to the arpeggiator. A new type adds a file; it never touches the
  engine file.
- **Tests compile firmware text:** host tests `#include` the production
  `.c` files under `GEN_HOST_TEST`, exercising the same machine code
  paths, not test-only reimplementations.

---

## 2. Data Model

### 2.1 The Store (RAM, SRAM1)

The device-wide store holds the generated output for all seven tracks.

| Array | Type | Size | Description |
|---|---|---|---|
| `gen_trig[7][16]` | `uint8_t` | 112 B | Trigger bits: bit `s & 7` of byte `s >> 3` for step `s` |
| `gen_spec[7][128][4]` | `uint8_t` | 3,584 B | Four specials per step per track, in the type's slot_map order |

**Total store: 3,696 B** (RAM row S, SRAM1).

A build writes specials first, then trigger bytes, so TIM3 reads at
most one torn step (design rule G11). The writer is
`gen_rebuildTrack()` (foreground only). Readers: `gen_readStep()` (TIM3
and foreground), `gen_outputBit()` (foreground, the page LED).

### 2.2 Scene Generator Settings (`scene_gen_settings_t`)

Each Scene stores 77 bytes of generator configuration in
`scene_settings_t.gen`:

```
scene_gen_settings_t {
    uint8_t type[7];                 // 7 B: stored type byte per track
    uint8_t lane[7][5];             // 35 B: Normal lane image per track
    uint8_t lane_morph[7][5];       // 35 B: Morph lane image per track
}
```

**Total: 77 B per Scene** (`SCENE_GEN_BYTES`).

Byte offsets for `scene_setGenByte()`:
- `SCENE_GEN_OFFSET_TYPE` = 0: the type bytes, 7 B
- `SCENE_GEN_OFFSET_LANE` = 7: the Normal lanes, 35 B
- `SCENE_GEN_OFFSET_MORPH` = 42: the Morph lanes, 35 B

All writes go through `scene_setGenByte()`, which triggers AutoSave,
card-clean and the engine notification (`gen_sceneSettingChanged()`).
Reads go through `scene_getGenSettings()`.

### 2.3 The Stored Type Byte

Each track's type byte (`type[track]`) packs three fields:

```
bit 7         bit 6..3            bit 2..0
┌───┐  ┌───────────────────┐  ┌───────────┐
│ato│  │ aux (type-specific)│  │ type id   │
└───┘  └───────────────────┘  └───────────┘
```

| Field | Mask | Description |
|---|---|---|
| type id | `GEN_TYPE_MASK` = `0x07` | Registry index (0 = off, 1 = arp). Append-only. |
| aux | `GEN_AUX_MASK` = `0x78`, shift 3 | Type's non-automatable 4-bit value (the arp's Step Multiple). Not a lane: not automatable, not Morphed, no held-step override. A type change writes its default. |
| ato | `GEN_ATO_BIT` = `0x80` | Step-automation reads from the Pattern when on (G3). Off = the generator's output plays without reading step-automation entries. |

### 2.4 Lanes

Each track has **five 7-bit lanes** (`GEN_LANES = 5`), stored once in
the Normal image and once in the Morph image. A lane is a byte where
one or more fields are bit-packed. No field spans two lanes (design
rule D8). A lane is automatable when the played type has at least one
field on it (`gen_laneInUse()`).

Each lane is a Scene automation target (layout B, §6). The Normal lane
is the value the menu's field cells edit; the Morph lane is the
endpoint the Morph interpolates toward.

### 2.5 Foreground State

Small (~140 B, RAM row R):

| Variable | Description |
|---|---|
| `gen_requestMask` | Bit t = track t needs a rebuild (volatile; starts `0x7F` for boot) |
| `gen_builtType[7]` | The type id each row was built from (the change test) |
| `gen_builtLane[7][5]` | The lane image each row was built from |
| `gen_builtLen[7]` | The effective length each row was built from |
| `gen_stepOverride[7][5]` | Lane overlay values from step-automation drain |
| `gen_overrideMask` | 64-bit mask: bit `track * 5 + lane` = overlay active |
| `gen_patSceneDirty` | 32-bit mask: bit s = Scene s's Pattern changed (any context) |
| `gen_uiChanged` | Bit t = track t rebuilt since the menu took the mask |
| `gen_checkCursor` | Round-robin track for the effective-lane comparison |
| `gen_overrideClearPending` | Transport restore sets this; `gen_service()` applies it |

### 2.6 TIM3-Visible Masks

Four volatile byte masks, written in the foreground under PRIMASK,
read by TIM3 without locking:

| Mask | Bit t set when | Consumer |
|---|---|---|
| `gen_activeMask` | The played Scene's type for track t is not off | `seq_stepRead()`, the ato gate |
| `gen_readyMask` | The store row is valid for the played Scene (G10) | `gen_readStep()`, `gen_outputBit()` |
| `gen_passMask` | The built lanes fall through to the Pattern (G22) | `seq_stepRead()`, `gen_trackRoutes()` |
| `gen_atoOffMask` | Active and ato is off (G3) | `seq_stepAutomationCount()` |

---

## 3. The Registry

### 3.1 gen_type_desc_t

Each registered type is a `gen_type_desc_t`:

| Member | Type | Description |
|---|---|---|
| `short3` | `const char *` | 3-character display name (e.g. `"arp"`) |
| `full8` | `const char *` | 8-character display name (e.g. `"Arpegitr"`) |
| `fields` | `const gen_field_desc_t *` | Pointer to the field descriptor table |
| `field_count` | `uint8_t` | Number of fields (max `GEN_FIELDS_MAX` = 7) |
| `flags` | `uint8_t` | Type flags (§3.3) |
| `slot_map[4]` | `uint8_t` | Which `PAT_SPECIAL_*_BIT` each store slot carries |
| `build` | function pointer | `void (*build)(const gen_build_ctx_t *)` — the one type-specific function |
| `aux` | `const gen_field_desc_t *` | Optional aux field descriptor (or NULL) |

The registry is a static array `gen_registry[GEN_TYPE_COUNT]` indexed
by stored type id. The order is the storage schema — **append only**.
An unknown id decodes as off (`gen_typeDesc()` returns `&gen_typeOff`).

Currently registered:

| ID | Constant | Row | File |
|---|---|---|---|
| 0 | `GEN_TYPE_OFF` | `gen_typeOff` | `GeneratorEngine.c` |
| 1 | `GEN_TYPE_ARP` | `gen_typeArp` | `GeneratorArp.c` |

Host builds (`GEN_HOST_TEST`) supply `gen_hostRegistry[]` instead, so
each host module registers only the types its test laws need.

### 3.2 gen_field_desc_t

Each field is a `gen_field_desc_t`:

| Member | Type | Description |
|---|---|---|
| `name3` | `const char *` | 3-character label for the page cell |
| `long8` | `const char *` | 8-character label (the page's cursor row) |
| `names` | `const char (*)[4]` | Optional value-name table (count entries of 3 chars), or NULL to show the number |
| `lane` | `uint8_t` | Which of the 5 lanes carries this field (0–4) |
| `shift` | `uint8_t` | Bit position within the lane byte |
| `bits` | `uint8_t` | Width in bits |
| `count` | `uint8_t` | Number of values (1–128); stored range 0..count−1 |
| `def` | `uint8_t` | Default value written at type selection |
| `flags` | `uint8_t` | Field flags (§3.4) |

A field's value is read by `gen_fieldGet(f, lane)` and written by
`gen_fieldSet(f, value, lane)`. `gen_fieldMergeLane()` replaces one
field in a lane byte while preserving the others (the held-step write).
`gen_fieldText3()` formats a 3-character display string.

### 3.3 Type Flags

Flags on `gen_type_desc_t.flags`:

| Flag | Value | Description |
|---|---|---|
| `GEN_F_PASS_WHEN_EMPTY` | `0x01` | When every field that has an off value is off, the track plays its Pattern (G22). The pass test uses `gen_fieldIsOff()`. |
| `GEN_F_WRAPS` | `0x02` | The build depends on the effective track length. `gen_service()` checks length changes in addition to lane changes. |
| `GEN_F_LEGATO_INPUT` | `0x04` | LiveRecord writes s-l (sus+legato) for overlapping note-on events (V6), enabling legato continuity in the arp. |
| `GEN_F_SUSTAIN_ON` | `0x08` | `gen_setType()` sets the track's sustain mode on when this type is selected (V9). |
| `GEN_F_ATO_ON` | `0x10` | `gen_setType()` writes ato = 1 in the type byte at every type change. A type without it starts with ato off. |

### 3.4 Field Flags

Flags on `gen_field_desc_t.flags`:

| Flag | Value | Morph behaviour | Off rule |
|---|---|---|---|
| (none) | `0x00` | Switches at 50% | No off concept |
| `GEN_FIELD_ORDERED` | `0x01` | Steps linearly by value index | (depends on other flags) |
| `GEN_FIELD_OFF_ZERO` | `0x02` | To/from 0 switches at 50% | Value 0 is off |
| `GEN_FIELD_SIGNED` | `0x04` | (with ORDERED) steps by signed value | Shows value − 64; combined with OFF_ZERO, 0 shows "off" |
| `GEN_FIELD_OFF_MID` | `0x08` | ORDERED to/from off switches; non-off steps through numbers | Middle value m = count/2 − 1 is off; below = negative, above = positive; −2→+2 passes 0, never off |

The off and sign flags are decoded in one place:
`gen_fieldIsOff(f, value)` and `gen_fieldNumber(f, value)`. The Morph,
the pass rule, the page text, and the arp's interval reads all use
these two functions instead of decoding independently.

**OFF_MID detail:** For count 128, m = 63: value 0 = −63, value 62 = −1,
value 63 = off, value 64 = 0, value 127 = +63. A knob turned from off
reaches −1 one way and 0 the other, never the far end of the range
(unlike OFF_ZERO, where 0 = off puts −63 adjacent to off).

---

## 4. The Build Context (`gen_build_ctx_t`)

When the engine calls `d->build(&ctx)`, the context carries:

| Member | Description |
|---|---|
| `track` | 0–6 |
| `scene` | The played Scene index |
| `len` | Effective track length 1–128 |
| `lane` | Pointer to the 5 effective lanes (after Morph and overlay) |
| `seed` | Hash of track + scene + lanes, for `gen_rand8()` |
| `trig` | Pointer to `PATTERN_TRACK_BYTES` (16) zeroed trigger bytes; the build sets bits |
| `spec` | Pointer to `gen_spec[track]`: `[128][4]` bytes, the build writes its slot_map specials |
| `aux` | The aux field's current value (`gen_auxGet()`) |

The build reads the Pattern through `gen_readInput()` (one step's
decoded specials), `gen_relMask()` (the bitmap of empty-but-rel steps),
and `pat_isStepActive()`. It writes `ctx->trig` and `ctx->spec` only;
the engine publishes the trigger bytes byte-by-byte to the store after
the build returns.

**Budget:** `GEN_BUILD_BUDGET_US` = 300 µs on TIM2. `gen_buildNow()`
respects this budget; `gen_service()` builds one track per pass.

---

## 5. Engine Cycle

### 5.1 gen_service() — the 500 Hz pass

Called every 2 ms by the front-panel cadence, after `patSvc_tick()` has
applied every queued Pattern edit of that pass:

1. **Pattern-dirty scan:** reads and clears `gen_patSceneDirty`; for
   each set bit, every track playing that Scene gets a rebuild request.
2. **Override clear:** applies a pending transport restore
   (`gen_overrideClearPending`): every track with an overlay gets a
   rebuild request; the overlay mask is zeroed.
3. **Effective-lane comparison:** one track (round-robin) compares its
   current effective lanes and (for a `GEN_F_WRAPS` type) its effective
   length against `gen_builtLane` and `gen_builtLen`. A mismatch
   requests a rebuild.
4. **One rebuild:** the first requested track in `gen_requestMask` is
   rebuilt via `gen_rebuildTrack()`.

One rebuild per pass bounds the foreground cost and avoids starving the
500 Hz cadence of its other work.

### 5.2 gen_buildNow() — switch-time burst

Called at Scene-switch time with a mask of the switched tracks. Builds
requested tracks within the `GEN_BUILD_BUDGET_US` budget (300 µs on
TIM2); tracks beyond the budget stay requested for `gen_service()` and
remain silent (not ready, G10) until built.

### 5.3 gen_rebuildTrack()

The single rebuild path:

1. Clears `gen_requestMask` for this track.
2. Refreshes TIM3 masks (`gen_refreshMasks()`).
3. If the type is off or has no build: returns (the masks already
   cleared ready and pass).
4. Resolves effective lanes (`gen_effectiveLanes()`).
5. Gets the effective track length.
6. Records what it's building from (type, lanes, length) for
   `gen_service()`'s comparison test.
7. Tests pass-through (`gen_passes()`): if every off-capable field is
   off and `GEN_F_PASS_WHEN_EMPTY` is set, sets `gen_passMask` and
   `gen_readyMask` and returns.
8. Otherwise: zeroes a local trigger image, fills `gen_build_ctx_t`,
   calls `d->build(&ctx)`.
9. Copies trigger bytes to the store one at a time (the tearing rule:
   TIM3 reads at most one torn step).
10. Clears `gen_passMask`, sets `gen_readyMask`.
11. Sets `gen_uiChanged` for the page LEDs.

### 5.4 Notifications

| Function | Called from | Context | Action |
|---|---|---|---|
| `gen_tracksSwitched(mask)` | Scene switch code | Any (PRIMASK) | Clears ready, requests rebuild, refreshes masks |
| `gen_sceneSettingChanged(scene, track)` | `scene_setGenByte()` | Foreground | Refreshes masks, requests rebuild; type change clears ready |
| `gen_sceneReplaced(scene)` | Scene load, copy | Foreground | Calls `gen_tracksSwitched()` for every track playing that Scene |
| `gen_patternChanged(scene)` | `pat_markSceneDirty()` | Any (PRIMASK) | Sets `gen_patSceneDirty` bit; `gen_service()` resolves it |

---

## 6. Scene Targets — Layout B

Generator lanes are Scene automation targets in the **layout B**
namespace. Layout B reuses freed target IDs from audio-out and shuffle
parameters, so surviving targets keep their IDs.

### 6.1 Target IDs

35 lane targets (7 tracks × 5 lanes) are mapped into the existing
target index space:

| Index range | Count | Lanes |
|---|---|---|
| 8–13 | 6 | Tracks 0–1 lane 0 through track 1 lane 0 (k 0–5) |
| 35–63 | 29 | Remaining lanes k 6–34 |

`sceneModTarget_genLaneId(track, lane)` encodes a (track, lane) pair
as its target ID. `sceneModTarget_genLaneOf(id, &track, &lane)` decodes
it, returning 1 for a lane ID and 0 for anything else.

Target kind: `SCENE_MOD_TARGET_KIND_GEN_LANE`. Lane rows carry no
name strings; the formatters use the type's field names from the
registry.

### 6.2 Step-Automation Overlay

When step-automation fires on a lane target, the sequencer calls
`gen_setStepOverride(track, lane, value)`: the value enters
`gen_stepOverride` and its bit is set in `gen_overrideMask`, then a
rebuild is requested. The rebuild's `gen_effectiveLanes()` returns the
override instead of the Morphed lane for each active overlay.

A menu edit of a field drops its lane's overlay
(`gen_clearStepOverride()`). A transport restore (bar boundary or stop)
sets `gen_overrideClearPending`, and `gen_service()` zeros the mask and
requests a rebuild for every affected track.

### 6.3 The ato Gate (G3)

When ato is off (`gen_atoOffMask` bit set), `seq_stepAutomationCount()`
returns 0 for the track: the step event reads no automation entries
from the Pattern, so the generator's output plays un-modified. When
ato is on, the Pattern's step-automation entries drive the generator's
lanes through the normal drain, overriding the Scene lanes per step.

### 6.4 Retargeting (Track Copy)

`sceneModTarget_genLaneRetarget()` moves a copied lane to the
destination track: a lane of the copied track becomes the same lane of
the destination; a lane of any other track stays where it is (entries
driving another track's arp keep doing so). The lane's voice_slot is
the track (0–6), not the instrument slot.

---

## 7. Morph

The engine provides type-agnostic Morph in `gen_morphLanes()`. The
five Normal lanes and five Morph lanes are interpolated per-field
according to the slot's resolved Morph amount
(`presetMorph_getResolvedVoiceAmount()`). Track 7 (the global track)
uses slot 6 (the shared instrument slot).

Interpolation rules per field:

| Flags | Rule |
|---|---|
| `ORDERED`, neither side off | Linear interpolation in field numbers (`gen_fieldNumber()` → step → `gen_fieldFromNumber()`). For OFF_MID, −2 → +2 passes through 0, never off. |
| Any off-capable field with one side off | Switches at 50% (amount ≥ 128 → endpoint) |
| Unordered (no `ORDERED` flag) | Switches at 50% |

A type supplies no Morph code. The engine's field-wise Morph handles
every type's lanes through the descriptor flags.

---

## 8. The Routed Read

`seq_stepRead()` in `sequencer.c` is the single decision point for
every step the sequencer fires. Its priority:

1. **Live arp armed** (`seq_liveArpMask`): the mailbox's note,
   velocity and len, with the step multiple's micro-timing. Every
   reader (the step event, the deferred re-read, the ramp predictor,
   the muted probe) sees the same note.
2. **Generator active and not passing** (`gen_activeMask & ~gen_passMask`):
   calls `gen_readStep(track, step, sp)`, which returns the generated
   trigger bit and fills `*sp` from the store's four slots.
3. **Otherwise:** reads from the Pattern
   (`pat_readStepSpecials()` / `pat_isStepActive()`).

**Critical rule (V1):** the trigger test and every roll-sensitive
specials read are routed together. An input step's sus/rel must never
act on the generator's output notes — route one, route both.

### 8.1 gen_readStep()

Initialises `*sp` to defaults (note 63, velocity 100, fill 100, the
rest 0), then applies the type's four `slot_map` entries through
`gen_applySpecial()`. Returns the trigger bit (0 while not ready, G10).

`gen_applySpecial()` handles the special `GEN_SLOT_COND_POS` (§9.3):
a byte that packs a condition (bits 0–5) and a sub-step position code
(bits 6–7). The position becomes micro-timing via `gen_posTiming[]`:
code 1 = 34%, 2 = 50%, 3 = 67% of the step.

---

## 9. The Aux Field

### 9.1 Concept

A type may declare one non-automatable 4-bit value stored in bits 3–6
of the type byte. It is not a lane: not automatable, not Morphed, no
held-step override. It costs no Scene byte, no AutoSave cell and no
sceneset key because it shares the type byte's spare bits.

### 9.2 Accessors

| Function | Description |
|---|---|
| `gen_auxDesc(scene, track)` | Returns the type's aux `gen_field_desc_t *`, or NULL |
| `gen_auxGet(scene, track)` | The value, clamped to `count - 1` (0 with no descriptor) |
| `gen_auxSet(scene, track, value)` | Writes through `scene_setGenByte()`, keeping type id and ato |

A type change writes the aux field's default (`gen_setType()`). The
Generator page shows it on sub-page 1 beside ato (`PAR_GEN_AUX`).

### 9.3 GEN_SLOT_COND_POS

The Step Multiple (the arp's aux field) needs per-note timing within a
step. A fifth store slot would cost 896 B (7 × 128). Instead, the
condition slot's two spare bits carry a position code:

| Bits | Content |
|---|---|
| 0–5 | Condition (0–36, the Pattern's condition codes) |
| 6–7 | Position code: 0 = on the step, 1 = ⅓, 2 = ½, 3 = ⅔ |

`gen_posTiming[4]` = `{0, 34, 50, 67}`: the step event's existing
micro-timing deferral places the note. 34% and 67% round the third up
so truncation lands on the exact tick for every even step length
(1/16 = 24 ticks: 8, 12, 16); at worst one tick late.

---

## 10. Type Change (`gen_setType()`)

When a type is selected (from the Generator page or a preset apply):

1. If the type is unchanged: nothing happens (lanes are kept).
2. Resets Normal and Morph lanes to the type's field defaults.
3. Writes the type byte: type id | ato from `GEN_F_ATO_ON` |
   aux default from `d->aux->def`.
4. If `GEN_F_SUSTAIN_ON` and this is a primary write: sets the
   track's sustain mode on (`pat_setTrackSustain()`).
5. If this is the track's played Scene: releases held notes
   (`seq_releaseTrackHolds(track, 0)`).

All lane and type writes go through `scene_setGenByte()`, which triggers
AutoSave, card-clean and the engine notification. A type-agnostic
operation: no type-specific code runs.

---

## 11. The Generator Page

The Generator page (menu.c) has two sub-pages:

### Sub-page 0: Fields

- **Row 0:** Type cell (PAR_GEN_TYPE): cycles through registered types.
- **Rows 1–7:** Up to `GEN_FIELDS_MAX` (7) field cells, one per
  `gen_field_desc_t` in the type's table. Each cell reads and writes
  through `gen_fieldGet()`/`gen_fieldSet()`.
- **Step LEDs:** show `gen_outputBit()` — the generated output for a
  routed track, the Pattern bit otherwise.
- **Held-step editing:** when steps are held, turning a field knob
  writes the lane byte of each held step's automation entry using
  `gen_fieldMergeLane()` — the field is replaced while other fields in
  the same lane are preserved. The override for that lane is cleared
  so the edit takes effect immediately.

### Sub-page 1: Ato and Aux

- **Ato cell** (PAR_GEN_ATO): toggles `GEN_ATO_BIT` in the type byte.
- **Aux cell** (PAR_GEN_AUX): visible when the type has an aux
  descriptor (`gen_auxDesc()` ≠ NULL). Reads and writes through
  `gen_auxGet()`/`gen_auxSet()`. Shows the descriptor's
  3-character names.

### Field underline

When the user selects a step-automation target that is a generator
lane, `gen_fieldsOfTarget()` returns a bitmask of the fields on that
lane. The page underlines those fields to show which knobs drive the
target.

---

## 12. Pass-Through (G22)

When `GEN_F_PASS_WHEN_EMPTY` is set and every field that has an off
value (`GEN_FIELD_OFF_ZERO` or `GEN_FIELD_OFF_MID`) reads as off via
`gen_fieldIsOff()`, the track passes through: `gen_passMask` is set,
`gen_readyMask` is set, and `seq_stepRead()` falls through to the
Pattern. The arp uses this so that with all three intervals off (off =
no interval set), the Pattern plays unmodified — the generator is
present but transparent.

---

## 13. Effective Lanes and Step Overlays

`gen_effectiveLanes(track, scene, out)` resolves the five lanes a
track plays:

1. Field-wise Morph of Normal and Morph images at the slot's Morph
   amount (`gen_morphLanes()`).
2. For each lane with an active overlay (`gen_overrideMask`), the
   overlay value replaces the Morphed value.

The overlays come from step-automation entries that target generator
lanes. `gen_setStepOverride()` writes an overlay and requests a
rebuild. `gen_clearStepOverride()` removes one (a menu edit).
`gen_clearAllStepOverrides()` (called from TIM3 or the main loop at
transport restore) sets a pending flag; `gen_service()` applies it
within 2 ms.

---

## 14. Copy and Clear

Track copy (copyOps.c) copies the generator bytes through
`scene_setGenByte()` for the destination Scene and track. Lane
automation entries are retargeted by `sceneModTarget_genLaneRetarget()`:
the source track's lanes map to the destination track; other tracks'
lanes stay.

A type change to off clears the lanes (they are reset to the off
type's defaults, which are all zero). There is no separate
generator-clear operation.

---

## 15. Live Input Hooks

### 15.1 Legato Recording (V6)

When `GEN_F_LEGATO_INPUT` is set, `LiveRecord.c`'s
`liveRec_holdValue()` writes s-l (sustain + legato) for overlapping
note-on events on the track. This enables the arp's legato continuity:
a second note pressed while the first is held records the overlap as a
sustain-legato step, not a plain step.

### 15.2 Echo-Mark Suppression (V8)

On routed tracks, LiveRecord suppresses echo marks (the visual
feedback of live-recorded steps on the step LEDs), because the page
shows the generated output, not the Pattern input.

### 15.3 Sustain Specials (S106 P4/P5)

Sustain, legato, sustain-legato and release are roll-special values
the sequencer interprets. They are inputs to the generator, not
generator-specific features, but the arp is their primary consumer:

| Roll value | Constant | Class | Description |
|---|---|---|---|
| 10 | `SEQ_ROLL_SUS` | `SEQ_ROLL_IS_HOLDS` | Sustain: holds the note open |
| 11 | `SEQ_ROLL_LEG` | `SEQ_ROLL_IS_LEGATO` | Legato: continues position from previous window |
| 12 | `SEQ_ROLL_SL` | Both | Sustain + legato: holds open and continues |
| 13 | `SEQ_ROLL_REL` | `SEQ_ROLL_IS_REL` | Release: on an empty step, closes a sustain window |

Class macros: `SEQ_ROLL_IS_RATE(r)` (1–9, the rate rolls),
`SEQ_ROLL_IS_HOLDS(r)` (sus, s-l), `SEQ_ROLL_IS_LEGATO(r)` (leg, s-l),
`SEQ_ROLL_IS_REL(r)`.

---

## 16. Repeatable Random (`gen_rand8`)

`gen_rand8(seed, k)` returns a deterministic random byte for the given
seed and step index k. A rebuild with the same lanes and scene
produces the same random sequence, so a commit writes what plays.
The seed is a hash of track, scene, and lane values (computed in
`gen_rebuildTrack()`). Used by the arp's rnd/shf directions and rnd/rha
velocity patterns.

---

## 17. Build Probe (DEV only)

Allocated only with `DEV_MODE_LOGGING`. Measures DWT cycle spans of
each type build and each `gen_buildNow()` call, plus the number of
builds per window. Emitted every `GEN_PROBE_WINDOW` (2,048)
`gen_service()` passes (~4 s at 500 Hz) as trace stage 'p' records
n = 26 (largest single build, cycles), 27 (largest `gen_buildNow()`
call, cycles), 28 (builds in the window). Consumer:
`tools/diagnostic_tools/decode_devlogs.py` ('p', n 26..28). RAM: row P,
12 B.

---

## 18. AutoSave v4

The generator's Scene bytes occupy AutoSave cells 76 and 77
(SCENE_GEN_BYTES = 77, so two 64-byte cells cover it; cell 76 = bytes
0–63, cell 77 = bytes 64–76). These cells are part of the AutoSave
stage cache, which grew from 2,048 to 2,122 B for the generator
addition. The sceneset keys for generator bytes are `gen_type`,
`gen_lane`, and `gen_lane_morph`; a card sceneset with these keys
restores the generator state.

Cells 76–152 are live (the range grew from 76 to 153 total cells).

---

## 19. Adding a New Generator Type

### 19.1 Checklist

1. **Choose the next type ID:** append to the `GEN_TYPE_*` enum
   (`GeneratorEngine.h`). Increment `GEN_TYPE_COUNT`.
2. **Create a file** (`GeneratorNewType.c`): define the
   `gen_field_desc_t` table, the value-name arrays, the registry row
   (`gen_type_desc_t`), and the `build()` function. Optionally define
   an `aux` descriptor.
3. **Register:** add the extern declaration to `GeneratorEngine.h`, add
   the pointer to `gen_registry[]` in `GeneratorEngine.c`.
4. **Flags:** set the type flags (`GEN_F_*`) according to the type's
   behaviour. Set `GEN_F_PASS_WHEN_EMPTY` if the type should fall
   through when all off-capable fields are off.
5. **Slot map:** choose which four specials the type writes (note,
   velocity, fill, condition are typical). If the type needs sub-step
   positioning, use `GEN_SLOT_COND_POS` for the condition slot.
6. **Host tests:** add a host test module under
   `tools/dsp_test/modules/` that `#include`s the type's `.c` file
   under `GEN_HOST_TEST`. Register only the types the test needs in
   `gen_hostRegistry[]`.
7. **No engine changes required** for the page, the Morph, the pass
   test, the lane automation, the type change, or the aux field — all
   are type-agnostic.

### 19.2 Constraints

- **Field count:** max `GEN_FIELDS_MAX` = 7 (the page's row count).
- **Lane count:** 5 lanes (`GEN_LANES`). No field spans two lanes.
- **Store slots:** 4 specials per step (`GEN_SPECIAL_SLOTS`).
- **Aux field:** one 4-bit value (16 values max). One per type.
  Not automatable, not Morphed, no held-step override.
- **Build budget:** 300 µs worst-case. The build runs in the foreground
  at 500 Hz cadence; a slow build starves the front panel.
- **Registry order is permanent:** the stored type id cannot change
  once deployed. Append only.
- **One build() per type:** the engine calls it; the type does not
  call back into the engine except through `gen_readInput()`,
  `gen_relMask()`, `gen_rand8()`, and `pat_isStepActive()`.

---

## 20. Reuse Lessons (S106 P1)

Session 106 had two failed implementations before the successful P7
build. The lessons are guards for future work:

| ID | Lesson |
|---|---|
| L1 | Reuse before adding: every instrument already has Scene bytes, automation targets and a Morph. The generator reuses all of these. |
| L2 | Generalize, never copy: a one-time broadening of the routed read is worth more than per-type branches. |
| L3 | Copying multiplies size: the first failed run copied step-fire logic per type and quadrupled the flash estimate. |
| L13 | Tests compile firmware text: `#include` the production `.c` under `GEN_HOST_TEST`. A test-only reimplementation drifts from the firmware. |
| L14 | Extractable logic: the arp's build reads Pattern data only through the engine's helpers, never through raw Pattern arrays. This lets host tests supply mock Patterns through the same helpers. |

The full 18 lessons are in `106_SESSION_HANDOFF_LOG.md` §16.

---

## 21. RAM Budget

| Row | What | Size |
|---|---|---|
| S | gen_trig + gen_spec (store) | 3,696 B |
| R | Foreground state (masks, built cache, overlays, cursors) | ~140 B |
| P | Build probe (DEV only) | 12 B |
| (Scene) | scene_gen_settings_t × 17 Scenes | 77 × 17 = 1,309 B |
| (AutoSave) | Cells 76–77 in stage cache | 128 B (two 64-B cells) |

The generator store is the largest single allocation. The arp build
uses ~140 B of stack locals for the sequence lists (two `int16_t`
arrays of `ARP_MAX_NOTES` = 32).

---

## 22. Known Limits and Future Work

- **Seven types maximum** (3-bit type id, `GEN_TYPE_MASK = 0x07`).
  Extending the id would require a type-byte format change and a
  migration path.
- **Four special slots** per step. A type that needs more specials
  (e.g. two independent notes per step) cannot be expressed without
  increasing the store width, which costs 896 B per additional slot.
- **One rebuild per service pass.** A Scene with all seven tracks
  active and changing takes 7 passes (~14 ms) to rebuild fully. The
  `gen_buildNow()` burst at switch time mitigates this, but its budget
  is 300 µs.
- **Aux field limited to 4 bits** (16 values). A type needing a wider
  non-automatable parameter must find another storage location.
- **No generator for the global track** (track 7): the engine assumes
  7 tracks (0–6). Track 7 (Colloid) has no generator slot.

---

## 23. Quick Reference: Constants

| Constant | Value | Description |
|---|---|---|
| `GEN_LANES` | 5 | Automatable lanes per track |
| `GEN_SPECIAL_SLOTS` | 4 | Specials stored per step |
| `GEN_FIELDS_MAX` | 7 | Maximum field cells on the page |
| `GEN_TYPE_MASK` | `0x07` | Type id bits (0–2) |
| `GEN_AUX_SHIFT` | 3 | Aux field bit position |
| `GEN_AUX_MASK` | `0x78` | Aux field bits (3–6) |
| `GEN_ATO_BIT` | `0x80` | Ato bit (7) |
| `GEN_LANE_AUX` | 5 | Marker lane for aux (not a real lane index) |
| `GEN_SLOT_COND_POS` | `0x80` | Slot map entry: condition + position |
| `GEN_POS_SHIFT` | 6 | Position code shift within the cond+pos byte |
| `GEN_POS_COND_MASK` | `0x3F` | Condition bits within the cond+pos byte |
| `GEN_BUILD_BUDGET_US` | 300 | Build time budget (µs on TIM2) |
| `GEN_F_PASS_WHEN_EMPTY` | `0x01` | Type flag: pass through when empty |
| `GEN_F_WRAPS` | `0x02` | Type flag: build depends on length |
| `GEN_F_LEGATO_INPUT` | `0x04` | Type flag: legato recording |
| `GEN_F_SUSTAIN_ON` | `0x08` | Type flag: set sustain at type selection |
| `GEN_F_ATO_ON` | `0x10` | Type flag: ato on at type selection |
| `GEN_FIELD_ORDERED` | `0x01` | Field flag: linear Morph |
| `GEN_FIELD_OFF_ZERO` | `0x02` | Field flag: value 0 is off |
| `GEN_FIELD_SIGNED` | `0x04` | Field flag: signed display |
| `GEN_FIELD_OFF_MID` | `0x08` | Field flag: middle value is off |
| `SCENE_GEN_BYTES` | 77 | Scene generator settings size |
| `NUM_TRACKS` | 7 | Tracks with generator slots |
| `NUM_STEPS` | 128 | Maximum steps per pattern |
