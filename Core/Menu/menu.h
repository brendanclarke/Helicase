/*
 * menu.h — LXR-02 menu system.
 * Ported from original LXR AVR menu.h by Julian Schmidt.
 * PROGMEM / pgmspace stripped. Direct array access throughout.
 */

/*
 *  Modified on: 17.05.2026
 * ------------------------------------------------------------------------------------------------------------------------
 *  Modifications Copyright 2026 Brendan Clarke
 *  brendanpaulclarke@gmail.com
 *  https://www.brendanclarke.com
 * ------------------------------------------------------------------------------------------------------------------------
 *  The modifications to this file are part of the LXR02 Open-Source software.
 *  The same license and restrictions on use for the LXR software apply.
 * ------------------------------------------------------------------------------------------------------------------------
 */

#ifndef __LCD_MENU_MANAGER__
#define __LCD_MENU_MANAGER__

#include <stdint.h>
// #include "Parameters.h"
#include "ParameterArray.h"

#define NUM_SUB_PAGES   8
#define MASK_PARAMETER  0x07
#define MASK_PAGE       0xf8
#define PAGE_SHIFT      3
/* S106 P4: SEQ_PAGE's track-settings third screen (the `sus` cell). */
#define MENU_SEQ_TRACK_SUS_SUBPAGE 3u

/*
 * S074 Scene-owned bus compressor page (sub-page 3 since S080 P2).
 *
 * It is deliberately the last populated settings sub-page and holds only the
 * four Scene-owned compressor cells (cmp, cam, ctm, csc). The Global screen
 * before it (scd, qcd, qac) shows the '^' cue and this page shows '+'. New
 * global pages go before it and move this constant; menu cues, the
 * cross-sub-page encoder step and the diagnostic check use the named boundary
 * rather than a duplicated literal.
 */
#define MENU_GLOBAL_SCENE_SUBPAGE 3u
_Static_assert(MENU_GLOBAL_SCENE_SUBPAGE < NUM_SUB_PAGES,
               "Scene-owned settings page must be a real sub-page");

extern uint8_t menu_activePage;
extern uint8_t menu_activeVoice;
extern uint8_t menu_playedPattern;
extern uint8_t menu_shownPattern;
extern uint8_t menu_currentBar;
extern uint8_t menu_muteModeActive;
/*
 * Voice-page morph endpoint display/edit flag.
 *
 * Why: SHIFT+VOICE reuses the normal voice pages while pointing their values at
 * the morph endpoint buffer instead of the active kit buffer. Menu owns this
 * flag because Menu owns display value selection and edit destinations; Preset
 * owns applying active sound parameters to DSP.
 *
 * Inputs/accessors: buttonHandler sets this through menu_setVoiceModeShowMorph().
 * Outputs/effects: menu repaint and edit helpers choose parameters2[] for
 * voice-page sound parameters while nonzero. Confederates: parameters2[] is the
 * morph-kit endpoint buffer, parameter_values[] is the active-kit buffer, and
 * Preset's morph interpolation reads both. Risk: global, pattern, STEP, load,
 * save, and performance parameters must never be redirected to parameters2[].
 */
extern uint8_t voiceModeShowMorph;

/*
 * Numbered Load/Save browser slots retained by Menu.
 *
 * Kit and KitMrp are separate UI entries but both browse numbered Kit/
 * directories. Settings/Samples are unnumbered and never index this array.
 * Keeping the count at the first non-kit load type prevents KitMrp from
 * reusing the normal Kit cursor storage by accident.
 */
#define NUM_PRESET_LOCATIONS 8
extern uint16_t menu_currentPresetNr[NUM_PRESET_LOCATIONS];

enum PageNames {
    VOICE1_PAGE, VOICE2_PAGE, VOICE3_PAGE,
    VOICE4_PAGE, VOICE5_PAGE, VOICE6_PAGE, VOICE7_PAGE,
    MENU_MIDI_PAGE,
    LOAD_PAGE,
    SAVE_PAGE,
    PERFORMANCE_PAGE,
    SEQ_PAGE,
    EUKLID_PAGE,
    PATTERN_SETTINGS_PAGE,
    RECORDING_PAGE,
    /*
     * The Generator page (S106 P7; SHIFT+MODE STEP). It took SOM_PAGE's slot,
     * so EFFECT_PAGE keeps its value. Cells: menuPages.h's static block, with
     * labels and values from the generator registry (menu.c "Generator page
     * cells").
     */
    GENERATOR_PAGE,
    /*
     * Effect page (SHIFT+PERF, Session 072 step 7). Cells are resolved by
     * menuEffects.c, not by the static page table (menuPages.h). Appended so
     * earlier page ids keep values.
     */
    EFFECT_PAGE,
    NUM_PAGES
};

enum NamesEnum {
    TEXT_EMPTY = 0, TEXT_COARSE, TEXT_FINE, TEXT_ATTACK, TEXT_DECAY,
    TEXT_PITCH_DECAY, TEXT_MOD_AMOUNT, TEXT_FM_AMOUNT, TEXT_FM_FREQ,
    TEXT_DRIVE, TEXT_VOLUME,                    /* 10 */
    TEXT_PAN, TEXT_NOISE, TEXT_MIX, TEXT_REPEAT,
    TEXT_FILTER_F, TEXT_FILTER_RESO, TEXT_FILTER_TYPE,
    TEXT_MOD_OSC1_FREQ, TEXT_MOD_OSC2_FREQ,
    TEXT_MOD_OSC1_GAIN,                         /* 20 */
    TEXT_MOD_OSC2_GAIN,
    TEXT_FREQ_LFO, TEXT_MOD_LFO, TEXT_WAVE_LFO, TEXT_TARGET_LFO,
    TEXT_SYNC_LFO, TEXT_RETRIGGER_LFO, TEXT_OFFSET_LFO,
    TEXT_TARGET_VOICE_LFO,
    TEXT_EG_SLOPE,                              /* 30 */
    TEXT_DECAY_CLOSED, TEXT_DECAY_OPEN, TEXT_WAVEFORM,
    TEXT_TRANSIENT_WAVE, TEXT_TRANSIENT_VOLUME, TEXT_TRANSIENT_FREQ,
    TEXT_EQ_GAIN, TEXT_EQ_FREQ,
    TEXT_ROLL_SPEED, TEXT_X_FADE,               /* 40 */
    TEXT_STEP_VELOCITY, TEXT_NOTE, TEXT_PROBABILITY, TEXT_ACTIVE_STEP,
    TEXT_PAT_LENGTH, TEXT_NUM_STEPS, TEXT_ROTATION,
    TEXT_BPM, TEXT_EXT_SYNC,
    TEXT_MIDI_CHANNEL, TEXT_AUDIO_OUT,          /* 50 */
    TEXT_EFFECT_MORPH, TEXT_PATTERN_BEAT, TEXT_PATTERN_NEXT,
    TEXT_MODE, TEXT_OSC_VOLUME, TEXT_FILTER_DRIVE,
    TEXT_VEL_DEST, TEXT_VEL_AMT, TEXT_VEL_MOD_VOL,
    TEXT_FETCH,                                 /* 60 */
    TEXT_FOLLOW, TEXT_QUANTISATION, TEXT_AUTOMATION_TRACK,
    TEXT_PARAM_DEST, TEXT_PARAM_VAL, TEXT_SHUFFLE,
    TEXT_SCREENSAVER_ON_OFF,
    TEXT_SKIP,
    TEXT_POS_X, TEXT_POS_Y,                     /* 70 */
    TEXT_FLUX, TEXT_SOM_FREQ, TEXT_MIDI_MODE,
    TEXT_MIDI_ROUTING, TEXT_MIDI_FILT_TX, TEXT_MIDI_FILT_RX,
    TEXT_TRIGGER_IN_PPQ, TEXT_TRIGGER_OUT1_PPQ, TEXT_TRIGGER_OUT2_PPQ,
    TEXT_TRIGGER_GATE_MODE, TEXT_BAR_RESET_MODE, TEXT_MIDI_CHAN_GLOBAL,
    TEXT_CPU_USE,
    TEXT_OSC_INTERP,
    TEXT_TRACK_SCALE,
    /*
     * Static PERF labels for Scene-retained per-voice Morph amounts.
     *
     * These are menu text ids, not ParamDescriptors, because PERF edits flat
     * Scene controls. The corresponding parameter ids are contiguous
     * PAR_VOICE1_MORPH..PAR_VOICE6_MORPH.
     */
    TEXT_VOICE1_MORPH, TEXT_VOICE2_MORPH, TEXT_VOICE3_MORPH,
    TEXT_VOICE4_MORPH, TEXT_VOICE5_MORPH, TEXT_VOICE6_MORPH,
    /* Pattern pool-use widget; parallel short/long enums below stay aligned. */
    TEXT_PAT_STORE_USE,
    /* Global AutoSave cell; parallel short/long enums below stay aligned. */
    TEXT_AUTOSAVE,
    /* S074 Scene-owned bus compressor page: cmp, cam, ctm, csc. */
    TEXT_BUS_COMP_MODE, TEXT_BUS_COMP_AMOUNT,
    TEXT_BUS_COMP_TIME, TEXT_BUS_COMP_SIDECHAIN,
    /* S095 P4 C5: read-only gain-reduction readout. */
    TEXT_BUS_COMP_GR,
    /* S078 per-track play mode label for the STEP track-settings page. */
    TEXT_TRACK_PLAY_MODE,
    /* S079 STEP step-special labels: condition, micro-timing, roll family. */
    TEXT_CONDITION, TEXT_MICROTIMING, TEXT_ROLL_RATE, TEXT_ROLL_RHYTHM,
    TEXT_ROLL_FILL,
    /*
     * S080 E2: BAR overlay settings on the SHIFT+REC page (BtnStat</-
     * BtnNote</BtnStat>/BtnNote>).
     */
    TEXT_PERF_BTN_LT, TEXT_PERF_NOTE_LT, TEXT_PERF_BTN_RT, TEXT_PERF_NOTE_RT,
    /* S080 F2: scene change/queue division and queue action globals. The
     * S080 F2 duplicate pcr label was removed in S080 P2 (Defect 5); the one
     * PC reset is TEXT_BAR_RESET_MODE. */
    TEXT_SCENE_CHANGE_DIV, TEXT_SCENE_QUEUE_DIV, TEXT_SCENE_QUEUE_ACTION,
    /* S080 G10: per-Scene chain parameter labels (cn1/nx1/cn2/nx2). */
    TEXT_CHAIN_COND1, TEXT_CHAIN_NEXT1, TEXT_CHAIN_COND2, TEXT_CHAIN_NEXT2,
    /* S080 P2 Defect 8a: per-track loopable label (lop) on the STEP page. */
    TEXT_TRACK_LOOPABLE,
    /* S081 P2: per-track automation ramp label (`rmp`, was `asm`). */
    TEXT_TRACK_AUTO_SMOOTH,
    /*
     * S083 follow-up (user 2026-10-22): the STEP track-settings `nte` cell
     * (track MIDI note) in category Track. TEXT_NOTE stays for the
     * step-special note on the STEP step page (category Step).
     */
    TEXT_TRACK_NOTE,
    /* S083 follow-up: SHIFT+REC overlay roll rhythm `pv<` / `pv>`. */
    TEXT_PERF_VEL_LT, TEXT_PERF_VEL_RT,
    /* S104 P1: the Global MIDI Omni channel `omn` (category MIDI). */
    TEXT_MIDI_CHAN_OMNI,
    /* S106 P4: the STEP track-settings `sus` cell (Track / Sustain), on
     * SEQ_PAGE sub-page 3. Reuses SHORT_SUS / LONG_SUSTAIN (no new label). */
    TEXT_TRACK_SUSTAIN,
    /* S106 P7: the Generator page: type, field placeholder, ato. */
    TEXT_GEN_TYPE, TEXT_GEN_FIELD, TEXT_GEN_ATO,
    NUM_NAMES
};

enum catNamesEnum {
    CAT_EMPTY, CAT_OSC, CAT_VELO_EG, CAT_PITCH_EG, CAT_PITCH_MOD,
    CAT_FM, CAT_VOICE, CAT_NOISE, CAT_NOISE_OSC, CAT_FILTER,
    CAT_MOD_OSC, CAT_LFO, CAT_TRANS, CAT_EQ,
    CAT_PATTERN, CAT_SOUND, CAT_STEP, CAT_EUKLID,
    CAT_GLOBAL, CAT_VELOCITY, CAT_PARAMETER, CAT_SEQUENCER,
    CAT_GENERATOR, CAT_MIDI, CAT_TRIGGER,
    /* S074: Scene-owned static cells on the bus compressor page. */
    CAT_SCENE,
    /* S078 P4: per-track Pattern settings category ("Track"); parallel to
     * catNames[] in MenuText.h, which must stay index-aligned. */
    CAT_TRACK,
    /* S080 E4: "Prfrmnc" category for the BAR overlay settings. */
    CAT_PERFORMANCE,
    /* S080 G10: "Chain" category for the scene chain parameters. */
    CAT_CHAIN,
    /* S083 follow-up: "Automtn" category of the track ramp cell `rmp`. */
    CAT_AUTOMATION,
    /* S097 P1 item 2: descriptor labels (MenuLabels.c, same order). */
    CAT_AMP_EG, CAT_PITCH, CAT_UNISON, CAT_FILT_EG, CAT_PITCH_ENV,
    CAT_SAMPLE, CAT_ENVELOPE, CAT_SPACE, CAT_TONE, CAT_EFFECT, CAT_BITS,
    CAT_CRUMPBIT, CAT_GRAIN, CAT_REVERB, CAT_DELAY, CAT_SHIMMER, CAT_ECHO,
    CAT_PLATE,
    /*
     * S105 P1 (A1): Katran's block categories (MenuLabels.c, same order).
     *
     * What:       nine categories named after the blocks of the Katran
     *             diagram: Osc 1, Osc 2, Buffer (the arena read's damping),
     *             Exciter (Osc 1's level and the noise into Distortion ch 2),
     *             Chaos (the four chaos-envelope rows), Stereo (rotation,
     *             width), VCA (the balance), Ring/FM (Osc 2's action on
     *             the cores) and the loop distortion (Distortn).
     * Why:        S105_P1_KATRAN_FURTHER_TWEAKS.md §A1.1: Category + Long must
     *             read as a phrase naming what a knob does ("Ring/FM Depth"),
     *             and the short name abbreviates the long name. The earlier
     *             categories (Oscilltr, FM, Envelope, Delay for the shaper)
     *             did not say which block a row belongs to.
     * Affiliates: KatranParameters.c (the rows), MenuLabels.c catNames[].
     */
    CAT_OSC1, CAT_OSC2, CAT_BUFFER, CAT_EXCITER, CAT_CHAOS, CAT_STEREO,
    CAT_VCA, CAT_RING_FM, CAT_DISTORTN,
    CAT_LABEL_COUNT
};

enum longNamesEnum {
    LONG_EMPTY, LONG_COARSE, LONG_FINE, LONG_ATTACK, LONG_DECAY,
    LONG_AMOUNT, LONG_FREQ, LONG_DRIVE, LONG_VOL, LONG_PAN, LONG_MIX,
    LONG_REPEAT_CNT, LONG_RESONANCE, LONG_TYPE, LONG_GAIN, LONG_WAVE,
    LONG_DEST_PARAM, LONG_CLOCKSYNC, LONG_RETRIGGER, LONG_OFFSET,
    LONG_DEST_VOICE, LONG_SLOPE, LONG_DECAY_CLOSED, LONG_DECAY_OPEN,
    LONG_ROLLRATE, LONG_MORPH, LONG_NOTE, LONG_PROBABILITY,
    LONG_NUMBER, LONG_LENGTH, LONG_STEPS, LONG_ROTATION,
    LONG_TEMPO, LONG_EXTERNAL_SYNC, LONG_AUDIO_OUT, LONG_MIDI_CHANNEL, LONG_EFFECT_MORPH,
    LONG_NEXT_PAT, LONG_PHASE, LONG_MODE, LONG_VOLUME_MOD,
    LONG_FETCH, LONG_FOLLOW, LONG_QUANTISATION,
    LONG_AUTOMATION_TRACK, LONG_AUTOMATION_DEST, LONG_AUTOMATION_VAL,
    LONG_SHUFFLE, LONG_SCREENSAVER,
    LONG_X, LONG_Y, LONG_FLUX, LONG_VELOCITY,
    LONG_FREQ1, LONG_FREQ2, LONG_GAIN1, LONG_GAIN2,
    LONG_MIDI_ROUTING, LONG_MIDI_FILT_TX, LONG_MIDI_FILT_RX,
    LONG_TRIGGER_IN, LONG_TRIGGER_OUT1, LONG_TRIGGER_OUT2,
    LONG_TRIGGER_GATE_MODE, LONG_BAR_RESET_MODE,
    LONG_CPU_USE_TIME,
    LONG_OSC_INTERP,
    LONG_SCALE,
    /* Long names used in single-parameter PERF edit view for 1vm..6vm. */
    LONG_VOICE1_MORPH, LONG_VOICE2_MORPH, LONG_VOICE3_MORPH,
    LONG_VOICE4_MORPH, LONG_VOICE5_MORPH, LONG_VOICE6_MORPH,
    /* Read-only Global widget title for the active Pattern pool occupancy. */
    LONG_PAT_STORE_USE,
    /* Long label for PAR_AUTOSAVE_ENABLED's Global edit view. */
    LONG_AUTOSAVE,
    /* S074 bus compressor long names. */
    LONG_BUS_COMP_MODE, LONG_BUS_COMP_AMOUNT,
    LONG_BUS_COMP_TIME, LONG_BUS_COMP_SIDECHAIN,
    LONG_BUS_COMP_GR,
    /* S078 per-track run mode long name: RunMode (S078 P4). */
    LONG_PLAY_MODE,
    /* S079 step-special long names (condition, micro-timing, roll family). */
    LONG_CONDITION, LONG_MICROTIMING, LONG_ROLL_RATE, LONG_ROLL_RHYTHM,
    LONG_ROLL_FILL,
    /* S080 overlay/scene/chain long names (parallel to TEXT_ additions). */
    LONG_PERF_BTN_LT, LONG_PERF_NOTE_LT, LONG_PERF_BTN_RT, LONG_PERF_NOTE_RT,
    LONG_SCENE_CHANGE_DIV, LONG_SCENE_QUEUE_DIV, LONG_SCENE_QUEUE_ACTION,
    LONG_CHAIN_COND1, LONG_CHAIN_NEXT1, LONG_CHAIN_COND2, LONG_CHAIN_NEXT2,
    /* S080 P2 Defect 8a: "Loopable". */
    LONG_TRACK_LOOPABLE,
    /* S081 P2: "Ramp" (was "Automtn", S083 follow-up). */
    LONG_TRACK_AUTO_SMOOTH,
    /* S083 follow-up: "Rhythm<" / "Rhythm>" (category Prfrmnc). */
    LONG_PERF_VEL_LT, LONG_PERF_VEL_RT,
    /* S097 P1 item 2: descriptor labels (MenuLabels.c, same order). */
    LONG_SAMPLERT, LONG_AMOUNT_2, LONG_POLARITY, LONG_DSTVOICE2,
    LONG_DSTPARAM2, LONG_POSITION, LONG_RUN_MODE, LONG_CHAIN, LONG_TUNING,
    LONG_SLIDE, LONG_CUTOFF, LONG_ENV_MOD, LONG_ACCENT, LONG_TONE,
    LONG_POSSPRD, LONG_SUSTLVL, LONG_RELEASE, LONG_SUSTAIN, LONG_SLEW,
    LONG_INTRVL1, LONG_INTRVL2, LONG_INTRVL3, LONG_DETUNE, LONG_SPREAD,
    LONG_MOTION, LONG_DRIVE_WORD, LONG_RESO, LONG_FILTTYPE, LONG_ROUTE,
    LONG_CUTOFS, LONG_RESOFS, LONG_ENVOFS, LONG_DRVOFS, LONG_LEVEL,
    LONG_WIDTH, LONG_PAN_WORD, LONG_SAMPLE, LONG_TUNE, LONG_TRIGGER,
    LONG_SPACE, LONG_TIME, LONG_FEEDBACK, LONG_ENVELOPE, LONG_BITOFF,
    LONG_BITINV, LONG_RATE, LONG_SUBTYPE, LONG_SWITCH, LONG_SUBPAN, LONG_AUX,
    LONG_PITCH2, LONG_PITCH3, LONG_DENSITY, LONG_BALANCE, LONG_FINEPTCH,
    LONG_DAMPING, LONG_XFEED, LONG_DEGRADE, LONG_WOWFLUTR, LONG_HOLD,
    /*
     * S100 P2: LONG_STEREO ("Stereo") is the former LONG_HEADS ("Heads"),
     * renamed in place: the Space types' `hed` row became `str` (the
     * stereo field: mono .. one head a side .. taps), and nothing else used
     * the entry, so the table keeps its size and every later id.
     */
    LONG_REVERSE, LONG_STEREO, LONG_DUCKING, LONG_PREDELAY, LONG_SIZE,
    LONG_DIFFUSN, LONG_LOWSHELF, LONG_LOWFREQ, LONG_HIGHDAMP, LONG_HIGHFREQ,
    LONG_MODULATN, LONG_FREEZE, LONG_INTERVAL, LONG_GATEBLOM, LONG_ECHORVB,
    LONG_BLEND,
    /* S099 P1: the chorus rows (Depth, Source) */
    LONG_DEPTH, LONG_SOURCE,
    /*
     * S103 P1 / S105 P1 (A1): the Katran's own long names (MenuLabels.c,
     * same order). S105 P1 removed Chaos, VCA Bal, Exciter, Wet, Drift,
     * Low Cut and OutFilt: their rows now read as Chaos Depth, VCA Balance,
     * Exciter Level, Distortion Blend, Delay WowFlutr and Voice Tone (existing
     * ids), and the low-cut row is gone (the band filter, A4). Added
     * Intermod (Chaos Intermod) and Sideband (Ring/FM Sideband). Label ids
     * are compile-time only; later ids renumber with no stored effect.
     */
    LONG_RUN, LONG_KICK, LONG_CYCLE, LONG_SKEW, LONG_SELFMOD, LONG_NOISEMIX,
    LONG_SYNCTHR, LONG_TRACK, LONG_INTERMOD, LONG_SIDEBAND,
    /* S104 P1: "Omni Ch" (MenuLabels.c, same position). */
    LONG_OMNI_CH,
    /* S106 P7 */
    LONG_READ_AUTO,
    /* S109: the Drum's constant FM depth, osc2_mod_base ("FM Constant" in the
     * long view; osc2_mod_amount keeps "FM Amount") (MenuLabels.c, same
     * position). */
    LONG_CONSTANT,
    LONG_LABEL_COUNT
};

enum shortNamesEnum {
    SHORT_EMPTY, SHORT_COARSE, SHORT_FINE, SHORT_ATTACK, SHORT_DECAY,
    SHORT_MOD, SHORT_FM_AMNT, SHORT_FREQ, SHORT_DRIVE,
    SHORT_VOL, SHORT_PAN, SHORT_NOISE, SHORT_REPEAT, SHORT_MIX,
    SHORT_FIL_RESO, SHORT_FIL_TYPE,
    SHORT_MOD_OSC1_FREQ, SHORT_MOD_OSC2_FREQ,
    SHORT_MOD_OSC1_GAIN, SHORT_MOD_OSC2_GAIN,
    SHORT_WAVE, SHORT_DEST, SHORT_SYNC, SHORT_RETRIGGER, SHORT_OFFSET,
    SHORT_VOICE, SHORT_SLOPE, SHORT_DECAY1, SHORT_DECAY2,
    SHORT_EQ_GAIN, SHORT_EQ_FREQ,
    SHORT_MORPH, SHORT_NOTE, SHORT_PROBABILITY,
    SHORT_STEP, SHORT_LENGTH, SHORT_ROTATION,
    SHORT_BPM, SHORT_CHANNEL, SHORT_OUT, SHORT_EFFECT_MORPH, SHORT_NXT,
    SHORT_VELOCITY, SHORT_FETCH, SHORT_FOLLOW, SHORT_QUANT,
    SHORT_TRACK, SHORT_VALUE, SHORT_SHUFFLE, SHORT_SCREEN_SAVER,
    SHORT_X, SHORT_Y, SHORT_FLUX, SHORT_MIDI, SHORT_MIDI_ROUTING,
    SHORT_MIDI_FILT_TX, SHORT_MIDI_FILT_RX,
    SHORT_TRIGGER_IN, SHORT_TRIGGER_OUT1, SHORT_TRIGGER_OUT2,
    SHORT_BAR_RESET_MODE, SHORT_CPU_USE, SHORT_OSC_INTERP, SHORT_SCALE,
    /* Compact PERF labels for per-voice Morph columns. */
    SHORT_VOICE1_MORPH, SHORT_VOICE2_MORPH, SHORT_VOICE3_MORPH,
    SHORT_VOICE4_MORPH, SHORT_VOICE5_MORPH, SHORT_VOICE6_MORPH,
    /* Read-only three-character label for Pattern pool occupancy. */
    SHORT_PAT_STORE_USE,
    /* Three-cell Global-page label for PAR_AUTOSAVE_ENABLED. */
    SHORT_AUTOSAVE,
    /* S074 bus compressor compact labels: cmp, cam, ctm, csc. */
    SHORT_BUS_COMP_MODE, SHORT_BUS_COMP_AMOUNT,
    SHORT_BUS_COMP_TIME, SHORT_BUS_COMP_SIDECHAIN,
    SHORT_BUS_COMP_GR,
    /* S078 per-track run mode compact label: run (S078 P4). */
    SHORT_PLAY_MODE,
    /* S079 step-special compact labels. */
    SHORT_CONDITION, SHORT_MICROTIMING, SHORT_ROLL_RATE, SHORT_ROLL_RHYTHM,
    SHORT_ROLL_FILL,
    /* S080 overlay/scene/chain compact labels (parallel to TEXT_ additions). */
    SHORT_PERF_BTN_LT, SHORT_PERF_NOTE_LT, SHORT_PERF_BTN_RT, SHORT_PERF_NOTE_RT,
    SHORT_SCENE_CHANGE_DIV, SHORT_SCENE_QUEUE_DIV, SHORT_SCENE_QUEUE_ACTION,
    SHORT_CHAIN_COND1, SHORT_CHAIN_NEXT1, SHORT_CHAIN_COND2, SHORT_CHAIN_NEXT2,
    /* S080 P2 Defect 8a: "lop". */
    SHORT_TRACK_LOOPABLE,
    /* S081 P2: "rmp" (was "asm", S083 follow-up). */
    SHORT_TRACK_AUTO_SMOOTH,
    /* S083 follow-up: "pv<" / "pv>". */
    SHORT_PERF_VEL_LT, SHORT_PERF_VEL_RT,
    /* S097 P1 item 2: descriptor labels (MenuLabels.c, same order). */
    SHORT_SRT, SHORT_AM1, SHORT_AM2, SHORT_POL, SHORT_VO1, SHORT_DS1,
    SHORT_VO2, SHORT_DS2, SHORT_POS, SHORT_CHN, SHORT_TUN, SHORT_SLD,
    SHORT_CUT, SHORT_ENV, SHORT_ACC, SHORT_TON, SHORT_PSP, SHORT_SLV,
    SHORT_REL, SHORT_SUS, SHORT_SLW, SHORT_IN1, SHORT_IN2, SHORT_IN3,
    SHORT_DTN, SHORT_SPR, SHORT_MOT,
    /* S103 P3 D1-D5: SHORT_FAT FDE FSL FRE FAM removed; the Colloid's filter
     * envelope rows use atk dec slv rel amt (another page from the amp
     * envelope; the long view reads "Filt EG ...") */
    SHORT_RTE, SHORT_FRO, SHORT_REO, SHORT_ENO,
    SHORT_DRO, SHORT_PAT, SHORT_PDE, SHORT_PSL, SHORT_PRE, SHORT_PAM,
    SHORT_NLV, SHORT_NTO, SHORT_NWD, SHORT_NPN, SHORT_SMA, SHORT_SMB,
    SHORT_SMC, SHORT_SMD, SHORT_TUA, SHORT_TUB, SHORT_TUC, SHORT_TUD,
    SHORT_LVA, SHORT_LVB, SHORT_LVC, SHORT_LVD, SHORT_DYA, SHORT_DYB,
    SHORT_DYC, SHORT_DYD, SHORT_PNA, SHORT_PNB, SHORT_PNC, SHORT_PND,
    SHORT_LON, SHORT_DRA, SHORT_DRB, SHORT_DRC, SHORT_DRD, SHORT_SRA,
    SHORT_SRB, SHORT_SRC, SHORT_SRD, SHORT_SPA, SHORT_SPB, SHORT_SPC,
    /* S103 P3 C3-C6: SHORT_STM SFB SDT STO removed; the Tetrakt's space rows
     * use tim fbk dtn ton, as the Spc chain and the Space delays do */
    SHORT_SPD, SHORT_TNA,
    SHORT_TNB, SHORT_TNC, SHORT_TND, SHORT_TEA, SHORT_TEB, SHORT_TEC,
    SHORT_TED, SHORT_WID, SHORT_BOF, SHORT_BIV, SHORT_FBK, SHORT_SUB,
    /* S103 P3 C2: SHORT_LNG removed; the CrumpBit grain length uses len */
    SHORT_SPN, SHORT_AUX, SHORT_P2, SHORT_P3, SHORT_DEN,
    SHORT_BAL, SHORT_DMP, SHORT_XFB, SHORT_DEG, SHORT_WOW, SHORT_HLD,
    /*
     * S100 P2: SHORT_STR ("str") is the former SHORT_HED ("hed"), renamed
     * in place for the Space types' stereo-field row (see LONG_STEREO).
     */
    /* S103 P3 C1: SHORT_DCY removed; the Space reverb/echo decay uses dec */
    SHORT_REV, SHORT_STR, SHORT_DCK, SHORT_SIZ, SHORT_DIF,
    SHORT_LSH, SHORT_LSF, SHORT_HSH, SHORT_HSF, SHORT_FRZ, SHORT_SHM,
    SHORT_INT, SHORT_E_TO_R, SHORT_BLN,
    /* S099 P1: the chorus rows; S099 P2: the effect's fx rte dpt mix (were
     * cho crt cdp cmx; csr, cbw, cdv and cwd removed) */
    /*
     * S103 P3 (S103_P3_SHORT_NAMES_MERGE.md Tier A): the effect's rate and
     * mix cells use the shared SHORT_RTE ("rte") and SHORT_MIX ("mix") ids;
     * the identical SHORT_FXR and SHORT_FXM entries were removed. Also
     * removed: SHORT_EG2 (unused), SHORT_ROLL (= SHORT_ROLL_RATE, "rol"),
     * SHORT_MODE (= SHORT_MOD, "mod"). Labels are compile-time ids with no
     * stored data, so the later ids renumber with no effect; MenuLabels.c
     * removes the same strings at the same positions (its static assert
     * holds the two lists to one length).
     */
    SHORT_FX, SHORT_FXD,
    /*
     * S103 P1 / S105 P1 (A1): the Katran's own short names.
     *
     * What:       kik; the chaos rows cyc skw imd (the former cy1 sk1 dp1,
     *             renamed in place) and chs; dtk; exc (Exciter Level), slf
     *             (Mod Osc SelfMod), r/f (Ring/FM Mode), sdb (Ring/FM
     *             Sideband). Removed: cy2 sk2 dp2 (A3, seven chaos rows ->
     *             four), src (A8: the buffer is an oscillator type), lct
     *             (A4: the band filter has no separate low-cut).
     * Why:        the rule of S105_P1_KATRAN_FURTHER_TWEAKS.md §A1.1: a short
     *             name abbreviates its long name. S103 P3 Tier B's reuses
     *             that broke it (frq for Rate, dpt for Level, lvA / lvB) are
     *             undone in KatranParameters.c; shared ids stay shared only
     *             for the same word (drv, wid, dpt on different pages).
     */
    SHORT_KIK, SHORT_CYC, SHORT_SKW, SHORT_IMD, SHORT_CHS, SHORT_DTK,
    SHORT_EXC, SHORT_SLF, SHORT_RFM, SHORT_SDB,
    /* S104 P1: "omn" (MenuLabels.c, same position). */
    SHORT_OMN,
    /* S106 P7 */
    SHORT_GEN, SHORT_ATO,
    /* S109: the Drum mod page's pitch-envelope amount ("pit") and FM amount
     * ("fm"), told apart from velocity's "amt" (MenuLabels.c, same position). */
    SHORT_PIT, SHORT_FM,
    SHORT_LABEL_COUNT
};

#define PAR_RUNTIME_CPU_USE 0xFFFEu

/*
 * Virtual parameter sentinel for the read-only Pattern pool-use widget.
 *
 * What: distinguishes the retained Pattern StoreUse cell from real
 * ParameterArray entries. Why: Menu must format the one-shot occupancy value
 * specially and reject encoder edits without allocating a parameter slot.
 * Inputs/outputs: compile-time id only. Affiliates: menuPages.h, the CPU
 * widget render/edit guards, and pat_poolUsagePercent().
 */
#define PAR_PAT_STORE_USE 0xFFFDu

/*
 * Virtual parameter sentinel for the read-only bus-compressor readout
 * (S095 P4 C5).
 *
 * What: the fifth cell of the compressor page (`cgr`): the deepest gain
 * reduction and the loudest detector level since the last repaint. Why:
 * `cam` is set by ear and eye; the cell has no ParameterArray value, so it
 * follows the PAR_PAT_STORE_USE pattern (formatted specially, edits
 * rejected) at every site that handles that sentinel.
 * Affiliates: menuPages.h, busComp_meterRaw(), menu_serviceRuntimeWidgets().
 */
#define PAR_BUS_COMP_GR 0xFFFCu

#define ARROW_SIGN '>'

enum saveStateEnum {
    SAVE_STATE_EDIT_TYPE = 0,
    SAVE_STATE_EDIT_PRESET_NR,
    SAVE_STATE_EDIT_NAME1, SAVE_STATE_EDIT_NAME2,
    SAVE_STATE_EDIT_NAME3, SAVE_STATE_EDIT_NAME4,
    SAVE_STATE_EDIT_NAME5, SAVE_STATE_EDIT_NAME6,
    SAVE_STATE_EDIT_NAME7, SAVE_STATE_EDIT_NAME8,
    SAVE_STATE_OK
};

enum loadSaveEnum {
    SAVE_TYPE_FILE = 0,
    SAVE_TYPE_DIR,
    SAVE_TYPE_SIMPLE_DIR,
    /*
     * File/Dir remain the exact-case asyncfatfs diagnostics; Kit is the first
     * musical entry promoted back onto the panel.
     *
     * The remaining musical entries stay enumerated so their lower layers can
     * compile while menu.c gates reachability through its restored-type
     * whitelist. That avoids accidentally exposing stale save paths before
     * each format has been retested against the expanded asyncfatfs API.
     */
    SAVE_TYPE_KIT,
    /*
     * Kit Morph is a load-page mode, not a separate persisted file type.
     *
     * It intentionally sits immediately after SAVE_TYPE_KIT because the UI
     * should scroll from "Kit" to "KitMrp" before Settings/Samples. Both
     * entries browse the same Kit/ directory cache; the distinction is the
     * Preset commit endpoint: normal Kit replaces the selected Scene kit,
     * KitMrp copies source normal values into the selected Scenes' current
     * morph endpoints.
     */
    SAVE_TYPE_KIT_MORPH,
    SAVE_TYPE_SCENE,
    SAVE_TYPE_BANK,
    /* Numbered root Pattern library backed by `/Pattern/` `<name>.pat` v4 files. */
    SAVE_TYPE_PATTERN,
    SAVE_TYPE_GLO,
    SAVE_TYPE_SAMPLES,
    NUM_SAVE_TYPES
};

enum Datatypes {
    DTYPE_0B255 = 0,
    DTYPE_0B127,
    /*
     * Dedicated three-state LFO polarity dtype.
     *
     * Why this is not DTYPE_MENU: DTYPE_MENU packs the menu-table id into the
     * high nibble of the same byte, leaving only ids 0..15. Adding polarity as
     * menu id 16 wrapped back to id 0 and displayed the track-scale table. This
     * dtype keeps the stored value as the DSP enum 0..2 and gives Menu an
     * explicit clamp/display branch.
     */
    DTYPE_LFO_POLARITY,
    DTYPE_MENU,
    DTYPE_PM63,
    DTYPE_1B16,
    DTYPE_ON_OFF,
    DTYPE_MIX_FM,
    DTYPE_TARGET_SELECTION_LFO,
    DTYPE_TARGET_SELECTION_VELO,
    DTYPE_VOICE_LFO,
    DTYPE_AUTOM_TARGET,
    DTYPE_0b1,
    DTYPE_NOTE_NAME,
    DTYPE_0B15,
    DTYPE_1B128,
};

/*
 * A tagged DTYPE_0B127 (S099 P2): the Advanced types' Effect Depth (dpt).
 *
 * What:       DTYPE_0B127 with the high nibble DTYPE_TAG_FX_DEPTH: a plain
 *             0..127 row (range, clamp, edit, automation and modulation as
 *             DTYPE_0B127: every dtype switch masks the low nibble or treats
 *             its default as 0..127) whose 0, 1, 2 display "I", "II", "1+2"
 *             (the chorus's Juno modes, BBD_DPT_*); 3..127 display the number.
 *             S109 P2: under the other effect types (fld phs cmb oct) the
 *             type's own text is written first (menu.c menu_fxRow()), so the
 *             Juno names show under chr only.
 * Why:        one row for the chorus's mode and depth (the user's layout)
 *             without a new dtype for every switch: menu_formatDtype3() and
 *             the single-parameter painter name the three values.
 * Accessors:  ColloidParameters.c, AlkalineParameters.c (fx_depth);
 *             menu.c menu_formatDtype3(), the painter.
 */
#define DTYPE_TAG_FX_DEPTH   1u
#define DTYPE_0B127_FX_DEPTH ((uint8_t)(DTYPE_0B127 | (DTYPE_TAG_FX_DEPTH << 4)))
/*
 * A tagged DTYPE_0B127 (S105 P1 A2): Katran's Mod Osc Rate (rte).
 *
 * What:       a plain 0..127 row (every dtype switch masks the low
 *             nibble) whose 21 stop rows display the stop's name (/64 ..
 *             32b, katranParameters_rateName3()); other rows show their
 *             number.
 * Why:        the rate is step-synced (katPlfoInvTicks[]), so its
 *             musical stops must read as steps and bars.
 * Accessors:  KatranParameters.c (kat_plfo_rate); menu.c
 *             menu_formatDtype3().
 */
#define DTYPE_TAG_KAT_RATE   2u
#define DTYPE_0B127_KAT_RATE ((uint8_t)(DTYPE_0B127 | (DTYPE_TAG_KAT_RATE << 4)))

/*
 * Tagged DTYPE_0B127 for the Generator page (S106 P7, SD9): tag 7 = the type
 * cell (value = type id, shown by its 3-char name); tags 8..14 = field cell
 * 0..6 (value = the field's value, shown by gen_fieldText3()). Every dtype
 * switch masks the low nibble, so they behave as 0..127 elsewhere.
 */
#define DTYPE_TAG_GEN_TYPE     7u
#define DTYPE_TAG_GEN_FIELD0   8u
/* S106 P9: tag 15 = the type's aux field cell (PAR_GEN_AUX; the arp's Step
 * Multiple), shown by gen_fieldText3() with gen_auxDesc(). */
#define DTYPE_TAG_GEN_AUX      15u

typedef struct PageStruct {
    uint8_t  top1, top2, top3, top4, top5, top6, top7, top8;
    uint16_t bot1, bot2, bot3, bot4, bot5, bot6, bot7, bot8;
} Page;

typedef struct NameStruct {
    const uint8_t shortName;
    const uint8_t category;
    const uint8_t longName;
} Name;

typedef struct ModTargStruct {
    const uint8_t  nameIdx;
    const uint16_t param;
} ModTarg;

typedef struct ModTargetVoiceOffsetStruct {
    uint8_t start;
    uint8_t end;
} ModTargetVoiceOffset;

extern const enum Datatypes parameter_dtypes[NUM_PARAMS];
extern uint8_t parameter_values[NUM_PARAMS];
extern uint8_t parameters2[END_OF_SOUND_PARAMETERS];
extern char currentDisplayBuffer[2][16];
extern char editDisplayBuffer[2][17];

extern const ModTarg modTargets[];
extern const ModTargetVoiceOffset modTargetVoiceOffsets[6];
extern uint8_t paramToModTarget[END_OF_SOUND_PARAMETERS];

void menu_repaintAll(void);
void menu_repaint(void);
void menu_resetSaveParameters(void);
void menu_init(void);
void menu_start(void);
void menu_parseEncoder(int8_t inc, uint8_t button);
void menu_switchPage(uint8_t pageNr);
void menu_switchSubPage(uint8_t subPageNr);
/*
 * Enter nested Instrument Load/Save for one physical voice.
 *
 * Inputs: zero-based voice selected while a Load or Save page is active.
 * Output: the first Kit/Instrument-family entry reads one Scene's complete
 * seven-row HCNAMES block (Kit plus six Instruments) into a Menu scratch array,
 * then loads the selected Instrument type's `.hcindex`. Voice/type transitions
 * in that family reuse the scratch; numbered pool rows copy their index name
 * before payload I/O. Successful normal loads/saves update scratch plus one
 * accumulated dirty-Scene mask without reopening HCNAMES, while Morph actions
 * preserve identity. Plain encoder turns may still coalesce to the newest
 * request; names remain immediately available whenever the typed index owns
 * the shared filesystem cache. Leaving the combined family performs one
 * HCNAMES rewrite for all dirty Scenes, then discards the seven rows. Type,
 * Scene, voice, click, and Save controls remain locked only across immutable
 * payload/apply or entry/exit transactions.
 */
uint8_t menu_loadInstrumentVoicePressed(uint8_t voiceNr);
uint8_t menu_loadInstrumentIsActive(void);
uint8_t menu_loadSaveBarButtonPressed(uint8_t advance);
/*
 * Report whether nested Instrument Load owns an immutable in-flight transaction.
 *
 * Inputs: Menu's nested-load state, storage/apply busy state, and Preset's
 * terminal status. Output: nonzero from successful request posting through
 * an in-flight free-scroll Preset payload, staged commit, six-slot Morph
 * rebuild, and target rebind completion. This keeps mode/voice/Scene
 * ownership fixed; it does not prohibit the explicit coalesced number-only
 * encoder path described above. Clients: ButtonHandler mode/voice gesture
 * gates and Menu's Scene/exit selectors. This accessor is intentionally
 * narrower than generic storage busy and covers the LSR-01/LSR-04 race where
 * Preset owns the facade before Menu raises `menu_storageBusy`.
 */
uint8_t menu_loadInstrumentTransactionBusy(void);
void menu_loadInstrumentExit(void);
/*
 * Consume a SEQ button as a Scene selector while Load or nested Instrument Save
 * owns Scene targets.
 *
 * Inputs: a zero-based SEQ/Scene index. Output: nonzero only when the current
 * context owns the press; Kit/Scene Load toggles the selected-scene mask while
 * Kit Save and Instrument Load/Save select resident source/destination Scenes.
 * A full Kit request locks later presses only through payload commit/runtime
 * apply; its seven resident names are held in Menu scratch until the later
 * family exit. Changing the scratch Scene is itself an exit/entry boundary and
 * flushes any accumulated dirty Scenes before reading the new seven rows.
 * Clients: buttonHandler's foreground press dispatcher.
 * Menu owns this decision because it also owns mode, LCD cursor, and Scene LED
 * state; ButtonHandler remains a gesture router rather than duplicating those
 * policy tests.
 */
uint8_t menu_loadSceneButtonPressed(uint8_t scene_index);
void    menu_perfModeSceneButtonPressed(uint8_t scene_index);
/* S083 P2/Q9: whole-Scene change with origin (MIDI_ORIGIN_PANEL/MIDI). */
void    menu_perfModeSceneChangeFrom(uint8_t scene_index, uint8_t origin);
/* Bank page COPY: tap toggles Merge, hold shows the other view (S082 B2.12).
 * Inputs: ButtonHandler edges. Outputs: menu_bankUiFlags, LEDs, label. */
uint8_t menu_bankCopyPressed(void);
void    menu_bankCopyHoldReached(void);
void    menu_bankCopyReleased(void);
void    menu_bankCopyForceRelease(void);
uint8_t menu_bankCopyArmed(void);
/*
 * Run a deferred/queued scene change when the sequencer raises its fire flag
 * (S080 F8/F9). Input: none. Output: the pending change is executed (queue
 * action applied first). Client: buttonHandler_tick() on the main-loop
 * cadence, so a queued change fires regardless of the current menu.
 * Affiliates: seq_sceneChangeFirePending().
 */
void    menu_serviceDeferredSceneChange(void);
void    menu_refreshPerfSceneLeds(void);
/*
 * S080 G8 scene chain editor (SHIFT+PLAY+SEQ in PERF).
 *
 * menu_chainMenuOpen() shows a present Scene's chain (returns 1 when opened),
 * menu_chainMenuView() switches the viewed Scene while open,
 * menu_chainMenuClose() returns to PERF, menu_chainMenuIsOpen() reports the
 * latch. Clients: buttonHandler.c. Affiliates: PATTERN_SETTINGS_PAGE,
 * scene_getChain*()/scene_setChain*().
 */
uint8_t menu_chainMenuOpen(uint8_t scene_index);
void    menu_chainMenuView(uint8_t scene_index);
void    menu_chainMenuClose(void);
uint8_t menu_chainMenuIsOpen(void);
/*
 * DJ mode (S104 P1; contract in menu.c). menu_djOpen()/Close(): the DJ
 * screen over PERFORMANCE_PAGE (ButtonHandler opens it on SHIFT+PLAY+PERF and
 * closes it on any MODE press). menu_djIsOpen(): 1 while shown.
 * menu_djSetTempoCenti(): set the base tempo in 1/100 BPM (pots, tap).
 */
void menu_djOpen(void);
void menu_djClose(void);
uint8_t menu_djIsOpen(void);
void menu_djSetTempoCenti(uint16_t centi);
/*
 * Repaint the temporary MODE VOICE held Scene edit-mask view.
 *
 * Inputs are BankData's scene_mask_voice_edit and present-Scene mask. Output:
 * SEQ LEDs show the exact set of Scenes that voice/Scene parameter edits fan
 * out to while MODE VOICE is held. ButtonHandler calls this on the hold edge;
 * Menu calls it again after SEQ toggles.
 */
void    menu_refreshVoiceHeldSceneLeds(void);
uint8_t menu_voiceHeldSceneButtonPressed(uint8_t scene_index);
/*
 * Morph voice view setter.
 *
 * Why: buttonHandler owns the SHIFT+VOICE gesture, but Menu owns whether voice
 * pages display/edit the active kit or morph endpoint buffer. Input onOff is a
 * boolean. Output: voiceModeShowMorph is updated and subsequent Menu repaint,
 * encoder, and endless-pot code uses the matching parameter buffer.
 */
void menu_setVoiceModeShowMorph(uint8_t onOff);

/*
 * STEP-page track Morph endpoint view (S078 §5.4).
 *
 * Why: the per-track length/scale/shuffle Morph endpoints are Scene settings
 * and need an edit surface. Holding SHIFT in STEP mode shows and edits the
 * endpoints on the STEP front-page cells, mirroring the VOICE SHIFT Morph view.
 * Input onOff is a boolean owned by buttonHandler's SHIFT press/release in
 * SELECT_MODE_STEP. Output: the STEP page's len/scl/shf cells read and write
 * the active Scene's track Morph endpoints instead of the Pattern Normal
 * values, and the page repaints. Separate from voiceModeShowMorph so the VOICE
 * morph latch is never affected.
 */
void menu_setPatternTrackMorphEndpoint(uint8_t onOff);

/*
 * Effect-page SHIFT Morph view (Session 072 step 7; plan §13.5).
 *
 * Input: SHIFT held (1) or released (0) while SELECT_MODE_FX is active.
 * Output: Morphable Effect cells display/edit their Morph endpoint while on;
 * endless-pot snapshots refresh and the page repaints. Separate from
 * voiceModeShowMorph so VOICE's persistent Morph mode is never affected.
 */
void menu_setEffectShowMorph(uint8_t onOff);

/*
 * Show the Effect type's home screen after a hooked SELECT (S074).
 *
 * What: on the Effect page, leaves the full view, moves the cursor to the
 * type layout's home screen, refreshes pot mapping, re-renders the SELECT
 * LEDs through the type owner, and repaints with menu_repaint(). Without a
 * valid home it only re-renders and repaints. Caller: buttonHandler FX SELECT.
 */
void menu_effectShowHome(void);

/*
 * Effect-page voice mix overlay (S075 F2-F, approved +4 B SRAM1).
 *
 * SHIFT+TRACK shows the selected VOICE mix Scene-setting screen (`+`) over
 * the Effect page while preserving its sub-page, cursor, edit state and live
 * Effect LEDs. Begin moves/reselects the overlay; end restores the saved
 * Effect position and applies any latched Effect service actions. A real page
 * switch abandons the overlay and does not restore the Effect page.
 * Affiliates: buttonHandler.c and ledHandler.c.
 */
uint8_t menu_fxVoiceMixOverlayBegin(uint8_t track);
void menu_fxVoiceMixOverlayEnd(void);
uint8_t menu_fxVoiceMixOverlayActive(void);

/*
 * VOICE held-step automation overlay bridge.
 *
 * What: ButtonHandler calls menu_voiceAutoOverlayHoldExpired() when the common
 * hold timer crosses its deadline; Menu then owns held-step resolution and
 * rendering. menu_voiceAutoOverlayActive() lets ButtonHandler suppress later
 * SEQ tap/timer behavior while the overlay owns the gesture. Why: the raw
 * button array is ISR-owned, while overlay state and LCD/Pattern work are
 * foreground-owned. Affiliates: buttonHandler_tick(), buttonHandler_seqHeldMask(),
 * and menu_serviceRuntimeWidgets().
 */
void menu_voiceAutoOverlayHoldExpired(void);
uint8_t menu_voiceAutoOverlayActive(void);

/* Re-evaluate overlay LEDs/display after a visible bar change. */
void menu_voiceAutoOverlayBarChanged(void);
/*
 * Restart the automation-presence search after Pattern content changed (S075;
 * formerly menu_voiceAutoOverlayPatternDeleted()).
 *
 * What: restarts the bounded search shared by the VOICE pages (active track),
 * the STEP track-settings page (SEQ_PAGE, active track, `len`/`scl`/`shf`,
 * S078 P3), the Effect page (all seven tracks, S074), and the PERF page (all
 * seven tracks, S077 P6), then repaints, so underlines follow the new content
 * once the rescan completes. Why: a paste or clear can add or remove
 * automation anywhere in the viewed Pattern, and a removed target cannot be
 * proven absent without a full rescan. Inputs: none; call after Pattern
 * content has been changed. Outputs: a cleared search and a repaint on those
 * pages; nothing on other pages, whose next entry restarts the search anyway.
 * Callers: copyClearService.c (ccSvc_patternChangedUi()) after every Pattern
 * paste/clear and pot-clear register pass on the viewed Scene. Affiliates:
 * va_searchRestart() and va_scanService() in menu.c.
 */
void menu_patternContentChanged(void);
/*
 * Drop one target's underline now, without restarting the search (S075).
 *
 * What: clears the presence bit for one target in the current search result
 * and repaints; VOICE, Effect, PERF, and (S078 P3) the STEP track-settings
 * `len`/`scl`/`shf` bits of the active track are covered. Why: a pot clear
 * removes the underline at the turn (spec §8) while the background removal
 * runs; restarting the whole search would make every other underline vanish
 * until the rescan completes. The search loop filters targets waiting in the
 * register (ccSvc_targetPending()), so the bit cannot come back before the
 * removal finishes. Only for whole-Scene removals: a held-step-only removal
 * restarts the search instead. Inputs: Pattern target ID. Output: repaint.
 * Caller: ccClear_potTurned().
 */
void menu_automationTargetCleared(uint16_t target);
/*
 * Add one target's underline after a live-record write (S081 §12): sets the
 * matching bit of the current search result when the write is on the shown
 * Pattern (and, on VOICE/STEP pages, the searched track), then repaints.
 * Caller: liveRec_stepEnd().
 */
void menu_automationTargetRecorded(uint8_t scene, uint8_t track,
                                   uint16_t target);
/*
 * Copy/clear menu bridge (S075).
 *
 * menu_copyClearMenuChanged(): repaint after the copy/clear menu opened or
 * its selection changed. menu_copyClearMenuClosed(): the menu closed; drop
 * the CGRAM marker cache (the menu frame overwrote every marker cell) and
 * repaint the page in full. menu_isStorageBusy(): read-only view of the
 * Load/Save/Instrument storage lock, used to refuse an operation.
 * Clients: copyClearSession.c. Affiliates: menu_repaint() overlay branch,
 * va_queueMarkerTransaction().
 */
void menu_copyClearMenuChanged(void);
void menu_copyClearMenuClosed(void);
uint8_t menu_isStorageBusy(void);
/*
 * Load/Save is waiting on storage (S090 P5 F2).
 * What: nonzero while a Load/Save page is open or a Load/Save command is
 * active (its `...` may outlive the page). Why: the main loop's full-queue
 * window (main_serviceBackgroundLoadIdle()) then gives the busy facade
 * extra steps (LOADSAVE_IDLE_FS_BUDGET_US). AutoSave drains do not run on
 * those pages (S090 P2), so the window serves the user's own work.
 * Clients: main.c.
 */
uint8_t menu_loadSaveStorageWaiting(void);
/*
 * Background Bank load panel state (S082 P3).
 * menu_backgroundLoadReleasesPanel(): unlocked load and not on Load/Save.
 * menu_bankLoadFrozenPageActive(): unlocked load on the frozen Load:[Bank].
 * menu_viewedSceneLoadPending(): the viewed Scene is not yet loaded.
 * Accessors: copyClearSession.c, ledHandler.c, buttonHandler.c.
 */
uint8_t menu_backgroundLoadReleasesPanel(void);
uint8_t menu_bankLoadFrozenPageActive(void);
uint8_t menu_viewedSceneLoadPending(void);
/*
 * STEP front-page half navigation.
 *
 * Why: repeated VOICE presses in STEP mode should toggle between track settings
 * halves without buttonHandler editing menuIndex directly. Output: the visible
 * SEQ_PAGE subpage-0 half is selected and endless-pot mappings are refreshed.
 */
void menu_toggleStepTrackSettingsHalf(void);
void menu_showStepTrackSettingsFirstHalf(void);
void menu_showStepEditPage(void);
/*
 * Toggle the STEP edit page between the two step-special subpages (S079 P2).
 *
 * What: switches SEQ_PAGE between subpage 1 (vel/note/condition/timing) and
 * subpage 2 (roll/rhythm/fill), selects parameter 0, resets the automation
 * editor cursor, refreshes endless-pot snapshots, and repaints. Why:
 * re-pressing the already-selected step button must reach the roll settings
 * without the scroll gesture. Inputs: current SEQ subpage. Output: menuIndex
 * moves to the other step-special subpage. Affiliates:
 * buttonHandler_seqButtonPressed().
 */
void menu_toggleStepEditSubpage(void);
/*
 * STEP held-step track automation overlay (S078 P2 §B).
 *
 * What: enters the STEP-mode overlay that writes an automatable track timing
 * parameter (length, scale, shuffle) as step automation to every physically
 * held step. Why: STEP mode has no track-level parameter editor, so holding
 * steps and pressing a TRACK button opens the SEQ track-settings page with
 * automation-editing semantics instead of the normal retained-value editor.
 * Inputs: voiceNr is the pressed TRACK button (0..6). Outputs: the SEQ_PAGE
 * front page is shown for that track, the shared VOICE-overlay state is armed
 * for the STEP context, step LEDs are refreshed, and the frame is repainted;
 * held-step values are underlined on the value row, and automated
 * `len`/`scl`/`shf` names are underlined from the SEQ_PAGE Pattern search
 * (S078 P3), which also runs without the overlay. Lifetime: until all steps
 * are released, the page changes, or the mode changes. Caller:
 * handleVoiceButton() in buttonHandler.c when buttonHandler_seqHeldMask() is
 * nonzero. Affiliates: menu_seqCellToTrackTarget(),
 * sa_refreshAutomationLeds(), sa_applyTrackMarkers().
 */
void menu_enterStepTrackAutomationOverlay(uint8_t voiceNr);
void menu_resetActiveParameter(void);
uint8_t menu_getSubPage(void);
uint8_t menu_getMenuIndex(void);
void menu_restoreMenuIndex(uint8_t index);
/*
 * Repaint the PERF SELECT row from looper state (S080 A5, P2 Defect 4).
 *
 * Input: none. Output: the looper division's SELECT LED while the looper is
 * held or engaged, otherwise a dark SELECT row. Clients: menu_switchPage()
 * PERF block, the PERF sub-page step, buttonHandler looper release.
 * Affiliates: buttonHandler_loopSelectLed().
 */
void menu_syncPerfSelectLed(void);
/*
 * Parameter buffer resolution for voice morph mode.
 *
 * Inputs are canonical ParameterArray ids from menuPages. Outputs either the
 * currently visible value or a mutable edit pointer for that id. Clients:
 * repaint, encoder, and endless-pot edit code. Risk: callers must still route
 * commits through Menu/Preset helpers so active-kit edits and morph-endpoint
 * edits get the correct side effects.
 */
uint8_t menu_paramUsesMorphView(uint16_t paramNr);
uint8_t menu_getParameterDisplayValue(uint16_t paramNr);
uint8_t *menu_getParameterEditPtr(uint16_t paramNr);
void menu_parseKnobDelta(uint8_t knobNr, int8_t delta);
/*
 * MIDI write path (S083 Q1): a MIDI write commits exactly like a menu edit.
 *
 * menu_commitTargetEdit(): 9-bit target, 7-bit value, origin; returns 1 for
 * a valid target in the active Scene. It clamps, fans out through
 * bank_editTargetMask(), applies the R12/R13 actions, records in LATCH/
 * OVERDUB and requests the repaint. menu_commitGlobalMorphFromMidi(): CC1
 * on G (fan-out, never recorded, G-1). menu_notifyTargetChanged(): repaint
 * request for a target ID (visible-cell test).
 * Context: foreground only. Accessor: MidiControl.c. Affiliates:
 * menu_cellCommitValueEx(), liveRec_paramIn(), effects_setParameter().
 */
uint8_t menu_commitTargetEdit(uint16_t id, uint8_t value, uint8_t origin);
void menu_commitGlobalMorphFromMidi(uint8_t value);
void menu_notifyTargetChanged(uint16_t id);
/* S083 C5: Learn state changed; request a coalesced repaint (LRN/FUL). */
void menu_learnDisplayChanged(void);
void menu_serviceKnobRepaint(void);  /* call from main loop after RV1-4 read loop */
void menu_pollPresetStatus(void);   /* call from main loop — handles async SD completion */
/*
 * Enter Load:[Bank] for a MIDI-origin background Bank Load (S082 C10, D7).
 *
 * What: switches to LOAD_PAGE with SAVE_TYPE_BANK, selects the requested
 * slot, shows Replace with all 16 Scenes selected and the ellipsis busy
 * state, and closes latched menus the way MODE does.
 * Inputs: Bank slot. Outputs: the same UI state an accepted Bank OK leaves.
 * Accessors: preset_requestBackgroundBankLoad() (MIDI origin).
 * Affiliates: menu_beginLoadSaveCommand(), menu_chainMenuClose().
 */
/*
 * Enter Load:[Bank] for a MIDI-origin background Bank load (S082 P1 D7, D32).
 * Closes latched surfaces, ends copy/clear, enters Load:[Bank] at the slot,
 * command active; precondition menu_backgroundBankLoadUiIdle().
 */
void menu_backgroundBankLoadUiBegin(uint16_t slot);
/*
 * Abort an accepted background Bank Load UI command (S082 C7).
 *
 * What: runs the ordinary Load/Save command-finish cleanup only when a
 * command is active. Why: phase 4 can be refused after OK entered the busy
 * state, and no Preset completion would clear it.
 * Inputs: none. Outputs: normal cursor/input restored.
 * Accessors: preset_tickBackgroundBankLoad().
 * Affiliates: menu_finishLoadSaveCommand().
 */
void menu_backgroundBankLoadAbort(void);
/*
 * MIDI-origin Bank load UI hooks (S082 P1 D7, D29, D33).
 * menu_backgroundBankLoadUiIdle(): nonzero when a deferred MIDI request may
 * take the UI. menu_backgroundBankLoadUiPoll(): WAIT / READY (masks filled) /
 * REFUSED for the Load:[Bank] preview of slot.
 * menu_backgroundNamesChanged(): drop Menu name scratch keyed to Scene 17.
 * Accessors: preset_tickBackgroundBankLoad().
 */
#define MENU_BG_UI_WAIT     0u
#define MENU_BG_UI_READY    1u
#define MENU_BG_UI_REFUSED  2u
uint8_t menu_backgroundBankLoadUiIdle(void);
uint8_t menu_backgroundBankLoadUiPoll(uint16_t slot, uint16_t *act_mask,
                                      uint16_t *empty_mask);
void    menu_backgroundNamesChanged(void);
void menu_parseGlobalParam(uint16_t paramNr, uint8_t value);
void menu_sendAllParameters(void);
/*
 * Service foreground runtime display widgets.
 *
 * Inputs: current Menu/page state, playback state, and live runtime mirrors.
 * Output: bounded CPU/Pattern widgets plus playback-time Scene-target repaint
 * for PERF and VOICE/mix pages. All LCD work remains foreground-only; callers
 * should invoke this from the main-loop service cadence.
 */
void menu_serviceRuntimeWidgets(void);
uint8_t menu_getActivePage(void);
/* Use the accepted OK/OW busy window, not mere presence on the Load/Save page. */
uint8_t menu_isLoadSaveCommandActive(void);
/*
 * Deferred Kit/Instrument HCNAMES checkpoint bridge.
 *
 * What: exposes Menu's existing dirty-mask state to filesystem_tick() and
 * lets that scheduler start the existing atomic HCNAMES writer after page
 * exit. Why: page repaint/exit must not wait for HCNAMES persistence, while
 * the dirty mask must remain owned by Menu until a successful completion. The
 * deferred write is a background operation: it holds the filesystem (as
 * AutoSave does) but must not raise menu_storageBusy, so mode buttons,
 * encoder, pots, runtime widgets, and copy/clear stay responsive for the ~3 s
 * write (S077_P3_BLANK_MENU_AFTER_SCN_LOAD.md §3). Inputs: no new storage; the
 * implementation reads Menu's resident-name session state. Outputs: a
 * read-only dirty query and one deferred flush request. Affiliates:
 * filesystem_tick(), menu.c's resident-name helpers, and
 * menu_residentNameDeferredFlushComplete().
 */
uint8_t menu_hasResidentNameDirtyMask(void);
void menu_triggerDeferredHcnamesFlush(void);
uint8_t menu_areMuteLedsShown(void);
uint8_t menu_getActiveVoice(void);
void menu_setActiveVoice(uint8_t voiceNr);
void menu_sendAllGlobals(void);
/* S106 P7: does Generator sub-page 0/1 show a cell? (S106 P8: the ato
 * routes - the scroll chain and the TRACK re-press - not SELECT, Q3.) */
uint8_t menu_genSubPageVisible(uint8_t subPage);
/*
 * Generator mode's SEQ/TRACK surface (S106 P8, Q3; menu.c "Generator page
 * cells"). menu_genHeldStepsAllowed(): the page is shown and the active
 * track's type in the viewed Scene is not off (held steps edit fields).
 * menu_genSeqRowShowsOutput(): the SEQ row shows the track's output (a
 * non-off type, no steps held) rather than STEP's Pattern view.
 * menu_genCycleScreens(): a TRACK re-press - first half, second half, ato.
 */
uint8_t menu_genHeldStepsAllowed(void);
uint8_t menu_genSeqRowShowsOutput(uint8_t track);
void menu_genCycleScreens(void);

void numtostrpu(char *buf, uint8_t num, char pad);
void numtostrps(char *buf, int8_t num);
void numtostru(char *buf, uint8_t num);

/* Direct page name access for load page kit browser */
void menu_setShownPattern(uint8_t patternNr);
/*
 * menu_setPlayedPattern — side-effect-free alignment of the played-Pattern
 * UI mirror used by the chase renderer. See menu.c for full contract.
 *
 * Input: patternNr is the Scene/Pattern slot. Output: menu_playedPattern
 * is set to the validated value. No LED, MIDI, follow, or repaint work.
 *
 * Callers: filesystem.c Scene/Bank realignment sites.
 * Affiliates: menu_setShownPattern(), led_notifyPatternChanged(),
 * led_updateCurrentStep(), seq_alignActivePatternToScene().
 */
void menu_setPlayedPattern(uint8_t patternNr);
uint8_t menu_getViewedPattern(void);
void sendDisplayBuffer(void);

#endif /* __LCD_MENU_MANAGER__ */
