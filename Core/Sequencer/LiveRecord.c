/*
 * LiveRecord.c
 *
 * S081 P1 live-record and live-erase engine (plan §4, §19.2).
 *
 * What: captures overlay triggers, MIDI notes and knob automation into Pattern
 * steps on the recording track (rtk). Manages mode (OFF/LATCH/OVERDUB/ERASE),
 * target-Scene negotiation, latch/dirty/erase bitmaps, placement and
 * quantisation, flam pairing, roll span tracking, and FX-sequence erase
 * fan-out. Why: the old recording path (seq_recordTrigger, seq_quantize) was a
 * trigger-bit-only bridge from the fixed-grid era with no note, velocity,
 * timing, roll or automation recording.
 *
 * Inputs: liveRec_triggerIn (triggers), liveRec_paramIn (automation gestures),
 * liveRec_erase* (erase gestures), mode setters (from buttonHandler). Outputs:
 * patSvc_recordStep, patSvc_writeStepAutomation, patSvc_removeStepAutomation,
 * seq_suppressStepOnce, seq_setRecordTarget, seq_setAutomationFilter,
 * effects_clearSeqLanes. Does not call: Menu, buttonHandler, MidiParser. The
 * Sequencer does not call LiveRecord.
 *
 * Created on: 13.10.2026
 * Modifications Copyright 2026 Brendan Clarke
 * Part of the LXR02 open-source software under the same license as the LXR
 * firmware.
 */

#include "LiveRecord.h"
#include "sequencer.h"
#include "SceneData.h"
#include "PatternData.h"
#include "PatternStackService.h"
#include "EffectsManager.h"
#include "timebase.h"
#include "InstrumentManager.h"
#include "TetraktParameters.h"   /* S096 P3: the lon row's index */
#include "SceneModTargets.h"
#include "EffectTypes.h"
#include "PatternTrace.h"
#include "GeneratorEngine.h"   /* S106 P7: V6 and V8 */
#include "menu.h"
#include "config.h"
#include <string.h>

/* S081 P2 follow-up: the step-value rule must be chosen explicitly; an
 * undefined switch would silently read as 0 in the #if tests below. */
#ifndef LIVEREC_AUTOMATION_FIRST_CHANGE
#error "config.h must define LIVEREC_AUTOMATION_FIRST_CHANGE (0 or 1)"
#endif

/* 9-bit target ID space for the latch/dirty/erase bitmaps (S081 §9.2). */
#define LIVEREC_TARGET_BITS   512u
#define LIVEREC_TARGET_BYTES  (LIVEREC_TARGET_BITS / 8u)

/*
 * LiveRecord runtime state (S081 §19.2, revision 6).
 *
 * modeState  LIVEREC_MODE_*. rtk  the recording track. target  T = P(rtk).
 * origin  the take's origin Scene A (the active Scene at the take start).
 * priorMode  the LATCH/OFF state to restore after OVERDUB or ERASE ends.
 * lastEpoch/epochValid  playback-epoch poll state for take boundaries.
 * latch/dirty/erase  the three 512-bit target bitmaps (64 B each).
 *   dirty with LIVEREC_AUTOMATION_FIRST_CHANGE 0: adjusted since its last
 *   write (written at the step end). With 1: the current step of rtk already
 *   has this target's value (its first change), or, while no step is known,
 *   a change waiting for the next step start (S081 P2 follow-up).
 * RAM: about 220 B SRAM1 in every build.
 */
static uint8_t liveRec_modeState = LIVEREC_MODE_OFF;
static uint8_t liveRec_rtk = 0u;
static uint8_t liveRec_target = 0u;
static uint8_t liveRec_origin = 0u;
static uint8_t liveRec_priorMode = LIVEREC_MODE_OFF;
static uint8_t liveRec_lastEpoch = 0u;
static uint8_t liveRec_epochValid = 0u;
static uint8_t liveRec_latch[LIVEREC_TARGET_BYTES];
static uint8_t liveRec_dirty[LIVEREC_TARGET_BYTES];
static uint8_t liveRec_erase[LIVEREC_TARGET_BYTES];

/*
 * The last MIDI layer write per track (S096 P3 T1, plan §6.3; finding D4).
 *
 * What: the step and the low 16 bits of the master tick at which a hit's
 * lon was last written on track t. A later layer hit placed on the same
 * step less than one step interval later ORs into that step's lon; any other
 * hit replaces the step's lon (an existing lock from an earlier take).
 * RAM: 21 B SRAM1. Cleared at every take boundary (liveRec_newTake()).
 */
static uint8_t  liveRec_layerStep[NUM_TRACKS];   /* 0xFF none */
static uint16_t liveRec_layerTick[NUM_TRACKS];

/*
 * Individual Morph values captured at the edit (S081 P3 global Morph fix,
 * G-1; user rule: the global Morph is never recorded).
 *
 * What: index 0..5 = voice Morph of slot 1..6 (Nvm target), 6 = FX Morph
 * (fxm target). Each holds the 7-bit value the user set by the last
 * INDIVIDUAL edit of that Morph (PERF 1VM..6VM/fxm, VOICE mix Nvm, Effect
 * page Morph cell). Why: live record reads a target's stored value when it
 * writes, but a global Morph change (preset_morphScene()) overwrites all six
 * voice Morph amounts and the FX Morph amount. A pending individual change
 * (step-end rule, or the first-change rule with no step known) would
 * otherwise be written with the global Morph's value. Writing the captured
 * value means a recorded Morph is always an individual edit. Writer:
 * liveRec_paramIn() (every individual Morph edit). Reader:
 * liveRec_recordValue7(), only while the target is dirty, and dirty is only
 * set by an individual edit, so a stale value is never written. Lifetime:
 * static, runtime-only. RAM: 7 B SRAM1 (approved 2026-10-16). Affiliates:
 * liveRec_morphIndex(), liveRec_stepEnd(), liveRec_writeCurrentValue().
 */
#define LIVEREC_MORPH_TARGETS 7u
static uint8_t liveRec_morphValue[LIVEREC_MORPH_TARGETS];

/*
 * Open roll capture, one per track (S081 §8.8 E-4, P1C items 4/15; S084 P4
 * per track, every held roll).
 *
 * What: while a track's roll gesture is recorded, its entry has
 * LIVEREC_ROLL_HELD and:
 *  - step/startDelay: the start step and its micro-timing as written;
 *  - index/rhythm: the current step-roll rate and velocity rhythm (the
 *    overlay's `pv`, Q8), written into every span and the end step;
 *  - note/vel and LIVEREC_ROLL_NOTE_DEF: the payload (a `def` note records
 *    no note special, S081 Q12);
 *  - hits: roll hits reported since the start (the "released before the
 *    second hit" test);
 *  - LIVEREC_ROLL_SPAN: the playhead has reached the start step (at once
 *    when the start is the current step or behind it; at the start step's
 *    ring entry when quantised forward, LC-8).
 * The span writer writes only steps after the start, and only with SPAN
 * set; the start and the end drain the ring first (liveRec_syncRing()).
 * Why: S081 kept one slot for all tracks, but S083 Q5 lets overlay rolls
 * run on several tracks at once: another track's hits were counted against
 * the open roll, a release on any track ended it, and a second start
 * overwrote it and left the first track's live hold stuck (S084 P0 F5).
 * Every held roll is now a span at any rate (user Q7, 2026-10-24), so there
 * is no slow/fast state. Inputs: liveRec_triggerIn() (start, hits),
 * liveRec_rollRateChange(). Outputs: span, start and end step writes;
 * seq_setLiveHold(). RAM: 7 x 8 B = 56 B SRAM1 static (replaces 11 B of
 * scalars). Affiliates: liveRec_drainRing(), liveRec_endRoll(),
 * liveRec_endAllRolls().
 */
#define LIVEREC_ROLL_HELD      0x01u
#define LIVEREC_ROLL_SPAN      0x02u
#define LIVEREC_ROLL_NOTE_DEF  0x04u
/*
 * The sustain-mode hold view of the same slot (S106 P4; plan §4.7, §5.7;
 * Q22: row L 0 B).
 *
 * What: a track's slot holds either a held roll (LIVEREC_ROLL_HELD) or a hold
 * (LIVEREC_HOLD), never both: an overlay gesture that starts on a track with an
 * open hold ends the hold first (R5), and a hold opens only from a hit that is
 * not a roll on a slot with no roll. For a hold the eight bytes are:
 *   flags       LIVEREC_HOLD, plus LIVEREC_HOLD_OVERLAY (opened by an overlay
 *               single or flam main; else by a note-mode key),
 *               LIVEREC_HOLD_SUS (the first note's step has been written sus,
 *               R1), LIVEREC_HOLD_SL (the latest note was written s-l, else
 *               sus), LIVEREC_HOLD_MULTI (more than one note);
 *   step        the first note's placed step;
 *   startDelay  its placed micro-timing (0..99);
 *   index       the latest note's placed step (the first note's while there is
 *               one note);
 *   rhythm      the latest note's placed micro-timing;
 *   vel, hits   the first note's placed master tick, low and high byte
 *               (liveRec_holdTick()): R1's time test and the release's Q7
 *               duration are 16-bit tick differences, as liveRec_layerTick[]
 *               (SD6);
 *   note        unused (0).
 * Every roll reader tests LIVEREC_ROLL_HELD first (the span writer, the end
 * write, the rate change, the ROLL_HIT count), so none reads a hold's bytes.
 * Why: a held gesture of either kind is the track's one key; one slot keeps the
 * RAM at the approved +25 B. Lifetime: opened by liveRec_holdStart(), ended by
 * liveRec_gestureRelease() (with R1/R3 writes), by R5, and by every take
 * boundary or playhead break (liveRec_endAllRolls(): R4, no write).
 */
#define LIVEREC_HOLD          0x08u
#define LIVEREC_HOLD_OVERLAY  0x10u
#define LIVEREC_HOLD_SUS      0x20u
#define LIVEREC_HOLD_SL       0x40u
#define LIVEREC_HOLD_MULTI    0x80u
typedef struct {
    uint8_t flags;
    uint8_t step;
    uint8_t index;
    uint8_t startDelay;
    uint8_t note;
    uint8_t vel;
    uint8_t hits;
    uint8_t rhythm;
} liveRec_roll_t;
static liveRec_roll_t liveRec_roll[NUM_TRACKS];

/* S106 P4: a hold's first-note master tick, 16 bits (the slot's vel/hits). */
static uint16_t liveRec_holdTick(const liveRec_roll_t *r)
{
    return (uint16_t)((uint16_t)r->vel | (uint16_t)((uint16_t)r->hits << 8));
}

/*
 * Pending flam grace (S081 §8.7; P1B item 5, P1C items 8/9).
 *
 * What: the grace hit's capture, as the master tick and the Q8 delta from
 * it (quantised or sub-tick), plus its velocity. The main hit re-places it
 * from its own capture (liveRec_placeFlam()). Cleared at every position
 * break and after each main. Why: a placement stored at grace time had a
 * stale rel/ahead by the time it was committed. RAM: 10 B
 * (the 6 B stored placement is removed).
 */
static int32_t liveRec_graceDeltaQ8;
static uint32_t liveRec_graceTick;
static uint8_t liveRec_graceVel = 0u;
static uint8_t liveRec_graceValid = 0u;

/*
 * Last boundary-ring entry per track (S081 C-9a; S081 P3 FQ3/FQ4).
 *
 * What: liveRec_prevStep[t] is the step that began with track t's last ring
 * entry; liveRec_prevFlags[t] holds that entry's flags:
 *  - LIVEREC_PREV_VALID: an entry has been seen since the last playhead
 *    break (the step is known);
 *  - LIVEREC_PREV_FIRED: that step's trigger fired at its start;
 *  - LIVEREC_PREV_JUMP: that step began with a looper jump (partial
 *    replay, plan §3.9).
 * The track's next entry ends this step, and the step-end table runs with
 * THESE flags. Why: P1 M-9 says the ended step uses its own entry's fired
 * bit; the drain passed the next entry's bit (plan §7). Storing the flags
 * per track fixes that and carries the jump flag with no new RAM (the
 * former 0/1 valid byte). Writers: liveRec_drainRing(); cleared at every
 * playhead break (liveRec_syncPosition()). Readers: liveRec_drainRing(),
 * liveRec_paramIn(). RAM: unchanged (7 + 7 B).
 */
#define LIVEREC_PREV_VALID  0x01u
#define LIVEREC_PREV_FIRED  0x02u
#define LIVEREC_PREV_JUMP   0x04u
static uint8_t liveRec_prevStep[NUM_TRACKS];
static uint8_t liveRec_prevFlags[NUM_TRACKS];

/*
 * S081 P1B/P1C added state (items 3/9/10/16/26; P1C 2/4/10/15). RAM about 11 B
 * (14 B before S084 P4 moved 3 B of roll state), plus DEV-only counters.
 *  lastSceneEpoch/sceneEpochValid  last seen seq_getSceneEpoch() (LR-9);
 *  eraseSeqCount/eraseSeqTrack  held SEQ erase buttons and the captured
 *  active track (LR-8); eraseFxSeqCount  held FX-mode SEQ buttons (LC-2).
 * (S084 P4: the roll fields moved into the per-track liveRec_roll[].)
 */
static uint8_t liveRec_lastSceneEpoch;
static uint8_t liveRec_sceneEpochValid;
static uint8_t liveRec_eraseSeqCount;
static uint8_t liveRec_eraseSeqTrack;
#if DEV_MODE_LOGGING
static uint16_t liveRec_drops[7];
#endif

/* Step-end table (F-5) and knob-erase removals (G-6); defined below. */
static void liveRec_stepEnd(uint8_t track, uint8_t step, uint8_t fired,
                            uint8_t jump);
#if LIVEREC_AUTOMATION_FIRST_CHANGE
/* First-change writes (S081 P2 follow-up); defined beside the step-end table. */
static void liveRec_writeCurrentValue(uint8_t step, uint16_t target);
static void liveRec_writePendingFirst(uint8_t step);
#endif
/* End one track's open roll, or every track's (S081 LR-13; S084 per
 * track); defined below with the roll helpers. */
static void liveRec_endRoll(uint8_t track, uint8_t writeEnd);
static void liveRec_endAllRolls(uint8_t writeEnd);

/* Live-erase masks owned by LiveRecord, pushed to the Sequencer/Effects (G). */
static uint8_t  liveRec_eraseSpecials;
static uint8_t  liveRec_eraseFull;
/*
 * FX-sequence erase sources (S081 §10.2, P1C item 2).
 *
 * What: liveRec_eraseKnobFxLanes holds the lanes chosen by knob erase; they
 * stay until erase ends. liveRec_eraseFxSeqCount counts the SEQ buttons held
 * in FX mode; while nonzero every lane is erased. liveRec_pushEraseMasks()
 * combines the two. Why: P1B kept both in one mask, so releasing an FX SEQ
 * hold, or any MODE press, also dropped the knob-erase lanes, which §10.2
 * keeps "until erase ends". A count (not a flag) keeps the hold on until the
 * last of several held SEQ buttons is released (item 10). RAM: +1 B.
 * Affiliates: liveRec_eraseParam(), liveRec_eraseFxSeqHeld(),
 * liveRec_eraseReleaseHeld(), liveRec_pushEraseMasks().
 */
static uint16_t liveRec_eraseKnobFxLanes;
static uint8_t  liveRec_eraseFxSeqCount;
/*
 * Count a dropped live-record action (S081 H-3, P1B item 26).
 *
 * What: in DEV builds, increments liveRec_drops[cause] and records one
 * PatternTrace 'W' event (cause in flags, track/step in value). Compiles to
 * nothing when DEV_MODE_LOGGING is 0. Why: best-effort recording drops by
 * design (handover, ownership, full queues); without a witness, a missing
 * recorded step cannot be told apart from a placement defect.
 * RAM: 14 B DEV-only (logging-allocation policy). Affiliates:
 * patternTrace_record(), decode_devlogs.py.
 */
#if DEV_MODE_LOGGING
static void liveRec_drop(uint8_t cause, uint8_t track, uint8_t step)
{
    if (cause < 7u)
        liveRec_drops[cause]++;
    patternTrace_record(PAT_TRACE_STAGE_LIVEREC_DROP, cause,
                        (uint32_t)(((uint32_t)track << 8u) | step));
}
#else
static void liveRec_drop(uint8_t cause, uint8_t track, uint8_t step)
{
    (void)cause;
    (void)track;
    (void)step;
}
#endif


/* Push the current erase masks to the Sequencer and EffectsManager. */
static void liveRec_pushEraseMasks(void)
{
    /*
     * Push the live-erase masks through the ownership gate (S081 §7, §10.2,
     * P1B item 21).
     *
     * What: only tracks that play the target Scene T receive their
     * specials/full erase bits; the FX-sequence erase lanes apply only when
     * T == A. The FX lane mask is 16 bits (lane 0 = Morph, 1..15 = parameter
     * lanes): the knob-erase lanes OR all lanes while an FX-mode SEQ hold is
     * down (P1C items 1/2). P1B cast it to 8 bits, dropping lanes 8..15.
     * Called on every gesture change and on every service pass, so a Scene
     * change re-gates held erases at once. Why: TIM3 clears bit 15 in the
     * track's played Scene directly. Ungated, a held TRACK erase on a track
     * playing another Scene wrote into a non-target Pattern (and its pool
     * reclaim was then refused). Inputs: gesture masks, seq_getTrackPlayedScene,
     * T, A. Outputs: seq_setEraseMasks(), effects_setLiveEraseLanes().
     * Accessors: liveRec_erase*Held(), liveRec_eraseParam(), liveRec_service().
     */
    uint8_t owned = 0u;
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++) {
        if (seq_getTrackPlayedScene(t) == liveRec_target)
            owned |= (uint8_t)(1u << t);
    }
    seq_setEraseMasks((uint8_t)(liveRec_eraseSpecials & owned),
                      (uint8_t)(liveRec_eraseFull & owned));
    effects_setLiveEraseLanes(
        (uint16_t)((liveRec_target == scene_getActiveIndex())
                   ? (uint16_t)(liveRec_eraseKnobFxLanes |
                                ((liveRec_eraseFxSeqCount != 0u) ? 0xFFFFu : 0u))
                   : 0u));
}

/*
 * Place a captured trigger on a track's step grid (S081 §8.3, E-1 step 5).
 *
 * What: projects the master tick to the latest step whose start is at or before
 * it, and returns the delay percent within that step (0..99). A rounded 100 goes
 * to the next step at delay 0. Returns 0 when the mode cannot be projected (rnd).
 */
/* Submit one recorded step (trigger ON) with the current target gate. */
/*
 * Submit one recorded step (S081 §8.4, P1B item 15).
 *
 * What: builds the record spec (note or "default note", velocity, timing,
 * roll, fill, rhythm, fil) and submits it through patSvc_recordStep() to the track's
 * played Scene; on acceptance, marks the recorded-step LED. Why: Q12, an
 * overlay hit with note `def` stores no note special (playback then uses the
 * default note); P1 always stored the resolved MIDI note. Inputs: step
 * fields. Output: nonzero when accepted (else a counted drop, LR-18).
 * Affiliates: pat_recordStep(), seq_markRecordedStep().
 * S084 P4: rhythm is the roll's velocity rhythm (the overlay `pv` byte,
 * Q8); it is stored only with a roll, so the recorded roll plays with the
 * velocity shape that was heard (S084 P0 F7). Pass 0 for a non-roll write.
 */
static uint8_t liveRec_writeStep(uint8_t track, uint8_t step, uint8_t note,
                                 uint8_t noteIsDefault, uint8_t vel,
                                 uint8_t timing, uint8_t roll, uint8_t fill,
                                 uint8_t rhythm, uint8_t setFil)
{
    pat_record_spec_t spec;

    spec.note = note;
    spec.noteIsDefault = noteIsDefault;
    spec.velocity = vel;
    spec.timing = timing;
    spec.roll = roll;
    spec.fill = fill;
    spec.rhythm = rhythm;
    spec.setFil = setFil;
    if (patSvc_recordStep(seq_getTrackPlayedScene(track), track, step, &spec)) {
        seq_markRecordedStep(track, seq_getTrackPlayedScene(track), step);
        return 1u;
    }
    liveRec_drop(4u, track, step);
    return 0u;
}

/*
 * Start a new take (S081 §9.2).
 *
 * What: clears the latch and dirty bitmaps and resets the take origin to the
 * current active Scene. Why: every take boundary (REC off, overdub entry/exit,
 * track or rtk change, any Scene change) discards pending automation intent.
 * The erase bitmap is not touched (live erase owns its own lifetime).
 * S084 P4: a take boundary also ends every open roll WITHOUT an end write
 * (PATTERN_DYNAMIC_STACK.md §6.7.4: Scene change, REC off, rtk change),
 * and lifts its live hold. Before S084 only a playhead break did this, so a
 * release after REC off still wrote the end step (S084 P0 F8). A roll still
 * held starts a new span at its next hit if the new take records.
 */
static void liveRec_newTake(void)
{
    uint8_t track;

    liveRec_endAllRolls(0u);
    memset(liveRec_latch, 0, sizeof(liveRec_latch));
    memset(liveRec_dirty, 0, sizeof(liveRec_dirty));
    for (track = 0u; track < NUM_TRACKS; track++)
        liveRec_layerStep[track] = 0xFFu;
    liveRec_origin = scene_getActiveIndex();
    liveRec_target = seq_getTrackPlayedScene(liveRec_rtk);
}

void liveRec_init(uint8_t activeTrack)
{
    liveRec_modeState = LIVEREC_MODE_OFF;
    liveRec_priorMode = LIVEREC_MODE_OFF;
    liveRec_rtk = (activeTrack < NUM_TRACKS) ? activeTrack : 0u;
    liveRec_target = seq_getTrackPlayedScene(liveRec_rtk);
    liveRec_origin = scene_getActiveIndex();
    liveRec_lastEpoch = 0u;
    liveRec_epochValid = 0u;
    memset(liveRec_latch, 0, sizeof(liveRec_latch));
    memset(liveRec_dirty, 0, sizeof(liveRec_dirty));
    memset(liveRec_erase, 0, sizeof(liveRec_erase));
    memset(liveRec_roll, 0, sizeof(liveRec_roll));
    memset(liveRec_layerStep, 0xFF, sizeof(liveRec_layerStep));
}

/* Position epoch -> end per-step capture state (latches/erase kept). */
static void liveRec_syncPosition(void)
{
    uint8_t posEpoch = seq_getPlaybackEpoch();

    if (!liveRec_epochValid) {
        liveRec_epochValid = 1u;
        liveRec_lastEpoch = posEpoch;
    } else if (posEpoch != liveRec_lastEpoch) {
        liveRec_lastEpoch = posEpoch;
        memset(liveRec_prevFlags, 0, sizeof(liveRec_prevFlags));
        liveRec_endAllRolls(0u);
        liveRec_graceValid = 0u;
    }
}

/*
 * Boundary-ring drain: span writes and the step-end tables. Each entry ends
 * the track's previous step with that step's own fired/jump flags (S081 P3)
 * and stores its own flags for its end.
 */
static void liveRec_drainRing(void)
{
    seq_rec_boundary_t b;

    while (seq_takeRecBoundary(&b)) {
        uint8_t flags = (b.track < NUM_TRACKS) ? liveRec_prevFlags[b.track]
                                               : 0u;

        if ((flags & LIVEREC_PREV_VALID) != 0u) {
            uint8_t prev = liveRec_prevStep[b.track];

            /*
             * Extend a held roll over the step that just ended (S081 §8.8
             * E-4, P1B items 3/16, P1C item 15; S084 P4 per-track slots).
             *
             * What: when a rolled track's next ring entry arrives (each track
             * with an open roll, S084 P4), its previous step has ended under
             * the held roll. That step is written as an active step with the
             * roll rate, timing 0 and fill 100 (carry-over), but only if the
             * roll's start step has been reached (its LIVEREC_ROLL_SPAN flag)
             * and the ended step is not the start step itself. The start step
             * keeps the delay and fill it was written with at the start; the
             * end step is written by liveRec_endRoll(). fil applies while PERF
             * is held. Roll start and end drain the ring first
             * (liveRec_syncRing()), so prev is never a step from before the
             * capture. Why: the steps the roll spans must replay it. P1B
             * rewrote the start step with timing 0 and, for a
             * forward-quantised start, wrote a roll on the step before it.
             * Affiliates: seq_takeRecBoundary(), liveRec_writeStep(),
             * liveRec_roll[].
             * The span keeps fill 100, so the next step carries it in
             * playback (S084 P1 carry rule), and the roll's rhythm (Q8).
             */
            if (b.track < NUM_TRACKS) {
                liveRec_roll_t *r = &liveRec_roll[b.track];

                if ((r->flags & (LIVEREC_ROLL_HELD | LIVEREC_ROLL_SPAN)) ==
                        (LIVEREC_ROLL_HELD | LIVEREC_ROLL_SPAN) &&
                    prev != r->step)
                    liveRec_writeStep(b.track, prev, r->note,
                        (uint8_t)((r->flags & LIVEREC_ROLL_NOTE_DEF) != 0u),
                        r->vel, 0u, r->index, 100u, r->rhythm,
                        seq_fillActive);
            }
            /*
             * The ended step's own flags (S081 P3 FQ4/FQ3).
             *
             * What: the step-end table runs with the fired and jump flags
             * stored when this step BEGAN, not with the new entry's. Why:
             * P1 M-9; the P1 code used b.fired, so LATCH re-stamped or
             * cleared step N by whether step N+1 fired. Affiliates:
             * liveRec_prevFlags[], liveRec_stepEnd().
             */
            liveRec_stepEnd(b.track, prev,
                            (uint8_t)((flags & LIVEREC_PREV_FIRED) != 0u),
                            (uint8_t)((flags & LIVEREC_PREV_JUMP) != 0u));
        }
#if LIVEREC_AUTOMATION_FIRST_CHANGE
        /*
         * First step of rtk after a start or playhead break (S081 P2
         * follow-up).
         *
         * What: changes made while no step of rtk was known are waiting as
         * dirty bits; their current values are written into the step that
         * starts with this entry, which then counts as having them.
         * Why: with the first-change rule a value is written into the step
         * it was made in; with no step known the next step start is the
         * nearest one. Affiliates: liveRec_paramIn(),
         * liveRec_writePendingFirst().
         */
        if (b.track == liveRec_rtk && b.track < NUM_TRACKS &&
            (flags & LIVEREC_PREV_VALID) == 0u)
            liveRec_writePendingFirst(b.step);
#endif
        if (b.track < NUM_TRACKS) {
            liveRec_prevStep[b.track] = b.step;
            liveRec_prevFlags[b.track] = (uint8_t)(LIVEREC_PREV_VALID |
                (b.fired ? LIVEREC_PREV_FIRED : 0u) |
                (b.jump ? LIVEREC_PREV_JUMP : 0u));
            /* LC-8: a forward-quantised roll start is reached here. */
            if ((liveRec_roll[b.track].flags & LIVEREC_ROLL_HELD) != 0u &&
                b.step == liveRec_roll[b.track].step)
                liveRec_roll[b.track].flags |= LIVEREC_ROLL_SPAN;
        }
    }
}

/*
 * Bring the ring view up to a live capture (S081 §8.8, P1C review C-1).
 *
 * What: the service's position-epoch check and ring drain, also run at a
 * roll start and a roll end, right after their live capture. Every
 * step that began before the capture already has its entry in the ring, so
 * afterwards liveRec_prevStep[] and the held track's LIVEREC_ROLL_SPAN flag
 * match the capture (S084 P4).
 * Why: the 500 Hz drain lags the playhead by up to 2 ms; a roll started or
 * released in that window was decided on the previous step (span written
 * onto the step before the start, or a covered step left unwritten).
 * No drain while a filesystem replacement is pending (as the service).
 * Context: foreground only. Accessors: liveRec_triggerIn(),
 * liveRec_endRoll(). Affiliates: liveRec_syncPosition(),
 * liveRec_drainRing(), liveRec_service().
 */
static void liveRec_syncRing(void)
{
    liveRec_syncPosition();
    if (!patSvc_replacePending())
        liveRec_drainRing();
}

/*
 * R1's early change: a hold longer than one step writes its first note sus
 * (S106 P4; plan §4.7 R1, §5.7, C2, SD6).
 *
 * What:       for each track whose slot holds a hold not yet written sus, the
 *             live master tick is compared with the first note's placed tick;
 *             once more than one step interval (the capture's interval, Q8
 *             ticks) has passed, the first note's step gets rlt sus
 *             (patSvc_setStepRoll(): the trigger and the other specials stay)
 *             and LIVEREC_HOLD_SUS is set. Skipped while the first note's step
 *             holds a later note of the same hold (MULTI with the latest note
 *             on the start step: that note's sus/s-l already holds). A start
 *             placed ahead (forward-quantised) gives a negative difference and
 *             waits. Only in LATCH or OVERDUB with the transport running.
 * Why:        written as soon as it is known, so a hold longer than the loop
 *             replays its start as sus, not as a plain step that would cut the
 *             held note (plan R9), and a take boundary before the release still
 *             leaves the held start (Q15). The boundary ring cannot drive it:
 *             it reaches only rtk and live-held tracks (sequencer.c
 *             seq_recRingPush(), C2). The release reverts a change that
 *             quantise rounds back to one step (liveRec_holdDecide()).
 * Inputs:     liveRec_roll[], the live captures. Outputs: one Pattern write per
 *             hold, once.
 * Context:    foreground, from liveRec_service() (500 Hz) after the ring drain;
 *             a pending filesystem replacement returns before it.
 * Affiliates: liveRec_holdStart(), liveRec_gestureRelease(), liveRec_holdTick().
 */
static void liveRec_holdTimeTest(void)
{
    uint8_t t;

    if ((liveRec_modeState != LIVEREC_MODE_LATCH &&
         liveRec_modeState != LIVEREC_MODE_OVERDUB) || !seq_isRunning())
        return;
    for (t = 0u; t < NUM_TRACKS; t++) {
        liveRec_roll_t *r = &liveRec_roll[t];
        seq_track_time_t snap;
        uint16_t elapsed;

        if ((r->flags & (LIVEREC_HOLD | LIVEREC_HOLD_SUS)) != LIVEREC_HOLD)
            continue;
        if ((r->flags & LIVEREC_HOLD_MULTI) != 0u && r->index == r->step)
            continue;
        seq_captureTrackTime(t, &snap);
        elapsed = (uint16_t)((uint16_t)snap.elapsedTick - liveRec_holdTick(r));
        if ((int16_t)elapsed <= 0 ||
            (uint32_t)elapsed * 256u <= (uint32_t)snap.interval)
            continue;
        if (patSvc_setStepRoll(liveRec_target, t, r->step, SEQ_ROLL_SUS))
            r->flags |= LIVEREC_HOLD_SUS;
    }
}

void liveRec_service(void)
{
    uint8_t sceneEpoch = seq_getSceneEpoch();

    /*
     * LiveRecord service, one 500 Hz foreground pass (S081 §19.2, P1B 10/21/22).
     *
     * What: (1) a Scene change (seq_getSceneEpoch) starts a new take: latches
     * and dirty bits cleared, origin re-captured. (2) Any playhead break
     * (seq_getPlaybackEpoch: also transport start/stop, PC reset, realign)
     * only ends per-step capture state: the previous ring step, an open roll, a
     * pending flam grace. Latches and held erase gestures survive, so arming or
     * erasing while stopped carries into playback. (3) A filesystem replacement
     * suspends writing. (4) The target override is requested only while
     * writing (armed and running) and T != A, so Pattern AutoSave is not
     * blocked while armed and stopped (F-M). Erase masks are re-pushed each pass
     * through the ownership gate. (5) The boundary ring drives span writes and
     * the step-end tables. (6) FX-sequence erase is cleared step by step. Why:
     * P1 treated every epoch as a take boundary: transport start wiped latches,
     * zeroed held erase masks in the Sequencer while LiveRecord kept stale
     * copies, and the override was held while stopped. Context: foreground,
     * before patSvc_tick(). Affiliates: seq_getSceneEpoch(),
     * seq_getPlaybackEpoch(), patSvc_requestTarget/releaseTarget(),
     * liveRec_pushEraseMasks(), effects_takeErasedLocks().
     */

    /* 1. Scene epoch -> new take. */
    if (!liveRec_sceneEpochValid) {
        liveRec_sceneEpochValid = 1u;
        liveRec_lastSceneEpoch = sceneEpoch;
    } else if (sceneEpoch != liveRec_lastSceneEpoch) {
        liveRec_lastSceneEpoch = sceneEpoch;
        liveRec_newTake();
    }

    /* 2. Position epoch -> end per-step capture state (latches/erase kept). */
    liveRec_syncPosition();

    /* 3. A filesystem Pattern replacement suspends writing. */
    if (patSvc_replacePending()) {
        patSvc_releaseTarget();
        seq_setRecordTarget(liveRec_rtk, 0u);
        seq_setAutomationFilter(0, 0, 0);
        return;
    }

    /* 4. Target negotiation: T = P(rtk), override only while writing. */
    liveRec_target = seq_getTrackPlayedScene(liveRec_rtk);
    if (liveRec_patternWriting() && liveRec_target != scene_getActiveIndex()) {
        if (!patSvc_requestTarget(liveRec_target))
            liveRec_drop(1u, liveRec_rtk, 0u);
    } else {
        patSvc_releaseTarget();
    }
    seq_setRecordTarget(liveRec_rtk, liveRec_patternWriting());
    if (liveRec_armed())
        seq_setAutomationFilter(liveRec_latch, liveRec_erase, liveRec_rtk);
    else
        seq_setAutomationFilter(0, 0, 0);
    /* LR-17: re-push erase masks every pass; ownership can change with Scene. */
    if (liveRec_modeState == LIVEREC_MODE_ERASE)
        liveRec_pushEraseMasks();

    /* 5. Boundary-ring drain. */
    liveRec_drainRing();

    /* 5b. S106 P4 R1: a hold longer than one step writes its first note sus. */
    liveRec_holdTimeTest();

    /* 6. FX-sequence erase drain: one step at a time (P1B item 28). */
    {
        uint8_t fxStep;
        uint16_t lanes;

        while (effects_takeErasedLocks(&fxStep, &lanes))
            effects_clearSeqLanes(liveRec_origin,
                                  (uint16_t)(1u << fxStep), lanes);
    }
}

/*
 * Step-end table (S081 §9.3/§9.4, F-5) and knob-erase removals (G-6).
 *
 * Stub in Phase E; filled by Phase F (automation write/clear/re-stamp) and
 * Phase G (erase removals). Inputs: the ended step, its fired bit.
 */
/*
 * Read the current 7-bit menu value for a target (S081 §9.2, F-2a).
 *
 * What: reads the value the menu shows for the target, from the take's origin
 * Scene A (liveRec_origin). Instrument values come from the Normal endpoint
 * image; Scene targets use their SceneData getters; Effect targets use the
 * retained Normal endpoint. scl/shf come from A's Pattern region.
 */
static uint8_t liveRec_targetValue7(uint16_t target)
{
    uint8_t a = liveRec_origin;

    if (instrumentParam_isVoiceParameter(target)) {
        uint8_t slot = instrumentParam_slot(target);
        uint8_t local = instrumentParam_local(target);
        const kit_instrument_slot_t *instr = scene_instrumentSlotConst(a, slot);

        /*
         * S104 P1: recording on track 7 (rtk 6) of a Tetrakt decay row takes
         * track 7's value of that layer (the cell the user turns on VOICE7),
         * not track 6's row.
         */
        if (liveRec_rtk == INSTRUMENT_SLOT_COUNT) {
            const uint8_t t7Layer = instrumentManager_track7DecayLayer(a, target);

            if (t7Layer < SCENE_TRACK7_DECAY_LAYERS)
                return scene_getSlot6Track7Decay(a, t7Layer);
        }
        if (instr && local < INSTRUMENT_PARAM_COUNT)
            return instr->parameter_images.instrument_parameters[local];
        return 0u;
    }
    if (sceneModTarget_isSceneTarget(target)) {
        const scene_mod_target_descriptor_t *d =
            sceneModTarget_descriptor(target);
        uint8_t slot;

        if (!d)
            return 0u;
        slot = d->voice_slot;
        switch (d->kind) {
        /* S106 P7 (D1): audio out / shuffle are no longer Scene targets. */
        case SCENE_MOD_TARGET_KIND_VOICE_MORPH: {
            uint8_t m = scene_getVoiceMorphAmount(a, slot);

            return (uint8_t)((m == 255u) ? 127u : (m / 2u));
        }
        case SCENE_MOD_TARGET_KIND_FX_SEND:
            return scene_getVoiceFxSendAmount(a, slot);
        case SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY:
            /* S104 P1: the generic track-7 value is layer 0. */
            return scene_getSlot6Track7Decay(a, 0u);
        case SCENE_MOD_TARGET_KIND_EFFECT_MORPH: {
            uint8_t m = scene_getEffectMorphAmount(a);

            return (uint8_t)((m == 255u) ? 127u : (m / 2u));
        }
        case SCENE_MOD_TARGET_KIND_TRACK_SCALE: {
            const pat_scene_region_t *r = pat_sceneRegion(a);

            if (!r || slot >= NUM_TRACKS)
                return 0u;
            return r->track_scale[slot];
        }
        case SCENE_MOD_TARGET_KIND_GEN_LANE: {
            /*
             * A generator lane (S106 P8; W2, plan Q5). What: the stored
             * Normal lane byte of Scene A - the value the Generator page
             * shows and a field edit writes - for LATCH's re-stamp and the
             * first-change write. Why: like every arm above it, the stamp is
             * the menu's value, never a Morph position or a step overlay
             * (gen_effectiveLanes()). Reached once W6 (menu.c
             * menu_cellClearTarget()) sends a field edit through
             * liveRec_paramIn(). Affiliate: gen_laneStoredValue().
             */
            uint8_t v;

            return gen_laneStoredValue(a, target, &v) ? v : 0u;
        }
        default:
            return 0u;
        }
    }
    if (effectTarget_isEffectId(target)) {
        /* P1B item 18: WIDE8 retained values stored as their 7-bit inverse. */
        uint8_t local = effectTarget_local(target);

        return effects_storeValue7(a, local,
            effects_getParameter(a, local, EFFECT_IMAGE_NORMAL));
    }
    return 0u;
}

/*
 * Morph capture slot of a target (S081 P3 global Morph fix, G-1).
 *
 * What: 0..5 for the voice Morph of slot 1..6 (SCENE_MOD_TARGET_KIND_
 * VOICE_MORPH), 6 for the FX Morph (SCENE_MOD_TARGET_KIND_EFFECT_MORPH),
 * 0xFF for every other target. Why: these seven targets are the ones a
 * global Morph change overwrites; only they need the captured value.
 * Inputs: target ID. Output: slot index or 0xFF. Accessors:
 * liveRec_paramIn(), liveRec_recordValue7(). Affiliates:
 * liveRec_morphValue[], sceneModTarget_descriptor().
 */
static uint8_t liveRec_morphIndex(uint16_t target)
{
    const scene_mod_target_descriptor_t *d;

    if (!sceneModTarget_isSceneTarget(target))
        return 0xFFu;
    d = sceneModTarget_descriptor(target);
    if (!d)
        return 0xFFu;
    if (d->kind == SCENE_MOD_TARGET_KIND_VOICE_MORPH &&
        d->voice_slot < INSTRUMENT_SLOT_COUNT)
        return d->voice_slot;
    if (d->kind == SCENE_MOD_TARGET_KIND_EFFECT_MORPH)
        return (uint8_t)(LIVEREC_MORPH_TARGETS - 1u);
    return 0xFFu;
}

/*
 * Value to WRITE for an adjusted target (S081 P3 global Morph fix, G-1).
 *
 * What: for a voice or FX Morph target, the value captured at the last
 * individual edit (liveRec_morphValue[]); for every other target, the
 * current menu value (liveRec_targetValue7()). Why: the global Morph is never
 * recorded (user rule). It overwrites the stored voice/FX Morph amounts, so
 * re-reading them at write time would record the global Morph through a
 * pending individual change. Inputs: target ID (dirty). Output: 7-bit value.
 * Accessors: liveRec_stepEnd() (dirty write, step-end rule),
 * liveRec_writeCurrentValue() (first-change rule, immediate and pending).
 * The LATCH re-stamp keeps liveRec_targetValue7(): it only covers
 * own-Instrument parameters, never a Morph. Affiliates:
 * liveRec_morphIndex(), liveRec_paramIn().
 */
static uint8_t liveRec_recordValue7(uint16_t target)
{
    uint8_t m = liveRec_morphIndex(target);

    if (m < LIVEREC_MORPH_TARGETS)
        return liveRec_morphValue[m];
    return liveRec_targetValue7(target);
}

/* Value of an existing automation entry, or 0 with *present = 0. */
static uint8_t liveRec_autoValue(const pat_automation_entry_t *autos,
                                 uint8_t count, uint16_t target,
                                 uint8_t *present)
{
    uint8_t i;

    for (i = 0u; i < count; i++) {
        if (autos[i].target == target) {
            *present = 1u;
            return autos[i].value;
        }
    }
    *present = 0u;
    return 0u;
}

/* Nonzero when the target is an Instrument parameter of rtk's own slot. */
static uint8_t liveRec_isOwnInstrument(uint16_t target)
{
    uint8_t slot;

    if (!instrumentParam_isVoiceParameter(target))
        return 0u;
    slot = instrumentParam_slot(target);
    return (uint8_t)(slot == ((liveRec_rtk >= INSTRUMENT_SLOT_COUNT)
                             ? (INSTRUMENT_SLOT_COUNT - 1u) : liveRec_rtk));
}

/*
 * Does a recordable target belong to the recording target Scene T?
 * (S081 §7, P1B item 11)
 *
 * What: an Instrument parameter is owned when the track that plays its slot
 * plays T and the slot holds the same instrument type in the active Scene A
 * (whose image the menu edits) and in T (whose Pattern stores the entry).
 * An Effect or Scene parameter is owned only when T == A, because the
 * edited object is the active Scene's. Why: plan §7 says anything belonging
 * to another Scene is not recorded; P1 recorded Effect and Scene edits into
 * a per-track Scene T and never compared instrument types, so a descriptor
 * index could mean a different parameter on playback. Inputs: target ID.
 * Output: 1 owned / 0 drop. Accessors: liveRec_paramIn(),
 * liveRec_eraseParam(). Affiliates: seq_getTrackPlayedScene(),
 * scene_instrumentSlotConst().
 */
static uint8_t liveRec_targetOwned(uint16_t target)
{
    uint8_t a = scene_getActiveIndex();

    if (instrumentParam_isVoiceParameter(target)) {
        uint8_t slot = instrumentParam_slot(target);
        uint8_t track;
        const kit_instrument_slot_t *slot_a;
        const kit_instrument_slot_t *slot_t;

        if (slot >= INSTRUMENT_SLOT_COUNT)
            return 0u;
        /* Slot 5 (voice 6/7) is played by rtk when rtk is 5 or 6, else by 5. */
        if (slot == (INSTRUMENT_SLOT_COUNT - 1u))
            track = (uint8_t)((liveRec_rtk >= 5u) ? liveRec_rtk : 5u);
        else
            track = slot;
        if (seq_getTrackPlayedScene(track) != liveRec_target)
            return 0u;
        slot_a = scene_instrumentSlotConst(a, slot);
        slot_t = scene_instrumentSlotConst(liveRec_target, slot);
        if (!slot_a || !slot_t || slot_a->type != slot_t->type)
            return 0u;
        return 1u;
    }
    /* Effect and Scene targets belong to the active Scene only. */
    return (uint8_t)(liveRec_target == a);
}

#if LIVEREC_AUTOMATION_FIRST_CHANGE
/*
 * Write one target's current value into one step of rtk now (S081 P2
 * follow-up, LIVEREC_AUTOMATION_FIRST_CHANGE).
 *
 * What: reads the value to record (liveRec_recordValue7(): the current menu
 * value, or for a voice/FX Morph the value of its last individual edit) and
 * writes it into `step` of rtk in T = P(rtk), unless the step already holds
 * that value (L3: only real changes are queued; the read uses
 * pat_findStepAutomation(), so a write still in the service FIFO can cause
 * one redundant write, never a missing one). A successful write marks the
 * STEP underline (menu_automationTargetRecorded()); a refused one is a
 * counted drop (cause 4). fil (R10) is set on the step while PERF is held,
 * as the step-end table does for its writes. Why: the first-change rule
 * writes at the change, not at the step end. Inputs: step, target. Context:
 * foreground. Accessors: liveRec_paramIn(), liveRec_writePendingFirst().
 * Affiliates: liveRec_stepEnd() (the same write rules at the step end).
 */
static void liveRec_writeCurrentValue(uint8_t step, uint16_t target)
{
    uint8_t t = seq_getTrackPlayedScene(liveRec_rtk);
    /* S081 P3 G-1: a Morph writes its captured individual value. */
    uint8_t v = liveRec_recordValue7(target);
    uint8_t old;

    if (pat_findStepAutomation(t, liveRec_rtk, step, target, &old) &&
        old == v)
        return;
    if (patSvc_writeStepAutomation(t, liveRec_rtk, step, target, v))
        menu_automationTargetRecorded(t, liveRec_rtk, target);
    else
        liveRec_drop(4u, liveRec_rtk, step);
    if (seq_fillActive)
        patSvc_setStepCondition(t, liveRec_rtk, step, 21u);
}

/*
 * Write the waiting changes into the first known step (S081 P2 follow-up).
 *
 * What: in LATCH or OVERDUB, writes every dirty target's current value into
 * `step` (the first step of rtk after a transport start or a playhead
 * break); the dirty bits stay set, so that step counts as having its value
 * and the step end only clears them. Why: changes made while no step was
 * known (stopped, or between a break and the next step start) have no step
 * of their own; this also carries a change from the step a break cut short,
 * as the step-end rule (0) does. Inputs: the starting step. Context:
 * foreground, from liveRec_drainRing(). Affiliates: liveRec_paramIn(),
 * liveRec_writeCurrentValue().
 */
static void liveRec_writePendingFirst(uint8_t step)
{
    uint16_t target;

    if (liveRec_modeState != LIVEREC_MODE_LATCH &&
        liveRec_modeState != LIVEREC_MODE_OVERDUB)
        return;
    for (target = 0u; target < LIVEREC_TARGET_BITS; target++) {
        if (liveRec_dirty[target >> 3] & (uint8_t)(1u << (target & 7u)))
            liveRec_writeCurrentValue(step, target);
    }
}
#endif

/*
 * Step-end table (S081 §9.3/§9.4/§9.5, F-5).
 *
 * What: when the previous step of rtk has ended, apply the latch/overdub rules to
 * every set bit: LATCH writes latched values (and re-stamps own Instrument
 * parameters on fired steps, clears others), OVERDUB writes only dirty targets.
 * Only real changes are queued (L3): one pat_readStepAutomations() read answers
 * every target. fil (R10) is set when the step received a write.
 * S081 P2 follow-up: with LIVEREC_AUTOMATION_FIRST_CHANGE 1 a dirty target
 * was already written at its first change in this step (or at the step
 * start); the end only clears its dirty bit. The not-dirty LATCH rules
 * (re-stamp / clear) are unchanged.
 * S081 P3: `fired` and `jump` are the ended step's OWN flags (stored when it
 * began; P1 M-9, plan §7). A step begun by a looper jump (`jump`) is a
 * partial replay: dirty targets and erase run as usual, the LATCH re-stamp
 * and clear do not.
 */
static void liveRec_stepEnd(uint8_t track, uint8_t step, uint8_t fired,
                            uint8_t jump)
{
    uint8_t t;
    pat_automation_entry_t autos[PAT_BLOCK_AUTO_COUNT_MASK];
    uint8_t count;
    uint16_t target;
    uint8_t wrote = 0u;
    uint8_t overdub;

    if (track != liveRec_rtk)
        return;
    t = seq_getTrackPlayedScene(liveRec_rtk);
    count = pat_readStepAutomations(t, liveRec_rtk, step, autos,
                                    PAT_BLOCK_AUTO_COUNT_MASK);
    if (liveRec_modeState == LIVEREC_MODE_ERASE) {
        /* S081 §10.2/G-6: remove the erased targets present on the passed step. */
        for (target = 0u; target < LIVEREC_TARGET_BITS; target++) {
            uint8_t present;

            if ((liveRec_erase[target >> 3] &
                 (uint8_t)(1u << (target & 7u))) == 0u)
                continue;
            (void)liveRec_autoValue(autos, count, target, &present);
            if (present)
                if (!patSvc_removeStepAutomation(t, liveRec_rtk, step, target))
                    liveRec_drop(4u, liveRec_rtk, step);
        }
        return;
    }
    if (liveRec_modeState != LIVEREC_MODE_LATCH &&
        liveRec_modeState != LIVEREC_MODE_OVERDUB)
        return;
    overdub = (uint8_t)(liveRec_modeState == LIVEREC_MODE_OVERDUB);

    for (target = 0u; target < LIVEREC_TARGET_BITS; target++) {
        uint8_t bi = (uint8_t)(target >> 3u);
        uint8_t bit = (uint8_t)(1u << (target & 7u));
        uint8_t dirty = (uint8_t)(liveRec_dirty[bi] & bit);
        uint8_t latching = (uint8_t)(liveRec_latch[bi] & bit);
        uint8_t present;
        uint8_t old_val;

        if (overdub) {
            if (!dirty)
                continue;
        } else if (!latching) {
            continue;
        }
        old_val = liveRec_autoValue(autos, count, target, &present);

        if (dirty) {
            uint8_t v;

#if LIVEREC_AUTOMATION_FIRST_CHANGE
            /*
             * First-change rule (S081 P2 follow-up): this step already got
             * the value of its first change (liveRec_paramIn()) or of a
             * waiting change at its start (liveRec_writePendingFirst()).
             * The end only closes it; later changes are not written here.
             */
            liveRec_dirty[bi] &= (uint8_t)~bit;
            continue;
#endif
            /* S081 P3 G-1: a Morph writes its captured individual value,
             * never one a global Morph change has overwritten. */
            v = liveRec_recordValue7(target);
            if (!present || old_val != v) {
                if (patSvc_writeStepAutomation(t, liveRec_rtk, step, target, v))
                    menu_automationTargetRecorded(t, liveRec_rtk, target);
                else
                    liveRec_drop(4u, liveRec_rtk, step);
                wrote = 1u;
            }
            liveRec_dirty[bi] &= (uint8_t)~bit;
            continue;
        }
        if (overdub)
            continue;               /* overdub never re-stamps or clears */
        /* LATCH, not dirty (and not overdub). */
        /*
         * Partial replay after a looper jump (S081 P3 FQ3, plan §3.9).
         *
         * What: a step begun by a jump entry gets no re-stamp and no clear;
         * only its dirty targets were handled above. Why: its trigger did not
         * fire on this pass because the wrap or resume entered it mid-step,
         * so "not fired" would wipe the own-Instrument entries of a step that
         * does play when it is entered from its start. Inputs: jump (the
         * step's own flag, liveRec_prevFlags). Affiliates:
         * seq_loopProcessTick(), seq_loopResumeTrack().
         */
        if (jump)
            continue;
        if (liveRec_isOwnInstrument(target)) {
            if (fired) {
                uint8_t v = liveRec_targetValue7(target);

                if (!present || old_val != v) {
                    if (patSvc_writeStepAutomation(t, liveRec_rtk, step, target,
                                                   v))
                        menu_automationTargetRecorded(t, liveRec_rtk, target);
                    else
                        liveRec_drop(4u, liveRec_rtk, step);
                    wrote = 1u;
                }
            } else if (present) {
                if (!patSvc_removeStepAutomation(t, liveRec_rtk, step, target))
                    liveRec_drop(4u, liveRec_rtk, step);
            }
        } else if (present) {
            if (!patSvc_removeStepAutomation(t, liveRec_rtk, step, target))
                liveRec_drop(4u, liveRec_rtk, step);
        }
    }
    if (wrote && seq_fillActive)
        patSvc_setStepCondition(t, liveRec_rtk, step, 21u);
}



/* Mode. */

void liveRec_setLatch(uint8_t on)
{
    if (liveRec_modeState == LIVEREC_MODE_OVERDUB ||
        liveRec_modeState == LIVEREC_MODE_ERASE)
        return;
    if (on) {
        liveRec_newTake();
        liveRec_modeState = LIVEREC_MODE_LATCH;
    } else {
        liveRec_modeState = LIVEREC_MODE_OFF;
        liveRec_newTake();
    }
}

void liveRec_overdubBegin(void)
{
    /* Erase and overdub are mutually exclusive (S081 §10.3). */
    if (liveRec_modeState == LIVEREC_MODE_ERASE ||
        liveRec_modeState == LIVEREC_MODE_OVERDUB)
        return;
    liveRec_priorMode = liveRec_modeState;
    liveRec_newTake();
    liveRec_modeState = LIVEREC_MODE_OVERDUB;
}

void liveRec_overdubEnd(void)
{
    if (liveRec_modeState != LIVEREC_MODE_OVERDUB)
        return;
    liveRec_modeState = liveRec_priorMode;
    liveRec_newTake();
}

void liveRec_eraseBegin(void)
{
    if (liveRec_modeState == LIVEREC_MODE_ERASE)
        return;
    /* Enabling erase ends an overdub; the prior LATCH/OFF still returns later. */
    if (liveRec_modeState != LIVEREC_MODE_OVERDUB)
        liveRec_priorMode = liveRec_modeState;
    liveRec_newTake();
    liveRec_modeState = LIVEREC_MODE_ERASE;
}

/*
 * End live erase (S081 §10.1, P1C item 16).
 *
 * What: clears every erase source (knob bitmap, knob FX lanes, SEQ/FX-SEQ
 * hold counts, TRACK holds), pushes the empty masks, restores the prior
 * LATCH/OFF mode and starts a new take. Why: P1B left the SEQ-hold count
 * set when a SEQ button was still held at erase end; its release then
 * arrived outside erase and was ignored, so the next session's SEQ hold
 * captured no track and never ended. Accessors:
 * buttonHandler_liveEraseEnd(). Affiliates: liveRec_eraseReleaseHeld().
 */
void liveRec_eraseEnd(void)
{
    if (liveRec_modeState != LIVEREC_MODE_ERASE)
        return;
    memset(liveRec_erase, 0, sizeof(liveRec_erase));
    liveRec_eraseKnobFxLanes = 0u;
    liveRec_eraseReleaseHeld();          /* counts, specials, full; pushes */
    liveRec_modeState = liveRec_priorMode;
    liveRec_newTake();
}

uint8_t liveRec_mode(void) { return liveRec_modeState; }
uint8_t liveRec_armed(void)
{
    return (uint8_t)(liveRec_modeState != LIVEREC_MODE_OFF);
}
uint8_t liveRec_patternWriting(void)
{
    return (uint8_t)(liveRec_armed() && seq_isRunning());
}

/* Recording track. */

void liveRec_onActiveTrackChanged(uint8_t track)
{
    if (track >= NUM_TRACKS)
        return;
    liveRec_rtk = track;
    liveRec_newTake();
}

void liveRec_setRecordTrack(uint8_t track)
{
    if (track >= NUM_TRACKS)
        return;
    liveRec_rtk = track;
    liveRec_newTake();
}

uint8_t liveRec_recordTrack(void) { return liveRec_rtk; }

/*
 * Is the active Scene's Pattern closed for editing? (S081 Q13, P1B item 1)
 *
 * What: true only while live record or erase is writing (armed and the
 * transport running) AND the recording target T = P(rtk) differs from the
 * active Scene A. Only then does the Pattern Stack Service hold the target
 * override, which refuses edits of A. Why: the P1 version returned true
 * whenever P(rtk) != A, including with REC off. Selecting a track that plays
 * another Scene (S077 per-track playback) then silently locked STEP editing
 * and step toggles. Inputs: mode, transport, liveRec_target, the active
 * Scene. Output: lock flag. Accessors: menu_parseKnobDelta(),
 * menu_parseEncoder(), buttonHandler_setRemoveStep(). Affiliates:
 * patSvc_requestTarget() (LR-9).
 */
uint8_t liveRec_activePatternLocked(void)
{
    return (uint8_t)(liveRec_patternWriting() &&
                     liveRec_target != scene_getActiveIndex());
}

/* Triggers / automation / erase entry points (Phase E/F/G fill these). */

/*
 * Commit one placed hit (S081 §8.4/§8.6, E-1 steps 7-10).
 *
 * What: writes the step (trigger ON) through patSvc_recordStep, then applies the
 * echo rules: a write onto the current step cancels a pending deferred trigger;
 * a write ahead of the playhead suppresses the stored trigger once. The LED is
 * marked by liveRec_writeStep on success.
 */
/*
 * Write one placed hit and apply the echo rules (S081 §8.4/§8.6, P1B 5/6/7).
 *
 * What: writes the step (trigger ON). Then: a step AHEAD of the playhead
 * is marked to skip its stored trigger once (it would otherwise replay the
 * hit moments later in this pass); the CURRENT step mutes its own pending
 * deferred trigger, if any (the live hit replaced it; its automation is
 * kept); a step BEHIND the playhead needs nothing (not replayed this pass).
 * Why: P1 marked every non-current step, including steps already passed,
 * which silenced the new hit on its next pass; and its cancel dropped the
 * replaced step's automation. Inputs: track, placement (step, delay, rel,
 * ahead), note, velocity, roll, rhythm, fil. Output: nonzero when the write was
 * accepted. Accessors: liveRec_triggerIn(), liveRec_placeFlam().
 * Affiliates: seq_suppressStepOnce(), seq_cancelPendingTrigger(),
 * patSvc_recordStep().
 */
/*
 * S096 P3: a hit's own automation (finding D6).
 *
 * What: after the hit's step is written, its note-coupled automation is
 * written into the same step of the same track (T = P(track)): a Tetrakt
 * layer mask as the lon entry (OR-merged with the step's lon when this pass
 * already wrote it, else replacing it), then each of the record's autos.
 * Why: the brief: a MIDI layer note "temporarily sets the trigger mask
 * automation for the step so it can be recorded"; paraphonic notes record
 * sus / intervals / coa at their own step.
 * Inputs: track, placement step, t (layers, autos).
 */
static void liveRec_writeHitAutomation(uint8_t track, uint8_t step,
                                       const liveRec_trigger_t *t)
{
    uint8_t k;

    if (!t)
        return;
    if (t->layers != 0u) {
        const uint8_t slot = (uint8_t)((track >= 6u) ? 5u : track);
        const uint16_t target = instrumentParam_make(slot, TETRAKT_PARAM_LAYER_ON_INDEX);
        uint8_t value = t->layers;
        uint8_t old;
        seq_track_time_t snap;
        uint16_t now;
        uint16_t interval;

        seq_captureTrackTime(track, &snap);
        now = (uint16_t)snap.elapsedTick;
        interval = (uint16_t)(snap.interval >> 8);
        if (interval == 0u)
            interval = 1u;
        if (liveRec_layerStep[track] == step &&
            (uint16_t)(now - liveRec_layerTick[track]) < interval &&
            pat_findStepAutomation(liveRec_target, track, step, target, &old))
            value = (uint8_t)(value | old);
        if (patSvc_writeStepAutomation(liveRec_target, track, step, target, value))
            menu_automationTargetRecorded(liveRec_target, track, target);
        liveRec_layerStep[track] = step;
        liveRec_layerTick[track] = now;
    }
    for (k = 0u; k < t->autoCount && k < 4u; k++) {
        if (patSvc_writeStepAutomation(liveRec_target, track, step,
                                       t->autoTarget[k], t->autoValue[k]))
            menu_automationTargetRecorded(liveRec_target, track, t->autoTarget[k]);
    }
}

static uint8_t liveRec_commitHit(uint8_t track, const seq_place_t *pl,
                                 uint8_t note, uint8_t noteIsDefault,
                                 uint8_t vel, uint8_t roll, uint8_t rhythm,
                                 uint8_t setFil, const liveRec_trigger_t *t)
{
    if (!liveRec_writeStep(track, pl->step, note, noteIsDefault, vel,
                           pl->delay, roll, (uint8_t)(roll ? 100u : 0u),
                           (uint8_t)(roll ? rhythm : 0u), setFil))
        return 0u;
    liveRec_writeHitAutomation(track, pl->step, t);
    /*
     * S106 P7 (V8, P6 B6): on a track whose generator plays its output, the
     * stored trigger at the hit's step is the generator's note, not the hit:
     * marking it would silence the generator's first note of the new window
     * for one pass, and cancelling a pending trigger would cut its note. The
     * live note sounded as itself. So no echo mark and no cancel there.
     */
    if (gen_trackRoutes(track))
        return 1u;
    if (pl->rel > 0)
        seq_suppressStepOnce(track, pl->step, pl->ahead);
    else if (pl->rel == 0)
        seq_cancelPendingTrigger(track, pl->step);
    return 1u;
}

/* Sub-tick fraction (0..255) of the capture within the current PPQ tick. */
static uint8_t liveRec_frac8(const seq_track_time_t *snap)
{
    uint32_t f;

    if (snap->periodUs == 0u)
        return 0u;
    f = (uint32_t)(((snap->nowUs - snap->stampUs) * 256u) / snap->periodUs);
    return (uint8_t)((f > 255u) ? 255u : f);
}

/*
 * Record a flam as two steps (S081 R9/Q9, P1B item 5, P1C items 6/8).
 *
 * What: both hits are placed from the MAIN's capture, so the echo rules
 * see the playhead as it is when they are written:
 *  - quantised (1/8..1/64 or trk): the grace is 12 master ticks (1/32)
 *    before the main's quantised or snapped position (deltaQ8 + snapQ8);
 *  - un-quantised: the grace's stored capture (tick + sub-tick) is
 *    re-placed relative to the main's capture.
 * If both land in one step, only the main is written. Why: under trk the
 * grace was placed from the raw hit time, not the snapped main; un-
 * quantised, P1B committed the grace with the placement taken at grace
 * time, so its rel/ahead (echo deadline, cancel) were up to 1/32 stale.
 * Inputs: main snapshot and placement, liveRec_grace* (LC-11). Outputs:
 * one or two writes. Accessors: liveRec_triggerIn() (FLAM_MAIN).
 * Affiliates: seq_placeFromSnapshot(), liveRec_commitHit().
 */
static void liveRec_placeFlam(uint8_t track, const seq_track_time_t *snap,
                              const seq_place_t *mainPl, int32_t mainDeltaQ8,
                              const liveRec_trigger_t *t, uint8_t setFil)
{
    seq_place_t gracePl;
    uint8_t haveGrace = 0u;

    if (seq_getQuantisation() != NO_QUANTISATION) {
        /* Quantised: 12 master ticks (1/32) before the snapped main. */
        haveGrace = seq_placeFromSnapshot(
            track, snap, mainDeltaQ8 + mainPl->snapQ8 - (12 * 256), 0u,
            &gracePl);
    } else if (liveRec_graceValid) {
        /* Un-quantised: the grace's own time, re-placed now. */
        int32_t graceQ8 = liveRec_graceDeltaQ8 +
            (int32_t)(liveRec_graceTick - snap->elapsedTick) * 256;

        haveGrace = seq_placeFromSnapshot(track, snap, graceQ8, 0u, &gracePl);
    }
    if (haveGrace && gracePl.step != mainPl->step)
        (void)liveRec_commitHit(track, &gracePl, t->note, t->note_is_default,
                                liveRec_graceVel, 0u, 0u, setFil, t);
    liveRec_graceValid = 0u;
    (void)liveRec_commitHit(track, mainPl, t->note, t->note_is_default,
                            t->velocity, 0u, 0u, setFil, t);
}

/*
 * End one track's recorded roll (S081 §8.8, P1B item 16, P1C items 4/7;
 * S084 P4 per track, every held roll).
 *
 * What: places the release on the rolled track and writes one step:
 *  - released before a forward-quantised start step was reached, or on
 *    the start step before the second hit: the START step is rewritten as
 *    a plain trigger at its start delay (roll, fill and rhythm removed). A
 *    release on a later step before the second hit takes the later-step
 *    rule below, so span steps already written stay covered (S084 P0 A2);
 *  - released on the start step: the start step keeps its delay and gets
 *    fill = release delay - start delay (1..100);
 *  - released on a later step: that step gets timing 0 (a spanned step
 *    starts at its boundary) and fill = release delay (1..99).
 * The end step keeps the roll's rate and rhythm, and the span before it
 * has fill 100, so playback carries the roll into the end step and stops
 * it at the release point (S084 P1 carry rule, user Q4). The track's live
 * hold is lifted. With writeEnd = 0 (playhead break, take boundary)
 * nothing is written. Only this track's entry is touched (S084 P0 F5).
 * Why: the Sequencer runs a roll's window from its delayed first hit
 * (seq_rollBegin()), so on the start step the fill is measured from the
 * start delay. Inputs: track, writeEnd, liveRec_roll[track], the live
 * capture. Outputs: one write, live hold off, entry cleared. Accessors:
 * liveRec_rollRelease(), liveRec_rollRateChange(), liveRec_triggerIn() (a
 * new start on a held track), liveRec_endAllRolls(). Affiliates:
 * seq_placeFromSnapshot(), seq_setLiveHold(), pat_recordStep() (fill 100
 * stored as absent, PD-1).
 */
static void liveRec_endRoll(uint8_t track, uint8_t writeEnd)
{
    liveRec_roll_t *r;

    if (track >= NUM_TRACKS)
        return;
    r = &liveRec_roll[track];
    if ((r->flags & LIVEREC_ROLL_HELD) == 0u)
        return;
    if (writeEnd && seq_isRunning()) {
        seq_track_time_t snap;
        seq_place_t pl;
        uint8_t def = (uint8_t)((r->flags & LIVEREC_ROLL_NOTE_DEF) != 0u);

        seq_captureTrackTime(track, &snap);
        liveRec_syncRing();
        if ((r->flags & LIVEREC_ROLL_HELD) == 0u)
            return;                 /* a position break ended it (C-1) */
        if (seq_placeFromSnapshot(track, &snap, liveRec_frac8(&snap), 0u,
                                  &pl)) {
            /*
             * Plain-trigger rewrite only while no span can exist (S084 P0
             * A2).
             *
             * What: the start step becomes a plain trigger when the start
             * step was not yet reached (forward-quantised), or when the
             * release is still on the start step with no second hit. A
             * release on a later step before the second hit takes the normal
             * end write below. Why: every held roll is a span (Q7), so a
             * slow roll (interval longer than the step) can have span steps
             * written before its second hit. Rewriting only the start step
             * left those spans to replay as a roll that was never played.
             * With the normal end write, the P1 time window carries hit 0
             * through the spans and closes at the release, before the next
             * hit was due: playback is the one hit that was heard (its tail
             * ducked at the release, as at every recorded roll end).
             */
            if ((r->flags & LIVEREC_ROLL_SPAN) == 0u ||
                (r->hits == 0u && pl.step == r->step)) {
                liveRec_writeStep(track, r->step, r->note, def, r->vel,
                                  r->startDelay, 0u, 0u, 0u, seq_fillActive);
            } else if (pl.step == r->step) {
                int16_t f = (int16_t)pl.delay - (int16_t)r->startDelay;

                liveRec_writeStep(track, r->step, r->note, def, r->vel,
                                  r->startDelay, r->index,
                                  (uint8_t)((f < 1) ? 1 : ((f > 100) ? 100 : f)),
                                  r->rhythm, seq_fillActive);
            } else {
                liveRec_writeStep(track, pl.step, r->note, def, r->vel, 0u,
                                  r->index,
                                  (uint8_t)((pl.delay < 1u) ? 1u : pl.delay),
                                  r->rhythm, seq_fillActive);
            }
        }
    }
    seq_setLiveHold(track, 0u);
    r->flags = 0u;
}

/*
 * End every track's open roll (S084 P4).
 *
 * What: liveRec_endRoll() for tracks 0..6. Why: a playhead break or a take
 * boundary ends all open rolls at once. Inputs: writeEnd (0 at both
 * callers: no end write). Outputs: as liveRec_endRoll(). Accessors:
 * liveRec_syncPosition(), liveRec_newTake().
 * S106 P4: also every open hold (R4), with no write.
 */
static void liveRec_endAllRolls(uint8_t writeEnd)
{
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++) {
        liveRec_endRoll(t, writeEnd);
        /* S106 P4 R4: a take boundary or a playhead break also ends an open
         * hold, with no write (Q15); a start already written sus holds in
         * playback until a plan §4.3 event ends it. */
        if ((liveRec_roll[t].flags & LIVEREC_HOLD) != 0u)
            liveRec_roll[t].flags = 0u;
    }
}

/*
 * The hold release's decision: input and output (S106 P4; plan §4.7, §5.7).
 *
 * liveRec_holdIn_t   the hold at its last key-up: the track length (1..128),
 *                    whether quantise is on, the slot's LIVEREC_HOLD_* flags,
 *                    whether the placed duration from the first note to the
 *                    release is longer than one step interval (Q7), the first
 *                    and latest notes' placed steps and delays, the release's
 *                    final step and delay (from liveRec_holdRelPos(): delay
 *                    1..100), and whether that step holds a trigger (R3c).
 * liveRec_holdOut_t  up to three Pattern writes; each slot names a step, an
 *                    rlt value and a len, LIVEREC_HOLD_KEEP meaning "do not
 *                    write": [0] the first note's step (R1's sus or its revert,
 *                    R3a's len), [1] the latest note's step (R3b's leg/plain and
 *                    len), [2] the rel step (R3c).
 * Stack only (11 B + 9 B on the release path).
 */
#define LIVEREC_HOLD_KEEP 0xFFu
typedef struct {
    uint8_t len;
    uint8_t quant;
    uint8_t flags;
    uint8_t longHold;
    uint8_t startStep;
    uint8_t startDelay;
    uint8_t latestStep;
    uint8_t latestDelay;
    uint8_t relStep;
    uint8_t relDelay;
    uint8_t relActive;
} liveRec_holdIn_t;

typedef struct {
    uint8_t step[3];
    uint8_t roll[3];
    uint8_t fill[3];
} liveRec_holdOut_t;

/*
 * Where a hold's release lands (S106 P4; Q23, plan §4.7 R3c).
 *
 * What:       two rules on the release's placed position, in this order:
 *             (1) with quantise on, a release placed in its own note's step
 *                 (the hold's latest note: the first while there is one) goes
 *                 to the start of the next step in forward order, (latest + 1)
 *                 mod length (SD7): a quantised note always lasts at least one
 *                 step (Q23);
 *             (2) a release at a step's start (delay 0) is the end of the step
 *                 before: that step at delay 100.
 *             After (1) and (2), a release in the latest note's step means "the
 *             note keeps its step": R3a/R3b then write no len under quantise.
 * Why:        the rel window and a len are measured inside one step (1..100);
 *             a delay-0 release written on its own step would release a step
 *             too late, and under quantise a release can round onto its own
 *             note (Q23).
 * Inputs:     len (track length; 0 treated as 1), quant, latestStep;
 *             *step / *delay: the placement (pl.step, pl.delay 0..99).
 * Outputs:    *step / *delay, delay 1..100.
 * Context:    pure (host test liverec_hold).
 * Affiliates: liveRec_holdDecide(), liveRec_gestureRelease().
 */
static void liveRec_holdRelPos(uint8_t len, uint8_t quant, uint8_t latestStep,
                               uint8_t *step, uint8_t *delay)
{
    uint8_t s = *step;
    uint8_t d = *delay;

    if (len == 0u)
        len = 1u;
    if (quant && s == latestStep) {
        s = (uint8_t)((latestStep + 1u) % len);
        d = 0u;
    }
    if (d == 0u) {
        s = (uint8_t)((s + len - 1u) % len);
        d = 100u;
    }
    *step = s;
    *delay = d;
}

/* A len from a span in hundredths of a step: 1..100 (S106 P4). */
static uint8_t liveRec_holdLen(int16_t span)
{
    return (uint8_t)((span < 1) ? 1 : ((span > 100) ? 100 : span));
}

/*
 * Decide a hold's writes at its release (S106 P4; plan §4.7 R1, R3a-R3c).
 *
 * What:       from the hold and its final release position:
 *             R1  the first note's step: sus if the hold is longer than one
 *                 step and sus was not yet written; back to plain (rlt 0) if
 *                 sus was written early (the time test) but the placed duration
 *                 is no more than one step (quantise rounded it back). Skipped
 *                 when a later note was placed on the first note's step: that
 *                 step then holds the later note's sus/s-l.
 *             R3a one note, no longer than a step: quantise off, the step's len
 *                 = the held span in hundredths (1..99; 100 writes nothing),
 *                 so playback ends where the key did (Q24); quantise on,
 *                 nothing (the note plays one step, Q23).
 *             R3b more than one note, release in the latest note's step: s-l
 *                 becomes leg, sus becomes plain; quantise off, len = the
 *                 release delay minus the latest note's delay (1..100);
 *                 quantise on, no len. No rel.
 *             R3c otherwise: rel on the release step with len = its delay
 *                 (1..100), unless that step holds a trigger (that trigger
 *                 already ends the hold, plan §4.3).
 *             Non-Colloid tracks never have LIVEREC_HOLD_SL (the sounding test
 *             is Colloid-only), so their R3b writes plain: leg and s-l are
 *             never recorded on them (Q11).
 * Why:        one pure function holds every rule, so the host test covers them
 *             (L14); the caller only places the release and applies the writes.
 * Inputs:     *in (see liveRec_holdIn_t).
 * Outputs:    *out, unused slots LIVEREC_HOLD_KEEP.
 * Context:    pure (host test liverec_hold).
 * Affiliates: liveRec_holdRelPos(), liveRec_gestureRelease(), SEQ_ROLL_*.
 */
static void liveRec_holdDecide(const liveRec_holdIn_t *in,
                               liveRec_holdOut_t *out)
{
    const uint8_t multi = (uint8_t)((in->flags & LIVEREC_HOLD_MULTI) != 0u);
    const uint8_t sameStep = (uint8_t)(multi && in->latestStep == in->startStep);
    const uint8_t len = (uint8_t)(in->len ? in->len : 1u);
    uint8_t fill;

    memset(out, LIVEREC_HOLD_KEEP, sizeof(*out));
    if (!sameStep) {
        if (in->longHold && (in->flags & LIVEREC_HOLD_SUS) == 0u) {
            out->step[0] = in->startStep;
            out->roll[0] = SEQ_ROLL_SUS;
        } else if (!in->longHold && (in->flags & LIVEREC_HOLD_SUS) != 0u) {
            out->step[0] = in->startStep;
            out->roll[0] = 0u;
        }
    }
    if (!multi && !in->longHold) {
        if (!in->quant) {
            const uint8_t steps = (uint8_t)((in->relStep + len - in->startStep) % len);

            fill = liveRec_holdLen((int16_t)((int16_t)steps * 100 +
                                             (int16_t)in->relDelay -
                                             (int16_t)in->startDelay));
            if (fill < 100u) {
                out->step[0] = in->startStep;
                out->fill[0] = fill;
            }
        }
        return;
    }
    if (multi && in->relStep == in->latestStep) {
        out->step[1] = in->latestStep;
        out->roll[1] = (in->flags & LIVEREC_HOLD_SL) ? SEQ_ROLL_LEG : 0u;
        if (!in->quant) {
            fill = liveRec_holdLen((int16_t)((int16_t)in->relDelay -
                                             (int16_t)in->latestDelay));
            if (fill < 100u)
                out->fill[1] = fill;
        }
        return;
    }
    if (!in->relActive) {
        out->step[2] = in->relStep;
        out->roll[2] = SEQ_ROLL_REL;
        out->fill[2] = in->relDelay;
    }
}

/*
 * Place a live gesture event: a hit or a release (S081 §8.3, S083 Q6; S106
 * P4).
 *
 * What:       captures the track's live time (seq_captureTrackTime()),
 *             applies the arrival-time correction (the event's age, at most
 *             one step interval), quantises by the quantise setting (1/8..1/64
 *             on the master grid, trk to the track's own steps, off exact) and
 *             places the result on the track's step grid
 *             (seq_placeFromSnapshot()). The body is the former inline block of
 *             liveRec_triggerIn(), with t->age_us as the ageUs argument.
 * Why:        S106 P4 places a hold's release exactly like a hit (Q8, Q23), so
 *             the hit and the release share one placement. The held-roll end
 *             keeps its own exact placement (liveRec_endRoll()).
 * Inputs:     track, ageUs (0 = now).
 * Outputs:    *snap (the capture), *deltaQ8 (the placed offset from the
 *             captured tick before a trk snap; pl->snapQ8 adds the snap), *pl.
 *             Returns 0 when the track has not started (the caller drops).
 * Context:    foreground (LiveRecord).
 * Affiliates: liveRec_triggerIn(), liveRec_gestureRelease(),
 *             seq_quantiseTick(), seq_placeFromSnapshot().
 */
static uint8_t liveRec_placeCapture(uint8_t track, uint16_t ageUs,
                                    seq_track_time_t *snap, int32_t *deltaQ8,
                                    seq_place_t *pl)
{
    uint8_t frac8;
    uint8_t snapToStep = 0u;

    seq_captureTrackTime(track, snap);
    frac8 = liveRec_frac8(snap);

    /*
     * Arrival-time correction (S083 Q6).
     *
     * What: posQ8 is the hit's position relative to the captured tick in
     * Q8 ticks: the sub-tick fraction now, minus the hit's age (ageUs
     * converted with the current tick period). The shift is limited to one
     * step interval of the track, so a placement never reaches further back
     * than the step before the current one (seq_placeFromSnapshot()'s rel
     * range). Why: a MIDI note waits in a buffer while the foreground
     * renders; placed at processing time it lands late and can quantise to
     * the next step. Panel and repeat hits have age 0 and are unchanged.
     * Inputs: snap->periodUs (tick period), snap->interval (step, Q8 ticks).
     * Output: posQ8 (signed), used by every quantise mode below.
     * Affiliates: MidiNotes (age), seq_quantiseTick(), seq_placeFromSnapshot().
     */
    {
        int32_t ageQ8 = 0;
        int32_t posQ8;
        int32_t whole;

        if (ageUs != 0u && snap->periodUs != 0u) {
            ageQ8 = (int32_t)(((uint32_t)ageUs * 256u) / snap->periodUs);
            if (ageQ8 > (int32_t)snap->interval)
                ageQ8 = (int32_t)snap->interval;
        }
        posQ8 = (int32_t)frac8 - ageQ8;
        whole = (posQ8 >= 0) ? (posQ8 >> 8) : -((-posQ8 + 255) >> 8);

        /* Quantise: master grid for 1/8..1/64, own steps for trk, none for off. */
        switch (seq_getQuantisation()) {
        case QUANT_TRACK:
            *deltaQ8 = posQ8;
            snapToStep = 1u;
            break;
        case QUANT_8:
        case QUANT_16:
        case QUANT_32:
        case QUANT_64: {
            uint32_t tick = ((int32_t)snap->elapsedTick + whole >= 0)
                ? (uint32_t)((int32_t)snap->elapsedTick + whole) : 0u;
            uint8_t f = (uint8_t)(posQ8 - whole * 256);
            uint32_t q = seq_quantiseTick(tick, f);

            *deltaQ8 = (int32_t)(((int32_t)q - (int32_t)snap->elapsedTick) * 256);
            break; }
        default:
            *deltaQ8 = posQ8;
            break;
        }
    }
    return seq_placeFromSnapshot(track, snap, *deltaQ8, snapToStep, pl);
}

/*
 * Does this hit open or continue a sustain-mode hold? (S106 P4; plan §4.7
 * "Applies when".)
 *
 * What:       a single or a flam main of a sustain-mode key (keyFlags NOTE or
 *             OVERLAY) on a track whose sustain mode is on in the recording
 *             Scene. liveRec_triggerIn() has already required LATCH/OVERDUB,
 *             the transport running and the track playing that Scene.
 * Affiliates: pat_trackSustain(), liveRec_holdNote(), liveRec_holdStart().
 */
static uint8_t liveRec_holdEligible(uint8_t track, const liveRec_trigger_t *t)
{
    return (uint8_t)((t->keyFlags & (LIVEREC_KEY_NOTE | LIVEREC_KEY_OVERLAY)) != 0u &&
                     (t->kind == LIVEREC_HIT_SINGLE ||
                      t->kind == LIVEREC_HIT_FLAM_MAIN) &&
                     pat_trackSustain(liveRec_target, track) != 0u);
}

/*
 * Open a hold at its first note's placement (S106 P4; plan §4.7 R1).
 *
 * What:       fills the track's slot (hold view, see LIVEREC_HOLD): the first
 *             and latest note are the placed hit; the first note's master tick
 *             is the capture tick plus the placed offset ((deltaQ8 + snapQ8)
 *             >> 8, floor), kept as 16 bits. The hit itself was written plain.
 * Inputs:     track, the capture, the placed offset and placement, overlay
 *             (1 = opened by an overlay gesture).
 * Context:    foreground. Accessors: liveRec_holdNote(), liveRec_triggerIn()
 *             (a flam main).
 */
static void liveRec_holdStart(uint8_t track, const seq_track_time_t *snap,
                              int32_t deltaQ8, const seq_place_t *pl,
                              uint8_t overlay)
{
    liveRec_roll_t *r = &liveRec_roll[track];
    const uint16_t tick = (uint16_t)(snap->elapsedTick +
        (uint32_t)((deltaQ8 + (int32_t)pl->snapQ8) >> 8));

    r->flags = (uint8_t)(LIVEREC_HOLD | (overlay ? LIVEREC_HOLD_OVERLAY : 0u));
    r->step = pl->step;
    r->startDelay = pl->delay;
    r->index = pl->step;
    r->rhythm = pl->delay;
    r->vel = (uint8_t)tick;
    r->hits = (uint8_t)(tick >> 8);
    r->note = 0u;
}

/*
 * Record a sustain-mode key's single (S106 P4; plan §4.7 R1, R2).
 *
 * What:       with a note-mode hold open on the track (another note-mode key
 *             of the track is down), the note is R2: written at its placement
 *             with rlt s-l when the slot's Colloid note still sounded at the
 *             note-on (LIVEREC_KEY_SOUNDING), else sus; the hold's latest note
 *             moves to it. Otherwise it is R1: written plain, as any hit, and
 *             it opens the hold. A hold of the other source is ended first,
 *             with no write (it cannot normally be open: R5 ends a hold when an
 *             overlay gesture starts, and the overlay owns every note-on while
 *             it is active). On a slot holding a roll the note is written plain
 *             and opens nothing, as before S106 P4.
 * Why:        the first note stays plain until the hold proves longer than a
 *             step (the time test, or the release); a later note of the same
 *             hold is itself held (sus) or legato and held (s-l), so the hold
 *             continues through it.
 * Inputs:     track, the capture, the placed offset and placement, the hit,
 *             setFil.
 * Outputs:    one Pattern write (liveRec_commitHit(), with its echo mark or
 *             pending-trigger cancel); the slot.
 * Context:    foreground. Accessor: liveRec_triggerIn().
 */
/*
 * The rlt value of an overlapping note in a hold (S106 P4 R2; S106 P7 V6).
 * Inputs: track (for the type flag of the recorded Scene), the key flags.
 * Output: SEQ_ROLL_SL for a sounding Colloid note or a type that asks for
 * legato input (GEN_F_LEGATO_INPUT), else SEQ_ROLL_SUS.
 */
static uint8_t liveRec_holdValue(uint8_t track, uint8_t keyFlags)
{
    return (uint8_t)(((keyFlags & LIVEREC_KEY_SOUNDING) != 0u ||
                      (gen_typeFlags(liveRec_target, track) &
                       GEN_F_LEGATO_INPUT) != 0u)
                     ? SEQ_ROLL_SL : SEQ_ROLL_SUS);
}

static void liveRec_holdNote(uint8_t track, const seq_track_time_t *snap,
                             int32_t deltaQ8, const seq_place_t *pl,
                             const liveRec_trigger_t *t, uint8_t setFil)
{
    liveRec_roll_t *r = &liveRec_roll[track];
    const uint8_t overlay = (uint8_t)((t->keyFlags & LIVEREC_KEY_OVERLAY) != 0u);

    if ((r->flags & LIVEREC_ROLL_HELD) != 0u) {
        (void)liveRec_commitHit(track, pl, t->note, t->note_is_default,
                                t->velocity, 0u, 0u, setFil, t);
        return;
    }
    if ((r->flags & LIVEREC_HOLD) != 0u && !overlay &&
        (r->flags & LIVEREC_HOLD_OVERLAY) == 0u) {
        /*
         * S106 P7 (V6, P6 B4 (c), PQ9): on a track whose type asks for
         * legato input (GEN_F_LEGATO_INPUT) an overlapping note records s-l
         * on every instrument, so the generator keeps its sequence position
         * whatever the instrument; elsewhere s-l only over a sounding Colloid
         * note (Q11). A non-Colloid still plays s-l as a plain step. The flag
         * is read for the Scene being recorded.
         */
        const uint8_t v = liveRec_holdValue(track, t->keyFlags);
        const uint8_t sl = (uint8_t)(v == SEQ_ROLL_SL);

        if (liveRec_commitHit(track, pl, t->note, t->note_is_default,
                              t->velocity, v, 0u, setFil, t)) {
            r->index = pl->step;
            r->rhythm = pl->delay;
            r->flags = (uint8_t)((r->flags & (uint8_t)~LIVEREC_HOLD_SL) |
                                 LIVEREC_HOLD_MULTI |
                                 (sl ? LIVEREC_HOLD_SL : 0u));
        }
        return;
    }
    r->flags = 0u;   /* another source's hold ends with no write */
    if (liveRec_commitHit(track, pl, t->note, t->note_is_default,
                          t->velocity, 0u, 0u, setFil, t))
        liveRec_holdStart(track, snap, deltaQ8, pl, overlay);
}

/*
 * Capture one live hit and record it (S081 §8, P1B items 5/11/17).
 *
 * What: gates (LATCH/OVERDUB, running, P(track) == T, same instrument type in
 * A and T); captures the track's live state with
 * the µs time; derives the sub-tick fraction; quantises on the master grid
 * (1/8..1/64) or snaps to the track's own steps (trk); places the hit with
 * seq_placeFromSnapshot() (live cursor, nominal step grid, run-mode next
 * step; shuffle applies only at playback); then records it by kind
 * (single, flam, roll). Why: placement
 * must follow the track that is playing, not its canonical master-clock
 * position; the type check keeps an Instrument trigger from being recorded
 * into a Scene whose slot holds a different instrument (plan §7). Inputs:
 * liveRec_trigger_t. Outputs: Pattern writes, echo marks, live hold, LED.
 * Accessors: buttonHandler overlay (E-2), midiNotes_handle() (S083).
 * Affiliates: seq_captureTrackTime(), seq_quantiseTick(),
 * seq_placeFromSnapshot(), liveRec_commitHit(), liveRec_placeFlam().
 * S106 P4: the placement is liveRec_placeCapture() (shared with the hold
 * release); an overlay gesture's hit ends an open hold (R5); in sustain mode a
 * key's single opens or continues a hold (liveRec_holdNote(), R1/R2) and an
 * overlay flam's main opens one (liveRec_holdStart()).
 */
void liveRec_triggerIn(const liveRec_trigger_t *t)
{
    seq_track_time_t snap;
    seq_place_t pl;
    uint8_t track;
    int32_t deltaQ8;
    uint8_t setFil;

    if (!t || t->track >= NUM_TRACKS)
        return;
    track = t->track;
    if (liveRec_modeState != LIVEREC_MODE_LATCH &&
        liveRec_modeState != LIVEREC_MODE_OVERDUB)
        return;
    if (!seq_isRunning())
        return;
    if (seq_getTrackPlayedScene(track) != liveRec_target)
        return;                       /* S081 §7 ownership */

    /* Slot-type check when recording into a per-track Scene T != A (item 11). */
    if (liveRec_target != scene_getActiveIndex()) {
        uint8_t slot = (uint8_t)((track >= INSTRUMENT_SLOT_COUNT)
                                 ? (INSTRUMENT_SLOT_COUNT - 1u) : track);
        const kit_instrument_slot_t *slot_a =
            scene_instrumentSlotConst(scene_getActiveIndex(), slot);
        const kit_instrument_slot_t *slot_t =
            scene_instrumentSlotConst(liveRec_target, slot);

        if (slot_a && slot_t && slot_a->type != slot_t->type) {
            liveRec_drop(2u, track, 0u);
            return;
        }
    }

    setFil = seq_fillActive;
    /* S106 P4: the shared placement (the hold release uses it too). */
    if (!liveRec_placeCapture(track, t->age_us, &snap, &deltaQ8, &pl)) {
        liveRec_drop(2u, track, 0u);
        return;
    }

    /*
     * R5 (S106 P4; plan §4.7, decided Q22): an overlay gesture ends an open
     * hold.
     *
     * What: an overlay gesture's held hit (a single or a flam main: keyFlags
     * LIVEREC_KEY_OVERLAY) or any roll hit (ROLL_START, or a ROLL_HIT, which
     * on a slot holding a hold always opens a span) ends the track's hold with
     * no write. Why: the gesture's own first hit already ends the hold in
     * playback (a new first trigger, Q5), so no rel is needed, and the slot is
     * then free for the roll's span or the new gesture's own hold. Covers a
     * MIDI hold when the overlay is switched on, a held overlay single
     * replaced by a new gesture, and a held single that BAR/CC2 turns into a
     * roll.
     */
    if ((liveRec_roll[track].flags & LIVEREC_HOLD) != 0u &&
        ((t->keyFlags & LIVEREC_KEY_OVERLAY) != 0u ||
         t->kind == LIVEREC_HIT_ROLL_START || t->kind == LIVEREC_HIT_ROLL_HIT))
        liveRec_roll[track].flags = 0u;

    /* S096 P3: automation-only events (a paraphonic later key, a release, a
     * Learn delta) place like a hit and write its autos; no trigger. */
    if (t->kind == LIVEREC_HIT_AUTO) {
        liveRec_writeHitAutomation(track, pl.step, t);
        return;
    }

    /*
     * Held rolls: every one is a span, per track (S081 §8.8; S084 P4,
     * user Q7).
     *
     * What: a ROLL_HIT on a track with an open roll only counts (the span
     * writer covers its steps). A ROLL_START, or a ROLL_HIT on a track with
     * no open roll (REC armed mid-roll, a new take, or a single/flam ->
     * roll switch), opens the track's roll at this hit: the step is placed
     * and quantised like any hit and written with the rate, fill 100 and
     * the rhythm; the track is live-held so its stored triggers stay silent
     * while held. A start on a track that already holds a roll first ends
     * that roll here. A hit without a rate (roll 0) is a plain single.
     * Why: S081 recorded a roll slower than the track's step as single
     * hits, each quantised on its own, so the split depended on the step
     * scale and a triplet roll under `qnt` lost its rate (S084 P0 F6); the
     * user decided every held roll is a span (Q7, 2026-10-24: "yes, if the
     * button or MIDI input note is held"). The pending-index state of the
     * S081 rate switch is gone: each ROLL_HIT carries the held rate. Flams
     * keep F-L (recorded hit by hit).
     * Inputs: t (kind, roll, rhythm, note, velocity, note_is_default), the
     * placement pl, setFil. Outputs: liveRec_roll[track], the start-step
     * write, live hold. Affiliates: liveRec_endRoll(), liveRec_drainRing()
     * (spans), liveRec_commitHit().
     */
    if (t->kind == LIVEREC_HIT_ROLL_START || t->kind == LIVEREC_HIT_ROLL_HIT) {
        liveRec_roll_t *r = &liveRec_roll[track];

        if (t->kind == LIVEREC_HIT_ROLL_HIT &&
            (r->flags & LIVEREC_ROLL_HELD) != 0u) {
            if (r->hits < 0xFFu)
                r->hits++;            /* spanned: no per-hit write */
            return;
        }
        if (t->roll == 0u) {
            (void)liveRec_commitHit(track, &pl, t->note, t->note_is_default,
                                    t->velocity, 0u, 0u, setFil, t);
            return;
        }
        if ((r->flags & LIVEREC_ROLL_HELD) != 0u)
            liveRec_endRoll(track, 1u);   /* a new start ends the old roll */
        liveRec_syncRing();
        seq_setLiveHold(track, 1u);
        r->flags = (uint8_t)(LIVEREC_ROLL_HELD |
                   ((pl.rel <= 0) ? LIVEREC_ROLL_SPAN : 0u) |
                   (t->note_is_default ? LIVEREC_ROLL_NOTE_DEF : 0u));
        r->step = pl.step;
        r->startDelay = pl.delay;
        r->index = t->roll;
        r->rhythm = t->rhythm;
        r->note = t->note;
        r->vel = t->velocity;
        r->hits = 0u;
        (void)liveRec_commitHit(track, &pl, t->note, t->note_is_default,
                                t->velocity, t->roll, t->rhythm, setFil, t);
        return;
    }
    if (t->kind == LIVEREC_HIT_FLAM_GRACE) {
        liveRec_graceDeltaQ8 = deltaQ8;
        liveRec_graceTick = snap.elapsedTick;
        liveRec_graceVel = t->velocity;
        liveRec_graceValid = 1u;
        return;
    }
    if (t->kind == LIVEREC_HIT_FLAM_MAIN) {
        liveRec_placeFlam(track, &snap, &pl, deltaQ8, t, setFil);
        /* S106 P4 R1: an overlay flam's main hit opens a sustain-mode hold
         * (its grace stays plain, Q10). */
        if (liveRec_holdEligible(track, t))
            liveRec_holdStart(track, &snap, deltaQ8, &pl, 1u);
        return;
    }
    /* S106 P4: a sustain-mode key's single (R1, R2). */
    if (liveRec_holdEligible(track, t)) {
        liveRec_holdNote(track, &snap, deltaQ8, &pl, t, setFil);
        return;
    }
    (void)liveRec_commitHit(track, &pl, t->note, t->note_is_default,
                            t->velocity, 0u, 0u, setFil, t);
}

/*
 * Overlay change while a roll gesture is held (S081 §8.8 F-C, R19; S084 P4
 * per track, every roll a span).
 *
 * What: rollIndex 0 (the overlay became single/flam or off) ends this
 * track's recorded roll at this point. Any other rate: an open roll takes
 * the new rate and rhythm from the step containing the switch (the span
 * writer and the end write use them; F-C). With no open roll nothing is
 * stored: the next ROLL_HIT carries the rate and opens the span
 * (liveRec_triggerIn()).
 * Why: S081 re-classified slow and fast rates here and kept a pending index
 * in a single shared slot; with spans for every rate (Q7) and per-track
 * slots (F5) only the rate and rhythm are left to update. In playback the
 * rate change is a different roll, so the switch step restarts the roll at
 * its boundary (F-R). Inputs: track, step-roll index 0..9, rhythm byte.
 * Outputs: liveRec_roll[track]. Accessors:
 * buttonHandler_overlayReconfigure(). Affiliates: liveRec_endRoll(),
 * liveRec_drainRing().
 */
void liveRec_rollRateChange(uint8_t track, uint8_t rollIndex, uint8_t rhythm)
{
    liveRec_roll_t *r;

    if (track >= NUM_TRACKS)
        return;
    r = &liveRec_roll[track];
    if (rollIndex == 0u) {
        liveRec_endRoll(track, 1u);
        return;
    }
    if ((r->flags & LIVEREC_ROLL_HELD) != 0u) {
        r->index = rollIndex;
        r->rhythm = rhythm;
    }
}

/*
 * A held gesture was released (S084 P4 rolls; S106 P4 holds; plan §4.7 R3,
 * §5.7, Q22).
 *
 * What: source LIVEREC_KEY_OVERLAY (an overlay gesture's end, the overlay
 * switched off, a gesture replacing a held roll) ends the track's held roll
 * with its end write (liveRec_endRoll(), unchanged) or an overlay-opened hold.
 * Source LIVEREC_KEY_NOTE (a note-mode track's last key-up,
 * midiNoteMode_noteOff()) ends a note-mode hold. A hold of the other source, or
 * no hold, is left alone. For a hold, while recording (LATCH/OVERDUB, running,
 * the track still on the recording Scene):
 *   1. the release is placed like a hit (liveRec_placeCapture(): arrival age,
 *      the quantise setting; Q8);
 *   2. "longer than one step" is the placed duration from the first note, in
 *      16-bit master ticks (Q7);
 *   3. liveRec_holdRelPos() applies Q23 and the delay-0 rule;
 *   4. the trigger bit of the final release step is read (R3c);
 *   5. liveRec_holdDecide() returns the writes, applied with
 *      patSvc_setStepRoll() / patSvc_setStepFill() on the recording target
 *      (both keep the trigger bit and every other special).
 * The slot is then free. When not recording, the hold ends with no write (as
 * R4). Why: plan R1, R3a-R3c; one entry for both sources, so a key-up of one
 * never ends the other's gesture (Q22).
 * Inputs: track, source, ageUs (the note-off's arrival age; 0 for panel,
 * overlay and chromatic releases). Outputs: up to three queued Pattern writes,
 * the slot. Context: foreground. Accessors: liveRec_rollRelease() (the overlay
 * in buttonHandler: _EndTrack(), _Reconfigure() off, _Start() replacing a
 * roll), midiNoteMode_noteOff(). Affiliates: liveRec_holdRelPos(),
 * liveRec_holdDecide(), liveRec_endRoll().
 */
void liveRec_gestureRelease(uint8_t track, uint8_t source, uint16_t ageUs)
{
    liveRec_roll_t *r;
    seq_track_time_t snap;
    seq_place_t pl;
    int32_t deltaQ8;
    liveRec_holdIn_t in;
    liveRec_holdOut_t out;
    uint16_t relTick;
    uint8_t k;

    if (track >= NUM_TRACKS)
        return;
    r = &liveRec_roll[track];
    if (source == LIVEREC_KEY_OVERLAY && (r->flags & LIVEREC_ROLL_HELD) != 0u) {
        liveRec_endRoll(track, 1u);
        return;
    }
    if ((r->flags & LIVEREC_HOLD) == 0u ||
        (uint8_t)((r->flags & LIVEREC_HOLD_OVERLAY) != 0u) !=
            (uint8_t)(source == LIVEREC_KEY_OVERLAY))
        return;
    if ((liveRec_modeState != LIVEREC_MODE_LATCH &&
         liveRec_modeState != LIVEREC_MODE_OVERDUB) || !seq_isRunning() ||
        seq_getTrackPlayedScene(track) != liveRec_target) {
        r->flags = 0u;
        return;
    }
    liveRec_syncRing();
    if ((r->flags & LIVEREC_HOLD) == 0u)
        return;                     /* a playhead break ended it (R4) */
    if (!liveRec_placeCapture(track, ageUs, &snap, &deltaQ8, &pl)) {
        r->flags = 0u;
        liveRec_drop(2u, track, 0u);
        return;
    }
    relTick = (uint16_t)(snap.elapsedTick +
        (uint32_t)((deltaQ8 + (int32_t)pl.snapQ8) >> 8));
    in.len = (uint8_t)(snap.length ? snap.length : 1u);
    in.quant = (uint8_t)(seq_getQuantisation() != NO_QUANTISATION);
    in.flags = r->flags;
    in.longHold = (uint8_t)((uint32_t)(uint16_t)(relTick - liveRec_holdTick(r)) * 256u >
                            (uint32_t)snap.interval);
    in.startStep = r->step;
    in.startDelay = r->startDelay;
    in.latestStep = r->index;
    in.latestDelay = r->rhythm;
    in.relStep = pl.step;
    in.relDelay = pl.delay;
    liveRec_holdRelPos(in.len, in.quant, in.latestStep, &in.relStep, &in.relDelay);
    in.relActive = pat_isStepActive(track, in.relStep, liveRec_target);
    liveRec_holdDecide(&in, &out);
    for (k = 0u; k < 3u; k++) {
        if (out.step[k] == LIVEREC_HOLD_KEEP)
            continue;
        if (out.roll[k] != LIVEREC_HOLD_KEEP)
            (void)patSvc_setStepRoll(liveRec_target, track, out.step[k], out.roll[k]);
        if (out.fill[k] != LIVEREC_HOLD_KEEP)
            (void)patSvc_setStepFill(liveRec_target, track, out.step[k], out.fill[k]);
    }
    r->flags = 0u;
}

/*
 * The overlay's gesture release (S084 P4; S106 P4): liveRec_gestureRelease()
 * with source LIVEREC_KEY_OVERLAY and age 0. For a held roll this is exactly
 * the former body (liveRec_endRoll(track, 1)); it now also ends an
 * overlay-opened hold. Accessors: buttonHandler_overlayEndTrack(),
 * _Reconfigure() (overlay off), _Start() (a new gesture replaces a held roll).
 */
void liveRec_rollRelease(uint8_t track)
{
    liveRec_gestureRelease(track, LIVEREC_KEY_OVERLAY, 0u);
}


/*
 * Mark an adjusted parameter for recording (S081 §9, P1B item 11).
 *
 * What: every recordable gesture (pots, encoder; MIDI CC later) marks its
 * target dirty, and in LATCH also latched, provided the target belongs to
 * the recording target Scene. Why: see liveRec_targetOwned(). The value is
 * not passed: the write reads the current menu value (callers commit the
 * edit first). Inputs: target ID, source. Outputs: liveRec_dirty/latch bits.
 * Accessors: menu_liveRecRecordCell(), midiParser_enterTaggedParameter().
 * Affiliates: liveRec_stepEnd(), liveRec_targetValue7().
 *
 * S081 P3 (G-1): a voice or FX Morph edit also captures its value
 * (liveRec_morphValue[]); its write uses that value, never one a global
 * Morph change has overwritten. The global Morph (mrp) itself never reaches
 * this function: it has no recording target.
 *
 * S081 P2 follow-up (LIVEREC_AUTOMATION_FIRST_CHANGE 1): the FIRST change of
 * a target in a step is written at once into the step rtk is playing (the
 * live step from seq_captureTrackTime(), after the ring is brought up to
 * date so the previous step's end has run); the dirty bit then marks the
 * step as having its value and further changes in the step are ignored for
 * it. With no step known (not writing, Pattern replacement pending, or no
 * ring entry for rtk since a start/break) the change waits as a dirty bit
 * and liveRec_writePendingFirst() writes it at the next step start. With 0
 * the step end writes the value held then (P1 rule).
 */
void liveRec_paramIn(uint16_t target9, uint8_t source)
{
    (void)source;
    if (target9 >= LIVEREC_TARGET_BITS)
        return;
    if (liveRec_modeState != LIVEREC_MODE_LATCH &&
        liveRec_modeState != LIVEREC_MODE_OVERDUB)
        return;
    if (!liveRec_targetOwned(target9)) {
        liveRec_drop(2u, liveRec_rtk, (uint8_t)(target9 & 0x7Fu));
        return;
    }
    /*
     * Capture an individual Morph edit (S081 P3 global Morph fix, G-1).
     *
     * What: for a voice or FX Morph target, store the value the user just
     * set (the caller committed it first), on every edit, before any early
     * return, so a change that waits for its write carries the latest
     * individual value. Why: the global Morph is never recorded; a later
     * global change must not leak into this target's write. Affiliates:
     * liveRec_morphValue[], liveRec_recordValue7().
     */
    {
        uint8_t m = liveRec_morphIndex(target9);

        if (m < LIVEREC_MORPH_TARGETS)
            liveRec_morphValue[m] = liveRec_targetValue7(target9);
    }
#if LIVEREC_AUTOMATION_FIRST_CHANGE
    {
        uint8_t bit = (uint8_t)(1u << (target9 & 7u));
        uint8_t stepKnown = 0u;

        if (liveRec_modeState == LIVEREC_MODE_LATCH)
            liveRec_latch[target9 >> 3] |= bit;
        /* Run any pending step ends first, so the dirty bit below belongs
         * to the step that is playing now. */
        if (liveRec_patternWriting() && !patSvc_replacePending()) {
            liveRec_syncRing();
            stepKnown = (uint8_t)((liveRec_prevFlags[liveRec_rtk] &
                                   LIVEREC_PREV_VALID) != 0u);
        }
        if (liveRec_dirty[target9 >> 3] & bit)
            return;                 /* this step already has its value */
        liveRec_dirty[target9 >> 3] |= bit;
        if (stepKnown) {
            seq_track_time_t now;

            seq_captureTrackTime(liveRec_rtk, &now);
            if (now.stepIndex >= 0)
                liveRec_writeCurrentValue((uint8_t)now.stepIndex, target9);
        }
    }
#else
    liveRec_dirty[target9 >> 3] |= (uint8_t)(1u << (target9 & 7u));
    if (liveRec_modeState == LIVEREC_MODE_LATCH)
        liveRec_latch[target9 >> 3] |= (uint8_t)(1u << (target9 & 7u));
#endif
}

/*
 * Record a value that is not the menu value (S096 P3; decided Q11).
 *
 * What: as liveRec_paramIn() with the first-change rule, but the value
 * written is `value7` as given (a MIDI Learn delta's effective value, base +
 * delta), not the stored menu value (which is the base). Only a step that is
 * playing can take it: with no step known the change is dropped (no captured
 * value can wait for the next step start; the stored base is not the played
 * value).
 * Inputs: target9 (a voice parameter target), value7. Output: 1 when the
 * value was written (or this step already has it), 0 otherwise.
 * Accessors: midiLearn_applySource() (delta rows, with live record writing).
 * Affiliates: liveRec_writeCurrentValue() (the same write rules),
 * seq_menuOverrideSet() (the caller sets the R12 override).
 */
uint8_t liveRec_paramValueIn(uint16_t target9, uint8_t value7)
{
    uint8_t bit;
    uint8_t stepKnown = 0u;

    if (target9 >= LIVEREC_TARGET_BITS)
        return 0u;
    if (liveRec_modeState != LIVEREC_MODE_LATCH &&
        liveRec_modeState != LIVEREC_MODE_OVERDUB)
        return 0u;
    if (!liveRec_targetOwned(target9)) {
        liveRec_drop(2u, liveRec_rtk, (uint8_t)(target9 & 0x7Fu));
        return 0u;
    }
    bit = (uint8_t)(1u << (target9 & 7u));
    if (liveRec_patternWriting() && !patSvc_replacePending()) {
        liveRec_syncRing();
        stepKnown = (uint8_t)((liveRec_prevFlags[liveRec_rtk] &
                               LIVEREC_PREV_VALID) != 0u);
    }
    if (liveRec_dirty[target9 >> 3] & bit)
        return 1u;                  /* this step already has its value */
    if (!stepKnown)
        return 0u;                  /* no step to write; not captured */
    liveRec_dirty[target9 >> 3] |= bit;
    {
        seq_track_time_t now;

        seq_captureTrackTime(liveRec_rtk, &now);
        if (now.stepIndex < 0)
            return 0u;
        if (!patSvc_writeStepAutomation(liveRec_target, liveRec_rtk,
                                        (uint8_t)now.stepIndex, target9, value7)) {
            liveRec_drop(4u, liveRec_rtk, (uint8_t)now.stepIndex);
            return 0u;
        }
        menu_automationTargetRecorded(liveRec_target, liveRec_rtk, target9);
        if (seq_fillActive)
            patSvc_setStepCondition(liveRec_target, liveRec_rtk,
                                    (uint8_t)now.stepIndex, 21u);
    }
    return 1u;
}

/*
 * Knob erase target mark (S081 §10.2, G-2; P1C item 2).
 *
 * What: adds the target to the erase bitmap (removed from rtk step by step)
 * and, for an Effect cell, its FX lane to the knob-erase lane mask. Both
 * stay until erase ends; SEQ/TRACK releases and MODE presses do not clear
 * them. Affiliates: menu_parseKnobDelta() (erase branch),
 * liveRec_pushEraseMasks().
 */
void liveRec_eraseParam(uint16_t target9, uint8_t fxLane)
{
    if (liveRec_modeState != LIVEREC_MODE_ERASE)
        return;
    if (target9 < LIVEREC_TARGET_BITS)
        liveRec_erase[target9 >> 3] |= (uint8_t)(1u << (target9 & 7u));
    if (fxLane < 16u) {
        liveRec_eraseKnobFxLanes |= (uint16_t)(1u << fxLane);
        liveRec_pushEraseMasks();
    }
}

/*
 * SEQ-hold live erase on the active track (S081 §10.2, F7, P1B item 9).
 *
 * What: while any SEQ button is held in VOICE/STEP mode during live erase,
 * the active track's triggers and specials are removed as the playhead
 * passes (TIM3 specials-erase mask); the step's condition is kept where
 * automation exists. The track is captured on the first press and released
 * when the last SEQ button is released, so a track change mid-hold cannot
 * strand a mask bit. Why: F7 names the active track; P1 used rtk, which
 * differs after an rtk override. Inputs: active track (from buttonHandler),
 * held flag. Outputs: liveRec_eraseSpecials, pushed masks. Accessors:
 * buttonHandler erase router (BH-1/BH-2). Affiliates:
 * liveRec_pushEraseMasks(), seq_setEraseMasks().
 */
void liveRec_eraseSeqHeld(uint8_t track, uint8_t held)
{
    if (liveRec_modeState != LIVEREC_MODE_ERASE)
        return;
    if (held) {
        if (liveRec_eraseSeqCount == 0u)
            liveRec_eraseSeqTrack = track;
        liveRec_eraseSeqCount++;
        liveRec_eraseSpecials |= (uint8_t)(1u << liveRec_eraseSeqTrack);
    } else if (liveRec_eraseSeqCount > 0u) {
        liveRec_eraseSeqCount--;
        if (liveRec_eraseSeqCount == 0u)
            liveRec_eraseSpecials &= (uint8_t)~(1u << liveRec_eraseSeqTrack);
    }
    liveRec_pushEraseMasks();
}

/*
 * FX-mode SEQ hold erase (S081 §10.2, P1C items 2/10).
 *
 * What: while any SEQ button is held in FX mode, every lock lane of each FX
 * step the FX playhead reaches is erased. Counted per held button; the
 * knob-erase lanes are separate and untouched. Why: P1B wrote 0 on any
 * release, ending the hold while another SEQ button was still down and
 * wiping knob-erase lanes. Accessors: buttonHandler erase router (BC-4,
 * BC-5). Affiliates: liveRec_pushEraseMasks().
 */
void liveRec_eraseFxSeqHeld(uint8_t held)
{
    if (liveRec_modeState != LIVEREC_MODE_ERASE)
        return;
    if (held)
        liveRec_eraseFxSeqCount++;
    else if (liveRec_eraseFxSeqCount > 0u)
        liveRec_eraseFxSeqCount--;
    liveRec_pushEraseMasks();
}

void liveRec_eraseTrackHeld(uint8_t track, uint8_t held)
{
    /* TRACK hold erase: the whole track, automation included (S081 §10.2). */
    if (liveRec_modeState != LIVEREC_MODE_ERASE || track >= NUM_TRACKS)
        return;
    if (held)
        liveRec_eraseFull |= (uint8_t)(1u << track);
    else
        liveRec_eraseFull &= (uint8_t)~(1u << track);
    liveRec_pushEraseMasks();
}

/*
 * Release every held erase gesture (S081 §10.1, P1B item 8, P1C 2/16).
 *
 * What: drops the SEQ-hold (count, specials), TRACK-hold (full) and FX
 * SEQ-hold (count) gestures at once. Erase mode, the knob-erase bitmap and
 * the knob-erase FX lanes are kept. Why: a mode change re-maps SEQ and
 * VOICE buttons, so their held gestures must stop. It is also the gesture
 * reset at erase end, so a button still held then cannot leave a count that
 * stretches the next erase session's SEQ hold.
 * Accessors: handleModeButtons(), liveRec_eraseEnd().
 * Affiliates: liveRec_pushEraseMasks().
 */
void liveRec_eraseReleaseHeld(void)
{
    liveRec_eraseSeqCount = 0u;
    liveRec_eraseFxSeqCount = 0u;
    liveRec_eraseSpecials = 0u;
    liveRec_eraseFull = 0u;
    liveRec_pushEraseMasks();
}
