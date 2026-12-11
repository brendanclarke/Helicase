#include "InstrumentManager.h"
#include "DrumParameters.h"
#include "SnareParameters.h"
#include "CymbalParameters.h"
#include "HiHatParameters.h"
#include "AlkalineParameters.h"   /* S093 P4: registry row */
#include "ColloidParameters.h"    /* S095 P2: registry row, the inactive-cell test */
#include "TetraktParameters.h"    /* S096 P1: registry row, the velocity groups */
#include "KatranParameters.h"     /* S103 P1: registry row */
#include "SceneData.h"
#include "SceneModTargets.h"
#include "presetManager.h"
#include "presetMorphEngine.h"
#include "EffectsManager.h"
#include "DrumVoice.h"
#include "Snare.h"
#include "CymbalVoice.h"
#include "HiHat.h"
#include "AlkalineVoice.h"        /* S093 P4: the runtime member and its entry points */
#include "ColloidVoice.h"         /* S095 P2: the runtime member and its entry points */
#include "TetraktVoice.h"         /* S096 P1: the runtime member and its entry points */
#include "KatranVoice.h"          /* S103 P1: the runtime member and its entry points */
#include "BbdChorus.h"            /* S099 P1: the Advanced types' chorus (unit, control, render) */
#include "AdvFx.h"                /* S109 P2: the Advanced types' effect table (advFxTypes[]) */
#include "FxBuffer.h"             /* S096 P1: the voice unit (claim, release, borrow) */
#include "sequencer.h"            /* S093 P4: seq_trackStepSamples() (read-only) for the
                                   * Alkaline gate */
#include "voiceFold.h"   /* S089 P2: VOICE_CHAIN_* / VOICE_FOLD_* clamps */
#include "voiceSpace.h"  /* S101 P3: the Spc chain (bind, the row-byte stores) */
#include "mixer.h"
#include "modulationNode.h"
#include "MidiOut.h"             /* S096 P3: a wide track's layer note TX */
#include "menu.h"
#include "valueShaper.h"
#include "config.h"
#include "globals.h"
#include <string.h>

/*
 * Registry entries contain the instrument-owned meaning of generic slot
 * storage.
 *
 * ParameterArray/SceneData allocate the amount of per-slot storage. These
 * descriptors define what each storage cell means for each instrument type
 * and how the value reaches that instrument's runtime instance. The
 * extension and storage_directory fields are intentionally adjacent in every
 * row: filesystem.c can classify a filename and navigate to its `.hcindex`
 * folder through one registry record, with no parallel type-folder table.
 *
 * S093 P4 (F2: the type count is open-ended): rows are designated by their
 * type, so row index == type value. The .hcnames header writer/validator
 * walk the type values 0, 1, 2, ... through storage_instrumentTypeToText()
 * until NULL (filesystem.c l. 6614, 24616); a gap or a reordering would end
 * that walk early. The count assert below and check_special_tags.py
 * registry_check() (3-character tokens, enum order) hold the invariants. A
 * new type adds: an enum value before UNKNOWN, a row here, its
 * <Type>Parameters.h/.c, its runtime member and dispatch cases, a TABLES
 * entry, and its folder under SD_CARD/Instrument.
 */
static const instrument_registry_entry_t instrument_registry[] = {
    [INSTRUMENT_TYPE_DRM] =
    { INSTRUMENT_TYPE_DRM, "drm", drum_instrument_display_label, ".drm", "Drum",
      DRUM_INSTRUMENT_TYPE_FLAGS,
      drum_param_descriptors, DRUM_PARAM_DESCRIPTOR_COUNT,
      drum_menu_pages, DRUM_MENU_PAGE_COUNT },
    [INSTRUMENT_TYPE_SNR] =
    { INSTRUMENT_TYPE_SNR, "snr", snare_instrument_display_label, ".snr", "Snare",
      SNARE_INSTRUMENT_TYPE_FLAGS,
      snare_param_descriptors, SNARE_PARAM_DESCRIPTOR_COUNT,
      snare_menu_pages, SNARE_MENU_PAGE_COUNT },
    [INSTRUMENT_TYPE_CYM] =
    { INSTRUMENT_TYPE_CYM, "cym", cymbal_instrument_display_label, ".cym", "Cymbal",
      CYMBAL_INSTRUMENT_TYPE_FLAGS,
      cymbal_param_descriptors, CYMBAL_PARAM_DESCRIPTOR_COUNT,
      cymbal_menu_pages, CYMBAL_MENU_PAGE_COUNT },
    [INSTRUMENT_TYPE_HAT] =
    { INSTRUMENT_TYPE_HAT, "hat", hihat_instrument_display_label, ".hat", "HiHat",
      HIHAT_INSTRUMENT_TYPE_FLAGS,
      hihat_param_descriptors, HIHAT_PARAM_DESCRIPTOR_COUNT,
      hihat_menu_pages, HIHAT_MENU_PAGE_COUNT },
    /*
     * S093 P4: Alkaline. Token/extension "alk"/".alk"; directory
     * /Instrument/Alkaline (8 characters; SD_CARD/Instrument/Alkaline in the
     * card image with init.alk). Basic: may take any slot.
     */
    [INSTRUMENT_TYPE_ALK] =
    { INSTRUMENT_TYPE_ALK, "alk", alkaline_instrument_display_label, ".alk", "Alkaline",
      ALKALINE_INSTRUMENT_TYPE_FLAGS,
      alkaline_param_descriptors, ALKALINE_PARAM_DESCRIPTOR_COUNT,
      alkaline_menu_pages, ALKALINE_MENU_PAGE_COUNT },
    /*
     * S095 P2: Colloid. Token/extension "col"/".col"; directory
     * /Instrument/Colloid (7 characters; SD_CARD/Instrument/Colloid in the
     * card image with init.col). Basic (C-D1): may take any slot.
     */
    [INSTRUMENT_TYPE_COL] =
    { INSTRUMENT_TYPE_COL, "col", colloid_instrument_display_label, ".col", "Colloid",
      COLLOID_INSTRUMENT_TYPE_FLAGS,
      colloid_param_descriptors, COLLOID_PARAM_DESCRIPTOR_COUNT,
      colloid_menu_pages, COLLOID_MENU_PAGE_COUNT },
    /*
     * S096 P1: Tetrakt. Token/extension "tkt"/".tkt"; directory
     * /Instrument/Tetrakt (7 characters; SD_CARD/Instrument/Tetrakt in the
     * card image with init.tkt). Basic (plan Q2): may take any slot. The
     * switch row (lon) is named for the MOD page's bit cells (SD1).
     */
    [INSTRUMENT_TYPE_TKT] =
    { INSTRUMENT_TYPE_TKT, "tkt", tetrakt_instrument_display_label, ".tkt", "Tetrakt",
      TETRAKT_INSTRUMENT_TYPE_FLAGS,
      tetrakt_param_descriptors, TETRAKT_PARAM_DESCRIPTOR_COUNT,
      tetrakt_menu_pages, TETRAKT_MENU_PAGE_COUNT,
      (uint8_t)(TETRAKT_PARAM_LAYER_ON_INDEX + 1u) },
    /*
     * S099 P1: the Advanced Colloid. S107 P2: one file type with the Colloid.
     *
     * What:       token "clx" (the slot's type: kitset.kcg type=, HCNAMES,
     *             AutoSave, MIDI Learn), Load/Save label "ColAdv", Advanced
     *             (at most two Advanced types per Scene). Its rows are the
     *             Colloid's table up to COLLOID_ADV_PARAM_DESCRIPTOR_COUNT
     *             (63: the Colloid's 59, then fx_type fx_rate fx_depth
     *             fx_mix); its pages are colloid_adv_menu_pages.
     * Why:        S107 P2 (user, 2026-11-24): Basic and Advanced Colloid are
     *             one file family (instrument_file_family_of[], clx -> col),
     *             so this row names the Colloid's extension ".col" and folder
     *             "Colloid". A ColAdv save writes the same file a Colloid
     *             save does, and either class loads it. ".clx" files and
     *             /Instrument/ColAdv are no longer read or created (no
     *             backward compatibility).
     * Affiliates: instrumentManager_typeFileFamily(),
     *             storage_instrumentTypeExtension() (the family's token is
     *             the extension of every built filename),
     *             instrumentManager_filenameMatchesType() (reads ".col"
     *             here), filesystem.c's per-folder Instrument name cache.
     */
    [INSTRUMENT_TYPE_CLX] =
    { INSTRUMENT_TYPE_CLX, "clx", colloid_adv_instrument_display_label, ".col", "Colloid",
      COLLOID_ADV_INSTRUMENT_TYPE_FLAGS,
      colloid_param_descriptors, COLLOID_ADV_PARAM_DESCRIPTOR_COUNT,
      colloid_adv_menu_pages, COLLOID_MENU_PAGE_COUNT },
    /*
     * S099 P1 (P-E): the Advanced Alkaline. S107 P2: one file type with the
     * Alkaline.
     *
     * What:       token "alx", Load/Save label "AlkAdv", Advanced. Its rows
     *             are the Alkaline's table up to
     *             ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT (35: the Alkaline's 31,
     *             then fx_type fx_rate fx_depth fx_mix); its pages are
     *             alkaline_adv_menu_pages.
     * Why:        as the clx row above: one family (alx -> alk), so the
     *             Alkaline's extension ".alk" and folder "Alkaline". ".alx"
     *             files and /Instrument/AlkAdv are no longer read or created.
     * Affiliates: as the clx row.
     */
    [INSTRUMENT_TYPE_ALX] =
    { INSTRUMENT_TYPE_ALX, "alx", alkaline_adv_instrument_display_label, ".alk", "Alkaline",
      ALKALINE_ADV_INSTRUMENT_TYPE_FLAGS,
      alkaline_param_descriptors, ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT,
      alkaline_adv_menu_pages, ALKALINE_MENU_PAGE_COUNT },
    /*
     * S103 P1: Katran. Token/extension "kat"/".kat"; directory
     * /Instrument/Katran (6 characters; SD_CARD/Instrument/Katran in the card
     * image with init.kat; filesystem.c creates the folder on a first boot
     * that lacks it, from this row). Basic: may take any slot.
     */
    [INSTRUMENT_TYPE_KAT] =
    { INSTRUMENT_TYPE_KAT, "kat", katran_instrument_display_label, ".kat", "Katran",
      KATRAN_INSTRUMENT_TYPE_FLAGS,
      katran_param_descriptors, KATRAN_PARAM_DESCRIPTOR_COUNT,
      katran_menu_pages, KATRAN_MENU_PAGE_COUNT },
};

#define INSTRUMENT_REGISTRY_COUNT \
    ((uint8_t)(sizeof(instrument_registry) / sizeof(instrument_registry[0])))

/* S093 P4: one row per real type and no gap. A designated row past the last
 * type would grow the array (and fail here); a missing row would leave a
 * zeroed hole (and fail here, or registry_check() for the order). */
_Static_assert(INSTRUMENT_REGISTRY_COUNT == INSTRUMENT_TYPE_UNKNOWN,
               "instrument_registry needs exactly one row per instrument_type_t value");

/*
 * The engine behind each type (S099 P1). Contract: InstrumentManager.h.
 *
 * What:       instrument_engine_of[type] = the type whose union member, entry
 *             points and engine rules the type runs; every row is its own
 *             engine except the Advanced types (clx -> col; P-E: alx -> alk).
 *             UNKNOWN maps to UNKNOWN.
 * Why:        one table, so a later Advanced type is one row here and the
 *             engine tests stay one load and one compare.
 * Accessors:  instrumentManager_typeEngine(), instrumentManager_runtimeEngine()
 *             (and through them every engine test).
 */
static const uint8_t instrument_engine_of[INSTRUMENT_TYPE_UNKNOWN + 1u] = {
    [INSTRUMENT_TYPE_DRM] = INSTRUMENT_TYPE_DRM,
    [INSTRUMENT_TYPE_SNR] = INSTRUMENT_TYPE_SNR,
    [INSTRUMENT_TYPE_CYM] = INSTRUMENT_TYPE_CYM,
    [INSTRUMENT_TYPE_HAT] = INSTRUMENT_TYPE_HAT,
    [INSTRUMENT_TYPE_ALK] = INSTRUMENT_TYPE_ALK,
    [INSTRUMENT_TYPE_COL] = INSTRUMENT_TYPE_COL,
    [INSTRUMENT_TYPE_TKT] = INSTRUMENT_TYPE_TKT,
    [INSTRUMENT_TYPE_CLX] = INSTRUMENT_TYPE_COL,
    [INSTRUMENT_TYPE_ALX] = INSTRUMENT_TYPE_ALK,
    [INSTRUMENT_TYPE_KAT] = INSTRUMENT_TYPE_KAT,   /* S103 P1: its own engine */
    [INSTRUMENT_TYPE_UNKNOWN] = INSTRUMENT_TYPE_UNKNOWN,
};

instrument_type_t instrumentManager_typeEngine(const instrument_type_t type)
{
    return (type <= INSTRUMENT_TYPE_UNKNOWN)
        ? (instrument_type_t)instrument_engine_of[type] : INSTRUMENT_TYPE_UNKNOWN;
}

/*
 * The file family of each type (S107 P2). Contract: InstrumentManager.h.
 *
 * What:       instrument_file_family_of[type] = the type whose folder,
 *             extension and file-header token the type's Instrument files
 *             use: its family root. Every row is its own family except the
 *             Advanced types (clx -> col, alx -> alk). UNKNOWN maps to
 *             UNKNOWN.
 * Why:        Basic and Advanced Colloid (Alkaline) save and load one file
 *             type (S107 P2, user 2026-11-24). This is a separate table from
 *             instrument_engine_of[]: "runs the same engine" and "uses the
 *             same file" are different promises, and a later type may share
 *             one without the other.
 * Invariants: a root is its own family, and its registry row precedes its
 *             members' rows (asserted below), so a scan that meets a family
 *             folder first meets its root. Every member shares the root's
 *             descriptor array, the root's rows being a prefix of the
 *             member's (host law SF-FAM, storage_family.c).
 * Accessors:  instrumentManager_typeFileFamily(),
 *             instrumentManager_storageRowCount().
 * Affiliates: instrument_registry[] (a member's extension and folder are the
 *             root's), storageTypes.c (filename extension, file header),
 *             filesystem.c (per-folder name cache, registry-wide loops).
 */
static const uint8_t instrument_file_family_of[INSTRUMENT_TYPE_UNKNOWN + 1u] = {
    [INSTRUMENT_TYPE_DRM] = INSTRUMENT_TYPE_DRM,
    [INSTRUMENT_TYPE_SNR] = INSTRUMENT_TYPE_SNR,
    [INSTRUMENT_TYPE_CYM] = INSTRUMENT_TYPE_CYM,
    [INSTRUMENT_TYPE_HAT] = INSTRUMENT_TYPE_HAT,
    [INSTRUMENT_TYPE_ALK] = INSTRUMENT_TYPE_ALK,
    [INSTRUMENT_TYPE_COL] = INSTRUMENT_TYPE_COL,
    [INSTRUMENT_TYPE_TKT] = INSTRUMENT_TYPE_TKT,
    [INSTRUMENT_TYPE_CLX] = INSTRUMENT_TYPE_COL,
    [INSTRUMENT_TYPE_ALX] = INSTRUMENT_TYPE_ALK,
    [INSTRUMENT_TYPE_KAT] = INSTRUMENT_TYPE_KAT,
    [INSTRUMENT_TYPE_UNKNOWN] = INSTRUMENT_TYPE_UNKNOWN,
};

/* S107 P2: each family root's row precedes its members' (registry rows are
 * designated by type, so row order is enum order), and a member's table is
 * the root's with rows appended. */
_Static_assert(INSTRUMENT_TYPE_COL < INSTRUMENT_TYPE_CLX &&
               INSTRUMENT_TYPE_ALK < INSTRUMENT_TYPE_ALX,
               "a file family root must precede its members in the registry");
_Static_assert(COLLOID_PARAM_DESCRIPTOR_COUNT <= COLLOID_ADV_PARAM_DESCRIPTOR_COUNT &&
               ALKALINE_PARAM_DESCRIPTOR_COUNT <= ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT,
               "a file family member's rows must extend the root's");

instrument_type_t instrumentManager_typeFileFamily(const instrument_type_t type)
{
    return (type <= INSTRUMENT_TYPE_UNKNOWN)
        ? (instrument_type_t)instrument_file_family_of[type]
        : INSTRUMENT_TYPE_UNKNOWN;
}

uint8_t instrumentManager_storageRowCount(const instrument_type_t type)
{
    /*
     * The rows a type's storage carries (S107 P2). Contract:
     * InstrumentManager.h.
     *
     * What: the largest descriptor_count among the registry rows of the
     * type's file family: 63 for col and clx, 35 for alk and alx, and every
     * other type's own count. The rows from descriptor_count up to this
     * value are a Basic member's held rows.
     * Why: a Basic slot loads, keeps and writes back the effect rows of an
     * Advanced file without using them (R-HOLD). Members share one
     * descriptor array, so those rows have descriptors on the Basic type
     * too. Computed from the registry, so a later member needs no edit here.
     * Inputs: any type value. Output: the row count, 0 for UNKNOWN.
     * Cost: one pass over the registry (ten rows); called per AutoSave byte
     * and per Instrument file line, never on the audio path.
     */
    const instrument_type_t family = instrumentManager_typeFileFamily(type);
    uint8_t rows = 0u;
    uint8_t i;

    if (family >= INSTRUMENT_TYPE_UNKNOWN)
        return 0u;
    for (i = 0u; i < INSTRUMENT_REGISTRY_COUNT; i++) {
        if (instrument_file_family_of[instrument_registry[i].type] == family &&
            instrument_registry[i].descriptor_count > rows)
            rows = instrument_registry[i].descriptor_count;
    }
    return rows;
}

/*
 * Resolved descriptor modulation target.
 *
 * Inputs are a canonical instrument_param_id_t plus the active Scene's current
 * slot type. Outputs are the target slot/local descriptor identity, immutable
 * descriptor metadata, direct runtime Parameter pointer/type, and optional
 * oscillator waveform interpolation affiliate plus a cached min/max range.
 * This private record exists so LFO and velocity installers share one
 * descriptor-to-DSP resolution path without Menu, Preset, or ModulationNode
 * learning instrument registry layout.
 */
typedef struct {
    instrument_param_id_t id;
    uint8_t slot;
    uint8_t descriptor_index;
    const ParamDescriptor *descriptor;
    Parameter parameter;
    void *waveInterpTarget;
    instrument_mod_domain_t domain;
    mod_node_range_t range;
} instrument_runtime_target_t;

typedef enum {
    INSTALLED_MOD_TARGET_NONE = 0,
    INSTALLED_MOD_TARGET_SLOT_DECIMATION,
    INSTALLED_MOD_TARGET_SCENE_TARGET,
    /* Effect parameter LFO destinations use EffectsManager's held-value path. */
    INSTALLED_MOD_TARGET_EFFECT
} installed_mod_target_kind_t;

typedef struct {
    installed_mod_target_kind_t kind;
    uint16_t target_id;
} installed_mod_target_t;

typedef struct {
    uint8_t active;
    uint8_t slot;
    uint8_t descriptor_index;
    instrument_param_id_t id;
    const ParamDescriptor *descriptor;
    instrument_mod_domain_t domain;
    instrument_param_value_t base_value;
} instrument_lfo_target_adapter_t;

/*
 * Supplemental modulation targets are installed beside, not inside,
 * ModulationNode.
 *
 * Direct descriptor targets resolve to a live Parameter pointer and can be
 * restored every audio block by ModulationNode. Slot decimation and Scene
 * targets are sound targets with supplemental owners, so they need
 * owner-specific setters instead of fake pointers. InstrumentManager owns this
 * routing table because it already translates menu/Scene target IDs into
 * runtime modulation backends.
 */
static installed_mod_target_t velocity_installed_targets[INSTRUMENT_SLOT_COUNT];
static installed_mod_target_t lfo_installed_targets[INSTRUMENT_SLOT_COUNT][2u];
/*
 * Descriptor LFO adapters.
 *
 * Inputs: one source slot/pair selected by lfo_target_voice/_param. Output:
 * every LFO block applies a temporary descriptor-domain value through
 * instrumentManager_writeRuntime() rather than writing the resolved runtime
 * pointer directly. The adapter keeps the target id, descriptor, legal
 * parameter-domain range, and current Scene/Morph base so amount zero and
 * target clear restore exactly match ordinary descriptor writes.
 */
static instrument_lfo_target_adapter_t
    lfo_descriptor_targets[INSTRUMENT_SLOT_COUNT][2u];
static uint8_t slot6_track7_decay_lfo_active;
static uint8_t slot6_track7_decay_lfo_value;

/*
 * Step-automation runtime overrides of the generated track-7 decays
 * (S104 P1: one per layer).
 *
 * What: bit L of slot6_track7_decay_step_active set = layer L's track-7
 * decay is slot6_track7_decay_step_value[L] at the next track-7 trigger,
 * ahead of the LFO override (layer 0 only) and the retained Kit value.
 * Writers: the Scene target `7dc` (layer 0; seq_applySceneAutomation(),
 * cleared at the Scene-automation restore), and, for a Tetrakt on slot 6,
 * a track-7 step lock of tkt_decay_a..d routed by its track
 * (seq_drainPendingAutomationTo(); cleared at track 7's next trigger
 * restore, seq_restoreAutomatedParameters()). Rule A: a menu edit of one
 * layer clears that layer (instrumentManager_clearSlot6Track7StepDecayLayer()).
 * Lifetime: runtime only; no Kit/Scene storage or AutoSave marker is
 * touched. RAM: 1 + 4 B (S104 P1: was 1 + 1; +3 B, approved).
 * Affiliates: instrumentManager_track7LayerDecays(),
 * instrumentManager_applySlot6AlternateDecay().
 */
static uint8_t slot6_track7_decay_step_active;
static uint8_t slot6_track7_decay_step_value[SCENE_TRACK7_DECAY_LAYERS];
/*
 * Runtime type shadow for deferred Scene switching.
 *
 * Inputs: active Scene changes immediately, while Preset may wait to commit
 * each instrument slot until the old amp envelope is quiet or until the new
 * Scene's pattern triggers that slot. Output: InstrumentManager runtime
 * dispatch follows this shadow instead of SceneData directly, so a ringing slot
 * keeps rendering with the instrument type whose parameters are actually loaded.
 *
 * Access: instrumentManager_resetRuntimeSlot() is the only writer; it copies
 * the currently active Scene's type into the shadow at the same moment the DSP
 * runtime is reinitialized and about to receive descriptor values.
 */
static instrument_type_t runtime_slot_type[INSTRUMENT_SLOT_COUNT];
#define INSTRUMENT_AMP_EG_QUIET_THRESHOLD 0.0001f

/*
 * Sole tagged runtime owner for loadable instrument types.
 *
 * Inputs: SceneData selects one engine type for each visible slot. Output: one
 * union member per slot supplies that engine's complete DSP state. The
 * reserve is future-engine capacity, not a second active engine.
 * runtime_slot_type selects the only member that may be read or rendered;
 * fixed globals and per-engine slot pools are deliberately absent so adding an
 * engine cannot multiply SRAM by type.
 *
 * S101 P3 (§6.8, RAM sign-off with the build instruction of 2026-11-22): the
 * reserve is pinned at 1,264 B, its size until now (2 x the 632 B DrumVoice).
 * It was 2 x sizeof(DrumVoice), so the drum-family VoiceSpace (80 B) would
 * have grown every slot by 160 B (+960 B SRAM1). Pinned, runtime_slots stays
 * 7,584 B and each engine's _Static_assert below holds it to the reserve
 * (Drum 712 B, Tetrakt 1,080 B, Colloid 1,224 B; S103 P1: Katran <= 1,200 B).
 */
#define INSTRUMENT_RUNTIME_SLOT_BYTES 1264u
typedef union {
    DrumVoice drum;
    SnareVoice snare;
    CymbalVoice cymbal;
    HiHatVoice hihat;
    AlkalineVoice alkaline;   /* S093 P4: 540 B at r6 (measured); slot reserve 1,264 B */
    ColloidVoice colloid;     /* S095 P3: 1,112 B; S099 P1: 1,224 B (measured); slot reserve 1,264 B */
    TetraktVoice tetrakt;     /* S096 P1: ≈ 1,090 B (est.; asserted below); slot reserve 1,264 B */
    KatranVoice katran;       /* S103 P1; S105 P1: 1,116 B (measured; asserted <= 1,200 below); slot reserve 1,264 B */
    uint8_t reserved[INSTRUMENT_RUNTIME_SLOT_BYTES];
} InstrumentRuntimeSlot;
static InstrumentRuntimeSlot runtime_slots[INSTRUMENT_SLOT_COUNT];

/*
 * The slot's right block, for the mixer (S099 P1).
 *
 * What:       instrumentManager_rightBlock[slot] = the stereo voice's
 *             right[] (Colloid, Advanced Colloid, Tetrakt; P-E: the Advanced
 *             Alkaline while its chorus runs) or NULL. Set by
 *             instrumentManager_slotRightUpdate() wherever the runtime type or
 *             a chorus unit changes (runtimeInit, resetRuntimeSlotFromScene,
 *             the fx writer); instrumentManager_slotRight() reads it.
 * Why:        the Advanced Alkaline is stereo only while its chorus runs, so
 *             "stereo" is no longer a property of the type alone; one table
 *             read is also shorter than the type tests it replaces (a gain on
 *             every slot's block, measured by elf_s099_check's mixer record).
 * RAM:        24 B SRAM1 .bss (S099 P1 §10, sign-off).
 */
static const int16_t *instrumentManager_rightBlock[INSTRUMENT_SLOT_COUNT];

_Static_assert(sizeof(DrumVoice) <= INSTRUMENT_RUNTIME_SLOT_BYTES,
               "DrumVoice exceeds tagged slot reserve");
_Static_assert(sizeof(SnareVoice) <= INSTRUMENT_RUNTIME_SLOT_BYTES,
               "SnareVoice exceeds tagged slot reserve");
_Static_assert(sizeof(CymbalVoice) <= INSTRUMENT_RUNTIME_SLOT_BYTES,
               "CymbalVoice exceeds tagged slot reserve");
_Static_assert(sizeof(HiHatVoice) <= INSTRUMENT_RUNTIME_SLOT_BYTES,
               "HiHatVoice exceeds tagged slot reserve");
/* S093 P4: the Alkaline voice fits the tagged slot (no RAM growth: the union
 * is sized by INSTRUMENT_RUNTIME_SLOT_BYTES = 2 x sizeof(DrumVoice) =
 * 2 x 632 B). */
_Static_assert(sizeof(AlkalineVoice) <= INSTRUMENT_RUNTIME_SLOT_BYTES,
               "AlkalineVoice exceeds tagged slot reserve");
/* S095 P2: the Colloid voice fits the tagged slot (no RAM growth: 1,032 B;
 * S095 P3: 1,112 B with the per-oscillator slewed pitch and the post stage,
 * its right output block and both buses included, against 2 x 632 B). */
_Static_assert(sizeof(ColloidVoice) <= INSTRUMENT_RUNTIME_SLOT_BYTES,
               "ColloidVoice exceeds tagged slot reserve");
/* S096 P1: the Tetrakt voice fits the tagged slot (no RAM growth; the
 * mix buses are the shared 448 B work area in TetraktVoice.c, approved),
 * and its line is exactly one FxBuffer voice unit. */
_Static_assert(sizeof(TetraktVoice) <= INSTRUMENT_RUNTIME_SLOT_BYTES,
               "TetraktVoice exceeds tagged slot reserve");
_Static_assert(TKT_LINE_SAMPLES == FXBUF_VOICE_UNIT_SAMPLES,
               "the Tetrakt line is one voice unit");
/* S103 P1: the Katran voice fits the tagged slot with the plan's margin
 * (S103 P1 §2.1: <= 1,200 B of the 1,264 B reserve, K-D8), and each core's
 * ring fits one voice unit. */
_Static_assert(sizeof(KatranVoice) <= 1200u,
               "KatranVoice exceeds its 1,200 B target (S103 P1 §2.1)");
_Static_assert(KAT_RING <= FXBUF_VOICE_UNIT_SAMPLES,
               "a Katran ring is one voice unit");
_Static_assert(sizeof(InstrumentRuntimeSlot) == INSTRUMENT_RUNTIME_SLOT_BYTES,
               "Tagged slot reserve changed through alignment or member size");

/*
 * Per-slot roll fill gate fade (S079 P2 fix 4).
 *
 * What: gateFade is the live multiplier (1.0 open, 0.0 ducked); gateFadeStep
 * is the per-block decrement while a fade runs (0 when idle); gateDuck is the
 * request set by the sequencer and consumed once per block. Why: the roll fill
 * boundary ducks the voice with a ~ROLL_FILL_FADE_MS fade applied by the mixer
 * to the dry and send gains. The mixer's existing per-block gain interpolation
 * smooths each step, so no per-sample loop is added. Inputs:
 * instrumentManager_requestGateDuck(), instrumentManager_triggerTrack() (resets
 * to open). Outputs: instrumentManager_gateGain(). RAM: 6 x (4 + 4 + 1) B.
 * Affiliates: mixer_faderGains(), instrumentManager_calcSlotAsync().
 */
static float instrumentManager_gateFade[INSTRUMENT_SLOT_COUNT];
static float instrumentManager_gateFadeStep[INSTRUMENT_SLOT_COUNT];
static volatile uint8_t instrumentManager_gateDuck[INSTRUMENT_SLOT_COUNT];

/*
 * Per-slot gate release request (S096 P3 C1).
 *
 * What:       1 = close the slot's note gate at the next slot async
 *             (instrumentManager_calcSlotAsync()); 2 = the same with
 *             susBreak (a forced release). Written by TIM3 (the plain-step
 *             length window, the roll window end through
 *             instrumentManager_requestGateDuck()) and the foreground (mute);
 *             a byte store is atomic on the M7. Only a Colloid slot acts on
 *             it; any other type clears it unread, so drums and the Alkaline
 *             are unchanged (decided Q2).
 * Why:        the length special and a roll's window end are TIM3 events;
 *             the engine's state belongs to the render context.
 * RAM:        6 B SRAM1 (plan §8, "release requests").
 * Affiliates: instrumentManager_requestGateRelease(), Colloid_gateRelease().
 */
static volatile uint8_t instrumentManager_gateRelease[INSTRUMENT_SLOT_COUNT];

/*
 * MIDI Learn delta overlays (S096 P3 C4, plan §5.2; 72 B SRAM1 signed off).
 *
 * What: up to four active deltas per slot, each {local, delta, base}. Every
 * retained write of the slot's parameter `local` (menu edit, Morph sweep,
 * automation drain, restore; notify_base_change 1) stores its value as the
 * base and writes clamp(base + delta); a temporary LFO write (notify 0)
 * writes clamp(value + delta) and leaves the base. So the delta rides on top
 * of whatever owns the base, and the base keeps its priority rule (automation
 * wins, R12). A delta change rewrites clamp(base + delta) at once; delta 0
 * frees the entry and writes the base back (exactly).
 * Why: the brief: channel pressure adds to the current setting up to the
 * maximum (or subtracts, or is absolute, from the file), and must not move
 * the setting itself.
 * Range: 0..127 (MOD_0_127 / MOD_PM63 rows; selectors refused at Learn and
 * at parse).
 * Results: knob 100, pressure + 40 -> 127 (clamped); pressure 0 -> 100.
 * Context: foreground (MIDI receive, menu, drain, Morph worker).
 * Accessors: midiLearn_applySource() (set); every writer (apply).
 * Affiliates: seq_automationHoldsParameter(), morph_interpolation[].
 */
typedef struct {
    uint8_t local;      /* 0xFF free */
    int8_t delta;
    uint8_t base;
} instrumentManager_overlay_t;

static instrumentManager_overlay_t
    instrumentManager_overlay[INSTRUMENT_SLOT_COUNT][4];

/* writeRuntimeInternal()'s notify argument 2 (S096 P3 assessment F3): the
 * value already carries the delta (instrumentManager_deltaOverlaySet()); write
 * it as given and notify nothing. 0 and 1 keep their meaning. */
#define IM_WRITE_OVERLAY_APPLIED 2u

static void instrumentManager_overlayClearSlot(uint8_t slot);

static void instrumentManager_overlayClearSlot(uint8_t slot)
{
    uint8_t i;

    if (slot >= INSTRUMENT_SLOT_COUNT)
        return;
    for (i = 0u; i < 4u; i++) {
        instrumentManager_overlay[slot][i].local = 0xFFu;
        instrumentManager_overlay[slot][i].delta = 0;
        instrumentManager_overlay[slot][i].base = 0u;
    }
}

static instrumentManager_overlay_t *instrumentManager_overlayFind(uint8_t slot,
                                                                  uint8_t local)
{
    uint8_t i;

    for (i = 0u; i < 4u; i++)
        if (instrumentManager_overlay[slot][i].local == local)
            return &instrumentManager_overlay[slot][i];
    return 0;
}

static instrumentManager_overlay_t *instrumentManager_overlayAlloc(uint8_t slot)
{
    uint8_t i;

    for (i = 0u; i < 4u; i++)
        if (instrumentManager_overlay[slot][i].local == 0xFFu)
            return &instrumentManager_overlay[slot][i];
    return 0;
}

/* Per-block fade decrement for ROLL_FILL_FADE_MS at the real sample rate. */
static const float instrumentManager_gateFadeStepRate =
    (float)OUTPUT_DMA_SIZE / ((float)ROLL_FILL_FADE_MS * 0.001f * REAL_FS);

static uint8_t instrumentManager_resolveModulationTarget(
    uint8_t scene_index,
    instrument_param_id_t id,
    instrument_runtime_target_t *target_out);
/* S104 P1: the four track-7 decays of a Tetrakt slot-6 trigger. */
static void instrumentManager_track7LayerDecays(uint8_t out[SCENE_TRACK7_DECAY_LAYERS]);
static instrument_type_t instrumentManager_slotType(uint8_t slot);
static SlopeEg2 *instrumentManager_ampEg(uint8_t slot);
static void instrumentManager_restoreLfoSupplementalTarget(uint8_t source_slot,
                                                           uint8_t target_pair);
static void instrumentManager_restoreVelocitySupplementalTarget(
    uint8_t source_slot);
static uint8_t instrumentManager_writeRuntimeInternal(
    uint8_t slot, const ParamDescriptor *descriptor,
    instrument_param_value_t value,
    uint8_t notify_base_change);

static DrumVoice *instrumentManager_drumRuntime(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? &runtime_slots[slot].drum : 0;
}

static SnareVoice *instrumentManager_snareRuntime(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? &runtime_slots[slot].snare : 0;
}

static CymbalVoice *instrumentManager_cymbalRuntime(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? &runtime_slots[slot].cymbal : 0;
}

static HiHatVoice *instrumentManager_hihatRuntime(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? &runtime_slots[slot].hihat : 0;
}

/*
 * The slot's Alkaline runtime (S093 P4).
 *
 * What:       the tagged union member for slot, or NULL out of range. Like
 *             the four other accessors it does not check the slot's type:
 *             every caller switches on instrumentManager_slotType() first.
 * Accessors:  the dispatch sites of §5.6 (S093_P4).
 */
static AlkalineVoice *instrumentManager_alkalineRuntime(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? &runtime_slots[slot].alkaline : 0;
}

/*
 * The slot's Colloid runtime (S095 P2).
 *
 * What:       the tagged union member for slot, or NULL out of range. Like
 *             the other accessors it does not check the slot's type: every
 *             caller switches on instrumentManager_slotType() first.
 */
static ColloidVoice *instrumentManager_colloidRuntime(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? &runtime_slots[slot].colloid : 0;
}

/*
 * The slot's Tetrakt runtime (S096 P1).
 *
 * What:       the tagged union member for slot, or NULL out of range. Like
 *             the other accessors it does not check the slot's type: every
 *             caller switches on instrumentManager_slotType() first.
 */
static TetraktVoice *instrumentManager_tetraktRuntime(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? &runtime_slots[slot].tetrakt : 0;
}

/*
 * The slot's Katran runtime (S103 P1).
 *
 * What:       the tagged union member for slot, or NULL out of range. Like
 *             the other accessors it does not check the slot's type: every
 *             caller switches on instrumentManager_slotType() first.
 */
static KatranVoice *instrumentManager_katranRuntime(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? &runtime_slots[slot].katran : 0;
}

/*
 * The voice units a slot's incoming image needs (S096 P1 SD11; S099 P1).
 *
 * What:       1 for a Tetrakt (its line); S103 P1: 2 for a Katran (one ring
 *             per core); S099 P1: 1 for an Advanced type
 *             whose stored chorus_type (the Normal image, where selectors live)
 *             is not off (its chorus); 0 for every other type and an empty
 *             slot.
 * Why:        the reset claims what the incoming sound will use, so a Scene
 *             change into an Advanced slot with its chorus on reseats the
 *             Effect once (here), not twice (a release at the reset and a
 *             claim at the fx apply).
 * Inputs:     incoming (the Scene's slot, or NULL).
 * Accessors:  instrumentManager_runtimeInit(),
 *             instrumentManager_resetRuntimeSlotFromScene().
 */
static uint8_t instrumentManager_unitsWanted(const kit_instrument_slot_t *incoming)
{
    if (!incoming)
        return 0u;
    switch (incoming->type) {
    case INSTRUMENT_TYPE_TKT:
        return 1u;
    /*
     * S101 P3: a drum-family slot whose stored chain (the Normal image, where
     * selectors live) is Spc holds the spatializer's unit; the voice_chain
     * writer binds it at the selector apply that follows the reset.
     */
    case INSTRUMENT_TYPE_DRM:
        return (uint8_t)(incoming->parameter_images.instrument_parameters[DRUM_IDX_VOICE_CHAIN]
                         == VOICE_CHAIN_SPACE);
    case INSTRUMENT_TYPE_SNR:
        return (uint8_t)(incoming->parameter_images.instrument_parameters[SNARE_IDX_VOICE_CHAIN]
                         == VOICE_CHAIN_SPACE);
    case INSTRUMENT_TYPE_CYM:
        return (uint8_t)(incoming->parameter_images.instrument_parameters[CYMBAL_IDX_VOICE_CHAIN]
                         == VOICE_CHAIN_SPACE);
    case INSTRUMENT_TYPE_HAT:
        return (uint8_t)(incoming->parameter_images.instrument_parameters[HIHAT_IDX_VOICE_CHAIN]
                         == VOICE_CHAIN_SPACE);
    case INSTRUMENT_TYPE_CLX:
        return (uint8_t)(incoming->parameter_images.instrument_parameters[COL_IDX_FX_TYPE]
                         != ADV_FX_OFF);
    case INSTRUMENT_TYPE_ALX:
        return (uint8_t)(incoming->parameter_images.instrument_parameters[ALK_IDX_FX_TYPE]
                         != ADV_FX_OFF);
    /*
     * S103 P1: a Katran owns two units, one 2,048-sample ring per core
     * (P§7.2); the per-slot cap is 2 (FXBUF_VOICE_UNITS_PER_SLOT), so six
     * Katrans use the whole pool of 12.
     */
    case INSTRUMENT_TYPE_KAT:
        return 2u;
    default:
        return 0u;
    }
}

/*
 * Make the slot own exactly `wanted` voice units (S096 P1 SD11; S099 P1).
 *
 * What:       a slot that already owns the right count keeps its unit, so a
 *             Tetrakt -> Tetrakt reset (or clx -> clx with the chorus on in
 *             both) does not release and reclaim (no Effect reseat). Any other
 *             change releases first, then claims (fxbuf_voiceAcquire()
 *             notifies the Effect through the share callback, foreground
 *             only). Returns the first unit or NULL.
 * Why:        the FxBuffer contract: units belong to the slot's runtime. A
 *             Tetrakt's unit is claimed at type assignment; an Advanced type's
 *             follows its chorus_type row (Q-8), also at type assignment here
 *             and then at every fx write (instrumentManager_advFxBind()).
 *             With six Tetrakts, or four plus two Advanced choruses, six of
 *             the twelve units are owned. Six Katrans own all twelve.
 * Inputs:     slot, wanted (0..2; S103 P1: 2 for a Katran).
 * Outputs:    the first unit's samples or NULL; a second unit is
 *             fxbuf_voiceUnit(slot, 1).
 * Accessors:  instrumentManager_runtimeInit(),
 *             instrumentManager_resetRuntimeSlotFromScene().
 */
static int16_t *instrumentManager_slotVoiceUnits(uint8_t slot, uint8_t wanted)
{
    if (fxbuf_voiceUnitCount(slot) != wanted) {
        fxbuf_voiceRelease(slot);
        if (wanted)
            (void)fxbuf_voiceAcquire(slot, wanted);
    }
    return wanted ? fxbuf_voiceUnit(slot, 0u) : 0;
}

/*
 * Refresh the slot's right-block pointer (S099 P1). Contract: the table
 * above (instrumentManager_rightBlock[]).
 */
static void instrumentManager_slotRightUpdate(uint8_t slot)
{
    const int16_t *right = 0;

    if (slot >= INSTRUMENT_SLOT_COUNT)
        return;
    switch (runtime_slot_type[slot]) {
    case INSTRUMENT_TYPE_COL:
    case INSTRUMENT_TYPE_CLX:
        right = runtime_slots[slot].colloid.right;
        break;
    case INSTRUMENT_TYPE_TKT:
        right = runtime_slots[slot].tetrakt.right;
        break;
    case INSTRUMENT_TYPE_KAT:   /* S103 P1: always stereo (L buf, R right[]) */
        right = runtime_slots[slot].katran.right;
        break;
    case INSTRUMENT_TYPE_ALX:
        right = runtime_slots[slot].alkaline.choUnit ? runtime_slots[slot].alkaline.right : 0;
        break;
    /*
     * S101 P3: a drum-family voice is stereo while its Spc chain holds its
     * unit (the Alkaline's rule: stereo only while the stage runs); without
     * the unit the render is the mono dry ramp.
     */
    case INSTRUMENT_TYPE_DRM:
        right = (runtime_slots[slot].drum.chainType == VOICE_CHAIN_SPACE &&
                 runtime_slots[slot].drum.space.line)
            ? runtime_slots[slot].drum.space.right : 0;
        break;
    case INSTRUMENT_TYPE_SNR:
        right = (runtime_slots[slot].snare.chainType == VOICE_CHAIN_SPACE &&
                 runtime_slots[slot].snare.space.line)
            ? runtime_slots[slot].snare.space.right : 0;
        break;
    case INSTRUMENT_TYPE_CYM:
        right = (runtime_slots[slot].cymbal.chainType == VOICE_CHAIN_SPACE &&
                 runtime_slots[slot].cymbal.space.line)
            ? runtime_slots[slot].cymbal.space.right : 0;
        break;
    case INSTRUMENT_TYPE_HAT:
        right = (runtime_slots[slot].hihat.chainType == VOICE_CHAIN_SPACE &&
                 runtime_slots[slot].hihat.space.line)
            ? runtime_slots[slot].hihat.space.right : 0;
        break;
    default:
        break;
    }
    instrumentManager_rightBlock[slot] = right;
}

static char instrumentManager_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

instrument_param_id_t instrumentParam_make(uint8_t slot, uint8_t descriptor_index)
{
    if (slot >= INSTRUMENT_SLOT_COUNT ||
        descriptor_index >= INSTRUMENT_PARAM_COUNT)
        return INSTRUMENT_PARAM_INVALID;
    return (instrument_param_id_t)((uint16_t)slot * INSTRUMENT_PARAM_COUNT +
                                   descriptor_index);
}

uint8_t instrumentParam_isVoiceParameter(instrument_param_id_t id)
{
    return (uint8_t)(id < INSTRUMENT_VOICE_ID_COUNT);
}

uint8_t instrumentParam_slot(instrument_param_id_t id)
{
    return instrumentParam_isVoiceParameter(id)
        ? (uint8_t)(id / INSTRUMENT_PARAM_COUNT)
        : 0xffu;
}

uint8_t instrumentParam_local(instrument_param_id_t id)
{
    return instrumentParam_isVoiceParameter(id)
        ? (uint8_t)(id % INSTRUMENT_PARAM_COUNT)
        : 0xffu;
}

const instrument_registry_entry_t *instrumentManager_registryEntry(
    instrument_type_t type)
{
    uint8_t i;
    for (i = 0u; i < INSTRUMENT_REGISTRY_COUNT; i++) {
        if (instrument_registry[i].type == type)
            return &instrument_registry[i];
    }
    return 0;
}

uint8_t instrumentManager_registryCount(void)
{
    /*
     * Public count for the private instrument registry.
     *
     * Inputs: none. Output: number of immutable registry rows. This is a thin
     * accessor, but it is the narrow boundary that lets Menu/filesystem
     * enumerate supported types without duplicating the static registry array;
     * rows are indexed by type (S093 P4); clients still enumerate through
     * this accessor.
     */
    return INSTRUMENT_REGISTRY_COUNT;
}

const instrument_registry_entry_t *instrumentManager_registryEntryAt(
    uint8_t index)
{
    /*
     * Indexed registry borrow.
     *
     * Input: zero-based registry row index. Output: const row pointer or NULL
     * for out of range. Clients are Instrument Load type browsing and root
     * Instrument scanning; affiliates are the static registry and the
     * instrument-definition files that provide labels/flags.
     */
    if (index >= INSTRUMENT_REGISTRY_COUNT)
        return 0;
    return &instrument_registry[index];
}

instrument_type_t instrumentManager_typeFromText(const char *text)
{
    uint8_t i;
    if (!text)
        return INSTRUMENT_TYPE_UNKNOWN;
    for (i = 0u; i < INSTRUMENT_REGISTRY_COUNT; i++) {
        if (strcmp(text, instrument_registry[i].type_text) == 0)
            return instrument_registry[i].type;
    }
    return INSTRUMENT_TYPE_UNKNOWN;
}

const char *instrumentManager_typeDisplayLabel(instrument_type_t type)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    /*
     * Human-facing type label.
     *
     * Input: instrument type. Output: the short Load-menu label supplied by
     * that instrument's parameter file, or blank padding for unknown types.
     * This keeps display text out of Menu and separate from file tokens such
     * as "drm" and "hat".
     */
    return entry && entry->display_label ? entry->display_label : "        ";
}

uint8_t instrumentManager_typeFlags(instrument_type_t type)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    /*
     * Type-level assignment flags.
     *
     * Input: instrument type. Output: Basic/Advanced/Choke bitmask, or zero
     * for unknown. Callers should use this single bitmask instead of adding
     * thin isBasic/isAdvanced wrappers that would duplicate policy checks.
     */
    return entry ? entry->type_flags : 0u;
}

uint8_t instrumentManager_advancedCountForScene(uint8_t scene_index,
                                                uint8_t ignore_slot)
{
    const scene_t *scene = scene_getConst(scene_index);
    uint8_t slot;
    uint8_t count = 0u;

    /*
     * Count assigned Advanced instruments in one Scene kit.
     *
     * Inputs: Scene index and an optional slot to ignore while testing a
     * replacement. Output: number of current slots whose type carries
     * INSTRUMENT_FLAG_ADVANCED. The ignore slot lets Instrument Load ask "what
     * if this destination changes?" without mutating SceneData first.
     */
    if (!scene)
        return 0u;
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        if (slot == ignore_slot)
            continue;
        if (instrumentManager_typeFlags(scene->kit.instruments[slot].type) &
            INSTRUMENT_FLAG_ADVANCED) {
            count++;
        }
    }
    return count;
}

uint8_t instrumentManager_typeSelectableForSceneSlot(
    uint8_t scene_index, uint8_t destination_slot, instrument_type_t candidate)
{
    uint8_t flags = instrumentManager_typeFlags(candidate);
    uint8_t advanced_count;

    /*
     * Apply Instrument Load assignment policy for one candidate type.
     *
     * Inputs: Scene index, destination slot, candidate type. Output: nonzero
     * when the type is known and can be selected under the Basic/Advanced
     * policy. Basic and Advanced are mutually exclusive by registry contract;
     * an Advanced candidate is allowed only when the other kit slots contain
     * fewer than two Advanced instruments.
     */
    if (destination_slot >= INSTRUMENT_SLOT_COUNT || flags == 0u)
        return 0u;
    if ((flags & INSTRUMENT_FLAG_BASIC) &&
        (flags & INSTRUMENT_FLAG_ADVANCED))
        return 0u;
    if (!(flags & INSTRUMENT_FLAG_ADVANCED))
        return 1u;
    advanced_count =
        instrumentManager_advancedCountForScene(scene_index, destination_slot);
    return (uint8_t)(advanced_count < 2u);
}

uint8_t instrumentManager_filenameMatchesType(const char *filename,
                                               instrument_type_t type)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    uint8_t name_len = 0u;
    uint8_t ext_len = 0u;
    uint8_t i;
    if (!filename || !entry)
        return 0u;
    while (filename[name_len] != '\0')
        name_len++;
    while (entry->extension[ext_len] != '\0')
        ext_len++;
    if (name_len < ext_len)
        return 0u;
    for (i = 0u; i < ext_len; i++) {
        if (instrumentManager_lower(filename[name_len - ext_len + i]) !=
            instrumentManager_lower(entry->extension[i])) {
            return 0u;
        }
    }
    return 1u;
}

const char *instrumentManager_storageDirectory(instrument_type_t type)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);

    /*
     * Borrow the immutable folder component from the same registry row that
     * owns the type extension. Returning NULL for an unknown type lets every
     * asynchronous filesystem caller fail before attempting to open a malformed
     * path, while valid rows share one source of truth for storage navigation.
     */
    return entry ? entry->storage_directory : NULL;
}

const ParamDescriptor *instrumentManager_descriptor(instrument_type_t type,
                                                     uint8_t descriptor_index)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    if (!entry)
        return 0;
    if (descriptor_index >= entry->descriptor_count)
        return 0;
    return &entry->descriptors[descriptor_index];
}

const ParamDescriptor *instrumentManager_descriptorByKey(instrument_type_t type,
                                                          const char *file_key)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    uint8_t i;
    if (!entry || !file_key)
        return 0;
    for (i = 0u; i < entry->descriptor_count; i++) {
        if (strcmp(entry->descriptors[i].file_key, file_key) == 0)
            return &entry->descriptors[i];
    }
    return 0;
}

const ParamDescriptor *instrumentManager_descriptorIndexByKey(
    instrument_type_t type, const char *file_key, uint8_t *index_out)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    uint8_t i;
    if (index_out)
        *index_out = 0xffu;
    if (!entry || !file_key)
        return 0;
    for (i = 0u; i < entry->descriptor_count; i++) {
        if (strcmp(entry->descriptors[i].file_key, file_key) == 0) {
            if (index_out)
                *index_out = i;
            return &entry->descriptors[i];
        }
    }
    return 0;
}

const ParamDescriptor *instrumentManager_storageDescriptorIndexByKey(
    instrument_type_t type, const char *file_key, uint8_t *index_out)
{
    /*
     * Storage-scope key lookup (S107 P2). Contract: InstrumentManager.h.
     *
     * What: instrumentManager_descriptorIndexByKey() over the type's storage
     * rows (0 .. instrumentManager_storageRowCount() - 1) instead of its own
     * descriptor_count. A Basic Colloid finds fx_type .. fx_mix (59..62), a
     * Basic Alkaline (31..34).
     * Why: the Instrument file parser stores a Basic slot's held effect rows
     * from an Advanced file (R-HOLD). Every use path (Menu, MIDI, automation,
     * runtime writes) keeps the descriptor_count-bounded lookups, so a held
     * row is found only by storage.
     * Inputs: type, file key, optional index output (0xff on failure).
     * Output: the descriptor of the shared table, or NULL.
     * Accessors: storage_instrumentParseLine().
     * Affiliates: instrumentManager_descriptorIndexByKey() (the use-scope
     * twin), instrumentManager_storageRowCount().
     */
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    const uint8_t rows = instrumentManager_storageRowCount(type);
    uint8_t i;

    if (index_out)
        *index_out = 0xffu;
    if (!entry || !file_key)
        return 0;
    for (i = 0u; i < rows; i++) {
        if (strcmp(entry->descriptors[i].file_key, file_key) == 0) {
            if (index_out)
                *index_out = i;
            return &entry->descriptors[i];
        }
    }
    return 0;
}

const ParamDescriptor *instrumentManager_menuDescriptor(instrument_type_t type,
                                                         uint8_t page,
                                                         uint8_t position)
{
    return instrumentManager_menuDescriptorIndex(type, page, position, 0);
}

const ParamDescriptor *instrumentManager_menuDescriptorIndex(
    instrument_type_t type, uint8_t page, uint8_t position, uint8_t *index_out)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    uint8_t descriptor_index;

    /*
     * Resolve an instrument-owned menu cell.
     *
     * Inputs are a slot's instrument type plus old-menu page/position. The
     * layout tables store descriptor indices, not flat PAR_* ids, so the output
     * is the immutable descriptor that owns text, dtype, storage cell identity,
     * and runtime writer metadata. Menu uses this to render dynamic voice pages
     * while non-voice pages remain in Core/Menu/menuPages.h.
     */
    if (index_out)
        *index_out = INSTRUMENT_MENU_EMPTY;
    if (!entry || !entry->menu_pages)
        return 0;
    if (page >= entry->menu_page_count ||
        position >= INSTRUMENT_MENU_PAGE_CELLS)
        return 0;
    descriptor_index = entry->menu_pages[page].descriptor_index[position];
    /*
     * S096 P1 SD1: a bit cell resolves to the type's switch row (the cell's
     * bit comes from instrumentManager_menuCellBitPlus1()). A type without a
     * switch row treats the code as an empty cell.
     */
    if (descriptor_index >= INSTRUMENT_MENU_BIT_FIRST &&
        descriptor_index < INSTRUMENT_MENU_BIT_FIRST + INSTRUMENT_MENU_BIT_COUNT) {
        if (!entry->switch_row_plus1)
            return 0;
        descriptor_index = (uint8_t)(entry->switch_row_plus1 - 1u);
    }
    if (descriptor_index == INSTRUMENT_MENU_SKIP) {
        if (index_out)
            *index_out = descriptor_index;
        return 0;
    }
    if (descriptor_index == INSTRUMENT_MENU_EMPTY ||
        descriptor_index >= entry->descriptor_count) {
        return 0;
    }
    if (index_out)
        *index_out = descriptor_index;
    return &entry->descriptors[descriptor_index];
}

uint8_t instrumentManager_menuCellBitPlus1(instrument_type_t type, uint8_t page,
                                           uint8_t position)
{
    /* S096 P1 SD1. Contract: InstrumentManager.h. */
    const instrument_registry_entry_t *entry = instrumentManager_registryEntry(type);
    uint8_t code;

    if (!entry || !entry->menu_pages || !entry->switch_row_plus1 ||
        page >= entry->menu_page_count || position >= INSTRUMENT_MENU_PAGE_CELLS)
        return 0u;
    code = entry->menu_pages[page].descriptor_index[position];
    if (code < INSTRUMENT_MENU_BIT_FIRST ||
        code >= INSTRUMENT_MENU_BIT_FIRST + INSTRUMENT_MENU_BIT_COUNT)
        return 0u;
    return (uint8_t)(code - INSTRUMENT_MENU_BIT_FIRST + 1u);
}

const ParamDescriptor *instrumentManager_voicePageDescriptorIndex(
    instrument_type_t type, uint8_t voice_page, uint8_t page, uint8_t position,
    uint8_t *index_out)
{
    /*
     * Voice-page aware variant of the menu lookup.
     *
     * This now delegates to the normal instrument-owned page lookup. The
     * previous implementation switched to a private hihat_open_menu_pages[]
     * table for VOICE7. Choke behavior is no longer a HiHat-only layout fork:
     * Menu resolves the base descriptor first and then asks
     * instrumentManager_chokeDescriptorIndexForBase() for a `_choke` sibling
     * when the visible page is VOICE7 and the owning slot is slot 6.
     */
    (void)voice_page;
    return instrumentManager_menuDescriptorIndex(type, page, position,
                                                 index_out);
}

uint8_t instrumentManager_chokeDescriptorIndexForBase(
    instrument_type_t type, uint8_t base_index, uint8_t *choke_index_out)
{
    const ParamDescriptor *base = instrumentManager_descriptor(type, base_index);
    char choke_key[40];
    uint8_t len = 0u;

    /*
     * Resolve a descriptor's `_choke` sibling inside one instrument type.
     *
     * Inputs: instrument type and the base descriptor index already chosen by
     * a normal menu page. Output: nonzero plus sibling descriptor index when
     * the same type exposes `<base_key>_choke`. This function owns the suffix
     * convention so Menu does not parse descriptor names and InstrumentManager
     * does not need to know VOICE-page UI context.
     *
     * Clients: VOICE7 menu substitution now; future storage/save validation
     * can reuse the same key relationship. Affiliates are the descriptor
     * registry and instrument files that store the canonical descriptor keys.
     */
    if (choke_index_out)
        *choke_index_out = INSTRUMENT_MENU_EMPTY;
    if (!base || !base->file_key)
        return 0u;
    while (base->file_key[len] != '\0' &&
           len < (uint8_t)(sizeof(choke_key) - sizeof("_choke"))) {
        choke_key[len] = base->file_key[len];
        len++;
    }
    if (base->file_key[len] != '\0')
        return 0u;
    memcpy(&choke_key[len], "_choke", sizeof("_choke"));
    return (uint8_t)(instrumentManager_descriptorIndexByKey(
        type, choke_key, choke_index_out) != 0);
}

const ParamDescriptor *instrumentManager_descriptorIndexForBinding(
    instrument_type_t type, instrument_binding_kind_t kind, uint8_t *index_out)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    uint8_t i;

    /*
     * Descriptor binding lookup.
     *
     * Inputs: an instrument type and one runtime binding kind. Output: the
     * descriptor whose runtime.kind matches, plus its local descriptor index
     * when index_out is supplied. The function returns NULL when the instrument
     * type is unknown or the binding does not exist for that type.
     *
     * Why this helper is not inlined into Menu: binding ownership belongs to
     * the instrument registry, and the descriptor index is intentionally local
     * to the current instrument type. Menu needs this lookup to find sibling
     * cells such as lfo_target_voice/lfo_target_param without hardcoding that
     * today's instruments happen to place them at the same local indices.
     *
     * Common accessors/affiliates: instrumentManager_registryEntry() supplies
     * the descriptor table; ParamDescriptor::runtime.kind is the stable
     * binding contract; Menu and storage normalization consume the returned
     * local index to read/write SceneData's generic per-slot parameter cells.
     */
    if (index_out)
        *index_out = INSTRUMENT_MENU_EMPTY;
    if (!entry || !entry->descriptors)
        return 0;
    for (i = 0u; i < entry->descriptor_count; i++) {
        if (entry->descriptors[i].runtime.kind == kind) {
            if (index_out)
                *index_out = i;
            return &entry->descriptors[i];
        }
    }
    return 0;
}

/*
 * Seed a family's effect rows on reset (S107 P2, D4 with Q6).
 *
 * What:       writes the family's seed into the rows a family member has
 *             beyond its root's descriptor_count (Colloid 59..62, Alkaline
 *             31..34: fx_type 0 off, fx_rate 40, fx_depth 0, fx_mix 64), in
 *             the Normal, Morph and interpolation images. Types outside the
 *             two families are untouched.
 * Why:        every family member's reset (user, Q6): an Advanced slot can
 *             load a Basic file that has no fx_* rows (every pre-S107 .col /
 *             .alk), and a Basic slot holds what it was seeded with until a
 *             file supplies the rows. With zeros, switching the effect on
 *             later would play at fx_mix 0 (silent). The effect still starts
 *             off.
 * Inputs:     the slot (already cleared by the caller) and its type.
 * Outputs:    the seeded cells; nothing else changes.
 * Accessors:  instrumentManager_resetSlot().
 * Affiliates: colloid_fx_seed[], alkaline_fx_seed[] (beside @advanced-rows);
 *             instrumentManager_typeFileFamily().
 */
static void instrumentManager_seedFamilyRows(kit_instrument_slot_t *slot,
                                             instrument_type_t type)
{
    const instrument_param_value_t *seed;
    uint8_t first;
    uint8_t count;
    uint8_t i;

    switch (instrumentManager_typeFileFamily(type)) {
    case INSTRUMENT_TYPE_COL:
        seed = colloid_fx_seed;
        first = COLLOID_PARAM_DESCRIPTOR_COUNT;
        count = COLLOID_FX_ROW_COUNT;
        break;
    case INSTRUMENT_TYPE_ALK:
        seed = alkaline_fx_seed;
        first = ALKALINE_PARAM_DESCRIPTOR_COUNT;
        count = ALKALINE_FX_ROW_COUNT;
        break;
    default:
        return;
    }
    for (i = 0u; i < count; i++) {
        slot->parameter_images.instrument_parameters[first + i] = seed[i];
        slot->parameter_images.morph_instrument_parameters[first + i] = seed[i];
        slot->parameter_images.morph_interpolation[first + i] = seed[i];
    }
}

/*
 * Per-row reset values (S109).
 *
 * What:       instrumentManager_rowSeeds[]: { type, row, value } for the rows
 *             whose reset value is not 0; instrumentManager_seedRows() writes
 *             each of the slot type's entries into the Normal, Morph and
 *             interpolation images after the reset's own zeroing.
 *             Entries: the Spc tone (spc_tone = 63, flat) of Drum, Snare,
 *             Cymbal and HiHat.
 * Why:        every load stages through instrumentManager_resetSlot() and then
 *             overwrites only the keys the file has, so a row's reset value is
 *             what a file without its key loads. "0 = today's sound" forces
 *             new rows to be unipolar; a seed lets a bipolar row load at its
 *             centre. Rows already shipped keep 0. No migration: a seed only
 *             affects files that lack the key. The S107 P2 family seed
 *             (instrumentManager_seedFamilyRows(), rows a family member holds
 *             beyond its own count) stays as it is.
 * Cost:       flash only (3 B a row); the loop runs at a reset (foreground).
 * Accessors:  instrumentManager_resetSlot().
 * Affiliates: the *_IDX_SPC_TONE macros (each engine's Parameters.h);
 *             tools/dsp_test/modules/storage_family.c SF-ROWSEED.
 */
typedef struct {
    uint8_t type;
    uint8_t row;
    uint8_t value;
} instrument_row_seed_t;

static const instrument_row_seed_t instrumentManager_rowSeeds[] = {
    { INSTRUMENT_TYPE_DRM, DRUM_IDX_SPC_TONE,   63u },
    { INSTRUMENT_TYPE_SNR, SNARE_IDX_SPC_TONE,  63u },
    { INSTRUMENT_TYPE_CYM, CYMBAL_IDX_SPC_TONE, 63u },
    { INSTRUMENT_TYPE_HAT, HIHAT_IDX_SPC_TONE,  63u },
};

static void instrumentManager_seedRows(kit_instrument_slot_t *slot,
                                       instrument_type_t type)
{
    uint8_t i;

    for (i = 0u; i < (uint8_t)(sizeof(instrumentManager_rowSeeds) /
                               sizeof(instrumentManager_rowSeeds[0])); i++) {
        const instrument_row_seed_t *const s = &instrumentManager_rowSeeds[i];

        if (s->type != (uint8_t)type)
            continue;
        slot->parameter_images.instrument_parameters[s->row] = s->value;
        slot->parameter_images.morph_instrument_parameters[s->row] = s->value;
        slot->parameter_images.morph_interpolation[s->row] = s->value;
    }
}

void instrumentManager_resetSlot(struct kit_instrument_slot *raw_slot,
                                 instrument_type_t type)
{
    kit_instrument_slot_t *slot = (kit_instrument_slot_t *)raw_slot;
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    uint8_t i;
    if (!slot)
        return;

    /*
     * Reset all generic storage images together so a shorter replacement
     * instrument cannot expose stale values from the old type.
     */
    memset(slot, 0, sizeof(*slot));
    slot->type = entry ? type : INSTRUMENT_TYPE_UNKNOWN;
    if (!entry)
        return;
    for (i = 0u; i < entry->descriptor_count; i++) {
        slot->parameter_images.instrument_parameters[i] = 0u;
        slot->parameter_images.morph_instrument_parameters[i] = 0u;
        slot->parameter_images.morph_interpolation[i] = 0u;
        /*
         * Supplemental target selector defaults.
         *
         * Inputs: descriptor rows with target voice/parameter binding kinds do
         * not write directly into the instrument runtime image. Output: target
         * voices start at visible voice 1, while target parameters start at the
         * explicit off sentinel. This cannot be left as the zeroed memset value
         * because canonical descriptor id 0 is a valid "slot 1, local 0" target
         * rather than off. The morph buffers mirror these defaults so browsing
         * target cells while SHIFT+VOICE is active does not display stale zero
         * as a live target.
         */
        switch (entry->descriptors[i].runtime.kind) {
        case INSTRUMENT_BIND_LFO_TARGET_VOICE:
        case INSTRUMENT_BIND_LFO_TARGET_VOICE_2:
            slot->parameter_images.instrument_parameters[i] = 1u;
            slot->parameter_images.morph_instrument_parameters[i] = 1u;
            slot->parameter_images.morph_interpolation[i] = 1u;
            break;
        case INSTRUMENT_BIND_LFO_TARGET_PARAM:
        case INSTRUMENT_BIND_LFO_TARGET_PARAM_2:
        case INSTRUMENT_BIND_VELOCITY_TARGET:
            slot->parameter_images.instrument_parameters[i] =
                INSTRUMENT_TARGET_TOKEN_OFF;
            slot->parameter_images.morph_instrument_parameters[i] =
                INSTRUMENT_TARGET_TOKEN_OFF;
            slot->parameter_images.morph_interpolation[i] =
                INSTRUMENT_TARGET_TOKEN_OFF;
            break;
        default:
            break;
        }
    }
    /*
     * S107 P2: seed the family's effect rows (instrumentManager_seedFamilyRows()).
     * The loop above stops at the type's own descriptor_count, so a Basic
     * Colloid / Alkaline would otherwise keep the memset's zeros in the rows
     * it holds for the file; an Advanced type gets the same seed, which a
     * file with fx_* rows then overwrites.
     */
    instrumentManager_seedFamilyRows(slot, type);
    /* S109: rows whose reset value is not 0 (instrumentManager_rowSeeds[]). */
    instrumentManager_seedRows(slot, type);
}

/*
 * Highest legal value of an oscillator wave row (S087 stage B; typed in D-40).
 *
 * What:       for "osc1_wave": the last entry of osc1's current type (wav:
 *             OSC_STOCK_LAST; smp/slp: samples - 1; wtb: tables - 1; 0 when
 *             none); for a modulator wave row: the last entry of the flat list
 *             (osc_userListCount() - 1, S087 P0 §12.4). Stage B returns
 *             modNode_getMaxWaveformIndex() for every row (no change).
 * Why:        LFO and velocity ranges, the menu clamp and automation display
 *             must all agree on what exists.
 * Inputs:     slot (INSTRUMENT_SLOT_COUNT = unknown: 127), descriptor.
 * Outputs:    max value.
 * Accessors:  instrumentManager_descriptorModDomain(); menu.c via
 *             instrumentManager_waveCellCount() (D-41).
 * Affiliates: instrumentManager_osc(); osc_userCount(); osc_userListCount().
 */
static OscInfo *instrumentManager_osc(uint8_t slot, const char *key);

static uint8_t instrumentManager_waveDomainMax(uint8_t slot,
                                               const ParamDescriptor *descriptor);

static uint8_t instrumentManager_descriptorModDomain(
    uint8_t slot,
    const ParamDescriptor *descriptor,
    instrument_mod_domain_t *domain_out)
{
    instrument_mod_domain_t domain;

    /*
     * Expand a descriptor-owned modulation domain into concrete bounds.
     *
     * Inputs: one immutable descriptor row. Output: domain_out receives a
     * legal descriptor-space range for transient modulation, or the function
     * returns zero when the row is not a continuous/integer modulation target.
     * This replaces the old dtype/runtime-type guess: a TYPE_UINT8 row can be
     * an envelope byte, an oscillator waveform id, or a selector such as sync
     * rate, and only the instrument descriptor owns that musical distinction.
     */
    if (domain_out)
        memset(domain_out, 0, sizeof(*domain_out));
    if (!descriptor)
        return 0u;
    domain = descriptor->mod_domain;
    if (domain.flags == INSTRUMENT_MOD_DOMAIN_NONE)
        return 0u;
    if (domain.flags & INSTRUMENT_MOD_DOMAIN_DYNAMIC_MAX) {
        domain.max_value = instrumentManager_waveDomainMax(slot, descriptor);
    }
    if (domain.max_value < domain.min_value)
        return 0u;
    if (domain_out)
        *domain_out = domain;
    return 1u;
}

static uint8_t instrumentManager_descriptorSupportsModulationRange(
    const ParamDescriptor *descriptor)
{
    /*
     * Descriptor-declared modulation target eligibility.
     *
     * Input: descriptor metadata. Output: nonzero only when the instrument file
     * declared a modulation domain. Target browsing and DSP installation share
     * this helper so enum selectors do not leak back into the LFO target list
     * just because their storage happens to be a byte.
     */
    return instrumentManager_descriptorModDomain(INSTRUMENT_SLOT_COUNT,
                                                 descriptor, 0);
}

/*
 * Highest legal value of an oscillator wave row (S087 stage D; S087 P1).
 *
 * What:       osc1_wave: the last entry of osc1's current type (wav:
 *             OSC_STOCK_LAST; an Alkaline under wav: ALK_WAVE_COUNT - 1
 *             (Saw Sqr Tri), under pwm ALK_PWM_WAVE_COUNT - 1 (Saw Sqr Tri
 *             R-S, S099 P1/P2); smp/slp: samples - 1; wtb: tables - 1; 0
 *             when none); a modulator wave row: the last entry of the flat
 *             list (osc_userListCount() - 1). Any other row: OSC_STOCK_LAST.
 * Why:        LFO and velocity ranges, the menu clamp and the automation
 *             display must agree on what exists (S087 P0 r8, §12.4).
 * Inputs:     slot (INSTRUMENT_SLOT_COUNT = unknown), descriptor.
 * Outputs:    the highest value.
 * Accessors:  instrumentManager_descriptorModDomain(),
 *             instrumentManager_waveCellCount().
 * Affiliates: osc_userCount(), osc_userListCount().
 */
static uint8_t instrumentManager_waveDomainMax(uint8_t slot,
                                               const ParamDescriptor *descriptor)
{
    /*
     * S096 P1: a Tetrakt sample row (tkt_sample_a..d) lists the installed
     * samples: 0 .. count - 1 (0 with none installed: the layer is silent).
     * S104 P1: then the same samples looped, count .. 2 x count - 1 (the
     * Drum family's s, l order), capped at 128 values as osc_userListCount()
     * caps the modulator list (with more than 64 samples the top loops are
     * unreachable). The rows are MENU_WAVEFORM selectors (TetraktParameters.c
     * ROW_MENU_SELECT), so this is their menu clamp and automation range
     * (instrumentManager_waveCellCount()).
     */
    if (descriptor && descriptor->file_key &&
        strncmp(descriptor->file_key, "tkt_sample_", 11u) == 0) {
        const uint16_t list = (uint16_t)((uint16_t)sampleMemory_getNumSamples() * 2u);
        const uint8_t count = (uint8_t)((list > 128u) ? 128u : list);

        return count ? (uint8_t)(count - 1u) : 0u;
    }
    if (descriptor && descriptor->file_key &&
        strstr(descriptor->file_key, "_wave")) {
        /*
         * S105 P1 A8: Katran's Osc 2 wave (kat_b_wave) lists its own type's
         * waves: Saw Rec Tri Sin under wav (COL_WAVE_COUNT, the Colloid's
         * band-limited rows, as osc1_wave), the platform's three under pwm,
         * the installed tables under wtb. Without this branch the key falls
         * to the modulator list below (osc_userListCount()), the wrong range
         * for the LFO / velocity domain, the menu clamp and automation.
         */
        if (strcmp(descriptor->file_key, "kat_b_wave") == 0 &&
            slot < INSTRUMENT_SLOT_COUNT &&
            instrumentManager_slotType(slot) == INSTRUMENT_TYPE_KAT) {
            const KatranVoice *kat = instrumentManager_katranRuntime(slot);
            const uint8_t t = kat ? kat->bOscType : (uint8_t)OSC_TYPE_WAV;
            uint8_t count;

            if (t == OSC_TYPE_WAV)
                return (uint8_t)(COL_WAVE_COUNT - 1u);
            count = osc_userCount(t);
            return count ? (uint8_t)(count - 1u) : 0u;
        }
        if (strcmp(descriptor->file_key, "osc1_wave") == 0 &&
            slot < INSTRUMENT_SLOT_COUNT) {
            const OscInfo *osc = instrumentManager_osc(slot, "osc1_wave");

            /* S093 P8 / S094 P4: an Alkaline slot lists Saw, Sqr, Tri under
             * wav; S099 P1: Saw, Sqr, Tri, R-S under pwm (P2: no REx). The
             * LFO/velocity range, menu clamp, edit count and typ switch clamp
             * all take it from here. */
            if (osc && instrumentManager_typeEngine(instrumentManager_slotType(slot))
                           == INSTRUMENT_TYPE_ALK) {
                if (osc->oscType == OSC_TYPE_WAV)
                    return (uint8_t)(ALK_WAVE_COUNT - 1u);
                if (osc->oscType == OSC_TYPE_PWM)
                    return (uint8_t)(ALK_PWM_WAVE_COUNT - 1u);
            }
            /* S095 P2 (C-D20): a Colloid slot lists Saw Rec Tri Sin under
             * wav and (S095 P3 F2) Tri Saw Rec under pwm; S099 P1: pwm
             * ends at R-S (Tri..R-S; §15.10: pwm Sin dropped; P2: REx
             * dropped). Under wtb the shared count below (the installed
             * tables) applies. */
            if (osc && instrumentManager_typeEngine(instrumentManager_slotType(slot))
                           == INSTRUMENT_TYPE_COL) {
                if (osc->oscType == OSC_TYPE_WAV)
                    return (uint8_t)(COL_WAVE_COUNT - 1u);
                if (osc->oscType == OSC_TYPE_PWM)
                    return (uint8_t)(COL_PWM_WAVE_COUNT - 1u);
            }
            /* S103 P1: a Katran slot lists the Colloid's band-limited wav
             * list (Saw Rec Tri Sin, COL_WAVE_COUNT) under wav; under pwm the
             * platform's three (Tri Saw Rec, osc_userCount(OSC_TYPE_PWM)
             * below, no R-S: the chop pair is not built for Katran); under
             * wtb the installed tables (below). */
            if (osc && instrumentManager_slotType(slot) == INSTRUMENT_TYPE_KAT &&
                osc->oscType == OSC_TYPE_WAV)
                return (uint8_t)(COL_WAVE_COUNT - 1u);

            const uint8_t count = osc ? osc_userCount(osc->oscType)
                                      : (uint8_t)OSC_SAMPLE_START;

            return count ? (uint8_t)(count - 1u) : 0u;
        }
        {
            const uint8_t count = osc_userListCount();

            return count ? (uint8_t)(count - 1u) : 0u;
        }
    }
    return OSC_STOCK_LAST;   /* S087 P1: only wave rows reach here (above); the stock list is the safe range */
}

/*
 * Number of legal values of an oscillator wave row (S087 stage B).
 *
 * What:       waveDomainMax + 1, so callers get a count for clamps and menu
 *             entry limits.
 * Why:        the count rule belongs beside the range rule; Menu and the
 *             typ-switch clamp must agree with it.
 * Inputs:     slot (INSTRUMENT_SLOT_COUNT = unknown), descriptor.
 * Outputs:    at least 1.
 * Accessors:  menu.c (cell clamp, typ-switch clamp).
 * Affiliates: instrumentManager_waveDomainMax().
 */
uint8_t instrumentManager_waveCellCount(uint8_t slot,
                                        const ParamDescriptor *descriptor)
{
    return (uint8_t)(instrumentManager_waveDomainMax(slot, descriptor) + 1u);
}

/*
 * osc1's current type for a slot (S087 stage D; see the header).
 *
 * What:       OSC_TYPE_* of the slot's osc1, or OSC_TYPE_WAV when absent.
 * Why:        Menu's wave-cell formatter needs the type, not a pointer.
 * Inputs:     slot.  Outputs: type.
 * Accessors:  menu_formatWaveCell().
 * Affiliates: osc_setType().
 */
uint8_t instrumentManager_osc1Type(uint8_t slot)
{
    const OscInfo *osc = instrumentManager_osc(slot, "osc1_wave");

    return osc ? osc->oscType : (uint8_t)OSC_TYPE_WAV;
}

/*
 * A Katran slot's Osc 2 table type (S105 P1 A8).
 *
 * What:       OSC_TYPE_WAV / _WTB / _PWM of the slot's Katran Osc 2
 *             (bOscType), or OSC_TYPE_WAV for any other slot or type.
 * Why:        Menu names kat_b_wave's values by Osc 2's type
 *             (menu_formatWaveCell()), as it names osc1_wave's by
 *             instrumentManager_osc1Type(), without owning the runtime.
 * Inputs:     slot.  Outputs: type.
 * Accessors:  menu_formatWaveCell().
 */
uint8_t instrumentManager_katranOsc2Type(uint8_t slot)
{
    const KatranVoice *kat;

    if (slot >= INSTRUMENT_SLOT_COUNT ||
        instrumentManager_slotType(slot) != INSTRUMENT_TYPE_KAT)
        return (uint8_t)OSC_TYPE_WAV;
    kat = instrumentManager_katranRuntime(slot);
    return kat ? kat->bOscType : (uint8_t)OSC_TYPE_WAV;
}

static uint8_t instrumentManager_descriptorIsSlotDecimationTarget(
    const ParamDescriptor *descriptor)
{
    /*
     * Identify the voice-local supplemental decimation target.
     *
     * Input: descriptor metadata for the target slot's current instrument.
     * Output: nonzero only for the descriptor-owned per-instrument sample-rate
     * parameter. This helper keeps the supplemental binding rule out of Menu
     * and prevents Scene Decimation from being confused with the voice-local
     * instrument_decimation row that happens to share the same short label.
     */
    return (uint8_t)(descriptor &&
                     descriptor->runtime.kind == INSTRUMENT_BIND_SLOT_DECIMATION &&
                     (descriptor->dtype & 0x0fu) == DTYPE_0B127);
}

uint8_t instrumentManager_targetValid(uint8_t scene_index,
                                      instrument_param_id_t id,
                                      instrument_target_use_t use)
{
    const kit_instrument_slot_t *slot;
    const ParamDescriptor *descriptor;
    uint8_t target_slot;
    /*
     * Validate the complete automation namespace.
     *
     * Inputs: a canonical target ID and requested use. Voice IDs continue
     * through the registry-driven descriptor checks below; Scene IDs are
     * validated by the Scene-target table because they have no instrument
     * descriptor. Output: Scene targets and Effect block-7 targets are legal
     * for automation when their owners mark them valid; other non-voice IDs
     * remain invalid. Affiliate: PatternData's packed automation writer and
     * the STEP target picker.
     */
    if (!instrumentParam_isVoiceParameter(id)) {
        /* Effect automation is validated by the active Scene's registry. */
        if (use == INSTRUMENT_TARGET_AUTOMATION &&
            effectTarget_isEffectId(id))
            return effects_targetValid(scene_index, id, use);
        if (use == INSTRUMENT_TARGET_AUTOMATION &&
            id >= INSTRUMENT_VOICE_ID_COUNT &&
            id < INSTRUMENT_TOTAL_ID_COUNT)
            return sceneModTarget_isSceneTarget(id);
        return 0u;
    }
    target_slot = instrumentParam_slot(id);
    slot = scene_instrumentSlotConst(scene_index, target_slot);
    if (!slot)
        return 0u;
    descriptor = instrumentManager_descriptor(slot->type,
                                               instrumentParam_local(id));
    /*
     * Selector rows are automation targets only (S087 stage B).
     *
     * What:       a voice row must be MORPHABLE to be any target, except a
     *             SELECTOR row with AUTOMATABLE set, which is valid for
     *             INSTRUMENT_TARGET_AUTOMATION only. Modulation (LFO,
     *             velocity) still requires MORPHABLE and MODULATABLE.
     * Why:        S087 P0 §12.5: typ is step-automatable, one value per step,
     *             but never an LFO/velocity target and never morphed.
     * Inputs:     descriptor flags, use.  Outputs: validity.
     * Accessors:  every caller of this gate: sequencer.c (drain, ramp
     *             service); menu.c (automation target picker, live record,
     *             display); PatternData.c (step writer);
     *             InstrumentManager.c (runtime and target resolution).
     * Affiliates: INSTRUMENT_PARAM_FLAG_SELECTOR; seq_rampDtypeOk().
     */
    if (!descriptor)
        return 0u;
    if (!(descriptor->flags & INSTRUMENT_PARAM_FLAG_MORPHABLE)) {
        if (use == INSTRUMENT_TARGET_AUTOMATION &&
            (descriptor->flags & INSTRUMENT_PARAM_FLAG_SELECTOR) &&
            (descriptor->flags & INSTRUMENT_PARAM_FLAG_AUTOMATABLE))
            return 1u;
        return 0u;
    }
    if (use == INSTRUMENT_TARGET_MODULATION) {
        /*
         * Modulation targets are either direct runtime fields for the
         * ModulationNode pointer backend or explicit supplemental descriptor
         * targets with their own adapter. Slot decimation is the first
         * supplemental voice target: it is descriptor-owned and image-backed,
         * but applies through mixer_decimation_rate[slot] rather than a
         * voice-struct member pointer. Keeping both cases in the shared
         * validator makes Menu target stepping and DSP target installation
         * agree without a hardcoded parameter list.
         */
        return (uint8_t)(((descriptor->flags & INSTRUMENT_PARAM_FLAG_MODULATABLE) != 0u) &&
                         ((descriptor->runtime.kind == INSTRUMENT_BIND_INSTANCE_OFFSET &&
                           instrumentManager_descriptorSupportsModulationRange(descriptor)) ||
                          instrumentManager_descriptorIsSlotDecimationTarget(descriptor)));
    }
    return (uint8_t)((descriptor->flags & INSTRUMENT_PARAM_FLAG_AUTOMATABLE) != 0u);
}

uint8_t instrumentManager_targetLocalValid(uint8_t scene_index,
                                           uint8_t target_slot,
                                           uint8_t local,
                                           instrument_target_use_t use)
{
    instrument_param_id_t id;

    /*
     * Local target validator.
     *
     * Inputs: active/inactive Scene index, zero-based target slot, local
     * descriptor index in that slot's current instrument type, and target use.
     * Output: nonzero only when the packed canonical target exists and passes
     * the normal descriptor flag checks for modulation/automation.
     *
     * Why this is separate from instrumentManager_targetValid(): callers such
     * as the LFO target picker are walking a local descriptor table for one
     * selected voice slot, not editing a pre-packed canonical ID. Keeping the
     * packing rule here prevents Menu from duplicating slot*64 arithmetic and
     * keeps all descriptor capability checks in InstrumentManager.
     *
     * Common clients/affiliates: menu LFO target selection, future load
     * normalization, instrumentParam_make(), SceneData slot type lookup, and
     * ParamDescriptor flag validation.
     */
    id = instrumentParam_make(target_slot, local);
    if (id == INSTRUMENT_PARAM_INVALID)
        return 0u;
    return instrumentManager_targetValid(scene_index, id, use);
}

uint8_t instrumentManager_targetTokenValidForSlot(
    uint8_t scene_index,
    uint8_t target_slot,
    instrument_target_token_t token,
    instrument_target_use_t use)
{
    /*
     * Validate a retained descriptor-local target token.
     *
     * Inputs: Scene index, zero-based target slot, local byte token, and target
     * use. Output: nonzero for off or a local descriptor that is valid in that
     * slot/use namespace. Scene target and velocity own-Morph tokens are
     * handled by their namespace-specific helpers so plain voice target
     * browsing cannot accidentally expose Scene routes.
     */
    if (token == INSTRUMENT_TARGET_TOKEN_OFF)
        return 1u;
    if (token > INSTRUMENT_TARGET_TOKEN_MAX_LOCAL)
        return 0u;
    return instrumentManager_targetLocalValid(scene_index, target_slot, token,
                                              use);
}

instrument_param_id_t instrumentManager_targetIdFromTokenForSlot(
    uint8_t scene_index,
    uint8_t target_slot,
    instrument_target_token_t token,
    instrument_target_use_t use)
{
    /*
     * Expand one retained descriptor token to a canonical runtime ID.
     *
     * Inputs: target slot namespace plus byte token. Output: a slot/local
     * instrument_param_id_t when the token is a valid descriptor target, or
     * INSTRUMENT_PARAM_INVALID for off/stale values. Callers use this for
     * display and runtime installation only; the wide ID is not written back to
     * SceneData.
     */
    if (token == INSTRUMENT_TARGET_TOKEN_OFF)
        return INSTRUMENT_PARAM_INVALID;
    if (!instrumentManager_targetTokenValidForSlot(scene_index, target_slot,
                                                   token, use)) {
        return INSTRUMENT_PARAM_INVALID;
    }
    return instrumentParam_make(target_slot, token);
}

instrument_target_token_t instrumentManager_targetTokenFromIdForSlot(
    uint8_t scene_index,
    uint8_t target_slot,
    instrument_param_id_t id,
    instrument_target_use_t use)
{
    uint8_t local;

    /*
     * Collapse a canonical descriptor target ID to retained token storage.
     *
     * Inputs: target slot namespace and runtime/display ID. Output: a local
     * descriptor token only when the ID belongs to the requested slot and is
     * valid for the requested use; all other IDs become the byte off token.
     */
    if (id == INSTRUMENT_PARAM_INVALID)
        return INSTRUMENT_TARGET_TOKEN_OFF;
    if (!instrumentParam_isVoiceParameter(id) ||
        instrumentParam_slot(id) != target_slot) {
        return INSTRUMENT_TARGET_TOKEN_OFF;
    }
    local = instrumentParam_local(id);
    return instrumentManager_targetTokenValidForSlot(scene_index, target_slot,
                                                     local, use)
        ? (instrument_target_token_t)local
        : INSTRUMENT_TARGET_TOKEN_OFF;
}

instrument_target_token_t instrumentManager_stepTargetTokenForSlot(
    uint8_t scene_index,
    uint8_t target_slot,
    instrument_target_token_t current,
    int8_t direction,
    instrument_target_use_t use)
{
    instrument_param_id_t current_id;
    instrument_param_id_t next_id;

    /*
     * Step through valid targets while retaining only byte tokens.
     *
     * Inputs mirror the canonical descriptor stepper, but current/output are
     * retained local tokens. The function expands to a canonical ID only for
     * the duration of traversal, then collapses back to byte storage.
     */
    if (current == INSTRUMENT_TARGET_TOKEN_OFF) {
        current_id = INSTRUMENT_PARAM_INVALID;
    } else {
        current_id = instrumentManager_targetIdFromTokenForSlot(
            scene_index, target_slot, current, use);
    }
    next_id = instrumentManager_stepTargetForSlot(scene_index, target_slot,
                                                  current_id, direction, use);
    return instrumentManager_targetTokenFromIdForSlot(scene_index, target_slot,
                                                      next_id, use);
}

uint8_t instrumentManager_lfoTargetVoiceValid(uint8_t voice)
{
    /*
     * Validate the retained LFO target namespace byte.
     *
     * Values 1..6 address instrument slots, 7 is `scn`, and 8 is the Effect
     * namespace displayed as `fx` (Session 072 step 9).
     */
    return (uint8_t)(voice >= INSTRUMENT_TARGET_VOICE_FIRST &&
                     voice <= INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST);
}

instrument_param_id_t instrumentManager_lfoTargetIdFromToken(
    uint8_t scene_index,
    uint8_t source_slot,
    uint8_t target_voice,
    instrument_target_token_t token,
    instrument_target_use_t use)
{
    (void)source_slot;

    /*
     * Expand an LFO target pair into a canonical runtime target.
     *
     * lfo_target_voice chooses the namespace. Voice namespaces interpret the
     * parameter byte as a local descriptor index; `scn` uses a Scene target
     * index and `fx` uses an Effect-local descriptor index. Off and invalid
     * tokens always expand to INSTRUMENT_PARAM_INVALID.
     */
    if (token == INSTRUMENT_TARGET_TOKEN_OFF ||
        !instrumentManager_lfoTargetVoiceValid(target_voice)) {
        return INSTRUMENT_PARAM_INVALID;
    }
    if (target_voice == INSTRUMENT_TARGET_VOICE_SCENE) {
        uint16_t id = sceneModTarget_idFromIndex(token);
        return sceneModTarget_valid(id, SCENE_MOD_TARGET_USE_LFO)
            ? id : INSTRUMENT_PARAM_INVALID;
    }
    if (target_voice == INSTRUMENT_TARGET_VOICE_EFFECT) {
        /* `fx` accepts only current-Scene MODULATABLE Effect rows. */
        uint16_t id;

        if (token >= EFFECT_TARGET_ID_COUNT)
            return INSTRUMENT_PARAM_INVALID;
        id = effectTarget_id(token);
        return effects_targetValid(scene_index, id, use)
            ? id : INSTRUMENT_PARAM_INVALID;
    }
    return instrumentManager_targetIdFromTokenForSlot(
        scene_index, (uint8_t)(target_voice - 1u), token, use);
}

instrument_target_token_t instrumentManager_lfoTargetTokenFromId(
    uint8_t scene_index,
    uint8_t target_voice,
    instrument_param_id_t id,
    instrument_target_use_t use)
{
    /*
     * Collapse a canonical LFO target ID into the selected namespace token.
     *
     * Scene IDs become Scene target-table indices only in `scn`; Effect IDs
     * become local descriptor indices only in `fx`; instrument IDs become
     * local descriptor indices only in the selected voice namespace.
     */
    if (id == INSTRUMENT_PARAM_INVALID ||
        !instrumentManager_lfoTargetVoiceValid(target_voice)) {
        return INSTRUMENT_TARGET_TOKEN_OFF;
    }
    if (target_voice == INSTRUMENT_TARGET_VOICE_SCENE) {
        uint8_t index;
        return (sceneModTarget_indexFromId(id, &index) &&
                sceneModTarget_valid(id, SCENE_MOD_TARGET_USE_LFO))
            ? (instrument_target_token_t)index
            : INSTRUMENT_TARGET_TOKEN_OFF;
    }
    if (target_voice == INSTRUMENT_TARGET_VOICE_EFFECT) {
        /* Effect IDs collapse to local indices only in the `fx` namespace. */
        return effects_targetValid(scene_index, id, use)
            ? (instrument_target_token_t)effectTarget_local(id)
            : INSTRUMENT_TARGET_TOKEN_OFF;
    }
    return instrumentManager_targetTokenFromIdForSlot(
        scene_index, (uint8_t)(target_voice - 1u), id, use);
}

instrument_target_token_t instrumentManager_stepLfoTargetToken(
    uint8_t scene_index,
    uint8_t target_voice,
    instrument_target_token_t current,
    int8_t direction,
    instrument_target_use_t use)
{
    /*
     * Walk an LFO destination list in the selected namespace.
     *
     * Voice namespaces reuse descriptor-token stepping. `scn` walks
     * SceneModTargets and `fx` walks the current Effect registry, storing only
     * the resulting local token in lfo_target_param.
     */
    if (!instrumentManager_lfoTargetVoiceValid(target_voice) || direction == 0)
        return current;
    if (target_voice == INSTRUMENT_TARGET_VOICE_SCENE) {
        uint16_t current_id = instrumentManager_lfoTargetIdFromToken(
            scene_index, 0u, target_voice, current, use);
        uint16_t next_id = sceneModTarget_step(current_id, direction,
                                               SCENE_MOD_TARGET_USE_LFO);
        return instrumentManager_lfoTargetTokenFromId(scene_index, target_voice,
                                                      next_id, use);
    }
    if (target_voice == INSTRUMENT_TARGET_VOICE_EFFECT) {
        /* Registry-ordered walk of the Scene's MODULATABLE Effect rows. */
        uint16_t current_id = instrumentManager_lfoTargetIdFromToken(
            scene_index, 0u, target_voice, current, use);
        uint16_t next_id = effects_stepTarget(scene_index, current_id,
                                              direction, use);
        return instrumentManager_lfoTargetTokenFromId(scene_index, target_voice,
                                                      next_id, use);
    }
    return instrumentManager_stepTargetTokenForSlot(
        scene_index, (uint8_t)(target_voice - 1u), current, direction, use);
}

instrument_param_id_t instrumentManager_stepTargetForSlot(
    uint8_t scene_index, uint8_t target_slot, instrument_param_id_t current,
    int8_t direction, instrument_target_use_t use)
{
    const kit_instrument_slot_t *slot;
    const instrument_registry_entry_t *entry;
    uint8_t current_valid = 0u;
    uint8_t current_local = 0u;

    /*
     * Registry-driven target stepper.
     *
     * Inputs: Scene index, zero-based target slot, current canonical target or
     * INSTRUMENT_PARAM_INVALID for off, signed direction, and target use.
     * Output: a canonical target ID for the next valid descriptor, or
     * INSTRUMENT_PARAM_INVALID for the single off position.
     *
     * Behavior: descriptor order is the picker order. Non-modulatable or
     * non-automatable descriptors are skipped completely rather than rendered
     * as extra "off" entries. Positive movement from off selects the first
     * valid descriptor; negative movement from the first valid descriptor
     * returns off; movement beyond the last valid descriptor stays on the last
     * valid target.
     *
     * Why this cannot live inside Menu's encoder/knob handlers: both input
     * paths need identical traversal, and future load normalization / target
     * browsers need the same registry scan. This function owns descriptor-table
     * traversal while callers own UI intent and commit timing.
     *
     * Common accessors/affiliates: SceneData tells us the target slot's current
     * instrument type; instrumentManager_targetLocalValid() applies the shared
     * capability rules; instrumentParam_make()/instrumentParam_local() convert
     * between local descriptor indices and canonical Scene storage IDs.
     */
    if (target_slot >= INSTRUMENT_SLOT_COUNT || direction == 0)
        return current;

    slot = scene_instrumentSlotConst(scene_index, target_slot);
    if (!slot)
        return INSTRUMENT_PARAM_INVALID;
    entry = instrumentManager_registryEntry(slot->type);
    if (!entry || !entry->descriptors)
        return INSTRUMENT_PARAM_INVALID;

    if (instrumentParam_isVoiceParameter(current) &&
        instrumentParam_slot(current) == target_slot &&
        instrumentManager_targetValid(scene_index, current, use)) {
        current_valid = 1u;
        current_local = instrumentParam_local(current);
    }

    if (direction > 0) {
        uint8_t i = current_valid ? (uint8_t)(current_local + 1u) : 0u;
        while (i < entry->descriptor_count) {
            if (instrumentManager_targetLocalValid(scene_index, target_slot,
                                                   i, use)) {
                return instrumentParam_make(target_slot, i);
            }
            i++;
        }
        return current_valid ? current : INSTRUMENT_PARAM_INVALID;
    }

    if (!current_valid || current_local == 0u)
        return INSTRUMENT_PARAM_INVALID;
    {
        int16_t i = (int16_t)current_local - 1;
        while (i >= 0) {
            if (instrumentManager_targetLocalValid(scene_index, target_slot,
                                                   (uint8_t)i, use)) {
                return instrumentParam_make(target_slot, (uint8_t)i);
            }
            i--;
        }
    }
    return INSTRUMENT_PARAM_INVALID;
}

static instrument_target_token_t instrumentManager_lastTargetTokenForSlot(
    uint8_t scene_index, uint8_t target_slot, instrument_target_use_t use)
{
    instrument_target_token_t current = INSTRUMENT_TARGET_TOKEN_OFF;

    /*
     * Find the last valid retained descriptor token for one slot.
     *
     * Inputs: Scene index, target slot, and target use. Output: the final
     * descriptor-local byte token or off when the slot has no valid targets.
     * Velocity uses this when stepping backward from the own-Morph Scene token
     * into the source voice's descriptor portion.
     */
    while (1) {
        instrument_target_token_t next =
            instrumentManager_stepTargetTokenForSlot(scene_index, target_slot,
                                                     current, 1, use);
        if (next == current)
            return current;
        current = next;
    }
}

static instrument_param_id_t instrumentManager_velocityTargetIdFromToken(
    uint8_t scene_index, uint8_t source_slot, instrument_target_token_t token)
{
    /*
     * Expand one retained velocity token for runtime/display only.
     *
     * Velocity destinations are self-scoped. Descriptor tokens target the
     * source voice's own descriptor table, and the single extra byte token
     * expands to that same source voice's Scene Morph target. Cross-voice and
     * arbitrary Scene destinations are intentionally not representable here.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT ||
        token == INSTRUMENT_TARGET_TOKEN_OFF) {
        return INSTRUMENT_PARAM_INVALID;
    }
    if (token == INSTRUMENT_TARGET_TOKEN_VOICE_MORPH) {
        uint16_t id = sceneModTarget_voiceMorphId(source_slot);
        return sceneModTarget_valid(id, SCENE_MOD_TARGET_USE_VELOCITY)
            ? id : INSTRUMENT_PARAM_INVALID;
    }
    return instrumentManager_targetIdFromTokenForSlot(
        scene_index, source_slot, token, INSTRUMENT_TARGET_MODULATION);
}

uint8_t instrumentManager_targetValidForVelocitySource(
    uint8_t scene_index, uint8_t source_slot, instrument_target_token_t token)
{
    /*
     * Validate a retained velocity destination token for one source voice.
     *
     * Velocity is intentionally self-scoped: the source voice's trigger
     * velocity can modulate descriptor targets on that same instrument slot or
     * that voice's own Scene Morph target. The retained byte is therefore off,
     * a local descriptor index, or the explicit own-Morph token.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT)
        return 0u;
    if (token == INSTRUMENT_TARGET_TOKEN_OFF)
        return 1u;
    if (token == INSTRUMENT_TARGET_TOKEN_VOICE_MORPH) {
        return sceneModTarget_valid(sceneModTarget_voiceMorphId(source_slot),
                                    SCENE_MOD_TARGET_USE_VELOCITY);
    }
    /*
     * S096 P1 SD3: a Tetrakt names each velocity group once, by its layer-A
     * row; the B, C and D rows of the nine groups are not velocity targets
     * (a stored one reads as off).
     */
    if (instrumentManager_slotType(source_slot) == INSTRUMENT_TYPE_TKT &&
        tetraktParameters_velocityTokenHidden(token))
        return 0u;
    return instrumentManager_targetTokenValidForSlot(
        scene_index, source_slot, token, INSTRUMENT_TARGET_MODULATION);
}

/*
 * One step of the velocity list's local part (S096 P1 SD3).
 *
 * What:       instrumentManager_stepTargetTokenForSlot() in the given
 *             direction, repeated while the result is a hidden Tetrakt token
 *             (the B, C, D rows of a group), at most INSTRUMENT_PARAM_COUNT
 *             times; for every other type exactly one step.
 * Why:        the velocity list names each group once (tu* lv* dy* pn* dr*
 *             sr* sp* tn* te*); the LFO lists keep every row.
 * Accessors:  instrumentManager_stepVelocityTargetForSource().
 */
static instrument_target_token_t instrumentManager_stepVelocityLocal(
    uint8_t scene_index, uint8_t source_slot, instrument_target_token_t token,
    int8_t direction)
{
    const uint8_t tkt = (uint8_t)(instrumentManager_slotType(source_slot) ==
                                  INSTRUMENT_TYPE_TKT);
    instrument_target_token_t next = token;
    uint8_t n;

    for (n = 0u; n < INSTRUMENT_PARAM_COUNT; n++) {
        instrument_target_token_t prev = next;

        next = instrumentManager_stepTargetTokenForSlot(
            scene_index, source_slot, prev, direction, INSTRUMENT_TARGET_MODULATION);
        if (next == prev || !tkt || next == INSTRUMENT_TARGET_TOKEN_OFF ||
            !tetraktParameters_velocityTokenHidden(next))
            return next;
    }
    return next;
}

instrument_target_token_t instrumentManager_stepVelocityTargetForSource(
    uint8_t scene_index, uint8_t source_slot, instrument_target_token_t current,
    int8_t direction)
{
    instrument_target_token_t normalized = current;

    /*
     * Walk the velocity target list for one source voice.
     *
     * Inputs: Scene index, source slot, retained token, and signed direction.
     * Output: one off entry, then this source slot's valid descriptor targets,
     * then the source voice's own Morph Scene target. Arbitrary Scene targets
     * belong to LFO's explicit `scn` namespace, not velocity storage.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT || direction == 0)
        return current;
    if (!instrumentManager_targetValidForVelocitySource(scene_index,
                                                        source_slot,
                                                        normalized)) {
        normalized = INSTRUMENT_TARGET_TOKEN_OFF;
    }

    if (direction > 0) {
        if (normalized == INSTRUMENT_TARGET_TOKEN_OFF ||
            normalized <= INSTRUMENT_TARGET_TOKEN_MAX_LOCAL) {
            /* S096 P1 SD3: the walk skips hidden Tetrakt tokens */
            instrument_target_token_t next =
                instrumentManager_stepVelocityLocal(scene_index, source_slot,
                                                    normalized, 1);
            if (next != normalized)
                return next;
            return instrumentManager_targetValidForVelocitySource(
                scene_index, source_slot, INSTRUMENT_TARGET_TOKEN_VOICE_MORPH)
                ? INSTRUMENT_TARGET_TOKEN_VOICE_MORPH
                : normalized;
        }
        return INSTRUMENT_TARGET_TOKEN_OFF;
    }

    if (normalized == INSTRUMENT_TARGET_TOKEN_VOICE_MORPH) {
        return instrumentManager_lastTargetTokenForSlot(
            scene_index, source_slot, INSTRUMENT_TARGET_MODULATION);
    }
    if (normalized <= INSTRUMENT_TARGET_TOKEN_MAX_LOCAL) {
        return instrumentManager_stepVelocityLocal(scene_index, source_slot,
                                                   normalized, -1);
    }
    return INSTRUMENT_TARGET_TOKEN_OFF;
}

void *instrumentManager_runtimeInstance(uint8_t slot)
{
    /*
     * Resolve the live DSP instance for the slot's current instrument type.
     *
     * Input: zero-based Scene slot. Output: typed voice memory borrowed as
     * void* for descriptor-offset writes, or NULL for an unknown type/slot.
     * The current Scene's instrument type is deliberately consulted here so
     * every descriptor writer, modulation resolver, and morph apply follows
     * Instrument Load assignments instead of the old fixed physical slots.
     */
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: return instrumentManager_drumRuntime(slot);
    case INSTRUMENT_TYPE_SNR: return instrumentManager_snareRuntime(slot);
    case INSTRUMENT_TYPE_CYM: return instrumentManager_cymbalRuntime(slot);
    case INSTRUMENT_TYPE_HAT: return instrumentManager_hihatRuntime(slot);
    case INSTRUMENT_TYPE_ALK: return instrumentManager_alkalineRuntime(slot);
    case INSTRUMENT_TYPE_ALX: return instrumentManager_alkalineRuntime(slot);   /* S099 P1 */
    case INSTRUMENT_TYPE_COL: return instrumentManager_colloidRuntime(slot);   /* S095 P2 */
    case INSTRUMENT_TYPE_CLX: return instrumentManager_colloidRuntime(slot);   /* S099 P1 */
    case INSTRUMENT_TYPE_TKT: return instrumentManager_tetraktRuntime(slot);   /* S096 P1 */
    case INSTRUMENT_TYPE_KAT: return instrumentManager_katranRuntime(slot);    /* S103 P1 */
    default: return 0;
    }
}

static Lfo *instrumentManager_runtimeLfo(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? &voice->lfo : 0; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? &voice->lfo : 0; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? &voice->lfo : 0; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? &voice->lfo : 0; }
    case INSTRUMENT_TYPE_ALX:   /* S099 P1: the Alkaline engine */
    case INSTRUMENT_TYPE_ALK: {   /* S093 P4: the Alkaline voice owns its LFO like every engine */
        AlkalineVoice *voice = instrumentManager_alkalineRuntime(slot);
        return voice ? &voice->lfo : 0; }
    case INSTRUMENT_TYPE_CLX:   /* S099 P1: the Colloid engine */
    case INSTRUMENT_TYPE_COL: {   /* S095 P2: the Colloid voice owns its LFO like every engine */
        ColloidVoice *voice = instrumentManager_colloidRuntime(slot);
        return voice ? &voice->lfo : 0; }
    case INSTRUMENT_TYPE_TKT: {   /* S096 P1: the Tetrakt voice owns its LFO like every engine */
        TetraktVoice *voice = instrumentManager_tetraktRuntime(slot);
        return voice ? &voice->lfo : 0; }
    case INSTRUMENT_TYPE_KAT: {   /* S103 P1: the Katran voice owns its LFO like every engine */
        KatranVoice *voice = instrumentManager_katranRuntime(slot);
        return voice ? &voice->lfo : 0; }
    default:
        return 0;
    }
}

void instrumentManager_visitRuntimeLfoNodes(
    instrument_runtime_lfo_node_visitor_t visitor, void *context)
{
    uint8_t slot;

    /*
     * Expose current LFO target nodes without exposing runtime storage.
     *
     * Inputs: a synchronous visitor and optional opaque context. Output: the
     * primary and secondary ModulationNode records for each tagged slot LFO.
     * ModulationNode uses this to refresh or restore all live sources without
     * walking retired fixed engine globals or caching pointers across a reset.
     */
    if (!visitor)
        return;
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        if (lfo)
            visitor(&lfo->modTarget, &lfo->modTarget2, context);
    }
}

void instrumentManager_runtimeInit(void)
{
    uint8_t slot;

    /*
     * Initialize all boot-resident tagged runtime slots.
     *
     * Inputs: active Scene slot types after RNG startup. Output: exactly one
     * union member per slot is cleared, tagged, and initialized with engine
     * defaults. This is the sole boot owner because engine modules no longer
     * allocate permanent native instances outside the tagged slots.
    */
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        /*
         * Seed the runtime type shadow from resident SceneData when available.
         *
         * Input: boot-time active Scene slot type. Output: runtime dispatch has
         * a valid initial type until Preset's boot apply or the first deferred
         * Scene-slot commit refreshes it through instrumentManager_resetRuntimeSlot().
         */
        const kit_instrument_slot_t *instrument =
            scene_instrumentSlotConst(scene_getActiveIndex(), slot);
        runtime_slot_type[slot] =
            instrument ? instrument->type : INSTRUMENT_TYPE_UNKNOWN;
        memset(&runtime_slots[slot], 0, sizeof(runtime_slots[slot]));
        instrumentManager_gateFade[slot] = 1.0f;
        instrumentManager_gateFadeStep[slot] = 0.0f;
        instrumentManager_gateDuck[slot] = 0u;
        instrumentManager_gateRelease[slot] = 0u;
        instrumentManager_overlayClearSlot(slot);
        /*
         * S101 P3: a drum-family slot whose resident chain is Spc claims its
         * unit here (the ALX/CLX chorus rule below); the boot apply's
         * voice_chain write binds it.
         */
        switch (runtime_slot_type[slot]) {
        case INSTRUMENT_TYPE_DRM:
        case INSTRUMENT_TYPE_SNR:
        case INSTRUMENT_TYPE_CYM:
        case INSTRUMENT_TYPE_HAT:
            (void)instrumentManager_slotVoiceUnits(slot, instrumentManager_unitsWanted(instrument));
            break;
        default:
            break;
        }
        switch (runtime_slot_type[slot]) {
        case INSTRUMENT_TYPE_DRM:
            Drum_initVoice(instrumentManager_drumRuntime(slot), slot);
            break;
        case INSTRUMENT_TYPE_SNR:
            Snare_initVoice(instrumentManager_snareRuntime(slot));
            break;
        case INSTRUMENT_TYPE_CYM:
            Cymbal_initVoice(instrumentManager_cymbalRuntime(slot));
            break;
        case INSTRUMENT_TYPE_HAT:
            HiHat_initVoice(instrumentManager_hihatRuntime(slot));
            break;
        case INSTRUMENT_TYPE_ALX:   /* S099 P1: the Alkaline engine; its chorus
                                     * unit is claimed here when the resident
                                     * image's fx is on */
            (void)instrumentManager_slotVoiceUnits(slot, instrumentManager_unitsWanted(instrument));
            /* fall through */
        case INSTRUMENT_TYPE_ALK:
            Alkaline_initVoice(instrumentManager_alkalineRuntime(slot));
            break;
        case INSTRUMENT_TYPE_CLX:   /* S099 P1: the Colloid engine; its chorus
                                     * unit is claimed here when the resident
                                     * image's fx is on, and bound at the boot
                                     * apply's fx write */
            (void)instrumentManager_slotVoiceUnits(slot, instrumentManager_unitsWanted(instrument));
            /* fall through */
        case INSTRUMENT_TYPE_COL:   /* S095 P2 */
            Colloid_initVoice(instrumentManager_colloidRuntime(slot));
            break;
        case INSTRUMENT_TYPE_TKT:
            /*
             * S096 P1: the boot claim of the Tetrakt's voice unit
             * (fxbuf_init() ran first in main.c; the Effect registers its
             * share callback afterwards in effects_init() and reads the
             * share when its type starts, so nothing is notified here).
             */
            Tetrakt_initVoice(instrumentManager_tetraktRuntime(slot), slot,
                              instrumentManager_slotVoiceUnits(slot, 1u));
            break;
        case INSTRUMENT_TYPE_KAT:
            /*
             * S103 P1: the boot claim of the Katran's two units
             * (fxbuf_init() ran first in main.c; the Effect reads the share
             * when its type starts, so nothing is notified here, the
             * Tetrakt's rule). The claim runs first, into a local: C leaves
             * the order of a call's argument evaluations unspecified, so the
             * second unit (ordinal 1) must not be read in the same argument
             * list.
             */
        {
            /* S103 P4: unit 0 is core A's ring, unit 1 core B's (the cores
             * were named L and R) */
            int16_t *const ringA = instrumentManager_slotVoiceUnits(slot, 2u);

            Katran_initVoice(instrumentManager_katranRuntime(slot), slot,
                             ringA, fxbuf_voiceUnit(slot, 1u));
        }
            break;
        default:
            break;
        }
        /* S099 P1: the mixer's right-block pointer for the new type */
        instrumentManager_slotRightUpdate(slot);
    }
}

uint8_t instrumentManager_ampEnvelopeQuiet(uint8_t slot)
{
    SlopeEg2 *ampEg;

    /*
     * Determine whether a runtime slot is quiet enough to swap.
     *
     * Inputs: zero-based slot using the current runtime type shadow. Outputs:
     * 1 for invalid/no-envelope/stopped/near-zero slots, 0 for slots whose amp
     * envelope is still meaningfully above silence. Invalid or missing runtime
     * instances are treated as quiet because there is no old sound to protect.
     */
    if (slot >= INSTRUMENT_SLOT_COUNT)
        return 1u;
    /*
     * S093 P4: Alkaline has no SlopeEg2, so the generic test below would call
     * it quiet (no envelope) while a note sounds. Its own test: gate closed,
     * ACCENT low and the OTA current (before the make-up) below 1e-7 A
     * (Alkaline_isQuiet(), AlkalineVoice.h l. 119).
     */
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_ALK) {
        const AlkalineVoice *voice = instrumentManager_alkalineRuntime(slot);

        if (!voice)
            return 1u;
        /* S099 P1: an Advanced Alkaline's effect still sounds after the voice
         * is quiet; it is quiet once the wet tail has passed (S109 P2: the
         * type's own tail, advFxTypes[].tailDone) */
        return (uint8_t)(Alkaline_isQuiet(voice) &&
                         (!voice->choUnit ||
                          advFx_type(voice->fxType)->tailDone(voice->choUnit)));
    }
    /*
     * S096 P1 SD10: the Tetrakt is quiet when all four layers are idle (a
     * still-ringing S1 tail does not hold a swap).
     */
    if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_TKT) {
        const TetraktVoice *voice = instrumentManager_tetraktRuntime(slot);
        return voice ? Tetrakt_isQuiet(voice) : 1u;
    }
    /*
     * S103 P1 (Q9): a Katran is quiet once its run gain has been 0 for more
     * than one ring (Katran_isQuiet()). It never goes quiet on its own while
     * run is on, so this query also asks it to fade: the only callers are
     * the deferred Scene/Kit apply workers (presetManager.c:2218, :2380),
     * which poll exactly while an apply waits for this slot. The request
     * lapses after KAT_FADE_HOLD blocks without a poll (a cancelled apply),
     * and the voice returns to its run state. The force path (1,000 passes,
     * DRUMSET_APPLY_FORCE_TICKS) is far longer than the ~20 ms fade.
     */
    if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_KAT) {
        KatranVoice *voice = instrumentManager_katranRuntime(slot);

        if (!voice)
            return 1u;
        if (Katran_isQuiet(voice))
            return 1u;
        Katran_requestFade(voice);
        return 0u;
    }
    /*
     * S095 P2: the Colloid has no SlopeEg2 either; it is quiet when its amp
     * envelope is idle (Colloid_isQuiet(): the release fell below 1e-4, this
     * function's threshold). S099 P1: an Advanced Colloid's chorus still
     * sounds after the envelope idles (up to 990 samples in its ring); it is
     * quiet once the chorus has seen BBD_TAIL_BLOCKS quiet blocks
     * (bbdChorus_tailDone()), so a deferred Scene commit does not cut the wet
     * tail (chorus draft §8). A Basic Colloid's choUnit is always NULL.
     * S109 P2: every effect type has its own tail (advFxTypes[].tailDone:
     * the comb's follows its feedback).
     */
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL) {
        const ColloidVoice *voice = instrumentManager_colloidRuntime(slot);

        if (!voice)
            return 1u;
        return (uint8_t)(Colloid_isQuiet(voice) &&
                         (!voice->choUnit ||
                          advFx_type(voice->fxType)->tailDone(voice->choUnit)));
    }
    ampEg = instrumentManager_ampEg(slot);
    if (!ampEg)
        return 1u;
    if (ampEg->state == EG_STOPPED)
        return 1u;
    return (uint8_t)(ampEg->value <= INSTRUMENT_AMP_EG_QUIET_THRESHOLD);
}

void instrumentManager_clearAllRuntimeModulationTargets(void)
{
    uint8_t source_slot;

    /*
     * Tear down the modulation graph while every outgoing runtime is findable.
     *
     * Inputs are the six active Scene slot types before a staged Instrument
     * commit. For each source, both LFO pairs first restore supplemental owners
     * such as Scene Morph/decimation, then direct ModulationNode destinations
     * restore their captured runtime baseline and forget their pointer. Velocity
     * follows the same order. Output is an empty graph ready to be rebuilt from
     * retained Scene descriptors after the incoming runtime image is applied.
     *
     * The loop is intentionally all-source rather than target-slot-only: a
     * destination in the replaced slot may be owned by any source voice, and a
     * source in the replaced slot must be resolved before SceneData changes its
     * type. No post-commit lookup can reliably recover an outgoing pool node.
     */
    for (source_slot = 0u; source_slot < INSTRUMENT_SLOT_COUNT; source_slot++) {
        Lfo *lfo = instrumentManager_runtimeLfo(source_slot);
        uint8_t pair;

        for (pair = 0u; pair < 2u; pair++) {
            instrumentManager_restoreLfoSupplementalTarget(source_slot, pair);
            if (lfo) {
                modNode_clearDestination(pair ? &lfo->modTarget2
                                              : &lfo->modTarget);
            }
        }
        instrumentManager_restoreVelocitySupplementalTarget(source_slot);
        modNode_clearDestination(&velocityModulators[source_slot]);
    }
}

/*
 * Clear runtime modulation targets for one slot only (S077 P2 §2.2).
 *
 * What: detaches LFO and velocity modulation nodes owned by a single source
 * slot without disturbing other slots' bindings. Why: the single-voice apply
 * must clear only the affected slot's outgoing graph, unlike the full drumset
 * worker which clears all six slots at once. Clearing all would break live
 * modulation on slots that are not being reassigned. Inputs: slot 0..5.
 * Output: this source's two LFO pair destinations and velocity source are
 * cleared. Affiliates: instrumentManager_clearAllRuntimeModulationTargets()
 * (the all-slot version used by the drumset worker),
 * instrumentManager_restoreLfoSupplementalTarget(),
 * instrumentManager_restoreVelocitySupplementalTarget().
 */
void instrumentManager_clearRuntimeModulationTargetsForSlot(uint8_t slot)
{
    Lfo *lfo;
    uint8_t pair;

    if (slot >= INSTRUMENT_SLOT_COUNT)
        return;
    lfo = instrumentManager_runtimeLfo(slot);
    for (pair = 0u; pair < 2u; pair++) {
        instrumentManager_restoreLfoSupplementalTarget(slot, pair);
        if (lfo)
            modNode_clearDestination(pair ? &lfo->modTarget2
                                          : &lfo->modTarget);
    }
    instrumentManager_restoreVelocitySupplementalTarget(slot);
    modNode_clearDestination(&velocityModulators[slot]);
}

/*
 * Does one installed supplemental binding touch a changing part? (S098 P1)
 *
 * What: 1 when the binding's target lies in a changed slot or, with
 * effect_changed, is the Effect (a parameter or `fxm`). A Scene target is
 * resolved through its descriptor's voice_slot; an unresolved one counts as
 * touching. Slot decimation is a canonical voice parameter id.
 * Inputs: the installed record, changed slot mask, effect_changed.
 * Output: 0/1.
 * Accessors: instrumentManager_prepareModulationForSlotChange().
 * Affiliates: installed_mod_target_t, sceneModTarget_descriptor(),
 * instrumentParam_slot().
 */
static uint8_t instrumentManager_installedTouches(
    const installed_mod_target_t *installed, uint8_t changed_slots,
    uint8_t effect_changed)
{
    switch (installed->kind) {
    case INSTALLED_MOD_TARGET_SLOT_DECIMATION: {
        uint8_t slot = instrumentParam_slot(installed->target_id);

        return (slot < INSTRUMENT_SLOT_COUNT)
            ? (uint8_t)((changed_slots >> slot) & 1u) : 1u; }
    case INSTALLED_MOD_TARGET_SCENE_TARGET: {
        const scene_mod_target_descriptor_t *descriptor =
            sceneModTarget_descriptor(installed->target_id);

        if (!descriptor)
            return 1u;
        switch (descriptor->kind) {
        /* S106 P7 (D1): audio out / shuffle are no longer Scene targets. */
        case SCENE_MOD_TARGET_KIND_VOICE_MORPH:
        case SCENE_MOD_TARGET_KIND_FX_SEND:
            return (descriptor->voice_slot < INSTRUMENT_SLOT_COUNT)
                ? (uint8_t)((changed_slots >> descriptor->voice_slot) & 1u)
                : 1u;
        case SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY:
            return (uint8_t)((changed_slots >> (INSTRUMENT_SLOT_COUNT - 1u)) &
                             1u);
        case SCENE_MOD_TARGET_KIND_EFFECT_MORPH:
            return (uint8_t)(effect_changed != 0u);
        default:
            return 1u;
        } }
    case INSTALLED_MOD_TARGET_EFFECT:
        return (uint8_t)(effect_changed != 0u);
    default:
        return 0u;
    }
}

/*
 * Prepare the modulation graph for a Scene switch that changes some slots
 * (S098 P1).
 *
 * What: detaches only what the changing slots and Effect make stale, and
 * returns the source mask the rebind cursor must revisit once the changed
 * slots have committed:
 *  - a changed source slot: both LFO pairs and its velocity binding are
 *    detached exactly as instrumentManager_clearAllRuntimeModulationTargets()
 *    detaches every source today (supplemental restore, node clear);
 *  - a kept source: a pair or velocity binding is detached only when its
 *    supplemental target (decimation, Scene target, Effect) touches a changed
 *    slot or the changed Effect, or when its velocity node points directly
 *    into a changed slot (that raw pointer must not survive the slot's
 *    memset; the restore would write the old baseline into the new image);
 *  - a kept source whose descriptor LFO adapter targets a changed slot is not
 *    detached (adapters are not detached today either; the reinstall replaces
 *    them), but it joins the rebind mask so the adapter is re-resolved
 *    against the new image.
 * Kept sources whose bindings stay inside kept slots are not touched at all:
 * their LFO keeps modulating without a gap.
 * Why: user, S098 Q2. A switch must not be heard on the tracks it keeps.
 * The former all-source teardown detached Morph, Effect, decimation,
 * Scene-target and velocity modulation of all six voices until every slot
 * had committed (up to DRUMSET_APPLY_FORCE_TICKS, about 1 s).
 * Inputs: changed_slots (bit s = slot s changes; 6 bits), effect_changed.
 * Outputs: detached bindings; returns changed_slots | the kept sources to
 * rebind.
 * Context: foreground, before any changed slot is reset.
 * Accessors: preset_startSceneSwitchApply().
 * Affiliates: instrumentManager_clearAllRuntimeModulationTargets() (the
 * all-source form, still used by Load/boot/copy applies),
 * instrumentManager_installedTouches(), preset_tickInstrumentApply() (the
 * masked rebind).
 */
uint8_t instrumentManager_prepareModulationForSlotChange(uint8_t changed_slots,
                                                         uint8_t effect_changed)
{
    uint8_t source;
    uint8_t rebind = 0u;

    changed_slots = (uint8_t)(changed_slots &
                              (uint8_t)((1u << INSTRUMENT_SLOT_COUNT) - 1u));
    for (source = 0u; source < INSTRUMENT_SLOT_COUNT; source++) {
        const uint8_t bit = (uint8_t)(1u << source);
        const uint8_t own = (uint8_t)((changed_slots & bit) != 0u);
        Lfo *lfo = instrumentManager_runtimeLfo(source);
        const ModulationNode *velocity = &velocityModulators[source];
        uint8_t pair;
        uint8_t clear;

        for (pair = 0u; pair < 2u; pair++) {
            const instrument_lfo_target_adapter_t *adapter =
                &lfo_descriptor_targets[source][pair];

            clear = (uint8_t)(own ||
                instrumentManager_installedTouches(
                    &lfo_installed_targets[source][pair], changed_slots,
                    effect_changed));
            if (clear) {
                instrumentManager_restoreLfoSupplementalTarget(source, pair);
                if (lfo)
                    modNode_clearDestination(pair ? &lfo->modTarget2
                                                  : &lfo->modTarget);
                rebind = (uint8_t)(rebind | bit);
            }
            if (adapter->active && adapter->slot < INSTRUMENT_SLOT_COUNT &&
                (changed_slots & (uint8_t)(1u << adapter->slot)) != 0u)
                rebind = (uint8_t)(rebind | bit);
        }
        clear = (uint8_t)(own ||
            instrumentManager_installedTouches(
                &velocity_installed_targets[source], changed_slots,
                effect_changed));
        if (velocity->destinationMode == MOD_NODE_DEST_DIRECT_PARAMETER &&
            instrumentParam_isVoiceParameter(velocity->destination) &&
            instrumentParam_slot(velocity->destination) < INSTRUMENT_SLOT_COUNT &&
            (changed_slots &
             (uint8_t)(1u << instrumentParam_slot(velocity->destination))) != 0u)
            clear = 1u;
        if (clear) {
            instrumentManager_restoreVelocitySupplementalTarget(source);
            modNode_clearDestination(&velocityModulators[source]);
            rebind = (uint8_t)(rebind | bit);
        }
    }
    return (uint8_t)(rebind | changed_slots);
}

/*
 * Reset one slot's runtime type from a caller-selected Scene (S077 P2 §2.1).
 *
 * What: identical to instrumentManager_resetRuntimeSlot() but resolves the
 * incoming tagged type from scene_index instead of scene_getActiveIndex().
 * Why: the per-track single-voice apply commits a slot whose played Scene may
 * differ from the global active Scene, so the runtime type shadow must follow
 * that played Scene. Inputs: slot 0..5 and a resident Scene index. Output: that
 * slot's tagged runtime member is cleared and reinitialized to the Scene's
 * type. Affiliates: instrumentManager_resetRuntimeSlot() (active-Scene wrapper),
 * instrumentManager_slotType().
 */
void instrumentManager_resetRuntimeSlotFromScene(uint8_t slot,
                                                 uint8_t scene_index)
{
    const kit_instrument_slot_t *incoming;

    if (slot >= INSTRUMENT_SLOT_COUNT)
        return;
    incoming = scene_instrumentSlotConst(scene_index, slot);
    memset(&runtime_slots[slot], 0, sizeof(runtime_slots[slot]));
    runtime_slot_type[slot] =
        incoming ? incoming->type : INSTRUMENT_TYPE_UNKNOWN;
    /*
     * S096 P1 SD11: the slot owns exactly the voice units its incoming type
     * uses (a Tetrakt one; S099 P1: an Advanced type one while its stored fx
     * is on; every other type none). This is the only tagged-member
     * replacement point, so it is the only place units change owner after
     * boot apart from the fx writer. Foreground (the Preset activation
     * worker, between render blocks), as the FxBuffer share callback
     * requires.
     */
    {
        int16_t *const line =
            instrumentManager_slotVoiceUnits(slot, instrumentManager_unitsWanted(incoming));

        if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_TKT)
            Tetrakt_initVoice(instrumentManager_tetraktRuntime(slot), slot, line);
        /* S103 P1: the Katran's second unit is ordinal 1 of the same claim */
        if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_KAT)
            Katran_initVoice(instrumentManager_katranRuntime(slot), slot, line,
                             fxbuf_voiceUnit(slot, 1u));
    }
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM:
        Drum_initVoice(instrumentManager_drumRuntime(slot), slot);
        break;
    case INSTRUMENT_TYPE_SNR:
        Snare_initVoice(instrumentManager_snareRuntime(slot));
        break;
    case INSTRUMENT_TYPE_CYM:
        Cymbal_initVoice(instrumentManager_cymbalRuntime(slot));
        break;
    case INSTRUMENT_TYPE_HAT:
        HiHat_initVoice(instrumentManager_hihatRuntime(slot));
        break;
    case INSTRUMENT_TYPE_ALX:   /* S099 P1 */
    case INSTRUMENT_TYPE_ALK:
        Alkaline_initVoice(instrumentManager_alkalineRuntime(slot));
        break;
    case INSTRUMENT_TYPE_COL:   /* S095 P2 */
    case INSTRUMENT_TYPE_CLX:   /* S099 P1: the Colloid engine (the chorus
                                 * binds at its fx apply) */
        Colloid_initVoice(instrumentManager_colloidRuntime(slot));
        break;
    default:
        break;
    }
    /* S079 P2 fix 4: a rebind opens the slot's gate fade. */
    instrumentManager_gateFade[slot] = 1.0f;
    instrumentManager_gateFadeStep[slot] = 0.0f;
    instrumentManager_gateDuck[slot] = 0u;
    instrumentManager_gateRelease[slot] = 0u;
    instrumentManager_overlayClearSlot(slot);
    /* S099 P1: the mixer's right-block pointer for the incoming type */
    instrumentManager_slotRightUpdate(slot);
}

void instrumentManager_resetRuntimeSlot(uint8_t slot)
{
    /*
     * Reset only the incoming runtime selected by the committed Scene type.
     *
     * This is the only tagged-member replacement point. Input is a zero-based
     * slot after staged SceneData commit and outgoing target teardown. Output
     * is one cleared and fully initialized engine object with stopped envelopes
     * and default LFO nodes; Preset then applies descriptor/Morph values. Other
     * slots are deliberately untouched so a Scene worker can rebuild safely.
     */
    instrumentManager_resetRuntimeSlotFromScene(slot, scene_getActiveIndex());
}

/*
 * Source slots whose LFO must re-apply on the next block (S101 P2 A1).
 *
 * What:       bit s: an ordinary write (menu, automation ramp, Morph apply,
 *             Kit load: instrumentManager_noteRuntimeValueChanged()) refreshed
 *             the base of a descriptor target that source slot s's LFO
 *             modulates, so the target now holds the unmodulated base.
 * Why:        the staggered control (modNode_controlBlock()) dispatches the
 *             LFOs every other block. Without this the block between would
 *             render such a target unmodulated: an automated or morphed
 *             parameter under an LFO would flip between modulated and
 *             unmodulated every block.
 * RAM:        1 B (S101 P2, listed for sign-off in the log).
 * Accessors:  instrumentManager_noteRuntimeValueChanged() (sets),
 *             instrumentManager_reapplyDirtyLfos(),
 *             instrumentManager_dispatchRuntimeLfos() (clear).
 */
static uint8_t instrumentManager_lfoDirty;

void instrumentManager_reapplyDirtyLfos(void)
{
    uint8_t slot;
    const uint8_t dirty = instrumentManager_lfoDirty;

    /* S101 P2 A1: see instrumentManager_lfoDirty. Slot order, as the full
     * dispatch, so a shared target ends on the same writer. */
    if (!dirty)
        return;
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        if (lfo && (dirty & (1u << slot)))
            lfo_reapplyValue(lfo, slot);
    }
    instrumentManager_lfoDirty = 0u;
}

void instrumentManager_dispatchRuntimeLfos(uint8_t steps)
{
    uint8_t slot;

    /*
     * Dispatch one LFO block for every current runtime slot.
     *
     * Inputs: active Scene slot assignments and each slot's current runtime
     * LFO. Output: direct ModulationNode destinations and supplemental/Scene
     * LFO targets update exactly once per audio block. This belongs here
     * instead of mixer.c so mixer does not duplicate the type-to-instance
     * routing table.
     * S101 P2 A1: once per control run (every other block); `steps` is the
     * number of blocks the phase owes (lfo_stepBlock() for the extra one).
     */
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        if (lfo) {
            if (steps > 1u)
                lfo_stepBlock(lfo);
            lfo_dispatchNextValue(lfo, slot);
        }
    }
    instrumentManager_lfoDirty = 0u;
}

void instrumentManager_recalcRuntimeLfoSync(void)
{
    uint8_t slot;

    /*
     * Recalculate synced LFO rates for current slot runtime instances.
     *
     * Inputs: tempo/sync state read by lfo_calcPhaseInc(). Output: each
     * active slot's current instrument LFO receives a refreshed phaseInc. This
     * replaces lfo.c's fixed global list so synced LFOs continue to work after
     * an instrument type is loaded into a different slot.
     */
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        if (lfo)
            lfo->phaseInc = lfo_calcPhaseInc(lfo->freq, lfo->sync);
    }
}

void instrumentManager_retriggerRuntimeLfos(uint8_t trigger_track)
{
    uint8_t slot;

    /*
     * Retrigger source LFOs whose retrigger selector matches a track press.
     *
     * Inputs: zero-based trigger track from MIDI/sequencer/voice engine, where
     * track 6 is the alternate trigger for slot 6. Output: every current slot
     * LFO whose retrigger field equals the visible 1-based track receives its
     * phase offset. This cannot stay in lfo.c's old globals because current
     * source LFO ownership now follows loaded instrument types.
     */
    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        /*
         * Guard voice retrigger range to exclude LFO_RETRIGGER_SCENE (S076 P2).
         *
         * What:       only matches retrigger values 1..INSTRUMENT_SLOT_COUNT
         *             (i.e. 1..6, the voice trigger sources). Values 0 (off)
         *             and 7+ (scn, future) are excluded.
         * Why:        trigger_track 6 is the slot-6 alternate/choke trigger.
         *             trigger_track + 1 == 7 == LFO_RETRIGGER_SCENE. Without
         *             this guard, an LFO with retrigger = scn would falsely
         *             retrigger on every slot-6 alternate trigger.
         * Inputs:     lfo->retrigger (uint8_t), trigger_track (uint8_t).
         * Outputs:    phase reset only for voice retrigger matches.
         * Affiliates: LFO_RETRIGGER_SCENE (lfo.h), lfo_retrigger() (lfo.c).
         */
        if (lfo && lfo->retrigger != 0u &&
            lfo->retrigger <= INSTRUMENT_SLOT_COUNT &&
            lfo->retrigger == (uint8_t)(trigger_track + 1u))
            lfo_retriggerPhase(lfo);   /* S104 P1: one-shot delay */
    }
}

uint8_t instrumentManager_runtimePan(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? voice->pan : 64u; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? voice->pan : 64u; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? voice->pan : 64u; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? voice->pan : 64u; }
    case INSTRUMENT_TYPE_ALX:   /* S099 P1 */
    case INSTRUMENT_TYPE_ALK: {
        AlkalineVoice *voice = instrumentManager_alkalineRuntime(slot);
        return voice ? voice->pan : 64u; }
    case INSTRUMENT_TYPE_CLX:   /* S099 P1 */
    case INSTRUMENT_TYPE_COL: {   /* S095 P2: the mixer's per-slot pan (C-D11) */
        ColloidVoice *voice = instrumentManager_colloidRuntime(slot);
        return voice ? voice->pan : 64u; }
    case INSTRUMENT_TYPE_TKT: {   /* S096 P1: the voice pan, the L-R balance (plan §2) */
        TetraktVoice *voice = instrumentManager_tetraktRuntime(slot);
        return voice ? voice->pan : 64u; }
    case INSTRUMENT_TYPE_KAT: {   /* S103 P1: the mixer's per-slot pan */
        KatranVoice *voice = instrumentManager_katranRuntime(slot);
        return voice ? voice->pan : 64u; }
    default:
        return 64u;
    }
}

/*
 * Read the tagged runtime channel volume for one render slot.
 *
 * Mirrors instrumentManager_runtimePan(): resolve the slot's current runtime
 * type, borrow that engine member, and read its vol field. An unknown type or
 * missing instance returns 0.0f; such a slot renders silence in
 * instrumentManager_calcSlotSyncBlock(), so no audible path depends on the
 * fallback. Contract and clients: InstrumentManager.h.
 */
float instrumentManager_runtimeVolume(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? voice->vol : 0.0f; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? voice->vol : 0.0f; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? voice->vol : 0.0f; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? voice->vol : 0.0f; }
    case INSTRUMENT_TYPE_ALX:   /* S099 P1 */
    case INSTRUMENT_TYPE_ALK: {
        AlkalineVoice *voice = instrumentManager_alkalineRuntime(slot);
        return voice ? voice->vol : 0.0f; }
    case INSTRUMENT_TYPE_CLX:   /* S099 P1 */
    case INSTRUMENT_TYPE_COL: {   /* S095 P2 */
        ColloidVoice *voice = instrumentManager_colloidRuntime(slot);
        return voice ? voice->vol : 0.0f; }
    case INSTRUMENT_TYPE_TKT: {   /* S096 P1 */
        TetraktVoice *voice = instrumentManager_tetraktRuntime(slot);
        return voice ? voice->vol : 0.0f; }
    case INSTRUMENT_TYPE_KAT: {   /* S103 P1 */
        KatranVoice *voice = instrumentManager_katranRuntime(slot);
        return voice ? voice->vol : 0.0f; }
    default:
        return 0.0f;
    }
}

/*
 * Read one slot's current engine run mode (S088 P0 §3 Layer 2d).
 *
 * What:       returns voice->runMode for the engine that occupies the slot;
 *             0 (rst) for an unknown type or a missing instance.
 * Why:        the cutoff writer needs the mode too (it must not jump g in
 *             fre/itp); one accessor keeps that decision identical to the
 *             per-block recalc's rule.
 * Inputs:     slot (0..5).  Outputs: OSC_RUN_* (0..2).
 * Accessors:  instrumentManager_recalcSlotFilter(),
 *             IM_SPECIAL_FILTER_FREQ.
 * Affiliates: the four engine structs' runMode; OSC_RUN_RST.
 */
static uint8_t instrumentManager_slotRunMode(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? voice->runMode : (uint8_t)OSC_RUN_RST; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? voice->runMode : (uint8_t)OSC_RUN_RST; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? voice->runMode : (uint8_t)OSC_RUN_RST; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? voice->runMode : (uint8_t)OSC_RUN_RST; }
    default:
        return (uint8_t)OSC_RUN_RST;
    }
}

/*
 * Read one slot's voice chain (S089 P2). Contract in InstrumentManager.h.
 *
 * What:       voice->chainType of the engine in the slot; VOICE_CHAIN_DEFAULT
 *             for an unknown type or a missing instance.
 * Why:        same shape as instrumentManager_slotRunMode(), so the chain
 *             decision is read one way everywhere.
 */
uint8_t instrumentManager_slotVoiceChain(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? voice->chainType : (uint8_t)VOICE_CHAIN_DEFAULT; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? voice->chainType : (uint8_t)VOICE_CHAIN_DEFAULT; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? voice->chainType : (uint8_t)VOICE_CHAIN_DEFAULT; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? voice->chainType : (uint8_t)VOICE_CHAIN_DEFAULT; }
    default:
        return (uint8_t)VOICE_CHAIN_DEFAULT;
    }
}

void instrumentManager_recalcSlotFilter(uint8_t slot)
{
    /*
     * Recalculate the current slot instrument's filter coefficients.
     *
     * Inputs: zero-based slot. Output: the active runtime filter for that
     * slot/type receives SVF_recalcFreq(). This small dispatcher is kept here
     * rather than folded into mixer.c because filter ownership depends on the
     * instrument currently loaded into the slot, not on the physical voice
     * number.
     *
     * S088 P0 §3 Layer 2d: when the slot's engine is in fre or itp the filter
     * state is kept, so the coefficient is slewed (SVF_recalcFreqSlew()) to
     * avoid a transient; rst keeps the original instant SVF_recalcFreq().
     * The cost is the same one fastTan per block on either path.
     */
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        /* S109: the Drum's coefficient includes the mod envelope's cutoff
         * amount (Drum_recalcFilter(): fre / itp slewed, rst instant, as
         * below; amount 0 is today's g) */
        if (voice)
            Drum_recalcFilter(voice);
        break; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        if (voice) {
            if (voice->runMode != OSC_RUN_RST)
                SVF_recalcFreqSlew(&voice->filter);
            else
                SVF_recalcFreq(&voice->filter);
        }
        break; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        if (voice) {
            if (voice->runMode != OSC_RUN_RST)
                SVF_recalcFreqSlew(&voice->filter);
            else
                SVF_recalcFreq(&voice->filter);
        }
        break; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        if (voice) {
            if (voice->runMode != OSC_RUN_RST)
                SVF_recalcFreqSlew(&voice->filter);
            else
                SVF_recalcFreq(&voice->filter);
        }
        break; }
    default:
        break;
    }
}

/*
 * The Advanced types' table path (S109 P2; S109 P3: phs cmb oct and the
 * Drum's eight folds).
 *
 * What:       the block's control record (AdvFx.h adv_fx_ctl_t) from the
 *             voice, then the type's control (advFxTypes[fxType].control);
 *             the type's render (renderMono / renderStereo). The Alkaline's
 *             hz is osc.freq (set by the async just run: slide and Tuning
 *             in); the Colloid's is 0 (the note formula; its slew is per
 *             oscillator). S109 P3: form (the Alkaline always 1; the Colloid
 *             1 in a mono route, rte a filter type, where its two outputs are
 *             the same signal: the one-channel forms; 0 under str), slew (the
 *             Colloid's slw: the shifter's glide), trig (the voice's fxTrig,
 *             read and cleared here: a note started since the last block).
 * Why:        noinline: the record and the indirect call stay out of
 *             instrumentManager_calcSlotAsync() and mixer_calcNextSampleBlock()
 *             (where the sync renders are inlined): those two only gain a
 *             byte test and a call, so LTO's inlining and cloning around
 *             them do not move (S086 F1; measured: with the record inline,
 *             Drum_calcVoiceAsync() changed clone and grew 3 a block).
 * Context:    render (the slot's async / sync), only while fxType is a
 *             table type (> ADV_FX_CHORUS).
 */
static __attribute__((noinline)) void instrumentManager_advFxControlAlk(AlkalineVoice *alk)
{
    const adv_fx_ctl_t ctl = { alk->osc.freq, alk->fxDepth, alk->fxRate, alk->fxMix,
                               Alkaline_isQuiet(alk), alk->vcaDrive, alk->note,
                               alk->osc.midiFreq, 1u, 0u, alk->fxTrig };

    alk->fxTrig = 0u;
    advFx_type(alk->fxType)->control(alk->choUnit, &ctl);
}

static __attribute__((noinline)) void instrumentManager_advFxControlCol(ColloidVoice *col)
{
    const adv_fx_ctl_t ctl = { 0.0f, col->fxDepth, col->fxRate, col->fxMix,
                               Colloid_isQuiet(col), 0u, col->note, col->osc.midiFreq,
                               (uint8_t)(col->route != COL_RTE_STR && col->route < COL_RTE_COUNT),
                               col->slew, col->fxTrig };

    col->fxTrig = 0u;
    advFx_type(col->fxType)->control(col->choUnit, &ctl);
}

static __attribute__((noinline)) void instrumentManager_advFxRenderAlk(AlkalineVoice *alk,
                                                                        int16_t *buf)
{
    advFx_type(alk->fxType)->renderMono(alk->choUnit, buf, alk->right);
}

static __attribute__((noinline)) void instrumentManager_advFxRenderCol(ColloidVoice *col,
                                                                        int16_t *buf)
{
    advFx_type(col->fxType)->renderStereo(col->choUnit, buf, col->right, BBD_SRC_LR);
}

/*
 * itp crossfade slot queries (S088 P0 §3 Layer 3b; contract in the header).
 *
 * What:       read snapshot.active from the engine that currently occupies the
 *             slot. Unknown types and missing instances report 0.
 * Why:        one place resolves the tagged slot's engine struct, so mixer.c
 *             and the engine triggers do not duplicate the type switch.
 * Inputs:     slot, or the triggering slot to exclude.
 * Outputs:    0/1; the active fade count; the availability flag.
 * Accessors:  mixer_calcNextSampleBlock() and the four engine triggers.
 * Affiliates: OscCarrierSnapshot; OSC_WAVE_INTERP_MAX_ACTIVE.
 */
uint8_t instrumentManager_slotHasActiveItpFade(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? voice->snapshot.active : 0u; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? voice->snapshot.active : 0u; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? voice->snapshot.active : 0u; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? voice->snapshot.active : 0u; }
    default:
        return 0u;
    }
}

uint8_t instrumentManager_activeItpFadeCount(void)
{
    uint8_t slot;
    uint8_t count = 0u;

    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++)
        count = (uint8_t)(count + instrumentManager_slotHasActiveItpFade(slot));
    return count;
}

uint8_t instrumentManager_itpFadeSlotAvailable(uint8_t exclude_slot)
{
    uint8_t slot;
    uint8_t count = 0u;

    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        if (slot == exclude_slot)
            continue;
        count = (uint8_t)(count + instrumentManager_slotHasActiveItpFade(slot));
    }
    /*
     * S095 P1 (plan §5.7): one slot fewer while an Effect feed runs; a fade
     * already running keeps its slot until it ends (<= 132 samples), the
     * accepted residual of D19.
     */
    return (uint8_t)(count < (uint8_t)(OSC_WAVE_INTERP_MAX_ACTIVE -
                                       effects_feedSlotLock()));
}

void instrumentManager_calcSlotAsync(uint8_t slot)
{
    /*
     * Run the current slot instrument's control-rate block.
     *
     * Inputs: zero-based render slot. Output: exactly one engine async
     * function advances the active runtime instance. This is the mixer-facing
     * half of dynamic Instrument Load; without it the menu/storage assignment
     * would change SceneData while the audio path kept calculating the old
     * fixed instrument engines.
     */
    /*
     * S079 P2 fix 4: roll fill gate fade. Consume a pending duck request, then
     * advance the per-block ramp. When no fade runs the step is 0 and the gain
     * stays 1.0; the multiply cost is paid in the mixer every block either way.
     */
    if (instrumentManager_gateDuck[slot]) {
        instrumentManager_gateDuck[slot] = 0u;
        instrumentManager_gateFade[slot] = 1.0f;
        instrumentManager_gateFadeStep[slot] =
            instrumentManager_gateFadeStepRate;
    }
    if (instrumentManager_gateFadeStep[slot] > 0.0f) {
        instrumentManager_gateFade[slot] -=
            instrumentManager_gateFadeStep[slot];
        if (instrumentManager_gateFade[slot] <= 0.0f) {
            instrumentManager_gateFade[slot] = 0.0f;
            instrumentManager_gateFadeStep[slot] = 0.0f;
        }
    }
    /* S096 P3 C1: a pending gate release closes the Colloid's gate before
     * its async (other types ignore it, Q2) */
    if (instrumentManager_gateRelease[slot]) {
        const uint8_t req = instrumentManager_gateRelease[slot];

        instrumentManager_gateRelease[slot] = 0u;
        if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL)
            Colloid_gateRelease(instrumentManager_colloidRuntime(slot),
                                (uint8_t)(req == 2u));
    }
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM:
        Drum_calcVoiceAsync(instrumentManager_drumRuntime(slot), AMP_EG_SYNC);
        break;
    case INSTRUMENT_TYPE_SNR:
        Snare_calcAsyncVoice(instrumentManager_snareRuntime(slot));
        break;
    case INSTRUMENT_TYPE_CYM:
        Cymbal_calcAsyncVoice(instrumentManager_cymbalRuntime(slot));
        break;
    case INSTRUMENT_TYPE_HAT:
        HiHat_calcAsyncVoice(instrumentManager_hihatRuntime(slot));
        break;
    case INSTRUMENT_TYPE_ALX: {   /* S099 P1 (P-E): the Advanced Alkaline */
        /*
         * S099 P1 (P-E): the Advanced Alkaline: the Alkaline's control, then
         * the chorus's (S099 P2: the tone fixed at BBD_ALK_TONE, the BBD
         * drive the post-filter drive vcaDrive, the width from dpt,
         * BBD_ALK_WIDTH(); the cbw cdv cwd rows are gone). The quiet count
         * follows Alkaline_isQuiet() (gate closed, OTA current
         * below 1e-7 A).
         */
        AlkalineVoice *const alk = instrumentManager_alkalineRuntime(slot);

        Alkaline_calcVoiceAsync(alk);
        /* S109 P2: chr keeps its direct call (the Advanced slot's dearest
         * type: its cost must not move); the other types through the table
         * (advFxTypes[], AdvFx.c), hz the voice's sounding pitch, set by the
         * async just run (the comb's tuning). fxType != off exactly while
         * choUnit is bound (instrumentManager_advFxBind()). */
        if (alk->fxType == ADV_FX_CHORUS) {
            bbdChorus_control(alk->choUnit, alk->fxDepth, alk->fxRate,
                              alk->fxMix, alk->vcaDrive,
                              BBD_ALK_WIDTH(alk->fxDepth), Alkaline_isQuiet(alk));
        } else if (alk->fxType != ADV_FX_OFF) {
            instrumentManager_advFxControlAlk(alk);
        }
        break; }
    case INSTRUMENT_TYPE_ALK:   /* S093 P4: control rate; the audio loop is the sync block */
        Alkaline_calcVoiceAsync(instrumentManager_alkalineRuntime(slot));
        break;
    case INSTRUMENT_TYPE_CLX: {   /* S099 P1: the Advanced Colloid: the Colloid's
                                   * control, then the chorus's */
        /*
         * S099 P1: the Advanced Colloid: the Colloid's control, then the
         * chorus's (the LFO, the sweep, the read plans, the coefficients and
         * gains, the quiet count; bbdChorus_control(), noinline, flash). With
         * fx off there is no unit and no chorus work: a mode (constant CPU);
         * the slot is budgeted for chorus on, L-R. The Colloid has no cbw,
         * cdv or cwd row: its wet cutoff is BBD_COL_TONE (9 kHz, by ear), no
         * BBD drive, the Juno's inverted sweep (width 127).
         */
        ColloidVoice *const col = instrumentManager_colloidRuntime(slot);

        Colloid_calcVoiceAsync(col);
        /* S109 P2: chr direct, the other types through the table (as the
         * Alkaline's above); hz 0: the comb takes the note formula from note
         * and midiFreq (the Colloid's slew is per oscillator) */
        if (col->fxType == ADV_FX_CHORUS) {
            bbdChorus_control(col->choUnit, col->fxDepth, col->fxRate,
                              col->fxMix, 0u, 127u, Colloid_isQuiet(col));
        } else if (col->fxType != ADV_FX_OFF) {
            instrumentManager_advFxControlCol(col);
        }
        break; }
    case INSTRUMENT_TYPE_COL:   /* S095 P2: control rate; the audio loops are the sync block */
        Colloid_calcVoiceAsync(instrumentManager_colloidRuntime(slot));
        break;
    case INSTRUMENT_TYPE_TKT:   /* S096 P1: control rate; the audio loops are the sync block */
        Tetrakt_calcVoiceAsync(instrumentManager_tetraktRuntime(slot));
        break;
    case INSTRUMENT_TYPE_KAT:   /* S103 P1: control rate; the audio loops are the sync block */
        Katran_calcVoiceAsync(instrumentManager_katranRuntime(slot));
        break;
    default:
        break;
    }
}

void instrumentManager_calcSlotSyncBlock(uint8_t slot, int16_t *buf,
                                         uint8_t size)
{
    /*
     * Render the current slot instrument into one mono, pre-volume block.
     *
     * Inputs: zero-based render slot, output buffer, and block size. Output:
     * the selected engine writes a mono voice block WITHOUT channel volume, or
     * silence for unknown slot/type. Mixer remains responsible for decimation
     * (only for slots where instrumentManager_slotUsesSrr() is set),
     * channel volume (instrumentManager_runtimeVolume(), Session 072 step 2),
     * pan, routing, and slider interpolation after this call. The pre-volume
     * block is also the FX-send tap point from Phase 5 step 5 onward.
     */
    if (!buf)
        return;
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM:
        Drum_calcVoiceSyncBlock(instrumentManager_drumRuntime(slot), buf, size);
        break;
    case INSTRUMENT_TYPE_SNR:
        Snare_calcSyncBlockVoice(instrumentManager_snareRuntime(slot), buf, size);
        break;
    case INSTRUMENT_TYPE_CYM:
        Cymbal_calcSyncBlockVoice(instrumentManager_cymbalRuntime(slot), buf, size);
        break;
    case INSTRUMENT_TYPE_HAT:
        HiHat_calcSyncBlockVoice(instrumentManager_hihatRuntime(slot), buf, size);
        break;
    case INSTRUMENT_TYPE_ALX: {   /* S099 P1 (P-E): the Advanced Alkaline */
        /*
         * S099 P1 (P-E): the Advanced Alkaline: the Alkaline's mono block,
         * then the chorus's mono-in form (bbdChorus_renderAlkaline(): the dry
         * copied to voice->right, tap L in place on buf, tap R on right). With
         * the chorus on, instrumentManager_slotRight() returns right and the
         * mixer takes its existing stereo path for the slot (no mixer change);
         * with it off the slot stays mono.
         */
        AlkalineVoice *const alk = instrumentManager_alkalineRuntime(slot);

        Alkaline_calcVoiceSyncBlock(alk, buf, size);
        /* S109 P2: chr direct, the other types' mono-in form by the table */
        if (alk->fxType == ADV_FX_CHORUS)
            bbdChorus_renderAlkaline(alk->choUnit, buf, alk->right);
        else if (alk->fxType != ADV_FX_OFF)
            instrumentManager_advFxRenderAlk(alk, buf);
        break; }
    case INSTRUMENT_TYPE_ALK:
        /*
         * S093 P4: Alkaline_calcVoiceAsync() (control rate: pitch, MEG,
         * accent network, expo, VEG, prewarp, setNet; about 915 instructions
         * per block, no libm) and Alkaline_calcVoiceSyncBlock() (the fused
         * oscillator + B2R loop, 213 per sample, and the slow network chunk).
         * Both are noinline (AlkalineVoice.h l. 106-107): LTO must not
         * inline them into mixer_calcNextSampleBlock() (S086 F1 register
         * pressure).
         */
        Alkaline_calcVoiceSyncBlock(instrumentManager_alkalineRuntime(slot), buf, size);
        break;
    case INSTRUMENT_TYPE_COL:
        /*
         * S095 P2: Colloid_calcVoiceAsync() (control rate: envelopes, pitch
         * and glide, every oscillator's increment, row and stereo position,
         * both filters' coefficient ramps) and Colloid_calcVoiceSyncBlock()
         * (the oscillator pair loops, ITCM, then the filter/output loop).
         * buf receives the left block; the right block stays in the voice
         * for the mixer (instrumentManager_slotRight()). Both are noinline
         * (ColloidVoice.h): LTO must not inline them into
         * mixer_calcNextSampleBlock() (S086 F1 register pressure).
         */
        Colloid_calcVoiceSyncBlock(instrumentManager_colloidRuntime(slot), buf, size);
        break;
    case INSTRUMENT_TYPE_CLX: {   /* S099 P1: the Advanced Colloid */
        /*
         * S099 P1: the Advanced Colloid: the Colloid's block (left into buf,
         * right into voice->right), then the chorus pass in place on both
         * (bbdChorus_renderColloid(): L-R two side passes, mid the mid form;
         * DRAFT_ADVANCED_BBD_CHORUS.md §2; S099 P2: chosen by the route, no
         * csr row). Pre-volume and pre-pan,
         * as the mixer expects; the mixer's stereo path reads right through
         * instrumentManager_slotRight() as for a Colloid.
         */
        ColloidVoice *const col = instrumentManager_colloidRuntime(slot);

        Colloid_calcVoiceSyncBlock(col, buf, size);
        if (col->fxType == ADV_FX_CHORUS)
            /* S099 P2: the source follows the route: L-R with the stereo
             * filters (rte str), mid with a mono serial route */
            bbdChorus_renderColloid(col->choUnit, buf, col->right,
                                    (col->route == COL_RTE_STR || col->route >= COL_RTE_COUNT)
                                        ? BBD_SRC_LR : BBD_SRC_MID);
        else if (col->fxType != ADV_FX_OFF)   /* S109 P2: the other types' stereo form */
            instrumentManager_advFxRenderCol(col, buf);
        break; }
    case INSTRUMENT_TYPE_TKT:
        /*
         * S096 P1: Tetrakt_calcVoiceAsync() (control: the layers' stages,
         * pitches and binds, tone ramps, drive, gains, SRR, W2; the space
         * stage) and Tetrakt_calcVoiceSyncBlock() (per layer the post
         * loop, which reads the bound sample itself since S096 P1 §19; the
         * space stage and the pack). buf receives the left block;
         * the right block stays in the voice (instrumentManager_slotRight()).
         * Both are noinline (TetraktVoice.h).
         */
        Tetrakt_calcVoiceSyncBlock(instrumentManager_tetraktRuntime(slot), buf, size);
        break;
    case INSTRUMENT_TYPE_KAT:
        /*
         * S103 P1: Katran_calcVoiceAsync() (control: run, kick, the patch
         * LFO, the chaos envelopes, the oscillators' rows and increments, the
         * delay times, the filters' coefficient ramps) and
         * Katran_calcVoiceSyncBlock() (the delay reads, OSC B, per core OSC A
         * and the core loop, then the output stage). buf receives the left
         * block; the right block stays in the voice (instrumentManager_
         * slotRight()). Both are noinline and the object is -fno-lto
         * (KatranVoice.h; Makefile), so the mixer's loops do not move
         * (S101 P3 §4; gate G-CPU3).
         */
        Katran_calcVoiceSyncBlock(instrumentManager_katranRuntime(slot), buf, size);
        break;
    default:
        memset(buf, 0, size * sizeof(buf[0]));
        break;
    }
}

uint8_t instrumentManager_slotUsesSrr(uint8_t slot)
{
    /*
     * Each type's default voice chain ends in SRR (S089 P0). Both chains of
     * the four types (T+D and the S089 P2 WFd chain, which keeps the full
     * post-chain) include SRR, so the answer does not depend on chainType
     * yet; a future chain without SRR adds its test here
     * (instrumentManager_slotVoiceChain()). Unknown/empty slots and new types
     * default to 0.
     */
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM:
    case INSTRUMENT_TYPE_SNR:
    case INSTRUMENT_TYPE_CYM:
    case INSTRUMENT_TYPE_HAT:
        /*
         * S101 P3: the Spc chain has no SRR (its srt row is the space's
         * tone). A drum-family slot has a right block exactly while its Spc
         * chain holds its unit (instrumentManager_slotRightUpdate()), so the
         * one table read the mixer already makes answers it: decided by the
         * chain, never by a value, so the worst case stays constant. (A
         * chain lookup here, inlined into the mixer, grew the SRR loop
         * 10 -> 11; S101_P3_IMPLEMENTATION.md §4.)
         */
        return (uint8_t)(instrumentManager_rightBlock[slot] == 0);
    default:
        return 0u;
    }
}

/*
 * The slot's right output block (S095 P2; S099 P1: the pointer table).
 * Contract: InstrumentManager.h.
 */
const int16_t *instrumentManager_slotRight(uint8_t slot)
{
    return (slot < INSTRUMENT_SLOT_COUNT) ? instrumentManager_rightBlock[slot] : 0;
}

/*
 * Whether an instrument cell has no effect now (S095 P2). Contract:
 * InstrumentManager.h.
 */
uint8_t instrumentManager_cellInactive(uint8_t slot, const ParamDescriptor *descriptor)
{
    const ColloidVoice *voice;

    /* S099 P1: the Advanced Alkaline's own chorus rows */
    if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_ALX) {
        const AlkalineVoice *alk = instrumentManager_alkalineRuntime(slot);

        return alk ? alkalineParameters_cellInactive(alk, descriptor) : 0u;
    }
    /* S103 P1 / S105 P1 A8: Katran's dimmed cells (katranParameters_cellInactive():
     * dmp while neither oscillator is buf; each pos and wav by its own
     * oscillator's type) */
    if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_KAT) {
        const KatranVoice *kat = instrumentManager_katranRuntime(slot);

        return kat ? katranParameters_cellInactive(kat, descriptor) : 0u;
    }
    /*
     * S109: the drum family's chain-dependent cells. Under Spc the SRR is off
     * (instrumentManager_slotUsesSrr()), so instrument_decimation (srt) has no
     * effect; in T+D and WFd the Spc tone (spc_tone) has none. Keyed by the
     * binding kind and the file key, as menu_spaceRole().
     */
    if (descriptor) {
        const instrument_type_t e = instrumentManager_typeEngine(instrumentManager_slotType(slot));

        if (e == INSTRUMENT_TYPE_DRM || e == INSTRUMENT_TYPE_SNR ||
            e == INSTRUMENT_TYPE_CYM || e == INSTRUMENT_TYPE_HAT) {
            const uint8_t spc = (uint8_t)(instrumentManager_slotVoiceChain(slot) ==
                                          VOICE_CHAIN_SPACE);

            if (descriptor->runtime.kind == INSTRUMENT_BIND_SLOT_DECIMATION)
                return spc;
            if (strcmp(descriptor->file_key, "spc_tone") == 0)
                return (uint8_t)!spc;
            return 0u;
        }
    }
    if (!descriptor ||
        instrumentManager_typeEngine(instrumentManager_slotType(slot)) != INSTRUMENT_TYPE_COL)
        return 0u;
    voice = instrumentManager_colloidRuntime(slot);
    return voice ? colloidParameters_cellInactive(voice, descriptor) : 0u;
}

/*
 * Whether a target is a Tetrakt velocity group (S096 P1 SD3). Contract:
 * InstrumentManager.h.
 */
uint8_t instrumentManager_targetIsVelocityGroup(uint16_t target)
{
    if (!instrumentParam_isVoiceParameter(target) ||
        instrumentManager_slotType(instrumentParam_slot(target)) != INSTRUMENT_TYPE_TKT)
        return 0u;
    return (uint8_t)(tetraktParameters_velocityKind(instrumentParam_local(target)) !=
                     TKT_KIND_NONE);
}

static void instrumentManager_applySlot6AlternateDecay(uint8_t alternate)
{
    const scene_t *scene = scene_getConst(scene_getActiveIndex());
    const kit_instrument_slot_t *slot_state;
    uint8_t base_index = INSTRUMENT_MENU_EMPTY;
    instrument_type_t type;
    SlopeEg2 *ampEg;
    uint16_t value;

    /*
     * Apply slot-6 generated track-7 amp decay for non-Choke instruments.
     *
     * Inputs: alternate is nonzero when visible track 7 triggered slot 6.
     * Output: slot 6's active amplitude envelope decay is swapped to the
     * hidden Scene setting for track 7, or restored to the current base/morph
     * amp_envelope_decay value for track 6. Choke instruments such as HiHat
     * are excluded because their descriptor-owned `_choke` parameters already
     * maintain separate runtime decay caches.
     */
    if (!scene)
        return;
    slot_state = &scene->kit.instruments[5u];
    type = slot_state->type;
    if (instrumentManager_typeFlags(type) & INSTRUMENT_FLAG_CHOKE)
        return;
    if (!instrumentManager_descriptorIndexByKey(type, "amp_envelope_decay",
                                                &base_index)) {
        return;
    }
    ampEg = instrumentManager_ampEg(5u);
    if (!ampEg)
        return;
    /*
     * Specificity order for generated track-7 decay is step automation, then
     * LFO, then the retained Kit setting. A step value defines the exact
     * trigger-time target, so it intentionally wins over continuous LFO data.
     */
    value = alternate
        ? ((slot6_track7_decay_step_active & 1u)
              ? slot6_track7_decay_step_value[0]
              : (slot6_track7_decay_lfo_active
                    ? slot6_track7_decay_lfo_value
                    : scene->kit.settings.slot6_track7_decay[0]))
        : slot_state->parameter_images.morph_interpolation[base_index];
    if (value > 127u)
        value = 127u;
    slopeEg2_setDecay(ampEg, (uint8_t)value, AMP_EG_SYNC);
}

void instrumentManager_triggerTrack(uint8_t trigger_track, uint8_t note,
                                    uint8_t velocity, uint8_t reset,
                                    uint8_t layers)
{
    uint8_t slot;
    uint8_t alternate_slot6;

    /*
     * Trigger the instrument currently assigned to a visible track.
     *
     * Inputs: zero-based visible trigger track 0..6, note, velocity, reset
     * (the trigger's reset flag) and layers (a Tetrakt layer mask; 0 = the
     * `lon` row, S096 P3).
     * S106 P4: layers bits 6/7 are the trigger flags SEQ_TRIG_HOLD and
     * SEQ_TRIG_LEGATO (sequencer.h). Only the Colloid reads them (the open
     * gate and COL_TRIG_LEGATO); the Tetrakt and its MIDI TX get bits 0..3
     * (SEQ_TRIG_LAYER_MASK); every other engine never sees layers.
     * Output: tracks 0..5 trigger matching storage slots; track 6 triggers
     * slot 6 as the choke/alternate path. Choke instruments receive the
     * alternate selector, while non-Choke slot-6 instruments borrow the hidden
     * generated amp decay for track 7 before triggering.
     */
    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    alternate_slot6 =
        (uint8_t)(slot == 5u && trigger_track == INSTRUMENT_SLOT_COUNT);
    if (slot == 5u)
        instrumentManager_applySlot6AlternateDecay(alternate_slot6);

    /*
     * S079 P2 fix 4: a new trigger restores the slot's gate fade to open. This
     * is the single trigger funnel (sequencer, MIDI, and preview all arrive
     * through voiceControl_triggerNow()), so any retrigger cancels a duck.
     */
    instrumentManager_gateFade[slot] = 1.0f;
    instrumentManager_gateFadeStep[slot] = 0.0f;

    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM:
        Drum_triggerVoice(instrumentManager_drumRuntime(slot), slot,
                          velocity, note);
        break;
    case INSTRUMENT_TYPE_SNR:
        Snare_triggerVoice(instrumentManager_snareRuntime(slot), slot,
                           velocity, note);
        break;
    case INSTRUMENT_TYPE_CYM:
        Cymbal_triggerVoice(instrumentManager_cymbalRuntime(slot), slot,
                            velocity, note);
        break;
    case INSTRUMENT_TYPE_HAT:
        HiHat_triggerVoice(instrumentManager_hihatRuntime(slot), slot,
                           velocity, alternate_slot6, note);
        break;
    case INSTRUMENT_TYPE_ALX:   /* S099 P1 */
    case INSTRUMENT_TYPE_ALK:
        /*
         * S093 P4: the Alkaline needs the triggering track's step length for
         * its gate (7/12 of a step) and ACCENT lane (one step). trigger_track,
         * not slot: track 7 plays slot 5 with its own scale (B-9: the two
         * tracks share one voice's slide latch and gate). The platform part
         * (LFO retrigger, velocity nodes) runs inside Alkaline_triggerVoice()
         * for `slot`, as in Drum_triggerVoice(). The slot-5 alternate decay
         * above finds no amp_envelope_decay row and does nothing.
         */
        Alkaline_triggerVoice(instrumentManager_alkalineRuntime(slot), slot,
                              velocity, note, seq_trackStepSamples(trigger_track));
        break;
    case INSTRUMENT_TYPE_CLX:   /* S099 P1 */
    case INSTRUMENT_TYPE_COL:
        /*
         * S096 P3 C1: the Colloid gets the triggering track's step length
         * (as the Alkaline) and the trigger's reset flag. A first hit opens a
         * one-step gate (or the length special's window, closed early by
         * TIM3's release request); a roll retrigger keeps the gate. The
         * platform part (LFO retrigger, velocity nodes) runs inside
         * Colloid_triggerVoice() for `slot`; track 7 plays slot 5 with
         * track 7's own step length.
         *
         * S106 P4 (plan §5.2, §5.3): SEQ_TRIG_HOLD (a sus/s-l step, or a key
         * hold) passes the open gate 0x7FFFFFFF as the step length, so the
         * note holds until a release request (13.5 hours of samples at
         * most). SEQ_TRIG_LEGATO adds COL_TRIG_LEGATO to `first`; bit 0
         * (COL_TRIG_FIRST) stays the reset flag. Track 7 on slot 5 carries its
         * own flags; the step length is still the triggering track's.
         */
        Colloid_triggerVoice(instrumentManager_colloidRuntime(slot), slot,
                             velocity, note,
                             ((layers & SEQ_TRIG_HOLD) != 0u)
                                 ? 0x7FFFFFFFu
                                 : seq_trackStepSamples(trigger_track),
                             (uint8_t)((reset ? COL_TRIG_FIRST : 0u) |
                                       (((layers & SEQ_TRIG_LEGATO) != 0u)
                                            ? COL_TRIG_LEGATO : 0u)));
        break;
    case INSTRUMENT_TYPE_TKT:
        /*
         * S096 P1: no step length (one-shot layers that decay). The
         * platform part (LFO retrigger, velocity nodes) runs inside
         * Tetrakt_triggerVoice() for `slot`.
         * S104 P1: track 7 on slot 6 passes its four track-7 decays
         * (instrumentManager_track7LayerDecays()); each restarted layer
         * plays the decay of the track that restarted it, and a T6 trigger
         * keeps a layer a pending T7 trigger also asked for (TetraktVoice.c
         * Tetrakt_triggerVoice()). Track 6 passes NULL. The layer switch is
         * read here, after this step's automation
         * (voiceControl_processPending()).
         */
        /*
         * S096 P3 T1: `layers` (from a MIDI layer note or an overlay repeat)
         * overrides lon for this trigger only; 0 plays lon (after the step's
         * automation). The track's MIDI TX happens here, with the mask that
         * played (one note per layer, decided Q15; finding D3: TIM3's TX ran
         * before the step's lon was drained).
         */
        {
            uint8_t altDecay[SCENE_TRACK7_DECAY_LAYERS];

            if (alternate_slot6)
                instrumentManager_track7LayerDecays(altDecay);
            /* S106 P4: only the layer bits reach the Tetrakt; a sus/s-l/leg
             * step's flags (bits 6/7) would otherwise read as "no layer". */
            Tetrakt_triggerVoice(instrumentManager_tetraktRuntime(slot), slot,
                                 velocity, note,
                                 (uint8_t)(layers & SEQ_TRIG_LAYER_MASK),
                                 alternate_slot6 ? altDecay : NULL);
        }
        midiOut_trackLayers(trigger_track, seq_getTrackPlayedScene(trigger_track),
                            note, velocity,
                            ((layers & SEQ_TRIG_LAYER_MASK) != 0u)
                                ? (uint8_t)(layers & SEQ_TRIG_LAYER_MASK)
                                : instrumentManager_tetraktRuntime(slot)->layerOn);
        break;
    case INSTRUMENT_TYPE_KAT:
        /*
         * S103 P1: a trigger kicks the loop (P§3.2): Katran_triggerVoice()
         * re-arms the run gain, bursts the exciters and swells the feedback;
         * nothing restarts. The platform part (LFO retrigger, velocity nodes)
         * runs inside it for the slot. No step length: Katran has no gate.
         * Track 7 plays slot 5 as an ordinary kick (the slot-5 alternate
         * decay above finds no amp_envelope_decay row).
         */
        Katran_triggerVoice(instrumentManager_katranRuntime(slot), slot,
                            velocity, note);
        break;
    default:
        break;
    }
}

void instrumentManager_requestGateDuck(uint8_t trigger_track)
{
    uint8_t slot;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;

    /*
     * S096 P3 C1: a Colloid's roll window end is a note release.
     *
     * What:       for a Colloid slot the roll fill boundary (fill < 100)
     *             sets the release request instead of the 5 ms output duck.
     * Why:        the duck would cut the release tail the gate now plays
     *             (plan §2.2). Other types keep the S079 duck.
     * Context:    TIM3 (seq_processRollTicks()); runtime_slot_type[] is a byte
     *             read, the request a byte store.
     */
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL) {
        instrumentManager_gateRelease[slot] = 1u;
        return;
    }
    /*
     * S103 P1: a Katran ignores the roll fill boundary's duck. The duck
     * holds the slot's gate fade at 0 until the next trigger (S079 P2 fix
     * 4), which would silence a drone between steps. Katran has no note to
     * end; a roll window's end leaves the loop as it is.
     */
    if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_KAT)
        return;
    instrumentManager_gateDuck[slot] = 1u;
}

float instrumentManager_gateGain(uint8_t slot)
{
    if (slot >= INSTRUMENT_SLOT_COUNT)
        return 1.0f;
    return instrumentManager_gateFade[slot];
}

/*
 * Gate requests and hooks for engines with a note gate (S096 P3 C1).
 *
 * instrumentManager_requestGateRelease(track, brk)
 *   What:     sets the slot's release request (1, or 2 with brk). Context:
 *             TIM3 (the plain-step length window) or foreground (mute).
 *   Affiliates: instrumentManager_calcSlotAsync() (consumer).
 * instrumentManager_renewGate(track)
 *   What:     a roll carried into a new step (voiceControl_resetOnly() ->
 *             the leftover-reset loop of voiceControl_processPending())
 *             renews the Colloid's gate by one step of the track.
 * instrumentManager_changeArm(track) / instrumentManager_changeDecide(track)
 *   What:     the Scene/track change rule (plan §2.1 rule 6): arm when the
 *             track's played Scene changed, decide after the pass that
 *             drained and fired the track's first step in the new Scene.
 *   Accessors: voiceControl_processPending() (masks from seq_takeChangeMasks()).
 * instrumentManager_automationWritten(slot, descriptor, value)
 *   What:     told of every value the drain or a ramp writes
 *             (seq_writeInstrumentAutomation()); a Colloid's sus row with
 *             value 1 marks susSeen.
 *   Why:      finding D5: the drain keeps no record of what it wrote; this is
 *             its single write point.
 * Inputs:     visible track 0..6 (track 6 -> slot 5) or slot 0..5.
 * Context:    foreground except requestGateRelease() (any context).
 * Types:      only INSTRUMENT_TYPE_COL acts; every other type returns.
 */
void instrumentManager_requestGateRelease(uint8_t trigger_track, uint8_t brk)
{
    uint8_t slot;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    instrumentManager_gateRelease[slot] = (uint8_t)(1u + (brk ? 1u : 0u));
}

void instrumentManager_renewGate(uint8_t trigger_track)
{
    uint8_t slot;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL)
        Colloid_gateRenew(instrumentManager_colloidRuntime(slot),
                          seq_trackStepSamples(trigger_track));
}

void instrumentManager_changeArm(uint8_t trigger_track)
{
    uint8_t slot;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL)
        Colloid_changeArm(instrumentManager_colloidRuntime(slot));
}

void instrumentManager_changeDecide(uint8_t trigger_track)
{
    uint8_t slot;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL)
        Colloid_changeDecide(instrumentManager_colloidRuntime(slot));
}

/* The paraphonic hold (S096 P3 C3, plan §4.4): sus holds with the transport
 * stopped while MIDI keys are down. COL only. */
void instrumentManager_setMidiHold(uint8_t slot, uint8_t on)
{
    if (slot >= INSTRUMENT_SLOT_COUNT)
        return;
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL)
        Colloid_setMidiHold(instrumentManager_colloidRuntime(slot),
                            (uint8_t)(on != 0u));
}

/*
 * Does the track's slot hold a Colloid whose note sounds? (S106 P4; plan §4.7
 * R2, §4.8, SD11.)
 *
 * What:       1 when the slot (track 6 -> slot 5) runs the Colloid engine
 *             (col or clx) and its amp envelope is in attack, decay or sustain
 *             (Colloid_isSounding()); 0 for every other type, or a silent or
 *             releasing Colloid.
 * Why:        sustain-mode recording writes s-l for a note-on inside an open
 *             hold only if the previous note still sounds (R2), and a key
 *             hold's overlapping note is legato under the same test. Read
 *             before the new trigger is enqueued, it is the previous note's
 *             stage: the trigger fires only in the next render pass.
 * Context:    main loop (MIDI dispatch, the chromatic keyboard); one byte the
 *             render context writes, read in the same loop.
 * Affiliates: Colloid_isSounding(), midiNoteMode_noteOn().
 */
uint8_t instrumentManager_colloidAmpSounding(uint8_t trigger_track)
{
    uint8_t slot;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return 0u;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) != INSTRUMENT_TYPE_COL)
        return 0u;
    return Colloid_isSounding(instrumentManager_colloidRuntime(slot));
}

/*
 * Apply a slot's pending release now (S106 P4; plan §5.9 rule 2, C1).
 *
 * What:       a release request still waiting for the slot's async
 *             (instrumentManager_gateRelease[]) is taken and, on a Colloid,
 *             applied at once (Colloid_gateRelease(), brk for a forced
 *             request 2); on any other type it is dropped, as the async would.
 * Why:        a key hold's key-up and the next key-down can both be
 *             dispatched before one render pass (midi_service() handles every
 *             buffered message at once; main.c:292). The pass fires the new
 *             trigger first and consumes the release after it
 *             (voiceControl_processPending() step 4, then the slot async), so
 *             the new note's open gate would close in its first block.
 *             Applying the old release before the new trigger is queued keeps
 *             the order the keys had. Clearing it at the trigger instead would
 *             make a zero-length note stick.
 * Race:       TIM3 may store 1 (a window end) between the read and the clear;
 *             that request belonged to the note this key hold replaces, which
 *             is released here anyway. Only the foreground stores 2 (mute). No
 *             PRIMASK is needed, so InstrumentManager.c needs no CMSIS.
 * Context:    main loop only (MIDI dispatch, the overlay, the menu): the
 *             render runs in the same loop and never concurrently, and
 *             Colloid_gateRelease() is a main-loop / render-context entry point
 *             (ColloidVoice.c:2271).
 * Inputs:     visible track 0..6 (track 6 -> slot 5).
 * Affiliates: seq_keyHoldBegin(), instrumentManager_calcSlotAsync() (the
 *             normal consumer), instrumentManager_requestGateRelease().
 */
void instrumentManager_applyPendingRelease(uint8_t trigger_track)
{
    uint8_t slot;
    uint8_t req;

    if (trigger_track > INSTRUMENT_SLOT_COUNT)
        return;
    slot = (trigger_track >= INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(INSTRUMENT_SLOT_COUNT - 1u)
        : trigger_track;
    req = instrumentManager_gateRelease[slot];
    if (req == 0u)
        return;
    instrumentManager_gateRelease[slot] = 0u;
    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL)
        Colloid_gateRelease(instrumentManager_colloidRuntime(slot),
                            (uint8_t)(req == 2u));
}

void instrumentManager_automationWritten(uint8_t slot,
                                         const ParamDescriptor *descriptor,
                                         instrument_param_value_t value)
{
    if (slot >= INSTRUMENT_SLOT_COUNT || !descriptor ||
        instrumentManager_typeEngine(instrumentManager_slotType(slot)) != INSTRUMENT_TYPE_COL)
        return;
    if (colloidParameters_isSustainRow(descriptor))
        Colloid_noteSustainWrite(instrumentManager_colloidRuntime(slot),
                                 (uint8_t)value);
}

static void instrumentManager_writeParameter(Parameter parameter,
                                             instrument_param_value_t value)
{
    ptrValue shaped;

    if (!parameter.ptr)
        return;

    shaped.itg = value;
    shaped.flt = (float)value / 127.0f;

    switch (parameter.type) {
    case TYPE_UINT8:
        *((uint8_t *)parameter.ptr) = (uint8_t)value;
        break;
    case TYPE_UINT32:
        *((uint32_t *)parameter.ptr) = (uint32_t)value;
        break;
    case TYPE_FLT:
    case TYPE_SPECIAL_F:
    case TYPE_SPECIAL_P:
    case TYPE_SPECIAL_FILTER_F:
        *((float *)parameter.ptr) = shaped.flt;
        break;
    default:
        break;
    }
}

static float instrumentManager_pitchModAmount(uint8_t value)
{
    const float val = value / 127.0f;
    return val * val * PITCH_AMOUNT_FACTOR;
}

static instrument_type_t instrumentManager_slotType(uint8_t slot)
{
    /*
     * Resolve the DSP runtime type, not merely the active Scene's stored type.
     *
     * Inputs: zero-based slot. Output: the type whose runtime pool currently
     * owns that slot's sounding state. This indirection is required because
     * Scene selection now swaps patterns immediately but defers instrument
     * parameter/type commits until a quiet envelope or the next trigger.
     */
    if (slot >= INSTRUMENT_SLOT_COUNT)
        return INSTRUMENT_TYPE_UNKNOWN;
    return runtime_slot_type[slot];
}

instrument_type_t instrumentManager_runtimeType(uint8_t slot)
{
    /*
     * Report the type of the currently live tagged runtime member.
     *
     * Inputs: zero-based visible slot. Output: runtime_slot_type rather than
     * active SceneData, so legacy MIDI and other external callers can reject
     * a type-specific field write while a deferred Scene handoff still renders
     * the outgoing engine.
     */
    return instrumentManager_slotType(slot);
}

instrument_type_t instrumentManager_runtimeEngine(uint8_t slot)
{
    /* S099 P1: the live runtime's engine (contract in InstrumentManager.h) */
    return instrumentManager_typeEngine(instrumentManager_slotType(slot));
}

static OscInfo *instrumentManager_osc(uint8_t slot, const char *key)
{
    instrument_type_t type = instrumentManager_slotType(slot);

    if (!key)
        return 0;
    if (type == INSTRUMENT_TYPE_DRM) {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        if (!voice) return 0;
        if (strncmp(key, "osc1_", 5) == 0) return &voice->osc;
        if (strncmp(key, "osc2_", 5) == 0) return &voice->modOsc;
    }
    if (type == INSTRUMENT_TYPE_SNR) {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        if (!voice) return 0;
        if (strncmp(key, "osc1_", 5) == 0) return &voice->osc;
        if (strncmp(key, "noise_", 6) == 0) return &voice->noiseOsc;
    }
    if (type == INSTRUMENT_TYPE_CYM) {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        if (!voice) return 0;
        if (strncmp(key, "osc1_", 5) == 0) return &voice->osc;
        if (strncmp(key, "osc2_", 5) == 0) return &voice->modOsc;
        if (strncmp(key, "osc3_", 5) == 0) return &voice->modOsc2;
    }
    if (type == INSTRUMENT_TYPE_HAT) {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        if (!voice) return 0;
        if (strncmp(key, "osc1_", 5) == 0) return &voice->osc;
        if (strncmp(key, "osc2_", 5) == 0) return &voice->modOsc;
        if (strncmp(key, "osc3_", 5) == 0) return &voice->modOsc2;
    }
    if (instrumentManager_typeEngine(type) == INSTRUMENT_TYPE_ALK) {
        AlkalineVoice *voice = instrumentManager_alkalineRuntime(slot);
        if (!voice) return 0;
        if (strncmp(key, "osc1_", 5) == 0) return &voice->osc;
    }
    if (instrumentManager_typeEngine(type) == INSTRUMENT_TYPE_COL) {   /* S095 P2: the pitch anchor */
        ColloidVoice *voice = instrumentManager_colloidRuntime(slot);
        if (!voice) return 0;
        if (strncmp(key, "osc1_", 5) == 0) return &voice->osc;
    }
    if (type == INSTRUMENT_TYPE_KAT) {   /* S103 P1: OSC A's OscInfo is the osc1_* anchor */
        KatranVoice *voice = instrumentManager_katranRuntime(slot);
        if (!voice) return 0;
        if (strncmp(key, "osc1_", 5) == 0) return &voice->osc;
    }
    return 0;
}

/*
 * Resolve a tagged oscillator selector to the live runtime member (S073 Step 2).
 *
 * What:       maps IM_SPECIAL_OSC_* to the oscillator that the old key-prefix
 *             search would have selected for the slot's live instrument type.
 * Why:        the runtime writer must preserve type-handoff behaviour without
 *             rediscovering the fixed mapping with strncmp().
 * Inputs:     slot and the selector bits from a descriptor tag.
 * Outputs:    borrowed OscInfo pointer, or NULL when that oscillator is not
 *             present on the live runtime type.
 * Accessors:  instrumentManager_writeSpecialRuntime().
 * Affiliates: instrumentManager_osc(), which remains for modulation binding,
 *             and the four tagged parameter tables.
 */
static OscInfo *instrumentManager_oscBySelector(uint8_t slot, uint8_t selector)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        if (!voice) return 0;
        if (selector == IM_SPECIAL_OSC1) return &voice->osc;
        if (selector == IM_SPECIAL_OSC2) return &voice->modOsc;
        return 0; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        if (!voice) return 0;
        if (selector == IM_SPECIAL_OSC1) return &voice->osc;
        if (selector == IM_SPECIAL_OSC_NOISE) return &voice->noiseOsc;
        return 0; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        if (!voice) return 0;
        if (selector == IM_SPECIAL_OSC1) return &voice->osc;
        if (selector == IM_SPECIAL_OSC2) return &voice->modOsc;
        if (selector == IM_SPECIAL_OSC3) return &voice->modOsc2;
        return 0; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        if (!voice) return 0;
        if (selector == IM_SPECIAL_OSC1) return &voice->osc;
        if (selector == IM_SPECIAL_OSC2) return &voice->modOsc;
        if (selector == IM_SPECIAL_OSC3) return &voice->modOsc2;
        return 0; }
    case INSTRUMENT_TYPE_ALX:   /* S099 P1 */
    case INSTRUMENT_TYPE_ALK: {
        AlkalineVoice *voice = instrumentManager_alkalineRuntime(slot);
        if (!voice) return 0;
        if (selector == IM_SPECIAL_OSC1) return &voice->osc;
        return 0; }
    case INSTRUMENT_TYPE_CLX:   /* S099 P1 */
    case INSTRUMENT_TYPE_COL: {   /* S095 P2 */
        ColloidVoice *voice = instrumentManager_colloidRuntime(slot);
        if (!voice) return 0;
        if (selector == IM_SPECIAL_OSC1) return &voice->osc;
        return 0; }
    case INSTRUMENT_TYPE_KAT: {   /* S103 P1: the osc1_* writers (coarse, fine, typ) */
        KatranVoice *voice = instrumentManager_katranRuntime(slot);
        if (!voice) return 0;
        if (selector == IM_SPECIAL_OSC1) return &voice->osc;
        return 0; }
    default:
        return 0;
    }
}

static ResonantFilter *instrumentManager_filter(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? &voice->filter : 0; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? &voice->filter : 0; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? &voice->filter : 0; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? &voice->filter : 0; }
    default:
        return 0;
    }
}

static SlopeEg2 *instrumentManager_ampEg(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? &voice->oscVolEg : 0; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? &voice->oscVolEg : 0; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? &voice->oscVolEg : 0; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? &voice->oscVolEg : 0; }
    default:
        return 0;
    }
}

static DecayEg *instrumentManager_pitchEg(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? &voice->oscPitchEg : 0; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? &voice->oscPitchEg : 0; }
    default:
        return 0;
    }
}

static Distortion *instrumentManager_distortion(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? &voice->distortion : 0; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? &voice->distortion : 0; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? &voice->distortion : 0; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? &voice->distortion : 0; }
    default:
        return 0;
    }
}

static TransientGenerator *instrumentManager_transient(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? &voice->transGen : 0; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? &voice->transGen : 0; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? &voice->transGen : 0; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? &voice->transGen : 0; }
    default:
        return 0;
    }
}

/*
 * The slot's Spc spatializer state (S101 P3).
 *
 * What:       the drum-family voice's VoiceSpace, or NULL for every other type
 *             (and an empty slot).
 * Why:        the row writers store their bytes in it in every chain, and the
 *             voice_chain writer binds its unit.
 * Accessors:  instrumentManager_writeSpecialRuntime(), the slot-decimation
 *             bind, instrumentManager_spaceBind().
 */
static VoiceSpace *instrumentManager_space(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_DRM: {
        DrumVoice *voice = instrumentManager_drumRuntime(slot);
        return voice ? &voice->space : 0; }
    case INSTRUMENT_TYPE_SNR: {
        SnareVoice *voice = instrumentManager_snareRuntime(slot);
        return voice ? &voice->space : 0; }
    case INSTRUMENT_TYPE_CYM: {
        CymbalVoice *voice = instrumentManager_cymbalRuntime(slot);
        return voice ? &voice->space : 0; }
    case INSTRUMENT_TYPE_HAT: {
        HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
        return voice ? &voice->space : 0; }
    default:
        return 0;
    }
}

/*
 * Bind or release a drum-family slot's Spc unit (S101 P3 §6.5).
 *
 * What:       want: the slot claims one voice unit if it owns none
 *             (fxbuf_voiceAcquire(): at most one per slot, so six at most, the
 *             six-Tetrakt ceiling) and binds it (voiceSpace_bind() clears it on
 *             a new pointer; the same pointer keeps the tail). !want: the unit
 *             is released (the share callback may grow the Effect's share) and
 *             the voice falls back to its mono dry ramp. Then the right-block
 *             pointer follows (stereo only while the unit is held).
 * Why:        the Advanced chorus's rule (instrumentManager_advFxBind()): the
 *             unit is held while the stage is selected. The writer runs in the
 *             foreground only: voice_chain is a fixed selector (S101 P3 Q4).
 * Inputs:     slot, want.
 * Context:    foreground (the FxBuffer share callback).
 * Accessors:  the IM_SPECIAL_VOICE_CHAIN writer.
 */
static void instrumentManager_spaceBind(uint8_t slot, uint8_t want)
{
    VoiceSpace *const sp = instrumentManager_space(slot);

    if (!sp)
        return;
    if (want) {
        if (!fxbuf_voiceUnitCount(slot))
            (void)fxbuf_voiceAcquire(slot, 1u);
        voiceSpace_bind(sp, fxbuf_voiceUnit(slot, 0u));
    } else {
        if (fxbuf_voiceUnitCount(slot))
            fxbuf_voiceRelease(slot);
        voiceSpace_bind(sp, 0);
    }
    instrumentManager_slotRightUpdate(slot);
}

/*
 * A slot's fold type (S089 P2). Contract in InstrumentManager.h.
 *
 * What:       the transient generator's stored waveform byte, clamped exactly
 *             as voiceFold_process() clamps it, so the label names the type
 *             that plays.
 */
/* S103 P6: contract in InstrumentManager.h (the Colloid's mono route). */
uint8_t instrumentManager_slotColloidMono(uint8_t slot)
{
    const ColloidVoice *voice;

    if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) != INSTRUMENT_TYPE_COL)
        return 0u;
    voice = instrumentManager_colloidRuntime(slot);
    return (uint8_t)(voice && voice->route != COL_RTE_STR && voice->route < COL_RTE_COUNT);
}

uint8_t instrumentManager_slotFoldType(uint8_t slot)
{
    const TransientGenerator *transient = instrumentManager_transient(slot);

    if (!transient)
        return (uint8_t)VOICE_FOLD_TRI;
    return (transient->waveform < VOICE_FOLD_COUNT)
        ? transient->waveform : (uint8_t)(VOICE_FOLD_COUNT - 1u);
}

uint8_t instrumentManager_slotAdvFxType(uint8_t slot)
{
    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_CLX:
        return instrumentManager_colloidRuntime(slot)->fxType;
    case INSTRUMENT_TYPE_ALX:
        return instrumentManager_alkalineRuntime(slot)->fxType;
    default:
        return (uint8_t)ADV_FX_OFF;
    }
}

static uint8_t instrumentManager_descriptorIndexForPointer(
    uint8_t slot, const ParamDescriptor *descriptor, uint8_t *index_out)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(instrumentManager_slotType(slot));
    uint8_t i;

    /*
     * Recover a descriptor's local index for notification paths.
     *
     * Inputs: slot is the zero-based runtime slot whose value just changed;
     * descriptor is the registry row that was applied. Output: the descriptor's
     * local index when the pointer belongs to the slot's current instrument
     * type. This exists because instrumentManager_writeRuntime() receives a
     * descriptor pointer, while descriptor-backed modulation nodes identify
     * targets with canonical slot+local ids for original-value refresh.
     */
    if (index_out)
        *index_out = INSTRUMENT_MENU_EMPTY;
    if (!entry || !descriptor)
        return 0u;
    for (i = 0u; i < entry->descriptor_count; i++) {
        if (&entry->descriptors[i] == descriptor) {
            if (index_out)
                *index_out = i;
            return 1u;
        }
    }
    return 0u;
}

static void instrumentManager_noteRuntimeValueChanged(
    uint8_t slot, const ParamDescriptor *descriptor,
    instrument_param_value_t value)
{
    uint8_t descriptor_index;
    instrument_param_id_t id;
    instrument_runtime_target_t target;
    instrument_mod_domain_t domain;
    uint8_t source_slot;
    uint8_t pair;

    /*
     * Refresh descriptor-backed modulation baselines/ranges after an ordinary write.
     *
     * Inputs: slot/descriptor identify a live runtime value just changed by a
     * menu edit, morph apply, automation write, or loaded-kit apply, and value
     * is the descriptor-domain value that was applied. Output: active direct
     * ModulationNode targets for the same canonical id recapture their runtime
     * originalValue/range, and LFO descriptor adapters refresh their
     * descriptor-domain base cache. Temporary LFO overlay writes use the quiet
     * runtime writer path and do not call this function, because those writes
     * must not become the next unmodulated base.
     */
    if (!instrumentManager_descriptorIndexForPointer(slot, descriptor,
                                                     &descriptor_index)) {
        return;
    }
    id = instrumentParam_make(slot, descriptor_index);
    if (id != INSTRUMENT_PARAM_INVALID &&
        instrumentManager_resolveModulationTarget(scene_getActiveIndex(), id,
                                                  &target)) {
        modNode_directOriginalValueChanged(id, target.range);
    }
    if (!instrumentManager_descriptorModDomain(slot, descriptor, &domain))
        return;
    if (value < domain.min_value)
        value = domain.min_value;
    else if (value > domain.max_value)
        value = domain.max_value;
    for (source_slot = 0u; source_slot < INSTRUMENT_SLOT_COUNT; source_slot++) {
        for (pair = 0u; pair < 2u; pair++) {
            instrument_lfo_target_adapter_t *adapter =
                &lfo_descriptor_targets[source_slot][pair];
            if (adapter->active && adapter->id == id) {
                adapter->base_value = value;
                /* S101 P2 A1: re-apply this source's LFO next block */
                instrumentManager_lfoDirty |= (uint8_t)(1u << source_slot);
            }
        }
    }
}

static ModulationNode *instrumentManager_lfoModNodeForSlot(uint8_t slot,
                                                           uint8_t target_index)
{
    /*
     * Resolve one source LFO modulation node for one runtime slot and target pair.
     *
     * Inputs: slot is the source voice whose LFO is doing the modulation, and
     * target_index is 0 for pair 1 or 1 for pair 2. Output: the address of the
     * source LFO's destination node, or NULL for an invalid slot/pair. This
     * stays separate from target resolution because source and target slots can
     * differ; lfo_target_voice/lfo_target_param choose the destination, while
     * this helper chooses which node the source LFO dispatch updates.
     */
    if (target_index > 1u)
        return 0;
    {
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        if (!lfo)
            return 0;
        return target_index ? &lfo->modTarget2 : &lfo->modTarget;
    }
}

static void *instrumentManager_waveInterpTarget(
    uint8_t slot, const ParamDescriptor *descriptor)
{
    /*
     * Resolve optional oscillator waveform interpolation state for a target.
     *
     * Inputs: target slot and descriptor. Output: an OscInfo* carried as void*
     * only when the target is an oscillator waveform field; NULL otherwise.
     * ModulationNode owns the interpolation budget, but InstrumentManager owns
     * the instrument-specific osc1/osc2/osc3 mapping, so the affiliation lives
     * here instead of in a hardcoded modulation target table.
     */
    if (!descriptor ||
        descriptor->runtime.parameter_type != TYPE_UINT8 ||
        !strstr(descriptor->file_key, "_wave")) {
        return 0;
    }
    return instrumentManager_osc(slot, descriptor->file_key);
}

static uint8_t instrumentManager_buildModulationRange(
    uint8_t slot,
    const ParamDescriptor *descriptor,
    void *waveInterpTarget,
    mod_node_range_t *range_out)
{
    instrument_mod_domain_t domain;

    /*
     * Build the stable min/max contract for one legacy direct modulation target.
     *
     * Inputs: descriptor metadata and the already resolved optional waveform
     * interpolation affiliate. Output: range_out receives the min/max values
     * ModulationNode uses for direct-pointer backends such as velocity while
     * they still exist. LFO descriptor targets no longer use this path; they
     * use descriptor-domain adapters and instrumentManager_writeRuntime().
     * Eligibility still comes from ParamDescriptor::mod_domain so target
     * browsing and runtime installation agree without dtype guessing.
     */
    if (range_out) {
        range_out->min = 0.f;
        range_out->max = 0.f;
        range_out->valid = 0u;
    }
    if (!descriptor || !range_out ||
        !instrumentManager_descriptorModDomain(slot, descriptor, &domain)) {
        return 0u;
    }

    switch (descriptor->runtime.parameter_type) {
    case TYPE_FLT:
        range_out->min = 0.f;
        range_out->max = 1.f;
        range_out->valid = 1u;
        return 1u;

    case TYPE_SPECIAL_F:
        /*
         * TYPE_SPECIAL_F rows are runtime multiplier overlays. The neutral
         * base is captured by ModulationNode as 1.0f, while this 0..2 range
         * makes LFO amount stable regardless of the edited value that produced
         * the multiplier. Bipolar uses half this width around the captured
         * base; negative/positive clamp at the range edges.
         */
        range_out->min = 0.f;
        range_out->max = 2.f;
        range_out->valid = 1u;
        return 1u;

    case TYPE_UINT8:
        if ((domain.flags & INSTRUMENT_MOD_DOMAIN_DYNAMIC_MAX) &&
            !waveInterpTarget) {
            return 0u;
        }
        range_out->min = (float)domain.min_value;
        range_out->max = (float)domain.max_value;
        range_out->valid = 1u;
        return 1u;

    default:
        return 0u;
    }
}

static uint8_t instrumentManager_resolveModulationTarget(
    uint8_t scene_index,
    instrument_param_id_t id,
    instrument_runtime_target_t *target_out)
{
    const kit_instrument_slot_t *slot;
    const ParamDescriptor *descriptor;
    void *instance;
    uint8_t target_slot;
    uint8_t local;

    /*
     * Resolve a canonical descriptor target into a live runtime pointer.
     *
     * Inputs: scene_index is explicit to match the target validators, id is the
     * target slot+descriptor id stored by SceneData, and target_out receives the
     * resolved runtime target. Output: nonzero only for the active Scene when
     * the target slot's current instrument exposes a morphable, modulatable,
     * direct-offset descriptor. This cannot live in Menu because Menu should not
     * know DSP addresses, and it cannot live in ModulationNode because
     * ModulationNode should receive an already resolved Parameter rather than
     * learning SceneData and instrument registries.
     */
    if (target_out)
        memset(target_out, 0, sizeof(*target_out));
    if (!target_out || scene_index != scene_getActiveIndex())
        return 0u;
    if (!instrumentManager_targetValid(scene_index, id,
                                       INSTRUMENT_TARGET_MODULATION)) {
        return 0u;
    }

    target_slot = instrumentParam_slot(id);
    local = instrumentParam_local(id);
    slot = scene_instrumentSlotConst(scene_index, target_slot);
    if (!slot)
        return 0u;
    /*
     * The Scene's type must be the runtime's type (S106 P5 revisions, the
     * Scene-change crash).
     *
     * What:       no target is resolved while the target slot's live runtime
     *             (runtime_slot_type) holds a different instrument type from
     *             the active Scene's image for that slot.
     * Why:        the descriptor below comes from the Scene's type, but the
     *             pointer is built on the live runtime instance. Between a
     *             Scene switch and the slot's deferred reset (which waits for
     *             the old voice to go quiet), or for a track that plays
     *             another Scene's instrument, the two differ: the pointer
     *             then names a field of the wrong struct (a Colloid fAmount or
     *             Katran bFbK offset is a Tetrakt's delay-line pointer), and a
     *             velocity node stores it raw and writes through it on every
     *             update and restore. The LFO adapters already refuse a
     *             mismatched descriptor at every write
     *             (instrumentManager_lfoAdapterDescriptor()); this closes the
     *             same hole at resolution, for every caller. A refused target
     *             is installed by the rebind that follows the slot's commit.
     */
    if (instrumentManager_slotType(target_slot) != slot->type)
        return 0u;
    descriptor = instrumentManager_descriptor(slot->type, local);
    instance = instrumentManager_runtimeInstance(target_slot);
    if (!descriptor || !instance ||
        descriptor->runtime.kind != INSTRUMENT_BIND_INSTANCE_OFFSET) {
        return 0u;
    }

    target_out->id = id;
    target_out->slot = target_slot;
    target_out->descriptor_index = local;
    target_out->descriptor = descriptor;
    target_out->parameter.ptr =
        (void *)((uint8_t *)instance + descriptor->runtime.offset);
    target_out->parameter.type = descriptor->runtime.parameter_type;
    target_out->waveInterpTarget =
        instrumentManager_waveInterpTarget(target_slot, descriptor);
    if (!instrumentManager_descriptorModDomain(target_slot, descriptor,
                                               &target_out->domain)) {
        return 0u;
    }
    if (!instrumentManager_buildModulationRange(target_slot, descriptor,
                                                target_out->waveInterpTarget,
                                                &target_out->range)) {
        return 0u;
    }
    return (uint8_t)(target_out->parameter.ptr != 0);
}

/*
 * Refresh the modulation domains of a slot's wave rows (S087 stage B).
 *
 * What:       for every active LFO adapter whose target is `slot` and whose
 *             descriptor has INSTRUMENT_MOD_DOMAIN_DYNAMIC_MAX, recompute the
 *             adapter's domain with instrumentManager_descriptorModDomain()
 *             and clamp its base_value; then, for every such descriptor row,
 *             refresh a live direct ModulationNode target with
 *             modNode_directOriginalValueChanged().
 * Why:        a typ change (and, from stage C, an install) changes how many
 *             entries a wave row has. Without this an LFO set up for the stock
 *             list keeps a stale range.
 * Inputs:     slot 0..INSTRUMENT_SLOT_COUNT-1 (out of range is ignored).
 * Outputs:    refreshed adapter domains/base values and direct target ranges.
 * Accessors:  IM_SPECIAL_OSC_TYPE writer (B-8); the post-install refresh
 *             (C-31).
 * Affiliates: instrumentManager_descriptorModDomain(),
 *             instrumentManager_resolveModulationTarget(),
 *             modNode_directOriginalValueChanged().
 */
void instrumentManager_waveDomainChanged(uint8_t slot)
{
    instrument_type_t type;
    uint8_t i;

    if (slot >= INSTRUMENT_SLOT_COUNT)
        return;
    type = instrumentManager_slotType(slot);
    for (i = 0u; i < INSTRUMENT_PARAM_COUNT; i++) {
        const ParamDescriptor *descriptor =
            instrumentManager_descriptor(type, i);
        instrument_mod_domain_t domain;
        instrument_param_id_t id;
        uint8_t source;
        uint8_t pair;
        instrument_runtime_target_t target;

        if (!descriptor)
            break;
        if (!(descriptor->mod_domain.flags &
              INSTRUMENT_MOD_DOMAIN_DYNAMIC_MAX))
            continue;
        if (!instrumentManager_descriptorModDomain(slot, descriptor, &domain))
            continue;
        id = instrumentParam_make(slot, i);
        if (id == INSTRUMENT_PARAM_INVALID)
            continue;
        for (source = 0u; source < INSTRUMENT_SLOT_COUNT; source++) {
            for (pair = 0u; pair < 2u; pair++) {
                instrument_lfo_target_adapter_t *adapter =
                    &lfo_descriptor_targets[source][pair];

                if (!adapter->active || adapter->slot != slot ||
                    adapter->id != id)
                    continue;
                adapter->domain = domain;
                if (adapter->base_value < domain.min_value)
                    adapter->base_value = domain.min_value;
                else if (adapter->base_value > domain.max_value)
                    adapter->base_value = domain.max_value;
            }
        }
        if (instrumentManager_resolveModulationTarget(
                scene_getActiveIndex(), id, &target))
            modNode_directOriginalValueChanged(id, target.range);
    }
}

static uint8_t instrumentManager_isSlotDecimationTarget(
    uint8_t scene_index, uint16_t id)
{
    const kit_instrument_slot_t *slot;
    const ParamDescriptor *descriptor;

    /*
     * Validate a canonical descriptor ID as voice-local slot decimation.
     *
     * Inputs: Scene index and stored target ID. Output: nonzero only when the
     * selected slot's current instrument owns an instrument_decimation
     * descriptor that is valid for modulation. This keeps per-instrument `srt`
     * in descriptor space and avoids putting it in SceneModTargets.
     */
    if (!instrumentParam_isVoiceParameter(id) ||
        !instrumentManager_targetValid(scene_index, id,
                                       INSTRUMENT_TARGET_MODULATION)) {
        return 0u;
    }
    slot = scene_instrumentSlotConst(scene_index, instrumentParam_slot(id));
    if (!slot)
        return 0u;
    descriptor = instrumentManager_descriptor(slot->type,
                                              instrumentParam_local(id));
    return instrumentManager_descriptorIsSlotDecimationTarget(descriptor);
}

static uint8_t instrumentManager_applySlotDecimationTarget(uint16_t id,
                                                           uint16_t value)
{
    const kit_instrument_slot_t *slot_state;
    const ParamDescriptor *descriptor;
    uint8_t slot;

    /*
     * Apply one voice-local slot-decimation modulation value.
     *
     * Inputs: canonical descriptor target ID and 0..127 value. Output:
     * InstrumentManager's existing supplemental runtime writer updates
     * mixer_decimation_rate[target_slot]. This helper keeps velocity and LFO
     * supplemental modulation paths from duplicating descriptor decode and
     * binding rules.
     */
    if (!instrumentParam_isVoiceParameter(id))
        return 0u;
    slot = instrumentParam_slot(id);
    slot_state = scene_instrumentSlotConst(scene_getActiveIndex(), slot);
    if (!slot_state)
        return 0u;
    descriptor = instrumentManager_descriptor(slot_state->type,
                                              instrumentParam_local(id));
    if (!instrumentManager_descriptorIsSlotDecimationTarget(descriptor))
        return 0u;
    if (value > 127u)
        value = 127u;
    return instrumentManager_writeRuntime(slot, descriptor, (uint8_t)value);
}

static uint8_t instrumentManager_slotDecimationBase(uint16_t id)
{
    const scene_t *scene;
    uint8_t slot;
    uint8_t local;

    /*
     * Read the current base value for LFO slot-decimation modulation.
     *
     * Inputs: canonical instrument_decimation target ID. Output: the active
     * Scene's current Morph interpolation image for that descriptor, clamped to
     * 0..127. LFO modulation should be centered on the current voice-local base
     * value, not on a hardcoded full-rate value.
     */
    if (!instrumentParam_isVoiceParameter(id))
        return 127u;
    scene = scene_getConst(scene_getActiveIndex());
    slot = instrumentParam_slot(id);
    local = instrumentParam_local(id);
    if (!scene || slot >= INSTRUMENT_SLOT_COUNT ||
        local >= INSTRUMENT_PARAM_COUNT) {
        return 127u;
    }
    {
        uint16_t value =
            scene->kit.instruments[slot].parameter_images.morph_interpolation[local];
        return (uint8_t)((value > 127u) ? 127u : value);
    }
}

static instrument_param_value_t instrumentManager_descriptorImageBase(
    uint8_t slot,
    uint8_t local,
    instrument_mod_domain_t domain)
{
    const scene_t *scene;
    instrument_param_value_t value;

    /*
     * Read the current descriptor-domain base for an LFO adapter.
     *
     * Inputs: target slot, local descriptor index, and the descriptor's legal
     * modulation domain. Output: the active Scene/Morph interpolation image
     * clamped to that domain. This deliberately does not read the live runtime
     * field: many DSP fields are scaled or inverted relative to storage bytes,
     * so runtime readback would break amount-zero parity and target-clear
     * restore for envelopes, filters, pitch, and other owner-shaped targets.
     */
    scene = scene_getConst(scene_getActiveIndex());
    if (!scene || slot >= INSTRUMENT_SLOT_COUNT ||
        local >= INSTRUMENT_PARAM_COUNT) {
        return domain.min_value;
    }
    value =
        scene->kit.instruments[slot].parameter_images.morph_interpolation[local];
    if (value < domain.min_value)
        return domain.min_value;
    if (value > domain.max_value)
        return domain.max_value;
    return value;
}

static uint8_t instrumentManager_applyVelocitySceneTarget(
    uint16_t target_id, float velocity_0_1, float amount)
{
    const scene_mod_target_descriptor_t *descriptor =
        sceneModTarget_descriptor(target_id);
    uint16_t value;

    /*
     * Apply one velocity-triggered Scene modulation target.
     *
     * Inputs: Scene target ID, normalized trigger velocity, and normalized
     * velocity amount. Output: retained Scene settings are changed through
     * their owners. Per-voice Morph uses preset_morphVoice(), so the PERF
     * value updates exactly like a menu edit; Scene Decimation uses its
     * retained setter for the same reason.
     */
    if (!descriptor)
        return 0u;
    if (velocity_0_1 < 0.f)
        velocity_0_1 = 0.f;
    else if (velocity_0_1 > 1.f)
        velocity_0_1 = 1.f;
    if (amount < 0.f)
        amount = 0.f;
    else if (amount > 1.f)
        amount = 1.f;
    value = (uint16_t)((float)descriptor->max_value * velocity_0_1 * amount +
                       0.5f);
    switch (descriptor->kind) {
    case SCENE_MOD_TARGET_KIND_VOICE_MORPH:
        preset_morphVoice(descriptor->voice_slot, (uint8_t)value);
        return 1u;
    case SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY:
        /* S104 P1: layer 0 (the generic `7dc` value), image Main. */
        preset_setSlot6Track7Decay(scene_getActiveIndex(), 0u, 0u,
                                   (uint8_t)value, 0u);
        return 1u;
    default:
        return 0u;
    }
}

_Static_assert(EFFECT_LFO_DIRECTION_NONE == PRESET_MORPH_LFO_DIRECTION_NONE &&
               EFFECT_LFO_DIRECTION_DOWN == PRESET_MORPH_LFO_DIRECTION_MAIN &&
               EFFECT_LFO_DIRECTION_UP == PRESET_MORPH_LFO_DIRECTION_MORPH,
               "Effect and voice-Morph LFO directions share one encoding");

/*
 * Encode one LFO sample as a base-independent endpoint direction and depth.
 *
 * Positive polarity moves toward the maximum; negative polarity preserves
 * original-LXR motion toward the minimum; bipolar polarity selects the
 * endpoint from the centered source. The base is deliberately not read:
 * each owner resolves the depth around its own current held value.
 */
static PresetMorphLfoDirection instrumentManager_lfoDirectionDepth(
    float lfo_value_0_1, uint8_t polarity, float amount, uint8_t *depth_out)
{
    float signed_depth;
    float magnitude;
    PresetMorphLfoDirection direction;
    uint8_t depth;

    if (lfo_value_0_1 < 0.f)
        lfo_value_0_1 = 0.f;
    else if (lfo_value_0_1 > 1.f)
        lfo_value_0_1 = 1.f;
    if (amount < 0.f)
        amount = 0.f;
    else if (amount > 1.f)
        amount = 1.f;
    switch (polarity) {
    case MOD_NODE_POLARITY_POSITIVE:
        signed_depth = amount * lfo_value_0_1;
        break;
    case MOD_NODE_POLARITY_BIPOLAR:
        signed_depth = amount * (2.f * lfo_value_0_1 - 1.f);
        break;
    default:
        signed_depth = -(amount * (1.f - lfo_value_0_1));
        break;
    }
    if (signed_depth > 0.f) {
        direction = PRESET_MORPH_LFO_DIRECTION_MORPH;
        magnitude = signed_depth;
    } else if (signed_depth < 0.f) {
        direction = PRESET_MORPH_LFO_DIRECTION_MAIN;
        magnitude = -signed_depth;
    } else {
        direction = PRESET_MORPH_LFO_DIRECTION_NONE;
        magnitude = 0.f;
    }
    if (magnitude > 1.f)
        magnitude = 1.f;
    depth = (uint8_t)(magnitude * 255.f + 0.5f);
    if (depth == 0u)
        direction = PRESET_MORPH_LFO_DIRECTION_NONE;
    *depth_out = depth;
    return direction;
}

static uint8_t instrumentManager_updateLfoSceneDestination(
    uint16_t target_id, uint8_t source_slot, uint8_t target_pair,
    float lfo_value_0_1, uint8_t polarity, float amount)
{
    const scene_t *scene = scene_getConst(scene_getActiveIndex());
    const scene_mod_target_descriptor_t *descriptor =
        sceneModTarget_descriptor(target_id);
    uint16_t base;
    uint16_t shaped;

    /*
     * Apply one LFO sample to a Scene modulation target.
     *
     * Inputs: Scene target ID, source LFO identity, normalized LFO value,
     * polarity, and normalized amount. Output: voice Morph targets write the
     * hidden Morph-worker layer, while Scene Decimation uses a runtime-only
     * mixer apply so the retained PERF value does not move every LFO block.
     */
    if (!descriptor || !scene)
        return 0u;
    switch (descriptor->kind) {
    case SCENE_MOD_TARGET_KIND_VOICE_MORPH: {
        /* Voice Morph keeps the S071 direction/depth contract unchanged. */
        uint8_t depth;
        PresetMorphLfoDirection direction =
            instrumentManager_lfoDirectionDepth(lfo_value_0_1, polarity,
                                                amount, &depth);

        presetMorph_setVoiceLfoModulation(scene_getActiveIndex(),
                                          descriptor->voice_slot,
                                          source_slot, target_pair,
                                          direction, depth);
        return 1u;
    }
    case SCENE_MOD_TARGET_KIND_EFFECT_MORPH: {
        /* Effect Morph resolves this same encoding around its live base. */
        uint8_t depth;
        PresetMorphLfoDirection direction =
            instrumentManager_lfoDirectionDepth(lfo_value_0_1, polarity,
                                                amount, &depth);

        effects_setLfoContribution(source_slot, target_pair,
                                   EFFECT_LFO_TARGET_MORPH,
                                   (uint8_t)direction, depth);
        return 1u;
    }
    case SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY:
        base = scene->kit.settings.slot6_track7_decay[0];
        shaped = modNode_shapeRangeU16(base, descriptor->min_value,
                                       descriptor->max_value,
                                       lfo_value_0_1, amount, polarity);
        /*
         * LFO modulation of the generated track-7 decay is runtime-only.
         *
         * Inputs: retained kit setting as the base plus the shaped LFO value.
         * Output: a hidden runtime override used by the slot-6 alternate
         * trigger path. This cannot call the retained Scene setter because an
         * audio-rate LFO would otherwise rewrite the saved kit setting every
         * block; velocity targets still use the retained setter above because
         * they are discrete trigger operations.
         */
        slot6_track7_decay_lfo_active = 1u;
        slot6_track7_decay_lfo_value = (uint8_t)shaped;
        return 1u;
    default:
        return 0u;
    }
}

/*
 * Track-7 decay step overrides (S104 P1: per layer; contract above the
 * statics). Set: layer 0..3, 7-bit value. ClearLayer: one layer (Rule A).
 * Clear: every layer (Scene-automation restore, Scene activation, slot
 * step-override clear). ClearTetraktTrack7: every layer, at track 7's
 * trigger restore on a Tetrakt (the locks belong to the step that fired).
 */
void instrumentManager_setSlot6Track7StepDecayOverride(uint8_t layer, uint8_t value)
{
    if (layer >= SCENE_TRACK7_DECAY_LAYERS)
        return;
    if (value > 127u)
        value = 127u;
    slot6_track7_decay_step_value[layer] = value;
    slot6_track7_decay_step_active |= (uint8_t)(1u << layer);
}

void instrumentManager_clearSlot6Track7StepDecayLayer(uint8_t layer)
{
    if (layer < SCENE_TRACK7_DECAY_LAYERS)
        slot6_track7_decay_step_active &= (uint8_t)~(1u << layer);
}

void instrumentManager_clearSlot6Track7StepDecayOverride(void)
{
    slot6_track7_decay_step_active = 0u;
}

/*
 * Track-7 decay mapping (S104 P1).
 *
 * instrumentManager_track7DecayIndex(): the descriptor index of `type`'s
 * track-6 decay for track-7 layer `layer`: a Tetrakt's tkt_decay_a..d
 * (TETRAKT_PARAM_DECAY_A_INDEX + layer); for another type, layer 0 is its
 * amp_envelope_decay row, if any. 1 with *index_out, else 0.
 * instrumentManager_track7DecayLayerOf(): the inverse for a Tetrakt (the
 * layer 0..3 of descriptor `local`, else 0xFF); other types give 0xFF (their
 * one generic value is the Scene target `7dc`, not a descriptor).
 * instrumentManager_track7DecayLayer(): the same for a voice target id in
 * `scene_index` (slot 6 only). instrumentManager_track7DecayLocalMask(): the
 * four Tetrakt decay locals as a 64-bit slot mask (0 for other types).
 * Why: track 7 on a Tetrakt owns these four rows for automation and
 * display, track 6 the rows themselves; one place knows the mapping.
 * Accessors: Menu (VOICE7 cells), Sequencer (drain routing, restore),
 * SceneData (load seeding), LiveRecord (recorded value).
 */
uint8_t instrumentManager_track7DecayIndex(instrument_type_t type, uint8_t layer,
                                           uint8_t *index_out)
{
    if (layer >= SCENE_TRACK7_DECAY_LAYERS || !index_out)
        return 0u;
    if (type == INSTRUMENT_TYPE_TKT) {
        *index_out = (uint8_t)(TETRAKT_PARAM_DECAY_A_INDEX + layer);
        return 1u;
    }
    if (layer != 0u)
        return 0u;
    return instrumentManager_descriptorIndexByKey(type, "amp_envelope_decay",
                                                  index_out) ? 1u : 0u;
}

uint8_t instrumentManager_track7DecayLayerOf(instrument_type_t type, uint8_t local)
{
    if (type != INSTRUMENT_TYPE_TKT || local < TETRAKT_PARAM_DECAY_A_INDEX ||
        local >= (uint8_t)(TETRAKT_PARAM_DECAY_A_INDEX + SCENE_TRACK7_DECAY_LAYERS))
        return 0xFFu;
    return (uint8_t)(local - TETRAKT_PARAM_DECAY_A_INDEX);
}

uint8_t instrumentManager_track7DecayLayer(uint8_t scene_index,
                                           instrument_param_id_t id)
{
    const kit_instrument_slot_t *slot;

    if (!instrumentParam_isVoiceParameter(id) ||
        instrumentParam_slot(id) != INSTRUMENT_SLOT_COUNT - 1u)
        return 0xFFu;
    slot = scene_instrumentSlotConst(scene_index, INSTRUMENT_SLOT_COUNT - 1u);
    return slot ? instrumentManager_track7DecayLayerOf(slot->type,
                                                       instrumentParam_local(id))
                : 0xFFu;
}

uint64_t instrumentManager_track7DecayLocalMask(uint8_t scene_index)
{
    const kit_instrument_slot_t *slot =
        scene_instrumentSlotConst(scene_index, INSTRUMENT_SLOT_COUNT - 1u);

    return (slot && slot->type == INSTRUMENT_TYPE_TKT)
        ? (0xFULL << TETRAKT_PARAM_DECAY_A_INDEX) : 0u;
}

/*
 * The four track-7 decays a track-7 trigger plays (S104 P1).
 * What: per layer, the step override if set, else (layer 0) the 7dc LFO
 * override if active, else the active Scene's retained Normal value
 * (the generic path's precedence, layer by layer). Inputs: the overrides,
 * the active Scene's Kit. Output: out[4]. Accessor:
 * instrumentManager_triggerTrack() (Tetrakt on slot 6, track 7).
 */
static void instrumentManager_track7LayerDecays(uint8_t out[SCENE_TRACK7_DECAY_LAYERS])
{
    const uint8_t scene_index = scene_getActiveIndex();
    uint8_t layer;

    for (layer = 0u; layer < SCENE_TRACK7_DECAY_LAYERS; layer++) {
        if (slot6_track7_decay_step_active & (uint8_t)(1u << layer))
            out[layer] = slot6_track7_decay_step_value[layer];
        else if (layer == 0u && slot6_track7_decay_lfo_active)
            out[layer] = slot6_track7_decay_lfo_value;
        else
            out[layer] = scene_getSlot6Track7Decay(scene_index, layer);
    }
}

/*
 * LFO phase snapshot for Scene-change handoff (S076 P2).
 *
 * What:       captures each slot's running LFO phase before the deferred
 *             Scene worker resets runtime slots. The incoming Scene's LFO
 *             settings determine whether the phase is restored (continue)
 *             or reset to phaseOffset (scn).
 * Why:        the slot reset (memset + lfo_init) zeroes the phase
 *             unconditionally. Without a snapshot, there is nothing to
 *             restore from.
 * Inputs:     instrumentManager_captureLfoPhases() writes all 6 phases from
 *             the current runtime. instrumentManager_restoreLfoPhaseIfNeeded()
 *             reads the captured phase for one slot after descriptor values
 *             have been applied.
 * Output:     one uint32_t phase per slot, plus a valid flag.
 * Lifetime:   static runtime state. Valid from capture until the next capture
 *             or boot. At boot, valid = 0 (BSS zero), so the first Scene
 *             apply uses lfo_init's default phase (0) - same as current
 *             behaviour.
 * RAM:        28 bytes SRAM1 (6 x uint32_t phase + 1 uint8_t valid, padded).
 * Affiliates: preset_startDrumsetApply() (capture site),
 *             preset_resetAndApplyKitVoiceImage() (restore site),
 *             instrumentManager_resetRuntimeSlot() (the reset that destroys
 *             the phase).
 */
static struct {
    uint32_t phase[INSTRUMENT_SLOT_COUNT];
    uint8_t  valid;
} lfo_scene_handoff;

/*
 * Snapshot every slot's running LFO phase for Scene-change handoff (S076 P2).
 *
 * What:       iterates all INSTRUMENT_SLOT_COUNT slots and reads the current
 *             runtime LFO phase into the static handoff struct.
 * Why:        must run before the deferred Scene worker calls
 *             instrumentManager_resetRuntimeSlot(), which zeroes the phase
 *             via memset + lfo_init. After capture, the handoff is marked
 *             valid so restoreLfoPhaseIfNeeded() can use it.
 * Inputs:     current runtime LFO state for each slot (may be NULL if slot
 *             type is NONE - captured as 0).
 * Outputs:    lfo_scene_handoff.phase[] filled, lfo_scene_handoff.valid = 1.
 * Callers:    preset_startDrumsetApply() - once per Scene-change worker,
 *             before instrumentManager_clearAllRuntimeModulationTargets().
 * Affiliates: instrumentManager_runtimeLfo() (the per-slot LFO accessor),
 *             instrumentManager_restoreLfoPhaseIfNeeded() (the consumer).
 */
void instrumentManager_captureLfoPhases(void)
{
    uint8_t slot;

    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        lfo_scene_handoff.phase[slot] = lfo ? lfo->phase : 0u;
    }
    lfo_scene_handoff.valid = 1u;
}

/*
 * Capture LFO phase for one slot before a single-voice apply (S077 P2 §2.3).
 *
 * What: snapshots one slot's running LFO phase into the static handoff struct
 * and marks it valid. Why: instrumentManager_resetRuntimeSlotFromScene() will
 * zero the phase via memset + lfo_init; the snapshot preserves it for
 * restoration when the incoming LFO does not have Scene retrigger set. Inputs:
 * slot 0..5. Output: lfo_scene_handoff.phase[slot] updated and
 * lfo_scene_handoff.valid = 1. Affiliates:
 * instrumentManager_captureLfoPhases() (all-slot version),
 * instrumentManager_restoreLfoPhaseIfNeeded() (the consumer).
 */
void instrumentManager_captureLfoPhaseForSlot(uint8_t slot)
{
    Lfo *lfo;

    if (slot >= INSTRUMENT_SLOT_COUNT)
        return;
    lfo = instrumentManager_runtimeLfo(slot);
    lfo_scene_handoff.phase[slot] = lfo ? lfo->phase : 0u;
    lfo_scene_handoff.valid = 1u;
}

/*
 * Restore or reset one slot's LFO phase after Scene descriptor apply (S076 P2).
 *
 * What:       reads the incoming LFO's retrigger field (already written by
 *             presetMorph_applyVoiceNow -> descriptor path) and decides:
 *             - retrigger == LFO_RETRIGGER_SCENE: phase = phaseOffset
 *               (the incoming Scene requests a fresh start at its offset).
 *             - otherwise: phase = handoff snapshot (the outgoing Scene's
 *               running phase, so the LFO continues its cycle).
 * Why:        instrumentManager_resetRuntimeSlot() zeroed the phase via
 *             memset + lfo_init. The incoming Scene's retrigger value was
 *             not yet written at that point, so the decision is deferred
 *             until after descriptor apply.
 * Inputs:     zero-based slot (0..INSTRUMENT_SLOT_COUNT-1), the static
 *             handoff struct, and the incoming LFO's retrigger field.
 * Outputs:    lfo->phase is set. Out-of-range slot, invalid handoff, or
 *             NULL LFO is a no-op.
 * Callers:    preset_resetAndApplyKitVoiceImage() - after
 *             presetMorph_applyVoiceNow() and before the slot is considered
 *             live.
 * Affiliates: instrumentManager_captureLfoPhases() (the writer),
 *             LFO_RETRIGGER_SCENE (lfo.h), instrumentManager_runtimeLfo().
 */
void instrumentManager_restoreLfoPhaseIfNeeded(uint8_t slot)
{
    Lfo *lfo;

    if (slot >= INSTRUMENT_SLOT_COUNT || !lfo_scene_handoff.valid)
        return;
    lfo = instrumentManager_runtimeLfo(slot);
    if (!lfo)
        return;
    if (lfo->retrigger == LFO_RETRIGGER_SCENE)
        lfo_retriggerPhase(lfo);   /* S104 P1: a Scene retrigger restarts a one-shot too */
    else
        lfo->phase = lfo_scene_handoff.phase[slot];
}

static const ParamDescriptor *instrumentManager_lfoAdapterDescriptor(
    const instrument_lfo_target_adapter_t *adapter)
{
    const ParamDescriptor *descriptor;

    /*
     * Validate that an installed descriptor adapter still matches its slot.
     *
     * Input: one adapter captured when an LFO target was installed. Output:
     * the current descriptor pointer only when the target slot still contains
     * the same instrument descriptor row. This prevents an old LFO adapter from
     * writing an offset from a previous instrument type after Instrument Load
     * changes the target slot before target normalization catches up.
     */
    if (!adapter || !adapter->active)
        return 0;
    descriptor = instrumentManager_descriptor(instrumentManager_slotType(adapter->slot),
                                              adapter->descriptor_index);
    return (descriptor == adapter->descriptor) ? descriptor : 0;
}

static void instrumentManager_restoreLfoDescriptorTarget(uint8_t source_slot,
                                                         uint8_t target_pair)
{
    instrument_lfo_target_adapter_t *adapter;
    const ParamDescriptor *descriptor;

    /*
     * Restore the base value for one descriptor-backed LFO target.
     *
     * Inputs: source slot and pair whose target is being cleared or replaced.
     * Output: the cached descriptor-domain base is applied quietly through the
     * normal runtime writer, then the adapter is cleared. This is the
     * parameter-space equivalent of modNode_clearDestination(): envelope,
     * filter, pitch, and distortion owners receive the same value they would
     * receive from a menu/load/morph write, but the restore itself is not a new
     * retained base edit.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT || target_pair > 1u)
        return;
    adapter = &lfo_descriptor_targets[source_slot][target_pair];
    descriptor = instrumentManager_lfoAdapterDescriptor(adapter);
    if (descriptor) {
        (void)instrumentManager_writeRuntimeInternal(adapter->slot, descriptor,
                                                     adapter->base_value, 0u);
    }
    memset(adapter, 0, sizeof(*adapter));
}

static void instrumentManager_applyLfoDescriptorTarget(uint8_t source_slot,
                                                       uint8_t target_pair,
                                                       float lfo_value_0_1,
                                                       uint8_t polarity,
                                                       float amount)
{
    instrument_lfo_target_adapter_t *adapter;
    const ParamDescriptor *descriptor;
    uint16_t shaped;

    /*
     * Apply one LFO sample to a descriptor-backed instrument target.
     *
     * Inputs: source LFO identity, target pair, normalized waveform value,
     * polarity, and pair amount. Output: a temporary descriptor-domain value is
     * shaped with original-LXR negative math and applied quietly through
     * instrumentManager_writeRuntimeInternal(). The quiet write is essential:
     * LFO overlays must use the same DSP scaling as ordinary writes without
     * becoming the next base value seen by amount-zero modulation or target
     * restore.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT || target_pair > 1u)
        return;
    adapter = &lfo_descriptor_targets[source_slot][target_pair];
    descriptor = instrumentManager_lfoAdapterDescriptor(adapter);
    if (!descriptor)
        return;
    shaped = modNode_shapeParameterU16(adapter->base_value,
                                       adapter->domain.min_value,
                                       adapter->domain.max_value,
                                       lfo_value_0_1, amount, polarity);
    if (shaped > 255u)
        shaped = 255u;
    (void)instrumentManager_writeRuntimeInternal(adapter->slot, descriptor,
                                                 (uint8_t)shaped, 0u);
}

static void instrumentManager_restoreLfoSupplementalTarget(uint8_t source_slot,
                                                           uint8_t target_pair)
{
    installed_mod_target_t *installed;

    /*
     * Restore the base value for one installed supplemental LFO target.
     *
     * Inputs: source slot and LFO pair whose target is about to be cleared or
     * replaced. Output: slot decimation and Scene Decimation return to their
     * current retained/runtime base, and hidden Morph contributions from that
     * source/pair are cleared. Direct ModulationNode targets already restore
     * themselves through modNode_clearDestination(), so this helper handles
     * only the adapter backends owned by InstrumentManager.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT || target_pair > 1u)
        return;
    installed = &lfo_installed_targets[source_slot][target_pair];
    switch (installed->kind) {
    case INSTALLED_MOD_TARGET_SLOT_DECIMATION:
        (void)instrumentManager_applySlotDecimationTarget(
            installed->target_id,
            instrumentManager_slotDecimationBase(installed->target_id));
        break;
    case INSTALLED_MOD_TARGET_SCENE_TARGET: {
        const scene_mod_target_descriptor_t *descriptor =
            sceneModTarget_descriptor(installed->target_id);
        if (descriptor &&
            descriptor->kind == SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY) {
            slot6_track7_decay_lfo_active = 0u;
        }
        break; }
    default:
        break;
    }
    presetMorph_clearLfoSource(source_slot, target_pair);
    /* Effect `fx`/`fxm` contributions from this pair end too (Step 9). */
    effects_clearLfoSource(source_slot, target_pair);
    installed->kind = INSTALLED_MOD_TARGET_NONE;
    installed->target_id = INSTRUMENT_PARAM_INVALID;
}

static void instrumentManager_restoreVelocitySupplementalTarget(uint8_t source_slot)
{
    installed_mod_target_t *installed;

    /*
     * Restore one velocity supplemental target before target replacement.
     *
     * Inputs: source voice slot whose velocity destination is changing. Output:
     * voice-local slot decimation returns to the current Morph/base image.
     * Scene velocity targets intentionally do not restore because their
     * behavior is a retained set operation, exactly like editing PERF values.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT)
        return;
    installed = &velocity_installed_targets[source_slot];
    if (installed->kind == INSTALLED_MOD_TARGET_SLOT_DECIMATION) {
        (void)instrumentManager_applySlotDecimationTarget(
            installed->target_id,
            instrumentManager_slotDecimationBase(installed->target_id));
    }
    installed->kind = INSTALLED_MOD_TARGET_NONE;
    installed->target_id = INSTRUMENT_PARAM_INVALID;
}

static uint8_t instrumentManager_installLfoModulationTarget(
    uint8_t source_slot, uint8_t target_index, instrument_param_id_t target_id)
{
    ModulationNode *node =
        instrumentManager_lfoModNodeForSlot(source_slot, target_index);
    instrument_runtime_target_t target;

    /*
     * Install or clear one LFO modulation destination.
     *
     * Inputs: source_slot selects the LFO that emits modulation values,
     * target_index selects destination pair 1 or 2 on that LFO, and target_id
     * is either INSTRUMENT_PARAM_INVALID for off or a canonical descriptor id
     * whose slot may differ from the source slot. Output: nonzero when the
     * source exists and the target is cleared or installed. Descriptor
     * instrument targets are installed as parameter-domain adapters rather than
     * direct ModulationNode pointers, so LFO amount/polarity acts on the same
     * values that files, menus, morph, and automation store before the DSP
     * owner converts them to runtime math.
     */
    if (!node)
        return 0u;
    instrumentManager_restoreLfoDescriptorTarget(source_slot, target_index);
    instrumentManager_restoreLfoSupplementalTarget(source_slot, target_index);
    if (target_id == INSTRUMENT_PARAM_INVALID) {
        modNode_clearDestination(node);
        return 1u;
    }
    if (effectTarget_isEffectId(target_id)) {
        /* Effect LFO targets resolve around the held value in EffectsManager. */
        modNode_clearDestination(node);
        if (!effects_targetValid(scene_getActiveIndex(), target_id,
                                 INSTRUMENT_TARGET_MODULATION))
            return 0u;
        lfo_installed_targets[source_slot][target_index].kind =
            INSTALLED_MOD_TARGET_EFFECT;
        lfo_installed_targets[source_slot][target_index].target_id = target_id;
        return 1u;
    }
    if (instrumentManager_isSlotDecimationTarget(scene_getActiveIndex(),
                                                 target_id)) {
        modNode_clearDestination(node);
        lfo_installed_targets[source_slot][target_index].kind =
            INSTALLED_MOD_TARGET_SLOT_DECIMATION;
        lfo_installed_targets[source_slot][target_index].target_id = target_id;
        return 1u;
    }
    if (sceneModTarget_valid(target_id, SCENE_MOD_TARGET_USE_LFO)) {
        modNode_clearDestination(node);
        lfo_installed_targets[source_slot][target_index].kind =
            INSTALLED_MOD_TARGET_SCENE_TARGET;
        lfo_installed_targets[source_slot][target_index].target_id = target_id;
        return 1u;
    }
    if (!instrumentManager_resolveModulationTarget(scene_getActiveIndex(),
                                                   target_id, &target)) {
        modNode_clearDestination(node);
        return 0u;
    }
    modNode_clearDestination(node);
    {
        instrument_lfo_target_adapter_t *adapter =
            &lfo_descriptor_targets[source_slot][target_index];
        /*
         * Descriptor LFO adapter install.
         *
         * Inputs: resolved target descriptor, target slot/local id, and the
         * descriptor-owned modulation domain. Output: the adapter captures the
         * current Scene/Morph descriptor image as its base. The raw
         * ModulationNode is intentionally empty after this point; lfo.c still
         * reads its amount field, but InstrumentManager owns the descriptor
         * apply/restore path so shaped DSP fields are never written directly.
         */
        adapter->active = 1u;
        adapter->slot = target.slot;
        adapter->descriptor_index = target.descriptor_index;
        adapter->id = target.id;
        adapter->descriptor = target.descriptor;
        adapter->domain = target.domain;
        adapter->base_value =
            instrumentManager_descriptorImageBase(target.slot,
                                                  target.descriptor_index,
                                                  target.domain);
    }
    return 1u;
}

static uint8_t instrumentManager_installVelocityModulationTarget(
    uint8_t source_slot, instrument_param_id_t target_id)
{
    instrument_runtime_target_t target;

    /*
     * Install or clear one velocity descriptor modulation destination.
     *
     * Inputs: source_slot selects velocityModulators[source_slot], while
     * target_id is off or a canonical descriptor id. Output: nonzero when the
     * source slot is valid and the target is cleared or installed. Velocity
     * targets had the same descriptor-id/ParameterArray mismatch as LFO
     * targets, so they share the resolver and direct ModulationNode backend
     * rather than keeping a parallel legacy path.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT)
        return 0u;
    instrumentManager_restoreVelocitySupplementalTarget(source_slot);
    if (target_id == INSTRUMENT_PARAM_INVALID) {
        modNode_clearDestination(&velocityModulators[source_slot]);
        return 1u;
    }
    if (instrumentManager_isSlotDecimationTarget(scene_getActiveIndex(),
                                                 target_id)) {
        modNode_clearDestination(&velocityModulators[source_slot]);
        velocity_installed_targets[source_slot].kind =
            INSTALLED_MOD_TARGET_SLOT_DECIMATION;
        velocity_installed_targets[source_slot].target_id = target_id;
        return 1u;
    }
    if (sceneModTarget_valid(target_id, SCENE_MOD_TARGET_USE_VELOCITY)) {
        modNode_clearDestination(&velocityModulators[source_slot]);
        velocity_installed_targets[source_slot].kind =
            INSTALLED_MOD_TARGET_SCENE_TARGET;
        velocity_installed_targets[source_slot].target_id = target_id;
        return 1u;
    }
    if (!instrumentManager_resolveModulationTarget(scene_getActiveIndex(),
                                                   target_id, &target)) {
        modNode_clearDestination(&velocityModulators[source_slot]);
        return 0u;
    }
    return modNode_setDirectDestination(&velocityModulators[source_slot],
                                        target.id, target.parameter,
                                        target.waveInterpTarget, target.range);
}

void instrumentManager_applyVelocityModulationTarget(uint8_t source_slot,
                                                     float velocity_0_1)
{
    const installed_mod_target_t *installed;
    float amount;
    uint16_t value;

    /*
     * Apply a velocity-triggered supplemental or Scene modulation target.
     *
     * Inputs: source slot and normalized trigger velocity. Output: no-op for
     * direct descriptor targets, because modNode_updateValue() has already
     * handled them. Slot decimation writes the voice-local supplemental runtime
     * binding; Scene targets call retained Scene setters where required.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT)
        return;
    installed = &velocity_installed_targets[source_slot];
    amount = velocityModulators[source_slot].amount;
    switch (installed->kind) {
    case INSTALLED_MOD_TARGET_SLOT_DECIMATION:
        if (velocity_0_1 < 0.f)
            velocity_0_1 = 0.f;
        else if (velocity_0_1 > 1.f)
            velocity_0_1 = 1.f;
        value = (uint16_t)(127.f * velocity_0_1 * amount + 0.5f);
        (void)instrumentManager_applySlotDecimationTarget(installed->target_id,
                                                          value);
        break;
    case INSTALLED_MOD_TARGET_SCENE_TARGET:
        (void)instrumentManager_applyVelocitySceneTarget(installed->target_id,
                                                         velocity_0_1, amount);
        break;
    default:
        break;
    }
}

void instrumentManager_updateLfoAdapters(uint8_t source_slot,
                                         uint8_t target_pair,
                                         float lfo_value_0_1,
                                         uint8_t polarity,
                                         float amount)
{
    const installed_mod_target_t *installed;
    uint16_t shaped;
    uint8_t base;

    /*
     * Apply one LFO sample to every InstrumentManager-owned target backend.
     *
     * Inputs: source slot, target pair, normalized LFO value, shared polarity,
     * and normalized pair amount. Output: descriptor parameter-domain adapters,
     * slot-decimation adapters, and Scene adapters receive owner-specific
     * writes. Direct ModulationNode targets are no longer used for descriptor
     * instrument LFO targets because those targets must pass through the normal
     * descriptor runtime writer to preserve envelope/filter/pitch scaling.
     */
    if (source_slot >= INSTRUMENT_SLOT_COUNT || target_pair > 1u)
        return;
    instrumentManager_applyLfoDescriptorTarget(source_slot, target_pair,
                                               lfo_value_0_1, polarity,
                                               amount);
    installed = &lfo_installed_targets[source_slot][target_pair];
    switch (installed->kind) {
    case INSTALLED_MOD_TARGET_SLOT_DECIMATION:
        base = instrumentManager_slotDecimationBase(installed->target_id);
        shaped = modNode_shapeRangeU16(base, 0u, 127u, lfo_value_0_1,
                                       amount, polarity);
        (void)instrumentManager_applySlotDecimationTarget(installed->target_id,
                                                          shaped);
        break;
    case INSTALLED_MOD_TARGET_SCENE_TARGET:
        (void)instrumentManager_updateLfoSceneDestination(
            installed->target_id, source_slot, target_pair,
            lfo_value_0_1, polarity, amount);
        break;
    case INSTALLED_MOD_TARGET_EFFECT: {
        /* Encode only; EffectsManager resolves the Effect parameter base. */
        uint8_t depth;
        PresetMorphLfoDirection direction =
            instrumentManager_lfoDirectionDepth(lfo_value_0_1, polarity,
                                                amount, &depth);

        effects_setLfoContribution(source_slot, target_pair,
                                   effectTarget_local(installed->target_id),
                                   (uint8_t)direction, depth);
        break;
    }
    default:
        break;
    }
}

/*
 * Bind or release the slot's effect unit (S099 P1; S099 P2: by fx type;
 * S109 P2: by the type's row).
 *
 * What:       a type with no unit (off): release the slot's unit
 *             (fxbuf_voiceRelease(): the share callback may grow the Effect's
 *             share) and clear the voice's pointer. Any other type: claim one
 *             unit if the slot owns none (fxbuf_voiceAcquire(), which cannot
 *             fail: at most one unit per slot, twelve for six slots); then, if
 *             the unit differs from the voice's pointer (a new claim, or the
 *             first bind after a slot reset left the pointer NULL) or the type
 *             differs from the voice's (S109 P2: each type lays the unit out
 *             its own way), clear and seed it (the type's init at the voice's
 *             dpt) and store the pointer and the type. A dpt change never
 *             rebinds: each type slews to the new value.
 * Why:        the brief: the unit is held while an effect type is selected
 *             and released when none is. A type change keeps the unit (no
 *             release and claim, so the bus Effect's share does not move)
 *             but must not read the last type's state as its own.
 * Inputs:     slot, fx (clamped, ADV_FX_*), dpt (the voice's fxDepth), type
 *             (&voice->fxType), unit (&voice->choUnit), mono (1 for the
 *             Alkaline's form).
 * Invariant:  *type != ADV_FX_OFF exactly while *unit is bound (the slot
 *             reset clears both; this is their only writer): the render tests
 *             the type alone (one byte test chooses chr's direct calls, the
 *             table or nothing).
 * Context:    foreground only (the FxBuffer share callback). The render is
 *             foreground too (FxBuffer.h), so no block sees a half-seeded unit.
 * Accessors:  instrumentManager_writeFxType().
 */
static void instrumentManager_advFxBind(uint8_t slot, uint8_t fx, uint8_t dpt,
                                        uint8_t *type, int16_t **unit, uint8_t mono)
{
    const adv_fx_type_t *const t = advFx_type(fx);

    if (!t->units) {
        if (fxbuf_voiceUnitCount(slot))
            fxbuf_voiceRelease(slot);
        *unit = 0;
        *type = fx;
        return;
    }
    if (!fxbuf_voiceUnitCount(slot))
        (void)fxbuf_voiceAcquire(slot, 1u);
    {
        int16_t *const u = fxbuf_voiceUnit(slot, 0u);

        if (u && (u != *unit || fx != *type))
            t->init(u, mono, dpt);
        *unit = u;
        *type = u ? fx : (uint8_t)ADV_FX_OFF;   /* the render's invariant */
    }
}

/*
 * The fx_type writer (S099 P1, Q-8; S099 P2: the Effect Type row, was
 * chorus_type). Contract: IM_SPECIAL_FX_TYPE (InstrumentManager.h).
 *
 * What:       clamps the byte to ADV_FX_COUNT - 1, stores it in the slot's
 *             Advanced voice, binds or releases the effect unit (S109 P2:
 *             re-seeds it on a type change), then refreshes
 *             the slot's right-block pointer. A slot whose live type has no
 *             chorus row returns 0 (the generic store then has no member to
 *             write: such a slot never resolves the row; defensive).
 * Why:        this changes the S096 P1 rule "units are claimed at type
 *             assignment, never at a row change" for this row only. It is safe
 *             because the row is a fixed selector (ROW_SELECT_FIXED_SPECIAL:
 *             no AUTOMATABLE, MORPHABLE or MODULATABLE flag), so its writes
 *             come from a menu edit, a MIDI write (a menu edit, Q1), an
 *             Instrument Load or a Scene apply (preset_applyKitVoiceSelectors()):
 *             all foreground. An fx toggle during play reseats the bus
 *             Effect, the path a Tetrakt type assignment already takes.
 * Inputs:     slot, value (the descriptor byte).
 * Outputs:    fxType, choUnit; the slot's units; the right-block pointer.
 * Accessors:  instrumentManager_writeSpecialRuntime() (IM_SPECIAL_FX_TYPE).
 */
static uint8_t instrumentManager_writeFxType(uint8_t slot, uint8_t value)
{
    const uint8_t fx = (value >= ADV_FX_COUNT) ? (uint8_t)(ADV_FX_COUNT - 1u) : value;

    switch (instrumentManager_slotType(slot)) {
    case INSTRUMENT_TYPE_CLX: {
        ColloidVoice *const col = instrumentManager_colloidRuntime(slot);

        instrumentManager_advFxBind(slot, fx, col->fxDepth, &col->fxType, &col->choUnit, 0u);
        break; }
    case INSTRUMENT_TYPE_ALX: {
        AlkalineVoice *const alk = instrumentManager_alkalineRuntime(slot);

        instrumentManager_advFxBind(slot, fx, alk->fxDepth, &alk->fxType, &alk->choUnit, 1u);
        break; }
    default:
        return 0u;
    }
    instrumentManager_slotRightUpdate(slot);
    return 1u;
}

static uint8_t instrumentManager_writeSpecialRuntime(
    uint8_t slot, const ParamDescriptor *descriptor,
    instrument_param_value_t value)
{
    /*
     * Tagged descriptor special writer (S073 Step 2).
     *
     * What:       dispatches directly on the immutable row tag and performs
     *             the same DSP setter math as the pre-S073 key-string chain.
     * Why:        the fixed row mapping no longer pays strcmp/strstr/strncmp
     *             work on every modulation, Morph, velocity or Scene write.
     *             Every row still takes the same tag switch; no render work is
     *             skipped by a control value.
     * Inputs:     slot, descriptor tag and descriptor-domain byte value.
     * Outputs:    DSP runtime state; 1 when a special writer consumed the
     *             value, 0 for generic offset handling.
     * Accessors:  instrumentManager_writeRuntimeInternal().
     * Affiliates: InstrumentManager.h tags, the four parameter tables,
     *             instrumentManager_oscBySelector(), and the diagnostic
     *             classifier below.
     */
    const uint8_t special = descriptor ? descriptor->runtime.special
                                       : (uint8_t)IM_SPECIAL_NONE;
    const uint8_t byteValue = value;

    switch (special & IM_SPECIAL_WRITER_MASK) {
    case IM_SPECIAL_NOISE_FREQ: {
        OscInfo *osc = instrumentManager_oscBySelector(
            slot, (uint8_t)(special & IM_SPECIAL_OSC_MASK));
        if (!osc) return 0u;
        osc->freq = byteValue / 127.0f * 22000.0f;
        return 1u; }
    case IM_SPECIAL_PITCH_COARSE: {
        OscInfo *osc = instrumentManager_oscBySelector(
            slot, (uint8_t)(special & IM_SPECIAL_OSC_MASK));
        if (!osc) return 0u;
        osc->midiFreq = (uint16_t)((osc->midiFreq & 0x00ffu) |
                                   ((uint16_t)byteValue << 8));
        osc_recalcFreq(osc);
        return 1u; }
    case IM_SPECIAL_PITCH_FINE: {
        OscInfo *osc = instrumentManager_oscBySelector(
            slot, (uint8_t)(special & IM_SPECIAL_OSC_MASK));
        if (!osc) return 0u;
        osc->midiFreq = (uint16_t)((osc->midiFreq & 0xff00u) | byteValue);
        osc_recalcFreq(osc);
        return 1u; }
    case IM_SPECIAL_FILTER_FREQ: {
        ResonantFilter *filter = instrumentManager_filter(slot);
        if (!filter) return 0u;
        /*
         * S088 P0 §3 Layer 2d: in fre/itp set only the target cutoff.
         * What: rst keeps SVF_directSetFilterValue() (f and g together, the
         *       filter has just been cleared so the jump is correct). fre/itp
         *       use SVF_setFrequencyTarget(): f only, and the next block's
         *       SVF_recalcFreqSlew() moves g there without a transient.
         * Why:  a writer-time g jump would bypass the slew and put the
         *       discontinuity at the control-rate write.
         */
        if (instrumentManager_slotRunMode(slot) != OSC_RUN_RST)
            SVF_setFrequencyTarget(filter,
                valueShaperF2F(byteValue / 127.0f, FILTER_SHAPER));
        else
            SVF_directSetFilterValue(filter,
                valueShaperF2F(byteValue / 127.0f, FILTER_SHAPER));
        return 1u; }
    case IM_SPECIAL_FILTER_RESO: {
        ResonantFilter *filter = instrumentManager_filter(slot);
        if (!filter) return 0u;
        SVF_setReso(filter, byteValue / 127.0f);
        return 1u; }
    case IM_SPECIAL_FILTER_DRIVE: {
        ResonantFilter *filter = instrumentManager_filter(slot);
        if (!filter) return 0u;
#if UNIT_GAIN_DRIVE
        filter->drive = byteValue / 127.0f;
#else
        SVF_setDrive(filter, byteValue);
#endif
        return 1u; }
    case IM_SPECIAL_FILTER_TYPE: {
        ResonantFilter *const filter = instrumentManager_filter(slot);
        const instrument_type_t type = instrumentManager_slotType(slot);
        uint8_t *typeField;
        if (!filter) return 0u;
        typeField = (uint8_t *)instrumentManager_runtimeInstance(slot) +
                    descriptor->runtime.offset;
        /*
         * S101 P3: Cymbal and HiHat play LP through voiceSpace_lp1() (a TPT
         * state in filter->s1/s2) and every other type through the ZDF (its
         * own states there). A change to or from LP clears them, so neither
         * filter starts from the other's state.
         */
        if ((type == INSTRUMENT_TYPE_CYM || type == INSTRUMENT_TYPE_HAT) &&
            ((*typeField == FILTER_LP) != ((uint8_t)(byteValue + 1u) == FILTER_LP)))
            SVF_reset(filter);
        instrumentManager_writeParameter(
            (Parameter){ (void *)typeField, descriptor->runtime.parameter_type },
            (uint8_t)(byteValue + 1u));
        return 1u; }
    case IM_SPECIAL_AMP_ATTACK: {
        SlopeEg2 *ampEg = instrumentManager_ampEg(slot);
        if (!ampEg) return 0u;
        slopeEg2_setAttack(ampEg, byteValue,
                           (uint8_t)(instrumentManager_slotType(slot) ==
                                     INSTRUMENT_TYPE_DRM ? AMP_EG_SYNC : 0u));
        return 1u; }
    case IM_SPECIAL_AMP_DECAY: {
        SlopeEg2 *ampEg = instrumentManager_ampEg(slot);
        if (!ampEg) return 0u;
        if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_HAT) {
            HiHatVoice *voice = instrumentManager_hihatRuntime(slot);
            if (voice)
                voice->decayClosed = slopeEg2_calcDecay(byteValue);
            return 1u;
        }
        slopeEg2_setDecay(ampEg, byteValue,
                          (uint8_t)(instrumentManager_slotType(slot) ==
                                    INSTRUMENT_TYPE_DRM ? AMP_EG_SYNC : 0u));
        return 1u; }
    case IM_SPECIAL_HAT_DECAY_CHOKE: {
        HiHatVoice *voice;
        if (!instrumentManager_ampEg(slot) ||
            instrumentManager_slotType(slot) != INSTRUMENT_TYPE_HAT)
            return 0u;
        voice = instrumentManager_hihatRuntime(slot);
        if (voice)
            voice->decayOpen = slopeEg2_calcDecay(byteValue);
        return 1u; }
    case IM_SPECIAL_AMP_SLOPE: {
        SlopeEg2 *ampEg = instrumentManager_ampEg(slot);
        if (!ampEg) return 0u;
        slopeEg2_setSlope(ampEg, byteValue);
        return 1u; }
    case IM_SPECIAL_PITCH_EG_DECAY: {
        DecayEg *pitchEg = instrumentManager_pitchEg(slot);
        if (!pitchEg) return 0u;
        DecayEg_setDecay(pitchEg, byteValue);
        return 1u; }
    case IM_SPECIAL_PITCH_EG_SLOPE: {
        DecayEg *pitchEg = instrumentManager_pitchEg(slot);
        if (!pitchEg) return 0u;
        DecayEg_setSlope(pitchEg, byteValue);
        return 1u; }
    case IM_SPECIAL_PITCH_EG_AMOUNT:
        if (!instrumentManager_pitchEg(slot)) return 0u;
        if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_DRM) {
            DrumVoice *voice = instrumentManager_drumRuntime(slot);
            if (voice) voice->egPitchModAmount =
                instrumentManager_pitchModAmount(byteValue);
        } else if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_SNR) {
            SnareVoice *voice = instrumentManager_snareRuntime(slot);
            if (voice) voice->egPitchModAmount =
                instrumentManager_pitchModAmount(byteValue);
        }
        return 1u;
    case IM_SPECIAL_TRANSIENT_WAVE: {
        TransientGenerator *transient = instrumentManager_transient(slot);
        if (!transient) return 0u;
        transient_setWaveform(transient, byteValue);
        return 1u; }
    case IM_SPECIAL_TRANSIENT_FREQ: {
        TransientGenerator *transient = instrumentManager_transient(slot);
        VoiceSpace *const sp = instrumentManager_space(slot);
        if (!transient) return 0u;
        transient->pitch = 1.0f + ((byteValue / 33.9f) - 0.75f);
        /* S101 P3: the Spc chain's time (stored in every chain) */
        if (sp) sp->time = (byteValue > 127u) ? 127u : byteValue;
        return 1u; }
    case IM_SPECIAL_INSTRUMENT_DRIVE: {
        /*
         * S094 P1 S4 (K1): an Alkaline slot's instrument_drive is the VCA
         * overdrive, kept as the byte 0..127 (the index of the voice's
         * overdrive tables, read per block by the async). The
         * Alkaline has no Distortion, so without this branch the lookup below
         * returned 0 and the write fell through to the generic offset store
         * by accident; the branch makes the meaning explicit.
         */
        if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_ALK) {
            AlkalineVoice *alk = instrumentManager_alkalineRuntime(slot);

            if (!alk) return 0u;
            alk->vcaDrive = (byteValue > 127u) ? 127u : byteValue;
            return 1u;
        }
        /* S095 P3 F10: a Colloid slot's instrument_drive is its post-filter
         * overdrive, the byte 0..127 (the index of the Alkaline's overdrive
         * tables, read per block by Colloid_calcVoiceAsync()); the Colloid has
         * no Distortion either. */
        if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL) {
            ColloidVoice *col = instrumentManager_colloidRuntime(slot);

            if (!col) return 0u;
            col->vcaDrive = (byteValue > 127u) ? 127u : byteValue;
            return 1u;
        }
        Distortion *distortion = instrumentManager_distortion(slot);
        VoiceSpace *const sp = instrumentManager_space(slot);
        if (!distortion) return 0u;
        setDistortionShape(distortion, byteValue);
        /* S101 P3: the Spc chain's level, `spc` (stored in every chain) */
        if (sp) sp->level = (byteValue > 127u) ? 127u : byteValue;
        return 1u; }
    case IM_SPECIAL_LFO_RATE: {
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        if (!lfo) return 0u;
        lfo_setFreq(lfo, byteValue);
        return 1u; }
    case IM_SPECIAL_LFO_OFFSET: {
        /*
         * Scale 0..127 descriptor byte to full 32-bit phase range (S076 P2).
         *
         * What:       converts the seven-bit offset value into a uint32_t
         *             phaseOffset spanning 0..0xFFFFFFFF, matching the LFO
         *             phase accumulator's full range.
         * Why:        the raw TYPE_UINT32 path writes the byte value directly
         *             (e.g. 127 -> 127/4294967295 ~= 0% of cycle). With
         *             scaling, value 127 maps to 0xFFFFFFFF (~=100% of cycle),
         *             value 64 maps to ~=50%, and value 0 maps to 0.
         * Inputs:     byteValue (0..127) from descriptor/automation write.
         * Outputs:    lfo->phaseOffset set to the scaled uint32_t value.
         * Callers:    instrumentManager_writeRuntime() via the special tag
         *             dispatch. Descriptor rows: lfo_offset in Drum, Snare,
         *             Cymbal, HiHat parameter tables.
         * Affiliates: IM_SPECIAL_LFO_RATE (the analogous rate handler),
         *             lfo.phaseOffset (the target field),
         *             instrumentManager_retriggerRuntimeLfos() and
         *             instrumentManager_restoreLfoPhaseIfNeeded() (consumers
         *             of the scaled phaseOffset).
         */
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        if (!lfo) return 0u;
        lfo->phaseOffset =
            (uint32_t)(((uint64_t)byteValue * 0xFFFFFFFFu) / 127u);
        return 1u; }
    case IM_SPECIAL_LFO_SYNC: {
        /*
         * lfo_sync writer (S094 P1 S1).
         *
         * What:       lfo_setSync(): stores the byte and recomputes phaseInc
         *             from the LFO's free rate (sync 0) or the tempo (1..11).
         * Why:        every path (menu, Kit/Scene/Instrument apply, step
         *             automation, MIDI) now changes the rate with the mode; the
         *             row order on load no longer matters, because lfo->freq is
         *             kept current by IM_SPECIAL_LFO_RATE in both modes.
         * Inputs:     slot, byteValue (0..11; larger values behave as free,
         *             lfo_calcPhaseInc()'s default case).
         * Outputs:    lfo->sync, lfo->phaseInc.
         * Affiliates: IM_SPECIAL_LFO_RATE (lfo_setFreq()); seq_setBpm() ->
         *             instrumentManager_recalcRuntimeLfoSync() (tempo).
         */
        Lfo *lfo = instrumentManager_runtimeLfo(slot);
        if (!lfo) return 0u;
        lfo_setSync(lfo, byteValue);
        return 1u; }
    case IM_SPECIAL_FX_TYPE:
        /* S099 P1: the Advanced types' fx row (claims / releases the unit) */
        return instrumentManager_writeFxType(slot, byteValue);
    case IM_SPECIAL_OSC_TYPE: {
        /*
         * osc1_type writer (S087 stage B; S093 P8 Alkaline dispatch).
         *
         * What:       osc_setType() on the tagged oscillator, or for an
         *             Alkaline slot Alkaline_setOscType(), then
         *             instrumentManager_waveDomainChanged(slot) so LFO adapters
         *             and direct targets on the slot's wave rows pick up the
         *             new type's range.
         * Why:        every typ write (menu, Kit apply, restore, step
         *             automation) must change the type the same way.
         * Inputs:     slot, descriptor tag (IM_SPECIAL_OSC1), byte value.
         * Outputs:    the oscillator's type state; refreshed wave domains.
         * Callers:    instrumentManager_writeRuntimeInternal() via the tag.
         * Affiliates: osc_setType(), Alkaline_setOscType(); the osc1_type
         *             rows; S087 P0 §12.5, S093 P8.
         */
        /*
         * S103 P1 / S105 P1 A8: a Katran's typ writers. osc1_type (OSC1) ->
         * Katran_setOscType() (wav / wtb / pwm, and buf: Osc 1 reads the
         * arena); kat_b_type (OSC2) -> Katran_setOscBType(). Handled before
         * the OscInfo lookup: Osc 2 has no OscInfo (the lookup returns NULL
         * for OSC2), and both writers work on the voice. The wave rows'
         * ranges are refreshed as for every type.
         */
        if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_KAT) {
            KatranVoice *kat = instrumentManager_katranRuntime(slot);

            if (!kat) return 0u;
            if ((special & IM_SPECIAL_OSC_MASK) == IM_SPECIAL_OSC2)
                Katran_setOscBType(kat, byteValue);
            else
                Katran_setOscType(kat, byteValue);
            instrumentManager_waveDomainChanged(slot);
            return 1u;
        }
        OscInfo *osc = instrumentManager_oscBySelector(
            slot, (uint8_t)(special & IM_SPECIAL_OSC_MASK));
        if (!osc) return 0u;
        if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_ALK) {
            AlkalineVoice *alk = instrumentManager_alkalineRuntime(slot);

            if (!alk) return 0u;
            Alkaline_setOscType(alk, byteValue);
        } else if (instrumentManager_typeEngine(instrumentManager_slotType(slot)) == INSTRUMENT_TYPE_COL) {
            /* S095 P2 (C-D20): the Colloid's typ (wav / wtb / pwm) */
            ColloidVoice *col = instrumentManager_colloidRuntime(slot);

            if (!col) return 0u;
            Colloid_setOscType(col, byteValue);
        } else {
            osc_setType(osc, byteValue);
        }
        instrumentManager_waveDomainChanged(slot);
        return 1u; }
    case IM_SPECIAL_OSC_RUN: {
        /*
         * osc1_run writer (S088 P0 §2.4).
         *
         * What:       clamps byteValue to 0..OSC_RUN_COUNT-1 (0 rst, 1 fre,
         *             2 itp) and stores it in the engine's runMode field
         *             through the descriptor's instance offset, using the
         *             generic TYPE_UINT8 store.
         * Why:        every osc1_run write (menu, Kit/Scene/Instrument apply,
         *             step automation, MIDI) must clamp and store the same
         *             way. There is no DSP side effect: the engines read
         *             runMode at the next trigger and each render block.
         * Inputs:     slot, the osc selector (IM_SPECIAL_OSC1), byteValue.
         * Outputs:    the engine struct's runMode byte.
         * Accessors:  instrumentManager_writeRuntimeInternal() via the tag.
         * Affiliates: OSC_RUN_* (Oscillator.h); the four osc1_run rows;
         *             instrumentManager_slotHasActiveItpFade() (Layer 3).
         */
        void *instance = instrumentManager_runtimeInstance(slot);
        uint8_t run = (byteValue >= OSC_RUN_COUNT)
            ? (uint8_t)(OSC_RUN_COUNT - 1u) : byteValue;

        if (!instance || !descriptor) return 0u;
        instrumentManager_writeParameter(
            (Parameter){ (void *)((uint8_t *)instance +
                                  descriptor->runtime.offset),
                         descriptor->runtime.parameter_type }, run);
        return 1u; }
    case IM_SPECIAL_VOICE_CHAIN: {
        /*
         * voice_chain writer (S089 P2).
         *
         * What:       clamps byteValue to 0..VOICE_CHAIN_COUNT-1 (0 T+D,
         *             1 WFd) and stores it in the engine's chainType through
         *             the descriptor's instance offset (generic TYPE_UINT8
         *             store). When the stored chain changes, clears
         *             transGen.midiFreq so the WFd depth ramp does not start
         *             from a depth left by an earlier WFd period.
         * Why:        every voice_chain write (menu, Kit/Scene/Instrument
         *             apply, step automation, MIDI) must clamp and store the
         *             same way; corrupt storage or an out-of-range MIDI write
         *             becomes WFd (1). The engines read chainType at their own
         *             pace (next block / next trigger), so there is no other
         *             side effect. A switch mid-note changes the stage ahead
         *             of the filter at the next block boundary, like any
         *             selector (step automation applies at steps).
         * Inputs:     slot, descriptor (instance offset), byteValue.
         * Outputs:    chainType; transGen.midiFreq (on change).
         * Accessors:  instrumentManager_writeRuntimeInternal() via the tag.
         * Affiliates: VOICE_CHAIN_* (voiceFold.h); the four voice_chain rows;
         *             voiceFold_process() (midiFreq 0 = no previous depth).
         */
        void *instance = instrumentManager_runtimeInstance(slot);
        TransientGenerator *transient = instrumentManager_transient(slot);
        uint8_t chain = (byteValue >= VOICE_CHAIN_COUNT)
            ? (uint8_t)(VOICE_CHAIN_COUNT - 1u) : byteValue;
        uint8_t *field;

        if (!instance || !descriptor) return 0u;
        field = (uint8_t *)instance + descriptor->runtime.offset;
        if (*field != chain && transient)
            transient->midiFreq = 0u;
        instrumentManager_writeParameter(
            (Parameter){ (void *)field, descriptor->runtime.parameter_type },
            chain);
        /*
         * S101 P3: Spc holds the slot's voice unit (bound, and cleared on a
         * new claim); every other chain releases it. The right-block pointer
         * follows inside instrumentManager_spaceBind(). An out-of-range byte
         * now clamps to Spc (VOICE_CHAIN_COUNT - 1). Foreground only: the
         * row is a fixed selector (no step automation, Q4).
         */
        instrumentManager_spaceBind(slot, (uint8_t)(chain == VOICE_CHAIN_SPACE));
        return 1u; }
    case IM_SPECIAL_NONE:
    default:
        return 0u;
    }
}

#if DEV_MODE_DIAGNOSTIC
/*
 * Original key classifier for the special-tag diagnostic (S073 Step 2).
 *
 * What:       returns the writer tag selected by the pre-S073 key-string
 *             chain for a registry type and file key.
 * Why:        the boot diagnostic compares this independent classifier with
 *             the flash tag on every descriptor row.
 * Inputs:     instrument type and a nullable file key.
 * Outputs:    IM_SPECIAL_* plus an oscillator selector where applicable.
 * Accessors:  instrumentManager_specialTagSelfCheck().
 * Affiliates: tools/dsp_test/check_special_tags.py and the four table files.
 */
static uint8_t instrumentManager_classifySpecialKey(instrument_type_t type,
                                                    const char *key)
{
    uint8_t osc = 0xFFu;

    if (!key)
        return IM_SPECIAL_NONE;
    if (strncmp(key, "osc1_", 5) == 0)
        osc = IM_SPECIAL_OSC1;
    else if (strncmp(key, "osc2_", 5) == 0 &&
             (type == INSTRUMENT_TYPE_DRM || type == INSTRUMENT_TYPE_CYM ||
              type == INSTRUMENT_TYPE_HAT))
        osc = IM_SPECIAL_OSC2;
    else if (strncmp(key, "osc3_", 5) == 0 &&
             (type == INSTRUMENT_TYPE_CYM || type == INSTRUMENT_TYPE_HAT))
        osc = IM_SPECIAL_OSC3;
    else if (strncmp(key, "noise_", 6) == 0 && type == INSTRUMENT_TYPE_SNR)
        osc = IM_SPECIAL_OSC_NOISE;
    if (osc != 0xFFu) {
        if (strcmp(key, "noise_freq") == 0)
            return IM_SPECIAL_NOISE_FREQ | osc;
        if (strstr(key, "pitch_coarse"))
            return IM_SPECIAL_PITCH_COARSE | osc;
        if (strstr(key, "pitch_fine"))
            return IM_SPECIAL_PITCH_FINE | osc;
    }
    if (strcmp(key, "filter_freq") == 0) return IM_SPECIAL_FILTER_FREQ;
    if (strcmp(key, "filter_reso") == 0) return IM_SPECIAL_FILTER_RESO;
    if (strcmp(key, "filter_drive") == 0) return IM_SPECIAL_FILTER_DRIVE;
    if (strcmp(key, "filter_type") == 0) return IM_SPECIAL_FILTER_TYPE;
    if (type == INSTRUMENT_TYPE_HAT &&
        strcmp(key, "amp_envelope_decay_choke") == 0)
        return IM_SPECIAL_HAT_DECAY_CHOKE;
    if (strcmp(key, "amp_envelope_attack") == 0) return IM_SPECIAL_AMP_ATTACK;
    if (strcmp(key, "amp_envelope_decay") == 0) return IM_SPECIAL_AMP_DECAY;
    if (strcmp(key, "amp_envelope_slope") == 0) return IM_SPECIAL_AMP_SLOPE;
    if (type == INSTRUMENT_TYPE_DRM || type == INSTRUMENT_TYPE_SNR) {
        if (strcmp(key, "pitch_envelope_decay") == 0)
            return IM_SPECIAL_PITCH_EG_DECAY;
        if (strcmp(key, "pitch_envelope_slope") == 0)
            return IM_SPECIAL_PITCH_EG_SLOPE;
        if (strcmp(key, "pitch_envelope_amount") == 0)
            return IM_SPECIAL_PITCH_EG_AMOUNT;
    }
    if (strcmp(key, "transient_wave") == 0) return IM_SPECIAL_TRANSIENT_WAVE;
    /* S087 B: osc1_type. */
    if (osc != 0xFFu && strcmp(key, "osc1_type") == 0)
        return IM_SPECIAL_OSC_TYPE | osc;
    /*
     * S088 P0: osc1_run. The classifier is the independent pre-S073 key rule
     * the boot diagnostic compares every descriptor tag against, so the
     * run-mode row must be named here too.
     */
    if (osc != 0xFFu && strcmp(key, "osc1_run") == 0)
        return IM_SPECIAL_OSC_RUN | osc;
    /*
     * S089 P2: voice_chain. Not an oscillator row (no IM_SPECIAL_OSC* bits),
     * so it is classified by key alone, like transient_freq; the boot
     * diagnostic compares every descriptor tag against this rule.
     */
    if (strcmp(key, "voice_chain") == 0) return IM_SPECIAL_VOICE_CHAIN;
    if (strcmp(key, "transient_freq") == 0) return IM_SPECIAL_TRANSIENT_FREQ;
    if (strcmp(key, "instrument_drive") == 0)
        return IM_SPECIAL_INSTRUMENT_DRIVE;
    if (strcmp(key, "lfo_rate") == 0) return IM_SPECIAL_LFO_RATE;
    /*
     * S076 P2: lfo_offset uses the IM_SPECIAL_LFO_OFFSET handler so
     * the 0..127 byte is scaled to full 32-bit phase range instead of
     * being written raw by the TYPE_UINT32 path.
     */
    if (strcmp(key, "lfo_offset") == 0) return IM_SPECIAL_LFO_OFFSET;
    /*
     * S094 P1 S1: lfo_sync uses IM_SPECIAL_LFO_SYNC so a sync change
     * recomputes the LFO's phase step (the boot diagnostic compares every
     * descriptor tag against this rule).
     */
    if (strcmp(key, "lfo_sync") == 0) return IM_SPECIAL_LFO_SYNC;
    /* S099 P1: the Advanced types' chorus type claims its unit through
     * IM_SPECIAL_FX_TYPE */
    if (strcmp(key, "chorus_type") == 0) return IM_SPECIAL_FX_TYPE;
    return IM_SPECIAL_NONE;
}

/*
 * Compare all flash special tags with the original key rules (S073 Step 2).
 *
 * What:       walks the immutable instrument registry and counts tag/classifier
 *             mismatches, without allocating a table or retaining state.
 * Why:        gives the diagnostic boot screen an on-device proof of the
 *             descriptor migration.
 * Inputs:     registry entries and descriptor rows.
 * Outputs:    mismatch count clamped to 9; zero is pass.
 * Accessors:  main.c boot_showFxBufDiagnostic().
 * Affiliates: instrumentManager_classifySpecialKey() and the host checker.
 */
uint8_t instrumentManager_specialTagSelfCheck(void)
{
    uint8_t mismatches = 0u;
    uint8_t e;

    for (e = 0u; e < instrumentManager_registryCount(); e++) {
        const instrument_registry_entry_t *entry =
            instrumentManager_registryEntryAt(e);
        uint8_t i;

        if (!entry)
            continue;
        for (i = 0u; i < entry->descriptor_count; i++) {
            const ParamDescriptor *d = &entry->descriptors[i];
            if (d->runtime.special !=
                instrumentManager_classifySpecialKey(entry->type, d->file_key) &&
                mismatches < 9u)
                mismatches++;
        }
    }
    return mismatches;
}
#endif

/*
 * Does this descriptor belong to the slot's live runtime? (S106 P7, E6/E8)
 *
 * What: nonzero when `descriptor` lies inside the registry table of the type
 * that owns the slot's runtime now (runtime_slot_type). An Advanced type
 * shares its Basic type's table with a longer count, so a Basic row on an
 * Advanced runtime passes. Why: during a deferred Scene switch the active
 * Scene's image can be of another type than the runtime still playing; G2
 * (S106 P5 revisions §9.4) refuses such writes. The test is one helper so the
 * read path (E6) and the write path use the same rule, and so a host law can
 * extract it (E8). Inputs: `own` = the registry entry of the slot's runtime
 * type (NULL refuses), the descriptor. Output: 1/0. Pure; no state.
 * Accessors: instrumentManager_readRuntimeByte(),
 * instrumentManager_writeRuntimeInternal(). Affiliates:
 * instrumentManager_registryEntry(), instrumentManager_slotType().
 */
static uint8_t instrumentManager_descriptorInEntry(
    const instrument_registry_entry_t *own, const ParamDescriptor *descriptor)
{
    return (uint8_t)(own && descriptor &&
                     descriptor >= own->descriptors &&
                     descriptor < own->descriptors + own->descriptor_count);
}

/* The current runtime byte of one instance-offset row (0 when unreadable). */
static uint8_t instrumentManager_readRuntimeByte(uint8_t slot,
                                                 const ParamDescriptor *descriptor)
{
    void *instance = instrumentManager_runtimeInstance(slot);

    if (!instance || !descriptor ||
        descriptor->runtime.kind != INSTRUMENT_BIND_INSTANCE_OFFSET)
        return 0u;
    /*
     * S106 P7 (E6, SD5): read only a row of the slot's live runtime type. In
     * the Scene-switch window a descriptor of the incoming type would read an
     * offset of another struct. 0 is the existing "unreadable" answer.
     */
    if (slot < INSTRUMENT_SLOT_COUNT &&
        !instrumentManager_descriptorInEntry(
            instrumentManager_registryEntry(instrumentManager_slotType(slot)),
            descriptor))
        return 0u;
    switch (descriptor->runtime.parameter_type) {
    case TYPE_UINT8:
        return *((uint8_t *)instance + descriptor->runtime.offset);
    case TYPE_FLT:
    case TYPE_SPECIAL_F:
    case TYPE_SPECIAL_P:
    case TYPE_SPECIAL_FILTER_F: {
        const float f = *((float *)((uint8_t *)instance + descriptor->runtime.offset));
        const float b = f * 127.0f + 0.5f;

        return (uint8_t)((b < 0.0f) ? 0 : ((b > 127.0f) ? 127 : (int)b));
    }
    default:
        return 0u;
    }
}

/*
 * Set or clear one slot's MIDI Learn delta overlay (S096 P3 C4).
 *
 * What: delta != 0 takes or keeps the (slot, local) entry, sets its base to
 * the current Morph-resolved value (or the automation-held runtime value when
 * seq_automationHoldsParameter() says automation owns it) on first use, and
 * writes clamp(base + delta) through writeRuntimeInternal() with
 * IM_WRITE_OVERLAY_APPLIED (written as given, no baseline notification;
 * S096 P3 assessment F3). delta 0 frees the entry and writes the base back
 * (a temporary write: the entry is already free, so nothing is added).
 * Inputs: slot 0..5, local descriptor index, signed delta (0 frees). Output:
 * the effective value written (0 when the row cannot take an overlay).
 * Context: foreground. Accessors: midiLearn_applySource().
 */
uint8_t instrumentManager_deltaOverlaySet(uint8_t slot, uint8_t local,
                                          int8_t delta)
{
    const instrument_type_t type = instrumentManager_slotType(slot);
    const instrument_registry_entry_t *reg = instrumentManager_registryEntry(type);
    const ParamDescriptor *descriptor;
    const kit_instrument_slot_t *instr;
    instrumentManager_overlay_t *ov;
    int16_t eff;

    if (slot >= INSTRUMENT_SLOT_COUNT || !reg || local >= reg->descriptor_count)
        return 0u;
    descriptor = &reg->descriptors[local];
    if (descriptor->runtime.kind != INSTRUMENT_BIND_INSTANCE_OFFSET ||
        (descriptor->flags & INSTRUMENT_PARAM_FLAG_MODULATABLE) == 0u)
        return 0u;
    ov = instrumentManager_overlayFind(slot, local);
    if (delta == 0) {
        if (!ov)
            return instrumentManager_readRuntimeByte(slot, descriptor);
        eff = ov->base;
        ov->local = 0xFFu;
        ov->delta = 0;
        (void)instrumentManager_writeRuntimeInternal(slot, descriptor,
                                                     (instrument_param_value_t)eff, 0u);
        return (uint8_t)eff;
    }
    if (!ov) {
        ov = instrumentManager_overlayAlloc(slot);
        if (!ov)
            return instrumentManager_readRuntimeByte(slot, descriptor);
        ov->local = local;
        ov->delta = 0;
        if (seq_automationHoldsParameter(slot, local)) {
            ov->base = instrumentManager_readRuntimeByte(slot, descriptor);
        } else {
            instr = scene_instrumentSlotConst(scene_getActiveIndex(), slot);
            ov->base = instr ? (uint8_t)instr->parameter_images.morph_interpolation[local]
                             : instrumentManager_readRuntimeByte(slot, descriptor);
        }
    }
    ov->delta = delta;
    eff = (int16_t)ov->base + (int16_t)delta;
    if (eff < 0)
        eff = 0;
    if (eff > 127)
        eff = 127;
    /* S096 P3 F3: written as given (the delta is already in it) */
    (void)instrumentManager_writeRuntimeInternal(slot, descriptor,
                                                 (instrument_param_value_t)eff,
                                                 IM_WRITE_OVERLAY_APPLIED);
    return (uint8_t)eff;
}

static uint8_t instrumentManager_writeRuntimeInternal(
    uint8_t slot, const ParamDescriptor *descriptor,
    instrument_param_value_t value,
    uint8_t notify_base_change)
{
    void *instance;
    Parameter parameter;
    /* S096 P3 F3: the value before any delta, for the baseline notification */
    const instrument_param_value_t baseValue = value;

    /*
     * Apply one descriptor value to its DSP owner.
     *
     * Inputs: slot, descriptor, descriptor-domain value, and a notification
     * flag. Output: the runtime owner receives the same write math used by
     * menu/load/morph/automation paths. Public retained writes notify
     * modulation baselines after applying; temporary LFO overlays pass
     * notify_base_change=0 so a block-local shaped value never becomes the
     * next unmodulated base.
     */
    if (!descriptor)
        return 0u;
    /*
     * The descriptor must belong to the slot's live runtime type (S106 P5
     * revisions, the Scene-change crash).
     *
     * What:       a write is refused unless the descriptor lies in the
     *             registry table of the type that owns the slot's runtime now
     *             (runtime_slot_type). An Advanced type shares its Basic
     *             type's table with a longer count, so a Basic row written to
     *             an Advanced runtime still passes.
     * Why:        during a deferred Scene switch the active Scene's image for
     *             a slot can be of another type than the runtime that still
     *             plays until the old voice goes quiet. The Morph worker
     *             (presetMorph_tick()) and every other image writer take their
     *             descriptor from the Scene's type, so before this guard they
     *             wrote that type's offsets into the old runtime: measured on
     *             the device (S106 P4 watch capture), a Colloid `fAmount` 1.0
     *             at offset 1052 of a Tetrakt slot, which is the Tetrakt's
     *             delay-line pointer; the next tkt_spaceOut() bus-faulted. A
     *             refused value is not lost: morph_interpolation[] keeps it,
     *             and the slot's reset applies the whole image to the new
     *             runtime (preset_resetAndApplyKitVoiceImage()).
     * Cost:       one registry lookup and two pointer compares per write
     *             (control rate; no render loop).
     */
    /* S106 P7: the range test is instrumentManager_descriptorInEntry(),
     * shared with the read path. */
    if (slot < INSTRUMENT_SLOT_COUNT &&
        !instrumentManager_descriptorInEntry(
            instrumentManager_registryEntry(instrumentManager_slotType(slot)),
            descriptor))
        return 0u;

    /*
     * S096 P3 C4: the delta overlay rides on every write of this slot's row.
     *
     * What:       notify_base_change 1 (menu, Morph, automation, restore):
     *             the passed value becomes the overlay's base and the row
     *             receives clamp(value + delta). 0 (a temporary LFO write):
     *             the base is kept and the row receives clamp(value + delta),
     *             so the LFO still moves the parameter under the delta.
     *             IM_WRITE_OVERLAY_APPLIED (2, from
     *             instrumentManager_deltaOverlaySet() only): the value already
     *             holds base + delta; it is written as given and notifies
     *             nothing. The modulation baseline is always notified with
     *             the value BEFORE the delta (baseValue), so an LFO centred on
     *             it never carries the delta twice.
     * Why:        S096 P3 assessment F3: the first form wrote base + delta for
     *             a temporary write too, which froze an LFO on the parameter
     *             while a delta was held, and notified base + delta.
     */
    if (slot < INSTRUMENT_SLOT_COUNT && notify_base_change != IM_WRITE_OVERLAY_APPLIED &&
        descriptor->runtime.kind == INSTRUMENT_BIND_INSTANCE_OFFSET) {
        const instrument_registry_entry_t *reg =
            instrumentManager_registryEntry(instrumentManager_slotType(slot));

        if (reg && descriptor >= reg->descriptors &&
            descriptor < reg->descriptors + reg->descriptor_count) {
            const uint8_t local = (uint8_t)(descriptor - reg->descriptors);
            instrumentManager_overlay_t *ov =
                instrumentManager_overlayFind(slot, local);

            if (ov) {
                int16_t eff;

                if (notify_base_change)
                    ov->base = (uint8_t)((value > 127u) ? 127u : value);
                eff = (int16_t)((value > 127u) ? 127u : value) + (int16_t)ov->delta;
                if (eff < 0)
                    eff = 0;
                if (eff > 127)
                    eff = 127;
                value = (instrument_param_value_t)eff;
            }
        }
    }

    if (instrumentManager_writeSpecialRuntime(slot, descriptor, value)) {
        if (notify_base_change == 1u)
            instrumentManager_noteRuntimeValueChanged(slot, descriptor, baseValue);
        return 1u;
    }

    switch (descriptor->runtime.kind) {
    case INSTRUMENT_BIND_INSTANCE_OFFSET:
        instance = instrumentManager_runtimeInstance(slot);
        if (!instance)
            return 0u;
        parameter.ptr = (void *)((uint8_t *)instance + descriptor->runtime.offset);
        parameter.type = descriptor->runtime.parameter_type;
        instrumentManager_writeParameter(parameter, value);
        if (notify_base_change == 1u)
            instrumentManager_noteRuntimeValueChanged(slot, descriptor, baseValue);
        return 1u;

    case INSTRUMENT_BIND_SLOT_DECIMATION: {
        if (slot >= INSTRUMENT_SLOT_COUNT)
            return 0u;
        /* S109: srt only; the Spc tone is its own row (spc_tone, bound to the
         * voice's space.tone). The mixer runs no SRR for an Spc slot, so this
         * byte has no effect under Spc (its cell shows "---" there). */
        mixer_decimation_rate[slot] =
            valueShaperI2F((uint8_t)((value > 127u) ? 127u : value), -0.7f);
        return 1u; }

    case INSTRUMENT_BIND_VELOCITY_AMOUNT:
        if (slot >= INSTRUMENT_SLOT_COUNT)
            return 0u;
        velocityModulators[slot].amount =
            (float)((value > 127u) ? 127u : value) / 127.0f;
        return 1u;

    case INSTRUMENT_BIND_VELOCITY_TARGET:
        /*
         * Install a velocity destination from a retained byte token.
         *
         * The parameter cell no longer carries a packed destination ID. The
         * byte is off, a local self-descriptor index, or the source voice's own
         * Morph token. Runtime installation expands it here only long enough to
         * use the existing descriptor/Scene modulation backends.
         */
        /*
         * S096 P1 SD3: on a Tetrakt slot, a token that names a velocity group
         * (a layer-A row of the nine) is applied by the voice to all four
         * layers, each with its own latched velocity; the platform node gets
         * no destination (installing INVALID also restores any supplemental
         * target). Every other token (off, a voice row, the own Morph) takes
         * the platform path, and the voice's group is cleared.
         */
        if (instrumentManager_slotType(slot) == INSTRUMENT_TYPE_TKT) {
            TetraktVoice *tkt = instrumentManager_tetraktRuntime(slot);
            const uint8_t kind = (value <= INSTRUMENT_TARGET_TOKEN_MAX_LOCAL)
                ? tetraktParameters_velocityKind((uint8_t)value) : TKT_KIND_NONE;

            Tetrakt_setVelocityKind(tkt, kind);
            if (kind != TKT_KIND_NONE)
                return instrumentManager_installVelocityModulationTarget(
                    slot, INSTRUMENT_PARAM_INVALID);
        }
        return instrumentManager_installVelocityModulationTarget(
            slot,
            instrumentManager_velocityTargetIdFromToken(
                scene_getActiveIndex(), slot, value));

    case INSTRUMENT_BIND_LFO_TARGET_VOICE:
    case INSTRUMENT_BIND_LFO_TARGET_VOICE_2:
        /*
         * Reinstall the LFO destination when its target namespace changes.
         *
         * The voice cell selects the namespace (voices 1..6 or Scene) under
         * which the sibling parameter token is interpreted. Changing that
         * namespace can move the target between disjoint ID spaces. The old
         * store-only path left the previous install — including any Scene
         * voice-Morph contribution — active until the parameter cell changed.
         *
         * The caller has already stored value in SceneData. Read the matching
         * sibling parameter cell, expand the new voice/token pair, and use the
         * normal install path so restoreLfoSupplementalTarget() clears stale
         * descriptor, decimation, and Morph state before the new target.
         */
        {
            uint8_t target_pair =
                (descriptor->runtime.kind == INSTRUMENT_BIND_LFO_TARGET_VOICE_2)
                    ? 1u : 0u;
            instrument_binding_kind_t param_kind = target_pair
                ? INSTRUMENT_BIND_LFO_TARGET_PARAM_2
                : INSTRUMENT_BIND_LFO_TARGET_PARAM;
            const kit_instrument_slot_t *source =
                scene_instrumentSlotConst(scene_getActiveIndex(), slot);
            uint8_t param_index;
            uint8_t param_token = INSTRUMENT_TARGET_TOKEN_OFF;

            if (!instrumentManager_lfoTargetVoiceValid(value))
                return 0u;
            if (source &&
                instrumentManager_descriptorIndexForBinding(
                    source->type, param_kind, &param_index)) {
                param_token =
                    source->parameter_images.instrument_parameters[param_index];
            }
            return instrumentManager_installLfoModulationTarget(
                slot, target_pair,
                instrumentManager_lfoTargetIdFromToken(
                    scene_getActiveIndex(), slot, value, param_token,
                    INSTRUMENT_TARGET_MODULATION));
        }

    case INSTRUMENT_BIND_LFO_TARGET_PARAM:
    case INSTRUMENT_BIND_LFO_TARGET_PARAM_2:
        /*
         * Install an LFO destination from retained byte cells.
         *
         * The parameter cell no longer carries a packed destination ID. The
         * paired target-voice cell supplies the namespace, and this byte
         * supplies a local descriptor/Scene index or off. Pair 2 routes to
         * Lfo::modTarget2 while pair 1 keeps using Lfo::modTarget.
         */
        {
            uint8_t target_voice = 1u;
            uint8_t target_pair =
                (descriptor->runtime.kind == INSTRUMENT_BIND_LFO_TARGET_PARAM_2)
                    ? 1u : 0u;
            instrument_binding_kind_t voice_kind = target_pair
                ? INSTRUMENT_BIND_LFO_TARGET_VOICE_2
                : INSTRUMENT_BIND_LFO_TARGET_VOICE;
            const kit_instrument_slot_t *source =
                scene_instrumentSlotConst(scene_getActiveIndex(), slot);
            uint8_t voice_index;
            if (source &&
                instrumentManager_descriptorIndexForBinding(
                    source->type, voice_kind, &voice_index)) {
                target_voice =
                    source->parameter_images.instrument_parameters[voice_index];
            }
            if (!instrumentManager_lfoTargetVoiceValid(target_voice))
                target_voice = 1u;
            return instrumentManager_installLfoModulationTarget(
                slot, target_pair,
                instrumentManager_lfoTargetIdFromToken(
                    scene_getActiveIndex(), slot, target_voice, value,
                    INSTRUMENT_TARGET_MODULATION));
        }

    default:
        return 0u;
    }
}

uint8_t instrumentManager_writeRuntime(uint8_t slot,
                                       const ParamDescriptor *descriptor,
                                       instrument_param_value_t value)
{
    return instrumentManager_writeRuntimeInternal(slot, descriptor, value, 1u);
}
