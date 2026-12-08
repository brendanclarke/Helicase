/*
 * gen_arp.c - host laws GA-1 .. GA-22 for the arpeggiator (S106 P8, HG4/HG4b;
 * S106 P9: GA-15 .. GA-18, the live arp's note source gen_arpLiveNote();
 * S106 P9 follow-ups: F1 velocity per retrigger (GA-11, GA-17, GA-19), F2
 * octaves 0 .. +7 (GA-9, GA-20), F3 off in the middle of each interval
 * (raw 63; every law's interval values, GA-1, GA-12, GA-14, GA-20);
 * S106 P9 Step Multiple: the Pattern arp's repeats and their in-step
 * positions (GA-21), the aux field and the live note's mul6 (GA-22).
 *
 * What:       compiles Core/Bank/Scene/Pattern/GeneratorArp.c (included, so
 *             its static build, offset and velocity functions are reachable)
 *             over the firmware engine (GeneratorEngine.c, -DGEN_HOST_TEST,
 *             -include gen_host.h), with a host registry { off, arp }, and
 *             checks the registry row, the windows (V2-V5, Q20), the position
 *             rule (Q21), every direction's visiting order (Q22, Q23), the
 *             velocity patterns (Q24), conditions (lst), the note clamp, the
 *             pass rule and the generic Morph on the arp's fields.
 * Why:        plan HG4/HG4b: the arp is the first real type; its build is
 *             the only new playback logic in P8.
 * Inputs:     none. Outputs: one line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test gen_arp.
 * Breaks:     a rel step made exclusive (GA-2 must fail); shf's step forced
 *             to 2 (GA-7 must fail); an unsorted chord (GA-16); the Pattern
 *             arp's velocity on the window index again (GA-19); the octave
 *             repeat taken by interval (GA-9, GA-20); the in-step position
 *             dropped from the store (GA-21).
 * Affiliates: Core/Bank/Scene/Pattern/GeneratorArp.c, GeneratorEngine.c,
 *             tools/dsp_test/gen_host.h, $(GEN)/gen_arp_roll.h.
 */
#include <stdio.h>
#include <string.h>
#include "GeneratorEngine.h"
#include "GeneratorArp.c"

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

/* The arp's laws need no lane targets; gen_fieldsOfTarget() is not used. */
uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *t, uint8_t *l)
{
    (void)id; (void)t; (void)l;
    return 0u;
}

const gen_type_desc_t *const gen_hostRegistry[] = { &gen_typeOff, &gen_typeArp };
const uint8_t gen_hostRegistryCount = 2u;

/*
 * Raw interval values (S106 P9 F3, GEN_FIELD_OFF_MID): 63 is off, 64 the
 * root; IV(n) is the raw value of n semitones.
 */
#define OFF     63u
#define IV(n)   ((uint8_t)((n) < 0 ? 63 + (n) : 64 + (n)))

static int failures;
#define EXPECT(c, ...) do { if (!(c)) { printf("FAIL %d: ", __LINE__); \
    printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

/* The laws write the host Pattern directly, so each build first marks
 * Scene 0 dirty, as pat_markSceneDirty() would (G9), then serves. */
static void build(void)
{
    unsigned i;

    gen_patternChanged(0u);
    for (i = 0u; i < 20u; i++)
        gen_service();
}

/* Track 0 on Scene 0: type arp, ato on; lanes from the field values. */
static uint8_t host_mul;    /* S109: mul in lane 4's low bits */
static void setLanes(uint8_t in1, uint8_t in2, uint8_t in3, uint8_t oct,
                     uint8_t nln, uint8_t dir, uint8_t vel)
{
    host_gen[0].type[0] = (uint8_t)(0x81u | (vel << GEN_AUX_SHIFT));
    host_gen[0].lane[0][0] = in1;
    host_gen[0].lane[0][1] = in2;
    host_gen[0].lane[0][2] = in3;
    host_gen[0].lane[0][3] = (uint8_t)((oct << 4) | nln);
    host_gen[0].lane[0][4] = (uint8_t)((dir << 4) | host_mul);
    memcpy(host_gen[0].lane_morph[0], host_gen[0].lane[0], GEN_LANES);
    gen_sceneSettingChanged(0u, 0u);
}

/* S109 Step Multiple: lane 4's low bits (gen_arpMulNames[] index), keeping
 * the dir and the arp / ato bits. */
static void setMul(uint8_t idx)
{
    host_mul = (uint8_t)(idx & 0x0Fu);
    host_gen[0].lane[0][4] =
        (uint8_t)((host_gen[0].lane[0][4] & 0xF0u) | host_mul);
    memcpy(host_gen[0].lane_morph[0], host_gen[0].lane[0], GEN_LANES);
    gen_sceneSettingChanged(0u, 0u);
}

static void input(uint8_t s, uint8_t rlt, uint8_t note)
{
    host_trig[0][0][s] = 1u;
    host_spec[0][0][s].roll = rlt;
    host_spec[0][0][s].note = note;
}

static void relStep(uint8_t s, uint8_t fill)
{
    host_region[0].address[0][s] |= PAT_ADDR_SPECIALS_BIT;
    host_spec[0][0][s].roll = SEQ_ROLL_REL;
    host_spec[0][0][s].fill = fill;
}

int main(void)
{
    pat_step_specials_t sp;
    unsigned s;

    memset(host_gen, 0, sizeof(host_gen));
    host_resetPatterns();

    /* GA-1: the registry row (Q10, Q12, §3.1/§3.2). */
    EXPECT(gen_typeCount() == 2u && gen_typeDesc(1u) == &gen_typeArp,
           "arp is type 1");
    EXPECT(gen_typeArp.field_count == 7u &&
           gen_typeArp.flags == (GEN_F_PASS_WHEN_EMPTY | GEN_F_WRAPS |
               GEN_F_LEGATO_INPUT | GEN_F_SUSTAIN_ON | GEN_F_ATO_ON),
           "arp flags %x", gen_typeArp.flags);
    EXPECT(memcmp(gen_typeArp.full8, "Arpegitr", 8) == 0, "full8");
    gen_setType(0u, 0u, GEN_TYPE_ARP, 1u);
    EXPECT(host_gen[0].type[0] == 0x81u && host_gen[0].lane[0][3] == 0x0Fu &&
           host_gen[0].lane[0][0] == OFF && host_gen[0].lane[0][1] == OFF &&
           host_gen[0].lane[0][2] == OFF && host_gen[0].lane[0][4] == 0u,
           "defaults: ato on, intervals off (63), lane3 0x0F (oct 0, nln 100)");

    /* GA-2: sus -> empty rel window, inclusive, rel len caps the last note
     * (V2, V5); notes up over 0, +4, +7. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 60u);
    relStep(7u, 40u);
    setLanes(64u, 68u, 71u, 0u, 15u, ARP_DIR_UP, 0u);
    build();
    for (s = 0u; s < 16u; s++) {
        const uint8_t t = gen_readStep(0u, (uint8_t)s, &sp);

        if (s <= 7u) {
            static const uint8_t want[8] = { 60, 64, 67, 60, 64, 67, 60, 64 };
            EXPECT(t == 1u && sp.note == want[s], "GA-2 step %u note %u", s,
                   sp.note);
            EXPECT(sp.fill == (s == 7u ? 40u : 100u), "GA-2 fill %u", sp.fill);
        } else {
            EXPECT(t == 0u, "GA-2 step %u off", s);
        }
    }

    /* GA-3: one-note windows: plain inputs, the input's len caps nln
     * (V5); nothing after them. */
    host_resetPatterns();
    host_trig[0][0][0] = 1u;
    host_trig[0][0][4] = 1u;
    host_spec[0][0][4].fill = 30u;
    setLanes(71u, OFF, OFF, 0u, 12u, ARP_DIR_UP, 0u); /* +7, nln 64 */
    build();
    EXPECT(gen_readStep(0u, 0u, &sp) == 1u && sp.note == 70u && sp.fill == 64u,
           "GA-3 plain 0");
    EXPECT(gen_readStep(0u, 4u, &sp) == 1u && sp.fill == 30u, "GA-3 cap");
    EXPECT(gen_readStep(0u, 1u, &sp) == 0u, "GA-3 one note");

    /* GA-4: the next input ends a sus window, exclusive (Q20); a lone sus
     * covers the whole loop. */
    host_resetPatterns();
    input(2u, SEQ_ROLL_SUS, 63u);
    input(6u, 0u, 63u);
    setLanes(64u, OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
    build();
    for (s = 2u; s <= 6u; s++)
        EXPECT(gen_readStep(0u, (uint8_t)s, &sp) == 1u, "GA-4 step %u", s);
    EXPECT(gen_readStep(0u, 7u, &sp) == 0u, "GA-4 plain is one note");
    host_resetPatterns();
    input(5u, SEQ_ROLL_SUS, 63u);
    build();
    for (s = 0u; s < 16u; s++)
        EXPECT(gen_readStep(0u, (uint8_t)s, &sp) == 1u, "GA-4 loop %u", s);

    /* GA-5: s-l continues the position (Q21); sus restarts. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 63u);
    input(3u, SEQ_ROLL_SL, 65u);
    relStep(5u, 100u);
    setLanes(64u, 68u, 71u, 0u, 15u, ARP_DIR_UP, 0u);
    build();
    {
        static const uint8_t want[6] = { 63, 67, 70, 65, 69, 72 };
        for (s = 0u; s < 6u; s++)
            EXPECT(gen_readStep(0u, (uint8_t)s, &sp) == 1u && sp.note == want[s],
                   "GA-5 step %u note %u", s, sp.note);
    }

    /* GA-6: a chain across the loop wrap (Q20, Q21). */
    host_resetPatterns();
    input(12u, SEQ_ROLL_SUS, 63u);
    input(2u, SEQ_ROLL_SL, 63u);
    setLanes(64u, 76u, OFF, 0u, 15u, ARP_DIR_UP, 0u); /* 0, +12 */
    build();
    {
        static const uint8_t st[6] = { 12, 13, 14, 15, 0, 1 };
        for (s = 0u; s < 6u; s++)
            EXPECT(gen_readStep(0u, st[s], &sp) == 1u &&
                   sp.note == ((s & 1u) ? 75u : 63u), "GA-6 %u", st[s]);
        EXPECT(gen_readStep(0u, 2u, &sp) == 1u && sp.note == 63u, "GA-6 s-l");
        EXPECT(gen_readStep(0u, 3u, &sp) == 1u && sp.note == 75u, "GA-6 cont");
    }

    /* GA-7: each direction visits every note once per period, N = 1..32
     * (S106 P9 F2: ARP_MAX_NOTES); shf's second pass too (Q22, Q23). */
    {
        gen_arp_seq_t q;
        uint8_t n;
        uint8_t d;
        uint8_t p;

        for (n = 1u; n <= ARP_MAX_NOTES; n++) {
            for (p = 0u; p < n; p++)
                q.up[p] = q.sorted[p] = (int16_t)p;
            q.n = n;
            q.seed = 1234u;
            for (d = 0u; d < 8u; d++) {
                const uint8_t per = (d == ARP_DIR_UD)
                    ? (uint8_t)(n > 1u ? 2u * n - 2u : 1u)
                    : (d == ARP_DIR_SKP ? (uint8_t)(2u * n) : n);
                unsigned long long seen = 0u;
                const unsigned long long all = (1ull << n) - 1ull;

                if (d == ARP_DIR_RND)
                    continue;
                q.dir = d;
                q.shfPass = q.shfOrigin = 0xFFu;
                for (p = 0u; p < per; p++)
                    seen |= 1ull << gen_arpOffset(&q, p, 3u);
                EXPECT(seen == all, "GA-7 dir %u n %u", d, n);
                if (d == ARP_DIR_SHF) {
                    seen = 0u;
                    for (p = n; p < 2u * n; p++)
                        seen |= 1ull << gen_arpOffset(&q, p, 3u);
                    EXPECT(seen == all, "GA-7 shf pass 2 n %u", n);
                }
            }
        }
        /* Known orders, N = 3 over offsets 0, 4, 7. */
        q.up[0] = q.sorted[0] = 0; q.up[1] = q.sorted[1] = 4;
        q.up[2] = q.sorted[2] = 7; q.n = 3u;
        {
            static const int16_t ud[4] = { 0, 4, 7, 4 };
            static const int16_t out[3] = { 4, 7, 0 };
            static const int16_t inw[3] = { 0, 7, 4 };
            static const int16_t skp[6] = { 0, 7, 4, 0, 7, 4 };
            q.dir = ARP_DIR_UD;
            for (p = 0u; p < 4u; p++)
                EXPECT(gen_arpOffset(&q, p, 0u) == ud[p], "GA-7 u-d %u", p);
            q.dir = ARP_DIR_OUT;
            for (p = 0u; p < 3u; p++)
                EXPECT(gen_arpOffset(&q, p, 0u) == out[p], "GA-7 out %u", p);
            q.dir = ARP_DIR_IN;
            for (p = 0u; p < 3u; p++)
                EXPECT(gen_arpOffset(&q, p, 0u) == inw[p], "GA-7 in %u", p);
            q.dir = ARP_DIR_SKP;
            for (p = 0u; p < 6u; p++)
                EXPECT(gen_arpOffset(&q, p, 0u) == skp[p], "GA-7 skp %u", p);
            q.dir = ARP_DIR_DN;
            EXPECT(gen_arpOffset(&q, 0u, 0u) == 7, "GA-7 dn starts high");
        }
    }

    /* GA-8: rnd repeats for the same inputs (AQ5 (a)). */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 60u);
    setLanes(64u, 68u, 71u, 2u, 15u, ARP_DIR_RND, ARP_VEL_RND);
    build();
    {
        uint8_t a[16];
        uint8_t v[16];

        for (s = 0u; s < 16u; s++) {
            (void)gen_readStep(0u, (uint8_t)s, &sp);
            a[s] = sp.note;
            v[s] = sp.velocity;
        }
        gen_sceneSettingChanged(0u, 0u);       /* force a rebuild */
        build();
        for (s = 0u; s < 16u; s++) {
            (void)gen_readStep(0u, (uint8_t)s, &sp);
            EXPECT(sp.note == a[s] && sp.velocity == v[s], "GA-8 step %u", s);
            EXPECT(sp.velocity >= 50u && sp.velocity <= 100u, "GA-8 vel");
        }
    }

    /* GA-9 (S106 P9 F2): oct n climbs octaves 0 .. +n; the interval set is
     * repeated in each, so a negative interval stays below its octave's
     * root: in1 0, in2 -5, oct +1 from 60 plays 60, 55, 72, 67. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 60u);
    relStep(3u, 100u);
    setLanes(IV(0), IV(-5), OFF, 1u, 15u, ARP_DIR_UP, 0u);
    build();
    {
        static const uint8_t want[4] = { 60, 55, 72, 67 };
        for (s = 0u; s < 4u; s++)
            EXPECT(gen_readStep(0u, (uint8_t)s, &sp) == 1u && sp.note == want[s],
                   "GA-9 %u -> %u", s, sp.note);
    }

    /* GA-10: conditions: c at k = 0, lst (26) after; none when c = 0. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 63u);
    host_spec[0][0][0].condition = 5u;
    relStep(3u, 100u);
    host_spec[0][0][3].condition = 9u;          /* ignored (V4) */
    setLanes(64u, OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
    build();
    (void)gen_readStep(0u, 0u, &sp);
    EXPECT(sp.condition == 5u, "GA-10 k0");
    (void)gen_readStep(0u, 1u, &sp);
    EXPECT(sp.condition == ARP_COND_LAST, "GA-10 lst");
    EXPECT(gen_readStep(0u, 3u, &sp) == 1u && sp.condition == ARP_COND_LAST,
           "GA-10 the conditional rel still ends the window there (V4)");

    /* GA-11 (Q24; S106 P9 F1): the patterns per retrigger k. rup runs over
     * ARP_VEL_RAMP (8) retriggers, so a 4-note window is its first half:
     * 25 35 46 57; rdn the reverse; h-l, tre at k; pk; zig/zag; the P8
     * one-note-window rule is gone (rup at k = 1 is 35, not v); never
     * below 1. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 63u);
    relStep(3u, 100u);
    setLanes(64u, OFF, OFF, 0u, 15u, ARP_DIR_UP, ARP_VEL_RUP);
    build();
    {
        static const uint8_t want[4] = { 25, 35, 46, 57 };
        for (s = 0u; s < 4u; s++) {
            (void)gen_readStep(0u, (uint8_t)s, &sp);
            EXPECT(sp.velocity == want[s], "GA-11 rup %u %u", s, sp.velocity);
        }
    }
    {
        static const uint8_t rup[9] = { 25, 35, 46, 57, 67, 78, 89, 100, 25 };
        static const uint8_t rdn[9] = { 100, 90, 79, 68, 58, 47, 36, 25, 100 };
        static const uint8_t pk[8] = { 25, 43, 62, 81, 100, 82, 63, 44 };
        static const uint8_t zig[4] = { 100, 35, 100, 57 };
        static const uint8_t zag[4] = { 100, 90, 100, 68 };
        uint8_t k;

        for (k = 0u; k < 9u; k++)
            EXPECT(gen_arpVelocity(ARP_VEL_RUP, 100u, k, 0u) == rup[k] &&
                   gen_arpVelocity(ARP_VEL_RDN, 100u, k, 0u) == rdn[k],
                   "GA-11 rup/rdn k%u %u %u", k,
                   gen_arpVelocity(ARP_VEL_RUP, 100u, k, 0u),
                   gen_arpVelocity(ARP_VEL_RDN, 100u, k, 0u));
        for (k = 0u; k < 8u; k++)
            EXPECT(gen_arpVelocity(ARP_VEL_PK, 100u, k, 0u) == pk[k],
                   "GA-11 pk k%u %u", k,
                   gen_arpVelocity(ARP_VEL_PK, 100u, k, 0u));
        for (k = 0u; k < 4u; k++)
            EXPECT(gen_arpVelocity(ARP_VEL_ZIG, 100u, k, 0u) == zig[k] &&
                   gen_arpVelocity(ARP_VEL_ZAG, 100u, k, 0u) == zag[k],
                   "GA-11 zig/zag k%u", k);
    }
    EXPECT(gen_arpVelocity(1u, 100u, 0u, 0u) == 100u &&
           gen_arpVelocity(1u, 100u, 1u, 0u) == 50u &&
           gen_arpVelocity(1u, 100u, 2u, 0u) == 100u, "GA-11 h-l");
    EXPECT(gen_arpVelocity(7u, 100u, 3u, 0u) == 100u &&
           gen_arpVelocity(7u, 100u, 4u, 0u) == 50u, "GA-11 tre");
    EXPECT(gen_arpVelocity(ARP_VEL_PLAYED, 90u, 5u, 0u) == 90u &&
           gen_arpVelocity(ARP_VEL_RHA, 90u, 0u, 0u) == 90u,
           "GA-11 --- and rha k0");
    EXPECT(gen_arpVelocity(1u, 1u, 1u, 0u) == 1u, "GA-11 at least 1");

    /* GA-12: pass: all intervals off (63) plays the Pattern (G22); raw 0
     * is -63 now (S106 P9 F3), not off, so it builds. */
    setLanes(OFF, OFF, OFF, 0u, 15u, 0u, 0u);
    build();
    EXPECT((gen_passMask & 1u) != 0u, "GA-12 pass");
    setLanes(0u, OFF, OFF, 0u, 15u, 0u, 0u);
    build();
    EXPECT((gen_passMask & 1u) == 0u, "GA-12 raw 0 is -63, not off");

    /* GA-13: the note clamps to 0..127. */
    host_resetPatterns();
    input(0u, 0u, 120u);
    setLanes(127u, OFF, OFF, 3u, 15u, ARP_DIR_DN, 0u); /* +63, oct +3 */
    build();
    EXPECT(gen_readStep(0u, 0u, &sp) == 1u && sp.note == 127u, "GA-13 clamp");

    /* GA-14 (HG4b): the generic Morph on the arp's fields (P6 §4.5):
     * intervals step, dir switches at 50 %. S106 P9: intervals step in
     * semitones, so -2 -> +2 at 100/255 lands on 0 (raw 64), never on off
     * (raw 63, which a raw-value step gives); off on one side switches at
     * 50 %; oct steps (F2, Q13). */
    {
        uint8_t lane[GEN_LANES];

        setLanes(64u, OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        host_gen[0].lane_morph[0][0] = 76u;                 /* +12 */
        host_gen[0].lane_morph[0][3] = (uint8_t)((6u << 4) | 15u);
        host_gen[0].lane_morph[0][4] = (uint8_t)(ARP_DIR_SHF << 4);
        host_amount[0][0] = 128u;
        gen_effectiveLanes(0u, 0u, lane);
        EXPECT(lane[0] == 70u, "GA-14 interval half way %u", lane[0]);
        EXPECT((lane[3] >> 4) == 3u, "GA-14 oct steps %u", lane[3] >> 4);
        EXPECT((lane[4] >> 4) == ARP_DIR_SHF, "GA-14 dir switches at 50 %%");
        setLanes(IV(-2), OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        host_gen[0].lane_morph[0][0] = IV(2);
        host_amount[0][0] = 100u;
        gen_effectiveLanes(0u, 0u, lane);
        EXPECT(lane[0] == IV(0), "GA-14 -2 -> +2 passes 0, not off: %u",
               lane[0]);
        setLanes(OFF, OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        host_gen[0].lane_morph[0][0] = IV(7);
        gen_effectiveLanes(0u, 0u, lane);
        EXPECT(lane[0] == OFF, "GA-14 off holds below 50 %%");
        host_amount[0][0] = 128u;
        gen_effectiveLanes(0u, 0u, lane);
        EXPECT(lane[0] == IV(7), "GA-14 off switches at 50 %%");
        host_amount[0][0] = 0u;
    }

    /* GA-15 (S106 P9, W2): one live key = the root + the lane intervals,
     * in the dir order; vel and nln from the lanes. */
    {
        gen_arp_live_note_t o;
        const uint8_t k1[1] = { 60u };

        host_resetPatterns();
        setLanes(64u, 68u, 71u, 0u, 15u, ARP_DIR_UP, 0u);
        EXPECT(gen_arpLiveNote(0u, k1, 1u, 90u, 0u, &o) == 1u &&
               o.note == 60u && o.vel == 90u && o.fill == 100u, "GA-15 p0");
        EXPECT(gen_arpLiveNote(0u, k1, 1u, 90u, 2u, &o) == 1u && o.note == 67u,
               "GA-15 p2");
        EXPECT(gen_arpLiveNote(0u, k1, 1u, 90u, 3u, &o) == 1u && o.note == 60u,
               "GA-15 p3 wraps");

        /* GA-16 (Q2 (b)): a single key with every interval off passes; two
         * or more keys are the notes, root = the lowest of the first four
         * in press order. */
        setLanes(OFF, OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        EXPECT(gen_arpLiveNote(0u, k1, 1u, 90u, 0u, &o) == 0u, "GA-16 pass");
        {
            const uint8_t chord[3] = { 67u, 60u, 64u };
            const uint8_t five[5] = { 72u, 60u, 64u, 67u, 55u };
            static const uint8_t want3[3] = { 60u, 64u, 67u };
            static const uint8_t want4[4] = { 60u, 64u, 67u, 72u };
            uint8_t p;

            for (p = 0u; p < 3u; p++)
                EXPECT(gen_arpLiveNote(0u, chord, 3u, 90u, p, &o) == 1u &&
                       o.note == want3[p], "GA-16 chord p%u -> %u", p, o.note);
            for (p = 0u; p < 4u; p++)
                EXPECT(gen_arpLiveNote(0u, five, 5u, 90u, p, &o) == 1u &&
                       o.note == want4[p], "GA-16 first four p%u -> %u", p,
                       o.note);
        }

        /* GA-17 (S106 P9 F1): the vel pattern runs on the position p, not
         * on the period: rup over a three-note chord climbs across eight
         * retriggers (25 .. 100), then again; one key with one interval
         * (N = 1) alternates under h-l (P9 played v at N = 1). */
        setLanes(OFF, OFF, OFF, 0u, 15u, ARP_DIR_UP, ARP_VEL_RUP);
        {
            const uint8_t chord[3] = { 60u, 64u, 67u };
            static const uint8_t wantV[9] = { 25u, 35u, 46u, 57u, 67u, 78u,
                                              89u, 100u, 25u };
            uint8_t p;

            for (p = 0u; p < 9u; p++)
                EXPECT(gen_arpLiveNote(0u, chord, 3u, 100u, p, &o) == 1u &&
                       o.vel == wantV[p], "GA-17 p%u vel %u", p, o.vel);
        }
        setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 1u /* h-l */);
        {
            uint8_t p;

            for (p = 0u; p < 4u; p++)
                EXPECT(gen_arpLiveNote(0u, k1, 1u, 100u, p, &o) == 1u &&
                       o.note == 60u && o.vel == ((p & 1u) ? 50u : 100u),
                       "GA-17 N = 1 h-l p%u vel %u", p, o.vel);
        }

        /* GA-18: a track that is not arp gives nothing; a chord's span is
         * capped at +63 (G20, the field limit). */
        EXPECT(gen_arpLiveNote(1u, k1, 1u, 90u, 0u, &o) == 0u, "GA-18 not arp");
        setLanes(OFF, OFF, OFF, 0u, 15u, ARP_DIR_DN, 0u);
        {
            const uint8_t wide[2] = { 0u, 127u };

            EXPECT(gen_arpLiveNote(0u, wide, 2u, 90u, 0u, &o) == 1u &&
                   o.note == 63u, "GA-18 span cap %u", o.note);
        }
    }

    /* GA-19 (S106 P9 F1, Q15): the Pattern arp's velocity counts notes in
     * the loop, so consecutive plain steps (one-note windows) alternate
     * under h-l: 100 50 100 50 (P8 played v on every one-note window). */
    host_resetPatterns();
    for (s = 0u; s < 4u; s++)
        input((uint8_t)s, 0u, 60u);
    setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 1u /* h-l */);
    build();
    for (s = 0u; s < 4u; s++)
        EXPECT(gen_readStep(0u, (uint8_t)s, &sp) == 1u &&
               sp.velocity == ((s & 1u) ? 50u : 100u),
               "GA-19 plain step %u vel %u", s, sp.velocity);

    /* GA-20 (S106 P9 F2, F3): oct +7 over one interval is eight octaves
     * (N = 8): 24, 36, .. 108 from 24; a live chord of four keys at oct +7
     * is N = 32 (ARP_MAX_NOTES), its last note 7 octaves over the top key;
     * the interval text: off, -NN, the root "  0" (Q14), +NN; oct names. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 24u);
    setLanes(IV(0), OFF, OFF, 7u, 15u, ARP_DIR_UP, 0u);
    build();
    for (s = 0u; s < 8u; s++)
        EXPECT(gen_readStep(0u, (uint8_t)s, &sp) == 1u &&
               sp.note == (uint8_t)(24u + 12u * s), "GA-20 oct %u -> %u", s,
               sp.note);
    {
        gen_arp_live_note_t o;
        const uint8_t c4[4] = { 24u, 28u, 31u, 35u };

        EXPECT(gen_arpLiveNote(0u, c4, 4u, 90u, 31u, &o) == 1u &&
               o.note == 35u + 84u, "GA-20 chord p31 -> %u", o.note);
        EXPECT(gen_arpLiveNote(0u, c4, 4u, 90u, 32u, &o) == 1u &&
               o.note == 24u, "GA-20 chord wraps at 32 -> %u", o.note);
    }
    {
        char t[3];

        gen_fieldText3(&gen_arpFields[ARP_F_IN1], OFF, t);
        EXPECT(memcmp(t, "off", 3) == 0, "GA-20 63 shows off");
        gen_fieldText3(&gen_arpFields[ARP_F_IN1], IV(0), t);
        EXPECT(memcmp(t, "  0", 3) == 0, "GA-20 the root shows   0");
        gen_fieldText3(&gen_arpFields[ARP_F_IN1], IV(-1), t);
        EXPECT(memcmp(t, "- 1", 3) == 0, "GA-20 62 shows - 1");
        gen_fieldText3(&gen_arpFields[ARP_F_IN1], 0u, t);
        EXPECT(memcmp(t, "-63", 3) == 0, "GA-20 0 shows -63");
        gen_fieldText3(&gen_arpFields[ARP_F_IN1], 127u, t);
        EXPECT(memcmp(t, "+63", 3) == 0, "GA-20 127 shows +63");
        gen_fieldText3(&gen_arpFields[ARP_F_OCT], 7u, t);
        EXPECT(memcmp(t, " +7", 3) == 0, "GA-20 oct 7 shows +7");
    }

    /* GA-21 (S106 P9 Step Multiple, §10.6): a sus..rel window of 8 steps
     * repeats every M steps; each note sits on step floor(k M) with its
     * fraction as micro-timing (the condition slot's position bits). The
     * steps between repeats have no trigger; the rel caps the note on its
     * step; the sequence advances per note, not per step; a plain input is
     * one note whatever M. */
    {
        static const struct {
            uint8_t idx;
            uint8_t on[8];      /* 0xFF = no trigger, else the timing */
        } ga21[] = {
            { 2u, { 0u, 50u, 0xFFu, 0u, 50u, 0xFFu, 0u, 50u } },   /* 1d */
            { 1u, { 0u, 34u, 67u, 0xFFu, 0u, 34u, 67u, 0xFFu } },  /* 2t */
            { 6u, { 0u, 0xFFu, 0xFFu, 0xFFu, 50u, 0xFFu, 0xFFu, 0xFFu } } /* 3d */
        };
        uint8_t m;

        for (m = 0u; m < 3u; m++) {
            host_resetPatterns();
            input(0u, SEQ_ROLL_SUS, 60u);
            relStep(7u, 40u);
            setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
            setMul(ga21[m].idx);
            build();
            for (s = 0u; s < 8u; s++) {
                const uint8_t t = gen_readStep(0u, (uint8_t)s, &sp);

                if (ga21[m].on[s] == 0xFFu) {
                    EXPECT(t == 0u, "GA-21 mul %u step %u has no repeat",
                           ga21[m].idx, s);
                } else {
                    EXPECT(t == 1u && sp.timing == ga21[m].on[s] &&
                           sp.condition == 0u &&
                           (((sp.flags & PAT_SPECIAL_TIMING_BIT) != 0u) ==
                            (ga21[m].on[s] != 0u)),
                           "GA-21 mul %u step %u timing %u", ga21[m].idx, s,
                           sp.timing);
                }
            }
        }
        /* The rel caps the note on its step (1d: step 7 at a half). */
        host_resetPatterns();
        input(0u, SEQ_ROLL_SUS, 60u);
        relStep(7u, 40u);
        setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        setMul(2u);
        build();
        EXPECT(gen_readStep(0u, 7u, &sp) == 1u && sp.fill == 40u &&
               sp.timing == 50u, "GA-21 the rel caps its step's note %u",
               sp.fill);
        /* Per note, not per step: 0, +12, +7 under 3 is 60, 72, 67 on steps
         * 0, 3, 6 (per step it would be 60, 60, 60). */
        setLanes(IV(0), IV(12), IV(7), 0u, 15u, ARP_DIR_UP, 0u);
        setMul(5u);
        build();
        EXPECT(gen_readStep(0u, 0u, &sp) == 1u && sp.note == 60u &&
               gen_readStep(0u, 3u, &sp) == 1u && sp.note == 72u &&
               gen_readStep(0u, 6u, &sp) == 1u && sp.note == 67u,
               "GA-21 the sequence advances per note");
        /* A condition keeps its value under the position bits. */
        host_resetPatterns();
        input(0u, SEQ_ROLL_SUS, 60u);
        host_spec[0][0][0].condition = 5u;
        relStep(7u, 100u);
        setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        setMul(2u);
        build();
        EXPECT(gen_readStep(0u, 0u, &sp) == 1u && sp.condition == 5u &&
               gen_readStep(0u, 1u, &sp) == 1u &&
               sp.condition == ARP_COND_LAST && sp.timing == 50u,
               "GA-21 condition and position share the slot");
        /* A plain input is one note whatever the multiple. */
        host_resetPatterns();
        input(0u, 0u, 60u);
        setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        setMul(6u);
        build();
        EXPECT(gen_readStep(0u, 0u, &sp) == 1u && sp.timing == 0u &&
               gen_readStep(0u, 4u, &sp) == 0u, "GA-21 a plain input");
    }

    /* GA-22 (S109): the aux field is the velocity pattern (16 values); the
     * Step Multiple is lane 4's low bits (seven values in length order); the
     * live note carries mul6 from the lane; a stored value past the count
     * reads as the last. */
    {
        gen_arp_live_note_t o;
        const uint8_t k1[1] = { 60u };
        static const uint8_t want6[7] = { 6u, 8u, 9u, 12u, 16u, 18u, 27u };
        const gen_field_desc_t *mul = &gen_arpFields[ARP_F_MUL];
        char t[3];
        uint8_t m;

        EXPECT(gen_typeArp.aux == &gen_arpAux && gen_arpAux.count == 16u &&
               gen_arpAux.def == 0u && strcmp(gen_arpAux.name3, "vel") == 0,
               "GA-22 the aux descriptor is vel");
        EXPECT(mul->lane == 4u && mul->count == 7u &&
               (mul->flags & GEN_FIELD_ORDERED) != 0u &&
               strcmp(mul->name3, "mul") == 0, "GA-22 mul is lane 4, ordered");
        gen_fieldText3(mul, 1u, t);
        EXPECT(memcmp(t, " 2t", 3) == 0, "GA-22 1 shows 2t");
        gen_fieldText3(mul, 6u, t);
        EXPECT(memcmp(t, " 3d", 3) == 0, "GA-22 6 shows 3d");
        host_resetPatterns();
        setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        for (m = 0u; m < 7u; m++) {
            setMul(m);
            EXPECT(gen_arpLiveNote(0u, k1, 1u, 90u, 0u, &o) == 1u &&
                   o.mul6 == want6[m], "GA-22 mul %u -> mul6 %u", m, o.mul6);
        }
        setMul(12u);
        EXPECT(gen_arpLiveNote(0u, k1, 1u, 90u, 0u, &o) == 1u && o.mul6 == 27u,
               "GA-22 a stored 12 reads as 3d");
        setMul(0u);
    }

    /* GEN-SWAP (S109): mul comes from the lane, vel from the aux: changing
     * the aux velocity leaves mul6 alone, changing the lane multiple moves
     * it. GEN-SEED: the arp's seed ignores lane 4's low bits; a 0 mask is
     * the S106 formula. */
    {
        gen_arp_live_note_t o;
        const uint8_t k1[1] = { 60u };
        uint8_t a[GEN_LANES] = { 1u, 2u, 3u, 0x10u, 0x30u };
        uint8_t b[GEN_LANES];

        host_resetPatterns();
        setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 0u);
        setMul(3u);
        EXPECT(gen_arpLiveNote(0u, k1, 1u, 90u, 0u, &o) == 1u && o.mul6 == 12u,
               "GEN-SWAP mul from the lane");
        setLanes(IV(0), OFF, OFF, 0u, 15u, ARP_DIR_UP, 7u);
        EXPECT(gen_arpLiveNote(0u, k1, 1u, 90u, 0u, &o) == 1u && o.mul6 == 12u,
               "GEN-SWAP the aux vel leaves mul6 alone");
        memcpy(b, a, sizeof(a));
        b[4] = (uint8_t)((b[4] & 0xF0u) | 5u);
        EXPECT(gen_buildSeed(&gen_typeArp, 0u, 0u, a) ==
               gen_buildSeed(&gen_typeArp, 0u, 0u, b), "GEN-SEED mul is masked");
        EXPECT(gen_buildSeed(NULL, 1u, 2u, a) ==
               (((uint32_t)1u << 24) ^ ((uint32_t)2u << 16) ^
                ((uint32_t)a[0] << 8) ^ a[1] ^ ((uint32_t)a[2] << 4) ^
                ((uint32_t)a[3] << 12) ^ ((uint32_t)a[4] << 20)),
               "GEN-SEED the S106 formula");
        b[0]++;
        EXPECT(gen_buildSeed(&gen_typeArp, 0u, 0u, a) !=
               gen_buildSeed(&gen_typeArp, 0u, 0u, b), "GEN-SEED in1 is not masked");
        setMul(0u);
    }

    printf("gen_arp: %s\n", failures ? "FAIL" : "GA-1 .. GA-22 pass");
    return failures ? 1 : 0;
}
