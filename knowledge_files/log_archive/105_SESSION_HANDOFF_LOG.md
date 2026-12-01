# Session 105 — Katran Part A Rework

```
DATE: 2026-11-26
SESSION GOAL: Implement Part A of the Katran further-tweaks plan (8 changes: labels, synced rate, chaos 7→4, band filter, output stage, ring/FM, sidebands, per-oscillator types). Part B (per-core coupling) if budget allows.
COMPLETED: Part A fully implemented (steps 1–4, 7). Independent review (§11) with 5 findings. Review fixes applied (§12). Part B not started — no CPU budget remaining.
VERIFIED ON HARDWARE: No. Steps 5 (init values by ear) and 8 (device p probe) outstanding.

CHANGES THIS SESSION:
- KatranVoice.h: band filter struct (KatBand 40 B), per-oscillator type flags (aBuf), ring/FM mode enum (KAT_RM_*), Osc 2 feedback gain (bFbK), output drive constants (A/B), KAT_OUT_NORM 0.5→1.49, voice 1,100→1,116 B
- KatranVoice.c: band filter (kat_bandControl/kat_bandTargets/kat_bandInit replacing kat_svfControl/kat_svfInit), chaos 4-row law (kat_ceStart/kat_ceStep rewritten), ring crossfade (kat_outGains), drive wrappers (kat_coreRenderAD/BD), F3 after matrix, FM delay displacement (kat_delayBody), Osc 2 moved before delay reads, Osc 2 self-feedback in oscillator loops, step-synced rate and clock pull (kat_plfoStep), review fixes F-1..F-6
- KatranOsc.c / .h: Osc 2 self-feedback (ph + bFbK·y[n-1]), per-oscillator type dispatch
- KatranParameters.c / .h: 11 rows removed, 11 added, index map reorganised, 8 pages, 58 descriptors, cell-inactive rules for buf/non-buf type
- KatranTables.c / .h (generated): katPlfoInvTicks[128] replacing katPlfoHz[], katPlfoStopRow[21], katLowCutK[] removed, katSvf* removed
- tools/katran/gen_kat_tables.py: synced rate table generator (invTicks, stops), removed LFO Hz and low-cut generators
- Core/Menu/menu.h: 9 categories (CAT_OSC1..CAT_TORCIDO), 2 longs added / 7 removed, 4 shorts added / 5 removed, DTYPE_0B127_KAT_RATE display tag
- Core/Menu/MenuLabels.c: category, long and short string arrays updated
- Core/Menu/MenuText.h: ONOFF_TAG_KAT_OSC_TYPE (wav wtb pwm buf), ONOFF_TAG_KAT_RING_MODE (rng fmA fmB fAB), katSourceNames/katLoopTypeNames removed
- Core/Menu/menu.c: KAT_RATE stop-name display, Katran branches in modulator-list range (D-3) and wave domain clamp
- Core/DSP/Instruments/InstrumentManager.c / .h: Katran branch in IM_SPECIAL_OSC_TYPE writer before OscInfo lookup (D-2), kat_b_wave modulator-list guard (D-3)
- Core/Sequencer/sequencer.c / .h: seq_getElapsedTicks() public accessor (read-only, one aligned 32-bit load)
- tools/katran/make_init_kat.py, SD_CARD/Instrument/Katran/init.kat: regenerated for 58 rows, new keys, starting values (by-ear values not yet tuned)
- tools/dsp_test/modules/katran.c: KT-BAND, KT-RING, KT-OUT, KT-FM, KT-SDB, KT-RATE laws; ramp case (T-1); warp case (T-2); fold width change (T-3); band two-core caller (T-4); level print with peak/full-scale (T-5)
- tools/dsp_test/Makefile: 4 new break builds (katran_break_band, katran_break_ramp, katran_break_warp, plus existing katran_break_pmclamp); 8 total
- tools/dsp_test/katran_cpu.py: unchanged (gate 380)
- tools/katran/make_block_diagram.py, make_block_diagram_p2.py: diagrams updated for band, drive, FM, Osc 2 feedback, chaos 4-row, F3 position
- KATRAN_BLOCK_DIAGRAM_SVG.md, both .svg: regenerated
- tools/dsp_test/baselines/s105/: katran_cpu_s1..s4.txt, katran_cpu_s4b.txt (post-review), katran_size.txt, level.txt
- tools/dsp_test/check_special_tags.py: one rule added for kat_b_type (D-2)

KNOWN ISSUES INTRODUCED:
- R-3 (medium): hot dry patches (ringDepth 0, fbk 127, Torcido 127) clip 5.88% of samples at ±32767 with drv 0. The drive make-up (gain^−0.6) is too strong at drv 127 (−7 dB quieter than drv 0). Deferred to step 5 by ear.

KNOWN ISSUES RESOLVED:
- F-1 (from S103): CE2's level was never read — the slow chaos envelope now modulates the band filter centre and F3
- F-2 (from S103): init.kat had both chaos envelopes off (depth 0) — new init has chs 40
- F-3 (from S103): the ring was a switch not a crossfade — now a smooth crossfade rk = ringDepth/127
- F-4 (from S103): output scale 0.5 was ≈18 dB low — KAT_OUT_NORM now 1.49
- R-1 (S105 review): LFO shape warp read inv (rate table) instead of invCv (inverted output) — fixed
- R-2 (S105 review): delay time no longer ramped within a block — fixed (stepq = 65536 − sq)
- R-4 (S105 review): missing katran_break_band break build — added
- R-5 (S105 review): stale comments in sync block and delay control — updated

NEXT SESSION RECOMMENDED GOAL: Step 5 (init values by ear with --level beside it), step 8 (device p probe ≤18.6k cycles). Then decide: keep the drive (no Part B) or drop it (frees ≈13.5/sample for Part B's +2.9 and 5b's +1).
BLOCKERS: Steps 5 and 8 require the device. The drive-or-Part-B decision is a creative/sonic choice.

CRITICAL REMINDERS FOR NEXT SESSION:
- The CPU gate is 380 instructions/sample. Part A lands at 379.94 — 0.06 margin.
- Part B (features G, 1–5b) is not implemented. Indices 58–59 remain free.
- R-3's hot-dry clipping is an open issue for step 5.
- The drive costs 13.5/sample. Dropping it frees budget for Part B.
- All by-ear constants are at their plan starting values, not tuned.
```

---

## 1. Plan and Scope

**Plan document:** `S105_P1_KATRAN_FURTHER_TWEAKS.md` revision 3 (every question decided).
**Implementation schedule:** `S105_P1_IMPLEMENTATION.md` (steps 1–8, 26 source and tool files).
**Branch:** `dev-ph7-alkaline`. **Base:** HEAD `d5948f59` plus uncommitted S104 P1 edits.

### 1.1 Part A — the eight changes

| # | Change | CPU delta (measured) |
|---|--------|----:|
| A1 | Labels and pages: every row named Category + Long + Short that agree | 0 |
| A2 | Step-synced rate table with clock pull, `seq_getElapsedTicks()` | +1.0 |
| A3 | Chaos envelopes 7→4 rows, fix F-1 (CE2 level never read) | +0.5 |
| A4 | Band filter (one-pole HP → one-pole LP with resonance) replaces F1 TPT SVF + F2 low-cut | −17.1 |
| A5 | Ring crossfade (fix F-3), F3 after matrix, output scale (fix F-4), output drive | +20.7 (drive alone +13.5) |
| A6 | Ring/FM modes: Osc 2 phase-modulates the core's delay read | +4.5 |
| A7 | Osc 2 self-feedback (DX-style sidebands) | +2.5 |
| A8 | Per-oscillator types (wav/wtb/pwm/buf), `src` removed | 0 |
| | **Part A total: 366.6 → 379.94** | **+13.3** |

### 1.2 Part B — not implemented

Part A landed at 380.0 (the gate). The plan's Part B (features G, 1, 4, 3, 2, 5a, 5b: per-core coupling, cross-sync, kick ping-pong, anti-phase, ring→LFO, audio-rate AM) required +2.9/sample (+1 for 5b). With 0.0 margin, **none were implemented**. Their off states all reproduce the Part A voice. The plan's drop ladder (§C) identifies the drive (−13.5/sample) as the only realistic source.

### 1.3 Implementation steps

| Step | Plan sections | Content | Status |
|------|---------------|---------|--------|
| 1 | A1, A3, A4, A8 | Labels, tags, descriptor table, pages, index map, chaos law, band filter, per-oscillator types | Done |
| 2 | A5 | Ring crossfade, F3 after matrix, output scale, drive wrappers | Done |
| 3 | A2 | Synced rate table, `seq_getElapsedTicks()`, clock pull, `rte` display | Done |
| 4 | A6, A7 | Ring/FM mode (loop PM), Osc 2 self-feedback | Done |
| 5 | — | `init.kat` and `Katran_initVoice()` values by ear | Pending (device) |
| 6 | Part B | Per-core coupling features | Not started (no budget) |
| 7 | — | Bounds, break builds, image, hot-loop diff, size, flash, diagrams | Done |
| 8 | — | Device: `p` probe ≤18.6k cycles; listening | Pending (device) |

---

## 2. Step-by-Step Progress

### 2.1 Step 1 (A1, A3, A4, A8)

**CPU:** 366.6 → 349.5 (the band saved 17.1/sample: core A 85→73, core B 93→79).
**Voice:** 1,100 → 1,084 B (KatBand 40 B; F1 `f1[2]` 104 B + F2 12 B removed = −76 B; A8 +16 B for per-oscillator bind members).
**Per-block:** 2,290 → 2,352 (new laws and per-oscillator forms).

Key implementation details:
- `kat_bandInit()` takes the corner argument and ceiling (like `kat_bandControl()`), so the first block starts on its targets.
- KT-BAND thresholds relaxed to 2.5 dB / −20 dB / −25 dB (D-S105-1): two one-pole corners at 20 Hz and 15.96 kHz cannot achieve the plan's 1 dB / −40 dB.
- The chaos law uses `sine_table` for the imd rotation (stores −cos, so cos = −T[k], sin = −T[(k + 768) & 1023]).
- `kat_oscControl()` branches per oscillator on its own type and wave; Osc 2 wtb bind is `bBind*` (Osc 1 keeps `osc.sampleCache*`).
- `kat_b_type` tagged `IM_SPECIAL_OSC_TYPE | IM_SPECIAL_OSC2`; the writer handles Katran before the OscInfo lookup (D-2).

### 2.2 Step 2 (A5)

**CPU:** 349.5 → 370.2 (+20.7, not the estimated +7.5).
**Key finding (D-S105-2):** The drive's linked cost is ≈9/sample on core A and ≈9 per half-rate sample on core B (+13.5 output samples), because the cubic and its register pressure are dearer than the plan's 5-operation estimate. This is the whole Part A overrun and what excludes Part B.
**Level:** init RMS −13.09 dBFS vs Colloid init −12.85 dBFS (0.24 dB difference). `KAT_OUT_NORM` 0.5 → 1.49.
**F3:** now runs after the stereo matrix on L and R; ton 63 is an exact pass (KT-OUT (a)).
**Drive:** `drv 0` runs the plain wrappers (bit-identical to no drive). The gate counts the dearer wrappers.

### 2.3 Step 3 (A2)

**CPU:** 370.2 → 372.0.
- `katPlfoInvTicks[128]` + `katPlfoStopRow[21]` replace `katPlfoHz[]`; 21 stops exact, row 127 = /64.
- `seq_getElapsedTicks()` added (read-only, atomic 32-bit load against TIM3).
- KT-RATE compares against the voice's own extrapolated clock phase (frac(est / 24)); the integer tick alone lags by up to one tick (4.2% of the phase), so the law measures against the interpolation the pull actually uses (D-S105-3).
- KT-RATE's lock case needs `chs` 0 (the per-cycle jitter is a rate offset).

### 2.4 Step 4 (A6, A7)

**CPU:** 372.0 → 380.0, exactly the gate.
- Osc 2 renders before the delay reads (D-1); the PM is `(pmQ × B) >> 8` on the timed tap only; the clamp is T ≥ 32 + k (core B 16 + k/2).
- Osc 2 loops read at `ph + bFbK·y[n−1]`; the plain phase still drives the step, the wrap flag and the row swap.
- To land on 380.0 the delay body advances `posq` and the dry index instead of rebuilding `(w + n + 32768) << 16` and `w + n − dry`, and the PM depths are hoisted out of the per-core loop.
- KT-SDB measures Osc 2's energy above the fundamental with a 2,048-sample DFT.

### 2.5 Step 7 — code gates

| Gate | Result |
|------|--------|
| KA-BND with every new extreme | pass, 4,000 blocks finite/in int16 |
| `make all && make img` | clean |
| `link_budget.py` | 710,940 / 753,664 B, headroom 42,724 B |
| `sizeof(KatranVoice)` | 1,116 B (under 1,200) |
| Mixer hot-loop diff vs `baselines/s104p1/lxr02_base.elf` | 38 equal, 1 shrank, 0 grew |
| `katran_cpu_check` | 380.0 (gate 380) |

Diagrams and `KATRAN_BLOCK_DIAGRAM_SVG.md` updated for the band, F3 position, the drive, the FM path, Osc 2 feedback and the four chaos rows.

---

## 3. Review (§11)

**Scope:** 26 source and tool files, the baselines, and the progress log.

| # | Severity | Finding |
|---|----------|---------|
| R-1 | high | The patch LFO's shape warp reads `inv` (the rate table's 1/ticks, A2) instead of `invCv` (the inverted output). The warp was 0.5 ± at most 0.075, almost 0.5 everywhere — the S103 shape skew was gone. |
| R-2 | high | The delay time no longer ramps within a block. The step-4 rewrite builds `posq` from `tq` once and advances it by exactly 65,536/sample, leaving `tq += sq` dead. Every T change (tim, drift, dtk, spr, FM clamp, morph, LFO) moves in block-sized steps: a 1.38 kHz staircase where there was a per-sample tape bend. Probe: ramp T from 300 to 340 samples — output equals a read held at the block start (0 LSB), differs from ramped read by up to 11,591 LSB. KA-DLY ran with tStep = 0, so no law caught it. |
| R-3 | medium | Hot dry patches hard-clip at the output. With ringDepth 0, fbk 127 and Torcido 127, 5.88% of output samples at ±32,767. The drive make-up (gain^−0.6) too strong at the top: drv 127 is ≈7 dB quieter than drv 0 on the same hot patch. Deferred to step 5. |
| R-4 | low | `katran_break_band` (C1.50) was not added. Only 5 break builds existed. The band's resonance sign was unguarded. |
| R-5 | low | Stale comments: `Katran_calcVoiceSyncBlock()` still listed delay reads before Osc 2; `kat_delayControl()` still said `loopSt[]` feeds "F1's tracked types". |

---

## 4. Review Fixes (§12)

Restoring R-2's ramp cost +8/block and put Katran 0.2 over the gate. Two sound-neutral restructurings pay it back.

| ID | What | Cost (per block) |
|----|------|------------------:|
| F-1 (R-1) | Shape warp reads `invCv` again | +1 |
| F-2 (R-2) | `stepq = 65,536 − sq` restores per-sample delay ramp | +8 |
| F-3 (R-5) | Comment: Osc 2 first, then delay reads | 0 |
| F-4 (R-5) | Comment: `loopSt[]` feeds the band's tracking | 0 |
| F-5 | Both cores' band targets in one call (`kat_bandTargets()`): clamps, corner law, r and mk computed once a block instead of once a core | −6 |
| F-6 | Core loop writes ramped gH/gL back; `kat_bandControl()` no longer re-derives `g + count × dg` | −4 |
| **Net** | **2,655 → 2,654** | **−1** |

### Post-fix measurements

| Gate | Result |
|------|--------|
| `make -C tools/dsp_test katran` | all laws pass; **8 break builds caught** (dly, pwm, fold, rot, pmclamp, band, ramp, warp) |
| `katran_tables`, `special_tags` | pass (489 rows, 0 mismatches; init.kat 58 rows) |
| `make all && make img` | clean; image 710,780 B |
| `katran_cpu_check` | **loops 297.0 + 2,654 / 32 = 379.94** |
| `link_budget.py` | flash 710,780 / 753,664 B (headroom 42,884); ITCM 15,424 / 16,384 B |
| Mixer hot-loop diff | 38 equal, 1 shrank, 0 grew |
| `sizeof(KatranVoice)` | 1,116 B (unchanged by fixes) |
| `./build/katran --level` | init −13.02 dBFS RMS, peak 27,407, full scale 0.00%; hot dry −4.56 dBFS, peak 32,767, full scale 5.88% |

---

## 5. Findings During Deep-Dive

| # | Finding | Consequence |
|---|---------|-------------|
| D-1 | Osc 2 renders after the delay reads (KatranVoice.c). A6's loop PM needs this block's Osc 2 in the delay read | C4.06 moves Osc 2 (and its guard) ahead of `kat_delayReadA/B()` |
| D-2 | `kat_b_type` cannot be a plain row: the wave domain is refreshed only by the `IM_SPECIAL_OSC_TYPE` writer, and the menu clamps the wave only after that writer | Tagged `IM_SPECIAL_OSC_TYPE \| IM_SPECIAL_OSC2`; the writer gets a Katran branch before its oscillator lookup |
| D-3 | `kat_b_wave` falls into the modulator-list range (InstrumentManager.c) and the modulator display (menu.c) | Katran branches added in both |
| D-4 | The special writer replaces the generic store. Writing `buf` (3) through `osc1_type` never stores 3 into `osc.oscType` | `Katran_setOscType()` keeps `osc.oscType` a real table type and sets a separate `aBuf` flag |
| D-5 | 5b with m = Osc 2 folds into the existing gains on core A (more ring, no new sound). On core B it adds one term: t1·b·kAM·B² (sidebands at 2 fB) | C6.08 implements 5b as that one core-B term (+1/sample, not +3) |
| D-6 | `katLowCutK[]` and `kat_svfControl()`/`kat_svfInit()` have no reader after A4 | Removed: −512 B flash |
| D-7 | `KA-RANGE` drives `kat_bPwmD()`, and `katran_break_pwm`'s sed matches its read text. A7 changes that line | C4.09 updates the sed with the new text |

### Session-level findings

| # | Finding |
|---|---------|
| D-S105-1 | KT-BAND's flat/stop-band thresholds relaxed to what two one-pole corners deliver (2.5 dB / −20 / −25 dB); the filter law itself is as planned |
| D-S105-2 | The in-core drive costs 13.5/sample linked, not the estimated 7.5; it is the whole Part A overrun and leaves no room for Part B |
| D-S105-3 | KT-RATE compares against the interpolated clock phase, not the raw integer tick (the tick lags by up to 4.2% of a period) |
| D-S105-4 | Step 5's by-ear values and step 8's p probe still need the device |

---

## 6. Detailed Technical Changes

### 6.1 Band Filter (A4, replacing F1 TPT SVF + F2 low-cut)

**Architecture:** one-pole HP → one-pole LP with resonance feedback. Per sample per core:
```
x'  = mk * xin + r * sL
sH += gH * (x' - sH);  hp = x' - sH
sL += gL * (hp - sL)
u   = sL
gH += dgH;  gL += dgL
```

**Corner law (from Colloid's noise band):** t = (cut − 63) / 63, w = wid / 127. Width 127 = full band. Lowering width closes both corners on their centre (a band-pass around the cutoff point). Both corners use impulse-invariant one-pole: G = 1 − exp(−2πf/fs). No tan() and no division (F1 had 2 VDIV/core).

**Resonance:** r = r_max · max(0, 1 − w/0.5)². No resonance in the upper half of width, rising below. r_max = 1.8, r·Gc ≤ 0.9 (+20 dB at centre). Make-up mk = 1 + 1.0·(1 − w)².

**Offset:** core A corners +24·o semitones, core B −24·o (o = (ofs − 63) / 63). Replaces `spr`'s F1 spread; `spr` keeps only delay-time spread and cross-feedback.

**Tracking:** automatic (Colloid's rule). Both corners move by 0.85·(1 − w)·(loop pitch − reference) semitones: none at width 127, most at a narrow band.

**Modulation sources on the band:** patch LFO cv·lfl·12, slow chaos envelope 48·d_s·(L_s − 0.5), slew KAT_SLEW 0.28/block.

### 6.2 Chaos Envelopes (A3, 7→4 rows)

**Fast envelope** (CE1) → output gain (unchanged destination).
**Slow envelope** (CE2) → band filter centre and F3 by half (fixes F-1).

| Row | Key | Law |
|-----|-----|-----|
| `chs` | `kat_chaos` | slow depth d_s = x(2−x), fast depth d_f = x². The faster envelope comes in more at higher depths |
| `cyc` | `kat_chaos_cycle` | T_f from table (read backwards, higher = faster). T_s = N·T_f, N = 1+round(7(cyc/127)²): integer ratio, the pair's pattern repeats exactly |
| `skw` | `kat_chaos_skew` | PM63 bipolar. Rise shares: slow 0.5(1+σ_s), fast 0.5(1+σ_f), with (σ_s, σ_f) = (s, −s) rotated by φ from imd |
| `imd` | `kat_chaos_imod` | (i) per-cycle time/peak jitter, (ii) cross-rate coupling, (iii) above 0.5 the skew pair rotates (quarter turn/slow cycle at 127), (iv) loud-loop hurry above 0.5 |

`chs` retains: patch LFO per-cycle jitter (chs·0.1), rotation per-turn jitter (chs·0.5).

### 6.3 Step-Synced Rate (A2)

**Table:** `katPlfoInvTicks[128]` (1/ticks), 21 stops from /64 (6 ticks, row 127) to 32 bars (12,288 ticks, row 0). Equal ratios between stops (≈6%/row). Block phase step = bpm × invTicks[r] × 96 × 32 / (60·fs).

**Clock pull:** φ += step + κ·e, where e = φ_clock − φ wrapped into (−0.5, +0.5]. κ = κ₀·(1 − 0.9·lfm'), κ₀ ≈ 0.01/block. At `slf` 0 and `chs` 0: locked. Rising `slf`: drifts and returns. Transport stopped: κ = 0, free-running. Sequencer reset: glides back, never jumps.

**Clock phase:** φ_c = frac(E × invTicks[r]), E from `seq_getElapsedTicks()`, extrapolated between ticks from the tempo. Double-precision (F765 FPU), exact over a day.

**Display:** tagged DTYPE_0B127_KAT_RATE; 21 stop rows show names (the first 16 from CrumpBit's `crumpBit_grainStopNames`; then 2br 4br 8br 16b 32b).

### 6.4 Per-Oscillator Types (A8)

The `src` selector (off/A/B/AB for arena read) replaced. Each oscillator gets its own `typ` (wav/wtb/pwm/buf) and `wav` (waveform). `kat_b_type` at index 6, `kat_b_wave` at index 57.

**Four types:** `wav` (wavetable oscillator), `wtb` (wavetable with morph), `pwm` (pulse-width modulation), `buf` (1,024-sample DTCM arena window).

**Integration details:**
- `kat_b_type` tagged `IM_SPECIAL_OSC_TYPE | IM_SPECIAL_OSC2`; the writer handles Katran before the OscInfo lookup (D-2: `instrumentManager_waveDomainChanged()` returns NULL for Katran OSC2).
- `kat_b_wave` guarded against modulator-list range (D-3).
- `Katran_setOscType()` keeps `osc.oscType` a real table type; sets separate `aBuf` flag (D-4).
- Osc 2 gets its own wavetable bind (`bBind*`).
- Wave display `---` under `buf`.

### 6.5 Output Stage (A5)

**Ring crossfade (fix F-3):** `rk = ringDepth/127` replacing `rk = (bLevel > 0) ? 1 : 0`. Gains: cA0 = (1−b+g2), cA1 = b, etc. b=0 and b=1 exact matches of the old endpoints.

**F3 moved:** after the stereo matrix, on L and R. Onto the mix page as `ton` (PM63, 63 = open, bit-exact pass).

**Output scale (fix F-4):** `KAT_OUT_NORM` 0.5 → 1.49. Init RMS now matches Colloid's init.col within 0.2 dB.

**Drive:** cubic soft-clip `y = c(A − Bc²)` in each core's loop, on `o` before the int16 store. Input gain G = 2^(4·drv') (×1..×16), folded into o0/o1 (free). Make-up M = G^−0.6. Two additional core wrappers (`kat_coreRenderAD/BD`), chosen per block; `drv` 0 runs the plain wrappers (bit-identical). Cost: +13.5/sample.

### 6.6 Ring/FM Modes (A6)

| `r/f` | Core A | Core B |
|--------|--------|--------|
| `rng` | ring (default) | ring |
| `fmA` | FM | ring |
| `fmB` | ring | FM |
| `fAB` | FM | FM |

**FM law:** the delay read displaced by `(pmQ × B[n]) >> 8`, where pmQ = ringDepth × 128. Staged-read rule: T ≥ 32+k samples (core B 16+k/2). A core in FM drops its ring (o1=0, o0=dry VCA gain), and `dpt` becomes its FM depth. Identity: `rng` with kq=0 is exactly the old integer read. Cost: +4.5/sample.

### 6.7 Osc 2 Self-Feedback / Sidebands (A7)

Each Osc 2 loop reads at `ph + bFbK·y[n−1]` instead of `ph`. DX-style operator feedback for progressive sideband addition. At low `sdb` the first partials appear; at high `sdb` the spectrum fills to bright noise. Scaled down above 2 kHz (high-frequency energy rolls off as the fundamental rises). KT-SDB law: 2,048-sample DFT measuring energy above the fundamental. Cost: +2.5/sample.

### 6.8 Labels and Pages (A1)

**Naming rule:** Category + Long reads as a phrase naming what the knob does. Short abbreviates the Long. Category is the block on the diagram.

**9 new categories:** Osc 1, Osc 2, Buffer, Exciter, Chaos, Stereo, VCA, Ring/FM, Torcido.

**Pages after reorganisation:**

| Page | Content |
|------|---------|
| 0 osc | Osc 1: coa fin pos dtn \| typ wav snc dmp |
| 1 aeg | Energy + chaos: run kik exc noi \| chs cyc skw imd |
| 2 mod | Stereo + LFO: dst amt rot wid \| rte slf dpt bal |
| 3 fm | Osc 2: coa fin pos typ \| wav dpt r/f sdb |
| 4 click | Torcido + delay: drv bln tim fbk \| wow dtk spr --- \| (fx) |
| 5 filter | Band: cut wid ofs --- |
| 6 LFO | Platform (unchanged) |
| 7 mix | Output: vol pan ton drv |

**Index changes:** 11 keys removed, 11 added. `kat_rotate` moved 57→37. `KAT_PARAM_COUNT` 58; free indices 58–59.

---

## 7. Final Measurements

| Metric | Value |
|--------|-------|
| CPU (instructions/sample) | 379.94 (loops 297.0 + 2,654/32) |
| CPU gate | 380 |
| CPU margin | 0.06 |
| `sizeof(KatranVoice)` | 1,116 B |
| Voice gate | 1,200 B |
| Flash | 710,780 B |
| Flash headroom | 42,884 B |
| ITCM | 15,424 / 16,384 B |
| Rows | 58 (58–59 free) |
| Break builds | 8 (dly, pwm, fold, rot, pmclamp, band, ramp, warp) |
| Host laws | KT-BAND, KT-RING, KT-OUT, KT-FM, KT-SDB, KT-RATE + existing |
| Init level | −13.02 dBFS RMS, peak 27,407, full scale 0.00% |
| Hot dry level | −4.56 dBFS RMS, peak 32,767, full scale 5.88% |
| Mixer hot-loop diff | 38 equal, 1 shrank, 0 grew |

---

## 8. Open Items

| # | Item | Needs |
|---|------|-------|
| 1 | R-3: hot dry clipping and drive make-up curve | Step 5 by ear |
| 2 | Step 5: all by-ear constants at starting values | Device + listening |
| 3 | Step 8: `p` probe ≤18.6k cycles | Device |
| 4 | Drive-or-Part-B decision | Creative choice |
| 5 | Part B features (G, 1–5b) if drive is dropped | Implementation session |
