#include "SceneModTargets.h"
#include "MenuText.h"
#include "PatternData.h"
#include "GeneratorEngine.h"
#include <string.h>

#define SCENE_MOD_TARGET_BASE ((uint16_t)INSTRUMENT_VOICE_ID_COUNT)
#define SCENE_MOD_TARGET_ID(index_) \
    ((scene_mod_target_id_t)(SCENE_MOD_TARGET_BASE + (uint16_t)(index_)))
#define SCENE_MOD_TARGET_COUNT \
    ((uint8_t)(sizeof(scene_mod_targets) / sizeof(scene_mod_targets[0])))

/*
 * One generator lane row (S106 P7, layout B).
 *
 * What: the row of lane k at table index index_: kind GEN_LANE, track in
 * voice_slot, 0..127, step automation only, no name strings (the formatters
 * build them, SD1). Why: lanes are rows like every other target, so the
 * descriptor pointer has no lifetime rule; the formatters keep 35 name pairs
 * out of flash. Every field is initialised (no -Wmissing-field-initializers,
 * P2 L17).
 */
#define SCENE_MOD_GEN_LANE_ROW(index_, k_) \
    { SCENE_MOD_TARGET_ID(index_), SCENE_MOD_TARGET_KIND_GEN_LANE, \
      (uint8_t)((k_) / SCENE_MOD_GEN_LANES), 0u, 127u, \
      SCENE_MOD_TARGET_USE_AUTOMATION, 0, 0, 0 }

/*
 * Scene target metadata.
 *
 * Inputs: none at runtime; this immutable table defines the Scene-target
 * namespace. Output: the table order is also picker order. Row 6 is the
 * retired `srt` placeholder (S075); its ID stays reserved so later IDs do not
 * move.
 */
static const scene_mod_target_descriptor_t scene_mod_targets[] = {
    { SCENE_MOD_TARGET_ID(0u), SCENE_MOD_TARGET_KIND_VOICE_MORPH, 0u,
      0u, 255u, SCENE_MOD_TARGET_USE_VELOCITY | SCENE_MOD_TARGET_USE_LFO |
      SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "1 Morph", "1vm" },
    { SCENE_MOD_TARGET_ID(1u), SCENE_MOD_TARGET_KIND_VOICE_MORPH, 1u,
      0u, 255u, SCENE_MOD_TARGET_USE_VELOCITY | SCENE_MOD_TARGET_USE_LFO |
      SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "2 Morph", "2vm" },
    { SCENE_MOD_TARGET_ID(2u), SCENE_MOD_TARGET_KIND_VOICE_MORPH, 2u,
      0u, 255u, SCENE_MOD_TARGET_USE_VELOCITY | SCENE_MOD_TARGET_USE_LFO |
      SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "3 Morph", "3vm" },
    { SCENE_MOD_TARGET_ID(3u), SCENE_MOD_TARGET_KIND_VOICE_MORPH, 3u,
      0u, 255u, SCENE_MOD_TARGET_USE_VELOCITY | SCENE_MOD_TARGET_USE_LFO |
      SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "4 Morph", "4vm" },
    { SCENE_MOD_TARGET_ID(4u), SCENE_MOD_TARGET_KIND_VOICE_MORPH, 4u,
      0u, 255u, SCENE_MOD_TARGET_USE_VELOCITY | SCENE_MOD_TARGET_USE_LFO |
      SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "5 Morph", "5vm" },
    { SCENE_MOD_TARGET_ID(5u), SCENE_MOD_TARGET_KIND_VOICE_MORPH, 5u,
      0u, 255u, SCENE_MOD_TARGET_USE_VELOCITY | SCENE_MOD_TARGET_USE_LFO |
      SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "6 Morph", "6vm" },
    { SCENE_MOD_TARGET_ID(6u), SCENE_MOD_TARGET_KIND_RETIRED, 0xffu,
      0u, 0u, 0u, "Scene", "--------", "---" },
    { SCENE_MOD_TARGET_ID(7u), SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY, 5u,
      0u, 127u, SCENE_MOD_TARGET_USE_VELOCITY | SCENE_MOD_TARGET_USE_LFO |
      SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "7 Decay", "7dc" },
    /*
     * S106 P7 (D1, layout B): indices 8..13 were the audio-out targets
     * (1ou..6ou). Audio out is no longer step-automatable; the setting, its
     * cell and its persistence stay. The IDs carry generator lanes k 0..5
     * (track 1 lanes 1..5, track 2 lane 1).
     */
    SCENE_MOD_GEN_LANE_ROW(8u, 0u),  SCENE_MOD_GEN_LANE_ROW(9u, 1u),
    SCENE_MOD_GEN_LANE_ROW(10u, 2u), SCENE_MOD_GEN_LANE_ROW(11u, 3u),
    SCENE_MOD_GEN_LANE_ROW(12u, 4u), SCENE_MOD_GEN_LANE_ROW(13u, 5u),
    /*
     * Step-only per-voice FX-send targets (IDs 398..403).
     *
     * Inputs: seven-bit Pattern values. Output: a runtime-only send overlay
     * (preset_setFxSendStepOverride()) that the mixer reads each block
     * through preset_getEffectiveFxSendAmount(), so the send is audible on
     * the live FX bus (Session 072 step 5). Keeping these entries in the
     * shared table makes Menu, Pattern validation, and the foreground drain
     * agree on one namespace.
     */
    { SCENE_MOD_TARGET_ID(14u), SCENE_MOD_TARGET_KIND_FX_SEND, 0u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "1 FxSend", "1fx" },
    { SCENE_MOD_TARGET_ID(15u), SCENE_MOD_TARGET_KIND_FX_SEND, 1u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "2 FxSend", "2fx" },
    { SCENE_MOD_TARGET_ID(16u), SCENE_MOD_TARGET_KIND_FX_SEND, 2u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "3 FxSend", "3fx" },
    { SCENE_MOD_TARGET_ID(17u), SCENE_MOD_TARGET_KIND_FX_SEND, 3u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "4 FxSend", "4fx" },
    { SCENE_MOD_TARGET_ID(18u), SCENE_MOD_TARGET_KIND_FX_SEND, 4u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "5 FxSend", "5fx" },
    { SCENE_MOD_TARGET_ID(19u), SCENE_MOD_TARGET_KIND_FX_SEND, 5u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION,
      "Voice", "6 FxSend", "6fx" },
    /*
     * Scene Effect Morph `fxm` (ID 404; Session 072 step 9).
     *
     * Pattern automation and LFO (`scn` namespace) reach EffectsManager as
     * runtime-only Morph-base layers following the Scene rule. Velocity is
     * deliberately absent; retained edits stay on the Effect page `mrp`.
     */
    { SCENE_MOD_TARGET_ID(20u), SCENE_MOD_TARGET_KIND_EFFECT_MORPH, 0xffu,
      0u, 255u, SCENE_MOD_TARGET_USE_LFO | SCENE_MOD_TARGET_USE_AUTOMATION,
      "Effect", "FX Morph", "fxm" },
    /*
     * S078 §5.5: per-track step-automation targets for the morphable timing
     * parameters. IDs 405..411 are length, 412..418 scale, and 419..425
     * shuffle; voice_slot carries the track index for seq_applySceneAutomation().
     * Only the automation flag is offered: these are pattern-timing values, not
     * velocity/LFO modulation destinations.
     */
    { SCENE_MOD_TARGET_ID(21u), SCENE_MOD_TARGET_KIND_TRACK_LENGTH, 0u,
      1u, 128u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "1 Len", "1ln" },
    { SCENE_MOD_TARGET_ID(22u), SCENE_MOD_TARGET_KIND_TRACK_LENGTH, 1u,
      1u, 128u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "2 Len", "2ln" },
    { SCENE_MOD_TARGET_ID(23u), SCENE_MOD_TARGET_KIND_TRACK_LENGTH, 2u,
      1u, 128u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "3 Len", "3ln" },
    { SCENE_MOD_TARGET_ID(24u), SCENE_MOD_TARGET_KIND_TRACK_LENGTH, 3u,
      1u, 128u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "4 Len", "4ln" },
    { SCENE_MOD_TARGET_ID(25u), SCENE_MOD_TARGET_KIND_TRACK_LENGTH, 4u,
      1u, 128u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "5 Len", "5ln" },
    { SCENE_MOD_TARGET_ID(26u), SCENE_MOD_TARGET_KIND_TRACK_LENGTH, 5u,
      1u, 128u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "6 Len", "6ln" },
    { SCENE_MOD_TARGET_ID(27u), SCENE_MOD_TARGET_KIND_TRACK_LENGTH, 6u,
      1u, 128u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "7 Len", "7ln" },
    { SCENE_MOD_TARGET_ID(28u), SCENE_MOD_TARGET_KIND_TRACK_SCALE, 0u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "1 Scale", "1sc" },
    { SCENE_MOD_TARGET_ID(29u), SCENE_MOD_TARGET_KIND_TRACK_SCALE, 1u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "2 Scale", "2sc" },
    { SCENE_MOD_TARGET_ID(30u), SCENE_MOD_TARGET_KIND_TRACK_SCALE, 2u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "3 Scale", "3sc" },
    { SCENE_MOD_TARGET_ID(31u), SCENE_MOD_TARGET_KIND_TRACK_SCALE, 3u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "4 Scale", "4sc" },
    { SCENE_MOD_TARGET_ID(32u), SCENE_MOD_TARGET_KIND_TRACK_SCALE, 4u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "5 Scale", "5sc" },
    { SCENE_MOD_TARGET_ID(33u), SCENE_MOD_TARGET_KIND_TRACK_SCALE, 5u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "6 Scale", "6sc" },
    { SCENE_MOD_TARGET_ID(34u), SCENE_MOD_TARGET_KIND_TRACK_SCALE, 6u,
      0u, 127u, SCENE_MOD_TARGET_USE_AUTOMATION, "Track", "7 Scale", "7sc" },
    /*
     * S106 P7 (D1, layout B): indices 35..41 were the shuffle targets
     * (1sh..7sh). Shuffle is no longer step-automatable (its Normal value,
     * Morph endpoint and menu edit stay). Indices 35..63 carry generator
     * lanes k 6..34, so the block is full: 64 rows, 0 spare.
     */
    SCENE_MOD_GEN_LANE_ROW(35u, 6u),  SCENE_MOD_GEN_LANE_ROW(36u, 7u),
    SCENE_MOD_GEN_LANE_ROW(37u, 8u),  SCENE_MOD_GEN_LANE_ROW(38u, 9u),
    SCENE_MOD_GEN_LANE_ROW(39u, 10u), SCENE_MOD_GEN_LANE_ROW(40u, 11u),
    SCENE_MOD_GEN_LANE_ROW(41u, 12u), SCENE_MOD_GEN_LANE_ROW(42u, 13u),
    SCENE_MOD_GEN_LANE_ROW(43u, 14u), SCENE_MOD_GEN_LANE_ROW(44u, 15u),
    SCENE_MOD_GEN_LANE_ROW(45u, 16u), SCENE_MOD_GEN_LANE_ROW(46u, 17u),
    SCENE_MOD_GEN_LANE_ROW(47u, 18u), SCENE_MOD_GEN_LANE_ROW(48u, 19u),
    SCENE_MOD_GEN_LANE_ROW(49u, 20u), SCENE_MOD_GEN_LANE_ROW(50u, 21u),
    SCENE_MOD_GEN_LANE_ROW(51u, 22u), SCENE_MOD_GEN_LANE_ROW(52u, 23u),
    SCENE_MOD_GEN_LANE_ROW(53u, 24u), SCENE_MOD_GEN_LANE_ROW(54u, 25u),
    SCENE_MOD_GEN_LANE_ROW(55u, 26u), SCENE_MOD_GEN_LANE_ROW(56u, 27u),
    SCENE_MOD_GEN_LANE_ROW(57u, 28u), SCENE_MOD_GEN_LANE_ROW(58u, 29u),
    SCENE_MOD_GEN_LANE_ROW(59u, 30u), SCENE_MOD_GEN_LANE_ROW(60u, 31u),
    SCENE_MOD_GEN_LANE_ROW(61u, 32u), SCENE_MOD_GEN_LANE_ROW(62u, 33u),
    SCENE_MOD_GEN_LANE_ROW(63u, 34u),
};

/* Scene targets occupy block 6, exactly 64 IDs before Effect block 7. */
_Static_assert(SCENE_MOD_TARGET_COUNT <= 64u,
               "Scene target table exceeds its 64-ID block");

/* S106 P7: layout B fills the block exactly; a 65th row has no ID. */
_Static_assert(SCENE_MOD_TARGET_COUNT == 64u,
               "layout B: 29 surviving rows + 35 generator lanes = 64");

static void sceneModTarget_copyPadded(char *dst, const char *src, uint8_t width)
{
    uint8_t i = 0u;

    /*
     * Copy normal C strings into fixed LCD fields.
     *
     * Inputs: destination field, source string, and exact field width. Output:
     * dst is filled with source characters up to width or terminator, then
     * padded with spaces. This local helper keeps Scene target rendering
     * independent from menu.c internals while preserving the same no-leak
     * display contract used by descriptor target labels.
     */
    if (src) {
        while (i < width && src[i]) {
            dst[i] = src[i];
            i++;
        }
    }
    while (i < width) {
        dst[i] = ' ';
        i++;
    }
}

uint8_t sceneModTarget_isSceneTarget(uint16_t id)
{
    /*
     * Classify one stored target ID.
     *
     * Input: any target value from menu/Scene storage. Output: nonzero only
     * for IDs inside the Scene target namespace. This tiny predicate is kept
     * public because Menu and InstrumentManager both need to branch between
     * voice descriptor IDs and Scene target IDs without duplicating the base
     * range math.
     */
    return (uint8_t)(id >= SCENE_MOD_TARGET_BASE &&
                     id < (uint16_t)(SCENE_MOD_TARGET_BASE +
                                      SCENE_MOD_TARGET_COUNT));
}

const scene_mod_target_descriptor_t *sceneModTarget_descriptor(uint16_t id)
{
    /*
     * Decode one stored Scene target ID.
     *
     * Input: any 16-bit target value from Menu/Scene storage. Output: the
     * immutable descriptor for valid Scene target IDs, otherwise NULL. The ID
     * range starts after the packed voice descriptor range so stale or
     * instrument-local IDs cannot be mistaken for Scene settings.
     */
    if (!sceneModTarget_isSceneTarget(id))
        return 0;
    return &scene_mod_targets[id - SCENE_MOD_TARGET_BASE];
}

uint8_t sceneModTarget_valid(uint16_t id, scene_mod_target_use_t use)
{
    const scene_mod_target_descriptor_t *descriptor =
        sceneModTarget_descriptor(id);

    /*
     * Validate a Scene target for one modulation use.
     *
     * Inputs: stored target ID and requested use flag. Output: nonzero only
     * when the ID belongs to the Scene namespace and the target opts into that
     * use. Scene-level targets (including Effect Morph `fxm`) are added to the
     * table without changing traversal logic; Effect parameters are the
     * separate block-7 namespace owned by EffectsManager.
     */
    /*
     * S106 P7: a generator lane is offered only while the track's played
     * type has a field on it (gen_laneInUse()); with no type registered in
     * firmware none is offered (C3).
     */
    if (descriptor && descriptor->kind == SCENE_MOD_TARGET_KIND_GEN_LANE) {
        uint8_t track;
        uint8_t lane;

        return (uint8_t)(((descriptor->use_flags & (uint8_t)use) != 0u) &&
                         sceneModTarget_genLaneOf(id, &track, &lane) &&
                         gen_laneInUse(track, lane));
    }
    return (uint8_t)(descriptor &&
                     ((descriptor->use_flags & (uint8_t)use) != 0u));
}

uint16_t sceneModTarget_voiceMorphId(uint8_t voice_slot)
{
    uint8_t i;

    /*
     * Resolve one voice Morph Scene target without exposing table order.
     *
     * Inputs: zero-based voice slot. Output: the canonical Scene target ID for
     * that voice's Morph amount, or INSTRUMENT_PARAM_INVALID when the slot is
     * outside the current six-voice Scene target set. Velocity target storage
     * uses this to expand its one retained own-Morph byte token at runtime.
     */
    for (i = 0u; i < SCENE_MOD_TARGET_COUNT; i++) {
        if (scene_mod_targets[i].kind == SCENE_MOD_TARGET_KIND_VOICE_MORPH &&
            scene_mod_targets[i].voice_slot == voice_slot) {
            return scene_mod_targets[i].id;
        }
    }
    return INSTRUMENT_PARAM_INVALID;
}

/*
 * Resolve the Scene target ID of Effect Morph `fxm` (S075).
 *
 * Output: the canonical ID found by kind, so callers do not depend on table
 * order. Client: Menu's pot-clear target resolver.
 */
uint16_t sceneModTarget_effectMorphId(void)
{
    uint8_t i;

    for (i = 0u; i < SCENE_MOD_TARGET_COUNT; i++)
        if (scene_mod_targets[i].kind == SCENE_MOD_TARGET_KIND_EFFECT_MORPH)
            return scene_mod_targets[i].id;
    return INSTRUMENT_PARAM_INVALID;
}

/*
 * Resolve the generated slot-6/track-7 decay target (S075).
 *
 * Output: the canonical Scene target ID for the generated kit setting, or
 * INSTRUMENT_PARAM_INVALID when the immutable target table does not contain
 * it. Client: Menu's clear-mode pot resolver; keeping the lookup here avoids
 * exposing the append-only Scene target row number to Menu.
 */
uint16_t sceneModTarget_slot6DecayId(void)
{
    uint8_t i;

    for (i = 0u; i < SCENE_MOD_TARGET_COUNT; i++)
        if (scene_mod_targets[i].kind ==
            SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY)
            return scene_mod_targets[i].id;
    return INSTRUMENT_PARAM_INVALID;
}

uint8_t sceneModTarget_indexFromId(uint16_t id, uint8_t *index_out)
{
    /*
     * Convert a canonical Scene target ID to its local byte token.
     *
     * Inputs: runtime/display Scene target ID plus optional output pointer.
     * Output: nonzero only for IDs in the Scene namespace. The local index is
     * what lfo_target_param stores when lfo_target_voice is the `scn`
     * namespace, so resident instrument images never carry this wide ID.
     */
    if (!sceneModTarget_isSceneTarget(id))
        return 0u;
    if (index_out)
        *index_out = (uint8_t)(id - SCENE_MOD_TARGET_BASE);
    return 1u;
}

uint16_t sceneModTarget_idFromIndex(uint8_t index)
{
    /*
     * Convert a retained Scene-namespace token to a canonical target ID.
     *
     * Input: local Scene target index from lfo_target_param. Output: the
     * corresponding runtime target ID, or INSTRUMENT_PARAM_INVALID when the
     * token is stale for the current Scene target table.
     */
    if (index >= SCENE_MOD_TARGET_COUNT)
        return INSTRUMENT_PARAM_INVALID;
    return scene_mod_targets[index].id;
}

uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *track, uint8_t *lane)
{
    uint8_t index;
    uint8_t k;

    /*
     * Decode a generator lane ID (S106 P7, layout B).
     *
     * Inputs: any target ID; optional outputs. Output: 1 and track 0..6 /
     * lane 0..4 for a lane ID (index 8..13 -> k 0..5, index 35..63 ->
     * k 6..34), else 0. Pure; any context (TIM3 restore, drain, menu).
     */
    if (!sceneModTarget_indexFromId(id, &index))
        return 0u;
    if (index >= 8u && index <= 13u)
        k = (uint8_t)(index - 8u);
    else if (index >= 35u && index <= 63u)
        k = (uint8_t)(index - 29u);
    else
        return 0u;
    if (track)
        *track = (uint8_t)(k / SCENE_MOD_GEN_LANES);
    if (lane)
        *lane = (uint8_t)(k % SCENE_MOD_GEN_LANES);
    return 1u;
}

uint16_t sceneModTarget_genLaneId(uint8_t track, uint8_t lane)
{
    uint8_t k;

    /* Encode (track, lane) as its lane ID (S106 P7, layout B). */
    if (track >= NUM_TRACKS || lane >= SCENE_MOD_GEN_LANES)
        return INSTRUMENT_PARAM_INVALID;
    k = (uint8_t)(track * SCENE_MOD_GEN_LANES + lane);
    return (uint16_t)(SCENE_MOD_TARGET_BASE + ((k < 6u) ? (8u + k) : (29u + k)));
}

uint8_t sceneModTarget_genLaneRetarget(uint16_t id, uint8_t src_track,
                                       uint8_t dst_track, uint16_t *out)
{
    uint8_t track;
    uint8_t lane;
    uint16_t moved;

    /*
     * Move a copied lane to the destination track (S106 P8; W3, Q6).
     *
     * What: a lane of the copied track becomes the same lane of the
     * destination track; a lane of any other track stays where it is (an
     * entry on the copied steps may drive another track's arp, and keeps
     * doing so). Why: a track copy carries the generator settings (P6
     * §6.1), so its own-lane automation must drive the copy, as Voice
     * Morph and FX send follow their slot. The lane's voice_slot is the
     * track (0..6), not the instrument slot ccCopy_slotOf() gives (track 6
     * shares slot 5). Inputs: a target ID, the copy's tracks. Output: 1 for
     * a lane (with *out set), 0 otherwise. Accessor: ccCopy_retarget()
     * (copyOps.c). Affiliates: sceneModTarget_genLaneOf(),
     * sceneModTarget_genLaneId().
     */
    if (!out || !sceneModTarget_genLaneOf(id, &track, &lane))
        return 0u;
    moved = (track == src_track) ? sceneModTarget_genLaneId(dst_track, lane)
                                 : id;
    *out = (moved == INSTRUMENT_PARAM_INVALID) ? id : moved;
    return 1u;
}

uint8_t sceneModTarget_count(void)
{
    /*
     * Return the current Scene target namespace size.
     *
     * Output is byte-sized by construction; lfo_target_param stores Scene
     * namespace entries as local byte tokens, not canonical runtime IDs.
     */
    return SCENE_MOD_TARGET_COUNT;
}

uint16_t sceneModTarget_step(uint16_t current, int8_t direction,
                             scene_mod_target_use_t use)
{
    uint8_t current_valid = 0u;
    uint8_t current_index = 0u;

    /*
     * Walk the Scene target list with a single off position owned by caller.
     *
     * Inputs: current stored target, signed direction, and requested use.
     * Output: next valid Scene target or INSTRUMENT_PARAM_INVALID when moving
     * below the first target/off. The function does not wrap; callers combine
     * this Scene-only walk with voice-local descriptor walks as needed.
     */
    if (direction == 0)
        return current;

    if (sceneModTarget_valid(current, use)) {
        current_valid = 1u;
        current_index = (uint8_t)(current - SCENE_MOD_TARGET_BASE);
    }

    if (direction > 0) {
        uint8_t i = current_valid ? (uint8_t)(current_index + 1u) : 0u;
        while (i < SCENE_MOD_TARGET_COUNT) {
            if (sceneModTarget_valid(scene_mod_targets[i].id, use))
                return scene_mod_targets[i].id;
            i++;
        }
        return current_valid ? current : INSTRUMENT_PARAM_INVALID;
    }

    if (!current_valid)
        return INSTRUMENT_PARAM_INVALID;
    while (current_index > 0u) {
        current_index--;
        if (sceneModTarget_valid(scene_mod_targets[current_index].id, use))
            return scene_mod_targets[current_index].id;
    }
    return INSTRUMENT_PARAM_INVALID;
}

void sceneModTarget_formatShort(uint16_t id, char out[3])
{
    const scene_mod_target_descriptor_t *descriptor =
        sceneModTarget_descriptor(id);

    /*
     * Format compact Scene target text.
     *
     * Inputs: stored Scene target ID and a three-character output field.
     * Output: the target's short label, or "off" for stale/non-Scene IDs.
     * Menu uses this beside instrument descriptor short-name rendering so both
     * target namespaces can share target-picker widgets without sharing tables.
     */
    if (!descriptor) {
        memcpy(out, menuText_off, 3);
        return;
    }
    /* S106 P7 (SD1): a lane row has no strings; build "1g1".."7g5". */
    if (descriptor->kind == SCENE_MOD_TARGET_KIND_GEN_LANE) {
        uint8_t track;
        uint8_t lane;

        (void)sceneModTarget_genLaneOf(id, &track, &lane);
        out[0] = (char)('1' + track);
        out[1] = 'g';
        out[2] = (char)('1' + lane);
        return;
    }
    sceneModTarget_copyPadded(out, descriptor->short_name, 3u);
}

void sceneModTarget_formatFull(uint16_t id, char out_category[8],
                               char out_long[8])
{
    const scene_mod_target_descriptor_t *descriptor =
        sceneModTarget_descriptor(id);

    /*
     * Format full Scene target text for single-parameter edit view.
     *
     * Inputs: stored Scene target ID and fixed eight-character category/long
     * fields. Output: padded display fields or "off" when invalid. This mirrors
     * descriptor target rendering but reads Scene target metadata instead of
     * the active slot's instrument descriptor table.
     */
    if (!descriptor) {
        memcpy(out_category, menuText_off, 3);
        return;
    }
    /* S106 P7 (SD1): "Track" / "1 Gen 1" built from the index rule. */
    if (descriptor->kind == SCENE_MOD_TARGET_KIND_GEN_LANE) {
        uint8_t track;
        uint8_t lane;

        (void)sceneModTarget_genLaneOf(id, &track, &lane);
        sceneModTarget_copyPadded(out_category, "Track", 8u);
        sceneModTarget_copyPadded(out_long, "1 Gen 1", 8u);
        out_long[0] = (char)('1' + track);
        out_long[6] = (char)('1' + lane);
        return;
    }
    sceneModTarget_copyPadded(out_category, descriptor->category, 8u);
    sceneModTarget_copyPadded(out_long, descriptor->long_name, 8u);
}
