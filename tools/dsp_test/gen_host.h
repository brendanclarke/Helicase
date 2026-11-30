/*
 * gen_host.h - host stand-ins for the GeneratorEngine laws (S106 P7).
 *
 * What:       the types, constants and external symbols GeneratorEngine.c
 *             references, backed by the host arrays the laws set:
 *               host_gen[17]      each Scene's scene_gen_settings_t
 *               host_played[7]    each track's played Scene
 *               host_active       the active Scene
 *               host_len[7]       the effective track lengths
 *               host_amount[17][6] the resolved per-slot Morph amounts
 *               host_trig[17][7][128] Pattern trigger bits
 *               host_spec[17][7][128] Pattern specials
 *               host_region[17]   the Pattern address arrays (empty rel mask)
 *             Only dependencies are stood in for: the engine, its headers'
 *             types and the SceneData/public entry points are the firmware's
 *             own declarations, compiled from the same source in the firmware
 *             object, not rewritten here.
 * Why:        the engine is built from its own text (GeneratorEngine.c) with
 *             -DGEN_HOST_TEST, so its logic, registry dispatch, masks and
 *             stores are what the laws exercise. The real module headers are
 *             skipped by defining their include guards; the fields used are
 *             declared with the firmware's names and widths.
 * Inputs:     the laws write the host arrays directly.
 * Accessors:  modules/gen_engine.c and modules/gen_routing.c (both compile
 *             GeneratorEngine.c with -include gen_host.h).
 * Affiliates: Core/Bank/Scene/Pattern/GeneratorEngine.c/.h.
 */
#ifndef GEN_HOST_H
#define GEN_HOST_H

#include <stdint.h>
#include <string.h>

/* Skip the firmware headers the engine includes. */
#define SCENE_DATA_H_
#define PATTERNDATA_H_
#define SCENE_MOD_TARGETS_H_
#define SEQUENCER_H_
#define PRESET_MORPH_ENGINE_H_
#define TIMEBASE_H_
#define CONFIG_H_

#define NUM_TRACKS              7u
#define NUM_STEPS               128u
#define NUM_STEPS_PER_BAR       16u
#define PATTERN_TRACK_BYTES     (NUM_STEPS / 8u)
#define PAT_DEFAULT_NOTE        63u
#define PAT_DEFAULT_VELOCITY    100u
#define PAT_ADDR_SPECIALS_BIT   (1u << 14)
#define PAT_ADDR_OFFSET_MASK    0x3FFFu
#define PAT_SPECIAL_NOTE_BIT    (1u << 0)
#define PAT_SPECIAL_VEL_BIT     (1u << 1)
#define PAT_SPECIAL_COND_BIT    (1u << 2)
#define PAT_SPECIAL_ROLL_BIT    (1u << 3)
#define PAT_SPECIAL_TIMING_BIT  (1u << 4)
#define PAT_SPECIAL_RHYTHM_BIT  (1u << 5)
#define PAT_SPECIAL_FILL_BIT    (1u << 6)
#define SEQ_ROLL_REL            13u
#define SEQ_ROLL_IS_RATE(r)     ((uint8_t)((r) >= 1u && (r) <= 9u))

#define SCENE_GEN_LANES         5u
#define SCENE_GEN_OFFSET_TYPE   0u
#define SCENE_GEN_OFFSET_LANE   (NUM_TRACKS)
#define SCENE_GEN_OFFSET_MORPH  (NUM_TRACKS + NUM_TRACKS * SCENE_GEN_LANES)
#define SCENE_GEN_BYTES         (NUM_TRACKS * (1u + 2u * SCENE_GEN_LANES))
#define SCENE_MOD_GEN_LANES     5u

typedef struct {
    uint8_t type[NUM_TRACKS];
    uint8_t lane[NUM_TRACKS][SCENE_GEN_LANES];
    uint8_t lane_morph[NUM_TRACKS][SCENE_GEN_LANES];
} scene_gen_settings_t;

typedef struct {
    uint8_t note;
    uint8_t velocity;
    uint8_t condition;
    uint8_t roll;
    uint8_t timing;
    uint8_t rhythm;
    uint8_t fill;
    uint8_t flags;
} pat_step_specials_t;

typedef struct {
    uint16_t address[NUM_TRACKS][NUM_STEPS];
} pat_scene_region_t;

#define GEN_HOST_SCENES 17u

/* Shared host state (defined once in modules/gen_engine.c). */
extern scene_gen_settings_t host_gen[GEN_HOST_SCENES];
extern uint8_t host_played[NUM_TRACKS];
extern uint8_t host_active;
extern uint8_t host_len[NUM_TRACKS];
extern uint8_t host_amount[GEN_HOST_SCENES][6];
extern uint8_t host_trig[GEN_HOST_SCENES][NUM_TRACKS][NUM_STEPS];
extern pat_step_specials_t host_spec[GEN_HOST_SCENES][NUM_TRACKS][NUM_STEPS];
extern pat_scene_region_t host_region[GEN_HOST_SCENES];
extern uint32_t host_tim2;
extern uint32_t host_tim2_step;

/* Recorded calls. */
extern uint8_t host_sustain_calls;
extern uint8_t host_release_calls;
extern uint8_t host_release_brk;

/* Cortex-M intrinsics (PRIMASK sections are no-ops on the host). */
static inline uint32_t __get_PRIMASK(void) { return 0u; }
static inline void __disable_irq(void) { }
static inline void __set_PRIMASK(uint32_t v) { (void)v; }

static inline uint8_t scene_getActiveIndex(void) { return host_active; }

static inline const scene_gen_settings_t *scene_getGenSettings(uint8_t s)
{
    return (s < GEN_HOST_SCENES) ? &host_gen[s] : 0;
}

/* Filled in after the engine link; the engine's setter calls it. */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track);

static inline void scene_setGenByte(uint8_t s, uint8_t off, uint8_t v)
{
    uint8_t track;

    if (s >= GEN_HOST_SCENES || off >= SCENE_GEN_BYTES)
        return;
    if (off >= SCENE_GEN_OFFSET_LANE)
        v &= 0x7Fu;
    ((uint8_t *)&host_gen[s])[off] = v;
    track = (off < SCENE_GEN_OFFSET_LANE)
        ? off
        : (uint8_t)(((off - SCENE_GEN_OFFSET_LANE) %
                     (NUM_TRACKS * SCENE_GEN_LANES)) / SCENE_GEN_LANES);
    gen_sceneSettingChanged(s, track);
}

static inline uint8_t seq_getTrackPlayedScene(uint8_t track)
{
    return (track < NUM_TRACKS) ? host_played[track] : host_active;
}

static inline uint8_t seq_getEffectiveTrackLength(uint8_t track)
{
    return (track < NUM_TRACKS && host_len[track] >= 1u) ? host_len[track]
                                                         : 16u;
}

static inline void seq_releaseTrackHolds(uint8_t track, uint8_t brk)
{
    (void)track;
    host_release_calls++;
    host_release_brk = brk;
}

static inline uint8_t presetMorph_getResolvedVoiceAmount(uint8_t scene,
                                                         uint8_t slot)
{
    return (scene < GEN_HOST_SCENES && slot < 6u) ? host_amount[scene][slot]
                                                  : 0u;
}

static inline uint8_t pat_isStepActive(uint8_t track, uint8_t step,
                                       uint8_t scene)
{
    return (scene < GEN_HOST_SCENES && track < NUM_TRACKS && step < NUM_STEPS)
           ? host_trig[scene][track][step] : 0u;
}

static inline pat_step_specials_t pat_readStepSpecials(uint8_t scene,
                                                       uint8_t track,
                                                       uint8_t step)
{
    if (scene < GEN_HOST_SCENES && track < NUM_TRACKS && step < NUM_STEPS)
        return host_spec[scene][track][step];
    {
        pat_step_specials_t sp;
        memset(&sp, 0, sizeof(sp));
        sp.note = PAT_DEFAULT_NOTE;
        sp.velocity = PAT_DEFAULT_VELOCITY;
        sp.fill = 100u;
        return sp;
    }
}

static inline const pat_scene_region_t *pat_sceneRegion(uint8_t scene)
{
    return (scene < GEN_HOST_SCENES) ? &host_region[scene] : 0;
}

/* The host Pattern carries no automation entries; the ato gate is the law. */
static inline uint8_t pat_stepAutomationCount(uint8_t scene, uint8_t track,
                                              uint8_t step)
{
    (void)scene; (void)track; (void)step;
    return 0u;
}

static inline void pat_setTrackSustain(uint8_t scene, uint8_t track, uint8_t on)
{
    (void)scene; (void)track; (void)on;
    host_sustain_calls++;
}

/* A scripted 1 us clock: each read advances host_tim2_step (default 200 us),
 * so GEN_BUILD_BUDGET_US's 300 us budget allows exactly one build per call
 * (GE-3 sets the step to two thirds of the budget, so the law does not
 * encode the constant). */
static inline uint32_t timebase_tim2Now(void)
{
    uint32_t v = host_tim2;
    host_tim2 += host_tim2_step ? host_tim2_step : 200u;
    return v;
}
static inline uint32_t timebase_tim2Delta(uint32_t newer, uint32_t older)
{
    return newer - older;
}

/* The engine's index math (SceneModTargets.c) for gen_fieldsOfTarget(). */
uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *track, uint8_t *lane);

static inline void host_resetPatterns(void)
{
    unsigned s, t, k;

    memset(host_trig, 0, sizeof(host_trig));
    memset(host_region, 0, sizeof(host_region));
    for (s = 0u; s < GEN_HOST_SCENES; s++)
        for (t = 0u; t < NUM_TRACKS; t++)
            for (k = 0u; k < NUM_STEPS; k++) {
                pat_step_specials_t *sp = &host_spec[s][t][k];

                memset(sp, 0, sizeof(*sp));
                sp->note = PAT_DEFAULT_NOTE;
                sp->velocity = PAT_DEFAULT_VELOCITY;
                sp->fill = 100u;
            }
}

#endif /* GEN_HOST_H */
