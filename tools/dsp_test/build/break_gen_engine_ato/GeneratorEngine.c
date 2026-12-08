/*
 * Core/Bank/Scene/Pattern/GeneratorEngine.c - per-track generators.
 * Contract: GeneratorEngine.h (S106 P7).
 */
#ifndef GEN_HOST_TEST
#include "stm32f4xx.h"
#endif
#include "GeneratorEngine.h"
#include "PatternData.h"
#include "SceneData.h"
#include "SceneModTargets.h"
#include "sequencer.h"
#include "presetMorphEngine.h"
#include "timebase.h"
#include "config.h"
#include <string.h>

/*
 * Build-cost probe (S106 P8; W5, SD-6; DEV only).
 *
 * What: DWT cycle spans of each type build (d->build()) and of each
 * switch-time build (gen_buildNow()), plus the number of builds; emitted
 * every GEN_PROBE_WINDOW gen_service() passes (about 4 s at 500 Hz) as
 * trace stage 'p' records n = 26 (largest single build, cycles), 27
 * (largest gen_buildNow() call, cycles) and 28 (builds in the window), then
 * reset. Why: plan §7 / R3, R4: GEN_BUILD_BUDGET_US is set from the
 * worst-Scene measurement, and rebuild storms are counted. The records come
 * from the engine's own foreground pass, so no DSP file or gated body
 * changes. Allocated only with DEV_MODE_LOGGING (the binding logging rule);
 * a host build (GEN_HOST_TEST) has none. RAM: row P, 12 B (§0.2). Consumer:
 * tools/diagnostic_tools/decode_devlogs.py ('p', n 26..28).
 * Affiliates: AutosaveTrace.h AUTOSAVE_TRACE_STAGE_CPU_PROBE,
 * audioCodec_initCycleCounter() (enables DWT_CYCCNT), mixer.c's probe
 * (n 0..25).
 */
#if DEV_MODE_LOGGING && !defined(GEN_HOST_TEST)
#include "AutosaveTrace.h"
#define GEN_PROBE           1
#define GEN_PROBE_CYCCNT    (*((volatile uint32_t *)0xE0001004UL))
#define GEN_PROBE_WINDOW    2048u
#else
#define GEN_PROBE           0
#endif

_Static_assert(GEN_LANES == SCENE_MOD_GEN_LANES,
               "Scene lanes and target lanes must agree (S106 P7)");

/*
 * The store (S106 P7; S106 P1 §3.2; RAM row S, 3,696 B SRAM1).
 *
 * What: gen_trig[t] holds track t's 128 generated trigger bits (bit s & 7
 * of byte s >> 3); gen_spec[t][s] the four special bytes of step s in the
 * built type's slot order. Specials outside the slot map read as the
 * pat_readStepSpecials() defaults. Why: one store for the device (G8); a
 * switch rebuilds the rows of the tracks that changed. Tearing: a build
 * writes the specials first and the trigger bytes after, so TIM3 reads at
 * most one torn step (G11). Writer: gen_rebuildTrack(). Readers:
 * gen_readStep() (TIM3), gen_outputBit().
 */
/* S106 P7 (PQ7): allocated now. LTO proves that with only off registered
 * nothing writes them and would drop both arrays; used keeps the real store
 * layout that S106 P8's first type will occupy. */
static uint8_t gen_trig[NUM_TRACKS][PATTERN_TRACK_BYTES]
    __attribute__((used));
static uint8_t gen_spec[NUM_TRACKS][NUM_STEPS][GEN_SPECIAL_SLOTS]
    __attribute__((used));

volatile uint8_t gen_activeMask;
volatile uint8_t gen_readyMask;
volatile uint8_t gen_passMask;
volatile uint8_t gen_atoOffMask;

/*
 * Foreground state (S106 P7; RAM row R, about 140 B).
 *
 * gen_requestMask: tracks owed a rebuild; starts at 0x7F so the first
 * service passes build the boot Scene (no init function, SD12).
 * gen_builtType/Lane/Len: what each row was built from (the change test).
 * gen_stepOverride/gen_overrideMask: lane overlays, bit t * 5 + lane.
 * gen_patSceneDirty: Scenes whose Pattern changed (bit s, 0..16).
 * gen_uiChanged: tracks rebuilt since the menu last took the mask.
 * gen_checkCursor: the round-robin track of the effective-lane test.
 */
static volatile uint8_t gen_requestMask = 0x7Fu;
static uint8_t gen_builtType[NUM_TRACKS];
static uint8_t gen_builtLane[NUM_TRACKS][GEN_LANES];
static uint8_t gen_builtLen[NUM_TRACKS];
static uint8_t gen_stepOverride[NUM_TRACKS][GEN_LANES];
static uint64_t gen_overrideMask;
static volatile uint32_t gen_patSceneDirty;
static volatile uint8_t gen_uiChanged;
static uint8_t gen_checkCursor;
/* A transport clear of the lane overlays is owed (set in any context). */
static volatile uint8_t gen_overrideClearPending;

#if GEN_PROBE
/* S106 P8 (SD-6; RAM row P, DEV only): the window's maxima and counts. */
static uint32_t gen_probeBuildMax;
static uint32_t gen_probeNowMax;
static uint16_t gen_probeBuilds;
static uint16_t gen_probePasses;
#endif

/* off: no fields, no build (S106 P7). */
const gen_type_desc_t gen_typeOff = {
    "off", "Off     ", 0, 0u, 0u, { 0u, 0u, 0u, 0u }, 0, 0,
    { 0u, 0u, 0u, 0u, 0u }
};

/*
 * The in-step position codes' micro-timing (S106 P9, Step Multiple; see
 * GEN_SLOT_COND_POS). Code 1 = a third, 2 = a half, 3 = two thirds of the
 * step. The step event turns tim into master ticks as
 * (step ticks x tim) / 100, truncated (sequencer.c's deferral); 34 and 67
 * round the third up so the truncation lands on the exact tick for every
 * even step length (1/16 = 24 ticks: 8, 12, 16); at worst one tick late.
 */
const uint8_t gen_posTiming[4] = { 0u, 34u, 50u, 67u };

/*
 * The registry (S106 P7; S106 P8 adds arp). Index = stored type id; append
 * only. Each type is a row, a field table and a build in its own file
 * (GeneratorArp.c). A host build (GEN_HOST_TEST) supplies gen_hostRegistry[]
 * instead, so each host module registers the types its laws need (tst in
 * gen_engine/menu_genfield, arp in gen_arp).
 */
#ifndef GEN_HOST_TEST
static const gen_type_desc_t *const gen_registry[GEN_TYPE_COUNT] = {
    &gen_typeOff,
    &gen_typeArp,
};
#define GEN_REGISTRY_COUNT ((uint8_t)GEN_TYPE_COUNT)
#else
extern const gen_type_desc_t *const gen_hostRegistry[];
extern const uint8_t gen_hostRegistryCount;
#define gen_registry gen_hostRegistry
#define GEN_REGISTRY_COUNT gen_hostRegistryCount
#endif

static uint8_t gen_slotOf(uint8_t track)
{
    return (uint8_t)((track >= 6u) ? 5u : track);
}

uint8_t gen_typeCount(void)
{
    return GEN_REGISTRY_COUNT;
}

const gen_type_desc_t *gen_typeDesc(uint8_t type)
{
    /* An unknown or unregistered id plays as off (a later file, SD). */
    type = (uint8_t)(type & GEN_TYPE_MASK);
    if (type >= GEN_REGISTRY_COUNT || !gen_registry[type])
        return &gen_typeOff;
    return gen_registry[type];
}

/* The type of (scene, track); off for bad coordinates (S106 P7). */
const gen_type_desc_t *gen_trackType(uint8_t scene, uint8_t track)
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);

    if (!g || track >= NUM_TRACKS)
        return &gen_typeOff;
    return gen_typeDesc(g->type[track]);
}

/* Field field of the track's type, or NULL beyond its count (S106 P7). */
const gen_field_desc_t *gen_fieldDesc(uint8_t scene, uint8_t track,
                                      uint8_t field)
{
    const gen_type_desc_t *d = gen_trackType(scene, track);

    return (field < d->field_count) ? &d->fields[field] : 0;
}

/*
 * Read, write or merge one field in its lane (S106 P7, RE3).
 *
 * What: gen_fieldGet() returns the field's value (clamped to count - 1);
 * gen_fieldSet() writes value (clamped) into its bits only;
 * gen_fieldMergeLane() returns one lane byte with the field replaced - the
 * held-step write (L10): each held step keeps its own other fields.
 * Why: the menu shows fields, automation writes lanes; one packing rule.
 */
uint8_t gen_fieldGet(const gen_field_desc_t *f, const uint8_t lane[GEN_LANES])
{
    uint8_t v;

    if (!f || f->lane >= GEN_LANES)
        return 0u;
    v = (uint8_t)((lane[f->lane] >> f->shift) & ((1u << f->bits) - 1u));
    return (v >= f->count) ? (uint8_t)(f->count - 1u) : v;
}

uint8_t gen_fieldMergeLane(const gen_field_desc_t *f, uint8_t laneByte,
                           uint8_t value)
{
    uint8_t m;

    if (!f || f->count == 0u)
        return laneByte;
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    m = (uint8_t)(((1u << f->bits) - 1u) << f->shift);
    return (uint8_t)(((laneByte & (uint8_t)~m) |
                      (uint8_t)((value << f->shift) & m)) & 0x7Fu);
}

void gen_fieldSet(const gen_field_desc_t *f, uint8_t value,
                  uint8_t lane[GEN_LANES])
{
    if (f && f->lane < GEN_LANES)
        lane[f->lane] = gen_fieldMergeLane(f, lane[f->lane], value);
}

/*
 * The off value and the shown number of a field value (S106 P9 F3;
 * contract in GeneratorEngine.h).
 *
 * What: the one place the off and sign flags are decoded. OFF_MID's middle
 * value m = count / 2 - 1 is off; below it the number is value - m, above it
 * value - m - 1, so off sits between -1 and 0 (count 128: 0 = -63,
 * 62 = -1, 63 = off, 64 = 0, 127 = +63). OFF_ZERO's 0 is off; SIGNED shows
 * value - 64; any other field shows its value.
 * Why: the page text, the Morph, the pass rule and the arp all read a
 * field's off state and its number; one decode keeps them agreeing, and a
 * later type with off in the middle adds no engine code.
 * Cost: a few compares; foreground (menu, builds, the live arp's note).
 */
uint8_t gen_fieldIsOff(const gen_field_desc_t *f, uint8_t value)
{
    if (!f)
        return 0u;
    if (f->flags & GEN_FIELD_OFF_MID)
        return (uint8_t)(value == (uint8_t)(f->count / 2u - 1u));
    return (uint8_t)((f->flags & GEN_FIELD_OFF_ZERO) && value == 0u);
}

int16_t gen_fieldNumber(const gen_field_desc_t *f, uint8_t value)
{
    if (!f)
        return 0;
    if (f->flags & GEN_FIELD_OFF_MID) {
        const int16_t m = (int16_t)(f->count / 2u - 1u);

        return (int16_t)((int16_t)value < m ? (int16_t)value - m
                                            : (int16_t)value - m - 1);
    }
    return (f->flags & GEN_FIELD_SIGNED) ? (int16_t)((int16_t)value - 64)
                                         : (int16_t)value;
}

/*
 * The value that shows number n (S106 P9 F3): gen_fieldNumber()'s inverse
 * for the Morph, which steps an ORDERED field in numbers. n is a number
 * between two non-off endpoints, so it never lands on off.
 */
static uint8_t gen_fieldFromNumber(const gen_field_desc_t *f, int16_t n)
{
    if (f->flags & GEN_FIELD_OFF_MID) {
        const int16_t m = (int16_t)(f->count / 2u - 1u);

        return (uint8_t)((n < 0) ? n + m : n + m + 1);
    }
    return (uint8_t)((f->flags & GEN_FIELD_SIGNED) ? n + 64 : n);
}

/*
 * Three characters for one field value (S106 P7; the page's value text).
 * S106 P9 F3: off and the number come from gen_fieldIsOff() and
 * gen_fieldNumber(); OFF_MID shows +NN / -NN and its 0 without a sign
 * (Q14: the root reads "  0"); SIGNED keeps "+ 0".
 */
void gen_fieldText3(const gen_field_desc_t *f, uint8_t value, char out[3])
{
    int16_t n;

    out[0] = out[1] = out[2] = ' ';
    if (!f)
        return;
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    if (gen_fieldIsOff(f, value)) {
        out[0] = 'o'; out[1] = 'f'; out[2] = 'f';
        return;
    }
    if (f->names) {
        memcpy(out, f->names[value], 3);
        return;
    }
    n = gen_fieldNumber(f, value);
    if (n < 0) {
        out[0] = '-';
        n = (int16_t)-n;
    } else if ((f->flags & GEN_FIELD_SIGNED) ||
               ((f->flags & GEN_FIELD_OFF_MID) && n > 0)) {
        out[0] = '+';
    }
    if (n >= 10) {
        out[1] = (char)('0' + n / 10);
        out[2] = (char)('0' + n % 10);
    } else {
        out[2] = (char)('0' + n);
    }
}

/*
 * The fields of (scene, track)'s type that a lane target drives
 * (S106 P7; the underline, SD11). Output: bit f set for each field on the
 * target's lane when the target is a lane of track; else 0.
 */
uint8_t gen_fieldsOfTarget(uint8_t scene, uint8_t track, uint16_t target)
{
    const gen_type_desc_t *d = gen_trackType(scene, track);
    uint8_t t;
    uint8_t lane;
    uint8_t f;
    uint8_t mask = 0u;

    if (!sceneModTarget_genLaneOf(target, &t, &lane) || t != track)
        return 0u;
    for (f = 0u; f < d->field_count && f < 8u; f++)
        if (d->fields[f].lane == lane)
            mask = (uint8_t)(mask | (1u << f));
    return mask;
}

/* A lane is automatable while the played type has a field on it (W3). */
uint8_t gen_laneInUse(uint8_t track, uint8_t lane)
{
    const gen_type_desc_t *d;
    uint8_t f;

    if (track >= NUM_TRACKS)
        return 0u;
    d = gen_trackType(seq_getTrackPlayedScene(track), track);
    for (f = 0u; f < d->field_count; f++)
        if (d->fields[f].lane == lane)
            return 1u;
    return 0u;
}

/*
 * A lane target's stored Normal value (S106 P8; W2, plan Q5).
 *
 * What: for a generator lane target ID, writes the lane byte that the
 * Scene stores for that (track, lane) - the Normal lane, which is what the
 * Generator page's cells edit - and returns 1; any other target returns 0
 * and leaves *value alone.
 * Why: every other Scene target's step-automation seed and LATCH stamp read
 * the value the menu shows (the Normal endpoint), never a Morph position or
 * a step override. The effective lane (gen_effectiveLanes()) would record a
 * Morph position as automation.
 * Inputs: scene 0..16, a target ID, an output pointer. Output: 1 and the
 * 7-bit lane byte, else 0. Pure Scene read; any foreground context.
 * Accessors: liveRec_targetValue7() (LiveRecord.c, LATCH), and
 * menu_stepAutomationCurrentValue() (menu.c, the step editor's seed).
 * Affiliates: sceneModTarget_genLaneOf() (the layout B decode),
 * scene_getGenSettings().
 */
uint8_t gen_laneStoredValue(uint8_t scene, uint16_t target, uint8_t *value)
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);
    uint8_t track;
    uint8_t lane;

    if (!value || !g || !sceneModTarget_genLaneOf(target, &track, &lane) ||
        track >= NUM_TRACKS || lane >= GEN_LANES)
        return 0u;
    *value = (uint8_t)(g->lane[track][lane] & 0x7Fu);
    return 1u;
}

/* The track plays the store now (active, not pass): V8 (S106 P7). */
uint8_t gen_trackRoutes(uint8_t track)
{
    return (uint8_t)(((gen_activeMask & (uint8_t)~gen_passMask) >> track) & 1u);
}

uint8_t gen_typeFlags(uint8_t scene, uint8_t track)
{
    return gen_trackType(scene, track)->flags;
}

/*
 * One input step (S106 P7, the shared scan; P6 §4.1).
 * Output: 1 when the step is active; *in holds its note (the note special,
 * else 63), velocity, condition, len and rlt. Pattern reads only (pat_*).
 */
uint8_t gen_readInput(uint8_t track, uint8_t scene, uint8_t step,
                      gen_input_t *in)
{
    const pat_step_specials_t sp = pat_readStepSpecials(scene, track, step);

    in->note = sp.note;
    in->vel = sp.velocity;
    in->cond = sp.condition;
    in->len = sp.fill;
    in->rlt = sp.roll;
    return pat_isStepActive(track, step, scene);
}

/*
 * The empty steps that hold rel (S106 P7; P5 V2). bit s & 7 of byte s >> 3
 * for s < len. The address entry's specials bit is tested first, as the
 * muted self-mute does (sequencer.c), so only steps with specials are read.
 */
void gen_relMask(uint8_t track, uint8_t scene, uint8_t len,
                 uint8_t mask[PATTERN_TRACK_BYTES])
{
    const pat_scene_region_t *r = pat_sceneRegion(scene);
    uint8_t s;

    memset(mask, 0, PATTERN_TRACK_BYTES);
    if (!r || track >= NUM_TRACKS)
        return;
    for (s = 0u; s < len; s++) {
        if ((r->address[track][s] & PAT_ADDR_SPECIALS_BIT) == 0u ||
            pat_isStepActive(track, s, scene))
            continue;
        if (pat_readStepSpecials(scene, track, s).roll == SEQ_ROLL_REL)
            mask[s >> 3] = (uint8_t)(mask[s >> 3] | (1u << (s & 7u)));
    }
}

/*
 * A repeatable random byte (S106 P7; P6 AQ5 (a)): the same seed and k give
 * the same value, so a rebuild repeats a random order and a commit writes
 * what plays. Seed: gen_rebuildTrack() (track, Scene, lanes).
 */
uint8_t gen_rand8(uint32_t seed, uint8_t k)
{
    uint32_t x = seed ^ ((uint32_t)k * 0x9E3779B9u);

    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return (uint8_t)x;
}

/* Contract: GeneratorEngine.h (S109). */
uint32_t gen_buildSeed(const gen_type_desc_t *d, uint8_t track, uint8_t scene,
                       const uint8_t lane[GEN_LANES])
{
    uint8_t l[GEN_LANES];
    uint8_t i;

    for (i = 0u; i < GEN_LANES; i++)
        l[i] = (uint8_t)(lane[i] & (d ? (uint8_t)~d->seed_ignore[i] : 0xFFu));
    return ((uint32_t)track << 24) ^ ((uint32_t)scene << 16) ^
           ((uint32_t)l[0] << 8) ^ l[1] ^ ((uint32_t)l[2] << 4) ^
           ((uint32_t)l[3] << 12) ^ ((uint32_t)l[4] << 20);
}

/*
 * The aux field (S106 P9, Step Multiple; S106_P9_REVISIONS.md §10.2;
 * contract in GeneratorEngine.h).
 *
 * What: one non-automatable value per type, kept in bits 3..6 of the track's
 * type byte (GEN_AUX_MASK). gen_auxDesc() is the type's descriptor
 * (gen_type_desc_t.aux) or NULL; gen_auxGet() the value clamped to the
 * descriptor's count; gen_auxSet() writes it through scene_setGenByte(), so
 * AutoSave, card-clean and the engine notice (gen_sceneSettingChanged():
 * the played Scene rebuilds) follow as for any generator byte.
 * Why: the five lanes are full and are what makes a field automatable,
 * Morphable and editable per held step; a Step Multiple must be none of
 * those. The type byte had four unused bits (two types use the id), so
 * this costs no Scene byte, no AutoSave cell and no sceneset key.
 * Inputs: Scene 0..16, track 0..6, value. Context: foreground.
 * Affiliates: gen_setType() (writes the default), menu.c PAR_GEN_AUX,
 * gen_rebuildTrack() (ctx.aux), GeneratorArp.c gen_arpLiveNote().
 */
const gen_field_desc_t *gen_auxDesc(uint8_t scene, uint8_t track)
{
    return gen_trackType(scene, track)->aux;
}

uint8_t gen_auxGet(uint8_t scene, uint8_t track)
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);
    const gen_field_desc_t *f = gen_auxDesc(scene, track);
    uint8_t v;

    if (!g || !f || track >= NUM_TRACKS || f->count == 0u)
        return 0u;
    v = (uint8_t)((g->type[track] & GEN_AUX_MASK) >> GEN_AUX_SHIFT);
    return (uint8_t)((v >= f->count) ? f->count - 1u : v);
}

void gen_auxSet(uint8_t scene, uint8_t track, uint8_t value)
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);
    const gen_field_desc_t *f = gen_auxDesc(scene, track);

    if (!g || !f || track >= NUM_TRACKS || f->count == 0u)
        return;
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    scene_setGenByte(scene, (uint8_t)(SCENE_GEN_OFFSET_TYPE + track),
                     (uint8_t)((g->type[track] & (uint8_t)~GEN_AUX_MASK) |
                               ((value << GEN_AUX_SHIFT) & GEN_AUX_MASK)));
}

/*
 * Field-wise Morph of two lane images (S106 P7; S106 P6 §4.5).
 *
 * What: out starts as Normal; each field moves toward the endpoint by its
 * flags - ORDERED steps by value with rounding; OFF_ZERO with either side 0,
 * and every unordered field, switches at 50 %. Why: half-way between two
 * packed bytes is not half-way between their fields. A type supplies no
 * Morph code (C2).
 * S106 P9 F3: an ORDERED field steps in its shown numbers
 * (gen_fieldNumber(), back through gen_fieldFromNumber()), and off on
 * either side (gen_fieldIsOff(): OFF_ZERO's 0 or OFF_MID's middle) switches
 * at 50 %. For OFF_ZERO, SIGNED and plain fields the number is linear in
 * the value, so their results are unchanged; for OFF_MID it is what keeps
 * -2 -> +2 passing through 0 and never through off.
 */
static void gen_morphLanes(const gen_type_desc_t *d, const uint8_t n[GEN_LANES],
                           const uint8_t m[GEN_LANES], uint8_t amount,
                           uint8_t out[GEN_LANES])
{
    uint8_t i;

    memcpy(out, n, GEN_LANES);
    if (amount == 0u)
        return;
    for (i = 0u; i < d->field_count; i++) {
        const gen_field_desc_t *f = &d->fields[i];
        const uint8_t a = gen_fieldGet(f, n);
        const uint8_t b = gen_fieldGet(f, m);
        uint8_t v = a;

        if (a == b)
            continue;
        if ((f->flags & GEN_FIELD_ORDERED) &&
            !gen_fieldIsOff(f, a) && !gen_fieldIsOff(f, b)) {
            const int16_t na = gen_fieldNumber(f, a);
            const int16_t d16 = (int16_t)(gen_fieldNumber(f, b) - na);

            v = gen_fieldFromNumber(f, (int16_t)(na +
                (int16_t)(((int32_t)d16 * (int32_t)amount +
                           ((d16 >= 0) ? 127 : -127)) / 255)));
        } else if (amount >= 128u) {
            v = b;
        }
        gen_fieldSet(f, v, out);
    }
}

/*
 * The lanes a track plays now (S106 P7; S106 P1 §4.3).
 * Each lane is its step overlay when one is active, else the field-wise
 * Morph of the Scene's Normal and Morph lanes at the slot's resolved Morph
 * amount (track 7 on slot 6). Foreground.
 */
void gen_effectiveLanes(uint8_t track, uint8_t scene, uint8_t out[GEN_LANES])
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);
    uint8_t l;

    if (!g || track >= NUM_TRACKS) {
        memset(out, 0, GEN_LANES);
        return;
    }
    gen_morphLanes(gen_typeDesc(g->type[track]), g->lane[track],
                   g->lane_morph[track],
                   presetMorph_getResolvedVoiceAmount(scene, gen_slotOf(track)),
                   out);
    for (l = 0u; l < GEN_LANES; l++)
        if ((gen_overrideMask >> (track * GEN_LANES + l)) & 1u)
            out[l] = gen_stepOverride[track][l];
}

/*
 * Refresh one track's TIM3 masks from its played Scene (S106 P7).
 * active = type not off; atoOff = active and ato off. A track that became
 * off loses ready and pass. Written under PRIMASK (TIM3 reads them).
 */
static void gen_refreshMasks(uint8_t track)
{
    const scene_gen_settings_t *g =
        scene_getGenSettings(seq_getTrackPlayedScene(track));
    const uint8_t bit = (uint8_t)(1u << track);
    const uint8_t raw = g ? g->type[track] : 0u;
    const uint8_t on = (uint8_t)(gen_typeDesc(raw) != &gen_typeOff);
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    if (on) {
        gen_activeMask |= bit;
        if (raw & GEN_ATO_BIT)
            gen_atoOffMask &= (uint8_t)~bit;
        else
            gen_atoOffMask |= bit;
    } else {
        gen_activeMask &= (uint8_t)~bit;
        gen_atoOffMask &= (uint8_t)~bit;
        gen_readyMask &= (uint8_t)~bit;
        gen_passMask &= (uint8_t)~bit;
    }
    __set_PRIMASK(primask);
}

/*
 * Do the effective lanes pass through? (G22, GEN_F_PASS_WHEN_EMPTY)
 * Every field that has an off value (OFF_ZERO or, S106 P9 F3, OFF_MID) must
 * be off; gen_fieldIsOff() is the one decode of both.
 */
static uint8_t gen_passes(const gen_type_desc_t *d, const uint8_t lane[GEN_LANES])
{
    uint8_t i;

    if ((d->flags & GEN_F_PASS_WHEN_EMPTY) == 0u)
        return 0u;
    for (i = 0u; i < d->field_count; i++)
        if ((d->fields[i].flags & (GEN_FIELD_OFF_ZERO | GEN_FIELD_OFF_MID)) &&
            !gen_fieldIsOff(&d->fields[i], gen_fieldGet(&d->fields[i], lane)))
            return 0u;
    return 1u;
}

/*
 * Rebuild one track's row (S106 P7; S106 P1 §4.4).
 *
 * What: for a non-off type, resolves the effective lanes and length, tests
 * pass-through (G22), else calls the type's build: specials straight into
 * gen_spec[t], triggers into a local image published byte by byte after.
 * Records what it was built from, sets ready, marks the page's LEDs.
 * Cost: the type's build (P8 measures the arp). Context: foreground only.
 */
static void gen_rebuildTrack(uint8_t track)
{
    const uint8_t bit = (uint8_t)(1u << track);
    const uint8_t scene = seq_getTrackPlayedScene(track);
    const gen_type_desc_t *d = gen_trackType(scene, track);
    uint8_t lane[GEN_LANES];
    uint8_t trig[PATTERN_TRACK_BYTES];
    gen_build_ctx_t ctx;
    uint8_t len;
    uint8_t i;

    gen_requestMask &= (uint8_t)~bit;
    gen_refreshMasks(track);
    if (d == &gen_typeOff || !d->build)
        return;
    gen_effectiveLanes(track, scene, lane);
    len = seq_getEffectiveTrackLength(track);
    if (len < 1u || len > NUM_STEPS)
        len = NUM_STEPS_PER_BAR;
    memcpy(gen_builtLane[track], lane, GEN_LANES);
    gen_builtLen[track] = len;
    gen_builtType[track] = (uint8_t)(scene_getGenSettings(scene)->type[track] &
                                     GEN_TYPE_MASK);
    if (gen_passes(d, lane)) {
        gen_passMask |= bit;
        gen_readyMask |= bit;
        gen_uiChanged |= bit;
        return;
    }
    memset(trig, 0, sizeof(trig));
    ctx.track = track;
    ctx.scene = scene;
    ctx.len = len;
    ctx.lane = lane;
    ctx.seed = gen_buildSeed(d, track, scene, lane);
    ctx.trig = trig;
    ctx.spec = gen_spec[track];
    ctx.aux = gen_auxGet(scene, track);        /* S106 P9: Step Multiple */
#if GEN_PROBE
    {
        /* S106 P8 (SD-6): one build's cycles, DEV only. */
        const uint32_t c0 = GEN_PROBE_CYCCNT;
        uint32_t c;

        d->build(&ctx);
        c = GEN_PROBE_CYCCNT - c0;
        if (c > gen_probeBuildMax)
            gen_probeBuildMax = c;
        if (gen_probeBuilds < 0xFFFFu)
            gen_probeBuilds++;
    }
#else
    d->build(&ctx);
#endif
    for (i = 0u; i < PATTERN_TRACK_BYTES; i++)
        gen_trig[track][i] = trig[i];
    gen_passMask &= (uint8_t)~bit;
    gen_readyMask |= bit;
    gen_uiChanged |= bit;
}

/*
 * Tracks moved to another played Scene (S106 P7; G10).
 * Clears ready, requests a rebuild and refreshes the masks of each track in
 * the mask. Any context (called inside the switch functions' PRIMASK
 * sections): byte stores and SceneData byte reads only.
 */
void gen_tracksSwitched(uint8_t trackMask)
{
    uint8_t t;
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    for (t = 0u; t < NUM_TRACKS; t++) {
        const uint8_t bit = (uint8_t)(1u << t);

        if ((trackMask & bit) == 0u)
            continue;
        gen_readyMask &= (uint8_t)~bit;
        gen_requestMask |= bit;
        gen_refreshMasks(t);
    }
    __set_PRIMASK(primask);
}

/*
 * A generator byte of (scene, track) changed (S106 P7; G9).
 * When scene is the track's played Scene: masks refreshed, rebuild
 * requested; a type change also clears ready. Foreground (scene_setGenByte()).
 */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track)
{
    const uint8_t bit = (uint8_t)(1u << track);
    const scene_gen_settings_t *g = scene_getGenSettings(scene_index);

    if (!g || track >= NUM_TRACKS ||
        seq_getTrackPlayedScene(track) != scene_index)
        return;
    gen_refreshMasks(track);
    if ((g->type[track] & GEN_TYPE_MASK) != gen_builtType[track])
        gen_readyMask &= (uint8_t)~bit;
    gen_requestMask |= bit;
}

/* RE5 (S106 P7): every track playing the Scene is as if switched. */
void gen_sceneReplaced(uint8_t scene_index)
{
    uint8_t mask = 0u;
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++)
        if (seq_getTrackPlayedScene(t) == scene_index)
            mask = (uint8_t)(mask | (1u << t));
    if (mask)
        gen_tracksSwitched(mask);
}

/*
 * A Scene's Pattern changed (S106 P7; G9/G11). Ready is kept (an edit may
 * play stale until the rebuild). Any context: pat_markSceneDirty() is
 * reached from TIM3 through live erase.
 */
void gen_patternChanged(uint8_t scene_index)
{
    uint32_t primask;

    if (scene_index >= 32u)
        return;
    primask = __get_PRIMASK();
    __disable_irq();
    gen_patSceneDirty |= (1ul << scene_index);
    __set_PRIMASK(primask);
}

void gen_setStepOverride(uint8_t track, uint8_t lane, uint8_t value)
{
    /* A step's lane automation (the drain, main loop; S106 P7). */
    if (track >= NUM_TRACKS || lane >= GEN_LANES)
        return;
    gen_stepOverride[track][lane] = (uint8_t)(value & 0x7Fu);
    gen_overrideMask |= (1ull << (track * GEN_LANES + lane));
    gen_requestMask |= (uint8_t)(1u << track);
}

void gen_clearStepOverride(uint8_t track, uint8_t lane)
{
    /* R12: a menu edit of a field drops its lane's overlay (S106 P7). */
    uint64_t b;

    if (track >= NUM_TRACKS || lane >= GEN_LANES)
        return;
    b = 1ull << (track * GEN_LANES + lane);
    if ((gen_overrideMask & b) == 0u)
        return;
    gen_overrideMask &= ~b;
    gen_requestMask |= (uint8_t)(1u << track);
}

void gen_clearAllStepOverrides(void)
{
    /*
     * The transport restore (S106 P7). Called in TIM3 (the master boundary)
     * or the main loop: it only sets a one-byte request, so it never
     * read-modify-writes the 64-bit overlay mask or the request mask that
     * the main loop owns. gen_service() applies it at its next pass (within
     * 2 ms): every track with an overlay rebuilds from its retained lanes.
     */
    gen_overrideClearPending = 1u;
}

/* Apply a pending transport clear of the lane overlays (foreground). */
static void gen_applyOverrideClear(void)
{
    uint8_t t;

    if (!gen_overrideClearPending)
        return;
    gen_overrideClearPending = 0u;
    for (t = 0u; t < NUM_TRACKS; t++)
        if (((gen_overrideMask >> (t * GEN_LANES)) & 0x1Full) != 0u)
            gen_requestMask |= (uint8_t)(1u << t);
    gen_overrideMask = 0u;
}

/*
 * One bounded foreground pass (S106 P7; S106 P1 §4.4).
 * 1. Scenes whose Pattern changed request every track that plays them;
 * 2. one track (round robin) compares its effective lanes (and, for a
 *    wrapping type, its length) with what it was built from;
 * 3. at most one requested track is rebuilt.
 * Called at the 500 Hz front-panel cadence after patSvc_tick(), so the
 * Pattern it reads has every queued edit of that pass applied (P5 V11).
 */
void gen_service(void)
{
    uint32_t dirty;
    uint32_t primask;
    uint8_t t;

    primask = __get_PRIMASK();
    __disable_irq();
    dirty = gen_patSceneDirty;
    gen_patSceneDirty = 0u;
    __set_PRIMASK(primask);
    gen_applyOverrideClear();
    if (dirty != 0u)
        for (t = 0u; t < NUM_TRACKS; t++)
            if ((dirty >> seq_getTrackPlayedScene(t)) & 1u)
                gen_requestMask |= (uint8_t)(1u << t);

    t = gen_checkCursor;
    gen_checkCursor = (uint8_t)((gen_checkCursor + 1u) % NUM_TRACKS);
    if (((gen_activeMask >> t) & 1u) && ((gen_requestMask >> t) & 1u) == 0u) {
        const uint8_t scene = seq_getTrackPlayedScene(t);
        uint8_t lane[GEN_LANES];

        gen_effectiveLanes(t, scene, lane);
        if (memcmp(lane, gen_builtLane[t], GEN_LANES) != 0 ||
            ((gen_trackType(scene, t)->flags & GEN_F_WRAPS) &&
             seq_getEffectiveTrackLength(t) != gen_builtLen[t]))
            gen_requestMask |= (uint8_t)(1u << t);
    }

    for (t = 0u; t < NUM_TRACKS; t++) {
        if ((gen_requestMask >> t) & 1u) {
            gen_rebuildTrack(t);
            break;
        }
    }
#if GEN_PROBE
    /* S106 P8 (SD-6): emit and reset the window (DEV only). Records are
     * RAM-ring appends (no SD work); diagnostics stay behind core work
     * (S099 P3 §0) because the trace flush, not this append, is gated. */
    if (++gen_probePasses >= GEN_PROBE_WINDOW) {
        autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE,
                             (uint8_t)(6u | (26u << 3)), gen_probeBuildMax);
        autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE,
                             (uint8_t)(6u | (27u << 3)), gen_probeNowMax);
        autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE,
                             (uint8_t)(6u | (28u << 3)), gen_probeBuilds);
        gen_probeBuildMax = 0u;
        gen_probeNowMax = 0u;
        gen_probeBuilds = 0u;
        gen_probePasses = 0u;
    }
#endif
}

/*
 * Rebuild now, within a time budget (S106 P7; P6 AQ6 (c), SD13).
 * Builds requested tracks of the mask until GEN_BUILD_BUDGET_US has passed
 * on TIM2 (the shared 1 µs counter; unsigned deltas). The rest stay
 * requested for gen_service(), one per pass, and stay silent until built
 * (G10). Foreground.
 */
void gen_buildNow(uint8_t trackMask)
{
    const uint32_t start = timebase_tim2Now();
    uint8_t t;
#if GEN_PROBE
    const uint32_t c0 = GEN_PROBE_CYCCNT;   /* S106 P8 (SD-6) */
#endif

    for (t = 0u; t < NUM_TRACKS; t++) {
        if ((((trackMask & gen_requestMask) >> t) & 1u) == 0u)
            continue;
        if (timebase_tim2Delta(timebase_tim2Now(), start) >= GEN_BUILD_BUDGET_US)
            break;
        gen_rebuildTrack(t);
    }
#if GEN_PROBE
    if (GEN_PROBE_CYCCNT - c0 > gen_probeNowMax)
        gen_probeNowMax = GEN_PROBE_CYCCNT - c0;
#endif
}

/* Write one stored special byte into the decoded record. */
static void gen_applySpecial(pat_step_specials_t *sp, uint8_t which,
                             uint8_t value)
{
    switch (which) {
    case PAT_SPECIAL_NOTE_BIT:   sp->note = value;      break;
    case PAT_SPECIAL_VEL_BIT:    sp->velocity = value;  break;
    case PAT_SPECIAL_COND_BIT:   sp->condition = value; break;
    case PAT_SPECIAL_ROLL_BIT:   sp->roll = value;      break;
    case PAT_SPECIAL_TIMING_BIT: sp->timing = value;    break;
    case PAT_SPECIAL_RHYTHM_BIT: sp->rhythm = value;    break;
    case PAT_SPECIAL_FILL_BIT:   sp->fill = value;      break;
    case GEN_SLOT_COND_POS:
        /*
         * S106 P9 (Step Multiple, Q22): a condition and an in-step position
         * in one byte (GEN_SLOT_COND_POS). The position becomes the step's
         * micro-timing, so the step event defers the note into its step.
         */
        sp->condition = (uint8_t)(value & GEN_POS_COND_MASK);
        sp->flags |= PAT_SPECIAL_COND_BIT;
        if ((value >> GEN_POS_SHIFT) != 0u) {
            sp->timing = gen_posTiming[value >> GEN_POS_SHIFT];
            sp->flags |= PAT_SPECIAL_TIMING_BIT;
        }
        return;
    default: return;
    }
    sp->flags |= which;
}

void gen_setType(uint8_t scene, uint8_t track, uint8_t type, uint8_t primary)
{
    const scene_gen_settings_t *g = scene_getGenSettings(scene);
    const gen_type_desc_t *d;
    uint8_t lane[GEN_LANES];
    uint8_t i;

    /*
     * Change a type (S106 P7; S106 P1 Q6, P6 V9/V10).
     *
     * What: an unchanged type does nothing (its lanes are kept). A new type
     * writes the type id with ato from the type's GEN_F_ATO_ON (S106 P8,
     * Q12: every setting resets to the type's defaults), resets the five
     * Normal lanes and the five Morph lanes to the type's field defaults,
     * sets the track's sustain mode on in this Scene when the type asks for
     * it (GEN_F_SUSTAIN_ON, primary only: Pattern data never fans out,
     * S075), and, when this is the track's played Scene, ends its held notes
     * (seq_releaseTrackHolds(), brk 0). Why: type-agnostic: the page, and any
     * later caller, gets V9 and V10 from the registry flags (PQ9). Inputs:
     * Scene, track, type id (refused if not registered), primary. Outputs:
     * Scene bytes (the type byte including ato), AutoSave, card-clean,
     * engine notice through scene_setGenByte(); possibly the sustain mode, a
     * release request. Context: foreground.
     */
    if (!g || track >= NUM_TRACKS || type >= GEN_REGISTRY_COUNT ||
        (g->type[track] & GEN_TYPE_MASK) == type)
        return;
    d = gen_typeDesc(type);
    memset(lane, 0, sizeof(lane));
    for (i = 0u; i < d->field_count; i++)
        gen_fieldSet(&d->fields[i], d->fields[i].def, lane);
    for (i = 0u; i < GEN_LANES; i++) {
        scene_setGenByte(scene, (uint8_t)(SCENE_GEN_OFFSET_LANE +
                                          track * GEN_LANES + i), lane[i]);
        scene_setGenByte(scene, (uint8_t)(SCENE_GEN_OFFSET_MORPH +
                                          track * GEN_LANES + i), lane[i]);
    }
    /* S106 P8 (Q12): ato comes from the new type, not the old byte.
     * S106 P9: so does the aux field (its default; "every setting resets
     * to the type's defaults"). */
    scene_setGenByte(scene, (uint8_t)(SCENE_GEN_OFFSET_TYPE + track),
                     (uint8_t)(type |
                               ((g->type[track] & GEN_ATO_BIT) ? GEN_ATO_BIT : 0u) |
                               (d->aux ? (uint8_t)((d->aux->def << GEN_AUX_SHIFT) &
                                                   GEN_AUX_MASK) : 0u)));
    if (primary && (d->flags & GEN_F_SUSTAIN_ON))
        pat_setTrackSustain(scene, track, 1u);
    if (seq_getTrackPlayedScene(track) == scene)
        seq_releaseTrackHolds(track, 0u);
}

/*
 * Read one generated step (S106 P7; S106 P1 §3.2, P6 §6.3).
 * *sp starts as the pat_readStepSpecials() defaults (note 63, velocity 100,
 * fill 100, the rest 0) and takes the built type's four slots; the return
 * is the generated trigger. Not ready: 0 with defaults (G10).
 * Context: TIM3 (seq_stepRead()) and foreground; byte reads only.
 */
uint8_t gen_readStep(uint8_t track, uint8_t step, pat_step_specials_t *sp)
{
    const gen_type_desc_t *d;
    uint8_t k;

    sp->note = PAT_DEFAULT_NOTE;
    sp->velocity = PAT_DEFAULT_VELOCITY;
    sp->condition = 0u;
    sp->roll = 0u;
    sp->timing = 0u;
    sp->rhythm = 0u;
    sp->fill = 100u;
    sp->flags = 0u;
    if (track >= NUM_TRACKS || step >= NUM_STEPS ||
        ((gen_readyMask >> track) & 1u) == 0u)
        return 0u;
    d = gen_typeDesc(gen_builtType[track]);
    for (k = 0u; k < GEN_SPECIAL_SLOTS; k++)
        gen_applySpecial(sp, d->slot_map[k], gen_spec[track][step][k]);
    return (uint8_t)((gen_trig[track][step >> 3u] >> (step & 7u)) & 1u);
}

/*
 * The trigger the Generator page shows (S106 P7; G29): the generated bit
 * for a routed track (0 while not ready), else the Pattern bit (what plays).
 */
uint8_t gen_outputBit(uint8_t track, uint8_t step)
{
    if (track >= NUM_TRACKS || step >= NUM_STEPS)
        return 0u;
    if (!gen_trackRoutes(track))
        return pat_isStepActive(track, step, seq_getTrackPlayedScene(track));
    if (((gen_readyMask >> track) & 1u) == 0u)
        return 0u;
    return (uint8_t)((gen_trig[track][step >> 3u] >> (step & 7u)) & 1u);
}

uint8_t gen_takeUiChanged(void)
{
    const uint8_t m = gen_uiChanged;

    gen_uiChanged = 0u;
    return m;
}
