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
