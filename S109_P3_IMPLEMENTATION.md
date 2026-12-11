# S109 P3 — FX fixes: implementation

The implementation of `S109_P3_FX_FIXES.md` (the plan; read it first), in the tree. It logs every
change by file, lines (in the tree as it is on 2026-12-10, after the change), action, and a
description of what the change does, why, and what it costs. The code carries its own comment
blocks; this record quotes them with the code.

**Everything here is built and measured.** The firmware was built with `make -B all`, gated with
the repository's tools, and run through the host laws. The device run is still to do (O1).

- **The record of the code:** `tools/dsp_test/baselines/s109/p3/p3.patch`, 25 files.
  - It applies cleanly to HEAD 3155e0a8: checked with `git apply --check` in a clean worktree.
  - It reverse-applies to the working tree.
- **Where the listings come from:** the diffs in §2 are copied from that patch, and the
  `AdvFx.c` and `advfx.c` listings from the files, by a script. None is retyped.
- **The measurements:** each step's image was gated and recorded in
  `tools/dsp_test/baselines/s109/p3/step0.txt` … `step3.txt`.

---

## 0. Summary

### 0.1 Open items, first

| # | Item | Needs |
|---|---|---|
| O1 | **The device run.** This covers several things: the phaser's fixed feedback, set by ear (0.7 is the starting value); the fold types' level and feel on both engines; whether the clicks are gone (comb tuning, feedback, mix, the folds' `frq`); and the PRE send. P3 changes what P2's device run would test, so P2's open device items (the two-Advanced Scenes, by ear) and S109 P1's steps 9–10 and K5c should be run on this code. | you, on the device |
| O2 | **The knowledge files (plan §14) are not updated:** `MEMORY.md` (the Advanced effect page; the chorus's mix law; PRE now sets the send by the volume), `S109_P2_EXPANDED_ADV_FX.md` §3 and §11, `EFFECTS_MIXER_DSP_REFERENCE.md` (the fader gains), `COLLOID_MODULE_REFERENCE.md` (the effects by route). The project rule keeps a turn that touches them from touching anything else, so they are a separate turn. | your word to do it |
| O3 | **Five deviations from the plan (§3), each measured.** The one to look at first is D1: the Colloid's comb keeps its half-rate form in the mono routes, because the Alkaline's full-rate comb does not fit under the Colloid's 46.75. | your OK |
| O4 | **Stored data changes meaning, with no migration (the project rule):** <br>• a stored `fx` byte 2 … 5 now plays `phs cmb oct Tri` (it was `fld phs cmb oct`); <br>• a Scene saved in PRE with an instrument volume below 127 now sends less to the Effect, by that volume; <br>• the chorus's `mix` 64 is now −6 dB on each side (it was −3 dB). | — |
| O5 | **The three rows are shared by every type, and a type change keeps their values** (as in P2). For example, the Alkaline's default `dpt` 0 means `oct` −63 semitones, and `phs` at full depth on the smaller chain. The plan does not cover reseeding the rows on a type change; noted only. | your call |
| O6 | The Alkaline's level stays **deferred** (plan §9). | — |
| O7 | **The host suite's known failures are unchanged:** `voice_control` 14 and `alkaline` AL-OD0, both since S109 P1 step 0. | — |

### 0.2 What you asked for, and where it is

| Your point | Done | Where | Measured / law |
|---|---|---|---|
| PRE: the volume and its modulation move the send too; the other modes as today | yes | C1 `mixer.c` | FD-PRE, FD-KEEP; mixer hot loops equal, per block 780 → 773 |
| Phaser depth bipolar: the smaller chain below 63, the larger above | yes: Alkaline 4 / 8; Colloid stereo **4 / 6** (the fallback to 2 / 4 was not needed); Colloid mono routes 4 / 8 | C4.2 | ADV-PHS: 2 / 4 notches (Alkaline), 2 / 3 (Colloid stereo), 2 / 4 (mono route); contrast 20.7 … 21.3 dB |
| Phaser rate: 0 reset, 1 hold, audio rate tuned at the top | yes: 2 … 63 an LFO 0.05 … 20 Hz; 64 … 127 the played note × 2^((rte − 96)/12) | C4.2 | ADV-PHS rate law (0.2 %), hold, reset |
| Every third row a mix, 0 dry, 127 wet, one law | yes: linear on all six kinds, the chorus included | C4.1, C6 | ADV-MIX0, ADV-MIXR, CH-MIX0 / CH-LAW |
| `oct` `int` one semitone a step, −63 … +64; `dtn` one cent a step | yes | C4.4 | ADV-OCT head rate (1e-3) |
| `oct` slews: the Colloid at its `slw`, the Alkaline at its slide rate | yes | C3, C4.4, C9 | ADV-SLEW |
| `cmb` `tun` one semitone a step | yes, −63 … +64 | C4.3 | ADV-CMB periods T, T/2, T/4 |
| The Drum's eight fold types after `oct`, rows `vol frq mix` | yes | C4.5, C8, C10–C13 | ADV-FOLD (each kind against a double reference of the Drum's law) |
| All folds on the Colloid in its mono routes; the dear ones fall back to a triangle type in stereo | yes: Sin → Tri, SnD → TrD, Asn → Tri, Fd2 → TrI | C4.5 | ADV-FOLD fallback identity; ADV-ROUTE |
| Fix the clicks, especially the comb's tuning | the comb's pitch glides (20 ms); its feedback and every table type's mix ramp per sample or per pass (not the chorus's, D2); the folds' bias and DC term ramp per sample | C4.1, C4.3, C4.5 | ADV-CMB glide, ADV-MIXR, ADV-FOLD frq jump (945 a sample against 12,514 unramped) |

### 0.3 Steps and records

All records are in `tools/dsp_test/baselines/s109/p3/`.

| Step | What | Record |
|---|---|---|
| 0 | the base image (3155e0a8), every gate | `step0.txt`; `ui_os_base/` (the UI-OS baseline for this session) |
| 1 | the PRE fader (C1, C2) | `step1.txt` |
| 2 | the effects: the table, the types, the mix law, ids, names, the control record, the trigger flag (C3–C16) | `step2.txt` |
| 3 | the final image: step 2 plus the folds' bias ramp and two comment / constant tidy-ups | `step3.txt` |
| — | the whole host suite on the final source | `host.txt` |
| — | the source patch | `p3.patch` |
| — | the Colloid's nominal peak (for its fold input gain) | `col_level.c`, `col_level.txt` |
| — | the plan's probe loops | `loops.txt` (from planning) |

The plan's order (§13) had steps 2 … 6 gated one by one. They were built as one step and gated at
step 2, and again at step 3 (D5).

---

## 1. Measurements

### 1.1 Cost: every type, every form, against the chorus (step 3, final)

`tools/dsp_test/advfx_cpu.py` (C15). Each figure is instructions a sample:

loops / output samples a pass + (control + render entry + the dispatch helpers) / 32 + 14 a VDIV / 32.

The forms are `alx` (the Alkaline), `clx` (the Colloid's stereo route) and `clx-m` (the Colloid in
a mono route).

| Type | alx | clx (`str`) | clx-m |
|---|---|---|---|
| **chr (the budget)** | **47.59** | **46.75** | **46.75** |
| `phs` | 44.44 (8 stages, loop 74 a pair) | 44.50 (6 stages, 73 a pair) | 44.97 (8 stages, 74 a pair) |
| `cmb` | 47.28 (37, full rate) | 44.81 (68 a pair) | 44.81 (the same form, D1) |
| `oct` | 41.84 (71 a pair) | 43.50 (73 a pair) | 42.47 (the one-channel loop, 71) |
| `Tri` `TrD` `TrI` | 28.91 (20) | 40.38 (31, two channels) | 29.34 (20) |
| `Sin` `SnD` | 40.03 (31) | 40.38: plays `Tri` / `TrD` | 40.47 (31) |
| `Asn` | 38.00 (29) | 40.38: plays `Tri` | 38.44 (29) |
| `Chb` | 29.97 (21) | 43.44 (34) | 30.41 (21) |
| `Fd2` | 35.91 (27) | 40.38: plays `TrI` | 36.34 (27) |

**Every type fits on every form.** The tightest:
- the Alkaline's `cmb`, with 0.31 left;
- the Colloid's mono-route `phs`, with 1.78 left.

The controls cost a block:

| Control | Instructions a block |
|---|---|
| `phs` | 151 |
| `cmb` | 220 (2 VDIV) |
| `oct` | 131 |
| the folds | 171 (4 VDIV) |

None calls a function; the tool asserts it.

**For comparison, step 0 (P2's types):**

| Type | alx | clx |
|---|---|---|
| `fld` | 23.09 | 35.25 |
| `phs` | 40.84 | 45.00 |
| `cmb` | 41.88 | 43.22 |
| `oct` | 37.34 | 43.50 |

**What the measurements changed while building:**

- **`phs`, the Colloid's stereo form.** The first build used the plan's float gains (`gd x +
  gw v`): 84 a pair, **50.25, over**. The mix was moved to the integer law, one SMLAWB on the
  chain's integer output (`adv_phsMix()`): 73 a pair, 44.50. So 4 / 6 fits, and the 2 / 4 fallback
  was not needed. The Alkaline's form went from 76 to 74 a pair.
- **`oct`, the Colloid's stereo form.** The first build was 85 a pair, **48.84, over**. The
  attempts were:
  - one pointer for both sides: 88, worse, reverted;
  - the mix without its saturate: 83, still over, not kept;
  - the ring written after the heads, so the four inputs are not live across the head reads:
    69 a pair.

  The last was kept, with the saturate put back (73 a pair, 43.50), so every type uses one mix
  law. The heads read at least 16 ring samples behind the write, so the order is safe; ADV-OCT
  and ADV-ROUTE pass.
- **`oct`, the Colloid's mono route.** As the plan says, it runs the one-channel loop (42.47).
  The ring is the same in either form (half rate, the same layout, and L = R in a mono route), so
  a route change needs no re-seed.
- **The folds' bias ramp (step 3):**
  - Tri's loop +1, Sin's +2; the other kinds' loops are unchanged (their unused increments are
    removed);
  - the shared control +22 a block (+0.69 a sample).

### 1.2 The gates, base → final

| Gate | Step 0 (base) | Step 3 (final) |
|---|---|---|
| `elf_p4_check` | 84 / 84 exact; mixer hot loops 37 equal | the same |
| mixer per block | 780 | 773 (step 1: the PRE select's relayout) |
| `elf_s099_check` | 16 / 16 exact | the same |
| `ui_os_check`, loops | 178 | 161 exact and 17 missing against the base: the mixer's per-block fragments, relaid out at step 1. Against step 1's image: **185 / 185 exact** |
| `ui_os_check`, paths | — | `Alkaline_triggerVoice` 173 → 175 and `Colloid_triggerVoice` 104 → 106 (per note: the `fxTrig` store); `HiHat_triggerVoice` 277, as the base (it was 264 at step 1: relayout) |
| `colloid_cpu` | pwm6-par 400.8; clx-pwm6-par 447.6 | the same |
| `katran_cpu` | 376.2 | the same |
| `crumpbit_cpu` | 183.6 / 203.6 | the same |
| `space_cpu` | dly 234.5, rvb 189.5, ech 205.5 | the same |
| `Drum_calcVoiceAsync` | 79 | the same |
| Flash | 701,100 B | **705,236 B (+4,136)**; headroom 48,428 |
| ITCM / DTCM / FXBUF | 15,416 / 4,396 / 126,656 | the same |

The full outputs are in `step0.txt` … `step3.txt`.

### 1.3 Memory

- **Flash:** +4,136 B. Most of it is the new effect code (eight fold types, their per-row wrappers
  and the three-form phaser / shifter); about 8 B is the PRE select.
- **RAM:**
  - `AlkalineVoice` 636 → 640 B and `ColloidVoice` 1,248 → 1,252 B (arm-none-eabi-gcc `sizeof`,
    HEAD against now): `fxTrig` and its padding.
  - Both live in the fixed `INSTRUMENT_RUNTIME_SLOT_BYTES` 1,264-byte slot, so the image's RAM
    (DTCM statics, FXBUF) is unchanged. The Colloid now has 12 B left in its slot.
  - Every effect state still fits the unit's 288-byte tail (asserted per type).

### 1.4 The host laws (step 3)

`make -C tools/dsp_test advfx` (C16, C17):

```
  phs alx larger chain: 4 notches, contrast 21.3 dB
  phs alx smaller chain: 2 notches, contrast 20.7 dB
  phs clx larger chain: 3 notches, contrast 20.9 dB
  phs clx smaller chain: 2 notches, contrast 20.7 dB
  phs clx-m larger chain: 4 notches, contrast 21.3 dB
  phs clx-m smaller chain: 2 notches, contrast 20.7 dB
advfx ADV-CMB   failures: 0
advfx ADV-FOLD  failures: 0
advfx ADV-INIT  failures: 0
advfx ADV-MIX0  failures: 0
advfx ADV-MIXR  failures: 0
advfx ADV-OCT   failures: 0
advfx ADV-PHS   failures: 0
advfx ADV-ROUTE failures: 0
advfx ADV-SLEW  failures: 0
advfx ADV-TEXT  failures: 0
advfx ADV-TUNE  failures: 0
advfx_break_bias: caught (law ADV-FOLD fails as expected)
advfx_break_cmb: caught (law ADV-CMB fails as expected)
advfx_break_dir: caught (law ADV-OCT fails as expected)
advfx_break_fold: caught (law ADV-FOLD fails as expected)
advfx_break_glide: caught (law ADV-CMB fails as expected)
advfx_break_mixr: caught (law ADV-MIXR fails as expected)
advfx_break_oct: caught (law ADV-OCT fails as expected)
advfx_break_phs: caught (law ADV-PHS fails as expected)
advfx_break_slew: caught (law ADV-SLEW fails as expected)
```

The bias ramp's law, measured both ways: the largest step between adjacent samples on a `frq` jump
from 0 to 127, a constant input folded hard.

| Form | With the ramp | Without (the break) |
|---|---|---|
| alx | 946 | 12,514 |
| clx | 945 | 1,634 |
| clx-m | 945 | 1,634 |

The whole host suite (`make -k -C tools/dsp_test all`) on the final source:

```
make: *** [alkaline] Error 1
voice_control failures: 0
voice_control failures: 14
  AL-OD0 FAIL: golden file missing or short (0, 0)
AL-OD0: 1 failure(s)
## reading: voice_control 14 and alkaline AL-OD0 are the suite's known failures (S109 P1 step 0; P2's host.txt).
## every other target: 116 zero-failure lines, 169 breaks caught; exit 2 from the alkaline target only.
```

### 1.5 The Colloid's fold input gain

The plan's §6.4 sets each engine's fold input gain from its measured nominal peak, so that folding
starts in the first quarter of `vol`.

- **The Alkaline:** −17 dBFS at its init settings (plan §9), 0.144 of full scale. So its gain is
  ×5, and folding starts by `vol` 32.
- **The Colloid:** measured on the host model (`col_level.txt`, 30 peaks over notes, velocities and
  both routes). It peaks at **0.53 … 0.88 of full scale** already, so its gain is **×1**, and
  folding starts by `vol` 24.

  The first code had a placeholder of ×2. That would have folded at `vol` 0, so it was replaced by
  the measured figure. The voice has random elements, so the peaks vary run to run; the record
  keeps five runs.

---

## 2. Change log

Each entry gives the file, the lines in the current tree, the action, what the change does and
why, then the code: the diff from `p3.patch`, or, for the rewritten files, the listing.

### C1 — `Core/DSPAudio/mixer.c:538–545, :567–592`, modify (step 1)

**What:** `mixer_faderGains()` forms `vf = volume × fader` once.
- The dry is `vf`.
- Under PRE the send is `send × vf`.
- POST, FX and XFD take the send from the fader alone, as before.

**Why:** you decided (plan §8.2) that under PRE the volume, its modulation and the fader sit ahead
of the dry / send split. An LFO on `instrument_vol` writes the same field the menu writes, so
the volume as a whole moves the send under PRE.

**Cost:**
- the same multiplies; the PRE factor is a select;
- the mixer's hot loops are unchanged (`elf_hotloops` 37 equal);
- the per-block path is 780 → 773 (relayout);
- flash +8 B.

**Note (in the comment):** a Scene saved in PRE with a volume below 127 now sends less.

```diff
diff --git a/Core/DSPAudio/mixer.c b/Core/DSPAudio/mixer.c
index cb18a5ac..2531de20 100644
--- a/Core/DSPAudio/mixer.c
+++ b/Core/DSPAudio/mixer.c
@@ -535,11 +535,14 @@ static void mixer_addVoiceInt16ToOutput(uint8_t dest,
  *
  * Inputs: zero-based Scene slot, active Scene index, and the retained or
  * step-overridden fader/send values. Output: mix_gain feeds the normal routed
- * output and send_gain feeds the pre-volume FX bus. PRE scales both taps,
- * POST scales only the dry mix, FX scales only the send, and XFD (S074)
- * crossfades: the dry tap follows the fader and the send follows the mirrored
- * fader. The voice volume remains on the dry tap for all modes. Affiliate:
- * mixer_calcNextSampleBlock().
+ * output and send_gain feeds the FX bus. PRE scales both taps, POST scales
+ * only the dry mix, FX scales only the send, and XFD (S074) crossfades: the
+ * dry tap follows the fader and the send follows the mirrored fader.
+ * S109 P3: under PRE the voice volume sits with the fader ahead of the
+ * dry / send split (send = send x volume x fader), so the volume, its
+ * modulation (LFO, velocity) and the fader move both taps together; under
+ * POST, FX and XFD the send stays independent of the volume, as before.
+ * Affiliate: mixer_calcNextSampleBlock().
  */
 /* The Scene domain limit and the last mixer mode must agree (S074). */
 _Static_assert(MIXER_FADER_XFD == SCENE_FADER_SETTING_MAX,
@@ -561,8 +564,32 @@ static void mixer_faderGains(uint8_t slot,
 			/ 127.0f;
 	const uint8_t mode = scene_getVoiceFaderSetting(scene_index, slot);
 
-	*mix_gain = volume * fader;
-	*send_gain = send * fader;
+	/*
+	 * S109 P3: the PRE send follows the volume (user, 2026-12-09).
+	 *
+	 * What:       vf = volume x fader is the one gain ahead of the dry / send
+	 *             split; the dry is vf in every mode but FX (below), and under
+	 *             PRE the send is send x vf. The other modes take the send
+	 *             from the fader alone, as before (POST and XFD then replace it
+	 *             below; FX keeps send x fader).
+	 * Why:        an LFO (or velocity) on instrument_vol writes the voice's vol
+	 *             field, the same field the menu, a load and Morph write; with
+	 *             the send pre-volume, a volume LFO moved the dry only, which
+	 *             under PRE (the fader acting on both taps) is not what a
+	 *             player expects. The base volume and its modulation share one
+	 *             field, so the user chose the volume as a whole ahead of the
+	 *             split under PRE: turning vol down lowers the send too.
+	 * Cost:       the multiply count is unchanged (volume x fader, then send x
+	 *             the PRE / other factor); the factor is a select.
+	 * Note:       a Scene saved in PRE with a volume below 127 now sends less to
+	 *             the Effect than before, by its volume (no migration).
+	 */
+	{
+		const float vf = volume * fader;
+
+		*mix_gain = vf;
+		*send_gain = send * ((mode == MIXER_FADER_PRE) ? vf : fader);
+	}
 	if (mode == MIXER_FADER_POST) {
 		*send_gain = send;
 	} else if (mode == MIXER_FADER_FX) {
```

### C2 — `tools/dsp_test/modules/fader.c`, add; `tools/dsp_test/Makefile` target `fader`, add (step 1)

**What:** the host laws on the extracted `mixer_faderGains()`.
- **FD-PRE:** dry = volume × fader and send = send × volume × fader, over volume, fader, send and
  the gate at 0, a middle value and 1.
- **FD-KEEP:** POST, FX and XFD equal a reference copy of the pre-P3 function exactly, as does
  PRE at volume 1.

The break, the PRE select replaced by `fader`, must fail FD-PRE.

**Result:** FD-PRE 0 failures, FD-KEEP 0, the break caught.

```diff
diff --git a/tools/dsp_test/modules/fader.c b/tools/dsp_test/modules/fader.c
new file mode 100644
index 00000000..d2d2da28
--- /dev/null
+++ b/tools/dsp_test/modules/fader.c
@@ -0,0 +1,103 @@
+/*
+ * fader.c - host law for the mixer's fader / send gains (S109 P3).
+ *
+ * What:       builds the real mixer_faderGains() (extract.py --func, mixer.c)
+ *             against stubs for its inputs (the slider, the voice volume, the
+ *             send byte, the fader mode, the mirrored slider law, the gate),
+ *             and checks:
+ *               FD-PRE   under PRE: dry = volume x fader, send = send x volume
+ *                        x fader, for volume, fader, send and the gate each at
+ *                        0, a middle value and 1 (the gate also 0.37);
+ *               FD-KEEP  under POST, FX and XFD: both gains exactly equal a
+ *                        reference copy of the function as it was before S109
+ *                        P3, and under PRE the dry is unchanged and the send at
+ *                        volume 1 is the old send exactly.
+ * Why:        S109 P3 (S109_P3_FX_FIXES.md §8): the PRE send follows the
+ *             volume; the other modes must not move.
+ * Breaks:     the Makefile's fader target removes the PRE factor (send x
+ *             fader under PRE again): FD-PRE must fail.
+ * Accessors:  make -C tools/dsp_test fader.
+ */
+#include <stdint.h>
+#include <stdio.h>
+#include <math.h>
+
+#define MIXER_FADER_PRE   0u
+#define MIXER_FADER_POST  1u
+#define MIXER_FADER_FX    2u
+#define MIXER_FADER_XFD   3u
+#define MIXER_FADER_SMOOTH_ALPHA 0.15f
+
+/* the function's inputs, set by each case */
+static float slider_vol[6];
+static float mixer_fader_smooth[6];
+static float t_volume, t_gate;
+static uint8_t t_send, t_mode;
+
+static float instrumentManager_runtimeVolume(uint8_t slot) { (void)slot; return t_volume; }
+static uint8_t preset_getEffectiveFxSendAmount(uint8_t scene, uint8_t slot) { (void)scene; (void)slot; return t_send; }
+static uint8_t scene_getVoiceFaderSetting(uint8_t scene, uint8_t slot) { (void)scene; (void)slot; return t_mode; }
+static float instrumentManager_gateGain(uint8_t slot) { (void)slot; return t_gate; }
+/* the mirrored slider law: any fixed function serves (the reference uses the same one) */
+static float adc_sliderGainMirrored(float g) { return (1.0f - g) * (1.0f - g); }
+
+#include "fader_gains.host.c"     /* mixer_faderGains() from mixer.c */
+
+/* the function before S109 P3 (the reference for FD-KEEP) */
+static void ref_faderGains(uint8_t slot, uint8_t scene_index, float *mix_gain, float *send_gain)
+{
+	const float fader = mixer_fader_smooth[slot];
+	const float volume = instrumentManager_runtimeVolume(slot);
+	const float send = (float)preset_getEffectiveFxSendAmount(scene_index, slot) / 127.0f;
+	const uint8_t mode = scene_getVoiceFaderSetting(scene_index, slot);
+
+	*mix_gain = volume * fader;
+	*send_gain = send * fader;
+	if (mode == MIXER_FADER_POST)
+		*send_gain = send;
+	else if (mode == MIXER_FADER_FX)
+		*mix_gain = volume;
+	else if (mode == MIXER_FADER_XFD)
+		*send_gain = send * adc_sliderGainMirrored(fader);
+	*mix_gain *= t_gate;
+	*send_gain *= t_gate;
+}
+
+static unsigned fails[2];
+
+int main(void)
+{
+	static const float lv[] = { 0.0f, 0.37f, 1.0f };
+	static const uint8_t sv[] = { 0u, 50u, 127u };
+	static const float gv[] = { 0.0f, 0.37f, 1.0f };
+
+	for (unsigned mode = 0u; mode < 4u; mode++)
+		for (unsigned a = 0u; a < 3u; a++)          /* volume */
+			for (unsigned b = 0u; b < 3u; b++)      /* fader (0 and 1 bypass the smoother) */
+				for (unsigned c = 0u; c < 3u; c++)  /* send */
+					for (unsigned d = 0u; d < 3u; d++) { /* gate */
+						float m, s, rm, rs;
+
+						t_volume = lv[a]; t_send = sv[c]; t_gate = gv[d]; t_mode = (uint8_t)mode;
+						slider_vol[0] = lv[b];
+						mixer_fader_smooth[0] = lv[b];
+						mixer_faderGains(0u, 0u, &m, &s);
+						ref_faderGains(0u, 0u, &rm, &rs);
+						if (mode == MIXER_FADER_PRE) {
+							const float want = (float)sv[c] / 127.0f * lv[a] * lv[b] * gv[d];
+
+							if (m != rm)
+								fails[1]++, printf("  FD-KEEP FAIL: PRE dry changed (%g, %g)\n", m, rm);
+							if (fabsf(s - want) > 1e-6f)
+								fails[0]++, printf("  FD-PRE FAIL: send %g, want %g (vol %g fader %g send %u gate %g)\n",
+								                   s, want, lv[a], lv[b], sv[c], gv[d]);
+							if (lv[a] == 1.0f && s != rs)
+								fails[1]++, printf("  FD-KEEP FAIL: PRE send at volume 1 (%g, %g)\n", s, rs);
+						} else if (m != rm || s != rs) {
+							fails[1]++;
+							printf("  FD-KEEP FAIL: mode %u (%g %g) against (%g %g)\n", mode, m, s, rm, rs);
+						}
+					}
+	printf("fader FD-PRE  failures: %u\nfader FD-KEEP failures: %u\n", fails[0], fails[1]);
+	return 0;
+}
```

### C3 — `Core/DSP/Instruments/Chorus/AdvFx.h`, modify (6 hunks)

**What:**
- The type count is 13.
- The control record `adv_fx_ctl_t` gains three bytes (it stays 16 bytes, on the stack):
  - `form`: 1 when the block runs the one-channel form (always on the Alkaline; on the Colloid
    in a mono route);
  - `slew`: the Colloid's `slw`, the shifter's glide;
  - `trig`: a note started since the last block; the decaying folds restart on it.
- The `renderStereo` contract notes that the table types follow the form their control recorded.
- The header's comment gives the new list, and says that every third cell is a mix.

**Why:** one record carries what every type's control needs on both engines (P2's rule). The
form must be chosen in the control (which sees the voice) and kept for the render (which sees
only the unit).

```diff
diff --git a/Core/DSP/Instruments/Chorus/AdvFx.h b/Core/DSP/Instruments/Chorus/AdvFx.h
index c63c1a03..21a01d12 100644
--- a/Core/DSP/Instruments/Chorus/AdvFx.h
+++ b/Core/DSP/Instruments/Chorus/AdvFx.h
@@ -10,10 +10,12 @@
  *                                             context: the slot's async);
  *               renderMono(unit, left, right) the Alkaline: mono in (left),
  *                                             stereo out (left, right);
- *               renderStereo(unit, l, r, src) the Colloid: stereo, in place
- *                                             (src BBD_SRC_LR / _MID: the
- *                                             chorus reads it; the S109 P2
- *                                             types use one form each);
+ *               renderStereo(unit, l, r, src) the Colloid: in place on its
+ *                                             two blocks (src BBD_SRC_LR /
+ *                                             _MID: the chorus reads it; S109
+ *                                             P3: the other types follow the
+ *                                             form their control recorded,
+ *                                             adv_fx_ctl_t.form);
  *               tailDone(unit)                1 once the host has been quiet
  *                                             long enough for the wet to end;
  *             and the menu's view of the three common rows (dpt, rte, mix):
@@ -23,6 +25,9 @@
  *                                             dtype's own text).
  *             Row 0 (off) claims nothing and has no functions; callers
  *             reach the functions only while a unit is bound.
+ * S109 P3:    the list is off chr phs cmb oct and the Drum's eight fold types
+ *             (Tri TrD Sin SnD Asn Chb TrI Fd2); fld is gone. Every row's
+ *             third cell is a mix (0 dry, 127 wet).
  * Why:        S109 P2 adds four effects beside the chorus. One row per type
  *             replaces a switch in the writer, the unit claim, both
  *             engines' control and render, the quiet test, the labels and
@@ -49,7 +54,7 @@
 #define ADVFX_STATE_BYTES   ((FXBUF_VOICE_UNIT_SAMPLES - ADVFX_STATE_OFS) * 2u)
 /* The table's rows: every type id. ADV_FX_COUNT (the selectable list,
  * InstrumentManager.h) equals it (asserted in AdvFx.c). */
-#define ADVFX_TYPE_COUNT    6u
+#define ADVFX_TYPE_COUNT    13u
 /* The three common rows, in the menu's order (fx dpt rte mix). */
 #define ADVFX_ROW_DPT       0u
 #define ADVFX_ROW_RTE       1u
@@ -68,14 +73,22 @@
  *             trigger note) and midiFreq (the osc.midiFreq word, coarse in the
  *             high byte, fine in the low; the Colloid, whose slew is per
  *             oscillator).
- * Why:        one 12-byte record in place of the chorus's eight arguments, so
+ *             S109 P3: form (1: the one-channel form this block: always on
+ *             the Alkaline; on the Colloid in a mono route, where its two
+ *             outputs are the same signal; 0: the Colloid's stereo form);
+ *             slew (the Colloid's slw byte: the shifter's glide; unused on the
+ *             Alkaline, which glides at its slide's rate); trig (1 when the
+ *             host started a note since the last block: the decaying folds'
+ *             restart).
+ * Why:        one 16-byte record in place of the chorus's eight arguments, so
  *             every type's control has one signature on both engines; the
- *             note formula only runs in the comb's control.
+ *             note formula only runs where a type needs the pitch.
  */
 typedef struct {
 	float    hz;
 	uint8_t  dpt, rate, mix, quiet, drive, note;
 	uint16_t midiFreq;
+	uint8_t  form, slew, trig;
 } adv_fx_ctl_t;
 
 typedef struct {
```

### C4 — `Core/DSP/Instruments/Chorus/AdvFx.c`, rewrite (1,354 lines)

The file is rewritten. P2's `fld`, its equal-power `adv_mix()` / `adv_add()`, the ± phaser and the
stop table `advOctStops[]` are gone. Each part follows, with its lines and the code.

#### C4.0 — the header and the includes, :1–92

**What:** the type list and each type's laws, as built:
- the mix law;
- the cost rule (every type, engine and form ≤ the chorus on its engine; constant CPU);
- `voiceFold.h` included (the `VOICE_FOLD_*` ids, `voiceFold_decayStep[]`);
- three asserts: the table's size, the state offset, and the fold ids in the Drum's order.

```c
/*
 * AdvFx.c - the Advanced types' effect table and its types (S109 P2; S109 P3).
 * Contract: AdvFx.h. Plans: S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md.
 *
 * Types (ADV_FX_*, InstrumentManager.h):
 *   off  0  no unit, no work.
 *   chr  1  the BBD chorus (BbdChorus.c), unchanged. The slot's async and
 *           sync call it directly (its cost must not move); its row here
 *           holds init and tailDone (the writer, the quiet test) and its
 *           renders, and no control (the async's direct call).
 *   phs  2  phaser (S109 P3): first-order allpass stages at half rate (one
 *           pass per output pair, the chorus's trade: the wet band 11 kHz;
 *           the sweep's top 6.4 kHz below it), swept by a triangle whose
 *           coefficient is formed every pass (audio-rate capable), fixed
 *           feedback 0.7. dpt bipolar: 63 no sweep; below, the smaller chain;
 *           above, the larger, the depth rising to each end (the chains: 4 /
 *           8 stages in the one-channel form, 4 / 6 in the Colloid's stereo
 *           form; the switch crossfades over one block). rte: 0 stopped at the
 *           reset phase, 1 stopped where it is, 2 .. 63 an LFO 0.05 .. 20 Hz
 *           (log), 64 .. 127 audio rate tuned to the played note, semitones
 *           (96 = the note). mix: the clean input against the phaser's own
 *           output (the dry and the allpass chain summed equally), so 127 is
 *           the full phaser. The same sign on both sides.
 *   cmb  3  a comb tuned to the played note: an interpolated read at
 *           T = fs / f, a one-pole damping in the loop (6 kHz); dpt the
 *           feedback, bipolar (63 = 0; below: inverted, the odd-harmonic
 *           comb), ramped per sample; rte the tuning, one semitone a step,
 *           -63 .. +64 (63 = the note), the pitch gliding over about 20 ms;
 *           mix dry / wet. One 2,048-sample ring: the Alkaline's at the full
 *           rate (lowest pitch 21.6 Hz), the Colloid's at half rate on the mid
 *           in both routes (the wet band 11 kHz), its wet to both sides.
 *   oct  4  octave / harmonics doubler: a two-head granular pitch shifter at
 *           half rate on one 1,024-sample ring (heads half a window apart,
 *           triangular crossfade, window 480 ring samples, 21.8 ms); dpt the
 *           interval, one semitone a step, -63 .. +64 (63 = 0); rte the
 *           detune, one cent a step, -63 .. +64; mix dry / wet (S109 P3: was a
 *           level over a unity dry). The interval glides: on the Colloid at
 *           its slw row's rate, on the Alkaline at its slide's (22 ms). The
 *           Colloid's stereo route shifts the mid and mixes it into both
 *           sides; its mono routes run the one-channel form.
 *   Tri .. Fd2  5 .. 12  the Drum's WFd fold types (voiceFold.c), one type
 *           each, the Drum's laws: dpt vol (the depth, squared, x1 .. x8;
 *           TrI x1 .. x16), rte frq (each type's second control: Tri / Sin /
 *           TrI the bias, TrD / SnD the decay time, Asn the even accent, Chb
 *           the T3 blend, Fd2 the stage-2 ratio), mix dry / wet. The signal
 *           enters through a fixed per-engine input gain (the Drum's inGain
 *           role), so folding starts early on the knob. The one-channel form
 *           (the Alkaline; the Colloid in a mono route) runs every type; the
 *           Colloid's stereo form runs Tri TrD TrI Chb, and Sin / SnD / Asn /
 *           Fd2 play Tri / TrD / Tri / TrI there (their stereo loops exceed
 *           the budget).
 * Mix:        every table type's third row is a linear crossfade (S109 P3):
 *             out = x + (wet - x) m, m = bbdMixGain[mix]'s wet half (0 ..
 *             32,767), ramped per pass from the last block's value; mix 0 is
 *             the input exactly, 127 the wet to within 1 / 32,768 of the dry.
 * Cost rule:  every type, on each engine and form, costs no more than the
 *             chorus on that engine (loops / samples per pass + (control +
 *             render entry + InstrumentManager's dispatch helpers) / 32 + 14
 *             cycles a VDIV / 32; tools/dsp_test/advfx_cpu.py), so the
 *             Advanced slot's charge (its dearest type) does not move.
 *             Constant CPU: each loop runs the same instructions at every row
 *             value.
 * Build:      -Ofast -fno-lto (the Makefile's BbdChorus rule and reason);
 *             flash, no ITCM.
 */
#include <math.h>
#include <string.h>
#include "AdvFx.h"
#include "AdvFxTables.h"
#include "BbdChorus.h"
#include "BbdChorusTables.h"
#include "InstrumentManager.h"    /* ADV_FX_*, ADV_FX_COUNT */
#include "AlkalineControl.h"      /* alk_exp2f(), alk_log2f(), ALK_LOG2E */
#include "MidiPitch.h"            /* midiPitch_detune(), MIDI_DEFAULT_TRIGGER_NOTE */
#include "voiceFold.h"            /* VOICE_FOLD_*, voiceFold_decayStep[] */

_Static_assert(ADVFX_TYPE_COUNT == ADV_FX_COUNT,
               "advFxTypes[] must have one row per ADV_FX_* type");
_Static_assert(ADVFX_STATE_OFS == BBD_STATE_OFS,
               "every type keeps its state where the chorus does");
_Static_assert(ADV_FX_FOLD_FD2 - ADV_FX_FOLD_TRI == VOICE_FOLD_FD2 &&
               ADV_FX_FOLD_TRD - ADV_FX_FOLD_TRI == VOICE_FOLD_TRD &&
               ADV_FX_FOLD_SIN - ADV_FX_FOLD_TRI == VOICE_FOLD_SIN &&
               ADV_FX_FOLD_SND - ADV_FX_FOLD_TRI == VOICE_FOLD_SND &&
               ADV_FX_FOLD_ASN - ADV_FX_FOLD_TRI == VOICE_FOLD_ASN &&
               ADV_FX_FOLD_CHB - ADV_FX_FOLD_TRI == VOICE_FOLD_CHB &&
               ADV_FX_FOLD_TRI_INT - ADV_FX_FOLD_TRI == VOICE_FOLD_TRI_INT,
               "the fold types keep the Drum's order (ADV_FX_FOLD_TRI + VOICE_FOLD_*)");

/*
 * The DSP multiplies (S109 P2; the chorus's bbd_* set, BbdChorus.c).
 * What:       adv_smlawb(a, b, acc) = acc + (a x (int16)b[15:0]) >> 16, and
```

#### C4.1 — the DSP multiplies, the mix, the common head, the ramp step, the pitch helper, :93–243

- **`adv_xf(x, wet2, m)`, :130–145.** The one mix law: `x + (wet − x)·m/32768`, with m the wet
  share in Q15 (`bbdMixGain[mix] >> 16`). It is one SMLAWB, a subtract and a saturate. m 0 is the
  input exactly; m 32,767 leaves 1/32,768 of dry (−90 dB). It replaces P2's equal-power pair.
- **`AdvHdr`, :147–170.** It gains `form` and the mix ramp: `m0` / `ms` / `mEnd`, the block's
  start, its step a pass, and its end.
- **`adv_stepOf()`, :172–180 (new; found by a law).** A ramp's step is now rounded toward zero.
  - The bug: an arithmetic shift alone floors, so a falling ramp stepped past its target. Mix 0
    was reached as −31/32,768 for one block, and the comb's feedback could pass ±0.98 by as much.
  - ADV-MIXR found it; the `mixr` break checks the landing.
- **`adv_hdrStep()`, :182–209.** The quiet count, the tail and the form. The mix ramps a pass
  from the last block's end, and lands exactly within two blocks. A change under one step a pass
  lands at once, so the ends, 0 and 32,767, are exact.
- **`adv_noteLog2()`, :221–243.** P2's comb pitch formula, shared now by the comb and the
  phaser's tuned rates: the Alkaline's `osc.freq`, or the Colloid's note formula.

```c
 *             adv_smlawt with b's high half; adv_smulwb without an
 *             accumulator; adv_ssat16. One instruction each on the device;
 *             the exact C forms on the host.
 */
static inline __attribute__((always_inline)) int32_t adv_smlawb(int32_t a, uint32_t b, int32_t acc)
{
#if defined(__ARM_FEATURE_DSP)
	int32_t r;
	__asm__ ("smlawb %0, %1, %2, %3" : "=r"(r) : "r"(a), "r"(b), "r"(acc));
	return r;
#else
	return (int32_t)(((int64_t)a * (int16_t)(b & 0xFFFFu)) >> 16) + acc;
#endif
}

static inline __attribute__((always_inline)) int32_t adv_smulwb(int32_t a, uint32_t b)
{
#if defined(__ARM_FEATURE_DSP)
	int32_t r;
	__asm__ ("smulwb %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
	return r;
#else
	return (int32_t)(((int64_t)a * (int16_t)(b & 0xFFFFu)) >> 16);
#endif
}

static inline __attribute__((always_inline)) int16_t adv_ssat16(int32_t x)
{
#if defined(__ARM_FEATURE_DSP)
	int32_t r;
	__asm__ ("ssat %0, #16, %1" : "=r"(r) : "r"(x));
	return (int16_t)r;
#else
	return (int16_t)((x > 32767) ? 32767 : ((x < -32768) ? -32768 : x));
#endif
}

/*
 * The mix (S109 P3: one linear law for every table type).
 * What:       out = x + 2 (wet - x) m / 65,536 = x + (wet - x) m / 32,768,
 *             wet2 = the wet x 2, m the wet share (0 .. 32,767, Q15) in the
 *             low half: one SMLAWB, a subtract and a saturate. m 0 is the
 *             input exactly (law ADV-MIX0); m 32,767 leaves 1 / 32,768 of the
 *             dry (-90 dB).
 * Why:        the user: every type's third row is a mix, fully dry at 0 and
 *             fully wet at 127, the same law everywhere; the linear form is
 *             also one instruction cheaper an output than S109 P2's two-gain
 *             form, which is what lets the Colloid's oct carry a true mix.
 */
static inline __attribute__((always_inline)) int16_t adv_xf(int32_t x, int32_t wet2, int32_t m)
{
	return adv_ssat16(adv_smlawb(wet2 - (x << 1), (uint32_t)m, x));
}

/*
 * The common head of every table type's state (S109 P2; S109 P3).
 * What:       idle (blocks since the host went quiet, held at 0xFFFF);
 *             tail (the blocks this type's wet needs to die away, set by its
 *             control); mono (1 for the Alkaline: the engine); form (1 when
 *             this block runs the one-channel form: the Alkaline, or the
 *             Colloid in a mono route; set by the control from adv_fx_ctl_t);
 *             m0 / ms / mEnd (the mix's wet share, Q15: the block's start,
 *             its per-pass step, the block's end, which the next block starts
 *             from).
 * Why:        the quiet test must not cut a wet tail (tailDone()); the mix
 *             ramps per pass so a turned mix knob does not zipper (S109 P3,
 *             plan §7).
 */
typedef struct {
	uint16_t idle;
	uint16_t tail;
	uint8_t  mono;
	uint8_t  form;
	uint8_t  pad[2];
	int32_t  m0;
	int32_t  ms;
	int32_t  mEnd;
} AdvHdr;

/*
 * diff / 2^sh rounded toward zero (S109 P3): a ramp's step per pass. An
 * arithmetic shift alone floors, so a falling ramp would step past its target
 * (by up to 2^sh - 1 at the block's end: mix 0 reached as -31 / 32,768).
 */
static inline __attribute__((always_inline)) int32_t adv_stepOf(const int32_t diff, const uint32_t sh)
{
	return (diff + ((diff >> 31) & (int32_t)((1u << sh) - 1u))) >> sh;
}

/*
 * The block's common control (S109 P3).
 * What:       the quiet count and the tail; the form; the mix ramp: the target
 *             wet share mT (bbdMixGain[mix] >> 16, linear), the step per pass
 *             (passes = 1 << sh: 32 at the full rate, 16 at half rate) from
 *             the last block's end. A difference below one step per pass lands
 *             at once (the ramp's floor would otherwise stop short of the
 *             target: the ends 0 and 32,767 must be exact).
 */
static inline void adv_hdrStep(AdvHdr *h, const adv_fx_ctl_t *c, const uint16_t tail,
                               const uint32_t sh)
{
	const int32_t mT = (int32_t)(bbdMixGain[c->mix & 127u] >> 16);
	const int32_t diff = mT - h->mEnd;

	h->idle = c->quiet ? (uint16_t)((h->idle < 0xFFFFu) ? h->idle + 1u : 0xFFFFu) : 0u;
	h->tail = tail;
	h->form = c->form;
	if (((diff < 0) ? -diff : diff) < (int32_t)(1u << sh)) {
		h->m0 = mT;
		h->ms = 0;
		h->mEnd = mT;
	} else {
		h->m0 = h->mEnd;
		h->ms = adv_stepOf(diff, sh);
		h->mEnd = h->m0 + (h->ms << sh);
	}
}

static uint8_t adv_tailDone(const int16_t *unit)
{
	const AdvHdr *const h = (const AdvHdr *)(const void *)(unit + ADVFX_STATE_OFS);

	return (uint8_t)(h->idle >= h->tail);
}

/* The state pointer in the unit's tail. */
#define ADV_STATE(type_, unit_) ((type_ *)(void *)((unit_) + ADVFX_STATE_OFS))

/*
 * The host's pitch in log2 Hz (S109 P2's comb formula, shared S109 P3).
 * What:       log2 c->hz when the host keeps one (the Alkaline: osc.freq,
 *             slide and Tuning in), else the note formula (the Colloid's,
 *             ColloidVoice.c): n = (midiFreq >> 8) + note -
 *             MIDI_DEFAULT_TRIGGER_NOTE clamped 0..127, log2 440 + (n - 69) /
 *             12 + the fine detune (midiPitch_detune()).
 * Accessors:  the comb's delay; the phaser's tuned rates.
 */
#define ADV_LOG2_440       8.78135971f
static float adv_noteLog2(const adv_fx_ctl_t *c)
{
	int32_t n;
	float x;

	if (c->hz > 0.0f)
		return alk_log2f(c->hz);
	n = (int32_t)(c->midiFreq >> 8) + (int32_t)c->note - (int32_t)MIDI_DEFAULT_TRIGGER_NOTE;
	x = midiPitch_detune((uint8_t)(c->midiFreq & 0xFFu)) - 1.0f;
	n = (n < 0) ? 0 : ((n > 127) ? 127 : n);
	return ADV_LOG2_440 + ((float)n - 69.0f) * (1.0f / 12.0f)
	     + x * (ALK_LOG2E - 0.5f * ALK_LOG2E * x);
}
```

#### C4.2 — `phs`, the phaser, :245–486

**What (plan §1–§2):**
- **The chain.** One chain of first-order allpass stages at half rate (one pass an output pair),
  tapped after the smaller count and at the larger count. The tap blend `bl` ramps to the chosen
  side over one block, so crossing 63 does not jump.
- **Feedback:** fixed, `ADV_PHS_FB` 0.7 (to be set by ear, O1).
- **The coefficient** is formed every pass from the triangle, `a = aLo + aSpanS·|ph|`: the sweep
  can run at audio rate.
- **`dpt`:** 63 means no sweep. The magnitude sets the sweep's ends, index 64 ∓ 63·depth into the
  half-rate `advPhsA[]` (interpolated). Below 63 is the smaller chain, above the larger; 63 keeps
  the side.
- **`rte`:**
  - 0: the phase held at 0 (the sweep's start);
  - 1: the phase held where it is;
  - 2 … 63: an LFO, 0.05 × 400^((rte − 2)/61) Hz;
  - 64 … 127: the played note × 2^((rte − 96)/12).

  Each is capped at fs/4 (half a cycle a pass).
- **The mix** (`adv_phsMix()`, :354–364): the wet is the phaser's own output, (x + v)/2, so the
  crossfade is `x + (v − x)·m/2`. That is one SMLAWB on the integer chain output. The output has
  the same sign on both sides.
- **The forms:**
  - `adv_phsRenderMono()`, :366–424: 4 / 8 stages, on the Alkaline and the Colloid's mono routes.
  - `adv_phsLoopStereo()`, :425–474: 4 / 6 stages on the mid, the wet into each side's own dry.
  - `adv_phsRenderStereo()`, :476–486: the Colloid's entry, which picks the form by `h.form`.

**Why:** the user found P2's phaser weak. The plan's §1.2 says why: its ± stereo cancelled the
notches, its mix at 127 was the allpass alone (a flat response), and it had 4 stages. The rate
law is yours: 0 reset, 1 hold, audio rate tuned at the top.

**Cost:** §1.1. **Laws:** ADV-PHS, ADV-ROUTE, ADV-MIX0.

```c
/* ======================================================================
 * phs: the phaser.
 * ====================================================================== */

/*
 * State (S109 P3).
 * What:       s[8] the stages' states (the larger chain's; the smaller is its
 *             first stages); y the chain's last output (the feedback); vq the
 *             last pass's output (the half-rate interpolation); ph / inc the
 *             triangle's phase and its step per pass (2^32 a cycle); aLo /
 *             aSpanS the coefficient at the sweep's start and its span x
 *             2^-31 (a = aLo + aSpanS |ph|); bl0 / dbl /
 *             blEnd the tap blend (0 the smaller chain, 1 the larger) at the
 *             block's start, its step per pass, its target; side the last
 *             side chosen (dpt 63 keeps it).
 */
typedef struct {
	AdvHdr   h;
	float    s[8];
	float    y, vq;
	uint32_t ph, inc;
	float    aLo, aSpanS;
	float    bl0, dbl, blEnd;
	uint8_t  side;
	uint8_t  pad[3];
} AdvPhs;
_Static_assert(sizeof(AdvPhs) <= ADVFX_STATE_BYTES, "AdvPhs must fit the unit's tail");

#define ADV_PHS_FB         0.7f      /* fixed (S109 P3): the starting value, set by ear on the device */
#define ADV_PHS_TAIL       64u
#define ADV_PHS_PASSES     (OUTPUT_DMA_SIZE / 2u)
#define ADV_PHS_FS_PASS    (0.5f * REAL_FS)   /* passes a second */
#define ADV_PHS_LFO_LO     0.05f     /* rte 2 */
#define ADV_PHS_LFO_OCT    8.64385619f   /* log2(20 / 0.05): rte 63 is 20 Hz */

static void adv_phsInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
{
	AdvPhs *const s = ADV_STATE(AdvPhs, unit);

	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	s->h.mono = mono;
	s->h.form = mono;
	s->h.tail = ADV_PHS_TAIL;
	s->aLo = advPhsA[64];
	s->side = (uint8_t)(dpt > 63u);
	s->bl0 = s->blEnd = (float)s->side;
}

/*
 * The block's control (S109 P3).
 * What:       the side and depth from dpt (d = dpt - 63: below 0 the smaller
 *             chain, above the larger, 0 keeps the side; the magnitude min(|d|,
 *             63) / 63); the tap blend ramps to the side over one block; the
 *             sweep's ends from advPhsA[] (half rate, linear interpolation)
 *             about index 64: 64 -+ 63 depth; the rate: rte 0 holds the phase
 *             at 0 (the sweep's start), 1 holds it where it is, 2 .. 63 the
 *             LFO 0.05 x 400^((rte - 2) / 61) Hz, 64 .. 127 the played note x
 *             2^((rte - 96) / 12) (adv_noteLog2()), each capped at fs / 4 (the
 *             triangle's step at most half a cycle a pass); the mix; the
 *             tail.
 */
static void adv_phsControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvPhs *const s = ADV_STATE(AdvPhs, unit);
	const int32_t d = (int32_t)(c->dpt & 127u) - 63;
	const float mag = (float)((d < 0) ? ((-d > 63) ? 63 : -d) : ((d > 63) ? 63 : d)) * (1.0f / 63.0f);
	const uint32_t r = c->rate & 127u;
	const float lo = 64.0f - 63.0f * mag, hi = 64.0f + 63.0f * mag;
	const uint32_t li = (uint32_t)lo, hiI = (uint32_t)hi;
	const float aLo = advPhsA[li] + (lo - (float)li) * (advPhsA[(li < 127u) ? li + 1u : 127u] - advPhsA[li]);
	const float aHi = advPhsA[hiI] + (hi - (float)hiI) * (advPhsA[(hiI < 127u) ? hiI + 1u : 127u] - advPhsA[hiI]);
	float hz = 0.0f;

	adv_hdrStep(&s->h, c, ADV_PHS_TAIL, 4u);
	if (d > 0)
		s->side = 1u;
	else if (d < 0)
		s->side = 0u;
	s->bl0 = s->blEnd;
	s->blEnd = (float)s->side;
	s->dbl = (s->blEnd - s->bl0) * (1.0f / (float)ADV_PHS_PASSES);
	s->aLo = aLo;
	s->aSpanS = (aHi - aLo) * (1.0f / 2147483648.0f);
	if (r == 0u)
		s->ph = 0u;
	if (r >= 64u)
		hz = alk_exp2f(adv_noteLog2(c) + ((float)r - 96.0f) * (1.0f / 12.0f));
	else if (r >= 2u)
		hz = ADV_PHS_LFO_LO * alk_exp2f((float)(r - 2u) * (ADV_PHS_LFO_OCT / 61.0f));
	hz = fminf(hz, 0.25f * REAL_FS);
	s->inc = (uint32_t)(hz * (4294967296.0f / ADV_PHS_FS_PASS));
}

/* one allpass stage: t = a v + s; s = v - a t; v = t */
#define ADV_AP(v_, s_, a_)                  \
	do {                                    \
		const float t_ = (a_) * (v_) + (s_); \
		(s_) = (v_) - (a_) * t_;            \
		(v_) = t_;                          \
	} while (0)

/* the pass's coefficient from the triangle: |ph as int32| (0 .. 2^31) */
#define ADV_PHS_COEF(s_, ph_)                                                      \
	({                                                                          \
		const int32_t t_ = (int32_t)(ph_);                                    \
		const uint32_t u_ = (t_ < 0) ? (0u - (uint32_t)t_) : (uint32_t)t_;   \
		(s_)->aLo + (s_)->aSpanS * (float)u_;                                 \
	})

/*
 * The phaser's mix (S109 P3): the wet is the phaser's own output, the input
 * and the chain summed equally, (x + v) / 2, so the crossfade x + (wet - x) m
 * is x + (v - x) m / 2: one SMLAWB on the integer chain output, the shared
 * law's m (adv_xf(x, x + v, m) with the add folded away), and a saturate (the
 * chain with feedback can exceed full scale).
 */
static inline __attribute__((always_inline)) int16_t adv_phsMix(int32_t x, int32_t v, int32_t m)
{
	return adv_ssat16(adv_smlawb(v - x, (uint32_t)m, x));
}

/*
 * The one-channel form (S109 P3): the Alkaline, and the Colloid in a mono
 * route. 4 / 8 stages. Per pass (an output pair): the coefficient; the chain
 * on the pair's mean plus the feedback, tapped after 4 and 8 stages and
 * blended; the outputs x0 with (vq + v) / 2 and x1 with v (the chorus's
 * half-rate interpolation), mixed by adv_phsMix(); right = left.
 */
static __attribute__((noinline)) void adv_phsRenderMono(int16_t *unit, int16_t *left,
                                                         int16_t *right)
{
	AdvPhs *const s = ADV_STATE(AdvPhs, unit);
	float s0 = s->s[0], s1 = s->s[1], s2 = s->s[2], s3 = s->s[3];
	float s4 = s->s[4], s5 = s->s[5], s6 = s->s[6], s7 = s->s[7];
	float y = s->y, vq = s->vq, bl = s->bl0;
	const float dbl = s->dbl;
	int32_t m = s->h.m0;
	const int32_t ms = s->h.ms;
	uint32_t ph = s->ph;
	const uint32_t inc = s->inc;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const float a = ADV_PHS_COEF(s, ph);
		const int32_t x0 = left[0], x1 = left[1];
		float v = (float)(x0 + x1) * 0.5f + ADV_PHS_FB * y;
		float vS;
		int16_t o0, o1;

		ADV_AP(v, s0, a);
		ADV_AP(v, s1, a);
		ADV_AP(v, s2, a);
		ADV_AP(v, s3, a);
		vS = v;
		ADV_AP(v, s4, a);
		ADV_AP(v, s5, a);
		ADV_AP(v, s6, a);
		ADV_AP(v, s7, a);
		v = vS + bl * (v - vS);
		y = v;
		o0 = adv_phsMix(x0, (int32_t)(0.5f * (vq + v)), m);
		o1 = adv_phsMix(x1, (int32_t)v, m);
		vq = v;
		left[0] = o0;
		left[1] = o1;
		right[0] = o0;
		right[1] = o1;
		left += 2;
		right += 2;
		ph += inc;
		m += ms;
		bl += dbl;
	} while (left != end);
	s->s[0] = s0; s->s[1] = s1; s->s[2] = s2; s->s[3] = s3;
	s->s[4] = s4; s->s[5] = s5; s->s[6] = s6; s->s[7] = s7;
	s->y = y;
	s->vq = vq;
	s->ph = ph;
}

/*
 * The Colloid's stereo form (S109 P3): 4 / 6 stages on the mid (the four
 * samples of the pair), the same wet added to each side's own dry with the
 * same sign. In a mono route (form 1) the one-channel form runs instead.
 */
static __attribute__((noinline)) void adv_phsLoopStereo(AdvPhs *s, int16_t *left, int16_t *right)
{
	float s0 = s->s[0], s1 = s->s[1], s2 = s->s[2], s3 = s->s[3], s4 = s->s[4], s5 = s->s[5];
	float y = s->y, vq = s->vq, bl = s->bl0;
	const float dbl = s->dbl;
	int32_t m = s->h.m0;
	const int32_t ms = s->h.ms;
	uint32_t ph = s->ph;
	const uint32_t inc = s->inc;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const float a = ADV_PHS_COEF(s, ph);
		const int32_t l0 = left[0], l1 = left[1], r0 = right[0], r1 = right[1];
		float v = (float)(l0 + l1 + r0 + r1) * 0.25f + ADV_PHS_FB * y;
		float vS;
		int32_t w0, w1;

		ADV_AP(v, s0, a);
		ADV_AP(v, s1, a);
		ADV_AP(v, s2, a);
		ADV_AP(v, s3, a);
		vS = v;
		ADV_AP(v, s4, a);
		ADV_AP(v, s5, a);
		v = vS + bl * (v - vS);
		y = v;
		w0 = (int32_t)(0.5f * (vq + v));
		w1 = (int32_t)v;
		vq = v;
		left[0] = adv_phsMix(l0, w0, m);
		left[1] = adv_phsMix(l1, w1, m);
		right[0] = adv_phsMix(r0, w0, m);
		right[1] = adv_phsMix(r1, w1, m);
		left += 2;
		right += 2;
		ph += inc;
		m += ms;
		bl += dbl;
	} while (left != end);
	s->s[0] = s0; s->s[1] = s1; s->s[2] = s2; s->s[3] = s3; s->s[4] = s4; s->s[5] = s5;
	s->y = y;
	s->vq = vq;
	s->ph = ph;
}

static __attribute__((noinline)) void adv_phsRenderStereo(int16_t *unit, int16_t *left,
                                                           int16_t *right, const uint8_t src)
{
	AdvPhs *const s = ADV_STATE(AdvPhs, unit);

	(void)src;
	if (s->h.form)
		adv_phsRenderMono(unit, left, right);
	else
		adv_phsLoopStereo(s, left, right);
}
```

#### C4.3 — `cmb`, the tuned comb, :488–711

**What:**
- **`tun`** is one semitone a step: the target is `log2 f = adv_noteLog2() + (rte − 63)/12`.
- **The pitch glides:** `lgF` moves toward the target by (1 − 0.964384) of the distance a block,
  a one-pole of 20 ms in log pitch. The first block lands at once.
- **The period** is computed from the glided pitch, as before (the pole's phase delay is taken
  off the read, `advCmbTau[]`).
- **The feedback** (`fb0` / `fbs` / `fbEnd`, Q15, signed) ramps a sample, or a pass on the
  Colloid, from the last block's end.
- **The mix** ramps as every type's does.
- **The Colloid** keeps its half-rate mid form in both routes (D1).

**Why:** the clicks (plan §7). The read position used to glide to a new period within one block
(0.7 ms), resampling the ringing content abruptly. The feedback used to step once a block.

**Laws:**
- ADV-CMB: the periods T, T/2, T/4; the glide; the feedback's landing; the tail.
- ADV-TUNE: within 3 cents from 41.2 Hz to 3.52 kHz, both forms.
- The `glide` break.

```c
/* ======================================================================
 * cmb: the tuned comb.
 * ====================================================================== */

/*
 * Layout and state (S109 P2; S109 P3).
 * What:       one ring of ADV_CMB_RING (2,048) samples at 0: the Alkaline's
 *             at the full rate (lowest pitch fs / 2,040 = 21.6 Hz), the
 *             Colloid's at half rate on the mid (one ring sample per output
 *             pair, the chorus's half-rate form, BBD_COL_HALF_RATE; lowest
 *             pitch 10.8 Hz, the wet band 11 kHz). The state at
 *             ADVFX_STATE_OFS:
 *               w      the ring write count (free-running);
 *               tq     the delay in ring samples, Q16, at the block's start;
 *               sq     its per-ring-sample step (the pitch glides);
 *               lp     the damping state (int16 scale);
 *               dq     the previous tap (half rate: the outputs' linear
 *                      interpolation);
 *               fb0 / fbs / fbEnd  the feedback, Q15 (signed), at the
 *                      block's start, its per-pass step, its end (S109 P3:
 *                      ramped, no zipper);
 *               kd     the damping one-pole's k, Q15, in the low half;
 *               tau    the form's row of advCmbTau[] (AdvFxTables.c): the
 *                      pole's phase delay t0 - c2 w^2 - c4 w^4 ring samples
 *                      at the fundamental w (0.740 at DC on the full rate,
 *                      0.221 on half): the loop's period is the read's delay
 *                      plus it, so the read is shortened by it;
 *               lgF / lgSet  the comb's pitch, log2 Hz, gliding to the target
 *                      (S109 P3: a tuning step or a new note no longer jumps
 *                      the period inside one block); lgSet 0 until the first
 *                      block, which lands at once.
 */
#define ADV_CMB_RING       2048u
#define ADV_CMB_FB_MAX     0.98f
#define ADV_CMB_DAMP_HZ    6000.0f
/* the pitch glide: a one-pole of 20 ms in log2 Hz, per block: e^(-T / 20 ms) */
#define ADV_CMB_GLIDE_KEEP 0.964384f
typedef struct {
	AdvHdr   h;
	uint32_t w;
	uint32_t tq;
	int32_t  sq;
	int32_t  lp;
	int32_t  dq;
	int32_t  fb0, fbs, fbEnd;
	uint32_t kd;
	const float *tau;
	float    lgF;
	uint8_t  lgSet;
	uint8_t  pad[3];
} AdvCmb;
_Static_assert(sizeof(AdvCmb) <= ADVFX_STATE_BYTES, "AdvCmb must fit the unit's tail");
_Static_assert(ADV_CMB_RING + 1u <= ADVFX_STATE_OFS, "the comb ring must end before the state");

static void adv_cmbInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit);

	(void)dpt;
	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	s->h.mono = mono;
	s->h.form = mono;
	s->h.tail = 2u;
	s->tq = 100u << 16;
	s->kd = (uint32_t)(uint16_t)(int16_t)(32767.0f *
	        (1.0f - expf(-6.28318531f * ADV_CMB_DAMP_HZ / (mono ? REAL_FS : 0.5f * REAL_FS))));
	s->tau = advCmbTau[mono ? 0 : 1];
}

/*
 * The block's control (S109 P2; S109 P3).
 * What:       the target pitch log2 f = adv_noteLog2() + (rte - 63) / 12 (one
 *             semitone a step); lgF glides to it (ADV_CMB_GLIDE_KEEP); f =
 *             2^lgF; at the ring's rate (fs, or fs / 2 at half rate) w = 2 pi
 *             f / fs_ring and the period fs_ring / f; the read's delay is that
 *             less the pole's phase delay at w (tau[0] - w^2 (tau[1] + tau[2]
 *             w^2)), clamped to 2 .. ring - 8; its per-ring-sample step from
 *             the last block's end (the per-sample glide inside the block); the
 *             feedback (dpt - 63) / 64 x 0.98 in Q15, ramped per pass; the mix;
 *             the tail = T60 in blocks: T x 6.91 / -ln |fb| (in output
 *             samples) / 32 + 2, capped at 60,000.
 */
static void adv_cmbControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit);
	const uint32_t half = (uint32_t)!s->h.mono;
	const uint32_t sh = half ? 4u : 5u;
	const float fsr = half ? 0.5f * REAL_FS : REAL_FS;
	const float lgT = adv_noteLog2(c) + ((float)(c->rate & 127u) - 63.0f) * (1.0f / 12.0f);
	const float fb = ((float)(c->dpt & 127u) - 63.0f) * (ADV_CMB_FB_MAX / 64.0f);
	const float afb = fminf(fabsf(fb), ADV_CMB_FB_MAX);
	float f, w, w2, tEnd, tailF = 2.0f;
	int32_t fbT, diff;

	if (!s->lgSet) {
		s->lgF = lgT;
		s->lgSet = 1u;
	} else {
		s->lgF = lgT + (s->lgF - lgT) * ADV_CMB_GLIDE_KEEP;
	}
	f = alk_exp2f(s->lgF);
	w = f * (6.28318531f / fsr);
	w2 = w * w;
	tEnd = fminf(fmaxf(fsr / f - (s->tau[0] - w2 * (s->tau[1] + s->tau[2] * w2)), 2.0f),
	             (float)(ADV_CMB_RING - 8u));
	if (afb > 0.001f)
		tailF += (tEnd + s->tau[0]) * (half ? 2.0f : 1.0f) * 6.91f
		       / (-0.69314718f * alk_log2f(afb)) * (1.0f / (float)OUTPUT_DMA_SIZE);
	adv_hdrStep(&s->h, c, (uint16_t)fminf(tailF, 60000.0f), sh);
	s->h.form = s->h.mono;   /* the Colloid keeps its half-rate mid form in both routes */
	{
		/* the step per ring sample: / 16 or / 32 as a shift (no SDIV); the
		 * remainder stays in tq and the next block's step takes it */
		const int32_t endq = (int32_t)(tEnd * 65536.0f);

		s->sq = (endq - (int32_t)s->tq) >> sh;
	}
	fbT = (int32_t)(fminf(fmaxf(fb, -ADV_CMB_FB_MAX), ADV_CMB_FB_MAX) * 32767.0f);
	diff = fbT - s->fbEnd;
	s->fb0 = s->fbEnd;
	s->fbs = adv_stepOf(diff, sh);
	if (((diff < 0) ? -diff : diff) < (int32_t)(1u << sh)) {
		s->fb0 = fbT;
		s->fbs = 0;
	}
	s->fbEnd = s->fb0 + (s->fbs << sh);
}

/* the ring read at Q16 position p (linear between two samples, Katran's form) */
#define ADV_RING_READ(ring_, mask_, p_)                                              \
	({                                                                          \
		const uint32_t i_ = ((p_) >> 16) & (mask_);                           \
		const int32_t a_ = (ring_)[i_];                                       \
		a_ + ((((ring_)[(i_ + 1u) & (mask_)] - a_) *                           \
		       (int32_t)(((p_) >> 1) & 0x7FFFu)) >> 15);                      \
	})

/*
 * The Alkaline's comb (S109 P2; S109 P3), full rate.
 * Per sample: D = the ring read at w - T; lp += k (D - lp); ring[w] = sat(x +
 * fb lp); out = x + (D - x) m. The read is before the write and T >= 2, so
 * both samples read are already written. right = left.
 */
static __attribute__((noinline)) void adv_cmbRenderMono(int16_t *unit, int16_t *left,
                                                         int16_t *right)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit);
	int16_t *const ring = unit;
	const uint32_t kd = s->kd;
	const int32_t ms = s->h.ms, fbs = s->fbs;
	int32_t m = s->h.m0, fbq = s->fb0;
	const uint32_t stepq = 65536u - (uint32_t)s->sq;
	uint32_t w = s->w;
	uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq;
	int32_t lp = s->lp;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const int32_t x = *left;
		const int32_t d = ADV_RING_READ(ring, ADV_CMB_RING - 1u, posq);
		int16_t o;

		lp = adv_smlawb((d - lp) << 1, kd, lp);
		ring[w & (ADV_CMB_RING - 1u)] = adv_ssat16(x + adv_smulwb(lp << 1, (uint32_t)fbq));
		o = adv_xf(x, d << 1, m);
		*left++ = o;
		*right++ = o;
		w++;
		posq += stepq;
		m += ms;
		fbq += fbs;
	} while (left != end);
	s->w = w;
	s->tq += (uint32_t)(s->sq * (int32_t)OUTPUT_DMA_SIZE);
	s->lp = lp;
}

/*
 * The Colloid's comb (S109 P2; S109 P3), half rate on the mid, in both
 * routes. Per output pair: m = the mean of the pair's four samples (L and R)
 * into the ring with the feedback; the tap D at the pair's ring sample; each
 * side's x0 mixed with (Dprev + D) / 2, x1 with D. The dry of each side is its
 * own; the wet is the mid's.
 */
static __attribute__((noinline)) void adv_cmbRenderStereo(int16_t *unit, int16_t *left,
                                                           int16_t *right, const uint8_t src)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit);
	int16_t *const ring = unit;
	const uint32_t kd = s->kd;
	const int32_t ms = s->h.ms, fbs = s->fbs;
	int32_t m = s->h.m0, fbq = s->fb0;
	const uint32_t stepq = 65536u - (uint32_t)s->sq;
	uint32_t w = s->w;
	uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq;
	int32_t lp = s->lp, dq = s->dq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	(void)src;
	do {
		const int32_t l0 = left[0], l1 = left[1], r0 = right[0], r1 = right[1];
		const int32_t d = ADV_RING_READ(ring, ADV_CMB_RING - 1u, posq);
		const int32_t di = dq + d;

		lp = adv_smlawb((d - lp) << 1, kd, lp);
		ring[w & (ADV_CMB_RING - 1u)] =
			adv_ssat16(((l0 + l1 + r0 + r1) >> 2) + adv_smulwb(lp << 1, (uint32_t)fbq));
		left[0] = adv_xf(l0, di, m);
		left[1] = adv_xf(l1, d << 1, m);
		right[0] = adv_xf(r0, di, m);
		right[1] = adv_xf(r1, d << 1, m);
		dq = d;
		left += 2;
		right += 2;
		w++;
		posq += stepq;
		m += ms;
		fbq += fbs;
	} while (left != end);
	s->w = w;
	s->tq += (uint32_t)(s->sq * (int32_t)(OUTPUT_DMA_SIZE / 2u));
	s->lp = lp;
	s->dq = dq;
}
```

#### C4.4 — `oct`, the doubler, :713–915

**What:**
- **The target interval** is `((dpt − 63) + (rte − 63)/100)/12` octaves: one semitone and one
  cent a step, −63 … +64 each.
- **The interval glides:**
  - the Alkaline exponentially at its slide's keep, 0.967561 a block (22 ms);
  - the Colloid at its `slw` law: 0 at once; 1 … 127 a constant `ADV_OCT_COL_STEP_MAX ×
    2^(−13.2877 (slw − 1)/126)` octaves a block;
  - the first block lands at once.
- **The head's rate** comes from the glided interval.
- **The mix** is dry / wet and ramps a pass. It was a level over a unity dry.
- **The forms:**
  - the Colloid's mono routes run the one-channel loop (`adv_octRenderStereo()`, :899–915, picks
    it);
  - its stereo loop (`adv_octLoopStereo()`, :852–897) forms the shift first and writes the ring
    last (§1.1).

**Why:** your rows (plan §4) and the glide (§4.1). The constants are the hosts' own:
`ALK_SLIDE_KEEP`, `COL_SLEW_STEP_MAX` and `COL_SLEW_OCT`.

**Laws:**
- ADV-OCT: the head rate for `int` −24 … +64 and `dtn` −63 … +64; the shifted band ≥ 15 dB over
  the input's; no splice click; every form.
- ADV-SLEW and ADV-ROUTE.
- The `oct`, `dir` and `slew` breaks.

```c
/* ======================================================================
 * oct: the octave / harmonics doubler.
 * ====================================================================== */

/*
 * Layout and state (S109 P2; S109 P3).
 * What:       one ring of ADV_OCT_RING (1,024) samples at 0, at half rate
 *             (one ring sample per output pair: the pair's mean, the mono
 *             input's on the Alkaline, the four samples' on the Colloid; the
 *             chorus's half-rate trade, the shifted band 11 kHz). w the write
 *             count; ph the window phase (2^32 a window); dph its step per ring
 *             sample, (1 - r) / W x 2^32 (signed); sq the last shifted value
 *             (the outputs' interpolation); lg / lgSet the interval in octaves
 *             as it glides (S109 P3), lgSet 0 until the first block, which
 *             lands at once.
 *             Head 1 reads at D0 + W ph, head 2 at D0 + W (ph + 1/2), each
 *             interpolated; the triangular windows g1 = 1 - |2 ph - 1| and
 *             g2 = 1 - g1 sum to 1, and each is 0 where its head jumps.
 */
#define ADV_OCT_RING       1024u
#define ADV_OCT_W          480u       /* the window, ring samples: 21.8 ms */
#define ADV_OCT_D0         16u        /* the shortest delay, ring samples */
#define ADV_OCT_TAIL       64u
/* the Alkaline's slide glide a block (AlkalineVoice.c ALK_SLIDE_KEEP,
 * e^(-0.7255 ms / 22 ms)): the interval glides as a slid note does */
#define ADV_OCT_ALK_KEEP   0.967561f
/* the Colloid's slw law (ColloidVoice.c COL_SLEW_STEP_MAX, COL_SLEW_OCT):
 * slw 1 is 1 octave a ms, 127 is 1 octave in 10 s, log between */
#define ADV_OCT_COL_STEP_MAX (((float)OUTPUT_DMA_SIZE / REAL_FS) / 0.001f)
#define ADV_OCT_COL_OCT      13.2877124f
typedef struct {
	AdvHdr   h;
	uint32_t w;
	uint32_t ph;
	int32_t  dph;
	int32_t  sq;
	float    lg;
	uint8_t  lgSet;
	uint8_t  pad[3];
} AdvOct;
_Static_assert(sizeof(AdvOct) <= ADVFX_STATE_BYTES, "AdvOct must fit the unit's tail");
_Static_assert(ADV_OCT_D0 + ADV_OCT_W + 2u <= ADV_OCT_RING, "the heads must stay inside the ring");

static void adv_octInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);

	(void)dpt;
	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	s->h.mono = mono;
	s->h.form = mono;
	s->h.tail = ADV_OCT_TAIL;
}

/*
 * The block's control (S109 P3).
 * What:       the target interval lgT = ((dpt - 63) + (rte - 63) / 100) / 12
 *             octaves (one semitone and one cent a step); lg glides to it:
 *             the Alkaline exponentially at its slide's rate
 *             (ADV_OCT_ALK_KEEP a block), the Colloid at its slw row's
 *             constant rate (slw 0 at once; 1 .. 127: ADV_OCT_COL_STEP_MAX x
 *             2^(-ADV_OCT_COL_OCT (slw - 1) / 126) octaves a block); r = 2^lg;
 *             dph = (1 - r) / W x 2^32; the mix; tail 64 blocks.
 */
static void adv_octControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);
	const float lgT = (((float)(c->dpt & 127u) - 63.0f)
	                 + 0.01f * ((float)(c->rate & 127u) - 63.0f)) * (1.0f / 12.0f);

	adv_hdrStep(&s->h, c, ADV_OCT_TAIL, 4u);
	if (!s->lgSet) {
		s->lg = lgT;
		s->lgSet = 1u;
	} else if (s->h.mono) {
		s->lg = lgT + (s->lg - lgT) * ADV_OCT_ALK_KEEP;
	} else if (c->slew == 0u) {
		s->lg = lgT;
	} else {
		const float step = ADV_OCT_COL_STEP_MAX
		                 * alk_exp2f(-ADV_OCT_COL_OCT * (float)((c->slew & 127u) - 1u) * (1.0f / 126.0f));
		const float dl = lgT - s->lg;

		s->lg = (fabsf(dl) <= step) ? lgT : s->lg + ((dl > 0.0f) ? step : -step);
	}
	s->dph = (int32_t)((1.0f - alk_exp2f(s->lg)) * (4294967296.0f / (float)ADV_OCT_W));
}

/* the shifted signal for ring sample w: two heads, crossfaded: h1 g1 + h2
 * (1 - g1) = h1 + (h2 - h1) |2 ph - 1|, |2 ph - 1| in Q15 */
#define ADV_OCT_SHIFT(ring_, w_, ph_)                                               \
	({                                                                          \
		const uint32_t wq_ = ADV_OCT_W << 16;                                 \
		const uint32_t p1_ = ((w_) << 16) - (ADV_OCT_D0 << 16) -              \
		    (uint32_t)(((uint64_t)(ph_) * wq_) >> 32);                         \
		const uint32_t p2_ = ((w_) << 16) - (ADV_OCT_D0 << 16) -              \
		    (uint32_t)(((uint64_t)((ph_) + 0x80000000u) * wq_) >> 32);         \
		const int32_t h1_ = ADV_RING_READ(ring_, ADV_OCT_RING - 1u, p1_);     \
		const int32_t h2_ = ADV_RING_READ(ring_, ADV_OCT_RING - 1u, p2_);     \
		const int32_t v_ = (int32_t)((ph_) >> 16) - 32768;                    \
		h1_ + (((h2_ - h1_) * ((v_ < 0) ? -v_ : v_)) >> 15);                  \
	})

static __attribute__((noinline)) void adv_octRenderMono(int16_t *unit, int16_t *left,
                                                         int16_t *right)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);
	int16_t *const ring = unit;
	const int32_t dph = s->dph, ms = s->h.ms;
	int32_t m = s->h.m0;
	uint32_t w = s->w, ph = s->ph;
	int32_t sq = s->sq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const int32_t x0 = left[0], x1 = left[1];
		int32_t sh;
		int16_t o0, o1;

		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)((x0 + x1) >> 1);
		sh = ADV_OCT_SHIFT(ring, w, ph);
		o0 = adv_xf(x0, sq + sh, m);
		o1 = adv_xf(x1, sh << 1, m);
		left[0] = o0;
		left[1] = o1;
		right[0] = o0;
		right[1] = o1;
		sq = sh;
		left += 2;
		right += 2;
		w++;
		ph += (uint32_t)dph;
		m += ms;
	} while (left != end);
	s->w = w;
	s->ph = ph;
	s->sq = sq;
}

/*
 * The Colloid's stereo form (S109 P3): the mid shifted and mixed into each
 * side's own dry. The shift is formed
 * first and the ring written last: the heads read at least ADV_OCT_D0 ring
 * samples behind w, never the sample this pass writes, so each input is
 * loaded, mixed and stored in turn with only their sum kept (the four inputs
 * live across the heads spilled 15 instructions a pass).
 */
static __attribute__((noinline)) void adv_octLoopStereo(AdvOct *s, int16_t *ring, int16_t *left,
                                                         int16_t *right)
{
	const int32_t dph = s->dph, ms = s->h.ms;
	int32_t m = s->h.m0;
	uint32_t w = s->w, ph = s->ph;
	int32_t sq = s->sq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const int32_t sh = ADV_OCT_SHIFT(ring, w, ph);
		const int32_t si = sq + sh;
		int32_t x, sum;

		x = left[0];
		sum = x;
		left[0] = adv_xf(x, si, m);
		x = left[1];
		sum += x;
		left[1] = adv_xf(x, sh << 1, m);
		x = right[0];
		sum += x;
		right[0] = adv_xf(x, si, m);
		x = right[1];
		sum += x;
		right[1] = adv_xf(x, sh << 1, m);
		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)(sum >> 2);
		sq = sh;
		left += 2;
		right += 2;
		w++;
		ph += (uint32_t)dph;
		m += ms;
	} while (left != end);
	s->w = w;
	s->ph = ph;
	s->sq = sq;
}

/*
 * The Colloid's render (S109 P3): the one-channel form in a mono route (form
 * 1: L and R are the same signal, so the pair's mean is the four samples'
 * mean and the ring holds the same values in either form; a route change
 * needs no re-seed), the stereo form otherwise.
 */
static __attribute__((noinline)) void adv_octRenderStereo(int16_t *unit, int16_t *left,
                                                           int16_t *right, const uint8_t src)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);

	(void)src;
	if (s->h.form)
		adv_octRenderMono(unit, left, right);
	else
		adv_octLoopStereo(s, unit, left, right);
}
```

#### C4.5 — the folds: the Drum's eight types, :917–1254

**What:** one table row per `VOICE_FOLD_*` kind, in the Drum's order (asserted), with the Drum's
constants and laws (`voiceFold.c`, output gain 1).
- **`vol`:** the depth, `1 + span·(vol/127)²`, with span 7 (TrI 15).
- **`frq`:** each kind's second control: the bias (Tri, Sin, TrI), the decay (TrD, SnD), the
  accent (Asn), the T3 blend (Chb), the stage-2 ratio (Fd2).
- **`mix`:** the mix.
- **The input gain per engine** (`ADV_FOLD_IN_ALK` 5, `ADV_FOLD_IN_COL` 1; §1.5) plays the role
  of the Drum's `inGain`. Depth × gain is capped at 128.
- **TrD / SnD:** the envelope restarts at a note (`c->trig`), and falls by
  `voiceFold_decayStep[frq]` a block. A row chosen under a held note starts at e = 1.
- **The ramps, every sample:** the depth word; the bias word and Sin's DC term (step 3); the
  mix.
- **The forms:**
  - the one-channel loops: tri, sin, asn, chb, fd2;
  - the stereo loops: tri, chb;
  - the Colloid's per-row entries pick the form;
  - in the stereo route, `adv_foldNow()` plays Sin → Tri, SnD → TrD, Asn → Tri, Fd2 → TrI. The
    cell shows the chosen name only (P3-D7).

**Why:** your request (plan §6), and the level fix of §6.4: P2's fold barely folded, because the
Alkaline's signal sits far below full scale. The bias ramp is the plan's §7 fix for the `frq`
click (C4.5 was built without it at step 2, and it was added at step 3 on review).

**Cost:** §1.1. The stereo Sin / Asn / Fd2 loops measured 51 / 51 / 47 in planning
(`loops.txt`): over 46.75 before any other cost, hence the fallbacks.

**Laws:**
- ADV-FOLD:
  - the depth word, against the law;
  - the decay envelope;
  - each kind at mix 127 against a double reference of the Drum's law, within 2.5 LSB, every
    form, both sides;
  - silence to 0;
  - the `frq` jump;
  - the fallbacks bit-exact in stereo and not taken in the mono route.
- The `fold` and `bias` breaks.

```c
/* ======================================================================
 * The folds: the Drum's eight WFd types (voiceFold.c), as effect types.
 * ====================================================================== */

/*
 * The Drum's constants (voiceFold.c, S089 P2), the same values: the Q22 one,
 * the Q23 depth one, the depth x input-gain cap, the depth spans (x1 .. x8,
 * TrI x1 .. x16), the bias, accent and ratio ranges, the sine polynomial.
 */
#define ADV_VF_Q22          4194304
#define ADV_VF_D_ONE        8388608.0f
#define ADV_VF_DI_MAX       128.0f
#define ADV_VF_SPAN         7.0f
#define ADV_VF_SPAN_INT     15.0f
#define ADV_VF_BIAS_MAX     0.3f
#define ADV_VF_ASYM_MAX     0.5f
#define ADV_VF_RATIO_MAX    4.0f
#define ADV_VF_SIN_A1       1.5703368f
#define ADV_VF_SIN_A3       (-0.6421070f)
#define ADV_VF_SIN_A5       0.0717703f

/*
 * The input gain per engine (S109 P3; the Drum's inGain role, plan §6.4).
 * What:       the effect's input is scaled by this before the depth, so the
 *             fold starts early on vol: the Alkaline peaks near -17 dBFS at
 *             its init settings (measured, S109 P3 plan §9), 0.144 of full
 *             scale, so x5 brings it near 0.72 and folding starts by vol 32
 *             (depth 1.44); the Colloid already peaks at 0.53 .. 0.88 of full
 *             scale at its init settings, both routes (measured on the host
 *             model, tools/dsp_test/baselines/s109/p3/col_level.txt), so x1:
 *             folding starts by vol 24. depth x gain stays under
 *             ADV_VF_DI_MAX (the Q23 word's range).
 */
#define ADV_FOLD_IN_ALK     5.0f
#define ADV_FOLD_IN_COL     1.0f

/*
 * State (S109 P3).
 * What:       kind (the row's VOICE_FOLD_*, set by its init); now (the kind
 *             this block runs: kind, or its stereo fallback); e (the decay
 *             envelope of TrD / SnD, 1 at a note, falling by
 *             voiceFold_decayStep[frq] a block); dEnd (the last block's end
 *             depth x input gain, 0 = none yet); the block's constants: d0 /
 *             dStep (the Q23 depth word and its per-sample step), b0 / bStep
 *             / bEnd (the bias + 1, Q22: the block's start, its per-sample
 *             step, its end, which the next block starts from), g (the
 *             integer kernels' output scale), r6 (Fd2's stage-2 ratio, Q6),
 *             k1 / k3 / k5 / kA (the sine kernels' polynomial and accent),
 *             kC0 / kCs / kCEnd (Sin's DC term, ramped as b is), dk0 / dks
 *             (Chb's input scale and step), c1 / c3 (Chb's polynomial).
 * Why:        S109 P3: the bias and its DC term ramp per sample (a frq change
 *             stepped the output's DC once a block: up to 15,000 LSB on a
 *             jump across the row); the output scales g / k1 .. k5 (the
 *             1 / (1 + |bias|) normalisation) still change once a block: a
 *             gain step of at most 2.3 dB (Tri) / 3.2 dB (Sin) on a jump
 *             across the row, none at a DC level.
 */
typedef struct {
	AdvHdr   h;
	uint8_t  kind;
	uint8_t  now;
	uint8_t  pad[2];
	float    e;
	float    dEnd;
	int32_t  d0, dStep, b0, bStep, bEnd, g, r6;
	float    k1, k3, k5, kA;
	float    kC0, kCs, kCEnd;
	float    dk0, dks, c1, c3;
} AdvFold;
_Static_assert(sizeof(AdvFold) <= ADVFX_STATE_BYTES, "AdvFold must fit the unit's tail");

static void adv_foldInitKind(int16_t *unit, const uint8_t mono, const uint8_t kind)
{
	AdvFold *const s = ADV_STATE(AdvFold, unit);

	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	s->h.mono = mono;
	s->h.form = mono;
	s->h.tail = 1u;
	s->kind = kind;
	s->now = kind;
	s->e = 1.0f;    /* TrD / SnD chosen under a held note start at full depth */
	s->g = 32767 * 1024;
	s->bEnd = ADV_VF_Q22;
}

#define ADV_FOLD_INIT(name_, kind_)                                                 \
	static void name_(int16_t *unit, const uint8_t mono, const uint8_t dpt)       \
	{                                                                           \
		(void)dpt;                                                             \
		adv_foldInitKind(unit, mono, (kind_));                                 \
	}
ADV_FOLD_INIT(adv_foldInitTri, VOICE_FOLD_TRI)
ADV_FOLD_INIT(adv_foldInitTrd, VOICE_FOLD_TRD)
ADV_FOLD_INIT(adv_foldInitSin, VOICE_FOLD_SIN)
ADV_FOLD_INIT(adv_foldInitSnd, VOICE_FOLD_SND)
ADV_FOLD_INIT(adv_foldInitAsn, VOICE_FOLD_ASN)
ADV_FOLD_INIT(adv_foldInitChb, VOICE_FOLD_CHB)
ADV_FOLD_INIT(adv_foldInitTrI, VOICE_FOLD_TRI_INT)
ADV_FOLD_INIT(adv_foldInitFd2, VOICE_FOLD_FD2)

/*
 * The kind a block runs (S109 P3, plan §6.2): the row's own in the
 * one-channel form; in the Colloid's stereo form the four whose stereo loops
 * exceed the budget play the matching triangle type with the same rows:
 * Sin -> Tri, SnD -> TrD, Asn -> Tri, Fd2 -> TrI.
 */
static uint8_t adv_foldNow(const uint8_t kind, const uint8_t form)
{
	if (form)
		return kind;
	switch (kind) {
	case VOICE_FOLD_SIN: return VOICE_FOLD_TRI;
	case VOICE_FOLD_SND: return VOICE_FOLD_TRD;
	case VOICE_FOLD_ASN: return VOICE_FOLD_TRI;
	case VOICE_FOLD_FD2: return VOICE_FOLD_TRI_INT;
	default:             return kind;
	}
}

/*
 * The block's control (S109 P3; voiceFold_process() steps 1-6, the same laws,
 * output gain 1).
 * What:       now (the kind, or its stereo fallback); v = frq (rte); the
 *             depth 1 + span (dpt / 127)^2 (span 15 for TrI, else 7); TrD /
 *             SnD: e = 1 at a note (c->trig), less voiceFold_decayStep[v] a
 *             block, the depth above 1 x e^2; x the engine's input gain, capped
 *             at ADV_VF_DI_MAX; ramped per sample from the last block's end
 *             (dEnd 0: none yet, no ramp); then the kind's constants as the
 *             Drum's: Tri / TrD / TrI the bias 0.3 (v - 64) / 63 (TrD none),
 *             g = 32,767 x 2^10 / (1 + |bias|); Sin / SnD / Asn the polynomial
 *             scaled by 32,767 / (1 + |c| + accent), the bias's DC term c (Sin)
 *             or the accent 0.5 v / 127 (Asn); Chb the blend v / 127 and the
 *             input scale depth / 8 capped at 1; Fd2 the ratio 1 + 3 v / 127,
 *             Q6. The bias word (Q22; 2^22 for the kinds without a bias) and
 *             Sin's DC term ramp from the last block's end (the first block
 *             lands at once; a change under one step a sample lands at the
 *             block's start). The mix; tail 1 block (no memory).
 */
static void adv_foldControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvFold *const s = ADV_STATE(AdvFold, unit);
	const uint8_t now = adv_foldNow(s->kind, c->form);
	const uint32_t vi = c->rate & 127u;
	const float v = (float)vi;
	const float vol = (float)(c->dpt & 127u) * (1.0f / 127.0f);
	const float ig = s->h.mono ? ADV_FOLD_IN_ALK : ADV_FOLD_IN_COL;
	float depth1 = 1.0f + ((now == VOICE_FOLD_TRI_INT) ? ADV_VF_SPAN_INT : ADV_VF_SPAN) * vol * vol;
	const uint32_t had = (uint32_t)(s->dEnd > 0.0f);    /* a block ran: ramp from its end */
	int32_t bT = ADV_VF_Q22;
	float kCT = 0.0f, a0, a1;

	adv_hdrStep(&s->h, c, 1u, 5u);
	s->now = now;
	if (now == VOICE_FOLD_TRD || now == VOICE_FOLD_SND) {
		float e = c->trig ? 1.0f : s->e;

		e -= voiceFold_decayStep[vi];
		s->e = (e < 0.0f) ? 0.0f : e;
		depth1 = 1.0f + (depth1 - 1.0f) * s->e * s->e;
	} else if (c->trig) {
		s->e = 1.0f;
	}
	a1 = fminf(depth1 * ig, ADV_VF_DI_MAX);
	a0 = (s->dEnd > 0.0f) ? s->dEnd : a1;
	s->dEnd = a1;
	s->d0 = (int32_t)(a0 * ADV_VF_D_ONE);
	s->dStep = ((int32_t)(a1 * ADV_VF_D_ONE) - s->d0) / (int32_t)OUTPUT_DMA_SIZE;
	switch (now) {
	case VOICE_FOLD_TRI:
	case VOICE_FOLD_TRD:
	case VOICE_FOLD_TRI_INT: {
		const float bias = (now == VOICE_FOLD_TRD) ? 0.0f
		    : fminf(fmaxf(ADV_VF_BIAS_MAX * (v - 64.0f) * (1.0f / 63.0f), -ADV_VF_BIAS_MAX),
		            ADV_VF_BIAS_MAX);

		bT = (int32_t)((1.0f + bias) * (float)ADV_VF_Q22);
		s->g = (int32_t)(32767.0f * 1024.0f / (1.0f + fabsf(bias)));
		break; }
	case VOICE_FOLD_SIN:
	case VOICE_FOLD_SND:
	case VOICE_FOLD_ASN: {
		const float bias = (now == VOICE_FOLD_SIN)
		    ? fminf(fmaxf(ADV_VF_BIAS_MAX * (v - 64.0f) * (1.0f / 63.0f), -ADV_VF_BIAS_MAX),
		            ADV_VF_BIAS_MAX) : 0.0f;
		const float acc = (now == VOICE_FOLD_ASN) ? ADV_VF_ASYM_MAX * v * (1.0f / 127.0f) : 0.0f;
		const float cdc = bias * (ADV_VF_SIN_A1 + bias * bias * (ADV_VF_SIN_A3 + ADV_VF_SIN_A5 * bias * bias));
		const float sc = 32767.0f / (1.0f + fabsf(cdc) + acc);

		bT = (int32_t)((1.0f + bias) * (float)ADV_VF_Q22);
		s->k1 = ADV_VF_SIN_A1 * sc * 2.38418579e-7f;     /* x 2^-22  */
		s->k3 = ADV_VF_SIN_A3 * sc * 1.35525272e-20f;    /* x 2^-66  */
		s->k5 = ADV_VF_SIN_A5 * sc * 7.70371978e-34f;    /* x 2^-110 */
		kCT = cdc * sc;
		s->kA = acc * sc * 5.68434189e-14f;              /* x 2^-44  */
		break; }
	case VOICE_FOLD_CHB: {
		const float mb = v * (1.0f / 127.0f);
		const float k0 = fminf(a0 * 0.125f, 1.0f), k1 = fminf(a1 * 0.125f, 1.0f);
		const float sc = 32767.0f / ((1.0f + 2.0f * mb) * fmaxf(k0, k1));

		s->dk0 = k0 * (1.0f / 32768.0f);
		s->dks = (k1 - k0) * (1.0f / 32768.0f) * (1.0f / (float)OUTPUT_DMA_SIZE);
		s->c1 = (1.0f + 2.0f * mb) * sc;
		s->c3 = 4.0f * mb * sc;
		break; }
	case VOICE_FOLD_FD2:
	default:
		s->r6 = (int32_t)((1.0f + (ADV_VF_RATIO_MAX - 1.0f) * v * (1.0f / 127.0f)) * 64.0f + 0.5f);
		s->g = 32767 * 1024;
		break;
	}
	{
		const int32_t diff = bT - s->bEnd;

		if (!had || ((diff < 0) ? -diff : diff) < (int32_t)OUTPUT_DMA_SIZE) {
			s->b0 = bT;
			s->bStep = 0;
			s->kC0 = kCT;
			s->kCs = 0.0f;
		} else {
			s->b0 = s->bEnd;
			s->bStep = adv_stepOf(diff, 5u);
			s->kC0 = s->kCEnd;
			s->kCs = (kCT - s->kCEnd) * (1.0f / (float)OUTPUT_DMA_SIZE);
		}
		s->bEnd = s->b0 + s->bStep * (int32_t)OUTPUT_DMA_SIZE;
		s->kCEnd = kCT;
	}
}

/* |sbfx24(w)|: the periodic triangle fold's argument (voiceFold.c vf_foldAbs()) */
static inline __attribute__((always_inline)) int32_t adv_foldAbs(const int32_t w)
{
	const int32_t f = (int32_t)((uint32_t)w << 8) >> 8;

	return (f < 0) ? -f : f;
}

/* (a x g) >> 32 (SMMUL; voiceFold.c vf_smmul()) */
static inline __attribute__((always_inline)) int32_t adv_smmul(const int32_t a, const int32_t g)
{
	return (int32_t)(((int64_t)a * g) >> 32);
}

/* the kernels: one sample of each kind (voiceFold.c's loops, the same math) */
#define ADV_K_TRI(x_)  adv_smmul(adv_foldAbs(adv_smlawb(d, (uint32_t)(x_), b)) - b, g)
#define ADV_K_SIN(x_)  ({ const float t_ = (float)(adv_foldAbs(adv_smlawb(d, (uint32_t)(x_), b)) - ADV_VF_Q22); \
                          const float t2_ = t_ * t_;                                                           \
                          (int32_t)(t_ * (k1 + t2_ * (k3 + k5 * t2_)) - kC); })
#define ADV_K_ASN(x_)  ({ const float t_ = (float)(adv_foldAbs(adv_smlawb(d, (uint32_t)(x_), ADV_VF_Q22)) - ADV_VF_Q22); \
                          const float t2_ = t_ * t_;                                                           \
                          (int32_t)(t_ * (k1 + t2_ * (k3 + k5 * t2_)) + kA * t2_); })
#define ADV_K_CHB(x_)  ({ const float u_ = (float)(x_) * dk; (int32_t)(u_ * (c1 - c3 * (u_ * u_))); })
#define ADV_K_FD2(x_)  ({ const int32_t y1_ = adv_foldAbs(adv_smlawb(d, (uint32_t)(x_), ADV_VF_Q22)) - ADV_VF_Q22; \
                          adv_smmul(adv_foldAbs(((y1_ * r6) >> 6) + ADV_VF_Q22) - ADV_VF_Q22, g); })

/* the block's constants into registers, and the one-channel / stereo loops
 * (S109 P3): the depth (or Chb's scale) and the mix ramp per sample */
#define ADV_FOLD_LOCALS(s_)                                                           \
	int32_t d = (s_)->d0; const int32_t dStep = (s_)->dStep;                      \
	int32_t b = (s_)->b0; const int32_t bStep = (s_)->bStep;                      \
	const int32_t g = (s_)->g, r6 = (s_)->r6;                                     \
	const float k1 = (s_)->k1, k3 = (s_)->k3, k5 = (s_)->k5, kA = (s_)->kA;       \
	float kC = (s_)->kC0; const float kCs = (s_)->kCs;                             \
	float dk = (s_)->dk0; const float dks = (s_)->dks;                             \
	const float c1 = (s_)->c1, c3 = (s_)->c3;                                     \
	int32_t m = (s_)->h.m0; const int32_t ms = (s_)->h.ms;                        \
	(void)g; (void)r6; (void)k1; (void)k3; (void)k5; (void)kA;                    \
	(void)dk; (void)dks; (void)c1; (void)c3; (void)dStep

#define ADV_FOLD_MONO(name_, KERNEL_)                                                 \
	static __attribute__((noinline)) void name_(int16_t *unit, int16_t *left, int16_t *right) \
	{                                                                               \
		AdvFold *const s = ADV_STATE(AdvFold, unit);                               \
		int16_t *const end = left + OUTPUT_DMA_SIZE;                               \
		ADV_FOLD_LOCALS(s);                                                         \
		do {                                                                        \
			const int32_t x = *left;                                               \
			const int16_t o = adv_xf(x, KERNEL_(x) << 1, m);                       \
			*left++ = o;                                                            \
			*right++ = o;                                                           \
			d += dStep;                                                             \
			b += bStep;                                                             \
			kC += kCs;                                                              \
			dk += dks;                                                              \
			m += ms;                                                                \
		} while (left != end);                                                      \
		(void)d; (void)b; (void)kC;   /* the kernels that do not read them */     \
	}

#define ADV_FOLD_STEREO(name_, KERNEL_)                                               \
	static __attribute__((noinline)) void name_(int16_t *unit, int16_t *left, int16_t *right) \
	{                                                                               \
		AdvFold *const s = ADV_STATE(AdvFold, unit);                               \
		int16_t *const end = left + OUTPUT_DMA_SIZE;                               \
		ADV_FOLD_LOCALS(s);                                                         \
		do {                                                                        \
			const int32_t xl = *left, xr = *right;                                 \
			*left++ = adv_xf(xl, KERNEL_(xl) << 1, m);                             \
			*right++ = adv_xf(xr, KERNEL_(xr) << 1, m);                            \
			d += dStep;                                                             \
			b += bStep;                                                             \
			kC += kCs;                                                              \
			dk += dks;                                                              \
			m += ms;                                                                \
		} while (left != end);                                                      \
		(void)d; (void)b; (void)kC;   /* the kernels that do not read them */     \
	}

ADV_FOLD_MONO(adv_foldTriMono, ADV_K_TRI)
ADV_FOLD_MONO(adv_foldSinMono, ADV_K_SIN)
ADV_FOLD_MONO(adv_foldAsnMono, ADV_K_ASN)
ADV_FOLD_MONO(adv_foldChbMono, ADV_K_CHB)
ADV_FOLD_MONO(adv_foldFd2Mono, ADV_K_FD2)
ADV_FOLD_STEREO(adv_foldTriStereo, ADV_K_TRI)
ADV_FOLD_STEREO(adv_foldChbStereo, ADV_K_CHB)

/*
 * The Colloid's render per row (S109 P3): the one-channel loop of the row's
 * own kind in a mono route (form 1); the stereo loop of the kind the control
 * chose otherwise (adv_foldNow(): the triangle for every row but Chb).
 */
#define ADV_FOLD_COL(name_, MONO_, STEREO_)                                           \
	static __attribute__((noinline)) void name_(int16_t *unit, int16_t *left,     \
	                                            int16_t *right, const uint8_t src) \
	{                                                                           \
		(void)src;                                                             \
		if (ADV_STATE(AdvFold, unit)->h.form)                                  \
			MONO_(unit, left, right);                                          \
		else                                                                   \
			STEREO_(unit, left, right);                                        \
	}
ADV_FOLD_COL(adv_foldTriCol, adv_foldTriMono, adv_foldTriStereo)
ADV_FOLD_COL(adv_foldSinCol, adv_foldSinMono, adv_foldTriStereo)
ADV_FOLD_COL(adv_foldAsnCol, adv_foldAsnMono, adv_foldTriStereo)
ADV_FOLD_COL(adv_foldChbCol, adv_foldChbMono, adv_foldChbStereo)
ADV_FOLD_COL(adv_foldFd2Col, adv_foldFd2Mono, adv_foldTriStereo)
```

#### C4.6 — the value texts and the table, :1256–1354

**What:**
- **`phs`:** `dpt` signed (v − 63); `rte` reads `rst`, `hld`, the LFO step, or the signed
  semitone offset (v − 96).
- **`cmb` and `oct`:** `dpt` and `rte` signed (v − 63).
- **Every `mix`, and the folds' `vol` / `frq`:** their numbers, as the Drum shows them.
- **The rows' names:**

  | Type | Rows (short, then long) |
  |---|---|
  | `phs` | `dpt rte mix` (Depth / Rate / Mix) |
  | `cmb` | `fbk tun mix` |
  | `oct` | `int dtn mix` (Interval / Detune / Mix) |
  | the folds | `vol frq mix` (Depth / each kind's frq name / Mix) |

- **The table:** off, chr (unchanged), phs, cmb, oct, then the eight folds.

**Law:** ADV-TEXT.

```c
/* ======================================================================
 * Value texts (the menu; cold).
 * ====================================================================== */

/* a signed number in three characters: "  0", " +7", "-12", "+24" */
static void adv_signed3(const int32_t v, char out[3])
{
	const int32_t a = (v < 0) ? -v : v;

	if (a >= 10) {
		out[0] = (char)((v < 0) ? '-' : '+');
		out[1] = (char)('0' + (a / 10) % 10);
		out[2] = (char)('0' + a % 10);
	} else {
		out[0] = ' ';
		out[1] = (char)((v == 0) ? ' ' : ((v < 0) ? '-' : '+'));
		out[2] = (char)('0' + a);
	}
}

static void adv_unsigned3(const uint32_t v, char out[3])
{
	out[0] = (char)((v >= 100u) ? ('0' + v / 100u) : ' ');
	out[1] = (char)((v >= 10u) ? ('0' + (v / 10u) % 10u) : ' ');
	out[2] = (char)('0' + v % 10u);
}

/* every row as its number (the folds: vol, frq and mix, as the Drum shows them) */
static uint8_t adv_numText3(const uint8_t row, const uint8_t value, char out[3])
{
	(void)row;
	adv_unsigned3(value & 127u, out);
	return 1u;
}

/* phs: dpt the signed depth, value - 63; rte "rst", "hld", the LFO step, or the
 * tuned semitone offset, value - 96, always signed (" +5", "  0", "-12") */
static uint8_t adv_phsText3(const uint8_t row, const uint8_t value, char out[3])
{
	const uint32_t v = value & 127u;

	if (row == ADVFX_ROW_DPT) {
		adv_signed3((int32_t)v - 63, out);
	} else if (row == ADVFX_ROW_RTE) {
		if (v == 0u)
			memcpy(out, "rst", 3);
		else if (v == 1u)
			memcpy(out, "hld", 3);
		else if (v < 64u)
			adv_unsigned3(v, out);
		else
			adv_signed3((int32_t)v - 96, out);
	} else {
		adv_unsigned3(v, out);
	}
	return 1u;
}

/* cmb and oct: dpt and rte value - 63 (feedback, semitones, cents) */
static uint8_t adv_bipolarText3(const uint8_t row, const uint8_t value, char out[3])
{
	if (row == ADVFX_ROW_MIX)
		adv_unsigned3(value & 127u, out);
	else
		adv_signed3((int32_t)(value & 127u) - 63, out);
	return 1u;
}

/* ======================================================================
 * The table (index = the stored fx byte; the row order is MenuText.h
 * fxTypeNames').
 * ====================================================================== */
#define ADV_FOLD_ROW(init_, mono_, col_, long2_)                                     \
	{ 1u, init_, adv_foldControl, mono_, col_, adv_tailDone,                        \
	  { "vol", "frq", "mix" }, { "Depth", long2_, "Mix" }, adv_numText3 }

const adv_fx_type_t advFxTypes[ADVFX_TYPE_COUNT] = {
	/* off */ { 0u, 0, 0, 0, 0, 0, { 0, 0, 0 }, { 0, 0, 0 }, 0 },
	/* chr */ { 1u, bbdChorus_init, 0, bbdChorus_renderAlkaline,
	            bbdChorus_renderColloid, bbdChorus_tailDone,
	            { 0, 0, 0 }, { 0, 0, 0 }, 0 },
	/* phs */ { 1u, adv_phsInit, adv_phsControl, adv_phsRenderMono, adv_phsRenderStereo,
	            adv_tailDone, { "dpt", "rte", "mix" }, { "Depth", "Rate", "Mix" },
	            adv_phsText3 },
	/* cmb */ { 1u, adv_cmbInit, adv_cmbControl, adv_cmbRenderMono, adv_cmbRenderStereo,
	            adv_tailDone, { "fbk", "tun", "mix" }, { "Feedback", "Tuning", "Mix" },
	            adv_bipolarText3 },
	/* oct */ { 1u, adv_octInit, adv_octControl, adv_octRenderMono, adv_octRenderStereo,
	            adv_tailDone, { "int", "dtn", "mix" }, { "Interval", "Detune", "Mix" },
	            adv_bipolarText3 },
	/* Tri */ ADV_FOLD_ROW(adv_foldInitTri, adv_foldTriMono, adv_foldTriCol, "Bias"),
	/* TrD */ ADV_FOLD_ROW(adv_foldInitTrd, adv_foldTriMono, adv_foldTriCol, "Decay"),
	/* Sin */ ADV_FOLD_ROW(adv_foldInitSin, adv_foldSinMono, adv_foldSinCol, "Bias"),
	/* SnD */ ADV_FOLD_ROW(adv_foldInitSnd, adv_foldSinMono, adv_foldSinCol, "Decay"),
	/* Asn */ ADV_FOLD_ROW(adv_foldInitAsn, adv_foldAsnMono, adv_foldAsnCol, "Asymmtry"),
	/* Chb */ ADV_FOLD_ROW(adv_foldInitChb, adv_foldChbMono, adv_foldChbCol, "Harmonic"),
	/* TrI */ ADV_FOLD_ROW(adv_foldInitTrI, adv_foldTriMono, adv_foldTriCol, "Bias"),
	/* Fd2 */ ADV_FOLD_ROW(adv_foldInitFd2, adv_foldFd2Mono, adv_foldFd2Col, "Ratio"),
};
```

### C5 — `tools/chorus/gen_advfx_tables.py`, modify; `AdvFxTables.h` / `.c`, regenerated

**What:** `advPhsA[]` is computed at the phaser's pass rate, fs/2, because the phaser now runs at
half rate. Each entry is still the stage's −90° point, 100 Hz … 6.4 kHz (log), which stays below
the 11 kHz wet band. `--check` reports "both files match; K1–K2 pass". The table's 128 values in `AdvFxTables.c` all
change (generated, not listed; `p3.patch` has them); the header's diff follows.

```diff
diff --git a/tools/chorus/gen_advfx_tables.py b/tools/chorus/gen_advfx_tables.py
index c18e56dd..e753dd06 100644
--- a/tools/chorus/gen_advfx_tables.py
+++ b/tools/chorus/gen_advfx_tables.py
@@ -1,11 +1,14 @@
 #!/usr/bin/env python3
-"""Generate the Advanced effects' tables (S109 P2; S109_P2_EXPANDED_ADV_FX.md).
+"""Generate the Advanced effects' tables (S109 P2; S109 P3; S109_P2_EXPANDED_ADV_FX.md,
+S109_P3_FX_FIXES.md).
 
 What:       writes Core/DSP/Instruments/Chorus/AdvFxTables.h/.c:
               advPhsA[128]   float, the phaser's first-order allpass
                              coefficient a = (t - 1) / (t + 1), t = tan(pi f /
-                             fs), f = 100 Hz x 64^(i / 127) (100 Hz .. 6.4 kHz,
-                             log): the stage's -90 degree point at f
+                             (fs / 2)), f = 100 Hz x 64^(i / 127) (100 Hz ..
+                             6.4 kHz, log): the stage's -90 degree point at f.
+                             S109 P3: at half rate (fs / 2), the phaser's pass
+                             rate (one pass per output pair); was fs
               advCmbTau[2][3] float, the comb's damping pole's phase delay
                              (ring samples) as t0 - c2 w^2 - c4 w^4, w the
                              fundamental in radians per ring sample: row 0
@@ -38,12 +41,13 @@ ROOT = os.path.dirname(os.path.dirname(HERE))
 OUT_H = os.path.join(ROOT, "Core", "DSP", "Instruments", "Chorus", "AdvFxTables.h")
 OUT_C = os.path.join(ROOT, "Core", "DSP", "Instruments", "Chorus", "AdvFxTables.c")
 FS = 44108.07291666667      # config.h REAL_FS
+FS_PHS = 0.5 * FS           # AdvFx.c ADV_PHS_FS_PASS: the phaser's pass rate (S109 P3)
 N = 128
 
 
 def phs_a(i):
     f = 100.0 * 64.0 ** (i / 127.0)
-    t = math.tan(math.pi * f / FS)
+    t = math.tan(math.pi * f / FS_PHS)
     return (t - 1.0) / (t + 1.0)
 
 
@@ -87,15 +91,15 @@ def rows(vals, fmt, per):
 def text():
     a = [phs_a(i) for i in range(N)]
     taus = [cmb_tau(FS), cmb_tau(0.5 * FS)]
-    h = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2). Do not edit. */",
+    h = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3). Do not edit. */",
          "#ifndef ADV_FX_TABLES_H_",
          "#define ADV_FX_TABLES_H_",
          "",
          "#include <stdint.h>",
          "",
          "/*",
-         " * The phaser's sweep table (S109 P2), flash; see the generator's",
-         " * docstring for the law. Indexed by a byte 0..127.",
+         " * The phaser's sweep table (S109 P2; half rate since S109 P3), flash;",
+         " * see the generator's docstring for the law. Indexed by a byte 0..127.",
          " * Accessors: AdvFx.c (the phaser's control).",
          " */",
          "#define ADVFX_TABLE_N 128u",
@@ -105,7 +109,7 @@ def text():
          "",
          "#endif /* ADV_FX_TABLES_H_ */",
          ""]
-    c = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2). Do not edit. */",
+    c = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3). Do not edit. */",
          '#include "AdvFxTables.h"',
          "",
          "const float advPhsA[ADVFX_TABLE_N] = {"] + rows(a, "%.9ef", 4) + ["};", ""]
```

```diff
diff --git a/Core/DSP/Instruments/Chorus/AdvFxTables.h b/Core/DSP/Instruments/Chorus/AdvFxTables.h
index 66490faa..4fd92fba 100644
--- a/Core/DSP/Instruments/Chorus/AdvFxTables.h
+++ b/Core/DSP/Instruments/Chorus/AdvFxTables.h
@@ -1,12 +1,12 @@
-/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2). Do not edit. */
+/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3). Do not edit. */
 #ifndef ADV_FX_TABLES_H_
 #define ADV_FX_TABLES_H_
 
 #include <stdint.h>
 
 /*
- * The phaser's sweep table (S109 P2), flash; see the generator's
- * docstring for the law. Indexed by a byte 0..127.
+ * The phaser's sweep table (S109 P2; half rate since S109 P3), flash;
+ * see the generator's docstring for the law. Indexed by a byte 0..127.
  * Accessors: AdvFx.c (the phaser's control).
  */
 #define ADVFX_TABLE_N 128u
```

### C6 — `tools/chorus/gen_chorus_tables.py`, modify; `BbdChorusTables.c`, regenerated

**What:** `bbdMixGain[]` is linear: `gn = −round(32768 m)`, `gw = round(32767 m)`, m = i/127.
- Entry 0 is the input alone.
- Entry 127 has the dry at exactly 0.
- The table types use the wet half, `>> 16`: 0 … 32,767.

**Why:** P3-D5, one mix law for every type, the chorus included.

**Audible:** only at the middle of the knob: −6 dB each at 64, instead of −3 dB.

**Laws:** CH-MIX0 and CH-LAW pass; `chorus tables OK`.

```diff
diff --git a/tools/chorus/gen_chorus_tables.py b/tools/chorus/gen_chorus_tables.py
index eb04b958..a7b2d7f2 100644
--- a/tools/chorus/gen_chorus_tables.py
+++ b/tools/chorus/gen_chorus_tables.py
@@ -15,10 +15,13 @@ What:       writes Core/DSP/Instruments/Chorus/BbdChorusTables.h/.c, every
                                0.33 x the MN3009 clock 256 / (2 d / fs),
                                clamped to 5 .. 20 kHz
               bbdMixGain[128]  uint32 the packed dry / wet gains of cmx: low
-                               half gn = round(32768 cos(pi m / 2)) - 32768
-                               (the dry gain less 1, <= 0), high half gw =
-                               round(32767 sin(pi m / 2)), m = i / 127;
-                               entry 0 is exactly (0, 0): the input alone
+                               half gn = -round(32768 m) (the dry gain less
+                               1, <= 0), high half gw = round(32767 m), m =
+                               i / 127: a linear crossfade (S109 P3, the one
+                               mix law of every Advanced effect type; was
+                               equal power, cos / sin); entry 0 is exactly
+                               (0, 0): the input alone; entry 127 is (-32768,
+                               32767): the dry exactly 0
               bbdDrvQ13[128]   int16 round(8192 x 2^(2 i / 127)), capped at
                                32,767: the Alkaline's BBD input gain x1 .. x4
               bbdDrvInvQ15[128] int16 round(32767 x 8192 / bbdDrvQ13[i]): the
@@ -68,8 +71,8 @@ def tables():
     mix = []
     for i in range(N):
         m = i / 127.0
-        gn = int(round(32768.0 * math.cos(math.pi * m / 2.0))) - 32768
-        gw = int(round(32767.0 * math.sin(math.pi * m / 2.0)))
+        gn = -int(round(32768.0 * m))
+        gw = int(round(32767.0 * m))
         if i == 0:
             gn, gw = 0, 0
         mix.append(((gw & 0xFFFF) << 16) | (gn & 0xFFFF))
```

### C7 — `Core/DSP/Instruments/Chorus/BbdChorus.c:715–717`, `BbdChorus.h:52–53`, comments

**What:** the chorus's comments now name the linear mix (cmx 127 the wet alone) and the new fx
list.

```diff
diff --git a/Core/DSP/Instruments/Chorus/BbdChorus.c b/Core/DSP/Instruments/Chorus/BbdChorus.c
index 5a8b4e04..9adff1c4 100644
--- a/Core/DSP/Instruments/Chorus/BbdChorus.c
+++ b/Core/DSP/Instruments/Chorus/BbdChorus.c
@@ -712,8 +712,9 @@ void bbdChorus_control(int16_t *unit, const uint8_t dpt, const uint8_t rate,
 	 *             x tri, R = c - width x depth x tri (width +1 is the Juno's
 	 *             inverted sweep, 0 an unswept R, -1 the same tap: a mono wet;
 	 *             cwd on the Alkaline, fixed +1 on the Colloid); each side's
-	 *             plan; the gains: bbdMixGain[cmx] (equal power, cmx 0 the
-	 *             input alone), the wet gain held against the BBD drive
+	 *             plan; the gains: bbdMixGain[cmx] (linear since S109 P3, was
+	 *             equal power; cmx 0 the input alone, 127 the wet alone), the
+	 *             wet gain held against the BBD drive
 	 *             (bbdDrvInvQ15) so the drive only adds the clip.
 	 * Why:        everything that shapes the sweep and the tone runs here, per
 	 *             block, so the loops are the same for every mode (constant
```

```diff
diff --git a/Core/DSP/Instruments/Chorus/BbdChorus.h b/Core/DSP/Instruments/Chorus/BbdChorus.h
index a31519b3..2567db4b 100644
--- a/Core/DSP/Instruments/Chorus/BbdChorus.h
+++ b/Core/DSP/Instruments/Chorus/BbdChorus.h
@@ -49,8 +49,8 @@
  *               65 .. 127: the centre rising linearly to the doubler's 662
  *                 samples and the depth to its 110, so 127 is dbl at full
  *                 depth.
- *             Off is the fx row's (Effect Type: off chr fld phs cmb oct,
- *             S109 P2), not this row's.
+ *             Off is the fx row's (Effect Type: off chr phs cmb oct and the
+ *             folds, S109 P2 / P3), not this row's.
  * Why:        the user's layout: one depth control that covers the Juno
  *             modes and the variable chorus-to-doubler range; the centre's
  *             step-limited slew (BBD_CENTRE_STEP) and the depth's slew keep
```

### C8 — `Core/DSP/Instruments/InstrumentManager.h:328–368`, modify

**What:** the ids are renumbered, P3-D6 (`fld` removed):
- off 0, chr 1, phs 2, cmb 3, oct 4;
- `ADV_FX_FOLD_TRI` 5 … `ADV_FX_FOLD_FD2` 12, which are `ADV_FX_FOLD_TRI + VOICE_FOLD_*`;
- `ADV_FX_COUNT` 13.

The comment says the third row is a mix on every type, and that a stored byte is not migrated.

```diff
diff --git a/Core/DSP/Instruments/InstrumentManager.h b/Core/DSP/Instruments/InstrumentManager.h
index b1d9bb4c..9ab9b2ad 100644
--- a/Core/DSP/Instruments/InstrumentManager.h
+++ b/Core/DSP/Instruments/InstrumentManager.h
@@ -325,34 +325,46 @@ typedef enum {
 } instrument_special_writer_t;
 
 /*
- * The Advanced types' effect (S099 P2, user 2026-11-19; S109 P2: four more).
+ * The Advanced types' effect (S099 P2, user 2026-11-19; S109 P2: four more;
+ * S109 P3: the Drum's eight folds, fld removed).
  *
  * What:       the fx row (Effect Type, the first cell of the Advanced MIX
  *             page's last screen: fx dpt rte mix): ADV_FX_OFF 0 (no unit, no
  *             effect work), ADV_FX_CHORUS 1 (chr, the BBD chorus,
- *             BbdChorus.h), and S109 P2's ADV_FX_FOLD 2 (fld), ADV_FX_PHASER
- *             3 (phs), ADV_FX_COMB 4 (cmb), ADV_FX_OCTAVE 5 (oct; AdvFx.c).
- *             dpt (Effect Depth), rte (Effect Rate) and mix (Effect Mix) are
- *             the effect's three common rows; each type gives them its own
- *             meaning (the chorus reads dpt as its mode and depth,
- *             BBD_DPT_*; the others: AdvFx.c's header) and its own labels and
- *             value texts (advFxTypes[], menu.c menu_fxRow()).
+ *             BbdChorus.h), ADV_FX_PHASER 2 (phs), ADV_FX_COMB 3 (cmb),
+ *             ADV_FX_OCTAVE 4 (oct), and the Drum's WFd fold types in the
+ *             Drum's order (voiceFold.h VOICE_FOLD_*): ADV_FX_FOLD_TRI 5 (Tri)
+ *             ... ADV_FX_FOLD_FD2 12 (Fd2); AdvFx.c. dpt (Effect Depth), rte
+ *             (Effect Rate) and mix (Effect Mix) are the effect's three common
+ *             rows; each type gives them its own meaning (the chorus reads
+ *             dpt as its mode and depth, BBD_DPT_*; the folds vol and frq as
+ *             the Drum's; the others: AdvFx.c's header) and its own labels and
+ *             value texts (advFxTypes[], menu.c menu_fxRow()). The third row
+ *             is a mix on every type: 0 dry, 127 wet.
  * Why:        one screen of four cells on every Advanced type, whatever the
- *             effect. Append only: the byte is stored in every .col / .alk
- *             file. Every type except off holds the slot's one voice unit.
+ *             effect. The byte is stored in every .col / .alk file; S109 P3
+ *             renumbered the list (no migration: a stored 2..5 now names the
+ *             new ids). Every type except off holds the slot's one voice unit.
  * Accessors:  instrumentManager_writeFxType(), instrumentManager_unitsWanted(),
  *             the clx / alx async and sync cases (chr direct, the others
  *             through advFxTypes[]); instrumentManager_slotAdvFxType();
  *             Colloid/AlkalineParameters.c (the rows, the inactive cells);
  *             MenuText.h fxTypeNames.
  */
-#define ADV_FX_OFF        0u
-#define ADV_FX_CHORUS     1u
-#define ADV_FX_FOLD       2u
-#define ADV_FX_PHASER     3u
-#define ADV_FX_COMB       4u
-#define ADV_FX_OCTAVE     5u
-#define ADV_FX_COUNT      6u
+#define ADV_FX_OFF          0u
+#define ADV_FX_CHORUS       1u
+#define ADV_FX_PHASER       2u
+#define ADV_FX_COMB         3u
+#define ADV_FX_OCTAVE       4u
+#define ADV_FX_FOLD_TRI     5u     /* ADV_FX_FOLD_TRI + VOICE_FOLD_* */
+#define ADV_FX_FOLD_TRD     6u
+#define ADV_FX_FOLD_SIN     7u
+#define ADV_FX_FOLD_SND     8u
+#define ADV_FX_FOLD_ASN     9u
+#define ADV_FX_FOLD_CHB     10u
+#define ADV_FX_FOLD_TRI_INT 11u
+#define ADV_FX_FOLD_FD2     12u
+#define ADV_FX_COUNT        13u
 
 #define IM_SPECIAL_WRITER_MASK  0x1Fu
 #define IM_SPECIAL_OSC_MASK     0x60u
```

### C9 — `Core/DSP/Instruments/InstrumentManager.c:3186–3227`, modify

**What:** the two noinline control helpers fill the record's new bytes.
- **The Alkaline:** form 1; slew 0; trig `alk->fxTrig`.
- **The Colloid:** form 1 when `route != COL_RTE_STR` (a mono route: its outputs are the same
  signal); slew `col->slew`; trig `col->fxTrig`.

Each clears the flag after reading it.

**Cost:** the helpers' per-block paths are Alkaline 38 and Colloid 44, counted in §1.1's
dispatch.

```diff
diff --git a/Core/DSP/Instruments/InstrumentManager.c b/Core/DSP/Instruments/InstrumentManager.c
index 7482ee80..03cbe6d4 100644
--- a/Core/DSP/Instruments/InstrumentManager.c
+++ b/Core/DSP/Instruments/InstrumentManager.c
@@ -3183,14 +3183,19 @@ void instrumentManager_recalcSlotFilter(uint8_t slot)
 }
 
 /*
- * The Advanced types' table path (S109 P2): fld phs cmb oct.
+ * The Advanced types' table path (S109 P2; S109 P3: phs cmb oct and the
+ * Drum's eight folds).
  *
  * What:       the block's control record (AdvFx.h adv_fx_ctl_t) from the
  *             voice, then the type's control (advFxTypes[fxType].control);
  *             the type's render (renderMono / renderStereo). The Alkaline's
  *             hz is osc.freq (set by the async just run: slide and Tuning
- *             in); the Colloid's is 0 (the comb takes the note formula; its
- *             slew is per oscillator).
+ *             in); the Colloid's is 0 (the note formula; its slew is per
+ *             oscillator). S109 P3: form (the Alkaline always 1; the Colloid
+ *             1 in a mono route, rte a filter type, where its two outputs are
+ *             the same signal: the one-channel forms; 0 under str), slew (the
+ *             Colloid's slw: the shifter's glide), trig (the voice's fxTrig,
+ *             read and cleared here: a note started since the last block).
  * Why:        noinline: the record and the indirect call stay out of
  *             instrumentManager_calcSlotAsync() and mixer_calcNextSampleBlock()
  *             (where the sync renders are inlined): those two only gain a
@@ -3204,16 +3209,20 @@ static __attribute__((noinline)) void instrumentManager_advFxControlAlk(Alkaline
 {
     const adv_fx_ctl_t ctl = { alk->osc.freq, alk->fxDepth, alk->fxRate, alk->fxMix,
                                Alkaline_isQuiet(alk), alk->vcaDrive, alk->note,
-                               alk->osc.midiFreq };
+                               alk->osc.midiFreq, 1u, 0u, alk->fxTrig };
 
+    alk->fxTrig = 0u;
     advFx_type(alk->fxType)->control(alk->choUnit, &ctl);
 }
 
 static __attribute__((noinline)) void instrumentManager_advFxControlCol(ColloidVoice *col)
 {
     const adv_fx_ctl_t ctl = { 0.0f, col->fxDepth, col->fxRate, col->fxMix,
-                               Colloid_isQuiet(col), 0u, col->note, col->osc.midiFreq };
+                               Colloid_isQuiet(col), 0u, col->note, col->osc.midiFreq,
+                               (uint8_t)(col->route != COL_RTE_STR && col->route < COL_RTE_COUNT),
+                               col->slew, col->fxTrig };
 
+    col->fxTrig = 0u;
     advFx_type(col->fxType)->control(col->choUnit, &ctl);
 }
 
```

### C10 — `Core/DSP/Instruments/Alkaline/AlkalineVoice.h:258–270`, `AlkalineVoice.c:311–315`, add

**What:** `uint8_t fxTrig`, appended to the voice. `Alkaline_triggerVoice()` sets it to 1 on every
trigger, legato included.

**Why:** the decaying folds need a note-start signal. The voice's own flags are cleared by its
async before the effect's control runs, or are set for some notes only.

**RAM:** +4 B in the slot (approved).

```diff
diff --git a/Core/DSP/Instruments/Alkaline/AlkalineVoice.h b/Core/DSP/Instruments/Alkaline/AlkalineVoice.h
index b204a58f..6116ae62 100644
--- a/Core/DSP/Instruments/Alkaline/AlkalineVoice.h
+++ b/Core/DSP/Instruments/Alkaline/AlkalineVoice.h
@@ -255,6 +255,19 @@ typedef struct AlkalineVoiceStruct
 	uint8_t  fxDepth;
 	uint8_t  fxMix;
 	int16_t  right[OUTPUT_DMA_SIZE];
+	/*
+	 * S109 P3: a note started since the effect's last block.
+	 * What:       set to 1 by Alkaline_triggerVoice() (every trigger); read
+	 *             and cleared by the alx effect control
+	 *             (InstrumentManager.c instrumentManager_advFxControlAlk()),
+	 *             which passes it as adv_fx_ctl_t.trig.
+	 * Why:        the Drum's decaying folds (TrD, SnD) restart their decay on
+	 *             each note; the voice's own flags (pitchJump) are cleared by
+	 *             its async before the effect's control runs, or are set for
+	 *             non-slide notes only.
+	 * RAM:        1 B (+ padding) in the slot reserve, appended.
+	 */
+	uint8_t  fxTrig;
 } AlkalineVoice;
 
 void Alkaline_initVoice(AlkalineVoice *voice);
```

```diff
diff --git a/Core/DSP/Instruments/Alkaline/AlkalineVoice.c b/Core/DSP/Instruments/Alkaline/AlkalineVoice.c
index 4b871a71..2e184c31 100644
--- a/Core/DSP/Instruments/Alkaline/AlkalineVoice.c
+++ b/Core/DSP/Instruments/Alkaline/AlkalineVoice.c
@@ -308,6 +308,11 @@ void Alkaline_triggerVoice(AlkalineVoice *voice, const uint8_t source_slot,
 {
 	/* the velocity as the modulation system's 0..1 value (Drum: vol/127.f) */
 	const float vel = (float)velocity * (1.0f / 127.0f);
+	/* S109 P3: a note started: the Advanced effect's decaying folds (TrD,
+	 * SnD) restart on it; the slot's effect control reads and clears the
+	 * flag (InstrumentManager.c instrumentManager_advFxControl*()). Every
+	 * trigger sets it, a legato one included. */
+	voice->fxTrig = 1u;
 	/* the normal gate: 7/12 of the step (3.5 of 6 clocks, D11), rounded to
 	 * the nearest sample; counted down by 32 per block, so it stays open for
 	 * every block that starts before its end (S093 P0 §5.3) */
```

### C11 — `Core/DSP/Instruments/Colloid/ColloidVoice.h:605–615`, `ColloidVoice.c:1264–1268`, add

**What:** the same flag for the Colloid, set in `Colloid_triggerVoice()`.

**RAM:** +4 B in the slot.

```diff
diff --git a/Core/DSP/Instruments/Colloid/ColloidVoice.h b/Core/DSP/Instruments/Colloid/ColloidVoice.h
index 303f9fac..dc1d13b7 100644
--- a/Core/DSP/Instruments/Colloid/ColloidVoice.h
+++ b/Core/DSP/Instruments/Colloid/ColloidVoice.h
@@ -602,6 +602,17 @@ typedef struct ColloidVoiceStruct
 	uint8_t  fxRate;
 	uint8_t  fxDepth;
 	uint8_t  fxMix;
+	/*
+	 * S109 P3: a note started since the effect's last block.
+	 * What:       set to 1 by Colloid_triggerVoice() (every trigger, a legato
+	 *             one included); read and cleared by the clx effect control
+	 *             (InstrumentManager.c instrumentManager_advFxControlCol()),
+	 *             which passes it as adv_fx_ctl_t.trig.
+	 * Why:        the Drum's decaying folds (TrD, SnD) restart their decay on
+	 *             each note; pitchJump marks only the first trigger after init.
+	 * RAM:        1 B (+ padding) in the slot reserve, appended.
+	 */
+	uint8_t  fxTrig;
 } ColloidVoice;
 
 /*
```

```diff
diff --git a/Core/DSP/Instruments/Colloid/ColloidVoice.c b/Core/DSP/Instruments/Colloid/ColloidVoice.c
index d9b4882e..79351512 100644
--- a/Core/DSP/Instruments/Colloid/ColloidVoice.c
+++ b/Core/DSP/Instruments/Colloid/ColloidVoice.c
@@ -1261,6 +1261,11 @@ void Colloid_triggerVoice(ColloidVoice *voice, const uint8_t source_slot,
 {
 	/* the velocity as the modulation system's 0..1 value (Drum: vol/127.f) */
 	const float vel = (float)velocity * (1.0f / 127.0f);
+	/* S109 P3: a note started: the Advanced effect's decaying folds (TrD,
+	 * SnD) restart on it; the slot's effect control reads and clears the
+	 * flag (InstrumentManager.c instrumentManager_advFxControl*()). Every
+	 * trigger sets it, a legato one included. */
+	voice->fxTrig = 1u;
 	/*
 	 * S106 P4: a legato trigger (plan §5.3, S106 P4 SD3).
 	 *
```

### C12 — `AlkalineParameters.c:324–326`, `ColloidParameters.c:404–421`, comments

**What:** the descriptors' comments give the new list, and the mix law (linear: 64 is −6 dB
each). The rows themselves are unchanged: the select's range follows `fxTypeNames`' count.

```diff
diff --git a/Core/DSP/Instruments/Alkaline/AlkalineParameters.c b/Core/DSP/Instruments/Alkaline/AlkalineParameters.c
index 4bb2858a..cedfe20e 100644
--- a/Core/DSP/Instruments/Alkaline/AlkalineParameters.c
+++ b/Core/DSP/Instruments/Alkaline/AlkalineParameters.c
@@ -321,8 +321,9 @@ const ParamDescriptor alkaline_param_descriptors[] = {
      *   gone: the wet's cutoff is fixed (BBD_ALK_TONE, 9 kHz), the BBD
      *   input drive follows the post-filter drive (instrument_drive,
      *   vcaDrive) and the width follows dpt (BBD_ALK_WIDTH(), BbdChorus.h).
-     * S109 P2: fx also selects fld phs cmb oct (AdvFx.c), each with its own
-     *   dpt / rte / mix meaning, labels and value texts (advFxTypes[]).
+     * S109 P2 / P3: fx also selects phs cmb oct and the Drum's eight folds
+     *   (AdvFx.c), each with its own dpt / rte / mix meaning, labels and
+     *   value texts (advFxTypes[]).
      */
     ROW_SELECT_FIXED_SPECIAL("fx_type", CAT_EFFECT, LONG_TYPE, SHORT_FX, ONOFF_TAG_FX_TYPE, fxType, TYPE_UINT8, IM_SPECIAL_FX_TYPE),
     /* S103 P3 A1/A2: fx_rate and fx_mix use the shared SHORT_RTE ("rte")
```

```diff
diff --git a/Core/DSP/Instruments/Colloid/ColloidParameters.c b/Core/DSP/Instruments/Colloid/ColloidParameters.c
index 4f5a942e..b330bbb5 100644
--- a/Core/DSP/Instruments/Colloid/ColloidParameters.c
+++ b/Core/DSP/Instruments/Colloid/ColloidParameters.c
@@ -401,20 +401,23 @@ const ParamDescriptor colloid_param_descriptors[] = {
      *
      * S099 P2 (user, 2026-11-19): the effect's four rows, "Effect" (keys
      * fx_*; were chorus_type / _rate / _depth / _mix, cho crt cdp cmx):
-     * fx: off chr fld phs cmb oct (ADV_FX_*; fxTypeNames). A fixed selector:
-     *   its writer claims or releases the voice unit (IM_SPECIAL_FX_TYPE).
+     * fx: off chr phs cmb oct Tri TrD Sin SnD Asn Chb TrI Fd2 (ADV_FX_*;
+     *   fxTypeNames; S109 P3: fld removed, the Drum's folds added). A fixed
+     *   selector: its writer claims or releases the voice unit
+     *   (IM_SPECIAL_FX_TYPE).
      * rte: the LFO rate, bbdRateHz[] (0.1 .. 10 Hz, log), for dpt 3 .. 127
      *   (the Juno modes keep their own rates).
      * dpt: 0 I, 1 II, 2 1+2 (the Juno-60 modes), 3 .. 127 the var -> dbl
      *   path (BBD_DPT_*, BbdChorus.h); 0 .. 2 display their names
      *   (DTYPE_0B127_FX_DEPTH).
-     * mix: dry / wet, equal power; 0 = the input alone; 64 = both -3 dB.
+     * mix: dry / wet, linear (S109 P3; was equal power); 0 = the input
+     *   alone, 127 = the wet alone, 64 = both at -6 dB.
      * S099 P2 (user, 2026-11-19): no csr row. The chorus's source follows
      *   the route: L-R (each side its own channel) when the filters are
      *   stereo (rte str), mid (one signal into both lines, the Juno) when
      *   they are mono serial (InstrumentManager.c, the clx sync case).
-     * S109 P2: fx also selects fld phs cmb oct (AdvFx.c); each gives dpt,
-     *   rte and mix its own meaning, labels and value texts
+     * S109 P2 / P3: fx also selects phs cmb oct and the folds (AdvFx.c);
+     *   each gives dpt, rte and mix its own meaning, labels and value texts
      *   (advFxTypes[], menu.c menu_fxRow()); the Juno names above show under
      *   chr only. The bytes are shared: a type change keeps them.
      */
```

### C13 — `Core/Menu/MenuText.h:423–434`, `Core/Menu/menu.c:14104`, modify

**What:**
- `fxTypeNames` is `{13}`: off chr phs cmb oct Tri TrD Sin SnD Asn Chb TrI Fd2, the fold names in
  `foldTypeNames`' order.
- The size assert's message names the list.
- `menu_fxRow()` already routes every type above `chr` to the table's labels and texts, so it is
  unchanged.

```diff
diff --git a/Core/Menu/MenuText.h b/Core/Menu/MenuText.h
index edb681cc..e5ae28ad 100644
--- a/Core/Menu/MenuText.h
+++ b/Core/Menu/MenuText.h
@@ -420,7 +420,8 @@ static const char tktLayerNames[][4] = {
 /*
  * The effect and chorus name tables (S099 P1; S099 P2). [0] = count, then
  * 3-character names.
- * fxTypeNames  fx: off, chr (the BBD chorus), fld phs cmb oct (S109 P2,
+ * fxTypeNames  fx: off, chr (the BBD chorus), phs cmb oct (S109 P2) and the
+ *               Drum's folds Tri .. Fd2 (S109 P3, the foldTypeNames order;
  *               AdvFx.c); ADV_FX_* (S099 P2: was the chorus's cho list, off
  *               I II 1+2 var dbl; the Juno modes, var and dbl are now the
  *               chorus's dpt values, fxDepthNames).
@@ -428,7 +429,8 @@ static const char tktLayerNames[][4] = {
  *               3..127 display the number.
  */
 static const char fxTypeNames[][4] = {
-    {6}, {"off"},{"chr"},{"fld"},{"phs"},{"cmb"},{"oct"},
+    {13}, {"off"},{"chr"},{"phs"},{"cmb"},{"oct"},
+          {"Tri"},{"TrD"},{"Sin"},{"SnD"},{"Asn"},{"Chb"},{"TrI"},{"Fd2"},
 };
 static const char fxDepthNames[][4] = {
     {3}, {"I  "},{"II "},{"1+2"},
```

```diff
diff --git a/Core/Menu/menu.c b/Core/Menu/menu.c
index 07fe35ce..8f49b7da 100644
--- a/Core/Menu/menu.c
+++ b/Core/Menu/menu.c
@@ -14101,7 +14101,7 @@ _Static_assert((sizeof(katPolarityNames) / sizeof(katPolarityNames[0])) - 1u ==
                "katPolarityNames must list + and -");
 /* S099 P1: the chorus lists name every stored value (BbdChorus.h). */
 _Static_assert((sizeof(fxTypeNames) / sizeof(fxTypeNames[0])) - 1u == ADV_FX_COUNT,
-               "fxTypeNames must list off chr fld phs cmb oct (ADV_FX_*)");
+               "fxTypeNames must list off chr phs cmb oct and the eight folds (ADV_FX_*)");
 /* S099 P2: dpt names its first three values, the Juno modes (BBD_DPT_*). */
 _Static_assert((sizeof(fxDepthNames) / sizeof(fxDepthNames[0])) - 1u == BBD_DPT_VAR,
                "fxDepthNames must name dpt 0 .. BBD_DPT_VAR - 1 (I II 1+2)");
```

### C14 — `Makefile:447–450` (root), comment

**What:** the `AdvFx.o` rule's comment names P3's types. The rule is unchanged: DSP, -fno-lto.

```diff
diff --git a/Makefile b/Makefile
index d956cfb8..2fd4bd59 100644
--- a/Makefile
+++ b/Makefile
@@ -444,9 +444,10 @@ $(BUILD)/Core/DSP/Instruments/Chorus/BbdChorus.o: Core/DSP/Instruments/Chorus/Bb
 $(BUILD)/Core/DSP/Instruments/Chorus/BbdChorusTables.o: Core/DSP/Instruments/Chorus/BbdChorusTables.c | $(BUILD)
 	@mkdir -p $(dir $@)
 	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
-# S109 P2: the Advanced effect table and its types (AdvFx.c: fld phs cmb
-# oct) and their tables: DSP, -fno-lto for the chorus's reason above (their
-# entry points are indirect calls from InstrumentManager's noinline helpers).
+# S109 P2: the Advanced effect table and its types (AdvFx.c: phs cmb oct and,
+# since S109 P3, the Drum's eight fold types) and their tables: DSP, -fno-lto
+# for the chorus's reason above (their entry points are indirect calls from
+# InstrumentManager's noinline helpers).
 $(BUILD)/Core/DSP/Instruments/Chorus/AdvFx.o: Core/DSP/Instruments/Chorus/AdvFx.c | $(BUILD)
 	@mkdir -p $(dir $@)
 	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
```

### C15 — `tools/dsp_test/advfx_cpu.py`, modify

**What:** each type is charged on three forms: `alx`, `clx` and `clx-m`, against its engine's
chorus.
- A form's render is its entry (the function the dispatch helper calls) plus the loop function
  that entry calls. Both per-block paths and the loop function's loops are counted.
- The controls must call nothing (asserted), so no callee's cost can go missing.
- The fold rows are generated: each kind's one-channel loop, and its stereo loop or fallback.

**Why:** the plan's §13 gate: "extended to charge each type per route".

```diff
diff --git a/tools/dsp_test/advfx_cpu.py b/tools/dsp_test/advfx_cpu.py
index acf5c8eb..d88a72db 100644
--- a/tools/dsp_test/advfx_cpu.py
+++ b/tools/dsp_test/advfx_cpu.py
@@ -1,5 +1,5 @@
 #!/usr/bin/env python3
-"""The Advanced effect types' cost against the chorus, per engine (S109 P2).
+"""The Advanced effect types' cost against the chorus, per engine (S109 P2; S109 P3).
 
 What:       from the linked firmware ELF, each type's per-sample cost on each
             engine:
@@ -24,9 +24,20 @@ What:       from the linked firmware ELF, each type's per-sample cost on each
             call), so leaving both out understates the chorus, not the types
             (measured on the disassembly: baselines/s109/p2/advfx_cpu.txt).
             Prints the chorus and every type on both engines.
+            S109 P3: three forms, alx (the Alkaline), clx (the Colloid in a
+            stereo route) and clx-m (the Colloid in a mono route, form 1),
+            each against its engine's chorus (the Colloid's chorus runs its
+            one form in both routes). A form's render may be an entry (the
+            function the dispatch helper calls: the Colloid's per-row
+            wrapper, which picks the form) and a loop function it calls; the
+            cost then counts both functions' per-block paths and the loop
+            function's loops. The controls must call nothing (asserted: a
+            call's cost would be missing).
 Why:        the Advanced slot is charged for its dearest type; S109 P2 adds
             four types under the rule that none costs more than the chorus on
-            its engine (constant CPU, no new charge).
+            its engine (constant CPU, no new charge); S109 P3 replaces fld
+            with the Drum's eight fold types and reworks phs / cmb / oct
+            under the same rule.
 Inputs:     --elf PATH.
 Outputs:    one line per engine and type; exit 1 when a type exceeds the
             chorus on its engine, or a function's loop count is not the one
@@ -48,18 +59,46 @@ HERE = os.path.dirname(os.path.abspath(__file__))
 CHORUS_H = os.path.join(HERE, '..', '..', 'Core', 'DSP', 'Instruments', 'Chorus',
                         'BbdChorus.h')
 
-# (type, mono render, stereo render, control, loops expected (mono, stereo),
-#  output samples per pass (mono, stereo)): AdvFx.c
-TYPES = (
-    ('fld', 'adv_fldRenderMono', 'adv_fldRenderStereo', 'adv_fldControl', (1, 1), (1, 1)),
-    ('phs', 'adv_phsRenderMono', 'adv_phsRenderStereo', 'adv_phsControl', (1, 1), (1, 1)),
-    ('cmb', 'adv_cmbRenderMono', 'adv_cmbRenderStereo', 'adv_cmbControl', (1, 1), (1, 2)),
-    ('oct', 'adv_octRenderMono', 'adv_octRenderStereo', 'adv_octControl', (1, 1), (2, 2)),
-)
+# (type, control, {form: (entry, loop function, loops expected, output
+#  samples per pass)}): AdvFx.c. The entry is what the dispatch helper
+# calls; the loop function runs the frame loop (the entry itself, or the
+# function a Colloid wrapper calls for that form).
+PHS = ('phs', 'adv_phsControl', {
+    'alx': ('adv_phsRenderMono', 'adv_phsRenderMono', 1, 2),
+    'clx': ('adv_phsRenderStereo', 'adv_phsLoopStereo', 1, 2),
+    'clx-m': ('adv_phsRenderStereo', 'adv_phsRenderMono', 1, 2)})
+CMB = ('cmb', 'adv_cmbControl', {
+    'alx': ('adv_cmbRenderMono', 'adv_cmbRenderMono', 1, 1),
+    'clx': ('adv_cmbRenderStereo', 'adv_cmbRenderStereo', 1, 2),
+    'clx-m': ('adv_cmbRenderStereo', 'adv_cmbRenderStereo', 1, 2)})
+OCT = ('oct', 'adv_octControl', {
+    'alx': ('adv_octRenderMono', 'adv_octRenderMono', 1, 2),
+    'clx': ('adv_octRenderStereo', 'adv_octLoopStereo', 1, 2),
+    'clx-m': ('adv_octRenderStereo', 'adv_octRenderMono', 1, 2)})
+
+
+def fold(name, kernel, stereo):
+    """A fold row: the one-channel loop adv_fold<kernel>Mono on the
+    Alkaline and the Colloid's mono route, the stereo loop adv_fold<stereo>
+    Stereo (the kernel, or its fallback) in the Colloid's stereo route."""
+    mono, col = f'adv_fold{kernel}Mono', f'adv_fold{kernel}Col'
+    return (name, 'adv_foldControl', {
+        'alx': (mono, mono, 1, 1),
+        'clx': (col, f'adv_fold{stereo}Stereo', 1, 1),
+        'clx-m': (col, mono, 1, 1)})
+
+
+TYPES = (PHS, CMB, OCT,
+         fold('Tri', 'Tri', 'Tri'), fold('TrD', 'Tri', 'Tri'),
+         fold('Sin', 'Sin', 'Tri'), fold('SnD', 'Sin', 'Tri'),
+         fold('Asn', 'Asn', 'Tri'), fold('Chb', 'Chb', 'Chb'),
+         fold('TrI', 'Tri', 'Tri'), fold('Fd2', 'Fd2', 'Tri'))
 HELPERS = {
     'alx': ('instrumentManager_advFxControlAlk', 'instrumentManager_advFxRenderAlk'),
     'clx': ('instrumentManager_advFxControlCol', 'instrumentManager_advFxRenderCol'),
+    'clx-m': ('instrumentManager_advFxControlCol', 'instrumentManager_advFxRenderCol'),
 }
+ENGINE = {'alx': 'alx', 'clx': 'clx', 'clx-m': 'clx'}
 
 
 def define(name):
@@ -129,24 +168,29 @@ def main():
           f'{block(a.elf, "bbdChorus_renderAlkaline")}) / {FRAMES} = {chr_a:.2f}')
     print(f'clx chr: loops max({ch[0]}+{ch[3]}, {ch[1]}+{ch[2]}) / {rate_c:g} + (control {ctl} '
           f'+ render {block(a.elf, "bbdChorus_renderColloid")}) / {FRAMES} = {chr_c:.2f}')
-    for name, mono, stereo, control, want, rate in TYPES:
-        c = block(a.elf, control)
-        for eng, fn, k, n in (('alx', mono, 0, want[0]), ('clx', stereo, 1, want[1])):
+    for name, control, forms in TYPES:
+        c, calls = B.block_path(a.elf, control)
+        if calls:
+            print(f'{name}: {control} calls {calls}: their cost is not counted')
+            fail = True
+        for form, (entry, fn, n, rate) in forms.items():
             lp = loops(a.elf, fn)
             if len(lp) != n:
-                print(f'{eng} {name}: {fn} has {len(lp)} loops, not {n}')
+                print(f'{form} {name}: {fn} has {len(lp)} loops, not {n}')
                 fail = True
                 continue
-            hc, hr = (block(a.elf, h) for h in HELPERS[eng])
-            rb = block(a.elf, fn)
-            nd = divides(a.elf, control) + divides(a.elf, fn)
-            total = (sum(lp) / rate[k] + (c + rb + hc + hr) / FRAMES
+            hc, hr = (block(a.elf, h) for h in HELPERS[form])
+            rb = block(a.elf, entry) + (block(a.elf, fn) if fn != entry else 0)
+            nd = divides(a.elf, control) + divides(a.elf, entry) \
+                + (divides(a.elf, fn) if fn != entry else 0)
+            total = (sum(lp) / rate + (c + rb + hc + hr) / FRAMES
                      + nd * VDIV_CYCLES / FRAMES)
+            budget = chorus[ENGINE[form]]
             note = ''
-            if total > chorus[eng]:
-                note = f'  OVER the chorus ({chorus[eng]:.2f})'
+            if total > budget:
+                note = f'  OVER the chorus ({budget:.2f})'
                 fail = True
-            print(f'{eng} {name}: loops {"+".join(map(str, lp))} / {rate[k]} + (control {c} '
+            print(f'{form} {name}: loops {"+".join(map(str, lp))} / {rate} + (control {c} '
                   f'+ render {rb} + dispatch {hc}+{hr}) / {FRAMES}'
                   f' + {nd} VDIV x {VDIV_CYCLES} / {FRAMES} = {total:.2f}{note}')
     sys.exit(1 if fail else 0)
```

### C16 — `tools/dsp_test/modules/advfx.c`, rewrite

**What:** the host laws on the real `AdvFx.c`, on three forms.

| Law | Checks |
|---|---|
| ADV-MIX0 | mix 0 is the input exactly, every type and form |
| ADV-MIXR | the table's ends and linearity; `adv_xf()` within 1 LSB; the ramp from every start to every target lands within two blocks and never passes the target |
| ADV-FOLD | the depth law and the decay; each kind against the Drum's law within 2.5 LSB, with the mix's dry leak; silence; the `frq` jump; the fallbacks |
| ADV-PHS | the rate law, hold and reset; the depth, sides and blend; the notch count; contrast ≥ 18 dB; L = R |
| ADV-CMB | the periods; the glide; the feedback ramp; the tail |
| ADV-TUNE | the comb within 3 cents |
| ADV-OCT | the head rate; the band; no splice click |
| ADV-SLEW | both hosts' glide laws |
| ADV-ROUTE | in the mono route L = R; `phs` and `oct` equal the Alkaline's form bit for bit |
| ADV-INIT | init clears the ring and seeds a dry first block; `tailDone()` is 0 |
| ADV-TEXT | the value texts and the rows' names |

```c
/*
 * advfx.c - host laws for the Advanced effect types (S109 P2; S109 P3).
 *
 * What:       builds the real AdvFx.c (extract.py --body, with AdvFx.h,
 *             AdvFxTables.*, the chorus for the table's chr row,
 *             AlkalineControl.h, MidiPitch.h, voiceFoldTables.c and the
 *             ADV_FX_* / VOICE_FOLD_* ids from InstrumentManager.h /
 *             voiceFold.h) and checks, on three forms (alx: the Alkaline,
 *             mono in; clx: the Colloid's stereo route; clx-m: the Colloid in
 *             a mono route, form 1, L = R in):
 *               ADV-MIX0  mix 0 is the input exactly, every table type, every
 *                         form, at random dpt / rte / trig, over 64 blocks of
 *                         noise.
 *               ADV-MIXR  the mix law: bbdMixGain's wet half is 0 at 0 and
 *                         32,767 at 127, linear (round(32,767 v / 127)); the
 *                         crossfade adv_xf() is x + (wet - x) m / 32,768 to 1
 *                         LSB; a mix change ramps per pass from the last
 *                         block's end (a change under one step a pass lands
 *                         at the block's start), never past the target, and
 *                         lands on it exactly within two blocks (every start,
 *                         every target, both pass rates).
 *               ADV-FOLD  each fold type's control and kernel: the depth word
 *                         is min((1 + span (vol / 127)^2) gain, 128) (span 7,
 *                         TrI 15; gain 5 Alkaline, 1 Colloid); TrD / SnD's
 *                         envelope restarts at a note and falls by
 *                         voiceFold_decayStep[frq] a block, the depth above 1
 *                         x e^2; at mix 127 the output is a double reference
 *                         of the Drum's law for the kind (tri / sine / accent
 *                         / Chebyshev / double fold), with the mix's 1 /
 *                         32,768 of dry, within 2.5 LSB, every form, both
 *                         sides; silence folds to 0; a frq jump across the
 *                         row (bias -0.3 to +0.3) on a constant input folded
 *                         hard ramps: no step between samples above 1,200 (the
 *                         ramp's 0.6 / 32 a sample through the triangle's slope
 *                         of 1, x 32,767 / 1.3: 945); in the
 *                         Colloid's stereo route Sin / SnD / Asn / Fd2 equal
 *                         Tri / TrD / Tri / TrI bit for bit, and in its mono
 *                         route they do not (their own kernels run).
 *               ADV-PHS   rte: 0 holds the phase at 0, 1 holds it where it is,
 *                         2 .. 63 the LFO 0.05 x 400^((rte - 2) / 61) Hz, 64 ..
 *                         127 the note x 2^((rte - 96) / 12) (0.2 %); dpt: 63
 *                         no sweep, the ends 64 -+ 63 depth into advPhsA[],
 *                         the side below / above 63 (kept at 63), the tap
 *                         blend landing in one block; the response at mix 127
 *                         with the sweep stopped has stages / 2 notches from
 *                         30 Hz to 10 kHz (4 / 8 one-channel, 4 / 6 Colloid
 *                         stereo), and a peak-to-notch contrast >= 18 dB; the
 *                         same sign on both sides (L = R for L = R in).
 *               ADV-CMB   the loop's period (the first two echoes' centroids)
 *                         is T = fs / f at tun 63: 0.05 sample on the Alkaline
 *                         (hz), 0.25 on the half-rate Colloid (the note
 *                         formula); tun 75 / 87 are T / 2 / T / 4 (a semitone
 *                         a step); the pitch glides (log2 f moves by (1 -
 *                         0.964384) of the distance a block, the first block
 *                         lands); the feedback ramps and lands within two
 *                         blocks; tailDone() is 0 until the T60 tail has
 *                         passed and the level left then is below -60 dB.
 *               ADV-TUNE  the comb's resonance at full feedback is within 3
 *                         cents of f from 41.2 Hz to 3.52 kHz, both forms.
 *               ADV-OCT   the head's rate is 2^((int + dtn / 100) / 12) (1e-3)
 *                         for int -24 .. +64 and dtn -63 .. +64; at mix 127 a
 *                         220 Hz sine's output has its energy in the half-band
 *                         about 220 r Hz at least 15 dB over the half-band
 *                         about 220 Hz, with no splice click; every form.
 *               ADV-SLEW  the interval glides: the Alkaline lg' = lgT + (lg -
 *                         lgT) 0.967561 a block; the Colloid at its slw law
 *                         (1e-6 octave), slw 0 at once; the first block lands.
 *               ADV-ROUTE in the Colloid's mono route (form 1, L = R in) both
 *                         outputs are equal for every type, and phs / oct
 *                         equal the Alkaline's form bit for bit.
 *               ADV-INIT  init clears the ring and seeds a dry first block (no
 *                         control yet), every form; tailDone() is 0.
 *               ADV-TEXT  the value texts and the rows' names.
 * Why:        the types' laws as the plans state them
 *             (S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md), each on the
 *             real source text.
 * Breaks:     tools/dsp_test/Makefile advfx: nine sed breaks, each must fail
 *             its own law.
 * Accessors:  make -C tools/dsp_test advfx.
 * Affiliates: modules/chorus.c (the chorus's laws; this file's form).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* the unit's constants, as FxBuffer.h has them (its include is dropped) */
#define FXBUF_VOICE_UNIT_SAMPLES 2208u
#define FXBUF_VOICE_UNIT_BYTES   (FXBUF_VOICE_UNIT_SAMPLES * 2u)
#define REAL_FS  44108.07291666667f

#include "advfx_ids.host.h"           /* InstrumentManager.h ADV_FX_* */
#include "voicefold_ids.host.h"       /* voiceFold.h VOICE_FOLD_* */
#include "AlkalineControl.host.h"
#include "MidiPitch.host.h"
#include "AdvFx.host.h"
#include "AdvFxTables.host.h"
#include "BbdChorusTables.host.h"
#include "BbdChorus.host.h"
#include "AdvFxTables.host.c"
#include "BbdChorusTables.host.c"
#include "BbdChorus.host.c"
#include "voiceFoldTables.host.c"
#include "AdvFx.host.c"

#define BLK OUTPUT_DMA_SIZE

enum { G_MIX0, G_MIXR, G_FOLD, G_PHS, G_CMB, G_TUNE, G_OCT, G_SLEW, G_ROUTE, G_INIT, G_TEXT, G_N };
static const char *g_name[G_N] = { "ADV-MIX0 ", "ADV-MIXR ", "ADV-FOLD ", "ADV-PHS  ",
                                   "ADV-CMB  ", "ADV-TUNE ", "ADV-OCT  ", "ADV-SLEW ",
                                   "ADV-ROUTE", "ADV-INIT ", "ADV-TEXT " };
static unsigned g_fail[G_N];

static void fail(int g, const char *what, double a, double b)
{
	if (g_fail[g] < 5u)
		printf("  %s FAIL: %s (%g, %g)\n", g_name[g], what, a, b);
	g_fail[g]++;
}

static int16_t unit[FXBUF_VOICE_UNIT_SAMPLES];
static uint32_t rng = 0x12345678u;

static uint32_t rnd(void)
{
	rng = rng * 1664525u + 1013904223u;
	return rng >> 8;
}

static int16_t noise(int32_t amp)
{
	return (int16_t)((int32_t)(rnd() % (uint32_t)(2 * amp + 1)) - amp);
}

/* the amplitude of the f component of x[0..n-1] (Goertzel, modules/chorus.c) */
static double tone_amp(const double *x, uint32_t n, double f)
{
	const double w = 2.0 * M_PI * f / (double)REAL_FS;
	double re = 0.0, im = 0.0;

	for (uint32_t i = 0u; i < n; i++) {
		re += x[i] * cos(w * (double)i);
		im -= x[i] * sin(w * (double)i);
	}
	return 2.0 * sqrt(re * re + im * im) / (double)n;
}

/* the three forms: the Alkaline (mono in, renderMono), the Colloid's stereo
 * route (form 0), the Colloid in a mono route (form 1, L = R in) */
enum { F_ALK, F_COL, F_COLM, F_N };
static const char *f_name[F_N] = { "alx", "clx", "clx-m" };

static adv_fx_ctl_t ctl(uint8_t dpt, uint8_t rate, uint8_t mix, float hz)
{
	adv_fx_ctl_t c;

	memset(&c, 0, sizeof(c));
	c.hz = hz;
	c.dpt = dpt;
	c.rate = rate;
	c.mix = mix;
	c.note = (uint8_t)MIDI_DEFAULT_TRIGGER_NOTE;
	c.midiFreq = (uint16_t)((69u << 8) | 63u);    /* A4 at the fine centre */
	return c;
}

static void init_form(const adv_fx_type_t *t, int f, uint8_t dpt)
{
	t->init(unit, (uint8_t)(f == F_ALK), dpt);
}

/* one block of a type on a form: control (form from f), then render in place */
static void run_block(const adv_fx_type_t *t, int f, adv_fx_ctl_t c, int16_t *l, int16_t *r)
{
	c.form = (uint8_t)(f != F_COL);
	t->control(unit, &c);
	if (f == F_ALK)
		t->renderMono(unit, l, r);
	else
		t->renderStereo(unit, l, r, BBD_SRC_LR);
}

/* the input for a form: L noise / signal, R its own (clx), a copy (clx-m) or
 * nothing (alx: renderMono writes it) */
static void fill_in(int f, int16_t *l, int16_t *r, int32_t amp)
{
	for (uint32_t i = 0u; i < BLK; i++) {
		l[i] = noise(amp);
		r[i] = (f == F_COL) ? noise(amp) : ((f == F_COLM) ? l[i] : 0);
	}
}

/* -------------------------------------------------------------- ADV-MIX0 */
static void test_mix0(void)
{
	for (uint8_t fx = ADV_FX_PHASER; fx < ADV_FX_COUNT; fx++) {
		const adv_fx_type_t *t = advFx_type(fx);

		for (int f = 0; f < F_N; f++) {
			init_form(t, f, 0u);
			for (uint32_t b = 0u; b < 64u; b++) {
				int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
				adv_fx_ctl_t c = ctl((uint8_t)(rnd() & 127u), (uint8_t)(rnd() & 127u),
				                     0u, (b & 1u) ? 0.0f : 220.0f);

				c.trig = (uint8_t)((rnd() & 7u) == 0u);
				c.slew = (uint8_t)(rnd() & 127u);
				fill_in(f, l, r, 20000);
				memcpy(l0, l, sizeof(l0));
				memcpy(r0, r, sizeof(r0));
				run_block(t, f, c, l, r);
				for (uint32_t i = 0u; i < BLK; i++) {
					const int16_t rw = (f == F_ALK) ? l0[i] : r0[i];

					if (l[i] != l0[i] || r[i] != rw) {
						char what[64];

						snprintf(what, sizeof(what), "fx %u %s: not the input", fx, f_name[f]);
						fail(G_MIX0, what, l[i] != l0[i] ? l[i] : r[i], l[i] != l0[i] ? l0[i] : rw);
					}
				}
			}
		}
	}
}

/* -------------------------------------------------------------- ADV-MIXR */
static void test_mixr(void)
{
	if ((bbdMixGain[0] >> 16) != 0u || (bbdMixGain[127] >> 16) != 32767u)
		fail(G_MIXR, "the wet half's ends", bbdMixGain[0] >> 16, bbdMixGain[127] >> 16);
	for (uint32_t v = 0u; v < 128u; v++) {
		const int32_t want = (int32_t)lrint(32767.0 * (double)v / 127.0);

		if (abs((int32_t)(bbdMixGain[v] >> 16) - want) > 1)
			fail(G_MIXR, "the wet half not linear", bbdMixGain[v] >> 16, want);
	}
	/* the crossfade */
	for (uint32_t k = 0u; k < 200000u; k++) {
		const int32_t x = noise(32767), w = noise(32767), m = (int32_t)(rnd() % 32768u);
		const double ref = (double)x + ((double)w - (double)x) * (double)m / 32768.0;
		const int32_t got = adv_xf(x, w << 1, m);

		if (fabs((double)got - ref) > 1.0)
			fail(G_MIXR, "adv_xf against x + (w - x) m", got, ref);
	}
	/* the ramp: every start to every target, both pass counts (the comb on
	 * the Alkaline: 32 passes; the phaser: 16) */
	for (int k = 0; k < 2; k++) {
		const adv_fx_type_t *t = advFx_type(k ? ADV_FX_PHASER : ADV_FX_COMB);
		const AdvHdr *h = (const AdvHdr *)(const void *)(unit + ADVFX_STATE_OFS);
		const int32_t passes = k ? 16 : 32;
		static const uint8_t starts[] = { 0u, 1u, 37u, 64u, 126u, 127u };

		for (uint32_t si = 0u; si < sizeof(starts); si++)
			for (uint32_t v = 0u; v < 128u; v++) {
				const int32_t mT = (int32_t)(bbdMixGain[v] >> 16);
				int32_t m0;

				t->init(unit, 1u, 0u);
				for (int b = 0; b < 3; b++) {
					adv_fx_ctl_t c = ctl(63u, 63u, starts[si], 220.0f);

					c.form = 1u;
					t->control(unit, &c);
				}
				m0 = h->mEnd;
				for (int b = 0; b < 2; b++) {
					adv_fx_ctl_t c = ctl(63u, 63u, (uint8_t)v, 220.0f);
					int32_t lo, hi;

					c.form = 1u;
					t->control(unit, &c);
					if (h->m0 != ((abs(mT - m0) < passes) ? mT : m0))
						fail(G_MIXR, "the ramp does not start at the last end", h->m0, m0);
					lo = (m0 < mT) ? m0 : mT;
					hi = (m0 < mT) ? mT : m0;
					if (h->mEnd < lo || h->mEnd > hi || h->m0 + h->ms * passes != h->mEnd)
						fail(G_MIXR, "the ramp passes the target", h->mEnd, mT);
					m0 = h->mEnd;
				}
				if (h->mEnd != mT)
					fail(G_MIXR, "the ramp not landed in two blocks", h->mEnd, mT);
			}
	}
}

/* -------------------------------------------------------------- ADV-FOLD */
static double tri(double u)
{
	double m = fmod(u + 3.0, 4.0);

	if (m < 0.0)
		m += 4.0;
	return fabs(m - 2.0) - 1.0;
}

static double sinp(double t)
{
	const double t2 = t * t;

	return t * ((double)ADV_VF_SIN_A1 + t2 * ((double)ADV_VF_SIN_A3 + (double)ADV_VF_SIN_A5 * t2));
}

/* the Drum's law (voiceFold.c) for kind at depth D (input gain in), frq v, on
 * x / 32768; outGain 1 */
static double fold_ref(uint8_t kind, int32_t x, double D, uint32_t v)
{
	const double xn = (double)x / 32768.0;
	double bias = 0.3 * ((double)v - 64.0) / 63.0;

	bias = fmin(fmax(bias, -0.3), 0.3);
	switch (kind) {
	case VOICE_FOLD_TRI:
	case VOICE_FOLD_TRI_INT:
		return (tri(xn * D + bias) - bias) * 32767.0 / (1.0 + fabs(bias));
	case VOICE_FOLD_TRD:
		return tri(xn * D) * 32767.0;
	case VOICE_FOLD_SIN: {
		const double c = sinp(bias);

		return (sinp(tri(xn * D + bias)) - c) * 32767.0 / (1.0 + fabs(c)); }
	case VOICE_FOLD_SND:
		return sinp(tri(xn * D)) * 32767.0;
	case VOICE_FOLD_ASN: {
		const double a = 0.5 * (double)v / 127.0, t = tri(xn * D);

		return (sinp(t) + a * t * t) * 32767.0 / (1.0 + a); }
	case VOICE_FOLD_CHB: {
		const double m = (double)v / 127.0, k = fmin(D / 8.0, 1.0), u = xn * k;

		return ((1.0 + 2.0 * m) * u - 4.0 * m * u * u * u) * 32767.0 / ((1.0 + 2.0 * m) * k); }
	case VOICE_FOLD_FD2:
	default: {
		const double r = floor((1.0 + 3.0 * (double)v / 127.0) * 64.0 + 0.5) / 64.0;

		return tri(r * tri(xn * D)) * 32767.0; }
	}
}

static uint8_t fold_fallback(uint8_t kind)
{
	return (kind == VOICE_FOLD_SIN || kind == VOICE_FOLD_ASN) ? VOICE_FOLD_TRI
	     : (kind == VOICE_FOLD_SND) ? VOICE_FOLD_TRD
	     : (kind == VOICE_FOLD_FD2) ? VOICE_FOLD_TRI_INT : kind;
}

static void test_fold(void)
{
	const AdvFold *s = ADV_STATE(AdvFold, unit);

	for (uint8_t kind = 0u; kind < VOICE_FOLD_COUNT; kind++) {
		const adv_fx_type_t *t = advFx_type((uint8_t)(ADV_FX_FOLD_TRI + kind));

		for (int f = 0; f < F_N; f++) {
			const uint8_t now = (f == F_COL) ? fold_fallback(kind) : kind;
			const double gain = (f == F_ALK) ? 5.0 : 1.0;
			const int decay = (now == VOICE_FOLD_TRD || now == VOICE_FOLD_SND);

			for (uint32_t dpt = 0u; dpt < 128u; dpt += 9u)
				for (uint32_t v = 0u; v < 128u; v += 11u) {
					const double span = (now == VOICE_FOLD_TRI_INT) ? 15.0 : 7.0;
					const double vol = (double)dpt / 127.0;
					double e = 1.0;

					init_form(t, f, 0u);
					for (uint32_t b = 0u; b < 4u; b++) {
						int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
						adv_fx_ctl_t c = ctl((uint8_t)dpt, (uint8_t)v, 127u, 0.0f);
						double d1, D;

						c.trig = (uint8_t)(b == 0u);
						fill_in(f, l, r, 32767);
						if (b == 3u) {
							l[0] = 0;
							r[0] = 0;
						}
						memcpy(l0, l, sizeof(l0));
						memcpy(r0, r, sizeof(r0));
						run_block(t, f, c, l, r);
						if (s->now != now)
							fail(G_FOLD, "the kind run", s->now, now);
						d1 = 1.0 + span * vol * vol;
						if (decay) {
							e = fmax(e - (double)voiceFold_decayStep[v], 0.0);
							if (fabs((double)s->e - e) > 1e-5)
								fail(G_FOLD, "the decay envelope", s->e, e);
							d1 = 1.0 + (d1 - 1.0) * e * e;
						}
						D = fmin(d1 * gain, 128.0);
						if (fabs((double)s->dEnd - D) > 1e-5 * D)
							fail(G_FOLD, "the depth x input gain", s->dEnd, D);
						if (b < 2u)
							continue;     /* the depth and the mix settle */
						for (uint32_t i = 0u; i < BLK; i++) {
							const double Di = (double)(s->d0 + s->dStep * (int32_t)i) / 8388608.0;
							const int32_t xr = (f == F_ALK) ? l0[i] : r0[i];
							double rl = fold_ref(now, l0[i], Di, v);
							double rr = fold_ref(now, xr, Di, v);

							/* the mix at 127 keeps 1 / 32,768 of the dry */
							rl += ((double)l0[i] - rl) / 32768.0;
							rr += ((double)xr - rr) / 32768.0;
							if (fabs((double)l[i] - rl) > 2.5 || fabs((double)r[i] - rr) > 2.5) {
								char what[64];

								snprintf(what, sizeof(what), "kind %u %s dpt %u frq %u: the Drum's law",
								         kind, f_name[f], dpt, v);
								fail(G_FOLD, what, fabs((double)l[i] - rl) > 2.5 ? l[i] : r[i],
								     fabs((double)l[i] - rl) > 2.5 ? rl : rr);
							}
						}
						if (b == 3u && (l[0] != 0 || r[0] != 0))
							fail(G_FOLD, "silence does not fold to 0", l[0], r[0]);
					}
				}
		}
	}
	/* the bias ramps: Tri, dpt 127, a constant in (2,500 on the Alkaline's
	 * x5 gain, 3,000 on the Colloid's x1: each folds to a different value at
	 * the two ends), frq 0 then 127 */
	for (int f = 0; f < F_N; f++) {
		const adv_fx_type_t *t = advFx_type(ADV_FX_FOLD_TRI);
		int32_t last = 0, big = 0;

		init_form(t, f, 0u);
		for (uint32_t b = 0u; b < 8u; b++) {
			int16_t l[BLK], r[BLK];

			for (uint32_t i = 0u; i < BLK; i++)
				l[i] = r[i] = (f == F_ALK) ? 2500 : 3000;
			run_block(t, f, ctl(127u, (b < 4u) ? 0u : 127u, 127u, 0.0f), l, r);
			for (uint32_t i = 0u; i < BLK; i++) {
				if (b >= 2u && abs(l[i] - last) > big)
					big = abs(l[i] - last);
				last = l[i];
			}
		}
		if (big > 1200)
			fail(G_FOLD, "a frq jump steps the output (the bias not ramped)", big, 1200);
	}
	/* the Colloid's stereo fallbacks are the triangle rows exactly; its mono
	 * route runs the kernels */
	for (int f = F_COL; f <= F_COLM; f++)
		for (uint8_t kind = 0u; kind < VOICE_FOLD_COUNT; kind++) {
			const uint8_t fb = fold_fallback(kind);
			int16_t la[BLK], ra[BLK], lb[BLK], rb[BLK];
			uint32_t diff = 0u;

			if (fb == kind)
				continue;
			for (int k = 0; k < 2; k++) {
				const adv_fx_type_t *t = advFx_type((uint8_t)(ADV_FX_FOLD_TRI + (k ? fb : kind)));

				rng = 777u;
				init_form(t, f, 0u);
				for (uint32_t b = 0u; b < 3u; b++) {
					adv_fx_ctl_t c = ctl(127u, 40u, 127u, 0.0f);

					c.trig = (uint8_t)(b == 0u);
					fill_in(f, k ? lb : la, k ? rb : ra, 32767);
					run_block(t, f, c, k ? lb : la, k ? rb : ra);
				}
			}
			for (uint32_t i = 0u; i < BLK; i++)
				diff += (la[i] != lb[i]) + (ra[i] != rb[i]);
			if (f == F_COL && diff)
				fail(G_FOLD, "clx: a fallback is not its triangle row", kind, diff);
			if (f == F_COLM && !diff)
				fail(G_FOLD, "clx-m: the row plays its fallback", kind, fb);
		}
}

/* --------------------------------------------------------------- ADV-PHS */
/* |H| at 1,200 log frequencies, 30 Hz .. 10 kHz, of a 16,384-sample impulse
 * response y */
#define PHS_NF 1200u
static void phs_response(const double *y, uint32_t n, double *mag)
{
	for (uint32_t k = 0u; k < PHS_NF; k++) {
		const double f = 30.0 * pow(10000.0 / 30.0, (double)k / (double)(PHS_NF - 1u));
		const double w = 2.0 * M_PI * f / (double)REAL_FS;
		double re = 0.0, im = 0.0;

		for (uint32_t i = 0u; i < n; i++) {
			re += y[i] * cos(w * (double)i);
			im -= y[i] * sin(w * (double)i);
		}
		mag[k] = sqrt(re * re + im * im);
	}
}

/* the notches: local minima with a prominence of 6 dB at least (each side
 * walked out to the first lower point, or the band's end; the lower of the
 * two sides' highest points over the minimum) */
static uint32_t phs_notches(const double *mag, double *contrast)
{
	uint32_t n = 0u;
	double mx = 0.0, mn = 1e30;

	for (uint32_t k = 0u; k < PHS_NF; k++) {
		mx = fmax(mx, mag[k]);
		mn = fmin(mn, mag[k]);
	}
	*contrast = 20.0 * log10(mx / mn);
	for (uint32_t k = 1u; k + 1u < PHS_NF; k++) {
		double left = 0.0, right = 0.0;

		if (!(mag[k] < mag[k - 1u] && mag[k] <= mag[k + 1u]))
			continue;
		for (uint32_t j = k; j-- > 0u && mag[j] >= mag[k]; )
			left = fmax(left, mag[j]);
		for (uint32_t j = k + 1u; j < PHS_NF && mag[j] >= mag[k]; j++)
			right = fmax(right, mag[j]);
		if (20.0 * log10(fmin(left, right) / mag[k]) >= 6.0)
			n++;
	}
	return n;
}

static void test_phs(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_PHASER);
	const AdvPhs *s = ADV_STATE(AdvPhs, unit);
	const double fsp = 0.5 * (double)REAL_FS;

	/* the rate law */
	{
		const struct { uint8_t r; float hz; double want; } cases[] = {
			{ 2u, 220.0f, 0.05 }, { 63u, 220.0f, 20.0 }, { 33u, 220.0f, 0.05 * pow(400.0, 31.0 / 61.0) },
			{ 96u, 220.0f, 220.0 }, { 108u, 220.0f, 440.0 }, { 127u, 220.0f, 220.0 * pow(2.0, 31.0 / 12.0) },
			{ 64u, 220.0f, 220.0 * pow(2.0, -32.0 / 12.0) },
			{ 127u, 8000.0f, 0.25 * (double)REAL_FS },
		};

		for (uint32_t k = 0u; k < sizeof(cases) / sizeof(cases[0]); k++) {
			adv_fx_ctl_t c = ctl(100u, cases[k].r, 127u, cases[k].hz);
			const double want = fmin(cases[k].want, 0.25 * (double)REAL_FS);
			double got;

			t->init(unit, 1u, 0u);
			c.form = 1u;
			t->control(unit, &c);
			got = (double)s->inc * fsp / 4294967296.0;
			if (fabs(got / want - 1.0) > 2e-3)
				fail(G_PHS, "the rate law (Hz)", got, want);
		}
		/* the Colloid's tuned rate: the note formula, A4 at the fine centre */
		{
			adv_fx_ctl_t c = ctl(100u, 96u, 127u, 0.0f);
			const double want = 440.0 * (double)midiPitch_detune(63u);
			double got;

			t->init(unit, 0u, 0u);
			t->control(unit, &c);
			got = (double)s->inc * fsp / 4294967296.0;
			if (fabs(got / want - 1.0) > 2e-3)
				fail(G_PHS, "the Colloid's tuned rate (Hz)", got, want);
		}
	}
	/* hold and reset */
	{
		int16_t l[BLK], r[BLK];
		uint32_t ph;

		t->init(unit, 1u, 0u);
		for (uint32_t b = 0u; b < 50u; b++) {
			fill_in(F_ALK, l, r, 8000);
			run_block(t, F_ALK, ctl(100u, 50u, 127u, 220.0f), l, r);
		}
		ph = s->ph;
		if (ph == 0u)
			fail(G_PHS, "the LFO did not move", ph, 0);
		for (uint32_t b = 0u; b < 20u; b++) {
			fill_in(F_ALK, l, r, 8000);
			run_block(t, F_ALK, ctl(100u, 1u, 127u, 220.0f), l, r);
			if (s->ph != ph || s->inc != 0u)
				fail(G_PHS, "rte 1 does not hold the phase", s->ph, ph);
		}
		for (uint32_t b = 0u; b < 20u; b++) {
			fill_in(F_ALK, l, r, 8000);
			run_block(t, F_ALK, ctl(100u, 0u, 127u, 220.0f), l, r);
			if (s->ph != 0u || s->inc != 0u)
				fail(G_PHS, "rte 0 does not hold the phase at 0", s->ph, 0);
		}
	}
	/* depth, sides and the tap blend */
	{
		static const uint8_t dpts[] = { 0u, 20u, 62u, 63u, 64u, 100u, 127u };
		uint8_t side = 0u;

		t->init(unit, 1u, 63u);
		for (uint32_t k = 0u; k < sizeof(dpts); k++) {
			const int32_t d = (int32_t)dpts[k] - 63;
			const double mag = fmin(fabs((double)d), 63.0) / 63.0;
			const double lo = 64.0 - 63.0 * mag, hi = 64.0 + 63.0 * mag;
			const uint32_t li = (uint32_t)lo, hii = (uint32_t)hi;
			const double aLo = advPhsA[li] + (lo - li) * (advPhsA[li < 127u ? li + 1u : 127u] - advPhsA[li]);
			const double aHi = advPhsA[hii] + (hi - hii) * (advPhsA[hii < 127u ? hii + 1u : 127u] - advPhsA[hii]);
			adv_fx_ctl_t c = ctl(dpts[k], 40u, 127u, 220.0f);

			c.form = 1u;
			if (d > 0)
				side = 1u;
			else if (d < 0)
				side = 0u;
			t->control(unit, &c);
			if (fabs(s->aLo - aLo) > 1e-6 || fabs(s->aSpanS * 2147483648.0 - (aHi - aLo)) > 1e-5)
				fail(G_PHS, "the sweep's ends", s->aLo, aLo);
			if (s->side != side || s->blEnd != (float)side)
				fail(G_PHS, "the side", s->side, side);
			if (fabsf(s->bl0 + s->dbl * (float)(BLK / 2u) - s->blEnd) > 1e-6f)
				fail(G_PHS, "the tap blend does not land in a block", s->bl0 + s->dbl * 16.0f, s->blEnd);
		}
	}
	/* the notches: the sweep stopped (rte 0, dpt 63 after a side's choice:
	 * the static coefficient at advPhsA[64], 813 Hz), mix 127, an impulse */
	{
		static double y[16384], mag[PHS_NF];

		for (int f = 0; f < F_N; f++)
			for (int side = 0; side < 2; side++) {
				const uint32_t want = (f == F_COL) ? (side ? 3u : 2u) : (side ? 4u : 2u);
				double contrast;
				uint32_t got;

				init_form(t, f, 0u);
				for (uint32_t b = 0u; b < 4u; b++) {
					int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

					run_block(t, f, ctl(side ? 127u : 0u, 0u, 127u, 220.0f), l, r);
					run_block(t, f, ctl(63u, 0u, 127u, 220.0f), l, r);
				}
				for (uint32_t b = 0u; b < 16384u / BLK; b++) {
					int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

					if (b == 0u) {
						l[0] = 16000;
						r[0] = (f == F_ALK) ? 0 : 16000;
					}
					run_block(t, f, ctl(63u, 0u, 127u, 220.0f), l, r);
					for (uint32_t i = 0u; i < BLK; i++) {
						y[b * BLK + i] = (double)l[i];
						if (f != F_ALK && l[i] != r[i])
							fail(G_PHS, "L and R differ for the same input (same sign)", l[i], r[i]);
					}
				}
				phs_response(y, 16384u, mag);
				got = phs_notches(mag, &contrast);
				printf("  phs %s %s chain: %u notches, contrast %.1f dB\n", f_name[f],
				       side ? "larger" : "smaller", got, contrast);
				if (got != want)
					fail(G_PHS, "the notch count (stages / 2)", got, want);
				if (contrast < 18.0)
					fail(G_PHS, "the peak-to-notch contrast (dB)", contrast, 18.0);
			}
	}
}

/* --------------------------------------------------------------- ADV-CMB */
static double cmb_y[BLK * 2048u];

/* the centroid of |y| over [c - 8, c + 8] */
static double centroid(uint32_t c)
{
	double num = 0.0, den = 0.0;

	for (uint32_t i = c - 8u; i <= c + 8u; i++) {
		num += (double)i * fabs(cmb_y[i]);
		den += fabs(cmb_y[i]);
	}
	return num / den;
}

/* the argmax of |y| in [lo, hi) */
static uint32_t peak_at(uint32_t lo, uint32_t hi)
{
	uint32_t at = lo;

	for (uint32_t i = lo; i < hi; i++)
		if (fabs(cmb_y[i]) > fabs(cmb_y[at]))
			at = i;
	return at;
}

/* an impulse into the comb (both sides); y the L output, sample 0 removed
 * (the impulse's own dry); doneAt the first block tailDone() is 1 */
static void cmb_run(int f, float hz, uint16_t midiFreq, uint8_t rte, uint8_t dpt,
                    uint32_t *doneAt)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_COMB);
	adv_fx_ctl_t c = ctl(dpt, rte, 127u, hz);

	c.midiFreq = midiFreq;
	init_form(t, f, 0u);
	for (uint32_t b = 0u; b < 3u; b++) {
		int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

		run_block(t, f, c, l, r);   /* the pitch lands, the mix and feedback settle */
	}
	*doneAt = 0u;
	for (uint32_t b = 0u; b < 2048u; b++) {
		int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

		if (b == 0u) {
			l[0] = 16000;
			r[0] = 16000;
		}
		c.quiet = (uint8_t)(b > 0u);
		run_block(t, f, c, l, r);
		if (b > 0u && !*doneAt && t->tailDone(unit))
			*doneAt = b;
		for (uint32_t i = 0u; i < BLK; i++)
			cmb_y[b * BLK + i] = (b == 0u && i == 0u) ? 0.0 : (double)l[i];
	}
}

/* the loop's period: echo 1 to echo 2, centroids */
static double cmb_period(double T)
{
	const uint32_t p1 = peak_at(9u, (uint32_t)(1.5 * T) + 2u);
	const double c1 = centroid(p1);
	const uint32_t p2 = peak_at((uint32_t)(c1 + 0.5 * T), (uint32_t)(c1 + 1.5 * T));

	return centroid(p2) - c1;
}

static void test_cmb(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_COMB);
	const AdvCmb *s = ADV_STATE(AdvCmb, unit);
	uint32_t doneAt;
	const double T441 = (double)REAL_FS / 441.0;
	double got;

	cmb_run(F_ALK, 441.0f, 0u, 63u, 127u, &doneAt);
	got = cmb_period(T441);
	if (fabs(got - T441) > 0.05)
		fail(G_CMB, "Alkaline period at fs / 441", got, T441);
	cmb_run(F_ALK, 441.0f, 0u, 75u, 127u, &doneAt);
	got = cmb_period(T441 / 2.0);
	if (fabs(got - T441 / 2.0) > 0.05)
		fail(G_CMB, "Alkaline tun 75: period T / 2 (+12)", got, T441 / 2.0);
	cmb_run(F_ALK, 441.0f, 0u, 87u, 127u, &doneAt);
	got = cmb_period(T441 / 4.0);
	if (fabs(got - T441 / 4.0) > 0.05)
		fail(G_CMB, "Alkaline tun 87: period T / 4 (+24)", got, T441 / 4.0);
	/* the note formula: A4 (note 63 + coarse 69 - 63) at the fine centre */
	for (int f = F_COL; f <= F_COLM; f++) {
		const double T = (double)REAL_FS / (440.0 * (double)midiPitch_detune(63u));

		cmb_run(f, 0.0f, (uint16_t)((69u << 8) | 63u), 63u, 127u, &doneAt);
		got = cmb_period(T);
		if (fabs(got - T) > 0.25)
			fail(G_CMB, "Colloid period at fs / f(note)", got, T);
	}
	/* the glide: an octave step; log2 f moves (1 - keep) of the distance a
	 * block; the feedback ramps and lands */
	{
		const double keep = 0.964384;
		double lg;

		t->init(unit, 1u, 0u);
		for (uint32_t b = 0u; b < 3u; b++) {
			adv_fx_ctl_t c = ctl(63u, 63u, 127u, 441.0f);

			c.form = 1u;
			t->control(unit, &c);
		}
		lg = log2(441.0);
		if (fabs(s->lgF - lg) > 1e-4)
			fail(G_CMB, "the first block lands", s->lgF, lg);
		for (uint32_t b = 1u; b <= 200u; b++) {
			adv_fx_ctl_t c = ctl(127u, 75u, 127u, 441.0f);
			const int32_t fbT = (int32_t)(fmin(64.0 * 0.98 / 64.0, 0.98) * 32767.0);

			c.form = 1u;
			t->control(unit, &c);
			lg = log2(882.0) + (lg - log2(882.0)) * keep;
			if (fabs(s->lgF - lg) > 2e-4)
				fail(G_CMB, "the pitch glide", s->lgF, lg);
			if (b >= 2u && s->fbEnd != fbT)
				fail(G_CMB, "the feedback not landed in two blocks", s->fbEnd, fbT);
			if (b == 1u && s->fb0 != 0)
				fail(G_CMB, "the feedback ramp not from the last end", s->fb0, 0);
		}
	}
	/* the tail (fbk 110: fb 0.72, T60 about 263 blocks at 110 Hz) */
	cmb_run(F_ALK, 110.0f, 0u, 63u, 110u, &doneAt);
	{
		const uint16_t tail = s->h.tail;
		const double first = fabs(cmb_y[peak_at(9u, 600u)]);
		double rest = 0.0;

		if (!doneAt || doneAt + 1u < tail)
			fail(G_CMB, "tailDone before the tail", doneAt, tail);
		for (uint32_t i = doneAt * BLK; i < doneAt * BLK + 4096u && i < BLK * 2048u; i++)
			rest = fmax(rest, fabs(cmb_y[i]));
		if (rest > 1e-3 * first)
			fail(G_CMB, "level left at tailDone above -60 dB", 20.0 * log10(rest / first), -60.0);
	}
}

/* -------------------------------------------------------------- ADV-TUNE */
/* the resonance nearest f: a Goertzel scan over f +- 5 % in 0.05 % steps,
 * then a parabola through the best three */
static double res_peak(const double *x, uint32_t n, double f)
{
	const double step = f * 0.0005;
	double bf = f, ba = 0.0;

	for (double g = f * 0.95; g <= f * 1.05; g += step) {
		const double a = tone_amp(x, n, g);

		if (a > ba) {
			ba = a;
			bf = g;
		}
	}
	{
		const double am = tone_amp(x, n, bf - step), ap = tone_amp(x, n, bf + step);
		const double den = am - 2.0 * ba + ap;

		return bf + ((den != 0.0) ? 0.5 * (am - ap) / den * step : 0.0);
	}
}

static void test_tune(void)
{
	static double y[32768];
	static const double fs[] = { 41.2, 55.0, 110.0, 220.0, 440.0, 880.0, 1760.0, 2637.0, 3520.0 };
	const adv_fx_type_t *t = advFx_type(ADV_FX_COMB);

	for (int f = F_ALK; f <= F_COL; f++)
		for (uint32_t k = 0u; k < sizeof(fs) / sizeof(fs[0]); k++) {
			const adv_fx_ctl_t c = ctl(127u, 63u, 127u, (float)fs[k]);

			init_form(t, f, 0u);
			for (uint32_t b = 0u; b < 3u; b++) {
				int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

				run_block(t, f, c, l, r);
			}
			for (uint32_t b = 0u; b < 32768u / BLK; b++) {
				int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

				if (b == 0u) {
					l[0] = 16000;
					r[0] = 16000;
				}
				run_block(t, f, c, l, r);
				for (uint32_t i = 0u; i < BLK; i++)
					y[b * BLK + i] = (b == 0u && i == 0u) ? 0.0 : (double)l[i];
			}
			{
				const double cents = 1200.0 * log2(res_peak(y, 32768u, fs[k]) / fs[k]);

				if (fabs(cents) > 3.0)
					fail(G_TUNE, (f == F_ALK) ? "full rate: resonance off f (cents)"
					                          : "half rate: resonance off f (cents)", cents, fs[k]);
			}
		}
}

/* --------------------------------------------------------------- ADV-OCT */
/* the band energy of x over [fa, fb] (2.5 Hz steps) */
static double band_energy(const double *x, uint32_t n, double fa, double fb)
{
	double e = 0.0;

	for (double f = fa; f <= fb; f += 2.5) {
		const double a = tone_amp(x, n, f);

		e += a * a;
	}
	return e;
}

/* head 1's read position moves r ring samples per ring sample, away from a
 * splice */
static double head_rate(int32_t dph)
{
	const uint32_t wq = ADV_OCT_W << 16;
	uint32_t p = 0x40000000u;
	const double d0 = (double)(((uint64_t)p * wq) >> 32) / 65536.0;

	p += (uint32_t)dph;
	return 1.0 - ((double)(((uint64_t)p * wq) >> 32) / 65536.0 - d0);
}

static void test_oct(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
	const AdvOct *s = ADV_STATE(AdvOct, unit);
	static double out[BLK * 256u];
	const double f0 = 220.0;

	/* the head's rate after the first block (which lands) */
	for (int st = -24; st <= 64; st += (st < 24) ? 1 : 8)
		for (int dc = -63; dc <= 64; dc += 127) {
			const double r = pow(2.0, ((double)st + 0.01 * (double)dc) / 12.0);
			adv_fx_ctl_t c = ctl((uint8_t)(63 + st), (uint8_t)(63 + dc), 127u, 0.0f);

			t->init(unit, 1u, 0u);
			c.form = 1u;
			t->control(unit, &c);
			if (fabs(head_rate(s->dph) - r) > 1e-3 * fmax(r, 1.0))
				fail(G_OCT, "head rate", head_rate(s->dph), r);
		}
	/* the shifted band and no splice click, every form */
	{
		static const int stops[] = { -24, -12, -5, 7, 12, 19, 24 };

		for (int f = 0; f < F_N; f++)
			for (uint32_t k = 0u; k < sizeof(stops) / sizeof(stops[0]); k++) {
				const double r = pow(2.0, (double)stops[k] / 12.0);
				const adv_fx_ctl_t c = ctl((uint8_t)(63 + stops[k]), 63u, 127u, 0.0f);
				uint32_t n = 0u;
				double ph = 0.0;

				init_form(t, f, 0u);
				for (uint32_t b = 0u; b < 320u; b++) {
					int16_t l[BLK], r2[BLK];

					for (uint32_t i = 0u; i < BLK; i++) {
						l[i] = (int16_t)lrint(8000.0 * sin(ph));
						ph += 2.0 * M_PI * f0 / (double)REAL_FS;
						r2[i] = (f == F_ALK) ? 0 : l[i];
					}
					run_block(t, f, c, l, r2);
					if (b >= 64u)
						for (uint32_t i = 0u; i < BLK; i++)
							out[n++] = (double)l[i];
				}
				/* the output's energy sits nearer f0 r than f0: the
				 * half-bands either side of the midpoint, 15 dB apart at
				 * least */
				{
					const double fe = f0 * r, h = 0.5 * fabs(fe - f0);
					const double eS = band_energy(out, n, fe - h, fe + h);
					const double eD = band_energy(out, n, f0 - h, f0 + h);

					if (eS < 31.6 * eD)
						fail(G_OCT, "the shifted band not 15 dB over the input's",
						     10.0 * log10(eS / (eD + 1e-9)), stops[k]);
				}
				/* no splice click: the largest step is within 1.5 x a clean
				 * 8,000 sine's at f0 r, + 100 */
				{
					const double lim = 1.5 * 8000.0 * 2.0 * M_PI * f0 * r / (double)REAL_FS + 100.0;
					double big = 0.0;

					for (uint32_t i = 1u; i < n; i++)
						big = fmax(big, fabs(out[i] - out[i - 1u]));
					if (big > lim)
						fail(G_OCT, "a step above a clean sine's (a splice click)", big, lim);
				}
			}
	}
}

/* -------------------------------------------------------------- ADV-SLEW */
static void test_slew(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
	const AdvOct *s = ADV_STATE(AdvOct, unit);

	/* the Alkaline: exponential at its slide's keep */
	{
		double lg = 0.0;

		t->init(unit, 1u, 0u);
		{
			adv_fx_ctl_t c = ctl(63u, 63u, 127u, 0.0f);

			c.form = 1u;
			t->control(unit, &c);
		}
		if (s->lg != 0.0f)
			fail(G_SLEW, "alx: the first block lands", s->lg, 0.0);
		for (uint32_t b = 0u; b < 300u; b++) {
			adv_fx_ctl_t c = ctl(75u, 13u, 127u, 0.0f);   /* +12 st, -50 cents */
			const double lgT = (12.0 - 0.5) / 12.0;

			c.form = 1u;
			c.slew = 0u;     /* the Alkaline ignores it */
			t->control(unit, &c);
			lg = lgT + (lg - lgT) * 0.967561;
			if (fabs(s->lg - lg) > 1e-5)
				fail(G_SLEW, "alx: the slide glide", s->lg, lg);
		}
	}
	/* the Colloid: its slw law, constant octaves a block */
	{
		static const uint8_t slws[] = { 0u, 1u, 30u, 64u, 127u };

		for (uint32_t k = 0u; k < sizeof(slws); k++) {
			const double step = (slws[k] == 0u) ? 1e9
			    : (32.0 / (double)REAL_FS / 0.001) * pow(2.0, -13.2877124 * (double)(slws[k] - 1u) / 126.0);
			double lg = 0.0;

			t->init(unit, 0u, 0u);
			{
				adv_fx_ctl_t c = ctl(63u, 63u, 127u, 0.0f);

				c.slew = slws[k];
				t->control(unit, &c);
			}
			for (uint32_t b = 0u; b < 400u; b++) {
				adv_fx_ctl_t c = ctl((b < 200u) ? 39u : 70u, 63u, 127u, 0.0f);   /* -24, then +7 */
				const double lgT = ((b < 200u) ? -24.0 : 7.0) / 12.0;
				const double dl = lgT - lg;

				c.slew = slws[k];
				t->control(unit, &c);
				lg = (fabs(dl) <= step) ? lgT : lg + ((dl > 0.0) ? step : -step);
				if (fabs(s->lg - lg) > 1e-5)
					fail(G_SLEW, "clx: the slw glide", s->lg, lg);
			}
		}
	}
}

/* ------------------------------------------------------------- ADV-ROUTE */
static void test_route(void)
{
	for (uint8_t fx = ADV_FX_PHASER; fx < ADV_FX_COUNT; fx++) {
		const adv_fx_type_t *t = advFx_type(fx);
		const int same = (fx == ADV_FX_PHASER || fx == ADV_FX_OCTAVE);
		static int16_t ya[BLK * 64u], yb[BLK * 64u];

		for (int k = 0; k < 2; k++) {
			const int f = k ? F_COLM : F_ALK;

			rng = 4242u;
			init_form(t, f, 0u);
			for (uint32_t b = 0u; b < 64u; b++) {
				int16_t l[BLK], r[BLK];
				adv_fx_ctl_t c = ctl(100u, 70u, 100u, 0.0f);

				c.trig = (uint8_t)(b == 0u);
				fill_in(F_COLM, l, r, 12000);
				run_block(t, f, c, l, r);
				for (uint32_t i = 0u; i < BLK; i++) {
					(k ? yb : ya)[b * BLK + i] = l[i];
					if (l[i] != r[i]) {
						fail(G_ROUTE, k ? "clx-m: L and R differ" : "alx: L and R differ", fx, i);
						break;
					}
				}
			}
		}
		if (same && memcmp(ya, yb, sizeof(ya)) != 0)
			fail(G_ROUTE, "clx-m is not the Alkaline's form", fx, 0);
	}
}

/* -------------------------------------------------------------- ADV-INIT */
static void test_init(void)
{
	for (uint8_t fx = ADV_FX_PHASER; fx < ADV_FX_COUNT; fx++) {
		const adv_fx_type_t *t = advFx_type(fx);

		for (int f = 0; f < F_N; f++) {
			int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];

			memset(unit, 0x5A, sizeof(unit));
			init_form(t, f, 70u);
			for (uint32_t i = 0u; i < ADVFX_STATE_OFS; i++)
				if (unit[i] != 0)
					fail(G_INIT, "ring not cleared", i, unit[i]);
			fill_in(f, l, r, 20000);
			memcpy(l0, l, sizeof(l0));
			memcpy(r0, r, sizeof(r0));
			if (f == F_ALK)
				t->renderMono(unit, l, r);
			else
				t->renderStereo(unit, l, r, BBD_SRC_LR);
			for (uint32_t i = 0u; i < BLK; i++)
				if (l[i] != l0[i] || r[i] != ((f == F_ALK) ? l0[i] : r0[i])) {
					fail(G_INIT, "first block (no control) not dry", fx, i);
					break;
				}
			if (t->tailDone(unit))
				fail(G_INIT, "tailDone at init", fx, 1);
		}
	}
}

/* -------------------------------------------------------------- ADV-TEXT */
static void expect_text(uint8_t fx, uint8_t row, uint8_t v, const char *want)
{
	char out[4] = { 0 };

	if (!advFx_type(fx)->valueText3 || !advFx_type(fx)->valueText3(row, v, out) ||
	    memcmp(out, want, 3) != 0) {
		printf("  ADV-TEXT FAIL: fx %u row %u value %u: \"%.3s\" want \"%s\"\n",
		       fx, row, v, out, want);
		g_fail[G_TEXT]++;
	}
}

static void expect_name(uint8_t fx, uint8_t row, const char *l3, const char *l8)
{
	const adv_fx_type_t *t = advFx_type(fx);

	if (!t->label3[row] || strcmp(t->label3[row], l3) || !t->label8[row] || strcmp(t->label8[row], l8)) {
		printf("  ADV-TEXT FAIL: fx %u row %u names \"%s\" / \"%s\" want \"%s\" / \"%s\"\n", fx, row,
		       t->label3[row] ? t->label3[row] : "(null)", t->label8[row] ? t->label8[row] : "(null)",
		       l3, l8);
		g_fail[G_TEXT]++;
	}
}

static void test_text(void)
{
	static const char *frq8[VOICE_FOLD_COUNT] = { "Bias", "Decay", "Bias", "Decay", "Asymmtry",
	                                               "Harmonic", "Bias", "Ratio" };

	expect_text(ADV_FX_PHASER, ADVFX_ROW_DPT, 63u, "  0");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_DPT, 0u, "-63");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_DPT, 127u, "+64");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 0u, "rst");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 1u, "hld");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 2u, "  2");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 63u, " 63");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 64u, "-32");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 96u, "  0");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 101u, " +5");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 127u, "+31");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_MIX, 100u, "100");
	expect_text(ADV_FX_COMB, ADVFX_ROW_DPT, 63u, "  0");
	expect_text(ADV_FX_COMB, ADVFX_ROW_DPT, 0u, "-63");
	expect_text(ADV_FX_COMB, ADVFX_ROW_DPT, 127u, "+64");
	expect_text(ADV_FX_COMB, ADVFX_ROW_RTE, 63u, "  0");
	expect_text(ADV_FX_COMB, ADVFX_ROW_RTE, 75u, "+12");
	expect_text(ADV_FX_COMB, ADVFX_ROW_RTE, 0u, "-63");
	expect_text(ADV_FX_COMB, ADVFX_ROW_MIX, 7u, "  7");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 51u, "-12");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 70u, " +7");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 127u, "+64");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 0u, "-63");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 58u, " -5");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_MIX, 127u, "127");
	expect_name(ADV_FX_PHASER, ADVFX_ROW_MIX, "mix", "Mix");
	expect_name(ADV_FX_COMB, ADVFX_ROW_RTE, "tun", "Tuning");
	expect_name(ADV_FX_COMB, ADVFX_ROW_MIX, "mix", "Mix");
	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_DPT, "int", "Interval");
	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_RTE, "dtn", "Detune");
	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_MIX, "mix", "Mix");
	for (uint8_t k = 0u; k < VOICE_FOLD_COUNT; k++) {
		const uint8_t fx = (uint8_t)(ADV_FX_FOLD_TRI + k);

		expect_name(fx, ADVFX_ROW_DPT, "vol", "Depth");
		expect_name(fx, ADVFX_ROW_RTE, "frq", frq8[k]);
		expect_name(fx, ADVFX_ROW_MIX, "mix", "Mix");
		expect_text(fx, ADVFX_ROW_DPT, 127u, "127");
		expect_text(fx, ADVFX_ROW_RTE, 0u, "  0");
		expect_text(fx, ADVFX_ROW_MIX, 64u, " 64");
	}
}

int main(void)
{
	test_mix0();
	test_mixr();
	test_fold();
	test_phs();
	test_cmb();
	test_tune();
	test_oct();
	test_slew();
	test_route();
	test_init();
	test_text();
	for (int g = 0; g < G_N; g++)
		printf("advfx %s failures: %u\n", g_name[g], g_fail[g]);
	return 0;
}
```

### C17 — `tools/dsp_test/Makefile`, modify

**What:**
- The `fader` target (C2).
- The `advfx` target:
  - takes the `VOICE_FOLD_*` ids by grep and `voiceFoldTables.c` by extraction, so `AdvFx.c`
    builds on the host without the Drum's types;
  - runs nine breaks, each of which must fail its own law: `fold`, `cmb`, `oct`, `dir`, `phs`,
    `slew`, `mixr`, `glide`, `bias`.

  Each break's sed is checked to have applied.

```diff
diff --git a/tools/dsp_test/Makefile b/tools/dsp_test/Makefile
index c20f3a8b..148d87ab 100644
--- a/tools/dsp_test/Makefile
+++ b/tools/dsp_test/Makefile
@@ -79,7 +79,7 @@ GEN_HOST_INC := -I. -I$(GEN) -I$(ROOT) -I$(ROOT)/Core \
         tetrakt tetrakt_tables tetrakt_cpu_check katran katran_tables katran_cpu_check \
         drum \
         distortion dist_makeup_table scene_identity pat4_trackhdr liverec_hold chorus chorus_tables voice_space \
-        advfx advfx_tables advfx_cpu_check \
+        advfx advfx_tables advfx_cpu_check fader \
         seq_scenemask im_typeguard scene_targets scene_gen scene_replaced gen_engine menu_genfield \
         gen_arp host_metadata storage_family library_init
 all: oscillator modulation voice_control vc_strip sequencer seq_steplen seq_conditions seq_tempo seq_rollclass instrument_manager im_trigger samples \
@@ -89,7 +89,7 @@ all: oscillator modulation voice_control vc_strip sequencer seq_steplen seq_cond
      katran katran_tables \
      drum \
      buscomp scene_identity pat4_trackhdr liverec_hold chorus chorus_tables voice_space \
-     advfx advfx_tables \
+     advfx advfx_tables fader \
      seq_scenemask im_typeguard scene_targets scene_gen scene_replaced gen_engine menu_genfield \
      gen_arp host_metadata storage_family library_init
 
@@ -126,14 +126,39 @@ voice_space: | $(GEN)
 	  echo "voice_space_break_floor: FAILED (a tap below one block not caught)"; exit 1; \
 	else echo "voice_space_break_floor: caught (laws SP-RING / SP-MIN fail as expected)"; fi
 
-# S109 P2: the Advanced effect types fld phs cmb oct (modules/advfx.c, laws
-# ADV-MIX0 .. ADV-TEXT) and four breaks, each must fail its own law:
-#   fld   the fold's DC term dropped (y = a, not a - b)            -> ADV-FLD
+# S109 P3: the mixer's fader / send gains (modules/fader.c, laws FD-PRE and
+# FD-KEEP) on the real mixer_faderGains(), and one break: the PRE send taken
+# from the fader alone again (the pre-S109 P3 law) must fail FD-PRE.
+fader: | $(GEN)
+	$(EX) --src $(ROOT)/Core/DSPAudio/mixer.c --func mixer_faderGains --out $(GEN)/fader_gains.host.c
+	$(HOSTCC) $(HOSTFLAGS) -I. modules/fader.c -o build/fader -lm
+	./build/fader
+	mkdir -p build/break_fader_pre
+	sed 's/((mode == MIXER_FADER_PRE) ? vf : fader)/fader/' \
+	  $(GEN)/fader_gains.host.c > build/break_fader_pre/fader_gains.host.c
+	@! cmp -s $(GEN)/fader_gains.host.c build/break_fader_pre/fader_gains.host.c || { echo "fader_break_pre: sed did not apply"; exit 1; }
+	$(HOSTCC) -Ibuild/break_fader_pre $(HOSTFLAGS) -I. modules/fader.c -o build/fader_break_pre -lm
+	@if ./build/fader_break_pre | grep -q 'FD-PRE  failures: [1-9]'; then \
+	  echo "fader_break_pre: caught (law FD-PRE fails as expected)"; \
+	else echo "fader_break_pre: FAILED"; exit 1; fi
+
+# S109 P2: the Advanced effect types (modules/advfx.c, laws ADV-MIX0 ..
+# ADV-TEXT). S109 P3: phs cmb oct and the Drum's eight fold types, on three
+# forms (alx, clx, clx-m), and nine breaks, each must fail its own law:
+#   fold  the triangle kernel's DC term dropped (- 2^22, not - b)   -> ADV-FOLD
 #   cmb   the comb's read one sample late (posq - 65536 at entry)  -> ADV-CMB
 #   oct   the shifter's crossfade removed (head 1 alone)           -> ADV-OCT
 #   dir   the shifter's direction reversed (dph's sign)            -> ADV-OCT
+#   phs   the tap blend removed (the smaller chain always)         -> ADV-PHS
+#   slew  the Alkaline's interval glide removed (lands at once)    -> ADV-SLEW
+#   mixr  the mix ramp's landing removed (the ends never exact)    -> ADV-MIXR
+#   glide the comb's pitch glide removed (tun lands at once)       -> ADV-CMB
+#   bias  the folds' bias ramp removed (frq lands at once)         -> ADV-FOLD
+ADV_BREAKS := fold cmb oct dir phs slew mixr glide bias
 advfx: | $(GEN)
 	grep -E '^#define ADV_FX_' $(ROOT)/Core/DSP/Instruments/InstrumentManager.h > $(GEN)/advfx_ids.host.h
+	grep -E '^#define VOICE_FOLD_' $(ROOT)/Core/DSPAudio/voiceFold.h > $(GEN)/voicefold_ids.host.h
+	$(EX) --src $(ROOT)/Core/DSPAudio/voiceFoldTables.c --body --out $(GEN)/voiceFoldTables.host.c
 	$(EX) --src $(ROOT)/Core/DSP/Instruments/Alkaline/AlkalineControl.h --body --out $(GEN)/AlkalineControl.host.h
 	$(EX) --src $(ROOT)/Core/MIDI/MidiPitch.h --body --out $(GEN)/MidiPitch.host.h
 	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFx.h --body --out $(GEN)/AdvFx.host.h
@@ -146,36 +171,37 @@ advfx: | $(GEN)
 	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorusTables.c --body --out $(GEN)/BbdChorusTables.host.c
 	$(HOSTCC) $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx -lm
 	./build/advfx
-	mkdir -p build/break_adv_fld build/break_adv_cmb build/break_adv_oct
-	sed 's/const int32_t y = ((f < 0) ? -f : f) - b;/const int32_t y = ((f < 0) ? -f : f);/' \
-	  $(GEN)/AdvFx.host.c > build/break_adv_fld/AdvFx.host.c
-	@! cmp -s $(GEN)/AdvFx.host.c build/break_adv_fld/AdvFx.host.c || { echo "advfx_break_fld: sed did not apply"; exit 1; }
-	$(HOSTCC) -Ibuild/break_adv_fld $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_fld -lm
-	@if ./build/advfx_break_fld | grep -q 'ADV-FLD  failures: [1-9]'; then \
-	  echo "advfx_break_fld: caught (law ADV-FLD fails as expected)"; \
-	else echo "advfx_break_fld: FAILED"; exit 1; fi
+	for b in $(ADV_BREAKS); do mkdir -p build/break_adv_$$b; done
+	sed 's/#define ADV_K_TRI(x_)  adv_smmul(adv_foldAbs(adv_smlawb(d, (uint32_t)(x_), b)) - b, g)/#define ADV_K_TRI(x_)  adv_smmul(adv_foldAbs(adv_smlawb(d, (uint32_t)(x_), b)) - ADV_VF_Q22, g)/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_fold/AdvFx.host.c
 	sed 's/uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq;/uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq - 65536u;/' \
 	  $(GEN)/AdvFx.host.c > build/break_adv_cmb/AdvFx.host.c
 	@test $$(grep -c 's->tq - 65536u;' build/break_adv_cmb/AdvFx.host.c) -eq 2 || { echo "advfx_break_cmb: sed did not apply to both forms"; exit 1; }
-	$(HOSTCC) -Ibuild/break_adv_cmb $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_cmb -lm
-	@if ./build/advfx_break_cmb | grep -q 'ADV-CMB  failures: [1-9]'; then \
-	  echo "advfx_break_cmb: caught (law ADV-CMB fails as expected)"; \
-	else echo "advfx_break_cmb: FAILED"; exit 1; fi
 	sed 's/h1_ + (((h2_ - h1_) \* ((v_ < 0) ? -v_ : v_)) >> 15);/h1_ + 0 * (h2_ + v_);/' \
 	  $(GEN)/AdvFx.host.c > build/break_adv_oct/AdvFx.host.c
-	@! cmp -s $(GEN)/AdvFx.host.c build/break_adv_oct/AdvFx.host.c || { echo "advfx_break_oct: sed did not apply"; exit 1; }
-	$(HOSTCC) -Ibuild/break_adv_oct $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_oct -lm
-	@if ./build/advfx_break_oct | grep -q 'ADV-OCT  failures: [1-9]'; then \
-	  echo "advfx_break_oct: caught (law ADV-OCT fails as expected)"; \
-	else echo "advfx_break_oct: FAILED"; exit 1; fi
-	mkdir -p build/break_adv_dir
-	sed 's/s->dph = (int32_t)((1.0f - r) \*/s->dph = (int32_t)((r - 1.0f) */' \
+	sed 's/s->dph = (int32_t)((1.0f - alk_exp2f(s->lg)) \*/s->dph = (int32_t)((alk_exp2f(s->lg) - 1.0f) */' \
 	  $(GEN)/AdvFx.host.c > build/break_adv_dir/AdvFx.host.c
-	@! cmp -s $(GEN)/AdvFx.host.c build/break_adv_dir/AdvFx.host.c || { echo "advfx_break_dir: sed did not apply"; exit 1; }
-	$(HOSTCC) -Ibuild/break_adv_dir $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_dir -lm
-	@if ./build/advfx_break_dir | grep -q 'ADV-OCT  failures: [1-9]'; then \
-	  echo "advfx_break_dir: caught (law ADV-OCT fails as expected)"; \
-	else echo "advfx_break_dir: FAILED"; exit 1; fi
+	sed 's/v = vS + bl \* (v - vS);/v = vS + 0.0f * bl;/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_phs/AdvFx.host.c
+	@test $$(grep -c 'v = vS + 0.0f \* bl;' build/break_adv_phs/AdvFx.host.c) -eq 2 || { echo "advfx_break_phs: sed did not apply to both loops"; exit 1; }
+	sed 's/s->lg = lgT + (s->lg - lgT) \* ADV_OCT_ALK_KEEP;/s->lg = lgT;/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_slew/AdvFx.host.c
+	perl -0pe 's/(h->form = c->form;\n\tif \()\(\(diff < 0\) \? -diff : diff\) < \(int32_t\)\(1u << sh\)\)/$${1}0)/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_mixr/AdvFx.host.c
+	sed 's/s->lgF = lgT + (s->lgF - lgT) \* ADV_CMB_GLIDE_KEEP;/s->lgF = lgT;/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_glide/AdvFx.host.c
+	sed 's/s->bStep = adv_stepOf(diff, 5u);/s->b0 = bT; s->bStep = 0;/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_bias/AdvFx.host.c
+	@for b in $(ADV_BREAKS); do \
+	  ! cmp -s $(GEN)/AdvFx.host.c build/break_adv_$$b/AdvFx.host.c || { echo "advfx_break_$$b: sed did not apply"; exit 1; }; \
+	done
+	@for b in $(ADV_BREAKS); do \
+	  case $$b in fold|bias) law=FOLD;; cmb|glide) law=CMB;; oct|dir) law=OCT;; phs) law=PHS;; slew) law=SLEW;; mixr) law=MIXR;; esac; \
+	  $(HOSTCC) -Ibuild/break_adv_$$b $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_$$b -lm || exit 1; \
+	  if ./build/advfx_break_$$b | grep -Eq "ADV-$$law +failures: [1-9]"; then \
+	    echo "advfx_break_$$b: caught (law ADV-$$law fails as expected)"; \
+	  else echo "advfx_break_$$b: FAILED (ADV-$$law did not fail)"; exit 1; fi; \
+	done
 
 # S099 P1: the BBD chorus (laws CH-TAP .. CH-HALF) and three breaks.
 # S101: the half-rate Alkaline (BBD_ALK_HALF_RATE, law CH-AHALF and the
```

### C18 — records, add (`tools/dsp_test/baselines/s109/p3/`)

`step0.txt`, `step1.txt`, `step2.txt`, `step3.txt`, `host.txt`, `ui_os_base/`, `p3.patch`,
`col_level.c`, `col_level.txt`. No record is in `build/`.

---

## 3. Deviations from the plan

| # | Plan | Built | Why (measured) |
|---|---|---|---|
| D1 | P3-D10 / §10: the Colloid's mono routes use the Alkaline's forms, `cmb` included | `cmb` keeps the Colloid's half-rate mid form in both routes (`phs`, `oct` and the folds do switch) | The Alkaline's full-rate comb costs 47.28 with the Alkaline's dispatch. On the Colloid's (+0.31) it would be ≈ 47.6, over the 46.75 the plan charges the mono routes against. It would also need its ring re-seeded on every route change (a different rate). In a mono route L = R, so the mid form is the same signal path; its wet band is 11 kHz (the full-rate form's is the full band). |
| D2 | §7: every mix ramps per sample | every table type's mix ramps; the chorus's does not | The chorus sets the Advanced slot's charge (47.59 / 46.75). The plan's +2 a sample would raise every Advanced slot's charge, against the constant-CPU rule. Its mix law did change (linear, C6). |
| D3 | §1.3: the phaser's mix as float gains, `gd = 1 − m/2`, `gw = m/2` | the same law as one integer SMLAWB on the chain's output | The float form measured 84 a pair on the Colloid's stereo form, 50.25, over. The integer form is 73, 44.50, so 4 / 6 fits. |
| D4 | §7: ramp the folds' bias per sample | done (the bias and Sin's DC term); the normalisation gain `1 / (1 + \|bias\|)` (Tri's `g`, Sin's polynomial scale) still steps once a block | That is a gain step of at most 2.3 dB (Tri) or 3.2 dB (Sin), and only on a jump across the whole `frq` row; there is no DC step. Ramping it is +1 (Tri) or +3 (Sin) a sample, and fits if you want it. |
| D5 | §13: steps 2 … 6 gated one by one | built as one step, gated at step 2 and at step 3 (final) | The intermediate states were not built on their own; every gate ran on both images. |

**Not deviations, noted:**
- `oct`'s stereo loop order (§1.1), and the integer phaser mix (D3), are implementation choices
  made to meet the cost rule.
- The phaser's depth and LFO-rate changes reach the coefficient's ends once a block; the
  coefficient itself is formed every pass. The plan's click table did not list them.
- The release build and the device run (plan step 7) are O1.

---

## 4. Statements this makes out of date

As the plan's §14: `MEMORY.md`, `S109_P2_EXPANDED_ADV_FX.md` §3 and §11,
`EFFECTS_MIXER_DSP_REFERENCE.md` and `COLLOID_MODULE_REFERENCE.md`. These are not updated yet (O2).
