#include "SnareParameters.h"
#include "Snare.h"
#include "menu.h"
#include "MenuText.h"
#include <stddef.h>

/*
 * Snare parameter source of truth.
 *
 * ParameterArray/SceneData provide generic per-slot storage. This file defines
 * what each storage cell means when the slot contains a snare: SD-card key,
 * menu labels, dtype, morph/mod/automation capability flags, and runtime
 * binding into SnareVoice or a supplemental binding kind.
 */
/*
 * Load-menu type metadata for Snare instruments.
 *
 * Inputs/outputs: InstrumentManager imports this immutable label and flag
 * byte into the central registry. Clients read it through registry accessors
 * instead of hardcoding "Snare" or Basic policy in Menu/filesystem code.
 * Affiliates are the Instrument Load browser and assignment-limit checks.
 */
const char snare_instrument_display_label[] = "Snare";
const uint8_t snare_instrument_type_flags = SNARE_INSTRUMENT_TYPE_FLAGS;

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
 * What:       BIND_SPECIAL stores the SnareVoice offset, scalar type and
 *             fixed DSP setter tag; BIND keeps the generic tag-zero meaning.
 * Why:        the runtime writer no longer searches file_key strings per write.
 * Inputs:     member path, scalar type and optional IM_SPECIAL_* tag.
 * Outputs:    one instrument_runtime_binding_t initializer.
 * Accessors:  ROW_SPECIAL()/ROW_MENU_SPECIAL() below.
 * Affiliates: InstrumentManager.h and check_special_tags.py.
 */
#define BIND_SPECIAL(member_, type_, special_) \
    { INSTRUMENT_BIND_INSTANCE_OFFSET, (uint16_t)offsetof(SnareVoice, member_), type_, special_ }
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
 * InstrumentManager so selectors such as filter type and retrigger can remain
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
 * What:       ROW_SELECT_SPECIAL's flags and binding, but the dtype byte is
 *             DTYPE_ON_OFF | (tag_ << 4): the high nibble names the on/off
 *             sub-type (ONOFF_TAG_OSC_RUN) so menu.c shows oscRunNames.
 *             Flags are AUTOMATABLE | SELECTOR (not morphable/modulatable).
 * Why:        all 16 DTYPE_MENU ids and all dtype values are taken; this
 *             reuses DTYPE_ON_OFF's unused high nibble.
 * Inputs:     key, category, long/short label, tag, member, type, IM tag.
 * Outputs:    one ParamDescriptor initializer.
 * Accessors:  the osc1_run row below.
 * Affiliates: ONOFF_TAG_OSC_RUN (MenuText.h); menu.c DTYPE_ON_OFF sites;
 *             ROW_SELECT_SPECIAL above.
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
 * ROW_NOBIND is for descriptor-owned cells that do not write a SnareVoice
 * member directly. These are single-endpoint supplemental values such as
 * modulation target selectors, so they intentionally start with flags=0 rather
 * than FLAGS_IMAGE.
 */
#define ROW_NOBIND(key_, cat_, long_, short_, dtype_, bind_kind_) \
    { key_, short_, long_, cat_, dtype_, 0u, MOD_NONE, { bind_kind_, 0u, 0u, IM_SPECIAL_NONE } }

/*
 * ROW_NOBIND_IMAGE is for image parameters whose runtime destination is not a
 * SnareVoice member. The value still morphs, can be a modulation/automation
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
 * it is a direct SnareVoice member.
 *
 * This small wrapper exists so instrument_decimation rows advertise their
 * intended contract directly at the row site. ROW_NOBIND_IMAGE remains the
 * generic supplemental-image helper for any future non-instance parameter.
 */
#define ROW_SLOT_DECIMATION(key_, cat_, long_, short_, dtype_) \
    ROW_NOBIND_IMAGE(key_, cat_, long_, short_, dtype_, MOD_0_127, INSTRUMENT_BIND_SLOT_DECIMATION)

/*
 * Snare-local descriptor indices.
 *
 * These enum values must stay in the same order as snare_param_descriptors[].
 * Menu layouts use the names instead of raw numbers, while Scene/Storage still
 * stores the numeric descriptor index. The slot identity is supplied elsewhere.
 */
typedef enum {
    SNARE_PARAM_OSC1_WAVE = 0u,
    SNARE_PARAM_OSC1_PITCH_COARSE,
    SNARE_PARAM_OSC1_PITCH_FINE,
    SNARE_PARAM_NOISE_FREQ,
    SNARE_PARAM_OSC1_NOISE_MIX,
    SNARE_PARAM_FILTER_FREQ,
    SNARE_PARAM_FILTER_RESO,
    SNARE_PARAM_FILTER_DRIVE,
    SNARE_PARAM_FILTER_TYPE,
    SNARE_PARAM_AMP_ENVELOPE_ATTACK,
    SNARE_PARAM_AMP_ENVELOPE_DECAY,
    SNARE_PARAM_AMP_ENVELOPE_SLOPE,
    SNARE_PARAM_AMP_ATTACK_REPEAT,
    SNARE_PARAM_PITCH_ENVELOPE_DECAY,
    SNARE_PARAM_PITCH_ENVELOPE_AMOUNT,
    SNARE_PARAM_PITCH_ENVELOPE_SLOPE,
    SNARE_PARAM_INSTRUMENT_VOL,
    SNARE_PARAM_INSTRUMENT_PAN,
    SNARE_PARAM_INSTRUMENT_DRIVE,
    SNARE_PARAM_INSTRUMENT_DECIMATION,
    SNARE_PARAM_LFO_RATE,
    SNARE_PARAM_LFO_AMOUNT,
    SNARE_PARAM_LFO_AMOUNT_2,
    SNARE_PARAM_LFO_WAVE,
    SNARE_PARAM_LFO_RETRIGGER_VOICE,
    SNARE_PARAM_LFO_POLARITY,
    SNARE_PARAM_LFO_SYNC,
    SNARE_PARAM_LFO_OFFSET,
    SNARE_PARAM_VELO_VOL_ON_OFF,
    SNARE_PARAM_VELO_MOD_AMOUNT,
    SNARE_PARAM_VELO_MOD_DEST,
    SNARE_PARAM_LFO_TARGET_VOICE,
    SNARE_PARAM_LFO_TARGET_PARAM,
    SNARE_PARAM_LFO_TARGET_VOICE_2,
    SNARE_PARAM_LFO_TARGET_PARAM_2,
    SNARE_PARAM_TRANSIENT_WAVE,
    SNARE_PARAM_TRANSIENT_VOL,
    SNARE_PARAM_TRANSIENT_FREQ,
    SNARE_PARAM_OSC1_POSITION, /* S086 P3: appended; preserve all prior IDs. */
    SNARE_PARAM_OSC1_TYPE, /* S087 B: appended; preserve all prior IDs. */
    SNARE_PARAM_OSC1_RUN, /* S088: appended; preserve all prior IDs. */
    SNARE_PARAM_VOICE_CHAIN, /* S089 P2: appended; preserve all prior IDs. */
    SNARE_PARAM_SPC_TONE,         /* S109: appended (42) */
    SNARE_PARAM_COUNT
} snare_param_index_t;

_Static_assert(SNARE_PARAM_VOICE_CHAIN == SNARE_IDX_VOICE_CHAIN,
               "SNARE_IDX_VOICE_CHAIN must name the voice_chain row (S101 P3)");
_Static_assert(SNARE_PARAM_SPC_TONE == SNARE_IDX_SPC_TONE,
               "SNARE_IDX_SPC_TONE must name the spc_tone row (S109)");
_Static_assert(SNARE_PARAM_DESCRIPTOR_COUNT == SNARE_PARAM_COUNT,
               "SNARE_PARAM_DESCRIPTOR_COUNT must match snare_param_index_t");

/*
 * Snare parameter descriptors.
 *
 * Each row defines the SD-card key, category label, long edit label,
 * three-character menu label, display dtype, capability flags, modulation
 * domain, and runtime binding for one descriptor-indexed storage cell.
 */
const ParamDescriptor snare_param_descriptors[] = {
    ROW_MENU("osc1_wave", CAT_OSC, LONG_WAVE, SHORT_WAVE, MENU_WAVEFORM, MOD_WAVE, osc.waveform, TYPE_UINT8),
    ROW_SPECIAL("osc1_pitch_coarse", CAT_OSC, LONG_COARSE, SHORT_COARSE, DTYPE_0B127, MOD_0_127, osc.modNodeValue, TYPE_SPECIAL_F, IM_SPECIAL_PITCH_COARSE | IM_SPECIAL_OSC1),
    ROW_SPECIAL("osc1_pitch_fine", CAT_OSC, LONG_FINE, SHORT_FINE, DTYPE_PM63, MOD_PM63, osc.modNodeValue, TYPE_SPECIAL_F, IM_SPECIAL_PITCH_FINE | IM_SPECIAL_OSC1),
    ROW_SPECIAL("noise_freq", CAT_NOISE, LONG_FREQ, SHORT_NOISE, DTYPE_0B127, MOD_0_127, noiseOsc.modNodeValue, TYPE_SPECIAL_F, IM_SPECIAL_NOISE_FREQ | IM_SPECIAL_OSC_NOISE),
    ROW("osc1_noise_mix", CAT_NOISE_OSC, LONG_MIX, SHORT_MIX, DTYPE_0B127, MOD_0_127, mix, TYPE_FLT),
    ROW_SPECIAL("filter_freq", CAT_FILTER, LONG_FREQ, SHORT_FREQ, DTYPE_0B127, MOD_0_127, filter.f, TYPE_FLT, IM_SPECIAL_FILTER_FREQ),
    ROW_SPECIAL("filter_reso", CAT_FILTER, LONG_RESONANCE, SHORT_FIL_RESO, DTYPE_0B127, MOD_0_127, filter.q, TYPE_FLT, IM_SPECIAL_FILTER_RESO),
    ROW_SPECIAL("filter_drive", CAT_FILTER, LONG_DRIVE, SHORT_DRIVE, DTYPE_0B127, MOD_0_127, filter.drive, TYPE_FLT, IM_SPECIAL_FILTER_DRIVE),
    ROW_MENU_SPECIAL("filter_type", CAT_FILTER, LONG_TYPE, SHORT_FIL_TYPE, MENU_FILTER, MOD_NONE, filterType, TYPE_UINT8, IM_SPECIAL_FILTER_TYPE),
    ROW_SPECIAL("amp_envelope_attack", CAT_VELO_EG, LONG_ATTACK, SHORT_ATTACK, DTYPE_0B127, MOD_0_127, oscVolEg.attack, TYPE_FLT, IM_SPECIAL_AMP_ATTACK),
    ROW_SPECIAL("amp_envelope_decay", CAT_VELO_EG, LONG_DECAY, SHORT_DECAY, DTYPE_0B127, MOD_0_127, oscVolEg.decay, TYPE_FLT, IM_SPECIAL_AMP_DECAY),
    ROW_SPECIAL("amp_envelope_slope", CAT_VELO_EG, LONG_SLOPE, SHORT_SLOPE, DTYPE_0B127, MOD_0_127, oscVolEg.slope, TYPE_FLT, IM_SPECIAL_AMP_SLOPE),
    ROW("amp_attack_repeat", CAT_VELO_EG, LONG_REPEAT_CNT, SHORT_REPEAT, DTYPE_0B127, MOD_NONE, oscVolEg.repeat, TYPE_UINT8),
    ROW_SPECIAL("pitch_envelope_decay", CAT_PITCH_MOD, LONG_DECAY, SHORT_DECAY, DTYPE_0B127, MOD_0_127, oscPitchEg.decay, TYPE_FLT, IM_SPECIAL_PITCH_EG_DECAY),
    ROW_SPECIAL("pitch_envelope_amount", CAT_PITCH_MOD, LONG_AMOUNT, SHORT_FM_AMNT, DTYPE_0B127, MOD_0_127, egPitchModAmount, TYPE_FLT, IM_SPECIAL_PITCH_EG_AMOUNT),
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
     * Affiliates: Snare.c: Snare_triggerVoice() and
     *             Snare_calcSyncBlockVoice(); FILESYSTEM_SPEC.md (the key);
     *             086_SESSION_HANDOFF_LOG.md §4.
     */
    ROW("osc1_position", CAT_OSC, LONG_POSITION, SHORT_POS, DTYPE_0B127, MOD_0_127, osc.position, TYPE_UINT8),
    /*
     * osc1_type: typ, the oscillator type (S087 stage B; S094 P1 S3 pwm).
     *
     * What:       0 wav, 1 smp, 2 slp, 3 wtb, 4 pwm (OSC_TYPE_*), stored in
     *             osc.oscType through IM_SPECIAL_OSC_TYPE (osc_setType()).
     * Why:        S087 P0 §4: osc1 selects stock waves, samples, loops or
     *             wavetables. A selector (never morphed, Normal image only,
     *             applied before the Morph image, step-automatable, not an
     *             LFO/velocity target), appended last so every existing ID
     *             and file key is unchanged; a file without the key loads 0.
     * Inputs:     menu edit, Kit/Scene/Instrument apply, the trigger restore,
     *             step automation.
     * Outputs:    osc.oscType and the type state (osc_setType()).
     * Accessors:  instrumentManager_writeSpecialRuntime().
     * Affiliates: the typed renderers (Oscillator.c S087 section);
     *             S087 P0 §12.5.
     */
    ROW_SELECT_SPECIAL("osc1_type", CAT_OSC, LONG_TYPE, SHORT_FIL_TYPE, MENU_OSC_TYPE, osc.oscType, TYPE_UINT8, IM_SPECIAL_OSC_TYPE | IM_SPECIAL_OSC1),
    /*
     * osc1_run: run, the oscillator run mode (S088 P0).
     *
     * What:       0 rst, 1 fre, 2 itp, stored in the engine runMode field through
     *             IM_SPECIAL_OSC_RUN.
     * Why:        S088 P0 §1: three oscillator trigger behaviours. A selector
     *             (never morphed, Normal image only, applied before the Morph
     *             image, one step-automation value per step, no LFO/velocity
     *             target). Appended last so every existing index, automation
     *             ID, token, NRPN ID and Learn row is unchanged; a file
     *             without the key loads 0 (rst, today's sound).
     * Inputs:     menu edit, Kit/Scene/Instrument apply, step automation.
     * Outputs:    runMode.  Accessors: the special writer.
     * Affiliates: OSC_RUN_*; oscRunNames; ONOFF_TAG_OSC_RUN.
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
     * spc_tone: the Spc chain's tone (S109).
     *
     * What:       stored 63 = the open tone; below 63 a low-pass closing
     *             toward ~600 Hz, above 63 a high-pass opening toward ~3 kHz
     *             (voiceSpace.c vs_block()). Shown as spt
     *             (DTYPE_PM63) while the chain is Spc, "---" in T+D / WFd.
     *             A plain row bound to the engine's space.tone byte.
     * Why:        "bipolar tone control for spatialize" (S109); the
     *             instrument_decimation byte could not be a bipolar centre.
     *             Appended; a file without the key loads 63 (the per-row
     *             seed), so every older patch starts at the open tone.
     * Accessors:  vs_block(); menu.c menu_spaceRole().
     */
    ROW("spc_tone", CAT_SPACE, LONG_TONE, SHORT_TON, DTYPE_PM63, MOD_PM63, space.tone, TYPE_UINT8),
};

/* Runtime registry count used by InstrumentManager bounds checks. */
const uint8_t snare_param_descriptor_count =
    (uint8_t)(sizeof(snare_param_descriptors) / sizeof(snare_param_descriptors[0]));

/*
 * Snare voice menu layout.
 *
 * This preserves menuPages.old VOICE4 positions using snare descriptor enum
 * names.
 * Page cells that used to point at deleted/non-instrument PAR_* ids stay empty
 * in this instrument-owned table so Menu can keep those owners separate.
 */
const instrument_menu_page_t snare_menu_pages[] = {
    /* S086 P3 (086 log §4.1): coa fin wav pos; noi mix move to screen 2.
    ** S088: screen 2 is noi mix typ run (cells 4..7). */
    {{ SNARE_PARAM_OSC1_PITCH_COARSE, SNARE_PARAM_OSC1_PITCH_FINE, SNARE_PARAM_OSC1_WAVE, SNARE_PARAM_OSC1_POSITION, SNARE_PARAM_NOISE_FREQ, SNARE_PARAM_OSC1_NOISE_MIX, SNARE_PARAM_OSC1_TYPE, SNARE_PARAM_OSC1_RUN, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    {{ SNARE_PARAM_AMP_ENVELOPE_ATTACK, SNARE_PARAM_AMP_ENVELOPE_DECAY, SNARE_PARAM_AMP_ATTACK_REPEAT, SNARE_PARAM_AMP_ENVELOPE_SLOPE, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    {{ SNARE_PARAM_PITCH_ENVELOPE_DECAY, SNARE_PARAM_PITCH_ENVELOPE_SLOPE, SNARE_PARAM_PITCH_ENVELOPE_AMOUNT, INSTRUMENT_MENU_SKIP, SNARE_PARAM_VELO_MOD_DEST, SNARE_PARAM_VELO_MOD_AMOUNT, SNARE_PARAM_VELO_VOL_ON_OFF, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    {{ INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    /* S089 P2: the transient page is wav vol frq chn (the chain selector). */
    {{ SNARE_PARAM_TRANSIENT_WAVE, SNARE_PARAM_TRANSIENT_VOL, SNARE_PARAM_TRANSIENT_FREQ, SNARE_PARAM_VOICE_CHAIN, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    {{ SNARE_PARAM_FILTER_FREQ, SNARE_PARAM_FILTER_RESO, SNARE_PARAM_FILTER_TYPE, SNARE_PARAM_FILTER_DRIVE, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    /*
     * One wide LFO sub-page: oscillator controls, application shape/amounts,
     * then target selector pairs. Menu displays this 16-cell row as four-cell
     * screens behind the same SELECT button, so the old Mix/Voice sub-page
     * below remains accessible.
     */
    {{ SNARE_PARAM_LFO_RATE, SNARE_PARAM_LFO_SYNC, SNARE_PARAM_LFO_WAVE, SNARE_PARAM_LFO_OFFSET, SNARE_PARAM_LFO_RETRIGGER_VOICE, SNARE_PARAM_LFO_POLARITY, SNARE_PARAM_LFO_AMOUNT, SNARE_PARAM_LFO_AMOUNT_2, SNARE_PARAM_LFO_TARGET_VOICE, SNARE_PARAM_LFO_TARGET_PARAM, SNARE_PARAM_LFO_TARGET_VOICE_2, SNARE_PARAM_LFO_TARGET_PARAM_2, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
    /* S109: spc_tone on screen 2 (spt under Spc). */
    {{ SNARE_PARAM_INSTRUMENT_VOL, SNARE_PARAM_INSTRUMENT_PAN, SNARE_PARAM_INSTRUMENT_DECIMATION, SNARE_PARAM_INSTRUMENT_DRIVE, SNARE_PARAM_SPC_TONE, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY, INSTRUMENT_MENU_EMPTY }},
};

/* Number of instrument-owned subpages exposed for the Snare voice page. */
const uint8_t snare_menu_page_count =
    (uint8_t)(sizeof(snare_menu_pages) / sizeof(snare_menu_pages[0]));

_Static_assert(SNARE_MENU_PAGE_COUNT ==
                   (sizeof(snare_menu_pages) / sizeof(snare_menu_pages[0])),
               "SNARE_MENU_PAGE_COUNT must match snare_menu_pages");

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
