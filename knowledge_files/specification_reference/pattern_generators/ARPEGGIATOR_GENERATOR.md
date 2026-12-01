# Arpeggiator Generator Reference

How the arpeggiator pattern generator (`arp` / `Arpegitr`, the first
generator type) works as firmware on the LXR-02. This document covers
the registry entry, the field table, the Pattern arp build, the
direction and velocity algorithms, the live MIDI arp, track interactions,
Morph behaviour, host tests and known limits.

For the generator engine that hosts this type, see
`GeneratorEngine.h/.c`; for the Pattern system the arp reads as input,
see `PATTERN_DYNAMIC_STACK.md`; for the Colloid instrument's gate
machine that the arp's sus/leg/s-l steps drive, see
`COLLOID_MODULE_REFERENCE.md` section 4.

- **Sessions:** S106 P8 (the arp type, build, field table, registry row,
  host tests GA-1..GA-14), S106 P9 (the live arp MNM_ARP, live arp
  clock, follow-ups F1 velocity per retrigger, F2 octaves 0..+7,
  F3 off-in-middle intervals, Step Multiple aux field, host tests
  GA-15..GA-22 and LA-1..LA-12).
- **Type:** `GEN_TYPE_ARP` (registry ID 1). The first and currently only
  non-off generator type. Registered as an append-only entry in
  `gen_registry[]` (`GeneratorEngine.c`).
- **Files:**

| File | Role |
|---|---|
| `Core/Bank/Scene/Pattern/GeneratorArp.c` | The arp type: field table, value names, the Pattern arp build (`gen_arpBuild()`), the live arp note source (`gen_arpLiveNote()`), the registry row `gen_typeArp` |
| `Core/Bank/Scene/Pattern/GeneratorEngine.h` | Engine header: type and field descriptor structs, type flags, field flags, shared helpers, `gen_arp_live_note_t`, `gen_arpTrackIsArp()` / `gen_arpLiveNote()` prototypes |
| `Core/Bank/Scene/Pattern/GeneratorEngine.c` | Engine: registry, `gen_morphLanes()`, `gen_setType()` (V9/V10), `gen_readStep()`, `gen_service()`, `gen_effectiveLanes()`, the pass rule, TIM3 masks |
| `Core/MIDI/MidiNoteModes.h/.c` | `MNM_ARP` note mode: held keys, `midiNoteMode_arpKeyOn()` / `arpKeyOff()`, the publish path to the sequencer mailbox |
| `Core/Sequencer/sequencer.c` | Live arp clock: `seq_liveArp*` state, `seq_processLiveArpTicks()`, `seq_liveArpStepEvent()`, `seq_stepRead()` mailbox route, `seq_liveArpBegin/Set/End/TakeFired` API |
| `Core/Sequencer/LiveRecord.c` | V6 (`liveRec_holdValue()`: overlapping notes record s-l on a GEN_F_LEGATO_INPUT track), V8 (echo marks suppressed on routed tracks) |
| `tools/dsp_test/modules/gen_arp.c` | Host tests GA-1..GA-22 |
| `tools/dsp_test/modules/seq_rollclass.c` | Host tests LA-1..LA-12 (live arp clock) |

---

## 1. Overview

The arpeggiator is the first Pattern Generator type. A generator lives
per track and per Scene: it reads the track's Pattern (the input) and
writes trigger bits and four specials per step into a device-wide store,
which the sequencer plays in place of the Pattern. The engine is
type-agnostic (`GeneratorEngine.c`); the arp is data plus one build
function in its own file (`GeneratorArp.c`), so later types add files,
not engine branches.

### 1.1 Registry

| Field | Value |
|---|---|
| Enum | `GEN_TYPE_ARP = 1` (append-only; 0 = `GEN_TYPE_OFF`) |
| Short name | `arp` (3 characters) |
| Full name | `Arpegitr` (8 LCD cells; Q10) |
| Flags | `GEN_F_PASS_WHEN_EMPTY` &#124; `GEN_F_WRAPS` &#124; `GEN_F_LEGATO_INPUT` &#124; `GEN_F_SUSTAIN_ON` &#124; `GEN_F_ATO_ON` |
| Slot map | note, velocity, fill (len), condition+position |
| Build | `gen_arpBuild()` |
| Aux | Step Multiple (`gen_arpAux`) |

**Flag semantics:**

- `GEN_F_PASS_WHEN_EMPTY` (0x01): when every interval (in1, in2, in3)
  is off, the track plays its Pattern unmodified (G22). The arp never
  reaches `gen_arpBuild()` in this state.
- `GEN_F_WRAPS` (0x02): the build depends on the effective track length
  (windows wrap at L_t). A length change triggers a rebuild.
- `GEN_F_LEGATO_INPUT` (0x04): live record writes `SEQ_ROLL_SL`
  (sustain-legato) for overlapping notes (V6), so a held key followed by
  another key records the Pattern input the arp expects.
- `GEN_F_SUSTAIN_ON` (0x08): choosing the arp type on a track
  automatically sets that track's sustain mode on in the primary Scene
  (V9), because the arp's input windows depend on sus/s-l steps.
- `GEN_F_ATO_ON` (0x10): choosing the arp type writes the ato (auto)
  bit into the type byte, so the track plays step automation from the
  Pattern (the input's condition, velocity, note).

---

## 2. Field Table

Seven fields packed into five 7-bit lanes. No field spans two lanes.
The table is `gen_arpFields[7]` in `GeneratorArp.c`.

### 2.1 Intervals: in1, in2, in3

| Property | Value |
|---|---|
| Index | ARP_F_IN1 (0), ARP_F_IN2 (1), ARP_F_IN3 (2) |
| Lane | 0, 1, 2 (each occupies a full lane) |
| Bits | 7 (shift 0) |
| Count | 128 values (0..127) |
| Default | 63 (off) |
| Flags | `GEN_FIELD_ORDERED` &#124; `GEN_FIELD_OFF_MID` |
| Names | None (numeric display) |

**Encoding (S106 P9 F3, GEN_FIELD_OFF_MID):** the middle value is off.
For 128 values, `m = count / 2 - 1 = 63`:

| Raw value | Meaning |
|---|---|
| 0..62 | Semitones -63 .. -1 (value - 63) |
| 63 | Off |
| 64 | 0 (the root, unison; value - 64) |
| 65..127 | Semitones +1 .. +63 (value - 64) |

A knob turned from off reaches -1 one way and 0 (the root) the other,
never the far end of the range. The decode uses `gen_fieldIsOff()` and
`gen_fieldNumber()` from the engine.

**Display:** `off`, `-NN`, ` 0` (no sign), `+NN`.

**Morph:** ORDERED fields step in shown numbers (semitones). Moving from
-2 to +2 passes through 0, never through off. Off on either endpoint
switches at 50%.

### 2.2 Octaves: oct

| Property | Value |
|---|---|
| Index | ARP_F_OCT (3) |
| Lane | 3 |
| Bits | 3 (shift 4; bits 4..6 of lane 3) |
| Count | 8 values (0..7) |
| Default | 0 |
| Flags | `GEN_FIELD_ORDERED` |
| Names | `  0`, ` +1`, ` +2`, ` +3`, ` +4`, ` +5`, ` +6`, ` +7` |

**Meaning (S106 P9 F2):** value n is the number of octaves above the
played one the sequence climbs through. The total octave count is n + 1
(the played octave plus n above it). The sequence repeats the intervals
in each octave: interval offset + 12 * octave, for octave 0 .. n.
A negative interval stays below its own octave's root and moves up
with it.

**Morph:** ORDERED, steps by index (one octave per Morph step).

### 2.3 Direction: dir

| Property | Value |
|---|---|
| Index | ARP_F_DIR (4) |
| Lane | 4 |
| Bits | 3 (shift 4; bits 4..6 of lane 4) |
| Count | 8 values (0..7) |
| Default | 0 (up) |
| Flags | None |
| Names | `up `, `dn `, `u-d`, `out`, `in `, `skp`, `rnd`, `shf` |

See section 4 for the full algorithm of each direction.

**Morph:** no ORDERED flag; switches at 50%.

### 2.4 Velocity: vel

| Property | Value |
|---|---|
| Index | ARP_F_VEL (5) |
| Lane | 4 |
| Bits | 4 (shift 0; bits 0..3 of lane 4) |
| Count | 16 values (0..15) |
| Default | 0 (--- / as played) |
| Flags | None |
| Names | `---`, `h-l`, `l-h`, `hll`, `hhl`, `lhl`, `hl3`, `tre`, `cin`, `zig`, `zag`, `rup`, `rdn`, `pk `, `rha`, `rnd` |

See section 5 for the full specification of each velocity pattern.

**Morph:** no ORDERED flag; switches at 50%.

### 2.5 Note Length: nln

| Property | Value |
|---|---|
| Index | ARP_F_NLN (6) |
| Lane | 3 |
| Bits | 4 (shift 0; bits 0..3 of lane 3) |
| Count | 16 values (0..15) |
| Default | 15 (100%) |
| Flags | `GEN_FIELD_ORDERED` |
| Names | `  1`, `  2`, `  3`, `  5`, `  8`, ` 12`, ` 17`, ` 23`, ` 29`, ` 37`, ` 45`, ` 54`, ` 64`, ` 75`, ` 87`, `100` |

**Meaning:** the nln percent table (`gen_arpNlnPct[]`): the step's len
special as a percentage, controlling the note's gate length via the
sequencer's `seq_lenStart()` window. The values are 1, 2, 3, 5, 8, 12,
17, 23, 29, 37, 45, 54, 64, 75, 87, 100 percent of one step.

**Morph:** ORDERED, steps by index.

### 2.6 Lane Packing Summary

| Lane | Bits 6..4 | Bits 3..0 |
|---|---|---|
| 0 | in1 (7 bits, full lane) | |
| 1 | in2 (7 bits, full lane) | |
| 2 | in3 (7 bits, full lane) | |
| 3 | oct (3 bits) | nln (4 bits) |
| 4 | dir (3 bits) | vel (4 bits) |

### 2.7 Defaults

When `gen_setType()` writes the arp type for a track, all five lanes
(Normal and Morph) are reset to: intervals off (raw 63), oct 0, dir up
(0), vel --- (0), nln 100 (index 15, raw 0x0F). The type byte gets
ato on (`GEN_ATO_BIT`). A newly chosen arp passes through (all intervals
off, GEN_F_PASS_WHEN_EMPTY) until the user sets an interval.

---

## 3. Step Multiple (aux field)

The arp's aux field, `mul` / `StepMult` (S106 P9; `gen_arpAux`). The
aux field occupies bits 3..6 of the type byte
(`GEN_AUX_MASK = 0x78`). It is not a lane, so it is never automatable,
never Morphed, and has no held-step override. A type change writes its
default.

### 3.1 Values

Seven lengths in length order (the knob always lengthens one way):

| Index | Name | Steps | Sixths (m6) | Description |
|---|---|---|---|---|
| 0 | `  1` | 1 | 6 | One note per step (default) |
| 1 | ` 2t` | 1 1/3 | 8 | Triplet 2 |
| 2 | ` 1d` | 1 1/2 | 9 | Dotted 1 |
| 3 | `  2` | 2 | 12 | Two steps |
| 4 | ` 4t` | 2 2/3 | 16 | Triplet 4 |
| 5 | `  3` | 3 | 18 | Three steps |
| 6 | ` 3d` | 4 1/2 | 27 | Dotted 3 |

The internal representation is sixths of a step (`gen_arpMul6[]`), so
every in-step position is 0, 1/3, 1/2 or 2/3 of a step.

### 3.2 Position Encoding

A note's position inside its step (the fraction from the step multiple)
maps to the store's position code packed in the condition slot's spare
bits (`GEN_SLOT_COND_POS = 0x80, GEN_POS_SHIFT = 6`):

| Sixth | Code | Position |
|---|---|---|
| 0 | 0 | On the step |
| 1 | 1 | A third of the step |
| 2 | 1 | A third of the step |
| 3 | 2 | Half of the step |
| 4 | 3 | Two thirds of the step |
| 5 | 3 | Two thirds of the step |

The read (`gen_readStep()`) turns a non-zero code into micro-timing
(`gen_posTiming[]`: 34, 50, 67%), so the step event's existing
shuffle/micro-timing deferral places the note.

---

## 4. Pattern Arp Build (`gen_arpBuild`)

`gen_arpBuild()` is the type's only code entry point for the Pattern
arp. It runs in the foreground via `gen_service()` or `gen_buildNow()`,
never in TIM3, never in the render.

### 4.1 Preconditions

- All intervals off: the track passes through (GEN_F_PASS_WHEN_EMPTY),
  so the build is never called.
- Zero effective length: the build returns immediately (empty row).
- No active input steps: the build returns immediately (empty row).

### 4.2 Field Decode

The build reads from `ctx->lane` (the effective lanes after Morph and
step-automation overlays):

1. For each interval in1..in3: decode via `gen_fieldGet()` and
   `gen_fieldIsOff()` / `gen_fieldNumber()`. Off intervals (raw 63) are
   skipped. The remaining intervals become the offset list `iv[]`, with
   `nIv` counting 1..3 entries.
2. `oct`: the octave extent, 0..7.
3. `velPat`: the velocity pattern index, 0..15.
4. `m6`: the Step Multiple in sixths from `gen_arpMul6[ctx->aux]`.
5. `nlnPct`: the note length percent from `gen_arpNlnPct[]`.

### 4.3 Sequence Construction (`gen_arpSeqInit`)

From the offset list and octave value, two lists are built:

- **U (up list):** the offsets in entered order, repeated in each octave
  0 through oct. Entry i = `ofs[i % nIv] + 12 * (i / nIv)`. Length
  N = nIv * (oct + 1), capped at `ARP_MAX_NOTES` (32).
- **S (sorted list):** U sorted low to high by stable insertion sort.

The sequence struct (`gen_arp_seq_t`) also carries the direction, the
seed and the shuffle cache. This function is shared by the Pattern arp
and the live arp.

**Example:** in1 = 0 (root), in2 = +4, in3 = +7, oct = +1:
U = [0, +4, +7, +12, +16, +19], N = 6.
S = [0, +4, +7, +12, +16, +19] (already sorted in this case).

### 4.4 Input Scan

The build scans the track's Pattern for active steps and empty release
positions:

1. **Active steps (`act[]`):** a bitmask of every step 0..L_t-1 that is
   active on the played Scene (`pat_isStepActive()`).
2. **Empty release steps (`rel[]`):** a bitmask from `gen_relMask()` -
   steps with a release (`SEQ_ROLL_REL`) special that are not active
   (no main-step trigger). These end sustain windows.
3. **Reset input:** the first active step whose `rlt` is not legato
   (not `SEQ_ROLL_LEGATO`). If every input is legato, the lowest active
   step is the start (an all-legato loop, Q21).

### 4.5 Window Rules

The build walks the inputs once around the loop starting from the reset
input. Each input step gets a **window**: the range of steps where the
arp plays its notes.

| Input type | Window |
|---|---|
| Plain (no roll special) | 1 step |
| A rate | 1 step |
| Legato (`SEQ_ROLL_LEGATO`) | 1 step |
| Active release (`SEQ_ROLL_REL`, active step) | 1 step |
| Sustain (`SEQ_ROLL_SUS`) or Sustain-Legato (`SEQ_ROLL_SL`) | From the input to the first of: (a) the next active step (exclusive), (b) an empty release step (inclusive), (c) itself after a full loop = L_t steps |

**Window details for sus/s-l:**
- The build walks forward from the input step. Each non-active step
  extends the window by one.
- An active step (the next input) ends the window exclusive (it is not
  counted) and sets `open = 1` so the next input can inherit the
  position.
- An empty release step ends the window inclusive (it is counted). Its
  `len` (fill) caps the last note's nln on that step (V5).
- If neither is found before wrapping around to the input step itself,
  the window is L_t steps (the entire loop).

**Windows never overlap** (Q20). Each step belongs to at most one window.

### 4.6 Position Rule

| Condition | Position starts at |
|---|---|
| Plain, rate, sus, active release input | 0 (restart) |
| Legato or s-l input inside an open window | Carry from the previous window's last position |
| Legato or s-l input with no open window, or at the start of the walk | 0 (restart) |

This means consecutive sus -> s-l -> s-l -> ... chains continue the
sequence position across windows. A chain's first input step is the
**origin** (seeds rnd and shf). Position is counted in notes (since
S106 P9), not steps.

### 4.7 Note Placement (Step Multiple)

For each window (S106 P9 Step Multiple), note k sits at position
`pos6 = k * m6` sixths from the input step, for every pos6 inside the
window (which spans `6 * w` sixths):

- **Step:** `s + pos6 / 6` (mod L_t).
- **In-step position:** `pos6 mod 6`, encoded as the condition slot's
  position bits via `gen_arpPosCode[]`.
- **Steps between repeats:** get no trigger. The window owns them, so
  they are silent (not the Pattern).
- A one-note window (a plain input, w = 1) produces one note whatever
  the multiple.
- m6 = 6 (M = 1, the default) places one note per step.
- k counts notes, so the legato carry, the sequence position and the
  velocity counter `vk` advance per note, not per step.

### 4.8 Output Per Note

For note k of a window starting at input step s with root note r:

| Special | Value |
|---|---|
| **note** | `r + gen_arpOffset(&q, p0 + k, origin)`, clamped 0..127 |
| **velocity** | `gen_arpVelocity(velPat, v, vk, seed)`, where v is the input's velocity, vk is the note's order in the loop walk (global counter, not per-window), at least 1 |
| **fill (len)** | The nln percent, capped by the input's len on a one-note window (V5), and by the release step's len on the last note of a window ending at a release (V5) |
| **condition** | The input's condition at k = 0; `lst` (condition 26, fires when the track's last conditional step fired) for k > 0 when the input has a condition; 0 otherwise. The in-step position bits are ORed in. |
| **trigger** | Set in `ctx->trig[]` |

### 4.9 Cost

One specials read per input (two for leg/s-l inputs ahead of the first
reset input) and one per window-ending release step. O(L_t) bitmap
walks. About 140 bytes of stack locals for the sequence (two
`int16_t` lists of `ARP_MAX_NOTES` = 32). Foreground only.

---

## 5. Direction Algorithms

The function `gen_arpOffset(q, p, origin)` returns the semitone offset
of the sequence at position p. N = `q->n` (the sequence length, 1..32).

### 5.1 up (ARP_DIR_UP = 0)

```
offset = U[p mod N]
```

The up list in entered order: intervals as given, repeated per octave
low to high.

### 5.2 dn (ARP_DIR_DN = 1)

```
offset = U[N - 1 - (p mod N)]
```

The up list in reverse.

### 5.3 u-d (ARP_DIR_UD = 2)

Ping-pong with no turn note repeats:

```
span = (N > 1) ? 2N - 2 : 1
j = p mod span
offset = U[j]           if j < N
offset = U[2N - 2 - j]  if j >= N
```

Period: 2N - 2 (for N > 1). The turn notes (index 0 and N-1) play once
per pass.

### 5.4 out (ARP_DIR_OUT = 3)

From the middle outward, alternating higher/lower. Uses the **sorted
list S**:

```
m = (N - 1) / 2        (the middle index)
j = p mod N
if j is even:  offset = S[m - j/2]
if j is odd:   offset = S[m + (j+1)/2]
```

Visits: S[m], S[m+1], S[m-1], S[m+2], S[m-2], ...
Every note visited exactly once per period of N.

### 5.5 in (ARP_DIR_IN = 4)

From the outside inward. Uses the **sorted list S**:

```
j = p mod N
if j is even:  offset = S[j/2]
if j is odd:   offset = S[N - 1 - (j-1)/2]
```

Visits: S[0], S[N-1], S[1], S[N-2], S[2], ...
Every note visited exactly once per period of N.

### 5.6 skp (ARP_DIR_SKP = 5)

Two forward, one back. Period: 2N.

```
j = p mod 2N
offset = U[(j/2 + 2*(j&1)) mod N]
```

This produces: U[0], U[2], U[1], U[3], U[2], U[4], ... - stepping
forward by two, then back by one.

### 5.7 rnd (ARP_DIR_RND = 6)

Random per note via the seeded PRNG:

```
offset = U[gen_rand8(seed ^ (origin << 8) ^ ARP_SALT_DIR, p) mod N]
```

The seed is deterministic from the build's seed and the origin step, so
the same Pattern and lanes produce the same random sequence at every
rebuild.

### 5.8 shf (ARP_DIR_SHF = 7)

Shuffle: a different permutation of U for each pass through N notes.
Uses coprime arithmetic to guarantee every note is visited once per
pass:

```
pass c = p / N

For each pass c (cached per origin):
  1. Count the coprimes of N in 1..N
  2. Pick a = the k-th coprime, where k is seeded from c
  3. Pick b = a random offset mod N, seeded from c

offset = U[(a * (p mod N) + b) mod N]
```

Because `gcd(a, N) = 1`, the mapping `j -> (a*j + b) mod N` is a
permutation: every index 0..N-1 appears exactly once per pass. Different
passes get different (a, b) pairs from the seeded draws.

---

## 6. Velocity Patterns

The function `gen_arpVelocity(pat, v, k, vseed)` returns the velocity
for the k-th retrigger. `v` is the input step's velocity (or the held
key's), the pattern's maximum. Output: 1..127.

**Key design (S106 P9 F1):** k is the retrigger count (the note's order
in the loop walk for the Pattern arp, notes since the hold began for
the live arp), not the note's place in a window or a period. This means
every pattern acts on every retrigger, even a one-note window (N = 1)
and consecutive plain steps.

Constants: `H = v` (high), `L = v / 2` (at least 1),
`r = k mod 8` (the ramp index, `ARP_VEL_RAMP = 8`).

### 6.1 --- (ARP_VEL_PLAYED = 0, "as played")

Returns v. The input velocity unchanged.

### 6.2 Mask Patterns (1..8)

Each has a cycle length and a bitmask. Bit set at `k mod length` = H,
bit clear = L.

| Index | Name | Length | Mask (hex) | Pattern |
|---|---|---|---|---|
| 1 | h-l | 2 | 0x01 | H L H L ... |
| 2 | l-h | 2 | 0x02 | L H L H ... |
| 3 | hll | 3 | 0x01 | H L L H L L ... |
| 4 | hhl | 3 | 0x03 | H H L H H L ... |
| 5 | lhl | 3 | 0x02 | L H L L H L ... |
| 6 | hl3 | 4 | 0x01 | H L L L H L L L ... |
| 7 | tre | 8 | 0x49 | H L L H L L H L (tresillo: 3+3+2) |
| 8 | cin | 8 | 0x6D | H L H H L H H L (cinquillo) |

### 6.3 Ramp Patterns

All ramp patterns cycle over `ARP_VEL_RAMP = 8` retriggers and scale
the input velocity v.

**rup (ARP_VEL_RUP = 11):** Linear ramp up.
```
pct = 25 + 75 * r / 7
```
Gives 25%, 36%, 46%, 57%, 68%, 79%, 89%, 100% over 8 retriggers.

**rdn (ARP_VEL_RDN = 12):** Linear ramp down.
```
pct = 100 - 75 * r / 7
```
The reverse of rup.

**pk (ARP_VEL_PK = 13):** Peak (ramp up then down).
```
mid = 4
r <= mid: pct = 25 + 75 * r / mid
r >  mid: pct = 100 - 75 * (r - mid) / mid
```
Gives: 25, 43, 62, 81, 100, 82, 63, 44 percent.

### 6.4 Alternating Patterns

**zig (ARP_VEL_ZIG = 9):**
- Even k: v (full velocity).
- Odd k: the rup value at r (ramp up on odd notes).

**zag (ARP_VEL_ZAG = 10):**
- Even k: v (full velocity).
- Odd k: the rdn value at r (ramp down on odd notes).

### 6.5 Random Patterns

**rha (ARP_VEL_RHA = 14, "random accents"):**
- k = 0: H (the input velocity).
- k > 0: H or L, determined by `gen_rand8(vseed ^ ARP_SALT_ACC, k) & 1`.
  Even = L, odd = H.

**rnd (ARP_VEL_RND = 15, "random range"):**
```
pct = 50 + gen_rand8(vseed ^ ARP_SALT_VEL, k) % 51
```
Gives 50..100% of v, seeded per retrigger.

### 6.6 Velocity Floor

The output is always clamped to at least 1 and at most 127.

---

## 7. Live MIDI Arp (MNM_ARP note mode, S106 P9)

When a track's played Scene gives it the arp generator type, incoming
MIDI notes enter the `MNM_ARP` note mode instead of triggering the
voice directly. The live arp plays one arp note per step of the track,
whether the transport is running or stopped.

### 7.1 Mode Resolution

`midiNoteMode_trackMode()` checks `gen_arpTrackIsArp(track)` first.
MNM_ARP takes precedence over every other note mode: a Colloid on its
own channel is not paraphonic while it is arp; a Tetrakt plays the arp,
not its layers. The type is read from the track's played Scene (never
cached) every message.

### 7.2 Held Keys

An `MNM_ARP` group in the note-mode pool holds up to
`MIDI_NOTEMODE_KEYS` keys in press order. Sources:
- `midiNoteMode_noteOn()` (MIDI, the chromatic keyboard)
- `midiNoteMode_arpKeyOn()` (PERF/MIDI BAR overlay singles)

A repeated key updates its velocity. The last key-off ends the arp
(`midiNoteMode_arpStop()`, frees the group, `seq_liveArpEnd()`).

### 7.3 Note Source (`gen_arpLiveNote`)

Called by `midiNoteMode_arpPublish()` at every key change and after
every note the sequencer plays (via `midiNoteMode_service()`):

**One key held:**
- Root = the key's internal note.
- Intervals from the lane fields (in1, in2, in3), decoded as the Pattern
  arp does.
- All intervals off: returns 0 (pass, G22). The caller plays the key as
  a normal trigger.

**Two or more keys (chord mode, Q2 (b)):**
- The first `ARP_LIVE_KEYS` (4) keys in press order, sorted low to
  high by insertion sort.
- Root = the lowest key.
- The intervals are the keys themselves: offset = key - root, capped at
  `ARP_LIVE_SPAN` (+63 semitones).
- The lane intervals (in1, in2, in3) are **not** used in chord mode.

**Then, either way:** oct, dir, vel and nln from the track's effective
lanes (`gen_effectiveLanes()`: includes Morph and lane automation).
The seed is deterministic from track, Scene and lanes, so rnd and shf
repeat for the same hold.

**Output:** note (0..127), velocity (1..127, the vel pattern at position
p), fill (the nln percent), mul6 (the Step Multiple in sixths).

### 7.4 The Sequencer Mailbox

The foreground publishes the next note into a per-track mailbox
(`seq_liveArpNote/Vel/Fill/Mul6[track]`) under PRIMASK. TIM3 reads it
at each step event (running) or master tick (stopped).

**API (foreground to TIM3):**
- `seq_liveArpBegin(track, note, vel, fill, mul6)`: arm the track. The
  first note fires on the next master tick (at most one tick delay,
  Q3 (b)). Position starts at 0.
- `seq_liveArpSet(track, note, vel, fill, mul6)`: replace the mailbox.
  Position is kept.
- `seq_liveArpEnd(track)`: disarm. The sounding note keeps its nln
  window.
- `seq_liveArpTakeFired(track)`: return and clear the fired count
  (0..255); the foreground advances its position by this count and
  refills the mailbox.

### 7.5 Timing

**Transport running:** the step event's routed read (`seq_stepRead()`)
returns the mailbox, so shuffle, micro-timing deferral and the nln
window apply as to any Pattern step. `seq_firePlainStep()` increments
the fired count. The step event's decision (`seq_liveArpStepEvent()`)
decides whether a note falls in this step (Step Multiple) and its
micro-timing. Within the guard after the hold's first note (half a
step), the step reads as empty to prevent a flam.

**Transport stopped:** `seq_processLiveArpTicks()` runs on every master
tick (the same call sites as the live overlay engine). It fires the
mailbox note when the Q8.8 accumulator reaches zero, adds one repeat
interval (`seq_liveArpInterval()`: M steps of the track's effective
scale), and keeps the fraction. This means a triplet scale stays exact
over any number of notes.

**First note:** fires on the next master tick after the key press
(at most one tick delay). The stopped clock restarts one repeat from it.
The guard is set to half a step (in master ticks), so a running step
event that falls sooner plays nothing.

**Step Multiple (running):** `seq_liveArpStepEvent()` runs at each step
event. The phase (sixths from this step's start to the next note) decides:
- Phase < 6: a note this step with that position as micro-timing.
  Phase advances by `mul6 - 6`.
- Phase >= 6: no note this step. Phase decreases by 6.
- Anchor phase (first note has fired): becomes `mul6 - 6`.
- FROM_CLOCK phase (transport just started): converts the stopped clock's
  time left to sixths, continuing the rhythm.

### 7.6 Position

- Starts at 0 when armed.
- Kept while keys are added or released (the mailbox is re-published but
  the position continues).
- Wraps after 256 notes (uint8_t; a phase jump only for periods that do
  not divide 256).

### 7.7 Recording

Keys pressed during a live arp record as normal input (G30). The key
itself is written (note, velocity); if the track has
`GEN_F_LEGATO_INPUT` (the arp does), overlapping notes record `s-l`
(V6), so a played hold records the sus/s-l/rel Pattern the arp expects.
The recording is unchanged by the arp's processing.

### 7.8 Precedence

MNM_ARP takes precedence over MNM_PARA (paraphonic Colloid) and
MNM_LAYER4 (Tetrakt layers). A track can only be in one mode at a time.

---

## 8. Track Interactions

### 8.1 Sustain Mode (V9)

Choosing the arp type on a track (via `gen_setType()` with `primary =
1`) writes `pat_setTrackSustain(scene, track, 1)`, turning sustain mode
on in the primary Scene. This is automatic because the arp's input
windows depend on sus/s-l steps. The flag `GEN_F_SUSTAIN_ON` drives
this, type-agnostically.

### 8.2 Hold Release (V10)

Choosing the arp type or changing to any type calls
`seq_releaseTrackHolds(track, 0)` on the track's played Scene, ending
its held notes. This prevents stale holds from the previous type or
configuration from persisting.

### 8.3 Legato Input (V6)

When recording on a track whose type has `GEN_F_LEGATO_INPUT` (the arp),
`liveRec_holdValue()` returns `SEQ_ROLL_SL` for overlapping notes
(instead of `SEQ_ROLL_SUS` on other tracks). This means a held-then-
overlapping key sequence records the s-l Pattern input the arp's build
expects for legato position continuity.

### 8.4 Echo Marks Suppressed (V8)

On a track whose generator routes its output (`gen_trackRoutes(track)`
returns 1), `LiveRecord.c` does not write echo marks or cancel pending
triggers when recording. The stored trigger at the hit's step is the
generator's note (not the hit), so marking it would silence the
generator's first note of the new window for one pass.

### 8.5 Colloid Gate Interactions

On a Colloid instrument:
- **sus/s-l steps** open the gate: `InstrumentManager` passes
  `0x7FFFFFFF` as the step length, so the gate stays open until a
  release.
- **leg** steps keep the envelopes, draws and starts on a sounding
  voice: the Colloid's gate machine treats a legato trigger as a
  pitch/velocity update without restarting the gate.

### 8.6 Non-Colloid Engines

On non-Colloid instruments (drums, Alkaline, Tetrakt, Space Group):
sus, leg, s-l and rel steps play as plain steps. Only Colloid has a
real note gate; other instruments trigger and decay independently.

---

## 9. Morph Behaviour

The arp's field values are Morphed by `gen_morphLanes()` in
`GeneratorEngine.c`, using each field's flags. No arp-specific Morph
code exists.

| Field | Flag | Morph behaviour |
|---|---|---|
| in1, in2, in3 | ORDERED &#124; OFF_MID | Step in semitones (shown numbers). Moving from -2 to +2 passes through 0, never through off. Off on either endpoint switches at 50%. |
| oct | ORDERED | Step by index (one octave per step) |
| dir | (none) | Switch at 50% |
| vel | (none) | Switch at 50% |
| nln | ORDERED | Step by index |

The aux field (Step Multiple) is not a lane and is never Morphed.

---

## 10. Host Tests

All host tests are in `tools/dsp_test/`, built by `make -C tools/dsp_test`.

### 10.1 gen_arp Module (GA-1 .. GA-22)

| Test | Description |
|---|---|
| GA-1 | Registry row: type 1, 7 fields, flags, full name `Arpegitr`, defaults (intervals off raw 63, oct 0, nln 100, ato on) |
| GA-2 | sus -> empty rel window inclusive, rel len caps the last note (V2, V5); notes up over root/+4/+7 |
| GA-3 | s-l inside an open window continues the position (Q21) |
| GA-4 | Plain input: one-note window, position restarts |
| GA-5 | Leg input at the walk start restarts (no open window) |
| GA-6 | Active release: one-step window |
| GA-7 | shf: coprime permutation, every note visited once per pass; N up to 32 (F2) |
| GA-8 | dn direction: reverse order |
| GA-9 | u-d direction: ping-pong, period 2N-2; with oct +7 and negative intervals (F2) |
| GA-10 | out direction: sorted list, middle out alternating |
| GA-11 | Velocity patterns: all 16 over k with the 8-retrigger ramp (F1) |
| GA-12 | Interval raw 0 is -63 (F3: OFF_MID decode) |
| GA-13 | Note clamp: intervals that exceed 0..127 are clamped |
| GA-14 | Morph: intervals step in semitones (F3: OFF_MID Morph), oct/nln step by index, dir/vel switch at 50% |
| GA-15 | Live arp one key: root + lane intervals, oct/dir from effective lanes |
| GA-16 | Live arp chord: first four keys sorted low-high, root = lowest, intervals from keys not lanes |
| GA-17 | Live arp velocity: per retrigger on position p, N = 1 alternating (F1) |
| GA-18 | Live arp non-arp track: returns 0 |
| GA-19 | Consecutive plain steps alternate velocity (F1: retrigger count k, not window position) |
| GA-20 | oct +7 with negative intervals per octave, text display (F2, F3) |
| GA-21 | Step Multiple: sus..rel window under 1d, 2t, 3d (repeat steps, in-step timing, rel cap, per-note sequence, condition beside position, plain input) |
| GA-22 | Aux descriptor and live note's mul6 |

**Break builds** (each introduces a targeted bug that must cause specific
test failures):

| Break | Mutation | Expected failures |
|---|---|---|
| break_gen_arp | rel step made exclusive | GA-2 |
| break_gen_arp_shf | shf step forced to 2 | GA-7 |
| break_gen_arp_chord | chord left unsorted | GA-16 |
| break_gen_arp_vel | Pattern arp velocity on window index | GA-19 |
| break_gen_arp_oct | octave from interval index | GA-2, GA-9, GA-20 |
| break_gen_arp_pos | in-step position dropped | GA-21 |

### 10.2 seq_rollclass Module (LA-1 .. LA-12)

| Test | Description |
|---|---|
| LA-1 | Begin fires on the next tick with nln window and half-step guard |
| LA-2 | Stopped: one note every step (integer step) |
| LA-2b | Fractional scale stays exact over 3,000 ticks |
| LA-3 | Running: nothing from the tick (step events play) |
| LA-4 | Step event fire counts and restarts the clock; restart is one repeat (Step Multiple) |
| LA-5 | Stopped nln window counts down; tail after End |
| LA-6 | Muted track: neither plays nor advances |
| LA-7 | Set replaces the mailbox; PRIMASK safety |
| LA-8 | Step event's decision for all seven multiples running |
| LA-9 | One decision per step (every reader sees the same) |
| LA-10 | Stopped clock waits one repeat (3d, 2t) |
| LA-11 | Transport start continues the stopped rhythm |
| LA-12 | Shortened multiple applies at the next step |

**Break builds:**
- seq_rollclass_break_livearp: carry replaced by whole step -> LA-2b
  fails
- seq_rollclass_break_phase: phase stalls on steps without a note ->
  LA-8 fails

---

## 11. Known Limits

**L10 (live-arp ramp prediction):** the ramp predictor
(`seq_rampPredict()`) uses the Pattern step's note to predict
automation ramps. Under a live arp the step's note is the mailbox's
(the arp's current note), which changes on every republish. A ramp
ending at a live arp step interpolates toward whatever note the arp
was playing when the predictor ran, not the note it will play when
the step fires. This is a cosmetic inaccuracy in the automation
display, not a timing or trigger bug.

**L11 (stopped clock truncation):** the stopped clock's interval
(`seq_liveArpInterval()`) divides `stepScale_ticksQ8 * mul6` by 6.
When the product is not a multiple of 6, the integer division truncates
less than 1/256 tick (one Q8.8 unit) per note. Only triplet multiples
(2t, 4t) over non-multiple-of-3 step scales are affected. The fraction
accumulator keeps every other sub-tick remainder, so the drift is
bounded at one Q8.8 unit per note - inaudible at any BPM.

**One-note windows:** when a window contains exactly one note (a plain
step, or an arp with N = 1), every velocity pattern except `rnd` plays
the same velocity for that window's note (the pattern's k = 0 or k = vk
value). This is by design (S106 P9 F1: the velocity counter `vk`
advances globally, so consecutive one-note windows still produce the
pattern), but a single looping sus step with N = 1 and a mask pattern
repeats the same accent forever.

---

## 12. Quick Reference: Defaults at Type Selection

When the user selects the arp type for a track:

| Setting | Default | Reason |
|---|---|---|
| in1, in2, in3 | Off (raw 63) | The arp passes through until the user sets an interval |
| oct | 0 | No octave extension |
| dir | up | Simplest direction |
| vel | --- (as played) | Input velocities unchanged |
| nln | 100% (index 15) | Full step length |
| mul (aux) | 1 (index 0) | One note per step |
| ato | On | Step automation from the Pattern plays |
| Sustain mode | On (primary Scene) | The arp's windows depend on sus/s-l steps |
| Held notes | Released | Stale holds from the previous type are cleared |
