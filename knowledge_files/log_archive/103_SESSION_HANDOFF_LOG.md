# Session 103 — Handoff Log

## End of session block

```
DATE: 2026-11-24
SESSION GOAL: Implement the Katran drone/noise synth (the 8th instrument
  type), merge short labels, deliver CPU within 5–10 % under Basic budget,
  add Colloid mono filter balance and paraphonic release hold.
COMPLETED:
  P1: Full Katran code implementation (8 source files, 27 IM changes,
      FxBuffer arena view, menu, tools). Stopped at CPU gate: 534.7
      instructions/sample, over the 380 gate. Assessment found B1–B4,
      savings O1–O6, recommended dual full/half-rate core.
  P2: Bug fixes B1–B5, dual full/half-rate core migration (core R at
      fs/2), short-label merge tiers A–D (249→223 ids). Three new host
      laws, two break builds.
  P4: Cores renamed A/B. CPU cut: branch-free sync, scale folding,
      2×2 rotation matrix. 406.3→363.3 all-in. Stereo rotation row
      (kat_rotate). KA-FOLD, KA-ROT laws.
  P5: wid bipolar with no-collapse default. 366.6 all-in.
  P6: Colloid mono spr/mot filter balance (serial↔parallel), paraphonic
      release hold (50 ms). CO-MONO1–6, NM-HOLD1–7 laws.
VERIFIED ON HARDWARE: no — built and host-tested only.

CHANGES THIS SESSION:
- Core/DSP/Instruments/Katran/KatranVoice.h: new — voice struct (1,100 B),
    constants, KatSvf, KatCe, entry points, rotation state, output matrix
- Core/DSP/Instruments/Katran/KatranVoice.c: new — init, trigger, async,
    sync, quiet, fade, setOscType; Q16 delay read; dual full/half-rate
    cores A/B; scale-folded core loops; 2×2 stereo rotation matrix;
    bipolar wid with no-collapse law
- Core/DSP/Instruments/Katran/KatranOsc.h: new — 8 oscillator loop
    declarations (*CoreA/*CoreB for plain/pwmD/warp/arena forms)
- Core/DSP/Instruments/Katran/KatranOsc.c: new — always_inline kat_aBody()
    serves 8 wrappers; branch-free sync reset; kat_osat16(); PWM D halving;
    arena conditioning (DC, damp, guard)
- Core/DSP/Instruments/Katran/KatranTables.h/.c: new — 7 generated tables
    (run decay, kick, CE times, delay time, tracking, LFO rate, rotation)
- Core/DSP/Instruments/Katran/KatranParameters.h/.c: new — 58 descriptors
    (37 own + 21 platform), 8 pages, reserved indices 60–63
- Core/DSP/Instruments/InstrumentManager.h: INSTRUMENT_TYPE_KAT after ALX
- Core/DSP/Instruments/InstrumentManager.c: 27 changes (IM-1..IM-25,
    registry, engine map, union member, size asserts, units wanted 2,
    right update, wave domain, runtime, trigger, osc type writer, fade,
    Katran init ringA/ringB)
- Core/DSP/Effects/FxBuffer.h/.c: fxbuf_arenaView() read-only accessor;
    contract: an Instrument may read arena bytes it does not own
- Core/Menu/menu.h: 15 long labels, 11 new short labels (after merge);
    26 short ids removed (tiers A–D)
- Core/Menu/MenuLabels.c: label strings added/removed (249→223)
- Core/Menu/MenuText.h: two new tags, two name lists
- Core/Menu/menu.c: Katran wave cell, onoff tags, name-count asserts;
    Colloid mono spr/mot long-view labels
- Core/Hardware/SD/storageTypes.h: STORAGE_INSTRUMENT_KAT
- Core/DSP/Instruments/Colloid/ColloidVoice.h: +7 mono* floats (+28 B)
- Core/DSP/Instruments/Colloid/ColloidVoice.c: col_monoMixControl(),
    col_renderSer() filter balance law, init mono gains
- Core/DSP/Instruments/Colloid/ColloidParameters.c: spr/mot live in mono
- Core/DSP/Instruments/InstrumentManager.h/.c:
    instrumentManager_slotColloidMono()
- Core/MIDI/MidiNoteModes.c: release hold (midiNoteMode_relStart[6],
    midiNoteMode_flushRelease(), pending mask, 50 ms hold)
- Core/DSP/Instruments/Alkaline/AlkalineParameters.c: SHORT_FXR→SHORT_RTE,
    SHORT_FXM→SHORT_MIX
- Core/DSP/Instruments/Colloid/ColloidParameters.c: same + tier D filter
    envelope labels
- Core/DSP/Effects/Space/SpaceParameters.c: tier C decay labels
- Core/DSP/Effects/CrumpBit/CrumpBitParameters.c: tier C length label
- Core/DSP/Instruments/Tetrakt/TetraktParameters.c: tier C space labels
- Makefile: include path, SRCS, DSP_SRCS, -Ofast -fno-lto rules
- tools/katran/gen_kat_tables.py: new — table generator
- tools/katran/make_init_kat.py: new — init.kat writer and check
- tools/dsp_test/modules/katran.c: new — host laws (KA-BOOT..KA-ROT),
    break builds (dly, pwm, fold, rot)
- tools/dsp_test/katran_cpu.py: new — linked instruction counter
- tools/dsp_test/modules/colloid.c: CO-MONO group, frozen S102 loop
- tools/dsp_test/colloid_cpu.py: G6-1 ser≤par gate
- tools/midi_test/notemode_test.c: NM-HOLD1–7, host stand-ins
- tools/midi_test/notemode_host.h: timebase, typeEngine stand-ins
- tools/dsp_test/Makefile: katran targets, break builds, colloid breaks
- tools/midi_test/Makefile: notemode_break_hold
- tools/dsp_test/baselines/s103/: katran_cpu_p4.txt, p5.txt, README
- tools/dsp_test/baselines/s103p6/: colloid_cpu.txt, col_render.txt
- tools/diagnostic_tools/decode_devlogs.py: type 9 = kat
- tools/dsp_test/check_special_tags.py: TABLES['KAT']
- SD_CARD/Instrument/Katran/init.kat: new — default instrument

KNOWN ISSUES INTRODUCED:
- Not tested on the device (no ARM toolchain on the session's machine for
  P2/P4/P5/P6; P1 built but stopped at CPU gate)
- Existing mono Colloid patches read their old spr/mot values under the
  new law (R1: no migration, standing rule; spr 63 / mot 0 for old sound)
- voice_control 14 failures pre-existing (identical across checkouts)
- AL-OD0 absent golden file (gitignored *.bin)

KNOWN ISSUES RESOLVED:
- B1: delay read negative-index extrapolation
- B2: PWM D sum wrapping under typ pwm
- B3: arena store wrapping on DC block overshoot
- B4: run re-arm pushing gain past 1
- B5: PWM D phase not carried across sync reset
- tools/midi_test broken since S099 (missing typeEngine stand-in)

NEXT SESSION RECOMMENDED GOAL: Device test — flash the image, run the p
  probe on one Katran at dearest settings (expect median ≈17.4–17.9k),
  listen to the rotation/wid/kick/arena forms, test Colloid mono spr/mot
  and paraphonic release hold, verify short-label display changes.
BLOCKERS: none (the image is built and ready to flash)

CRITICAL REMINDERS FOR NEXT SESSION:
- Copy new SD_CARD/Instrument/Katran/init.kat to the card (has kat_rotate
  and kat_width=63 keys)
- init.kat levels may need retuning: B2 halved the pwm exciter and ring
  levels (−6 dB); retune kat_level_a / kat_b_level by ear if needed
- A P4-era init.kat has kat_width=64, which now reads as +1 (barely
  different from the 0 default)
- Existing Colloid mono patches: set spr 63 / mot 0 for the old sound
- Tune MNM_RELEASE_HOLD_US (MidiNoteModes.c) between 30–80 ms if 50 ms
  feels late or early
- The two pre-existing host failures (voice_control 14, AL-OD0) are not
  from this session
```

---

## 1. Plan and Decisions

### 1.1 The Katran plan (`S103_KATRAN_NOISE_SYNTH.md`, revision 3)

The eighth instrument type: a drone / noise synth after the TORCIDO
noise-synth patch. Token `kat`, extension `.kat`, folder
`/Instrument/Katran/`. Basic class.

**Core signal path:** exciter OSC A → TORCIDO (cubic + tube shaped
channels) → resonant loop filter F1 (TPT SVF) → low-cut F2 → 2,048-sample
delay ring. The delay output re-clocks the exciter (hard sync on a
threshold crossing). OSC B rings each core's TORCIDO channel 1. Asymmetric
L/R VCA pair. Stereo: two cores (later A at full rate, B at half rate),
mixed through a stereo rotation matrix.

**Decisions made:**
- D-R2-1: rows trimmed to 36 own (of 64 available; 4 reserved for insert
  effect). The LFO page is the platform's, unchanged.
- D-R2-2: Q2–Q12 as recommended (G1 decay, stop decays, boot silent, kick
  K1–K3, two chaos envelopes, arena read R2, level guard, Katran fade,
  sub/ch2 cuts, name `kat`/`Katran`).
- D-R2-3: merge-ready for Basic/Advanced file merge. Effect rows reserved
  at indices 60–63. Katran's later effects will not be the chorus.
- Voice units: two per Katran (K-D3; Q8(a)), one 50 ms ring per core. Uses
  the full per-slot cap of 2 (`FXBUF_VOICE_UNITS_PER_SLOT`).

### 1.2 CPU journey

| Phase | Total (instr/sample) | Cycles/block | Under Basic |
|---|---:|---:|---|
| Plan estimate | ≈ 349 | ≈ 17.0k | 13 % |
| P1 calibrated estimate | ≈ 376 | ≈ 17.9–18.4k | 6–9 % |
| **P1 measured** | **534.7** | **≈ 26.0k** | **over** |
| P2 estimate (after O1–O5, half-rate core) | ≈ 395–400 | ≈ 18.8–19.5k | 0.6–4 % |
| **P4 measured** | **363.3** | **≈ 17.3–17.8k** | **9.3–12 %** |
| **P5 measured** | **366.6** | **≈ 17.4–17.9k** | **8.5–11.2 %** |

The plan's estimate was low by ≈ 40 % due to format traffic (int16 ↔ float
conversions at every stage boundary). The resolution was the dual
full/half-rate core pair (core B at fs/2) plus branch-free sync, scale
folding and the rotation matrix — no feature was removed.

---

## 2. P1 — Full Katran Implementation

### 2.1 New files

8 source files in `Core/DSP/Instruments/Katran/`:

| File | Purpose |
|---|---|
| `KatranVoice.h` | Voice struct (`KatranVoice`), constants, `KatSvf` / `KatCe` types, entry points |
| `KatranVoice.c` | Init, trigger, async, sync, quiet, fade, setOscType; delay reads; core loops; output stage |
| `KatranOsc.h` | 8 oscillator loop declarations |
| `KatranOsc.c` | 8 oscillator loops (4 forms × 2 rates, via `always_inline` body) |
| `KatranTables.h` | Table declarations |
| `KatranTables.c` | 7 generated float[128] tables |
| `KatranParameters.h` | Counts, flags, indices, macros |
| `KatranParameters.c` | Descriptor table, 8 menu pages, labels |

2 generators in `tools/katran/`:

| File | Purpose |
|---|---|
| `gen_kat_tables.py` | Generates the 7 tables (run decay, kick, CE times, delay time, tracking, LFO rate, rotation rate) |
| `make_init_kat.py` | Generates `init.kat` and can check it against the descriptor table |

Tools and card:

| File | Purpose |
|---|---|
| `tools/dsp_test/modules/katran.c` | Host laws and break builds |
| `tools/dsp_test/katran_cpu.py` | Linked instruction counter (G-CPU1) |
| `SD_CARD/Instrument/Katran/init.kat` | Default instrument preset |

### 2.2 Integration (InstrumentManager)

27 changes (IM-1 through IM-25 plus the later unit and init changes):

- **H-1:** `INSTRUMENT_TYPE_KAT` after `INSTRUMENT_TYPE_ALX` (value 9; `UNKNOWN` → 10)
- **IM-2:** registry row: `"kat"`, `".kat"`, `"Katran"`, `INSTRUMENT_FLAG_BASIC`
- **IM-3:** engine map: KAT → KAT
- **IM-4:** union member in `runtime_slots[]`
- **IM-5:** `_Static_assert(sizeof(KatranVoice) <= 1200u)`
- **IM-7:** `instrumentManager_unitsWanted()` returns 2 for KAT
- **IM-8:** `instrumentManager_slotVoiceUnits()` comment updated (0..2)
- **IM-14:** `instrumentManager_ampEnvelopeQuiet()` branch + fade request for Katran
- **IM-25:** `IM_SPECIAL_OSC_TYPE` writer for `Katran_setOscType()`
- All other IM changes: standard type-dispatch cases at each site

### 2.3 FxBuffer contract change

`fxbuf_arenaView(const int16_t **base, uint32_t *samples)`: a new read-only
accessor. An Instrument may now read arena bytes it does not own. The arena
contents are whatever the Effect, voice units and power-up garbage left
there — interpreted as int16, with no guarantee of meaningful audio.

### 2.4 P1 CPU result and assessment

**G-CPU1:** 534.7 all-in (gate 380). **FAIL.** L1 (F3 → one-pole tilt)
was applied: saved 14.1 (not the estimated 30). Still past the 395 stop
line.

**Assessment (§16 of P1 doc) found:**
- **B1:** delay read negative-index extrapolation (87 % of the ring cycle)
- **B2:** PWM D sum wrapping (±65,534 stored as int16)
- **B3:** arena store wrapping (DC block overshoot ≈ 2×)
- **B4:** re-arm ceiling (loop gain > 1 for one block per kick)

**Savings identified (O1–O6):** ≈ 70–90 instructions. Still 8–16 % over
after all savings. The plan's estimate was wrong by ≈ 40 % due to format
traffic (int16↔float at every stage boundary, which the Colloid's measured
costs, used as the basis, do not include because the Colloid keeps int32/
float buses).

**Decision options presented:**
- K1: single core (recommended, 26–29 % under)
- K2: dual core, shared OSC A (2.7–5.7 % under, no margin)
- K3: dual core at half rate (25–35 % under)
- K4: Advanced class (over Basic, barely fits Advanced)

**Chosen: a K3 variant** — core B (R) at half rate while core A (L) stays
full rate.

---

## 3. P2 — Bug Fixes, Dual Full/Half-Rate Core, Short-Label Merge

### 3.1 Bug fixes

| # | Where | Defect | Fix |
|---|---|---|---|
| **B1** | `kat_delayBody()` | Negative-index float truncation: `idx = (w+n)−t` negative for w < T, `(int32_t)idx` truncates toward zero → extrapolation, not interpolation | Q16 fixed-point position: `pos = ((w + n + KAT_RING) << 16) − Tq`. `i0 = (pos >> 16) & mask` always the floor. 15-bit fraction `(pos >> 1) & 0x7FFF`. All integer, no conversion. Host law KA-DLY + break `katran_break_dly` |
| **B2** | `kat_bPwmD()`, `kat_aBody()` PWMD | `kat_read(p) + sign × kat_read(q)` reaches ±65,534, stored `(int16_t)` without saturation → wraps | Sum halved (`>> 1`) before store. Host law KA-RANGE part 1 + break `katran_break_pwm` |
| **B3** | `kat_bArena()`, `kat_aBody()` ARENA | DC block overshoot ≈ 2× stored with bare `(int16_t)` cast → wraps on garbage reads | `kat_osat16()` saturates (SSAT on device, two-sided compare on host). KA-RANGE part 2 |
| **B4** | `kat_runControl()` | Re-arm adds `KAT_REARM_STEP` with no ceiling → `gr` > 1 for one block on kicks into a sounding drone | `newGr = min(newGr, 1)` before `grStep` |
| **B5** (new) | `kat_aBody()` PWM D | Sync reset set `ph = 0` but left second-read phase `q` running → wrong pulse width for rest of block | `q −= ph` before `ph = 0` |

### 3.2 The dual full/half-rate core migration

| Stage | Core A (full rate, 32 samples) | Core B (half rate, 16 samples at fs/2) |
|---|---|---|
| Delay read | `kat_delayReadA()` 32 samples, dry tap 32 | `kat_delayReadB()` 16 half-rate samples, dry tap 16 |
| Delay time | `tNow[0]` in full-rate samples | `tNow[1]` in half-rate samples = core A's law / 2 (pitch-matched) |
| OSC A copy | `kat_a*CoreA()` 32 samples | `kat_a*CoreB()` 16 samples, phase step `2 × incA[1]` |
| OSC A cap | octave from fA; cap 0.45 fs | octave from `2 × fAR` (+1 octave); cap 0.45 (fs/2) |
| TORCIDO/F1/F2/ring | `kat_coreRenderA()` 32 samples | `kat_coreRenderB()` 16 samples |
| F1 coefficients | prewarp π/fs, ceiling 15.96 kHz | prewarp π/(fs/2), ceiling 8.1 kHz |
| F2 coefficient | `f2K` | `f2K(2 − f2K)` (same corner at half rate) |
| Cross-feedback | core B's block held (`blkD[1][n >> 1]`) | core A's block decimated (`blkD[0][2k]`) |
| Noise | one RNG read per sample | one RNG read per half-rate sample |
| Output | `buf[n] = (r + g2 t1)` | `o = r(1+g1)`; `right[2k] = (hPrev + o)/2`, `right[2k+1] = o` |
| Ramps | step per sample | step × 2 per half-rate sample |

**Code structure:**
- `KatranOsc.c`: one `always_inline` body `kat_aBody()` serves all 8 OSC A
  wrappers (4 forms × 2 rates). `form` and `half` are constants in each
  wrapper, so the compiler removes dead code.
- `KatranVoice.c`: `kat_delayBody()` and `kat_coreBody()` do the same for
  the delay and core loops.
- One `noinline` function per loop, so `katran_cpu.py` counts each by name.

**Sound changes from the half-rate core B:**
- Core B's loop band stops at ≈ 11 kHz (F1 at 8.1 kHz max). Darker, less
  drive aliasing.
- Shortest B comb is 0.73 ms (same as A's: 16 half-rate = 32 full-rate
  samples). Pitch-matched delay times.
- 2× linear interpolation adds gentle top-octave roll-off and half a
  full-rate sample of delay on B.

### 3.3 Applied savings

- **O1:** fixed-point delay read (also fixes B1)
- **O3:** one function per core (no per-sample core select)
- **O4 partial:** SSAT for int16 stores
- **O5:** oscillator-loop state in registers

**Not applied:** O2 as specified (core B's own half-rate RNG read gives 1.5
reads/sample instead), O4's scale folding (deferred to P4).

### 3.4 Short-label merge (Tiers A–D)

**Method:** remove the id from `enum shortNamesEnum` (`menu.h`) and the
string from `shortNames[]` (`MenuLabels.c`), repoint every use, verify
alignment.

**Tier A (no visible change, 5 ids):**
- `SHORT_FXR` → `SHORT_RTE` ("rte"): `AlkalineParameters.c`, `ColloidParameters.c` fx_rate
- `SHORT_FXM` → `SHORT_MIX` ("mix"): same files, fx_mix
- `SHORT_MODE` → `SHORT_MOD` ("mod"): `menu.c` valueNames ×3
- `SHORT_ROLL` → `SHORT_ROLL_RATE` ("rol"): `menu.c` valueNames
- `SHORT_EG2` (unused): 0 references, removed

**Tier B (Katran labels reuse existing ids, 10 ids):**
- `nse`→`noi` (SHORT_NOISE), `drf`→`wow` (SHORT_WOW), `wet`→`bln`
  (SHORT_BLN), `exc`→`lvA` (SHORT_LVA), `lvl`→`lvB` (SHORT_LVB),
  `sth`→`snc` (SHORT_SYNC), `vca`→`bal` (SHORT_BAL), `lfr`→`frq`
  (SHORT_FREQ), `lfm`→`mod` (SHORT_MOD), `lfl`→`dpt` (SHORT_FXD)

**Tier C (synonym display text changes, 6 ids):**
- Space `dcy`→`dec` (SHORT_DECAY): reverb/plate decay
- CrumpBit `lng`→`len` (SHORT_LENGTH): grain length
- Tetrakt `stm`→`tim`, `sfb`→`fbk`, `sdt`→`dtn`, `sto`→`ton`: space rows
  now read like the Spc chain

**Tier D (Colloid filter-envelope labels, 5 ids):**
- `fat`→`atk`, `fde`→`dec`, `fsl`→`slv`, `fre`→`rel`, `fam`→`amt`

**Result:** 249 → **223** short ids (of 256 max). No stored-data changes.

### 3.5 New host laws (P2)

| Law | What |
|---|---|
| KA-DLY | Q16 delay read accuracy: non-linear ring with w < T must equal true linear interpolation + dry tap within 2 LSB |
| KA-RANGE | Part 1: PWM D output equals halved int32 sum. Part 2: arena DC-block overshoot stores > 30,000 (saturated, not wrapped) |
| KA-HALF | Core B half-rate output interpolated correctly; core B delay times pitch-matched |

Break builds: `katran_break_dly` (drops fraction), `katran_break_pwm`
(removes halving).

---

## 4. P4 — Cores A/B, Stereo Rotation, CPU Cut

### 4.1 Core rename

| Was | Now |
|---|---|
| Core L (full rate), core R (half rate) | **Core A** (full rate), **Core B** (half rate) |
| `kat_delayReadL/H` | `kat_delayReadA/B` |
| `kat_coreRenderL/H` | `kat_coreRenderA/B` |
| `kat_a{Plain,PwmD,Warp,Arena}L/H` | `kat_a{...}CoreA/CoreB` |

### 4.2 CPU cut (no feature removed)

| # | Change | Where | Measured saving |
|---|---|---|---|
| **C1** | Branch-free sync reset: `rst = cur & ~prev`, `keep = rst − 1`, `q −= ph & ~keep`, `ph &= keep`, `row = rst ? rowNext : row` | `KatranOsc.c` `kat_aBody()` | OSC A PWM D 56→45 (A), 57→49 (B) |
| **C2** | Scale folding: the 1/32768 multiplies, gains and stores folded into per-block gain products. Each core's output `t1 × ((1−rk) + rk·bLvl·B) + g2·t1` times 32,767 becomes `t1(c0 + c1·B)` with `c0`/`c1` ramped. OSC B's wrap LSB no longer masked (−90 dB) | `KatranVoice.c` `kat_coreBody()`, `kat_outGains()` | Core 101→85 (A), 111→93 (B) |
| **C3** | Output stage as one 2×2 rotation matrix: `L = P·a + Q·b`, `R = Q·a + P·b`. Carries the rotation, width, CE1 gain, normalisation and int16 scales. Replaces P2's M/S width, CE1 ramp and per-side scales | `kat_outRender()`, `kat_stereoTargets()`, `kat_stereoControl()` | Output 42→35 |
| | Per block: + rotation and matrix targets (one `alk_exp2f`, one table read, two VSQRT), + four output-gain ramps | | +4 per block / 32 |
| | **Total** | | **406.3 → 363.3** |

### 4.3 The rotation (`kat_rotate`)

- **Row:** `kat_rotate`, label `rot` (reused `SHORT_ROTATION`/`LONG_ROTATION`
  from Euklid), `DTYPE_0B127`, morphable/modulatable/automatable. Index 57,
  appended. `mod` page cell 3.
- **Rate:** 0 = still; 1..127 = 0.01–4 Hz (log). `init.kat`: 34 ≈ 0.048 Hz
  (≈ 21 s per turn).
- **Chaos:** at each new turn, rate scaled by `2^(±0.5 × chs')`.
- **Placement:** core A's pan `p = −cos(2π·phase)`, core B at `−p` (always
  opposite). Equal-power gains `√((1 ∓ p)/2)`.
- **Spread:** `wid` (unchanged at P4): 0 mono, 64 full opposite placement,
  above 64 wider (out of phase).
- **Free-running:** no trigger, kick, transport or Scene event resets it.
  Phase starts at 0 (core A left).

### 4.4 Memory (P4)

`sizeof(KatranVoice)` 1,084 B (was 1,092): 4 dead members removed
(`dcY[3]`, `f2y[2]`, `f3R1`, `f3R2`), old gains removed, rotation and
matrix state added. Net −8 B.

### 4.5 Host laws (P4)

| Law | What |
|---|---|
| KA-FOLD | Part 1: folded core loop equals double-precision reference within 3 LSB over 100 blocks. Part 2: `kat_outGains()` against the P2 ring/VCA formula over a grid. Break `katran_break_fold` caught |
| KA-ROT | Phase 0: L=A, R=B. Phase 0.5: swapped. Phase 0.25: both at g/√2. Equal power at all phases. `rot 0` holds; `rot 127` advances at 4 Hz. Output is P·a + Q·b within 1 LSB. Break `katran_break_rot` caught |

### 4.6 Measurements (P4)

- Image 695,992 B (+288 B). ITCM 15,424 B unchanged.
- Mixer hot loops: 40 equal, 1 shrank, **0 grew**.

---

## 5. P5 — `wid` Bipolar, No-Collapse Default

### 5.1 The collapse problem

The P4 rotation panned two cores in opposite directions: at the centre
crossing (twice per turn), gL = gR = 0.707, L = R → mono collapse.

### 5.2 The no-collapse form

Changes one sign: `R = −gR·a + gL·b`. The two rows are orthogonal and of
equal norm — a rotation of the (A,B) pair. L and R stay uncorrelated at
every phase. At the centre crossing: `L = 0.707(a+b)`, `R = 0.707(b−a)` —
sum and difference, not mono.

### 5.3 The `wid` law (display d, stored d + 63)

Base rows: `L0 = gL·a + gR·b`; `R0 = k·gR·a + r1·b` with
`r1 = √(1 − k²·gR²)`.

| Display d | k | w | What you hear |
|---|---|---|---|
| **+1…+64** | −1 | 1 + d/64 (to 2.0) | wider, no collapse |
| **0** (default) | −1 | 1 | **full spread, no collapse** |
| **−1…−12** | −1 → +1 linearly | 1 | collapse fades in |
| **−12** | +1 | 1 | P4 law (full spread with collapse) |
| **−13…−63** | +1 | (63+d)/51, 1→0 | P4 law narrowing to mono |

`r1` instead of `gL`: with plain `gL`, R's core-A term passes through
zero at k=0, leaving R **silent** at phase 0.5. `r1` keeps R's row at full
power for every k.

### 5.4 Measurements (P5)

- CPU 366.6 (gate 380). Output loop 35→37 (four ramped gains instead of
  symmetric pair).
- `sizeof(KatranVoice)` 1,100 B (+16: matrix has 4 gains, not 2).
- Image 696,256 B. ITCM unchanged. Mixer hot loops: 0 grew.

---

## 6. P6 — Colloid Mono Filter Balance and Paraphonic Release Hold

### 6.1 Part 1: `spr` and `mot` in a mono route

**What existed:** in a mono route (`rte` = a filter type), `spr` and `mot`
did nothing. `col_renderSer()` never read the side bus.

**The law:**
```
kA = clamp01((127 − b)/64 · (1 + ε))    A's share: 1 up to b=63, 0 at 127
kB = clamp01(b/63 · (1 + ε))            B's share: 0 at 0, 1 from 63
s  = 0.5 · (kB + 1 − kA)               parallel weight

serial (mot=0):   uB = drive(kA·g2·yA + (1−kA)·DRY_B)
                  y = (1−kB)·yA + kB·yB
parallel (mot=127): uB = drive(DRY_B)
                    y = √(1−s)·yA + √s·yB    (equal power, Q3)
in between:       cA = (1−m)·kA, cX = 1−cA
                  uB = drive(cA·g2·yA + cX·DRY_B)
                  y = oA·yA + oB·yB
```

**Bit identity at `spr` 63 / `mot` 0:** `cx=0`, `oa=0`, `ob=1`, each with
step exactly 0. The loop reproduces the S102 loop's int16 output **bit for
bit** (CO-MONO1, verified over 60 blocks with drive, offsets and noise on).

**Implementation:**
- `ColloidVoice.h`: +7 floats (+28 B): `monoCX`/step, `monoDry`, `monoOA`/
  step, `monoOB`/step
- `col_monoMixControl()`: new `noinline`, the law above. Called from async
  only under a mono route (stereo path unchanged)
- `col_renderSer()`: B's input as `(1−cx)·yAg + (cx·rD)·px`; output as
  `oa·yAg + ob·yB`; three ramps
- `colloidParameters_cellInactive()`: `spr` and `mot` live in every route
- `menu.c`: under a mono Colloid, long view reads "Filter / Balance" and
  "Filter / Ser>Par"
- `instrumentManager_slotColloidMono(slot)`: new helper

**CPU:** mono loop `col_renderSer` 99→116 instructions/sample. All ser
modes 7.1–7.2 under their par modes (G6-1). Stereo modes ±0.1 (unchanged).

### 6.2 Part 2: paraphonic release hold

**What existed:** `midiNoteMode_paraOff()` removed the key and immediately
queued transient automation (interval back to patch, or coa re-root). Each
key release moved some oscillators, audible in the amp release tail.

**The fix:**
- On a release that leaves keys held: update key list/owners/fund at once,
  but set targets in a **pending mask** (4 bits: coa, in1, in2, in3) using
  the record's unused `flags` byte. Set the slot's deadline stamp.
- On the last key's release (count 0): clear the mask → **deferred writes
  never sent**, chord rings through release unchanged.
- **Flush** (`midiNoteMode_flushRelease(slot)`): computes values from state
  at flush time, queues as one LiveRecord event, clears mask. Runs:
  - from `midiNoteMode_service()` when deadline passed (50 ms)
  - at the start of `midiNoteMode_paraOn()` for a new key
  - in `midiNoteMode_prepareTrigger()` and on Scene change
- `midiNoteMode_freeGroup()` clears the slot's mask.
- **Hold time:** `MNM_RELEASE_HOLD_US = 50,000` (50 ms), a constant.

**RAM:** +24 B SRAM1 (`midiNoteMode_relStart[6]`, uint32_t stamps). The
pending mask uses the record's unused `flags` byte (0 B).

### 6.3 Host laws (P6)

**CO-MONO (6 parts):**
1. `spr` 63 / `mot` 0: `cx`, `oa`, `ob` = 0, 0, 1 with zero steps; output
   equals frozen S102 loop bit for bit over 60 blocks
2. `spr` 0: replacing filter B changes nothing (≤ 1 LSB): A alone
3. `spr` 127: replacing filter A changes nothing: B alone, fed its own drive
4. Parallel, identical filters, drive 0: `spr` 63 = √2 × A-alone (≤ 3 LSB)
5. Six law corners: targets of `cx`, `oa·g2`, `ob` verified
6. Ramp landing and 2,000-block stability

Break builds: `colloid_break_monofeed` (B fed from A in parallel) and
`colloid_break_monoramp` (no ramps), both caught.

**NM-HOLD (7 laws):**
1. Whole chord released inside hold: only sus=off queued
2. Owner released: nothing at 49 ms; at 51 ms in1 back to patch
3. Fundamental released: at 51 ms coa+4 and in1 queued
4. Key pressed 20 ms after release: pending flushed before new key
5. Pattern trigger and Scene change flush first
6. TIM2 wrap: deadline still fires at 50 ms
7. Second release restarts the hold

Break build: `notemode_break_hold` (hold set to 0), caught.

### 6.4 Found on the way

`tools/midi_test` did not compile since S099: `MidiNoteModes.c` calls
`instrumentManager_typeEngine()` which `notemode_host.h` never stood in
for. The committed binary was stale. Stand-in added; harness builds and
passes.

### 6.5 Measurements (P6)

- `sizeof(ColloidVoice)` **1,248 B** (of 1,264 reserve)
- Image 697,176 B (headroom 56,488 B). ITCM 15,424 B unchanged.
- Mixer hot loops: 40 equal, 1 shrank, 0 grew.
- `col_renderPar` loop exact (`elf_s099_check` 14/15 exact; `col_renderSer`
  changed by design).
- `make -k -C tools/dsp_test all`: only pre-existing failures.
- `make -C tools/midi_test run`: passes.

---

## 7. Memory and Flash

### 7.1 Voice structs (end of session)

| Type | sizeof | Reserve |
|---|---:|---:|
| KatranVoice | 1,100 B | 1,264 B (1,200 B gate) |
| ColloidVoice | 1,248 B | 1,264 B |
| TetraktVoice | 1,080 B | 1,264 B |

### 7.2 RAM

| Item | Bytes | Region |
|---|---:|---|
| `menu_instrumentLoadIndex[]` +1 entry | +2 | SRAM1 .bss |
| `midiNoteMode_relStart[6]` | +24 | SRAM1 .bss |
| ColloidVoice mono* floats | +28 | inside slot reserve |
| KatranVoice (new type in existing union) | 0 | inside slot reserve |

### 7.3 Flash and ITCM

- Image: 697,176 B (headroom 56,488 B from the 753,664 B application region)
- ITCM: 15,424 / 16,384 B (960 B free), unchanged
- Short labels: 223 / 256

---

## 8. The Katran Parameters and Pages

### 8.1 Row budget

| | Rows |
|---|---:|
| `INSTRUMENT_PARAM_COUNT` | 64 |
| Platform rows kept | 21 |
| Reserved for insert effect (indices 60–63) | 4 |
| Available | 39 |
| **Used** | **37** (36 original + `rot`) |
| Free (indices 58–59) | 2 |

### 8.2 Pages (as built, after P4/P5)

| Page | Screen 1 (cells 0–3) | Screen 2 (cells 4–7) | Screen 3 |
|---|---|---|---|
| 0 **osc** | `coa fin pos dtn` | `wav typ src dmp` | — |
| 1 **aeg** | `run kik cy1 sk1` | `dp1 cy2 sk2 dp2` | — |
| 2 **mod** | `dst amt chs rot` | `frq mod dpt bal` | — |
| 3 **fm** | `coa fin pos lvB` | `lvA noi snc` | — |
| 4 **click** | `drv bln tim fbk` | `wow dtk` | reserved: `fx dpt rte mix` |
| 5 **filter** | `frq res typ lct` | `cut` | — |
| 6 **lfo** | platform (unchanged) | | |
| 7 **mix** | `vol pan spr wid` | — | — |

### 8.3 Key row behaviours

| Row | Key | Type | Law |
|---|---|---|---|
| `run` | `kat_run` | 0B127 | 127 on; 0–126 off, decay 0.25–60 s via `katRunK[128]` |
| `kik` | `kat_kick` | 0B127 | base/offset: 0–63 burst depth, 64–127 full burst + feedback swell |
| `src` | `kat_source` | selector | off/A/B/AB: which oscillators read the arena |
| `dmp` | `kat_damp` | 0B127 | arena damping LP: open → ≈ 300 Hz |
| `dtn` | `kat_spread_a` | 0B127 | 0 none; rising: L/R detune 0–25 cents and pos spread 0–16 |
| `rot` | `kat_rotate` | 0B127 | 0 still; 1–127 = 0.01–4 Hz rotation, chaos-jittered |
| `vca`/`bal` | `kat_vca` | PM63 | bipolar patch balance (AMP1/AMP2) |
| `spr` | `kat_spread` | PM63 | bipolar: <63 cross-coupled, 63 independent, >63 spread |
| `wid` | `kat_width` | PM63 | bipolar: 0 full spread no-collapse, +wider, −collapse→mono |
| `cut` | `kat_out_cut` | PM63 | bipolar: <63 LP closing, 63 open, >63 HP opening |
| `dp2` | `kat_ce2_depth` | PM63 | bipolar: F1 ±4 octaves, F3 half |
| `typ` (filter) | `kat_loop_type` | selector | LP/BP/HP each absolute or tracked (6 values) |

### 8.4 Fixed values (constants set by ear, not exposed as rows)

- `lv1`, `lv2` (TORCIDO levels): patch values (60, 64)
- `tub`: fixed ratio of `drv`
- `dmx` (32-sample tap mix): 64
- `lst` (LFO mirror): 0
- `a1o`, `a2o`: patch value (53)
- `flf`: fixed depth
- `ors`, `oft`: moderate resonance; LP/HP by sign of `cut`
- `lfw`: sine, skewed by `lfm`
- Kick decay, burst targets: ≈ 80 ms; noise and OSC A level

---

## 9. Risks

| # | Risk | Status |
|---|---|---|
| R1 | CPU estimate error (plan 349, measured 534.7) | **Resolved:** dual full/half-rate core + optimisations → 366.6 |
| R2 | Mixer register re-allocation | **Clear:** 0 loops grew across all phases |
| R3 | Combined rows hide a needed lever | 2 free indices remain (58–59) |
| R4 | RAM near the line | 1,100 B of 1,200 gate (100 B margin) |
| R5 | Arena read loudness | Guard, DC block, damp, normalisation all in; device test needed |
| R6 | A voice that never goes quiet | Pending-apply fade hook in IM-14 |
| R7 | Recall not repeatable with arena form | Inherent; `src` off in `init.kat` |
| R8 | Two units/slot shrink Effect share fastest | Accepted (K-D3) |
| R9 | Existing mono patches change sound | No migration; `spr` 63 / `mot` 0 for old sound |
| R10 | Release hold 50 ms feels late/early | Tune constant 30–80 ms by ear |

---

## 10. Failed Approaches

- **P1 CPU estimate based on Colloid per-loop costs:** the Colloid keeps
  int32/float buses, so its measured costs do not include the int16↔float
  conversions that every Katran stage boundary pays. The estimate was low
  by ≈ 40 %.
- **L1 (F3 → one-pole tilt):** saved only 14.1 (not the estimated 30);
  insufficient to close the gap.
- **Hermite interpolation heads (earlier, from S100):** +35–39 per frame,
  over the cap.
- **30 s `hld` decay (S100):** replaced by growth law.
- **D2 makeup = 1/drive (S100):** stopped high feedback building.
- **Core B could reach 93 ms (10.7 Hz) with the same ring:** pitch-matched
  instead so `tim` means one thing.
- **`r1` as `gL` in the no-collapse law:** R's core-A term passes through
  zero at k=0, leaving R silent at phase 0.5.
- **Exponential slew-in for paraphonic release (P6 §2.4):** the DSP can't
  tell a release from a press; oscillators would still move during the hold.

---

## 11. Statements Made Out of Date

This session's work supersedes or updates:
- `MEMORY.md`: type list, voice-unit use, FxBuffer read access, label count,
  Katran as 8th type, Colloid voice size, MidiNoteModes RAM, the release hold
- `INSTRUMENTS_DSP_REFERENCE.md`: instrument count, engine table, union,
  dispatchers, arena view, reserved effect rows
- `EFFECTS_BUS_REFERENCE.md` / `EFFECTS_MODULES_DSP_REFERENCE.md`: Effect
  share shrinks per Katran; arena read contract
- `BANK_PRESET_ARCHITECTURE.md` / `FILESYSTEM_SPEC.md`: 8th type
- `STORAGE_SRAM_MANIFEST.md`: union, units, flash, voice sizes
- `CPU_USE_DSP_AUDIT.md`: Katran costs
- `MENU_UI_SPEC.md`: Katran pages, tags, Colloid mono labels, short-label
  display changes
- `MIDI_SPEC.md`: paraphonic release hold
- `COLLOID_MODULE_REFERENCE.md`: mono spr/mot, voice size 1,248, filter
  envelope labels
- `TETRAKT_MODULE_REFERENCE.md`: space row labels
- `SPACE_GROUP_EFFECTS_MODULE_REFERENCE.md`: decay label
- `EFFECTS_MODULES_DSP_REFERENCE.md`: CrumpBit length label
