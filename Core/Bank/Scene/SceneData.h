#ifndef SCENE_DATA_H_
#define SCENE_DATA_H_

#include "InstrumentManager.h"
#include "PatternData.h"
#include "EffectTypes.h"
#include <stdint.h>

/*
 * Resident Scene ownership.
 *
 * Why: sound endpoints, Pattern data, kit membership/settings, and Scene
 * settings must travel together. Sixteen records are resident so the Bank
 * workspace can hold one Scene per physical SEQ button and write inactive
 * Scenes during edit-mask fan-out. Clients should use bounded accessors rather
 * than indexing scenes[] directly.
 *
 * Accessing code: BankData stores 16-bit Scene masks where bit N addresses
 * scenes[N]. Filesystem Bank Load/Save iterates this count while mapping
 * Bank-local `SS Name` child folders to matching resident Scene slots. Menu
 * and ButtonHandler use the same bound when SEQ buttons select, toggle, or
 * display Scene membership.
 */
#define SCENE_COUNT 16u
#define SCENE_BACKGROUND_INDEX 16u
#define SCENE_SLOT_TOTAL       17u

/*
 * Fixed-width resident object display names.
 *
 * Kit, Scene, and Instrument browser/editor names use the LCD's eight visible
 * character cells plus a local NUL terminator for C helpers. This constant
 * keeps object identity metadata in SceneData without depending on the SD
 * storage parser's naming constants.
 */
#define SCENE_OBJECT_DISPLAY_NAME_LEN 8u
typedef struct {
    /*
     * Descriptor-indexed instrument endpoint images for one kit slot.
     *
     * instrument_parameters[] is the main endpoint loaded from `[params]` and
     * edited in normal VOICE mode. morph_instrument_parameters[] is the Morph
     * endpoint loaded from `[morph]` and edited through SHIFT+VOICE.
     * morph_interpolation[] is the runtime byte image produced by the Morph
     * worker. Descriptor rows that select modulation destinations store compact
     * byte tokens; canonical target IDs are expanded only by InstrumentManager
     * when runtime targets are installed or displayed.
     */
    instrument_param_value_t instrument_parameters[INSTRUMENT_PARAM_COUNT];
    instrument_param_value_t morph_instrument_parameters[INSTRUMENT_PARAM_COUNT];
    instrument_param_value_t morph_interpolation[INSTRUMENT_PARAM_COUNT];
} instrument_parameter_images_t;

typedef struct kit_instrument_slot {
    /*
     * One swappable instrument slot inside a Kit.
     *
     * type selects which descriptor table gives meaning to the generic image
     * arrays. parameter_images stores the descriptor-indexed data for that
     * type. This struct deliberately does not store the instrument filename or
     * kit name: those are file/container metadata owned by kitset.kcg and the
     * folder name, not runtime Scene state.
     */
    instrument_type_t type;
    instrument_parameter_images_t parameter_images;
} kit_instrument_slot_t;

#define SCENE_TRACK7_DECAY_LAYERS 4u   /* S104 P1: layer 0 generic/A, 1..3 Tetrakt B..D */

typedef struct {
    /*
     * Kit-level settings that are not instrument parameter images.
     *
     * slot6_track7_decay[] and slot6_track7_morph_decay[] are the generated
     * track-7 decay endpoints (Normal, Morph) of the shared slot-6/track-7
     * voice pair, one per layer (S104 P1). Layer 0 is the generic value used
     * when slot 6 hosts a non-Choke instrument with a base
     * amp_envelope_decay row; a Tetrakt uses all four, one per layer A..D
     * (its tkt_decay_a..d rows are the track-6 values). Choke instruments use
     * real `_choke` descriptors inside their instrument file instead.
     * These are Kit-owned because they depend on the Kit's slot-6 voice
     * layout; they are never written into an instrument file.
     *
     * Per-voice audio routing used to live here but is now Scene-owned in
     * scene_settings_t. Routing is a performance/mix setting that must survive
     * root Kit swaps.
     *
     * Autosave extension rule: every new serialized Kit setting must append a
     * named Kit parameter index/getter and write through SceneData's change-
     * aware Kit store boundary. Direct assignment is reserved for boot
     * initialization or a validated whole-object commit followed by the named
     * Kit region marker. RAM: 8 B per Kit (S104 P1: was 2; +6 B x 17 resident
     * Scenes = +102 B SRAM1, approved). Affiliates: Autosave.h
     * AUTOSAVE_KIT_PARAM_*, scene_setSlot6Track7Decay(),
     * scene_seedTrack7Decays().
     */
    uint8_t slot6_track7_decay[SCENE_TRACK7_DECAY_LAYERS];
    uint8_t slot6_track7_morph_decay[SCENE_TRACK7_DECAY_LAYERS];
} kit_settings_t;

typedef struct {
    /*
     * Complete Kit payload embedded in a Scene.
     *
     * settings owns per-slot kit settings such as audio routing. instruments[]
     * owns the six swappable instrument slots and their descriptor images. Kit
     * loading replaces this structure inside the active Scene; future Scene and
     * Bank loading will embed/copy the same shape.
     */
    kit_settings_t settings;
    kit_instrument_slot_t instruments[INSTRUMENT_SLOT_COUNT];
    /*
     * Deliberately no Bank, Scene, Kit, Instrument, filename, or file-stem
     * metadata is stored in scene_t or kit_t.
     *
     * Why: root `/.hcnames` is authoritative and filesystem keys are derived
     * from its fixed-width rows, slot coordinates, and Instrument extension at
     * the immediate SD call site. Retaining those strings here would create
     * sixteen stale copies and let a selective Bank Load overwrite names for
     * unselected resident Scenes.
     *
     * Inputs/outputs: kit_t carries playable Kit settings and Instrument
     * images only. Name clients must use the filesystem identity/cache APIs.
     *
     * Affiliates: Core/Hardware/SD/filesystem.c HCNAMES helpers and
     * Core/Menu/menu.c's operation-scoped identity session.
     */
} kit_t;

/*
 * S074 master bus compressor settings: one byte each, in wire order.
 *
 * What:       indexes scene_settings_t::bus_comp[] and, in the same order,
 *             AutoSave Scene parameters 41..44, the sceneset.scg keys
 *             bus_comp_mode/amount/time/sidechain, and the PAR_BUS_COMP_*
 *             page mirrors (PAR_BUS_COMP_MODE + field).
 * Domains:    MODE 0 off, 1 St1 (DAC1: MAIN), 2 St2 (DAC2: OUT2); AMOUNT
 *             and TIME 0..127; SIDECHAIN 0 off or voice 1..6 (track 7
 *             counts as 6).
 * Why an array: one clamp table, one default table and one setter keep the
 *             four fields on the same owner path and wire order.
 * Affiliates: BusCompressor.c, Preset, Autosave, storageTypes.c, menu.c.
 */
typedef enum {
    SCENE_BUS_COMP_MODE = 0,
    SCENE_BUS_COMP_AMOUNT,
    SCENE_BUS_COMP_TIME,
    SCENE_BUS_COMP_SIDECHAIN,
    SCENE_BUS_COMP_FIELD_COUNT
} scene_bus_comp_field_t;

#define SCENE_BUS_COMP_MODE_OFF        0u
#define SCENE_BUS_COMP_MODE_ST1        1u
#define SCENE_BUS_COMP_MODE_ST2        2u
#define SCENE_BUS_COMP_SIDECHAIN_OFF   0u
/*
 * S080 Phase G chain domains. Two (condition, next) pairs per Scene; the
 * condition and next-scene tables are chainConditionNames/chainNextNames
 * (MenuText.h) and seq_chainConditionWeight()/seq_chainResolveNext()
 * (sequencer.c), which must stay in the same order.
 */
#define SCENE_CHAIN_SLOT_COUNT      2u
#define SCENE_CHAIN_CONDITION_MAX  78u
#define SCENE_CHAIN_NEXT_MAX       43u
#define SCENE_CHAIN_NEXT_STOP      43u
/*
 * Bus compressor defaults (S075 F2-B, user decision F2-Q2): mode off,
 * amount 0, time 0, sidechain off. A fresh, cleared or default-staged Scene
 * has no compression and neutral values. Used only through
 * scene_busCompDefault[] in SceneData.c, which feeds scene_busCompDefaults()
 * for every default path.
 */
#define SCENE_BUS_COMP_DEFAULT_AMOUNT  0u
#define SCENE_BUS_COMP_DEFAULT_TIME    0u

/*
 * Generator settings of one Scene (S106 P7; S106 P6 §6.1).
 *
 * What: per track, the generator type (bits 0..6; 0 = off, the registry order
 * is the storage schema) with ato in bit 7, five 7-bit Normal lanes and
 * their five Morph endpoints. The three arrays are one contiguous 77-byte
 * block, so one setter (scene_setGenByte()) and one AutoSave range cover all
 * of them by byte offset. Why: every generator type uses the same lanes; a
 * type's fields are bit ranges inside them (GeneratorEngine.h field table),
 * so a later type needs no new Scene bytes. Defaults: all zero (off, ato off,
 * lanes 0). Persistence: AutoSave Scene cells 76..152 (v4); sceneset keys
 * gen_type, gen_lane, gen_lane_morph. RAM: 77 B x 17 Scenes. Writers:
 * scene_setGenByte() (menu, AutoSave apply, copy/clear) and the whole-Scene
 * commits (Scene Load, the boot reader, the Scene 17 build). Readers:
 * GeneratorEngine (scene_getGenSettings()). Affiliates:
 * PRESET_TRACK_SETTINGS_FIELDS/ROWS (presetManager.c).
 */
#define SCENE_GEN_LANES           5u
#define SCENE_GEN_OFFSET_TYPE     0u
#define SCENE_GEN_OFFSET_LANE     (NUM_TRACKS)
#define SCENE_GEN_OFFSET_MORPH    (NUM_TRACKS + NUM_TRACKS * SCENE_GEN_LANES)
#define SCENE_GEN_BYTES           (NUM_TRACKS * (1u + 2u * SCENE_GEN_LANES))
typedef struct {
    uint8_t type[NUM_TRACKS];
    uint8_t lane[NUM_TRACKS][SCENE_GEN_LANES];
    uint8_t lane_morph[NUM_TRACKS][SCENE_GEN_LANES];
} scene_gen_settings_t;

typedef struct {
    /*
     * Scene-level global Morph amount, 0..255.
     *
     * This is the visible PERF "mrp" value and the last bulk-set amount. Runtime
     * Morph is applied from voice_morph_amount[] below; setting this field
     * through Preset also writes all six per-voice values.
     */
    uint8_t morph_amount;
    /*
     * Per-voice Morph amounts, 0..255.
     *
     * These are Scene settings, not Kit or instrument-file data. The six values
     * select how far each swappable instrument slot is interpolated between its
     * main endpoint image and morph endpoint image. The overall PERF Morph
     * field remains as the visible bulk-set value, but runtime Morph is always
     * applied from these per-slot amounts.
     *
     * Clients: PERF per-voice Morph controls, MIDI CC1 on a voice channel,
     * preset_morph() bulk-set, preset_setInstrumentParameter() endpoint refresh,
     * and future sceneset.scg load/save. The values are indexed by slot, not by
     * instrument type, so changing the instrument in a slot does not require a
     * hardcoded parameter map.
     */
    uint8_t voice_morph_amount[INSTRUMENT_SLOT_COUNT];
    /*
     * Per-voice Scene mix settings.
     *
     * audio_out is retained per instrument slot in the current mixer route
     * domain 0..5. Preset clamps it against the DSP mixer constants before
     * writing mixer_audioRouting[], keeping SceneData free of mixer includes.
     *
     * fx_send_amount and fx_send_morph are the Normal and Morph endpoints of
     * the per-voice FX send (0..127; Morph endpoint S075 F2-H). The live send
     * is interpolated by the voice's resolved Morph amount each audio block;
     * step automation overrides both endpoints while its step plays.
     * fader_setting is 0..SCENE_FADER_SETTING_MAX
     * (0..3): pre (normal/pre-FX), pst (post-FX), fx (FX-only) and xfd (dry
     * to FX crossfade, S074), interpreted by the mixer FX path. Preset
     * setters store the values and the live mixer applies the selected mode.
     *
     * These fields are indexed by instrument slot, not by track. Track 7
     * continues to share slot 6's voice/mix identity.
    */
    uint8_t audio_out[INSTRUMENT_SLOT_COUNT];
    uint8_t fx_send_amount[INSTRUMENT_SLOT_COUNT];
    uint8_t fx_send_morph[INSTRUMENT_SLOT_COUNT];
    uint8_t fader_setting[INSTRUMENT_SLOT_COUNT];
    /*
     * Per-track MIDI assignment settings retained with the Scene.
     *
     * The current bridge stores one MIDI channel and note per sequencer track.
     * Channels are 1..16 in accessors; a future MIDI cleanup may add 0 as an
     * off sentinel. These fields belong to Scene settings, not kitset.kcg or
     * instrument files, because changing a Kit should not rewrite track MIDI
     * input identity.
     */
    uint8_t midi_channel[NUM_TRACKS];
    uint8_t midi_note[NUM_TRACKS];
    /*
     * Scene-level Effect Morph amount, 0..255.
     *
     * This is a Scene parameter, not part of the retained Effect record or
     * the `.fx` file. AutoSave stores it as Scene parameter 40; SceneData is
     * the sole writer so the value is always dirty-marked with its owner.
     */
    uint8_t effect_morph_amount;
    /*
     * S074 master bus compressor: cmp, cam, ctm, csc, indexed by
     * scene_bus_comp_field_t.
     *
     * These are Scene settings, not Kit or Effect data: they travel with
     * Scene and Bank save/load, sceneset.scg (bus_comp_* keys) and AutoSave
     * (Scene parameters 41..44). Written through scene_setBusCompSetting()
     * except during validated initialization/whole-Scene staging.
     * +4 B per Scene, +64 B SRAM1 in scenes[16] (approved 2026-09-29).
     */
    uint8_t bus_comp[SCENE_BUS_COMP_FIELD_COUNT];
    /*
     * Per-track Morph endpoints for length, scale, and shuffle (S078 §5.4).
     *
     * What: the Morph endpoint values for three track parameters, stored per
     * Scene. The Normal values live in pat_scene_region_t (Pattern data); these
     * are the Morph endpoints interpolated by the voice Morph amount. Why: the
     * Morph system is Scene-level - Patterns store step/track data, Scenes own
     * Morph endpoints. Tracks 6 and 7 share voice 6's Morph amount
     * (voice_morph_amount[5]) but may have different endpoints here. Inputs:
     * sceneset.scg load and AutoSave restore. Outputs: the effective track
     * getters in presetMorphEngine.c interpolate between Pattern Normal values
     * and these endpoints. RAM: 21 bytes per Scene (3 x 7), 336 bytes total
     * across 16 Scenes. Affiliates: scene_setTrackMorph*() setters,
     * Autosave Scene parameter cells 51..71, filesystem.c sceneset writer.
     */
    uint8_t track_morph_length[NUM_TRACKS];
    uint8_t track_morph_scale[NUM_TRACKS];
    uint8_t track_morph_shuffle[NUM_TRACKS];
    /*
     * Scene chain settings (S080 G1, P2).
     *
     * What: chain_condition[0..1] = cn1/cn2 (0..78: nul, xal, bal, x01..x64,
     * b01..b64, r1x..r9x, r1b..r9b, 1:4..4:4, 1:8..8:8, >01..>16, fix, fib,
     * !fx, !fb, lox, lob, !lx, !lb); chain_next[0..1] = nx1/nx2 (0..43: slf,
     * nxt, prv, s01..s16, r01..r16, r+1..r+4, r-1..r-4, stp). Zero = nul / slf
     * = no chaining. Why: per-Scene automatic transitions (plan §4). They copy
     * and clear with the Scene but never fan out through the VOICE edit mask.
     * Inputs: chain editor, sceneset.scg, AutoSave restore, copy/clear.
     * Outputs: seq_chainEvaluate() (TIM3, single-byte reads). Storage:
     * sceneset keys chain_condition/chain_next; AutoSave Scene cells 72..75.
     * RAM: 4 B per Scene, 64 B across scenes[16]. Affiliates:
     * scene_setChainCondition()/scene_setChainNext() (the only writers).
     */
    uint8_t chain_condition[SCENE_CHAIN_SLOT_COUNT];
    uint8_t chain_next[SCENE_CHAIN_SLOT_COUNT];
    /* S106 P7: generator type/ato and lanes (scene_gen_settings_t above). */
    scene_gen_settings_t gen;
    /*
     * Autosave extension rule for Scene settings.
     *
     * A future serialized byte is not complete until it has a named index,
     * live getter branch, and SceneData setter using the common change-aware
     * store helper. Direct assignments are limited to initialization or a
     * validated whole-Scene commit followed by the Scene region marker. Why:
     * this keeps getter order and dirty-bit order identical. Affiliates:
     * Autosave's Scene parameter enum and Preset's retained setters.
     */
} scene_settings_t;

_Static_assert(sizeof(scene_gen_settings_t) == SCENE_GEN_BYTES &&
               SCENE_GEN_BYTES == 77u,
               "the generator block is 77 contiguous bytes (S106 P7)");

typedef struct {
    /*
     * Resident Scene record.
     *
     * settings holds Scene-level performance/settings data and kit holds the
     * embedded six-slot Kit. Pattern data is owned by PatternData.c's static
     * Scene-indexed address/pool/bitmap regions; it is not embedded in
     * scene_t.
     *
     * A Scene display name is intentionally absent. It is card-resident
     * metadata owned by fixed rows 1..16 of root `/.hcnames`, rather than
     * playable Scene state. The former sixteen nine-byte mirrors wasted
     * nonvolatile SRAM and could diverge after a mask-selective Bank Load.
     * Menu now borrows only the one row required by a Scene Load/Save
     * operation; Bank operations borrow the existing general-purpose cache for
     * their complete 129-row transaction.
     *
     * Inputs: filesystem loaders copy validated settings and Kit payload;
     * PatternData owns the separate live Pattern region. Outputs: Menu and Bank name writers use filesystem HCNAMES
     * helpers. Affiliates: filesystem.c and Core/Menu/menu.c.
    */
    scene_settings_t settings;
    /*
     * Scene-retained Effect (Session 072, Effects Phase 5 step 3).
     *
     * The Effect belongs to this Scene, never to its Kit. SceneData setters
     * and whole-record commits own all retained writes; each scalar setter
     * marks its ordered AutoSave Effect cell and whole commits mark the full
     * live Effect region. Readers use scene_effectConst().
     */
    effect_record_t effect;
    kit_t kit;
} scene_t;

extern scene_t scenes[SCENE_COUNT];

/*
 * Initialize every resident Scene record.
 *
 * Inputs: none. Output: scenes[] is cleared, the active Scene index is reset,
 * safe default Scene settings are established, each kit slot is reset through
 * InstrumentManager, and PatternData initializes per-Scene pattern defaults.
 * This is called at boot before filesystem-loaded Kit data is applied.
 */
void scene_initAll(void);
/*
 * Validate a resident Scene index.
 *
 * Input: candidate Scene index. Output: nonzero when it is within the current
 * SCENE_COUNT allocation. Bank work will increase SCENE_COUNT; callers should
 * use this helper rather than hardcoding the current single-Scene bridge.
 */
uint8_t scene_indexValid(uint8_t scene_index);
/*
 * Borrow a mutable Scene record.
 *
 * Input: resident Scene index. Output: pointer to the Scene or NULL for an
 * invalid index. Mutating callers are Preset, filesystem apply, PatternData,
 * and future Bank/Scene loaders; DSP code should prefer owner APIs rather than
 * editing Scene storage directly.
 */
scene_t *scene_get(uint8_t scene_index);
/*
 * Borrow a read-only Scene record.
 *
 * Input: resident Scene index. Output: const pointer to the Scene or NULL for
 * invalid index. Clients use this for display, validation, and runtime apply
 * decisions that must not mutate retained Scene data.
 */
const scene_t *scene_getConst(uint8_t scene_index);
/*
 * Read the active Scene index.
 *
 * Inputs: none. Output: current resident Scene index selected for menu/runtime
 * apply. With SCENE_COUNT=1 this returns 0, but keeping the accessor preserves
 * the future Bank scene-switch boundary.
 */
uint8_t scene_getActiveIndex(void);
/*
 * Select the active resident Scene record.
 *
 * Input: resident Scene index. Output: nonzero on success. This changes the
 * identity only; Preset owns any runtime DSP apply so selecting a record cannot
 * unexpectedly perform a large foreground update.
 */
uint8_t scene_selectActive(uint8_t scene_index);
/*
 * Scene 17 background Scene accessors (S082 P1).
 */
uint8_t scene_backgroundExists(void);
uint8_t scene_backgroundHomeIndex(void);
uint8_t scene_playableIndexValid(uint8_t scene_index);
void scene_backgroundBegin(uint8_t home_index);
void scene_backgroundRelease(void);
/*
 * Borrow a mutable instrument slot from a Scene's embedded Kit.
 *
 * Inputs: Scene index and zero-based instrument slot. Output: pointer to the
 * slot or NULL for invalid coordinates. Filesystem load and Preset setters use
 * this to write descriptor images while keeping slot bounds centralized.
 */
kit_instrument_slot_t *scene_instrumentSlot(uint8_t scene_index, uint8_t slot);
/*
 * Borrow a read-only instrument slot from a Scene's embedded Kit.
 *
 * Inputs: Scene index and zero-based instrument slot. Output: const pointer to
 * the slot or NULL for invalid coordinates. Menu, InstrumentManager, and target
 * browsers use this to resolve the slot's current instrument type and images.
 */
const kit_instrument_slot_t *scene_instrumentSlotConst(uint8_t scene_index,
                                                       uint8_t slot);
/*
 * Report whether two resident Scenes share one edit layout (plan §7.4).
 *
 * Inputs: two Scene indices. Output: nonzero when both exist, their Effect
 * record types are equal, and all six Kit instrument slot types are equal
 * slot by slot.
 *
 * Why: a VOICE edit-mask fan-out writes the same descriptor or lane index into
 * every masked Scene. That index names the same parameter only when layouts
 * match, so this is the rule behind the selection gate and re-validation
 * (S072 Step 10, A44, F5). The raw Effect type byte is compared; SceneData
 * stays independent of EffectsManager. Clients: Menu and BankData. Read-only;
 * no AutoSave side effect.
 */
uint8_t scene_editLayoutMatches(uint8_t scene_a, uint8_t scene_b);
/*
 * Store one track's MIDI channel setting.
 *
 * Inputs: Scene index, track index, and requested channel 0..17 (S083):
 * 0 = unassigned (`glb`, the track follows the global channel), 1..16,
 * 17 = MIDI_TRACK_CHANNEL_OFF (`off`, no MIDI channel). Values above 17
 * clamp to `off`. A changed byte marks the track's AutoSave Scene cell.
 */
void scene_setTrackMidiChannel(uint8_t scene_index, uint8_t track,
                               uint8_t channel);
/*
 * Store one byte of a Scene's generator block (S106 P7).
 * Inputs: Scene, byte offset 0..76 (SCENE_GEN_OFFSET_*), value (lanes are
 * masked to 7 bits; the type byte keeps bit 7 = ato). Output: a changed byte
 * marks AutoSave cell AUTOSAVE_SCENE_PARAM_GEN_BASE + offset and the Scene's
 * card-clean bit (scene_storeParameterByte()), then tells GeneratorEngine.
 */
void scene_setGenByte(uint8_t scene_index, uint8_t offset, uint8_t value);
/* The Scene's generator block, read-only, or NULL (S106 P7). */
const scene_gen_settings_t *scene_getGenSettings(uint8_t scene_index);
/*
 * A Scene's settings were replaced as a whole (S106 P7, RE5).
 * Called after every direct whole-Scene write (Scene/Bank Load, the boot
 * reader, the Scene 17 build); setter writes notify per byte instead.
 */
void scene_settingsReplaced(uint8_t scene_index);
/*
 * Read one track's MIDI channel setting.
 *
 * Inputs: Scene index and track index. Output: the stored 1..16 channel,
 * 17 (MIDI_TRACK_CHANNEL_OFF) for `off`, or 0 when the track is unassigned
 * (it follows G), the coordinates are invalid or the byte is out of range.
 * The pre-S083 track+1 fallback is gone.
 */
uint8_t scene_getTrackMidiChannel(uint8_t scene_index, uint8_t track);
/*
 * Store one track's MIDI note setting.
 *
 * Inputs: Scene index, track index, and note 0..128 (S083): 0 = `on` (no
 * root), 1..127 = root, 128 = MIDI_TRACK_NOTE_OFF (`off`, no notes in or
 * out). Values above 128 clamp to `off`. The setting belongs to Scene track
 * configuration rather than instrument files.
 */
void scene_setTrackMidiNote(uint8_t scene_index, uint8_t track, uint8_t note);
/*
 * Read one track's MIDI note setting.
 *
 * Inputs: Scene index and track index. Output: 0 = `on` (also invalid/stale
 * data), 1..127 = root, 128 = `off` (MIDI_TRACK_NOTE_OFF). MIDI and menu code use this rather than reading the
 * settings array directly.
 */
uint8_t scene_getTrackMidiNote(uint8_t scene_index, uint8_t track);
/*
 * Store the Scene-wide Morph amount through its retained owner.
 *
 * Inputs: resident Scene plus a 0..255 amount. Outputs: changed storage is
 * committed before its named AutoSave bit; equal values and invalid Scenes do
 * nothing. Runtime Morph apply remains Preset-owned. S075 removed the former
 * global decimation setter with the parameter.
 */
void scene_setMorphAmount(uint8_t scene_index, uint8_t amount);
/*
 * Scene-retained per-slot Morph accessors.
 *
 * Inputs use resident Scene index and zero-based instrument slot. Outputs are
 * bounded 0..255 values or no-op/0 for invalid coordinates. Changed setter
 * values also notify their named Autosave cells; identical values do not.
 * Preset uses these to keep per-voice Morph amount ownership in SceneData while
 * the Morph worker remains an apply-only engine.
 */
void scene_setVoiceMorphAmount(uint8_t scene_index, uint8_t slot,
                               uint8_t amount);
uint8_t scene_getVoiceMorphAmount(uint8_t scene_index, uint8_t slot);
void scene_setAllVoiceMorphAmounts(uint8_t scene_index, uint8_t amount);
/*
 * Scene-retained per-voice mix setting accessors.
 *
 * Inputs use resident Scene index plus zero-based instrument slot. Setters are
 * no-ops for invalid coordinates and clamp retained values to their storage
 * domains. Getters return safe defaults so callers can display/apply without
 * copying SceneData's layout or reimplementing slot bounds.
 *
 * Clients/affiliates: storageTypes sceneset parsing, Menu VOICE mix Scene
 * setting cells, Preset runtime apply, and future Scene Save/Bank copy code.
 * All setters commit normalized retained bytes before change-aware Autosave
 * notification; getters and runtime apply never produce dirty work.
 */
void scene_setVoiceAudioOut(uint8_t scene_index, uint8_t slot,
                            uint8_t route);
uint8_t scene_getVoiceAudioOut(uint8_t scene_index, uint8_t slot);
void scene_setVoiceFxSendAmount(uint8_t scene_index, uint8_t slot,
                                uint8_t amount);
uint8_t scene_getVoiceFxSendAmount(uint8_t scene_index, uint8_t slot);
/*
 * Morph endpoint of one voice's FX send (S075 F2-H).
 *
 * What: stores/returns the retained 0..127 Morph endpoint through the
 * change-aware Scene owner. The setter marks AutoSave cell
 * AUTOSAVE_SCENE_PARAM_FX_SEND_MORPH_BASE + slot only when the byte changes;
 * invalid Scene/slot reads return 0. Clients: Preset, Menu, copy/clear and
 * AutoSave restore. Affiliate: the Normal endpoint above and `fx_send_morph`
 * in sceneset.scg.
 */
void scene_setVoiceFxSendMorph(uint8_t scene_index, uint8_t slot,
                               uint8_t amount);
uint8_t scene_getVoiceFxSendMorph(uint8_t scene_index, uint8_t slot);
/*
 * Largest stored fader mode (S074): 0 pre, 1 pst, 2 fx, 3 xfd.
 *
 * What: the single domain limit for fader_setting[]. The SceneData setter
 * and getter, Preset's setter, the sceneset.scg parser and the Menu clamp
 * all use it. mixer.c asserts that it equals MIXER_FADER_XFD, so SceneData
 * stays free of mixer includes while the two cannot drift. A future mode
 * raises this value and adds a mixer branch and a Menu label.
 */
#define SCENE_FADER_SETTING_MAX 3u
void scene_setVoiceFaderSetting(uint8_t scene_index, uint8_t slot,
                                uint8_t mode);
uint8_t scene_getVoiceFaderSetting(uint8_t scene_index, uint8_t slot);
/*
 * Kit-owned generated track-7 decay accessors (S104 P1: one per layer).
 *
 * Inputs: resident Scene index, layer 0..3 (0 = the generic non-Choke
 * value and Tetrakt layer A; 1..3 = Tetrakt B..D) and a 0..127 endpoint for
 * setters. Outputs: retained Normal/Morph values, or 0 for an invalid Scene
 * or layer. Changed final values mark their named Kit AutoSave cells after
 * storage; equal values do not schedule work. scene_seedTrack7Decays()
 * fills the endpoints a loaded Kit did not carry from slot 6's own track-6
 * decays (a staged Kit); scene_seedResidentTrack7Decays() does the same for
 * a resident Scene through the setters (Instrument Load into slot 6).
 */
void scene_setSlot6Track7Decay(uint8_t scene_index, uint8_t layer, uint8_t value);
uint8_t scene_getSlot6Track7Decay(uint8_t scene_index, uint8_t layer);
void scene_setSlot6Track7MorphDecay(uint8_t scene_index, uint8_t layer,
                                    uint8_t value);
uint8_t scene_getSlot6Track7MorphDecay(uint8_t scene_index, uint8_t layer);
void scene_seedTrack7Decays(kit_t *kit, uint8_t seen_mask);
void scene_seedResidentTrack7Decays(uint8_t scene_index);

/*
 * Scene Effect accessors (Session 072, Effects Phase 5 step 3).
 *
 * These declarations define the single mutation boundary for the retained
 * Effect record and its Scene-level Morph amount. Setters normalize input,
 * store first, then mark exactly the matching AutoSave cell and invalidate
 * the card-clean bit; equal values and invalid coordinates are no-ops.
 */
const effect_record_t *scene_effectConst(uint8_t scene_index);
void scene_effectRecordDefaults(effect_record_t *record);
uint8_t scene_commitEffectRecord(uint8_t scene_index,
                                 const effect_record_t *record);
/*
 * In-place whole-record commit pair (Session 072, Effects Phase 5 step 4).
 *
 * EffectsManager obtains the mutable retained record, rewrites it, and must
 * immediately close the pair with scene_finishEffectWholeCommit(). The close
 * normalizes sequence fields, marks the type token plus all live Effect cells,
 * and invalidates the Scene card-clean bit without putting a 420-byte copy on
 * the caller's stack. No other writer may use the mutable pointer.
 */
effect_record_t *scene_effectRecordForWholeCommit(uint8_t scene_index);
void scene_finishEffectWholeCommit(uint8_t scene_index);
void scene_setEffectNormalParameter(uint8_t scene_index, uint8_t index,
                                    uint8_t value);
void scene_setEffectMorphParameter(uint8_t scene_index, uint8_t index,
                                   uint8_t value);
void scene_setEffectSeqRunMode(uint8_t scene_index, uint8_t mode);
void scene_setEffectSeqLength(uint8_t scene_index, uint8_t length);
void scene_setEffectSeqStepScale(uint8_t scene_index, uint8_t scale);
void scene_setEffectSeqLaneValue(uint8_t scene_index, uint8_t step,
                                 uint8_t lane, uint8_t value);
void scene_setEffectSeqLaneLocked(uint8_t scene_index, uint8_t step,
                                  uint8_t lane, uint8_t locked);
void scene_setEffectMorphAmount(uint8_t scene_index, uint8_t amount);
uint8_t scene_getEffectMorphAmount(uint8_t scene_index);

/*
 * S074 master bus compressor accessors (cmp, cam, ctm, csc).
 *
 * scene_busCompDefaults() writes off, 0, 0, off (S075 F2-B) into a settings
 * image for every fresh/staged/emptied Scene path. scene_busCompClamp() applies the
 * field domain (mode 0..2, amount/time 0..127, sidechain 0..6), returning 0
 * for an invalid field. scene_setBusCompSetting() clamps and commits through
 * the change-aware Scene store; scene_getBusCompSetting() returns the retained
 * byte or 0 for an invalid Scene/field. No runtime push is performed: the
 * compressor reads the active Scene every block.
 * Affiliates: Preset, Autosave, storageTypes.c, BusCompressor.c, menu.c.
 */
void scene_busCompDefaults(scene_settings_t *settings);
uint8_t scene_busCompClamp(uint8_t field, uint8_t value);
void scene_setBusCompSetting(uint8_t scene_index, uint8_t field,
                             uint8_t value);
uint8_t scene_getBusCompSetting(uint8_t scene_index, uint8_t field);

/*
 * Per-track Morph endpoints (S078 §5.4).
 *
 * What: store or read one track's Morph endpoint for length, scale, or shuffle
 * in the Scene settings. Setters clamp to the parameter domain (length
 * 1..NUM_STEPS, scale 0..STEP_SCALE_COUNT-1, shuffle 0..127), store through the
 * change-aware scene_storeParameterByte() funnel, and mark the matching
 * AutoSave Scene cell. Getters return the retained value. Inputs: resident
 * Scene index, track 0..6, value. Outputs: retained Scene data updated.
 * Affiliates: Autosave Scene parameter cells 51..71, presetMorphEngine.c
 * effective-value getters, filesystem.c sceneset writer.
 */
void scene_setTrackMorphLength(uint8_t scene_index, uint8_t track,
                               uint8_t value);
uint8_t scene_getTrackMorphLength(uint8_t scene_index, uint8_t track);
void scene_setTrackMorphScale(uint8_t scene_index, uint8_t track,
                              uint8_t value);
uint8_t scene_getTrackMorphScale(uint8_t scene_index, uint8_t track);
void scene_setTrackMorphShuffle(uint8_t scene_index, uint8_t track,
                                uint8_t value);
uint8_t scene_getTrackMorphShuffle(uint8_t scene_index, uint8_t track);

/*
 * Scene chain accessors (S080 G2).
 *
 * Setters clamp (condition 0..78, next 0..43), commit through the change-aware
 * Scene store (AutoSave cell + card-clean bit) and ignore invalid Scene/slot.
 * Getters return 0 for invalid coordinates and are single-byte SRAM reads, so
 * the TIM3 chain evaluator may call them. Clients: chain editor (menu.c),
 * scene_commitSettings(), AutoSave restore, seq_chainEvaluate().
 */
void scene_setChainCondition(uint8_t scene_index, uint8_t slot, uint8_t value);
uint8_t scene_getChainCondition(uint8_t scene_index, uint8_t slot);
void scene_setChainNext(uint8_t scene_index, uint8_t slot, uint8_t value);
uint8_t scene_getChainNext(uint8_t scene_index, uint8_t slot);

/*
 * Whole-settings defaults and commit for copy/clear (S075).
 *
 * scene_settingsDefaults(): the settings of a fresh Scene (as Scene Load's
 * stage defaults: MIDI channel track+1, note MIDI_DEFAULT_TRIGGER_NOTE,
 * default audio route per slot, FX send Normal and Morph endpoints 0, fader
 * pre, Morph amounts 0, Effect
 * Morph 0, bus compressor off/0/0/off). scene_commitSettings(): copies a
 * complete settings image into one Scene field by field through the
 * change-aware setters, so every changed byte marks its own AutoSave cell and
 * the card-clean bit; no runtime apply (Preset owns that). Why: `copy scene
 * settings`, `copy scene`, `clear scene` and `clear scene settings` replace
 * all `sceneset.scg` fields without a second writer of retained Scene data.
 * Inputs: Scene index and a source image (which may be another Scene's live
 * settings). Output: nonzero when any byte changed. Clients: copyOps.c,
 * clearOps.c. Affiliates: Autosave Scene cells, preset_applySceneSettings().
 */
void scene_settingsDefaults(scene_settings_t *out);
uint8_t scene_commitSettings(uint8_t scene_index, const scene_settings_t *src);

/*
 * Reset one Scene's Kit to the fresh-Scene Kit (S075, `clear scene` on a
 * Scene that is not active).
 *
 * Output: the six slots hold the default types (DRM, DRM, DRM, SNR, CYM, HAT)
 * with descriptor defaults, the slot-6/track-7 decay pair is 0, the whole Kit
 * is marked for AutoSave and the card-clean bit is cleared. Never called for
 * the active Scene (its Kit is kept, user B11); no runtime apply. Client:
 * clearOps.c.
 */
void scene_resetKitToDefaults(uint8_t scene_index);
/*
 * Reset one resident Scene's retained data to the empty Scene (S082 B3).
 *
 * What: settings, Kit (default types) and Effect are reset; Pattern, HCNAMES,
 * present bit and edit masks belong to their owners (caller).
 * Accessors: filesystem_bootReaderEmptyScene(), filesystem_bankEmptyScenes().
 */
void scene_resetResidentToEmpty(uint8_t scene_index);

/*
 * Replace one Scene's whole Kit (S075, `copy kit` and `copy scene`).
 *
 * What: copies the six Instrument slots and the Kit settings (including the
 * slot-6/track-7 decay pair) from a resident source Kit, marks the whole Kit
 * for AutoSave and clears the card-clean bit. Why: SceneData is the only
 * writer of retained Scene data; copy/clear must not assign scene_t fields
 * itself. Inputs: destination Scene and a source Kit (another Scene's live
 * Kit). Output: nonzero when committed. No runtime apply and no Bank-present
 * change (the caller owns both). Client: copyOps.c.
 */
uint8_t scene_commitKit(uint8_t scene_index, const kit_t *kit);

#endif
