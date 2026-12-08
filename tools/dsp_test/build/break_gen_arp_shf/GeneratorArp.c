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
 *   - Sequence: the set intervals (in1 in2 in3) repeated in each octave 0
 *     .. oct above the input (S106 P9 F2), in the dir order (up dn u-d out
 *     in skp rnd shf; P8 Q22, Q23). One arp note per track step; the
 *     track's scale sets the rate.
 *   - Position: plain, rate, sus and active-rel inputs restart at 0; a
 *     leg/s-l input that ends an open window continues its position; a
 *     leg/s-l input with no open window restarts (P8 Q21).
 *   - Step Multiple (S106 P9, the type's aux field, not automatable): a
 *     window's notes repeat every M steps (M = 1, 1 1/3, 1 1/2, 2, 2 2/3,
 *     3, 4 1/2); note k sits on step s + floor(k M) with the fraction as
 *     its micro-timing (the condition slot's position bits,
 *     GEN_SLOT_COND_POS). M = 1 is one note per step, as before.
 *   - Output note k of a window: trigger; note = r + offset, clamped 0..127;
 *     velocity = the vel pattern (P8 Q24) at the note's retrigger count in
 *     the loop (S106 P9 F1), at least 1; len = the nln percent,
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
 * about 140 B of locals for the sequence (S106 P9 F2: two int16_t lists of
 * ARP_MAX_NOTES). Foreground only (gen_service(),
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

/*
 * The longest sequence list. S106 P9 F2: oct is 0 .. +7, so the Pattern arp
 * needs 3 intervals x 8 octaves = 24 and the live arp's held chord
 * ARP_LIVE_KEYS keys x 8 octaves = 32 (gen_arpLiveNote(); Q2 (b)). skp's
 * period, 2N = 64, still fits the 8-bit position.
 */
#define ARP_LIVE_KEYS   4u
#define ARP_MAX_NOTES   32u
/*
 * The ramp patterns' cycle, in retriggers (S106 P9 F1, Q12): rup, rdn, pk,
 * and zig/zag's odd notes run over a fixed 8 retriggers (half a bar of 1/16
 * steps), whatever the sequence's length, so a one-interval arp ramps too.
 */
#define ARP_VEL_RAMP    8u
/* A live chord key's distance from the root is capped at the intervals'
 * own limit (+63 semitones; P1 G20 "within the field limits"). */
#define ARP_LIVE_SPAN   63
/*
 * Step Multiple (S106 P9; S106_P9_REVISIONS.md §10, Q18 (a)): the arp's
 * repeat interval, the type's aux field (GeneratorEngine.h GEN_AUX_MASK: not
 * a lane, so not automatable, not Morphed, no held-step value).
 *
 * What: seven lengths in length order, so the knob always lengthens one
 * way: 1, 2t (1 1/3), 1d (1 1/2), 2, 4t (2 2/3), 3, 3d (4 1/2) steps of the
 * track. gen_arpMul6[] is each in sixths of a step (every in-step position
 * is then 0, 1/3, 1/2 or 2/3). 1 is the default and the floor: the shortest
 * repeat the track can record, one trigger per step event.
 * Why the list is not the twelve n / nd / nt / ndt names: with dot = x 1.5
 * and triplet = x 2/3, 1t is shorter than a step (two notes in some steps)
 * and 1dt, 2dt, 3t, 3dt and 2d repeat straight lengths (a dotted triplet is
 * the straight value); 4t is the other triplet that lands inside steps.
 * Accessors: gen_arpBuild() (ctx->aux), gen_arpLiveNote() (mul6),
 * the Generator page (gen_typeArp.aux, PAR_GEN_AUX).
 */
#define ARP_MUL_COUNT   7u
static const char gen_arpMulNames[ARP_MUL_COUNT][4] = {
    "  1", " 2t", " 1d", "  2", " 4t", "  3", " 3d"
};
static const uint8_t gen_arpMul6[ARP_MUL_COUNT] = {
    6u, 8u, 9u, 12u, 16u, 18u, 27u
};
/*
 * A note's position inside its step, in sixths -> the store's position code
 * (GEN_SLOT_COND_POS: 0 none, 1 a third, 2 a half, 3 two thirds). The
 * lengths above only reach sixths 0, 2, 3 and 4; 1 and 5 round to the
 * nearer code for safety.
 */
static const uint8_t gen_arpPosCode[6] = { 0u, 1u, 1u, 2u, 3u, 3u };
/* The velocity pattern's names (the aux field's text). */
static const char gen_arpVelNames[16][4] = {
    "---", "h-l", "l-h", "hll", "hhl", "lhl", "hl3", "tre",
    "cin", "zig", "zag", "rup", "rdn", "pk ", "rha", "rnd"
};
/* The aux descriptor (S109: the velocity pattern; it was the Step
 * Multiple): "vel" / "Velocity" on Generator sub-page 1, not automatable,
 * not Morphed, no held-step value; 16 values fill the aux field's 4 bits. */
static const gen_field_desc_t gen_arpAux = {
    "vel", "Velocity", gen_arpVelNames, GEN_LANE_AUX, GEN_AUX_SHIFT, 4u,
    16u, 0u, 0u
};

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
    ARP_F_IN1 = 0u, ARP_F_IN2, ARP_F_IN3, ARP_F_OCT, ARP_F_DIR, ARP_F_MUL,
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

/*
 * Value names, three characters each (gen_fieldText3() copies them).
 * oct (S106 P9 F2): value n = the octaves above the played one the sequence
 * climbs through, 0 .. +7; the octave count is n + 1.
 */
static const char gen_arpOctNames[8][4] = {
    "  0", " +1", " +2", " +3", " +4", " +5", " +6", " +7"
};
static const char gen_arpDirNames[8][4] = {
    "up ", "dn ", "u-d", "out", "in ", "skp", "rnd", "shf"
};
static const char gen_arpNlnNames[16][4] = {
    "  1", "  2", "  3", "  5", "  8", " 12", " 17", " 23",
    " 29", " 37", " 45", " 54", " 64", " 75", " 87", "100"
};

/* nln: percent of a step for each index (the step's len special). */
static const uint8_t gen_arpNlnPct[16] = {
    1u, 2u, 3u, 5u, 8u, 12u, 17u, 23u, 29u, 37u, 45u, 54u, 64u, 75u, 87u, 100u
};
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
 * in1..in3: lanes 0..2, 7 bits. S106 P9 F3: off is the middle value
 * (GEN_FIELD_OFF_MID): 0..62 = -63..-1, 63 = off, 64 = 0 (the root),
 * 65..127 = +1..+63, so a knob turned from off reaches -1 or 0 first.
 * The decode is the engine's (gen_fieldIsOff(), gen_fieldNumber()).
 * oct/nln share lane 3, dir/vel share lane 4 (no field spans two lanes).
 * Defaults: intervals off (63; a new arp passes through), oct 0, dir up,
 * vel --- (as played), nln 100 (one step). Morph follows the flags
 * (GeneratorEngine.c gen_morphLanes()): intervals step in semitones (never
 * through off), oct (S106 P9 F2, Q13: one ordered scale now) and nln step,
 * the rest switch at 50 %.
 */
static const gen_field_desc_t gen_arpFields[ARP_F_COUNT] = {
    { "in1", "Intrvl 1", 0, 0u, 0u, 7u, 128u, 63u,
      GEN_FIELD_ORDERED | GEN_FIELD_OFF_MID },
    { "in2", "Intrvl 2", 0, 1u, 0u, 7u, 128u, 63u,
      GEN_FIELD_ORDERED | GEN_FIELD_OFF_MID },
    { "in3", "Intrvl 3", 0, 2u, 0u, 7u, 128u, 63u,
      GEN_FIELD_ORDERED | GEN_FIELD_OFF_MID },
    { "oct", "Octaves ", gen_arpOctNames, 3u, 4u, 3u, 8u, 0u,
      GEN_FIELD_ORDERED },
    { "dir", "Directn ", gen_arpDirNames, 4u, 4u, 3u, 8u, 0u, 0u },
    /* S109: mul (the Step Multiple) in lane 4's low bits, where vel was */
    { "mul", "StepMult", gen_arpMulNames, 4u, 0u, 4u, ARP_MUL_COUNT, 0u,
      GEN_FIELD_ORDERED },
    { "nln", "NoteLen ", gen_arpNlnNames, 3u, 0u, 4u, 16u, 15u,
      GEN_FIELD_ORDERED }
};

/*
 * One build's sequence (stack only; S106 P8).
 * up: U, the semitone offsets in up order (octaves low to high, intervals as
 * entered); sorted: U low to high (out/in); n: N, 1..ARP_MAX_NOTES; dir;
 * seed: the build seed; shf*: the shuffle pass cache (pass c of origin
 * o -> a, b).
 * S106 P9 F2: the lists are int16_t. An interval of +63 seven octaves up is
 * +147, past int8_t; notes still clamp to 0..127 where they are made.
 */
typedef struct {
    int16_t up[ARP_MAX_NOTES];
    int16_t sorted[ARP_MAX_NOTES];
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
 * semitone offset (interval + 12 x octave; int16_t since S106 P9 F2).
 * Every case is arithmetic on U or S; out/in/shf visit each note once per
 * period for any N 1..ARP_MAX_NOTES.
 */
static int16_t gen_arpOffset(gen_arp_seq_t *q, uint8_t p, uint8_t origin)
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
 * The velocity of the arp's k-th retrigger (P8 Q24; plan §3.4; S106 P9 F1).
 *
 * What: H = v, L = v / 2 (at least 1); with r = k mod ARP_VEL_RAMP:
 *   ---  v;
 *   h-l l-h hll hhl lhl hl3 tre cin: the mask bit at k mod its length;
 *   rup  25 % -> 100 % over r (25 + 75 r / 7);  rdn  the reverse;
 *   pk   25 % -> 100 % at r = 4 -> back down (25 43 62 81 100 82 63 44);
 *   zig / zag: even k plays v, odd k the rup / rdn value at r;
 *   rha  k = 0 is H, then H or L by the seeded draw at k;
 *   rnd  50..100 % by the seeded draw at k.
 * Why (S106 P9 F1): k is the retrigger count, not the note's place in a
 * window or a period. P8 scaled every pattern over its window and played v
 * for a one-note window, so a plain step, or a live arp with one interval
 * (N = 1), never changed velocity, and small N cycled the masks inside the
 * period. Now every pattern acts on every retrigger, scaled from the input
 * velocity v as its maximum (it never exceeds v).
 * Inputs: pattern 0..15, v (the input step's or the held key's), k (the
 * Pattern arp: the note's order in the loop walk; the live arp: notes since
 * the hold began), the seed (rnd, rha). Output: 1..127. No state.
 */
static uint8_t gen_arpVelocity(uint8_t pat, uint8_t v, uint8_t k,
                               uint32_t vseed)
{
    const uint8_t lo = (uint8_t)((v / 2u) ? (v / 2u) : 1u);
    const uint8_t r = (uint8_t)(k % ARP_VEL_RAMP);
    const uint8_t mid = (uint8_t)(ARP_VEL_RAMP / 2u);
    uint16_t pct = 100u;
    uint16_t out;

    if (pat == ARP_VEL_RND) {
        pct = (uint16_t)(50u + gen_rand8(vseed ^ ARP_SALT_VEL, k) % 51u);
    } else if (pat == ARP_VEL_PLAYED) {
        pct = 100u;
    } else if (pat <= ARP_VEL_MASK_LAST) {
        const uint8_t *m = gen_arpVelMask[pat - 1u];

        return ((m[1] >> (k % m[0])) & 1u) ? (uint8_t)(v ? v : 1u) : lo;
    } else if (pat == ARP_VEL_RHA) {
        if (k != 0u && (gen_rand8(vseed ^ ARP_SALT_ACC, k) & 1u) == 0u)
            return lo;
    } else if (pat == ARP_VEL_PK) {
        pct = (uint16_t)((r <= mid) ? 25u + 75u * r / mid
                                    : 100u - 75u * (r - mid) / mid);
    } else if ((pat == ARP_VEL_ZIG || pat == ARP_VEL_ZAG) && (k & 1u) == 0u) {
        pct = 100u;
    } else if (pat == ARP_VEL_RUP || pat == ARP_VEL_ZIG) {
        pct = (uint16_t)(25u + 75u * r / (ARP_VEL_RAMP - 1u));
    } else {                                   /* rdn, zag (odd k) */
        pct = (uint16_t)(100u - 75u * r / (ARP_VEL_RAMP - 1u));
    }
    out = (uint16_t)((uint16_t)v * pct / 100u);
    if (out < 1u)
        out = 1u;
    return (uint8_t)((out > 127u) ? 127u : out);
}

/*
 * Set up one sequence: U and S from a list of offsets (S106 P9; shared by
 * the Pattern build and the live arp).
 *
 * What: U = the offsets in the given order, repeated in each octave 0 .. oct
 * above the input (offset + 12 x octave; S106 P9 F2: a negative interval
 * stays below its own octave's root and moves up with it); S = U sorted low
 * to high (insertion sort, stable). N = nOfs x (oct + 1), at most
 * ARP_MAX_NOTES. Also sets dir and seed and empties the shuffle cache.
 * Why: the Pattern arp (gen_arpBuild(): the set intervals in1 in2 in3) and
 * the live arp (gen_arpLiveNote(): the lane intervals, or a held chord's
 * notes) play one sequence rule. S106 P8 built it inline in gen_arpBuild();
 * P9 moves it here unchanged, so the Pattern arp's laws (GA-1 .. GA-14)
 * hold the moved text.
 * Inputs: q (out), ofs[nOfs] (semitones, nOfs 1..ARP_LIVE_KEYS), the oct,
 * dir field values, the seed. Output: *q ready for gen_arpOffset().
 * Context: foreground (both callers). Affiliates: gen_arpOffset().
 */
static void gen_arpSeqInit(gen_arp_seq_t *q, const int8_t *ofs, uint8_t nOfs,
                           uint8_t oct, uint8_t dir, uint32_t seed)
{
    uint8_t i;
    uint8_t j;

    q->n = (uint8_t)(nOfs * (uint8_t)(oct + 1u));
    if (q->n > ARP_MAX_NOTES)
        q->n = ARP_MAX_NOTES;
    q->dir = dir;
    q->seed = seed;
    q->shfPass = 0xFFu;
    q->shfOrigin = 0xFFu;
    q->shfA = 1u;
    q->shfB = 0u;
    for (i = 0u; i < q->n; i++)
        q->up[i] = (int16_t)(ofs[i % nOfs] + 12 * (int16_t)(i / nOfs));
    memcpy(q->sorted, q->up, (size_t)q->n * sizeof(q->sorted[0]));
    for (i = 1u; i < q->n; i++) {
        const int16_t x = q->sorted[i];

        for (j = i; j > 0u && q->sorted[j - 1u] > x; j--)
            q->sorted[j] = q->sorted[j - 1u];
        q->sorted[j] = x;
    }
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
    uint8_t vk = 0u;            /* S106 P9 F1: the note's order in the loop */
    uint8_t m6;                 /* S106 P9: the Step Multiple in sixths */
    uint8_t s;
    uint8_t i;

    /* S106 P9 F3: off and the semitones through the engine's decode
     * (GEN_FIELD_OFF_MID: 63 is off, 64 the root). */
    for (i = ARP_F_IN1; i <= ARP_F_IN3; i++) {
        const uint8_t v = gen_fieldGet(&gen_arpFields[i], ctx->lane);

        if (!gen_fieldIsOff(&gen_arpFields[i], v))
            iv[nIv++] = (int8_t)gen_fieldNumber(&gen_arpFields[i], v);
    }
    if (nIv == 0u || len == 0u)
        return;
    oct = gen_fieldGet(&gen_arpFields[ARP_F_OCT], ctx->lane);
    velPat = (ctx->aux < 16u) ? ctx->aux : 0u;          /* S109: vel is the aux field */
    m6 = gen_arpMul6[gen_fieldGet(&gen_arpFields[ARP_F_MUL], ctx->lane)];
    nlnPct = gen_arpNlnPct[gen_fieldGet(&gen_arpFields[ARP_F_NLN], ctx->lane)];

    /* U (octaves low -> high, intervals as entered) and S (U sorted);
     * S106 P9: the shared set-up (gen_arpSeqInit()). */
    gen_arpSeqInit(&q, iv, nIv, oct,
                   gen_fieldGet(&gen_arpFields[ARP_F_DIR], ctx->lane),
                   ctx->seed);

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
            uint8_t k;
            uint16_t pos6;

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
            /*
             * The window's notes (S106 P9, Step Multiple; §10.6).
             * What: note k sits at pos6 = k x m6 sixths from the input step,
             * for every pos6 inside the window (6 w sixths): on step
             * s + pos6 / 6, with pos6 mod 6 as its in-step position (the
             * condition slot's position bits, so the step event defers it
             * into the step as micro-timing). The steps between repeats get
             * no trigger: the window owns them, so they are silent, not the
             * Pattern. A one-note window (a plain input, w = 1) is one note
             * whatever the multiple; m6 = 6 is one note per step, as before.
             * k counts notes, so the legato carry, the sequence position and
             * the velocity counter vk advance per note, not per step.
             * Why: a held key records as sus..rel (W6); playing it back at
             * the same multiple keeps the recording and the live arp alike.
             */
            pos6 = 0u;
            for (k = 0u; pos6 < (uint16_t)(6u * w);
                 k++, pos6 = (uint16_t)(pos6 + m6)) {
                const uint8_t off = (uint8_t)(pos6 / 6u);
                const uint8_t step = (uint8_t)((s + off) % len);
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
                } else if (off + 1u == w && endRel != 0xFFu && relLen < fill) {
                    fill = relLen;             /* a note on the rel step (V5) */
                }
                ctx->spec[step][0] = (uint8_t)note;
                /*
                 * S106 P9 F1 (Q15): the vel pattern runs on vk, the note's
                 * order in this walk (it starts at the first reset input, so
                 * the order is the same at every build), not on k within the
                 * window: consecutive plain-step notes alternate under h-l,
                 * and a ramp crosses window edges. The seed is the build's
                 * (rnd, rha repeat per loop).
                 */
                ctx->spec[step][1] = gen_arpVelocity(velPat, in.vel, vk++,
                                                     ctx->seed);
                ctx->spec[step][2] = fill;
                /* The condition, and (S106 P9) the in-step position in its
                 * spare bits (GEN_SLOT_COND_POS). */
                ctx->spec[step][3] = (uint8_t)(
                    ((k == 0u) ? in.cond : (in.cond ? ARP_COND_LAST : 0u)) |
                    (uint8_t)(gen_arpPosCode[pos6 % 6u] << GEN_POS_SHIFT));
                ctx->trig[step >> 3] =
                    (uint8_t)(ctx->trig[step >> 3] | (1u << (step & 7u)));
            }
            carry = (uint8_t)(p0 + k);         /* S106 P9: notes, not steps */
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
 * S106 P9 (Step Multiple): the fourth slot carries the condition with the
 * note's in-step position (GEN_SLOT_COND_POS), and the aux field is the
 * Step Multiple (gen_arpAux).
 */
const gen_type_desc_t gen_typeArp = {
    "arp", "Arpegitr", gen_arpFields, ARP_F_COUNT,
    GEN_F_PASS_WHEN_EMPTY | GEN_F_WRAPS | GEN_F_LEGATO_INPUT |
    GEN_F_SUSTAIN_ON | GEN_F_ATO_ON,
    { PAT_SPECIAL_NOTE_BIT, PAT_SPECIAL_VEL_BIT, PAT_SPECIAL_FILL_BIT,
      GEN_SLOT_COND_POS },
    gen_arpBuild,
    &gen_arpAux,
    /* S109: the build seed ignores mul (lane 4 bits 0..3) */
    { 0u, 0u, 0u, 0u, 0x0Fu }
};


/*
 * The live arp's note source (S106 P9, S106_P9_REVISIONS.md W2; contract in
 * GeneratorEngine.h).
 *
 * gen_arpTrackIsArp(): 1 when the track's played Scene gives it the arp
 * type. The live arp follows what plays (the played Scene), as the Pattern
 * arp does (gen_rebuildTrack()).
 *
 * gen_arpLiveNote(): the note the live arp plays at sequence position p.
 * What:
 *  - one key held: root = the key; the set lane intervals (in1 in2 in3), as
 *    the Pattern arp plays one input; all intervals off is pass (G22) and
 *    returns 0, so the caller plays the key itself;
 *  - two or more keys (Q2 (b), "chord as notes"): the first ARP_LIVE_KEYS
 *    keys in press order, sorted low to high; root = the lowest; the notes
 *    are the keys themselves (offset = key - root, capped at +63, P1 G20's
 *    "within the field limits"); the lane intervals are not used;
 *  - then, either way, the oct set, the dir order, the vel pattern and nln
 *    from the track's effective lanes (Morph and lane automation included,
 *    gen_effectiveLanes()), with the Pattern arp's own code
 *    (gen_arpSeqInit(), gen_arpOffset(), gen_arpVelocity()).
 * mul6 (S106 P9 Step Multiple) is the played Scene's aux value in sixths of
 * a step; the sequencer spaces the live notes by it (seq_liveArp*).
 * The vel pattern runs on p, the notes played since the hold began (S106 P9
 * F1: one velocity step per retrigger; P9 used k = p mod N over a window of
 * N, flat at N = 1). v is the velocity the caller passes (the newest key's),
 * the pattern's maximum. The seed is the engine's form (track, Scene,
 * lanes), so rnd and shf repeat for the same hold; origin is the root.
 * Why: the live arp plays exactly what the Pattern arp would play for the
 * same root, so a recorded one-key hold plays back the same (W6).
 * Inputs: track 0..6, keys[nKeys] (internal notes in press order), v,
 * p (0..255; it wraps after 256 notes, a phase jump only for periods that
 * do not divide 256). Output: 1 and *out (note 0..127, velocity 1..127,
 * fill = the nln percent); 0 when the track is not arp or a single key
 * passes. Context: foreground (MidiNoteModes.c). Cost: N <= 32 (S106 P9
 * F2), an insertion sort and one offset; no static state.
 * Affiliates: MidiNoteModes.c (MNM_ARP: the held keys and the position),
 * sequencer.c (seq_liveArp*: the mailbox this fills and the clock that
 * fires it).
 */
uint8_t gen_arpTrackIsArp(uint8_t track)
{
    if (track >= NUM_TRACKS)
        return 0u;
    return (uint8_t)(gen_trackType(seq_getTrackPlayedScene(track), track) ==
                     &gen_typeArp);
}

uint8_t gen_arpLiveNote(uint8_t track, const uint8_t *keys, uint8_t nKeys,
                        uint8_t vel, uint8_t p, gen_arp_live_note_t *out)
{
    uint8_t lane[GEN_LANES];
    int8_t ofs[ARP_LIVE_KEYS];
    uint8_t chord[ARP_LIVE_KEYS];
    gen_arp_seq_t q;
    uint8_t scene;
    uint8_t n = 0u;
    uint8_t root;
    uint8_t i;
    uint8_t j;
    uint32_t seed;
    int16_t note;

    if (!out || !keys || nKeys == 0u || !gen_arpTrackIsArp(track))
        return 0u;
    scene = seq_getTrackPlayedScene(track);
    gen_effectiveLanes(track, scene, lane);
    if (nKeys == 1u) {
        root = keys[0];
        /* S106 P9 F3: the engine's decode, as gen_arpBuild(). */
        for (i = ARP_F_IN1; i <= ARP_F_IN3; i++) {
            const uint8_t v = gen_fieldGet(&gen_arpFields[i], lane);

            if (!gen_fieldIsOff(&gen_arpFields[i], v))
                ofs[n++] = (int8_t)gen_fieldNumber(&gen_arpFields[i], v);
        }
        if (n == 0u)
            return 0u;                         /* pass: play the key (G22) */
    } else {
        const uint8_t m = (nKeys > ARP_LIVE_KEYS) ? ARP_LIVE_KEYS : nKeys;

        for (i = 0u; i < m; i++) {
            const uint8_t x = keys[i];

            for (j = i; j > 0u && chord[j - 1u] > x; j--)
                chord[j] = chord[j - 1u];
            chord[j] = x;
        }
        root = chord[0];
        for (i = 0u; i < m; i++) {
            const int16_t d = (int16_t)chord[i] - (int16_t)root;

            ofs[n++] = (int8_t)((d > ARP_LIVE_SPAN) ? ARP_LIVE_SPAN : d);
        }
    }
    seed = gen_buildSeed(&gen_typeArp, track, scene, lane);
    gen_arpSeqInit(&q, ofs, n,
                   gen_fieldGet(&gen_arpFields[ARP_F_OCT], lane),
                   gen_fieldGet(&gen_arpFields[ARP_F_DIR], lane), seed);
    note = (int16_t)root + gen_arpOffset(&q, p, root);
    if (note < 0)
        note = 0;
    if (note > 127)
        note = 127;
    out->note = (uint8_t)note;
    out->vel = gen_arpVelocity((uint8_t)(gen_auxGet(scene, track) & 0x0Fu),
                               vel, p, seed ^ ((uint32_t)root << 16));
    out->fill = gen_arpNlnPct[gen_fieldGet(&gen_arpFields[ARP_F_NLN], lane)];
    /* S109: the Step Multiple from the effective lanes, so lane automation
     * and Morph reach the live arp (MidiNoteModes.c republishes the mailbox
     * every pass while a hold lasts; a changed multiple applies from the
     * next note and the step event clamps a leftover phase) */
    out->mul6 = gen_arpMul6[gen_fieldGet(&gen_arpFields[ARP_F_MUL], lane)];
    return 1u;
}
