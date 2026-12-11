# S109 P4 — Advanced FX tweaks: implementation

The implementation of `S109_P4_TWEAKS.md` (the plan; read it first), in the tree. It logs every
change by file, lines (in the tree as it is on 2026-12-11, after the change), action, and a
description of what the change does and why. The code carries its own comment blocks; this record
quotes them with the code.

**Base:** HEAD 63f5b325, which is S109 P3's final image (its gates are in
`baselines/s109/p3/step3.txt`).

**Everything here is built and measured** (`make -B all`), gated with the repository's tools and
run through the host laws. The device run is still to do (O1).

- **The record of the code:** `tools/dsp_test/baselines/s109/p4/p4.patch`, 9 files.
  - It applies cleanly to HEAD 63f5b325: checked with `git apply --check` in a clean worktree.
  - It reverse-applies to the working tree.
- **Where the listings come from:** the code below is copied from that patch and from the files by
  a script, not retyped.

**The decisions:** you gave none of your own, so the plan's recommendations are built:
- **P4-D1:** the phaser's rate at 127 is the note × 4.
- **P4-D2:** the folds fade in over `vol` 0 … 16.
- **P4-D3:** the folds keep the name `vol`.
- **P4-D4:** the fuzz's strength as measured.

---

## 0. Summary

### 0.1 Open items, first

| # | Item | Needs |
|---|---|---|
| O1 | **The device run:** the phaser's rate law and feedback; the folds' fade; the interval row; the fuzz's strength (P4-D4: the Alkaline above its knee limits harder, 21.6 % THD at 9,000 peak); with P3's device items | you, on the device |
| O2 | **The knowledge files** (`MEMORY.md`, `S109_P2_EXPANDED_ADV_FX.md` §3 / §11, `EFFECTS_MIXER_DSP_REFERENCE.md`, `COLLOID_MODULE_REFERENCE.md`), not updated for P3 or P4. The project rule keeps them to a turn of their own. | your word |
| O3 | **No deviation from the plan.** Every figure the plan states was reproduced on the built image (§1). | — |
| O4 | **The host suite's known failures are unchanged:** `voice_control` 14 and `alkaline` AL-OD0 (§1.4). | — |

### 0.2 What was built

| Plan | Built | Where |
|---|---|---|
| §1: the phaser's `rte`, a plain 0 … 127 that rises everywhere | 0 reset, 1 hold, 2 … 63 the LFO, 64 … 127 the higher of the tuned rate (the note × 2^((rte − 103)/12)) and a floor (20 Hz × 2^((rte − 63)/24)); the cell a plain number | C1.3, C1.6 |
| §2: a fold's `vol` 0 changes nothing | the wet share × min(`vol`, 16)/16 | C1.2, C1.5 |
| §3.1: `oct`'s one interval row | `advOctSemi[]` from the generator, with the check K3; the cell the plain signed value | C1.4, C2 |
| §3.2: `oct`'s fuzz row | the fuzz at the ring write; the Alkaline ×5 into a knee, the Colloid a plain cubic; the packed mix / fuzz ramp | C1.4 |
| §3.3: the Colloid's routes | the Colloid's own loop in both routes | C1.4 |
| §7: laws and breaks | ADV-PHS / FOLD / OCT / SLEW / ROUTE / TEXT changed; ADV-FUZZ and ADV-SEMI new; five new breaks | C5, C6 |

---

## 1. Measurements (`baselines/s109/p4/step1.txt`)

### 1.1 Cost: every type, every form, against the chorus

| Type | alx | clx (`str`) | clx-m |
|---|---|---|---|
| **chr (the budget)** | **47.59** | **46.75** | **46.75** |
| `phs` | 44.75 | 44.81 | 45.28 |
| `cmb` | 47.28 | 44.81 | 44.81 |
| `oct` | 45.75 (78 a pair) | 45.66 (77 a pair) | 45.66 (the same loop) |
| Tri / TrD / TrI | 29.06 | 40.53 | 29.50 |
| Sin / SnD | 40.19 | 40.53 | 40.62 |
| Asn | 38.16 | 40.53 | 38.59 |
| Chb | 30.12 | 43.59 | 30.56 |
| Fd2 | 36.06 | 40.53 | 36.50 |

- These are the plan's figures (the prototype's), to the hundredth.
- The controls cost, a block:

  | Control | P3 | P4 |
  |---|---|---|
  | `phs` | 151 | 161 |
  | `oct` | 131 | 137 |
  | the folds | 171 | 176 |

- The loops changed only in `oct`'s:

  | `oct` loop | P3 (a pair) | P4 (a pair) |
  |---|---|---|
  | Alkaline | 71 | 78 |
  | Colloid | 73 | 77 |

  The Colloid's mono route now runs the Colloid's loop (P3 borrowed the Alkaline's 71).

### 1.2 The other gates, against P3's final image

| Gate | Result |
|---|---|
| UI-OS loops | 185 / 185 exact |
| UI-OS paths | identical |
| `elf_p4_check` | 84 / 84; mixer hot loops 37 equal |
| `elf_s099_check` | 16 / 16 |
| the mixer's per-block path | 773 |
| `colloid_cpu` | pwm6-par 400.8, clx-pwm6-par 447.6 |
| `katran_cpu` | 376.2 |
| `crumpbit_cpu` | 183.6 / 203.6 |
| `space_cpu` | dly 234.5, rvb 189.5, ech 205.5 |
| `Drum_calcVoiceAsync` | 79 |
| `gen_advfx_tables.py --check` | K1–K3 pass |

All unchanged.

### 1.3 Memory

- **Flash:** 705,236 → **705,788 B (+552)**, the plan's figure: the 512-byte interval table and the
  code. Headroom 47,876 B.
- **RAM:**
  - none in the image (ITCM 15,416; DTCM 4,396; FXBUF 126,656, unchanged);
  - `AdvOct` gains 12 B (`k0`, `ks`, `kEnd`) inside the unit's 288-byte tail (asserted).

### 1.4 The host laws

`make -C tools/dsp_test advfx`:

```
  fuzz alx peak 4700: THD 4.88 % (fuz 0: 0.01 %), level -1.19 dB
  fuzz clx peak 23000: THD 4.64 % (fuz 0: 0.00 %), level -1.14 dB
  phs alx larger chain: 4 notches, contrast 21.3 dB
  phs alx smaller chain: 2 notches, contrast 20.7 dB
  phs clx larger chain: 3 notches, contrast 20.9 dB
  phs clx smaller chain: 2 notches, contrast 20.7 dB
  phs clx-m larger chain: 4 notches, contrast 21.3 dB
  phs clx-m smaller chain: 2 notches, contrast 20.7 dB
advfx ADV-CMB   failures: 0
advfx ADV-FOLD  failures: 0
advfx ADV-FUZZ  failures: 0
advfx ADV-INIT  failures: 0
advfx ADV-MIX0  failures: 0
advfx ADV-MIXR  failures: 0
advfx ADV-OCT   failures: 0
advfx ADV-PHS   failures: 0
advfx ADV-ROUTE failures: 0
advfx ADV-SEMI  failures: 0
advfx ADV-SLEW  failures: 0
advfx ADV-TEXT  failures: 0
advfx ADV-TUNE  failures: 0
advfx_break_bias: caught (law ADV-FOLD fails as expected)
advfx_break_cmb: caught (law ADV-CMB fails as expected)
advfx_break_cube: caught (law ADV-FUZZ fails as expected)
advfx_break_dir: caught (law ADV-OCT fails as expected)
advfx_break_fade: caught (law ADV-FOLD fails as expected)
advfx_break_floor: caught (law ADV-PHS fails as expected)
advfx_break_fold: caught (law ADV-FOLD fails as expected)
advfx_break_glide: caught (law ADV-CMB fails as expected)
advfx_break_halves: caught (law ADV-FUZZ fails as expected)
advfx_break_mixr: caught (law ADV-MIXR fails as expected)
advfx_break_oct: caught (law ADV-OCT fails as expected)
advfx_break_phs: caught (law ADV-PHS fails as expected)
advfx_break_semi: caught (law ADV-SEMI fails as expected)
advfx_break_slew: caught (law ADV-SLEW fails as expected)
```

The whole host suite (`make -k -C tools/dsp_test all`) on the final source:

```
make: *** [alkaline] Error 1
voice_control failures: 0
voice_control failures: 14
  AL-OD0 FAIL: golden file missing or short (0, 0)
AL-OD0: 1 failure(s)
## reading: voice_control 14 and alkaline AL-OD0 are the suite's known failures (S109 P1 step 0; p3/host.txt).
## every other target: 118 zero-failure lines, 174 breaks caught (P3: 116 / 169; P4 adds ADV-FUZZ, ADV-SEMI and five breaks); exit 2 from the alkaline target only.
```

---

## 2. Change log

### C1 — `Core/DSP/Instruments/Chorus/AdvFx.c`, modify (42 hunks)

The complete diff is at the end of C1. Each part first, with its lines in the final file.

#### C1.1 — the header, :1–72

**What:** the plan list gains `S109_P4_TWEAKS.md`. The type notes describe P4:
- **`phs`'s `rte`:** a plain 0 … 127 that rises everywhere.
- **`oct`:** the one interval row, ±2 octaves, every semitone exact, the values between them
  detunes; the fuzz on the shifted voice only; the Colloid's form in both routes.
- **The folds:** `vol` 0 is no effect, with the fade over 0 … 16.

```c
/*
 * AdvFx.c - the Advanced types' effect table and its types (S109 P2; S109 P3;
 * S109 P4).
 * Contract: AdvFx.h. Plans: S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md,
 * S109_P4_TWEAKS.md.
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
 *           form; the switch crossfades over one block). rte (S109 P4: a
 *           plain 0 .. 127 that rises everywhere): 0 stopped at the reset
 *           phase, 1 stopped where it is, 2 .. 63 an LFO 0.05 .. 20 Hz (log),
 *           64 .. 127 audio rate tuned to the played note, one semitone a step
 *           to the note x 4 at 127, over a floor rising half a semitone a step
 *           from 20 Hz. mix: the clean input against the phaser's own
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
 *           triangular crossfade, window 480 ring samples, 21.8 ms). S109 P4:
 *           dpt the interval, one bipolar row, -63 .. +64 (63 = 0), +-2
 *           octaves at the ends, every semitone exact at a value and the
 *           values between 33 / 50 / 67-cent detunes (advOctSemi[]); rte the
 *           fuzz, a subtle cubic saturation of the shifted voice only (the
 *           ring's input; the dry never passes through it); mix dry / wet.
 *           The interval glides: on the Colloid at its slw row's rate, on the
 *           Alkaline at its slide's (22 ms). The Colloid shifts the mid and
 *           mixes it into both sides, in both routes.
 *   Tri .. Fd2  5 .. 12  the Drum's WFd fold types (voiceFold.c), one type
 *           each, the Drum's laws: dpt vol (the depth, squared, x1 .. x8;
 *           TrI x1 .. x16; S109 P4: vol 0 is no effect at all, the folded
 *           sound fading in over vol 0 .. 16), rte frq (each type's second control: Tri / Sin /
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
```

#### C1.2 — `adv_smlawt()` and `adv_hdrStepT()`, :96–126 and :200–236

**What:**
- **`adv_smlawt()`** (new): SMLAWT, the high half of b, the same form as `adv_smlawb()` (one
  instruction on the device, the exact C on the host). The doubler's fuzz reads its packed ramp's
  high half with it.
- **`adv_hdrStepT()`:** P3's `adv_hdrStep()` with the target share as an argument.
  `adv_hdrStep()` now passes the mix row's own share; the folds pass theirs scaled by the `vol`
  fade (C1.5).

```c

/*
 * The DSP multiplies (S109 P2; the chorus's bbd_* set, BbdChorus.c).
 * What:       adv_smlawb(a, b, acc) = acc + (a x (int16)b[15:0]) >> 16, and
 *             adv_smlawt with b's high half (S109 P4: the doubler's fuzz
 *             reads its packed ramp's high half); adv_smulwb without an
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

```

```c

/*
 * The block's common control (S109 P3; S109 P4: the target as an argument).
 * What:       the quiet count and the tail; the form; the mix ramp: the target
 *             wet share mT, the step per pass (passes = 1 << sh: 32 at the
 *             full rate, 16 at half rate) from the last block's end. A
 *             difference below one step per pass lands at once (the ramp's
 *             floor would otherwise stop short of the target: the ends 0 and
 *             32,767 must be exact). adv_hdrStep() passes the mix row's share
 *             (bbdMixGain[mix] >> 16, linear); the folds pass it scaled by
 *             their vol fade (S109 P4, adv_foldControl()).
 */
static inline void adv_hdrStepT(AdvHdr *h, const adv_fx_ctl_t *c, const uint16_t tail,
                                const uint32_t sh, const int32_t mT)
{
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

/* the common control with the mix row's own share (every type but the folds) */
static inline void adv_hdrStep(AdvHdr *h, const adv_fx_ctl_t *c, const uint16_t tail,
                               const uint32_t sh)
{
	adv_hdrStepT(h, c, tail, sh, (int32_t)(bbdMixGain[c->mix & 127u] >> 16));
}
```

#### C1.3 — `phs`: the rate law, :300–310 and :324–378

**What:** `rte` 64 … 127 is the higher of two values:
- **the tuned rate:** the played note × 2^((rte − `ADV_PHS_TUNE_AT1` 103)/12), one semitone a
  step, the note × 4 at 127;
- **the floor:** 20 Hz × 2^((rte − 63)/24), half a semitone a step.

They are compared in log2 Hz, so there is one `alk_exp2f()`. 0 and 1 and the LFO 2 … 63 are
unchanged.

**Why:** your rate notes (plan §1.1). P3's offset centred on 96 was not asked for, and it fell
between 63 and 64 on low notes. Without the floor, A1's tuned rate at 64 would be 5.8 Hz, below
the LFO's 20 Hz at 63.

**Measured:**
- ADV-PHS: the rate law at 12 points within 0.2 %, including the floor and the fs/4 cap.
- The rate rises at every value for 11 notes, 27.5 Hz … 3.52 kHz.
- The `floor` break, the floor removed, is caught.

```c
#define ADV_PHS_FB         0.7f      /* fixed (S109 P3): the starting value, set by ear on the device */
#define ADV_PHS_TAIL       64u
#define ADV_PHS_PASSES     (OUTPUT_DMA_SIZE / 2u)
#define ADV_PHS_FS_PASS    (0.5f * REAL_FS)   /* passes a second */
#define ADV_PHS_LFO_LO     0.05f     /* rte 2 */
#define ADV_PHS_LFO_OCT    8.64385619f   /* log2(20 / 0.05): rte 63 is 20 Hz */
#define ADV_PHS_LOG2_LO    (-4.32192809f) /* log2 0.05: rte 2 (S109 P4) */
#define ADV_PHS_LOG2_20    4.32192809f    /* log2 20: the floor at rte 63 (S109 P4) */
/* the tuned rate's top (S109 P4): rte 127 is the note x 2^(24 / 12) = x 4,
 * so the note x 2^((rte - ADV_PHS_TUNE_AT1) / 12) */
#define ADV_PHS_TUNE_AT1   103.0f
```

```c

/*
 * The block's control (S109 P3; S109 P4: the rate law).
 * What:       the side and depth from dpt (d = dpt - 63: below 0 the smaller
 *             chain, above the larger, 0 keeps the side; the magnitude min(|d|,
 *             63) / 63); the tap blend ramps to the side over one block; the
 *             sweep's ends from advPhsA[] (half rate, linear interpolation)
 *             about index 64: 64 -+ 63 depth; the rate: rte 0 holds the phase
 *             at 0 (the sweep's start), 1 holds it where it is, 2 .. 63 the
 *             LFO 0.05 x 400^((rte - 2) / 61) Hz, 64 .. 127 (S109 P4) the
 *             higher of the tuned rate, the played note (adv_noteLog2()) x
 *             2^((rte - 103) / 12) (one semitone a step, the note x 4 at 127),
 *             and a floor, 20 Hz x 2^((rte - 63) / 24) (half a semitone a step:
 *             a low note's tuned rate at 64 would fall below the LFO's 20 Hz at
 *             63; the tuned rate, rising twice as fast, overtakes it before 127
 *             for any note above 32 Hz), compared in log2 Hz (one exp2); each
 *             capped at fs / 4 (the triangle's step at most half a cycle a
 *             pass). The rate rises at every value, for every note
 *             (S109_P4_TWEAKS.md §1.3); the mix; the tail.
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
	if (r >= 2u) {
		float lg = ADV_PHS_LOG2_LO + (float)(r - 2u) * (ADV_PHS_LFO_OCT / 61.0f);

		if (r >= 64u)
			lg = fmaxf(ADV_PHS_LOG2_20 + (float)(r - 63u) * (1.0f / 24.0f),
			           adv_noteLog2(c) + ((float)r - ADV_PHS_TUNE_AT1) * (1.0f / 12.0f));
		hz = alk_exp2f(lg);
	}
	hz = fminf(hz, 0.25f * REAL_FS);
	s->inc = (uint32_t)(hz * (4294967296.0f / ADV_PHS_FS_PASS));
}
```

#### C1.4 — `oct`: the interval row, the fuzz, the Colloid's one loop, :755–1023

**What:**
- **The state** gains `k0` / `ks` / `kEnd`: the fuzz factor, Q15, at the block's start, its step
  a pass, its end.
- **The fuzz's constants** (`ADV_OCT_FZ_INV5`, `ADV_OCT_FZ_CUBE15`) carry their derivation and the
  measurement behind ×5.
- **The control:**
  - the target interval is `advOctSemi[dpt]`/12 octaves (the generator's table, C2);
  - the fuzz target is f = `rte`/127 in Q15, the linear table's wet half. The Alkaline's loop
    takes f, the Colloid's −2f/3;
  - the fuzz ramps a pass from the last block's end and lands as the mix does;
  - the glide is unchanged.
- **The Alkaline's loop** forms the shift first, mixes the outputs, then writes the ring with the
  fuzzed input:
  - u = sat(5v);
  - v + f·((u/5 − v) − u³/15);
  - below the knee (|v| < 6,553) it is v − f(5v)³/15; above, it limits.
- **The Colloid's loop** writes the ring with v − f·v³/3.
- **Both loops** keep the mix share in the low half of one word and the fuzz factor in the high
  half. One add steps both ramps; SMLAWB reads the mix, SMLAWT the fuzz.
- **The Colloid's render** calls its own loop in both routes.

**Why:** your interval and fuzz notes (plan §3). The fuzz sits at the ring write, which feeds
only the shifted voice, so the dry never passes through it. In the prototype, the fuzz on the
shifted output measured 85–86 a pair (over); at the ring write it is 81, and 77 with the packed
word. The ×5 gain puts the Alkaline's typical peak where the Colloid's sits (×8 measured 22.5 %
THD at the init level).

**Measured:**
- ADV-OCT: the head rate at all 128 values within 1e-3; the shifted band ≥ 15 dB and no splice
  click at the semitone stops, every form.
- ADV-SEMI: the table.
- ADV-FUZZ:
  - `fuz` 0 writes the ring with the input exactly, every form;
  - `mix` 0 with any fuzz is the input exactly;
  - full fuzz at the typical peaks: Alkaline 4.88 % / −1.19 dB, Colloid 4.64 % / −1.14 dB, the
    plan's figures;
  - the ramp starts at the last end and lands in two blocks, both engines.
- ADV-SLEW, and ADV-ROUTE (L = R in the mono route).
- The `cube` and `halves` breaks are caught.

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
 *             lands at once; k0 / ks / kEnd the fuzz factor (S109 P4, Q15:
 *             the Alkaline's loop takes f, the Colloid's -2 f / 3) at the
 *             block's start, its step a pass, its end.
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
/*
 * The fuzz's constants (S109 P4; S109_P4_TWEAKS.md §3.2).
 * What:       the Alkaline's gain into the knee, x5 (its init peak, 0.144 of
 *             full scale, lands near the Colloid's typical 0.70), applied as
 *             v + 4 v; its inverse 1 / 5 and the cube's 1 / (3 x 5), Q16 for
 *             SMULWB / SMLAWB on 2 u (6554 = 65536 / 10, so 2 u x 6554 >> 16 =
 *             u / 5; -4369 = -65536 / 15); the Colloid's factor -2 / 3 (the
 *             SMLAWT on 2 v's cube halves it: -f / 3).
 * Why:        measured: x8 measured 22.5 % THD at the Alkaline's init level
 *             (aggressive); x5 gives 4.88 % at full fuzz there against the
 *             Colloid's 4.64 % at its typical level (probe.txt).
 */
#define ADV_OCT_FZ_INV5      6554u
#define ADV_OCT_FZ_CUBE15    ((uint32_t)(uint16_t)(int16_t)-4369)
typedef struct {
	AdvHdr   h;
	uint32_t w;
	uint32_t ph;
	int32_t  dph;
	int32_t  sq;
	float    lg;
	uint8_t  lgSet;
	uint8_t  pad[3];
	int32_t  k0, ks, kEnd;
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
 * The block's control (S109 P3; S109 P4).
 * What:       the target interval lgT = advOctSemi[dpt] / 12 octaves (S109 P4:
 *             one row, +-24 semitones, exact semitones at the table's anchors;
 *             AdvFxTables.c); the fuzz factor's target from rte (f = rte / 127
 *             in Q15, the linear mix table's wet half; the Alkaline's loop
 *             takes f, the Colloid's -2 f / 3), ramped a pass from the last
 *             block's end and landing as the mix does; lg glides to lgT:
 *             the Alkaline exponentially at its slide's rate
 *             (ADV_OCT_ALK_KEEP a block), the Colloid at its slw row's
 *             constant rate (slw 0 at once; 1 .. 127: ADV_OCT_COL_STEP_MAX x
 *             2^(-ADV_OCT_COL_OCT (slw - 1) / 126) octaves a block); r = 2^lg;
 *             dph = (1 - r) / W x 2^32; the mix; tail 64 blocks.
 */
static void adv_octControl(int16_t *unit, const adv_fx_ctl_t *c)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);
	const float lgT = advOctSemi[c->dpt & 127u] * (1.0f / 12.0f);

	adv_hdrStep(&s->h, c, ADV_OCT_TAIL, 4u);
	{
		const int32_t fq = (int32_t)(bbdMixGain[c->rate & 127u] >> 16);
		const int32_t kT = s->h.mono ? fq : -((fq * 2) / 3);
		const int32_t diff = kT - s->kEnd;

		if (((diff < 0) ? -diff : diff) < 16) {
			s->k0 = kT;
			s->ks = 0;
		} else {
			s->k0 = s->kEnd;
			s->ks = adv_stepOf(diff, 4u);
		}
		s->kEnd = s->k0 + (s->ks << 4);
	}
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

/*
 * The Alkaline's form (S109 P3; S109 P4). Per pass (an output pair): the
 * shift first, the outputs mixed, then the ring written with the fuzzed input
 * (the heads read at least ADV_OCT_D0 ring samples behind w, never this
 * pass's sample; the inputs are not live across the heads).
 * The fuzz (S109 P4): u = sat(5 v); v + f ((u / 5 - v) - u^3 / 15), the cube
 * in Q15 (2 u x (2 u x u >> 16) >> 16). Below the knee (|v| < 6,553) the
 * first term is 0 and it is v - f (5 v)^3 / 15; above it the output limits
 * at f (2 / 3) of the knee plus (1 - f) v. f = 0 writes v exactly.
 * The ramps (S109 P4): the mix share in m's low half (0 .. 32,767) and the
 * fuzz factor in its high half; one add steps both exactly (the low half
 * never leaves its range, so no carry crosses); SMLAWB reads the mix
 * (adv_xf()), SMLAWT the fuzz. The packed word saved the add and a register.
 */
static __attribute__((noinline)) void adv_octRenderMono(int16_t *unit, int16_t *left,
                                                         int16_t *right)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);
	int16_t *const ring = unit;
	const int32_t dph = s->dph;
	const uint32_t mks = ((uint32_t)s->ks << 16) + (uint32_t)s->h.ms;
	uint32_t m = ((uint32_t)s->k0 << 16) + (uint32_t)s->h.m0;
	uint32_t w = s->w, ph = s->ph;
	int32_t sq = s->sq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;

	do {
		const int32_t sh = ADV_OCT_SHIFT(ring, w, ph);
		const int32_t x0 = left[0], x1 = left[1];
		int16_t o0, o1;

		o0 = adv_xf(x0, sq + sh, m);
		o1 = adv_xf(x1, sh << 1, m);
		left[0] = o0;
		left[1] = o1;
		right[0] = o0;
		right[1] = o1;
		{
			const int32_t v = (x0 + x1) >> 1;
			const int32_t u = adv_ssat16(v + (v << 2));
			const int32_t u2 = u << 1;
			const int32_t t = adv_smulwb(u2, (uint32_t)adv_smulwb(u2, (uint32_t)u));

			ring[w & (ADV_OCT_RING - 1u)] = (int16_t)adv_smlawt(adv_smlawb(t,
			    ADV_OCT_FZ_CUBE15, adv_smulwb(u2, ADV_OCT_FZ_INV5) - v) << 1, m, v);
		}
		sq = sh;
		left += 2;
		right += 2;
		w++;
		ph += (uint32_t)dph;
		m += mks;
	} while (left != end);
	s->w = w;
	s->ph = ph;
	s->sq = sq;
}

/*
 * The Colloid's form (S109 P3; S109 P4: both routes): the mid shifted and
 * mixed into each side's own dry. The shift is formed first and the ring
 * written last: the heads read at least ADV_OCT_D0 ring samples behind w,
 * never the sample this pass writes, so each input is loaded, mixed and
 * stored in turn with only their sum kept (the four inputs live across the
 * heads spilled 15 instructions a pass).
 * The fuzz (S109 P4) at the ring write: v - f v^3 / 3 (the Colloid's signal
 * is near full scale already: no gain, no knee; it never folds back, and at
 * full scale and full fuzz it gives 2 / 3); the high half of m holds
 * -2 f / 3, which SMLAWT halves on the cube of 2 v. The packed ramps as the
 * Alkaline's form. Writing the fuzz at the ring (memoryless; the ring feeds
 * only the shifted voice) instead of on the shift measured 81 -> 77 a pair
 * with the packed word; on the shift it spilled to 85.
 */
static __attribute__((noinline)) void adv_octLoopStereo(AdvOct *s, int16_t *ring, int16_t *left,
                                                         int16_t *right)
{
	const int32_t dph = s->dph;
	const uint32_t mks = ((uint32_t)s->ks << 16) + (uint32_t)s->h.ms;
	uint32_t m = ((uint32_t)s->k0 << 16) + (uint32_t)s->h.m0;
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
		{
			const int32_t v = sum >> 2, v2 = v << 1;

			ring[w & (ADV_OCT_RING - 1u)] = (int16_t)adv_smlawt(adv_smulwb(v2,
			    (uint32_t)adv_smulwb(v2, (uint32_t)v)), m, v);
		}
		sq = sh;
		left += 2;
		right += 2;
		w++;
		ph += (uint32_t)dph;
		m += mks;
	} while (left != end);
	s->w = w;
	s->ph = ph;
	s->sq = sq;
}

/*
 * The Colloid's render (S109 P4): its own form in both routes. The fuzz law
 * is per engine (the Alkaline's x5 knee), so the mono routes no longer borrow
 * the Alkaline's loop (P3); with L = R the Colloid's form gives the same
 * signal there.
 */
static __attribute__((noinline)) void adv_octRenderStereo(int16_t *unit, int16_t *left,
                                                           int16_t *right, const uint8_t src)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit);

	(void)src;
	adv_octLoopStereo(s, unit, left, right);
}
```

#### C1.5 — the folds: the `vol` fade, :1046–1075 and :1161–1202

**What:** `ADV_FOLD_FADE` 16 (`ADV_FOLD_FADE_SH` 4, asserted equal). The control passes
`adv_hdrStepT()` the mix's share × min(`vol`, 16)/16.
- At `vol` 0 the share is 0: the mix law's exact zero, so the output is the input whatever `frq`,
  `mix` or the note.
- From 16 up, the depth law is the Drum's, unchanged.

**Why:** your folds note (plan §2). At the Drum's lowest depth every kind still colours the sound,
so the effect itself must fade out.

**Measured:**
- ADV-FOLD: `vol` 0 is the input exactly over every kind, form, every 7th `frq`, and `mix` 1 / 64
  / 127, 8 blocks with a note.
- The share below 16 equals 32,767·`vol`/16.
- The Drum's-law references hold from 16 up.
- The `fade` break is caught.

```c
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
 * The vol fade (S109 P4; S109_P4_TWEAKS.md §2).
 * What:       the fold's wet share is the mix row's x min(vol, 16) / 16: vol 0
 *             is the input exactly, whatever frq, mix or the note; over vol
 *             0 .. 16 the folded sound fades in at the Drum's lowest depth;
 *             from 16 the depth law is the Drum's, unchanged.
 * Why:        the user: "at 0 the effect should not affect the sound at all,
 *             regardless of the other parameters". At the Drum's lowest depth
 *             every kind still colours the sound (the bias and its
 *             normalisation, Sin's shape, Asn's accent, Chb's T3, Fd2's second
 *             fold), so the effect itself must fade out.
 */
#define ADV_FOLD_FADE       16u
#define ADV_FOLD_FADE_SH    4u
_Static_assert((1u << ADV_FOLD_FADE_SH) == ADV_FOLD_FADE, "the fade divides by a shift");
```

```c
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
 *             block's start). The mix, its target the share x min(vol, 16) /
 *             16 (S109 P4, ADV_FOLD_FADE); tail 1 block (no memory).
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

	{
		/* S109 P4: vol 0 is no effect at all: the wet share x min(vol, 16) / 16
		 * (ADV_FOLD_FADE; the mix law's exact zero at 0) */
		const uint32_t dv = c->dpt & 127u;

		adv_hdrStepT(&s->h, c, 1u, 5u, (int32_t)(((bbdMixGain[c->mix & 127u] >> 16)
		             * ((dv < ADV_FOLD_FADE) ? dv : ADV_FOLD_FADE)) >> ADV_FOLD_FADE_SH));
	}
	s->now = now;
```

#### C1.6 — the value texts and the table, :1421–1488

**What:**
- **`adv_phsText3()`:** `dpt` signed; `rte` and `mix` plain. P3's `rst` / `hld` and signed
  offsets are gone.
- **`adv_octText3()`** (new): `int` the plain signed value; `fuz` and `mix` plain.
- **`adv_bipolarText3()`** now serves `cmb` only.
- **`oct`'s row names:** `int` / `fuz`, long names "Interval" / "Fuzz".

**Law:** ADV-TEXT.

```c
}

/* phs: dpt the signed depth, value - 63; rte and mix their numbers (S109 P4:
 * rte is a plain unipolar row; P3's "rst" / "hld" and signed offsets are gone) */
static uint8_t adv_phsText3(const uint8_t row, const uint8_t value, char out[3])
{
	const uint32_t v = value & 127u;

	if (row == ADVFX_ROW_DPT) {
		adv_signed3((int32_t)v - 63, out);
	} else {
		adv_unsigned3(v, out);
	}
	return 1u;
}

/* cmb: fbk and tun value - 63 (feedback, semitones) */
static uint8_t adv_bipolarText3(const uint8_t row, const uint8_t value, char out[3])
{
	if (row == ADVFX_ROW_MIX)
		adv_unsigned3(value & 127u, out);
	else
		adv_signed3((int32_t)(value & 127u) - 63, out);
	return 1u;
}

/* oct (S109 P4): dpt the interval as the plain signed value, v - 63 (no
 * special labels); fuz and mix their numbers */
static uint8_t adv_octText3(const uint8_t row, const uint8_t value, char out[3])
{
	if (row == ADVFX_ROW_DPT)
		adv_signed3((int32_t)(value & 127u) - 63, out);
	else
		adv_unsigned3(value & 127u, out);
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
	            adv_tailDone, { "int", "fuz", "mix" }, { "Interval", "Fuzz", "Mix" },
	            adv_octText3 },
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

#### C1 — the complete diff

```diff
diff --git a/Core/DSP/Instruments/Chorus/AdvFx.c b/Core/DSP/Instruments/Chorus/AdvFx.c
index d75df574..9402dd94 100644
--- a/Core/DSP/Instruments/Chorus/AdvFx.c
+++ b/Core/DSP/Instruments/Chorus/AdvFx.c
@@ -1,6 +1,8 @@
 /*
- * AdvFx.c - the Advanced types' effect table and its types (S109 P2; S109 P3).
- * Contract: AdvFx.h. Plans: S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md.
+ * AdvFx.c - the Advanced types' effect table and its types (S109 P2; S109 P3;
+ * S109 P4).
+ * Contract: AdvFx.h. Plans: S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md,
+ * S109_P4_TWEAKS.md.
  *
  * Types (ADV_FX_*, InstrumentManager.h):
  *   off  0  no unit, no work.
@@ -15,10 +17,12 @@
  *           feedback 0.7. dpt bipolar: 63 no sweep; below, the smaller chain;
  *           above, the larger, the depth rising to each end (the chains: 4 /
  *           8 stages in the one-channel form, 4 / 6 in the Colloid's stereo
- *           form; the switch crossfades over one block). rte: 0 stopped at the
- *           reset phase, 1 stopped where it is, 2 .. 63 an LFO 0.05 .. 20 Hz
- *           (log), 64 .. 127 audio rate tuned to the played note, semitones
- *           (96 = the note). mix: the clean input against the phaser's own
+ *           form; the switch crossfades over one block). rte (S109 P4: a
+ *           plain 0 .. 127 that rises everywhere): 0 stopped at the reset
+ *           phase, 1 stopped where it is, 2 .. 63 an LFO 0.05 .. 20 Hz (log),
+ *           64 .. 127 audio rate tuned to the played note, one semitone a step
+ *           to the note x 4 at 127, over a floor rising half a semitone a step
+ *           from 20 Hz. mix: the clean input against the phaser's own
  *           output (the dry and the allpass chain summed equally), so 127 is
  *           the full phaser. The same sign on both sides.
  *   cmb  3  a comb tuned to the played note: an interpolated read at
@@ -31,16 +35,19 @@
  *           in both routes (the wet band 11 kHz), its wet to both sides.
  *   oct  4  octave / harmonics doubler: a two-head granular pitch shifter at
  *           half rate on one 1,024-sample ring (heads half a window apart,
- *           triangular crossfade, window 480 ring samples, 21.8 ms); dpt the
- *           interval, one semitone a step, -63 .. +64 (63 = 0); rte the
- *           detune, one cent a step, -63 .. +64; mix dry / wet (S109 P3: was a
- *           level over a unity dry). The interval glides: on the Colloid at
- *           its slw row's rate, on the Alkaline at its slide's (22 ms). The
- *           Colloid's stereo route shifts the mid and mixes it into both
- *           sides; its mono routes run the one-channel form.
+ *           triangular crossfade, window 480 ring samples, 21.8 ms). S109 P4:
+ *           dpt the interval, one bipolar row, -63 .. +64 (63 = 0), +-2
+ *           octaves at the ends, every semitone exact at a value and the
+ *           values between 33 / 50 / 67-cent detunes (advOctSemi[]); rte the
+ *           fuzz, a subtle cubic saturation of the shifted voice only (the
+ *           ring's input; the dry never passes through it); mix dry / wet.
+ *           The interval glides: on the Colloid at its slw row's rate, on the
+ *           Alkaline at its slide's (22 ms). The Colloid shifts the mid and
+ *           mixes it into both sides, in both routes.
  *   Tri .. Fd2  5 .. 12  the Drum's WFd fold types (voiceFold.c), one type
  *           each, the Drum's laws: dpt vol (the depth, squared, x1 .. x8;
- *           TrI x1 .. x16), rte frq (each type's second control: Tri / Sin /
+ *           TrI x1 .. x16; S109 P4: vol 0 is no effect at all, the folded
+ *           sound fading in over vol 0 .. 16), rte frq (each type's second control: Tri / Sin /
  *           TrI the bias, TrD / SnD the decay time, Asn the even accent, Chb
  *           the T3 blend, Fd2 the stage-2 ratio), mix dry / wet. The signal
  *           enters through a fixed per-engine input gain (the Drum's inGain
@@ -90,7 +97,8 @@ _Static_assert(ADV_FX_FOLD_FD2 - ADV_FX_FOLD_TRI == VOICE_FOLD_FD2 &&
 /*
  * The DSP multiplies (S109 P2; the chorus's bbd_* set, BbdChorus.c).
  * What:       adv_smlawb(a, b, acc) = acc + (a x (int16)b[15:0]) >> 16, and
- *             adv_smlawt with b's high half; adv_smulwb without an
+ *             adv_smlawt with b's high half (S109 P4: the doubler's fuzz
+ *             reads its packed ramp's high half); adv_smulwb without an
  *             accumulator; adv_ssat16. One instruction each on the device;
  *             the exact C forms on the host.
  */
@@ -105,6 +113,17 @@ static inline __attribute__((always_inline)) int32_t adv_smlawb(int32_t a, uint3
 #endif
 }
 
+static inline __attribute__((always_inline)) int32_t adv_smlawt(int32_t a, uint32_t b, int32_t acc)
+{
+#if defined(__ARM_FEATURE_DSP)
+	int32_t r;
+	__asm__ ("smlawt %0, %1, %2, %3" : "=r"(r) : "r"(a), "r"(b), "r"(acc));
+	return r;
+#else
+	return (int32_t)(((int64_t)a * (int16_t)(b >> 16)) >> 16) + acc;
+#endif
+}
+
 static inline __attribute__((always_inline)) int32_t adv_smulwb(int32_t a, uint32_t b)
 {
 #if defined(__ARM_FEATURE_DSP)
@@ -180,18 +199,19 @@ static inline __attribute__((always_inline)) int32_t adv_stepOf(const int32_t di
 }
 
 /*
- * The block's common control (S109 P3).
+ * The block's common control (S109 P3; S109 P4: the target as an argument).
  * What:       the quiet count and the tail; the form; the mix ramp: the target
- *             wet share mT (bbdMixGain[mix] >> 16, linear), the step per pass
- *             (passes = 1 << sh: 32 at the full rate, 16 at half rate) from
- *             the last block's end. A difference below one step per pass lands
- *             at once (the ramp's floor would otherwise stop short of the
- *             target: the ends 0 and 32,767 must be exact).
+ *             wet share mT, the step per pass (passes = 1 << sh: 32 at the
+ *             full rate, 16 at half rate) from the last block's end. A
+ *             difference below one step per pass lands at once (the ramp's
+ *             floor would otherwise stop short of the target: the ends 0 and
+ *             32,767 must be exact). adv_hdrStep() passes the mix row's share
+ *             (bbdMixGain[mix] >> 16, linear); the folds pass it scaled by
+ *             their vol fade (S109 P4, adv_foldControl()).
  */
-static inline void adv_hdrStep(AdvHdr *h, const adv_fx_ctl_t *c, const uint16_t tail,
-                               const uint32_t sh)
+static inline void adv_hdrStepT(AdvHdr *h, const adv_fx_ctl_t *c, const uint16_t tail,
+                                const uint32_t sh, const int32_t mT)
 {
-	const int32_t mT = (int32_t)(bbdMixGain[c->mix & 127u] >> 16);
 	const int32_t diff = mT - h->mEnd;
 
 	h->idle = c->quiet ? (uint16_t)((h->idle < 0xFFFFu) ? h->idle + 1u : 0xFFFFu) : 0u;
@@ -208,6 +228,13 @@ static inline void adv_hdrStep(AdvHdr *h, const adv_fx_ctl_t *c, const uint16_t
 	}
 }
 
+/* the common control with the mix row's own share (every type but the folds) */
+static inline void adv_hdrStep(AdvHdr *h, const adv_fx_ctl_t *c, const uint16_t tail,
+                               const uint32_t sh)
+{
+	adv_hdrStepT(h, c, tail, sh, (int32_t)(bbdMixGain[c->mix & 127u] >> 16));
+}
+
 static uint8_t adv_tailDone(const int16_t *unit)
 {
 	const AdvHdr *const h = (const AdvHdr *)(const void *)(unit + ADVFX_STATE_OFS);
@@ -276,6 +303,11 @@ _Static_assert(sizeof(AdvPhs) <= ADVFX_STATE_BYTES, "AdvPhs must fit the unit's
 #define ADV_PHS_FS_PASS    (0.5f * REAL_FS)   /* passes a second */
 #define ADV_PHS_LFO_LO     0.05f     /* rte 2 */
 #define ADV_PHS_LFO_OCT    8.64385619f   /* log2(20 / 0.05): rte 63 is 20 Hz */
+#define ADV_PHS_LOG2_LO    (-4.32192809f) /* log2 0.05: rte 2 (S109 P4) */
+#define ADV_PHS_LOG2_20    4.32192809f    /* log2 20: the floor at rte 63 (S109 P4) */
+/* the tuned rate's top (S109 P4): rte 127 is the note x 2^(24 / 12) = x 4,
+ * so the note x 2^((rte - ADV_PHS_TUNE_AT1) / 12) */
+#define ADV_PHS_TUNE_AT1   103.0f
 
 static void adv_phsInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
 {
@@ -291,17 +323,23 @@ static void adv_phsInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
 }
 
 /*
- * The block's control (S109 P3).
+ * The block's control (S109 P3; S109 P4: the rate law).
  * What:       the side and depth from dpt (d = dpt - 63: below 0 the smaller
  *             chain, above the larger, 0 keeps the side; the magnitude min(|d|,
  *             63) / 63); the tap blend ramps to the side over one block; the
  *             sweep's ends from advPhsA[] (half rate, linear interpolation)
  *             about index 64: 64 -+ 63 depth; the rate: rte 0 holds the phase
  *             at 0 (the sweep's start), 1 holds it where it is, 2 .. 63 the
- *             LFO 0.05 x 400^((rte - 2) / 61) Hz, 64 .. 127 the played note x
- *             2^((rte - 96) / 12) (adv_noteLog2()), each capped at fs / 4 (the
- *             triangle's step at most half a cycle a pass); the mix; the
- *             tail.
+ *             LFO 0.05 x 400^((rte - 2) / 61) Hz, 64 .. 127 (S109 P4) the
+ *             higher of the tuned rate, the played note (adv_noteLog2()) x
+ *             2^((rte - 103) / 12) (one semitone a step, the note x 4 at 127),
+ *             and a floor, 20 Hz x 2^((rte - 63) / 24) (half a semitone a step:
+ *             a low note's tuned rate at 64 would fall below the LFO's 20 Hz at
+ *             63; the tuned rate, rising twice as fast, overtakes it before 127
+ *             for any note above 32 Hz), compared in log2 Hz (one exp2); each
+ *             capped at fs / 4 (the triangle's step at most half a cycle a
+ *             pass). The rate rises at every value, for every note
+ *             (S109_P4_TWEAKS.md §1.3); the mix; the tail.
  */
 static void adv_phsControl(int16_t *unit, const adv_fx_ctl_t *c)
 {
@@ -327,10 +365,14 @@ static void adv_phsControl(int16_t *unit, const adv_fx_ctl_t *c)
 	s->aSpanS = (aHi - aLo) * (1.0f / 2147483648.0f);
 	if (r == 0u)
 		s->ph = 0u;
-	if (r >= 64u)
-		hz = alk_exp2f(adv_noteLog2(c) + ((float)r - 96.0f) * (1.0f / 12.0f));
-	else if (r >= 2u)
-		hz = ADV_PHS_LFO_LO * alk_exp2f((float)(r - 2u) * (ADV_PHS_LFO_OCT / 61.0f));
+	if (r >= 2u) {
+		float lg = ADV_PHS_LOG2_LO + (float)(r - 2u) * (ADV_PHS_LFO_OCT / 61.0f);
+
+		if (r >= 64u)
+			lg = fmaxf(ADV_PHS_LOG2_20 + (float)(r - 63u) * (1.0f / 24.0f),
+			           adv_noteLog2(c) + ((float)r - ADV_PHS_TUNE_AT1) * (1.0f / 12.0f));
+		hz = alk_exp2f(lg);
+	}
 	hz = fminf(hz, 0.25f * REAL_FS);
 	s->inc = (uint32_t)(hz * (4294967296.0f / ADV_PHS_FS_PASS));
 }
@@ -724,7 +766,9 @@ static __attribute__((noinline)) void adv_cmbRenderStereo(int16_t *unit, int16_t
  *             sample, (1 - r) / W x 2^32 (signed); sq the last shifted value
  *             (the outputs' interpolation); lg / lgSet the interval in octaves
  *             as it glides (S109 P3), lgSet 0 until the first block, which
- *             lands at once.
+ *             lands at once; k0 / ks / kEnd the fuzz factor (S109 P4, Q15:
+ *             the Alkaline's loop takes f, the Colloid's -2 f / 3) at the
+ *             block's start, its step a pass, its end.
  *             Head 1 reads at D0 + W ph, head 2 at D0 + W (ph + 1/2), each
  *             interpolated; the triangular windows g1 = 1 - |2 ph - 1| and
  *             g2 = 1 - g1 sum to 1, and each is 0 where its head jumps.
@@ -740,6 +784,20 @@ static __attribute__((noinline)) void adv_cmbRenderStereo(int16_t *unit, int16_t
  * slw 1 is 1 octave a ms, 127 is 1 octave in 10 s, log between */
 #define ADV_OCT_COL_STEP_MAX (((float)OUTPUT_DMA_SIZE / REAL_FS) / 0.001f)
 #define ADV_OCT_COL_OCT      13.2877124f
+/*
+ * The fuzz's constants (S109 P4; S109_P4_TWEAKS.md §3.2).
+ * What:       the Alkaline's gain into the knee, x5 (its init peak, 0.144 of
+ *             full scale, lands near the Colloid's typical 0.70), applied as
+ *             v + 4 v; its inverse 1 / 5 and the cube's 1 / (3 x 5), Q16 for
+ *             SMULWB / SMLAWB on 2 u (6554 = 65536 / 10, so 2 u x 6554 >> 16 =
+ *             u / 5; -4369 = -65536 / 15); the Colloid's factor -2 / 3 (the
+ *             SMLAWT on 2 v's cube halves it: -f / 3).
+ * Why:        measured: x8 measured 22.5 % THD at the Alkaline's init level
+ *             (aggressive); x5 gives 4.88 % at full fuzz there against the
+ *             Colloid's 4.64 % at its typical level (probe.txt).
+ */
+#define ADV_OCT_FZ_INV5      6554u
+#define ADV_OCT_FZ_CUBE15    ((uint32_t)(uint16_t)(int16_t)-4369)
 typedef struct {
 	AdvHdr   h;
 	uint32_t w;
@@ -749,6 +807,7 @@ typedef struct {
 	float    lg;
 	uint8_t  lgSet;
 	uint8_t  pad[3];
+	int32_t  k0, ks, kEnd;
 } AdvOct;
 _Static_assert(sizeof(AdvOct) <= ADVFX_STATE_BYTES, "AdvOct must fit the unit's tail");
 _Static_assert(ADV_OCT_D0 + ADV_OCT_W + 2u <= ADV_OCT_RING, "the heads must stay inside the ring");
@@ -765,9 +824,13 @@ static void adv_octInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
 }
 
 /*
- * The block's control (S109 P3).
- * What:       the target interval lgT = ((dpt - 63) + (rte - 63) / 100) / 12
- *             octaves (one semitone and one cent a step); lg glides to it:
+ * The block's control (S109 P3; S109 P4).
+ * What:       the target interval lgT = advOctSemi[dpt] / 12 octaves (S109 P4:
+ *             one row, +-24 semitones, exact semitones at the table's anchors;
+ *             AdvFxTables.c); the fuzz factor's target from rte (f = rte / 127
+ *             in Q15, the linear mix table's wet half; the Alkaline's loop
+ *             takes f, the Colloid's -2 f / 3), ramped a pass from the last
+ *             block's end and landing as the mix does; lg glides to lgT:
  *             the Alkaline exponentially at its slide's rate
  *             (ADV_OCT_ALK_KEEP a block), the Colloid at its slw row's
  *             constant rate (slw 0 at once; 1 .. 127: ADV_OCT_COL_STEP_MAX x
@@ -777,10 +840,23 @@ static void adv_octInit(int16_t *unit, const uint8_t mono, const uint8_t dpt)
 static void adv_octControl(int16_t *unit, const adv_fx_ctl_t *c)
 {
 	AdvOct *const s = ADV_STATE(AdvOct, unit);
-	const float lgT = (((float)(c->dpt & 127u) - 63.0f)
-	                 + 0.01f * ((float)(c->rate & 127u) - 63.0f)) * (1.0f / 12.0f);
+	const float lgT = advOctSemi[c->dpt & 127u] * (1.0f / 12.0f);
 
 	adv_hdrStep(&s->h, c, ADV_OCT_TAIL, 4u);
+	{
+		const int32_t fq = (int32_t)(bbdMixGain[c->rate & 127u] >> 16);
+		const int32_t kT = s->h.mono ? fq : -((fq * 2) / 3);
+		const int32_t diff = kT - s->kEnd;
+
+		if (((diff < 0) ? -diff : diff) < 16) {
+			s->k0 = kT;
+			s->ks = 0;
+		} else {
+			s->k0 = s->kEnd;
+			s->ks = adv_stepOf(diff, 4u);
+		}
+		s->kEnd = s->k0 + (s->ks << 4);
+	}
 	if (!s->lgSet) {
 		s->lg = lgT;
 		s->lgSet = 1u;
@@ -813,36 +889,58 @@ static void adv_octControl(int16_t *unit, const adv_fx_ctl_t *c)
 		h1_ + (((h2_ - h1_) * ((v_ < 0) ? -v_ : v_)) >> 15);                  \
 	})
 
+/*
+ * The Alkaline's form (S109 P3; S109 P4). Per pass (an output pair): the
+ * shift first, the outputs mixed, then the ring written with the fuzzed input
+ * (the heads read at least ADV_OCT_D0 ring samples behind w, never this
+ * pass's sample; the inputs are not live across the heads).
+ * The fuzz (S109 P4): u = sat(5 v); v + f ((u / 5 - v) - u^3 / 15), the cube
+ * in Q15 (2 u x (2 u x u >> 16) >> 16). Below the knee (|v| < 6,553) the
+ * first term is 0 and it is v - f (5 v)^3 / 15; above it the output limits
+ * at f (2 / 3) of the knee plus (1 - f) v. f = 0 writes v exactly.
+ * The ramps (S109 P4): the mix share in m's low half (0 .. 32,767) and the
+ * fuzz factor in its high half; one add steps both exactly (the low half
+ * never leaves its range, so no carry crosses); SMLAWB reads the mix
+ * (adv_xf()), SMLAWT the fuzz. The packed word saved the add and a register.
+ */
 static __attribute__((noinline)) void adv_octRenderMono(int16_t *unit, int16_t *left,
                                                          int16_t *right)
 {
 	AdvOct *const s = ADV_STATE(AdvOct, unit);
 	int16_t *const ring = unit;
-	const int32_t dph = s->dph, ms = s->h.ms;
-	int32_t m = s->h.m0;
+	const int32_t dph = s->dph;
+	const uint32_t mks = ((uint32_t)s->ks << 16) + (uint32_t)s->h.ms;
+	uint32_t m = ((uint32_t)s->k0 << 16) + (uint32_t)s->h.m0;
 	uint32_t w = s->w, ph = s->ph;
 	int32_t sq = s->sq;
 	int16_t *const end = left + OUTPUT_DMA_SIZE;
 
 	do {
+		const int32_t sh = ADV_OCT_SHIFT(ring, w, ph);
 		const int32_t x0 = left[0], x1 = left[1];
-		int32_t sh;
 		int16_t o0, o1;
 
-		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)((x0 + x1) >> 1);
-		sh = ADV_OCT_SHIFT(ring, w, ph);
 		o0 = adv_xf(x0, sq + sh, m);
 		o1 = adv_xf(x1, sh << 1, m);
 		left[0] = o0;
 		left[1] = o1;
 		right[0] = o0;
 		right[1] = o1;
+		{
+			const int32_t v = (x0 + x1) >> 1;
+			const int32_t u = adv_ssat16(v + (v << 2));
+			const int32_t u2 = u << 1;
+			const int32_t t = adv_smulwb(u2, (uint32_t)adv_smulwb(u2, (uint32_t)u));
+
+			ring[w & (ADV_OCT_RING - 1u)] = (int16_t)adv_smlawt(adv_smlawb(t,
+			    ADV_OCT_FZ_CUBE15, adv_smulwb(u2, ADV_OCT_FZ_INV5) - v) << 1, m, v);
+		}
 		sq = sh;
 		left += 2;
 		right += 2;
 		w++;
 		ph += (uint32_t)dph;
-		m += ms;
+		m += mks;
 	} while (left != end);
 	s->w = w;
 	s->ph = ph;
@@ -850,18 +948,26 @@ static __attribute__((noinline)) void adv_octRenderMono(int16_t *unit, int16_t *
 }
 
 /*
- * The Colloid's stereo form (S109 P3): the mid shifted and mixed into each
- * side's own dry. The shift is formed
- * first and the ring written last: the heads read at least ADV_OCT_D0 ring
- * samples behind w, never the sample this pass writes, so each input is
- * loaded, mixed and stored in turn with only their sum kept (the four inputs
- * live across the heads spilled 15 instructions a pass).
+ * The Colloid's form (S109 P3; S109 P4: both routes): the mid shifted and
+ * mixed into each side's own dry. The shift is formed first and the ring
+ * written last: the heads read at least ADV_OCT_D0 ring samples behind w,
+ * never the sample this pass writes, so each input is loaded, mixed and
+ * stored in turn with only their sum kept (the four inputs live across the
+ * heads spilled 15 instructions a pass).
+ * The fuzz (S109 P4) at the ring write: v - f v^3 / 3 (the Colloid's signal
+ * is near full scale already: no gain, no knee; it never folds back, and at
+ * full scale and full fuzz it gives 2 / 3); the high half of m holds
+ * -2 f / 3, which SMLAWT halves on the cube of 2 v. The packed ramps as the
+ * Alkaline's form. Writing the fuzz at the ring (memoryless; the ring feeds
+ * only the shifted voice) instead of on the shift measured 81 -> 77 a pair
+ * with the packed word; on the shift it spilled to 85.
  */
 static __attribute__((noinline)) void adv_octLoopStereo(AdvOct *s, int16_t *ring, int16_t *left,
                                                          int16_t *right)
 {
-	const int32_t dph = s->dph, ms = s->h.ms;
-	int32_t m = s->h.m0;
+	const int32_t dph = s->dph;
+	const uint32_t mks = ((uint32_t)s->ks << 16) + (uint32_t)s->h.ms;
+	uint32_t m = ((uint32_t)s->k0 << 16) + (uint32_t)s->h.m0;
 	uint32_t w = s->w, ph = s->ph;
 	int32_t sq = s->sq;
 	int16_t *const end = left + OUTPUT_DMA_SIZE;
@@ -883,13 +989,18 @@ static __attribute__((noinline)) void adv_octLoopStereo(AdvOct *s, int16_t *ring
 		x = right[1];
 		sum += x;
 		right[1] = adv_xf(x, sh << 1, m);
-		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)(sum >> 2);
+		{
+			const int32_t v = sum >> 2, v2 = v << 1;
+
+			ring[w & (ADV_OCT_RING - 1u)] = (int16_t)adv_smlawt(adv_smulwb(v2,
+			    (uint32_t)adv_smulwb(v2, (uint32_t)v)), m, v);
+		}
 		sq = sh;
 		left += 2;
 		right += 2;
 		w++;
 		ph += (uint32_t)dph;
-		m += ms;
+		m += mks;
 	} while (left != end);
 	s->w = w;
 	s->ph = ph;
@@ -897,10 +1008,10 @@ static __attribute__((noinline)) void adv_octLoopStereo(AdvOct *s, int16_t *ring
 }
 
 /*
- * The Colloid's render (S109 P3): the one-channel form in a mono route (form
- * 1: L and R are the same signal, so the pair's mean is the four samples'
- * mean and the ring holds the same values in either form; a route change
- * needs no re-seed), the stereo form otherwise.
+ * The Colloid's render (S109 P4): its own form in both routes. The fuzz law
+ * is per engine (the Alkaline's x5 knee), so the mono routes no longer borrow
+ * the Alkaline's loop (P3); with L = R the Colloid's form gives the same
+ * signal there.
  */
 static __attribute__((noinline)) void adv_octRenderStereo(int16_t *unit, int16_t *left,
                                                            int16_t *right, const uint8_t src)
@@ -908,10 +1019,7 @@ static __attribute__((noinline)) void adv_octRenderStereo(int16_t *unit, int16_t
 	AdvOct *const s = ADV_STATE(AdvOct, unit);
 
 	(void)src;
-	if (s->h.form)
-		adv_octRenderMono(unit, left, right);
-	else
-		adv_octLoopStereo(s, unit, left, right);
+	adv_octLoopStereo(s, unit, left, right);
 }
 
 /* ======================================================================
@@ -950,6 +1058,22 @@ static __attribute__((noinline)) void adv_octRenderStereo(int16_t *unit, int16_t
 #define ADV_FOLD_IN_ALK     5.0f
 #define ADV_FOLD_IN_COL     1.0f
 
+/*
+ * The vol fade (S109 P4; S109_P4_TWEAKS.md §2).
+ * What:       the fold's wet share is the mix row's x min(vol, 16) / 16: vol 0
+ *             is the input exactly, whatever frq, mix or the note; over vol
+ *             0 .. 16 the folded sound fades in at the Drum's lowest depth;
+ *             from 16 the depth law is the Drum's, unchanged.
+ * Why:        the user: "at 0 the effect should not affect the sound at all,
+ *             regardless of the other parameters". At the Drum's lowest depth
+ *             every kind still colours the sound (the bias and its
+ *             normalisation, Sin's shape, Asn's accent, Chb's T3, Fd2's second
+ *             fold), so the effect itself must fade out.
+ */
+#define ADV_FOLD_FADE       16u
+#define ADV_FOLD_FADE_SH    4u
+_Static_assert((1u << ADV_FOLD_FADE_SH) == ADV_FOLD_FADE, "the fade divides by a shift");
+
 /*
  * State (S109 P3).
  * What:       kind (the row's VOICE_FOLD_*, set by its init); now (the kind
@@ -1051,7 +1175,8 @@ static uint8_t adv_foldNow(const uint8_t kind, const uint8_t form)
  *             Q6. The bias word (Q22; 2^22 for the kinds without a bias) and
  *             Sin's DC term ramp from the last block's end (the first block
  *             lands at once; a change under one step a sample lands at the
- *             block's start). The mix; tail 1 block (no memory).
+ *             block's start). The mix, its target the share x min(vol, 16) /
+ *             16 (S109 P4, ADV_FOLD_FADE); tail 1 block (no memory).
  */
 static void adv_foldControl(int16_t *unit, const adv_fx_ctl_t *c)
 {
@@ -1066,7 +1191,14 @@ static void adv_foldControl(int16_t *unit, const adv_fx_ctl_t *c)
 	int32_t bT = ADV_VF_Q22;
 	float kCT = 0.0f, a0, a1;
 
-	adv_hdrStep(&s->h, c, 1u, 5u);
+	{
+		/* S109 P4: vol 0 is no effect at all: the wet share x min(vol, 16) / 16
+		 * (ADV_FOLD_FADE; the mix law's exact zero at 0) */
+		const uint32_t dv = c->dpt & 127u;
+
+		adv_hdrStepT(&s->h, c, 1u, 5u, (int32_t)(((bbdMixGain[c->mix & 127u] >> 16)
+		             * ((dv < ADV_FOLD_FADE) ? dv : ADV_FOLD_FADE)) >> ADV_FOLD_FADE_SH));
+	}
 	s->now = now;
 	if (now == VOICE_FOLD_TRD || now == VOICE_FOLD_SND) {
 		float e = c->trig ? 1.0f : s->e;
@@ -1288,30 +1420,21 @@ static uint8_t adv_numText3(const uint8_t row, const uint8_t value, char out[3])
 	return 1u;
 }
 
-/* phs: dpt the signed depth, value - 63; rte "rst", "hld", the LFO step, or the
- * tuned semitone offset, value - 96, always signed (" +5", "  0", "-12") */
+/* phs: dpt the signed depth, value - 63; rte and mix their numbers (S109 P4:
+ * rte is a plain unipolar row; P3's "rst" / "hld" and signed offsets are gone) */
 static uint8_t adv_phsText3(const uint8_t row, const uint8_t value, char out[3])
 {
 	const uint32_t v = value & 127u;
 
 	if (row == ADVFX_ROW_DPT) {
 		adv_signed3((int32_t)v - 63, out);
-	} else if (row == ADVFX_ROW_RTE) {
-		if (v == 0u)
-			memcpy(out, "rst", 3);
-		else if (v == 1u)
-			memcpy(out, "hld", 3);
-		else if (v < 64u)
-			adv_unsigned3(v, out);
-		else
-			adv_signed3((int32_t)v - 96, out);
 	} else {
 		adv_unsigned3(v, out);
 	}
 	return 1u;
 }
 
-/* cmb and oct: dpt and rte value - 63 (feedback, semitones, cents) */
+/* cmb: fbk and tun value - 63 (feedback, semitones) */
 static uint8_t adv_bipolarText3(const uint8_t row, const uint8_t value, char out[3])
 {
 	if (row == ADVFX_ROW_MIX)
@@ -1321,6 +1444,17 @@ static uint8_t adv_bipolarText3(const uint8_t row, const uint8_t value, char out
 	return 1u;
 }
 
+/* oct (S109 P4): dpt the interval as the plain signed value, v - 63 (no
+ * special labels); fuz and mix their numbers */
+static uint8_t adv_octText3(const uint8_t row, const uint8_t value, char out[3])
+{
+	if (row == ADVFX_ROW_DPT)
+		adv_signed3((int32_t)(value & 127u) - 63, out);
+	else
+		adv_unsigned3(value & 127u, out);
+	return 1u;
+}
+
 /* ======================================================================
  * The table (index = the stored fx byte; the row order is MenuText.h
  * fxTypeNames').
@@ -1341,8 +1475,8 @@ const adv_fx_type_t advFxTypes[ADVFX_TYPE_COUNT] = {
 	            adv_tailDone, { "fbk", "tun", "mix" }, { "Feedback", "Tuning", "Mix" },
 	            adv_bipolarText3 },
 	/* oct */ { 1u, adv_octInit, adv_octControl, adv_octRenderMono, adv_octRenderStereo,
-	            adv_tailDone, { "int", "dtn", "mix" }, { "Interval", "Detune", "Mix" },
-	            adv_bipolarText3 },
+	            adv_tailDone, { "int", "fuz", "mix" }, { "Interval", "Fuzz", "Mix" },
+	            adv_octText3 },
 	/* Tri */ ADV_FOLD_ROW(adv_foldInitTri, adv_foldTriMono, adv_foldTriCol, "Bias"),
 	/* TrD */ ADV_FOLD_ROW(adv_foldInitTrd, adv_foldTriMono, adv_foldTriCol, "Decay"),
 	/* Sin */ ADV_FOLD_ROW(adv_foldInitSin, adv_foldSinMono, adv_foldSinCol, "Bias"),
```

### C2 — `tools/chorus/gen_advfx_tables.py`, modify; `AdvFxTables.h` / `.c`, regenerated

**What:**
- **`advOctSemi[128]`:** semitone s (−24 … +24) exactly at the value ±round(|s| × 63/24) from 63,
  and linear between (`oct_anchor()`, `oct_semi()`).
- **The check K3:**
  - every semitone is exact at its anchor (49 in all);
  - the table rises everywhere but 126 → 127;
  - the ends are −24 / +24 and the centre is 0.
- **`--check` is now K4**, and reports "K1–K3 pass".

The table equals the prototype's to 3.3e-7, the prototype having printed 6 decimals.

```diff
diff --git a/tools/chorus/gen_advfx_tables.py b/tools/chorus/gen_advfx_tables.py
index e753dd06..5c755ebf 100644
--- a/tools/chorus/gen_advfx_tables.py
+++ b/tools/chorus/gen_advfx_tables.py
@@ -1,6 +1,6 @@
 #!/usr/bin/env python3
-"""Generate the Advanced effects' tables (S109 P2; S109 P3; S109_P2_EXPANDED_ADV_FX.md,
-S109_P3_FX_FIXES.md).
+"""Generate the Advanced effects' tables (S109 P2; S109 P3; S109 P4;
+S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md, S109_P4_TWEAKS.md).
 
 What:       writes Core/DSP/Instruments/Chorus/AdvFxTables.h/.c:
               advPhsA[128]   float, the phaser's first-order allpass
@@ -16,6 +16,12 @@ What:       writes Core/DSP/Instruments/Chorus/AdvFxTables.h/.c:
                              Colloid); t0 = a / (1 - a) exactly (the delay at
                              DC, a = 1 - k, k = 1 - exp(-2 pi 6000 / fs_ring)),
                              c2 / c4 a least-squares fit over 20 .. 4,200 Hz
+              advOctSemi[128] float, the doubler's interval in semitones per
+                             int byte (S109 P4): v = byte - 63; semitone s
+                             (-24 .. +24) sits exactly at v = +-round(|s| 63
+                             / 24) (the anchors, 2 or 3 values apart); linear
+                             between two anchors (the values between are 33 /
+                             50 / 67-cent detunes); v 64 is +24 as v 63
 Why:        per-block constants for the phaser's sweep and the comb's tuning
             (AdvFx.c): no tan or atan in the control path, as the chorus's
             tables. The comb's period is its read's delay plus the pole's
@@ -23,8 +29,11 @@ Why:        per-block constants for the phaser's sweep and the comb's tuning
             leaves the comb sharp by up to 24.7 cents at 4.2 kHz.
 Checks:     K1 advPhsA strictly increasing in i, every value in (-1, 1);
             K2 advCmbTau's fit within 0.2 cents of the exact phase delay
-            (atan2) from 20 to 4,200 Hz on both rows; K3 --check compares
-            both files byte for byte. Exit 1 on a failure.
+            (atan2) from 20 to 4,200 Hz on both rows; K3 advOctSemi: every
+            semitone -24 .. +24 is exact at its anchor (49 in all), the table
+            never falls and rises everywhere but 126 -> 127, the ends are -24
+            and +24, centre 63 is 0; K4 --check compares both files byte for
+            byte. Exit 1 on a failure.
 Inputs:     --check.
 Outputs:    the two files, or a pass / fail line.
 Accessors:  make -C tools/dsp_test advfx_tables.
@@ -81,6 +90,23 @@ def cmb_tau(fs_ring):
     return t0, c2, c4, worst
 
 
+def oct_anchor(s):
+    """the int value (byte - 63, >= 0) of semitone s >= 0: round(s 63 / 24)"""
+    return int(math.floor(s * 63.0 / 24.0 + 0.5))
+
+
+def oct_semi(byte):
+    """semitones at int byte (S109 P4): exact at the anchors, linear between"""
+    v = byte - 63
+    a = min(abs(v), 63)
+    sign = -1.0 if v < 0 else 1.0
+    for s in range(24):
+        lo, hi = oct_anchor(s), oct_anchor(s + 1)
+        if lo <= a <= hi:
+            return sign * (s + (a - lo) / float(hi - lo))
+    return sign * 24.0
+
+
 def rows(vals, fmt, per):
     out = []
     for k in range(0, len(vals), per):
@@ -91,7 +117,8 @@ def rows(vals, fmt, per):
 def text():
     a = [phs_a(i) for i in range(N)]
     taus = [cmb_tau(FS), cmb_tau(0.5 * FS)]
-    h = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3). Do not edit. */",
+    semi = [oct_semi(i) for i in range(N)]
+    h = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3; S109 P4). Do not edit. */",
          "#ifndef ADV_FX_TABLES_H_",
          "#define ADV_FX_TABLES_H_",
          "",
@@ -106,21 +133,35 @@ def text():
          "extern const float   advPhsA[ADVFX_TABLE_N];",
          "/* the comb's pole delay: [0] full rate, [1] half rate; { t0, c2, c4 } */",
          "extern const float   advCmbTau[2][3];",
+         "/* the doubler's interval, semitones per int byte (S109 P4): exact",
+         " * semitones at round(|s| 63 / 24) from 63, linear between */",
+         "extern const float   advOctSemi[ADVFX_TABLE_N];",
          "",
          "#endif /* ADV_FX_TABLES_H_ */",
          ""]
-    c = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3). Do not edit. */",
+    c = ["/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3; S109 P4). Do not edit. */",
          '#include "AdvFxTables.h"',
          "",
          "const float advPhsA[ADVFX_TABLE_N] = {"] + rows(a, "%.9ef", 4) + ["};", ""]
     c += ["const float advCmbTau[2][3] = {"]
     c += ["    { %.9ef, %.9ef, %.9ef }," % t[:3] for t in taus]
     c += ["};", ""]
-    return "\n".join(h), "\n".join(c), a, taus
+    c += ["const float advOctSemi[ADVFX_TABLE_N] = {"] + rows(semi, "%.9ef", 4) + ["};", ""]
+    return "\n".join(h), "\n".join(c), a, taus, semi
 
 
-def check(a, taus):
+def check(a, taus, semi):
     bad = []
+    exact = {int(round(v)) for v in semi if abs(v - round(v)) < 1e-9}
+    if exact != set(range(-24, 25)):
+        bad.append("K3 advOctSemi: the exact semitones are not -24 .. +24")
+    if any(abs(semi[63 + sg * oct_anchor(s)] - sg * s) > 1e-12
+           for s in range(25) for sg in (-1, 1)):
+        bad.append("K3 advOctSemi: a semitone off its anchor")
+    if any(semi[i + 1] <= semi[i] for i in range(N - 2)) or semi[127] < semi[126]:
+        bad.append("K3 advOctSemi: not rising")
+    if semi[0] != -24.0 or semi[127] != 24.0 or semi[63] != 0.0:
+        bad.append("K3 advOctSemi: the ends or the centre")
     if any(not (-1.0 < v < 1.0) for v in a):
         bad.append("K1 advPhsA outside (-1, 1)")
     if any(a[i + 1] <= a[i] for i in range(N - 1)):
@@ -134,8 +175,8 @@ def main():
     ap = argparse.ArgumentParser()
     ap.add_argument("--check", action="store_true")
     args = ap.parse_args()
-    h, c, a, taus = text()
-    bad = check(a, taus)
+    h, c, a, taus, semi = text()
+    bad = check(a, taus, semi)
     if bad:
         sys.exit("gen_advfx_tables: " + "; ".join(bad))
     if args.check:
@@ -143,7 +184,7 @@ def main():
             have = open(path, newline="").read() if os.path.exists(path) else None
             if have != want:
                 sys.exit(f"gen_advfx_tables: {path} differs (rerun without --check)")
-        print("gen_advfx_tables: both files match; K1-K2 pass (comb fit %.3f / %.3f cents)" % (taus[0][3], taus[1][3]))
+        print("gen_advfx_tables: both files match; K1-K3 pass (comb fit %.3f / %.3f cents)" % (taus[0][3], taus[1][3]))
         return
     for path, want in ((OUT_H, h), (OUT_C, c)):
         with open(path, "w", newline="\n") as fh:
```

```diff
diff --git a/Core/DSP/Instruments/Chorus/AdvFxTables.h b/Core/DSP/Instruments/Chorus/AdvFxTables.h
index 4fd92fba..9cc4c5bb 100644
--- a/Core/DSP/Instruments/Chorus/AdvFxTables.h
+++ b/Core/DSP/Instruments/Chorus/AdvFxTables.h
@@ -1,4 +1,4 @@
-/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3). Do not edit. */
+/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3; S109 P4). Do not edit. */
 #ifndef ADV_FX_TABLES_H_
 #define ADV_FX_TABLES_H_
 
@@ -13,5 +13,8 @@
 extern const float   advPhsA[ADVFX_TABLE_N];
 /* the comb's pole delay: [0] full rate, [1] half rate; { t0, c2, c4 } */
 extern const float   advCmbTau[2][3];
+/* the doubler's interval, semitones per int byte (S109 P4): exact
+ * semitones at round(|s| 63 / 24) from 63, linear between */
+extern const float   advOctSemi[ADVFX_TABLE_N];
 
 #endif /* ADV_FX_TABLES_H_ */
```

```diff
diff --git a/Core/DSP/Instruments/Chorus/AdvFxTables.c b/Core/DSP/Instruments/Chorus/AdvFxTables.c
index 9a594444..ceed1723 100644
--- a/Core/DSP/Instruments/Chorus/AdvFxTables.c
+++ b/Core/DSP/Instruments/Chorus/AdvFxTables.c
@@ -1,4 +1,4 @@
-/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3). Do not edit. */
+/* Generated by tools/chorus/gen_advfx_tables.py (S109 P2; S109 P3; S109 P4). Do not edit. */
 #include "AdvFxTables.h"
 
 const float advPhsA[ADVFX_TABLE_N] = {
@@ -40,3 +40,38 @@ const float advCmbTau[2][3] = {
     { 7.403755004e-01f, 5.218810748e-01f, -3.039560969e-01f },
     { 2.209636846e-01f, 6.347714604e-02f, -9.532851405e-03f },
 };
+
+const float advOctSemi[ADVFX_TABLE_N] = {
+    -2.400000000e+01f, -2.366666667e+01f, -2.333333333e+01f, -2.300000000e+01f,
+    -2.250000000e+01f, -2.200000000e+01f, -2.166666667e+01f, -2.133333333e+01f,
+    -2.100000000e+01f, -2.050000000e+01f, -2.000000000e+01f, -1.966666667e+01f,
+    -1.933333333e+01f, -1.900000000e+01f, -1.866666667e+01f, -1.833333333e+01f,
+    -1.800000000e+01f, -1.750000000e+01f, -1.700000000e+01f, -1.666666667e+01f,
+    -1.633333333e+01f, -1.600000000e+01f, -1.566666667e+01f, -1.533333333e+01f,
+    -1.500000000e+01f, -1.450000000e+01f, -1.400000000e+01f, -1.366666667e+01f,
+    -1.333333333e+01f, -1.300000000e+01f, -1.250000000e+01f, -1.200000000e+01f,
+    -1.166666667e+01f, -1.133333333e+01f, -1.100000000e+01f, -1.066666667e+01f,
+    -1.033333333e+01f, -1.000000000e+01f, -9.500000000e+00f, -9.000000000e+00f,
+    -8.666666667e+00f, -8.333333333e+00f, -8.000000000e+00f, -7.666666667e+00f,
+    -7.333333333e+00f, -7.000000000e+00f, -6.500000000e+00f, -6.000000000e+00f,
+    -5.666666667e+00f, -5.333333333e+00f, -5.000000000e+00f, -4.500000000e+00f,
+    -4.000000000e+00f, -3.666666667e+00f, -3.333333333e+00f, -3.000000000e+00f,
+    -2.666666667e+00f, -2.333333333e+00f, -2.000000000e+00f, -1.500000000e+00f,
+    -1.000000000e+00f, -6.666666667e-01f, -3.333333333e-01f, 0.000000000e+00f,
+    3.333333333e-01f, 6.666666667e-01f, 1.000000000e+00f, 1.500000000e+00f,
+    2.000000000e+00f, 2.333333333e+00f, 2.666666667e+00f, 3.000000000e+00f,
+    3.333333333e+00f, 3.666666667e+00f, 4.000000000e+00f, 4.500000000e+00f,
+    5.000000000e+00f, 5.333333333e+00f, 5.666666667e+00f, 6.000000000e+00f,
+    6.500000000e+00f, 7.000000000e+00f, 7.333333333e+00f, 7.666666667e+00f,
+    8.000000000e+00f, 8.333333333e+00f, 8.666666667e+00f, 9.000000000e+00f,
+    9.500000000e+00f, 1.000000000e+01f, 1.033333333e+01f, 1.066666667e+01f,
+    1.100000000e+01f, 1.133333333e+01f, 1.166666667e+01f, 1.200000000e+01f,
+    1.250000000e+01f, 1.300000000e+01f, 1.333333333e+01f, 1.366666667e+01f,
+    1.400000000e+01f, 1.450000000e+01f, 1.500000000e+01f, 1.533333333e+01f,
+    1.566666667e+01f, 1.600000000e+01f, 1.633333333e+01f, 1.666666667e+01f,
+    1.700000000e+01f, 1.750000000e+01f, 1.800000000e+01f, 1.833333333e+01f,
+    1.866666667e+01f, 1.900000000e+01f, 1.933333333e+01f, 1.966666667e+01f,
+    2.000000000e+01f, 2.050000000e+01f, 2.100000000e+01f, 2.133333333e+01f,
+    2.166666667e+01f, 2.200000000e+01f, 2.250000000e+01f, 2.300000000e+01f,
+    2.333333333e+01f, 2.366666667e+01f, 2.400000000e+01f, 2.400000000e+01f,
+};
```

### C3 — `AlkalineParameters.c:327–330`, `ColloidParameters.c:423–426`, comments

**What:** the fx rows' comments give P4's meanings: `phs`'s plain `rte`, `oct`'s `int` / `fuz`,
and a fold's `vol` 0.

```diff
diff --git a/Core/DSP/Instruments/Alkaline/AlkalineParameters.c b/Core/DSP/Instruments/Alkaline/AlkalineParameters.c
index cedfe20e..dcc3170b 100644
--- a/Core/DSP/Instruments/Alkaline/AlkalineParameters.c
+++ b/Core/DSP/Instruments/Alkaline/AlkalineParameters.c
@@ -324,6 +324,10 @@ const ParamDescriptor alkaline_param_descriptors[] = {
      * S109 P2 / P3: fx also selects phs cmb oct and the Drum's eight folds
      *   (AdvFx.c), each with its own dpt / rte / mix meaning, labels and
      *   value texts (advFxTypes[]).
+     * S109 P4: phs's rte is a plain 0 .. 127 (0 reset, 1 hold, an LFO,
+     *   then tuned audio rate to the note x 4); oct's rows are int (one
+     *   bipolar interval row, +-2 octaves) and fuz (a subtle saturation of
+     *   the shifted voice); a fold's vol 0 is no effect at all.
      */
     ROW_SELECT_FIXED_SPECIAL("fx_type", CAT_EFFECT, LONG_TYPE, SHORT_FX, ONOFF_TAG_FX_TYPE, fxType, TYPE_UINT8, IM_SPECIAL_FX_TYPE),
     /* S103 P3 A1/A2: fx_rate and fx_mix use the shared SHORT_RTE ("rte")
```

```diff
diff --git a/Core/DSP/Instruments/Colloid/ColloidParameters.c b/Core/DSP/Instruments/Colloid/ColloidParameters.c
index b330bbb5..d89414e2 100644
--- a/Core/DSP/Instruments/Colloid/ColloidParameters.c
+++ b/Core/DSP/Instruments/Colloid/ColloidParameters.c
@@ -420,6 +420,10 @@ const ParamDescriptor colloid_param_descriptors[] = {
      *   each gives dpt, rte and mix its own meaning, labels and value texts
      *   (advFxTypes[], menu.c menu_fxRow()); the Juno names above show under
      *   chr only. The bytes are shared: a type change keeps them.
+     * S109 P4: phs's rte is a plain 0 .. 127 (0 reset, 1 hold, an LFO,
+     *   then tuned audio rate to the note x 4); oct's rows are int (one
+     *   bipolar interval row, +-2 octaves) and fuz (a subtle saturation of
+     *   the shifted voice); a fold's vol 0 is no effect at all.
      */
     ROW_SELECT_FIXED_SPECIAL("fx_type", CAT_EFFECT, LONG_TYPE, SHORT_FX, ONOFF_TAG_FX_TYPE, fxType, TYPE_UINT8, IM_SPECIAL_FX_TYPE),
     /* S103 P3 A1/A2: fx_rate and fx_mix use the shared SHORT_RTE ("rte")
```

### C4 — `tools/dsp_test/advfx_cpu.py`, modify

**What:** `oct`'s `clx-m` form is the Colloid's own loop (`adv_octLoopStereo`), as `clx`'s.

```diff
diff --git a/tools/dsp_test/advfx_cpu.py b/tools/dsp_test/advfx_cpu.py
index d88a72db..3a7dd013 100644
--- a/tools/dsp_test/advfx_cpu.py
+++ b/tools/dsp_test/advfx_cpu.py
@@ -1,5 +1,5 @@
 #!/usr/bin/env python3
-"""The Advanced effect types' cost against the chorus, per engine (S109 P2; S109 P3).
+"""The Advanced effect types' cost against the chorus, per engine (S109 P2; S109 P3; S109 P4).
 
 What:       from the linked firmware ELF, each type's per-sample cost on each
             engine:
@@ -74,7 +74,7 @@ CMB = ('cmb', 'adv_cmbControl', {
 OCT = ('oct', 'adv_octControl', {
     'alx': ('adv_octRenderMono', 'adv_octRenderMono', 1, 2),
     'clx': ('adv_octRenderStereo', 'adv_octLoopStereo', 1, 2),
-    'clx-m': ('adv_octRenderStereo', 'adv_octRenderMono', 1, 2)})
+    'clx-m': ('adv_octRenderStereo', 'adv_octLoopStereo', 1, 2)})   # S109 P4: the Colloid's own loop in both routes
 
 
 def fold(name, kernel, stereo):
```

### C5 — `tools/dsp_test/modules/advfx.c`, modify (29 hunks)

**What (plan §7):**

| Law | Change |
|---|---|
| ADV-PHS | the new rate law at 12 points, and rising at every value for 11 notes |
| ADV-FOLD | the fade's share below 16; `vol` 0 the input; a `vol` 0 sweep over every kind, form, `frq` and `mix`; the Drum's-law references from 16 |
| ADV-OCT | the head rate at all 128 values; the stops from `oct_value()` |
| ADV-SLEW | the targets from `oct_value()`, at fuzz 0 |
| ADV-ROUTE | `phs` only bit-equal to the Alkaline's form |
| ADV-TEXT | the new texts and names |
| ADV-FUZZ | new: §1.4 |
| ADV-SEMI | new: the table, recomputed independently |

```diff
diff --git a/tools/dsp_test/modules/advfx.c b/tools/dsp_test/modules/advfx.c
index 0fd3ed78..8fab7d75 100644
--- a/tools/dsp_test/modules/advfx.c
+++ b/tools/dsp_test/modules/advfx.c
@@ -1,5 +1,5 @@
 /*
- * advfx.c - host laws for the Advanced effect types (S109 P2; S109 P3).
+ * advfx.c - host laws for the Advanced effect types (S109 P2; S109 P3; S109 P4).
  *
  * What:       builds the real AdvFx.c (extract.py --body, with AdvFx.h,
  *             AdvFxTables.*, the chorus for the table's chr row,
@@ -19,7 +19,10 @@
  *                         at the block's start), never past the target, and
  *                         lands on it exactly within two blocks (every start,
  *                         every target, both pass rates).
- *               ADV-FOLD  each fold type's control and kernel: the depth word
+ *               ADV-FOLD  S109 P4: vol 0 is the input exactly, every kind,
+ *                         form, frq, mix and note; below vol 16 the wet share
+ *                         is the mix's x vol / 16 (ADV_FOLD_FADE). From vol
+ *                         16 each fold type's control and kernel: the depth word
  *                         is min((1 + span (vol / 127)^2) gain, 128) (span 7,
  *                         TrI 15; gain 5 Alkaline, 1 Colloid); TrD / SnD's
  *                         envelope restarts at a note and falls by
@@ -38,7 +41,10 @@
  *                         route they do not (their own kernels run).
  *               ADV-PHS   rte: 0 holds the phase at 0, 1 holds it where it is,
  *                         2 .. 63 the LFO 0.05 x 400^((rte - 2) / 61) Hz, 64 ..
- *                         127 the note x 2^((rte - 96) / 12) (0.2 %); dpt: 63
+ *                         127 (S109 P4) the higher of the note x 2^((rte -
+ *                         103) / 12) and 20 Hz x 2^((rte - 63) / 24) (0.2 %);
+ *                         the rate rises at every value for notes 27.5 Hz ..
+ *                         3.52 kHz, and is the note x 4 at 127; dpt: 63
  *                         no sweep, the ends 64 -+ 63 depth into advPhsA[],
  *                         the side below / above 63 (kept at 63), the tap
  *                         blend landing in one block; the response at mix 127
@@ -57,8 +63,8 @@
  *                         passed and the level left then is below -60 dB.
  *               ADV-TUNE  the comb's resonance at full feedback is within 3
  *                         cents of f from 41.2 Hz to 3.52 kHz, both forms.
- *               ADV-OCT   the head's rate is 2^((int + dtn / 100) / 12) (1e-3)
- *                         for int -24 .. +64 and dtn -63 .. +64; at mix 127 a
+ *               ADV-OCT   the head's rate is 2^(advOctSemi[int] / 12) (1e-3)
+ *                         at every int value (S109 P4); at mix 127 a
  *                         220 Hz sine's output has its energy in the half-band
  *                         about 220 r Hz at least 15 dB over the half-band
  *                         about 220 Hz, with no splice click; every form.
@@ -66,15 +72,28 @@
  *                         lgT) 0.967561 a block; the Colloid at its slw law
  *                         (1e-6 octave), slw 0 at once; the first block lands.
  *               ADV-ROUTE in the Colloid's mono route (form 1, L = R in) both
- *                         outputs are equal for every type, and phs / oct
- *                         equal the Alkaline's form bit for bit.
+ *                         outputs are equal for every type, and phs equals
+ *                         the Alkaline's form bit for bit (S109 P4: oct runs
+ *                         the Colloid's own loop in both routes).
+ *               ADV-FUZZ  (S109 P4) fuz 0 writes the ring with the input
+ *                         exactly (the clean shift), every form; mix 0 with
+ *                         any fuz is the input exactly; the shifted voice's
+ *                         THD and level at full fuzz, at the engines' typical
+ *                         peaks (Alkaline 4,700, Colloid 23,000; int 0), within
+ *                         0.5 % and 0.2 dB of the plan's 4.88 % / -1.19 dB and
+ *                         4.64 % / -1.14 dB; the fuzz ramp starts at the last
+ *                         block's end and lands within two blocks.
+ *               ADV-SEMI  (S109 P4) the interval table: semitone s at the
+ *                         value +-round(|s| 63 / 24) from 63 exactly, every s
+ *                         -24 .. +24; rising (strictly but 126 -> 127); the
+ *                         ends -24 / +24, the centre 0.
  *               ADV-INIT  init clears the ring and seeds a dry first block (no
  *                         control yet), every form; tailDone() is 0.
  *               ADV-TEXT  the value texts and the rows' names.
  * Why:        the types' laws as the plans state them
  *             (S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md), each on the
  *             real source text.
- * Breaks:     tools/dsp_test/Makefile advfx: nine sed breaks, each must fail
+ * Breaks:     tools/dsp_test/Makefile advfx: fourteen sed breaks, each must fail
  *             its own law.
  * Accessors:  make -C tools/dsp_test advfx.
  * Affiliates: modules/chorus.c (the chorus's laws; this file's form).
@@ -106,10 +125,12 @@
 
 #define BLK OUTPUT_DMA_SIZE
 
-enum { G_MIX0, G_MIXR, G_FOLD, G_PHS, G_CMB, G_TUNE, G_OCT, G_SLEW, G_ROUTE, G_INIT, G_TEXT, G_N };
+enum { G_MIX0, G_MIXR, G_FOLD, G_PHS, G_CMB, G_TUNE, G_OCT, G_SLEW, G_ROUTE, G_FUZZ, G_SEMI,
+       G_INIT, G_TEXT, G_N };
 static const char *g_name[G_N] = { "ADV-MIX0 ", "ADV-MIXR ", "ADV-FOLD ", "ADV-PHS  ",
                                    "ADV-CMB  ", "ADV-TUNE ", "ADV-OCT  ", "ADV-SLEW ",
-                                   "ADV-ROUTE", "ADV-INIT ", "ADV-TEXT " };
+                                   "ADV-ROUTE", "ADV-FUZZ ", "ADV-SEMI ", "ADV-INIT ",
+                                   "ADV-TEXT " };
 static unsigned g_fail[G_N];
 
 static void fail(int g, const char *what, double a, double b)
@@ -393,6 +414,19 @@ static void test_fold(void)
 							fail(G_FOLD, "the depth x input gain", s->dEnd, D);
 						if (b < 2u)
 							continue;     /* the depth and the mix settle */
+						if (dpt < ADV_FOLD_FADE) {
+							/* S109 P4: the fade: the share x vol / 16; vol 0 the input */
+							const int32_t want = (int32_t)((32767u * dpt) >> ADV_FOLD_FADE_SH);
+
+							if (s->h.mEnd != want)
+								fail(G_FOLD, "the vol fade's share", s->h.mEnd, want);
+							for (uint32_t i = 0u; dpt == 0u && i < BLK; i++)
+								if (l[i] != l0[i] || r[i] != ((f == F_ALK) ? l0[i] : r0[i])) {
+									fail(G_FOLD, "vol 0 is not the input", kind, f);
+									break;
+								}
+							continue;
+						}
 						for (uint32_t i = 0u; i < BLK; i++) {
 							const double Di = (double)(s->d0 + s->dStep * (int32_t)i) / 8388608.0;
 							const int32_t xr = (f == F_ALK) ? l0[i] : r0[i];
@@ -417,6 +451,31 @@ static void test_fold(void)
 				}
 		}
 	}
+	/* S109 P4: vol 0 is the input exactly whatever the other rows say: every
+	 * kind, form, frq (every 7th), mix 1 / 64 / 127, 8 blocks with a note */
+	for (uint8_t kind = 0u; kind < VOICE_FOLD_COUNT; kind++)
+		for (int f = 0; f < F_N; f++)
+			for (uint32_t v = 0u; v < 128u; v += 7u)
+				for (uint32_t mx = 1u; mx < 128u; mx += 63u) {
+					const adv_fx_type_t *t = advFx_type((uint8_t)(ADV_FX_FOLD_TRI + kind));
+
+					init_form(t, f, 0u);
+					for (uint32_t b = 0u; b < 8u; b++) {
+						int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
+						adv_fx_ctl_t c = ctl(0u, (uint8_t)v, (uint8_t)mx, 0.0f);
+
+						c.trig = (uint8_t)(b == 0u);
+						fill_in(f, l, r, 32767);
+						memcpy(l0, l, sizeof(l0));
+						memcpy(r0, r, sizeof(r0));
+						run_block(t, f, c, l, r);
+						for (uint32_t i = 0u; i < BLK; i++)
+							if (l[i] != l0[i] || r[i] != ((f == F_ALK) ? l0[i] : r0[i])) {
+								fail(G_FOLD, "vol 0 (the sweep) is not the input", kind, v);
+								break;
+							}
+					}
+				}
 	/* the bias ramps: Tri, dpt 127, a constant in (2,500 on the Alkaline's
 	 * x5 gain, 3,000 on the Colloid's x1: each folds to a different value at
 	 * the two ends), frq 0 then 127 */
@@ -527,10 +586,14 @@ static void test_phs(void)
 
 	/* the rate law */
 	{
+		/* S109 P4: 64 .. 127 the higher of the note x 2^((rte - 103) / 12)
+		 * and the floor 20 x 2^((rte - 63) / 24) */
 		const struct { uint8_t r; float hz; double want; } cases[] = {
 			{ 2u, 220.0f, 0.05 }, { 63u, 220.0f, 20.0 }, { 33u, 220.0f, 0.05 * pow(400.0, 31.0 / 61.0) },
-			{ 96u, 220.0f, 220.0 }, { 108u, 220.0f, 440.0 }, { 127u, 220.0f, 220.0 * pow(2.0, 31.0 / 12.0) },
-			{ 64u, 220.0f, 220.0 * pow(2.0, -32.0 / 12.0) },
+			{ 103u, 220.0f, 220.0 }, { 115u, 220.0f, 440.0 }, { 127u, 220.0f, 880.0 },
+			{ 127u, 440.0f, 1760.0 }, { 127u, 55.0f, 220.0 },
+			{ 64u, 55.0f, 20.0 * pow(2.0, 1.0 / 24.0) }, { 100u, 55.0f, 20.0 * pow(2.0, 37.0 / 24.0) },
+			{ 127u, 27.5f, 20.0 * pow(2.0, 64.0 / 24.0) },
 			{ 127u, 8000.0f, 0.25 * (double)REAL_FS },
 		};
 
@@ -546,9 +609,31 @@ static void test_phs(void)
 			if (fabs(got / want - 1.0) > 2e-3)
 				fail(G_PHS, "the rate law (Hz)", got, want);
 		}
+		/* the rate rises at every value, for every note (S109 P4) */
+		{
+			static const float notes[] = { 27.5f, 41.2f, 55.0f, 82.4f, 110.0f, 220.0f, 440.0f,
+			                                880.0f, 1760.0f, 2637.0f, 3520.0f };
+
+			for (uint32_t k = 0u; k < sizeof(notes) / sizeof(notes[0]); k++) {
+				double last = 0.0;
+
+				for (uint32_t r = 2u; r < 128u; r++) {
+					adv_fx_ctl_t c = ctl(100u, (uint8_t)r, 127u, notes[k]);
+					double hz;
+
+					t->init(unit, 1u, 0u);
+					c.form = 1u;
+					t->control(unit, &c);
+					hz = (double)s->inc * fsp / 4294967296.0;
+					if (hz < last * (1.0 - 1e-6))
+						fail(G_PHS, "the rate falls (Hz, note)", hz, notes[k]);
+					last = hz;
+				}
+			}
+		}
 		/* the Colloid's tuned rate: the note formula, A4 at the fine centre */
 		{
-			adv_fx_ctl_t c = ctl(100u, 96u, 127u, 0.0f);
+			adv_fx_ctl_t c = ctl(100u, 103u, 127u, 0.0f);
 			const double want = 440.0 * (double)midiPitch_detune(63u);
 			double got;
 
@@ -877,6 +962,14 @@ static double band_energy(const double *x, uint32_t n, double fa, double fb)
 	return e;
 }
 
+/* the int value (byte - 63) of semitone st (S109 P4): +-round(|st| 63 / 24) */
+static int oct_value(int st)
+{
+	const int a = (int)floor((double)((st < 0) ? -st : st) * 63.0 / 24.0 + 0.5);
+
+	return (st < 0) ? -a : a;
+}
+
 /* head 1's read position moves r ring samples per ring sample, away from a
  * splice */
 static double head_rate(int32_t dph)
@@ -896,18 +989,18 @@ static void test_oct(void)
 	static double out[BLK * 256u];
 	const double f0 = 220.0;
 
-	/* the head's rate after the first block (which lands) */
-	for (int st = -24; st <= 64; st += (st < 24) ? 1 : 8)
-		for (int dc = -63; dc <= 64; dc += 127) {
-			const double r = pow(2.0, ((double)st + 0.01 * (double)dc) / 12.0);
-			adv_fx_ctl_t c = ctl((uint8_t)(63 + st), (uint8_t)(63 + dc), 127u, 0.0f);
+	/* the head's rate after the first block (which lands), every int value
+	 * (S109 P4: the table; ADV-SEMI checks the table itself) */
+	for (uint32_t d = 0u; d < 128u; d++) {
+		const double r = pow(2.0, (double)advOctSemi[d] / 12.0);
+		adv_fx_ctl_t c = ctl((uint8_t)d, 0u, 127u, 0.0f);
 
-			t->init(unit, 1u, 0u);
-			c.form = 1u;
-			t->control(unit, &c);
-			if (fabs(head_rate(s->dph) - r) > 1e-3 * fmax(r, 1.0))
-				fail(G_OCT, "head rate", head_rate(s->dph), r);
-		}
+		t->init(unit, 1u, 0u);
+		c.form = 1u;
+		t->control(unit, &c);
+		if (fabs(head_rate(s->dph) - r) > 1e-3 * fmax(r, 1.0))
+			fail(G_OCT, "head rate", head_rate(s->dph), r);
+	}
 	/* the shifted band and no splice click, every form */
 	{
 		static const int stops[] = { -24, -12, -5, 7, 12, 19, 24 };
@@ -915,7 +1008,7 @@ static void test_oct(void)
 		for (int f = 0; f < F_N; f++)
 			for (uint32_t k = 0u; k < sizeof(stops) / sizeof(stops[0]); k++) {
 				const double r = pow(2.0, (double)stops[k] / 12.0);
-				const adv_fx_ctl_t c = ctl((uint8_t)(63 + stops[k]), 63u, 127u, 0.0f);
+				const adv_fx_ctl_t c = ctl((uint8_t)(63 + oct_value(stops[k])), 0u, 127u, 0.0f);
 				uint32_t n = 0u;
 				double ph = 0.0;
 
@@ -972,7 +1065,7 @@ static void test_slew(void)
 
 		t->init(unit, 1u, 0u);
 		{
-			adv_fx_ctl_t c = ctl(63u, 63u, 127u, 0.0f);
+			adv_fx_ctl_t c = ctl(63u, 0u, 127u, 0.0f);
 
 			c.form = 1u;
 			t->control(unit, &c);
@@ -980,8 +1073,8 @@ static void test_slew(void)
 		if (s->lg != 0.0f)
 			fail(G_SLEW, "alx: the first block lands", s->lg, 0.0);
 		for (uint32_t b = 0u; b < 300u; b++) {
-			adv_fx_ctl_t c = ctl(75u, 13u, 127u, 0.0f);   /* +12 st, -50 cents */
-			const double lgT = (12.0 - 0.5) / 12.0;
+			adv_fx_ctl_t c = ctl((uint8_t)(63 + oct_value(12)), 0u, 127u, 0.0f);   /* +12 st */
+			const double lgT = 1.0;
 
 			c.form = 1u;
 			c.slew = 0u;     /* the Alkaline ignores it */
@@ -1002,13 +1095,13 @@ static void test_slew(void)
 
 			t->init(unit, 0u, 0u);
 			{
-				adv_fx_ctl_t c = ctl(63u, 63u, 127u, 0.0f);
+				adv_fx_ctl_t c = ctl(63u, 0u, 127u, 0.0f);
 
 				c.slew = slws[k];
 				t->control(unit, &c);
 			}
 			for (uint32_t b = 0u; b < 400u; b++) {
-				adv_fx_ctl_t c = ctl((b < 200u) ? 39u : 70u, 63u, 127u, 0.0f);   /* -24, then +7 */
+				adv_fx_ctl_t c = ctl((uint8_t)(63 + oct_value((b < 200u) ? -24 : 7)), 0u, 127u, 0.0f);
 				const double lgT = ((b < 200u) ? -24.0 : 7.0) / 12.0;
 				const double dl = lgT - lg;
 
@@ -1027,7 +1120,7 @@ static void test_route(void)
 {
 	for (uint8_t fx = ADV_FX_PHASER; fx < ADV_FX_COUNT; fx++) {
 		const adv_fx_type_t *t = advFx_type(fx);
-		const int same = (fx == ADV_FX_PHASER || fx == ADV_FX_OCTAVE);
+		const int same = (fx == ADV_FX_PHASER);   /* S109 P4: oct runs the Colloid's own loop */
 		static int16_t ya[BLK * 64u], yb[BLK * 64u];
 
 		for (int k = 0; k < 2; k++) {
@@ -1056,6 +1149,147 @@ static void test_route(void)
 	}
 }
 
+/* -------------------------------------------------------------- ADV-FUZZ */
+static double fz_y[BLK * 400u];
+
+/* the shifted voice's THD (h2 .. h9) and fundamental, int 0 (a delay), mix
+ * 127, a 441.08 Hz sine (100 samples a cycle) of peak a */
+static void fuzz_thd(int f, double a, uint8_t fz, double *thd, double *h1)
+{
+	const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
+	const double f0 = (double)REAL_FS / 100.0;
+	uint32_t n = 0u;
+	double ph = 0.0, hh = 0.0;
+
+	init_form(t, f, 0u);
+	for (uint32_t b = 0u; b < 400u; b++) {
+		int16_t l[BLK], r[BLK];
+
+		for (uint32_t i = 0u; i < BLK; i++) {
+			l[i] = (int16_t)lrint(a * sin(ph));
+			r[i] = l[i];
+			ph += 2.0 * M_PI / 100.0;
+		}
+		run_block(t, f, ctl(63u, fz, 127u, 0.0f), l, r);
+		if (b >= 100u)
+			for (uint32_t i = 0u; i < BLK; i++)
+				fz_y[n++] = (double)l[i];
+	}
+	n = (n / 100u) * 100u;
+	*h1 = tone_amp(fz_y, n, f0);
+	for (int h = 2; h <= 9; h++) {
+		const double ah = tone_amp(fz_y, n, f0 * h);
+
+		hh += ah * ah;
+	}
+	*thd = 100.0 * sqrt(hh) / *h1;
+}
+
+static void test_fuzz(void)
+{
+	const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
+	const AdvOct *s = ADV_STATE(AdvOct, unit);
+
+	for (int f = 0; f < F_N; f++) {
+		/* fuz 0: the ring holds the input exactly (the clean shift) */
+		init_form(t, f, 0u);
+		for (uint32_t b = 0u; b < 16u; b++) {
+			int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
+			const uint32_t w0 = s->w;
+
+			fill_in(f, l, r, 32767);
+			memcpy(l0, l, sizeof(l0));
+			memcpy(r0, r, sizeof(r0));
+			run_block(t, f, ctl((uint8_t)(rnd() & 127u), 0u, (uint8_t)(rnd() & 127u), 0.0f), l, r);
+			for (uint32_t i = 0u; i < BLK / 2u; i++) {
+				const int32_t want = (f == F_ALK) ? ((l0[2u * i] + l0[2u * i + 1u]) >> 1)
+				    : ((l0[2u * i] + l0[2u * i + 1u] + r0[2u * i] + r0[2u * i + 1u]) >> 2);
+
+				if (unit[(w0 + i) & (ADV_OCT_RING - 1u)] != want) {
+					fail(G_FUZZ, "fuz 0: the ring is not the input", f, i);
+					break;
+				}
+			}
+		}
+		/* mix 0 with any fuz: the input exactly */
+		init_form(t, f, 0u);
+		for (uint32_t b = 0u; b < 64u; b++) {
+			int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
+
+			fill_in(f, l, r, 30000);
+			memcpy(l0, l, sizeof(l0));
+			memcpy(r0, r, sizeof(r0));
+			run_block(t, f, ctl((uint8_t)(rnd() & 127u), (uint8_t)(64u + (rnd() & 63u)), 0u, 0.0f), l, r);
+			for (uint32_t i = 0u; i < BLK; i++)
+				if (l[i] != l0[i] || r[i] != ((f == F_ALK) ? l0[i] : r0[i])) {
+					fail(G_FUZZ, "mix 0 with fuzz is not the input", f, i);
+					break;
+				}
+		}
+	}
+	/* the strength at the typical peaks (S109_P4_TWEAKS.md §3.2) */
+	{
+		static const struct { int f; double a, thd, db; } c[] = {
+			{ F_ALK, 4700.0, 4.88, -1.19 }, { F_COL, 23000.0, 4.64, -1.14 } };
+
+		for (uint32_t k = 0u; k < 2u; k++) {
+			double thd0, a0, thd, a1;
+
+			fuzz_thd(c[k].f, c[k].a, 0u, &thd0, &a0);
+			fuzz_thd(c[k].f, c[k].a, 127u, &thd, &a1);
+			printf("  fuzz %s peak %.0f: THD %.2f %% (fuz 0: %.2f %%), level %+.2f dB\n", f_name[c[k].f],
+			       c[k].a, thd, thd0, 20.0 * log10(a1 / a0));
+			if (thd0 > 0.05)
+				fail(G_FUZZ, "fuz 0 is not clean (THD %)", thd0, 0.05);
+			if (fabs(thd - c[k].thd) > 0.5)
+				fail(G_FUZZ, "the THD at full fuzz (%)", thd, c[k].thd);
+			if (fabs(20.0 * log10(a1 / a0) - c[k].db) > 0.2)
+				fail(G_FUZZ, "the level at full fuzz (dB)", 20.0 * log10(a1 / a0), c[k].db);
+		}
+	}
+	/* the ramp: starts at the last end, lands within two blocks, both engines */
+	for (uint32_t mono = 0u; mono < 2u; mono++)
+		for (uint32_t v = 0u; v < 128u; v += 9u) {
+			const int32_t fq = (int32_t)(bbdMixGain[v] >> 16);
+			const int32_t kT = mono ? fq : -((fq * 2) / 3);
+			int32_t k0;
+
+			t->init(unit, (uint8_t)mono, 0u);
+			for (int b = 0; b < 3; b++) {
+				adv_fx_ctl_t c = ctl(63u, 127u, 127u, 0.0f);
+
+				c.form = (uint8_t)mono;
+				t->control(unit, &c);
+			}
+			k0 = s->kEnd;
+			for (int b = 0; b < 2; b++) {
+				adv_fx_ctl_t c = ctl(63u, (uint8_t)v, 127u, 0.0f);
+
+				c.form = (uint8_t)mono;
+				t->control(unit, &c);
+				if (s->k0 != ((abs(kT - k0) < 16) ? kT : k0))
+					fail(G_FUZZ, "the fuzz ramp does not start at the last end", s->k0, k0);
+				k0 = s->kEnd;
+			}
+			if (s->kEnd != kT)
+				fail(G_FUZZ, "the fuzz ramp not landed in two blocks", s->kEnd, kT);
+		}
+}
+
+/* -------------------------------------------------------------- ADV-SEMI */
+static void test_semi(void)
+{
+	for (int st = -24; st <= 24; st++)
+		if (advOctSemi[63 + oct_value(st)] != (float)st)
+			fail(G_SEMI, "a semitone off its value", advOctSemi[63 + oct_value(st)], st);
+	for (uint32_t d = 0u; d < 127u; d++)
+		if (!(advOctSemi[d + 1u] > advOctSemi[d]) && d != 126u)
+			fail(G_SEMI, "the table does not rise", d, advOctSemi[d]);
+	if (advOctSemi[0] != -24.0f || advOctSemi[126] != 24.0f || advOctSemi[127] != 24.0f ||
+	    advOctSemi[63] != 0.0f)
+		fail(G_SEMI, "the ends or the centre", advOctSemi[0], advOctSemi[127]);
+}
+
 /* -------------------------------------------------------------- ADV-INIT */
 static void test_init(void)
 {
@@ -1121,14 +1355,11 @@ static void test_text(void)
 	expect_text(ADV_FX_PHASER, ADVFX_ROW_DPT, 63u, "  0");
 	expect_text(ADV_FX_PHASER, ADVFX_ROW_DPT, 0u, "-63");
 	expect_text(ADV_FX_PHASER, ADVFX_ROW_DPT, 127u, "+64");
-	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 0u, "rst");
-	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 1u, "hld");
-	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 2u, "  2");
+	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 0u, "  0");     /* S109 P4: plain */
+	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 1u, "  1");
 	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 63u, " 63");
-	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 64u, "-32");
-	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 96u, "  0");
-	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 101u, " +5");
-	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 127u, "+31");
+	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 64u, " 64");
+	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 127u, "127");
 	expect_text(ADV_FX_PHASER, ADVFX_ROW_MIX, 100u, "100");
 	expect_text(ADV_FX_COMB, ADVFX_ROW_DPT, 63u, "  0");
 	expect_text(ADV_FX_COMB, ADVFX_ROW_DPT, 0u, "-63");
@@ -1140,14 +1371,14 @@ static void test_text(void)
 	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 51u, "-12");
 	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 70u, " +7");
 	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_DPT, 127u, "+64");
-	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 0u, "-63");
-	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 58u, " -5");
+	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 0u, "  0");     /* S109 P4: fuz, plain */
+	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 58u, " 58");
 	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_MIX, 127u, "127");
 	expect_name(ADV_FX_PHASER, ADVFX_ROW_MIX, "mix", "Mix");
 	expect_name(ADV_FX_COMB, ADVFX_ROW_RTE, "tun", "Tuning");
 	expect_name(ADV_FX_COMB, ADVFX_ROW_MIX, "mix", "Mix");
 	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_DPT, "int", "Interval");
-	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_RTE, "dtn", "Detune");
+	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_RTE, "fuz", "Fuzz");
 	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_MIX, "mix", "Mix");
 	for (uint8_t k = 0u; k < VOICE_FOLD_COUNT; k++) {
 		const uint8_t fx = (uint8_t)(ADV_FX_FOLD_TRI + k);
@@ -1172,6 +1403,8 @@ int main(void)
 	test_oct();
 	test_slew();
 	test_route();
+	test_fuzz();
+	test_semi();
 	test_init();
 	test_text();
 	for (int g = 0; g < G_N; g++)
```

### C6 — `tools/dsp_test/Makefile`, modify

**What:** five new breaks. Each must fail its own law; each sed is checked to have applied.

| Break | What it does | Fails |
|---|---|---|
| `floor` | the rate's floor removed | ADV-PHS |
| `fade` | the folds' fade removed | ADV-FOLD |
| `cube` | the Colloid fuzz's sign flipped | ADV-FUZZ |
| `halves` | the packed ramp's halves swapped, both loops | ADV-FUZZ |
| `semi` | the +2 anchor moved to 2.1, in the generated table | ADV-SEMI |

That makes fourteen breaks in all.

```diff
diff --git a/tools/dsp_test/Makefile b/tools/dsp_test/Makefile
index 148d87ab..00d46c80 100644
--- a/tools/dsp_test/Makefile
+++ b/tools/dsp_test/Makefile
@@ -144,7 +144,8 @@ fader: | $(GEN)
 
 # S109 P2: the Advanced effect types (modules/advfx.c, laws ADV-MIX0 ..
 # ADV-TEXT). S109 P3: phs cmb oct and the Drum's eight fold types, on three
-# forms (alx, clx, clx-m), and nine breaks, each must fail its own law:
+# forms (alx, clx, clx-m), and fourteen breaks (S109 P4: five more), each
+# must fail its own law:
 #   fold  the triangle kernel's DC term dropped (- 2^22, not - b)   -> ADV-FOLD
 #   cmb   the comb's read one sample late (posq - 65536 at entry)  -> ADV-CMB
 #   oct   the shifter's crossfade removed (head 1 alone)           -> ADV-OCT
@@ -154,7 +155,12 @@ fader: | $(GEN)
 #   mixr  the mix ramp's landing removed (the ends never exact)    -> ADV-MIXR
 #   glide the comb's pitch glide removed (tun lands at once)       -> ADV-CMB
 #   bias  the folds' bias ramp removed (frq lands at once)         -> ADV-FOLD
-ADV_BREAKS := fold cmb oct dir phs slew mixr glide bias
+#   floor the phaser rate's floor removed (A1 falls at 64)         -> ADV-PHS
+#   fade  the folds' vol fade removed (vol 0 not the input)        -> ADV-FOLD
+#   cube  the Colloid fuzz's cube sign flipped                     -> ADV-FUZZ
+#   halves the packed ramp's halves swapped (mix reads the fuzz)   -> ADV-FUZZ
+#   semi  a semitone anchor moved in advOctSemi[] (+2 -> 2.1)      -> ADV-SEMI
+ADV_BREAKS := fold cmb oct dir phs slew mixr glide bias floor fade cube halves semi
 advfx: | $(GEN)
 	grep -E '^#define ADV_FX_' $(ROOT)/Core/DSP/Instruments/InstrumentManager.h > $(GEN)/advfx_ids.host.h
 	grep -E '^#define VOICE_FOLD_' $(ROOT)/Core/DSPAudio/voiceFold.h > $(GEN)/voicefold_ids.host.h
@@ -192,11 +198,23 @@ advfx: | $(GEN)
 	  $(GEN)/AdvFx.host.c > build/break_adv_glide/AdvFx.host.c
 	sed 's/s->bStep = adv_stepOf(diff, 5u);/s->b0 = bT; s->bStep = 0;/' \
 	  $(GEN)/AdvFx.host.c > build/break_adv_bias/AdvFx.host.c
-	@for b in $(ADV_BREAKS); do \
+	sed 's/lg = fmaxf(ADV_PHS_LOG2_20 + (float)(r - 63u) \* (1.0f \/ 24.0f),/lg = fmaxf(-100.0f + 0.0f * (float)(r - 63u),/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_floor/AdvFx.host.c
+	sed 's/\* ((dv < ADV_FOLD_FADE) ? dv : ADV_FOLD_FADE)) >> ADV_FOLD_FADE_SH));/* ADV_FOLD_FADE) >> ADV_FOLD_FADE_SH));/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_fade/AdvFx.host.c
+	sed 's/const int32_t kT = s->h.mono ? fq : -((fq \* 2) \/ 3);/const int32_t kT = s->h.mono ? fq : ((fq * 2) \/ 3);/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_cube/AdvFx.host.c
+	sed 's/uint32_t m = ((uint32_t)s->k0 << 16) + (uint32_t)s->h.m0;/uint32_t m = ((uint32_t)s->h.m0 << 16) + (uint32_t)s->k0;/' \
+	  $(GEN)/AdvFx.host.c > build/break_adv_halves/AdvFx.host.c
+	@test $$(grep -c 'uint32_t m = ((uint32_t)s->h.m0 << 16) + (uint32_t)s->k0;' build/break_adv_halves/AdvFx.host.c) -eq 2 || { echo "advfx_break_halves: sed did not apply to both loops"; exit 1; }
+	cp $(GEN)/AdvFx.host.c build/break_adv_semi/AdvFx.host.c
+	sed 's/ 2\.000000000e+00f/ 2.100000000e+00f/' $(GEN)/AdvFxTables.host.c > build/break_adv_semi/AdvFxTables.host.c
+	@test $$(diff $(GEN)/AdvFxTables.host.c build/break_adv_semi/AdvFxTables.host.c | grep -c '^>') -eq 1 || { echo "advfx_break_semi: sed did not change exactly one line"; exit 1; }
+	@for b in $(filter-out semi,$(ADV_BREAKS)); do \
 	  ! cmp -s $(GEN)/AdvFx.host.c build/break_adv_$$b/AdvFx.host.c || { echo "advfx_break_$$b: sed did not apply"; exit 1; }; \
 	done
 	@for b in $(ADV_BREAKS); do \
-	  case $$b in fold|bias) law=FOLD;; cmb|glide) law=CMB;; oct|dir) law=OCT;; phs) law=PHS;; slew) law=SLEW;; mixr) law=MIXR;; esac; \
+	  case $$b in fold|bias|fade) law=FOLD;; cmb|glide) law=CMB;; oct|dir) law=OCT;; phs|floor) law=PHS;; slew) law=SLEW;; mixr) law=MIXR;; cube|halves) law=FUZZ;; semi) law=SEMI;; esac; \
 	  $(HOSTCC) -Ibuild/break_adv_$$b $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_$$b -lm || exit 1; \
 	  if ./build/advfx_break_$$b | grep -Eq "ADV-$$law +failures: [1-9]"; then \
 	    echo "advfx_break_$$b: caught (law ADV-$$law fails as expected)"; \
```

### C7 — records, add (`tools/dsp_test/baselines/s109/p4/`)

| File | What |
|---|---|
| `step1.txt` | every gate on the final image |
| `host.txt` | the host suite |
| `p4.patch` | the source patch |

They join the planning records (`proto.patch`, `cpu.txt`, `p4probe.c`, `probe.txt`,
`fuzz0_cmp.c`, `oct_table.txt`). No record is in `build/`.

---

## 3. Deviations from the plan

**None.** Two implementation details differ from the prototype, both without effect on the
measured figures:
- the prototype's literal table became the generator's `advOctSemi[]` (the same values; C2);
- its "P4 proto" comments became full comment blocks.

## 4. Statements this makes out of date

`S109_P3_IMPLEMENTATION.md`:
- §0.2;
- C4.2 (the phaser's rate text and law);
- C4.4 (`oct`'s rows and the Colloid's mono-route loop);
- C4.5 (a fold's `vol` 0).

Also the knowledge files of O2.
