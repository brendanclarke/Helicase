/*
 * Core/Bank/Scene/Pattern/GeneratorEngine.h
 *
 *  Created on: S106 P1 (2026-11-28)
 * -----------------------------------------------------------------------------
 *  Copyright 2026 Brendan Clarke
 * -----------------------------------------------------------------------------
 *  This file is part of the LXR02 Open-Source software.
 * -----------------------------------------------------------------------------
 *
 * GeneratorEngine - per-track pattern generators (S106 P1).
 *
 * What: one generator per track, chosen per Scene (scene_settings_t.gen_*).
 * A track whose generator is not `off` plays its trigger bits and four
 * specials from one device-wide store (gen_trig/gen_spec, 3,696 B) instead of
 * its Pattern. The store is rebuilt in the foreground when the track's
 * played Scene changes, its Pattern changes, one of its effective lanes
 * changes, or (for types that wrap) its effective length changes.
 * Why: plan G1-G11. The store exists once for the device, so a rebuild is a
 * bounded foreground job, never a TIM3 one; TIM3 only reads it.
 * Ownership: this module owns the store and the masks; it reads Patterns only
 * through pat_* and writes them only through the copy/clear commit job
 * (copyClearService.c). SceneData owns the settings; the setters tell this
 * module (gen_sceneSettingChanged()).
 * Contexts: TIM3 reads gen_readStep() and the masks; everything else is
 * foreground. gen_tracksSwitched() and gen_patternChanged() are also safe
 * inside PRIMASK sections and from TIM3.
 * Affiliates: GeneratorArp.c (the first type), menuGenerator.c (the page),
 * sequencer.c (seq_stepRead(), the ato gate, the switch hooks),
 * PatternData.c (pat_markSceneDirty() hook), SceneModTargets.c (lanes).
 */
#ifndef GENERATORENGINE_H_
#define GENERATORENGINE_H_

#include <stdint.h>
#include "PatternData.h"

#define GEN_LANES          4u   /* automatable 7-bit lanes per track */
#define GEN_FIXED_PARAMS   4u   /* non-automatable bytes per track */
#define GEN_SPECIAL_SLOTS  4u   /* specials stored per generated step */
#define GEN_FIELDS_MAX     8u   /* logical fields packed into the lanes */
#define GEN_TYPE_MASK      0x7Fu
#define GEN_ATO_BIT        0x80u

/* Stored type ids: the registry order is the storage schema. Append only. */
enum {
    GEN_TYPE_OFF = 0u,
    GEN_TYPE_ARP = 1u,      /* GeneratorArp.c; registered at step 8 */
    GEN_TYPE_COUNT
};

/* Field flags (gen_field_desc_t.flags). */
#define GEN_FIELD_ORDERED   0x01u  /* Morph steps by index; else switches at 50 % */
#define GEN_FIELD_ZERO_OFF  0x02u  /* index 0 is `off`: Morph to/from it switches */

/* One part of a field: `bits` bits at `shift` in lane `lane` (0..3). */
typedef struct {
    uint8_t lane;
    uint8_t shift;
    uint8_t bits;
} gen_field_part_t;

/*
 * One logical field (a cell on the Generator page).
 *
 * What: its 3-letter and 8-letter names, its value count (1..16) and default
 * index, its Morph rule, its value names or display numbers, and where its
 * bits live. A split field has two parts: part[0] holds the low bits,
 * part[1] the high bits (plan §6.3: in3 and vel). Values are indices
 * 0..count-1; an index above count-1 read from a lane reads as count-1.
 */
typedef struct {
    const char *name3;
    const char *long8;
    uint8_t count;
    uint8_t def;
    uint8_t flags;
    const char (*names)[4];     /* count names, or NULL */
    const uint8_t *numbers;     /* count display numbers, or NULL (index) */
    uint8_t parts;              /* 1 or 2 */
    gen_field_part_t part[2];
} gen_field_desc_t;

/*
 * One generator type (the registry entry).
 *
 * passes(): nonzero when these effective lanes make the type fall through to
 * the track's own steps (plan G22). build(): writes the 128 steps of `track`
 * into `spec` (the store row, written in place) and the trigger image into
 * `trig` (published by the engine afterwards); bounded, foreground.
 * commitStep(): may rewrite one built step's specials before a commit writes
 * it (NULL: write as built). passthrough_bits: specials a commit keeps from
 * the Pattern step (plan G43). wraps_at_length: the build depends on the
 * effective track length, so a length change rebuilds.
 */
typedef struct {
    const char *short3;
    const char *full8;
    uint8_t field_count;
    const gen_field_desc_t *fields;
    uint8_t fixed_count;
    const gen_field_desc_t *fixed;
    uint8_t special_bit[GEN_SPECIAL_SLOTS];
    uint8_t passthrough_bits;
    uint8_t wraps_at_length;
    uint8_t (*passes)(const uint8_t lane[GEN_LANES]);
    void (*build)(uint8_t track, uint8_t scene,
                  const uint8_t lane[GEN_LANES],
                  const uint8_t fixed[GEN_FIXED_PARAMS], uint8_t len,
                  uint8_t trig[PATTERN_TRACK_BYTES],
                  uint8_t spec[NUM_STEPS][GEN_SPECIAL_SLOTS]);
    void (*commitStep)(uint8_t step, uint8_t spec[GEN_SPECIAL_SLOTS]);
} gen_type_desc_t;

/*
 * TIM3-visible masks (bit t = track t). Written in the foreground with
 * single byte stores (or under PRIMASK in the switch paths); read by TIM3.
 *  gen_activeMask  the played Scene's type for t is not off;
 *  gen_readyMask   the store row of t is valid for its played Scene (G10);
 *  gen_passMask    the built lanes fall through to the Pattern (G22);
 *  gen_atoOffMask  active and `ato` off: none of t's automation is read (G3);
 *  gen_liveMask    a MIDI hold drives t's live arp (step 8).
 */
extern volatile uint8_t gen_activeMask;
extern volatile uint8_t gen_readyMask;
extern volatile uint8_t gen_passMask;
extern volatile uint8_t gen_atoOffMask;
extern volatile uint8_t gen_liveMask;

/* Lifecycle and service (foreground). */
void gen_init(void);
void gen_service(void);
void gen_buildNow(uint8_t trackMask);

/* Change notifications. */
void gen_tracksSwitched(uint8_t trackMask);          /* any context */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track);
void gen_patternChanged(uint8_t scene_index);        /* any context */

/* Step-automation lane overlays (foreground drain / restore / R12). */
void gen_setStepOverride(uint8_t track, uint8_t lane, uint8_t value);
void gen_clearStepOverride(uint8_t track, uint8_t lane);
void gen_clearAllStepOverrides(void);

/* Registry and fields (foreground). */
const gen_type_desc_t *gen_typeDesc(uint8_t type);
uint8_t gen_fieldGet(const gen_field_desc_t *f, const uint8_t lane[GEN_LANES]);
uint8_t gen_fieldSet(const gen_field_desc_t *f, uint8_t value,
                     uint8_t lane[GEN_LANES]);
void gen_typeDefaults(uint8_t type, uint8_t lane[GEN_LANES],
                      uint8_t fixed[GEN_FIXED_PARAMS]);
void gen_effectiveLanes(uint8_t track, uint8_t scene,
                        uint8_t out[GEN_LANES]);

/* Readers. gen_readStep(): TIM3 (and foreground); gen_outputBit(): LEDs. */
uint8_t gen_readStep(uint8_t track, uint8_t step, uint8_t advanceLive,
                     pat_step_specials_t *sp);
uint8_t gen_outputBit(uint8_t track, uint8_t step);
uint8_t gen_takeUiChanged(void);

/* The commit job (step 10): request (0 = refused) and running test. */
uint8_t gen_requestCommit(uint8_t track, uint8_t scene);
uint8_t gen_commitRunning(void);

#endif /* GENERATORENGINE_H_ */
