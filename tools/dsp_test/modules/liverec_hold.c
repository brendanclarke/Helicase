/*
 * liverec_hold.c - host laws LH-1 .. LH-15 for the sustain-mode hold (S106 P4).
 *
 * What:       compiles the extracted firmware text (build/gen/lh_funcs.c:
 *             liveRec_holdRelPos(), liveRec_holdLen() and
 *             liveRec_holdDecide()) and checks the release decision R1 and
 *             R3a-R3c: a short note writes its len (quantise off), a long hold
 *             writes sus + rel, a later note's step becomes leg/plain with its
 *             len, a delay-0 release lands at the previous step's end, a
 *             release in its own note's step writes no len under quantise
 *             (Q23), the R1 early change is reverted when quantise rounds the
 *             hold back, a trigger on the rel step suppresses the rel, and a
 *             wrap uses the track length.
 * Why:        these rules are pure but easy to get off by one; the host law
 *             pins them. The Makefile break build swaps R3b and R3c and LH-9
 *             must fail.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test liverec_hold.
 * Affiliates: Core/Sequencer/LiveRecord.c (the helpers), sequencer.h
 *             (SEQ_ROLL_*).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lh_roll.h"
#include "lh_key.h"

/* S106 P7 V6: the type-flag input of liveRec_holdValue(). */
#define GEN_F_LEGATO_INPUT 0x04u
#define NUM_TRACKS 7u
static uint8_t liveRec_target;
static uint8_t host_typeflags[NUM_TRACKS];
static uint8_t gen_typeFlags(uint8_t scene, uint8_t track)
{
    (void)scene;
    return (track < 7u) ? host_typeflags[track] : 0u;
}
#include "lh_funcs.c"

static unsigned failures;

static void fail(const char *law, const char *what, unsigned got, unsigned want)
{
    printf("FAIL %s: %s (got %u, want %u)\n", law, what, got, want);
    failures++;
}

static void def(liveRec_holdIn_t *in)
{
    memset(in, 0, sizeof(*in));
    in->len = 16u;
    in->latestStep = 4u;
    in->latestDelay = 20u;
    in->startStep = 4u;
    in->startDelay = 20u;
}

static void run(liveRec_holdIn_t *in, liveRec_holdOut_t *out,
                uint8_t step, uint8_t delay)
{
    in->relStep = step;
    in->relDelay = delay;
    liveRec_holdRelPos(in->len, in->quant, in->latestStep,
                       &in->relStep, &in->relDelay);
    liveRec_holdDecide(in, out);
}

int main(void)
{
    liveRec_holdIn_t in;
    liveRec_holdOut_t out;

    /* LH-1: R3a, quantise off */
    def(&in); run(&in, &out, 4u, 70u);
    if (out.step[0] != 4u || out.fill[0] != 50u || out.roll[0] != LIVEREC_HOLD_KEEP ||
        out.step[1] != LIVEREC_HOLD_KEEP || out.step[2] != LIVEREC_HOLD_KEEP)
        fail("LH-1", "R3a len", out.fill[0], 50u);

    /* LH-2: across the boundary */
    def(&in); run(&in, &out, 5u, 10u);
    if (out.fill[0] != 90u) fail("LH-2", "R3a across a step", out.fill[0], 90u);

    /* LH-3: a release at the next step's start */
    def(&in); run(&in, &out, 5u, 0u);
    if (out.fill[0] != 80u) fail("LH-3", "delay 0 -> previous end", out.fill[0], 80u);

    /* LH-4: quantise on, release in its own step: no write */
    def(&in); in.quant = 1u; in.startDelay = 0u; in.latestDelay = 0u;
    run(&in, &out, 4u, 0u);
    if (out.step[0] != LIVEREC_HOLD_KEEP || out.fill[0] != LIVEREC_HOLD_KEEP ||
        out.step[1] != LIVEREC_HOLD_KEEP || out.step[2] != LIVEREC_HOLD_KEEP)
        fail("LH-4", "a quantised short note wrote something", out.fill[0], LIVEREC_HOLD_KEEP);

    /* LH-5: R1 revert */
    def(&in); in.quant = 1u; in.flags = LIVEREC_HOLD_SUS;
    run(&in, &out, 5u, 0u);
    if (out.step[0] != 4u || out.roll[0] != 0u || out.fill[0] != LIVEREC_HOLD_KEEP ||
        out.step[2] != LIVEREC_HOLD_KEEP)
        fail("LH-5", "R1 revert", out.roll[0], 0u);

    /* LH-6: R1 + R3c */
    def(&in); in.longHold = 1u;
    run(&in, &out, 6u, 40u);
    if (out.roll[0] != SEQ_ROLL_SUS || out.step[0] != 4u)
        fail("LH-6", "R1 sus write", out.roll[0], SEQ_ROLL_SUS);
    if (out.step[2] != 6u || out.roll[2] != SEQ_ROLL_REL || out.fill[2] != 40u)
        fail("LH-6", "R3c rel", out.fill[2], 40u);

    /* LH-7: a delay-0 release at a later step */
    def(&in); in.longHold = 1u;
    run(&in, &out, 7u, 0u);
    if (out.step[2] != 6u || out.fill[2] != 100u)
        fail("LH-7", "R3c delay 0", out.step[2], 6u);

    /* LH-8: R1 written once; a trigger on the rel step writes no rel */
    def(&in); in.longHold = 1u; in.flags = LIVEREC_HOLD_SUS;
    run(&in, &out, 6u, 40u);
    if (out.step[0] != LIVEREC_HOLD_KEEP)
        fail("LH-8", "R1 written twice", out.step[0], LIVEREC_HOLD_KEEP);
    def(&in); in.longHold = 1u; in.flags = LIVEREC_HOLD_SUS; in.relActive = 1u;
    run(&in, &out, 6u, 40u);
    if (out.step[2] != LIVEREC_HOLD_KEEP)
        fail("LH-8", "rel over a trigger", out.step[2], LIVEREC_HOLD_KEEP);

    /* LH-9: R3b, quantise off */
    def(&in); in.longHold = 1u; in.startStep = 2u;
    in.flags = LIVEREC_HOLD_MULTI | LIVEREC_HOLD_SL | LIVEREC_HOLD_SUS;
    in.latestStep = 5u; in.latestDelay = 30u;
    run(&in, &out, 5u, 80u);
    if (out.step[1] != 5u || out.roll[1] != SEQ_ROLL_LEG || out.fill[1] != 50u)
        fail("LH-9", "R3b leg + len", out.fill[1], 50u);
    if (out.step[2] != LIVEREC_HOLD_KEEP)
        fail("LH-9", "R3b wrote a rel", out.step[2], LIVEREC_HOLD_KEEP);

    /* LH-10: R3b at the next step's start */
    def(&in); in.longHold = 1u; in.startStep = 2u;
    in.flags = LIVEREC_HOLD_MULTI | LIVEREC_HOLD_SL | LIVEREC_HOLD_SUS;
    in.latestStep = 5u; in.latestDelay = 30u;
    run(&in, &out, 6u, 0u);
    if (out.fill[1] != 70u) fail("LH-10", "R3b delay 0", out.fill[1], 70u);

    /* LH-11: R3b with quantise on: no len (Q23) */
    def(&in); in.longHold = 1u; in.quant = 1u; in.startStep = 2u;
    in.flags = LIVEREC_HOLD_MULTI | LIVEREC_HOLD_SL | LIVEREC_HOLD_SUS;
    in.latestStep = 5u; in.latestDelay = 0u;
    run(&in, &out, 5u, 0u);
    if (out.step[1] != 5u || out.roll[1] != SEQ_ROLL_LEG ||
        out.fill[1] != LIVEREC_HOLD_KEEP)
        fail("LH-11", "R3b under quantise", out.fill[1], LIVEREC_HOLD_KEEP);

    /* LH-12: R3b with a sus latest note (non-Colloid): plain */
    def(&in); in.longHold = 1u; in.startStep = 2u;
    in.flags = LIVEREC_HOLD_MULTI | LIVEREC_HOLD_SUS;
    in.latestStep = 5u; in.latestDelay = 30u;
    run(&in, &out, 5u, 80u);
    if (out.roll[1] != 0u) fail("LH-12", "R3b non-Colloid", out.roll[1], 0u);

    /* LH-13: R3c, multi, a later release step */
    def(&in); in.longHold = 1u; in.startStep = 2u;
    in.flags = LIVEREC_HOLD_MULTI | LIVEREC_HOLD_SUS;
    in.latestStep = 5u;
    run(&in, &out, 8u, 25u);
    if (out.step[2] != 8u || out.fill[2] != 25u || out.step[1] != LIVEREC_HOLD_KEEP)
        fail("LH-13", "R3c multi", out.step[2], 8u);

    /* LH-14: start = latest (sameStep): no R1 write */
    def(&in); in.longHold = 1u; in.startStep = 5u; in.latestStep = 5u;
    in.flags = LIVEREC_HOLD_MULTI | LIVEREC_HOLD_SUS;
    run(&in, &out, 9u, 10u);
    if (out.step[0] != LIVEREC_HOLD_KEEP || out.step[2] != 9u)
        fail("LH-14", "sameStep", out.step[2], 9u);

    /* LH-15: a wrap at the track length */
    def(&in); in.longHold = 1u; in.startStep = 14u; in.startDelay = 0u;
    in.latestStep = 14u; in.latestDelay = 0u;
    run(&in, &out, 1u, 50u);
    if (out.step[0] != 14u || out.roll[0] != SEQ_ROLL_SUS ||
        out.step[2] != 1u || out.fill[2] != 50u)
        fail("LH-15", "wrap", out.step[2], 1u);

    /* LH-16 (S106 P7 V6): the overlapping note's rlt. */
    liveRec_target = 0u;
    host_typeflags[2] = 0u;
    if (liveRec_holdValue(2u, LIVEREC_KEY_SOUNDING) != SEQ_ROLL_SL)
        fail("LH-16", "a sounding note is s-l", liveRec_holdValue(2u, 0u),
             SEQ_ROLL_SL);
    if (liveRec_holdValue(2u, 0u) != SEQ_ROLL_SUS)
        fail("LH-16", "a silent non-flagged note is sus",
             liveRec_holdValue(2u, 0u), SEQ_ROLL_SUS);
    host_typeflags[2] = GEN_F_LEGATO_INPUT;
    if (liveRec_holdValue(2u, 0u) != SEQ_ROLL_SL)
        fail("LH-16", "the legato-input flag makes any instrument s-l",
             liveRec_holdValue(2u, 0u), SEQ_ROLL_SL);
    host_typeflags[2] = 0u;

    printf("liverec_hold failures: %u\n", failures);
    return failures ? 1 : 0;
}
