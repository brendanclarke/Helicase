# Katran — Firmware Module Reference

> Dual feedback core drone/noise synth. 10th instrument type (9th enum), Basic class.
> Token `kat`, extension `.kat`, folder `/Instrument/Katran/`.
> Introduced in Session 103. Reworked in Session 105 (Part A).
> Build: `-Ofast -fno-lto` (outside LTO unit).

---

## 1. Files

| File | Purpose |
|------|---------|
| `Core/DSP/Instruments/Katran/KatranVoice.h` | Voice struct (`KatranVoice`, 1,116 B), constants, `KatBand`/`KatCe` types, entry-point declarations, rotation state, output matrix, drive constants, FM/sideband state |
| `Core/DSP/Instruments/Katran/KatranVoice.c` | Init, trigger, async, sync, quiet, fade, setOscType; Q16 delay read with per-sample ramp and FM displacement; dual full/half-rate core loops A/B; drive wrappers (plain and cubic); scale-folded core body; 2×2 stereo rotation matrix; bipolar wid with no-collapse law; band filter control and targets; chaos envelope 4-row law; step-synced rate with clock pull |
| `Core/DSP/Instruments/Katran/KatranOsc.h` | 8 oscillator loop declarations (4 forms × 2 rates: *CoreA/*CoreB for plain/pwmD/warp/arena) |
| `Core/DSP/Instruments/Katran/KatranOsc.c` | `always_inline` `kat_aBody()` serving 8 wrappers; branch-free sync reset; `kat_osat16()` saturating store; PWM D halving; arena conditioning (DC, damp, guard); Osc 2 self-feedback (`ph + bFbK·y[n−1]`); per-oscillator type dispatch |
| `Core/DSP/Instruments/Katran/KatranTables.h` | Table declarations (7 tables) |
| `Core/DSP/Instruments/Katran/KatranTables.c` | Generated float[128] tables (run decay, kick, CE times, delay time, tracking, synced rate invTicks, rotation) |
| `Core/DSP/Instruments/Katran/KatranParameters.h` | Registry exports: 58 descriptors (37 own + 21 platform), 8 pages, descriptor indices, macros |
| `Core/DSP/Instruments/Katran/KatranParameters.c` | Parameter table (58 rows in page order), menu layout, labels, cell-inactive rules for buf/non-buf type |
| `tools/katran/gen_kat_tables.py` | Table generator (invTicks, stops, run, kick, CE, delay, tracking, rotation) |
| `tools/katran/make_init_kat.py` | Init-file generator and checker (matches `Katran_initVoice()`) |
| `SD_CARD/Instrument/Katran/init.kat` | Default instrument preset (58 rows) |
| `tools/dsp_test/modules/katran.c` | Host laws (KA-BOOT..KT-RATE), break builds (dly, pwm, fold, rot, pmclamp, band, ramp, warp) |
| `tools/dsp_test/katran_cpu.py` | Linked instruction counter (G-CPU1) |
| `tools/katran/make_block_diagram.py` | Block diagram SVG generator |
| `tools/katran/make_block_diagram_p2.py` | Detailed block diagram SVG generator |

---

## 2. Registry

```c
[INSTRUMENT_TYPE_KAT] =
{ INSTRUMENT_TYPE_KAT, "kat", "Katran", ".kat", "Katran",
  INSTRUMENT_FLAG_BASIC,
  katran_param_descriptors, 58,
  katran_menu_pages, 8,
  0 /* no switch row */ }
```

- **Type value:** 9 (appended after `INSTRUMENT_TYPE_ALX`; `UNKNOWN` moves to 10)
- **Class:** Basic — any slot, any number per Scene, held to Basic share (19,620 cycles)
- **Switch row:** none (no layer mask like Tetrakt's `lon`)
- **Storage:** `STORAGE_INSTRUMENT_KAT`, token `"kat"`, extension `".kat"`, directory `/Instrument/Katran/`
- **`.hcnames` acceptance:** a header written before the Katran was added is a leading part of the new list

---

## 3. Voice Struct

```c
typedef struct {
    // --- Core state (×2: core A at index 0, core B at index 1) ---
    KatBand    band[2];          // band filter states (HP/LP one-poles, resonance)
    float      dcY[2];           // arena DC block state
    int16_t   *ring[2];          // FxBuffer voice unit ring pointers (2,048 × int16 each)
    uint32_t   ringW[2];         // ring write positions
    float      blkD[2][32];      // cross-feedback block buffers
    float      delayFrac[2];     // Q16 delay fractional state
    float      tNow[2];          // current delay time (full-rate and half-rate samples)
    float      fA[2];            // OSC A frequency per core
    float      incA[2];          // OSC A phase increment per core
    uint32_t   phA[2];           // OSC A phase accumulators
    uint32_t   prevSync[2];      // sync edge detector state

    // --- Per-oscillator type (A8) ---
    uint8_t    aType[2];         // KAT_TYPE_WAV/WTB/PWM/BUF per oscillator
    uint8_t    aBuf[2];          // buf flag (Katran_setOscType keeps oscType a table type)
    void      *bBind[...];       // Osc 2's own wavetable bind (Osc 1 uses osc.sampleCache*)

    // --- Ring/FM (A6) ---
    int32_t    kq[2];            // FM depth per core (0 in ring mode)
    uint8_t    ringMode;         // KAT_RM_RNG/FMA/FMB/FAB

    // --- Osc 2 self-feedback (A7) ---
    float      bFbK;             // Osc 2 feedback gain (scaled above 2 kHz)
    int16_t    bPrevOut;         // Osc 2 y[n-1] for feedback

    // --- Drive (A5) ---
    float      driveA, driveB;   // cubic soft-clip constants (carry G, make-up, int16 scale)
    float      drvStep[2];       // per-sample drive ramp steps

    // --- Run/kick ---
    float      gr;               // loop gain (0 = silent, 1 = sustaining)
    float      grStep;           // per-sample gr ramp step
    float      kickGain;         // kick burst level
    float      kickDecay;        // kick burst decay multiplier

    // --- Chaos envelopes (A3: 4 rows) ---
    KatCe      ce[2];            // CE fast (output gain), CE slow (band centre + F3)
    float      ceSkewPh;         // imd rotation phase for the skew pair

    // --- Step-synced rate (A2) ---
    float      plfoPh;           // patch LFO phase [0,1)
    double     clockPhase;       // sequencer clock phase (double precision for day-long accuracy)
    uint32_t   lastE;            // last seq_getElapsedTicks() reading
    uint32_t   blocksSinceE;     // blocks since the tick changed (for extrapolation)

    // --- Stereo rotation ---
    float      rotPhase;         // free-running rotation phase [0,1)
    float      rotRate;          // current rotation rate (Hz / fs)
    float      rotChaos;         // chaos amount for rate jitter

    // --- Output matrix (2×2, 4 ramped gains) ---
    float      mP, mQ;          // current L row: L = P·a + Q·b
    float      mRp, mRq;        // current R row: R = Rp·a + Rq·b
    float      mPstep, mQstep;
    float      mRpStep, mRqStep;

    // --- Parameters (TYPE_UINT8 rows) ---
    uint8_t    run, kick, damp, spread_a, rotate;
    uint8_t    drive, blend, timbre, feedback;
    uint8_t    wow, detune;
    uint8_t    fltCut, fltWidth, fltOffset;   // band filter (A4)
    uint8_t    outCut;                        // F3 tone (A5: after matrix)
    uint8_t    outDrive;                      // output drive (A5)
    uint8_t    chaos, chaosCycle, chaosSkew, chaosImod;  // 4 chaos rows (A3)
    uint8_t    plfoRate, lfoMod, lfoDpt, balance;
    uint8_t    vol_byte, pan, spread, width;
    uint8_t    levelA, noise, sync_amt;
    uint8_t    ringDepth, ringMode_byte, ringSideband;  // A5/A6/A7

    // --- Platform ---
    Lfo        lfo;
    int16_t    right[32];        // right channel output (read by mixer)
} KatranVoice;
```

**Types:**
- `KatBand`: band filter state per core (HP/LP one-pole states `sH`/`sL`, resonance state, cached coefficients `gH`/`gL`/`dgH`/`dgL`, make-up `mk`, resonance `r`). 40 B.
- `KatCe`: chaos envelope state (phase, rate, depth, skew, output value)

**Size:** `sizeof(KatranVoice)` = 1,116 B, within the 1,200 B gate (`_Static_assert`). Slot reserve 1,264 B (148 B spare).

---

## 4. Signal Path (Sync Block)

`Katran_calcVoiceSyncBlock(voice, buf, size)` — `noinline`, called from `instrumentManager_calcSlotSyncBlock()`.

### 4.1 Per Core

The processing order for each core (S105 order: Osc 2 first, then delay reads):

1. **Osc 2 render:** all four loops (plain/pwmD/warp/arena), with self-feedback `ph + bFbK·y[n−1]` (A7). One oscillator, both cores read it.
2. **Delay read:** `kat_delayReadA()` (32 samples) or `kat_delayReadB()` (16 half-rate samples). Q16 fixed-point interpolation with per-sample ramp (`posq += stepq`, where `stepq = 65536 − sq`). In FM mode (A6): timed tap displaced by `(pmQ × B[n]) >> 8`. Staged-read rule: T ≥ 32 + k (core B: 16 + k/2).
3. **OSC A:** one of 8 wrappers selected at async time. Branch-free sync reset from delay output. Per-oscillator type dispatch (wav/wtb/pwm/buf via A8).
4. **TORCIDO:** cubic (ch0) + tube fold (ch1). OSC B rings channel 1.
5. **Band filter (A4):** one-pole HP → one-pole LP with resonance feedback. Replaces F1 TPT SVF + F2 low-cut.
6. **Ring write:** `kat_osat16()` saturated int16 store into the ring buffer.
7. **Drive (A5, optional):** cubic soft-clip `y = c(A − Bc²)` in the core loop. `drv 0` runs the plain (bit-identical) wrappers.
8. **Scale-folded output:** `t1 × (c0 + c1 × B)` where `c0`/`c1` carry all gains. In ring mode, `c1` carries the ring crossfade `rk = ringDepth/127` (A5, fix F-3). In FM mode, `c1 = 0` and `c0` is the dry VCA gain.

Core A writes `buf[]` (left channel accumulator). Core B writes to an intermediate buffer, then the output matrix combines them.

### 4.2 Output Stage

```
Core loops → stereo matrix (rotation, width, CE1, normalisation ×1.49, int16) → F3 (tone) → mixer
```

`kat_outRender()`: the 2×2 rotation matrix.

```
L[n] = P·a[n] + Q·b[n]
R[n] = Rp·a[n] + Rq·b[n]
```

P, Q, Rp, Rq are ramped per sample across the 32-sample block. The four gains carry rotation, width, CE1 output gain, normalisation (`KAT_OUT_NORM` 1.49) and int16 scale.

**F3 (tone):** one-pole LP/HP tilt on L and R, **after** the stereo matrix (moved from before it in S105 A5). PM63: 63 = open (bit-exact pass). On the mix page as `ton`.

Core B's half-rate output is interpolated to full rate before the matrix: `right[2k] = (hPrev + o)/2`, `right[2k+1] = o`.

---

## 5. Control Path (Async)

`Katran_calcVoiceAsync(voice)` — `noinline`, called from `instrumentManager_calcSlotAsync()`.

1. **Run/kick control:** `kat_runControl()` — decay or sustain the loop gain; apply kick burst and swell; B4 ceiling
2. **Chaos envelopes (A3):** advance CE fast and CE slow with the 4-row law: `chs` depths, `cyc` both rates with integer N ratio, `skw` bipolar opposite on the other envelope, `imd` per-cycle drift and cross-rate coupling and skew rotation
3. **Delay time:** `kat_delayControl()` — `tim` → `katDelayK[]`; core B = core A / 2; `loopSt[]` feeds the band's tracking
4. **OSC A pitch:** from trigger note ± `coa` offset; cap at 0.45 fs (A) or 0.45 fs/2 (B)
5. **Per-oscillator type control:** `kat_oscControl()` branches per oscillator on its own type and wave; Osc 2 wtb uses `bBind*`
6. **Band filter targets (A4):** `kat_bandTargets()` — both cores in one call. Corner law, resonance r, make-up mk. Modulated by patch LFO, slow chaos envelope, tracking
7. **Ring/FM mode (A6):** per-core kq from `ringDepth` and `ringMode`; FM depth clamped by staged-read rule
8. **Osc 2 feedback (A7):** `bFbK` from `sdb`, scaled above 2 kHz
9. **Drive targets (A5):** input gain G = 2^(4·drv'), make-up M = G^−0.6, cubic constants A/B
10. **Output matrix targets:** `kat_stereoTargets()` → `kat_stereoControl()` — rotation gains, width, CE1, normalisation ×1.49, ramp steps
11. **Step-synced rate and clock pull (A2):** `kat_plfoStep()` — phase pulled toward clock phase κ·e; double-precision clock extrapolation; shape warp with `invCv`
12. **Platform LFO**

---

## 6. Trigger

`Katran_triggerVoice(voice, slot, velocity, note)`:

1. Set trigger note (pitch reference for both cores)
2. Apply `kik` burst: inject noise energy into both rings for ≈ 80 ms
3. If `run` > 0 and loop was decayed: re-arm the feedback gain toward 1.0
4. Platform: `lfo_retrigger()`, velocity handling
5. **No envelope restart** — the loop sustains continuously. The trigger's only job is a kick burst.

---

## 7. Quiet and Fade

- **`Katran_ampEnvelopeQuiet(voice)`:** returns true when `gr < threshold` and both rings are below the noise floor. Used by `instrumentManager_ampEnvelopeQuiet()` to decide voice stealing.
- **`Katran_requestFade(voice)`:** enters a linear fade from current output to silence over one block. The pending-apply fade hook in IM-14 catches voices that never go quiet.

The constant-CPU rule: the graph runs every block regardless of `gr` state. Only the voice-stealing logic uses the quiet test.

---

## 8. Parameters and Pages

### 8.1 Row Budget

| | Rows |
|---|---:|
| `INSTRUMENT_PARAM_COUNT` | 64 |
| Platform rows kept | 21 |
| Reserved for insert effect (indices 60–63) | 4 |
| Katran own rows | 37 |
| **Free (indices 58–59)** | **2** |
| **Total descriptors** | **58** |

### 8.2 Pages (S105 A1)

| Page | Screen 1 (cells 0–3) | Screen 2 (cells 4–7) | Screen 3 |
|------|----------------------|----------------------|----------|
| 0 **osc** (Osc 1) | `coa fin pos dtn` | `typ wav snc dmp` | — |
| 1 **aeg** (energy + chaos) | `run kik exc noi` | `chs cyc skw imd` | — |
| 2 **mod** (stereo + LFO) | `dst amt rot wid` | `rte slf dpt bal` | — |
| 3 **fm** (Osc 2) | `coa fin pos typ` | `wav dpt r/f sdb` | — |
| 4 **click** (Torcido + delay) | `drv bln tim fbk` | `wow dtk spr ---` | reserved: fx |
| 5 **filter** (band) | `cut wid ofs ---` | — | — |
| 6 **lfo** | platform (unchanged) | | |
| 7 **mix** (output) | `vol pan ton drv` | — | — |

**Page design (A1 naming rule):**
- Category + Long reads as a phrase naming what the knob does ("Ring/FM Depth", "Filter Width").
- Short abbreviates the Long (or the category for a group).
- Category is the block on the diagram: Osc 1, Osc 2, Buffer, Exciter, Chaos, Stereo, VCA, Ring/FM, Torcido, Filter, Delay, Mod Osc, Voice.
- A short name may repeat only on different pages for the same word: `drv` (Torcido Drive, Voice Drive), `wid` (Stereo Width, Filter Width), `dpt` (Mod Osc Depth, Ring/FM Depth).

### 8.3 Index Map

| Idx | Key | Cell | Category / Long / Short | Note |
|---:|-----|------|------------------------|------|
| 0 | `osc1_pitch_coarse` | osc 0 | Osc 1 / Coarse / coa | |
| 1 | `osc1_pitch_fine` | osc 1 | Osc 1 / Fine / fin | |
| 2 | `osc1_position` | osc 2 | Osc 1 / Position / pos | |
| 3 | `kat_spread_a` | osc 3 | Osc 1 / Detune / dtn | 1a against 1b |
| 5 | `osc1_type` | osc 4 | Osc 1 / Type / typ | wav wtb pwm buf (A8) |
| 4 | `osc1_wave` | osc 5 | Osc 1 / Waveform / wav | `---` under buf |
| 27 | `kat_sync` | osc 6 | Osc 1 / SyncThr / snc | |
| 7 | `kat_damp` | osc 7 | Buffer / Damping / dmp | `---` unless an osc is buf |
| 8 | `kat_run` | aeg 0 | Voice / Run / run | |
| 9 | `kat_kick` | aeg 1 | Trigger / Kick / kik | |
| 25 | `kat_level_a` | aeg 2 | Exciter / Level / exc | |
| 26 | `kat_noise` | aeg 3 | Exciter / NoiseMix / noi | |
| 16 | `kat_chaos` | aeg 4 | Chaos / Depth / chs | A3 |
| 10 | `kat_chaos_cycle` | aeg 5 | Chaos / Cycle / cyc | A3; higher = faster |
| 11 | `kat_chaos_skew` | aeg 6 | Chaos / Skew / skw | PM63; A3 |
| 12 | `kat_chaos_imod` | aeg 7 | Chaos / Intermod / imd | A3 |
| 37 | `kat_rotate` | mod 2 | Stereo / Rotation / rot | moved from index 57 |
| 42 | `kat_width` | mod 3 | Stereo / Width / wid | PM63; no-collapse law |
| 17 | `kat_plfo_rate` | mod 4 | Mod Osc / Rate / rte | step-synced (A2) |
| 18 | `kat_plfo_mod` | mod 5 | Mod Osc / SelfMod / slf | |
| 19 | `kat_plfo_level` | mod 6 | Mod Osc / Depth / dpt | |
| 20 | `kat_vca` | mod 7 | VCA / Balance / bal | |
| 21 | `kat_b_coarse` | fm 0 | Osc 2 / Coarse / coa | |
| 22 | `kat_b_fine` | fm 1 | Osc 2 / Fine / fin | |
| 23 | `kat_b_pos` | fm 2 | Osc 2 / Position / pos | |
| 6 | `kat_b_type` | fm 3 | Osc 2 / Type / typ | wav wtb pwm buf (A8) |
| 57 | `kat_b_wave` | fm 4 | Osc 2 / Waveform / wav | A8; `---` under buf |
| 24 | `kat_ring_depth` | fm 5 | Ring/FM / Depth / dpt | ring crossfade or FM depth |
| 13 | `kat_ring_mode` | fm 6 | Ring/FM / Mode / r/f | rng fmA fmB fAB (A6) |
| 14 | `kat_ring_sideband` | fm 7 | Ring/FM / Sideband / sdb | A7 |
| 28 | `kat_drive` | click 0 | Torcido / Drive / drv | loop shaper |
| 29 | `kat_wet` | click 1 | Torcido / Blend / bln | |
| 30 | `kat_time` | click 2 | Delay / Time / tim | |
| 31 | `kat_feedback` | click 3 | Delay / Feedback / fbk | |
| 32 | `kat_drift` | click 4 | Delay / WowFlutr / wow | |
| 33 | `kat_track` | click 5 | Delay / Tracking / dtk | follows Osc 2's pitch |
| 41 | `kat_spread` | click 6 | Delay / Spread / spr | times and cross-feedback only |
| 34 | `kat_flt_cut` | filter 0 | Filter / Cutoff / cut | PM63 (A4) |
| 35 | `kat_flt_width` | filter 1 | Filter / Width / wid | 0..127 (A4) |
| 36 | `kat_flt_offset` | filter 2 | Filter / Offset / ofs | PM63 (A4) |
| 39 | `instrument_vol` | mix 0 | Voice / Volume / vol | |
| 40 | `instrument_pan` | mix 1 | Voice / Panning / pan | |
| 38 | `kat_out_cut` | mix 2 | Voice / Tone / ton | PM63; F3 after matrix (A5) |
| 15 | `kat_out_drive` | mix 3 | Voice / Drive / drv | A5 |

**S105 key changes:** 11 removed (`kat_ce1_cycle`, `kat_ce1_skew`, `kat_ce1_depth`, `kat_ce2_cycle`, `kat_ce2_skew`, `kat_ce2_depth`, `kat_loop_cutoff`, `kat_loop_reso`, `kat_loop_type`, `kat_low_cut`, `kat_source`), 11 added (`kat_b_type`, `kat_chaos_cycle`, `kat_chaos_skew`, `kat_chaos_imod`, `kat_ring_mode`, `kat_ring_sideband`, `kat_out_drive`, `kat_flt_cut`, `kat_flt_width`, `kat_flt_offset`, `kat_b_wave`), `kat_b_level` renamed `kat_ring_depth`.

### 8.4 Key Row Behaviours

| Row | Key | Type | Law |
|-----|-----|------|-----|
| `run` | `kat_run` | 0B127 | 127 on; 0–126 off, decay 0.25–60 s via `katRunK[128]` |
| `kik` | `kat_kick` | 0B127 | 0–63 burst depth; 64–127 full burst + feedback swell |
| `dmp` | `kat_damp` | 0B127 | arena damping LP: open → ≈ 300 Hz; `---` unless an osc is buf |
| `dtn` | `kat_spread_a` | 0B127 | 0 none; rising: L/R detune 0–25 cents and pos spread 0–16 |
| `rot` | `kat_rotate` | 0B127 | 0 still; 1–127 = 0.01–4 Hz log; chaos-jittered at each turn |
| `bal` | `kat_vca` | PM63 | bipolar patch balance (AMP1/AMP2) |
| `spr` | `kat_spread` | PM63 | <63 cross-coupled, 63 independent, >63 spread. Delay times and cross-feedback only (A4 removed the F1 spread) |
| `wid` | `kat_width` | PM63 | 0 full spread no-collapse, + wider, − collapse → mono |
| `cut` | `kat_flt_cut` | PM63 | band filter bipolar cutoff: <63 HP→LP band sweeps up, >63 the reverse (A4) |
| `wid` | `kat_flt_width` | 0B127 | 0 wide open, 127 narrow band with resonance (A4) |
| `ofs` | `kat_flt_offset` | PM63 | shifts core A's band up and core B's down (A4) |
| `ton` | `kat_out_cut` | PM63 | <63 LP closing, 63 open, >63 HP opening. After the matrix (A5) |
| `drv` | `kat_out_drive` | 0B127 | cubic soft-clip in core loops; 0 = no drive (plain wrappers); input gain ×1..×16, make-up gain^−0.6 (A5) |
| `rte` | `kat_plfo_rate` | 0B127 | step-synced, 21 stops /64..32 bars; tagged KAT_RATE display (A2) |
| `chs` | `kat_chaos` | 0B127 | fast depth x², slow depth x(2−x); LFO jitter chs·0.1, rotation jitter chs·0.5 (A3) |
| `cyc` | `kat_chaos_cycle` | 0B127 | higher = faster; slow = N×fast, N = 1..8 by cyc (A3) |
| `skw` | `kat_chaos_skew` | PM63 | bipolar, opposite on the other envelope, rotated by imd (A3) |
| `imd` | `kat_chaos_imod` | 0B127 | per-cycle drift, cross-rate coupling, skew rotation above 0.5 (A3) |
| `dpt` | `kat_ring_depth` | 0B127 | ring crossfade rk = dpt/127 (ring mode) or FM depth (FM mode) (A5/A6) |
| `r/f` | `kat_ring_mode` | selector | rng fmA fmB fAB: ring or FM per core (A6) |
| `sdb` | `kat_ring_sideband` | 0B127 | Osc 2 self-feedback, progressive sideband addition (A7) |
| `typ` | `osc1_type` / `kat_b_type` | selector | wav wtb pwm buf per oscillator (A8) |

### 8.5 Fixed Values (Constants, Not Rows)

- `lv1`, `lv2` (TORCIDO levels): 60, 64
- `tub`: fixed ratio of `drv`
- `dmx` (dry tap mix): 64
- `lst` (LFO mirror): 0
- `a1o`, `a2o`: 53
- `KAT_OUT_NORM`: 1.49 (the output normalisation scale, applied in the stereo matrix)
- Kick decay/burst targets: ≈ 80 ms
- Clock pull κ₀ ≈ 0.01/block

---

## 9. FxBuffer Voice Units

The Katran claims **two** FxBuffer voice units (the per-slot cap of `FXBUF_VOICE_UNITS_PER_SLOT = 2`):
- One 2,048-sample int16 ring for core A
- One 2,048-sample int16 ring for core B

Claimed at type assignment (`instrumentManager_slotVoiceUnits()` returns 2 for KAT). Released at type change. `Katran_initVoice()` receives both ring pointers; NULL = that core's ring muted.

**Arena read:** `fxbuf_arenaView()` returns a read-only pointer to 1,024 int16 samples from the DTCM arena. Oscillators with type `buf` read the arena; others use the ring. The arena contents are whatever the Effect, voice units and power-up garbage left there — there is no guarantee of meaningful audio.

**Arena conditioning:** DC block (single-pole HP), damping LP (`dmp` row: open → ≈ 300 Hz), and `kat_osat16()` guard saturation (SSAT on device, two-sided compare on host). The B3 fix added the saturation to prevent int16 wrapping on DC block overshoot.

**Impact on Effect share:** each Katran consumes 2 of the 12 total voice units.

---

## 10. Build

**Makefile:**
- `KatranVoice.c`, `KatranOsc.c`, `KatranTables.c`: `-Ofast -fno-lto` (DSP recipes, `DSP_SRCS`)
- `KatranParameters.c`: standard `-O2` (in `SRCS`, like other parameter tables)
- Reason for `-fno-lto`: outside the LTO unit, the Katran cannot shift LTO's partitioning of the other engines' loops (gated by `elf_p4_check`). Its entry points are `noinline` calls from InstrumentManager.

**ITCM:** 0 B. No Katran functions placed in ITCM.

---

## 11. Cost

| Resource | Value | Limit |
|----------|-------|-------|
| CPU all-in (S105) | 379.94 instructions/sample | 380 (gate) |
| CPU loops | 297.0 instructions/sample | — |
| CPU per-block | 2,654 instructions / 32 = 82.9/sample | — |
| Voice struct | 1,116 B | 1,200 B gate / 1,264 B slot reserve |
| FxBuffer units | 2 per voice | 12 total |
| Flash | 710,780 B | 753,664 B |
| ITCM | 0 B | — |

### 11.1 CPU Composition (S105 post-review)

| Component | Instructions/sample | Notes |
|-----------|-------------------:|-------|
| Core render A (with drive) | 82 | scale-folded + cubic soft-clip |
| Core render B (with drive) | 88 half-rate = 44 | scale-folded + cubic soft-clip |
| Band filter (per core) | included in core | HP→LP one-poles + resonance, 9/sample |
| Delay read A | included in loops | Q16 with per-sample ramp and FM |
| Delay read B | included in loops | Q16 half-rate with ramp and FM |
| OSC A (plain) core A | 45 | branch-free sync |
| OSC A (plain) core B | 49 half-rate = 24.5 | |
| Output matrix | 35 | 2×2 rotation, 4 ramped gains |
| F3 (tone) | included in output | after matrix, on L and R |
| Per-block: chaos, band targets, rate, rotation, matrix | 2,654 / 32 | |
| **Total** | **379.94** | gate 380, margin 0.06 |

### 11.2 CPU Journey

| Phase | Total | Status |
|-------|------:|--------|
| S103 P1 | 534.7 | over (gate 380) |
| S103 P4 (C1+C2+C3) | 363.3 | 9.3–12% under |
| S103 P5 | 366.6 | 8.5–11.2% under |
| S105 step 1 (band filter) | 349.5 | band saved 17.1 |
| S105 step 2 (drive) | 370.2 | drive cost 13.5 not 7.5 |
| S105 step 3 (rate) | 372.0 | |
| S105 step 4 (FM+sidebands) | 380.0 | at the gate |
| **S105 post-review** | **379.94** | **F-5/F-6 saved 10, F-1/F-2 cost 9** |

---

## 12. Host Tests

| Law | What it checks |
|-----|---------------|
| KA-BOOT | Init state: `gr` = 0, rings zeroed, rotation phase 0, matrix at identity |
| KA-DLY | Q16 delay read: non-linear ring with w < T equals true linear interpolation + dry tap within 2 LSB. Ramp case (S105): tStep ≠ 0 against per-sample ramped read, 2 LSB |
| KA-RANGE | Part 1: PWM D output = halved int32 sum. Part 2: arena DC-block overshoot stores > 30,000 (saturated, not wrapped) |
| KA-HALF | Core B half-rate output interpolated correctly; core B delay times pitch-matched |
| KA-FOLD | Part 1: folded core loop equals double-precision reference within 3 LSB over 100 blocks (runs at fltWidth 24 so band resonance is live). Part 2: `kat_outGains()` matches formula over a grid |
| KA-ROT | Phase 0: L=A, R=B. Phase 0.5: swapped. Phase 0.25: both at g/√2. Equal power at all phases. `rot 0` holds; `rot 127` advances at 4 Hz. Output is P·a + Q·b within 1 LSB |
| KT-BAND | Band filter at extremes: flat-band ≤2.5 dB, stop-band ≥−20/−25 dB. Offset core A vs B. Resonance peak. Width sweep |
| KT-RING | Ring crossfade: b=0 and b=1 exact matches; smooth interpolation between |
| KT-OUT | F3 tone: 63 = exact pass. Output level within range. Drive make-up RMS rule |
| KT-FM | FM displacement: identity at kq=0; staged-read clamp; delay integrity under FM |
| KT-SDB | Osc 2 sideband energy above fundamental via 2,048-sample DFT |
| KT-RATE | Rate at stops; lock <1% (with chs 0); drift with slf; return after drift; stopped = free-run. Warp case (S105): slf 127 with cv ±0.5, warp point = 0.5 ∓ 0.225 |

**Break builds (8):**
- `katran_break_dly`: drops fraction — KA-DLY catches
- `katran_break_pwm`: removes halving — KA-RANGE catches
- `katran_break_fold`: skips scale folding — KA-FOLD catches
- `katran_break_rot`: rotation stuck at phase 0 — KA-ROT catches
- `katran_break_pmclamp`: removes FM staged-read clamp — KT-FM catches
- `katran_break_band` (S105): resonance sign inverted — KA-FOLD catches
- `katran_break_ramp` (S105): `stepq = 65536` (block-held time) — KA-DLY ramp case catches
- `katran_break_warp` (S105): warp reads `inv` instead of `invCv` — KT-RATE warp case catches

---

## 13. Extending

**To add a new row (2 free at indices 58–59):**
1. Add the `uint8_t` member to `KatranVoice` in `KatranVoice.h` (check: voice ≤1,200 B gate)
2. Add the descriptor row to `KatranParameters.c`
3. Update `katran_param_index_t` and the `_Static_assert` count
4. Place it on the appropriate menu sub-page in `katran_menu_pages[]`
5. Set the init value in `Katran_initVoice()` and `make_init_kat.py`
6. Use it in the async (coefficients) or sync (processing) path
7. Add a host test law in `modules/katran.c`

**To add the reserved insert effect (indices 60–63):**
1. Use the four reserved descriptor indices
2. The effect runs inside the Katran's output stage, after the core loops and before the stereo matrix
3. The effect must not be the chorus (D-R2-3)
4. Update `KatranParameters.c` page 4 screen 3

**To add Part B (per-core coupling, if drive is dropped):**
1. The drive costs 13.5/sample. Dropping it frees budget for Part B's +2.9 and 5b's +1.
2. Part B's plan is in `S105_P1_KATRAN_FURTHER_TWEAKS.md` §B, implementation schedule in `S105_P1_IMPLEMENTATION.md` step 6.
3. Two indices (58–59) are reserved for Part B's `kat_couple` and `kat_link`.
4. Features: G (per-core control field), 1 (cross-level coupling), 4 (cross-sync), 3 (kick ping-pong), 2 (anti-phase), 5a (ring→LFO level measure), 5b (audio-rate AM, +1/sample via D-5 fold).

**Constraints:**
- 37 of 39 available rows used (2 free)
- All own rows are `TYPE_UINT8`
- The constant-CPU rule: every new stage must run every block
- The `-Ofast -fno-lto` build: new `.c` files go in `DSP_SRCS`
- Voice struct ceiling: 1,200 B gate, 1,264 B hard reserve
- CPU margin: 0.06 instructions/sample
