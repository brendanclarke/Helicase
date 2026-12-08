/*
 * KatranVoice.c - the Katran drone / noise voice (S103 P1; S103 P4: cores A
 * and B, the stereo rotation, scale folding).
 * Contract: KatranVoice.h; behaviour and laws: S103_KATRAN_NOISE_SYNTH.md
 * revision 3 and S103_P1_IMPLEMENTATION.md.
 */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "KatranVoice.h"
#include "KatranOsc.h"
#include "KatranTables.h"
#include "AlkalineControl.h"    /* alk_exp2f(), alk_log2f(), ALK_LOG2E */
#include "wavetable.h"          /* sine_table, sawTable, recTable, triTable */
#include "oscPwmTables.h"       /* the S094 P4 width law */
#include "MidiPitch.h"          /* midiPitch_detune(), MIDI_DEFAULT_TRIGGER_NOTE */
#include "modulationNode.h"     /* velocityModulators[], modNode_updateValue() */
#include "InstrumentManager.h"  /* instrumentManager_applyVelocityModulationTarget() */
#include "sequencer.h"          /* seq_isRunning() (read only) */
#include "random.h"             /* GetRngValue(), RNG_DR_ADDR */
#include "FxBuffer.h"           /* fxbuf_arenaView() */
#include "SampleMemory.h"       /* WAVETABLE_ROW_POINTS, the bind */

/*
 * Core B's SRR clock read (S109): one 32-bit load reads blkB[2n] and
 * blkB[2n + 1], the two full-rate Osc 2 samples of half-rate sample n, and a
 * test against 0x00010001 is their wrap flags' OR. blkB must be 4-byte
 * aligned in the voice for that load (452 at S109; the voice itself is
 * word aligned in its runtime slot).
 */
_Static_assert((offsetof(KatranVoice, blkB) % 4u) == 0u,
               "KatranVoice.blkB must be 4-byte aligned (the SRR clock read)");

/* Control constants (S103 P1). Values marked "by ear" are set in the host
 * model (P§15 step 1) and recorded in tools/dsp_test/baselines/s103/.
 *
 * KAT_LOG2_440     log2(440 Hz): the A4 anchor of the pitch formula.
 * KAT_CUT_BASE_HZ  the cutoff law's 0: 20 Hz.
 * KAT_CUT_ST_MAX   the cutoff law's top in semitones above 20 Hz (15,963 Hz).
 * KAT_PI_OVER_FS   pi / fs, F3's prewarp argument per Hz.
 * KAT_SLEW         the per-block one-pole on cutoff and damping (the Colloid's
 *                  0.28).
 * KAT_CLIP         the drive's input clamp; the cubic is monotonic to 1.5.
 * KAT_CUBIC        4/27, the division-free soft clip.
 * KAT_TOR_LV1/LV2  the patch's fixed channel levels (60, 64; P§8.3).
 * KAT_INC_PER_HZ   an oscillator's phase step per Hz: 2^32 / fs.
 * KAT_F_MAX        no table oscillator above 0.45 fs (the arena form is
 *                  uncapped, P§3.4).
 * KAT_OUT_SCALE    full scale of the int16 stores.
 * KAT_RUN_RISE     run 127's ~20 ms rise (0.10 a block: 95 % in 27 blocks).
 * KAT_DRIFT_STEP   the delay drift's +-1.5 % per draw (P§8.2 kat_drift).
 */
#define KAT_LOG2_440          8.78135971f
#define KAT_CUT_BASE_HZ       20.0f
#define KAT_CUT_ST_MAX        115.7f
#define KAT_PI_OVER_FS        (3.14159265f / REAL_FS)
#define KAT_SLEW              0.28f
#define KAT_CLIP              1.5f
#define KAT_CUBIC             (4.0f / 27.0f)
#define KAT_DRV_CLIP          (1.5f * 32768.0f) /* S105 P1 A5: the drive's cubic knee, in int16 units */
#define KAT_TOR_LV1           (60.0f / 127.0f)
#define KAT_TOR_LV2           (64.0f / 127.0f)
#define KAT_INC_PER_HZ        (4294967296.0f / REAL_FS)
#define KAT_F_MAX             (0.45f * REAL_FS)
#define KAT_OUT_SCALE         32767.0f
#define KAT_RUN_RISE          0.10f
#define KAT_REARM_STEP        0.15f   /* 1/7 a block: the K1 5 ms re-arm */
#define KAT_DRIFT_STEP        0.015f
#define KAT_SIN_2PI           6.28318531f
/*
 * The half-rate core's laws (S103 P2).
 *
 * KAT_CUT_ST_MAX_H   core B's cutoff ceiling, 104 semitones above 20 Hz
 *                    (8.1 kHz): tan()'s [3/2] Pade form stays accurate and
 *                    finite there (argument 1.15 rad; its pole is 1.58 rad,
 *                    which 15.96 kHz at fs / 2 would pass).
 * KAT_F_MAX_H        core B's table oscillator ceiling, 0.45 (fs / 2).
 */
#define KAT_CUT_ST_MAX_H      104.0f
#define KAT_F_MAX_H           (0.5f * KAT_F_MAX)
/* S105 P1 A4: the band's one-pole coefficient argument per Hz, at the full
 * rate (core A) and half rate (core B): G = 1 - exp(-2 pi f / fs) is
 * computed as 1 - 2^(-f x KAT_BAND_ARG), so one alk_exp2f() a corner. */
#define KAT_BAND_ARG          (6.28318531f * 1.44269504f / REAL_FS)
#define KAT_BAND_ARG_H        (2.0f * KAT_BAND_ARG)
/* S103 P4: the int16 scale the folded gains carry (1 / 32,768). */
#define KAT_INV_32768         (1.0f / 32768.0f)

/*
 * The voice's xorshift and the per-sample RNG read (S103 P1).
 *
 * What:       kat_rngNext() advances the per-voice xorshift32 (seeded from
 *             GetRngValue() at init, salted by the slot) for the per-block
 *             draws: CE cycle times and peaks, the drift walk, the patch LFO
 *             jitter. kat_rngRead() is the Colloid's col_rngRead()
 *             (ColloidVoice.c:286): one inline read of RNG_DR per sample on
 *             the device, GetRngValue() on the host.
 * Why:        per-block draws need no hardware read (cheaper, and the host
 *             model is repeatable with a seed); the audio noise keeps the
 *             accepted hardware character (MEMORY.md DSP/RNG). An
 *             out-of-line call in the loop spilled every FP register in the
 *             Colloid (+47 a sample), hence the inline register load.
 */
static inline uint32_t kat_rngSeed(const uint32_t salt)
{
	const uint32_t s = (((uint32_t)(uint16_t)GetRngValue() << 16) | 0x5A5Au) ^ salt
	                 ^ 0x9E3779B9u;

	return s ? s : 0x9E3779B9u;
}

static inline uint32_t kat_rngNext(uint32_t *s)
{
	uint32_t x = *s;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*s = x;
	return x;
}

static inline int16_t kat_rngRead(void)
{
#if defined(__ARM_ARCH_7EM__)
	return (int16_t)(*(volatile uint32_t *)RNG_DR_ADDR);
#else
	return GetRngValue();
#endif
}

/* A draw in -1..+1 from the per-voice generator. */
static inline float kat_rngBipolar(uint32_t *s)
{
	return (float)(kat_rngNext(s) >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

static inline float kat_clamp01(const float x)
{
	return fminf(fmaxf(x, 0.0f), 1.0f);
}

/* tan(x) by the [3/2] Pade form x (15 - x^2) / (15 - 6 x^2), the Colloid's
 * col_tanf(); one VDIV a block per filter, none a sample. */
static inline float kat_tanf(const float x)
{
	const float x2 = x * x;

	return x * (15.0f - x2) / (15.0f - 6.0f * x2);
}

/* The bare cubic: c = clamp(x, +-1.5), y = c - (4/27) c^3 (Distortion ch 2). */
static inline float kat_cubic(const float x)
{
	const float c = fminf(fmaxf(x, -KAT_CLIP), KAT_CLIP);

	return c - KAT_CUBIC * c * c * c;
}

/* Distortion ch 1: the cubic with the tube's even-order term folded in (C2):
 * x' = clamp(x, +-1.5); y = x' - (4/27) x'^3 + tube x'^2. x'^2 is already
 * there for the cube, so the tube is one multiply-add. */
static inline float kat_tube(const float x, const float tube)
{
	const float c = fminf(fmaxf(x, -KAT_CLIP), KAT_CLIP);
	const float c2 = c * c;

	return c - KAT_CUBIC * c * c2 + tube * c2;
}

/*
 * The saturating int16 store value (S103 P1; S103 P2: one SSAT).
 *
 * What:       x clamped to -32,768..32,767.
 * Why:        S103 P2: every core and output sample takes two of these. The
 *             two-sided compare cost about three instructions each; SSAT is
 *             one (inline asm on the device, so no CMSIS header is needed; the
 *             host build keeps the compare).
 */
static inline int16_t kat_sat16(const int32_t x)
{
#if defined(__ARM_ARCH_7EM__)
	int32_t r;

	__asm__("ssat %0, #16, %1" : "=r"(r) : "r"(x));
	return (int16_t)r;
#else
	return (int16_t)((x > 32767) ? 32767 : ((x < -32768) ? -32768 : x));
#endif
}

static inline int16_t kat_sat16f(const float x)
{
	/* truncated, not rounded: lrintf() is an out-of-line libm call in the
	 * per-sample loops (measured; the Colloid stores by truncation too) */
	return kat_sat16((int32_t)x);
}

/* The octave row of a stock table for f (the Colloid's col_octave()). */
static inline uint32_t kat_octave(const float f)
{
	union { float f; int32_t i; } v = { f };
	int32_t k = ((v.i >> 23) & 0xFF) - (127 + 4)
	          + (int32_t)((v.i & 0x007FFFFF) >= 0x0002D013);

	return (uint32_t)((k < 0) ? 0 : ((k > 10) ? 10 : k));
}

/* A frequency to a phase increment; the arena form is uncapped, so a value
 * past 2^32 is pinned rather than converted (C's cast is undefined there). */
static inline uint32_t kat_inc(const float f)
{
	const float x = f * KAT_INC_PER_HZ;

	if (!(x > 0.0f))
		return 0u;
	return (x >= 4294967040.0f) ? 0xFFFFFFFFu : (uint32_t)x;
}

/*
 * One core's band coefficients for this block (S105 P1 A4).
 *
 * What:       the block's start = where the last ramp ended (the core
 *             loop's own gH / gL, written back by kat_coreBody()); each
 *             corner slews to its target (hT, lT, semitones above
 *             20 Hz, clamped 0..stMax) by KAT_SLEW; f = 20 x 2^(st / 12) and
 *             G = 1 - 2^(-f x arg) (the impulse-invariant one-pole, F2's
 *             form; arg = KAT_BAND_ARG or _H); dg = (G - g) / count; r and mk
 *             are stored for the block.
 * Why:        the per-sample loop (kat_coreBody()) ramps gH and gL and reads r
 *             and mk; every law is here. No tan() and no division: four
 *             alk_exp2f() a block for the two corners, where F1's
 *             kat_svfControl() took two VDIV and a tan() a core.
 * Inputs:     b, hT, lT, r, mk, arg (per Hz), stMax (115.7 core A, 104 core
 *             B: its 8.1 kHz ceiling), count (32 core A, 16 core B).
 * Cost:       about 75 a block a core (est.).
 * Accessors:  Katran_calcVoiceAsync() (x2), kat_bandInit().
 */
static __attribute__((noinline)) void kat_bandControl(KatBand *b, const float hT, const float lT,
                                                      const float r, const float mk,
                                                      const float arg, const float stMax,
                                                      const uint32_t count)
{
	const float inv = 1.0f / (float)count;
	float gh, gl;

	/* b->gH / b->gL already hold where the last block's ramp ended: the core
	 * loop writes its ramped values back (kat_coreBody(), review R-2
	 * follow-up), so nothing is re-derived here */
	b->hSt += KAT_SLEW * (fminf(fmaxf(hT, 0.0f), stMax) - b->hSt);
	b->lSt += KAT_SLEW * (fminf(fmaxf(lT, 0.0f), stMax) - b->lSt);
	gh = 1.0f - alk_exp2f(-KAT_CUT_BASE_HZ * alk_exp2f(b->hSt * (1.0f / 12.0f)) * arg);
	gl = 1.0f - alk_exp2f(-KAT_CUT_BASE_HZ * alk_exp2f(b->lSt * (1.0f / 12.0f)) * arg);
	b->dgH = (gh - b->gH) * inv;
	b->dgL = (gl - b->gL) * inv;
	b->r = r;
	b->mk = mk;
}

/* A band at rest on its targets: the first block starts on them
 * (Katran_initVoice()). S105 P1 A4. */
static void kat_bandInit(KatBand *b, const float hT, const float lT, const float r,
                         const float mk, const float arg, const float stMax)
{
	memset(b, 0, sizeof(*b));
	b->hSt = fminf(fmaxf(hT, 0.0f), stMax);
	b->lSt = fminf(fmaxf(lT, 0.0f), stMax);
	b->gH = 1.0f - alk_exp2f(-KAT_CUT_BASE_HZ * alk_exp2f(b->hSt * (1.0f / 12.0f)) * arg);
	b->gL = 1.0f - alk_exp2f(-KAT_CUT_BASE_HZ * alk_exp2f(b->lSt * (1.0f / 12.0f)) * arg);
	b->dgH = b->dgL = 0.0f;
	b->r = r;
	b->mk = mk;
}

/*
 * Both cores' band targets for this block (S105 P1 A4, §A4.2-A4.5).
 *
 * What:       t = (cut - 63) / 63, w = wid / 127, o = (ofs - 63) / 63 (both
 *             clamped to +-1). The width-127 corners (Colloid's
 *             col_noiseControl() law): t > 0 HP at t x 115.7, LP at 115.7
 *             (raising the cutoff cuts lows); t < 0 HP at 0, LP at (1 + t) x
 *             115.7 (lowering it cuts highs); t = 0 the full band. As the
 *             width falls both close on their centre c: h = c + w (h1 - c),
 *             l = c + w (l1 - c). Both corners then move by
 *             mod (the patch LFO, the slow chaos envelope; Part B later)
 *             + KAT_BAND_TRACK (1 - w)(loopSt - KAT_BAND_TRACK_REF)
 *             + (core A +o, core B -o) x KAT_BAND_OFS_ST.
 *             r = KAT_BAND_R_MAX x max(0, 1 - w / KAT_BAND_RES_W)^2;
 *             mk = 1 + KAT_BAND_MK (1 - w)^2.
 * Why:        your three rows (cutoff bipolar, width, offset) replace F1's
 *             cutoff, res and typ and F2's low-cut. The tracking replaces
 *             the tracked types (LPt BPt HPt): none at full width, most on a
 *             narrow band, which then stays on the same harmonic of the comb
 *             as tim moves (Q-A5: automatic, no row). The offset replaces
 *             spr's F1 spread.
 * Inputs:     v, loopSt[2] (each core's loop pitch, kat_delayControl()), mod
 *             (semitones on both corners of both cores).
 * Outputs:    hT[2], lT[2] (semitones, unclamped; [0] core A, [1] core B),
 *             *r, *mk (shared by both cores).
 * Cost:       review R-2 follow-up (S105 P1): both cores in one call. Only
 *             the tracking and the offset differ between the cores, so the
 *             clamps, the corner law, r and mk are computed once a block
 *             instead of once a core; that pays for the delay read's
 *             restored per-sample ramp (8 a block, kat_delayBody()). The
 *             arithmetic per corner is unchanged (the same operations in the
 *             same order).
 * Accessors:  Katran_calcVoiceAsync(), Katran_initVoice().
 */
static inline void kat_bandTargets(const KatranVoice *v, const float loopSt[2],
                                   const float mod, float hT[2], float lT[2],
                                   float *r, float *mk)
{
	const float t = fminf(fmaxf(((float)(v->fltCut & 127u) - 63.0f) * (1.0f / 63.0f),
	                            -1.0f), 1.0f);
	const float w = (float)(v->fltWidth & 127u) * (1.0f / 127.0f);
	const float o = fminf(fmaxf(((float)(v->fltOffset & 127u) - 63.0f) * (1.0f / 63.0f),
	                            -1.0f), 1.0f);
	const float trk = KAT_BAND_TRACK * (1.0f - w);
	const float ofs = o * KAT_BAND_OFS_ST;
	float h1, l1, mid, hw, lw, rw;
	uint32_t c;

	if (t > 0.0f) {
		h1 = t * KAT_CUT_ST_MAX;
		l1 = KAT_CUT_ST_MAX;
	} else if (t < 0.0f) {
		h1 = 0.0f;
		l1 = (1.0f + t) * KAT_CUT_ST_MAX;
	} else {
		h1 = 0.0f;
		l1 = KAT_CUT_ST_MAX;
	}
	mid = 0.5f * (h1 + l1);
	hw = mid + w * (h1 - mid);
	lw = mid + w * (l1 - mid);
	for (c = 0u; c < 2u; c++) {
		const float add = mod + trk * (loopSt[c] - KAT_BAND_TRACK_REF)
		                + ((c == 0u) ? ofs : -ofs);

		hT[c] = hw + add;
		lT[c] = lw + add;
	}
	rw = fmaxf(0.0f, 1.0f - w * (1.0f / KAT_BAND_RES_W));
	*r = KAT_BAND_R_MAX * rw * rw;
	*mk = 1.0f + KAT_BAND_MK * (1.0f - w) * (1.0f - w);
}

/*
 * Bind the shared wavetable (S103 P1; col_wtbBind()'s rule, ColloidVoice.c:668).
 *
 * What:       records the key (KAT_BIND_WTB, the table = osc.waveform clamped
 *             to the installed count, the catalogue generation); the frame
 *             count and the first frame's row. No table: one frame and NULL,
 *             and the async then plays sawTable[1] at the oscillator's level
 *             (silence is not used: the loop must keep an exciter).
 * Why:        one table for both oscillators (K-D8); each picks its own frame
 *             from its own pos. osc_userBind() is never called on Katran.
 */
static __attribute__((noinline)) void kat_wtbBind(KatranVoice *v)
{
	OscInfo *const osc = &v->osc;
	const uint8_t count = sampleMemory_getNumWavetables();
	const uint8_t index = (osc->waveform < count) ? osc->waveform
	                    : (uint8_t)(count ? count - 1u : 0u);
	const wavetable_catalogue_entry_t *e = sampleMemory_wavetableEntry(index);

	osc->sampleCacheLooped = KAT_BIND_WTB;
	osc->sampleCacheIndex = index;
	osc->sampleCacheGeneration = sampleMemory_getGeneration();
	osc->sampleCacheSize = e ? e->frame_count : 1u;
	osc->sampleCacheData = e ? sampleMemory_wavetableRows(e) : 0;
}

static inline uint8_t kat_wtbKeyChanged(const OscInfo *osc)
{
	return (uint8_t)(osc->sampleCacheLooped != KAT_BIND_WTB ||
	                 osc->waveform != osc->sampleCacheIndex ||
	                 sampleMemory_getGeneration() != osc->sampleCacheGeneration);
}

/*
 * Osc 2's wavetable bind (S105 P1 A8).
 *
 * What:       kat_wtbBind()'s rule for Osc 2: the table = bWave clamped to
 *             the installed count; the key (KAT_BIND_WTB, the index, the
 *             catalogue generation) and the frame count and first row into
 *             bBind*. No table: one frame and NULL (the async then plays
 *             sawTable[1], as for Osc 1).
 * Why:        each oscillator has its own wave now, so two wtb oscillators
 *             may read two tables. Osc 1 keeps osc.sampleCache* (the platform
 *             wave-row code reads that bind for osc1_wave); Osc 2 has no
 *             OscInfo, so its bind is four voice members.
 * Accessors:  Katran_calcVoiceAsync() (when bOscType is wtb and the key
 *             changed).
 */
static __attribute__((noinline)) void kat_wtbBindB(KatranVoice *v)
{
	const uint8_t count = sampleMemory_getNumWavetables();
	const uint8_t index = (v->bWave < count) ? v->bWave
	                    : (uint8_t)(count ? count - 1u : 0u);
	const wavetable_catalogue_entry_t *e = sampleMemory_wavetableEntry(index);

	v->bBindTag = KAT_BIND_WTB;
	v->bBindIndex = index;
	v->bBindGen = sampleMemory_getGeneration();
	v->bBindFrames = e ? e->frame_count : 1u;
	v->bBindData = e ? sampleMemory_wavetableRows(e) : 0;
}

static inline uint8_t kat_wtbKeyChangedB(const KatranVoice *v)
{
	return (uint8_t)(v->bBindTag != KAT_BIND_WTB ||
	                 v->bWave != v->bBindIndex ||
	                 sampleMemory_getGeneration() != v->bBindGen);
}

/*
 * Start a chaos envelope's new cycle (S103 P1, P§3.3; S105 P1 A3).
 *
 * What:       the fast envelope (i 0) lasts T_f = katCeBlocks[127 - cyc]
 *             blocks (the table read backwards: a higher cyc is faster); the
 *             slow one (i 1) N x T_f, N = 1 + round(7 (cyc / 127)^2): the
 *             faster the pair, the wider apart. Each total x 2^(imd' r)
 *             (r uniform +-1), so imd 0 keeps an exact N : 1 rhythm and a
 *             higher imd lets each cycle drift. Rise share 0.5 (1 + sigma)
 *             with (sigma_slow, sigma_fast) = (s, -s) turned by skPh (s =
 *             skw bipolar): opposite on the two at skPh 0. Each stage at
 *             least 3 blocks (as before). Peak 1 - imd' |r2| / 2 (>= 0.05).
 *             Above imd 64 each slow cycle turns skPh by KAT_CE_ROT (2 imd'
 *             - 1) turns, so the shapes rotate: opposite, same, swapped.
 * Why:        S105_P1_KATRAN_FURTHER_TWEAKS.md §A3 (your four rows). The
 *             former cy1 sk1 cy2 sk2 set each envelope alone; the former chs
 *             jittered both (that jitter is imd's (i) now).
 */
static void kat_ceStart(KatranVoice *v, const uint32_t i)
{
	KatCe *const e = &v->ce[i];
	const float x = (float)(v->chaosCycle & 127u) * (1.0f / 127.0f);
	const float m = (float)(v->chaosImod & 127u) * (1.0f / 127.0f);
	const float s = fminf(fmaxf(((float)(v->chaosSkew & 127u) - 63.0f) * (1.0f / 63.0f),
	                            -1.0f), 1.0f);
	const float tf = (float)katCeBlocks[127u - (v->chaosCycle & 127u)];
	const float nMul = 1.0f + floorf(KAT_CE_N_MAX * x * x + 0.5f);
	const float r = kat_rngBipolar(&v->rng);
	const float r2 = kat_rngBipolar(&v->rng);
	/* the skew pair (s, -s) turned by skPh: cos and sin from sine_table,
	 * which holds -cos (cos = -T[k], sin = -T[(k + 768) & 1023]) */
	const uint32_t k = (uint32_t)(v->skPh * 1024.0f) & 0x3FFu;
	const float cs = -(float)sine_table[k] * (1.0f / 32767.0f);
	const float sn = -(float)sine_table[(k + 768u) & 0x3FFu] * (1.0f / 32767.0f);
	const float sigma = (i == 0u) ? s * (sn - cs) : s * (cs + sn);
	float total = ((i == 0u) ? tf : nMul * tf) * alk_exp2f(m * r);
	uint32_t n;
	uint32_t rise;

	if (!(total >= 2.0f))
		total = 2.0f;
	n = (uint32_t)(total + 0.5f);
	if (n < 2u)
		n = 2u;
	rise = (uint32_t)((float)n * (0.5f + 0.5f * fminf(fmaxf(sigma, -1.0f), 1.0f)) + 0.5f);
	if (rise < 3u)
		rise = 3u;
	if (rise > n - 3u)
		rise = (n > 6u) ? (n - 3u) : (n / 2u);
	if (rise < 1u)
		rise = 1u;
	e->peak = 1.0f - m * fabsf(r2) * 0.5f;
	if (e->peak < 0.05f)
		e->peak = 0.05f;
	e->up = e->peak / (float)rise;
	e->down = e->peak / (float)(n - rise);
	e->stage = 0u;
	/* imd above 64 turns the skew pair once a slow cycle */
	if (i == 1u && m > 0.5f) {
		v->skPh += KAT_CE_ROT * (2.0f * m - 1.0f);
		v->skPh -= floorf(v->skPh);
	}
}

/*
 * One chaos envelope's block (S103 P1, P§3.3; S105 P1 A3).
 *
 * What:       rise: level += up x pull until level >= peak, then fall; fall:
 *             level -= down x pull until level <= 0, then a new cycle. pull
 *             is imd's cross-rate coupling: the fast envelope runs faster
 *             while the slow one is high (1 + 0.8 imd' (2 L_slow - 1)), the
 *             slow one slower while the fast one is high (1 - 0.4 imd'
 *             (2 L_fast - 1)); 1 at imd 0. Above imd 64 the rise is also
 *             scaled by 1 + 2 (imd' - 0.5) min(1, 4 ringPrev): a loud loop
 *             hurries its own envelope (S103 P1's chs > 64 rule, on imd).
 * Why:        imd keeps the two envelopes from holding a stable rate
 *             relationship (your point P5); the coupling is per block, so the
 *             cost per sample is 0.
 */
static void kat_ceStep(KatranVoice *v, const uint32_t i)
{
	KatCe *const e = &v->ce[i];
	const float m = (float)(v->chaosImod & 127u) * (1.0f / 127.0f);
	const float other = v->ce[i ^ 1u].level;
	const float pull = (i == 0u) ? (1.0f + KAT_CE_PULL_F * m * (2.0f * other - 1.0f))
	                             : (1.0f - KAT_CE_PULL_S * m * (2.0f * other - 1.0f));

	if (e->stage == 0u) {
		float up = e->up * pull;

		if (m > 0.5f) {
			const float lp = fminf(1.0f, 4.0f * v->ringPrev);

			up *= 1.0f + 2.0f * (m - 0.5f) * lp;
		}
		e->level += up;
		if (e->level >= e->peak) {
			e->level = e->peak;
			e->stage = 1u;
		}
	} else {
		e->level -= e->down * pull;
		if (e->level <= 0.0f) {
			e->level = 0.0f;
			kat_ceStart(v, i);
		}
	}
}

/*
 * The patch LFO's block (S103 P1, D§5.7; S105 P1 A2: step-synced).
 *
 * What:       the synced rate bpm x 96 / 60 / ticks(rte) Hz (rte reads
 *             katPlfoInvTicks[] backwards: 127 = /64 .. 0 = 32 bars; the 21
 *             step / bar stops exact), times today's modulation
 *             2^(slf' (1.5 ringPrev + inv) + jitter). The phase advances by
 *             the rate x 32 / fs plus a pull toward the master clock's phase:
 *             frac(E / ticks), E the 96-PPQ tick count extrapolated between
 *             ticks from the tempo, computed in double; the error wrapped to
 *             (-0.5, 0.5] times KAT_PLFO_PULL (1 - 0.9 slf'). Transport
 *             stopped: no pull, the synced rate free-running. The shape:
 *             as before (the warp by slf' x the inverted output invCv, the
 *             sine read; `inv` here is the table's 1 / ticks, review R-1).
 * Why:        your point P1: rte is step-synced in general; slf (and chs's
 *             per-cycle jitter) let it drift away, and the pull, weaker as
 *             slf rises, brings it back. A sequencer reset moves E: the phase
 *             glides back, it never jumps.
 * Cost:       two calls, one double multiply and floor, about 35 a block.
 */
static void kat_plfoStep(KatranVoice *v)
{
	const float lfm = (float)(v->plfoMod & 127u) * (1.0f / 127.0f);
	const float lfl = (float)(v->plfoLevel & 127u) * (1.0f / 127.0f);
	const float chs = (float)(v->chaos & 127u) * (1.0f / 127.0f);
	const float invCv = -v->cv;
	const uint16_t bpm0 = seq_getBpm();
	const float bpm = (float)(bpm0 ? bpm0 : 1u);
	const float inv = katPlfoInvTicks[v->plfoRate & 127u];
	float rate = bpm * KAT_PLFO_TPS_BPM * inv
	           * alk_exp2f(lfm * (1.5f * v->ringPrev + invCv) + v->plfoJit);
	float pull = 0.0f;
	float w;
	float ph;
	float q;
	uint32_t idx;

	if (v->wasRunning) {
		const uint32_t e = seq_getElapsedTicks();
		double est, pc, err;

		if (e != v->tickE) {
			v->tickE = e;
			v->tickBlocks = 0u;
		} else if (v->tickBlocks < 0xFFFFu) {
			v->tickBlocks++;
		}
		est = (double)e + (double)v->tickBlocks
		    * ((double)OUTPUT_DMA_SIZE / (double)REAL_FS) * (double)bpm
		    * (double)KAT_PLFO_TPS_BPM;
		pc = est * (double)inv;
		pc -= floor(pc);
		err = pc - (double)v->lfoPh;
		err -= floor(err + 0.5);
		pull = KAT_PLFO_PULL * (1.0f - 0.9f * lfm) * (float)err;
	}
	v->lfoPh += rate * ((float)OUTPUT_DMA_SIZE / REAL_FS) + pull;
	if (v->lfoPh < 0.0f)
		v->lfoPh += 1.0f;
	if (v->lfoPh >= 1.0f) {
		v->lfoPh -= floorf(v->lfoPh);
		v->plfoJit = chs * 0.1f * kat_rngBipolar(&v->rng);
	}
	/*
	 * The shape warp (S103 P1: w = 0.5 + 0.45 slf' x the inverted output, so
	 * slf skews the sine as the LFO swings). S105 P1 review R-1: it reads
	 * invCv, the inverted output. In this function `inv` is the rate table's
	 * 1 / ticks (A2); the first S105 form read that, which held w near 0.5
	 * (at most 0.575, at /64) and removed the skew.
	 */
	w = fminf(fmaxf(0.5f + 0.45f * lfm * invCv, 0.05f), 0.95f);
	ph = v->lfoPh;
	q = (ph < w) ? (0.5f * ph / w) : (0.5f + 0.5f * (ph - w) / (1.0f - w));
	idx = (uint32_t)(q * 1024.0f) & 0x3FFu;
	v->cv = ((float)sine_table[idx] * (1.0f / 32768.0f)) * lfl;
}

/*
 * The run gain gr for this block (S103 P1, P§3.1; decisions Q2, Q3, Q9).
 *
 * What:       the target and the per-sample step of gr, from, in order:
 *             1. the pending-apply fade (fadeReq > 0): gr falls to 0 by
 *                katFadeK per block (~20 ms), fadeReq counts down; at 0 the
 *                normal rule resumes (the apply was cancelled);
 *             2. not armed (boot, Scene load, before a kick or a start): 0;
 *             3. the transport stop edge (wasRunning && !seq_isRunning()):
 *                stopDecay = 1, which decays at katRunK[126] even when run is
 *                127; a start edge or a kick clears it;
 *             4. a kick's K1 re-arm (rearm > 0): gr reaches 1 over that many
 *                blocks;
 *             5. run == 127 (and no stopDecay): gr rises to 1 over ~20 ms;
 *             6. run 0..126: gr x= katRunK[run] per block (-60 dB at T(run),
 *                0.25 .. 60 s); below 1e-4 it is 0.
 *             grStep = (new - gr) / 32: the loops ramp it per sample.
 *             silentBlocks counts blocks with gr == 0 (saturating).
 * Why:        one gain on every delay input ends the sound naturally with its
 *             character (K-D9, G1); the transport and boot rules are Q3; the
 *             fade is Q9 (a Scene change over a drone without a click).
 * Accessors:  Katran_calcVoiceAsync().
 */
static void kat_runControl(KatranVoice *v)
{
	const uint8_t running = seq_isRunning();
	float newGr;

	if (running && !v->wasRunning) {
		v->armed = 1u;
		v->stopDecay = 0u;
	}
	if (!running && v->wasRunning && v->armed)
		v->stopDecay = 1u;
	v->wasRunning = running;

	if (v->fadeReq) {
		newGr = v->gr * katFadeK;
		v->fadeReq--;
	} else if (!v->armed) {
		newGr = 0.0f;
	} else if (v->rearm) {
		newGr = v->gr + KAT_REARM_STEP;
		v->rearm--;
	} else if (v->stopDecay) {
		newGr = v->gr * katRunK[126u];
	} else if ((v->run & 127u) >= 127u) {
		newGr = v->gr + KAT_RUN_RISE * (1.0f - v->gr);
	} else {
		newGr = v->gr * katRunK[v->run & 127u];
	}
	/*
	 * S103 P2, bug B4: the K1 re-arm adds KAT_REARM_STEP a block with no
	 * ceiling, and grStep was computed from the unclamped value, so a kick
	 * into a sounding drone (gr > 0.85) ramped the loop gain above 1 for one
	 * block (only the sync's end-of-block clamp pulled gr back). The ceiling
	 * here keeps the per-sample ramp inside 0..1, so the loop gain never
	 * passes unity on a kick.
	 */
	if (newGr > 1.0f)
		newGr = 1.0f;
	if (newGr < 1.0e-4f)
		newGr = 0.0f;
	v->grStep = (newGr - v->gr) * (1.0f / (float)OUTPUT_DMA_SIZE);
	v->gr = newGr;
	if (v->gr == 0.0f) {
		if (v->silentBlocks < 0xFFFFu)
			v->silentBlocks++;
	} else {
		v->silentBlocks = 0u;
	}
}

/*
 * The kick's per-block part (S103 P1, P§3.2).
 *
 * What:       kE decays by katKickK (~80 ms to -60 dB); burst = min(1, 2 kik')
 *             and swell = max(0, 2 kik' - 1) (the base/offset split of one
 *             row). This block: the exciter level += burst x kE x 0.8, the
 *             noise mix += burst x kE x 0.5 (toward noise), the feedback +=
 *             swell x kE x 0.3; all inside the shared feedback clamp.
 *             tExc/tNse are the block's effective exciter level and noise
 *             mix; the target records are unchanged.
 * Why:        the kick adds energy through gains the loops already apply, so
 *             it costs nothing per sample.
 */
static void kat_kickControl(KatranVoice *v)
{
	const float kik = (float)(v->kick & 127u) * (1.0f / 127.0f);
	const float burst = fminf(1.0f, 2.0f * kik);
	const float swell = fmaxf(0.0f, 2.0f * kik - 1.0f);
	const float bE = burst * v->kE;

	v->kE *= katKickK;
	v->tExc = kat_clamp01((float)(v->levelA & 127u) * (1.0f / 127.0f) + bE * 0.8f);
	v->tNse = kat_clamp01((float)(v->noise & 127u) * (1.0f / 127.0f) + bE * 0.5f);
	v->kickSwell = swell * v->kE * 0.3f;
}

/* The detune ratio 2^d for |d| <= 25 cents, by its second-order expansion
 * (C4: one less alk_exp2f() a block; error below 1e-6 at 25 cents). */
static inline float kat_detuneRatio(const float d)
{
	const float l2 = 0.69314718f;

	return 1.0f + l2 * d + 0.5f * l2 * l2 * d * d;
}

/* The arena window's first sample for a position in 0..127 units. */
static inline uint32_t kat_arenaStart(const KatranVoice *v, const float pos)
{
	const float span = (float)((v->arenaN > KAT_ARENA_WIN)
	                         ? (v->arenaN - KAT_ARENA_WIN) : 0u);
	const float p = fminf(fmaxf(pos, 0.0f), 127.0f);

	return (uint32_t)(p * (span / 127.0f) + 0.5f);
}

/*
 * The three oscillators' control for this block (S103 P1, P§3.4, K-D10).
 *
 * What:       1. pitch: A = the note + osc.midiFreq (coarse, fine) as the
 *                Colloid (ColloidVoice.c:1388-1395), log2 Hz; B = the note +
 *                (bCoarse - 48) semitones + (bFine - 63) / 63 x 0.5 semitone
 *                + the patch LFO's inv x lfl x 0.3 semitone (D§5.7: inv to
 *                OSC B fine). A's two copies (core A, core B; S103 P4 names):
 *                one alk_exp2f() for A, then the
 *                second-order 2^(+-d) detune ratio for d = dtn'^2 x 25 cents
 *                (C4). Increments inc = f x 2^32 / fs, f capped at 0.45 fs
 *                for the table forms; for the arena form, uncapped (P§3.4).
 *             2. form per oscillator: aBuf makes Osc 1 read the arena (both
 *                copies) and bType buf makes Osc 2; otherwise each plays its
 *                own typ form: wav -> PLAIN (Saw/Rec/Tri rows by octave, Sin
 *                the sine row), wtb -> PLAIN on the frame row (Osc 2's own
 *                bind), pwm -> PWMD (Saw, Rec) or WARP (Tri). S105 P1 A8:
 *                each oscillator's form comes from its own type: Osc 1 from
 *                osc.oscType and osc.waveform (its two copies alike), or the
 *                arena while aBuf; Osc 2 from bOscType and bWave, or the
 *                arena while bType is buf. Osc 2's wavetable is its own bind
 *                (bBind*). The width tables (dTab) and the PWM forms are per
 *                oscillator, so a pulse Osc 1 can sit with a sine Osc 2.
 *             3. the next row (applied by the loop at the oscillator's next
 *                cycle start, K-D10): wav/pwm the octave row for this block's
 *                pitch; wtb the frame round(pos' x (F - 1)) (A core A:
 *                pos - psp, A core B: pos + psp, psp = dtn' x 16 steps; B:
 *                bPos + the patch
 *                LFO's cv x lfl x 24 steps); ARENA the window start
 *                S = round(pos' x (arenaN - 1,024)) with the same offsets.
 *             4. PWM widths: the S094 P4 position law (oscPwmDRec/DSaw,
 *                oscPwmLevel*, oscPwmTriLift) from each oscillator's pos,
 *                slewed by OSC_PWM_SLEW_STEPS, glide start/end (pwD0/pwD).
 *             5. S109, the pitch slew (kat_slew, the Colloid's law): pitchCur
 *                moves toward the note's pitch base by katSlewStep[slw]
 *                octaves a block, or lands when within one step, when slw is
 *                0 (step 1e9) or while pitchJump is set (from init to the
 *                first trigger's block). Both oscillators read pitchCur, so
 *                Osc 2 glides with Osc 1 and keeps its offset; the delay
 *                time does not glide (kat_delayControl() tracks Osc 2's
 *                offset only). slw 0 is today's pitch bit for bit. Cost:
 *                a load, a subtract, an abs, a compare and a select a block.
 * Why:        the loops only read rows, phases and increments; every choice
 *             is made here once per block. The row is swapped at the cycle
 *             start so a moving pos never cuts a cycle (K-D10), for frames
 *             and arena windows alike.
 * Cost:       about 320 a block (P§1.4).
 * Accessors:  Katran_calcVoiceAsync().
 */
static __attribute__((noinline)) void kat_oscControl(KatranVoice *v)
{
	OscInfo *const osc = &v->osc;
	const uint8_t aArena = v->aBuf;
	const uint8_t bArena = (uint8_t)((v->bType & 127u) == KAT_TYPE_BUF);
	/* Osc 1: its table type and wave (they stay while it reads the arena) */
	const uint8_t isPwmA = (uint8_t)(osc->oscType == OSC_TYPE_PWM);
	const uint8_t isWtbA = (uint8_t)(osc->oscType == OSC_TYPE_WTB);
	const uint8_t waveA = osc->waveform;
	const uint8_t pwmFormA = (waveA == OSC_PWM_TRI) ? KAT_FORM_WARP : KAT_FORM_PWMD;
	const uint16_t *const dTabA = (waveA == OSC_PWM_SAW) ? oscPwmDSaw : oscPwmDRec;
	/* Osc 2: its own table type and wave (S105 P1 A8) */
	const uint8_t isPwmB = (uint8_t)(v->bOscType == OSC_TYPE_PWM);
	const uint8_t isWtbB = (uint8_t)(v->bOscType == OSC_TYPE_WTB);
	const uint8_t waveB = v->bWave & 127u;
	const uint8_t pwmFormB = (waveB == OSC_PWM_TRI) ? KAT_FORM_WARP : KAT_FORM_PWMD;
	const uint16_t *const dTabB = (waveB == OSC_PWM_SAW) ? oscPwmDSaw : oscPwmDRec;
	const float dtn = (float)(v->spreadA & 127u) * (1.0f / 127.0f);
	const float psp = dtn * 16.0f;
	const float dOct = dtn * dtn * (25.0f / 1200.0f);
	const float ratio = kat_detuneRatio(dOct);
	const float lfl = (float)(v->plfoLevel & 127u) * (1.0f / 127.0f);
	const float pos = (float)(osc->position & 127u);
	/* S103 P4: OSC A's core A / core B copies (they were posCA / posCB) */
	const float posCA = fminf(fmaxf(pos - psp, 0.0f), 127.0f);
	const float posCB = fminf(fmaxf(pos + psp, 0.0f), 127.0f);
	const float posB = fminf(fmaxf((float)(v->bPos & 127u) + v->cv * lfl * 24.0f,
	                               0.0f), 127.0f);
	const int16_t *rowCA;
	const int16_t *rowCB;
	const int16_t *rowB;
	float base, log2B;
	int16_t n;
	float x;
	float fA, fB;
	float fAR, fAR2;     /* S103 P2: core B's frequency, and twice it (its rows) */
	float posW[3];
	uint32_t c;

	/* the note's pitch, the Alkaline / Colloid formula */
	n = (int16_t)(osc->midiFreq >> 8) + (int16_t)v->note - (int16_t)MIDI_DEFAULT_TRIGGER_NOTE;
	n = (n < 0) ? 0 : ((n > 127) ? 127 : n);
	osc->baseNote = v->note;
	x = midiPitch_detune((uint8_t)(osc->midiFreq & 0xffu)) - 1.0f;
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
	/* S109: the trigger's landing block is done; from here the pitch slews */
	if (v->pitchJump == 2u)
		v->pitchJump = 0u;
	log2B = v->pitchCur + ((float)(v->bCoarse & 127u) - 48.0f
	              + ((float)(v->bFine & 127u) - 63.0f) * (0.5f / 63.0f)
	              + v->cv * lfl * 0.3f) * (1.0f / 12.0f);
	fA = alk_exp2f(v->pitchCur) * osc->modNodeValue;
	fB = alk_exp2f(log2B) * osc->modNodeValue;
	if (!aArena)
		fA = fminf(fA, KAT_F_MAX);
	if (!bArena)
		fB = fminf(fB, KAT_F_MAX);
	/*
	 * S103 P2: core B's copy of OSC A runs at half rate (KatranOsc.c *CoreB
	 * loops step 2 x incA[1]). incA[1] keeps the full-rate law, so both copies
	 * follow the same pitch; its table forms are capped at 0.45 (fs / 2), the
	 * half rate's Nyquist margin (the arena form stays uncapped, P§3.4), and
	 * fAR2 = 2 fAR picks its octave rows below, one octave further up, so the
	 * band-limited rows suit the half rate.
	 */
	fAR = aArena ? (fA * ratio) : fminf(fA * ratio, KAT_F_MAX_H);
	fAR2 = 2.0f * fAR;
	v->incA[0] = kat_inc(fA / ratio);
	v->incA[1] = kat_inc(fAR);
	v->incB = kat_inc(fB);

	/* the rows from the form and the position */
	if (aArena) {
		const int16_t *const arena = v->arena ? v->arena : katZeroRow;

		rowCA = (v->arenaN >= KAT_ARENA_WIN) ? arena + kat_arenaStart(v, posCA) : katZeroRow;
		rowCB = (v->arenaN >= KAT_ARENA_WIN) ? arena + kat_arenaStart(v, posCB) : katZeroRow;
	} else if (isWtbA) {
		const uint32_t frames = osc->sampleCacheSize ? osc->sampleCacheSize : 1u;
		const uint32_t frL = (uint32_t)(posCA * (float)(frames - 1u) / 127.0f + 0.5f);
		const uint32_t frR = (uint32_t)(posCB * (float)(frames - 1u) / 127.0f + 0.5f);
		const int16_t *const data = osc->sampleCacheData;

		rowCA = data ? data + ((frL < frames) ? frL : frames - 1u) * WAVETABLE_ROW_POINTS
		            : sawTable[1];
		rowCB = data ? data + ((frR < frames) ? frR : frames - 1u) * WAVETABLE_ROW_POINTS
		            : sawTable[1];
	} else if (isPwmA && pwmFormA == KAT_FORM_WARP) {
		/* S103 P2: rowCB from fAR2, core B's half rate (see above) */
		const uint32_t o = kat_octave(fA);
		const uint32_t oR = kat_octave(fAR2);

		rowCA = triTable[(o < 10u) ? o : 10u];
		rowCB = triTable[(oR < 10u) ? oR : 10u];
	} else if (isPwmA) {
		const uint32_t o = kat_octave(fA);
		const uint32_t oR = kat_octave(fAR2);

		rowCA = sawTable[(o == 0u) ? 1u : o];
		rowCB = sawTable[(oR == 0u) ? 1u : oR];
	} else if (!isWtbA && waveA == 3u) {
		rowCA = sine_table;
		rowCB = rowCA;
	} else {
		const uint32_t o = kat_octave(fA);
		const uint32_t oR = kat_octave(fAR2);
		const int16_t (*const stock)[1024] = (waveA == 1u)
		    ? (const int16_t (*)[1024])recTable
		    : ((waveA == 2u) ? (const int16_t (*)[1024])triTable
		                     : (const int16_t (*)[1024])sawTable);
		const uint32_t lvl1 = (uint32_t)(stock != (const int16_t (*)[1024])triTable);

		rowCA = stock[((o == 0u) && lvl1) ? 1u : o];
		rowCB = stock[((oR == 0u) && lvl1) ? 1u : oR];
	}
	if (bArena) {
		const int16_t *const arena = v->arena ? v->arena : katZeroRow;

		rowB = (v->arenaN >= KAT_ARENA_WIN) ? arena + kat_arenaStart(v, posB) : katZeroRow;
	} else if (isWtbB) {
		const uint32_t frames = v->bBindFrames ? v->bBindFrames : 1u;
		const uint32_t fr = (uint32_t)(posB * (float)(frames - 1u) / 127.0f + 0.5f);
		const int16_t *const data = v->bBindData;

		rowB = data ? data + ((fr < frames) ? fr : frames - 1u) * WAVETABLE_ROW_POINTS
		            : sawTable[1];
	} else if (isPwmB && pwmFormB == KAT_FORM_WARP) {
		const uint32_t o = kat_octave(fB);

		rowB = triTable[(o < 10u) ? o : 10u];
	} else if (isPwmB) {
		const uint32_t o = kat_octave(fB);

		rowB = sawTable[(o == 0u) ? 1u : o];
	} else if (!isWtbB && waveB == 3u) {
		rowB = sine_table;
	} else {
		const uint32_t o = kat_octave(fB);
		const int16_t (*const stock)[1024] = (waveB == 1u)
		    ? (const int16_t (*)[1024])recTable
		    : ((waveB == 2u) ? (const int16_t (*)[1024])triTable
		                     : (const int16_t (*)[1024])sawTable);

		rowB = stock[((o == 0u) && stock != (const int16_t (*)[1024])triTable) ? 1u : o];
	}
	v->rowANext[0] = rowCA;
	v->rowANext[1] = rowCB;
	v->rowBNext = rowB;

	/* the pwm widths, slewed from the last block's end */
	posW[0] = posCA;
	posW[1] = posCB;
	posW[2] = posB;
	for (c = 0u; c < 3u; c++) {
		const int32_t target = (int32_t)posW[c] - (int32_t)v->pwPos[c];
		int32_t dw = target;
		const uint8_t prev = v->pwPos[c];
		/* S105 P1 A8: each oscillator's own PWM form and width table */
		const uint8_t pwm = (c < 2u) ? isPwmA : isPwmB;
		const uint16_t *const tab = (c < 2u) ? dTabA : dTabB;

		if (!pwm) {
			v->pwPos[c] = (uint8_t)posW[c];
		} else {
			if (dw > OSC_PWM_SLEW_STEPS)
				dw = OSC_PWM_SLEW_STEPS;
			else if (dw < -OSC_PWM_SLEW_STEPS)
				dw = -OSC_PWM_SLEW_STEPS;
			v->pwPos[c] = (uint8_t)((int32_t)prev + dw);
		}
		v->pwPos0[c] = prev;
		v->pwD0[c] = v->pwD[c];
		v->pwD[c] = tab[v->pwPos[c] & 127u];
	}
	/* S105 P1 A7: Osc 2's self-feedback for this block, (sdb / 127)^2 of a
	 * quarter turn, scaled down above KAT_SDB_FMAX against aliasing */
	{
		const float sdb = (float)(v->ringSideband & 127u) * (1.0f / 127.0f);

		v->bFbK = (int32_t)(32768.0f * sdb * sdb
		                    * fminf(1.0f, KAT_SDB_FMAX / fB));
	}
}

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

/*
 * The two delay times for this block (S103 P1, D§5.3, P§8.2 tim/dtk/drf/spr).
 *
 * What:       base T = katTimeSamples[tim] (log, 32 .. 1,792 samples) x
 *             2^(-dtk' x (B's pitch offset in octaves)) (one alk_exp2f():
 *             the delay follows OSC B's pitch, so the comb tracks it);
 *             spread s = max(0, (spr - 63) / 64): T_A = T (1 + 0.12 s),
 *             T_B = T (1 - 0.12 s); drift: each core's driftTgt takes a new
 *             draw in +-1.5 % x drf' every 16 blocks and drift slews to it by
 *             1/16 a block; clamp 32 .. 2,040. The per-sample step is
 *             tStep = (target - tNow) / 32 (the time ramps per sample: a time
 *             change bends the pitch like tape, D§5.3).
 *             loopSt[] is the loop's pitch in semitones above 20 Hz, for the
 *             band's tracking at narrow widths (S105 P1 A4,
 *             kat_bandTargets(); it was F1's tracked types).
 *             S105 P1 A6: the clamp's ends move by the FM depth k (T - k
 *             stays at least one block, T + k inside the ring).
 * Why:        one exp2 for both cores (C4); the clamp keeps the fractional
 *             read inside the 2,048 ring with one sample of guard.
 */
static void kat_delayControl(KatranVoice *v, float loopSt[2])
{
	const float baseT = katTimeSamples[v->time & 127u];
	const float toff = ((float)(v->bCoarse & 127u) - 48.0f
	                  + ((float)(v->bFine & 127u) - 63.0f) * (0.5f / 63.0f)) * (1.0f / 12.0f);
	const float trk = (float)(v->track & 127u) * (1.0f / 127.0f);
	const float T = baseT * alk_exp2f(-trk * toff);
	const float spr = (v->spread > 63u) ? ((float)(v->spread - 63u) * (1.0f / 64.0f)) : 0.0f;
	const float dr = (float)(v->drift_ & 127u) * (1.0f / 127.0f);
	/* S105 P1 A6: the PM moves the read by up to k samples either way: keep
	 * T - k >= one block (the staged-read rule) and T + k inside the ring */
	const float pmA = (float)v->pmQ[0] * (1.0f / 512.0f);
	const float pmB = (float)v->pmQ[1] * (1.0f / 512.0f);
	uint32_t c;

	if (++v->driftTick >= 16u) {
		v->driftTick = 0u;
		for (c = 0u; c < 2u; c++)
			v->driftTgt[c] = kat_rngBipolar(&v->rng) * KAT_DRIFT_STEP * dr;
	}
	for (c = 0u; c < 2u; c++) {
		float target;
		const float sp = (c == 0u) ? (1.0f + KAT_SPREAD_TIME * spr)
		                           : (1.0f - KAT_SPREAD_TIME * spr);

		v->drift[c] += (v->driftTgt[c] - v->drift[c]) * (1.0f / 16.0f);
		target = T * sp * (1.0f + v->drift[c]);
		target = fminf(fmaxf(target, KAT_TIME_MIN + ((c == 0u) ? pmA : 0.0f)),
		               2040.0f - ((c == 0u) ? pmA : 0.0f));
		loopSt[c] = 12.0f * alk_log2f(REAL_FS / target) - 51.8f;
		/*
		 * S103 P2: core B's delay runs in half-rate samples. The target above
		 * is in full-rate samples for both cores (one law, one spread, one
		 * drift, one loop pitch for F1's tracking); core B takes half of it,
		 * so the same tim gives the same comb pitch on both cores, and ramps
		 * over its 16 half-rate samples. Its minimum (16 half-rate samples,
		 * KAT_TIME_MIN_H) is one half-rate block: the whole block's output is
		 * still in the ring before the block writes (the staged read rule).
		 */
		if (c == 1u)
			v->tStep[1] = (fmaxf(0.5f * target, KAT_TIME_MIN_H + pmB)
			               - v->tNow[1]) * (1.0f / (float)KAT_HALF_N);
		else
			v->tStep[0] = (target - v->tNow[0]) * (1.0f / (float)OUTPUT_DMA_SIZE);
	}
}

/*
 * One core's delay outputs for the block (S103 P1, D§4 L1; S103 P2: the
 * fixed-point read, bug B1, and the full / half-rate pair; S109: the timed
 * tap alone).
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
 * Why:        bug B1: the P1 form computed idx = (w + n) - t in float and took
 *             (int32_t)idx, which truncates toward zero. Whenever the write
 *             index was behind the delay time (most of the ring cycle at long
 *             times) idx was negative, the integer part came out as the
 *             ceiling, frac was negative, and the read extrapolated along the
 *             next sample's slope instead of interpolating. In Q16 the
 *             position is unsigned and wraps modulo 2^32, which is a multiple
 *             of the ring, so (pos >> 16) & mask is always the floor sample
 *             and frac is always 0..1 (the + KAT_RING keeps it positive
 *             anyway, for clarity). It is also integer only: no
 *             int <-> float conversion per sample (the P1 read measured 53
 *             instructions a sample). The 15-bit fraction keeps (b - a) x frac
 *             inside int32 (|b - a| <= 65,535).
 *             With T >= one block (32 full-rate, 16 half-rate samples), the
 *             whole block's output is in the ring before this block writes,
 *             so the exciters' resets (L3) and the cross-feedback (L4) can
 *             read it first.
 *             S105 P1 A6: a core in FM reads at pos - (pmQ x B[n]) >> 8: Osc
 *             2 (this block's, rendered first) displaces the timed tap by up
 *             to k samples, a phase modulation of everything in the loop
 *             whose index rises with each partial's frequency (2 pi f k /
 *             fs). Core B reads B at 2n, in half-rate samples. pmQ 0 (ring)
 *             is today's read exactly. Cost: a load, a multiply and a shifted
 *             subtract, 3 a sample (core B 1.5).
 *             S109: srr 1 (the SRR form): the read position is held: on a
 *             sample where Osc 2 wrapped (blkB's LSB; core B: either of its
 *             two full-rate samples, one 32-bit load) the hold takes this
 *             sample's position, otherwise it keeps the last; the tap reads
 *             at the hold. srrQ[c] carries the hold across blocks. The two
 *             forms are one body with a compile-time srr flag (as
 *             kat_coreBody()'s drive), so a change to the shared read reaches
 *             both and katran_cpu.py counts each wrapper by name.
 * Cost:       plain: 16 a sample core A, 16 per core B half-rate sample;
 *             SRR: the PM's load, multiply and shifted subtract become a
 *             load, a test, an IT and a move (+1 a sample on each form;
 *             katran_cpu.py charges the dearer wrapper per core).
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
	/* S105 P1 A6: the loop PM (0 in ring mode) */
	const int32_t pq = v->pmQ[c];
	const int16_t *const bB = v->blkB;
	const uint32_t *const b32 = (const uint32_t *)(const void *)v->blkB;
	/*
	 * The read position, advanced instead of rebuilt (S105 P1 step 4; review
	 * R-2). What: posq(n) = ((w + n + KAT_RING) << 16) - tq(n), the S103 P2
	 * read, with tq(n) = tq + n x sq, the delay time ramping per sample. Each
	 * sample moves the write side by one (+65,536) and the time by one step
	 * (-sq), so posq advances by stepq = 65,536 - sq. Why: the first step-4
	 * form advanced by 65,536 alone and left `tq += sq` dead, so T held at
	 * the block's start and moved in block-sized steps (a 1.38 kHz staircase
	 * in place of the per-sample tape bend of D§5.3); KA-DLY's ramp case
	 * guards it now. Cost: the loop is the same add, from a register; the
	 * setup is 4 a core a block (the step's conversion, which the first form
	 * had let the compiler drop).
	 */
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
		const uint32_t i0 = (pos >> 16) & KAT_RING_MASK;
		const uint32_t i1 = (i0 + 1u) & KAT_RING_MASK;
		const int32_t a = ring[i0];
		const int32_t fr = (int32_t)((pos >> 1) & 0x7FFFu);
		const int32_t y = a + (((ring[i1] - a) * fr) >> 15);

		out[n] = (int16_t)y;
		posq += stepq;
	}
	if (srr)
		v->srrQ[c] = hold;
	v->tNow[c] += (float)count * v->tStep[c];
}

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

/*
 * One core's audio for the block (S103 P1, P§4 L4; S103 P2: the full-rate
 * core A and the half-rate core B; S103 P4: the names, and scale folding).
 *
 * What:       per sample n of `count` (32 core A, 16 core B), with D, A, B,
 *             D_other and the noise taken as int16-valued floats (no scale):
 *             t1 = TOR1: y = cubic-tube(D x tgS) (tgS = tGain / 32768; x' =
 *             clamp(x, +-1.5), y = x' - (4/27) x'^3 + tTube x'^2, C2),
 *             t1 = tw1 y + tw0 D (tw1 = lv1 tWet, tw0 = lv1 (1 - tWet) /
 *             32768); t2 = lv2 cubic(eA A + eN noise) (eA = tGain2 exc
 *             (1 - nse) / 32768, eN = tGain2 exc nse / 32768); w = the band
 *             (S105 P1 A4, below); ring[w] = SSAT16(grq (w + xfbS D_other +
 *             fbq D)) (grq =
 *             32768 gr, xfbS = xfb / 32768, fbq = fb / 32768);
 *             o = t1 (o0 + o1 B), o0 / o1 the core's output gains (cA0 / cA1
 *             or cB0 / cB1, KatranVoice.h: the ring crossfade, the VCA and
 *             the int16 output scale together);
 *             core A: buf[n] = SSAT16(o);
 *             core B: right[2n] = SSAT16((hPrev + o) / 2), right[2n + 1] =
 *             SSAT16(o), hPrev = o (the 2x linear interpolation to the full
 *             rate, half a full-rate sample of delay).
 *             buf and right then hold core A's and core B's blocks; the
 *             stereo matrix (kat_outRender()) places them.
 *             The other core's delay output: core A reads core B's 16-sample
 *             block held (blkD[1][n >> 1]); core B reads core A's decimated
 *             (blkD[0][2n]). OSC B is full rate: core B reads blkB[2n].
 *             Core B's ramps step twice as far per sample, so both cores
 *             reach the block's end values; its band coefficients come from
 *             kat_bandControl() at fs / 2 (KAT_BAND_ARG_H) with a 16-sample
 *             ramp.
 *             S105 P1 A4: the band: xb = mk (t1 + t2) + r sL[n - 1] (the
 *             resonance: the band's last output fed back; r = 0 in the wide
 *             half of the width); sH += gH (xb - sH), hp = xb - sH (the
 *             high-pass corner); sL += gL (hp - sL) (the low-pass corner,
 *             the output). gH, gL ramp per sample to the block's targets
 *             (kat_bandControl()). Both one-poles are F2's impulse-invariant
 *             form; core B's coefficients are computed at its half rate. It
 *             replaced the F1 TPT SVF (its three ramps, its mode mix) and
 *             F2: est. 7 to 9 fewer instructions a sample on core A, half
 *             of that on core B, and five fewer live registers.
 *             S105 P1 A5 (drive, the D wrappers only): o is soft-clipped
 *             before its store, c = clamp(o, +-1.5 x 32768), o = c (drvA -
 *             drvB c^2): the cubic (4/27) with the make-up, in int16 units;
 *             the input gain is already in o0 / o1 (kat_outGains()). This is
 *             the drive ahead of the tone filter (F3, after the matrix). In
 *             the core loop it costs 5 a sample on core A and 5 per
 *             half-rate sample on core B (2.5 an output sample), against 10
 *             for a clip on L and R after the matrix. At drv 0 the plain
 *             wrappers run, so drv 0 is bit-identical to no drive.
 * Why:        S103 P2 (your decision): core B at half rate keeps two
 *             independent loops for about half the second core's cost (its
 *             loop band stops at 11 kHz). The two cores are separate noinline
 *             functions with constant c and half.
 *             S103 P4 (scale folding, S103 P2 §6 S1; your instruction to get
 *             Katran 5 % or more under the Basic share): every int16 load used
 *             to be converted and then multiplied by 1/32768, the exciter took
 *             exc, (1 - nse) and tGain2 per sample, the ring crossfade
 *             computed (1 - rk) and rk x bLvl x B, core A added g2 x t1, and
 *             every store multiplied by 32767 or 32768. Those factors are
 *             per block, so they are folded into eight per-block gains here
 *             and into the four output gains (two ramped per core), and the
 *             loop keeps the same arithmetic in fewer multiplies. The same
 *             ramps as P2 (seven a core). The B LSB (OSC B's wrap flag) is no
 *             longer masked off: it is one LSB of the modulator, -90 dB.
 *             S109 (the loop polarity): the ring-write gain is the signed grQ
 *             / grQStep (Katran_calcVoiceAsync()), 32,768 x gr x the sign,
 *             ramping from the previous block's sign to this block's. At pol
 *             + they are 32,768 x gr and 32,768 x grStep exactly (rs is a
 *             power of 2), so the loop is today's bit for bit.
 * Inputs:     v, c (0 core A, 1 core B), out (buf for A, right for B), half
 *             (0 / 1, compile-time per wrapper), drive (S105 P1 A5).
 */
static inline __attribute__((always_inline)) void kat_coreBody(KatranVoice *v, const uint32_t c,
                                                               int16_t *out, const uint32_t half,
                                                               const uint32_t drive)
{
	const uint32_t count = half ? KAT_HALF_N : OUTPUT_DMA_SIZE;
	const float rs = half ? 2.0f : 1.0f;
	const uint32_t other = c ^ 1u;
	int16_t *const ring = v->ring[c];
	const int16_t *const dSelf = v->blkD[c];
	const int16_t *const dOther = v->blkD[other];
	const int16_t *const blkA = v->blkA;
	const int16_t *const blkB = v->blkB;
	/* the folded per-block gains (see What) */
	const float tgS = v->tGain * KAT_INV_32768;
	const float tube = v->tTube;
	const float tw1 = KAT_TOR_LV1 * v->tWet;
	const float tw0 = KAT_TOR_LV1 * (1.0f - v->tWet) * KAT_INV_32768;
	const float eG = v->tGain2 * v->tExc * KAT_INV_32768;
	const float eA = eG * (1.0f - v->tNse);
	const float eN = eG * v->tNse;
	const float xfbS = v->xfb * KAT_INV_32768;
	const float grS = rs * v->grQStep;
	const float fbS = rs * KAT_INV_32768 * v->fbStep;
	const float o0S = rs * (half ? v->cB0Step : v->cA0Step);
	const float o1S = rs * (half ? v->cB1Step : v->cA1Step);
	/* S105 P1 A5: the output drive's cubic (dead when drive is 0) */
	const float dA = v->drvA, dB = v->drvB;
	KatBand *const bd = &v->band[c];
	const float rres = bd->r, mk = bd->mk;
	const float dgH = bd->dgH, dgL = bd->dgL;
	float gr = v->grQ;
	float fb = KAT_INV_32768 * v->fb;
	float o0 = half ? v->cB0 : v->cA0;
	float o1 = half ? v->cB1 : v->cA1;
	float gH = bd->gH, gL = bd->gL;
	float sH = bd->sH, sL = bd->sL;
	float hPrev = v->hPrev;
	uint32_t w = v->w[c];
	uint32_t n;

	for (n = 0u; n < count; n++) {
		const uint32_t bi = half ? (n << 1) : n;
		const uint32_t oi = half ? (n << 1) : (n >> 1);
		const float D = (float)dSelf[n];
		const float A = (float)blkA[n];
		const float Bv = (float)blkB[bi];
		const float Do = (float)dOther[oi];
		const float nz = (float)kat_rngRead();
		const float y = kat_tube(D * tgS, tube);
		const float t1 = tw1 * y + tw0 * D;
		const float t2 = KAT_TOR_LV2 * kat_cubic(eA * A + eN * nz);
		const float xin = t1 + t2;
		const float xb = mk * xin + rres * sL;
		float hp, o, wr;

		sH += gH * (xb - sH);
		hp = xb - sH;
		sL += gL * (hp - sL);
		wr = gr * (sL + xfbS * Do + fb * D);
		ring[w & KAT_RING_MASK] = kat_sat16f(wr);
		o = t1 * (o0 + o1 * Bv);
		if (drive) {
			const float c = fminf(fmaxf(o, -KAT_DRV_CLIP), KAT_DRV_CLIP);

			o = c * (dA - dB * c * c);
		}
		if (half) {
			out[n << 1] = kat_sat16f(0.5f * (hPrev + o));
			out[(n << 1) + 1u] = kat_sat16f(o);
			hPrev = o;
		} else {
			out[n] = kat_sat16f(o);
		}
		w++;
		gr += grS;
		fb += fbS;
		o0 += o0S;
		o1 += o1S;
		gH += dgH;
		gL += dgL;
	}
	v->w[c] = w & KAT_RING_MASK;
	bd->sH = sH;
	bd->sL = sL;
	/*
	 * The ramped coefficients' end values (S105 P1 review R-2 follow-up):
	 * the next block's control starts its ramp here (kat_bandControl()), so
	 * it no longer re-derives g + count x dg (two loads, two multiply-adds
	 * and two stores a core) and the start is exactly where this ramp
	 * ended. Two stores here in their place.
	 */
	bd->gH = gH;
	bd->gL = gL;
	if (half)
		v->hPrev = hPrev;
}

/* Core A (full rate, into buf) and core B (half rate, into right[]): one
 * noinline function each (katran_cpu.py counts them by name). S103 P4: named
 * for the core (formerly kat_coreRenderL / kat_coreRenderH). */
static __attribute__((noinline)) void kat_coreRenderA(KatranVoice *v, int16_t *out)
{
	kat_coreBody(v, 0u, out, 0u, 0u);
}

static __attribute__((noinline)) void kat_coreRenderB(KatranVoice *v)
{
	kat_coreBody(v, 1u, v->right, 1u, 0u);
}

/* S105 P1 A5: the same cores with the output drive's cubic before the store
 * (the equal-cost choice per block; katran_cpu.py counts the dearer). */
static __attribute__((noinline)) void kat_coreRenderAD(KatranVoice *v, int16_t *out)
{
	kat_coreBody(v, 0u, out, 0u, 1u);
}

static __attribute__((noinline)) void kat_coreRenderBD(KatranVoice *v)
{
	kat_coreBody(v, 1u, v->right, 1u, 1u);
}

/*
 * The stereo matrix's gains for this block (S103 P4; S103 P5: wid bipolar,
 * the no-collapse form; S103_P5_KATRAN_TWEAKS.md).
 *
 * What:       core A's pan p = -cos(2 pi rotPh) (rotPh 0: p = -1, core A
 *             left); the equal-power pair gL = sqrt((1 - p) / 2),
 *             gR = sqrt((1 + p) / 2). Two base rows (L, R from a, b):
 *               L0 = gL a + gR b,  R0 = k gR a + r1 b,
 *               r1 = sqrt(1 - k^2 gR^2)  (= gL at k = +-1).
 *             r1 keeps R0's power at 1 for every k: a plain gL there would
 *             leave R silent half-way through the blend at rotPh 0.5 (k 0,
 *             gL 0), where -a and +a cancel.
 *             k = -1 is the no-collapse form: the rows are orthogonal and of
 *             equal norm (a rotation of the pair), so L and R stay
 *             decorrelated at every phase and the image never narrows as
 *             the cores cross; at rotPh 0.5 it is L = b, R = -a (core A on
 *             the right, its polarity inverted, which alone is inaudible).
 *             k = +1 is the S103 P4 pan law (both rows the same pair
 *             swapped): the cores pass through the centre (the collapse).
 *             Then the M/S width w: L = m + w s, R = m - w s on (L0, R0).
 *             wid, bipolar (stored 63 = display 0; d = display -63..+64):
 *               d  +1..+64   k = -1, w = 1 + d / 64 (to 2): wider, no
 *                            collapse (P4's 64..127 on the no-collapse form);
 *               d   0        k = -1, w = 1: full spread, no collapse;
 *               d  -1..-12   k = -1 + 2 (-d) / 12, w = 1: blends to the
 *                            collapsing law, reached at -12;
 *               d -13..-63   k = +1, w = (63 + d) / 51: full spread with the
 *                            collapse at -12, narrowing to mono at -63 (the
 *                            P4 law, w 1 .. 0).
 *             Times g = CE1's gain (1 - d_f + d_f x CE1) x KAT_OUT_NORM x
 *             32767 / 32768 (int16 in, int16 out), d_f = (chs / 127)^2 (S105
 *             P1 A3: the fast envelope comes in more at higher depths).
 *             m[0..3]: L from a, L from b, R from a, R from b.
 *             rotPh 0 is L = core A, R = core B for every wid >= -12 and
 *             every k (gR = 0): the P2 output.
 * Why:        S103 P4 (your request): the cores sound different, so they
 *             turn round the field instead of owning L and R. S103 P5 (your
 *             request): the default spread must not collapse; the
 *             collapsing law stays reachable at -12, and below it the
 *             narrowing to mono.
 * Cost:       per block: one sine_table read, three VSQRT; per sample: the
 *             4-coefficient matrix (kat_outRender()).
 */
static void kat_stereoTargets(const KatranVoice *v, float m[4])
{
	/* sine_table holds -cos (sine_table[0] = -32,767, [512] = +32,766), so
	 * the read itself is p = -cos(2 pi rotPh). Scaled by 1 / 32,766 so both
	 * ends reach +-1 (the clamps below take the -1.00003): a hard pan is
	 * exact, with no -48 dB leak into the other side. */
	const uint32_t idx = (uint32_t)(v->rotPh * 1024.0f) & 0x3FFu;
	const float p = (float)sine_table[idx] * (1.0f / 32766.0f);
	const float gL = sqrtf(kat_clamp01(0.5f * (1.0f - p)));
	const float gR = sqrtf(kat_clamp01(0.5f * (1.0f + p)));
	const int32_t d = (int32_t)(v->width & 127u) - 63;
	const float x = (float)(v->chaos & 127u) * (1.0f / 127.0f);
	const float df = x * x;
	const float g = (1.0f - df + df * v->ce[0].level)
	              * KAT_OUT_NORM * (KAT_OUT_SCALE * KAT_INV_32768);
	float k, w, hp, hm, r1;

	if (d >= 0) {
		k = -1.0f;
		w = 1.0f + (float)d * (1.0f / 64.0f);
	} else if (d >= -KAT_WID_BLEND) {
		k = -1.0f + (float)(-d) * (2.0f / (float)KAT_WID_BLEND);
		w = 1.0f;
	} else {
		k = 1.0f;
		w = (float)(63 + d) * (1.0f / (float)(63 - KAT_WID_BLEND));
	}
	r1 = sqrtf(kat_clamp01(1.0f - k * k * gR * gR));
	hp = 0.5f * (1.0f + w) * g;
	hm = 0.5f * (1.0f - w) * g;
	m[0] = hp * gL + hm * k * gR;
	m[1] = hp * gR + hm * r1;
	m[2] = hm * gL + hp * k * gR;
	m[3] = hm * gR + hp * r1;
}

/*
 * The rotation's block and the matrix ramp (S103 P4).
 *
 * What:       rot 0: the phase holds. rot 1..127: rate = 0.01 Hz x
 *             2^((rot - 1) / 126 x log2(400) + rotJit), rotPh += rate x 32 /
 *             fs; at each new turn rotJit = chs' x KAT_ROT_JIT x r (r uniform
 *             +-1, the voice's xorshift), so a high chaos makes every turn a
 *             little faster or slower. Then the matrix targets
 *             (kat_stereoTargets()) and the per-sample steps from the gains
 *             now (the last block's end).
 * Why:        free-running like the chaos envelopes: no trigger, transport or
 *             kick resets it.
 */
static void kat_stereoControl(KatranVoice *v)
{
	const uint8_t rot = (uint8_t)(v->rotate & 127u);
	float m[4];
	uint32_t i;

	if (rot) {
		const float rate = KAT_ROT_HZ_MIN
		    * alk_exp2f((float)(rot - 1u) * (KAT_ROT_LOG2_SPAN / 126.0f) + v->rotJit);

		v->rotPh += rate * ((float)OUTPUT_DMA_SIZE / REAL_FS);
		if (v->rotPh >= 1.0f) {
			const float chs = (float)(v->chaos & 127u) * (1.0f / 127.0f);

			v->rotPh -= floorf(v->rotPh);
			v->rotJit = chs * KAT_ROT_JIT * kat_rngBipolar(&v->rng);
		}
	}
	kat_stereoTargets(v, m);
	for (i = 0u; i < 4u; i++)
		v->mxStep[i] = (m[i] - v->mx[i]) * (1.0f / (float)OUTPUT_DMA_SIZE);
}

/*
 * The output stage, in place on buf and right (S103 P1, P§4 L5; S103 P4:
 * the stereo matrix; S105 P1 A5: F3 after it).
 *
 * What:       per sample: a = core A (buf), b = core B (right), as
 *             int16-valued floats; L = m0 a + m1 b, R = m2 a + m3 b with the
 *             four gains ramped (mx[], kat_stereoControl()); then F3 on L and
 *             R with the shared ramped coefficient (f3.ic1 L's state, ic2
 *             R's): the one-pole LP / HP tilt (ton, PM63; 63 = a 1.0, an
 *             exact pass); SSAT16 stores, L into buf, R into right.
 * Why:        S105 P1 A5 (your point P4): F3 is the last stage before the
 *             mixer and stays bipolar. Moving it after the rotation costs
 *             nothing (the same two one-poles), and the drive (in the core
 *             loops) is ahead of it. S103 P4: one 2x2 gain carries the
 *             rotation, the width, CE1 and the output scale.
 */
static __attribute__((noinline)) void kat_outRender(KatranVoice *v, int16_t *outL)
{
	KatSvf *const f3 = &v->f3;
	const float hp = (f3->mL < 0.0f) ? 1.0f : 0.0f;
	const float da = f3->da1;
	const float s0 = v->mxStep[0], s1 = v->mxStep[1];
	const float s2 = v->mxStep[2], s3 = v->mxStep[3];
	float a = f3->a1;
	float zl = f3->ic1, zr = f3->ic2;
	float m0 = v->mx[0], m1 = v->mx[1], m2 = v->mx[2], m3 = v->mx[3];
	uint32_t n;

	for (n = 0u; n < OUTPUT_DMA_SIZE; n++) {
		const float inA = (float)outL[n];
		const float inB = (float)v->right[n];
		const float l = m0 * inA + m1 * inB;
		const float rr = m2 * inA + m3 * inB;
		float yl, yr;

		zl += a * (l - zl);
		zr += a * (rr - zr);
		yl = zl + hp * (l - 2.0f * zl);
		yr = zr + hp * (rr - 2.0f * zr);
		outL[n] = kat_sat16f(yl);
		v->right[n] = kat_sat16f(yr);
		m0 += s0;
		m1 += s1;
		m2 += s2;
		m3 += s3;
		a += da;
	}
	v->f3.ic1 = zl;
	v->f3.ic2 = zr;
	v->mx[0] = m0;
	v->mx[1] = m1;
	v->mx[2] = m2;
	v->mx[3] = m3;
}

/*
 * The guard's peak on every 8th sample of one read block (S103 P1, P§3.4
 * item 3): a fast attack to min(1, 0.7 / peak), released by 1 % a block.
 *
 * S103 P2: `count` is the block's valid length: 32 for OSC B and core A's
 * OSC A, 16 for core B's (half-rate) OSC A. blkA is shared by the two
 * copies, so after core B's 16-sample render, samples 16..31 still hold
 * core A's copy; reading them would let core A's level set core B's guard.
 */
static __attribute__((noinline)) void kat_guardUpdate(KatranVoice *v, const uint32_t c,
                                                      const int16_t *blk, const uint32_t count)
{
	int32_t peak = 0;
	uint32_t i;

	for (i = 0u; i < count; i += 8u) {
		const int32_t x = (c < 2u) ? (int32_t)blk[i] : (int32_t)(blk[i] & (int16_t)0xFFFE);
		const int32_t a = (x < 0) ? -x : x;

		if (a > peak)
			peak = a;
	}
	if (peak > 0) {
		float tgt = 0.7f * 32768.0f / (float)peak;

		tgt = fminf(tgt, 1.0f);
		if (tgt < v->guard[c])
			v->guard[c] = tgt;
		else
			v->guard[c] = fminf(1.0f, v->guard[c] * 1.01f);
	}
}

/*
 * The two cores' output gains for one set of targets (S103 P4; S105 P1 A5).
 *
 * What:       the ring as a crossfade per core, b = the core's ring depth
 *             (ringDepth / 127, or 0 for a core in FM, A6), and the VCA
 *             gains g1 (core B, AMP1) and g2 (core A, AMP2):
 *               cA0 = (1 - bA + g2) 32767 G,  cA1 = bA 32767 / 32768 G;
 *               cB0 = (1 - bB)(1 + g1) 32767 G, cB1 = bB (1 + g1) 32767 / 32768 G;
 *             G = the output drive's input gain (katOutDriveGain[drv]; 1.0
 *             at drv 0, so the no-drive path is unchanged).
 * Why:        S105 P1 finding F-3: the S103 P1 law switched the ring on
 *             (rk = 1) for any lvB above 0, so lvB 1 removed the dry signal
 *             and left a 1/127 ring: a level cliff, and core B near silence.
 *             The crossfade keeps the ends (b 0 = today's lvB 0, b 1 =
 *             today's lvB 127, the same gains) and has no cliff between.
 *             Folding G here keeps the per-sample cost of the drive to the
 *             clip itself (kat_coreBody()).
 */
static void kat_outGains(const KatranVoice *v, const float g1, const float g2,
                         const float bA, const float bB, const float G, float o[4])
{
	const float dS = KAT_OUT_SCALE * KAT_INV_32768;

	(void)v;
	o[0] = (1.0f - bA + g2) * KAT_OUT_SCALE * G;
	o[1] = bA * dS * G;
	o[2] = (1.0f - bB) * (1.0f + g1) * KAT_OUT_SCALE * G;
	o[3] = bB * (1.0f + g1) * dS * G;
}

void Katran_initVoice(KatranVoice *voice, const uint8_t slot,
                      int16_t *ringA, int16_t *ringB)
{
	float og[4];
	const uint8_t wave = 2u;  /* init.kat: Rec (Osc 1) */
	uint32_t i;
	uint32_t rng;

	if (!voice)
		return;
	memset(voice, 0, sizeof(*voice));
	voice->slot = slot;
	/* S103 P4: core A's ring, core B's ring (they were ringL / ringR) */
	voice->ring[0] = ringA;
	voice->ring[1] = ringB;
	if (ringA)
		memset(ringA, 0, KAT_RING * sizeof(ringA[0]));
	if (ringB)
		memset(ringB, 0, KAT_RING * sizeof(ringB[0]));
	fxbuf_arenaView(&voice->arena, &voice->arenaN);

	/* the pitch anchor: typ pwm, Rec, coa 36 (32'), fin 63 */
	voice->osc.oscType = OSC_TYPE_PWM;
	voice->osc.waveform = wave;
	voice->osc.position = 46u;
	voice->osc.pitchMod = 1.0f;
	voice->osc.modNodeValue = 1.0f;
	voice->osc.midiFreq = (uint16_t)((36u << 8) | 63u);
	voice->osc.baseNote = MIDI_DEFAULT_TRIGGER_NOTE;
	voice->osc.sampleCacheLooped = KAT_BIND_NONE;
	voice->osc.sampleCacheSize = 1u;
	voice->osc.sampleCacheData = 0;
	voice->aBuf = 0u;
	voice->bOscType = OSC_TYPE_PWM;
	voice->bBindTag = KAT_BIND_NONE;
	voice->bBindFrames = 1u;
	voice->bBindData = 0;
	lfo_init(&voice->lfo);

	/* the rows of SD_CARD/Instrument/Katran/init.kat (P§11; S105 P1: the
	 * Osc 2 type and wave, the four chaos rows, the band, the ring rows and
	 * the drive; make_init_kat.py INIT holds the same bytes) */
	voice->spreadA = 0u;
	voice->bType = KAT_TYPE_PWM;
	voice->bWave = 2u;
	voice->damp_ = 40u;
	voice->run = 127u;
	voice->kick = 40u;
	voice->chaosCycle = 37u;
	voice->chaosSkew = 63u;
	voice->chaosImod = 20u;
	voice->chaos = 40u;
	voice->plfoRate = 74u;
	voice->plfoMod = 57u;
	voice->plfoLevel = 51u;
	voice->vca = 63u;
	voice->bCoarse = 48u;
	voice->bFine = 64u;
	voice->bPos = 60u;
	voice->ringDepth = 127u;
	voice->ringMode = KAT_RM_RING;
	voice->ringSideband = 0u;
	voice->outDrive = 0u;
	voice->levelA = 50u;
	voice->noise = 0u;
	voice->sync = 60u;
	voice->drive = 56u;
	voice->wet = 57u;
	voice->time = 74u;
	voice->feedback = 61u;
	voice->drift_ = 0u;
	voice->track = 0u;
	voice->fltCut = 26u;
	voice->fltWidth = 127u;
	voice->fltOffset = 63u;
	voice->outCut = 63u;
	voice->spread = 63u;
	/* S103 P5: wid is bipolar, stored 63 = 0: full spread, no collapse */
	voice->width = 63u;
	voice->pan = 63u;
	/* S103 P4: kat_rotate 34, one turn in about 21 s (KAT_ROT_HZ_MIN law) */
	voice->rotate = 34u;
	/* S109: the pitch lands until the first trigger (pitchJump 1) and the
	 * slew is instant (kat_slew 0; the row byte is init.kat's). */
	voice->slew = 0u;
	voice->pitchJump = 1u;
	voice->pitchCur = 0.0f;
	/* S109: no core in SRR (the ring mode is init.kat's rng). */
	voice->srrMask = 0u;
	voice->srrQ[0] = voice->srrQ[1] = 0u;
	/* S109: pol +, the signed write gain at rest (gr 0). */
	voice->polarity = KAT_POL_POS;
	voice->polNow = 1.0f;
	voice->grQ = 0.0f;
	voice->grQStep = 0.0f;
	voice->vol = 100.0f / 127.0f;
	voice->note = MIDI_DEFAULT_TRIGGER_NOTE;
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
	 *             (Katran_requestFade()); an Instrument load cuts it (it has no fade).
	 *             run 0..126 behaves as after a transport start: armed, gr 0,
	 *             a kick still needed.
	 * Affiliates: kat_runControl(); KA-SOFT (tools/dsp_test/modules/katran.c).
	 */
	voice->wasRunning = 0u;
	voice->armed = 0u;          /* silent until a kick or a start (Q3) */
	voice->fadeReq = 0u;
	voice->stopDecay = 0u;
	voice->rearm = 0u;
	voice->silentBlocks = 0u;
	voice->driftTick = 0u;
	voice->kE = 0.0f;
	voice->kickSwell = 0.0f;
	voice->gr = 0.0f;
	voice->grStep = 0.0f;
	voice->ringPrev = 0.0f;
	voice->plfoJit = 0.0f;
	voice->dampK = katDampK[voice->damp_ & 127u];
	voice->guard[0] = voice->guard[1] = voice->guard[2] = 1.0f;
	voice->dcX[0] = voice->dcX[1] = voice->dcX[2] = 0.0f;
	voice->damp[0] = voice->damp[1] = voice->damp[2] = 0.0f;
	voice->tGain = katDriveGain[voice->drive & 127u];
	voice->tGain2 = voice->tGain;
	voice->tTube = 0.25f * (float)(voice->drive & 127u) * (1.0f / 127.0f);
	voice->tWet = (float)(voice->wet & 127u) * (1.0f / 127.0f);
	voice->tExc = (float)(voice->levelA & 127u) * (1.0f / 127.0f);
	voice->tNse = (float)(voice->noise & 127u) * (1.0f / 127.0f);
	voice->xfb = (voice->spread < 63u)
	    ? KAT_XFB_MAX * (float)(63u - voice->spread) * (1.0f / 63.0f) : 0.0f;
	voice->fb = (float)(voice->feedback & 127u) * (1.0f / 127.0f) * KAT_FB_CLAMP;
	voice->fbStep = 0.0f;
	/* S103 P4 / S105 P1 A5: the output gains start at the P2 values (the ring
	 * crossfade from ringDepth, the VCA gains 0; the first control ramps them),
	 * the output drive at its row (drv 0: x1 and the plain cubic) */
	kat_outGains(voice, 0.0f, 0.0f,
	             (float)(voice->ringDepth & 127u) * (1.0f / 127.0f),
	             (float)(voice->ringDepth & 127u) * (1.0f / 127.0f),
	             katOutDriveGain[voice->outDrive & 127u], og);
	voice->drvA = katOutDriveMakeup[voice->outDrive & 127u];
	voice->drvB = voice->drvA * KAT_CUBIC * KAT_INV_32768 * KAT_INV_32768;
	voice->cA0 = og[0];
	voice->cA1 = og[1];
	voice->cB0 = og[2];
	voice->cB1 = og[3];
	voice->cA0Step = voice->cA1Step = voice->cB0Step = voice->cB1Step = 0.0f;
	/* S103 P2: core B's delay time is in half-rate samples (the same comb
	 * pitch as core A's; kat_delayControl()), and its interpolation state
	 * starts at silence */
	voice->tNow[0] = katTimeSamples[voice->time & 127u];
	voice->tNow[1] = 0.5f * katTimeSamples[voice->time & 127u];
	voice->tStep[0] = voice->tStep[1] = 0.0f;
	voice->drift[0] = voice->drift[1] = 0.0f;
	voice->driftTgt[0] = voice->driftTgt[1] = 0.0f;
	voice->w[0] = voice->w[1] = 0u;
	voice->syncPrev[0] = voice->syncPrev[1] = -1;
	voice->hPrev = 0.0f;

	/* S105 P1 A4: the band per core, at rest on its targets (core A at the
	 * full rate, core B at half rate: its 8.1 kHz ceiling, KAT_CUT_ST_MAX_H) */
	{
		const float t0 = katTimeSamples[voice->time & 127u];
		const float ls = 12.0f * alk_log2f(REAL_FS / t0) - 51.8f;
		const float lsp[2] = { ls, ls };
		float hT[2], lT[2], rr, mk;

		kat_bandTargets(voice, lsp, 0.0f, hT, lT, &rr, &mk);
		kat_bandInit(&voice->band[0], hT[0], lT[0], rr, mk, KAT_BAND_ARG, KAT_CUT_ST_MAX);
		kat_bandInit(&voice->band[1], hT[1], lT[1], rr, mk, KAT_BAND_ARG_H, KAT_CUT_ST_MAX_H);
	}
	/* L1 (the CPU ladder): F3 is a one-pole LP/HP tilt, one coefficient set
	 * for both sides; a = 1 (open) at out_cut 63 */
	memset(&voice->f3, 0, sizeof(voice->f3));
	voice->f3.cutSt = KAT_CUT_ST_MAX;
	voice->f3.a1 = 1.0f;
	voice->f3.mL = 1.0f;

	/* the rows the loops read before the first control */
	voice->rowA[0] = voice->rowANext[0] = sawTable[1];
	voice->rowA[1] = voice->rowANext[1] = sawTable[1];
	voice->rowB = voice->rowBNext = sawTable[1];
	for (i = 0u; i < 3u; i++) {
		voice->pwPos[i] = (uint8_t)((i == 2u) ? voice->bPos : voice->osc.position);
		voice->pwPos0[i] = voice->pwPos[i];
		voice->pwD[i] = oscPwmDRec[voice->pwPos[i] & 127u];
		voice->pwD0[i] = voice->pwD[i];
	}

	/* free-running phases and the per-voice draws, salted by the slot */
	rng = kat_rngSeed(((uint32_t)slot << 24) ^ (uint32_t)(uintptr_t)voice);
	voice->rng = rng ? rng : 0x9E3779B9u;
	voice->phA[0] = kat_rngNext(&voice->rng);
	voice->phA[1] = kat_rngNext(&voice->rng);
	voice->phB = kat_rngNext(&voice->rng);
	voice->incA[0] = 0u;
	voice->incA[1] = 0u;
	voice->incB = 0u;
	voice->lfoPh = (float)(kat_rngNext(&voice->rng) >> 8) * (1.0f / 16777216.0f);
	voice->tickE = 0u;
	voice->tickBlocks = 0u;
	voice->cv = 0.0f;
	voice->skPh = 0.0f;
	kat_ceStart(voice, 0u);
	kat_ceStart(voice, 1u);
	voice->ce[0].level = voice->ce[0].peak;   /* the two never start aligned */
	voice->ce[0].stage = 1u;
	voice->ce[1].level = 0.0f;
	voice->ce[1].stage = 0u;
	/* S103 P4: the rotation starts with core A on the left (rotPh 0) and the
	 * matrix at rest on its targets (CE1's gain included) */
	voice->rotPh = 0.0f;
	voice->rotJit = 0.0f;
	kat_stereoTargets(voice, voice->mx);
	for (i = 0u; i < 4u; i++)
		voice->mxStep[i] = 0.0f;
	voice->tGain = katDriveGain[voice->drive & 127u];
}

/*
 * The block's control (S103 P1). Contract: KatranVoice.h.
 *
 * What:       in order: the transport edges and kat_runControl(); S109: then
 *             the signed ring-write gain (grQ, the loop polarity);
 *             kat_kickControl(); kat_plfoStep(); kat_ceStep() x2;
 *             the wtb bind checks (Osc 1's, and Osc 2's own, S105 P1 A8);
 *             kat_oscControl(); kat_ringControl() (S105 P1 A6: bOut and the
 *             PM depth); kat_delayControl(); the band per core (S105 P1 A4:
 *             kat_bandTargets() then kat_bandControl(); its corners move
 *             with the patch LFO cv x lfl x 12, the slow chaos envelope
 *             48 d_s (L_s - 0.5) (S105 P1 A3: d_s = x (2 - x), x = chs / 127;
 *             this term is CE2's, which the S103 P1 code applied as a fixed
 *             offset), the loop pitch at narrow widths and ofs); F3: the
 *             one-pole LP / HP tilt for c = (cut - 63) / 63: c < 0 LP at
 *             115.7 + c x 77 semitones, c > 0 HP at c x 80 semitones, c = 0 LP
 *             fully open; + 24 d_s (L_s - 0.5) (it runs after the matrix);
 *             the loop distortion: tGain =
 *             katDriveGain[drv], tTube = 0.25 drv' + 0.15 cv x lfl', tWet =
 *             wet', tGain2 = tGain; the feedback target fb = min(fbk' x 0.95 +
 *             0.2 x inv x lfl' + swell, KAT_FB_CLAMP) with xfb from spr below
 *             63, the sum clamped at 1.1; the VCA targets g1 (core B, AMP1)
 *             = min(1, 0.67 (1 + v)) x clamp(0.42 + cv, 0, 1), g2 (core A,
 *             AMP2) = min(1, 0.38 (1 - v)) x clamp(0.42 + inv, 0, 1), v =
 *             (vca - 63) / 63, folded with the ring crossfade into the four
 *             output gains (kat_outGains(), S103 P4); the stereo matrix and
 *             the rotation (kat_stereoControl(), S103 P4: CE1's gain and the
 *             width are in it); the arena damp coefficient katDampK[dmp].
 *             Every gain gets now/step for the per-sample ramp.
 * Why:        every per-sample loop reads only ramps and coefficients; all
 *             laws are per block (constant CPU: no branch here changes what
 *             the loops cost).
 */
void Katran_calcVoiceAsync(KatranVoice *voice)
{
	OscInfo *const osc = &voice->osc;
	const uint8_t isWtbA = (uint8_t)(osc->oscType == OSC_TYPE_WTB);
	const float lfl = (float)(voice->plfoLevel & 127u) * (1.0f / 127.0f);
	const float inv = -voice->cv;
	const float cx = (float)(voice->chaos & 127u) * (1.0f / 127.0f);
	const float dS = cx * (2.0f - cx);
	const float ceS = dS * (voice->ce[1].level - 0.5f);
	const float vcaN = ((float)(voice->vca & 127u) - 63.0f) * (1.0f / 63.0f);
	float loopSt[2];
	float bOut[2];
	float fbT, g1T, g2T;
	float og[4];
	uint32_t c;

	kat_runControl(voice);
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
	 *             per-sample work and no click, so pol is automatable.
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
	kat_kickControl(voice);
	kat_plfoStep(voice);
	kat_ceStep(voice, 0u);
	kat_ceStep(voice, 1u);
	if (isWtbA && kat_wtbKeyChanged(osc))
		kat_wtbBind(voice);
	/* S105 P1 A8: Osc 2's own wave list (clamped) and wavetable bind */
	{
		const uint8_t bt = (uint8_t)(voice->bType & 127u);
		uint8_t cnt;

		if (bt == KAT_TYPE_BUF)
			cnt = 0u;
		else if (voice->bOscType == OSC_TYPE_WTB)
			cnt = sampleMemory_getNumWavetables();
		else if (voice->bOscType == OSC_TYPE_PWM)
			cnt = (uint8_t)OSC_PWM_WAVE_COUNT;
		else
			cnt = 4u;
		if (cnt && (voice->bWave & 127u) >= cnt)
			voice->bWave = (uint8_t)(cnt - 1u);
		if (bt != KAT_TYPE_BUF && voice->bOscType == OSC_TYPE_WTB &&
		    kat_wtbKeyChangedB(voice))
			kat_wtbBindB(voice);
	}
	kat_oscControl(voice);
	/* S105 P1 A6: Osc 2's action first (the delay clamp needs the PM depth) */
	kat_ringControl(voice, bOut);
	kat_delayControl(voice, loopSt);

	{
		float hT[2], lT[2], rr, mk;

		/* S105 P1 A4: both cores' corners in one call (review R-2 follow-up:
		 * the shared part once a block) */
		kat_bandTargets(voice, loopSt, voice->cv * lfl * 12.0f + KAT_CE_BAND_ST * ceS,
		                hT, lT, &rr, &mk);
		for (c = 0u; c < 2u; c++) {
			/* core A at the full rate (32-sample ramp), core B at half rate
			 * (KAT_BAND_ARG_H, its 8.1 kHz ceiling, a 16-sample ramp) */
			kat_bandControl(&voice->band[c], hT[c], lT[c], rr, mk,
			                (c == 0u) ? KAT_BAND_ARG : KAT_BAND_ARG_H,
			                (c == 0u) ? KAT_CUT_ST_MAX : KAT_CUT_ST_MAX_H,
			                (c == 0u) ? OUTPUT_DMA_SIZE : KAT_HALF_N);
		}
	}
	{
		const float cf = ((float)(voice->outCut & 127u) - 63.0f) * (1.0f / 63.0f);
		float st;
		float g, a;
		uint8_t open = 0u;

		if (cf < 0.0f) {
			st = KAT_CUT_ST_MAX + cf * 77.0f;
			voice->f3.mL = 1.0f;    /* LP */
		} else if (cf > 0.0f) {
			st = cf * 80.0f;
			voice->f3.mL = -1.0f;   /* HP */
		} else {
			st = KAT_CUT_ST_MAX;
			voice->f3.mL = 1.0f;    /* open: a = 1 passes exactly */
			open = 1u;
		}
		st += KAT_CE_F3_ST * ceS;
		st = fminf(fmaxf(st, 0.0f), KAT_CUT_ST_MAX);
		voice->f3.cutSt += KAT_SLEW * (st - voice->f3.cutSt);
		g = kat_tanf(KAT_CUT_BASE_HZ * alk_exp2f(voice->f3.cutSt * (1.0f / 12.0f))
		             * KAT_PI_OVER_FS);
		a = open ? 1.0f : g / (1.0f + g);
		voice->f3.a1 += (float)OUTPUT_DMA_SIZE * voice->f3.da1;
		voice->f3.da1 = (a - voice->f3.a1) * (1.0f / (float)OUTPUT_DMA_SIZE);
	}

	voice->tGain = katDriveGain[voice->drive & 127u];
	voice->tGain2 = voice->tGain;
	voice->tTube = 0.25f * (float)(voice->drive & 127u) * (1.0f / 127.0f)
	             + 0.15f * voice->cv * lfl;
	voice->tWet = (float)(voice->wet & 127u) * (1.0f / 127.0f);
	voice->xfb = (voice->spread < 63u)
	    ? KAT_XFB_MAX * (float)(63u - voice->spread) * (1.0f / 63.0f) : 0.0f;
	fbT = (float)(voice->feedback & 127u) * (1.0f / 127.0f) * KAT_FB_CLAMP
	    + 0.2f * inv * lfl + voice->kickSwell;
	fbT = fminf(fbT, KAT_FB_CLAMP);
	if (fbT < 0.0f)
		fbT = 0.0f;
	if (fbT + voice->xfb > KAT_FB_CLAMP_SUM)
		fbT = fmaxf(0.0f, KAT_FB_CLAMP_SUM - voice->xfb);
	voice->fbStep = (fbT - voice->fb) * (1.0f / (float)OUTPUT_DMA_SIZE);
	g1T = fminf(1.0f, 0.67f * (1.0f + vcaN)) * kat_clamp01(0.42f + voice->cv);
	g2T = fminf(1.0f, 0.38f * (1.0f - vcaN)) * kat_clamp01(0.42f + inv);
	/* S103 P4 / S105 P1 A5: the ring crossfade, the VCA pair and the output
	 * scale as the two cores' output gains, with the output drive's input
	 * gain folded in and its cubic stored (kat_outGains()) */
	{
		const float G = katOutDriveGain[voice->outDrive & 127u];

		voice->drvA = katOutDriveMakeup[voice->outDrive & 127u];
		voice->drvB = voice->drvA * KAT_CUBIC * KAT_INV_32768 * KAT_INV_32768;
		kat_outGains(voice, g1T, g2T, bOut[0], bOut[1], G, og);
	}
	voice->cA0Step = (og[0] - voice->cA0) * (1.0f / (float)OUTPUT_DMA_SIZE);
	voice->cA1Step = (og[1] - voice->cA1) * (1.0f / (float)OUTPUT_DMA_SIZE);
	voice->cB0Step = (og[2] - voice->cB0) * (1.0f / (float)OUTPUT_DMA_SIZE);
	voice->cB1Step = (og[3] - voice->cB1) * (1.0f / (float)OUTPUT_DMA_SIZE);
	/* S103 P4: the rotation, the width and CE1's gain (the stereo matrix) */
	kat_stereoControl(voice);
	voice->dampK = katDampK[voice->damp_ & 127u];
}

/*
 * The block's audio (S103 P1; S103 P2: core A full rate, core B half rate).
 * Contract: KatranVoice.h.
 *
 * What:       no ring (a unit was not granted): memset buf and right, return.
 *             Otherwise, in order:
 *             1. OSC B's loop for its form into blkB (full rate), its guard
 *                (S105 P1 A6: first, so a core in FM reads this block's Osc 2
 *                in its delay read; Osc 2's loops read only their own state);
 *             2. kat_delayReadA() / _AS() (32 samples into blkD[0]) and
 *                kat_delayReadB() / _BS() (16 half-rate samples into blkD[1];
 *                the *S forms while the core is in SRR, S109): both
 *                before any ring write, so each core's cross-feedback can read
 *                the other's output;
 *             3. core A: OSC A's full-rate copy (kat_a*CoreA) into blkA,
 *                then kat_coreRenderA() into buf (kat_coreRenderAD() while
 *                drv > 0, S105 P1 A5), then its guard (32 samples);
 *             4. core B: OSC A's half-rate copy (kat_a*CoreB) into
 *                blkA[0..15], then kat_coreRenderB() (BD while drv > 0) into
 *                right[] (interpolated to the full rate), then its guard (16
 *                samples);
 *             5. the shared ramps' ends; ringPrev from each core's last
 *                sample (blkD[0][31], blkD[1][15]); kat_outRender(), which
 *                turns core A in buf and core B in right[] into L and R
 *                (S103 P4, the stereo matrix; S105 P1 A5: then F3 on L and R).
 *             S105 P1 A8: the form of each oscillator is chosen from its own
 *             type (Osc 1: aBuf or osc.oscType / osc.waveform; Osc 2: bType
 *             or bOscType / bWave); the loops are the same equal-cost
 *             wrappers as before, so a mixed pair costs what its dearest
 *             oscillator forms cost.
 * Why:        the staged order of D§4; every loop runs every block
 *             (constant CPU); the form only picks which equal-cost loop.
 *             S103 P2: core B's loops are separate half-rate functions
 *             (KatranOsc.h, kat_coreRenderB()), not the full-rate ones with a
 *             core index.
 */
void Katran_calcVoiceSyncBlock(KatranVoice *voice, int16_t *buf, uint8_t size)
{
	const uint8_t aArena = voice->aBuf;
	const uint8_t bArena = (uint8_t)((voice->bType & 127u) == KAT_TYPE_BUF);
	const uint8_t waveA = voice->osc.waveform;
	const uint8_t pwmFormA = (waveA == OSC_PWM_TRI) ? KAT_FORM_WARP : KAT_FORM_PWMD;
	const uint8_t tableFormA = (voice->osc.oscType == OSC_TYPE_PWM) ? pwmFormA
	                                                               : KAT_FORM_PLAIN;
	const int32_t signA = (waveA == OSC_PWM_SAW) ? 1 : -1;
	const uint8_t waveB = voice->bWave & 127u;
	const uint8_t pwmFormB = (waveB == OSC_PWM_TRI) ? KAT_FORM_WARP : KAT_FORM_PWMD;
	const uint8_t tableFormB = (voice->bOscType == OSC_TYPE_PWM) ? pwmFormB
	                                                             : KAT_FORM_PLAIN;
	const int32_t signB = (waveB == OSC_PWM_SAW) ? 1 : -1;
	const int32_t th = ((voice->sync & 127u) >= 127u)
	    ? 0x7FFFFFFF : (int32_t)(voice->sync & 127u) * 258;

	(void)size;
	if (!voice->ring[0] || !voice->ring[1]) {
		memset(buf, 0, OUTPUT_DMA_SIZE * sizeof(buf[0]));
		memset(voice->right, 0, sizeof(voice->right));
		return;
	}
	/* S105 P1 A6: Osc 2 first. Its loops read only their own state, and the
	 * delay reads of a core in FM need this block's Osc 2 (the loop PM).
	 * Every consumer of blkB (the cores, the sync tests) still reads it
	 * after it is written. */
	if (bArena) {
		kat_bArena(voice);
	} else if (tableFormB == KAT_FORM_WARP) {
		kat_bWarp(voice);
	} else if (tableFormB == KAT_FORM_PWMD) {
		kat_bPwmD(voice, signB);
	} else {
		kat_bPlain(voice);
	}
	kat_guardUpdate(voice, 2u, voice->blkB, OUTPUT_DMA_SIZE);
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

	/* core A: full rate (into buf, before the stereo matrix) */
	if (aArena)
		kat_aArenaCoreA(voice, th);
	else if (tableFormA == KAT_FORM_WARP)
		kat_aWarpCoreA(voice, th);
	else if (tableFormA == KAT_FORM_PWMD)
		kat_aPwmDCoreA(voice, th, signA);
	else
		kat_aPlainCoreA(voice, th);
	/* S105 P1 A5: the drive wrappers while drv > 0 (equal-cost choice per
	 * block; the gate counts the dearer) */
	if (voice->outDrive)
		kat_coreRenderAD(voice, buf);
	else
		kat_coreRenderA(voice, buf);
	kat_guardUpdate(voice, 0u, voice->blkA, OUTPUT_DMA_SIZE);

	/* core B: half rate (into right[], before the stereo matrix) */
	if (aArena)
		kat_aArenaCoreB(voice, th);
	else if (tableFormA == KAT_FORM_WARP)
		kat_aWarpCoreB(voice, th);
	else if (tableFormA == KAT_FORM_PWMD)
		kat_aPwmDCoreB(voice, th, signA);
	else
		kat_aPlainCoreB(voice, th);
	if (voice->outDrive)
		kat_coreRenderBD(voice);
	else
		kat_coreRenderB(voice);
	kat_guardUpdate(voice, 1u, voice->blkA, KAT_HALF_N);

	/* the block's shared ramps reach their ends for the next block */
	voice->gr += (float)OUTPUT_DMA_SIZE * voice->grStep;
	voice->fb += (float)OUTPUT_DMA_SIZE * voice->fbStep;
	/* S103 P4: the four output gains (they replace rk, g1, g2) */
	voice->cA0 += (float)OUTPUT_DMA_SIZE * voice->cA0Step;
	voice->cA1 += (float)OUTPUT_DMA_SIZE * voice->cA1Step;
	voice->cB0 += (float)OUTPUT_DMA_SIZE * voice->cB0Step;
	voice->cB1 += (float)OUTPUT_DMA_SIZE * voice->cB1Step;
	if (voice->gr > 1.0f)
		voice->gr = 1.0f;
	if (voice->gr < 0.0f)
		voice->gr = 0.0f;
	/* S103 P2: core B's block is 16 half-rate samples; its last is [15] */
	voice->ringPrev = 0.5f * (fabsf((float)voice->blkD[0][OUTPUT_DMA_SIZE - 1u])
	                        + fabsf((float)voice->blkD[1][KAT_HALF_N - 1u]))
	                * (1.0f / 32768.0f);
	kat_outRender(voice, buf);
}

/*
 * Quiet, the fade request, the type writer (S103 P1).
 *
 * Katran_isQuiet():     silentBlocks >= KAT_QUIET_BLOCKS: gr has been 0
 *                       for longer than one ring, so every delay holds zeros
 *                       and the output is silent.
 * Katran_requestFade(): fadeReq = KAT_FADE_HOLD. Called by
 *                       instrumentManager_ampEnvelopeQuiet() while a deferred
 *                       apply polls a non-quiet Katran (Q9); the request lapses
 *                       if the polls stop (the apply was cancelled) and the
 *                       voice returns to its run state.
 * Katran_setOscType():  Colloid_setOscType()'s shape (ColloidVoice.c:2194):
 *                       byte 0 wav, 1 wtb, 2 pwm -> OSC_TYPE_WAV / _WTB / _PWM;
 *                       clamp osc.waveform to the new list (wav: 4, pwm: the
 *                       platform's three, wtb: the installed tables); drop
 *                       the bind. S105 P1 A8: byte 3 buf sets aBuf and leaves
 *                       osc.oscType (so leaving buf restores the wave); 0..2
 *                       clear aBuf.
 */
uint8_t Katran_isQuiet(const KatranVoice *voice)
{
	return (uint8_t)(voice && voice->silentBlocks >= KAT_QUIET_BLOCKS);
}

void Katran_requestFade(KatranVoice *voice)
{
	if (voice)
		voice->fadeReq = KAT_FADE_HOLD;
}

void Katran_triggerVoice(KatranVoice *voice, const uint8_t source_slot,
                         const uint8_t velocity, const uint8_t note)
{
	const float vel = (float)velocity * (1.0f / 127.0f);

	if (!voice)
		return;
	lfo_retrigger(source_slot);
	modNode_updateValue(&velocityModulators[source_slot], vel);
	instrumentManager_applyVelocityModulationTarget(source_slot, vel);
	voice->note = note;
	/* S109: the first trigger after an init lands its pitch (pitchJump 1 ->
	 * 2: this note's first block jumps, kat_oscControl() then clears it);
	 * every later note glides at kat_slew (the Colloid's rule) */
	if (voice->pitchJump)
		voice->pitchJump = 2u;
	voice->armed = 1u;
	voice->stopDecay = 0u;
	voice->rearm = KAT_KICK_REARM;
	voice->kE = vel;
}

void Katran_setOscType(KatranVoice *voice, const uint8_t typ)
{
	OscInfo *osc;
	uint8_t type, count, last;

	if (!voice)
		return;
	osc = &voice->osc;
	if (typ >= KAT_TYPE_BUF) {
		voice->aBuf = 1u;
		return;
	}
	voice->aBuf = 0u;
	type = (typ == 0u) ? OSC_TYPE_WAV
	     : ((typ == 1u) ? OSC_TYPE_WTB : OSC_TYPE_PWM);
	count = (type == OSC_TYPE_WTB) ? sampleMemory_getNumWavetables()
	      : ((type == OSC_TYPE_PWM) ? (uint8_t)OSC_PWM_WAVE_COUNT : (uint8_t)4u);
	last = count ? (uint8_t)(count - 1u) : 0u;
	if (type == osc->oscType)
		return;
	osc->oscType = type;
	if (osc->waveform > last)
		osc->waveform = last;
	osc->sampleCacheLooped = KAT_BIND_NONE;
}

/*
 * The Osc 2 type writer (S105 P1 A8). Contract: KatranVoice.h.
 *
 * What:       stores kat_b_type's byte (0 wav, 1 wtb, 2 pwm, 3 buf) in bType;
 *             for a table type sets bOscType (OSC_TYPE_WAV / _WTB / _PWM) and,
 *             when it changed, clamps bWave to the new type's list and drops
 *             Osc 2's bind; buf leaves bOscType, so leaving buf restores
 *             Osc 2's wave.
 * Why:        kat_b_type is tagged IM_SPECIAL_OSC_TYPE | IM_SPECIAL_OSC2, so
 *             the platform's typ writer (InstrumentManager.c) calls this and
 *             then refreshes the wave rows' modulation ranges
 *             (instrumentManager_waveDomainChanged()), as for osc1_type. The
 *             special writer replaces the generic store, so the byte is
 *             written here.
 * Accessors:  instrumentManager_writeSpecialRuntime() (IM_SPECIAL_OSC_TYPE).
 */
void Katran_setOscBType(KatranVoice *voice, const uint8_t typ)
{
	uint8_t type, count, last;

	if (!voice)
		return;
	voice->bType = (typ > KAT_TYPE_BUF) ? (uint8_t)KAT_TYPE_BUF : typ;
	if (voice->bType == KAT_TYPE_BUF)
		return;
	type = (voice->bType == KAT_TYPE_WAV) ? OSC_TYPE_WAV
	     : ((voice->bType == KAT_TYPE_WTB) ? OSC_TYPE_WTB : OSC_TYPE_PWM);
	if (type == voice->bOscType)
		return;
	voice->bOscType = type;
	count = (type == OSC_TYPE_WTB) ? sampleMemory_getNumWavetables()
	      : ((type == OSC_TYPE_PWM) ? (uint8_t)OSC_PWM_WAVE_COUNT : (uint8_t)4u);
	last = count ? (uint8_t)(count - 1u) : 0u;
	if ((voice->bWave & 127u) > last)
		voice->bWave = last;
	voice->bBindTag = KAT_BIND_NONE;
}
