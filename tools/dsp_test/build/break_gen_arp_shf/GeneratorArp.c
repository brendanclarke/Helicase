/*
 * Core/Bank/Scene/Pattern/GeneratorArp.c - the arpeggiator generator type.
 *
 *  Created on: S106 P8 (2026-11-30)
 * -----------------------------------------------------------------------------
 *  Copyright 2026 Brendan Clarke
 * -----------------------------------------------------------------------------
 *  This file is part of the LXR02 Open-Source software.
 * -----------------------------------------------------------------------------
 *
 * The arpeggiator, `arp` / `Arpegitr` (S106 P8; S106 P6 §3.3, §4).
 *
 * What: one generator type, as data plus one build (S106 P7 C2): the field
 * table (seven fields in five lanes), the value names, the registry row
 * gen_typeArp, and gen_arpBuild(), which turns the track's Pattern (its
 * input) into the generator store's triggers and four specials.
 *   - Input: every active step 0..Lt-1 of the track's Pattern on its played
 *     Scene. A sus/s-l input opens a window to the first of: the next input
 *     (exclusive), an empty rel step (inclusive), itself after a full loop.
 *     Every other input (plain, a rate, leg, an active rel) is a one-note
 *     window. Windows never overlap (P8 Q20).
 *   - Sequence: the set intervals (in1 in2 in3) over the oct set, in the dir
 *     order (up dn u-d out in skp rnd shf; P8 Q22, Q23). One arp note per
 *     track step; the track's scale sets the rate.
 *   - Position: plain, rate, sus and active-rel inputs restart at 0; a
 *     leg/s-l input that ends an open window continues its position; a
 *     leg/s-l input with no open window restarts (P8 Q21).
 *   - Output note k of a window: trigger; note = r + offset, clamped 0..127;
 *     velocity = the vel pattern (P8 Q24), at least 1; len = the nln percent,
 *     capped by the input's len on a one-note window and by the rel step's
 *     len on a window's last note at a rel (V5); condition = the input's at
 *     k = 0, then lst (26) when it is set; rlt 0.
 * Why: the engine is type-agnostic (GeneratorEngine.c); a type is a file of
 * its own, so later types add files, not engine branches (S106 P8 Q1).
 * Inputs: gen_build_ctx_t (GeneratorEngine.h): track, played Scene, Lt,
 * effective lanes, seed; Pattern reads through gen_readInput(),
 * gen_relMask() and pat_isStepActive() only.
 * Outputs: ctx->trig bits and ctx->spec rows in this row's slot order
 * (note, velocity, fill, condition). gen_rebuildTrack() publishes them.
 * Cost: one specials read per input (two for leg/s-l inputs ahead of the
 * first reset input) and one per window-ending rel step; O(Lt) bitmap walks;
 * 30 B of locals for the sequence. Foreground only (gen_service(),
 * gen_buildNow()); never TIM3, never the render.
 * Affiliates: GeneratorEngine.c (registry, pass test, publish, Morph from
 * the field flags), sequencer.c (seq_firePlainStep(): a generated step is a
 * plain step whose len opens seq_lenStart(); seq_conditionEval() 26 = lst),
 * menu.c (the Generator page shows the field table), LiveRecord.c (V6 reads
 * GEN_F_LEGATO_INPUT).
 */
#include "GeneratorEngine.h"
#include "PatternData.h"
#include "sequencer.h"
#include <string.h>

/* Up to 3 intervals x 5 octaves (`+-2`): the longest sequence list. */
#define ARP_MAX_NOTES   15u
/* The lst condition (seq_conditionEval(): 26 fires when the track's last
 * conditional step fired). Every note after k = 0 of a conditional window. */
#define ARP_COND_LAST   26u
/* Independent salts for the seeded draws (AQ5 (a)); any distinct values. */
#define ARP_SALT_DIR    0x6A09E667u
#define ARP_SALT_SHF_A  0xBB67AE85u
#define ARP_SALT_SHF_B  0x3C6EF372u
#define ARP_SALT_VEL    0xA54FF53Au
#define ARP_SALT_ACC    0x510E527Fu

/* Field indices: the page order (S106 P6 §3.2). */
enum {
    ARP_F_IN1 = 0u, ARP_F_IN2, ARP_F_IN3, ARP_F_OCT, ARP_F_DIR, ARP_F_VEL,
    ARP_F_NLN, ARP_F_COUNT
};

/* dir values (P8 Q22, Q23; plan §3.4). */
enum {
    ARP_DIR_UP = 0u, ARP_DIR_DN, ARP_DIR_UD, ARP_DIR_OUT, ARP_DIR_IN,
    ARP_DIR_SKP, ARP_DIR_RND, ARP_DIR_SHF
};

/* vel values (P8 Q24; plan §3.4): 1..8 are mask patterns. */
enum {
    ARP_VEL_PLAYED = 0u, ARP_VEL_MASK_LAST = 8u, ARP_VEL_ZIG = 9u,
    ARP_VEL_ZAG, ARP_VEL_RUP, ARP_VEL_RDN, ARP_VEL_PK, ARP_VEL_RHA,
    ARP_VEL_RND
};

/* Value names, three characters each (gen_fieldText3() copies them). */
static const char gen_arpOctNames[8][4] = {
    "  0", " +1", " +2", " +3", " -1", " -2", "+-1", "+-2"
};
static const char gen_arpDirNames[8][4] = {
    "up ", "dn ", "u-d", "out", "in ", "skp", "rnd", "shf"
};
static const char gen_arpVelNames[16][4] = {
    "---", "h-l", "l-h", "hll", "hhl", "lhl", "hl3", "tre",
    "cin", "zig", "zag", "rup", "rdn", "pk ", "rha", "rnd"
};
static const char gen_arpNlnNames[16][4] = {
    "  1", "  2", "  3", "  5", "  8", " 12", " 17", " 23",
    " 29", " 37", " 45", " 54", " 64", " 75", " 87", "100"
};

/* nln: percent of a step for each index (the step's len special). */
static const uint8_t gen_arpNlnPct[16] = {
    1u, 2u, 3u, 5u, 8u, 12u, 17u, 23u, 29u, 37u, 45u, 54u, 64u, 75u, 87u, 100u
};
/* oct: the lowest octave and the octave count of each set. */
static const int8_t gen_arpOctLo[8] = { 0, 0, 0, 0, -1, -2, -1, -2 };
static const uint8_t gen_arpOctCount[8] = { 1u, 2u, 3u, 4u, 2u, 3u, 3u, 5u };
/*
 * vel 1..8: { cycle length, mask }; bit k of the mask set = the high
 * velocity at k mod length. h-l l-h hll hhl lhl hl3, then tresillo
 * (H L L H L L H L = 0x49) and cinquillo (H L H H L H H L = 0x6D).
 */
static const uint8_t gen_arpVelMask[8][2] = {
    { 2u, 0x01u }, { 2u, 0x02u }, { 3u, 0x01u }, { 3u, 0x03u },
    { 3u, 0x02u }, { 4u, 0x01u }, { 8u, 0x49u }, { 8u, 0x6Du }
};

/*
 * The field table (S106 P6 §3.3, D8; P8 Q12 defaults).
 * in1..in3: lanes 0..2, 7 bits, 0 = off, 64 = the root (SIGNED shows
 * v - 64); oct/nln share lane 3, dir/vel share lane 4 (no field spans two
 * lanes). Defaults: intervals off (a new arp passes through), oct 0,
 * dir up, vel --- (as played), nln 100 (one step). Morph follows the flags
 * (GeneratorEngine.c gen_morphLanes()): intervals and nln step, the rest
 * switch at 50 %.
 */
static const gen_field_desc_t gen_arpFields[ARP_F_COUNT] = {
    { "in1", "Intrvl 1", 0, 0u, 0u, 7u, 128u, 0u,
      GEN_FIELD_ORDERED | GEN_FIELD_OFF_ZERO | GEN_FIELD_SIGNED },
    { "in2", "Intrvl 2", 0, 1u, 0u, 7u, 128u, 0u,
      GEN_FIELD_ORDERED | GEN_FIELD_OFF_ZERO | GEN_FIELD_SIGNED },
    { "in3", "Intrvl 3", 0, 2u, 0u, 7u, 128u, 0u,
      GEN_FIELD_ORDERED | GEN_FIELD_OFF_ZERO | GEN_FIELD_SIGNED },
    { "oct", "Octaves ", gen_arpOctNames, 3u, 4u, 3u, 8u, 0u, 0u },
    { "dir", "Directn ", gen_arpDirNames, 4u, 4u, 3u, 8u, 0u, 0u },
    { "vel", "Velocity", gen_arpVelNames, 4u, 0u, 4u, 16u, 0u, 0u },
    { "nln", "NoteLen ", gen_arpNlnNames, 3u, 0u, 4u, 16u, 15u,
      GEN_FIELD_ORDERED }
};

/*
 * One build's sequence (stack only; S106 P8).
 * up: U, the semitone offsets in up order (octaves low to high, intervals as
 * entered); sorted: U low to high (out/in); n: N, 1..15; dir; seed: the
 * build seed; shf*: the shuffle pass cache (pass c of origin o -> a, b).
 */
typedef struct {
    int8_t up[ARP_MAX_NOTES];
    int8_t sorted[ARP_MAX_NOTES];
    uint8_t n;
    uint8_t dir;
    uint32_t seed;
    uint8_t shfPass;
    uint8_t shfOrigin;
    uint8_t shfA;
    uint8_t shfB;
} gen_arp_seq_t;

static uint8_t gen_arpBit(const uint8_t *mask, uint8_t s)
{
    return (uint8_t)((mask[s >> 3] >> (s & 7u)) & 1u);
}

/* Is a coprime to n (Euclid)? shf's step must be, so a pass is a permutation. */
static uint8_t gen_arpCoprime(uint8_t a, uint8_t n)
{
    while (n != 0u) {
        const uint8_t t = (uint8_t)(a % n);

        a = n;
        n = t;
    }
    return (uint8_t)(a == 1u);
}

/*
 * The offset at sequence position p (P8 Q22, Q23; plan §3.4).
 * Inputs: the sequence, position p (continues through a leg/s-l chain),
 * origin (the chain's first input step; seeds rnd and shf). Output: the
 * semitone offset (interval + 12 x octave). Every case is arithmetic on U
 * or S; out/in/shf visit each note once per period for any N 1..15.
 */
static int8_t gen_arpOffset(gen_arp_seq_t *q, uint8_t p, uint8_t origin)
{
    const uint8_t n = q->n;
    uint8_t j;

    switch (q->dir) {
    case ARP_DIR_DN:
        return q->up[n - 1u - (p % n)];
    case ARP_DIR_UD: {
        const uint8_t span = (uint8_t)((n > 1u) ? (2u * n - 2u) : 1u);

        j = (uint8_t)(p % span);
        return q->up[(j < n) ? j : (uint8_t)(2u * n - 2u - j)];
    }
    case ARP_DIR_OUT: {
        const uint8_t m = (uint8_t)((n - 1u) / 2u);

        j = (uint8_t)(p % n);
        return q->sorted[(j & 1u) ? (uint8_t)(m + (j + 1u) / 2u)
                                  : (uint8_t)(m - j / 2u)];
    }
    case ARP_DIR_IN:
        j = (uint8_t)(p % n);
        return q->sorted[(j & 1u) ? (uint8_t)(n - 1u - (j - 1u) / 2u)
                                  : (uint8_t)(j / 2u)];
    case ARP_DIR_SKP:
        j = (uint8_t)(p % (2u * n));
        return q->up[(uint8_t)((j / 2u + 2u * (j & 1u)) % n)];
    case ARP_DIR_RND:
        return q->up[gen_rand8(q->seed ^ ((uint32_t)origin << 8) ^
                               ARP_SALT_DIR, p) % n];
    case ARP_DIR_SHF: {
        const uint8_t c = (uint8_t)(p / n);

        if (c != q->shfPass || origin != q->shfOrigin) {
            const uint32_t s = q->seed ^ ((uint32_t)origin << 8);
            uint8_t count = 0u;
            uint8_t a;
            uint8_t k;

            for (a = 1u; a <= n; a++)
                count = (uint8_t)(count + gen_arpCoprime(a, n));
            k = (uint8_t)(gen_rand8(s ^ ARP_SALT_SHF_A, c) % count);
            for (a = 1u; a <= n; a++) {
                if (!gen_arpCoprime(a, n))
                    continue;
                if (k == 0u)
                    break;
                k--;
            }
            q->shfA = 2u;
            q->shfB = (uint8_t)(gen_rand8(s ^ ARP_SALT_SHF_B, c) % n);
            q->shfPass = c;
            q->shfOrigin = origin;
        }
        return q->up[(uint16_t)((uint16_t)q->shfA * (p % n) + q->shfB) % n];
    }
    default:
        return q->up[p % n];
    }
}

/*
 * The velocity of note k of a w-note window (P8 Q24; plan §3.4).
 * Inputs: pattern, the input velocity v, k, w, the window's seed. Output:
 * 1..127. H = v, L = v / 2. A one-note window plays v for every pattern
 * but rnd, so plain-step arps keep the played velocities.
 */
static uint8_t gen_arpVelocity(uint8_t pat, uint8_t v, uint8_t k, uint8_t w,
                               uint32_t vseed)
{
    const uint8_t lo = (uint8_t)((v / 2u) ? (v / 2u) : 1u);
    const uint8_t span = (uint8_t)((w > 1u) ? (w - 1u) : 1u);
    uint16_t pct = 100u;
    uint16_t out;

    if (pat == ARP_VEL_RND) {
        pct = (uint16_t)(50u + gen_rand8(vseed ^ ARP_SALT_VEL, k) % 51u);
    } else if (pat == ARP_VEL_PLAYED || w <= 1u) {
        pct = 100u;
    } else if (pat <= ARP_VEL_MASK_LAST) {
        const uint8_t *m = gen_arpVelMask[pat - 1u];

        return ((m[1] >> (k % m[0])) & 1u) ? (uint8_t)(v ? v : 1u) : lo;
    } else if (pat == ARP_VEL_RHA) {
        if (k != 0u && (gen_rand8(vseed ^ ARP_SALT_ACC, k) & 1u) == 0u)
            return lo;
    } else if (pat == ARP_VEL_PK) {
        const uint8_t mid = (uint8_t)((w - 1u) / 2u);

        if (k <= mid)
            pct = (uint16_t)(mid ? (25u + 75u * k / mid) : 100u);
        else
            pct = (uint16_t)(100u - 75u * (k - mid) / (uint8_t)(w - 1u - mid));
    } else if ((pat == ARP_VEL_ZIG || pat == ARP_VEL_ZAG) && (k & 1u) == 0u) {
        pct = 100u;
    } else if (pat == ARP_VEL_RUP || pat == ARP_VEL_ZIG) {
        pct = (uint16_t)(25u + 75u * k / span);
    } else {                                   /* rdn, zag (odd k) */
        pct = (uint16_t)(100u - 75u * k / span);
    }
    out = (uint16_t)((uint16_t)v * pct / 100u);
    if (out < 1u)
        out = 1u;
    return (uint8_t)((out > 127u) ? 127u : out);
}

/*
 * Build the arp from the track's Pattern (S106 P8; plan §3.3, §3.4).
 *
 * What: decodes the fields; builds U and S; marks the inputs and the empty
 * rel steps; finds the first reset input (any input that is not leg/s-l,
 * else the lowest input); then walks the inputs once around the loop from
 * it, giving each its window, its start position and its notes.
 * Why: one pass from a reset point makes the leg/s-l chains continue across
 * the loop wrap without a second build pass or a per-step buffer.
 * Inputs/outputs: see the file header. All intervals off never reaches here
 * (gen_passes(), GEN_F_PASS_WHEN_EMPTY); the guard returns an empty row.
 */
static void gen_arpBuild(const gen_build_ctx_t *ctx)
{
    uint8_t act[PATTERN_TRACK_BYTES];
    uint8_t rel[PATTERN_TRACK_BYTES];
    int8_t iv[3];
    gen_arp_seq_t q;
    gen_input_t in;
    const uint8_t len = ctx->len;
    uint8_t nIv = 0u;
    uint8_t oct;
    uint8_t velPat;
    uint8_t nlnPct;
    uint8_t start = 0xFFu;
    uint8_t first = 0xFFu;
    uint8_t open = 0u;          /* the last window was ended by this input */
    uint8_t carry = 0u;         /* its next position */
    uint8_t origin = 0u;        /* the chain's first input step */
    uint8_t s;
    uint8_t i;
    uint8_t j;

    for (i = ARP_F_IN1; i <= ARP_F_IN3; i++) {
        const uint8_t v = gen_fieldGet(&gen_arpFields[i], ctx->lane);

        if (v != 0u)
            iv[nIv++] = (int8_t)((int16_t)v - 64);
    }
    if (nIv == 0u || len == 0u)
        return;
    oct = gen_fieldGet(&gen_arpFields[ARP_F_OCT], ctx->lane);
    velPat = gen_fieldGet(&gen_arpFields[ARP_F_VEL], ctx->lane);
    nlnPct = gen_arpNlnPct[gen_fieldGet(&gen_arpFields[ARP_F_NLN], ctx->lane)];

    /* U (octaves low -> high, intervals as entered) and S (U sorted). */
    q.n = (uint8_t)(nIv * gen_arpOctCount[oct]);
    q.dir = gen_fieldGet(&gen_arpFields[ARP_F_DIR], ctx->lane);
    q.seed = ctx->seed;
    q.shfPass = 0xFFu;
    q.shfOrigin = 0xFFu;
    q.shfA = 1u;
    q.shfB = 0u;
    for (i = 0u; i < q.n; i++)
        q.up[i] = (int8_t)(iv[i % nIv] +
                           12 * (gen_arpOctLo[oct] + (int8_t)(i / nIv)));
    memcpy(q.sorted, q.up, q.n);
    for (i = 1u; i < q.n; i++) {
        const int8_t x = q.sorted[i];

        for (j = i; j > 0u && q.sorted[j - 1u] > x; j--)
            q.sorted[j] = q.sorted[j - 1u];
        q.sorted[j] = x;
    }

    /* The inputs, the empty rel steps, and the reset input to start from. */
    memset(act, 0, sizeof(act));
    for (s = 0u; s < len; s++)
        if (pat_isStepActive(ctx->track, s, ctx->scene))
            act[s >> 3] = (uint8_t)(act[s >> 3] | (1u << (s & 7u)));
    gen_relMask(ctx->track, ctx->scene, len, rel);
    for (s = 0u; s < len; s++) {
        if (!gen_arpBit(act, s))
            continue;
        if (first == 0xFFu)
            first = s;
        (void)gen_readInput(ctx->track, ctx->scene, s, &in);
        if (!SEQ_ROLL_LEGATO(in.rlt)) {
            start = s;
            break;
        }
    }
    if (first == 0xFFu)
        return;                                /* no input: an empty row */
    if (start == 0xFFu)
        start = first;                         /* an all-legato loop (Q21) */

    s = start;
    do {
        if (gen_arpBit(act, s)) {
            uint8_t holds;
            uint8_t w = 1u;
            uint8_t endRel = 0xFFu;
            uint8_t t = s;
            uint8_t p0 = 0u;
            uint8_t relLen = 100u;
            uint32_t vseed;
            uint8_t k;

            (void)gen_readInput(ctx->track, ctx->scene, s, &in);
            holds = (uint8_t)SEQ_ROLL_HOLDS(in.rlt);
            if (SEQ_ROLL_LEGATO(in.rlt) && open && s != start)
                p0 = carry;                    /* legato keeps the position */
            else
                origin = s;
            open = 0u;
            if (holds) {
                for (;;) {
                    t = (uint8_t)((t + 1u >= len) ? 0u : t + 1u);
                    if (t == s)
                        break;                 /* around the loop: w = Lt */
                    if (gen_arpBit(act, t)) {
                        open = 1u;             /* the next input: exclusive */
                        break;
                    }
                    w++;
                    if (gen_arpBit(rel, t)) {
                        endRel = t;            /* an empty rel: inclusive */
                        break;
                    }
                }
            }
            if (endRel != 0xFFu) {
                gen_input_t r;

                (void)gen_readInput(ctx->track, ctx->scene, endRel, &r);
                relLen = r.len;
            }
            vseed = ctx->seed ^ ((uint32_t)s << 16);
            for (k = 0u; k < w; k++) {
                const uint8_t step = (uint8_t)((s + k) % len);
                int16_t note = (int16_t)in.note +
                               gen_arpOffset(&q, (uint8_t)(p0 + k), origin);
                uint8_t fill = nlnPct;

                if (note < 0)
                    note = 0;
                if (note > 127)
                    note = 127;
                if (!holds) {
                    if (in.len < fill)
                        fill = in.len;         /* one-note window (V5) */
                } else if (k + 1u == w && endRel != 0xFFu && relLen < fill) {
                    fill = relLen;             /* the note at the rel (V5) */
                }
                ctx->spec[step][0] = (uint8_t)note;
                ctx->spec[step][1] = gen_arpVelocity(velPat, in.vel, k, w,
                                                     vseed);
                ctx->spec[step][2] = fill;
                ctx->spec[step][3] = (k == 0u) ? in.cond
                                   : (in.cond ? ARP_COND_LAST : 0u);
                ctx->trig[step >> 3] =
                    (uint8_t)(ctx->trig[step >> 3] | (1u << (step & 7u)));
            }
            carry = (uint8_t)(p0 + w);
        }
        s = (uint8_t)((s + 1u >= len) ? 0u : s + 1u);
    } while (s != start);
}

/*
 * The registry row (S106 P8; GeneratorEngine.c gen_registry[1]).
 * Flags: pass when every interval is off (G22); the build depends on the
 * effective length (windows wrap at Lt); live record writes s-l for
 * overlapping notes (V6); choosing it turns sustain mode on (V9) and ato
 * on (P8 Q12). Slot order: note, velocity, fill (len), condition.
 */
const gen_type_desc_t gen_typeArp = {
    "arp", "Arpegitr", gen_arpFields, ARP_F_COUNT,
    GEN_F_PASS_WHEN_EMPTY | GEN_F_WRAPS | GEN_F_LEGATO_INPUT |
    GEN_F_SUSTAIN_ON | GEN_F_ATO_ON,
    { PAT_SPECIAL_NOTE_BIT, PAT_SPECIAL_VEL_BIT, PAT_SPECIAL_FILL_BIT,
      PAT_SPECIAL_COND_BIT },
    gen_arpBuild
};

