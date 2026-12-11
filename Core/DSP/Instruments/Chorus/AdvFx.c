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
#define ADV_PHS_LOG2_LO    (-4.32192809f) /* log2 0.05: rte 2 (S109 P4) */
#define ADV_PHS_LOG2_20    4.32192809f    /* log2 20: the floor at rte 63 (S109 P4) */
/* the tuned rate's top (S109 P4): rte 127 is the note x 2^(24 / 12) = x 4,
 * so the note x 2^((rte - ADV_PHS_TUNE_AT1) / 12) */
#define ADV_PHS_TUNE_AT1   103.0f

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
