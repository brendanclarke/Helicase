/* S109 P3 measurement only (scratch): candidate loops for the FX fixes, built with the
 * firmware's DSP flags and measured on the object (elf_looppath / elf_blockpath). */
#include "Core/DSP/Instruments/Chorus/AdvFx.c"

#define AP(v_, s_, a_) do { const float t_ = (a_) * (v_) + (s_); (s_) = (v_) - (a_) * t_; (v_) = t_; } while (0)

/* phaser, same-sign "phaser output" topology: wet = 0.5 (x + chain), mono, N stages */
#define PHS_MONO(NAME, NST)                                                              \
__attribute__((noinline)) void NAME(float *st, int16_t *l, int16_t *r)                    \
{                                                                                         \
	float s[8]; for (int k = 0; k < 8; k++) s[k] = st[k];                                \
	float y = st[8], a = st[9]; const float da = st[10], fbk = st[11], gd = st[12], gw = st[13]; \
	int16_t *const end = l + OUTPUT_DMA_SIZE;                                            \
	do {                                                                                  \
		const float x = (float)*l; float v = x + fbk * y;                                 \
		_Pragma("GCC unroll 8") for (int k = 0; k < NST; k++) AP(v, s[k], a);           \
		y = v;                                                                            \
		const int16_t o = adv_ssat16((int32_t)(gd * x + gw * (x + v)));                   \
		*l++ = o; *r++ = o; a += da;                                                      \
	} while (l != end);                                                                   \
	for (int k = 0; k < 8; k++) st[k] = s[k]; st[8] = y; st[9] = a;                      \
}
PHS_MONO(phs4_mono, 4)
PHS_MONO(phs6_mono, 6)
PHS_MONO(phs8_mono, 8)

/* stereo (Colloid): the chain on the mid, the same wet added to both sides */
#define PHS_ST(NAME, NST)                                                                \
__attribute__((noinline)) void NAME(float *st, int16_t *l, int16_t *r)                    \
{                                                                                         \
	float s[8]; for (int k = 0; k < 8; k++) s[k] = st[k];                                \
	float y = st[8], a = st[9]; const float da = st[10], fbk = st[11], gd = st[12], gw = st[13]; \
	int16_t *const end = l + OUTPUT_DMA_SIZE;                                            \
	do {                                                                                  \
		const float xl = (float)*l, xr = (float)*r, m = 0.5f * (xl + xr);                \
		float v = m + fbk * y;                                                            \
		_Pragma("GCC unroll 8") for (int k = 0; k < NST; k++) AP(v, s[k], a);           \
		y = v; const float w = gw * (m + v);                                              \
		*l++ = adv_ssat16((int32_t)(gd * xl + w)); *r++ = adv_ssat16((int32_t)(gd * xr + w)); \
		a += da;                                                                          \
	} while (l != end);                                                                   \
	for (int k = 0; k < 8; k++) st[k] = s[k]; st[8] = y; st[9] = a;                      \
}
PHS_ST(phs4_st, 4)
PHS_ST(phs6_st, 6)
PHS_ST(phs8_st, 8)

/* audio-rate sweep: the coefficient from a per-sample triangle (a = a0 + a1 |tri|) */
#define PHS_AR(NAME, NST, STEREO)                                                        \
__attribute__((noinline)) void NAME(float *st, uint32_t *ph, int16_t *l, int16_t *r)      \
{                                                                                         \
	float s[8]; for (int k = 0; k < 8; k++) s[k] = st[k];                                \
	float y = st[8]; const float a0 = st[9], a1 = st[10], fbk = st[11], gd = st[12], gw = st[13]; \
	const uint32_t inc = ph[1]; uint32_t p = ph[0];                                       \
	int16_t *const end = l + OUTPUT_DMA_SIZE;                                            \
	do {                                                                                  \
		const int32_t t = (int32_t)p; const float a = a0 + a1 * (float)(t < 0 ? -t : t); \
		const float xl = (float)*l, xr = STEREO ? (float)*r : xl, m = STEREO ? 0.5f * (xl + xr) : xl; \
		float v = m + fbk * y;                                                            \
		_Pragma("GCC unroll 8") for (int k = 0; k < NST; k++) AP(v, s[k], a);           \
		y = v; const float w = gw * (m + v);                                              \
		*l++ = adv_ssat16((int32_t)(gd * xl + w)); *r++ = adv_ssat16((int32_t)(gd * xr + w)); \
		p += inc;                                                                         \
	} while (l != end);                                                                   \
	for (int k = 0; k < 8; k++) st[k] = s[k]; st[8] = y; ph[0] = p;                      \
}
PHS_AR(phs4_ar_mono, 4, 0)
PHS_AR(phs4_ar_st, 4, 1)
PHS_AR(phs6_ar_mono, 6, 0)
PHS_AR(phs6_ar_st, 6, 1)
PHS_AR(phs8_ar_mono, 8, 0)
PHS_AR(phs8_ar_st, 8, 1)

/* oct stereo with a real mix: (a) the equal-power table law, (b) a linear crossfade */
__attribute__((noinline)) void oct_st_mix(int16_t *unit, int16_t *left, int16_t *right)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit); int16_t *const ring = unit;
	const uint32_t gk = s->h.gk; const int32_t dph = s->dph; uint32_t w = s->w, ph = s->ph; int32_t sq = s->sq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;
	do {
		const int32_t l0 = left[0], l1 = left[1], r0 = right[0], r1 = right[1]; int32_t sh, si;
		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)((l0 + l1 + r0 + r1) >> 2);
		sh = ADV_OCT_SHIFT(ring, w, ph); si = sq + sh;
		left[0] = adv_mix(l0, si, gk); left[1] = adv_mix(l1, sh << 1, gk);
		right[0] = adv_mix(r0, si, gk); right[1] = adv_mix(r1, sh << 1, gk);
		sq = sh; left += 2; right += 2; w++; ph += (uint32_t)dph;
	} while (left != end);
	s->w = w; s->ph = ph; s->sq = sq;
}
static inline __attribute__((always_inline)) int16_t xf(int32_t x, int32_t wet2, uint32_t m)
{	/* x + (wet - x) m: m Q15 in the low half */
	return adv_ssat16(adv_smlawb(wet2 - (x << 1), m, x));
}
__attribute__((noinline)) void oct_st_xf(int16_t *unit, int16_t *left, int16_t *right)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit); int16_t *const ring = unit;
	const uint32_t m = s->gkw; const int32_t dph = s->dph; uint32_t w = s->w, ph = s->ph; int32_t sq = s->sq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;
	do {
		const int32_t l0 = left[0], l1 = left[1], r0 = right[0], r1 = right[1]; int32_t sh, si;
		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)((l0 + l1 + r0 + r1) >> 2);
		sh = ADV_OCT_SHIFT(ring, w, ph); si = sq + sh;
		left[0] = xf(l0, si, m); left[1] = xf(l1, sh << 1, m);
		right[0] = xf(r0, si, m); right[1] = xf(r1, sh << 1, m);
		sq = sh; left += 2; right += 2; w++; ph += (uint32_t)dph;
	} while (left != end);
	s->w = w; s->ph = ph; s->sq = sq;
}
__attribute__((noinline)) void oct_mono_xf(int16_t *unit, int16_t *left, int16_t *right)
{
	AdvOct *const s = ADV_STATE(AdvOct, unit); int16_t *const ring = unit;
	const uint32_t m = s->gkw; const int32_t dph = s->dph; uint32_t w = s->w, ph = s->ph; int32_t sq = s->sq;
	int16_t *const end = left + OUTPUT_DMA_SIZE;
	do {
		const int32_t x0 = left[0], x1 = left[1]; int32_t sh; int16_t o0, o1;
		ring[w & (ADV_OCT_RING - 1u)] = (int16_t)((x0 + x1) >> 1);
		sh = ADV_OCT_SHIFT(ring, w, ph);
		o0 = xf(x0, sq + sh, m); o1 = xf(x1, sh << 1, m);
		left[0] = o0; left[1] = o1; right[0] = o0; right[1] = o1;
		sq = sh; left += 2; right += 2; w++; ph += (uint32_t)dph;
	} while (left != end);
	s->w = w; s->ph = ph; s->sq = sq;
}

/* the cmb mono loop with the mix gains ramped per sample (packed int16 pair, SADD16) */
static inline __attribute__((always_inline)) uint32_t sadd16(uint32_t a, uint32_t b)
{ uint32_t r; __asm__ ("sadd16 %0, %1, %2" : "=r"(r) : "r"(a), "r"(b)); return r; }
__attribute__((noinline)) void cmb_mono_ramp(int16_t *unit, int16_t *left, int16_t *right, uint32_t gstep)
{
	AdvCmb *const s = ADV_STATE(AdvCmb, unit); int16_t *const ring = unit;
	uint32_t gk = s->h.gk; const uint32_t fbq = s->fbq, kd = s->kd;
	const uint32_t stepq = 65536u - (uint32_t)s->sq; uint32_t w = s->w;
	uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq; int32_t lp = s->lp;
	int16_t *const end = left + OUTPUT_DMA_SIZE;
	do {
		const int32_t x = *left; const int32_t d = ADV_RING_READ(ring, ADV_CMB_RING - 1u, posq); int16_t o;
		lp = adv_smlawb((d - lp) << 1, kd, lp);
		ring[w & (ADV_CMB_RING - 1u)] = adv_ssat16(x + adv_smulwb(lp << 1, fbq));
		o = adv_mix(x, d << 1, gk); *left++ = o; *right++ = o;
		w++; posq += stepq; gk = sadd16(gk, gstep);
	} while (left != end);
	s->w = w; s->tq += (uint32_t)(s->sq * (int32_t)OUTPUT_DMA_SIZE); s->lp = lp; s->h.gk = gk;
}

/* the fold kernels fused with the mix, mono (Alkaline) and stereo (Colloid), depth ramped */
#define FOLDTRI(d_, x_, b_) ({ const int32_t w_ = adv_smlawb((d_), (uint32_t)(x_), (b_)); \
	const int32_t f_ = (int32_t)((uint32_t)w_ << 8) >> 8; (f_ < 0) ? -f_ : f_; })
static inline __attribute__((always_inline)) int32_t k_sin(int32_t d, int32_t x, int32_t b, const float *k)
{ const float t = (float)(FOLDTRI(d, x, b) - 4194304); const float t2 = t * t;
  return (int32_t)(t * (k[0] + t2 * (k[1] + k[2] * t2)) - k[3]); }
static inline __attribute__((always_inline)) int32_t k_asn(int32_t d, int32_t x, const float *k)
{ const float t = (float)(FOLDTRI(d, x, 4194304) - 4194304); const float t2 = t * t;
  return (int32_t)(t * (k[0] + t2 * (k[1] + k[2] * t2)) + k[3] * t2); }
static inline __attribute__((always_inline)) int32_t k_chb(float dk, int32_t x, const float *k)
{ const float u = (float)x * dk; return (int32_t)(u * (k[0] - k[1] * (u * u))); }
static inline __attribute__((always_inline)) int32_t k_fd2(int32_t d, int32_t x, int32_t r6, int32_t g)
{ const int32_t y1 = FOLDTRI(d, x, 4194304) - 4194304; const int32_t w2 = ((y1 * r6) >> 6) + 4194304;
  const int32_t f = (int32_t)((uint32_t)w2 << 8) >> 8; return (int32_t)(((int64_t)(((f < 0) ? -f : f) - 4194304) * g) >> 32); }

#define FOLD_MONO(NAME, EXPR, RAMP)                                                       \
__attribute__((noinline)) void NAME(int32_t *p, const float *k, int16_t *l, int16_t *r)   \
{ int32_t d = p[0]; const int32_t ds = p[1], b = p[2], g = p[3]; const uint32_t gk = (uint32_t)p[4]; \
  float dk = k[4]; const float dks = k[5]; (void)b; (void)g; (void)dk; (void)dks;          \
  int16_t *const end = l + OUTPUT_DMA_SIZE;                                              \
  do { const int32_t x = *l; const int32_t y = EXPR; const int16_t o = adv_mix(x, y << 1, gk); \
       *l++ = o; *r++ = o; RAMP; } while (l != end); p[0] = d; }
#define FOLD_ST(NAME, EXPRL, EXPRR, RAMP)                                                 \
__attribute__((noinline)) void NAME(int32_t *p, const float *k, int16_t *l, int16_t *r)   \
{ int32_t d = p[0]; const int32_t ds = p[1], b = p[2], g = p[3]; const uint32_t gk = (uint32_t)p[4]; \
  float dk = k[4]; const float dks = k[5]; (void)b; (void)g; (void)dk; (void)dks;          \
  int16_t *const end = l + OUTPUT_DMA_SIZE;                                              \
  do { const int32_t xl = *l, xr = *r; const int32_t yl = EXPRL, yr = EXPRR;              \
       *l++ = adv_mix(xl, yl << 1, gk); *r++ = adv_mix(xr, yr << 1, gk); RAMP; } while (l != end); p[0] = d; }
FOLD_MONO(f_sin_m, k_sin(d, x, b, k), d += ds)
FOLD_ST(f_sin_s, k_sin(d, xl, b, k), k_sin(d, xr, b, k), d += ds)
FOLD_MONO(f_asn_m, k_asn(d, x, k), d += ds)
FOLD_ST(f_asn_s, k_asn(d, xl, k), k_asn(d, xr, k), d += ds)
FOLD_MONO(f_chb_m, k_chb(dk, x, k), dk += dks)
FOLD_ST(f_chb_s, k_chb(dk, xl, k), k_chb(dk, xr, k), dk += dks)
FOLD_MONO(f_fd2_m, k_fd2(d, x, b, g), d += ds)
FOLD_ST(f_fd2_s, k_fd2(d, xl, b, g), k_fd2(d, xr, b, g), d += ds)

/* the same-sign phaser as a gain law on the existing form: L = gd xl + gw v, R = gd xr + gw v */
#define PHS_ST2(NAME, NST, AR)                                                           \
__attribute__((noinline)) void NAME(float *st, uint32_t *ph, int16_t *l, int16_t *r)      \
{                                                                                         \
	float s[8]; for (int k = 0; k < 8; k++) s[k] = st[k];                                \
	float y = st[8], a = st[9]; const float da = st[10], fbk = st[11], gd = st[12], gw = st[13], a1 = st[14]; \
	const uint32_t inc = ph[1]; uint32_t p = ph[0];                                       \
	int16_t *const end = l + OUTPUT_DMA_SIZE;                                            \
	do {                                                                                  \
		if (AR) { const int32_t t = (int32_t)p; a = st[9] + a1 * (float)(t < 0 ? -t : t); p += inc; } \
		const float xl = (float)*l, xr = (float)*r;                                       \
		float v = 0.5f * (xl + xr) + fbk * y;                                             \
		_Pragma("GCC unroll 8") for (int k = 0; k < NST; k++) AP(v, s[k], a);           \
		y = v;                                                                            \
		*l++ = adv_ssat16((int32_t)(gd * xl + gw * v)); *r++ = adv_ssat16((int32_t)(gd * xr + gw * v)); \
		if (!AR) a += da;                                                                 \
	} while (l != end);                                                                   \
	for (int k = 0; k < 8; k++) st[k] = s[k]; st[8] = y; st[9] = a; ph[0] = p;           \
}
PHS_ST2(p4s, 4, 0)
PHS_ST2(p6s, 6, 0)
PHS_ST2(p8s, 8, 0)
PHS_ST2(p4s_ar, 4, 1)

/* half rate (one chain step per output pair), the chain on the pair's mean, outputs
 * interpolated as the chorus's half-rate form; the coefficient per pair (audio-rate) */
#define PHS_HALF(NAME, NST, STEREO)                                                      \
__attribute__((noinline)) void NAME(float *st, uint32_t *ph, int16_t *l, int16_t *r)      \
{                                                                                         \
	float s[8]; for (int k = 0; k < 8; k++) s[k] = st[k];                                \
	float y = st[8], vq = st[9]; const float a0 = st[10], a1 = st[11], fbk = st[12], gd = st[13], gw = st[14]; \
	const uint32_t inc = ph[1]; uint32_t p = ph[0];                                       \
	int16_t *const end = l + OUTPUT_DMA_SIZE;                                            \
	do {                                                                                  \
		const int32_t t = (int32_t)p; const float a = a0 + a1 * (float)(t < 0 ? -t : t); \
		const float l0 = (float)l[0], l1 = (float)l[1];                                   \
		const float r0 = STEREO ? (float)r[0] : l0, r1 = STEREO ? (float)r[1] : l1;       \
		float v = (STEREO ? 0.25f * (l0 + l1 + r0 + r1) : 0.5f * (l0 + l1)) + fbk * y;   \
		_Pragma("GCC unroll 8") for (int k = 0; k < NST; k++) AP(v, s[k], a);           \
		y = v; const float wi = gw * 0.5f * (vq + v), wv = gw * v; vq = v;               \
		l[0] = adv_ssat16((int32_t)(gd * l0 + wi)); l[1] = adv_ssat16((int32_t)(gd * l1 + wv)); \
		r[0] = adv_ssat16((int32_t)(gd * r0 + wi)); r[1] = adv_ssat16((int32_t)(gd * r1 + wv)); \
		l += 2; r += 2; p += inc;                                                         \
	} while (l != end);                                                                   \
	for (int k = 0; k < 8; k++) st[k] = s[k]; st[8] = y; st[9] = vq; ph[0] = p;          \
}
PHS_HALF(h4s, 4, 1)
PHS_HALF(h6s, 6, 1)
PHS_HALF(h8s, 8, 1)
PHS_HALF(h8m, 8, 0)
