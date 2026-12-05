# S109 P1 — Voice and instrument tweaks: code dive and implementation schedule

**Date:** 2026-12-05. **Branch:** `dev-ph8-generators`.

**Plan:** `S109_P1_VOICE_INSTRUMENT_TWEAKS.md` (revision 3, adopted; §R3 records your answers:
every decision and question as recommended).

**Base:** HEAD `f77b2e83` plus the uncommitted S108 P0 (`UI_OS`, the TIM3 probe) and S108 P1
(AutoSave quiet window, burst yield) edits. The current `build/lxr02.elf` is S108 P1's R2
image (694,172 B, headroom 59,492 B). **Every line number below is for that tree**, read
for this schedule. Of the files this schedule edits, S108 changed only `mixer.c` (not edited
here) and `tools/dsp_test/Makefile`; their lines are read from the current text.

**Status:** schedule, **not applied**. No source file was changed by this work. One compile
probe (a scratch file outside the tree, the firmware's exact flags) measured struct offsets
(§1.1).

**Rules that apply** (`MEMORY.md`; plan §R3):
- the CPU ceiling (S089 P2): no per-sample cost may increase without an equal or larger
  measured saving; per-block work counts as (control + entry/exit) / 32, VDIV counted
  separately (S093);
- every engine stays inside its own budget: Katran 380, Spc loops 48 / 54, each Advanced FX
  type ≤ the chorus on its engine, the Drum's dearest path no higher than step 0;
- constant CPU: a selector's slot is charged for its dearest value;
- new rows are appended; a file without a new key loads the row's reset value (0, or the new
  per-row seed); no migration;
- RAM: the growths in plan §R3.8 are approved (D14); nothing else;
- no new ITCM code (none is planned; ITCM stays 15,424 B);
- every code change carries an adjacent comment block; comments never cite schedule step,
  change or decision IDs (they may name the session, S109);
- the S093 edit rule: no step edits `MEMORY.md` or `knowledge_files/`. §9 lists what goes
  out of date, for you.

**How to read §2–§6.** Each change has an ID (C1 …), a file, the anchor line(s), the action
(**add**, **modify**, **remove**), the code, and the comment block that goes with it. Within
one file apply the edits **from the bottom up**, so the anchors above stay valid. A comment
block shown with a **modify** replaces the block that is there.

---

## 0. Summary

| Step | Work | Files (main) | Gate |
|---|---|---|---|
| 0 | Baselines, no source change | `tools/dsp_test/baselines/s109/` | the figures reproduce §1.3 |
| 1 | K3 rename, K1 soft start | Katran, menu labels, tools | `make all`; grep gate; KA-SOFT; KA suite |
| 2 | Katran K5a, K2, K4, K5b | Katran voice/params/tables/menu, tools | `katran_cpu.py` ≤ 380 after each; KA-COMB, KA-SLEW, KA-SRR, KA-POL; `special_tags` |
| 3 | Drum host module (DR-ZERO harness) | `tools/dsp_test/modules/drum.c`, test Makefile | the harness reproduces today's blocks run-to-run |
| 4 | Drum D1, D2, D3 and the funding | Drum voice/params, InstrumentManager, labels | DR-ZERO, DR-CLAMP; Drum dearest path ≤ step 0 (VDIV separate) |
| 5 | Spc S1 + S2, `spc_tone` rows, per-row seed | voiceSpace, four engines' params, InstrumentManager, menu | Spc loops ≤ 48 / 54; SP laws; SF-ROWSEED |
| 6 | Arp A1 with the seed mask | Generator engine / arp, tests | GA suite (adapted); GEN-SWAP, GEN-SEED |
| 7 | Advanced FX frame (table, chr through it) | `AdvFx.c/.h`, BbdChorus, InstrumentManager, menu | chr ≤ step 0 on both engines; CH laws |
| 8 | Advanced FX types `fld`, `cmb`, `phs`, `oct` (one at a time) | `AdvFx.c`, tables, tests | each type ≤ chr on its engine; ADV laws |
| 9 | Whole suite, release build, flash | — | §7, step 9 |
| 10 | Device | — | §8 |

After every firmware step: `make all`, `make -C tools/dsp_test ui_os_check
UIOSBASE=baselines/s109/ui_os`, `crumpbit_cpu_check` and `space_cpu_check`. The two checks
are there because S108 P0 measured that CrumpBit's grain loop changes form when LTO places
code differently, at 183.6 against its 184 cap; steps 4, 6 and 7 edit files inside the LTO
unit.

---

## 1. Code dive: facts the schedule rests on

### 1.1 Measured in this tree

| Fact | Value | How |
|---|---|---|
| Flash / headroom | 694,172 / 753,664 B, 59,492 B | `link_budget.py arm-none-eabi-nm build/lxr02.elf` |
| ITCM / FXBUF | 15,424 B / margin 3,776 B | same |
| `offsetof(KatranVoice, blkB)` | **452** (4-byte aligned) | compile probe, the firmware's `-Ofast` flags |
| `sizeof`: Katran / Drum / Colloid / Alkaline | 1,116 / 712 / 1,248 / 636 B | same probe |
| `offsetof(KatranVoice, fxReserved)` / `silentBlocks` | 1,102 / 1,114 | same probe |
| `kat_delayReadA` / `B` loop | 21 / 21 instructions; the dry tap 5 / 4 of them | `baselines/s108p0/ui_os/loops.txt` |
| `voiceSpace_process` / `_processMix` main loop | **48 / 54**, with 7 stack loads / stores in the 48 | same file |
| `Drum_calcVoiceAsync` longest per-block path | 65 | `baselines/s108p0/ui_os/paths.txt` |

### 1.2 Read in this tree (the anchors the changes use)

- **K1.** `Katran_initVoice()` sets `wasRunning = seq_isRunning()` at `KatranVoice.c:1658`.
  `kat_runControl()` (`:616`) arms on `running && !wasRunning` (`:621`). The slot reset
  `memset`s the voice first, so only line 1658 sets the value.
- **K2.** The note pitch `base` is formed at `KatranVoice.c:795–796` and read at `:797`
  (`log2B`) and `:800` (`fA`). The Colloid's slew is `ColloidVoice.c:1502–1504` (the step),
  `:1036–1044` (the move), `:1299–1300` (the first note lands).
- **K4 / K5a.** `kat_delayBody()` is `:1090–1136`; its dry tap is `:1094`, `:1118`, `:1130`,
  `:1132`. The wrappers are `:1142–1150`. The sync calls them at `:2001–2002`. Osc 2's wrap
  flag is the LSB of every `blkB` sample (`KatranOsc.c:142, 182, 216, 254`).
- **K5b.** `kat_coreBody()` reads `v->gr` and `v->grStep` at `:1249` and `:1240`. The ring
  write is `:1277–1278`. `kat_runControl()` ends with `v->grStep = (newGr − v->gr) / 32; v->gr
  = newGr` (`:656–657`), and the sync advances `gr` again at `:2037`. That double step is
  today's behaviour and is kept exactly.
- **Drum.**
  - The FM depth is `DrumVoice.c:509`; `Drum_modEnvDepth()` is `:593–596`.
  - The fm/mix/snc/rng branches are `:683–875`. Their per-block divisions are at `:840` and
    `:861`.
  - The filter recalc is the DRM case of `instrumentManager_recalcSlotFilter()`
    (`InstrumentManager.c:3085–3092`). `mixer.c:1459–1468` runs it for all six slots before
    any async.
- **Spc.** `vs_block()` is `voiceSpace.c:135–167`; the loops are `:257–274` and `:315–332`.
  The tone byte's only writer is `InstrumentManager.c:6403` (in the `instrument_decimation`
  binding); its only reader is `voiceSpace.c:158`.
- **Resets.** Every Scene, Kit, Instrument and Bank load stages through
  `instrumentManager_resetSlot()` (`filesystem.c:13336, 14190, 17934, 18665, 33661, 33889`),
  defined at `InstrumentManager.c:1343–1406`.
- **Arp.** `vel` is lane 4 bits 0..3 (`GeneratorArp.c:203`). `mul` is the aux field
  (`:112–115`), read at `:464` and `:728–731`. The seed is formed at `GeneratorEngine.c:655–657`
  and again at `GeneratorArp.c:712–714`. `gen_setType()` (`GeneratorEngine.c:930–975`) takes
  every default from the type's tables, so it needs no change.
- **Advanced FX.**
  - The writer is `InstrumentManager.c:5599–5620`, the bind `:5558–5577`, the claim at reset
    `:726–732`.
  - The quiet tests are `:2457` and `:2502`; the async `:3250–3256` and `:3273–3277`; the sync
    `:3331–3335` and `:3371–3380`.
  - The names are `MenuText.h:428–433`; the `dpt` names `menu.c:3624–3630`; the assert
    `menu.c:14015–14016`.
- **Tooling.**
  - `storage_family` extracts `instrumentManager_resetSlot` (`tools/dsp_test/Makefile:1307–1318`),
    so the reset's new helper must be extracted with it.
  - `ui_os_snapshot` / `ui_os_check` (`Makefile:2464–2496`) take `UIOSBASE`.

### 1.3 Step-0 figures to reproduce

| Figure | Expected | Tool |
|---|---|---|
| Katran | 379.9 (loops 297.0 + 2,654 / 32) | `make -C tools/dsp_test katran_cpu_check` |
| Spc loops | 48 / 54 | `ui_os_snapshot` (`voiceSpace_process*`) |
| `Drum_calcVoiceAsync` per block | 65 | `ui_os_snapshot` paths |
| Drum dearest path | recorded (loops + per block / 32, VDIV separate) | `elf_looppath.py`, `elf_blockpath.py`, `tools/alkaline/control_cost.py` |
| clx chorus | 47.0 (from `colloid_cpu.py`'s `clx-pwm6-par` line) | `colloid_cpu_check` |
| alx chorus | 47.8 | `elf_looppath.py` on `bbdChorus_renderAlkaline` + `elf_blockpath.py` on `bbdChorus_control` (method of `ALKALINE_MODULE_REFERENCE.md` §7) |
| CrumpBit worst / Space | 183.6 / unchanged | `crumpbit_cpu_check`, `space_cpu_check` |
| Flash | 694,172 B | `link_budget.py` |

---

## 2. Katran (steps 1 and 2)

### 2.1 The rename (K3, step 1)

Your instruction: no occurrence of the old shaper name anywhere outside `knowledge_files/`
(drafts), the device label "Distortn". Per Q4 (b), this schedule never spells the old name;
each site below is given by file and line, with its new text. Every site is a comment except
C3 (the category id) and C4 (the label).

| ID | File:line | Action | New text |
|---|---|---|---|
| C1 | `Core/DSP/Instruments/Katran/KatranVoice.h:5–6` | modify (comment) | `*             noise-synth patch (D§1). Per core: an exciter (Osc 1, a table or the arena: its type, KAT_TYPE_*) -> the loop distortion (two` (re-wrapped to the file's width) |
| | `KatranVoice.h:14` | modify (comment) | `each core's distortion channel 1; the VCA pair gives the patch's` |
| | `KatranVoice.h:167`, `:176` | modify (comment) | "Distortion ch 1" in place of the old name |
| | `KatranVoice.h:329` | modify (comment) | `/* the loop distortion, this block */` |
| C2 | `KatranVoice.c:142`, `:150`, `:1787` | modify (comment) | "(Distortion ch 2)", "Distortion ch 1:", "the loop distortion: tGain =" |
| | `KatranTables.h:14` | modify (comment) | `katDriveGain[128]   the loop distortion's drive: 2^(5 x drv / 127) (x1 .. x32).` |
| | `KatranParameters.c:219`, `:290`, `:311` | modify (comment) | "the loop (Distortion, the delay)", "(Distortion, the delay, spr)", "4 click: Distortion, the delay and its spread" |
| C3 | `Core/Menu/menu.h:241` | modify | `CAT_VCA, CAT_RING_FM, CAT_DISTORTN,` |
| | `menu.h:229`, `:232`, `:321` | modify (comment) | "the noise into Distortion ch 2", "and Distortion (the loop's shaper)", "Distortion Blend" |
| | `KatranParameters.c:220–221` | modify | `CAT_DISTORTN` in place of the old id on `kat_drive` and `kat_wet` |
| C4 | `Core/Menu/MenuLabels.c:142` | modify | `{"Ring/FM"},{"Distortn"},` (8 characters + NUL fits `catNames[][9]`) |
| | `MenuLabels.c:140` | modify (comment) | `... (menu.h CAT_OSC1 .. CAT_DISTORTN) */` |
| C5 | `tools/katran/gen_kat_tables.py:100` | modify (docstring) | `"""The loop distortion's drive: 2^(5 r/127) (x1 .. x32)."""` |
| | `tools/katran/make_block_diagram.py:195, 202, 387, 410, 411, 416, 465` | modify (strings) | "Distortion ch 1 (loop)", "Distortion ch 2 (exciter)", "t1 = Distortion ch 1 out of each core", "DISTORTION", "DISTORTION TONE", "DISTORTION DRY/WET", "distortion levels" |
| | `make_block_diagram.py:379` | modify (string) | `"The source patch (AIRA Modular noise synth patch) — numbered controls ↔ Katran rows"` |
| | `tools/katran/make_block_diagram_p2.py:5, 146, 148, 152, 154, 345` | modify | "distortion 1 / 2", "# row 2: exciter mix -> distortion 2", "DIST 2", "# row 3: delay -> distortion 1 -> + -> F1 -> F2", "DIST 1", "Distortion tube (A, B)" |
| | `tools/dsp_test/modules/katran.c:1411` | modify (comment) | `depth 0, fbk 127, distortion drive 127, drv 0).` |
| | `tools/dsp_test/Makefile:2176` | modify (comment) | `#             folded distortion dry gain tw0 (a wrong folded scale: law KA-FOLD` |

No comment block is added for C1–C5: each edit is a word inside an existing comment or label,
and the comments it sits in already explain their lines. The id `CAT_DISTORTN` keeps
`menu.h`'s order, so `catNames[]` stays index-aligned (the assert at `MenuLabels.c:218`).

**Regenerated, not edited:** `tools/dsp_test/build/gen/*` and `build/break_kat_*` (the host
build rewrites them), `build/LXRV2_lxr02.img` (`make img`). `SD_CARD_WT/LXRV2_lxr02.img` is
yours to refresh. The SVG diagrams are not regenerated (they are committed only under
`knowledge_files/drafts/done/`).

**Gate (step 1):** after `make all`, `make img` and `make -C tools/dsp_test katran`:
`git grep -n -i <old name> -- ':!knowledge_files' ':!MEMORY.md'` prints nothing. `MEMORY.md`
is yours (§9). This schedule and the plan are untracked and checked by eye; the plan keeps
the name in its history (Q4).

### 2.2 Soft start (K1, step 1)

#### C6 — `KatranVoice.c:1658`, **modify**

```c
	/*
	 * Soft start after a re-init (S109).
	 *
	 * What:       wasRunning starts at 0, so the first control block after any
	 *             init sees a transport start edge while the transport runs
	 *             (kat_runControl(): armed = 1, stopDecay = 0) and run 127
	 *             rises over ~20 ms (KAT_RUN_RISE), exactly as a transport
	 *             start does. With the transport stopped (boot, or a load while
	 *             stopped) there is no edge and the voice stays silent until a
	 *             start or a kick (Q3, unchanged).
	 * Why:        every runtime re-init goes through Katran_initVoice(): a
	 *             changed track's Scene switch, a per-track Scene assignment, a
	 *             Kit or an Instrument load (instrumentManager_resetRuntime-
	 *             SlotFromScene() / _resetRuntimeSlot()). With wasRunning =
	 *             seq_isRunning() a drone loaded while playing saw no edge and
	 *             stayed silent until kicked (user, 2026-12-02: "soft-start on
	 *             perf switches ... the same way as transport start").
	 *             A deferred Scene / Kit apply still fades the old voice first
	 *             (Katran_requestFade()); an Instrument load cuts it (plan Q9 (a)).
	 *             run 0..126 behaves as after a transport start: armed, gr 0,
	 *             a kick still needed.
	 * Affiliates: kat_runControl(); KA-SOFT (tools/dsp_test/modules/katran.c).
	 */
	voice->wasRunning = 0u;
```

`sequencer.h` stays included (`kat_runControl()` reads `seq_isRunning()`).

### 2.3 Header (`KatranVoice.h`, step 2)

#### C7 — `KatranVoice.h:54–55`, **remove**; `:56–75` **modify** (comment); `:74` **remove**

Remove `/* The dry tap: one block back (K-D5, the delay's second read). */` and
`#define KAT_TAP_DRY 32u`, and `#define KAT_TAP_DRY_H 16u`. In the half-rate block's comment
(`:60–62`) replace "ring, delay time (tNow[1], tStep[1]), dry tap (KAT_TAP_DRY_H, one half-rate
block back) and loop filter" with "ring, delay time (tNow[1], tStep[1]) and loop filter".
Add in place of the removed lines:

```c
/*
 * The delay read is the timed tap alone (S109).
 *
 * What:       each core's delay output D is the interpolated tap at T; the
 *             second, fixed tap one block back (the dry tap, D = (timed +
 *             dry) / 2 since S103 P1) is gone.
 * Why:        the fixed tap laid a 1,378 Hz comb (0.73 ms) under the tim comb
 *             in every feedback path, so the loop resonated at tim's pitch at
 *             half strength at most. Without it the loop is one comb at tim
 *             (dtk tracks it to Osc 2), the "more comb" request. It also
 *             removes 5 instructions a sample from core A's read and 4 per
 *             half-rate sample from core B's, which pays for the slew, SRR
 *             and polarity rows. Every Katran patch changes (an audible
 *             change; no migration).
 * Level:      content above ~700 Hz is up to 3 dB louder in D than the mean
 *             of two taps gave; tools/dsp_test/baselines/s109/kat_level.txt
 *             records the --level print before and after.
 */
```

#### C8 — `KatranVoice.h:164–184`, **modify** (the ring-mode block)

```c
/*
 * Osc 2's action on each core (S105 P1 A6; S109: sample-rate reduction).
 *
 * What:       KAT_RM_RING both cores ring (Osc 2 x Distortion ch 1 at the
 *             output, the crossfade of kat_outGains()); KAT_RM_FMA core A's
 *             loop is phase-modulated by Osc 2 (its delay read displaced by
 *             k x B[n]) and core B rings; KAT_RM_FMB the reverse; KAT_RM_FAB
 *             both cores FM. A core in FM has no ring (its b = 0) and
 *             ringDepth is its FM depth: k = (ringDepth / 127)^2 x
 *             KAT_PM_MAX samples (core B half, in its half-rate samples).
 *             S109: KAT_RM_SRA / _SRB / _SAB put core A, core B or both in
 *             sample-rate reduction: the core's delay read is held between
 *             Osc 2's wraps (the LSB of every blkB sample), a sample-and-hold
 *             clocked at Osc 2's pitch inside the loop, so the aliasing
 *             builds with the feedback. An SRR core keeps ringing by
 *             ringDepth (its b is kept; ringDepth 0 is pure SRR) and has no
 *             PM (pmQ 0, so the delay keeps its full time range).
 * Why:        your point P6 (the ring switches to FM per core); S109: "srr in
 *             katran added alongside ringmod/fm", per core like FM (D3).
 * Hold:       a hold longer than 2,048 - T samples (Osc 2 below about
 *             fs / (2,048 - T)) reads what the ring has since written at the
 *             held index: a jump, part of the sound; Osc 2 is not floored.
 */
#define KAT_RM_RING         0u
#define KAT_RM_FMA          1u
#define KAT_RM_FMB          2u
#define KAT_RM_FAB          3u
#define KAT_RM_SRA          4u
#define KAT_RM_SRB          5u
#define KAT_RM_SAB          6u
#define KAT_RM_COUNT        7u
#define KAT_PM_MAX          8.0f      /* full-rate samples at depth 127 (by ear) */
/*
 * The loop polarity (S109, kat_polarity).
 *
 * What:       KAT_POL_POS 0 (today) or KAT_POL_NEG 1: every ring write of both
 *             cores is negated, so each core is a negative loop: the comb's
 *             peaks move to the odd multiples of 1 / (2 T), the hollow,
 *             octave-down comb. KAT_POL_COUNT names the list (katPolarityNames).
 * Why:        "more comb type stuff in katran's delay line feedback" (S109).
 *             Negating the ring-write gain negates both returns (fb x D and the
 *             band's sL) at once, which the negative comb needs; a sign on fb
 *             alone left the band's return positive and the two partly
 *             cancelled (plan §2.5).
 */
#define KAT_POL_POS         0u
#define KAT_POL_NEG         1u
#define KAT_POL_COUNT       2u
```

#### C9 — `KatranVoice.h` struct, **add** (four places)

After `:332` (`float    gr, grStep;`):

```c
	/*
	 * The signed ring-write gain (S109, the loop polarity).
	 *
	 * What:       grQ: 32,768 x gr x the previous block's sign (the loops'
	 *             start value); grQStep: its per-sample step to 32,768 x the
	 *             block's end gain x this block's sign; polNow: the sign the
	 *             last block ended on (+1 / -1). Formed once a block by
	 *             Katran_calcVoiceAsync() after kat_runControl(); the core
	 *             loops read these in place of gr / grStep.
	 * Why:        a polarity change ramps through 0 over one block (no click,
	 *             so pol is automatable) at no per-sample cost. gr / grStep keep
	 *             the magnitude, which the run law, the fade and the quiet test
	 *             read. At pol + both are today's values exactly.
	 * RAM:        12 B, inside the slot reserve (the 1,200 B assert).
	 */
	float    grQ, grQStep, polNow;
```

After `:372` (`int32_t  pmQ[2];`):

```c
	/*
	 * The SRR holds (S109).
	 *
	 * What:       srrQ[c]: core c's held Q16 read position (the timed tap's
	 *             position at Osc 2's last wrap), in the coordinates of
	 *             kat_delayBody()'s posq; srrMask: bit c set while core c is in
	 *             SRR (kat_ringControl()). A core entering SRR starts its hold at
	 *             the block's own read position.
	 * Why:        the hold must survive the block edge: Osc 2 may wrap once in
	 *             many blocks. RAM: 9 B.
	 */
	uint32_t srrQ[2];
```

After `:384` (`float    hPrev;`):

```c
	/*
	 * The slewed note pitch (S109, kat_slew).
	 *
	 * What:       pitchCur: the pitch both oscillators play, log2 Hz, before
	 *             osc.modNodeValue; it moves toward the note's pitch (base) by
	 *             katSlewStep[slew] octaves a block, or lands at once (slew 0,
	 *             or pitchJump set). RAM: 4 B.
	 */
	float    pitchCur;
```

`:390–395` (the row bytes), **modify**: append `slew, polarity` after `rotate`:

```c
	         fltWidth, fltOffset, outCut, spread, width, pan,
	         rotate,              /* S103 P4: kat_rotate (index 37 since S105 P1) */
	         slew,                /* S109: kat_slew (58), the pitch slew */
	         polarity;            /* S109: kat_polarity (59), KAT_POL_* */
```

`:398` (control bytes), **modify**:

```c
	uint8_t  slot, note, wasRunning, armed, fadeReq, stopDecay, rearm, driftTick;
	/* S109: pitchJump (the Colloid's rule: 1 from init until the first trigger,
	 * 2 for that trigger's block: the pitch lands, then it slews); srrMask
	 * (bit c: core c in SRR) */
	uint8_t  pitchJump, srrMask;
```

`sizeof(KatranVoice)` becomes ≤ 1,144 B (gate 1,200, `InstrumentManager.c:484`; recorded at step 2).

### 2.4 Tables (`KatranTables.*`, `gen_kat_tables.py`, step 2)

#### C10 — `tools/katran/gen_kat_tables.py`, **add** after `out_drive_makeup()` (`:110–112`), and in `text()` before the scalars

```python
# S109: the pitch slew (kat_slew), the Colloid's law (ColloidVoice.c
# COL_SLEW_STEP_MAX, COL_SLEW_OCT): 0 instant (a step no interval reaches),
# 1..127 a constant rate in log pitch from 1 octave per ms to 1 octave per
# 10 s, as octaves per 32-sample block.
SLEW_STEP_MAX = (BLOCK / FS) / 0.001
SLEW_OCT = 13.2877124


def slew_step(r):
    """kat_slew r: octaves per block (r 0: 1e9, which always lands)."""
    if r == 0:
        return 1.0e9
    return SLEW_STEP_MAX * 2.0 ** (-SLEW_OCT * (r - 1) / 126.0)
```

and in `text()`, after the `katOutDriveMakeup` rows:

```python
    L += ["};", "", "const float katSlewStep[KAT_TABLE_ROWS] = {"]
    L += rows([f32(slew_step(r)) for r in range(ROWS)])
```

Update the module docstring's first line count ("the eight 128-entry laws" → "the nine").
Then run the script (not `--check`) to regenerate `KatranTables.c`; `--check` passes after.

#### C11 — `KatranTables.h:15–17`, **modify** (comment) and `:41`, **add** after it

```c
 *   katSlewStep[128]    the pitch slew (S109, kat_slew): octaves per block,
 *                       1 octave/ms at 1 .. 1 octave/10 s at 127 (the
 *                       Colloid's law); [0] = 1e9, which always lands.
```

```c
extern const float    katSlewStep[KAT_TABLE_ROWS];
```

### 2.5 `KatranVoice.c` (steps 1–2)

#### C12 — **add** after the includes (`:22`)

```c
/*
 * Core B's SRR clock read (S109): one 32-bit load reads blkB[2n] and
 * blkB[2n + 1], the two full-rate Osc 2 samples of half-rate sample n, and a
 * test against 0x00010001 is their wrap flags' OR. blkB must be 4-byte
 * aligned in the voice for that load (452 at S109; the voice itself is
 * word aligned in its runtime slot).
 */
_Static_assert((offsetof(KatranVoice, blkB) % 4u) == 0u,
               "KatranVoice.blkB must be 4-byte aligned (the SRR clock read)");
```

#### C13 — `kat_oscControl()` `:795–801`, **modify** (the pitch), and its header comment `:711–750` **add** a paragraph

Code (replaces `fA = alk_exp2f(base) …` and the `log2B` line's use of `base`):

```c
	base = KAT_LOG2_440 + ((float)n - 69.0f) * (1.0f / 12.0f)
	     + x * (ALK_LOG2E - 0.5f * ALK_LOG2E * x);
	/* S109: the pitch slew (see What); slew 0 and a landing note are exact */
	{
		const float d = base - v->pitchCur;
		const float step = katSlewStep[v->slew & 127u];

		if (v->pitchJump || fabsf(d) <= step)
			v->pitchCur = base;
		else
			v->pitchCur += (d > 0.0f) ? step : -step;
	}
	log2B = v->pitchCur + ((float)(v->bCoarse & 127u) - 48.0f
	              + ((float)(v->bFine & 127u) - 63.0f) * (0.5f / 63.0f)
	              + v->cv * lfl * 0.3f) * (1.0f / 12.0f);
	fA = alk_exp2f(v->pitchCur) * osc->modNodeValue;
	fB = alk_exp2f(log2B) * osc->modNodeValue;
```

Comment paragraph to add before "Why:" in the function header:

```c
 *             5. S109, the pitch slew (kat_slew, the Colloid's law): pitchCur
 *                moves toward the note's pitch base by katSlewStep[slw]
 *                octaves a block, or lands when within one step, when slw is
 *                0 (step 1e9) or while pitchJump is set (from init to the
 *                first trigger's block). Both oscillators read pitchCur, so
 *                Osc 2 glides with Osc 1 and keeps its offset; the delay
 *                time does not glide (kat_delayControl() tracks Osc 2's
 *                offset only). slw 0 is today's pitch bit for bit. Cost:
 *                a load, a subtract, an abs, a compare and a select a block.
```

#### C14 — `kat_ringControl()` `:933–1000`, **modify** (comment and body)

```c
/*
 * Osc 2's action on the cores for this block (S105 P1 A6; S109 SRR).
 *
 * What:       from kat_ring_mode and ringDepth: per core, the ring depth b
 *             (ringDepth / 127 for a ringing or SRR core, 0 for an FM one)
 *             into bOut[2]; the loop-PM depth pmQ[c] = k x 512 (k =
 *             (ringDepth / 127)^2 x KAT_PM_MAX samples for core A, half for
 *             core B in its half-rate samples; 0 for a ringing or SRR core);
 *             S109: srrMask (bit c: core c in SRR). A core entering SRR this
 *             block (its bit newly set) starts its hold at this block's read
 *             position, ((w + KAT_RING) << 16) - tNow x 65,536, so its first
 *             block reads the timed tap until Osc 2's first wrap.
 *             The mode byte is clamped to KAT_RM_COUNT - 1 (an automated or
 *             loaded value past the list reads as the last mode).
 * Why:        kat_delayControl() needs k to keep the read behind the block's
 *             writes (T >= one block + k), so this runs first; kat_outGains()
 *             takes b; the sync picks each core's delay-read wrapper from
 *             srrMask (the plain or the SRR one, equal cost class).
 * Accessors:  Katran_calcVoiceAsync().
 */
static void kat_ringControl(KatranVoice *v, float bOut[2])
{
	static const uint8_t srrOf[KAT_RM_COUNT] = { 0u, 0u, 0u, 0u, 1u, 2u, 3u };
	static const uint8_t fmOf[KAT_RM_COUNT]  = { 0u, 1u, 2u, 3u, 0u, 0u, 0u };
	const uint8_t m = ((v->ringMode & 127u) < KAT_RM_COUNT)
	                ? (uint8_t)(v->ringMode & 127u) : (uint8_t)(KAT_RM_COUNT - 1u);
	const uint8_t fm = fmOf[m];
	const uint8_t srr = srrOf[m];
	const float b = (float)(v->ringDepth & 127u) * (1.0f / 127.0f);
	const float k = b * b * KAT_PM_MAX;
	uint32_t c;

	bOut[0] = (fm & 1u) ? 0.0f : b;
	bOut[1] = (fm & 2u) ? 0.0f : b;
	v->pmQ[0] = (fm & 1u) ? (int32_t)(k * 512.0f) : 0;
	v->pmQ[1] = (fm & 2u) ? (int32_t)(0.5f * k * 512.0f) : 0;
	for (c = 0u; c < 2u; c++) {
		if ((srr >> c) & ~(v->srrMask >> c) & 1u)
			v->srrQ[c] = ((v->w[c] + KAT_RING) << 16)
			           - (uint32_t)(v->tNow[c] * 65536.0f);
	}
	v->srrMask = srr;
}
```

The 2-bit masks reproduce today's four cases exactly (ring: both b; fmA: core A PM, core B
b; fmB; fAB). KT-FM's cases (a)–(c) still hold. The SRR entry costs two conditional
stores a block.

#### C15 — `kat_delayBody()` `:1049–1136`, **modify** (comment, signature, body)

```c
/*
 * One core's delay outputs for the block (S103 P1, D§4 L1; S103 P2: the
 * fixed-point read, bug B1, and the full / half-rate pair; S109: the timed
 * tap alone, and the SRR form).
 *
 * What:       per sample n of `count` (32 for core A, 16 for core B): the
 *             timed tap at w + n - T(n), linearly interpolated, stored as
 *             int16 into blkD[c] (S109: D is the timed tap; the dry tap one
 *             block back is gone, KatranVoice.h). T ramps by tStep per
 *             sample; tNow then advances by one block's ramp.
 *             The read position is Q16 fixed point:
 *               pos = ((w + n + KAT_RING) << 16) - Tq,  Tq = T x 65,536;
 *               i0 = (pos >> 16) & mask, frac = the top 15 bits of pos's
 *               fraction, timed = a + ((b - a) x frac >> 15).
 *             srr 0 (the plain form): a core in FM reads at pos - (pmQ x
 *             B[n]) >> 8 (S105 P1 A6); pmQ 0 (ring) is the plain read.
 *             srr 1 (S109, the SRR form): the read position is held: on a
 *             sample where Osc 2 wrapped (blkB's LSB; core B: either of its
 *             two full-rate samples, one 32-bit load) the hold takes this
 *             sample's position, otherwise it keeps the last; the tap reads
 *             at the hold. srrQ[c] carries the hold across blocks.
 * Why:        bug B1 (S103 P2): the P1 float index truncated toward zero; the
 *             unsigned Q16 position wraps modulo 2^32, a multiple of the ring,
 *             so (pos >> 16) & mask is always the floor sample. With T >= one
 *             block (32 full-rate, 16 half-rate samples) the whole block's
 *             output is in the ring before this block writes, so the
 *             exciters' resets (L3) and the cross-feedback (L4) can read it
 *             first. The two forms are one body with a compile-time srr flag
 *             (as kat_coreBody()'s drive), so a change to the shared read
 *             reaches both and katran_cpu.py counts each wrapper by name.
 * Cost:       plain: 16 a sample core A (21 at S108 less the dry tap's 5),
 *             17 core B per half-rate sample; SRR: the PM's load, multiply
 *             and shifted subtract become a load, a test, an IT and a move
 *             (+1 a sample on each form; katran_cpu.py charges the dearer
 *             wrapper per core).
 * Inputs:     v, c, half, srr (constants per wrapper).
 * Outputs:    blkD[c][0..count-1]; tNow[c]; srrQ[c] (SRR form).
 */
static inline __attribute__((always_inline)) void kat_delayBody(KatranVoice *v, const uint32_t c,
                                                                const uint32_t half,
                                                                const uint32_t srr)
{
	const uint32_t count = half ? KAT_HALF_N : OUTPUT_DMA_SIZE;
	const int16_t *const ring = v->ring[c];
	int16_t *const out = v->blkD[c];
	const uint32_t w = v->w[c];
	const uint32_t tq = (uint32_t)(v->tNow[c] * 65536.0f);
	const uint32_t sq = (uint32_t)(int32_t)(v->tStep[c] * 65536.0f);
	const int32_t pq = v->pmQ[c];
	const int16_t *const bB = v->blkB;
	const uint32_t *const b32 = (const uint32_t *)(const void *)v->blkB;
	/* (the posq / stepq comment of S105 P1 step 4, review R-2, unchanged) */
	const uint32_t stepq = 65536u - sq;
	uint32_t posq = ((w + KAT_RING) << 16) - tq;
	uint32_t hold = v->srrQ[c];
	uint32_t n;

	for (n = 0u; n < count; n++) {
		uint32_t pos;

		if (srr) {
			const uint32_t wrap = half ? (b32[n] & 0x00010001u)
			                           : ((uint32_t)bB[n] & 1u);

			hold = wrap ? posq : hold;
			pos = hold;
		} else {
			/* pmQ <= KAT_PM_MAX x 512 = 4,096: a 16 x 16 multiply */
			const int32_t pm = (int32_t)(int16_t)pq * (int32_t)bB[half ? (n << 1) : n];

			pos = posq - (uint32_t)(pm >> 8);
		}
		{
			const uint32_t i0 = (pos >> 16) & KAT_RING_MASK;
			const uint32_t i1 = (i0 + 1u) & KAT_RING_MASK;
			const int32_t a = ring[i0];
			const int32_t fr = (int32_t)((pos >> 1) & 0x7FFFu);

			out[n] = (int16_t)(a + (((ring[i1] - a) * fr) >> 15));
		}
		posq += stepq;
	}
	if (srr)
		v->srrQ[c] = hold;
	v->tNow[c] += (float)count * v->tStep[c];
}
```

The lines the two break builds edit stay verbatim in form: `(int32_t)((pos >> 1) & 0x7FFFu)`
(the `katran_break_dly` sed, now `const int32_t fr = 0;` in both forms) and
`const uint32_t stepq = 65536u - sq;` (`katran_break_ramp`).

#### C16 — `:1138–1150`, **modify** (comment) and **add** two wrappers

```c
/* The delay reads, one noinline wrapper per core and form, so katran_cpu.py
 * counts each by name (S103 P2 review M1): core A full rate, core B half rate;
 * S109: the *S wrappers are the SRR form (KatranVoice.h KAT_RM_SR*), chosen per
 * core per block from srrMask; the gate charges each core its dearer form. */
static __attribute__((noinline)) void kat_delayReadA(KatranVoice *v)
{
	kat_delayBody(v, 0u, 0u, 0u);
}

static __attribute__((noinline)) void kat_delayReadB(KatranVoice *v)
{
	kat_delayBody(v, 1u, 1u, 0u);
}

static __attribute__((noinline)) void kat_delayReadAS(KatranVoice *v)
{
	kat_delayBody(v, 0u, 0u, 1u);
}

static __attribute__((noinline)) void kat_delayReadBS(KatranVoice *v)
{
	kat_delayBody(v, 1u, 1u, 1u);
}
```

#### C17 — `kat_coreBody()` `:1240` and `:1249`, **modify**; its comment block **add** a paragraph

```c
	const float grS = rs * v->grQStep;
```

```c
	float gr = v->grQ;
```

Paragraph (after the drive paragraph, before "Why:"):

```c
 *             S109 (the loop polarity): the ring-write gain is the signed grQ
 *             / grQStep (Katran_calcVoiceAsync()), 32,768 x gr x the sign,
 *             ramping from the previous block's sign to this block's. At pol
 *             + they are 32,768 x gr and 32,768 x grStep exactly (rs is a
 *             power of 2), so the loop is today's bit for bit.
```

#### C18 — `Katran_initVoice()`, **add** after `:1664` (`voice->driftTick = 0u;`)

```c
	/* S109: the slew lands until the first trigger (pitchJump 1); pol +;
	 * the signed write gain at rest (gr 0); no core in SRR. pitchCur is set by
	 * the first control block (it lands). The row bytes are init.kat's (0). */
	voice->slew = 0u;
	voice->polarity = KAT_POL_POS;
	voice->pitchJump = 1u;
	voice->pitchCur = 0.0f;
	voice->polNow = 1.0f;
	voice->grQ = 0.0f;
	voice->grQStep = 0.0f;
	voice->srrMask = 0u;
	voice->srrQ[0] = voice->srrQ[1] = 0u;
```

#### C19 — `Katran_calcVoiceAsync()`, **add** after `:1819` (`kat_runControl(voice);`); header comment `:1772–1802` **add** a sentence

```c
	/*
	 * The signed ring-write gain (S109, kat_polarity; KatranVoice.h grQ).
	 *
	 * What:       pB = +1 (pol +) or -1 (pol -); pA = polNow, the sign the last
	 *             block ended on. grQ = 32,768 gr pA; grQStep = 32,768 (pB
	 *             grStep + (pB - pA) gr / 32), so the loops run from 32,768 pA
	 *             gr to 32,768 pB (gr + 32 grStep), the block's end gain with
	 *             the new sign: a polarity change passes through 0 inside one
	 *             block. polNow = pB.
	 * Why:        a per-block sign on the loops' existing gain ramp: no
	 *             per-sample work and no click, so pol is automatable (Q6 (a)).
	 *             At pol + (pA = pB = 1): grQ = 32,768 gr and grQStep = 32,768
	 *             grStep exactly (x 1.0f, + 0.0f), today's values.
	 * Cost:       about 8 instructions a block (+0.25 a sample).
	 */
	{
		const float pB = (voice->polarity & 1u) ? -1.0f : 1.0f;
		const float pA = voice->polNow;

		voice->grQ = 32768.0f * voice->gr * pA;
		voice->grQStep = 32768.0f * (pB * voice->grStep
		                             + (pB - pA) * voice->gr * (1.0f / (float)OUTPUT_DMA_SIZE));
		voice->polNow = pB;
	}
```

Header sentence (after "the transport edges and kat_runControl();"): "S109: then the signed
ring-write gain (grQ, the loop polarity);".

#### C20 — `Katran_calcVoiceSyncBlock()` `:2001–2002`, **modify**; its header comment item 2 **modify**

```c
	/* S109: each core's delay read in its form (srrMask: the SRR wrapper,
	 * an equal-cost choice per block; the gate counts the dearer) */
	if (voice->srrMask & 1u)
		kat_delayReadAS(voice);
	else
		kat_delayReadA(voice);
	if (voice->srrMask & 2u)
		kat_delayReadBS(voice);
	else
		kat_delayReadB(voice);
```

Item 2 of the header: "kat_delayReadA() / _AS() (32 samples into blkD[0]) and kat_delayReadB()
/ _BS() (16 half-rate samples into blkD[1]; the *S forms while the core is in SRR, S109)".

#### C21 — `Katran_triggerVoice()`, **add** after `:2095` (`voice->note = note;`)

```c
	/* S109: the first trigger after an init lands its pitch (pitchJump 1 ->
	 * 2: this note's first block jumps, kat_oscControl() then clears it);
	 * every later note glides at kat_slew (the Colloid's rule) */
	if (voice->pitchJump)
		voice->pitchJump = 2u;
```

and in `kat_oscControl()`, after the slew block of C13:

```c
	/* S109: the trigger's landing block is done; from here the pitch slews */
	if (v->pitchJump == 2u)
		v->pitchJump = 0u;
```

### 2.6 Rows, pages and names (step 2)

#### C22 — `KatranParameters.h:4–18` (comment) and `:32`, **modify**

```c
 * What:       the registry-facing exports of KatranParameters.c: the 60
 *             descriptor rows (S105 P1: reorganised, §A1.4; S109: kat_slew 58,
 *             kat_polarity 59), their count, ...
 * KATRAN_PARAM_DESCRIPTOR_COUNT 60: 21 platform rows + 39 Katran rows. The
 *                                Basic table now ends at
 *                                KATRAN_PARAM_FX_FIRST (S109 used Part B's two
 *                                reserved rows, plan Q3 (a)); the four effect
 *                                rows still fit the 64-row image after it.
```

```c
#define KATRAN_PARAM_DESCRIPTOR_COUNT  60u
```

#### C23 — `KatranParameters.c:99–103` (enum comment), `:163–164` (enum), `:258–260` (rows), **modify / add**

Comment: replace "58..59 are free (Part B's two rows); 60..63 stay reserved for the insert
effect." with:

```c
 *             contiguous at 58 rows. S109 appends kat_slew (58) and
 *             kat_polarity (59), the two rows Part B had reserved (plan Q3
 *             (a): Part B as designed is retired; a later coupling feature
 *             takes the insert effect's rows or replaces rows). 60..63 stay
 *             reserved for the insert effect.
```

Enum, after `KAT_PARAM_B_WAVE,`:

```c
    KAT_PARAM_SLEW,          /* S109: 58 */
    KAT_PARAM_POLARITY,      /* S109: 59 */
```

Rows, after the `kat_b_wave` row (`:259`):

```c
    /*
     * kat_slew: slw, the pitch slew (S109; index 58).
     *
     * What:       0 instant (today); 1..127 a constant rate in log pitch,
     *             1 octave per ms .. 1 octave per 10 s (katSlewStep[], the
     *             Colloid's law). The first note after an init lands; every
     *             later note glides, both oscillators together.
     * Why:        "katran pitch slew parameter like colloid" (S109). Appended:
     *             every existing index, automation ID, token, NRPN ID and Learn
     *             row is unchanged; a file without the key loads 0 (today).
     * Accessors:  kat_oscControl(); make_init_kat.py INIT ("0").
     */
    ROW("kat_slew", CAT_VOICE, LONG_SLEW, SHORT_SLW, DTYPE_0B127, MOD_0_127, slew, TYPE_UINT8),
    /*
     * kat_polarity: pol, the loop polarity (S109; index 59).
     *
     * What:       KAT_POL_POS 0 (+, today) or KAT_POL_NEG 1 (-): both cores'
     *             loops negative, the odd-harmonic comb an octave down.
     *             A DTYPE_ON_OFF selector with its own names
     *             (ONOFF_TAG_KAT_POLARITY, katPolarityNames), automatable one
     *             value per step (the sign change ramps through 0 inside one
     *             block, so it is click-free), never morphed, not an LFO or
     *             velocity target.
     * Why:        "more comb type stuff in katran's delay line feedback" (S109;
     *             plan Q6 (a)). A file without the key loads 0 (+, today).
     * Accessors:  Katran_calcVoiceAsync() (grQ); make_init_kat.py INIT ("0").
     */
    ROW_SELECT_ONOFF("kat_polarity", CAT_DELAY, LONG_POLARITY, SHORT_POL, ONOFF_TAG_KAT_POLARITY, polarity, TYPE_UINT8),
```

The asserts at `:167–173` and `:265–267` hold at 60. KT-LBL (`make_init_kat.py --check`):
`(Voice, Slew)` and `(Delay, Polarity)` are new pairs; `slw` is new on the osc page and `pol`
on the click page.

#### C24 — `KatranParameters.c:272–293` (page comment) and `:296–298`, `:313–315` (pages), **modify**

Comment lines for pages 0 and 4:

```c
 *               0 osc     coa fin pos dtn | typ wav snc dmp | slw  (Osc 1; S109 slw)
 *               4 click   drv bln tim fbk | wow dtk spr pol | (fx dpt rte mix)  (S109 pol)
```

Page 0, cell 8: `KAT_PARAM_SLEW` in place of the first `KAT_E` of the third screen. Page 4,
cell 7: `KAT_PARAM_POLARITY` in place of the `KAT_E` after `KAT_PARAM_SPREAD`.

#### C25 — `Core/Menu/MenuText.h:436–464`, **modify**

```c
 *             ONOFF_TAG_KAT_RING_MODE 10 (katRingModeNames: rng fmA fmB fAB
 *             srA srB sAB): kat_ring_mode, whether Osc 2 rings a core's
 *             output, phase-modulates its loop or (S109) clocks a hold on its
 *             delay read, per core (KAT_RM_*).
 *             ONOFF_TAG_KAT_POLARITY 11 (S109; katPolarityNames: + -):
 *             kat_polarity, the loops' sign (KAT_POL_*). The first of the
 *             free tags 11..15.
```

```c
#define ONOFF_TAG_KAT_OSC_TYPE     4u
#define ONOFF_TAG_KAT_RING_MODE    10u
#define ONOFF_TAG_KAT_POLARITY     11u
static const char katOscTypeNames[][4] = {
    {4}, {"wav"},{"wtb"},{"pwm"},{"buf"},
};
static const char katRingModeNames[][4] = {
    {7}, {"rng"},{"fmA"},{"fmB"},{"fAB"},{"srA"},{"srB"},{"sAB"},
};
static const char katPolarityNames[][4] = {
    {2}, {" + "},{" - "},
};
```

And `:410` (the effect tag's comment): "4 and 10 are the Katran's (S103 P1), 11 the Katran's
polarity (S109); 12-15 are free."

#### C26 — `Core/Menu/menu.c:13828` and `:14012–14013`, **add / modify**

```c
    case ONOFF_TAG_KAT_RING_MODE: return katRingModeNames;   /* S105 P1 A6; S109 SRR */
    case ONOFF_TAG_KAT_POLARITY:  return katPolarityNames;   /* S109 */
```

```c
_Static_assert((sizeof(katRingModeNames) / sizeof(katRingModeNames[0])) - 1u == KAT_RM_COUNT,
               "katRingModeNames must list rng, fmA, fmB, fAB, srA, srB and sAB");
/* S109: the loop polarity names both values (KatranVoice.h KAT_POL_*). */
_Static_assert((sizeof(katPolarityNames) / sizeof(katPolarityNames[0])) - 1u == KAT_POL_COUNT,
               "katPolarityNames must list + and -");
```

The display, clamp, automation maximum and step-edit line follow the tag's count
(`menu_onoffTagNames()`), so no other menu code changes.

#### C27 — `tools/katran/make_init_kat.py:55–80` and docstring `:13–23`, **modify**; `SD_CARD/Instrument/Katran/init.kat` regenerated

```python
    # S105 P1 A8: Osc 2 as today (pwm Rec)
    "kat_b_wave": "2",
    # S109: no slew (instant), loop polarity + (today's sound)
    "kat_slew": "0", "kat_polarity": "0",
```

Docstring: add "slw 0 and pol + (S109, rows 58 and 59)". Run the script (no `--check`) to
rewrite `init.kat`: `kat_slew=0` and `kat_polarity=0` are appended to `[params]`; `kat_slew`
also to `[morph]` (a `ROW`), `kat_polarity` not (a `ROW_SELECT_ONOFF`). Copy it to
`SD_CARD_WT` yourself.

### 2.7 Katran tools and laws (step 2)

#### C28 — `tools/dsp_test/katran_cpu.py`, **modify**

- `CORE` (`:53–54`) gains `'kat_delayReadAS', 'kat_delayReadBS'`.
- `per_sample` (`:115–120`): `max(longest(kat_delayReadA), longest(kat_delayReadAS)) +
  max(longest(kat_delayReadB), longest(kat_delayReadBS)) / 2.0`.
- `blk` (`:141–142`): the same `max()` over the two wrappers' `block_path`.
- The docstring's formula (`:8–24`) says so, with: "S109: each core's delay read is charged
  for its dearer form (the plain or the SRR wrapper, chosen per block)."
- The print at `:170` shows both: `delay A/B {A}/{AS} {B}/{BS}`.

#### C29 — `tools/dsp_test/modules/katran.c`, **modify** the references, **add** laws

- **The dry tap leaves every reference.** At `:630–631`, `:648–649`, `:673–674`,
  `:691–692` and `:1784–1785`, drop the `dry` line and use
  `want = a + (b - a) * fr;`. Also update the KA-DLY comment (`:603–606`, "plus the dry tap"
  → "S109: the timed tap alone") and the file header's KA-DLY line.
- **KA-SOFT (K1):**
  1. `host_running = 1`, `voice_init()`, `V.run = 127`, one `block()`: `V.armed == 1`.
  2. After 30 blocks `V.gr > 0.9`.
  3. With `host_running = 0`, `voice_init()` and 30 blocks leave `V.armed == 0` and silent
     output.
- **KA-COMB (K5a):** with the timed tap at T = 200 and an impulse in the ring, `blkD[0]` holds
  the interpolated tap alone. The reference is the one above.
- **KA-SLEW (K2):**
  - (a) `slw` 0: `pitchCur == base` on every block, and `incA` / `incB` equal a build with the
    slew block removed (the law recomputes them from `base`).
  - (b) `slw` 64 after a second trigger an octave up: `pitchCur` moves by `katSlewStep[64]`
    a block until within a step, then lands.
  - (c) The first trigger after `voice_init()` lands (`pitchJump` 1 → 2 → 0).
- **KA-SRR (K4):**
  - (a) `srA` with Osc 2's wrap flags set at known samples: `blkD[0]` equals a reference S&H
    of the plain timed read, sampled at the flagged positions, ±2 LSB.
  - (b) The same for core B with flags at even and odd full-rate samples (the 32-bit read
    catches both).
  - (c) Entering SRR from `rng`: the first block reads the plain tap until the first flag.
  - (d) `pmQ` is 0 for an SRR core and the delay time keeps its full range.
- **KA-POL (K5b):**
  - (a) `pol` +: `grQ` / `grQStep` equal `32768 gr` / `32768 grStep` bit for bit.
  - (b) From a fresh init with the exciter off, `xfb` 0 (`spr` ≥ 63), one impulse in the
    ring, and `gr` held at 1: the block written under `pol` − is the exact negation of the
    block under `pol` + (two runs from the same state).
  - (c) A switch + → − mid-run ramps the written gain through 0 in one block (the 16th
    sample of core A's block is within 1 LSB of 0 for a constant input).
- **Each new law gets its `G_*` id** in the law table (`:136`).

**Laws whose expectation moves with K5a (re-baselined, not code-fixed):** KA-DLY and the
KT-FM read (above). The level print: record `--level` in `baselines/s109/kat_level.txt`
before (step 0) and after (step 2).

#### C30 — `tools/dsp_test/Makefile` `katran` target (`:2188–2296`), **add** one break build

After `katran_break_warp`: `katran_break_srr` seds `hold = wrap ? posq : hold;` to
`hold = hold;` and must fail KA-SRR:

```make
	mkdir -p build/break_kat_srr
	sed 's/hold = wrap ? posq : hold;/hold = hold;/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_srr/KatranVoice.host.c
	@grep -q 'hold = hold;' build/break_kat_srr/KatranVoice.host.c || \
	  { echo "katran_break_srr: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_srr $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_srr -lm
	@if ./build/katran_break_srr 2>&1 | grep -q 'KA-SRR'; then \
	  echo "katran_break_srr: caught (law KA-SRR fails as expected)"; \
	else echo "katran_break_srr: FAILED"; exit 1; fi
```

Its comment block (added to the target's header comment, after the S105 P1 list): "S109:
katran_break_srr freezes the SRR hold at its entry value (law KA-SRR must fail)."

---

## 3. Drum (steps 3 and 4)

### 3.1 The host harness (step 3, plan Q7 (a))

No host module renders `DrumVoice.c` today: `im_trigger.c` stubs `DrumVoice`, and
`oscillator.c` covers only the typed FM ramp. Step 3 builds one before any Drum source
changes, records today's output, and step 4 must reproduce it.

#### C31 — **add** `tools/dsp_test/modules/drum.c`

**File header (the comment block):**

```c
/*
 * drum.c - host laws DR-* for the Drum engine (S109).
 *
 * What:       compiles the real Core/DSP/Instruments/Drum/DrumVoice.c and its
 *             DSP dependencies (extract.py --body: DecayEg, SlopeEg2, SnapEg,
 *             ResonantFilter, the transient, distortion, BufferTools, the
 *             one-pole, dither, voiceFold and its tables, voiceSpace with
 *             tktFbLpK, and the shared Oscillator host build) over stubs for
 *             the platform (the LFO, the modulation nodes, the instrument
 *             manager's velocity and itp-slot calls, a deterministic
 *             GetRngValue()), and renders a fixed programme: for each
 *             configuration, Drum_initVoice(), the rows written as
 *             InstrumentManager writes them, then 200 blocks of the mixer's
 *             order (filter recalc, Drum_calcVoiceAsync(),
 *             Drum_calcVoiceSyncBlock()) with triggers at blocks 0, 37 and
 *             120 (rst, then fre and itp where the configuration says).
 *             Configurations: osc2_mod_type fm / mix / snc / rng x the stock
 *             (wav) and typed (smp-free: wtb is not loadable on the host, so
 *             the typed path runs through the PWM type) carriers x chain
 *             T+D / WFd / Spc x run rst / fre / itp, with filter_freq at 64
 *             and at 127 (the clamp's edge), filter_reso 80, osc2_mod_amount
 *             90, pitch_envelope_amount 60.
 *             Output: one CRC-32 of the 200 blocks per configuration, printed
 *             one per line ("<config> <crc>"), and with --record FILE written
 *             there.
 *               DR-ZERO   with --check FILE, every CRC equals the recorded
 *                         one: the S109 rows at 0 (osc2_mod_base,
 *                         filter_env_amount) give today's output bit for bit;
 *               DR-CLAMP  filter_freq 127, filter_env_amount 0: g after the
 *                         recalc equals fastTan(M_PI * f) for f = 0.45;
 *               DR-ENV    filter_env_amount 127: the effective cutoff never
 *                         reaches 0.4499 and follows the mod envelope (higher
 *                         on the trigger block than 30 blocks later);
 *               DR-BASE   osc2_mod_base 127, osc2_mod_amount 0: the fm index
 *                         is c^2 = 1 on a decayed envelope (the carrier still
 *                         modulated after the envelope reaches 0), and in
 *                         snc / rng the depth is c^2;
 *               DR-MIXF   mix with c > 0: the modulator gain is min(1, amt + c).
 * Why:        the request: "the sound should be the same when the 2 new params
 *             are zero". No other proof covers DrumVoice.c (plan Q7 (a)); a
 *             CRC per configuration catches any rounding change.
 * Inputs:     --record FILE | --check FILE (DR-ZERO); none (the other laws).
 * Outputs:    a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test drum.
 * Affiliates: DrumVoice.c/.h; InstrumentManager.c (the recalc it mirrors);
 *             tools/dsp_test/baselines/s109/drum_zero.txt.
 */
```

**The filter recalc in the harness.** At step 3 it calls `SVF_recalcFreq()` /
`SVF_recalcFreqSlew()` by `runMode`, as `InstrumentManager.c:3085–3092` does. At step 4 that
one call becomes `Drum_recalcFilter()` (C39). The CRCs are recorded with the step-3 form.

**The row writes.** The harness writes each row the way the descriptor writer does:
- `TYPE_FLT` rows take `value / 127`;
- the special rows call the same setters (`SVF_directSetFilterValue()`, `SVF_setReso()`,
  `SVF_setDrive()`, `osc_setType()`), modelled on `modules/katran.c`'s row helper.

At step 4 it adds the two new rows (both 0 for DR-ZERO).

#### C32 — `tools/dsp_test/Makefile`, **add** the `drum` target; **add** `drum` to `all` (`:83–90`)

```make
# S109: the Drum engine (modules/drum.c, laws DR-ZERO .. DR-MIXF). DR-ZERO
# compares each configuration's CRC with baselines/s109/drum_zero.txt,
# recorded at S109 step 3 before any Drum change; DRUM_RECORD=1 rewrites it
# (only at that step). One break: osc2_mod_base read as 1/127 extra on the
# fm path must fail DR-ZERO.
drum: $(GEN)/Oscillator.host.h $(GEN)/Oscillator.host.c $(GEN)/oscPwmTables.host.h \
	$(GEN)/oscPwmTables.host.c $(GEN)/oscPwmWarp.host.h | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Drum/DrumVoice.h --body --out $(GEN)/DrumVoice.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Drum/DrumVoice.c --body --out $(GEN)/DrumVoice.host.c
	(one --body extraction each for Decay, SlopeEg2, snapEg, ResonantFilter,
	 transientGenerator, distortion, BufferTools, 1PoleLp, dither, voiceFold,
	 voiceFoldTables, voiceSpace; tktFbLpK as the voice_space target does)
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) modules/drum.c $(CAT_HOST_SRC) -o build/drum -lm
	./build/drum $(if $(DRUM_RECORD),--record,--check) baselines/s109/drum_zero.txt
```

The extraction list is written out in full at the step. The break build is added at step
4, once the row exists.

### 3.2 Rows, pages and labels (D1, step 4)

**Two steps.** Step 4 lands the two Drum rows (43, 44; count 45). The `spc_tone` parts of
C33–C37 (count 46, `DRUM_IDX_SPC_TONE`, the enum's third entry, the third row, the mix
page's cell 4) land with step 5 (§4), with its seed. They are written here so the Drum table
is read in one place.

#### C33 — `Core/DSP/Instruments/Drum/DrumParameters.h:14` and `:27`, **modify / add**

```c
#define DRUM_PARAM_DESCRIPTOR_COUNT 46u /* S088: + osc1_run. S089 P2: + voice_chain. S109: + osc2_mod_base, filter_env_amount, spc_tone. */
```

```c
/* S109: the Spc tone row's index, for its reset seed (InstrumentManager.c
 * instrumentManager_rowSeeds[]); asserted against DRUM_PARAM_SPC_TONE. */
#define DRUM_IDX_SPC_TONE 45u
```

#### C34 — `DrumParameters.c:234–235` (enum), `:238–241` (asserts), **add**

```c
    DRUM_PARAM_VOICE_CHAIN, /* S089 P2: appended; preserve all prior IDs. */
    DRUM_PARAM_OSC2_MOD_BASE,     /* S109: appended (43) */
    DRUM_PARAM_FILTER_ENV_AMOUNT, /* S109: appended (44) */
    DRUM_PARAM_SPC_TONE,          /* S109: appended (45) */
    DRUM_PARAM_COUNT
```

```c
_Static_assert(DRUM_PARAM_SPC_TONE == DRUM_IDX_SPC_TONE,
               "DRUM_IDX_SPC_TONE must name the spc_tone row (S109)");
```

#### C35 — `DrumParameters.c:256` and `:273`, **modify** (short labels)

```c
    ROW("osc2_mod_amount", CAT_FM, LONG_AMOUNT, SHORT_FM, DTYPE_0B127, MOD_0_127, fmModAmount, TYPE_FLT),
```

```c
    ROW_SPECIAL("pitch_envelope_amount", CAT_PITCH_MOD, LONG_AMOUNT, SHORT_PIT, DTYPE_0B127, MOD_0_127, egPitchModAmount, TYPE_FLT, IM_SPECIAL_PITCH_EG_AMOUNT),
```

Comment block, one above the two rows (as a two-line note above `osc2_mod_amount`):

```c
    /* S109: osc2_mod_amount reads "fm" (it now sits on the mod page beside the
     * pitch envelope, whose amount reads "pit"); the fm page's "amt" is the
     * constant depth, osc2_mod_base. Keys, indices and laws unchanged. */
```

#### C36 — `DrumParameters.c`, **add** three rows after `:403` (the `voice_chain` row)

```c
    /*
     * osc2_mod_base: amt on the fm page, the constant FM depth (S109; 43).
     *
     * What:       c = row / 127, a modulation depth that does not follow the
     *             mod envelope, the floor under it: fm index amt^2 x env + c^2
     *             (the modulator at gain 1 while c > 0); snc and rng depth
     *             amt^2 x env + c^2; mix's modulator gain min(1, amt + c).
     *             c = 0 is today's every mode, bit for bit (DR-ZERO).
     * Why:        "the 'amt' on the 'fm' page should be the constant, non-
     *             envelope controlled depth of fm (this is the minimum fm
     *             amount, so zero for this maintains the current operation)"
     *             (S109). Appended: every existing index, automation ID, token,
     *             NRPN ID and Learn row is unchanged; a file without the key
     *             loads 0.
     * Accessors:  Drum_calcVoiceAsync() (the derived gain and depth, per block,
     *             so an LFO or velocity overlay on either row is current).
     */
    ROW("osc2_mod_base", CAT_FM, LONG_AMOUNT, SHORT_FM_AMNT, DTYPE_0B127, MOD_0_127, fmModBase, TYPE_FLT),
    /*
     * filter_env_amount: env on the filter page's screen 2 (S109; 44).
     *
     * What:       a = row / 127: the mod envelope (the pitch / FM decay
     *             envelope, 1 at each trigger) raises the cutoff by
     *             a x 0.45 x env, the addition clamped so the cutoff stays below
     *             0.4498 (the ZDF's stability rule reads f >= 0.4499). Unipolar;
     *             0 is today's cutoff bit for bit (the addition is +0.0f, DR-CLAMP).
     * Why:        "amount for mod env to filter" (S109). Appended; a file
     *             without the key loads 0.
     * Accessors:  Drum_recalcFilter() (once a block, through
     *             instrumentManager_recalcSlotFilter()).
     */
    ROW("filter_env_amount", CAT_FILTER, LONG_ENV_MOD, SHORT_ENV, DTYPE_0B127, MOD_0_127, fltEnvAmount, TYPE_FLT),
    /* spc_tone: §4 (the Spc chain's bipolar tone, seeded 63). */
    ROW("spc_tone", CAT_SPACE, LONG_TONE, SHORT_TON, DTYPE_PM63, MOD_PM63, space.tone, TYPE_UINT8),
```

#### C37 — `DrumParameters.c:425`, `:426`, `:429`, `:437` (pages), **modify**

| Page | Line | Now | After |
|---|---|---|---|
| mod | `:425` | `DECAY, SLOPE, AMOUNT, SKIP, DEST, AMOUNT(velo), VOL_ON_OFF, …` | `DRUM_PARAM_PITCH_ENVELOPE_DECAY, …SLOPE, …AMOUNT, DRUM_PARAM_OSC2_MOD_AMOUNT, …` (cell 3: the SKIP becomes `fm`) |
| fm | `:426` | `OSC2_MOD_AMOUNT, OSC2_PITCH_COARSE, OSC2_WAVE, OSC2_MOD_TYPE` | `DRUM_PARAM_OSC2_MOD_BASE, …COARSE, …WAVE, …MOD_TYPE` |
| filter | `:429` | `FREQ, RESO, TYPE, DRIVE, EMPTY ×12` | cell 4: `DRUM_PARAM_FILTER_ENV_AMOUNT` |
| mix | `:437` | `VOL, PAN, DECIMATION, DRIVE, EMPTY ×12` | cell 4: `DRUM_PARAM_SPC_TONE` (§4) |

Comment above the table (after `:422`):

```c
    /* S109: mod page screen 1 reads dec slp pit fm (osc2_mod_amount moved from
     * the fm page into the former skip cell); the fm page's first cell is the
     * constant depth osc2_mod_base (amt); the filter page gains screen 2 with
     * env; the mix page's screen 2 holds spc_tone (spt under Spc, "---"
     * otherwise). No row index changes. */
```

#### C38 — `Core/Menu/menu.h:443–447` and `Core/Menu/MenuLabels.c:97–98`, **add**

```c
    /* S106 P7 */
    SHORT_GEN, SHORT_ATO,
    /* S109: the Drum mod page's pitch-envelope amount ("pit") and FM amount
     * ("fm"), told apart from velocity's "amt" (MenuLabels.c, same position). */
    SHORT_PIT, SHORT_FM,
    SHORT_LABEL_COUNT
```

```c
    /* S106 P7: menu.h SHORT_GEN, SHORT_ATO. */
    {"gen"},{"ato"},
    /* S109: menu.h SHORT_PIT, SHORT_FM. */
    {"pit"},{"fm"},
```

`SHORT_LABEL_COUNT` goes 225 → 227 (≤ 256, `MenuLabels.c:222`).

### 3.3 The voice (D2, D3 and the funding, step 4)

#### C39 — `DrumVoice.h`, **add** after `:327` (`float lastFmDepth;`) and after `:368` (the prototypes)

```c
	/*
	 * The constant FM depth and the filter envelope (S109).
	 *
	 * What:       fmModBase: osc2_mod_base / 127 (c), the row's float.
	 *             fltEnvAmount: filter_env_amount / 127 (a), the row's float.
	 *             fmModGain: this block's modulator gain for fm and mix
	 *             (fm: amt, or 1 while c > 0; mix: amt, or min(1, amt + c)).
	 *             fmC2: c^2, added to snc and rng's depth.
	 *             modEnv: this block's mod (pitch / FM decay) envelope value,
	 *             which the next block's filter recalc reads.
	 * Why:        an LFO or velocity overlay writes the row floats directly
	 *             (modNode_updateValuePolarity()), so the derived values are
	 *             formed every block in Drum_calcVoiceAsync() and stored here
	 *             (nothing is kept live across a render call: MEMORY.md, S086
	 *             P3).
	 * RAM:        20 B (712 -> 732), inside the 1,264 B slot reserve.
	 * Accessors:  Drum_calcVoiceAsync(), Drum_calcVoiceSyncBlock(),
	 *             Drum_modEnvDepth(), Drum_recalcFilter().
	 */
	float fmModBase;
	float fltEnvAmount;
	float fmModGain;
	float fmC2;
	float modEnv;
```

```c
/*
 * The Drum's filter coefficient for the block (S109).
 *
 * What:       fe = f + min(a x 0.45 x modEnv, max(0, 0.4498 - f)), then
 *             g = fastTan(M_PI x fe) (rst) or g += 0.28 (fastTan(M_PI x fe) - g)
 *             (fre / itp), the two forms of SVF_recalcFreq() /
 *             SVF_recalcFreqSlew() on fe in place of filter.f. filter.f
 *             itself is not changed (the writers and the ZDF's stability rule
 *             keep reading the knob).
 * Why:        the mod envelope to cutoff (filter_env_amount). At a = 0 the
 *             addition is +0.0f, so fe == f and g has today's bits (DR-ZERO,
 *             DR-CLAMP: f reaches 0.45 at cutoff 127, so the clamp acts on the
 *             addition only). modEnv is the previous async's value: the recalc
 *             runs before the asyncs (mixer.c:1459-1468), one block (0.73 ms)
 *             late.
 * Cost:       a call, two loads, a multiply-add, a subtract, a max, a min, an
 *             add a block, beside the fastTan() the recalc already made.
 * Accessors:  instrumentManager_recalcSlotFilter() (the Drum case).
 */
void Drum_recalcFilter(DrumVoice *voice) __attribute__((noinline));
```

#### C40 — `DrumVoice.c:188`, **add** after `voice->lastFmDepth = 0.0f;`

```c
	/* S109: the constant FM depth and the filter envelope start at 0 (the
	 * rows' reset values; the slot reset memset already cleared them). */
	voice->fmModBase = 0.0f;
	voice->fltEnvAmount = 0.0f;
	voice->fmModGain = 0.0f;
	voice->fmC2 = 0.0f;
	voice->modEnv = 0.0f;
```

#### C41 — `DrumVoice.c:493–509`, **modify** (the mod envelope block)

```c
	/*
	 * Mod envelope: osc2 mod amount x the pitch envelope (S085 P1 follow-up;
	 * S109: the constant depth and the filter envelope).
	 *
	 * What:       osc.fmMod = amt x env (env = egPitchVal, the PitchMod decay
	 *             envelope: 1 at each trigger, decaying to 0); the PitchMod
	 *             amount (egPitchModAmount) scales only the pitch sweep.
	 *             S109, with c = fmModBase:
	 *               fmC2 = c^2;
	 *               fm with c > 0: osc.fmMod = amt x (amt x env) + c^2 and the
	 *                 modulator at gain 1, so the index is amt^2 env + c^2,
	 *                 never below c^2;
	 *               fm with c = 0: today's osc.fmMod and gain amt;
	 *               mix: gain amt, or min(1, amt + c) while c > 0;
	 *               snc / rng: osc.fmMod as today; Drum_modEnvDepth() adds
	 *                 fmC2 (exact + 0.0f at c = 0);
	 *               modEnv = env (the next block's filter recalc).
	 * Why:        fm reads osc.fmMod as its FM depth on a modulator block
	 *             already scaled by fmModGain. The association amt x (amt x
	 *             env) is kept: (amt x amt) x env rounds differently. Both
	 *             selects run every block (constant cost).
	 * Accessors:  calcNextOscSampleFmBlock() / osc_renderTypedFmRamp() (fm);
	 *             Drum_modEnvDepth() (snc, rng); the mix branch;
	 *             Drum_recalcFilter() (modEnv); lastFmDepth stores osc.fmMod.
	 */
	{
		const float amt = voice->fmModAmount;
		const float c = voice->fmModBase;
		const float envAmt = amt * egPitchVal;
		const uint8_t base = (uint8_t)(c > 0.0f);

		voice->fmC2 = c * c;
		voice->osc.fmMod = (base && voice->modMode == DRUM_MOD_FM)
		                 ? amt * envAmt + voice->fmC2 : envAmt;
		voice->fmModGain = !base ? amt
		                 : ((voice->modMode == DRUM_MOD_MIX) ? fminf(1.0f, amt + c) : 1.0f);
		voice->modEnv = egPitchVal;
	}
```

(The `envAmt` expression is today's `voice->fmModAmount * egPitchVal`.)

#### C42 — `Drum_modEnvDepth()` `:570–596`, **modify**

Body: `return voice->fmModAmount * voice->osc.fmMod + voice->fmC2;`. Comment: add after
"What:" "S109: + fmC2 (c^2, the constant depth osc2_mod_base), so the depth never falls
below c^2; at c = 0 it is + 0.0f, exact." Cost line: "one multiply and one add per block".

#### C43 — `:687`, `:691`, `:693` (mix) and `:765` (fm), **modify**

`voice->fmModAmount` → `voice->fmModGain` on all four lines (mix: the modulator gain and both
`1.f - …`; fm: the modulator gain). The branch comment at `:626–655` gains: "S109: fm and mix
take the modulator gain from fmModGain (Drum_calcVoiceAsync()): amt, as before, while
osc2_mod_base is 0."

#### C44 — `:839–840` and `:860–861`, **modify** (the funding: one VDIV less a block)

```c
				dStep = (newDepth - d0) * (1.0f / (float)(OUTPUT_DMA_SIZE - 1u));
```

```c
						const float dstep = (1.0f - start) * (1.0f / (float)(OUTPUT_DMA_SIZE - 1u));
```

Comment block, above the first (it covers both):

```c
				/*
				 * The ramp's step by a constant (S109).
				 * What:  (end - start) x 1/31, where it was / (size - 1).
				 * Why:   size is always OUTPUT_DMA_SIZE (mixer.c is the
				 *        only caller of the render, instrumentManager_
				 *        calcSlotSyncBlock(..., OUTPUT_DMA_SIZE)), so the
				 *        per-block division (a VDIV, about 14 cycles, on
				 *        every fm block including the Drum's dearest path)
				 *        was a constant. Idle (rst, or no armed ramp) the
				 *        numerator is exactly 0 and the step 0 either way;
				 *        an armed fre / itp ramp differs by at most one
				 *        rounding. This saving pays for the constant FM
				 *        depth and the filter envelope (S109, plan D6 (a)).
				 */
```

The `size > 1u ?` guards go: the render is always 32 samples. A `_Static_assert(OUTPUT_DMA_SIZE > 1u, …)`
beside the first form keeps the constant meaningful.

#### C45 — `DrumVoice.c`, **add** `Drum_recalcFilter()` before `Drum_calcVoiceSyncBlock()` (`:597`)

```c
/* Contract: DrumVoice.h (S109). OSC_RUN_FILTER_SLEW's value (0.28,
 * ResonantFilter.c) is repeated here as DRUM_FILTER_SLEW: the two must match. */
#define DRUM_FILTER_SLEW    0.28f
#define DRUM_FE_CEIL        0.4498f
void Drum_recalcFilter(DrumVoice *voice)
{
	const float f = voice->filter.f;
	const float add = fminf(voice->fltEnvAmount * 0.45f * voice->modEnv,
	                        fmaxf(0.0f, DRUM_FE_CEIL - f));
	const float fe = f + add;

	if (voice->runMode != OSC_RUN_RST)
		voice->filter.g += DRUM_FILTER_SLEW * (fastTan(M_PI * fe) - voice->filter.g);
	else
		voice->filter.g = fastTan(M_PI * fe);
}
```

`fastTan()` is ITCM (`ResonantFilter.c:95`, not static). No header declares it today, so
C45a adds the declaration. Calling it from flash edits no section attribute. `USE_SHAPER_NONLINEARITY` is 0 (`ResonantFilter.h:57`),
so there is no shaper refresh to repeat. The expression `fastTan(M_PI * fe)` is exactly
the recalc's own (`M_PI * filter->f`). DR-ZERO checks this in the host build;
`elf_blockpath.py` shows the device form at step 4.

#### C45a — `Core/DSPAudio/ResonantFilter.h:121`, **add** after `void SVF_recalcFreq(ResonantFilter* filter);`

```c
/*
 * The filter's tangent (Pade form, ITCM; S109: declared here).
 * What:       fastTan(x) ~ tan(x) for 0 <= x <= pi x 0.45, the form every
 *             coefficient recalc uses (g = fastTan(M_PI x f)).
 * Why:        Drum_recalcFilter() forms g on its own cutoff (the knob plus the
 *             mod envelope) with exactly the recalc's expression; the
 *             definition and its section are unchanged (ResonantFilter.c).
 */
float fastTan(float x);
```

#### C46 — `InstrumentManager.c:3085–3092`, **modify** (the Drum case)

```c
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        /* S109: the Drum's coefficient includes the mod envelope's cutoff
         * amount (Drum_recalcFilter(): fre / itp slewed, rst instant, as
         * below; amount 0 is today's g) */
        if (voice)
            Drum_recalcFilter(voice);
        break; }
```

The function's header comment (`:3070–3083`) gains: "S109: the Drum case calls
Drum_recalcFilter() (the same two forms on f plus the mod envelope's amount)."

### 3.4 Step 4's gates

1. **DR-ZERO**, DR-CLAMP, DR-ENV, DR-BASE and DR-MIXF pass.
2. **The break build is caught:** `osc2_mod_base` read as `c + 1/127` on fm must fail DR-ZERO.
3. **The funding.** Record before and after, both with `tools/alkaline/control_cost.py` and
   `elf_blockpath.py`, VDIV counted apart:
   - `Drum_calcVoiceAsync`'s per-block path;
   - the fm branch's per-block path inside `Drum_calcVoiceSyncBlock` (typed and stock);
   - the recalc's (the inlined `instrumentManager_recalcSlotFilter` plus
     `Drum_recalcFilter`).
   
   The rule is: (Δ instructions) + 14 × (Δ VDIV) ≤ 0 on the dearest path (typed fm). If it
   is > 0, **stop and report** (plan D6 (a)).
4. **No other loop moves:** `ui_os_check` against `baselines/s109/ui_os`. The expected
   differences are the path lines of `Drum_calcVoiceAsync` and of the mixer if the inlined
   recalc changes, and **no** loop.
5. **CrumpBit stays put:** `crumpbit_cpu_check` ≤ 184.
6. **The tag classifier passes:** `make -C tools/dsp_test special_tags`. `osc2_mod_base`,
   `filter_env_amount` and `spc_tone` classify as plain rows.

---

## 4. Spc spatializer (step 5)

### 4.1 `Core/DSPAudio/voiceSpace.h`

#### C47 — `:85–98` (the struct's comment) and `:110–116` (`voiceSpace_init()`), **modify**

```c
 *             time, tone, level
 *                    the row bytes of transient_freq, spc_tone (S109: its own
 *                    row in each engine, bound to this byte; before S109 the
 *                    tone was the instrument_decimation byte) and
 *                    instrument_drive, stored by their writers in every chain
 *                    so a switch to Spc finds them current. tone is bipolar:
 *                    63 flat, below a low-pass, above a high-pass in the
 *                    feedback (vs_block()). Spread (transient_wave) and
 *                    feedback (transient_vol) are read from the engine's
 *                    transGen, whose writers store them exactly.
 *             lp     the tone pole's state, Q15 x 2 (the time tap << 15; S109:
 *                    the time tap alone, it was the two taps' mean).
```

```c
 * What:       line NULL, wi 0, lp 0, the right block silent; the row bytes
 *             take their defaults (time 64, tone 63 = flat (S109), level 0:
 *             the row writers overwrite them on every apply).
```

### 4.2 `Core/DSPAudio/voiceSpace.c`

#### C48 — `:52–71`, **add** the accumulating form of `SMULWT`

```c
#define VS_SMLAWT(a, b, c) __smlawt((a), (b), (c))
```

(in the `__ARM_FEATURE_DSP` branch) and, in the portable branch:

```c
static inline int32_t VS_SMLAWT(int32_t a, int32_t b, int32_t c)
{
	return c + VS_SMULWT(a, b);
}
```

Comment (the existing DSP-primitives block, `:40–51`, add): "S109: VS_SMLAWT(a, b, c) = c + VS_SMULWT(a, b) (the tone's two-term feedback)."

#### C49 — **add** after `vspaceTime[]` (`:117`)

```c
/*
 * The high-pass side of the tone (S109, spc_tone above 63).
 *
 * What:       vspaceHpK[i], i = 0..63 for spc_tone 64..127: the one-pole's k =
 *             1 - exp(-2 pi f / fs) for f = 30 Hz x 100^(i / 63) (30 Hz .. 3 kHz,
 *             log), REAL_FS 44,108 Hz; the feedback then takes the time tap
 *             minus the one-pole's low-pass (a first-order high-pass).
 * Why:        the low-pass side reuses tktFbLpK[] (600 Hz .. 16 kHz, the
 *             Tetrakt's S1 law) at twice the distance from 63; a high-pass
 *             needs its corner low at the flat end and no higher than ~3 kHz
 *             at the far end, or the feedback empties (by ear: 30 Hz .. 3 kHz).
 * Source:     python3 -c "import math;print([1-math.exp(-2*math.pi*30*100**(i/63)
 *             /44108.07291666667) for i in range(64)])" (values to 6 decimals).
 */
static const float vspaceHpK[64] = { /* the 64 values, 4 per line */ };
```

#### C50 — `VsBlock` (`:119–133`) and `vs_block()` (`:135–167`), **modify**

Comment block (replaces `:119–129`):

```c
/*
 * The block's coefficients (S101 P3 §6.3; S109: the bipolar tone and the
 * single-tap feedback).
 *
 * What:       tL = vspaceTime[time]; tR = max(tL x (1 - 0.5 spread / 127), 32);
 *             the integer delays dL, dR and the Q15 fractions packed fL | fR
 *             << 16; fb = (feedback x 127 - 63) x 0.97 / 64, clamped to +-0.97.
 *             S109, the tone t = spc_tone:
 *               t < 63: low-pass,  k = tktFbLpK[1 + 2t], alpha 0, beta 1;
 *               t = 63: flat,      k = tktFbLpK[127] (unused), alpha 1, beta 0;
 *               t > 63: high-pass, k = vspaceHpK[t - 64], alpha 1, beta -1;
 *             the feedback is fb (alpha m + beta lp), m the time tap, lp its
 *             one-pole (lp += k (m - lp)). Packed Q15 pairs:
 *               ab   = alpha fb | beta fb << 16,
 *               kslv = k | slv << 16 (slv = level / 127);
 *             the ramp g (Q30) and its step (g1 - g0) / 31.
 *             The read starts rl, rr in [1, VSPACE_RING] (voiceSpace.h).
 * Why:        S109 (plan §4, Q5 (b)): "bipolar tone control for spatialize
 *             instead of unipolar low pass" and "more comb": the feedback
 *             takes the time tap alone (the spread tap only widens the
 *             output), so the loop is one comb at tim at every spread; the
 *             two taps' mean blurred two combs whose peaks did not line up.
 *             The three tone forms are one loop (the same instructions at
 *             every value: constant CPU).
 */
typedef struct {
	const int16_t *rl, *rr;
	int32_t fLR, ab, kslv, g, dg;
} VsBlock;
```

`vs_block()` body changes (the rest of the function is unchanged):

```c
	{
		const uint8_t t = (uint8_t)(sp->tone & 127u);
		const float k = (t < 63u) ? tktFbLpK[1u + 2u * t]
		              : ((t == 63u) ? tktFbLpK[127] : vspaceHpK[t - 64u]);
		const float al = (t < 63u) ? 0.0f : 1.0f;
		const float be = (t < 63u) ? 1.0f : ((t == 63u) ? 0.0f : -1.0f);

		fbq = (int32_t)(al * fb * 32767.0f);
		b->ab = (int32_t)(((uint32_t)fbq & 0xFFFFu) |
		                  ((uint32_t)(int32_t)(be * fb * 32767.0f) << 16));
		b->kslv = ((int32_t)(k * 32767.0f) & 0xFFFF) | (slv << 16);
	}
```

(replacing `b->fbslv = …` at `:157` and `b->fbK = …` at `:158`; `slv` is computed as now at
`:156`).

#### C51 — `voiceSpace_init()` `:210`, **modify**: `sp->tone = 63u;` with the comment "S109: flat (the tone is bipolar)".

#### C52 — the two loops, `:248–275` and `:305–333`, **modify** (the same three lines in each)

```c
			const int32_t m15 = tl << 15;   /* S109: the time tap alone */

			rl++;
			rr++;
			g += dg;
			lp += VS_SMULWB(m15 - lp, kslv) << 1;
			*ww++ = (int16_t)VS_SSAT16(x + (VS_SMLAWT(lp, ab, VS_SMULWB(m15, ab)) >> 14));
			*p++ = (int16_t)VS_SSAT16(x + VS_SMULWT(tl << 1, kslv));
			*q++ = (int16_t)VS_SSAT16(x + VS_SMULWT(tr << 1, kslv));
```

with the locals `const int32_t fLR = b.fLR, ab = b.ab, kslv = b.kslv, dg = b.dg;`. The
frame comments (`:230–238`, `:285–289`) become:

```c
	 * Per sample: x = buf x g (Q30); the taps a + f (b - a), b the older
	 * sample; S109: m = the time tap; lp += k (m - lp) in Q15 x 2 (m << 15);
	 * ring = sat16(x + fb (alpha m + beta lp)) (one SMULWB and one SMLAWT on
	 * the packed ab); L = sat16(x + slv tL), R = sat16(x + slv tR). Reads
	 * before the write in each frame, so a tap of the longest delay reads
	 * the old sample of the slot this frame overwrites.
```

**Range.** `m15` ≤ 32,767 × 2^15 < 2^30, as `(tl + tr) << 14` was. `m15 − lp` < 2^31, as
before. The two products are each < 2^29, so their sum fits.

**Gate.** The linked loops must be ≤ **48 / 54** (`elf_loopdump.py`, `ui_os_check`). The
form is +1 `SMLAWT` and −1 add (the mean), with the same two packed coefficient registers as
today.
- If either loop is longer, try first a per-form check of the spilled values. The loop
  already reloads 7 values from the stack.
- If that fails, the fallback is **S2 alone**: `ab` becomes the single `fb` (the old
  `SMULWB(lp, fb)`), the tone is LP-only on the new row (byte 63 and above flat). **Stop and
  report.**

### 4.3 The rows (the four engines)

#### C53 — `SnareParameters.h:14`, `CymbalParameters.h:14`, `HiHatParameters.h:14`, **modify**; each header **add** an IDX macro after its `*_IDX_VOICE_CHAIN`

| Engine | Count | IDX macro |
|---|---|---|
| Snare | 42 → 43 | `#define SNARE_IDX_SPC_TONE 42u` |
| Cymbal | 43 → 44 | `#define CYMBAL_IDX_SPC_TONE 43u` |
| HiHat | 43 → 44 | `#define HIHAT_IDX_SPC_TONE 43u` |
| Drum | 45 → 46 (C33) | `DRUM_IDX_SPC_TONE 45u` (C33) |

Each macro's comment: "S109: the Spc tone row's index, for its reset seed
(InstrumentManager.c instrumentManager_rowSeeds[]); asserted against the enum."

#### C54 — `SnareParameters.c:228–229`, `CymbalParameters.c:227–228`, `HiHatParameters.c:230–231` (enums), **add**; their asserts **add**; rows after `:383`, `:382`, `:386`, **add**; mix pages `:415`, `:413`, `:419`, cell 4, **modify**

```c
    SNARE_PARAM_SPC_TONE,         /* S109: appended (42) */
```

```c
_Static_assert(SNARE_PARAM_SPC_TONE == SNARE_IDX_SPC_TONE,
               "SNARE_IDX_SPC_TONE must name the spc_tone row (S109)");
```

The row (the same in all four; the Drum's is C36), with this comment block:

```c
    /*
     * spc_tone: the Spc chain's tone, bipolar (S109).
     *
     * What:       stored 63 = flat (the feedback takes the time tap unfiltered);
     *             below 63 a low-pass closing toward ~600 Hz, above 63 a
     *             high-pass opening toward ~3 kHz (voiceSpace.c vs_block()).
     *             Shown as spt (DTYPE_PM63: -63 .. +63) while the chain is Spc,
     *             "---" in T+D and WFd (instrumentManager_cellInactive()).
     *             A plain row (morphed, automatable, an LFO / velocity target),
     *             bound to the engine's space.tone byte.
     * Why:        "bipolar tone control for spatialize ... instead of unipolar
     *             low pass" (S109, plan Q5 (b)). Before S109 the tone was the
     *             instrument_decimation byte, whose stored values (127 in the
     *             library's Drums, 0 at a reset) cannot be a bipolar centre.
     *             Appended; a file without the key loads 63 (the per-row seed,
     *             InstrumentManager.c instrumentManager_rowSeeds[]), so every
     *             patch saved before S109 starts flat.
     * Accessors:  vs_block() (the byte); menu.c menu_spaceRole() (the spt label).
     */
    ROW("spc_tone", CAT_SPACE, LONG_TONE, SHORT_TON, DTYPE_PM63, MOD_PM63, space.tone, TYPE_UINT8),
```

Each mix page's cell 4 (the first cell of screen 2): `<ENGINE>_PARAM_SPC_TONE`, with the
comment "S109: spc_tone on screen 2 (spt under Spc)".

### 4.4 The per-row seed (Q11 (b))

#### C55 — `InstrumentManager.c`, **add** before `instrumentManager_resetSlot()` (`:1343`)

```c
/*
 * Per-row reset values (S109, plan Q11 (b)).
 *
 * What:       instrumentManager_rowSeeds[]: { type, row, value } for the rows
 *             whose reset value is not 0; instrumentManager_seedRows() writes
 *             each of the slot type's entries into the Normal, Morph and
 *             interpolation images after the reset's own zeroing.
 *             Entries: the Spc tone (spc_tone = 63, flat) of Drum, Snare,
 *             Cymbal and HiHat.
 * Why:        every load stages through instrumentManager_resetSlot() and then
 *             overwrites only the keys the file has, so a row's reset value is
 *             what a file without its key loads. "0 = today's sound" forces
 *             new rows to be unipolar; a seed lets a bipolar row load at its
 *             centre. Rows already shipped keep 0. No migration: a seed only
 *             affects files that lack the key. The S107 P2 family seed
 *             (instrumentManager_seedFamilyRows(), rows a family member holds
 *             beyond its own count) stays as it is.
 * Cost:       flash only (3 B a row); the loop runs at a reset (foreground).
 * Accessors:  instrumentManager_resetSlot().
 * Affiliates: the *_IDX_SPC_TONE macros (each engine's Parameters.h);
 *             tools/dsp_test/modules/storage_family.c SF-ROWSEED.
 */
typedef struct {
    uint8_t type;
    uint8_t row;
    uint8_t value;
} instrument_row_seed_t;

static const instrument_row_seed_t instrumentManager_rowSeeds[] = {
    { INSTRUMENT_TYPE_DRM, DRUM_IDX_SPC_TONE,   63u },
    { INSTRUMENT_TYPE_SNR, SNARE_IDX_SPC_TONE,  63u },
    { INSTRUMENT_TYPE_CYM, CYMBAL_IDX_SPC_TONE, 63u },
    { INSTRUMENT_TYPE_HAT, HIHAT_IDX_SPC_TONE,  63u },
};

static void instrumentManager_seedRows(kit_instrument_slot_t *slot,
                                       instrument_type_t type)
{
    uint8_t i;

    for (i = 0u; i < (uint8_t)(sizeof(instrumentManager_rowSeeds) /
                               sizeof(instrumentManager_rowSeeds[0])); i++) {
        const instrument_row_seed_t *const s = &instrumentManager_rowSeeds[i];

        if (s->type != (uint8_t)type)
            continue;
        slot->parameter_images.instrument_parameters[s->row] = s->value;
        slot->parameter_images.morph_instrument_parameters[s->row] = s->value;
        slot->parameter_images.morph_interpolation[s->row] = s->value;
    }
}
```

#### C56 — `instrumentManager_resetSlot()` `:1405`, **add** after `instrumentManager_seedFamilyRows(slot, type);`

```c
    /* S109: rows whose reset value is not 0 (instrumentManager_rowSeeds[]). */
    instrumentManager_seedRows(slot, type);
```

### 4.5 The `srt` byte and the menu

#### C57 — `InstrumentManager.c:6392–6404` (`INSTRUMENT_BIND_SLOT_DECIMATION`), **modify**

Remove `VoiceSpace *sp;`, the comment at `:6398–6399` and the lines `sp = …` / `if (sp) sp->tone = …`.
The case becomes:

```c
    case INSTRUMENT_BIND_SLOT_DECIMATION:
        if (slot >= INSTRUMENT_SLOT_COUNT)
            return 0u;
        /* S109: srt only; the Spc tone is its own row (spc_tone, bound to the
         * voice's space.tone). The mixer runs no SRR for an Spc slot, so this
         * byte has no effect under Spc (its cell shows "---" there). */
        mixer_decimation_rate[slot] =
            valueShaperI2F((uint8_t)((value > 127u) ? 127u : value), -0.7f);
        return 1u;
```

#### C58 — `instrumentManager_cellInactive()` `:3456–3479`, **add** before the Colloid test (`:3474`)

```c
    /*
     * S109: the drum family's chain-dependent cells. Under Spc the SRR is off
     * (instrumentManager_slotUsesSrr()), so instrument_decimation (srt) has no
     * effect; in T+D and WFd the Spc tone (spc_tone) has none. Keyed by the
     * binding kind and the file key, as menu_spaceRole().
     */
    if (descriptor) {
        const instrument_type_t e = instrumentManager_typeEngine(instrumentManager_slotType(slot));

        if (e == INSTRUMENT_TYPE_DRM || e == INSTRUMENT_TYPE_SNR ||
            e == INSTRUMENT_TYPE_CYM || e == INSTRUMENT_TYPE_HAT) {
            const uint8_t spc = (uint8_t)(instrumentManager_slotVoiceChain(slot) ==
                                          VOICE_CHAIN_SPACE);

            if (descriptor->runtime.kind == INSTRUMENT_BIND_SLOT_DECIMATION)
                return spc;
            if (strcmp(descriptor->file_key, "spc_tone") == 0)
                return (uint8_t)!spc;
            return 0u;
        }
    }
```

#### C59 — `menu.c` `menu_spaceRole()` `:13657–13658` and its comment `:13612–13636`, **modify**

```c
    if (strcmp(descriptor->file_key, "spc_tone") == 0)
        return MENU_SPC_TONE;
```

(in place of the `instrument_decimation` test). Comment: "instrument_decimation = tone
(`spt`)" becomes "spc_tone = tone (`spt`; S109: its own row, bipolar, on the mix page's
screen 2; the srt cell shows "---" under Spc)". In the Why paragraph, replace "The mix-page
cells read spt and spc, never empty (your decision)" with "S109: the mix page reads vol pan
--- spc | spt under Spc (the tone is its own row; plan §R3.6)".

`menu_formatSpaceValue3()` is unchanged. The tone's text is its dtype's (`DTYPE_PM63`), so
the role's `return 0` falls through to it.

### 4.6 Tests

#### C60 — `tools/dsp_test/modules/voice_space.c`, **modify**

- `ref_block()` (`:86–120`) mirrors C50 / C52. It computes `alpha`, `beta` and `k` from
  `sp->tone` with the same three-way law, and its loop is
  `r->lp += VS_SMULWB((tl << 15) - r->lp, kslv) << 1;` and the ring write
  `x + (VS_SMLAWT(r->lp, ab, VS_SMULWB(tl << 15, ab)) >> 14)`. It also needs the
  `vspaceHpK` table: extract it as the `voice_space` target extracts `tktFbLpK`, with
  `--object vspaceHpK` from `voiceSpace.c`.
- **The laws that meant "tone open" (127)** use 63 (flat) now: SP-FB (`:233`, `:246`),
  SP-DC and the level-0 laws (`:265`, `:277`). SP-RING's sweep (`:140`) already covers
  every byte, so it covers all three forms.
- **New SP-TONE:**
  - (a) 63: the ring write equals `x + fb·tl` (the flat form), against a reference with no
    pole.
  - (b) 0..62: the feedback's steady response to a sine at 5 kHz falls as the byte falls (LP).
  - (c) 64..127: the response at 50 Hz falls as the byte rises (HP), and at 127 the loop
    still rings at 5 kHz.
- **New SP-COMB:** spread 127, feedback +0.9, tone 63: the impulse response's echoes are at
  multiples of tL only (none at tR), the S2 change.

#### C61 — `tools/dsp_test/Makefile` `storage_family` (`:1307–1318`) and `modules/storage_family.c`, **modify**

- The extraction gains `--func instrumentManager_seedRows --object instrumentManager_rowSeeds
  --typedef instrument_row_seed_t`.
- The module defines the four `*_IDX_SPC_TONE` stand-ins next to its other host stand-ins
  (`storage_family.c:86–102`), with the firmware values.
- **New SF-ROWSEED:** a reset of each drum-family type writes 63 at its tone row in all three
  images; every other type's images are untouched there; and an Instrument file without the
  key, parsed into a reset slot, keeps 63.

### 4.7 Step 5's gates

1. **The Spc loops** are ≤ 48 / 54 (C52's gate).
2. **The host laws:** `voice_space` (SP laws, the two breaks), `storage_family` (SF laws with
   SF-ROWSEED), `drum` (DR-ZERO still passes: the tone byte only reaches the render under
   Spc, and the Spc configurations' CRCs are **re-recorded once, at this step**: the chain's
   loop changed by design; the record line says so).
3. **`special_tags`** passes.
4. **`ui_os_check`:** only `voiceSpace_process*` loops differ, and they are no longer.
5. **`crumpbit_cpu_check`** ≤ 184.

---

## 5. Arp: Step Multiple automatable, velocity pattern not (step 6)

### 5.1 The engine (type data, no type branch)

#### C62 — `Core/Bank/Scene/Pattern/GeneratorEngine.h:166–178` (`gen_type_desc_t`), **add** a field after `aux`

```c
    /*
     * The lane bits the build seed ignores (S109, plan Q8 (b)).
     *
     * What:  one mask per lane; gen_buildSeed() hashes lane[i] &
     *        ~seed_ignore[i]. 0 everywhere (every type row that does not set
     *        it, gen_typeOff included) is the S106 seed, bit for bit.
     * Why:   a field whose change should not reshuffle the seeded draws (the
     *        arp's Step Multiple, now a lane field: automating it must not
     *        reorder rnd / shf) is masked by data, not by an engine branch
     *        per type (the S106 rule).
     */
    uint8_t seed_ignore[GEN_LANES];
```

and after the `gen_laneInUse()` prototype (`:239`):

```c
/*
 * The build seed (S106 P6 AQ5 (a); S109: one function, with the type's mask).
 * What:  (track << 24) ^ (scene << 16) ^ (l0 << 8) ^ l1 ^ (l2 << 4) ^
 *        (l3 << 12) ^ (l4 << 20), each li = lane[i] & ~d->seed_ignore[i]
 *        (d NULL: no mask). The S106 form when the mask is 0.
 * Why:   the Pattern build (gen_rebuildTrack()) and the live arp
 *        (gen_arpLiveNote()) must form the same seed from the same lanes,
 *        so a recorded hold plays back the same (S106 P9 W6).
 * Context: any (no state).
 */
uint32_t gen_buildSeed(const gen_type_desc_t *d, uint8_t track, uint8_t scene,
                       const uint8_t lane[GEN_LANES]);
```

#### C63 — `GeneratorEngine.c:105–107` (`gen_typeOff`), **modify**

```c
const gen_type_desc_t gen_typeOff = {
    "off", "Off     ", 0, 0u, 0u, { 0u, 0u, 0u, 0u }, 0, 0, { 0u, 0u, 0u, 0u, 0u }
};
```

#### C64 — `GeneratorEngine.c:655–657`, **modify**; **add** `gen_buildSeed()` after `gen_rand8()` (`:432–440`)

```c
    ctx.seed = gen_buildSeed(d, track, scene, lane);
```

```c
/* Contract: GeneratorEngine.h (S109). */
uint32_t gen_buildSeed(const gen_type_desc_t *d, uint8_t track, uint8_t scene,
                       const uint8_t lane[GEN_LANES])
{
    uint8_t l[GEN_LANES];
    uint8_t i;

    for (i = 0u; i < GEN_LANES; i++)
        l[i] = (uint8_t)(lane[i] & (d ? (uint8_t)~d->seed_ignore[i] : 0xFFu));
    return ((uint32_t)track << 24) ^ ((uint32_t)scene << 16) ^
           ((uint32_t)l[0] << 8) ^ l[1] ^ ((uint32_t)l[2] << 4) ^
           ((uint32_t)l[3] << 12) ^ ((uint32_t)l[4] << 20);
}
```

### 5.2 The arp's fields (`GeneratorArp.c`)

#### C65 — `:80–96` (the Step Multiple comment), **modify**

```c
/*
 * Step Multiple (S106 P9; S106_P9_REVISIONS.md §10; S109: a lane field).
 *
 * What: seven lengths in length order, so the knob always lengthens one
 * way: 1, 2t (1 1/3), 1d (1 1/2), 2, 4t (2 2/3), 3, 3d (4 1/2) steps of the
 * track. gen_arpMul6[] is each in sixths of a step. S109: mul is lane 4's
 * bits 0..3 (ARP_F_MUL): automatable, Morphed in length order
 * (GEN_FIELD_ORDERED), a held-step value; it is masked out of the build seed
 * (gen_typeArp.seed_ignore), so changing it does not reorder rnd / shf.
 * Before S109 it was the type's aux field (Q18 (a) of S106 P9, reversed by
 * your request "interval ... automatable and velocity pattern
 * non-automatable"); the velocity pattern took the aux field.
 * Why the list is not the twelve n / nd / nt / ndt names: (as before).
 * Accessors: gen_arpBuild() and gen_arpLiveNote() (the lane), the Generator
 * page (the lane-4 cell).
 * Stored bytes: an arp saved before S109 reads its old vel index as mul
 * (values past 6 read as 3d) and its old mul as vel. No migration.
 */
```

#### C66 — `:111–115` (`gen_arpAux`), **modify**

```c
/* The aux descriptor (S109: the velocity pattern; it was the Step
 * Multiple): "vel" / "Velocity" on Generator sub-page 1, not automatable,
 * not Morphed, no held-step value; 16 values fill the aux field's 4 bits. */
static const gen_field_desc_t gen_arpAux = {
    "vel", "Velocity", gen_arpVelNames, GEN_LANE_AUX, GEN_AUX_SHIFT, 4u,
    16u, 0u, 0u
};
```

`gen_arpVelNames` (`:157–160`) moves above this definition (a declaration order fix, same
contents).

#### C67 — `:127–131` (field indices) and `:203` (the field row), **modify**

```c
    ARP_F_IN1 = 0u, ARP_F_IN2, ARP_F_IN3, ARP_F_OCT, ARP_F_DIR, ARP_F_MUL,
    ARP_F_NLN, ARP_F_COUNT
```

```c
    /* S109: mul (the Step Multiple) in lane 4's low bits, where vel was */
    { "mul", "StepMult", gen_arpMulNames, 4u, 0u, 4u, ARP_MUL_COUNT, 0u,
      GEN_FIELD_ORDERED },
```

The table comment (`:180–192`) changes "dir/vel share lane 4" to "dir/mul share lane 4
(S109)", "vel --- (as played)" to "mul 1", and the Morph note to "oct, mul (S109) and nln
step".

#### C68 — `gen_arpBuild()` `:440`, `:463–464`, **modify**

```c
    velPat = (ctx->aux < 16u) ? ctx->aux : 0u;          /* S109: vel is the aux field */
    m6 = gen_arpMul6[gen_fieldGet(&gen_arpFields[ARP_F_MUL], ctx->lane)];
```

(`gen_fieldGet()` clamps to `count − 1`, so the index is ≤ 6.)

#### C69 — `gen_typeArp` `:606–614`, **modify**

```c
    gen_arpBuild,
    &gen_arpAux,
    /* S109: the build seed ignores mul (lane 4 bits 0..3) */
    { 0u, 0u, 0u, 0u, 0x0Fu }
};
```

#### C70 — `gen_arpLiveNote()` `:712–714`, `:724–731` and its comment `:634–644`, **modify**

```c
    seed = gen_buildSeed(&gen_typeArp, track, scene, lane);
```

```c
    out->vel = gen_arpVelocity(gen_auxGet(scene, track), vel, p,
                               seed ^ ((uint32_t)root << 16));
    out->fill = gen_arpNlnPct[gen_fieldGet(&gen_arpFields[ARP_F_NLN], lane)];
    /* S109: the Step Multiple from the effective lanes, so lane automation
     * and Morph reach the live arp (MidiNoteModes.c republishes the mailbox
     * every pass while a hold lasts; a changed multiple applies from the
     * next note and the step event clamps a leftover phase) */
    out->mul6 = gen_arpMul6[gen_fieldGet(&gen_arpFields[ARP_F_MUL], lane)];
```

Comment: "the oct set, the dir order, the vel pattern and nln from the track's effective lanes"
becomes "the oct set, the dir order, mul (S109) and nln from the track's effective lanes,
and the vel pattern from the aux field (S109)". The mul6 sentence: "mul6 is the effective
lane's Step Multiple in sixths of a step (S109; it was the aux value)". The seed sentence:
"The seed is the engine's (gen_buildSeed(), mul masked)".

#### C71 — `GeneratorEngine.h:280–288` (the live-note contract), **modify**: "oct, dir, vel (per retrigger, S106 P9 F1) and nln from the effective lanes; mul6 (S106 P9 Step Multiple) from the aux field" → "oct, dir, mul (S109) and nln from the effective lanes; vel (per retrigger) from the aux field (S109)".

#### C72 — `menu.c:3618`, **modify** (comment): "the type's aux field cell (the arp's velocity pattern since S109; its Step Multiple before)".

The page follows the field order with no other change: `mul` takes the lane-4 cell `vel` had
(sub-page 0, field 5) and `vel` the aux cell beside `ato` (plan §5, D8: the knobs swap
places).

### 5.3 Tests (`tools/dsp_test/modules/gen_arp.c`)

#### C73 — **modify** the helpers and GA-21 / GA-22; **add** GEN-SWAP and GEN-SEED

- `setLanes(…, dir, vel)` (`:82–93`) writes `vel` into the type byte's aux bits:
  `type = 0x81 | (vel << GEN_AUX_SHIFT)`. It writes `lane[4] = (dir << 4) | host_mul`, where
  `host_mul` is the value `setMul()` set last (0 by default).
- `setMul(idx)` (`:97–101`) writes `lane[4]`'s low bits and the Morph copy, then
  `gen_sceneSettingChanged()`.
- **GA-22** becomes:
  - `gen_typeArp.aux == &gen_arpAux`, with `count 16`, `def 0`, named "vel";
  - the `mul` field is lane 4 bits 0..3 with `count 7` and is `ORDERED`;
  - `mul6` follows the lane;
  - a lane value 12 reads as 3d (the `gen_fieldGet()` clamp).
- **GA-21** runs unchanged through the new `setMul()`.
- **GEN-SWAP:** a Pattern lane value for lane 4 at one step (the held-step path,
  `gen_effectiveLanes()`) changes that build's `m6` and so its note positions. The aux `vel`
  changes the velocities only.
- **GEN-SEED:** with `dir rnd`, two builds that differ only in `mul` produce the same note
  order, and two that differ in `in1` do not. `gen_buildSeed(&gen_typeOff, …)` equals the
  S106 formula for random lanes.
- **The host type rows.** `gen_engine.c:111` and `menu_genfield.c:118` (`gen_typeTst`) add
  the trailing `{ 0u, 0u, 0u, 0u, 0u }` (`-Wextra` warns on a missing field).

---

## 6. Advanced Colloid / Alkaline FX (steps 7 and 8)

### 6.1 Structure

- **The table.** A new `-fno-lto`, `-Ofast` object, `Core/DSP/Instruments/Chorus/AdvFx.c`, owns
  the type table `advFxTypes[]`: one row per `fx` value. The chorus is row 1, through its
  existing functions. Each new type is a row plus its functions, and every caller indexes the
  table by the voice's `fxType` (plan Q10).
- **Units and state.** Every "on" type claims the slot's one FxBuffer voice unit, and its
  state lives in the unit (at `ADVFX_STATE_OFS` = 2,064, ≤ 288 B, as the chorus). So:
  - there is no new RAM;
  - a type change between two "on" types keeps the unit (no bus Effect reseat). It only runs
    the incoming type's `init()`, which clears the unit.
- **Steps.**
  - Step 7 builds the frame with the chorus as the only "on" row, and gates that the chorus
    costs what it did.
  - Step 8 adds `fld`, `cmb`, `phs`, `oct` in that order (plan D10), one type per sub-step,
    each with its own gate.

### 6.2 New files

#### C74 — **add** `Core/DSP/Instruments/Chorus/AdvFx.h`

```c
/*
 * AdvFx.h - the Advanced types' insert effect, as a type table (S109).
 *
 * What:       advFxTypes[fx] is the effect type fx (ADV_FX_*, InstrumentManager.h)
 *             as data: whether it claims a voice unit, and its functions:
 *               init(unit, mono, dpt)          clear the unit, seed the state
 *                                              (foreground, the fx writer);
 *               control(unit, ctl)             the block's control (render
 *                                              context, the slot's async);
 *               renderMono(unit, left, right)  the Alkaline: mono in (left),
 *                                              stereo out (left, right);
 *               renderStereo(unit, l, r, src)  the Colloid: stereo in place
 *                                              (src BBD_SRC_LR / _MID);
 *               tailDone(unit)                 1 once the host has been quiet
 *                                              long enough for the wet to end;
 *             and the menu's view of the three common rows (dpt, rte, mix):
 *               label3[row] / label8[row]      the cell's short and long names
 *                                              (NULL: the descriptor's own);
 *               valueText3(row, value, out)    the value text (0: the dtype's).
 *             Row 0 (off) claims nothing and has no functions; callers reach
 *             the functions only while a unit is bound (fx not off).
 * Why:        S109 adds four effects to the chorus (plan §6, Q10: "a type is
 *             data", as the Pattern generators): one row per type replaces a
 *             switch in the writer, the unit claim, both engines' control and
 *             render, the quiet test, the labels and the value text.
 * Unit:       FXBUF_VOICE_UNIT_SAMPLES (2,208) int16 samples; each type lays
 *             out its rings below ADVFX_STATE_OFS and its state (<= 288 B,
 *             asserted per type in AdvFx.c) at it, as the chorus does.
 * Accessors:  InstrumentManager.c (the fx writer, the unit claim, the clx / alx
 *             async and sync cases, the quiet test); menu.c (labels, values).
 * Affiliates: BbdChorus.h (row 1); AdvFxTables.h; tools/dsp_test modules/advfx.c,
 *             advfx_cpu.py.
 */
#ifndef ADV_FX_H_
#define ADV_FX_H_

#include <stdint.h>
#include "config.h"
#include "FxBuffer.h"

#define ADVFX_STATE_OFS     2064u
#define ADVFX_STATE_BYTES   ((FXBUF_VOICE_UNIT_SAMPLES - ADVFX_STATE_OFS) * 2u)
/* the table's rows: every S109 type's id; ADV_FX_COUNT (the selectable
 * list, InstrumentManager.h) reaches it as each type lands (asserted <= in
 * AdvFx.c; equal once the last type is in, asserted by tools/dsp_test advfx) */
#define ADVFX_TYPE_COUNT    6u
/* the three common rows, in the menu's order (fx dpt rte mix) */
#define ADVFX_ROW_DPT       0u
#define ADVFX_ROW_RTE       1u
#define ADVFX_ROW_MIX       2u
#define ADVFX_ROWS          3u

/*
 * One block's control inputs (S109).
 * What:       the three rows' bytes (dpt, rate, mix); quiet (1 while the
 *             host voice is quiet: Colloid_isQuiet() / Alkaline_isQuiet());
 *             drive (the Alkaline's post-filter drive byte, vcaDrive; 0 on the
 *             Colloid); note and midiFreq (the host's last note and its
 *             coarse / fine word, osc.midiFreq: the comb's pitch).
 * Why:        one 8-byte record replaces the chorus's eight arguments, so a
 *             type's control has one signature on both engines.
 */
typedef struct {
	uint8_t  dpt, rate, mix, quiet, drive, note;
	uint16_t midiFreq;
} adv_fx_ctl_t;

typedef struct {
	uint8_t units;
	void (*init)(int16_t *unit, uint8_t mono, uint8_t dpt);
	void (*control)(int16_t *unit, const adv_fx_ctl_t *c);
	void (*renderMono)(int16_t *unit, int16_t *left, int16_t *right);
	void (*renderStereo)(int16_t *unit, int16_t *left, int16_t *right, uint8_t src);
	uint8_t (*tailDone)(const int16_t *unit);
	const char *label3[ADVFX_ROWS];
	const char *label8[ADVFX_ROWS];
	uint8_t (*valueText3)(uint8_t row, uint8_t value, char out[3]);
} adv_fx_type_t;

extern const adv_fx_type_t advFxTypes[ADVFX_TYPE_COUNT];

/* The row of fx (the writer stores fx < ADVFX_TYPE_COUNT; a larger byte
 * reads as off, defensively). Inline: it is on the render path. */
static inline const adv_fx_type_t *advFx_type(uint8_t fx)
{
	return &advFxTypes[(fx < ADVFX_TYPE_COUNT) ? fx : 0u];
}

#endif /* ADV_FX_H_ */
```

#### C75 — **add** `Core/DSP/Instruments/Chorus/AdvFx.c` (built up across steps 7 and 8)

**File header and common part (step 7):**

```c
/*
 * AdvFx.c - the Advanced types' effect table and its types (S109).
 * Contract: AdvFx.h. Plan: S109_P1_VOICE_INSTRUMENT_TWEAKS.md §6, §R3.7.
 *
 * Types (ADV_FX_*):
 *   off  0  no unit, no work.
 *   chr  1  the BBD chorus (BbdChorus.c), unchanged; its control through
 *           bbdChorus_controlCtl() (the same body as bbdChorus_control()).
 *   fld  2  wavefold after the voice: dpt the drive into the fold (x1 .. x8),
 *           rte the symmetry (64 symmetric; off centre adds even harmonics),
 *           mix dry / wet. The Colloid folds each side (stereo kept).
 *   phs  3  phaser: six first-order allpasses, the coefficient swept by a
 *           triangle LFO once a block and ramped per sample; dpt the sweep
 *           depth to 64, then feedback to 0.7 above; rte the LFO rate
 *           (bbdRateHz[], the chorus's law); mix dry / wet. One chain on the
 *           mono input (Alkaline) or the mid (Colloid); its wet goes + to L
 *           and - to R.
 *   cmb  4  a comb tuned to the played note (Karplus-like): an interpolated
 *           read at T = fs / f, a one-pole damping in the loop; dpt the
 *           feedback, bipolar (63 = 0; below inverted, the odd-harmonic comb);
 *           rte the tuning against the note, +-24 semitones (64 = unison);
 *           mix dry / wet. Alkaline: one 2,048-sample ring at the full rate
 *           (lowest ~21.5 Hz). Colloid: two 1,024-sample rings at half rate
 *           (the chorus's C3 form; lowest ~21.5 Hz, wet band 11 kHz).
 *   oct  5  octave / harmonics doubler: a two-head granular pitch shifter on
 *           one 1,024-sample ring (heads half a window apart, triangular
 *           crossfade); dpt the interval stop (-24 -12 -5 +7 +12 +19 +24), rte
 *           a doubler detune of +-25 cents (64 = 0), mix the shifted level
 *           over the dry at unity. The Colloid shifts the mid and adds it to
 *           both sides.
 * Cost rule:  every type, per engine, costs no more than the chorus on that
 *             engine (loops + (control + render entry) / 32, the
 *             tools/dsp_test/advfx_cpu.py gate), so the Advanced slot's
 *             charge (its dearest type) does not move. Constant CPU: each
 *             type's loop runs the same instructions at every value.
 * Build:      -Ofast -fno-lto (Makefile, the BbdChorus rule's reason: a new
 *             object inside the LTO unit can re-partition it and move other
 *             engines' loops); flash, no ITCM.
 */
#include <string.h>
#include <math.h>
#include "AdvFx.h"
#include "AdvFxTables.h"
#include "BbdChorus.h"           /* row 1 */
#include "BbdChorusTables.h"     /* bbdRateHz[] (the phaser's rate) */
#include "InstrumentManager.h"   /* ADV_FX_*, ADV_FX_COUNT */
#include "AlkalineControl.h"     /* alk_exp2f(), alk_log2f(), ALK_LOG2E */
#include "MidiPitch.h"           /* midiPitch_detune(), MIDI_DEFAULT_TRIGGER_NOTE */

_Static_assert(ADV_FX_COUNT <= ADVFX_TYPE_COUNT, "every selectable ADV_FX_* type needs a table row");
_Static_assert(ADVFX_STATE_OFS == BBD_STATE_OFS, "every type keeps its state where the chorus does");

/*
 * The common idle count (each type's state starts with it).
 * What:  idle = blocks since the host went quiet (held at 0xFFFF), and the
 *        tail length in blocks this type needs now; tailDone() is idle >= tail.
 * Why:   the quiet test must not cut a wet tail (a deferred Scene commit
 *        waits for it, instrumentManager_ampEnvelopeQuiet()); the tail of a
 *        comb depends on its feedback and loop length, so it is set per block.
 */
typedef struct { uint16_t idle, tail; } AdvIdle;

static inline void adv_idleStep(AdvIdle *s, uint8_t quiet)
{
	s->idle = quiet ? (uint16_t)((s->idle < 0xFFFFu) ? s->idle + 1u : 0xFFFFu) : 0u;
}

static inline void *adv_state(int16_t *unit)
{
	return (void *)(unit + ADVFX_STATE_OFS);
}
```

**The chorus row's control (step 7)** (a new entry in `BbdChorus.c`, C78):
`bbdChorus_controlCtl(unit, ctl)`.

**The table (step 7: rows 0 and 1 filled, rows 2–5 `{ 0u }`; each step-8 sub-step fills its
row. A `{ 0u }` row claims no unit and has no `init`, so `instrumentManager_advFxBind()`
treats it as off, and it is not selectable until `ADV_FX_COUNT` reaches it):**

```c
/*
 * The type table (S109). Index = the stored fx byte (ADV_FX_*): append only
 * (the byte is stored in every .col / .alk file). Row order is the fx list's
 * (MenuText.h fxTypeNames).
 */
const adv_fx_type_t advFxTypes[ADVFX_TYPE_COUNT] = {
	/* off */ { 0u },
	/* chr */ { 1u, bbdChorus_init, bbdChorus_controlCtl, bbdChorus_renderAlkaline,
	            bbdChorus_renderColloid, bbdChorus_tailDone,
	            { 0, 0, 0 }, { 0, 0, 0 }, 0 },
	/* fld */ { 1u, adv_fldInit, adv_fldControl, adv_fldRenderMono, adv_fldRenderStereo,
	            adv_fldTailDone, { "drv", "sym", "mix" }, { "Drive", "Symmetry", "Mix" },
	            adv_fldText3 },
	/* phs */ { 1u, adv_phsInit, adv_phsControl, adv_phsRenderMono, adv_phsRenderStereo,
	            adv_phsTailDone, { 0, 0, 0 }, { 0, 0, 0 }, adv_numText3 },
	/* cmb */ { 1u, adv_cmbInit, adv_cmbControl, adv_cmbRenderMono, adv_cmbRenderStereo,
	            adv_cmbTailDone, { "fbk", "tun", "mix" }, { "Feedback", "Tuning", "Mix" },
	            adv_cmbText3 },
	/* oct */ { 1u, adv_octInit, adv_octControl, adv_octRenderMono, adv_octRenderStereo,
	            adv_octTailDone, { "int", "dtn", "lvl" }, { "Interval", "Detune", "Level" },
	            adv_octText3 },
};
```

**The value texts (step 8, with each type):**

```c
/*
 * The three rows' value texts per type (S109; the menu calls them through
 * advFx_type(fx)->valueText3, menu.c menu_formatAdvFxValue3()).
 * What:  adv_numText3: every row its number (dpt's 0..2 are not the chorus's
 *        Juno names under another type). adv_fldText3: rte as value - 64
 *        (the symmetry, 0 centred). adv_cmbText3: dpt value - 63 (the bipolar
 *        feedback), rte the tuning in semitones, -24 .. +24. adv_octText3: dpt
 *        the interval stop's name, rte the detune in cents, -25 .. +25.
 *        mix is a number everywhere. Each returns 1 (written).
 * Why:   the rows keep their 0..127 storage and dtype; only the text follows
 *        the type (as the Spc chain's spread and feedback, menu.c
 *        menu_formatSpaceValue3()).
 */
```

(The four functions use `numtostrps()`-style formatting: they write `"+12"`, `"-24"`, `"  0"`.
They are cold and are called only from the menu.)

### 6.3 The four types' DSP (step 8)

Each type below gives its state, its unit layout, its control, and its loop. The loops are
written in C as they land. The instruction schedule is then tuned against the gate, as the
chorus's was (S099 P1 §15).

#### `fld` (step 8a)

- **State:** `AdvIdle`; `g` (drive, Q12), `bias` (Q15 + 32,768, folded into one constant),
  `off` (the fold of the bias alone, Q15: the DC trim), `gd`, `gw` (Q15 dry / wet), each as
  now / step. No ring.
- **Control:**
  - `g = 4096 × 2^(3 dpt / 127)` (×1 .. ×8);
  - `bias = (rte − 64) × 16,384 / 64` (±0.5 of full scale);
  - `off = fold(bias)`;
  - `gw = mix × 32,767 / 127`, `gd = 32,767 − gw`;
  - every target ramps over the block (step = (target − now) / 32);
  - `tail = 1`.
- **The fold (per sample, integer):**
  - `u = ((x × g) >> 12) + bias + 32,768`;
  - `t = u & 0x1FFFF` (period 4 × full scale);
  - `y = 32,768 − |t − 65,536| − off`, a triangle fold;
  - `out = sat16((x × gd + y × gw) >> 15)`.
  
  About 15 instructions a side.
  - Alkaline: the fold on `left`, copied to `right`.
  - Colloid: on each side.
- **Init:** clears the unit; seeds `g`, `gd` (dry), `gw` 0.
- **Law ADV-FLD:**
  - (a) mix 0 gives the dry exactly;
  - (b) bounded at drive 127 with a full-scale input;
  - (c) rte 64 with a sine in gives no even harmonic above −60 dB;
  - (d) the static DC of the bias is removed (a zero input gives 0).

#### `cmb` (step 8b)

- **Alkaline (mono, full rate):**
  - **Unit:** ring 0..2,047 (`& 2047`), state at 2,064.
  - **State:** `AdvIdle`, `w`, `tq` / `tStep` (the delay in Q16, ramped per sample as the
    Katran's), `fb` now / step (Q15), `lp` (the damping state), `k` (the damping
    coefficient, fixed: 6 kHz, by ear), `gd` / `gw` now / step.
  - **Control:**
    - `log2f = (n − 69) / 12 + log2 440 + fine`, with
      `n = (midiFreq >> 8) + note − MIDI_DEFAULT_TRIGGER_NOTE` clamped to 0..127 and the
      fine term from `midiPitch_detune(midiFreq & 0xFF)`, the Katran / Alkaline formula;
    - the tuning `st = (rte − 64) × 24 / 63`;
    - `T = fs / 2^(log2f + st / 12)`, clamped to 2 .. 2,040 (two `alk_exp2f()` a block);
    - `fb = (dpt − 63) / 64 × 0.98`;
    - `tail = (T × 6.91 / max(−ln |fb|, 0.0001)) / 32 + 2` blocks (one `alk_log2f()`).
  - **Loop:** read `D` at `w − T` (Q16, interpolated); `lp += k (D − lp)`;
    `ring[w] = sat16(x + fb × lp)`; `out = sat16(gd x + gw D)`; `right = left`. About 20.
- **Colloid (stereo, half rate):**
  - **Unit:** ring L 0..1,023, ring R 1,032..2,055 (the chorus's layout), state at 2,064.
  - **Per output pair, per side:** the ring takes the pair's mean; one read, damping and
    write per pair at T / 2 ring samples; both output samples from the previous and the
    current tap (linear, as the chorus's half-rate tap). The dry and the mix run at the full
    rate. The lowest note is ≈ 21.5 Hz. `T / 2` is clamped to 2 .. 1,020.
  - **Fallback (plan D11),** if it misses its gate: one comb on the mid, one 2,048 ring, at
    the full rate.
- **Law ADV-CMB:**
  - (a) mix 0 gives the dry exactly;
  - (b) the comb's first peak is within 3 cents of the note's frequency, over notes 24..96
    on both engines;
  - (c) dpt 63 gives no feedback (one echo only);
  - (d) dpt < 63 inverts successive echoes;
  - (e) the computed tail covers the response to −60 dB.

#### `phs` (step 8c)

- **Unit:** state only.
- **State:** `AdvIdle`, `ph` (the LFO phase, 2^32 a cycle), `inc`, `a` now / step (the
  allpass coefficient), `s[6]` (the stages' states), `y` (the last output, for the feedback),
  `fbk`, `gd`, `gw`.
- **Control:**
  - the triangle `p` from `ph`;
  - `idx = 64 + depth × 63 × (2p − 1)`, with `depth = min(dpt, 64) / 64`;
  - `a = advPhsA[idx]`, interpolated;
  - `fbk = max(0, (dpt − 64) / 63) × 0.7`;
  - `inc` from `bbdRateHz[rte]`;
  - `tail = 64`.
- **Loop (float):**
  - `x = in + fbk y`;
  - six stages `t = a x + s; s = x − a t; x = t`;
  - `y = x`;
  - Alkaline: `L = gd in + gw y`, `R = gd in − gw y`;
  - Colloid: `m = (L + R) / 2` through the chain, then `L = gd L + gw y`, `R = gd R − gw y`;
  - `a` ramps per sample.
  
  About 34 (Alkaline) / 38 (Colloid).
- **Fallback,** if it misses its gate: the half-rate form (the chain at fs / 2 on the pair's
  mean).
- **Law ADV-PHS:**
  - (a) mix 0 gives the dry exactly;
  - (b) the chain alone is unit-magnitude (white noise in, the same RMS out within 0.1 dB,
    fbk 0);
  - (c) at mix 64 there are notches where the chain's phase is π;
  - (d) bounded at dpt 127.

#### `oct` (step 8d)

- **Unit:** ring 0..1,023, state at 2,064.
- **State:** `AdvIdle`, `w`, `ph` (the head phase, Q32), `dph` (its step:
  `(1 − r) / W × 2^32`, signed), `gw` now / step.
- **Control:**
  - `r = 2^((stop + cents / 100) / 12)`, with the stop from `dpt × 7 / 128` and
    `cents = (rte − 64) × 25 / 63`;
  - `W = 960` (the window, ≈ 22 ms);
  - `tail = 64`.
- **Loop:**
  - `ring[w] = x`;
  - head 1 at delay `D0 + W φ`, head 2 at `D0 + W (φ + ½ mod 1)`, with `D0 = 32`. Each is
    an interpolated read, Q16 from φ.
  - The window is `g1 = 1 − |2φ − 1|`, `g2 = 1 − g1`;
  - `out = sat16(x + gw (g1 h1 + g2 h2))`;
  - Alkaline: `right = left`;
  - Colloid: the shifter on the mid, added to both sides.
  
  About 40 / 45. This is the tight one.
- **Fallback (plan D12),** if it misses its gate: the analog octaver (a flip-flop sub-octave
  and a full-wave octave up; ≈ 15 / 20). It mistracks on Colloid chords. Stop and report
  before switching.
- **Law ADV-OCT:**
  - (a) mix 0 gives the dry exactly;
  - (b) a 220 Hz sine at +12 gives its strongest partial at 440 Hz ±1 %, steady state;
  - (c) −12 gives 110 Hz;
  - (d) detune ±25 cents moves it by that much ±2 cents.

### 6.4 `BbdChorus` (step 7)

#### C76 — `BbdChorus.h:225–258` (entry points), **add** a prototype and its contract

```c
/*
 * bbdChorus_controlCtl(unit, ctl) (S109)
 *   What:     bbdChorus_control() with the Advanced table's signature
 *             (AdvFx.h adv_fx_ctl_t): the tone, BBD drive and width come from
 *             the state's mono flag, as the clx / alx async cases passed them:
 *             mono (alx) BBD_ALK_TONE, ctl->drive, BBD_ALK_WIDTH(dpt); stereo
 *             (clx) BBD_COL_TONE, 0, 127. One shared inline body, so both
 *             entries compute the same block bit for bit (the host laws keep
 *             calling bbdChorus_control()).
 *   Context:  render (the slot async), through advFxTypes[ADV_FX_CHORUS].
 */
void bbdChorus_controlCtl(int16_t *unit, const adv_fx_ctl_t *ctl) __attribute__((noinline));
```

and `#include "AdvFx.h"` after `FxBuffer.h` (`:36`).

#### C77 — `BbdChorus.c:696`, **modify**: the body of `bbdChorus_control()` moves into `static inline __attribute__((always_inline)) void bbd_controlBody(…)` with the same eight parameters; `bbdChorus_control()` calls it.

#### C78 — `BbdChorus.c`, **add** after `bbdChorus_control()`

```c
/* Contract: BbdChorus.h (S109). */
void bbdChorus_controlCtl(int16_t *unit, const adv_fx_ctl_t *ctl)
{
	const BbdChorusState *const s =
	    (const BbdChorusState *)(const void *)(unit + BBD_STATE_OFS);

	if (s->mono)
		bbd_controlBody(unit, ctl->dpt, ctl->rate, ctl->mix, BBD_ALK_TONE, ctl->drive,
		                BBD_ALK_WIDTH(ctl->dpt), ctl->quiet);
	else
		bbd_controlBody(unit, ctl->dpt, ctl->rate, ctl->mix, BBD_COL_TONE, 0u, 127u,
		                ctl->quiet);
}
```

Flash: about +0.4 KB (the body's second copy).

### 6.5 `InstrumentManager` (step 7)

#### C79 — `InstrumentManager.h:327–345`, **modify** (the ADV_FX block)

```c
/*
 * The Advanced types' effect (S099 P2, user 2026-11-19; S109: four more).
 *
 * What:       the fx row (Effect Type, the first cell of the Advanced MIX
 *             page's last screen: fx dpt rte mix): ADV_FX_OFF 0 (no unit, no
 *             effect work), ADV_FX_CHORUS 1 (chr, the BBD chorus), S109:
 *             ADV_FX_FOLD 2 (fld), ADV_FX_PHASER 3 (phs), ADV_FX_COMB 4 (cmb),
 *             ADV_FX_OCTAVE 5 (oct). dpt (Effect Depth), rte (Effect Rate) and
 *             mix (Effect Mix) are the three common rows; each type gives them
 *             its own meaning, labels and value text (AdvFx.c, the type table).
 * Why:        "more effects may follow: each takes the next value" (S099 P2);
 *             S109 plan §6. The stored byte is the table index: append only.
 * Accessors:  instrumentManager_writeFxType(), instrumentManager_unitsWanted(),
 *             the clx / alx async and sync cases, the quiet test (all through
 *             advFx_type()); Colloid/AlkalineParameters.c (the rows, the
 *             inactive cells); MenuText.h fxTypeNames; menu.c (labels, values).
 */
#define ADV_FX_OFF        0u
#define ADV_FX_CHORUS     1u
#define ADV_FX_FOLD       2u
#define ADV_FX_PHASER     3u
#define ADV_FX_COMB       4u
#define ADV_FX_OCTAVE     5u
#define ADV_FX_COUNT      6u
```

During step 7, `ADV_FX_COUNT` stays 2 and the four new ids are not yet defined. Each step-8
sub-step adds its id and raises the count by one, so an unfinished type is never selectable.
The table has its final six rows from step 7 (C75); `ADV_FX_COUNT <= ADVFX_TYPE_COUNT` is
asserted, and the last sub-step makes them equal (the `advfx` host module checks it).

#### C80 — `InstrumentManager.h`, **add** after `instrumentManager_slotVoiceChain()` (`:1031`)

```c
/*
 * A slot's Advanced effect type (S109).
 * What:       the fxType byte (ADV_FX_*) of a clx / alx slot; ADV_FX_OFF for
 *             every other type, an empty slot or an unknown slot.
 * Why:        the menu labels and formats the effect's three cells by type
 *             (menu.c menu_advFxRow()) without owning the runtime mapping.
 * Accessors:  menu.c.
 */
uint8_t instrumentManager_slotAdvFxType(uint8_t slot);
```

(and its definition beside `instrumentManager_slotVoiceChain()` at `InstrumentManager.c:3048`,
a switch on `INSTRUMENT_TYPE_CLX` / `_ALX` returning the voice's `fxType`.)

#### C81 — `InstrumentManager.c:23`, **add** `#include "AdvFx.h"            /* S109: the Advanced effect type table */`

#### C82 — `instrumentManager_unitsWanted()` `:726–732`, **modify**

```c
    case INSTRUMENT_TYPE_CLX:
        return advFx_type((uint8_t)incoming->parameter_images.instrument_parameters[COL_IDX_FX_TYPE])->units;
    case INSTRUMENT_TYPE_ALX:
        return advFx_type((uint8_t)incoming->parameter_images.instrument_parameters[ALK_IDX_FX_TYPE])->units;
```

Comment (the function's, `:688–702`): "S099 P1: 1 for an Advanced type whose stored chorus_type
is not off" becomes "S099 P1 / S109: an Advanced type's stored fx type's unit count
(advFxTypes[].units: 1 for chr and every S109 type, 0 for off)".

#### C83 — the quiet tests `:2457` and `:2502`, **modify**

```c
                         (!voice->choUnit || advFx_type(voice->fxType)->tailDone(voice->choUnit)));
```

Comment at `:2488–2495`: "quiet once the chorus has seen BBD_TAIL_BLOCKS quiet blocks
(bbdChorus_tailDone())" becomes "quiet once its effect's tail has passed (the type's
tailDone(): the chorus's BBD_TAIL_BLOCKS, a comb's T60 from its feedback, S109)".

#### C84 — the async cases `:3250–3256` (alx) and `:3273–3277` (clx), **modify**

```c
        Alkaline_calcVoiceAsync(alk);
        if (alk->choUnit) {
            /* S109: the effect's control through its type row (AdvFx.h): the
             * rows, quiet, the post-filter drive (the chorus's BBD drive) and
             * the note for the comb's pitch */
            const adv_fx_ctl_t ctl = { alk->fxDepth, alk->fxRate, alk->fxMix,
                                       Alkaline_isQuiet(alk), alk->vcaDrive, alk->note,
                                       alk->osc.midiFreq };

            advFx_type(alk->fxType)->control(alk->choUnit, &ctl);
        }
```

```c
        Colloid_calcVoiceAsync(col);
        if (col->choUnit) {
            /* S109: as the alx case; no drive on the Colloid; the note is the
             * root on a paraphonic Colloid (the comb follows it, plan Q10) */
            const adv_fx_ctl_t ctl = { col->fxDepth, col->fxRate, col->fxMix,
                                       Colloid_isQuiet(col), 0u, col->note,
                                       col->osc.midiFreq };

            advFx_type(col->fxType)->control(col->choUnit, &ctl);
        }
```

The cases' comment blocks (`:3240–3248`, `:3264–3272`) get one sentence: "S109: the chorus
is row 1 of the effect table (AdvFx.h); its control is bbdChorus_controlCtl(), the same
block as before."

#### C85 — the sync cases `:3331–3335` (alx) and `:3371–3380` (clx), **modify**

```c
        if (alk->choUnit)
            advFx_type(alk->fxType)->renderMono(alk->choUnit, buf, alk->right);
```

```c
        if (col->choUnit)
            advFx_type(col->fxType)->renderStereo(col->choUnit, buf, col->right,
                                (col->route == COL_RTE_STR || col->route >= COL_RTE_COUNT)
                                    ? BBD_SRC_LR : BBD_SRC_MID);
```

Comments: "the chorus's mono-in form (bbdChorus_renderAlkaline() …)" becomes "the effect's
mono-in form (row renderMono; the chorus's is bbdChorus_renderAlkaline() …; S109)", and
likewise for the Colloid.

#### C86 — `:5539–5577` (`instrumentManager_chorusBind()`), **modify** (renamed `instrumentManager_advFxBind()`)

```c
/*
 * Bind or release the slot's effect unit (S099 P1; S099 P2: by fx type; S109:
 * every Advanced effect type, through its table row).
 *
 * What:       a type that claims no unit (off): release the slot's unit
 *             (fxbuf_voiceRelease(): the share callback may grow the
 *             Effect's share) and clear the voice's pointer. A type that
 *             claims one (chr, fld, phs, cmb, oct): claim one if the slot owns
 *             none (fxbuf_voiceAcquire(), which cannot fail: at most one unit
 *             per slot); then, if the unit differs from the voice's pointer (a
 *             new claim, or the first bind after a slot reset) or the type
 *             changed (S109), run the incoming type's init() (it clears the
 *             whole unit and seeds its state at the voice's dpt) and store the
 *             pointer. The same type and unit (a Scene re-apply) keep the
 *             state and the tail; a dpt change never rebinds.
 * Why:        the brief: the unit is held while an effect type is selected
 *             and released when it is not. S109: between two types that both
 *             claim a unit the unit is kept, so a type change does not reseat
 *             the bus Effect; the stale state of the outgoing type is cleared
 *             by the incoming type's init() (the FxBuffer contract: owners
 *             clear what they take; plan §6.1).
 * Inputs:     slot, fxOld (the voice's type before this write), fx (clamped),
 *             dpt (the voice's fxDepth), unit (&voice->choUnit), mono (1 for
 *             the Alkaline's forms).
 * Context:    foreground only (the FxBuffer share callback).
 * Accessors:  instrumentManager_writeFxType().
 */
static void instrumentManager_advFxBind(uint8_t slot, uint8_t fxOld, uint8_t fx,
                                        uint8_t dpt, int16_t **unit, uint8_t mono)
{
    const adv_fx_type_t *const t = advFx_type(fx);

    if (!t->units || !t->init) {
        if (fxbuf_voiceUnitCount(slot))
            fxbuf_voiceRelease(slot);
        *unit = 0;
        return;
    }
    if (!fxbuf_voiceUnitCount(slot))
        (void)fxbuf_voiceAcquire(slot, 1u);
    {
        int16_t *const u = fxbuf_voiceUnit(slot, 0u);

        if (u && (u != *unit || fx != fxOld))
            t->init(u, mono, dpt);
        *unit = u;
    }
}
```

#### C87 — `instrumentManager_writeFxType()` `:5599–5620` and its comment `:5579–5598`, **modify**

```c
    case INSTRUMENT_TYPE_CLX: {
        ColloidVoice *const col = instrumentManager_colloidRuntime(slot);
        const uint8_t old = col->fxType;

        col->fxType = fx;
        instrumentManager_advFxBind(slot, old, fx, col->fxDepth, &col->choUnit, 0u);
        break; }
    case INSTRUMENT_TYPE_ALX: {
        AlkalineVoice *const alk = instrumentManager_alkalineRuntime(slot);
        const uint8_t old = alk->fxType;

        alk->fxType = fx;
        instrumentManager_advFxBind(slot, old, fx, alk->fxDepth, &alk->choUnit, 1u);
        break; }
```

Comment: "binds or releases the chorus unit" becomes "binds or releases the effect's unit and,
on a change of type, re-seeds it (instrumentManager_advFxBind(); S109)".

#### C88 — `ColloidVoice.h:579–601`, `AlkalineVoice.h:225–250` (the `choUnit` comments), **modify**: "the slot's FxBuffer voice unit while fx is not off" becomes "the slot's FxBuffer voice unit while the fx type claims one (every type but off; S109: chr, fld, phs, cmb, oct share it, the type's state in its tail; the name is kept from S099)".

### 6.6 Menu (step 7 frame; labels and values grow per type)

#### C89 — `MenuText.h:419–433`, **modify**

```c
/*
 * The effect and chorus name tables (S099 P1; S099 P2; S109). [0] = count,
 * then 3-character names.
 * fxTypeNames  fx: off, chr (the BBD chorus), fld (wavefold), phs (phaser),
 *               cmb (comb), oct (octave doubler): ADV_FX_* (S109: one name per
 *               type row of AdvFx.c, appended as each type lands).
 * fxDepthNames dpt 0..2 under chr: I, II, 1+2 (BBD_DPT_I .. BBD_DPT_I_II);
 *               3..127 display the number. Other types print their own text
 *               (AdvFx.c valueText3; menu.c menu_formatAdvFxValue3()).
 */
static const char fxTypeNames[][4] = {
    {6}, {"off"},{"chr"},{"fld"},{"phs"},{"cmb"},{"oct"},
};
```

(At step 7 the list stays `{2}, off, chr`; each step-8 sub-step appends its name with its id.)

#### C90 — `menu.c`, **add** after `menu_formatSpaceValue3()` (`:13683`)

```c
/*
 * The Advanced effect's three cells by type (S109).
 *
 * What:       menu_advFxRow() names the row a descriptor is on a clx / alx
 *             slot: ADVFX_ROW_DPT (fx_depth), _RTE (fx_rate), _MIX (fx_mix), or
 *             0xFF (any other row, slot or type). menu_formatAdvFxValue3()
 *             writes the cell's value text from the slot's type row
 *             (valueText3; 0 when the type has none, so the dtype's text
 *             follows: the chorus's Juno names for dpt 0..2).
 *             menu_instrumentShortLabel() and menu_instrumentCellLabels()
 *             take the type's label3 / label8 when it has one.
 * Why:        the three rows keep their storage and dtype across types; their
 *             meaning, names and texts follow the type (plan §6.1, the Spc
 *             roles' pattern, menu_spaceRole()).
 * Accessors:  the cell and automation value painters (va_formatValue3(),
 *             menu_formatCellValue3()), the page header, the single-parameter
 *             view.
 */
static uint8_t menu_advFxRow(uint8_t slot, const ParamDescriptor *descriptor)
{
    if (!descriptor || instrumentManager_slotAdvFxType(slot) == ADV_FX_OFF)
        return 0xFFu;
    if (strcmp(descriptor->file_key, "fx_depth") == 0)
        return ADVFX_ROW_DPT;
    if (strcmp(descriptor->file_key, "fx_rate") == 0)
        return ADVFX_ROW_RTE;
    if (strcmp(descriptor->file_key, "fx_mix") == 0)
        return ADVFX_ROW_MIX;
    return 0xFFu;
}

static uint8_t menu_formatAdvFxValue3(const menu_cell_t *cell, uint8_t value, char *out)
{
    const adv_fx_type_t *t;
    uint8_t row;

    if (!cell || cell->kind != MENU_CELL_INSTRUMENT)
        return 0u;
    row = menu_advFxRow(cell->slot, cell->descriptor);
    if (row == 0xFFu)
        return 0u;
    t = advFx_type(instrumentManager_slotAdvFxType(cell->slot));
    return (uint8_t)(t->valueText3 ? t->valueText3(row, value, out) : 0u);
}
```

Plus `#include "AdvFx.h"` beside `menu.c:72`'s includes, and the two forward declarations
beside the Spc ones (`menu.c:2491–2494`), because the painters at `:3697` and `:7512` come
first in the file:

```c
/* S109: the Advanced effect's cells by type (defined after the Spc roles) */
static uint8_t menu_advFxRow(uint8_t slot, const ParamDescriptor *descriptor);
static uint8_t menu_formatAdvFxValue3(const menu_cell_t *cell, uint8_t value, char *out);
```

#### C91 — `menu.c:3697` and `:7512`, **add** after each `menu_formatSpaceValue3()` test

```c
    /* S109: the Advanced effect's value text by type */
    if (menu_formatAdvFxValue3(cell, value, out))
        return;
```

(`valueAsText` at `:7512`.) The `fx_depth` names at `menu_formatDtype3()` (`:3624–3630`)
stay. They are reached only when the type has no `valueText3` (the chorus), or from a context
with no cell. Their comment gains: "S109: under the other effect types the cell's own
formatter (menu_formatAdvFxValue3()) answers first".

#### C92 — `menu_instrumentShortLabel()` `:13685–13693` and `menu_instrumentCellLabels()` `:13715–13735`, **add**

```c
    /* S109: the Advanced effect's cells take their type's names */
    {
        const uint8_t row = menu_advFxRow(slot, descriptor);

        if (row != 0xFFu) {
            const adv_fx_type_t *const t = advFx_type(instrumentManager_slotAdvFxType(slot));

            if (t->label3[row])
                return t->label3[row];
        }
    }
```

and in `menu_instrumentCellLabels()`, after the Spc block, the same test setting
`*lng = t->label8[row]` (the category stays "Effect").

#### C93 — `menu.c:14015–14016`, **modify** (message)

```c
_Static_assert((sizeof(fxTypeNames) / sizeof(fxTypeNames[0])) - 1u == ADV_FX_COUNT,
               "fxTypeNames must name every ADV_FX_* type (off chr fld phs cmb oct)");
```

### 6.7 Build and tables

#### C94 — `Makefile:207–208` (`DSP_SRCS`) and `:439–444` (the chorus rules), **add**

```make
  Core/DSP/Instruments/Chorus/BbdChorusTables.c \
  Core/DSP/Instruments/Chorus/AdvFx.c \
  Core/DSP/Instruments/Chorus/AdvFxTables.c
```

```make
# S109: the Advanced effect table and its types (AdvFx.c) and their law
# tables: DSP, -Ofast, and -fno-lto for the S095 P2 / S099 P1 reason (a new
# object inside the LTO unit can re-partition it and move other engines'
# loops; every entry is an indirect or noinline call from InstrumentManager).
$(BUILD)/Core/DSP/Instruments/Chorus/AdvFx.o: Core/DSP/Instruments/Chorus/AdvFx.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Chorus/AdvFxTables.o: Core/DSP/Instruments/Chorus/AdvFxTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
```

(`Core/DSP/Instruments/Chorus` is already an include path, `Makefile:13–45`.)

#### C95 — **add** `tools/chorus/gen_advfx_tables.py` and its output `AdvFxTables.c/.h`

- The script writes `advPhsA[128]`:
  - the first-order allpass coefficient `(t − 1) / (t + 1)`;
  - `t = tan(π f / fs)`, `f = 100 × 64^(i / 127)` (100 Hz .. 6.4 kHz, log).
- `--check` compares the committed files byte for byte, as `gen_chorus_tables.py` does.
- Its docstring carries the What / Why / Inputs / Outputs / Accessors block of
  `gen_kat_tables.py`.
- The header's comment names the table and its law; `AdvFxTables.c` says "generated: do not
  edit".
- Test target `advfx_tables:` runs `--check`, and is added to `all`.

### 6.8 Tests and the CPU gate

#### C96 — **add** `tools/dsp_test/modules/advfx.c` and the `advfx` target (+ `all`)

- **Build:** the module compiles `AdvFx.c`, `AdvFxTables.c` and `BbdChorus.c` (extracted
  `--body`) over the chorus module's host stand-ins.
- **Laws, every type, both engine forms:**
  - **ADV-MIX0:** mix 0 gives the dry exactly;
  - **ADV-SWITCH:** chr → each type → chr, with a signal running: after each switch the output
    equals a fresh `init()` of that type fed the same input (no state survives a type change);
  - **ADV-BOUND:** full-scale noise at every row's extremes stays bounded and never wraps;
  - **ADV-TAIL:** `tailDone()` is 0 while the wet is above −60 dBFS after the host goes quiet,
    and 1 within one block of it for `cmb`;
  - **ADV-CONST:** each type's render runs one loop whose count does not depend on the row
    values (checked by the loop count of the host build per value);
  - plus each type's own laws (§6.3).
- **Breaks:**
  - `fld`'s DC trim removed (ADV-FLD (d) must fail);
  - `cmb`'s interpolation fraction zeroed (ADV-CMB (b) must fail);
  - `oct`'s second window gain set to `g1` (ADV-OCT (b) must fail).
- **CH laws:** `tools/dsp_test/modules/chorus.c` gains one law, **CH-CTL**:
  `bbdChorus_controlCtl()` and `bbdChorus_control()` with the matching arguments leave the
  unit identical, on both forms.

#### C97 — **add** `tools/dsp_test/advfx_cpu.py` and the `advfx_cpu_check` target

- **What it prints.** From the linked ELF, per type and engine: the render's loops at their
  longest path per output sample, plus (the type's control + render entry paths + the
  dispatch's) / 32. A half-rate loop renders two output samples, so it counts half its path
  per output sample.
- **Its line:** `advfx <type>-<engine>: loops L + per block B/32 = T (chr C)`.
- **Exit 1** when any type exceeds `chr` on its engine, or `chr` exceeds its step-0 figure
  (the `--baseline` file, `baselines/s109/advfx_chr.txt`).
- **Header block:** in `katran_cpu.py`'s form.

### 6.9 Gates

**Step 7 (the frame):**
- `chorus` (all CH laws, CH-CTL) and `advfx` (off, chr) pass.
- `advfx_cpu_check`: chr through the table is ≤ step 0 on both engines (47.0 / 47.8). If
  the dispatch makes it dearer, **stop and report**; the mitigation is a direct chr call
  before the table, which is a type branch the S106 rule avoids.
- `ui_os_check`: no loop differs. `crumpbit_cpu_check` ≤ 184. `storage_family` passes.

**Step 8x (each type):**
- its ADV laws and breaks;
- `advfx_cpu_check`: the type is ≤ chr on both engines;
- `ui_os_check`, `crumpbit_cpu_check`;
- `link_budget.py` (record the type's flash).

---

## 7. The schedule, step by step

Records go in `tools/dsp_test/baselines/s109/` (never `build/`). Each step ends with its
record file `stepN_<name>.txt`. The file holds the commands run, their output lines, the
flash figure and any deviation.

| Step | Changes | Commands and gates | Record |
|---|---|---|---|
| **0** | none | `make all`; `link_budget.py` (694,172); `make -C tools/dsp_test ui_os_snapshot UIOSBASE=baselines/s109/ui_os`; `katran_cpu_check` (379.9); `./build/katran --level > baselines/s109/kat_level.txt`; `colloid_cpu_check` (clx 47.0); the alx chorus by §1.3's method (47.8) into `advfx_chr.txt`; the Drum's dearest path (`elf_looppath.py`, `elf_blockpath.py` on `Drum_calcVoiceAsync`, `Drum_calcVoiceSyncBlock`, the inlined recalc; `control_cost.py`); `crumpbit_cpu_check`, `space_cpu_check`; `make -k -C tools/dsp_test all` (the known failures only: `voice_control` 14, `alkaline` AL-OD0) | `step0_baseline.txt` |
| **1** | C1–C6, C29 (KA-SOFT only) | `make all`; the grep gate (§2.1); `make -C tools/dsp_test katran` (all KA laws, KA-SOFT); `ui_os_check` (no loop changes; `Katran_*` paths may move by a constant) | `step1_rename_soft.txt` |
| **2a** | C7, C15 (the dry tap out, `srr` form not yet wired), C16 (plain wrappers), C29 (KA-DLY, KA-COMB) | `katran_cpu_check` (expect ≈ 372.9: −7); `katran` laws; `--level` after, into `kat_level.txt` | `step2a_comb.txt` |
| **2b** | C10, C11, C13, C18 (slew part), C21, C22–C24 (`kat_slew` only), C27 (slew) | `gen_kat_tables.py --check`; `special_tags` (`make_init_kat.py --check`); `katran_cpu_check` (≤ 380, expect ≈ 373.2); KA-SLEW | `step2b_slew.txt` |
| **2c** | C8 (SRR ids), C9 (`srrQ`, `srrMask`), C12, C14, C15 (`srr` form), C16 (SRR wrappers), C20, C25–C26 (ring names), C28, C29 (KA-SRR), C30 | `katran_cpu_check` (≤ 380, expect ≈ 374.8); KA-SRR, KT-FM; `katran_break_srr` caught | `step2c_srr.txt` |
| **2d** | C8 (polarity ids), C9 (`grQ` …), C17, C18–C19, C22–C27 (`kat_polarity`), C29 (KA-POL) | `katran_cpu_check` (≤ 380, expect ≈ 375); KA-POL, KA-FOLD; `special_tags`; `sizeof(KatranVoice)` ≤ 1,200 (the assert; record it) | `step2d_pol.txt` |
| **3** | C31, C32 | `make -C tools/dsp_test drum DRUM_RECORD=1` (writes `drum_zero.txt`), then twice `make … drum` (it must reproduce itself) | `step3_drum_harness.txt` |
| **4** | C33–C46 (two rows; not `spc_tone`), C38, the `drum` break | §3.4 gates (DR-ZERO, the funding rule, `ui_os_check`, `crumpbit_cpu_check`, `special_tags`) | `step4_drum.txt` |
| **5** | C33–C37 (`spc_tone` parts), C47–C61 | §4.7 gates | `step5_spc.txt` |
| **6** | C62–C73 | `gen_arp`, `gen_engine`, `menu_genfield`, `scene_gen` host targets; `ui_os_check`; `crumpbit_cpu_check` | `step6_arp.txt` |
| **7** | C74 (header), C75 (common part, rows 0–1), C76–C94, C96 (off / chr), C97 | §6.9 step 7 | `step7_advfx_frame.txt` |
| **8a–8d** | per type: its part of C75, its id (C79), its name (C89), its laws (C96), its tables (C95 with `phs`) | §6.9 step 8x, in the order `fld`, `cmb`, `phs`, `oct` | `step8<x>_<type>.txt` |
| **9** | none | `make clean && make all`; `make img`; `link_budget.py` (expect ≈ 702–703 KB, headroom ≈ 51 KB); `make -k -C tools/dsp_test all` (only the two known failures); `elf_s099_check`; `ui_os_check` (the expected differences only: the Katran, Drum, Spc and the mixer's inlined recalc); `katran_cpu_check`, `colloid_cpu_check`, `advfx_cpu_check`, `crumpbit_cpu_check`, `space_cpu_check`; a logging-off build (`DEV_MODE_LOGGING 0`) builds | `step9_final.txt` |

**Stops** (report, do not work around):
- the Katran over 380 at any sub-step;
- the Drum funding rule fails (§3.4);
- the Spc loops over 48 / 54 (§4.2 fallback, reported);
- chr dearer through the table (§6.9);
- any type over chr after its fallback;
- CrumpBit over 184;
- any loop outside the expected set moving in `ui_os_check`.

---

## 8. Device tests (step 10)

Build with `DEV_MODE_LOGGING 1` (as now). The S108 P0 TIM3 probe and the cycle probe
(`'p'`) are available. Delete `asavetrc.bin` first.

1. **Soft start.** A Scene holding a Katran (run 127) on a changed track, switched by PERF
   while playing: fade out, then the drone rises in ~20 ms with no kick. The same by a Kit load
   and an Instrument load (the Instrument load cuts, then rises: plan Q9 (a)). With the
   transport stopped: silent until a start.
2. **Katran rows.**
   - `slw` 0 sounds as before. `slw` 64 glides between notes, and the first note after a
     load lands.
   - `srA` / `srB` / `sAB` across Osc 2's range: aliasing that follows Osc 2. A very low
     Osc 2 at long `tim` jumps; that is expected.
   - `pol` − while sounding: no click, a hollow comb an octave down.
   - `pol` automated per step: no click.
3. **Katran comb.** Init.kat and two library patches: the comb at `tim` is clearly stronger
   than in S108's image. The level is within a few dB (compare with `kat_level.txt`).
4. **Drum.**
   - Every library Drum sounds as before, both new rows at 0. Do an A/B against the S108 R2
     image on two kits.
   - `amt` on the fm page: the FM stays after the envelope decays.
   - `env`: the cutoff sweeps with the mod envelope.
   - The mod page reads `dec slp pit fm`.
5. **Spc.**
   - A library Drum switched to Spc starts flat (`spt` 0).
   - `spt` −63 … +63 sweeps LP → flat → HP.
   - `spr` 127 with `fbk` high: one comb, the spread only widens.
   - Under T+D the mix page's `spt` shows "---"; under Spc `srt` shows "---".
6. **Arp.**
   - `mul` automated per step changes the repeat on the next window, and `rnd` / `shf` order
     does not change with it.
   - `vel` sits on sub-page 1.
   - A live arp follows lane automation of `mul` from the next note.
7. **Advanced FX.**
   - Each type on the clx and the alx.
   - Switching between types while a note sounds: no stale sound, and no bus Effect reseat
     (the Effect does not drop out).
   - `cmb` in tune across the keyboard.
   - The quiet test: a Scene change after a long `cmb` tail waits for it.
8. **CPU.** The two-Advanced Scenes that ran at 99 % (S101), each with every type in turn: the
   cycle probe ≤ 144k cycles a block; 0 underruns. The heaviest Katran Scene: ≤ 144k.
9. **AutoSave.** Edits to every new row save and reload, as S108 P1 established.

---

## 9. Statements this makes out of date (for you)

No step edits these (the S093 rule).

- **`MEMORY.md`:**
  - **The Katran bullet:** the CPU (≈ 375), 1,116 B → ≈ 1,144 B, 58 → 60 descriptors, "free
    58–59" (now used: `kat_slew`, `kat_polarity`; Part B retired), the ring/FM modes (+ `srA srB
    sAB`), the shaper's old name (now "Distortion", label "Distortn"), the dry tap (gone).
  - **Voice chain (Spc):** the tone is its own bipolar row (`spc_tone`, seeded 63); the
    feedback takes the time tap alone; the `srt` byte is `srt` only.
  - **Advanced effect page:** five effect types through a type table (`AdvFx.c`); the unit kept
    across "on" types.
  - **Pattern generators:** `gen_type_desc_t.seed_ignore`, `gen_buildSeed()`; the arp's `mul`
    is a lane field, `vel` the aux field.
  - **Flash headroom:** S108 P0 / P1 and this work's figure.
  - **Storage:** the per-row reset table (`instrumentManager_rowSeeds[]`) beside the S107 P2
    family seed.
- **`KATRAN_MODULE_REFERENCE.md`:** §4.1 (the delay read: no dry tap; the SRR form), §8 (pages,
  index map, row budget, `r/f` values, `pol`), §11 (the cost), every use of the old name.
  **`KATRAN_MODELLING_REFERENCE.md`:** "Dry tap" (l. 68), B comb (l. 322), the old name.
- **`MENU_UI_SPEC.md`:** the old name (1); the Drum mod / fm / filter / mix pages; the Spc mix
  page (`vol pan --- spc | spt`); the Advanced effect's per-type labels.
- **`INSTRUMENTS_DSP_REFERENCE.md`:** the Drum pages; the Drum's FM law (the constant depth)
  and its filter envelope.
- **`ARPEGGIATOR_GENERATOR.md`:** §2.4, §2.6, §3 (aux = `vel`, `mul` automatable), §9 (Morph:
  `mul` ordered), §10 (GA-21, GA-22; GEN-SWAP, GEN-SEED).
- **`PATTERN_GENERATORS.md`:** §2.3 (the aux example; the seed mask).
- **`COLLOID_MODULE_REFERENCE.md` / `ALKALINE_MODULE_REFERENCE.md`:** their Advanced sections.
- **`FILESYSTEM_SPEC.md`:** the new keys (`kat_slew`, `kat_polarity`, `osc2_mod_base`,
  `filter_env_amount`, `spc_tone`) and the reset seed.
- **`log_archive/103_…`, `105_…`, `000_SESSION_INDEX.md`, `volatile/S103_WORKING_NOTES.md`,
  `S105_WORKING_NOTES.md`, `OPEN_TESTS.md`:** the old name (history: yours to decide).
- **`knowledge_files/drafts/DRAFT_COLLOID_ALKALINE_ADVANCED_FX.md`:** superseded by plan §6 /
  this schedule §6 (yours to move to `drafts/done/`).

---

## 10. Ledgers

### 10.1 RAM (approved, D14)

| Owner | Region | Bytes | Gate |
|---|---|---|---|
| `KatranVoice` | runtime slot, SRAM1 | +28 (1,116 → ≈ 1,144) | 1,200 assert |
| `DrumVoice` | runtime slot | +20 (712 → 732) | 1,264 reserve |
| everything else | — | 0 | — |

### 10.2 Flash (estimates; each step records the measured figure)

| Item | Est. |
|---|---|
| Katran (table 512 B, SRR wrappers, rows, names) | +1.0 KB |
| Drum (rows, labels, `Drum_recalcFilter`) | +0.4 KB |
| Spc (`vspaceHpK` 256 B, four rows, seed table) | +0.5 KB |
| Arp | +0.1 KB |
| Advanced FX (table, four types × two forms, `advPhsA` 512 B, the chorus control's second copy, menu) | +6.6 KB |
| **Total** | **≈ +8.6 KB** → ≈ 702.8 KB, headroom ≈ 50.9 KB |

### 10.3 CPU (instructions a sample, estimated; each step's gate measures)

| Engine | Step 0 | After | Gate |
|---|---|---|---|
| Katran | 379.9 | ≈ 375 | 380 |
| Drum dearest | recorded | ≤ step 0 (VDIV rule) | step 0 |
| Spc loops | 48 / 54 | ≤ 48 / 54 | 48 / 54 |
| Advanced (each type) | chr 47.0 clx / 47.8 alx | each ≤ chr | chr |

---

## 11. Choices this schedule makes within the adopted plan

These follow from the answers and the code dive. Each is flagged so you can veto it before
step 1:

1. **`pol` goes on the click page,** cell 7 (the empty cell after `spr`). `slw` goes on the
   osc page, cell 8 (D2).
2. **`spc_tone` goes on the mix page's screen 2;** under Spc the mix page reads
   `vol pan --- spc | spt` (plan §R3.6). The alternative is the transient page's screen 2.
3. **The `spc_tone` law:**
   - LP from `tktFbLpK[1 + 2t]` (≈ 615 Hz .. 15.7 kHz);
   - HP from a new 30 Hz .. 3 kHz table (by ear; the step's listening may move both ends).
4. **The Katran polarity names are ` + ` / ` - `.**
5. **No Osc 2 floor in SRR;** a very long hold jumps.
6. **Every new FX type claims one unit,** so type changes between "on" types never reseat the
   bus Effect (Q10 allowed 0).
7. **The chorus's control gets a second entry** (`bbdChorus_controlCtl()`, the same body) so
   the table can call it directly; the host laws keep the old entry.
8. **Each type's numbers are by ear and are set at its step:**
   - `cmb`'s damping (6 kHz);
   - `oct`'s window (960 samples) and its D0 (32);
   - the phaser's centre (index 64 ≈ 800 Hz) and its sweep range (100 Hz .. 6.4 kHz).
9. **The Drum's ramp division becomes a multiply** (the funding). An armed fre / itp ramp
   step may differ by one rounding.
