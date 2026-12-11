# S109 P4 — Advanced FX tweaks: plan

Four changes to the Advanced effects as landed in S109 P3 (`S109_P3_IMPLEMENTATION.md`):

1. the phaser's `rte` row;
2. the folds' first row at 0;
3. `oct`'s interval row;
4. `oct`'s new fuzz row.

**Nothing here is estimated.** Each change was built in a scratch copy of the tree (P3 plus
`proto.patch`), linked into the firmware image, measured with the repository's gates, and probed on
the host. The real tree has no code change. The records are in `tools/dsp_test/baselines/s109/p4/`
(§10).

---

## 0. Summary

### 0.1 Open items, first

| # | Item | Recommendation |
|---|---|---|
| P4-D1 | The phaser's rate at `rte` 127 | **the played note × 4** (two octaves up); one semitone a step below it (§1) |
| P4-D2 | The folds: how far up `vol` the effect fades in from nothing (§2) | **0 … 16** (the first eighth of the knob) |
| P4-D3 | The folds' first cell: keep the Drum's name `vol`, or show `dpt` | **keep `vol`** (its long name is already "Depth"). Your note can be read either way; this only changes the label. |
| P4-D4 | The fuzz's strength (§3.2). At full fuzz and a typical level, both engines measure ≈ 4.9 % THD at −1.2 dB. Louder Alkaline signals (above about 6,550 peak) limit harder: 21.6 % at 9,000 peak, 28 % at 16,000. | as built; judged by ear on the device. Each engine's strength is one constant. |
| O1 | The device run: every point here by ear, plus P3's own device items | you |
| O2 | P3's knowledge-file updates (`MEMORY.md` and three references) are still not done; P4 adds to them (§9) | your word, in a separate turn |

### 0.2 Your points, and where they are answered

| Your point | Answer | Measured |
|---|---|---|
| The phaser's rate is not bipolar and has no special labels | **P3 got this wrong**: you never asked for either; both were my additions. `rte` becomes a plain 0 … 127 that rises everywhere: 0 reset, 1 hold, 2 … 63 an LFO, 64 … 127 tuned audio rate up to the top (§1) | rising for every note from 27.5 Hz to 3.52 kHz; the top is the note × 4.000 |
| The folds: `vol` is the depth, and at 0 the effect changes nothing, whatever the other rows say | the wet share fades in over `vol` 0 … 16; above that, the Drum's depth law is unchanged (§2) | `vol` 0: the output equals the input, bit for bit, in 360 runs (every kind, form, `frq` and `mix`) |
| `oct`: interval and detune become one normal bipolar control, ±2 octaves at the ends, semitones at discrete points, no special labels | `int`: −63 … +64 shown as the plain signed number. Every semitone from −24 to +24 sits exactly on a value; the values between are 33 / 50 / 67-cent detunes (§3.1) | all 49 semitones exact; the head rate within 1e-3 everywhere |
| `oct`: a subtle fuzz replaces detune, on the shifted signal only | `fuz` 0 … 127: a cubic soft saturation of the shifted voice only; the dry never passes through it (§3.2) | `fuz` 0 is bit-identical to P3's doubler (unison, every form); mix 0 with fuzz 127 is the input exactly; ≈ 4.9 % THD at full fuzz and typical level |

---

## 1. The phaser's `rte`

### 1.1 What P3 did, and why it changes

P3 made `rte` 64 … 127 an offset from the played note, centred on 96 and shown as −32 … +31, with
`rst` and `hld` at 0 and 1. You asked for none of that. Your words were: "At zero the phase of the
mod should reset and at 1 the phase of the mod should be static. Seems like the max rate should be
higher at 127. If it can be audio rate, make sure it is tuned."

The P3 law also did not rise everywhere. `rte` 63 was 20 Hz, but on a low note `rte` 64 fell below
that (A1, 55 Hz: 8.7 Hz).

### 1.2 The law (prototype)

| `rte` | Rate |
|---|---|
| 0 | stopped, the phase held at the sweep's start (reset) |
| 1 | stopped, the phase held where it is |
| 2 … 63 | an LFO: 0.05 × 400^((rte − 2)/61) Hz, so 0.05 Hz at 2 and 20 Hz at 63 (as P3) |
| 64 … 127 | the higher of two values. **The tuned rate:** the played note × 2^((rte − 103)/12), one semitone a step, the note × 4 at 127 (P4-D1). **A floor:** 20 Hz × 2^((rte − 63)/24), half a semitone a step up from 20 Hz. |

- **Why the floor:**
  - Without it, a low note's tuned rate at 64 would fall below the LFO's 20 Hz at 63.
  - The floor rises at half the tuned rate's slope, so the tuned rate always overtakes it before
    127, for any note above 32 Hz.
  - The comparison is done in log2 Hz, so there is still only one `alk_exp2f()`.
- **The cell:** the plain number 0 … 127, like any unipolar row.

### 1.3 Measured (`probe.txt`: the rate in Hz from the control's phase step)

| Note | `rte` 64 | 80 | 96 | 110 | 120 | 127 | Tuned from `rte` |
|---|---|---|---|---|---|---|---|
| 27.5 Hz | 20.6 | 32.7 | 51.9 | 77.7 | 104 | 127 | never: 4 × the note (110 Hz) is below the floor |
| 41.2 Hz | 20.6 | 32.7 | 51.9 | 77.7 | 110 | 164.8 | 118 |
| 55 Hz | 20.6 | 32.7 | 51.9 | 82.4 | 147 | 220 | 108 |
| 82.4 Hz | 20.6 | 32.7 | 55 | 123 | 220 | 329.6 | 94 |
| 110 Hz | 20.6 | 32.7 | 73.4 | 165 | 294 | 440 | 84 |
| 220 Hz | 23.1 | 58.3 | 147 | 330 | 587 | 880 | 64 |
| 440 Hz | 46.2 | 117 | 294 | 659 | 1,170 | 1,760 | 64 |
| 1,760 Hz | 185 | 466 | 1,170 | 2,640 | 4,700 | 7,040 | 64 |
| 3,520 Hz | 370 | 932 | 2,350 | 5,270 | 9,400 | 11,030 (the cap, fs / 4) | 64 |

- **Rising for every note**, checked at every value.
- **At the top:** exactly the note × 4.000 for notes from 41.2 Hz to 1,760 Hz. Below about 32 Hz
  the floor (127 Hz) is higher. Above 2,757 Hz the fs / 4 cap (11.03 kHz) applies, as in P3.

### 1.4 Cost

The control grows from 151 to 161 a block (+0.31 a sample); the loops are unchanged.

| | alx | clx | clx-m |
|---|---|---|---|
| `phs` | 44.75 | 44.81 | 45.28 |

All are under the chorus (47.59 / 46.75 / 46.75).

---

## 2. The folds: `vol` 0 changes nothing

### 2.1 Why the Drum's law alone does not do it

At `vol` 0 the Drum's depth is ×1, times the engine's input gain (P3: ×5 on the Alkaline, ×1 on
the Colloid). Even at ×1, every kind colours the sound:
- the bias (Tri, Sin, TrI) shifts the fold, and normalises the output by 1 / (1 + |bias|), up to
  −2.3 dB;
- Sin and SnD shape every sample;
- Asn adds its accent;
- Chb blends in T3;
- Fd2's second stage folds whenever its ratio is above 1.

So "nothing at 0, whatever the other rows say" needs the effect itself to fade out.

### 2.2 The law (prototype)

- **The fade:** the fold's wet share is the `mix` row's share × min(`vol`, 16)/16 (P4-D2).
  - At `vol` 0 the share is 0, so the output is the input exactly. This is the mix law's own
    exact zero (law ADV-MIX0).
  - Over 0 … 16 the folded sound fades in at the Drum's lowest depth.
  - From 16 up, `vol` is the Drum's depth law, unchanged.
- **Ramping:** the share ramps per sample as every mix does, so a `vol` move from 0 does not
  click.
- **The depth word** is unchanged.

**Measured (`probe.txt`):**
- **`vol` 0:** 0 samples differ from the input over 360 runs (8 kinds × 3 forms × `frq` 0 / 40 /
  64 / 100 / 127 × `mix` 1 / 64 / 127, 8 blocks each, with a note trigger).
- **The share at `mix` 127:**

  | `vol` | 0 | 1 | 2 | 4 | 8 | 12 | 16 | 20 |
  |---|---|---|---|---|---|---|---|---|
  | wet share | 0 | 2,047 | 4,095 | 8,191 | 16,383 | 24,575 | 32,767 | 32,767 |

**Cost:** the control grows from 171 to 176 a block (+0.16 a sample); the loops are unchanged.

| | alx | clx | clx-m |
|---|---|---|---|
| Tri / TrD / TrI | 29.06 | 40.53 | 29.50 |
| Sin / SnD | 40.19 | 40.53 (plays Tri / TrD) | 40.62 |
| Asn | 38.16 | 40.53 (plays Tri) | 38.59 |
| Chb | 30.12 | **43.59** (the dearest fold) | 30.56 |
| Fd2 | 36.06 | 40.53 (plays TrI) | 36.50 |

---

## 3. `oct`

### 3.1 One interval row

- **The value:** `int` is `dpt` − 63, from −63 to +64, shown as the plain signed number (no
  special labels).
- **Its pitch:** a table, `advOctSemi[128]`.
  - Semitone s (from −24 to +24) sits exactly at the value ±round(|s| × 63/24).
  - Between two semitones the pitch is linear, so the values in between are detunes of 33, 50 or
    67 cents (the semitones lie 2 or 3 values apart).
  - The ends are −24 at 0 (−63) and +24 at 126 and 127.
  - Around the centre: ±1 is ±33 cents and ±2 is ±67 cents, the doubler's detune now folded into
    the same row.
- **The glide:** unchanged. The interval glides at the Colloid's `slw` and at the Alkaline's slide
  rate.
- **The detune row** is gone; `rte` becomes the fuzz (§3.2).

**Measured (`probe.txt`, `oct_table.txt`):**
- 50 values sit on an exact semitone, and all 49 semitones from −24 to +24 are present.
- The table only rises: it is strictly increasing apart from the end pair 126 / 127, which are both
  +24.
- The head's rate equals 2^(semitones/12) within 1e-3 at all 128 values.

The table is 512 B of flash. In the implementation it comes from the table generator, with a check
of the same properties.

### 3.2 The fuzz row

**Where.** The fuzz is applied to the input as it is written into the shifter's ring.
- The ring feeds only the shifted voice; the dry takes its own path, so the dry never passes
  through the fuzz.
- The fuzz is memoryless, so fuzzing what goes into the shifter is the same, for a delay, as
  fuzzing what comes out. At other intervals it differs only in that the two heads' crossfade
  blends fuzzed samples.

**The law: a cubic soft saturation, blended by the row.** With f = `fuz`/127:
- **The Colloid:** v − f·v³/3 (v in full-scale units). It never folds back, and at full scale and
  full fuzz it gives 2/3 of the input.
- **The Alkaline:** its signal runs about 17 dB lower (P3: 0.144 of full scale at its init
  settings). So it is gained ×5 into the same curve, clamped at the knee (32,768/5 = 6,553), and
  scaled back:
  - v + f·((u/5 − v) − u³/15), with u = sat(5v);
  - its typical peak then sits where the Colloid's does.
- **At f = 0** the ring holds the input exactly. Measured: the doubler's output at `fuz` 0 is bit-identical to P3's at unison, on every form, over 200 blocks (`fuzz0_cmp.c`).

**Measured** (`probe.txt`): the shifted voice at `int` 0 (a pure delay), `mix` 127, a 441 Hz
sine. THD is harmonics 2 … 9; the level is the fundamental against fuzz 0.

| Engine, peak | `fuz` 32 | 64 | 96 | 127 |
|---|---|---|---|---|
| Alkaline 4,700 (init) | 1.11 %, −0.29 dB | 2.29 %, −0.58 dB | 3.56 %, −0.89 dB | **4.88 %, −1.19 dB** |
| Alkaline 9,000 (`alk_drive` 0.5) | 4.57 %, −0.46 dB | 9.67 %, −0.95 dB | 15.40 %, −1.46 dB | 21.64 %, −1.99 dB |
| Alkaline 16,000 | 4.06 %, −1.17 dB | 9.50 %, −2.53 dB | 17.14 %, −4.13 dB | 28.22 %, −6.03 dB |
| Colloid 12,000 | 0.28 %, −0.07 dB | 0.57 %, −0.15 dB | 0.86 %, −0.22 dB | 1.15 %, −0.30 dB |
| Colloid 23,000 (typical) | 1.06 %, −0.27 dB | 2.19 %, −0.56 dB | 3.39 %, −0.85 dB | **4.64 %, −1.14 dB** |
| Colloid 32,000 | 2.11 %, −0.54 dB | 4.51 %, −1.11 dB | 7.26 %, −1.72 dB | 10.34 %, −2.36 dB |

- At typical levels both engines give about 5 % at full fuzz: subtle, as asked.
- The Alkaline above its knee limits harder (P4-D4).
- `mix` 0 with `fuz` 127 is the input exactly: 0 samples differ, all three forms.

**Measured and not kept:**

| Version | Result |
|---|---|
| ×8 into the knee on the Alkaline | 22.5 % THD at its init level and 35 % at 16,000, with −9.9 dB: an aggressive distortion |
| the fuzz applied to the shifted output | 86 / 85 a pair; **over** on both engines (49.75 / 49.59) |

**The ramp.** The fuzz amount ramps every pass, as the mix does.
- The two ramps share one word: the mix in the low half (0 … 32,767), the fuzz factor in the
  high half.
- One add steps both, exactly: the low half never leaves its range, so no carry crosses into the
  high half.
- SMLAWB reads the mix and SMLAWT reads the fuzz.
- This is what brought the Colloid's stereo loop from 81 to 77 a pair, under budget.

### 3.3 The Colloid's routes

The fuzz law differs per engine, so the Colloid runs its own loop in both routes. In a mono route
L = R, so the loop gives the same signal there. The mono route no longer borrows the Alkaline's
loop (P3), and its cost equals the stereo route's.

### 3.4 Cost

| | alx | clx | clx-m |
|---|---|---|---|
| `oct` | **45.75** (78 a pair; 1.84 left) | **45.66** (77 a pair; 1.09 left) | 45.66 (the same loop) |

- P3's figures were 41.84 / 43.50 / 42.47.
- The control grows from 131 to 137 a block.

---

## 4. Cost summary (instructions a sample; the prototype image)

`advfx_cpu.py` (`cpu.txt`). The chorus is the budget: **Alkaline 47.59, Colloid 46.75**.

| Type | alx | clx | clx-m |
|---|---|---|---|
| `phs` | 44.75 | 44.81 | 45.28 |
| `cmb` | 47.28 | 44.81 | 44.81 |
| `oct` | 45.75 | 45.66 | 45.66 |
| Tri / TrD / TrI | 29.06 | 40.53 | 29.50 |
| Sin / SnD | 40.19 | 40.53 | 40.62 |
| Asn | 38.16 | 40.53 | 38.59 |
| Chb | 30.12 | 43.59 | 30.56 |
| Fd2 | 36.06 | 40.53 | 36.50 |

**Every type fits on every form.** `cmb` is unchanged; it is still the tightest (0.31 left).

## 5. The other gates (prototype image against P3's final image)

| Gate | Result |
|---|---|
| UI-OS loops | 185 / 185 exact |
| UI-OS paths | identical |
| `elf_p4_check` | 84 / 84 exact; mixer hot loops 37 equal |
| `elf_s099_check` | 16 / 16 exact |
| the mixer's per-block path | 773 |
| `colloid_cpu` | pwm6-par 400.8, clx-pwm6-par 447.6 |
| `katran_cpu` | 376.2 |
| `crumpbit_cpu` | 183.6 / 203.6 |

**Unchanged.** Only `AdvFx.c` moved.

## 6. Memory

- **Flash:** 705,236 → 705,788 B (**+552**): the interval table's 512 B and the code.
- **RAM:**
  - none in the image;
  - the doubler's state gains 12 B (the fuzz ramp), inside the unit's 288-byte tail (asserted).

---

## 7. Laws and breaks (host, `modules/advfx.c`)

These P3 laws change because the behaviour changes (the prototype fails them, as expected):

| Law | Change |
|---|---|
| ADV-PHS | the rate table becomes §1.2's, checked as rising at every value for notes 27.5 Hz … 3.52 kHz, with the top exactly the note × 4 where neither the floor nor the cap applies |
| ADV-FOLD | the Drum's-law references run at `vol` ≥ 16. New: at `vol` 0 the input exactly (every kind, form, `frq`, `mix`), and the share law of §2.2 |
| ADV-OCT | the head rate at every `int` value from the table; the band and splice laws at the semitone stops |
| ADV-SLEW | the targets come from the table |
| ADV-ROUTE | `oct`'s mono route is no longer the Alkaline's loop; L = R stays |
| ADV-TEXT | `rte` plain; `int` signed; `fuz` plain; the names `int` / `fuz` |

New:

| Law | Checks |
|---|---|
| ADV-FUZZ | `fuz` 0 is the clean shift bit for bit; `mix` 0 with any `fuz` is the input exactly; the THD and level at the two typical peaks within 0.5 % and 0.2 dB of §3.2's table; the packed ramp lands both halves exactly |
| ADV-SEMI | the table: 49 semitones exact; rising; the ends ±24 |

**New breaks**, each to fail its law:

| Break | Fails |
|---|---|
| the floor removed from the phaser's rate | ADV-PHS (A1 falls at 64) |
| the fold fade removed | ADV-FOLD (`vol` 0 not exact) |
| the fuzz's cube sign flipped | ADV-FUZZ |
| the packed ramp's halves swapped | ADV-FUZZ |
| a table anchor moved | ADV-SEMI |

---

## 8. What the implementation changes

| File | Change |
|---|---|
| `AdvFx.c` | the phaser's rate law and its value text; the folds' fade (a `adv_hdrStep` form that takes the target share); `oct`'s control (the table, the fuzz ramp), both loops (the ring written last, with the fuzz; the packed ramp), the Colloid's one loop, its names `int` / `fuz` and its text; `adv_smlawt()`; the comment blocks |
| `tools/chorus/gen_advfx_tables.py`, `AdvFxTables.h` / `.c` | `advOctSemi[128]`, with the check of §7 |
| `tools/dsp_test/advfx_cpu.py` | `oct`'s mono route is the Colloid's own loop |
| `tools/dsp_test/modules/advfx.c`, `Makefile` | §7 |
| `AlkalineParameters.c`, `ColloidParameters.c` | the rows' comments (the `rte` law; `int` / `fuz`) |

All of it is in `proto.patch`, apart from the generator, the laws and the comments.

## 9. Statements this makes out of date

- `S109_P3_IMPLEMENTATION.md` §0.2 and C4.2 / C4.4 / C4.5 (the phaser's rate text and law, `oct`'s
  rows, the folds at `vol` 0).
- P3's pending knowledge-file updates (O2) should describe P4's rows, not P3's.

## 10. Records (`tools/dsp_test/baselines/s109/p4/`)

| File | What |
|---|---|
| `proto.patch` | the prototype against the tree (`AdvFx.c`, `advfx_cpu.py`); applies with `git apply -p0` |
| `cpu.txt` | `advfx_cpu.py` on the prototype image, and the other gates |
| `p4probe.c`, `probe.txt` | the host probe and its output: §1.3, §2.2, §3.1, §3.2 |
| `fuzz0_cmp.c` | `fuz` 0 against P3's doubler, bit for bit (its result is at the end of `probe.txt`) |
| `oct_table.txt` | the interval table and its checks |

---

## 11. Order of work

1. **Generator and table:** `advOctSemi[]`, with its check.
2. **`AdvFx.c`:** from `proto.patch`, with the comment blocks.
3. **Laws and breaks:** §7.
4. **Build and gate:** `make -B all`; `advfx_cpu.py`; the gates of §5; the whole host suite.
5. **The record:** `S109_P4_IMPLEMENTATION.md`.
6. **The device run:** O1, with P3's.
