/*
 * Core/Bank/Scene/Pattern/GeneratorEngine.c - per-track generators (S106 P1).
 * Contract: GeneratorEngine.h.
 */
#include "stm32f4xx.h"
#include "GeneratorEngine.h"
#include "PatternData.h"
#include "SceneData.h"
#include "sequencer.h"
#include "presetMorphEngine.h"
#include "config.h"
#include <string.h>

/*
 * The generator store (S106 P1; plan §3.2; RAM approved 2026-11-28).
 *
 * What: gen_trig[t] holds the 128 generated trigger bits of track t (bit s
 * of byte s >> 3); gen_spec[t][s] the four special bytes of step s in the
 * built type's slot order (gen_type_desc_t.special_bit). Specials outside
 * the slot map read as the pat_readStepSpecials() defaults.
 * Why: one store for the device (plan G8): a Scene switch rebuilds the rows
 * of the tracks that changed. Tearing: a build writes the specials first and
 * publishes the trigger bytes after, so TIM3 reads at most one torn step
 * (old trigger, new specials), which G11 accepts.
 * RAM: 112 + 3,584 B SRAM1. Writer: gen_rebuildTrack(). Readers:
 * gen_readStep() (TIM3), gen_outputBit(), the commit job.
 */
static uint8_t gen_trig[NUM_TRACKS][PATTERN_TRACK_BYTES];
static uint8_t gen_spec[NUM_TRACKS][NUM_STEPS][GEN_SPECIAL_SLOTS];

volatile uint8_t gen_activeMask;
volatile uint8_t gen_readyMask;
volatile uint8_t gen_passMask;
volatile uint8_t gen_atoOffMask;
volatile uint8_t gen_liveMask;

/*
 * Foreground state (S106 P1; plan §3.3).
 *
 * gen_requestMask: tracks owed a rebuild. gen_builtType[t]: the type the row
 * was built with (TIM3 reads it to map the special slots). gen_builtLane /
 * gen_builtLen: the effective lanes and length it was built from (the
 * change test). gen_stepOverride / gen_overrideMask: step-automation lane
 * overlays (bit t * 4 + lane). gen_patSceneDirty: Scenes whose Pattern
 * changed since the last service pass (bit s, 0..16). gen_freezeMask:
 * tracks whose commit job is running (no rebuild, SD10). gen_uiChanged:
 * tracks rebuilt since the menu last took the mask (Generator page LEDs).
 * gen_checkCursor: the round-robin track of the effective-lane test.
 */
static volatile uint8_t gen_requestMask;
static uint8_t gen_builtType[NUM_TRACKS];
static uint8_t gen_builtLane[NUM_TRACKS][GEN_LANES];
static uint8_t gen_builtLen[NUM_TRACKS];
static uint8_t gen_stepOverride[NUM_TRACKS][GEN_LANES];
static uint32_t gen_overrideMask;
static volatile uint32_t gen_patSceneDirty;
static volatile uint8_t gen_freezeMask;
static volatile uint8_t gen_uiChanged;
static uint8_t gen_checkCursor;

/*
 * The type registry (S106 P1). Index = stored type id. `off` has no fields
 * and no build; the arp joins at GEN_TYPE_ARP in step 8 (GeneratorArp.c).
 */
static const gen_type_desc_t gen_typeOff = {
    "off", "Off     ", 0u, 0, 0u, 0, { 0u, 0u, 0u, 0u }, 0u, 0u, 0, 0, 0
};
static const gen_type_desc_t *const gen_registry[GEN_TYPE_COUNT] = {
    &gen_typeOff,
    0,              /* GEN_TYPE_ARP: &gen_typeArp from step 8 */
};

static uint8_t gen_slotOf(uint8_t track)
{
    return (uint8_t)((track >= 6u) ? 5u : track);
}

const gen_type_desc_t *gen_typeDesc(uint8_t type)
{
    type = (uint8_t)(type & GEN_TYPE_MASK);
    if (type >= GEN_TYPE_COUNT || !gen_registry[type])
        return &gen_typeOff;
    return gen_registry[type];
}

/*
 * Read or write one logical field in a lane image (S106 P1; plan §6.3).
 *
 * What: gen_fieldGet() assembles the field's index from its one or two
 * parts (part[0] low bits, part[1] high bits) and clamps it to count - 1;
 * gen_fieldSet() writes `value` (clamped) back into those bits only, leaving
 * every other bit of the lanes as it was, and returns a mask of the lanes it
 * touched (bit l). Why: the menu shows fields and automation writes lanes;
 * this is the single packing rule both use.
 */
uint8_t gen_fieldGet(const gen_field_desc_t *f, const uint8_t lane[GEN_LANES])
{
    uint8_t v = 0u;
    uint8_t p;
    uint8_t at = 0u;

    if (!f)
        return 0u;
    for (p = 0u; p < f->parts && p < 2u; p++) {
        const gen_field_part_t *pp = &f->part[p];
        const uint8_t m = (uint8_t)((1u << pp->bits) - 1u);

        v = (uint8_t)(v | (uint8_t)(((lane[pp->lane] >> pp->shift) & m) << at));
        at = (uint8_t)(at + pp->bits);
    }
    return (v >= f->count) ? (uint8_t)(f->count - 1u) : v;
}

uint8_t gen_fieldSet(const gen_field_desc_t *f, uint8_t value,
                     uint8_t lane[GEN_LANES])
{
    uint8_t touched = 0u;
    uint8_t p;

    if (!f || f->count == 0u)
        return 0u;
    if (value >= f->count)
        value = (uint8_t)(f->count - 1u);
    for (p = 0u; p < f->parts && p < 2u; p++) {
        const gen_field_part_t *pp = &f->part[p];
        const uint8_t m = (uint8_t)((1u << pp->bits) - 1u);

        lane[pp->lane] = (uint8_t)((lane[pp->lane] & (uint8_t)~(m << pp->shift)) |
                                   (uint8_t)((value & m) << pp->shift));
        lane[pp->lane] &= 0x7Fu;
        touched = (uint8_t)(touched | (uint8_t)(1u << pp->lane));
        value = (uint8_t)(value >> pp->bits);
    }
    return touched;
}

void gen_typeDefaults(uint8_t type, uint8_t lane[GEN_LANES],
                      uint8_t fixed[GEN_FIXED_PARAMS])
{
    const gen_type_desc_t *d = gen_typeDesc(type);
    uint8_t i;

    memset(lane, 0, GEN_LANES);
    memset(fixed, 0, GEN_FIXED_PARAMS);
    for (i = 0u; i < d->field_count; i++)
        (void)gen_fieldSet(&d->fields[i], d->fields[i].def, lane);
    for (i = 0u; i < d->fixed_count && i < GEN_FIXED_PARAMS; i++)
        fixed[i] = d->fixed[i].def;
}

/*
 * Field-wise Morph of two lane images (S106 P1; plan §4.3, Q5).
 *
 * What: out starts as Normal; each field is interpolated at amount 0..255:
 * ordered fields step by index with rounding; a GEN_FIELD_ZERO_OFF field
 * whose either side is 0 (`off`) switches at 50 %, as does every unordered
 * field; equal sides keep their value. Why: halfway between two packed
 * bytes is not halfway between their fields.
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
        if ((f->flags & GEN_FIELD_ORDERED) != 0u &&
            !((f->flags & GEN_FIELD_ZERO_OFF) != 0u && (a == 0u || b == 0u))) {
            const int16_t d16 = (int16_t)((int16_t)b - (int16_t)a);

            v = (uint8_t)((int16_t)a +
                (int16_t)(((int32_t)d16 * (int32_t)amount +
                           ((d16 >= 0) ? 127 : -127)) / 255));
        } else if (amount >= 128u) {
            v = b;
        }
        (void)gen_fieldSet(f, v, out);
    }
}

/*
 * The lanes a track plays now (S106 P1; plan §4.3).
 *
 * What: each lane is its step overlay when one is active, else the
 * field-wise Morph of the Scene's Normal and Morph-endpoint lanes at the
 * slot's resolved Morph amount (track 7 on slot 6). Inputs: track, the
 * track's played Scene. Output: out[4]. Context: foreground (reads the Morph
 * worker's resolved amount, presetMorph_getResolvedVoiceAmount()).
 */
void gen_effectiveLanes(uint8_t track, uint8_t scene, uint8_t out[GEN_LANES])
{
    uint8_t n[GEN_LANES];
    uint8_t m[GEN_LANES];
    uint8_t l;

    for (l = 0u; l < GEN_LANES; l++) {
        n[l] = scene_getGenLane(scene, track, l);
        m[l] = scene_getGenLaneMorph(scene, track, l);
    }
    gen_morphLanes(gen_typeDesc(scene_getGenType(scene, track)), n, m,
                   presetMorph_getResolvedVoiceAmount(scene, gen_slotOf(track)),
                   out);
    for (l = 0u; l < GEN_LANES; l++)
        if ((gen_overrideMask >> (track * GEN_LANES + l)) & 1u)
            out[l] = gen_stepOverride[track][l];
}

/*
 * Refresh one track's TIM3 masks from its played Scene (S106 P1).
 *
 * What: active = the type is not off; atoOff = active and ato off. A track
 * that became off loses ready, pass and live (the live bit too, so a later
 * type change back to arp never finds a stale hold; MidiNoteModes frees the
 * held group at its next service, A-8). The masks are written under PRIMASK
 * because TIM3 reads them.
 */
static void gen_refreshMasks(uint8_t track)
{
    const uint8_t scene = seq_getTrackPlayedScene(track);
    const uint8_t bit = (uint8_t)(1u << track);
    const uint8_t type = scene_getGenType(scene, track);
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    if (type != GEN_TYPE_OFF) {
        gen_activeMask |= bit;
        if (scene_getGenAto(scene, track))
            gen_atoOffMask &= (uint8_t)~bit;
        else
            gen_atoOffMask |= bit;
    } else {
        gen_activeMask &= (uint8_t)~bit;
        gen_atoOffMask &= (uint8_t)~bit;
        gen_readyMask &= (uint8_t)~bit;
        gen_passMask &= (uint8_t)~bit;
        gen_liveMask &= (uint8_t)~bit;
    }
    __set_PRIMASK(primask);
}

/*
 * Rebuild one track's store row (S106 P1; plan §4.4).
 *
 * What: for a non-off type, resolves the effective lanes and length, asks
 * the type whether it passes through (G22) and otherwise builds the 128
 * steps: specials straight into gen_spec[t], triggers into a local image,
 * published byte by byte after. Then records what it was built from, sets
 * ready, and marks the track for the Generator page's LED refresh.
 * Why: the single build path for the service, the switch-time build and
 * the effective-value test. Inputs: track. Cost: the type's build (the arp:
 * one scan of 128 input steps and 128 writes, Est. < 60 µs). Context:
 * foreground; never TIM3. A frozen track (commit running) is skipped.
 */
static void gen_rebuildTrack(uint8_t track)
{
    const uint8_t bit = (uint8_t)(1u << track);
    const uint8_t scene = seq_getTrackPlayedScene(track);
    const uint8_t type = scene_getGenType(scene, track);
    const gen_type_desc_t *d = gen_typeDesc(type);
    uint8_t lane[GEN_LANES];
    uint8_t fixed[GEN_FIXED_PARAMS];
    uint8_t trig[PATTERN_TRACK_BYTES];
    uint8_t len;
    uint8_t i;

    gen_requestMask &= (uint8_t)~bit;
    if ((gen_freezeMask & bit) != 0u)
        return;
    gen_refreshMasks(track);
    if (type == GEN_TYPE_OFF || !d->build)
        return;
    gen_effectiveLanes(track, scene, lane);
    for (i = 0u; i < GEN_FIXED_PARAMS; i++)
        fixed[i] = scene_getGenFixed(scene, track, i);
    len = seq_getEffectiveTrackLength(track);
    if (len < 1u || len > NUM_STEPS)
        len = NUM_STEPS_PER_BAR;
    memcpy(gen_builtLane[track], lane, GEN_LANES);
    gen_builtLen[track] = len;
    gen_builtType[track] = type;
    if (d->passes && d->passes(lane)) {
        gen_passMask |= bit;
        gen_readyMask |= bit;
        gen_uiChanged |= bit;
        return;
    }
    d->build(track, scene, lane, fixed, len, trig, gen_spec[track]);
    for (i = 0u; i < PATTERN_TRACK_BYTES; i++)
        gen_trig[track][i] = trig[i];
    gen_passMask &= (uint8_t)~bit;
    gen_readyMask |= bit;
    gen_uiChanged |= bit;
}

void gen_init(void)
{
    memset(gen_trig, 0, sizeof(gen_trig));
    memset(gen_spec, 0, sizeof(gen_spec));
    gen_activeMask = 0u;
    gen_readyMask = 0u;
    gen_passMask = 0u;
    gen_atoOffMask = 0u;
    gen_liveMask = 0u;
    gen_requestMask = 0x7Fu;      /* the first service passes build the boot Scene */
    gen_overrideMask = 0u;
    gen_patSceneDirty = 0u;
    gen_freezeMask = 0u;
    gen_uiChanged = 0u;
    gen_checkCursor = 0u;
}

/*
 * Tracks moved to another played Scene (S106 P1; plan §4.2, G10).
 *
 * What: for each track in the mask, refreshes its masks from the (already
 * updated) played Scene, clears its ready bit and requests a rebuild. Why: a
 * switched track must not play the old Scene's store; until the rebuild it
 * does not fire (G10). The whole-Scene path calls gen_buildNow() right
 * after, so normally no step is lost (Q12).
 * Context: any; called inside seq_selectActivePattern()'s PRIMASK section,
 * so it uses only byte stores and SceneData byte reads.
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
 * A generator setting of (scene, track) changed (S106 P1; plan G9).
 *
 * What: when `scene` is the track's played Scene, refreshes its masks and
 * requests a rebuild; a type change also clears ready (the old row belongs
 * to the old type). Other Scenes' edits change nothing playing. Context:
 * foreground (the SceneData setters, AutoSave restore, loads, copy).
 */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track)
{
    const uint8_t bit = (uint8_t)(1u << track);

    if (track >= NUM_TRACKS || seq_getTrackPlayedScene(track) != scene_index)
        return;
    gen_refreshMasks(track);
    if (scene_getGenType(scene_index, track) != gen_builtType[track])
        gen_readyMask &= (uint8_t)~bit;
    gen_requestMask |= bit;
}

/*
 * A Scene's Pattern changed (S106 P1; plan §4.2, G9/G11).
 *
 * What: marks the Scene in gen_patSceneDirty; the next service pass requests
 * every generator track that plays it. Ready is kept (a Pattern edit may
 * play stale until the rebuild, G11). Context: any - it is called from
 * pat_markSceneDirty(), which TIM3 reaches through live erase.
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
    if (track >= NUM_TRACKS || lane >= GEN_LANES)
        return;
    gen_stepOverride[track][lane] = (uint8_t)(value & 0x7Fu);
    gen_overrideMask |= (1ul << (track * GEN_LANES + lane));
    gen_requestMask |= (uint8_t)(1u << track);
}

void gen_clearStepOverride(uint8_t track, uint8_t lane)
{
    const uint32_t bit = 1ul << (track * GEN_LANES + lane);

    if (track >= NUM_TRACKS || lane >= GEN_LANES ||
        (gen_overrideMask & bit) == 0u)
        return;
    gen_overrideMask &= ~bit;
    gen_requestMask |= (uint8_t)(1u << track);
}

void gen_clearAllStepOverrides(void)
{
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++)
        if (((gen_overrideMask >> (t * GEN_LANES)) & 0x0Fu) != 0u)
            gen_requestMask |= (uint8_t)(1u << t);
    gen_overrideMask = 0u;
}

/*
 * One bounded foreground pass (S106 P1; plan §4.4).
 *
 * What, in order:
 *  1. Scenes whose Pattern changed request every track that plays them,
 *     whatever its type: a Scene Load replaces the settings directly
 *     (filesystem.c filesystem_commitSceneStage(), no setter), so the
 *     Pattern-dirty mark is the engine's only notice that a type may have
 *     changed. The rebuild refreshes the masks first, so a track whose new
 *     type is `off` costs one mask refresh, and one whose type became `arp`
 *     becomes active (plan G9);
 *  2. one track (round robin) is tested: its effective lanes, or for a
 *     wrapping type its effective length, against what it was built from;
 *  3. at most one requested track is rebuilt.
 * Why: a rebuild is bounded and the service runs at the 500 Hz front-panel
 * cadence (timebase_serviceFrontPanel()), so seven tracks rebuild within
 * 14 ms and no pass blocks the main loop (MEMORY.md: no 1 ms blocking).
 * Context: foreground only.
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
    if (dirty != 0u)
        for (t = 0u; t < NUM_TRACKS; t++)
            if ((dirty >> seq_getTrackPlayedScene(t)) & 1u)
                gen_requestMask |= (uint8_t)(1u << t);

    t = gen_checkCursor;
    gen_checkCursor = (uint8_t)((gen_checkCursor + 1u) % NUM_TRACKS);
    if (((gen_activeMask >> t) & 1u) && ((gen_requestMask >> t) & 1u) == 0u) {
        const uint8_t scene = seq_getTrackPlayedScene(t);
        const gen_type_desc_t *d = gen_typeDesc(scene_getGenType(scene, t));
        uint8_t lane[GEN_LANES];

        gen_effectiveLanes(t, scene, lane);
        if (memcmp(lane, gen_builtLane[t], GEN_LANES) != 0 ||
            (d->wraps_at_length &&
             seq_getEffectiveTrackLength(t) != gen_builtLen[t]))
            gen_requestMask |= (uint8_t)(1u << t);
    }

    for (t = 0u; t < NUM_TRACKS; t++) {
        if ((gen_requestMask >> t) & 1u) {
            gen_rebuildTrack(t);
            break;
        }
    }
}

/*
 * Rebuild now (S106 P1; plan §4.4, Q12).
 *
 * What: rebuilds every requested track in the mask synchronously. Why: the
 * Scene change executor and the per-track assignment call it right after
 * the switch, so the first step in the new Scene is normally ready.
 * Cost: the type's build x tracks (arp x 7 Est. < 420 µs, under the 1 ms
 * rule). Context: foreground.
 */
void gen_buildNow(uint8_t trackMask)
{
    uint8_t t;

    for (t = 0u; t < NUM_TRACKS; t++)
        if (((trackMask & gen_requestMask) >> t) & 1u)
            gen_rebuildTrack(t);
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
    default: return;
    }
    sp->flags |= which;
}

/*
 * Read one generated step (S106 P1; plan §3.2, §4.5).
 *
 * What: *sp starts as the pat_readStepSpecials() defaults (note 63,
 * velocity 100, fill 100, everything else 0) and takes the built type's four
 * slots; the return is the generated trigger. A track not ready returns 0
 * (G10) with defaulted specials, so condition counters stay sane.
 * advanceLive is used by the live arp branch (step 8); without a hold it is
 * ignored. Inputs: track 0..6, step 0..127. Context: TIM3 and foreground;
 * byte reads only. Accessors: seq_stepRead() (sequencer.c), the commit job.
 */
uint8_t gen_readStep(uint8_t track, uint8_t step, uint8_t advanceLive,
                     pat_step_specials_t *sp)
{
    const uint8_t bit = (uint8_t)(1u << track);
    const gen_type_desc_t *d;
    uint8_t k;

    (void)advanceLive;
    sp->note = PAT_DEFAULT_NOTE;
    sp->velocity = PAT_DEFAULT_VELOCITY;
    sp->condition = 0u;
    sp->roll = 0u;
    sp->timing = 0u;
    sp->rhythm = 0u;
    sp->fill = 100u;
    sp->flags = 0u;
    if (track >= NUM_TRACKS || step >= NUM_STEPS ||
        (gen_readyMask & bit) == 0u)
        return 0u;
    d = gen_typeDesc(gen_builtType[track]);
    for (k = 0u; k < GEN_SPECIAL_SLOTS; k++)
        gen_applySpecial(sp, d->special_bit[k], gen_spec[track][step][k]);
    return (uint8_t)((gen_trig[track][step >> 3u] >> (step & 7u)) & 1u);
}

/*
 * The trigger the Generator page shows for one step (S106 P1; plan G29).
 * Output: the generated bit for a ready, non-pass track; the Pattern bit for
 * a pass or off track (what plays). Context: foreground.
 */
uint8_t gen_outputBit(uint8_t track, uint8_t step)
{
    const uint8_t bit = (uint8_t)(1u << track);

    if (track >= NUM_TRACKS || step >= NUM_STEPS)
        return 0u;
    if ((gen_activeMask & bit) == 0u || (gen_passMask & bit) != 0u)
        return pat_isStepActive(track, step, seq_getTrackPlayedScene(track));
    if ((gen_readyMask & bit) == 0u)
        return 0u;
    return (uint8_t)((gen_trig[track][step >> 3u] >> (step & 7u)) & 1u);
}

uint8_t gen_takeUiChanged(void)
{
    const uint8_t m = gen_uiChanged;

    gen_uiChanged = 0u;
    return m;
}

/* Step 6 stubs, replaced by the commit job at step 10 (S106 P1). */
uint8_t gen_requestCommit(uint8_t track, uint8_t scene) { (void)track; (void)scene; return 0u; }
uint8_t gen_commitRunning(void) { return 0u; }
