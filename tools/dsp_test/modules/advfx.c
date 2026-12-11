/*
 * advfx.c - host laws for the Advanced effect types (S109 P2; S109 P3; S109 P4).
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
 *               ADV-FOLD  S109 P4: vol 0 is the input exactly, every kind,
 *                         form, frq, mix and note; below vol 16 the wet share
 *                         is the mix's x vol / 16 (ADV_FOLD_FADE). From vol
 *                         16 each fold type's control and kernel: the depth word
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
 *                         127 (S109 P4) the higher of the note x 2^((rte -
 *                         103) / 12) and 20 Hz x 2^((rte - 63) / 24) (0.2 %);
 *                         the rate rises at every value for notes 27.5 Hz ..
 *                         3.52 kHz, and is the note x 4 at 127; dpt: 63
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
 *               ADV-OCT   the head's rate is 2^(advOctSemi[int] / 12) (1e-3)
 *                         at every int value (S109 P4); at mix 127 a
 *                         220 Hz sine's output has its energy in the half-band
 *                         about 220 r Hz at least 15 dB over the half-band
 *                         about 220 Hz, with no splice click; every form.
 *               ADV-SLEW  the interval glides: the Alkaline lg' = lgT + (lg -
 *                         lgT) 0.967561 a block; the Colloid at its slw law
 *                         (1e-6 octave), slw 0 at once; the first block lands.
 *               ADV-ROUTE in the Colloid's mono route (form 1, L = R in) both
 *                         outputs are equal for every type, and phs equals
 *                         the Alkaline's form bit for bit (S109 P4: oct runs
 *                         the Colloid's own loop in both routes).
 *               ADV-FUZZ  (S109 P4) fuz 0 writes the ring with the input
 *                         exactly (the clean shift), every form; mix 0 with
 *                         any fuz is the input exactly; the shifted voice's
 *                         THD and level at full fuzz, at the engines' typical
 *                         peaks (Alkaline 4,700, Colloid 23,000; int 0), within
 *                         0.5 % and 0.2 dB of the plan's 4.88 % / -1.19 dB and
 *                         4.64 % / -1.14 dB; the fuzz ramp starts at the last
 *                         block's end and lands within two blocks.
 *               ADV-SEMI  (S109 P4) the interval table: semitone s at the
 *                         value +-round(|s| 63 / 24) from 63 exactly, every s
 *                         -24 .. +24; rising (strictly but 126 -> 127); the
 *                         ends -24 / +24, the centre 0.
 *               ADV-INIT  init clears the ring and seeds a dry first block (no
 *                         control yet), every form; tailDone() is 0.
 *               ADV-TEXT  the value texts and the rows' names.
 * Why:        the types' laws as the plans state them
 *             (S109_P2_EXPANDED_ADV_FX.md, S109_P3_FX_FIXES.md), each on the
 *             real source text.
 * Breaks:     tools/dsp_test/Makefile advfx: fourteen sed breaks, each must fail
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

enum { G_MIX0, G_MIXR, G_FOLD, G_PHS, G_CMB, G_TUNE, G_OCT, G_SLEW, G_ROUTE, G_FUZZ, G_SEMI,
       G_INIT, G_TEXT, G_N };
static const char *g_name[G_N] = { "ADV-MIX0 ", "ADV-MIXR ", "ADV-FOLD ", "ADV-PHS  ",
                                   "ADV-CMB  ", "ADV-TUNE ", "ADV-OCT  ", "ADV-SLEW ",
                                   "ADV-ROUTE", "ADV-FUZZ ", "ADV-SEMI ", "ADV-INIT ",
                                   "ADV-TEXT " };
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
						if (dpt < ADV_FOLD_FADE) {
							/* S109 P4: the fade: the share x vol / 16; vol 0 the input */
							const int32_t want = (int32_t)((32767u * dpt) >> ADV_FOLD_FADE_SH);

							if (s->h.mEnd != want)
								fail(G_FOLD, "the vol fade's share", s->h.mEnd, want);
							for (uint32_t i = 0u; dpt == 0u && i < BLK; i++)
								if (l[i] != l0[i] || r[i] != ((f == F_ALK) ? l0[i] : r0[i])) {
									fail(G_FOLD, "vol 0 is not the input", kind, f);
									break;
								}
							continue;
						}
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
	/* S109 P4: vol 0 is the input exactly whatever the other rows say: every
	 * kind, form, frq (every 7th), mix 1 / 64 / 127, 8 blocks with a note */
	for (uint8_t kind = 0u; kind < VOICE_FOLD_COUNT; kind++)
		for (int f = 0; f < F_N; f++)
			for (uint32_t v = 0u; v < 128u; v += 7u)
				for (uint32_t mx = 1u; mx < 128u; mx += 63u) {
					const adv_fx_type_t *t = advFx_type((uint8_t)(ADV_FX_FOLD_TRI + kind));

					init_form(t, f, 0u);
					for (uint32_t b = 0u; b < 8u; b++) {
						int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
						adv_fx_ctl_t c = ctl(0u, (uint8_t)v, (uint8_t)mx, 0.0f);

						c.trig = (uint8_t)(b == 0u);
						fill_in(f, l, r, 32767);
						memcpy(l0, l, sizeof(l0));
						memcpy(r0, r, sizeof(r0));
						run_block(t, f, c, l, r);
						for (uint32_t i = 0u; i < BLK; i++)
							if (l[i] != l0[i] || r[i] != ((f == F_ALK) ? l0[i] : r0[i])) {
								fail(G_FOLD, "vol 0 (the sweep) is not the input", kind, v);
								break;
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
		/* S109 P4: 64 .. 127 the higher of the note x 2^((rte - 103) / 12)
		 * and the floor 20 x 2^((rte - 63) / 24) */
		const struct { uint8_t r; float hz; double want; } cases[] = {
			{ 2u, 220.0f, 0.05 }, { 63u, 220.0f, 20.0 }, { 33u, 220.0f, 0.05 * pow(400.0, 31.0 / 61.0) },
			{ 103u, 220.0f, 220.0 }, { 115u, 220.0f, 440.0 }, { 127u, 220.0f, 880.0 },
			{ 127u, 440.0f, 1760.0 }, { 127u, 55.0f, 220.0 },
			{ 64u, 55.0f, 20.0 * pow(2.0, 1.0 / 24.0) }, { 100u, 55.0f, 20.0 * pow(2.0, 37.0 / 24.0) },
			{ 127u, 27.5f, 20.0 * pow(2.0, 64.0 / 24.0) },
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
		/* the rate rises at every value, for every note (S109 P4) */
		{
			static const float notes[] = { 27.5f, 41.2f, 55.0f, 82.4f, 110.0f, 220.0f, 440.0f,
			                                880.0f, 1760.0f, 2637.0f, 3520.0f };

			for (uint32_t k = 0u; k < sizeof(notes) / sizeof(notes[0]); k++) {
				double last = 0.0;

				for (uint32_t r = 2u; r < 128u; r++) {
					adv_fx_ctl_t c = ctl(100u, (uint8_t)r, 127u, notes[k]);
					double hz;

					t->init(unit, 1u, 0u);
					c.form = 1u;
					t->control(unit, &c);
					hz = (double)s->inc * fsp / 4294967296.0;
					if (hz < last * (1.0 - 1e-6))
						fail(G_PHS, "the rate falls (Hz, note)", hz, notes[k]);
					last = hz;
				}
			}
		}
		/* the Colloid's tuned rate: the note formula, A4 at the fine centre */
		{
			adv_fx_ctl_t c = ctl(100u, 103u, 127u, 0.0f);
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

/* the int value (byte - 63) of semitone st (S109 P4): +-round(|st| 63 / 24) */
static int oct_value(int st)
{
	const int a = (int)floor((double)((st < 0) ? -st : st) * 63.0 / 24.0 + 0.5);

	return (st < 0) ? -a : a;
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

	/* the head's rate after the first block (which lands), every int value
	 * (S109 P4: the table; ADV-SEMI checks the table itself) */
	for (uint32_t d = 0u; d < 128u; d++) {
		const double r = pow(2.0, (double)advOctSemi[d] / 12.0);
		adv_fx_ctl_t c = ctl((uint8_t)d, 0u, 127u, 0.0f);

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
				const adv_fx_ctl_t c = ctl((uint8_t)(63 + oct_value(stops[k])), 0u, 127u, 0.0f);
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
			adv_fx_ctl_t c = ctl(63u, 0u, 127u, 0.0f);

			c.form = 1u;
			t->control(unit, &c);
		}
		if (s->lg != 0.0f)
			fail(G_SLEW, "alx: the first block lands", s->lg, 0.0);
		for (uint32_t b = 0u; b < 300u; b++) {
			adv_fx_ctl_t c = ctl((uint8_t)(63 + oct_value(12)), 0u, 127u, 0.0f);   /* +12 st */
			const double lgT = 1.0;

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
				adv_fx_ctl_t c = ctl(63u, 0u, 127u, 0.0f);

				c.slew = slws[k];
				t->control(unit, &c);
			}
			for (uint32_t b = 0u; b < 400u; b++) {
				adv_fx_ctl_t c = ctl((uint8_t)(63 + oct_value((b < 200u) ? -24 : 7)), 0u, 127u, 0.0f);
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
		const int same = (fx == ADV_FX_PHASER);   /* S109 P4: oct runs the Colloid's own loop */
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

/* -------------------------------------------------------------- ADV-FUZZ */
static double fz_y[BLK * 400u];

/* the shifted voice's THD (h2 .. h9) and fundamental, int 0 (a delay), mix
 * 127, a 441.08 Hz sine (100 samples a cycle) of peak a */
static void fuzz_thd(int f, double a, uint8_t fz, double *thd, double *h1)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
	const double f0 = (double)REAL_FS / 100.0;
	uint32_t n = 0u;
	double ph = 0.0, hh = 0.0;

	init_form(t, f, 0u);
	for (uint32_t b = 0u; b < 400u; b++) {
		int16_t l[BLK], r[BLK];

		for (uint32_t i = 0u; i < BLK; i++) {
			l[i] = (int16_t)lrint(a * sin(ph));
			r[i] = l[i];
			ph += 2.0 * M_PI / 100.0;
		}
		run_block(t, f, ctl(63u, fz, 127u, 0.0f), l, r);
		if (b >= 100u)
			for (uint32_t i = 0u; i < BLK; i++)
				fz_y[n++] = (double)l[i];
	}
	n = (n / 100u) * 100u;
	*h1 = tone_amp(fz_y, n, f0);
	for (int h = 2; h <= 9; h++) {
		const double ah = tone_amp(fz_y, n, f0 * h);

		hh += ah * ah;
	}
	*thd = 100.0 * sqrt(hh) / *h1;
}

static void test_fuzz(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
	const AdvOct *s = ADV_STATE(AdvOct, unit);

	for (int f = 0; f < F_N; f++) {
		/* fuz 0: the ring holds the input exactly (the clean shift) */
		init_form(t, f, 0u);
		for (uint32_t b = 0u; b < 16u; b++) {
			int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
			const uint32_t w0 = s->w;

			fill_in(f, l, r, 32767);
			memcpy(l0, l, sizeof(l0));
			memcpy(r0, r, sizeof(r0));
			run_block(t, f, ctl((uint8_t)(rnd() & 127u), 0u, (uint8_t)(rnd() & 127u), 0.0f), l, r);
			for (uint32_t i = 0u; i < BLK / 2u; i++) {
				const int32_t want = (f == F_ALK) ? ((l0[2u * i] + l0[2u * i + 1u]) >> 1)
				    : ((l0[2u * i] + l0[2u * i + 1u] + r0[2u * i] + r0[2u * i + 1u]) >> 2);

				if (unit[(w0 + i) & (ADV_OCT_RING - 1u)] != want) {
					fail(G_FUZZ, "fuz 0: the ring is not the input", f, i);
					break;
				}
			}
		}
		/* mix 0 with any fuz: the input exactly */
		init_form(t, f, 0u);
		for (uint32_t b = 0u; b < 64u; b++) {
			int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];

			fill_in(f, l, r, 30000);
			memcpy(l0, l, sizeof(l0));
			memcpy(r0, r, sizeof(r0));
			run_block(t, f, ctl((uint8_t)(rnd() & 127u), (uint8_t)(64u + (rnd() & 63u)), 0u, 0.0f), l, r);
			for (uint32_t i = 0u; i < BLK; i++)
				if (l[i] != l0[i] || r[i] != ((f == F_ALK) ? l0[i] : r0[i])) {
					fail(G_FUZZ, "mix 0 with fuzz is not the input", f, i);
					break;
				}
		}
	}
	/* the strength at the typical peaks (S109_P4_TWEAKS.md §3.2) */
	{
		static const struct { int f; double a, thd, db; } c[] = {
			{ F_ALK, 4700.0, 4.88, -1.19 }, { F_COL, 23000.0, 4.64, -1.14 } };

		for (uint32_t k = 0u; k < 2u; k++) {
			double thd0, a0, thd, a1;

			fuzz_thd(c[k].f, c[k].a, 0u, &thd0, &a0);
			fuzz_thd(c[k].f, c[k].a, 127u, &thd, &a1);
			printf("  fuzz %s peak %.0f: THD %.2f %% (fuz 0: %.2f %%), level %+.2f dB\n", f_name[c[k].f],
			       c[k].a, thd, thd0, 20.0 * log10(a1 / a0));
			if (thd0 > 0.05)
				fail(G_FUZZ, "fuz 0 is not clean (THD %)", thd0, 0.05);
			if (fabs(thd - c[k].thd) > 0.5)
				fail(G_FUZZ, "the THD at full fuzz (%)", thd, c[k].thd);
			if (fabs(20.0 * log10(a1 / a0) - c[k].db) > 0.2)
				fail(G_FUZZ, "the level at full fuzz (dB)", 20.0 * log10(a1 / a0), c[k].db);
		}
	}
	/* the ramp: starts at the last end, lands within two blocks, both engines */
	for (uint32_t mono = 0u; mono < 2u; mono++)
		for (uint32_t v = 0u; v < 128u; v += 9u) {
			const int32_t fq = (int32_t)(bbdMixGain[v] >> 16);
			const int32_t kT = mono ? fq : -((fq * 2) / 3);
			int32_t k0;

			t->init(unit, (uint8_t)mono, 0u);
			for (int b = 0; b < 3; b++) {
				adv_fx_ctl_t c = ctl(63u, 127u, 127u, 0.0f);

				c.form = (uint8_t)mono;
				t->control(unit, &c);
			}
			k0 = s->kEnd;
			for (int b = 0; b < 2; b++) {
				adv_fx_ctl_t c = ctl(63u, (uint8_t)v, 127u, 0.0f);

				c.form = (uint8_t)mono;
				t->control(unit, &c);
				if (s->k0 != ((abs(kT - k0) < 16) ? kT : k0))
					fail(G_FUZZ, "the fuzz ramp does not start at the last end", s->k0, k0);
				k0 = s->kEnd;
			}
			if (s->kEnd != kT)
				fail(G_FUZZ, "the fuzz ramp not landed in two blocks", s->kEnd, kT);
		}
}

/* -------------------------------------------------------------- ADV-SEMI */
static void test_semi(void)
{
	for (int st = -24; st <= 24; st++)
		if (advOctSemi[63 + oct_value(st)] != (float)st)
			fail(G_SEMI, "a semitone off its value", advOctSemi[63 + oct_value(st)], st);
	for (uint32_t d = 0u; d < 127u; d++)
		if (!(advOctSemi[d + 1u] > advOctSemi[d]) && d != 126u)
			fail(G_SEMI, "the table does not rise", d, advOctSemi[d]);
	if (advOctSemi[0] != -24.0f || advOctSemi[126] != 24.0f || advOctSemi[127] != 24.0f ||
	    advOctSemi[63] != 0.0f)
		fail(G_SEMI, "the ends or the centre", advOctSemi[0], advOctSemi[127]);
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
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 0u, "  0");     /* S109 P4: plain */
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 1u, "  1");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 63u, " 63");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 64u, " 64");
	expect_text(ADV_FX_PHASER, ADVFX_ROW_RTE, 127u, "127");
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
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 0u, "  0");     /* S109 P4: fuz, plain */
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_RTE, 58u, " 58");
	expect_text(ADV_FX_OCTAVE, ADVFX_ROW_MIX, 127u, "127");
	expect_name(ADV_FX_PHASER, ADVFX_ROW_MIX, "mix", "Mix");
	expect_name(ADV_FX_COMB, ADVFX_ROW_RTE, "tun", "Tuning");
	expect_name(ADV_FX_COMB, ADVFX_ROW_MIX, "mix", "Mix");
	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_DPT, "int", "Interval");
	expect_name(ADV_FX_OCTAVE, ADVFX_ROW_RTE, "fuz", "Fuzz");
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
	test_fuzz();
	test_semi();
	test_init();
	test_text();
	for (int g = 0; g < G_N; g++)
		printf("advfx %s failures: %u\n", g_name[g], g_fail[g]);
	return 0;
}
