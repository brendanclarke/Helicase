/*
 * gen_engine.c - host laws GE-1 .. GE-17 (HP7; GE-16 S106 P9 F3: the
 * OFF_MID field decode; GE-17 S106 P9 Step Multiple: the aux field) and
 * GR-1 .. GR-9 (HP6; GR-8 S106 P9: the live arp's routed-read branch; GR-9
 * its per-step decision) for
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

/* S106 P9: the live arp mailbox and guard that the extracted seq_stepRead()
 * reads first (sequencer.c's names and widths; GR-8). */
static volatile uint8_t seq_liveArpMask;
static volatile uint8_t seq_liveArpNote[NUM_TRACKS];
static volatile uint8_t seq_liveArpVel[NUM_TRACKS];
static volatile uint8_t seq_liveArpFill[NUM_TRACKS];
static uint8_t          seq_liveArpGuard[NUM_TRACKS];
/* S106 P9 Step Multiple: the step event's decision the read returns (GR-9;
 * 0 = a note on the step, as the zeroed storage reads for GR-8). */
static uint8_t          seq_liveArpTim[NUM_TRACKS];

#include "gen_engine_seqfuncs.c"

/* ---- the test type tst: one row, one field table, one build() ---- */
/* S106 P9: tst has an aux field too (GE-17): three values, default 1. */
static const char tstAuxNames[3][4] = { "aa ", "bb ", "cc " };
static const gen_field_desc_t tstAux = {
    "aux", "Aux     ", tstAuxNames, GEN_LANE_AUX, GEN_AUX_SHIFT, 4u, 3u, 1u, 0u
};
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
    tstBuild,
    &tstAux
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
    /* S106 P9: and the aux default (tst's 1, bits 3..6). */
    expect(host_gen[0].type[0] == 0x89u, "GE-11: ato and aux come from the type",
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

    /* GE-16 (S106 P9 F3): GEN_FIELD_OFF_MID through the engine's own
     * decode. count 128: 63 is off, 0..62 = -63..-1, 64..127 = 0..+63;
     * the text is off, -NN, "  0" (no sign; Q14) and +NN; OFF_ZERO and
     * SIGNED keep their meanings (their zero shows "+ 0" with SIGNED). */
    {
        const gen_field_desc_t m = { 0, 0, 0, 0u, 0u, 7u, 128u, 63u,
                                     GEN_FIELD_ORDERED | GEN_FIELD_OFF_MID };
        const gen_field_desc_t sg = { 0, 0, 0, 0u, 0u, 7u, 128u, 0u,
                                      GEN_FIELD_SIGNED };
        char out[3];

        expect(gen_fieldIsOff(&m, 63u) && !gen_fieldIsOff(&m, 0u) &&
               !gen_fieldIsOff(&m, 64u),
               "GE-16: OFF_MID: only 63 is off", 0u, 0u);
        expect(gen_fieldNumber(&m, 0u) == -63 && gen_fieldNumber(&m, 62u) == -1 &&
               gen_fieldNumber(&m, 64u) == 0 && gen_fieldNumber(&m, 127u) == 63,
               "GE-16: OFF_MID numbers", (unsigned)(gen_fieldNumber(&m, 62u) + 100),
               (unsigned)(gen_fieldNumber(&m, 0u) + 100));
        expect(gen_fieldIsOff(&tstFields[0], 0u) &&
               !gen_fieldIsOff(&tstFields[0], 63u) &&
               gen_fieldNumber(&sg, 64u) == 0 && gen_fieldNumber(&sg, 59u) == -5,
               "GE-16: OFF_ZERO and SIGNED unchanged", 0u, 0u);
        gen_fieldText3(&m, 63u, out);
        expect(memcmp(out, "off", 3) == 0, "GE-16: 63 shows off", out[0], 0u);
        gen_fieldText3(&m, 64u, out);
        expect(memcmp(out, "  0", 3) == 0, "GE-16: 64 shows   0", out[0], 0u);
        gen_fieldText3(&m, 62u, out);
        expect(memcmp(out, "- 1", 3) == 0, "GE-16: 62 shows - 1", out[2], 0u);
        gen_fieldText3(&m, 76u, out);
        expect(memcmp(out, "+12", 3) == 0, "GE-16: 76 shows +12", out[1], 0u);
        gen_fieldText3(&sg, 64u, out);
        expect(memcmp(out, "+ 0", 3) == 0, "GE-16: SIGNED 0 keeps + 0", out[0], 0u);
    }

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

    /* GR-8 (S106 P9, W3): an armed live arp reads first - a trigger with
     * the mailbox's note, velocity and len and nothing else, ahead of the
     * generator store and the Pattern - and inside the guard an empty step;
     * disarmed, the routed read is as before. */
    resetAll();
    host_trig[0][2][5] = 1u;
    host_spec[0][2][5].note = 40u;
    host_spec[0][2][5].roll = 10u;            /* a stored sus */
    {
        pat_step_specials_t sp;

        seq_liveArpMask = 0x04u;
        seq_liveArpNote[2] = 72u;
        seq_liveArpVel[2] = 88u;
        seq_liveArpFill[2] = 30u;
        seq_liveArpGuard[2] = 0u;
        expect(seq_stepRead(2u, 0u, 5u, &sp) == 1u && sp.note == 72u &&
               sp.velocity == 88u && sp.fill == 30u && sp.roll == 0u &&
               sp.condition == 0u,
               "GR-8: the mailbox, not the Pattern's sus", sp.note, sp.roll);
        expect(seq_stepRead(2u, 0u, 6u, &sp) == 1u && sp.note == 72u,
               "GR-8: every step reads the mailbox", sp.note, 0u);
        seq_liveArpGuard[2] = 5u;
        expect(seq_stepRead(2u, 0u, 5u, &sp) == 0u,
               "GR-8: inside the guard the step is empty", 0u, 0u);
        seq_liveArpMask = 0u;
        seq_liveArpGuard[2] = 0u;
        expect(seq_stepRead(2u, 0u, 5u, &sp) == 1u && sp.note == 40u &&
               sp.roll == 10u, "GR-8: disarmed reads the Pattern", sp.note,
               sp.roll);
    }

    /* GR-9 (S106 P9 Step Multiple): the read returns the step event's
     * decision: no note -> an empty step; a note with a position -> the
     * trigger with that micro-timing (and its flag); timing 0 -> no flag. */
    resetAll();
    {
        pat_step_specials_t sp;

        seq_liveArpMask = 0x04u;
        seq_liveArpGuard[2] = 0u;
        seq_liveArpTim[2] = SEQ_LIVE_ARP_NO_NOTE;
        expect(seq_stepRead(2u, 0u, 3u, &sp) == 0u,
               "GR-9: no repeat in this step reads empty", 0u, 0u);
        seq_liveArpTim[2] = 50u;
        expect(seq_stepRead(2u, 0u, 3u, &sp) == 1u && sp.timing == 50u &&
               (sp.flags & PAT_SPECIAL_TIMING_BIT) != 0u,
               "GR-9: a repeat at half the step", sp.timing, sp.flags);
        seq_liveArpTim[2] = 0u;
        expect(seq_stepRead(2u, 0u, 3u, &sp) == 1u && sp.timing == 0u &&
               (sp.flags & PAT_SPECIAL_TIMING_BIT) == 0u,
               "GR-9: on the step: no timing", sp.timing, sp.flags);
        seq_liveArpMask = 0u;
    }

    /* GE-17 (S106 P9 Step Multiple): the aux field lives in the type byte's
     * bits 3..6: the type id (mask 0x07) and ato survive it; gen_auxSet()
     * keeps both and clamps to the count; gen_auxGet() clamps a stored
     * value; off has no aux; the lanes (and so Morph) never see it. */
    resetAll();
    host_gen[0].type[0] = (uint8_t)(1u | GEN_ATO_BIT);
    expect(gen_auxDesc(0u, 0u) == &tstAux && gen_auxGet(0u, 0u) == 0u,
           "GE-17: tst has an aux field, stored 0", 0u, 0u);
    gen_auxSet(0u, 0u, 2u);
    expect(host_gen[0].type[0] == (uint8_t)(1u | GEN_ATO_BIT | (2u << 3)) &&
           gen_trackType(0u, 0u) == &gen_typeTst && gen_auxGet(0u, 0u) == 2u,
           "GE-17: set keeps the id and ato", host_gen[0].type[0], 0u);
    gen_auxSet(0u, 0u, 9u);
    expect(gen_auxGet(0u, 0u) == 2u, "GE-17: set clamps to count - 1",
           gen_auxGet(0u, 0u), 0u);
    host_gen[0].type[0] = (uint8_t)(1u | (7u << 3));
    expect(gen_auxGet(0u, 0u) == 2u && gen_trackType(0u, 0u) == &gen_typeTst,
           "GE-17: a stored value past the count reads clamped", 0u, 0u);
    host_gen[0].type[0] = 0u;
    gen_auxSet(0u, 0u, 1u);
    expect(gen_auxDesc(0u, 0u) == 0 && host_gen[0].type[0] == 0u,
           "GE-17: off has no aux and is left alone", host_gen[0].type[0], 0u);

    if (failures) {
        printf("gen_engine: %d failure(s)\n", failures);
        return 1;
    }
    printf("gen_engine: GE-1..GE-17 and GR-1..GR-9 pass\n");
    return 0;
}
