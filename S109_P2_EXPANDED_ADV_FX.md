# S109 P2 — Expanded Advanced FX: plan

The Advanced Colloid (`clx`) and Advanced Alkaline (`alx`) gain four effect types after the
chorus: wavefold `fld`, phaser `phs`, tuned comb `cmb` and octave / harmonics doubler `oct`.
This is the S109 P1 item F1, moved here on 2026-12-08 with your answers to D9–D12 and Q10
(§10). The schedule is `S109_P2_IMPLEMENTATION.md`.

The brief (S109 P1, quoted):

> wavefold (may be simpler for Colloid to accomodate stereo if necessary), phaser, nice
> comb filter, guitar octave/harmonics doubler in alkaline/colloid advanced. see
> DRAFT_COLLOID_ALKALINE_ADVANCED_FX.md

You also asked for each type's cost against the Drum, Snare, Cymbal and HiHat chain modes, for
the transient alone and for the transient plus the post distortion and SRR (§6).

**Every figure in this plan is measured.** The four types were built as a prototype on a copy of
the tree, linked into the firmware image and measured with the repository's tools. The host
laws were also run. The prototype is recorded as a patch that applies cleanly to the tree
(`tools/dsp_test/baselines/s109/p2/advfx_proto.patch`). The measurements are in the same folder
(§2.4). No file under `Core/` changed this session.

---

## 0. Summary

### 0.1 Open items, first

| # | Open item | Status |
|---|---|---|
| O1 | **Your decision P2-D1: the phaser is 4 stages, not the 6 the P1 plan said.** 6 stages measured over the chorus on both engines (§3.2). | needs you |
| O2 | **Your decision P2-D2: the shifter's window** (21.8 ms). The cost is the same at any length; the sound is taste (§3.4). | needs you |
| O3 | **Your decision P2-D3: three small chorus changes** that pay for the type dispatch. The chorus's sound and its laws are unchanged (§5.2). | needs you |
| O4 | **Device run.** The new loops are flash code, like the chorus's. The gate counts instructions; cycles a sample are only known on the device. The two-Advanced Scenes that ran at 99 % (S101) must be re-run with each type (§8.3). | after the code lands |
| O5 | **Listening.** Two things no host law can judge: the shifter's warble on sustained tones (a granular shifter's line spectrum, §3.4), and whether 4 phaser stages are enough (§3.2). | device |
| O6 | **S109 P1 is not finished:** steps 9 (release build) and 10 (device) are open, and you have not answered whether to build K5c (the Katran comb that follows the note). They do not block P2, but P2's device run (O4) can share P1's step 10. | yours |
| O7 | **A wrong record.** `tools/dsp_test/baselines/s109/advfx_chr.txt` gives the Alkaline chorus as 37.4 a sample. It counted one of the three half-rate passes at full rate. The correct figure is 47.75 by the same tools (§2.1). The file is a record and is left as written; this plan and `advfx_cpu.py` replace it. | noted |

### 0.2 What P2 delivers (measured on the prototype image)

| Type | What it is | Alkaline (≤ 47.59) | Colloid (≤ 46.75) |
|---|---|---|---|
| `chr` | the BBD chorus, unchanged in sound | **47.59** (was 47.75) | **46.75** (was 46.91) |
| `fld` | the WFd chain's triangle fold, post-voice | 23.09 | 35.25 (each side folded: stereo kept) |
| `phs` | 4-stage swept allpass phaser with feedback | 40.84 | 45.00 (one chain on the mid, ± to L / R) |
| `cmb` | a comb tuned to the played note, damped | 41.88 | 43.22 (half rate, on the mid) |
| `oct` | two-head granular pitch shifter, 7 interval stops | 37.34 | 43.50 (half rate, on the mid) |

Instructions a sample (§2.2 has the method). Each type costs less than the chorus on its engine,
so the Advanced slot's charge (its dearest type, the chorus) does not move. It goes down by 0.16
a sample, because the dispatch is paid for by small chorus savings (§5.2).

- **Flash:** +6,528 B (694,572 → 701,100 B; headroom 59,092 → 52,564 B).
- **RAM:** 0 B. Every type keeps its state in the slot's one voice unit, which the chorus already
  claims. ITCM, the DTCM statics and the FXBUF margin are unchanged.
- **Every other engine:** unchanged. These all match the base image:
  - the oscillator loops (`elf_p4_check`, 84 exact);
  - the S099 engines (16 exact);
  - the mixer's hot loops (37 equal);
  - the UI / OS per-block paths (identical);
  - Katran 376.2, CrumpBit 183.6, the Space types, Colloid `pwm6-par` 400.8;
  - the Drum's async (79 a block).

  §5.3 has the two LTO side effects found and how each was settled.

### 0.3 Found on the way (fixed in the prototype)

- **The comb was out of tune.** The damping filter in its loop adds delay, so the comb plays
  flat: 13 cents at 441 Hz on the Alkaline. Correcting with the filter's delay at DC alone
  leaves it up to 25 cents sharp at 4 kHz. The read is now shortened by the filter's delay at
  the note's own frequency, from a fitted table (`advCmbTau[]`). Measured on the impulse
  response's resonance, the comb is within 2.3 cents from 41 Hz to 3.52 kHz on both engines
  (§3.3).
- **A type change kept the previous type's state.** The unit was only re-seeded when the unit
  pointer changed, so `chr` → `fld` would have read chorus state as fold state. Every type
  change now re-seeds the unit (§4.3).
- **The chorus's control had dead work.** The `tone` argument is the constant 73 on both engines
  since S099 P2. The quiet counter saturated at 0xFFFF though only `≥ 32` is ever asked. The
  Alkaline's width clamped above 127 though the byte cannot exceed 127. Removing these pays for
  the new dispatch (§5.2).

---

## 1. What moved, and from where

| From S109 P1 | Now |
|---|---|
| Plan §0 row F1, §6 (the frame, the four types, shared work), §R3.7's F1 bullets, §R3.8's Advanced FX row, the F1 lines of §7, §8, §9, §10 (D9–D12), §11, §12 and §13 Q10 | this plan |
| Schedule (`S109_P1_IMPLEMENTATION.md`) §6 (C74–C97), steps 7 and 8, the F1 lines of §0, §1.2, §7, §8, §9, §10 and §11 item 7 | `S109_P2_IMPLEMENTATION.md` |

Both P1 documents now carry a pointer where the text was. Their logs (§12–§14 of the
schedule) are history and are left as written. What changed from the P1 plan's design:

| P1 plan said | P2 builds | Why |
|---|---|---|
| `phs` 6 stages | 4 stages | 6 measured over the chorus on both engines (§3.2); your decision P2-D1 |
| Colloid `cmb` two half-rate rings, the mid if that fails (your D11 answer) | the mid, half rate, one 2,048 ring | two rings measured over the chorus (§3.3) |
| `oct` full rate; half rate if it misses (your Q10 answer) | half rate on both engines | full rate measured over the chorus (§3.4) |
| `fld` the cheapest law that passes | the WFd chain's triangle fold, same law and instructions | it passes with room on both engines (§3.1) |
| the chorus through the table (a control adaptor) | the chorus keeps its direct calls; the table serves the four new types | through the table the chorus cost +0.44 to +0.84 a sample more, by form, measured (§5.1) |
| the quiet test bounded by "an output-level test" for `cmb` | a per-type tail in blocks; the comb's from its T60 | constant work; law ADV-CMB checks −60 dB at the tail's end |

---

## 2. Budgets and how they were measured

### 2.1 The chorus is the budget

The Advanced slot is charged for its dearest effect type (constant CPU). The chorus is that type
today, so the rule for every new type is: **no more than the chorus on its engine**, counted the
same way.

| | Alkaline (`alx`) | Colloid (`clx`) |
|---|---|---|
| Loops | three half-rate passes, `(17 + 33 + 33) / 2` = 41.5 | the dearer source form, `max(52 + 29, 41 + 39) / 2` = 40.5 |
| `bbdChorus_control` (per block) | 142 → **137** | 142 → **137** |
| Render entry (per block) | 58 | 63 |
| Base image | **47.75** | **46.91** (`colloid_cpu.py` prints 46.9) |
| Prototype image | **47.59** | **46.75** (`colloid_cpu.py`: 46.8) |

The Colloid form is `colloid_cpu.py`'s. The Alkaline form follows the source: with
`BBD_ALK_HALF_RATE`, `bbdChorus_renderAlkaline()` (with `bbd_alkAH()` and `bbd_alkTH()` inlined)
has three loops, 17, 33 and 33 instructions. Each renders two output samples a pass, which the
disassembly's stores show (two halfwords a pass, or a pair-strided index), so 16 passes a block.
MEMORY.md's 47.8 is this figure. The S109 step-0 record's 37.4 is not (O7).

### 2.2 The gate: `tools/dsp_test/advfx_cpu.py` (new)

For each type on each engine:

> loops ÷ samples per pass + (control + render entry + the dispatch helpers) ÷ 32 + 14 cycles
> per divide ÷ 32

- **Loops:** `elf_looppath.py --cond-heads --in-range`.
- **Per-block paths:** `elf_blockpath.py`.
- **Dispatch helpers:** the four small noinline helpers in `InstrumentManager.c`, 33 + 11
  (Alkaline) or 33 + 15 (Colloid) a block.
- **Divides:** the project counts a VDIV as about 14 cycles beside the instructions. The chorus
  has none (the tool asserts it), so adding them only makes a type dearer.
- **Call sites:** the inlined call sites in the slot's async and sync are left out on both sides.
  The chorus's is the longer of the two (its argument setup is 22 to 25 instructions a block,
  against a byte test and a call for a table type), so leaving them out flatters the chorus, not
  the types.
- **Exit:** the tool exits 1 when a type exceeds the chorus on its engine. It does the same when a
  function's loop count is not the one expected, since that means a layout change to re-check by
  hand.

### 2.3 Other budgets in force

| Budget | Base | Prototype | Gate |
|---|---|---|---|
| Flash (`link_budget.py`) | 694,572 B, headroom 59,092 | 701,100 B, headroom 52,564 | > 16 KiB headroom |
| ITCM | 15,416 / 16,384 B | 15,416 | no growth (none planned) |
| DTCM statics / FXBUF margin | 4,396 / 3,776 B | 4,396 / 3,776 | no growth |
| RAM symbols (all `b B d D`) | 301,397 B | 301,397 B | no growth (`.bss` is 8 B smaller: padding) |
| Katran (`katran_cpu.py`) | 376.2 | 376.2 | ≤ 380 |
| CrumpBit worst / with feed | 183.6 / 203.6 | 183.6 / 203.6 | ≤ 184 / 204 |
| Drum async per block | 79 | 79 | no growth |

### 2.4 The records (`tools/dsp_test/baselines/s109/p2/`)

| File | What |
|---|---|
| `advfx_proto.patch` | the prototype, against the tree as it is now (applies cleanly; 21 files) |
| `advfx_cpu.txt` | `advfx_cpu.py` on the prototype; the base chorus; the chorus's call sites counted by hand |
| `gates.txt` | every gate on the prototype image, and the base where it differs |
| `chain.txt` | the drum chains' stages and the four types in a chain's form (§6) |
| `tune.txt` | the comb's measured pitch across the range, both engines |
| `host.txt` | the host suite on the prototype |
| `steps.txt` | the schedule's intermediate states (after step 1, after step 2), built and gated |

The rejected forms' figures in §3.2–§3.4 (6 phaser stages, the Colloid's two comb rings, the
full-rate shifter, the shifter with the full mix law) were measured on earlier builds of the
same prototype with the same tools. They are not in the records above, which hold the final
build only.

---

## 3. The four types

The Advanced effect screen stays `fx dpt rte mix` on both engines. The types take the next ids
after `chr`: **2 `fld`, 3 `phs`, 4 `cmb`, 5 `oct`** (`ADV_FX_COUNT` 2 → 6). They are append only,
because the byte is stored in every `.col` / `.alk` file. Each type gives `dpt rte mix` its own
meaning, labels and value texts (§4.5); the bytes are shared, so switching types keeps them.

All four use the chorus's mix law (`bbdMixGain[mix]`, equal power; mix 0 is the input exactly)
except `oct`, whose `mix` is the shifted voice's level over a dry at unity. Every loop runs the
same instructions at every row value (constant CPU).

### 3.1 `fld` wavefold

| Row | Label | Meaning |
|---|---|---|
| `dpt` | `drv` Drive | drive into the fold, ×1 … ×8, squared (the first half of the knob stays within ×2.75) |
| `rte` | `sym` Symmetry | the fold's bias, ±0.3 (64 symmetric; off centre adds even harmonics); shows −64 … +63 |
| `mix` | `mix` | dry / wet |

- **Law:** the WFd chain's Tri fold (`voiceFold.c voiceFold_triLoop()`), the same arithmetic,
  drive range and bias range. An Advanced `fld` at a given drive and bias sounds like a drum's
  WFd Tri at the same settings. The fold of the bias alone is subtracted, so silence stays
  silent. The output is scaled by 1 / (1 + |bias|), so it cannot overflow.
- **Colloid:** each side folded on its own: stereo kept. The brief allowed a simpler Colloid
  form; it is not needed (35.25 against 46.75).
- **Cost:** loops 19 / 31; control 62 + 1 divide (the output scale).
- **Laws:** ADV-FLD: the fold against a double-precision reference of the Tri law, within 2 LSB,
  at every drive and bias the control produces; silence folds to exactly 0.

### 3.2 `phs` phaser

| Row | Label | Meaning |
|---|---|---|
| `dpt` | `dpt` | the sweep depth up to 64; above 64, feedback rising to 0.7 |
| `rte` | `rte` | the LFO rate, `bbdRateHz[rte]` (the chorus's rate law, 0.1 … 10 Hz) |
| `mix` | `mix` | dry / wet |

- **Law:** four first-order allpasses, two notches. The coefficient is swept by a triangle LFO,
  set once a block from a 128-entry table (`advPhsA[]`, 100 Hz … 6.4 kHz, log) and ramped per
  sample, so the sweep never steps. The chain's output feeds back to its input.
- **Stereo:** one chain, on the mono input (Alkaline) or the mid (Colloid). Its wet goes + to L
  and − to R, so the notches of one side are the peaks of the other (the draft's form C). The
  Colloid's dry stays fully stereo.
- **Cost:** loops 36 / 40; control 90; no divide.
- **Why 4 stages (P2-D1):** 6 stages measured loops 44 / 48. By this gate that is 48.97
  (Alkaline) and 53.19 (Colloid), both over the chorus. Removing the 2 stages saved 8 a sample.
  Recommendation: 4 stages (the classic two-notch phaser).
  - Untried alternative: 6 stages at half rate (the chorus's trade), which would halve the chain's
    cost; it is **not built or measured**.
- **Laws:** ADV-PHS: at full wet and no feedback the wet carries the input's energy within 3 %
  (all-pass); the coefficient lands on the control's target at each block's end and stays inside
  (−1, 1).

### 3.3 `cmb` tuned comb

| Row | Label | Meaning |
|---|---|---|
| `dpt` | `fbk` Feedback | bipolar, 63 = 0, ±0.98 at the ends; below 63 the feedback is inverted (odd harmonics, an octave down); shows −63 … +64 |
| `rte` | `tun` Tuning | against the played note, −24 … +24 semitones (64 = unison); shows semitones |
| `mix` | `mix` | dry / wet |

- **Law:** a comb whose period is the played note's (Karplus-like). It reads the ring at T = fs
  / f with linear interpolation, with a one-pole damping (6 kHz) in the loop. A new note glides
  over one block.
- **Pitch source (your Q10 answer, "the root note"):**
  - The Alkaline passes `osc.freq`, the pitch its async has just set, so slide and Tuning are
    included.
  - The Colloid passes the note formula: `(osc.midiFreq >> 8) + note − 63`, the fine detune, then
    440 Hz at note 69. That is the root, before the intervals, the same formula the Katran and
    Alkaline use. The Colloid's slew is per oscillator, so the comb follows the target note, not
    the glide.
- **Tuning:** the loop's period is the read's delay plus the damping filter's phase delay at the
  note. The read is shortened by that delay, from a per-engine fit (`advCmbTau[]`, generated, fit
  error ≤ 0.16 cents to 4.2 kHz).

  | | Measured |
  |---|---|
  | No correction | 13 cents flat at 441 Hz (Alkaline) |
  | Correction at DC only | up to 24.7 cents sharp at 4.2 kHz (from the fit script) |
  | As built | +0.02 … −2.3 cents (Alkaline), +0.03 … +1.4 (Colloid), 41.2 Hz … 3.52 kHz (`tune.txt`) |

  The −2.3 at 3.52 kHz is partly the peak finder reading a low-Q resonance low.
- **Forms:**
  - Alkaline: one 2,048-sample ring at the full rate (lowest pitch 21.6 Hz).
  - Colloid: one 2,048-sample ring at half rate on the mid (lowest 10.8 Hz; the wet band is
    11 kHz, the chorus's half-rate trade). Its wet goes to both sides; each side keeps its own dry.
  - Two rings, one per side, measured loops 47 + 43 a pair, 53.25 by this gate: over the chorus.
    That is your D11 fallback.
- **Tail:** T60 in blocks from |fb| and the period (up to 60,000 blocks). The quiet test waits for
  it, so a deferred Scene commit never cuts a ringing comb.
- **Cost:** loops 33 / 68 a pair; control 185 + 2 divides (the period, and the tail's 1 / −ln|fb|;
  the third was replaced by a shift).
- **Laws:**
  - ADV-CMB: the impulse response's echo-to-echo period is T within 0.05 sample (Alkaline) and
    0.25 (Colloid, the note formula); `rte` 127 is +24 semitones; `tailDone()` stays 0 until the
    T60 tail has passed, and the level left then is below −60 dB of the first echo.
  - ADV-TUNE: within 3 cents from 41.2 Hz to 3.52 kHz.

### 3.4 `oct` octave / harmonics doubler

| Row | Label | Meaning |
|---|---|---|
| `dpt` | `int` Interval | 7 stops: −24 −12 −5 +7 +12 +19 +24 semitones (the "harmonics"); shows the stop |
| `rte` | `dtn` Detune | −25 … +25 cents (64 = 0), for a doubler's chorusing |
| `mix` | `lvl` Level | the shifted voice's level over the dry (the dry stays at unity) |

- **Law:** a two-head granular pitch shifter on one 1,024-sample ring at half rate. The heads
  are half a window apart, with triangular crossfades that sum to one, each silent where its head
  jumps. The window is 480 ring samples (21.8 ms) and the shortest delay is 16. Head 1 advances
  exactly r ring samples per ring sample.
- **Mono and Colloid:** the Colloid shifts the mid and adds it to both sides.
- **Cost:** loops 66 / 78 a pair (33 / 39 a sample); control 73.
- **Why half rate:** at the full rate the loops were 53 / 65, by this gate 57.47 / 69.53, both
  over the chorus (your Q10 answer allows half rate). At half rate with the full mix law the
  Colloid was still over (loop 87 a pair); `oct`'s dry is at unity, so the mix's dry term was
  dead work, and dropping it gave 78.
- **What you hear (O5):** a two-head shifter turns a steady tone into lines at f + m·f_w under an
  envelope centred on r·f, where f_w = |1 − r| · fs / 2 / W (46 Hz for an octave up). On a held
  note that is a warble; on guitar-like or percussive material it reads as the shifted pitch.
  This is the method's character (the CrumpBit `pit` method; the P1 plan's choice, your D12
  answer). The analog-pedal octaver is the fallback you named; it is not built.
- **Window (P2-D2):** a longer window (up to 960 ring samples, 43.5 ms, fits the ring) halves
  f_w (slower warble) but smears attacks. The cost is the same at any length. Recommendation:
  keep 21.8 ms and judge on the device.
- **Laws:** ADV-OCT, at each stop on both forms:
  - the head's rate is r within 1e-3;
  - for a 220 Hz sine, the wet's energy in the half-band about 220·r Hz is ≥ 15 dB over the
    half-band about 220 Hz (measured ≥ 17.7);
  - no step in the wet exceeds 1.5 × a clean sine's at 220·r Hz + 100, so there is no splice
    click.

---

## 4. The frame

### 4.1 The type table (`Core/DSP/Instruments/Chorus/AdvFx.h/.c`, new)

`advFxTypes[ADV_FX_COUNT]` has one row per type. Each row holds:
- whether the type claims a unit;
- its functions: `init`, `control`, `renderMono` (the Alkaline: mono in, stereo out),
  `renderStereo` (the Colloid) and `tailDone`;
- the menu's view: `label3` and `label8` per row (NULL keeps the descriptor's), and
  `valueText3`.

A type is data (your Q10 answer). Row 0 (`off`) claims nothing. Row 1 (`chr`) holds the chorus's
`init`, renders and `tailDone` but no `control`, since the chorus keeps its direct calls (§5.1).

### 4.2 The control record

`adv_fx_ctl_t` is 12 bytes:

| Field | Meaning |
|---|---|
| `hz` | the host's sounding pitch, or 0 for the note formula |
| `dpt rate mix` | the three row bytes |
| `quiet` | the host is silent this block |
| `drive` | the Alkaline's `vcaDrive`; unused by the new types |
| `note midiFreq` | the note formula's inputs |

It is built in a noinline helper per engine in `InstrumentManager.c` (§5.3).

### 4.3 The unit and the type change

Every type except `off` holds the slot's one voice unit (2,208 samples), as the chorus does (your
Q10 answer: one unit each). Each type lays out its own rings below sample 2,064 and its state
after it (≤ 288 B, asserted per type).

- **Type change:** `instrumentManager_advFxBind()` (was `instrumentManager_chorusBind()`) re-seeds
  the unit on any type change, not only on a new claim.
- **No reseat:** a change between two "on" types never releases and reclaims the unit, so the bus
  Effect is not reseated.
- **The invariant:** the bind is the only writer of `fxType` and `choUnit`, so `fxType != off`
  holds exactly while a unit is bound. The render then tests the type alone: one byte chooses
  the chorus's direct calls, the table, or nothing.
- **No race:** the render runs in the foreground too (`FxBuffer.h`), so no block sees a
  half-seeded unit.

### 4.4 The quiet test

`instrumentManager_ampEnvelopeQuiet()` calls the type's own `tailDone()`:

| Type | Tail |
|---|---|
| chorus | 32 blocks, as before |
| `fld` | 1 block |
| `phs`, `oct` | 64 blocks |
| `cmb` | its T60 |

### 4.5 The menu

The three rows' labels and value texts follow the type, as the Spc chain's cells do (S101 P3).
They are keyed by the rows' file keys, so no row's dtype changes. The type's text is written
before the generic one at all four places a voice value is drawn:
- the cell;
- the VOICE automation overlay;
- the single-parameter view;
- the step-automation text.

So `dpt` 0 … 2 shows the Juno names (I, II, 1+2) under `chr` only. The new
`instrumentManager_slotAdvFxType()` tells the menu the slot's type.

---

## 5. Cost: keeping the chorus where it is

### 5.1 The dispatch

The obvious form, every type including `chr` through the table, cost the chorus more. Measured
two ways:

| Form | Effect on the chorus |
|---|---|
| a control adaptor | +27 a block (+0.84 a sample) |
| the record into `bbdChorus_control()` | +9 at the Alkaline's call site, +5 in the control; ≈ +0.44 a sample |

So the chorus keeps its direct calls. Only the four new types go through the table, through
noinline helpers. The chorus's path then pays only for testing a byte instead of a pointer.

### 5.2 Paying for it (P2-D3)

Measured on the disassembly, instructions a block on the chorus's path:

| | Alkaline | Colloid |
|---|---|---|
| async call site | 25 → 25 | 22 → 22 |
| sync call site | 9 → 10 | 14 → 15 |
| `bbdChorus_control` | 142 → 137 | 142 → 137 |
| **net** | **−4** | **−4** |

The −5 in the control comes from three changes, none of which changes the chorus's output (the
11 CH laws pass on both host builds, half and full rate, and the 4 chorus breaks are caught):
- **The `tone` argument removed:** both engines pass the constant 73 (`BBD_ALK_TONE` =
  `BBD_COL_TONE`, asserted); the cbw row went in S099 P2.
- **The quiet counter saturates at `BBD_TAIL_BLOCKS`** (32) instead of 0xFFFF. Only
  `bbdChorus_tailDone()` reads it, against 32.
- **`BBD_ALK_WIDTH(dpt)` loses its `> 127` clamp.** Every writer bounds `fx_depth` to 127: the
  descriptor's maximum for the menu, file and sequencer writes, and the modulation domain's for
  modulated writes. `bbdChorus_control()` masks the width with 127 anyway. This saves 3 at the
  Alkaline's async site.

Recommendation: adopt all three.

### 5.3 Two LTO side effects, found and settled

- **The Drum's async moved.** With the record built inline in `instrumentManager_calcSlotAsync()`,
  LTO changed how it cloned `Drum_calcVoiceAsync()`: `.part.0` became `.constprop.0`, keeping a
  null test the base had removed, and its per-block path rose 79 → 82. Moving the record and the
  indirect calls into four small noinline helpers restored the base exactly: 79, and every UI /
  OS path identical.
- **The menu change re-laid out `crumpBit_runGrain()`.** `ui_os_check` reports 7 fragments missing
  and 5 renamed there, and 1 renamed in the mixer (branch polarity). Every loop path through
  `crumpBit_runGrain()` is identical to the base (114 / 112 / 112 / 110 and 109 / 107 / 107 / 105),
  as is its per-block path (853). `elf_hotloops` sees two fragments 2 instructions longer, a
  `mov` and a `str`, which lie on no loop path. CrumpBit's gate is unchanged (183.6). The schedule
  records this as the expected `ui_os_check` result after the menu step.

---

## 6. The drum chain modes (Drum, Snare, Cymbal, HiHat)

Not part of P2: this is the cost picture for a later chain mode, as you asked.

### 6.1 What a chain stage may replace (measured)

| Stage | Cost a sample | How |
|---|---|---|
| Transient click | 20 + 56 / 32 = 21.75 | `transient_calcUserBlock`: loop 20, per block 56 |
| Transient add | Drum, Snare 2.0; Cymbal, HiHat 4.0 | Drum / Snare: the unrolled QADD16; Cymbal / HiHat: the post loop with the add 25 against 21 without |
| Post distortion | 7 + 1 VDIV | `distortion_curveSampleF`, inlined; the Drum's post loop 25 → 18 with it removed (an ablation build) |
| SRR | 10 | `mixer_decimateBlock`, inlined: the hold loop |

| Budget | Drum, Snare | Cymbal, HiHat |
|---|---|---|
| **B_T** (the transient alone) | **23.75** | **25.75** |
| **B_TDS** (transient + post distortion + SRR) | **40.75 + 1 VDIV** | **42.75 + 1 VDIV** |

### 6.2 The four types in a chain's form (measured)

The chain form is mono, in place on the engine's block, with no right copy and no table
dispatch. It was built from the prototype's kernels with the firmware's flags and measured on the
object; the method was checked against the linked image's four mono renders, which match.

| Type | Cost a sample | vs B_T (D/S, C/H) | vs B_TDS (D/S, C/H) |
|---|---|---|---|
| `fld` | 17 + (62 + 10) / 32 = **19.25** + 1 VDIV | fits, fits | fits, fits |
| `phs` | 30 + (90 + 19) / 32 = **33.41** | over by 9.66, 7.66 | fits, fits |
| `cmb` | 30 + (185 + 26) / 32 = **36.59** + 2 VDIV | over by 12.84, 10.84 | fits (one VDIV more than the budget), fits |
| `oct` | 59 / 2 + (73 + 26) / 32 = **32.59** | over by 8.84, 6.84 | fits, fits |

### 6.3 What that means for a later chain mode

- **`fld` already exists as a chain mode.** The WFd chain has eight fold types in ITCM; its Tri
  costs 12 + (124 + 6) / 32 = 16.06 and its dearest (Sin) 26.09. An Advanced-style `fld` adds
  nothing there.
- **`phs`, `cmb` and `oct` fit only in place of the transient, the post distortion and the SRR
  together**, as the Spc chain does (S101 P3). They do not fit in place of the transient alone.
- **Memory:** `cmb` and `oct` need rings, so a chain slot would claim a voice unit as Spc does.
  `phs` needs 56 B of state (`sizeof(AdvPhs)` in the prototype). That is either a unit, or growth
  in the drum voices, which needs your sign-off.
- **`cmb`'s pitch on a drum:** it would follow the drum's own pitch (the oscillator frequency
  after the pitch envelope), through the same `hz` input.
- **Three rows:** each chain mode reuses the transient's three rows (`wav vol frq`, as WFd and
  Spc do), which matches `dpt rte mix`.

---

## 7. Memory

| | Bytes | Where |
|---|---|---|
| State of every type | 0 new | the claimed voice unit (DTCM FxBuffer arena), as the chorus |
| `ColloidVoice` / `AlkalineVoice` | 0 | the existing `choUnit fxType fxRate fxDepth fxMix right[]` |
| Tables | `advPhsA[128]` 512 B, `advCmbTau[2][3]` 24 B | flash |
| Code | +6,528 B in total | flash (`AdvFx.o` and `AdvFxTables.o` are `-fno-lto`, as `BbdChorus.o`) |

---

## 8. Tests and gates

### 8.1 Host (`tools/dsp_test/modules/advfx.c`, new; `make -C tools/dsp_test advfx`)

The laws run on the real source text:

| Law | Checks |
|---|---|
| ADV-MIX0 | mix 0 is the input exactly, all types, both forms, random rows |
| ADV-FLD | §3.1 |
| ADV-PHS | §3.2 |
| ADV-CMB | §3.3 |
| ADV-TUNE | §3.3 |
| ADV-OCT | §3.4 |
| ADV-INIT | init clears the unit; the first block (no control yet) is dry; `tailDone()` is 0 |
| ADV-TEXT | the renamed rows' texts |

Four break builds, each of which must fail its own law:
- the fold's DC term (ADV-FLD);
- the comb's read one sample late (ADV-CMB);
- the shifter's crossfade (ADV-OCT);
- the shifter's direction (ADV-OCT).

The existing `chorus` module takes the six-argument control.

### 8.2 Image

| Gate | Checks |
|---|---|
| `advfx_cpu_check` (new) | each type ≤ the chorus on its engine |
| `colloid_cpu_check` | clx 46.8 |
| `ui_os_check` | §5.3 |
| `elf_p4_check`, `elf_s099_check` | exact |
| `katran_cpu_check`, `crumpbit_cpu_check`, `space_cpu_check` | unchanged |
| `link_budget.py` | flash headroom |
| `advfx_tables` (new) | the tables match their generator |

On the prototype every one passes as stated. The host suite has only its two known failures
(`voice_control` 14, `alkaline` AL-OD0; `host.txt`).

### 8.3 Device (O4, O5)

- The two-Advanced Scenes that ran at 99 % (S101), each with every type in turn, on both
  engines: no overrun.
- A type change while a note sounds: no click, and no stale state from the previous type.
- `cmb` on a held note: in tune, and its tail survives a deferred Scene change.
- `oct` and `phs` by ear (O5).

---

## 9. Order of work

The schedule, `S109_P2_IMPLEMENTATION.md`, has the details.

| Step | Work |
|---|---|
| 0 | baselines |
| 1 | the chorus's three savings and its test |
| 2 | the type table, the four types, `InstrumentManager`, the build, the host module and the gate |
| 3 | the menu and the comments that describe the effect |
| 4 | release build and the full suite |
| 5 | device |

Each step names its records under `tools/dsp_test/baselines/s109/p2/`.

---

## 10. Decisions

### 10.1 Needed from you

| # | Decision | Recommendation |
|---|---|---|
| P2-D1 | `phs` stages: 4 (measured, fits) or 6 at half rate (not built) | **4** |
| P2-D2 | `oct` window: 21.8 ms (built) or longer, up to 43.5 ms (same cost) | **21.8 ms**, judged on the device |
| P2-D3 | the chorus's three savings that pay for the dispatch (§5.2) | **adopt** |

### 10.2 Carried over from S109 P1 (your answers of 2026-12-05) and how they were applied

| # | Answer | Applied |
|---|---|---|
| D9 | `fld phs cmb oct` after `chr` | ids 2 … 5 |
| D10 | build order `fld cmb phs oct` | the prototype was built and measured whole; the schedule lands it in steps by layer (§9), and every type's gate runs at step 2 |
| D11 | Colloid `cmb` two rings, the mid if that fails | two rings measured over the chorus: **the mid** |
| D12 | `oct` the granular shifter, the octaver the fallback | the shifter (at half rate), fits |
| Q10 | the type table; `units` 0 allowed; half rate per type; the root note | the table; every type holds one unit (as P1's R3.7 said); half rate for the Colloid `cmb` and both `oct`s; the Colloid's comb takes the root |

---

## 11. Statements this work makes out of date (for you)

The plan does not edit these. They change when the code lands:

- **`MEMORY.md` (root):**
  - :153–155, the Advanced effect page: `fx_type` is now `off chr fld phs cmb oct`; the
    `DTYPE_0B127_FX_DEPTH` Juno names show under `chr` only.
  - :312–313, "BBD chorus … 47.8 instr/sample": 47.59 after P2 (47.75 before), by
    `advfx_cpu.py`. `bbdChorus_control()` takes no `tone`.
  - :344–345, "Advanced Colloid (`clx`) adds 4 fx rows … BBD chorus": add the four types.
- **`knowledge_files/specification_reference/dsp_instruments_effects/`:**
  - `COLLOID_MODULE_REFERENCE.md:354` (chorus 47.0) and `ALKALINE_MODULE_REFERENCE.md:358–360`
    (the chorus's fixed settings, 47.8): the effect types, the chorus's figures above, and
    `BBD_ALK_WIDTH` without its clamp.
- **`knowledge_files/drafts/DRAFT_COLLOID_ALKALINE_ADVANCED_FX.md`:** its status (an S095 P5
  investigation) should say it is superseded for the type set by S109 P2. Its candidate list
  (`cho fla dbl pit pha shp`, SRR) and its rows table (§4.3) are not what was built.
- **`tools/dsp_test/baselines/s109/advfx_chr.txt`:** the `alx-chr 37.4` line is wrong (O7).
