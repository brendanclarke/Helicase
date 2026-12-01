/*
 * seq_rollclass.c - host laws RC-1 .. RC-9 for the rlt step values (S106 P4).
 *
 * What:       compiles the extracted firmware helpers (build/gen/rc_funcs.c:
 *             the hold-mask writers, seq_triggerVoiceEx(), seq_lenStart(),
 *             seq_relStart(), seq_firePlainStep(), seq_fireStepTrigger(),
 *             seq_stepNoTrigger()) and checks every rlt byte 0..255 through
 *             them:
 *               RC-1  a rate 1..9 calls seq_rollBegin() once and fires no
 *                     trigger, opens no window;
 *               RC-2  0 and 14..255 fire one resetting trigger with the length
 *                     window (fill 50 of 24 ticks) and clear a pre-set hold
 *                     bit; nothing reaches the roll engine;
 *               RC-3  the real class macros classify 0..255 exactly as the
 *                     plan's table (rates 1..9, holds {10,12}, legato
 *                     {11,12}, rel {13}, max 13);
 *               RC-4  sus: a HOLD-flagged trigger, no window, the hold bit set;
 *               RC-5  leg: a LEGATO-flagged trigger, the length window, the
 *                     hold bit cleared;
 *               RC-6  s-l: HOLD|LEGATO, no window, the hold bit set;
 *               RC-7  rel with a trigger: a plain trigger and the release
 *                     window (len 100 = a whole step; 200 treated as 100);
 *               RC-8  rel on an empty step opens the window and fires nothing;
 *                     every other value does nothing on an empty step;
 *               RC-9  the hold-mask writers: a reset-0 trigger keeps the bit,
 *                     seq_susHoldEnd() releases once, seq_susHoldReleaseAll()
 *                     releases each set track and restores PRIMASK.
 *               KH-1..KH-3  the key hold's eligibility, begin and end;
 *               KH-4  key ownership (S106 P5 revisions F1): a key trigger
 *                     owns the track; any other first trigger takes it away,
 *                     so the key-up then strips nothing and releases nothing;
 *                     a reset-0 trigger keeps it;
 *               KH-5  tracks 5 and 6 share slot 5: a first trigger of one
 *                     ends the other's ownership;
 *               KH-6  an overlay roll's first hit (SEQ_TRIG_KEY alone) is
 *                     enqueued with layers 0x20, owns the track, and its
 *                     key-up releases once; PRIMASK is restored.
 * Why:        a value 10..13 that reached seq_rollBegin() would be silent; the
 *             host law pins the dispatch, the flags, the windows and the hold
 *             mask that every reader uses. Two Makefile break builds make
 *             SEQ_ROLL_IS_RATE() the old `r > 0` (RC-2) and drop the sus
 *             hold-bit set (RC-4). S106 P5 revisions F1: a third break keeps
 *             ownership through a first trigger without SEQ_TRIG_KEY (KH-4).
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 *               LA-1..LA-7  S106 P9: the live arp's clock (the first note at
 *                     once with its nln window and a half-step guard; one note
 *                     per step stopped, exact with a fractional step; nothing
 *                     from the tick while running, the next note at once on a
 *                     stop; a step event's fire counts and restarts the clock;
 *                     the stopped nln window and the tail after End; a muted
 *                     track neither plays nor advances; Set and PRIMASK).
 * Accessors:  make -C tools/dsp_test seq_rollclass.
 * Affiliates: Core/Sequencer/sequencer.h (the class and flag macros),
 *             Core/Sequencer/sequencer.c (the extracted helpers).
 */
#include <stdint.h>
#include <stdio.h>

#include "rc_macros.h"
#include "rc_pd.h"
#include "rc_trig.h"
#include "rc_imt.h"

#define NUM_TRACKS 7u
uint16_t stepScale_ticksQ8(uint8_t cc);            /* Core/Sequencer/StepScale.c */
static uint32_t host_primask;
static uint32_t __get_PRIMASK(void) { return host_primask; }
static void __disable_irq(void) { host_primask = 1u; }
static void __set_PRIMASK(uint32_t p) { host_primask = p; }
static uint8_t  seq_effectiveTrackScale[NUM_TRACKS];
static uint16_t seq_lenWindow[NUM_TRACKS];
static uint8_t  seq_perTrackPattern[NUM_TRACKS];
static volatile uint8_t seq_susHoldMask;
static volatile uint8_t seq_keyOwnMask;   /* S106 P5 revisions F1 */
/* S106 P9 (LA laws): the live arp's storage, with sequencer.c's names and
 * widths (extract.py's --object reads only initialised arrays; the logic
 * under test - the tick, the fire and the API - is the extracted text), and
 * the transport and mute bytes the tick reads. */
static volatile uint8_t  seq_liveArpMask;
static volatile uint8_t  seq_liveArpNowMask;
static uint8_t           seq_liveArpTailMask;
static volatile uint8_t  seq_liveArpNote[NUM_TRACKS];
static volatile uint8_t  seq_liveArpVel[NUM_TRACKS];
static volatile uint8_t  seq_liveArpFill[NUM_TRACKS];
static uint32_t          seq_liveArpRem[NUM_TRACKS];   /* S106 P9: 32-bit */
static uint8_t           seq_liveArpGuard[NUM_TRACKS];
static volatile uint8_t  seq_liveArpFired[NUM_TRACKS];
/* S106 P9 Step Multiple (LA-8 .. LA-12): the repeat, the phase and the
 * step event's decision; the two helpers are extracted text (prototypes
 * here, as sequencer.c declares them ahead of their first use). */
static volatile uint8_t  seq_liveArpMul6[NUM_TRACKS];
static uint8_t           seq_liveArpPhase[NUM_TRACKS];
static uint8_t           seq_liveArpTim[NUM_TRACKS];
static uint32_t seq_liveArpInterval(uint8_t track);
static void seq_liveArpStepEvent(uint8_t track);
#include "rc_livearp.h"   /* SEQ_LIVE_ARP_* and seq_liveArpSixthTim[] */
static uint8_t seq_running;
static uint8_t seq_mutedTracks;
/* S106 P4 KH laws: the key hold's dependencies. */
static uint8_t host_sus[7];
static instrument_type_t host_engine[6];
static uint8_t host_strip;
static unsigned strip_calls;
static unsigned apply_calls;
static uint8_t apply_track;

/* recorders: kind D (drop), N (noteOn), O (noteOnNoReset), L (noteOnLayers,
 * with layers), M (MIDI TX), G (gate release, with brk), R (roll begin) */
enum { EV_D = 1, EV_N, EV_O, EV_L, EV_M, EV_G, EV_R };
static struct { uint8_t kind, track, a, b, c, d; } ev[32];
static unsigned evn;
void trigger_triggerVoice(uint8_t voiceNr, triggerMode onOff) { (void)voiceNr; (void)onOff; }
void voiceControl_noteOff(uint8_t voice)
{ if (evn < 32u) { ev[evn].kind = EV_D; ev[evn].track = voice; evn++; } }
void voiceControl_noteOn(uint8_t voice, uint8_t note, uint8_t vel)
{ if (evn < 32u) { ev[evn].kind = EV_N; ev[evn].track = voice; ev[evn].a = note; ev[evn].b = vel; evn++; } }
void voiceControl_noteOnNoReset(uint8_t voice, uint8_t note, uint8_t vel)
{ if (evn < 32u) { ev[evn].kind = EV_O; ev[evn].track = voice; ev[evn].a = note; ev[evn].b = vel; evn++; } }
void voiceControl_noteOnLayers(uint8_t voice, uint8_t note, uint8_t vel, uint8_t layers)
{ if (evn < 32u) { ev[evn].kind = EV_L; ev[evn].track = voice; ev[evn].a = note; ev[evn].b = vel; ev[evn].c = layers; evn++; } }
void midiOut_trackTrigger(uint8_t track, uint8_t scene, uint8_t note, uint8_t vel)
{ if (evn < 32u) { ev[evn].kind = EV_M; ev[evn].track = track; ev[evn].a = scene; ev[evn].b = note; ev[evn].c = vel; evn++; } }
void instrumentManager_requestGateRelease(uint8_t track, uint8_t brk)
{ if (evn < 32u) { ev[evn].kind = EV_G; ev[evn].track = track; ev[evn].a = brk; evn++; } }
static void seq_rollBegin(uint8_t track, const pat_step_specials_t *sp)
{
    /* the real seq_rollBegin() clears the plain-step window first */
    seq_lenWindow[track] = 0u;
    if (evn < 32u) { ev[evn].kind = EV_R; ev[evn].track = track; ev[evn].a = sp->roll; evn++; }
}
void seq_triggerVoiceEx(uint8_t voiceNr, uint8_t vol, uint8_t note,
                        uint8_t reset, uint8_t flags);
static uint8_t pat_trackSustain(uint8_t scene, uint8_t track)
{ (void)scene; return host_sus[track]; }
static uint8_t seq_getTrackPlayedScene(uint8_t t) { (void)t; return 0u; }
static instrument_type_t instrumentManager_runtimeEngine(uint8_t slot)
{ return host_engine[slot]; }
static uint8_t voiceControl_stripHold(uint8_t voice)
{ (void)voice; strip_calls++; return host_strip; }
static void instrumentManager_applyPendingRelease(uint8_t t)
{ apply_calls++; apply_track = t; }

#include "rc_funcs.c"

static unsigned failures;

static void fail(const char *law, const char *what, unsigned got, unsigned want)
{
    printf("FAIL %s: %s (got %u, want %u)\n", law, what, got, want);
    failures++;
}

static void prep(uint8_t holdBit)
{
    evn = 0u;
    seq_lenWindow[2] = 77u;
    seq_susHoldMask = (uint8_t)(holdBit ? 0x04u : 0u);
}

static int seq_is(uint8_t k0, uint8_t k1, uint8_t k2)
{
    return evn == 3u && ev[0].kind == k0 && ev[1].kind == k1 && ev[2].kind == k2;
}

int main(void)
{
    pat_step_specials_t sp;
    unsigned v;
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++)
        seq_effectiveTrackScale[t] = 76u;   /* 1/16: 24 ticks */
    sp.velocity = 90u;
    sp.note = 60u;
    sp.fill = 50u;

    for (v = 0u; v <= 255u; v++) {
        sp.roll = (uint8_t)v;
        prep(1u);
        seq_fireStepTrigger(2u, &sp);
        if (v >= 1u && v <= 9u) {
            /* RC-1 */
            if (evn != 1u || ev[0].kind != EV_R || ev[0].track != 2u ||
                ev[0].a != v)
                fail("RC-1", "a rate did not reach the roll engine once", evn, 1u);
            if (seq_lenWindow[2] != 0u)
                fail("RC-1", "a rate opened a length window", seq_lenWindow[2], 0u);
        } else if (v == 0u || v >= 14u) {
            /* RC-2 */
            if (!seq_is(EV_D, EV_N, EV_M) || ev[1].a != 60u || ev[1].b != 90u)
                fail("RC-2", "a plain value did not fire one trigger", evn, 3u);
            if (seq_lenWindow[2] != 12u)
                fail("RC-2", "fill 50 opened the wrong window", seq_lenWindow[2], 12u);
            if (seq_susHoldMask != 0u)
                fail("RC-2", "a plain trigger kept the hold bit", seq_susHoldMask, 0u);
        }
        if (v >= 1u && v <= 9u) {
            unsigned k;
            for (k = 0u; k < evn; k++)
                if (ev[k].kind == EV_R && !(v >= 1u && v <= 9u))
                    fail("RC-2", "a non-rate value reached the roll engine", v, 0u);
        }
    }

    /* RC-3: the real macros over the whole byte range. */
    for (v = 0u; v <= 255u; v++) {
        const uint8_t r = (uint8_t)v;
        if ((unsigned)SEQ_ROLL_IS_RATE(r) != ((v >= 1u && v <= 9u) ? 1u : 0u))
            fail("RC-3", "SEQ_ROLL_IS_RATE", v, 0u);
        if ((unsigned)SEQ_ROLL_HOLDS(r) != ((v == 10u || v == 12u) ? 1u : 0u))
            fail("RC-3", "SEQ_ROLL_HOLDS", v, 0u);
        if ((unsigned)SEQ_ROLL_LEGATO(r) != ((v == 11u || v == 12u) ? 1u : 0u))
            fail("RC-3", "SEQ_ROLL_LEGATO", v, 0u);
        if ((unsigned)SEQ_ROLL_IS_REL(r) != ((v == 13u) ? 1u : 0u))
            fail("RC-3", "SEQ_ROLL_IS_REL", v, 0u);
    }
    if (SEQ_ROLL_RATE_MAX != 9u || SEQ_ROLL_SUS != 10u || SEQ_ROLL_LEG != 11u ||
        SEQ_ROLL_SL != 12u || SEQ_ROLL_REL != 13u || SEQ_ROLL_VALUE_MAX != 13u)
        fail("RC-3", "the value constants", 0u, 0u);

    /* RC-4 sus */
    sp.roll = SEQ_ROLL_SUS; prep(1u); seq_fireStepTrigger(2u, &sp);
    if (!seq_is(EV_D, EV_L, EV_M) || ev[1].c != SEQ_TRIG_HOLD)
        fail("RC-4", "sus did not fire a HOLD trigger", ev[1].c, SEQ_TRIG_HOLD);
    if (seq_lenWindow[2] != 0u) fail("RC-4", "sus opened a window", seq_lenWindow[2], 0u);
    if (seq_susHoldMask != 0x04u) fail("RC-4", "sus did not set the hold bit", seq_susHoldMask, 0x04u);

    /* RC-5 leg */
    sp.roll = SEQ_ROLL_LEG; prep(1u); seq_fireStepTrigger(2u, &sp);
    if (!seq_is(EV_D, EV_L, EV_M) || ev[1].c != SEQ_TRIG_LEGATO)
        fail("RC-5", "leg did not fire a LEGATO trigger", ev[1].c, SEQ_TRIG_LEGATO);
    if (seq_lenWindow[2] != 12u) fail("RC-5", "leg opened the wrong window", seq_lenWindow[2], 12u);
    if (seq_susHoldMask != 0u) fail("RC-5", "leg kept the hold bit", seq_susHoldMask, 0u);

    /* RC-6 s-l */
    sp.roll = SEQ_ROLL_SL; prep(1u); seq_fireStepTrigger(2u, &sp);
    if (!seq_is(EV_D, EV_L, EV_M) || ev[1].c != (SEQ_TRIG_HOLD | SEQ_TRIG_LEGATO))
        fail("RC-6", "s-l did not fire HOLD|LEGATO", ev[1].c, SEQ_TRIG_HOLD | SEQ_TRIG_LEGATO);
    if (seq_lenWindow[2] != 0u) fail("RC-6", "s-l opened a window", seq_lenWindow[2], 0u);
    if (seq_susHoldMask != 0x04u) fail("RC-6", "s-l did not set the hold bit", seq_susHoldMask, 0x04u);

    /* RC-7 rel with a trigger: the release window */
    {
        static const struct { uint8_t fill, want; } rel[4] = {
            {100u, 24u}, {50u, 12u}, {0u, 1u}, {200u, 24u} };
        unsigned k;
        for (k = 0u; k < 4u; k++) {
            sp.roll = SEQ_ROLL_REL; sp.fill = rel[k].fill; prep(1u);
            seq_fireStepTrigger(2u, &sp);
            if (!seq_is(EV_D, EV_N, EV_M))
                fail("RC-7", "rel did not fire a plain trigger", evn, 3u);
            if (seq_lenWindow[2] != rel[k].want)
                fail("RC-7", "rel window", seq_lenWindow[2], rel[k].want);
            if (seq_susHoldMask != 0u)
                fail("RC-7", "rel kept the hold bit", seq_susHoldMask, 0u);
        }
        sp.fill = 50u;
    }

    /* RC-8 an empty step */
    sp.roll = SEQ_ROLL_REL; sp.fill = 100u; prep(1u); seq_stepNoTrigger(2u, &sp);
    if (evn != 0u) fail("RC-8", "an empty rel fired an event", evn, 0u);
    if (seq_lenWindow[2] != 24u) fail("RC-8", "an empty rel window", seq_lenWindow[2], 24u);
    sp.fill = 50u;
    for (v = 0u; v <= 255u; v++) {
        if (v == 13u) continue;
        sp.roll = (uint8_t)v; prep(1u); seq_stepNoTrigger(2u, &sp);
        if (evn != 0u) fail("RC-8", "an empty step fired an event", v, 0u);
        if (seq_lenWindow[2] != 77u)
            fail("RC-8", "an empty step changed the window", v, 77u);
    }

    /* RC-9 the hold-mask writers */
    prep(1u);
    seq_triggerVoiceEx(2u, 90u, 60u, 0u, 0u);
    if (!seq_is(EV_D, EV_O, EV_M)) fail("RC-9", "reset 0 did not enqueue NoReset", evn, 3u);
    if (seq_susHoldMask != 0x04u) fail("RC-9", "reset 0 cleared the hold bit", seq_susHoldMask, 0x04u);
    prep(1u);
    seq_susHoldEnd(2u);
    if (evn != 1u || ev[0].kind != EV_G || ev[0].track != 2u || ev[0].a != 0u)
        fail("RC-9", "seq_susHoldEnd did not release once", evn, 1u);
    if (seq_susHoldMask != 0u) fail("RC-9", "seq_susHoldEnd kept the bit", seq_susHoldMask, 0u);
    prep(0u);
    seq_susHoldEnd(2u);
    if (evn != 0u) fail("RC-9", "a clear hold released again", evn, 0u);
    evn = 0u;
    seq_susHoldMask = 0x41u;   /* bits 0 and 6 */
    host_primask = 0u;
    seq_susHoldReleaseAll();
    if (evn != 2u || ev[0].kind != EV_G || ev[0].track != 0u ||
        ev[1].kind != EV_G || ev[1].track != 6u)
        fail("RC-9", "seq_susHoldReleaseAll releases", evn, 2u);
    if (seq_susHoldMask != 0u) fail("RC-9", "releaseAll kept the mask", seq_susHoldMask, 0u);
    if (host_primask != 0u) fail("RC-9", "PRIMASK not restored", host_primask, 0u);

    /* KH-1: the key hold's eligibility. */
    memset(host_sus, 0, sizeof(host_sus));
    memset(host_engine, 0, sizeof(host_engine));
    host_engine[2] = INSTRUMENT_TYPE_COL; host_sus[2] = 1u;
    if (seq_keyHoldFlags(2u) != (SEQ_TRIG_HOLD | SEQ_TRIG_KEY))
        fail("KH-1", "a Colloid in sustain mode holds and owns",
             seq_keyHoldFlags(2u), SEQ_TRIG_HOLD | SEQ_TRIG_KEY);
    host_sus[2] = 0u;
    if (seq_keyHoldFlags(2u) != 0u)
        fail("KH-1", "a Colloid with sustain off", seq_keyHoldFlags(2u), 0u);
    host_engine[2] = INSTRUMENT_TYPE_TKT; host_sus[2] = 1u;
    if (seq_keyHoldFlags(2u) != 0u)
        fail("KH-1", "a Tetrakt never holds", seq_keyHoldFlags(2u), 0u);
    host_engine[2] = INSTRUMENT_TYPE_ALK;
    if (seq_keyHoldFlags(2u) != 0u)
        fail("KH-1", "an Alkaline never holds", seq_keyHoldFlags(2u), 0u);
    if (seq_keyHoldFlags(7u) != 0u)
        fail("KH-1", "track 7 is out of range", 1u, 0u);
    host_engine[5] = INSTRUMENT_TYPE_COL; host_sus[6] = 1u;
    if (seq_keyHoldFlags(6u) != (SEQ_TRIG_HOLD | SEQ_TRIG_KEY))
        fail("KH-1", "track 6 reads slot 5", seq_keyHoldFlags(6u),
             SEQ_TRIG_HOLD | SEQ_TRIG_KEY);

    /* KH-2: begin clears the window and applies a pending release. */
    seq_lenWindow[2] = 9u;
    apply_calls = 0u; apply_track = 0xFFu;
    seq_keyHoldBegin(2u);
    if (seq_lenWindow[2] != 0u)
        fail("KH-2", "begin kept the window", seq_lenWindow[2], 0u);
    if (apply_calls != 1u || apply_track != 2u)
        fail("KH-2", "begin did not apply the release", apply_calls, 1u);
    apply_calls = 0u;
    seq_keyHoldBegin(7u);
    if (apply_calls != 0u)
        fail("KH-2", "track 7 applied a release", apply_calls, 0u);

    /* KH-3: end strips a queued trigger, else requests the release (the key
     * gesture owns the track's note). */
    host_strip = 1u; strip_calls = 0u; evn = 0u; seq_keyOwnMask = 0x04u;
    seq_keyHoldEnd(2u);
    if (strip_calls != 1u || evn != 0u)
        fail("KH-3", "a queued trigger still released", evn, 0u);
    host_strip = 0u; strip_calls = 0u; evn = 0u; seq_keyOwnMask = 0x04u;
    seq_keyHoldEnd(2u);
    if (strip_calls != 1u || evn != 1u || ev[0].kind != EV_G ||
        ev[0].track != 2u || ev[0].a != 0u)
        fail("KH-3", "no queued trigger did not release once", evn, 1u);
    if (seq_keyOwnMask != 0u)
        fail("KH-3", "end kept the ownership", seq_keyOwnMask, 0u);

    /* KH-4: key ownership (S106 P5 revisions F1). */
    seq_keyOwnMask = 0u; seq_susHoldMask = 0u; host_primask = 0u;
    evn = 0u;
    seq_triggerVoiceEx(2u, 90u, 60u, 1u, (uint8_t)(SEQ_TRIG_HOLD | SEQ_TRIG_KEY));
    if (seq_keyOwnMask != 0x04u)
        fail("KH-4", "a key trigger did not take ownership", seq_keyOwnMask, 0x04u);
    seq_triggerVoiceEx(2u, 90u, 62u, 0u, 0u);           /* a roll repeat */
    if (seq_keyOwnMask != 0x04u)
        fail("KH-4", "a reset-0 trigger took ownership away", seq_keyOwnMask, 0x04u);
    seq_triggerVoiceEx(2u, 90u, 64u, 1u, 0u);           /* a stored step */
    if (seq_keyOwnMask != 0u)
        fail("KH-4", "a step trigger kept the key ownership", seq_keyOwnMask, 0u);
    host_strip = 0u; strip_calls = 0u; evn = 0u;
    seq_keyHoldEnd(2u);
    if (strip_calls != 0u || evn != 0u)
        fail("KH-4", "a replaced key hold still stripped or released", evn, 0u);
    seq_triggerVoiceEx(2u, 90u, 60u, 1u, (uint8_t)(SEQ_TRIG_HOLD | SEQ_TRIG_KEY));
    seq_triggerVoiceEx(1u, 90u, 60u, 1u, 0u);           /* another track */
    if (seq_keyOwnMask != 0x04u)
        fail("KH-4", "another track's trigger took ownership away", seq_keyOwnMask, 0x04u);
    if (host_primask != 0u)
        fail("KH-4", "PRIMASK not restored", host_primask, 0u);

    /* KH-5: tracks 5 and 6 share slot 5. */
    seq_keyOwnMask = 0u;
    seq_triggerVoiceEx(5u, 90u, 60u, 1u, (uint8_t)(SEQ_TRIG_HOLD | SEQ_TRIG_KEY));
    if (seq_keyOwnMask != 0x20u)
        fail("KH-5", "track 5's key trigger", seq_keyOwnMask, 0x20u);
    seq_triggerVoiceEx(6u, 90u, 60u, 1u, 0u);
    if (seq_keyOwnMask != 0u)
        fail("KH-5", "track 6's trigger kept track 5's ownership", seq_keyOwnMask, 0u);
    seq_triggerVoiceEx(5u, 90u, 60u, 1u, (uint8_t)(SEQ_TRIG_HOLD | SEQ_TRIG_KEY));
    seq_triggerVoiceEx(6u, 90u, 60u, 1u, (uint8_t)(SEQ_TRIG_HOLD | SEQ_TRIG_KEY));
    if (seq_keyOwnMask != 0x40u)
        fail("KH-5", "track 6's key trigger owns slot 5 alone", seq_keyOwnMask, 0x40u);
    seq_keyOwnMask = 0x01u;
    seq_triggerVoiceEx(6u, 90u, 60u, 1u, 0u);
    if (seq_keyOwnMask != 0x01u)
        fail("KH-5", "slot 5 cleared track 0's ownership", seq_keyOwnMask, 0x01u);

    /* KH-6: an overlay roll's first hit takes ownership with no hold. */
    seq_keyOwnMask = 0u; evn = 0u;
    seq_triggerVoiceEx(2u, 90u, 60u, 1u, SEQ_TRIG_KEY);
    if (!seq_is(EV_D, EV_L, EV_M) || ev[1].c != SEQ_TRIG_KEY)
        fail("KH-6", "the roll's first hit enqueue", ev[1].c, SEQ_TRIG_KEY);
    if (seq_keyOwnMask != 0x04u)
        fail("KH-6", "the roll's first hit did not own the track", seq_keyOwnMask, 0x04u);
    host_strip = 0u; strip_calls = 0u; evn = 0u;
    seq_keyHoldEnd(2u);
    if (strip_calls != 1u || evn != 1u || ev[0].kind != EV_G || ev[0].track != 2u)
        fail("KH-6", "the roll's key-up did not release once", evn, 1u);
    if (host_primask != 0u)
        fail("KH-6", "PRIMASK not restored", host_primask, 0u);

    /* KH-7 (S106 P7): seq_releaseTrackHolds() keeps brk, ends both masks and
     * refuses track 7. */
    seq_keyOwnMask = 0xFDu; seq_susHoldMask = 0xFDu; evn = 0u;
    seq_releaseTrackHolds(2u, 1u);
    if (evn != 1u || ev[0].kind != EV_G || ev[0].track != 2u || ev[0].a != 1u)
        fail("KH-7", "the release request is not (2, brk 1)", evn, 1u);
    if ((seq_keyOwnMask & 0x04u) != 0u || (seq_susHoldMask & 0x04u) != 0u)
        fail("KH-7", "a hold mask bit survived", seq_keyOwnMask,
             seq_susHoldMask);
    if ((seq_keyOwnMask | seq_susHoldMask) != 0xF9u)
        fail("KH-7", "another track's bits changed", seq_keyOwnMask,
             seq_susHoldMask);
    evn = 0u;
    seq_releaseTrackHolds(7u, 0u);
    if (evn != 0u)
        fail("KH-7", "track 7 was not refused", evn, 0u);

    /*
     * S106 P9: the live arp's clock (LA-1 .. LA-7; S106_P9_REVISIONS.md W3).
     * The tick, the fire and the API are the extracted firmware text; a
     * "fire" is one resetting voice trigger (EV_N) of track 2.
     */
    {
        unsigned tick, fires, lastTick, gapMin, gapMax;
        uint16_t q8;
        uint8_t cc;
        uint8_t i;

        for (t = 0u; t < NUM_TRACKS; t++)
            seq_effectiveTrackScale[t] = 76u;      /* 1/16: 24 ticks */
        seq_running = 0u;
        seq_mutedTracks = 0u;
        seq_keyOwnMask = 0u;
        seq_susHoldMask = 0u;
        for (t = 0u; t < NUM_TRACKS; t++)
            seq_lenWindow[t] = 0u;

        /* LA-1: Begin fires on the next tick, with the nln window, one
         * count, and a half-step guard. */
        evn = 0u;
        seq_liveArpBegin(2u, 60u, 100u, 50u, 6u);
        seq_processLiveArpTicks();
        /* seq_triggerVoiceEx() records drop, note-on and MIDI out: find the
         * note-on. */
        fires = 0u;
        for (i = 0u; i < evn; i++)
            if (ev[i].kind == EV_N && ev[i].track == 2u && ev[i].a == 60u)
                fires++;
        if (fires != 1u)
            fail("LA-1", "the first note did not fire at once", fires, 1u);
        if (seq_lenWindow[2] != 12u)
            fail("LA-1", "the nln window (50 % of 24 ticks)", seq_lenWindow[2], 12u);
        if (seq_liveArpGuard[2] != 12u)
            fail("LA-1", "the guard (half a step)", seq_liveArpGuard[2], 12u);
        if (seq_liveArpTakeFired(2u) != 1u || seq_liveArpTakeFired(2u) != 0u)
            fail("LA-1", "the fired count is one, then taken", 0u, 1u);

        /* LA-2: stopped, one note every 24 ticks (integer step). */
        fires = 0u; lastTick = 0u; gapMin = 0xFFFFu; gapMax = 0u;
        for (tick = 1u; tick <= 240u; tick++) {
            evn = 0u;
            seq_processLiveArpTicks();
            for (i = 0u; i < evn; i++)
                if (ev[i].kind == EV_N) {
                    unsigned gap = tick - lastTick;

                    if (gap < gapMin) gapMin = gap;
                    if (gap > gapMax) gapMax = gap;
                    lastTick = tick;
                    fires++;
                }
        }
        if (fires != 10u || gapMin != 24u || gapMax != 24u)
            fail("LA-2", "ten notes 24 ticks apart", fires, 10u);

        /* LA-2b: a fractional step stays exact: over 3,000 ticks the count is
         * 3000 x 256 / step (within one), every gap floor or ceil. */
        q8 = 0u;
        for (cc = 0u; cc < 128u; cc++) {
            q8 = stepScale_ticksQ8(cc);
            if ((q8 & 0xFFu) != 0u)
                break;
        }
        if ((q8 & 0xFFu) == 0u) {
            fail("LA-2b", "no fractional scale in the table", 0u, 1u);
        } else {
            const unsigned want = (unsigned)((3000ul * 256ul) / q8);

            seq_effectiveTrackScale[2] = cc;
            seq_liveArpBegin(2u, 60u, 100u, 100u, 6u);
            seq_processLiveArpTicks();             /* the first note */
            fires = 0u; lastTick = 0u; gapMin = 0xFFFFu; gapMax = 0u;
            for (tick = 1u; tick <= 3000u; tick++) {
                evn = 0u;
                seq_processLiveArpTicks();
                for (i = 0u; i < evn; i++)
                    if (ev[i].kind == EV_N) {
                        unsigned gap = tick - lastTick;

                        if (gap < gapMin) gapMin = gap;
                        if (gap > gapMax) gapMax = gap;
                        lastTick = tick;
                        fires++;
                    }
            }
            if (fires + 1u < want || fires > want + 1u)
                fail("LA-2b", "the fractional step drifts", fires, want);
            if (gapMin != (unsigned)(q8 >> 8) ||
                gapMax != (unsigned)((q8 >> 8) + 1u))
                fail("LA-2b", "gaps are not floor/ceil of the step", gapMin,
                     (unsigned)(q8 >> 8));
            seq_effectiveTrackScale[2] = 76u;
        }

        /* LA-3: running, the tick plays nothing after the first note; a stop
         * then plays the next note on the next tick (a whole step passed). */
        seq_liveArpBegin(2u, 62u, 100u, 100u, 6u);
        seq_running = 1u;
        evn = 0u;
        seq_processLiveArpTicks();                 /* the first note */
        fires = 0u;
        for (tick = 0u; tick < 100u; tick++) {
            evn = 0u;
            seq_processLiveArpTicks();
            fires += (evn != 0u);
        }
        if (fires != 0u)
            fail("LA-3", "running: the tick fired", fires, 0u);
        if (seq_liveArpRem[2] != 0u)
            fail("LA-3", "running: the step is not due", seq_liveArpRem[2], 0u);
        seq_running = 0u;
        evn = 0u;
        seq_processLiveArpTicks();
        fires = 0u;
        for (i = 0u; i < evn; i++)
            fires += (ev[i].kind == EV_N);
        if (fires != 1u)
            fail("LA-3", "stop: the next note did not play at once", fires, 1u);

        /* LA-4: running, a step event's fire (seq_firePlainStep()) counts
         * and restarts the stopped clock one step out. */
        (void)seq_liveArpTakeFired(2u);
        seq_running = 1u;
        sp.note = 64u; sp.velocity = 90u; sp.roll = 0u; sp.fill = 100u;
        seq_liveArpRem[2] = 0u;
        evn = 0u;
        seq_firePlainStep(2u, &sp, 90u, 64u);
        if (seq_liveArpTakeFired(2u) != 1u || seq_liveArpRem[2] != 6144u)
            fail("LA-4", "a step fire did not count / reset", seq_liveArpRem[2],
                 6144u);
        /* S106 P9 Step Multiple: the restart is one repeat (1d: 1.5 steps). */
        seq_liveArpMul6[2] = 9u;
        seq_firePlainStep(2u, &sp, 90u, 64u);
        if (seq_liveArpRem[2] != 9216u)
            fail("LA-4", "the restart is not one repeat (1d)", seq_liveArpRem[2],
                 9216u);
        seq_liveArpMul6[2] = 6u;
        (void)seq_liveArpTakeFired(2u);
        seq_running = 0u;

        /* LA-5: stopped, the nln window counts in the tick, and its end
         * releases the gate; End keeps the last window counting (tail). */
        seq_liveArpBegin(2u, 60u, 100u, 50u, 6u);
        seq_processLiveArpTicks();                 /* fires; window 12 */
        seq_liveArpEnd(2u);
        if ((seq_liveArpTailMask & 0x04u) == 0u)
            fail("LA-5", "End did not keep the tail", seq_liveArpTailMask, 4u);
        fires = 0u;
        for (tick = 0u; tick < 12u; tick++) {
            evn = 0u;
            seq_processLiveArpTicks();
            for (i = 0u; i < evn; i++)
                if (ev[i].kind == EV_G && ev[i].track == 2u)
                    fires++;
                else if (ev[i].kind == EV_N)
                    fail("LA-5", "a note after End", ev[i].kind, 0u);
        }
        if (fires != 1u)
            fail("LA-5", "the tail's window end released once", fires, 1u);
        evn = 0u;
        seq_processLiveArpTicks();
        if (seq_liveArpTailMask != 0u)
            fail("LA-5", "the tail bit stayed", seq_liveArpTailMask, 0u);

        /* LA-6: a muted track plays nothing and does not advance. */
        seq_mutedTracks = 0x04u;
        (void)seq_liveArpTakeFired(2u);
        seq_liveArpBegin(2u, 60u, 100u, 100u, 6u);
        evn = 0u;
        for (tick = 0u; tick < 60u; tick++)
            seq_processLiveArpTicks();
        if (evn != 0u || seq_liveArpTakeFired(2u) != 0u)
            fail("LA-6", "a muted arp fired or counted", evn, 0u);
        seq_mutedTracks = 0u;
        seq_liveArpEnd(2u);

        /* LA-7: Set replaces the mailbox; PRIMASK is restored. */
        seq_liveArpBegin(3u, 60u, 100u, 100u, 6u);
        seq_liveArpSet(3u, 71u, 80u, 40u, 6u);
        if (seq_liveArpNote[3] != 71u || seq_liveArpVel[3] != 80u ||
            seq_liveArpFill[3] != 40u || host_primask != 0u)
            fail("LA-7", "Set / PRIMASK", seq_liveArpNote[3], 71u);
        seq_liveArpEnd(3u);
    }

    /*
     * S106 P9 Step Multiple (LA-8 .. LA-12; S106_P9_REVISIONS.md §10.4,
     * §10.5). seq_liveArpStepEvent() is the step event's decision (the
     * extracted text); seq_liveArpTim[] is what every reader of the step
     * then sees: SEQ_LIVE_ARP_NO_NOTE, or the note's micro-timing.
     * The track runs at 1/16 (24 ticks, Q8.8 6144); the guard after the
     * first note is 12 ticks.
     */
    {
        static const struct {
            uint8_t mul6;
            uint8_t want[8];       /* 0xFF = no note */
        } la8[] = {
            /* 1: every step on the grid (P9's behaviour) */
            { 6u,  { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u } },
            /* 1d (1.5): half, none, on, half, none, on ... */
            { 9u,  { 50u, 0xFFu, 0u, 50u, 0xFFu, 0u, 50u, 0xFFu } },
            /* 2t (1 1/3): third, two thirds, none, on ... */
            { 8u,  { 34u, 67u, 0xFFu, 0u, 34u, 67u, 0xFFu, 0u } },
            /* 2: none, on ... (the anchor is M - 1 steps before the note) */
            { 12u, { 0xFFu, 0u, 0xFFu, 0u, 0xFFu, 0u, 0xFFu, 0u } },
            /* 4t (2 2/3): notes at 1 2/3, 4 1/3, 7 steps from the anchor */
            { 16u, { 0xFFu, 67u, 0xFFu, 0xFFu, 34u, 0xFFu, 0xFFu, 0u } },
            /* 3: none, none, on ... */
            { 18u, { 0xFFu, 0xFFu, 0u, 0xFFu, 0xFFu, 0u, 0xFFu, 0xFFu } },
            /* 3d (4.5): none x3, half, none x4 */
            { 27u, { 0xFFu, 0xFFu, 0xFFu, 50u, 0xFFu, 0xFFu, 0xFFu, 0xFFu } }
        };
        unsigned tick;
        uint8_t m;
        uint8_t i;

        for (t = 0u; t < NUM_TRACKS; t++)
            seq_effectiveTrackScale[t] = 76u;
        seq_mutedTracks = 0u;

        /* LA-8: running, the decision per step event for every multiple:
         * nothing inside the guard; then from the anchor (the first step
         * after the guard) a repeat every M steps, placed by its sixth.
         * No step ever holds two notes (one decision per step). */
        seq_running = 1u;
        for (m = 0u; m < (uint8_t)(sizeof(la8) / sizeof(la8[0])); m++) {
            seq_liveArpBegin(2u, 60u, 100u, 100u, la8[m].mul6);
            seq_processLiveArpTicks();             /* the first note */
            seq_liveArpStepEvent(2u);
            if (seq_liveArpTim[2] != SEQ_LIVE_ARP_NO_NOTE)
                fail("LA-8", "a note inside the guard", la8[m].mul6,
                     seq_liveArpTim[2]);
            for (tick = 0u; tick < 12u; tick++)
                seq_processLiveArpTicks();         /* the guard runs out */
            for (i = 0u; i < 8u; i++) {
                seq_liveArpStepEvent(2u);
                if (seq_liveArpTim[2] != la8[m].want[i])
                    fail("LA-8", "the step decision (mul6, step)",
                         (unsigned)la8[m].mul6 * 100u + i, seq_liveArpTim[2]);
            }
            seq_liveArpEnd(2u);
        }

        /* LA-9: the decision is made once per step event: reading the
         * mailbox state again (no step event) does not move it. */
        seq_liveArpBegin(2u, 60u, 100u, 100u, 9u);
        seq_processLiveArpTicks();
        for (tick = 0u; tick < 12u; tick++)
            seq_processLiveArpTicks();
        seq_liveArpStepEvent(2u);                  /* 50 */
        if (seq_liveArpTim[2] != 50u || seq_liveArpTim[2] != 50u ||
            seq_liveArpPhase[2] != 6u)
            fail("LA-9", "the decision changed without a step event",
                 seq_liveArpTim[2], seq_liveArpPhase[2]);
        seq_liveArpEnd(2u);

        /* LA-10: stopped, the clock waits one repeat: 3d at 1/16 is 108
         * ticks between notes; 2t is 32. */
        seq_running = 0u;
        for (m = 0u; m < 2u; m++) {
            const uint8_t mul6 = m ? 8u : 27u;
            const unsigned gap = m ? 32u : 108u;
            unsigned fires = 0u, last = 0u, gmin = 0xFFFFu, gmax = 0u;

            seq_liveArpBegin(2u, 60u, 100u, 100u, mul6);
            seq_processLiveArpTicks();             /* the first note */
            for (tick = 1u; tick <= 4u * gap; tick++) {
                evn = 0u;
                seq_processLiveArpTicks();
                for (i = 0u; i < evn; i++)
                    if (ev[i].kind == EV_N) {
                        const unsigned g = tick - last;

                        if (g < gmin) gmin = g;
                        if (g > gmax) gmax = g;
                        last = tick;
                        fires++;
                    }
            }
            if (fires != 4u || gmin != gap || gmax != gap)
                fail("LA-10", "stopped: one note per repeat (mul6, fires)",
                     (unsigned)mul6 * 100u + fires, gap);
            seq_liveArpEnd(2u);
        }

        /* LA-11 (Q24): a transport start continues the stopped rhythm: the
         * first running note falls at the stopped clock's time left, rounded
         * up to the next sixth of a step, and the next one a repeat later. */
        seq_running = 0u;
        seq_liveArpBegin(2u, 60u, 100u, 100u, 27u);
        seq_processLiveArpTicks();                 /* note; 108 ticks to go */
        for (tick = 0u; tick < 44u; tick++)
            seq_processLiveArpTicks();             /* 64 ticks to go */
        {
            const uint32_t rem = seq_liveArpRem[2];
            int first = -1, second = -1;
            unsigned at6 = 0u, next6 = 0u;
            uint8_t k;

            seq_running = 1u;
            for (i = 0u; i < 12u && second < 0; i++) {
                seq_liveArpStepEvent(2u);
                if (seq_liveArpTim[2] == SEQ_LIVE_ARP_NO_NOTE)
                    continue;
                for (k = 0u; k < 6u; k++)
                    if (seq_liveArpSixthTim[k] == seq_liveArpTim[2])
                        break;
                if (first < 0) {
                    first = i;
                    at6 = (unsigned)i * 6u + k;
                } else {
                    second = i;
                    next6 = (unsigned)i * 6u + k;
                }
            }
            if (first < 0 || (uint32_t)at6 * 1024u < rem ||
                (uint32_t)at6 * 1024u >= rem + 1024u)
                fail("LA-11", "the first running note is not where the clock "
                     "was due", at6, (unsigned)(rem / 1024u));
            if (second < 0 || next6 - at6 != 27u)
                fail("LA-11", "the next note is not one repeat later",
                     next6 - at6, 27u);
        }
        seq_liveArpEnd(2u);

        /* LA-12: a multiple shortened during the hold applies from the next
         * step: 3 -> 1 clamps the waiting phase, so the next step plays. */
        seq_running = 1u;
        seq_liveArpBegin(2u, 60u, 100u, 100u, 18u);
        seq_processLiveArpTicks();
        for (tick = 0u; tick < 12u; tick++)
            seq_processLiveArpTicks();
        seq_liveArpStepEvent(2u);                  /* anchor: none, 6 left */
        seq_liveArpSet(2u, 60u, 100u, 100u, 6u);
        seq_liveArpStepEvent(2u);
        if (seq_liveArpTim[2] != 0u)
            fail("LA-12", "a shortened multiple did not apply at the next step",
                 seq_liveArpTim[2], 0u);
        seq_liveArpEnd(2u);
        seq_running = 0u;
    }

    printf("seq_rollclass failures: %u\n", failures);
    return failures ? 1 : 0;
}
