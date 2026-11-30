/*
 * Core/Bank/Scene/Pattern/GeneratorEngine.h
 *
 *  Created on: S106 P7 (2026-11-30; replaces the S106 P1 run-2 draft)
 * -----------------------------------------------------------------------------
 *  Copyright 2026 Brendan Clarke
 * -----------------------------------------------------------------------------
 *  This file is part of the LXR02 Open-Source software.
 * -----------------------------------------------------------------------------
 *
 * GeneratorEngine - per-track pattern generators (S106 P7; S106 P6 §6).
 *
 * What: one generator per track and Scene (scene_gen_settings_t). A track
 * whose type is not off and does not pass through plays its trigger bits
 * and four specials from one device-wide store, rebuilt in the foreground
 * from the track's Pattern (its input). TIM3 only reads the store
 * (gen_readStep(), via sequencer.c seq_stepRead()).
 * Why: plan G1-G11 (S106 P1), with P6's five lanes and P7's reuse rules: a
 * type is data - a registry row, a field table and one build() - and every
 * shared mechanism (Scene bytes, lanes and their automation, Morph, menu
 * cells, the routed read, the hooks) is here or reused, not per type (S106 P7
 * plan C2).
 * Ownership: the store, the masks, the lane overlays. SceneData owns the
 * settings (scene_setGenByte() notifies here); PatternData owns the input.
 * Contexts: TIM3 reads gen_readStep() and the masks. gen_tracksSwitched(),
 * gen_patternChanged() are any-context (PRIMASK, byte stores). Everything
 * else is foreground.
 * Affiliates: GeneratorArp.c (the arp type),
 * sequencer.c (seq_stepRead(), the ato gate, the switch hooks),
 * SceneModTargets.c (GEN_LANE rows), SceneData.c, PatternData.c
 * (pat_markSceneDirty()), menu.c (the Generator page cells), LiveRecord.c
 * (V6, V8), timebase.c (gen_service()).
 */
#ifndef GENERATORENGINE_H_
#define GENERATORENGINE_H_

#include <stdint.h>
#include "PatternData.h"
#include "SceneData.h"

#define GEN_LANES            SCENE_GEN_LANES /* 5 automatable 7-bit lanes */
#define GEN_SPECIAL_SLOTS    4u              /* specials stored per step */
#define GEN_FIELDS_MAX       7u              /* field cells on the page */
#define GEN_TYPE_MASK        0x7Fu
#define GEN_ATO_BIT          0x80u
/*
 * Time budget of one switch-time build (S106 P6 AQ6 (c)): tracks beyond it
 * are built by gen_service(), one per pass. Placeholder until P8 measures
 * the arp's build on the worst Scene. Microseconds on TIM2.
 */
#define GEN_BUILD_BUDGET_US  300u

/* Stored type ids: the registry order is the storage schema. Append only. */
enum {
    GEN_TYPE_OFF = 0u,
    GEN_TYPE_ARP = 1u,      /* S106 P8: the arpeggiator (GeneratorArp.c) */
    GEN_TYPE_COUNT
};

/* Field flags (gen_field_desc_t.flags). */
#define GEN_FIELD_ORDERED   0x01u  /* Morph steps by index (else switches at 50 %) */
#define GEN_FIELD_OFF_ZERO  0x02u  /* value 0 is off: Morph to/from it switches */
#define GEN_FIELD_SIGNED    0x04u  /* shows value - 64 (64 = 0); 0 shows off with OFF_ZERO */

/*
 * One field: a page cell and a bit range of one lane (S106 P7, RE3).
 * No field spans two lanes (P6 D8). count 1..128 values 0..count-1;
 * names: count 3-char names, or NULL to show the number (SIGNED: v - 64).
 */
typedef struct {
    const char *name3;
    const char *long8;
    const char (*names)[4];
    uint8_t lane;
    uint8_t shift;
    uint8_t bits;
    uint8_t count;
    uint8_t def;
    uint8_t flags;
} gen_field_desc_t;

/* Type flags (gen_type_desc_t.flags; S106 P7 PQ9). */
#define GEN_F_PASS_WHEN_EMPTY 0x01u /* every OFF_ZERO field 0: play the Pattern (G22) */
#define GEN_F_WRAPS           0x02u /* the build depends on the effective length */
#define GEN_F_LEGATO_INPUT    0x04u /* live record writes s-l for overlapping notes (V6) */
#define GEN_F_SUSTAIN_ON      0x08u /* choosing the type sets sustain mode on (V9) */
/*
 * The type's ato default (S106 P8, Q12): gen_setType() writes bit 7 of the
 * type byte from this flag at every type change, so ato resets with the
 * lanes. A type without it starts with ato off; off never reads it.
 */
#define GEN_F_ATO_ON          0x10u

/* What a build gets (S106 P7). trig is zeroed; spec rows hold the slot map. */
typedef struct {
    uint8_t track;
    uint8_t scene;
    uint8_t len;                              /* effective length 1..128 */
    const uint8_t *lane;                      /* the effective lanes [GEN_LANES] */
    uint32_t seed;                            /* gen_rand8() seed (AQ5 (a)) */
    uint8_t *trig;                            /* [PATTERN_TRACK_BYTES] */
    uint8_t (*spec)[GEN_SPECIAL_SLOTS];       /* [NUM_STEPS] */
} gen_build_ctx_t;

/* One generator type: data plus its only code, build() (S106 P7 C2). */
typedef struct {
    const char *short3;
    const char *full8;
    const gen_field_desc_t *fields;
    uint8_t field_count;
    uint8_t flags;
    uint8_t slot_map[GEN_SPECIAL_SLOTS];      /* PAT_SPECIAL_*_BIT per slot */
    void (*build)(const gen_build_ctx_t *ctx);
} gen_type_desc_t;

/* One input step as a build reads it (S106 P7, the shared scan). */
typedef struct {
    uint8_t note;       /* the note special, else PAT_DEFAULT_NOTE */
    uint8_t vel;
    uint8_t cond;
    uint8_t len;        /* the step's len (stored fill) */
    uint8_t rlt;        /* the roll/trigger value (SEQ_ROLL_*) */
} gen_input_t;

extern const gen_type_desc_t gen_typeOff;
/* S106 P8: the arpeggiator's registry row (GeneratorArp.c). */
extern const gen_type_desc_t gen_typeArp;

/*
 * TIM3-visible masks (bit t = track t), written in the foreground under
 * PRIMASK: active = the played Scene's type is not off; ready = the store
 * row is valid for the played Scene (G10); pass = the built lanes fall
 * through to the Pattern (G22); atoOff = active and ato off (G3).
 */
extern volatile uint8_t gen_activeMask;
extern volatile uint8_t gen_readyMask;
extern volatile uint8_t gen_passMask;
extern volatile uint8_t gen_atoOffMask;

/* Registry and fields (any foreground context). */
uint8_t gen_typeCount(void);
const gen_type_desc_t *gen_typeDesc(uint8_t type);
const gen_type_desc_t *gen_trackType(uint8_t scene, uint8_t track);
const gen_field_desc_t *gen_fieldDesc(uint8_t scene, uint8_t track,
                                      uint8_t field);
uint8_t gen_fieldGet(const gen_field_desc_t *f, const uint8_t lane[GEN_LANES]);
void gen_fieldSet(const gen_field_desc_t *f, uint8_t value,
                  uint8_t lane[GEN_LANES]);
uint8_t gen_fieldMergeLane(const gen_field_desc_t *f, uint8_t laneByte,
                           uint8_t value);
void gen_fieldText3(const gen_field_desc_t *f, uint8_t value, char out[3]);
uint8_t gen_fieldsOfTarget(uint8_t scene, uint8_t track, uint16_t target);
uint8_t gen_laneInUse(uint8_t track, uint8_t lane);
/*
 * A lane target's stored Normal lane byte (S106 P8, W2). *value receives
 * scene's lane[track][lane] (7-bit) and 1 is returned for a GEN_LANE ID;
 * any other target returns 0 and leaves *value alone. Reads the Normal
 * endpoint only (never the Morph view or a step overlay). Foreground.
 */
uint8_t gen_laneStoredValue(uint8_t scene, uint16_t target, uint8_t *value);
uint8_t gen_trackRoutes(uint8_t track);
uint8_t gen_typeFlags(uint8_t scene, uint8_t track);
void gen_setType(uint8_t scene, uint8_t track, uint8_t type, uint8_t primary);

/* Shared build helpers (foreground). */
uint8_t gen_readInput(uint8_t track, uint8_t scene, uint8_t step,
                      gen_input_t *in);
void gen_relMask(uint8_t track, uint8_t scene, uint8_t len,
                 uint8_t mask[PATTERN_TRACK_BYTES]);
uint8_t gen_rand8(uint32_t seed, uint8_t k);

/* Notifications and service. */
void gen_tracksSwitched(uint8_t trackMask);            /* any context */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track);
void gen_sceneReplaced(uint8_t scene_index);
void gen_patternChanged(uint8_t scene_index);          /* any context */
void gen_service(void);
void gen_buildNow(uint8_t trackMask);

/* Step-automation lane overlays (the drain, the restore, R12). */
void gen_setStepOverride(uint8_t track, uint8_t lane, uint8_t value);
void gen_clearStepOverride(uint8_t track, uint8_t lane);
void gen_clearAllStepOverrides(void);
void gen_effectiveLanes(uint8_t track, uint8_t scene, uint8_t out[GEN_LANES]);

/* Readers: gen_readStep() TIM3 and foreground; the rest foreground. */
uint8_t gen_readStep(uint8_t track, uint8_t step, pat_step_specials_t *sp);
uint8_t gen_outputBit(uint8_t track, uint8_t step);
uint8_t gen_takeUiChanged(void);

#endif /* GENERATORENGINE_H_ */
