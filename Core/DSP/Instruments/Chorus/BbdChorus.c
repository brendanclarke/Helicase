/*
 * BbdChorus.c - the Advanced types' BBD chorus (S099 P1). Contract:
 * BbdChorus.h. Behaviour: DRAFT_ADVANCED_BBD_CHORUS.md §1-§2, §5.1, with the
 * S099 P1 deviations (S099_P1_IMPLEMENTATION.md §0.3 items 6-9).
 */
#include <math.h>
#include <string.h>
#include "BbdChorus.h"
#include "BbdChorusTables.h"

/*
 * The DSP multiplies (S099 P1): the Colloid's col_smlaw* pattern.
 *
 * What:       bbd_smlawb(a, b, acc) = acc + (a x (int16)b[15:0]) >> 16 and
 *             bbd_smlawt the same with b's high half (SMLAWB / SMLAWT); the
 *             SMUAD dual multiply-add; SSAT to int16. The host build (no DSP
 *             extension) uses the exact C equivalents.
 * Why:        one instruction each; GCC does not reliably select them from
 *             the C expression (voiceFold.c, S089 P2).
 */
static inline __attribute__((always_inline)) int32_t bbd_smlawb(int32_t a, uint32_t b, int32_t acc)
{
#if defined(__ARM_FEATURE_DSP)
	int32_t r;
	__asm__ ("smlawb %0, %1, %2, %3" : "=r"(r) : "r"(a), "r"(b), "r"(acc));
	return r;
#else
	return (int32_t)(((int64_t)a * (int16_t)(b & 0xFFFFu)) >> 16) + acc;
#endif
}

static inline __attribute__((always_inline)) int32_t bbd_smlawt(int32_t a, uint32_t b, int32_t acc)
{
#if defined(__ARM_FEATURE_DSP)
	int32_t r;
	__asm__ ("smlawt %0, %1, %2, %3" : "=r"(r) : "r"(a), "r"(b), "r"(acc));
	return r;
#else
	return (int32_t)(((int64_t)a * (int16_t)(b >> 16)) >> 16) + acc;
#endif
}

static inline __attribute__((always_inline)) int32_t bbd_smulwb(int32_t a, uint32_t b)
{
#if defined(__ARM_FEATURE_DSP)
	int32_t r;
	__asm__ ("smulwb %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
	return r;
#else
	return (int32_t)(((int64_t)a * (int16_t)(b & 0xFFFFu)) >> 16);
#endif
}

static inline __attribute__((always_inline)) int32_t bbd_smuad(uint32_t a, uint32_t b)
{
#if defined(__ARM_FEATURE_DSP)
	int32_t r;
	__asm__ ("smuad %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
	return r;
#else
	return (int32_t)(int16_t)(a & 0xFFFFu) * (int16_t)(b & 0xFFFFu) +
	       (int32_t)(int16_t)(a >> 16) * (int16_t)(b >> 16);
#endif
}

static inline __attribute__((always_inline)) int16_t bbd_ssat16(int32_t x)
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
 * The interpolated tap (S099 P1; the spike's tapD()).
 *
 * What:       i = (rp >> 16) & 1,023, f = (rp >> 2) & 0x3FFF (Q14); one
 *             32-bit load of [i] (low half) and [i + 1] (high half), then
 *             SMUAD with (f << 16) | (0x4000 - f): (1 - f) r[i] + f r[i + 1]
 *             in Q14, >> 13 = x 2 (the post poles' state scale).
 * Why:        the guard sample at index 1,024 makes the pair read never wrap
 *             (BBD_D_MIN); the M7 allows the unaligned load in DTCM
 *             (SCB->CCR UNALIGN_TRP is clear: checked, no source sets it).
 */
static inline __attribute__((always_inline)) int32_t bbd_tap(const int16_t *r, const uint32_t rp)
{
	const uint32_t i = (rp >> 16) & BBD_RMASK;
	const uint32_t f = (rp >> 2) & 0x3FFFu;
	uint32_t pair;

	memcpy(&pair, r + i, 4u);
	return bbd_smuad(pair, (f << 16) | (0x4000u - f)) >> 13;
}

/* The state in the unit's tail. */
static inline BbdChorusState *bbd_state(int16_t *unit)
{
	return (BbdChorusState *)(void *)(unit + BBD_STATE_OFS);
}

/*
 * The loops (S099 P1). Each renders one channel of one 32-sample block in
 * place: one channel per pass (draft §4.2: a single stereo loop spilled
 * about 16 values, 66-69 a frame; one channel a pass is 22). Per sample:
 *   pre pole  p = x + (p - x)(1 - kPre)        (the complement form, S099 P1
 *             deviation §0.3 item 6; the state at the sample's own scale)
 *   write     ring[w & 1,023] = p
 *   tap       t = bbd_tap(ring, rp)            (x 2)
 *   post pole o = t + (o - t)(1 - kPost)       (x 2)
 *   out       x (gd) + o / 2 x gw = x + 2x gn / 65,536 + o gw / 65,536
 *             (gn = gd - 32,768 <= 0: cmx 0 has gn = gw = 0, the input
 *             alone, exactly; law CH-MIX0), saturated to int16.
 * S099 P1 review (F1, §15): the pre pole's state is kept at the sample's own
 *             scale (it was x 2, stored >> 1): the store needs no shift and
 *             the ring holds the same values (a one-pole of an int16 input
 *             stays inside int16). The writing loops end on the write count
 *             (w is a multiple of 32 at every block start, so the loop runs
 *             until w & 31 is 0 again) instead of an end pointer, which the
 *             register allocation had spilled to the stack and reloaded every
 *             sample. The loops are inlined into the two render functions, so
 *             a block pays one entry and exit, not three.
 * Placement:  flash; the render functions are noinline (called from the
 *             -O2/LTO InstrumentManager), and the loops' registers stay
 *             theirs.
 */
#define BBD_LOOP __attribute__((always_inline)) inline

/*
 * bbd_sideD: one side of the L-R form (the spike's cho_sideD; 22 + the dry
 * gain). x is the side's channel, read as the dry and written as the output.
 * The guard is refreshed after the block that wrote index 0.
 * Requires w % OUTPUT_DMA_SIZE == 0 (the loop ends on the write count).
 */
BBD_LOOP static void bbd_sideD(BbdSide *s, int16_t *x, uint32_t w, const uint32_t gk)
{
	int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t p = s->p, o = s->o;

	do {
		const int32_t xi = *x;

		p = bbd_smlawb(p - xi, kk, xi);
		r[w & BBD_RMASK] = (int16_t)p;
		{
			const int32_t t = bbd_tap(r, rp);

			o = bbd_smlawt(o - t, kk, t);
		}
		*x++ = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(xi << 1, gk, xi)));
		w++;
		rp += inc;
	} while ((w & (OUTPUT_DMA_SIZE - 1u)) != 0u);
	/* this block wrote index 0: w was a multiple of 32 at the block start,
	 * so the block that wrote 0..31 ends with w & 1023 == 32 (the spike's
	 * (w & 1023) < 32 refreshed it one block early, with the previous
	 * cycle's sample; CH-GUARD). Testing the end count, not w - 1, keeps
	 * the loop from carrying a copy of w (S099 P1 review) */
	if ((w & BBD_RMASK) == OUTPUT_DMA_SIZE)
		r[BBD_RING] = r[0];
	s->rp = rp;
	s->p = p;
	s->o = o;
}

/*
 * bbd_midA: the mid form's pass A (the spike's cho_monoA + the ring-R mirror
 * store, draft §2.5): m = (L + R) / 2 (the mid) through the pre pole into
 * BOTH rings, so each ring always holds the selected source's last 23 ms (a
 * csr switch needs no clear and no memory action); tap L from ring L, the L
 * dry from xL. xR is read only. Requires w % OUTPUT_DMA_SIZE == 0.
 */
BBD_LOOP static void bbd_midA(BbdSide *s, int16_t *ringR, int16_t *xL, const int16_t *xR,
                              uint32_t w, const uint32_t gk)
{
	int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t p = s->p, o = s->o;

	do {
		const int32_t l = *xL;
		const int32_t m = (l + *xR++) >> 1;

		p = bbd_smlawb(p - m, kk, m);
		r[w & BBD_RMASK] = (int16_t)p;
		ringR[w & BBD_RMASK] = (int16_t)p;
		{
			const int32_t t = bbd_tap(r, rp);

			o = bbd_smlawt(o - t, kk, t);
		}
		*xL++ = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(l << 1, gk, l)));
		w++;
		rp += inc;
	} while ((w & (OUTPUT_DMA_SIZE - 1u)) != 0u);
	/* this block wrote index 0 (w & 1023 == 32 at its end; CH-GUARD) */
	if ((w & BBD_RMASK) == OUTPUT_DMA_SIZE) {
		r[BBD_RING] = r[0];
		ringR[BBD_RING] = ringR[0];
	}
	s->rp = rp;
	s->p = p;
	s->o = o;
}

/*
 * bbd_tapB: a tap with no write (the spike's cho_monoB): the mid form's
 * right side on ring R, after pass A wrote the block; dry and output in x.
 */
BBD_LOOP static void bbd_tapB(BbdSide *s, int16_t *x, const uint32_t gk)
{
	const int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t o = s->o;
	int16_t *const end = x + OUTPUT_DMA_SIZE;

	do {
		const int32_t xi = *x;
		const int32_t t = bbd_tap(r, rp);

		o = bbd_smlawt(o - t, kk, t);
		*x++ = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(xi << 1, gk, xi)));
		rp += inc;
	} while (x != end);
	s->rp = rp;
	s->o = o;
}

/*
 * The half-rate Colloid loops (S099 P1 review, F1: C3; BBD_COL_HALF_RATE).
 *
 * What:       one pass a channel, two output samples per ring sample. Per
 *             output pair n0, n1:
 *               pre pole at the full rate on x0 then x1 (p0, p1);
 *               write    ring[w & 1,023] = (p0 + p1) / 2 (the mean: a 2-tap
 *                        decimator, its zero at 22 kHz);
 *               tap      t = bbd_tap(ring, rp) (x 2), rp in ring samples;
 *               post     o = post(o, (tq + t) / 2) -> out0 (the linear
 *                        interpolation between this and the previous tap);
 *                        o = post(o, t) -> out1; tq = t;
 *               out      x (gd) + o / 2 x gw, as the full-rate loops (the dry
 *                        at the full rate, exact).
 *             w counts ring samples: it is a multiple of BBD_HALF_BLOCK (16) at
 *             every block start, so the loop ends when w & 15 is 0 again and
 *             the block that wrote index 0 ends with w & 1,023 == 16 (the
 *             guard refresh).
 * Why:        F1 (S099 P1 review, §15): the write, the tap and its
 *             interpolation run once per two outputs; the pole and the gains
 *             keep the full rate, so the dry is untouched and the wet's band
 *             (already below the post pole's 5-9 kHz) is unchanged below
 *             about 9 kHz. The guard and delay rules hold in ring samples: the
 *             shortest delay, 65 output samples, is 32.5 ring samples, more
 *             than the 17 the guard and the mid form's pass B need.
 * Requires:   w % BBD_HALF_BLOCK == 0.
 */
BBD_LOOP static void bbd_sideH(BbdSide *s, int16_t *x, uint32_t w, const uint32_t gk)
{
	int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t p = s->p, o = s->o, tq = s->tq;

	do {
		const int32_t x0 = x[0], x1 = x[1];
		const int32_t p0 = bbd_smlawb(p - x0, kk, x0);

		p = bbd_smlawb(p0 - x1, kk, x1);
		r[w & BBD_RMASK] = (int16_t)((p0 + p) >> 1);
		{
			const int32_t t = bbd_tap(r, rp);
			const int32_t th = (tq + t) >> 1;

			o = bbd_smlawt(o - th, kk, th);
			x[0] = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(x0 << 1, gk, x0)));
			o = bbd_smlawt(o - t, kk, t);
			x[1] = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(x1 << 1, gk, x1)));
			tq = t;
		}
		x += 2;
		w++;
		rp += inc;
	} while ((w & (BBD_HALF_BLOCK - 1u)) != 0u);
	if ((w & BBD_RMASK) == BBD_HALF_BLOCK)
		r[BBD_RING] = r[0];
	s->rp = rp;
	s->p = p;
	s->o = o;
	s->tq = tq;
}

/* bbd_midH: the mid form's pass A at half rate (bbd_midA()'s rules: the mid
 * into both rings, tap L; bbd_sideH()'s pair). */
BBD_LOOP static void bbd_midH(BbdSide *s, int16_t *ringR, int16_t *xL, const int16_t *xR,
                              uint32_t w, const uint32_t gk)
{
	int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t p = s->p, o = s->o, tq = s->tq;

	do {
		const int32_t l0 = xL[0], l1 = xL[1];
		const int32_t m0 = (l0 + xR[0]) >> 1;
		const int32_t m1 = (l1 + xR[1]) >> 1;
		const int32_t p0 = bbd_smlawb(p - m0, kk, m0);

		p = bbd_smlawb(p0 - m1, kk, m1);
		{
			const int16_t q = (int16_t)((p0 + p) >> 1);

			r[w & BBD_RMASK] = q;
			ringR[w & BBD_RMASK] = q;
		}
		{
			const int32_t t = bbd_tap(r, rp);
			const int32_t th = (tq + t) >> 1;

			o = bbd_smlawt(o - th, kk, th);
			xL[0] = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(l0 << 1, gk, l0)));
			o = bbd_smlawt(o - t, kk, t);
			xL[1] = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(l1 << 1, gk, l1)));
			tq = t;
		}
		xL += 2;
		xR += 2;
		w++;
		rp += inc;
	} while ((w & (BBD_HALF_BLOCK - 1u)) != 0u);
	if ((w & BBD_RMASK) == BBD_HALF_BLOCK) {
		r[BBD_RING] = r[0];
		ringR[BBD_RING] = ringR[0];
	}
	s->rp = rp;
	s->p = p;
	s->o = o;
	s->tq = tq;
}

/* bbd_tapBH: the mid form's right side at half rate (bbd_tapB()'s rules on
 * ring R; bbd_sideH()'s pair). */
BBD_LOOP static void bbd_tapBH(BbdSide *s, int16_t *x, const uint32_t gk)
{
	const int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t o = s->o, tq = s->tq;
	int16_t *const end = x + OUTPUT_DMA_SIZE;

	do {
		const int32_t x0 = x[0], x1 = x[1];
		const int32_t t = bbd_tap(r, rp);
		const int32_t th = (tq + t) >> 1;

		o = bbd_smlawt(o - th, kk, th);
		x[0] = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(x0 << 1, gk, x0)));
		o = bbd_smlawt(o - t, kk, t);
		x[1] = bbd_ssat16(bbd_smlawt(o, gk, bbd_smlawb(x1 << 1, gk, x1)));
		tq = t;
		x += 2;
		rp += inc;
	} while (x != end);
	s->rp = rp;
	s->o = o;
	s->tq = tq;
}

/*
 * bbd_alkA: the Alkaline's pass A (mono in, draft §4.5 and §5.2): the dry
 * copied to xR first (pass B's dry and output block); the pre pole; the BBD
 * input gain (Q13, x1 .. x4, cdv) into a hard clip at int16 (no compander:
 * a loud input distorts, draft §1.1); tap L; two post poles (a 12 dB wet,
 * Q-12); the L output. Requires w % OUTPUT_DMA_SIZE == 0.
 */
BBD_LOOP static void bbd_alkA(BbdSide *s, int16_t *xL, int16_t *xR, uint32_t w,
                              const uint32_t gk, const uint32_t gDrv)
{
	int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t p = s->p, o = s->o, o2 = s->o2;

	do {
		const int32_t xi = *xL;
		const int32_t x2 = xi << 1;

		*xR++ = (int16_t)xi;
		p = bbd_smlawb(p - xi, kk, xi);
		/* p x gain (Q13, x1 .. x4): (8 p x g) >> 16 = p g / 8192, clipped */
		r[w & BBD_RMASK] = bbd_ssat16(bbd_smulwb(p << 3, gDrv));
		{
			const int32_t t = bbd_tap(r, rp);

			o = bbd_smlawt(o - t, kk, t);
			o2 = bbd_smlawt(o2 - o, kk, o);
		}
		*xL++ = bbd_ssat16(bbd_smlawt(o2, gk, bbd_smlawb(x2, gk, xi)));
		w++;
		rp += inc;
	} while ((w & (OUTPUT_DMA_SIZE - 1u)) != 0u);
	/* this block wrote index 0: w was a multiple of 32 at the block start,
	 * so the block that wrote 0..31 ends with w & 1023 == 32 (the spike's
	 * (w & 1023) < 32 refreshed it one block early, with the previous
	 * cycle's sample; CH-GUARD). Testing the end count, not w - 1, keeps
	 * the loop from carrying a copy of w (S099 P1 review) */
	if ((w & BBD_RMASK) == OUTPUT_DMA_SIZE)
		r[BBD_RING] = r[0];
	s->rp = rp;
	s->p = p;
	s->o = o;
	s->o2 = o2;
}

/* bbd_alkB: the Alkaline's right side: tap R on the one ring, two post
 * poles, the dry from x (pass A's copy). */
BBD_LOOP static void bbd_alkB(BbdSide *s, int16_t *x, const uint32_t gk)
{
	const int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t o = s->o, o2 = s->o2;
	int16_t *const end = x + OUTPUT_DMA_SIZE;

	do {
		const int32_t xi = *x;
		const int32_t t = bbd_tap(r, rp);

		o = bbd_smlawt(o - t, kk, t);
		o2 = bbd_smlawt(o2 - o, kk, o);
		*x++ = bbd_ssat16(bbd_smlawt(o2, gk, bbd_smlawb(xi << 1, gk, xi)));
		rp += inc;
	} while (x != end);
	s->rp = rp;
	s->o = o;
	s->o2 = o2;
}

/*
 * The half-rate Alkaline loops (S101, user 2026-11-21: the Colloid's
 * half-rate form on the Advanced Alkaline too; BBD_ALK_HALF_RATE).
 *
 * What:       bbd_alkA() / bbd_alkB() with the ring at half the sample rate,
 *             in bbd_sideH()'s pattern. Per output pair x0, x1:
 *               dry      xR[0..1] = x0, x1 (pass B's dry, as bbd_alkA());
 *               pre pole at the full rate on x0 then x1 (p0, p1);
 *               write    ring[w & 1,023] = clip((p0 + p1) / 2 x the BBD
 *                        drive) (the mean of the pair: the 2-tap decimator of
 *                        the Colloid's form; the drive and the hard clip act
 *                        on that one ring sample);
 *               tap      t = bbd_tap(ring, rp) (x 2), rp in ring samples;
 *               post     both post poles at the full rate: on (tq + t) / 2
 *                        for out0 (the interpolation between this and the
 *                        previous tap), then on t for out1; tq = t;
 *               out      x (gd) + o2 / 2 x gw, as bbd_alkA() (the dry exact).
 *             The work is split in two loops (S101, measured: one loop
 *             spilled): bbd_alkWH() writes (the dry copy, the pre pole, the
 *             drive and clip, the ring) and bbd_alkTH() taps one side (the
 *             tap, both post poles, the output); pass A is both on the left
 *             (bbd_alkAH()), pass B bbd_alkTH() on the right, on the same
 *             (one) ring with pass A's dry copy. The operations and their
 *             order per state are those of the one loop: the same output.
 *             w counts ring samples (16 a block), as for the Colloid.
 * Why:        the Advanced Alkaline was the one chorus at full rate (S101
 *             device probe: +2.3-2.7k cycles a block over the Basic
 *             Alkaline). The write, the drive, the clip and the tap now run
 *             once per two outputs.
 * Sound:      the Colloid's C3 trade (BbdChorus.h): the wet above about
 *             11 kHz folds and images; the BBD clip's harmonics are made at
 *             the ring's 22 kHz rate, so they fold around 11 kHz; the dry is
 *             exact (law CH-MIX0's form, CH-ALK). Laws CH-AHALF bound the
 *             level, images and folds against the full-rate form.
 * Requires:   w % BBD_HALF_BLOCK == 0. The (p0 + p1) << 2 is the mean x 8
 *             of bbd_alkA()'s p << 3 without the mean's floor (|p| < 2^15:
 *             no overflow).
 */
BBD_LOOP static void bbd_alkWH(BbdSide *s, const int16_t *xL, int16_t *xR, uint32_t w,
                               const uint32_t gDrv)
{
	int16_t *const r = s->ring;
	const uint32_t kk = s->kk;
	int32_t p = s->p;

	do {
		const int32_t x0 = xL[0], x1 = xL[1];
		const int32_t p0 = bbd_smlawb(p - x0, kk, x0);

		xR[0] = (int16_t)x0;
		xR[1] = (int16_t)x1;
		p = bbd_smlawb(p0 - x1, kk, x1);
		r[w & BBD_RMASK] = bbd_ssat16(bbd_smulwb((p0 + p) << 2, gDrv));
		xL += 2;
		xR += 2;
		w++;
	} while ((w & (BBD_HALF_BLOCK - 1u)) != 0u);
	/* this block wrote index 0 (w & 1,023 == 16 at its end; CH-GUARD) */
	if ((w & BBD_RMASK) == BBD_HALF_BLOCK)
		r[BBD_RING] = r[0];
	s->p = p;
}

/* bbd_alkTH: one side's tap at half rate, in place on x (its dry): the tap
 * once per output pair, both post poles at the full rate on (tq + t) / 2
 * then t, the output gains. Pass A's left (after bbd_alkWH()) and pass B's
 * right (bbd_alkB()'s rules on the one ring). */
BBD_LOOP static void bbd_alkTH(BbdSide *s, int16_t *x, const uint32_t gk)
{
	const int16_t *const r = s->ring;
	uint32_t rp = s->rp;
	const uint32_t inc = s->inc;
	const uint32_t kk = s->kk;
	int32_t o = s->o, o2 = s->o2, tq = s->tq;
	int16_t *const end = x + OUTPUT_DMA_SIZE;

	do {
		const int32_t x0 = x[0], x1 = x[1];
		const int32_t t = bbd_tap(r, rp);
		const int32_t th = (tq + t) >> 1;

		o = bbd_smlawt(o - th, kk, th);
		o2 = bbd_smlawt(o2 - o, kk, o);
		x[0] = bbd_ssat16(bbd_smlawt(o2, gk, bbd_smlawb(x0 << 1, gk, x0)));
		o = bbd_smlawt(o - t, kk, t);
		o2 = bbd_smlawt(o2 - o, kk, o);
		x[1] = bbd_ssat16(bbd_smlawt(o2, gk, bbd_smlawb(x1 << 1, gk, x1)));
		tq = t;
		x += 2;
		rp += inc;
	} while (x != end);
	s->rp = rp;
	s->o = o;
	s->o2 = o2;
	s->tq = tq;
}

/* bbd_alkAH: the half-rate pass A, the write pass then the left tap (the
 * split keeps each loop inside the registers: S101 measured the one-loop
 * form at 60 a pair with a dozen stack accesses). Requires
 * w % BBD_HALF_BLOCK == 0. */
BBD_LOOP static void bbd_alkAH(BbdSide *s, int16_t *xL, int16_t *xR, const uint32_t w,
                               const uint32_t gk, const uint32_t gDrv)
{
	bbd_alkWH(s, xL, xR, w, gDrv);
	bbd_alkTH(s, xL, gk);
}

/*
 * The Juno modes and the var / dbl path (S099 P1; draft §1.1, §5.1; S099 P2:
 * one dpt row, BbdChorus.h).
 *
 * What:       bbdJuno[] per dpt 0 .. 2, the LFO rate (Hz), the centre delay
 *             and the full sweep depth (samples at 44,108 Hz):
 *               I     0.513 Hz, 154.6 +- 81.4  (1.66 .. 5.35 ms, Juno-60)
 *               II    0.863 Hz, the same
 *               1+2   9.75 Hz,  154.4 +- 8.8   (3.3 .. 3.7 ms)
 *             The continuous path's ends (dpt 3 .. 127, at rte's rate):
 *               var   154.6 +- 0 at dpt 3 .. 154.6 +- 81.4 at
 *                     BBD_DPT_VAR_FULL (65);
 *               dbl   662 (15 ms) +- 110 at 127: a wide doubler.
 * Why:        the Juno-60's measured table (pendragon-andyh), the Alpha
 *             Juno's variable rate (assumed, D-6), and the doubler that uses
 *             the rest of the 23 ms. Every point of the path keeps the delay
 *             inside BBD_D_MIN .. BBD_D_MAX (its lowest, c - depth, rises
 *             from 73.2 samples at var's full depth).
 */
typedef struct {
	float rateHz;
	float centre;
	float depth;
} bbd_mode_t;

static const bbd_mode_t bbdJuno[BBD_DPT_VAR] = {
	{ 0.513f, 154.6f, 81.4f  },   /* I */
	{ 0.863f, 154.6f, 81.4f  },   /* II */
	{ 9.75f,  154.4f, 8.8f   },   /* I+II */
};
#define BBD_VAR_CENTRE    154.6f
#define BBD_VAR_DEPTH     81.4f
#define BBD_DBL_CENTRE    662.0f
#define BBD_DBL_DEPTH     110.0f

/*
 * dpt's target (S099 P2): the rate (Hz), the centre and the sweep depth
 * (samples) for one dpt byte and rte byte, as BbdChorus.h describes. Per
 * block, a compare and at most two multiply-adds; dpt above 127 reads as 127.
 */
static inline __attribute__((always_inline)) void bbd_target(const uint8_t dpt,
                                                             const uint8_t rate,
                                                             float *hz, float *centre,
                                                             float *depth)
{
	const uint32_t d = (dpt > 127u) ? 127u : dpt;

	if (d < BBD_DPT_VAR) {
		*hz = bbdJuno[d].rateHz;
		*centre = bbdJuno[d].centre;
		*depth = bbdJuno[d].depth;
		return;
	}
	*hz = bbdRateHz[rate & 127u];
	if (d <= BBD_DPT_VAR_FULL) {
		*centre = BBD_VAR_CENTRE;
		*depth = BBD_VAR_DEPTH * (float)(d - BBD_DPT_VAR)
		         * (1.0f / (float)(BBD_DPT_VAR_FULL - BBD_DPT_VAR));
	} else {
		const float y = (float)(d - BBD_DPT_VAR_FULL)
		                * (1.0f / (float)(127u - BBD_DPT_VAR_FULL));

		*centre = BBD_VAR_CENTRE + y * (BBD_DBL_CENTRE - BBD_VAR_CENTRE);
		*depth = BBD_VAR_DEPTH + y * (BBD_DBL_DEPTH - BBD_VAR_DEPTH);
	}
}

/* the LFO's phase step per Hz per block: 32 / fs x 2^32 */
#define BBD_LFO_PH_PER_HZ  ((float)OUTPUT_DMA_SIZE * 4294967296.0f / REAL_FS)
/* the depth's slew per block (draft §2.2: a jump would blip the pitch) */
#define BBD_DEPTH_SLEW     0.125f
/* the centre's largest move per block, samples: at most half a sample per
 * sample, so a dpt change between I and dbl glides (about 31 blocks) with
 * no more than an octave of pitch bend */
#define BBD_CENTRE_STEP    16.0f

void bbdChorus_init(int16_t *unit, const uint8_t mono, const uint8_t dpt)
{
	BbdChorusState *const st = bbd_state(unit);
	float hz, centre, depth;
	int32_t dc;
	const uint32_t k = (uint32_t)(uint16_t)bbdKcTone[BBD_COL_TONE];
	uint32_t i;

	bbd_target(dpt, 0u, &hz, &centre, &depth);
	(void)hz;
	(void)depth;
	dc = (int32_t)(centre * 65536.0f);
	memset(unit, 0, FXBUF_VOICE_UNIT_BYTES);
	st->side[0].ring = unit;
	st->side[1].ring = mono ? unit : unit + BBD_RING_R_OFS;
	for (i = 0u; i < 2u; i++) {
		st->side[i].dEnd = dc;
		st->side[i].kk = k | (k << 16);
	}
	st->cNow = centre;
	st->gDrv = 8192u;     /* x1 */
	st->mono = mono;
	/* the rings' rate: the Colloid's by BBD_COL_HALF_RATE, the Alkaline's
	 * (mono) by BBD_ALK_HALF_RATE (S101: both half by default) */
	st->half = (uint8_t)(mono ? BBD_ALK_HALF_RATE : BBD_COL_HALF_RATE);
}

/*
 * One side's plan for the block (S099 P1; draft §2.2).
 *
 * What:       the delay d (output samples) clamped to BBD_D_MIN ..
 *             BBD_D_MAX; rp = (w << 16) - the previous block's end delay, in
 *             ring samples (halved when half: S099 P1 review, C3; exact at
 *             every block edge, so the read position cannot drift); inc =
 *             65,536 - (dEnd - dPrev) / 32 (the delay moves linearly across the block:
 *             any LFO shape costs only per block); the pre pole's 1 - k from
 *             tone (kPre, read once per block by the caller), the post
 *             pole's the larger of tone's and the tracking table's at this
 *             delay (the BBD's clock falls as the delay rises, so its band
 *             does).
 */
static inline __attribute__((always_inline)) void bbd_sidePlan(BbdSide *s, const uint32_t w,
                                                                const float d, const int32_t kPre,
                                                                const uint32_t half)
{
	const float dc = fminf(fmaxf(d, BBD_D_MIN), BBD_D_MAX);
	const int32_t dEnd = (int32_t)(dc * 65536.0f);
	/* the tracking table's index, the delay in samples / 8, from the Q16
	 * delay by one shift (S099 P1 review: no second float conversion) */
	const int32_t kTr = bbdKcTrack[((uint32_t)dEnd >> 19) & 127u];
	const int32_t kPost = (kTr > kPre) ? kTr : kPre;

	/* half rate: the delay in ring samples is dEnd / 2, and the step per ring
	 * sample (16 a block) is 65,536 - (dEnd - dPrev) / 2 / 16, the same
	 * expression as the full rate's (dEnd - dPrev) / 32 */
	s->rp = (w << 16) - ((uint32_t)s->dEnd >> half);
	s->inc = (uint32_t)(65536 - ((dEnd - s->dEnd) >> 5));
	s->dEnd = dEnd;
	s->kk = (uint32_t)(uint16_t)kPre | ((uint32_t)(uint16_t)kPost << 16);
}

_Static_assert(BBD_ALK_TONE == BBD_COL_TONE,
               "bbdChorus_control() uses one fixed wet tone for both engines");

void bbdChorus_control(int16_t *unit, const uint8_t dpt, const uint8_t rate,
                       const uint8_t mix, const uint8_t drive, const uint8_t width,
                       const uint8_t quiet)
{
	/*
	 * The block's control (S099 P1; draft §2.2, about 34 instructions in the
	 * spike plus the tables).
	 *
	 * What:       dpt's target (bbd_target(): the Juno modes at their own
	 *             rates, else the var / dbl path at rte's, S099 P2); the quiet
	 *             count; the triangle LFO (tri = 1 - 2 |t|, t the phase as
	 *             -1..1); the depth's 1/8 slew and the centre's step-limited
	 *             slew toward the target's; the delays L = c + depth
	 *             x tri, R = c - width x depth x tri (width +1 is the Juno's
	 *             inverted sweep, 0 an unswept R, -1 the same tap: a mono wet;
	 *             cwd on the Alkaline, fixed +1 on the Colloid); each side's
	 *             plan; the gains: bbdMixGain[cmx] (linear since S109 P3, was
	 *             equal power; cmx 0 the input alone, 127 the wet alone), the
	 *             wet gain held against the BBD drive
	 *             (bbdDrvInvQ15) so the drive only adds the clip.
	 * Why:        everything that shapes the sweep and the tone runs here, per
	 *             block, so the loops are the same for every mode (constant
	 *             CPU: a dpt value never skips work).
	 * Inputs:     the rows' bytes (each masked to 0..127; dpt clamped);
	 *             quiet (the host is silent this block).
	 * Outputs:    the state (sides, gains, LFO, slews, idleBlocks).
	 */
	BbdChorusState *const st = bbd_state(unit);
	float hz, centreT, depthT;
	const float wd = (float)(width & 127u) * (2.0f / 127.0f) - 1.0f;
	float t, tri;

	bbd_target(dpt, rate, &hz, &centreT, &depthT);
	/* S109 P2: held at BBD_TAIL_BLOCKS (was 0xFFFF): tailDone() tests that
	 * bound only; 2 instructions a block less (no 0xFFFF constant, no uxth) */
	st->idleBlocks = quiet ? (uint16_t)(st->idleBlocks + (st->idleBlocks < BBD_TAIL_BLOCKS)) : 0u;
	st->lfoPh += (uint32_t)(hz * BBD_LFO_PH_PER_HZ);
	t = (float)(int32_t)st->lfoPh * (1.0f / 2147483648.0f);
	tri = 1.0f - 2.0f * fabsf(t);
	st->depthNow += (depthT - st->depthNow) * BBD_DEPTH_SLEW;
	st->cNow += fminf(fmaxf(centreT - st->cNow, -BBD_CENTRE_STEP), BBD_CENTRE_STEP);
	{
		const float sw = st->depthNow * tri;
		/* S109 P2: the fixed wet tone (BBD_COL_TONE = BBD_ALK_TONE, 9 kHz;
		 * the cbw row went in S099 P2, the argument now too: a constant
		 * load in place of a stacked byte, its mask and an indexed load) */
		const int32_t kPre = bbdKcTone[BBD_COL_TONE];

		bbd_sidePlan(&st->side[0], st->w, st->cNow + sw, kPre, st->half);
		bbd_sidePlan(&st->side[1], st->w, st->cNow - wd * sw, kPre, st->half);
	}
	{
		const uint32_t gm = bbdMixGain[mix & 127u];
		const int32_t gw = (int32_t)(gm >> 16);
		const int32_t gwC = (gw * (int32_t)bbdDrvInvQ15[drive & 127u]) >> 15;

		st->gk = (gm & 0xFFFFu) | ((uint32_t)gwC << 16);
		st->gDrv = (uint32_t)(uint16_t)bbdDrvQ13[drive & 127u];
	}
}

void bbdChorus_renderColloid(int16_t *unit, int16_t *left, int16_t *right, const uint8_t src)
{
	/*
	 * The Colloid's chorus pass (S099 P1; draft §2.5).
	 *
	 * What:       csr mid: pass A writes the mid into both rings and taps L,
	 *             pass B taps R on ring R; R's pre-pole state follows the
	 *             mid's (a switch to L-R starts from it). csr L-R: each side's
	 *             own channel and ring. BBD_COL_HALF_RATE (S099 P1 review, C3):
	 *             the half-rate loops, the write count advancing 16 a block;
	 *             else the full-rate loops, 32 a block.
	 * Why:        the form is chosen once per block (a mode under the
	 *             constant-CPU rule); the slot is charged for L-R, the dearer.
	 *             Both forms write both rings, so a switch is seamless.
	 */
	BbdChorusState *const st = bbd_state(unit);

#if BBD_COL_HALF_RATE
	if (src == BBD_SRC_MID) {
		bbd_midH(&st->side[0], st->side[1].ring, left, right, st->w, st->gk);
		bbd_tapBH(&st->side[1], right, st->gk);
		st->side[1].p = st->side[0].p;
	} else {
		bbd_sideH(&st->side[0], left, st->w, st->gk);
		bbd_sideH(&st->side[1], right, st->w, st->gk);
	}
	st->w += BBD_HALF_BLOCK;
#else
	if (src == BBD_SRC_MID) {
		bbd_midA(&st->side[0], st->side[1].ring, left, right, st->w, st->gk);
		bbd_tapB(&st->side[1], right, st->gk);
		st->side[1].p = st->side[0].p;
	} else {
		bbd_sideD(&st->side[0], left, st->w, st->gk);
		bbd_sideD(&st->side[1], right, st->w, st->gk);
	}
	st->w += OUTPUT_DMA_SIZE;
#endif
}

void bbdChorus_renderAlkaline(int16_t *unit, int16_t *left, int16_t *right)
{
	/*
	 * The Alkaline's chorus pass (S099 P1; draft §4.5): the Alpha Juno's own
	 * topology, a mono voice into a stereo chorus; right is written from
	 * left's dry in pass A, then pass B makes it the right output.
	 * BBD_ALK_HALF_RATE (S101): the half-rate loops, the write count
	 * advancing 16 a block; else the full-rate loops, 32 a block. Pass B
	 * reads the one ring after pass A wrote the block: the shortest delay
	 * (32.5 ring samples at half rate) stays behind the 16 just written.
	 */
	BbdChorusState *const st = bbd_state(unit);

#if BBD_ALK_HALF_RATE
	bbd_alkAH(&st->side[0], left, right, st->w, st->gk, st->gDrv);
	bbd_alkTH(&st->side[1], right, st->gk);
	st->w += BBD_HALF_BLOCK;
#else
	bbd_alkA(&st->side[0], left, right, st->w, st->gk, st->gDrv);
	bbd_alkB(&st->side[1], right, st->gk);
	st->w += OUTPUT_DMA_SIZE;
#endif
}

uint8_t bbdChorus_tailDone(const int16_t *unit)
{
	return (uint8_t)(((const BbdChorusState *)(const void *)(unit + BBD_STATE_OFS))->idleBlocks
	                 >= BBD_TAIL_BLOCKS);
}
