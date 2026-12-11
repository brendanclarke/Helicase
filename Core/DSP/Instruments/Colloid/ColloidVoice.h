/*
 * ColloidVoice.h - the Colloid voice engine (S095 P2; S095 P3 follow-ups).
 *
 * What:       one Colloid voice: a Basic-class stack of free-running
 *             band-limited oscillators (Saw, Rec, Tri, Sin or wavetable
 *             frames, or the Tri/Saw/Rec/R-S pulse forms under pwm), each at
 *             its own slewed pitch (root or one of three intervals, plus
 *             detune) and its own stereo position (spr, mot), summed into a
 *             mid and a side bus; one smooth TPT state-variable filter
 *             described once (frq res typ) with right-channel offsets (fro
 *             reo eno dro), routed stereo (L and R filters) or mono (two
 *             filters in series); a post-filter overdrive and one-pole tone
 *             (the Alkaline's law); lightweight amp and filter ADSRs with the
 *             sustain switch; a true stereo output.
 *             Entry points follow the other engines (init / trigger / async /
 *             sync block), taking an instance pointer owned by the caller.
 * Why:        S095_P2_DRAFT_COLLOID.md (user briefs 2026-11-10 and
 *             2026-11-12; decisions C-D1..C-D21), as amended by
 *             S095_P3_COLLOID_FOLLOW_UPS.md (F2-F11, Q1-Q12).
 * S096 P3 (S096_P3_COLLOID_TETRAKT_INST_MIDI.md, decisions 2026-11-17):
 *             a real note gate (§2: step length, the length special,
 *             sustain, Scene/track change, mute), a pitch envelope, one
 *             noise source, the wavetable scan type wts, and the hooks the
 *             MIDI note-mode module needs (midiHold).
 * Inputs:     descriptor writes into the parameter members (TYPE_FLT rows
 *             store byte / 127, TYPE_UINT8 rows the byte); triggers with
 *             velocity and note.
 * Outputs:    per block two pre-volume int16 blocks: the left one into the
 *             caller's buffer (the mixer's sampleData), the right one into
 *             voice->right (read by the mixer through
 *             instrumentManager_slotRight()). Colloid_isQuiet() for
 *             instrumentManager_ampEnvelopeQuiet().
 * Accessors:  InstrumentManager dispatchers; tools/dsp_test modules/colloid.c.
 * Affiliates: ColloidOsc.h (the pair loops), ColloidTables.h,
 *             ColloidParameters.h, AlkalineControl.h (alk_log2f/alk_exp2f).
 */
#ifndef COLLOIDVOICE_H_
#define COLLOIDVOICE_H_

#include <stdint.h>
#include "Oscillator.h"       /* OscInfo, OSC_TYPE_*, config.h (OUTPUT_DMA_SIZE) */
#include "lfo.h"
#include "ColloidTables.h"    /* COL_OSC_MAX */

/*
 * The oscillator count (C-D2, set by the device gate).
 *
 * What:       COL_OSC_COUNT oscillators render under typ wav and wtb, and
 *             COL_PWM_COUNT under pwm. Both are even (the loops render pairs)
 *             and at most COL_OSC_MAX (the arrays' size).
 * Why:        S095 P2 draft §6.1: 12 plain / 6 PWM are measured against the
 *             Basic share (19,620 cycles per block, cold, parallel, stereo
 *             send); if 12 does not fit, COL_OSC_COUNT becomes 10 here and
 *             nothing else changes (the arrays keep 12 entries).
 * S095 P5 (user, 2026-11-14): 12 plain / 8 PWM.
 *   What:     COL_PWM_COUNT 6 -> 8: four pairs for the Saw/Rec pair loops,
 *             eight calls of the Sin/Tri warp loops. COL_OSC_COUNT stays 12.
 *   Why:      the six-Colloid device run (tools/dsp_test/baselines/s095p5/
 *             device_probe_colloid6.txt) left pwm mode about 4,000 cycles
 *             under the share (pwm Sin 6: 15,393). Host counts on the S095 P4
 *             image price 8 at pwmw8-par 390.2 / pwm8-par 386.9 instructions
 *             per sample (was 326.1 / 324.1), about 18,300 cycles per block
 *             for pwm Sin at the device's 1.4 cycles per instruction, about
 *             18,900 for a lone voice: inside 19,620. 9 needs a one-
 *             oscillator Saw/Rec loop and cannot balance the stack; 10
 *             (about 21,100) is over the share.
 *   Cost:     pwm Sin 8 becomes the Colloid's dearest mode (wtb 12: 17,433
 *             measured). No RAM: the arrays already hold COL_OSC_MAX (12).
 *   Tables:   the first eight colDetC and colHome entries sum to 0 and give
 *             every pitch group two members, one either side (gen_col_
 *             tables.py asserts both), so the eight balance like the six did.
 *   Level:    COL_NORM_PWM is 1 / sqrt(8) (ColloidVoice.c), so the stack's
 *             power into the drive is unchanged.
 * S095 P5 (user, 2026-11-14, later the same day): the warp forms back to 6.
 *   What:     COL_PWM_COUNT (8) is now the count of the pwm pulse forms, Saw
 *             and Rec (the two-read pair loops), and the most pwm renders.
 *             COL_PWM_WARP_COUNT (6) is the count of the warp forms, Sin and
 *             Tri (col_warpStore/Add, one oscillator per call). The form is
 *             osc.waveform under typ pwm (COL_PWM_TRI..COL_PWM_REC; past Rec
 *             plays Rec), the same rule col_oscControl() and the sync block
 *             use; COL_PWM_IS_WARP() below is that test.
 *   Why:      pwm Sin 8 (host pwmw8-par 389.4, about 18,300 cycles per block)
 *             had become the Colloid's dearest mode and took most of the
 *             Basic margin and the Advanced Colloid's FX room. Sin and Tri
 *             share the warp loops at the same cost, so both drop: pwm Sin 6
 *             is 15,393 measured. The dearest modes are then wtb 12 (17,433
 *             measured) and pwm Saw / Rec 8 (about 17,400): about 1,700 of
 *             Basic margin for a lone voice and about 3,900 in an Advanced
 *             slot.
 *   Sound:    Saw/Rec keep two oscillators per pitch group; Sin/Tri have
 *             2, 2, 1, 1 (in2 and in3 one each), as before S095 P5.
 *   Rule:     the count now follows typ and the pwm form. wav can be moved by
 *             an LFO, Morph or automation, so the count can change from one
 *             block to the next; the wav row already switched between the
 *             warp and the pair loops before this change. The slot is charged
 *             for its dearest form (CPU_USE_DSP_AUDIT.md: headroom is the
 *             worst case), so no form is a saving the budget relies on.
 *   Even:     the warp count stays even: col_oscControl() packs the stereo
 *             positions in pairs (posPair[o / 2]), so an odd last oscillator
 *             would have none.
 *   Rejoin:   an oscillator that starts rendering again lands on its target
 *             pitch and width in its first block (ColloidVoice.oscLive,
 *             col_oscControl()); it does not glide from where it stopped.
 * S096 P2 F5 (user, 2026-11-15): Saw/Rec back to 6, with gliding widths.
 *   What:     COL_PWM_COUNT 8 -> 6 (three pairs), equal to
 *             COL_PWM_WARP_COUNT again. The pulse's second read now has its
 *             own phase, which glides from the block's start width to its
 *             end width (col_pwmPairStore/Add), and the warp forms' W, ra and
 *             rb glide the same way (col_warpStore/Add).
 *   Why:      a moving width (an LFO or a knob on pos) changed the pulse's
 *             second read by whole table points once per block, up to 8
 *             points at the slew limit, so its edge jumped at the block
 *             boundary: a click whenever the edge passed the sample being
 *             read (S096_P2_INSTRUMENT_FIXES.md §5). The gliding read costs
 *             8 instructions per oscillator per sample; at 8 oscillators that
 *             was about 21,500 cycles per block, over the Basic share, and 7
 *             needs an odd-count loop and was still over. At 6 the voice is
 *             cheaper than the clicking 8 was.
 *   Level:    COL_NORM_PWM is 1 / sqrt(6) again (ColloidVoice.c).
 *   Tables:   the first six colDetC / colHome entries balance (as before
 *             S095 P5; gen_col_tables.py asserts it).
 * S096 P3 (user, 2026-11-17): wav and wtb to 10.
 *   What:     COL_OSC_COUNT 12 -> 10: five pairs under typ wav and wtb. pwm
 *             (6) and wts (6) are unchanged (user: not below 6).
 *   Why:      the device run on a mixed Scene (tools/dsp_test/baselines/
 *             s096p3/device_probe_p3_noiseB.txt) measured wav Saw 12 at
 *             21,250 and wtb 12 at 21,902 cycles per block against the Basic
 *             19,620. One pair less saves about 42 instructions per sample
 *             (the pair loop 30 + two control-loop passes), about 2,200
 *             cycles at that Scene's 1.65..1.72 cycles per instruction.
 *   Level:    COL_INV_SQRT_COUNT has the 10 case (1 / sqrt(10),
 *             ColloidVoice.c).
 *   Tables:   the first ten colDetC / colHome entries sum to 0 and keep every
 *             pitch group two-sided (gen_col_tables.py now asserts 10 too),
 *             so the stack stays balanced; groups 2 and 3 have two members,
 *             0 and 1 three.
 * Constant:   the count follows the mode, never a parameter value: every
 *             block of a given typ and form renders exactly this many
 *             oscillators.
 */
#ifndef COL_OSC_COUNT
#define COL_OSC_COUNT         10u   /* S096 P3: was 12 */
#endif
#define COL_PWM_COUNT         6u    /* S096 P2 F5: was 8 (S095 P5) */
#define COL_PWM_WARP_COUNT    6u
/*
 * S096 P3 (plan §3.5, decided): the wts scan renders COL_SCAN_COUNT.
 *
 * What:       8 if col_scanPairAdd costs at most 52 instructions per pair per
 *             sample and the device run is inside the Basic share (est.
 *             18,900-19,600 of 19,620 with the S096 P3 noise and pitch
 *             envelope), else 6 (est. 16,040). 10 does not fit (≈ 21,400).
 * Level:      COL_NORM_SCAN is 1 / sqrt(COL_SCAN_COUNT) (asserted).
 * Rejoin:     the oscillators past the count land on their targets when
 *             they rejoin (oscLive), as for pwm.
 */
#define COL_SCAN_COUNT        6u   /* S096 P3 gate: the pair loop is 67 > 52 */
_Static_assert(COL_SCAN_COUNT >= 2u && COL_SCAN_COUNT <= COL_OSC_COUNT &&
               (COL_SCAN_COUNT % 2u) == 0u,
               "COL_SCAN_COUNT: an even 2..COL_OSC_COUNT");
#define COL_PAIR_MAX          (COL_OSC_MAX / 2u)
_Static_assert(COL_OSC_COUNT >= 2u && COL_OSC_COUNT <= COL_OSC_MAX &&
               (COL_OSC_COUNT % 2u) == 0u, "COL_OSC_COUNT: an even 2..12");
_Static_assert(COL_PWM_COUNT >= 2u && COL_PWM_COUNT <= COL_OSC_COUNT &&
               (COL_PWM_COUNT % 2u) == 0u, "COL_PWM_COUNT: an even 2..COL_OSC_COUNT");
_Static_assert(COL_PWM_WARP_COUNT >= 2u && COL_PWM_WARP_COUNT <= COL_PWM_COUNT &&
               (COL_PWM_WARP_COUNT % 2u) == 0u,
               "COL_PWM_WARP_COUNT: an even 2..COL_PWM_COUNT (positions are packed in pairs)");

/*
 * osc.waveform under typ wav (S095 P2, C-D20).
 *
 * What:       0 Saw, 1 Rec, 2 Tri, 3 Sin: the stock octave-row tables
 *             (sawTable, recTable, triTable) or the 1,024-point sine. A byte
 *             past Sin plays Saw (the stock-table fallback in col_oscControl()).
 * Accessors:  col_oscControl(); MenuText.h colWaveNames; menu.c
 *             menu_formatWaveCell(); InstrumentManager.c waveDomainMax.
 */
#define COL_WAVE_SAW          0u
#define COL_WAVE_REC          1u
#define COL_WAVE_TRI          2u
#define COL_WAVE_SIN          3u
#define COL_WAVE_COUNT        4u

/*
 * osc.waveform under typ pwm (S095 P3 F2, Q10; S099 P1 the chopped waves).
 *
 * What:       the platform's pwm list and order (Oscillator.h OSC_PWM_TRI,
 *             OSC_PWM_SAW, OSC_PWM_REC; OSC_PWM_WAVE_COUNT) and then the
 *             Colloid's chopped wave: 0 Tri is the phase-warp form
 *             (col_warpStore/Add), 1 Saw and 2 Rec the two-read form
 *             (col_pwmPairStore/Add, sign +1 / -1), 3 R-S (the Alpha Juno
 *             chopped saw): the chop form (col_chopBlock(): col_chopDcInit()
 *             and three col_chopPairAdd() calls). A byte past R-S plays Rec
 *             (the unchanged clamp in col_oscControl() and the sync block).
 * Why:        the first four keep the drum engines' names and order, so a
 *             Scene reads alike across engines; the chopped waves are the
 *             Colloid's (S099 P1, D-1; the drum family's chop is deferred,
 *             plan P-F, Q-2), so the Colloid's pwm names are its own list
 *             (MenuText.h colPwmWaveNames).
 *             S099 P1 §15.10 (user, 2026-11-19): pwm Sin (was 0) is dropped
 *             from every engine and the values collapsed down by one (no
 *             migration: a stored byte plays the next wave up).
 *             S099 P2 (user, 2026-11-19): REx (was 4, the same chop on a
 *             rising exponential) is dropped, too close to R-S by ear; a
 *             stored 4 plays Rec through the clamp.
 * Accessors:  col_oscControl(), Colloid_calcVoiceSyncBlock(), col_chopBlock(),
 *             Colloid_setOscType(); InstrumentManager.c waveDomainMax.
 */
#define COL_PWM_TRI           0u
#define COL_PWM_SAW           1u
#define COL_PWM_REC           2u
#define COL_PWM_RS            3u    /* S099 P1: the chopped saw */
#define COL_PWM_WAVE_COUNT    4u

/*
 * The pwm form's oscillator count (S095 P5, user 2026-11-14).
 *
 * What:       COL_PWM_IS_WARP(w) is 1 for the warp form, Tri (0; S099 P1
 *             §15.10 dropped Sin, the other one), given osc.waveform under
 *             typ pwm; a byte past R-S plays Rec, a pulse form, so the test
 *             is w == COL_PWM_TRI.
 *             COL_PWM_FORM_COUNT(w) is that form's oscillator count:
 *             COL_PWM_WARP_COUNT (6) for Tri, COL_PWM_COUNT for Saw/Rec
 *             (8 in S095 P5, 6 again since S096 P2 F5). The chop form (R-S)
 *             is not a warp form: it renders COL_PWM_COUNT (6)
 *             oscillators, as Saw/Rec.
 * Why:        one definition for the async (count, level) and the sync block
 *             (the warp loop's bound), so the two can never render different
 *             counts in the same block.
 * Accessors:  Colloid_calcVoiceAsync(), Colloid_calcVoiceSyncBlock();
 *             tools/dsp_test/modules/colloid.c.
 */
#define COL_PWM_IS_WARP(w)    ((uint32_t)(w) == COL_PWM_TRI)
#define COL_PWM_FORM_COUNT(w) (COL_PWM_IS_WARP(w) ? COL_PWM_WARP_COUNT : COL_PWM_COUNT)
/* S099 P1: 1 for the chop form R-S (S099 P2: REx dropped). osc.waveform
 * under typ pwm; col_oscControl() and the sync block clamp a byte past the
 * list to Rec before testing, so the test is w >= COL_PWM_RS. */
#define COL_PWM_IS_CHOP(w)    ((uint32_t)(w) >= COL_PWM_RS)
_Static_assert(COL_PWM_WAVE_COUNT == OSC_PWM_WAVE_COUNT + 1u,
               "the Colloid's pwm list is the platform's, then R-S "
               "(S099 P1; the drum family's chop is deferred)");

/* typ (C-D20; S096 P3): the descriptor byte 0 wav, 1 wtb, 2 pwm, 3 wts
 * (the Colloid's ONOFF_TAG_COL_TYPE list, colTypeNames);
 * Colloid_setOscType() maps it to OSC_TYPE_* (wts is OSC_TYPE_WTB plus the
 * scan flag). */
#define COL_TYP_WAV           0u
#define COL_TYP_WTB           1u
#define COL_TYP_PWM           2u
#define COL_TYP_WTS           3u    /* S096 P3: the wavetable scan */
#define COL_TYP_COUNT         4u

/* osc.sampleCacheLooped as the wavetable bind tag (the Alkaline's use):
 * COL_BIND_WTB once col_wtbBind() has bound the table; anything else
 * forces a bind. */
#define COL_BIND_NONE         0u
#define COL_BIND_WTB          1u

/* ColEg.stage. */
#define COL_EG_IDLE           0u
#define COL_EG_ATTACK         1u
#define COL_EG_DECAY          2u
#define COL_EG_SUSTAIN        3u
#define COL_EG_RELEASE        4u

/*
 * Colloid_triggerVoice()'s `first` bits (S106 P4; plan §5.3).
 *
 * COL_TRIG_FIRST   the trigger's reset flag (a step's first hit, a live press,
 *                  a MIDI note): the gate is set to stepSamples. A roll
 *                  retrigger 2+ passes 0 and keeps the gate.
 * COL_TRIG_LEGATO  a legato trigger (rlt leg / s-l, or a key hold's
 *                  overlapping note). While the note sounds
 *                  (Colloid_isSounding()) its envelope stages, its per-note
 *                  draws and its oscillator starts are kept; only the note
 *                  (through the slew), the velocity, the LFO retrigger (each
 *                  LFO's own selector) and the gate change. A silent or
 *                  releasing voice triggers normally (S106 P4 SD3).
 * Set by instrumentManager_triggerTrack() from the trigger flags in the ring
 * entry's layers byte (SEQ_TRIG_LEGATO, sequencer.h).
 */
#define COL_TRIG_FIRST   0x01u
#define COL_TRIG_LEGATO  0x02u

/*
 * The filter's type and route (S095 P3 F9).
 *
 * What:       typ (filtType) is the left / first filter's response,
 *             COL_FT_*: LP, BP, HP, notch, peak, UBP (unity-gain band-pass),
 *             off (the input passed). UBP and off are appended (S096 P2 F3),
 *             so the stored values of the first five do not move. rte
 *             (route): COL_RTE_STR 0 is
 *             stereo, the right filter the left's type with the offsets;
 *             1..5 are mono, the second filter in series of type rte - 1
 *             (COL_RTE_TYPE()).
 * Why:        the user's note: one filter shown with offsets, not two; `str`
 *             first and the default, then the types.
 * Accessors:  Colloid_calcVoiceAsync(), Colloid_calcVoiceSyncBlock(),
 *             colloidParameters_cellInactive(); MenuText.h colFiltTypeNames,
 *             colRouteNames.
 */
#define COL_FT_LP             0u
#define COL_FT_BP             1u
#define COL_FT_HP             2u
#define COL_FT_NOTCH          3u
#define COL_FT_PEAK           4u
#define COL_FT_UBP            5u    /* S096 P2 F3 */
#define COL_FT_OFF            6u    /* S096 P2 F3 */
#define COL_FT_COUNT          7u
#define COL_RTE_STR           0u
#define COL_RTE_COUNT         (1u + COL_FT_COUNT)
#define COL_RTE_TYPE(r)       ((uint8_t)((r) - 1u))

/*
 * The pitch groups (S095 P3 F4, Q6).
 *
 * What:       oscillator o plays group o mod 4: 0 the root, 1..3 the intervals
 *             in1..in3 (interval[0..2], PM63 bytes, 63 = 0 semitones). Twelve
 *             oscillators are three per group. Under pwm (S095 P5) the eight
 *             Saw/Rec oscillators are two per group; the six Tri
 *             oscillators are 2, 2, 1, 1 (in2 and in3 one each), as all six
 *             were in S095 P3.
 * Why:        three literal bipolar intervals (the user's note) in place of
 *             P2's sixteen preset sets; o mod 4 spreads every group over the
 *             stereo field and the detune spread (ColloidTables.h colHome,
 *             colDetC are laid out for it).
 */
#define COL_INTERVALS         3u
#define COL_GROUPS            (COL_INTERVALS + 1u)
#define COL_GROUP(o)          ((uint32_t)(o) & 3u)

/* One lightweight ADSR (S095 P2, draft §4.1): the level (0..1) and the
 * stage (COL_EG_*). Stepped once per block by col_egStep(). */
typedef struct {
	float   level;
	uint8_t stage;
} ColEg;

/*
 * One TPT state-variable filter (S095 P2, draft §3, C-D9).
 *
 * What:       ic1, ic2 the integrator states; a1..a3 the coefficients at the
 *             block's start, t1..t3 their targets at its end, da1..da3 the
 *             per-sample step (t - a) / 32; mH, mB, mL the output mix of the
 *             type; cutSt the slewed cutoff in semitones above 20 Hz; k the
 *             slewed damping 2 - 1.95 res.
 * Why:        the per-sample coefficient ramp and the per-block slew make
 *             every move smooth; the type is a mix of the three outputs, so
 *             every type costs the same.
 */
typedef struct {
	float ic1, ic2;
	float a1, a2, a3;
	float t1, t2, t3;
	float da1, da2, da3;
	float mH, mB, mL;
	float cutSt;
	float k;
} ColSvf;

/*
 * The voice (S095 P2; S095 P3).
 *
 * Parameter members are written by the descriptor table
 * (ColloidParameters.c: TYPE_FLT rows store byte / 127, TYPE_UINT8 rows the
 * byte); everything below "state" is the engine's own. 1,264 B is the slot
 * reserve (InstrumentManager.c asserts the size).
 */
typedef struct ColloidVoiceStruct
{
	OscInfo  osc;            /* the pitch anchor and typ/wav/pos (C-D20) */
	Lfo      lfo;            /* platform LFO pair 1 (as every engine) */
	/* --- state: per oscillator --- */
	uint32_t phase[COL_OSC_MAX];      /* free-running phase, 2^32 per cycle */
	uint32_t inc[COL_OSC_MAX];        /* per-sample phase step, this block */
	const int16_t *row[COL_OSC_MAX];  /* the 1,024-point row played, this block */
	float    pitchCur[COL_OSC_MAX];   /* F3: the slewed pitch, log2 Hz (before LFO/velocity) */
	uint32_t posPair[COL_PAIR_MAX];   /* pair j: Q15 position of 2j (low half), 2j+1 (high) */
	uint16_t pwD[COL_OSC_MAX];        /* pwm Saw/Rec: pulse width in row points, this block's end */
	uint16_t pwD0[COL_OSC_MAX];       /* S096 P2 F5: the same at this block's start (the glide) */
	uint32_t motPhase[COL_OSC_MAX];   /* the motion LFO phase, 2^32 per cycle */
	int16_t  rnd[COL_OSC_MAX];        /* the draw of the last trigger, Q15 */
	uint8_t  frame[COL_OSC_MAX];      /* wtb: the frame latched at the trigger */
	uint8_t  pwPos[COL_OSC_MAX];      /* pwm: the slewed width index 0..127 */
	uint8_t  pwPos0[COL_OSC_MAX];     /* S096 P2 F5: the index at this block's start (warp glide) */
	/* --- state: the block --- */
	int32_t  busM[OUTPUT_DMA_SIZE];   /* mid: sum of every oscillator */
	int32_t  busS[OUTPUT_DMA_SIZE];   /* side: sum of s x p / 2 */
	int16_t  right[OUTPUT_DMA_SIZE];  /* the pre-volume right block (the mixer reads it) */
	ColSvf   svfA;                    /* str: on L; mono: first */
	ColSvf   svfB;                    /* str: on R; mono: second */
	ColEg    ampEg;
	ColEg    fltEg;
	ColEg    pitchEg;                 /* S096 P3 C2a: same gate as the filter's */
	/* --- parameters (descriptor-bound) --- */
	float    posSpread;     /* psp: frame (wtb) or width (pwm) spread, F7 curve */
	float    sustainLevel;  /* slv */
	float    fSustain;      /* fsl */
	float    fAmount;       /* fam: 63/127 = none, bipolar */
	float    detune;        /* dtn: up to +-250 cents (F5) */
	float    spread;        /* spr: x5 (F6) */
	float    motion;        /* mot: depth x5 (F6, Q3) */
	float    cut;           /* frq */
	float    res;           /* res */
	float    cutOfs;        /* fro: 63/127 = none (F9) */
	float    resOfs;        /* reo */
	float    envOfs;        /* eno */
	float    driveOfs;      /* dro */
	float    drive;         /* drv (click page): the filter drive x1..x16 */
	float    vol;           /* read by the mixer only */
	uint8_t  attack;        /* atk: colEgK row */
	uint8_t  decay;         /* dec */
	uint8_t  release;       /* rel */
	uint8_t  fAttack;       /* fat */
	uint8_t  fDecay;        /* fde */
	uint8_t  fRelease;      /* fre */
	uint8_t  slew;          /* slw: 0 instant (F3, Q1) */
	uint8_t  pan;           /* the mixer's per-slot pan (C-D11) */
	uint8_t  sustain;       /* sus: on/off (C-D8) */
	uint8_t  interval[COL_INTERVALS];  /* in1..in3: PM63 bytes, 63 = 0 semitones (F4) */
	uint8_t  filtType;      /* typ: COL_FT_* */
	uint8_t  route;         /* rte: COL_RTE_STR or 1 + COL_FT_* */
	uint8_t  vcaDrive;      /* drv (mix page): the post-filter overdrive 0..127 (F10) */
	uint8_t  tone;          /* ton: 0..127, 127 open (F10) */
	/* S096 P3: the pitch envelope (pat pde psl pre) and its amount (pam) */
	float    pSustain;      /* psl (S096 P3) */
	float    pAmount;       /* pam: 63/127 = none, bipolar (S096 P3) */
	uint8_t  pAttack;       /* pat (S096 P3) */
	uint8_t  pDecay;        /* pde */
	uint8_t  pRelease;      /* pre */
	/* S096 P3: the noise (nlv nto nwd npn) */
	uint8_t  nLevel;        /* nlv (S096 P3) */
	uint8_t  nTone;         /* nto: PM63 */
	uint8_t  nWidth;        /* nwd */
	uint8_t  nPan;          /* npn: PM63 */
	/* --- state: control --- */
	uint8_t  note;          /* last trigger note */
	uint8_t  pitchJump;     /* 1 from init until a trigger, 2 for that trigger's block */
	/*
	 * oscLive (S095 P5, user 2026-11-14): how many oscillators the last
	 * block rendered (0 after init).
	 *
	 * What:       col_oscControl() lands every oscillator o >= oscLive on its
	 *             target pitch (and, under pwm, its target width) in the
	 *             block it starts rendering again, then stores this block's
	 *             count.
	 * Why:        an oscillator outside the count keeps the pitch and width
	 *             it had when it stopped. Without this, a typ pwm -> wav
	 *             change (oscillators 6/8..11) or a pwm Sin/Tri -> Saw/Rec
	 *             change (oscillators 6, 7) brought them back gliding from
	 *             there at the slw rate, out of step with the rest.
	 * RAM:        none: it sits in the padding before ampLast, so
	 *             sizeof(ColloidVoice) stays 1,112 B.
	 */
	uint8_t  oscLive;
	/*
	 * The note gate (S096 P3 C1, plan §2).
	 *
	 * What:       gateLeft: samples of gate left, set by a first trigger to
	 *             the triggering track's step length (seq_trackStepSamples()),
	 *             renewed by a roll carry, set to 0 by a release request (the
	 *             length special's window end, a roll window's end, a forced
	 *             release); the async subtracts OUTPUT_DMA_SIZE per block,
	 *             floored at 0.
	 *             susBreak: 1 after a forced release (Scene/track change
	 *             with no sus-on step, mute); it makes the effective sustain
	 *             0 until the next trigger clears it, so a patch whose sus is
	 *             on cannot hold the released note.
	 *             midiHold: 1 while the MIDI note-mode module holds
	 *             paraphonic keys on this slot (MidiNoteModes.c); it lets sus
	 *             hold with the transport stopped.
	 *             changeArm / susSeen: the Scene/track change decision (plan
	 *             §2.2): changeArm is set when the track's played Scene
	 *             changes; susSeen is set when the drain writes sus = on; the
	 *             first step event in the new Scene then releases the note
	 *             unless a trigger fired (which clears changeArm) or susSeen
	 *             is set.
	 * Why:        the brief (2026-11-17): a step plays its length (or the
	 *             length special's), then releases (S099 P1 §15: no
	 *             amp-attack minimum); sustain holds until the track or Scene
	 *             changes.
	 *             Before S096 P3 nothing told the engine that a note ended
	 *             (C-D8/C-D19).
	 * RAM:        4 B in the padding after oscLive, 4 B for gateLeft; the
	 *             slot reserve (1,264 B) is asserted in InstrumentManager.c.
	 * Accessors:  Colloid_triggerVoice(), Colloid_gateRelease(),
	 *             Colloid_gateRenew(), Colloid_setMidiHold(),
	 *             Colloid_changeArm(), Colloid_changeDecide(),
	 *             Colloid_noteSustainWrite(), Colloid_calcVoiceAsync().
	 */
	uint8_t  susBreak;
	uint8_t  midiHold;
	uint8_t  changeArm;
	uint8_t  susSeen;
	uint8_t  scan;                  /* S096 P3: 1 under typ wts (oscType is
	                                 * OSC_TYPE_WTB for both wtb and wts) */
	uint8_t  nPhase;                /* S096 P3: the noise corner updated last
	                                 * (1 HP, 0 LP; col_noiseControl()) */
	int32_t  gateLeft;
	float    ampLast;       /* the amp level at the end of the previous block */
	float    inGain;        /* this block's bus-to-drive gain, left / first filter */
	float    inGainR;       /* this block's bus-to-drive gain, right (str) or
	                         * the inter-stage gain (mono), F9 */
	/*
	 * The mono route's filter mix (S103 P6, S103_P6_COLLOID_TWEAKS.md §1;
	 * RAM approved 2026-11-24: +28 B, inside the 1,264 B slot reserve).
	 *
	 * What:       in a mono route (rte a filter type) spr sets the balance
	 *             between filter A (typ, the primary) and filter B (rte and
	 *             the offsets, the secondary), and mot morphs serial (A then
	 *             B, as before) to parallel (both fed the same input). Per
	 *             sample (col_renderSer()):
	 *               uB = drive((1 - monoCX) yAg + monoCX monoDry px)
	 *               y  = monoOA yAg + monoOB yB
	 *             px the first drive's input (M x inGain + the noise), yAg
	 *             filter A's output with the inter-stage gain g2 folded in,
	 *             yB filter B's output.
	 *             monoCX / monoCXStep  B's dry-feed share now / per sample;
	 *             monoDry              dgR / dgL: px at B's own drive gain
	 *                                  (B's input as its channel under str);
	 *             monoOA / monoOAStep  A's output weight, divided by g2 (it
	 *                                  weighs the g2-folded yAg);
	 *             monoOB / monoOBStep  B's output weight.
	 *             Targets from spr / mot per block (col_monoMixControl()),
	 *             ramped per sample over the block.
	 * Why:        spr and mot placed the stack in stereo only and did nothing
	 *             in a mono route (your request, 2026-11-24). At spr 63,
	 *             mot 0 the values are 0, 0, 1: the S102 serial chain bit for
	 *             bit (law CO-MONO1). Initialised to that.
	 * Accessors:  col_monoMixControl() (async, mono only), col_renderSer().
	 */
	float    monoCX, monoCXStep;
	float    monoDry;
	float    monoOA, monoOAStep;
	float    monoOB, monoOBStep;
	float    postGain;      /* F10: the overdrive's input gain (alkOvdGain) */
	float    postMakeup;    /* F10: its make-up (alkOvdMakeup) */
	float    postWet;       /* F10: 0 at drive 0 (exact bypass) .. 1 from drive 8 */
	float    toneC;         /* F10: the one-pole's c (alkToneC; 0 = open) */
	float    toneZL;        /* F10: the left one-pole's state */
	float    toneZR;        /* F10: the right one-pole's state */
	/*
	 * The noise source (S096 P3 C2b, plan §3.4; decided Q1; form B, user
	 * 2026-11-17).
	 *
	 * What:       per sample n = the hardware RNG (full signed value, ±1)
	 *             -> one-pole TPT high-pass at the corner h (state nHpZ,
	 *             G = nG1) -> one-pole TPT low-pass at the corner l (state
	 *             nLpZ, G = nG2) -> into each channel's drive input with
	 *             nGL / nGR (level x pan x COL_HEADROOM x the drive gain x
	 *             the width make-up). The corners are slewed per block
	 *             (nHSt, nLSt, semitones above 20 Hz) and track the note by
	 *             0.85 x (1 - width) (none at width 127). No per-sample
	 *             coefficient ramp (registers).
	 * Why:        form B (S096 P3 noise decision): the first form (one-pole
	 *             HP + TPT SVF) cost 39 instructions per sample in the filter
	 *             loop, mostly register spills, and the device measured every
	 *             Colloid mode over the Basic share. Two one-poles keep tone,
	 *             width and pan with 8 floats of state instead of 11; the
	 *             narrow band at width 0 becomes a broad peak (6 dB per octave
	 *             each side), its level made up by the width law. The RNG read
	 *             stays in the filter loop (≈ 150 cycles per sample against
	 *             one RNG value per ≈ 180 cycles: a fresh value at nearly
	 *             every sample).
	 * Accessors:  col_noiseControl() (async), col_renderPar() /
	 *             col_renderSer() (sync).
	 */
	float    nHpZ;          /* the high-pass one-pole's state */
	float    nLpZ;          /* the low-pass one-pole's state */
	float    nG1;           /* G = g / (1 + g) at the high-pass corner */
	float    nG2;           /* G = g / (1 + g) at the low-pass corner */
	float    nGL, nGR;      /* the noise's gain into each channel's drive */
	float    nHSt, nLSt;    /* the slewed corners (semitones above 20 Hz) */
	/*
	 * The Advanced Colloid's chorus (S099 P1; DRAFT_ADVANCED_BBD_CHORUS.md
	 * §2, §7).
	 *
	 * What:       choUnit: the slot's FxBuffer voice unit while fx is not
	 *             off (the type's rings and state: the chorus's BbdChorusState,
	 *             BbdChorus.h; S109 P2 the other types', AdvFx.c), else NULL;
	 *             fxType fx (ADV_FX_*; S109 P2: written with choUnit only, by
	 *             instrumentManager_advFxBind(), so fx != off exactly while a
	 *             unit is bound), fxDepth dpt (the chorus's mode and depth,
	 *             BBD_DPT_*; each other type's own meaning), fxRate rte, fxMix
	 *             mix: the clx type's four rows, the descriptor bytes as they
	 *             are (S099 P2: the fx rows, were cho crt cdp cmx; csr
	 *             removed, the source follows the route).
	 * Why:        the clx type runs this engine unchanged, then the effect pass
	 *             (instrumentManager_calcSlotSyncBlock()). A Basic Colloid (col,
	 *             59 rows) never writes these bytes, and choUnit stays NULL
	 *             (the slot reset clears the whole member).
	 * RAM:        12 B in the 1,264 B slot reserve (1,212 -> 1,224 B, measured
	 *             at step 0.5): appended, so no existing member moves and no
	 *             loop's offsets change.
	 * Accessors:  ColloidParameters.c (rows 59..62); InstrumentManager.c
	 *             (IM_SPECIAL_FX_TYPE, the clx async and sync, the quiet
	 *             test); colloidParameters_cellInactive().
	 */
	int16_t *choUnit;
	uint8_t  fxType;
	uint8_t  fxRate;
	uint8_t  fxDepth;
	uint8_t  fxMix;
	/*
	 * S109 P3: a note started since the effect's last block.
	 * What:       set to 1 by Colloid_triggerVoice() (every trigger, a legato
	 *             one included); read and cleared by the clx effect control
	 *             (InstrumentManager.c instrumentManager_advFxControlCol()),
	 *             which passes it as adv_fx_ctl_t.trig.
	 * Why:        the Drum's decaying folds (TrD, SnD) restart their decay on
	 *             each note; pitchJump marks only the first trigger after init.
	 * RAM:        1 B (+ padding) in the slot reserve, appended.
	 */
	uint8_t  fxTrig;
} ColloidVoice;

/*
 * Entry points (S095 P2): as the other engines.
 *
 * Colloid_initVoice()          the init.col values, random start phases
 *                              (main loop or boot); noinline, noclone so LTO
 *                              keeps one copy (S095 P2 measured two).
 * Colloid_triggerVoice()       LFO retrigger, velocity, new note; both
 *                              attacks restart from their levels; new draws
 *                              (main loop, sequencer). S096 P3: stepSamples
 *                              (the triggering track's step,
 *                              seq_trackStepSamples()) and first (the
 *                              trigger's reset flag: 1 for a step's first
 *                              hit, a live press, a MIDI note; 0 for roll
 *                              retriggers 2+). first sets the gate to
 *                              stepSamples; a retrigger keeps it.
 *                              S106 P4: first is a bit set (COL_TRIG_FIRST,
 *                              COL_TRIG_LEGATO); a legato trigger over a
 *                              sounding note keeps the stages, the draws and
 *                              the oscillator starts.
 * Colloid_gateRelease()        S096 P3: closes the gate (gateLeft = 0);
 *                              brk 1 also sets susBreak (forced release).
 *                              Main loop / render context (InstrumentManager
 *                              consumes the per-slot request in the slot
 *                              async; mute and the change decision call it
 *                              from the foreground).
 * Colloid_gateRenew()          S096 P3: a roll carried across a step keeps
 *                              the gate (gateLeft = stepSamples).
 * Colloid_setMidiHold()        S096 P3: the paraphonic hold (MIDI note-mode
 *                              module through InstrumentManager).
 * Colloid_changeArm/Decide()   S096 P3: the Scene/track change rule (plan
 *                              §2.1 rule 6), from voiceControl_processPending().
 * Colloid_noteSustainWrite()   S096 P3: the drain wrote the sus row (value).
 * Colloid_calcVoiceAsync()     the block's control work (render context).
 * Colloid_calcVoiceSyncBlock() the block's audio: left into buf, right into
 *                              voice->right (render context).
 * Colloid_isQuiet()            the amp envelope is idle.
 * Colloid_isSounding()         S106 P4: the amp envelope is in attack, decay
 *                              or sustain (legato, sustain-mode recording).
 * Colloid_setOscType()         the typ writer (IM_SPECIAL_OSC_TYPE).
 */
void Colloid_initVoice(ColloidVoice *voice) __attribute__((noinline, noclone));
void Colloid_triggerVoice(ColloidVoice *voice, uint8_t source_slot,
                          uint8_t velocity, uint8_t note,
                          uint32_t stepSamples, uint8_t first);
void Colloid_gateRelease(ColloidVoice *voice, uint8_t brk);
void Colloid_gateRenew(ColloidVoice *voice, uint32_t stepSamples);
void Colloid_setMidiHold(ColloidVoice *voice, uint8_t on);
void Colloid_changeArm(ColloidVoice *voice);
void Colloid_changeDecide(ColloidVoice *voice);
void Colloid_noteSustainWrite(ColloidVoice *voice, uint8_t value);
void Colloid_calcVoiceAsync(ColloidVoice *voice) __attribute__((noinline));
void Colloid_calcVoiceSyncBlock(ColloidVoice *voice, int16_t *buf, uint8_t size)
	__attribute__((noinline));
uint8_t Colloid_isQuiet(const ColloidVoice *voice);
uint8_t Colloid_isSounding(const ColloidVoice *voice);
void Colloid_setOscType(ColloidVoice *voice, uint8_t typ);

#endif /* COLLOIDVOICE_H_ */
