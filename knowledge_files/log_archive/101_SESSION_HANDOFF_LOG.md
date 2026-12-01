# Session 101 — Handoff Log

## End of session block

```
DATE: 2026-11-21/22
SESSION GOAL: Investigate and reduce Bank 076 Scene 5 CPU load (widget 99 %),
  reduce flash usage, deliver worst-case CPU ≤ 144k cap, add Spc spatializer
  voice chain.
COMPLETED:
  P1: CPU investigation, B1 SD poll burst fix, B3 panel scan cadence, D1
      half-rate Alkaline chorus, S1 probe maxima. Device-tested.
  Flash: F1 FS_OS=1 default, F3 stock tables merged, F4 transients to card.
      Image 733,548 → 666,700 B (−66,848 B).
  P2: Package P CPU reductions (Q-C9, A1, E1, CL5, A2q, B1 sub-block).
      Reverted: E5, A3, A5+E2, CL1, CL3. Device-tested: every Scene ≤ 144k.
  P3: Spc voice chain spatializer on Drum/Snare/Cymbal/HiHat with LP1 on
      Cymbal/HiHat. Built and host-tested.
VERIFIED ON HARDWARE: P1 B1/B3 on SD_CARD_S101 (widget 99→96–97 %, worst
  pass 24→6.5 ms). P2 on SD_CARD_S101_P2_2 (every Scene ≤ 144k). P3 not
  yet on the device (device CPU test pending).

CHANGES THIS SESSION:
- Core/Hardware/SD/filesystem.c: B1 — filesystem_drainPollEligible(), burst
    gating, Flush Finish early exit via afatfs_isFlushed()
- Core/Hardware/SD/asyncfatfs.c/.h: afatfs_isFlushed() predicate
- Core/Hardware/timebase.c/.h: B3 — FP_DUE_SCAN/FP_DUE_SERVICE flags,
    timebase_serviceFrontPanelInput()
- main.c: B3 — scan call after render commit; S1 — outside-mixer probe span
- config.h: MIXER_PROBE_MAX 0, comment corrections
- Core/DSP/Instruments/Chorus/BbdChorus.c/.h: D1 — BBD_ALK_HALF_RATE,
    bbd_alkWH()/bbd_alkTH()/bbd_alkAH(), half-rate Alkaline chorus
- Core/DSPAudio/mixer.c: S1 — probe maxima arrays and fold; Q-C9 — behind
    MIXER_PROBE_MAX; A1 — modNode_controlBlock(); E1 — return constants
- Core/DSPAudio/modulationNode.c/.h: A1 — modNode_controlBlock(),
    modNode_ctlState, dirty-bit velocity and LFO re-apply
- Core/DSP/Instruments/InstrumentManager.c/.h: A1 — instrumentManager_lfoDirty,
    instrumentManager_reapplyDirtyLfos(); P3 — spaceBind, unitsWanted,
    slotRightUpdate, space writers, LP state clear, reserve pinned 1,264 B
- Core/DSPAudio/lfo.c/.h: A1 — lfo_stepBlock(), lfo_reapplyValue()
- Core/DSP/Instruments/Colloid/ColloidVoice.c: CL5 — col_svfControl2(),
    col_svfCarry(); F3 — stock table lift
- Core/DSP/Instruments/Tetrakt/TetraktVoice.c/.h: A2q — TKT_CTL_BLOCKS,
    TktLayer.envMul, ctlPhase, tkt_layerCarry(); B1 — TKT_SUB_BLOCK 8
- Core/DSP/Effects/EffectsManager.c: A3 built then reverted
- Makefile: F1 — FS_OS ?= 1; F4 — transientTables.c removed; P3 — voiceSpace.o
- Core/DSPAudio/wavetable.c/.h: F3 — stockTableRows[31][1024], row-pointer
    macros, STOCK_TABLE_ROWS
- Core/DSPAudio/Oscillator.c: F3 — osc_calcWavetableFreqValue() lift, cases
    folded
- Core/DSP/Instruments/Alkaline/AlkalineVoice.c: F3 — saw lift in alk_renderWav
- Core/DSPAudio/transientGenerator.c/.h: F4 — click loop removed,
    TRANSIENT_USER_FIRST 2
- Core/DSPAudio/transientTables.c/.h: F4 — deleted (git rm)
- Core/Menu/MenuText.h: F4 — transientNames; P3 — voiceChainNames, Spc labels
- Core/Menu/menu.c: F4 — transient assert; P3 — menu_spaceRole(), Spc cells,
    value formatting, clamp
- SD_CARD/samples/LXR*.wav: F4 — 12 new transient sample files
- Core/DSPAudio/voiceSpace.c/.h: P3 — new: VoiceSpace, vs_block(), frame loop,
    LP1
- Core/DSPAudio/voiceFold.h: P3 — VOICE_CHAIN_SPACE, COUNT 3
- Core/DSP/Instruments/Drum/DrumVoice.c/.h: P3 — Spc branch, transient guard
- Core/DSP/Instruments/Snare/Snare.c/.h: P3 — Spc branch, transient guard
- Core/DSP/Instruments/Cymbal/CymbalVoice.c/.h: P3 — Spc branch, LP1 dispatch,
    Snp guard
- Core/DSP/Instruments/HiHat/HiHat.c/.h: P3 — Spc branch, LP1 dispatch,
    Snp guard
- Core/DSP/Instruments/{Drum,Snare,Cymbal,HiHat}/*Parameters.c/.h: P3 —
    ROW_SELECT_ONOFF_FIXED_SPECIAL, *_IDX_VOICE_CHAIN exported
- tools/dsp_test/: new laws and breaks for chorus, modulation, lfo, colloid,
    space, tetrakt, voice_space; stock_rows_check.py; space_cpu.py updated;
    colloid_cpu.py updated; tetrakt_cpu.py updated
- tools/plots/archive/stock_tables_s100.c: F3 — archived original tables

KNOWN ISSUES INTRODUCED:
- LTO: +1 instruction on SRR decimator (10→11), T+D transient read (14→15),
  mono send with stereo-input (40→41) — from P3 engine inlining changes;
  four fix attempts reverted
- CO-PWG intermittent failure (3/30 runs, same at HEAD) — not introduced by
  S101, pre-existing
- Noise oscillator +1 instruction from LTO in P2 step 2 (accepted; removed
  with the A5+E2 revert)

KNOWN ISSUES RESOLVED:
- B1: SD poll burst for trace flushes no longer holds core-level time
- B3: panel sampling no longer depends on main-loop pass length
- Widget 99 % on Bank 076 Scene 5 → 96–97 % (foreground fix) → ~89–92 %
  (with CPU reductions)
- Worst-case Scene mixer average now ≤ 144k cap (was estimated 167.6k before
  reductions)
- Flash headroom: 20,116 B → 80,088 B

NEXT SESSION RECOMMENDED GOAL:
- Device CPU test of P3 image (the Spc chain and LP1): §11 of
  S101_P3_IMPLEMENTATION.md
- Confirm the P2 revert savings (~−1.5k) on the device
- The Colloid final drive/tone decision (draft in DRAFT_COLLOID_DRIVE_SAVINGS.md)
- §A.9 worst-case Scene run with strict patches

BLOCKERS:
- P3 needs a device run (the CPU test of §11) before it can be accepted
- The Colloid two-loop form (CL1 follow-up) is the remaining Colloid lever

CRITICAL REMINDERS FOR NEXT SESSION:
- MIXER_PROBE_MAX must be set to 1 for the device run to get per-slot/section
  maxima
- The 12 LXR*.wav files must be in samples/ and Load:[Samples] run before
  transients work
- The reserve is pinned at 1,264 B — do not resize without checking every
  voice struct
- chn is not automatable — stored chn step automation is silently skipped
- afatfs_isFlushed() is read-only: it must never start a write
```

---

## 1. Session context

**Project:** LXR-02 firmware port (STM32F765VIH6).
**Branch:** `dev-ph7-alkaline`.
**Base commit:** `8476271a` ("delay tweaks", the S100 P2 commit).
**Session dates:** 2026-11-21 / 2026-11-22.

**Starting state:** flash 732,536 B (headroom 21,128 B). ITCM 15,432 B.
CPU widget 99 % on Bank 076 Scene 5 (the heaviest real Scene). The user
reported unresponsive buttons.

**Goal:** investigate the CPU load, reduce worst-case CPU to fit a cap,
reduce flash, and add the Spc voice chain spatializer.

---

## 2. Phase 1 — CPU investigation (S101_P1_CPU_INVESTIGATION.md)

### 2.1 The Scene

Bank 076 Scene 5 (`CollidSt`), the heaviest real Scene:
- 6 slots: `tkt` Tetrakt (4 layers, space), `drm` Drum (WFd chain), `alx`
  Advanced Alkaline (chorus on), `clx` Advanced Colloid (R-S chop, chorus
  on), `col` Colloid (pwm), `hat` HiHat (pwm, WFd chain).
- Effect: Delay. Bus compressor on.

### 2.2 Measured costs (device probe, playing)

| Quantity | Value |
|---|---|
| Mixer block average | 146,375 cycles (93.4 %) |
| Mixer worst block per window (median) | 163,874 (104.6 %) |
| Foreground share | ~6.6 % |
| Widget | 99 % |

**Per-slot costs (cycles/block):**

| Slot | Type | Total | S094 §21 share |
|---|---|---:|---:|
| 0 | `tkt` | 18,100 | 19,620 Basic |
| 1 | `drm` | 13,880 | 19,620 Basic |
| 2 | `alx` | 18,290 | 21,803 Advanced |
| 3 | `clx` | 19,970 (max 22,158) | 21,803 Advanced |
| 4 | `col` | 17,540 | 19,620 Basic |
| 5 | `hat` | 15,500 | 19,620 Basic |

**Per-section costs (cycles/block):**

| Section | Cycles | % |
|---|---:|---:|
| Control (itp, modNode, velocity, LFO dispatch) | 7,000 | 4.5 |
| effects_service() | 3,015 | 1.9 |
| Set-up (routing, clears, slot loop) | 2,504 | 1.6 |
| SRR decimators | 965 | 0.6 |
| Output / FX-send adds | 10,756–11,294 | 6.9–7.2 |
| Effect: Delay (bus convert, process, return) | 14,197 | 9.1 |
| Bus compressor | 4,611 | 2.9 |

**Chorus price:** Advanced Alkaline +2.3–2.7k/block (measured against the
same slot as Basic `alk`).

### 2.3 Root cause: unresponsive buttons

1. **1 ms busy SD poll per main-loop pass** (`AUTOSAVE_DRAIN_POLL_BUDGET_US`,
   S099 P3). Ran for AutoSave drains, Flush Finish, and both diagnostic trace
   flushes — unconditionally, for the full 1,000 µs.
2. **Panel sampled once per pass, debounce needs three equal samples.**
   At 20 ms passes, a press needed ~60 ms.
3. **AutoSave save while playing: 7–8.6 s** (~390 passes of ≥ 1 ms each).

### 2.4 Recommended items

| # | Change | Kind |
|---|---|---|
| B1 | Trace flushes off the busy poll unless a save is pending | foreground |
| B2 | Save poll only while both audio slots full | foreground |
| B3 | Panel scan after every render commit | foreground |
| D1 | Advanced Alkaline chorus at half rate | DSP |
| S1 | Per-slot/section probe maxima | DEV |

---

## 3. Phase 1 — Implementation (S101_P1_IMPLEMENTATION.md)

### 3.1 B1 — SD poll burst gating

**File:** `Core/Hardware/SD/filesystem.c`.

`filesystem_drainPollEligible()` (new, `filesystem.c:28958`): a switch on
`current_op`.
- **Drains** keep the full 1 ms burst.
- **Trace flushes** (`AUTOSAVE_TRACE_FLUSH`, `PATTERN_TRACE_FLUSH`) get the
  burst only while `filesystem_coreSavePending()` or
  `menu_loadSaveStorageWaiting()`.
- **Flush Finish** checks `afatfs_isFlushed()` before each poll and exits
  early.

**New AsyncFATFS predicate:** `afatfs_isFlushed()` in `asyncfatfs.c/.h`:
```c
return (bool)(afatfs.cacheDirtyEntries == 0 && !afatfs.cacheFlushInProgress);
```
Read-only. At least as strict as `afatfs_sync()`'s true result.

### 3.2 B3 — Panel scan after render commit

**File:** `Core/Hardware/timebase.c/.h`, `main.c`.

- `frontpanel_service_due` carries `FP_DUE_SCAN` (0x01) and `FP_DUE_SERVICE`
  (0x02). `TIM6_DAC_IRQHandler()` sets both every 2 ms.
- New `timebase_serviceFrontPanelInput()`: when `FP_DUE_SCAN` set, runs
  `dout_latch()`, `din_dout_exchange()`, jack detect, `encoder_tick()`.
- Called after each `audioCodec_commitRenderBuffer()` in
  `audio_check_and_render()`, outside the 32-frame loop.
- Endless pots stay on `FP_DUE_SERVICE` (main-loop cadence).
- Owed scans not served back to back (preserves debounce timing).

**Effect:** button chain sampled every ~2.2 ms instead of every ~20 ms.
Debounce back to 6–7 ms. Cost ~5 µs/scan, ~0.2 % CPU from foreground.

### 3.3 B2 — Not built

The save is already at its lower bound (~6 s) at 93 % load. B2 would
lengthen saves further past the 5 s design. After B3 the scan no longer
depends on pass length.

### 3.4 D1 — Half-rate Advanced Alkaline chorus

**File:** `Core/DSP/Instruments/Chorus/BbdChorus.c/.h`.

New `BBD_ALK_HALF_RATE` (default 1). Three new loops:
- `bbd_alkWH()` (write): pre pole at full rate, ring sample from pair mean,
  guard refresh. 17 instructions/pair.
- `bbd_alkTH()` (tap): one interpolated tap per pair, both post poles at
  full rate. 33 instructions/pair each side.
- `bbd_alkAH()` = write + left tap.

The split removes every stack spill (the one-loop form had ~12 stack
loads/stores from register pressure).

**Cost:** −12.0 instructions/sample, ~0.45–0.55k/block (~0.3 % CPU).

**Bit-identical:** verified on 20,000 random blocks comparing every output
sample and the whole ring. Taps read ≥ 32.5 ring samples back, so writing
first changes nothing.

**Sound:** the C3 (Colloid) half-rate trade: wet bandwidth limited to ~11 kHz,
BBD clip harmonics fold. Dry exact. At 6 kHz the wet is −2.46 dB vs full
rate (matches the Colloid's form).

**Laws:** CH-AHALF (new), CH-GUARD (extended for half-rate Alkaline),
CH-ALK (adapted: drive-0 ring law checks pair means at half rate, 16 kHz
law runs full-rate loops by name). Break `chorus_break_ahalf`: removes one
post pole, caught.

### 3.5 S1 — Probe maxima

**File:** `Core/DSPAudio/mixer.c`, `main.c`.

New arrays (84 B, `DEV_MODE_LOGGING` only):
- `mixer_probe_async_max[6]` (24 B): per-slot block-rate max.
- `mixer_probe_sync_max[6]` (24 B): per-slot render max.
- `mixer_probe_sec_max[7]` (28 B): per-section max.
- `mixer_probe_outside_sum` + `mixer_probe_outside_max` (8 B): outside mixer.

Each word packs `(running_sum << 16) | window_maximum`. `mixer_probeAdd()`
adds spans; `mixer_probeFold()` folds at block end. 15 new trace records
per window (31 total).

In `main.c`: `mixer_probeNow()` before `voiceControl_processPending()`,
`mixer_probeOutside(start)` after `seq_rampService()`.

### 3.6 P1 device results (SD_CARD_S101)

| | Before | After |
|---|---|---|
| Widget | 99 % | **96–97 %** |
| Mixer average | 146.4k | 146.8k (unchanged, B1/B3 change no DSP) |
| Worst pass/second (median) | 19.5–24 ms | **6.5 ms** |
| `filesystem_tick()` ≥ 1 ms | ~32,000 records | **none** |

### 3.7 P1 final image

| | Value |
|---|---|
| Flash | 733,548 B (headroom 20,116 B) |
| ITCM | 15,432 B |
| RAM | +84 B (S1, logging only) |

---

## 4. Flash reductions (S101_IMPLEMENTATION.md)

### 4.1 F1 — FS_OS=1 default

**File:** `Makefile`. `FS_OS ?= 0` → `FS_OS ?= 1`.

The filesystem (`Core/Hardware/SD/filesystem.c`) compiles at `-Os` by
default. `FS_OS_BUILD` keeps TIM3/MIDI-reachable helpers at `-O2`.
`make all FS_OS=0` builds the `-O2` filesystem. Needs `make clean`.

**Saving:** −36,896 B. Gates: `elf_p4_check` 85/85 exact, `elf_s099_check`
15/15 exact, mixer 59 hot loops equal.

### 4.2 F3 — Stock wave tables merged

**Files:** `Core/DSPAudio/wavetable.c/.h`, `Core/DSPAudio/Oscillator.c`,
`AlkalineVoice.c`, `ColloidVoice.c`.

`stockTableRows[31][1024]`: tri levels 0..10, rec levels 1..10, saw levels
1..10. `triTable`/`recTable`/`sawTable` are row-pointer macros.

**The rule:** a saw or rec read lifts octave 0 to 1 at the table choice.
Triangle and Alkaline square keep level 0.

**Lift sites:**
- `osc_calcWavetableFreqValue(osc, f, triCode)`: `tableOffset = (idx == 0 &&
  waveform != triCode) ? 1 : idx`.
- `osc_setFreq()`: three identical cases folded into `default:`.
- `alk_renderWav()`: lifts for Saw only.
- `col_oscControl()`: lifts for stock row when not `triTable`.
- PWM: `tableOffset ? tableOffset : 1` for Saw/Sqr reads.

**Archive:** `tools/plots/archive/stock_tables_s100.c`.
**Laws:** STOCK-ROWS (new, with break). AL-O adapted. CO-PWG 0 failures.

**Saving:** −4,096 B. ITCM: 15,424 B (−8 B from folding `osc_setFreq()`).

### 4.3 F4 — Transients to card

**Files:** `Core/DSPAudio/transientGenerator.c/.h` (changed),
`Core/DSPAudio/transientTables.c/.h` (deleted), `Core/Menu/MenuText.h`,
`Core/Menu/menu.c`, `SD_CARD/samples/LXR*.wav` (12 new files).

Twelve built-in transient tables (12 × 2,205 int8) moved to mono 16-bit
44.1 kHz WAV files (`value << 8`, bit-exact). `transient_calcClickBlock()`
removed. `TRANSIENT_USER_FIRST` = 2 (was `NUM_TRANSIENTS + 2` = 14).

**Behaviour:** stored transient values 2..13 now select installed samples
0..11. Needs `Load:[Samples]`. Three rows play louder (Drp +0.9 dB,
Hat +1.0 dB, Snr +2.3 dB — the gain law cannot attenuate). The read path
interpolates linearly (the built-in read was nearest-sample).

**Saving:** −26,460 B.

### 4.4 Flash totals

| | Before | After |
|---|---:|---:|
| Flash | 733,548 B | 666,700 B (−66,848 B) |
| ITCM | 15,432 B | 15,424 B |
| Headroom | 20,116 B | 86,964 B |

---

## 5. Phase 2 — CPU reductions plan (S101_P2_REDUCTIONS.md)

### 5.1 Target and cap

The cap is **144k cycles/block** (~92 % mixer, ~95 % widget). Set in
revision 3 by the user. No cap on Tetrakt or Colloid count.

### 5.2 Worst-case analysis

| Scene | Estimated mixer total |
|---|---:|
| 4 Tetrakts + 2 Advanced Colloids | ~148–152k (over 144k) |
| 4 Colloids + 2 Advanced Colloids | ~145–153k (over 144k) |
| Bank 076 Scene 5 (measured) | 146.4k |

The S094 §21 budget does not close on S101 measurements: the shared mixer
costs 28.9k (measured) vs the allotted 12,784 + 4,701.

### 5.3 Package system

- **P** (accepted, bit-exact): Q-C9, A1, A3, A5, E1, E2, E5, CL items, A2q,
  B1 sub-block.
- **Q** (P + A2q + B2): considered but B2 → A2q swap.
- **R** (P + B4 + E6): not built.

### 5.4 Items built then reverted

| Item | Reason |
|---|---|
| E5 (Delay two passes) | Bit-exact but +1.5k device regression — pipeline stalls in split loops |
| A3 (effects_service stagger) | Only −0.1k device (estimated −1.5k) — cost is in fixed part |
| A5 + E2 (send adds + float bus) | +0.6k device — float chains all on FPU pipe |
| CL1 (staggered oscillator control) | Cost more than saved — register pressure in one-loop form |
| CL3 (noise half-rate) | Reverted by user: "Put back CL3" — small saving for real sound change |

### 5.5 Items not built

| Item | Reason |
|---|---|
| CL2 (saturator without VDIV) | No polynomial meets S1 on \|z\| ≤ 3 |
| CL4 (oscillator control trim) | Needs CL1 two-loop form |
| CH1 (quarter-rate chorus rings) | Shortest delay 65 output samples = 16.25 ring samples, under guard rule minimum of 17 |

---

## 6. Phase 2 — Implementation (S101_P2_IMPLEMENTATION.md)

### 6.1 Q-C9: MIXER_PROBE_MAX

**File:** `config.h`, `Core/DSPAudio/mixer.c`.

New `#define MIXER_PROBE_MAX 0`. The S1 maxima arrays (76 B), the
`mixer_probeMaxWord()`/`mixer_probeFold()` helpers, and 15 trace records
are compiled only under the flag. The outside-mixer span stays always on.

**Saving:** −816 B flash, −76 B logging RAM.

### 6.2 A1: Slot control every other block

**Files:** `Core/DSPAudio/modulationNode.c/.h`,
`Core/DSP/Instruments/InstrumentManager.c/.h`, `Core/DSPAudio/lfo.c/.h`,
`Core/DSPAudio/mixer.c`.

New `modNode_controlBlock()` replaces the mixer's three calls. Behaviour:
- **Every block:** interpolation-slot accounting.
- **Every other block (OWED), or after FORCE:** full control — restores,
  velocity, LFO dispatch. All six slots same block. LFOs step owed blocks.
- **Block between:** only dirty velocity nodes and LFO sources re-applied
  at last value.

**State:** `modNode_ctlState` (1 B: velocity dirty bits 0..5, FORCE, OWED).
`instrumentManager_lfoDirty` (1 B: set when adapter base refreshed).

**Why all slots same block:** cross-slot LFO targets would flip between two
modulations at 689 Hz on even/odd; and an ordinary write without dirty bits
would flip modulation depth at 689 Hz.

New `lfo_stepBlock()`: steps the LFO's phase law without a full dispatch.
New `lfo_reapplyValue()`: re-applies `modTarget.lastVal` to both nodes and
adapters, no phase step.

**Device:** −3.0k (control 6.76k → 3.78k).
**RAM:** +2 B statics.
**Laws:** A1-CTL 1–4, LF6. 3 breaks caught.

### 6.3 E1: FX return per-block constants

**File:** `Core/DSPAudio/mixer.c`.

`mixer_addFxReturnToOutput()`: both ramps carry the 8,388,352 scale
(`lastKL/R`, `deltaKL/R`). `mixer_floatToMxScaled()` replaces
`mixer_floatToMx()`: same ±255 guard in the scaled domain.

**Sound:** ≤ 1 int16 LSB (8,388,352 is not a power of two). Law MX-E1,
break caught.

### 6.4 CL5: Colloid filter control every other block

**File:** `Core/DSP/Instruments/Colloid/ColloidVoice.c`.

New `col_svfControl2()`: same as `col_svfControl()` but ramps across two
blocks (`COL_SLEW2`). New `col_svfCarry()`: the block between moves the
ramp start by one block (`a += 32 da`).

Both filters run `col_svfControl2()` on the same block (the parity that
noise corners use), and both carry otherwise. CO-RTE fix: the first build
alternated them and failed CO-RTE (left one block behind right during
sweeps).

**Device:** −0.2 to −0.5k per Colloid-engine voice.
**RAM:** 0 (reuses `nPhase`).
**Law:** CO-SVF restated.

### 6.5 A2q: Tetrakt layer control one per block

**File:** `Core/DSP/Instruments/Tetrakt/TetraktVoice.c/.h`.

`TKT_CTL_BLOCKS 4`. Layer i runs `tkt_layerControl()` when
`(ctlPhase + i) % 4 == 0`, or at once for a trigger. The other blocks run
`tkt_layerCarry()`: exact per-block exponential `env ×= envMul` and tone
ramp carry.

New `TktLayer.envMul` (the decay's 1 − k). TetraktVoice 1,064 → 1,080 B
(inside 1,264 B reserve).

**Sound:** decay envelope unchanged (same exponential). Row changes reach a
layer at most 2.2 ms later.

**Device:** −1.2k per Tetrakt.
**Law:** TK-A2Q. Break caught.

### 6.6 B1 (sub-block): Tetrakt tone coefficients every 8 samples

**File:** `Core/DSP/Instruments/Tetrakt/TetraktVoice.c`.

`TKT_SUB_BLOCK 8`. The tone loop runs four sub-blocks; coefficients held at
each sub-block's centre value. Per-sample `a += da` removed.

**Saving:** −2.1 instructions/sample/layer, ~−0.6k per Tetrakt.
**Law:** TK-TONE restated (bound relaxed to 0.04). Break caught.

### 6.7 P2 device results (SD_CARD_S101_P2_2)

| Scene | Mixer average | % |
|---|---:|---:|
| Bank 076 Scene 5 | 140.4–143.7k | 89.6–91.7 % |
| 4 Tetrakts + 2 Advanced Colloids | 143.3k | 91.4 % |
| 4 Colloids + 2 Advanced Colloids | 140.9k | 89.9 % |
| Mixed (1–3 Tetrakts) | 143.4–144.3k | 91.5–92.1 % |

**Every measured Scene at or under 144k.** No underrun while playing.

### 6.8 P2 final image

| | Value |
|---|---|
| Flash | 668,532 B (+1,832 on baseline 666,700) |
| ITCM | 15,424 B (unchanged) |
| Statics | +2 B (A1) |
| TetraktVoice | 1,080 B (inside 1,264 B) |
| ColloidVoice | 1,220 B (inside 1,264 B) |
| Host suite | 95 breaks caught |

---

## 7. Phase 3 — Spc voice chain spatializer (S101_P3_BASIC_CHAIN_SPATIALIZER.md, S101_P3_IMPLEMENTATION.md)

### 7.1 Design

A third `chn` value (`VOICE_CHAIN_SPACE`, 2) on Drum, Snare, Cymbal, HiHat.
Budget ceiling: 18.6k (the Tetrakt as built), 1.0k under the 19,620 Basic
share.

**Signal flow per engine:**
- Drum: osc → ZDF → space (replaces transient + post-chain drive + SRR).
- Snare: noise → ZDF → space; tone → space (mix form).
- Cymbal/HiHat: mods → carrier → LP1/ZDF → space.

**Form E (Tetrakt's law):** both taps interpolated, 48 (one-input) / 54
(Snare mix) instructions/sample linked.

**Mirrored ring:** 2,176 + 32 mirror = one FxBuffer voice unit. Write
advances 32/block. Minimum tap 32 samples.

**Time law:** exponential `44 × (2174/44)^(v/127)`, 1.0–49.3 ms.
**Feedback:** bipolar ±0.97, stored 63 = 0.
**Spread:** 0–127, right tap clamped at VSPACE_TAP_MIN 32.

### 7.2 LP1 — Cymbal/HiHat TPT low-pass

Replaces the ZDF LP in every chain on Cymbal and HiHat. Labelled `LP` on
the panel, same list position.

**Per block:** `g = filter->g`, `R`, `k = 2R`, `a1 = 1/(1 + g(g + k))`,
`d = filter->drive / 32767`.

**Per sample:**
- Input cubic: `u − u³/27` (the ZDF input saturator's slope 1, limit 2).
- TPT step.
- Output cubic: `c(0.967 − 0.1340c²)` (corrected from proposal's 0.1384).

**Cost:** 29 + 3 instructions/sample, no division (ZDF was 101 + 3 with
3 VDIV). State in `filter->s1/s2`, cleared on type change.

**Laws:** LP1-RESP (frequency response within 3 % pass, 5 % stop of
analytic TPT × 0.967), LP1-STAB (q 0.02, drive 6.4, full-scale noise,
3,000 blocks, finite).

### 7.3 Five cells

| Row | Role | Short | Long |
|---|---|---|---|
| `transient_wave` | spread | `spr` | Spread |
| `transient_vol` | feedback | `fbk` | Feedback |
| `transient_freq` | time | `tim` | Time |
| `instrument_decimation` | tone | `spt` | Tone |
| `instrument_drive` | level | `spc` | Level |

Three on click sub-page, two on mix page (replacing `srt`/`drv`).

### 7.4 Parameter table changes

`ROW_SELECT_ONOFF_FIXED_SPECIAL` (new): `ROW_SELECT_ONOFF_SPECIAL` without
`INSTRUMENT_PARAM_FLAG_AUTOMATABLE`. Used for `voice_chain`.

Consequence: `chn` cannot be step-automated. Already-recorded steps
silently skipped.

`*_IDX_VOICE_CHAIN` exported in each `*Parameters.h`.

### 7.5 InstrumentManager changes

- `instrumentManager_space(slot)`: the drum-family `VoiceSpace`, or NULL.
- `instrumentManager_spaceBind(slot, want)`: acquire/release unit, bind/clear,
  update right block.
- `instrumentManager_unitsWanted()`: drum family returns 1 when chain is Spc.
- `instrumentManager_slotUsesSrr()`: for drum family,
  `rightBlock[slot] == 0` (has right block = Spc = no SRR).
- Writers: `IM_SPECIAL_TRANSIENT_FREQ` → `space.time`,
  `IM_SPECIAL_INSTRUMENT_DRIVE` → `space.level`,
  `INSTRUMENT_BIND_SLOT_DECIMATION` → `space.tone`, in every chain.
- `IM_SPECIAL_FILTER_TYPE`: on Cymbal/HiHat, `SVF_reset()` on LP↔non-LP
  change.
- Slot reserve pinned at `INSTRUMENT_RUNTIME_SLOT_BYTES 1264u`.

### 7.6 Engine changes

- Transient guards changed to `== VOICE_CHAIN_DEFAULT` (were implicit or
  `!= VOICE_CHAIN_WAVEFOLDER`).
- Cymbal/HiHat `Snp` guard: `chainType != VOICE_CHAIN_DEFAULT` (was
  `== WAVEFOLDER`). Under Spc, `transient_wave` byte is spread; 0 is valid.
- Each engine: `Spc` branch in sync render calls `voiceSpace_process()` or
  `voiceSpace_processMix()` (Snare) in place of post-chain drive and SRR.

### 7.7 LTO effects

`busComp_processBlock()` inlined into the mixer; `mixer_addVoiceInt16ToOutputAndFx()`
out of line. Three per-sample loops gained +1 instruction:
- SRR decimator: 10 → 11 (hold pointer reloaded).
- T+D transient read: 14 → 15 (one `mov`).
- Mono send with stereo-input: 40 → 41.

Four attempts to remove: busComp noinline, add function always_inline,
SRR as table read, noinline engine renders — all reverted (worse or no
effect).

### 7.8 Build results

**Files:** `voiceSpace.c/.h` (new), compiled `-Ofast -fno-lto`.

| | HEAD | P3 |
|---|---:|---:|
| Flash | 668,532 B | 673,576 B (+5,044 B) |
| ITCM | 15,424 B | 15,424 B |
| .bss | 422,480 B | 422,480 B |
| Headroom | 85,132 B | 80,088 B |

### 7.9 Host tests

11 laws pass (SP-RING, SP-TAP, SP-FB, SP-DC, SP-DRY, SP-GAIN, SP-MIN,
SP-MIX, SP-NOUNIT, LP1-RESP, LP1-STAB). 2 breaks caught (mirror removed,
spread-tap floor at 2).

CO-PWG: intermittent, 3/30 runs in this tree, 5/30 at HEAD. Pre-existing.

---

## 8. Items built then reverted — full details

### 8.1 E5 — Delay in two passes (bit-exact, +1.5k device regression)

`space_delayRun()` rewritten as two passes with 512 B stack (4 × 32
floats). Pass 1: heads, output, loop inputs. Pass 2: `space_loop()` chains.
Bit-identical (SP-E5: 0/320 blocks differ). Instructions: 211 → 201/frame
(−9.0). **Device:** +1.5k cycles — the split loops stalled where the single
loop overlapped loads with filter work.

### 8.2 A3 — effects_service stagger (−0.1k device)

Half the rows resolved per block (by index parity). BUFFER_DEPENDENT never
skipped. Estimated −1.5k, measured −0.1k (cost in fixed part). 2 B statics.

### 8.3 A5 + E2 — Send adds and float bus (+0.6k device)

A5: per-block `lastGain256`/`gain_delta256`, `fi` float count. Bit-exact
(law MX-A5). E2: float FX bus accumulation, `1/32767` send scale. Mono
send loop −8 instructions. **Device:** +0.6k — float load-add-store chains
all on FPU pipe; the original int bus split work between integer (saturating
adds) and FPU.

### 8.4 CL1 — Staggered oscillator control (cost more than saved)

One pair in three per block: the `alk_exp2f()` resync and stereo position.
Linked: a slot oscillator 209 (up from 193), between oscillator 196.
`col_oscControl()` per-block 352 → 431. Needed a two-loop form; reverted
completely.

### 8.5 CL3 — Noise half-rate (reverted by user decision)

Even-sample noise, held for odd. Saving −3.2/sample (~−0.15k/voice),
below the −0.3k estimate. Sound: noise band ended at 11 kHz. User: "Put
back CL3."

---

## 9. Measurements at end of session

### 9.1 Flash and memory

| Quantity | Value |
|---|---|
| Flash (image) | 673,576 B |
| Flash headroom | 80,088 B (of 753,664 B sector 1–6) |
| ITCM | 15,424 / 16,384 B (960 B free) |
| DTCM statics | 4,392 B |
| FXBUF margin | 3,776 B |
| `.bss` | 422,480 B |
| `runtime_slots` | 7,584 B (reserve pinned 1,264 B) |

### 9.2 Voice struct sizes

| Struct | Size (B) |
|---|---|
| DrumVoice | 712 (was 632; +80 from VoiceSpace) |
| SnareVoice | 532 |
| CymbalVoice | 588 |
| HiHatVoice | 600 |
| TetraktVoice | 1,080 (was 1,064; +16 from A2q envMul + ctlPhase) |
| ColloidVoice | 1,220 |
| AlkalineVoice | 640 |

### 9.3 CPU (device, P2 image)

| Scene | Mixer average | Widget |
|---|---:|---:|
| Bank 076 Scene 5 | 140.4–143.7k | ~89–92 % |
| 4 Tetrakts + 2 Adv. Colloids | 143.3k | ~91 % |
| 4 Colloids + 2 Adv. Colloids | 140.9k | ~90 % |

All ≤ 144k cap. P3 not yet device-tested.

### 9.4 Host suite

- 95 breaks caught (89 baseline + 6 new: `a1ctl1`, `a1ctl2`, `lfo3`,
  `col_e1`, `tkt_a2q`, `tkt_sub`).
- P3 adds 2 more breaks (mirror, spread-tap).
- Only pre-existing failures: `voice_control` 14, `alkaline` AL-OD0,
  `colloid` CO-PWG intermittent.

### 9.5 DSP instruction costs (linked image, instructions/sample)

| Tool | Baseline | As built |
|---|---:|---:|
| `colloid_cpu.py`, `pwm6-par` | 406.8 | 400.8 (CL5 −6.0) |
| `colloid_cpu.py`, `clx-pwm6-par` | 453.8 | 447.7 |
| `tetrakt_cpu.py`, steady | 366.9 | 329.9 (A2q + B1) |
| `space_cpu.py`, Delay | 234.5 | 234.5 (E5 reverted) |
| Space loop one-input | — | 48 |
| Space loop Snare | — | 54 |
| Cymbal/HiHat LP1 | — | 31, no VDIV |

---

## 10. Decisions taken

| Decision | Who | When |
|---|---|---|
| FS_OS=1 default | user | 2026-11-21 |
| Transients to card as LXR*.wav | user | 2026-11-21 |
| 144k cap, no type caps | user | 2026-11-21 |
| D1 half-rate Alkaline chorus: "absolutely" | user | 2026-11-21 |
| S1 probe: 84 B RAM approved | user | 2026-11-21 |
| Package P with A2q instead of B3 | user | 2026-11-22 |
| 512 B stack for E5 approved | user | 2026-11-22 |
| 2 B RAM for A1 approved | user | 2026-11-22 |
| Revert E5, A3, A5+E2 after device test | user | 2026-11-22 |
| Revert CL3: "Put back CL3" | user | 2026-11-22 |
| Spc decided revision 5 | user | 2026-11-22 |
| LP labelled LP (not LP1 on panel), same position | user | 2026-11-22 |
| chn not automatable | user | 2026-11-22 |

---

## 11. Open items for next session

1. **P3 device CPU test** (S101_P3_IMPLEMENTATION.md §11): flash image,
   dearest T+D Cymbal/HiHat (Step 0), Spc on all four (Step 3). Gate:
   every slot ≤ 18.6k. Set `MIXER_PROBE_MAX 1`.
2. **Confirm P2 revert savings** (~−1.5k from E5+A5+E2 out, E2 conversion
   loop back, A3 −0.1k back).
3. **Colloid final drive/tone decision:** draft in
   `DRAFT_COLLOID_DRIVE_SAVINGS.md` (−1.8 to −2.6k per voice, feature change).
4. **§A.9 worst-case Scene run** with strict patches (the proven worst).
5. **CL1 two-loop form** (the remaining Colloid lever, −0.3 to −0.5k/voice).
6. **CH1** if the guard can be redesigned (~−0.3k per Advanced Colloid).
7. **B3 (Tetrakt space half-rate):** still an option at ~−0.6k/Tetrakt.

---

## 12. Files changed (complete list)

### New files

| File | Purpose |
|---|---|
| `Core/DSPAudio/voiceSpace.c` | Spatializer: VoiceSpace, vs_block(), frame loop, LP1 |
| `Core/DSPAudio/voiceSpace.h` | VoiceSpace struct, declarations |
| `SD_CARD/samples/LXRClk.wav` through `LXRTom.wav` (12 files) | Built-in transients as card samples |
| `tools/plots/archive/stock_tables_s100.c` | Archived original stock wave tables |
| `tools/dsp_test/modules/voice_space.c` | Host laws SP-RING..LP1-STAB |
| `tools/dsp_test/stock_rows_check.py` | Law STOCK-ROWS |

### Deleted files

| File | Reason |
|---|---|
| `Core/DSPAudio/transientTables.c` | F4: tables moved to card |
| `Core/DSPAudio/transientTables.h` | F4: header for deleted tables |

### Changed files

| File | Changes |
|---|---|
| `Makefile` | FS_OS ?= 1; transientTables removed; voiceSpace.o added |
| `config.h` | MIXER_PROBE_MAX 0; comment corrections |
| `main.c` | B3 scan call; S1 outside-mixer probe |
| `Core/Hardware/timebase.c/.h` | B3 FP_DUE flags, timebase_serviceFrontPanelInput() |
| `Core/Hardware/SD/filesystem.c` | B1 filesystem_drainPollEligible(), burst gating |
| `Core/Hardware/SD/asyncfatfs.c/.h` | afatfs_isFlushed() |
| `Core/DSPAudio/mixer.c` | S1 probe maxima; Q-C9 guard; A1 modNode_controlBlock(); E1 return constants |
| `Core/DSPAudio/modulationNode.c/.h` | A1 modNode_controlBlock(), ctlState, dirty bits |
| `Core/DSP/Instruments/InstrumentManager.c/.h` | A1 lfoDirty; P3 spaceBind, unitsWanted, right block, writers, reserve |
| `Core/DSPAudio/lfo.c/.h` | A1 lfo_stepBlock(), lfo_reapplyValue() |
| `Core/DSPAudio/wavetable.c/.h` | F3 stockTableRows, row-pointer macros |
| `Core/DSPAudio/Oscillator.c` | F3 lift, case folding |
| `Core/DSP/Instruments/Alkaline/AlkalineVoice.c` | F3 saw lift |
| `Core/DSP/Instruments/Chorus/BbdChorus.c/.h` | D1 BBD_ALK_HALF_RATE, half-rate loops |
| `Core/DSP/Instruments/Colloid/ColloidVoice.c` | CL5 col_svfControl2/svfCarry; F3 stock lift |
| `Core/DSP/Instruments/Tetrakt/TetraktVoice.c/.h` | A2q TKT_CTL_BLOCKS, envMul, ctlPhase; B1 TKT_SUB_BLOCK |
| `Core/DSPAudio/transientGenerator.c/.h` | F4 click loop removed, TRANSIENT_USER_FIRST 2 |
| `Core/DSPAudio/voiceFold.h` | P3 VOICE_CHAIN_SPACE, COUNT 3 |
| `Core/DSP/Instruments/Drum/DrumVoice.c/.h` | P3 Spc branch, transient guard, VoiceSpace member |
| `Core/DSP/Instruments/Snare/Snare.c/.h` | P3 Spc branch, transient guard, VoiceSpace member |
| `Core/DSP/Instruments/Cymbal/CymbalVoice.c/.h` | P3 Spc/LP1, Snp guard, VoiceSpace member |
| `Core/DSP/Instruments/HiHat/HiHat.c/.h` | P3 Spc/LP1, Snp guard, VoiceSpace member |
| `Core/DSP/Instruments/{Drum,Snare,Cymbal,HiHat}/*Parameters.c/.h` | P3 ROW_SELECT_ONOFF_FIXED_SPECIAL, IDX_VOICE_CHAIN |
| `Core/Menu/menu.c` | F4 transient assert; P3 menu_spaceRole(), Spc cells |
| `Core/Menu/MenuText.h` | F4 transientNames; P3 voiceChainNames, Spc labels |
| `tools/dsp_test/Makefile` | chorus breaks, voice_space target, stock_rows, baseline paths |
| `tools/dsp_test/modules/chorus.c` | CH-AHALF, CH-GUARD extended, breaks |
| `tools/dsp_test/modules/modulation.c` | A1-CTL laws, breaks |
| `tools/dsp_test/modules/lfo.c` | LF6 law, break |
| `tools/dsp_test/modules/colloid.c` | CL5 CO-SVF restated, MX-E1, breaks |
| `tools/dsp_test/modules/tetrakt.c` | TK-A2Q, TK-TONE restated, breaks |
| `tools/dsp_test/modules/space.c` | (reverted to baseline after E5 revert) |
| `tools/dsp_test/modules/alkaline.c` | AL-O adapted for F3 lift |
| `tools/dsp_test/colloid_cpu.py` | CL5 cost accounting |
| `tools/dsp_test/tetrakt_cpu.py` | A2q steady line, B1 post_per_sample() |
| `tools/diagnostic_tools/decode_devlogs.py` | S1 new trace record codes |
| `Core/Bank/Scene/AutosaveTrace.h` | S1 record layout comment |

---

## 13. Behaviour changes (no migration, standing rule)

1. **Stored transient values 2..13** now select installed samples (not
   built-in clicks). Needs `Load:[Samples]`.
2. **Sample order on card** shifted by 12 for indices after `kick_01` (the
   LXR* files sort among the `l` names).
3. **Saw/rec below 16.35 Hz** read level 1 (was level 0; differs only by
   edge ripple).
4. **Cymbal/HiHat LP** is a TPT low-pass in every chain. Stored sounds
   play it.
5. **`chn` not automatable.** Stored `chn` step automation silently skipped.
6. **Out-of-range `voice_chain` byte** becomes `Spc` (was WFd).
7. **LFO/velocity targets** update at 689 Hz (was 1,378 Hz).
8. **Tetrakt layer row changes** step every 2.9 ms (was 0.73 ms).
9. **Tetrakt tone coefficients** step every 8 samples (sub-block centre).
10. **Colloid filter coefficient updates** every other block (0.73 ms later
    max, still ramped per sample).
11. **Advanced Alkaline chorus** wet bandwidth limited to ~11 kHz (half-rate).
12. **Drp, Hat, Snr transients** up to 2.3 dB louder (sample gain law cannot
    attenuate).
