/*
 * BbdChorus.h - the Advanced types' BBD chorus (S099 P1).
 *
 * What:       a stereo emulation of the Roland Alpha Juno chorus (two
 *             MN3009 lines, one triangle LFO, the right line's sweep
 *             inverted; DRAFT_ADVANCED_BBD_CHORUS.md §1, §2): per side a
 *             pre-BBD pole, an int16 ring in the slot's FxBuffer voice unit,
 *             a linearly interpolated tap at a delay that moves linearly
 *             inside each block, a post-BBD pole whose cutoff follows the
 *             delay, and dry x gd + wet x gw. Hosts:
 *               the Colloid (clx), stereo in: csr L-R (each side its own
 *                 channel, bbd_sideD() twice) or mid (one mid into both
 *                 rings, bbd_midA() then bbd_tapB());
 *               the Alkaline (alx), mono in: bbd_alkA() then bbd_alkB() on
 *                 one ring, with the BBD input drive into a hard clip and a
 *                 12 dB wet (a second post pole).
 *             Every value of the unit (rings, guards and BbdChorusState) is
 *             the chorus's; the host keeps only the unit pointer and its
 *             rows' bytes.
 * Why:        the brief (user, 2026-11-19): one 50 ms voice unit while the
 *             effect type is selected, inside the Advanced share.
 * Unit layout (int16 samples of the 2,208-sample unit):
 *               0 .. 1,023      ring L        1,024  guard L (= ring L [0])
 *               1,032 .. 2,055  ring R        2,056  guard R
 *               2,064 ..        BbdChorusState (<= 288 B, asserted)
 *             The pads keep ring R and the state 4-byte aligned.
 * Accessors:  InstrumentManager.c (the fx writer, the clx / alx async and
 *             sync cases, the quiet test).
 * Affiliates: BbdChorusTables.h; FxBuffer.h; tools/dsp_test modules/chorus.c.
 */
#ifndef BBD_CHORUS_H_
#define BBD_CHORUS_H_

#include <stdint.h>
#include "config.h"      /* OUTPUT_DMA_SIZE, REAL_FS */
#include "FxBuffer.h"    /* FXBUF_VOICE_UNIT_SAMPLES, FXBUF_VOICE_UNIT_BYTES */

/*
 * dpt, the Effect Depth row, under fx chr (S099 P2, user 2026-11-19; it
 * replaces S099 P1's cho mode list and its cdp depth row).
 *
 * What:       0 I, 1 II, 2 1+2: the Juno-60's three modes, each with its own
 *             fixed rate, centre and depth (rte is ignored);
 *             3 .. 127: one continuous path through var and dbl, at rte's
 *             rate (bbdRateHz[]):
 *               3 .. BBD_DPT_VAR_FULL (65): var (the Alpha Juno's variable
 *                 chorus), the centre 154.6 samples, the sweep depth rising
 *                 linearly from 0 to var's full 81.4;
 *               65 .. 127: the centre rising linearly to the doubler's 662
 *                 samples and the depth to its 110, so 127 is dbl at full
 *                 depth.
 *             Off is the fx row's (Effect Type: off chr phs cmb oct and the
 *             folds, S109 P2 / P3), not this row's.
 * Why:        the user's layout: one depth control that covers the Juno
 *             modes and the variable chorus-to-doubler range; the centre's
 *             step-limited slew (BBD_CENTRE_STEP) and the depth's slew keep
 *             every move of dpt, automated or not, a glide.
 * Accessors:  bbdChorus_init(), bbdChorus_control() (bbd_target());
 *             menu.c (the names of 0 .. 2, menu_formatDtype3()).
 */
#define BBD_DPT_I         0u
#define BBD_DPT_II        1u
#define BBD_DPT_I_II      2u
#define BBD_DPT_VAR       3u     /* the first value of the continuous path */
#define BBD_DPT_VAR_FULL  65u    /* var at full depth: the path's knee */

/*
 * The Advanced Alkaline's fixed chorus settings (S099 P2, user 2026-11-19:
 * the cbw, cdv and cwd rows are gone).
 *
 * What:       BBD_ALK_TONE: the wet's cutoff byte, bbdKcTone[73] = 9 kHz
 *             (the removed cbw row's init value; the post pole still tracks
 *             the delay); the BBD drive is the Alkaline's post-filter drive
 *             byte (vcaDrive: x1 .. x4 into the clip across the same knob as
 *             the overdrive); BBD_ALK_WIDTH(dpt) is the width byte from dpt:
 *             127 (the Juno's opposed sweeps) for the Juno modes, dpt itself
 *             for 3 .. 127, so the stereo spread grows with the depth (64 an
 *             unswept right tap, 127 the opposed sweeps).
 * Why:        "tone doesn't really do much"; drive and width follow the two
 *             controls they belong with (the user).
 * Accessors:  InstrumentManager.c (the alx async case).
 */
#define BBD_ALK_TONE        73u
/* S109 P2: no upper clamp: every writer bounds the fx_depth byte to 127 (the
 * descriptor's max, the modulation domain's), and bbdChorus_control() masks
 * the width with 127; 3 instructions a block off the alx async. */
#define BBD_ALK_WIDTH(dpt)  ((uint8_t)(((dpt) < BBD_DPT_VAR) ? 127u : (dpt)))
/* csr (the Colloid's source switch, draft §2.5) */
#define BBD_SRC_LR        0u
#define BBD_SRC_MID       1u
#define BBD_SRC_COUNT     2u

#define BBD_RING          1024u   /* a power of two: the wrap is one AND (D-3) */
#define BBD_RMASK         (BBD_RING - 1u)
#define BBD_RING_R_OFS    1032u
#define BBD_STATE_OFS     2064u
/* the delay's range in output samples: >= 65 keeps the guard rule (the tap
 * reaches index 1,023 at least two blocks after ring[0] was written); <= 990
 * keeps the mid form's pass B behind the 32 samples pass A wrote (S099 P1
 * deviation §0.3 item 8). At half rate (BBD_COL_HALF_RATE, and since S101
 * BBD_ALK_HALF_RATE) the delay in ring samples is half: 32.5 .. 495, against
 * 16 ring samples a block, so both rules still hold by the same margins in
 * blocks (the Alkaline's pass B on its one ring is the mid form's pass B). */
#define BBD_D_MIN         65.0f
#define BBD_D_MAX         990.0f
/* the quiet test: 32 blocks (23 ms) after the host went quiet, every ring
 * sample written while it sounded has passed every tap */
#define BBD_TAIL_BLOCKS   32u
/* the Colloid's fixed wet cutoff (no cbw row on the clx, draft §7.2):
 * bbdKcTone[73] = 9.0 kHz (Q-10, by ear) */
#define BBD_COL_TONE      73u
/*
 * The Colloid's half-rate wet (S099 P1 review, F1: the chorus draft's C3).
 *
 * What:       1: the Colloid's chorus writes and reads its rings at half the
 *             sample rate (22,054 Hz: one ring sample per two output
 *             samples). Per output pair: the pre pole runs at the full rate on
 *             both inputs, the ring takes their mean (a zero at 22 kHz: with
 *             the pole, about -12 dB at 15 kHz and -22 dB at 20 kHz before the
 *             fold), one interpolated tap feeds both outputs, the first through
 *             the mean of this and the previous tap (a linear interpolation
 *             between ring samples, so the half-rate images near 22 kHz - f
 *             are sin^2-shaped, not sin), and the post pole and the dry + wet
 *             run at the full rate. 0: the full-rate loops.
 *             The Alkaline has its own switch, BBD_ALK_HALF_RATE (below; S101:
 *             half rate too; it ran full rate from S099 P1 review F2).
 * Why:        F1: the full-rate L-R form is 51.8 instructions a sample after
 *             the behaviour-neutral trims; the p95 target at 1.4 cycles an
 *             instruction is 50. The half-rate form measured 47.0 (40.5 in
 *             the loops, 6.5 the control and render paths; S099 P1 §15).
 *             The wet is band-limited anyway (the post pole at 5-9 kHz, the
 *             BBD's own clock): a 11 kHz wet band is BBD-like at the long end
 *             of the sweep (draft §6 C3).
 * Sound:      the wet's highs above about 11 kHz fold and image; law CH-HALF
 *             measures both against the full-rate form and bounds them. The
 *             dry path is exact either way (law CH-MIX0).
 * Inputs:     -DBBD_COL_HALF_RATE (bench builds compare both).
 * Accessors:  bbdChorus_renderColloid(), bbd_sidePlan(), bbdChorus_init().
 */
#ifndef BBD_COL_HALF_RATE
#define BBD_COL_HALF_RATE 1
#endif
/*
 * The Advanced Alkaline's half-rate wet (S101, user 2026-11-21).
 *
 * What:       1: the Alkaline's chorus runs its one ring at half the sample
 *             rate, in the Colloid's form (above): the pre pole at the full
 *             rate, the mean of each output pair through the BBD drive and
 *             clip into the ring, one interpolated tap per pair, both post
 *             poles (the 12 dB wet) and the dry + wet at the full rate
 *             (bbd_alkAH(), bbd_alkBH()). 0: the full-rate loops (bbd_alkA(),
 *             bbd_alkB()), kept so the bench proves both forms.
 * Why:        the S101 device probe (S101_P1_CPU_INVESTIGATION.md §2.1): the
 *             Advanced Alkaline's chorus, the one left at full rate, cost
 *             +2.3-2.7k cycles a block over the Basic Alkaline in the
 *             two-Advanced Scene that runs at 99 %. "If that's the worst case
 *             instrument put in the half-rate chorus" (user).
 * Sound:      the Colloid's C3 trade: the wet's highs above about 11 kHz
 *             fold and image, and the BBD clip's harmonics are made at the
 *             ring's 22 kHz rate. The dry is exact. Laws CH-AHALF.
 * Inputs:     -DBBD_ALK_HALF_RATE (the bench builds both).
 * Accessors:  bbdChorus_renderAlkaline(), bbdChorus_init().
 */
#ifndef BBD_ALK_HALF_RATE
#define BBD_ALK_HALF_RATE 1
#endif
/* the ring samples one half-rate block writes */
#define BBD_HALF_BLOCK    (OUTPUT_DMA_SIZE / 2u)

/*
 * One side of the chorus (S099 P1).
 *
 * What:       ring (this side's ring: ring L, ring R, or ring L again for the
 *             Alkaline's mono form), rp (the Q16 read position at the block's
 *             start, in ring samples: index << 16 | fraction), inc (the Q16
 *             read step per ring sample), p (the pre pole's state, at the
 *             sample's own scale), o / o2 (the post poles' states, x 2; o2 the
 *             Alkaline's second pole), kk (packed 1 - k, Q16: the pre pole in
 *             the low half, the post pole in the high half), dEnd (the Q16
 *             delay at the block's end, in output samples: the next block's
 *             start), tq (the half-rate form's previous tap, x 2).
 */
typedef struct {
	int16_t *ring;
	uint32_t rp;
	uint32_t inc;
	int32_t  p, o, o2;
	uint32_t kk;
	int32_t  dEnd;
	int32_t  tq;
} BbdSide;

/*
 * The chorus state, kept in the unit's tail (S099 P1).
 *
 * What:       the two sides; w (the ring write count, free-running: the
 *             index is w & 1,023); gk (packed gains: gn = gd - 32768 in the
 *             low half, gw in the high half, Q15); gDrv (the Alkaline's BBD
 *             input gain, Q13, x1 .. x4); lfoPh (the triangle's phase, 2^32 a
 *             cycle); depthNow / cNow (the slewed sweep depth and centre, in
 *             samples); idleBlocks (blocks since the host went quiet, held at
 *             BBD_TAIL_BLOCKS: S109 P2, was 0xFFFF; only bbdChorus_tailDone()
 *             reads it, against that bound); mono (1 for the Alkaline's
 *             one-ring form); half (1
 *             when the rings run at half rate: the Colloid with
 *             BBD_COL_HALF_RATE, the Alkaline with BBD_ALK_HALF_RATE (S101);
 *             w then counts ring samples, 16 a block).
 * Why:        the voice structs keep only 12 B (Colloid) / 76 B (Alkaline);
 *             the unit has 288 B after its rings (draft §3.1).
 */
typedef struct {
	BbdSide  side[2];
	uint32_t w;
	uint32_t gk;
	uint32_t gDrv;
	uint32_t lfoPh;
	float    depthNow;
	float    cNow;
	uint16_t idleBlocks;
	uint8_t  mono;
	uint8_t  half;
} BbdChorusState;

_Static_assert(sizeof(BbdChorusState) <= (FXBUF_VOICE_UNIT_SAMPLES - BBD_STATE_OFS) * 2u,
               "BbdChorusState must fit the unit's tail (288 B)");
_Static_assert(BBD_RING_R_OFS >= BBD_RING + 1u && BBD_STATE_OFS >= BBD_RING_R_OFS + BBD_RING + 1u,
               "ring R and the state must follow ring L and its guard");
_Static_assert((BBD_RING_R_OFS % 2u) == 0u && (BBD_STATE_OFS % 2u) == 0u,
               "ring R and the state must be 4-byte aligned");

/*
 * Entry points (S099 P1).
 *
 * bbdChorus_init(unit, mono, dpt)
 *   What:     clears the whole unit (the FxBuffer contract: owners clear
 *             what they claim) and seeds the state: both sides on their
 *             rings (mono: both on ring L), the centre at dpt's, the
 *             depth 0 (it slews in), the delay ends at the centre, the gains
 *             dry only (until the first control block).
 *   Context:  foreground (the fx writer, a first bind after a slot reset).
 * bbdChorus_control(unit, dpt, rate, mix, drive, width, quiet)
 *   (S109 P2: no tone argument; both engines' wet tone is the fixed
 *   BBD_COL_TONE = BBD_ALK_TONE)
 *   What:     the block's control: dpt's target (BBD_DPT_*: rate, centre,
 *             depth), the LFO step, the depth and centre slew,
 *             each side's delay at the block's end and its read plan
 *             (bbd_sidePlan()), the pole coefficients (tone, and the post
 *             pole's tracking), the gains (mix, drive), the quiet count.
 *   Context:  render (the slot async), every block while the unit is bound.
 * bbdChorus_renderColloid(unit, left, right, src)
 * bbdChorus_renderAlkaline(unit, left, right)
 *   What:     the block's audio, in place on the host's two int16 blocks
 *             (the Alkaline's right block is written from the left first).
 *   Context:  render (the slot sync), after the host's own render.
 * bbdChorus_tailDone(unit)
 *   What:     1 once the host has been quiet for BBD_TAIL_BLOCKS blocks.
 */
void bbdChorus_init(int16_t *unit, uint8_t mono, uint8_t dpt);
void bbdChorus_control(int16_t *unit, uint8_t dpt, uint8_t rate,
                       uint8_t mix, uint8_t drive, uint8_t width,
                       uint8_t quiet) __attribute__((noinline));
void bbdChorus_renderColloid(int16_t *unit, int16_t *left, int16_t *right,
                             uint8_t src) __attribute__((noinline));
void bbdChorus_renderAlkaline(int16_t *unit, int16_t *left, int16_t *right)
	__attribute__((noinline));
uint8_t bbdChorus_tailDone(const int16_t *unit);

#endif /* BBD_CHORUS_H_ */
