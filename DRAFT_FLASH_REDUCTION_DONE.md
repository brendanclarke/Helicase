# DRAFT — Flash reduction

**Date:** 2026-12-04. **Branch:** `dev-ph8-generators`. **Base:** HEAD `bf362cf8` (source
identical to `6c1f6b6e`). **Status:** investigation, **not adopted**. No source, `config.h`
or Makefile in the tree was changed.

**Why:** three S108 plans need flash.
- `S108_P1_VOICE_INSTRUMENT_TWEAKS.md` ≈ 7.4 KB.
- `DRAFT_GENERATORS_EXPANSION.md` ≈ 10–11 KB.
- `DRAFT_POLYPHONIC_MODE.md` 5–8 KB.

Together that is ≈ 22–26 KB. Headroom is 18,024 B, and the 16 KiB warning
(`link_budget.py`) trips after 1,640 B of growth.

**Method:**
- Every figure marked *measured* comes from a full `make all` of a copy of the tree in a
  scratch folder, with one change each.
- The unchanged copy reproduced the tree's image exactly (735,640 B), so the method adds
  nothing of its own.
- **Loop identity:** `tools/dsp_test/elf_loopdump.py` over 85 DSP symbols (178 loops):
  `P4_OSC_SYMS`, `S099_SYMS`, the mixer, the Katran wrappers, `voiceSpace`, `crumpBit_runGrain`,
  `space_delayRun`. Each variant was compared with the unchanged build.
- **Cost tools:** `crumpbit_cpu.py --cap 184` and `katran_cpu.py` on each variant's ELF.
- **Estimates** are marked *est.*
- The scratch builds are not kept. Step 0 of any schedule re-measures in the tree.

---

## 0. Summary

| # | Item | Flash | Sound | CPU | Status |
|---|---|---:|---|---|---|
| L | Logging off (`DEV_MODE_LOGGING 0`), **quoted only, not done** | **−17,420 B** measured (and −16,956 B RAM) | none | mixer re-laid out (§2) | your call, later |
| L+ | … and `DEV_STALL_DETECTION 0` | −1,416 B more (−18,836 B in all) | none | as L | your call, later |
| T1 | `-Os` on the rest of the cold UI / storage set | **−41,812 B** measured | none | DSP loops exact, except 3 mixer loops 1 shorter and the CrumpBit worst unchanged (§3) | recommended, with the MIDI-path pin |
| T2 | T1 plus nine more UI / storage files | −62,008 B measured | none | **fails**: filter +3 / +5, CrumpBit 186.1 > 184 (§3.3) | not recommended |
| A | Alkaline square computed from two saw reads, no table | ≈ −22.1 KB *est.* (the table is 22,528 B) | close, not identical (§4) | under the PWM worst (§4.4) | your decision |
| M | Merge Cymbal and HiHat into `cht` | −5 … −7 KB *est.* (S101 draft) | identical by design | unchanged | needs the compatibility decision (§5) |
| S | Smaller items: libm replacements, the flash-image check | ≈ 2–3.5 KB *est.* | none | none | optional (§6) |

**Totals:**
- T1 + A + M ≈ **−69 … −71 KB**: headroom ≈ 87–89 KB, with logging still on.
- T1 + A alone ≈ −63 KB.
- Either covers the three S108 plans (≈ 26 KB at most) and stays above 16 KiB.
- Logging off later adds ≈ 17.4 KB.

---

## 1. Where the flash goes (measured, current image)

Symbols attributed to their source file. With LTO, a function is attributed to the file that
defines it, so inlined copies count where they land.

| Bytes | Source | Note |
|---:|---|---|
| 100,537 | `Core/Menu/menu.c` | `-O2` |
| 88,520 | `Core/Hardware/SD/filesystem.c` | already `-Os` (S101, `FS_OS=1`) |
| 65,538 | `Core/DSPAudio/wavetable.c` | `stockTableRows` 63,488 + `sine_table` 2,050 |
| 22,528 | `Alkaline/AlkalineSquareTable.c` | `alkSqrTable[11][1024]` |
| 22,492 | `Core/Sequencer/sequencer.c` | hot (TIM3) |
| 21,388 | CrumpBit (effect 13,570, tables 4,902, parameters 2,916) | |
| 20,082 | `Core/Hardware/frontPanel/buttonHandler.c` | |
| 16,254 | `InstrumentManager.c` | |
| 15,800 / 13,174 / 9,934 | Katran / Colloid / Tetrakt voices | `-fno-lto` |
| 14,848 | `main.c` | |
| 13,540 | `mixer.c` | hot |
| 12,758 | `asyncfatfs.c` | already `-Os` |
| 13,039 | Space effects (effect, parameters, kit, kit DSP) | |
| 5,698 / 3,818 | Cymbal / HiHat (voice and parameters) | plus their inlined renders in the mixer |
| 4,552 / 1,964 / 617 | libm / libgcc / libc_nano | |

---

## 2. Logging off — quoted, not done

**Measured:**

| Build | Flash used | Headroom | `.bss` (RAM) |
|---|---:|---:|---:|
| today (`DEV_MODE_LOGGING 1`, `DEV_STALL_DETECTION 1`) | 735,640 | 18,024 | 428,028 |
| `DEV_MODE_LOGGING 0` | 718,220 (**−17,420**) | 35,444 | 411,072 (**−16,956**) |
| also `DEV_STALL_DETECTION 0` | 716,804 (−18,836) | 36,860 | 410,996 (−17,032) |

**Where it comes from:**
- `filesystem.c` −8,670;
- `copyClearService.c` −2,450;
- `menu.c` −1,796;
- `BusCompressor.c` −1,696;
- the rest is spread over trace call sites (Pattern, Autosave, LiveRecord, `main.c`).

**What else changes:**
- **The mixer:** the release build is **not** loop-identical to the logging build.
  - Without the probe calls, LTO inlines `busComp_processBlock()` into
    `mixer_calcNextSampleBlock()` (its 71-instruction loop moves into the mixer) and re-lays
    two of the mixer's paths (new 112- and 117-instruction loops).
  - The CrumpBit and Katran costs are unchanged (CrumpBit worst 183.6; Katran 379.9).
  - Switching logging off therefore needs its own CPU gate on the device: the S101 cycle
    probe is itself logging-only, so it would be measured with the queue-free widget and a
    temporary probe build.
- **Stall detection** is not logging. Removing it means a stuck filesystem state machine is
  never aborted (see `config.h:114–135`). It saves little (1,416 B) and is the device's
  only guard after logging goes, so it should stay on even in a release.

Nothing here is applied. `config.h` still reads `DEV_MODE_LOGGING 1`.

---

## 3. `-Os` on the cold UI and storage sources

### 3.1 What exists

`Makefile:213–227` (S097 P2) compiles a list of cold sources at `-Os`:
- the FAT engine, sample install, the flash-image check, the splash screen;
- `filesystem.c` since S101 (`FS_OS=1`, −36,896 B).

**The rule for adding a file:** it never runs in an ISR, on the render path, or per MIDI
message, and every per-sample loop stays exact.

`COLD_LAST` (`Makefile:247–268`) already links the cold UI / storage objects last, so they
share LTO partitions only with each other.

### 3.2 T1: the rest of `COLD_LAST` (measured)

**Added to `OS_SRCS`:** `menu.c`, `menuEffects.c`, the four `CopyClear/*.c`,
`storageTypes.c`, `fat_standard.c`, `MidiLearn.c`.

**Flash:** 735,640 → **693,828 B (−41,812 B)**; headroom 59,836 B.

| Bytes | File | Note |
|---:|---|---|
| −43,288 | `menu.c` | |
| −4,494 | `buttonHandler.c` | not switched: inlined menu code |
| −4,372 | `storageTypes.c` | |
| −4,210 | `copyClearService.c` | |
| −4,014 | `copyOps.c` | |
| −2,888 | `MidiLearn.c` | |
| −2,250 | `clearOps.c` | |
| −1,430 | `menuEffects.c` | |
| **−1,016** | **`MidiIn.c`** | not switched: inlined menu code |
| −884 | `copyClearSession.c` | |
| −272 | `fat_standard.c` | |

**Loops** (178 in 85 symbols):

| Function | Change |
|---|---|
| `P4_OSC_SYMS`, `S099_SYMS`, Katran, `voiceSpace`, `space_delayRun`, `SVF_calcBlockZDF` | every loop exact |
| `mixer_calcNextSampleBlock` | three loops **one instruction shorter** (37 / 43 / 49 → 36 / 42 / 48); the others exact or renamed at the same length |
| `crumpBit_runGrain` | four loops 2 shorter (194–203 → 192–201), two loops 3 longer (293 / 317 → 296 / 320) |

**Cost tools:**

| Tool | Result |
|---|---|
| `crumpbit_cpu.py` worst (`grn`) | **183.6, unchanged** (engine 854 → 853 a block) |
| CrumpBit `dly` | 159.2 → 159.3 (+3 a block) |
| CrumpBit `pit` | 155.5 → 155.6 (+2 a block) |
| `katran_cpu.py` | 379.9, unchanged |

The CrumpBit slot is charged for its dearest sub-type (`grn`), which does not move. `dly`
and `pit` stay ≥ 24 below the cap. **This needs your reading of item 64** ("no per-sample
DSP cost may increase"): the slot's charge is unchanged, but two non-worst sub-types rise
by 0.1 (§10 Q2).

**Two conditions before adoption:**
1. **The MIDI path.** `MidiIn.c` shrinks, so menu functions inlined into `midiIn_dispatch()`
   changed. A MIDI write is a menu edit (`menu_commitTargetEdit()`), which runs per MIDI
   message. That breaks S097's per-message rule.
   - The fix is the S101 precedent: keep the per-message functions at `-O2` with an
     attribute, as `FS_HOT_O2` does in `filesystem.c`.
   - Which functions: `menu_commitTargetEdit()` and its callees, and MIDI Learn's lookup on
     receive. The schedule finds the set by call graph from `midiIn_dispatch()`.
   - Expected effect: a few hundred bytes back (*est.*).
2. **The front panel.** `buttonHandler.c` shrinks for the same reason. It runs in the main
   loop, not an ISR (TIM3 owns only `seq_tick()`, the realtime MIDI and the trigger jacks),
   so it is allowed. The device check is that menu repaint, encoder feel and Load / Save
   pages are unchanged.

### 3.3 Tried and rejected

- **T2: T1 plus nine more files** (`buttonHandler.c`, `presetManager.c`, `Autosave.c`,
  `SceneData.c`, `PatternStackService.c`, `MenuLabels.c`, `ledHandler.c`, `BankData.c`).
  −62,008 B, but:
  - `SVF_calcBlockZDF` loops 38 / 39 → 41 / 44;
  - the mixer re-laid out;
  - `osc_wtbPlanBlock` changed;
  - CrumpBit 186.1 > 184.

  These files are outside `COLD_LAST`, so they move the partition cuts through the DSP
  objects: S097 P0 §3's finding, again.
- **CrumpBit outside LTO** (`-fno-lto`, to settle its grain loops under T1). Every other
  loop is then exact against T1. But CrumpBit's own code changes: `grn` 185.3 > 184 on its
  own, +440 B. Rejected.

### 3.4 Gates for T1

**Already checked on the scratch T1 build:**

| What | Result |
|---|---|
| 178 DSP loops in 85 symbols | exact, or 1 shorter (mixer) / CrumpBit worst unchanged (§3.2) |
| 14 interrupt handlers | 13 have the same code apart from addresses: TIM3, TIM7, SysTick, USART3, USB, the encoder EXTIs, TIM1. `TIM6_DAC_IRQHandler` is a register swap, 23 → 22 instructions. Same callees in all 14. |
| `audio_check_and_render()` | 1,535 → 1,533 instructions |
| `seq_processSchedulerTick()` | 2,156 → 2,159 instructions (body, not path) |
| `midiIn_dispatch()` | **1,177 → 977**: the MIDI path changes, hence condition 1 above |

**Not yet checked, and still needed:**
- `elf_p4_check`, `elf_s099_check`;
- `crumpbit_cpu_check` (cap 184), `katran_cpu.py` ≤ 380;
- the mixer hot loops (`elf_hotloops.py`) and the inlined-set diff;
- `control_cost.py` on the Drum's dearest path (LTO, not measured here);
- device: menu and Load / Save feel, a MIDI CC flood (the pinned path), the `cpu` widget on
  the two-Advanced Scenes;
- **device, the main-loop span:**
  - the risk: `-Os` code runs slower, and the menu shares the main loop with the audio
    render (2-slot queue, ≈ 96–97 % busy while playing);
  - the test: the logging build's outside-mixer span records (trace codes `6 | 24 << 3`,
    `6 | 25 << 3`) over a session of heavy menu use while playing, before and after;
  - the gate: the worst span is no longer, or it stays inside the queue's margin, with no
    audio underrun.
- **Precedent:** `filesystem.c` (88 KB of asynchronous state machines, a riskier file than
  the menu) has run at `-Os` on the device since S101 without a fault traced to it.

---

## 4. The Alkaline square without a table (your question)

### 4.1 What the table is

`alkSqrTable[11][1024]` (22,528 B, generated by `tools/alkaline/gen_alk_tables.py` from
`alk_constants.json` `square_levels`) holds the TB-303 square as one cycle per octave:
- levels 0–6 are the SPICE cycles of Q8's collector at each octave's centre;
- levels 7–10 reuse level 6, band-limited further.

Each row carries that octave's duty (57.7 % → 20.5 %), level and tilt. Only `typ wav` Sqr
reads it (`alk_renderWav()`, `AlkalineVoice.c:581`).

**`typ pwm` Sqr is already computed:** the difference of two saw reads (fused mode 3,
`DiodeLadder_renderB2OscPwm()`), a flat pulse scaled ×1.40 (`ALK_PWM_SQR_SCALE_V`).

### 4.2 Why not a high-pass on the saw

- **A high-pass of a saw is still a saw:** the ramps bend toward the axis between resets,
  so it never gets the square's two flat levels and two edges.
- **A square is the difference of two saws half a period apart.** At other offsets it is a
  pulse of that width. That is what the PWM D form already computes, band-limited, because
  each read is a band-limited saw row.
- **A high-pass after the pulse** (the 303's AC-coupled sag) was fitted too (§4.3). It fits
  the SPICE cycles **worse** than a linear tilt at every octave. The 303 square's top slopes
  the other way from a high-pass's droop.

### 4.3 The fit (measured on the SPICE cycles)

**Model:** `y = wA · saw(φ) + wB · saw(φ − d) + c`.
- Unequal weights `wA ≠ −wB` add a ramp to the pulse: the tilt.
- `d` is the duty.
- `c` is the 303's DC.

The best fit for each octave:

| Level (centre) | Duty | Tilt (`wA + wB`) | Harmonics 1–5, dB vs SPICE | Mean / max over 40 harmonics |
|---|---:|---:|---|---|
| 0 (23 Hz) | 0.58 | −0.92 | −0.25 +0.96 −0.02 +0.36 +0.65 | 1.2 / 3.3 dB |
| 1 (46 Hz) | 0.44 | −0.63 | −0.17 −0.80 +0.37 +0.02 +0.41 | 2.0 / 9.7 dB |
| 2 (92 Hz) | 0.32 | −0.37 | −0.16 −0.31 **−3.44** +0.48 +0.31 | 2.4 / 12.8 dB |
| 3 (185 Hz) | 0.27 | −0.11 | −0.15 −0.14 −0.15 −0.06 +0.01 | 2.4 / 25.9 dB |
| 4 (370 Hz) | 0.24 | −0.12 | −0.14 −0.11 −0.06 +0.60 −0.09 | 1.5 / 9.8 dB |
| 5 (740 Hz) | 0.22 | −0.14 | −0.16 −0.12 −0.04 +0.26 −0.39 | 2.1 / 14.4 dB |
| 6 (1,480 Hz) | 0.21 | −0.15 | −0.18 −0.15 −0.09 +0.04 −0.87 | 2.3 / 26.2 dB |

**Figures** (rows 1, 3, 5). Each stored firmware row is fitted with the firmware's own
band-limited saw row (`sawTable`, two reads, two weights, an offset), read from
`build/lxr02.elf`:
- [`DRAFT_FLASH_REDUCTION_alksqr_waveform.png`](DRAFT_FLASH_REDUCTION_alksqr_waveform.png):
  one cycle, stored against computed. The residual is 12.7 / 7.8 / 4.8 % of RMS.
- [`DRAFT_FLASH_REDUCTION_alksqr_harmonics.png`](DRAFT_FLASH_REDUCTION_alksqr_harmonics.png):
  harmonics 1–40 and their difference. The mean |difference| over harmonics 1–10 is 0.75 /
  0.16 / 0.85 dB.

The low row's stored high segment rises along a curve (a charging shape), which a linear
tilt only approximates. A one-pole low-pass on the pulse at a pitch-tracking corner might
follow it. That is untested and ≈ +3–4 a sample, which takes the estimate to 261.5–263.5:
at or just over the PWM worst (262.8), so it would need measuring first.

**Reading it:**
- **The low harmonics** that set the timbre into the ladder match within ≈ 0.5 dB. The one
  exception is level 2's third harmonic (−3.4 dB): at a duty of 0.32 it sits beside the
  pulse's spectral null, so a small duty error moves it a lot.
- **The large maxima** are at harmonics 25–39, where the SPICE cycle's rounded edges move
  the pulse's notches. The ladder low-passes that region in nearly every patch.
- **The waveform residual** is 9–13 % of RMS (−18 to −21 dB).
- **A fit with the tilt as a one-pole high-pass** gave 10–51 % (worse).

**One gain over the table:** the table steps duty, level and tilt once an octave, so a
slide across an octave edge switches rows. A computed square moves them continuously with
the pitch, as the 303's transistor does.

### 4.4 CPU

| Configuration | Per sample | Source |
|---|---:|---|
| `wav` Saw / Sqr / Tri (table read, with tone) | 263.7 (the Alkaline's worst) | `ALKALINE_MODULE_REFERENCE.md` §7 |
| `pwm` Saw / Sqr / Tri (mode 3, two saw reads) | 256.6 | same |
| `pwm` R-S (mode 5), **the PWM worst** | 262.8 | same |
| **computed Sqr** = mode 3 + unequal weights (+1 multiply-subtract) + DC (+1 add, or folded into the ladder's input offset) + per-block duty / weight / level from three 8-point tables in log₂ f (≈ 25–30 a block, ≈ +0.9) | **≈ 258.5–259.5** *est.* | this draft |

That is under the PWM worst (262.8) and under the Alkaline's worst (263.7), so the slot's
charge does not move.

**Structure:**
- `wav` Sqr calls the mode-3 render directly from the type dispatch, not through
  `alk_renderWav()`. S093 P8 measured the shared-dispatch form at 216 against 214, so
  `alk_renderWav()` keeps only Saw / Tri and stays at 214.
- The loop is a copy of mode 3 with the two weights, or mode 3 itself if its weights are
  already separate multiplies. The schedule checks this in `DiodeLadder.c`.

### 4.5 Flash

| Item | Bytes |
|---|---:|
| `alkSqrTable` removed | −22,528 |
| three 8-point float tables (duty, tilt, level / DC), generated from `alk_constants.json` by `gen_alk_tables.py` | +96 |
| control code | ≈ +300 *est.* |
| **Net** | **≈ −22.1 KB** *est.* |

### 4.6 What it costs you

- **The `wav` Sqr sound changes** (class S4): close in the low harmonics, not bit-identical.
  Every patch using it changes slightly. The `pwm` Sqr is untouched.
- **Gates:**
  - **host law AL-SQ:** for each octave centre, harmonics 1–10 of the computed square within
    ±1 dB of the table's row, except near a duty null (|level| < −30 dB);
  - a slide across octave edges shows no row switch;
  - the per-sample count ≤ 262.8 (`control_cost.py`, linked ELF);
  - **your ear** on the 303 patches, against a build with the table (A/B).
- **If the ear says no:** the table comes back from `gen_alk_tables.py` unchanged; nothing
  is lost.
- **A half-way variant** (table for levels 0–2, computed above) is **not** recommended. It
  saves ≈ 16 KB, but a slide through 185 Hz would switch between two different
  oscillators.

---

## 5. Merge Cymbal and HiHat (`knowledge_files/drafts/DRAFT_HIHAT_CYMBAL_MERGE.md`)

**From that draft (S101), re-checked for size today:**
- **What they share:** the two types run the same loops. They differ in seven places
  (D1–D7: repeat row, open decay, carrier gain, fold gains, modulator reset at a hit,
  note-off track, struct layout). One `chr cym/hat` row reproduces both bit for bit.
- **Flash today:**
  - Cymbal 2,824 + 994 B (voice, parameters);
  - HiHat 2,880 + 994 B;
  - plus one inlined sync render each in the mixer;
  - plus the `case CYM` / `case HAT` code (52 references in `InstrumentManager.*`).

  The draft's estimate stands at **−5 to −7 KB**; its step 1 measures it.
- **The obstacle is storage, not code:**
  - 84 `.cym` / `.hat` files and every Kit / Scene / Bank file naming `cym` / `hat` stop
    loading (1,197 at S101), under the no-compatibility rule;
  - its Q-M5 asks for re-creating them or a one-off converter waiver.
- **Recommendation:** only if T1 + A are not enough, or if you want the merge for itself.
  On flash alone it is the most work for the least gain here.

---

## 6. Smaller items

| Item | Saving | Notes |
|---|---:|---|
| `sinf` / `cosf` → an in-house sine (the 1,024-point `sine_table`, or a polynomial) at the four call sites | ≈ 1.5–2.5 KB *est.* | Callers: `filesystem_installFrames()` (install), `space_bandLaw()` and `space_writeParam()` (Space control). Removing both also drops `sincosf_data`, `__rem_pio2f` and the double add / sub that `sinf` pulls in through `__aeabi_l2d` (`_arm_addsubdf3`, ≈ 0.6–1.9 KB). Control rate, so 0 a sample. Space's law must stay bit-close (its host laws). |
| `powf` → `exp2f(y × log2f(x))` (both already linked) | ≈ 0.8 KB *est.* | Callers: `main()`, `crumpBit_uiFormatValue3()`. Display and boot only. |
| `atan2f` (`endlessPots`) → a small polynomial | ≈ 0.7 KB *est.* | Main loop; the pot law must not change (`MENU_UI_SPEC.md` §7). |
| The flash-image check (`flashImage.c`, D-C1 open) | 572 B measured | Your standing open item: keep or remove. |
| Duplicate table rows | 0 | Checked byte for byte: no two of the 31 stock rows or 11 square rows are equal. Level 10 is reachable (pitch modulation reaches ≥ 16.7 kHz). |

---

## 7. Considered and not proposed

- **Stock waves into sample flash, generated at install:** a recorded failed approach (S086
  P2). The 63,488 B `stockTableRows` stays.
- **`-Os` on every source:** S097 P0 measured −135 KB, but it moves DSP loops. T2 (§3.3)
  shows the same at a smaller scale.
- **Retiring or slimming CrumpBit** (21,388 B with its tables and parameters, beside the
  Space group's Delay / Reverb / Echo): a feature decision, not an optimisation. Listed so
  the number is known (§10 Q5).
- **ITCM:** not flash; untouched.

---

## 8. Order of work

| Step | Work | Gate |
|---|---|---|
| 0 | Re-measure in the tree: `link_budget.py`, the 85-symbol loop dump, `crumpbit_cpu.py`, `katran_cpu.py`, `control_cost.py` (Drum), recorded in `tools/dsp_test/baselines/<session>/` | today's figures reproduce |
| 1 | T1: `OS_SRCS += …`; the MIDI-path functions pinned at `-O2`; the `Makefile` comments updated | §3.4; flash ≈ −41 KB |
| 2 | A: computed `wav` Sqr; the square table removed; `gen_alk_tables.py` writes the three small tables | §4.6 (AL-SQ, ≤ 262.8, your ear) |
| 3 | S items you choose | each item's own law; 0 loops moved |
| 4 | M, only if wanted | the merge draft's §8 |
| later | L (logging off) when you call a release | §2's device CPU gate |

---

## 9. Statements this would make out of date (for you)

No step edits `MEMORY.md` or `knowledge_files/` (S093 rule).
- **`MEMORY.md` flash headroom bullet:** still the S106 figure (21,884 B); S107 already moved
  it to 18,024 B.
- **`MEMORY.md` Toolchain:** "Cold boot / install / FAT files in `OS_SRCS` compile at `-Os`"
  (T1 adds the UI files).
- **`MEMORY.md` Alkaline bullet** ("`alkSqrTable[octave]` for `alk_wave` 1") and
  `ALKALINE_MODULE_REFERENCE.md` §3.1 / §7 (A).
- **`STORAGE_SRAM_MANIFEST.md`:** if logging goes off, the logging-only RAM lines.

---

## 10. Questions

| # | Question | Recommendation |
|---|---|---|
| Q1 | Adopt T1 (−41.8 KB, no sound change) with the per-MIDI-message functions pinned at `-O2`? | yes, first |
| Q2 | Under T1, CrumpBit's worst sub-type is unchanged (183.6) but `dly` / `pit` rise 0.1 a sample from per-block code. Does item 64 read per slot (the dearest sub-type, unchanged) or per sub-type? | per slot, as the constant-CPU rule charges it |
| Q3 | Replace the `wav` Sqr table with the computed square (≈ −22 KB, close but not identical, under the PWM worst), subject to your A/B by ear? | yes, try it; keep the generator so the table can return |
| Q4 | The 16 KiB warning: measured on the logging build (as today) or the release build? Logging off is worth 17.4 KB, so the answer changes how much room S108 has. | the logging build until you switch logging off for good; the release figure recorded beside it |
| Q5 | CrumpBit: keep all 24 rows, slim it, or retire it now that the Space group exists? (21.4 KB) | keep; only if T1 + A fall short |
| Q6 | Cymbal / HiHat merge for flash (−5 … −7 KB, needs the storage decision Q-M5)? | not for flash; only if you want it for itself |
