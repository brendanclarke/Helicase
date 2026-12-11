/*
 * MenuText.h — LXR-02 menu label strings.
 * Ported from original LXR AVR MenuText.h by Julian Schmidt.
 * PROGMEM removed — plain const arrays, Cortex-M7 accesses flash directly.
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

#ifndef MENUTEXT_H_
#define MENUTEXT_H_

#include <stdint.h>

/* DTYPE_MENU stores its menu table id in the high nibble of one byte. Id 0 is
** valid and is reserved here for track scale so the new 21-entry scale menu can
** use the normal menu dtype path without widening the packed dtype table. */
#define MENU_TRACK_SCALE    0
#define MENU_FILTER         1
#define MENU_WAVEFORM       2
#define MENU_AUDIO_OUT      3
/* S087 B: osc1_type table. Id 4 was unused; DTYPE_MENU keeps typ out of
** S081 ramps (seq_rampDtypeOk() ramps numeric dtypes only) and avoids a new
** dtype, which would wrap the 4-bit dtype field (S087 P0 §12.5). */
#define MENU_OSC_TYPE       4
#define MENU_SYNC_RATES     5
#define MENU_LFO_WAVES      6
#define MENU_RETRIGGER      7
#define MENU_NEXT_PATTERN   8
#define MENU_SEQ_QUANT      9
#define MENU_TRANS          10
#define MENU_MIDI           11
#define MENU_MIDI_ROUTING   12
#define MENU_MIDI_FILTERING 13
#define MENU_PPQ            14
#define MENU_EXT_SYNC       15
static const char menuText_ok[]    = "ok ";
static const char menuText_off[]   = "off";
static const char menuText_on[]    = "on ";
static const char menuText_dash[]  = "---";
static const char menuText_blank[] = "   ";
static const char menuText_any[]   = "any";
static const char menuText_glb[]   = "glb";

/* Each table: [0]=count, [1..n]=entries, 3+1 chars each */
static const char ppqNames[][4] = {
    {5}, {"1"}, {"4"}, {"8"}, {"16"}, {"32"},
};
static const char midiModes[][4] = {
    {2}, {"trg"}, {"nte"},
};
/*
 * Quantisation display names with trk option (S081 §5.6, R16).
 *
 * What: 6 entries. Adds "trk" after "64". Why: R16 adds track-grid
 * quantisation for recording and looper per-track loop starts. Inputs:
 * quantisation index 0..5. Affiliates: seq_quantisation, QUANT_TRACK enum,
 * seq_setQuantisation clamp, seq_loopEventAnchor.
 */
static const char quantisationNames[][4] = {
    {6}, {"off"}, {"8"}, {"16"}, {"32"}, {"64"}, {"trk"},
};
/*
 * Transient list names (S087 P3; S101).
 *
 * S101: only the two generator modes are named here. The twelve built-in
 * clicks (Clk Ck2 Tik Kik Rim Drp Hat Clp Kk2 Snr Tom Sp2) left the firmware
 * and are card samples (samples/LXRClk.wav .. LXRSp2.wav), listed with the
 * other installed one-shots as sNN from value 2 (TRANSIENT_USER_FIRST).
 */
static const char transientNames[][4] = {
    {2},
    {"Snp"},{"Ofs"},
};
static const char nextPatternNames[][4] = {
    {23},
    /*
     * Retired Pattern-next labels.
     *
     * The Pattern Settings page no longer exposes next/repeat controls, and the
     * sequencer ignores Pattern-only switches. Keep the table only so any stale
     * DTYPE_MENU reference has bounded display strings until Phase 4 rebuilds
     * Pattern storage/menu ownership.
     */
    {"p1"},{"p2"},{"p3"},{"p4"},{"p5"},{"p6"},{"p7"},{"p8"},
    {"p9"},{"p10"},{"p11"},{"p12"},{"p13"},{"p14"},{"p15"},{"p16"},
    {"r2"},{"r3"},{"r4"},{"r5"},{"r6"},{"r7"},{"r8"},
};
/*
 * LFO retrigger selector names (S076 P2).
 *
 * The leading byte is the selectable-entry count. Index 7 is the new "scn"
 * option (LFO_RETRIGGER_SCENE): a Scene change resets this LFO's phase to its
 * scaled offset, while every voice value keeps the existing voice retrigger
 * behaviour. Values 0..6 are unchanged.
 */
static const char retriggerNames[][4] = {
    {8}, {"off"},{"v1"},{"v2"},{"v3"},{"v4"},{"v5"},{"v6"},{"scn"},
};
/*
 * LFO wave names (S104 P1: 16; the value is the stored lfo_wave byte).
 * 0..7 the looping waves, 8..15 their one-shot forms `si1 .. xd1` (lfo.h
 * LFO_OS_*). The count is the row's menu clamp (menu.c MENU_LFO_WAVES).
 */
static const char lfoWaveNames[][4] = {
    {16}, {"sin"},{"tri"},{"sup"},{"sdn"},{"sqr"},{"rnd"},{"xup"},{"xdn"},
    {"si1"},{"tr1"},{"su1"},{"sd1"},{"sq1"},{"rn1"},{"xu1"},{"xd1"},
};
/* Three-character display names for the shared LFO polarity selector.
** Clients: descriptor ROW("lfo_polarity", ..., DTYPE_LFO_POLARITY), compact
** value formatting, and single-parameter edit formatting. Outputs: "neg",
** "pos", and "bi " while the stored numeric value remains aligned with
** mod_node_polarity_t: 0 negative, 1 positive, 2 bipolar. */
static const char lfoPolarityNames[][4] = {
    {3}, {"neg"},{"pos"},{"bi"},
};
/*
 * Drum osc2 mod mode names (S085 P1).
 *
 * What:       [0] = count (4), then "fm ", "mix", "snc", "rng" in stored
 *             order (DrumVoice.h DRUM_MOD_FM .. DRUM_MOD_RNG).
 * Why:        DTYPE_MIX_FM grew from two values to four. One table replaces
 *             the two literals menuText_fm / menuText_mix, so the names,
 *             clamp and automation maximum share one count.
 * Accessors:  menu.c menu_getMixFmName(), menu_clampCellValue(),
 *             menu_automationValueMax().
 * Affiliates: DrumParameters.c osc2_mod_type; DrumVoice.h DRUM_MOD_COUNT.
 */
static const char mixFmNames[][4] = {
    {4}, {"fm "},{"mix"},{"snc"},{"rng"},
};
/* rollRateNames / MENU_ROLL_RATES retired in place (S081 A3-5, Q14). */
static const char syncRateNames[][4] = {
    {12},
    {"off"},{"4/1"},{"2/1"},{"1/1"},{"1/2"},{"1/3"},
    {"1/4"},{"1/6"},{"1/8"},{"12"},{"16"},{"32"},
};
static const char extSyncNames[][4] = {
    {5}, {"off"}, {"usb"}, {"din"}, {"pls"}, {"aut"},
};
/*
 * Per-track play-mode names (S078 §4.2).
 *
 * The leading byte is the selectable-entry count; entries follow in the stored
 * play-mode order fwd/rev/pip/rnd/onc/1fr. Clients: the STEP track-settings
 * `run` cell and the menu.c run-mode formatter (menu_getPlayModeName).
 */
static const char trackPlayModeNames[][4] = {
    {6}, {"fwd"},{"rev"},{"pip"},{"rnd"},{"onc"},{"1fr"},
};
/* The built-in waves SINE..NOISE (Oscillator.h); the count must equal
** OSC_SAMPLE_START (asserted in menu.c). User samples follow as sNN.
** S093 P3 removed Re3/Sw3; S094 P1 S2 removes Cym (the card sample
** 02_crash.wav replaces it). */
static const char waveformNames[][4] = {
    {5}, {"Sin"},{"Tri"},{"Saw"},{"Rec"},{"Noi"},
};
/*
 * osc1_type names (S087 stage B; S094 P1 S3 pwm).
 *
 * What:       [0] = count (OSC_TYPE_COUNT), then wav smp slp wtb pwm.
 * Why:        the typ cell, its automation display and the single-parameter
 *             view share one table; all five values are selectable after
 *             S094 P1.
 * Accessors:  getMaxEntriesForMenu(), getMenuItemNameForValue(),
 *             menu_automationValueMax() (menu.c).
 * Affiliates: OSC_TYPE_* (Oscillator.h); MENU_OSC_TYPE.
 */
static const char oscTypeNames[][4] = {
    {5}, {"wav"},{"smp"},{"slp"},{"wtb"},{"pwm"},
};
/*
 * DTYPE_ON_OFF high-nibble sub-type tag (S088 P0 §2.1 D12).
 *
 * What:       ONOFF_TAG_OSC_RUN = 1u. The descriptor dtype byte stores
 *             DTYPE_ON_OFF | (ONOFF_TAG_OSC_RUN << 4) = 0x16 so that menu.c
 *             can tell a run-mode cell from an ordinary on/off cell. The low
 *             nibble (& 0x0f) is 6 = DTYPE_ON_OFF; the high nibble (>> 4)
 *             is 1.
 * Why:        all 16 DTYPE_MENU ids and all 16 dtype enum values are taken
 *             (S078 binding mandate). The high nibble of DTYPE_ON_OFF was
 *             unused: every existing >> 4 read of the dtype byte sits inside
 *             a DTYPE_MENU case (verified S088 P0 §2.1).
 * Inputs:     the four engine *Parameters.c osc1_run descriptor rows.
 * Outputs:    read by the six DTYPE_ON_OFF switch sites in menu.c.
 * Accessors:  ROW_SELECT_ONOFF_SPECIAL (each *Parameters.c).
 * Affiliates: oscRunNames below; S088_P0_OSC_RUN_MODES.md §2.1.
 */
#define ONOFF_TAG_OSC_RUN   1u
/*
 * Oscillator run-mode names (S088 P0 §2.1).
 *
 * What:       [0] = count (3), then rst, fre, itp. Same shape as mixFmNames:
 *             a leading count byte and 3+1 character entries.
 * Why:        the six tagged DTYPE_ON_OFF sites in menu.c use this table for
 *             display and clamping; the step-automation display and the
 *             single-parameter view read it too.
 * Accessors:  menu.c menu_formatCellValue3(), menu_repaintGeneric(),
 *             menu_clampCellValue(), menu_automationValueMax(),
 *             menu_formatAutomationValue3() and the step-automation edit
 *             display.
 * Affiliates: ONOFF_TAG_OSC_RUN above; the osc1_run descriptor rows;
 *             OSC_RUN_COUNT (Oscillator.h) is the same 3.
 */
static const char oscRunNames[][4] = {
    {3}, {"rst"},{"fre"},{"itp"},
};
/*
 * DTYPE_ON_OFF tag for the voice chain selector (S089 P2).
 *
 * What:       ONOFF_TAG_VOICE_CHAIN = 2u: the voice_chain rows' dtype byte is
 *             DTYPE_ON_OFF | (2 << 4) = 0x26. Tag 1 stays osc1_run.
 * Why:        S088 D12 reserved further tags as 2, 3, ... for tagged on/off
 *             selectors; menu.c resolves the name table per tag through
 *             menu_onoffTagNames().
 * Accessors:  ROW_SELECT_ONOFF_SPECIAL (the four voice_chain rows).
 * Affiliates: voiceChainNames below; ONOFF_TAG_OSC_RUN above.
 */
#define ONOFF_TAG_VOICE_CHAIN   2u
/*
 * Voice chain names (S089 P2).
 *
 * What:       [0] = count (2), then T+D, WFd. Same shape as oscRunNames.
 * Why:        display, clamp and automation max of the chn cell; the count
 *             must equal VOICE_CHAIN_COUNT (asserted in menu.c).
 * Accessors:  menu_onoffTagNames() (menu.c).
 * Affiliates: VOICE_CHAIN_* (voiceFold.h).
 */
/* S101 P3: Spc, the spatializer chain (voiceSpace.h). */
static const char voiceChainNames[][4] = {
    {3}, {"T+D"},{"WFd"},{"Spc"},
};
/*
 * DTYPE_ON_OFF tag for the Alkaline type selector (S093 P8).
 *
 * What:       ONOFF_TAG_ALK_TYPE = 3u: the Alkaline osc1_type row's dtype
 *             byte is DTYPE_ON_OFF | (3 << 4) = 0x36. Tags 1 (osc1_run) and 2
 *             (voice_chain) stay. Tag 3 named the S093 P4 alk_wave row, which
 *             S093 P8 replaced by an osc1_wave MENU_WAVEFORM row; no row
 *             carries the old meaning.
 * Why:        S088 D12 reserved the high nibble of DTYPE_ON_OFF for tagged
 *             selectors (every DTYPE_MENU id and dtype value is taken, S078);
 *             menu.c resolves the name table per tag in menu_onoffTagNames().
 * Accessors:  ROW_SELECT_ONOFF_SPECIAL (AlkalineParameters.c, osc1_type).
 * Affiliates: alkTypeNames below; ALK_TYP_* (AlkalineVoice.h).
 */
#define ONOFF_TAG_ALK_TYPE      3u
/*
 * Alkaline type names (S093 P8; S094 P1 S5 pwm).
 *
 * What:       [0] = count (3), then wav, wtb, pwm: the Alkaline typ byte
 *             0..2 (ALK_TYP_WAV / ALK_TYP_WTB / ALK_TYP_PWM).
 * Why:        display, clamp and automation range of the typ cell come from
 *             this count (the six tagged sites in menu.c). The count must
 *             equal ALK_TYP_COUNT (asserted in menu.c).
 * Accessors:  menu_onoffTagNames() (menu.c).
 */
static const char alkTypeNames[][4] = {
    {3}, {"wav"},{"wtb"},{"pwm"},
};
/*
 * Alkaline waveform names (S093 P4; S093 P8: the osc1_wave cell under typ
 * wav; S094 P4: Tri, under wav and pwm).
 *
 * What:       [0] = count (3), then Saw, Sqr, Tri: ALK_WAVE_SAW 0,
 *             ALK_WAVE_SQUARE 1, ALK_WAVE_TRI 2, the list under typ wav.
 * Why:        an Alkaline slot's wave list; menu_formatWaveCell() names it
 *             and instrumentManager_waveDomainMax() limits the range to it.
 *             The count must equal ALK_WAVE_COUNT (asserted in menu.c).
 * Accessors:  menu_formatWaveCell() (menu.c).
 */
static const char alkWaveNames[][4] = {
    {3}, {"Saw"},{"Sqr"},{"Tri"},
};
/*
 * Alkaline pwm waveform names (S099 P1).
 *
 * What:       [0] = count (4), then Saw, Sqr, Tri, R-S: ALK_WAVE_SAW 0 ..
 *             ALK_WAVE_RS 3 under typ pwm (S099 P2: REx dropped).
 * Why:        under pwm the list has the two chopped waves as well (D-1: pwm
 *             only); menu_formatWaveCell() names it and
 *             instrumentManager_waveDomainMax() limits the range to it. The
 *             count must equal ALK_PWM_WAVE_COUNT (asserted in menu.c).
 * Accessors:  menu_formatWaveCell() (menu.c).
 */
static const char alkPwmWaveNames[][4] = {
    {4}, {"Saw"},{"Sqr"},{"Tri"},{"R-S"},
};
/*
 * DTYPE_ON_OFF tags for the Colloid's selectors (S095 P2; S095 P3 F9).
 *
 * What:       ONOFF_TAG_COL_ROUTE 5 (rte, colRouteNames),
 *             ONOFF_TAG_COL_FILT_TYPE 6 (typ, colFiltTypeNames),
 *             ONOFF_TAG_COL_TYPE 8 (the Colloid's osc1_type, colTypeNames).
 *             The rows' dtype byte is DTYPE_ON_OFF | (tag << 4). Tags 1-3
 *             stay (osc1_run, voice_chain, the Alkaline typ), tag 7 is the
 *             Tetrakt's layers, 9 the effect type, 4, 10 and 11 the Katran's
 *             (S103 P1; 11 S109); 12-15 are free (S095 P3 removed P2's int (4) and
 *             pmd (7) lists; 5 was fmd's and now names the route; 8 was free
 *             until S096 P3).
 * Why:        every DTYPE_MENU id is taken (S078); menu.c resolves the name
 *             table per tag in menu_onoffTagNames(), so display, clamp,
 *             automation range and the step-edit line follow the count.
 * Accessors:  ColloidParameters.c (ROW_SELECT_ONOFF rows); menu.c
 *             menu_onoffTagNames().
 * Affiliates: COL_RTE_COUNT, COL_FT_COUNT (ColloidVoice.h): the counts are
 *             asserted in menu.c.
 */
#define ONOFF_TAG_COL_ROUTE        5u
#define ONOFF_TAG_COL_FILT_TYPE    6u
#define ONOFF_TAG_COL_TYPE         8u
/*
 * The Tetrakt's layer switch (S096 P1, plan §4.3).
 *
 * What:       ONOFF_TAG_TKT_LAYERS 7 (lon, tktLayerNames). The row's dtype
 *             byte is DTYPE_ON_OFF | (7 << 4). Tag 7 was free (MenuText.h
 *             l. 275-277: 4, 7 and 8-15).
 * Why:        the 4-bit mask is one selector with 16 named stops, so every
 *             3-character view (step automation, lane search, MIDI Learn,
 *             the clamp, the automation range) follows menu_onoffTagNames()
 *             with no new code; the VOICE page shows it as four bit cells
 *             (SD1).
 * Accessors:  TetraktParameters.c (the lon row); menu.c menu_onoffTagNames().
 * Affiliates: TKT_LAYER_MASK_COUNT (TetraktVoice.h): asserted in menu.c.
 */
#define ONOFF_TAG_TKT_LAYERS       7u
/*
 * Colloid name tables (S095 P2; S095 P3). [0] = count, then 3-character
 * names (menu.c copies exactly 3 characters, so shorter names are
 * space-padded).
 *
 * colRouteNames      rte (S095 P3 F9): str (stereo: the right filter is the
 *                    left's type plus the offsets), then the type of the
 *                    second filter of a mono series route: LP BP HP Nch Pek
 *                    (COL_RTE_STR, 1 + COL_FT_*).
 * colFiltTypeNames   typ: LP BP HP Nch Pek UBP off (COL_FT_*; UBP and off
 *                    appended in S096 P2 F3). colRouteNames: str, then the
 *                    same seven as the mono route's second filter.
 * colWaveNames       the osc1_wave cell under typ wav: Saw Rec Tri Sin
 *                    (COL_WAVE_*); under pwm the cell takes the Colloid's
 *                    own pwm list (colPwmWaveNames, S099 P1).
 */
static const char colRouteNames[][4] = {
    {8}, {"str"},{"LP "},{"BP "},{"HP "},{"Nch"},{"Pek"},{"UBP"},{"off"},
};
static const char colFiltTypeNames[][4] = {
    {7}, {"LP "},{"BP "},{"HP "},{"Nch"},{"Pek"},{"UBP"},{"off"},
};
static const char colWaveNames[][4] = {
    {4}, {"Saw"},{"Rec"},{"Tri"},{"Sin"},
};
/*
 * The Colloid's pwm wave names (S099 P1).
 *
 * What:       [0] = count (4), then Tri, Saw, Rec (the platform's pwm list
 *             and order), R-S (the chopped saw): COL_PWM_TRI .. COL_PWM_RS
 *             (S099 P1 §15.10: Sin dropped, the values collapsed down; S099
 *             P2: REx dropped).
 * Why:        the shared pwm branch of menu_formatWaveCell() names the drum
 *             engines' three from waveformNames, which ends at Noi; the
 *             Colloid's extra wave needs its own list. The count must
 *             equal COL_PWM_WAVE_COUNT (asserted in menu.c).
 * Accessors:  menu_formatWaveCell() (menu.c).
 */
static const char colPwmWaveNames[][4] = {
    {4}, {"Tri"},{"Saw"},{"Rec"},{"R-S"},
};
/*
 * The Colloid's typ selector (S096 P3 C2c, plan §3.5).
 *
 * What:       ONOFF_TAG_COL_TYPE 8 (the first of the free 8..15, MenuText.h
 *             l. 275-277); colTypeNames [0] = count (4), then wav, wtb, pwm,
 *             wts: the Colloid typ byte 0..3 (COL_TYP_*). wts is the
 *             wavetable scan: the frame follows pos every block and is always
 *             interpolated between the two neighbouring frames.
 * Why:        the Colloid no longer shares the Alkaline's typ list
 *             (ONOFF_TAG_ALK_TYPE keeps wav wtb pwm, ALK_TYP_COUNT 3).
 * Accessors:  ColloidParameters.c (osc1_type row); menu.c
 *             menu_onoffTagNames().
 * Affiliates: COL_TYP_COUNT (ColloidVoice.h), asserted in menu.c.
 */
static const char colTypeNames[][4] = {
    {4}, {"wav"},{"wtb"},{"pwm"},{"wts"},
};
/*
 * The Tetrakt's layer-switch names (S096 P1, plan §4.3). [0] = count, then
 * the 16 masks in value order (bit 0 = A .. bit 3 = D): the letters of the
 * layers that a trigger restarts; "---" none, "all" every layer. Every name
 * fits the 3-character cell (the P4 `hed` precedent).
 */
static const char tktLayerNames[][4] = {
    {16}, {"---"},{"A  "},{"B  "},{"AB "},{"C  "},{"AC "},{"BC "},{"ABC"},
          {"D  "},{"AD "},{"BD "},{"ABD"},{"CD "},{"ACD"},{"BCD"},{"all"},
};
/*
 * The DTYPE_ON_OFF tag of the Advanced types' effect (S099 P1; S099 P2: tag 9
 * is the fx row's; tag 10, the chorus's csr, was removed with the row).
 *
 * What:       ONOFF_TAG_FX_TYPE 9 (fx, fxTypeNames). The row's dtype byte is
 *             DTYPE_ON_OFF | (tag << 4). Tags 1-3, 5-8 stay; 9 is this row,
 *             4, 10 and 11 are the Katran's (S103 P1; 11, the polarity, S109);
 *             12-15 are free.
 * Why:        every DTYPE_MENU id is taken (S078); menu_onoffTagNames()
 *             resolves the table per tag, so display, clamp, automation range
 *             and the step-edit line follow the count.
 * Accessors:  ColloidParameters.c, AlkalineParameters.c (the fx rows);
 *             menu.c menu_onoffTagNames().
 * Affiliates: ADV_FX_COUNT (InstrumentManager.h): asserted in menu.c.
 */
#define ONOFF_TAG_FX_TYPE          9u
/*
 * The effect and chorus name tables (S099 P1; S099 P2). [0] = count, then
 * 3-character names.
 * fxTypeNames  fx: off, chr (the BBD chorus), phs cmb oct (S109 P2) and the
 *               Drum's folds Tri .. Fd2 (S109 P3, the foldTypeNames order;
 *               AdvFx.c); ADV_FX_* (S099 P2: was the chorus's cho list, off
 *               I II 1+2 var dbl; the Juno modes, var and dbl are now the
 *               chorus's dpt values, fxDepthNames).
 * fxDepthNames dpt 0..2 under chr: I, II, 1+2 (BBD_DPT_I .. BBD_DPT_I_II);
 *               3..127 display the number.
 */
static const char fxTypeNames[][4] = {
    {13}, {"off"},{"chr"},{"phs"},{"cmb"},{"oct"},
          {"Tri"},{"TrD"},{"Sin"},{"SnD"},{"Asn"},{"Chb"},{"TrI"},{"Fd2"},
};
static const char fxDepthNames[][4] = {
    {3}, {"I  "},{"II "},{"1+2"},
};

/*
 * The Katran's selectors (S103 P1; S105 P1: A8, A6).
 *
 * What:       ONOFF_TAG_KAT_OSC_TYPE 4 (katOscTypeNames: wav wtb pwm buf):
 *             the type of each Katran oscillator, osc1_type (Osc 1) and
 *             kat_b_type (Osc 2). wav / wtb / pwm are the table forms in
 *             alkTypeNames' order; buf reads the DTCM FxBuffer arena as a
 *             1,024-sample window (KAT_TYPE_*, KatranVoice.h).
 *             ONOFF_TAG_KAT_RING_MODE 10 (katRingModeNames: rng fmA fmB fAB
 *             srA srB sAB): kat_ring_mode, whether Osc 2 rings a core's
 *             output, phase-modulates its loop or (S109) clocks a hold on its
 *             delay read, per core (KAT_RM_*).
 *             ONOFF_TAG_KAT_POLARITY 11 (S109; katPolarityNames: + -):
 *             kat_polarity, the loops' sign (KAT_POL_*). The first of the
 *             free tags 11..15.
 *             The rows' dtype byte is DTYPE_ON_OFF | (tag << 4).
 * Why:        S105 P1 A8 replaced the src selector (tag 4, off/A/B/AB: an
 *             override of the shared typ) with a type per oscillator, and A4
 *             removed the loop filter's typ (tag 10). Both tags are reused
 *             rather than taking new ones; menu_onoffTagNames() resolves the
 *             list per tag, so display, clamp, automation range and the
 *             step-edit line follow the counts. Osc 1's typ leaves
 *             ONOFF_TAG_ALK_TYPE (three values) for the four-value list.
 * Accessors:  KatranParameters.c; menu.c menu_onoffTagNames().
 * Affiliates: KAT_TYPE_COUNT, KAT_RM_COUNT (KatranVoice.h): asserted in menu.c.
 */
#define ONOFF_TAG_KAT_OSC_TYPE     4u
#define ONOFF_TAG_KAT_RING_MODE    10u
#define ONOFF_TAG_KAT_POLARITY     11u
static const char katOscTypeNames[][4] = {
    {4}, {"wav"},{"wtb"},{"pwm"},{"buf"},
};
static const char katRingModeNames[][4] = {
    {7}, {"rng"},{"fmA"},{"fmB"},{"fAB"},{"srA"},{"srB"},{"sAB"},
};
static const char katPolarityNames[][4] = {
    {2}, {" + "},{" - "},
};
/*
 * Wavefolder type names: the wav cell under WFd (S089 P2).
 *
 * What:       foldTypeNames: [0] = count (8), then the 3-character codes;
 *             foldTypeLongNames: the same order, 8 characters for the
 *             single-parameter view (left field).
 * Why:        under WFd the transient_wave byte is a fold type
 *             (VOICE_FOLD_*); the counts must equal VOICE_FOLD_COUNT
 *             (asserted in menu.c).
 * Accessors:  menu_cellIsFoldWave() users in menu.c.
 * Affiliates: VOICE_FOLD_* (voiceFold.h).
 */
static const char foldTypeNames[][4] = {
    {8}, {"Tri"},{"TrD"},{"Sin"},{"SnD"},{"Asn"},{"Chb"},{"TrI"},{"Fd2"},
};
static const char foldTypeLongNames[][9] = {
    {8}, {"TriFold "},{"TriDecay"},{"SinFold "},{"SinDecay"},
         {"AsymFold"},{"Chebyshv"},{"IntFold "},{"Fold2x  "},
};
static const char outputNames[][7] = {
    {6}, {"St1"},{"St2"},{"L1"},{"R1"},{"L2"},{"R2"},
};
static const char filterTypes[][4] = {
    {8}, {"LP"},{"HP"},{"BP"},{"UBP"},{"Nch"},{"Pek"},{"LP2"},{"off"},
};
/*
 * MRT routing names (S083 F22, MIDI_SPEC 3.3).
 * Order matches midiDefs_routeMask(): off UtD DtD DtU bth DtA AtD all.
 * Stored values change meaning (no migration, standing rule).
 */
static const char midiRoutingNames[][6] = {
    {8}, {"off"},{"UtD"},{"DtD"},{"DtU"},{"bth"},{"DtA"},{"AtD"},{"all"},
};
static const char midiFilterNames[][4] = {
    {16},
    {"off"},{"N"},{"R"},{"RN"},{"C"},{"CN"},{"CR"},{"CRN"},
    {"P"},{"PN"},{"PR"},{"PRN"},{"PC"},{"PCN"},{"PCR"},{"all"},
};
/*
 * Short, category and long name pools (S097 P1 item 2).
 *
 * What: the three label pools are defined once in MenuLabels.c and indexed by
 * enum shortNamesEnum / catNamesEnum / longNamesEnum (menu.h): by valueNames
 * for static cells, and by ParamDescriptor.short_id / cat_id / long_id for
 * instrument and effect rows. Why: one copy of each label, and 1-byte
 * descriptor fields instead of three pointers (row 28 -> 20 B).
 * Accessors: menuLabel_short(), menuLabel_cat(), menuLabel_long().
 */
extern const char shortNames[][4];
extern const char catNames[][9];
extern const char longNames[][10];

static inline const char *menuLabel_short(uint8_t id) { return shortNames[id]; }
static inline const char *menuLabel_cat(uint8_t id)   { return catNames[id]; }
static inline const char *menuLabel_long(uint8_t id)  { return longNames[id]; }

/*
 * Trigger condition display names (S079 §3; fix 3 extends to track 7;
 * S080 B1 adds the loop-active pair; S104 P1 adds `!1-`).
 *
 * What: the 3-character label of every step trigger condition, indexed
 * directly by the stored condition value (menu_getConditionName() reads
 * conditionNames[value + 1]), so the table must stay in numeric order.
 * S104 P1 inserts `!1-` at value 21, right after `1:-` (20): `1:-` plays a
 * step only on the track's first pass since its Scene (or the transport)
 * started it, and `!1-` plays it on every pass except that first one. Both
 * read the per-track repeat counter (seq_trackRepeatCount[]).
 * Every later condition moves up by one: fil/!fl 22/23, lop/!lp 24/25,
 * lst/!ls 26/27, 1mu..7mu 28..34, !1m..!7m 35..41. The mute group stays
 * in the dispatch's order (seq_conditionEval(): voice (cond - 28) % 7,
 * muted when cond <= 34).
 * No migration (user, S104 P1): a Pattern stored before S104 that used
 * values 21..40 now plays the condition one place earlier in this list.
 *
 * [0] = count 42; [1..42] = condition values 0..41.
 */
static const char conditionNames[][4] = {
    {42},
    {"  -"},{"r10"},{"r20"},{"r30"},{"r40"},{"r50"},{"r60"},{"r70"},
    {"r80"},{"r90"},{"r95"},
    {"1:2"},{"2:2"},{"1:3"},{"2:3"},{"3:3"},{"1:4"},{"2:4"},{"3:4"},
    {"4:4"},{"1:-"},{"!1-"},
    {"fil"},{"!fl"},{"lop"},{"!lp"},{"lst"},{"!ls"},
    {"1mu"},{"2mu"},{"3mu"},{"4mu"},{"5mu"},{"6mu"},{"7mu"},
    {"!1m"},{"!2m"},{"!3m"},{"!4m"},{"!5m"},{"!6m"},{"!7m"},
};

/*
 * Step-roll display names: the rlt special (S081 R17; S106 P4).
 *
 * What: 14 entries plus the count byte: off, the nine rates (S081: " 48"
 * dropped, "64t" and "128" added), then the S106 P4 values sus, leg, s-l, rel
 * (SEQ_ROLL_SUS .. SEQ_ROLL_REL, sequencer.h). Why: the index is the stored
 * rlt byte; the order follows the user's listing (S106 P4 Q1). Settable on
 * every track; only a Colloid acts on the four new values. Inputs: rlt 0..13.
 * Affiliates: seq_rollPpq, menu_getRollRateName (and the count assert beside
 * it), the STEP rlt clamp, perfBtnTypeNames (overlay roll types 6..14 =
 * indices 1..9 only; the overlay list has no sus/leg/s-l/rel).
 */
static const char stepRollRateNames[][4] = {
    {14},
    {"off"},{"1/8"},{"8tr"},{" 16"},{"16t"},{" 32"},{"32t"},{" 64"},{"64t"},{"128"},
    {"sus"},{"leg"},{"s-l"},{"rel"},
};

/*
 * PERF BAR overlay trigger-type names (S080 E4; S084 P3 one roll list).
 *
 * [0] = count 15; [1..15] = stored value 0..14. 0..3 single velocities
 * (vmx v10 v64 v32), 4..5 flams (flm fls), 6..14 held rolls with exactly
 * the STEP roll labels and rates: value v is step-roll index v - 5 (1/8,
 * 8tr, 16, 16t, 32, 32t, 64, 64t, 128). Why: PERF offered only six of the
 * nine step rates under different names (S084 P0 F1); one list makes every
 * step roll playable live and keeps one vocabulary (Q1). Stored values
 * 6..11 changed meaning; no migration (user Q2, 2026-10-24). Rendered by
 * the static-param special case in menu.c (all DTYPE_MENU ids are taken),
 * which reads the count from [0][0]. Affiliates: PAR_PERF_BTN_LT/RT,
 * stepRollRateNames, seq_rollPpq(), buttonHandler_overlayStart()
 * (BH_OVERLAY_TYPE_* layout), menu_clampCellValue().
 */
static const char perfBtnTypeNames[][4] = {
    {15},
    {"vmx"},{"v10"},{"v64"},{"v32"},{"flm"},{"fls"},
    {"1/8"},{"8tr"},{" 16"},{"16t"},{" 32"},{"32t"},{" 64"},{"64t"},{"128"},
};

/*
 * S080 F4: direct scene-change division names (scd).
 * [0]=count; [1..10] = stored value 0..9: instant, 1/8, 1/4, 1/2, 1-bar,
 * 2/3/4-bar, end-of-shortest-track, end-of-longest-track. Since S080 P2 the
 * queued division (qcd) has its own longer list, sceneQueueDivNames below.
 */
static const char sceneChangeDivNames[][4] = {
    {10},
    {"ins"},{"1/8"},{"1/4"},{"1/2"},{"1b"},
    {"2b"},{"3b"},{"4b"},{"ens"},{"enl"},
};

/*
 * S080 P2: queued scene-change division names (qcd, QueDiv).
 *
 * What: [0]=count; [1..18] = stored qcd value 0..17: instant, 1/8, 1/4, 1/2,
 * then 1..9, 12, 15 and 16 bars, then end-of-shortest-track and
 * end-of-longest-track. Why: a queued change is pre-programmed during a
 * performance and often lands at a phrase boundary, so qcd offers the longer
 * bar counts (5b..9b, 12b, 15b, 16b, user request) that a direct change does
 * not need. Rendered by the S080 static-param resolver because every
 * DTYPE_MENU id is taken. Affiliates: PAR_SCENE_QUEUE_DIV,
 * seq_queueChangeDivUnits() (sequencer.c, must keep the same order),
 * menu_clampCellValue() (clamp 0..17), filesystem_sanitizeLoadedGlobals().
 */
static const char sceneQueueDivNames[][4] = {
    {18},
    {"ins"},{"1/8"},{"1/4"},{"1/2"},{"1b"},
    {"2b"},{"3b"},{"4b"},{"5b"},{"6b"},
    {"7b"},{"8b"},{"9b"},{"12b"},{"15b"},
    {"16b"},{"ens"},{"enl"},
};

/*
 * S080 F4 / P2 Defect 15: queued scene-change action names.
 *
 * What: [0] = count; [1..9] = qac values 0..8: nrm (plain change), mut (all
 * mutes off), mrp (incoming Scene morphs to 0), res (queued PC reset: tracks
 * and master clock restart), u+r (mute + reset), o+r (morph + reset), mmr
 * (mute + morph + reset), rld (reload + mute + morph), r+r (reload + mute +
 * morph + reset). Why: a queued change has its own PC reset, separate from
 * pcr which governs direct and chain-fired changes. Rendered by the S080
 * static-param resolver (all DTYPE_MENU ids are taken). Affiliates:
 * PAR_SCENE_QUEUE_ACTION, menu_queueActionFlags() (menu.c),
 * menu_clampCellValue() (clamp 0..8).
 */
static const char sceneQueueActionNames[][4] = {
    {9},
    {"nrm"},{"mut"},{"mrp"},{"res"},{"u+r"},
    {"o+r"},{"mmr"},{"rld"},{"r+r"},
};

/*
 * S080 G9: scene chain condition names.
 * [0]=count; [1..79] = condition index 0..78 (nul, always-rep, always-bar,
 * repeat counts, bar counts, probabilities, bar positions, from-scene, fill
 * and loop conditions). Rendered by the chain menu static-param path (G8/G10).
 */
static const char chainConditionNames[][4] = {
    {79},
    {"nul"},{"xal"},{"bal"},
    {"x01"},{"x02"},{"x03"},{"x04"},{"x05"},{"x06"},{"x07"},{"x08"},
    {"x16"},{"x32"},{"x64"},
    {"b01"},{"b02"},{"b03"},{"b04"},{"b05"},{"b06"},{"b07"},{"b08"},
    {"b16"},{"b32"},{"b64"},
    {"r1x"},{"r2x"},{"r3x"},{"r4x"},{"r5x"},{"r6x"},{"r7x"},{"r8x"},{"r9x"},
    {"r1b"},{"r2b"},{"r3b"},{"r4b"},{"r5b"},{"r6b"},{"r7b"},{"r8b"},{"r9b"},
    {"1:4"},{"2:4"},{"3:4"},{"4:4"},
    {"1:8"},{"2:8"},{"3:8"},{"4:8"},{"5:8"},{"6:8"},{"7:8"},{"8:8"},
    {">01"},{">02"},{">03"},{">04"},{">05"},{">06"},{">07"},{">08"},
    {">09"},{">10"},{">11"},{">12"},{">13"},{">14"},{">15"},{">16"},
    {"fix"},{"fib"},{"!fx"},{"!fb"},
    {"lox"},{"lob"},{"!lx"},{"!lb"},
};

/*
 * S080 G9: scene chain next-scene names.
 * [0]=count; [1..44] = value 0..43 (self, next, previous, absolute s01..s16,
 * random up to r01..r16, relative random r+1..r+4 / r-1..r-4, stop playback).
 */
static const char chainNextNames[][4] = {
    {44},
    {"slf"},{"nxt"},{"prv"},
    {"s01"},{"s02"},{"s03"},{"s04"},{"s05"},{"s06"},{"s07"},{"s08"},
    {"s09"},{"s10"},{"s11"},{"s12"},{"s13"},{"s14"},{"s15"},{"s16"},
    {"r01"},{"r02"},{"r03"},{"r04"},{"r05"},{"r06"},{"r07"},{"r08"},
    {"r09"},{"r10"},{"r11"},{"r12"},{"r13"},{"r14"},{"r15"},{"r16"},
    {"r+1"},{"r+2"},{"r+3"},{"r+4"},
    {"r-1"},{"r-2"},{"r-3"},{"r-4"},
    {"stp"},
};

#endif /* MENUTEXT_H_ */
