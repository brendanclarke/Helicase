# Katran — DSP Modelling Reference

> Dual feedback core drone/noise synth. 10th instrument type (9th enum), Basic class.
> Introduced in Session 103. Reworked in Session 105 (Part A).
> Source: `S103_KATRAN_NOISE_SYNTH.md` (revision 3), S103 implementation docs,
> `S105_P1_KATRAN_FURTHER_TWEAKS.md` (revision 3), `S105_P1_IMPLEMENTATION.md`.

---

## 1. Architecture

The Katran is a dual-core drone/noise synth built around a feedback delay loop. Each core (A and B) runs an oscillator → TORCIDO shaped nonlinear processor → band filter → delay ring loop, with hard sync from the delay output back to the oscillator. Core A runs at full sample rate (32 samples per block); core B runs at half rate (16 samples at fs/2). The two cores are mixed through a free-running 2×2 stereo rotation matrix, with an optional output drive in each core's loop.

The instrument operates on a run/kick model: the `run` row turns the loop on or off with a decay; `kik` bursts energy into a sounding loop. There are no note envelopes — the loop sustains continuously while `run > 0` and decays naturally when `run = 0`. Two chaos envelopes (fast → output gain, slow → band filter + F3) are free-running cycling function generators that never reset on triggers. The patch LFO runs at a step-synced rate, pulled toward the sequencer clock.

```
         ┌─── Osc 2 (renders first; self-feedback ph + bFbK·y[n-1]) ────────────┐
         │  One oscillator (plain/pwm/warp/buf per A8), both cores read it       │
         └──────────────────────────────────────── B ────────────────────────────┘
                                                    ↓
         ┌─── Core A (full rate, 32 samples/block) ──────────────────────────────┐
         │                                                                        │
         │  delay read ←── ring  (FM mode: pos -= pmQ·B[n])                      │
         │       ↓                                                                │
         │  OSC A ──→ TORCIDO (ch0 + ch1×ring) ──→ BAND (HP→LP+reso) ──→ ring   │
         │    ↑ sync                                                              │
         │    └────────────────────── delay output ──────────────────┘            │
         │                                                                        │
         │  [optional: cubic drive y = c(A - Bc²)]                               │
         │  Output: t1(c0 + c1·B)   ring mode: c1 = ringDepth/127               │
         │                           FM mode:   c1 = 0, c0 = dry VCA            │
         └──────────────────────────────────────── a ─────────────────────────────┘
                                                    ↓
         ┌─── Core B (half rate, 16 samples at fs/2) ────────────────────────────┐
         │  Same structure as Core A. Cross-feedback one block old.               │
         │  Output interpolated to full rate: (hPrev + o)/2 then o               │
         └──────────────────────────────────────── b ─────────────────────────────┘
                                                    ↓
         ┌─── Stereo Rotation Matrix ────────────────────────────────────────────┐
         │   L = P·a + Q·b          (rotation + width + CE fast + norm ×1.49)   │
         │   R = −k·gR·a + r1·b    (no-collapse form when k = −1)               │
         └──→ F3 (tone, one-pole LP/HP tilt on L and R) ──→ mixer ──────────────┘
```

---

## 2. The Feedback Delay Loop

### 2.1 Delay Ring

Each core owns one 2,048-sample int16 ring buffer, provided by an FxBuffer voice unit (2 units per Katran, 1 per core). The ring is a circular buffer addressed by a write position `w` that advances by block size each block.

**Delay time:** `tim` row (0..127) maps through `katDelayK[128]` to 1–50 ms. Core A's delay is in full-rate samples; core B's delay is `tA / 2` (pitch-matched: a `tim` value of X means the same pitch on both cores).

**Delay read (Q16 fixed-point, the O1/B1 fix):**

The raw float delay position `idx = (w + n + KAT_RING) − T` can be negative when the write pointer hasn't wrapped far enough. In P1, `(int32_t)idx` truncated toward zero, giving extrapolation (not interpolation) for 87 % of the ring cycle. The fix converts to Q16 fixed-point:

```c
pos = ((w + n + KAT_RING) << 16) − Tq;      // Tq = T in Q16
i0  = (pos >> 16) & mask;                     // always the floor
frac = (pos >> 1) & 0x7FFF;                   // 15-bit fraction
y   = ring[i0] + frac × (ring[i0+1] − ring[i0]) >> 15;
```

All integer arithmetic — no float conversion, no negative-index problem.

**Dry tap:** a fixed 32-sample tap (core A) or 16-sample tap (core B) read from the same ring, mixed with the oscillator output for the oscillator's starting transient (`dmx` fixed at 64).

### 2.2 Hard Sync

The delay output crosses a threshold → `rst` fires → the oscillator's phase resets. In P1 this was a branch; P4 made it branch-free:

```c
cur  = (dly[n] > KAT_SYNC_THRESH);
rst  = cur & ~prev;              // rising edge only
keep = rst − 1;                  // 0xFFFFFFFF if no reset, 0 if reset
q   -= ph & ~keep;               // carry PWM offset before reset
ph  &= keep;                     // phase = 0 on reset
row  = rst ? rowNext : row;      // new wave row on reset
prev = cur;
```

No branch per sample. The compiler emits conditional-select (IT/CSEL) instructions.

### 2.3 Feedback Gain (Run/Kick)

**Run:** `run` 0..127. 127 = on (loop gain 1.0 × feedback); 0–126 = off, with a decay time 0.25–60 s via `katRunK[128]`. The decay multiplier `gr` is applied per sample to the loop gain. When `gr` reaches 0, the loop is silent but the graph still runs (constant-CPU rule).

**Kick:** `kik` 0..127. A trigger burst into a sounding loop:
- 0–63: burst depth only (noise energy injected into the ring for ≈ 80 ms)
- 64–127: full burst plus a feedback swell (loop gain temporarily raised, then decayed)
- Kick decay: ≈ 80 ms via `katKickK[128]`

**Re-arm ceiling (B4 fix):** `newGr = min(newGr, 1)` before applying the ramp step — prevents the loop gain from exceeding 1.0 for one block when a kick arrives during a sounding drone.

---

## 3. Oscillator (OSC A)

### 3.1 Forms

Each core runs one of four OSC A forms:

| Form | Inner loop | Notes |
|------|-----------|-------|
| **Plain** | `out = ring[ph >> shift]` | Direct ring read at current phase |
| **PWM D** | `out = (ring[ph] + sign × ring[ph + offset]) >> 1` | Pulse-width modulation by delayed second read; sum halved (B2 fix) |
| **Warp** | `out = ring[warpFn(ph)]` | Phase distortion via a warp function |
| **Arena** | `out = arena[ph & 1023]` | 1,024-sample window read from the FxBuffer DTCM arena |

The form is selected by the oscillator's `typ` row (wav/wtb/pwm/buf). Each oscillator has its own type and wave (A8). `buf` reads the arena; the other three are table forms.

### 3.2 Core A vs Core B Wrappers

One `always_inline` body `kat_aBody(form, half, ...)` serves 8 wrappers:

| Wrapper | Form | Rate |
|---------|------|------|
| `kat_aPlainCoreA` | plain | full (32 samples) |
| `kat_aPlainCoreB` | plain | half (16 samples) |
| `kat_aPwmDCoreA` | pwm | full |
| `kat_aPwmDCoreB` | pwm | half |
| `kat_aWarpCoreA` | warp | full |
| `kat_aWarpCoreB` | warp | half |
| `kat_aArenaCoreA` | arena | full |
| `kat_aArenaCoreB` | arena | half |

`form` and `half` are compile-time constants in each wrapper — the compiler removes all dead branches.

**Core B's oscillator:** phase step is `2 × incA[1]` (double step to match the half-rate sample clock). Octave cap: core A caps at 0.45 fs; core B caps at 0.45 (fs/2). Phase tracking is shared — a note change moves both cores' oscillator frequencies together.

### 3.3 Arena Read

`fxbuf_arenaView(base, samples)`: a read-only accessor returning a pointer to 1,024 int16 samples from the FxBuffer's DTCM arena. The arena contents are whatever the Effect, voice units and power-up garbage left there — there is no guarantee of meaningful audio.

**Conditioning:** DC block (single-pole HP), damping LP (`dmp` row: open → ≈ 300 Hz), and `kat_osat16()` guard saturation (SSAT on device, two-sided compare on host). The B3 fix added the saturation to prevent int16 wrapping on DC block overshoot.

**Type selection (A8):** each oscillator's `typ` row selects its form. An oscillator with type `buf` reads the arena; `wav`/`wtb`/`pwm` use the ring table. The `dmp` row shows `---` unless at least one oscillator is `buf`. Osc 2 has its own type (`kat_b_type`) and wave (`kat_b_wave`) with its own wavetable bind.

### 3.4 `kat_osat16()`

Saturating int16 store: on the device, compiles to `SSAT r, #16, r` (a single-cycle ARM instruction). On the host, it's a two-sided compare-and-clamp. Applied to all ring writes and arena conditioning outputs.

---

## 4. TORCIDO (Shaped Nonlinear Processor)

Inside the feedback loop, after the oscillator and before the filter. Two channels:

- **Channel 0 (cubic):** `y = x − x³/3` (soft saturation)
- **Channel 1 (tube fold):** a folding waveshaper with adjustable depth

`drv` row controls the TORCIDO input level. OSC B rings channel 1 of each core's TORCIDO output — ring modulation between the oscillator's raw output and the tube-fold channel.

**TORCIDO levels (`lv1`, `lv2`):** fixed constants (60, 64), not exposed as rows.

---

## 5. Filters

### 5.1 Band Filter (S105 A4, replacing F1 + F2)

A one-pole HP → one-pole LP band filter with resonance feedback, inside the feedback loop after TORCIDO. Replaced the F1 TPT SVF and F2 one-pole low-cut. Saves 17.1 instructions/sample.

**Per sample per core:**
```
x'  = mk * xin + r * sL           // resonance feedback (sL is last sample's output)
sH += gH * (x' - sH);  hp = x' - sH   // HP one-pole
sL += gL * (hp - sL)              // LP one-pole
u   = sL                          // replaces F1(F2(xin))
gH += dgH;  gL += dgL            // per-sample ramps
```

**Three rows:**
- **`cut` (PM63 cutoff):** bipolar. t = (cut − 63) / 63. Below centre: HP corner sweeps up, LP stays at ceiling = full band sweeping into a high-pass. Above centre: LP corner sweeps down, HP stays at floor = full band sweeping into a low-pass.
- **`wid` (0..127 width):** 0 = wide open (both corners at floor/ceiling), 127 = narrow band. The corners close on their centre c = (hpCorner + lpCorner) / 2 as width falls.
- **`ofs` (PM63 offset):** core A's corners shift by +24·o semitones, core B's by −24·o. Positive raises A's band against B's.

**Corner law (from Colloid's noise band):**
- Width w = wid/127, cutoff t = (cut − 63)/63, in semitones above 20 Hz (0..115.7 core A; 0..104 core B at 8.1 kHz ceiling).
- Full width (w = 1): HP corner = t·115.7 (or 0 if t < 0), LP corner = 115.7 (or (1+t)·115.7 if t < 0).
- Partial width: each corner = centre + w·(full corner − centre).
- Both corners use impulse-invariant one-pole: G = 1 − exp(−2πf/fs). No tan(), no division (F1 had 2 VDIV/core).
- Core B uses half-rate G: `f2K(2 − f2K)`.

**Resonance:**
- r = r_max · max(0, 1 − w/0.5)²: no resonance in the upper half of width, rising below.
- r_max = 1.8, so r·Gc ≤ 0.9 (+20 dB at the centre). Peak = 1/(1 − r·Gc).
- Make-up mk = 1 + 1.0·(1 − w)² for band loss at centre.
- Stability: a loop gain below 1 is stable whatever the phase of the one-sample delay.

**Tracking (automatic):** both corners move by 0.85·(1 − w)·(loop pitch − reference) semitones. None at width 127, most at a narrow band. A narrow resonant band stays on the same harmonic of the comb as `tim` moves.

**Modulation sources:** patch LFO cv·lfl·12, slow chaos envelope 48·d_s·(L_s − 0.5), slew KAT_SLEW 0.28/block.

**`kat_bandTargets()` (S105 F-5 optimisation):** both cores' targets computed in one call — clamps, corner law, r and mk are core-independent and computed once a block. The core loop writes its ramped gH/gL back (F-6), so the next ramp starts exactly where the previous one ended.

### 5.2 F3 — Output Tone Filter

`ton` row (PM63): <63 LP closing, 63 open (bit-exact pass), >63 HP opening. Applied **after** the stereo rotation matrix, on L and R (moved from before the matrix in S105 A5). On the mix page. Modulated by slow chaos envelope at half depth.

---

## 6. Chaos Envelopes (S105 A3: 7 rows → 4)

Free-running cycling function generators. They **never reset** on triggers, kicks, or any event — they cycle continuously from power-on. The engine (`kat_ceStart()`/`kat_ceStep()`) is unchanged; the control law was rewritten.

| Envelope | Destination | Depth law |
|----------|-------------|-----------|
| **Fast** (CE1) | Output gain (via the stereo matrix) | d_f = x² (from `chs`) |
| **Slow** (CE2) | Band filter centre ±24 semitones + F3 ±12 | d_s = x(2−x) (from `chs`) |

Time constants from `katCeTimeK[128]`. The chaos envelope is a smooth random walk, not a stepped LFO.

### 6.1 The Four Rows

| Row | Law |
|-----|-----|
| **`chs` (Chaos Depth, 0..127)** | x = chs/127. Slow depth d_s = x(2−x): comes in first. Fast depth d_f = x²: the faster envelope comes in more at higher depths. Output gain = 1 − d_f + d_f·L_fast. Band centre += 48·d_s·(L_slow − 0.5) semitones. Also: LFO per-cycle jitter chs·0.1, rotation per-turn jitter chs·0.5. |
| **`cyc` (Chaos Cycle, 0..127, higher = faster)** | T_fast = katCeBlocks[127 − cyc] (10 ms..60 s, table read backwards). T_slow = N·T_fast with N = 1 + round(7·(cyc/127)²), giving N = 1..8. Integer N makes the pair repeat exactly. At the top: 10 ms fast, 82 ms slow. |
| **`skw` (Chaos Skew, PM63)** | s = −1..+1. Rise share: slow = 0.5·(1 + σ_s), fast = 0.5·(1 + σ_f), where (σ_s, σ_f) = (s, −s) rotated by φ from `imd`, clamped ±1. At φ = 0: opposite on the other envelope. The ≥3-block stage rule stays. |
| **`imd` (Chaos Intermod, 0..127)** | m = imd/127. (i) Per-cycle time ×2^(m·r) and peak 1 − m·\|r2\|/2. (ii) Cross-rate coupling: fast step ×(1 + 0.8·m·(2·L_slow − 1)), slow ×(1 − 0.4·m·(2·L_fast − 1)). (iii) Above m = 0.5: the skew pair rotates φ += (π/2)·(2m − 1) per slow cycle. (iv) Loud-loop hurry above m = 0.5. |

### 6.2 What `imd` Does (Intuition)

- **`imd` 0, `chs` > 0:** two envelopes in an exact N:1 rhythm. Predictable, repeating pattern.
- **Rising `imd`:** per-cycle drift breaks the exact ratio; mutual pull makes the envelopes interact.
- **`imd` above 64:** the skew pair rotates (a quarter turn per slow cycle at 127), so the shapes cycle through opposite → same → swapped → … The loud-loop hurry also kicks in.
- **`imd` 127:** maximally chaotic, with rotating shapes and strong mutual pull.

---

## 7. Stereo Rotation

### 7.1 The Rotation

`kat_rotate` row: 0 = still; 1..127 = 0.01–4 Hz (log scale via `katRotationK[128]`). The rotation is free-running (no reset, no transport sync). Phase starts at 0 (core A left, core B right).

**Core placement:** core A's pan `p = −cos(2π × phase)`. Core B at `−p` (always diametrically opposite). Equal-power gains `gL = √((1 + p)/2)`, `gR = √((1 − p)/2)`.

**Chaos jitter:** at each new turn (phase crossing 0 or 0.5), the rotation rate is scaled by `2^(±0.5 × chs')` where `chs'` is the normalised chaos amount. This makes the rotation speed subtly irregular.

### 7.2 The No-Collapse Width Law

**The problem (P5):** the P4 rotation panned two cores in opposite directions. At the centre crossing (twice per turn), `gL = gR = 0.707`, making `L = R` → mono collapse.

**The fix:** one sign change. The base rows become:

```
L0 =  gL·a + gR·b
R0 = −gR·a + gL·b        (orthogonal: dot product = 0)
```

The two rows are orthogonal and of equal norm — a rotation of the (A, B) pair. At the centre crossing: `L = 0.707(a + b)`, `R = 0.707(b − a)` — sum and difference, never mono.

### 7.3 The `wid` Row (Bipolar, DTYPE_PM63)

Stored value 63 = display 0 (the default, full spread with no collapse). The law:

| Display d | k | w | What you hear |
|-----------|---|---|---------------|
| +1…+64 | −1 | 1 + d/64 (to 2.0) | wider than natural, no collapse |
| **0** (default) | −1 | 1 | full spread, no collapse |
| −1…−12 | −1 → +1 linearly | 1 | collapse fades in gradually |
| −12 | +1 | 1 | P4 law (full spread with collapse at centre) |
| −13…−63 | +1 | (63+d)/51, 1→0 | P4 law narrowing to mono |

**Matrix form with `r1`:**

```
L = w × (gL·a + gR·b)
R = w × (k·gR·a + r1·b)
```

where `r1 = √(1 − k²·gR²)`.

**Why `r1` instead of `gL`:** with plain `gL`, R's core-A term passes through zero at the transition `k = 0`, leaving R **silent** at rotation phase 0.5. `r1` keeps R's row at full power for every k.

### 7.4 Scale Folding (C2 Optimisation)

The P1 core loop computed at each sample:
```
out = (t1 × ((1−rk) + rk × bLvl × B) + g2 × t1) × (1/32768) × gain × ...
```

P4's scale folding pre-computes per-block:
```
c0 = (levelA × (1 − ringK) + g2) × (1/32768) × ceGain × normGain
c1 = levelA × ringK × bLvl × (1/32768) × ceGain × normGain
```

The inner loop becomes `out = t1 × (c0 + c1 × B)` with `c0`/`c1` ramped per sample. All the multiplies, the 1/32768 scale, the int16 conversion gains, and the envelope gains are folded into two coefficients computed once per block. Saving: core loop 101→85 (A), 111→93 (B).

### 7.5 Output Matrix (C3 Optimisation)

The P2 output stage had separate M/S width, CE1 ramp and per-side scales. P4 folds everything into one 2×2 matrix:

```
L = P·a + Q·b
R = Rp·a + Rq·b
```

where P, Q, Rp, Rq carry the rotation, width, CE1 gain, normalisation and int16 scale. Four gains, ramped per sample. Per-block overhead: one `alk_exp2f`, one table read, two VSQRT, plus the four ramp targets. Saving: output 42→35.

---

## 8. The Dual Full/Half-Rate Core Pair

### 8.1 Why

The P1 implementation measured 534.7 instructions per sample — 40 % over the 380 gate. The plan's estimate was wrong because it was based on Colloid per-loop costs, which keep int32/float buses and don't include the int16↔float conversions at every Katran stage boundary. After all O1–O6 savings, the estimate was still 8–16 % over.

Running core B at half the sample rate halves its per-sample cost while keeping the same number of features. Combined with the branch-free sync (C1) and scale folding (C2), the total dropped from 534.7 to 363.3.

### 8.2 Sound Differences

Core B at half rate:
- Loop band stops at ≈ 11 kHz (band filter LP at 8.1 kHz max). Darker, less drive aliasing.
- 2× linear interpolation on the delay read adds gentle top-octave roll-off.
- Half a full-rate sample of group delay on B.
- Shortest B comb: 0.73 ms (same as A's: 16 half-rate = 32 full-rate samples).

These differences are part of the instrument's character — the two cores are intentionally not identical.

### 8.3 Cross-Feedback

| Direction | Method |
|-----------|--------|
| A reading B | Core B's block held in `blkD[1][]`; core A reads `blkD[1][n >> 1]` (nearest half-rate sample) |
| B reading A | Core A's block in `blkD[0][]`; core B reads `blkD[0][2k]` (every other full-rate sample) |

Cross-feedback is always one block old (no intra-block dependency).

### 8.4 Ramps

Core B's ramp steps are `2 × stepA` to cover the same parameter distance in half as many samples. Core A's ramps are per-sample as usual.

---

## 9. Tables

| Table | Source | Domain | Range | Purpose |
|-------|--------|--------|-------|---------|
| `katRunK[128]` | `gen_kat_tables.py` | 0..127 | Exponential decay | Run decay multiplier (0.25–60 s) |
| `katKickK[128]` | `gen_kat_tables.py` | 0..127 | Burst envelope | Kick burst and swell profile |
| `katCeTimeK[128]` | `gen_kat_tables.py` | 0..127 | Cycle rates | Chaos envelope time constants |
| `katDelayK[128]` | `gen_kat_tables.py` | 0..127 | 1–50 ms | Delay time in samples (full rate) |
| `katTrackK[128]` | `gen_kat_tables.py` | 0..127 | Semitone offsets | Tracking offset for F1 tracking modes |
| `katPlfoInvTicks[128]` | `gen_kat_tables.py` | 0..127 | 1/ticks | Step-synced patch LFO rate (A2). 21 stops, /64..32 bars |
| `katPlfoStopRow[21]` | `gen_kat_tables.py` | — | row indices | The 21 stop rows for display |
| `katRotationK[128]` | `gen_kat_tables.py` | 0..127 | 0.01–4 Hz | Stereo rotation rate (log) |

---

## 10. Ring/FM Modes (S105 A6)

### 10.1 The Modes

The `kat_ring_mode` row (`r/f`) selects per core whether Osc 2 rings the core's output or phase-modulates its delay loop:

| `r/f` | Core A | Core B |
|--------|--------|--------|
| `rng` | ring (default) | ring |
| `fmA` | FM | ring |
| `fmB` | ring | FM |
| `fAB` | FM | FM |

**Ring mode (default):** Osc 2 multiplies the core's output via the scale-folded gains. The ring crossfade `rk = ringDepth/127` (A5 fix F-3) blends dry to ring. `rk = 0` is fully dry; `rk = 1` is fully ring.

**FM mode:** a core in FM drops its ring (c1 = 0, c0 = dry VCA gain), and `dpt` becomes the FM depth. The delay read's timed tap is displaced by Osc 2 every sample:

```
pos -= (pmQ × B[n]) >> 8
```

where pmQ = ringDepth × 128. This is FM of everything in the loop — it's heard at once since `t1` is computed from the same read, and it builds up with feedback.

### 10.2 Staged-Read Rule

The FM tap must not read ahead of the write pointer. The delay time clamp becomes T ≥ 32 + k samples (core B: 16 + k/2), computed per block from the FM depth. With k = 0 (ring mode), it is the original clamp.

### 10.3 Identity and Interaction

`rng` with kq = 0 is exactly the original integer delay read. FM leaves `kat_aBody()` untouched, so it does not compete with any future cross-sync changes to the oscillator loop.

---

## 11. Osc 2 Self-Feedback / Sidebands (S105 A7)

DX-style operator feedback on Osc 2: each Osc 2 loop reads at `ph + bFbK·y[n−1]` instead of `ph`. The plain phase still drives the step, the wrap flag and the row swap — only the read position is offset.

**Progressive sideband addition:** at low `sdb` the first partials appear; at high `sdb` the spectrum fills to a bright noise. The feedback creates intermodulation sidebands whose number and amplitude increase with the feedback gain.

**Scaling above 2 kHz:** `bFbK` is reduced as the fundamental rises above 2 kHz, preventing excessive high-frequency energy at high pitches (aliasing and harshness).

**Law (KT-SDB):** measured with a 2,048-sample DFT at one exact cycle (incB = 2^32/2048, Sin waveform), checking energy above the fundamental vs `sdb`.

---

## 12. Output Drive (S105 A5)

A cubic soft-clip in each core's inner loop, on `o` before the int16 ring store. Two wrappers per core: `kat_coreRenderA/B` (plain, no drive) and `kat_coreRenderAD/BD` (with drive), selected per block by `drv > 0`.

**Law:**
1. Input gain G = 2^(4·drv') (×1..×16), folded into the scale-fold gains c0/c1 (free: no extra operations in the loop).
2. Clamp: c = clamp(o·s, ±1.5).
3. Cubic: y = c·(A − B·c²), where A and B carry the cubic (4/27), the make-up M = G^−0.6, and the int16 scale. Computed per block.

**`drv 0` is bit-identical to no drive:** the plain wrappers run, so the unchanged core loop is preserved exactly. The gate counts the dearer (drive) wrappers.

**Cost:** +13.5 instructions/sample (+9 core A, +9 per half-rate sample core B). This is the entire Part A CPU overrun and the reason Part B was not implemented (D-S105-2).

**Open issue (R-3):** hot dry patches (ringDepth 0, fbk 127, Torcido 127) clip 5.88% of output samples at ±32,767. The drive make-up (gain^−0.6) is too strong at drv 127 (≈7 dB quieter than drv 0). Both are step-5 by-ear items.

---

## 13. Step-Synced Patch LFO Rate (S105 A2)

### 13.1 The Table

`katPlfoInvTicks[128]` (storing 1/ticks) replaces the former `katPlfoHz[]` (free-running Hz). 21 stops from /64 (6 ticks, row 127) to 32 bars (12,288 ticks, row 0). Equal ratios between stops (≈6% a row, about a semitone). Fast at the top. The block's phase step = bpm × invTicks[r] × 96 × 32 / (60·fs).

Key stops: row 127 = /64 (32 Hz at 120 BPM), row 69 = /2 (1 Hz), row 58 = 1 bar, row 0 = 32 bars.

### 13.2 Clock Pull

The rate law stays: rate = synced rate × 2^(lfm'·(1.5·ringPrev + inv) + jitter). The existing modulation still bends the rate. A clock pull brings the phase back:

- **Clock phase:** φ_c = frac(E × invTicks[r]), where E is `seq_getElapsedTicks()` extrapolated between ticks from the tempo. Computed in double precision (the F765's FPU), exact over a day.
- **Each block:** e = φ_c − φ wrapped into (−0.5, +0.5]; φ += step + κ·e.
- **Pull strength:** κ = κ₀·(1 − 0.9·lfm'), κ₀ ≈ 0.01/block (≈70 ms).
  - `slf` 0 and `chs` 0: locked to the clock.
  - Rising `slf`: the rate wanders, the phase leaves the clock, the weaker pull brings it back.
  - `slf` 127: κ₀/10, still above 0, so it always returns eventually.
- **Transport stopped:** κ = 0, free-running at the synced rate.
- **Sequencer reset:** a phase error like any other; the phase glides back, never jumps.

### 13.3 Display

Tagged `DTYPE_0B127_KAT_RATE`: the 21 stop rows show their name (/64, 32t, /32, ..., 2br, 4br, 8br, 16b, 32b); other rows show the number. The first 16 names are CrumpBit's `crumpBit_grainStopNames`.

### 13.4 `seq_getElapsedTicks()`

New public accessor in `sequencer.c/.h`: returns `seq_elapsedPpqTicks` (one aligned 32-bit load, atomic against TIM3). Read once a block from the render; it changes no sequencer behaviour.

---

## 14. Design Decisions

| ID | Decision | Rationale |
|----|----------|-----------|
| D-R2-1 | 36 own rows + 21 platform = 57 total; 4 reserved for insert effect | Row economy — a drone synth needs fewer knobs than the Colloid |
| D-R2-2 | Q2–Q12 as recommended (G1 decay, boot silent, kick, chaos, arena, fade) | Each answer carries the rationale in the plan |
| D-R2-3 | Merge-ready for Basic/Advanced file merge; effect rows at indices 60–63 | Future effects will not be the chorus |
| K-D3 | Two FxBuffer voice units per Katran (the per-slot cap of 2) | One 50 ms ring per core; accepted that this shrinks Effect share fastest |
| K3 | Core B at half rate | Saves ≈ 170 instructions vs full dual while keeping two cores; no feature removed |
| C1 | Branch-free sync reset | -11 to -8 instructions per OSC A loop |
| C2 | Scale folding | -16 to -18 instructions per core loop |
| C3 | 2×2 output matrix | -7 instructions in output; replaces three separate stages |
| wid-bipolar | wid stored as PM63, default 63 (display 0) | The no-collapse form is the natural default; collapse is opt-in |
| r1-form | `r1 = √(1 − k²·gR²)` instead of `gL` | Prevents R-channel silence at rotation phase 0.5 during k crossover |
| A4-band | Band filter (one-pole HP → one-pole LP + resonance) replaces F1 SVF + F2 LC | Saves 17.1 instructions/sample; pays for A5–A7. Colloid's corner law |
| A4-track | Automatic tracking 0.85·(1−w)·(pitch − ref) | Narrow bands track the comb; wide bands don't move |
| A5-crossfade | Ring crossfade rk = dpt/127, not binary switch | Fixes the level cliff from lvB 0 to 1 (F-3) |
| A5-norm | KAT_OUT_NORM 1.49 (was 0.5) | Fixes the ≈18 dB output deficit (F-4) |
| A5-drive-core | Drive in core loop, not on L/R after matrix | 2.5 cheaper because core B runs at half rate |
| A6-delay-fm | FM as delay-read displacement, not exciter-oscillator PM | Does not touch kat_aBody(); sidebands build up with feedback |
| A7-dx-fb | DX-style y[n−1] feedback on Osc 2, not FM of oscillator | Progressive sideband control; scales above 2 kHz |
| A8-per-osc | Per-oscillator type/wave, not per-core src | Each oscillator is its own entity; Osc 2 gets own wavetable bind |
| A2-inv | Table stores 1/ticks, not ticks | Block phase step is a multiply, no division |
| A3-chaos4 | 4 chaos rows instead of 7 | chs is the main depth; cyc/skw/imd control the relationship |
| Part-B-defer | Part B not implemented — CPU budget exhausted | The drive costs 13.5; Part A is at 380.0 (the gate) |

---

## 15. Failed Approaches and Rejected Alternatives

- **P1 CPU estimate based on Colloid per-loop costs:** the Colloid keeps int32/float buses. The Katran's int16↔float conversions at every stage boundary add ≈ 40 % that the estimate missed.
- **L1 (F3 → one-pole tilt):** saved only 14.1 (not the estimated 30). Insufficient.
- **K1 single core:** would fit CPU easily (26–29 % under) but loses the stereo rotation — the instrument's signature.
- **K2 dual core, shared OSC A:** 2.7–5.7 % under — no margin.
- **K4 Advanced class:** fits CPU but wastes an Advanced slot on a drone.
- **Hermite interpolation heads (S100):** +35–39 per frame, over the cap.
- **30 s `hld` decay (S100):** replaced by the run/kick growth law.
- **D2 makeup = 1/drive (S100):** stopped high feedback building.
- **`r1` as `gL` in the no-collapse law:** R's core-A term passes through zero at k=0.
- **Exponential slew-in for paraphonic release:** the DSP can't tell a release from a press.
- **S105 drive cost estimate (7.5/sample):** the cubic and its register pressure cost 13.5 linked, not 7.5. It is the whole Part A overrun and excludes Part B.
- **S105 KT-BAND thresholds 1 dB / −40 dB:** two one-pole corners at 20 Hz and 15.96 kHz cannot be flat to 1 dB from 30 Hz; relaxed to 2.5 dB / −20 / −25 dB.
- **S105 exciter FM (A6 alternative):** Osc 2 → Osc 1 phase step. Touches all 8 kat_aBody wrappers; a negative increment trips the wrap-based row swap. Delay-read FM chosen instead.
- **S105 delay posq += 65536 (R-2):** the step-4 rewrite removed the per-sample ramp, creating a 1.38 kHz staircase. Fixed with stepq = 65536 − sq.
- **S105 warp reads inv instead of invCv (R-1):** after A2 renamed `inv` to 1/ticks, the shape warp read the wrong variable. Fixed.
- **S105 slow normalise (A5.4):** would undo run's decay tails, kick's swell and CE1's dips — the voice's dynamics are mostly slow gain changes.
