/*
 * Autosave.h -- fixed working-Bank record layout, live-byte projection, and
 * validation.
 *
 * This module owns the binary wire contract, the single retained dirty mask,
 * and transformations used by the background ping-pong writer. It does not
 * own a filesystem handle, scheduler, or transaction patch cache;
 * filesystem.c remains the sole AsyncFATFS owner and supplies caller-owned
 * stream/patch storage.
 */
#ifndef AUTOSAVE_H_
#define AUTOSAVE_H_

#include <stdint.h>

/* Hidden root filenames selected for the two ping-pong records. */
#define AUTOSAVE_RECORD_A_FILENAME ".hcprms1"
#define AUTOSAVE_RECORD_B_FILENAME ".hcprms2"
#define AUTOSAVE_RECORD_FILE_COUNT 2u

/*
 * The first 64 bytes are record-control data rather than mutable Bank payload.
 *
 * Inputs/outputs: validation and writer transforms address these absolute
 * offsets. Why: generation, checksum, and final commit state must never share
 * mutation bits with musical parameters. Affiliates: Autosave.c CRC handling
 * and filesystem.c's commit-last transaction.
 */
#define AUTOSAVE_HEADER_BYTES                64u
#define AUTOSAVE_HEADER_MAGIC_OFFSET          0u
#define AUTOSAVE_HEADER_VERSION_OFFSET        4u
#define AUTOSAVE_HEADER_COMMIT_OFFSET         5u
#define AUTOSAVE_HEADER_GENERATION_OFFSET     8u
#define AUTOSAVE_HEADER_CRC32C_OFFSET        12u
/* One-byte writer witness; generation, not this wrapping byte, selects A/B. */
#define AUTOSAVE_HEADER_PROBE_COUNTER_OFFSET 16u
/*
 * Session 072 step 6 format version for the scalar AutoSave record.
 *
 * What: identifies the 161-row HCNAMES identity image (Pattern rows 129..144
 * plus Effect rows 145..160), the Effect source field at Effect-relative
 * 430..431, and a live Effect reader. Why: version 2 records carry no Effect
 * provenance and a 145-row identity image, so they must not be interpreted;
 * they are rejected and a fresh baseline is created. Affiliates:
 * autosave_streamValidationUpdate(), filesystem_autosaveBootReaderBlocking(),
 * and HCNAMES Pattern/Effect provenance.
 */
/*
 * S106 P7 (version 4): the Scene parameter allocation grows 118 -> 182 cells
 * (live 76 -> 153, the generator block at 76..152) and the Effect region
 * moves 128 -> 192 and shrinks 512 -> 448 (437 parameter cells; 419 live).
 * Records and masks keep their size. A v3 record is rejected and a fresh
 * baseline is created (no migration).
 */
#define AUTOSAVE_HEADER_FORMAT_VERSION        4u
#define AUTOSAVE_HEADER_COMMIT_VALID        0xa5u

/*
 * Fixed parameter-record geometry.
 *
 * The 3,856-byte mutation mask has one bit for each byte in the 30,848-byte
 * payload. Inputs are the requested 128-byte Bank plus sixteen 1,920-byte
 * Scenes. Output is one exact 34,768-byte wire record including the 64-byte
 * header. Initial creation clears every bit and parameter byte; runtime drain
 * copy-forwards the mask while clearing only sampled/nonexistent positions.
 */
#define AUTOSAVE_MASK_BYTES                3856u
#define AUTOSAVE_BANK_SECTION_BYTES         128u
#define AUTOSAVE_SCENE_COUNT                 16u
#define AUTOSAVE_SCENE_SECTION_BYTES       1920u
#define AUTOSAVE_EFFECT_SECTION_BYTES       448u
#define AUTOSAVE_KIT_SECTION_BYTES         1280u
#define AUTOSAVE_INSTRUMENTS_PER_KIT          6u
#define AUTOSAVE_INSTRUMENT_RECORD_BYTES    192u
#define AUTOSAVE_INSTRUMENT_PARAMETER_BYTES  72u
#define AUTOSAVE_PAYLOAD_BYTES \
    (AUTOSAVE_BANK_SECTION_BYTES + \
     (AUTOSAVE_SCENE_COUNT * AUTOSAVE_SCENE_SECTION_BYTES))
#define AUTOSAVE_RECORD_BYTES \
    (AUTOSAVE_HEADER_BYTES + AUTOSAVE_MASK_BYTES + AUTOSAVE_PAYLOAD_BYTES)

/*
 * Phase C source-field geometry.
 *
 * What: each Scene, Kit, and Instrument sub-object carries one 2-byte
 * little-endian HCNAMES provenance value immediately after its name. Why:
 * the future boot reader must compare autosaved contents with the source
 * recorded by the filesystem. The bytes are absorbed from existing reserved
 * header/tail space, so section boundaries, mask size, payload size, and
 * record size remain unchanged. Affiliates: filesystem_residentSource(),
 * autosave_getLivePayloadByte(), and autosave_markSourceDirty().
 */
#define AUTOSAVE_NAME_BYTES                   8u
#define AUTOSAVE_SOURCE_BYTES                  2u
#define AUTOSAVE_SCENE_SOURCE_OFFSET           8u
#define AUTOSAVE_KIT_SOURCE_OFFSET             8u
#define AUTOSAVE_INSTRUMENT_SOURCE_OFFSET     11u
/*
 * Total HCNAMES identity rows in the scalar AutoSave image.
 *
 * What: aligns the record's resident-name arrays with the filesystem's
 * Bank/Scene/Kit/Instrument/Pattern rows 0..144. Why: Pattern provenance is
 * part of the identity image even though Pattern payload bytes are stored in
 * separate PAT4 files. Inputs/outputs: compile-time row count used by the
 * initial record formatter, CRC stream, validators, and static asserts; it
 * does not allocate a new static array in Autosave.c.
 * Affiliates: filesystem.c's FS_RESIDENT_NAMES_ROW_COUNT and the Pattern
 * dirty/HNAMES lifecycle.
 */
#define AUTOSAVE_HCNAMES_ROW_COUNT           161u
#define AUTOSAVE_HCNAMES_ROW_BYTES             9u

/* HCNAMES' fixed Bank / Scene / Kit / Instrument row ownership. */
/* Row zero is the Bank object; rows 1..128 cover its Scene hierarchy. */
#define AUTOSAVE_HCNAMES_BANK_ROW            0u
#define AUTOSAVE_HCNAMES_SCENE_BASE            1u
#define AUTOSAVE_HCNAMES_KIT_BASE \
    (AUTOSAVE_HCNAMES_SCENE_BASE + AUTOSAVE_SCENE_COUNT)
#define AUTOSAVE_HCNAMES_INSTRUMENT_BASE \
    (AUTOSAVE_HCNAMES_KIT_BASE + AUTOSAVE_SCENE_COUNT)
/*
 * HCNAMES Pattern row base for the scalar AutoSave identity image.
 *
 * What: row 129 starts one Pattern provenance cell for each resident Scene.
 * Why: the hidden Pattern AutoSave file needs a durable source/name witness
 * without inserting its 10,519-byte payload into the scalar record. Inputs:
 * the fixed Instrument base and Scene/instrument counts. Output: rows 129..144
 * address Pattern identity; the Pattern dirty mask remains independent.
 * Affiliates: autosave_markPatternDirty(), filesystem.c HCNAMES publication,
 * and filesystem_patternAutosaveBootReaderBlocking().
 */
#define AUTOSAVE_HCNAMES_PATTERN_BASE \
    (AUTOSAVE_HCNAMES_INSTRUMENT_BASE + \
     (AUTOSAVE_SCENE_COUNT * AUTOSAVE_INSTRUMENTS_PER_KIT))

/* Effect provenance rows follow the sixteen resident Pattern rows. */
#define AUTOSAVE_HCNAMES_EFFECT_BASE \
    (AUTOSAVE_HCNAMES_PATTERN_BASE + AUTOSAVE_SCENE_COUNT)

/*
 * Absolute top-level offsets.
 *
 * The payload begins after the header and its one-bit-per-byte mask. Mask bit
 * N describes payload-relative byte N, never absolute record byte N.
 */
#define AUTOSAVE_MASK_OFFSET                  AUTOSAVE_HEADER_BYTES
#define AUTOSAVE_PAYLOAD_OFFSET \
    (AUTOSAVE_MASK_OFFSET + AUTOSAVE_MASK_BYTES)
#define AUTOSAVE_BANK_OFFSET                  AUTOSAVE_PAYLOAD_OFFSET
#define AUTOSAVE_SCENES_OFFSET \
    (AUTOSAVE_BANK_OFFSET + AUTOSAVE_BANK_SECTION_BYTES)

/*
 * Bank section fields, expressed as absolute record offsets.
 *
 * The restore slot is little-endian. Scene-present and VOICE-edit masks are
 * also little-endian; each byte remains independently addressable by the
 * mutation register even though the logical value is uint16_t.
 */
#define AUTOSAVE_BANK_SLOT_OFFSET \
    (AUTOSAVE_BANK_OFFSET + 0u)
#define AUTOSAVE_BANK_NAME_OFFSET \
    (AUTOSAVE_BANK_OFFSET + 2u)
#define AUTOSAVE_BANK_SCENE_PRESENT_MASK_OFFSET \
    (AUTOSAVE_BANK_OFFSET + 10u)
#define AUTOSAVE_BANK_ACTIVE_SCENE_OFFSET \
    (AUTOSAVE_BANK_OFFSET + 12u)
#define AUTOSAVE_BANK_VOICE_EDIT_MASK_OFFSET \
    (AUTOSAVE_BANK_OFFSET + 13u)
/*
 * Width of the per-Scene VOICE edit-mask region.
 *
 * Inputs: the fixed 16-Scene Bank workspace. Output: 32 little-endian bytes,
 * two bytes per Scene, at offsets 13..44 within the Bank section. The region
 * remains inside AUTOSAVE_BANK_SECTION_BYTES (128), so the record allocation
 * and payload offsets do not change.
 *
 * Affiliates: BankData's indexed mask accessors, autosave_getLivePayloadByte(),
 * autosave_markBankFieldDirty(), and autosave_applyBankPayload().
 */
#define AUTOSAVE_BANK_VOICE_EDIT_MASK_BYTES \
    (BANK_SCENE_SLOT_COUNT * 2u)

/*
 * One Scene's relative regions and explicit parameter allocation.
 *
 * Scene source occupies bytes 8..9; parameters occupy bytes 10..191, of
 * which indices 0..152 exist (40 = Effect Morph amount, Session 072; 41..44 =
 * the bus compressor's cmp/cam/ctm/csc, S074; 76..152 = the S106 P7 generator
 * block). The Effect region (192..639) holds a 3-byte type token, an 8-byte
 * name, and 419 live parameter bytes from Effect-relative offset 11. Kit
 * begins at 640: source at 8..9, parameters at 10..127, then six 192-byte
 * Instruments, ending at 1,920.
 */
#define AUTOSAVE_SCENE_NAME_OFFSET              0u
#define AUTOSAVE_SCENE_PARAMETERS_OFFSET       10u
#define AUTOSAVE_SCENE_PARAMETER_ALLOC_BYTES  182u
#define AUTOSAVE_SCENE_PARAMETER_LIVE_BYTES   153u  /* S106 P7: + generator block 76..152 */
#define AUTOSAVE_EFFECT_OFFSET                192u
#define AUTOSAVE_EFFECT_TYPE_OFFSET             0u
#define AUTOSAVE_EFFECT_TYPE_BYTES              3u
#define AUTOSAVE_EFFECT_NAME_OFFSET             3u
#define AUTOSAVE_EFFECT_PARAMETERS_OFFSET      11u
#define AUTOSAVE_EFFECT_PARAMETER_ALLOC_BYTES  437u
#define AUTOSAVE_EFFECT_PARAM_COUNT            419u
#define AUTOSAVE_EFFECT_SOURCE_OFFSET \
    (AUTOSAVE_EFFECT_PARAMETERS_OFFSET + AUTOSAVE_EFFECT_PARAM_COUNT)
#define AUTOSAVE_KIT_OFFSET                   640u
#define AUTOSAVE_KIT_NAME_OFFSET                0u
#define AUTOSAVE_KIT_PARAMETERS_OFFSET         10u
#define AUTOSAVE_KIT_PARAMETER_ALLOC_BYTES   118u
#define AUTOSAVE_KIT_PARAMETER_LIVE_BYTES       8u   /* S104 P1: 4 layers x 2 endpoints */
#define AUTOSAVE_KIT_INSTRUMENTS_OFFSET        128u

/*
 * Format-owned identifiers for every currently live scalar parameter domain.
 *
 * What: Bank fields select variable-width ranges, while Scene, Kit, and
 * Effect values select one byte in their ordered allocations. Effect owns a
 * uint16_t index space because its 419 live cells exceed one byte. Why:
 * retained owners must never repeat wire offsets, and a newly added parameter
 * must extend the same count used by both its getter and dirty marker.
 * Inputs/outputs: owner setters pass these identifiers to the marker API;
 * Autosave converts them to canonical mask bits. Affiliates: BankData,
 * SceneData, Preset, and autosave_getLivePayloadByte().
 *
 * Future-owner rule: a new Bank field needs a field/width mapping and getter;
 * a new Scene or Kit parameter is appended before its COUNT and written only
 * through its owner setter; a new Effect cell extends the ordered enum,
 * getter, and SceneData setter using the Effect marker.
 */
typedef enum {
    AUTOSAVE_BANK_FIELD_RESTORE_SLOT = 0,
    AUTOSAVE_BANK_FIELD_DISPLAY_NAME,
    AUTOSAVE_BANK_FIELD_SCENE_PRESENT_MASK,
    AUTOSAVE_BANK_FIELD_ACTIVE_SCENE,
    AUTOSAVE_BANK_FIELD_VOICE_EDIT_MASK,
    AUTOSAVE_BANK_FIELD_COUNT
} autosave_bank_field_t;

typedef enum {
    AUTOSAVE_SCENE_PARAM_MORPH_AMOUNT = 0,
    AUTOSAVE_SCENE_PARAM_VOICE_MORPH_BASE = 1,
    /* S075: former global decimation cell; kept as reserved cell 7. */
    AUTOSAVE_SCENE_PARAM_RESERVED_7 = 7,
    AUTOSAVE_SCENE_PARAM_AUDIO_OUT_BASE = 8,
    AUTOSAVE_SCENE_PARAM_FX_SEND_BASE = 14,
    AUTOSAVE_SCENE_PARAM_FADER_BASE = 20,
    AUTOSAVE_SCENE_PARAM_MIDI_CHANNEL_BASE = 26,
    AUTOSAVE_SCENE_PARAM_MIDI_NOTE_BASE = 33,
    /* Scene Effect Morph amount; appended so earlier wire positions stay fixed. */
    AUTOSAVE_SCENE_PARAM_EFFECT_MORPH = 40,
    /*
     * S074 bus compressor Scene bytes in scene_bus_comp_field_t order:
     * cmp, cam, ctm, csc. They occupy previously reserved cells, so the
     * AutoSave record layout, masks and format version remain unchanged.
     */
    AUTOSAVE_SCENE_PARAM_BUS_COMP_BASE = 41,
    /*
     * S075 F2-H: Morph endpoint of the per-voice FX send, one cell per
     * instrument slot (45..50), in scene_settings_t.fx_send_morph[] order.
     * These occupy previously reserved cells; record layout and masks stay
     * unchanged. Owner: scene_setVoiceFxSendMorph().
     */
    AUTOSAVE_SCENE_PARAM_FX_SEND_MORPH_BASE = 45,
    /*
     * S078 §5.4: per-track Morph endpoints for length, scale, and shuffle, one
     * cell per track (51..57, 58..64, 65..71). They occupy previously reserved
     * cells in the 118-byte Scene parameter allocation, so the AutoSave record
     * layout, masks, and format version stay unchanged. Owner:
     * scene_setTrackMorphLength/Scale/Shuffle().
     */
    AUTOSAVE_SCENE_PARAM_TRACK_MORPH_LENGTH_BASE = 51,
    AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SCALE_BASE = 58,
    AUTOSAVE_SCENE_PARAM_TRACK_MORPH_SHUFFLE_BASE = 65,
    /*
     * S080 G: Scene chain bytes, condition 1/2 (72..73) and next 1/2
     * (74..75). They occupy previously reserved cells of the 118-byte Scene
     * allocation, so the AutoSave record layout, masks and format version
     * stay unchanged. Owner: scene_setChainCondition()/scene_setChainNext().
     */
    AUTOSAVE_SCENE_PARAM_CHAIN_CONDITION_BASE = 72,
    AUTOSAVE_SCENE_PARAM_CHAIN_NEXT_BASE = 74,
    /*
     * S106 P7: the generator block (scene_gen_settings_t), 77 cells in its
     * byte order: type/ato 76..82, lanes 83..117, Morph lanes 118..152.
     * Owner: scene_setGenByte().
     */
    AUTOSAVE_SCENE_PARAM_GEN_BASE = 76,
    AUTOSAVE_SCENE_PARAM_COUNT = 153
} autosave_scene_parameter_t;

/*
 * Live Kit-settings cells (S104 P1: four track-7 decay layers).
 *
 * Index = 2 x layer + image (0 Normal, 1 Morph), so indices 0 and 1 keep
 * their pre-S104 meaning (the generic / layer A endpoints) and an older
 * record restores them unchanged; 2..7 were reserved cells of the 118-byte
 * Kit allocation (no layout or version change). A pre-S104 record holds no
 * live B..D bytes; whatever its reserved cells hold is clamped to 0..127 by
 * the setters on the first restore (no migration).
 */
typedef enum {
    AUTOSAVE_KIT_PARAM_SLOT6_TRACK7_DECAY = 0,
    AUTOSAVE_KIT_PARAM_SLOT6_TRACK7_MORPH_DECAY,
    AUTOSAVE_KIT_PARAM_T7_DECAY_B,
    AUTOSAVE_KIT_PARAM_T7_MORPH_DECAY_B,
    AUTOSAVE_KIT_PARAM_T7_DECAY_C,
    AUTOSAVE_KIT_PARAM_T7_MORPH_DECAY_C,
    AUTOSAVE_KIT_PARAM_T7_DECAY_D,
    AUTOSAVE_KIT_PARAM_T7_MORPH_DECAY_D,
    AUTOSAVE_KIT_PARAM_COUNT
} autosave_kit_parameter_t;
#define AUTOSAVE_KIT_PARAM_T7(layer, morph) \
    ((uint8_t)(2u * (uint8_t)(layer) + ((morph) ? 1u : 0u)))

/*
 * Ordered live cells in the 512-byte Effect region.
 *
 * The three sequence settings are followed by normal[64], morph[64], and
 * sixteen 18-byte steps (mask low, mask high, then 16 lane values). This is
 * an explicit wire projection rather than a serialized C struct layout.
 */
typedef enum {
    AUTOSAVE_EFFECT_PARAM_SEQ_RUN_MODE = 0,
    AUTOSAVE_EFFECT_PARAM_SEQ_LENGTH = 1,
    AUTOSAVE_EFFECT_PARAM_SEQ_STEP_SCALE = 2,
    AUTOSAVE_EFFECT_PARAM_NORMAL_BASE = 3,
    AUTOSAVE_EFFECT_PARAM_MORPH_BASE = 67,
    AUTOSAVE_EFFECT_PARAM_STEPS_BASE = 131
} autosave_effect_parameter_t;

#define AUTOSAVE_EFFECT_STEP_BYTES              18u
#define AUTOSAVE_EFFECT_STEP_MASK_LO_OFFSET      0u
#define AUTOSAVE_EFFECT_STEP_MASK_HI_OFFSET      1u
#define AUTOSAVE_EFFECT_STEP_VALUES_OFFSET       2u

_Static_assert(AUTOSAVE_EFFECT_PARAM_STEPS_BASE +
                   16u * AUTOSAVE_EFFECT_STEP_BYTES ==
                   AUTOSAVE_EFFECT_PARAM_COUNT,
               "Effect live cells end after the 16th sequence step");

/*
 * One Instrument's fixed 192-byte relative layout.
 *
 * Type text and name are followed by a 2-byte source field, then separate
 * descriptor-indexed normal and Morph images. Indices without a live
 * descriptor (and non-Morphable Morph indices) are reserved cells rather than
 * compacting later descriptors.
 */
#define AUTOSAVE_INSTRUMENT_TYPE_OFFSET          0u
#define AUTOSAVE_INSTRUMENT_TYPE_BYTES           3u
#define AUTOSAVE_INSTRUMENT_NAME_OFFSET          3u
#define AUTOSAVE_INSTRUMENT_NORMAL_OFFSET       13u
#define AUTOSAVE_INSTRUMENT_MORPH_OFFSET \
    (AUTOSAVE_INSTRUMENT_NORMAL_OFFSET + \
     AUTOSAVE_INSTRUMENT_PARAMETER_BYTES)
#define AUTOSAVE_INSTRUMENT_PADDING_OFFSET \
    (AUTOSAVE_INSTRUMENT_MORPH_OFFSET + \
     AUTOSAVE_INSTRUMENT_PARAMETER_BYTES)

_Static_assert(AUTOSAVE_MASK_BYTES * 8u == AUTOSAVE_PAYLOAD_BYTES,
               "autosave mask must cover exactly the Bank/Scene payload");
_Static_assert(AUTOSAVE_PAYLOAD_BYTES == 30848u,
               "autosave payload size is a fixed wire contract");
_Static_assert(AUTOSAVE_RECORD_BYTES == 34768u,
               "autosave record size is a fixed wire contract");
_Static_assert(AUTOSAVE_PAYLOAD_BYTES <= UINT16_MAX,
               "autosave patch offsets must fit uint16_t");
_Static_assert(AUTOSAVE_HEADER_CRC32C_OFFSET + 4u <= AUTOSAVE_HEADER_BYTES,
               "record validation fields must fit inside the control header");
_Static_assert(AUTOSAVE_HEADER_PROBE_COUNTER_OFFSET < AUTOSAVE_HEADER_BYTES,
               "autosave probe must remain inside the control header");
_Static_assert(AUTOSAVE_SCENE_PARAMETERS_OFFSET +
                   AUTOSAVE_SCENE_PARAMETER_ALLOC_BYTES ==
                   AUTOSAVE_EFFECT_OFFSET,
               "Scene parameter allocation must end at Effects");
_Static_assert(AUTOSAVE_EFFECT_OFFSET + AUTOSAVE_EFFECT_SECTION_BYTES ==
                   AUTOSAVE_KIT_OFFSET,
               "Effects reserve must end at Kit");
_Static_assert(AUTOSAVE_EFFECT_PARAMETERS_OFFSET +
                   AUTOSAVE_EFFECT_PARAMETER_ALLOC_BYTES ==
                   AUTOSAVE_EFFECT_SECTION_BYTES,
               "Effect type/name/parameter reserve must fill Effects");
_Static_assert(AUTOSAVE_EFFECT_PARAM_COUNT <=
                   AUTOSAVE_EFFECT_PARAMETER_ALLOC_BYTES,
               "live Effect parameters must fit their reserved cells");
_Static_assert(AUTOSAVE_EFFECT_SOURCE_OFFSET == 430u,
               "Effect source must remain at relative bytes 430..431");
_Static_assert(AUTOSAVE_EFFECT_SOURCE_OFFSET + AUTOSAVE_SOURCE_BYTES <=
                   AUTOSAVE_EFFECT_SECTION_BYTES,
               "Effect source must fit the reserved Effect section");
_Static_assert(AUTOSAVE_KIT_OFFSET + AUTOSAVE_KIT_SECTION_BYTES ==
                   AUTOSAVE_SCENE_SECTION_BYTES,
               "Kit must end at the Scene boundary");
_Static_assert(AUTOSAVE_KIT_INSTRUMENTS_OFFSET +
                   (AUTOSAVE_INSTRUMENTS_PER_KIT *
                    AUTOSAVE_INSTRUMENT_RECORD_BYTES) ==
                   AUTOSAVE_KIT_SECTION_BYTES,
               "one Kit must end after its sixth Instrument");
_Static_assert(AUTOSAVE_INSTRUMENT_PADDING_OFFSET <=
                   AUTOSAVE_INSTRUMENT_RECORD_BYTES,
               "Instrument type/name/endpoint images must fit its record");
/* The new source cells must be contiguous with the following live region. */
_Static_assert(AUTOSAVE_SCENE_SOURCE_OFFSET + AUTOSAVE_SOURCE_BYTES ==
                   AUTOSAVE_SCENE_PARAMETERS_OFFSET,
               "Scene source must end at parameters");
_Static_assert(AUTOSAVE_KIT_SOURCE_OFFSET + AUTOSAVE_SOURCE_BYTES ==
                   AUTOSAVE_KIT_PARAMETERS_OFFSET,
               "Kit source must end at parameters");
_Static_assert(AUTOSAVE_INSTRUMENT_SOURCE_OFFSET + AUTOSAVE_SOURCE_BYTES ==
                   AUTOSAVE_INSTRUMENT_NORMAL_OFFSET,
               "Instrument source must end at normal endpoints");
/* The Kit header remains exactly 128 bytes after absorbing its source field. */
_Static_assert(AUTOSAVE_KIT_PARAMETERS_OFFSET +
                   AUTOSAVE_KIT_PARAMETER_ALLOC_BYTES ==
                   AUTOSAVE_KIT_INSTRUMENTS_OFFSET,
               "Kit parameter allocation must end at Instruments");
_Static_assert(AUTOSAVE_HCNAMES_PATTERN_BASE + AUTOSAVE_SCENE_COUNT ==
                   AUTOSAVE_HCNAMES_EFFECT_BASE &&
               AUTOSAVE_HCNAMES_EFFECT_BASE + AUTOSAVE_SCENE_COUNT ==
                   AUTOSAVE_HCNAMES_ROW_COUNT,
               "autosave name mapping must consume all HCNAMES rows");
_Static_assert(AUTOSAVE_SCENE_PARAM_COUNT ==
                   AUTOSAVE_SCENE_PARAMETER_LIVE_BYTES,
               "Scene parameter identifiers must match live getter bytes");
_Static_assert(AUTOSAVE_SCENE_PARAM_COUNT <=
                   AUTOSAVE_SCENE_PARAMETER_ALLOC_BYTES,
               "live Scene parameters must fit their reserved cells");
_Static_assert(AUTOSAVE_KIT_PARAM_COUNT ==
                   AUTOSAVE_KIT_PARAMETER_LIVE_BYTES,
               "Kit parameter identifiers must match live getter bytes");
_Static_assert(AUTOSAVE_KIT_PARAM_COUNT <=
                   AUTOSAVE_KIT_PARAMETER_ALLOC_BYTES,
               "live Kit parameters must fit their reserved cells");

/*
 * Format one initial sequential record chunk.
 *
 * Inputs: caller-owned destination interval, generation, Bank restore slot,
 * precomputed CRC, Bank name, and complete HCNAMES rows. Output: deterministic
 * header/slot/name bytes with zero mask, parameters, Effects, and padding.
 * `crc32c` must come from a completed autosave_initialRecordCrcUpdate()
 * sequence with identical identity inputs. This helper owns no storage and
 * performs no I/O.
 */
void autosave_formatInitialChunk(
    uint8_t *dst,
    uint32_t absolute_offset,
    uint16_t byte_count,
    uint32_t generation,
    uint16_t bank_slot,
    uint32_t crc32c,
    const char bank_name[AUTOSAVE_NAME_BYTES],
    const char resident_names[AUTOSAVE_HCNAMES_ROW_COUNT]
                             [AUTOSAVE_HCNAMES_ROW_BYTES]);

/*
 * Update the deterministic creation image's CRC32C by one bounded interval.
 *
 * Inputs are the in-progress accumulator, next absolute record offset, at
 * most AUTOSAVE_CRC_BYTES_PER_TICK bytes, and the same identity inputs used by
 * autosave_formatInitialChunk(). Output is the next unfinalized accumulator;
 * callers finalize it only after the cursor reaches AUTOSAVE_RECORD_BYTES.
 * Why: initial creation and no-valid-record recovery must synthesize their CRC
 * without scanning a complete record in one foreground pass. Oversized input
 * is clamped here as a defensive boundary, while filesystem.c advances its
 * cursor only by its independently bounded request. This helper owns no I/O,
 * record buffer, or retained state.
 */
uint32_t autosave_initialRecordCrcUpdate(
    uint32_t crc32c,
    uint32_t absolute_offset,
    uint16_t byte_count,
    uint32_t generation,
    uint16_t bank_slot,
    const char bank_name[AUTOSAVE_NAME_BYTES],
    const char resident_names[AUTOSAVE_HCNAMES_ROW_COUNT]
                             [AUTOSAVE_HCNAMES_ROW_BYTES]);

/*
 * Caller-owned state for validating one sequential record stream.
 *
 * It retains only parsed header/Bank identity and a CRC accumulator. The
 * filesystem writer places it in its operation stage, so validating either
 * 34,768-byte candidate never requires a record-sized SRAM image.
 */
typedef struct {
    uint32_t crc32c;
    uint32_t stored_crc32c;
    uint32_t generation;
    uint32_t bytes_seen;
    char bank_name[AUTOSAVE_NAME_BYTES];
    uint16_t bank_slot;
    uint8_t probe_counter;
    uint8_t header_valid;
} autosave_stream_validation_t;

/*
 * Begin/update/finish a contiguous record validation stream.
 *
 * update() accepts only one bounded sequential chunk, parses intersecting
 * control and Bank identity cells, and updates CRC32C with stored CRC bytes
 * 12..15 treated as zero. An oversized update is rejected as invalid rather
 * than allowing a caller to hide unbounded CRC work. finish() accepts only one
 * exact-size, magic/version/commit valid record with a matching checksum. No
 * helper owns I/O or persistent RAM.
 */
void autosave_streamValidationBegin(autosave_stream_validation_t *state);
void autosave_streamValidationUpdate(autosave_stream_validation_t *state,
                                     uint32_t absolute_offset,
                                     const uint8_t *src,
                                     uint16_t byte_count);
uint8_t autosave_streamValidationFinish(
    const autosave_stream_validation_t *state);

/*
 * Match a finished record to the current resident Bank identity.
 *
 * Inputs: parsed record, live restore slot, and BankData's display name.
 * Output: nonzero only when both the little-endian slot and normalized
 * zero-padded name match. Affiliates: background winner selection and initial
 * creation's identical normalization.
 */
uint8_t autosave_streamValidationMatchesBank(
    const autosave_stream_validation_t *state,
    uint16_t bank_slot,
    const char bank_name[AUTOSAVE_NAME_BYTES]);

/*
 * Read one logical live payload byte by its wire offset.
 *
 * Input is payload-relative 0..30,847 plus caller-owned output storage.
 * Output 1 supplies an existing Bank/Scene/Kit/Instrument byte; output 0 means
 * the cell has no live parameter owner in this milestone and its dirty bit may
 * be closed without a get. Bank identity includes the restore slot and
 * normalized BankData display name, so an already-dirty Bank-name cell samples
 * the current in-system name without borrowing HCNAMES. The helper never reads
 * HCNAMES, Pattern, Effects, or derived Morph interpolation and performs no I/O
 * or mutation.
 */
uint8_t autosave_getLivePayloadByte(uint16_t payload_offset, uint8_t *value);

/*
 * Control ordinary mutation production, merge recovery work, inspect the
 * canonical mask, or atomically take one mutation bit for classification.
 *
 * Inputs: tracking accepts a boot-lifecycle enable flag; MergeChunk accepts a
 * mask-relative interval streamed from the selected file; take accepts a
 * payload-relative offset. Outputs: enabled owner mutations may set bits,
 * recovery bits are always ORed into the one 3,856-byte SRAM record, HasDirty
 * reports pending work through a constant-time maintained-count test, and
 * take returns/clears one prior bit atomically. Why: boot initialization must
 * not look like user mutation, while foreground classification must not erase
 * an interrupt-side re-dirty. The count is private to Autosave.c and has no
 * wire-format representation. Affiliates: filesystem boot recovery and drain
 * phases 54-56.
 */
void autosave_setMutationTrackingEnabled(uint8_t enabled);

/*
 * Boot-settle hold (S090 P2, Q2b).
 *
 * autosave_setBootHold(1) is called by filesystem_settleAutosaveBlocking()
 * when the pre-audio stage ends with start-up AutoSave work still owed.
 * While autosave_bootHoldActive() is nonzero the filesystem scalar, Pattern
 * and non-semantic Pattern schedulers admit nothing. The first user-caused
 * mutation (an accepted scalar or semantic Pattern mark, or a tracking
 * lifecycle change) clears it. Why: no autonomous AutoSave retry after boot
 * (R1, Q2b); owed work is written with the user's next change.
 */
void autosave_setBootHold(uint8_t hold);
uint8_t autosave_bootHoldActive(void);

/*
 * Discard pending SRAM work only at a safe autosave transaction boundary.
 *
 * Input: mutation tracking already disabled and no transform consuming the
 * canonical mask. Output: all 3,856 bytes become clean; neither hidden file is
 * opened or changed. Why: OFF/new-session transitions must not carry stale
 * owner bits into a later enable, but clearing beneath an active CRC/copy is
 * forbidden. Affiliates: filesystem_setAutosaveEnabled() and its deferred
 * active-transaction completion path.
 */
void autosave_discardDirtyMask(void);
void autosave_maskMergeChunk(uint16_t mask_byte_offset,
                             const uint8_t *src,
                             uint16_t byte_count);
uint8_t autosave_maskHasDirty(void);
uint8_t autosave_maskBitTake(uint16_t payload_offset);
/*
 * Report whether the whole mask byte holding payload_offset is clean.
 *
 * Input: payload offset. Output: nonzero when none of its eight bits is set
 * (out-of-range reads as clean). Lock-free single-byte read: a bit set just
 * after the read stays dirty for the continuation, exactly as a bit set after
 * phase 56 has passed it. Why (S099 P3 §10): phase 56 skips clean bytes eight
 * offsets at a time instead of taking 30,848 bits one by one.
 */
uint8_t autosave_maskByteClean(uint16_t payload_offset);
/*
 * Report whether one HCNAMES object's current autosave payload scope is clean.
 *
 * Input: HCNAMES row 0..144. Output: nonzero only when no canonical dirty bit
 * remains in that Bank, Scene, Kit, or Instrument wire scope. This is a
 * read-only post-drain query; it allocates no storage and never clears work.
 * Filesystem.c uses it before clearing the matching HCNAMES refreshed flag.
 */
uint8_t autosave_objectFullyCaptured(uint16_t hcnames_row);

/*
 * Mark one logical retained parameter dirty without exposing wire arithmetic.
 *
 * Inputs: a format-owned Bank field, Scene/Kit/Effect coordinate, or active
 * Instrument descriptor coordinate. Outputs: when tracking is enabled, the
 * exact gettable payload bit is atomically set; invalid/absent/unimplemented
 * coordinates are no-ops. Instrument Morph marking also requires a Morphable
 * descriptor. Why: setters may run from foreground or timer-reachable paths
 * and must coalesce safely into the single canonical record. Affiliates:
 * BankData, SceneData, Preset, InstrumentManager, and the live-byte getter.
 */
void autosave_markBankFieldDirty(autosave_bank_field_t field);
void autosave_markSceneParameterDirty(uint8_t scene_index,
                                      uint8_t parameter_index);
void autosave_markKitParameterDirty(uint8_t scene_index,
                                    uint8_t parameter_index);
void autosave_markInstrumentNormalParameterDirty(uint8_t scene_index,
                                                  uint8_t slot,
                                                  uint8_t descriptor_index);
void autosave_markInstrumentMorphParameterDirty(uint8_t scene_index,
                                                 uint8_t slot,
                                                 uint8_t descriptor_index);
void autosave_markEffectParameterDirty(uint8_t scene_index,
                                       uint16_t parameter_index);

/*
 * Mark one HCNAMES-addressed 2-byte source field dirty.
 *
 * Input: HCNAMES row 0..144. Output: the corresponding Scene, Kit, or
 * Instrument source bytes become dirty when mutation tracking is enabled;
 * Bank row zero is intentionally a no-op because the autosave Bank section
 * has no source field. Why: source provenance is filesystem-owned, but its
 * serialized bytes must join the same canonical mask as owner parameters.
 * Affiliates: filesystem_setResidentSource(), compound object markers, and
 * autosave_getLivePayloadByte().
 */
void autosave_markSourceDirty(uint16_t hcnames_row);

/*
 * Preserve named dirty scopes for validated copy/paste and whole-object
 * commits; these functions mark data but never copy it.
 *
 * Inputs: destination Scene/slot after a successful retained commit. Outputs:
 * currently gettable cells in that scope become dirty. A successful root-pool
 * Instrument Load calls Whole Instrument immediately after each retained
 * destination commit, adding type, source, and Normal/Morph endpoints but not
 * its HCNAMES-owned name. A successful InstrumentMrp Load calls the Morph
 * scope only after its compatible endpoint commit. Endpoint-only copies
 * require matching types before calling their marker. Kit includes its source
 * and all six Instruments; Scene includes its source, settings, the Effect
 * stub, Kit, and its separate Pattern dirty bit. SceneWithPattern is the
 * complete replacement marker for callers that commit PatternData together
 * with the Scene payload.
 *
 * Current load affiliates are intentionally asymmetric: successful normal Kit
 * completion calls autosave_markKitDirty() for each target; successful root
 * Scene and exact-mask Bank completion call
 * autosave_markSceneWithPatternDirty(); KitMrp and InstrumentMrp call
 * autosave_markInstrumentMorphDirty() only after compatible endpoint copies.
 * The generated KitMrp track-7 Morph decay is a named Kit scalar and therefore
 * reaches autosave_markKitParameterDirty() through SceneData, not an
 * Instrument marker. These calls must occur after retained assignment and
 * before any completion handoff makes request-local filesystem state invalid.
 * Affiliates: Preset load completions, copy/paste, SceneData's generated Kit
 * setter, and load-region hooks.
 * S082 P2 fix 2: the whole-Scene markers publish one contiguous mask range
 * (Scene source through the end of the Scene section) in one short critical
 * section with one LOAD_MARK witness, instead of per-byte marks; the drain
 * keeps only bytes that have a live getter, so the captured set is the
 * Scene's complete live image.
 */
void autosave_markWholeInstrumentDirty(uint8_t scene_index, uint8_t slot);
void autosave_markInstrumentNormalDirty(uint8_t scene_index, uint8_t slot);
void autosave_markInstrumentMorphDirty(uint8_t scene_index, uint8_t slot);
void autosave_markKitDirty(uint8_t scene_index);
void autosave_markEffectDirty(uint8_t scene_index);
void autosave_markSceneWithoutPatternDirty(uint8_t scene_index);
void autosave_markSceneWithPatternDirty(uint8_t scene_index);
/*
 * Mark the complete currently gettable resident Bank parameter image.
 *
 * Inputs: BankData fields and its present-Scene mask after tracking has been
 * enabled. Output: all live Bank fields plus every present Scene's implemented
 * scalar scope and separate Pattern dirty bit become dirty. Why: runtime
 * AutoSave re-enable must capture changes made while tracking was OFF rather
 * than waiting only for later scalar edits. Names remain owned by the existing
 * HCNAMES/baseline identity path. Affiliates: filesystem runtime setup and the
 * whole-region marker family above.
 */
void autosave_markResidentBankDirty(void);

/*
 * Pattern-specific dirty tracking API.
 *
 * What: set, read, and clear one bit per resident Scene. Why: Pattern bytes
 * are persisted in separate `.patNNa`/`.patNNb` files rather than the scalar
 * parameter record, so the existing per-byte mask cannot represent them.
 * Inputs/outputs: scene_index 0..15 for set/clear; the getter returns the full
 * 16-bit pending mask. Affiliates: filesystem.c Pattern drain scheduling and
 * autosave_markSceneWithPatternDirty().
 */
void autosave_markPatternDirty(uint8_t scene_index);
uint16_t autosave_patternDirtyMask(void);
void autosave_clearPatternDirty(uint8_t scene_index);

/*
 * Read the latest semantic Pattern mutation timestamp.
 *
 * What: returns the TIM2 microsecond stamp captured by the most recent
 * autosave_markPatternDirty() call, or zero after autosave_discardDirtyMask().
 * Why: filesystem.c uses the raw value with timebase_tim2Delta() to enforce
 * the Pattern AutoSave quiet window without owning mutation state. Input:
 * none. Output: one aligned 32-bit timestamp. Affiliate:
 * filesystem_autosavePatternDrainSchedule_tick().
 */
uint32_t autosave_lastPatternSemanticUs(void);

/*
 * Read the latest accepted scalar (parameter record) mutation timestamp (S108).
 *
 * What: the TIM2 microsecond value ((t - 1) | 1: never 0 once set, never later
 * than the mark's TIM2 time, so now - stamp cannot wrap) stamped by the
 * latest mark accepted by either scalar dirty funnel
 * (autosave_markPayloadOffsetDirty(), autosave_maskPayloadRangeDirty()), or 0
 * before any mark and after autosave_discardDirtyMask(). Why: filesystem.c's
 * parameter writer waits for AUTOSAVE_SCALAR_QUIET_WINDOW_MS of silence, and
 * every Scene / Kit / Instrument / Effect / Bank / source edit, whatever its
 * origin (menu, MIDI, Morph, load), passes one of the two funnels.
 * Affiliate: filesystem_autosaveWriterSchedule_tick().
 */
uint32_t autosave_lastScalarMutationUs(void);

/*
 * Non-semantic Pattern dirty mask: one bit per Scene for physical-relocation-
 * only changes that do not represent musical edits.
 *
 * What: set, read, and clear one bit per resident Scene. Why: physical pool
 * relocations change block addresses and bitmap runs but not musical content;
 * a separate mask lets the scheduler run non-semantic writes at strictly lower
 * priority than semantic Pattern and parameter AutoSave. The mark function
 * does not clear the HCNAMES refreshed witness or the Bank card-clean bit —
 * relocations must never touch those registers. Inputs/outputs: scene_index
 * 0..15 for set/clear; the getter returns the full 16-bit pending mask.
 * Affiliates: PatternStackService.c relocation executor and filesystem.c
 * non-semantic Pattern drain scheduling.
 */
void autosave_markNonSemanticPatternDirty(uint8_t scene_index);
uint16_t autosave_nonSemanticPatternDirtyMask(void);
void autosave_clearNonSemanticPatternDirty(uint8_t scene_index);

/*
 * Payload-to-resident apply functions (boot reader, §10).
 *
 * What: inverse of autosave_getLivePayloadByte() — writes winner-record
 * payload bytes into live BankData/SceneData. Inputs: pointers into
 * validated winner record payload sections. Outputs: BankData and SceneData
 * updated. applyInstrumentPayload returns 0 if type token unrecognized
 * (P1: invalidate the Scene). These run during boot with tracking OFF.
 * Affiliates: filesystem_autosaveBootReaderBlocking().
 */
void autosave_applyBankPayload(const uint8_t *bank_section);
void autosave_applyScenePayload(uint8_t scene_index,
                                const uint8_t *scene_section);
/* Apply one validated Effect wire region while autosave tracking is off. */
void autosave_applyEffectPayload(uint8_t scene_index,
                                 const uint8_t *effect_section);
void autosave_applyKitPayload(uint8_t scene_index,
                              const uint8_t *kit_section);
uint8_t autosave_applyInstrumentPayload(uint8_t scene_index,
                                        uint8_t instrument_slot,
                                        const uint8_t *instrument_record);
uint16_t autosave_extractPayloadSource(const uint8_t *section,
                                       uint16_t source_offset);

/*
 * Restore captured live offsets after an unsuccessful target transaction.
 *
 * Inputs: the sorted transaction-local patch offsets and valid count. Output:
 * every bounded offset is set again in the canonical mask. Why: classification
 * atomically takes a bit before its get, so an error must restore each
 * successfully captured offset that may have originated only in SRAM. This is
 * rollback for the writer, not the retained-parameter producer. Affiliate:
 * filesystem.c's autosave error close path.
 */
void autosave_maskRestoreCaptured(const uint16_t *payload_offsets,
                                  uint16_t patch_count);

/*
 * Compare two ping-pong generations modulo uint32_t wrap.
 *
 * A nonzero return means candidate is newer than reference; callers resolve
 * equal generations deterministically in favor of Record A.
 */
uint8_t autosave_generationIsNewer(uint32_t candidate, uint32_t reference);

/*
 * Transform one record chunk for the single parameter-drain output stream.
 *
 * Inputs: source chunk/absolute range, next generation/probe, sorted payload
 * offset/value patches, and a caller-owned patch cursor. Output: header
 * intersections describe the prospective final record with zero CRC and valid
 * commit, mask bytes come from the canonical SRAM record, captured payload
 * values are substituted, and every other payload byte remains copy-forwarded.
 * filesystem.c updates CRC from this exact chunk and then physically clears
 * the staged commit byte until post-copy CRC publication is durable.
 */
void autosave_transformDrainChunk(
    uint8_t *chunk,
    uint32_t absolute_offset,
    uint16_t byte_count,
    uint32_t generation,
    uint8_t probe_counter,
    const uint16_t *patch_offsets,
    const uint8_t *patch_values,
    uint16_t patch_count,
    uint16_t *patch_cursor);

/*
 * Incrementally calculate a record CRC from caller-owned chunks.
 *
 * Stored CRC bytes are always treated as zero. Begin returns the unfinalized
 * accumulator, update returns its next value only for a bounded caller chunk,
 * and finish returns the stored CRC32C. Oversized update input is rejected by
 * returning the unchanged accumulator; filesystem.c never advances a cursor
 * beyond its own requested budget. Affiliates: candidate validation, bounded
 * initial-image synthesis, and the single transformed target copy followed by
 * post-copy CRC publication.
 */
uint32_t autosave_recordCrcBegin(void);
uint32_t autosave_recordCrcUpdate(uint32_t crc32c,
                                  uint32_t absolute_offset,
                                  const uint8_t *src,
                                  uint16_t byte_count);
uint32_t autosave_recordCrcFinish(uint32_t crc32c);

/*
 * Update the table-free CRC32C fingerprint by one raw byte.
 *
 * What: exposes the existing byte-wise CRC primitive for diagnostic
 * fingerprints of streamed non-AutoSave payloads. Why: filesystem.c writes
 * Instrument text a line at a time and must retain only its running four-byte
 * accumulator while comparing a later save/load image. Inputs: the running
 * CRC and one byte in write order. Output: the next running CRC; no storage or
 * wire-format CRC exception is applied. Affiliates: filesystem.c's
 * Instrument Save lifecycle trace and the record-oriented CRC helpers above.
 */
uint32_t autosave_crc32cByteUpdate(uint32_t crc32c, uint8_t value);

#endif /* AUTOSAVE_H_ */
