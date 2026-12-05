# S108 P0 — `-Os` on the cold UI / storage sources: code dive and implementation schedule

**Date:** 2026-12-04. **Branch:** `dev-ph8-generators`. **Base:** HEAD `bf362cf8`. Its source is
identical to `6c1f6b6e`, and every line number below is for it.

**Status:** schedule, **not applied**. No file in the tree was changed by this work.

**Supersedes:** §3 of `DRAFT_FLASH_REDUCTION.md` (the T1 tier). That section assumed the
MIDI-path functions could be kept at `-O2` with per-function pins. Measured here, those pins
move DSP loops (§1.4), so this schedule has none.

**Request (user, 2026-12-04):** "let's try just the -Os only, write that code dive and
detailed implementation schedule … Include every place the code must change … each
scheduled change accompanied by a detailed comment-block description."

**Method:**
- **Builds:** every figure marked *measured* comes from a full `make all` of a copy of the
  tree in a scratch folder, with exactly the change described. Nothing was edited in the
  tree.
- **Calibration:** the unchanged copy reproduces today's image byte for byte (735,640 B).
- **Tools:** `tools/dsp_test/elf_loopdump.py`, `elf_blockpath.py`, `elf_looppath.py`,
  `crumpbit_cpu.py`, `katran_cpu.py`, `space_cpu.py`, `tools/diagnostic_tools/link_budget.py`.
- **Call graphs:** from `arm-none-eabi-objdump -d` (direct `bl` / `b` targets; the
  address-taken functions were checked separately, §1.3).

**Binding rules that apply** (`MEMORY.md`):
- the CPU ceiling (S089 P2): no per-sample DSP cost may increase without an equal measured
  saving; per-block work counts as (control + entry/exit) / 32 (S093);
- the S097 `-Os` rule (`Makefile:213–221`): only sources that never run in an ISR, on the
  render path or per MIDI message; every per-sample loop exact;
- any new RAM needs your sign-off (logging-only RAM included);
- a logging build must behave like a release build for core functions (S099 P3 §0);
- every code change carries an adjacent comment block; comments never cite schedule step
  or decision IDs.

The S093 edit rule applies: no step here edits `MEMORY.md` or `knowledge_files/`. §6 lists
what goes out of date, for you.

---

## 0. Summary

| | |
|---|---|
| **What changes** | Nine cold UI / storage sources compile at `-Os`, inside LTO as today, behind a `UI_OS` switch (default on): `menu.c`, `menuEffects.c`, the four `CopyClear/*.c`, `storageTypes.c`, `fat_standard.c`, `MidiLearn.c`. |
| **Flash** | 735,640 → **693,828 B** (**−41,812 B**; headroom 18,024 → 59,836 B), measured. |
| **Rollback** | `make clean && make all UI_OS=0` gives today's image **byte for byte** (measured). |
| **DSP loops** | 178 gated loops in 87 symbols: 157 exact, 9 renamed (same length), 12 changed. The changes are three mixer loops **one instruction shorter** (entry code; the per-sample body is identical) and the CrumpBit grain function's loops re-laid out. |
| **Effect / voice costs** | CrumpBit worst (`grn`) **183.6, unchanged** (cap 184); `dly` +0.1, `pit` +0.06 a frame (per-block code). Katran 379.9, unchanged. Space `dly` / `rvb` / `ech` unchanged. |
| **Engine per-block paths** | Every voice's async path unchanged (Drum, Snare, Cymbal, HiHat, Alkaline, Colloid, Tetrakt, Katran). `Snare_triggerVoice` +20 on its longest path (per trigger, register allocation). |
| **Interrupts** | Every handler unchanged, except TIM6 one shorter. `seq_processSchedulerTick` (TIM3's work) +1. |
| **The real risk** | The menu repaint and the MIDI-edit functions run at `-Os`. They are reachable from TIM3 (Follow Scene change), from the render loop's front-panel service, and per MIDI message (§1.3). Static path counts go both ways (§1.6), so only the device can settle it. |
| **Device gate** | An optional TIM3 timing probe (logging builds only, +4 B RAM, +48 B flash) records TIM3's longest execution. The schedule compares images with and without `-Os` (§3, step 3). |
| **Code changes** | Makefile (3), test Makefile (2). The optional probe adds `sequencerTimer.c/.h`, `mixer.c`, `AutosaveTrace.h` (comment) and `decode_devlogs.py`. **No change to any of the nine sources.** |
| **Decisions needed** | §5: D1 (accept `-Os` on those hot paths, gated by the device), D2 (CrumpBit `dly` / `pit`), D3 (`Snare_triggerVoice`, scheduler +1), D4 (probe RAM), D5 (device thresholds). |

---

## 1. Code dive (measured)

### 1.1 Where `-Os` applies today

| Lines | What |
|---|---|
| `Makefile:213–227` | The S097 rule and `OS_SRCS`: `asyncfatfs.c`, `SampleInstall.c`, `sampleFlash.c`, `flashImage.c`, `SplashAnimation.c` |
| `Makefile:229–243` | `FS_OS ?= 1`: `filesystem.c` joins `OS_SRCS`, with `-DFS_OS_BUILD` (its six `FS_HOT_O2` functions stay `-O2`) |
| `Makefile:245–268` | `COLD_LAST`: the cold UI / storage objects linked after the DSP objects (so they share LTO partitions only with each other). The nine files of this schedule are all in it. |
| `Makefile:455` | `$(patsubst %.c,$(BUILD)/%.o,$(OS_SRCS)): CFLAGS += -Os` (a target-specific append, so `OS_SRCS` must be complete before this line is read) |

`-Os` is kept per function through LTO (S097 P0 §4). A function compiled at `-Os` is
optimised for size wherever LTO places it.

### 1.2 The nine sources (measured, `UI_OS=1` against today)

| Bytes | File | Note |
|---:|---|---|
| −43,288 | `Core/Menu/menu.c` | |
| −4,494 | `Core/Hardware/frontPanel/buttonHandler.c` | not switched: menu code LTO had inlined into it |
| −4,372 | `Core/Hardware/SD/storageTypes.c` | |
| −4,210 | `Core/Menu/CopyClear/copyClearService.c` | |
| −4,014 | `Core/Menu/CopyClear/copyOps.c` | |
| −2,888 | `Core/MIDI/MidiLearn.c` | |
| −2,250 | `Core/Menu/CopyClear/clearOps.c` | |
| −1,430 | `Core/Menu/menuEffects.c` | |
| −1,016 | `Core/MIDI/MidiIn.c` | not switched: menu code inlined into `midiIn_dispatch()` |
| −884 | `Core/Menu/CopyClear/copyClearSession.c` | |
| −272 | `Core/Hardware/SD/asyncfatfs/fat_standard.c` | |
| **−41,462** | **attributed in all** | (plus −350 B of literal pools and alignment, to the measured −41,812) |

### 1.3 Hot-path reachability (why S097 left `menu.c` at `-O2`)

**Roots:** every interrupt handler (TIM3, TIM7, TIM6, TIM1, SysTick, USART3, OTG_FS,
EXTI4, EXTI9_5, DMA1 streams 4 / 7), the render function `audio_check_and_render()` (with
`voiceControl_processPending()` and `seq_rampService()` inlined in it),
`mixer_calcNextSampleBlock()`, and `midiIn_dispatch()`.

**Closure in the `-Os` build:** 98 functions in the nine files (11,130 instructions; listed
in Appendix A). The three paths in, each traced in the ELF:

| Root | Path into the menu |
|---|---|
| TIM3 | `TIM3_IRQHandler → seq_processSchedulerTick → seq_handleMasterBoundary → led_notifyPatternChanged → menu_setShownPattern → menu_repaint → menu_repaintGeneric` (Follow mode: `ledHandler.c:1762–1774`, called from `sequencer.c:3231` and `:5985`) |
| render | `audio_check_and_render → timebase_serviceFrontPanelInput → menu_repaint` |
| MIDI | `midiIn_dispatch → menu_perfSceneChangeExecute → menu_repaintAll → menu_repaint`; `midiIn_dispatch → menu_commitTargetEdit → menu_clampCellValue`; `midiIn_dispatch → menu_commitGlobalMorphFromMidi → menu_cellCommitValueEx → menu_parseGlobalParam`; `midiLearn_applySource` |

**Pointers:** the address-taken functions in the nine files (9, found by scanning the image
for `function | 1` words) are all filesystem completion callbacks (`menu_*Complete`,
`menu_*Loaded`, `ccSvc_namesWritten`), run by `filesystem_tick()` in the main loop. None is
on a hot path.

**The `CopyClear` files** are reachable only from `main()` (the main loop), not from any
hot root.

### 1.4 Routes measured, and why this schedule takes the plain one

| Route | Flash | DSP result | Verdict |
|---|---:|---|---|
| **A: `-Os` in LTO, no pins** (this schedule) | **693,828** | loops: 157 exact, mixer 3 × −1, CrumpBit re-laid out with worst unchanged (183.6); every voice async path unchanged | **taken** |
| A + 98 `__attribute__((optimize("O2")))` pins on the hot closure, iterated to its fixed point (146 pins) | 705,584 | `SVF_calcBlockZDF` loops 38 / 39 → **41 / 44** (per sample); CrumpBit `grn` **186.1 > 184**; `osc_wtbPlanBlock` changed | rejected |
| T2: A plus `buttonHandler.c`, `presetManager.c`, `Autosave.c`, `SceneData.c`, `PatternStackService.c`, `MenuLabels.c`, `ledHandler.c`, `BankData.c` | 673,632 | SVF 41 / 44; CrumpBit 186.1 | rejected |
| A with CrumpBit outside LTO (`-fno-lto`) | 694,704 | CrumpBit `grn` **185.3** | rejected |
| One LTO partition (`-flto-partition=one`), today's sources | 736,964 | CrumpBit **184.6**; sine ring / sync loops +1 | rejected (decouples cold code, but is itself a DSP change) |
| B: the nine files **outside LTO** (`-fno-lto`), `-Os`, 172 pins (fixed point) | 710,276 | `-Os` and pins exactly DSP-neutral against the same files at `-O2` outside LTO; but leaving LTO costs CrumpBit `grn` **186.1**, `Drum_calcVoiceAsync` +7 a block (65 → 72), TIM3 path +3 | rejected |
| B with CrumpBit also outside LTO, plus a branch hint on its two grain wraps | 710,148 | CrumpBit **181.8** (better); `SVF_calcBlockZDF` 38 / 39 → **41 / 44** | rejected |
| B with `optimize("no-if-conversion")` on `crumpBit_runGrain()` | 710,460 | CrumpBit `grn` 186.4 | rejected |

**What the table shows:**
- **CrumpBit's grain loop** (`CrumpBitEffect.c:2164–2167`, the two position wraps
  `pos -= (pos >= lim) ? wrap : 0`) compiles either as branches (longest path 114) or as
  IT-predicated loads and subtracts (116). Which one depends on the LTO partition it shares.
  S095 P1 raised the CrumpBit cap from 181 to 184 for the same "LTO re-layout".
- **Optimise attributes block inlining.** Per-function `optimize("O2")` pins do not
  reproduce `-O2`: GCC does not inline across functions carrying optimise attributes.
  Measured in route B, only 66 of 129 pinned bodies matched a true `-O2` compile
  (`copyClear_formatMenu` 779 → 72 instructions, plus calls).
- **Route A** is the only configuration whose DSP and engine paths are unchanged against
  today, except the items in §1.5.

### 1.5 Route A: every gate (measured)

**Loops** (`elf_loopdump.py --compare`, the 87-symbol set of §2.2 C5):
`elf_loops: 178 baseline loops, 157 exact, 9 renamed, 12 missing; 178 loops now`.

| Function | Changed loops |
|---|---|
| `mixer_calcNextSampleBlock` | 37 / 43 / 49 → 36 / 42 / 48. The per-sample body (`vldmia … qadd`) is identical; the instruction saved is in the loop entry. |
| `crumpBit_runGrain` | nine loops re-laid out (108, 143, 194, 197, 201, 203, 218, 293, 317 → 108, 143, 192, 195, 199, 201, 218, 296, 320) |
| renamed (same length) | mixer 7, 9, 10, 11, 20, 29; CrumpBit 19, 35, 84 |

**Cost tools:**

| Tool | Today | Route A |
|---|---|---|
| `crumpbit_cpu.py` `dly` | 159.2 | 159.3 (engine 145 → 148 a block) |
| `cmb` | 155.2 | 155.2 |
| `pit` | 155.5 | 155.6 (engine 211 → 213) |
| `grn` (the worst) | **183.6** | **183.6** (engine 854 → 853) |
| `rvb` | 181.8 | 181.8 |
| feed worst | 203.6 | 203.6 |
| `katran_cpu.py` | 379.9 | 379.9 |
| `space_cpu.py` `dly` / `rvb` / `ech` | 234.5 / 189.5 / 205.5 | unchanged |

**Longest straight paths** (`elf_blockpath.py`):

| Function | Today | Route A |
|---|---:|---:|
| `TIM3_IRQHandler` | 236 | 236 |
| `SysTick_Handler` / `TIM7_IRQHandler` / `USART3_IRQHandler` / `OTG_FS_IRQHandler` | 15 / 74 / 60 / 327 | same |
| `TIM6_DAC_IRQHandler` | 20 | **19** |
| `audio_check_and_render` | 250 | 250 |
| `seq_processSchedulerTick` (TIM3) | 859 | **860** |
| `midiIn_dispatch` | 163 | 163 |
| `timebase_serviceFrontPanelInput` | 149 | 149 |
| `Drum_` / `Snare_` / `Cymbal_` / `HiHat_` async | 65 / 74 / 191 / 191 | same |
| `Alkaline_` / `Colloid_` / `Tetrakt_` / `Katran_` async | 875 / 391 / 163 / 961 | same |
| `Drum_` / `Cymbal_` / `HiHat_` / `Alkaline_` / `Colloid_` / `Tetrakt_` / `Katran_triggerVoice` | 251 / 247 / 277 / 173 / 104 / 183 / 31 | same |
| `Snare_triggerVoice` | 188 | **208** (register allocation: a callee-saved FP register; same callees, +4 B) |

**Interrupt handler bodies** (normalised for addresses): 13 of 14 identical. TIM6 is a
register swap, one instruction shorter.

**Identity:**
- `UI_OS=0` image = today's image, byte for byte;
- `UI_OS=1` image = the measured route-A image, byte for byte;
- the build warnings are unchanged apart from LTRANS 17 → 16 jobs.

### 1.6 The hot UI functions at `-Os` (static, inconclusive)

| Function | Today: longest path / calls | `-Os`: longest path / calls |
|---|---|---|
| `menu_repaint` | 411 / 11 | 345 / 18 |
| `menu_repaintGeneric` | 396 / 56 | 461 / 88 |
| `menu_setShownPattern` | 51 / 2 | 28 / 3 |
| `menu_commitTargetEdit` | 75 / 9 | 88 / 16 |
| `menu_cellCommitValueEx` | 197 / 35 | 133 / 48 |
| `midiLearn_applySource` | 243 / 14 | 158 / 15 |
| `menu_cellDisplayValue` | 73 / 2 | 50 / 12 |
| `sendDisplayBuffer` | 70 / 1 | 50 / 5 |

**Reading it:**
- **Why it's inconclusive:** straight paths shrink in most functions while calls rise
  (inlined helpers become calls), so the static count cannot say whether the repaint is
  faster or slower. The cost that matters is inside TIM3 (a 250 µs tick, 54,000 cycles)
  during a Follow repaint.
- **What decides it:** the device test in step 3, with the probe of §2.3, is the gate.

---

## 2. The changes

Line numbers are for `bf362cf8`. Within a file, apply the edits **from the bottom up** so
that the earlier line numbers stay valid. Each block below is the exact text to add; its
comment is the in-place documentation.

### 2.1 Firmware build: `Makefile` (required)

#### C1 — `Makefile`, **add** after line 221 (the end of the S097 `-Os` rule comment)

```make
# S108 P0: the UI / storage sources of UI_OS_SRCS (below, after FS_OS) are a
# measured exception to the rule above. They are reachable from TIM3 (the
# Follow Scene-change repaint), from the render loop's front-panel service and
# per MIDI message, and are gated by a device timing test instead of by call
# graph. Their DSP gate is the same: see UI_OS.
```

#### C2 — `Makefile`, **add** after line 243 (the `endif` closing the `FS_OS` block)

```make

# S108 P0: the cold UI / storage sources at -Os (UI_OS).
#
# What: UI_OS ?= 1 adds UI_OS_SRCS to OS_SRCS, so they compile at -Os like the
# FAT engine and filesystem.c. They stay inside LTO and in COLD_LAST. This
# block must stay above the OS_SRCS rule (the target-specific -Os append
# further down), which expands OS_SRCS when it is read.
# Why: flash. Measured on the S108 logging build: 735,640 -> 693,828 B
# (-41,812 B; menu.c alone -43 KB, its inlined copies in buttonHandler.c and
# MidiIn.c shrink too). UI_OS=0 builds today's image byte for byte.
# DSP gate (measured): of 178 gated loops, 157 exact, 9 renamed, 12 changed:
# three mixer loops one instruction shorter (entry code, the per-sample body
# identical) and the CrumpBit grain function re-laid out with its worst
# sub-type unchanged (grn 183.6, cap 184; dly +0.1, pit +0.06 a frame).
# Katran, the Space types and every voice's async path unchanged;
# Snare_triggerVoice +20 on its longest path; seq_processSchedulerTick +1.
# These sources do run on hot paths: TIM3 (Follow repaint), the render loop's
# front-panel service and per MIDI message (menu_commitTargetEdit(),
# midiLearn_applySource()). That is accepted on a device timing test (the
# 'p' TIM3 maximum, the mixer and outside-mixer maxima, the 'f' main-loop gap
# and underruns), not on the S097 call-graph rule.
# Not used, measured: per-function optimize("O2") pins on the hot functions
# (they moved SVF_calcBlockZDF's per-sample loops +3 / +5 and CrumpBit to
# 186.1), and these sources outside LTO (CrumpBit 186.1, Drum async +7 a
# block): both change DSP code outside the menu.
# Changing UI_OS needs `make clean` (compiler flags are not object
# prerequisites), as FS_OS does.
# Affiliates: OS_SRCS, COLD_LAST, tools/dsp_test ui_os_snapshot / ui_os_check.
UI_OS ?= 1
UI_OS_SRCS = \
  Core/Hardware/SD/storageTypes.c \
  Core/Hardware/SD/asyncfatfs/fat_standard.c \
  Core/Menu/menu.c \
  Core/Menu/menuEffects.c \
  Core/Menu/CopyClear/copyClearSession.c \
  Core/Menu/CopyClear/copyOps.c \
  Core/Menu/CopyClear/clearOps.c \
  Core/Menu/CopyClear/copyClearService.c \
  Core/MIDI/MidiLearn.c
ifeq ($(UI_OS),1)
OS_SRCS += $(UI_OS_SRCS)
endif
```

This is the exact block measured. Placed here, `make all` gives 693,828 B and
`make all UI_OS=0` gives today's 735,640 B image byte for byte.

#### C3 — `Makefile`, **add** after line 256 (the last line of the `COLD_LAST` comment, before `COLD_LAST = \`)

```make
# S108 P0: with the UI / storage sources at -Os as well (UI_OS), linked last
# keeps the oscillator, engine and Space loops exact; the mixer loses one
# instruction in three loop entries and CrumpBit's grain function is re-laid
# out with its worst sub-type unchanged. Keep them here.
```

### 2.2 Test tools: `tools/dsp_test/Makefile` (required: the gates)

#### C4 — `tools/dsp_test/Makefile:77`, **modify**

Old:
```make
        elf_s099_snapshot elf_s099_check \
```
New:
```make
        elf_s099_snapshot elf_s099_check ui_os_snapshot ui_os_check \
```

#### C5 — `tools/dsp_test/Makefile`, **add** after line 2437 (the blank line after `elf_s099_check`'s recipe, before `fold_tables:`)

```make
# ---------------------------------------------------------------------------
# S108 P0: the UI_OS gate (the cold UI / storage sources at -Os, root Makefile).
#
# What:       ui_os_snapshot records, from $(FW_ELF), every loop of
#             UI_OS_LOOP_SYMS (the oscillator set, the engines' set, the
#             mixer, the Katran wrappers, the Spc spatializer, CrumpBit's grain
#             function and the Space delay) and the longest straight path
#             (elf_blockpath.py) of UI_OS_PATH_SYMS (every interrupt handler
#             that reaches the sequencer, MIDI, USB or the front panel; the
#             render function; TIM3's scheduler; the MIDI dispatch; the
#             front-panel service; every voice's async and trigger) into
#             $(UIOSBASE). ui_os_check takes the same from the current
#             $(FW_ELF) into $(UIOSNOW) and prints both comparisons.
# Why:        -Os on code that LTO shares partitions with can move DSP code
#             anywhere; the S108 P0 measurement found a fixed, small set of
#             differences, and this target shows any departure from it. The
#             comparisons do not stop the target (a leading '-'): the
#             expected report is a known, non-empty difference, and the step
#             compares it by eye (one summary line, three path lines).
# Inputs:     FW_ELF (default the root build); UIOSBASE, UIOSNOW (overridable,
#             so a trial can write outside the tree).
# Accessors:  make -C tools/dsp_test ui_os_snapshot | ui_os_check
# Affiliates: root Makefile UI_OS; elf_loopdump.py, elf_blockpath.py;
#             crumpbit_cpu_check, katran_cpu_check, space_cpu_check (run them
#             beside it).
UIOSBASE ?= baselines/s108p0/ui_os
UIOSNOW ?= build
UI_OS_LOOP_SYMS := $(P4_OSC_SYMS) $(S099_SYMS) mixer_calcNextSampleBlock \
  kat_delayReadA kat_delayReadB kat_coreRenderA kat_coreRenderB kat_coreRenderAD \
  kat_coreRenderBD kat_outRender voiceSpace_process voiceSpace_processMix voiceSpace_lp1 \
  crumpBit_runGrain space_delayRun
UI_OS_PATH_SYMS := TIM3_IRQHandler SysTick_Handler TIM6_DAC_IRQHandler TIM7_IRQHandler \
  USART3_IRQHandler OTG_FS_IRQHandler audio_check_and_render seq_processSchedulerTick \
  midiIn_dispatch timebase_serviceFrontPanelInput Drum_calcVoiceAsync Snare_calcAsyncVoice \
  Cymbal_calcAsyncVoice HiHat_calcAsyncVoice Alkaline_calcVoiceAsync Colloid_calcVoiceAsync \
  Tetrakt_calcVoiceAsync Katran_calcVoiceAsync Drum_triggerVoice Snare_triggerVoice \
  Cymbal_triggerVoice HiHat_triggerVoice Alkaline_triggerVoice Colloid_triggerVoice \
  Tetrakt_triggerVoice Katran_triggerVoice

ui_os_snapshot:
	mkdir -p $(UIOSBASE)
	python3 elf_loopdump.py --elf $(FW_ELF) $(foreach s,$(UI_OS_LOOP_SYMS),--sym $(s)) \
	  --out $(UIOSBASE)/loops.txt
	for s in $(UI_OS_PATH_SYMS); do \
	  python3 elf_blockpath.py --elf $(FW_ELF) --sym $$s | tail -1 | sed 's/; calls.*//'; \
	done > $(UIOSBASE)/paths.txt

ui_os_check:
	mkdir -p $(UIOSNOW)
	python3 elf_loopdump.py --elf $(FW_ELF) $(foreach s,$(UI_OS_LOOP_SYMS),--sym $(s)) \
	  --out $(UIOSNOW)/ui_os_loops_now.txt
	-python3 elf_loopdump.py --compare $(UIOSBASE)/loops.txt $(UIOSNOW)/ui_os_loops_now.txt
	for s in $(UI_OS_PATH_SYMS); do \
	  python3 elf_blockpath.py --elf $(FW_ELF) --sym $$s | tail -1 | sed 's/; calls.*//'; \
	done > $(UIOSNOW)/ui_os_paths_now.txt
	-diff $(UIOSBASE)/paths.txt $(UIOSNOW)/ui_os_paths_now.txt
```

These recipes were run, from a copy of this Makefile, against today's ELF and the route-A
ELF. They print exactly the reports quoted in §3. `elf_loopdump.py` reports "178 loops in
87 symbols": the three `calcSampleOsc*` names in `P4_OSC_SYMS` are absent from the image,
as for `elf_p4_check`.

### 2.3 The TIM3 timing probe (optional; logging builds only; D4)

**Why:** none of today's probes times TIM3. The outside-mixer span (`'p'` codes 24 / 25)
covers only `voiceControl_processPending()` and `seq_rampService()`. TIM3 is where a Follow
repaint runs the menu inside an interrupt.

**Measured cost (logging build):**
- flash +48 B;
- `.bss` +4 B (`sequencerTimer_probeMax`, SRAM1, owner `sequencerTimer.c`);
- the TIM3 handler's longest path 236 → 249 (the probe itself);
- all 178 gated loops exact; CrumpBit, Katran unchanged.

**Release builds:** with `DEV_MODE_LOGGING 0`, none of this code or RAM exists.

**What it records:** one record per mixer probe window (2,048 blocks, ≈ 1.5 s): code
`6 | (29 << 3)`, TIM3's longest single execution in cycles.

#### C6 — `Core/Sequencer/sequencerTimer.c`, **add** after line 103 (the `}` that closes `if (TIM3_SR & 1u) {`, before the function's closing `}` at line 104)

```c
#if DEV_MODE_LOGGING
	/*
	 * TIM3 execution time, the window's maximum (S108 P0, logging only).
	 *
	 * What:       cycles from this handler's entry to here, any preemption by
	 *             a higher-priority interrupt included; the largest of the
	 *             window is kept for mixer_probeEnd() ('p' code 6 | 29 << 3).
	 * Why:        TIM3 runs the Follow Scene-change repaint
	 *             (led_notifyPatternChanged() -> menu_setShownPattern() ->
	 *             menu_repaint()), which UI_OS compiles at -Os; this is the
	 *             measure that shows whether TIM3's worst case moved. A
	 *             diagnostic: it never changes what TIM3 does.
	 * Inputs:     probeStart (entry), the DWT cycle counter (enabled by
	 *             audioCodec_initCycleCounter() in every build).
	 * Outputs:    sequencerTimer_probeMax.
	 * Accessors:  sequencerTimer_probeTakeMax().
	 */
	{
		const uint32_t probeCycles = SEQTIMER_PROBE_CYCCNT - probeStart;

		if (probeCycles > sequencerTimer_probeMax)
			sequencerTimer_probeMax = probeCycles;
	}
#endif
```

#### C7 — `Core/Sequencer/sequencerTimer.c`, **add** after line 92 (the handler's opening `{`, before `if (TIM3_SR & 1u) {`)

```c
#if DEV_MODE_LOGGING
	/* S108 P0: the entry time for the TIM3 execution probe (below). */
	const uint32_t probeStart = SEQTIMER_PROBE_CYCCNT;
#endif
```

#### C8 — `Core/Sequencer/sequencerTimer.c`, **add** after line 90 (the blank line after `sequencerTimer_init()`, before `void TIM3_IRQHandler(void)`)

```c
#if DEV_MODE_LOGGING
/*
 * The TIM3 execution probe's state and reader (S108 P0, logging only).
 *
 * What:       SEQTIMER_PROBE_CYCCNT is the DWT cycle counter (the address
 *             mixer.c's MIXER_PROBE_CYCCNT and GeneratorEngine.c's
 *             GEN_PROBE_CYCCNT read). sequencerTimer_probeMax is TIM3's
 *             longest execution since the last read, in cycles (4 B, SRAM1,
 *             logging builds only). sequencerTimer_probeTakeMax() returns it
 *             and clears it with interrupts masked, so a TIM3 that ends
 *             between the read and the clear is not lost.
 * Why:        the -Os UI sources (Makefile UI_OS) are reachable from TIM3;
 *             the device gate compares this maximum with and without them.
 * Accessors:  TIM3_IRQHandler() (writer), mixer_probeEnd() (reader, main
 *             loop, once per probe window).
 * Affiliates: AUTOSAVE_TRACE_STAGE_CPU_PROBE ('p' code 6 | 29 << 3),
 *             decode_devlogs.py.
 */
#define SEQTIMER_PROBE_CYCCNT  (*(volatile uint32_t *)0xE0001004u)
static volatile uint32_t sequencerTimer_probeMax;

uint32_t sequencerTimer_probeTakeMax(void)
{
	const uint32_t primask = __get_PRIMASK();
	uint32_t v;

	__disable_irq();
	v = sequencerTimer_probeMax;
	sequencerTimer_probeMax = 0u;
	__set_PRIMASK(primask);
	return v;
}
#endif

```

#### C9 — `Core/Sequencer/sequencerTimer.c`, **add** after line 50 (`#include "triggerJacks.h"`, before `#include <stdint.h>`)

```c
/* S108 P0: DEV_MODE_LOGGING (the TIM3 execution probe) and, in a logging
 * build, the CMSIS interrupt-mask intrinsics its reader uses. */
#include "config.h"
#if DEV_MODE_LOGGING
#include "stm32f4xx.h"
#endif
```

#### C10 — `Core/Sequencer/sequencerTimer.h`, **add** after line 49 (`void sequencerTimer_init(void);`)

```c

/*
 * sequencerTimer_probeTakeMax() (S108 P0, logging builds only): TIM3's longest
 * execution in DWT cycles since the last call, then cleared. Called by
 * mixer_probeEnd() once per probe window. Absent when DEV_MODE_LOGGING is 0.
 */
#include "config.h"
#if DEV_MODE_LOGGING
#include <stdint.h>
uint32_t sequencerTimer_probeTakeMax(void);
#endif
```

#### C11 — `Core/DSPAudio/mixer.c`, **add** after line 1393 (`mixer_probe_outside_max);`, the end of the code-25 record, before `mixer_probe_outside_sum = 0u;`)

```c
	/*
	 * S108 P0: TIM3's longest execution in the window (code 29), read and
	 * cleared from sequencerTimer.c; the device gate for the -Os UI sources
	 * reachable from TIM3 (Makefile UI_OS).
	 */
	autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE, (uint8_t)(6u | (29u << 3)),
			sequencerTimer_probeTakeMax());
```

#### C12 — `Core/DSPAudio/mixer.c`, **add** after line 66 (`#include "AutosaveTrace.h"`, inside `#if DEV_MODE_LOGGING`)

```c
#include "sequencerTimer.h"   /* S108 P0: sequencerTimer_probeTakeMax() (code 29) */
```

#### C13 — `Core/Bank/Scene/AutosaveTrace.h`, **add** after line 359 (`     * the mixer window.`, before the `Consumer:` line)

```c
     * S108 P0: n = 29: the TIM3 interrupt's longest single execution in the
     * mixer window, in DWT cycles from entry to exit, any preemption by a
     * higher-priority interrupt included (TIM3 fires every 54,000 cycles).
     * Producer: mixer_probeEnd(), read from sequencerTimer_probeTakeMax().
```

#### C14 — `tools/diagnostic_tools/decode_devlogs.py`, **add** before line 1173 (`            elif n in (26, 27, 28):`), after the n = 24 / 25 branch

```python
            elif n == 29:
                # S108 P0: the TIM3 sequencer interrupt's longest single
                # execution in the window (DWT cycles, entry to exit, any
                # preemption included), sequencerTimer.c. TIM3 fires at
                # 4 kHz: 54,000 cycles between interrupts.
                detail = (f"{enum_name} via {producer}: TIM3 interrupt "
                          f"maximum {value} cycles ({value / 216.0:.1f} us, "
                          f"{100.0 * value / 54000.0:.1f}% of its 250 us "
                          f"period)")
```

The decoder edit was applied to a copy and compiles (`python3 -m py_compile`). C6–C12
were applied to copies of today's tree and of the route-A tree, and both build.

### 2.4 What does **not** change

- **The nine sources** (`menu.c` and the rest): no line. No `optimize` attributes, no
  `-fno-lto`.
- **`config.h`:** `DEV_MODE_LOGGING` stays 1; `MIXER_PROBE_MAX` stays 0.
- **The linker script, the ITCM sections, `COLD_LAST`'s list, `FS_OS`.**

---

## 3. Implementation schedule

Each step ends with its gate; a gate that does not match stops the work and comes back to
you.

| Step | Work | Gate (expected, measured) |
|---|---|---|
| **0** | Clean tree at `bf362cf8` (or your commit after it). Land **C4, C5** (test Makefile only). `make clean && make all`; then `make -C tools/dsp_test ui_os_snapshot`, and save `crumpbit_cpu_check`, `katran_cpu_check`, `space_cpu_check` and `python3 tools/diagnostic_tools/link_budget.py arm-none-eabi-nm build/lxr02.elf` outputs into `tools/dsp_test/baselines/s108p0/`. | `link_budget.py`: **735,640 / 753,664**, headroom 18,024. CrumpBit worst 183.6, feed 203.6. Katran 379.9. Space `dly` 234.5, `rvb` 189.5, `ech` 205.5. `baselines/s108p0/ui_os/loops.txt` (178 loops) and `paths.txt` (26 lines) exist. |
| **1** (if D4) | Land **C6–C14** (the probe). `make all`. `ui_os_check`. | Flash **735,600** (−40 B, LTO layout). Loops: `178 baseline loops, 178 exact, 0 renamed, 0 missing`. Paths: **one** line differs, `TIM3_IRQHandler` 236 → 249. CrumpBit, Katran, Space as step 0. Keep this image as **P** (the device reference). |
| **2** | Land **C1, C2, C3**. `make clean && make all` (UI_OS defaults to 1). `ui_os_check`, `crumpbit_cpu_check`, `katran_cpu_check`, `space_cpu_check`, `link_budget.py`. Then `make clean && make all UI_OS=0` and compare the image with step 1's (or step 0's, without the probe): `cmp` of `objcopy -O binary` outputs. Then `make clean && make all` again. | Flash **693,876** with the probe (693,828 without); headroom 59,788 (59,836). Loops: `178 baseline loops, 157 exact, 9 renamed, 12 missing` (the 12: mixer 37 / 43 / 49 and CrumpBit 108, 143, 194, 197, 201, 203, 218, 293, 317). Paths: exactly `TIM6_DAC_IRQHandler` 20 → 19, `seq_processSchedulerTick` 859 → 860, `Snare_triggerVoice` 188 → 208 (plus `TIM3_IRQHandler` 236 → 249 if step 1 landed). CrumpBit `dly` 159.3, `cmb` 155.2, `pit` 155.6, `grn` 183.6, `rvb` 181.8, feed 203.6. Katran 379.9. Space unchanged. `UI_OS=0` image **byte-identical** to the step-1 (step-0) image. This image is **Q**. |
| **3** | Device A/B: flash **P** (step 1), run the protocol below, copy the logs; flash **Q** (step 2), run the same; decode both (`decode_devlogs.py`). | §3.1, against your D5 thresholds. |
| **4** | `make img`. Record the step-2 and step-3 figures in `baselines/s108p0/`. Hand §6's list to you. | `build/LXRV2_lxr02.img` from the step-2 tree. |

**Roll back** at any point after step 2: `make clean && make all UI_OS=0` gives today's
image (byte-identical, measured). Reverting C1–C3 gives the same.

### 3.1 Device protocol (step 3)

**Same card, same Scenes, same order, on both images.**

1. **Load:** the two-Advanced Scenes used for the S101 CPU work (the `cpu` widget at
   ≈ 96–97 %). Play.
2. **Follow:** turn Follow on (`PAR_FOLLOW`). Chain or queue a Pattern / Scene change at
   every bar for one minute, on the default Voice page. This drives the TIM3 Follow repaint.
3. **MIDI:**
   - from a controller or DAW, send continuous CC sweeps on the tracks' channels (several
     CCs at once) for one minute;
   - then program changes at one a bar (the PERF Scene change by MIDI);
   - then MIDI-Learned CCs (`midiLearn_applySource()`).
4. **Menu:** for one minute while playing, flip pages, spin the encoder, turn the endless
   pots, open the Effect page and browse Load / Save lists.
5. **Logs:** stop, and copy the dev logs.

**Records to compare** (P against Q):

| Record | What it shows |
|---|---|
| `'p'` 6 \| 29 << 3 | TIM3 maximum per window (step 1 only) |
| `'p'` flags 7 | mixer maximum |
| `'p'` 6 \| 25 << 3 | outside-mixer maximum |
| `'f'` flags 3 | main-loop gap |
| `'f'` flags 2 | underruns |
| by hand | no audible glitch, no MIDI clock jitter on a clocked slave, no UI lag |

---

## 4. Risks and what covers them

| Risk | Covered by |
|---|---|
| A Follow repaint inside TIM3 runs longer at `-Os` and delays the 4 kHz sequencer work | the TIM3 probe (step 1), step 3 |
| The render loop's front-panel repaint slows the main loop under load | `'f'` main-loop gap and underruns, step 3 |
| A MIDI CC or program-change flood is handled more slowly | step 3's MIDI sweep and the main-loop gap |
| A later change to the nine sources moves DSP loops through LTO again | `ui_os_check` after any change to them (they stay in LTO); `COLD_LAST` unchanged |
| `UI_OS` switched without `make clean` mixes flags | C2's comment; the same rule as `FS_OS` |

---

## 5. Decisions

| # | Question | Recommendation |
|---|---|---|
| D1 | The nine sources run at `-Os` on paths the S097 rule excluded (TIM3 Follow repaint, the render loop's front-panel service, per MIDI message), accepted on the device test instead of on call graph. The pinned alternative changes DSP loops (§1.4). Accept? | yes, subject to step 3 |
| D2 | CrumpBit: the worst sub-type (`grn`) and so the slot's charge are unchanged at 183.6; `dly` +0.1 and `pit` +0.06 a frame from per-block code (+3 and +2 instructions a block). Does item 64 read per slot (unchanged) or per sub-type? | per slot |
| D3 | `Snare_triggerVoice` longest path 188 → 208 (per trigger; register allocation, same callees) and `seq_processSchedulerTick` +1. Triggers are not in S093's per-sample formula; at one trigger a block it is ≈ +0.6 on that block. Accept as event cost? | accept; the step-3 underrun count is the check |
| D4 | The TIM3 probe: **+4 B RAM** (SRAM1 `.bss`, `sequencerTimer.c`, logging builds only), +48 B flash, +13 instructions on TIM3's path in logging builds only. Approve, and keep it afterwards? | approve and keep (TIM3 had no measure) |
| D5 | Step 3 thresholds. | Q's TIM3 maximum ≤ P's + 10 % and below 27,000 cycles (half the 54,000-cycle period); Q's main-loop gap ≤ P's + 10 %; 0 underruns on both; nothing heard or felt. |

---

## 6. Statements this makes out of date (for you)

- **`MEMORY.md` Toolchain:** "Cold boot/install/FAT files in `OS_SRCS` compile at `-Os`
  (S097 P2)". The UI / storage sources join them under `UI_OS`.
- **`MEMORY.md` Open Items, flash headroom:** still S106's 21,884 B (S107: 18,024 B; after
  this: ≈ 59.8 KB).
- **`DEV_MODES.md`** (the `'p'` cycle probe section) and `AutosaveTrace.h`'s own text
  (C13 updates the latter): code 29.
- **`STORAGE_SRAM_MANIFEST.md`:** the logging-only RAM list, +4 B (`sequencerTimer_probeMax`),
  if D4.
- **`log_archive/097_SESSION_HANDOFF_LOG.md`** "Excluded and why" (`menu.c`, CopyClear,
  `MidiLearn.c`, …): history, not to edit; this schedule is the newer measurement.
- **`DRAFT_FLASH_REDUCTION.md` §3** (repository root): its MIDI-path pin condition is
  superseded by §1.4 here.

---

## Appendix A — the hot UI functions at `-Os` (route A's closure)

Functions in the nine sources reachable from an interrupt handler, the render function or
`midiIn_dispatch()` in the route-A image (source line of each definition at `bf362cf8`).
These are what step 3 exercises. They are not edited.

| File | Count | Functions (line) |
|---|---:|---|
| `Core/Hardware/SD/asyncfatfs/fat_standard.c` | 1 | fat_compareDisplayName (139) |
| `Core/Hardware/SD/storageTypes.c` | 3 | storage_instrumentTypeToText (412), storage_instrumentTypeExtension (442), storage_makeSavedInstrumentDisplayFilename (914) |
| `Core/MIDI/MidiLearn.c` | 5 | midiLearn_keyOf (98), midiLearn_typeMatches (138), midiLearn_find (152), midiLearn_end (167), midiLearn_applySource (359) |
| `Core/Menu/menu.c` | 77 | va_searchRestart (2562), va_seqTrackSearchBit (2641), va_searchRecordTarget (2714), va_resolveHeldValue (2911), menu_automationTargetRecorded (3254), va_queueMarkerTransaction (3442), va_formatValue3 (3684), menu_applyEffectMarkers (3992), menu_applyPerfMarkers (4103), menu_broadcastStepSpecial (4449), menu_seqCellToTrackTarget (4487), sa_cellTarget (4543), sa_searchHit (4557), menu_clearTrackTimingOverrideFor (4580), menu_resolveCellAbsolute (5055), menu_voiceInstrumentScreenCount (5273), menu_resolveVoiceCellAtScreen (5312), menu_resolveCell (5342), menu_genCellVisible (5408), menu_genCellField (5645), menu_genSearchBit (5699), menu_cellIsLfoTargetVoice (5879), menu_cellIsLfoTargetParam (5889), menu_sceneSettingAutomationTarget (5961), menu_sceneSettingFaderName (6012), menu_cellDtype (6033), menu_cellDisplayValue (6060), menu_cellCommitValueEx (6162), menu_commitTargetEdit (6716), menu_lfoTargetContext (6832), menu_lfoTargetDisplayValue (7095), menu_velocityTargetNormalize (7128), menu_velocityTargetDisplayValue (7190), menu_displayInstrumentTargetFull (7300), menu_learnName (7386), menu_getMidiStaticName (7415), menu_clampCellValue (7641), menu_currentSaveWouldOverwrite (7977), menu_currentTestName (8173), menu_instrumentLoadClampIndex (10663), menu_instrumentInitRowOffered (10708), menu_copyInstrumentRowName (10727), menu_instrumentLoadCopyTypeLabel (10947), menu_chainLoadMirrors (11278), menu_refreshPerfSceneLeds (11477), menu_perfSceneChangeExecute (11585), menu_residentContentSceneMask (11953), numtostrps (13129), numtostru (13140), menu_busCompGrSample (13214), menu_busCompGrTake (13233), setNoteName (13295), menu_formatWaveCell (13388), menu_formatWaveValue3 (13575), menu_cellIsFoldWave (13603), menu_spaceRole (13646), menu_instrumentCellLabels (13715), getMenuItemNameForValue (13833), menu_getS080StaticName (14112), menu_getRollRhythmName (14213), menu_displayModTargetFull (14281), menu_displayModTargetShort (14295), menu_voiceAbsolutePositionSelectable (14435), menu_voiceSubPageScreenExists (14464), sendDisplayBuffer (14672), menu_repaintAll (14736), menu_repaint (14745), menu_automationValueMax (15382), menu_formatAutomationValue3 (15444), menu_formatVoiceAutomationValue3 (15494), menu_formatEffectAutomationValue3 (15577), menu_repaintDjPage (16527), menu_repaintGeneric (16571), menu_cellMidiTarget (18801), menu_busCompValueText (18952), menu_parseGlobalParam (21492), menu_setShownPattern (22371) |
| `Core/Menu/menuEffects.c` | 12 | menuEffects_layout (118), menuEffects_screenCount (143), menuEffects_cellAt (170), menuEffects_cellValue (412), menuEffects_clampValue (441), menuEffects_formatValue3 (527), menuEffects_cellLabels (592), menuEffects_screenHasCustomRow0 (949), menuEffects_formatParamValue3 (989), menuEffects_cellLane (1060), menuEffects_shownParam (1152), menuEffects_cellSeqLocked (1218) |

---

## 7. Implementation log (2026-12-05)

**Status:** applied in the tree. Every measured gate below reproduces the schedule's
expected figure. Device A/B (step 3) is the remaining gate.
Base in the tree at the start of this work: `f77b2e83` (the planning commit); its source
is identical to `bf362cf8`, so the line numbers above still apply.

**Scope landed**

| Change | File | State |
|---|---|---|
| C1, C2, C3 | root `Makefile` | applied; comments as specified |
| C4, C5 | `tools/dsp_test/Makefile` | applied; `ui_os_snapshot` / `ui_os_check` present in `.PHONY` |
| C6-C14 | `sequencerTimer.c/.h`, `mixer.c`, `AutosaveTrace.h`, `decode_devlogs.py` | applied; probe is in logging builds only |

The nine UI / storage sources were not edited. `config.h`, the linker script, the ITCM
sections, `COLD_LAST`'s list and `FS_OS` are unchanged.

**Decisions taken:** D4 (the TIM3 probe, +4 B SRAM1, logging builds only) is landed and
kept: the request states every memory expansion quoted in the plan is user-approved. D1,
D2, D3 and D5 are accepted as recommended; D5's device thresholds still decide step 3.

**Step 0 — baseline (clean tree, no `UI_OS`)**

- `make clean && make all`: flash **735,640 / 753,664 B**, headroom 18,024 B,
  `.bss` 428,028 B.
- `ui_os_snapshot`: 178 loops in 87 symbols; 26 path lines.
- CrumpBit worst 183.6, feed 203.6; Katran 379.9; Space 234.5 / 189.5 / 205.5.
- Record: `tools/dsp_test/baselines/s108p0/step0_baseline.txt`,
  `tools/dsp_test/baselines/s108p0/ui_os/{loops,paths}.txt`.

**Step 1 — TIM3 probe (C6-C14)**

- `make all`: flash **735,600 B** (−40 B), headroom 18,064 B; text 735,144.
- `sequencerTimer_probeMax` is 4 B in `.bss`; the rounded `.bss` total is unchanged.
- `ui_os_check`: `178 baseline loops, 178 exact, 0 renamed, 0 missing`.
- Paths: only `TIM3_IRQHandler` 236 → 249.
- CrumpBit, Katran and Space unchanged. Image **P** saved as
  `baselines/s108p0/P_lxr02.{elf,bin}` and `P_LXRV2_lxr02.img`.
- Record: `baselines/s108p0/step1_probe.txt`.

**Step 2 — `UI_OS` (C1-C3)**

- `make clean && make all` (UI_OS defaults to 1): flash **693,876 B** with the probe,
  headroom **59,788 B**; text 693,416.
- `ui_os_check`: `178 baseline loops, 157 exact, 9 renamed, 12 missing`; the missing set
  is mixer 37 / 43 / 49 and the CrumpBit grain loops listed in §1.5.
- Paths differ in exactly four lines: TIM3 236 → 249 (probe), TIM6 20 → 19,
  `seq_processSchedulerTick` 859 → 860, `Snare_triggerVoice` 188 → 208.
- CrumpBit `dly` 159.3, `cmb` 155.2, `pit` 155.6, `grn` **183.6**, `rvb` 181.8;
  feed 203.6. Katran 379.9. Space unchanged.
- Extra: `elf_p4_check` 84 / 84 exact and `elf_hotloops` 37 equal, 0 grew;
  `elf_s099_check` 16 / 16 exact.
- `make clean && make all UI_OS=0`: flash 735,600, binary **byte-identical to P**.
- Default rebuild: binary **byte-identical to Q**.
- Image **Q** saved as `baselines/s108p0/Q_lxr02.{elf,bin}` and
  `Q_LXRV2_lxr02.img`; `build/LXRV2_lxr02.img` is the step-2 image.
- Record: `baselines/s108p0/step2_ui_os.txt`.

**Step 3 — device A/B (pending)**

Flash P and Q by the §3.1 protocol and compare the `'p'` code-29 TIM3 maximum, flags 7,
code 25, the `'f'` gap and underruns against D5. Nothing in this tree can settle it.
