# S109 P2 — Expanded Advanced FX: implementation schedule

The schedule for `S109_P2_EXPANDED_ADV_FX.md` (the plan; read it first). It lists every change by
file, line (in the tree as it is on 2026-12-08) and action, with the exact code. The code
carries its own comment blocks: what each change does, why it exists, its cost, and what a later
revision needs to know.

**Everything here was built and measured.** The code below is a prototype that was linked into
the firmware image, gated with the repository's tools and run through the host laws.

- **The record:** `tools/dsp_test/baselines/s109/p2/advfx_proto.patch` applies cleanly to the
  tree (`git apply --check -p1`), across 21 files.
- **Where the code comes from:** the listings in §2–§4 are copied from that patch and from the
  prototype's files by a script, not retyped.
- **The intermediate states:** each step's state was built and gated on its own
  (`baselines/s109/p2/steps.txt`), so every "expected" figure in §5 is a measured one.

---

## 0. Summary

### 0.1 Open items, first

| # | Item | Blocks |
|---|---|---|
| O1 | Your decisions P2-D1 (phaser stages), P2-D2 (shifter window), P2-D3 (the chorus's three savings), plan §10.1. The code below implements the recommendations: 4 stages, 21.8 ms, adopt. §6 lists what changes for each other answer. | step 1 (P2-D3), step 2 (P2-D1, P2-D2) |
| O2 | The device run and listening (plan O4, O5): step 5. | the release |
| O3 | S109 P1's steps 9 and 10 are still open, and K5c is unanswered. Step 4's release build and step 5's device run can be shared with P1's. | — |

### 0.2 Steps

| Step | What | Changes | Gate (all measured on that step's image) | Record |
|---|---|---|---|---|
| 0 | baselines, no source change | — | §5.1 | `step0.txt` |
| 1 | the chorus's three savings and its tests | C1–C4 | §5.2 | `step1.txt` |
| 2 | the type table, the four types, InstrumentManager, the build, the host laws, the CPU gate | C5–C15 | §5.3 | `step2.txt` |
| 3 | the menu, and the comments that describe the effect | C16–C19 | §5.4 | `step3.txt` |
| 4 | release build, the full host suite | — | §5.5 | `step4.txt` |
| 5 | device | — | §5.6 | `step5_device.txt` |

Records go in `tools/dsp_test/baselines/s109/p2/` (never `build/`).

Applying the patch whole and running step 4's gates is equivalent to steps 1–3 together: that is
the state measured in `gates.txt`. The steps exist to land it in reviewable layers.

---

## 1. Code dive: what the changes rest on

### 1.1 Read in this tree

- **The Advanced effect today:**
  - `InstrumentManager.h:325–347`: the ids `ADV_FX_OFF` 0, `ADV_FX_CHORUS` 1, `ADV_FX_COUNT` 2.
    The block's own comment says "more effects may follow".
  - `ColloidVoice.h:576–602` and `AlkalineVoice.h:222–251`: `choUnit fxType fxRate fxDepth
    fxMix` (and `right[32]` on the Alkaline). These are the only fields the effect uses; no
    member is added.
- **The unit:**
  - `FxBuffer.h:106–107`: 2,208 samples (4,416 B).
  - `BbdChorus.h:91–92`: the chorus keeps its state at sample 2,064 (`BBD_STATE_OFS`), at most
    288 B.
  - `FxBuffer.h:71–74`: the render runs in the foreground, as the writer does, so the writer
    needs no lock.
- **The bind:** `InstrumentManager.c:5613–5650`, `instrumentManager_chorusBind()` (defined at `:5632`). It seeds the
  unit only when the pointer changes (`u != *unit`), so a change between two "on" types would
  keep the last type's state (C11 fixes it). The writer is at `:5652–5696` (`instrumentManager_writeFxType()`, defined at `:5673`).
- **The claim:** `InstrumentManager.c:726–732`, in `instrumentManager_unitsWanted()` (`:703`), claims one
  unit for any `fx != ADV_FX_OFF`. That stays right: every new type holds one unit. **No
  change.**
- **The render path:**
  - async `:3293–3331` (the `alx` and `clx` cases of `instrumentManager_calcSlotAsync()`, `:3240`);
  - sync `:3374–3432` (`instrumentManager_calcSlotSyncBlock()`, `:3345`);
  - the quiet test `:2483–2560` (`instrumentManager_ampEnvelopeQuiet()`).
- **The rows:**
  - `ColloidParameters.c:417–424` and `AlkalineParameters.c:325–331`. `fx_type` is
    `ROW_SELECT_FIXED_SPECIAL`, a tagged on/off. The menu clamps a tagged on/off cell to its
    name table's count − 1 (`menu.c:7896–7917`), and step automation uses the same maximum
    (`:15414`). So `fxTypeNames {6}` makes 0..5 selectable with no row change. The writer
    clamps any byte to `ADV_FX_COUNT − 1` (`InstrumentManager.c:5675`).
  - `fx_depth` is `DTYPE_0B127_FX_DEPTH` (`menu.h:571–572`); its Juno names come from
    `menu_formatDtype3()` (`menu.c:3628–3631`).
- **The menu's four value paths** for a voice cell:
  - `va_formatValue3()` (`:3685`);
  - `menu_formatCellValue3()` (`:7485`);
  - `menu_repaintGeneric()` (`:16578`, the single-parameter view);
  - `menu_formatVoiceAutomationValue3()` (`:15501`).

  Each runs the Spc chain's text hook before the generic dtype text (S101 P3). The two label
  functions are `menu_instrumentShortLabel()` (`:13688`) and `menu_instrumentCellLabels()`
  (`:13718`). The fx hooks go beside the Spc ones.
- **The pitch:**
  - The Alkaline sets `osc.freq` every block in its async (`AlkalineVoice.c:405–418`): slide
    and Tuning included.
  - The Colloid computes the root from `osc.midiFreq` and `note` (`ColloidVoice.c:1487–1494`);
    its slew is per oscillator, so no single sounding pitch exists. The comb takes the root.
- **The chorus's dead work (C1, C2):**
  - `bbdChorus_control()` takes `tone`, the constant 73 on both engines
    (`InstrumentManager.c:3306–3308`, `:3328–3329`);
  - it saturates `idleBlocks` at 0xFFFF (`BbdChorus.c:728`), though `bbdChorus_tailDone()`
    (`:816–820`) only asks `≥ 32`;
  - `BBD_ALK_WIDTH()` (`BbdChorus.h:83`) clamps above 127, though every writer bounds the
    byte:
    - the descriptor's maximum for the menu (`menu.c:6668`, `:6750`), the file
      (`storageTypes.c:1541–1542`) and the sequencer (`sequencer.c:4844–4845`);
    - the modulation domain's for modulated writes (`InstrumentManager.c:4430`, `:4698`,
      `:4823`).

    `bbdChorus_control()` masks the width with 127.

### 1.2 Measured in this tree (base image, `make -B all`)

| What | Figure | How |
|---|---|---|
| Alkaline chorus | 47.75 a sample: loops 17 + 33 + 33, two outputs a pass; control 142; render entry 58 | `elf_looppath.py --cond-heads --in-range`, `elf_blockpath.py` |
| Colloid chorus | 46.91 (`colloid_cpu.py` 46.9) | `colloid_cpu.py` |
| The chorus's call sites, the chorus path, instructions a block | async: Alkaline 25, Colloid 22; sync: 9, 14 | the disassembly, from the engine call's return to the exit |
| Flash | 694,572 B, headroom 59,092 | `link_budget.py arm-none-eabi-nm` |
| `Drum_calcVoiceAsync` per block | 79 | `elf_blockpath.py` |

---

## 2. Step 1: the chorus's three savings (C1–C4)

These pay for step 2's dispatch (plan §5.2):
- −5 a block in `bbdChorus_control()` (C2);
- the two call sites lose the `tone` argument (C3);
- the Alkaline's call site loses its width clamp (C1's macro).

None changes the chorus's output: the CH laws are unchanged and pass.

### C1 — `Core/DSP/Instruments/Chorus/BbdChorus.h`, **modify** (4 hunks)

- **:80–86:** `BBD_ALK_WIDTH(dpt)` loses the `> 127` clamp. Every writer bounds the byte (§1.1),
  and the control masks the width with 127, so a violation could change only the width, never
  memory.
- **:195–201:** the state's description: `idleBlocks` is held at `BBD_TAIL_BLOCKS`.
- **:232–238 and :249–255:** `bbdChorus_control()` takes no `tone`. Its entry comment says why.

```diff
--- a/Core/DSP/Instruments/Chorus/BbdChorus.h
+++ b/Core/DSP/Instruments/Chorus/BbdChorus.h
@@ -80,7 +80,10 @@
  * Accessors:  InstrumentManager.c (the alx async case).
  */
 #define BBD_ALK_TONE        73u
-#define BBD_ALK_WIDTH(dpt)  ((uint8_t)(((dpt) < BBD_DPT_VAR) ? 127u : ((dpt) > 127u ? 127u : (dpt))))
+/* S109 P2: no upper clamp: every writer bounds the fx_depth byte to 127 (the
+ * descriptor's max, the modulation domain's), and bbdChorus_control() masks
+ * the width with 127; 3 instructions a block off the alx async. */
+#define BBD_ALK_WIDTH(dpt)  ((uint8_t)(((dpt) < BBD_DPT_VAR) ? 127u : (dpt)))
 /* csr (the Colloid's source switch, draft §2.5) */
 #define BBD_SRC_LR        0u
 #define BBD_SRC_MID       1u
@@ -195,7 +198,9 @@
  *             input gain, Q13, x1 .. x4); lfoPh (the triangle's phase, 2^32 a
  *             cycle); depthNow / cNow (the slewed sweep depth and centre, in
  *             samples); idleBlocks (blocks since the host went quiet, held at
- *             0xFFFF); mono (1 for the Alkaline's one-ring form); half (1
+ *             BBD_TAIL_BLOCKS: S109 P2, was 0xFFFF; only bbdChorus_tailDone()
+ *             reads it, against that bound); mono (1 for the Alkaline's
+ *             one-ring form); half (1
  *             when the rings run at half rate: the Colloid with
  *             BBD_COL_HALF_RATE, the Alkaline with BBD_ALK_HALF_RATE (S101);
  *             w then counts ring samples, 16 a block).
@@ -232,7 +237,9 @@
  *             depth 0 (it slews in), the delay ends at the centre, the gains
  *             dry only (until the first control block).
  *   Context:  foreground (the fx writer, a first bind after a slot reset).
- * bbdChorus_control(unit, dpt, rate, mix, tone, drive, width, quiet)
+ * bbdChorus_control(unit, dpt, rate, mix, drive, width, quiet)
+ *   (S109 P2: no tone argument; both engines' wet tone is the fixed
+ *   BBD_COL_TONE = BBD_ALK_TONE)
  *   What:     the block's control: dpt's target (BBD_DPT_*: rate, centre,
  *             depth), the LFO step, the depth and centre slew,
  *             each side's delay at the block's end and its read plan
@@ -249,7 +256,7 @@
  */
 void bbdChorus_init(int16_t *unit, uint8_t mono, uint8_t dpt);
 void bbdChorus_control(int16_t *unit, uint8_t dpt, uint8_t rate,
-                       uint8_t mix, uint8_t tone, uint8_t drive, uint8_t width,
+                       uint8_t mix, uint8_t drive, uint8_t width,
                        uint8_t quiet) __attribute__((noinline));
 void bbdChorus_renderColloid(int16_t *unit, int16_t *left, int16_t *right,
                              uint8_t src) __attribute__((noinline));
```

### C2 — `Core/DSP/Instruments/Chorus/BbdChorus.c`, **modify** (3 hunks)

- **:692–701:** an assert that the two engines' tones are equal; the signature without `tone`.
- **:725–732:** the quiet count stops at `BBD_TAIL_BLOCKS`: one compare and add, no 0xFFFF
  constant and no `uxth`.
- **:734–741:** `kPre` from the constant `bbdKcTone[BBD_COL_TONE]`: a literal load in place of a
  stacked byte, its mask and an indexed load.

```diff
--- a/Core/DSP/Instruments/Chorus/BbdChorus.c
+++ b/Core/DSP/Instruments/Chorus/BbdChorus.c
@@ -692,10 +692,13 @@
 	s->dEnd = dEnd;
 	s->kk = (uint32_t)(uint16_t)kPre | ((uint32_t)(uint16_t)kPost << 16);
 }
+
+_Static_assert(BBD_ALK_TONE == BBD_COL_TONE,
+               "bbdChorus_control() uses one fixed wet tone for both engines");
 
 void bbdChorus_control(int16_t *unit, const uint8_t dpt, const uint8_t rate,
-                       const uint8_t mix, const uint8_t tone,
-                       const uint8_t drive, const uint8_t width, const uint8_t quiet)
+                       const uint8_t mix, const uint8_t drive, const uint8_t width,
+                       const uint8_t quiet)
 {
 	/*
 	 * The block's control (S099 P1; draft §2.2, about 34 instructions in the
@@ -725,8 +728,9 @@
 	float t, tri;
 
 	bbd_target(dpt, rate, &hz, &centreT, &depthT);
-	st->idleBlocks = quiet ? (uint16_t)((st->idleBlocks < 0xFFFFu) ? st->idleBlocks + 1u : 0xFFFFu)
-	                       : 0u;
+	/* S109 P2: held at BBD_TAIL_BLOCKS (was 0xFFFF): tailDone() tests that
+	 * bound only; 2 instructions a block less (no 0xFFFF constant, no uxth) */
+	st->idleBlocks = quiet ? (uint16_t)(st->idleBlocks + (st->idleBlocks < BBD_TAIL_BLOCKS)) : 0u;
 	st->lfoPh += (uint32_t)(hz * BBD_LFO_PH_PER_HZ);
 	t = (float)(int32_t)st->lfoPh * (1.0f / 2147483648.0f);
 	tri = 1.0f - 2.0f * fabsf(t);
@@ -734,7 +738,10 @@
 	st->cNow += fminf(fmaxf(centreT - st->cNow, -BBD_CENTRE_STEP), BBD_CENTRE_STEP);
 	{
 		const float sw = st->depthNow * tri;
-		const int32_t kPre = bbdKcTone[tone & 127u];
+		/* S109 P2: the fixed wet tone (BBD_COL_TONE = BBD_ALK_TONE, 9 kHz;
+		 * the cbw row went in S099 P2, the argument now too: a constant
+		 * load in place of a stacked byte, its mask and an indexed load) */
+		const int32_t kPre = bbdKcTone[BBD_COL_TONE];
 
 		bbd_sidePlan(&st->side[0], st->w, st->cNow + sw, kPre, st->half);
 		bbd_sidePlan(&st->side[1], st->w, st->cNow - wd * sw, kPre, st->half);
```

Measured: `bbdChorus_control` per block 142 → 137, no divide.

### C3 — `Core/DSP/Instruments/InstrumentManager.c:3306–3308` and `:3328–3329`, **modify**

At step 1 only the `tone` argument leaves the two calls. Step 2 (C11) then rewrites the same
lines into the dispatch form.

```c
            bbdChorus_control(alk->choUnit, alk->fxDepth, alk->fxRate,
                              alk->fxMix, alk->vcaDrive,
                              BBD_ALK_WIDTH(alk->fxDepth), Alkaline_isQuiet(alk));
...
            bbdChorus_control(col->choUnit, col->fxDepth, col->fxRate,
                              col->fxMix, 0u, 127u, Colloid_isQuiet(col));
```

(was `alk->fxMix, BBD_ALK_TONE, alk->vcaDrive,` and `col->fxMix, BBD_COL_TONE, 0u, 127u, …`).

### C4 — `tools/dsp_test/modules/chorus.c`, **modify** (11 calls in 8 hunks)

Every `bbdChorus_control()` call drops `BBD_COL_TONE` (all 11 are the Colloid form). The laws'
expectations are unchanged.

```diff
--- a/tools/dsp_test/modules/chorus.c
+++ b/tools/dsp_test/modules/chorus.c
@@ -278,7 +278,7 @@
 	bbdChorus_init(unit, 0u, BBD_DPT_I);
 	prev = bbd_state(unit)->side[0].dEnd;
 	for (uint32_t b = 0u; b < 200u; b++) {
-		bbdChorus_control(unit, BBD_DPT_I, 0u, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+		bbdChorus_control(unit, BBD_DPT_I, 0u, 64u, 0u, 127u, 0u);
 		/* the plan's rp is exact at the block edge */
 		/* in ring samples: the half-rate Colloid halves the delay */
 		if (bbd_state(unit)->side[0].rp != (w << 16) - ((uint32_t)prev >> bbd_state(unit)->half))
@@ -315,7 +315,7 @@
 				/* the first 120 blocks are the depth's slew, not the LFO */
 				if (b > 160u && s > slope) slope = s;
 				prevd = now;
-				bbdChorus_control(unit, modes[m], 0u, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+				bbdChorus_control(unit, modes[m], 0u, 64u, 0u, 127u, 0u);
 				bbd_state(unit)->w += BLK;
 			}
 			{
@@ -343,7 +343,7 @@
 				l0[n] = l[n];
 				r0[n] = r[n];
 			}
-			bbdChorus_control(unit, BBD_DPT_II, 0u, 0u, BBD_COL_TONE, 0u, 127u, 0u);
+			bbdChorus_control(unit, BBD_DPT_II, 0u, 0u, 0u, 127u, 0u);
 			bbdChorus_renderColloid(unit, l, r, (uint8_t)src);
 			for (uint32_t n = 0u; n < BLK; n++)
 				if (l[n] != l0[n] || r[n] != r0[n])
@@ -363,7 +363,7 @@
 		/* dry only, then wet only, then both: the same ring state is needed, so
 		 * each run reseeds the unit with the same block */
 		bbdChorus_init(unit, 0u, BBD_DPT_I);
-		bbdChorus_control(unit, BBD_DPT_I, 0u, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+		bbdChorus_control(unit, BBD_DPT_I, 0u, 64u, 0u, 127u, 0u);
 		gk = bbd_state(unit)->gk;
 		memcpy(work, in, sizeof(in));
 		memcpy(r, rin, sizeof(rin));
@@ -371,14 +371,14 @@
 		bbdChorus_renderColloid(unit, work, r, BBD_SRC_LR);
 		memcpy(dry, work, sizeof(dry));
 		bbdChorus_init(unit, 0u, BBD_DPT_I);
-		bbdChorus_control(unit, BBD_DPT_I, 0u, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+		bbdChorus_control(unit, BBD_DPT_I, 0u, 64u, 0u, 127u, 0u);
 		memcpy(work, in, sizeof(in));
 		memcpy(r, rin, sizeof(rin));
 		bbd_state(unit)->gk = gk & 0xFFFF0000u;
 		bbdChorus_renderColloid(unit, work, r, BBD_SRC_LR);
 		memcpy(wet, work, sizeof(wet));
 		bbdChorus_init(unit, 0u, BBD_DPT_I);
-		bbdChorus_control(unit, BBD_DPT_I, 0u, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+		bbdChorus_control(unit, BBD_DPT_I, 0u, 64u, 0u, 127u, 0u);
 		memcpy(work, in, sizeof(in));
 		memcpy(r, rin, sizeof(rin));
 		bbdChorus_renderColloid(unit, work, r, BBD_SRC_LR);
@@ -407,10 +407,10 @@
 
 	bbdChorus_init(unit, 0u, BBD_DPT_VAR);
 	bbd_state(unit)->w = 0u;
-	bbdChorus_control(unit, BBD_DPT_VAR, 64u, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+	bbdChorus_control(unit, BBD_DPT_VAR, 64u, 64u, 0u, 127u, 0u);
 	prev = bbd_state(unit)->side[0].dEnd;
 	for (uint32_t b = 0u; b < 40u; b++) {
-		bbdChorus_control(unit, BBD_DPT_VAR_FULL, 64u, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+		bbdChorus_control(unit, BBD_DPT_VAR_FULL, 64u, 64u, 0u, 127u, 0u);
 		{
 			const int32_t now = bbd_state(unit)->side[0].dEnd;
 			const double step = fabs((double)(now - prev)) / 65536.0;
@@ -421,7 +421,7 @@
 		}
 		bbd_state(unit)->w += BLK;
 	}
-	bbdChorus_control(unit, 127u, 64u, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+	bbdChorus_control(unit, 127u, 64u, 64u, 0u, 127u, 0u);
 	{
 		const double c = (double)bbd_state(unit)->cNow;
 
@@ -442,11 +442,11 @@
 
 	bbdChorus_init(unit, 0u, dpt);
 	for (uint32_t b = 0u; b < 600u; b++) {
-		bbdChorus_control(unit, dpt, rte, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+		bbdChorus_control(unit, dpt, rte, 64u, 0u, 127u, 0u);
 		bbd_state(unit)->w += BLK;
 	}
 	ph = bbd_state(unit)->lfoPh;
-	bbdChorus_control(unit, dpt, rte, 64u, BBD_COL_TONE, 0u, 127u, 0u);
+	bbdChorus_control(unit, dpt, rte, 64u, 0u, 127u, 0u);
 	*step = bbd_state(unit)->lfoPh - ph;
 	*c = bbd_state(unit)->cNow;
 	*d = bbd_state(unit)->depthNow;
```

---

## 3. Step 2: the type table and the four types (C5–C15)

### C5 — `Core/DSP/Instruments/Chorus/AdvFx.h`, **add** (new file)

The contract: the unit's layout rule, the 12-byte control record `adv_fx_ctl_t`, the row type
`adv_fx_type_t` (its functions and the menu's view) and `advFx_type()`, an inline row lookup
that reads a byte past the list as `off`.

`Core/DSP/Instruments/Chorus/AdvFx.h` (102 lines):

```c
/*
 * AdvFx.h - the Advanced types' insert effect, as a type table (S109 P2).
 *
 * What:       advFxTypes[fx] is the effect type fx (ADV_FX_*,
 *             InstrumentManager.h) as data: whether it claims a voice unit,
 *             and its functions:
 *               init(unit, mono, dpt)         clear the unit, seed the state
 *                                             (foreground: the fx writer);
 *               control(unit, ctl)            the block's control (render
 *                                             context: the slot's async);
 *               renderMono(unit, left, right) the Alkaline: mono in (left),
 *                                             stereo out (left, right);
 *               renderStereo(unit, l, r, src) the Colloid: stereo, in place
 *                                             (src BBD_SRC_LR / _MID: the
 *                                             chorus reads it; the S109 P2
 *                                             types use one form each);
 *               tailDone(unit)                1 once the host has been quiet
 *                                             long enough for the wet to end;
 *             and the menu's view of the three common rows (dpt, rte, mix):
 *               label3[row] / label8[row]     the cell's short and long names
 *                                             (NULL: the descriptor's own);
 *               valueText3(row, value, out)   the value text (0: the
 *                                             dtype's own text).
 *             Row 0 (off) claims nothing and has no functions; callers
 *             reach the functions only while a unit is bound.
 * Why:        S109 P2 adds four effects beside the chorus. One row per type
 *             replaces a switch in the writer, the unit claim, both
 *             engines' control and render, the quiet test, the labels and
 *             the value text ("a type is data", the Pattern generators'
 *             rule, S106).
 * Unit:       FXBUF_VOICE_UNIT_SAMPLES (2,208) int16 samples. Each type lays
 *             out its rings below ADVFX_STATE_OFS and its state (at most
 *             ADVFX_STATE_BYTES, asserted per type in AdvFx.c) at it, as the
 *             chorus does (BBD_STATE_OFS).
 * Accessors:  InstrumentManager.c (the fx writer, the unit claim, the
 *             clx / alx async and sync cases, the quiet test); menu.c
 *             (labels, value text).
 * Affiliates: BbdChorus.h (row 1); AdvFxTables.h; tools/dsp_test
 *             modules/advfx.c and advfx_cpu.py.
 */
#ifndef ADV_FX_H_
#define ADV_FX_H_

#include <stdint.h>
#include "config.h"
#include "FxBuffer.h"

#define ADVFX_STATE_OFS     2064u
#define ADVFX_STATE_BYTES   ((FXBUF_VOICE_UNIT_SAMPLES - ADVFX_STATE_OFS) * 2u)
/* The table's rows: every type id. ADV_FX_COUNT (the selectable list,
 * InstrumentManager.h) equals it (asserted in AdvFx.c). */
#define ADVFX_TYPE_COUNT    6u
/* The three common rows, in the menu's order (fx dpt rte mix). */
#define ADVFX_ROW_DPT       0u
#define ADVFX_ROW_RTE       1u
#define ADVFX_ROW_MIX       2u
#define ADVFX_ROWS          3u

/*
 * One block's control inputs (S109 P2).
 * What:       the three rows' bytes (dpt, rate, mix); quiet (1 while the
 *             host voice is quiet: Colloid_isQuiet() / Alkaline_isQuiet());
 *             drive (the Alkaline's post-filter drive byte, vcaDrive: the
 *             chorus's BBD drive; 0 on the Colloid); hz, note and midiFreq
 *             (the comb's pitch): hz the host's sounding pitch in Hz when it
 *             keeps one (the Alkaline's osc.freq: slide and Tuning in), else
 *             0 and the comb takes the note formula from note (the last
 *             trigger note) and midiFreq (the osc.midiFreq word, coarse in the
 *             high byte, fine in the low; the Colloid, whose slew is per
 *             oscillator).
 * Why:        one 12-byte record in place of the chorus's eight arguments, so
 *             every type's control has one signature on both engines; the
 *             note formula only runs in the comb's control.
 */
typedef struct {
	float    hz;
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

/* The row of fx. The writer stores fx < ADVFX_TYPE_COUNT; a larger byte
 * reads as off (defensive). Inline: it is on the render path. */
static inline const adv_fx_type_t *advFx_type(uint8_t fx)
{
	return &advFxTypes[(fx < ADVFX_TYPE_COUNT) ? fx : 0u];
}

#endif /* ADV_FX_H_ */
```

### C6 — `Core/DSP/Instruments/Chorus/AdvFx.c`, **add** (new file)

The four types and the table. The file's head lists each type's rows and forms, the cost rule
and the build rule.

- Shared pieces:
  - the DSP multiplies (the chorus's set, inline asm with exact host forms);
  - `adv_mix()`, the chorus's equal-power mix (mix 0 exact dry), and `adv_add()`, `oct`'s
    unity-dry add;
  - the common state head `AdvHdr` (quiet count, tail, form, gains) and `adv_tailDone()`.
- Each type: its state (asserted to fit the unit's tail), init, the block's control, and the
  mono and stereo renders.
- The value texts, then the table.

`Core/DSP/Instruments/Chorus/AdvFx.c` (880 lines):

```c
/*
 * AdvFx.c - the Advanced types' effect table and its types (S109 P2).
 * Contract: AdvFx.h. Plan: S109_P2_EXPANDED_ADV_FX.md.
 *
 * Types (ADV_FX_*, InstrumentManager.h):
 *   off  0  no unit, no work.
 *   chr  1  the BBD chorus (BbdChorus.c), unchanged. The slot's async and
 *           sync call it directly (its cost must not move); its row here
 *           holds init and tailDone (the writer, the quiet test) and its
 *           renders, and no control (the async's direct call).
 *   fld  2  wavefold after the voice: the WFd chain's Tri fold
 *           (voiceFold.c voiceFold_triLoop(), the same law): dpt the drive
 *           x1 .. x8 (squared law), rte the bias (64 symmetric, +-0.3; off
 *           centre adds even harmonics), mix dry / wet. Each Colloid side is
 *           folded on its own (stereo kept).
 *   phs  3  phaser: four first-order allpasses (two notches) whose
 *           coefficient a triangle LFO sweeps (once a block, ramped per
 *           sample); dpt the sweep depth to 64, then feedback rising to 0.7
 *           above it; rte the LFO rate (bbdRateHz[], the chorus's law); mix
 *           dry / wet. One chain on the mono input (Alkaline) or on the mid
 *           (Colloid); its wet goes + to L and - to R.
 *   cmb  4  a comb tuned to the played note: an interpolated read at
 *           T = fs / f, a one-pole damping in the loop (6 kHz); dpt the
 *           feedback, bipolar (63 = 0; below: inverted, the odd-harmonic
 *           comb); rte the tuning against the note, -24 .. +24 semitones
 *           (64 = unison); mix dry / wet. One 2,048-sample ring: the
 *           Alkaline's at the full rate (lowest pitch 21.6 Hz), the
 *           Colloid's at half rate on the mid (the chorus's half-rate trade,
 *           BBD_COL_HALF_RATE: the wet band 11 kHz), its wet to both sides.
 *   oct  5  octave / harmonics doubler: a two-head granular pitch shifter at
 *           half rate on one 1,024-sample ring (heads half a window apart,
 *           triangular crossfade, window 480 ring samples, 21.8 ms); dpt the
 *           interval stop (-24 -12 -5 +7 +12 +19 +24), rte a detune of
 *           -25 .. +25 cents (64 = 0), mix the shifted level over the dry at
 *           unity. The Colloid shifts the mid and adds it to both sides.
 * Cost rule:  every type, on each engine, costs no more than the chorus on
 *             that engine (loops / samples per pass + (control + render
 *             entry + InstrumentManager's dispatch helpers) / 32 + 14 cycles
 *             a VDIV / 32; tools/dsp_test/advfx_cpu.py), so the Advanced
 *             slot's charge (its dearest type) does not move. Constant CPU:
 *             each type's loop runs the same instructions at every row value.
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

_Static_assert(ADVFX_TYPE_COUNT == ADV_FX_COUNT,
               "advFxTypes[] must have one row per ADV_FX_* type");
_Static_assert(ADVFX_STATE_OFS == BBD_STATE_OFS,
               "every type keeps its state where the chorus does");

/*
 * The DSP multiplies (S109 P2; the chorus's bbd_* set, BbdChorus.c).
 * What:       adv_smlawb(a, b, acc) = acc + (a x (int16)b[15:0]) >> 16, and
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

static inline __attribute__((always_inline)) int32_t adv_smlawt(int32_t a, uint32_t b, int32_t acc)
{
#if defined(__ARM_FEATURE_DSP)
	int32_t r;
	__asm__ ("smlawt %0, %1, %2, %3" : "=r"(r) : "r"(a), "r"(b), "r"(acc));
	return r;
#else
	return (int32_t)(((int64_t)a * (int16_t)(b >> 16)) >> 16) + acc;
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
 * The mix (S109 P2; the chorus's form, BbdChorus.c bbd_sideD()).
 * What:       out = x + 2x gn / 65,536 + wet2 gw / 65,536, with gk = gn (the
 *             dry gain less 1, <= 0) in the low half and gw in the high half
 *             (bbdMixGain[mix]: equal power), wet2 = the wet x 2. mix 0 has
 *             gn = gw = 0: the input exactly (law ADV-MIX0).
 */
static inline __attribute__((always_inline)) int16_t adv_mix(int32_t x, int32_t wet2, uint32_t gk)
{
	return adv_ssat16(adv_smlawt(wet2, gk, adv_smlawb(x << 1, gk, x)));
}

/* The add (S109 P2): the dry at unity, x + wet2 gw / 65,536 (oct: the
 * shifted voice over the dry; adv_mix() with gn = 0 less its dead term). */
static inline __attribute__((always_inline)) int16_t adv_add(int32_t x, int32_t wet2, uint32_t gk)
{
	return adv_ssat16(adv_smlawt(wet2, gk, x));
}

/*
 * The common head of every S109 P2 type's state (S109 P2).
 * What:       idle (blocks since the host went quiet, held at 0xFFFF);
 *             tail (the blocks this type's wet needs to die away, set by its
 *             control); mono (1 for the Alkaline's form); gk (the packed mix
 *             gains of this block).
 * Why:        the quiet test (instrumentManager_ampEnvelopeQuiet()) must not
 *             cut a wet tail: a deferred Scene commit waits for tailDone().
 */
typedef struct {
	uint16_t idle;
	uint16_t tail;
	uint8_t  mono;
	uint8_t  pad[3];
	uint32_t gk;
} AdvHdr;

static inline void adv_hdrStep(AdvHdr *h, const adv_fx_ctl_t *c, const uint16_t tail)
{
	h->idle = c->quiet ? (uint16_t)((h->idle < 0xFFFFu) ? h->idle + 1u : 0xFFFFu) : 0u;
	h->tail = tail;
	h->gk = bbdMixGain[c->mix & 127u];
}

static uint8_t adv_tailDone(const int16_t *unit)
{
	const AdvHdr *const h = (const AdvHdr *)(const void *)(unit + ADVFX_STATE_OFS);

	return (uint8_t)(h->idle >= h->tail);
}

/* The state pointer in the unit's tail. */
#define ADV_STATE(type_, unit_) ((type_ *)(void *)((unit_) + ADVFX_STATE_OFS))

/* ======================================================================
 * fld: the wavefold.
 * ====================================================================== */

/*
 * State (S109 P2).
 * What:       d (the drive word at the last block's end, Q23: 1.0 = 2^23,
 *             0 = none yet); dStep (this block's per-sample step); b (the
 *             bias + 1, Q22: also the DC term, k1 = b, as voiceFold.c's
 *             triangle loop); g (the output scale, 32,767 x 2^10 / (1 +
 *             |bias|)).
 */
typedef struct {
	AdvHdr   h;
	int32_t  d;
	int32_t  dStep;
	int32_t  b;
	int32_t  g;
} AdvFld;
_Static_assert(sizeof(AdvFld) <= ADVFX_STATE_BYTES, "AdvFld must fit the unit's tail");

#define ADV_FLD_Q22       4194304
#define ADV_FLD_D_ONE     8388608.0f
#define ADV_FLD_SPAN      7.0f      /* x1 .. x8, the WFd Tri's range */
#define ADV_FLD_BIAS_MAX  0.3f      /* the WFd Tri's +-0.3 */

/*
 * The fold (S109 P2; voiceFold.c's triangle fold, voiceFold_triLoop(), the
 * same law and instructions, so fld on an Advanced type sounds as the WFd
 * chain's Tri at the same drive and bias).
 * What:       w = (d x x) >> 16 + b (SMLAWB: x scaled by the drive plus the
 *             bias + 1, Q22); a = |sbfx24(w)| (the period-4 triangle's
 *             argument); y = a - b (the fold less the bias's own fold: a
 *             silent input gives 0); out = (y x g) >> 32 (SMMUL, int16).
 * Cost:       smlawb, sbfx, eor, sub, sub, smmul: 6 a sample a side, the
 *             depth ramp 1; constant at every row value.
 */
static inline __attribute__((always_inline)) int32_t adv_fldFold(const int32_t d, const int32_t x,
                                                                const int32_t b, const int32_t g)
{
	const int32_t w = adv_smlawb(d, (uint32_t)x, b);
	const int32_t f = (int32_t)((uint32_t)w << 8) >> 8;
	const int32_t y = ((f < 0) ? -f : f) - b;

	return (int32_t)(((int64_t)y * g) >> 32);
}

static void adv_fldInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
{
	AdvFld *const s = ADV_STATE(AdvFld, unit);

	(void)dpt;
	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	s->h.mono = mono;
	s->h.tail = 1u;
	s->b = ADV_FLD_Q22;
	s->g = 32767 * 1024;
}

/*
 * The block's control (S109 P2; voiceFold_process() steps 3, 5 and 6 for
 * Tri).
 * What:       the drive 1 + 7 (dpt / 127)^2 (x1 .. x8; squared, the WFd
 *             fine-control law: the first half of dpt stays within x2.75),
 *             ramped per sample from the last block's (d; 0 = none yet, no
 *             ramp); the bias 0.3 (rte - 64) / 63 clamped +-0.3 (64 exactly
 *             symmetric; off centre adds even harmonics); g = 32,767 x 2^10 /
 *             (1 + |bias|) (|y| <= (1 + |bias|) 2^22: no overflow); the mix
 *             gains; tail 1 block (no memory).
 */
static void adv_fldControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvFld *const s = ADV_STATE(AdvFld, unit);
	const float v = (float)(c->dpt & 127u) * (1.0f / 127.0f);
	float bias = ADV_FLD_BIAS_MAX * ((float)(c->rate & 127u) - 64.0f) * (1.0f / 63.0f);
	int32_t d1;

	adv_hdrStep(&s->h, c, 1u);
	bias = fminf(fmaxf(bias, -ADV_FLD_BIAS_MAX), ADV_FLD_BIAS_MAX);
	d1 = (int32_t)((1.0f + ADV_FLD_SPAN * v * v) * ADV_FLD_D_ONE);
	if (!s->d)
		s->d = d1;
	s->dStep = (d1 - s->d) / (int32_t)OUTPUT_DMA_SIZE;
	s->b = (int32_t)((1.0f + bias) * (float)ADV_FLD_Q22);
	s->g = (int32_t)(32767.0f * 1024.0f / (1.0f + fabsf(bias)));
}

static __attribute__((noinline)) void adv_fldRenderMono(int16_t *unit, int16_t *left,
                                                         int16_t *right)
{
	AdvFld *const s = ADV_STATE(AdvFld, unit);
	const int32_t dStep = s->dStep, b = s->b, g = s->g;
	const uint32_t gk = s->h.gk;
	int32_t d = s->d;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const int32_t x = *left;
		const int16_t o = adv_mix(x, adv_fldFold(d, x, b, g) << 1, gk);

		*left++ = o;
		*right++ = o;
		d += dStep;
	} while (left != end);
	s->d = d;
}

static __attribute__((noinline)) void adv_fldRenderStereo(int16_t *unit, int16_t *left,
                                                           int16_t *right, const uint8_t src)
{
	AdvFld *const s = ADV_STATE(AdvFld, unit);
	const int32_t dStep = s->dStep, b = s->b, g = s->g;
	const uint32_t gk = s->h.gk;
	int32_t d = s->d;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	(void)src;
	do {
		const int32_t xl = *left, xr = *right;

		*left++ = adv_mix(xl, adv_fldFold(d, xl, b, g) << 1, gk);
		*right++ = adv_mix(xr, adv_fldFold(d, xr, b, g) << 1, gk);
		d += dStep;
	} while (left != end);
	s->d = d;
}

/* ======================================================================
 * phs: the phaser.
 * ====================================================================== */

/*
 * State (S109 P2).
 * What:       s[4] the stages' states; y the chain's last output (the
 *             feedback); a / da the coefficient at the block's start and its
 *             per-sample step; fbk the feedback; gd / gw the dry and wet gains
 *             (float, from bbdMixGain); lfoPh the triangle's phase (2^32 a
 *             cycle).
 */
typedef struct {
	AdvHdr   h;
	float    s[4];
	float    y, a, da, fbk, gd, gw;
	uint32_t lfoPh;
} AdvPhs;
_Static_assert(sizeof(AdvPhs) <= ADVFX_STATE_BYTES, "AdvPhs must fit the unit's tail");

/* the LFO's phase step per Hz per block: 32 / fs x 2^32 (the chorus's) */
#define ADV_LFO_PH_PER_HZ  ((float)OUTPUT_DMA_SIZE * 4294967296.0f / REAL_FS)
#define ADV_PHS_FB_MAX     0.7f
#define ADV_PHS_TAIL       64u

static void adv_phsInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
{
	AdvPhs *const s = ADV_STATE(AdvPhs, unit);

	(void)dpt;
	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	s->h.mono = mono;
	s->h.tail = ADV_PHS_TAIL;
	s->a = advPhsA[64];
	s->gd = 1.0f;
}

/*
 * The block's control (S109 P2).
 * What:       the triangle tri = 1 - 2 |t| (t the phase as -1 .. 1) at
 *             bbdRateHz[rte]; the sweep index 64 + 63 depth tri, depth =
 *             min(dpt, 64) / 64, read from advPhsA[] with linear
 *             interpolation; a ramps to it over the block (da = (aT - a) /
 *             32); the feedback max(0, (dpt - 64) / 63) x 0.7; the gains
 *             gd = 1 + gn / 32,768, gw = gw / 32,767 (the chorus's equal-
 *             power law); tail 64 blocks.
 */
static void adv_phsControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvPhs *const s = ADV_STATE(AdvPhs, unit);
	const uint32_t dpt = c->dpt & 127u;
	const float depth = (float)((dpt < 64u) ? dpt : 64u) * (1.0f / 64.0f);
	const float t = (float)(int32_t)s->lfoPh * (1.0f / 2147483648.0f);
	const float tri = 1.0f - 2.0f * fabsf(t);
	const float fi = 64.0f + 63.0f * depth * tri;
	const uint32_t i0 = (uint32_t)fi;
	const uint32_t i1 = (i0 < 127u) ? i0 + 1u : 127u;
	const float fr = fi - (float)i0;
	const float aT = advPhsA[i0] + fr * (advPhsA[i1] - advPhsA[i0]);

	adv_hdrStep(&s->h, c, ADV_PHS_TAIL);
	s->lfoPh += (uint32_t)(bbdRateHz[c->rate & 127u] * ADV_LFO_PH_PER_HZ);
	s->da = (aT - s->a) * (1.0f / (float)OUTPUT_DMA_SIZE);
	s->fbk = (dpt > 64u) ? (float)(dpt - 64u) * (ADV_PHS_FB_MAX / 63.0f) : 0.0f;
	s->gd = 1.0f + (float)(int16_t)(s->h.gk & 0xFFFFu) * (1.0f / 32768.0f);
	s->gw = (float)(int16_t)(s->h.gk >> 16) * (1.0f / 32767.0f);
}

/* one allpass stage: t = a v + s; s = v - a t; v = t */
#define ADV_AP(v_, s_, a_)                  \
	do {                                    \
		const float t_ = (a_) * (v_) + (s_); \
		(s_) = (v_) - (a_) * t_;            \
		(v_) = t_;                          \
	} while (0)

static __attribute__((noinline)) void adv_phsRenderMono(int16_t *unit, int16_t *left,
                                                         int16_t *right)
{
	AdvPhs *const s = ADV_STATE(AdvPhs, unit);
	float s0 = s->s[0], s1 = s->s[1], s2 = s->s[2], s3 = s->s[3];
	float y = s->y, a = s->a;
	const float da = s->da, fbk = s->fbk, gd = s->gd, gw = s->gw;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const float x = (float)*left;
		float v = x + fbk * y;

		ADV_AP(v, s0, a);
		ADV_AP(v, s1, a);
		ADV_AP(v, s2, a);
		ADV_AP(v, s3, a);
		y = v;
		*left++ = adv_ssat16((int32_t)(gd * x + gw * v));
		*right++ = adv_ssat16((int32_t)(gd * x - gw * v));
		a += da;
	} while (left != end);
	s->s[0] = s0; s->s[1] = s1; s->s[2] = s2; s->s[3] = s3;
	s->y = y;
	s->a = a;
}

static __attribute__((noinline)) void adv_phsRenderStereo(int16_t *unit, int16_t *left,
                                                           int16_t *right, const uint8_t src)
{
	AdvPhs *const s = ADV_STATE(AdvPhs, unit);
	float s0 = s->s[0], s1 = s->s[1], s2 = s->s[2], s3 = s->s[3];
	float y = s->y, a = s->a;
	const float da = s->da, fbk = s->fbk, gd = s->gd, gw = s->gw;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	(void)src;
	do {
		const float xl = (float)*left, xr = (float)*right;
		float v = 0.5f * (xl + xr) + fbk * y;

		ADV_AP(v, s0, a);
		ADV_AP(v, s1, a);
		ADV_AP(v, s2, a);
		ADV_AP(v, s3, a);
		y = v;
		*left++ = adv_ssat16((int32_t)(gd * xl + gw * v));
		*right++ = adv_ssat16((int32_t)(gd * xr - gw * v));
		a += da;
	} while (left != end);
	s->s[0] = s0; s->s[1] = s1; s->s[2] = s2; s->s[3] = s3;
	s->y = y;
	s->a = a;
}

/* ======================================================================
 * cmb: the tuned comb.
 * ====================================================================== */

/*
 * Layout and state (S109 P2).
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
 *               fbq    the feedback, Q15 (signed), in the low half;
 *               kd     the damping one-pole's k, Q15, in the low half;
 *               tau    the form's row of advCmbTau[] (AdvFxTables.c): the
 *                      pole's phase delay t0 - c2 w^2 - c4 w^4 ring samples
 *                      at the fundamental w (0.740 at DC on the full rate,
 *                      0.221 on half): the loop's period is the read's delay
 *                      plus it, so the read is shortened by it (without it
 *                      the comb plays 13 cents flat at 441 Hz; with the DC
 *                      value alone, 12 cents sharp at 3.5 kHz; measured).
 */
#define ADV_CMB_RING       2048u
#define ADV_CMB_FB_MAX     0.98f
#define ADV_CMB_DAMP_HZ    6000.0f
typedef struct {
	AdvHdr   h;
	uint32_t w;
	uint32_t tq;
	int32_t  sq;
	int32_t  lp;
	int32_t  dq;
	uint32_t fbq;
	uint32_t kd;
	const float *tau;
} AdvCmb;
_Static_assert(sizeof(AdvCmb) <= ADVFX_STATE_BYTES, "AdvCmb must fit the unit's tail");
_Static_assert(ADV_CMB_RING + 1u <= ADVFX_STATE_OFS, "the comb ring must end before the state");

/*
 * The comb's delay for the block (S109 P2).
 * What:       the host's pitch in log2 Hz: log2 c->hz when the host keeps one
 *             (the Alkaline: osc.freq, slide and Tuning in), else the note
 *             formula (the Colloid's, ColloidVoice.c): n = (midiFreq >> 8) +
 *             note - MIDI_DEFAULT_TRIGGER_NOTE clamped 0..127, log2 440 +
 *             (n - 69) / 12 + the fine detune (midiPitch_detune()); plus the
 *             tuning st = (rte - 64) x 24 / 63 semitones / 12. The comb's
 *             f = 2^that; at the ring's rate (fs, or fs / 2 at half rate)
 *             w = 2 pi f / fs_ring and the loop period fs_ring / f; the
 *             read's delay is that less the pole's phase delay at w
 *             (tau[0] - w^2 (tau[1] + tau[2] w^2)), clamped to 2 .. ring - 8.
 * Cost:       alk_log2f() (Alkaline) or the formula (Colloid), alk_exp2f(),
 *             one VDIV, a few multiplies: per block.
 */
#define ADV_LOG2_440       8.78135971f
static float adv_cmbDelay(const adv_fx_ctl_t *c, const uint32_t half, const float *tau)
{
	const float st = ((float)(c->rate & 127u) - 64.0f) * (24.0f / 63.0f);
	const float fsr = half ? 0.5f * REAL_FS : REAL_FS;
	float lg, f, w, w2;

	if (c->hz > 0.0f) {
		lg = alk_log2f(c->hz);
	} else {
		int32_t n = (int32_t)(c->midiFreq >> 8) + (int32_t)c->note
		          - (int32_t)MIDI_DEFAULT_TRIGGER_NOTE;
		const float x = midiPitch_detune((uint8_t)(c->midiFreq & 0xFFu)) - 1.0f;

		n = (n < 0) ? 0 : ((n > 127) ? 127 : n);
		lg = ADV_LOG2_440 + ((float)n - 69.0f) * (1.0f / 12.0f)
		   + x * (ALK_LOG2E - 0.5f * ALK_LOG2E * x);
	}
	f = alk_exp2f(lg + st * (1.0f / 12.0f));
	w = f * (6.28318531f / fsr);
	w2 = w * w;
	return fminf(fmaxf(fsr / f - (tau[0] - w2 * (tau[1] + tau[2] * w2)), 2.0f),
	             (float)(ADV_CMB_RING - 8u));
}

static void adv_cmbInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit);

	(void)dpt;
	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	s->h.mono = mono;
	s->h.tail = 2u;
	s->tq = 100u << 16;
	s->kd = (uint32_t)(uint16_t)(int16_t)(32767.0f *
	        (1.0f - expf(-6.28318531f * ADV_CMB_DAMP_HZ / (mono ? REAL_FS : 0.5f * REAL_FS))));
	s->tau = advCmbTau[mono ? 0 : 1];
}

/*
 * The block's control (S109 P2).
 * What:       the delay (adv_cmbDelay()) and its per-ring-sample step to it
 *             (the delay of the block's start is the last block's end, so a
 *             new note glides over one block); fb = (dpt - 63) / 64 x 0.98,
 *             in Q15; the gains; tail = T60 in blocks: T x 6.91 / -ln |fb|
 *             (in output samples) / 32 + 2, capped at 60,000.
 */
static void adv_cmbControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit);
	const uint32_t half = (uint32_t)!s->h.mono;
	const float tEnd = adv_cmbDelay(c, half, s->tau);
	const float fb = ((float)(c->dpt & 127u) - 63.0f) * (ADV_CMB_FB_MAX / 64.0f);
	const float afb = fminf(fabsf(fb), ADV_CMB_FB_MAX);
	const float outSamples = (tEnd + s->tau[0]) * (half ? 2.0f : 1.0f);
	float tailF = 2.0f;

	if (afb > 0.001f)
		tailF += outSamples * 6.91f / (-0.69314718f * alk_log2f(afb)) * (1.0f / (float)OUTPUT_DMA_SIZE);
	adv_hdrStep(&s->h, c, (uint16_t)fminf(tailF, 60000.0f));
	{
		/* the step per ring sample: / 16 or / 32 as a shift (no SDIV); the
		 * remainder stays in tq and the next block's step takes it */
		const int32_t endq = (int32_t)(tEnd * 65536.0f);

		s->sq = (endq - (int32_t)s->tq) >> (half ? 4 : 5);
	}
	s->fbq = (uint32_t)(uint16_t)(int16_t)(fminf(fmaxf(fb, -ADV_CMB_FB_MAX), ADV_CMB_FB_MAX)
	                                       * 32767.0f);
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
 * The Alkaline's comb (S109 P2), full rate.
 * Per sample: D = the ring read at w - T; lp += k (D - lp); ring[w] = sat(x +
 * fb lp); out = mix(x, D). The read is before the write and T >= 2, so both
 * samples read are already written. right = left.
 */
static __attribute__((noinline)) void adv_cmbRenderMono(int16_t *unit, int16_t *left,
                                                         int16_t *right)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit);
	int16_t *const ring = unit;
	const uint32_t gk = s->h.gk, fbq = s->fbq, kd = s->kd;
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
		ring[w & (ADV_CMB_RING - 1u)] = adv_ssat16(x + adv_smulwb(lp << 1, fbq));
		o = adv_mix(x, d << 1, gk);
		*left++ = o;
		*right++ = o;
		w++;
		posq += stepq;
	} while (left != end);
	s->w = w;
	s->tq += (uint32_t)(s->sq * (int32_t)OUTPUT_DMA_SIZE);
	s->lp = lp;
}

/*
 * The Colloid's comb (S109 P2), half rate on the mid.
 * Per output pair: m = the mean of the pair's four samples (L and R) into the
 * ring with the feedback; the tap D at the pair's ring sample; each side's
 * x0 mixed with (Dprev + D) / 2, x1 with D (the chorus's half-rate
 * interpolation). The dry of each side is its own (stereo kept); the wet is
 * the mid's.
 */
static __attribute__((noinline)) void adv_cmbRenderStereo(int16_t *unit, int16_t *left,
                                                           int16_t *right, const uint8_t src)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit);
	int16_t *const ring = unit;
	const uint32_t gk = s->h.gk, fbq = s->fbq, kd = s->kd;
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
			adv_ssat16(((l0 + l1 + r0 + r1) >> 2) + adv_smulwb(lp << 1, fbq));
		left[0] = adv_mix(l0, di, gk);
		left[1] = adv_mix(l1, d << 1, gk);
		right[0] = adv_mix(r0, di, gk);
		right[1] = adv_mix(r1, d << 1, gk);
		dq = d;
		left += 2;
		right += 2;
		w++;
		posq += stepq;
	} while (left != end);
	s->w = w;
	s->tq += (uint32_t)(s->sq * (int32_t)(OUTPUT_DMA_SIZE / 2u));
	s->lp = lp;
	s->dq = dq;
}

/* ======================================================================
 * oct: the octave / harmonics doubler.
 * ====================================================================== */

/*
 * Layout and state (S109 P2).
 * What:       one ring of ADV_OCT_RING (1,024) samples at 0, at half rate
 *             (one ring sample per output pair: the pair's mean, the mono
 *             input's on the Alkaline, the four samples' on the Colloid; the
 *             chorus's half-rate trade, the shifted band 11 kHz). w the write
 *             count; ph the window phase (2^32 a window); dph its step per ring
 *             sample, (1 - r) / W x 2^32 (signed); sq the last shifted value
 *             (the outputs' interpolation); gkw the shifted voice's gain gw
 *             in the high half (adv_add(): the dry kept at unity).
 *             Head 1 reads at D0 + W ph, head 2 at D0 + W (ph + 1/2), each
 *             interpolated; the triangular windows g1 = 1 - |2 ph - 1| and
 *             g2 = 1 - g1 sum to 1, and each is 0 where its head jumps.
 */
#define ADV_OCT_RING       1024u
#define ADV_OCT_W          480u       /* the window, ring samples: 21.8 ms */
#define ADV_OCT_D0         16u        /* the shortest delay, ring samples */
#define ADV_OCT_TAIL       64u
typedef struct {
	AdvHdr   h;
	uint32_t w;
	uint32_t ph;
	int32_t  dph;
	int32_t  sq;
	uint32_t gkw;
} AdvOct;
_Static_assert(sizeof(AdvOct) <= ADVFX_STATE_BYTES, "AdvOct must fit the unit's tail");
_Static_assert(ADV_OCT_D0 + ADV_OCT_W + 2u <= ADV_OCT_RING, "the heads must stay inside the ring");

static const int8_t advOctStops[7] = { -24, -12, -5, 7, 12, 19, 24 };

static void adv_octInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);

	(void)dpt;
	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	s->h.mono = mono;
	s->h.tail = ADV_OCT_TAIL;
}

/*
 * The block's control (S109 P2).
 * What:       the stop advOctStops[dpt x 7 / 128] (semitones) and the detune
 *             (rte - 64) x 25 / 63 cents; r = 2^((stop + cents / 100) / 12);
 *             dph = (1 - r) / W x 2^32; the level gw from bbdMixGain[mix]'s
 *             wet half (the dry kept at unity, so gn = 0); tail 64 blocks.
 */
static void adv_octControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);
	const int32_t stop = advOctStops[((uint32_t)(c->dpt & 127u) * 7u) >> 7];
	const float cents = ((float)(c->rate & 127u) - 64.0f) * (25.0f / 63.0f);
	const float r = alk_exp2f(((float)stop + 0.01f * cents) * (1.0f / 12.0f));

	adv_hdrStep(&s->h, c, ADV_OCT_TAIL);
	s->dph = (int32_t)((1.0f - r) * (4294967296.0f / (float)ADV_OCT_W));
	s->gkw = s->h.gk & 0xFFFF0000u;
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
	const uint32_t gk = s->gkw;
	const int32_t dph = s->dph;
	uint32_t w = s->w, ph = s->ph;
	int32_t sq = s->sq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const int32_t x0 = left[0], x1 = left[1];
		int32_t sh;
		int16_t o0, o1;

		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)((x0 + x1) >> 1);
		sh = ADV_OCT_SHIFT(ring, w, ph);
		o0 = adv_add(x0, sq + sh, gk);
		o1 = adv_add(x1, sh << 1, gk);
		left[0] = o0;
		left[1] = o1;
		right[0] = o0;
		right[1] = o1;
		sq = sh;
		left += 2;
		right += 2;
		w++;
		ph += (uint32_t)dph;
	} while (left != end);
	s->w = w;
	s->ph = ph;
	s->sq = sq;
}

static __attribute__((noinline)) void adv_octRenderStereo(int16_t *unit, int16_t *left,
                                                           int16_t *right, const uint8_t src)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);
	int16_t *const ring = unit;
	const uint32_t gk = s->gkw;
	const int32_t dph = s->dph;
	uint32_t w = s->w, ph = s->ph;
	int32_t sq = s->sq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	(void)src;
	do {
		const int32_t l0 = left[0], l1 = left[1], r0 = right[0], r1 = right[1];
		int32_t sh, si;

		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)((l0 + l1 + r0 + r1) >> 2);
		sh = ADV_OCT_SHIFT(ring, w, ph);
		si = sq + sh;
		left[0] = adv_add(l0, si, gk);
		left[1] = adv_add(l1, sh << 1, gk);
		right[0] = adv_add(r0, si, gk);
		right[1] = adv_add(r1, sh << 1, gk);
		sq = sh;
		left += 2;
		right += 2;
		w++;
		ph += (uint32_t)dph;
	} while (left != end);
	s->w = w;
	s->ph = ph;
	s->sq = sq;
}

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

/* dpt and mix as numbers (so dpt 0..2 never shows the chorus's Juno names) */
static uint8_t adv_numText3(const uint8_t row, const uint8_t value, char out[3])
{
	(void)row;
	adv_unsigned3(value & 127u, out);
	return 1u;
}

/* fld: rte the symmetry, value - 64 */
static uint8_t adv_fldText3(const uint8_t row, const uint8_t value, char out[3])
{
	if (row == ADVFX_ROW_RTE)
		adv_signed3((int32_t)(value & 127u) - 64, out);
	else
		adv_unsigned3(value & 127u, out);
	return 1u;
}

/* cmb: dpt the feedback value - 63, rte the tuning in semitones */
static uint8_t adv_cmbText3(const uint8_t row, const uint8_t value, char out[3])
{
	if (row == ADVFX_ROW_DPT)
		adv_signed3((int32_t)(value & 127u) - 63, out);
	else if (row == ADVFX_ROW_RTE)
		adv_signed3((int32_t)lrintf(((float)(value & 127u) - 64.0f) * (24.0f / 63.0f)), out);
	else
		adv_unsigned3(value & 127u, out);
	return 1u;
}

/* oct: dpt the interval stop, rte the detune in cents */
static uint8_t adv_octText3(const uint8_t row, const uint8_t value, char out[3])
{
	if (row == ADVFX_ROW_DPT)
		adv_signed3(advOctStops[((uint32_t)(value & 127u) * 7u) >> 7], out);
	else if (row == ADVFX_ROW_RTE)
		adv_signed3((int32_t)lrintf(((float)(value & 127u) - 64.0f) * (25.0f / 63.0f)), out);
	else
		adv_unsigned3(value & 127u, out);
	return 1u;
}

/* ======================================================================
 * The table (index = the stored fx byte; append only: the byte is stored in
 * every .col / .alk file; the row order is MenuText.h fxTypeNames').
 * ====================================================================== */
const adv_fx_type_t advFxTypes[ADVFX_TYPE_COUNT] = {
	/* off */ { 0u, 0, 0, 0, 0, 0, { 0, 0, 0 }, { 0, 0, 0 }, 0 },
	/* chr */ { 1u, bbdChorus_init, 0, bbdChorus_renderAlkaline,
	            bbdChorus_renderColloid, bbdChorus_tailDone,
	            { 0, 0, 0 }, { 0, 0, 0 }, 0 },
	/* fld */ { 1u, adv_fldInit, adv_fldControl, adv_fldRenderMono, adv_fldRenderStereo,
	            adv_tailDone, { "drv", "sym", "mix" }, { "Drive", "Symmetry", "Mix" },
	            adv_fldText3 },
	/* phs */ { 1u, adv_phsInit, adv_phsControl, adv_phsRenderMono, adv_phsRenderStereo,
	            adv_tailDone, { 0, 0, 0 }, { 0, 0, 0 }, adv_numText3 },
	/* cmb */ { 1u, adv_cmbInit, adv_cmbControl, adv_cmbRenderMono, adv_cmbRenderStereo,
	            adv_tailDone, { "fbk", "tun", "mix" }, { "Feedback", "Tuning", "Mix" },
	            adv_cmbText3 },
	/* oct */ { 1u, adv_octInit, adv_octControl, adv_octRenderMono, adv_octRenderStereo,
	            adv_tailDone, { "int", "dtn", "lvl" }, { "Interval", "Detune", "Level" },
	            adv_octText3 },
};
```

### C7 — `tools/chorus/gen_advfx_tables.py`, **add** (new file)

The generator for the two tables:
- `advPhsA[128]`: the phaser's sweep, 100 Hz … 6.4 kHz.
- `advCmbTau[2][3]`: the comb's pole-delay fit, one row per engine form.

Checks:
- K1: the sweep is monotone, and every coefficient is inside (−1, 1).
- K2: the fit is within 0.2 cents (measured: 0.156 / 0.156).
- `--check`: the files match the generator.

Run it once to write C8.

`tools/chorus/gen_advfx_tables.py` (151 lines):

```python
#!/usr/bin/env python3
"""Generate the Advanced effects' tables (S109 P2; S109_P2_EXPANDED_ADV_FX.md).

What:       writes Core/DSP/Instruments/Chorus/AdvFxTables.h/.c:
              advPhsA[128]   float, the phaser's first-order allpass
                             coefficient a = (t - 1) / (t + 1), t = tan(pi f /
                             fs), f = 100 Hz x 64^(i / 127) (100 Hz .. 6.4 kHz,
                             log): the stage's -90 degree point at f
              advCmbTau[2][3] float, the comb's damping pole's phase delay
                             (ring samples) as t0 - c2 w^2 - c4 w^4, w the
                             fundamental in radians per ring sample: row 0
                             the full rate (the Alkaline), row 1 half rate (the
                             Colloid); t0 = a / (1 - a) exactly (the delay at
                             DC, a = 1 - k, k = 1 - exp(-2 pi 6000 / fs_ring)),
                             c2 / c4 a least-squares fit over 20 .. 4,200 Hz
Why:        per-block constants for the phaser's sweep and the comb's tuning
            (AdvFx.c): no tan or atan in the control path, as the chorus's
            tables. The comb's period is its read's delay plus the pole's
            phase delay at the fundamental; the pole's delay at DC alone
            leaves the comb sharp by up to 24.7 cents at 4.2 kHz.
Checks:     K1 advPhsA strictly increasing in i, every value in (-1, 1);
            K2 advCmbTau's fit within 0.2 cents of the exact phase delay
            (atan2) from 20 to 4,200 Hz on both rows; K3 --check compares
            both files byte for byte. Exit 1 on a failure.
Inputs:     --check.
Outputs:    the two files, or a pass / fail line.
Accessors:  make -C tools/dsp_test advfx_tables.
Affiliates: AdvFx.c (the consumer); tools/chorus/gen_chorus_tables.py (the
            same form).
"""
import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT_H = os.path.join(ROOT, "Core", "DSP", "Instruments", "Chorus", "AdvFxTables.h")
OUT_C = os.path.join(ROOT, "Core", "DSP", "Instruments", "Chorus", "AdvFxTables.c")
FS = 44108.07291666667      # config.h REAL_FS
N = 128


def phs_a(i):
    f = 100.0 * 64.0 ** (i / 127.0)
    t = math.tan(math.pi * f / FS)
    return (t - 1.0) / (t + 1.0)


DAMP_HZ = 6000.0    # AdvFx.c ADV_CMB_DAMP_HZ


def cmb_tau(fs_ring):
    """(t0, c2, c4, worst cents) of the damping pole's phase-delay fit."""
    k = 1.0 - math.exp(-2.0 * math.pi * DAMP_HZ / fs_ring)
    a = 1.0 - k
    t0 = a / (1.0 - a)

    def tau(w):
        return math.atan2(a * math.sin(w), 1.0 - a * math.cos(w)) / w

    pts = [20.0 * (4200.0 / 20.0) ** (i / 400.0) for i in range(401)]
    ws = [2.0 * math.pi * f / fs_ring for f in pts]
    s11 = sum(w ** 4 for w in ws)
    s12 = sum(w ** 6 for w in ws)
    s22 = sum(w ** 8 for w in ws)
    b1 = sum(w * w * (t0 - tau(w)) for w in ws)
    b2 = sum(w ** 4 * (t0 - tau(w)) for w in ws)
    det = s11 * s22 - s12 * s12
    c2 = (b1 * s22 - b2 * s12) / det
    c4 = (s11 * b2 - s12 * b1) / det
    worst = 0.0
    for f, w in zip(pts, ws):
        t = fs_ring / f
        err = (t0 - c2 * w * w - c4 * w ** 4) - tau(w)
        worst = max(worst, abs(1200.0 * math.log2(t / (t - err))))
    return t0, c2, c4, worst


def rows(vals, fmt, per):
    out = []
    for k in range(0, len(vals), per):
        out.append("    " + ", ".join(fmt % v for v in vals[k:k + per]) + ",")
    return out


def text():
    a = [phs_a(i) for i in range(N)]
    taus = [cmb_tau(FS), cmb_tau(0.5 * FS)]
    h = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2). Do not edit. */",
         "#ifndef ADV_FX_TABLES_H_",
         "#define ADV_FX_TABLES_H_",
         "",
         "#include <stdint.h>",
         "",
         "/*",
         " * The phaser's sweep table (S109 P2), flash; see the generator's",
         " * docstring for the law. Indexed by a byte 0..127.",
         " * Accessors: AdvFx.c (the phaser's control).",
         " */",
         "#define ADVFX_TABLE_N 128u",
         "extern const float   advPhsA[ADVFX_TABLE_N];",
         "/* the comb's pole delay: [0] full rate, [1] half rate; { t0, c2, c4 } */",
         "extern const float   advCmbTau[2][3];",
         "",
         "#endif /* ADV_FX_TABLES_H_ */",
         ""]
    c = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2). Do not edit. */",
         '#include "AdvFxTables.h"',
         "",
         "const float advPhsA[ADVFX_TABLE_N] = {"] + rows(a, "%.9ef", 4) + ["};", ""]
    c += ["const float advCmbTau[2][3] = {"]
    c += ["    { %.9ef, %.9ef, %.9ef }," % t[:3] for t in taus]
    c += ["};", ""]
    return "\n".join(h), "\n".join(c), a, taus


def check(a, taus):
    bad = []
    if any(not (-1.0 < v < 1.0) for v in a):
        bad.append("K1 advPhsA outside (-1, 1)")
    if any(a[i + 1] <= a[i] for i in range(N - 1)):
        bad.append("K1 advPhsA not strictly increasing")
    if any(t[3] > 0.2 for t in taus):
        bad.append("K2 advCmbTau fit above 0.2 cents (%.3f, %.3f)" % (taus[0][3], taus[1][3]))
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    h, c, a, taus = text()
    bad = check(a, taus)
    if bad:
        sys.exit("gen_advfx_tables: " + "; ".join(bad))
    if args.check:
        for path, want in ((OUT_H, h), (OUT_C, c)):
            have = open(path, newline="").read() if os.path.exists(path) else None
            if have != want:
                sys.exit(f"gen_advfx_tables: {path} differs (rerun without --check)")
        print("gen_advfx_tables: both files match; K1-K2 pass (comb fit %.3f / %.3f cents)" % (taus[0][3], taus[1][3]))
        return
    for path, want in ((OUT_H, h), (OUT_C, c)):
        with open(path, "w", newline="\n") as fh:
            fh.write(want)
    print("wrote", OUT_H, "and", OUT_C)


if __name__ == "__main__":
    main()
```

### C8 — `Core/DSP/Instruments/Chorus/AdvFxTables.h` and `AdvFxTables.c`, **add** (generated)

Written by C7. Do not edit by hand.

`Core/DSP/Instruments/Chorus/AdvFxTables.h` (17 lines):

```c
/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2). Do not edit. */
#ifndef ADV_FX_TABLES_H_
#define ADV_FX_TABLES_H_

#include <stdint.h>

/*
 * The phaser's sweep table (S109 P2), flash; see the generator's
 * docstring for the law. Indexed by a byte 0..127.
 * Accessors: AdvFx.c (the phaser's control).
 */
#define ADVFX_TABLE_N 128u
extern const float   advPhsA[ADVFX_TABLE_N];
/* the comb's pole delay: [0] full rate, [1] half rate; { t0, c2, c4 } */
extern const float   advCmbTau[2][3];

#endif /* ADV_FX_TABLES_H_ */
```

`AdvFxTables.c` (`advPhsA[]` abridged to its first and last rows; the generator writes every
value):

```c
/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2). Do not edit. */
#include "AdvFxTables.h"

const float advPhsA[ADVFX_TABLE_N] = {
    -9.858555266e-01f, -9.853880919e-01f, -9.849053260e-01f, -9.844067340e-01f,
    -9.838918052e-01f, -9.833600131e-01f, -9.828108151e-01f, -9.822436512e-01f,
    /* ... rows 2 .. 30 as the generator writes them ... */
    -3.904097637e-01f, -3.746423129e-01f, -3.585197204e-01f, -3.420320523e-01f,
};

const float advCmbTau[2][3] = {
    { 7.403755004e-01f, 5.218810748e-01f, -3.039560969e-01f },
    { 2.209636846e-01f, 6.347714604e-02f, -9.532851405e-03f },
};
```

### C9 — `Makefile`, **modify** (2 hunks)

- **:205–208:** the two objects join `DSP_SRCS`.
- **:442–445:** their rules: `-Ofast` (`CFLAGS_DSP`) and `-fno-lto`, as `BbdChorus.o`. A new
  object outside the LTO unit cannot shift the other engines' loops, and their entry points are
  reached through the noinline helpers of C11.

```diff
--- a/Makefile
+++ b/Makefile
@@ -205,7 +205,9 @@
   Core/DSPAudio/wavetable.c \
   Core/DSPAudio/oscChopTables.c \
   Core/DSP/Instruments/Chorus/BbdChorus.c \
-  Core/DSP/Instruments/Chorus/BbdChorusTables.c
+  Core/DSP/Instruments/Chorus/BbdChorusTables.c \
+  Core/DSP/Instruments/Chorus/AdvFx.c \
+  Core/DSP/Instruments/Chorus/AdvFxTables.c
 
 # -Ofast for DSP: enables -ffast-math (float reordering, NaN/Inf assumptions)
 CFLAGS_DSP = $(subst -O2,-Ofast,$(CFLAGS))
@@ -442,6 +444,15 @@
 $(BUILD)/Core/DSP/Instruments/Chorus/BbdChorusTables.o: Core/DSP/Instruments/Chorus/BbdChorusTables.c | $(BUILD)
 	@mkdir -p $(dir $@)
 	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
+# S109 P2: the Advanced effect table and its types (AdvFx.c: fld phs cmb
+# oct) and their tables: DSP, -fno-lto for the chorus's reason above (their
+# entry points are indirect calls from InstrumentManager's noinline helpers).
+$(BUILD)/Core/DSP/Instruments/Chorus/AdvFx.o: Core/DSP/Instruments/Chorus/AdvFx.c | $(BUILD)
+	@mkdir -p $(dir $@)
+	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
+$(BUILD)/Core/DSP/Instruments/Chorus/AdvFxTables.o: Core/DSP/Instruments/Chorus/AdvFxTables.c | $(BUILD)
+	@mkdir -p $(dir $@)
+	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
 
 # S101 P3: the Spc chain's spatializer and the Cymbal/HiHat low-pass
 # (voiceSpace.c) are DSP: -Ofast, and -fno-lto for the S095 P2 / S099 P1
```

### C10 — `Core/DSP/Instruments/InstrumentManager.h:325–347`, **modify**

The Advanced effect's comment block (it said "more effects may follow"), and the new ids
`ADV_FX_FOLD` 2, `ADV_FX_PHASER` 3, `ADV_FX_COMB` 4, `ADV_FX_OCTAVE` 5, with `ADV_FX_COUNT` 6.

```diff
--- a/Core/DSP/Instruments/InstrumentManager.h
+++ b/Core/DSP/Instruments/InstrumentManager.h
@@ -325,24 +325,34 @@
 } instrument_special_writer_t;
 
 /*
- * The Advanced types' effect (S099 P2, user 2026-11-19).
+ * The Advanced types' effect (S099 P2, user 2026-11-19; S109 P2: four more).
  *
  * What:       the fx row (Effect Type, the first cell of the Advanced MIX
  *             page's last screen: fx dpt rte mix): ADV_FX_OFF 0 (no unit, no
  *             effect work), ADV_FX_CHORUS 1 (chr, the BBD chorus,
- *             BbdChorus.h). dpt (Effect Depth), rte (Effect Rate) and mix
- *             (Effect Mix) are the effect's three common rows; the chorus
- *             reads dpt as its mode and depth (BBD_DPT_*).
- * Why:        more effects may follow: each takes the next value and gives
- *             the three rows its own meaning, and the screen stays the same
- *             four cells on every Advanced type.
+ *             BbdChorus.h), and S109 P2's ADV_FX_FOLD 2 (fld), ADV_FX_PHASER
+ *             3 (phs), ADV_FX_COMB 4 (cmb), ADV_FX_OCTAVE 5 (oct; AdvFx.c).
+ *             dpt (Effect Depth), rte (Effect Rate) and mix (Effect Mix) are
+ *             the effect's three common rows; each type gives them its own
+ *             meaning (the chorus reads dpt as its mode and depth,
+ *             BBD_DPT_*; the others: AdvFx.c's header) and its own labels and
+ *             value texts (advFxTypes[], menu.c menu_fxRow()).
+ * Why:        one screen of four cells on every Advanced type, whatever the
+ *             effect. Append only: the byte is stored in every .col / .alk
+ *             file. Every type except off holds the slot's one voice unit.
  * Accessors:  instrumentManager_writeFxType(), instrumentManager_unitsWanted(),
- *             the clx / alx async and sync cases; Colloid/AlkalineParameters.c
- *             (the rows, the inactive cells); MenuText.h fxTypeNames.
+ *             the clx / alx async and sync cases (chr direct, the others
+ *             through advFxTypes[]); instrumentManager_slotAdvFxType();
+ *             Colloid/AlkalineParameters.c (the rows, the inactive cells);
+ *             MenuText.h fxTypeNames.
  */
 #define ADV_FX_OFF        0u
 #define ADV_FX_CHORUS     1u
-#define ADV_FX_COUNT      2u
+#define ADV_FX_FOLD       2u
+#define ADV_FX_PHASER     3u
+#define ADV_FX_COMB       4u
+#define ADV_FX_OCTAVE     5u
+#define ADV_FX_COUNT      6u
 
 #define IM_SPECIAL_WRITER_MASK  0x1Fu
 #define IM_SPECIAL_OSC_MASK     0x60u
```

### C11 — `Core/DSP/Instruments/InstrumentManager.c`, **modify** (15 hunks at step 2)

| Where (this tree) | Action | What |
|---|---|---|
| :21–26 | add | `#include "AdvFx.h"` |
| :754–760 | modify | the claim's comment names the new bind |
| :2505–2514 | modify | the Alkaline's quiet test calls the type's `tailDone()` |
| :2546–2551, :2553–2559 | modify | the Colloid's, with its comment |
| :3174–3181 | add | the four noinline dispatch helpers, after the function that ends at `:3177` and before the itp crossfade queries (`:3179`), so ahead of both users (`instrumentManager_calcSlotAsync()` `:3240`, `instrumentManager_calcSlotSyncBlock()` `:3345`) |
| :3302–3311 | modify | the `alx` async: the chorus direct, the other types through the helper |
| :3324–3332 | modify | the `clx` async, the same |
| :3383–3390 | modify | the `alx` sync |
| :3424–3435 | modify | the `clx` sync |
| :4306–4312 | modify | a comment names the new bind |
| :5610–5641 | modify | `instrumentManager_chorusBind()` → `instrumentManager_advFxBind()`: by the type's row, a re-seed on every type change, the render's invariant |
| :5643–5651 | modify | the seed condition and the invariant's store |
| :5654–5660, :5678–5691 | modify | the writer's comment; the two calls (the bind writes `fxType` itself) |

Notes:
- **The helpers' place matters.** With the record built inline in
  `instrumentManager_calcSlotAsync()`, LTO cloned `Drum_calcVoiceAsync()` differently and its
  per-block path rose 79 → 82 (measured). The helpers keep the async and the mixer to a byte
  test and a call. Their comment says so.
- **The chorus's path keeps its direct calls.** Its only change is the byte test in place of the
  pointer test: async +0, sync +1 a block (measured, §5.3).
- **The invariant** (`fxType != off` exactly while a unit is bound) lets the render test one byte.
  The bind is its only writer, and the slot reset clears both fields.

```diff
--- a/Core/DSP/Instruments/InstrumentManager.c
+++ b/Core/DSP/Instruments/InstrumentManager.c
@@ -21,6 +21,7 @@
 #include "TetraktVoice.h"         /* S096 P1: the runtime member and its entry points */
 #include "KatranVoice.h"          /* S103 P1: the runtime member and its entry points */
 #include "BbdChorus.h"            /* S099 P1: the Advanced types' chorus (unit, control, render) */
+#include "AdvFx.h"                /* S109 P2: the Advanced types' effect table (advFxTypes[]) */
 #include "FxBuffer.h"             /* S096 P1: the voice unit (claim, release, borrow) */
 #include "sequencer.h"            /* S093 P4: seq_trackStepSamples() (read-only) for the
                                    * Alkaline gate */
@@ -754,7 +755,7 @@
  * Why:        the FxBuffer contract: units belong to the slot's runtime. A
  *             Tetrakt's unit is claimed at type assignment; an Advanced type's
  *             follows its chorus_type row (Q-8), also at type assignment here
- *             and then at every fx write (instrumentManager_chorusBind()).
+ *             and then at every fx write (instrumentManager_advFxBind()).
  *             With six Tetrakts, or four plus two Advanced choruses, six of
  *             the twelve units are owned. Six Katrans own all twelve.
  * Inputs:     slot, wanted (0..2; S103 P1: 2 for a Katran).
@@ -2505,10 +2506,12 @@
 
         if (!voice)
             return 1u;
-        /* S099 P1: an Advanced Alkaline's chorus still sounds after the voice
-         * is quiet; it is quiet once the wet tail has passed */
+        /* S099 P1: an Advanced Alkaline's effect still sounds after the voice
+         * is quiet; it is quiet once the wet tail has passed (S109 P2: the
+         * type's own tail, advFxTypes[].tailDone) */
         return (uint8_t)(Alkaline_isQuiet(voice) &&
-                         (!voice->choUnit || bbdChorus_tailDone(voice->choUnit)));
+                         (!voice->choUnit ||
+                          advFx_type(voice->fxType)->tailDone(voice->choUnit)));
     }
     /*
      * S096 P1 SD10: the Tetrakt is quiet when all four layers are idle (a
@@ -2546,6 +2549,8 @@
      * quiet once the chorus has seen BBD_TAIL_BLOCKS quiet blocks
      * (bbdChorus_tailDone()), so a deferred Scene commit does not cut the wet
      * tail (chorus draft §8). A Basic Colloid's choUnit is always NULL.
+     * S109 P2: every effect type has its own tail (advFxTypes[].tailDone:
+     * the comb's follows its feedback).
      */
     if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL) {
         const ColloidVoice *voice = instrumentManager_colloidRuntime(slot);
@@ -2553,7 +2558,8 @@
         if (!voice)
             return 1u;
         return (uint8_t)(Colloid_isQuiet(voice) &&
-                         (!voice->choUnit || bbdChorus_tailDone(voice->choUnit)));
+                         (!voice->choUnit ||
+                          advFx_type(voice->fxType)->tailDone(voice->choUnit)));
     }
     ampEg = instrumentManager_ampEg(slot);
     if (!ampEg)
@@ -3174,8 +3180,55 @@
     default:
         break;
     }
+}
+
+/*
+ * The Advanced types' table path (S109 P2): fld phs cmb oct.
+ *
+ * What:       the block's control record (AdvFx.h adv_fx_ctl_t) from the
+ *             voice, then the type's control (advFxTypes[fxType].control);
+ *             the type's render (renderMono / renderStereo). The Alkaline's
+ *             hz is osc.freq (set by the async just run: slide and Tuning
+ *             in); the Colloid's is 0 (the comb takes the note formula; its
+ *             slew is per oscillator).
+ * Why:        noinline: the record and the indirect call stay out of
+ *             instrumentManager_calcSlotAsync() and mixer_calcNextSampleBlock()
+ *             (where the sync renders are inlined): those two only gain a
+ *             byte test and a call, so LTO's inlining and cloning around
+ *             them do not move (S086 F1; measured: with the record inline,
+ *             Drum_calcVoiceAsync() changed clone and grew 3 a block).
+ * Context:    render (the slot's async / sync), only while fxType is a
+ *             table type (> ADV_FX_CHORUS).
+ */
+static __attribute__((noinline)) void instrumentManager_advFxControlAlk(AlkalineVoice *alk)
+{
+    const adv_fx_ctl_t ctl = { alk->osc.freq, alk->fxDepth, alk->fxRate, alk->fxMix,
+                               Alkaline_isQuiet(alk), alk->vcaDrive, alk->note,
+                               alk->osc.midiFreq };
+
+    advFx_type(alk->fxType)->control(alk->choUnit, &ctl);
+}
+
+static __attribute__((noinline)) void instrumentManager_advFxControlCol(ColloidVoice *col)
+{
+    const adv_fx_ctl_t ctl = { 0.0f, col->fxDepth, col->fxRate, col->fxMix,
+                               Colloid_isQuiet(col), 0u, col->note, col->osc.midiFreq };
+
+    advFx_type(col->fxType)->control(col->choUnit, &ctl);
 }
 
+static __attribute__((noinline)) void instrumentManager_advFxRenderAlk(AlkalineVoice *alk,
+                                                                        int16_t *buf)
+{
+    advFx_type(alk->fxType)->renderMono(alk->choUnit, buf, alk->right);
+}
+
+static __attribute__((noinline)) void instrumentManager_advFxRenderCol(ColloidVoice *col,
+                                                                        int16_t *buf)
+{
+    advFx_type(col->fxType)->renderStereo(col->choUnit, buf, col->right, BBD_SRC_LR);
+}
+
 /*
  * itp crossfade slot queries (S088 P0 §3 Layer 3b; contract in the header).
  *
@@ -3302,10 +3355,18 @@
         AlkalineVoice *const alk = instrumentManager_alkalineRuntime(slot);
 
         Alkaline_calcVoiceAsync(alk);
-        if (alk->choUnit)
+        /* S109 P2: chr keeps its direct call (the Advanced slot's dearest
+         * type: its cost must not move); the other types through the table
+         * (advFxTypes[], AdvFx.c), hz the voice's sounding pitch, set by the
+         * async just run (the comb's tuning). fxType != off exactly while
+         * choUnit is bound (instrumentManager_advFxBind()). */
+        if (alk->fxType == ADV_FX_CHORUS) {
             bbdChorus_control(alk->choUnit, alk->fxDepth, alk->fxRate,
-                              alk->fxMix, BBD_ALK_TONE, alk->vcaDrive,
+                              alk->fxMix, alk->vcaDrive,
                               BBD_ALK_WIDTH(alk->fxDepth), Alkaline_isQuiet(alk));
+        } else if (alk->fxType != ADV_FX_OFF) {
+            instrumentManager_advFxControlAlk(alk);
+        }
         break; }
     case INSTRUMENT_TYPE_ALK:   /* S093 P4: control rate; the audio loop is the sync block */
         Alkaline_calcVoiceAsync(instrumentManager_alkalineRuntime(slot));
@@ -3324,9 +3385,15 @@
         ColloidVoice *const col = instrumentManager_colloidRuntime(slot);
 
         Colloid_calcVoiceAsync(col);
-        if (col->choUnit)
+        /* S109 P2: chr direct, the other types through the table (as the
+         * Alkaline's above); hz 0: the comb takes the note formula from note
+         * and midiFreq (the Colloid's slew is per oscillator) */
+        if (col->fxType == ADV_FX_CHORUS) {
             bbdChorus_control(col->choUnit, col->fxDepth, col->fxRate,
-                              col->fxMix, BBD_COL_TONE, 0u, 127u, Colloid_isQuiet(col));
+                              col->fxMix, 0u, 127u, Colloid_isQuiet(col));
+        } else if (col->fxType != ADV_FX_OFF) {
+            instrumentManager_advFxControlCol(col);
+        }
         break; }
     case INSTRUMENT_TYPE_COL:   /* S095 P2: control rate; the audio loops are the sync block */
         Colloid_calcVoiceAsync(instrumentManager_colloidRuntime(slot));
@@ -3383,8 +3450,11 @@
         AlkalineVoice *const alk = instrumentManager_alkalineRuntime(slot);
 
         Alkaline_calcVoiceSyncBlock(alk, buf, size);
-        if (alk->choUnit)
+        /* S109 P2: chr direct, the other types' mono-in form by the table */
+        if (alk->fxType == ADV_FX_CHORUS)
             bbdChorus_renderAlkaline(alk->choUnit, buf, alk->right);
+        else if (alk->fxType != ADV_FX_OFF)
+            instrumentManager_advFxRenderAlk(alk, buf);
         break; }
     case INSTRUMENT_TYPE_ALK:
         /*
@@ -3424,12 +3494,14 @@
         ColloidVoice *const col = instrumentManager_colloidRuntime(slot);
 
         Colloid_calcVoiceSyncBlock(col, buf, size);
-        if (col->choUnit)
+        if (col->fxType == ADV_FX_CHORUS)
             /* S099 P2: the source follows the route: L-R with the stereo
              * filters (rte str), mid with a mono serial route */
             bbdChorus_renderColloid(col->choUnit, buf, col->right,
                                     (col->route == COL_RTE_STR || col->route >= COL_RTE_COUNT)
                                         ? BBD_SRC_LR : BBD_SRC_MID);
+        else if (col->fxType != ADV_FX_OFF)   /* S109 P2: the other types' stereo form */
+            instrumentManager_advFxRenderCol(col, buf);
         break; }
     case INSTRUMENT_TYPE_TKT:
         /*
@@ -4306,7 +4378,7 @@
  *             is released (the share callback may grow the Effect's share) and
  *             the voice falls back to its mono dry ramp. Then the right-block
  *             pointer follows (stereo only while the unit is held).
- * Why:        the Advanced chorus's rule (instrumentManager_chorusBind()): the
+ * Why:        the Advanced chorus's rule (instrumentManager_advFxBind()): the
  *             unit is held while the stage is selected. The writer runs in the
  *             foreground only: voice_chain is a fixed selector (S101 P3 Q4).
  * Inputs:     slot, want.
@@ -5610,32 +5694,45 @@
 }
 
 /*
- * Bind or release the slot's effect unit (S099 P1; S099 P2: by fx type).
+ * Bind or release the slot's effect unit (S099 P1; S099 P2: by fx type;
+ * S109 P2: by the type's row).
  *
- * What:       fx off: release the slot's unit (fxbuf_voiceRelease(): the
- *             share callback may grow the Effect's share) and clear the
- *             voice's pointer. Any other fx (chr): claim one unit if the slot owns
- *             none (fxbuf_voiceAcquire(), which cannot fail: at most one unit
- *             per slot, twelve for six slots); then, if the unit differs from
- *             the voice's pointer (a new claim, or the first bind after a slot
- *             reset left the pointer NULL), clear and seed it
- *             (bbdChorus_init() at the voice's dpt) and store the pointer.
- *             A dpt change never rebinds: the chorus's centre and depth slew
- *             to the new target.
- * Why:        the brief: the unit is held while the effect type is selected
- *             and released when it is not.
- * Inputs:     slot, fx (clamped, ADV_FX_*), dpt (the voice's fxDepth), unit
- *             (&voice->choUnit), mono (1 for the Alkaline's one-ring form).
- * Context:    foreground only (the FxBuffer share callback).
+ * What:       a type with no unit (off): release the slot's unit
+ *             (fxbuf_voiceRelease(): the share callback may grow the Effect's
+ *             share) and clear the voice's pointer. Any other type: claim one
+ *             unit if the slot owns none (fxbuf_voiceAcquire(), which cannot
+ *             fail: at most one unit per slot, twelve for six slots); then, if
+ *             the unit differs from the voice's pointer (a new claim, or the
+ *             first bind after a slot reset left the pointer NULL) or the type
+ *             differs from the voice's (S109 P2: each type lays the unit out
+ *             its own way), clear and seed it (the type's init at the voice's
+ *             dpt) and store the pointer and the type. A dpt change never
+ *             rebinds: each type slews to the new value.
+ * Why:        the brief: the unit is held while an effect type is selected
+ *             and released when none is. A type change keeps the unit (no
+ *             release and claim, so the bus Effect's share does not move)
+ *             but must not read the last type's state as its own.
+ * Inputs:     slot, fx (clamped, ADV_FX_*), dpt (the voice's fxDepth), type
+ *             (&voice->fxType), unit (&voice->choUnit), mono (1 for the
+ *             Alkaline's form).
+ * Invariant:  *type != ADV_FX_OFF exactly while *unit is bound (the slot
+ *             reset clears both; this is their only writer): the render tests
+ *             the type alone (one byte test chooses chr's direct calls, the
+ *             table or nothing).
+ * Context:    foreground only (the FxBuffer share callback). The render is
+ *             foreground too (FxBuffer.h), so no block sees a half-seeded unit.
  * Accessors:  instrumentManager_writeFxType().
  */
-static void instrumentManager_chorusBind(uint8_t slot, uint8_t fx, uint8_t dpt,
-                                         int16_t **unit, uint8_t mono)
+static void instrumentManager_advFxBind(uint8_t slot, uint8_t fx, uint8_t dpt,
+                                        uint8_t *type, int16_t **unit, uint8_t mono)
 {
-    if (fx == ADV_FX_OFF) {
+    const adv_fx_type_t *const t = advFx_type(fx);
+
+    if (!t->units) {
         if (fxbuf_voiceUnitCount(slot))
             fxbuf_voiceRelease(slot);
         *unit = 0;
+        *type = fx;
         return;
     }
     if (!fxbuf_voiceUnitCount(slot))
@@ -5643,9 +5740,10 @@
     {
         int16_t *const u = fxbuf_voiceUnit(slot, 0u);
 
-        if (u && u != *unit)
-            bbdChorus_init(u, mono, dpt);
+        if (u && (u != *unit || fx != *type))
+            t->init(u, mono, dpt);
         *unit = u;
+        *type = u ? fx : (uint8_t)ADV_FX_OFF;   /* the render's invariant */
     }
 }
 
@@ -5654,7 +5752,8 @@
  * chorus_type). Contract: IM_SPECIAL_FX_TYPE (InstrumentManager.h).
  *
  * What:       clamps the byte to ADV_FX_COUNT - 1, stores it in the slot's
- *             Advanced voice, binds or releases the chorus unit, then refreshes
+ *             Advanced voice, binds or releases the effect unit (S109 P2:
+ *             re-seeds it on a type change), then refreshes
  *             the slot's right-block pointer. A slot whose live type has no
  *             chorus row returns 0 (the generic store then has no member to
  *             write: such a slot never resolves the row; defensive).
@@ -5678,14 +5777,12 @@
     case INSTRUMENT_TYPE_CLX: {
         ColloidVoice *const col = instrumentManager_colloidRuntime(slot);
 
-        col->fxType = fx;
-        instrumentManager_chorusBind(slot, fx, col->fxDepth, &col->choUnit, 0u);
+        instrumentManager_advFxBind(slot, fx, col->fxDepth, &col->fxType, &col->choUnit, 0u);
         break; }
     case INSTRUMENT_TYPE_ALX: {
         AlkalineVoice *const alk = instrumentManager_alkalineRuntime(slot);
 
-        alk->fxType = fx;
-        instrumentManager_chorusBind(slot, fx, alk->fxDepth, &alk->choUnit, 1u);
+        instrumentManager_advFxBind(slot, fx, alk->fxDepth, &alk->fxType, &alk->choUnit, 1u);
         break; }
     default:
         return 0u;
```

### C12 — `Core/Menu/MenuText.h:427–431` and `Core/Menu/menu.c:14022–14023`, **modify**

`fxTypeNames` lists the six types; the assert's message names them. The assert itself already
compares the table with `ADV_FX_COUNT`. These two must land with C10 or the build fails.

```diff
--- a/Core/Menu/MenuText.h
+++ b/Core/Menu/MenuText.h
@@ -427,7 +427,7 @@
  *               3..127 display the number.
  */
 static const char fxTypeNames[][4] = {
-    {2}, {"off"},{"chr"},
+    {6}, {"off"},{"chr"},{"fld"},{"phs"},{"cmb"},{"oct"},
 };
 static const char fxDepthNames[][4] = {
     {3}, {"I  "},{"II "},{"1+2"},
```

```diff
--- a/Core/Menu/menu.c
+++ b/Core/Menu/menu.c
@@ -14020,7 +14101,7 @@
                "katPolarityNames must list + and -");
 /* S099 P1: the chorus lists name every stored value (BbdChorus.h). */
 _Static_assert((sizeof(fxTypeNames) / sizeof(fxTypeNames[0])) - 1u == ADV_FX_COUNT,
-               "fxTypeNames must list off and chr (ADV_FX_*)");
+               "fxTypeNames must list off chr fld phs cmb oct (ADV_FX_*)");
 /* S099 P2: dpt names its first three values, the Juno modes (BBD_DPT_*). */
 _Static_assert((sizeof(fxDepthNames) / sizeof(fxDepthNames[0])) - 1u == BBD_DPT_VAR,
                "fxDepthNames must name dpt 0 .. BBD_DPT_VAR - 1 (I II 1+2)");
```

### C13 — `tools/dsp_test/modules/advfx.c`, **add** (new file)

The host laws ADV-MIX0 … ADV-TEXT (plan §8.1) on the real source text: AdvFx.c, its tables, the
chorus for the table's `chr` row, AlkalineControl.h, MidiPitch.h, and the `ADV_FX_*` ids taken
from InstrumentManager.h by `grep`.

`tools/dsp_test/modules/advfx.c` (589 lines):

```c
/*
 * advfx.c - host laws for the Advanced effect types fld phs cmb oct (S109 P2).
 *
 * What:       builds the real AdvFx.c (extract.py --body, with AdvFx.h,
 *             AdvFxTables.*, the chorus for the table's chr row,
 *             AlkalineControl.h, MidiPitch.h and the ADV_FX_* ids from
 *             InstrumentManager.h) and checks:
 *               ADV-MIX0  mix 0 is the input exactly, every type, both forms
 *                         (the Alkaline's mono-in, the Colloid's stereo), at
 *                         random dpt / rte, over 64 blocks of noise.
 *               ADV-FLD   the fold kernel (adv_fldFold()) against a double
 *                         reference of the WFd Tri law: tri(x d + bias) -
 *                         bias, over 1 / (1 + |bias|), within 2 LSB, at every
 *                         drive and bias the control makes; a zero input
 *                         folds to exactly 0.
 *               ADV-PHS   the chain is all-pass: at full wet and no feedback,
 *                         the wet ((L - R) / 2gw) carries the input's energy
 *                         within 3 %; the coefficient lands on the control's
 *                         target at the block's end.
 *               ADV-CMB   the loop's period (the first two echoes' centroids
 *                         of an impulse) is T = fs / f: 0.05 sample on the
 *                         Alkaline (hz), 0.25 on the half-rate Colloid (the
 *                         note formula); rte 127 is +24 semitones (T / 4);
 *                         tailDone() is 0 until the T60 tail has passed, and
 *                         the level left then is below -60 dB of the first
 *                         echo's.
 *               ADV-TUNE  the comb's pitch: the impulse response's resonance
 *                         at full feedback is within 3 cents of f from 41.2
 *                         Hz to 3.52 kHz, both forms (the pole's phase delay
 *                         at the fundamental, advCmbTau[]).
 *               ADV-OCT   each interval stop: head 1 moves r ring samples
 *                         per ring sample (1e-3); a 220 Hz sine's wet (out -
 *                         in) has its energy in the half-band about 220 r Hz,
 *                         at least 15 dB over the half-band about 220 Hz;
 *                         no step in the wet exceeds 1.5 x a clean sine's at
 *                         220 r Hz + 100 (no splice click); both forms.
 *               ADV-INIT  init clears all FXBUF_VOICE_UNIT_BYTES and seeds a
 *                         dry first block (no control yet).
 *               ADV-TEXT  the value texts of the rows each type renames.
 * Why:        the types' laws as the plan states them
 *             (S109_P2_EXPANDED_ADV_FX.md), each on the real source text.
 * Breaks:     tools/dsp_test/Makefile advfx: four sed breaks, each must fail
 *             its own law (the fold's DC term, the comb's read position, the
 *             shifter's crossfade, the shifter's direction).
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
#include "AlkalineControl.host.h"
#include "MidiPitch.host.h"
#include "AdvFx.host.h"
#include "AdvFxTables.host.h"
#include "BbdChorusTables.host.h"
#include "BbdChorus.host.h"
#include "AdvFxTables.host.c"
#include "BbdChorusTables.host.c"
#include "BbdChorus.host.c"
#include "AdvFx.host.c"

#define BLK OUTPUT_DMA_SIZE

enum { G_MIX0, G_FLD, G_PHS, G_CMB, G_TUNE, G_OCT, G_INIT, G_TEXT, G_N };
static const char *g_name[G_N] = { "ADV-MIX0", "ADV-FLD ", "ADV-PHS ", "ADV-CMB ",
                                   "ADV-TUNE", "ADV-OCT ", "ADV-INIT", "ADV-TEXT" };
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

/* one block of a type on a form: control, then render in place */
static void run_block(const adv_fx_type_t *t, uint8_t mono, const adv_fx_ctl_t *c,
                      int16_t *l, int16_t *r)
{
	t->control(unit, c);
	if (mono)
		t->renderMono(unit, l, r);
	else
		t->renderStereo(unit, l, r, BBD_SRC_LR);
}

/* -------------------------------------------------------------- ADV-MIX0 */
static void test_mix0(void)
{
	for (uint8_t fx = ADV_FX_FOLD; fx < ADV_FX_COUNT; fx++) {
		const adv_fx_type_t *t = advFx_type(fx);

		for (uint8_t mono = 0u; mono < 2u; mono++) {
			t->init(unit, mono, 0u);
			for (uint32_t b = 0u; b < 64u; b++) {
				int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
				const adv_fx_ctl_t c = ctl((uint8_t)(rnd() & 127u), (uint8_t)(rnd() & 127u),
				                           0u, (b & 1u) ? 0.0f : 220.0f);

				for (uint32_t i = 0u; i < BLK; i++) {
					l[i] = l0[i] = noise(20000);
					r[i] = r0[i] = mono ? 0 : noise(20000);
				}
				run_block(t, mono, &c, l, r);
				for (uint32_t i = 0u; i < BLK; i++) {
					if (l[i] != l0[i])
						fail(G_MIX0, mono ? "mono L not the input" : "stereo L not the input",
						     l[i], l0[i]);
					if (r[i] != (mono ? l0[i] : r0[i]))
						fail(G_MIX0, mono ? "mono R not the input" : "stereo R not the input",
						     r[i], mono ? l0[i] : r0[i]);
				}
			}
		}
	}
}

/* --------------------------------------------------------------- ADV-FLD */
static double fld_ref(int32_t x, double depth, double bias)
{
	const double u = (double)x / 32768.0 * depth + 1.0 + bias;
	double m = fmod(u + 2.0, 4.0);

	if (m < 0.0)
		m += 4.0;
	return (fabs(m - 2.0) - (1.0 + bias)) * 32767.0 / (1.0 + fabs(bias));
}

static void test_fld(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_FOLD);

	for (uint32_t dpt = 0u; dpt < 128u; dpt += 3u)
		for (uint32_t rte = 0u; rte < 128u; rte += 7u) {
			const adv_fx_ctl_t c = ctl((uint8_t)dpt, (uint8_t)rte, 127u, 0.0f);
			const AdvFld *s = ADV_STATE(AdvFld, unit);
			double bias = 0.3 * ((double)rte - 64.0) / 63.0;

			bias = fmin(fmax(bias, -0.3), 0.3);
			t->init(unit, 1u, 0u);
			t->control(unit, &c);    /* d0 = 0: no ramp, d = d1 */
			if (adv_fldFold(s->d, 0, s->b, s->g) != 0)
				fail(G_FLD, "silence does not fold to 0", adv_fldFold(s->d, 0, s->b, s->g), 0);
			for (uint32_t k = 0u; k < 200u; k++) {
				const int32_t x = noise(32767);
				const double ref = fld_ref(x, (double)s->d / 8388608.0, bias);
				const int32_t got = adv_fldFold(s->d, x, s->b, s->g);

				if (fabs((double)got - ref) > 2.0)
					fail(G_FLD, "fold against the Tri law", got, ref);
			}
		}
}

/* --------------------------------------------------------------- ADV-PHS */
static void test_phs(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_PHASER);
	double ex = 0.0, ev = 0.0;
	const AdvPhs *s = ADV_STATE(AdvPhs, unit);

	t->init(unit, 1u, 0u);
	for (uint32_t b = 0u; b < 2048u; b++) {
		int16_t l[BLK], r[BLK], x[BLK];
		const adv_fx_ctl_t c = ctl(0u, 40u, 127u, 0.0f);    /* depth 0, no feedback */

		for (uint32_t i = 0u; i < BLK; i++)
			l[i] = x[i] = noise(8000);
		run_block(t, 1u, &c, l, r);
		if (b >= 64u)
			for (uint32_t i = 0u; i < BLK; i++) {
				const double v = ((double)l[i] - (double)r[i]) / (2.0 * s->gw);

				ex += (double)x[i] * x[i];
				ev += v * v;
			}
	}
	if (fabs(ev / ex - 1.0) > 0.03)
		fail(G_PHS, "the chain's energy (all-pass)", ev / ex, 1.0);
	/* the ramp lands: after a block at depth 64, a is the control's target */
	for (uint32_t b = 0u; b < 300u; b++) {
		int16_t l[BLK] = { 0 }, r[BLK];
		const adv_fx_ctl_t c = ctl(64u, 90u, 64u, 0.0f);
		float aT;

		t->control(unit, &c);
		aT = s->a + s->da * (float)BLK;
		t->renderMono(unit, l, r);
		if (fabsf(s->a - aT) > 1e-5f)
			fail(G_PHS, "the coefficient at the block's end", s->a, aT);
		if (s->a <= -1.0f || s->a >= 1.0f)
			fail(G_PHS, "the coefficient out of (-1, 1)", s->a, 0);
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
static void cmb_run(uint8_t mono, float hz, uint16_t midiFreq, uint8_t rte, uint8_t dpt,
                    uint32_t *doneAt)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_COMB);
	adv_fx_ctl_t c = ctl(dpt, rte, 127u, hz);

	c.midiFreq = midiFreq;
	t->init(unit, mono, 0u);
	{
		int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

		run_block(t, mono, &c, l, r);   /* the glide to the note's delay */
		run_block(t, mono, &c, l, r);
	}
	*doneAt = 0u;
	for (uint32_t b = 0u; b < 2048u; b++) {
		int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

		if (b == 0u) {
			l[0] = 16000;
			r[0] = 16000;
		}
		c.quiet = (uint8_t)(b > 0u);
		run_block(t, mono, &c, l, r);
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
	uint32_t doneAt;
	const double T441 = (double)REAL_FS / 441.0;
	double got;

	cmb_run(1u, 441.0f, 0u, 64u, 127u, &doneAt);
	got = cmb_period(T441);
	if (fabs(got - T441) > 0.05)
		fail(G_CMB, "Alkaline period at fs / 441", got, T441);
	cmb_run(1u, 441.0f, 0u, 127u, 127u, &doneAt);
	got = cmb_period(T441 / 4.0);
	if (fabs(got - T441 / 4.0) > 0.05)
		fail(G_CMB, "Alkaline rte 127: period T / 4 (+24)", got, T441 / 4.0);
	/* the note formula: A4 (note 63 + coarse 69 - 63) at the fine centre */
	cmb_run(0u, 0.0f, (uint16_t)((69u << 8) | 63u), 64u, 127u, &doneAt);
	{
		const double T = (double)REAL_FS / (440.0 * (double)midiPitch_detune(63u));

		got = cmb_period(T);
		if (fabs(got - T) > 0.25)
			fail(G_CMB, "Colloid period at fs / f(note)", got, T);
	}
	/* the tail (dpt 110: fb 0.72, T60 about 263 blocks at 110 Hz): done no
	 * sooner than the estimate; the level left then is below -60 dB of the
	 * first echo's */
	cmb_run(1u, 110.0f, 0u, 64u, 110u, &doneAt);
	{
		const uint16_t tail = ADV_STATE(AdvCmb, unit)->h.tail;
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

/* the comb's pitch: the impulse response's resonance at full feedback is
 * within 3 cents of f from 41.2 Hz to 3.52 kHz, both forms (the peak finder
 * reads a low-Q resonance slightly low: measured -2.3 cents at 3.52 kHz on
 * the full-rate form) */
static void test_tune(void)
{
	static double y[32768];
	static const double fs[] = { 41.2, 55.0, 110.0, 220.0, 440.0, 880.0, 1760.0, 2637.0, 3520.0 };
	const adv_fx_type_t *t = advFx_type(ADV_FX_COMB);

	for (uint8_t mono = 0u; mono < 2u; mono++)
		for (uint32_t k = 0u; k < sizeof(fs) / sizeof(fs[0]); k++) {
			adv_fx_ctl_t c = ctl(127u, 64u, 127u, (float)fs[k]);

			t->init(unit, mono, 0u);
			{
				int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

				run_block(t, mono, &c, l, r);
				run_block(t, mono, &c, l, r);
			}
			for (uint32_t b = 0u; b < 32768u / BLK; b++) {
				int16_t l[BLK] = { 0 }, r[BLK] = { 0 };

				if (b == 0u) {
					l[0] = 16000;
					r[0] = 16000;
				}
				run_block(t, mono, &c, l, r);
				for (uint32_t i = 0u; i < BLK; i++)
					y[b * BLK + i] = (b == 0u && i == 0u) ? 0.0 : (double)l[i];
			}
			{
				const double cents = 1200.0 * log2(res_peak(y, 32768u, fs[k]) / fs[k]);

				if (fabs(cents) > 3.0)
					fail(G_TUNE, mono ? "full rate: resonance off f (cents)"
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

static void test_oct(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
	static double wet[BLK * 256u];
	const double f0 = 220.0;

	for (uint8_t mono = 0u; mono < 2u; mono++)
		for (uint32_t k = 0u; k < 7u; k++) {
			const uint8_t dpt = (uint8_t)((k * 128u + 127u) / 7u - 9u);   /* inside stop k */
			const double r = pow(2.0, (double)advOctStops[k] / 12.0);
			const adv_fx_ctl_t c = ctl(dpt, 64u, 127u, 0.0f);
			const AdvOct *s = ADV_STATE(AdvOct, unit);
			uint32_t n = 0u;
			double ph = 0.0;

			if (((uint32_t)dpt * 7u) >> 7 != k)
				fail(G_OCT, "test's dpt outside the stop", dpt, k);
			t->init(unit, mono, 0u);
			t->control(unit, &c);
			/* the head's rate: away from a splice, head 1's read position
			 * moves r ring samples per ring sample */
			{
				const uint32_t wq = ADV_OCT_W << 16;
				uint32_t p = 0x40000000u;
				const double d0 = (double)(((uint64_t)p * wq) >> 32) / 65536.0;
				double d1;

				p += (uint32_t)s->dph;
				d1 = (double)(((uint64_t)p * wq) >> 32) / 65536.0;
				if (fabs((1.0 - (d1 - d0)) - r) > 1e-3)
					fail(G_OCT, "head rate", 1.0 - (d1 - d0), r);
			}
			for (uint32_t b = 0u; b < 320u; b++) {
				int16_t l[BLK], r2[BLK], x[BLK];

				for (uint32_t i = 0u; i < BLK; i++) {
					x[i] = (int16_t)lrint(8000.0 * sin(ph));
					ph += 2.0 * M_PI * f0 / (double)REAL_FS;
					l[i] = x[i];
					r2[i] = x[i];
				}
				run_block(t, mono, &c, l, r2);
				if (b >= 64u)
					for (uint32_t i = 0u; i < BLK; i++)
						wet[n++] = (double)l[i] - (double)x[i];
			}
			/* the wet's energy sits nearer f0 r than f0: the half-bands
			 * either side of the midpoint, 15 dB apart at least (a two-head
			 * shifter's tone is a line set f0 + m f_w under an envelope at
			 * f0 r, f_w the window rate: a single bin at f0 r can fall
			 * between lines) */
			{
				const double fe = f0 * r, h = 0.5 * fabs(fe - f0);
				const double eS = band_energy(wet, n, fe - h, fe + h);
				const double eD = band_energy(wet, n, f0 - h, f0 + h);

				if (eS < 31.6 * eD)
					fail(G_OCT, mono ? "mono: shifted band not 15 dB over the input's"
					                 : "stereo: shifted band not 15 dB over the input's",
					     10.0 * log10(eS / (eD + 1e-9)), 15.0);
			}
			/* no splice click: the wet's largest step is within 1.5 x a
			 * clean 8,000 sine's at f0 r, + 100 (the crossfade zeroes each
			 * head where it jumps) */
			{
				const double lim = 1.5 * 8000.0 * 2.0 * M_PI * f0 * r / (double)REAL_FS + 100.0;
				double big = 0.0;

				for (uint32_t i = 1u; i < n; i++)
					big = fmax(big, fabs(wet[i] - wet[i - 1u]));
				if (big > lim)
					fail(G_OCT, "a step in the wet above a clean sine's (a splice click)", big, lim);
			}
		}
}

/* -------------------------------------------------------------- ADV-INIT */
static void test_init(void)
{
	for (uint8_t fx = ADV_FX_FOLD; fx < ADV_FX_COUNT; fx++) {
		const adv_fx_type_t *t = advFx_type(fx);

		for (uint8_t mono = 0u; mono < 2u; mono++) {
			int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];

			memset(unit, 0x5A, sizeof(unit));
			t->init(unit, mono, 70u);
			for (uint32_t i = 0u; i < ADVFX_STATE_OFS; i++)
				if (unit[i] != 0)
					fail(G_INIT, "ring not cleared", i, unit[i]);
			for (uint32_t i = 0u; i < BLK; i++) {
				l[i] = l0[i] = noise(20000);
				r[i] = r0[i] = mono ? 0 : noise(20000);
			}
			if (mono)
				t->renderMono(unit, l, r);
			else
				t->renderStereo(unit, l, r, BBD_SRC_LR);
			for (uint32_t i = 0u; i < BLK; i++)
				if (l[i] != l0[i] || r[i] != (mono ? l0[i] : r0[i]))
					fail(G_INIT, "first block (no control) not dry", fx, i);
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

static void test_text(void)
{
	expect_text(ADV_FX_FOLD, ADVFX_ROW_RTE, 64u, "  0");
	expect_text(ADV_FX_FOLD, ADVFX_ROW_RTE, 0u, "-64");
	expect_text(ADV_FX_FOLD, ADVFX_ROW_RTE, 127u, "+63");
	expect_text(ADV_FX_COMB, ADVFX_ROW_DPT, 63u, "  0");
	expect_text(ADV_FX_COMB, ADVFX_ROW_DPT, 0u, "-63");
	expect_text(ADV_FX_COMB, ADVFX_ROW_DPT, 127u, "+64");
	expect_text(ADV_FX_COMB, ADVFX_ROW_RTE, 64u, "  0");
	expect_text(ADV_FX_COMB, ADVFX_ROW_RTE, 127u, "+24");
	expect_text(ADV_FX_COMB, ADVFX_ROW_RTE, 0u, "-24");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 0u, "-24");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 40u, " -5");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 64u, " +7");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 127u, "+24");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 127u, "+25");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_DPT, 2u, "  2");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_MIX, 100u, "100");
}

int main(void)
{
	test_mix0();
	test_fld();
	test_phs();
	test_cmb();
	test_tune();
	test_oct();
	test_init();
	test_text();
	for (int g = 0; g < G_N; g++)
		printf("advfx %s failures: %u\n", g_name[g], g_fail[g]);
	return 0;
}
```

### C14 — `tools/dsp_test/Makefile`, **modify** (4 hunks)

- **:79–81, :88–90:** `advfx advfx_tables advfx_cpu_check` join the phony list, and `advfx
  advfx_tables` join `all`.
- **:123–125:** the `advfx` target: the extraction, the build, the run, and the four breaks.
  Each break checks that its `sed` applied (`cmp`, or a count for the comb's two forms) and that
  its own law fails.
- **:179–181:** `advfx_tables` (the generator's `--check`) and `advfx_cpu_check`.

```diff
--- a/tools/dsp_test/Makefile
+++ b/tools/dsp_test/Makefile
@@ -79,6 +79,7 @@
         tetrakt tetrakt_tables tetrakt_cpu_check katran katran_tables katran_cpu_check \
         drum \
         distortion dist_makeup_table scene_identity pat4_trackhdr liverec_hold chorus chorus_tables voice_space \
+        advfx advfx_tables advfx_cpu_check \
         seq_scenemask im_typeguard scene_targets scene_gen scene_replaced gen_engine menu_genfield \
         gen_arp host_metadata storage_family library_init
 all: oscillator modulation voice_control vc_strip sequencer seq_steplen seq_conditions seq_tempo seq_rollclass instrument_manager im_trigger samples \
@@ -88,6 +89,7 @@
      katran katran_tables \
      drum \
      buscomp scene_identity pat4_trackhdr liverec_hold chorus chorus_tables voice_space \
+     advfx advfx_tables \
      seq_scenemask im_typeguard scene_targets scene_gen scene_replaced gen_engine menu_genfield \
      gen_arp host_metadata storage_family library_init
 
@@ -123,6 +125,57 @@
 	@if ./build/voice_space_break_floor >/dev/null 2>&1; then \
 	  echo "voice_space_break_floor: FAILED (a tap below one block not caught)"; exit 1; \
 	else echo "voice_space_break_floor: caught (laws SP-RING / SP-MIN fail as expected)"; fi
+
+# S109 P2: the Advanced effect types fld phs cmb oct (modules/advfx.c, laws
+# ADV-MIX0 .. ADV-TEXT) and four breaks, each must fail its own law:
+#   fld   the fold's DC term dropped (y = a, not a - b)            -> ADV-FLD
+#   cmb   the comb's read one sample late (posq - 65536 at entry)  -> ADV-CMB
+#   oct   the shifter's crossfade removed (head 1 alone)           -> ADV-OCT
+#   dir   the shifter's direction reversed (dph's sign)            -> ADV-OCT
+advfx: | $(GEN)
+	grep -E '^#define ADV_FX_' $(ROOT)/Core/DSP/Instruments/InstrumentManager.h > $(GEN)/advfx_ids.host.h
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Alkaline/AlkalineControl.h --body --out $(GEN)/AlkalineControl.host.h
+	$(EX) --src $(ROOT)/Core/MIDI/MidiPitch.h --body --out $(GEN)/MidiPitch.host.h
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFx.h --body --out $(GEN)/AdvFx.host.h
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFx.c --body --out $(GEN)/AdvFx.host.c
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFxTables.h --body --out $(GEN)/AdvFxTables.host.h
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFxTables.c --body --out $(GEN)/AdvFxTables.host.c
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorus.h --body --out $(GEN)/BbdChorus.host.h
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorus.c --body --out $(GEN)/BbdChorus.host.c
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorusTables.h --body --out $(GEN)/BbdChorusTables.host.h
+	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorusTables.c --body --out $(GEN)/BbdChorusTables.host.c
+	$(HOSTCC) $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx -lm
+	./build/advfx
+	mkdir -p build/break_adv_fld build/break_adv_cmb build/break_adv_oct
+	sed 's/const int32_t y = ((f < 0) ? -f : f) - b;/const int32_t y = ((f < 0) ? -f : f);/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_fld/AdvFx.host.c
+	@! cmp -s $(GEN)/AdvFx.host.c build/break_adv_fld/AdvFx.host.c || { echo "advfx_break_fld: sed did not apply"; exit 1; }
+	$(HOSTCC) -Ibuild/break_adv_fld $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_fld -lm
+	@if ./build/advfx_break_fld | grep -q 'ADV-FLD  failures: [1-9]'; then \
+	  echo "advfx_break_fld: caught (law ADV-FLD fails as expected)"; \
+	else echo "advfx_break_fld: FAILED"; exit 1; fi
+	sed 's/uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq;/uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq - 65536u;/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_cmb/AdvFx.host.c
+	@test $$(grep -c 's->tq - 65536u;' build/break_adv_cmb/AdvFx.host.c) -eq 2 || { echo "advfx_break_cmb: sed did not apply to both forms"; exit 1; }
+	$(HOSTCC) -Ibuild/break_adv_cmb $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_cmb -lm
+	@if ./build/advfx_break_cmb | grep -q 'ADV-CMB  failures: [1-9]'; then \
+	  echo "advfx_break_cmb: caught (law ADV-CMB fails as expected)"; \
+	else echo "advfx_break_cmb: FAILED"; exit 1; fi
+	sed 's/h1_ + (((h2_ - h1_) \* ((v_ < 0) ? -v_ : v_)) >> 15);/h1_ + 0 * (h2_ + v_);/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_oct/AdvFx.host.c
+	@! cmp -s $(GEN)/AdvFx.host.c build/break_adv_oct/AdvFx.host.c || { echo "advfx_break_oct: sed did not apply"; exit 1; }
+	$(HOSTCC) -Ibuild/break_adv_oct $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_oct -lm
+	@if ./build/advfx_break_oct | grep -q 'ADV-OCT  failures: [1-9]'; then \
+	  echo "advfx_break_oct: caught (law ADV-OCT fails as expected)"; \
+	else echo "advfx_break_oct: FAILED"; exit 1; fi
+	mkdir -p build/break_adv_dir
+	sed 's/s->dph = (int32_t)((1.0f - r) \*/s->dph = (int32_t)((r - 1.0f) */' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_dir/AdvFx.host.c
+	@! cmp -s $(GEN)/AdvFx.host.c build/break_adv_dir/AdvFx.host.c || { echo "advfx_break_dir: sed did not apply"; exit 1; }
+	$(HOSTCC) -Ibuild/break_adv_dir $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_dir -lm
+	@if ./build/advfx_break_dir | grep -q 'ADV-OCT  failures: [1-9]'; then \
+	  echo "advfx_break_dir: caught (law ADV-OCT fails as expected)"; \
+	else echo "advfx_break_dir: FAILED"; exit 1; fi
 
 # S099 P1: the BBD chorus (laws CH-TAP .. CH-HALF) and three breaks.
 # S101: the half-rate Alkaline (BBD_ALK_HALF_RATE, law CH-AHALF and the
@@ -179,6 +232,15 @@
 
 chorus_tables:
 	cd $(ROOT) && python3 tools/chorus/gen_chorus_tables.py --check
+
+# S109 P2: the Advanced effects' tables (the phaser's sweep, the comb's pole
+# delay fit) against their generator; the types' cost against the chorus on
+# the linked image (advfx_cpu.py: every type <= chr on its engine).
+advfx_tables:
+	cd $(ROOT) && python3 tools/chorus/gen_advfx_tables.py --check
+
+advfx_cpu_check:
+	python3 advfx_cpu.py --elf $(FW_ELF)
 
 $(GEN):
 	mkdir -p $(GEN)
```

### C15 — `tools/dsp_test/advfx_cpu.py`, **add** (new file)

The CPU gate (plan §2.2). It exits 1 if a type exceeds the chorus on its engine, if a
function's loop count is not the expected one, or if the chorus gains a divide.

`tools/dsp_test/advfx_cpu.py` (156 lines):

```python
#!/usr/bin/env python3
"""The Advanced effect types' cost against the chorus, per engine (S109 P2).

What:       from the linked firmware ELF, each type's per-sample cost on each
            engine:
              loops / rate + (control + render entry + dispatch) / 32
            loops: the type's render loops (elf_looppath.py --cond-heads
            --in-range), rate the output samples one pass renders (2 for the
            half-rate forms); control, render entry: elf_blockpath.py; the
            dispatch: the table types' noinline helpers in InstrumentManager.c
            (instrumentManager_advFxControlAlk / Col, ..RenderAlk / Col).
            The chorus (chr) is composed as colloid_cpu.py composes it: the
            Colloid's dearer source form max(A + B, LR1 + LR2) / 2, the
            Alkaline's three half-rate passes / 2 (BBD_ALK_HALF_RATE,
            BbdChorus.h), plus bbdChorus_control and the render entry / 32.
            Each divide in a type's control or render adds VDIV_CYCLES (14)
            / 32: the project counts a VDIV as 14 cycles beside the
            instructions, and the chorus has none (asserted), so the sum
            only makes a type dearer.
            The call sites in the slot's async and sync (inlined into
            instrumentManager_calcSlotAsync() and mixer_calcNextSampleBlock())
            are not counted on either side: the chorus's (its argument setup,
            22 .. 25 a block) is longer than a table type's (a byte test and a
            call), so leaving both out understates the chorus, not the types
            (measured on the disassembly: baselines/s109/p2/advfx_cpu.txt).
            Prints the chorus and every type on both engines.
Why:        the Advanced slot is charged for its dearest type; S109 P2 adds
            four types under the rule that none costs more than the chorus on
            its engine (constant CPU, no new charge).
Inputs:     --elf PATH.
Outputs:    one line per engine and type; exit 1 when a type exceeds the
            chorus on its engine, or a function's loop count is not the one
            expected (a layout change to re-check by hand).
Accessors:  make -C tools/dsp_test advfx_cpu_check.
Affiliates: colloid_cpu.py (the chorus's Colloid form), elf_looppath.py,
            elf_blockpath.py; AdvFx.c (the loops' forms and rates).
"""
import argparse
import os
import re
import sys

import elf_blockpath as B
import elf_looppath as E

FRAMES = 32
HERE = os.path.dirname(os.path.abspath(__file__))
CHORUS_H = os.path.join(HERE, '..', '..', 'Core', 'DSP', 'Instruments', 'Chorus',
                        'BbdChorus.h')

# (type, mono render, stereo render, control, loops expected (mono, stereo),
#  output samples per pass (mono, stereo)): AdvFx.c
TYPES = (
    ('fld', 'adv_fldRenderMono', 'adv_fldRenderStereo', 'adv_fldControl', (1, 1), (1, 1)),
    ('phs', 'adv_phsRenderMono', 'adv_phsRenderStereo', 'adv_phsControl', (1, 1), (1, 1)),
    ('cmb', 'adv_cmbRenderMono', 'adv_cmbRenderStereo', 'adv_cmbControl', (1, 1), (1, 2)),
    ('oct', 'adv_octRenderMono', 'adv_octRenderStereo', 'adv_octControl', (1, 1), (2, 2)),
)
HELPERS = {
    'alx': ('instrumentManager_advFxControlAlk', 'instrumentManager_advFxRenderAlk'),
    'clx': ('instrumentManager_advFxControlCol', 'instrumentManager_advFxRenderCol'),
}


def define(name):
    m = re.search(r'^#define\s+' + name + r'\s+(\d+)', open(CHORUS_H).read(), re.M)
    return int(m.group(1)) if m else 0


def loops(elf, sym):
    """The frame loops' longest paths, longest first (fragments under 15
    instructions, the guard refreshes' out-of-line jumps, are not loops)."""
    r = E.rows(elf, sym)
    idx = {a: i for i, (a, _, _) in enumerate(r)}
    heads = sorted({E.target(ops) for (a, op, ops) in r
                    if E.BRANCH.match(op) and E.target(ops) is not None
                    and E.target(ops) <= a and E.target(ops) in idx
                    and op not in E.UNCOND})
    closer = {}
    for i, (a, op, ops) in enumerate(r):
        t = E.target(ops) if E.BRANCH.match(op) else None
        if t in heads and t <= a:
            closer[t] = max(closer.get(t, 0), i)
    out = []
    for h in heads:
        p = E.loop_paths(r, idx, h, closer[h])
        if p:
            out.append(max(x[0] for x in p))
    return sorted([n for n in out if n >= 15], reverse=True)


def block(elf, sym):
    return B.block_path(elf, sym)[0]


DIV = re.compile(r'\s(vdiv\S*|sdiv|udiv)\s')
VDIV_CYCLES = 14


def divides(elf, sym):
    """The divides in the function (each on the per-block path: the control
    functions have no loop), charged VDIV_CYCLES each."""
    return sum(1 for (_, op, _) in E.rows(elf, sym) if DIV.match(' ' + op + ' '))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--elf', required=True)
    a = ap.parse_args()
    fail = False
    ctl = block(a.elf, 'bbdChorus_control')
    if divides(a.elf, 'bbdChorus_control') or divides(a.elf, 'bbdChorus_renderColloid') \
            or divides(a.elf, 'bbdChorus_renderAlkaline'):
        sys.exit('advfx_cpu.py: the chorus has a divide: charge it below')
    # the chorus, as colloid_cpu.py composes the Colloid's
    ch = loops(a.elf, 'bbdChorus_renderColloid')
    if len(ch) != 4:
        sys.exit(f'advfx_cpu.py: bbdChorus_renderColloid has {len(ch)} loops, not 4')
    rate_c = 2.0 if define('BBD_COL_HALF_RATE') else 1.0
    chr_c = (max(ch[0] + ch[3], ch[1] + ch[2]) / rate_c
             + (ctl + block(a.elf, 'bbdChorus_renderColloid')) / FRAMES)
    ah = loops(a.elf, 'bbdChorus_renderAlkaline')
    if len(ah) != 3:
        sys.exit(f'advfx_cpu.py: bbdChorus_renderAlkaline has {len(ah)} loops, not 3')
    rate_a = 2.0 if define('BBD_ALK_HALF_RATE') else 1.0
    chr_a = sum(ah) / rate_a + (ctl + block(a.elf, 'bbdChorus_renderAlkaline')) / FRAMES
    chorus = {'alx': chr_a, 'clx': chr_c}
    print(f'alx chr: loops {"+".join(map(str, ah))} / {rate_a:g} + (control {ctl} + render '
          f'{block(a.elf, "bbdChorus_renderAlkaline")}) / {FRAMES} = {chr_a:.2f}')
    print(f'clx chr: loops max({ch[0]}+{ch[3]}, {ch[1]}+{ch[2]}) / {rate_c:g} + (control {ctl} '
          f'+ render {block(a.elf, "bbdChorus_renderColloid")}) / {FRAMES} = {chr_c:.2f}')
    for name, mono, stereo, control, want, rate in TYPES:
        c = block(a.elf, control)
        for eng, fn, k, n in (('alx', mono, 0, want[0]), ('clx', stereo, 1, want[1])):
            lp = loops(a.elf, fn)
            if len(lp) != n:
                print(f'{eng} {name}: {fn} has {len(lp)} loops, not {n}')
                fail = True
                continue
            hc, hr = (block(a.elf, h) for h in HELPERS[eng])
            rb = block(a.elf, fn)
            nd = divides(a.elf, control) + divides(a.elf, fn)
            total = (sum(lp) / rate[k] + (c + rb + hc + hr) / FRAMES
                     + nd * VDIV_CYCLES / FRAMES)
            note = ''
            if total > chorus[eng]:
                note = f'  OVER the chorus ({chorus[eng]:.2f})'
                fail = True
            print(f'{eng} {name}: loops {"+".join(map(str, lp))} / {rate[k]} + (control {c} '
                  f'+ render {rb} + dispatch {hc}+{hr}) / {FRAMES}'
                  f' + {nd} VDIV x {VDIV_CYCLES} / {FRAMES} = {total:.2f}{note}')
    sys.exit(1 if fail else 0)


if __name__ == '__main__':
    main()
```

---

## 4. Step 3: the menu and the comments (C16–C19)

### C16 — `instrumentManager_slotAdvFxType()`: `InstrumentManager.h:1041–1046`, **add**; `InstrumentManager.c:4359–4363`, **add**

The slot's effect type for the menu (`ADV_FX_OFF` for any slot that is not `clx` / `alx`).

```diff
--- a/Core/DSP/Instruments/InstrumentManager.h
+++ b/Core/DSP/Instruments/InstrumentManager.h
@@ -1041,6 +1051,17 @@
  * Affiliates: voiceFold_process() (the same clamp).
  */
 uint8_t instrumentManager_slotFoldType(uint8_t slot);
+/*
+ * A slot's Advanced effect type (S109 P2).
+ *
+ * What:       the Advanced Colloid's or Alkaline's fxType (ADV_FX_*);
+ *             ADV_FX_OFF for any other slot.
+ * Why:        the menu names the fx rows (dpt rte mix) and their values by
+ *             the type (advFxTypes[].label3 / label8 / valueText3).
+ * Inputs:     slot.  Outputs: ADV_FX_*.
+ * Accessors:  menu_fxRow() (menu.c).
+ */
+uint8_t instrumentManager_slotAdvFxType(uint8_t slot);
 /*
  * Whether a slot holds a Colloid in a mono route (S103 P6).
  *
```

```diff
--- a/Core/DSP/Instruments/InstrumentManager.c
+++ b/Core/DSP/Instruments/InstrumentManager.c
@@ -4359,6 +4431,18 @@
         ? transient->waveform : (uint8_t)(VOICE_FOLD_COUNT - 1u);
 }
 
+uint8_t instrumentManager_slotAdvFxType(uint8_t slot)
+{
+    switch (instrumentManager_slotType(slot)) {
+    case INSTRUMENT_TYPE_CLX:
+        return instrumentManager_colloidRuntime(slot)->fxType;
+    case INSTRUMENT_TYPE_ALX:
+        return instrumentManager_alkalineRuntime(slot)->fxType;
+    default:
+        return (uint8_t)ADV_FX_OFF;
+    }
+}
+
 static uint8_t instrumentManager_descriptorIndexForPointer(
     uint8_t slot, const ParamDescriptor *descriptor, uint8_t *index_out)
 {
```

### C17 — `Core/Menu/menu.c`, **modify** (8 hunks)

| Where (this tree) | Action | What |
|---|---|---|
| :68–73 | add | `#include "AdvFx.h"` |
| :2493–2498 | add | the three new functions' forward declarations, beside the Spc rules' |
| :3694–3699 | add | `va_formatValue3()`: the fx text before the Spc text |
| :7509–7514 | add | `menu_formatCellValue3()`: the same |
| :13685–13697 | add / modify | `menu_fxRow()`, `menu_formatFxValue3()`, `menu_formatCellFxValue3()` with their comment block; `menu_instrumentShortLabel()` takes the type's 3-character name |
| :13736–13741 | add | `menu_instrumentCellLabels()` takes the type's long name |
| :15516–15521 | add | `menu_formatVoiceAutomationValue3()`: the fx text |
| :16710–16715 | add | `menu_repaintGeneric()`: the fx text in the single-parameter view |

At each of the four value paths the fx text runs before `menu_formatDtype3()` (§1.1), so `dpt`
0 … 2 shows the Juno names under `chr` only. The bus Effect's automation formatter
(`menu_formatEffectAutomationValue3()`, `:15584`) is not a voice path and is untouched.

```diff
--- a/Core/Menu/menu.c
+++ b/Core/Menu/menu.c
@@ -68,6 +68,7 @@
 #include "AlkalineVoice.h"     /* S094 P4: ALK_WAVE_COUNT (the name assert) */
 #include "ColloidVoice.h"      /* S095 P2: COL_WAVE_COUNT, the COL_* counts (the name asserts) */
 #include "BbdChorus.h"         /* S099 P2: BBD_DPT_VAR (the dpt names and their assert) */
+#include "AdvFx.h"             /* S109 P2: advFxTypes[] (the fx rows' labels and value texts) */
 #include "TetraktVoice.h"      /* S096 P1: TKT_LAYER_MASK_COUNT (the name assert) */
 #include "KatranVoice.h"       /* S103 P1 / S105 P1: KAT_TYPE_COUNT, KAT_RM_COUNT (the name asserts) */
 #include "KatranParameters.h"  /* S105 P1 A2: katranParameters_rateName3() */
@@ -2493,6 +2494,11 @@
 static uint8_t menu_formatSpaceValue3(uint8_t role, uint8_t value, char *out);
 static const char *menu_instrumentShortLabel(uint8_t slot,
                                              const ParamDescriptor *descriptor);
+/* S109 P2: the Advanced fx rows under a table type; defined beside the Spc rules. */
+static uint8_t menu_fxRow(uint8_t slot, const ParamDescriptor *descriptor);
+static uint8_t menu_formatCellFxValue3(const menu_cell_t *cell, uint8_t value, char *out);
+static uint8_t menu_formatFxValue3(uint8_t slot, const ParamDescriptor *descriptor,
+                                   uint8_t value, char *out);
 
 /* S078 P2 §B STEP overlay helpers. Definitions stay adjacent to the va_*
  * state/logic below; these declarations keep the same forward-reference style
@@ -3694,6 +3700,9 @@
     if (cell && cell->kind == MENU_CELL_INSTRUMENT && cell->bit_plus1)
         value = (uint8_t)((value >> (cell->bit_plus1 - 1u)) & 1u);
 
+    /* S109 P2: an Advanced effect row's text by its type (fld phs cmb oct). */
+    if (menu_formatCellFxValue3(cell, value, out))
+        return;
     /* S101 P3: the Spc spread and feedback texts. */
     if (menu_formatSpaceValue3(menu_cellSpaceRole(cell), value, out))
         return;
@@ -7509,6 +7518,9 @@
         return;
     }
 
+    /* S109 P2: an Advanced effect row's text by its type (fld phs cmb oct). */
+    if (menu_formatCellFxValue3(cell, value, valueAsText))
+        return;
     /* S101 P3: the Spc spread and feedback texts. */
     if (menu_formatSpaceValue3(menu_cellSpaceRole(cell), value, valueAsText))
         return;
@@ -13685,13 +13697,69 @@
     }
 }
 
+/*
+ * The Advanced effect rows under a table type (S109 P2).
+ *
+ * What:       menu_fxRow() is 1 + the row (ADVFX_ROW_DPT / _RTE / _MIX) when
+ *             the descriptor is an Advanced type's fx_depth / fx_rate / fx_mix
+ *             and the slot's effect type is past the chorus (fld phs cmb
+ *             oct), else 0. menu_formatFxValue3() writes that row's value text
+ *             by the type (advFxTypes[].valueText3: cmb's dpt -63 .. +64 and
+ *             rte -24 .. +24 semitones, oct's interval stop and detune, fld's
+ *             bias; plain numbers otherwise, so dpt 0 .. 2 never shows the
+ *             chorus's Juno names); menu_formatCellFxValue3() is the same for a
+ *             cell. The short and long labels (menu_instrumentShortLabel(),
+ *             menu_instrumentCellLabels()) take the type's label3 / label8
+ *             where it names one.
+ * Why:        the three rows' bytes are the same in every type (switching
+ *             back restores them); what they mean is the type's, as the Spc
+ *             chain's cells (S101 P3). Keyed by file key, as the Spc rule.
+ * Accessors:  the cell and automation value painters, the single-parameter
+ *             view, the page header (the Spc rule's call sites).
+ */
+static uint8_t menu_fxRow(uint8_t slot, const ParamDescriptor *descriptor)
+{
+    if (!descriptor || instrumentManager_slotAdvFxType(slot) <= ADV_FX_CHORUS)
+        return 0u;
+    if (strcmp(descriptor->file_key, "fx_depth") == 0)
+        return 1u + ADVFX_ROW_DPT;
+    if (strcmp(descriptor->file_key, "fx_rate") == 0)
+        return 1u + ADVFX_ROW_RTE;
+    if (strcmp(descriptor->file_key, "fx_mix") == 0)
+        return 1u + ADVFX_ROW_MIX;
+    return 0u;
+}
+
+static uint8_t menu_formatFxValue3(uint8_t slot, const ParamDescriptor *descriptor,
+                                   uint8_t value, char *out)
+{
+    const uint8_t row = menu_fxRow(slot, descriptor);
+    const adv_fx_type_t *t;
+
+    if (!row)
+        return 0u;
+    t = advFx_type(instrumentManager_slotAdvFxType(slot));
+    return t->valueText3 ? t->valueText3((uint8_t)(row - 1u), value, out) : 0u;
+}
+
+static uint8_t menu_formatCellFxValue3(const menu_cell_t *cell, uint8_t value, char *out)
+{
+    if (!cell || cell->kind != MENU_CELL_INSTRUMENT || !cell->descriptor)
+        return 0u;
+    return menu_formatFxValue3(cell->slot, cell->descriptor, value, out);
+}
+
 static const char *menu_instrumentShortLabel(uint8_t slot,
                                              const ParamDescriptor *descriptor)
 {
     const uint8_t role = menu_spaceRole(slot, descriptor);
+    const uint8_t fx = menu_fxRow(slot, descriptor);
 
     if (role != MENU_SPC_NONE)
         return menu_spcShort[role];
+    /* S109 P2: the type's name for an fx row (fld drv sym, cmb fbk tun, ...) */
+    if (fx && advFx_type(instrumentManager_slotAdvFxType(slot))->label3[fx - 1u])
+        return advFx_type(instrumentManager_slotAdvFxType(slot))->label3[fx - 1u];
     return descriptor ? menuLabel_short(descriptor->short_id) : "";
 }
 
@@ -13736,6 +13804,19 @@
             return;
         }
     }
+    /* S109 P2: an Advanced fx row's long name by the type (Drive, Feedback,
+     * Interval, ...); the category stays the row's (Effect). */
+    {
+        const uint8_t fx = menu_fxRow(slot, descriptor);
+
+        if (fx) {
+            const char *const l = advFx_type(instrumentManager_slotAdvFxType(slot))->label8[fx - 1u];
+
+            if (l)
+                *lng = l;
+            return;
+        }
+    }
     /*
      * S103 P6: a Colloid in a mono route uses spr / mot for the filter mix
      * (spr the A / B balance, mot serial <-> parallel; ColloidVoice.c
@@ -15516,6 +15597,10 @@
         menu_formatWaveValue3(&cell, value, buf);
         return;
     }
+    /* S109 P2: an Advanced effect row's automation text by its type. */
+    if (instrumentParam_isVoiceParameter(target) &&
+        menu_formatFxValue3(instrumentParam_slot(target), descriptor, value, buf))
+        return;
     /* S101 P3: an Spc slot's spread and feedback automation texts. */
     if (instrumentParam_isVoiceParameter(target) &&
         menu_formatSpaceValue3(menu_spaceRole(instrumentParam_slot(target),
@@ -16710,6 +16795,8 @@
             } else if (menu_getMidiStaticName(&cell, value,
                                        &editDisplayBuffer[1][13])) {
                 /* S083 MIDI names: off / glb / on / channel / note. */
+            } else if (menu_formatCellFxValue3(&cell, value, &editDisplayBuffer[1][13])) {
+                /* S109 P2: an Advanced effect row by its type. */
             } else if (menu_formatSpaceValue3(menu_cellSpaceRole(&cell), value,
                                               &editDisplayBuffer[1][13])) {
                 /* S101 P3: the Spc spread (number) and feedback (bipolar). */
```

### C18 — `Core/Menu/menu.h:562–568`, **modify** (comment)

The dpt tag's description: the Juno names show under `chr` only.

```diff
--- a/Core/Menu/menu.h
+++ b/Core/Menu/menu.h
@@ -562,6 +562,9 @@
  *             DTYPE_0B127: every dtype switch masks the low nibble or treats
  *             its default as 0..127) whose 0, 1, 2 display "I", "II", "1+2"
  *             (the chorus's Juno modes, BBD_DPT_*); 3..127 display the number.
+ *             S109 P2: under the other effect types (fld phs cmb oct) the
+ *             type's own text is written first (menu.c menu_fxRow()), so the
+ *             Juno names show under chr only.
  * Why:        one row for the chorus's mode and depth (the user's layout)
  *             without a new dtype for every switch: menu_formatDtype3() and
  *             the single-parameter painter name the three values.
```

### C19 — the voices' and rows' comments, **modify** (comments only)

`ColloidVoice.h:577–589`, `AlkalineVoice.h:223–236`, `ColloidParameters.c:413–418`,
`AlkalineParameters.c:321–326`: the unit's layout is the type's, `fxType` is written only by the
bind, the rows' meanings follow the type, and the Alkaline's `hz` source is named.

```diff
--- a/Core/DSP/Instruments/Colloid/ColloidVoice.h
+++ b/Core/DSP/Instruments/Colloid/ColloidVoice.h
@@ -577,13 +577,16 @@
 	 * §2, §7).
 	 *
 	 * What:       choUnit: the slot's FxBuffer voice unit while fx is not
-	 *             off (the rings, guards and BbdChorusState, BbdChorus.h), else
-	 *             NULL; fxType fx (ADV_FX_*), fxDepth dpt (BBD_DPT_*: the
-	 *             chorus's mode and depth), fxRate rte, fxMix mix: the clx
-	 *             type's four rows, the descriptor bytes as they are (S099
-	 *             P2: the fx rows, were cho crt cdp cmx; csr removed, the
-	 *             source follows the route).
-	 * Why:        the clx type runs this engine unchanged, then the chorus pass
+	 *             off (the type's rings and state: the chorus's BbdChorusState,
+	 *             BbdChorus.h; S109 P2 the other types', AdvFx.c), else NULL;
+	 *             fxType fx (ADV_FX_*; S109 P2: written with choUnit only, by
+	 *             instrumentManager_advFxBind(), so fx != off exactly while a
+	 *             unit is bound), fxDepth dpt (the chorus's mode and depth,
+	 *             BBD_DPT_*; each other type's own meaning), fxRate rte, fxMix
+	 *             mix: the clx type's four rows, the descriptor bytes as they
+	 *             are (S099 P2: the fx rows, were cho crt cdp cmx; csr
+	 *             removed, the source follows the route).
+	 * Why:        the clx type runs this engine unchanged, then the effect pass
 	 *             (instrumentManager_calcSlotSyncBlock()). A Basic Colloid (col,
 	 *             59 rows) never writes these bytes, and choUnit stays NULL
 	 *             (the slot reset clears the whole member).
```

```diff
--- a/Core/DSP/Instruments/Alkaline/AlkalineVoice.h
+++ b/Core/DSP/Instruments/Alkaline/AlkalineVoice.h
@@ -223,14 +223,21 @@
 	 * §4.5, §5.2, §7.2).
 	 *
 	 * What:       choUnit: the slot's FxBuffer voice unit while fx is not
-	 *             off, else NULL; the alx rows' bytes: fxType fx (ADV_FX_*),
-	 *             fxDepth dpt (BBD_DPT_*), fxRate rte, fxMix mix (S099 P2;
+	 *             off, else NULL (S109 P2: whichever type holds it lays it
+	 *             out, AdvFx.h); the alx rows' bytes: fxType fx (ADV_FX_*;
+	 *             S109 P2: written with choUnit only, so fx != off exactly
+	 *             while a unit is bound), fxDepth dpt (the chorus's BBD_DPT_*;
+	 *             each other type's own meaning), fxRate rte, fxMix mix (S099 P2;
 	 *             were cho cdp crt cmx; S099 P2 removed cbw cdv cwd: the
 	 *             wet's cutoff is fixed (BBD_ALK_TONE), the BBD drive follows
 	 *             vcaDrive and the width follows dpt, InstrumentManager.c the
 	 *             alx async case); right: the right output
-	 *             block while the chorus runs (written by the chorus pass:
-	 *             the dry copy, then the right tap).
+	 *             block while an effect runs (written by its mono-in pass:
+	 *             the chorus's dry copy, then the right tap; S109 P2 every
+	 *             type writes it in full).
+	 *             S109 P2: hz for the comb is osc.freq (the async's sounding
+	 *             pitch); the record is built in InstrumentManager.c
+	 *             instrumentManager_advFxControlAlk().
 	 * Why:        the Alkaline is a mono voice; with the chorus it becomes a
 	 *             stereo one (the mixer's per-slot pan then acts as a balance,
 	 *             as for the Colloid). A Basic Alkaline (alk, 31 rows) never
```

```diff
--- a/Core/DSP/Instruments/Colloid/ColloidParameters.c
+++ b/Core/DSP/Instruments/Colloid/ColloidParameters.c
@@ -413,6 +413,10 @@
      *   the route: L-R (each side its own channel) when the filters are
      *   stereo (rte str), mid (one signal into both lines, the Juno) when
      *   they are mono serial (InstrumentManager.c, the clx sync case).
+     * S109 P2: fx also selects fld phs cmb oct (AdvFx.c); each gives dpt,
+     *   rte and mix its own meaning, labels and value texts
+     *   (advFxTypes[], menu.c menu_fxRow()); the Juno names above show under
+     *   chr only. The bytes are shared: a type change keeps them.
      */
     ROW_SELECT_FIXED_SPECIAL("fx_type", CAT_EFFECT, LONG_TYPE, SHORT_FX, ONOFF_TAG_FX_TYPE, fxType, TYPE_UINT8, IM_SPECIAL_FX_TYPE),
     /* S103 P3 A1/A2: fx_rate and fx_mix use the shared SHORT_RTE ("rte")
```

```diff
--- a/Core/DSP/Instruments/Alkaline/AlkalineParameters.c
+++ b/Core/DSP/Instruments/Alkaline/AlkalineParameters.c
@@ -321,6 +321,8 @@
      *   gone: the wet's cutoff is fixed (BBD_ALK_TONE, 9 kHz), the BBD
      *   input drive follows the post-filter drive (instrument_drive,
      *   vcaDrive) and the width follows dpt (BBD_ALK_WIDTH(), BbdChorus.h).
+     * S109 P2: fx also selects fld phs cmb oct (AdvFx.c), each with its own
+     *   dpt / rte / mix meaning, labels and value texts (advFxTypes[]).
      */
     ROW_SELECT_FIXED_SPECIAL("fx_type", CAT_EFFECT, LONG_TYPE, SHORT_FX, ONOFF_TAG_FX_TYPE, fxType, TYPE_UINT8, IM_SPECIAL_FX_TYPE),
     /* S103 P3 A1/A2: fx_rate and fx_mix use the shared SHORT_RTE ("rte")
```

---

## 5. Gates per step (every expected figure measured on that step's image)

Images are built with `make -B all`. A plain `make` can reuse stale objects when sources share a
second's mtime.

### 5.1 Step 0

Record in `step0.txt`:
- `link_budget.py arm-none-eabi-nm build/lxr02.elf`: 694,572 B, if the tree is still the
  2026-12-08 tree.
- `make -C tools/dsp_test ui_os_check UIOSBASE=baselines/s109/ui_os_step6`: 178 exact.
- `elf_p4_check`, `elf_s099_check`, `colloid_cpu_check` (clx 46.9), `katran_cpu_check` (376.2),
  `crumpbit_cpu_check` (183.6 / 203.6), `space_cpu_check`.
- `elf_blockpath.py` on `bbdChorus_control` (142) and `Drum_calcVoiceAsync` (79).
- `make -k -C tools/dsp_test all`: only `voice_control` 14 and `alkaline` AL-OD0 fail.

If any differs, the tree has moved: re-check the line numbers in §2–§4 before editing.

### 5.2 Step 1 (measured: `steps.txt`, state s1)

| Gate | Expected |
|---|---|
| `make -C tools/dsp_test chorus` | the 11 CH laws 0 failures on both builds; the 4 breaks caught |
| `elf_blockpath.py --sym bbdChorus_control` | **137** |
| `colloid_cpu_check` | clx-pwm6-par 447.6 (chorus 46.8) |
| `ui_os_check` | 178 exact, paths identical |
| `elf_p4_check` / `elf_s099_check` | 84 / 16 exact; 37 hot loops equal |
| `katran_cpu_check` / `crumpbit_cpu_check` | 376.2 / 183.6, 203.6 |
| `Drum_calcVoiceAsync` | 79 |
| Flash | 694,508 B (−64) |

### 5.3 Step 2 (measured: `steps.txt`, state s2)

| Gate | Expected |
|---|---|
| `python3 tools/chorus/gen_advfx_tables.py` then `--check` | "K1-K2 pass (comb fit 0.156 / 0.156 cents)" |
| `make -C tools/dsp_test advfx` | ADV-MIX0 … ADV-TEXT 0 failures; the 4 breaks caught |
| `make -C tools/dsp_test advfx_cpu_check` | the ten lines of the table below; exit 0 |
| `make -C tools/dsp_test chorus` | as step 1 |
| `ui_os_check` | 177 exact, 1 renamed (`mixer_calcNextSampleBlock`, a 16-instruction per-block fragment: branch polarity), 0 missing; paths identical |
| `elf_p4_check` / `elf_s099_check` | 84 / 16 exact; 37 hot loops equal |
| `colloid_cpu_check`, Katran, CrumpBit, Space | as step 1 |
| `Drum_calcVoiceAsync` | 79 |
| Flash | 700,644 B |
| The chorus's call sites | async 25 / 22 (unchanged); sync 10 / 15 (+1) |

`advfx_cpu.py` on the step-2 image (identical on the step-3 image):

| | chorus | `fld` | `phs` | `cmb` | `oct` |
|---|---|---|---|---|---|
| Alkaline | 47.59 | 23.09 | 40.84 | 41.88 | 37.34 |
| Colloid | 46.75 | 35.25 | 45.00 | 43.22 | 43.50 |

### 5.4 Step 3 (measured: `gates.txt`)

| Gate | Expected |
|---|---|
| `ui_os_check` | 165 exact, 6 renamed, 7 missing: all in `crumpBit_runGrain` (and the mixer rename of step 2); paths identical |
| `crumpBit_runGrain`, every loop path and the per-block path | 114 / 112 / 112 / 110 and 109 / 107 / 107 / 105; per block 853: identical to the base. The check is in `gates.txt`, by `elf_looppath.loop_paths` |
| Everything of step 2 | unchanged |
| Flash | 701,100 B, headroom 52,564 |

The `crumpBit_runGrain` differences are a re-layout caused by menu.c's growth in the LTO unit.
`elf_hotloops` shows one `mov` and one `str` added in two fragments, on no loop path. If a later
change makes them land on a path, `crumpbit_cpu_check` will see it.

### 5.5 Step 4

- `make clean && make all`, then `make img`.
- `make -k -C tools/dsp_test all`: only the two known failures (`host.txt`: all `advfx` and
  `chorus` laws pass, and every break is caught).
- `special_tags` must pass in the tree. In the prototype's copy it failed on
  `make_init_alk.py --check` only because the copy lacked the tree's `SD_CARD/`, the same in the
  base copy.
- `link_budget.py`, and every gate of §5.4 again.

### 5.6 Step 5 (device)

The plan's §8.3, recorded in `step5_device.txt`:
- the two-Advanced Scenes with each type: no overrun;
- a type change under a sounding note;
- `cmb` in tune, with its tail kept over a deferred Scene change;
- `oct` and `phs` by ear.

---

## 6. If you answer P2-D1 or P2-D2 differently

- **P2-D1, 6 phaser stages at half rate:** not built. It would mean new `adv_phsRender*` loops
  that take two output samples a pass (the `cmb` stereo form's structure), a sweep table for the
  half rate, and a new ADV-PHS run. It needs its own prototype and measurement before it can be
  scheduled.
- **P2-D2, a longer shifter window:** `ADV_OCT_W` in `AdvFx.c` (any value with `ADV_OCT_D0 +
  ADV_OCT_W + 2 ≤ 1,024`, asserted), and the comment "the window, ring samples: 21.8 ms". The
  cost is unchanged (a constant). Re-run ADV-OCT.
- **P2-D3 declined:** C1–C4 are not applied. Step 2's chorus path then costs +4 a block more
  than the base on each engine: about +0.125 a sample on the Advanced slot's charge, against
  the rule. It would need another saving first.

---

## 7. Statements this makes out of date

As plan §11. They change when the code lands; this schedule does not edit them.

---

## 8. Implementation notes (this session, 2026-12-08)

Notation: `base` = commit `0661eccf` ("S109 P2 pre-implementation") before any P2 edit.

### Step 0 — baselines (`make -B all` on base)

| Gate | Result | Expected |
|---|---|---|
| `link_budget.py` flash | 694,572 B, headroom 59,092 | 694,572 |
| ITCM / DTCM / FXBUF | 15,416 / 4,396 / margin 3,776 | same |
| `ui_os_check` (UIOSBASE `s109/ui_os_step6`) | 178 exact, 0 renamed, 0 missing; paths identical | 178 exact |
| `elf_s099_check` | 16 exact | 16 |
| `elf_p4_check` (mixer hot loops) | 37 hot loops equal | equal |
| `colloid_cpu_check` | clx-pwm6-par 447.7 (chorus 46.9) | 46.9 |
| `katran_cpu_check` | 376.2 | 376.2 |
| `crumpbit_cpu_check` | worst 183.6, feed 203.6 | same |
| `space_cpu_check` | dly 234.5, rvb 189.5, ech 205.5 | same |
| `elf_blockpath bbdChorus_control` | 142 | 142 |
| `elf_blockpath Drum_calcVoiceAsync` | 79 | 79 |
| host suite | only `voice_control` 14 and `alkaline` AL-OD0 fail; `drum`, `special_tags` pass in-tree | same |

The tree is exactly the 2026-12-08 base, so the line numbers in §2–§4 are still valid.

### How the code landed

The prototype patch `tools/dsp_test/baselines/s109/p2/advfx_proto.patch` is the code
quoted in §2–§4; it was verified to apply cleanly to this tree (`git apply --check -p1`,
21 files). Per §0.2 ("applying the patch whole … is equivalent to steps 1–3 together")
the whole patch was applied in one pass and then every gate was re-run on the result.
The intermediate-only figures (the step-1 flash 694,508 B and step-2 flash 700,644 B)
remain as measured in `steps.txt`; they are not re-measured here, because the tree is
already at the final state. Every gate below that is invariant of a later step was
measured on the final image.

### Step 1 — the chorus's three savings (C1–C4)

| Gate | Measured on the final image | Expected |
|---|---|---|
| `elf_blockpath --sym bbdChorus_control` | **137** | 137 |
| `make -C tools/dsp_test chorus` | 11 CH laws, 0 failures; 4 breaks caught | same |
| `colloid_cpu_check` chorus | 46.8 (`clx-pwm6-par` 447.6) | 46.8 |
| `link_budget.py` | 701,100 B (final; step-1-only value 694,508 in `steps.txt`) | — |

### Step 2 — the type table and the four types (C5–C15)

| Gate | Measured on the final image | Expected |
|---|---|---|
| `gen_advfx_tables.py --check` | both files match; K1-K2 pass (0.156 / 0.156 cents) | same |
| `make -C tools/dsp_test advfx` | ADV-MIX0/FLD/PHS/CMB/TUNE/OCT/INIT/TEXT 0 failures; 4 breaks caught | same |
| `advfx_cpu_check` | the ten lines of §5.3, exact; exit 0 | same |
| `chorus` | as step 1 | same |
| `ui_os_check` | 165 exact, 6 renamed, 7 missing; paths identical | 165 / 6 / 7 |
| `elf_p4_check` / `elf_s099_check` | 84 / 16 exact; 37 hot loops equal | same |
| `colloid_cpu_check` / Katran / CrumpBit / Space | 46.8, 376.2, 183.6 & 203.6, 234.5/189.5/205.5 | same |
| `Drum_calcVoiceAsync` | 79 | 79 |
| Flash | 701,100 B final, headroom 52,564 (step-2-only 700,644 was not re-measured) | 701,100 final |
| The chorus's call sites | async 25 / 22, sync 10 / 15, as recorded in `advfx_cpu.txt`; net −4 a block with the control's −5 | same |

The dispatch helpers measured 33 instructions a block each
(`instrumentManager_advFxControlAlk/Col`), as §2.2 assumes.

### Step 3 — the menu and the comments (C16–C19)

| Gate | Measured on the final image | Expected |
|---|---|---|
| `ui_os_check` | 165 exact, 6 renamed, 7 missing; paths identical | same |
| `crumpBit_runGrain` loop paths (two heads) | 114 / 110 and 109 / 105 (paths 4 each); per block 853 | identical to base |
| Everything of step 2 | unchanged | unchanged |
| Flash | 701,100 B, headroom 52,564 | 701,100 |

Observed LTO relayout in CrumpBit (expected, per §5.3): the `dly` per-block engine path
145 (was 148) and `pit` 210 (was 213), i.e. 3 instructions fewer each; the gated worst
(`grn` 183.6 / feed 203.6) is unchanged. `elf_hotloops` reports 37 hot loops equal.

Comment-only follow-up (not a behaviour change): three descriptions still named only
"off, chr" — `MenuText.h`'s `fxTypeNames` note, `BbdChorus.h`'s dpt "off" note and
`ColloidParameters.c`'s fx row list. They now name the six types (`off chr fld phs cmb
oct`), so the adjacent comment blocks match the code as the schedule requires.

### Step 4 — release build and the full suite

| Gate | Measured | Expected |
|---|---|---|
| `make clean && make all` | flash 701,100 B, headroom 52,564; ITCM/DTCM/FXBUF unchanged | same |
| `make img` | `build/LXRV2_lxr02.img` (701,100 B payload) | same |
| `make -k -C tools/dsp_test all` | only `voice_control` 14 and `alkaline` AL-OD0 fail; `advfx`, `chorus`, `drum`, `special_tags` pass | same |
| `git diff --check` | clean (no whitespace errors) | — |

### Step 5 — device (not run in this session)

No hardware was available. The plan's §8.3 checks are still open for you:
- the two-Advanced Scenes with each type, no overrun;
- a type change under a sounding note (no click, no stale state);
- `cmb` in tune, its tail kept over a deferred Scene change;
- `oct` and `phs` by ear (plan O5).

`oct` uses the built 21.8 ms window (P2-D2 recommendation) and `phs` the built 4 stages
(P2-D1 recommendation); §6 says what a different answer would change.

---

## 9. Assessment of the landed code (2026-12-08)

### 9.1 Open items, first

| # | Item | Status |
|---|---|---|
| A1 | **Step 5, the device run and listening, is not done** (plan O4, O5): the two-Advanced Scenes with each type, a type change under a sounding note, `cmb` in tune and its tail over a deferred Scene change, `oct` and `phs` by ear. | open |
| A2 | **P2-D1, P2-D2 and P2-D3 have no recorded answer.** The landed code is the recommendations: 4 phaser stages, the 21.8 ms window, the three chorus savings. If you want otherwise, §6 says what changes. | yours |
| A3 | **The per-step records were not written.** §0.2 named `step0.txt` … `step4.txt` and `step5_device.txt` under `baselines/s109/p2/`; §8 holds the results instead. My re-run of the final state is now recorded as `baselines/s109/p2/assessment.txt`. The intermediate states keep their prototype measurements in `steps.txt`; §8 says so. | noted |
| A4 | **The statements in plan §11 are now out of date in fact:** `MEMORY.md` :153–155 (the effect page), :312–313 (chorus 47.8) and :344–345 (`clx` fx rows); `COLLOID_MODULE_REFERENCE.md:354`; `ALKALINE_MODULE_REFERENCE.md:358–360`; the draft's status; and the `alx-chr 37.4` line of `baselines/s109/advfx_chr.txt`. | yours |
| A5 | **S109 P1's steps 9 and 10 and K5c are still open.** This assessment's release build and host suite include P1's code. P1's step 9 also asks for a logging-off build (`DEV_MODE_LOGGING 0`), which was not run here. | open |

### 9.2 Verdict

The code landed as scheduled and measured. No defect was found.
- **The code:** 18 of the 21 files are byte-identical to the measured prototype. The other three
  differ in comments only (finding F1).
- **The image:** the landed flash image is byte-identical to the prototype's (`objcopy -O
  binary`), so every image figure in `advfx_cpu.txt`, `gates.txt` and `chain.txt` holds for
  the tree as it is.
- **The gates and the host suite:** all re-run, all as expected.

### 9.3 Re-run (this assessment; record `baselines/s109/p2/assessment.txt`)

| Check | Result | Expected (§5) |
|---|---|---|
| Landed files against the prototype | 18 identical; `MenuText.h`, `ColloidParameters.c`, `BbdChorus.h` comment-only | the patch |
| Flash image against the prototype | byte-identical | — |
| `build/LXRV2_lxr02.img` | identical to one regenerated from this build | current |
| `advfx_cpu.py` | chorus 47.59 / 46.75; `fld` 23.09 / 35.25, `phs` 40.84 / 45.00, `cmb` 41.88 / 43.22, `oct` 37.34 / 43.50 (Alkaline / Colloid); exit 0 | §5.3, exact |
| `gen_advfx_tables.py --check` | match; K1–K2 pass (0.156 / 0.156 cents) | same |
| `ui_os_check` (`ui_os_step6`) | 165 exact, 6 renamed, 7 missing; paths identical to base | §5.4 |
| `crumpBit_runGrain` per block | 853 | 853 |
| `elf_p4_check` / `elf_s099_check` | 84 / 16 exact; 37 hot loops equal | same |
| `colloid_cpu_check` | `clx-pwm6-par` 447.6 (chorus 46.8) | same |
| `katran_cpu_check` / `crumpbit_cpu_check` | 376.2 / 183.6, feed 203.6 | same |
| `space_cpu_check` | 234.5, 189.5, 205.5 | same |
| `bbdChorus_control` / `Drum_calcVoiceAsync` per block | 137 / 79 | same |
| `link_budget.py` | 701,100 B, headroom 52,564; ITCM 15,416; DTCM statics 4,396; FXBUF margin 3,776 | same |
| Host suite (`make -k all`) | only `voice_control` 14 and `alkaline` AL-OD0 fail. ADV-MIX0 … ADV-TEXT 0 failures, the 11 CH laws 0 on both builds, all 8 advfx / chorus breaks caught (159 breaks in the suite), `special_tags` 497 rows, `make_init_alk` match | the two known failures only |
| `git diff --check`; trailing space in the new files | clean | — |
| This schedule | §8 appended (101 lines); nothing above it changed | — |

### 9.4 Findings

- **F1 — three comment corrections beyond the patch (good).** `MenuText.h`'s `fxTypeNames` note,
  `BbdChorus.h`'s dpt "off" note and `ColloidParameters.c`'s `fx` row list still said "off,
  chr". The prototype missed them. They now name the six types, as the comment rule requires.
  No instruction changed (the image is byte-identical).
- **F2 — a toolchain crash, not a code fault.**
  - What happened: the first `make -B all -j8` of this assessment stopped at the link with
    `lto1: internal compiler error: Bus error: 10`. About 65 MB of memory was free at the time.
  - The trap: make left a 0-byte `build/lxr02.elf`. A plain `make` then took it as up to date,
    skipped the link, and failed in `objcopy` ("the input file 'build/lxr02.elf' is empty").
  - The fix: after `rm build/lxr02.elf` the link succeeded, and the image is the one measured.
  - If it recurs: delete the ELF, or use `make -B`, before trusting the next build.
- **F3 — one wording in §8.** "Observed LTO relayout in CrumpBit (expected, per §5.3)": §5.4
  names the `crumpBit_runGrain` relayout. The `dly` 148 → 145 and `pit` 213 → 210 engine
  paths are recorded in `gates.txt`, not in §5. Both went down; CrumpBit's gated worst is
  unchanged. Every figure in §8 that I re-measured matches.
- **F4 — side effect of running the gates.** `elf_p4_check` and `elf_s099_check` rewrite the
  tracked `tools/dsp_test/build/p4_*_now.txt` and `s099_engines_now.txt`. They now hold the
  landed image's dumps.
