/*
 * gen_engine.c - host laws GE-1 .. GE-15 (HP7) and GR-1 .. GR-7 (HP6) for
 * the type-agnostic generator engine and the routed step read (S106 P7).
 *
 * What:       compiles the firmware's GeneratorEngine.c with -DGEN_HOST_TEST
 *             and the extracted seq_stepRead()/seq_stepAutoCount() over this
 *             file's host state (gen_host.h), and checks the rebuild triggers,
 *             the budget, the shared input scan, fields, Morph, the seeded
 *             random source, the pass-through rule, the overlays, the type
 *             change, the lane queries, RE5 and the routed read. HP6 and HP7
 *             share one binary because both need the same engine object.
 * Why:        a type must be data only (C2). tst is the whole test type:
 *             one registry row, one field table and one build() - the engine
 *             supplies everything else. The Makefile break inverts
 *             gen_passes() (GE-9 must fail).
 * Inputs:     none.  Outputs: one line per failed law; exit 1 on any.
 * Accessors:  make -C tools/dsp_test gen_engine.
 * Affiliates: Core/Bank/Scene/Pattern/GeneratorEngine.c, sequencer.c.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gen_host.h"
#include "GeneratorEngine.h"

/* The shared host state (gen_host.h declares it). */
scene_gen_settings_t host_gen[GEN_HOST_SCENES];
uint8_t host_played[NUM_TRACKS];
uint8_t host_active;
uint8_t host_len[NUM_TRACKS] = { 16u, 16u, 16u, 16u, 16u, 16u, 16u };
uint8_t host_amount[GEN_HOST_SCENES][6];
uint8_t host_trig[GEN_HOST_SCENES][NUM_TRACKS][NUM_STEPS];
pat_step_specials_t host_spec[GEN_HOST_SCENES][NUM_TRACKS][NUM_STEPS];
pat_scene_region_t host_region[GEN_HOST_SCENES];
uint32_t host_tim2;
uint32_t host_tim2_step;
uint8_t host_sustain_calls;
uint8_t host_release_calls;
uint8_t host_release_brk;

/* The firmware's index math, so gen_fieldsOfTarget() means what it means. */
uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *track, uint8_t *lane)
{
    uint8_t index;
    uint8_t k;

    if (id < 384u)
        return 0u;
    index = (uint8_t)(id - 384u);
    if (index >= 8u && index <= 13u)
        k = (uint8_t)(index - 8u);
    else if (index >= 35u && index <= 63u)
        k = (uint8_t)(index - 29u);
    else
        return 0u;
    if (track) *track = (uint8_t)(k / 5u);
    if (lane) *lane = (uint8_t)(k % 5u);
    return 1u;
}

#include "gen_engine_seqfuncs.c"

/* ---- the test type tst: one row, one field table, one build() ---- */
static const gen_field_desc_t tstFields[] = {
    { "ofs", "Offset  ", 0, 0u, 0u, 7u, 128u, 0u,
      GEN_FIELD_ORDERED | GEN_FIELD_OFF_ZERO },
    { "amt", "Amount  ", 0, 1u, 0u, 7u, 128u, 0u, GEN_FIELD_ORDERED }
};

static void tstBuild(const gen_build_ctx_t *ctx)
{
    uint8_t s;
    gen_input_t in;

    for (s = 0u; s < ctx->len; s++) {
        int16_t n;

        if (!gen_readInput(ctx->track, ctx->scene, s, &in))
            continue;
        ctx->trig[s >> 3] |= (uint8_t)(1u << (s & 7u));
        n = (int16_t)in.note +
            ((ctx->lane[0] == 0u) ? 0 : (int16_t)ctx->lane[0] - 64);
        if (n < 0) n = 0;
        if (n > 127) n = 127;
        ctx->spec[s][0] = (uint8_t)n;
        ctx->spec[s][1] = in.vel;
        ctx->spec[s][2] = in.cond;
        ctx->spec[s][3] = in.rlt;
    }
}

const gen_type_desc_t gen_typeTst = {
    "tst", "Test    ", tstFields, 2u,
    GEN_F_PASS_WHEN_EMPTY | GEN_F_SUSTAIN_ON | GEN_F_ATO_ON,
    { PAT_SPECIAL_NOTE_BIT, PAT_SPECIAL_VEL_BIT, PAT_SPECIAL_COND_BIT,
      PAT_SPECIAL_ROLL_BIT },
    tstBuild
};

const gen_type_desc_t *const gen_hostRegistry[] = { &gen_typeOff, &gen_typeTst };
const uint8_t gen_hostRegistryCount = 2u;

/* ---- helpers ---- */
static int failures;

static void expect(int cond, const char *msg, unsigned a, unsigned b)
{
    if (!cond) {
        printf("FAIL: %s (%u, %u)\n", msg, a, b);
        failures++;
    }
}

static void resetAll(void)
{
    unsigned i;

    memset(host_gen, 0, sizeof(host_gen));
    memset(host_amount, 0, sizeof(host_amount));
    for (i = 0u; i < NUM_TRACKS; i++) {
        host_played[i] = 0u;
        host_len[i] = 16u;
    }
    host_active = 0u;
    host_sustain_calls = host_release_calls = 0u;
    host_release_brk = 0xFFu;
    host_tim2 = 0u;
    gen_readyMask = 0u;
    gen_passMask = 0u;
    gen_activeMask = 0u;
    host_resetPatterns();
}

/* Let every pending request finish (each pass builds at most one track). */
static void drainRequests(void)
{
    unsigned i;

    for (i = 0u; i < 3u * NUM_TRACKS; i++)
        gen_service();
}

int main(void)
{
    uint8_t lane[GEN_LANES];
    uint8_t mask[PATTERN_TRACK_BYTES];
    unsigned i;

    /* GE-1: a switch clears ready and requests; another Scene does nothing;
     * a type change clears ready. */
    resetAll();
    drainRequests();
    gen_readyMask = 0x7Fu;
    gen_tracksSwitched(0x01u);
    expect((gen_readyMask & 0x01u) == 0u, "GE-1: switch clears ready", 0u, 0u);
    host_gen[0].type[0] = 0u;
    gen_readyMask = 0x7Fu;
    gen_sceneSettingChanged(1u, 0u);
    expect((gen_readyMask & 0x01u) != 0u, "GE-1: another Scene does nothing",
           0u, 0u);
    host_gen[0].type[0] = 1u;
    gen_readyMask = 0x7Fu;
    gen_sceneSettingChanged(0u, 0u);
    expect((gen_readyMask & 0x01u) == 0u, "GE-1: type change clears ready",
           0u, 0u);

    /* GE-2: one track per gen_service() pass. */
    resetAll();
    drainRequests();
    for (i = 0u; i < 3u; i++)
        host_gen[0].type[i] = 1u;
    gen_tracksSwitched(0x07u);
    gen_service();
    expect(__builtin_popcount(gen_readyMask & 0x07u) == 1,
           "GE-2: one rebuild per pass", gen_readyMask, 0u);

    /* GE-3: gen_buildNow() stops at the budget; the rest build later. */
    resetAll();
    drainRequests();
    for (i = 0u; i < 4u; i++)
        host_gen[0].type[i] = 1u;
    gen_tracksSwitched(0x0Fu);
    host_tim2 = 0u;
    host_tim2_step = (GEN_BUILD_BUDGET_US * 2u) / 3u;
    gen_buildNow(0x0Fu);
    expect(__builtin_popcount(gen_readyMask & 0x0Fu) == 1,
           "GE-3: the budget allows one build", gen_readyMask, 0u);
    gen_service();
    expect(__builtin_popcount(gen_readyMask & 0x0Fu) == 2,
           "GE-3: one more at the service pass", gen_readyMask, 0u);
    host_tim2_step = 0u;

    /* GE-4: gen_relMask() marks empty rel steps only. */
    resetAll();
    host_region[0].address[0][3] = PAT_ADDR_SPECIALS_BIT | 1u;
    host_spec[0][0][3].roll = SEQ_ROLL_REL;
    host_trig[0][0][3] = 1u;              /* active: not an empty step */
    host_region[0].address[0][5] = PAT_ADDR_SPECIALS_BIT | 1u;
    host_spec[0][0][5].roll = SEQ_ROLL_REL;
    gen_relMask(0u, 0u, 16u, mask);
    expect((mask[0] & (1u << 3)) == 0u, "GE-4: an active step is not marked",
           0u, 0u);
    expect((mask[0] & (1u << 5)) != 0u, "GE-4: an empty rel step is marked",
           0u, 0u);

    /* GE-5: field get/set/merge keep the other bits. */
    {
        uint8_t l[GEN_LANES] = { 0x55u, 0x00u, 0u, 0u, 0u };
        const gen_field_desc_t *f = &tstFields[1];

        gen_fieldSet(f, 100u, l);
        expect(gen_fieldGet(f, l) == 100u && l[0] == 0x55u,
               "GE-5: set keeps lane 0", l[0], l[1]);
        expect(gen_fieldMergeLane(f, 0x83u, 7u) == 0x07u,
               "GE-5: merge keeps the other bits", 0u, 0u);
    }

    /* GE-6: gen_fieldText3(): off, +12, -5, names. */
    {
        char out[3];
        gen_field_desc_t f = { 0, 0, 0, 0u, 0u, 7u, 128u, 0u,
                               GEN_FIELD_SIGNED };
        static const char names[3][4] = { "aaa", "bbb", "ccc" };
        gen_field_desc_t g = { 0, 0, names, 0u, 0u, 2u, 3u, 0u, 0u };

        gen_fieldText3(&tstFields[0], 0u, out);
        expect(out[0] == 'o' && out[1] == 'f' && out[2] == 'f',
               "GE-6: 0 with OFF_ZERO is off", 0u, 0u);
        gen_fieldText3(&f, 76u, out);
        expect(out[0] == '+' && out[1] == '1' && out[2] == '2',
               "GE-6: signed +12", out[0], out[2]);
        gen_fieldText3(&f, 59u, out);
        expect(out[0] == '-' && out[2] == '5',
               "GE-6: signed -5", out[0], out[2]);
        gen_fieldText3(&g, 1u, out);
        expect(out[0] == 'b' && out[1] == 'b' && out[2] == 'b',
               "GE-6: names are used", out[0], out[2]);
    }

    /* GE-7: Morph ORDERED stepping and the 50 % switch. */
    resetAll();
    host_gen[0].type[0] = 1u;
    host_gen[0].lane[0][1] = 10u;
    host_gen[0].lane_morph[0][1] = 110u;
    host_amount[0][0] = 127u;
    gen_effectiveLanes(0u, 0u, lane);
    expect(lane[1] == 60u, "GE-7: ORDERED 127 steps to 60", lane[1], 0u);
    host_amount[0][0] = 255u;
    gen_effectiveLanes(0u, 0u, lane);
    expect(lane[1] == 110u, "GE-7: ORDERED 255 lands on Morph", lane[1], 0u);
    host_gen[0].lane[0][0] = 0u;
    host_gen[0].lane_morph[0][0] = 50u;
    host_amount[0][0] = 127u;
    gen_effectiveLanes(0u, 0u, lane);
    expect(lane[0] == 0u, "GE-7: OFF_ZERO keeps Normal below 50 %", lane[0], 0u);
    host_amount[0][0] = 128u;
    gen_effectiveLanes(0u, 0u, lane);
    expect(lane[0] == 50u, "GE-7: OFF_ZERO switches at 50 %", lane[0], 0u);

    /* GE-8: the seeded random source repeats. */
    expect(gen_rand8(0x12345678u, 7u) == gen_rand8(0x12345678u, 7u) &&
           gen_rand8(0x12345678u, 7u) != gen_rand8(0x12345678u, 8u),
           "GE-8: gen_rand8 repeats per (seed, k)", 0u, 0u);

    /* GE-9: ofs 0 passes through (PASS_WHEN_EMPTY). */
    resetAll();
    drainRequests();
    host_gen[0].type[0] = 1u;
    gen_tracksSwitched(0x01u);
    gen_service();
    expect((gen_passMask & 0x01u) != 0u, "GE-9: ofs 0 passes through",
           gen_passMask, 0u);

    /* GE-10: overlays set/clear; the transport clear lands at the service. */
    resetAll();
    drainRequests();
    host_gen[0].type[0] = 1u;
    host_gen[0].lane[0][2] = 1u;
    gen_tracksSwitched(0x01u);
    gen_buildNow(0x01u);
    gen_setStepOverride(0u, 2u, 77u);
    gen_effectiveLanes(0u, 0u, lane);
    expect(lane[2] == 77u, "GE-10: the overlay wins", lane[2], 0u);
    gen_clearAllStepOverrides();
    gen_service();
    gen_effectiveLanes(0u, 0u, lane);
    expect(lane[2] == 1u, "GE-10: the transport clear restores the lane",
           lane[2], 0u);

    /* GE-11: a type change resets both lane sets, takes ato from the new
     * type's GEN_F_ATO_ON (S106 P8, Q12), sets sustain only in the
     * primary Scene and releases holds only on the played Scene. */
    resetAll();
    host_gen[0].type[0] = 0x00u;      /* off, ato clear */
    memset(host_gen[0].lane[0], 0x55, GEN_LANES);
    memset(host_gen[0].lane_morph[0], 0x55, GEN_LANES);
    gen_setType(0u, 0u, 1u, 1u);
    expect(host_gen[0].type[0] == 0x81u, "GE-11: ato comes from the type",
           host_gen[0].type[0], 0u);
    expect(host_gen[0].lane[0][0] == 0u &&
           host_gen[0].lane_morph[0][0] == 0u,
           "GE-11: both lane sets take the defaults",
           host_gen[0].lane[0][0], host_gen[0].lane_morph[0][0]);
    expect(host_sustain_calls == 1u, "GE-11: sustain on for the primary Scene",
           host_sustain_calls, 0u);
    expect(host_release_calls == 1u && host_release_brk == 0u,
           "GE-11: holds released on the played Scene", host_release_calls, 0u);
    host_sustain_calls = host_release_calls = 0u;
    gen_setType(1u, 1u, 1u, 0u);
    expect(host_sustain_calls == 0u, "GE-11: no sustain auto-on for fan-out",
           host_sustain_calls, 0u);
    expect(host_release_calls == 0u, "GE-11: no release off the played Scene",
           host_release_calls, 0u);
    {
        uint8_t before = host_gen[0].type[0];

        gen_setType(0u, 0u, 1u, 1u);
        expect(host_gen[0].type[0] == before,
               "GE-11: an unchanged type writes nothing", 0u, 0u);
    }
    /* GE-11: off carries no ato; leaving a type clears it. */
    gen_setType(0u, 0u, 0u, 1u);
    expect(host_gen[0].type[0] == 0x00u, "GE-11: off clears ato",
           host_gen[0].type[0], 0u);

    /* GE-12: laneInUse and fieldsOfTarget. */
    resetAll();
    host_gen[0].type[0] = 1u;
    expect(gen_laneInUse(0u, 0u) != 0u && gen_laneInUse(0u, 1u) != 0u &&
           gen_laneInUse(0u, 2u) == 0u,
           "GE-12: only lanes with a field are in use", 0u, 0u);
    expect(gen_fieldsOfTarget(0u, 0u, 384u + 8u) == 0x01u,
           "GE-12: lane 0 drives field 0", 0u, 0u);
    expect(gen_fieldsOfTarget(0u, 0u, 384u + 9u) == 0x02u,
           "GE-12: lane 1 drives field 1", 0u, 0u);

    /* GE-13: RE5 requests every track playing the Scene. */
    resetAll();
    drainRequests();
    host_gen[0].type[0] = 1u;
    host_gen[0].type[2] = 1u;
    host_played[0] = 0u;
    host_played[2] = 0u;
    host_played[4] = 1u;
    drainRequests();
    gen_readyMask = 0x7Fu;
    gen_sceneReplaced(0u);
    expect((gen_readyMask & 0x05u) == 0u && (gen_readyMask & 0x10u) != 0u,
           "GE-13: the Scene's tracks are as if switched",
           gen_readyMask, 0u);

    /* GE-14: tst needs no engine code - it is this file's row, table and
     * build; the engine dispatched it above. */
    expect(gen_typeCount() == 2u && gen_typeDesc(1u) == &gen_typeTst,
           "GE-14: the test type is data only", gen_typeCount(), 0u);

    /* GE-15: gen_laneStoredValue() reads the stored Normal lane (W2), not
     * the Morph lane or a step overlay; a non-lane target reads nothing. */
    resetAll();
    host_gen[0].lane[1][3] = 0x2Au;
    host_gen[0].lane_morph[1][3] = 0x11u;
    gen_setStepOverride(1u, 3u, 0x33u);
    {
        uint8_t v = 0u;
        /* track 1 lane 3: k = 8 -> index 37 -> ID 421 */
        expect(gen_laneStoredValue(0u, 421u, &v) == 1u && v == 0x2Au,
               "GE-15: the stored Normal lane", v, 0u);
        v = 0x77u;
        expect(gen_laneStoredValue(0u, 384u + 21u, &v) == 0u && v == 0x77u,
               "GE-15: a length target is not a lane", v, 0u);
    }
    gen_clearAllStepOverrides();
    gen_service();

    /* GR-1: with only off registered the read is the Pattern bit and
     * specials (the inert-identity gate). */
    resetAll();
    host_trig[0][2][7] = 1u;
    host_spec[0][2][7].note = 40u;
    host_spec[0][2][7].roll = 3u;
    {
        pat_step_specials_t sp;

        expect(seq_stepRead(2u, 0u, 7u, &sp) == 1u && sp.note == 40u &&
               sp.roll == 3u,
               "GR-1: an off track reads the Pattern", sp.note, sp.roll);
    }

    /* GR-2: tst routed - trigger and specials both come from the store. */
    resetAll();
    drainRequests();
    host_gen[0].type[0] = 1u;
    host_gen[0].lane[0][0] = 64u;      /* no transpose */
    host_trig[0][0][2] = 1u;
    host_spec[0][0][2].note = 50u;
    host_spec[0][0][2].velocity = 111u;
    host_spec[0][0][2].roll = 1u;
    gen_tracksSwitched(0x01u);
    gen_buildNow(0x01u);
    {
        pat_step_specials_t sp;

        expect(seq_stepRead(0u, 0u, 2u, &sp) == 1u && sp.note == 50u &&
               sp.velocity == 111u && sp.roll == 1u,
               "GR-2: the routed read comes from the store", sp.note,
               sp.velocity);

        /* GR-3: the store does not follow a later Pattern edit (an input
         * sus does not reach the output until the next build). */
        host_spec[0][0][2].roll = 4u;   /* sus in the input */
        expect(seq_stepRead(0u, 0u, 2u, &sp) == 1u && sp.roll == 1u,
               "GR-3: the built note keeps its own roll", sp.roll, 0u);
    }

    /* GR-4: a Pattern rel on an empty store step opens no window. */
    {
        pat_step_specials_t sp;

        expect(seq_stepRead(0u, 0u, 5u, &sp) == 0u &&
               SEQ_ROLL_IS_RATE(sp.roll) == 0u,
               "GR-4: no Pattern rel on a routed track", sp.roll, 0u);
    }

    /* GR-5: a pass-through track reads the Pattern. */
    resetAll();
    drainRequests();
    host_gen[0].type[0] = 1u;          /* ofs 0 -> pass */
    host_trig[0][0][4] = 1u;
    host_spec[0][0][4].note = 33u;
    gen_tracksSwitched(0x01u);
    gen_service();
    {
        pat_step_specials_t sp;

        expect((gen_passMask & 0x01u) != 0u &&
               seq_stepRead(0u, 0u, 4u, &sp) == 1u && sp.note == 33u,
               "GR-5: pass reads the Pattern", sp.note, 0u);
    }

    /* GR-6: ready clear reads 0 with defaults. */
    {
        pat_step_specials_t sp;

        gen_readyMask = 0u;
        expect(gen_readStep(0u, 2u, &sp) == 0u && sp.note == 63u &&
               sp.fill == 100u,
               "GR-6: not ready reads 0 with defaults", sp.note, sp.fill);
    }

    /* GR-7: ato off queues no automation count. */
    resetAll();
    drainRequests();
    host_gen[0].type[0] = 1u;          /* ato off */
    gen_tracksSwitched(0x01u);
    gen_service();
    host_region[0].address[0][1] = PAT_ADDR_SPECIALS_BIT | 1u;
    expect(seq_stepAutoCount(0u, 0u, 1u) == 0u,
           "GR-7: ato off reads no automation", 0u, 0u);

    if (failures) {
        printf("gen_engine: %d failure(s)\n", failures);
        return 1;
    }
    printf("gen_engine: GE-1..GE-15 and GR-1..GR-7 pass\n");
    return 0;
}
