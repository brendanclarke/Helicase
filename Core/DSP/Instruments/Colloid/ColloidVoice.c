/*
 * ColloidVoice.c - the Colloid voice engine (S095 P2; S095 P3 follow-ups).
 * See ColloidVoice.h. Behaviour: S095_P2_DRAFT_COLLOID.md §1-§5, as amended
 * by S095_P3_COLLOID_FOLLOW_UPS.md (F2-F10).
 */
#include <math.h>
#include <stddef.h>      /* offsetof (S096 P2 F5) */
#include <string.h>
#include "ColloidVoice.h"
#include "ColloidOsc.h"
#include "ColloidTables.h"
#include "AlkalineControl.h"    /* alk_log2f(), alk_exp2f(), ALK_LOG2E (S093 P3 fast maths) */
#include "AlkalinePostTables.h" /* alkOvdGain/alkOvdMakeup/alkToneC (S095 P3 F10: the Alkaline's post law) */
#include "wavetable.h"          /* sine_table, sawTable, recTable, triTable */
#include "oscPwmTables.h"       /* the S094 P4 width law: D, levels, warp W/Ra/Rb, Tri lift */
#include "oscChopTables.h"      /* S099 P1: the R-S curve, gate gains, mean and level */
#include "MidiPitch.h"          /* midiPitch_detune(), MIDI_DEFAULT_TRIGGER_NOTE */
#include "modulationNode.h"     /* velocityModulators[], modNode_updateValue() */
#include "InstrumentManager.h"  /* instrumentManager_applyVelocityModulationTarget() */
#include "sequencer.h"          /* seq_isRunning() (read only) */
#include "random.h"             /* GetRngValue(): col_rngSeed() and the S096 P3 noise */

/*
 * Control constants (S095 P2). The "by ear" values (C-D12/C-D14/C-D15 and
 * the ranges of H.3) are first settings, set in the listening step and
 * recorded there.
 *
 * COL_LOG2_440        log2(440 Hz): the A4 anchor of the pitch formula.
 * COL_CUT_BASE_HZ     the cutoff law's 0: 20 Hz.
 * COL_CUT_ST_MAX      the cutoff law's top in semitones above 20 Hz: 115.7
 *                     = 15,963 Hz, where the Pade tangent below is still
 *                     within 0.4 % of tan() (0.82 at 18 kHz, its pole at
 *                     0.503 fs); the filter envelope is clamped to it too.
 * COL_PI_OVER_FS      pi / fs: the prewarp argument per Hz.
 * COL_SLEW            the per-block one-pole on the cutoff and the damping
 *                     (SVF_recalcFreqSlew()'s 0.28: about 3.5 blocks).
 * COL_K_SPAN          k = 2 - 1.95 res: k's floor 0.05 bounds the Q (about 20).
 * COL_FENV_ST         fam at either end moves both cutoffs the whole cutoff
 *                     range (COL_CUT_ST_MAX, 115.7 semitones: 20 Hz to
 *                     15,963 Hz) at envelope level 1, so a full-depth
 *                     envelope sweeps from the bottom to the top from cut 0
 *                     (S096 P2 F2; it was 72 semitones, 6 octaves: from cut
 *                     0 a full sweep stopped near 1.3 kHz).
 * COL_DRIVE_OCT       drv 0..1 -> the drive gain 2^(4 drv) = x1..x16.
 * COL_CLIP            the drive's input clamp: the cubic below is monotonic
 *                     up to 1.5, where it reaches exactly 1.0.
 * COL_CUBIC           4/27: y = x - (4/27) x^3, the division-free soft clip.
 * COL_OUT_SCALE       full scale of the int16 output stores.
 * COL_EG_ATTACK_AIM   the attack aims at 1.2 and stops at 1.0: a finite
 *                     attack with the analogue curve.
 * COL_EG_SETTLE       a decay within 0.01 of its sustain level is settled.
 * COL_EG_IDLE_LEVEL   a release below 1e-4 ends (the ampEnvelopeQuiet()
 *                     threshold).
 * COL_DETUNE_MAX_OCT  dtn 127 spreads +-250 cents (S095 P3 F5, x5 of P2's
 *                     50): 250 / 1200 octave, applied in log2 with the
 *                     slewed pitch, so it is exact at any amount.
 * COL_SPREAD_GAIN     spr's home positions x5 (S095 P3 F6).
 * COL_MOT_DEPTH_MAX   mot's depth law 3.0 x sqrt(mot): P2's 0.6 (C-D15) x5
 *                     (S095 P3 F6, Q3: the depth only, the rate unchanged).
 *                     Past +-1 the positions are shaped by the cubic edge
 *                     (Q4): they crowd the edges and keep moving.
 * COL_MOT_RATE_MIN_HZ mot's rate law 0.05 Hz x 40^mot: 0.05 .. 2 Hz.
 * COL_MOT_RATE_OCT    log2(40).
 * COL_MOT_PHASE_PER_HZ one block's motion phase step per Hz: 32 / fs x 2^32.
 * COL_INC_PER_HZ      an oscillator's phase step per Hz: 2^32 / fs.
 * COL_F_MAX           no oscillator above 0.45 fs (an interval up to +63
 *                     semitones on a high note must not wrap the step).
 * COL_W_LOG2_LO       log2(80 Hz): w(f) is 0 at and below 80 Hz (C-D14).
 * COL_W_OCTAVES       w(f) rises over 3 octaves: 1 at and above 640 Hz.
 * COL_NORM_WAV/PWM    the bus into the drive, 1 / (full scale x sqrt(N)):
 *                     detuned free-running oscillators add by power (C-D12).
 *                     S095 P3 F2: every pwm form is levelled to a 32,768 full
 *                     scale as the platform's store is (Saw and Rec by the
 *                     mean of oscPwmLevel*Q14[width] / 16,384 over the stack,
 *                     the warp forms at 1), so P2's Rec, which ran at half
 *                     (65,536), is now at the platform's level (+6 dB at
 *                     pos 0).
 * COL_HEADROOM        S095 P3 (device reports: "the oscillators are clipping
 *                     the filter stage", then "still clips"): x0.5 on the bus
 *                     into the filter drive. Free-running stacks add by power,
 *                     but their peaks run about 3.7 x their RMS; at
 *                     1 / (full scale x sqrt(N)) alone a 12-saw stack peaked
 *                     at 2.24 and 1.45 % of its samples hit the shaper's
 *                     +-1.5 clamp at drv 0. At x0.5 the peak is 1.12, inside
 *                     the clamp (-6 dB against P2). There is no make-up after
 *                     the filters: the shaper's output is at most +-1.0, full
 *                     scale, and any gain after it hard-clips a driven sound
 *                     at int16 (the first fix's x1.43 did: 49 % of a driven
 *                     patch's samples). drv (x1..x16) still drives the shaper
 *                     into saturation, which then tops out at full scale.
 * COL_PSP_GAIN/EXP    psp's curve (S095 P3 F7, Q9): k = 5 psp^1.393, so
 *                     k = 1 (P2's maximum: half a table, or 63.5 width
 *                     steps) at psp 40 and 5 at psp 127; offsets past the
 *                     range wrap (wtb) or fold (pwm).
 * COL_SLEW_STEP_MAX   slw 1: the pitch moves 1 octave per ms, as an octave
 *                     step per block (32 / fs / 1 ms) (S095 P3 F3, Q1).
 * COL_SLEW_OCT        slw 1..127 spans log2(10^4) octaves of rate: 1 ms to
 *                     10 s per octave, exponentially; slw 0 is instant.
 * COL_POST_WET_STEPS  the overdrive crossfades in over its first 8 steps
 *                     (S095 P3 F10): drive 0 is the dry signal exactly.
 * COL_P32_ZMAX        the overdrive's tanh: the Alkaline OTA's [3/2] Pade
 *                     z (27 + z^2) / (27 + 9 z^2) (DiodeLadder.c DL_P32*),
 *                     clamped at |z| = 3 where it reaches exactly 1.
 */
#define COL_LOG2_440          8.78135971f
#define COL_CUT_BASE_HZ       20.0f
#define COL_CUT_ST_MAX        115.7f
#define COL_PI_OVER_FS        (3.14159265f / REAL_FS)
#define COL_SLEW              0.28f
#define COL_K_SPAN            1.95f
#define COL_FENV_ST           COL_CUT_ST_MAX
#define COL_DRIVE_OCT         4.0f
#define COL_CLIP              1.5f
#define COL_CUBIC             (4.0f / 27.0f)
#define COL_OUT_SCALE         32767.0f
#define COL_EG_ATTACK_AIM     1.2f
#define COL_EG_SETTLE         0.01f
#define COL_EG_IDLE_LEVEL     1.0e-4f
#define COL_DETUNE_MAX_OCT    0.208333333f
#define COL_SPREAD_GAIN       5.0f
#define COL_MOT_DEPTH_MAX     3.0f
#define COL_MOT_RATE_MIN_HZ   0.05f
#define COL_MOT_RATE_OCT      5.32192809f
#define COL_MOT_PHASE_PER_HZ  ((float)OUTPUT_DMA_SIZE * 4294967296.0f / REAL_FS)
#define COL_INC_PER_HZ        (4294967296.0f / REAL_FS)
#define COL_F_MAX             (0.45f * REAL_FS)
#define COL_W_LOG2_LO         6.32192809f
#define COL_W_OCTAVES         3.0f
#if COL_OSC_COUNT == 12u
#define COL_INV_SQRT_COUNT    0.288675135f    /* 1 / sqrt(12) */
#elif COL_OSC_COUNT == 10u
#define COL_INV_SQRT_COUNT    0.316227766f    /* 1 / sqrt(10) */
#else
#error "COL_OSC_COUNT: add its 1 / sqrt(N) here"
#endif
#define COL_NORM_WAV          (COL_INV_SQRT_COUNT / 32768.0f)
/*
 * COL_NORM_PWM for the pulse forms' oscillators (S095 P5; S096 P2 F5).
 *
 * What:       1 / (full scale x sqrt(6)): six again since S096 P2 F5 (it was
 *             1 / sqrt(8) for S095 P5's eight). It is the pulse forms'
 *             (Saw/Rec) constant; COL_NORM_PWM_WARP below is the warp
 *             forms'.
 * Why:        the oscillators are free-running and detuned, so they add by
 *             power: 1 / sqrt(N) keeps the stack's level into the drive the
 *             same at any N (C-D12). The assert ties the constant to
 *             COL_PWM_COUNT, so a later count change cannot leave it stale.
 * Headroom:   the bound is all six oscillators at the same sign at once.
 *             With pos 0 the Rec stack is a square, |x| = 1 per oscillator,
 *             so the bound is sqrt(6) x COL_HEADROOM 0.5 = 1.22. That is
 *             inside the drive's +-1.5 clamp at drv 0. The 12-oscillator
 *             stack's bound is sqrt(12) x 0.5 = 1.73.
 */
#define COL_NORM_PWM          (0.408248290f / 32768.0f)   /* 1 / sqrt(6) */
_Static_assert(COL_PWM_COUNT == 6u, "COL_NORM_PWM is 1 / sqrt(6)");
/*
 * COL_NORM_PWM_WARP for the six warp oscillators (S095 P5, user 2026-11-14).
 *
 * What:       1 / (full scale x sqrt(6)): pwm Tri renders
 *             COL_PWM_WARP_COUNT (6) oscillators (ColloidVoice.h; S099 P1
 *             §15.10: pwm Sin, the other warp form, dropped).
 * Why:        the same power rule as COL_NORM_PWM, for the warp count, so a
 *             Tri <-> Saw/Rec change keeps the stack's level into the
 *             drive. The value is the S095 P3 constant (six for every form).
 * Headroom:   six warp oscillators at the same sign: sqrt(6) x 0.5 = 1.22,
 *             inside the drive's +-1.5 clamp.
 */
#define COL_NORM_PWM_WARP     (0.408248290f / 32768.0f)   /* 1 / sqrt(6) */
_Static_assert(COL_PWM_WARP_COUNT == 6u, "COL_NORM_PWM_WARP is 1 / sqrt(6)");
/*
 * COL_NORM_SCAN for the wts scan (S096 P3 C2c, plan §3.5).
 *
 * What:       1 / (full scale x sqrt(COL_SCAN_COUNT)): 8 oscillators at
 *             1 / sqrt(8), or 6 at 1 / sqrt(6). The assert ties it to the
 *             count, as COL_NORM_PWM does.
 * Why:        the power rule (C-D12): the stack's level into the drive is the
 *             same at any count. The count is the P3c gate (8 if the pair
 *             loop is ≤ 52 instructions and the device run fits; else 6).
 */
#if COL_SCAN_COUNT == 8u
#define COL_INV_SQRT_SCAN     0.353553391f    /* 1 / sqrt(8) */
#elif COL_SCAN_COUNT == 6u
#define COL_INV_SQRT_SCAN     0.408248290f    /* 1 / sqrt(6) */
#else
#error "COL_SCAN_COUNT: add its 1 / sqrt(N) here"
#endif
#define COL_NORM_SCAN         (COL_INV_SQRT_SCAN / 32768.0f)
#define COL_HEADROOM          0.5f
#define COL_PSP_GAIN          5.0f
#define COL_PSP_EXP           1.39308169f
#define COL_SLEW_STEP_MAX     (((float)OUTPUT_DMA_SIZE / REAL_FS) / 0.001f)
#define COL_SLEW_OCT          13.2877124f
#define COL_POST_WET_STEPS    8u
#define COL_P32_ZMAX          3.0f
#define COL_SUB_BLOCK         8u          /* S096 P3: the filters' coefficient step (samples) */

/*
 * S096 P3 constants.
 *
 * COL_PENV_OCT        the pitch envelope's depth: pam's offset ((byte - 63)
 *                     / 63) x level x 2 octaves (S096 P3, decided Q7: 0.38
 *                     semitone per pam step at level 1).
 * COL_NOISE_ST_CENTRE the noise's narrow-band centre at tone 0: half the
 *                     cutoff law's span, 57.85 semitones above 20 Hz =
 *                     565 Hz (S096 P3 plan §3.4).
 * COL_NOISE_TRACK     the noise corners' note tracking at width 0: 0.85
 *                     (user, 2026-11-17: "somewhat behind"); it falls
 *                     linearly to 0 at width 127 (no tracking at all).
 * COL_NOISE_TRACK_REF the tracking's reference pitch, log2(130.813 Hz) = C3,
 *                     the init pitch (coa 48 at the default note 63): at C3
 *                     the corners sit where tone and width put them.
 * COL_NOISE_MAKEUP_W  the width make-up: mk = 1 + 5.07 (1 - w)^2. At tone 0
 *                     the two one-poles at width 0 (both at 565 Hz) pass an
 *                     equivalent noise bandwidth of 0.785 x 565 = 444 Hz
 *                     against 16,386 Hz for the full band at width 127:
 *                     sqrt(16,386 / 444) = 6.07, so mk(0) = 6.07 keeps the
 *                     noise's RMS; at w 0.5 the exact ratio gives 2.2, the
 *                     law 2.27 (user, 2026-11-17: width 0 is not "off").
 * COL_NOISE_STACK     the RNG's int16 to +-1.
 */
#define COL_PENV_OCT          2.0f        /* pam at an end: +-2 octaves at level 1 */
#define COL_NOISE_ST_CENTRE   (0.5f * COL_CUT_ST_MAX)   /* tone 0's narrow centre: ≈ 565 Hz */
#define COL_NOISE_TRACK       0.85f       /* note tracking at width 0 (none at 127) */
#define COL_NOISE_TRACK_REF   7.03135971f /* log2(130.813 Hz): C3, the init pitch */
#define COL_NOISE_MAKEUP_W    5.07f       /* width make-up: 1 + 5.07 (1 - w)^2 */
#define COL_SLEW2             0.4816f     /* 1 - (1 - COL_SLEW)^2: a corner updated every other block */
/* S103 P6: the mono mix's plateau margin (col_monoMixControl()): byte 63 of
 * spr gives kA = kB = 1 exactly despite the float row's rounding. */
#define COL_MONO_EPS          1.0e-4f
#define COL_NOISE_STACK       (1.0f / 32768.0f)  /* one RNG value to +-1 */

/* x clamped to 0..1 (descriptor floats are byte / 127, but an LFO or
 * velocity overlay may push them past either end). */
/*
 * The voice's draw generator (S095 P2, device fix).
 *
 * What:       col_rngSeed() mixes one hardware RNG read with a state that
 *             differs per call (the caller's free-running phase, or the voice's
 *             address at init) into a non-zero 32-bit seed; col_rngNext() is
 *             xorshift32 (x ^= x << 13; x ^= x >> 17; x ^= x << 5), one value
 *             per oscillator.
 * Why:        GetRngValue() returns RNG_DR as it is, without waiting for a new
 *             value (random.c: one every ~833 ns). Back-to-back calls in a
 *             loop return the same value many times, so the twelve per-
 *             oscillator draws of a trigger (frame and width spread) and the
 *             start phases at init were nearly identical: no spread, a
 *             phase-aligned stack. One hardware read seeds the trigger; the
 *             generator makes the twelve values distinct. These are control
 *             draws, not audio noise (the S073 rule that audio-rate noise uses
 *             the hardware RNG is untouched).
 * Inputs:     salt (any 32-bit value that differs between calls).
 * Accessors:  Colloid_initVoice(), Colloid_triggerVoice() (main loop).
 * Affiliates: tools/dsp_test modules/colloid.c law CO-RND.
 */
static inline uint32_t col_rngSeed(const uint32_t salt)
{
	const uint32_t s = (((uint32_t)(uint16_t)GetRngValue() << 16) | 0x5A5Au) ^ salt
	                 ^ 0x9E3779B9u;

	return s ? s : 0x9E3779B9u;   /* xorshift's one fixed point is 0 */
}

static inline uint32_t col_rngNext(uint32_t *s)
{
	uint32_t x = *s;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*s = x;
	return x;
}

/*
 * One hardware RNG word, inline (S096 P3 C2b; the noise).
 *
 * What:       the same read GetRngValue() performs (random.c: RNG_DR, no
 *             DRDY wait, truncated to int16), as an inline register load.
 *             The host build keeps GetRngValue() so its stub drives the laws.
 * Why:        the read sits in the per-sample filter loop; an out-of-line
 *             call there forces every live FP register to be spilled and
 *             reloaded around it (measured +47 instructions per sample for
 *             the noise instead of the plan's ~25). The character and the
 *             per-sample rate are unchanged: the same RNG data register, one
 *             read per sample, the full signed value (MEMORY.md DSP/RNG).
 * Range:      the low 16 bits of RNG_DR, as GetRngValue().
 * Accessors:  col_renderPar(), col_renderSer().
 */
static inline int16_t col_rngRead(void)
{
#if defined(__ARM_ARCH_7EM__)   /* Cortex-M7 firmware only (macOS arm64 also
                                 * defines __ARM_ARCH) */
	return (int16_t)(*(volatile uint32_t *)RNG_DR_ADDR);   /* random.h (F8) */
#else
	return GetRngValue();
#endif
}

static inline float col_clamp01(const float x)
{
	return fminf(fmaxf(x, 0.0f), 1.0f);
}

/*
 * tan(x) by the [3/2] Pade form x (15 - x^2) / (15 - 6 x^2) (S095 P2).
 *
 * What:       the same rational form as ResonantFilter.c fastTan(), one VDIV.
 * Why:        the prewarp g = tan(pi f / fs) per filter per block. fastTan()
 *             is an ITCM function with no header declaration; a local copy
 *             keeps the Colloid's control path in its own file.
 * Range:      x <= pi x 15,963 / fs = 1.137 (COL_CUT_ST_MAX): 0.4 % low there;
 *             the pole (x^2 = 2.5) is never reached.
 */
static inline float col_tanf(const float x)
{
	const float x2 = x * x;

	return x * (15.0f - x2) / (15.0f - 6.0f * x2);
}

/*
 * The drive: x' = clamp(x, +-1.5), y = x' - (4/27) x'^3 (draft §3).
 * A cubic soft clip with no division; 1.0 at the clamp. S095 P3 F6 (Q4)
 * also uses it as the stereo positions' edge: slope 1 at the centre, +-1
 * from |x| >= 1.5.
 */
static inline float col_drive(const float x)
{
	const float c = fminf(fmaxf(x, -COL_CLIP), COL_CLIP);

	return c - COL_CUBIC * c * c * c;
}

/*
 * The psp curve (S095 P3 F7, Q9).
 *
 * What:       k = 5 psp^1.393 (psp 0..1; 0 at 0): 1 at psp 40/127 (P2's
 *             maximum), 5 at psp 127.
 * Why:        the user's notes: "x5 at max at least", answered with the curve:
 *             the useful range keeps its resolution below P2's maximum and
 *             the top of the knob reaches five times further.
 * Accessors:  col_wtbTrigger(), col_pwmScale() (main loop and control rate).
 *             noinline: one copy of the log2/exp2 polynomials, not one per
 *             caller (flash; it runs at most once per block).
 */
static __attribute__((noinline)) float col_pspK(const float psp)
{
	const float x = col_clamp01(psp);

	return (x > 0.0f) ? COL_PSP_GAIN * alk_exp2f(COL_PSP_EXP * alk_log2f(x)) : 0.0f;
}

/*
 * The post-filter overdrive (S095 P3 F10; the Alkaline's law).
 *
 * What:       z = clamp(y x g, +-3), sat = z (27 + z^2) / (27 + 9 z^2) (the
 *             OTA tanh of DiodeLadder.c), then y + wet (mk x sat - y): the
 *             gain g = alkOvdGain[drv] (x1..x32), the make-up mk =
 *             alkOvdMakeup[drv] (2^(-2.5 drv / 127)), wet 0 at drive 0 rising
 *             to 1 at drive 8.
 * Why:        "the same post-filter drive as for Alkaline": the same tables
 *             and saturator (Q11). wet 0 returns y exactly (0 x a finite value
 *             is 0), so drive 0 is today's output to the bit (law CO-POST).
 *             One VDIV per call, every sample whatever the drive (constant
 *             cost).
 * Inputs:     y (a filter output, about +-1), g, mk, wet (per block).
 * Accessors:  col_renderSer() (once). S096 P3: col_renderPar() uses
 *             col_postPair() (one VDIV for both channels).
 */
static inline float col_post(const float y, const float g, const float mk, const float wet)
{
	const float z = fminf(fmaxf(y * g, -COL_P32_ZMAX), COL_P32_ZMAX);
	const float z2 = z * z;
	const float sat = z * (27.0f + z2) / (27.0f + 9.0f * z2);

	return y + wet * (mk * sat - y);
}

/*
 * The post-filter overdrive for a stereo pair with one division (S096 P3).
 *
 * What:       col_post() for the left and right outputs together: with
 *             dL = 27 + 9 zL^2 and dR = 27 + 9 zR^2, one VDIV q = 1 / (dL dR)
 *             gives 1 / dL = dR q and 1 / dR = dL q, so satL = zL (27 + zL^2)
 *             dR q and satR = zR (27 + zR^2) dL q; then y + wet (mk sat - y)
 *             per channel, as col_post().
 * Why:        the stereo filter loop ran two VDIVs per sample (one per
 *             channel), about 14 cycles each and not pipelined; one VDIV and
 *             three multiplies save about 11 cycles per sample, about 350 per
 *             block in every stereo mode (S096 P3 CPU work, the device run on
 *             a mixed Scene was over the Basic share). dL dR <= 108^2 =
 *             11,664 (|z| <= 3): no range issue. The result differs from
 *             col_post() by float rounding only (a few ulp); wet 0 still
 *             returns y exactly (law CO-POST), and with zL = zR the two
 *             channels are equal bit for bit (q, dL = dR: law CO-RTE).
 * Inputs:     yl, yr (the two filter outputs), g, mk, wet (per block).
 * Outputs:    *ol, *orr (before the amp).
 * Accessors:  col_renderPar(). col_renderSer() keeps col_post() (one
 *             channel, one VDIV).
 */
static inline __attribute__((always_inline)) void col_postPair(const float yl, const float yr,
                                                               const float g, const float mk,
                                                               const float wet,
                                                               float *ol, float *orr)
{
	const float zl = fminf(fmaxf(yl * g, -COL_P32_ZMAX), COL_P32_ZMAX);
	const float zr = fminf(fmaxf(yr * g, -COL_P32_ZMAX), COL_P32_ZMAX);
	const float zl2 = zl * zl;
	const float zr2 = zr * zr;
	const float dl = 27.0f + 9.0f * zl2;
	const float dr = 27.0f + 9.0f * zr2;
	const float q = 1.0f / (dl * dr);
	const float satL = zl * (27.0f + zl2) * (dr * q);
	const float satR = zr * (27.0f + zr2) * (dl * q);

	*ol = yl + wet * (mk * satL - yl);
	*orr = yr + wet * (mk * satR - yr);
}

/*
 * The octave row of a stock table for frequency f (S095 P2).
 *
 * What:       0..10: the number of octave edges (16.3516 Hz x 2^k) at or
 *             below f, from f's float bits: the exponent minus 4, plus 1 when
 *             the mantissa reaches the edges' mantissa 0x02D013, clamped.
 * Why:        osc_setTableFreq()'s law (Oscillator.c, S093 P3) for each
 *             oscillator's own frequency, so an interval set spanning two
 *             octaves stays band-limited on every member (draft §2.2). Ten
 *             compares become a few integer operations.
 * Inputs:     f > 0 (the caller's frequencies are positive).
 */
static inline uint32_t col_octave(const float f)
{
	union { float f; int32_t i; } v = { f };
	int32_t k = ((v.i >> 23) & 0xFF) - (127 + 4)
	          + (int32_t)((v.i & 0x007FFFFF) >= 0x0002D013);

	return (uint32_t)((k < 0) ? 0 : ((k > 10) ? 10 : k));
}

/* S096 P3 C2b: defined beside the render loops, called from the async. */
static __attribute__((noinline)) void col_noiseControl(ColloidVoice *voice, float dgL,
                                                        float dgR, float base);

/*
 * Step one envelope by one block (S095 P2, draft §4.1; S096 P3 the gate;
 * S099 P1 §15 the plain ADSR).
 *
 * What:       gate not held -> release, from any stage but idle, attack
 *             included, for every envelope alike;
 *             attack: level += K[a] (1.2 - level), at 1.0 -> decay;
 *             decay: level += K[d] (s - level), within 0.01 of s -> sustain;
 *             sustain: keeps following s (K[d]);
 *             release: level -= K[r] level, below 1e-4 -> idle at 0.
 *             K = colEgK[byte & 127].
 * Why:        S099 P1 §15 (user, 2026-11-19): the note is as long as the step
 *             (or the length special), as from a keyboard; the gate alone sets
 *             it and every envelope runs a normal ADSR from it. The S096 P3
 *             amp-attack minimum (a short step played the whole amp attack,
 *             and the filter and pitch held with it) is removed.
 * Inputs:     e, the time bytes a, d, r, the level s (0..1 float), held
 *             (Colloid_calcVoiceAsync()'s gate this block).
 * Outputs:    e->level, e->stage.
 * Results:    a step shorter than the attack: ATTACK ... -> RELEASE at the
 *             gate's end, from the level reached; a held note: ATTACK ->
 *             DECAY -> SUSTAIN until the gate closes; a retrigger (stage set
 *             to ATTACK by the trigger) climbs from the current level.
 * Cost:       one compare per call; three calls per block. No per-sample work.
 * Accessors:  Colloid_calcVoiceAsync() (amp, filter, pitch).
 */
static void col_egStep(ColEg *e, const uint8_t a, const uint8_t d, const float s,
                       const uint8_t r, const uint8_t held)
{
	const float sl = col_clamp01(s);

	if (!held && e->stage != COL_EG_IDLE)
		e->stage = COL_EG_RELEASE;      /* gate closed: release from anywhere */
	switch (e->stage) {
	case COL_EG_ATTACK:
		e->level += colEgK[a & 127u] * (COL_EG_ATTACK_AIM - e->level);
		if (e->level >= 1.0f) {
			e->level = 1.0f;
			e->stage = COL_EG_DECAY;
		}
		break;
	case COL_EG_DECAY:
	case COL_EG_SUSTAIN:
		e->level += colEgK[d & 127u] * (sl - e->level);
		if (e->stage == COL_EG_DECAY && fabsf(e->level - sl) <= COL_EG_SETTLE)
			e->stage = COL_EG_SUSTAIN;
		break;
	case COL_EG_RELEASE:
		e->level -= colEgK[r & 127u] * e->level;
		if (e->level < COL_EG_IDLE_LEVEL) {
			e->level = 0.0f;
			e->stage = COL_EG_IDLE;
		}
		break;
	default:
		break;
	}
}

/*
 * One filter's output mix for this block (S095 P2, draft §3).
 *
 * What:       mH, mB, mL from the type and this block's k: LP (0, 0, 1),
 *             BP (0, 1, 0), HP (1, -k, -1), notch (1, -k, 0), peak (1, -k, -2),
 *             UBP (0, k, 0), off (1, 0, 0); any other byte is LP.
 *             S096 P2 F3: UBP is the unity-gain band-pass of the drum
 *             filter (ResonantFilter.c FILTER_UNITY_BP: 2R y0 = k v1, peak
 *             gain 1 at any resonance); off passes the input (the loop still
 *             runs, so the cost does not change).
 * Why:        every type is the same loop with other mix constants (constant
 *             cost). The mix steps once per block; k is slewed, so its steps
 *             are small.
 */
static void col_svfMix(ColSvf *f, const uint8_t type)
{
	switch (type) {
	case COL_FT_BP:    f->mH = 0.0f; f->mB = 1.0f;  f->mL = 0.0f;  break;
	case COL_FT_HP:    f->mH = 1.0f; f->mB = -f->k; f->mL = -1.0f; break;
	case COL_FT_NOTCH: f->mH = 1.0f; f->mB = -f->k; f->mL = 0.0f;  break;
	case COL_FT_PEAK:  f->mH = 1.0f; f->mB = -f->k; f->mL = -2.0f; break;
	case COL_FT_UBP:   f->mH = 0.0f; f->mB = f->k;  f->mL = 0.0f;  break;
	case COL_FT_OFF:   f->mH = 1.0f; f->mB = 0.0f;  f->mL = 0.0f;  break;
	default:           f->mH = 0.0f; f->mB = 0.0f;  f->mL = 1.0f;  break;
	}
}

/*
 * One filter's coefficients for this block (S095 P2, draft §3, C-D9).
 *
 * What:       1. the ramp of the previous block ended on its targets, so
 *                this block starts there: a = t;
 *             2. the cutoff target in semitones above 20 Hz,
 *                st = clamp(cut x 115.7 + envSt, 0, 115.7), and the damping
 *                target kT = 2 - 1.95 res; both slewed by 0.28 per block;
 *             3. hz = 20 x 2^(cutSt / 12); g = tan(pi hz / fs) (one VDIV);
 *                t1 = 1 / (1 + g (g + k)) (one VDIV), t2 = g t1, t3 = g t2;
 *             4. da = (t - a) / 32: the output loop adds da once per sample,
 *                so the coefficients reach t exactly at the block's end;
 *             5. the output mix (col_svfMix()).
 * Why:        smooth sweeps (the brief): the TPT filter is stable under the
 *             per-sample ramp, and the slew removes block steps from knob,
 *             LFO and envelope moves. 2 VDIV per filter per block, none per
 *             sample.
 * Inputs:     f, cut and res (0..1 floats), type (COL_FT_*), envSt (the
 *             filter envelope's offset in semitones).
 * Outputs:    f's a, t, da, cutSt, k and mix.
 * Accessors:  Colloid_calcVoiceAsync(), col_svfInit().
 */
static void col_svfControl(ColSvf *f, const float cut, const float res,
                           const uint8_t type, const float envSt)
{
	const float st = fminf(fmaxf(col_clamp01(cut) * COL_CUT_ST_MAX + envSt, 0.0f),
	                       COL_CUT_ST_MAX);
	const float kT = 2.0f - COL_K_SPAN * col_clamp01(res);
	float g;

	f->a1 = f->t1;
	f->a2 = f->t2;
	f->a3 = f->t3;
	f->cutSt += COL_SLEW * (st - f->cutSt);
	f->k += COL_SLEW * (kT - f->k);
	g = col_tanf(COL_CUT_BASE_HZ * alk_exp2f(f->cutSt * (1.0f / 12.0f)) * COL_PI_OVER_FS);
	f->t1 = 1.0f / (1.0f + g * (g + f->k));
	f->t2 = g * f->t1;
	f->t3 = g * f->t2;
	f->da1 = (f->t1 - f->a1) * (1.0f / (float)OUTPUT_DMA_SIZE);
	f->da2 = (f->t2 - f->a2) * (1.0f / (float)OUTPUT_DMA_SIZE);
	f->da3 = (f->t3 - f->a3) * (1.0f / (float)OUTPUT_DMA_SIZE);
	col_svfMix(f, type);
}

/*
 * One filter's coefficients for two blocks (S101 P2 CL5;
 * S101_P2_REDUCTIONS.md §A.5 CL5; S101_P2_IMPLEMENTATION.md §4.1).
 *
 * What:       col_svfControl() for a ramp that spans two blocks: the same
 *             targets, the cutoff and damping slewed by COL_SLEW2 (two blocks
 *             of COL_SLEW: the same time constant), and da = (t - a) / 64. On
 *             the block between, col_svfCarry() moves the start on by one
 *             block's ramp (a += 32 da), so the render loops (which never
 *             write the coefficients back) continue the ramp to t exactly at
 *             the end of the second block.
 * Why:        the two filters' controls (one alk_exp2f(), one col_tanf() and
 *             two VDIVs each, 99 instructions a block) ran for both filters
 *             every block. Both now run every other block (the parity the
 *             noise corners already use, voice->nPhase), which halves the
 *             average; the block between costs two col_svfCarry() calls. Both
 *             filters update in the same block so that with zero offsets they
 *             stay identical (law CO-RTE). The filter envelope and the
 *             knobs reach a filter at most one block (0.73 ms) later; the
 *             coefficients still ramp per sample (per sub-block in the stereo
 *             loop), so no step is added.
 * Inputs:     as col_svfControl(). Outputs: f's a, t, da, cutSt, k and mix.
 * Accessors:  Colloid_calcVoiceAsync().
 */
static void col_svfControl2(ColSvf *f, const float cut, const float res,
                            const uint8_t type, const float envSt)
{
	const float st = fminf(fmaxf(col_clamp01(cut) * COL_CUT_ST_MAX + envSt, 0.0f),
	                       COL_CUT_ST_MAX);
	const float kT = 2.0f - COL_K_SPAN * col_clamp01(res);
	float g;

	f->a1 = f->t1;
	f->a2 = f->t2;
	f->a3 = f->t3;
	f->cutSt += COL_SLEW2 * (st - f->cutSt);
	f->k += COL_SLEW2 * (kT - f->k);
	g = col_tanf(COL_CUT_BASE_HZ * alk_exp2f(f->cutSt * (1.0f / 12.0f)) * COL_PI_OVER_FS);
	f->t1 = 1.0f / (1.0f + g * (g + f->k));
	f->t2 = g * f->t1;
	f->t3 = g * f->t2;
	f->da1 = (f->t1 - f->a1) * (1.0f / (2.0f * (float)OUTPUT_DMA_SIZE));
	f->da2 = (f->t2 - f->a2) * (1.0f / (2.0f * (float)OUTPUT_DMA_SIZE));
	f->da3 = (f->t3 - f->a3) * (1.0f / (2.0f * (float)OUTPUT_DMA_SIZE));
	col_svfMix(f, type);
}

/* The block between two col_svfControl2() runs (S101 P2 CL5, see there):
 * the ramp's start moves on by one block; da, t and the mix stay. */
static inline void col_svfCarry(ColSvf *f)
{
	f->a1 += (float)OUTPUT_DMA_SIZE * f->da1;
	f->a2 += (float)OUTPUT_DMA_SIZE * f->da2;
	f->a3 += (float)OUTPUT_DMA_SIZE * f->da3;
}

/*
 * A filter at rest on its knob settings (S095 P2).
 *
 * What:       clears the integrators, puts the slewed cutoff and damping on
 *             their targets, computes the coefficients, and makes the first
 *             block start on them (a = t, da = 0).
 * Accessors:  Colloid_initVoice().
 */
static void col_svfInit(ColSvf *f, const float cut, const float res, const uint8_t type)
{
	f->ic1 = 0.0f;
	f->ic2 = 0.0f;
	f->cutSt = col_clamp01(cut) * COL_CUT_ST_MAX;
	f->k = 2.0f - COL_K_SPAN * col_clamp01(res);
	col_svfControl(f, cut, res, type, 0.0f);
	f->a1 = f->t1;
	f->a2 = f->t2;
	f->a3 = f->t3;
	f->da1 = 0.0f;
	f->da2 = 0.0f;
	f->da3 = 0.0f;
}

/*
 * Bind the wavetable (S095 P2; the Alkaline's alk_wtbBind() rule).
 *
 * What:       records the key (COL_BIND_WTB, the table = osc.waveform clamped
 *             to the last installed table, the catalogue generation), then
 *             sampleCacheSize = the table's frame count and sampleCacheData =
 *             its first 1,024-point row (frame f at + f x 1,024). With no
 *             table installed: one frame and NULL (the async then sets the
 *             input gain to 0: silence, with the filters still running).
 * Why:        the Colloid binds its own tables (draft §2.3): osc_userBind() is
 *             never called on a Colloid oscillator. It runs only when the key
 *             changes; noinline keeps its registers out of the async's path.
 * Accessors:  Colloid_calcVoiceAsync(), col_wtbTrigger().
 * Affiliates: SampleMemory.h sampleMemory_wavetableEntry(),
 *             sampleMemory_wavetableRows().
 */
static __attribute__((noinline)) void col_wtbBind(ColloidVoice *voice)
{
	OscInfo *const osc = &voice->osc;
	const uint8_t count = sampleMemory_getNumWavetables();
	const uint8_t index = (osc->waveform < count) ? osc->waveform
	                    : (uint8_t)(count ? count - 1u : 0u);
	const wavetable_catalogue_entry_t *e = sampleMemory_wavetableEntry(index);

	osc->sampleCacheLooped = COL_BIND_WTB;
	osc->sampleCacheIndex = index;
	osc->sampleCacheGeneration = sampleMemory_getGeneration();
	osc->sampleCacheSize = e ? e->frame_count : 1u;
	osc->sampleCacheData = e ? sampleMemory_wavetableRows(e) : 0;
}

/* Whether the bound table no longer matches (alk_wtbKeyChanged()'s rule). */
static inline uint8_t col_wtbKeyChanged(const OscInfo *osc)
{
	return (uint8_t)(osc->sampleCacheLooped != COL_BIND_WTB ||
	                 osc->waveform != osc->sampleCacheIndex ||
	                 sampleMemory_getGeneration() != osc->sampleCacheGeneration);
}

/*
 * Latch every oscillator's frame at a trigger (S095 P2, C-D4/C-D5; S095 P3).
 *
 * What:       binds first when the key changed; then, with F frames,
 *             centre = round(pos x (F - 1) / 127), and for each oscillator
 *             frame = wrap(centre + round(r x k x F / 2)), r = rnd / 32768
 *             (-1..+1), k = col_pspK(psp) (S095 P3 F7: 0..5). psp 0 puts every
 *             oscillator on the centre frame; from psp 40 the offsets pass
 *             half a table and wrap (a modulo: up to 2.5 tables either side).
 *             Every trigger latches (S095 P3 F3: no legato).
 * Why:        "a spread that picks a random index further from the centre as
 *             the spread rises" (the brief), within the selected table (C-D5);
 *             latched, so a held note never steps between frames (C-D4).
 * Accessors:  Colloid_triggerVoice() (main loop).
 */
static void col_wtbTrigger(ColloidVoice *voice)
{
	OscInfo *const osc = &voice->osc;
	uint32_t frames, centre, i;
	float half;

	if (col_wtbKeyChanged(osc))
		col_wtbBind(voice);
	frames = osc->sampleCacheSize;
	centre = ((uint32_t)(osc->position & 127u) * (frames - 1u) + 63u) / 127u;
	half = col_pspK(voice->posSpread) * (float)frames * (0.5f / 32768.0f);
	/* main loop only: kept rolled (flash, not cycles) */
#pragma GCC unroll 1
	for (i = 0u; i < COL_OSC_MAX; i++) {
		const float off = (float)voice->rnd[i] * half;
		int32_t fr = ((int32_t)centre + (int32_t)(off + ((off >= 0.0f) ? 0.5f : -0.5f)))
		           % (int32_t)frames;

		if (fr < 0)
			fr += (int32_t)frames;
		voice->frame[i] = (uint8_t)fr;
	}
}

/*
 * One oscillator's pwm width target (S095 P2, draft §2.4, U.4; S095 P3 F7).
 *
 * What:       pos + rnd x scale in pos space, scale = k x 63.5 / 32768 (so
 *             the offset is r x k x 63.5, r = rnd / 32768 in -1..+1, k =
 *             col_pspK(psp) 0..5), folded back at 0 and at 127 as a triangle
 *             of period 254 (S095 P3: |offset| reaches 317, so a modulo
 *             replaces P2's single fold).
 * Why:        every oscillator has its own width around the centre pos; the
 *             width law itself is the shipped oscPwmDRec[] (pos 0 = 50 %,
 *             127 = 0.39 %). pos and scale are passed in, computed once per
 *             call site: read through voice-> inside the loop they were
 *             reloaded for every oscillator (the loop stores into the voice).
 * Inputs:     pos (osc.position & 127), rnd (the oscillator's draw), scale.
 * Accessors:  col_oscControl(), Colloid_triggerVoice(), Colloid_setOscType().
 */
static inline uint8_t col_pwmTarget(const int32_t pos, const int16_t rnd, const float scale)
{
	int32_t v = (pos + (int32_t)((float)rnd * scale)) % 254;

	if (v < 0)
		v += 254;
	if (v > 127)
		v = 254 - v;
	return (uint8_t)v;
}

/* The pwm target's scale: k x 63.5 / 32768, k = col_pspK(psp) (col_pwmTarget()). */
static inline float col_pwmScale(const ColloidVoice *voice)
{
	return col_pspK(voice->posSpread) * (63.5f / 32768.0f);
}

/*
 * The wavetable scan's frame positions for this block (S096 P3 C2c, plan
 * §3.5; moved out of col_oscControl()'s loop in the S096 P3 noise update).
 *
 * What:       for each of the `count` oscillators, the target T = pos x
 *             (F - 1) / 127 + r x k x F / 2 (k = col_pspK(psp)), folded into
 *             0..F - 1, then the block's cell and glide (the comment block
 *             inside: assessment F2): frame[i] = the cell, pwD0[i] / pwD[i]
 *             = the start / end fraction in the cell, 0..32768.
 *             col_oscControl() then reads frame[i] for the row as before.
 * Why:        inside col_oscControl()'s per-oscillator loop the scan code
 *             lengthened the loop for every mode (186 -> 244 instructions
 *             on the longest path, and the device's block-rate cost of the
 *             12-oscillator modes rose by about 1,900 cycles). As its own
 *             pass, run only under wts, the wav / wtb / pwm loops are back to
 *             their S096 P2 form. Same results, bit for bit (law CO-SCAN).
 * Inputs:     voice (pos, psp, rnd[], frame[], pwD[], the bound table's
 *             frame count), count (COL_SCAN_COUNT), jump (first note),
 *             live (the oscillators the last block rendered: i >= live
 *             rejoins and lands).
 * Outputs:    frame[], pwD[], pwD0[] for oscillators 0..count - 1.
 * Cost:       per block, wts only; noinline so it stays out of the async.
 * Accessors:  Colloid_calcVoiceAsync() (typ wts, before col_oscControl()).
 */
static __attribute__((noinline)) void col_scanControl(ColloidVoice *voice, const uint32_t count,
                                                       const uint8_t jump, const uint32_t live)
{
	const OscInfo *const osc = &voice->osc;
	const uint32_t frames = osc->sampleCacheSize ? osc->sampleCacheSize : 1u;
	const int32_t scanSpan = (int32_t)(frames - 1u) * 32768;
	const int32_t scanBase = (frames > 1u)
	    ? (((int32_t)(osc->position & 127u) * scanSpan) + 63) / 127
	    : 0;
	/*
	 * The spread in frames per unit draw, k x F / 2 (S096 P3; kept in float,
	 * user report 2026-11-17).
	 *
	 * What:       each oscillator's offset is r x k x F / 2 frames (r = rnd /
	 *             32768, k = col_pspK(psp) 0..5), in Q15 frame units
	 *             rnd x (k x F / 2).
	 * Why:        the first form truncated k x F / 2 to a whole number before
	 *             the multiply: with the 8..18-frame tables, psp below about
	 *             15..20 gave no spread at all and above it the spread jumped
	 *             in whole-frame steps (8 frames: 0, 1, 2, 4 ... as psp or an
	 *             LFO on it moved). wtb's latch (col_wtbTrigger()) already
	 *             kept it in float.
	 * Range:      |rnd x offK| <= 32,768 x 5 x 255 / 2 = 20.9 M: inside int32;
	 *             the float product's rounding is below one Q15 unit (1/32768
	 *             of a frame) up to 16.7 M and at most 2 units above.
	 */
	const float scanOffK = col_pspK(voice->posSpread) * (float)frames * 0.5f;
	uint32_t i;

#pragma GCC unroll 1
	for (i = 0u; i < count; i++) {
		/*
		 * wts (S096 P3, plan §3.5): the frame position follows pos and
		 * the spread every block (not latched): target T = pos x (F - 1)
		 * / 127 + r x k x F / 2, folded into 0..F - 1 (a triangle, so a
		 * scan never jumps from the last frame to the first). The
		 * position (frame[] = the cell's lower frame A, pwD[] = the Q15
		 * fraction) moves toward T but stops at the cell's upper edge
		 * A + 1 in this block (top speed one frame per block, 1,378
		 * frames/s): each block blends only A and A + 1. pwD0[] keeps
		 * the block's start fraction; the sync block turns pwD0 / pwD
		 * into the loop's g and dg. A first note, a rejoin or a
		 * trigger lands on T (no glide across a new note, the S095
		 * rule).
		 */
		int32_t tq;
		uint8_t endFrame;
		uint16_t endFrac;
		int32_t end;

		if (frames <= 1u) {
			tq = 0;
		} else {
			const int32_t period = scanSpan * 2;
			int32_t t = scanBase + (int32_t)((float)voice->rnd[i] * scanOffK);

			t %= period;
			if (t < 0)
				t += period;
			if (t > scanSpan)
				t = period - t;
			tq = t;
		}
		/*
		 * The block's cell (S096 P3 assessment F2).
		 *
		 * What:       the block blends frames cell and cell + 1 only.
		 *             The cell is chosen from the direction of travel:
		 *             moving up (or still), cur >> 15; moving down, the
		 *             cell BELOW a boundary ((cur - 1) >> 15), so a
		 *             position exactly on frame k may still descend
		 *             into k - 1. It is clamped to 0..F - 2 (frame
		 *             cell + 1 must exist). The block's end is the target
		 *             clamped into [cell, cell + 1] x 32768: at most one
		 *             frame per block, and it stops exactly on the cell's
		 *             edge. Both the block's start (pwD0) and its end
		 *             (pwD) are stored relative to the SAME cell, 0..32768,
		 *             so the sync block's glide starts exactly where the
		 *             last block ended.
		 * Why:        the first form stored an upward end that hit the
		 *             edge as the next frame with fraction 0, so the block
		 *             played one frame too high with no blend (a whole-
		 *             frame step at every crossing), and took a downward
		 *             boundary as its own lower edge, so the scan stalled
		 *             there (law CO-SCAN: sweep and descent).
		 * Landing:    a first note, a rejoin or a trigger lands on the
		 *             target: start = end, no glide.
		 */
		if (scanSpan == 0) {
			endFrame = 0u;
			endFrac = 0u;
			voice->pwD0[i] = 0u;
		} else {
			const uint32_t land = (uint32_t)(jump || i >= live);
			const int32_t topCell = (int32_t)frames - 2;
			int32_t cur = (int32_t)voice->frame[i] * 32768 + (int32_t)voice->pwD[i];
			int32_t cell;
			int32_t lo;

			if (cur > scanSpan)
				cur = scanSpan;
			if (land)
				cur = tq;
			cell = (tq < cur && cur > 0) ? ((cur - 1) >> 15) : (cur >> 15);
			if (cell > topCell)
				cell = topCell;
			if (cell < 0)
				cell = 0;
			lo = cell * 32768;
			end = tq;
			if (end < lo)
				end = lo;
			if (end > lo + 32768)
				end = lo + 32768;
			endFrame = (uint8_t)cell;
			endFrac = (uint16_t)(end - lo);
			voice->pwD0[i] = (uint16_t)(cur - lo);
		}
		voice->frame[i] = endFrame;
		voice->pwD[i] = endFrac;
	}
}

/*
 * Every oscillator's pitch, increment, row, width and stereo position for
 * this block (S095 P2, draft §2.2, §2.6; S095 P3 F2-F6).
 *
 * What:       for each of the `count` oscillators o, group g = o mod 4:
 *             - the target pitch, log2 Hz: base + iv[g] + c_o x dOct, where
 *               base is the note/coa/fin pitch, iv[0] = 0 and iv[1..3] =
 *               (in1..in3 byte - 63) / 12 (F4), c_o = colDetC[o] and dOct =
 *               dtn^2 x 250 / 1200 (F5);
 *             - the slew (F3, Q1): pitchCur moves toward the target by at
 *               most `step` octaves this block (a constant rate), or lands
 *               on it when within a step, when `jump` is set (the voice's
 *               first note; slw 0 lands through its huge step), or when the
 *               oscillator rejoins (S095 P5: o >= voice->oscLive, the count
 *               the last block rendered);
 *             - f = 2^pitchCur x osc.modNodeValue x pitchMul (S096 P3: the
 *               pitch envelope's 2^(offset), after the slew like the LFO /
 *               velocity multiplier), clamped to 0.45 fs;
 *               inc = f x 2^32 / fs;
	 *             - row: wtb, the latched frame of the bound table (the last
	 *               frame if the table shrank); Sin, the 1,024-point sine; pwm,
	 *               by form (S099 P1 §15.10: no Sin): Tri the triTable octave row lifted by
	 *               oscPwmTriLift[width], Saw/Rec the sawTable octave row;
	 *               Saw/Rec/Tri under wav, the octave row of that table;
	 *               R-S (S099 P1) takes the Saw/Rec rows, Rec's widths and
	 *               the Rec level here; col_chopBlock() lifts the rows and
	 *               replaces the level in the sync block (S099 P2: the widths
	 *               stay Rec's);
 *             - pwm: the width index slews toward col_pwmTarget() by at most
 *               OSC_PWM_SLEW_STEPS (2) per block, or lands on it when the
 *               oscillator rejoins (S095 P5, as the pitch); Saw/Rec take pwD =
 *               oscPwmDSaw / oscPwmDRec[index] and add their level
 *               oscPwmLevel*Q14[index] to the stack's sum; S096 P2 F5: the
 *               block's start values pwPos0 / pwD0 are the previous block's
 *               end values (the sync loops glide from them to pwPos / pwD),
 *               or the new ones on a first note or a rejoin;
 *             - the position: the motion phase advances by rate x colMotK[o];
 *               m = 4 t (1 - |t|) (a parabolic sine, t = phase / 2^31);
 *               w = clamp((pitchCur - log2 80) / 3, 0, 1);
 *               p = w x edge(5 spr x colHome[o] + 3 sqrt(mot) x m) (F6, the
 *               cubic edge col_drive(), Q4); the pair's two Q15 positions
 *               packed into posPair[o / 2].
 * Why:        all per block: the per-sample loops only read rows and add.
 *             Every oscillator slews on its own (a bigger jump takes longer),
 *             so interval and note changes arrive staggered (the user's
 *             "lazily get to their destination pitch at the slew rate").
 *             Lower notes sit nearer the centre and move less (w, C-D14).
 * Inputs:     voice (parameters, osc, the bind, rnd, frame, pitchCur,
 *             oscLive), count (COL_OSC_COUNT, or under pwm
 *             COL_PWM_FORM_COUNT(): 6 Tri, 6 Saw/Rec), base (log2 Hz),
 *             step (octaves per block), jump, isPwm, isWtb.
 * Outputs:    pitchCur[], inc[], row[], pwPos[], pwPos0[], pwD[], pwD0[], motPhase[],
 *             posPair[], oscLive (= count). Returns the pwm level factor:
 *             under Saw/Rec the mean of oscPwmLevel*Q14[width] / 16,384,
 *             else 1.
 * Rejoin:     S095 P5 (user, 2026-11-14). The oscillators past the last
 *             block's count did not run; their pitchCur and pwPos are where
 *             they stopped. Landing them keeps the stack together: a change
 *             of typ or of the pwm form never brings oscillators back
 *             gliding. One compare per oscillator per block; nothing per
 *             sample.
 * Cost:       one alk_exp2f() per oscillator per block (it replaces P2's
 *             colRatio[] lookup and first-order detune); no per-sample work.
 *             noinline and the loop kept rolled: -Ofast otherwise inlined and
 *             unrolled it into the async (+1.9 KB of flash for a control-rate
 *             loop, measured S095 P3).
 * Accessors:  Colloid_calcVoiceAsync().
 */
static __attribute__((noinline)) float col_oscControl(ColloidVoice *voice, const uint32_t count, const float base,
                            const float step, const uint8_t jump,
                            const uint8_t isPwm, const uint8_t isWtb,
                            const float pitchMul)
{
	const OscInfo *const osc = &voice->osc;
	const float dtn = col_clamp01(voice->detune);
	const float dOct = dtn * dtn * COL_DETUNE_MAX_OCT;
	const float spr = col_clamp01(voice->spread) * COL_SPREAD_GAIN;
	const float mot = col_clamp01(voice->motion);
	/* mot 0 is still: no depth, no movement */
	const float depth = COL_MOT_DEPTH_MAX * __builtin_sqrtf(mot);
	const float motStep = (mot > 0.0f)
	    ? COL_MOT_RATE_MIN_HZ * alk_exp2f(COL_MOT_RATE_OCT * mot) * COL_MOT_PHASE_PER_HZ
	    : 0.0f;
	/* S096 P3: the pitch envelope's multiplier acts after the slew, like the
	 * LFO / velocity multiplier (plan §3.3) */
	const float modMul = osc->modNodeValue * pitchMul;
	const uint8_t wave = osc->waveform;
	/* the pwm form (the platform's order; past Rec plays Rec) */
	const uint8_t form = (wave < COL_PWM_WAVE_COUNT) ? wave : COL_PWM_REC;
	/* under wav the list; under pwm Saw/Rec read the saw rows, Tri the tri rows */
	const int16_t (*const stock)[1024] = isPwm
	    ? ((form == COL_PWM_TRI) ? (const int16_t (*)[1024])triTable
	                             : (const int16_t (*)[1024])sawTable)
	    : ((wave == COL_WAVE_REC) ? (const int16_t (*)[1024])recTable
	    : ((wave == COL_WAVE_TRI) ? (const int16_t (*)[1024])triTable
	                              : (const int16_t (*)[1024])sawTable));
	/* S099 P1 §15.10: Sin only under wav (pwm Sin dropped) */
	const uint8_t isSin = (uint8_t)(isPwm ? 0u : (!isWtb && wave == COL_WAVE_SIN));
	const uint8_t isPwmD = (uint8_t)(isPwm && form >= COL_PWM_SAW);
	const uint16_t *const dTab = (form == COL_PWM_SAW) ? oscPwmDSaw : oscPwmDRec;
	const int16_t *const lvTab = (form == COL_PWM_SAW) ? oscPwmLevelSawQ14 : oscPwmLevelRecQ14;
	const int16_t *const wtbBase = osc->sampleCacheData;
	const uint32_t frames = osc->sampleCacheSize ? osc->sampleCacheSize : 1u;
	/* pwm: the centre width and the spread scale, once per block */
	const int32_t pwPos0 = (int32_t)(osc->position & 127u);
	/* S096 P3 CPU work: only pwm uses the width spread; the curve's log2 /
	 * exp2 (col_pspK()) no longer runs every block under wav, wtb and wts */
	const float pwScale = isPwm ? col_pwmScale(voice) : 0.0f;
	/* S095 P5: oscillators from here on rejoin this block (see Rejoin) */
	const uint32_t live = voice->oscLive;
	float iv[COL_GROUPS];
	int32_t qEven = 0;
	int32_t levelSum = 0;
	uint32_t i;

	/* the groups' offsets in octaves: the root, then in1..in3 (63 = 0) */
	iv[0] = 0.0f;
	for (i = 0u; i < COL_INTERVALS; i++)
		iv[i + 1u] = ((float)voice->interval[i] - 63.0f) * (1.0f / 12.0f);

#pragma GCC unroll 1
	for (i = 0u; i < count; i++) {
		const float target = base + iv[COL_GROUP(i)] + colDetC[i] * dOct;
		const float d = target - voice->pitchCur[i];
		float f;

		/* the slew: a constant rate in log pitch; land within one step, or
		 * at once when the oscillator rejoins (S095 P5) */
		if (jump || i >= live || fabsf(d) <= step)
			voice->pitchCur[i] = target;
		else
			voice->pitchCur[i] += (d > 0.0f) ? step : -step;
		f = fminf(alk_exp2f(voice->pitchCur[i]) * modMul, COL_F_MAX);
		voice->inc[i] = (uint32_t)(f * COL_INC_PER_HZ);
		if (isPwm) {
			int32_t dw = (int32_t)col_pwmTarget(pwPos0, voice->rnd[i], pwScale) - (int32_t)voice->pwPos[i];
			/* S096 P2 F5: the block glides from where the last one ended;
			 * a first note or a rejoining oscillator lands at once */
			const uint32_t land = (uint32_t)(jump || i >= live);
			const uint8_t posPrev = voice->pwPos[i];
			const uint16_t dPrev = voice->pwD[i];

			/* the slew; a rejoining oscillator (i >= live) lands on its
			 * width instead (S095 P5) */
			if (i < live) {
				if (dw > OSC_PWM_SLEW_STEPS)
					dw = OSC_PWM_SLEW_STEPS;
				else if (dw < -OSC_PWM_SLEW_STEPS)
					dw = -OSC_PWM_SLEW_STEPS;
			}
			voice->pwPos[i] = (uint8_t)((int32_t)voice->pwPos[i] + dw);
			voice->pwPos0[i] = land ? voice->pwPos[i] : posPrev;
			if (isPwmD) {
				voice->pwD[i] = dTab[voice->pwPos[i] & 127u];
				voice->pwD0[i] = land ? voice->pwD[i] : dPrev;
				levelSum += lvTab[voice->pwPos[i] & 127u];
			}
		}
		if (isWtb) {
			const uint32_t fr = (voice->frame[i] < frames) ? voice->frame[i] : (frames - 1u);

			voice->row[i] = wtbBase ? wtbBase + fr * WAVETABLE_ROW_POINTS : sawTable[1];   /* S101: level 1 (no level 0) */
		} else if (isSin) {
			voice->row[i] = sine_table;
		} else if (isPwm && form == COL_PWM_TRI) {
			/* the octave row lifted for the compressed half-cycle (osc_pwmPlan()) */
			uint32_t r = col_octave(f) + oscPwmTriLift[voice->pwPos[i] & 127u];

			voice->row[i] = stock[(r > 10u) ? 10u : r];
		} else {
			/* S101 (wavetable.h): sawTable / recTable have no level 0, so
			 * they read level 1 below 16.35 Hz; the triangle keeps level 0 */
			const uint32_t o = col_octave(f);

			voice->row[i] = stock[(o == 0u && stock != (const int16_t (*)[1024])triTable) ? 1u : o];
		}
		voice->motPhase[i] += (uint32_t)(motStep * colMotK[i]);
		{
			const float t = (float)(int32_t)voice->motPhase[i] * (1.0f / 2147483648.0f);
			const float m = 4.0f * t * (1.0f - fabsf(t));
			const float w = col_clamp01((voice->pitchCur[i] - COL_W_LOG2_LO)
			                            * (1.0f / COL_W_OCTAVES));
			const float p = col_drive(spr * colHome[i] + depth * m) * w;
			const int32_t q = (int32_t)(p * 32767.0f);

			if (i & 1u)
				voice->posPair[i >> 1] = ((uint32_t)qEven & 0xFFFFu) | ((uint32_t)q << 16);
			else
				qEven = q;
		}
	}
	/* the next block's rejoin test (S095 P5) */
	voice->oscLive = (uint8_t)count;
	return isPwmD ? (float)levelSum * (1.0f / 16384.0f) / (float)count : 1.0f;
}

void Colloid_initVoice(ColloidVoice *voice)
{
	uint32_t i;
	uint32_t rng;

	if (!voice)
		return;
	/* the pitch anchor: typ wav, Saw, coa 48 (C3 at the default note 63),
	 * fin at its centre 63 (init.col osc1_type 0, osc1_wave 0) */
	voice->osc.oscType = OSC_TYPE_WAV;
	voice->osc.waveform = COL_WAVE_SAW;
	voice->osc.position = 0u;
	voice->osc.freq = 130.813f;
	voice->osc.pitchMod = 1.0f;
	voice->osc.modNodeValue = 1.0f;
	voice->osc.midiFreq = (uint16_t)((48u << 8) | 63u);
	voice->osc.baseNote = MIDI_DEFAULT_TRIGGER_NOTE;
	voice->osc.sampleCacheLooped = COL_BIND_NONE;
	voice->osc.sampleCacheSize = 1u;
	voice->osc.sampleCacheData = 0;
	lfo_init(&voice->lfo);

	/* the bytes of SD_CARD/Instrument/Colloid/init.col, as the descriptor
	 * writers store them (TYPE_FLT byte / 127, TYPE_UINT8 the byte), so a
	 * voice before its first apply and a freshly loaded init.col match */
	voice->posSpread = 0.0f;
	voice->sustainLevel = 90.0f / 127.0f;
	voice->fSustain = 64.0f / 127.0f;
	voice->fAmount = 63.0f / 127.0f;
	/* S095 P3: the x5 ranges' gentle start: dtn +-6 cents at the outer pair,
	 * spr 0.79 of the field, mot depth 0.84 at 0.07 Hz */
	voice->detune = 20.0f / 127.0f;
	voice->spread = 20.0f / 127.0f;
	voice->motion = 10.0f / 127.0f;
	voice->cut = 90.0f / 127.0f;
	voice->res = 20.0f / 127.0f;
	voice->cutOfs = 63.0f / 127.0f;    /* the offsets at 0 (S095 P3 F9) */
	voice->resOfs = 63.0f / 127.0f;
	voice->envOfs = 63.0f / 127.0f;
	voice->driveOfs = 63.0f / 127.0f;
	voice->drive = 0.0f;
	voice->vol = 100.0f / 127.0f;
	voice->attack = 40u;
	voice->decay = 70u;
	voice->release = 70u;
	voice->fAttack = 0u;
	voice->fDecay = 70u;
	voice->fRelease = 70u;
	voice->slew = 0u;                  /* instant (S095 P3 F3) */
	voice->pan = 63u;
	voice->sustain = 1u;
	for (i = 0u; i < COL_INTERVALS; i++)
		voice->interval[i] = 63u;      /* every group on the root (F4) */
	voice->filtType = COL_FT_LP;
	voice->route = COL_RTE_STR;
	voice->vcaDrive = 0u;              /* no overdrive, the tone open (F10) */
	voice->tone = 127u;
	/* S096 P3: the pitch envelope (init.col: 0/40/0/40, pam 63 = none) and
	 * the noise (level 0, tone 63, width 127, pan 63) */
	voice->pAttack = 0u;
	voice->pDecay = 40u;
	voice->pSustain = 0.0f;
	voice->pRelease = 40u;
	voice->pAmount = 63.0f / 127.0f;
	voice->nLevel = 0u;
	voice->nTone = 63u;
	voice->nWidth = 127u;
	voice->nPan = 63u;

	/* free-running from a random start: the stack never starts phase-aligned
	 * (one hardware RNG read, salted with the voice's address so the six
	 * slots differ, then col_rngNext() per value; main loop or boot, never
	 * audio) */
	rng = col_rngSeed((uint32_t)(uintptr_t)voice);
#pragma GCC unroll 1
	for (i = 0u; i < COL_OSC_MAX; i++) {
		voice->phase[i] = col_rngNext(&rng);
		voice->motPhase[i] = col_rngNext(&rng);
		voice->pitchCur[i] = 0.0f;   /* set on the first block (pitchJump) */
		voice->inc[i] = 0u;
		voice->row[i] = sawTable[1];   /* S101: level 1 (wavetable.h: no level 0) */
		voice->rnd[i] = 0;
		voice->frame[i] = 0u;
		voice->pwPos[i] = 0u;
		voice->pwPos0[i] = 0u;
		voice->pwD[i] = oscPwmDRec[0];
		voice->pwD0[i] = oscPwmDRec[0];
	}
	for (i = 0u; i < COL_PAIR_MAX; i++)
		voice->posPair[i] = 0u;
	memset(voice->busM, 0, sizeof(voice->busM));
	memset(voice->busS, 0, sizeof(voice->busS));
	memset(voice->right, 0, sizeof(voice->right));
	voice->ampEg.level = 0.0f;
	voice->ampEg.stage = COL_EG_IDLE;
	voice->fltEg.level = 0.0f;
	voice->fltEg.stage = COL_EG_IDLE;
	voice->pitchEg.level = 0.0f;
	voice->pitchEg.stage = COL_EG_IDLE;
	/* S096 P3 C1: no gate, no hold, no change pending */
	voice->gateLeft = 0;
	voice->susBreak = 0u;
	voice->midiHold = 0u;
	voice->changeArm = 0u;
	voice->susSeen = 0u;
	voice->scan = 0u;
	/* both filters on the knobs (the offsets are 0) */
	col_svfInit(&voice->svfA, voice->cut, voice->res, voice->filtType);
	col_svfInit(&voice->svfB, voice->cut, voice->res, voice->filtType);
	voice->note = MIDI_DEFAULT_TRIGGER_NOTE;
	/* the pitch lands on its targets until the first note has sounded one
	 * block (S095 P3 F3): a load never sweeps in from 0 Hz */
	voice->pitchJump = 1u;
	voice->oscLive = 0u;   /* S095 P5: every oscillator rejoins on the first block */
	voice->ampLast = 0.0f;
	voice->inGain = COL_NORM_WAV;
	voice->inGainR = COL_NORM_WAV;
	/* S103 P6: the mono mix at rest on the S102 serial chain (B fed A's
	 * output only, the output B only), so a first mono block that ramps from
	 * here starts where the earlier firmware was */
	voice->monoCX = 0.0f;
	voice->monoCXStep = 0.0f;
	voice->monoDry = 1.0f;
	voice->monoOA = 0.0f;
	voice->monoOAStep = 0.0f;
	voice->monoOB = 1.0f;
	voice->monoOBStep = 0.0f;
	voice->postGain = 1.0f;
	voice->postMakeup = 1.0f;
	voice->postWet = 0.0f;
	voice->toneC = 0.0f;
	voice->toneZL = 0.0f;
	voice->toneZR = 0.0f;
	/* S096 P3: the noise's states and its first coefficients (the async slews
	 * from the corners it starts on) */
	voice->nHpZ = 0.0f;
	voice->nLpZ = 0.0f;
	voice->nG1 = 0.0f;
	voice->nG2 = 0.0f;
	voice->nGL = 0.0f;
	voice->nGR = 0.0f;
	voice->nHSt = 0.0f;
	voice->nLSt = COL_CUT_ST_MAX;
	/* drv 0 (drive gain 1), the reference pitch (no tracking offset) */
	voice->nPhase = 0u;
	col_noiseControl(voice, 1.0f, 1.0f, COL_NOISE_TRACK_REF);   /* the HP corner */
	col_noiseControl(voice, 1.0f, 1.0f, COL_NOISE_TRACK_REF);   /* the LP corner */
}

void Colloid_triggerVoice(ColloidVoice *voice, const uint8_t source_slot,
                          const uint8_t velocity, const uint8_t note,
                          const uint32_t stepSamples, const uint8_t first)
{
	/* the velocity as the modulation system's 0..1 value (Drum: vol/127.f) */
	const float vel = (float)velocity * (1.0f / 127.0f);
	/* S109 P3: a note started: the Advanced effect's decaying folds (TrD,
	 * SnD) restart on it; the slot's effect control reads and clears the
	 * flag (InstrumentManager.c instrumentManager_advFxControl*()). Every
	 * trigger sets it, a legato one included. */
	voice->fxTrig = 1u;
	/*
	 * S106 P4: a legato trigger (plan §5.3, S106 P4 SD3).
	 *
	 * What:       COL_TRIG_LEGATO in `first` (an rlt leg / s-l step, or a key
	 *             hold's overlapping note) over a note that still sounds
	 *             (Colloid_isSounding(): amp attack, decay or sustain) keeps
	 *             the three envelope stages, the per-oscillator draws and the
	 *             oscillator starts (the wavetable frame latch, the wts rejoin,
	 *             the pwm width placement). The note glides to its new pitch
	 *             through slw; the velocity, the LFO retrigger and the gate are
	 *             applied as for any trigger.
	 * Why:        re-drawing on a sounding note steps it between wavetable
	 *             frames (against C-D4) and snaps its pwm widths: audible
	 *             jumps (Q25). Over a silent or releasing voice a legato
	 *             trigger restarts normally, so a leg step after silence plays
	 *             (SD3); the same "sounding" test decides s-l in sustain-mode
	 *             recording.
	 */
	const uint8_t legato = (uint8_t)((first & COL_TRIG_LEGATO) != 0u &&
	                                 Colloid_isSounding(voice));
	uint32_t i;
	uint32_t rng;

	/* --- platform part (as Drum/Alkaline): LFO and velocity, per slot --- */
	lfo_retrigger(source_slot);
	modNode_updateValue(&velocityModulators[source_slot], vel);
	instrumentManager_applyVelocityModulationTarget(source_slot, vel);

	/*
	 * S095 P3 F3: no glide mode. The note becomes every oscillator's new
	 * target and the slew carries them there (slw); the voice's first note
	 * after init lands at once (pitchJump 1 -> 2: the next block jumps, then
	 * the flag clears). S106 P4: legato is the rlt leg / s-l trigger above.
	 */
	voice->note = note;
	if (voice->pitchJump)
		voice->pitchJump = 2u;
	/* both attacks restart from their current levels (not on a legato note) */
	if (!legato) {
		voice->ampEg.stage = COL_EG_ATTACK;
		voice->fltEg.stage = COL_EG_ATTACK;
	}
	/*
	 * S096 P3 C1: the gate.
	 *
	 * What:       first (the trigger's reset flag) sets gateLeft to the
	 *             step length in samples; a roll's later hits (first 0) keep
	 *             it, so every hit of a roll ends where its window ends (the
	 *             window end sends a release request). Every trigger clears
	 *             susBreak (a forced release lasts until the next note) and
	 *             changeArm (a step that triggers after a Scene change
	 *             continues the voice as a new note). The three envelopes
	 *             restart their attack from their current levels (rule 5).
	 *             S106 P4: the reset flag is bit 0 (COL_TRIG_FIRST); a hold
	 *             passes stepSamples 0x7FFFFFFF (the open gate).
	 * Inputs:     stepSamples 1..5,292,960 (seq_trackStepSamples()) or
	 *             0x7FFFFFFF, first.
	 * Accessors:  instrumentManager_triggerTrack() (the single trigger
	 *             funnel: sequencer, MIDI, live and preview).
	 */
	if ((first & COL_TRIG_FIRST) != 0u)
		voice->gateLeft = (int32_t)((stepSamples > 0x7FFFFFFFu) ? 0x7FFFFFFFu : stepSamples);
	voice->susBreak = 0u;
	voice->changeArm = 0u;            /* a trigger in the new Scene continues */
	if (legato)
		return;   /* S106 P4: the stages, draws, frames and widths stay */
	voice->pitchEg.stage = COL_EG_ATTACK;   /* with the amp and filter (P3b) */
	/* one hardware read per trigger, salted with a free-running phase (it
	 * differs at every trigger), then one generator value per oscillator:
	 * its top 16 bits are the Q15 draw (-1..+1) */
	rng = col_rngSeed(voice->phase[0] ^ (voice->phase[1] << 7));
#pragma GCC unroll 1
	for (i = 0u; i < COL_OSC_MAX; i++)
		voice->rnd[i] = (int16_t)(col_rngNext(&rng) >> 16);
	if (voice->osc.oscType == OSC_TYPE_WTB) {
		/* S096 P3: wts does not latch frames; every position lands on its
		 * target in the first block (oscLive 0, as a rejoin). */
		if (voice->scan)
			voice->oscLive = 0u;
		else
			col_wtbTrigger(voice);
	} else if (voice->osc.oscType == OSC_TYPE_PWM) {
		/* the widths start on their targets (no slew across a new note);
		 * S096 P2 F5: the pulse width and both glide starts too, so the
		 * note's first block does not glide from the last note's widths */
		const int32_t pos = (int32_t)(voice->osc.position & 127u);
		const float scale = col_pwmScale(voice);
		const uint16_t *const dTab = (voice->osc.waveform == COL_PWM_SAW) ? oscPwmDSaw : oscPwmDRec;

#pragma GCC unroll 1
		for (i = 0u; i < COL_OSC_MAX; i++) {
			voice->pwPos[i] = col_pwmTarget(pos, voice->rnd[i], scale);
			voice->pwPos0[i] = voice->pwPos[i];
			voice->pwD[i] = dTab[voice->pwPos[i] & 127u];
			voice->pwD0[i] = voice->pwD[i];
		}
	}
}

/*
 * The mono route's filter mix for this block (S103 P6,
 * S103_P6_COLLOID_TWEAKS.md §1.2; your answers 2026-11-24: Q1 serial middle
 * = both, Q3 parallel equal-power).
 *
 * What:       b = spr x 127 (continuous under Morph / the LFO), m = mot,
 *             e = COL_MONO_EPS:
 *               kA = clamp01((127 - b) / 64 x (1 + e))  A's share of the
 *                    serial chain: 1 up to b 63, 0 at 127;
 *               kB = clamp01(b / 63 x (1 + e))          B's share: 0 at 0,
 *                    1 from b 63;
 *               s  = (kB + 1 - kA) / 2                  the parallel balance:
 *                    0, exactly 0.5 at 63, 1;
 *               serial (m 0):   B fed kA of A's output and 1 - kA of the dry
 *                               input; out = (1 - kB) A + kB B;
 *               parallel (m 1): B fed the dry input; out = sqrt(1 - s) A +
 *                               sqrt(s) B (equal power);
 *               between:        cA = (1 - m) kA, CX = 1 - cA;
 *                               oA = (1 - m)(1 - kB) + m sqrt(1 - s);
 *                               oB = (1 - m) kB + m sqrt(s).
 *             monoDry = dgB / dgL (px, the first drive's input, scaled to
 *             B's own drive gain); monoOA's target is oA / inGainR (the loop
 *             weighs the g2-folded A output). Each ramped value's step is
 *             (target - now) / 32.
 * Why:        spr 0 is A alone (before the inter-stage shaper: a true
 *             bypass of the second stage), 127 B alone on its own drive (as
 *             its channel under str), 63 both: in serial the full chain,
 *             which is the S102 sound exactly (CX 0, oA 0, oB 1: law
 *             CO-MONO1), in parallel each at -3 dB. e makes byte 63 land on
 *             kA = kB = 1 although the row is a float (63/127 x 127 is 63
 *             +- 4e-6), so the plateau is exact. Linear in serial (A and A->B
 *             are correlated), equal-power in parallel (Q3).
 * Inputs:     voice (spread, motion, inGainR as set this block), dgL, dgB
 *             (the first and second drive gains, 2^(4 drv), 2^(4 (drv +
 *             dro)); dgB before the async's mono overwrite of dgR).
 * Cost:       per block, mono only: three clamps, two VSQRT, two VDIV.
 *             noinline: kept out of the async's code, so the stereo path
 *             does not change by one instruction (gate G6-2).
 * Accessors:  Colloid_calcVoiceAsync() (rte a filter type).
 */
static __attribute__((noinline)) void col_monoMixControl(ColloidVoice *voice,
                                                         const float dgL, const float dgB)
{
	const float b = col_clamp01(voice->spread) * 127.0f;
	const float m = col_clamp01(voice->motion);
	const float kA = col_clamp01((127.0f - b) * (1.0f / 64.0f) * (1.0f + COL_MONO_EPS));
	const float kB = col_clamp01(b * (1.0f / 63.0f) * (1.0f + COL_MONO_EPS));
	const float s = 0.5f * (kB + 1.0f - kA);
	const float cA = (1.0f - m) * kA;
	const float oA = (1.0f - m) * (1.0f - kB) + m * __builtin_sqrtf(1.0f - s);
	const float oB = (1.0f - m) * kB + m * __builtin_sqrtf(s);
	const float inv = 1.0f / (float)OUTPUT_DMA_SIZE;

	voice->monoDry = dgB / dgL;
	voice->monoCXStep = ((1.0f - cA) - voice->monoCX) * inv;
	voice->monoOAStep = (oA / voice->inGainR - voice->monoOA) * inv;
	voice->monoOBStep = (oB - voice->monoOB) * inv;
}

void Colloid_calcVoiceAsync(ColloidVoice *voice)
{
	OscInfo *const osc = &voice->osc;
	const uint8_t isPwm = (uint8_t)(osc->oscType == OSC_TYPE_PWM);
	const uint8_t isWtb = (uint8_t)(osc->oscType == OSC_TYPE_WTB);
	/*
	 * The block's oscillator count (S095 P5, user 2026-11-14).
	 *
	 * What:       COL_OSC_COUNT (12) under wav and wtb; under pwm
	 *             COL_PWM_FORM_COUNT(): 6 for the warp form Tri, 6 for the
	 *             pulse and chop forms (ColloidVoice.h). isWarp also picks
	 *             the bus normalisation below.
	 * Why:        the sync block renders the same count from the same test
	 *             (COL_PWM_IS_WARP()), so the control and the audio agree.
	 */
	const uint8_t isWarp = (uint8_t)(isPwm && COL_PWM_IS_WARP(osc->waveform));
	/* S096 P3: wts is OSC_TYPE_WTB with the scan flag and COL_SCAN_COUNT */
	const uint32_t count = (isWtb && voice->scan) ? COL_SCAN_COUNT
	                     : (isPwm ? COL_PWM_FORM_COUNT(osc->waveform) : COL_OSC_COUNT);
	/*
	 * The gate (S096 P3 C1; was C-D8/C-D19's effective sustain).
	 *
	 * What:       susEff = sus on, no forced release since the last trigger
	 *             (susBreak), and the transport running or MIDI keys held
	 *             (midiHold). held = susEff or gate samples left.
	 *             gateLeft then drops by one block (32 samples), floored at
	 *             0. The amp, filter and pitch envelopes all step with held
	 *             (S099 P1 §15: no amp-attack minimum), so the note is the
	 *             step's gate, or the length special's, as from a keyboard.
	 * Why:        plan §2.1. With the transport stopped and no MIDI keys held,
	 *             sus does not hold (C-D19 kept): a pad or a preview plays one
	 *             step's gate. The order matters: held is taken before the
	 *             subtraction, so a gate of exactly one block holds that
	 *             block.
	 * Results:    a 1/16 at 120 BPM (5,514 samples) holds 173 blocks (5,536
	 *             samples, the first block boundary at or after the step);
	 *             fill 50 sends a release at half the step (TIM3 window).
	 * Inputs:     voice->sustain, susBreak, midiHold, gateLeft;
	 *             seq_isRunning() (read only).
	 */
	const uint8_t susEff = (uint8_t)(voice->sustain != 0u && !voice->susBreak &&
	                                 (seq_isRunning() != 0u || voice->midiHold != 0u));
	const uint8_t held = (uint8_t)(susEff || voice->gateLeft > 0);
	float base, step, level, famL, famR, cutR, resR, driveR, norm, pitchMul;
	float dgL, dgR;
	uint8_t typeB;

	/* envelopes: the amp ramp starts on the previous block's end */
	voice->gateLeft = (voice->gateLeft > (int32_t)OUTPUT_DMA_SIZE)
	                ? voice->gateLeft - (int32_t)OUTPUT_DMA_SIZE : 0;
	voice->ampLast = voice->ampEg.level;
	col_egStep(&voice->ampEg, voice->attack, voice->decay, voice->sustainLevel,
	           voice->release, held);
	col_egStep(&voice->fltEg, voice->fAttack, voice->fDecay, voice->fSustain,
	           voice->fRelease, held);
	col_egStep(&voice->pitchEg, voice->pAttack, voice->pDecay, voice->pSustain,
	           voice->pRelease, held);

	/*
	 * Pitch (the Alkaline's formula, S093 P3): log2 of the note plus coarse
	 * minus the default note 63, from 440 Hz at note 69, plus the fine byte's
	 * detune (midiPitch_detune() is 1 + x, |x| <= 0.03: log2 by its second
	 * order). osc.baseNote is kept for the coarse writer's osc_recalcFreq().
	 */
	{
		int16_t n = (int16_t)(osc->midiFreq >> 8) + (int16_t)voice->note
		          - (int16_t)MIDI_DEFAULT_TRIGGER_NOTE;
		const float x = midiPitch_detune((uint8_t)(osc->midiFreq & 0xffu)) - 1.0f;

		n = (n < 0) ? 0 : ((n > 127) ? 127 : n);
		osc->baseNote = voice->note;
		base = COL_LOG2_440 + ((float)n - 69.0f) * (1.0f / 12.0f)
		     + x * (ALK_LOG2E - 0.5f * ALK_LOG2E * x);
	}
	/*
	 * The pitch slew (S095 P3 F3, Q1): slw 0 is instant; slw 1..127 is a
	 * constant rate of 1 octave per ms down to 1 octave per 10 s
	 * (exponential in slw). Applied per oscillator in col_oscControl(); the
	 * LFO / velocity multiplier (osc.modNodeValue) acts after it (Q2).
	 */
	step = (voice->slew == 0u) ? 1.0e9f
	     : COL_SLEW_STEP_MAX * alk_exp2f(-COL_SLEW_OCT * (float)((voice->slew & 127u) - 1u)
	                                     * (1.0f / 126.0f));
	/*
	 * The pitch envelope (S096 P3 C2a, plan §3.3).
	 *
	 * What:       offset in octaves = clamp((pam x 127 - 63) / 63, -1, 1) x 2 x
	 *             pitchEg.level; pitchMul = 2^offset, one alk_exp2f() per
	 *             block (1.0 exactly when the offset is 0, so pam 63 and an
	 *             idle envelope leave the pitch bit-identical to S096 P2).
	 * Why:        the brief: an ADSR pitch envelope, bipolar, 2 octaves;
	 *             applied after the slew (not slewed) to every oscillator.
	 * Results:    pam 126, level 1: 2^(63/63 x 2) = x4 (+24 semitones); pam 64,
	 *             level 1: 2^(2/63) = +0.381 semitone.
	 * Cost:       one alk_exp2f() and one col_egStep() per block (≈ +1.7
	 *             instructions per sample, plan §3.2).
	 */
	{
		const float pam = fminf(fmaxf((voice->pAmount * 127.0f - 63.0f) * (1.0f / 63.0f),
		                              -1.0f), 1.0f);
		const float pOct = pam * COL_PENV_OCT * voice->pitchEg.level;

		pitchMul = (pOct != 0.0f) ? alk_exp2f(pOct) : 1.0f;
	}

	/* wtb: bind on a key change (an install, or a wav change by the menu,
	 * Morph, an LFO or automation) */
	if (isWtb && col_wtbKeyChanged(osc))
		col_wtbBind(voice);
	/* S096 P3: the wts frame positions, before the rows are picked */
	if (isWtb && voice->scan)
		col_scanControl(voice, count, (uint8_t)(voice->pitchJump == 1u ||
		                                        voice->pitchJump == 2u),
		                voice->oscLive);
	level = col_oscControl(voice, count, base, step, (uint8_t)(voice->pitchJump == 1u ||
	                                                          voice->pitchJump == 2u),
	                       isPwm, isWtb, pitchMul);
	/* the first note's block has jumped: from here the pitch slews */
	if (voice->pitchJump == 2u)
		voice->pitchJump = 0u;

	/*
	 * The right channel / second stage from the offsets (S095 P3 F9).
	 *
	 * What:       each offset is a PM63 byte stored / 127 (63/127 = 0), added
	 *             in its cell's own units and clamped to the cell's range:
	 *             cutR = cut + fro, resR = res + reo, driveR = drv + dro; the
	 *             envelope amount in fam's byte units, famR = fam + eno; the
	 *             second filter's type is typ under str, else rte's type.
	 * Why:        one filter shown with offsets; at zero offsets the right
	 *             filter equals the left (law CO-RTE).
	 */
	/* S096 P2 F2: each right value is left + (offset - 63 / 127). The
	 * bracket is exactly 0 at the offset's zero (the stored 63 / 127), so
	 * the right value is then the left one bit for bit; the earlier
	 * (left + offset) - 63 / 127 is not always the left value in float,
	 * and with the full-range filter envelope that one-ulp difference
	 * reached the cutoff (law CO-RTE). Same instruction count. */
	cutR = col_clamp01(voice->cut + (voice->cutOfs - 63.0f / 127.0f));
	resR = col_clamp01(voice->res + (voice->resOfs - 63.0f / 127.0f));
	driveR = col_clamp01(voice->drive + (voice->driveOfs - 63.0f / 127.0f));
	typeB = (voice->route == COL_RTE_STR || voice->route >= COL_RTE_COUNT)
	      ? voice->filtType : COL_RTE_TYPE(voice->route);

	/*
	 * The bus into the drive (C-D12): 1 / (full scale x sqrt(N)) x
	 * COL_HEADROOM (S095 P3: the stack's peaks stay inside the shaper at drv
	 * 0) times the drive gain 2^(4 drv); under pwm Saw/Rec times the stack's
	 * mean level (S095 P3 F2). S095 P5: N is the block's count, so pwm uses
	 * COL_NORM_PWM_WARP (1 / sqrt(6)) for Tri and COL_NORM_PWM
	 * (1 / sqrt(6) since S096 P2 F5) for Saw/Rec. wtb with no table installed is silenced here (the rows
	 * point at a stock row so the loops still read valid memory). str: the
	 * right channel's own gain from driveR. Mono: inGainR is the gain into
	 * the second filter, 2^(4 driveR) (Q7; 1 at drv 0, dro 0, as P2's
	 * shaper-only stage), folded into the first filter's output mix by the
	 * render loop.
	 */
	norm = COL_HEADROOM * (isPwm ? (isWarp ? COL_NORM_PWM_WARP : COL_NORM_PWM) * level
	                    : ((isWtb && !osc->sampleCacheData) ? 0.0f
	                       : ((isWtb && voice->scan) ? COL_NORM_SCAN : COL_NORM_WAV)));
	{
		/* S096 P3 assessment F7: the drive gains are kept apart from the
		 * stack's normalisation, so the noise can take them alone */
		const uint8_t isStr = (uint8_t)(voice->route == COL_RTE_STR ||
		                                voice->route >= COL_RTE_COUNT);

		dgL = alk_exp2f(COL_DRIVE_OCT * col_clamp01(voice->drive));
		dgR = alk_exp2f(COL_DRIVE_OCT * driveR);
		voice->inGain = norm * dgL;
		voice->inGainR = (isStr ? norm : 1.0f) * dgR;
		/* S103 P6: the mono mix (spr balance, mot serial <-> parallel), from
		 * the true second drive gain before the line below replaces it; mono
		 * only, so the stereo route's async is unchanged */
		if (!isStr)
			col_monoMixControl(voice, dgL, dgR);
		if (!isStr)
			dgR = dgL;   /* mono: the noise enters the first stage only */
	}

	/*
	 * Filters (draft §3, §4.2): fam (63 = none) x the filter envelope x
	 * COL_FENV_ST (the whole cutoff range since S096 P2 F2; was 72
	 * semitones); the left / first filter on fam, the right / second on
	 * fam + eno (S095 P3 F9; was C-D17's one amount on both).
	 * S096 P2 F2: famR is fam's byte value plus (eno - 63 / 127) x 127; the
	 * bracket is exactly 0 at eno's zero, so famR is then famL bit for bit.
	 * The earlier fam x 127 + eno x 127 - 126 fused into FMAs that left a
	 * residue of about 4e-6; at 72 semitones it rounded away, at the full
	 * range it reached the cutoff (law CO-RTE).
	 */
	{
		const float famB = voice->fAmount * 127.0f - 63.0f;

		famL = fminf(fmaxf(famB * (1.0f / 63.0f), -1.0f), 1.0f);
		famR = fminf(fmaxf((famB + (voice->envOfs - 63.0f / 127.0f) * 127.0f)
		                   * (1.0f / 63.0f), -1.0f), 1.0f);
	}
	/*
	 * S101 P2 CL5: both filters' controls every other block, each with a
	 * two-block ramp (col_svfControl2()); on the block between both carry
	 * their ramps on (col_svfCarry()). Both in the same block, so that with
	 * zero offsets the left and right filters stay identical bit for bit
	 * (law CO-RTE: alternating them left one a block behind the other). The
	 * parity is the noise corners' (nPhase, toggled later in this block by
	 * col_noiseControl()).
	 */
	if (voice->nPhase != 0u) {
		col_svfControl2(&voice->svfA, voice->cut, voice->res, voice->filtType,
		                famL * COL_FENV_ST * voice->fltEg.level);
		col_svfControl2(&voice->svfB, cutR, resR, typeB,
		                famR * COL_FENV_ST * voice->fltEg.level);
	} else {
		col_svfCarry(&voice->svfA);
		col_svfCarry(&voice->svfB);
	}

	/*
	 * The post-filter overdrive and tone (S095 P3 F10): the Alkaline's tables
	 * by the bytes (AlkalineVoice.c: alkOvdGain/alkOvdMakeup[drv],
	 * alkToneC[ton]); the overdrive crossfades in over its first 8 steps so
	 * drive 0 is exact.
	 */
	{
		const uint32_t oi = (uint32_t)voice->vcaDrive & 127u;

		voice->postGain = alkOvdGain[oi];
		voice->postMakeup = alkOvdMakeup[oi];
		voice->postWet = (oi >= COL_POST_WET_STEPS) ? 1.0f
		               : (float)oi * (1.0f / (float)COL_POST_WET_STEPS);
		voice->toneC = alkToneC[(uint32_t)voice->tone & 127u];
	}
	/* S096 P3 C2b: the noise's corners, damping, mix and gains this block. */
	col_noiseControl(voice, dgL, dgR, base);
}

/*
 * The noise's control for this block (S096 P3 C2b, plan §3.4; form B and
 * the note tracking / width make-up, user 2026-11-17).
 *
 * What:       tone t = (nto - 63) / 63 in -1..+1, width w = nwd / 127.
 *             The width-127 corners, in semitones above 20 Hz (0..115.7,
 *             the cutoff law):
 *               t > 0: HP h1 = t x 115.7, LP l1 = 115.7 (cuts lows);
 *               t < 0: HP h1 = 0, LP l1 = (1 + t) x 115.7 (cuts highs);
 *               t = 0: h1 = 0, l1 = 115.7 (the full band).
 *             As the width falls both corners close on c = (h1 + l1) / 2:
 *               h = c + w (h1 - c), l = c + w (l1 - c).
 *             Note tracking: both corners move by 0.85 (1 - w) x 12 x
 *             (base - log2 C3) semitones, clamped to 0..115.7: none at width
 *             127, 85 % of the note at width 0 (a note an octave above C3
 *             moves a width-0 band by 10.2 semitones).
 *             One corner per block, alternately (S096 P3 CPU work): it slews
 *             by COL_SLEW2 (0.4816, two blocks of ColSvf's 0.28) and its
 *             one-pole's G = g / (1 + g), g = tan(pi f / fs) (col_tanf(), one
 *             VDIV, plus the G division).
 *             Gains: level = nlv / 127; pan p = clamp((npn - 63) / 63, -1,
 *             1); the width make-up mk = 1 + 5.07 (1 - w)^2 (COL_NOISE_
 *             MAKEUP_W: x6.07 at width 0, which keeps the noise's RMS at
 *             tone 0); nGL = level x (1 - p) x 0.5 x dgL x mk / 32768 (the
 *             render loops filter the raw int16 RNG value), nGR likewise
 *             with (1 + p) and dgR (COL_HEADROOM x each channel's drive gain,
 *             S096 P3 assessment F7: nlv 127 at width 127 and drv 0 peaks at
 *             +-0.5 into the drive, a full stack's level).
 * Results:    t 0, w 1: HP at 20 Hz, LP at 15,963 Hz, flat, mk 1; t 0, w 0:
 *             both one-poles at 565 Hz (at C3), a broad peak about 6 dB down
 *             at its centre, mk 6.07; t +1, w 1: HP at 15,963 Hz; t -1, w 1:
 *             LP at 20 Hz. Width 0 is never "noise off": only nlv 0 closes it.
 * Why:        the brief (level, tone, width, pan) and the user's additions
 *             (tracking, width level); constant cost: every value runs the
 *             same arithmetic, level 0 included.
 * Inputs:     voice (the noise rows and states), dgL, dgR (this block's drive
 *             gains), base (the note's pitch in log2 Hz, before the slew and
 *             the pitch envelope).
 * Cost:       per block: one col_tanf() (one VDIV), one G division, one
 *             alk_exp2f() (the alternate-block trim; was two of each).
 * Accessors:  Colloid_calcVoiceAsync(), Colloid_initVoice().
 * Affiliates: col_renderPar(), col_renderSer() (the per-sample one-poles).
 */
static __attribute__((noinline)) void col_noiseControl(ColloidVoice *voice, const float dgL,
                                                        const float dgR, const float base)
{
	const float t = ((float)(voice->nTone & 127u) - 63.0f) * (1.0f / 63.0f);
	const float w = (float)(voice->nWidth & 127u) * (1.0f / 127.0f);
	const float h1 = (t > 0.0f) ? t * COL_CUT_ST_MAX : 0.0f;
	const float l1 = (t < 0.0f) ? (1.0f + t) * COL_CUT_ST_MAX : COL_CUT_ST_MAX;
	const float c = 0.5f * (h1 + l1);
	const float nw = 1.0f - w;
	const float trk = COL_NOISE_TRACK * nw * 12.0f * (base - COL_NOISE_TRACK_REF);
	const float hT = fminf(fmaxf(c + w * (h1 - c) + trk, 0.0f), COL_CUT_ST_MAX);
	const float lT = fminf(fmaxf(c + w * (l1 - c) + trk, 0.0f), COL_CUT_ST_MAX);
	const float mk = 1.0f + COL_NOISE_MAKEUP_W * nw * nw;

	/*
	 * One corner per block (S096 P3 CPU work, user 2026-11-17: the
	 * alternate-block trim). Even blocks slew the high-pass corner and
	 * compute G1, odd blocks the low-pass corner and G2: one alk_exp2f(),
	 * one col_tanf() and one division per block instead of two each, the
	 * same work every block (constant cost). Each corner slews by
	 * COL_SLEW2 = 1 - (1 - 0.28)^2 per update, so over two blocks it moves
	 * as far as ColSvf's 0.28 per block: the same time constant (about 3.5
	 * blocks, 2.5 ms). A corner's coefficient is at most one block (0.73 ms)
	 * older than the other's.
	 */
	if ((voice->nPhase ^= 1u) != 0u) {
		float g;

		voice->nHSt += COL_SLEW2 * (hT - voice->nHSt);
		g = col_tanf(COL_CUT_BASE_HZ * alk_exp2f(voice->nHSt * (1.0f / 12.0f)) * COL_PI_OVER_FS);
		voice->nG1 = g / (1.0f + g);
	} else {
		float g;

		voice->nLSt += COL_SLEW2 * (lT - voice->nLSt);
		g = col_tanf(COL_CUT_BASE_HZ * alk_exp2f(voice->nLSt * (1.0f / 12.0f)) * COL_PI_OVER_FS);
		voice->nG2 = g / (1.0f + g);
	}
	{
		const float level = (float)(voice->nLevel & 127u) * (1.0f / 127.0f) * mk;
		/* the one pan rule: clamp so stored 0 / 127 are exactly full left /
		 * right (127 - 63 / 63 is 1.016 unclamped) */
		const float p = fminf(fmaxf(((float)(voice->nPan & 127u) - 63.0f) * (1.0f / 63.0f),
		                            -1.0f), 1.0f);

		/* COL_NOISE_STACK (1 / 32768) folded in: the render loops filter
		 * the RNG's raw int16 value */
		voice->nGL = level * (1.0f - p) * (COL_HEADROOM * COL_NOISE_STACK) * dgL;
		voice->nGR = level * (1.0f + p) * (COL_HEADROOM * COL_NOISE_STACK) * dgR;
	}
}

/*
 * The stereo (rte str) filter and output loop (S095 P2, draft §3, §5;
 * S095 P3 F9, F10).
 *
 * What:       per sample n:
 *               L = M + 2S, R = M - 2S (the side bus carries s p / 2);
 *               xl = drive(L x inGain), xr = drive(R x inGainR) (the right
 *               channel's drive is drv + dro, S095 P3);
 *               filter A on xl, filter B on xr (the TPT step:
 *                 v3 = x - ic2; v1 = a1 ic1 + a2 v3; v2 = ic2 + a2 ic1 + a3 v3;
 *                 ic1 = 2 v1 - ic1; ic2 = 2 v2 - ic2;
 *                 y = mH x + mB v1 + mL v2);
 *               the overdrive col_post() on each, x amp (amp ramping
 *               linearly from the previous block's envelope level to this
 *               block's, x 32,767); the tone tz = o + c (tz - o) per
 *               channel;
 *               outL[n], right[n] = SSAT16(tz) (S095 P3 F10);
 *               every coefficient += its per-sample step.
 *               S096 P3 C2b (form B): the noise. n = RNG / 32768 -> the
 *               one-pole HP (n - its low-pass part) -> the one-pole LP ->
 *               added to each channel's drive input with nGL / nGR, so it
 *               passes
 *               the drive, both filters, the overdrive, the amp and the tone
 *               with the oscillators. Every sample reads the RNG (no skip at
 *               nlv 0: constant cost; nGL = nGR = 0 there, so the output is
 *               the S096 P2 output exactly, law CO-NOISE).
 *             The integrator states are written back; the coefficients are
 *             not (the next async starts the ramp on the targets).
 * Why:        the draft's measured f5_par form (72 per sample, no VDIV),
 *             plus the post stage: two VDIVs per sample (one per channel) and
 *             the two tone states (S095 P3, measured on the device); S096 P3:
 *             one VDIV per sample for both channels (col_postPair()).
 * S096 P3 CPU work: the filter coefficients step every COL_SUB_BLOCK (8)
 *             samples.
 *   What:     the loop runs four sub-blocks of 8 samples. Within a sub-block
 *             both filters' a1..a3 are constant, set to the ramp's value at
 *             the sub-block's centre (a + da x (8 j + 4)); after each sub-
 *             block they step by 8 da. Before, they ramped by da every
 *             sample. The integrator states, the amp ramp, the noise, the
 *             drive, the overdrive and the tone are unchanged (per sample).
 *   Why:      the six coefficients and six steps were live in registers for
 *             the whole loop; with the noise added the loop spilled 21 values
 *             per sample. Stepping per sub-block frees six registers and turns
 *             six adds per sample into six per 8 samples: 135 -> 121 per
 *             sample plus 38 per sub-block (≈ 125.8), 16 stack accesses.
 *   Sound:    the TPT filter takes any coefficient change without a jump in
 *             its state; a sub-block step is a quarter of the block's ramp
 *             (the cutoff and damping are still slewed per block by 0.28), so
 *             the steps fall at 5.5 kHz in quarters of a block's move. To be
 *             checked by ear on fast, resonant sweeps (S096 P3 CPU work).
 *             The mono loop (col_renderSer()) keeps the per-sample ramp.
 *             noinline: one call per block, kept out of the sync block's and
 *             the mixer's register allocation.
 * Accessors:  Colloid_calcVoiceSyncBlock() (rte str).
 */
static __attribute__((noinline)) void col_renderPar(ColloidVoice *voice, int16_t *outL)
{
	ColSvf *const A = &voice->svfA;
	ColSvf *const B = &voice->svfB;
	const int32_t *const busM = voice->busM;
	const int32_t *const busS = voice->busS;
	int16_t *const outR = voice->right;
	const float gin = voice->inGain;
	const float ginR = voice->inGainR;
	const float pg = voice->postGain, pmk = voice->postMakeup, pwet = voice->postWet;
	const float tc = voice->toneC;
	const float ampStep = (voice->ampEg.level - voice->ampLast)
	                    * (COL_OUT_SCALE / (float)OUTPUT_DMA_SIZE);
	const float da1A = A->da1, da2A = A->da2, da3A = A->da3;
	const float da1B = B->da1, da2B = B->da2, da3B = B->da3;
	const float mHA = A->mH, mBA = A->mB, mLA = A->mL;
	const float mHB = B->mH, mBB = B->mB, mLB = B->mL;
	/* S096 P3 C2b: the noise's per-block constants and its states */
	const float nG1 = voice->nG1, nG2 = voice->nG2;
	const float nGL = voice->nGL, nGR = voice->nGR;
	/* S096 P3 CPU work: the coefficients step once per 8 samples, at each
	 * sub-block's centre (a + da x (8 j + 4)); see the comment block */
	float a1A = A->a1 + 4.0f * da1A, a2A = A->a2 + 4.0f * da2A, a3A = A->a3 + 4.0f * da3A;
	float a1B = B->a1 + 4.0f * da1B, a2B = B->a2 + 4.0f * da2B, a3B = B->a3 + 4.0f * da3B;
	float ic1A = A->ic1, ic2A = A->ic2, ic1B = B->ic1, ic2B = B->ic2;
	uint32_t j;
	float nHpZ = voice->nHpZ, nLpZ = voice->nLpZ;
	float amp = voice->ampLast * COL_OUT_SCALE;
	float tzL = voice->toneZL, tzR = voice->toneZR;
	uint32_t n;

#pragma GCC unroll 1
	for (j = 0u; j < OUTPUT_DMA_SIZE; j += COL_SUB_BLOCK) {
#pragma GCC unroll 1
	for (n = j; n < j + COL_SUB_BLOCK; n++) {
		const int32_t m = busM[n];
		const int32_t s2 = busS[n] * 2;
		/* S096 P3 C2b: a fresh RNG value, the one-pole HP and the SVF */
		/* the RNG in int16 units: COL_NOISE_STACK is folded into nGL / nGR
		 * (the one-poles are linear), one multiply less per sample */
		const float nz = (float)col_rngRead();
		/* form B: one-pole TPT HP, then one-pole TPT LP (v = (x - s) G;
		 * lp = v + s; s = lp + v; hp = x - lp) */
		const float nv = (nz - nHpZ) * nG1;
		const float nlpo = nv + nHpZ;
		const float nhp = nz - nlpo;
		const float nv2 = (nhp - nLpZ) * nG2;
		const float nOut = nv2 + nLpZ;
		float xl, xr;
		float ol, orr;
		float v1, v2, v3, yl, yr;

		nHpZ = nlpo + nv;
		nLpZ = nOut + nv2;
		xl = col_drive((float)(m + s2) * gin + nOut * nGL);
		xr = col_drive((float)(m - s2) * ginR + nOut * nGR);

		v3 = xl - ic2A;
		v1 = a1A * ic1A + a2A * v3;
		v2 = ic2A + a2A * ic1A + a3A * v3;
		ic1A = 2.0f * v1 - ic1A;
		ic2A = 2.0f * v2 - ic2A;
		yl = mHA * xl + mBA * v1 + mLA * v2;

		v3 = xr - ic2B;
		v1 = a1B * ic1B + a2B * v3;
		v2 = ic2B + a2B * ic1B + a3B * v3;
		ic1B = 2.0f * v1 - ic1B;
		ic2B = 2.0f * v2 - ic2B;
		yr = mHB * xr + mBB * v1 + mLB * v2;

		/* S095 P3 F10: overdrive, the amp, then the tone (exact when open) */
		/* S096 P3: one VDIV for both channels (col_postPair()) */
		col_postPair(yl, yr, pg, pmk, pwet, &ol, &orr);
		ol *= amp;
		orr *= amp;
		tzL = ol + tc * (tzL - ol);
		tzR = orr + tc * (tzR - orr);
		outL[n] = (int16_t)__SSAT((int32_t)tzL, 16);
		outR[n] = (int16_t)__SSAT((int32_t)tzR, 16);
		amp += ampStep;
	}
	a1A += 8.0f * da1A; a2A += 8.0f * da2A; a3A += 8.0f * da3A;
	a1B += 8.0f * da1B; a2B += 8.0f * da2B; a3B += 8.0f * da3B;
	}
	A->ic1 = ic1A; A->ic2 = ic2A;
	B->ic1 = ic1B; B->ic2 = ic2B;
	voice->nHpZ = nHpZ;
	voice->nLpZ = nLpZ;
	voice->toneZL = tzL;
	voice->toneZR = tzR;
}

/*
 * The mono (rte = a filter type) filter and output loop (S095 P2, draft §3,
 * C-D16; S095 P3 F9, F10).
 *
 * What:       per sample: x = drive(M x inGain) -> filter A -> drive(g2 x
 *             y_A) -> filter B -> y; the overdrive col_post(y) x amp, the
 *             tone; outL[n] = right[n] = SSAT16(tz). g2 = inGainR (2^(4
 *             (drv + dro)), Q7) is folded into A's output mix (mH, mB, mL x
 *             g2) before the loop, so it costs nothing per sample; at drv 0,
 *             dro 0 it is 1, P2's shaper-only stage. The side bus is not
 *             read: the voice is mono and the stack's positions have no
 *             effect (S103 P6: spr and mot now set the filter mix here, see
 *             below; until then they showed "---").
 *             S096 P3 C2b: the noise, mono: one FMA into the first drive
 *             (the pan has no effect in a mono route).
 * Why:        the second shaper bounds the first filter's resonant peak into
 *             the second filter; dro sets how hard (the user's note: the
 *             second stage is the first plus offsets).
 * S103 P6 (S103_P6_COLLOID_TWEAKS.md §1): spr and mot set the two filters'
 *             mix in this route (they placed the stack in stereo only).
 *   What:     px = M x inGain + noise (the first drive's input); yAg = A's
 *             output with g2 folded (as before); B's input
 *               uB = drive((1 - cx) yAg + cx rD px),
 *             cx the dry-feed share, rD = dgR / dgL (px at B's own drive
 *             gain, B's input as its channel under str); the output
 *               y = oa yAg + ob yB,
 *             then the post stage as before. cx, oa, ob ramp per sample from
 *             the last block's ends to col_monoMixControl()'s targets.
 *   Why:      the law is col_monoMixControl()'s: spr 0 A only, 127 B only,
 *             63 both (serial: the full chain; parallel: equal power); mot 0
 *             serial, 127 parallel. At spr 63, mot 0 (cx 0, oa 0, ob 1)
 *             every new term is 0 x finite or 1 x v, so the output is the
 *             S102 loop's bit for bit (law CO-MONO1).
 *   Cost:     +3 ramps and about 8 operations a sample, against the measured
 *             26.8 a sample the mono modes sat under the stereo modes, which
 *             set the Colloid's charge (gate G6-1: every ser mode stays at or
 *             under its par mode).
 * Accessors:  Colloid_calcVoiceSyncBlock() (rte LP..Pek).
 */
static __attribute__((noinline)) void col_renderSer(ColloidVoice *voice, int16_t *outL)
{
	ColSvf *const A = &voice->svfA;
	ColSvf *const B = &voice->svfB;
	const int32_t *const busM = voice->busM;
	int16_t *const outR = voice->right;
	const float gin = voice->inGain;
	const float g2 = voice->inGainR;
	const float pg = voice->postGain, pmk = voice->postMakeup, pwet = voice->postWet;
	const float tc = voice->toneC;
	const float ampStep = (voice->ampEg.level - voice->ampLast)
	                    * (COL_OUT_SCALE / (float)OUTPUT_DMA_SIZE);
	const float da1A = A->da1, da2A = A->da2, da3A = A->da3;
	const float da1B = B->da1, da2B = B->da2, da3B = B->da3;
	/* the inter-stage gain folded into A's mix (exact at g2 = 1) */
	const float mHA = A->mH * g2, mBA = A->mB * g2, mLA = A->mL * g2;
	const float mHB = B->mH, mBB = B->mB, mLB = B->mL;
	/* S096 P3 C2b: the noise, mono (the pan has no effect in a mono route):
	 * one gain into the first drive (S103 P6: and, through px, B's dry
	 * feed). */
	const float nG1 = voice->nG1, nG2 = voice->nG2;
	const float nGM = 0.5f * (voice->nGL + voice->nGR);
	/* S103 P6: the mono mix (see the comment block above) */
	const float rD = voice->monoDry;
	const float cxS = voice->monoCXStep, oaS = voice->monoOAStep, obS = voice->monoOBStep;
	float cx = voice->monoCX, oa = voice->monoOA, ob = voice->monoOB;
	float a1A = A->a1, a2A = A->a2, a3A = A->a3, ic1A = A->ic1, ic2A = A->ic2;
	float a1B = B->a1, a2B = B->a2, a3B = B->a3, ic1B = B->ic1, ic2B = B->ic2;
	float nHpZ = voice->nHpZ, nLpZ = voice->nLpZ;
	float amp = voice->ampLast * COL_OUT_SCALE;
	float tz = voice->toneZL;
	uint32_t n;

	for (n = 0u; n < OUTPUT_DMA_SIZE; n++) {
		/* the RNG in int16 units: COL_NOISE_STACK is folded into nGL / nGR
		 * (the one-poles are linear), one multiply less per sample */
		const float nz = (float)col_rngRead();
		/* form B, as col_renderPar() */
		const float nv = (nz - nHpZ) * nG1;
		const float nlpo = nv + nHpZ;
		const float nhp = nz - nlpo;
		const float nv2 = (nhp - nLpZ) * nG2;
		const float nOut = nv2 + nLpZ;
		float v1, v2, v3, y;
		float x, px, yAg, uB;
		int16_t o;

		nHpZ = nlpo + nv;
		nLpZ = nOut + nv2;
		/* S103 P6: px is kept, B's dry feed scales it to B's own drive */
		px = (float)busM[n] * gin + nOut * nGM;
		x = col_drive(px);

		v3 = x - ic2A;
		v1 = a1A * ic1A + a2A * v3;
		v2 = ic2A + a2A * ic1A + a3A * v3;
		ic1A = 2.0f * v1 - ic1A;
		ic2A = 2.0f * v2 - ic2A;
		yAg = mHA * x + mBA * v1 + mLA * v2;
		/* S103 P6: B's input: A's output (serial) and / or the dry input
		 * (parallel); cx 0 is the S102 chain exactly */
		uB = col_drive((1.0f - cx) * yAg + (cx * rD) * px);

		v3 = uB - ic2B;
		v1 = a1B * ic1B + a2B * v3;
		v2 = ic2B + a2B * ic1B + a3B * v3;
		ic1B = 2.0f * v1 - ic1B;
		ic2B = 2.0f * v2 - ic2B;
		y = mHB * uB + mBB * v1 + mLB * v2;
		/* S103 P6: the balance (oa 0, ob 1: B's output alone, as S102) */
		y = oa * yAg + ob * y;

		/* S095 P3 F10: overdrive, the amp, then the tone (once: mono) */
		y = col_post(y, pg, pmk, pwet) * amp;
		tz = y + tc * (tz - y);
		o = (int16_t)__SSAT((int32_t)tz, 16);
		outL[n] = o;
		outR[n] = o;
		a1A += da1A; a2A += da2A; a3A += da3A;
		a1B += da1B; a2B += da2B; a3B += da3B;
		amp += ampStep;
		cx += cxS;   /* S103 P6: the mono mix's ramps */
		oa += oaS;
		ob += obS;
	}
	A->ic1 = ic1A; A->ic2 = ic2A;
	B->ic1 = ic1B; B->ic2 = ic2B;
	voice->nHpZ = nHpZ;
	voice->nLpZ = nLpZ;
	/* S103 P6: the mono mix starts the next block where this one ended */
	voice->monoCX = cx;
	voice->monoOA = oa;
	voice->monoOB = ob;
	/* both channels' tone states follow, so a change to str starts smooth */
	voice->toneZL = tz;
	voice->toneZR = tz;
}

/*
 * One block of pwm R-S (S099 P1; S-R draft §6.3, §6.4; S099 P2: REx
 * dropped, the widths Rec's).
 *
 * What:       for each of the COL_PWM_COUNT (6) oscillators o, with k =
 *             pwPos[o] (the block's end width index) and k0 = pwPos0[o] (its
 *             start):
 *               - the gate row: the octave row col_oscControl() picked for
 *                 the pulse forms (sawTable[octave], read back from row[o]),
 *                 lifted by OSC_CHOP_LIFT, at most row 10;
 *               - the widths: pwD = oscPwmDRec[k], pwD0 = oscPwmDRec[k0],
 *                 as col_oscControl() wrote them for every pulse form
 *                 (S099 P2, user: R-S narrows to Rec's 0.39 %; it used the
 *                 Saw floor of 2.54 %, D-5, and rewrote both here);
 *               - the pair's packed halves: g14 = oscChopGainQ14[row], rel =
 *                 oscChopRelRsQ15[k], rel x position / 2;
 *               - the stack's mean at the start and end widths, mid and side,
 *                 in bus units (dc x rel >> 16; the side also x position);
 *             then col_chopDcInit() starts both buses at minus that mean,
 *             gliding from the start to the end, and col_chopPairAdd() adds
 *             the three pairs. Finally the bus-to-drive gain: the async set
 *             inGain with the stack's mean Rec level (col_oscControl()'s
 *             return for a pulse form, oscPwmLevelRecQ14 / 16,384 averaged);
 *             the chop's level is rel x OSC_CHOP_LREF_RS per oscillator, and
 *             its bus multiplies halve the bus, so inGain (and inGainR in the
 *             stereo route) is scaled by 2 x Lref / that mean: one VDIV per
 *             block, chop forms only.
 * Why:        the chop runs in the sync block, not in the async, so
 *             col_oscControl()'s per-oscillator loop and
 *             Colloid_calcVoiceAsync() keep their code (S096 P3 noise update:
 *             anything added to that loop costs every mode); the values this
 *             pass replaces (row) is rewritten by the next
 *             block's col_oscControl() before anything else reads them.
 *             The mean needs no state: both ends of its glide come from the
 *             widths the voice already holds (S099 P1 deviation §0.3 item 4).
 * Range:      per oscillator dc x rel >> 16 < 6,200; the six summed, x 32
 *             (col_chopDcInit()'s Q5), < 1.2 M.
 * Inputs:     voice (the async ran this block: row, pwPos, pwPos0, posPair,
 *             phase, inc, inGain, inGainR, route, pwD, pwD0).
 * Outputs:    busM, busS; phase[0..5]; row (this block's); inGain, inGainR.
 * Cost:       per block: the six-oscillator loop, one VDIV, the init pass
 *             (6 a sample) and the three pairs (≈ 54 a pair a sample).
 * Accessors:  Colloid_calcVoiceSyncBlock() (typ pwm, wav R-S).
 * Affiliates: col_chopDcInit(), col_chopPairAdd() (ColloidOsc.c);
 *             oscChopTables.h; law CO-CHP.
 */
static __attribute__((noinline)) void col_chopBlock(ColloidVoice *voice)
{
	const int16_t *const curve = oscChopCurveRs;
	const int16_t *const dcTab = oscChopDcRsQ15;
	const int16_t *const relTab = oscChopRelRsQ15;
	const float lref = OSC_CHOP_LREF_RS;
	int32_t dcM0 = 0, dcM1 = 0, dcS0 = 0, dcS1 = 0;
	int32_t recSum = 0;
	uint32_t i;

/* The mean's four sums first: col_chopDcInit() must start both buses before
 * any pair adds, so this pass reads the widths, the level and the position
 * only (no row or width is written here). */
#pragma GCC unroll 1
	for (i = 0u; i < COL_PWM_COUNT; i++) {
		const uint32_t k = (uint32_t)(voice->pwPos[i] & 127u);
		const uint32_t k0 = (uint32_t)(voice->pwPos0[i] & 127u);
		const uint32_t half = (i & 1u) ? 16u : 0u;
		/* the oscillator's Q15 stereo position (posPair: even low, odd high) */
		const int32_t pos = (int32_t)(int16_t)(voice->posPair[i >> 1] >> half);
		const int32_t rel = relTab[k];
		const int32_t relPos = (rel * pos) >> 16;   /* rel x pos / 2, Q15 */
		recSum += oscPwmLevelRecQ14[k];
		dcM0 += ((int32_t)dcTab[k0] * rel) >> 16;
		dcM1 += ((int32_t)dcTab[k] * rel) >> 16;
		dcS0 += ((int32_t)dcTab[k0] * relPos) >> 16;
		dcS1 += ((int32_t)dcTab[k] * relPos) >> 16;
	}
	col_chopDcInit(voice->busM, -(dcM0 * 32), dcM0 - dcM1, -(dcS0 * 32), dcS0 - dcS1);
	/* then one pair at a time, its two halves built in registers (the arrays
	 * the first form used spilled on every iteration: 84 per oscillator, the
	 * pair form is about half that; C-G4) */
#pragma GCC unroll 1
	for (i = 0u; i < COL_PWM_COUNT / 2u; i++) {
		uint32_t gq = 0u, lv = 0u, lp = 0u;
		uint32_t h;

#pragma GCC unroll 1
		for (h = 0u; h < 2u; h++) {
			const uint32_t o = 2u * i + h;
			const uint32_t k = (uint32_t)(voice->pwPos[o] & 127u);
			const uint32_t half = h ? 16u : 0u;
			const int32_t pos = (int32_t)(int16_t)(voice->posPair[i] >> half);
			const int32_t rel = relTab[k];
			const int32_t relPos = (rel * pos) >> 16;
			/* the octave row col_oscControl() picked (a sawTable row) */
			uint32_t r = (uint32_t)(voice->row[o] - sawTable[0]) >> 10;

			r = (r + OSC_CHOP_LIFT > 10u) ? 10u : r + OSC_CHOP_LIFT;
			voice->row[o] = sawTable[r];
			gq |= (uint32_t)(uint16_t)oscChopGainQ14[r] << half;
			lv |= (uint32_t)(uint16_t)rel << half;
			lp |= (uint32_t)(uint16_t)relPos << half;
		}
		col_chopPairAdd(&voice->row[2u * i], &voice->phase[2u * i], &voice->inc[2u * i],
		                &voice->pwD[2u * i], &voice->pwD0[2u * i], gq, lv, lp,
		                curve, voice->busM);   /* busM then busS: one 64-word bus */
	}
	{
		/* the stack's level: 2 x Lref (the bus multiplies halve the bus) in
		 * place of the mean Rec level the async put into inGain */
		const float ratio = (2.0f * 16384.0f * (float)COL_PWM_COUNT) * lref / (float)recSum;

		voice->inGain *= ratio;
		if (voice->route == COL_RTE_STR || voice->route >= COL_RTE_COUNT)
			voice->inGainR *= ratio;
	}
}

/* S096 P2 F5: the warp loops take busM as one 64-word bus, mid then side */
_Static_assert(offsetof(ColloidVoice, busS) ==
                   offsetof(ColloidVoice, busM) + OUTPUT_DMA_SIZE * sizeof(int32_t),
               "busS must follow busM directly (col_warpStore/Add)");

void Colloid_calcVoiceSyncBlock(ColloidVoice *voice, int16_t *buf, uint8_t size)
{
	/*
	 * One block (S095 P2; S095 P3 F2, F9).
	 *
	 * What:       the oscillator loops, the first storing the buses and every
	 *             further one adding:
	 *               typ pwm, wav Tri: col_warpStore/Add per oscillator
	 *                 (COL_PWM_WARP_COUNT, 6 since S095 P5), W/ra/rb from
	 *                 oscPwmTri* (S099 P1 §15.10: pwm Sin dropped),
	 *                 gliding from the block's start width index pwPos0 to
	 *                 its end index pwPos (S096 P2 F5);
	 *               typ pwm, wav Saw or Rec: col_pwmPairStore/Add per pair
	 *                 (COL_PWM_COUNT, 6 since S096 P2 F5), sign +1 (Saw) or -1
	 *                 (Rec), the second read gliding from pwD0 to pwD (S096 P2
	 *                 F5);
	 *               typ pwm, wav R-S (S099 P1): col_chopBlock() (the
	 *                 mean's start pass and three col_chopPairAdd() calls);
	 *               typ wts: col_scanPairStore/Add per pair (COL_SCAN_COUNT),
	 *                 g and dg from pwD0 / pwD (S096 P3);
	 *               otherwise: col_oscPairStore/Add per pair (COL_OSC_COUNT);
	 *             then the filter/output loop of the route (rte str stereo,
	 *             any other value mono).
	 * Why:        one branch per block for the form and one for the route,
	 *             outside every loop; the count depends on typ only (constant
	 *             cost). Both routes run both filters every block.
	 * Inputs:     voice (the async ran this block), buf (the left output).
	 * Outputs:    buf, voice->right; phases, buses, filter and tone states.
	 */
	const uint8_t isPwm = (uint8_t)(voice->osc.oscType == OSC_TYPE_PWM);
	const uint8_t form = (voice->osc.waveform < COL_PWM_WAVE_COUNT)
	                   ? voice->osc.waveform : COL_PWM_REC;
	uint32_t j;

	(void)size;   /* the voice always renders OUTPUT_DMA_SIZE */
	if (isPwm && COL_PWM_IS_WARP(form)) {
		const uint32_t *const tW  = oscPwmTriW;
		const uint32_t *const tRa = oscPwmTriRa;
		const uint32_t *const tRb = oscPwmTriRb;

		for (j = 0u; j < COL_PWM_WARP_COUNT; j++) {
			const uint32_t k = voice->pwPos[j] & 127u;
			const uint32_t k0 = voice->pwPos0[j] & 127u;
			/* S096 P2 F5: the glide from the block's start width to its
			 * end width, (end - start) / 32 per sample */
			const int32_t dW = ((int32_t)(tW[k] - tW[k0])) / (int32_t)OUTPUT_DMA_SIZE;
			const int32_t dRa = ((int32_t)(tRa[k] - tRa[k0])) / (int32_t)OUTPUT_DMA_SIZE;
			const int32_t dRb = ((int32_t)(tRb[k] - tRb[k0])) / (int32_t)OUTPUT_DMA_SIZE;
			/* the oscillator's Q15 position into the low half */
			const uint32_t pq = (j & 1u) ? (voice->posPair[j >> 1] >> 16)
			                             : (voice->posPair[j >> 1] & 0xFFFFu);

			if (j == 0u)
				col_warpStore(voice->row[0], &voice->phase[0], voice->inc[0],
				              tW[k0], tRa[k0], tRb[k0], dW, dRa, dRb, pq,
				              voice->busM);
			else
				col_warpAdd(voice->row[j], &voice->phase[j], voice->inc[j],
				            tW[k0], tRa[k0], tRb[k0], dW, dRa, dRb, pq,
				            voice->busM);
		}
	} else if (isPwm && COL_PWM_IS_CHOP(form)) {
		/* S099 P1: the chopped waves (the dispatch costs pwm Saw/Rec about 2
		 * instructions a block, ≈ +0.06 a sample; measured at gate C-G4) */
		col_chopBlock(voice);
	} else if (isPwm) {
		const int32_t sign = (form == COL_PWM_SAW) ? 1 : -1;

		col_pwmPairStore(&voice->row[0], &voice->phase[0], &voice->inc[0], &voice->pwD[0],
		                 &voice->pwD0[0], voice->posPair[0], voice->busM, voice->busS, sign);
		for (j = 1u; j < COL_PWM_COUNT / 2u; j++)
			col_pwmPairAdd(&voice->row[2u * j], &voice->phase[2u * j], &voice->inc[2u * j],
			               &voice->pwD[2u * j], &voice->pwD0[2u * j], voice->posPair[j],
			               voice->busM, voice->busS, sign);
	} else if (voice->scan && voice->osc.oscType == OSC_TYPE_WTB) {
		/* S096 P3 C2c: the wavetable scan, two adjacent frames per read,
		 * blended by a Q31 g gliding from pwD0 to pwD (dg = (g1 - g0) / 32). */
		for (j = 0u; j < COL_SCAN_COUNT / 2u; j++) {
			const uint32_t o = 2u * j;
			const uint32_t g0 = (uint32_t)voice->pwD0[o] << 16;
			const uint32_t g1 = (uint32_t)voice->pwD0[o + 1u] << 16;
			uint32_t g[2];
			int32_t dg[2];

			g[0] = g0;
			g[1] = g1;
			dg[0] = (int32_t)((((int64_t)((uint32_t)voice->pwD[o] << 16)) - (int64_t)g0) >> 5);
			dg[1] = (int32_t)((((int64_t)((uint32_t)voice->pwD[o + 1u] << 16)) - (int64_t)g1) >> 5);
			if (j == 0u)
				col_scanPairStore(&voice->row[o], &voice->phase[o], &voice->inc[o],
				                  g, dg, voice->posPair[j], voice->busM);   /* busM then busS: one 64-word bus */
			else
				col_scanPairAdd(&voice->row[o], &voice->phase[o], &voice->inc[o],
				                g, dg, voice->posPair[j], voice->busM);   /* busM then busS: one 64-word bus */
		}
	} else {
		col_oscPairStore(&voice->row[0], &voice->phase[0], &voice->inc[0],
		                 voice->posPair[0], voice->busM, voice->busS);
		for (j = 1u; j < COL_OSC_COUNT / 2u; j++)
			col_oscPairAdd(&voice->row[2u * j], &voice->phase[2u * j], &voice->inc[2u * j],
			               voice->posPair[j], voice->busM, voice->busS);
	}
	if (voice->route == COL_RTE_STR || voice->route >= COL_RTE_COUNT)
		col_renderPar(voice, buf);
	else
		col_renderSer(voice, buf);
}

uint8_t Colloid_isQuiet(const ColloidVoice *voice)
{
	return (uint8_t)(voice->ampEg.stage == COL_EG_IDLE);
}

/*
 * Is the note sounding? (S106 P4; plan §4.7 R2, §5.3.)
 *
 * What:       1 while the amp envelope is in attack, decay or sustain (an open
 *             gate, or a held sus); 0 when idle or releasing.
 * Why:        the one definition of "the note sounds" for the legato rule
 *             (Colloid_triggerVoice(): legato only over a sounding note, SD3)
 *             and for sustain-mode recording, which records s-l only when the
 *             track's note still sounds at the next note-on
 *             (instrumentManager_colloidAmpSounding()).
 * Context:    main loop / render context; one byte read.
 */
uint8_t Colloid_isSounding(const ColloidVoice *voice)
{
	return (uint8_t)(voice->ampEg.stage >= COL_EG_ATTACK &&
	                 voice->ampEg.stage <= COL_EG_SUSTAIN);
}

/*
 * The gate's entry points (S096 P3 C1, plan §2.2).
 *
 * Colloid_gateRelease(voice, brk)
 *   What:     closes the gate: gateLeft = 0. With an effective sustain the
 *             note still holds (the length special never ends a sustained
 *             note, the brief). brk 1 also sets susBreak, so the sustain no
 *             longer holds it either: a forced release (mute, a Scene/track
 *             change without a sus-on step).
 *   Callers:  InstrumentManager (the slot's release request, consumed in
 *             instrumentManager_calcSlotAsync(); instrumentManager_muteRelease()).
 * Colloid_gateRenew(voice, stepSamples)
 *   What:     gateLeft = stepSamples: a roll carried across a step boundary
 *             keeps its gate for the new step (voiceControl_resetOnly() path).
 *   Callers:  instrumentManager_renewGate().
 * Colloid_setMidiHold(voice, on)
 *   What:     the paraphonic hold (MidiNoteModes.c through
 *             instrumentManager_setMidiHold()); see the state block.
 * Colloid_changeArm(voice)
 *   What:     the track's played Scene changed: changeArm 1, susSeen 0.
 * Colloid_changeDecide(voice)
 *   What:     the track's first step event in the new Scene has been drained
 *             and fired: if no trigger cleared changeArm, no drained entry
 *             wrote sus = on (susSeen) and no MIDI keys hold the voice, the
 *             note is released with susBreak (plan §2.1 rule 6, decided Q4).
 * Colloid_noteSustainWrite(voice, value)
 *   What:     the drain wrote the sus row; value 1 sets susSeen.
 *   Callers:  instrumentManager_automationWritten() (seq_writeInstrumentAutomation()).
 * Context:    all foreground (main loop or render context, never TIM3); each
 *             writes single bytes or one int32 read by the next async.
 */
void Colloid_gateRelease(ColloidVoice *voice, const uint8_t brk)
{
	voice->gateLeft = 0;
	if (brk)
		voice->susBreak = 1u;
}

void Colloid_gateRenew(ColloidVoice *voice, const uint32_t stepSamples)
{
	voice->gateLeft = (int32_t)((stepSamples > 0x7FFFFFFFu) ? 0x7FFFFFFFu : stepSamples);
}

void Colloid_setMidiHold(ColloidVoice *voice, const uint8_t on)
{
	voice->midiHold = (uint8_t)(on != 0u);
}

void Colloid_changeArm(ColloidVoice *voice)
{
	voice->changeArm = 1u;
	voice->susSeen = 0u;
}

void Colloid_changeDecide(ColloidVoice *voice)
{
	if (voice->changeArm && !voice->susSeen && !voice->midiHold)
		Colloid_gateRelease(voice, 1u);
	voice->changeArm = 0u;
}

void Colloid_noteSustainWrite(ColloidVoice *voice, const uint8_t value)
{
	if (value)
		voice->susSeen = 1u;
}

void Colloid_setOscType(ColloidVoice *voice, const uint8_t typ)
{
	OscInfo *const osc = &voice->osc;
	/* the byte -> the platform type: 0 wav, 1 wtb, 2 and above pwm; S096 P3:
	 * 3 (wts) is OSC_TYPE_WTB plus the scan flag */
	const uint8_t scan = (uint8_t)(typ == COL_TYP_WTS);
	const uint8_t type = (typ == COL_TYP_WAV) ? OSC_TYPE_WAV
	                   : (((typ == COL_TYP_WTB) || scan) ? OSC_TYPE_WTB : OSC_TYPE_PWM);
	/* the new list's length: Saw..Sin, Tri..R-S (S095 P3 F2; S099 P1/P2), or
	 * the installed tables */
	const uint8_t count = (type == OSC_TYPE_WTB) ? sampleMemory_getNumWavetables()
	                    : ((type == OSC_TYPE_PWM) ? (uint8_t)COL_PWM_WAVE_COUNT
	                                              : (uint8_t)COL_WAVE_COUNT);
	const uint8_t last = count ? (uint8_t)(count - 1u) : 0u;
	uint32_t i;

	if (type == osc->oscType && scan == voice->scan)
		return;
	osc->oscType = type;
	voice->scan = scan;
	/* the stored byte is used as it is, clamped to an entry that exists
	 * (the platform's typ rule, S087 P0 r8) */
	if (osc->waveform > last)
		osc->waveform = last;
	osc->sampleCacheLooped = COL_BIND_NONE;
	if (type == OSC_TYPE_WTB && scan)
		voice->oscLive = 0u;   /* S096 P3: the scan positions land at once */
	if (type == OSC_TYPE_PWM) {
		const int32_t pos = (int32_t)(osc->position & 127u);
		const float scale = col_pwmScale(voice);

#pragma GCC unroll 1
		for (i = 0u; i < COL_OSC_MAX; i++)
			voice->pwPos[i] = col_pwmTarget(pos, voice->rnd[i], scale);
	}
}
