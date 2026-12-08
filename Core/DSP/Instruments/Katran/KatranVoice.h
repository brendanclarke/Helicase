/*
 * KatranVoice.h - the Katran drone / noise voice (S103 P1).
 *
 * What:       the eighth instrument type: a dual feedback core after the
 *             noise-synth patch (D§1). Per core: an exciter (Osc 1, a table
 *             or the arena: its type, KAT_TYPE_*) -> the loop distortion
 *             (two shaped channels) -> the band filter (S105 P1 A4: a one-pole
 *             high-pass then a one-pole low-pass, their corners from cutoff /
 *             width / offset, with a resonance feedback that rises as the
 *             band narrows; it replaced the F1 TPT SVF and the F2 low-cut) ->
 *             a 2,048-sample delay ring in one FxBuffer voice unit, whose
 *             output re-clocks the exciter (hard sync on a threshold
 *             crossing). Osc 2 (its own type and wave since S105 P1 A8) rings
 *             each core's distortion channel 1; the VCA pair gives the patch's
 *             asymmetric pair (core A = ring + AMP2(loop), core B = ring +
 *             AMP1(ring)). Then F3 (one coefficient set for both sides, after
 *             the stereo matrix) and the stereo matrix: the rotation, the
 *             width, the chaos envelope CE1 and the output scale in one
 *             ramped 2x2 gain (S103 P4). Stereo: buf receives L, the voice's
 *             right[] R (instrumentManager_slotRight()).
 *             S103 P2: core A runs at the full rate; core B at half rate, its
 *             output interpolated 2x (KAT_HALF_N below; S103_P2_KATRAN_DUAL_
 *             FULL-HALF_IMPLEMENTATION.md).
 *             S103 P4: the cores are A and B (they were L and R). They sound
 *             different by design, so the output stage rotates and spreads
 *             them across the field (kat_rotate, the width) and neither core
 *             belongs to one side (S103_P4_KATRAN_AB_ROTATION_CPU.md).
 * Why:        S103_KATRAN_NOISE_SYNTH.md revision 3; S103_P1_IMPLEMENTATION.md.
 *             The graph runs every block whatever the note state (constant
 *             CPU); triggers do not restart anything, they kick the loop.
 * Behaviour:  run (127 on; 0..126 a decay of 0.25..60 s), the kick (re-arm,
 *             burst, swell), the transport stop decay, boot silence until the
 *             first kick or start, and the pending-apply fade (P§3.1-§3.2).
 * RAM:        sizeof(KatranVoice) <= 1,200 B (InstrumentManager.c asserts it;
 *             the slot reserve is 1,264 B). No other RAM.
 * Affiliates: KatranOsc.h (the oscillator loops), KatranTables.h,
 *             KatranParameters.c (the rows bound into this struct),
 *             InstrumentManager.c (dispatch, units), FxBuffer.h
 *             (fxbuf_arenaView()).
 */
#ifndef KATRANVOICE_H_
#define KATRANVOICE_H_

#include <stdint.h>
#include "Oscillator.h"    /* OscInfo, OSC_TYPE_*, OUTPUT_DMA_SIZE */
#include "lfo.h"           /* Lfo (the platform LFO) */
#include "KatranTables.h"  /* the per-block law tables */

/* The two cores' delay rings (S103 P1 §4, C3). Each core owns one ring of
 * KAT_RING samples inside one FxBuffer voice unit; power of two so the wrap
 * is a mask. */
#define KAT_RING            2048u
#define KAT_RING_MASK       (KAT_RING - 1u)
/*
 * The delay read is the timed tap alone (S109).
 *
 * What:       each core's delay output D is the interpolated tap at T; the
 *             second, fixed tap one block back (the dry tap, D = (timed +
 *             dry) / 2 since S103 P1) is gone.
 * Why:        the fixed tap laid a 1,378 Hz comb (0.73 ms) under the tim comb
 *             in every feedback path, so the loop resonated at tim's pitch at
 *             half strength at most. Without it the loop is one comb at tim
 *             (dtk tracks it to Osc 2), the "more comb" request. It also
 *             removes 5 instructions a sample from core A's read and 4 per
 *             half-rate sample from core B's, which pays for the slew, SRR
 *             and polarity rows. Every Katran patch changes (an audible
 *             change; no migration).
 * Level:      content above ~700 Hz is up to 3 dB louder in D than the mean
 *             of two taps gave; tools/dsp_test/baselines/s109/kat_level.txt
 *             records the --level print before and after.
 */
/*
 * The half-rate core (S103 P2, S103_P2_KATRAN_DUAL_FULL-HALF_IMPLEMENTATION.md).
 *
 * What:       core A runs at the full rate (32 samples a block); core B at
 *             half rate (KAT_HALF_N = 16 samples a block at fs / 2). Core B's
 *             ring, delay time (tNow[1], tStep[1]) and loop filter run in
 *             half-rate
 *             samples; its output is interpolated to the full rate into
 *             right[] (the core B block, before the stereo matrix). Its delay
 *             time is pitch-matched: tNow[1] = tNow[0]'s
 *             law / 2, so the same tim gives the same comb pitch on both
 *             cores (spr and drift still separate them).
 * Why:        the two full-rate cores measured 534.7 instructions a sample
 *             (S103_P1_IMPLEMENTATION.md §15); a half-rate second core keeps
 *             two independent loops for about half the second core's cost
 *             (your decision, 2026-11-24). Core B's loop band stops at 11 kHz.
 */
#define KAT_HALF_N          (OUTPUT_DMA_SIZE / 2u)
#define KAT_TIME_MIN_H      16.0f
/* The tim law's ends in samples (KatranTables.c katTimeSamples[]). The top
 * plus spread and drift stays inside the 2,048 ring (C3). */
#define KAT_TIME_MIN        32.0f
#define KAT_TIME_MAX        1792.0f
/* spr above its centre spreads the two delay times by +-12 % (P§8.2). */
#define KAT_SPREAD_TIME     0.12f
/* spr below its centre cross-couples the cores; at 0 the cross-feedback is
 * this (P§8.2). */
#define KAT_XFB_MAX         0.6f
/* The feedback clamp: fbk alone, and feedback + cross-feedback + swell
 * together (P§5). */
#define KAT_FB_CLAMP        0.95f
#define KAT_FB_CLAMP_SUM    1.1f
/* The arena read window: one wavetable frame (P§3.4). */
#define KAT_ARENA_WIN       1024u
/* The arena read form's one-pole DC block: ~10 Hz, k = 2 pi f / fs. */
#define KAT_DC_K            0.00142466f
/* The weight of OSC B's wrap in the sync sum (P§3.4/L3). */
#define KAT_SYNC_P          0.5f
/*
 * An oscillator's type (S105 P1 A8; the osc1_type and kat_b_type bytes).
 *
 * What:       0 wav, 1 wtb, 2 pwm (alkTypeNames' order: the table forms),
 *             3 buf (the arena window read). Osc 1's buf is aBuf (its
 *             osc.oscType keeps the table type it had, so leaving buf
 *             restores its wave); Osc 2's type is the bType byte itself, its
 *             table type bOscType.
 * Why:        S105 P1 A8 (your proposal): the buffer read is a type of each
 *             oscillator. It replaced the src selector (off / A / B / AB),
 *             which overrode the one typ / wav pair that both oscillators
 *             shared. Each oscillator now has its own type and wave.
 *             Per oscillator, not per core (Q-A11): Osc 1's two copies
 *             (1a core A, 1b core B) share Osc 1's type.
 */
#define KAT_TYPE_WAV        0u
#define KAT_TYPE_WTB        1u
#define KAT_TYPE_PWM        2u
#define KAT_TYPE_BUF        3u
#define KAT_TYPE_COUNT      4u
/*
 * The band filter's laws (S105 P1 A4; constants by ear).
 *
 * KAT_BAND_OFS_ST     ofs at +-63 moves core A's corners up and core B's
 *                     down by this many semitones (and the reverse).
 * KAT_BAND_RES_W      the width below which resonance starts (w = wid / 127).
 * KAT_BAND_R_MAX      the resonance feedback at width 0: r Gc <= 0.9 with the
 *                     coincident one-poles' centre gain Gc = 0.5.
 * KAT_BAND_MK         the make-up: mk = 1 + KAT_BAND_MK (1 - w)^2.
 * KAT_BAND_TRACK      the loop-pitch tracking at width 0 (none at 127):
 *                     both corners move by 0.85 (1 - w) (loopSt - ref).
 * KAT_BAND_TRACK_REF  ref: the loop pitch of tim 74 (init.kat), 32.7
 *                     semitones above 20 Hz (132 Hz).
 */
#define KAT_BAND_OFS_ST     24.0f
#define KAT_BAND_RES_W      0.5f
#define KAT_BAND_R_MAX      1.8f
#define KAT_BAND_MK         1.0f
#define KAT_BAND_TRACK      0.85f
#define KAT_BAND_TRACK_REF  32.7f
/*
 * The chaos envelopes' laws (S105 P1 A3; constants by ear).
 *
 * KAT_CE_N_MAX     the slow envelope's whole multiple of the fast one's
 *                  cycle: N = 1 + round(KAT_CE_N_MAX x (cyc / 127)^2), 1..8.
 * KAT_CE_PULL_F    imd's cross-rate pull on the fast envelope (by the slow
 *                  one's level), KAT_CE_PULL_S on the slow one (by the
 *                  fast one's).
 * KAT_CE_ROT       the skew pair's turn per slow cycle at imd 127, in turns
 *                  (a quarter: opposite -> same -> swapped -> same -> ...).
 * KAT_CE_BAND_ST   the slow envelope's reach on both band corners at chs
 *                  127: +-24 semitones about the cutoff (48 (L - 0.5)).
 * KAT_CE_F3_ST     the same on F3, half (+-12).
 */
#define KAT_CE_N_MAX        7.0f
#define KAT_CE_PULL_F       0.8f
#define KAT_CE_PULL_S       0.4f
#define KAT_CE_ROT          0.25f
#define KAT_CE_BAND_ST      48.0f
#define KAT_CE_F3_ST        24.0f
/*
 * The patch LFO's clock pull (S105 P1 A2; by ear).
 *
 * KAT_PLFO_PULL     the pull per block toward the master clock's phase at
 *                   slf 0 (about 70 ms); x (1 - 0.9 slf') above.
 * KAT_PLFO_TPS_BPM  96-PPQ ticks per second per BPM: 96 / 60.
 */
#define KAT_PLFO_PULL       0.01f
#define KAT_PLFO_TPS_BPM    1.6f
/*
 * Osc 2's action on each core (S105 P1 A6; S109: sample-rate reduction).
 *
 * What:       KAT_RM_RING both cores ring (Osc 2 x Distortion ch 1 at the
 *             output, the crossfade of kat_outGains()); KAT_RM_FMA core A's
 *             loop is phase-modulated by Osc 2 (its delay read displaced by
 *             k x B[n]) and core B rings; KAT_RM_FMB the reverse; KAT_RM_FAB
 *             both cores FM. A core in FM has no ring (its b = 0) and
 *             ringDepth is its FM depth: k = (ringDepth / 127)^2 x
 *             KAT_PM_MAX samples (core B half, in its half-rate samples).
 *             S109: KAT_RM_SRA / _SRB / _SAB put core A, core B or both in
 *             sample-rate reduction: the core's delay read is held between
 *             Osc 2's wraps (the LSB of every blkB sample), a sample-and-hold
 *             clocked at Osc 2's pitch inside the loop, so the aliasing
 *             builds with the feedback. An SRR core keeps ringing by
 *             ringDepth (its b is kept; ringDepth 0 is pure SRR) and has no
 *             PM (pmQ 0, so the delay keeps its full time range).
 * Why:        your point P6: the ring switches to FM per core. Phase-
 *             modulating the loop acts where the ring acts (on the core's
 *             own signal, Distortion ch 1 being the delay output) and builds
 *             up with feedback; it leaves the Osc 1 loops untouched. S109:
 *             "srr in katran added alongside ringmod/fm", per core like FM
 *             (D3).
 * Hold:       a hold longer than 2,048 - T samples (Osc 2 below about
 *             fs / (2,048 - T)) reads what the ring has since written at the
 *             held index: a jump, part of the sound; Osc 2 is not floored.
 */
#define KAT_RM_RING         0u
#define KAT_RM_FMA          1u
#define KAT_RM_FMB          2u
#define KAT_RM_FAB          3u
#define KAT_RM_SRA          4u
#define KAT_RM_SRB          5u
#define KAT_RM_SAB          6u
#define KAT_RM_COUNT        7u
#define KAT_PM_MAX          8.0f      /* full-rate samples at depth 127 (by ear) */
/*
 * The loop polarity (S109, kat_polarity).
 *
 * What:       KAT_POL_POS 0 (today) or KAT_POL_NEG 1: every ring write of both
 *             cores is negated, so each core is a negative loop: the comb's
 *             peaks move to the odd multiples of 1 / (2 T), the hollow,
 *             octave-down comb. KAT_POL_COUNT names the list (katPolarityNames).
 * Why:        "more comb type stuff in katran's delay line feedback" (S109).
 *             Negating the ring-write gain negates both returns (fb x D and the
 *             band's sL) at once, which the negative comb needs; a sign on fb
 *             alone left the band's return positive and the two partly
 *             cancelled.
 */
#define KAT_POL_POS         0u
#define KAT_POL_NEG         1u
#define KAT_POL_COUNT       2u
/* S105 P1 A7: Osc 2's self-feedback is scaled down above this pitch (Hz),
 * against aliasing of the harmonics it adds. */
#define KAT_SDB_FMAX        2000.0f
/* The loop forms (KatranOsc.c): a stock row / wavetable frame, the two-read
 * pulse, the warped triangle, or the arena window read. */
#define KAT_FORM_PLAIN      0u
#define KAT_FORM_PWMD       1u
#define KAT_FORM_WARP       2u
#define KAT_FORM_ARENA      3u
/* A pending-apply fade request lasts this many blocks without renewal
 * (Q9; one render block is ~0.73 ms). */
#define KAT_FADE_HOLD       64u
/* gr == 0 for this many blocks before the voice reports quiet: longer than
 * one ring, so every delay holds silence (KAT_RING / 32 + margin). */
#define KAT_QUIET_BLOCKS    72u
/* The K1 re-arm ramp: ~5 ms at 32 samples a block. */
#define KAT_KICK_REARM      7u
/* The output normalisation (P§5; S105 P1 A5: raised from 0.5 to the value
 * measured in tools/dsp_test/baselines/s105/level.txt, which puts init.kat's
 * RMS on init.col's within 1 dB; the drive's cubic catches the peaks). */
#define KAT_OUT_NORM        1.49f
/*
 * The rotation (S103 P4, kat_rotate).
 *
 * What:       rot 0 holds the rotation still; 1..127 turn it at
 *             KAT_ROT_HZ_MIN x (KAT_ROT_HZ_MAX / KAT_ROT_HZ_MIN)^((rot - 1) / 126)
 *             Hz: 0.01 Hz (a turn in 100 s) .. 4 Hz. The chaos row jitters
 *             each turn's rate by up to 2^(+-KAT_ROT_JIT x chs').
 * Why:        the two cores sound different (A full rate, B half rate), so
 *             they move around the field instead of owning L and R.
 */
#define KAT_ROT_HZ_MIN      0.01f
#define KAT_ROT_LOG2_SPAN   8.64385619f   /* log2(4 / 0.01) */
#define KAT_ROT_JIT         0.5f
/*
 * The bipolar width (S103 P5, kat_width; stored 63 = display 0).
 *
 * What:       display 0 is full spread with no collapse as the cores cross;
 *             0 .. -KAT_WID_BLEND blends to the collapsing pan law (reached at
 *             -12); below, that law narrows to mono at -63; above 0, wider
 *             (M/S side gain to 2) on the no-collapse form
 *             (KatranVoice.c kat_stereoTargets()).
 */
#define KAT_WID_BLEND       12
/* The wavetable bind tag in osc.sampleCacheLooped (the Colloid's rule). */
#define KAT_BIND_NONE       0u
#define KAT_BIND_WTB        1u

/*
 * One TPT state-variable filter, Katran form (S103 P1).
 *
 * What:       the Colloid's ColSvf (ColloidVoice.h) without the targets t1..t3:
 *             the next block's start is a + 32 da, computed at the start of
 *             the next control. ic1, ic2 the states; a1..a3 the coefficients
 *             at the block's start; da1..da3 the per-sample steps; mH mB mL
 *             the output mix; cutSt the slewed cutoff in semitones above
 *             20 Hz; k the slewed damping.
 * Why:        three floats fewer per filter (12 B x 3 filters) for the slot
 *             budget; the arithmetic is the Colloid's. S105 P1: used by F3
 *             only (a1, da1, ic1, ic2, mL, cutSt); the loop filters are
 *             KatBand.
 */
typedef struct { float ic1, ic2, a1, a2, a3, da1, da2, da3, mH, mB, mL, cutSt, k; } KatSvf;

/*
 * One core's band filter (S105 P1 A4).
 *
 * What:       sH, sL the high-pass and low-pass one-pole states (sL is also
 *             the band's output, fed back one sample late for the
 *             resonance); gH, gL the one-pole coefficients at the block's
 *             start and dgH, dgL their per-sample steps; hSt, lSt the slewed
 *             corners in semitones above 20 Hz; r the resonance feedback and
 *             mk the input make-up for this block.
 * Why:        S105_P1_KATRAN_FURTHER_TWEAKS.md §A4: F1 (a TPT SVF with a
 *             type) and F2 (a fixed low-cut) both high-passed; one band with
 *             Colloid's corner law (col_noiseControl()) does both jobs.
 *             40 B a core, against 52 B for a KatSvf plus 4 B for f2x and a
 *             share of f2K: the pair is 36 B smaller.
 */
typedef struct { float sH, sL, gH, gL, dgH, dgL, hSt, lSt, r, mk; } KatBand;

/*
 * One chaos envelope (S103 P1, P§3.3; S105 P1 A3: the four-row law).
 *
 * What:       level 0..peak; up, down: the per-block steps of the current
 *             cycle's rise and fall (linear); peak: this cycle's top (1 minus
 *             the chaos draw); stage 0 rise, 1 fall. ce[0] is the fast
 *             envelope (the output gain, through the stereo matrix); ce[1]
 *             the slow one (both band corners and F3). Its cycle is a whole
 *             multiple N of the fast one's (kat_ceStart()).
 * Why:        free-running and never reset by a trigger (the brief). S105
 *             P1: chs (depths), cyc (both rates, spread wider when faster),
 *             skw (bipolar, opposite on the two) and imd (the relationship)
 *             replace the seven cy1 sk1 dp1 cy2 sk2 dp2 chs rows. CE2's
 *             level, which no code read (finding F-1), now drives the band.
 */
typedef struct { float level, up, down, peak; uint8_t stage; } KatCe;

/*
 * The voice (S103 P1 §2.1; the slot reserve is 1,264 B,
 * InstrumentManager.c asserts both this size and the plan's 1,200 B gate).
 *
 * Parameter members are written by the descriptor table
 * (KatranParameters.c: TYPE_UINT8 rows store the byte); everything below the
 * row bytes is the engine's own. The "now / step" pairs are the block's
 * start and its per-sample step: the async sets them, the sync loops ramp
 * them, and the sync advances "now" by 32 steps at the end of the block.
 */
typedef struct KatranVoiceStruct
{
	OscInfo  osc;                 /* OSC A pitch anchor; typ / wav / pos (platform rows) */
	Lfo      lfo;                 /* the platform LFO (as every engine) */
	int16_t  right[OUTPUT_DMA_SIZE];          /* core B's block in the render; the R output after kat_outRender() (the mixer reads it) */
	int16_t  blkD[2][OUTPUT_DMA_SIZE];        /* each core's delay output, this block ([0] A, [1] B) */
	int16_t  blkA[OUTPUT_DMA_SIZE];           /* OSC A of the core being rendered */
	int16_t  blkB[OUTPUT_DMA_SIZE];           /* OSC B; LSB = 1 on its wrap sample */
	int16_t *ring[2];             /* the two voice units (NULL: silent) */
	const int16_t *arena;         /* fxbuf_arenaView() base */
	uint32_t arenaN;              /* arena length in samples */
	uint32_t phA[2], incA[2];     /* OSC A: core A's copy, core B's copy */
	uint32_t phB, incB;           /* OSC B */
	const int16_t *rowA[2], *rowANext[2];     /* the row played; the row from the next cycle start */
	const int16_t *rowB, *rowBNext;
	/*
	 * S105 P1 A8: the oscillator types. aBuf: Osc 1 reads the arena (its
	 * osc1_type is buf); osc.oscType keeps Osc 1's table type. bOscType:
	 * Osc 2's table type (OSC_TYPE_WAV / _WTB / _PWM from bType 0..2,
	 * unchanged while bType is buf). bBind*: Osc 2's own wavetable bind
	 * (Osc 1's lives in osc.sampleCache*), the key (tag, table index,
	 * catalogue generation) and the frame count and rows; kat_wtbBindB()
	 * fills it. RAM: 16 B, inside the slot reserve.
	 */
	uint8_t  aBuf, bOscType, bBindTag, bBindIndex;
	uint16_t bBindFrames;
	uint32_t bBindGen;
	const int16_t *bBindData;
	uint16_t pwD[3], pwD0[3];     /* PWM D form: width at block end / start (A core A, A core B, B) */
	uint8_t  pwPos[3], pwPos0[3]; /* PWM width index, slewed (warp form) */
	/* S103 P4: dcY, f2y, f3R1 and f3R2 removed (written at init, read nowhere;
	 * 28 B, which pays for the stereo matrix and rotation state below) */
	float    dcX[3], damp[3], guard[3], dampK;   /* arena conditioning */
	float    tNow[2], tStep[2], drift[2], driftTgt[2];   /* delay times: [0] core A, full-rate samples; [1] core B, half-rate samples (S103 P2) */
	KatBand  band[2];             /* S105 P1 A4: the loop band filters ([0] A, [1] B) */
	KatSvf   f3;                  /* output filter: shared coefficients; ic1 L's state, ic2 R's (S105 P1: F3 after the matrix) */
	float    tGain, tGain2, tTube, tWet;   /* the loop distortion, this block */
	float    tExc, tNse;          /* the kick's effective exciter level / noise mix */
	float    kickSwell;           /* the kick's feedback swell, this block */
	float    gr, grStep;          /* run gain, now / per-sample step */
	/*
	 * The signed ring-write gain (S109, the loop polarity).
	 *
	 * What:       grQ: 32,768 x gr x the previous block's sign (the loops'
	 *             start value); grQStep: its per-sample step to 32,768 x the
	 *             block's end gain x this block's sign; polNow: the sign the
	 *             last block ended on (+1 / -1). Formed once a block by
	 *             Katran_calcVoiceAsync() after kat_runControl(); the core
	 *             loops read these in place of gr / grStep.
	 * Why:        a polarity change ramps through 0 over one block (no click,
	 *             so pol is automatable) at no per-sample cost. gr / grStep keep
	 *             the magnitude, which the run law, the fade and the quiet test
	 *             read. At pol + both are today's values exactly.
	 * RAM:        12 B, inside the slot reserve (the 1,200 B assert).
	 */
	float    grQ, grQStep, polNow;
	float    kE;                  /* kick level */
	float    fb, fbStep, xfb;     /* feedback now / step; cross-feedback */
	/*
	 * S103 P4: the per-core output gains and the stereo matrix, each as now /
	 * per-sample step (the async sets the step to the block's target, the
	 * sync advances now by one block). They replace rk, g1, g2 (the ring
	 * crossfade and the VCA pair), ceg (CE1) and wid, folded with the int16
	 * scales into fewer per-sample multiplies (scale folding, S103 P2 §6 S1):
	 *   core A out = t1 (cA0 + cA1 B)   cA0 = (1 - rk + g2) 32767,
	 *                                   cA1 = rk bLvl 32767 / 32768;
	 *   core B out = t1 (cB0 + cB1 B)   cB0 = (1 - rk)(1 + g1) 32767,
	 *                                   cB1 = rk bLvl (1 + g1) 32767 / 32768;
	 *   L = mx0 a + mx1 b,  R = mx2 a + mx3 b  (a, b: the cores after F3;
	 *   mx[] the rotation, the width, CE1, KAT_OUT_NORM and 32767 / 32768;
	 *   S103 P5: four gains, was the symmetric pair mP / mQ: the no-collapse
	 *   form of the bipolar wid is not symmetric. +16 B.)
	 * rotPh is the rotation's phase in turns (0 = core A left); rotJit the
	 * current turn's chaos jitter in octaves.
	 */
	float    cA0, cA0Step, cA1, cA1Step, cB0, cB0Step, cB1, cB1Step;
	/* S105 P1 A5: the output drive's cubic for this block, y = c (drvA -
	 * drvB c^2) with c the core output clamped to +-1.5 x 32768: drvA = the
	 * make-up, drvB = make-up x (4/27) / 32768^2 (int16 units in and out).
	 * Read by the drive wrappers only (kat_coreRenderAD / BD). */
	float    drvA, drvB;
	float    mx[4], mxStep[4];
	float    rotPh, rotJit;
	KatCe    ce[2];
	float    skPh;                /* S105 P1 A3: the skew pair's rotation, in turns */
	uint32_t rng;                 /* xorshift for CE and drift draws */
	float    lfoPh, cv, ringPrev; /* patch LFO */
	float    plfoJit;             /* the patch LFO's per-cycle chaos jitter */
	uint32_t tickE;               /* S105 P1 A2: the last master tick seen */
	uint16_t tickBlocks;          /* blocks since tickE changed (extrapolation) */
	float    vol;                 /* instrument_vol (the mixer reads it) */
	uint32_t w[2];                /* each ring's write index */
	int32_t  syncPrev[2];         /* each core's last sync-test value */
	/* S105 P1 A6: each core's loop-PM depth in Q8 of the Q16 read position
	 * per B LSB (0 for a ringing core): the read moves by (pmQ x B) >> 8. */
	int32_t  pmQ[2];
	/*
	 * The SRR holds (S109).
	 *
	 * What:       srrQ[c]: core c's held Q16 read position (the timed tap's
	 *             position at Osc 2's last wrap), in the coordinates of
	 *             kat_delayBody()'s posq; srrMask: bit c set while core c is in
	 *             SRR (kat_ringControl()). A core entering SRR starts its hold at
	 *             the block's own read position.
	 * Why:        the hold must survive the block edge: Osc 2 may wrap once in
	 *             many blocks. RAM: 9 B.
	 */
	uint32_t srrQ[2];
	/* S105 P1 A7: Osc 2's self-feedback: the phase offset per output LSB
	 * (0 .. 32768, a quarter turn at full scale) and the last output. */
	int32_t  bFbK, bFbPrev;
	/*
	 * S103 P2: core B's last half-rate output sample, carried across
	 * blocks for the 2x linear interpolation into right[] (S103 P4: in
	 * int16 units, the output scale is folded into cB0 / cB1):
	 * right[2k] = (hPrev + o[k]) / 2,
	 * right[2k + 1] = o[k]. RAM: 4 B inside the slot reserve (the 1,200 B
	 * static assert in InstrumentManager.c still gates the size).
	 */
	float    hPrev;
	/*
	 * The slewed note pitch (S109, kat_slew).
	 *
	 * What:       pitchCur: the pitch both oscillators play, log2 Hz, before
	 *             osc.modNodeValue; it moves toward the note's pitch (base) by
	 *             katSlewStep[slew] octaves a block, or lands at once (slew 0,
	 *             or pitchJump set). RAM: 4 B.
	 */
	float    pitchCur;
	/* --- row bytes (KatranParameters.c binds them; converted in the async).
	 * S105 P1: bType / bWave (Osc 2's type and wave, A8); chaosCycle,
	 * chaosSkew, chaosImod with chaos (A3); ringDepth (was bLevel),
	 * ringMode, ringSideband (A5.2, A6, A7); fltCut, fltWidth, fltOffset
	 * (the band, A4); outDrive (A5.3). --- */
	uint8_t  spreadA, bType, bWave, damp_, run, kick, chaosCycle, chaosSkew,
	         chaosImod, chaos, plfoRate, plfoMod, plfoLevel, vca, bCoarse,
	         bFine, bPos, ringDepth, ringMode, ringSideband, outDrive, levelA,
	         noise, sync, drive, wet, time, feedback, drift_, track, fltCut,
	         fltWidth, fltOffset, outCut, spread, width, pan,
	         rotate,              /* S103 P4: kat_rotate (index 37 since S105 P1) */
	         slew,                /* S109: kat_slew (58), the pitch slew */
	         polarity;            /* S109: kat_polarity (59), KAT_POL_* */
	uint8_t  fxReserved[4];       /* the later insert effect's rows (P§9); not bound */
	/* --- control --- */
	uint8_t  slot, note, wasRunning, armed, fadeReq, stopDecay, rearm, driftTick;
	/* S109: pitchJump (the Colloid's rule: 1 from init until the first trigger,
	 * 2 for that trigger's block: the pitch lands, then it slews); srrMask
	 * (bit c: core c in SRR) */
	uint8_t  pitchJump, srrMask;
	uint16_t silentBlocks;
} KatranVoice;

/*
 * Entry points (S103 P1).
 *
 * Katran_initVoice()         the init.kat values; slot; the two voice units
 *                            (core A's ring, core B's ring; S103 P4 names)
 *                            (either may be NULL: the voice then renders
 *                            silence); clears both rings; reads the arena view.
 * Katran_triggerVoice()      the kick: platform LFO retrigger and velocity
 *                            node, then K1 re-arm, K2 burst, the note.
 * Katran_calcVoiceAsync()    the block's control (render context).
 * Katran_calcVoiceSyncBlock() the block's audio: L into buf, R into right[]
 *                            (core A and core B through the stereo matrix).
 * Katran_isQuiet()           gr has been 0 for KAT_QUIET_BLOCKS blocks.
 * Katran_requestFade()       a deferred Scene/Kit apply is waiting: fade gr
 *                            to 0 over ~20 ms and hold it there while renewed.
 * Katran_setOscType()        the osc1_type writer (wav / wtb / pwm / buf).
 * Katran_setOscBType()       the kat_b_type writer (wav / wtb / pwm / buf).
 * The two render entries are noinline so LTO keeps them out of
 * mixer_calcNextSampleBlock() (S086 F1; S101 P3 §4).
 */
void Katran_initVoice(KatranVoice *voice, uint8_t slot, int16_t *ringA, int16_t *ringB)
	__attribute__((noinline, noclone));
void Katran_triggerVoice(KatranVoice *voice, uint8_t source_slot, uint8_t velocity, uint8_t note);
void Katran_calcVoiceAsync(KatranVoice *voice) __attribute__((noinline));
void Katran_calcVoiceSyncBlock(KatranVoice *voice, int16_t *buf, uint8_t size)
	__attribute__((noinline));
uint8_t Katran_isQuiet(const KatranVoice *voice);
void Katran_requestFade(KatranVoice *voice);
void Katran_setOscType(KatranVoice *voice, uint8_t typ);
void Katran_setOscBType(KatranVoice *voice, uint8_t typ);

#endif /* KATRANVOICE_H_ */
