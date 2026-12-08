#include "DrumParameters.h"
#include "DrumVoice.h"
#include "menu.h"
#include "MenuText.h"
#include <stddef.h>

/*
 * Drum parameter source of truth.
 *
 * ParameterArray/SceneData decide that every kit slot has generic storage.
 * This file defines what each storage cell means when the slot contains a drum:
 * file key, menu text, dtype, morph/mod flags, and runtime offset from the
 * slot's DrumVoice instance.
 */
/*
 * Load-menu type metadata for Drum instruments.
 *
 * Inputs/outputs: InstrumentManager imports this immutable label and flag
 * byte into the central registry. Clients read it through registry accessors
 * instead of hardcoding "Drum" or Basic policy in Menu/filesystem code.
 * Affiliates are the Instrument Load browser and assignment-limit checks.
 */
const char drum_instrument_display_label[] = "Drum";
const uint8_t drum_instrument_type_flags = DRUM_INSTRUMENT_TYPE_FLAGS;

/*
 * FLAGS_IMAGE marks a normal sound parameter image cell: the value is stored
 * in both main/morph instrument images, can be interpolated by the morph
 * worker, can be a modulation destination, and can be written by step
 * automation. ROW and ROW_MENU use these flags.
 */
#define FLAGS_IMAGE \
    (INSTRUMENT_PARAM_FLAG_MORPHABLE | INSTRUMENT_PARAM_FLAG_MODULATABLE | \
     INSTRUMENT_PARAM_FLAG_AUTOMATABLE)

/*
 * Runtime binding with an optional special-writer tag (S073 Step 2).
 *
 * What:       BIND_SPECIAL stores the DrumVoice offset, scalar type and fixed
 *             DSP setter tag; BIND keeps the generic tag-zero meaning.
 * Why:        the runtime writer no longer searches file_key strings per write.
 * Inputs:     member path, scalar type and optional IM_SPECIAL_* tag.
 * Outputs:    one instrument_runtime_binding_t initializer.
 * Accessors:  ROW_SPECIAL()/ROW_MENU_SPECIAL() below.
 * Affiliates: InstrumentManager.h and check_special_tags.py.
 */
#define BIND_SPECIAL(member_, type_, special_) \
    { INSTRUMENT_BIND_INSTANCE_OFFSET, (uint16_t)offsetof(DrumVoice, member_), type_, special_ }
#define BIND(member_, type_) BIND_SPECIAL(member_, type_, IM_SPECIAL_NONE)

#define MOD_NONE \
    { 0u, 0u, INSTRUMENT_MOD_DOMAIN_NONE }
#define MOD_0_127 \
    { 0u, 127u, INSTRUMENT_MOD_DOMAIN_CONTINUOUS }
#define MOD_PM63 \
    { 0u, 127u, INSTRUMENT_MOD_DOMAIN_CONTINUOUS }
#define MOD_WAVE \
    { 0u, 0u, (uint8_t)(INSTRUMENT_MOD_DOMAIN_INTEGER | \
                        INSTRUMENT_MOD_DOMAIN_DYNAMIC_MAX) }

/*
 * ROW creates a normal descriptor-backed sound parameter. It uses FLAGS_IMAGE,
 * so the cell participates in morphing, modulation target selection, and step
 * automation.
 *
 * The explicit modulation domain is the LFO/velocity overlay contract in
 * descriptor-value units. It intentionally lives next to the row instead of in
 * InstrumentManager so selectors such as filter type and FM mode can remain
 * image-backed without being treated as continuous LFO destinations.
 */
#define ROW(key_, cat_, long_, short_, dtype_, mod_, member_, type_) \
    { key_, short_, long_, cat_, dtype_, FLAGS_IMAGE, mod_, BIND(member_, type_) }

/* ROW_SPECIAL is ROW with a constant DSP writer tag (S073 Step 2). */
#define ROW_SPECIAL(key_, cat_, long_, short_, dtype_, mod_, member_, type_, special_) \
    { key_, short_, long_, cat_, dtype_, FLAGS_IMAGE, mod_, BIND_SPECIAL(member_, type_, special_) }

/*
 * ROW_MENU is a ROW variant for parameters whose dtype encodes a named menu
 * table, such as waveform, filter type, or LFO sync rate.
 */
#define ROW_MENU(key_, cat_, long_, short_, menu_, mod_, member_, type_) \
    { key_, short_, long_, cat_, (uint8_t)(DTYPE_MENU | (menu_ << 4)), FLAGS_IMAGE, mod_, BIND(member_, type_) }

/* ROW_MENU_SPECIAL is ROW_MENU with a constant DSP writer tag (S073 Step 2). */
#define ROW_MENU_SPECIAL(key_, cat_, long_, short_, menu_, mod_, member_, type_, special_) \
    { key_, short_, long_, cat_, (uint8_t)(DTYPE_MENU | (menu_ << 4)), FLAGS_IMAGE, mod_, BIND_SPECIAL(member_, type_, special_) }

/*
 * ROW_SELECT_SPECIAL: a selector row with a special writer (S087 stage B).
 *
 * What:       DTYPE_MENU with the menu id in the high nibble; flags
 *             AUTOMATABLE | SELECTOR (not MORPHABLE, not MODULATABLE);
 *             MOD_NONE; a BIND_SPECIAL runtime binding.
 * Why:        osc1_type is chosen, not tuned: no Morph, no LFO or velocity,
 *             one step-automation value per step (S087 P0 §12.5).
 * Inputs:     key, category, long and short label, menu id, member, scalar
 *             type, IM_SPECIAL_* tag.
 * Outputs:    one ParamDescriptor initializer.
 * Accessors:  the osc1_type row below.
 * Affiliates: INSTRUMENT_PARAM_FLAG_SELECTOR; instrumentManager_targetValid().
 */
#define ROW_SELECT_SPECIAL(key_, cat_, long_, short_, menu_, member_, type_, special_) \
    { key_, short_, long_, cat_, (uint8_t)(DTYPE_MENU | (menu_ << 4)), \
      (INSTRUMENT_PARAM_FLAG_AUTOMATABLE | INSTRUMENT_PARAM_FLAG_SELECTOR), \
      MOD_NONE, BIND_SPECIAL(member_, type_, special_) }

/*
 * ROW_SELECT_ONOFF_SPECIAL: a tagged DTYPE_ON_OFF selector (S088 P0 §2.3 D12).
 *
 * What:       like ROW_SELECT_SPECIAL but the dtype byte is
 *             DTYPE_ON_OFF | (tag_ << 4) instead of DTYPE_MENU | (menu_ << 4).
 *             The high nibble marks the cell as the tagged on/off sub-type
 *             (ONOFF_TAG_OSC_RUN), so menu.c shows oscRunNames rather than
 *             on/off, and the flags are AUTOMATABLE | SELECTOR (not morphable,
 *             not modulatable, like osc1_type).
 * Why:        all 16 DTYPE_MENU ids and all 16 dtype enum values are taken
 *             (S078 binding mandate); this reuses DTYPE_ON_OFF's unused high
 *             nibble with the same packing pattern DTYPE_MENU uses.
 * Inputs:     SD key, category, long/short label, ONOFF_TAG constant, struct
 *             member, scalar type, IM_SPECIAL tag.
 * Outputs:    one ParamDescriptor initializer.
 * Accessors:  the osc1_run row below.
 * Affiliates: ONOFF_TAG_OSC_RUN (MenuText.h); the six DTYPE_ON_OFF sites in
 *             menu.c; ROW_SELECT_SPECIAL above.
 */
/*
 * ROW_SELECT_ONOFF_FIXED_SPECIAL: a tagged DTYPE_ON_OFF selector that step
 * automation cannot reach (S101 P3, Q4 decided).
 * What:       ROW_SELECT_ONOFF_SPECIAL without INSTRUMENT_PARAM_FLAG_AUTOMATABLE:
 *             flags SELECTOR only, the Advanced fx row's form
 *             (ROW_SELECT_FIXED_SPECIAL, S099 P1 Q-8).
 * Why:        the voice_chain writer claims and releases the Spc chain's
 *             FxBuffer voice unit, which must happen in the foreground (a
 *             menu edit, a MIDI write, an Instrument/Kit/Scene apply), never
 *             from a step: a claim reseats the bus Effect.
 * Accessors:  the voice_chain row below.
 */
#define ROW_SELECT_ONOFF_FIXED_SPECIAL(key_, cat_, long_, short_, tag_, member_, type_, special_) \
    { key_, short_, long_, cat_, (uint8_t)(DTYPE_ON_OFF | ((tag_) << 4)), \
      INSTRUMENT_PARAM_FLAG_SELECTOR, \
      MOD_NONE, BIND_SPECIAL(member_, type_, special_) }
#define ROW_SELECT_ONOFF_SPECIAL(key_, cat_, long_, short_, tag_, member_, type_, special_) \
    { key_, short_, long_, cat_, (uint8_t)(DTYPE_ON_OFF | ((tag_) << 4)), \
      (INSTRUMENT_PARAM_FLAG_AUTOMATABLE | INSTRUMENT_PARAM_FLAG_SELECTOR), \
      MOD_NONE, BIND_SPECIAL(member_, type_, special_) }

/*
 * ROW_NOBIND is for descriptor-owned cells that do not write a DrumVoice
 * member directly. These are single-endpoint supplemental values such as
 * modulation target selectors, so they intentionally start with flags=0 rather
 * than FLAGS_IMAGE.
 */
#define ROW_NOBIND(key_, cat_, long_, short_, dtype_, bind_kind_) \
    { key_, short_, long_, cat_, dtype_, 0u, MOD_NONE, { bind_kind_, 0u, 0u, IM_SPECIAL_NONE } }

/*
 * ROW_NOBIND_IMAGE is for image parameters whose runtime destination is not a
 * DrumVoice member. The value still morphs, can be a modulation/automation
 * target, and is applied through the supplied binding kind.
 */
#define ROW_NOBIND_IMAGE(key_, cat_, long_, short_, dtype_, mod_, bind_kind_) \
    { key_, short_, long_, cat_, dtype_, FLAGS_IMAGE, mod_, { bind_kind_, 0u, 0u, IM_SPECIAL_NONE } }

/*
 * Slot decimation is intentionally an image parameter, not a Scene target.
 *
 * Inputs: the normal descriptor text fields. Output: a descriptor whose flags
 * mark per-instrument decimation as morphable, modulatable, and automatable
 * even though its runtime binding is supplemental. InstrumentManager already
 * applies this binding through mixer_decimation_rate[slot]; the modulation and
 * automation target resolvers need follow-up adapter work so this descriptor
 * can be selected like other voice-local sound parameters without pretending
 * it is a direct DrumVoice member.
 *
 * This small wrapper exists so instrument_decimation rows advertise their
 * intended contract directly at the row site. ROW_NOBIND_IMAGE remains the
 * generic supplemental-image helper for any future non-instance parameter.
 */
#define ROW_SLOT_DECIMATION(key_, cat_, long_, short_, dtype_) \
    ROW_NOBIND_IMAGE(key_, cat_, long_, short_, dtype_, MOD_0_127, INSTRUMENT_BIND_SLOT_DECIMATION)

/*
 * Drum-local descriptor indices.
 *
 * These enum values must stay in the same order as drum_param_descriptors[].
 * Menu layouts use the names instead of raw numbers, while Scene/Storage still
 * stores the numeric descriptor index. The slot identity is supplied elsewhere,
 * so these names describe "a drum parameter" rather than "drum voice 1/2/3".
 */
typedef enum {
    DRUM_PARAM_OSC1_WAVE = 0u,
    DRUM_PARAM_OSC1_PITCH_COARSE,
    DRUM_PARAM_OSC1_PITCH_FINE,
    DRUM_PARAM_OSC2_WAVE,
    DRUM_PARAM_OSC2_PITCH_COARSE,
    DRUM_PARAM_OSC2_MOD_AMOUNT,
    DRUM_PARAM_OSC2_MOD_TYPE,
    DRUM_PARAM_FILTER_FREQ,
    DRUM_PARAM_FILTER_RESO,
    DRUM_PARAM_FILTER_DRIVE,
    DRUM_PARAM_FILTER_TYPE,
    DRUM_PARAM_AMP_ENVELOPE_ATTACK,
    DRUM_PARAM_AMP_ENVELOPE_DECAY,
    DRUM_PARAM_AMP_ENVELOPE_SLOPE,
    DRUM_PARAM_PITCH_ENVELOPE_DECAY,
    DRUM_PARAM_PITCH_ENVELOPE_AMOUNT,
    DRUM_PARAM_PITCH_ENVELOPE_SLOPE,
    DRUM_PARAM_INSTRUMENT_VOL,
    DRUM_PARAM_INSTRUMENT_PAN,
    DRUM_PARAM_INSTRUMENT_DRIVE,
    DRUM_PARAM_INSTRUMENT_DECIMATION,
    DRUM_PARAM_LFO_RATE,
    DRUM_PARAM_LFO_AMOUNT,
    DRUM_PARAM_LFO_AMOUNT_2,
    DRUM_PARAM_LFO_WAVE,
    DRUM_PARAM_LFO_RETRIGGER_VOICE,
    DRUM_PARAM_LFO_POLARITY,
    DRUM_PARAM_LFO_SYNC,
    DRUM_PARAM_LFO_OFFSET,
    DRUM_PARAM_VELO_VOL_ON_OFF,
    DRUM_PARAM_VELO_MOD_AMOUNT,
    DRUM_PARAM_VELO_MOD_DEST,
    DRUM_PARAM_LFO_TARGET_VOICE,
    DRUM_PARAM_LFO_TARGET_PARAM,
    DRUM_PARAM_LFO_TARGET_VOICE_2,
    DRUM_PARAM_LFO_TARGET_PARAM_2,
    DRUM_PARAM_TRANSIENT_WAVE,
    DRUM_PARAM_TRANSIENT_VOL,
    DRUM_PARAM_TRANSIENT_FREQ,
    DRUM_PARAM_OSC1_POSITION, /* S086 P3: appended; preserve all prior IDs. */
    DRUM_PARAM_OSC1_TYPE, /* S087 B: appended; preserve all prior IDs. */
    DRUM_PARAM_OSC1_RUN, /* S088: appended; preserve all prior IDs. */
    DRUM_PARAM_VOICE_CHAIN, /* S089 P2: appended; preserve all prior IDs. */
    DRUM_PARAM_OSC2_MOD_BASE,     /* S109: appended (43) */
    DRUM_PARAM_FILTER_ENV_AMOUNT, /* S109: appended (44) */
    DRUM_PARAM_SPC_TONE,          /* S109: appended (45) */
    DRUM_PARAM_COUNT
} drum_param_index_t;

_Static_assert(DRUM_PARAM_VOICE_CHAIN == DRUM_IDX_VOICE_CHAIN,
               "DRUM_IDX_VOICE_CHAIN must name the voice_chain row (S101 P3)");
_Static_assert(DRUM_PARAM_SPC_TONE == DRUM_IDX_SPC_TONE,
               "DRUM_IDX_SPC_TONE must name the spc_tone row (S109)");
_Static_assert(DRUM_PARAM_DESCRIPTOR_COUNT == DRUM_PARAM_COUNT,
               "DRUM_PARAM_DESCRIPTOR_COUNT must match drum_param_index_t");

/*
 * Drum parameter descriptors.
 *
 * Each row defines the SD-card key, category label, long edit label,
 * three-character menu label, display dtype, capability flags, modulation
 * domain, and runtime binding for one descriptor-indexed storage cell.
 */
const ParamDescriptor drum_param_descriptors[] = {
    ROW_MENU("osc1_wave", CAT_OSC, LONG_WAVE, SHORT_WAVE, MENU_WAVEFORM, MOD_WAVE, osc.waveform, TYPE_UINT8),
    ROW_SPECIAL("osc1_pitch_coarse", CAT_OSC, LONG_COARSE, SHORT_COARSE, DTYPE_0B127, MOD_0_127, osc.modNodeValue, TYPE_SPECIAL_F, IM_SPECIAL_PITCH_COARSE | IM_SPECIAL_OSC1),
    ROW_SPECIAL("osc1_pitch_fine", CAT_OSC, LONG_FINE, SHORT_FINE, DTYPE_PM63, MOD_PM63, osc.modNodeValue, TYPE_SPECIAL_F, IM_SPECIAL_PITCH_FINE | IM_SPECIAL_OSC1),
    ROW_MENU("osc2_wave", CAT_FM, LONG_WAVE, SHORT_WAVE, MENU_WAVEFORM, MOD_WAVE, modOsc.waveform, TYPE_UINT8),
    ROW_SPECIAL("osc2_pitch_coarse", CAT_FM, LONG_FREQ, SHORT_FREQ, DTYPE_0B127, MOD_0_127, modOsc.modNodeValue, TYPE_SPECIAL_F, IM_SPECIAL_PITCH_COARSE | IM_SPECIAL_OSC2),
    /* S109: osc2_mod_amount reads "fm" (it now sits on the mod page beside the
     * pitch envelope, whose amount reads "pit"); the fm page's "amt" is the
     * constant depth, osc2_mod_base. Keys, indices and laws unchanged. */
    ROW("osc2_mod_amount", CAT_FM, LONG_AMOUNT, SHORT_FM, DTYPE_0B127, MOD_0_127, fmModAmount, TYPE_FLT),
    /*
     * S085 P1: osc2 mod mode, stored 0 fm, 1 mix, 2 snc, 3 rng
     * (DRUM_MOD_*). The key, row index, automation ID and NRPN ID are
     * unchanged. DTYPE_MIX_FM's clamp, automation max and names come from
     * MenuText.h mixFmNames (menu.c menu_getMixFmName()). The bound member
     * was renamed mixOscs -> modMode.
     */
    ROW("osc2_mod_type", CAT_FM, LONG_MODE, SHORT_MOD, DTYPE_MIX_FM, MOD_NONE, modMode, TYPE_UINT8),
    ROW_SPECIAL("filter_freq", CAT_FILTER, LONG_FREQ, SHORT_FREQ, DTYPE_0B127, MOD_0_127, filter.f, TYPE_FLT, IM_SPECIAL_FILTER_FREQ),
    ROW_SPECIAL("filter_reso", CAT_FILTER, LONG_RESONANCE, SHORT_FIL_RESO, DTYPE_0B127, MOD_0_127, filter.q, TYPE_FLT, IM_SPECIAL_FILTER_RESO),
    ROW_SPECIAL("filter_drive", CAT_FILTER, LONG_DRIVE, SHORT_DRIVE, DTYPE_0B127, MOD_0_127, filter.drive, TYPE_FLT, IM_SPECIAL_FILTER_DRIVE),
    ROW_MENU_SPECIAL("filter_type", CAT_FILTER, LONG_TYPE, SHORT_FIL_TYPE, MENU_FILTER, MOD_NONE, filterType, TYPE_UINT8, IM_SPECIAL_FILTER_TYPE),
    ROW_SPECIAL("amp_envelope_attack", CAT_VELO_EG, LONG_ATTACK, SHORT_ATTACK, DTYPE_0B127, MOD_0_127, oscVolEg.attack, TYPE_FLT, IM_SPECIAL_AMP_ATTACK),
    ROW_SPECIAL("amp_envelope_decay", CAT_VELO_EG, LONG_DECAY, SHORT_DECAY, DTYPE_0B127, MOD_0_127, oscVolEg.decay, TYPE_FLT, IM_SPECIAL_AMP_DECAY),
    ROW_SPECIAL("amp_envelope_slope", CAT_VELO_EG, LONG_SLOPE, SHORT_SLOPE, DTYPE_0B127, MOD_0_127, oscVolEg.slope, TYPE_FLT, IM_SPECIAL_AMP_SLOPE),
    ROW_SPECIAL("pitch_envelope_decay", CAT_PITCH_MOD, LONG_DECAY, SHORT_DECAY, DTYPE_0B127, MOD_0_127, oscPitchEg.decay, TYPE_FLT, IM_SPECIAL_PITCH_EG_DECAY),
    ROW_SPECIAL("pitch_envelope_amount", CAT_PITCH_MOD, LONG_AMOUNT, SHORT_PIT, DTYPE_0B127, MOD_0_127, egPitchModAmount, TYPE_FLT, IM_SPECIAL_PITCH_EG_AMOUNT),
    ROW_SPECIAL("pitch_envelope_slope", CAT_PITCH_MOD, LONG_SLOPE, SHORT_SLOPE, DTYPE_0B127, MOD_0_127, oscPitchEg.slope, TYPE_FLT, IM_SPECIAL_PITCH_EG_SLOPE),
    ROW("instrument_vol", CAT_VOICE, LONG_VOL, SHORT_VOL, DTYPE_0B127, MOD_0_127, vol, TYPE_FLT),
    ROW("instrument_pan", CAT_VOICE, LONG_PAN, SHORT_PAN, DTYPE_PM63, MOD_PM63, pan, TYPE_UINT8),
    ROW_SPECIAL("instrument_drive", CAT_VOICE, LONG_DRIVE, SHORT_DRIVE, DTYPE_0B127, MOD_0_127, distortion.shape, TYPE_FLT, IM_SPECIAL_INSTRUMENT_DRIVE),
    ROW_SLOT_DECIMATION("instrument_decimation", CAT_VOICE, LONG_SAMPLERT, SHORT_SRT, DTYPE_0B127),
    /*
     * LFO runtime rows.
     *
     * The LFO remains one oscillator per voice. modTarget and modTarget2 are
     * separate destinations for that oscillator, so amount and target cells are
     * duplicated while rate/wave/sync/offset/retrigger/polarity are shared.
     * Pair 1 keeps the original file keys; pair 2 adds new save/load-ready
     * keys without changing the Kit folder hierarchy.
     */
    ROW_SPECIAL("lfo_rate", CAT_LFO, LONG_FREQ, SHORT_FREQ, DTYPE_0B127, MOD_0_127, lfo.modNodeValue, TYPE_SPECIAL_F, IM_SPECIAL_LFO_RATE),
    ROW("lfo_amount", CAT_LFO, LONG_AMOUNT, SHORT_AM1, DTYPE_0B127, MOD_0_127, lfo.modTarget.amount, TYPE_FLT),
    ROW("lfo_amount_2", CAT_LFO, LONG_AMOUNT_2, SHORT_AM2, DTYPE_0B127, MOD_0_127, lfo.modTarget2.amount, TYPE_FLT),
    ROW_MENU("lfo_wave", CAT_LFO, LONG_WAVE, SHORT_WAVE, MENU_LFO_WAVES, MOD_NONE, lfo.waveform, TYPE_UINT8),
    ROW_MENU("lfo_retrigger_voice", CAT_LFO, LONG_RETRIGGER, SHORT_RETRIGGER, MENU_RETRIGGER, MOD_NONE, lfo.retrigger, TYPE_UINT8),
    ROW("lfo_polarity", CAT_LFO, LONG_POLARITY, SHORT_POL, DTYPE_LFO_POLARITY, MOD_NONE, lfo.polarity, TYPE_UINT8),
    /* lfo_sync (S094 P1 S1): the special writer recomputes the LFO's phase
     * step with the mode (IM_SPECIAL_LFO_SYNC -> lfo_setSync()); a plain
     * byte store left the rate at the previous mode's until frq or the tempo
     * moved */
    ROW_MENU_SPECIAL("lfo_sync", CAT_LFO, LONG_CLOCKSYNC, SHORT_SYNC, MENU_SYNC_RATES, MOD_NONE, lfo.sync, TYPE_UINT8, IM_SPECIAL_LFO_SYNC),
    /*
     * S076 P2: scaled phase offset. IM_SPECIAL_LFO_OFFSET maps the 0..127
     * display value onto the full 32-bit phase accumulator range.
     */
    ROW_SPECIAL("lfo_offset", CAT_LFO, LONG_OFFSET, SHORT_OFFSET, DTYPE_0B127, MOD_NONE, lfo.phaseOffset, TYPE_UINT32, IM_SPECIAL_LFO_OFFSET),
    ROW("velo_vol_on_off", CAT_VELOCITY, LONG_VOLUME_MOD, SHORT_VELOCITY, DTYPE_ON_OFF, MOD_NONE, volumeMod, TYPE_UINT8),
    ROW_NOBIND_IMAGE("velo_mod_amount", CAT_VELOCITY, LONG_AMOUNT, SHORT_FM_AMNT, DTYPE_0B127, MOD_NONE, INSTRUMENT_BIND_VELOCITY_AMOUNT),
    ROW_NOBIND("velo_mod_dest", CAT_VELOCITY, LONG_DEST_PARAM, SHORT_DEST, DTYPE_TARGET_SELECTION_VELO, INSTRUMENT_BIND_VELOCITY_TARGET),
    ROW_NOBIND("lfo_target_voice", CAT_LFO, LONG_DEST_VOICE, SHORT_VO1, DTYPE_VOICE_LFO, INSTRUMENT_BIND_LFO_TARGET_VOICE),
    ROW_NOBIND("lfo_target_param", CAT_LFO, LONG_DEST_PARAM, SHORT_DS1, DTYPE_TARGET_SELECTION_LFO, INSTRUMENT_BIND_LFO_TARGET_PARAM),
    ROW_NOBIND("lfo_target_voice_2", CAT_LFO, LONG_DSTVOICE2, SHORT_VO2, DTYPE_VOICE_LFO, INSTRUMENT_BIND_LFO_TARGET_VOICE_2),
    ROW_NOBIND("lfo_target_param_2", CAT_LFO, LONG_DSTPARAM2, SHORT_DS2, DTYPE_TARGET_SELECTION_LFO, INSTRUMENT_BIND_LFO_TARGET_PARAM_2),
    ROW_MENU_SPECIAL("transient_wave", CAT_TRANS, LONG_WAVE, SHORT_WAVE, MENU_TRANS, MOD_NONE, transGen.waveform, TYPE_UINT8, IM_SPECIAL_TRANSIENT_WAVE),
    ROW("transient_vol", CAT_TRANS, LONG_VOL, SHORT_VOL, DTYPE_0B127, MOD_0_127, transGen.volume, TYPE_FLT),
    ROW_SPECIAL("transient_freq", CAT_TRANS, LONG_FREQ, SHORT_FREQ, DTYPE_0B127, MOD_0_127, transGen.pitch, TYPE_FLT, IM_SPECIAL_TRANSIENT_FREQ),
    /*
     * osc1_position: pos, the oscillator position / PWM width (S094 P1 S3).
     *
     * What:       0..127, stored in osc.position. Under wav, Sin/Tri/Saw/Rec
     *             use it as a phase offset (pos/128 of a cycle); Re3/Sw3 were
     *             removed in S093 and Cym in S094 P1 S2. Under pwm it is the
     *             pulse width (1..127; zero acts as 1), snaps on a hit and
     *             slews by at most two steps per block. smp/slp/wtb retain
     *             their typed position rules; Noise and modulator user waves
     *             ignore osc1_position.
     * Why:        S086 P3: the fourth cell of the first oscillator screen. The
     *             row is appended last, so every existing descriptor index,
     *             automation ID, LFO/velocity token, NRPN ID and MIDI Learn row
     *             is unchanged; a file without the key loads 0 (today's sound).
     * Inputs:     menu edit, Morph, step automation, LFO adapter (MOD_0_127),
     *             velocity node (the 0..127 range of a TYPE_UINT8 row).
     * Outputs:    osc.position (TYPE_UINT8, plain store; no special writer).
     * Accessors:  osc_positionTrigger(), osc_positionBendApply() and
     *             osc_positionBendRestore(), osc_typedPositionApply()
     *             (Oscillator.h).
     * Affiliates: DrumVoice.c: Drum_triggerVoice() and
     *             Drum_calcVoiceSyncBlock(); FILESYSTEM_SPEC.md (the key);
     *             086_SESSION_HANDOFF_LOG.md §4.
     */
    ROW("osc1_position", CAT_OSC, LONG_POSITION, SHORT_POS, DTYPE_0B127, MOD_0_127, osc.position, TYPE_UINT8),
    /*
     * osc1_type: typ, the oscillator type (S087 stage B; S094 P1 S3 pwm).
     *
     * What:       0 wav, 1 smp, 2 slp, 3 wtb, 4 pwm (OSC_TYPE_*), stored in
     *             osc.oscType through IM_SPECIAL_OSC_TYPE (osc_setType()).
     *             The menu offers the first OSC_TYPE_SELECTABLE values.
     * Why:        S087 P0 §4: osc1 selects stock waves, samples, loops or
     *             wavetables. A selector: never morphed, stored in the Normal
     *             image only, applied before the Morph image, step-automatable
     *             (one value per step, no ramp), not an LFO/velocity target.
     *             Appended last, so every existing descriptor index,
     *             automation ID, token, NRPN ID and Learn row is unchanged; a
     *             file without the key loads 0 (wav, today's sound).
     * Inputs:     menu edit, Kit/Scene/Instrument apply, the trigger restore,
     *             step automation.
     * Outputs:    osc.oscType and the type state (osc_setType()).
     * Accessors:  instrumentManager_writeSpecialRuntime().
     * Affiliates: the typed renderers (Oscillator.c S087 section);
     *             FILESYSTEM_SPEC.md (the key); S087 P0 §12.5.
     */
    ROW_SELECT_SPECIAL("osc1_type", CAT_OSC, LONG_TYPE, SHORT_FIL_TYPE, MENU_OSC_TYPE, osc.oscType, TYPE_UINT8, IM_SPECIAL_OSC_TYPE | IM_SPECIAL_OSC1),
    /*
     * osc1_run: run, the oscillator run mode (S088 P0).
     *
     * What:       0 rst (reset, today), 1 fre (free-run), 2 itp (interpolate),
     *             stored in the engine runMode field through IM_SPECIAL_OSC_RUN.
     * Why:        S088 P0 §1: three oscillator trigger behaviours. A selector:
     *             never morphed, Normal image only, applied before the Morph
     *             image, step-automatable one value per step, not an LFO or
     *             velocity target. Appended last, so every existing descriptor
     *             index, automation ID, token, NRPN ID and Learn row is
     *             unchanged; a file without the key loads 0 (rst, today's
     *             sound).
     * Inputs:     menu edit, Kit/Scene/Instrument apply, step automation.
     * Outputs:    runMode (the engine struct field).
     * Accessors:  instrumentManager_writeSpecialRuntime().
     * Affiliates: OSC_RUN_* (Oscillator.h); oscRunNames (MenuText.h);
     *             ONOFF_TAG_OSC_RUN; the six DTYPE_ON_OFF sites in menu.c.
     */
    ROW_SELECT_ONOFF_SPECIAL("osc1_run", CAT_OSC, LONG_RUN_MODE, SHORT_PLAY_MODE, ONOFF_TAG_OSC_RUN, runMode, TYPE_UINT8, IM_SPECIAL_OSC_RUN | IM_SPECIAL_OSC1),
    /*
     * voice_chain: chn, the voice chain selector (S089 P2).
     *
     * What:       0 T+D (transient + filter drive + distortion, the S089 P0
     *             chain), 1 WFd (wavefolder in place of the transient),
     *             stored in the engine chainType field through
     *             IM_SPECIAL_VOICE_CHAIN (clamped to VOICE_CHAIN_COUNT - 1).
     *             Shown on the transient page as the fourth cell
     *             (wav vol frq chn); under WFd those three cells drive the fold
     *             (voiceFold.h) and the single-parameter view relabels them.
     * Why:        S089 P1/P2: one selector, one chain, one budget. A selector:
     *             never morphed, Normal image only, applied before the Morph
     *             image by preset_applyKitVoiceSelectors(), step-automatable
     *             one value per step, not an LFO or velocity target. Appended
     *             last, so every existing descriptor index, automation ID,
     *             token, NRPN ID and Learn row is unchanged; a file without the
     *             key loads 0 (T+D, today's sound).
     * Inputs:     menu edit, Kit/Scene/Instrument apply, step automation, MIDI.
     * Outputs:    chainType (the engine struct field).
     * Accessors:  instrumentManager_writeSpecialRuntime().
     * Affiliates: VOICE_CHAIN_* (voiceFold.h); voiceChainNames (MenuText.h);
     *             ONOFF_TAG_VOICE_CHAIN; menu_onoffTagNames() in menu.c.
     */
    /* S101 P3: a fixed selector (no step automation; the unit claim is foreground). */
    ROW_SELECT_ONOFF_FIXED_SPECIAL("voice_chain", CAT_VOICE, LONG_CHAIN, SHORT_CHN, ONOFF_TAG_VOICE_CHAIN, chainType, TYPE_UINT8, IM_SPECIAL_VOICE_CHAIN),
    /*
     * osc2_mod_base: amt on the fm page, the constant FM depth (S109; 43).
     *
     * What:       c = row / 127, a modulation depth that does not follow the
     *             mod envelope, the floor under it: fm index amt^2 x env + c^2
     *             (the modulator at gain 1 while c > 0); snc and rng depth
     *             amt^2 x env + c^2; mix's modulator gain min(1, amt + c).
     *             c = 0 is today's every mode, bit for bit (DR-ZERO).
     * Why:        "the 'amt' on the 'fm' page should be the constant, non-
     *             envelope controlled depth of fm (this is the minimum fm
     *             amount, so zero for this maintains the current operation)"
     *             (S109). Appended: every existing index, automation ID, token,
     *             NRPN ID and Learn row is unchanged; a file without the key
     *             loads 0.
     * Accessors:  Drum_calcVoiceAsync() (the derived gain and depth, per block,
     *             so an LFO or velocity overlay on either row is current).
     */
    ROW("osc2_mod_base", CAT_FM, LONG_CONSTANT, SHORT_FM_AMNT, DTYPE_0B127, MOD_0_127, fmModBase, TYPE_FLT),
    /*
     * filter_env_amount: env on the filter page's screen 2 (S109; 44).
     *
     * What:       a = row / 127: the mod envelope (the pitch / FM decay
     *             envelope, 1 at each trigger) raises the cutoff by
     *             a x 0.45 x env, the addition clamped so the cutoff stays below
     *             0.4498 (the ZDF's stability rule reads f >= 0.4499). Unipolar;
     *             0 is today's cutoff bit for bit (the addition is +0.0f, DR-CLAMP).
     * Why:        "amount for mod env to filter" (S109). Appended; a file
     *             without the key loads 0.
     * Accessors:  Drum_recalcFilter() (once a block, through
     *             instrumentManager_recalcSlotFilter()).
     */
    ROW("filter_env_amount", CAT_FILTER, LONG_ENV_MOD, SHORT_ENV, DTYPE_0B127, MOD_0_127, fltEnvAmount, TYPE_FLT),
    /*
     * spc_tone: the Spc chain's tone, bipolar (S109).
     *
     * What:       stored 63 = the open tone (the pre-S109 open setting, a
     *             one-pole at ~16 kHz in the feedback); below 63 a low-pass
     *             closing toward ~600 Hz, above 63 a high-pass opening toward
     *             ~3 kHz (voiceSpace.c vs_block()). Shown as spt
     *             (DTYPE_PM63: -63 .. +63) while the chain is Spc, "---" in
     *             T+D and WFd (instrumentManager_cellInactive()).
     *             A plain row (morphed, automatable, an LFO / velocity target),
     *             bound to the engine's space.tone byte.
     * Why:        "bipolar tone control for spatialize ... instead of unipolar
     *             low pass" (S109). Before S109 the tone was the
     *             instrument_decimation byte, whose stored values (127 in the
     *             library's Drums, 0 at a reset) cannot be a bipolar centre.
     *             Appended; a file without the key loads 63 (the per-row seed,
     *             InstrumentManager.c instrumentManager_rowSeeds[]), so every
     *             patch saved before S109 starts at the open tone.
     * Accessors:  vs_block() (the byte); menu.c menu_spaceRole() (the spt label).
     */
    ROW("spc_tone", CAT_SPACE, LONG_TONE, SHORT_TON, DTYPE_PM63, MOD_PM63, space.tone, TYPE_UINT8),
};

/* Runtime registry count used by InstrumentManager bounds checks. */
const uint8_t drum_param_descriptor_count =
    (uint8_t)(sizeof(drum_param_descriptors) / sizeof(drum_param_descriptors[0]));

/*
 * Drum voice menu layout.
 *
 * Why this is here instead of Core/Menu/menuPages.h: the old page table stored
 * flat PAR_* ids, but drum storage is now descriptor-indexed. These cells are
 * a position-for-position translation of menuPages.old VOICE1-3 into local
 * descriptor enum names. Empty cells preserve the old navigation shape; cells
 * formerly owned by Pattern/Scene/global state are deliberately empty here and
 * can be resolved by Menu as non-instrument cells.
 */
const instrument_menu_page_t drum_menu_pages[] = {
    /* S109: mod page screen 1 reads dec slp pit fm (osc2_mod_amount moved from
     * the fm page into the former skip cell); the fm page's first cell is the
     * constant depth osc2_mod_base (amt); the filter page gains screen 2 with
     * env. No row index changes. */
    /* S086 P3: first oscillator screen is coa fin wav pos. S087 B: screen 2 is typ. */
    /* S088: screen 2 is typ run (cells 4 and 5). */
    {{ DRUM_PARAM_OSC1_PITCH_COARSE, DRUM_PARAM_OSC1_PITCH_FINE, DRUM_PARAM_OSC1_WAVE, DRUM_PARAM_OSC1_POSITION, DRUM_PARAM_OSC1_TYPE, DRUM_PARAM_OSC1_RUN, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    {{ DRUM_PARAM_AMP_ENVELOPE_ATTACK, DRUM_PARAM_AMP_ENVELOPE_DECAY, DRUM_PARAM_AMP_ENVELOPE_SLOPE, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    {{ DRUM_PARAM_PITCH_ENVELOPE_DECAY, DRUM_PARAM_PITCH_ENVELOPE_SLOPE, DRUM_PARAM_PITCH_ENVELOPE_AMOUNT, DRUM_PARAM_OSC2_MOD_AMOUNT, DRUM_PARAM_VELO_MOD_DEST, DRUM_PARAM_VELO_MOD_AMOUNT, DRUM_PARAM_VELO_VOL_ON_OFF, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    {{ DRUM_PARAM_OSC2_MOD_BASE, DRUM_PARAM_OSC2_PITCH_COARSE, DRUM_PARAM_OSC2_WAVE, DRUM_PARAM_OSC2_MOD_TYPE, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    /* S089 P2: the transient page is wav vol frq chn (the chain selector). */
    {{ DRUM_PARAM_TRANSIENT_WAVE, DRUM_PARAM_TRANSIENT_VOL, DRUM_PARAM_TRANSIENT_FREQ, DRUM_PARAM_VOICE_CHAIN, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    {{ DRUM_PARAM_FILTER_FREQ, DRUM_PARAM_FILTER_RESO, DRUM_PARAM_FILTER_TYPE, DRUM_PARAM_FILTER_DRIVE, DRUM_PARAM_FILTER_ENV_AMOUNT, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    /*
     * One wide LFO sub-page: oscillator controls, application shape/amounts,
     * then target selector pairs. Menu displays this 16-cell row as four-cell
     * screens behind the same SELECT button, so the old Mix/Voice sub-page
     * below remains accessible.
     */
    {{ DRUM_PARAM_LFO_RATE, DRUM_PARAM_LFO_SYNC, DRUM_PARAM_LFO_WAVE, DRUM_PARAM_LFO_OFFSET, DRUM_PARAM_LFO_RETRIGGER_VOICE, DRUM_PARAM_LFO_POLARITY, DRUM_PARAM_LFO_AMOUNT, DRUM_PARAM_LFO_AMOUNT_2, DRUM_PARAM_LFO_TARGET_VOICE, DRUM_PARAM_LFO_TARGET_PARAM, DRUM_PARAM_LFO_TARGET_VOICE_2, DRUM_PARAM_LFO_TARGET_PARAM_2, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    /* S109: spc_tone on screen 2 (spt under Spc). */
    {{ DRUM_PARAM_INSTRUMENT_VOL, DRUM_PARAM_INSTRUMENT_PAN, DRUM_PARAM_INSTRUMENT_DECIMATION, DRUM_PARAM_INSTRUMENT_DRIVE, DRUM_PARAM_SPC_TONE, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
};

/* Number of instrument-owned subpages exposed for Drum voice pages. */
const uint8_t drum_menu_page_count =
    (uint8_t)(sizeof(drum_menu_pages) / sizeof(drum_menu_pages[0]));

_Static_assert(DRUM_MENU_PAGE_COUNT ==
                   (sizeof(drum_menu_pages) / sizeof(drum_menu_pages[0])),
               "DRUM_MENU_PAGE_COUNT must match drum_menu_pages");

#undef FLAGS_IMAGE
#undef BIND
#undef ROW
#undef ROW_MENU
#undef ROW_SLOT_DECIMATION
#undef ROW_NOBIND
#undef ROW_NOBIND_IMAGE
#undef MOD_WAVE
#undef MOD_PM63
#undef MOD_0_127
#undef MOD_NONE
#undef ROW_SELECT_ONOFF_SPECIAL
#undef ROW_SELECT_ONOFF_FIXED_SPECIAL
