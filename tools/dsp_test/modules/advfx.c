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
