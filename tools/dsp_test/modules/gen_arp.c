/*
 * gen_arp.c - host laws GA-1 .. GA-14 for the arpeggiator (S106 P8, HG4/HG4b).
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
 *             to 2 (GA-7 must fail).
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
static void setLanes(uint8_t in1, uint8_t in2, uint8_t in3, uint8_t oct,
                     uint8_t nln, uint8_t dir, uint8_t vel)
{
    host_gen[0].type[0] = 0x81u;
    host_gen[0].lane[0][0] = in1;
    host_gen[0].lane[0][1] = in2;
    host_gen[0].lane[0][2] = in3;
    host_gen[0].lane[0][3] = (uint8_t)((oct << 4) | nln);
    host_gen[0].lane[0][4] = (uint8_t)((dir << 4) | vel);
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
           host_gen[0].lane[0][0] == 0u && host_gen[0].lane[0][4] == 0u,
           "defaults: ato on, lane3 0x0F (oct 0, nln 100)");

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
    setLanes(71u, 0u, 0u, 0u, 12u, ARP_DIR_UP, 0u);   /* +7, nln 64 */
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
    setLanes(64u, 0u, 0u, 0u, 15u, ARP_DIR_UP, 0u);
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
    setLanes(64u, 76u, 0u, 0u, 15u, ARP_DIR_UP, 0u);  /* 0, +12 */
    build();
    {
        static const uint8_t st[6] = { 12, 13, 14, 15, 0, 1 };
        for (s = 0u; s < 6u; s++)
            EXPECT(gen_readStep(0u, st[s], &sp) == 1u &&
                   sp.note == ((s & 1u) ? 75u : 63u), "GA-6 %u", st[s]);
        EXPECT(gen_readStep(0u, 2u, &sp) == 1u && sp.note == 63u, "GA-6 s-l");
        EXPECT(gen_readStep(0u, 3u, &sp) == 1u && sp.note == 75u, "GA-6 cont");
    }

    /* GA-7: each direction visits every note once per period, N = 1..15;
     * shf's second pass too (Q22, Q23). */
    {
        gen_arp_seq_t q;
        uint8_t n;
        uint8_t d;
        uint8_t p;

        for (n = 1u; n <= ARP_MAX_NOTES; n++) {
            for (p = 0u; p < n; p++)
                q.up[p] = q.sorted[p] = (int8_t)p;
            q.n = n;
            q.seed = 1234u;
            for (d = 0u; d < 8u; d++) {
                const uint8_t per = (d == ARP_DIR_UD)
                    ? (uint8_t)(n > 1u ? 2u * n - 2u : 1u)
                    : (d == ARP_DIR_SKP ? (uint8_t)(2u * n) : n);
                unsigned seen = 0u;

                if (d == ARP_DIR_RND)
                    continue;
                q.dir = d;
                q.shfPass = q.shfOrigin = 0xFFu;
                for (p = 0u; p < per; p++)
                    seen |= 1u << gen_arpOffset(&q, p, 3u);
                EXPECT(seen == (1u << n) - 1u, "GA-7 dir %u n %u", d, n);
                if (d == ARP_DIR_SHF) {
                    seen = 0u;
                    for (p = n; p < 2u * n; p++)
                        seen |= 1u << gen_arpOffset(&q, p, 3u);
                    EXPECT(seen == (1u << n) - 1u, "GA-7 shf pass 2 n %u", n);
                }
            }
        }
        /* Known orders, N = 3 over offsets 0, 4, 7. */
        q.up[0] = q.sorted[0] = 0; q.up[1] = q.sorted[1] = 4;
        q.up[2] = q.sorted[2] = 7; q.n = 3u;
        {
            static const int8_t ud[4] = { 0, 4, 7, 4 };
            static const int8_t out[3] = { 4, 7, 0 };
            static const int8_t inw[3] = { 0, 7, 4 };
            static const int8_t skp[6] = { 0, 7, 4, 0, 7, 4 };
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

    /* GA-9: octave sets: +-1 over the root is -12, 0, +12. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 60u);
    relStep(2u, 100u);
    setLanes(64u, 0u, 0u, 6u, 15u, ARP_DIR_UP, 0u);
    build();
    {
        static const uint8_t want[3] = { 48, 60, 72 };
        for (s = 0u; s < 3u; s++)
            EXPECT(gen_readStep(0u, (uint8_t)s, &sp) == 1u && sp.note == want[s],
                   "GA-9 %u", s);
    }

    /* GA-10: conditions: c at k = 0, lst (26) after; none when c = 0. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 63u);
    host_spec[0][0][0].condition = 5u;
    relStep(3u, 100u);
    host_spec[0][0][3].condition = 9u;          /* ignored (V4) */
    setLanes(64u, 0u, 0u, 0u, 15u, ARP_DIR_UP, 0u);
    build();
    (void)gen_readStep(0u, 0u, &sp);
    EXPECT(sp.condition == 5u, "GA-10 k0");
    (void)gen_readStep(0u, 1u, &sp);
    EXPECT(sp.condition == ARP_COND_LAST, "GA-10 lst");
    EXPECT(gen_readStep(0u, 3u, &sp) == 1u && sp.condition == ARP_COND_LAST,
           "GA-10 the conditional rel still ends the window there (V4)");

    /* GA-11: velocity patterns (Q24): rup 25/50/75/100, h-l, tre, W = 1. */
    host_resetPatterns();
    input(0u, SEQ_ROLL_SUS, 63u);
    relStep(3u, 100u);
    setLanes(64u, 0u, 0u, 0u, 15u, ARP_DIR_UP, ARP_VEL_RUP);
    build();
    {
        static const uint8_t want[4] = { 25, 50, 75, 100 };
        for (s = 0u; s < 4u; s++) {
            (void)gen_readStep(0u, (uint8_t)s, &sp);
            EXPECT(sp.velocity == want[s], "GA-11 rup %u %u", s, sp.velocity);
        }
    }
    EXPECT(gen_arpVelocity(1u, 100u, 0u, 4u, 0u) == 100u &&
           gen_arpVelocity(1u, 100u, 1u, 4u, 0u) == 50u, "GA-11 h-l");
    EXPECT(gen_arpVelocity(7u, 100u, 3u, 8u, 0u) == 100u &&
           gen_arpVelocity(7u, 100u, 4u, 8u, 0u) == 50u, "GA-11 tre");
    EXPECT(gen_arpVelocity(2u, 100u, 0u, 1u, 0u) == 100u &&
           gen_arpVelocity(ARP_VEL_RUP, 100u, 0u, 1u, 0u) == 100u,
           "GA-11 one-note window plays v");
    EXPECT(gen_arpVelocity(1u, 1u, 1u, 4u, 0u) == 1u, "GA-11 at least 1");

    /* GA-12: pass: all intervals off plays the Pattern (G22). */
    setLanes(0u, 0u, 0u, 0u, 15u, 0u, 0u);
    build();
    EXPECT((gen_passMask & 1u) != 0u, "GA-12 pass");

    /* GA-13: the note clamps to 0..127. */
    host_resetPatterns();
    input(0u, 0u, 120u);
    setLanes(127u, 0u, 0u, 3u, 15u, ARP_DIR_DN, 0u);  /* +63, oct +3 */
    build();
    EXPECT(gen_readStep(0u, 0u, &sp) == 1u && sp.note == 127u, "GA-13 clamp");

    /* GA-14 (HG4b): the generic Morph on the arp's fields (P6 §4.5):
     * intervals step, dir switches at 50 %. */
    {
        uint8_t lane[GEN_LANES];

        setLanes(64u, 0u, 0u, 0u, 15u, ARP_DIR_UP, 0u);
        host_gen[0].lane_morph[0][0] = 76u;                 /* +12 */
        host_gen[0].lane_morph[0][4] = (uint8_t)(ARP_DIR_SHF << 4);
        host_amount[0][0] = 128u;
        gen_effectiveLanes(0u, 0u, lane);
        EXPECT(lane[0] == 70u, "GA-14 interval half way %u", lane[0]);
        EXPECT((lane[4] >> 4) == ARP_DIR_SHF, "GA-14 dir switches at 50 %%");
        host_amount[0][0] = 0u;
    }

    printf("gen_arp: %s\n", failures ? "FAIL" : "GA-1 .. GA-14 pass");
    return failures ? 1 : 0;
}

