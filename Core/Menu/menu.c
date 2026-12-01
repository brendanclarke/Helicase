/*
 * menu.c — LXR-02 menu system.
 * Ported from original LXR AVR menu.c by Julian Schmidt.
 *
 * Changes from original:
 *   - PROGMEM / pgm_read_* stripped — direct array access
 *   - local controls call owning modules directly; no front-panel protocol shim
 *   - parameters2[] morph buffer declared here
 *   - screensaver_touch() → stub
 *   - lockPotentiometerFetch() → stub (no pot fetch locking needed)
 *   - All sequencer-specific logic (led_setActive_step etc.) → stub
 *
 * DO NOT reorder or restructure — keep as close to original as possible.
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


#include "menu.h"
#include "CcNr2Text.h"
#include "screensaver.h"
#include "copyClearSession.h"
#include "copyClearService.h"
#include "menuPages.h"
#include "MenuText.h"
#include "ParameterArray.h"
#include "buttonHandler.h"
#include "presetMorphEngine.h"
#include "lcd.h"
#include "ledHandler.h"
#include "endlessPots.h"
#include "AudioCodecManager.h"
#include "timebase.h"
#include "presetManager.h"
#include "filesystem.h"
#include "SampleMemory.h"
#include "sequencer.h"
#include "LiveRecord.h"
#include "StepScale.h"
#include "EffectsManager.h"
#include "PatternData.h"
#include "PatternStackService.h"
#include "SceneData.h"
#include "BankData.h"
#include "SceneModTargets.h"
#include "GeneratorEngine.h"   /* S106 P7: the Generator page cells */
#include "config.h"
#include "Autosave.h"
#include "AutosaveTrace.h"
#include "EuklidGenerator.h"
#include "menuEffects.h"
#include "triggerJacks.h"
#include "MidiIn.h"
#include "MidiOut.h"
#include "MidiLearn.h"
#include "modulationNode.h"
#include "Oscillator.h"
#include "AlkalineVoice.h"     /* S094 P4: ALK_WAVE_COUNT (the name assert) */
#include "ColloidVoice.h"      /* S095 P2: COL_WAVE_COUNT, the COL_* counts (the name asserts) */
#include "BbdChorus.h"         /* S099 P2: BBD_DPT_VAR (the dpt names and their assert) */
#include "TetraktVoice.h"      /* S096 P1: TKT_LAYER_MASK_COUNT (the name assert) */
#include "KatranVoice.h"       /* S103 P1 / S105 P1: KAT_TYPE_COUNT, KAT_RM_COUNT (the name asserts) */
#include "KatranParameters.h"  /* S105 P1 A2: katranParameters_rateName3() */
#include "transientGenerator.h"   /* S087 P3: transient list with user one-shots */
#include "voiceFold.h"   /* S089 P2: VOICE_CHAIN_* / VOICE_FOLD_* (name asserts) */
#include <string.h>
#include <stdint.h>
#include <math.h>              /* S095 P4 C5: log2f/lrintf/fmaxf (the readout) */
#include "BusCompressor.h"     /* S095 P4 C5: busComp_meterRaw() */

#define MENU_COMPACT_SCREEN_CELLS 4u
#define MENU_STATIC_SUBPAGE_CELLS 8u
#define MENU_VOICE_SUBPAGE_SCREENS \
    (INSTRUMENT_MENU_PAGE_CELLS / MENU_COMPACT_SCREEN_CELLS)
#define MENU_VOICE_MIX_SUBPAGE 7u
/*
 * One VOICE mix Scene-setting screen is resolved against the currently
 * selected voice page.
 *
 * Inputs/outputs: menu_resolveSceneSettingCell() receives only a column-local
 * index 0..3 and derives the slot from menu_activePage via
 * menu_voicePageToSlot(). The math deliberately does not multiply by
 * INSTRUMENT_SLOT_COUNT: each VOICE page shows that voice's audio route, FX
 * send, fader mode, and Voice Morph. Changing this constant
 * changes the number of appended Scene-owned cells behind each mix sub-page.
 */
#define MENU_SCENE_SETTING_COUNT 4u
#define MENU_SCENE_SETTING_SCREENS \
    ((MENU_SCENE_SETTING_COUNT + MENU_COMPACT_SCREEN_CELLS - 1u) / \
     MENU_COMPACT_SCREEN_CELLS)

/* ---- stubs for original calls we haven't ported yet ---- */
// static inline void screensaver_touch(void){}
static inline void lockPotentiometerFetch(void){}

static uint8_t menu_TargetVoiceGapIndex = 0xFF;
static uint8_t menu_storageBusy = 0;
/*
 * One deferred physical page destination (+1 B normal SRAM1).
 *
 * Input: the latest mode-button target pressed while an existing Load/Save
 * filesystem or apply transaction owns menu_storageBusy. Output: the normal
 * menu_switchPage() exit runs exactly once as soon as that owner releases the
 * Menu; zero means no queued destination and nonzero stores page+1. Why:
 * discarding a mode-button edge
 * at the busy guard can strand a completed Instrument session on Load/Save,
 * suppressing its normal HCNAMES/trace follow-up. Lifetime: only from that
 * rejected edge until the next safe foreground Menu poll. Affiliates:
 * menu_switchPage() and menu_processPendingPageSwitch().
 */
#define MENU_PENDING_PAGE_NONE 0u
static uint8_t menu_pendingPageSwitch;
/*
 * Accepted OK/OW presentation/ownership state (existing Menu byte; no S058
 * allocation). Inputs: only an accepted Load/Save confirmation request may set
 * this flag. Outputs: `...`, cursor/input gating, and terminal reset. S058 uses
 * it as one input to a derived predicate; eligibility and codec ownership are
 * not packed here because Instrument and Samples share this lifecycle but are
 * excluded. Why: menu_storageBusy also covers background browser/index work,
 * so it cannot decide whether an OK/OW affordance is actively executing. This
 * flag owns presentation/final-reset only; it retains no payload or cache data.
 * Affiliates: command begin/finish, menu_updateNoPlaybackStorage(), and all
 * completion paths.
 */
static uint8_t menu_loadSaveCommandActive = 0u;
/*
 * Held Load/Save OK press (S097 P3 §11).
 *
 * What: attempts left for an OK press that could not act yet: storage was busy
 * (menu_parseEncoder() gate), the name was not read yet, or the request was
 * refused. 0 = nothing held. menu_pollPresetStatus() replays it as an ordinary
 * OK click once storage and Preset are idle; a refusal there spends one
 * attempt. Any turn or click, or leaving the OK row, drops it.
 * Why: index and name reads keep storage busy for seconds while playing (more
 * with FS_OS=1), and an OK press then did nothing at all; the user had to
 * press until one landed in an idle moment.
 * Affiliates: menu_loadSaveHoldOk(), menu_loadSaveRetryOk(),
 * menu_handleLoadSaveMenu().
 */
static uint8_t menu_loadSaveOkRetry = 0u;
#define MENU_LS_OK_ATTEMPTS 4u
/* Load/Save click outcomes for the DEV trace, stage 'k' (S097 P3; see
 * menu_loadSaveTraceClick()). */
#define MENU_LS_CLICK_ACCEPTED       0u
#define MENU_LS_CLICK_COMMAND_ACTIVE 1u
#define MENU_LS_CLICK_NAME_BLANK     2u
#define MENU_LS_CLICK_COPY_HELD      3u
#define MENU_LS_CLICK_REFUSED        4u
#define MENU_LS_CLICK_EDIT           5u
#define MENU_LS_CLICK_HELD           6u
#define MENU_LS_CLICK_RETRY          7u
static uint8_t menu_deferSelectionRequest = 0;
/*
 * Load/Save selection-coordinate generation.
 *
 * What: the live generation advances whenever a browser coordinate changes;
 * the snapshot records the generation captured by the one request currently
 * owning the facade. Why: asynchronous index, preview, and live-payload
 * completions must not repaint a coordinate the user has already left.
 * Inputs: encoder/type/page transitions and request dispatch. Outputs: stale
 * completion detection with no second cache or payload snapshot. Lifetime:
 * firmware. RAM: 2 bytes in normal SRAM1 .bss. Affiliates: the Load/Save
 * request helpers and their terminal callbacks below.
 */
static uint8_t menu_selectionGeneration = 0u;
static uint8_t menu_selectionGenerationSnapshot = 0u;
static uint8_t menu_deferSelectionLoadKit = 0;
static uint8_t menu_lcdRefreshPending = 0;
static uint8_t menu_globalApplyActive = 0;
static uint8_t menu_globalApplyResetSave = 0;
static uint8_t menu_globalApplyRepaintAll = 0;
static uint16_t menu_globalApplyIndex = PAR_BEGINNING_OF_GLOBALS;

/* Runtime sound-apply completion flags.
**
** Kit, ALL, and performance loads all need the same six-voice modulation
** routing apply, but their follow-up work differs. These flags let the
** chunked apply path finish with the exact same UI/sequencer/global side
** effects that the old synchronous switch cases performed in one pass. */
static uint8_t menu_soundApplyActive = 0;
static uint8_t menu_soundApplyUpdateGap = 0;
static uint8_t menu_soundApplyResetSave = 0;
static uint8_t menu_soundApplyRepaintAll = 0;
static uint8_t menu_soundApplyStartGlobals = 0;
static uint8_t menu_soundApplyRequestPattern = 0;
static uint8_t menu_soundApplyApplyPerformanceGlobals = 0;
static uint8_t menu_soundApplyClearStorageBusy = 0;
static uint8_t menu_soundApplyShowStaleWarning = 0;
static fs_stale_warning_source_t menu_soundApplyStaleWarning = FS_STALE_WARNING_NONE;
static uint8_t menu_instrumentApplyActive = 0u;
static uint8_t menu_instrumentApplySlot = 0u;
/* The bounded post-Instrument apply cursor records name changes into the Menu
 * session scratch before the later Load/Save helper definitions appear. */
static uint8_t menu_requestAppliedInstrumentNameUpdate(uint8_t slot);
static void menu_libraryIndexLoadComplete(void);
static void menu_requestKitEntryNames(void);
static void menu_traceInstrumentEntry(uint8_t phase, uint8_t failed);
static void menu_processPendingPageSwitch(void);
static void menu_requestInstrumentIndexLoad(instrument_type_t type);
static uint8_t menu_requestLoadCommandFinalIndexRestore(void);
/* Timed 2 s overlay hold: the stale-settings warning and, since S107, the
 * Load:[Samples] result screen (menu_loadSamplesModal()) start it;
 * menu_pollPresetStatus() releases it. */
static uint8_t menu_staleWarningActive = 0;
static uint16_t menu_staleWarningStart = 0;
static uint8_t menu_pendingAllStaleWarning = 0;

#define MENU_STALE_WARNING_MS 2000u
/*
 * Post-boot autosave notice sequencer state (§9, S061_AUTOSAVE_READER.md).
 *
 * What: 6 bytes of transient Menu runtime state for draining the boot
 * latch's Case-3 Scene mask and bank-fallback flag as sequential
 * non-blocking LCD overlays. Inputs: filesystem_bootReaderNoticeSceneMask()
 * and filesystem_bootReaderNoticeBankFallback() read once after audio is
 * live (menu_start()); both accessors clear the filesystem latch fields on
 * read, so each notice displays exactly once. Outputs: up to 17 sequential
 * ~2-second overlays using the same timer-comparison pattern as
 * menu_showStaleSettingsWarning(). Why: boot must never block on notices;
 * audio starts on schedule regardless. Affiliates:
 * menu_showStaleSettingsWarning(), time_sysTick, fs_boot_latch.
 */
static uint16_t menu_bootNoticeSceneMask = 0u;
static uint8_t  menu_bootNoticeBankFlag = 0u;
static uint8_t  menu_bootNoticeActive = 0u;
static uint16_t menu_bootNoticeStart = 0u;
#define MENU_BOOT_NOTICE_MS 2000u
#define MENU_TEST_RESULT_MS 2000u
#define MENU_INSTRUMENT_SAVE_NAME_LEN 8u
#define MENU_RESIDENT_NAME_SCRATCH_ROWS 7u
#define MENU_RESIDENT_NAME_SCRATCH_KIT_ROW 0u
#define MENU_RESIDENT_NAME_SCRATCH_INSTRUMENT_ROW(slot) ((uint8_t)((slot) + 1u))
#define MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE 0xffu
/* The shared typed Instrument index has 1,000 rows. While HCNAMES temporarily
 * owns that cache, Load scrolling uses this same compile-time bound and clamps
 * to the real type count as soon as `.hcindex` is restored. This constant is
 * navigation policy only and creates no counter or SRAM allocation. */
#define MENU_INSTRUMENT_PROVISIONAL_COUNT 1000u

static char menu_testEditName[FS_TEST_NAME_MAX + 1u] = "test.bin";
static uint8_t menu_testResultActive = 0u;
static uint8_t menu_testResultError = 0u;
static uint16_t menu_testResultStart = 0u;
static fs_test_result_kind_t menu_testResultKind = FS_TEST_RESULT_BYTES_READY;
static uint8_t menu_testResultBytes[FS_TEST_RESULT_BYTES];
static char menu_testResultName[FS_TEST_NAME_MAX + 1u];

/* Globals can touch hardware/system settings rather than only DSP voice state.
** Before audio starts, applying all globals immediately is harmless. After
** audio starts, Session 023 amortizes the send across foreground passes so a
** globals/all-file load completion does not create one large control burst. */
static void menu_beginStorageMessage(const char *message)
{
    menu_storageBusy = 1;
    lcd_clear();
    lcd_home();
    lcd_string(message);
}

static uint8_t menu_loadSaveCursorVisible(void)
{
    return (uint8_t)!menu_loadSaveCommandActive;
}

static void menu_updateNoPlaybackStorage(void);
static void menu_endNoPlaybackStorage(void);
static void menu_resetSaveParametersEx(uint8_t after_command);

static void menu_beginLoadSaveCommand(void)
{
    /*
     * Begin one accepted OK/OW transaction.
     *
     * Inputs: a Preset/filesystem request that has already returned accepted.
     * Outputs: input remains transport-gated and the next Load/Save paint
     * replaces the normal confirmation/cursor with `...`. Rejected requests
     * never reach this helper, so the existing selectable OK/OW remains.
     */
    menu_loadSaveCommandActive = 1u;
    menu_storageBusy = 1u;
    /*
     * Reconcile no-playback storage immediately after accepted ownership exists.
     * Inputs: immutable accepted page/type/session and current transport. Output:
     * eligible stopped work suspends before the next render opportunity; running
     * and excluded workflows are unchanged. Centralizing covers all accepted
     * callers while the predicate excludes Instrument and Samples. Affiliate:
     * menu_updateNoPlaybackStorage().
     */
    menu_updateNoPlaybackStorage();
    menu_repaintAll();
}

static void menu_finishLoadSaveCommand(void)
{
    /*
     * Finish exactly one accepted OK/OW transaction.
     *
     * Inputs: terminal filesystem/apply/modal state after all work required by
     * the command is complete. Outputs: `...` ownership ends, Load/Save
     * returns to its type selector with brackets, and normal navigation may
     * resume. Background index/browser work intentionally does not set this
     * flag and therefore cannot trigger this user-visible reset.
     */
    if (!menu_loadSaveCommandActive)
        return;
    /*
     * Release no-playback resources before command/input ownership.
     * Input: active command at true success/error/modal/apply/final-index
     * terminal boundary. Output: ordinary drain first, then codec resume if
     * S058 owns it; existing flag/UI reset follows. Why: one hook covers every
     * terminal caller and prevents stranded audio on errors/rejected final
     * reload. Affiliate: menu_endNoPlaybackStorage() and every existing finish
     * caller.
     */
    menu_endNoPlaybackStorage();
    menu_loadSaveCommandActive = 0u;
    menu_storageBusy = 0u;
    menu_resetSaveParametersEx(1u);
}

/*
 * End an unlocked background Bank load's command off Load/Save
 * (S082 P3 §5.10).
 *
 * What: releases no-playback storage (if S058 owned it), clears
 * menu_loadSaveCommandActive and menu_storageBusy, and nothing else: no
 * Load/Save cursor reset, no editModeActive change, no Load LED reset, no
 * repaint of the Load/Save page.
 * Why: menu_finishLoadSaveCommand() resets Load/Save state through
 * menu_resetSaveParametersEx(), which sets editModeActive and repaints; on
 * another page that would corrupt the page the user is working on. The next
 * Load/Save entry is a fresh entry and resets everything itself.
 * Inputs: menu_loadSaveCommandActive. Outputs: command and busy flags.
 * Accessors: PRESET_OP_BANK_LOAD completion and its failure branch,
 * menu_backgroundBankLoadAbort().
 * Affiliates: menu_finishLoadSaveCommand(), menu_endNoPlaybackStorage().
 */
static void menu_finishBackgroundLoadCommandOffPage(void)
{
    if (!menu_loadSaveCommandActive)
        return;
    menu_endNoPlaybackStorage();
    menu_loadSaveCommandActive = 0u;
    menu_storageBusy = 0u;
}

static void menu_paintLoadSaveConfirmation(uint8_t overwrite,
                                           uint8_t selected)
{
    /*
     * Paint the one bottom-right command affordance.
     *
     * Inputs: normal overwrite/selection result. Outputs: `...` occupies the
     * former arrow plus OK/OW cells while an accepted command is active;
     * otherwise the ordinary OK/OW label and optional arrow are restored.
     * This prevents each Load/Save renderer variant from inventing a separate
     * busy presentation rule.
     */
    if (menu_loadSaveCommandActive) {
        uint8_t child = filesystem_bankChildCursor();

        if (child != 0xFFu && child < 99u) {
            /*
             * Show Bank child progress as the 1-based Scene number
             * (S082 P3 D51).
             *
             * What: `NN.` shows child + 1 (01..16), the Scene number the user
             * sees on the SEQ row; it is read live, so a return to the frozen
             * Load:[Bank] screen shows the current child. Why: user-facing
             * numbers are 1-based; the former zero-based slot read one behind
             * the filling LED. Bank Load and Bank Save share the indicator.
             * Inputs: filesystem_bankChildCursor(). Outputs: cells 13-15.
             * Affiliates: menu_refreshBankChildProgress().
             */
            uint8_t shown = (uint8_t)(child + 1u);

            editDisplayBuffer[1][13] = (char)('0' + (shown / 10u));
            editDisplayBuffer[1][14] = (char)('0' + (shown % 10u));
            editDisplayBuffer[1][15] = '.';
        } else {
            memcpy(&editDisplayBuffer[1][13], "...", 3u);
        }
        return;
    }
    if (overwrite)
        memcpy(&editDisplayBuffer[1][14], "OW", 2u);
    else
        memcpy(&editDisplayBuffer[1][14], menuText_ok, 2u);
    if (selected)
        editDisplayBuffer[1][13] = ARROW_SIGN;
}

static void menu_normalizeSoundModTargets(uint8_t *values)
{
    (void)values;
}

static void menu_finishGlobalApply(void)
{
    menu_globalApplyActive = 0;
    if (menu_loadSaveCommandActive)
        menu_finishLoadSaveCommand();
    else if (menu_globalApplyResetSave)
        menu_resetSaveParameters();
    if (menu_globalApplyRepaintAll)
        menu_repaintAll();
    menu_globalApplyResetSave = 0;
    menu_globalApplyRepaintAll = 0;
}

static void menu_startGlobalApply(uint8_t resetSave, uint8_t repaintAll)
{
    if (audioCodec_renderCount == 0u) {
        /*
         * Apply boot settings without releasing the splash screen early.
         *
         * Inputs: a completed pre-audio settings.cfg load and its ordinary
         * repaint request. Output: Global runtime values are applied
         * synchronously, but no Menu LCD frame is emitted here. Why: settings
         * load now intentionally precedes Bank/Scene/Kit loading; repainting
         * the default VOICE page at this boundary exposes zero-initialized
         * Instrument values before the selected Bank or fallback has populated
         * the resident Scenes. The later pre-audio sound-apply completion is
         * already ordered after `preset_sendDrumsetParameters()` and performs
         * the first parameter repaint with loaded data. If no sound source can
         * load, main.c's final menu_start() remains the fallback release.
         * Runtime Settings Load is unaffected because audio rendering is then
         * active and uses the deferred branch below. Affiliates:
         * menu_pollPresetStatus(), menu_startSoundApply(), and main.c's boot
         * Bank/fallback ladder.
         */
        menu_sendAllGlobals();
        if (menu_loadSaveCommandActive)
            menu_finishLoadSaveCommand();
        else if (resetSave)
            menu_resetSaveParameters();
        (void)repaintAll;
        return;
    }

    menu_globalApplyActive = 1;
    menu_globalApplyResetSave = resetSave;
    menu_globalApplyRepaintAll = repaintAll;
    menu_globalApplyIndex = PAR_BEGINNING_OF_GLOBALS;
}

static uint8_t menu_tickGlobalApply(void)
{
    uint8_t budget = 2u;

    if (!menu_globalApplyActive)
        return 0u;

    while (budget-- && menu_globalApplyIndex < NUM_PARAMS) {
        menu_parseGlobalParam(menu_globalApplyIndex,
                              parameter_values[menu_globalApplyIndex]);
        menu_globalApplyIndex++;
    }

    if (menu_globalApplyIndex >= NUM_PARAMS)
        menu_finishGlobalApply();

    return 1u;
}

/*
 * Make room for a two-line LCD overlay (S097 P3 §14).
 *
 * What: before audio starts, waits for the LCD queue to drain (the former
 * behaviour). Once audio runs, never waits: returns 0 when the queue lacks
 * room for an overlay (clear, home, two lines), so the caller tries again on a
 * later pass. Why: lcd_waitForIdle() spins without rendering audio; the boot
 * "Last Bank / loaded" notice called it after audio start and the device
 * logged 63 audio underruns at that moment (SD_CARD_ATS_TEST).
 */
#define MENU_LCD_OVERLAY_OPS 40u

static uint8_t menu_lcdOverlayRoom(void)
{
    if (audioCodec_renderCount == 0u) {
        lcd_waitForIdle();
        return 1u;
    }
    return (uint8_t)(lcd_queueFree() >= MENU_LCD_OVERLAY_OPS);
}

static void menu_showStaleSettingsWarning(fs_stale_warning_source_t src)
{
    const char *line2 = (src == FS_STALE_WARNING_ALL) ? "check&save .all" : "check&save .glo";

    (void)menu_lcdOverlayRoom();
    lcd_clear();
    lcd_home();
    lcd_string("old settings");
    lcd_setcursor(0, 2);
    lcd_string(line2);
    if (audioCodec_renderCount == 0u)
        lcd_waitForIdle();

    if (audioCodec_renderCount == 0u) {
        uint16_t t0 = time_sysTick;
        while ((uint16_t)(time_sysTick - t0) < MENU_STALE_WARNING_MS) { /* boot-only hold */ }
        return;
    }

    menu_storageBusy = 1u;
    menu_staleWarningActive = 1u;
    menu_staleWarningStart = time_sysTick;
}

/*
 * Drain one pending autosave boot notice per tick.
 *
 * What: shows sequential non-blocking LCD overlays for each Case-3
 * invalidated Scene and the bank-fallback event. Bank notice first (if
 * pending), then each Scene in index order. The bank-fallback notice reads
 * "Last Bank / loaded": no AutoSave was restored; boot loaded the Bank that
 * settings.cfg names (canonical Bank Load or the HCNAMES-authoritative load).
 * Until S097 P3 §14 it read "AutoSave / bank load", which suggested the
 * opposite. Each overlay runs ~2 seconds
 * and auto-advances. Inputs: menu_bootNotice* state, time_sysTick.
 * Outputs: LCD overlays, menu_storageBusy toggled. No early-dismiss, no
 * input suppression beyond storageBusy. Affiliates: §9
 * S061_AUTOSAVE_READER.md, menu_showStaleSettingsWarning() (same pattern).
 */
static void menu_drainAutosaveBootNotices(void)
{
    if (menu_bootNoticeActive) {
        if ((uint16_t)(time_sysTick - menu_bootNoticeStart) >=
            MENU_BOOT_NOTICE_MS) {
            menu_bootNoticeActive = 0u;
            menu_storageBusy = 0u;
            menu_repaintAll();
        }
        return;
    }
    if (menu_bootNoticeBankFlag) {
        if (!menu_lcdOverlayRoom())
            return;
        lcd_clear();
        lcd_home();
        lcd_string("Last Bank");
        lcd_setcursor(0, 2);
        lcd_string("loaded");
        menu_bootNoticeBankFlag = 0u;
        menu_storageBusy = 1u;
        menu_bootNoticeActive = 1u;
        menu_bootNoticeStart = time_sysTick;
        return;
    }
    if (menu_bootNoticeSceneMask != 0u) {
        char line2[16];
        uint8_t i;
        uint8_t pos = 0u;

        if (!menu_lcdOverlayRoom())
            return;
        for (i = 0u; i < 16u; i++) {
            if (menu_bootNoticeSceneMask & (uint16_t)(1u << i))
                break;
        }
        menu_bootNoticeSceneMask &= (uint16_t)~(1u << i);
        /* Format "Sc NN empty" on the second LCD line. */
        line2[pos++] = 'S';
        line2[pos++] = 'c';
        line2[pos++] = ' ';
        line2[pos++] = (char)('0' + (i / 10u));
        line2[pos++] = (char)('0' + (i % 10u));
        line2[pos++] = ' ';
        line2[pos++] = 'e';
        line2[pos++] = 'm';
        line2[pos++] = 'p';
        line2[pos++] = 't';
        line2[pos++] = 'y';
        line2[pos] = '\0';
        lcd_clear();
        lcd_home();
        lcd_string("AutoSave");
        lcd_setcursor(0, 2);
        lcd_string(line2);
        menu_storageBusy = 1u;
        menu_bootNoticeActive = 1u;
        menu_bootNoticeStart = time_sysTick;
        return;
    }
}

/*
 * Destination Scenes of the Load whose sound apply is being started (S097 P3).
 *
 * What: MENU_SOUND_APPLY_ALL_SCENES (the default) keeps the full active-Scene
 * apply; a Scene or Kit Load completion sets the Load's destination mask just
 * before menu_startSoundApply(), which consumes and resets it and hands it to
 * preset_startLoadApply(). Why: a Load into other Scenes must not reset the
 * playing voices (the device "stumble"). Affiliates: preset_startLoadApply().
 */
#define MENU_SOUND_APPLY_ALL_SCENES 0xffffu
static uint16_t menu_soundApplyLoadMask = MENU_SOUND_APPLY_ALL_SCENES;

/* Start loaded-sound apply.
**
** Before audio starts, keep the old synchronous behavior: boot loading can do
** all post-load work immediately because no DMA deadline exists yet. After
** audio has rendered at least once, only arm the chunked preset apply and let
** menu_tickSoundApply() finish the operation over foreground passes. */
static void menu_startSoundApply(uint8_t updateGap,
                                 uint8_t resetSave,
                                 uint8_t repaintAll,
                                 uint8_t startGlobals,
                                 uint8_t requestPattern,
                                 uint8_t applyPerformanceGlobals,
                                 uint8_t clearStorageBusy,
                                 uint8_t showStaleWarning,
                                 fs_stale_warning_source_t staleWarning)
{
    const uint16_t load_mask = menu_soundApplyLoadMask;

    menu_soundApplyLoadMask = MENU_SOUND_APPLY_ALL_SCENES;
    /*
     * Kit/Scene/Bank/All/Performance Load has committed retained types into
     * one or more Scenes. Repair directional VOICE masks before any later
     * edit can fan out through a stale layout (plan §7.4 F5; S072 Step 10).
     * This also covers the pre-audio boot-synchronous path.
     */
    bank_revalidateVoiceEditMasks();
    if (audioCodec_renderCount == 0u) {
        uint8_t final_index_pending = 0u;

        preset_sendDrumsetParameters();
        if (updateGap) {
            menu_TargetVoiceGapIndex = 0u;
        }
        if (applyPerformanceGlobals) {
            menu_parseGlobalParam(PAR_BPM, parameter_values[PAR_BPM]);
            menu_parseGlobalParam(PAR_BAR_RESET_MODE,
                                  parameter_values[PAR_BAR_RESET_MODE]);
        }
        if (startGlobals)
            menu_startGlobalApply(resetSave, repaintAll);
        if (requestPattern)
            /*
             * Loaded kit/all data can change pattern-level edit parameters.
             *
             * Old behavior: Menu asked frontPanelParser to send pattern values
             * back through the opcode path. New behavior: PatternData owns
             * pattern settings and copies the viewed pattern's values directly
             * into menu parameter_values before any repaint.
             *
             * Input: current viewed pattern from Menu. Output: pattern settings
             * such as change bar/next pattern are refreshed for display.
             *
             * Risk: this is the boot/no-audio synchronous path. The foreground
             * chunked path below has the same call in menu_finishSoundApply().
             */
            pat_applyPatternSettingsToMenu(menu_getViewedPattern());
        /*
         * Use the same terminal ordering as the foreground apply path.
         *
         * Inputs: every requested Scene/Bank state and DSP write above has
         * completed synchronously. Output: an explicit runtime Load may now
         * defer cursor reset/unlock to the read-only root-index callback.
         * Boot has no active OK command, so it performs no browser I/O here.
         */
        if (!startGlobals && menu_loadSaveCommandActive)
            final_index_pending =
                menu_requestLoadCommandFinalIndexRestore();
        if (!final_index_pending) {
            if (clearStorageBusy)
                menu_storageBusy = 0u;
            if (menu_loadSaveCommandActive && !startGlobals)
                menu_finishLoadSaveCommand();
            else if (resetSave && !startGlobals)
                menu_resetSaveParameters();
            if (repaintAll && !startGlobals)
                menu_repaintAll();
            if (showStaleWarning)
                menu_showStaleSettingsWarning(staleWarning);
        }
        return;
    }

    menu_soundApplyActive = 1u;
    menu_soundApplyUpdateGap = updateGap;
    menu_soundApplyResetSave = resetSave;
    menu_soundApplyRepaintAll = repaintAll;
    menu_soundApplyStartGlobals = startGlobals;
    menu_soundApplyRequestPattern = requestPattern;
    menu_soundApplyApplyPerformanceGlobals = applyPerformanceGlobals;
    menu_soundApplyClearStorageBusy = clearStorageBusy;
    menu_soundApplyShowStaleWarning = showStaleWarning;
    menu_soundApplyStaleWarning = staleWarning;
    if (load_mask == MENU_SOUND_APPLY_ALL_SCENES)
        preset_startDrumsetApply();
    else
        preset_startLoadApply(load_mask);
}

static void menu_finishSoundApply(void)
{
    uint8_t final_index_pending = 0u;

    menu_soundApplyActive = 0u;

    if (menu_soundApplyUpdateGap) {
        menu_TargetVoiceGapIndex = 0u;
    }

    if (menu_soundApplyApplyPerformanceGlobals) {
        menu_parseGlobalParam(PAR_BPM, parameter_values[PAR_BPM]);
        menu_parseGlobalParam(PAR_BAR_RESET_MODE,
                              parameter_values[PAR_BAR_RESET_MODE]);
    }

    if (menu_soundApplyStartGlobals)
        menu_startGlobalApply(menu_soundApplyResetSave,
                              menu_soundApplyRepaintAll);

    if (menu_soundApplyRequestPattern)
        /*
         * Completes the foreground/chunked equivalent of the boot-time pattern
         * refresh above. PatternData is called only after preset drumset apply
         * has finished so parameter_values does not mix old sound state with
         * newly loaded pattern settings.
         */
        pat_applyPatternSettingsToMenu(menu_getViewedPattern());

    /* When globals are started here, their existing finish path owns the
    ** reset/repaint flags. Non-container operations still do those follow-ups
    ** directly after the sound apply completes. */
    if (!menu_soundApplyStartGlobals) {
        /*
         * Scene/Bank OK commands retain `...` and the storage gate while their
         * unchanged root index is reloaded after DSP apply. Inputs: the shared
         * drumset worker and every requested pattern/menu side effect above
         * have drained. Output: either the dedicated index callback owns final
         * reset/repaint, or the existing immediate terminal path runs below.
         */
        if (menu_loadSaveCommandActive)
            final_index_pending =
                menu_requestLoadCommandFinalIndexRestore();
        if (!final_index_pending) {
            if (menu_soundApplyClearStorageBusy)
                menu_storageBusy = 0u;
            if (menu_loadSaveCommandActive)
                menu_finishLoadSaveCommand();
            else if (menu_soundApplyResetSave)
                menu_resetSaveParameters();
            if (menu_soundApplyRepaintAll)
                menu_repaintAll();
        }
    } else if (menu_soundApplyClearStorageBusy) {
        menu_storageBusy = 0u;
    }

    if (menu_soundApplyShowStaleWarning) {
        if (menu_soundApplyStartGlobals &&
            menu_soundApplyStaleWarning == FS_STALE_WARNING_ALL) {
            menu_pendingAllStaleWarning = 1u;
        } else {
            menu_showStaleSettingsWarning(menu_soundApplyStaleWarning);
        }
    }

    menu_soundApplyUpdateGap = 0u;
    menu_soundApplyResetSave = 0u;
    menu_soundApplyRepaintAll = 0u;
    menu_soundApplyStartGlobals = 0u;
    menu_soundApplyRequestPattern = 0u;
    menu_soundApplyApplyPerformanceGlobals = 0u;
    menu_soundApplyClearStorageBusy = 0u;
    menu_soundApplyShowStaleWarning = 0u;
    menu_soundApplyStaleWarning = FS_STALE_WARNING_NONE;
}

/* Tick one bounded unit of loaded-sound apply.
**
** Returning 1 tells menu_pollPresetStatus() to stop for this pass, giving the
** main loop another audio_check_and_render() opportunity before any other
** preset completion work is handled. */
static uint8_t menu_tickSoundApply(void)
{
    if (!menu_soundApplyActive)
        return 0u;

    if (preset_tickDrumsetApply())
        return 1u;

    menu_finishSoundApply();
    return 1u;
}

/* Defined after Menu's Instrument-session state, because it reads the
 * temporary-operation tag and mutable `kit` cursor after an apply releases
 * storage. It returns nonzero only when it posted the one deferred restore. */
static uint8_t menu_finishInstrumentApplySession(void);

static void menu_startInstrumentApply(uint8_t scene_index,
                                      uint8_t slot,
                                      uint8_t mark_autosave_whole_instrument)
{
    /*
     * Start post-load commit/apply for one staged Instrument slot.
     *
     * Inputs: exact destination Scene and slot just loaded from Instrument/.
     * `mark_autosave_whole_instrument` is captured from the accepted operation,
     * not the mutable lower-row cursor: a root pool replacement changes
     * retained Instrument data and must arm AutoSave at commit, while a hidden
     * reversible `kit` restore merely returns to the session baseline and must
     * not create a second mutation event. Output: Preset commits retained state
     * and, for the audible Scene, arms the six-slot runtime rebuild/target-
     * rebind cursor. Menu holds input through the completion boundary either
     * way. This stays separate from menu_startSoundApply() because Instrument
     * browsing must not replace other retained kit slots, Scene settings,
     * globals, or patterns.
     */
    menu_instrumentApplyActive = 1u;
    menu_instrumentApplySlot = slot;
    /* The filesystem read was free-scroll; the bounded runtime apply is not. */
    menu_storageBusy = 1u;
    preset_startInstrumentApply(scene_index, slot,
                                mark_autosave_whole_instrument);
    /*
     * The staged Instrument commit can change one slot's layout. Drop stale
     * members from every directional VOICE mask before the next edit
     * (S072 Step 10 F5); the repair is foreground-only and allocation-free.
     */
    bank_revalidateVoiceEditMasks();
}

static void menu_startKitMorphApply(void)
{
    /*
     * Start post-load apply for a staged KitMrp operation.
     *
     * Output: Preset commits same-type morph endpoints and drains only the
     * Morph worker. Menu reuses the instrument-apply polling gate because this
     * is endpoint refresh work, not a normal Kit replacement that should run
     * Scene settings, routing, or target rebinds. KitMrp Load is live while
     * browsing Kit slots, so it intentionally does not reset SaveOptions to
     * the top row on completion.
     */
    menu_instrumentApplyActive = 1u;
    menu_instrumentApplySlot = 0u;
    menu_storageBusy = 1u;
    preset_startKitMorphApply();
}

static void menu_startInstrumentMorphApply(uint8_t scene_index, uint8_t slot)
{
    /*
     * Start post-load apply for one staged InstrumentMrp operation.
     *
     * Output: Preset copies only same-type morphable endpoint values into the
     * current destination slot and drains the Morph worker for the active
     * Scene. The browser remains open because slot identity and display name do
     * not change.
     */
    menu_instrumentApplyActive = 1u;
    menu_instrumentApplySlot = slot;
    menu_storageBusy = 1u;
    preset_startInstrumentMorphApply(scene_index, slot);
}

static uint8_t menu_tickInstrumentApply(void)
{
    /*
     * Advance one unit of Instrument Load post-apply work.
     *
     * Output: nonzero while Menu should return to the main loop. When Preset's
     * one-slot cursor finishes after a normal nested Instrument Load, Menu
     * refreshes the affected row in its seven-name scratch and marks the
     * destination Scene(s) dirty. The typed `.hcindex` remains resident, so
     * encoder movement resumes without an HCNAMES rewrite or index reload.
     * Morph Load and top-level KitMrp preserve identity and therefore add no
     * dirty name work. The accumulated Scene blocks are serialized once at the
     * later Kit/Instrument menu exit.
     */
    if (!menu_instrumentApplyActive)
        return 0u;
    if (preset_tickInstrumentApply())
        return 1u;
    menu_instrumentApplyActive = 0u;
    if (menu_requestAppliedInstrumentNameUpdate(menu_instrumentApplySlot))
        return 1u;
    menu_storageBusy = 0u;
    if (menu_finishInstrumentApplySession())
        return 1u;
    (void)menu_instrumentApplySlot;
    menu_repaintAll();
    return 1u;
}

static void menu_sendSoundParameter(uint16_t paramNr, uint8_t value)
{
    /*
     * Route a flat menu parameter to its owner (S083: legacy sound path
     * removed).
     *
     * What: every flat ParameterArray id runs its typed owner path in
     * menu_parseGlobalParam(). Why: instrument sound parameters left the
     * flat namespace (END_OF_SOUND_PARAMETERS is 1), so the old
     * preset_applySoundParameter() branch only ever saw id 0 and fed the
     * retired legacy MIDI CC map. Kept as a function because
     * menu_sendEditedParameter() still separates Morph-endpoint edits from
     * active edits. Inputs: id and clamped value. Affiliates:
     * menu_parseGlobalParam(), menu_sendEditedParameter().
     */
    menu_parseGlobalParam(paramNr, value);
}

/*
 * STEP-page track Morph endpoint view flag (S078 §5.4).
 *
 * Why: the per-track length/scale/shuffle Morph endpoints are Scene settings
 * that need an edit surface; holding SHIFT in STEP mode shows and edits them on
 * the STEP front page. Input/client: buttonHandler sets this through
 * menu_setPatternTrackMorphEndpoint(). Output: the three helpers below redirect
 * only PAR_TRACK_LENGTH/PAR_TRACK_SCALE/PAR_SHUFFLE to the active Scene's track
 * Morph endpoints while this flag and the SEQ page are active. Risk: it must
 * never redirect any other parameter or page, and never writes the retained
 * Pattern Normal values.
 */
static uint8_t menu_patternTrackMorphEndpoint = 0;

/*
 * Test whether the STEP-page track Morph endpoint view is showing.
 *
 * What: nonzero only while the STEP SHIFT flag is set, the SEQ page is
 * showing, and SHIFT is physically held (S078 P4).
 * Why: the STEP Morph view is momentary (no latch, unlike SHIFT+VOICE). The
 * flag is cleared only by a SHIFT release processed in STEP mode, and three
 * routes skip that: a SHIFT+mode gesture from STEP (the release runs in the
 * new mode), a mode change whose page switch was refused while storage or
 * Preset was busy (the SEQ page stays visible), and a SHIFT release edge
 * dropped by event-ring overflow. The physical SHIFT state
 * (btn_held[BUT_SHIFT], written by the scan, not the ring) is correct in
 * every case, so gating on it ends a stuck view on all three routes without
 * a reset at each one. The Effect page already re-syncs its Morph view from
 * buttonHandler_getShift() in the same way (menu_switchPage() Effect arm,
 * menu_fxVoiceMixOverlayEnd()).
 * Inputs: menu_patternTrackMorphEndpoint, menu_activePage,
 * buttonHandler_getShift(). Output: 0/1. Accessors:
 * menu_patternTrackMorphEndpointActive() (len/scl/shf display and commit
 * redirection). Affiliates: menu_setPatternTrackMorphEndpoint(),
 * buttonHandler.c SHIFT press/release STEP arms. Foreground only.
 */
static uint8_t menu_patternTrackMorphViewActive(void)
{
    /* S106 P7: the Generator page shares the STEP page's momentary view. */
    return (uint8_t)(menu_patternTrackMorphEndpoint != 0u &&
                     (menu_activePage == SEQ_PAGE ||
                      menu_activePage == GENERATOR_PAGE) &&
                     buttonHandler_getShift() != 0u);
}

/*
 * Test whether one parameter is being shown as a track Morph endpoint.
 *
 * Inputs: canonical ParameterArray id. Output: nonzero only for the three
 * morphable track timing parameters while the STEP Morph view is active on the
 * SEQ page. Clients: menu_getParameterDisplayValue(), menu_cellCommitValue().
 * Affiliates: scene_get/setTrackMorph*().
 */
static uint8_t menu_patternTrackMorphEndpointActive(uint16_t paramNr)
{
    if (!menu_patternTrackMorphViewActive())
        return 0u;
    return (uint8_t)(paramNr == PAR_TRACK_LENGTH ||
                     paramNr == PAR_TRACK_SCALE ||
                     paramNr == PAR_SHUFFLE);
}

uint8_t menu_paramUsesMorphView(uint16_t paramNr)
{
    /*
     * Decide whether one menu parameter should read/write the morph endpoint.
     *
     * Why: SHIFT+VOICE mode is an overlay on ordinary voice pages, not a copy
     * of the page table. This guard keeps the alternate buffer restricted to
     * sound parameters that are actually being displayed on VOICE1..VOICE7.
     *
     * Inputs: paramNr is the canonical ParameterArray id from menuPages.
     * Output: nonzero means display/edit uses parameters2[] instead of
     * parameter_values[]. Clients: repaint and edit helpers below. Risk:
     * parameter 127 is still excluded because the active sound apply path cannot
     * encode it safely, and non-voice pages must never redirect to morph data.
     */
    if (!voiceModeShowMorph)
        return 0u;
    if (menu_activePage > VOICE7_PAGE)
        return 0u;
    if (paramNr == PAR_NONE || paramNr == 127u)
        return 0u;
    return (uint8_t)(paramNr < END_OF_SOUND_PARAMETERS);
}

/* S083 follow-up: track MIDI ch/nte stored <-> menu order (defined with
** menu_getMidiStaticName()). */
static uint8_t menu_trackMidiChanToMenu(uint8_t stored);
static uint8_t menu_trackMidiNoteToMenu(uint8_t stored);

uint8_t menu_getParameterDisplayValue(uint16_t paramNr)
{
    /*
     * Read one visible menu value from the active UI buffer.
     *
     * Inputs: canonical parameter id. Output: the value currently meant for
     * display: morph endpoint when menu_paramUsesMorphView() is true, otherwise
     * the normal parameter_values[] value. Clients are display formatting and
     * dtype clamp code that needs linked parameter values. Invalid ids read as
     * zero so a malformed page cell cannot index outside Menu-owned storage.
     */
    if (menu_paramUsesMorphView(paramNr))
        return parameters2[paramNr];
    /*
     * STEP-page track Morph endpoint view (S078 §5.4).
     *
     * What: while SHIFT is held in STEP mode the three track timing cells show
     * the active Scene's Morph endpoints instead of the Pattern Normal values.
     * Why: this is the only edit surface for the per-track Morph endpoints, and
     * it mirrors the VOICE SHIFT Morph view. The Normal mirror
     * parameter_values[] is untouched.
     */
    if (menu_patternTrackMorphEndpointActive(paramNr)) {
        uint8_t track = menu_getActiveVoice();
        uint8_t scene_index = menu_getViewedPattern();

        switch (paramNr) {
        case PAR_TRACK_LENGTH:
            return scene_getTrackMorphLength(scene_index, track);
        case PAR_TRACK_SCALE:
            return scene_getTrackMorphScale(scene_index, track);
        default:
            return scene_getTrackMorphShuffle(scene_index, track);
        }
    }
    /*
     * Track MIDI `ch`/`nte` read the viewed Scene directly (S083 follow-up).
     *
     * What: the STEP track-settings cells show the active track's stored
     * setting in menu order (off, glb/on, values). Why: no path refreshed
     * their parameter_values[] mirror from the Scene (it showed the last
     * edit, not the track and Scene in front of the user), and the menu
     * order differs from the stored values. Affiliates:
     * menu_trackMidiChanToMenu(), menu_trackMidiNoteToMenu().
     */
    if (paramNr == PAR_TRACK_MIDI_CHAN)
        return menu_trackMidiChanToMenu(scene_getTrackMidiChannel(
            menu_getViewedPattern(), menu_getActiveVoice()));
    if (paramNr == PAR_TRACK_MIDI_NOTE)
        return menu_trackMidiNoteToMenu(scene_getTrackMidiNote(
            menu_getViewedPattern(), menu_getActiveVoice()));
    if (paramNr < NUM_PARAMS)
        return parameter_values[paramNr];
    return 0u;
}

uint8_t *menu_getParameterEditPtr(uint16_t paramNr)
{
    /*
     * Return the mutable menu buffer slot for one editable parameter.
     *
     * Inputs: canonical parameter id. Output: pointer into parameters2[] for
     * morph voice mode, pointer into parameter_values[] otherwise, or NULL for
     * invalid ids. Clients: encoder and endless-pot edit paths. Confederates:
     * commits still go through menu_sendEditedParameter() so the write target
     * and side effects stay paired.
     */
    if (menu_paramUsesMorphView(paramNr))
        return &parameters2[paramNr];
    if (paramNr < NUM_PARAMS)
        return &parameter_values[paramNr];
    return 0;
}

static void menu_sendEditedParameter(uint16_t paramNr, uint8_t value)
{
    /*
     * Commit one edited parameter to the correct owner.
     *
     * Why: active-kit edits and morph-endpoint edits share the same voice-page
     * UI but have different side effects. Active edits must update DSP and may
     * record automation through Preset. Morph edits must update parameters2[]
     * only, then refresh the current morph interpolation without overwriting
     * parameter_values[].
     *
     * Inputs: paramNr/value after dtype clamping. Outputs: either normal active
     * sound/global application or morph endpoint storage plus a morph refresh.
     * Clients: menu_encoderChangeParameter() and menu_parseKnobDelta(). Risk:
     * calling preset_applySoundParameter() for morph edits would collapse the
     * active kit and morph endpoint into the same value, destroying morph range.
     */
    if (menu_paramUsesMorphView(paramNr)) {
        /*
         * Refresh descriptor Morph from retained per-voice amounts.
         *
         * After per-voice Morph, preset_morph() is the overall bulk-set
         * operation and would overwrite all six voice amounts. Morph endpoint
         * edits only need a runtime rebuild, so use Preset's non-mutating
         * rebuild boundary here.
         */
        preset_rebuildMorph();
        return;
    }

    menu_sendSoundParameter(paramNr, value);
}

static void menu_setStorageMessage(const char *message, const char *detail)
{
    /* Modal sample/loop installs suspend audio before flash writes. The OLED
    ** driver is still async, so explicitly wait for each message to drain or
    ** the next blocking erase/program stage can leave half-rendered text on
    ** screen until the storage operation returns. */
    lcd_waitForIdle();
    lcd_clear();
    lcd_home();
    lcd_string(message);
    lcd_setcursor(0, 2);
    lcd_string(detail);
    lcd_waitForIdle();
}

static void menu_loadSamplesModal(void)
{
    /* S087 C / S093 P8: one install for samples/ and wavetables/ (catalogue v3);
    ** /loops is retired and audio is reinitialized once after the flash work. */
    uint16_t t0;
    uint8_t ok;
    uint8_t slot;
    char counts[12];

    menu_beginStorageMessage("Sample upload");
    lcd_setcursor(0, 2);
    lcd_string("Suspending...");

    seq_setRunning(0);
    audioCodec_suspend();

    t0 = time_sysTick;
    while ((uint16_t)(time_sysTick - t0) < 1000u) {
        /* One-second suspend/resume hardware test window. */
    }

    /*
     * Let an already-running storage operation finish before installing.
     *
     * The installer refuses a busy facade. Once OK is accepted no background
     * writer can start (the command gate and the Load page hold them off), but
     * one started just before OK may still own the facade, and this modal
     * blocks the main loop that would normally finish it. Audio is already
     * suspended, so pump the facade here, bounded to 10 s; on timeout the
     * installer refuses and the normal failure text is shown.
     */
    if (filesystem_status() == FS_STATUS_BUSY) {
        menu_setStorageMessage("Sample upload", "Waiting SD...");
        t0 = time_sysTick;
        while (filesystem_status() == FS_STATUS_BUSY &&
               (uint16_t)(time_sysTick - t0) < 10000u)
            filesystem_tick();
    }

    menu_setStorageMessage("Sample upload", "Writing flash");
    ok = filesystem_installUserContentBlocking();

    audioCodec_resume();
    /* S087 C (C-31): reinstall changes every slot's wave-row count. */
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++)
        instrumentManager_waveDomainChanged(slot);

    if (menu_loadSaveCommandActive)
        menu_finishLoadSaveCommand();
    else {
        menu_storageBusy = 0u;
        menu_resetSaveParameters();
    }
    if (!ok) {
        lcd_clear();
        lcd_home();
        lcd_string("Sample upload");
        lcd_setcursor(0, 2);
        lcd_string("Failed");
    } else {
        /* S087 C: the result screen counts samples and wavetables. */
        lcd_clear();
        lcd_home();
        lcd_string("Sample upload");
        lcd_setcursor(0, 2);
        counts[0] = 'S';
        counts[1] = (char)('0' + sampleMemory_getNumSamples() / 100u);
        counts[2] = (char)('0' + (sampleMemory_getNumSamples() / 10u) % 10u);
        counts[3] = (char)('0' + sampleMemory_getNumSamples() % 10u);
        counts[4] = ' ';
        counts[5] = 'W';
        counts[6] = (char)('0' + sampleMemory_getNumWavetables() / 100u);
        counts[7] = (char)('0' + (sampleMemory_getNumWavetables() / 10u) % 10u);
        counts[8] = (char)('0' + sampleMemory_getNumWavetables() % 10u);
        counts[9] = '\0';
        lcd_string(counts);
    }
    /*
     * Hold the result screen for 2 s (S107).
     *
     * What: starts the stale-settings warning's timed hold over this screen:
     * menu_storageBusy holds input off, and menu_pollPresetStatus() returns
     * before its pending-repaint path until MENU_STALE_WARNING_MS (2,000 ms)
     * has passed, then clears menu_storageBusy and repaints the Load page.
     * Why: menu_finishLoadSaveCommand() / menu_resetSaveParameters() above
     * already repainted, or queued a repaint of, the Load page; without the
     * hold it replaced this screen at once. The hold is shared rather than
     * duplicated: same length, same release, no new RAM, and the stale path
     * is unchanged (a second copy of the branch cost 136 B of flash). The
     * screen text is unchanged. No busy-wait: the main loop, LEDs, audio and
     * the filesystem facade keep running.
     * Inputs: time_sysTick. Outputs: menu_storageBusy = 1,
     * menu_staleWarningActive = 1, menu_staleWarningStart.
     * Affiliates: menu_pollPresetStatus() (the stale-warning release branch),
     * menu_showStaleSettingsWarning() (the other starter of the same hold).
     */
    menu_storageBusy = 1u;
    menu_staleWarningActive = 1u;
    menu_staleWarningStart = time_sysTick;
}

/* -----------------------------------------------------------------------
** Parameter storage
** ----------------------------------------------------------------------- */
uint8_t parameter_values[NUM_PARAMS];
uint8_t parameters2[END_OF_SOUND_PARAMETERS];
/*
 * Voice-page morph endpoint overlay flag.
 *
 * Why: SHIFT+VOICE uses the existing VOICE page tables and edit mechanics but
 * must resolve sound parameter values against parameters2[] instead of the
 * active-kit parameter_values[]. Input/client: buttonHandler sets this through
 * menu_setVoiceModeShowMorph(). Output: repaint, encoder, and endless-pot edit
 * helpers choose the correct Menu-owned buffer. Risk: this is intentionally a
 * view/edit overlay only; non-voice pages and non-sound parameters must stay on
 * parameter_values[].
 */
uint8_t voiceModeShowMorph = 0;

/* -----------------------------------------------------------------------
** Dtype table
** ----------------------------------------------------------------------- */
const enum Datatypes parameter_dtypes[NUM_PARAMS] = {
    [PAR_NONE] = DTYPE_0B127,
    /* PAR_ROLL retired in place (S081 A3-5, Q14): no menu dtype. */
    [PAR_MORPH] = DTYPE_0B255,
    [PAR_VOICE1_MORPH] = DTYPE_0B255,
    [PAR_VOICE2_MORPH] = DTYPE_0B255,
    [PAR_VOICE3_MORPH] = DTYPE_0B255,
    [PAR_VOICE4_MORPH] = DTYPE_0B255,
    [PAR_VOICE5_MORPH] = DTYPE_0B255,
    [PAR_VOICE6_MORPH] = DTYPE_0B255,
    /* S075: PERF `fxm` shows the full 0..255 Effect Morph amount. */
    [PAR_EFFECT_MORPH] = DTYPE_0B255,
    /* Global `ats` is a stored boolean; filesystem policy is applied only at
     * the explicit user/boot lifecycle boundaries documented below. */
    [PAR_AUTOSAVE_ENABLED] = DTYPE_ON_OFF,
    /* S074 bus compressor mirrors use generic numeric dtype; Menu supplies
     * field-specific clamp and cmp/csc value text below. */
    [PAR_BUS_COMP_MODE] = DTYPE_0B127,
    [PAR_BUS_COMP_AMOUNT] = DTYPE_0B127,
    [PAR_BUS_COMP_TIME] = DTYPE_0B127,
    [PAR_BUS_COMP_SIDECHAIN] = DTYPE_0B127,
    [PAR_ACTIVE_STEP] = DTYPE_0B127,
    [PAR_STEP_VOLUME] = DTYPE_0B127,
    /*
     * Step-special cells (S079).
     *
     * Why DTYPE_0B127/DTYPE_0B255 and not new dtypes: all sixteen DTYPE_*
     * nibble values are already assigned and the packed dtype byte has no
     * spare nibble, so a new enum value would wrap in the (dtype & 0x0f)
     * extraction used by every Menu formatter. The condition/roll/rhythm name
     * and clamp behaviour is instead applied by static-param special cases in
     * va_formatValue3(), menu_formatCellValue3(), menu_clampCellValue(), and
     * the menu_repaintGeneric() edit painter, all keyed on
     * MENU_CELL_STATIC + PAR_STEP_CONDITION/ROLL/RHYTHM (the run-mode
     * precedent). Timing and fill stay numeric.
     */
    [PAR_STEP_CONDITION] = DTYPE_0B127,
    [PAR_STEP_NOTE] = DTYPE_NOTE_NAME,
    [PAR_STEP_TIMING] = DTYPE_0B127,
    [PAR_STEP_ROLL] = DTYPE_0B127,
    [PAR_STEP_RHYTHM] = DTYPE_0B255,
    [PAR_STEP_FILL] = DTYPE_0B127,
    [PAR_EUKLID_LENGTH] = DTYPE_1B128,
    [PAR_EUKLID_STEPS] = DTYPE_1B128,
    [PAR_EUKLID_ROTATION] = DTYPE_0B127,
    /* rtk cell: 0..6 shown as 1..7 (S081 §11, B-5c). */
    [PAR_AUTOM_TRACK] = DTYPE_0B127,
    [PAR_P1_DEST] = DTYPE_AUTOM_TARGET,
    [PAR_P2_DEST] = DTYPE_AUTOM_TARGET,
    [PAR_P1_VAL] = DTYPE_0B127,
    [PAR_P2_VAL] = DTYPE_0B127,
    [PAR_SHUFFLE] = DTYPE_0B127,
    [PAR_PATTERN_BEAT] = DTYPE_0B127,
    [PAR_PATTERN_NEXT] = DTYPE_MENU|(MENU_NEXT_PATTERN<<4),
    [PAR_TRACK_LENGTH] = DTYPE_1B128,
    [PAR_POS_X] = DTYPE_0B127,
    [PAR_POS_Y] = DTYPE_0B127,
    [PAR_FLUX] = DTYPE_0B127,
    [PAR_SOM_FREQ] = DTYPE_0B127,
    [PAR_TRACK_ROTATION] = DTYPE_1B16,
    [PAR_TRACK_SCALE] = DTYPE_MENU|(MENU_TRACK_SCALE<<4),
    [PAR_TRACK_MIDI_CHAN] = DTYPE_1B16,
    [PAR_TRACK_MIDI_NOTE] = DTYPE_NOTE_NAME,
    /*
     * Per-track play mode (S078 §4.1).
     *
     * Why DTYPE_0B127 and not a new dtype: all sixteen DTYPE_* nibble values
     * are already assigned and the packed dtype byte has no spare nibble, so a
     * new enum value would wrap in the (dtype & 0x0f) extraction used by every
     * Menu formatter. The 0..5 play-mode name/clamp is instead applied by
     * static-param special cases in va_formatValue3(), menu_formatCellValue3(),
     * menu_clampCellValue(), and the menu_repaintGeneric() edit painter, all
     * keyed on MENU_CELL_STATIC + PAR_TRACK_PLAY_MODE.
     */
    [PAR_TRACK_PLAY_MODE] = DTYPE_0B127,
    [PAR_BPM] = DTYPE_0B255,
    [PAR_MIDI_CHAN_1] = DTYPE_1B16,
    [PAR_MIDI_CHAN_2] = DTYPE_1B16,
    [PAR_MIDI_CHAN_3] = DTYPE_1B16,
    [PAR_MIDI_CHAN_4] = DTYPE_1B16,
    [PAR_MIDI_CHAN_5] = DTYPE_1B16,
    [PAR_MIDI_CHAN_6] = DTYPE_1B16,
    [PAR_EXT_SYNC] = DTYPE_MENU|(MENU_EXT_SYNC<<4),
    [PAR_FOLLOW] = DTYPE_ON_OFF,
    [PAR_QUANTISATION] = DTYPE_MENU|(MENU_SEQ_QUANT<<4),
    [PAR_SCREENSAVER_ON_OFF] = DTYPE_ON_OFF,
    [PAR_MIDI_MODE] = DTYPE_MENU|(MENU_MIDI<<4),
    [PAR_MIDI_CHAN_7] = DTYPE_1B16,
    [PAR_MIDI_ROUTING] = DTYPE_MENU|(MENU_MIDI_ROUTING<<4),
    [PAR_MIDI_FILT_TX] = DTYPE_MENU|(MENU_MIDI_FILTERING<<4),
    [PAR_MIDI_FILT_RX] = DTYPE_MENU|(MENU_MIDI_FILTERING<<4),
    [PAR_PRESCALER_CLOCK_IN] = DTYPE_MENU|(MENU_PPQ<<4),
    [PAR_PRESCALER_CLOCK_OUT1] = DTYPE_MENU|(MENU_PPQ<<4),
    [PAR_PRESCALER_CLOCK_OUT2] = DTYPE_MENU|(MENU_PPQ<<4),
    [PAR_TRIG_GATE_MODE] = DTYPE_ON_OFF,
    [PAR_BAR_RESET_MODE] = DTYPE_ON_OFF,
    [PAR_MIDI_CHAN_GLOBAL] = DTYPE_1B16,
    [PAR_OSC_WAVE_INTERP] = DTYPE_ON_OFF,
    /*
     * S080 E6/F10/G and P2: BAR overlay, scene-global, chain and loopable
     * dtypes.
     *
     * Why DTYPE_0B127 and not DTYPE_MENU: all 16 DTYPE_MENU table ids and all
     * 16 DTYPE_* nibbles are already used. The overlay trigger-type names,
     * scene division/action names, chain condition/next names and their clamp
     * domains are applied by static-param special cases keyed on the PAR_ id
     * (the S078 run-mode precedent). PAR_PERF_NOTE_* render def or a note name.
     * PAR_TRACK_LOOPABLE and PAR_TRACK_AUTO_SMOOTH (S081 P2, rmp) are
     * ordinary on/off cells.
     */
    [PAR_PERF_BTN_LT] = DTYPE_0B127,
    [PAR_PERF_NOTE_LT] = DTYPE_0B127,
    [PAR_PERF_BTN_RT] = DTYPE_0B127,
    [PAR_PERF_NOTE_RT] = DTYPE_0B127,
    [PAR_SCENE_CHANGE_DIV] = DTYPE_0B127,
    [PAR_SCENE_QUEUE_DIV] = DTYPE_0B127,
    [PAR_SCENE_QUEUE_ACTION] = DTYPE_0B127,
    [PAR_CHAIN_COND1] = DTYPE_0B127,
    [PAR_CHAIN_NEXT1] = DTYPE_0B127,
    [PAR_CHAIN_COND2] = DTYPE_0B127,
    [PAR_CHAIN_NEXT2] = DTYPE_0B127,
    [PAR_TRACK_LOOPABLE] = DTYPE_ON_OFF,
    [PAR_TRACK_AUTO_SMOOTH] = DTYPE_ON_OFF,
    /* S083 follow-up: pv</pv> hold the packed roll-rhythm byte, like
     * PAR_STEP_RHYTHM (menu_paramIsRollRhythm()). */
    [PAR_PERF_VEL_LT] = DTYPE_0B255,
    [PAR_PERF_VEL_RT] = DTYPE_0B255,
    /* S104 P1: omn is G's twin (0 off, 1..16; the off name and the clamp are
     * static-param special cases in menu_getMidiStaticName() and the static
     * clamp, as for PAR_MIDI_CHAN_GLOBAL). */
    [PAR_MIDI_CHAN_OMNI] = DTYPE_1B16,
    /* S104 P1: the BPM's hundredths; no cell shows it (DJ mode writes it,
     * clamped to 0..99 there and on settings load). */
    [PAR_BPM_FINE] = DTYPE_0B127,
    /* S106 P4: the STEP track page's sus cell (off/on). */
    [PAR_TRACK_SUSTAIN] = DTYPE_ON_OFF,
    /* S106 P7 (SD9): the Generator page; labels and values come from the
     * registry (menu.c "Generator page cells"). */
    [PAR_GEN_TYPE]   = (uint8_t)(DTYPE_0B127 | (DTYPE_TAG_GEN_TYPE << 4)),
    [PAR_GEN_FIELD0] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 0u) << 4)),
    [PAR_GEN_FIELD1] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 1u) << 4)),
    [PAR_GEN_FIELD2] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 2u) << 4)),
    [PAR_GEN_FIELD3] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 3u) << 4)),
    [PAR_GEN_FIELD4] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 4u) << 4)),
    [PAR_GEN_FIELD5] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 5u) << 4)),
    [PAR_GEN_FIELD6] = (uint8_t)(DTYPE_0B127 | ((DTYPE_TAG_GEN_FIELD0 + 6u) << 4)),
    [PAR_GEN_ATO]    = DTYPE_ON_OFF,
    /* S106 P9: the aux field (Step Multiple), named by gen_fieldText3(). */
    [PAR_GEN_AUX]    = (uint8_t)(DTYPE_0B127 | (DTYPE_TAG_GEN_AUX << 4)),
};

/* -----------------------------------------------------------------------
** valueNames — indexed by NamesEnum
** ----------------------------------------------------------------------- */
static const Name valueNames[NUM_NAMES] = {
    {SHORT_EMPTY,CAT_EMPTY,LONG_EMPTY},
    {SHORT_COARSE,CAT_OSC,LONG_COARSE},
    {SHORT_FINE,CAT_OSC,LONG_FINE},
    {SHORT_ATTACK,CAT_VELO_EG,LONG_ATTACK},
    {SHORT_DECAY,CAT_VELO_EG,LONG_DECAY},
    {SHORT_DECAY,CAT_PITCH_EG,LONG_DECAY},
    {SHORT_MOD,CAT_PITCH_MOD,LONG_AMOUNT},
    {SHORT_FM_AMNT,CAT_FM,LONG_AMOUNT},
    {SHORT_FREQ,CAT_FM,LONG_FREQ},
    {SHORT_DRIVE,CAT_VOICE,LONG_DRIVE},
    {SHORT_VOL,CAT_VOICE,LONG_VOL},
    {SHORT_PAN,CAT_VOICE,LONG_PAN},
    {SHORT_NOISE,CAT_NOISE,LONG_FREQ},
    {SHORT_MIX,CAT_NOISE_OSC,LONG_MIX},
    {SHORT_REPEAT,CAT_VELO_EG,LONG_REPEAT_CNT},
    {SHORT_FREQ,CAT_FILTER,LONG_FREQ},
    {SHORT_FIL_RESO,CAT_FILTER,LONG_RESONANCE},
    {SHORT_FIL_TYPE,CAT_FILTER,LONG_TYPE},
    {SHORT_MOD_OSC1_FREQ,CAT_MOD_OSC,LONG_FREQ1},
    {SHORT_MOD_OSC2_FREQ,CAT_MOD_OSC,LONG_FREQ2},
    {SHORT_MOD_OSC1_GAIN,CAT_MOD_OSC,LONG_GAIN1},
    {SHORT_MOD_OSC2_GAIN,CAT_MOD_OSC,LONG_GAIN2},
    {SHORT_FREQ,CAT_LFO,LONG_FREQ},
    {SHORT_MOD,CAT_LFO,LONG_AMOUNT},
    {SHORT_WAVE,CAT_LFO,LONG_WAVE},
    {SHORT_DEST,CAT_LFO,LONG_DEST_PARAM},
    {SHORT_SYNC,CAT_LFO,LONG_CLOCKSYNC},
    {SHORT_RETRIGGER,CAT_LFO,LONG_RETRIGGER},
    {SHORT_OFFSET,CAT_LFO,LONG_OFFSET},
    {SHORT_VOICE,CAT_LFO,LONG_DEST_VOICE},
    {SHORT_SLOPE,CAT_VELO_EG,LONG_SLOPE},
    {SHORT_DECAY1,CAT_VELO_EG,LONG_DECAY_CLOSED},
    {SHORT_DECAY2,CAT_VELO_EG,LONG_DECAY_OPEN},
    {SHORT_WAVE,CAT_OSC,LONG_WAVE},
    {SHORT_WAVE,CAT_TRANS,LONG_WAVE},
    {SHORT_VOL,CAT_TRANS,LONG_VOL},
    {SHORT_FREQ,CAT_TRANS,LONG_FREQ},
    {SHORT_EQ_GAIN,CAT_EQ,LONG_GAIN},
    {SHORT_EQ_FREQ,CAT_EQ,LONG_FREQ},
    /* S103 P3 A4: SHORT_ROLL ("rol") removed; the identical SHORT_ROLL_RATE */
    {SHORT_ROLL_RATE,CAT_PATTERN,LONG_ROLLRATE},
    {SHORT_MORPH,CAT_SOUND,LONG_MORPH},
    {SHORT_VELOCITY,CAT_STEP,LONG_VELOCITY},
    {SHORT_NOTE,CAT_STEP,LONG_NOTE},
    {SHORT_PROBABILITY,CAT_STEP,LONG_PROBABILITY},
    {SHORT_STEP,CAT_STEP,LONG_NUMBER},
    {SHORT_LENGTH,CAT_PATTERN,LONG_LENGTH},
    {SHORT_STEP,CAT_EUKLID,LONG_STEPS},
    {SHORT_ROTATION,CAT_EUKLID,LONG_ROTATION},
    {SHORT_BPM,CAT_GLOBAL,LONG_TEMPO},
    {SHORT_SYNC,CAT_GLOBAL,LONG_EXTERNAL_SYNC},
    {SHORT_CHANNEL,CAT_VOICE,LONG_MIDI_CHANNEL},
    {SHORT_OUT,CAT_VOICE,LONG_AUDIO_OUT},
    /* S075 PERF `fxm`: Scene-owned Effect Morph (was global `srt`). */
    {SHORT_EFFECT_MORPH,CAT_SCENE,LONG_EFFECT_MORPH},
    {SHORT_REPEAT,CAT_PATTERN,LONG_REPEAT_CNT},
    {SHORT_NXT,CAT_PATTERN,LONG_NEXT_PAT},
    /* S103 P3 A3: SHORT_MODE ("mod") removed; the identical SHORT_MOD */
    {SHORT_MOD,CAT_OSC,LONG_MODE},
    {SHORT_VOL,CAT_OSC,LONG_VOL},
    {SHORT_DRIVE,CAT_FILTER,LONG_DRIVE},
    {SHORT_DEST,CAT_VELOCITY,LONG_DEST_PARAM},
    {SHORT_FM_AMNT,CAT_VELOCITY,LONG_AMOUNT},
    {SHORT_VOL,CAT_VELOCITY,LONG_VOLUME_MOD},
    {SHORT_FETCH,CAT_PARAMETER,LONG_FETCH},
    {SHORT_FOLLOW,CAT_SEQUENCER,LONG_FOLLOW},
    {SHORT_QUANT,CAT_SEQUENCER,LONG_QUANTISATION},
    {SHORT_TRACK,CAT_SEQUENCER,LONG_AUTOMATION_TRACK},
    {SHORT_DEST,CAT_SEQUENCER,LONG_AUTOMATION_DEST},
    {SHORT_VALUE,CAT_SEQUENCER,LONG_AUTOMATION_VAL},
    {SHORT_SHUFFLE,CAT_SEQUENCER,LONG_SHUFFLE},
    {SHORT_SCREEN_SAVER,CAT_GLOBAL,LONG_SCREENSAVER},
    {SHORT_EMPTY,CAT_EMPTY,LONG_EMPTY},   /* TEXT_SKIP */
    {SHORT_X,CAT_GENERATOR,LONG_X},
    {SHORT_Y,CAT_GENERATOR,LONG_Y},
    {SHORT_FLUX,CAT_GENERATOR,LONG_FLUX},
    {SHORT_FREQ,CAT_GENERATOR,LONG_FREQ},
    {SHORT_MIDI,CAT_MIDI,LONG_MODE},
    {SHORT_MIDI_ROUTING,CAT_MIDI,LONG_MIDI_ROUTING},
    {SHORT_MIDI_FILT_TX,CAT_MIDI,LONG_MIDI_FILT_TX},
    {SHORT_MIDI_FILT_RX,CAT_MIDI,LONG_MIDI_FILT_RX},
    {SHORT_TRIGGER_IN,CAT_TRIGGER,LONG_TRIGGER_IN},
    {SHORT_TRIGGER_OUT1,CAT_TRIGGER,LONG_TRIGGER_OUT1},
    {SHORT_TRIGGER_OUT2,CAT_TRIGGER,LONG_TRIGGER_OUT2},
    /* S103 P3 A3: as above (SHORT_MODE -> SHORT_MOD) */
    {SHORT_MOD,CAT_TRIGGER,LONG_TRIGGER_GATE_MODE},
    {SHORT_BAR_RESET_MODE,CAT_SEQUENCER,LONG_BAR_RESET_MODE},
    {SHORT_CHANNEL,CAT_MIDI,LONG_MIDI_CHANNEL},
    {SHORT_CPU_USE,CAT_GLOBAL,LONG_CPU_USE_TIME},
    {SHORT_OSC_INTERP,CAT_GLOBAL,LONG_OSC_INTERP},
    {SHORT_SCALE,CAT_PATTERN,LONG_SCALE},
    {SHORT_VOICE1_MORPH,CAT_VOICE,LONG_VOICE1_MORPH},
    {SHORT_VOICE2_MORPH,CAT_VOICE,LONG_VOICE2_MORPH},
    {SHORT_VOICE3_MORPH,CAT_VOICE,LONG_VOICE3_MORPH},
    {SHORT_VOICE4_MORPH,CAT_VOICE,LONG_VOICE4_MORPH},
    {SHORT_VOICE5_MORPH,CAT_VOICE,LONG_VOICE5_MORPH},
    {SHORT_VOICE6_MORPH,CAT_VOICE,LONG_VOICE6_MORPH},
    /* Read-only active-Scene Pattern pool occupancy widget. */
    {SHORT_PAT_STORE_USE,CAT_PATTERN,LONG_PAT_STORE_USE},
    /* Requested `ats` / Global / `AutoSave` metadata triplet. */
    {SHORT_AUTOSAVE,CAT_GLOBAL,LONG_AUTOSAVE},
    /* S074 bus compressor: cmp/cam/ctm/csc, Scene, BusComp.. */
    {SHORT_BUS_COMP_MODE,CAT_SCENE,LONG_BUS_COMP_MODE},
    {SHORT_BUS_COMP_AMOUNT,CAT_SCENE,LONG_BUS_COMP_AMOUNT},
    {SHORT_BUS_COMP_TIME,CAT_SCENE,LONG_BUS_COMP_TIME},
    {SHORT_BUS_COMP_SIDECHAIN,CAT_SCENE,LONG_BUS_COMP_SIDECHAIN},
    {SHORT_BUS_COMP_GR,CAT_SCENE,LONG_BUS_COMP_GR},
    /* S078 per-track run mode: run / Track / RunMode (S078 P4 relabel). */
    {SHORT_PLAY_MODE,CAT_TRACK,LONG_PLAY_MODE},
    /* S079 step specials: cdn/tim/rol/rtm/rfl on the STEP page (S099 P3: rfl
     * shows as fil, Step Fill, on the first step screen). S106 P4: they show
     * as rlt "Step" "Roll/Trg" and len "Step" "% Length". */
    {SHORT_CONDITION,CAT_STEP,LONG_CONDITION},
    {SHORT_MICROTIMING,CAT_STEP,LONG_MICROTIMING},
    {SHORT_ROLL_RATE,CAT_STEP,LONG_ROLL_RATE},
    {SHORT_ROLL_RHYTHM,CAT_VELOCITY,LONG_ROLL_RHYTHM},
    {SHORT_ROLL_FILL,CAT_STEP,LONG_ROLL_FILL},
    /* S080 E5/F2/G10: BAR overlay, scene globals, and chain display names.
     * Order MUST match the TEXT_ enum append order in menu.h. */
    {SHORT_PERF_BTN_LT,CAT_PERFORMANCE,LONG_PERF_BTN_LT},
    {SHORT_PERF_NOTE_LT,CAT_PERFORMANCE,LONG_PERF_NOTE_LT},
    {SHORT_PERF_BTN_RT,CAT_PERFORMANCE,LONG_PERF_BTN_RT},
    {SHORT_PERF_NOTE_RT,CAT_PERFORMANCE,LONG_PERF_NOTE_RT},
    {SHORT_SCENE_CHANGE_DIV,CAT_SCENE,LONG_SCENE_CHANGE_DIV},
    {SHORT_SCENE_QUEUE_DIV,CAT_SCENE,LONG_SCENE_QUEUE_DIV},
    {SHORT_SCENE_QUEUE_ACTION,CAT_SCENE,LONG_SCENE_QUEUE_ACTION},
    {SHORT_CHAIN_COND1,CAT_CHAIN,LONG_CHAIN_COND1},
    {SHORT_CHAIN_NEXT1,CAT_CHAIN,LONG_CHAIN_NEXT1},
    {SHORT_CHAIN_COND2,CAT_CHAIN,LONG_CHAIN_COND2},
    {SHORT_CHAIN_NEXT2,CAT_CHAIN,LONG_CHAIN_NEXT2},
    /* S080 P2 Defect 8a: lop / Track / Loopable on the STEP track page. */
    {SHORT_TRACK_LOOPABLE,CAT_TRACK,LONG_TRACK_LOOPABLE},
    /* S081 P2 automation ramp on the STEP track page; S083 follow-up (user
     * 2026-10-22): `rmp` / Automtn / Ramp (was asm / Track / Automtn). */
    {SHORT_TRACK_AUTO_SMOOTH,CAT_AUTOMATION,LONG_TRACK_AUTO_SMOOTH},
    /* S083 follow-up: TEXT_TRACK_NOTE, the track MIDI note `nte` ("Track
     * Note"); the step-special note keeps TEXT_NOTE (category Step). */
    {SHORT_NOTE,CAT_TRACK,LONG_NOTE},
    /* S083 follow-up: SHIFT+REC overlay roll rhythm pv</pv>. */
    {SHORT_PERF_VEL_LT,CAT_PERFORMANCE,LONG_PERF_VEL_LT},
    {SHORT_PERF_VEL_RT,CAT_PERFORMANCE,LONG_PERF_VEL_RT},
    /* S104 P1: TEXT_MIDI_CHAN_OMNI. */
    {SHORT_OMN,CAT_MIDI,LONG_OMNI_CH},
    /* S106 P4: TEXT_TRACK_SUSTAIN, `sus` / Track / Sustain (the Colloid
     * descriptor pool's sus and Sustain strings, plan §4.6). */
    {SHORT_SUS,CAT_TRACK,LONG_SUSTAIN},
    /* S106 P7: TEXT_GEN_TYPE `gen` / Generatr / Type; TEXT_GEN_FIELD is a
     * placeholder (the registry names each field cell); TEXT_GEN_ATO `ato` /
     * Generatr / ReadAuto. */
    {SHORT_GEN,CAT_GENERATOR,LONG_TYPE},
    {SHORT_GEN,CAT_GENERATOR,LONG_TYPE},
    {SHORT_ATO,CAT_GENERATOR,LONG_READ_AUTO},
};

/* -----------------------------------------------------------------------
** State — exact match to original
** ----------------------------------------------------------------------- */
static uint8_t menuIndex = 0;
/*
 * Current four-parameter screen for each voice SELECT sub-page.
 *
 * Static menu pages still use menuIndex parameter bits 0..3 and 4..7 as the
 * old two-screen model. Voice pages can now expose up to sixteen instrument
 * descriptor cells per SELECT button, so the selected screen lives outside
 * menuIndex and is remembered per sub-page. It intentionally survives voice
 * page and mode changes; pressing a SELECT button while already in VOICE mode
 * is the only normal action that resets a different sub-page to screen 0 or
 * advances the same sub-page to the next screen.
 */
static uint8_t menu_voiceSubPageScreen[NUM_SUB_PAGES];

/*
 * Effect-page voice mix overlay record (S075 F2-F; +4 B SRAM1, approved
 * F2-Q5).
 *
 * What: while SHIFT+TRACK holds a VOICE mix screen over the Effect page, this
 * saves the Effect menu position/edit mode and the replaced mix screen. Why:
 * the overlay swaps page state directly so menu_switchPage() does not clear
 * Effect LEDs, hold state or Morph view. Lifetime: begin to end, or a real
 * menu_switchPage() that abandons the overlay. The flags also latch Effect
 * service actions until the Effect page returns.
 */
#define MENU_FX_OVERLAY_ACTIVE     0x01u
#define MENU_FX_OVERLAY_REPAIR     0x02u
#define MENU_FX_OVERLAY_EXIT_EDIT  0x04u
typedef struct {
    uint8_t flags;
    uint8_t fx_menu_index;
    uint8_t fx_edit_mode;
    uint8_t mix_screen;
} menu_fx_voice_mix_overlay_t;
static menu_fx_voice_mix_overlay_t menu_fxVoiceMixOverlay;

/*
 * STEP automation editor state (+5 B static Menu state).
 *
 * What: the selected automation page, DELETE/CLEAR action, activation flag,
 * five-item cursor, and number-lock mode for the custom SEQ sub-page-1
 * renderer. Why: the normal eight-cell menu table no longer owns the retired
 * P1/P2 controls; PatternData owns the list while Menu retains only this
 * transient cursor/mode state. Inputs/outputs: navigation, encoder, and
 * endless-pot handlers update these bytes and the renderer reads them.
 * Lifetime: foreground Menu session only; state resets on active-step, track,
 * or page-context changes. Cost: 5 B static SRAM. Affiliate: pat_* automation
 * CRUD.
 */
static uint8_t menu_stepAutoPageIndex = 0u;
static uint8_t menu_stepAutoDeleteMode = 0u;
static uint8_t menu_stepAutoActive = 0u;
static uint8_t menu_stepAutoCursor = 0u;
static uint8_t menu_stepAutoNumberLocked = 0u;
/*
 * Current STEP automation VOI category (+1 B transient Menu state).
 *
 * Inputs: field-1 category changes and valid target rows. Output: field-2
 * movement from the D17 off sentinel knows whether to walk a voice descriptor
 * table, the Scene target table, or the empty Phase-5 fx namespace. Values
 * 0..5 are voices 1..6, 6 is `scn`, and 7 is `fx`; it owns no Pattern data.
 * Affiliate: menu_stepAutomationEdit() and menu_repaintStepAutomation().
 */
static uint8_t menu_stepAutoCategory = 0u;

/*
 * VOICE held-step automation overlay state (exactly 46 B static SRAM).
 *
 * What: Menu-owned foreground state for held-step selection, the asynchronous
 * 128-step Pattern search, four CGRAM marker slots, one shared underline
 * debounce timestamp/mask, and four bytes of working values that cache the
 * parameter-domain edit value between consecutive pot/encoder detents. Held
 * step order is newest-first; each displayed parameter resolves its own exact
 * canonical target against that order.
 * Why: the overlay spans button, LCD, LED, and PatternData interactions, while
 * no ISR may touch its state. The working-value cache avoids re-resolving the
 * held value and re-reading Pattern storage between consecutive encoder
 * detents, keeping edit responsiveness consistent with the normal parameter
 * edit path. Inputs are the raw SEQ held mask, VOICE context, foreground
 * service ticks, and successful Pattern writes. Outputs are display marker
 * bytes, CGRAM definitions, step LEDs, and Pattern pool mutations.
 * Affiliates: buttonHandler_seqHeldMask(), buttonHandler_visibleStep(),
 * pat_readStepAutomations(), patSvc_writeStepAutomation(), lcd_underlineGlyph(),
 * led_updateAutomationStepView(), and time_sysTick.
 * Budget: 20 B held + 13 B search + 5 B CGRAM + 3 B debounce + 4 B working
 * + 1 B PERF per-voice morph mask.
 * Approved on 2026-09-15 (40 B), extended +4 B for working values, extended
 * +1 B for the Scene-target search mask in S070 remediation, and extended
 * +1 B for the PERF per-voice morph presence mask in S077 P6.
 *
 * Effect-page sharing (S074, +0 B): the Effect page (SHIFT+PERF) reuses the
 * 13 search bytes for its seven-track automation-presence search, and the
 * 5 CGRAM bytes for its markers (the CGRAM bytes have been shared since
 * S072 through menu_applyEffectMarkers()). The pages are mutually exclusive
 * and every entry to either page restarts the search, so a result never
 * crosses pages; va_searchRestart() selects the page's scan geometry. The
 * held, debounce, and working-value bytes remain VOICE-only (the Effect SEQ
 * hold lives in menuEffects.c).
 *
 * PERF-page sharing (S077 P6, +1 B): the PERF page uses the same held/search
 * machinery but needs independent per-voice morph presence, which the
 * single-slot va_searchSceneMask cannot express, so it adds one dedicated
 * mask byte (va_searchPerfMorphMask). The page is mutually exclusive with
 * VOICE/Effect and every PERF entry restarts the search.
 *
 * STEP-page sharing (S078 P2 §B held overlay, S078 P3 search, +0 B): the
 * SEQ_PAGE track-settings view reuses the held/marker/debounce/working-value
 * bytes for its held-step overlay and the 13 search bytes for an active-track
 * search of the three track timing targets (length, scale, shuffle), whose
 * result is VA_SEARCH_SCENE_TRACK_BIT(0..2) in va_searchSceneMask. SEQ_PAGE is
 * mutually exclusive with the VOICE, Effect and PERF pages, and every SEQ
 * entry from another page restarts the search (menu_switchPage()). S078 P3
 * removed the former 1 B STEP presence byte, whose only reader was
 * unreachable.
 */
static uint16_t va_heldMask = 0u;
static uint8_t va_heldOrder[16];
static uint8_t va_heldCount = 0u;
static uint8_t va_overlayActive = 0u;

static uint8_t va_searchTrack = 0u;
static uint8_t va_searchPattern = 0u;
static uint8_t va_searchCursor = 0u;
static uint8_t va_searchComplete = 0u;
static uint8_t va_searchTargetMask[8];
/*
 * Pattern-wide automation-presence search (13 B with va_searchSceneMask).
 *
 * va_searchPattern: the Pattern the result belongs to (menu_shownPattern at
 *   restart); a mismatch restarts the search.
 * va_searchTrack: VOICE pages - the scanned track (menu_activeVoice at
 *   restart; a mismatch restarts). Effect page - the 0..6 track cursor of the
 *   seven-track scan (S074).
 * va_searchCursor: next step 0..127 on va_searchTrack; NUM_STEPS on the last
 *   track to scan means every step has been read.
 * va_searchComplete: nonzero once the search has read every step; markers
 *   use the masks only then, so a partial result never shows.
 * va_searchTargetMask[8]: one bit per local 0..63 - the VOICE slot's
 *   descriptor index, or the Effect local of block-7 target 448 + local.
 * Writers: va_searchRestart(), va_scanService(),
 * va_searchRecordEffectTarget(), and (VOICE held-step writes)
 * va_writeAutomationFromKnob(). Readers: va_applyVoiceMarkers() and
 * menu_effectCellAutomated().
 */
/*
 * Pattern-wide Scene-target automation search result (+1 B static SRAM).
 *
 * What: on VOICE pages, one bit each for the Voice Morph, Audio Out, and FX
 * Send targets of the active VOICE slot; on the Effect page (S074), one bit
 * for the Scene Effect Morph target `fxm` (ID 404), shown on the `mrp` cell;
 * on the STEP track-settings page (SEQ_PAGE, S078 P3), one bit each for the
 * track length, scale, and shuffle targets of the active track
 * (VA_SEARCH_SCENE_TRACK_BIT(0..2)), shown on the `len`/`scl`/`shf` cells.
 * Why: Scene target IDs occupy block 6 (384..447) and cannot be represented
 * by va_searchTargetMask[], whose bits are locals 0..63. Inputs:
 * va_scanService() entries (VOICE and SEQ: the active track; Effect: all
 * tracks). Outputs: va_applyVoiceMarkers(), menu_effectCellAutomated(), and
 * sa_applyTrackMarkers() underline the matching name after the bounded search
 * completes. Lifetime: the current search context; cleared by
 * va_searchRestart(). Affiliates: sceneModTarget_descriptor(),
 * va_sceneSearchBitForCell(), va_seqTrackSearchBit().
 */
#define VA_SEARCH_SCENE_VOICE_MORPH_BIT 0x01u
/* 0x02 was the audio-out bit (S106 P7, D1: no longer automatable). */
#define VA_SEARCH_SCENE_FX_SEND_BIT     0x04u
/* Effect page only: `fxm` Pattern automation for the `mrp` cell (S074). */
#define VA_SEARCH_SCENE_EFFECT_MORPH_BIT 0x08u
/*
 * SEQ_PAGE only: Pattern automation of the active track's timing targets
 * (S078 P3).
 *
 * What: one bit per automatable SEQ subpage-0 cell, in cell order: cell 0
 * `len` = 0x10, cell 1 `scl` = 0x20, cell 2 `shf` = 0x40. Why: the STEP
 * track-settings page underlines a parameter name when its target is stored
 * anywhere on the shown track (S074 rule: the underline reports stored data),
 * and these block-6 Scene targets (405..425) have no place in
 * va_searchTargetMask[]. The bits sit above the VOICE (0x01..0x04) and Effect
 * (0x08) bits, so a stale cross-page result can never alias a STEP cell,
 * although every page entry restarts the search anyway. Input: a SEQ
 * subpage-0 cell position 0..2 (callers guarantee the range by first
 * resolving a valid target through menu_seqCellToTrackTarget() or
 * va_seqTrackSearchBit()). Output: the bit mask for va_searchSceneMask.
 * Accessors: va_seqTrackSearchBit() (set and clear predicate),
 * sa_writeAutomationFromKnob() (immediate set on a held write),
 * sa_applyTrackMarkers() (reader). Affiliates: va_scanService(),
 * menu_automationTargetCleared().
 */
#define VA_SEARCH_SCENE_TRACK_BIT(cell) ((uint8_t)(0x10u << (cell)))
static uint8_t va_searchSceneMask = 0u;

/*
 * Per-voice morph presence mask for PERF mode (S077 P6).
 *
 * What: bits 0..5 report voice morph automation for voices 0..5; bit 6
 * reports effect morph automation from Pattern data. Set by va_scanService()
 * in PERF mode, cleared by va_searchRestart(). Consumed by
 * menu_applyPerfMarkers(). FX-sequence morph locks are checked separately by
 * menu_applyPerfMarkers() through menuEffects_cellSeqLocked().
 * Why: the shared va_searchSceneMask holds only one voice slot's morph bit
 * (the viewed voice), so PERF needs independent per-voice presence to mark all
 * six morph names plus the effect morph name. Inputs: Pattern automation
 * entries read in PERF mode. Outputs: menu_applyPerfMarkers() name underlines.
 * Lifetime: the current search context; cleared by va_searchRestart().
 * Affiliates: VA_SEARCH_SCENE_VOICE_MORPH_BIT, va_scanService(),
 * menu_automationTargetCleared(), menu_applyPerfMarkers().
 */
#define VA_PERF_MORPH_EFFECT_BIT 0x40u
static uint8_t va_searchPerfMorphMask = 0u;

static uint8_t va_cgramBase[4];
static uint8_t va_cgramValid = 0u;

static uint16_t va_lastEditTick = 0u;
static uint8_t va_underlineSuppressed = 0u;

/* Parameter-domain working-value cache: preserves the exact edit value between
 * consecutive pot/encoder edits instead of re-reading a quantized storage
 * value. Valid when the corresponding upper-nibble bit in
 * va_underlineSuppressed is set (bit 4..7 = validity, bit 0..3 = underline
 * suppression). The underline suppression clears on debounce expiry (100 ms)
 * to let markers reappear; validity persists so the display keeps showing the
 * working value until the held mask changes or the overlay exits. */
static uint8_t va_workingValue[4];

_Static_assert(
    sizeof(va_heldMask) + sizeof(va_heldOrder) + sizeof(va_heldCount) +
    sizeof(va_overlayActive) + sizeof(va_searchTrack) +
    sizeof(va_searchPattern) + sizeof(va_searchCursor) +
    sizeof(va_searchComplete) + sizeof(va_searchTargetMask) +
    sizeof(va_searchSceneMask) +
    sizeof(va_searchPerfMorphMask) +
    sizeof(va_cgramBase) + sizeof(va_cgramValid) +
    sizeof(va_lastEditTick) + sizeof(va_underlineSuppressed) +
    sizeof(va_workingValue) == 46u,
    "S077 VOICE/PERF overlay state must remain exactly 46 bytes");

/* Declared here so a CGRAM/DDRAM transaction can retire a Load/Save hardware
 * cursor before redefining slots; the initialized definitions live beside
 * sendDisplayBuffer(). */
static uint8_t cur_want_on;
static uint8_t cur_hw_on;

/* Defined with the endless-pot service state below; the overlay write helper
 * needs the same coalesced repaint flag before that definition is reached. */
extern volatile uint8_t menu_knobs_dirty;

uint16_t menu_currentPresetNr[NUM_PRESET_LOCATIONS];
uint8_t menu_shownPattern = 0;
uint8_t menu_currentBar = 0;
uint8_t menu_muteModeActive = 0;

char currentDisplayBuffer[2][16];
char editDisplayBuffer[2][17];

uint8_t menu_activePage  = 0;
uint8_t menu_activeVoice = 0;
uint8_t menu_playedPattern = 0;

static uint8_t menu_instrumentLoadActive = 0u;
static uint8_t menu_instrumentLoadSlot = 0u;
static instrument_type_t menu_instrumentLoadType = INSTRUMENT_TYPE_DRM;
static uint8_t menu_instrumentSaveMode = 0u;
/*
 * Menu retains only session coordinates and dirty state; its strings live in
 * filesystem.c's single 81-byte identity block.
 *
 * Why: keeping a seven-row Menu scratch alongside that block would violate the
 * one-copy name contract after `.hcindex` replaces the shared 9,000-byte cache.
 * Inputs/outputs: helpers below borrow/set fixed filesystem identity rows.
 * Affiliates: HCNAMES entry/update and Kit/Instrument/Scene Save rendering.
 */
static uint8_t menu_residentNameScratchScene =
    MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;
static uint8_t menu_residentNameScratchValid = 0u;
static uint16_t menu_residentNameDirtySceneMask = 0u;
/*
 * One operation-scoped Scene identity for top-level Scene Load/Save.
 *
 * What: holds exactly one eight-character row copied from `/.hcnames` before
 * `/Scene/.hcindex` reuses the general filesystem cache. Why: SceneData no
 * longer duplicates sixteen display names, while Scene Save needs only its
 * current source name to seed the editor. Inputs: selected source Scene at
 * Scene-menu entry or a later SEQ source change. Output: Save character entry
 * copies this cell; no per-Scene Menu cache exists. Affiliates: filesystem
 * resident-Scene-name API and menu_requestSceneEntryName().
 */
static uint8_t menu_sceneResidentNameScratchScene =
    MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;
/* The active Instrument editor/display row inside the seven-name block. */
#define menu_instrumentSaveName \
    filesystem_identityNameMutable((uint8_t)(FS_IDENTITY_INSTRUMENT_ROW_0 + \
                                             menu_instrumentLoadSlot))
/*
 * Instrument Morph browser mode is derived from the destination slot type.
 *
 * baseType is captured from the currently loaded slot when Instrument Load is
 * entered or its destination Scene changes. morphMode is only UI/dispatch
 * state: it inserts the one legal "...Mrp" row after that base type and asks
 * Preset to copy the selected file into the resident morph endpoint instead of
 * replacing the slot.
 */
static instrument_type_t menu_instrumentLoadBaseType = INSTRUMENT_TYPE_DRM;
static uint8_t menu_instrumentLoadMorphMode = 0u;
/* Each active type keeps a 0..999 selection into the one shared name cache. */
static uint16_t menu_instrumentLoadIndex[INSTRUMENT_TYPE_UNKNOWN];
/*
 * Load-menu Scene and Instrument-source state.
 *
 * Kit Load retains a bit for every selected Scene so a future 16-Scene bank
 * can toggle targets before one Kit request. Instrument Load has exactly one
 * destination Scene and begins with the kit-member source; only lower-row
 * encoder movement promotes it to an Instrument/ pool item. Keeping the shown
 * source distinct from the selected type prevents changing type from silently
 * changing sound or replacing the useful "kit <name>" entry display.
 */
static uint16_t menu_kitLoadSceneMask = 0u;
static uint8_t menu_loadSaveSourceScene = 0u;
static uint8_t menu_instrumentLoadScene = 0u;
/*
 * Load:[Bank] child-Scene preview cache.
 *
 * Why: a root Bank slot can exist while containing any subset of Bank-local
 * Scene child folders 00..15. The root Bank browser scan cannot answer that,
 * so Menu requests a per-slot filesystem preview scan as the encoder moves.
 * Inputs are the highlighted Bank slot and filesystem_bankChildSceneMask()
 * after completion. Outputs are SEQ LEDs and the default Bank Load mask. The
 * `valid` flag prevents LEDs from showing stale child bits while a different
 * Bank slot is now selected or still being scanned.
 */
static uint16_t menu_bankLoadPreviewMask = 0u;
static uint16_t menu_bankLoadPreviewSlot = 0u;
static uint8_t menu_bankLoadPreviewValid = 0u;
/*
 * Bank page state (+3 B SRAM1, S082 B2).
 *
 * What: the content mask (present and trigger steps) of the previewed Bank
 * slot, beside the existing present mask/slot/valid triple; and one flag byte:
 * Merge for Load, Merge for Save, COPY held, COPY hold threshold reached
 * (other view shown).
 * Why: the Bank LEDs show content, not presence (S082 P0 §4.3); Merge is a
 * per-page toggle on COPY (S1, Q3); the held view needs to know whether the
 * press became a hold.
 * Inputs: menu_bankLoadPreviewComplete(), menu_bankCopyPressed/Released/
 * HoldReached().
 * Outputs: menu_refreshLoadSceneLeds(), menu_bankOperationMasks(), labels.
 * Lifetime: static. Owner: menu.c.
 * Accessors: Bank page helpers in B2.2-B2.12.
 * Affiliates: filesystem_bankChildContentMask(), LED_COPY.
 */
static uint16_t menu_bankPreviewContentMask = 0u;
static uint8_t menu_bankUiFlags = 0u;
#define MENU_BANK_MERGE_LOAD   0x01u
#define MENU_BANK_MERGE_SAVE   0x02u
#define MENU_BANK_COPY_HELD    0x04u
#define MENU_BANK_COPY_PEEK    0x08u
/*
 * Lower-row source of nested Instrument Load.
 *
 * What: KIT is the reversible `kit` row (the session snapshot); POOL is a
 * numbered Instrument/ library row; CHANGE is the `chg` row shown while the
 * selected type differs from the destination slot's resident type and no
 * file of the new type has been loaded yet.
 * Why: a type change has no `kit` snapshot of the new type, so showing `kit`
 * was wrong (S082 item 2). CHANGE names row 000 of the new type and commits it
 * on a click or a positive turn.
 * Inputs/Outputs: written by menu_instrumentLoadStepType(), the lower-row
 * encoder handler and the apply completion; read by the renderer and the
 * deferred-selection dispatcher.
 * Accessors: menu_repaintLoadSavePage(), menu_handleLoadSaveMenu(),
 * menu_tickInstrumentApply(), menu_pollPresetStatus().
 * Affiliates: menu_instrumentLoadCommitChange(),
 * menu_instrumentLoadKitRowAvailable(). No storage change (enum value).
 */
typedef enum {
    MENU_INSTRUMENT_SOURCE_KIT = 0,
    MENU_INSTRUMENT_SOURCE_POOL,
    MENU_INSTRUMENT_SOURCE_CHANGE
} menu_instrument_source_t;
static menu_instrument_source_t menu_instrumentLoadSource =
    MENU_INSTRUMENT_SOURCE_KIT;
static instrument_type_t menu_instrumentLoadShownType = INSTRUMENT_TYPE_DRM;
static uint16_t menu_instrumentLoadShownIndex = 0u;
/*
 * One Menu-owned identity for the reversible `kit` row.
 *
 * Inputs: copied once from the existing HCNAMES identity row when nested
 * Instrument Load entry captures its snapshot. Output: the `kit` row label
 * remains stable while pool loads update the normal identity row. Why: since
 * S090 the parameters live in Preset's RAM snapshot (pm_instrument_snapshot),
 * which holds no name; this field must never become another name cache or
 * HCNAMES row. Affiliates: preset_captureInstrumentSnapshot(),
 * preset_restoreInstrumentSnapshot() and all voice/type/exit invalidations.
 */
static char menu_instrumentTempName[MENU_INSTRUMENT_SAVE_NAME_LEN + 1u];
static instrument_type_t menu_instrumentTempType = INSTRUMENT_TYPE_UNKNOWN;
static uint8_t menu_instrumentTempValid = 0u;
/*
 * "A snapshot `kit` restore is applying" (S090 P1: meaning narrowed).
 *
 * Inputs: set by menu_restoreInstrumentLoadTemp() when it commits the RAM
 * snapshot and arms the bounded Instrument apply. Output:
 * menu_finishInstrumentApplySession() reads it once when that apply drains,
 * so it can tell the completed restore from a completed pool load without
 * consulting the mutable encoder cursor (Load-number turns stay accepted while
 * an apply drains, so `menu_instrumentLoadSource` may say `kit` when a *pool*
 * apply completes). Before S090 it also tagged the asynchronous `.hctmp`
 * save and load; both are gone. It never classifies AutoSave provenance.
 * Affiliates: menu_restoreInstrumentLoadTemp(), menu_tickInstrumentApply(),
 * menu_finishInstrumentApplySession(), menu_invalidateInstrumentLoadTemp().
 */
static uint8_t menu_instrumentTempOperationPending = 0u;
/*
 * "A `kit` row restore is owed" — resident-versus-snapshot state (+1 B SRAM1).
 *
 * This is deliberately a statement about *data*, not about a call outcome: it
 * means the resident slot currently holds some previewed pool Instrument
 * rather than the retained entry snapshot, so returning the cursor to the
 * `kit` row still has real work to do. It is therefore immune to *why* any one
 * restore attempt failed to post.
 *
 * Inputs: set when a pool preview (normal or Morph) commits over the browsed
 * slot; cleared when a snapshot restore is committed for that slot (S090:
 * menu_restoreInstrumentLoadTemp() clears it as it commits), and at every
 * session boundary through menu_invalidateInstrumentLoadTemp(). Output: three
 * independent places consult it — the pool-to-`kit` crossing, the "already on
 * `kit`" repeat-turn branch, and the idle retry at the top of
 * menu_pollPresetStatus() — so the restore lands whether the user keeps
 * scrolling or stops dead on `kit`.
 *
 * Why it exists: the crossing handler latches menu_instrumentLoadSource to
 * MENU_INSTRUMENT_SOURCE_KIT *before* attempting the restore. If that attempt
 * cannot run — a pool preview the user just scrolled through is still
 * loading or applying, or another apply worker is active (S090: the RAM
 * restore waits for the same idle point the file restore's completion did) —
 * the UI is already "on `kit`" while the parameters were never restored, and
 * every subsequent detent hits the idempotent no-op branch. Playback made this
 * the common case, because a sounding voice lengthens the preview's apply and
 * widens the busy window the crossing lands in. Tracking owed-ness instead of a
 * single call's outcome closes every one of those drop paths with one rule.
 * Affiliates: the nested Instrument Load encoder handler,
 * menu_restoreInstrumentLoadTemp(), menu_invalidateInstrumentLoadTemp(),
 * menu_pollPresetStatus(), and the PRESET_OP_INSTRUMENT_*_LOAD completions.
 * Root-caused and documented in S054_INST_RESTORE_FIX.md.
 */
static uint8_t menu_instrumentKitRestorePending = 0u;
static uint8_t editModeActive = 0;
static uint8_t lastEncoderButton = 0;

#define MENU_CPU_USE_REFRESH_MS 500u
#define MENU_CPU_USE_AVG_SAMPLES 10u
static uint8_t  menu_cpuUseSamples[MENU_CPU_USE_AVG_SAMPLES];
static uint8_t  menu_cpuUseSampleIndex = 0;
static uint8_t  menu_cpuUseSampleCount = 0;
static uint16_t menu_cpuUseSampleSum = 0;
static uint8_t  menu_cpuUseAvgPercent = 0;
static uint16_t menu_cpuUseLastRefresh = 0;

/*
 * Scene-target live display refresh deadline (+2 B static Menu SRAM).
 *
 * What: the last foreground refresh tick for live Scene values. Why: Scene
 * target automation persists across voice retriggers, so the VOICE/mix and
 * PERF displays must repaint while playback changes those retained values.
 * Inputs: time_sysTick and the playback/page guards in
 * menu_sceneLiveRefreshService(). Output: an approximately 8 Hz repaint on
 * relevant pages, never from ISR context. Lifetime: Menu session. Affiliate:
 * menu_serviceRuntimeWidgets() and menu_cellDisplayValue().
 */
#define SCENE_LIVE_REFRESH_INTERVAL_MS 125u
static uint16_t menu_sceneLiveRefreshTick = 0u;

/*
 * Retained active-Scene Pattern pool-use percentage for the Global widget.
 *
 * What: one byte holding the compute-on-entry 0..99 occupancy result. Why:
 * the Global page does not edit Pattern data, so repainting can use this
 * stable snapshot without repeating a packed-bitmap scan. Lifetime: the
 * current Global-page session. RAM owner: Menu, +1 byte SRAM1. Affiliates:
 * pat_poolUsagePercent(), menu_repaintGeneric(), and the read-only guards.
 */
static uint8_t menu_patStoreUsePercent = 0u;

static volatile struct {
    /* Four bits are required now that Pattern is a numbered root type before GLO. */
    unsigned what  :4;
    unsigned state :4;
} menu_saveOptions;

/*
 * Classify the accepted command for stopped-playback acceleration.
 *
 * Inputs: active page, SAVE_TYPE, and nested Instrument-session flag; command
 * and transport are checked by the caller. Output: 1 only for top-level Save
 * Kit/KitMrp/Scene/Bank or Load Scene/Bank; otherwise 0.
 *
 * Why the Instrument guard is mandatory: nested Instrument Save also begins
 * an accepted command while entry commonly resets `what` to SAVE_TYPE_KIT.
 * Page/type alone would misclassify it. Affiliates: policy updater, top-level
 * dispatch, and menu_instrumentSaveRequestSelection().
 */
static uint8_t menu_loadSaveCommandInNoPlaybackScope(void)
{
    if (menu_instrumentLoadActive)
        return 0u;
    if (menu_activePage == SAVE_PAGE) {
        return (uint8_t)(menu_saveOptions.what == SAVE_TYPE_KIT ||
                         menu_saveOptions.what == SAVE_TYPE_KIT_MORPH ||
                         menu_saveOptions.what == SAVE_TYPE_SCENE ||
                         menu_saveOptions.what == SAVE_TYPE_BANK ||
                         menu_saveOptions.what == SAVE_TYPE_PATTERN);
    }
    if (menu_activePage == LOAD_PAGE) {
        return (uint8_t)(menu_saveOptions.what == SAVE_TYPE_SCENE ||
                         menu_saveOptions.what == SAVE_TYPE_BANK ||
                         menu_saveOptions.what == SAVE_TYPE_PATTERN);
    }
    return 0u;
}

/*
 * Enter codec-offline/fast-filesystem state for one eligible command.
 *
 * Inputs: both ownership states must be clear. Output: suspend codec first;
 * only after the authoritative accessor confirms it is fast drain enabled.
 * Existing/failed suspension changes no ownership and schedules no resume.
 *
 * Why: enabling fast drain while audio is live competes with audio; claiming a
 * foreign suspension would later resume hardware Menu did not stop. Transport
 * is unchanged and no Menu state is allocated. Affiliates: codec manager,
 * filesystem setter, Samples' independent owner, and the exit helper.
 */
static void menu_beginNoPlaybackStorage(void)
{
    if (filesystem_fastDrainActive() || audioCodec_isSuspended())
        return;
    audioCodec_suspend();
    if (!audioCodec_isSuspended())
        return;
    filesystem_setFastDrain(1u);
}

/*
 * Leave only S058-owned offline storage state.
 *
 * Input: fastDrainActive is the ownership token; bare codec suspension is not,
 * because Samples has an independent owner. Output: clear fast drain before
 * restarting codec DMA/I2S/PLL; resume only if still suspended. Repeated calls
 * no-op. Why: ordinary scheduling must return before audio demand, and foreign
 * owners must not be resumed. Transport is unchanged. Affiliates: command
 * finish, dynamic restart, entry helper, and Samples.
 */
static void menu_endNoPlaybackStorage(void)
{
    if (!filesystem_fastDrainActive())
        return;
    filesystem_setFastDrain(0u);
    if (audioCodec_isSuspended())
        audioCodec_resume();
}

/*
 * Reconcile command, scope, and transport every Menu pass.
 *
 * Inputs: command-active, exact predicate, seq_isRunning(), and subsystem
 * states. Output: stopped eligible commands enter; running/ineligible/ended
 * commands leave. Stop/start/stop works without a latch or Sequencer change.
 *
 * Why: transport can change through front-panel or MIDI/TIM3 while Menu input
 * is storage-gated. A start must restore audio rather than advance sequencing
 * against frozen DSP. Affiliates: command begin, Menu poll, command finish,
 * and seq_isRunning().
 */
static void menu_updateNoPlaybackStorage(void)
{
    if (!menu_loadSaveCommandActive ||
        !menu_loadSaveCommandInNoPlaybackScope() ||
        seq_isRunning()) {
        menu_endNoPlaybackStorage();
        return;
    }
    menu_beginNoPlaybackStorage();
}

/* -----------------------------------------------------------------------
** Forward declarations (static)
** ----------------------------------------------------------------------- */
static uint8_t has2ndPage(uint8_t menuPage);
static uint8_t menu_voiceAbsolutePositionSelectable(uint8_t subPage,
                                                    uint8_t position);
static uint8_t menu_voiceSubPageScreenExists(uint8_t subPage, uint8_t screen);
static uint8_t menu_voiceFirstSelectableColumn(uint8_t subPage,
                                               uint8_t screen);
static uint8_t checkScrollSign(uint8_t activePage, uint8_t activeParameter);
static void menu_repaintLoadSavePage(void);
static uint8_t menu_loadSaveCursorVisible(void);
static void menu_beginLoadSaveCommand(void);
static void menu_finishLoadSaveCommand(void);
static void menu_paintLoadSaveConfirmation(uint8_t overwrite,
                                           uint8_t selected);
static void menu_repaintGeneric(void);
void sendDisplayBuffer(void);
static void menu_moveToMenuItem(int8_t inc);
static void menu_encoderChangeParameter(int8_t inc);
static void menu_handleLoadSaveMenu(int8_t inc, uint8_t btnClicked);
static void menu_handleLoadSaveKnobDelta(uint8_t knobNr, int8_t delta);
static void menu_loadSaveClearInstrumentVoiceBlinks(void);
static void menu_bankLoadPreviewComplete(void);
static void menu_requestBankChildPreview(uint16_t slot);
static void menu_requestLibraryIndexLoad(uint8_t what);
static void menu_requestSceneEntryName(void);
static void menu_requestSceneIndexAfterName(void);
static uint8_t menu_loadSaveSlotIndexKind(uint8_t what,
                                          fs_library_index_kind_t *kind);
static uint8_t menu_libraryIndexResident(fs_library_index_kind_t kind);
static void menu_instrumentLoadClampIndex(void);
static void menu_instrumentLoadRequestSelection(void);
static void menu_instrumentLoadCommitChange(void);
static uint8_t menu_instrumentLoadKitRowAvailable(void);
static uint8_t menu_prepareInstrumentLoadTemp(void);
static void menu_restoreInstrumentLoadTemp(void);
static void menu_requestInstrumentEntryNames(void);
static void menu_instrumentLoadCopyTypeLabel(char *dest);
static void menu_instrumentLoadRefreshBaseType(uint8_t preserve_selected_type);
static void menu_instrumentLoadStepType(int8_t inc);
static void menu_refreshLoadSceneLeds(void);
static void menu_refreshBackgroundLoadSceneLeds(void);
static void menu_resetLoadSaveSceneSelection(void);
static uint8_t menu_paramIsMorphAmount(uint16_t paramNr);
static uint8_t menu_isLoadSaveSelectionCurrent(void);
static void menu_requestCurrentLoadSaveSelection(uint8_t loadKitOnLoadPage);
static void menu_displayModTargetFull(uint8_t curParmVal);
static void menu_displayModTargetShort(uint8_t curParmVal, char *valueAsText);
static uint8_t getMaxEntriesForMenu(uint8_t menuId);
static void getMenuItemNameForValue(uint8_t menuId, uint8_t curParmVal, char *buf);
static void menu_getLfoPolarityName(uint8_t value, char *buf);
static void menu_getMixFmName(uint8_t value, char *buf);	/* S085 P1 */
static void menu_getPlayModeName(uint16_t value, char *buf);
static void menu_getConditionName(uint16_t value, char *buf);
static void menu_getRollRateName(uint16_t value, char *buf);
static void menu_getRollRhythmName(uint16_t value, char *buf);
static uint16_t menu_rollRhythmStep(uint16_t byte, int32_t delta);

/*
 * Static cells holding a packed roll-rhythm byte (S083 follow-up).
 *
 * What: nonzero for the step special `rtm` (PAR_STEP_RHYTHM) and the
 * SHIFT+REC overlay roll rhythms `pv<`/`pv>` (PAR_PERF_VEL_LT/RT). Why: all
 * three show the N-M/N+M label and step the ordered rhythm list
 * (menu_rollRhythmStep()) instead of raw byte arithmetic, so the display,
 * clamp, encoder and pot paths test this one predicate. Input: static id.
 */
static uint8_t menu_paramIsRollRhythm(uint16_t paramNr)
{
    return (uint8_t)(paramNr == PAR_STEP_RHYTHM ||
                     paramNr == PAR_PERF_VEL_LT ||
                     paramNr == PAR_PERF_VEL_RT);
}
static void menu_endlessPotMappingChanged(void);
static uint8_t menu_cpuUseWidgetVisible(void);
static void menu_formatCpuUsePercent3(char *buf);
static void menu_formatCpuUsePercent4(char *buf);
/* Pattern StoreUse has the same repaint entry points as CPU, but no sampler. */
static uint8_t menu_patStoreUseWidgetVisible(void);
static void menu_formatPatStoreUsePercent3(char *buf);
static void menu_formatPatStoreUsePercent4(char *buf);
static void menu_displayPatStoreUseEdit(void);
/* S095 P4 C5: the bus-compressor readout (same repaint paths as StoreUse). */
static uint8_t menu_busCompGrWidgetVisible(void);
static void menu_busCompGrSample(void);
static void menu_formatBusCompGr3(char *buf);
static void menu_displayBusCompGrEdit(void);
static void menu_formatPresetNumber3(char *dst, uint16_t zero_based_slot);
static void menu_sendEditedParameter(uint16_t paramNr, uint8_t value);
static void setNoteName(uint8_t num, char *buf);
static uint8_t menu_stepAutomationPageActive(void);
static void menu_stepAutomationReset(void);
static void menu_repaintStepAutomation(void);
static uint8_t menu_stepAutomationEdit(uint8_t field, int8_t inc);
static uint8_t menu_stepAutomationHandleKnob(uint8_t knobNr, int8_t delta);
static uint8_t menu_stepAutomationExecuteItem0(void);

typedef enum {
    MENU_CELL_EMPTY = 0,
    MENU_CELL_STATIC,
    MENU_CELL_INSTRUMENT,
    MENU_CELL_KIT_SETTING,
    MENU_CELL_SCENE_SETTING,
    /*
     * Effect page cell (Session 072 step 7). Value, dtype, format, clamp,
     * and commit delegate to menuEffects.c through cell.fx; PARAM cells also
     * set cell.descriptor so the generic descriptor name/dtype code applies.
     */
    MENU_CELL_EFFECT
} menu_cell_kind_t;

typedef enum {
    MENU_KIT_SETTING_NONE = 0,
    MENU_KIT_SETTING_SLOT6_TRACK7_AMP_DECAY,
    /*
     * S104 P1: a Tetrakt on slot 6 shows its four track-7 decays on VOICE7
     * in the tkt_decay_a..d cells (layer = kind - ..._A). Their value is
     * Kit-owned (scene_get/setSlot6Track7Decay()); their automation target is
     * the slot-6 descriptor itself, recorded on track 7's steps and routed by
     * track (seq_drainPendingAutomationTo()).
     */
    MENU_KIT_SETTING_T7_LAYER_A,
    MENU_KIT_SETTING_T7_LAYER_B,
    MENU_KIT_SETTING_T7_LAYER_C,
    MENU_KIT_SETTING_T7_LAYER_D
} menu_kit_setting_kind_t;

typedef enum {
    MENU_SCENE_SETTING_AUDIO_OUT = 0,
    MENU_SCENE_SETTING_FX_SEND_AMOUNT,
    MENU_SCENE_SETTING_FADER_SETTING,
    /*
     * Per-voice Scene Morph amount on the appended VOICE/mix screen.
     *
     * Inputs: the resolved cell carries the zero-based voice slot. Output:
     * normal Menu edits address the retained Scene Morph byte, while held
     * step overlay edits resolve to the matching 384..389 Scene target.
     * Affiliate: sceneModTarget_voiceMorphId().
     */
    MENU_SCENE_SETTING_VOICE_MORPH
} menu_scene_setting_kind_t;

typedef struct {
    menu_cell_kind_t kind;
    uint8_t text_id;
    uint16_t static_param;
    uint8_t kit_setting;
    uint8_t scene_setting;
    uint8_t slot;
    uint8_t descriptor_index;
    /*
     * Bit cell (S096 P1 SD1): b + 1 when this instrument cell shows and edits
     * bit b of its row (the Tetrakt's lon), else 0. Zero by default, so every
     * memset-built cell is an ordinary cell. descriptor_index stays the row:
     * automation, search, held lookup, MIDI Learn, pot clear and live record
     * treat the four bit cells as the one row (plan R5).
     */
    uint8_t bit_plus1;
    const ParamDescriptor *descriptor;
    /* Effect page cell identity; meaningful only for MENU_CELL_EFFECT. */
    menuEffects_cell_t fx;
} menu_cell_t;

/* S104 P1: the layer 0..3 of a Tetrakt track-7 cell, else 0xFF. */
static uint8_t menu_kitSettingT7Layer(const menu_cell_t *cell)
{
    if (!cell || cell->kind != MENU_CELL_KIT_SETTING ||
        cell->kit_setting < MENU_KIT_SETTING_T7_LAYER_A ||
        cell->kit_setting > MENU_KIT_SETTING_T7_LAYER_D)
        return 0xFFu;
    return (uint8_t)(cell->kit_setting - MENU_KIT_SETTING_T7_LAYER_A);
}

/* S080 E6/F10: shared resolver for the overlay/scene-global static names. */
static uint8_t menu_getS080StaticName(const menu_cell_t *cell,
                                      uint16_t value, char *buf);
/* S083: cell MIDI target (defined with menu_paramVisible()). */
static uint8_t menu_cellMidiTarget(const menu_cell_t *cell, uint16_t *id);
static uint8_t menu_cellMidiTargetAt(uint8_t active_page, uint8_t position,
                                     uint16_t *id);
/* S083: target-ID visibility test used by menu_commitGlobalMorphFromMidi(). */
static uint8_t menu_paramVisible(uint16_t paramNr);
/* S080 F9 / P2 Defect 15: ungated PERF scene-change executor; `restart`
 * selects a PC reset (pcr for direct/chain changes, qac for queued ones). */
static void menu_perfSceneChangeExecute(uint8_t scene_index, uint8_t restart);
/* S080 P2 Defect 10: owner of the queued-scene fast blink (Step 8). */
static void menu_syncQueuedSceneLed(void);

typedef struct {
    uint8_t scene_index;
    uint8_t source_slot;
    uint8_t target_pair;
    instrument_binding_kind_t target_voice_kind;
    instrument_binding_kind_t target_param_kind;
    uint8_t target_voice_index;
    uint8_t target_param_index;
    instrument_param_value_t raw_target_voice;
    uint8_t target_voice;
    uint8_t target_is_scene;
    uint8_t target_slot;
    instrument_target_token_t target_param_token;
} menu_lfo_target_context_t;

static uint8_t menu_isVoicePage(uint8_t page);
/* Compact four-cell screen pages use position 0..3 for the current screen. */
static uint8_t menu_isScreenPage(uint8_t page);
static uint8_t menu_voicePageToSlot(uint8_t page);
static menu_cell_t menu_resolveCellAbsolute(uint8_t subPage, uint8_t position);
static menu_cell_t menu_resolveVoiceCellAtScreen(uint8_t subPage,
                                                 uint8_t screen,
                                                 uint8_t column);
static menu_cell_t menu_resolveCell(uint8_t subPage, uint8_t position);
static uint8_t menu_voiceSubPageScreenCount(uint8_t subPage);
static uint8_t menu_cellDtype(const menu_cell_t *cell);
static uint16_t menu_cellDisplayValue(const menu_cell_t *cell);
static uint8_t menu_cellCommitValueEx(const menu_cell_t *cell, uint16_t value,
                                      uint8_t panel);
/* S081 P1B item 14: recordable-cell hook (defined near menu_cellClearTarget). */
static void menu_liveRecRecordCell(uint8_t subPage, uint8_t position);
static uint8_t menu_cellIsEmpty(const menu_cell_t *cell);
/* S106 P7: the Generator page cells (defined near menu_cellIsEmpty()). */
static uint8_t menu_isGenParam(uint16_t p);
static uint8_t menu_genCellVisible(uint16_t p);
static uint16_t menu_genCellValue(uint16_t p);
static uint8_t menu_genCellCommit(uint16_t p, uint16_t value);
static uint8_t menu_genCellLabels(const menu_cell_t *cell, const char **sh,
                                  const char **cat, const char **lng);
static uint8_t menu_genFullValue(const menu_cell_t *cell, uint16_t value);
static void menu_genEditModeChanged(uint8_t edit);
/* S106 P8 (SD-9): the Generator page's held-step and target helpers. */
static const gen_field_desc_t *menu_genCellField(uint8_t pos);
static uint16_t menu_genCellLaneTarget(uint8_t pos, uint8_t track);
static uint8_t menu_genStoredToCell(uint8_t pos, uint8_t laneByte);
static uint8_t menu_genNormalCellValue(uint8_t pos);
static uint8_t menu_genHeldLaneByte(uint8_t pos, uint8_t haveStep,
                                    uint8_t stepLane, uint8_t value);
static uint8_t menu_genSearchBit(uint16_t target, uint8_t track);
static uint8_t menu_genCellSearchHit(uint8_t pos, uint8_t laneMask);
static uint8_t menu_genFieldMax(uint16_t p);
static void menu_genKeepCursorVisible(void);
static uint8_t menu_lfoTargetPairForKind(instrument_binding_kind_t kind,
                                         uint8_t *pair_out,
                                         uint8_t *is_voice_out,
                                         uint8_t *is_param_out,
                                         instrument_binding_kind_t *voice_kind_out,
                                         instrument_binding_kind_t *param_kind_out);
static uint8_t menu_cellIsLfoTargetVoice(const menu_cell_t *cell);
static uint8_t menu_cellIsLfoTargetParam(const menu_cell_t *cell);
static uint8_t menu_cellIsVelocityTargetParam(const menu_cell_t *cell);
static uint8_t menu_lfoTargetContext(const menu_cell_t *cell,
                                     menu_lfo_target_context_t *ctx);
static instrument_target_token_t menu_lfoTargetNormalizeToken(
    const menu_lfo_target_context_t *ctx, instrument_target_token_t token);
static uint8_t menu_lfoTargetCommitVoiceAndReconcile(
    const menu_cell_t *cell, const menu_lfo_target_context_t *ctx,
    uint16_t raw_voice);
static uint8_t menu_lfoTargetEditVoice(const menu_cell_t *cell, int16_t delta);
static uint8_t menu_lfoTargetEditParam(const menu_cell_t *cell, int16_t delta);
static uint16_t menu_lfoTargetDisplayValue(const menu_cell_t *cell,
                                           uint16_t raw);
static instrument_target_token_t menu_velocityTargetNormalize(
    const menu_cell_t *cell, instrument_target_token_t raw);
static uint8_t menu_velocityTargetEditParam(const menu_cell_t *cell,
                                            int16_t delta);
static uint16_t menu_velocityTargetDisplayValue(const menu_cell_t *cell,
                                                uint16_t raw);
static void menu_copyPaddedField(char *dst, const char *src, uint8_t width);
static void menu_formatInstrumentTargetShort(uint16_t target, char *valueAsText);
static void menu_displayInstrumentTargetFull(uint16_t target);
static void menu_formatCellValue3(const menu_cell_t *cell, char *valueAsText);
static void menu_clampCellValue(const menu_cell_t *cell, uint16_t *value);
/* S074 bus compressor helpers; definitions stay with display/commit logic. */
static uint8_t menu_paramIsBusComp(uint16_t paramNr);
static uint8_t menu_busCompValueText(uint16_t paramNr, uint8_t value,
                                     char *dst);
static uint8_t menu_commitBusCompParam(uint16_t paramNr, uint8_t value);
static uint8_t menu_commitEffectMorphParam(uint8_t value);
/* S080 G8: chain editor cell helpers (defined beside the editor). */
static uint8_t menu_paramIsChain(uint16_t paramNr);
static uint8_t menu_commitChainParam(uint16_t paramNr, uint8_t value);
static instrument_param_id_t menu_sceneSettingAutomationTarget(
    const menu_cell_t *cell);
static uint8_t menu_morphAutomationStore(uint8_t morph_value);
static uint8_t menu_morphAutomationExpand(uint8_t stored);

/* S066 VOICE overlay helpers. Definitions stay adjacent to their state/logic
 * below; these declarations keep the existing Menu file's forward-reference
 * style and make the repaint/input call sites explicit. */
static void va_searchRestart(void);
static void va_scanService(void);
static void va_updateHeldState(void);
static void va_resetOverlay(void);
static uint8_t va_resolveHeldValue(instrument_param_id_t target,
                                   uint8_t *out_value);
static uint8_t va_storedToParam(uint8_t value);
static void va_underlineService(void);
static void menu_sceneLiveRefreshService(void);
static void va_refreshAutomationLeds(void);
static void va_applyVoiceMarkers(void);
static void menu_applyEffectMarkers(void);
static void menu_applyPerfMarkers(void);
static void va_writeAutomationFromKnob(uint8_t knobNr, int8_t delta);
static void va_formatValue3(const menu_cell_t *cell, uint8_t value, char out[3]);
/* S087 P2: wave value text; defined beside menu_formatWaveCell(). */
static void menu_formatWaveValue3(const menu_cell_t *cell, uint8_t value,
                                  char out[3]);
/* S089 P2: tagged on/off tables and the WFd transient-cell rules; defined
 * beside getMenuItemNameForValue() / menu_formatTransientName(). */
static const char (*menu_onoffTagNames(uint8_t tag))[4];
static uint8_t menu_cellIsFoldWave(const menu_cell_t *cell);
static void menu_instrumentCellLabels(uint8_t slot,
                                      const ParamDescriptor *descriptor,
                                      const char **cat, const char **lng);
/* S101 P3: the Spc chain's five cells; defined beside the WFd rules. */
/* The roles menu_spaceRole() returns (the five cells, S101 P3 §6.4). */
#define MENU_SPC_NONE      0u
#define MENU_SPC_SPREAD    1u
#define MENU_SPC_FEEDBACK  2u
#define MENU_SPC_TIME      3u
#define MENU_SPC_TONE      4u
#define MENU_SPC_LEVEL     5u
#define MENU_SPC_COUNT     6u
static uint8_t menu_spaceRole(uint8_t slot, const ParamDescriptor *descriptor);
static uint8_t menu_cellSpaceRole(const menu_cell_t *cell);
static uint8_t menu_formatSpaceValue3(uint8_t role, uint8_t value, char *out);
static const char *menu_instrumentShortLabel(uint8_t slot,
                                             const ParamDescriptor *descriptor);

/* S078 P2 §B STEP overlay helpers. Definitions stay adjacent to the va_*
 * state/logic below; these declarations keep the same forward-reference style
 * so the repaint/input/service call sites above the definitions compile. */
static instrument_param_id_t menu_seqCellToTrackTarget(
    uint8_t cell_position, uint8_t track);
static void sa_writeAutomationFromKnob(uint8_t cellPos, int8_t delta);
static void sa_clearAutomationFromKnob(uint8_t cellPos);
static void sa_refreshAutomationLeds(void);
static void sa_applyTrackMarkers(void);

static uint8_t menu_isVoicePage(uint8_t page)
{
    return (uint8_t)(page <= VOICE7_PAGE);
}

/*
 * Pages that use the four-cell compact screen model (Session 072 step 7).
 *
 * Output: nonzero for VOICE1..7 and EFFECT_PAGE. Used where old static-page
 * second-half arithmetic must be disabled; VOICE-only overlays and Scene
 * settings still test menu_isVoicePage() directly.
 */
static uint8_t menu_isScreenPage(uint8_t page)
{
    return (uint8_t)(menu_isVoicePage(page) || page == EFFECT_PAGE);
}

static uint8_t menu_voicePageToSlot(uint8_t page)
{
    if (page >= VOICE7_PAGE)
        return 5u;
    return page;
}

#define VA_CGRAM_SLOT_BASE  2u
#define VA_CGRAM_SLOT_COUNT 4u
/* Packed into va_cgramValid bit 4; survives sendDisplayBuffer() clearing
 * menu_lcdRefreshPending so the marker transaction retries reliably. */
#define VA_MARKER_RETRY_BIT 0x10u

/*
 * Restart the asynchronous automation-presence search.
 *
 * What: records the viewed Pattern, sets the track context, clears every
 * presence mask and the completion flag, and resumes at step zero. VOICE
 * pages and the STEP track-settings page (SEQ_PAGE, S078 P3) record
 * menu_activeVoice as the one track to scan; the Effect page (S074) and the
 * PERF page (S077 P6) start their seven-track cursor at track 0.
 * Why: a result from another Pattern, track, voice slot, or page must never
 * produce a stale name underline. VOICE, SEQ, Effect, and PERF share this
 * state (0 B), so the restart is the single place that selects the page's scan
 * geometry; callers must therefore set menu_activePage before calling it.
 * Inputs: menu_activePage, menu_shownPattern, menu_activeVoice. Outputs:
 * cleared va_search* state; markers from the search stay absent until
 * va_scanService() completes the new search (FX-lock underlines on the Effect
 * page do not depend on it). Callers: VOICE, Effect, PERF, and SEQ entry in
 * menu_switchPage(), menu_setActiveVoice() (not on the Effect page),
 * menu_setShownPattern(), menu_patternContentChanged(), the STEP automation
 * editor's target changes and deletes
 * (menu_stepAutomationReplaceTarget(), menu_stepAutomationExecuteItem0()),
 * the STEP overlay's held-step clear (sa_clearAutomationFromKnob()), and
 * va_scanService() on a context mismatch. Affiliates: va_scanService(),
 * va_searchSetBit(), va_seqTrackSearchBit(), va_applyVoiceMarkers(),
 * sa_applyTrackMarkers(), menu_effectCellAutomated().
 */
static void va_searchRestart(void)
{
    /* S106 P8 (Q16): the Generator page searches all seven tracks for the
     * active track's lanes, as the Effect and PERF pages scan. */
    va_searchTrack = (menu_activePage == EFFECT_PAGE ||
                      menu_activePage == PERFORMANCE_PAGE ||
                      menu_activePage == GENERATOR_PAGE) ? 0u : menu_activeVoice;
    va_searchPattern = menu_shownPattern;
    va_searchCursor = 0u;
    va_searchComplete = 0u;
    memset(va_searchTargetMask, 0, sizeof(va_searchTargetMask));
    va_searchSceneMask = 0u;
    va_searchPerfMorphMask = 0u;
}

static void va_searchSetBit(uint8_t descriptor_index)
{
    if (descriptor_index < 64u)
        va_searchTargetMask[descriptor_index >> 3u] |=
            (uint8_t)(1u << (descriptor_index & 7u));
}

static uint8_t va_searchTestBit(uint8_t descriptor_index)
{
    if (descriptor_index >= 64u)
        return 0u;
    return (uint8_t)(va_searchTargetMask[descriptor_index >> 3u] &
                     (uint8_t)(1u << (descriptor_index & 7u)));
}

/*
 * Resolve the marker bit for one visible Scene-setting cell.
 *
 * Input: a resolved VOICE/mix cell. Output: the corresponding bit in
 * va_searchSceneMask for automatable per-voice Scene targets, or zero for
 * fader mode and malformed/non-Scene cells. The mapping is shared by the
 * edit-mode and compact-view underline paths so both surfaces interpret the
 * search result identically. Affiliate: menu_cell_t Scene-setting identity.
 */
static uint8_t va_sceneSearchBitForCell(const menu_cell_t *cell)
{
    if (!cell || cell->kind != MENU_CELL_SCENE_SETTING)
        return 0u;

    switch (cell->scene_setting) {
    case MENU_SCENE_SETTING_VOICE_MORPH:
        return VA_SEARCH_SCENE_VOICE_MORPH_BIT;
    case MENU_SCENE_SETTING_FX_SEND_AMOUNT:
        return VA_SEARCH_SCENE_FX_SEND_BIT;
    default:
        return 0u;
    }
}

/*
 * Resolve the SEQ_PAGE search bit for one stored track-timing target
 * (S078 P3).
 *
 * What: returns VA_SEARCH_SCENE_TRACK_BIT(0), (1), or (2) when `target` is
 * the track length, scale, or shuffle Scene target of `track`, and zero for
 * every other stored target: voice descriptors, other Scene targets, Effect
 * targets, another track's timing targets, and the PAT_AUTOMATION_TARGET_OFF
 * sentinel (0x1FF is not a Scene target).
 * Why: the STEP track-settings page underlines `len`/`scl`/`shf` from the
 * Pattern-wide search. The bit must come from one predicate both when the
 * search sets it (va_scanService()) and when a pot clear drops it
 * (menu_automationTargetCleared()), so set and clear stay symmetric, as
 * va_sceneSearchBitForCell() keeps them for the VOICE Scene cells. The kind +
 * voice_slot test is the same validation that menu_seqCellToTrackTarget()
 * applies, so the bit order equals the SEQ subpage-0 cell order (0 len, 1
 * scl, 2 shf).
 * Inputs: a stored 9-bit Pattern target and the track 0..6 being searched or
 * shown. Output: one bit of va_searchSceneMask, or 0. Cost: one descriptor
 * lookup; no state. Accessors: va_scanService() (SEQ_PAGE classification) and
 * menu_automationTargetCleared() (SEQ_PAGE arm). Affiliates:
 * sceneModTarget_isSceneTarget(), sceneModTarget_descriptor(),
 * SCENE_MOD_TARGET_KIND_TRACK_* (SceneModTargets.h),
 * menu_seqCellToTrackTarget(), sa_applyTrackMarkers().
 */
static uint8_t va_seqTrackSearchBit(uint16_t target, uint8_t track)
{
    const scene_mod_target_descriptor_t *descriptor;

    if (!sceneModTarget_isSceneTarget(target))
        return 0u;
    descriptor = sceneModTarget_descriptor(target);
    if (!descriptor || descriptor->voice_slot != track)
        return 0u;
    switch (descriptor->kind) {
    case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
        return VA_SEARCH_SCENE_TRACK_BIT(0u);
    case SCENE_MOD_TARGET_KIND_TRACK_SCALE:
        return VA_SEARCH_SCENE_TRACK_BIT(1u);
    default:
        return 0u;
    }
}

/*
 * Record one Pattern automation entry for the Effect-page search (S074).
 *
 * What: sets the presence bit for an Effect parameter target (block 7, IDs
 * 448..510 = locals 0..62) or for the Scene Effect Morph target `fxm`. Every
 * other target (voice descriptors, other Scene targets, the automation-off
 * sentinel) is ignored.
 * Why: Effect targets are Scene-wide and may be written on any of the seven
 * tracks (the STEP page `fx` category), so the Effect page classifies entries
 * differently from a VOICE page, which keeps only its own slot's targets.
 * Local 63 must be rejected explicitly: PAT_AUTOMATION_TARGET_OFF (0x1FF) is
 * a valid stored entry (a STEP-page Add still set to `off`) and decodes as
 * Effect local 63, which Pattern automation never addresses.
 * Input: one stored 9-bit target. Output: bit `local` in
 * va_searchTargetMask[], or VA_SEARCH_SCENE_EFFECT_MORPH_BIT in
 * va_searchSceneMask. The result is type-independent (raw locals) and the
 * underline applies no type filter (any stored automation counts, S074 rule),
 * so an Effect type change needs no rescan. Caller: va_scanService() on
 * EFFECT_PAGE. Affiliates: effectTarget_isEffectId() and effectTarget_local()
 * (EffectTypes.h), sceneModTarget_descriptor(), and
 * seq_drainPendingAutomationTo() (the playback decoding of the same IDs).
 */
static void va_searchRecordEffectTarget(uint16_t target)
{
    if (effectTarget_isEffectId(target)) {
        uint8_t local = effectTarget_local(target);

        if (local < EFFECT_TARGET_PATTERN_LOCAL_LIMIT)
            va_searchSetBit(local);
    } else if (sceneModTarget_isSceneTarget(target)) {
        const scene_mod_target_descriptor_t *descriptor =
            sceneModTarget_descriptor(target);

        if (descriptor &&
            descriptor->kind == SCENE_MOD_TARGET_KIND_EFFECT_MORPH)
            va_searchSceneMask |= VA_SEARCH_SCENE_EFFECT_MORPH_BIT;
    }
}

/*
 * Record one stored automation target in the presence-search result.
 *
 * What: the per-entry classification of va_scanService(), for the current
 * page: Effect page - Effect locals and `fxm`; STEP track settings - the
 * active track's len/scl/shf bits; PERF - the per-voice morphs and `fxm`;
 * VOICE pages - the slot's descriptor locals and its Morph/Audio Out/FX Send
 * Scene targets. Other targets are ignored. Why: the scan and live record's
 * write notification (menu_automationTargetRecorded()) must classify a
 * target identically. Inputs: one stored 9-bit target; menu_activePage and
 * va_searchTrack. Outputs: va_searchTargetMask[], va_searchSceneMask,
 * va_searchPerfMorphMask. Accessors: va_scanService(),
 * menu_automationTargetRecorded(). Affiliates: va_searchRecordEffectTarget(),
 * va_seqTrackSearchBit(), va_searchSetBit().
 */
static void va_searchRecordTarget(uint16_t target)
{
    uint8_t effect_page = (uint8_t)(menu_activePage == EFFECT_PAGE);
    uint8_t perf_page = (uint8_t)(menu_activePage == PERFORMANCE_PAGE);
    /* S078 P3: STEP track settings use VOICE geometry for the active track. */
    uint8_t seq_page = (uint8_t)(menu_activePage == SEQ_PAGE);
    uint8_t slot = menu_voicePageToSlot(menu_activePage);

    /*
     * Generator page (S106 P8; W4, Q16, G32).
     *
     * What: ORs the lane bit (1 << lane, 0..4) of every stored entry that is
     * a lane of the active track into va_searchSceneMask, whichever of the
     * seven tracks' steps carries it. Why: lanes are recorded on rtk and
     * written from the STEP editor on any track, and the underline reports
     * stored data anywhere in the viewed Scene, whatever ato is (G32). The
     * page-scoped mask is free here: every page entry restarts the search.
     * Reader: sa_applyTrackMarkers() through sa_searchHit(). Affiliates:
     * menu_genSearchBit(), va_scanService() (seven-track scan).
     */
    if (menu_activePage == GENERATOR_PAGE) {
        va_searchSceneMask |= menu_genSearchBit(target, menu_activeVoice);
        return;
    }
    if (effect_page) {
        va_searchRecordEffectTarget(target);
        return;
    }
    /*
     * STEP track settings (S078 P3): classify only the active
     * track's length/scale/shuffle Scene targets.
     *
     * What: ORs VA_SEARCH_SCENE_TRACK_BIT(0..2) into
     * va_searchSceneMask for each matching stored entry; every other
     * target contributes 0 and is skipped. Why: the `len`/`scl`/`shf`
     * names must be underlined whenever that target is stored on any
     * of the track's 128 steps, whether or not steps are held (P3
     * Bug 1b - nothing searched SEQ_PAGE before). The `continue`
     * keeps the VOICE classification below from running with the
     * meaningless SEQ_PAGE slot value from menu_voicePageToSlot().
     * Inputs: the decoded entry and va_searchTrack (==
     * menu_activeVoice at restart). Output: va_searchSceneMask bits,
     * read by sa_applyTrackMarkers() once va_searchComplete is set.
     * Entries waiting in the pot-clear register were already skipped
     * above (ccSvc_targetPending()). Affiliates:
     * va_seqTrackSearchBit(), menu_automationTargetCleared(),
     * sa_writeAutomationFromKnob().
     */
    if (seq_page) {
        va_searchSceneMask |=
            va_seqTrackSearchBit(target, va_searchTrack);
        return;
    }
    /*
     * PERF mode (S077 P6): classify only the Scene targets that PERF
     * can underline - the six per-voice morphs and the Scene effect
     * morph. Each voice morph sets its own bit so all six are
     * independent; the effect morph sets VA_PERF_MORPH_EFFECT_BIT.
     * Every other target is ignored, and va_searchTargetMask[] stays
     * empty on this page.
     */
    if (perf_page) {
        if (sceneModTarget_isSceneTarget(target)) {
            const scene_mod_target_descriptor_t *descriptor =
                sceneModTarget_descriptor(target);

            if (descriptor) {
                if (descriptor->kind ==
                        SCENE_MOD_TARGET_KIND_VOICE_MORPH &&
                    descriptor->voice_slot < 6u)
                    va_searchPerfMorphMask |=
                        (uint8_t)(1u << descriptor->voice_slot);
                else if (descriptor->kind ==
                         SCENE_MOD_TARGET_KIND_EFFECT_MORPH)
                    va_searchPerfMorphMask |= VA_PERF_MORPH_EFFECT_BIT;
            }
        }
        return;
    }
    if (instrumentParam_isVoiceParameter(target) &&
        instrumentParam_slot(target) == slot)
        va_searchSetBit(instrumentParam_local(target));
    else if (sceneModTarget_isSceneTarget(target)) {
        const scene_mod_target_descriptor_t *descriptor =
            sceneModTarget_descriptor(target);

        if (descriptor && descriptor->voice_slot == slot) {
            switch (descriptor->kind) {
            case SCENE_MOD_TARGET_KIND_VOICE_MORPH:
                va_searchSceneMask |= VA_SEARCH_SCENE_VOICE_MORPH_BIT;
                break;
            case SCENE_MOD_TARGET_KIND_FX_SEND:
                va_searchSceneMask |= VA_SEARCH_SCENE_FX_SEND_BIT;
                break;
            default:
                break;
            }
        }
    }
}

/*
 * Advance the automation-presence search by the configured bounded slice.
 *
 * What: reads at most VOICE_AUTOMATION_SCAN_STEPS_PER_PASS step lists of the
 * viewed Pattern and records the targets that the current page underlines.
 *   - VOICE page: the active track only; voice descriptor targets and
 *     per-voice Scene targets owned by the page's slot. Done after 128 steps
 *     (32 passes).
 *   - SEQ_PAGE, the STEP track settings (S078 P3): the active track only,
 *     with the same geometry and track-mismatch restart as a VOICE page; the
 *     track's length/scale/shuffle Scene targets set
 *     VA_SEARCH_SCENE_TRACK_BIT(0..2) in va_searchSceneMask through
 *     va_seqTrackSearchBit(). Done after 128 steps (32 passes).
 *   - Effect page (S074): all seven tracks, one after another through
 *     va_searchTrack; Effect parameter targets and `fxm`, classified by
 *     va_searchRecordEffectTarget(). Done after 896 steps (224 passes).
 *   - PERF page (S077 P6): all seven tracks, one after another through
 *     va_searchTrack; Scene voice morph targets set the per-voice bit in
 *     va_searchPerfMorphMask, and Scene effect morph sets bit 6.
 *     va_searchTargetMask[] is unused. Done after 896 steps (224 passes).
 * Why: scanning a Pattern synchronously on every repaint would stall the UI.
 * One function serves all four modes so the 252-byte entry buffer exists
 * once on the stack (S074/S077 P6/S078 P3 add no stack). Inputs: the current
 * search context, menu_activePage, and the PatternData pool. Output: complete
 * presence masks and one menu_repaint() when the last step is read, with a
 * hard 4*63 comparison ceiling per service pass on any page. A Pattern change
 * (and, on VOICE and SEQ pages, a track change) restarts the search, but only
 * while the search is incomplete: a completed result returns at the top, so
 * every context change must also call va_searchRestart() explicitly. Caller:
 * menu_serviceRuntimeWidgets() on VOICE, SEQ, Effect, and PERF pages.
 * Affiliates: instrumentParam namespace, sceneModTarget_descriptor(),
 * va_searchRecordEffectTarget(), va_seqTrackSearchBit(), and PatternData.
 */
static void va_scanService(void)
{
    pat_automation_entry_t autos[PAT_BLOCK_AUTO_COUNT_MASK];
    uint8_t effect_page = (uint8_t)(menu_activePage == EFFECT_PAGE);
    uint8_t perf_page = (uint8_t)(menu_activePage == PERFORMANCE_PAGE);
    /* S106 P8 (Q16): the Generator page scans all seven tracks. */
    uint8_t gen_page = (uint8_t)(menu_activePage == GENERATOR_PAGE);
    uint8_t budget;

    if (va_searchComplete)
        return;
    if (va_searchPattern != menu_shownPattern ||
        (!effect_page && !perf_page && !gen_page &&
         va_searchTrack != menu_activeVoice)) {
        va_searchRestart();
        return;
    }

    for (budget = 0u;
         budget < VOICE_AUTOMATION_SCAN_STEPS_PER_PASS &&
         va_searchCursor < NUM_STEPS;
         budget++) {
        uint8_t count = pat_readStepAutomations(
            va_searchPattern, va_searchTrack, va_searchCursor,
            autos, PAT_BLOCK_AUTO_COUNT_MASK);
        uint8_t i;

        for (i = 0u; i < count; i++) {
            /* S075: do not redraw an underline while its target is being
             * removed by the bounded pot-clear register. */
            if (ccSvc_targetPending(autos[i].target))
                continue;
            va_searchRecordTarget(autos[i].target);
        }
        va_searchCursor++;
        /*
         * Effect and PERF pages: step 127 of tracks 0..5 continues at step 0
         * of the next track. Track 6 leaves the cursor at NUM_STEPS, which
         * ends the loop and completes the search below. VOICE pages never
         * advance.
         */
        if ((effect_page || perf_page || gen_page) &&
            va_searchCursor >= NUM_STEPS &&
            (uint8_t)(va_searchTrack + 1u) < NUM_TRACKS) {
            va_searchCursor = 0u;
            va_searchTrack++;
        }
    }
    if (va_searchCursor >= NUM_STEPS) {
        va_searchComplete = 1u;
        menu_repaint();
    }
}

/*
 * Resolve one exact automation target through newest-to-oldest held steps.
 *
 * What: reads each held step at most once for this parameter and returns the
 * first exact target match. Why: each visible parameter has an independent
 * value-source step; another target on a newer step does not qualify. Inputs:
 * canonical target and Menu's press-ordered held list. Output: seven-bit value
 * and success flag. Affiliates: buttonHandler_visibleStep() and PatternData.
 */
static uint8_t va_resolveHeldValue(instrument_param_id_t target,
                                   uint8_t *out_value)
{
    pat_automation_entry_t autos[PAT_BLOCK_AUTO_COUNT_MASK];
    uint8_t i;

    for (i = 0u; i < va_heldCount; i++) {
        uint8_t step = buttonHandler_visibleStep(va_heldOrder[i]);
        uint8_t count = pat_readStepAutomations(
            menu_shownPattern, menu_activeVoice, step,
            autos, PAT_BLOCK_AUTO_COUNT_MASK);
        uint8_t j;

        for (j = 0u; j < count; j++) {
            if (autos[j].target == target) {
                if (out_value)
                    *out_value = autos[j].value;
                return 1u;
            }
        }
    }
    return 0u;
}

/*
 * Convert stored automation to the descriptor parameter domain.
 *
 * Stored automation values already use the descriptor's 7-bit domain for all
 * currently automatable targets, so this intentionally remains an identity
 * mapping. Keeping this named conversion point makes future dtype-specific
 * expansion explicit without applying the former MIDI-CC 7-bit scaling to
 * ordinary instrument parameters.
 */
static uint8_t va_storedToParam(uint8_t value)
{
    return value;
}

/*
 * Refresh the held-step list from the ISR-maintained physical mask.
 *
 * What: removes released button indices, inserts new indices newest-first, and
 * exits the overlay when the mask becomes empty. Why: event-ring delivery can
 * lag the ISR's raw held state, so Menu polls the authoritative physical mask.
 * Inputs: buttonHandler_seqHeldMask(). Outputs: held order, overlay flag,
 * normal/automation LED ownership, and a repaint on overlay exit. Affiliates:
 * led_updateAutomationStepView(), led_updatePatternTrackView(), and the
 * existing TIMER_ACTION_OCCURED release sentinel in ButtonHandler.
 */
static void va_updateHeldState(void)
{
    uint16_t new_mask = buttonHandler_seqHeldMask();
    uint16_t pressed = (uint16_t)(new_mask & (uint16_t)~va_heldMask);
    uint16_t released = (uint16_t)(va_heldMask & (uint16_t)~new_mask);
    uint8_t changed = (uint8_t)(new_mask != va_heldMask);
    uint8_t i;

    for (i = 0u; i < va_heldCount; ) {
        uint8_t j;
        if ((released & (uint16_t)(1u << va_heldOrder[i])) == 0u) {
            i++;
            continue;
        }
        for (j = i; j + 1u < va_heldCount; j++)
            va_heldOrder[j] = va_heldOrder[j + 1u];
        va_heldCount--;
    }

    for (i = 0u; i < 16u; i++) {
        if ((pressed & (uint16_t)(1u << i)) == 0u)
            continue;
        if (va_heldCount < 16u) {
            memmove(&va_heldOrder[1], &va_heldOrder[0], va_heldCount);
            va_heldOrder[0] = i;
            va_heldCount++;
        }
    }
    va_heldMask = new_mask;

    if (changed)
        va_underlineSuppressed = 0u;

    if (new_mask == 0u && va_overlayActive) {
        va_overlayActive = 0u;
        va_underlineSuppressed = 0u;
        led_updatePatternTrackView(menu_activeVoice, menu_shownPattern,
                                   buttonHandler_selectedStep, 0u);
        /* menu_repaint (not repaintAll): currentDisplayBuffer must retain
         * the real LCD state so va_queueMarkerTransaction() can detect
         * stale CGRAM slot references and restore them before redefining. */
        menu_repaint();
    } else if (changed && va_overlayActive) {
        /*
         * S078 P2 §B / P3: the same held-mask bookkeeping serves both
         * overlays, so the LED refresh is page-dispatched. STEP runs on
         * SEQ_PAGE and shows per-step track-parameter automation; VOICE runs
         * on voice pages. No STEP presence state needs re-deriving here: the
         * held-value markers are resolved live by sa_applyTrackMarkers()
         * through va_resolveHeldValue() on the repaint below, and the name
         * markers come from the Pattern-wide search, which does not depend
         * on the held set. Affiliates: sa_refreshAutomationLeds(),
         * va_refreshAutomationLeds(), sa_applyTrackMarkers().
         */
        /* S106 P8 (W4): the Generator page uses STEP's held view. */
        if (menu_activePage == SEQ_PAGE || menu_activePage == GENERATOR_PAGE)
            sa_refreshAutomationLeds();
        else
            va_refreshAutomationLeds();
        menu_repaint();
    }
}

/*
 * Clear transient overlay state at a VOICE context boundary.
 *
 * What: releases Menu's held-order/search/marker ownership without touching
 * PatternData. Why: page/track changes must not let an old held-step or CGRAM
 * code leak into a new context. Inputs: none. Outputs: zeroed overlay state and
 * invalidated underline cache. Affiliates: menu_switchPage(), track/Pattern
 * setters, and the ordinary LED repaint path.
 */
static void va_resetOverlay(void)
{
    va_heldMask = 0u;
    va_heldCount = 0u;
    va_overlayActive = 0u;
    va_underlineSuppressed = 0u;
    va_cgramValid = 0u;
}

/*
 * ButtonHandler's foreground hold deadline notification.
 *
 * What: transfers a qualifying VOICE SEQ gesture to the Menu overlay. Why:
 * ButtonHandler owns the common timer, while Menu owns all foreground Pattern,
 * LCD, and LED state. Inputs: current mode/page and raw held mask. Output:
 * overlay active state; the next service poll records the complete held order.
 */
void menu_voiceAutoOverlayHoldExpired(void)
{
    if (buttonHandler_getMode() != SELECT_MODE_VOICE ||
        !menu_isVoicePage(menu_activePage) ||
        buttonHandler_seqHeldMask() == 0u)
        return;
    va_overlayActive = 1u;
    va_underlineSuppressed = 0u;
    va_refreshAutomationLeds();
    menu_repaint();
}

uint8_t menu_voiceAutoOverlayActive(void)
{
    return va_overlayActive;
}

/*
 * Repaint the automation LED view after the visible bar changes.
 *
 * What: keeps the bar-to-absolute-step mapping and the single-parameter LED
 * presence view synchronized. Inputs: current Menu bar/parameter context.
 * Output: automation LEDs when applicable, otherwise normal track LEDs remain
 * under their existing owner. Affiliate: buttonHandler_selectBar().
 */
void menu_voiceAutoOverlayBarChanged(void)
{
    if (va_overlayActive) {
        va_underlineSuppressed = 0u;
        /* S106 P8 (§5.3 #18): the STEP-style held views (SEQ and
         * Generator pages) repaint their own row after a bar change. */
        if (menu_activePage == SEQ_PAGE || menu_activePage == GENERATOR_PAGE)
            sa_refreshAutomationLeds();
        else
            va_refreshAutomationLeds();
        menu_repaint();
    }
}

/*
 * Invalidate the automation-presence result after a destructive Pattern clear.
 *
 * What: restarts the bounded search, cancels any pending VOICE value-marker
 * debounce while keeping the held-step context, and repaints. Runs on VOICE
 * pages (active-track search), since S074 on the Effect page, since S077 P6
 * on the PERF page (both seven-track searches), and since S078 P3 on the STEP
 * track-settings page (SEQ_PAGE, active-track search of the length/scale/
 * shuffle targets, which a track clear, a step clear, a paste, or a
 * `len`/`scl`/`shf` pot clear (register completion) can change). Why: removing a
 * target cannot be proven absent from the remaining steps without a full
 * rescan, and the SHIFT+COPY clear gesture is not page-gated, so it can run
 * while the Effect or PERF page is visible. Inputs:
 * an already-submitted copy/clear PatternData mutation. Outputs: a cleared
 * search result and a refreshed frame; other pages return at once because
 * their next VOICE/Effect/PERF/SEQ entry restarts the search anyway. Callers:
 * copyClearService.c after a Pattern paste or clear. Affiliates:
 * va_searchRestart() and va_scanService().
 */
void menu_patternContentChanged(void)
{
    /*
     * S078 P3: admit SEQ_PAGE. What: a completed copy/clear job on the
     * viewed Scene restarts the STEP active-track search. Why:
     * va_scanService() never re-validates a completed result, so without this
     * restart a pasted or cleared `len`/`scl`/`shf` target would keep its old
     * name underline (or miss a new one) until the next SEQ entry. Input: the
     * page shown when ccSvc_patternChangedUi() runs. Output: restart,
     * debounce reset, repaint. Accessor: ccSvc_patternChangedUi()
     * (copyClearService.c). Affiliates: va_searchRestart(), va_scanService(),
     * sa_applyTrackMarkers().
     */
    if (!menu_isScreenPage(menu_activePage) &&
        menu_activePage != PERFORMANCE_PAGE &&
        menu_activePage != SEQ_PAGE &&
        menu_activePage != GENERATOR_PAGE)    /* S106 P8: restart its search */
        return;
    va_searchRestart();
    va_underlineSuppressed = 0u;
    menu_repaint();
}

/*
 * Drop one automation target's underline immediately after pot clear.
 *
 * Inputs: canonical Pattern target. Output: only the matching VOICE, Effect,
 * PERF, or STEP track-settings (SEQ_PAGE, S078 P3) presence bit is cleared;
 * the bounded search continues for all other targets, and Menu repaints
 * without changing the target value. Accessor: ccClear_potTurned()
 * (clearOps.c) after ccSvc_registerAdd(); the target is then removed from
 * every step of the Scene, so dropping the bit outright is correct. A
 * held-step-only removal (sa_clearAutomationFromKnob()) must not use this
 * function and restarts the search instead. Affiliates: va_searchSceneMask,
 * va_searchTargetMask[], va_searchPerfMorphMask, va_seqTrackSearchBit(),
 * ccSvc_targetPending().
 */
void menu_automationTargetCleared(uint16_t target)
{
    if (menu_isVoicePage(menu_activePage)) {
        uint8_t slot = menu_voicePageToSlot(menu_activePage);
        if (instrumentParam_isVoiceParameter(target) &&
            instrumentParam_slot(target) == slot) {
            uint8_t local = instrumentParam_local(target);
            if (local < 64u)
                va_searchTargetMask[local >> 3u] &=
                    (uint8_t)~(1u << (local & 7u));
        } else if (sceneModTarget_isSceneTarget(target)) {
            const scene_mod_target_descriptor_t *descriptor =
                sceneModTarget_descriptor(target);
            if (descriptor && descriptor->voice_slot == slot) {
                switch (descriptor->kind) {
                case SCENE_MOD_TARGET_KIND_VOICE_MORPH:
                    va_searchSceneMask &=
                        (uint8_t)~VA_SEARCH_SCENE_VOICE_MORPH_BIT;
                    break;
                case SCENE_MOD_TARGET_KIND_FX_SEND:
                    va_searchSceneMask &=
                        (uint8_t)~VA_SEARCH_SCENE_FX_SEND_BIT;
                    break;
                default:
                    break;
                }
            }
        }
    } else if (menu_activePage == EFFECT_PAGE) {
        if (effectTarget_isEffectId(target)) {
            uint8_t local = effectTarget_local(target);
            if (local < EFFECT_TARGET_PATTERN_LOCAL_LIMIT)
                va_searchTargetMask[local >> 3u] &=
                    (uint8_t)~(1u << (local & 7u));
        } else if (sceneModTarget_isSceneTarget(target)) {
            const scene_mod_target_descriptor_t *descriptor =
                sceneModTarget_descriptor(target);
            if (descriptor &&
                descriptor->kind == SCENE_MOD_TARGET_KIND_EFFECT_MORPH)
                va_searchSceneMask &=
                    (uint8_t)~VA_SEARCH_SCENE_EFFECT_MORPH_BIT;
        }
    } else if (menu_activePage == PERFORMANCE_PAGE) {
        /*
         * What: drop the PERF presence bit immediately after a pot clear so
         * the underline disappears without waiting for a full rescan (S077
         * P6). Why: PERF has no incremental VOICE/Effect presence state; the
         * va_searchPerfMorphMask bit is its equivalent. Affiliates:
         * va_searchPerfMorphMask, va_scanService(), menu_applyPerfMarkers().
         */
        if (sceneModTarget_isSceneTarget(target)) {
            const scene_mod_target_descriptor_t *descriptor =
                sceneModTarget_descriptor(target);

            if (descriptor) {
                if (descriptor->kind == SCENE_MOD_TARGET_KIND_VOICE_MORPH &&
                    descriptor->voice_slot < 6u)
                    va_searchPerfMorphMask &=
                        (uint8_t)~(1u << descriptor->voice_slot);
                else if (descriptor->kind ==
                         SCENE_MOD_TARGET_KIND_EFFECT_MORPH)
                    va_searchPerfMorphMask &= (uint8_t)~VA_PERF_MORPH_EFFECT_BIT;
            }
        }
    } else if (menu_activePage == SEQ_PAGE) {
        /*
         * STEP track settings (S078 P3).
         *
         * What: drops the `len`/`scl`/`shf` presence bit of the active track
         * when its target enters the pot-clear register. Why: the pot clear
         * (menu_knobClearTarget() SEQ arm, Bug 2 fix) removes the target from
         * all 128 steps of the track in the background, and spec §8 requires
         * the underline to go at the turn; the scan cannot set the bit again
         * while the target waits (ccSvc_targetPending()). A non-track target,
         * or another track's target, maps to 0, so the AND leaves the mask
         * unchanged. Inputs: target, menu_activeVoice. Output:
         * va_searchSceneMask. Affiliates: va_seqTrackSearchBit(),
         * ccClear_potTurned(), sa_applyTrackMarkers().
         */
        va_searchSceneMask &= (uint8_t)~va_seqTrackSearchBit(
            target, menu_activeVoice);
    } else if (menu_activePage == GENERATOR_PAGE) {
        /*
         * S106 P8 (W6): a pot clear removed a lane from every step of the
         * Scene; drop its underline at once (the S078 P3 rule: a
         * whole-Scene removal clears the bit, a held-step removal
         * rescans). Affiliates: menu_genSearchBit(), ccClear_potTurned().
         */
        va_searchSceneMask &=
            (uint8_t)~menu_genSearchBit(target, menu_activeVoice);
    }
    menu_repaint();
}

/*
 * Add one target's underline after a live-record write (S081 §12).
 *
 * What: when live record writes an automation entry into Scene `scene`,
 * track `track`, the matching presence bit of the current search result is
 * set at once (the same classification as the scan), and Menu repaints if a
 * completed result changed. Writes outside the shown Pattern, or on another
 * track while a VOICE or STEP page searches only the active track, are
 * ignored. Why: a completed search is never re-validated, so a recorded
 * target stayed without its underline until the page, track or Pattern
 * changed; restarting the search instead would hide every underline until
 * the rescan finished, on every recorded step. Inputs: Scene, track, 9-bit
 * target. Output: search masks, repaint. Context: foreground (the 500 Hz
 * service, like ccSvc_tick()). Caller: liveRec_stepEnd(). Affiliates:
 * va_searchRecordTarget(), va_scanService(), menu_automationTargetCleared().
 */
void menu_automationTargetRecorded(uint8_t scene, uint8_t track,
                                   uint16_t target)
{
    uint8_t mask[sizeof(va_searchTargetMask)];
    uint8_t sceneMask = va_searchSceneMask;
    uint8_t perfMask = va_searchPerfMorphMask;

    if (!menu_isScreenPage(menu_activePage) &&
        menu_activePage != PERFORMANCE_PAGE &&
        menu_activePage != SEQ_PAGE &&
        menu_activePage != GENERATOR_PAGE)     /* S106 P8 */
        return;
    if (scene != va_searchPattern)
        return;
    if (menu_activePage != EFFECT_PAGE &&
        menu_activePage != PERFORMANCE_PAGE &&
        menu_activePage != GENERATOR_PAGE &&   /* S106 P8: seven tracks */
        track != va_searchTrack)
        return;
    memcpy(mask, va_searchTargetMask, sizeof(mask));
    va_searchRecordTarget(target);
    if (va_searchComplete &&
        (memcmp(mask, va_searchTargetMask, sizeof(mask)) != 0 ||
         sceneMask != va_searchSceneMask ||
         perfMask != va_searchPerfMorphMask))
        menu_repaint();
}

/*
 * Repaint the active Copy/Clear overlay through Menu's existing LCD owner.
 *
 * Inputs: none; Copy/Clear has already updated its compact session ledger.
 * Output: the overlay is painted over the current Menu shadow without a
 * second display buffer. Client: copyClearSession.c encoder/source edges.
 */
void menu_copyClearMenuChanged(void)
{
    menu_repaint();
}

/*
 * Close the Copy/Clear overlay and invalidate transient Menu marker state.
 *
 * Why: a held-copy frame may have borrowed the current LCD rows while VOICE
 * CGRAM markers were valid. Clearing those caches before the ordinary repaint
 * prevents stale underline glyph references after the overlay releases.
 * Client: copyClearSession.c when COPY is released.
 */
void menu_copyClearMenuClosed(void)
{
    va_cgramValid = 0u;
    va_underlineSuppressed = 0u;
    menu_repaintAll();
}

/*
 * Expose Menu's storage busy gate to Copy/Clear routing.
 *
 * Output: nonzero while an accepted Load/Save or resident storage operation
 * owns the Menu surface. Copy/Clear uses this read-only bridge to reject new
 * gestures without reaching Menu's private state.
 */
uint8_t menu_isStorageBusy(void)
{
    return menu_storageBusy;
}

/* Load/Save page open or command active (S090 P5 F2; contract in menu.h). */
uint8_t menu_loadSaveStorageWaiting(void)
{
    return (uint8_t)(menu_activePage == LOAD_PAGE ||
                     menu_activePage == SAVE_PAGE ||
                     menu_loadSaveCommandActive != 0u);
}

/*
 * Panel free during a background Bank load (S082 P3 W2, W3).
 *
 * What: nonzero when the running background Bank load is unlocked and the
 * panel is not on Load/Save. Why: the accepted command keeps
 * menu_storageBusy set and Preset reports LOAD_IN_PROGRESS for the whole
 * load; every storage gate that guards ordinary pages (encoder, pots, page
 * switch, knob repaint, widgets, STEP overlay, copy/clear) must ignore them
 * there, while Load/Save itself stays frozen (W2).
 * Inputs: preset_backgroundBankLoadUnlocked(), menu_activePage.
 * Outputs: boolean.
 * Accessors: Menu storage gates, copyClear_copyPressed().
 * Affiliates: menu_storageBusy, preset_getStatus(),
 * menu_bankLoadFrozenPageActive().
 */
uint8_t menu_backgroundLoadReleasesPanel(void)
{
    return (uint8_t)(preset_backgroundBankLoadUnlocked() &&
                     menu_activePage != LOAD_PAGE &&
                     menu_activePage != SAVE_PAGE);
}

/*
 * Frozen Load:[Bank] screen shown (S082 P3 W2, D49).
 *
 * What: nonzero while the load is unlocked and the panel is on Load/Save,
 * which then shows only the Bank Load screen. Why: its SEQ LEDs follow PERF,
 * including the per-beat refresh. Inputs: as above. Outputs: boolean.
 * Accessors: led per-beat refresh, menu_refreshLoadSceneLeds().
 * Affiliates: menu_enterFrozenBankLoadPage().
 */
uint8_t menu_bankLoadFrozenPageActive(void)
{
    return (uint8_t)(preset_backgroundBankLoadUnlocked() &&
                     menu_activePage == LOAD_PAGE);
}

/*
 * Viewed Scene not yet available during a Bank load (S082 P3 D45).
 *
 * What: nonzero when the viewed Pattern is a resident Scene the running load
 * has not finished. Why: with PAR_FOLLOW off the view can stay on the home
 * Scene the load is replacing; a STEP or track-setting edit there would be
 * overwritten or race the Pattern replacement, so it is dropped silently,
 * like the S081 H-2 refusal. Zero outside a load.
 * Inputs: menu_getViewedPattern(), bank_loadUnavailableMask().
 * Outputs: boolean.
 * Accessors: menu_parseEncoder(), menu_parseKnobDelta() (SEQ_PAGE),
 * ButtonHandler STEP toggle.
 * Affiliates: liveRec_activePatternLocked().
 */
uint8_t menu_viewedSceneLoadPending(void)
{
    uint8_t viewed = menu_getViewedPattern();

    return (uint8_t)(viewed < 16u &&
                     (bank_loadUnavailableMask() &
                      (uint16_t)(1u << viewed)) != 0u);
}

/*
 * Repaint the single-parameter automation presence row, or restore normal
 * trigger LEDs when the overlay is not in that view.
 */
static void va_refreshAutomationLeds(void)
{
    uint8_t activePage;
    uint8_t activeParameter;
    menu_cell_t cell;

    if (!menu_isVoicePage(menu_activePage) || !va_overlayActive)
        return;
    if (!editModeActive)
        return;

    activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    activeParameter = (uint8_t)(menuIndex & MASK_PARAMETER);
    cell = menu_resolveCell(activePage, activeParameter);
    if (cell.kind == MENU_CELL_INSTRUMENT) {
        led_updateAutomationStepView(
            menu_activeVoice, menu_shownPattern,
            instrumentParam_make(menu_voicePageToSlot(menu_activePage),
                                 cell.descriptor_index),
            va_heldMask);
    } else if (cell.kind == MENU_CELL_SCENE_SETTING) {
        instrument_param_id_t target =
            menu_sceneSettingAutomationTarget(&cell);
        if (target != INSTRUMENT_PARAM_INVALID) {
            led_updateAutomationStepView(menu_activeVoice,
                                         menu_shownPattern, target,
                                         va_heldMask);
        } else {
            led_updatePatternTrackView(menu_activeVoice, menu_shownPattern,
                                       buttonHandler_selectedStep, 0u);
        }
    } else {
        led_updatePatternTrackView(menu_activeVoice, menu_shownPattern,
                                   buttonHandler_selectedStep, 0u);
    }
}

/*
 * Queue one complete marker transaction when a CGRAM mapping changes.
 *
 * What: reserves slots 2..5, restores stale slot references to their ordinary
 * ROM bytes, defines changed glyphs, then writes the final 32-character frame.
 * Why: redefining a slot while DDRAM still references it causes transient wrong
 * glyphs; preflighting the whole ordered transaction prevents partial queue
 * updates. Inputs: desired slot base characters/valid mask and marker cells
 * already identified by va_applyVoiceMarkers(). Output: atomic LCD queue work,
 * shadow buffer, and cache metadata. Affiliates: lcd_queueFree(),
 * lcd_underlineGlyph(), lcd_define_char(), and sendDisplayBuffer().
 */
static void va_queueMarkerTransaction(const uint8_t desired_base[4],
                                      uint8_t desired_valid,
                                      const uint8_t marker_row[4],
                                      const uint8_t marker_col[4])
{
    uint8_t changed[4] = { 0u, 0u, 0u, 0u };
    uint8_t changed_count = 0u;
    uint8_t stale_refs = 0u;
    uint8_t diff_count = 0u;
    uint8_t i;
    uint8_t row;
    uint8_t col;
    uint8_t needed;

    /* Copy/Clear owns the two LCD rows while its action menu is visible. */
    if (copyClear_menuVisible())
        return;

    for (i = 0u; i < VA_CGRAM_SLOT_COUNT; i++) {
        uint8_t valid = (uint8_t)(desired_valid & (uint8_t)(1u << i));
        if (((va_cgramValid & (uint8_t)(1u << i)) != 0u) != (valid != 0u) ||
            (valid && va_cgramBase[i] != desired_base[i])) {
            changed[i] = 1u;
            changed_count++;
        }
    }

    if (changed_count == 0u) {
        for (i = 0u; i < VA_CGRAM_SLOT_COUNT; i++) {
            if ((desired_valid & (uint8_t)(1u << i)) != 0u) {
                editDisplayBuffer[marker_row[i]][marker_col[i]] =
                    (char)(VA_CGRAM_SLOT_BASE + i);
            }
        }
        va_cgramValid &= (uint8_t)~VA_MARKER_RETRY_BIT;
        return;
    }

    /* Set marker positions to CGRAM refs before pre-scanning. */
    for (i = 0u; i < VA_CGRAM_SLOT_COUNT; i++) {
        if ((desired_valid & (uint8_t)(1u << i)) != 0u)
            editDisplayBuffer[marker_row[i]][marker_col[i]] =
                (char)(VA_CGRAM_SLOT_BASE + i);
    }

    /* Pre-scan: simulate stale-ref restoration and count actual diffs.
     * This avoids the fixed 64-op full-frame write — diff-based writes
     * keep the queue cost proportional to what actually changed. */
    for (row = 0u; row < 2u; row++) {
        for (col = 0u; col < 16u; col++) {
            char sim = currentDisplayBuffer[row][col];
            char want = editDisplayBuffer[row][col];
            if (want == '\0') want = ' ';
            for (i = 0u; i < VA_CGRAM_SLOT_COUNT; i++) {
                if (changed[i] &&
                    (uint8_t)sim == (uint8_t)(VA_CGRAM_SLOT_BASE + i)) {
                    sim = (char)va_cgramBase[i];
                    stale_refs++;
                    break;
                }
            }
            if (sim != want)
                diff_count++;
        }
    }

    /* stale restore + CGRAM definitions + diff-based frame update. */
    needed = (uint8_t)(stale_refs * 2u + changed_count * 10u +
                       diff_count * 2u + (cur_hw_on ? 1u : 0u));
    if (needed > lcd_queueFree()) {
        /* Revert marker positions to ROM chars so sendDisplayBuffer()
         * renders a clean frame without CGRAM refs. */
        for (i = 0u; i < VA_CGRAM_SLOT_COUNT; i++) {
            if ((desired_valid & (uint8_t)(1u << i)) != 0u)
                editDisplayBuffer[marker_row[i]][marker_col[i]] =
                    (char)desired_base[i];
        }
        va_cgramValid |= VA_MARKER_RETRY_BIT;
        menu_lcdRefreshPending = 1u;
        return;
    }

    if (cur_hw_on)
        lcd_turnOn(1u, 0u);

    /* Restore stale DDRAM refs and sync the shadow buffer so the
     * diff-write below sees the post-restoration state. */
    for (row = 0u; row < 2u; row++) {
        for (col = 0u; col < 16u; col++) {
            for (i = 0u; i < VA_CGRAM_SLOT_COUNT; i++) {
                if (changed[i] &&
                    (uint8_t)currentDisplayBuffer[row][col] ==
                        (uint8_t)(VA_CGRAM_SLOT_BASE + i)) {
                    lcd_setcursor(col, (uint8_t)(row + 1u));
                    lcd_data(va_cgramBase[i]);
                    currentDisplayBuffer[row][col] = (char)va_cgramBase[i];
                    break;
                }
            }
        }
    }

    for (i = 0u; i < VA_CGRAM_SLOT_COUNT; i++) {
        if (changed[i] &&
            (desired_valid & (uint8_t)(1u << i)) != 0u) {
            uint8_t glyph[8];
            if (lcd_underlineGlyph(desired_base[i], glyph))
                lcd_define_char((uint8_t)(VA_CGRAM_SLOT_BASE + i), glyph);
        }
    }

    /* Diff-based frame write: only send positions that actually changed. */
    for (row = 0u; row < 2u; row++) {
        for (col = 0u; col < 16u; col++) {
            char want = editDisplayBuffer[row][col];
            if (want == '\0') want = ' ';
            if (currentDisplayBuffer[row][col] != want) {
                lcd_setcursor(col, (uint8_t)(row + 1u));
                lcd_data((uint8_t)want);
                currentDisplayBuffer[row][col] = want;
            }
        }
    }

    for (i = 0u; i < VA_CGRAM_SLOT_COUNT; i++) {
        if ((desired_valid & (uint8_t)(1u << i)) != 0u) {
            va_cgramBase[i] = desired_base[i];
            va_cgramValid |= (uint8_t)(1u << i);
        } else {
            va_cgramValid &= (uint8_t)~(1u << i);
        }
    }
    va_cgramValid &= (uint8_t)~VA_MARKER_RETRY_BIT;
    cur_hw_on = 0u;
    menu_lcdRefreshPending = 0u;
}

/*
 * Shared 3-character value text (S097 P1 item 5, J).
 *
 * What: menu_formatDtype3() renders the dtypes that menu_formatCellValue3(),
 * va_formatValue3() and menu_formatAutomationValue3() all rendered with the
 * same code: DTYPE_PM63, DTYPE_NOTE_NAME, DTYPE_MIX_FM (S085 P1: fm / mix /
 * snc / rng), DTYPE_LFO_POLARITY, a tagged 0..127 (S099 P2 fx depth; S105
 * P1 Katran rate) and a tagged DTYPE_ON_OFF (S088 P0 §2.1 D12:
 * a non-zero high nibble names the tag table, menu_onoffTagNames(); S089 P2:
 * the table follows the tag). It returns 1 when it wrote out[0..2] and 0 for
 * every other dtype, including an untagged on/off: the callers keep their own
 * rule for that (`value == 1` for cells, `value != 0` for automation).
 * menu_formatMenuCell3() renders a DTYPE_MENU cell, as the cell and
 * automation-marker formatters did: a WFd slot's wav cell shows the fold type
 * (S089 P2), wav follows osc1's type or the modulator list
 * (menu_formatWaveValue3(), S087 P2), every other menu uses its table.
 * Why: one copy of each branch. Each caller calls these where its switch
 * began, after its own special cases, so the text is the same.
 * Inputs: the full dtype byte (low nibble type, high nibble tag or menu id).
 */
static uint8_t __attribute__((noinline))
menu_formatDtype3(uint8_t dtype, uint8_t value, char *out)
{
    switch (dtype & 0x0fu) {
    case DTYPE_0B127:
        /* S106 P7 (SD9): the Generator page's type and field cells. */
        if ((uint8_t)(dtype >> 4) == DTYPE_TAG_GEN_TYPE) {
            memcpy(out, gen_typeDesc(value)->short3, 3);
            return 1u;
        }
        if ((uint8_t)(dtype >> 4) >= DTYPE_TAG_GEN_FIELD0 &&
            (uint8_t)(dtype >> 4) < DTYPE_TAG_GEN_FIELD0 + GEN_FIELDS_MAX) {
            gen_fieldText3(gen_fieldDesc(menu_getViewedPattern(),
                                         menu_getActiveVoice(),
                                         (uint8_t)((dtype >> 4) -
                                                   DTYPE_TAG_GEN_FIELD0)),
                           value, out);
            return 1u;
        }
        /* S106 P9: the type's aux field cell (the arp's Step Multiple). */
        if ((uint8_t)(dtype >> 4) == DTYPE_TAG_GEN_AUX) {
            gen_fieldText3(gen_auxDesc(menu_getViewedPattern(),
                                       menu_getActiveVoice()), value, out);
            return 1u;
        }
        /* S099 P2: the Effect Depth (dpt) names 0..2, the Juno modes; S105
         * P1 A2: Katran's rte names its step / bar stops; every other
         * 0..127 value, and every untagged row, prints its number */
        if ((uint8_t)(dtype >> 4) == DTYPE_TAG_FX_DEPTH && value < BBD_DPT_VAR) {
            memcpy(out, fxDepthNames[1u + value], 3);
            return 1u;
        }
        if ((uint8_t)(dtype >> 4) == DTYPE_TAG_KAT_RATE)
            return katranParameters_rateName3(value, out);
        return 0u;
    case DTYPE_PM63:
        numtostrps(out, (int8_t)(value - 63));
        return 1u;
    case DTYPE_NOTE_NAME:
        setNoteName(value, out);
        return 1u;
    case DTYPE_MIX_FM:
        menu_getMixFmName(value, out);
        return 1u;
    case DTYPE_LFO_POLARITY:
        menu_getLfoPolarityName(value, out);
        return 1u;
    case DTYPE_ON_OFF:
        if ((uint8_t)(dtype >> 4) != 0u) {
            const char (*names)[4] = menu_onoffTagNames((uint8_t)(dtype >> 4));
            const uint8_t idx = (value < (uint8_t)names[0][0])
                ? (uint8_t)value : 0u;
            memcpy(out, names[1 + idx], 3);
            return 1u;
        }
        return 0u;
    default:
        return 0u;
    }
}

static void __attribute__((noinline))
menu_formatMenuCell3(const menu_cell_t *cell, uint8_t value, char *out)
{
    if (menu_cellIsFoldWave(cell)) {
        memcpy(out, foldTypeNames[1u + ((value < VOICE_FOLD_COUNT)
                                        ? value : VOICE_FOLD_COUNT - 1u)], 3);
        return;
    }
    if ((uint8_t)(menu_cellDtype(cell) >> 4) == MENU_WAVEFORM) {
        menu_formatWaveValue3(cell, value, out);
        return;
    }
    getMenuItemNameForValue((uint8_t)(menu_cellDtype(cell) >> 4), value, out);
}

/*
 * Format one automation value using the cell's dtype vocabulary.
 *
 * Mirrors the dtype switch in menu_formatCellValue3() but accepts an explicit
 * parameter-domain value rather than reading from the Scene image. Produces
 * the same three-character compact text used by the overview and clicked-in
 * value fields. Affiliates: va_applyVoiceMarkers() for both editMode and
 * overview display branches.
 */
static void va_formatValue3(const menu_cell_t *cell, uint8_t value,
                            char out[3])
{
    uint8_t dtype = (uint8_t)(menu_cellDtype(cell) & 0x0fu);

    /*
     * S096 P1 SD2: a bit cell's held or working value is the row's mask; the
     * cell shows its own bit (its dtype is the plain on/off).
     */
    if (cell && cell->kind == MENU_CELL_INSTRUMENT && cell->bit_plus1)
        value = (uint8_t)((value >> (cell->bit_plus1 - 1u)) & 1u);

    /* S101 P3: the Spc spread and feedback texts. */
    if (menu_formatSpaceValue3(menu_cellSpaceRole(cell), value, out))
        return;

    /* Per-track play mode shows its 0..5 name (S078 §4.1). */
    if (cell && cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_TRACK_PLAY_MODE) {
        menu_getPlayModeName(value, out);
        return;
    }
    /* Step condition/roll/rhythm show their label lists (S079). */
    if (cell && cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_STEP_CONDITION) {
        menu_getConditionName(value, out);
        return;
    }
    if (cell && cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_STEP_ROLL) {
        menu_getRollRateName(value, out);
        return;
    }
    if (cell && cell->kind == MENU_CELL_STATIC &&
        menu_paramIsRollRhythm(cell->static_param)) {
        menu_getRollRhythmName(value, out);
        return;
    }

    /* S080 E6/F10: overlay trigger/note and scene-global names. */
    if (menu_getS080StaticName(cell, value, out))
        return;

    if (menu_formatDtype3(menu_cellDtype(cell), value, out))
        return;

    switch (dtype) {
    case DTYPE_ON_OFF:              /* untagged: tagged lists are above */
        memcpy(out, (value == 1u) ? menuText_on : menuText_off, 3);
        break;
    case DTYPE_MENU:
        menu_formatMenuCell3(cell, value, out);
        break;
    case DTYPE_0b1:
        numtostrpu(out, (uint8_t)(value + 1u), ' ');
        break;
    default:
        numtostrpu(out, value, ' ');
        break;
    }
}

/*
 * Apply the one-marker-per-visible-parameter convention after ordinary VOICE
 * formatting. Held-step values replace endpoints before their value marker is
 * selected; a Pattern-wide match otherwise marks the parameter name. The final
 * character mapping is handed to va_queueMarkerTransaction().
 */
static void va_applyVoiceMarkers(void)
{
    uint8_t glyph_probe[8];
    uint8_t desired_base[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_row[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_col[4] = { 0u, 0u, 0u, 0u };
    uint8_t desired_valid = 0u;
    uint8_t activePage;
    uint8_t activeParameter;
    uint8_t slot = menu_voicePageToSlot(menu_activePage);
    uint8_t i;

    if (!menu_isVoicePage(menu_activePage))
        return;

    activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    activeParameter = (uint8_t)(menuIndex & MASK_PARAMETER);

    if (editModeActive) {
        menu_cell_t cell = menu_resolveCell(activePage, activeParameter);
        if (cell.kind == MENU_CELL_INSTRUMENT ||
            cell.kind == MENU_CELL_SCENE_SETTING ||
            menu_kitSettingT7Layer(&cell) < SCENE_TRACK7_DECAY_LAYERS) {
            instrument_param_id_t target =
                (cell.kind == MENU_CELL_INSTRUMENT ||
                 menu_kitSettingT7Layer(&cell) < SCENE_TRACK7_DECAY_LAYERS)
                    ? instrumentParam_make(slot, cell.descriptor_index)
                    : menu_sceneSettingAutomationTarget(&cell);
            uint8_t value7;
            uint8_t suppress_bit =
                (uint8_t)(1u << (activeParameter & 3u));
            uint8_t validity_bit =
                (uint8_t)(suppress_bit << 4u);

            if (va_overlayActive && va_resolveHeldValue(target, &value7)) {
                char *value_field = &editDisplayBuffer[1][0];
                int8_t right;
                /* Use the cached parameter value, else the stored parameter value. */
                uint8_t display_val =
                    (va_underlineSuppressed & validity_bit)
                        ? va_workingValue[activeParameter & 3u]
                        : va_storedToParam(value7);
                if (cell.kind == MENU_CELL_SCENE_SETTING &&
                    cell.scene_setting == MENU_SCENE_SETTING_VOICE_MORPH &&
                    (va_underlineSuppressed & validity_bit) == 0u)
                    display_val = menu_morphAutomationExpand(value7);
                memset(value_field, ' ', 16u);
                va_formatValue3(&cell, display_val, &value_field[13]);
                if ((va_underlineSuppressed & suppress_bit) == 0u) {
                    for (right = 15; right >= 0 && value_field[right] == ' '; right--)
                        ;
                    if (right >= 0 && lcd_underlineGlyph(
                            (uint8_t)value_field[right], glyph_probe)) {
                        desired_base[0] = (uint8_t)value_field[right];
                        marker_row[0] = 1u;
                        marker_col[0] = (uint8_t)right;
                        desired_valid = 0x01u;
                    }
                }
            } else if ((cell.kind == MENU_CELL_INSTRUMENT ||
                        menu_kitSettingT7Layer(&cell) < SCENE_TRACK7_DECAY_LAYERS) &&
                       va_searchComplete &&
                       va_searchTestBit(cell.descriptor_index)) {
                int8_t left;
                for (left = 8; left < 16 &&
                     editDisplayBuffer[0][left] == ' '; left++)
                    ;
                if (left < 16 && lcd_underlineGlyph(
                        (uint8_t)editDisplayBuffer[0][left], glyph_probe)) {
                    desired_base[0] = (uint8_t)editDisplayBuffer[0][left];
                    marker_row[0] = 0u;
                    marker_col[0] = (uint8_t)left;
                    desired_valid = 0x01u;
                }
            } else if (cell.kind == MENU_CELL_SCENE_SETTING &&
                       va_searchComplete &&
                       (va_searchSceneMask &
                        va_sceneSearchBitForCell(&cell)) != 0u) {
                int8_t left;
                for (left = 8; left < 16 &&
                     editDisplayBuffer[0][left] == ' '; left++)
                    ;
                if (left < 16 && lcd_underlineGlyph(
                        (uint8_t)editDisplayBuffer[0][left], glyph_probe)) {
                    desired_base[0] = (uint8_t)editDisplayBuffer[0][left];
                    marker_row[0] = 0u;
                    marker_col[0] = (uint8_t)left;
                    desired_valid = 0x01u;
                }
            }
        }
        va_queueMarkerTransaction(desired_base, desired_valid,
                                  marker_row, marker_col);
        return;
    }

    for (i = 0u; i < 4u; i++) {
        menu_cell_t cell = menu_resolveCell(activePage, i);
        uint8_t value7;
        instrument_param_id_t target;

        if (cell.kind != MENU_CELL_INSTRUMENT &&
            cell.kind != MENU_CELL_SCENE_SETTING)
            continue;
        target = (cell.kind == MENU_CELL_INSTRUMENT)
            ? instrumentParam_make(slot, cell.descriptor_index)
            : menu_sceneSettingAutomationTarget(&cell);
        if (target == INSTRUMENT_PARAM_INVALID)
            continue;
        if (va_overlayActive && va_resolveHeldValue(target, &value7)) {
            char value_text[3];
            int8_t right;
            /* Use the cached parameter value, else the stored parameter value. */
            uint8_t display_val =
                (va_underlineSuppressed & (uint8_t)(0x10u << i))
                    ? va_workingValue[i]
                    : va_storedToParam(value7);
            if (cell.kind == MENU_CELL_SCENE_SETTING &&
                cell.scene_setting == MENU_SCENE_SETTING_VOICE_MORPH &&
                (va_underlineSuppressed & (uint8_t)(0x10u << i)) == 0u)
                display_val = menu_morphAutomationExpand(value7);
            va_formatValue3(&cell, display_val, value_text);
            memcpy(&editDisplayBuffer[1][4u * i], value_text, 3u);
            if ((va_underlineSuppressed & (uint8_t)(1u << i)) == 0u) {
                for (right = 2; right >= 0 && value_text[right] == ' '; right--)
                    ;
                if (right >= 0 && lcd_underlineGlyph(
                        (uint8_t)value_text[right], glyph_probe)) {
                    desired_base[i] = (uint8_t)value_text[right];
                    marker_row[i] = 1u;
                    marker_col[i] = (uint8_t)(4u * i + right);
                    desired_valid |= (uint8_t)(1u << i);
                }
            }
        } else if ((cell.kind == MENU_CELL_INSTRUMENT ||
                    menu_kitSettingT7Layer(&cell) < SCENE_TRACK7_DECAY_LAYERS) &&
                   va_searchComplete &&
                   va_searchTestBit(cell.descriptor_index)) {
            int8_t left;
            uint8_t start = (uint8_t)(4u * i);
            for (left = 0; left < 3 &&
                 editDisplayBuffer[0][start + left] == ' '; left++)
                ;
            if (left < 3 && lcd_underlineGlyph(
                    (uint8_t)editDisplayBuffer[0][start + left], glyph_probe)) {
                desired_base[i] =
                    (uint8_t)editDisplayBuffer[0][start + left];
                marker_row[i] = 0u;
                marker_col[i] = (uint8_t)(start + left);
                desired_valid |= (uint8_t)(1u << i);
            }
        } else if (cell.kind == MENU_CELL_SCENE_SETTING &&
                   va_searchComplete &&
                   (va_searchSceneMask &
                    va_sceneSearchBitForCell(&cell)) != 0u) {
            int8_t left;
            uint8_t start = (uint8_t)(4u * i);
            for (left = 0; left < 3 &&
                 editDisplayBuffer[0][start + left] == ' '; left++)
                ;
            if (left < 3 && lcd_underlineGlyph(
                    (uint8_t)editDisplayBuffer[0][start + left], glyph_probe)) {
                desired_base[i] =
                    (uint8_t)editDisplayBuffer[0][start + left];
                marker_row[i] = 0u;
                marker_col[i] = (uint8_t)(start + left);
                desired_valid |= (uint8_t)(1u << i);
            }
        }
    }
    va_queueMarkerTransaction(desired_base, desired_valid,
                              marker_row, marker_col);
}

/*
 * Report whether one Effect cell's name takes the automation underline (S074).
 *
 * What: nonzero when any stored automation addresses the cell's parameter:
 *   - Pattern automation: once the shared search is complete, a PARAM cell
 *     has its local bit set in va_searchTargetMask[], or the `mrp` cell has
 *     VA_SEARCH_SCENE_EFFECT_MORPH_BIT (`fxm`) set. The search covers every
 *     step of every track of the viewed Pattern;
 *   - FX-sequence locks: the cell's lane is locked on any of the 16 steps
 *     (menuEffects_cellSeqLocked()). This is read live from the active
 *     Scene's record, so it needs no search and no restart after lock edits.
 * `typ`, `run`, `len`, and `scl` are never automated and return zero.
 * Why: the S074 rule (user, 2026-09-29) - if there is any automation on a
 * parameter, in the FX sequence or the Scene's Pattern, its name is
 * underlined in both views, whether or not that automation would play with
 * the current settings (FX length, run mode, track length, mute, trigger,
 * probability, or the current type's AUTOMATABLE flags). The underline
 * reports stored data, not audible effect.
 * Input: one resolved menu cell. Output: 0/1. Caller:
 * menu_applyEffectMarkers(). Affiliates: va_scanService(),
 * va_searchTestBit(), menuEffects_cellSeqLocked().
 */
static uint8_t menu_effectCellAutomated(const menu_cell_t *cell)
{
    if (!cell || cell->kind != MENU_CELL_EFFECT)
        return 0u;
    if (va_searchComplete) {
        if (cell->fx.kind == MENU_FX_CELL_MORPH_AMOUNT &&
            (va_searchSceneMask & VA_SEARCH_SCENE_EFFECT_MORPH_BIT) != 0u)
            return 1u;
        if (cell->fx.kind == MENU_FX_CELL_PARAM &&
            va_searchTestBit(cell->fx.index))
            return 1u;
    }
    return menuEffects_cellSeqLocked(&cell->fx);
}

/*
 * Apply Effect-page automation markers after the ordinary Effect frame is
 * formed (S072 held-value marker; S074 name marker).
 *
 * What: chooses at most one underline per visible cell, in this order:
 *   1. Held-step value (row 1). While SEQ steps are held, a sequenceable
 *      cell (a PARAM row with a lane, or `mrp`) shows the first held step's
 *      lane value. If that lane is locked on that step, the value's
 *      rightmost glyph is underlined and the cell takes no other marker.
 *   2. Parameter name (row 0). Otherwise, when menu_effectCellAutomated()
 *      reports any Pattern automation (any step of any track of the viewed
 *      Pattern) or any FX-sequence lock (any of the 16 steps, whether or not
 *      it plays), the first non-space character of the name is underlined:
 *      the 3-character short name at columns 4*i..4*i+2 in the compact view,
 *      or the 8-character long name at columns 8..15 in the full view.
 * Why: the VOICE pages follow this convention (va_applyVoiceMarkers()); until
 * S074 the Effect page drew only step 1, so automated parameter names were
 * never underlined.
 * Inputs: menuIndex, editModeActive, the resolved Effect cells, the SEQ hold
 * (menuEffects_holdDisplay()), the shared search result, and the active
 * Scene's FX sequence. Outputs: held values written into editDisplayBuffer
 * row 1 and one CGRAM marker transaction (marker slots 0..3 = CGRAM 2..5,
 * one per visible cell; slot 0 only in the full view). No retained state
 * changes. Callers: menu_repaintGeneric() - after menuEffects_paintEditView()
 * for the manager full views (typ/run/len/scl/mrp), and at its common tail for
 * PARAM full views and the compact view. Affiliates: menu_effectCellAutomated(),
 * va_formatValue3(), menuEffects_formatValue3(),
 * va_queueMarkerTransaction(), lcd_underlineGlyph().
 */
static void menu_applyEffectMarkers(void)
{
    uint8_t glyph_probe[8];
    uint8_t desired_base[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_row[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_col[4] = { 0u, 0u, 0u, 0u };
    uint8_t desired_valid = 0u;
    uint8_t activePage;
    uint8_t activeParameter;
    uint8_t first;
    uint8_t count;
    uint8_t i;

    if (menu_activePage != EFFECT_PAGE)
        return;
    activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    activeParameter = (uint8_t)(menuIndex & MASK_PARAMETER);
    first = editModeActive ? activeParameter : 0u;
    count = editModeActive ? 1u : 4u;
    for (i = 0u; i < count; i++) {
        uint8_t column = (uint8_t)(first + i);
        menu_cell_t cell = menu_resolveCell(activePage, column);
        uint8_t value;
        uint8_t locked = 0u;
        uint8_t slot = editModeActive ? 0u : i;
        uint8_t name_start = editModeActive ? 8u : (uint8_t)(4u * i);
        uint8_t name_width = editModeActive ? 8u : 3u;
        uint8_t left;

        if (cell.kind != MENU_CELL_EFFECT)
            continue;
        if (menuEffects_holdDisplay(&cell.fx, &value, &locked)) {
            char *field = editModeActive ? &editDisplayBuffer[1][13]
                                         : &editDisplayBuffer[1][4u * i];
            int8_t right;

            if (cell.fx.kind == MENU_FX_CELL_PARAM) {
                /* S074: the type's label for the held value (Sync division). */
                if (!menuEffects_formatParamValue3(&cell.fx, value, field))
                    va_formatValue3(&cell, value, field);
            }
            else if (cell.fx.kind == MENU_FX_CELL_MORPH_AMOUNT)
                /* Held `mrp` is a plain number, so show its lock value directly. */
                numtostrpu(field, value, ' ');
            else
                (void)menuEffects_formatValue3(&cell.fx, field);
            if (locked) {
                for (right = 2; right >= 0 && field[right] == ' '; right--)
                    ;
                if (right >= 0 && lcd_underlineGlyph((uint8_t)field[right],
                                                     glyph_probe)) {
                    desired_base[slot] = (uint8_t)field[right];
                    marker_row[slot] = 1u;
                    marker_col[slot] = (uint8_t)(
                        (editModeActive ? 13u : 4u * i) + (uint8_t)right);
                    desired_valid |= (uint8_t)(1u << slot);
                }
                /* The held step's locked value owns this cell (VOICE rule). */
                continue;
            }
        }
        /* Unheld, or held but unlocked: fall back to the name marker. */
        /*
         * S074: a type-painted row 0 (CrumpBit's data-line overlay) holds no
         * names, and its `0` characters are underline-able, so a name marker
         * there would mark a bit. Those parameters show underlines on the
         * type's named screens instead (Q16).
         */
        if (!editModeActive && menuEffects_screenHasCustomRow0(activePage))
            continue;
        if (!menu_effectCellAutomated(&cell))
            continue;
        for (left = 0u; left < name_width &&
             editDisplayBuffer[0][name_start + left] == ' '; left++)
            ;
        if (left < name_width && lcd_underlineGlyph(
                (uint8_t)editDisplayBuffer[0][name_start + left],
                glyph_probe)) {
            desired_base[slot] =
                (uint8_t)editDisplayBuffer[0][name_start + left];
            marker_row[slot] = 0u;
            marker_col[slot] = (uint8_t)(name_start + left);
            desired_valid |= (uint8_t)(1u << slot);
        }
    }
    va_queueMarkerTransaction(desired_base, desired_valid,
                              marker_row, marker_col);
}

/*
 * Apply PERF-page morph automation markers after the compact frame is formed.
 *
 * What: underlines the name of each PERF morph cell whose automation is
 * present in the viewed Pattern or the FX sequence (effect morph only).
 *
 * S080 A3: the mapping is now driven by the active subpage (menu_getSubPage)
 * because the S080 A1 split gives each subpage only four active cells:
 *   subpage 0: col 0 = mrp (never marked), col 1 = fxm (Pattern effect morph
 *              bit 6, plus the FX-seq morph lane), col 2 = 1VM (bit 0),
 *              col 3 = 2VM (bit 1).
 *   subpage 1: col 0..3 = 3VM..6VM (bits 2..5).
 * Why: PERF morph cells are MENU_CELL_STATIC, so neither va_applyVoiceMarkers
 * nor menu_applyEffectMarkers can render them. The pot-clear path already
 * resolves PERF morph targets independently; this function adds the matching
 * visual presence indicator. Inputs: va_searchComplete,
 * va_searchPerfMorphMask, menu_getSubPage(), the compact view layout,
 * editDisplayBuffer.
 * Output: up to 4 CGRAM marker transactions. Caller: menu_repaintGeneric().
 * Affiliates: va_scanService(), va_queueMarkerTransaction(),
 * menuEffects_cellSeqLocked(), PERFORMANCE_PAGE table (menuPages.h A1).
 */
static void menu_applyPerfMarkers(void)
{
    uint8_t glyph_probe[8];
    uint8_t desired_base[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_row[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_col[4] = { 0u, 0u, 0u, 0u };
    uint8_t desired_valid = 0u;
    uint8_t subpage;
    uint8_t i;

    if (menu_activePage != PERFORMANCE_PAGE)
        return;

    subpage = menu_getSubPage();

    for (i = 0u; i < 4u; i++) {
        uint8_t automated = 0u;
        int8_t left;
        uint8_t start;

        if (subpage == 0u) {
            if (i == 0u)
                continue;               /* mrp (global) is never marked */
            if (i == 1u) {
                /* fxm: Pattern effect morph, or the FX-seq morph lane. */
                if (va_searchComplete &&
                    (va_searchPerfMorphMask & VA_PERF_MORPH_EFFECT_BIT) != 0u)
                    automated = 1u;
                if (!automated) {
                    menuEffects_cell_t fx_cell;

                    memset(&fx_cell, 0, sizeof(fx_cell));
                    fx_cell.kind = MENU_FX_CELL_MORPH_AMOUNT;
                    automated = menuEffects_cellSeqLocked(&fx_cell);
                }
            } else {
                /* i == 2 -> 1VM (bit 0), i == 3 -> 2VM (bit 1). */
                if (va_searchComplete &&
                    (va_searchPerfMorphMask &
                     (uint8_t)(1u << (i - 2u))) != 0u)
                    automated = 1u;
            }
        } else {
            /* subpage 1: i 0..3 -> 3VM..6VM (bits 2..5). */
            if (va_searchComplete &&
                (va_searchPerfMorphMask &
                 (uint8_t)(1u << (i + 2u))) != 0u)
                automated = 1u;
        }
        if (!automated)
            continue;

        start = (uint8_t)(4u * i);
        for (left = 0; left < 3 &&
             editDisplayBuffer[0][start + left] == ' '; left++)
            ;
        if (left < 3 && lcd_underlineGlyph(
                (uint8_t)editDisplayBuffer[0][start + left], glyph_probe)) {
            desired_base[i] =
                (uint8_t)editDisplayBuffer[0][start + left];
            marker_row[i] = 0u;
            marker_col[i] = (uint8_t)(start + left);
            desired_valid |= (uint8_t)(1u << i);
        }
    }
    va_queueMarkerTransaction(desired_base, desired_valid,
                              marker_row, marker_col);
}

/*
 * Expire the shared quiet period after held-step value edits.
 *
 * What: clears value-marker suppression only after the configured wrap-safe
 * quiet interval, then repaints once. Why: rapid detents should update text
 * immediately without redefining CGRAM for every value character. Inputs:
 * time_sysTick and overlay context. Output: one foreground repaint or a
 * discarded stale request. Affiliate: va_applyVoiceMarkers().
 */
static void va_underlineService(void)
{
    if ((va_underlineSuppressed & 0x0Fu) == 0u)
        return;
    /*
     * S078 P2 §B: the shared suppression/validity byte also serves the STEP
     * overlay, which runs on SEQ_PAGE. Admit that context so the debounce
     * survives there too (and S106 P8's GENERATOR_PAGE); every other
     * non-voice page still drops it.
     */
    if ((!menu_isVoicePage(menu_activePage) &&
         !((menu_activePage == SEQ_PAGE ||
            menu_activePage == GENERATOR_PAGE) && va_overlayActive)) ||
        !va_overlayActive || va_heldMask == 0u) {
        va_underlineSuppressed = 0u;
        return;
    }
    if ((uint16_t)(time_sysTick - va_lastEditTick) >=
        VOICE_AUTOMATION_UNDERLINE_QUIET_MS) {
        /* Clear suppression (lower nibble) so underline markers reappear.
         * Keep validity (upper nibble) so the parameter-domain working-value
         * cache continues to feed the display until the held mask changes or
         * the overlay exits. */
        va_underlineSuppressed &= 0xF0u;
        menu_repaint();
    }
}

/*
 * Refresh live Scene-setting values during playback.
 *
 * What: repaints the visible PERF Morph cells, VOICE/mix Scene-setting cells,
 * or an Effect page whose type labels values from live state, at a bounded
 * foreground cadence. Why: Scene target automation changes retained Scene
 * values and is intentionally not reset on voice retrigger, while CrumpBit's
 * Sync label follows tempo, so a display that repaints only on input shows
 * stale values. Inputs:
 * seq_isRunning(), time_sysTick, current page/cell context, and editModeActive.
 * Output: one ordinary menu_repaint() approximately every 125 ms on a
 * relevant page. The service never runs while the user is editing or while a
 * screensaver owns the LCD. Affiliates: seq_applySceneAutomation(),
 * menu_cellDisplayValue(), and menu_serviceRuntimeWidgets().
 */
static void menu_sceneLiveRefreshService(void)
{
    uint8_t activeSubPage;
    uint8_t i;
    uint8_t visible = 0u;

    if (!seq_isRunning() || screensaver_isActive() || editModeActive)
        return;

    if (menu_activePage == PERFORMANCE_PAGE) {
        visible = 1u;
    } else if (menu_isVoicePage(menu_activePage)) {
        activeSubPage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
        for (i = 0u; i < MENU_COMPACT_SCREEN_CELLS; i++) {
            menu_cell_t cell = menu_resolveCell(activeSubPage, i);

            if (va_sceneSearchBitForCell(&cell) != 0u) {
                visible = 1u;
                break;
            }
        }
    } else if (menu_activePage == EFFECT_PAGE) {
        /* S074: CrumpBit's Sync division follows the live tempo. */
        visible = menuEffects_liveRefreshWanted();
    }

    if (!visible ||
        (uint16_t)(time_sysTick - menu_sceneLiveRefreshTick) <
            SCENE_LIVE_REFRESH_INTERVAL_MS)
        return;

    menu_sceneLiveRefreshTick = time_sysTick;
    menu_repaint();
}

/*
 * Write one adjusted VOICE parameter to every physically held step.
 *
 * What: seeds from the parameter-domain working-value cache (if mid-edit),
 * else from the stored automation value, else from the read-only displayed
 * endpoint. Applies the delta and clamps using the same
 * menu_clampCellValue() path as normal parameter editing. The clamped result
 * is cached so the next detent seeds from it directly, then saturated to the
 * 7-bit storage domain and written to every held step.
 * Why: held edits are Pattern-only and must never call endpoint commit, DSP,
 * or Autosave code. The working-value cache avoids re-resolving the held value
 * between consecutive detents, keeping edit responsiveness consistent with
 * the normal edit path's feel.
 * Inputs: visible column and signed adjustment. Outputs: Pattern pool writes,
 * working-value cache update, search result bit, and coalesced repaint.
 * Affiliates: patSvc_writeStepAutomation(), va_resolveHeldValue(),
 * menu_clampCellValue(), and Menu's ordinary display pipeline.
 */
static void va_writeAutomationFromKnob(uint8_t knobNr, int8_t delta)
{
    uint8_t activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    menu_cell_t cell;
    instrument_param_id_t target;
    uint8_t stored7;
    uint16_t value;
    int32_t next;
    uint8_t i;
    uint8_t wrote = 0u;

    if (knobNr >= 4u || !menu_isVoicePage(menu_activePage) ||
        !va_overlayActive)
        return;
    cell = menu_resolveCell(activePage, knobNr);
    if (cell.kind == MENU_CELL_INSTRUMENT) {
        target = instrumentParam_make(menu_voicePageToSlot(menu_activePage),
                                      cell.descriptor_index);
    } else if (cell.kind == MENU_CELL_SCENE_SETTING) {
        target = menu_sceneSettingAutomationTarget(&cell);
        if (target == INSTRUMENT_PARAM_INVALID)
            return;
    } else if (menu_kitSettingT7Layer(&cell) < SCENE_TRACK7_DECAY_LAYERS) {
        /* S104 P1: held-step edits of a Tetrakt track-7 decay cell write the
         * slot-6 decay row on the held (track-7) steps; the drain routes them
         * to track 7. */
        target = instrumentParam_make(menu_voicePageToSlot(menu_activePage),
                                      cell.descriptor_index);
    } else {
        return;
    }

    /*
     * S096 P1 SD2 (plan §4.3, R5): a bit cell on held steps writes the whole
     * mask.
     *
     * What:       the mask seed is the working cache, else the held lock,
     *             else the row's Normal value; a turn right sets this cell's
     *             bit, left clears it; every held step stores the mask (the
     *             step's layer set). Every visible bit cell of the same row
     *             takes the mask as its working value, so the four redraw
     *             together and are underlined at once. Only the turned cell
     *             is held back from the underline for the edit flash.
     * Why:        a step lock is a snapshot of all four layers (T-Q8): the
     *             page shows that the moment one cell is toggled.
     */
    if (cell.kind == MENU_CELL_INSTRUMENT && cell.bit_plus1) {
        const kit_instrument_slot_t *slotData =
            scene_instrumentSlotConst(scene_getActiveIndex(), cell.slot);
        const uint8_t bit = (uint8_t)(1u << (cell.bit_plus1 - 1u));
        uint8_t mask;
        uint8_t p;

        if (va_underlineSuppressed & (uint8_t)(0x10u << knobNr))
            mask = va_workingValue[knobNr];
        else if (va_resolveHeldValue(target, &stored7))
            mask = va_storedToParam(stored7);
        else if (slotData && cell.descriptor_index < INSTRUMENT_PARAM_COUNT)
            mask = slotData->parameter_images.instrument_parameters[cell.descriptor_index];
        else
            mask = 0u;
        if (delta > 0)
            mask |= bit;
        else if (delta < 0)
            mask &= (uint8_t)~bit;
        mask &= 0x0Fu;
        for (i = 0u; i < va_heldCount; i++) {
            if (patSvc_writeStepAutomation(
                    menu_shownPattern, menu_activeVoice,
                    buttonHandler_visibleStep(va_heldOrder[i]), target, mask))
                wrote = 1u;
        }
        if (wrote) {
            va_searchSetBit(cell.descriptor_index);
            for (p = 0u; p < 4u; p++) {
                menu_cell_t other = menu_resolveCell(activePage, p);

                if (other.kind == MENU_CELL_INSTRUMENT && other.bit_plus1 &&
                    other.descriptor_index == cell.descriptor_index) {
                    va_workingValue[p] = mask;
                    va_underlineSuppressed |= (uint8_t)(0x10u << p);
                }
            }
            va_underlineSuppressed |= (uint8_t)(1u << knobNr);
            va_lastEditTick = time_sysTick;
            menu_knobs_dirty = 1u;
        }
        return;
    }

    /* Seed: working cache if validity bit set, else the stored parameter value,
     * else the read-only displayed endpoint for first creation. */
    if (va_underlineSuppressed & (uint8_t)(0x10u << knobNr))
        value = (uint16_t)va_workingValue[knobNr];
    else if (va_resolveHeldValue(target, &stored7))
        value = (uint16_t)(
            (cell.kind == MENU_CELL_SCENE_SETTING &&
             cell.scene_setting == MENU_SCENE_SETTING_VOICE_MORPH)
                ? menu_morphAutomationExpand(stored7)
                : va_storedToParam(stored7));
    else
        value = menu_cellDisplayValue(&cell);

    /* Apply delta and clamp identically to the normal pot/encoder path. */
    next = (int32_t)value + (int32_t)delta;
    if (next < 0)     next = 0;
    if (next > 65535)  next = 65535;
    value = (uint16_t)next;
    menu_clampCellValue(&cell, &value);

    /* Cache the clamped parameter-domain value for the next detent. */
    va_workingValue[knobNr] = (value > 255u) ? 255u : (uint8_t)value;

    /*
     * Saturate parameter-domain values to Pattern's seven-bit storage. Voice
     * Morph is the one Scene target whose visible domain is 0..255, so it uses
     * the explicit endpoint-preserving conversion instead of a plain clamp.
     */
    if (cell.kind == MENU_CELL_SCENE_SETTING &&
        cell.scene_setting == MENU_SCENE_SETTING_VOICE_MORPH)
        stored7 = menu_morphAutomationStore((uint8_t)value);
    else
        stored7 = (value > 127u) ? 127u : (uint8_t)value;
    for (i = 0u; i < va_heldCount; i++) {
        if (patSvc_writeStepAutomation(
                menu_shownPattern, menu_activeVoice,
                buttonHandler_visibleStep(va_heldOrder[i]), target, stored7))
            wrote = 1u;
    }
    if (wrote) {
        /*
         * Mark the just-written automation target immediately.
         *
         * Instrument cells update the descriptor bitmask used by the
         * Pattern-wide name markers. Scene-setting cells update the compact
         * Scene-target mask so the underline appears on the next repaint,
         * without waiting for va_scanService() to complete its bounded sweep.
         * Both paths preserve the edit-flash suppression and dirty repaint.
         */
        if (cell.kind == MENU_CELL_INSTRUMENT)
            va_searchSetBit(cell.descriptor_index);
        else if (cell.kind == MENU_CELL_SCENE_SETTING)
            va_searchSceneMask |= va_sceneSearchBitForCell(&cell);
        va_underlineSuppressed |= (uint8_t)((1u << knobNr) | (0x10u << knobNr));
        va_lastEditTick = time_sysTick;
        menu_knobs_dirty = 1u;
    }
}

/* -----------------------------------------------------------------------
** S078 P2 §A/§B — multi-step specials and STEP track automation overlay
** ----------------------------------------------------------------------- */

/*
 * Write one step special (velocity, note, or probability) to every physically
 * held step, or to the single selected step when only one is held.
 *
 * What: when two or more SEQ buttons are physically held in STEP mode, the
 * adjusted value is written to all of them through the same
 * PatternStackService setter the single-step path uses; with fewer than two
 * held steps it degenerates to the existing single-step write. Why: multi-step
 * editing reuses the step-specials commit path, and PatternStackService
 * already validates coordinates and owns pool allocation, so no new storage
 * state is needed. Inputs: viewed pattern, active track, the new value, and a
 * setter with the shared (scene, track, step, value) signature. Output: the
 * setter is called once per held step (or once for the selected step);
 * nothing is mutated when the mask is empty. Affiliates:
 * buttonHandler_seqHeldMask(), buttonHandler_visibleStep(),
 * patSvc_setStepVolume/Note/Condition/Roll/Timing/Rhythm/Fill. Called from the
 * PAR_STEP_* arms in menu_parseGlobalParam()
 * (reached through menu_cellCommitValue() -> menu_sendEditedParameter()).
 */
static void menu_broadcastStepSpecial(
    uint8_t scene, uint8_t track, uint8_t value,
    uint8_t (*setter)(uint8_t, uint8_t, uint8_t, uint8_t))
{
    uint16_t mask = buttonHandler_seqHeldMask();
    uint8_t i;

    if (__builtin_popcount(mask) < 2) {
        setter(scene, track, parameter_values[PAR_ACTIVE_STEP], value);
        return;
    }
    for (i = 0u; i < 16u; i++) {
        if (mask & (uint16_t)(1u << i))
            setter(scene, track, buttonHandler_visibleStep(i), value);
    }
}

/*
 * Map a SEQ_PAGE subpage-0 cell position to its track automation target.
 *
 * What: position 0 is track length, 1 is track scale, and 2 is track shuffle;
 * any other position is not automatable. Why: only these three track timing
 * parameters have SCENE_MOD_TARGET_KIND_TRACK_* rows in SceneModTargets.c
 * (IDs 405..411 length, 412..418 scale, 419..425 shuffle), and the STEP
 * held-step overlay edits exactly them as step automation. Inputs: absolute
 * cell position 0..7 on SEQ_PAGE subpage 0 and the active track 0..6. Output:
 * the canonical Scene mod target ID, or INSTRUMENT_PARAM_INVALID for a
 * non-automatable position or invalid track. The ID is computed from the
 * table's contiguous seven-row-per-kind layout and then re-validated through
 * sceneModTarget_descriptor(), so a future table reorder degrades to "not
 * automatable" instead of writing the wrong target. Accessors:
 * sa_writeAutomationFromKnob(), sa_clearAutomationFromKnob(),
 * sa_applyTrackMarkers(), sa_refreshAutomationLeds(), menu_parseKnobDelta()
 * (STEP overlay intercept), menu_encoderChangeParameter(), and (S078 P3)
 * menu_knobClearTarget() for the SEQ_PAGE pot clear. Affiliate:
 * va_seqTrackSearchBit(), which applies the same kind/voice_slot validation
 * from the opposite direction (stored target -> cell bit).
 */
static instrument_param_id_t menu_seqCellToTrackTarget(
    uint8_t cell_position, uint8_t track)
{
    uint16_t base;
    instrument_param_id_t id;
    const scene_mod_target_descriptor_t *descriptor;

    if (track >= NUM_TRACKS)
        return INSTRUMENT_PARAM_INVALID;
    switch (cell_position) {
    /* S106 P7 (D1): cell 2 `shf` has no target; its former IDs are
     * generator lanes. */
    case 0u: base = INSTRUMENT_VOICE_ID_COUNT + 21u; break; /* length  */
    case 1u: base = INSTRUMENT_VOICE_ID_COUNT + 28u; break; /* scale   */
    default: return INSTRUMENT_PARAM_INVALID;
    }
    id = (instrument_param_id_t)(base + track);
    descriptor = sceneModTarget_descriptor(id);
    if (!descriptor || descriptor->voice_slot != track)
        return INSTRUMENT_PARAM_INVALID;
    if ((cell_position == 0u &&
         descriptor->kind != SCENE_MOD_TARGET_KIND_TRACK_LENGTH) ||
        (cell_position == 1u &&
         descriptor->kind != SCENE_MOD_TARGET_KIND_TRACK_SCALE))
        return INSTRUMENT_PARAM_INVALID;
    return id;
}

/*
 * The STEP-style held-step overlay's page dispatch (S106 P8; W4, SD-1).
 *
 * What: sa_pageActive() is 1 on the two pages that run the sa_* held-step
 * family - STEP's track settings (SEQ_PAGE) and the Generator page.
 * sa_cellTarget() maps a sub-page-0 cell to its Pattern target on the shown
 * page: STEP's length/scale (menu_seqCellToTrackTarget()) or a generator
 * field's lane (menu_genCellLaneTarget()). sa_storedToCell() turns a stored
 * automation value into the cell's value domain: identity on STEP, the
 * field's bits of the lane byte on the Generator page. sa_searchHit() reads
 * the cell's name-underline bit from the page's search result.
 * Why: the sa_* functions are shared, so one predicate and one map serve
 * both pages. menu_seqCellToTrackTarget() itself is not page-dispatched,
 * because the MIDI timing path (menu_clearTrackTimingOverrideFor()) calls
 * it on any page.
 * Inputs: cell position 0..7 (sub-page 0), stored 7-bit values; reads
 * menu_activePage, menu_activeVoice, va_searchSceneMask. Outputs: as above.
 * Accessors: sa_writeAutomationFromKnob(), sa_clearAutomationFromKnob(),
 * sa_refreshAutomationLeds(), sa_applyTrackMarkers(), the encoder and pot
 * dispatch. Affiliates: menu_genCellLaneTarget(), menu_genStoredToCell(),
 * menu_genCellSearchHit(), VA_SEARCH_SCENE_TRACK_BIT().
 */
static uint8_t sa_pageActive(void)
{
    return (uint8_t)(menu_activePage == SEQ_PAGE ||
                     menu_activePage == GENERATOR_PAGE);
}

static instrument_param_id_t sa_cellTarget(uint8_t pos)
{
    if (menu_activePage == GENERATOR_PAGE)
        return (instrument_param_id_t)menu_genCellLaneTarget(pos,
                                                             menu_activeVoice);
    return menu_seqCellToTrackTarget(pos, menu_activeVoice);
}

static uint8_t sa_storedToCell(uint8_t pos, uint8_t stored)
{
    return (menu_activePage == GENERATOR_PAGE)
        ? menu_genStoredToCell(pos, stored) : stored;
}

static uint8_t sa_searchHit(uint8_t pos)
{
    if (menu_activePage == GENERATOR_PAGE)
        return menu_genCellSearchHit(pos, va_searchSceneMask);
    return (uint8_t)((va_searchSceneMask & VA_SEARCH_SCENE_TRACK_BIT(pos)) != 0u);
}

/*
 * Clear a track length/scale/shuffle step override and its Scene dirty bit
 * (S081 §5.2, R12).
 *
 * What: calls presetMorph_clearTrackParamStepOverride() for the active track and
 * the given lane, then clears the matching Scene-automation dirty bit through
 * seq_clearSceneAutomationBit(). Why: a menu edit of a track timing parameter
 * must clear the automation override so the new value takes effect immediately
 * (length included: R12 covers every non-Instrument parameter), and the held
 * Scene bit must clear so the transport restore cannot revert the edit. Inputs:
 * the SEQ cell position (0 length, 1 scale, 2 shuffle) and the
 * presetMorph_trackParam_t lane. Affiliates: menu_seqCellToTrackTarget(),
 * presetMorph_clearTrackParamStepOverride(), seq_clearSceneAutomationBit().
 */
/* S083: MIDI writes a track timing target of any track (plan C2), not only
** the active one. */
static void menu_clearTrackTimingOverrideFor(uint8_t track,
                                             uint8_t cell_position,
                                             presetMorph_trackParam_t param)
{
    uint16_t target = (uint16_t)menu_seqCellToTrackTarget(cell_position, track);
    uint8_t index;

    presetMorph_clearTrackParamStepOverride(track, param);
    if (target != (uint16_t)INSTRUMENT_PARAM_INVALID &&
        sceneModTarget_indexFromId(target, &index))
        seq_clearSceneAutomationBit(index);
}

static void menu_clearTrackTimingOverride(uint8_t cell_position,
                                          presetMorph_trackParam_t param)
{
    menu_clearTrackTimingOverrideFor(menu_getActiveVoice(), cell_position,
                                     param);
}

/*
 * Write one track automation parameter to every held step (S078 P2 §B).
 *
 * What: resolves the cell position to a track target, seeds the value from the
 * working-value cache (mid-edit), else the newest exact held automation value,
 * else the retained parameter display value, then applies the delta with the
 * same menu_clampCellValue() path as ordinary editing. Why: held edits are
 * Pattern-only and must never call endpoint commit, DSP, or AutoSave code; the
 * clamped parameter-domain result is cached for the next detent so successive
 * turns feel like the normal edit path. Inputs: absolute cell position (0..7
 * on SEQ_PAGE subpage 0) and a signed delta. Output:
 * patSvc_writeStepAutomation() for every held step, the working-value cache,
 * the SEQ search bit VA_SEARCH_SCENE_TRACK_BIT(cell) in va_searchSceneMask
 * (S078 P3), edit-flash suppression, and the coalesced repaint flag.
 * Affiliates: menu_seqCellToTrackTarget(), va_resolveHeldValue(),
 * va_formatValue3().
 * S106 P8 (W4, Q3): also the Generator page's held-step field edit. There
 * the cell's value is a field, while each held step stores its lane's
 * byte: the seed reads the field from the newest held lane byte, else
 * from the viewed Scene's stored Normal lane (Q17; never the Morph view
 * or an overlay), and each held step gets its own lane byte with only
 * this field's bits replaced (L10, menu_genHeldLaneByte()). No Scene byte
 * is written, so releasing the steps leaves the page's values as they were
 * before the hold.
 */
static void sa_writeAutomationFromKnob(uint8_t cellPos, int8_t delta)
{
    instrument_param_id_t target;
    uint8_t activePage;
    uint8_t knob_idx;
    menu_cell_t cell;
    uint16_t value;
    int32_t next;
    uint8_t stored7;
    uint8_t wrote = 0u;
    uint8_t i;

    if (!va_overlayActive || !sa_pageActive() ||
        (menuIndex & MASK_PAGE) != 0u)
        return;
    target = sa_cellTarget(cellPos);
    if (target == INSTRUMENT_PARAM_INVALID)
        return;

    activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    knob_idx = (uint8_t)(cellPos & 3u);
    cell = menu_resolveCell(activePage, cellPos);

    /* Seed: working cache if valid, else the stored held automation value,
     * else the retained parameter value for first creation (Q17: a lane's
     * stored Normal value on the Generator page). */
    if (va_underlineSuppressed & (uint8_t)(0x10u << knob_idx))
        value = (uint16_t)va_workingValue[knob_idx];
    else if (va_resolveHeldValue(target, &stored7))
        value = (uint16_t)sa_storedToCell(cellPos, stored7);
    else if (menu_activePage == GENERATOR_PAGE)
        value = (uint16_t)menu_genNormalCellValue(cellPos);   /* Q17 */
    else
        value = menu_cellDisplayValue(&cell);

    next = (int32_t)value + (int32_t)delta;
    if (next < 0)      next = 0;
    if (next > 65535)  next = 65535;
    value = (uint16_t)next;
    menu_clampCellValue(&cell, &value);

    va_workingValue[knob_idx] = (value > 255u) ? 255u : (uint8_t)value;
    stored7 = (value > 127u) ? 127u : (uint8_t)value;

    for (i = 0u; i < va_heldCount; i++) {
        const uint8_t step = buttonHandler_visibleStep(va_heldOrder[i]);
        uint8_t v7 = stored7;

        /* S106 P8 (L10): each held step keeps its own other field. */
        if (menu_activePage == GENERATOR_PAGE) {
            uint8_t own = 0u;
            const uint8_t have = pat_findStepAutomation(
                menu_shownPattern, menu_activeVoice, step, target, &own);

            v7 = menu_genHeldLaneByte(cellPos, have, own, (uint8_t)value);
        }
        if (patSvc_writeStepAutomation(menu_shownPattern, menu_activeVoice,
                                       step, target, v7))
            wrote = 1u;
    }

    if (wrote) {
        /*
         * S078 P3: mark the SEQ_PAGE search result now, exactly as the VOICE
         * held write sets its search bit (va_searchSetBit()). What: ORs this
         * cell's VA_SEARCH_SCENE_TRACK_BIT into va_searchSceneMask. Why: a
         * completed search is never re-run by va_scanService(), and a running
         * one may already have passed the held steps (or the write may still
         * sit in the patSvc FIFO), so without this bit the `len`/`scl`/`shf`
         * name would not underline when the steps are released. knob_idx ==
         * cellPos here, because only cells 0..2 resolve to a valid target.
         * Then hold the edit-flash suppression exactly like the VOICE overlay.
         * Reader: sa_applyTrackMarkers() (name branch). Affiliates:
         * va_scanService(), va_searchRestart().
         */
        va_searchSceneMask |= (menu_activePage == GENERATOR_PAGE)
            ? menu_genSearchBit(target, menu_activeVoice)    /* S106 P8 */
            : VA_SEARCH_SCENE_TRACK_BIT(knob_idx);
        va_underlineSuppressed |=
            (uint8_t)((1u << knob_idx) | (0x10u << knob_idx));
        va_lastEditTick = time_sysTick;
        menu_knobs_dirty = 1u;
    }
}

/*
 * Remove one track parameter's automation from every held step (S078 P2 §B).
 *
 * What: called when the STEP overlay intercepts a copy/clear clear-mode pot
 * turn while SEQ steps are held; removes the resolved track target from each
 * held step, restarts the active-track search, and refreshes LEDs and the
 * frame. Why: the copy/clear default pot action clears a whole track (all 128
 * steps), which would over-clear when only some steps are held. Because only
 * the held steps lose the target, other steps may still carry it, so the name
 * underline must be found again by a rescan, not dropped
 * (menu_automationTargetCleared() is for whole-track clears only, S078 P3).
 * Inputs: absolute cell position (0..7). Output: per-held-step automation
 * removal, a restarted search, LED refresh, and a repaint. Accessor:
 * menu_parseKnobDelta() STEP overlay intercept. Affiliates:
 * copyClear_isClearMode(), patSvc_removeStepAutomation(), va_searchRestart(),
 * sa_refreshAutomationLeds(), sa_applyTrackMarkers().
 * S106 P8: also the Generator page (a held-step lane clear).
 */
static void sa_clearAutomationFromKnob(uint8_t cellPos)
{
    instrument_param_id_t target;
    uint8_t knob_idx = (uint8_t)(cellPos & 3u);
    uint8_t i;

    if (!va_overlayActive || !sa_pageActive() ||
        (menuIndex & MASK_PAGE) != 0u)
        return;
    target = sa_cellTarget(cellPos);
    if (target == INSTRUMENT_PARAM_INVALID)
        return;

    for (i = 0u; i < va_heldCount; i++) {
        (void)patSvc_removeStepAutomation(
            menu_shownPattern, menu_activeVoice,
            buttonHandler_visibleStep(va_heldOrder[i]), target);
    }

    /* Drop the working-value validity so the display re-seeds from the
     * retained value now that the held automation is gone. */
    va_underlineSuppressed &= (uint8_t)~(uint8_t)(0x10u << knob_idx);
    /*
     * S078 P3: restart the SEQ_PAGE search instead of dropping the bit.
     * What: clears the result and rescans the active track (32 passes). Why:
     * this clear covers only the held steps, so the `len`/`scl`/`shf` name
     * must stay underlined if any other step still carries the target; only a
     * full rescan can show that. The name stays blank until the rescan
     * completes, the same behaviour as the STEP automation editor's deletes.
     * Output: va_search* reset. Affiliates: va_scanService(),
     * menu_stepAutomationExecuteItem0().
     */
    va_searchRestart();
    sa_refreshAutomationLeds();
    menu_repaint();
}

/*
 * Show step-automation presence on the LED row for the focused track parameter.
 *
 * What: while the overlay is clicked into one automatable track cell, lights
 * every visible step that contains that exact target and blinks the physically
 * held steps; for a non-automatable cell it restores the ordinary pattern
 * track LEDs. Why: the STEP overlay follows the VOICE overlay's LED contract,
 * giving per-step feedback for the parameter being edited. Inputs: menuIndex
 * (visible cell), menu_activeVoice, menu_shownPattern, va_heldMask. Output:
 * the STEP1..STEP16 remembered LED state. Affiliates:
 * led_updateAutomationStepView(), led_updatePatternTrackView().
 * S106 P8: the Generator page's clicked-in field shows the steps that carry
 * its lane (Q3).
 */
static void sa_refreshAutomationLeds(void)
{
    uint8_t pos;
    instrument_param_id_t target;

    if (!va_overlayActive || !sa_pageActive())
        return;
    if (!editModeActive)
        return;

    pos = (uint8_t)(menuIndex & MASK_PARAMETER);
    /* Only subpage 0 holds automatable track cells; any other subpage shows
     * the ordinary pattern track LEDs. */
    target = ((menuIndex & MASK_PAGE) == 0u)
        ? sa_cellTarget(pos)
        : INSTRUMENT_PARAM_INVALID;

    if (target != INSTRUMENT_PARAM_INVALID) {
        led_updateAutomationStepView(menu_activeVoice, menu_shownPattern,
                                     target, va_heldMask);
    } else {
        led_updatePatternTrackView(menu_activeVoice, menu_shownPattern,
                                   buttonHandler_selectedStep, 0u);
    }
}

/*
 * Apply underline markers for the STEP track-settings page (S078 P2 §B / P3).
 *
 * What: on SEQ_PAGE subpage 0, applies the VOICE one-marker-per-cell rule to
 * the three automatable track cells (`len`, `scl`, `shf`):
 *   - held value: while the held-step overlay is active and a held step
 *     carries the cell's target, the cell shows the newest held value
 *     (working value mid-edit) and that value is underlined (row 1);
 *   - name: otherwise, once the active-track search is complete and found
 *     the target anywhere on the track, the parameter name is underlined
 *     (row 0; overview: first character of the short name; clicked-in view:
 *     first character of the long name at columns 8..15).
 * Non-automatable cells (play mode, MIDI channel, MIDI note) never mark.
 * Why: S078 P3 Bug 1 - the former name branch depended on a presence byte set
 * only when the value branch already applied, so it never ran, and the pass
 * returned without the overlay, so automated track parameters were never
 * underlined on the top row. The S074 rule holds here too: the underline
 * reports stored data, whatever the transport, track length, or held state.
 * Inputs: menuIndex, editModeActive, va_overlayActive with the shared held
 * list and working values, va_searchComplete/va_searchSceneMask, and
 * editDisplayBuffer as formatted by menu_repaintGeneric(). Output: one
 * va_queueMarkerTransaction() per SEQ subpage-0 frame (also with no markers,
 * so stale CGRAM marks are retired). Accessor: menu_repaintGeneric() (after
 * the VOICE/Effect/PERF marker passes, which return at once on SEQ_PAGE).
 * Affiliates: menu_seqCellToTrackTarget(), va_resolveHeldValue(),
 * va_formatValue3(), VA_SEARCH_SCENE_TRACK_BIT(), va_scanService(),
 * va_queueMarkerTransaction(), va_applyVoiceMarkers() (the reference rule).
 * S106 P8: the Generator page's field cells mark the same way (G32);
 * sa_cellTarget()/sa_storedToCell()/sa_searchHit() carry the page's map.
 */
static void sa_applyTrackMarkers(void)
{
    uint8_t glyph_probe[8];
    uint8_t desired_base[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_row[4] = { 0u, 0u, 0u, 0u };
    uint8_t marker_col[4] = { 0u, 0u, 0u, 0u };
    uint8_t desired_valid = 0u;
    uint8_t activePage;
    uint8_t is2ndPage;

    /* S078 P3: runs on SEQ_PAGE with or without the held-step overlay; the
     * held-value branches below test va_overlayActive themselves. S106 P8:
     * the Generator page's field cells mark the same way (G32). */
    if (!sa_pageActive())
        return;

    activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    if (activePage != 0u)
        return; /* Only subpage 0 (track settings) has automatable cells. */
    is2ndPage = (uint8_t)(((menuIndex & MASK_PARAMETER) > 3u) ? 4u : 0u);

    if (editModeActive) {
        uint8_t pos = (uint8_t)(menuIndex & MASK_PARAMETER);
        uint8_t knob_idx = (uint8_t)(pos & 3u);
        uint8_t suppress_bit = (uint8_t)(1u << knob_idx);
        uint8_t validity_bit = (uint8_t)(suppress_bit << 4u);
        uint8_t value7;
        instrument_param_id_t target =
            sa_cellTarget(pos);

        if (target == INSTRUMENT_PARAM_INVALID) {
            /* Non-automatable cell: no marker. */
        } else if (va_overlayActive &&
                   va_resolveHeldValue(target, &value7)) {
            menu_cell_t cell = menu_resolveCell(activePage, pos);
            char val_text[3];
            uint8_t display_val =
                (va_underlineSuppressed & validity_bit)
                    ? va_workingValue[knob_idx]
                    : sa_storedToCell(pos, value7);
            int8_t right;

            va_formatValue3(&cell, display_val, val_text);
            memcpy(&editDisplayBuffer[1][13], val_text, 3u);
            if ((va_underlineSuppressed & suppress_bit) == 0u) {
                for (right = 15; right >= 13 &&
                     editDisplayBuffer[1][right] == ' '; right--)
                    ;
                if (right >= 13 && lcd_underlineGlyph(
                        (uint8_t)editDisplayBuffer[1][right], glyph_probe)) {
                    desired_base[0] = (uint8_t)editDisplayBuffer[1][right];
                    marker_row[0] = 1u;
                    marker_col[0] = (uint8_t)right;
                    desired_valid = 0x01u;
                }
            }
        } else if (va_searchComplete &&
                   sa_searchHit(pos) &&
                   (va_underlineSuppressed & suppress_bit) == 0u) {
            /*
             * S078 P3 clicked-in name marker. What: underlines the first
             * character of the long name that menu_repaintGeneric() writes
             * at editDisplayBuffer[0][8..15] for static cells (columns 0..7
             * hold the category). Why: same name-marker rule as the VOICE
             * clicked-in view (va_applyVoiceMarkers()); `pos` is 0..2
             * because the target resolved. Output: CGRAM slot 0 request.
             */
            int8_t left;
            for (left = 8; left < 16 &&
                 editDisplayBuffer[0][left] == ' '; left++)
                ;
            if (left < 16 && lcd_underlineGlyph(
                    (uint8_t)editDisplayBuffer[0][left], glyph_probe)) {
                desired_base[0] = (uint8_t)editDisplayBuffer[0][left];
                marker_row[0] = 0u;
                marker_col[0] = (uint8_t)left;
                desired_valid = 0x01u;
            }
        }
    } else {
        uint8_t i;

        for (i = 0u; i < 4u; i++) {
            uint8_t pos = (uint8_t)(is2ndPage + i);
            uint8_t start = (uint8_t)(4u * i);
            uint8_t value7;
            instrument_param_id_t target =
                sa_cellTarget(pos);
            uint8_t suppress_bit = (uint8_t)(1u << (pos & 3u));
            uint8_t validity_bit = (uint8_t)(suppress_bit << 4u);

            if (target == INSTRUMENT_PARAM_INVALID)
                continue;
            if (va_overlayActive && va_resolveHeldValue(target, &value7)) {
                menu_cell_t cell = menu_resolveCell(activePage, pos);
                char val_text[3];
                uint8_t display_val =
                    (va_underlineSuppressed & validity_bit)
                        ? va_workingValue[pos & 3u]
                        : sa_storedToCell(pos, value7);
                int8_t right;

                va_formatValue3(&cell, display_val, val_text);
                memcpy(&editDisplayBuffer[1][start], val_text, 3u);
                if ((va_underlineSuppressed & suppress_bit) == 0u) {
                    for (right = 2; right >= 0 && val_text[right] == ' '; right--)
                        ;
                    if (right >= 0 && lcd_underlineGlyph(
                            (uint8_t)val_text[right], glyph_probe)) {
                        desired_base[i] = (uint8_t)val_text[right];
                        marker_row[i] = 1u;
                        marker_col[i] = (uint8_t)(start + right);
                        desired_valid |= (uint8_t)(1u << i);
                    }
                }
            } else if (va_searchComplete &&
                       sa_searchHit(pos) &&
                       (va_underlineSuppressed & suppress_bit) == 0u) {
                /*
                 * S078 P3 overview name marker. What: underlines the first
                 * non-space character of the cell's short name on row 0 (the
                 * active cell may be upper-cased by upr_three(); the glyph
                 * table covers both cases). Why: replaces the unreachable
                 * former STEP presence-mask branch with the Pattern-wide
                 * search result, so the name marks with or without held steps.
                 */
                int8_t left;
                for (left = 0; left < 3 &&
                     editDisplayBuffer[0][start + left] == ' '; left++)
                    ;
                if (left < 3 && lcd_underlineGlyph(
                        (uint8_t)editDisplayBuffer[0][start + left],
                        glyph_probe)) {
                    desired_base[i] =
                        (uint8_t)editDisplayBuffer[0][start + left];
                    marker_row[i] = 0u;
                    marker_col[i] = (uint8_t)(start + left);
                    desired_valid |= (uint8_t)(1u << i);
                }
            }
        }
    }

    va_queueMarkerTransaction(desired_base, desired_valid,
                              marker_row, marker_col);
}

/*
 * Enter the STEP held-step track automation overlay (S078 P2 §B).
 *
 * What: shows the SEQ_PAGE track-settings front page for the pressed track and
 * arms the shared held/marker state for the STEP context, refreshes the step
 * LEDs, and repaints. Why: holding SEQ steps and pressing a
 * TRACK button must turn the track timing cells into a per-held-step automation
 * editor without disturbing the retained Pattern values. Inputs: voiceNr (the
 * pressed track 0..6). Output: menu_activePage == SEQ_PAGE, menuIndex on
 * subpage 0, va_overlayActive set, held order seeded from the physical mask,
 * step LEDs refreshed. Name underlines come from the SEQ_PAGE active-track
 * search (S078 P3), which menu_setActiveVoice() (track change) or
 * menu_switchPage() (entry from another page) restarts when needed; held
 * value markers are resolved live by sa_applyTrackMarkers(). Caller:
 * handleVoiceButton() in buttonHandler.c when buttonHandler_seqHeldMask() is
 * nonzero. Affiliates: menu_setActiveVoice(), menu_switchPage(),
 * va_updateHeldState(), va_searchRestart(), sa_refreshAutomationLeds(),
 * sa_applyTrackMarkers().
 */
void menu_enterStepTrackAutomationOverlay(uint8_t voiceNr)
{
    /* S082 P3: an unlocked background Bank load keeps menu_storageBusy set
     * but frees every page except Load/Save
     * (menu_backgroundLoadReleasesPanel()). */
    if (voiceNr >= NUM_TRACKS ||
        (menu_storageBusy && !menu_backgroundLoadReleasesPanel()))
        return;

    menu_setActiveVoice(voiceNr);
    if (menu_activePage != SEQ_PAGE)
        menu_switchPage(SEQ_PAGE);
    menu_showStepTrackSettingsFirstHalf();
    pat_applyTrackSettingsToMenu(menu_shownPattern, menu_activeVoice);
    /* A fresh overlay entry always starts in the four-cell overview, matching
     * the ordinary STEP track-settings entry that menu_switchPage() gives. */
    editModeActive = 0u;

    /* Arm the shared overlay state only after any page switch, because
     * leaving a voice page resets it. */
    va_overlayActive = 1u;
    va_underlineSuppressed = 0u;
    va_heldMask = 0u;
    va_heldCount = 0u;
    memset(va_workingValue, 0, sizeof(va_workingValue));

    /* Build the newest-first held order immediately so the first frame can
     * resolve held automation values and the LED row. */
    va_updateHeldState();
    sa_refreshAutomationLeds();
    menu_repaint();
}

/*
 * One static-page row (S097 P1 item 1).
 *
 * What: the row of a page id and sub-page from menuStaticPages[] (menuPages.h),
 * or the shared all-zero row (every cell TEXT_EMPTY / PAR_NONE) for a page with
 * no table block. Why: the former menuPages[NUM_PAGES][NUM_SUB_PAGES] held
 * all-zero rows for those pages; this returns the same contents.
 * Inputs: page < NUM_PAGES, subPage < NUM_SUB_PAGES (all callers bound it).
 * Outputs: pointer to a const row. Affiliates: menuStaticPageSlot[].
 */
static const Page menu_emptyPageRow;

static const Page *menu_pageRow(uint8_t page, uint8_t subPage)
{
    uint8_t slot = (page < NUM_PAGES) ? menuStaticPageSlot[page] : 0u;

    if (slot == 0u)
        return &menu_emptyPageRow;
    return &menuStaticPages[slot - 1u][subPage];
}

static menu_cell_t menu_resolveCellAbsolute(uint8_t subPage, uint8_t position)
{
    menu_cell_t cell;
    const Page *page;

    memset(&cell, 0, sizeof(cell));
    cell.kind = MENU_CELL_EMPTY;
    cell.static_param = PAR_NONE;
    cell.text_id = TEXT_EMPTY;
    cell.descriptor_index = INSTRUMENT_MENU_EMPTY;

    /*
     * Resolve one absolute menu cell without assuming one global parameter ID
     * namespace.
     *
     * Static pages still come from menuStaticPages[][] and parameter_values[]. Voice
     * pages now come from the active Scene slot's instrument descriptors: the
     * descriptor supplies text/dtype and descriptor_index supplies the storage
     * cell in SceneData. This keeps old global/Pattern pages stable while
     * removing the false overlap between flat PAR_* ids and instrument ids.
     * Voice callers may pass absolute positions 0..15; static callers remain
     * limited to the old 0..7 Page structure.
     */
    if (subPage >= NUM_SUB_PAGES)
        return cell;

    if (menu_isVoicePage(menu_activePage)) {
        const kit_instrument_slot_t *slot;
        uint8_t slot_index = menu_voicePageToSlot(menu_activePage);

        if (position >= INSTRUMENT_MENU_PAGE_CELLS)
            return cell;

        slot = scene_instrumentSlotConst(scene_getActiveIndex(), slot_index);
        if (!slot)
            return cell;

        cell.descriptor =
            instrumentManager_voicePageDescriptorIndex(slot->type,
                                                       menu_activePage,
                                                       subPage,
                                                       position,
                                                       &cell.descriptor_index);
        /* S096 P1 SD1: which bit of the row a bit cell shows (0: none). */
        cell.bit_plus1 = instrumentManager_menuCellBitPlus1(slot->type, subPage,
                                                            position);
        if (!cell.descriptor &&
            cell.descriptor_index == INSTRUMENT_MENU_SKIP) {
            cell.kind = MENU_CELL_STATIC;
            cell.text_id = TEXT_SKIP;
            cell.static_param = PAR_NONE;
            return cell;
        }
        if (!cell.descriptor)
            return cell;

        if (menu_activePage == VOICE7_PAGE && slot_index == 5u) {
            const uint8_t t7Layer = instrumentManager_track7DecayLayerOf(
                slot->type, cell.descriptor_index);

            /*
             * Tetrakt track-7 decay cells (S104 P1).
             *
             * What: on VOICE7, a Tetrakt's tkt_decay_a..d cells show and edit
             * track 7's decay of that layer (Kit-owned), borrowing the row's
             * descriptor for name, dtype and the automation target. Why: on
             * tracks 6 and 7 the Tetrakt's four decays are per track (user,
             * S104 P1: "the track selection is the decider", no new names).
             * Inputs: the slot-6 type, the resolved descriptor index.
             * Output: a MENU_CELL_KIT_SETTING cell of kind T7_LAYER_A..D.
             * Affiliates: menu_kitSettingT7Layer(), the Kit cell display,
             * commit, clear-target and held-step paths.
             */
            if (t7Layer < SCENE_TRACK7_DECAY_LAYERS) {
                cell.kind = MENU_CELL_KIT_SETTING;
                cell.kit_setting =
                    (uint8_t)(MENU_KIT_SETTING_T7_LAYER_A + t7Layer);
                cell.slot = slot_index;
                return cell;
            }
        }

        if (menu_activePage == VOICE7_PAGE &&
            slot_index == 5u &&
            (instrumentManager_typeFlags(slot->type) & INSTRUMENT_FLAG_CHOKE)) {
            uint8_t choke_index;

            /*
             * Generic VOICE7 choke substitution.
             *
             * Inputs: the normal descriptor selected by the instrument's one
             * menu layout, the visible VOICE page, and the owning slot. Output:
             * when slot 6 hosts a Choke instrument and the base descriptor has
             * a `<key>_choke` sibling, this cell displays/edits the sibling
             * descriptor instead of the base descriptor. Menu owns the VOICE7
             * and slot-6 context; InstrumentManager owns the descriptor suffix
             * relationship, so neither layer has to duplicate the other's
             * rules. Affiliates are hihat_menu_pages[], SceneData descriptor
             * images, and modulation target lists where `_choke` rows remain
             * separately visible.
             */
            if (instrumentManager_chokeDescriptorIndexForBase(
                    slot->type, cell.descriptor_index, &choke_index)) {
                const ParamDescriptor *choke_descriptor =
                    instrumentManager_descriptor(slot->type, choke_index);
                if (choke_descriptor) {
                    cell.descriptor_index = choke_index;
                    cell.descriptor = choke_descriptor;
                }
            }
        }

        if (menu_activePage == VOICE7_PAGE &&
            slot_index == 5u &&
            !(instrumentManager_typeFlags(slot->type) & INSTRUMENT_FLAG_CHOKE) &&
            cell.descriptor->file_key &&
            strcmp(cell.descriptor->file_key, "amp_envelope_decay") == 0) {
            /*
             * Generated non-Choke track-7 decay cell.
             *
             * Inputs: the base amp_envelope_decay descriptor resolved for
             * slot 6 on VOICE7. Output: the cell borrows that descriptor's
             * display text/dtype but commits to kit_settings_t instead of the
             * instrument descriptor image arrays. This generated setting only
             * exists for non-Choke instruments; Choke instruments use real
             * `_choke` descriptors, and instruments without amp_envelope_decay
             * naturally fall through to the normal VOICE6-style cell.
             */
            cell.kind = MENU_CELL_KIT_SETTING;
            cell.kit_setting = MENU_KIT_SETTING_SLOT6_TRACK7_AMP_DECAY;
            cell.slot = slot_index;
            return cell;
        }

        cell.kind = MENU_CELL_INSTRUMENT;
        cell.slot = slot_index;
        return cell;
    }

    if (position >= MENU_STATIC_SUBPAGE_CELLS)
        return cell;
    page = menu_pageRow(menu_activePage, subPage);
    cell.text_id = (&page->top1)[position];
    cell.static_param = (&page->bot1)[position];
    if (cell.text_id == TEXT_EMPTY || cell.static_param == PAR_NONE)
        return cell;

    /* S106 P7: a Generator cell the active track's type does not have is
     * empty, so traversal, display and pots skip it (SD8). */
    if (menu_isGenParam(cell.static_param) &&
        !menu_genCellVisible(cell.static_param)) {
        cell.text_id = TEXT_EMPTY;
        cell.static_param = PAR_NONE;
        return cell;
    }
    cell.kind = MENU_CELL_STATIC;
    return cell;
}

static menu_cell_t menu_resolveSceneSettingCell(uint8_t index)
{
    menu_cell_t cell;

    /*
     * Resolve one VOICE mix Scene-setting cell for the active voice.
     *
     * Inputs: column-local index in the appended one-screen Scene section.
     * Output: a MENU_CELL_SCENE_SETTING with scene_setting equal to the index
     * and slot equal to the current VOICE page's zero-based instrument slot.
     * This keeps VOICE1/mix on voice 1's audio_out, fx_send_amount,
     * fader_setting, and Voice Morph, while VOICE2/mix edits voice 2's same
     * four fields, and so on. Positions beyond the four entries return empty.
     *
     * Affiliates: menu_voiceSubPageScreenCount() appends exactly one screen;
     * menu_sceneSettingShortName(), menu_cellDisplayValue(), and
     * menu_cellCommitValue() consume the resolved slot/setting pair.
     */
    memset(&cell, 0, sizeof(cell));
    cell.kind = MENU_CELL_EMPTY;
    cell.static_param = PAR_NONE;
    cell.text_id = TEXT_EMPTY;
    cell.descriptor_index = INSTRUMENT_MENU_EMPTY;
    if (index >= MENU_SCENE_SETTING_COUNT)
        return cell;
    cell.kind = MENU_CELL_SCENE_SETTING;
    cell.scene_setting = index;
    cell.slot = menu_voicePageToSlot(menu_activePage);
    return cell;
}

static uint8_t menu_voiceInstrumentScreenExists(uint8_t subPage,
                                                uint8_t screen)
{
    uint8_t i;
    uint8_t start;

    /*
     * Test only the instrument-descriptor part of a VOICE sub-page.
     *
     * Inputs: SELECT sub-page and descriptor screen 0..3. Output: nonzero when
     * any instrument or generated Kit setting cell is selectable. Scene-setting
     * screens are intentionally excluded so menu_voiceSubPageScreenCount() can
     * append them only for the mix sub-page.
     */
    if (subPage >= NUM_SUB_PAGES || screen >= MENU_VOICE_SUBPAGE_SCREENS)
        return 0u;
    start = (uint8_t)(screen * MENU_COMPACT_SCREEN_CELLS);
    for (i = 0u; i < MENU_COMPACT_SCREEN_CELLS; i++) {
        menu_cell_t cell =
            menu_resolveCellAbsolute(subPage, (uint8_t)(start + i));
        if (!menu_cellIsEmpty(&cell) &&
            !(cell.kind == MENU_CELL_STATIC && cell.text_id == TEXT_SKIP)) {
            return 1u;
        }
    }
    return 0u;
}

static uint8_t menu_voiceInstrumentScreenCount(uint8_t subPage)
{
    uint8_t screen;
    uint8_t count = 0u;

    /*
     * Count populated instrument screens for one VOICE sub-page.
     *
     * The loop records the highest populated descriptor screen plus one rather
     * than stopping at the first empty screen, so sparse future descriptor rows
     * remain navigable. Output is 0..4.
     */
    if (subPage >= NUM_SUB_PAGES)
        return 0u;
    for (screen = 0u; screen < MENU_VOICE_SUBPAGE_SCREENS; screen++) {
        if (menu_voiceInstrumentScreenExists(subPage, screen))
            count = (uint8_t)(screen + 1u);
    }
    return count;
}

static uint8_t menu_voiceSubPageScreenCount(uint8_t subPage)
{
    uint8_t count = menu_voiceInstrumentScreenCount(subPage);

    /*
     * Count total selectable screens behind one VOICE SELECT sub-page.
     *
     * Inputs: SELECT sub-page. Output: instrument descriptor screens plus the
     * appended per-voice Scene-setting screen only for mix. This keeps non-mix
     * pages on their old 0..4 screen domain while each VOICE/mix page exposes
     * the selected voice's Scene-owned routing, FX send, and fader settings
     * after the instrument's own mix cells.
     */
    if (subPage == MENU_VOICE_MIX_SUBPAGE)
        count = (uint8_t)(count + MENU_SCENE_SETTING_SCREENS);
    return count;
}

static menu_cell_t menu_resolveVoiceCellAtScreen(uint8_t subPage,
                                                 uint8_t screen,
                                                 uint8_t column)
{
    uint8_t instrument_screens;

    /*
     * Resolve a visible VOICE compact cell by explicit screen and column.
     *
     * Inputs: SELECT sub-page, remembered screen, and visible column 0..3.
     * Output: instrument/generated Kit cells for descriptor screens, or the
     * selected voice's three Scene-setting cells for the appended mix screen.
     * This helper is the common affiliate for display, encoder navigation,
     * SELECT cycling, and endless-pot mapping, so all controls see the same
     * per-voice Scene-setting split.
     */
    if (column >= MENU_COMPACT_SCREEN_CELLS)
        column = (uint8_t)(column % MENU_COMPACT_SCREEN_CELLS);
    instrument_screens = menu_voiceInstrumentScreenCount(subPage);
    if (subPage == MENU_VOICE_MIX_SUBPAGE && screen >= instrument_screens) {
        uint8_t scene_screen = (uint8_t)(screen - instrument_screens);
        uint8_t scene_index =
            (uint8_t)(scene_screen * MENU_COMPACT_SCREEN_CELLS + column);
        return menu_resolveSceneSettingCell(scene_index);
    }
    return menu_resolveCellAbsolute(
        subPage,
        (uint8_t)(screen * MENU_COMPACT_SCREEN_CELLS + column));
}

static menu_cell_t menu_resolveCell(uint8_t subPage, uint8_t position)
{
    if (menu_activePage == EFFECT_PAGE) {
        menu_cell_t cell;

        /* Effect cells come from menuEffects' registry-driven layout. */
        memset(&cell, 0, sizeof(cell));
        cell.kind = MENU_CELL_EMPTY;
        cell.static_param = PAR_NONE;
        cell.text_id = TEXT_EMPTY;
        cell.descriptor_index = INSTRUMENT_MENU_EMPTY;
        if (menuEffects_resolveCell(subPage, position, &cell.fx)) {
            cell.kind = MENU_CELL_EFFECT;
            cell.descriptor = cell.fx.descriptor;
        }
        return cell;
    }
    if (menu_isVoicePage(menu_activePage)) {
        uint8_t screen;
        if (subPage >= NUM_SUB_PAGES)
            subPage = 0u;
        screen = menu_voiceSubPageScreen[subPage];
        if (!menu_voiceSubPageScreenExists(subPage, screen)) {
            screen = 0u;
            menu_voiceSubPageScreen[subPage] = 0u;
        }
        return menu_resolveVoiceCellAtScreen(
            subPage, screen, (uint8_t)(position % MENU_COMPACT_SCREEN_CELLS));
    }
    return menu_resolveCellAbsolute(subPage, position);
}

static uint8_t menu_cellIsEmpty(const menu_cell_t *cell)
{
    return (uint8_t)(!cell || cell->kind == MENU_CELL_EMPTY);
}
/* -----------------------------------------------------------------------
** Generator page cells (S106 P7; S106 P6 §3, P7 plan W8)
**
** The page is a static block (menuPages.h) whose cells take their names,
** visibility, values and commits from the generator registry through the
** hooks below - one per existing menu path (the W8 reuse rule). Values are
** read from and written to the viewed Scene's generator block for the
** active track (SD10). The type cell browses on click-in and commits on
** click-out (G13). Affiliates: GeneratorEngine.h, menuPages.h
** GENERATOR_PAGE, buttonHandler.c SELECT_MODE_GEN.
** --------------------------------------------------------------------- */

/*
 * The type cell's browse: the candidate type while clicked in (RAM row M).
 * S106 P7 (assessment A2): the browse is live only while edit mode is too
 * (menu_genBrowsing && editModeActive). Every page, sub-page or cursor reset
 * clears editModeActive without calling menu_genEditModeChanged(), so a browse
 * left that way ends there: the cell shows the stored type again and no
 * candidate is committed. A later click-in reseeds the candidate.
 */
static uint8_t menu_genBrowsing;
static uint8_t menu_genCandidate;

static uint8_t menu_isGenParam(uint16_t p)
{
    /* S106 P9: PAR_GEN_AUX is appended after PAR_GEN_COMMIT. */
    return (uint8_t)(p >= PAR_GEN_TYPE && p <= PAR_GEN_AUX);
}

/* Is the cell shown for the active track's type in the viewed Scene? */
static uint8_t menu_genCellVisible(uint16_t p)
{
    const uint8_t scene = menu_getViewedPattern();
    const uint8_t track = menu_getActiveVoice();

    if (p == PAR_GEN_TYPE)
        return 1u;
    if (p >= PAR_GEN_FIELD0 && p <= PAR_GEN_FIELD6)
        return (uint8_t)(gen_fieldDesc(scene, track,
                                       (uint8_t)(p - PAR_GEN_FIELD0)) != 0);
    if (p == PAR_GEN_ATO)
        return (uint8_t)(gen_trackType(scene, track) != &gen_typeOff);
    /* S106 P9: the aux cell shows when the type has an aux field. */
    if (p == PAR_GEN_AUX)
        return (uint8_t)(gen_auxDesc(scene, track) != 0);
    return 0u;   /* PAR_GEN_COMMIT: later (AQ8) */
}

/* SELECT 1/2 in mode 6: does the sub-page show any cell? (SD8) */
uint8_t menu_genSubPageVisible(uint8_t subPage)
{
    return menu_genCellVisible(subPage == 0u ? PAR_GEN_TYPE : PAR_GEN_ATO);
}

/*
 * A field cell's labels (short / category / long) from the registry.
 * Output: 1 with the three pointers set for a field cell, else 0 (the
 * caller keeps valueNames[]). Accessors: the compact and full views.
 */
static uint8_t menu_genCellLabels(const menu_cell_t *cell, const char **sh,
                                  const char **cat, const char **lng)
{
    const gen_field_desc_t *f;

    if (!cell || cell->kind != MENU_CELL_STATIC)
        return 0u;
    if (cell->static_param == PAR_GEN_AUX) {
        /* S106 P9: the aux cell is named by the type's aux descriptor. */
        f = gen_auxDesc(menu_getViewedPattern(), menu_getActiveVoice());
    } else {
        if (cell->static_param < PAR_GEN_FIELD0 ||
            cell->static_param > PAR_GEN_FIELD6)
            return 0u;
        f = gen_fieldDesc(menu_getViewedPattern(), menu_getActiveVoice(),
                          (uint8_t)(cell->static_param - PAR_GEN_FIELD0));
    }
    if (!f)
        return 0u;
    if (sh)  *sh = f->name3;
    if (cat) *cat = catNames[CAT_GENERATOR];
    if (lng) *lng = f->long8;
    return 1u;
}

/*
 * A generator cell's value (SD10): the type (or the browse candidate), a
 * field of the Normal lanes (the Morph lanes while SHIFT shows the Morph
 * view, menu_patternTrackMorphViewActive()), or ato.
 */
static uint16_t menu_genCellValue(uint16_t p)
{
    const scene_gen_settings_t *g = scene_getGenSettings(menu_getViewedPattern());
    const uint8_t track = menu_getActiveVoice();

    if (!g || track >= NUM_TRACKS)
        return 0u;
    if (p == PAR_GEN_TYPE)
        return (menu_genBrowsing && editModeActive) ? menu_genCandidate
                                : (uint16_t)(g->type[track] & GEN_TYPE_MASK);
    if (p == PAR_GEN_ATO)
        return (uint16_t)((g->type[track] & GEN_ATO_BIT) != 0u);
    /* S106 P9: the aux field has no Morph view (it is never Morphed). */
    if (p == PAR_GEN_AUX)
        return gen_auxGet(menu_getViewedPattern(), track);
    if (p >= PAR_GEN_FIELD0 && p <= PAR_GEN_FIELD6)
        return gen_fieldGet(
            gen_fieldDesc(menu_getViewedPattern(), track,
                          (uint8_t)(p - PAR_GEN_FIELD0)),
            menu_patternTrackMorphViewActive() ? g->lane_morph[track]
                                               : g->lane[track]);
    return 0u;
}

/*
 * Commit a generator cell (SD10). The type cell only moves the browse
 * candidate (clamped to the registered types); click-out commits it
 * (menu_genEditModeChanged()); a pot turn outside the browse changes
 * nothing (G13). A field writes its bits into the Normal lane (or the Morph
 * lane in the Morph view) of the viewed Scene and of every edit-mask Scene
 * whose type is the same (a field means nothing in another type), then
 * drops its lane's step overlay and restore bit (R12). ato flips bit 7 the
 * same way. S106 P9: the aux cell writes the type byte's aux bits
 * (gen_auxSet()) the same way - the Scene value, also while steps are held
 * (it has no per-step value, lane or target) - and the ato flip keeps
 * them. Output: 1 (handled).
 */
static uint8_t menu_genCellCommit(uint16_t p, uint16_t value)
{
    const uint8_t viewed = menu_getViewedPattern();
    const uint8_t track = menu_getActiveVoice();
    const scene_gen_settings_t *gv = scene_getGenSettings(viewed);
    const uint32_t mask = bank_editTargetMask() |
                          (uint32_t)(1ul << viewed);
    const gen_field_desc_t *f = 0;
    uint8_t type;
    uint8_t s;

    if (!gv || track >= NUM_TRACKS)
        return 1u;
    if (p == PAR_GEN_TYPE) {
        if (menu_genBrowsing && editModeActive)
            menu_genCandidate = (uint8_t)((value < gen_typeCount())
                                          ? value : gen_typeCount() - 1u);
        return 1u;
    }
    type = (uint8_t)(gv->type[track] & GEN_TYPE_MASK);
    if (p >= PAR_GEN_FIELD0 && p <= PAR_GEN_FIELD6) {
        f = gen_fieldDesc(viewed, track, (uint8_t)(p - PAR_GEN_FIELD0));
        if (!f)
            return 1u;
    } else if (p != PAR_GEN_ATO && p != PAR_GEN_AUX) {
        return 1u;
    }
    for (s = 0u; s <= SCENE_BACKGROUND_INDEX; s++) {
        const scene_gen_settings_t *g = scene_getGenSettings(s);

        if (((mask >> s) & 1u) == 0u || !g ||
            (g->type[track] & GEN_TYPE_MASK) != type)
            continue;
        if (f) {
            const uint8_t morph = menu_patternTrackMorphViewActive();
            const uint8_t off = (uint8_t)((morph ? SCENE_GEN_OFFSET_MORPH
                                                 : SCENE_GEN_OFFSET_LANE) +
                                          track * GEN_LANES + f->lane);
            const uint8_t old = morph ? g->lane_morph[track][f->lane]
                                      : g->lane[track][f->lane];

            scene_setGenByte(s, off, gen_fieldMergeLane(f, old, (uint8_t)value));
        } else if (p == PAR_GEN_AUX) {
            gen_auxSet(s, track, (uint8_t)value);
        } else {
            /* S106 P9: keep the type id and the aux bits; flip ato only. */
            scene_setGenByte(s, (uint8_t)(SCENE_GEN_OFFSET_TYPE + track),
                             (uint8_t)((g->type[track] & (uint8_t)~GEN_ATO_BIT) |
                                       (value ? GEN_ATO_BIT : 0u)));
        }
    }
    if (f) {
        uint8_t index;

        gen_clearStepOverride(track, f->lane);
        if (sceneModTarget_indexFromId(
                sceneModTarget_genLaneId(track, f->lane), &index))
            seq_clearSceneAutomationBit(index);
    }
    return 1u;
}

/*
 * The type cell's click (G13): click-in starts the browse from the current
 * type; click-out commits a changed candidate to the viewed Scene (primary)
 * and the edit-mask Scenes (gen_setType(): defaults, sustain auto-on, hold
 * release), then resets the cursor because the cell set changed.
 */
static void menu_genEditModeChanged(uint8_t edit)
{
    const uint8_t viewed = menu_getViewedPattern();
    const uint8_t track = menu_getActiveVoice();
    const scene_gen_settings_t *g = scene_getGenSettings(viewed);
    const menu_cell_t cell = menu_resolveCell(menu_getSubPage(),
                                              menuIndex & MASK_PARAMETER);
    uint32_t mask;
    uint8_t s;

    if (cell.kind != MENU_CELL_STATIC || cell.static_param != PAR_GEN_TYPE ||
        !g || track >= NUM_TRACKS)
        return;
    if (edit) {
        menu_genBrowsing = 1u;
        menu_genCandidate = (uint8_t)(g->type[track] & GEN_TYPE_MASK);
        return;
    }
    if (!menu_genBrowsing)
        return;
    menu_genBrowsing = 0u;
    if (menu_genCandidate == (g->type[track] & GEN_TYPE_MASK))
        return;
    mask = bank_editTargetMask() | (uint32_t)(1ul << viewed);
    for (s = 0u; s <= SCENE_BACKGROUND_INDEX; s++)
        if ((mask >> s) & 1u)
            gen_setType(s, track, menu_genCandidate, (uint8_t)(s == viewed));
    menu_resetActiveParameter();
    led_updatePatternTrackView(track, seq_getTrackPlayedScene(track), 0u, 0u);
}

/* The type's 8-character name on the full view's value row (G13). */
static uint8_t menu_genFullValue(const menu_cell_t *cell, uint16_t value)
{
    const gen_type_desc_t *d;

    if (cell->kind != MENU_CELL_STATIC || cell->static_param != PAR_GEN_TYPE)
        return 0u;
    d = gen_typeDesc((uint8_t)value);
    memcpy(&editDisplayBuffer[1][0], d->full8, 8);
    memcpy(&editDisplayBuffer[1][13], d->short3, 3);
    return 1u;
}

/*
 * Generator-page held-step and target helpers (S106 P8; W4, W6, SD-9).
 *
 * What: the field logic the shared held-step, search, record and clamp
 * paths need, kept free of va_* state so the host test extracts it:
 *  - menu_genCellField(): the field descriptor of sub-page-0 cell pos
 *    (1..7 = field 0..6) for the active track in the viewed Scene, or NULL
 *    (the gen cell, a field beyond the type's count, type off);
 *  - menu_genCellLaneTarget(): that field's lane target ID for track, or
 *    INSTRUMENT_PARAM_INVALID;
 *  - menu_genStoredToCell(): a stored lane byte as the cell's field value
 *    (identity for a non-field cell);
 *  - menu_genNormalCellValue(): the field's value in the viewed Scene's
 *    stored Normal lane (the seed with no held entry, Q17);
 *  - menu_genHeldLaneByte(): the byte a held write stores on one step: that
 *    step's own lane byte (haveStep), else the stored Normal lane, with the
 *    field's bits replaced (L10);
 *  - menu_genSearchBit(): 1 << lane for a lane target of track, else 0;
 *  - menu_genCellSearchHit(): does a lane mask mark cell pos's field?
 *  - menu_genFieldMax(): the largest value of a field cell (SD-4).
 * Why: one map from cell to field to lane, shared by the held write (W4),
 * the underline (G32), the record/clear/erase resolver (W6) and the clamp.
 * Fields that share a lane (oct+nln, dir+vel) map to the same target, so
 * they underline together and a held write keeps the partner field.
 * Inputs: cell positions, lane bytes, target IDs; reads the viewed Scene
 * and active track. Context: foreground (menu). Affiliates: gen_fieldDesc(),
 * gen_fieldGet(), gen_fieldMergeLane(), sceneModTarget_genLaneId(),
 * sceneModTarget_genLaneOf(), scene_getGenSettings().
 */
static const gen_field_desc_t *menu_genCellField(uint8_t pos)
{
    if (pos < 1u || pos > GEN_FIELDS_MAX)
        return 0;
    return gen_fieldDesc(menu_getViewedPattern(), menu_getActiveVoice(),
                         (uint8_t)(pos - 1u));
}

static uint16_t menu_genCellLaneTarget(uint8_t pos, uint8_t track)
{
    const gen_field_desc_t *f = menu_genCellField(pos);

    return f ? sceneModTarget_genLaneId(track, f->lane)
             : (uint16_t)INSTRUMENT_PARAM_INVALID;
}

static uint8_t menu_genStoredToCell(uint8_t pos, uint8_t laneByte)
{
    const gen_field_desc_t *f = menu_genCellField(pos);
    uint8_t lanes[GEN_LANES];

    if (!f || f->lane >= GEN_LANES)
        return laneByte;
    memset(lanes, 0, sizeof(lanes));
    lanes[f->lane] = laneByte;
    return gen_fieldGet(f, lanes);
}

static uint8_t menu_genNormalCellValue(uint8_t pos)
{
    const gen_field_desc_t *f = menu_genCellField(pos);
    const scene_gen_settings_t *g =
        scene_getGenSettings(menu_getViewedPattern());
    const uint8_t track = menu_getActiveVoice();

    if (!f || !g || track >= NUM_TRACKS)
        return 0u;
    return gen_fieldGet(f, g->lane[track]);
}

static uint8_t menu_genHeldLaneByte(uint8_t pos, uint8_t haveStep,
                                    uint8_t stepLane, uint8_t value)
{
    const gen_field_desc_t *f = menu_genCellField(pos);
    const scene_gen_settings_t *g =
        scene_getGenSettings(menu_getViewedPattern());
    const uint8_t track = menu_getActiveVoice();

    if (!f || f->lane >= GEN_LANES || !g || track >= NUM_TRACKS)
        return (uint8_t)(value & 0x7Fu);
    return gen_fieldMergeLane(f, haveStep ? stepLane : g->lane[track][f->lane],
                              value);
}

static uint8_t menu_genSearchBit(uint16_t target, uint8_t track)
{
    uint8_t t;
    uint8_t lane;

    if (!sceneModTarget_genLaneOf(target, &t, &lane) || t != track)
        return 0u;
    return (uint8_t)(1u << lane);
}

static uint8_t menu_genCellSearchHit(uint8_t pos, uint8_t laneMask)
{
    const gen_field_desc_t *f = menu_genCellField(pos);

    return (uint8_t)(f != 0 && f->lane < GEN_LANES &&
                     ((laneMask >> f->lane) & 1u) != 0u);
}

static uint8_t menu_genFieldMax(uint16_t p)
{
    const gen_field_desc_t *f = (p >= PAR_GEN_FIELD0 && p <= PAR_GEN_FIELD6)
        ? menu_genCellField((uint8_t)(p - PAR_GEN_FIELD0 + 1u)) : 0;

    return f ? (uint8_t)(f->count - 1u) : 0u;
}

/*
 * Generator mode's SEQ/TRACK surface (S106 P8, Q3; contract in menu.h).
 *
 * What: menu_genHeldStepsAllowed() - held SEQ steps edit fields only on the
 * Generator page, for a non-off type in the viewed Scene (type off: the row
 * is STEP's view and presses do nothing). menu_genSeqRowShowsOutput() - the
 * row shows the track's output while its played type is not off and no
 * steps are held; otherwise STEP's Pattern view of the viewed Scene (SD-8).
 * menu_genCycleScreens() - a TRACK re-press: sub-page 1 -> first half;
 * first half -> second half (when field 3 is shown); second half -> ato's
 * sub-page (when shown); else first half. Edit mode ends (a gen browse
 * left this way is abandoned, P7 A2), and the pots remap.
 * Why: SELECT now selects bars as in STEP (Q3), so the screens use STEP's
 * TRACK re-press idiom (menu_toggleStepTrackSettingsHalf()) and scroll
 * chain (menu_moveToMenuItem()). Accessors: buttonHandler.c (press flash,
 * TRACK re-press), ledHandler.c (the row painter). Context: foreground.
 */
uint8_t menu_genHeldStepsAllowed(void)
{
    return (uint8_t)(menu_activePage == GENERATOR_PAGE &&
                     gen_trackType(menu_getViewedPattern(),
                                   menu_getActiveVoice()) != &gen_typeOff);
}

uint8_t menu_genSeqRowShowsOutput(uint8_t track)
{
    if (menu_activePage == GENERATOR_PAGE && va_overlayActive)
        return 0u;
    return (uint8_t)(gen_trackType(seq_getTrackPlayedScene(track), track) !=
                     &gen_typeOff);
}

void menu_genCycleScreens(void)
{
    const uint8_t sub = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);

    editModeActive = 0u;
    if (sub != 0u)
        menuIndex = 0u;
    else if ((menuIndex & MASK_PARAMETER) < 4u &&
             menu_genCellVisible(PAR_GEN_FIELD3))
        menuIndex = 4u;
    else if (menu_genSubPageVisible(1u))
        menuIndex = (uint8_t)(1u << PAGE_SHIFT);
    else
        menuIndex = 0u;
    menu_endlessPotMappingChanged();
}

/*
 * Keep the Generator page's cursor on a shown cell (S106 P9; the P8
 * assessment's A4, S106_P8_IMPLEMENTATION.md §9.3).
 *
 * What: after the active track changes, a cursor left on a cell the new
 * track's type does not have - a field beyond its count on sub-page 0, or
 * anywhere on sub-page 1 when ato is not shown (type off) - moves to the
 * gen cell (sub-page 0, cell 0); edit mode ends (an open gen browse is
 * abandoned, P7 A2) and the pots remap. A shown cell keeps the cursor.
 * Why: menu_resolveCell() turns a hidden generator cell into an empty one,
 * so turns did nothing and only a TRACK re-press got out (from an arp
 * track on vel or ato to an off track). Caller: menu_setActiveVoice() on
 * GENERATOR_PAGE. Context: foreground. Affiliates: menu_genCellVisible(),
 * menu_genSubPageVisible(), menu_genCycleScreens().
 */
static void menu_genKeepCursorVisible(void)
{
    const uint8_t sub = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    const uint8_t pos = (uint8_t)(menuIndex & MASK_PARAMETER);
    uint8_t hidden;

    if (sub == 0u)
        hidden = (uint8_t)(pos >= 1u && pos <= GEN_FIELDS_MAX &&
                           !menu_genCellVisible((uint16_t)(PAR_GEN_FIELD0 +
                                                           pos - 1u)));
    else
        /* S106 P9: cell 1 is the aux cell, hidden for a type without one. */
        hidden = (uint8_t)(!menu_genSubPageVisible(1u) ||
                           (pos == 1u && !menu_genCellVisible(PAR_GEN_AUX)));
    if (!hidden)
        return;
    editModeActive = 0u;
    menuIndex = 0u;
    menu_endlessPotMappingChanged();
}

static uint8_t menu_lfoTargetPairForKind(instrument_binding_kind_t kind,
                                         uint8_t *pair_out,
                                         uint8_t *is_voice_out,
                                         uint8_t *is_param_out,
                                         instrument_binding_kind_t *voice_kind_out,
                                         instrument_binding_kind_t *param_kind_out)
{
    uint8_t pair = 0xffu;
    uint8_t is_voice = 0u;
    uint8_t is_param = 0u;
    instrument_binding_kind_t voice_kind = INSTRUMENT_BIND_NONE;
    instrument_binding_kind_t param_kind = INSTRUMENT_BIND_NONE;

    /*
     * Resolve one LFO target binding into its selector pair.
     *
     * Inputs: a descriptor runtime binding kind from the currently edited
     * menu cell. Outputs: target-pair index, whether the edited cell is the
     * voice or parameter side, and the sibling binding kinds for that same
     * pair. This helper exists because pair behavior is shared while storage
     * cells are not: pair 1 must use lfo_target_voice/lfo_target_param, and
     * pair 2 must use lfo_target_voice_2/lfo_target_param_2. Keeping the map
     * here prevents display, encoder, endless-pot, and reconcile paths from
     * duplicating four enum checks or assuming descriptor indices.
     */
    switch (kind) {
    case INSTRUMENT_BIND_LFO_TARGET_VOICE:
        pair = 0u;
        is_voice = 1u;
        voice_kind = INSTRUMENT_BIND_LFO_TARGET_VOICE;
        param_kind = INSTRUMENT_BIND_LFO_TARGET_PARAM;
        break;
    case INSTRUMENT_BIND_LFO_TARGET_PARAM:
        pair = 0u;
        is_param = 1u;
        voice_kind = INSTRUMENT_BIND_LFO_TARGET_VOICE;
        param_kind = INSTRUMENT_BIND_LFO_TARGET_PARAM;
        break;
    case INSTRUMENT_BIND_LFO_TARGET_VOICE_2:
        pair = 1u;
        is_voice = 1u;
        voice_kind = INSTRUMENT_BIND_LFO_TARGET_VOICE_2;
        param_kind = INSTRUMENT_BIND_LFO_TARGET_PARAM_2;
        break;
    case INSTRUMENT_BIND_LFO_TARGET_PARAM_2:
        pair = 1u;
        is_param = 1u;
        voice_kind = INSTRUMENT_BIND_LFO_TARGET_VOICE_2;
        param_kind = INSTRUMENT_BIND_LFO_TARGET_PARAM_2;
        break;
    default:
        break;
    }

    if (pair == 0xffu)
        return 0u;
    if (pair_out)
        *pair_out = pair;
    if (is_voice_out)
        *is_voice_out = is_voice;
    if (is_param_out)
        *is_param_out = is_param;
    if (voice_kind_out)
        *voice_kind_out = voice_kind;
    if (param_kind_out)
        *param_kind_out = param_kind;
    return 1u;
}

static uint8_t menu_cellIsLfoTargetVoice(const menu_cell_t *cell)
{
    uint8_t is_voice = 0u;
    if (!cell || cell->kind != MENU_CELL_INSTRUMENT || !cell->descriptor)
        return 0u;
    (void)menu_lfoTargetPairForKind(cell->descriptor->runtime.kind, 0,
                                    &is_voice, 0, 0, 0);
    return is_voice;
}

static uint8_t menu_cellIsLfoTargetParam(const menu_cell_t *cell)
{
    uint8_t is_param = 0u;
    if (!cell || cell->kind != MENU_CELL_INSTRUMENT || !cell->descriptor)
        return 0u;
    (void)menu_lfoTargetPairForKind(cell->descriptor->runtime.kind, 0, 0,
                                    &is_param, 0, 0);
    return is_param;
}

static uint8_t menu_cellIsVelocityTargetParam(const menu_cell_t *cell)
{
    /*
     * Identify the descriptor cell that stores one voice's velocity target.
     *
     * Input: resolved menu cell. Output: nonzero only for an instrument-owned
     * velo_mod_dest binding. This cannot be inferred from dtype alone because
     * LFO target params share the target-selection dtype but use a paired
     * DstVoice context, while velocity uses the source slot as its context.
     */
    return (uint8_t)(cell &&
                     cell->kind == MENU_CELL_INSTRUMENT &&
                     cell->descriptor &&
                     cell->descriptor->runtime.kind ==
                        INSTRUMENT_BIND_VELOCITY_TARGET);
}

static void menu_sceneSettingShortName(const menu_cell_t *cell, char *dst)
{
    /*
     * Build compact three-character labels for VOICE mix Scene settings.
     *
     * Inputs: Scene-setting cell and three-byte destination. Output examples:
     * 1ou..6ou for audio routing, 1fx..6fx for retained FX send,
     * 1fd..6fd for retained fader mode, and 1vm..6vm for Voice Morph. The
     * slot number is one-based so the compact label identifies which voice the
     * Scene setting edits.
     */
    uint8_t voice = (cell && cell->slot < INSTRUMENT_SLOT_COUNT)
        ? (uint8_t)(cell->slot + 1u) : 1u;
    dst[0] = (char)('0' + voice);
    switch (cell ? cell->scene_setting : MENU_SCENE_SETTING_AUDIO_OUT) {
    case MENU_SCENE_SETTING_FX_SEND_AMOUNT:
        dst[1] = 'f';
        dst[2] = 'x';
        break;
    case MENU_SCENE_SETTING_FADER_SETTING:
        dst[1] = 'f';
        dst[2] = 'd';
        break;
    case MENU_SCENE_SETTING_VOICE_MORPH:
        dst[1] = 'v';
        dst[2] = 'm';
        break;
    default:
        dst[1] = 'o';
        dst[2] = 'u';
        break;
    }
}

/*
 * Resolve one VOICE mix Scene-setting cell to a step-automation target.
 *
 * Inputs: resolved Menu cell and its zero-based voice slot. Output: canonical
 * Scene target ID for fx_send or Voice Morph. S106 P7 (D1): audio out has no
 * target any more - its former IDs 392..397 are generator lanes, so this arm
 * must not exist; fader_setting, audio_out and malformed cells return
 * INSTRUMENT_PARAM_INVALID.
 * Affiliates: va_writeAutomationFromKnob(), va_applyVoiceMarkers(), and
 * va_refreshAutomationLeds().
 */
static instrument_param_id_t menu_sceneSettingAutomationTarget(
    const menu_cell_t *cell)
{
    if (!cell || cell->kind != MENU_CELL_SCENE_SETTING ||
        cell->slot >= INSTRUMENT_SLOT_COUNT)
        return INSTRUMENT_PARAM_INVALID;

    switch (cell->scene_setting) {
    case MENU_SCENE_SETTING_VOICE_MORPH:
        return sceneModTarget_voiceMorphId(cell->slot);
    case MENU_SCENE_SETTING_FX_SEND_AMOUNT:
        return (instrument_param_id_t)(INSTRUMENT_VOICE_ID_COUNT +
                                       14u + cell->slot);
    default:
        return INSTRUMENT_PARAM_INVALID;
    }
}

/*
 * Convert full-range Voice Morph to the seven-bit Pattern value.
 *
 * Inputs: 0..255 Scene Morph amount. Output: 0..126 for 0..254 by integer
 * halving, with 255 preserved as 127 so the runtime endpoint is reachable.
 * Affiliates: va_writeAutomationFromKnob() and step-editor value writes.
 */
static uint8_t menu_morphAutomationStore(uint8_t morph_value)
{
    return (morph_value == 255u) ? 127u : (uint8_t)(morph_value / 2u);
}

/*
 * Expand the stored Voice Morph automation byte for Menu display/editing.
 *
 * Inputs: Pattern value 0..127. Output: 0..252 for 0..126 and 255 for 127.
 * This is the display-side inverse of menu_morphAutomationStore() and matches
 * seq_applySceneAutomation()'s runtime conversion.
 */
static uint8_t menu_morphAutomationExpand(uint8_t stored)
{
    return (stored >= 127u) ? 255u : (uint8_t)(stored * 2u);
}

/* Scene Morph automation uses the same seven-bit storage as voice Morph. */
static uint8_t menu_sceneTargetIsMorph(
    const scene_mod_target_descriptor_t *descriptor)
{
    return (uint8_t)(descriptor &&
        (descriptor->kind == SCENE_MOD_TARGET_KIND_VOICE_MORPH ||
         descriptor->kind == SCENE_MOD_TARGET_KIND_EFFECT_MORPH));
}

static void menu_sceneSettingFaderName(uint8_t value, char *dst)
{
    /*
     * Format the retained fader mode domain.
     *
     * Inputs: stored 0..3 fader mode. Output: compact user text. These labels
     * are live mixer behavior: pre = fader before both dry and FX taps, pst =
     * fader on the dry/post-FX mix only, fx = fader on the FX send only, and
     * xfd (S074) = fader crossfades from the FX send (bottom) to the dry
     * output (top). Used by both the compact row and the full edit view.
     */
    if (value == 1u)
        memcpy(dst, "pst", 3);
    else if (value == 2u)
        memcpy(dst, "fx ", 3);
    else if (value == 3u)
        memcpy(dst, "xfd", 3);
    else
        memcpy(dst, "pre", 3);
}

static uint8_t menu_cellDtype(const menu_cell_t *cell)
{
    if (!cell)
        return DTYPE_0B127;
    /* Effect page cells are owned by menuEffects.c (Session 072 step 7). */
    if (cell->kind == MENU_CELL_EFFECT)
        return menuEffects_cellDtype(&cell->fx);
    if (cell->kind == MENU_CELL_SCENE_SETTING) {
        if (cell->scene_setting == MENU_SCENE_SETTING_AUDIO_OUT)
            return (uint8_t)((MENU_AUDIO_OUT << 4) | DTYPE_MENU);
        if (cell->scene_setting == MENU_SCENE_SETTING_FADER_SETTING)
            return DTYPE_0B15;
        if (cell->scene_setting == MENU_SCENE_SETTING_VOICE_MORPH)
            return DTYPE_0B255;
        return DTYPE_0B127;
    }
    /* S096 P1 SD2: a bit cell is a plain on/off (tag 0: on / off, 0..1). */
    if (cell->kind == MENU_CELL_INSTRUMENT && cell->bit_plus1)
        return DTYPE_ON_OFF;
    if (cell->kind == MENU_CELL_INSTRUMENT ||
        cell->kind == MENU_CELL_KIT_SETTING)
        return cell->descriptor ? cell->descriptor->dtype : DTYPE_0B127;
    if (cell->kind == MENU_CELL_STATIC && cell->static_param < NUM_PARAMS)
        return parameter_dtypes[cell->static_param];
    return DTYPE_0B127;
}

static uint16_t menu_cellDisplayValue(const menu_cell_t *cell)
{
    if (!cell)
        return 0u;
    /* Effect page cells are owned by menuEffects.c (Session 072 step 7). */
    if (cell->kind == MENU_CELL_EFFECT)
        return menuEffects_cellValue(&cell->fx);
    if (cell->kind == MENU_CELL_KIT_SETTING) {
        /*
         * Display generated kit-setting cells.
         *
         * Inputs: resolved generated cell plus current Morph endpoint mode.
         * Output: retained kit-setting endpoint value. The cell borrows a
         * descriptor only for text/dtype; its value is Kit-owned and therefore
         * read through SceneData accessors rather than descriptor images.
         */
        if (cell->kit_setting ==
            MENU_KIT_SETTING_SLOT6_TRACK7_AMP_DECAY) {
            return voiceModeShowMorph
                ? scene_getSlot6Track7MorphDecay(scene_getActiveIndex(), 0u)
                : scene_getSlot6Track7Decay(scene_getActiveIndex(), 0u);
        }
        /* S104 P1: a Tetrakt track-7 layer (Normal, or Morph in a Morph view). */
        if (menu_kitSettingT7Layer(cell) < SCENE_TRACK7_DECAY_LAYERS) {
            const uint8_t layer = menu_kitSettingT7Layer(cell);

            return voiceModeShowMorph
                ? scene_getSlot6Track7MorphDecay(scene_getActiveIndex(), layer)
                : scene_getSlot6Track7Decay(scene_getActiveIndex(), layer);
        }
        return 0u;
    }
    if (cell->kind == MENU_CELL_INSTRUMENT) {
        const kit_instrument_slot_t *slot =
            scene_instrumentSlotConst(scene_getActiveIndex(), cell->slot);
        if (!slot || cell->descriptor_index >= INSTRUMENT_PARAM_COUNT)
            return 0u;
        /*
         * S096 P1 SD2: a bit cell shows its bit of the row's Normal value (the
         * switch is a selector: S078's non-morphable rule, Normal in either
         * view).
         */
        if (cell->bit_plus1)
            return (uint16_t)((slot->parameter_images.instrument_parameters[cell->descriptor_index]
                               >> (cell->bit_plus1 - 1u)) & 1u);
        return voiceModeShowMorph
            ? slot->parameter_images.morph_instrument_parameters[cell->descriptor_index]
            : slot->parameter_images.instrument_parameters[cell->descriptor_index];
    }
    if (cell->kind == MENU_CELL_SCENE_SETTING) {
        /*
         * Display Scene-owned VOICE mix settings.
         *
         * Inputs: active resident Scene and zero-based slot from the resolved
         * cell, plus voiceModeShowMorph. Outputs: Morph, audio-out and fader
         * cells keep their existing endpoint/effective rules. FX send shows
         * the retained Morph endpoint in Morph view; otherwise its active
         * step override or retained Normal endpoint. It never shows the
         * interpolated send.
         * menu_sceneLiveRefreshService() repaints this surface during playback,
         * so the Scene superpage follows the live runtime layer just as PERF
         * follows its flat Morph mirror.
         *
         * Affiliates: the three preset effective-value getters are read-only
         * bridges; none of them writes SceneData or schedules AutoSave.
         */
        uint8_t scene_index = scene_getActiveIndex();
        switch (cell->scene_setting) {
        case MENU_SCENE_SETTING_FX_SEND_AMOUNT:
            return voiceModeShowMorph
                ? scene_getVoiceFxSendMorph(scene_index, cell->slot)
                : preset_getFxSendDisplayAmount(scene_index, cell->slot);
        case MENU_SCENE_SETTING_FADER_SETTING:
            return scene_getVoiceFaderSetting(scene_index, cell->slot);
        case MENU_SCENE_SETTING_VOICE_MORPH:
            return presetMorph_getEffectiveVoiceAmount(scene_index,
                                                       cell->slot);
        default:
            return 0u;
        }
    }
    if (cell->kind == MENU_CELL_STATIC) {
        /*
         * rtk value comes from LiveRecord (S081 §11, P1B item 20).
         *
         * What: the rtk cell's value (edit seed and display) is LiveRecord's
         * recording track. parameter_values[PAR_AUTOM_TRACK] is only the commit
         * scratch byte. Why: rtk follows every active-track change inside
         * LiveRecord; seeding edits from the stale parameter byte made the first
         * detent jump. Affiliates: liveRec_recordTrack(), menu_getS080StaticName()
         * (PAR_AUTOM_TRACK display), menu_parseGlobalParam() (commit).
         */
        if (cell->static_param == PAR_AUTOM_TRACK)
            return liveRec_recordTrack();
        /* S106 P7 (SD10): Generator cells read the Scene, not a mirror. */
        if (menu_isGenParam(cell->static_param))
            return menu_genCellValue(cell->static_param);
        return menu_getParameterDisplayValue(cell->static_param);
    }
    return 0u;
}

static uint8_t menu_cellCommitValueEx(const menu_cell_t *cell, uint16_t value,
                                      uint8_t panel)
{
    if (!cell)
        return 0u;
    /*
     * Panel or external edit (S083 Q1).
     *
     * What: `panel` = 1 for an encoder/pot edit: the live view flags decide
     * the image (VOICE SHIFT Morph view, Effect page Morph view, STEP Morph
     * view) and Global-page edits mark settings.cfg. `panel` = 0 for a MIDI
     * write: always the Normal image and no page rules, because MIDI never
     * edits a Morph endpoint (S083 3.5). Everything else - fan-out through
     * bank_editTargetMask(), seq_menuOverrideSet() (R12), the Scene-target
     * override clears, menuHold for Effects (R13) - is identical, which is
     * what makes a MIDI write a menu edit. Callers: menu_cellCommitValue()
     * (panel), menu_commitTargetEdit() (MIDI).
     */
    const uint8_t morphView = (uint8_t)(panel && voiceModeShowMorph);
    /*
     * S096 P1 SD2: a bit cell commits the whole row. The 0/1 value becomes the
     * row's Normal value with that bit set or cleared, and the commit
     * continues as an ordinary cell of the row (R12, AutoSave, the edit-mask
     * fan-out and MIDI echo see one row edit).
     */
    if (cell->kind == MENU_CELL_INSTRUMENT && cell->bit_plus1) {
        const kit_instrument_slot_t *slot =
            scene_instrumentSlotConst(scene_getActiveIndex(), cell->slot);
        menu_cell_t row = *cell;
        uint8_t mask;

        if (!slot || cell->descriptor_index >= INSTRUMENT_PARAM_COUNT)
            return 0u;
        mask = slot->parameter_images.instrument_parameters[cell->descriptor_index];
        mask = (uint8_t)(value ? (mask | (1u << (cell->bit_plus1 - 1u)))
                               : (mask & ~(1u << (cell->bit_plus1 - 1u))));
        row.bit_plus1 = 0u;
        return menu_cellCommitValueEx(&row, (uint16_t)(mask & 0x0Fu), panel);
    }
    /* Effect page cells are owned by menuEffects.c (Session 072 step 7). */
    if (cell->kind == MENU_CELL_EFFECT) {
        if (panel)
            return menuEffects_cellCommit(&cell->fx, value);
        if (cell->fx.kind == MENU_FX_CELL_PARAM)
            return effects_setParameter(scene_getActiveIndex(), cell->fx.index,
                                        EFFECT_IMAGE_NORMAL, (uint8_t)value);
        if (cell->fx.kind == MENU_FX_CELL_MORPH_AMOUNT)
            return menu_commitEffectMorphParam((uint8_t)value);
        return 0u;
    }
    if (cell->kind == MENU_CELL_KIT_SETTING) {
        uint32_t edit_mask = bank_editTargetMask();
        uint8_t scene_index;
        uint8_t changed = 0u;

        /*
         * Commit generated kit-setting cells.
         *
         * Inputs: generated menu cell, edited value, and BankData's
         * scene_mask_voice_edit. Output: every masked resident Scene receives
         * the generated Kit endpoint selected by Morph edit mode. This cannot
         * use preset_setInstrumentParameter() because there is no descriptor
         * index or instrument-file storage for generated track-7 decay.
         */
        if (cell->kit_setting ==
            MENU_KIT_SETTING_SLOT6_TRACK7_AMP_DECAY) {
            for (scene_index = 0u;
                 scene_index < SCENE_SLOT_TOTAL;
                 scene_index++) {
                if ((edit_mask & (1ul << scene_index)) == 0u)
                    continue;
                changed |= preset_setSlot6Track7Decay(
                    scene_index, 0u,
                    morphView ? INSTRUMENT_IMAGE_MORPH
                                       : INSTRUMENT_IMAGE_MAIN,
                    (uint8_t)value,
                    (uint8_t)(!morphView &&
                              scene_index == scene_getActiveIndex()));
            }
            /*
             * 7dc menu edit clears its step override (S081 §5.2).
             *
             * What: calls instrumentManager_clearSlot6Track7StepDecayOverride()
             * and seq_clearSceneAutomationBit(index) for the generated
             * slot-6/track-7 decay target. The clear function already exists at
             * InstrumentManager.c:2695. Why: same as the Scene-setting clears: a
             * menu edit of this parameter clears the automation override so the
             * menu value takes effect immediately. Affiliates:
             * instrumentManager_clearSlot6Track7StepDecayOverride,
             * sceneModTarget_slot6DecayId, seq_clearSceneAutomationBit.
             */
            instrumentManager_clearSlot6Track7StepDecayOverride();
            {
                uint16_t target = sceneModTarget_slot6DecayId();
                uint8_t index;

                if (target != (uint16_t)INSTRUMENT_PARAM_INVALID &&
                    sceneModTarget_indexFromId(target, &index))
                    seq_clearSceneAutomationBit(index);
            }
            return changed;
        }
        if (menu_kitSettingT7Layer(cell) < SCENE_TRACK7_DECAY_LAYERS) {
            /*
             * Commit a Tetrakt track-7 decay layer (S104 P1).
             *
             * What: every masked resident Scene receives the layer's Kit
             * endpoint (Normal, or Morph in a Morph view) through
             * preset_setSlot6Track7Decay(), which also ends that layer's step
             * override (Rule A: the menu value takes effect at the next
             * track-7 hit). No Scene-automation bit: the layer's automation
             * is the slot-6 descriptor on track 7's steps, not `7dc`.
             */
            const uint8_t layer = menu_kitSettingT7Layer(cell);

            for (scene_index = 0u; scene_index < SCENE_SLOT_TOTAL; scene_index++) {
                if ((edit_mask & (1ul << scene_index)) == 0u)
                    continue;
                changed |= preset_setSlot6Track7Decay(
                    scene_index, layer,
                    morphView ? INSTRUMENT_IMAGE_MORPH : INSTRUMENT_IMAGE_MAIN,
                    (uint8_t)value,
                    (uint8_t)(!morphView && scene_index == scene_getActiveIndex()));
            }
            return changed;
        }
        return 0u;
    }
    if (cell->kind == MENU_CELL_INSTRUMENT) {
        uint32_t edit_mask = bank_editTargetMask();
        uint8_t scene_index;
        uint8_t changed = 0u;
        if (!cell->descriptor)
            return 0u;
        /*
         * Instrument menu edit sets the override before applying (S081 §5.1, R12).
         *
         * What: one call, seq_menuOverrideSet(cell->slot, cell->descriptor_index),
         * before the edit-mask Scene loop. It applies to Normal and Morph-image
         * edits (both change the value that sounds). It is not called per Scene:
         * the edit mask is a set of Scenes, while the override belongs to the one
         * runtime slot that the active Scene's edit writes, and the active Scene is
         * always in the commit set. Why: R12 says a menu edit suppresses that
         * parameter's step automation until the voice's next trigger. Setting it
         * before preset_setInstrumentParameter() clears the held bit first, so the
         * guarded runtime write (presetMorph_writeRuntimeBase()) goes through.
         * Inputs: cell slot and descriptor index. Outputs: override bit set, held
         * bit cleared. Affiliates: seq_menuOverrideSet(),
         * preset_setInstrumentParameter(), seq_drainPendingAutomationTo() filter.
         */
        seq_menuOverrideSet(cell->slot, cell->descriptor_index);
        for (scene_index = 0u;
             scene_index < SCENE_SLOT_TOTAL;
             scene_index++) {
            if ((edit_mask & (1ul << scene_index)) == 0u)
                continue;
            if (cell->descriptor->flags & INSTRUMENT_PARAM_FLAG_MORPHABLE) {
                changed |= preset_setInstrumentParameter(
                    scene_index, cell->slot, cell->descriptor_index,
                    morphView ? INSTRUMENT_IMAGE_MORPH
                                       : INSTRUMENT_IMAGE_MAIN,
                    (uint8_t)value);
            } else if (!morphView) {
                changed |= preset_setSupplementalParameter(
                    scene_index, cell->slot, cell->descriptor_index, value);
            }
        }
        /*
         * Clamp osc1_wave after a typ switch (S087 stage B; P0 r8).
         *
         * What:       when the committed cell is a SELECTOR row tagged
         *             IM_SPECIAL_OSC_TYPE, read the slot's stored osc1_wave
         *             (Normal and Morph endpoints) in every edited Scene and,
         *             where a value exceeds instrumentManager_waveCellCount()
         *             for the new type, commit the clamped value with
         *             preset_setInstrumentParameter() (both images).
         * Why:        the user rule: the wav value is used as it is, clamped
         *             to something that exists on switch; the stored value
         *             must show what plays. Values in range are untouched.
         *             Stage B only offers wav, so the clamp is a no-op until
         *             the sample types exist.
         * Inputs:     cell, edit mask, the new type.
         * Outputs:    clamped stored osc1_wave where needed; changed flag.
         * Affiliates: osc_setType() (the runtime clamp);
         *             instrumentManager_waveCellCount().
         */
        if ((cell->descriptor->runtime.special & IM_SPECIAL_WRITER_MASK) ==
            IM_SPECIAL_OSC_TYPE) {
            const kit_instrument_slot_t *owner =
                scene_instrumentSlotConst(scene_getActiveIndex(), cell->slot);
            /* S105 P1 A8: a Katran's kat_b_type (OSC2) clamps kat_b_wave;
             * every other typ row clamps osc1_wave */
            const char *waveKey =
                ((cell->descriptor->runtime.special & IM_SPECIAL_OSC_MASK) == IM_SPECIAL_OSC2 &&
                 owner && owner->type == INSTRUMENT_TYPE_KAT) ? "kat_b_wave" : "osc1_wave";
            uint8_t wave_index = INSTRUMENT_PARAM_COUNT;
            uint8_t i;

            if (owner) {
                for (i = 0u; i < INSTRUMENT_PARAM_COUNT; i++) {
                    const ParamDescriptor *d =
                        instrumentManager_descriptor(owner->type, i);

                    if (!d)
                        break;
                    if (strcmp(d->file_key, waveKey) == 0) {
                        wave_index = i;
                        break;
                    }
                }
            }
            if (wave_index < INSTRUMENT_PARAM_COUNT) {
                const ParamDescriptor *wave_desc =
                    instrumentManager_descriptor(owner->type, wave_index);
                uint8_t max_wave = (uint8_t)(
                    instrumentManager_waveCellCount(cell->slot, wave_desc) - 1u);

                for (scene_index = 0u;
                     scene_index < SCENE_SLOT_TOTAL;
                     scene_index++) {
                    const kit_instrument_slot_t *inst;

                    if ((edit_mask & (1ul << scene_index)) == 0u)
                        continue;
                    inst = scene_instrumentSlotConst(scene_index, cell->slot);
                    if (!inst)
                        continue;
                    if (inst->parameter_images.instrument_parameters[wave_index] >
                        max_wave)
                        changed |= preset_setInstrumentParameter(
                            scene_index, cell->slot, wave_index,
                            INSTRUMENT_IMAGE_MAIN, max_wave);
                    if (inst->parameter_images
                            .morph_instrument_parameters[wave_index] > max_wave)
                        changed |= preset_setInstrumentParameter(
                            scene_index, cell->slot, wave_index,
                            INSTRUMENT_IMAGE_MORPH, max_wave);
                }
            }
        }
        return changed;
    }
    if (cell->kind == MENU_CELL_SCENE_SETTING) {
        uint32_t edit_mask = bank_editTargetMask();
        uint8_t scene_index;
        uint8_t changed = 0u;

        /*
         * Commit retained Scene-owned VOICE mix settings through Preset.
         *
         * Inputs: scene_mask_voice_edit, zero-based slot, and clamped UI
         * value. Outputs: each masked Scene retains the setting; active Scene
         * runtime side effects still occur only when the loop reaches the
         * active Scene because the Preset setters guard runtime by Scene index.
         */
        for (scene_index = 0u;
             scene_index < SCENE_SLOT_TOTAL;
             scene_index++) {
            if ((edit_mask & (1ul << scene_index)) == 0u)
                continue;
            switch (cell->scene_setting) {
            case MENU_SCENE_SETTING_AUDIO_OUT:
                changed |= preset_setVoiceAudioOut(scene_index, cell->slot,
                                                   (uint8_t)value);
                break;
            case MENU_SCENE_SETTING_FX_SEND_AMOUNT:
                /* S075 F2-H: view selects the retained send endpoint. */
                changed |= morphView
                    ? preset_setVoiceFxSendMorph(scene_index, cell->slot,
                                                 (uint8_t)value)
                    : preset_setVoiceFxSendAmount(scene_index, cell->slot,
                                                  (uint8_t)value);
                break;
            case MENU_SCENE_SETTING_FADER_SETTING:
                changed |= preset_setVoiceFaderSetting(scene_index,
                                                       cell->slot,
                                                       (uint8_t)value);
                break;
            case MENU_SCENE_SETTING_VOICE_MORPH:
                if (scene_getVoiceMorphAmount(scene_index, cell->slot) !=
                    (uint8_t)value) {
                    preset_morphVoiceScene(scene_index, cell->slot,
                                           (uint8_t)value);
                    changed = 1u;
                }
                break;
            default:
                break;
            }
        }
        /*
         * Scene-setting menu edit clears that slot's override (S081 §5.2).
         *
         * What: after the Scene-setting commit, calls the per-slot clear
         * (preset_clearFxSendStepOverride) and
         * seq_clearSceneAutomationBit(index). Why: §5.2 says a menu edit of
         * these parameters clears the automation override so the menu value takes
         * effect immediately. Voice Morph needs no clear (its override rule is
         * unchanged), and fader mode is not automatable. Inputs: slot, Scene
         * automation index. Outputs: override cleared, dirty bit cleared.
         * Affiliates: preset_clearFxSendStepOverride,
         * seq_clearSceneAutomationBit. S106 P7 (D1): audio out has no step
         * override any more.
         */
        if (cell->scene_setting == MENU_SCENE_SETTING_FX_SEND_AMOUNT) {
            preset_clearFxSendStepOverride(cell->slot);
        } else {
            return changed;
        }
        {
            uint16_t target = (uint16_t)menu_sceneSettingAutomationTarget(cell);
            uint8_t index;

            if (target != (uint16_t)INSTRUMENT_PARAM_INVALID &&
                sceneModTarget_indexFromId(target, &index))
                seq_clearSceneAutomationBit(index);
        }
        return changed;
    }
    /*
     * S080 G8: chain editor cells commit to the viewed Scene only (no VOICE
     * edit-mask fan-out); see menu_commitChainParam().
     */
    if (cell->kind == MENU_CELL_STATIC &&
        menu_paramIsChain(cell->static_param))
        return menu_commitChainParam(cell->static_param, (uint8_t)value);
    /*
     * S080 P2 Defect 8a: STEP-page lop cell.
     *
     * What: commits the on/off value to the viewed Scene's active track via
     * PatternData and refreshes the mirror. Why: PAR_TRACK_LOOPABLE sits in
     * the appended id range that menu_sendAllGlobals() replays on every
     * settings load, so it must not commit through menu_parseGlobalParam().
     * Inputs: clamped 0/1. Outputs: pat_setTrackLoopable(). Affiliates:
     * pat_applyTrackSettingsToMenu(), seq_loopableTrackMask().
     */
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_TRACK_LOOPABLE) {
        pat_setTrackLoopable(menu_getViewedPattern(), menu_getActiveVoice(),
                             (uint8_t)(value != 0u));
        parameter_values[PAR_TRACK_LOOPABLE] = (uint8_t)(value != 0u);
        return 1u;
    }
    /*
     * S081 P2: STEP-page rmp cell.
     *
     * What: commits off/on to the viewed Scene's active track via PatternData
     * and refreshes the mirror. Why: PAR_TRACK_AUTO_SMOOTH sits in the
     * appended id range that menu_sendAllGlobals() replays on every settings
     * load, so it must not commit through menu_parseGlobalParam() (loopable
     * precedent). Inputs: clamped 0/1. Outputs: pat_setTrackAutoSmooth().
     * Affiliates: pat_applyTrackSettingsToMenu(), seq_rampStepEvent().
     */
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_TRACK_AUTO_SMOOTH) {
        pat_setTrackAutoSmooth(menu_getViewedPattern(), menu_getActiveVoice(),
                               (uint8_t)(value != 0u));
        parameter_values[PAR_TRACK_AUTO_SMOOTH] = (uint8_t)(value != 0u);
        return 1u;
    }
    /*
     * S106 P4: STEP-page sus cell (sub-page 3).
     *
     * What: commits off/on to the viewed Scene's active track via PatternData
     * and refreshes the mirror. Why: PAR_TRACK_SUSTAIN sits in the appended id
     * range that menu_sendAllGlobals() replays on every settings load, so it
     * must not commit through menu_parseGlobalParam() (the lop/rmp precedent).
     * Inputs: clamped 0/1. Outputs: pat_setTrackSustain(). Affiliates:
     * pat_applyTrackSettingsToMenu(), LiveRecord (liveRec_holdEligible()),
     * seq_keyHoldFlags(). S106 P4 SD4: an on -> off change releases the
     * track's held note (seq_keyHoldEnd()).
     */
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_TRACK_SUSTAIN) {
        const uint8_t was = pat_trackSustain(menu_getViewedPattern(),
                                             menu_getActiveVoice());

        pat_setTrackSustain(menu_getViewedPattern(), menu_getActiveVoice(),
                            (uint8_t)(value != 0u));
        parameter_values[PAR_TRACK_SUSTAIN] = (uint8_t)(value != 0u);
        /* S106 P4 SD4: switching the mode off releases the track's held note
         * now; a key still down would no longer see sustain mode at its
         * key-up (seq_keyHoldFlags()), and stop does not end key holds.
         * S106 P5 revisions F1: only a note a key hold still owns. */
        if (was != 0u && value == 0u)
            seq_keyHoldEnd(menu_getActiveVoice());
        return 1u;
    }
    /* S106 P7 (SD10): Generator cells commit to the Scene's generator block
     * (the edit-mask Scenes of the same type), never to parameter_values[]. */
    if (cell->kind == MENU_CELL_STATIC && menu_isGenParam(cell->static_param))
        return menu_genCellCommit(cell->static_param, value);
    /*
     * S074 bus compressor cells are Scene-owned, not Global-owned mirrors.
     * Fan out the clamped value through Preset and refresh from the active
     * Scene; this prevents settings.cfg bulk apply from writing SceneData.
     */
    if (cell->kind == MENU_CELL_STATIC &&
        menu_paramIsBusComp(cell->static_param))
        return menu_commitBusCompParam(cell->static_param, (uint8_t)value);
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_EFFECT_MORPH)
        return menu_commitEffectMorphParam((uint8_t)value);
    /*
     * SHIFT Morph view rule (S078 P4, project-wide): only morphable cells are
     * redirected to a Morph endpoint. On the STEP page that is len/scl/shf
     * (menu_patternTrackMorphEndpointActive()). The non-morphable run, mch,
     * and not cells fall through to the ordinary Normal commit below, so a
     * Morph view never blanks or locks a parameter, matching VOICE
     * (menu_paramUsesMorphView()) and the Effect page (EffectsManager Normal
     * fallback). Affiliates: menu_getParameterDisplayValue(),
     * menu_getPlayModeName().
     */
    if (panel && cell->kind == MENU_CELL_STATIC &&
        menu_patternTrackMorphEndpointActive(cell->static_param)) {
        /*
         * Commit a STEP-page track Morph endpoint edit (S078 §5.4).
         *
         * What: routes the clamped value to the active Scene's track Morph
         * endpoint for the viewed pattern and active track, exactly like the
         * VOICE SHIFT Morph view. Why: the retained Pattern Normal values and
         * the flat parameter_values[] mirror must not change in Morph view.
         * Shared by the encoder and the endless pots (both converge on
         * menu_cellCommitValue).
         */
        uint8_t track = menu_getActiveVoice();
        uint8_t scene_index = menu_getViewedPattern();

        switch (cell->static_param) {
        case PAR_TRACK_LENGTH:
            scene_setTrackMorphLength(scene_index, track, (uint8_t)value);
            /* Morph endpoint edit clears the step override (S081 §5.2). */
            menu_clearTrackTimingOverride(0u, PRESETMORPH_TRACK_LENGTH);
            break;
        case PAR_TRACK_SCALE:
            scene_setTrackMorphScale(scene_index, track, (uint8_t)value);
            menu_clearTrackTimingOverride(1u, PRESETMORPH_TRACK_SCALE);
            break;
        default:
            scene_setTrackMorphShuffle(scene_index, track, (uint8_t)value);
            menu_clearTrackTimingOverride(2u, PRESETMORPH_TRACK_SHUFFLE);
            break;
        }
        return 1u;
    }
    if (cell->kind == MENU_CELL_STATIC) {
        uint8_t *paramValue = menu_getParameterEditPtr(cell->static_param);
        uint8_t old_value;
        if (!paramValue)
            return 0u;
        old_value = *paramValue;
        *paramValue = (uint8_t)value;
        menu_sendEditedParameter(cell->static_param, *paramValue);
        /*
         * Persist every real Global-page value change through one future-proof
         * commit boundary.
         *
         * Inputs: resolved static parameter, old/final bytes, and active page.
         * Outputs: changed Global settings restart the one-second settings.cfg
         * debounce; AutoSave additionally applies its in-memory filesystem
         * policy immediately. Why: encoder and endless-pot edits converge here,
         * while menu_parseGlobalParam() is also used by bulk settings apply and
         * must not manufacture writes. PERF/Pattern static cells are excluded
         * by the page test. Affiliates: filesystem settings scheduler and
         * filesystem_setAutosaveEnabled().
         */
        if (panel && old_value != *paramValue &&
            /* rtk is runtime-only; a change must not schedule a settings write
             * (S081 §11, B-5c). */
            cell->static_param != PAR_AUTOM_TRACK &&
            (menu_activePage == MENU_MIDI_PAGE ||
             menu_activePage == RECORDING_PAGE)) {
            filesystem_markSettingsDirty();
            if (cell->static_param == PAR_AUTOSAVE_ENABLED)
                filesystem_setAutosaveEnabled(*paramValue);
        }
        return 1u;
    }
    return 0u;
}

/* Panel edit commit (encoder, pots): live view state. Contract above. */
static uint8_t menu_cellCommitValue(const menu_cell_t *cell, uint16_t value)
{
    return menu_cellCommitValueEx(cell, value, 1u);
}

/*
 * Track timing target from MIDI (S083 C2; plan 3.5 Scene targets).
 *
 * What: writes length/scale/shuffle of track `d->voice_slot` in the active
 * Scene (Pattern data: never fanned out, edit-mask rule), clears that
 * track's step override and Scene automation bit like a STEP menu edit
 * (S081 5.2), and refreshes the STEP mirrors when that track and Scene
 * are on screen. Inputs: descriptor, 7-bit value. Output: 1.
 */
static uint8_t menu_commitTrackTimingTarget(
    const scene_mod_target_descriptor_t *d, uint8_t value)
{
    const uint8_t scene = scene_getActiveIndex();
    const uint8_t track = d->voice_slot;

    if (track >= NUM_TRACKS)
        return 0u;
    if (value < d->min_value) value = (uint8_t)d->min_value;
    if (value > d->max_value) value = (uint8_t)d->max_value;
    if (d->kind == SCENE_MOD_TARGET_KIND_TRACK_LENGTH) {
        pat_setTrackLength(scene, track, value);
        menu_clearTrackTimingOverrideFor(track, 0u, PRESETMORPH_TRACK_LENGTH);
    } else {
        /* S106 P7 (D1): length and scale only; shuffle has no target. */
        pat_setTrackScale(scene, track, value);
        menu_clearTrackTimingOverrideFor(track, 1u, PRESETMORPH_TRACK_SCALE);
    }
    if (scene == menu_getViewedPattern() && track == menu_getActiveVoice())
        pat_applyTrackSettingsToMenu(scene, track);
    return 1u;
}

/* 7-bit -> 8-bit Morph amount (the automation translation, plan C3). */
static uint8_t menu_morphFrom7(uint8_t v)
{
    return (v < 127u) ? (uint8_t)(v * 2u) : 255u;
}

/*
 * Commit one MIDI parameter write as a menu edit (S083 Q1, C3, C9).
 *
 * What: resolves a 9-bit target in the ACTIVE Scene (Scene 17 while
 * active) to the same commit a menu cell performs, with the panel's view
 * state switched off (Normal image), then records it and repaints it:
 *  - Instrument 0..383: an Instrument cell for the active slot type; the
 *    value is clamped to the descriptor's menu domain (dtype, lists,
 *    target tokens); seq_menuOverrideSet() + fan-out (R12);
 *  - Scene 384..447: Nvm/fxm through their static cells with the 7-bit
 *    Morph translation; Nou/Nfx through the Scene-setting cell (override
 *    clears); 7dc through the Kit-setting cell; track len/scl/shf through
 *    menu_commitTrackTimingTarget(); retired/unused IDs refused;
 *  - Effect 448..510: the Effect row of the active type, WIDE8 rows
 *    through the type's expand7 (the automation rule), Normal image,
 *    EffectsManager fan-out and menuHold (R13).
 * Then, in LATCH/OVERDUB, liveRec_paramIn(id, MIDI) for automatable
 * targets except track length (as menu_liveRecRecordCell() minus its
 * panel-view exclusions, which cannot apply to MIDI), and
 * menu_notifyTargetChanged(id).
 * Why: Q1: MIDI has the same effect as a menu edit, same priority, same
 * actions against automation and recording; the display follows.
 * Inputs: id, value 0..127, origin (MIDI_ORIGIN_MIDI; reserved for later
 * external sources). Output: 1 when the ID is a valid target in the active
 * Scene (the caller counts the message as consumed), else 0.
 * Context: foreground. Accessors: midiControl_writeTarget().
 * Affiliates: menu_cellCommitValueEx(), menu_clampCellValue(),
 * liveRec_paramIn(), effects_setParameter(), sceneModTarget_descriptor().
 */
uint8_t menu_commitTargetEdit(uint16_t id, uint8_t value, uint8_t origin)
{
    menu_cell_t cell;
    uint16_t v = value;
    uint8_t recordable = 0u;

    (void)origin;
    if (value > 127u)
        value = 127u;
    memset(&cell, 0, sizeof(cell));
    if (instrumentParam_isVoiceParameter(id)) {
        const kit_instrument_slot_t *instr = scene_instrumentSlotConst(
            scene_getActiveIndex(), instrumentParam_slot(id));

        if (!instr)
            return 0u;
        cell.kind = MENU_CELL_INSTRUMENT;
        cell.slot = instrumentParam_slot(id);
        cell.descriptor_index = instrumentParam_local(id);
        cell.descriptor = instrumentManager_descriptor(instr->type,
                                                       cell.descriptor_index);
        if (!cell.descriptor)
            return 0u;
        menu_clampCellValue(&cell, &v);
        (void)menu_cellCommitValueEx(&cell, v, 0u);
        recordable = (uint8_t)((cell.descriptor->flags &
                                INSTRUMENT_PARAM_FLAG_AUTOMATABLE) != 0u);
    } else if (sceneModTarget_isSceneTarget(id)) {
        const scene_mod_target_descriptor_t *d = sceneModTarget_descriptor(id);

        if (!d)
            return 0u;
        if (value < d->min_value) value = (uint8_t)d->min_value;
        if (value > d->max_value) value = (uint8_t)d->max_value;
        switch (d->kind) {
        case SCENE_MOD_TARGET_KIND_VOICE_MORPH:
            cell.kind = MENU_CELL_STATIC;
            cell.static_param = (uint16_t)(PAR_VOICE1_MORPH + d->voice_slot);
            v = menu_morphFrom7(value);
            break;
        case SCENE_MOD_TARGET_KIND_EFFECT_MORPH:
            cell.kind = MENU_CELL_STATIC;
            cell.static_param = PAR_EFFECT_MORPH;
            v = menu_morphFrom7(value);
            break;
        case SCENE_MOD_TARGET_KIND_FX_SEND:
            cell.kind = MENU_CELL_SCENE_SETTING;
            cell.scene_setting = MENU_SCENE_SETTING_FX_SEND_AMOUNT;
            cell.slot = d->voice_slot;
            v = value;
            break;
        case SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY:
            cell.kind = MENU_CELL_KIT_SETTING;
            cell.kit_setting = MENU_KIT_SETTING_SLOT6_TRACK7_AMP_DECAY;
            v = value;
            break;
        case SCENE_MOD_TARGET_KIND_TRACK_LENGTH:
        case SCENE_MOD_TARGET_KIND_TRACK_SCALE:
            (void)menu_commitTrackTimingTarget(d, value);
            break;
        default:
            return 0u;	/* retired or unused */
        }
        if (cell.kind != MENU_CELL_EMPTY)
            (void)menu_cellCommitValueEx(&cell, v, 0u);
        recordable = (uint8_t)((d->use_flags &
                                SCENE_MOD_TARGET_USE_AUTOMATION) != 0u &&
                               d->kind != SCENE_MOD_TARGET_KIND_TRACK_LENGTH);
    } else if (effectTarget_isEffectId(id)) {
        uint8_t local = effectTarget_local(id);
        effect_type_id_t type = effects_activeType();
        const effect_param_descriptor_t *d = effects_descriptor(type, local);

        if (!d || local >= EFFECT_TARGET_PATTERN_LOCAL_LIMIT)
            return 0u;
        v = ((d->effect_flags & EFFECT_PARAM_FLAG_WIDE8) && d->expand7)
            ? d->expand7(value) : value;
        (void)effects_setParameter(scene_getActiveIndex(), local,
                                   EFFECT_IMAGE_NORMAL, (uint8_t)v);
        recordable = effects_paramAutomatable(type, local);
    } else {
        return 0u;
    }
    if (recordable)
        liveRec_paramIn(id, LIVEREC_SRC_MIDI);
    menu_notifyTargetChanged(id);
    return 1u;
}

/*
 * Global Morph from MIDI CC1 on G (S083 C7, Q1; G-1 binding).
 *
 * What: commits PAR_MORPH through its static cell exactly like the PERF
 * `mrp` edit (edit-mask fan-out through preset_morphScene(), which also
 * sets the Effect Morph), never records (global Morph is never recorded,
 * G-1), and repaints `mrp`, the six per-voice Morph cells and `fxm` when
 * visible. Inputs: 7-bit value (translated
 * 0..126 -> x2, 127 -> 255). Accessor: midiControl_handleCc().
 */
void menu_commitGlobalMorphFromMidi(uint8_t value)
{
    menu_cell_t cell;
    uint8_t slot;

    memset(&cell, 0, sizeof(cell));
    cell.kind = MENU_CELL_STATIC;
    cell.static_param = PAR_MORPH;
    (void)menu_cellCommitValueEx(&cell, menu_morphFrom7(value), 0u);
    if (menu_paramVisible(PAR_MORPH))
        menu_knobs_dirty = 1u;
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++)
        menu_notifyTargetChanged(sceneModTarget_voiceMorphId(slot));
    /* Global Morph also sets the Effect Morph (`fxm`, S083 follow-up). */
    menu_notifyTargetChanged(sceneModTarget_effectMorphId());
}

static uint8_t menu_lfoTargetContext(const menu_cell_t *cell,
                                     menu_lfo_target_context_t *ctx)
{
    const kit_instrument_slot_t *source;
    uint8_t voice_index;
    uint8_t param_index;
    instrument_param_value_t raw_voice;
    uint8_t pair;
    instrument_binding_kind_t voice_kind;
    instrument_binding_kind_t param_kind;

    /*
     * Resolve the two-cell LFO target editing context for one source slot/pair.
     *
     * Inputs: a resolved instrument menu cell, either lfo_target_voice or
     * lfo_target_param for pair 1 or pair 2, and an output context. Outputs:
     * source slot, pair id, sibling descriptor indices, raw/clamped target
     * voice, target slot, and current stored target parameter. The function
     * returns 0 when the cell is not an LFO target cell or the current source
     * instrument type does not expose both target bindings for that pair.
     *
     * Why this cannot be folded into the encoder/knob handlers: those handlers
     * should describe input mechanics, not know how an instrument registry maps
     * sibling storage cells. The same context is needed by display, encoder,
     * endless knobs, and later load normalization, so keeping one resolver
     * prevents each caller from making descriptor-index assumptions.
     *
     * Common accessors/affiliates: scene_instrumentSlotConst() reads the
     * current source slot type and generic SceneData storage;
     * instrumentManager_descriptorIndexForBinding() finds sibling descriptor
     * cells by binding kind; InstrumentManager target helpers validate the
     * selected target slot's current instrument descriptor flags.
     */
    if (!ctx || !cell || cell->kind != MENU_CELL_INSTRUMENT ||
        !cell->descriptor ||
        !menu_lfoTargetPairForKind(cell->descriptor->runtime.kind, &pair, 0, 0,
                                   &voice_kind, &param_kind))
        return 0u;

    memset(ctx, 0, sizeof(*ctx));
    ctx->scene_index = scene_getActiveIndex();
    ctx->source_slot = cell->slot;
    ctx->target_pair = pair;
    ctx->target_voice_kind = voice_kind;
    ctx->target_param_kind = param_kind;
    source = scene_instrumentSlotConst(ctx->scene_index, ctx->source_slot);
    if (!source)
        return 0u;

    if (!instrumentManager_descriptorIndexForBinding(
            source->type, voice_kind, &voice_index) ||
        !instrumentManager_descriptorIndexForBinding(
            source->type, param_kind, &param_index)) {
        return 0u;
    }

    raw_voice = source->parameter_images.instrument_parameters[voice_index];
    ctx->target_voice_index = voice_index;
    ctx->target_param_index = param_index;
    ctx->raw_target_voice = raw_voice;
    if (raw_voice < INSTRUMENT_TARGET_VOICE_FIRST)
        ctx->target_voice = 1u;
    else if (raw_voice > INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST)
        ctx->target_voice = INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST;
    else
        ctx->target_voice = raw_voice;
    /* Non-voice namespaces (`scn`, `fx`) have no target slot. */
    ctx->target_is_scene =
        (uint8_t)(ctx->target_voice > INSTRUMENT_TARGET_VOICE_LAST);
    ctx->target_slot = ctx->target_is_scene
        ? 0xffu
        : (uint8_t)(ctx->target_voice - 1u);
    ctx->target_param_token =
        source->parameter_images.instrument_parameters[param_index];
    return 1u;
}

static instrument_target_token_t menu_lfoTargetNormalizeToken(
    const menu_lfo_target_context_t *ctx, instrument_target_token_t token)
{
    instrument_param_id_t display_id;

    /*
     * Normalize an LFO target token against the selected target voice.
     *
     * Inputs: an already resolved LFO target context and a retained byte token.
     * Output: off or a byte token that is valid in the current namespace. Voice
     * namespaces store descriptor-local indices; the Scene namespace stores
     * Scene target-table indices. Display/runtime code expands the token only
     * long enough to reuse canonical target helpers.
     *
     * Why this is separate from the edit functions: voice edits, parameter
     * edits, display, and load normalization all need the same invariant:
     * lfo_target_param is either off, belongs to the selected target voice and
     * is modulatable for that voice slot's current instrument type, or belongs
     * to the Scene mod target namespace when DstVoice is `scn`.
     *
     * Common clients/affiliates: menu_lfoTargetEditVoice() preserves the local
     * descriptor across voice changes through this helper; display treats stale
     * values as off; InstrumentManager supplies canonical ID packing and
     * descriptor-flag validation.
     */
    if (!ctx || token == INSTRUMENT_TARGET_TOKEN_OFF) {
        return INSTRUMENT_TARGET_TOKEN_OFF;
    }

    display_id = instrumentManager_lfoTargetIdFromToken(
        ctx->scene_index, ctx->source_slot, ctx->target_voice, token,
        INSTRUMENT_TARGET_MODULATION);
    return instrumentManager_lfoTargetTokenFromId(
        ctx->scene_index, ctx->target_voice, display_id,
        INSTRUMENT_TARGET_MODULATION);
}

static uint8_t menu_lfoTargetCommitVoiceAndReconcile(
    const menu_cell_t *cell, const menu_lfo_target_context_t *ctx,
    uint16_t raw_voice)
{
    uint8_t voice;
    instrument_target_token_t reconciled;
    uint8_t ok;

    /*
     * Commit a target voice and reconcile the sibling target parameter.
     *
     * Inputs: the edited lfo_target_voice cell, its context before the voice
     * change, and the requested raw voice value. Outputs: the clamped voice is
     * stored in the source slot; lfo_target_param preserves its local byte
     * token only when that token is valid in the new namespace, otherwise it is
     * reset to off. Return value is nonzero when the voice commit succeeded.
     *
     * Why this cannot be folded into menu_cellCommitValue(): generic cell
     * commit deliberately knows only one descriptor cell at a time. LFO target
     * voice is a paired control: changing it must preserve or invalidate its
     * sibling target parameter. Keeping pair reconciliation here lets the
     * generic SceneData setter stay single-cell and reusable.
     *
     * Common accessors/affiliates: preset_setSupplementalParameter() writes
     * source slot storage and performs current runtime validation;
     * menu_lfoTargetNormalizeToken() applies target-slot descriptor rules;
     * InstrumentManager owns all target capability checks.
     */
    if (!cell || !ctx)
        return 0u;
    if (raw_voice < INSTRUMENT_TARGET_VOICE_FIRST)
        voice = INSTRUMENT_TARGET_VOICE_FIRST;
    else if (raw_voice > INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST)
        voice = INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST;
    else
        voice = (uint8_t)raw_voice;

    ok = preset_setSupplementalParameter(ctx->scene_index, ctx->source_slot,
                                         ctx->target_voice_index, voice);
    {
        menu_lfo_target_context_t next = *ctx;
        next.raw_target_voice = voice;
        next.target_voice = voice;
        /* Both `scn` and `fx` are non-voice namespaces. */
        next.target_is_scene =
            (uint8_t)(voice > INSTRUMENT_TARGET_VOICE_LAST);
        next.target_slot = next.target_is_scene
            ? 0xffu
            : (uint8_t)(voice - 1u);
        reconciled =
            menu_lfoTargetNormalizeToken(&next, ctx->target_param_token);
        (void)preset_setSupplementalParameter(ctx->scene_index,
                                              ctx->source_slot,
                                              ctx->target_param_index,
                                              reconciled);
    }
    return ok;
}

static uint8_t menu_lfoTargetEditVoice(const menu_cell_t *cell, int16_t delta)
{
    menu_lfo_target_context_t ctx;
    int16_t next;

    /*
     * Apply encoder/knob movement to lfo_target_voice.
     *
     * Inputs: the resolved voice target cell and signed movement delta from
     * either the main encoder or an endless pot. Outputs: the target voice is
     * clamped to 1..INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST (`scn` = 7,
     * `fx` = 8), and the sibling target parameter is reconciled against the new
     * selected namespace.
     *
     * Why this is a separate edit helper: encoder and knob paths previously
     * edited the field as a generic 0..127 value. Both controls must share the
     * same clamp/reconcile rule, and that rule depends on sibling descriptor
     * storage rather than only the edited cell.
     *
     * Common clients/affiliates: menu_encoderChangeParameter(),
     * menu_parseKnobDelta(), preset_setSupplementalParameter(), and
     * InstrumentManager's registry-driven target validation.
     */
    if (!menu_lfoTargetContext(cell, &ctx))
        return 0u;
    next = (int16_t)ctx.target_voice + delta;
    if (next < (int16_t)INSTRUMENT_TARGET_VOICE_FIRST)
        next = INSTRUMENT_TARGET_VOICE_FIRST;
    else if (next > (int16_t)INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST)
        next = INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST;
    return menu_lfoTargetCommitVoiceAndReconcile(cell, &ctx, (uint16_t)next);
}

static uint8_t menu_lfoTargetEditParam(const menu_cell_t *cell, int16_t delta)
{
    menu_lfo_target_context_t ctx;
    instrument_target_token_t token;
    uint8_t steps;
    int8_t dir;

    /*
     * Apply encoder/knob movement to lfo_target_param.
     *
     * Inputs: the resolved target-parameter cell and signed movement delta.
     * Outputs: the source slot stores only off or a byte token in the selected
     * namespace. Non-modulatable descriptors and unsupported Scene targets are
     * skipped, so the picker exposes exactly one off position.
     *
     * Why this cannot be part of menu_encoderChangeParameter(): the same
     * filtered traversal is required for endless knobs and future normalization
     * work. It also depends on sibling lfo_target_voice storage and target
     * slot registry state, neither of which belongs in the generic numeric
     * edit path.
     *
     * Common clients/affiliates: both physical edit paths, SceneData's generic
     * per-slot storage, instrumentManager_stepTargetForSlot(), and the future
     * descriptor-aware DSP modulation adapter.
     */
    if (!menu_lfoTargetContext(cell, &ctx))
        return 0u;

    if (ctx.raw_target_voice != ctx.target_voice) {
        (void)preset_setSupplementalParameter(ctx.scene_index, ctx.source_slot,
                                              ctx.target_voice_index,
                                              ctx.target_voice);
    }

    token = menu_lfoTargetNormalizeToken(&ctx, ctx.target_param_token);
    if (delta == 0) {
        return preset_setSupplementalParameter(ctx.scene_index, ctx.source_slot,
                                               ctx.target_param_index, token);
    }

    dir = (delta > 0) ? 1 : -1;
    steps = (uint8_t)((delta > 0) ? delta : -delta);
    while (steps--) {
        instrument_target_token_t next = instrumentManager_stepLfoTargetToken(
            ctx.scene_index, ctx.target_voice, token, dir,
            INSTRUMENT_TARGET_MODULATION);
        if (next == token)
            break;
        token = next;
        if (token == INSTRUMENT_TARGET_TOKEN_OFF && dir < 0)
            break;
    }

    return preset_setSupplementalParameter(ctx.scene_index, ctx.source_slot,
                                           ctx.target_param_index, token);
}

static uint16_t menu_lfoTargetDisplayValue(const menu_cell_t *cell,
                                           uint16_t raw)
{
    menu_lfo_target_context_t ctx;
    instrument_target_token_t token;

    /*
     * Return the display-safe value for lfo_target_param.
     *
     * Inputs: a resolved menu cell and the raw stored target token. Output:
     * off or a temporary canonical target ID that belongs to the currently
     * selected namespace and is modulatable. This function does not mutate
     * SceneData.
     *
     * Why display normalization is separate from edit normalization: a stale
     * loaded value or instrument-type swap should not draw a target from the
     * wrong voice while the user is merely browsing. Edits will commit the
     * normalized value, but repaint can safely render stale data as off first.
     *
     * Common clients/affiliates: compact four-column rendering,
     * single-parameter target display, menu_lfoTargetNormalizeToken(), and
     * InstrumentManager descriptor validity.
     */
    if (!menu_cellIsLfoTargetParam(cell) ||
        !menu_lfoTargetContext(cell, &ctx)) {
        return raw;
    }
    token = menu_lfoTargetNormalizeToken(&ctx, (instrument_target_token_t)raw);
    return instrumentManager_lfoTargetIdFromToken(
        ctx.scene_index, ctx.source_slot, ctx.target_voice, token,
        INSTRUMENT_TARGET_MODULATION);
}

static instrument_target_token_t menu_velocityTargetNormalize(
    const menu_cell_t *cell, instrument_target_token_t raw)
{
    /*
     * Normalize a velocity destination token against its source voice.
     *
     * Inputs: resolved velo_mod_dest cell and raw stored byte. Output: off, a
     * local descriptor token on the same source slot, or the special token for
     * that voice's own Scene Morph target. This is separate from LFO
     * normalization because velocity has no DstVoice cell.
     */
    if (!menu_cellIsVelocityTargetParam(cell))
        return raw;
    return instrumentManager_targetValidForVelocitySource(
        scene_getActiveIndex(), cell->slot, raw)
        ? raw : INSTRUMENT_TARGET_TOKEN_OFF;
}

static uint8_t menu_velocityTargetEditParam(const menu_cell_t *cell,
                                            int16_t delta)
{
    instrument_target_token_t token;
    uint8_t steps;
    int8_t dir;

    /*
     * Edit one velocity destination cell through the mixed target list.
     *
     * Inputs: resolved velo_mod_dest cell and signed encoder/knob delta.
     * Output: source slot storage receives exactly one byte token: off, a
     * modulatable descriptor target on the same source slot, or the source
     * voice's own Morph Scene target. Non-modulatable descriptors are skipped
     * and there is only one off entry.
     *
     * This cannot use the generic DTYPE_TARGET_SELECTION path because velocity
     * targets are not numeric ranges and are not the old modTargets[] table.
     * The traversal depends on the source slot's current instrument type and
     * the shared SceneModTargets list, so it must call the descriptor/Scene
     * target browsers instead of incrementing raw stored IDs.
     */
    if (!menu_cellIsVelocityTargetParam(cell))
        return 0u;
    token = menu_velocityTargetNormalize(
        cell, (instrument_target_token_t)menu_cellDisplayValue(cell));
    if (delta == 0) {
        return menu_cellCommitValue(cell, token);
    }
    dir = (delta > 0) ? 1 : -1;
    steps = (uint8_t)((delta > 0) ? delta : -delta);
    while (steps--) {
        instrument_target_token_t next =
            instrumentManager_stepVelocityTargetForSource(
                scene_getActiveIndex(), cell->slot, token, dir);
        if (next == token)
            break;
        token = next;
        if (token == INSTRUMENT_TARGET_TOKEN_OFF && dir < 0)
            break;
    }
    return menu_cellCommitValue(cell, token);
}

static uint16_t menu_velocityTargetDisplayValue(const menu_cell_t *cell,
                                                uint16_t raw)
{
    /*
     * Return the display-safe velocity target value.
     *
     * Inputs: resolved menu cell and raw stored target. Output: stale values
     * render as off without mutating SceneData. Edits commit the same
     * normalization through menu_velocityTargetEditParam().
     */
    instrument_target_token_t token =
        menu_velocityTargetNormalize(cell, (instrument_target_token_t)raw);
    if (token == INSTRUMENT_TARGET_TOKEN_OFF)
        return INSTRUMENT_PARAM_INVALID;
    if (token == INSTRUMENT_TARGET_TOKEN_VOICE_MORPH)
        return sceneModTarget_voiceMorphId(cell ? cell->slot : 0xffu);
    return instrumentManager_targetIdFromTokenForSlot(
        scene_getActiveIndex(), cell ? cell->slot : 0xffu, token,
        INSTRUMENT_TARGET_MODULATION);
}

static void menu_copyPaddedField(char *dst, const char *src, uint8_t width)
{
    uint8_t i = 0u;

    /*
     * Menu labels are fixed-width LCD fields, but descriptor text is normal C
     * string data. Copy at most the field width, stop at the first terminator,
     * and pad the rest. This keeps short labels such as "FM" or "LFO" from
     * leaking adjacent string-literal bytes into the display.
     */
    if (src) {
        while (i < width && src[i]) {
            dst[i] = src[i];
            i++;
        }
    }
    while (i < width) {
        dst[i] = ' ';
        i++;
    }
}

static void menu_formatInstrumentTargetShort(uint16_t target, char *valueAsText)
{
    uint8_t slot;
    uint8_t local;
    const kit_instrument_slot_t *instrument;
    const ParamDescriptor *descriptor;

    /*
     * Compact descriptor-target renderer.
     *
     * Descriptor target values are canonical slot*64+descriptor IDs, not
     * indices into the old modTargets[] table. The compact display therefore
     * derives its text from the active Scene's slot type at paint time. Storage
     * remains just the canonical target id in the parameter cell.
     *
     * Output is only the target descriptor's own three-character short name.
     * Earlier code prefixed the voice number (for example "1wa" or "1co"),
     * but LFO target voice is already shown as its own adjacent parameter and
     * the old step-automation voice-prefixed display is being retired. Keeping
     * this renderer descriptor-only prevents redundant voice text from leaking
     * into any current or future descriptor-target browser.
     */
    /* Effect destinations use the active Scene's registry descriptor. */
    if (effectTarget_isEffectId(target)) {
        const effect_param_descriptor_t *effect_descriptor =
            effects_targetDescriptor(scene_getActiveIndex(), target,
                                     INSTRUMENT_TARGET_MODULATION);

        /* S091 P6: named by the Scene's variant (CrumpBit's `sub`). */
        const char *name = NULL;

        if (effect_descriptor &&
            effects_targetLabels(scene_getActiveIndex(), target,
                                 INSTRUMENT_TARGET_MODULATION, &name, NULL,
                                 NULL))
            menu_copyPaddedField(valueAsText, name, 3u);
        else
            memcpy(valueAsText, menuText_off, 3);
        return;
    }
    if (target == INSTRUMENT_PARAM_INVALID ||
        (!instrumentParam_isVoiceParameter(target) &&
         !sceneModTarget_isSceneTarget(target))) {
        memcpy(valueAsText, menuText_off, 3);
        return;
    }

    if (sceneModTarget_isSceneTarget(target)) {
        sceneModTarget_formatShort(target, valueAsText);
        return;
    }

    slot = instrumentParam_slot(target);
    local = instrumentParam_local(target);
    instrument = scene_instrumentSlotConst(scene_getActiveIndex(), slot);
    descriptor = instrument
        ? instrumentManager_descriptor(instrument->type, local)
        : 0;
    if (!descriptor) {
        memcpy(valueAsText, menuText_off, 3);
        return;
    }

    /* S101 P3: an Spc cell's name */
    menu_copyPaddedField(valueAsText, menu_instrumentShortLabel(slot, descriptor), 3u);
}

static void menu_displayInstrumentTargetFull(uint16_t target)
{
    uint8_t slot;
    uint8_t local;
    const kit_instrument_slot_t *instrument;
    const ParamDescriptor *descriptor;

    /* Effect destination: category and long name, like descriptor rows. */
    if (effectTarget_isEffectId(target)) {
        const effect_param_descriptor_t *effect_descriptor =
            effects_targetDescriptor(scene_getActiveIndex(), target,
                                     INSTRUMENT_TARGET_MODULATION);

        /* S091 P6: named by the Scene's variant (CrumpBit's `sub`). */
        const char *cat = NULL;
        const char *lng = NULL;

        if (!effect_descriptor ||
            !effects_targetLabels(scene_getActiveIndex(), target,
                                  INSTRUMENT_TARGET_MODULATION, NULL, &cat,
                                  &lng)) {
            memcpy(&editDisplayBuffer[1][0], menuText_off, 3);
            return;
        }
        menu_copyPaddedField(&editDisplayBuffer[1][0], cat, 8u);
        menu_copyPaddedField(&editDisplayBuffer[1][8], lng, 8u);
        return;
    }
    if (target == INSTRUMENT_PARAM_INVALID ||
        (!instrumentParam_isVoiceParameter(target) &&
         !sceneModTarget_isSceneTarget(target))) {
        memcpy(&editDisplayBuffer[1][0], menuText_off, 3);
        return;
    }

    if (sceneModTarget_isSceneTarget(target)) {
        sceneModTarget_formatFull(target, &editDisplayBuffer[1][0],
                                  &editDisplayBuffer[1][8]);
        return;
    }

    slot = instrumentParam_slot(target);
    local = instrumentParam_local(target);
    instrument = scene_instrumentSlotConst(scene_getActiveIndex(), slot);
    descriptor = instrument
        ? instrumentManager_descriptor(instrument->type, local)
        : 0;
    if (!descriptor) {
        memcpy(&editDisplayBuffer[1][0], menuText_off, 3);
        return;
    }

    /*
     * Full descriptor-target renderer.
     *
     * Inputs: a canonical target ID. Output: row 2 shows the target
     * descriptor's category in columns 0-7 and long name in columns 8-15. The
     * selected target voice is intentionally not repeated here: for LFO target
     * editing, voice is already a separate menu parameter, and repeating
     * "VoiceN" hides the category information the user needs to identify the
     * target. This function stays separate from the compact renderer because
     * the LCD field widths and user-facing purpose are different.
     *
     * Affiliates: SceneData supplies the active target slot type,
     * InstrumentManager resolves the descriptor for the canonical target, and
     * menu_copyPaddedField() keeps short category/long-name strings bounded to
     * their fixed LCD fields.
     */
    {
        /* S089 P2: WFd relabels the transient cells. */
        const char *cat = menuLabel_cat(descriptor->cat_id);
        const char *lng = menuLabel_long(descriptor->long_id);

        menu_instrumentCellLabels(slot, descriptor, &cat, &lng);
        menu_copyPaddedField(&editDisplayBuffer[1][0], cat, 8u);
        menu_copyPaddedField(&editDisplayBuffer[1][8], lng, 8u);
    }
}

/*
 * Learn display (S083 C5, F29).
 * What: the cell whose MIDI target is Learn's target shows `LRN` while a
 * CC is awaited and `FUL` while a refused learn is shown. Inputs: cell,
 * buf (3 chars). Output: 1 when written. Accessors:
 * menu_formatCellValue3(), menu_repaintGeneric().
 */
static uint8_t menu_learnName(const menu_cell_t *cell, char *buf)
{
    uint16_t want = midiLearn_displayTarget();
    uint16_t id;

    if (want == MIDI_TARGET_OFF || !menu_cellMidiTarget(cell, &id) ||
        id != want)
        return 0u;
    memcpy(buf, midiLearn_showingFull() ? "FUL" : "LRN", 3);
    return 1u;
}

/* MidiLearn: state changed; repaint through the coalesced path. */
void menu_learnDisplayChanged(void)
{
    menu_knobs_dirty = 1u;
}

/*
 * Names for the MIDI static cells (S083; follow-up 2026-10-22).
 *
 * What: MIDI page `ch` (G): 0 -> `off`, else the generic number. Track `ch`
 * (menu order): 0 `off`, 1 `glb`, 2..17 -> channel 1..16. Track `nte`
 * (menu order): 0 `off`, 1 `on` (the default, was `def`), 2..128 -> the
 * name of note 1..127. Returns 1 when it wrote buf (3 chars), else 0 and
 * the generic formatter runs. Why: these lists are static-param special
 * cases of DTYPE_1B16/DTYPE_NOTE_NAME (dtype space full). Inputs: cell,
 * menu-order value. Accessors: menu_formatCellValue3(), menu_repaintGeneric().
 */
static uint8_t menu_getMidiStaticName(const menu_cell_t *cell, uint16_t value,
                                      char *buf)
{
    if (!cell || cell->kind != MENU_CELL_STATIC)
        return 0u;
    switch (cell->static_param) {
    case PAR_MIDI_CHAN_GLOBAL:
    case PAR_MIDI_CHAN_OMNI:      /* S104 P1: omn shows `off` for 0, as G */
        if (value != 0u)
            return 0u;
        memcpy(buf, menuText_off, 3);
        return 1u;
    case PAR_TRACK_MIDI_CHAN:
        if (value == 0u)
            memcpy(buf, menuText_off, 3);
        else if (value == 1u)
            memcpy(buf, menuText_glb, 3);
        else
            numtostrpu(buf, (uint8_t)(value - 1u), ' ');
        return 1u;
    case PAR_TRACK_MIDI_NOTE:
        if (value == 0u)
            memcpy(buf, menuText_off, 3);
        else if (value == 1u)
            memcpy(buf, menuText_on, 3);
        else
            setNoteName((uint8_t)(value - 1u), buf);
        return 1u;
    default:
        return 0u;
    }
}

/*
 * Track MIDI settings: stored value <-> menu order (S083 follow-up,
 * 2026-10-22).
 *
 * What: the Scene stores track `ch` as 0 glb, 1..16, 17 off
 * (MIDI_TRACK_CHANNEL_OFF) and track `nte` as 0 on, 1..127, 128 off
 * (MIDI_TRACK_NOTE_OFF), so the defaults (glb, on) stay 0. The menu lists
 * them as off, glb/on, values ("off below glb/on"), so menu value =
 * stored + 1 with `off` at 0. Inputs/outputs: one byte each way.
 * Accessors: menu_getParameterDisplayValue() (stored -> menu),
 * menu_parseGlobalParam() (menu -> stored).
 */
static uint8_t menu_trackMidiChanToMenu(uint8_t stored)
{
    return (stored >= MIDI_TRACK_CHANNEL_OFF) ? 0u : (uint8_t)(stored + 1u);
}

static uint8_t menu_trackMidiChanFromMenu(uint8_t menuValue)
{
    if (menuValue == 0u)
        return MIDI_TRACK_CHANNEL_OFF;
    return (uint8_t)((menuValue > 17u) ? 16u : menuValue - 1u);
}

static uint8_t menu_trackMidiNoteToMenu(uint8_t stored)
{
    return (stored >= MIDI_TRACK_NOTE_OFF) ? 0u : (uint8_t)(stored + 1u);
}

static uint8_t menu_trackMidiNoteFromMenu(uint8_t menuValue)
{
    if (menuValue == 0u)
        return MIDI_TRACK_NOTE_OFF;
    return (uint8_t)((menuValue > 128u) ? 127u : menuValue - 1u);
}

static void menu_formatCellValue3(const menu_cell_t *cell, char *valueAsText)
{
    uint8_t dtype = (uint8_t)(menu_cellDtype(cell) & 0x0f);
    uint16_t raw = menu_cellDisplayValue(cell);
    uint8_t value = (raw > 255u) ? 255u : (uint8_t)raw;

    /* S083: LRN / FUL take precedence over every formatted value. */
    if (menu_learnName(cell, valueAsText))
        return;

    /* Effect page cells are owned by menuEffects.c (Session 072 step 7). */
    if (cell && cell->kind == MENU_CELL_EFFECT &&
        menuEffects_formatValue3(&cell->fx, valueAsText))
        return;

    /*
     * S095 P2: a cell with no effect in its slot's current mode shows "---"
     * (instrumentManager_cellInactive(): a Colloid's pos/psp under typ wav,
     * spr/mot in fmd ser). The value is still edited and stored; it takes
     * effect when the mode changes.
     */
    if (cell && cell->kind == MENU_CELL_INSTRUMENT &&
        instrumentManager_cellInactive(cell->slot, cell->descriptor)) {
        memcpy(valueAsText, menuText_dash, 3);
        return;
    }

    /* S101 P3: the Spc spread and feedback texts. */
    if (menu_formatSpaceValue3(menu_cellSpaceRole(cell), value, valueAsText))
        return;

    /* Per-track play mode shows its 0..5 name (S078 §4.1). */
    if (cell && cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_TRACK_PLAY_MODE) {
        menu_getPlayModeName(value, valueAsText);
        return;
    }
    /* Step condition/roll/rhythm show their label lists (S079). */
    if (cell && cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_STEP_CONDITION) {
        menu_getConditionName(value, valueAsText);
        return;
    }
    if (cell && cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_STEP_ROLL) {
        menu_getRollRateName(value, valueAsText);
        return;
    }
    if (cell && cell->kind == MENU_CELL_STATIC &&
        menu_paramIsRollRhythm(cell->static_param)) {
        menu_getRollRhythmName(value, valueAsText);
        return;
    }

    /* S080 E6/F10: overlay trigger/note and scene-global names. */
    if (menu_getS080StaticName(cell, value, valueAsText))
        return;

    /* S083: MIDI page `ch` off; track `ch` off/glb/1..16 and track `nte`
    ** off/on/note names (menu order, follow-up 2026-10-22). */
    if (menu_getMidiStaticName(cell, value, valueAsText))
        return;

    /*
     * Format one cell value for the compact four-column view. Instrument cells
     * share the same dtype vocabulary as static cells, but target cells may
     * store 16-bit canonical descriptor IDs. Those IDs display as off when the
     * invalid sentinel is stored; a later target-picker patch can replace the
     * numeric fallback with descriptor-name rendering.
     */
    if (dtype == DTYPE_TARGET_SELECTION_LFO && cell &&
        cell->kind == MENU_CELL_INSTRUMENT) {
        raw = menu_lfoTargetDisplayValue(cell, raw);
        value = (raw > 255u) ? 255u : (uint8_t)raw;
    } else if (dtype == DTYPE_TARGET_SELECTION_VELO && cell &&
               cell->kind == MENU_CELL_INSTRUMENT) {
        raw = menu_velocityTargetDisplayValue(cell, raw);
        value = (raw > 255u) ? 255u : (uint8_t)raw;
    } else if (dtype == DTYPE_VOICE_LFO && menu_cellIsLfoTargetVoice(cell)) {
        if (raw < INSTRUMENT_TARGET_VOICE_FIRST)
            raw = INSTRUMENT_TARGET_VOICE_FIRST;
        else if (raw > INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST)
            raw = INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST;
        value = (uint8_t)raw;
    }

    if (raw == INSTRUMENT_PARAM_INVALID &&
        (dtype == DTYPE_TARGET_SELECTION_VELO ||
         dtype == DTYPE_TARGET_SELECTION_LFO ||
         dtype == DTYPE_AUTOM_TARGET)) {
        memcpy(valueAsText, menuText_off, 3);
        return;
    }
    if (cell && cell->kind == MENU_CELL_SCENE_SETTING &&
        cell->scene_setting == MENU_SCENE_SETTING_FADER_SETTING) {
        menu_sceneSettingFaderName(value, valueAsText);
        return;
    }
    /* S074 custom compact text: cmp off/St1/St2 and csc off/1..6. */
    if (cell && cell->kind == MENU_CELL_STATIC &&
        menu_busCompValueText(cell->static_param, value, valueAsText))
        return;
    if (menu_formatDtype3(menu_cellDtype(cell), value, valueAsText))
        return;

    switch (dtype) {
    case DTYPE_TARGET_SELECTION_VELO:
    case DTYPE_TARGET_SELECTION_LFO:
        if (cell->kind == MENU_CELL_INSTRUMENT) {
            menu_formatInstrumentTargetShort(raw, valueAsText);
            /* S096 P1 SD3: a Tetrakt velocity group names all four layers:
             * tn* for tnA (plan §4.2). LFO targets keep their layer letter. */
            if (dtype == DTYPE_TARGET_SELECTION_VELO &&
                instrumentManager_targetIsVelocityGroup(raw))
                valueAsText[2] = '*';
        } else
            menu_displayModTargetShort(value, valueAsText);
        break;
    case DTYPE_AUTOM_TARGET:
        /*
         * Do not revive the legacy voice-prefixed compact target text
         * ("1wa", "1co", ...). Step-automation targeting is scheduled for a
         * Phase 4 display rewrite, and current target browsers should show the
         * plain target short name only.
         */
        menu_displayModTargetShort(value, valueAsText);
        break;
    case DTYPE_ON_OFF:              /* untagged: tagged lists are above */
        if (value == 1u) memcpy(valueAsText, menuText_on, 3);
        else             memcpy(valueAsText, menuText_off, 3);
        break;
    case DTYPE_MENU:
        menu_formatMenuCell3(cell, value, valueAsText);
        break;
    case DTYPE_0b1:
        numtostrpu(valueAsText, (uint8_t)(value + 1u), ' ');
        break;
    default:
    case DTYPE_0B127:
    case DTYPE_0B255:
    case DTYPE_1B16:
    case DTYPE_0B15:
    case DTYPE_VOICE_LFO:
        if (menu_cellIsLfoTargetVoice(cell) &&
            value == INSTRUMENT_TARGET_VOICE_SCENE) {
            memcpy(valueAsText, "scn", 3);
        } else if (menu_cellIsLfoTargetVoice(cell) &&
                   value == INSTRUMENT_TARGET_VOICE_EFFECT) {
            /* Effect parameter namespace (Session 072 step 9). */
            memcpy(valueAsText, "fx ", 3);
        } else {
            numtostrpu(valueAsText, value, ' ');
        }
        break;
    }
}

static void menu_clampCellValue(const menu_cell_t *cell, uint16_t *value)
{
    uint8_t dtype;
    if (!cell || !value)
        return;

    /* Per-track play mode clamps to the six stored modes (S078 §4.1). */
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_TRACK_PLAY_MODE) {
        if (*value > (uint16_t)(trackPlayModeNames[0][0] - 1u))
            *value = (uint16_t)(trackPlayModeNames[0][0] - 1u);
        return;
    }
    /*
     * S080 E6/F10: BAR overlay and scene-global domains.
     *
     * What: clamp the overlay trigger type to 0..14 (S084 P3: 6 non-roll types
     * + 9 step-roll rates), the overlay note to 0..127
     * (0 = def), scd to 0..9, qcd to 0..17 (S080 P2 longer queue list), qac
     * to 0..8 (Defect 15), chain conditions to
     * 0..78 and chain next-scene values to 0..43 (Phase G). Why: all DTYPE_MENU
     * ids are used, so these domains are applied here as static-param special
     * cases. Inputs: resolved static cell and value. Output: clamped value.
     * Affiliates: perfBtnTypeNames/sceneChangeDivNames/sceneQueueDivNames/
     * sceneQueueActionNames/chainConditionNames/chainNextNames (MenuText.h).
     */
    if (cell->kind == MENU_CELL_STATIC) {
        switch (cell->static_param) {
        /*
         * S083: MIDI channel and note cells (plan 3.10; follow-up
         * 2026-10-22).
         *
         * What: G (`ch` on the MIDI page) is 0..16 (0 = `off`). The track
         * cells use the menu order off, glb/on, values: track `ch` 0..17
         * (0 off, 1 glb, 2..17 = channel 1..16) and track `nte` 0..128
         * (0 off, 1 on, 2..128 = note 1..127). Why: DTYPE_1B16 and
         * DTYPE_NOTE_NAME cannot express these lists and the dtype space is
         * full, so they are static-param special cases (the run-mode
         * precedent). Affiliates: menu_getMidiStaticName(),
         * menu_trackMidiChanToMenu() and the other conversions.
         */
        case PAR_MIDI_CHAN_GLOBAL:
        case PAR_MIDI_CHAN_OMNI:  /* S104 P1: 0 off, 1..16 */
            if (*value > 16u) *value = 16u;
            return;
        case PAR_TRACK_MIDI_CHAN:
            if (*value > 17u) *value = 17u;
            return;
        case PAR_TRACK_MIDI_NOTE:
            if (*value > 128u) *value = 128u;
            return;
        case PAR_PERF_BTN_LT:
        case PAR_PERF_BTN_RT:
            if (*value > 14u) *value = 14u;
            return;
        case PAR_PERF_NOTE_LT:
        case PAR_PERF_NOTE_RT:
            if (*value > 127u) *value = 127u;
            return;
        case PAR_AUTOM_TRACK:
            /* rtk is 0..6 (shown 1..7) (S081 §11, B-5c). */
            if (*value > 6u) *value = 6u;
            return;
        case PAR_SCENE_CHANGE_DIV:
            if (*value > 9u) *value = 9u;
            return;
        case PAR_SCENE_QUEUE_DIV:
            /*
             * S080 P2: qcd has its own 18-entry list (ins .. 16b, ens, enl),
             * 0..17; see sceneQueueDivNames (MenuText.h) and
             * seq_queueChangeDivUnits() (sequencer.c).
             */
            if (*value > 17u) *value = 17u;
            return;
        case PAR_SCENE_QUEUE_ACTION:
            /* S080 P2 Defect 15: nine queue actions, 0..8. */
            if (*value > 8u) *value = 8u;
            return;
        case PAR_CHAIN_COND1:
        case PAR_CHAIN_COND2:
            /* S080 G: 79 chain conditions, 0..78. */
            if (*value > SCENE_CHAIN_CONDITION_MAX)
                *value = SCENE_CHAIN_CONDITION_MAX;
            return;
        case PAR_CHAIN_NEXT1:
        case PAR_CHAIN_NEXT2:
            /* S080 G: 44 next-scene values, 0..43. */
            if (*value > SCENE_CHAIN_NEXT_MAX)
                *value = SCENE_CHAIN_NEXT_MAX;
            return;
        case PAR_GEN_FIELD0: case PAR_GEN_FIELD1: case PAR_GEN_FIELD2:
        case PAR_GEN_FIELD3: case PAR_GEN_FIELD4: case PAR_GEN_FIELD5:
        case PAR_GEN_FIELD6:
            /*
             * S106 P8 (SD-4): a generator field clamps to its own count
             * (menu_genFieldMax()), not the tagged DTYPE_0B127's 127. Why:
             * the held-step edit keeps its working value in
             * va_workingValue[]; past the field's range a turn back would
             * need many detents. The ordinary commit already clamps
             * (gen_fieldMergeLane()); this makes the edit agree.
             */
            if (*value > menu_genFieldMax(cell->static_param))
                *value = menu_genFieldMax(cell->static_param);
            return;
        case PAR_GEN_AUX: {
            /* S106 P9: the aux field clamps to its own count, as a field. */
            const gen_field_desc_t *af = gen_auxDesc(menu_getViewedPattern(),
                                                     menu_getActiveVoice());
            const uint8_t amax = af ? (uint8_t)(af->count - 1u) : 0u;

            if (*value > amax)
                *value = amax;
        }
            return;
        default:
            break;
        }
    }
    /*
     * Step-special domains (S079; S080 widens condition; S104 P1 adds !1-):
     * condition 0..41, roll rate 0..8,
     * micro-timing 0..99, roll fill 0..100, rhythm snapped to its ordered list
     * (S079 P2). Applied here because the DTYPE_* nibble space is full.
     */
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_STEP_CONDITION) {
        if (*value > 41u)
            *value = 41u;
        return;
    }
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_STEP_ROLL) {
        /*
         * STEP rlt clamp (S081 §5.4; S106 P4).
         * What: 0 off, 1..9 the roll rates, 10..13 sus / leg / s-l / rel
         * (SEQ_ROLL_VALUE_MAX, sequencer.h). Inputs: value from the encoder
         * or a pot. Outputs: clamped to 0..13. Affiliates: seq_rollPpq table,
         * stepRollRateNames, SEQ_ROLL_* classes.
         */
        if (*value > SEQ_ROLL_VALUE_MAX)
            *value = SEQ_ROLL_VALUE_MAX;
        return;
    }
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_STEP_TIMING) {
        if (*value > 99u)
            *value = 99u;
        return;
    }
    if (cell->kind == MENU_CELL_STATIC &&
        cell->static_param == PAR_STEP_FILL) {
        if (*value > 100u)
            *value = 100u;
        return;
    }
    if (cell->kind == MENU_CELL_STATIC &&
        menu_paramIsRollRhythm(cell->static_param)) {
        /* Snap any unlisted byte to a list entry (off by default, S079 P2). */
        *value = menu_rollRhythmStep(*value, 0);
        return;
    }

    /* Effect page cells are owned by menuEffects.c (Session 072 step 7). */
    if (cell->kind == MENU_CELL_EFFECT) {
        menuEffects_clampValue(&cell->fx, value);
        return;
    }

    if (cell->kind == MENU_CELL_SCENE_SETTING) {
        /*
         * Clamp Scene-setting cells before generic dtype handling.
         *
         * audio_out uses the six-entry mixer route menu, FX send uses 0..127,
         * fader mode uses 0..SCENE_FADER_SETTING_MAX (pre/pst/fx/xfd, S074),
         * and Voice Morph uses its full 0..255 domain.
         */
        if (cell->scene_setting == MENU_SCENE_SETTING_AUDIO_OUT) {
            if (*value > 5u)
                *value = 5u;
        } else if (cell->scene_setting == MENU_SCENE_SETTING_FADER_SETTING) {
            if (*value > SCENE_FADER_SETTING_MAX)
                *value = SCENE_FADER_SETTING_MAX;
        } else if (cell->scene_setting == MENU_SCENE_SETTING_VOICE_MORPH) {
            if (*value > 255u)
                *value = 255u;
        } else if (*value > 127u) {
            *value = 127u;
        }
        return;
    }

    /*
     * S074 bus compressor domains are narrower than the generic 0..127 dtype:
     * cmp is 0..2 and csc is 0..6, both defined by SceneData's clamp table.
     */
    if (cell->kind == MENU_CELL_STATIC &&
        menu_paramIsBusComp(cell->static_param)) {
        const uint8_t max = scene_busCompClamp(
            (uint8_t)(cell->static_param - PAR_BUS_COMP_MODE), 255u);
        if (*value > max)
            *value = max;
        return;
    }

    dtype = (uint8_t)(menu_cellDtype(cell) & 0x0f);
    switch (dtype) {
    case DTYPE_AUTOM_TARGET: {
        uint8_t nmt = getNumModTargets();
        if (*value >= nmt)
            *value = (nmt > 0u) ? (uint16_t)(nmt - 1u) : 0u;
        break; }
    case DTYPE_TARGET_SELECTION_VELO:
    case DTYPE_TARGET_SELECTION_LFO:
        if (cell && cell->kind == MENU_CELL_INSTRUMENT) {
            /*
             * Instrument target selector cells retain byte tokens.
             *
             * Display helpers may temporarily expand those tokens to canonical
             * IDs, but commits to SceneData must stay in the compact storage
             * domain. Stale generic edits normalize to byte off rather than
             * leaking a display/runtime ID back into the parameter image.
             */
            if (*value > 255u)
                *value = INSTRUMENT_TARGET_TOKEN_OFF;
            break;
        }
        if (*value == INSTRUMENT_PARAM_INVALID)
            break;
        if (*value >= INSTRUMENT_VOICE_ID_COUNT &&
            !sceneModTarget_isSceneTarget(*value))
            *value = INSTRUMENT_PARAM_INVALID;
        break;
    case DTYPE_0B255:
        if (*value > 255u) *value = 255u;
        break;
    case DTYPE_1B16:
        if (*value < 1u) *value = 1u;
        else if (*value > 16u) *value = 16u;
        break;
    case DTYPE_1B128:
        if (*value < 1u) *value = 1u;
        else if (*value > 128u) *value = 128u;
        break;
    case DTYPE_0B15:
        if (*value > 15u) *value = 15u;
        break;
    case DTYPE_MIX_FM:
        /*
         * S085 P1: osc2 mod mode 0..3. Menu edits and MIDI writes both pass
         * here (MIDI_SPEC.md §5.5), so CC/NRPN 3..127 select rng.
         */
        if (*value > (uint16_t)(mixFmNames[0][0] - 1u))
            *value = (uint16_t)(mixFmNames[0][0] - 1u);
        break;
    case DTYPE_ON_OFF:
        /*
         * S088 P0 §2.1 D12: tagged on/off sub-type clamp.
         *
         * What:       with a non-zero high nibble, clamp to 0..count-1 from
         *             the tag's name table (menu_onoffTagNames(): run modes
         *             or voice chains). With a zero
         *             nibble, clamp to 0..1 exactly as before.
         * Why:        MIDI CC/NRPN writes can carry 0..127; the clamp keeps
         *             the stored run mode inside rst..itp.
         * Inputs:     the cell's dtype byte, *value.
         * Outputs:    *value clamped in place.
         * Affiliates: menu_onoffTagNames(); ONOFF_TAG_* (MenuText.h).
         */
        if ((uint8_t)(menu_cellDtype(cell) >> 4) != 0u) {
            /* S089 P2: the count follows the tag (run mode or voice chain). */
            const char (*names)[4] = menu_onoffTagNames(
                (uint8_t)(menu_cellDtype(cell) >> 4));
            const uint8_t n = (uint8_t)names[0][0];
            if (*value >= n) *value = (uint16_t)(n - 1u);
        } else if (*value > 1u) {
            *value = 1u;
        }
        break;
    case DTYPE_0b1:
        if (*value > 1u) *value = 1u;
        break;
    case DTYPE_LFO_POLARITY: {
        uint8_t n = (uint8_t)lfoPolarityNames[0][0];
        if (n == 0u)
            *value = 0u;
        else if (*value >= n)
            *value = (uint16_t)(n - 1u);
        break; }
    case DTYPE_MENU: {
        const uint8_t menuId = (uint8_t)(menu_cellDtype(cell) >> 4);
        uint8_t n = getMaxEntriesForMenu(menuId);

        /* S087 D: a wave cell's count follows osc1's type or the modulator
         * list (P0 §4.3, §12.4). */
        if (menuId == MENU_WAVEFORM &&
            cell && cell->kind == MENU_CELL_INSTRUMENT && cell->descriptor)
            n = instrumentManager_waveCellCount(cell->slot, cell->descriptor);
        /* S089 P2: a WFd wav cell holds a fold type (0..VOICE_FOLD_COUNT-1). */
        if (menu_cellIsFoldWave(cell))
            n = (uint8_t)VOICE_FOLD_COUNT;
        /* S101 P3: an Spc wav cell is the spread, 0..127. */
        if (menu_cellSpaceRole(cell) == MENU_SPC_SPREAD)
            n = 128u;
        if (n == 0u)
            *value = 0u;
        else if (*value >= n)
            *value = (uint16_t)(n - 1u);
        break; }
    default:
    case DTYPE_0B127:
    case DTYPE_PM63:
    case DTYPE_NOTE_NAME:
    case DTYPE_VOICE_LFO:
        if (*value > 127u) *value = 127u;
        break;
    }
    if (menu_cellIsLfoTargetVoice(cell)) {
        if (*value < INSTRUMENT_TARGET_VOICE_FIRST)
            *value = INSTRUMENT_TARGET_VOICE_FIRST;
        else if (*value > INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST)
            *value = INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST;
    }
}

static uint8_t menu_isLoadSaveSelectionCurrent(void)
{
    uint8_t what = preset_getRequestType();

    if (what >= NUM_SAVE_TYPES)
        return 0;
    if (what >= SAVE_TYPE_GLO)
        return (uint8_t)(what == menu_saveOptions.what);
    return (uint8_t)(what == menu_saveOptions.what &&
                     preset_getRequestSlot() == menu_currentPresetNr[what]);
}

static uint8_t menu_currentSaveWouldOverwrite(void)
{
    /*
     * Compute persistent overwrite display from product identity.
     *
     * What: Returns nonzero whenever the pending Save action targets an
     * existing product object. For numbered saves, the slot number is the
     * identity. For root Instrument Save, the target filename plus type
     * extension is matched case-insensitively inside Instrument/.
     *
     * Why: `OW` warns about replacement, not about whether the edited text
     * differs from the old display name. A save to an occupied slot overwrites
     * even when the name is unchanged, and a case-only Instrument filename
     * match overwrites on FAT.
     *
     * Inputs: active Save submode, target slot, nested Instrument source type,
     * and the edited root Instrument stem. Output: nonzero for the `OW` LCD
     * affordance; no filesystem or menu state is mutated.
     *
     * Affiliates/clients: menu_repaintLoadSavePage(), filesystem slot caches,
     * filesystem_instrumentTargetExists(), Save OK click handlers.
     */
    if (menu_activePage != SAVE_PAGE)
        return 0u;
    if (menu_instrumentLoadActive && menu_instrumentSaveMode) {
        const kit_instrument_slot_t *slot =
            scene_instrumentSlotConst(menu_instrumentLoadScene,
                                      menu_instrumentLoadSlot);
        instrument_type_t type = slot ? slot->type : menu_instrumentLoadType;
        /*
         * Use the live source slot type for root Instrument overwrite.
         *
         * What: Derives the extension/type identity from SceneData at repaint
         * time, falling back to Menu's cached type only if the source slot is
         * unavailable.
         *
         * Why: the save request itself revalidates the live source slot before
         * writing. The `OW` indicator should match that accepted request target
         * if a resident instrument type changed after entering nested Save.
         *
         * Inputs: selected source Scene/voice and editable Instrument stem.
         * Outputs: nonzero when `stem.ext` already exists in the typed root
         * Instrument cache under case-insensitive comparison.
         *
         * Affiliates/clients: menu_instrumentSaveRequestSelection(),
         * filesystem_requestSaveInstrument(), filesystem_instrumentTargetExists().
         */
        return filesystem_instrumentTargetExists(type,
                                                 menu_instrumentSaveName);
    }
    if (menu_saveOptions.what == SAVE_TYPE_KIT ||
        menu_saveOptions.what == SAVE_TYPE_KIT_MORPH) {
        return filesystem_kitSlotExists(
            menu_currentPresetNr[menu_saveOptions.what]);
    }
    if (menu_saveOptions.what == SAVE_TYPE_SCENE) {
        /*
         * Scene Save replaces the numbered root Scene directory for the target
         * slot. Inputs: the direct 000..999 Scene slot currently shown on the
         * Save page. Output: nonzero makes the confirmation label `OW` instead
         * of `ok`, matching the actual recursive replacement that Scene Save
         * performs before writing sceneset.scg and its child directories.
         */
        return filesystem_sceneSlotExists(
            menu_currentPresetNr[SAVE_TYPE_SCENE]);
    }
    if (menu_saveOptions.what == SAVE_TYPE_BANK) {
        /*
         * Bank Save replaces/updates one root Bank slot.
         *
         * Inputs: direct root Bank slot 000..999. Output: nonzero selects the
         * `OW` confirmation label. Bank-local child Scenes are not queried here;
         * overwrite identity at this menu level is the root Bank directory.
         */
        return filesystem_bankSlotExists(
            menu_currentPresetNr[SAVE_TYPE_BANK]);
    }
    if (menu_saveOptions.what == SAVE_TYPE_PATTERN) {
        /* Pattern Save replaces one numbered `/Pattern/` file.  Inputs: the
         * selected 000..999 Pattern slot. Output: the same `OW` affordance
         * used by the other numbered libraries, without treating the active
         * Scene's child filename as the root-library identity. */
        return filesystem_patternSlotExists(
            menu_currentPresetNr[SAVE_TYPE_PATTERN]);
    }
    return 0u;
}

static uint8_t menu_loadSaveTypeIsRestored(uint8_t what)
{
    /*
     * Gate the promoted Load/Save type list in one place.
     *
     * File/Dir/sDir diagnostics were retired with their 6,240-byte filesystem
     * lists. Neither DEV_MODE_DIAGNOSTIC nor DEV_MODE_LOGGING re-exposes a menu
     * type whose retired compatibility API deliberately starts no operation.
     * Inputs are musical SAVE_TYPE values, output is whether the encoder may
     * reach that type; affiliates are the explicit arrays below.
     */
    if (menu_activePage == SAVE_PAGE &&
        (what == SAVE_TYPE_KIT ||
         what == SAVE_TYPE_KIT_MORPH ||
         what == SAVE_TYPE_SCENE ||
         what == SAVE_TYPE_BANK ||
         what == SAVE_TYPE_PATTERN))
        return 1u;
    if (menu_activePage == LOAD_PAGE) {
        return (uint8_t)(what == SAVE_TYPE_KIT ||
                         what == SAVE_TYPE_KIT_MORPH ||
                         what == SAVE_TYPE_SCENE ||
                         what == SAVE_TYPE_BANK ||
                         what == SAVE_TYPE_PATTERN);
    }
    return 0u;
}

/*
 * Encoder and pot-1 type cycling (pot 1 is an encoder turn on the type row
 * since S104 P1) use explicit lists instead of enum order.
 *
 * The enum still contains legacy/future save types so lower layers compile,
 * but UI reachability is the promotion gate. Adding a type to these arrays is
 * therefore a deliberate hardware-tested operation, not a side effect of
 * where a SAVE_TYPE_* value sits numerically.
 */
static const uint8_t menu_loadSaveLoadTypes[] = {
    SAVE_TYPE_KIT,
    SAVE_TYPE_KIT_MORPH,
    SAVE_TYPE_SCENE,
    SAVE_TYPE_BANK,
    SAVE_TYPE_PATTERN,
    /* Load-only modal install of /samples then /loops (S073: missing from
     * this list since it was introduced). Save has no Samples action. */
    SAVE_TYPE_SAMPLES
};

static const uint8_t menu_loadSaveSaveTypes[] = {
    SAVE_TYPE_KIT,
    SAVE_TYPE_KIT_MORPH,
    SAVE_TYPE_SCENE,
    SAVE_TYPE_BANK,
    SAVE_TYPE_PATTERN
};

static uint8_t menu_nextRestoredLoadSaveType(uint8_t current, int8_t inc)
{
    const uint8_t *restored_types =
        (menu_activePage == LOAD_PAGE) ? menu_loadSaveLoadTypes
                                       : menu_loadSaveSaveTypes;
    uint8_t count = (menu_activePage == LOAD_PAGE)
        ? (uint8_t)(sizeof(menu_loadSaveLoadTypes) /
                    sizeof(menu_loadSaveLoadTypes[0]))
        : (uint8_t)(sizeof(menu_loadSaveSaveTypes) /
                    sizeof(menu_loadSaveSaveTypes[0]));
    uint8_t index = 0u;
    uint8_t i;

    /*
     * Step through only the currently validated Load/Save entries.
     *
     * Inputs: current SAVE_TYPE_* and signed encoder direction. Output: the
     * next reachable type with wraparound. Keeping this as a small whitelist
     * prevents stale compiled branches from becoming panel-reachable just
     * because enum order happens to place them near Kit.
     */
    for (i = 0u; i < count; i++) {
        if (restored_types[i] == current) {
            index = i;
            break;
        }
    }
    if (inc < 0)
        index = (uint8_t)((index + count - 1u) % count);
    else if (inc > 0)
        index = (uint8_t)((index + 1u) % count);
    return restored_types[index];
}

static uint8_t menu_testObjectCount(uint8_t what)
{
    /*
     * Return the cached root browser count for the temporary File/Dir menus.
     *
     * Menu owns only the selected index in menu_currentPresetNr[]; filesystem
     * owns the immutable exact-case names discovered by asyncfatfs.
     */
    return (what == SAVE_TYPE_DIR) ? filesystem_testDirCount()
                                   : filesystem_testFileCount();
}

static const char *menu_testObjectName(uint8_t what, uint8_t index)
{
    return (what == SAVE_TYPE_DIR) ? filesystem_testDirName(index)
                                   : filesystem_testFileName(index);
}

static const char *menu_currentTestName(void)
{
    /*
     * Select the exact display component used by the current test operation.
     *
     * Load pages read from the filesystem scan cache; Save pages use the
     * bounded editor buffer. The storage request copies the returned text again
     * before it starts, so later encoder movement cannot retarget an in-flight
     * async operation.
     */
    if (menu_activePage == LOAD_PAGE) {
        uint8_t what = menu_saveOptions.what;
        uint8_t count = menu_testObjectCount(what);
        uint16_t index = menu_currentPresetNr[what];
        if (count == 0u)
            return "";
        if (index >= count)
            index = (uint16_t)(count - 1u);
        return menu_testObjectName(what, (uint8_t)index);
    }
    return menu_testEditName;
}

static void menu_requestTestScan(uint8_t what)
{
    /*
     * Refresh the root File/Dir test cache for Load pages.
     *
     * This is posted through Preset so completion follows the same poll path as
     * other storage operations. Save pages do not scan before editing because
     * overwrite behavior is intentionally delegated to the exact "w" open.
    */
    uint8_t accepted;

    if (menu_activePage != LOAD_PAGE)
        return;
    accepted = (uint8_t)((what == SAVE_TYPE_FILE && preset_scanTestFiles()) ||
                         (what == SAVE_TYPE_DIR && preset_scanTestDirs()));
    if (accepted) {
        menu_selectionGenerationSnapshot = menu_selectionGeneration;
        menu_storageBusy = 1u;
    } else {
        menu_deferSelectionRequest = 1u;
    }
}

static void menu_showTestResult(void)
{
    /*
     * Draw the two-second result overlay for File/Dir tests.
     *
     * Successful byte results display all four diagnostic bytes exactly once:
     * the top row shows bytes 0 and 1, and the bottom row shows bytes 2 and 3.
     * Directory-child results show the first eight characters of the child
     * directory name. Failed File/Dir test operations show ERR explicitly so
     * storage bugs do not look like an ordinary browser repaint.
     */
    memset(editDisplayBuffer, ' ', 2u * 17u);
    if (menu_testResultError) {
        /*
         * Show File/Dir test failures explicitly.
         *
         * Silent fallback to the browser hides the exact failure mode this
         * temporary storage surface is meant to reveal. A two-second ERR
         * overlay makes failed SFN/LFN opens visible without blocking the main
         * loop.
         */
        memcpy(&editDisplayBuffer[0][6], "ERR", 3u);
        if (menu_testResultName[0] != '\0') {
            for (uint8_t i = 0u; i < 8u; i++) {
                char c = menu_testResultName[i];
                editDisplayBuffer[1][4u + i] = c ? c : ' ';
            }
        } else {
            memcpy(&editDisplayBuffer[1][6], "ERR", 3u);
        }
        return;
    }
    if (menu_testResultKind == FS_TEST_RESULT_DIRECTORY) {
        memcpy(&editDisplayBuffer[0][0], "Dir:", 4u);
        for (uint8_t i = 0u; i < 8u; i++) {
            char c = menu_testResultName[i];
            editDisplayBuffer[0][5u + i] = c ? c : ' ';
        }
        memcpy(&editDisplayBuffer[1][0], "Dir:", 4u);
        for (uint8_t i = 0u; i < 8u; i++) {
            char c = menu_testResultName[i];
            editDisplayBuffer[1][5u + i] = c ? c : ' ';
        }
        return;
    }

    for (uint8_t row = 0u; row < 2u; row++) {
        for (uint8_t i = 0u; i < 2u; i++) {
            static const char hex[] = "0123456789ABCDEF";
            uint8_t col = (uint8_t)(i * 8u);
            uint8_t b = menu_testResultBytes[(row * 2u) + i];
            /*
             * Display all four diagnostic bytes exactly once.
             *
             * This layout fits two 0xNN tokens per 16-cell row and makes
             * byte-order/persistence errors visible. Repeating the top row
             * would hide short reads and duplicated payload generation.
             */
            editDisplayBuffer[row][col + 0u] = '0';
            editDisplayBuffer[row][col + 1u] = 'x';
            editDisplayBuffer[row][col + 2u] = hex[(b >> 4u) & 0x0fu];
            editDisplayBuffer[row][col + 3u] = hex[b & 0x0fu];
        }
    }
}

static uint8_t menu_completedOpIsTest(preset_op_type_t op)
{
    return (uint8_t)(op == PRESET_OP_TEST_SCAN ||
                     op == PRESET_OP_TEST_FILE_LOAD ||
                     op == PRESET_OP_TEST_DIR_LOAD ||
                     op == PRESET_OP_TEST_FILE_SAVE ||
                     op == PRESET_OP_TEST_DIR_SAVE);
}

static void menu_showFilesystemErrorOverlay(void)
{
    const char *code = filesystem_errorCode();

    menu_storageBusy = 0u;
    menu_testResultError = 1u;
    menu_testResultKind = FS_TEST_RESULT_BYTES_READY;
    memset(menu_testResultBytes, 0, sizeof(menu_testResultBytes));
    memset(menu_testResultName, 0, sizeof(menu_testResultName));
    if (code && code[0] != '\0')
        strncpy(menu_testResultName, code, FS_TEST_NAME_MAX);
    else
        strncpy(menu_testResultName, "FsErr", FS_TEST_NAME_MAX);
    /*
     * Return the shared facade to IDLE on every Menu-visible failure.
     *
     * What: acknowledge the terminal FS_STATUS_ERROR (or DONE) that produced
     * this overlay, after the error code has already been copied into the
     * overlay buffer above. filesystem_ack() does not clear
     * filesystem_errorCode() and has no effect when the facade is already IDLE
     * or BUSY, so the displayed code and every other caller are unaffected.
     *
     * Why this is required: this overlay is the common terminal path for
     * essentially every failed Menu filesystem operation, and none of the
     * callers that reach it acknowledged the facade. A single failed
     * name/index read therefore left status parked at FS_STATUS_ERROR
     * permanently. filesystem_tick() admits the AutoSave parameter drain and
     * the AutoSave trace flush *only* while status == FS_STATUS_IDLE, so from
     * that moment on both background sinks were dead for the rest of the
     * session: retained parameter mutations were never drained to `.hcprms`,
     * and every trace record produced afterwards stayed in the RAM ring and
     * never reached `asavetrc.bin`. That is why two separate menu-freeze
     * captures both ended cleanly with an AutoSave completion and contained no
     * record whatsoever of the freeze that followed — the evidence could not
     * be written. Foreground requests were unaffected (filesystem_start()
     * rejects only on BUSY), which is what made this silent.
     *
     * This mirrors the identical acknowledgement already documented in
     * menu_loadCommandFinalIndexComplete() and
     * menu_residentNameScratchFlushComplete(); those two callbacks each fixed
     * this class of strand at one site, while every other failure path still
     * leaked it. Affiliates: filesystem_ack(), filesystem_tick()'s idle-only
     * scheduler gates. See S054_KIT_LOAD_FREEZE_FIX.md.
     */
    filesystem_ack();
    menu_testResultActive = 1u;
    menu_testResultStart = time_sysTick;
    menu_repaintAll();
}

static void menu_loadCommandFinalIndexComplete(void)
{
    uint8_t index_ok = (uint8_t)(filesystem_status() == FS_STATUS_DONE);

    /*
     * Return the shared filesystem facade to IDLE after the terminal index
     * read.
     *
     * What: the terminal Scene/Bank `.hcindex` result is captured first, then
     * acknowledged with filesystem_ack() before any Menu state changes. The
     * acknowledgement converts the facade from FS_STATUS_DONE (or
     * FS_STATUS_ERROR) back to FS_STATUS_IDLE; it does not alter the captured
     * index_ok byte, does not clear filesystem_errorCode(), and has no effect
     * if the facade is already IDLE or BUSY.
     * Why: filesystem_complete() publishes the terminal status before invoking
     * this callback, and this callback deliberately bypasses Preset's
     * acknowledgement helper. Without this call the facade stays DONE
     * indefinitely, and filesystem_tick() admits both the AutoSave trace
     * flush and the AutoSave writer only while status == FS_STATUS_IDLE. The
     * result is the observed failure: every RAM-ring trace record the
     * completed Scene Load produced (R, D, I, L, F, S, W) remains unflushed,
     * and the armed `.hcprms` mutation drain can never start, even after the
     * user leaves the Load page. Both sinks must resume here because this is
     * the last operation the accepted Scene/Bank Load command performs.
     * Inputs: filesystem_status() is still this operation's terminal result
     * when the callback runs; index_ok snapshots it before acknowledgement.
     * Outputs: FS_STATUS_IDLE with current_op already NONE, so the next
     * filesystem_tick() pass can run the trace flush scheduler and, on a
     * later idle pass, arm/admit the AutoSave writer. Menu command teardown,
     * error overlay, and cache handling below are unchanged.
     * Affiliates: filesystem_ack(), filesystem_complete(),
     * filesystem_tick()'s idle-only scheduler gates, and
     * menu_residentNameScratchFlushComplete(), which already performs this
     * acknowledgement for the exit-time HCNAMES transaction.
     */
    filesystem_ack();

    /*
     * Publish the terminal result of a post-DSP browser-cache restoration.
     *
     * Inputs: the read-only Scene or Bank `.hcindex` request posted only after
     * the loaded active Scene finished its shared runtime apply. Output: end
     * `...`, release the input gate, and return to the bracketed type row. On
     * failure the payload and DSP state remain committed, but the unusable
     * cache is cleared and the existing filesystem error overlay is shown.
     *
     * This callback is intentionally separate from
     * menu_libraryIndexLoadComplete(): that entry/browse callback starts a
     * Bank child preview, whereas this callback must terminate the accepted
     * command without posting any new selection work.
     */
    if (!index_ok)
        filesystem_clearNameCache();
    menu_finishLoadSaveCommand();
    if (!index_ok)
        menu_showFilesystemErrorOverlay();
    else
        menu_repaintAll();
}

static uint8_t menu_requestLoadCommandFinalIndexRestore(void)
{
    fs_library_index_kind_t kind;

    /*
     * Defer one root Scene/Bank Load's UI completion to a read-only index load.
     *
     * Inputs: menu_loadSaveCommandActive plus menu_saveOptions.what, both held
     * immutable by menu_storageBusy while the accepted OK command runs.
     * Output: Scene maps to `/Scene/.hcindex`, Bank maps to
     * `/Bank/.hcindex`, and the existing command/busy flags remain set until
     * menu_loadCommandFinalIndexComplete(). Other workflows return zero so
     * their established terminal path remains unchanged. No retained kind or
     * second cache is allocated.
     *
     * The helper runs only after all payload, pattern/menu, and DSP application
     * work is complete. A pure Load therefore reads the unchanged index last;
     * it never enters the Save-only physical directory rebuild chain.
     */
    if (!menu_loadSaveCommandActive || menu_activePage != LOAD_PAGE)
        return 0u;
    if (menu_saveOptions.what == SAVE_TYPE_SCENE)
        kind = FS_LIBRARY_INDEX_SCENE;
    else if (menu_saveOptions.what == SAVE_TYPE_BANK)
        kind = FS_LIBRARY_INDEX_BANK;
    else if (menu_saveOptions.what == SAVE_TYPE_PATTERN)
        kind = FS_LIBRARY_INDEX_PATTERN;
    else
        return 0u;

    menu_storageBusy = 1u;
    if (filesystem_requestReloadLibraryIndex(
            kind, menu_loadCommandFinalIndexComplete)) {
        return 1u;
    }

    /*
     * Rejection here violates the expected idle-filesystem terminal boundary.
     *
     * Input: Preset has already been acknowledged and sound apply has drained.
     * Output: never strand `...`; perform the ordinary command reset, then
     * display the existing generic FsErr overlay. Do not clear cache ownership
     * on rejection because an unexpected concurrent operation may own it. The
     * already-applied audio state is deliberately not rolled back.
     */
    menu_finishLoadSaveCommand();
    menu_showFilesystemErrorOverlay();
    return 1u;
}

/* Request the filesystem action that corresponds to the current Load/Save page
 * selection.
 *
 * Inputs: whether a Load-page Kit number movement should load immediately;
 * selected UI type/slot and the Kit Scene mask are read from Menu state.
 * Outputs: starts a Preset request or records a retry after the one filesystem
 * operation slot becomes free. Clients: menu_handleLoadSaveMenu() and Load
 * page entry. Kit uses preset_loadKitForScenes() because the menu owns Scene
 * selection, while Settings/Samples retain their existing name/modal paths.
 */
static void menu_requestCurrentLoadSaveSelection(uint8_t loadKitOnLoadPage)
{
    uint8_t what = menu_saveOptions.what;
    uint16_t slot = (what < SAVE_TYPE_GLO) ? menu_currentPresetNr[what] : 0u;

    menu_deferSelectionRequest = 0;
    menu_deferSelectionLoadKit = loadKitOnLoadPage;
    /*
     * A new selection disposes the running Bank preview (Bank slot scroll).
     *
     * What: every new Load/Save selection (slot number, type, page) asks a
     * running Bank child preview to stop; its ERROR completion is discarded
     * and the latest selection is served once the facade is free.
     * Why: the user's rule for scrolling a Bank slot is number -> name ->
     * LED preview, each asynchronous and each disposed by the next turn. A
     * preview of a slot already left must never hold up the next one.
     * Inputs: filesystem_scanBankScenesRunning(). Outputs: cancel request.
     * Affiliates: filesystem_cancelScanBankScenes(), menu_requestBankChildPreview().
     */
    filesystem_cancelScanBankScenes();
    if (loadKitOnLoadPage && menu_activePage == LOAD_PAGE &&
        (what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH)) {
        /*
         * Keep Kit number traversal responsive while an older selection owns
         * filesystem/apply work.
         *
         * The encoder has already updated menu_currentPresetNr. If storage is
         * busy, record only one latest-selection retry and leave Preset's
         * immutable request slot/mask untouched; calling Preset here would fail
         * but overwrite the completion coordinates needed by the in-flight
         * deferred exit work. During in-session payload/apply work the Kit
         * index remains resident, so publish the newly selected row even while
         * the older immutable request drains. Only the short entry/exit window
         * where HCNAMES owns the shared cache leaves the name blank.
         */
        if (menu_storageBusy || preset_getStatus() != PRESET_IDLE) {
            if (filesystem_libraryNameCacheLoaded(FS_LIBRARY_INDEX_KIT)) {
                memcpy(preset_currentName,
                       filesystem_kitSlotName(slot), 8u);
            } else {
                memset(preset_currentName, ' ', 8u);
            }
            menu_deferSelectionRequest = 1u;
            menu_deferSelectionLoadKit = 1u;
            menu_repaintAll();
            return;
        }
    }
    if (what == SAVE_TYPE_FILE || what == SAVE_TYPE_DIR) {
        /*
         * Temporary asyncfatfs test entries do not use legacy preset-name
         * readers or numbered Kit/Scene slots. On Load, refresh the root
         * object cache; on Save, the visible name comes from menu_testEditName
         * and no filesystem request is needed until OK is clicked.
         */
        menu_requestTestScan(what);
        return;
    }
    if (what >= SAVE_TYPE_GLO) {
        preset_loadName(0, what);
        return;
    }
    if ((what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH) &&
        !filesystem_libraryNameCacheLoaded(FS_LIBRARY_INDEX_KIT)) {
        menu_requestLibraryIndexLoad(what);
        return;
    }
    /*
     * Scene/Bank/Pattern use their rows only once the index is resident
     * (S090 P3, C2-1).
     *
     * What: the index counts as resident when the cache carries the type's
     * tag and no Menu index read is running; otherwise the index load is
     * (re)requested, which refuses non-destructively while busy and leaves
     * one deferred retry.
     * Why: the tag is set when a read starts, so during the read the rows are
     * partial. Since P3 a number turn can arrive during that read; without
     * this check it would copy a not-yet-read row ("Empty") and, for Bank,
     * post a child preview against the busy facade. The landing read clears
     * the retry it satisfies (menu_libraryIndexLoadComplete(), C1-2).
     * Inputs: what, cache tag, filesystem_browseReadRunning().
     * Affiliates: menu_libraryIndexResident(), menu_requestLibraryIndexLoad().
     */
    {
        fs_library_index_kind_t kind;

        if (menu_loadSaveSlotIndexKind(what, &kind) &&
            !menu_libraryIndexResident(kind)) {
            menu_requestLibraryIndexLoad(what);
            return;
        }
    }
    /*
     * Kit and KitMrp share the same browser slot but have different commit
     * semantics.
     *
     * Normal Kit Load replaces the selected Scene kits. KitMrp stages the same
     * Kit/ directory, then Preset copies staged normal endpoint values into the
     * already-loaded kits' morph endpoints. The display-name refresh path must
     * not call filesystem_requestLoadName() for either entry because new-format
     * Kit directories do not use the legacy flat name reader.
     */
    /*
     * Only Kit/KitMrp suppress automatic Load-page name/payload requests while
     * browsing without OK. Scene and Bank are also explicit-OK loads, but they
     * still need the code below: Scene copies its cached root name to the LCD, and
     * Bank additionally starts a read-only child-Scene preview so the SEQ LEDs are
     * correct immediately when entering Load:[Bank].
     */
    if (menu_activePage == LOAD_PAGE && what < SAVE_TYPE_GLO &&
        !loadKitOnLoadPage &&
        what != SAVE_TYPE_SCENE &&
        what != SAVE_TYPE_BANK &&
        what != SAVE_TYPE_PATTERN) {
        /* Entering Kit/KitMrp Load is browsing, not an implicit payload load.
         * Ensure the seven-name session exists even if `/Kit/.hcindex` happened
         * to remain resident from an earlier browser. Once entry HCNAMES has
         * been captured, publish the selected index row without payload I/O. */
        if (what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH) {
            if (!menu_residentNameScratchValid ||
                menu_residentNameScratchScene != menu_loadSaveSourceScene) {
                menu_requestKitEntryNames();
                return;
            }
            memcpy(preset_currentName, filesystem_kitSlotName(slot), 8u);
            menu_repaintAll();
        } else if (what == SAVE_TYPE_PATTERN) {
            /* Pattern browser entry is explicit-OK, so movement only
             * publishes the selected `/Pattern/.hcindex` row. */
            memcpy(preset_currentName,
                   filesystem_patternSlotName(slot), 8u);
            menu_repaintAll();
        }
        return;
    }
    if (loadKitOnLoadPage && menu_activePage == LOAD_PAGE &&
        (what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH) &&
        !filesystem_kitSlotExists(slot)) {
        /*
         * Empty Kit browser slots are normal UI state, not failed filesystem
         * operations. The Kit/ scan cache already proved there is no numbered
         * directory here, so do not start a load that would report KitL00.
         */
        memcpy(preset_currentName, filesystem_kitSlotName(slot), 8u);
        menu_repaintAll();
        return;
    }
    if (loadKitOnLoadPage && menu_activePage == LOAD_PAGE &&
        what == SAVE_TYPE_KIT) {
        /* `/Kit/.hcindex` is the already-loaded browser/open-key authority at
         * this point. Publish its selected name before Preset starts the much
         * longer payload and runtime-apply chain. No per-load HCNAMES or index
         * restoration is required: the seven resident names remain in Menu
         * scratch and the Kit index remains in the generalized cache. No new
         * display buffer is needed because Load already owns
         * preset_currentName as its eight-cell display field. */
        memcpy(preset_currentName, filesystem_kitSlotName(slot), 8u);
        menu_repaintAll();
        if (preset_loadKitForScenes(slot, menu_kitLoadSceneMask)) {
            /*
             * Keep the encoder responsive while the immutable full-Kit request
             * drains. Number-only turns update the separate desired slot, but
             * never repost or overwrite this request's slot/mask. Its changed
             * Scene names are recorded after commit and serialized at the
             * menu-family checkpoint. Page exit still waits on Preset status.
            */
            menu_selectionGenerationSnapshot = menu_selectionGeneration;
            /* The pre-request repaint already published the coordinate/name. */
        } else {
            menu_deferSelectionRequest = 1;
        }
    } else if (loadKitOnLoadPage && menu_activePage == LOAD_PAGE &&
               what == SAVE_TYPE_KIT_MORPH) {
        /* KitMrp opens the same physical Kit directory, so it uses the same
         * pre-payload `.hcindex` name publication as normal Kit Load. */
        memcpy(preset_currentName, filesystem_kitSlotName(slot), 8u);
        menu_repaintAll();
        if (preset_loadKitMorphForScenes(slot, menu_kitLoadSceneMask)) {
            /* KitMrp uses the same immutable request boundary, while the
             * encoder remains free to choose the latest desired slot. */
            menu_selectionGenerationSnapshot = menu_selectionGeneration;
        } else {
            menu_deferSelectionRequest = 1;
        }
    } else if (what == SAVE_TYPE_SCENE || what == SAVE_TYPE_BANK ||
               what == SAVE_TYPE_PATTERN) {
        /*
         * Scene and Bank folders are explicit-OK operations.
         *
         * Encoder movement updates the displayed root library name only.
         * Unlike Kit Load, it must not start a Scene replacement while the user
         * scrolls across slots. Bank follows the same load rule, but Load:Bank
         * also posts a read-only child scan so the SEQ LEDs represent only
         * Scene folders present inside the highlighted Bank slot.
         */
        if (what == SAVE_TYPE_BANK)
            memcpy(preset_currentName, filesystem_bankSlotName(slot), 8u);
        else if (what == SAVE_TYPE_SCENE)
            memcpy(preset_currentName, filesystem_sceneSlotName(slot), 8u);
        else
            memcpy(preset_currentName, filesystem_patternSlotName(slot), 8u);
        /* Save:[Bank] previews the selected slot for the COPY-held view (B6). */
        if (what == SAVE_TYPE_BANK)
            menu_requestBankChildPreview(slot);
    } else {
        preset_loadName(slot, what);
        if (preset_getStatus() != PRESET_LOAD_IN_PROGRESS)
            menu_deferSelectionRequest = 1;
        else
            menu_selectionGenerationSnapshot = menu_selectionGeneration;
    }
}

/*
 * Publish a ready typed Instrument index to the nested browser (S090 P1).
 *
 * What: clamps the remembered row of the loaded type, mirrors it into the
 * shown row for a pool cursor, releases the input gate and either posts the
 * one coalesced pool selection or repaints.
 * Why: two paths now reach a ready index: a completed `.hcindex` read and
 * the S090 cache hit in menu_requestInstrumentIndexLoad() (a same-type voice
 * change reuses the index already in the browser cache). Both must leave the
 * browser in exactly the same state, so they share this tail.
 * Inputs: menu_instrumentLoadType/Source, menu_saveOptions.state,
 * menu_deferSelectionRequest; the browser cache must hold the loaded type
 * (checked by both callers). Outputs: menu_instrumentLoadShownIndex,
 * menu_storageBusy (cleared, or re-raised by an accepted selection), LCD.
 * Callers: menu_instrumentIndexLoadComplete(), menu_requestInstrumentIndexLoad().
 * Affiliates: menu_instrumentLoadClampIndex(),
 * menu_instrumentLoadRequestSelection(), the deferred dispatcher in
 * menu_pollPresetStatus().
 */
static void menu_instrumentIndexReady(void)
{
    menu_instrumentLoadClampIndex();
    if (menu_instrumentLoadActive &&
        !menu_instrumentSaveMode &&
        menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_POOL) {
        menu_instrumentLoadShownIndex =
            menu_instrumentLoadIndex[menu_instrumentLoadType];
    }
    menu_storageBusy = 0u;
    /*
     * Start only the newest Instrument number after the index is ready.
     *
     * Keeping this beside the index ensures the newest number is paired with
     * its freshly loaded `.hcindex` name before
     * menu_instrumentLoadRequestSelection() posts the payload. That helper
     * clears the defer flag and reasserts storage busy if Preset accepts the
     * coalesced request.
     *
     * S090 P1: the post is limited to a pool cursor on the number row, the
     * same condition the deferred dispatcher in menu_pollPresetStatus() uses.
     * Before S090 a defer could only have been raised here by a Load-number
     * turn (which always leaves that state), so this is unchanged for every
     * earlier path. Type steps are now accepted while an index read runs
     * (S090 item 7), and their refused requests also raise the defer flag
     * while the cursor rests on the type row or on `kit`; posting a pool load
     * then would replace the voice with a row the user never selected. Such a
     * defer is left for the dispatcher, which re-enters
     * menu_requestInstrumentEntryNames() and lands on the cache hit.
     */
    if (menu_deferSelectionRequest &&
        menu_instrumentLoadActive &&
        !menu_instrumentSaveMode &&
        menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_POOL &&
        menu_saveOptions.state == SAVE_STATE_EDIT_PRESET_NR) {
        menu_instrumentLoadRequestSelection();
        if (menu_storageBusy)
            return;
    }
    menu_repaintAll();
}

static void menu_instrumentIndexLoadComplete(void)
{
    /*
     * Complete one typed Instrument index request, including transparent
     * rebuild.
     *
     * What: snapshots the terminal filesystem result before changing Menu
     * state, releases the direct filesystem facade, and publishes the
     * rebuilt/read cache only on success. Failure discards the unusable cache,
     * cancels deferred payload selection, releases Menu input, and opens the
     * existing filesystem error overlay.
     *
     * Why: this callback bypasses Preset's normal acknowledgement owner.
     * Leaving DONE/ERROR parked blocks the idle-only AutoSave and trace
     * schedulers, while the previous unconditional clamp/deferred path could
     * attempt an Instrument load from a partial or empty cache after
     * `.hcindex` failed.
     *
     * S090 P1 (item 7): a type step may now arrive while this read runs. Two
     * outcomes are therefore not the user's current request and are retired
     * quietly instead of being published or reported:
     * - the read was cancelled by that step (filesystem_cancelBrowseRead()),
     *   which ends it ERROR with the cache already cleared;
     * - the read finished DONE before the cancel took effect, but for a type
     *   that is no longer the selected one.
     * Both clear the cache, release input and leave one deferred retry, which
     * the dispatcher in menu_pollPresetStatus() serves for the type on screen.
     *
     * Inputs: the terminal filesystem result (read before filesystem_ack()),
     * the browse-read cancel witness, current nested Load/Save mode, selected
     * voice/type/source, and menu_deferSelectionRequest. Outputs: on
     * success, one safe typed browser and optional coalesced selection; on
     * failure, no payload request and one visible error with the filesystem
     * facade returned to IDLE; on a cancelled or stale read, a silent retry.
     * Affiliates: menu_requestInstrumentIndexLoad(), menu_instrumentIndexReady(),
     * menu_instrumentLoadRequestSelection(), menu_instrumentLoadClampIndex(),
     * filesystem_browseReadWasCancelled(),
     * filesystem_instrumentNameCacheLoaded().
     */
    uint8_t index_ok = (uint8_t)(filesystem_status() == FS_STATUS_DONE);
    /* Read the cancel witness while the terminal status is still visible:
     * filesystem_ack() below returns the facade to IDLE. */
    uint8_t cancelled = filesystem_browseReadWasCancelled();

    filesystem_ack();
    menu_traceInstrumentEntry(
        AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_INDEX_COMPLETE,
        (uint8_t)!index_ok);
    if (menu_pendingPageSwitch != MENU_PENDING_PAGE_NONE) {
        filesystem_clearNameCache();
        menu_deferSelectionRequest = 0u;
        menu_storageBusy = 0u;
        return;
    }
    /*
     * A read cancelled by a later type step is not a failure (S090 item 7).
     *
     * Its own cancel path already cleared the cache; the type step that
     * cancelled it left the newer request deferred. Release input and keep
     * one retry armed; no overlay. menu_pendingPageSwitch above still wins.
     */
    if (cancelled) {
        filesystem_clearNameCache();
        menu_storageBusy = 0u;
        menu_deferSelectionRequest = 1u;
        return;
    }
    if (!index_ok) {
        filesystem_clearNameCache();
        menu_deferSelectionRequest = 0u;
        menu_storageBusy = 0u;
        menu_showFilesystemErrorOverlay();
        return;
    }
    /*
     * A completed read for a type the user has already stepped away from
     * (S090 item 7).
     *
     * The step's own cache clear may also have emptied it mid-read. Either
     * way the cache does not hold the selected type, so it is discarded and
     * the selected type is retried; publishing it would pair the shown type
     * with another type's names.
     */
    if (!filesystem_instrumentNameCacheLoaded(menu_instrumentLoadType)) {
        filesystem_clearNameCache();
        menu_storageBusy = 0u;
        menu_deferSelectionRequest = 1u;
        return;
    }
    menu_instrumentIndexReady();
}

static void menu_traceInstrumentEntry(uint8_t phase, uint8_t failed)
{
    uint8_t flags = phase;
    uint32_t value;

    /*
     * Publish one diagnostic-only milestone for the nested Instrument entry
     * chain. Inputs: the phase's request/callback result and Menu's current
     * Scene/slot/type coordinate. Output: one existing eight-byte RAM trace
     * record; no filesystem request, UI state, or persistence decision changes.
     * Why: HCNAMES and `.hcindex` are serialized but otherwise
     * indistinguishable to a user watching the blank `kit` label. Affiliates:
     * the matching request/completion sites and AutosaveTrace's logging stubs.
     */
    if (!menu_instrumentLoadActive)
        return;
    if (failed)
        flags |= AUTOSAVE_TRACE_INSTRUMENT_ENTRY_FLAG_FAILED;
    value = ((uint32_t)menu_instrumentLoadScene <<
             AUTOSAVE_TRACE_INSTRUMENT_ENTRY_SCENE_SHIFT) |
            ((uint32_t)menu_instrumentLoadSlot <<
             AUTOSAVE_TRACE_INSTRUMENT_ENTRY_SLOT_SHIFT) |
            ((uint32_t)menu_instrumentLoadType <<
             AUTOSAVE_TRACE_INSTRUMENT_ENTRY_TYPE_SHIFT);
    autosaveTrace_record(AUTOSAVE_TRACE_STAGE_INSTRUMENT_ENTRY, flags, value);
}

static void menu_refreshResidentNameScratchKit(uint16_t scene_mask)
{
    /*
     * Record one committed normal full-Kit change without touching the card.
     *
     * Inputs: Preset's immutable destination Scene mask after successful
     * commit. Output: every destination bit is accumulated for the one exit
     * rewrite. If the currently displayed scratch Scene was a destination, all
     * seven rows are refreshed from its committed SceneData immediately. Other
     * destination Scenes remain distinct in SceneData and are serialized from
     * their own records at exit, so a multi-Scene session needs no 16x7 cache.
     */
    menu_residentNameDirtySceneMask = (uint16_t)(
        menu_residentNameDirtySceneMask | scene_mask);
    if (!menu_residentNameScratchValid ||
        menu_residentNameScratchScene >= 16u ||
        (scene_mask & (uint16_t)(1u << menu_residentNameScratchScene)) == 0u) {
        return;
    }
    /* Successful filesystem load/save has already refreshed the one identity
     * block.  There is intentionally no SceneData or Menu duplicate to copy. */
}

static void menu_refreshResidentNameScratchInstrument(uint16_t scene_mask,
                                                      uint8_t slot)
{
    /*
     * Record one committed normal Instrument change without HCNAMES I/O.
     *
     * Inputs: immutable destination mask and voice slot from the accepted
     * request. Output: dirty Scenes accumulate for the exit rewrite; only the
     * matching row of the currently displayed Scene is refreshed in Menu RAM.
     * The other six scratch rows and every unrelated HCNAMES Scene remain
     * untouched until the single targeted exit transaction.
     */
    if (slot >= INSTRUMENT_SLOT_COUNT)
        return;
    menu_residentNameDirtySceneMask = (uint16_t)(
        menu_residentNameDirtySceneMask | scene_mask);
    if (!menu_residentNameScratchValid ||
        menu_residentNameScratchScene >= 16u ||
        (scene_mask & (uint16_t)(1u << menu_residentNameScratchScene)) == 0u) {
        return;
    }
    /* The matching filesystem identity row was updated with the validated
     * Instrument load; only the dirty-mask durability action remains here. */
}

static void menu_requestInstrumentEntryNames(void);
static void menu_requestKitEntryNames(void);

static void menu_residentNameScratchFlushComplete(void)
{
    uint8_t flush_ok = (uint8_t)(filesystem_status() == FS_STATUS_DONE);

    /*
     * Complete the only HCNAMES write allowed by a Menu name session.
     *
     * Inputs: the exit-time full-block update has passed file close and media
     * flush. Output: dirty/session state is cleared. If the UI transition has
     * already entered another Kit/Instrument context (including another Scene),
     * begin that context's one entry read; otherwise load the new non-name
     * browser or simply release storage after leaving Load/Save altogether.
     */
    /*
     * Release the terminal direct-filesystem result before either ending the
     * session or posting its next foreground request.
     *
     * Inputs: the completed HCNAMES status captured above. Output: the shared
     * facade returns from DONE/ERROR to IDLE exactly once; the error string
     * remains available to the existing overlay path. Why: this callback is
     * not routed through Preset, whose completion helper normally performs the
     * acknowledgement. Leaving HCNAMES at DONE made every idle-only scheduler
     * permanently decline ownership after a normal Load/Save exit, including
     * the AutoSave trace flush and the parameter writer. A completed page exit
     * must release that facade regardless of success or failure. Affiliates:
     * filesystem_ack(), filesystem_autosaveTraceFlushSchedule_tick(), and
     * filesystem_autosaveWriterSchedule_tick().
     */
    filesystem_ack();

    if (!flush_ok) {
        menu_traceInstrumentEntry(
            AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_FLUSHED, 1u);
        /* A failed deferred write must not strand a queued physical exit. */
        menu_storageBusy = 0u;
        menu_showFilesystemErrorOverlay();
        return;
    }
    menu_traceInstrumentEntry(
        AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_FLUSHED, 0u);
    menu_residentNameDirtySceneMask = 0u;
    menu_residentNameScratchValid = 0u;
    menu_residentNameScratchScene =
        MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;
    /*
     * Keep the browser cache across the flush (S090 P1, 6a-i).
     *
     * What: the `.hcindex` cache is no longer cleared here.
     * Why: this clear dates from before S058 Option 1C, when `.hcnames`
     * transactions borrowed the browser cache. They now use the dedicated
     * hcnames_name_mirror, so a flush cannot change any cached index row; the
     * cache tag still names the domain it holds, and every browser reader
     * checks that tag. Clearing here threw away the Instrument index on every
     * VOICE change after a preview (LSR-01 flushes dirty rows on that change)
     * and forced a 2.4-3 s index read for a type that was already loaded.
     * Affiliates: menu_requestInstrumentIndexLoad() cache hit,
     * filesystem_instrumentNameCacheLoaded(), filesystem_residentNames_tick().
     */
    menu_storageBusy = 0u;

    if (menu_pendingPageSwitch == MENU_PENDING_PAGE_NONE &&
        (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE)) {
        if (menu_instrumentLoadActive) {
            menu_requestInstrumentEntryNames();
        } else if (menu_saveOptions.what == SAVE_TYPE_KIT ||
                   menu_saveOptions.what == SAVE_TYPE_KIT_MORPH) {
            menu_requestKitEntryNames();
        } else {
            menu_requestCurrentLoadSaveSelection(0u);
        }
    }
    if (!menu_storageBusy)
        menu_repaintAll();
}

static void menu_residentNameDeferredFlushComplete(void)
{
    /*
     * What: completion callback for the background HCNAMES rewrite that runs
     * after leaving Load/Save with a nonzero dirty-Scene mask.
     *
     * Why this exists as a separate callback: the foreground callback
     * menu_residentNameScratchFlushComplete() was written for name-session
     * boundaries *inside* the Load page, where the next browser view needs
     * the write's result. It therefore raises and clears menu_storageBusy,
     * clears the browser name cache, posts browser requests, repaints, and
     * enters the next Kit/Instrument context. None of those actions apply
     * after leaving Load/Save: the destination page is already visible and
     * fully working, the browser cache is already disposed (menu_switchPage()
     * line 13334), and menu_storageBusy must never be raised on this path
     * because it would lock mode buttons, encoder, pots, runtime widgets,
     * and copy/clear for the ~3 s write duration (the root cause of
     * S077_P3_BLANK_MENU_AFTER_SCN_LOAD.md §3).
     *
     * Inputs: the filesystem facade status at the moment the HCNAMES write
     * completed (FS_STATUS_DONE on success, FS_STATUS_ERROR on failure).
     *
     * Outputs:
     *   - filesystem_ack() is called exactly once on both paths, returning
     *     the shared facade from DONE/ERROR to IDLE. This is mandatory:
     *     without it the facade stays at its terminal status and blocks
     *     AutoSave, the trace flush, and every other idle-only scheduler
     *     rung permanently. See the identical pattern in
     *     menu_residentNameScratchFlushComplete() (line 5610) and
     *     menu_showFilesystemErrorOverlay() (line 5069 ff.).
     *   - Success: menu_residentNameDirtySceneMask is cleared. The in-RAM
     *     name block and the card copy now agree. No cache clear, no browser
     *     request, no repaint — the visible page reads only SceneData,
     *     parameter_values, and the in-RAM name block, none of which depend
     *     on the card copy (§4 of the parent document).
     *   - Failure: the dirty mask is kept and
     *     menu_showFilesystemErrorOverlay() is called, which shows the FsErr
     *     overlay exactly as today. filesystem_tick() will retry on its next
     *     idle pass because the mask is still nonzero.
     *   - menu_storageBusy is not touched on either path. It was never set
     *     by the trigger (Change 2 below) and must not be set here.
     *
     * Common accessors: called only by filesystem_residentNames_tick() at
     * the end of the HCNAMES write state machine via the callback pointer
     * passed to filesystem_requestUpdateResidentKitNames().
     *
     * Affiliates: menu_triggerDeferredHcnamesFlush() (the trigger, Change 2),
     * menu_residentNameScratchFlushComplete() (the foreground sibling),
     * filesystem_requestUpdateResidentKitNames(),
     * filesystem_residentNames_tick(), filesystem_ack(),
     * menu_showFilesystemErrorOverlay().
     */
    uint8_t flush_ok = (uint8_t)(filesystem_status() == FS_STATUS_DONE);

    filesystem_ack();

    if (!flush_ok) {
        menu_showFilesystemErrorOverlay();
        return;
    }
    menu_residentNameDirtySceneMask = 0u;
}

static uint8_t menu_endResidentNameScratchSession(void)
{
    /*
     * End the current Kit/Instrument name session at a UI boundary.
     *
     * Output is nonzero when one asynchronous HCNAMES rewrite was started.
     * Clean sessions discard the seven Menu rows without card I/O. Dirty
     * sessions call the existing full-Kit-row updater once with the accumulated
     * Scene mask; that updater preserves all unrelated HCNAMES rows and reads
     * each changed Scene's own Kit plus six Instrument names from committed
     * SceneData. Callers update their target UI state before invoking this
     * helper so the completion callback can enter the new context directly.
     */
    if (!menu_residentNameScratchValid &&
        menu_residentNameDirtySceneMask == 0u) {
        return 0u;
    }
    if (menu_residentNameDirtySceneMask == 0u) {
        menu_residentNameScratchValid = 0u;
        menu_residentNameScratchScene =
            MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;
        filesystem_clearNameCache();
        return 0u;
    }
    if (filesystem_status() == FS_STATUS_BUSY) {
        /*
         * Skip the boundary flush quietly while another owner holds the
         * facade (S077 P3).
         *
         * What: return 0 with the dirty mask, scratch, and menu_storageBusy
         * untouched, and no error overlay. Why: the background HCNAMES write
         * started by menu_triggerDeferredHcnamesFlush() no longer locks the
         * Menu, so the user can re-enter Load/Save and cross a session
         * boundary while it runs. That write is already serializing these
         * mask bits, and the in-RAM name block cannot change while the facade
         * is busy; a busy refusal is not a card error. Inputs: the facade
         * status. Output: callers continue on their existing 0-return path,
         * whose next browser request defers on the busy facade and retries
         * once it is idle. The DEV trace keeps the FAILED record. Affiliates:
         * menu_residentNameDeferredFlushComplete(), menu_deferSelectionRequest.
         */
        menu_traceInstrumentEntry(
            AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_FLUSH, 1u);
        return 0u;
    }
    menu_storageBusy = 1u;
    if (filesystem_requestUpdateResidentKitNames(
            menu_residentNameDirtySceneMask,
            menu_residentNameScratchFlushComplete)) {
        menu_traceInstrumentEntry(
            AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_FLUSH, 0u);
        return 1u;
    }
    menu_traceInstrumentEntry(
        AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_FLUSH, 1u);
    menu_storageBusy = 0u;
    menu_showFilesystemErrorOverlay();
    return 0u;
}

uint8_t menu_hasResidentNameDirtyMask(void)
{
    /*
     * What: expose only whether deferred Kit/Instrument HCNAMES rows exist.
     * Why: filesystem_tick() owns scheduler arbitration, while Menu owns the
     * dirty mask and its identity semantics. Inputs: existing mask only.
     * Outputs: nonzero requests one deferred HCNAMES write; no state changes.
     * Affiliates: menu_triggerDeferredHcnamesFlush() and filesystem_tick().
     */
    return (uint8_t)(menu_residentNameDirtySceneMask != 0u);
}

void menu_triggerDeferredHcnamesFlush(void)
{
    /*
     * What: hand one deferred HCNAMES rewrite to the filesystem facade as a
     * background write that does not lock the Menu.
     *
     * Why: after leaving Load/Save, the dirty-Scene mask records Kit and
     * Instrument identity rows whose in-RAM names have been updated by a
     * completed load or save but whose card copy in `/.hcnames` is stale.
     * The destination page must be fully working immediately — mode buttons,
     * encoder, pots, runtime widgets, and copy/clear — so this path must not
     * raise menu_storageBusy. The old implementation delegated to
     * menu_endResidentNameScratchSession(), which raised menu_storageBusy
     * and used the foreground callback menu_residentNameScratchFlushComplete().
     * That locked the entire Menu for the ~3 s write duration, causing the
     * blank-VOICE-page and encoder-lock symptoms described in
     * S077_P3_BLANK_MENU_AFTER_SCN_LOAD.md §3.
     *
     * Inputs: an idle filesystem facade (checked by filesystem_tick() before
     * calling this function, line 25621), copy/clear not suspended (same
     * gate), and a nonzero menu_residentNameDirtySceneMask. The page must
     * not be LOAD_PAGE or SAVE_PAGE (those sessions manage their own
     * foreground flushes). The name scratch was already invalidated and the
     * browser cache already cleared at Load/Save exit (menu_switchPage()
     * lines 13331–13334).
     *
     * Outputs:
     *   - Calls filesystem_requestUpdateResidentKitNames() directly with the
     *     dirty mask and the new background callback
     *     menu_residentNameDeferredFlushComplete().
     *   - Does NOT touch menu_storageBusy. The filesystem goes BUSY for the
     *     duration of the write, which prevents AutoSave and other facade
     *     users from starting, but the Menu itself remains fully responsive.
     *   - If the request is refused (filesystem reports busy despite the
     *     caller's check — a race that the existing retry tolerates), the
     *     mask stays set and filesystem_tick() retries on the next idle pass.
     *
     * Common accessors: called only from filesystem_tick() (line 25623)
     * through the menu_hasResidentNameDirtyMask() / page-check gate.
     *
     * Affiliates: menu_residentNameDeferredFlushComplete() (the callback),
     * menu_endResidentNameScratchSession() (the foreground sibling, unchanged,
     * still used by all in-session boundaries on the Load page),
     * filesystem_tick(), filesystem_requestUpdateResidentKitNames(),
     * filesystem_residentNames_tick().
     */
    if (menu_residentNameDirtySceneMask == 0u ||
        menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE)
        return;
    (void)filesystem_requestUpdateResidentKitNames(
        menu_residentNameDirtySceneMask,
        menu_residentNameDeferredFlushComplete);
}

static void menu_residentNameScratchLoaded(void)
{
    uint8_t slot;
    uint8_t scene = menu_residentNameScratchScene;
    uint8_t hcnames_ok = (uint8_t)(filesystem_status() == FS_STATUS_DONE);

    /*
     * Capture all seven resident rows during the one allowed entry traversal.
     *
     * Inputs: a completed root HCNAMES read and the request-time Scene stored
     * in menu_residentNameScratchScene. Output: Kit plus six Instrument names
     * are copied out of the generalized cache before `.hcindex` replaces it.
     * The current Kit or typed Instrument index is then loaded exactly once for
     * fast in-session browsing and payload opens.
     */
    filesystem_ack();
    if (!hcnames_ok || scene >= 16u) {
        menu_traceInstrumentEntry(
            AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_COMPLETE, 1u);
        menu_storageBusy = 0u;
        menu_showFilesystemErrorOverlay();
        return;
    }
    if (menu_pendingPageSwitch != MENU_PENDING_PAGE_NONE) {
        /* Let the queued exit consume this completed entry without re-entry. */
        menu_storageBusy = 0u;
        return;
    }
    menu_traceInstrumentEntry(
        AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_COMPLETE, 0u);
    filesystem_setIdentityName(FS_IDENTITY_KIT_ROW,
                               filesystem_residentKitName(scene));
    for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++) {
        filesystem_setIdentityName(
            (uint8_t)(FS_IDENTITY_INSTRUMENT_ROW_0 + slot),
            filesystem_residentInstrumentName(scene, slot));
    }
    menu_residentNameScratchValid = 1u;
    menu_storageBusy = 0u;
    if (menu_instrumentLoadActive)
        menu_requestInstrumentEntryNames();
    else
        menu_requestKitEntryNames();
}

static uint8_t menu_requestResidentNameScratch(uint8_t scene)
{
    uint8_t prior_busy;

    /*
     * Start one entry read for the complete seven-name Scene block.
     *
     * A Scene change is an exit/entry boundary. If the prior Scene accumulated
     * changes, its single HCNAMES write starts first and the completion callback
     * retries this new context. Otherwise the old scratch is discarded and one
     * root HCNAMES read supplies every Kit/Instrument menu name needed until
     * the next boundary.
     */
    /*
     * Scene 17 fills the seven-name scratch from its capture (S082 P1 D29).
     *
     * What: for index 16 while Scene 17 exists, the Kit and six Instrument
     * identity rows are set from the capture synchronously and the scratch
     * becomes valid for Scene 16; no HCNAMES read is posted. A previous
     * Scene's dirty rows are still flushed first (that completion re-enters
     * this context). Any other index >= 16 is refused as before.
     * Why: HCNAMES has no row for Scene 17, so the normal entry read cannot
     * supply its names; without them Kit/KitMrp and Instrument Save on 17
     * cannot prefill (D29) and the Kit page stalls.
     * Inputs: scene, scratch state, scene_backgroundExists().
     * Outputs: fs_identity_name Kit/Instrument rows, menu_residentNameScratch*;
     * returns 1 (ready, or flush started).
     * Accessors: menu_requestKitEntryNames(), menu_requestInstrumentEntryNames().
     * Affiliates: filesystem_residentKitName(16),
     * filesystem_residentInstrumentName(16, slot),
     * menu_endResidentNameScratchSession(), menu_backgroundNamesChanged().
     */
    if (scene == SCENE_BACKGROUND_INDEX && scene_backgroundExists()) {
        uint8_t slot;

        if (menu_residentNameScratchValid &&
            menu_residentNameScratchScene == scene)
            return 1u;
        /*
         * Flush owed rows before the identity block is reseeded
         * (assessment A3).
         *
         * What: any dirty Scene rows, even with the scratch already invalid,
         * are written first; the flush completion re-enters this context. If
         * the facade is busy the flush cannot start, so the request defers
         * instead of overwriting the block those rows still depend on.
         * Why: the session-exit writer serializes the identity block into
         * every dirty Scene's rows; reseeding it with Scene 17's names first
         * would write them into a resident Scene.
         */
        if ((menu_residentNameScratchValid ||
             menu_residentNameDirtySceneMask != 0u) &&
            menu_endResidentNameScratchSession())
            return 1u;
        if (menu_residentNameDirtySceneMask != 0u &&
            filesystem_status() == FS_STATUS_BUSY) {
            menu_deferSelectionRequest = 1u;
            return 0u;
        }
        menu_residentNameScratchScene = scene;
        filesystem_setIdentityName(FS_IDENTITY_KIT_ROW,
                                   filesystem_residentKitName(scene));
        for (slot = 0u; slot < INSTRUMENT_SLOT_COUNT; slot++)
            filesystem_setIdentityName(
                (uint8_t)(FS_IDENTITY_INSTRUMENT_ROW_0 + slot),
                filesystem_residentInstrumentName(scene, slot));
        menu_residentNameScratchValid = 1u;
        return 1u;
    }
    if (scene >= 16u)
        return 0u;
    if (menu_residentNameScratchValid &&
        menu_residentNameScratchScene == scene) {
        return 1u;
    }
    /*
     * Dirty rows are flushed before the reseed even when the scratch was
     * already invalidated (S082 P1 assessment A3); the busy guard below then
     * defers instead of reseeding over rows the writer still owes.
     */
    if ((menu_residentNameScratchValid ||
         menu_residentNameDirtySceneMask != 0u) &&
        menu_endResidentNameScratchSession()) {
        return 1u;
    }
    /*
     * Refuse early — and non-destructively — while the facade is busy.
     *
     * Input: filesystem_status() before any state is touched. Output: the one
     * coalesced deferred retry is armed and the caller is told the scratch is
     * not ready, while the resident scratch identity and the shared name cache
     * are left exactly as they were.
     *
     * Why this must precede the mutations below: the request that follows is
     * certain to be refused when the facade is busy, but the three lines under
     * it are already destructive by then — the scratch Scene is reassigned,
     * its valid flag is cleared, and filesystem_clearNameCache() discards
     * whatever browser index the cache held. Repeated once per foreground pass
     * (see the retry guard in menu_pollPresetStatus()), that turned a
     * transient AutoSave write into a torn UI: the Kit row kept rendering from
     * a cache that no longer held Kit rows, which is how a Scene stem such as
     * `RollinZ` came to be displayed against Kit slot 000. Leaving the cache
     * intact means the last good name stays on screen until the real reload
     * completes. Affiliates: menu_requestKitEntryNames() branch A and the
     * deferred-selection dispatcher. See S054_KIT_LOAD_FREEZE_FIX.md.
     */
    if (filesystem_status() == FS_STATUS_BUSY) {
        menu_deferSelectionRequest = 1u;
        return 0u;
    }
    menu_residentNameScratchScene = scene;
    menu_residentNameScratchValid = 0u;
    /*
     * S090 P1 (6a-i): the browser cache is kept across this `.hcnames` read.
     * The read fills only the dedicated hcnames_name_mirror (S058 Option 1C);
     * the clear that stood here is from the time the read borrowed the
     * browser cache. Keeping it lets the nested Instrument entry reuse a
     * same-type index after a VOICE change. Index rows do not depend on the
     * Scene, and every browser reader checks the cache domain, so a kept cache
     * can never show a wrong name; a clean Scene change still disposes it
     * through menu_endResidentNameScratchSession() above.
     */
    prior_busy = menu_storageBusy;
    menu_storageBusy = 1u;
    menu_selectionGenerationSnapshot = menu_selectionGeneration;
    if (!filesystem_requestLoadResidentKitName(
            scene, menu_residentNameScratchLoaded)) {
        menu_traceInstrumentEntry(
            AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_REQUEST, 1u);
        menu_storageBusy = prior_busy;   /* S082 review F3 */
        menu_deferSelectionRequest = 1u;
        return 0u;
    }
    menu_traceInstrumentEntry(
        AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_REQUEST, 0u);
    return 1u;
}

/*
 * Flush dirty name rows that do not belong to the Save source
 * (S082 P1 assessment A3).
 *
 * What: if the name session owes HCNAMES rows for any Scene other than
 * source_scene (for Scene 17, any Scene at all), the session is ended now:
 * the rows are written and the flush completion re-enters the Save page,
 * which then seeds its prefill from the source. If the facade is busy the
 * flush cannot start and the request is deferred. Returns nonzero when the
 * caller must stop (flush running or deferred).
 * Why: the session-exit writer copies the one identity block into every dirty
 * Scene's rows. A load into Scene Y leaves the block holding Y's names; a
 * later Kit, Instrument or Scene Save from X overwrites it, and the exit flush
 * would then write X's saved names into Y's rows. The boot reader builds a
 * Kit folder from the row's source slot and name, so Y's Kit would not be
 * found and Y would be emptied (Case 3). Flushing at Save-page entry happens
 * before the user edits the name, so no typed text is lost.
 * Inputs: source_scene, menu_residentNameDirtySceneMask, filesystem_status().
 * Outputs: HCNAMES flush or deferral; nonzero = stop.
 * Accessors: menu_requestKitEntryNames(), menu_requestInstrumentEntryNames(),
 * menu_requestSceneEntryName() (Save contexts only).
 * Affiliates: menu_endResidentNameScratchSession(),
 * menu_residentNameScratchFlushComplete(),
 * filesystem_cacheCurrentResidentKitNames().
 */
static uint8_t menu_flushForeignNameRows(uint8_t source_scene)
{
    uint16_t keep = (source_scene < SCENE_COUNT)
        ? (uint16_t)(1u << source_scene) : 0u;

    if ((menu_residentNameDirtySceneMask & (uint16_t)~keep) == 0u)
        return 0u;
    if (menu_endResidentNameScratchSession())
        return 1u;
    if (filesystem_status() == FS_STATUS_BUSY) {
        menu_deferSelectionRequest = 1u;
        return 1u;
    }
    return 0u;
}

static uint8_t menu_requestAppliedInstrumentNameUpdate(uint8_t slot)
{
    uint16_t scene_mask;

    /*
     * Convert a successful normal Instrument Load into deferred Menu state.
     *
     * No filesystem request is made here. The committed destination mask and
     * voice update the seven-name scratch/dirty state, then the existing typed
     * `.hcindex` remains resident for immediate scrolling. Morph Load preserves
     * identity and therefore creates no dirty HCNAMES work.
     */
    if (!menu_instrumentLoadActive || menu_instrumentLoadMorphMode ||
        menu_instrumentLoadSource != MENU_INSTRUMENT_SOURCE_POOL)
        return 0u;
    scene_mask = menu_kitLoadSceneMask;
    menu_refreshResidentNameScratchInstrument(scene_mask, slot);
    return 0u;
}

static void menu_invalidateInstrumentLoadTemp(void)
{
    /*
     * Dispose one Menu-visible `kit` identity.
     *
     * Inputs: voice/type/mode/exit boundaries. Output: the nine-byte label and
     * validity/type state are blanked, so no later cursor move can restore a
     * snapshot from a different session. The RAM snapshot itself is simply
     * left in place and overwritten by the next capture (S090 P1); stale
     * `.hctmp.<ext>` files from older firmware stay hidden by the scanner and
     * are safe to delete. Affiliates: menu_prepareInstrumentLoadTemp() and all
     * nested boundaries.
     */
    memset(menu_instrumentTempName, 0, sizeof(menu_instrumentTempName));
    menu_instrumentTempType = INSTRUMENT_TYPE_UNKNOWN;
    menu_instrumentTempValid = 0u;
    menu_instrumentTempOperationPending = 0u;
    /*
     * Disposing the snapshot also disposes any restore owed against it.
     *
     * Why: menu_instrumentKitRestorePending only means "the resident slot
     * still differs from *this* snapshot". Once the snapshot is gone — voice,
     * type, mode, or session boundary — there is nothing left to restore to,
     * and leaving the flag set would let a later session's idle retry fire
     * against an unrelated slot. Clearing it here keeps the owed state and the
     * snapshot strictly the same lifetime.
     */
    menu_instrumentKitRestorePending = 0u;
}

/*
 * Report whether the reversible `kit` row exists in this nested session.
 *
 * What: nonzero while the session snapshot is valid or still being written.
 * Why: after a `chg` commit the snapshot is invalidated and the `kit` row is
 * gone until the nested session ends (Q18); the encoder must then clamp at
 * row 000 instead of crossing back to a row with nothing to restore. Deriving
 * this from the existing snapshot state needs no new byte.
 * Inputs: menu_instrumentTempValid, menu_instrumentTempOperationPending.
 * Outputs: boolean.
 * Accessors: lower-row encoder handler (A2.5), menu_instrumentLoadStepType()
 * (A2.4).
 * Affiliates: menu_prepareInstrumentLoadTemp() (sets it at session entry),
 * menu_invalidateInstrumentLoadTemp() (clears it).
 */
static uint8_t menu_instrumentLoadKitRowAvailable(void)
{
    return (uint8_t)(menu_instrumentTempValid ||
                     menu_instrumentTempOperationPending);
}

static uint8_t menu_prepareInstrumentLoadTemp(void)
{
    /*
     * Capture the entry voice for the `kit` row (S090 P1: RAM, synchronous).
     *
     * What: copies the session voice into Preset's RAM snapshot and makes the
     * `kit` row valid at once; the normal Load also keeps the original name in
     * the nine-byte Menu field. Always returns 1, so the caller continues
     * straight to the typed `.hcindex` in the same pass.
     * Why: the former `.hctmp.<ext>` write was the longest phase of nested
     * entry while playing (9-10 s in the S090 trace) and also blocked every
     * VOICE change. A capture failure (only possible for an invalid slot or
     * an unregistered type) leaves the `kit` row unavailable but no longer
     * stops the browser from opening.
     * Inputs: completed seven-row name scratch plus the current Load
     * Scene/voice/type/mode. Outputs: menu_instrumentTempValid/Type/Name.
     * Save mode has no reversible row and skips the capture. A valid snapshot
     * from this session is kept (voice/type/mode boundaries invalidate it).
     * Affiliates: menu_requestInstrumentEntryNames(),
     * preset_captureInstrumentSnapshot(), menu_restoreInstrumentLoadTemp().
     */
    if (menu_instrumentSaveMode || menu_instrumentTempValid)
        return 1u;
    /*
     * InstrumentMrp displays the existing HCNAMES identity cell, so only the
     * normal Load keeps its own copy of the original name for the `kit` row.
     */
    if (!menu_instrumentLoadMorphMode) {
        memcpy(menu_instrumentTempName, menu_instrumentSaveName,
               MENU_INSTRUMENT_SAVE_NAME_LEN);
        menu_instrumentTempName[MENU_INSTRUMENT_SAVE_NAME_LEN] = '\0';
    }
    menu_instrumentTempType = menu_instrumentLoadType;
    if (!preset_captureInstrumentSnapshot(menu_instrumentLoadScene,
                                          menu_instrumentLoadSlot)) {
        menu_invalidateInstrumentLoadTemp();
        return 1u;
    }
    menu_instrumentTempValid = 1u;
    return 1u;
}

static void menu_restoreInstrumentLoadTemp(void)
{
    /*
     * Restore the session snapshot after the cursor reaches `kit`
     * (S090 P1: from RAM, committed in this call).
     *
     * What: commits Preset's RAM snapshot to the browsed voice and arms the
     * same bounded Instrument apply the file restore's completion armed. The
     * normal Load first makes the original visible name authoritative again
     * in the seven-name scratch (the row is marked dirty for the session's
     * exit write); InstrumentMrp restores only its Morphable Morph cells.
     *
     * Why the guards: the file restore committed only from Preset's
     * completion switch, which runs once every apply worker is idle and no
     * Preset operation is in flight. A RAM restore is called directly (lower
     * row crossing, the idle retry at the top of menu_pollPresetStatus(), and
     * menu_finishInstrumentApplySession()), so it checks that same idle point
     * itself: no Menu input owner, no Instrument or whole-Sound apply, no
     * Preset operation, no Scene/Instrument apply worker. If it cannot run
     * now, menu_instrumentKitRestorePending (set by every committed preview)
     * keeps it owed and the idle retry runs it later. A snapshot from another
     * type is refused, as the type-matched file name used to be.
     *
     * Inputs: menu_instrumentTempValid/Type/Name, the session
     * Scene/voice/type/mode, menu_kitLoadSceneMask. Outputs: SceneData slot(s)
     * through Preset, menu_instrumentSaveName, the dirty name scratch,
     * menu_instrumentTempOperationPending (read once by
     * menu_finishInstrumentApplySession()), menu_storageBusy for the apply.
     * Affiliates: preset_restoreInstrumentSnapshot(),
     * preset_restoreInstrumentMorphSnapshot(), menu_tickInstrumentApply(),
     * menu_invalidateInstrumentLoadTemp(), lower-row decrement handling.
     */
    uint8_t accepted;

    if (menu_storageBusy ||
        menu_instrumentApplyActive ||
        menu_soundApplyActive ||
        preset_getStatus() != PRESET_IDLE ||
        !preset_applyWorkersIdle() ||
        !menu_instrumentTempValid ||
        menu_instrumentTempType >= INSTRUMENT_TYPE_UNKNOWN ||
        menu_instrumentTempType != menu_instrumentLoadType)
        return;
    accepted = menu_instrumentLoadMorphMode
        ? preset_restoreInstrumentMorphSnapshot(menu_instrumentLoadScene,
                                                menu_instrumentLoadSlot,
                                                menu_instrumentTempType)
        : preset_restoreInstrumentSnapshot(menu_instrumentLoadScene,
                                           menu_instrumentLoadSlot,
                                           menu_instrumentTempType);
    if (!accepted)
        return;
    /*
     * The restore is committed: the owed state is settled, and the shared tag
     * tells menu_finishInstrumentApplySession() that the apply now starting
     * belongs to this restore (it clears the tag and posts nothing more).
     */
    menu_instrumentKitRestorePending = 0u;
    menu_instrumentTempOperationPending = 1u;
    if (!menu_instrumentLoadMorphMode) {
        /*
         * The original visible identity becomes authoritative again before the
         * bounded runtime apply starts (as the file restore's completion did):
         * one Instrument HCNAMES row is marked dirty for the session exit.
         */
        memcpy(menu_instrumentSaveName, menu_instrumentTempName,
               MENU_INSTRUMENT_SAVE_NAME_LEN);
        menu_instrumentSaveName[MENU_INSTRUMENT_SAVE_NAME_LEN] = '\0';
        menu_refreshResidentNameScratchInstrument(menu_kitLoadSceneMask,
                                                  menu_instrumentLoadSlot);
        /*
         * The committed image can change one slot's layout. Drop stale members
         * from every directional VOICE mask before the next edit (S072 Step 10
         * F5), as menu_startInstrumentApply() does for a pool load.
         */
        bank_revalidateVoiceEditMasks();
    }
    /*
     * Hold input through the bounded apply, exactly as
     * menu_startInstrumentApply() / menu_startInstrumentMorphApply() do;
     * menu_tickInstrumentApply() releases it when Preset's worker drains.
     */
    menu_instrumentApplyActive = 1u;
    menu_instrumentApplySlot = menu_instrumentLoadSlot;
    menu_storageBusy = 1u;
    menu_refreshLoadSceneLeds();
}

static uint8_t menu_finishInstrumentApplySession(void)
{
    uint8_t completed_temp_restore = menu_instrumentTempOperationPending;

    /*
     * Resolve the precise desired state after an Instrument apply completes.
     *
     * Inputs: the UI temporary-operation latch, plus the mutable current
     * lower-row cursor. Output: a completed temporary restore clears its tag
     * exactly once; a completed
     * ordinary pool load whose cursor is now `kit` posts one deferred temporary
     * restore and returns nonzero. Why: free Load-number scrolling may change
     * the cursor while an older pool read/apply drains, so the cursor cannot
     * identify the completed request but does identify the user's final intent.
     * The generic apply worker calls this only after releasing `menu_storageBusy`,
     * making the deferred filesystem request safe. Affiliates:
     * menu_tickInstrumentApply(), menu_restoreInstrumentLoadTemp(), and
     * PRESET_OP_INSTRUMENT_LOAD completion handling.
     */

    /*
     * End the `kit` row after a committed type change (Q18).
     *
     * What: when the applied slot's resident type differs from the session base
     * type, the session snapshot (of the old type) is disposed and the base type
     * follows the slot, so the row stays numbered and stepping back to the old
     * type shows `chg`.
     * Why: the type change is permanent for the session; the old-type snapshot
     * can no longer be restored into a different-type slot.
     * Inputs: SceneData slot type after apply, menu_instrumentLoadBaseType.
     * Outputs: snapshot invalidated, base type refreshed, POOL source.
     * Accessors: menu_pollPresetStatus() via menu_tickInstrumentApply() ->
     * menu_finishInstrumentApplySession().
     * Affiliates: menu_invalidateInstrumentLoadTemp(),
     * menu_instrumentLoadRefreshBaseType().
     */
    if (menu_instrumentLoadActive && !menu_instrumentSaveMode &&
        !menu_instrumentLoadMorphMode && !completed_temp_restore) {
        const kit_instrument_slot_t *slot = scene_instrumentSlotConst(
            menu_instrumentLoadScene, menu_instrumentLoadSlot);
        if (slot && slot->type != menu_instrumentLoadBaseType) {
            menu_invalidateInstrumentLoadTemp();
            menu_instrumentLoadRefreshBaseType(1u);
            menu_instrumentLoadSource = MENU_INSTRUMENT_SOURCE_POOL;
        }
    }
    if (completed_temp_restore) {
        menu_instrumentTempOperationPending = 0u;
        return 0u;
    }
    if (menu_pendingPageSwitch != MENU_PENDING_PAGE_NONE)
        return 0u;
    if (menu_instrumentLoadActive &&
        !menu_instrumentSaveMode &&
        !menu_instrumentLoadMorphMode &&
        menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_KIT &&
        menu_instrumentTempValid) {
        menu_restoreInstrumentLoadTemp();
        return menu_storageBusy;
    }
    return 0u;
}

static void menu_requestInstrumentEntryNames(void)
{
    menu_traceInstrumentEntry(
        AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_REQUEST, 0u);
    /*
     * Enter or re-enter nested Instrument mode using the seven-name session.
     *
     * The first entry reads HCNAMES once. Later voice/type transitions in the
     * same Scene reuse the retained Kit plus six Instrument names and only load
     * the selected typed `.hcindex`. Pool loads then copy names from that index
     * before payload I/O; Save and the direct `kit` row address the retained
     * scratch cell for the selected voice.
     */
    menu_deferSelectionRequest = 0u;
    /* Instrument Save: flush rows owed for other Scenes first (A3). */
    if (menu_instrumentSaveMode &&
        menu_flushForeignNameRows(menu_instrumentLoadScene))
        return;
    if (!menu_residentNameScratchValid ||
        menu_residentNameScratchScene != menu_instrumentLoadScene) {
        (void)menu_requestResidentNameScratch(menu_instrumentLoadScene);
        /*
         * Continue at once when the scratch became valid synchronously
         * (S082 P1 D29: Scene 17's capture). A resident Scene still returns
         * here and re-enters from menu_residentNameScratchLoaded().
         *
         * What: falls through to the temp snapshot and index load only when
         * the scratch now belongs to the Instrument load Scene.
         * Why: the capture path has no completion callback to re-enter this
         * function.
         * Inputs: scratch state after the request. Outputs: temp/index below.
         * Accessors: nested Instrument entry and Save prefill.
         * Affiliates: menu_requestResidentNameScratch().
         */
        if (!menu_residentNameScratchValid ||
            menu_residentNameScratchScene != menu_instrumentLoadScene)
            return;
    }
    /*
     * Normal Instrument Load captures its `kit` snapshot before `.hcindex`
     * browsing begins (S090 P1: a RAM copy, so the index request follows in
     * the same pass). Save/Morph paths bypass the name copy because neither
     * offers the reversible name row.
     */
    if (!menu_prepareInstrumentLoadTemp())
        return;
    menu_requestInstrumentIndexLoad(menu_instrumentLoadType);
}

static void menu_requestInstrumentIndexLoad(instrument_type_t type)
{
    /*
     * Request the selected type's own `.hcindex` whenever nested Instrument
     * Load or Save enters/selects a type. Inputs: a registry type captured by
     * Menu. Output: the UI remains locked until the foreground SD state
     * machine has loaded that type's general-purpose name cache. A rejected
     * request is deferred through the existing selection retry path, which
     * handles a still-busy filesystem without inventing a second queue.
     */
    /*
     * Reuse an index that is already loaded (S090 P1, 6a-i).
     *
     * What: when the browser cache already holds a completed index of this
     * type, the browser is published at once with no card access.
     * Why: a VOICE change between two voices of the same type, a Morph
     * toggle, or a return to the same type re-requested the same file
     * (2.4-3 s while playing). Kit has reused its index the same way since
     * S054 ("Branch B" in menu_requestKitEntryNames()).
     * Safety: filesystem_instrumentNameCacheLoaded() is true only for the
     * INSTRUMENT domain of this exact type while the facade is idle, so a read
     * or rebuild still in flight is never reused; every writer of the cache
     * either republishes it whole or clears its tag.
     */
    if (filesystem_instrumentNameCacheLoaded(type)) {
        menu_instrumentIndexReady();
        return;
    }
    /*
     * Refuse non-destructively while the facade is busy (S090 P1, item 7).
     *
     * What: arm the one deferred retry and leave the cache, the generation
     * snapshot and menu_storageBusy exactly as they are.
     * Why: a type step is now accepted while an older index read runs. That
     * read owns menu_storageBusy until its completion; the former refusal
     * path below cleared the flag and the cache under it, which reopened
     * every input while the read was still in flight (the S082 first-boot
     * freeze route recorded in menu_handleLoadSaveKnobDelta()). The same
     * pattern as menu_requestResidentNameScratch() (S054).
     */
    if (filesystem_status() == FS_STATUS_BUSY) {
        menu_traceInstrumentEntry(
            AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_INDEX_REQUEST, 1u);
        menu_deferSelectionRequest = 1u;
        return;
    }
    filesystem_clearNameCache();
    menu_storageBusy = 1u;
    menu_selectionGenerationSnapshot = menu_selectionGeneration;
    if (!filesystem_requestLoadInstrumentIndex(
            type, menu_instrumentIndexLoadComplete)) {
        menu_traceInstrumentEntry(
            AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_INDEX_REQUEST, 1u);
        /*
         * Release the input gate that the refused request never earned.
         *
         * menu_storageBusy was raised above in anticipation of an accepted
         * request. When the request is refused, leaving it raised is a
         * self-inflicted deadlock: the deferred retry armed on the next line
         * is dispatched only while `!menu_storageBusy`, so the one recovery
         * path this function relies on can never fire, and nothing else clears
         * the flag. The result is a permanently locked nested Instrument menu
         * with no error overlay and no trace. Clearing it here restores the
         * intended "wait, then retry once idle" behaviour. Since S090 this is
         * reached only with an idle facade (an invalid type or directory).
         */
        menu_storageBusy = 0u;
        menu_deferSelectionRequest = 1u;
    } else {
        menu_traceInstrumentEntry(
            AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_INDEX_REQUEST, 0u);
    }
}

static void menu_requestKitEntryNames(void)
{
    uint8_t prior_busy;

    /*
     * Enter or re-enter top-level Kit/KitMrp using the seven-name session.
     *
     * The first entry reads Kit plus all six Instrument HCNAMES rows. Re-entry
     * in the same Scene reuses that scratch block, so Save name editing and
     * switching between Kit and nested Instrument menus do not reopen HCNAMES.
     * `/Kit/.hcindex` is loaded only when it is not already the active browser;
     * Save copies the resident Kit scratch row into preset_currentName while
     * Load continues to display the selected library-index row.
     */
    /* Kit/KitMrp Save: flush rows owed for other Scenes first (A3). */
    if (menu_activePage == SAVE_PAGE &&
        menu_flushForeignNameRows(menu_loadSaveSourceScene))
        return;
    if (!menu_residentNameScratchValid ||
        menu_residentNameScratchScene != menu_loadSaveSourceScene) {
        /*
         * Diagnose which Kit-entry cache branch actually ran.
         *
         * What: records branch A when the resident seven-name scratch is
         * invalid or belongs to another Scene. Why: an empty Kit browser
         * report needs live evidence at this decision boundary. Inputs are
         * the three existing scratch-validity fields; output is one O/REQUEST
         * trace record with no state change. The high value word is a local
         * Menu branch tag, not the normal lifecycle CRC field. Affiliate:
         * filesystem_requestKitEntryNames()'s cache-domain decision below.
         */
        autosaveTrace_record(
            AUTOSAVE_TRACE_STAGE_SAVE_LIFECYCLE,
            (AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_REQUEST <<
             AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_SHIFT) |
            AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_KIT,
            1u << AUTOSAVE_TRACE_SAVE_LIFECYCLE_MENU_BRANCH_SHIFT);
        (void)menu_requestResidentNameScratch(menu_loadSaveSourceScene);
        /*
         * Continue at once when the scratch became valid synchronously
         * (S082 P1 D29: Scene 17's capture). A resident Scene still returns
         * here and re-enters from menu_residentNameScratchLoaded().
         *
         * What: falls through to the Save prefill and Kit index load only
         * when the scratch now belongs to the source Scene.
         * Why: the capture path has no completion callback to re-enter this
         * function.
         * Inputs: scratch state after the request. Outputs: branch B/C below.
         * Accessors: Kit/KitMrp entry and Save prefill.
         * Affiliates: menu_requestResidentNameScratch().
         */
        if (!menu_residentNameScratchValid ||
            menu_residentNameScratchScene != menu_loadSaveSourceScene)
            return;
    }
    if (menu_activePage == SAVE_PAGE) {
        memcpy(preset_currentName,
               filesystem_identityName(FS_IDENTITY_KIT_ROW),
               8u);
    }
    if (filesystem_libraryNameCacheLoaded(FS_LIBRARY_INDEX_KIT)) {
        /* Branch B: the existing shared cache is already a Kit index. */
        autosaveTrace_record(
            AUTOSAVE_TRACE_STAGE_SAVE_LIFECYCLE,
            (AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_REQUEST <<
             AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_SHIFT) |
            AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_KIT,
            2u << AUTOSAVE_TRACE_SAVE_LIFECYCLE_MENU_BRANCH_SHIFT);
        if (menu_activePage == LOAD_PAGE) {
            memcpy(preset_currentName,
                   filesystem_kitSlotName(
                       menu_currentPresetNr[menu_saveOptions.what]),
                   8u);
        }
        menu_storageBusy = 0u;
        menu_repaintAll();
        return;
    }
    /* Branch C is the follow-on request after HCNAMES entry; capture its row. */
    menu_selectionGenerationSnapshot = menu_selectionGeneration;
    filesystem_clearNameCache();
    prior_busy = menu_storageBusy;
    menu_storageBusy = 1u;
    {
        uint8_t accepted = filesystem_requestLoadKitIndex(
            menu_libraryIndexLoadComplete);

        /* Branch C: the shared cache was retagged and a Kit index reload was requested. */
        autosaveTrace_record(
            AUTOSAVE_TRACE_STAGE_SAVE_LIFECYCLE,
            (AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_REQUEST <<
             AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_SHIFT) |
            AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_KIT,
            3u << AUTOSAVE_TRACE_SAVE_LIFECYCLE_MENU_BRANCH_SHIFT |
            (accepted ? 1u : 0u));
        if (!accepted) {
            /* S082 review F3: restore, never force-clear, the busy owner. */
            menu_storageBusy = prior_busy;
            menu_deferSelectionRequest = 1u;
            menu_repaintAll();
        }
    }
}

/*
 * Map a top-level Load/Save type to its slot-independent root index
 * (S090 P3, C2-4).
 *
 * What: returns 1 and the index kind for Scene, Bank and Pattern; 0 for
 * every other type.
 * Why: these three browsers read one `.hcindex` for the whole numbered root,
 * so the same index serves every slot, and a scroll on them never loads
 * anything (explicit OK). Kit/KitMrp are excluded because Kit Load loads on
 * scroll and its stale-read path must keep resolving the newest slot.
 * Inputs: what (SAVE_TYPE_*). Outputs: *kind when 1 is returned.
 * Accessors: menu_loadSaveSlotIndexReady(), menu_blankLoadSaveNameWhileUnloaded(),
 * menu_parseEncoder() (allow_browse_nav).
 */
static uint8_t menu_loadSaveSlotIndexKind(uint8_t what,
                                          fs_library_index_kind_t *kind)
{
    switch (what) {
    case SAVE_TYPE_SCENE:   *kind = FS_LIBRARY_INDEX_SCENE;   return 1u;
    case SAVE_TYPE_BANK:    *kind = FS_LIBRARY_INDEX_BANK;    return 1u;
    case SAVE_TYPE_PATTERN: *kind = FS_LIBRARY_INDEX_PATTERN; return 1u;
    default:                                                   return 0u;
    }
}

/*
 * Report whether a numbered root's index is completely resident (S090 P3).
 *
 * What: 1 when the shared cache carries this kind's tag and no Menu index
 * read is running.
 * Why: filesystem_requestReloadLibraryIndex() tags the cache when the read
 * starts, so filesystem_libraryNameCacheLoaded() is already true while rows
 * are still being read. Since P3 the encoder can act during that read, so
 * Menu must tell "tagged" from "complete". A failed or cancelled read clears
 * the tag, so an idle tag means the whole index landed.
 * Inputs: kind. Accessors: menu_requestCurrentLoadSaveSelection(),
 * menu_blankLoadSaveNameWhileUnloaded().
 * Affiliates: filesystem_libraryNameCacheLoaded(),
 * filesystem_browseReadRunning().
 */
static uint8_t menu_libraryIndexResident(fs_library_index_kind_t kind)
{
    return (uint8_t)(filesystem_libraryNameCacheLoaded(kind) &&
                     !filesystem_browseReadRunning());
}

/*
 * Report whether the shown top-level Scene/Bank/Pattern browser already has
 * its own index resident (S090 P3, C2-4).
 *
 * What: 1 when the page is Load or Save, no nested Instrument mode is active,
 * the type is Scene/Bank/Pattern, and the shared cache carries that type's
 * domain tag.
 * Why: a read completing after the user turned the slot number is stale only
 * by generation; its rows are still exactly the rows of the current type.
 * Accepting it avoids a second 2.4-3 s read per number turn. A read for a
 * type the user has left carries the old type's tag (or none after a cancel),
 * so it never matches.
 * Inputs: page, nested flag, menu_saveOptions.what, cache tag.
 * Accessors: menu_libraryIndexLoadComplete().
 * Affiliates: filesystem_libraryNameCacheLoaded(),
 * filesystem_finishCancelledBrowseRead().
 */
static uint8_t menu_loadSaveSlotIndexReady(void)
{
    fs_library_index_kind_t kind;

    if ((menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) ||
        menu_instrumentLoadActive ||
        !menu_loadSaveSlotIndexKind(menu_saveOptions.what, &kind))
        return 0u;
    return (uint8_t)filesystem_libraryNameCacheLoaded(kind);
}

/*
 * Blank the Save page's name field while the shown browser's index is not
 * resident (S090 P3, C2-5 / Q1; blank means busy).
 *
 * What: on the top-level Save page for Scene/Bank/Pattern, and on the Load
 * page for Kit/KitMrp, writes eight spaces to preset_currentName when the
 * type's index is not completely resident (menu_libraryIndexResident()).
 * Why: those pages paint preset_currentName rather than a cache row
 * (menu_repaintLoadSavePage()), so after a type step or a number turn during
 * a read the field kept the previous type's or slot's name, which reads as a
 * real name. The Load page's cache-row types already show blanks. The name
 * is filled again by menu_libraryIndexLoadComplete() (C1-1) or by the Kit
 * Load copy when the read lands.
 * Inputs: page, nested flag, menu_saveOptions.what, cache tags.
 * Outputs: preset_currentName.
 * Accessors: menu_paintTypeStepWhileBusy(), menu_parseEncoder() busy repaint
 * (C2-3).
 */
static void menu_blankLoadSaveNameWhileUnloaded(void)
{
    fs_library_index_kind_t kind;
    uint8_t what = menu_saveOptions.what;

    if (menu_instrumentLoadActive)
        return;
    if (menu_activePage == SAVE_PAGE &&
        menu_loadSaveSlotIndexKind(what, &kind) &&
        !menu_libraryIndexResident(kind)) {
        memset(preset_currentName, ' ', 8u);
    } else if (menu_activePage == LOAD_PAGE &&
               (what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH) &&
               !menu_libraryIndexResident(FS_LIBRARY_INDEX_KIT)) {
        memset(preset_currentName, ' ', 8u);
    }
}

static void menu_libraryIndexLoadComplete(void)
{
    uint8_t index_ok = (uint8_t)(filesystem_status() == FS_STATUS_DONE);
    /*
     * A completed Scene/Bank/Pattern read is current for any slot of the
     * same type (S090 P3, C2-4).
     *
     * What: besides an unchanged selection generation, a DONE read whose
     * cache tag equals the shown top-level Scene/Bank/Pattern type counts as
     * current.
     * Why: since P3 the slot number may be turned while the read runs
     * (allow_browse_nav in menu_parseEncoder()). Each turn bumps the
     * generation, and the stale branch below would clear the cache and read
     * the whole index again, 2.4-3 s per turn. The index of a numbered root
     * is slot-independent, so only the shown slot changed. Kit/KitMrp keep
     * the generation rule (Kit Load loads on scroll). A read for a type the
     * user has left carries the old tag, or none after a cancel, and stays
     * stale. Generation bumps from page switches and nested Instrument
     * entry/exit are excluded by the page and nested checks.
     * Inputs: index_ok, generation pair, menu_loadSaveSlotIndexReady().
     */
    uint8_t coordinate_current = (uint8_t)(
        menu_selectionGenerationSnapshot == menu_selectionGeneration ||
        (index_ok && menu_loadSaveSlotIndexReady()));
    uint8_t continue_bank_preview;

    /*
     * Publish one completed Kit, root Scene, or root Bank `.hcindex` load.
     *
     * The filesystem has already replaced the one shared name cache and its
     * slot occupancy map. Menu releases the index input lock and normally
     * repaints; it deliberately does not start a payload load because entering
     * a top-level Load row is browsing, while Scene Load remains explicit-OK
     * and Kit Load's instant-on-scroll policy is handled on later selection
     * moves.
     * For Kit/KitMrp Load, the selected `.hcindex` row is copied before input
     * is unlocked. This makes the directory identity visible at the earliest
     * durable lookup boundary, before any Kit payload or HCNAMES operation.
     *
     * Bank Load has one additional browser prerequisite. Its destination mask
     * starts empty and becomes valid only after the highlighted Bank's
     * immediate `00..15` children have been scanned. Inputs: a successful Bank
     * index completion plus the still-current top-level Load:Bank selection.
     * Output: continue directly into that selected-Bank preview after releasing
     * this index request's busy ownership; no Bank payload is started here.
     * Affiliates: menu_requestBankChildPreview() publishes the mask through
     * menu_bankLoadPreviewComplete(), and the later OK handler is the sole
     * caller of preset_loadBank().
     */
    /* The callback owns a direct filesystem request, not a Preset request. */
    filesystem_ack();
    if (!coordinate_current) {
        /* The index is still useful as a whole domain; resolve the newest row. */
        filesystem_clearNameCache();
        menu_storageBusy = 0u;
        menu_deferSelectionRequest = 1u;
        menu_deferSelectionLoadKit = (uint8_t)(
            menu_activePage == LOAD_PAGE &&
            (menu_saveOptions.what == SAVE_TYPE_KIT ||
             menu_saveOptions.what == SAVE_TYPE_KIT_MORPH));
        memset(preset_currentName, ' ', 8u);
        return;
    }
    /*
     * Dispose the cache of a failed read (S090 P1 assessment A2).
     *
     * What: when the current request ended ERROR, the browser cache is
     * cleared before input is released.
     * Why: filesystem_requestReloadLibraryIndex() tags the cache with its
     * domain when the request starts, so a failed read left that tag over
     * empty rows. The slot readers then showed `Empty` for every slot, and
     * filesystem_libraryNameCacheLoaded() (Kit Branch B in
     * menu_requestKitEntryNames(), menu_requestCurrentLoadSaveSelection())
     * treated the domain as loaded, so no retry was made. Since S090 the Kit
     * path can also reach Branch B after a dirty-name flush without any
     * other clear (M-05/M-06). With the tag gone, the slot readers show blank
     * names and the next entry or selection reads the index again. This
     * mirrors menu_instrumentIndexLoadComplete()'s failure branch; no
     * overlay is added, so the page behaves as before apart from the names.
     * A read cancelled by a type step was already cleared by filesystem, so
     * clearing again is harmless.
     * Inputs: index_ok. Output: an untagged cache.
     * Affiliates: filesystem_prepareLibraryNameCache(),
     * filesystem_finishCancelledBrowseRead().
     */
    if (!index_ok)
        filesystem_clearNameCache();
    continue_bank_preview = (uint8_t)(
        index_ok &&
        (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
        !menu_instrumentLoadActive &&
        menu_saveOptions.what == SAVE_TYPE_BANK &&
        filesystem_libraryNameCacheLoaded(FS_LIBRARY_INDEX_BANK));
    if (index_ok &&
        menu_activePage == LOAD_PAGE &&
        !menu_instrumentLoadActive &&
        (menu_saveOptions.what == SAVE_TYPE_KIT ||
         menu_saveOptions.what == SAVE_TYPE_KIT_MORPH)) {
        memcpy(preset_currentName,
               filesystem_kitSlotName(
                   menu_currentPresetNr[menu_saveOptions.what]),
               8u);
    }
    if (index_ok && menu_loadSaveSlotIndexReady()) {
        uint8_t what = menu_saveOptions.what;
        uint16_t slot = menu_currentPresetNr[what];

        /*
         * Show the Save page's slot name when the index lands (S090 P3,
         * C1-1).
         *
         * What: on the Save page, copies the current slot's name for
         * Scene/Bank/Pattern into preset_currentName, the buffer that page
         * paints.
         * Why: only a number turn made this copy
         * (menu_requestCurrentLoadSaveSelection(), Scene/Bank/Pattern
         * branch), so after entry or a type step the Save page showed blanks
         * or the previous name until the encoder moved (SD_CARD_TEST_3
         * defect 1). The copy is the same one the number path makes, so the
         * page shows what a turn would show. The Load page paints these
         * types from the cache directly. Kit/KitMrp Save is untouched: its
         * field is seeded from the resident Kit row by design.
         * Inputs: the now-resident index and the shown slot.
         * Outputs: preset_currentName (Save page only).
         */
        if (menu_activePage == SAVE_PAGE) {
            if (what == SAVE_TYPE_SCENE)
                memcpy(preset_currentName,
                       filesystem_sceneSlotName(slot), 8u);
            else if (what == SAVE_TYPE_BANK)
                memcpy(preset_currentName,
                       filesystem_bankSlotName(slot), 8u);
            else
                memcpy(preset_currentName,
                       filesystem_patternSlotName(slot), 8u);
        }
        /*
         * Retire the retry this read satisfies (S090 P3, C1-2).
         *
         * What: clears the deferred selection request.
         * Why: a number turn admitted during the read re-requested the
         * selection, was refused while busy and left this retry. The read
         * that just landed is the read it wanted; running the retry after the
         * repaint would redo the selection and, for Bank, post a second child
         * preview (continue_bank_preview below already posts one).
         */
        menu_deferSelectionRequest = 0u;
    }
    menu_storageBusy = 0u;
    if (continue_bank_preview) {
        /*
         * Serialize root-index readiness into child-mask readiness.
         *
         * Input: the newly resident Bank index and unchanged highlighted slot.
         * Output: the number and name are shown now; the preview runs without
         * holding the Menu input gate (Bank slot scroll rule), with the LEDs
         * dark and OK refused until its masks are valid for the shown slot.
         */
        menu_requestBankChildPreview(
            menu_currentPresetNr[SAVE_TYPE_BANK]);
    }
    menu_repaintAll();
}

static void menu_sceneResidentNameLoaded(void)
{
    uint8_t name_ok = (uint8_t)(filesystem_status() == FS_STATUS_DONE);
    /*
     * Finish the single-name Scene-menu entry read.
     *
     * Inputs: completed HCNAMES request and the source Scene captured in
     * menu_sceneResidentNameScratchScene. Output: one copied eight-cell name,
     * then the ordinary `/Scene/.hcindex` load begins so number scrolling uses
     * the normal shared cache. The copy must precede that request because the
     * index intentionally disposes the HCNAMES cache. Affiliates: Save editor
     * seeding and filesystem_residentSceneName().
     */
    filesystem_ack();
    if (!name_ok ||
        menu_sceneResidentNameScratchScene >= 16u) {
        menu_storageBusy = 0u;
        menu_showFilesystemErrorOverlay();
        return;
    }
    if (menu_pendingPageSwitch != MENU_PENDING_PAGE_NONE) {
        /* The queued exit supersedes the follow-on Scene index request. */
        menu_storageBusy = 0u;
        return;
    }
    filesystem_setIdentityName(
        FS_IDENTITY_SCENE_ROW,
        filesystem_residentSceneName(menu_sceneResidentNameScratchScene));
    menu_requestSceneIndexAfterName();
}

/*
 * Load the Scene browser index after the Scene identity row is set.
 *
 * What: clears the shared name cache, takes the Menu storage gate and posts
 * the `/Scene/.hcindex` load; a refusal releases the gate and defers.
 * Why: one tail shared by the HCNAMES entry read (resident Scenes) and the
 * Scene 17 capture path (D29), so both enter the Scene browser identically.
 * Inputs: none (FS_IDENTITY_SCENE_ROW already set).
 * Outputs: menu_storageBusy, index request or deferral.
 * Accessors: menu_sceneResidentNameLoaded(), menu_requestSceneEntryName().
 * Affiliates: filesystem_requestLoadSceneIndex(),
 * menu_libraryIndexLoadComplete().
 */
static void menu_requestSceneIndexAfterName(void)
{
    filesystem_clearNameCache();
    menu_storageBusy = 1u;
    menu_selectionGenerationSnapshot = menu_selectionGeneration;
    if (!filesystem_requestLoadSceneIndex(menu_libraryIndexLoadComplete)) {
        menu_storageBusy = 0u;
        menu_deferSelectionRequest = 1u;
    }
}

static void menu_requestSceneEntryName(void)
{
    /*
     * Enter top-level Scene Load/Save with one HCNAMES name, not sixteen.
     *
     * Inputs: Menu's current source Scene. Output: a foreground async read of
     * root `/.hcnames`; its callback copies one row and restores the normal
     * Scene browser index. This uses nine bytes of Menu scratch in place of
     * the removed 16-by-9 SceneData mirror, and it deliberately does not
     * traverse the root Scene directory one row at a time.
     */
    /*
     * Refuse early and non-destructively while the facade is busy.
     *
     * This is the Scene twin of the guard in menu_requestResidentNameScratch()
     * and exists for the same two reasons, both of which bite harder here
     * because this path emits no trace record of its own — a livelock on the
     * Scene page is completely invisible in `asavetrc.bin`, which is exactly
     * what a reported Load:[Scene] freeze looked like.
     *
     * First: the request below is certain to be refused while another owner
     * holds the facade, and the refusal arms menu_deferSelectionRequest, which
     * the poll loop would re-dispatch straight back here — one full retry per
     * foreground pass, with no repaint, for as long as the other owner runs.
     *
     * Second, and worse: filesystem_clearNameCache() is a *direct* call that
     * bypasses facade arbitration entirely, and the AutoSave writer reads
     * fs_list_cache_name as a live data source while serializing its record
     * (autosave_formatInitialChunk() in both the ensure and the runtime drain).
     * Clearing the cache underneath an in-flight AutoSave transaction feeds it
     * a torn buffer. The writer's page guard only blocks *admission* while the
     * user is on Load/Save; nothing stops Menu from yanking the cache out from
     * under a transaction that was admitted before the page was entered.
     * Checking busy first closes that window for this caller.
     *
     * Input: filesystem_status() before any state is touched. Output: the
     * coalesced deferred retry is armed; the scratch Scene, the shared name
     * cache, and the storage gate are all left untouched.
     * See S054_KIT_LOAD_FREEZE_FIX.md.
     */
    if (filesystem_status() == FS_STATUS_BUSY) {
        menu_deferSelectionRequest = 1u;
        return;
    }
    /*
     * Scene Save: flush rows owed for other Scenes first (A3). Scene Save
     * reseeds the identity block from its source at request time, so rows
     * left dirty by an earlier Scene Load into another Scene must be written
     * before then.
     */
    if (menu_activePage == SAVE_PAGE &&
        menu_flushForeignNameRows(menu_loadSaveSourceScene))
        return;
    /*
     * Scene 17 takes its Scene name from the capture (S082 P1 D29).
     *
     * What: for source Scene 16 while Scene 17 exists, the Scene identity row
     * is set from the capture and the Scene index is loaded directly; no
     * HCNAMES read is posted.
     * Why: HCNAMES has no Scene 17 row; the read's completion refuses index
     * 16 with the error overlay, which blocked Scene Save from 17 (D15).
     * Inputs: menu_loadSaveSourceScene, scene_backgroundExists().
     * Outputs: FS_IDENTITY_SCENE_ROW, Scene index request.
     * Accessors: Scene Load/Save entry.
     * Affiliates: filesystem_residentSceneName(16),
     * menu_requestSceneIndexAfterName().
     */
    if (menu_loadSaveSourceScene == SCENE_BACKGROUND_INDEX &&
        scene_backgroundExists()) {
        menu_sceneResidentNameScratchScene = SCENE_BACKGROUND_INDEX;
        filesystem_setIdentityName(
            FS_IDENTITY_SCENE_ROW,
            filesystem_residentSceneName(SCENE_BACKGROUND_INDEX));
        menu_requestSceneIndexAfterName();
        return;
    }
    menu_sceneResidentNameScratchScene = menu_loadSaveSourceScene;
    filesystem_clearNameCache();
    menu_storageBusy = 1u;
    menu_selectionGenerationSnapshot = menu_selectionGeneration;
    if (!filesystem_requestLoadResidentSceneName(
            menu_sceneResidentNameScratchScene,
            menu_sceneResidentNameLoaded)) {
        menu_storageBusy = 0u;
        menu_deferSelectionRequest = 1u;
    }
}

static void menu_requestLibraryIndexLoad(uint8_t what)
{
    fs_library_index_kind_t kind;
    bool requested;
    uint8_t prior_busy;

    /*
     * Request the only index that can supply the current top-level row.
     *
     * Inputs: SAVE_TYPE_KIT, SAVE_TYPE_KIT_MORPH, SAVE_TYPE_SCENE,
     * SAVE_TYPE_BANK, or SAVE_TYPE_PATTERN. Output: Kit/KitMrp enters the
     * seven-name session, reading
     * HCNAMES once and then loading `/Kit/.hcindex`; every later load in that
     * session uses the retained index without another resident-file traversal.
     * Scene and Bank directly replace the shared cache with their own index. A
     * busy filesystem is retried through Menu's existing deferred path.
     */
    if (what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH) {
        menu_requestKitEntryNames();
        return;
    }
    if (what == SAVE_TYPE_SCENE) {
        menu_requestSceneEntryName();
        return;
    }
    if (what == SAVE_TYPE_PATTERN) {
        kind = FS_LIBRARY_INDEX_PATTERN;
    } else {
        kind = (what == SAVE_TYPE_BANK)
            ? FS_LIBRARY_INDEX_BANK : FS_LIBRARY_INDEX_KIT;
    }
    /*
     * Refuse non-destructively while the facade is busy (S090 P1, item 7).
     *
     * What: arm the deferred retry before touching the generation snapshot,
     * the cache or menu_storageBusy.
     * Why: a type step may now arrive while an older index read runs. Keeping
     * the snapshot unchanged lets that read's completion recognise itself as
     * stale (menu_libraryIndexLoadComplete()'s coordinate check), so it clears
     * the cache, releases input and keeps the retry, instead of being taken
     * for the current request.
     */
    if (filesystem_status() == FS_STATUS_BUSY) {
        menu_deferSelectionRequest = 1u;
        return;
    }
    menu_selectionGenerationSnapshot = menu_selectionGeneration;
    filesystem_clearNameCache();
    prior_busy = menu_storageBusy;
    menu_storageBusy = 1u;
    /*
     * All numbered-root browser entries use the same read-only index request.
     *
     * Inputs: the kind selected above and the common entry callback. Output:
     * one slot-preserving cache replacement; no root scan or index rewrite.
     * Scene's HCNAMES entry branch and Kit's combined name session still
     * perform their required preparation before reaching this common loader.
     */
    requested = filesystem_requestReloadLibraryIndex(
        kind, menu_libraryIndexLoadComplete);
    if (!requested) {
        /*
         * Release the input gate that the refused request never earned.
         *
         * Identical hazard to menu_requestInstrumentIndexLoad(): menu_storageBusy
         * was raised above expecting acceptance, and the deferred retry armed
         * below is dispatched only while `!menu_storageBusy`. Leaving it raised
         * strands the top-level Kit/Bank browser permanently — no retry, no
         * overlay, no trace. This is reachable whenever another owner (most
         * often the AutoSave parameter drain) holds the facade at the moment
         * the user enters or re-enters the page.
         */
        /*
         * Restore the busy gate to its prior owner (S082 review F3).
         *
         * What: a refused request returns menu_storageBusy to the value it had
         * before this function raised it, instead of forcing zero. Why: the
         * flag can be owned by another in-flight request or an Instrument
         * apply; clearing it here released that owner's input gate while its
         * work was still running. Inputs: prior_busy. Output: unchanged gate
         * ownership on refusal.
         */
        menu_storageBusy = prior_busy;
        menu_deferSelectionRequest = 1u;
    }
}

/* Refresh the Save page's resident display after a Kit/Scene/Bank/Pattern save.
 *
 * What: copies the name from the just-rebuilt shared `.hcindex` cache into
 * preset_currentName for the slot that remains selected on the Save page.
 * Why: Save-page rendering uses preset_currentName while the save is being
 * edited; the Save-owned physical rebuild updates the shared cache but does
 * not update that UI buffer. Clearing the cache here would also make the
 * current slot appear stale or empty until the user changed type and
 * re-entered it. Pure Loads never use this helper: they read the unchanged
 * index only after runtime apply.
 * Inputs: completed Kit, KitMrp, root Scene, root Bank, or root Pattern save and the unchanged menu
 * slot. Output: the current Save type/slot stays selected and its visible name
 * matches the newly durable directory. Instrument and other saves do not use
 * this path because their name cache/domain has different lifecycle rules.
 */
static void menu_refreshSavedLibraryName(uint8_t completed_op)
{
    uint8_t what = (completed_op == PRESET_OP_SCENE_SAVE)
        ? SAVE_TYPE_SCENE
        : (completed_op == PRESET_OP_BANK_SAVE)
            ? SAVE_TYPE_BANK
            : (completed_op == PRESET_OP_PATTERN_SAVE)
                ? SAVE_TYPE_PATTERN
            : (completed_op == PRESET_OP_KIT_MORPH_SAVE)
                ? SAVE_TYPE_KIT_MORPH : SAVE_TYPE_KIT;
    uint16_t slot = menu_currentPresetNr[what];
    const char *name = NULL;

    if (what == SAVE_TYPE_SCENE) {
        if (filesystem_sceneSlotExists(slot))
            name = filesystem_sceneSlotName(slot);
    } else if (what == SAVE_TYPE_BANK) {
        if (filesystem_bankSlotExists(slot))
            name = filesystem_bankSlotName(slot);
    } else if (what == SAVE_TYPE_PATTERN) {
        if (filesystem_patternSlotExists(slot))
            name = filesystem_patternSlotName(slot);
    } else if (filesystem_kitSlotExists(slot)) {
        name = filesystem_kitSlotName(slot);
    }
    if (name)
        memcpy(preset_currentName, name, 8u);
}

/*
 * Publish the completed Bank child preview for either Bank page (S082 B2.8).
 *
 * What: publishes the completed preview's present and content masks for the
 * still-shown Bank slot on either Bank page, then repaints LEDs.
 * Why: the selection is now independent of the source (S7); the preview only
 * feeds LEDs and the operation masks. Inputs: filesystem result, requested
 * slot, page. Outputs: preview triple + content mask, LEDs. Accessors:
 * filesystem completion callback. Affiliates: menu_refreshLoadSceneLeds(),
 * menu_bankOperationMasks().
 */
static void menu_bankLoadPreviewComplete(void)
{
    uint16_t slot = menu_currentPresetNr[SAVE_TYPE_BANK];
    uint8_t preview_ok = (uint8_t)(filesystem_status() == FS_STATUS_DONE);
    uint8_t coordinate_current = (uint8_t)(
        menu_selectionGenerationSnapshot == menu_selectionGeneration);

    filesystem_ack();
    /*
     * The preview never owns menu_storageBusy (Bank slot scroll), so its
     * completion must not release a gate another request holds. A cancelled
     * scan finishes ERROR (!preview_ok) and is discarded below; the retry that
     * the newer selection armed then serves the slot now on screen.
     */
    if (!coordinate_current) {
        menu_bankLoadPreviewValid = 0u;
        menu_deferSelectionRequest = 1u;
        menu_deferSelectionLoadKit = 0u;
        menu_refreshLoadSceneLeds();
        return;
    }
    if ((menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) ||
        menu_instrumentLoadActive ||
        menu_saveOptions.what != SAVE_TYPE_BANK ||
        menu_bankLoadPreviewSlot != slot ||
        !preview_ok) {
        menu_repaintAll();
        return;
    }
    menu_bankLoadPreviewMask = filesystem_bankChildSceneMask();
    menu_bankPreviewContentMask = filesystem_bankChildContentMask();
    menu_bankLoadPreviewValid = 1u;
    menu_refreshLoadSceneLeds();
    menu_repaintAll();
}

/*
 * Request the child preview for the highlighted Bank slot (Load source or Save
 * slot).
 *
 * What: clears preview validity so stale LEDs disappear, then posts the
 * filesystem child scan (presence + content). A missing root slot publishes
 * empty masks at once. On Load, moving to a different source slot resets the
 * selection and Merge (B8); on Save the selection is kept across slot moves (B7).
 * Why: both Bank pages need the slot's content (Load normal view, Save held
 * view), and Bank OK must be gated until the source masks are valid.
 *
 * Bank slot scroll rule (user, repeated 2026-10-19): number -> name -> LED
 * preview, each asynchronous and each disposed by the next selection. The
 * number and the name (from the resident Bank index) are already shown when
 * this runs; the LEDs go dark here until the scan completes. The scan does
 * NOT take menu_storageBusy: the encoder and pots stay live while it runs, and
 * the next turn cancels it (filesystem_cancelScanBankScenes()). While a
 * cancelled scan unwinds, this request is deferred and re-served for the
 * latest slot as soon as the facade is free. Bank OK is still gated by
 * menu_bankLoadPreviewValid for the shown slot.
 * Inputs: zero-based Bank slot, page.
 * Outputs: preview triple + content mask invalidated; scan started, or a
 * cancel plus one deferred retry.
 * Accessors: menu_requestCurrentLoadSaveSelection(), menu_libraryIndexLoadComplete().
 * Affiliates: filesystem_requestScanBankScenes(), filesystem_scanBankScenesRunning(),
 * filesystem_cancelScanBankScenes(), menu_bankLoadPreviewComplete().
 */
static void menu_requestBankChildPreview(uint16_t slot)
{
    menu_selectionGenerationSnapshot = menu_selectionGeneration;
    if (menu_activePage == LOAD_PAGE &&
        menu_bankLoadPreviewSlot != slot)
        menu_resetLoadSaveSceneSelection();
    menu_bankLoadPreviewSlot = slot;
    menu_bankLoadPreviewMask = 0u;
    menu_bankPreviewContentMask = 0u;
    menu_bankLoadPreviewValid = 0u;
    if (filesystem_scanBankScenesRunning()) {
        /* Dispose the old slot's scan; serve this slot once it unwinds. */
        filesystem_cancelScanBankScenes();
        menu_deferSelectionRequest = 1u;
        menu_refreshLoadSceneLeds();
        return;
    }
    if (!filesystem_bankSlotExists(slot)) {
        menu_bankLoadPreviewValid = 1u;
        menu_refreshLoadSceneLeds();
        return;
    }
    if (!filesystem_requestScanBankScenes(slot,
                                          menu_bankLoadPreviewComplete))
        menu_deferSelectionRequest = 1u;
    menu_refreshLoadSceneLeds();
}

static void menu_instrumentLoadClampIndex(void)
{
    uint16_t count = filesystem_instrumentCount(menu_instrumentLoadType);

    /*
     * Clamp the per-type Instrument Load browser index.
     *
     * Inputs: current selected type and cached index for that type. Output:
     * index is valid for the current filesystem cache, or zero when the list is
     * empty. This lives in Menu because Menu owns browser state while
     * filesystem owns only the immutable scan result.
     */
    if (menu_instrumentLoadType >= INSTRUMENT_TYPE_UNKNOWN)
        menu_instrumentLoadType = INSTRUMENT_TYPE_DRM;
    if (count == 0u) {
        menu_instrumentLoadIndex[menu_instrumentLoadType] = 0u;
        return;
    }
    if (menu_instrumentLoadIndex[menu_instrumentLoadType] >= count)
        menu_instrumentLoadIndex[menu_instrumentLoadType] =
            count - 1u;
}

static void menu_instrumentLoadRequestSelection(void)
{
    uint16_t count;
    uint16_t index;
    uint8_t accepted;

    /*
     * Immediately load the selected Instrument/ file.
     *
     * Inputs: destination Scene/slot, selected type, morph-row flag, and
     * per-type browser index from Menu state. Output: normal rows replace the
     * destination slot; the morph row copies the staged file's normal endpoint
     * into the current slot's morph endpoint. Empty lists do not start a
     * request, and Preset still validates the same-type rule before accepting
     * an InstrumentMrp request. The renderer derives the selected `.hcindex`
     * name directly during payload I/O; HCNAMES remains the post-commit
     * resident register and is not overwritten on this preview path.
    */
    menu_deferSelectionRequest = 0u;
    if (menu_storageBusy || preset_getStatus() != PRESET_IDLE) {
        /* Keep the current Preset request immutable; the latest row is
         * re-posted after its safe completion boundary. */
        menu_deferSelectionRequest = 1u;
        menu_deferSelectionLoadKit = 0u;
        menu_repaintAll();
        return;
    }
    menu_instrumentLoadClampIndex();
    count = filesystem_instrumentCount(menu_instrumentLoadType);
    if (count == 0u)
        return;
    index = menu_instrumentLoadIndex[menu_instrumentLoadType];
    menu_repaintAll();
    accepted = (uint8_t)(
        (menu_instrumentLoadMorphMode &&
         preset_loadInstrumentMorph(menu_instrumentLoadScene,
                                    menu_instrumentLoadSlot,
                                    menu_instrumentLoadType,
                                    index)) ||
        (!menu_instrumentLoadMorphMode &&
         preset_loadInstrumentForScenes(menu_kitLoadSceneMask,
                                        menu_instrumentLoadSlot,
                                        menu_instrumentLoadType,
                                        index)));
    if (accepted) {
        /*
         * Keep storage coordinates immutable but leave plain number turns
         * available through menu_parseEncoder(). The LCD already shows the
         * selected typed-index name. During ordinary payload/apply work that
         * index remains resident and later turns repaint immediately. Only an
         * entry/exit cache handoff can blank a desired row; the coalesced retry
         * receives its name when the typed index is restored.
         */
        /* The explicit pre-request repaint above already queued the selected
         * number and `.hcindex` name before storage became busy. */
        menu_selectionGenerationSnapshot = menu_selectionGeneration;
    } else {
        /* A transiently busy filesystem retains the latest desired number for
         * the existing deferred retry path instead of losing the encoder turn. */
        menu_deferSelectionRequest = 1u;
    }
}

/*
 * Test a candidate Instrument type against every destination Scene.
 *
 * What: nonzero only when the type is selectable for the voice slot in the
 * browsed Scene and in every Scene of the destination mask.
 * Why: a `chg` commit loads into every selected Scene; the Advanced-type
 * limit (at most two) can differ per Scene, so a type legal in the browsed
 * Scene could silently mix types across the mask (Q20: refuse instead).
 * Skipping such types in the type list is the refusal.
 * Inputs: type, menu_kitLoadSceneMask, menu_instrumentLoadScene/Slot.
 * Outputs: boolean.
 * Accessors: menu_instrumentLoadStepType().
 * Affiliates: instrumentManager_typeSelectableForSceneSlot(),
 * preset_loadInstrumentForScenes().
 */
static uint8_t menu_instrumentTypeSelectableForMask(instrument_type_t type)
{
    uint8_t scene_index;

    for (scene_index = 0u; scene_index < SCENE_COUNT && scene_index < 16u;
         scene_index++) {
        if ((menu_kitLoadSceneMask & (uint16_t)(1u << scene_index)) != 0u &&
            !instrumentManager_typeSelectableForSceneSlot(
                scene_index, menu_instrumentLoadSlot, type))
            return 0u;
    }
    return instrumentManager_typeSelectableForSceneSlot(
        menu_instrumentLoadScene, menu_instrumentLoadSlot, type);
}

/*
 * Commit a `chg` row: load row 000 of the newly selected type.
 *
 * What: converts the lower row to POOL index 0 and posts the ordinary
 * Instrument Load (or the coalesced retry while storage is busy). The slot's
 * type changes when the load commits; menu_tickInstrumentApply() then ends
 * the `kit` row for the session (A2.8).
 * Why: one commit path for the click and the positive turn (Q17), reusing the
 * proven pool-load transaction (clear modulation owners, image replace,
 * rebind) instead of a second loader.
 * Inputs: menu_instrumentLoadType, destination mask/slot, storage state.
 * Outputs: source/shown state; a Preset request or menu_deferSelectionRequest.
 * Accessors: A2.5(a), A2.7.
 * Affiliates: menu_instrumentLoadRequestSelection(),
 * preset_loadInstrumentForScenes(), menu_pollPresetStatus() deferred retry.
 */
static void menu_instrumentLoadCommitChange(void)
{
    menu_selectionGeneration++;
    menu_instrumentLoadSource = MENU_INSTRUMENT_SOURCE_POOL;
    menu_instrumentLoadShownType = menu_instrumentLoadType;
    menu_instrumentLoadShownIndex = 0u;
    menu_instrumentLoadIndex[menu_instrumentLoadType] = 0u;
    if (menu_storageBusy)
        menu_deferSelectionRequest = 1u;
    else
        menu_instrumentLoadRequestSelection();
}

static void menu_instrumentLoadRefreshBaseType(uint8_t preserve_selected_type)
{
    const kit_instrument_slot_t *slot =
        scene_instrumentSlotConst(menu_instrumentLoadScene,
                                  menu_instrumentLoadSlot);
    instrument_type_t previous_type = menu_instrumentLoadType;

    /*
     * Refresh the InstrumentMrp base type from the destination slot.
     *
     * Inputs: current destination Scene/slot and whether a normal selected type
     * should be preserved when it remains legal. Output: baseType always
     * follows the resident slot type, because the only morph row allowed is the
     * currently loaded instrument type. If the selected normal type is no
     * longer valid for the destination, the browser falls back to baseType and
     * clears morph mode.
     */
    menu_instrumentLoadBaseType = slot ? slot->type : INSTRUMENT_TYPE_DRM;
    if (!instrumentManager_typeSelectableForSceneSlot(
            menu_instrumentLoadScene, menu_instrumentLoadSlot,
            menu_instrumentLoadBaseType)) {
        menu_instrumentLoadBaseType = INSTRUMENT_TYPE_DRM;
    }
    if (preserve_selected_type && !menu_instrumentLoadMorphMode &&
        instrumentManager_typeSelectableForSceneSlot(
            menu_instrumentLoadScene, menu_instrumentLoadSlot,
            previous_type)) {
        menu_instrumentLoadType = previous_type;
    } else {
        menu_instrumentLoadType = menu_instrumentLoadBaseType;
        menu_instrumentLoadMorphMode = 0u;
    }
    menu_instrumentLoadClampIndex();
}

static void menu_instrumentLoadCopyTypeLabel(char *dest)
{
    char label[9];
    const char *base_label = instrumentManager_typeDisplayLabel(
        menu_instrumentLoadType);

    /*
     * Build the fixed eight-character Load label used by the LCD.
     *
     * What:       normal rows show the instrument type label, padded to 8.
     *             The morph row shows at most 5 characters of the label
     *             followed by "Mrp": "DrumMrp ", "HiHatMrp", "CymbaMrp",
     *             "AlkalMrp".
     * Why:        S093 P4: with a fifth type (and more to come) the label
     *             length is not bounded by the four originals. Before, "Mrp"
     *             was appended only where it fitted: Cymbal showed "CymbalMr"
     *             and an 8-character label such as "Alkaline" would show no
     *             Mrp at all, identical to its normal row. Padding and
     *             truncation live here so repaint cannot resize or corrupt the
     *             LCD field.
     * Inputs:     menu_instrumentLoadType, menu_instrumentLoadMorphMode.
     * Outputs:    dest[0..7].
     * Affiliates: instrumentManager_typeDisplayLabel(); FILESYSTEM_SPEC.md
     *             l. 268 (`<Type>Mrp`).
     */
    menu_copyPaddedField(label, base_label, 8u);
    if (menu_instrumentLoadMorphMode) {
        uint8_t len = 0u;
        /* the label's own length (padding is spaces) */
        while (len < 8u && label[len] != ' ')
            len++;
        /* keep room for the three-character suffix */
        if (len > 5u)
            len = 5u;
        label[len++] = 'M';
        label[len++] = 'r';
        label[len++] = 'p';
        while (len < 8u)
            label[len++] = ' ';
        label[8] = '\0';
    }
    memcpy(dest, label, 8u);
}

static void menu_instrumentLoadStepType(int8_t inc)
{
    uint8_t registry_count = instrumentManager_registryCount();
    uint8_t current_index = 0u;
    uint8_t i;
    int8_t direction = (inc < 0) ? -1 : 1;
    /* S090 item 7: the type before this step, to tell a real type change
     * (which disposes a running index read) from a Morph toggle. */
    instrument_type_t previous_type = menu_instrumentLoadType;

    /*
     * Step through the logical Instrument Load type list.
     *
     * Inputs: signed encoder direction, current destination slot, and captured
     * base type. Output: selectable normal instrument types still follow the
     * registry order, but one extra morph row is inserted immediately after the
     * resident destination type. Other types do not expose "...Mrp" because a
     * mismatched morph load is explicitly a no-change operation.
     */
    if (registry_count == 0u || inc == 0)
        return;
    if (inc > 0 && !menu_instrumentLoadMorphMode &&
        menu_instrumentLoadType == menu_instrumentLoadBaseType) {
        /* Changing normal Load to the same-type Morph row is a declared
         * preview boundary: discard the normal-image restore snapshot and
         * capture only the current Morph endpoint cells for the new `kit`
         * restore semantics. */
        menu_invalidateInstrumentLoadTemp();
        menu_instrumentLoadMorphMode = 1u;
        menu_selectionGeneration++;
        if (menu_residentNameDirtySceneMask != 0u &&
            menu_endResidentNameScratchSession())
            return;
        menu_requestInstrumentEntryNames();
        return;
    }
    if (inc < 0 && menu_instrumentLoadMorphMode) {
        /* Returning from Morph to normal is likewise not a continuation of
         * the original normal-load preview; a Morph operation may have changed
         * endpoint data, so the old reversible image must not be reused. Start
         * a fresh normal snapshot before exposing the normal `kit` row again. */
        menu_invalidateInstrumentLoadTemp();
        menu_instrumentLoadMorphMode = 0u;
        menu_selectionGeneration++;
        if (menu_residentNameDirtySceneMask != 0u &&
            menu_endResidentNameScratchSession())
            return;
        menu_requestInstrumentEntryNames();
        return;
    }
    for (i = 0u; i < registry_count; i++) {
        const instrument_registry_entry_t *entry =
            instrumentManager_registryEntryAt(i);
        if (entry && entry->type == menu_instrumentLoadType) {
            current_index = i;
            break;
        }
    }

    for (i = 0u; i < registry_count; i++) {
        uint8_t next_index;
        const instrument_registry_entry_t *entry;
        if (direction > 0)
            next_index = (uint8_t)((current_index + 1u + i) % registry_count);
        else
            next_index = (uint8_t)((current_index + registry_count - 1u - i) %
                                   registry_count);
        entry = instrumentManager_registryEntryAt(next_index);
        if (entry &&
            menu_instrumentTypeSelectableForMask(entry->type)) {
            /*
             * A type step chooses the lower-row source; it no longer ends the preview.
             *
             * What: a normal type other than the slot's resident type shows `chg`
             * (row 000 of that type, loaded only on commit); the resident type shows the
             * `kit` row again when the session snapshot still exists, otherwise the pool
             * row the slot now holds.
             * Why: the old code invalidated the `kit` snapshot here while the renderer
             * still printed `kit <old name>`, and a negative turn then restored a snapshot
             * that no longer existed (S082 item 2). Stepping types is browsing; only a
             * committed type change ends the `kit` row (Q18, Q19).
             * Inputs: selected registry entry, menu_instrumentLoadBaseType, Morph mode,
             * snapshot state.
             * Outputs: menu_instrumentLoadType, menu_instrumentLoadSource,
             * menu_instrumentLoadShownType/Index, then the existing typed-index request.
             * Accessors: lower-row and type-row encoder handling in
             * menu_handleLoadSaveMenu().
             * Affiliates: menu_instrumentTypeSelectableForMask(),
             * menu_instrumentLoadKitRowAvailable(), menu_requestInstrumentIndexLoad(),
             * menu_restoreInstrumentLoadTemp() (type-matched restore guard),
             * menu_instrumentKitRestorePending (S054).
             */
            menu_instrumentLoadType = entry->type;
            menu_instrumentLoadMorphMode =
                (uint8_t)(direction < 0 &&
                          entry->type == menu_instrumentLoadBaseType);
            if (!menu_instrumentLoadMorphMode &&
                entry->type != menu_instrumentLoadBaseType) {
                menu_instrumentLoadSource = MENU_INSTRUMENT_SOURCE_CHANGE;
                menu_instrumentLoadShownType = entry->type;
                menu_instrumentLoadShownIndex = 0u;
            } else if (menu_instrumentLoadKitRowAvailable()) {
                menu_instrumentLoadSource = MENU_INSTRUMENT_SOURCE_KIT;
                menu_instrumentLoadShownType = entry->type;
            } else {
                menu_instrumentLoadSource = MENU_INSTRUMENT_SOURCE_POOL;
                menu_instrumentLoadShownType = entry->type;
            }
            menu_selectionGeneration++;
            /*
             * Dispose the index read for the type just left (S090 item 7).
             *
             * What: a step to another type asks a running `.hcindex` read to
             * stop at its next safe phase (it finishes ERROR with the cache
             * cleared, and its completion retires it quietly).
             * Why: only the type the user settles on needs its list; reading
             * each type passed over cost a full read per step. A step that
             * lands on the same type (Morph toggle) keeps the read, because
             * its result is still the one needed.
             * Affiliates: filesystem_cancelBrowseRead(),
             * menu_instrumentIndexLoadComplete().
             */
            if (menu_instrumentLoadType != previous_type)
                filesystem_cancelBrowseRead();
            if (menu_residentNameDirtySceneMask != 0u &&
                menu_endResidentNameScratchSession())
                return;
            menu_instrumentLoadClampIndex();
            if (menu_instrumentLoadMorphMode)
                menu_requestInstrumentEntryNames();
            else
                menu_requestInstrumentIndexLoad(menu_instrumentLoadType);
            return;
        }
    }
}

/* S099 P2: defined with the Load/Save click bookkeeping below (S097 P3). */
static void menu_loadSaveDropClick(uint8_t outcome);
static void menu_loadSaveTraceClick(uint8_t outcome);
static uint8_t menu_loadSaveOkRowHoldable(void);

static void menu_instrumentSaveRequestSelection(void)
{
    uint8_t accepted;

    /*
     * Start one root Instrument Save from nested Save mode.
     *
     * Inputs are copied by Preset/filesystem at request acceptance time: source
     * Scene, source voice slot, the Normal/Morph projection selector, and the
     * editable eight-character stem. Output is menu_storageBusy only when the
     * async request was accepted, so failed validation leaves the menu
     * interactive instead of getting stuck.
     *
     * Affiliates: preset_saveInstrument() writes the normal endpoint image,
     * while preset_saveInstrumentMorph() writes the current interpolated Morph
     * endpoint into both [params] and [morph].
     */
    accepted = menu_instrumentLoadMorphMode
        ? preset_saveInstrumentMorph(menu_instrumentLoadScene,
                                     menu_instrumentLoadSlot,
                                     menu_instrumentSaveName)
        : preset_saveInstrument(menu_instrumentLoadScene,
                                menu_instrumentLoadSlot,
                                menu_instrumentSaveName);
    if (accepted) {
        menu_beginLoadSaveCommand();
        menu_loadSaveTraceClick(MENU_LS_CLICK_ACCEPTED);
    } else {
        /*
         * A refused root Instrument Save (S099 P2, the device report: OK
         * "froze" the Instrument Save page).
         *
         * What:       restores the click's edit-mode toggle and holds the
         *             press for replay (menu_loadSaveRetryOk() calls
         *             menu_handleLoadSaveMenu() again once storage and
         *             Preset are idle, up to MENU_LS_OK_ATTEMPTS times), as
         *             the top-level Load/Save OK rows have done since S097 P3.
         * Why:        filesystem_requestSaveInstrumentMode() refuses while the
         *             filesystem is busy (a trace flush, an AutoSave drain, a
         *             name read). Before this the refusal was silent and the
         *             toggled flag left the OK row in edit mode, where the
         *             encoder does nothing: the page looked frozen until a
         *             mode change, and no save was ever requested.
         */
        menu_loadSaveDropClick(MENU_LS_CLICK_REFUSED);
        if (menu_loadSaveOkRowHoldable())
            menu_loadSaveOkRetry = MENU_LS_OK_ATTEMPTS;
    }
}

static uint8_t menu_instrumentSaveStepSelectionState(uint8_t state,
                                                     int8_t inc)
{
    /*
     * Move the nested Instrument Save selection cursor over visible fields.
     *
     * What: Skips SAVE_STATE_EDIT_PRESET_NR, which is a valid top-level
     * Load/Save row but has no meaning in root Instrument Save.
     *
     * Why: Instrument Save has only three selectable regions: the top
     * Normal/Mrp projection row, the eight filename characters, and OK/OW.
     * Letting selection movement pass through the hidden preset-number state
     * makes the type row feel unreachable and leaves the LCD without a cursor
     * for one encoder detent.
     *
     * Inputs: current save state and signed encoder delta while edit mode is
     * off. Output: the next visible Instrument Save state, clamped at both
     * ends. Affiliates/clients: menu_handleLoadSaveMenu(),
     * menu_repaintLoadSavePage(), menu_loadInstrumentVoicePressed().
     */
    if (inc < 0) {
        if (state == SAVE_STATE_OK)
            return SAVE_STATE_EDIT_NAME8;
        if (state > SAVE_STATE_EDIT_NAME1 &&
            state <= SAVE_STATE_EDIT_NAME8)
            return (uint8_t)(state - 1u);
        return SAVE_STATE_EDIT_TYPE;
    }
    if (inc > 0) {
        if (state == SAVE_STATE_EDIT_TYPE)
            return SAVE_STATE_EDIT_NAME1;
        if (state >= SAVE_STATE_EDIT_NAME1 &&
            state < SAVE_STATE_EDIT_NAME8)
            return (uint8_t)(state + 1u);
        if (state == SAVE_STATE_EDIT_NAME8)
            return SAVE_STATE_OK;
    }
    return state;
}

uint8_t menu_loadInstrumentIsActive(void)
{
    return menu_instrumentLoadActive;
}

static uint16_t menu_residentPresentSceneMask(void);
static uint16_t menu_residentContentSceneMask(void);
static uint8_t menu_bankPageActive(void);
static uint8_t menu_bankMergeOn(void);
static void menu_bankOperationMasks(uint16_t *act_mask, uint16_t *empty_mask);
static uint16_t menu_allPhysicalSceneMask(void);
static uint16_t menu_loadSaveSelectableSceneMask(void);

/*
 * Scene chain editor (S080 G8, P2 Defects 2 and 13).
 *
 * What: menu_chainMenuScene is the Scene whose chain is shown (0xFF =
 * closed). menu_chainMenuOpen() shows the four chain cells of a present Scene
 * on PATTERN_SETTINGS_PAGE sub-page 0 and keeps SHIFT lit; menu_chainMenuView()
 * switches the viewed Scene (a SEQ press while open); menu_chainMenuClose()
 * returns to PERFORMANCE_PAGE sub-page 0. Only a user SEQ press changes the
 * viewed Scene; an active-Scene change (chain fire, queue) does not. Why: a
 * latched per-Scene editor entered with SHIFT+PLAY+SEQ in PERF (plan §4.1);
 * the retired, empty PATTERN_SETTINGS_PAGE hosts it without a new page table.
 * Inputs: Scene index from buttonHandler. Outputs: page, PAR_CHAIN_* mirrors,
 * SEQ/SHIFT LEDs. RAM: 1 byte SRAM1. Accessors: buttonHandler SHIFT+SEQ (open),
 * PERF SEQ press (view), SHIFT press / MODE / overflow (close). Affiliates:
 * menu_refreshPerfSceneLeds() (blinks active and viewed Scene),
 * menu_commitChainParam(), scene_getChain*()/scene_setChain*().
 */
static uint8_t menu_chainMenuScene = 0xFFu;

static void menu_chainLoadMirrors(uint8_t scene_index)
{
    parameter_values[PAR_CHAIN_COND1] = scene_getChainCondition(scene_index, 0u);
    parameter_values[PAR_CHAIN_NEXT1] = scene_getChainNext(scene_index, 0u);
    parameter_values[PAR_CHAIN_COND2] = scene_getChainCondition(scene_index, 1u);
    parameter_values[PAR_CHAIN_NEXT2] = scene_getChainNext(scene_index, 1u);
}

uint8_t menu_chainMenuOpen(uint8_t scene_index)
{
    /* S082 P3: chain editor only for available Scenes. */
    if (scene_index >= SCENE_COUNT || scene_index >= 16u ||
        !bank_sceneAvailable(scene_index))
        return 0u;
    menu_chainMenuScene = scene_index;
    menu_chainLoadMirrors(scene_index);
    menu_switchPage(PATTERN_SETTINGS_PAGE);
    menu_switchSubPage(0u);
    menu_resetActiveParameter();
    led_setValue(1u, LED_SHIFT);
    menu_repaintAll();
    return 1u;
}

void menu_chainMenuView(uint8_t scene_index)
{
    /* S082 P3: chain editor only for available Scenes. */
    if (menu_chainMenuScene >= 16u || scene_index >= SCENE_COUNT ||
        scene_index >= 16u || !bank_sceneAvailable(scene_index))
        return;
    menu_chainMenuScene = scene_index;
    menu_chainLoadMirrors(scene_index);
    menu_refreshPerfSceneLeds();
    menu_repaintAll();
}

void menu_chainMenuClose(void)
{
    if (menu_chainMenuScene >= 16u)
        return;
    menu_chainMenuScene = 0xFFu;
    menu_switchPage(PERFORMANCE_PAGE);
    menu_switchSubPage(0u);
    menu_resetActiveParameter();
    led_setValue(buttonHandler_getShift(), LED_SHIFT);
    menu_repaintAll();
}

uint8_t menu_chainMenuIsOpen(void)
{
    return (uint8_t)(menu_chainMenuScene < 16u);
}

/*
 * DJ mode (S104 P1).
 *
 * What: menu_djActive is set while the DJ screen replaces the PERF page's
 * cells. The mode is still SELECT_MODE_PERF and menu_activePage stays
 * PERFORMANCE_PAGE, so VOICE (mutes, overlay triggers), SEQ (Scenes) and
 * SELECT (looper) act exactly as in PERF. Shown: top row "BPM 128.50 +1.2%"
 * (EXT under external sync; the nudge field is blank at 0), bottom row
 * "POS RRR.B.SS" (seq_getMasterPosition()). Pots: 1 = whole BPM, 2 = BPM
 * hundredths, 3 = bar jump, 4 = step jump (running only). The encoder is
 * inert. menu_djPaintTick paces the position refresh.
 * Why: a tempo/position surface for playing live (user, S104 P1).
 * Inputs: ButtonHandler (open/close), pots, the runtime service.
 * Outputs: LCD rows, tempo writes, master-clock jumps. Closed by
 * menu_djClose() (every MODE press through
 * buttonHandler_closeLatchedSurfaces()) and by any switch to another page
 * (menu_switchPage()). RAM: 1 + 2 B SRAM1 (approved).
 * Affiliates: menu_repaintDjPage(), menu_djKnob(), buttonHandler DJ
 * gestures, seq_setTempoCenti(), seq_jumpMasterTicks().
 */
#define MENU_DJ_PAINT_MS 25u
static uint8_t  menu_djActive = 0u;
static uint16_t menu_djPaintTick = 0u;

void menu_djOpen(void)
{
    menu_djActive = 1u;
    editModeActive = 0u;
    menu_djPaintTick = time_sysTick;
    menu_repaintAll();
}

void menu_djClose(void)
{
    if (!menu_djActive)
        return;
    menu_djActive = 0u;
    menu_repaintAll();
}

uint8_t menu_djIsOpen(void)
{
    /*
     * S104 P1 assessment: open only while PERFORMANCE_PAGE shows it. A
     * DJ entry made behind a busy Load/Save exit (menu_switchPage() queued
     * the page) sets menu_djActive before the page changes; ButtonHandler
     * must not take COPY/BAR as tap/nudge on the Load/Save page meanwhile.
     */
    return (uint8_t)(menu_djActive && menu_activePage == PERFORMANCE_PAGE);
}

/*
 * Set the base tempo in 1/100 BPM (S104 P1, DJ pots and tap).
 * What: clamps to 1.00..255.99 BPM, splits into PAR_BPM / PAR_BPM_FINE,
 * applies through menu_parseGlobalParam() (seq_setTempoCenti()) and
 * restarts the settings.cfg debounce. Why: the Global commit marks settings
 * dirty only for MENU_MIDI_PAGE/RECORDING_PAGE cells (menu_cellCommitValue()),
 * and the DJ writes are not cells. Inputs: centi. Outputs: the two
 * parameter bytes, the sequencer tempo, a settings write.
 * Accessors: menu_djKnob(), buttonHandler_djTap().
 */
void menu_djSetTempoCenti(uint16_t centi)
{
    if (centi < 100u)
        centi = 100u;
    if (centi > 25599u)
        centi = 25599u;
    parameter_values[PAR_BPM] = (uint8_t)(centi / 100u);
    parameter_values[PAR_BPM_FINE] = (uint8_t)(centi % 100u);
    menu_parseGlobalParam(PAR_BPM, parameter_values[PAR_BPM]);
    filesystem_markSettingsDirty();
    menu_knobs_dirty = 1u;
}

/*
 * One DJ pot turn (S104 P1).
 * What: pot 1 moves the whole BPM by delta (the hundredths kept), pot 2 the
 * hundredths by delta (carrying into the whole BPM), pot 3 the running
 * master clock by delta bars (384 ticks), pot 4 by delta steps (24 ticks).
 * Nothing under external sync (the external clock owns tempo and position).
 * Inputs: knob 0..3, signed delta. Outputs: menu_djSetTempoCenti() or
 * seq_jumpMasterTicks(); a repaint request.
 * Accessor: menu_parseKnobDelta().
 */
static void menu_djKnob(uint8_t knobNr, int8_t delta)
{
    int32_t centi = (int32_t)parameter_values[PAR_BPM] * 100 +
                    (int32_t)parameter_values[PAR_BPM_FINE];

    if (delta == 0 || seq_getExtSync())
        return;
    switch (knobNr) {
    case 0:
        centi += (int32_t)delta * 100;
        break;
    case 1:
        centi += (int32_t)delta;
        break;
    case 2:
        (void)seq_jumpMasterTicks((int32_t)delta * 384);
        menu_knobs_dirty = 1u;
        return;
    case 3:
        (void)seq_jumpMasterTicks((int32_t)delta * 24);
        menu_knobs_dirty = 1u;
        return;
    default:
        return;
    }
    if (centi < 100)
        centi = 100;
    if (centi > 25599)
        centi = 25599;
    menu_djSetTempoCenti((uint16_t)centi);
}

static uint8_t menu_paramIsChain(uint16_t paramNr)
{
    return (uint8_t)(paramNr >= PAR_CHAIN_COND1 && paramNr <= PAR_CHAIN_NEXT2);
}

/*
 * Commit one chain cell to the viewed Scene (S080 G8).
 *
 * What: writes the clamped value through the SceneData setter of the viewed
 * Scene's slot and refreshes the four mirrors from the stored bytes. Why: the
 * chain belongs to one Scene and never fans out (plan §9.2-3). Inputs:
 * PAR_CHAIN_* id, value. Output: 1 (repaint) or 0 when closed.
 */
static uint8_t menu_commitChainParam(uint16_t paramNr, uint8_t value)
{
    uint8_t scene_index = menu_chainMenuScene;

    if (scene_index >= 16u)
        return 0u;
    switch (paramNr) {
    case PAR_CHAIN_COND1: scene_setChainCondition(scene_index, 0u, value); break;
    case PAR_CHAIN_NEXT1: scene_setChainNext(scene_index, 0u, value);      break;
    case PAR_CHAIN_COND2: scene_setChainCondition(scene_index, 1u, value); break;
    case PAR_CHAIN_NEXT2: scene_setChainNext(scene_index, 1u, value);      break;
    default: return 0u;
    }
    menu_chainLoadMirrors(scene_index);
    return 1u;
}

void menu_refreshPerfSceneLeds(void)
{
    uint8_t scene_index;
    uint8_t active_scene = scene_getActiveIndex();
    uint8_t viewed = menu_getViewedPattern();
    uint16_t present_mask = menu_residentPresentSceneMask();
    uint16_t content_mask = menu_residentContentSceneMask();
    uint16_t blink_mask = 0u;

    /*
     * Repaint PERF-mode Scene selection on the 16 SEQ LEDs (S077 P2 §5,
     * S080 P2 Defect 13).
     *
     * What: Scenes with retained Pattern steps are lit steady. These Scenes
     * blink at the standard rate: the active Scene while stopped (while
     * running it follows the beat pulse instead, S077 P2 §5.1); the viewed
     * Scene when PAR_FOLLOW is off and it differs from the active one
     * (§5.2); and, while the chain editor is open, both the active Scene and
     * the Scene whose chain is shown, regardless of transport (plan §4.1,
     * Defect 13). A blink already running is left alone so the per-beat
     * refresh does not restart its phase; only LEDs leaving the blink set are
     * cancelled. The queued Scene's double-rate flash is a separate LED layer
     * (LED_LAYER_FAST) that this repaint cannot disturb. Inputs: BankData
     * present mask, SceneData active index, PatternData step activity,
     * transport, beat pulse, follow, menu_chainMenuScene. Outputs: SEQ LED
     * base values and blink slots. Accessors: PERF entry, beat drain, scene
     * change, chain editor. Affiliates: led_isBlinkLed(), led_setBlinkLed(),
     * menu_syncQueuedSceneLed(), menu_residentContentSceneMask().
     */
    if (active_scene < 16u &&
        (present_mask & (uint16_t)(1u << active_scene)) != 0u &&
        (!seq_isRunning() || menu_chainMenuScene < 16u))
        blink_mask |= (uint16_t)(1u << active_scene);
    if (!parameter_values[PAR_FOLLOW] && viewed < 16u &&
        viewed != active_scene &&
        (present_mask & (uint16_t)(1u << viewed)) != 0u)
        blink_mask |= (uint16_t)(1u << viewed);
    if (menu_chainMenuScene < 16u)
        blink_mask |= (uint16_t)(1u << menu_chainMenuScene);

    for (scene_index = 0u; scene_index < 16u; scene_index++) {
        uint16_t bit = (uint16_t)(1u << scene_index);
        uint8_t led = (uint8_t)(LED_SEQ1 + scene_index);
        uint8_t base = (uint8_t)((content_mask & bit) != 0u);

        if ((blink_mask & bit) != 0u) {
            if (!led_isBlinkLed(led)) {
                led_setValue(base, led);
                led_setBlinkLed(led, 1u);
            }
        } else {
            led_setBlinkLed(led, 0u);
            led_setValue(base, led);
        }
    }
    if (seq_isRunning() && active_scene < 16u &&
        (present_mask & (uint16_t)(1u << active_scene)) != 0u &&
        (blink_mask & (uint16_t)(1u << active_scene)) == 0u)
        led_setValue(seq_ledState.beatPulse,
                     (uint8_t)(LED_SEQ1 + active_scene));
}

/*
 * Whole-Scene change with an origin (S080 F9; S083 P2, Q9).
 *
 * What: as a PERF SEQ press: deferred to the scd division while running,
 * else executed now with the pcr reset. The origin is handed to the
 * Sequencer so the program change this change would transmit is suppressed
 * for a MIDI-originated change (no echo, Q9), including when a deferred
 * change fires later. Inputs: Scene 0..15, origin (MIDI_ORIGIN_*).
 * Accessors: menu_perfModeSceneButtonPressed() (panel),
 * midiProgram_programChange() (MIDI PC on G). Affiliates:
 * seq_setSceneChangeOrigin(), seq_requestSceneChange(),
 * menu_perfSceneChangeExecute().
 */
void menu_perfModeSceneChangeFrom(uint8_t scene_index, uint8_t origin)
{
    uint8_t div = parameter_values[PAR_SCENE_CHANGE_DIV];

    seq_setSceneChangeOrigin(origin);
    if (div != 0u && seq_isRunning()) {
        seq_requestSceneChange(scene_index, div);
        return;
    }
    menu_perfSceneChangeExecute(scene_index,
                                (uint8_t)(parameter_values[PAR_BAR_RESET_MODE] != 0u));
}

void menu_perfModeSceneButtonPressed(uint8_t scene_index)
{
    /*
     * Switch the active resident Scene from PERF mode.
     *
     * Input: physical SEQ button index 0..15. Output: SceneData and BankData
     * active Scene records, viewed Pattern, and Sequencer runtime Pattern are
     * updated together. BankData selects the new active Scene's independent
     * scene_mask_voice_edit entry and repairs only that entry's active bit.
     * Preset starts the bounded DSP apply for the newly audible Scene.
     *
     * S080 F9: when PAR_SCENE_CHANGE_DIV (scd) is not instant and the transport
     * is running, the change is deferred to the next musical boundary instead
     * of executing now; menu_serviceDeferredSceneChange() then runs the same
     * executor when the ISR raises the fire flag. A stopped transport always
     * changes instantly (no clock to quantise against).
     */
    menu_perfModeSceneChangeFrom(scene_index, MIDI_ORIGIN_PANEL);
}

static void menu_perfSceneChangeExecute(uint8_t scene_index, uint8_t restart)
{
    uint8_t keep;
    uint8_t effect_same;

    /* S082 P3 D52: only an available Scene; a direct, deferred or queued
     * change to a Scene the load has not finished is dropped (including one
     * armed before a direct load). */
    if (scene_index >= SCENE_COUNT || scene_index >= 16u ||
        !bank_sceneAvailable(scene_index)) {
        return;
    }
    /*
     * Decide per track what the switch keeps, then carry the kept slots'
     * derived state (S098 P1; user, Q2).
     *
     * What: preset_sceneSwitchKeepMask() compares each track and its voice
     * slot in the Scene it plays and in scene_index, and the Effect.
     * preset_prepareSceneSwitch() copies the kept slots' Morph image into
     * scene_index and retargets the Morph worker. Both run before any switch
     * state moves, because they read the outgoing Scenes.
     * Why: target T1. An instant switch to an identical Scene is inaudible,
     * whenever it happens. A partly identical Scene changes only what
     * differs. One procedure serves PERF, MIDI PC, deferred, queued and
     * chain-fired changes, which all arrive here.
     * Affiliates: seq_selectActivePattern(), preset_startSceneSwitchApply().
     */
    keep = preset_sceneSwitchKeepMask(scene_index, &effect_same);
    preset_prepareSceneSwitch(scene_index, keep);
    scene_selectActive(scene_index);
    bank_selectActiveSceneForEditMask(scene_index);
    /*
     * PERF Scene selection maps one-to-one onto PatternData's Scene slot.
     *
     * Inputs: validated Scene button index. Outputs: Menu edits now target that
     * Scene's Pattern, and Sequencer playback reads the same Pattern immediately.
     * This keeps step edits single-Scene only; parameter fan-out continues to use
     * scene_mask_voice_edit and is not consulted by PatternData.
     */
    menu_setShownPattern(scene_index);
    seq_selectActivePattern(scene_index, keep, effect_same);
    /*
     * S080 F9/G12, P2: an executed switch cancels any pending direct change
     * and any chain fire, but never a user-queued change - only a transport
     * stop cancels a queued change (plan §5.3).
     */
    seq_cancelPendingDirectChange();
    /*
     * S080 P2 Defects 5/12/15: PC reset.
     *
     * What: when `restart` is set, every track and the master clock restart
     * from the beginning of the new Scene, and an engaged looper moves every
     * loop start to that beginning (Defect 14). Why: pcr governs direct and
     * chain changes; queued changes pass the qac reset bit instead. With
     * `restart` clear, seq_selectActivePattern() has already realigned every
     * track to the running master clock. Inputs: restart. Outputs:
     * seq_resetToPatternStart(). Affiliates: menu_perfModeSceneButtonPressed(),
     * menu_serviceDeferredSceneChange(), seq_loopRebaseToStart().
     * S098 P1 (Q1): with pcr on, a switch to an identical Scene still
     * restarts; the restart is a musical action the user chose.
     */
    if (restart)
        seq_resetToPatternStart();
    /*
     * The voice half of the switch (S098 P1): only the changed slots go
     * through the Scene worker; kept voices continue. With `restart` (pcr,
     * Q1) the restart above already ran; it moves every cursor but applies
     * nothing to the kept voices.
     * Affiliates: preset_startSceneSwitchApply().
     */
    preset_startSceneSwitchApply(keep, effect_same);
    /*
     * PERF Scene LEDs only in PERF mode (S083 C-5).
     * What: the SEQ row shows PERF Scene state only while PERF is the mode;
     * elsewhere it belongs to that mode, which led_notifyPatternChanged()
     * (called by seq_selectActivePattern()) refreshes. Why: a MIDI PC (any
     * mode, plan P2) and chain/queued changes fired outside PERF overwrote
     * the STEP row. Affiliates: buttonHandler_getMode().
     */
    if (buttonHandler_getMode() == SELECT_MODE_PERF)
        menu_refreshPerfSceneLeds();
    menu_repaintAll();
}

/*
 * Queue action flags (S080 P2 Defect 15).
 *
 * What: decodes PAR_SCENE_QUEUE_ACTION (0..8: nrm, mut, mrp, res, u+r, o+r,
 * mmr, rld, r+r) into independent mute / morph / reset / reload bits. Why:
 * the executor applies each part in a fixed order, and a table keeps the
 * option list and its meaning in one place. Inputs: qac value. Output: flag
 * byte (0 for out-of-range values = normal change). Accessors:
 * menu_applyQueuedSceneAction(), menu_serviceDeferredSceneChange().
 * Affiliates: sceneQueueActionNames (MenuText.h).
 */
#define MENU_QAC_MUTE    0x01u
#define MENU_QAC_MORPH   0x02u
#define MENU_QAC_RESET   0x04u
#define MENU_QAC_RELOAD  0x08u

static uint8_t menu_queueActionFlags(uint8_t qac)
{
    static const uint8_t flags[9] = {
        0u,                                              /* nrm */
        MENU_QAC_MUTE,                                   /* mut */
        MENU_QAC_MORPH,                                  /* mrp */
        MENU_QAC_RESET,                                  /* res */
        MENU_QAC_MUTE | MENU_QAC_RESET,                  /* u+r */
        MENU_QAC_MORPH | MENU_QAC_RESET,                 /* o+r */
        MENU_QAC_MUTE | MENU_QAC_MORPH | MENU_QAC_RESET, /* mmr */
        MENU_QAC_RELOAD | MENU_QAC_MUTE | MENU_QAC_MORPH, /* rld */
        MENU_QAC_RELOAD | MENU_QAC_MUTE | MENU_QAC_MORPH |
            MENU_QAC_RESET                               /* r+r */
    };

    return (qac < 9u) ? flags[qac] : 0u;
}

/*
 * Apply the pre-change part of a queued scene action (S080 F9, P2 Defects
 * 11 and 15).
 *
 * What: for the incoming Scene `target`, applies the mute reset (Sequencer
 * mutes and the VOICE LED mirror) and the morph reset (overall, all six voice
 * and the Effect Morph of the target set to 0 through preset_morphScene(),
 * no edit-mask fan-out), then returns the decoded flags so the caller can
 * pass the reset bit to the executor. Why: the morph reset runs before the
 * change so the incoming Scene starts at Morph 0; the mute mirror must follow
 * the Sequencer (Defect 11). Reload (rld/r+r) is deferred: it needs a
 * performance-safe Scene Load path from this executor, so those options
 * currently degrade to their mute + morph (+ reset) parts (plan §9.1-8).
 * Inputs: target Scene, PAR_SCENE_QUEUE_ACTION. Outputs: mute/morph side
 * effects; flag byte. Accessors: menu_serviceDeferredSceneChange().
 * Affiliates: seq_setMute(), buttonHandler_clearAllMutes(),
 * preset_morphScene(), menu_queueActionFlags().
 */
static uint8_t menu_applyQueuedSceneAction(uint8_t target)
{
    uint8_t flags =
        menu_queueActionFlags(parameter_values[PAR_SCENE_QUEUE_ACTION]);

    if ((flags & MENU_QAC_MUTE) != 0u) {
        seq_setMute(7u, 0u);
        buttonHandler_clearAllMutes();
    }
    if ((flags & MENU_QAC_MORPH) != 0u)
        preset_morphScene(target, 0u);
    return flags;
}

/*
 * Run a fired deferred / queued / chain scene change (S080 F8/F9, P2).
 *
 * What: called on every buttonHandler_tick(). When the TIM3 ISR (or an
 * instant request) has raised the fire flag it reads the target and the
 * change kind, clears the pending state, then:
 *   - queued (SHIFT+SEQ): applies the qac mute/morph parts and executes the
 *     change with the qac reset bit (pcr is ignored, Defect 15);
 *   - chain-fired to the playing Scene: a repeat (seq_chainRepeatSelf(),
 *     no DSP re-apply), restarting when pcr is on;
 *   - direct or chain-fired to another Scene: executes with pcr.
 * Finally it re-derives the queued-scene fast blink (Defect 10). Why: the
 * ISR detects boundaries; DSP apply, LEDs and Menu state are foreground work.
 * A queued change fires regardless of the current menu (plan §5.3). Inputs:
 * seq_sceneChangeFirePending(), seq_pendingSceneTarget/IsQueue/IsChain(),
 * PAR_BAR_RESET_MODE. Outputs: the scene change. Accessors:
 * buttonHandler_tick(). Affiliates: menu_perfSceneChangeExecute(),
 * menu_applyQueuedSceneAction(), seq_chainRepeatSelf() (Step 11),
 * menu_syncQueuedSceneLed() (Step 8).
 */
void menu_serviceDeferredSceneChange(void)
{
    if (seq_sceneChangeFirePending()) {
        uint8_t scene = seq_pendingSceneTarget();
        uint8_t isQueue = seq_pendingSceneIsQueue();
        uint8_t isChain = seq_pendingSceneIsChain();
        uint8_t pcr = (uint8_t)(parameter_values[PAR_BAR_RESET_MODE] != 0u);

        seq_clearPendingSceneChange();
        if (isQueue) {
            /*
             * Skip a queued change to an unavailable Scene whole (S082 P3 A1,
             * S083 Q2).
             *
             * What: when the queued target is not available (not resident, or
             * still being written by a Bank load), neither the qac mute/Morph
             * parts nor the change run. Why: user rule (S083 Q2, binding):
             * "Scenes or tracks from Scenes are not automatable unless they
             * are changed via a voice edit mask from an active Scene or
             * track." Before this fix a queue armed before a direct Merge load
             * still cleared the mutes and wrote Morph 0 into the replaced
             * Scene although the change itself was dropped. Inputs: scene,
             * bank_sceneAvailable(). Affiliates: menu_applyQueuedSceneAction(),
             * menu_perfSceneChangeExecute() (which already drops the change).
             */
            if (scene < 16u && bank_sceneAvailable(scene)) {
                uint8_t flags = menu_applyQueuedSceneAction(scene);

                menu_perfSceneChangeExecute(
                    scene, (uint8_t)((flags & MENU_QAC_RESET) != 0u));
            }
        } else if (isChain && scene == scene_getActiveIndex()) {
            seq_chainRepeatSelf(pcr);
        } else {
            menu_perfSceneChangeExecute(scene, pcr);
        }
    }
    menu_syncQueuedSceneLed();
}

/*
 * Owner of both fast-blink slots (S080 P2 Defect 10; S082 P3 W1; S098 P2).
 *
 * What: slot QUEUED_SCENE fast-blinks the queued Scene's SEQ LED in PERF.
 * Slot BANK_LOAD fast-blinks the Load/Save mode LED (LED_MODE4):
 *  - whenever Scene 17 exists, that is while playback runs from it, in every
 *    mode, transport running or stopped (S098 T3);
 *  - while an unlocked background Bank load runs and the panel is not in
 *    Load/Save mode (S082 P3).
 * Both clear when their condition ends.
 * Why: re-deriving from state on every tick covers every way a queue, a mode
 * change, a load or a Scene 17 lifetime can start or end, without call sites
 * in each path. Scene 17 suspends AutoSave (D11) and has no Scene number or
 * SEQ LED. The flashing mode LED is the one reminder that playback is on the
 * temporary Scene until the user changes Scene (user, 2026-11-18: "should be
 * enough to alert the user"). The fast layer sits above the base and blink
 * states, so led_setMode2() repaints do not hide it.
 * Inputs: seq_queuedSceneTarget(), buttonHandler_getMode(),
 * preset_backgroundBankLoadUnlocked(), scene_backgroundExists().
 * Outputs: led_setFastBlinkSlot() on change only.
 * Accessors: menu_serviceDeferredSceneChange() (every buttonHandler_tick()).
 * Affiliates: LED_LAYER_FAST, LED_FAST_SLOT_*.
 */
static void menu_syncQueuedSceneLed(void)
{
    uint8_t target = seq_queuedSceneTarget();
    uint8_t mode = buttonHandler_getMode();
    uint8_t want = 0xFFu;
    uint8_t want_load = 0xFFu;

    if (mode == SELECT_MODE_PERF && target < 16u)
        want = (uint8_t)(LED_SEQ1 + target);
    if (led_getFastBlinkSlot(LED_FAST_SLOT_QUEUED_SCENE) != want)
        led_setFastBlinkSlot(LED_FAST_SLOT_QUEUED_SCENE, want);
    if (scene_backgroundExists() ||
        (preset_backgroundBankLoadUnlocked() && mode != SELECT_MODE_LOAD_SAVE))
        want_load = LED_MODE4;
    if (led_getFastBlinkSlot(LED_FAST_SLOT_BANK_LOAD) != want_load)
        led_setFastBlinkSlot(LED_FAST_SLOT_BANK_LOAD, want_load);
}

void menu_refreshVoiceHeldSceneLeds(void)
{
    uint8_t scene_index;
    uint8_t active_scene = scene_getActiveIndex();
    uint16_t present_mask = menu_residentPresentSceneMask();
    uint16_t edit_mask = bank_sceneMaskVoiceEdit();

    /*
     * Repaint the temporary MODE VOICE held edit-mask view.
     *
     * Inputs: BankData's resident present mask, BankData's
     * scene_mask_voice_edit, and SceneData's active Scene. Outputs: every Scene
     * currently in the voice-edit fan-out mask is lit steady, and the active
     * Scene blinks when present. This is separate from PERF LEDs because PERF
     * shows selectable/active Scenes, while MODE VOICE held shows the edit
     * fan-out set that Scene parameter writes will address.
     */
    for (scene_index = 0u; scene_index < 16u; scene_index++) {
        uint16_t bit = (uint16_t)(1u << scene_index);
        led_setBlinkLed((uint8_t)(LED_SEQ1 + scene_index), 0u);
        led_setValue((uint8_t)((edit_mask & present_mask & bit) != 0u),
                     (uint8_t)(LED_SEQ1 + scene_index));
    }
    if (active_scene < 16u && (present_mask & (uint16_t)(1u << active_scene)))
        led_setBlinkLed((uint8_t)(LED_SEQ1 + active_scene), 1u);
}

uint8_t menu_voiceHeldSceneButtonPressed(uint8_t scene_index)
{
    /*
     * Toggle one Scene in the VOICE edit fan-out mask.
     *
     * Input: physical SEQ button index while VOICE is held. Output: BankData's
     * scene_mask_voice_edit flips that Scene bit when the Scene is present.
     * Turning a bit on additionally requires the same Effect type and all six
     * Instrument slot types as the active Scene. A mismatch is consumed with
     * no toggle or flash, while turning a bit off remains allowed. The active
     * Scene cannot be removed because BankData normalizes the mask after every
     * toggle. The function returns nonzero when it consumes the button so
     * ButtonHandler does not reinterpret the press as step editing.
     */
    if (scene_index >= SCENE_COUNT || scene_index >= 16u)
        return 0u;
    /* S082 P3 D44: a Scene not yet loaded cannot join the edit mask (its
     * layout is the old content's). */
    if (!bank_sceneAvailable(scene_index))
        return 1u;
    if (!bank_sceneInVoiceEditMask(scene_index) &&
        !scene_editLayoutMatches(scene_getActiveIndex(), scene_index))
        return 1u;
    bank_toggleSceneMaskVoiceEdit(scene_index);
    menu_refreshVoiceHeldSceneLeds();
    led_flashGroup(LED_FLASH_GROUP_SEQ, (uint16_t)(1u << scene_index));
    menu_repaintAll();
    return 1u;
}

static uint16_t menu_residentPresentSceneMask(void)
{
    uint16_t mask = bank_sceneAvailableMask();
    uint8_t home_scene;

    /*
     * Return the resident Scene availability mask used by Load/Save.
     *
     * Inputs: BankData's availability mask. Output: a nonzero 16-bit mask when at
     * least one resident Scene is available. The fallback to the active Scene
     * keeps root/default boot usable before a Bank has supplied an explicit
     * child-present map.
     *
     * S082 C3: while Scene 17 is active the fallback names its home Scene.
     * The mask is 16-bit and cannot hold bit 16; using the home Scene keeps
     * the one-Scene default valid for Kit/Scene/Pattern operations that never
     * target Scene 17 (S082 P1 D18).
     *
     * S082 P3 W4, D42: the mask is BankData's availability: during a
     * background Bank load, Scenes not yet loaded (and emptied ones) drop
     * out, loaded children appear as each completes and kept Scenes stay.
     * PERF, the frozen Load:[Bank] screen and the VOICE-held LEDs therefore
     * fill left to right. No home-Scene fallback while a load is pending: an
     * all-pending Replace must show nothing. Outside a load availability is
     * presence, so nothing changes.
     */
    home_scene = scene_backgroundHomeIndex();
    if (mask == 0u && bank_loadUnavailableMask() == 0u &&
        home_scene < SCENE_COUNT)
        mask = (uint16_t)(1u << home_scene);
    return mask;
}

static uint8_t menu_bankPageActive(void)
{
    return (uint8_t)((menu_activePage == LOAD_PAGE ||
                      menu_activePage == SAVE_PAGE) &&
                     !menu_instrumentLoadActive &&
                     menu_saveOptions.what == SAVE_TYPE_BANK);
}

static uint8_t menu_bankMergeOn(void)
{
    return (uint8_t)((menu_bankUiFlags &
        (menu_activePage == LOAD_PAGE ? MENU_BANK_MERGE_LOAD
                                       : MENU_BANK_MERGE_SAVE)) != 0u);
}

/*
 * Resident Scenes PERF would light (present and holding trigger steps).
 *
 * What: one shared rule for the PERF SEQ base state and the Bank page.
 * Why: "same as PERF" (S082 P0 §4.3, B2/B4) must not drift between two copies.
 * Inputs: BankData present mask (with the active-Scene fallback),
 * pat_sceneHasActiveSteps() per Scene.
 * Outputs: 16-bit mask.
 * Accessors: menu_refreshPerfSceneLeds(), menu_refreshLoadSceneLeds(),
 * menu_bankOperationMasks().
 * Affiliates: menu_residentPresentSceneMask(), PatternData.
 */
static uint16_t menu_residentContentSceneMask(void)
{
    uint16_t present = menu_residentPresentSceneMask();
    uint16_t content = 0u;
    uint8_t n;

    for (n = 0u; n < 16u; n++) {
        if ((present & (uint16_t)(1u << n)) != 0u &&
            pat_sceneHasActiveSteps(n))
            content = (uint16_t)(content | (uint16_t)(1u << n));
    }
    return content;
}

/*
 * Turn the Bank page state into the operation's two masks (S082 P0 §4.2).
 *
 * What: act_mask = Scenes loaded/written; empty_mask = Scenes emptied (Load) or
 * removed from the slot (Save). Replace acts on all 16: a selected Scene with
 * a source child (Load) or present resident state (Save) is acted on, every
 * other Scene is emptied/removed (S7, S8, S3). Merge acts only on selected
 * Scenes with content and empties nothing (S8).
 * Why: one place computes the outcome table; filesystem receives explicit
 * masks and never infers the mode from the UI.
 * Inputs: menu_kitLoadSceneMask (selection), the preview present/content
 * masks (Load), BankData present mask and resident content (Save), Merge flag.
 * Outputs: *act_mask, *empty_mask.
 * Accessors: the OK dispatch (B2.10).
 * Affiliates: preset_loadBank(), preset_saveBank(), S17 (the active Scene stays
 * present when emptied - enforced in filesystem, B3.6).
 */
static void menu_bankOperationMasks(uint16_t *act_mask, uint16_t *empty_mask)
{
    uint16_t sel = menu_kitLoadSceneMask;

    if (menu_activePage == LOAD_PAGE) {
        if (menu_bankMergeOn()) {
            *act_mask = (uint16_t)(sel & menu_bankPreviewContentMask);
            *empty_mask = 0u;
        } else {
            *act_mask = (uint16_t)(sel & menu_bankLoadPreviewMask);
            *empty_mask = (uint16_t)~*act_mask;
        }
    } else {
        uint16_t present = bank_scenePresentMask();

        if (menu_bankMergeOn()) {
            *act_mask = (uint16_t)(sel & menu_residentContentSceneMask());
            *empty_mask = 0u;
        } else {
            *act_mask = (uint16_t)(sel & present);
            *empty_mask = (uint16_t)~*act_mask;
        }
    }
}

static uint16_t menu_allPhysicalSceneMask(void)
{
    uint8_t scene_index;
    uint16_t mask = 0u;

    /*
     * Return the mask of physical Scene buttons this build can address.
     *
     * Inputs: SCENE_COUNT and the fixed 16-button SEQ row. Output: a bounded
     * mask used by Load destination selection, where an empty resident Scene is
     * still a legal destination because loading Scene/Kit/Instrument data can
     * populate it. The explicit loop avoids undefined shifts if SCENE_COUNT
     * changes again.
     */
    for (scene_index = 0u;
         scene_index < SCENE_COUNT && scene_index < 16u;
         scene_index++) {
        mask = (uint16_t)(mask | (uint16_t)(1u << scene_index));
    }
    return mask;
}

static uint16_t menu_loadSaveSelectableSceneMask(void)
{
    /*
     * Resolve which Scene buttons the current Load/Save context may consume.
     *
     * Outputs:
     * - Load Kit/KitMrp/Scene/Instrument can target any physical Scene slot.
     * - Save Kit/KitMrp/Scene/Instrument can source only resident filled Scenes.
     * - Bank pages: all 16 Scene buttons (S2, S082 B2.3).
     *
     * This distinction keeps "filled" as a source/Bank-child constraint, not a
     * general Load destination constraint.
     */
    if (menu_instrumentLoadActive)
        return menu_instrumentSaveMode
            ? menu_residentPresentSceneMask()
            : menu_allPhysicalSceneMask();
    /*
     * Every Scene button toggles on the Bank page (S2).
     *
     * What: all 16 SEQ buttons are selectable on Load:[Bank] and Save:[Bank],
     * including Scenes that are unlit (no content) or absent from the source.
     * Why: Replace acts on all 16 and a deselected Scene loads/saves empty (S7), so
     * deselecting an unlit Scene still changes the result.
     * Inputs: page/type. Outputs: 0xFFFF on the Bank page.
     * Accessors: menu_loadSceneButtonPressed(), menu_refreshLoadSceneLeds().
     * Affiliates: menu_bankOperationMasks().
     */
    if (menu_bankPageActive())
        return menu_allPhysicalSceneMask();
    if (menu_activePage == SAVE_PAGE)
        return menu_residentPresentSceneMask();
    if (menu_activePage == LOAD_PAGE && menu_saveOptions.what < SAVE_TYPE_GLO)
        return menu_allPhysicalSceneMask();
    return 0u;
}

static void menu_resetLoadSaveSceneSelection(void)
{
    uint8_t home_scene = scene_backgroundHomeIndex();
    uint16_t active_bit;

    /*
     * Reset the Scene-selection surface for the current Load/Save context.
     *
     * Inputs: active page/type, active Scene, and resident present mask.
     * Outputs: menu_kitLoadSceneMask becomes the multi-destination or multi-
     * child mask for operations that toggle Scenes; menu_loadSaveSourceScene
     * becomes the single source for save operations that write one object.
     *
     * S082 C3: the default single Scene is Scene 17's home Scene. The
     * selection masks are 16-bit and the resident Scene-targeted operations
     * do not accept Scene 17 (S082 P1 D18); menu_loadSaveSourceScene keeps
     * the active index so a Scene Save from 17 is still allowed (D15).
     */
    /*
     * The Load page's name session belongs to the Scene that Load writes
     * (S082 P1 R1/D36; assessment A3).
     *
     * What: on LOAD_PAGE the source/name-session Scene is the home Scene
     * (the active Scene when Scene 17 does not exist); on SAVE_PAGE it is the
     * active index, 16 on Scene 17, so every save from 17 stays allowed (D29).
     * Why: the Kit/Instrument name session shares one identity block with
     * the loads it accumulates. A Kit Load writes the home Scene and rewrites
     * that block with the loaded names; with the session keyed to 16, a
     * later save from 17 overwrote the block, and the session-exit flush then
     * wrote 17's saved name into the home Scene's HCNAMES row (boot Case 3).
     * Keyed to home, the load target and the session Scene agree, and the
     * Load->Save toggle is an ordinary Scene boundary that flushes home first.
     * Inputs: menu_activePage, scene_getActiveIndex(), home_scene.
     * Outputs: menu_loadSaveSourceScene.
     * Accessors: menu_requestKitEntryNames(), menu_requestSceneEntryName().
     * Affiliates: menu_requestResidentNameScratch(),
     * menu_flushForeignNameRows().
     */
    if (home_scene >= SCENE_COUNT)
        home_scene = 0u;
    menu_loadSaveSourceScene = (menu_activePage == LOAD_PAGE)
        ? home_scene : scene_getActiveIndex();
    active_bit = (uint16_t)(1u << home_scene);
    /*
     * Bank page selection default: all 16 Scenes, Merge off (S082 P0 §4.4, Q3).
     *
     * What: resets the Bank selection to 0xFFFF and turns this page's Merge off.
     * Why: Replace on all 16 is the default for both Load and Save; Merge starts
     * off at every reset boundary (entry, type change, Load<->Save, mode change,
     * a new Load source, a completed Save).
     * Inputs: page/type. Outputs: menu_kitLoadSceneMask, menu_bankUiFlags, LED_COPY.
     * Accessors: menu_loadSaveEnterTopAt(), the type-row handler,
     * menu_resetSaveParametersEx(), menu_requestBankChildPreview() (new Load source).
     * Affiliates: menu_bankOperationMasks(), menu_refreshLoadSceneLeds().
     */
    if (menu_bankPageActive()) {
        menu_kitLoadSceneMask = 0xFFFFu;
        menu_bankUiFlags = (uint8_t)(menu_bankUiFlags &
            (uint8_t)~(MENU_BANK_COPY_HELD | MENU_BANK_COPY_PEEK |
                       (menu_activePage == LOAD_PAGE ? MENU_BANK_MERGE_LOAD
                                                     : MENU_BANK_MERGE_SAVE)));
        led_setValue(0u, LED_COPY);
        return;
    }
    menu_kitLoadSceneMask = active_bit;
}

static void menu_refreshLoadSceneLeds(void)
{
    uint8_t scene_index;
    uint16_t selectable_mask;

    /*
     * Repaint SEQ LEDs as Scene status while Load owns the front panel.
     *
     * Inputs: current Load/Save mode, selectable Scene mask, selected
     * destination/source state, and nested Instrument mode. Outputs: Load
     * destinations are steady when included; single Save sources blink; Bank
     * pages show content with Merge via menu_residentContentSceneMask() and
     * menu_bankPreviewContentMask. Short change feedback is handled by
     * led_flashGroup() in menu_loadSceneButtonPressed(), avoiding the
     * eight-slot blink allocator for 16-bit Scene masks.
     */
    if (menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE)
        return;
    /*
     * Frozen Load:[Bank] screen: SEQ LEDs as PERF (S082 P3 D49).
     *
     * What: during an unlocked background load the page shows the PERF Scene
     * row (loaded and kept Scenes with content lit, pending ones dark, the
     * fill growing left to right). Why: the user's choice; the selection view
     * is meaningless while the command runs. Inputs: unlocked state.
     * Outputs: SEQ LEDs via menu_refreshPerfSceneLeds().
     * Affiliates: menu_bankLoadFrozenPageActive(),
     * menu_residentPresentSceneMask().
     */
    if (menu_bankLoadFrozenPageActive()) {
        menu_refreshPerfSceneLeds();
        return;
    }
    for (scene_index = 0u; scene_index < 16u; scene_index++) {
        led_setBlinkLed((uint8_t)(LED_SEQ1 + scene_index), 0u);
        led_setValue(0u, (uint8_t)(LED_SEQ1 + scene_index));
    }
    /*
     * Bank page SEQ LEDs (S082 P0 §4.3).
     *
     * What: steady LEDs, no blinks. Load: the selected source Scenes with content
     * (COPY held: the resident Bank as PERF lights it). Save: the selected
     * resident Scenes with content (COPY held: the selected Save slot's children
     * with content). LED_COPY mirrors this page's Merge flag.
     * Why: the matrix shows the result of the operation, i.e. what PERF will show
     * afterwards (B2, B4), and the held view shows the other side (B6).
     * Inputs: selection, preview masks (valid only for the shown slot), resident
     * content mask, COPY peek flag, Merge flag.
     * Outputs: LED_SEQ1..16 base values, LED_COPY.
     * Accessors: every Bank page state change (selection, preview completion,
     * COPY edges, Merge toggle, slot move).
     * Affiliates: menu_residentContentSceneMask(), menu_bankLoadPreviewComplete(),
     * led_flashGroup() press feedback (unchanged, in menu_loadSceneButtonPressed()).
     */
    if (menu_bankPageActive()) {
        uint16_t lit;
        uint8_t held = (uint8_t)((menu_bankUiFlags & MENU_BANK_COPY_PEEK) != 0u);
        uint8_t preview_ok = (uint8_t)(menu_bankLoadPreviewValid &&
            menu_bankLoadPreviewSlot ==
                menu_currentPresetNr[SAVE_TYPE_BANK]);

        if (menu_activePage == LOAD_PAGE)
            lit = held ? menu_residentContentSceneMask()
                       : (preview_ok ? (uint16_t)(menu_kitLoadSceneMask &
                                       menu_bankPreviewContentMask) : 0u);
        else
            lit = held ? (preview_ok ? menu_bankPreviewContentMask : 0u)
                       : (uint16_t)(menu_kitLoadSceneMask &
                                    menu_residentContentSceneMask());
        for (scene_index = 0u; scene_index < 16u; scene_index++)
            led_setValue((uint8_t)((lit >> scene_index) & 1u),
                         (uint8_t)(LED_SEQ1 + scene_index));
        led_setValue((uint8_t)menu_bankMergeOn(), LED_COPY);
        return;
    }
    if (menu_activePage == LOAD_PAGE &&
        !menu_instrumentLoadActive && menu_saveOptions.what >= SAVE_TYPE_GLO)
        return;
    selectable_mask = menu_loadSaveSelectableSceneMask();
    for (scene_index = 0u;
         scene_index < SCENE_COUNT && scene_index < 16u;
         scene_index++) {
        uint16_t bit = (uint16_t)(1u << scene_index);
        uint8_t selected;
        if (menu_instrumentLoadActive) {
            selected = menu_instrumentSaveMode
                ? (uint8_t)(scene_index == menu_instrumentLoadScene)
                : (uint8_t)((menu_kitLoadSceneMask & bit) != 0u);
        } else if (menu_activePage == SAVE_PAGE) {
            selected = (uint8_t)(scene_index == menu_loadSaveSourceScene);
        } else {
            selected = (uint8_t)((menu_kitLoadSceneMask & bit) != 0u);
        }
        if (menu_activePage == SAVE_PAGE) {
            led_setValue((uint8_t)((selectable_mask & bit) != 0u),
                         (uint8_t)(LED_SEQ1 + scene_index));
        } else {
            led_setValue((uint8_t)(selected && (selectable_mask & bit)),
                         (uint8_t)(LED_SEQ1 + scene_index));
        }
        if (selected && menu_activePage == SAVE_PAGE)
            led_setBlinkLed((uint8_t)(LED_SEQ1 + scene_index), 1u);
    }
}

uint8_t menu_loadSceneButtonPressed(uint8_t scene_index)
{
    uint16_t bit;

    /*
     * Interpret a physical SEQ press as a Scene selection in Load contexts.
     *
     * Input: zero-based physical Scene index. Output: nonzero only when Load
     * owns it. Kit mode toggles destination membership, including the active
     * Scene; Instrument mode selects one destination
     * without loading a file. This cannot live in ButtonHandler because its
     * policy depends on Menu's nested Instrument source/cursor state and must
     * repaint the LCD plus Scene LEDs as one UI transaction.
     */
    if ((menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) ||
        menu_loadSaveCommandActive ||
        scene_index >= SCENE_COUNT ||
        scene_index >= 16u)
        return 0u;
    if (menu_bankPageActive() && (menu_bankUiFlags & MENU_BANK_COPY_HELD))
        return 1u;
    if (menu_activePage == LOAD_PAGE &&
        !menu_instrumentLoadActive && menu_saveOptions.what >= SAVE_TYPE_GLO)
        return 0u;
    if (menu_storageBusy &&
        (menu_instrumentLoadActive ||
         menu_saveOptions.what == SAVE_TYPE_KIT ||
         menu_saveOptions.what == SAVE_TYPE_KIT_MORPH)) {
        /*
         * Consume Scene changes during an immutable Instrument or Kit
         * transaction.
         *
         * Input is a physical SEQ press while filesystem/apply owns captured
         * Scene coordinates. Output is handled-without-mutation, so
         * ButtonHandler does not reinterpret the press and neither an
         * Instrument row nor a full Kit's seven scratch rows can drift from
         * the accepted payload. Scene selection becomes available again after
         * the corresponding payload/apply callback releases storage busy.
         */
        return 1u;
    }
    bit = (uint16_t)(1u << scene_index);
    if ((menu_loadSaveSelectableSceneMask() & bit) == 0u)
        return 1u;
    if (menu_instrumentLoadActive) {
        /* A Scene-button change alters the destination/mask of later loads.
         * It is therefore an explicit end to the one Scene/voice preview;
         * finalize before mutating the mask so a selected pool name is written
         * only for the Scene(s) that actually received that candidate. */
        menu_invalidateInstrumentLoadTemp();
        if (menu_instrumentSaveMode) {
            menu_instrumentLoadScene = scene_index;
            menu_loadSaveSourceScene = scene_index;
            menu_kitLoadSceneMask = bit;
            menu_instrumentLoadRefreshBaseType(1u);
            menu_invalidateInstrumentLoadTemp();
            /* The resident Save seed belongs to the newly selected Scene.
             * Treat the change as the explicit old-session exit/new-session
             * entry boundary: flush dirty rows once, read the new seven-row
             * block once, then restore the appropriate typed `.hcindex`. */
            menu_requestInstrumentEntryNames();
        } else {
            uint16_t next = (uint16_t)(menu_kitLoadSceneMask ^ bit);
            if (next != 0u)
                menu_kitLoadSceneMask = next;
            menu_instrumentLoadScene = scene_index;
            menu_instrumentLoadRefreshBaseType(1u);
            menu_invalidateInstrumentLoadTemp();
            /* The direct `kit` source row is Scene-specific. Rebind the whole
             * seven-row scratch at this explicit Scene boundary, then restore
             * the typed index used for pool browsing. */
            menu_requestInstrumentEntryNames();
        }
    } else if (menu_activePage == SAVE_PAGE) {
        /*
         * On the Bank page any Scene toggles, including the last one (S2, S082 B2.6).
         */
        if (menu_saveOptions.what == SAVE_TYPE_BANK) {
            menu_kitLoadSceneMask = (uint16_t)(menu_kitLoadSceneMask ^ bit);
        } else {
            menu_loadSaveSourceScene = scene_index;
            menu_kitLoadSceneMask = bit;
            /* Kit/KitMrp Save changed the resident source Scene. Treat that as
             * an exit/entry boundary for the seven-name session: flush the old
             * dirty Scene block once if needed, then read the new Scene's Kit
             * plus six Instrument rows. Scene/Bank save types have no HCNAMES
             * session and retain their ordinary source selection behavior. */
            if (menu_saveOptions.what == SAVE_TYPE_KIT ||
                menu_saveOptions.what == SAVE_TYPE_KIT_MORPH) {
                menu_requestKitEntryNames();
            } else if (menu_saveOptions.what == SAVE_TYPE_SCENE) {
                /*
                 * A Scene Save source change needs only the newly selected
                 * HCNAMES row. Input: one SEQ source selection. Output: the
                 * sole Scene scratch is replaced before any name editing;
                 * neither SceneData nor Menu retains the other fifteen names.
                 */
                menu_requestSceneEntryName();
            }
        }
    } else {
        uint16_t next = (uint16_t)(menu_kitLoadSceneMask ^ bit);
        if (menu_bankPageActive() || next != 0u)
            menu_kitLoadSceneMask = next;
    }
    menu_refreshLoadSceneLeds();
    led_flashGroup(LED_FLASH_GROUP_SEQ, bit);
    if (!menu_storageBusy)
        menu_repaintAll();
    return 1u;
}

void menu_loadInstrumentExit(void)
{
    /*
     * Exit nested Instrument Load/Save mode.
     *
     * Inputs: none. Output: normal Kit Load/Save state becomes active again
     * while the seven-name session is retained. The transition changes only
     * the browser cache from a typed Instrument index back to `/Kit/.hcindex`;
     * HCNAMES is not rewritten because Kit and Instrument deliberately share
     * one session and one exit boundary. ButtonHandler calls this when the
     * Load/Save mode button is pressed a second time.
     */
    if (menu_loadInstrumentTransactionBusy() ||
        preset_getStatus() != PRESET_IDLE)
        return;
    /*
     * LSR-01: nested Instrument exit is an HCNAMES checkpoint boundary.
     *
     * What: advance the generation and tear down the outgoing Instrument
     * context before flushing dirty Kit/Instrument rows. Why: the completion
     * callback dispatches from live Menu state, so it must see Kit ownership
     * and call menu_requestKitEntryNames() after the write. Inputs: existing
     * dirty Scene mask and Instrument state. Outputs: an accepted flush
     * returns before cache teardown; its completion reaches the Kit browser
     * directly. Affiliates: menu_endResidentNameScratchSession(),
     * menu_residentNameScratchFlushComplete(), and menu_requestKitEntryNames().
     */
    menu_selectionGeneration++;
    /* Leaving nested Instrument Load/Save is the final preview boundary.
     * Complete any selected normal pool identity while its `.hcindex` is still
     * active, then restore `/Kit/.hcindex` without an extra name allocation. */
    menu_invalidateInstrumentLoadTemp();
    menu_instrumentLoadActive = 0u;
    menu_instrumentSaveMode = 0u;
    menu_loadSaveClearInstrumentVoiceBlinks();
    menu_refreshLoadSceneLeds();
    /*
     * LSR-01 user feel: publish the Kit destination before a dirty HCNAMES
     * flush can return early. Inputs: the completed exit state and LEDs above.
     * Output: the LCD immediately shows Kit context; the later Kit index load
     * supplies the definitive name and list frame.
     */
    menu_repaintAll();
    if (menu_residentNameDirtySceneMask != 0u &&
        menu_endResidentNameScratchSession())
        return;
    menu_requestKitEntryNames();
    if (!menu_storageBusy)
        menu_repaintAll();
}

/*
 * COPY on the Bank page: tap toggles Merge, hold shows the other view (S1).
 *
 * What: a press marks COPY held (SEQ and OK are then consumed); reaching the
 * common hold threshold shows the other view (Load: resident RAM; Save: the
 * selected slot); a release before the threshold toggles this page's Merge
 * flag; a release after it only returns the normal view. A forced release
 * (MODE exit, event overflow) never toggles.
 * Why: the user asked for a toggle and a momentary view on one button with
 * the same tap/hold timing as other buttons (BUTTON_TIMEOUT = 200 ms). COPY is
 * otherwise refused in Load/Save (cc_modeAllowed()), so no copy/clear gesture
 * is displaced.
 * Inputs: ButtonHandler edges and its hold timer; Bank page state.
 * Outputs: menu_bankUiFlags, LEDs, label repaint.
 * Accessors: buttonHandler.c BUT_COPY press/release, buttonHandler_tick(),
 * buttonHandler_processEvents() overflow path, menu_switchPage() exit.
 * Affiliates: menu_refreshLoadSceneLeds(), menu_bankMergeOn(),
 * copyClearSession.c (unaware; never called on the Bank page).
 */
uint8_t menu_bankCopyPressed(void)
{
    if (!menu_bankPageActive() || menu_loadSaveCommandActive)
        return 0u;
    menu_bankUiFlags = (uint8_t)(menu_bankUiFlags | MENU_BANK_COPY_HELD);
    return 1u;
}

void menu_bankCopyHoldReached(void)
{
    menu_bankUiFlags = (uint8_t)(menu_bankUiFlags | MENU_BANK_COPY_PEEK);
    menu_refreshLoadSceneLeds();
}

void menu_bankCopyReleased(void)
{
    if (!(menu_bankUiFlags & MENU_BANK_COPY_HELD))
        return;
    if (!(menu_bankUiFlags & MENU_BANK_COPY_PEEK)) {
        uint8_t flag = (uint8_t)(menu_activePage == LOAD_PAGE
                                     ? MENU_BANK_MERGE_LOAD
                                     : MENU_BANK_MERGE_SAVE);
        menu_bankUiFlags = (uint8_t)(menu_bankUiFlags ^ flag);
        menu_repaint();
    }
    menu_bankUiFlags = (uint8_t)(menu_bankUiFlags &
        (uint8_t)~(MENU_BANK_COPY_HELD | MENU_BANK_COPY_PEEK));
    menu_refreshLoadSceneLeds();
}

void menu_bankCopyForceRelease(void)
{
    menu_bankUiFlags = (uint8_t)(menu_bankUiFlags &
        (uint8_t)~(MENU_BANK_COPY_HELD | MENU_BANK_COPY_PEEK));
    menu_refreshLoadSceneLeds();
}

uint8_t menu_bankCopyArmed(void)
{
    return (uint8_t)((menu_bankUiFlags & MENU_BANK_COPY_HELD) != 0u &&
                     (menu_bankUiFlags & MENU_BANK_COPY_PEEK) == 0u);
}

/*
 * Destination/source Scene of a nested Instrument session (S082 P1 R1, D29).
 *
 * What: the active Scene, except while Scene 17 is active: a Load session
 * targets the home Scene (the SEQ the Load page shows as its destination) and
 * a Save session reads Scene 17.
 * Why: nothing loads into Scene 17 (R1). Every load goes to the home Scene,
 * as Kit, Scene and Pattern Load already do (P0 C3). Instrument Save from
 * 17 is allowed and reads 17's slot and captured name (D29). Without this,
 * Load entry used index 16 and its 1u << 16 mask truncated to 0.
 * Inputs: save_mode, scene_getActiveIndex(), scene_backgroundHomeIndex().
 * Outputs: Scene index 0..15 (Load) or 0..16 (Save).
 * Accessors: menu_loadInstrumentVoicePressed(),
 * menu_loadSaveEnterInstrumentLoad(), menu_loadSaveEnterInstrumentSave().
 * Affiliates: menu_kitLoadSceneMask, menu_refreshLoadSceneLeds(),
 * preset_loadInstrumentForScenes(), the E8.3 Preset guards.
 */
static uint8_t menu_instrumentEntryScene(uint8_t save_mode)
{
    uint8_t scene = scene_getActiveIndex();

    if (scene >= SCENE_COUNT && !save_mode)
        scene = scene_backgroundHomeIndex();
    return scene;
}

uint8_t menu_loadInstrumentVoicePressed(uint8_t voiceNr)
{
    const kit_instrument_slot_t *slot;

    /*
     * Consume a VOICE button as an Instrument Load destination or Save source.
     *
     * Inputs: zero-based VOICE button. Output: nonzero when Load/Save consumed
     * the press. Load mode treats the voice as a destination for Instrument/
     * browsing. Save mode treats it as the resident source to export into the
     * root Instrument/ pool. ButtonHandler owns LED blink feedback and skips
     * normal preview/mute/page behavior when this returns true.
     */
    if ((menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) ||
        voiceNr >= INSTRUMENT_SLOT_COUNT)
        return 0u;
    /*
     * VOICE is consumed and ignored during an accepted command or a
     * background Bank load (S082 P1 R7).
     *
     * What: returns handled without entering nested Instrument mode.
     * Why: entering it would leave Load:[Bank] under the running load.
     * Inputs: menu_loadSaveCommandActive, preset_backgroundBankLoadRunning().
     */
    if (menu_loadSaveCommandActive || preset_backgroundBankLoadRunning())
        return 1u;
    if ((menu_storageBusy || preset_getStatus() != PRESET_IDLE) &&
        !menu_instrumentLoadActive &&
        (menu_saveOptions.what == SAVE_TYPE_KIT ||
         menu_saveOptions.what == SAVE_TYPE_KIT_MORPH)) {
        /*
         * Consume VOICE entry while a top-level Kit transaction owns storage.
         *
         * Entry/exit can temporarily replace `/Kit/.hcindex` with HCNAMES, and
         * a payload/apply owns immutable Scene coordinates. Entering nested
         * mode during either interval could replace the shared cache or change
         * Scene/voice ownership too early. Returning handled keeps the gesture
         * deferred until the current transaction releases Menu/Preset
         * ownership.
         */
        return 1u;
    }
    if (menu_loadInstrumentTransactionBusy()) {
        /*
         * Consume destination switches while one Instrument transaction owns
         * immutable Scene/slot coordinates. No browser type/index, active voice,
         * or LED context changes here; the press is simply deferred by omission
         * until the current read/apply/rebind finishes.
         */
        return 1u;
    }
    /*
     * LSR-01: a VOICE press that reaches entry/switch is a domain boundary.
     *
     * What: install the destination voice/type/mode context, then advance the
     * selection generation and checkpoint dirty HCNAMES rows before the next
     * voice replaces the Instrument coordinate. Why: this ButtonHandler path
     * bypasses the encoder type-switch flush, and the completion callback
     * dispatches from live Menu state. Inputs: selected voice, current page,
     * existing dirty Scene mask, and generation. Outputs: an accepted flush
     * consumes the press while its completion re-enters this exact Instrument
     * context; a clean/refused flush falls through to the normal entry read.
     * Affiliates: menu_endResidentNameScratchSession(),
     * menu_residentNameScratchFlushComplete(), and menu_setActiveVoice().
     */
    menu_selectionGeneration++;
    /* A different VOICE starts a different one-voice preview contract. Finish
     * the prior voice while its typed cache/name context is still valid. */
    menu_invalidateInstrumentLoadTemp();
    menu_instrumentLoadActive = 1u;
    menu_instrumentSaveMode = (uint8_t)(menu_activePage == SAVE_PAGE);
    menu_instrumentLoadSlot = voiceNr;
    /*
     * S082 P1 R1: a Load session on Scene 17 targets the home Scene (the SEQ
     * shown as the Load destination); a Save session reads Scene 17 (D29).
     * The mask is explicit for index 16 instead of a truncated shift.
     */
    menu_instrumentLoadScene = menu_instrumentEntryScene(menu_instrumentSaveMode);
    menu_loadSaveSourceScene = menu_instrumentLoadScene;
    menu_kitLoadSceneMask = (menu_instrumentLoadScene < SCENE_COUNT)
        ? (uint16_t)(1u << menu_instrumentLoadScene) : 0u;
    menu_instrumentLoadSource = MENU_INSTRUMENT_SOURCE_KIT;
    menu_saveOptions.what = SAVE_TYPE_KIT;
    menu_saveOptions.state = SAVE_STATE_EDIT_TYPE;
    /*
     * Instrument Load/Save entry always starts on the selected top type row.
     *
     * Inputs: the selected VOICE button and current Save/Load page. Output:
     * both `Load:[Type]` and `Save:[Type]` enter with brackets on the top row,
     * matching top-level Load/Save entry.
     */
    editModeActive = 1u;
    slot = scene_instrumentSlotConst(menu_instrumentLoadScene, voiceNr);
    menu_instrumentLoadType = slot ? slot->type : INSTRUMENT_TYPE_DRM;
    if (!instrumentManager_typeSelectableForSceneSlot(
            menu_instrumentLoadScene, voiceNr, menu_instrumentLoadType)) {
        menu_instrumentLoadType = INSTRUMENT_TYPE_DRM;
    }
    menu_instrumentLoadBaseType = menu_instrumentLoadType;
    menu_instrumentLoadMorphMode = 0u;
    menu_invalidateInstrumentLoadTemp();
    menu_instrumentLoadClampIndex();
    menu_setActiveVoice(voiceNr);
    menu_refreshLoadSceneLeds();
    /*
     * LSR-01 user feel: publish the newly selected Instrument destination
     * before any dirty HCNAMES flush can return early. Inputs: the complete
     * destination state and LEDs above. Output: the LCD immediately reflects
     * the selected voice/type while the asynchronous cache handoff continues.
     */
    menu_repaintAll();
    if (menu_residentNameDirtySceneMask != 0u &&
        menu_endResidentNameScratchSession())
        return 1u;
    /*
     * The first Kit/Instrument-family entry obtains all seven resident names
     * from HCNAMES. Later voice entries in the same Scene select their own
     * retained scratch row and only ensure the selected type's `.hcindex` is
     * active; they never reopen or rewrite the root resident-name file.
     */
    menu_requestInstrumentEntryNames();
    if (!menu_storageBusy)
        menu_repaintAll();
    return 1u;
}

uint8_t menu_loadInstrumentTransactionBusy(void)
{
    /*
     * Expose the nested Instrument transaction lock to gesture routing.
     *
     * Output is nonzero only when Instrument mode is active and its successful
     * filesystem request, Preset payload, or bounded post-apply still owns a
     * transaction. ButtonHandler uses this before preview and mode mutation,
     * which cannot be protected by the encoder-only guard in
     * menu_parseEncoder(). The Preset-status check covers LSR-04 free-scroll
     * loads whose payload is active before Menu raises menu_storageBusy.
     */
    return (uint8_t)(menu_instrumentLoadActive &&
                     (menu_storageBusy || preset_getStatus() != PRESET_IDLE));
}

static void menu_loadSaveClearInstrumentVoiceBlinks(void)
{
    uint8_t blink_voice;

    /*
     * Main Load/Save rows never own a blinking VOICE indicator.
     *
     * Nested Instrument rows blink the selected source/destination voice.
     * Clear only those per-voice blink flags when returning to top-level
     * File/Dir/Kit/etc. rows so the steady active-voice LED remains intact.
     */
    for (blink_voice = 0u; blink_voice < INSTRUMENT_SLOT_COUNT; blink_voice++)
        led_setBlinkLed((uint8_t)(LED_VOICE1 + blink_voice), 0u);
}

static void menu_loadSaveEnterTopAt(uint8_t page, uint8_t what,
                                    uint16_t bank_slot)
{
    /* A MIDI-origin Bank load can leave nested Instrument Load without passing
     * the dedicated exit button (S104 P1: pot 1 no longer can). Finalize the
     * one reversible preview before replacing its type/index browser context
     * or clearing the nested-active flag. */
    menu_invalidateInstrumentLoadTemp();
    menu_activePage = page;
    menu_instrumentLoadActive = 0u;
    menu_instrumentSaveMode = 0u;
    menu_loadSaveClearInstrumentVoiceBlinks();
    menu_saveOptions.what = what;
    menu_saveOptions.state = SAVE_STATE_EDIT_TYPE;
    editModeActive = 1u;
    if (what == SAVE_TYPE_BANK)
        menu_currentPresetNr[SAVE_TYPE_BANK] = bank_slot;
    menu_resetLoadSaveSceneSelection();
    /*
     * A top-level type entry (encoder or pot 1 on the type row, or a
     * MIDI-origin Bank load) can leave the Kit family without leaving the
     * overall Load/Save page. Update the target UI state first, then perform
     * the one deferred HCNAMES write. Its completion sees this new non-Kit
     * context and loads that browser. Kit <-> KitMrp and Kit <-> Instrument
     * transitions retain the same seven-name session and skip this boundary.
     */
    if (what != SAVE_TYPE_KIT && what != SAVE_TYPE_KIT_MORPH &&
        menu_endResidentNameScratchSession()) {
        menu_refreshLoadSceneLeds();
        return;
    }
    filesystem_clearNameCache();
    menu_requestCurrentLoadSaveSelection(0);
    menu_refreshLoadSceneLeds();
}

/*
 * Enter Load:[Bank] for a MIDI-origin background Bank load
 * (S082 P1 D7, D32, Q15).
 *
 * What: closes every latched surface and ends any copy/clear session
 * (ButtonHandler), discards a queued page exit and any Bank-page COPY state,
 * then enters the top-level Bank Load page at the requested slot: inside
 * Load/Save through menu_loadSaveEnterTopAt() (which also ends a nested
 * Instrument session, a name edit and flushes owed HCNAMES rows); from any
 * other page through menu_switchPage(LOAD_PAGE), whose page-leave cleanup
 * runs and whose single Bank index request then previews the slot installed
 * right after it (the slot is read only at the asynchronous completion).
 * Replace with all 16 Scenes selected; the accepted-command state (`...`)
 * locks input from here to the end of the load. A waiting MIDI Learn is
 * cancelled first (MIDI_SPEC 6.3: a Bank load cancels Learn); the page
 * switch below only cancels it when the page changes, which it does not
 * when Load/Save is already shown (S083 assessment F-5).
 * Why: a MIDI CC0 load must look exactly like a front-panel OK and must take
 * the UI whatever it was doing (D32).
 * Inputs: Bank slot. Precondition: menu_backgroundBankLoadUiIdle() (the
 * facade is idle, so clearing the shared name cache is safe).
 * Outputs: Load:[Bank] page, command active, Bank index/preview requested.
 * Accessors: preset_tickBackgroundBankLoad() phase 0.
 * Affiliates: buttonHandler_enterLoadSaveForBackgroundLoad(),
 * menu_loadSaveEnterTopAt(), menu_switchPage(), menu_beginLoadSaveCommand(),
 * menu_backgroundBankLoadUiPoll(), midiLearn_cancel().
 */
void menu_backgroundBankLoadUiBegin(uint16_t slot)
{
    midiLearn_cancel();	/* F-5: a Bank load always ends a waiting Learn. */
    buttonHandler_enterLoadSaveForBackgroundLoad();
    menu_pendingPageSwitch = MENU_PENDING_PAGE_NONE;
    menu_bankCopyForceRelease();
    menu_bankUiFlags = 0u;
    led_setValue(0u, LED_COPY);
    if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) {
        menu_loadSaveEnterTopAt(LOAD_PAGE, SAVE_TYPE_BANK, slot);
    } else {
        menu_saveOptions.what = SAVE_TYPE_BANK;
        menu_switchPage(LOAD_PAGE);
        menu_currentPresetNr[SAVE_TYPE_BANK] = slot;
    }
    menu_kitLoadSceneMask = 0xFFFFu;
    menu_beginLoadSaveCommand();
    menu_refreshLoadSceneLeds();
}

/*
 * Abort the UI state of a background Bank Load that could not start
 * (S082 C7).
 *
 * What: ends an accepted Load/Save command so the page returns to its normal
 * cursor and input. Why: phase 4 may be refused after OK already entered the
 * accepted busy state; without this the page would stay on the busy indicator
 * forever because no Preset completion will arrive.
 * The finish resets the Bank slot to bank_restoreBankSlot() (the resident
 * Bank), so the preview still describes the slot of the refused or failed
 * request; on top-level Load:[Bank] the shown slot's preview is requested
 * again (S082 P1 assessment A5), so the SEQ LEDs and the OK gate match the
 * slot on screen.
 * Inputs: menu_loadSaveCommandActive, page/type.
 * Outputs: the ordinary command-finish cleanup, only when one is active; a
 * Bank preview request (deferred while the facade is busy).
 * Accessors: preset_tickBackgroundBankLoad() failure, refusal and timeout
 * paths.
 * Affiliates: menu_finishLoadSaveCommand(),
 * menu_requestCurrentLoadSaveSelection(), menu_requestBankChildPreview().
 */
void menu_backgroundBankLoadAbort(void)
{
    if (!menu_loadSaveCommandActive)
        return;
    /*
     * S082 P3: aborts come from phases 2-4 and 6, all locked, so the panel is
     * on Load/Save; should one arrive elsewhere, end the command quietly.
     */
    if (menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) {
        menu_finishBackgroundLoadCommandOffPage();
        return;
    }
    menu_finishLoadSaveCommand();
    if (menu_activePage == LOAD_PAGE && !menu_instrumentLoadActive &&
        menu_saveOptions.what == SAVE_TYPE_BANK)
        menu_requestCurrentLoadSaveSelection(0u);
}

/*
 * Drop Menu name scratch that belongs to an older Scene 17 (S082 P1 D29).
 *
 * What: if the seven-name scratch or the Scene-name scratch is keyed to
 * index 16, it is invalidated so the next entry re-reads the capture.
 * Why: index 16 is reused by every Scene 17 lifetime; a scratch left from a
 * previous Scene 17 would prefill the old names. Resident scratch is
 * untouched (no HCNAMES flush is owed for 16; its dirty bit never exists).
 * Inputs: menu_residentNameScratchScene, menu_sceneResidentNameScratchScene.
 * Outputs: scratch validity.
 * Accessors: preset_tickBackgroundBankLoad() phase 3 after every build or
 * rebuild.
 * Affiliates: filesystem_backgroundNamesCaptureScene(),
 * menu_requestResidentNameScratch().
 */
void menu_backgroundNamesChanged(void)
{
    if (menu_residentNameScratchScene == SCENE_BACKGROUND_INDEX) {
        menu_residentNameScratchValid = 0u;
        menu_residentNameScratchScene =
            MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;
    }
    if (menu_sceneResidentNameScratchScene == SCENE_BACKGROUND_INDEX)
        menu_sceneResidentNameScratchScene =
            MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;
}

/*
 * Report whether a deferred MIDI Bank load may take the UI now (S082 P1 D33).
 *
 * What: nonzero when no Menu storage request, Load/Save command, queued page
 * exit, Instrument transaction or Preset operation is active and the
 * filesystem facade is idle.
 * Why: D33 defers a MIDI request while anything else is busy; starting the
 * Bank entry under an in-flight request would clear the shared name cache
 * beneath it (S054) or strand that request's completion.
 * Inputs: menu_storageBusy, menu_loadSaveCommandActive,
 * menu_pendingPageSwitch, menu_loadInstrumentTransactionBusy(),
 * preset_getStatus(), filesystem_status().
 * Outputs: boolean.
 * Accessors: preset_tickBackgroundBankLoad() phase 0.
 * Affiliates: menu_backgroundBankLoadUiBegin().
 */
uint8_t menu_backgroundBankLoadUiIdle(void)
{
    return (uint8_t)(!menu_storageBusy && !menu_loadSaveCommandActive &&
                     menu_pendingPageSwitch == MENU_PENDING_PAGE_NONE &&
                     !menu_loadInstrumentTransactionBusy() &&
                     preset_getStatus() == PRESET_IDLE &&
                     filesystem_status() != FS_STATUS_BUSY);
}

/*
 * Poll the MIDI-origin Load:[Bank] preview (S082 P1 D7, §4.1, Q15).
 *
 * What: WAIT while the Bank index or child preview for the slot is running
 * or deferred; REFUSED when the page is no longer top-level Load:[Bank], the
 * slot does not exist in the Bank index (the page already shows it as Menu
 * would), or the preview finished without valid masks; READY with the masks
 * the OK handler would post (Replace, all 16 selected).
 * Why: the MIDI load must use the same preview and outcome table as the
 * front-panel OK, and must refuse a missing slot before any Scene 17 work.
 * Inputs: slot, menu_storageBusy, menu_deferSelectionRequest, preview
 * triple, filesystem_bankSlotExists().
 * Outputs: MENU_BG_UI_*; *act_mask / *empty_mask on READY.
 * Accessors: preset_tickBackgroundBankLoad() phase 6.
 * Affiliates: menu_requestBankChildPreview(), menu_bankLoadPreviewComplete(),
 * menu_bankOperationMasks().
 */
uint8_t menu_backgroundBankLoadUiPoll(uint16_t slot, uint16_t *act_mask,
                                      uint16_t *empty_mask)
{
    if (menu_activePage != LOAD_PAGE || menu_instrumentLoadActive ||
        menu_saveOptions.what != SAVE_TYPE_BANK ||
        menu_currentPresetNr[SAVE_TYPE_BANK] != slot)
        return MENU_BG_UI_REFUSED;
    /* The preview runs without menu_storageBusy (Bank slot scroll rule), so
     * a running scan is an explicit WAIT, never a failed preview. */
    if (menu_storageBusy || menu_deferSelectionRequest ||
        filesystem_scanBankScenesRunning())
        return MENU_BG_UI_WAIT;
    if (!menu_bankLoadPreviewValid || menu_bankLoadPreviewSlot != slot ||
        !filesystem_bankSlotExists(slot))
        return MENU_BG_UI_REFUSED;
    menu_bankOperationMasks(act_mask, empty_mask);
    return MENU_BG_UI_READY;
}

static char *menu_loadSaveActiveNameBuffer(void)
{
    if (menu_instrumentLoadActive && menu_instrumentSaveMode)
        return menu_instrumentSaveName;
    if (menu_activePage == SAVE_PAGE &&
        (menu_saveOptions.what == SAVE_TYPE_FILE ||
         menu_saveOptions.what == SAVE_TYPE_DIR ||
         menu_saveOptions.what == SAVE_TYPE_SIMPLE_DIR))
        return menu_testEditName;
    if (menu_activePage == SAVE_PAGE)
        return preset_currentName;
    return NULL;
}

#if DEV_MODE_LOGGING
/*
 * Burst latch for the Load/Save pot-drop witness (DEV logging only, 1 B).
 *
 * What: nonzero while consecutive pot deltas are being dropped by the busy
 * gate below, so one 'h' POT_DROPPED record marks the start of each burst.
 * Why: the S082 first-boot freeze happened during a rapid all-pot spin; the
 * record proves whether pot input arrived while storage was busy without
 * flooding the trace ring. Owner: menu.c. Logging allocation (policy).
 */
static uint8_t menu_loadSavePotDropBurst = 0u;
#endif

static void menu_handleLoadSaveKnobDelta(uint8_t knobNr, int8_t delta)
{
    if (delta == 0 || menu_loadSaveCommandActive)
        return;

    /*
     * Load/Save pots obey the same storage gate as the main encoder (S082
     * review F2).
     *
     * What: while menu_storageBusy is set or Preset is not idle, every pot
     * delta is dropped, except pot 2 on the Load page for Kit/KitMrp or nested
     * Instrument Load - the same "Load-number turn" the encoder may still make
     * while an older request drains (menu_parseEncoder(),
     * allow_load_number_scroll). Pot behaviour is otherwise unchanged (S14).
     * Why: the pots bypassed this gate, so pot 1 could change the type (and,
     * before S104 P1, page or nested Instrument mode) and clear the shared
     * name cache while an index
     * load, HCNAMES read, `.hctmp` save (removed in S090), Instrument apply or Bank preview
     * owned the filesystem facade. Completions then ran against a changed
     * context and the busy owner could be lost - the most probable route to
     * the S082 first-boot Load/Save freeze (review section 12.3).
     * Inputs: knob, delta, menu_storageBusy, preset status, page/type/nested
     * mode. Outputs: early return for dropped deltas; one DEV trace record per
     * dropped burst.
     * Accessors: menu_parseKnobDelta().
     * Affiliates: menu_parseEncoder() (reference gate),
     * menu_requestCurrentLoadSaveSelection() deferred Kit number path,
     * menu_instrumentLoadRequestSelection() coalesced retry.
     */
    if (menu_storageBusy || preset_getStatus() != PRESET_IDLE) {
        uint8_t number_turn = (uint8_t)(
            knobNr == 1u &&
            menu_activePage == LOAD_PAGE &&
            ((menu_instrumentLoadActive && !menu_instrumentSaveMode) ||
             (!menu_instrumentLoadActive &&
              (menu_saveOptions.what == SAVE_TYPE_KIT ||
               menu_saveOptions.what == SAVE_TYPE_KIT_MORPH))));

        if (!number_turn) {
#if DEV_MODE_LOGGING
            if (!menu_loadSavePotDropBurst) {
                menu_loadSavePotDropBurst = 1u;
                autosaveTrace_record(
                    AUTOSAVE_TRACE_STAGE_HCNAMES_PROVENANCE,
                    AUTOSAVE_TRACE_HCN_POT_DROPPED,
                    (uint32_t)knobNr |
                    ((uint32_t)menu_saveOptions.what << 8u) |
                    ((uint32_t)menu_activePage << 16u) |
                    ((uint32_t)(menu_storageBusy ? 1u : 0u) << 24u));
            }
#endif
            return;
        }
    }
#if DEV_MODE_LOGGING
    menu_loadSavePotDropBurst = 0u;
#endif

    switch (knobNr) {
    case 0:
        /*
         * Pot 1 is the type row's encoder turn (S104 P1, open item M1).
         *
         * What: puts the cursor on the type row in edit mode and hands the
         * delta to menu_handleLoadSaveMenu(), exactly as an encoder turn on
         * that row is handled: top level steps only this page's explicit type
         * list with wraparound (menu_nextRestoredLoadSaveType(): Load = Kit,
         * KitMrp, Scene, Bank, Pattern, Samples; Save = the first five);
         * nested Instrument Load steps the selected track's Instrument types
         * (menu_instrumentLoadStepType()); nested Instrument Save toggles
         * Normal/Morph. Every boundary the encoder applies comes with it
         * (index-read cancel, name-session flush, Scene-mask reset, busy
         * paint).
         * Why: pot 1 walked one combined ring (all Load types, every track's
         * Instrument options, all Save types, 14 nested-Save rows), so a turn
         * crossed Load <-> Save and entered or left nested Instrument modes
         * (user, S104 P1: "clamped to only the global load or save types in
         * the same way as the main encoder"). Nested modes are still entered
         * with the VOICE buttons and left with the Load/Save MODE button.
         * The storage lock above still drops a pot-1 turn while storage is
         * busy (S090 P1: pots keep the full lock).
         * Inputs: delta. Outputs: menu_saveOptions.state, editModeActive, the
         * encoder's type step. Affiliates: menu_handleLoadSaveMenu(),
         * menu_nextRestoredLoadSaveType(), menu_instrumentLoadStepType().
         */
        menu_saveOptions.state = SAVE_STATE_EDIT_TYPE;
        editModeActive = 1u;
        menu_handleLoadSaveMenu(delta, 0u);
        break;

    case 1:
        if (menu_instrumentLoadActive && menu_instrumentSaveMode) {
            menu_saveOptions.state = SAVE_STATE_EDIT_NAME1;
            editModeActive = 1u;
        } else {
            menu_saveOptions.state = SAVE_STATE_EDIT_PRESET_NR;
            editModeActive = 1u;
            menu_handleLoadSaveMenu(delta, 0u);
        }
        break;

    case 2:
        if (editModeActive) {
            editModeActive = 0u;
        } else {
            menu_handleLoadSaveMenu(delta, 0u);
        }
        break;

    case 3:
        if (menu_saveOptions.state >= SAVE_STATE_EDIT_NAME1 &&
            menu_saveOptions.state <= SAVE_STATE_EDIT_NAME8) {
            editModeActive = 1u;
            menu_handleLoadSaveMenu(delta, 0u);
        }
        break;

    default:
        return;
    }

    /*
     * Coalesce Load/Save pot repaints through the shared knob service.
     *
     * What: pots 2-4 (slot number, cursor, character) now only raise
     * menu_knobs_dirty; menu_serviceKnobRepaint() repaints at most once per
     * LCD_LIMIT_TICKS_PER_REFRESH (20 ms) and sends changed characters only.
     * Pot 1 still repaints in full because it changes the type row's layout.
     * Why: the former menu_repaintAll() on every delta invalidated the LCD shadow,
     * so each pot step queued a whole 32-character frame (~70 queue ops, ~70 ms on
     * the TIM7 nibble machine). While one frame drained the next did not fit and
     * was deferred, which made the Save name editor lag far behind the same pots
     * on the VOICE pages (S082 P0 §5.1). Pot behaviour is unchanged (S14).
     * Inputs: knob index and the delta already applied to Menu state above.
     * Outputs: menu_knobs_dirty for pots 2-4; an immediate full repaint for pot 1.
     * Accessors: menu_parseKnobDelta() (sole caller).
     * Affiliates: menu_serviceKnobRepaint(), main.c service_knob_repaint(),
     * sendDisplayBuffer(), menu_repaintLoadSavePage().
     */
    if (knobNr == 0u) {
        if (!menu_storageBusy)
            menu_repaintAll();
    } else {
        menu_knobs_dirty = 1u;
    }
}

uint8_t menu_loadSaveBarButtonPressed(uint8_t advance)
{
    char *name;
    uint8_t ci;

    if ((menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) ||
        menu_storageBusy || menu_loadSaveCommandActive ||
        menu_saveOptions.state < SAVE_STATE_EDIT_NAME1 ||
        menu_saveOptions.state > SAVE_STATE_EDIT_NAME8)
        return 0u;
    name = menu_loadSaveActiveNameBuffer();
    if (!name)
        return 0u;

    ci = (uint8_t)(menu_saveOptions.state - SAVE_STATE_EDIT_NAME1);
    if (advance) {
        /*
         * BAR2 is cursor-forward (S082 S14).
         *
         * What: moves the underline cursor one cell right and leaves every character
         * of the name exactly as it is; at the last cell the press is consumed and
         * changes nothing. Edit brackets close as before.
         * Why: the former insert-space-forward blanked the next cell, so stepping
         * right through an existing name destroyed it (user, S082).
         * Inputs: menu_saveOptions.state (NAME1..NAME8) and the active name buffer.
         * Outputs: the cursor state only; no name byte is written.
         * Accessors: buttonHandler.c BUT_BAR2 press.
         * Affiliates: BAR1 backspace (unchanged), menu_loadSaveActiveNameBuffer(),
         * menu_repaint() (incremental: a cursor move changes two cells).
         */
        if (ci < 7u) {
            menu_saveOptions.state++;
        } else {
            editModeActive = 0u;
            menu_repaint();
            return 1u;
        }
    } else {
        /*
         * BAR1 is delete/backspace.
         *
         * It blanks exactly the current character, exits edit brackets, then
         * moves the underline cursor left when there is a previous character.
         */
        name[ci] = ' ';
        if (ci > 0u)
            menu_saveOptions.state--;
    }
    editModeActive = 0u;
    menu_repaint();
    return 1u;
}

/* -----------------------------------------------------------------------
** upr_three — uppercase 3 chars in place (exact port from original)
** ----------------------------------------------------------------------- */
void upr_three(char *buf)
{
    if (*buf >= 'a' && *buf <= 'z') (*buf) -= 32;
    buf++;
    if (*buf >= 'a' && *buf <= 'z') (*buf) -= 32;
    buf++;
    if (*buf >= 'a' && *buf <= 'z') (*buf) -= 32;
}

/* -----------------------------------------------------------------------
** Utility: number → string formatting (exact port)
** ----------------------------------------------------------------------- */
void numtostrpu(char *buf, uint8_t num, char pad)
{
    if (num > 99) { buf[0]=(char)('0'+(num/100)); num%=100; }
    else            buf[0]=pad;
    if (num > 9)  { buf[1]=(char)('0'+(num/10));  num%=10; }
    else if (buf[0]==pad) buf[1]=pad;
    else          buf[1]='0';
    buf[2]=(char)('0'+num);
}

static void menu_formatPresetNumber3(char *dst, uint16_t zero_based_slot)
{
    uint16_t display = zero_based_slot;

    /*
     * Format library folder numbers independently from byte-valued parameters.
     *
     * Kit/Scene and other library slots now span 000..999, with slot 000 a
     * real save/load location. numtostrpu() remains a uint8_t helper for menu
     * parameter values, so this helper keeps Load/Save folder display from
     * wrapping above 255 and avoids the old slot+1 presentation.
     */
    if (display > 999u)
        display = 999u;
    dst[0] = (char)('0' + (display / 100u));
    dst[1] = (char)('0' + ((display / 10u) % 10u));
    dst[2] = (char)('0' + (display % 10u));
}

void numtostrps(char *buf, int8_t num)
{
    if (num > 99)      { buf[0]=(char)('0'+(num/100)); num=(int8_t)(num%100); }
    else if (num < 0)  { buf[0]='-'; num=(int8_t)(-num); }
    else               buf[0]=' ';
    if (num > 9)       { buf[1]=(char)('0'+(num/10)); num=(int8_t)(num%10); }
    else if (buf[0]<'0') buf[1]=' ';
    else               buf[1]='0';
    buf[2]=(char)('0'+num);
}

void numtostru(char *buf, uint8_t num)
{
    uint8_t b=0;
    if (num>99) { buf[b++]=(char)('0'+(num/100)); num%=100; if(num<10) buf[b++]='0'; }
    if (num>9)  { buf[b++]=(char)('0'+(num/10));  num%=10; }
    buf[b]=(char)('0'+num);
}

static void menu_formatCpuUsePercent3(char *buf)
{
    uint8_t pct = menu_cpuUseAvgPercent;
    if (pct > 100u) pct = 100u;
    numtostrpu(buf, pct, ' ');
}

static void menu_formatCpuUsePercent4(char *buf)
{
    uint8_t pct = menu_cpuUseAvgPercent;
    if (pct > 100u) pct = 100u;
    numtostrpu(buf, pct, ' ');
    buf[3] = '%';
}

/*
 * Format the retained Pattern StoreUse value for a compact row cell.
 *
 * What: produce the same right-justified three-character field as the CPU
 * widget, saturated at 99 because the Global cell has two visible digits.
 * Inputs: menu_patStoreUsePercent captured on Global entry. Output: three
 * characters in the caller's value buffer. Affiliate: menu_repaintGeneric().
 */
static void menu_formatPatStoreUsePercent3(char *buf)
{
    uint8_t pct = menu_patStoreUsePercent;

    if (pct > 99u)
        pct = 99u;
    numtostrpu(buf, pct, ' ');
}

/*
 * Format the retained Pattern StoreUse value for the click-in view.
 *
 * What: append a percent sign to the three-character right-justified value.
 * Inputs: the same one-byte Global-page snapshot as the row formatter. Output:
 * four characters in the edit display buffer. Affiliate:
 * menu_displayPatStoreUseEdit().
 */
static void menu_formatPatStoreUsePercent4(char *buf)
{
    uint8_t pct = menu_patStoreUsePercent;

    if (pct > 99u)
        pct = 99u;
    numtostrpu(buf, pct, ' ');
    buf[3] = '%';
}

/*
 * Bus-compressor readout hold (S095 P4 C5; 8 B .bss, approved 2026-11-13).
 *
 * What: the loudest detector power and the deepest reduction seen since the
 * readout last painted, -1 / +1 meaning "nothing seen". Why: the cell
 * repaints at the CPU widget's cadence (500 ms); a drum bus's reduction
 * changes every hit, so an instant read would show noise. The hold is fed
 * every foreground pass while the readout is visible
 * (menu_busCompGrSample()) and cleared when it paints.
 * Affiliates: busComp_meterRaw(), menu_formatBusCompGr3(),
 * menu_displayBusCompGrEdit().
 */
static float menu_busCompPowerHold = -1.0f;
static float menu_busCompGrHold = 1.0f;

/* Take one meter reading into the hold (foreground, every pass while shown). */
static void menu_busCompGrSample(void)
{
    float power;
    float gr;

    if (!busComp_meterRaw(&power, &gr))
        return;
    menu_busCompPowerHold = fmaxf(menu_busCompPowerHold, power);
    menu_busCompGrHold = fminf(menu_busCompGrHold, gr);
}

/*
 * The held reduction in whole dB, or 0 with `off` when the compressor is
 * off. Clears the hold. Output: nonzero when a value exists.
 * S095 P4 F2: a paint with no sample since the last one (the first paint on
 * arriving at the cell, a second repaint in the same pass) reads the meter
 * once directly instead of showing `off`; `off` means busComp_meterRaw()
 * returned 0, i.e. `cmp` is off.
 */
static uint8_t menu_busCompGrTake(int8_t *level_db, int8_t *gr_db)
{
    uint8_t have = (uint8_t)(menu_busCompGrHold <= 0.0f);
    float l;

    if (!have) {
        menu_busCompGrSample();
        have = (uint8_t)(menu_busCompGrHold <= 0.0f);
    }
    if (have) {
        l = 3.0103f * log2f(menu_busCompPowerHold + 1.0e-12f);
        *level_db = (int8_t)((l < -99.0f) ? -99 : (int32_t)lrintf(l));
        *gr_db = (int8_t)((menu_busCompGrHold < -99.0f) ? -99
                          : (int32_t)lrintf(menu_busCompGrHold));
    }
    menu_busCompPowerHold = -1.0f;
    menu_busCompGrHold = 1.0f;
    return have;
}

/*
 * Compact cell: the held reduction in signed dB, written as the +-63 rows
 * write signed values (numtostrps(): "  0", "- 6", "-12"), or "off".
 */
static void menu_formatBusCompGr3(char *buf)
{
    int8_t level;
    int8_t gr;

    if (!menu_busCompGrTake(&level, &gr)) {
        memcpy(buf, "off", 3u);
        return;
    }
    numtostrps(buf, gr);
}

/*
 * Click-in view: "Comp in / GR" over "in-18dB gr -6dB" (input level from the
 * 5 ms detector, held reduction), or "off" when cmp is off.
 */
static void menu_displayBusCompGrEdit(void)
{
    static const char title[] = "Comp in / GR";
    int8_t level;
    int8_t gr;
    uint8_t i;

    memset(&editDisplayBuffer[0][0], ' ', 16u);
    memset(&editDisplayBuffer[1][0], ' ', 16u);
    for (i = 0u; i < sizeof(title) - 1u && i < 16u; i++)
        editDisplayBuffer[0][i] = title[i];
    if (!menu_busCompGrTake(&level, &gr)) {
        memcpy(&editDisplayBuffer[1][13], "off", 3u);
        return;
    }
    memcpy(&editDisplayBuffer[1][0], "in", 2u);
    numtostrps(&editDisplayBuffer[1][2], level);
    memcpy(&editDisplayBuffer[1][5], "dB gr", 5u);
    numtostrps(&editDisplayBuffer[1][11], gr);
    memcpy(&editDisplayBuffer[1][14], "dB", 2u);
}

static void setNoteName(uint8_t num, char *buf)
{
    uint8_t n = num % 12;
    buf[0] = (char)((n>8 ? 60 : 67) + ((n+(n>4))/2));
    buf[1] = (n<5 && (n&1)) || (n>5 && !(n&1)) ? '#' : ' ';
    buf[2] = (char)(48+(num/12));
}

/* -----------------------------------------------------------------------
** Menu table lookup helpers
** ----------------------------------------------------------------------- */
static uint8_t getMaxEntriesForMenu(uint8_t menuId)
{
    switch (menuId) {
    /* S087 P3: the built-in transients, then one sNN entry per installed
     * sample (transient_entryCount()); the menu clamp uses this count. */
    case MENU_TRANS:         return transient_entryCount();
    case MENU_AUDIO_OUT:     return (uint8_t)outputNames[0][0];
    case MENU_FILTER:        return (uint8_t)filterTypes[0][0];
    case MENU_SYNC_RATES:    return (uint8_t)syncRateNames[0][0];
    case MENU_LFO_WAVES:     return (uint8_t)lfoWaveNames[0][0];
    case MENU_RETRIGGER:     return (uint8_t)retriggerNames[0][0];
    case MENU_SEQ_QUANT:     return (uint8_t)quantisationNames[0][0];
    case MENU_MIDI:          return (uint8_t)midiModes[0][0];
    case MENU_NEXT_PATTERN:  return (uint8_t)nextPatternNames[0][0];
    /* S087 D: callers without a cell see the stock list; the cell clamp below
     * uses the type/list count. */
    case MENU_WAVEFORM:      return (uint8_t)waveformNames[0][0];
    case MENU_OSC_TYPE:      return (uint8_t)OSC_TYPE_SELECTABLE;  /* S087 B */
    case MENU_MIDI_ROUTING:  return (uint8_t)midiRoutingNames[0][0];
    case MENU_MIDI_FILTERING:return (uint8_t)midiFilterNames[0][0];
    case MENU_PPQ:           return (uint8_t)ppqNames[0][0];
    case MENU_EXT_SYNC:      return (uint8_t)extSyncNames[0][0];
    case MENU_TRACK_SCALE:    return (uint8_t)STEP_SCALE_COUNT;
    default: return 0;
    }
}

/*
 * Short s/l/w code for a user entry (S087 stage D; P0 §4.3, §12.4).
 *
 * What:       prefix + two digits (01..99) or A0.. for 100+.
 * Why:        samples, loops and wavetables share one code layout; the
 *             catalogue holds at most 128 of each.
 * Inputs:     prefix 's'/'l'/'w', zero-based index, buf[3].
 * Outputs:    3 characters.
 * Accessors:  menu_formatWaveCell(), getMenuItemNameForValue().
 * Affiliates: storage_displayNameFromLfn().
 */
static void menu_formatUserShortName(char prefix, uint8_t index, char *buf)
{
    uint8_t display = (uint8_t)(index + 1u);

    buf[0] = prefix;
    if (display <= 99u) {
        buf[1] = (char)('0' + (display / 10u));
        buf[2] = (char)('0' + (display % 10u));
        return;
    }

    index = (uint8_t)(display - 100u);
    buf[1] = (char)('A' + (index / 10u));
    buf[2] = (char)('0' + (index % 10u));
}

/*
 * Format one oscillator wave cell (S087 stage D; S087 P2).
 *
 * What:       the 8-character name and the 3-character code of the entry a
 *             wave value selects:
 *             - osc1 under wav: the stock name, no code;
 *             - osc1 under pwm: Tri/Saw/Rec (S099 P1 §15.10), without a
 *               compact code;
 *             - osc1 under smp/slp/wtb: the item's catalogue name and
 *               sNN/lNN/wNN; both blank when the type has no item at that
 *               value;
 *             - a modulator: the stock name for 0..OSC_SAMPLE_START-1, then the
 *               flat list: every sample (s), every sample as a loop (l), every
 *               wavetable (w) (S087 P0 §12.4); blank past the end;
 *             - no instrument cell: the stock name, else blank.
 * Why:        S087 P0 §4.3/§12.4: one formatter for the single-parameter view,
 *             the compact cells and the automation display. S087 P2: the
 *             catalogue getters write a terminating NUL after 8 characters, so
 *             the name is read into a 9-byte local and 8 characters are copied
 *             out (the single-parameter view showed character 0 in column 9);
 *             the list bounds are computed in 16 bits (2 x 128 samples wrapped
 *             a uint8_t to 0).
 * Inputs:     cell (instrument cell, or NULL), value, nameDst[8], codeDst[3].
 * Outputs:    nameDst[0..7] and codeDst[0..2], space-padded, not terminated.
 * Accessors:  menu_formatWaveValue3(), the single-parameter edit painter.
 * Affiliates: instrumentManager_osc1Type(), sampleMemory_getDisplayName(),
 *             sampleMemory_getWavetableName(), menu_formatUserShortName().
 */
static void menu_formatWaveCell(const menu_cell_t *cell, uint8_t value,
                                char *nameDst, char *codeDst)
{
    const uint8_t stock = (uint8_t)waveformNames[0][0];
    const uint16_t samples = sampleMemory_getNumSamples();
    const uint16_t tables = sampleMemory_getNumWavetables();
    const uint8_t isInstrument = (uint8_t)(cell &&
        cell->kind == MENU_CELL_INSTRUMENT && cell->descriptor);
    const uint8_t isOsc1 = (uint8_t)(isInstrument &&
        strcmp(cell->descriptor->file_key, "osc1_wave") == 0);
    /* S105 P1 A8: Katran's kat_b_wave is named like osc1_wave, by Osc 2's
     * own type (instrumentManager_katranOsc2Type()); isOscRow covers both */
    const uint8_t isKatB = (uint8_t)(isInstrument &&
        strcmp(cell->descriptor->file_key, "kat_b_wave") == 0);
    const uint8_t isOscRow = (uint8_t)(isOsc1 || isKatB);
    const uint8_t type = isOsc1 ? instrumentManager_osc1Type(cell->slot)
                       : (isKatB ? instrumentManager_katranOsc2Type(cell->slot)
                                 : (uint8_t)OSC_TYPE_WAV);
    char name[SAMPLE_DISPLAY_NAME_LEN + 1u];
    char prefix;
    uint8_t index;

    memset(nameDst, ' ', SAMPLE_DISPLAY_NAME_LEN);
    memset(codeDst, ' ', 3u);
    /*
     * S093 P8: an Alkaline slot's osc1 under wav lists Saw, Sqr, Tri; S099
     * P1: under pwm Saw, Sqr, Tri, R-S (S099 P2: REx dropped).
     *
     * What:       value -> the list's name (alkWaveNames under wav,
     *             alkPwmWaveNames under pwm), copied to the name and
     *             compact-code fields; any other value names nothing (blank),
     *             as a Drum value past its list.
     * Why:        the stock list (waveformNames: Sin, Tri, ...) is not the
     *             Alkaline's; the voice plays Saw for 0, Sqr for 1, Tri for 2
     *             and (pwm) R-S for 3. Under wtb the Alkaline
     *             cell takes the shared branch below (wNN, the table name).
     * Accessors:  menu_formatWaveValue3() (compact cells, overlays, the voice
     *             automation display), the single-parameter painter.
     */
    if (isOsc1 && (type == OSC_TYPE_WAV || type == OSC_TYPE_PWM) &&
        instrumentManager_runtimeEngine(cell->slot) == INSTRUMENT_TYPE_ALK) {
        const char (*const names)[4] = (type == OSC_TYPE_PWM) ? alkPwmWaveNames
                                                              : alkWaveNames;

        if (value < (uint8_t)names[0][0]) {
            memcpy(nameDst, names[value + 1u], 3u);
            memcpy(codeDst, names[value + 1u], 3u);
        }
        return;
    }
    /*
     * S096 P1: a Tetrakt sample row (tkt_sample_a..d) names the installed
     * sample at its value: the catalogue's 8-character name and its sNN code.
     * S104 P1: values samples .. 2 x samples - 1 (below 128) name the same
     * sample looped, with the lNN code, as the Drum family's modulator list.
     * A value past the list names nothing (blank, "---" in the compact cell).
     * The count is the row's clamp (instrumentManager_waveDomainMax()).
     */
    if (isInstrument && strncmp(cell->descriptor->file_key, "tkt_sample_", 11u) == 0) {
        if (value < samples) {
            sampleMemory_getDisplayName(value, name);
            memcpy(nameDst, name, SAMPLE_DISPLAY_NAME_LEN);
            menu_formatUserShortName('s', value, codeDst);
        } else if (value < (uint16_t)(2u * samples) && value < 128u) {
            const uint8_t looped = (uint8_t)(value - samples);

            sampleMemory_getDisplayName(looped, name);
            memcpy(nameDst, name, SAMPLE_DISPLAY_NAME_LEN);
            menu_formatUserShortName('l', looped, codeDst);
        }
        return;
    }
    /*
     * S095 P2 (C-D20): a Colloid slot's osc1 under wav lists Saw, Rec, Tri,
     * Sin (colWaveNames); S099 P1: under pwm its own list Tri, Saw, Rec,
     * R-S (colPwmWaveNames, the branch below; §15.10: no Sin; S099 P2: no
     * REx); under wtb the shared
     * catalogue branch (wNN, the table name). S103 P1: a Katran slot's osc1
     * under wav lists the same four (the Katran plays the Colloid's
     * band-limited rows); under pwm the shared Tri/Saw/Rec branch below names
     * it.
     */
    if (isOscRow && type == OSC_TYPE_WAV &&
        (instrumentManager_runtimeEngine(cell->slot) == INSTRUMENT_TYPE_COL ||
         instrumentManager_runtimeEngine(cell->slot) == INSTRUMENT_TYPE_KAT)) {
        if (value < COL_WAVE_COUNT) {
            memcpy(nameDst, colWaveNames[value + 1u], 3u);
            memcpy(codeDst, colWaveNames[value + 1u], 3u);
        }
        return;
    }
    /*
     * S099 P1: a Colloid slot's osc1 under pwm (Tri Saw Rec R-S; §15.10:
     * Sin dropped; S099 P2: REx dropped).
     *
     * What:       value 0..COL_PWM_WAVE_COUNT - 1 -> colPwmWaveNames; any
     *             other value names nothing. No compact code (the shared pwm
     *             branch has none either).
     * Why:        the shared branch below names the drum engines' four from
     *             waveformNames, which ends at Noi; the drum family has no
     *             chopped waves (plan P-F, deferred).
     */
    if (isOsc1 && type == OSC_TYPE_PWM &&
        instrumentManager_runtimeEngine(cell->slot) == INSTRUMENT_TYPE_COL) {
        if (value < COL_PWM_WAVE_COUNT)
            memcpy(nameDst, colPwmWaveNames[value + 1u], 3u);
        return;
    }
    /*
     * S094 P1 S3: osc1 under pwm names Tri, Saw, Rec.
     *
     * What:       value 0..OSC_PWM_WAVE_COUNT - 1 maps to the stock name
     *             TRI + value (S099 P1 §15.10: pwm Sin dropped, the pwm byte
     *             is the pwm list's own index, OSC_PWM_TRI 0); an
     *             out-of-range value remains blank. PWM has no compact code.
     * Why:        under pwm the wav byte selects one of three stock waves with
     *             a pulse-width form. The catalogue branch below would read
     *             the same value as a sample or wavetable index.
     * Accessors:  menu_formatWaveValue3() and the single-parameter painter.
     */
    if (isOscRow && type == OSC_TYPE_PWM) {
        if (value < OSC_PWM_WAVE_COUNT)
            memcpy(nameDst, waveformNames[TRI + value + 1u], 3u);
        return;
    }
    if (isOscRow && type != OSC_TYPE_WAV) {
        /* osc1 under smp/slp/wtb: the value is the item index. */
        if (type == OSC_TYPE_WTB) {
            if (value >= tables)
                return;
            prefix = 'w';
        } else {
            if (value >= samples)
                return;
            prefix = (type == OSC_TYPE_SMP) ? 's' : 'l';
        }
        index = value;
    } else if (value < stock) {
        /* A stock wave: osc1 under wav, a modulator, or no cell. */
        memcpy(nameDst, waveformNames[value + 1u], 3u);
        return;
    } else if (isInstrument && !isOscRow) {
        /* A modulator's flat list after the stock waves. */
        const uint16_t entry = (uint16_t)(value - stock);

        if (entry < samples) {
            prefix = 's';
            index = (uint8_t)entry;
        } else if (entry < (uint16_t)(2u * samples)) {
            prefix = 'l';
            index = (uint8_t)(entry - samples);
        } else if (entry < (uint16_t)(2u * samples + tables)) {
            prefix = 'w';
            index = (uint8_t)(entry - 2u * samples);
        } else {
            return;
        }
    } else {
        /* osc1 under wav past the stock list, or no cell: nothing. */
        return;
    }

    if (prefix == 'w')
        sampleMemory_getWavetableName(index, name);
    else
        sampleMemory_getDisplayName(index, name);
    memcpy(nameDst, name, SAMPLE_DISPLAY_NAME_LEN);
    menu_formatUserShortName(prefix, index, codeDst);
}

/*
 * Three-character text of an oscillator wave value (S087 P2).
 *
 * What:       the entry's code (sNN/lNN/wNN) for user content, the stock name
 *             for a stock wave, "---" when the value selects nothing (osc1
 *             under smp/slp/wtb with no item at that value).
 * Why:        the compact cells and the value overlays formatted wav through
 *             getMenuItemNameForValue(), which knows only the stock names and
 *             sNN: osc1 under smp/slp/wtb showed a stock name for its item,
 *             and the modulators' l and w entries showed sNN (S087 P2 hardware
 *             report).
 * Inputs:     cell (an instrument wave cell), value, out[3].
 * Outputs:    out[0..2], not terminated.
 * Accessors:  va_formatValue3(), menu_formatCellValue3(),
 *             menu_formatVoiceAutomationValue3().
 * Affiliates: menu_formatWaveCell(); MENU_WAVEFORM.
 */
static void menu_formatWaveValue3(const menu_cell_t *cell, uint8_t value,
                                  char out[3])
{
    char name[SAMPLE_DISPLAY_NAME_LEN];
    char code[3];

    menu_formatWaveCell(cell, value, name, code);
    if (code[0] != ' ')
        memcpy(out, code, 3u);
    else if (name[0] != ' ')
        memcpy(out, name, 3u);
    else
        memcpy(out, menuText_dash, 3u);
}

/*
 * Whether a cell is the transient wav cell of a WFd slot (S089 P2).
 *
 * What:       1 for an instrument cell whose descriptor is transient_wave on a
 *             slot whose chain is VOICE_CHAIN_WAVEFOLDER; else 0.
 * Why:        under WFd the wav byte selects a fold type, so its names
 *             (foldTypeNames) and count (VOICE_FOLD_COUNT) replace the
 *             transient list's; every other cell keeps the MENU_TRANS path.
 * Inputs:     cell (may be NULL).  Outputs: 0/1.
 * Accessors:  menu_formatCellValue3(), va_formatValue3(), menu_clampCellValue(),
 *             the single-parameter edit painter, menu_instrumentCellLabels().
 * Affiliates: instrumentManager_slotVoiceChain(); foldTypeNames.
 */
static uint8_t menu_cellIsFoldWave(const menu_cell_t *cell)
{
    return (uint8_t)(cell && cell->kind == MENU_CELL_INSTRUMENT &&
        cell->descriptor &&
        strcmp(cell->descriptor->file_key, "transient_wave") == 0 &&
        instrumentManager_slotVoiceChain(cell->slot) ==
            VOICE_CHAIN_WAVEFOLDER);
}

/*
 * The Spc chain's five cells (S101 P3 §6.4, decided).
 *
 * What:       menu_spaceRole() names the role a descriptor plays on a slot
 *             whose chain is Spc (VOICE_CHAIN_SPACE): transient_wave = spread,
 *             transient_vol = feedback, transient_freq = time,
 *             instrument_decimation = tone (`spt`), instrument_drive = level
 *             (`spc`); MENU_SPC_NONE for every other row, chain or type
 *             (instrumentManager_slotVoiceChain() is T+D for non-drum types).
 *             menu_cellSpaceRole() is the same for a cell.
 *             menu_formatSpaceValue3() writes the value text of the two cells
 *             whose display changes: spread as a number 0..127 (the row's
 *             dtype is the transient list), feedback with the one bipolar law
 *             (value - 63, as DTYPE_PM63); 0 for the others (their numeric
 *             display is already right).
 *             menu_instrumentShortLabel() is the 3-character cell name: the
 *             Spc name for those five, the descriptor's own otherwise.
 * Why:        the stored rows and their bytes are unchanged in every chain
 *             (switching back restores the transient, the drive and the
 *             SRR); only the labels and two value texts follow the chain, as
 *             under WFd. The mix-page cells read spt and spc, never empty
 *             (your decision).
 * Accessors:  the page header, the cell and automation value painters, the
 *             single-parameter view, the value clamp and the automation max.
 */
/* MENU_SPC_* roles: defined with the forward declarations above. */

static const char menu_spcShort[MENU_SPC_COUNT][4] = {
    "", "spr", "fbk", "tim", "spt", "spc",
};
static const char *const menu_spcLong[MENU_SPC_COUNT] = {
    "", "Spread", "Feedback", "Time", "Tone", "Level",
};

static uint8_t menu_spaceRole(uint8_t slot, const ParamDescriptor *descriptor)
{
    if (!descriptor ||
        instrumentManager_slotVoiceChain(slot) != VOICE_CHAIN_SPACE)
        return MENU_SPC_NONE;
    if (strcmp(descriptor->file_key, "transient_wave") == 0)
        return MENU_SPC_SPREAD;
    if (strcmp(descriptor->file_key, "transient_vol") == 0)
        return MENU_SPC_FEEDBACK;
    if (strcmp(descriptor->file_key, "transient_freq") == 0)
        return MENU_SPC_TIME;
    if (strcmp(descriptor->file_key, "instrument_decimation") == 0)
        return MENU_SPC_TONE;
    if (strcmp(descriptor->file_key, "instrument_drive") == 0)
        return MENU_SPC_LEVEL;
    return MENU_SPC_NONE;
}

static uint8_t menu_cellSpaceRole(const menu_cell_t *cell)
{
    if (!cell || cell->kind != MENU_CELL_INSTRUMENT || !cell->descriptor)
        return MENU_SPC_NONE;
    return menu_spaceRole(cell->slot, cell->descriptor);
}

static uint8_t menu_formatSpaceValue3(uint8_t role, uint8_t value, char *out)
{
    switch (role) {
    case MENU_SPC_SPREAD:
        numtostrpu(out, (uint8_t)((value > 127u) ? 127u : value), ' ');
        return 1u;
    case MENU_SPC_FEEDBACK:
        numtostrps(out, (int8_t)(((value > 127u) ? 127u : value) - 63));
        return 1u;
    default:
        return 0u;
    }
}

static const char *menu_instrumentShortLabel(uint8_t slot,
                                             const ParamDescriptor *descriptor)
{
    const uint8_t role = menu_spaceRole(slot, descriptor);

    if (role != MENU_SPC_NONE)
        return menu_spcShort[role];
    return descriptor ? menuLabel_short(descriptor->short_id) : "";
}

/*
 * Category and long name of an instrument cell, by chain (S089 P2).
 *
 * What:       the descriptor's category/long name, except for the three
 *             transient rows of a WFd slot, which read "WavFldr" and:
 *               transient_wave  "FoldType"
 *               transient_vol   "Depth"
 *               transient_freq  by fold type: "Bias" (Tri, Sin, TrI),
 *                               "Decay" (TrD, SnD), "Asymmtry" (Asn),
 *                               "Harmonic" (Chb), "Ratio" (Fd2).
 *             The 3-character short names (wav vol frq) are unchanged.
 * Why:        plan §5 step 5: the same three cells mean different things per
 *             chain; only the labels change, never the stored values.
 * Inputs:     slot, descriptor, cat/lng (outputs, never NULL on return).
 * Outputs:    *cat, *lng.
 * Accessors:  the single-parameter view header (menu.c:14452-14456), the
 *             step-automation target line (14168-14182) and the modulation
 *             target full display (6290-6291).
 * Affiliates: instrumentManager_slotVoiceChain(), instrumentManager_slotFoldType().
 */
static void menu_instrumentCellLabels(uint8_t slot,
                                      const ParamDescriptor *descriptor,
                                      const char **cat, const char **lng)
{
    static const char *const frqNames[VOICE_FOLD_COUNT] = {
        "Bias", "Decay", "Bias", "Decay", "Asymmtry", "Harmonic", "Bias",
        "Ratio",
    };

    *cat = menuLabel_cat(descriptor->cat_id);
    *lng = menuLabel_long(descriptor->long_id);
    /* S101 P3: under Spc the five space cells read "Spatial" and their role. */
    {
        const uint8_t role = menu_spaceRole(slot, descriptor);

        if (role != MENU_SPC_NONE) {
            *cat = "Spatial";
            *lng = menu_spcLong[role];
            return;
        }
    }
    /*
     * S103 P6: a Colloid in a mono route uses spr / mot for the filter mix
     * (spr the A / B balance, mot serial <-> parallel; ColloidVoice.c
     * col_monoMixControl()), so their long view reads "Filter Balance" and
     * "Filter Ser>Par" there instead of the stack's "Unison Spread / Motion".
     * The short labels stay spr / mot (your names for them). Keyed by file
     * key, as the WFd rule below.
     */
    if (instrumentManager_slotColloidMono(slot)) {
        if (strcmp(descriptor->file_key, "col_spread") == 0) {
            *cat = menuLabel_cat(CAT_FILTER);
            *lng = "Balance";
            return;
        }
        if (strcmp(descriptor->file_key, "col_motion") == 0) {
            *cat = menuLabel_cat(CAT_FILTER);
            *lng = "Ser>Par";
            return;
        }
    }
    if (instrumentManager_slotVoiceChain(slot) != VOICE_CHAIN_WAVEFOLDER)
        return;
    if (strcmp(descriptor->file_key, "transient_wave") == 0) {
        *cat = "WavFldr";
        *lng = "FoldType";
    } else if (strcmp(descriptor->file_key, "transient_vol") == 0) {
        *cat = "WavFldr";
        *lng = "Depth";
    } else if (strcmp(descriptor->file_key, "transient_freq") == 0) {
        *cat = "WavFldr";
        *lng = frqNames[instrumentManager_slotFoldType(slot)];
    }
}

/*
 * Name of a user one-shot transient entry (S087 P3).
 *
 * What:       for a transient value from TRANSIENT_USER_FIRST on that selects
 *             an installed sample, copies the sample's 8-character catalogue
 *             name into nameDst; any other value leaves nameDst unchanged.
 * Why:        the single-parameter view names the selected sample, as it does
 *             for a modulator s entry. The catalogue getter writes a NUL after
 *             8 characters, so the name is read into a 9-byte local first.
 * Inputs:     value (the transient row value), nameDst[8].
 * Outputs:    nameDst[0..7], not terminated.
 * Accessors:  the single-parameter edit painter (MENU_TRANS).
 * Affiliates: sampleMemory_getDisplayName(), TRANSIENT_USER_FIRST,
 *             getMenuItemNameForValue() (the sNN code).
 */
static void menu_formatTransientName(uint8_t value, char *nameDst)
{
    char name[SAMPLE_DISPLAY_NAME_LEN + 1u];

    if (value < TRANSIENT_USER_FIRST ||
        (uint8_t)(value - TRANSIENT_USER_FIRST) >= sampleMemory_getNumSamples())
        return;
    sampleMemory_getDisplayName((uint8_t)(value - TRANSIENT_USER_FIRST), name);
    memcpy(nameDst, name, SAMPLE_DISPLAY_NAME_LEN);
}

/*
 * Name table of a tagged DTYPE_ON_OFF cell (S088 D12; S089 P2; S093 P4).
 *
 * What:       returns the 3-character name table for a dtype high-nibble tag:
 *             ONOFF_TAG_VOICE_CHAIN -> voiceChainNames (T+D, WFd);
 *             ONOFF_TAG_ALK_TYPE -> alkTypeNames (wav, wtb; S093 P8); every
 *             ONOFF_TAG_COL_* -> the Colloid's lists (S095 P2/P3, S096 P3);
 *             ONOFF_TAG_TKT_LAYERS -> tktLayerNames; every other non-zero
 *             tag -> oscRunNames (rst, fre, itp), exactly as before.
 *             Entry [0][0] is the count; names start at [1].
 * Why:        one helper keeps display, clamp, automation max and the
 *             step-edit line in agreement for every tag. Its six callers in
 *             this file: l. 3387, 6570, 6864, 13869, 13915, 15099.
 * Inputs:     tag (dtype >> 4, non-zero).  Outputs: the table.
 * Accessors:  menu_formatCellValue3(), va_formatValue3(), menu_clampCellValue(),
 *             menu_automationValueMax(), menu_formatAutomationValue3(), the
 *             single-parameter step-edit display.
 * Affiliates: ONOFF_TAG_* / oscRunNames / voiceChainNames / alkTypeNames
 *             (MenuText.h).
 */
static const char (*menu_onoffTagNames(uint8_t tag))[4]
{
    switch (tag) {
    case ONOFF_TAG_VOICE_CHAIN: return voiceChainNames;
    case ONOFF_TAG_ALK_TYPE:    return alkTypeNames;
    /* S095 P2: the Colloid's selectors (MenuText.h ONOFF_TAG_COL_*) */
    case ONOFF_TAG_COL_ROUTE:      return colRouteNames;      /* S095 P3 F9 */
    case ONOFF_TAG_COL_FILT_TYPE:  return colFiltTypeNames;
    case ONOFF_TAG_COL_TYPE:       return colTypeNames;      /* S096 P3 */
    case ONOFF_TAG_TKT_LAYERS:     return tktLayerNames;      /* S096 P1 */
    case ONOFF_TAG_FX_TYPE:        return fxTypeNames;        /* S099 P1/P2 */
    case ONOFF_TAG_KAT_OSC_TYPE:   return katOscTypeNames;    /* S105 P1 A8 */
    case ONOFF_TAG_KAT_RING_MODE: return katRingModeNames;   /* S105 P1 A6 */
    default:                    return oscRunNames;
    }
}

static void getMenuItemNameForValue(uint8_t menuId, uint8_t curParmVal, char *buf)
{
    const char *p = menuText_dash;
    switch (menuId) {
    case MENU_TRANS:
        /* S087 P3: past the named modes (Snp, Ofs), the installed one-shots
         * as sNN (menu_formatTransientName() gives the 8-character name;
         * S101: the former built-in clicks are among them, LXR*.wav). */
        if (curParmVal < (uint8_t)transientNames[0][0]) {
            p = transientNames[curParmVal+1]; break;
        }
        if ((uint8_t)(curParmVal - TRANSIENT_USER_FIRST) <
            sampleMemory_getNumSamples()) {
            menu_formatUserShortName('s',
                (uint8_t)(curParmVal - TRANSIENT_USER_FIRST), buf);
            return;
        }
        break;   /* no such sample: "---" */
    case MENU_AUDIO_OUT:      p = outputNames[curParmVal+1];        break;
    case MENU_FILTER:         p = filterTypes[curParmVal+1];        break;
    case MENU_WAVEFORM:
        if (curParmVal < (uint8_t)waveformNames[0][0]) {
            p = waveformNames[curParmVal+1]; break;
        } else {
            menu_formatUserShortName('s',
                (uint8_t)(curParmVal - waveformNames[0][0]), buf);
            return;
        }
    case MENU_OSC_TYPE:
        /* S087 B: the typ table. */
        p = oscTypeNames[(curParmVal < OSC_TYPE_COUNT ? curParmVal : 0) + 1];
        break;
    case MENU_SYNC_RATES:     p = syncRateNames[curParmVal+1];      break;
    case MENU_LFO_WAVES:      p = lfoWaveNames[curParmVal+1];       break;
    case MENU_RETRIGGER:      p = retriggerNames[curParmVal+1];     break;
    case MENU_SEQ_QUANT:      p = quantisationNames[curParmVal+1];  break;
    case MENU_MIDI:           p = midiModes[curParmVal+1];          break;
    case MENU_NEXT_PATTERN:   p = nextPatternNames[curParmVal+1];   break;
    case MENU_MIDI_ROUTING:   p = midiRoutingNames[curParmVal+1];   break;
    case MENU_MIDI_FILTERING: p = midiFilterNames[curParmVal+1];    break;
    case MENU_PPQ:            p = ppqNames[curParmVal+1];           break;
    case MENU_EXT_SYNC:       p = extSyncNames[curParmVal+1];       break;
    case MENU_TRACK_SCALE: {
        /*
         * Track scale display formatter (S078 §2.3).
         *
         * Musical stops show their symbolic name (e.g. "/16"); all other CC
         * positions show the raw 7-bit value right-justified in three
         * characters. CC 0 is always the musical stop "/64", so bare "0" never
         * appears. Why: decimal multipliers are not informative on a
         * three-character display. Inputs: curParmVal 0..127. Outputs: pointer
         * to a static label for musical stops, or buf written directly for
         * numeric values. Affiliates: stepScale_shortName(),
         * stepScale_formatShort().
         */
        const char *name = stepScale_shortName((uint8_t)curParmVal);

        if (name) {
            p = name;
            break;
        }
        stepScale_formatShort((uint8_t)curParmVal, buf);
        return;
    }
    default: break;
    }
    buf[0]=p[0]; buf[1]=p[1]?p[1]:' '; buf[2]=p[2]?p[2]:' ';
}

static void menu_getLfoPolarityName(uint8_t value, char *buf)
{
    const char *p;
    uint8_t count = (uint8_t)lfoPolarityNames[0][0];

    /*
     * Format the dedicated LFO polarity dtype.
     *
     * Inputs: raw stored polarity value, expected to match mod_node_polarity_t
     * values 0..2. Output: a three-character LCD field. This cannot use the
     * packed DTYPE_MENU helper because that helper has only four high-nibble
     * bits for table ids; the previous id 16 wrapped to id 0 and displayed the
     * track-scale table. Keeping this helper local lets compact view,
     * single-parameter edit view, and clamp logic share the same table without
     * inventing a bogus menu-table id.
     */
    if (count == 0u) {
        memcpy(buf, menuText_dash, 3);
        return;
    }
    if (value >= count)
        value = (uint8_t)(count - 1u);
    p = lfoPolarityNames[value + 1u];
    buf[0] = p[0];
    buf[1] = p[1] ? p[1] : ' ';
    buf[2] = p[2] ? p[2] : ' ';
}

/*
 * Format the Drum osc2 mod mode (DTYPE_MIX_FM) (S085 P1).
 *
 * What:       writes "fm ", "mix", "snc" or "rng" for the stored values
 *             0..3. Any other byte shows "fm ", matching the render, whose
 *             switch defaults to fm (plan Q7).
 * Why:        the dtype grew from a two-value ternary to four values. One
 *             helper keeps the six display sites (compact cell, single
 *             parameter edit, value-automation search, automation value,
 *             repaint) identical.
 * Inputs:     value (the stored byte), buf (3 characters, not terminated).
 * Outputs:    buf[0..2].
 * Accessors:  va_formatValue3(), menu_formatCellValue3(),
 *             menu_formatAutomationValue3(), menu_repaintGeneric().
 * Affiliates: MenuText.h mixFmNames; DrumVoice.h DRUM_MOD_*;
 *             menu_clampCellValue() and menu_automationValueMax() (the same
 *             count).
 */
static void menu_getMixFmName(uint8_t value, char *buf)
{
    const uint8_t count = (uint8_t)mixFmNames[0][0];
    const char *p;

    if (value >= count)
        value = 0u;
    p = mixFmNames[value + 1u];
    buf[0] = p[0];
    buf[1] = p[1] ? p[1] : ' ';
    buf[2] = p[2] ? p[2] : ' ';
}

/* S085 P1: mixFmNames holds the count plus fm, mix, snc, rng (DRUM_MOD_COUNT). */
_Static_assert(sizeof(mixFmNames) / sizeof(mixFmNames[0]) == 5u,
               "mixFmNames must list the four Drum osc2 mod modes");

/* S086 P2: the wav list (stock waves) ends where the user samples start. */
_Static_assert((sizeof(waveformNames) / sizeof(waveformNames[0])) - 1u == OSC_SAMPLE_START,
               "waveformNames must list every waveform below OSC_SAMPLE_START");
/* S087 P3: the user one-shots follow the last named transient entry
 * (S101: Snp and Ofs only; the built-in clicks are card samples). */
_Static_assert((sizeof(transientNames) / sizeof(transientNames[0])) - 1u ==
               TRANSIENT_USER_FIRST,
               "transientNames must list Snp, Ofs and nothing else");
/* S089 P2: the chain and fold name tables must list every stored value. */
_Static_assert((sizeof(voiceChainNames) / sizeof(voiceChainNames[0])) - 1u ==
                   VOICE_CHAIN_COUNT,
               "voiceChainNames must list every VOICE_CHAIN_* value");
/* S093 P4 / S094 P4: the Alkaline waveform names list every stored value:
 * Saw, Sqr, Tri (ALK_WAVE_*, AlkalineVoice.h). */
_Static_assert((sizeof(alkWaveNames) / sizeof(alkWaveNames[0])) - 1u ==
                   ALK_WAVE_COUNT,
               "alkWaveNames must list Saw, Sqr and Tri");
/* S099 P1: the Alkaline pwm list names every pwm value: Saw, Sqr, Tri, R-S
 * (S099 P2: REx dropped; ALK_PWM_WAVE_COUNT, AlkalineVoice.h). */
_Static_assert((sizeof(alkPwmWaveNames) / sizeof(alkPwmWaveNames[0])) - 1u ==
                   ALK_PWM_WAVE_COUNT,
               "alkPwmWaveNames must list Saw, Sqr, Tri and R-S");
/* S093 P8 / S094 P1: the Alkaline typ list is wav, wtb, pwm (ALK_TYP_COUNT,
 * AlkalineVoice.h) */
_Static_assert((sizeof(alkTypeNames) / sizeof(alkTypeNames[0])) - 1u == 3u,
               "alkTypeNames must list wav, wtb and pwm");
/* S095 P2: the Colloid name tables list every value of their voice-side
 * enumerations (ColloidVoice.h, ColloidTables.h). */
_Static_assert((sizeof(colWaveNames) / sizeof(colWaveNames[0])) - 1u == COL_WAVE_COUNT,
               "colWaveNames must list Saw, Rec, Tri and Sin");
/* S099 P1: the Colloid's pwm list names every pwm value (COL_PWM_WAVE_COUNT). */
_Static_assert((sizeof(colPwmWaveNames) / sizeof(colPwmWaveNames[0])) - 1u ==
                   COL_PWM_WAVE_COUNT,
               "colPwmWaveNames must list Tri, Saw, Rec and R-S");
_Static_assert((sizeof(colRouteNames) / sizeof(colRouteNames[0])) - 1u == COL_RTE_COUNT,
               "colRouteNames must list str and every filter type (S095 P3)");
_Static_assert((sizeof(colFiltTypeNames) / sizeof(colFiltTypeNames[0])) - 1u == COL_FT_COUNT,
               "colFiltTypeNames must list every filter type");
/* S096 P3: the Colloid's own typ list is wav, wtb, pwm, wts (COL_TYP_COUNT). */
_Static_assert((sizeof(colTypeNames) / sizeof(colTypeNames[0])) - 1u == COL_TYP_COUNT,
               "colTypeNames must list wav, wtb, pwm and wts");
/* S096 P1: the layer-switch names list every 4-bit mask (TetraktVoice.h). */
_Static_assert((sizeof(tktLayerNames) / sizeof(tktLayerNames[0])) - 1u == TKT_LAYER_MASK_COUNT,
               "tktLayerNames must list the 16 layer sets");
/* S103 P1 / S105 P1: the Katran lists name every value (KatranVoice.h KAT_TYPE_*, KAT_RM_*). */
_Static_assert((sizeof(katOscTypeNames) / sizeof(katOscTypeNames[0])) - 1u == KAT_TYPE_COUNT,
               "katOscTypeNames must list wav, wtb, pwm and buf");
_Static_assert((sizeof(katRingModeNames) / sizeof(katRingModeNames[0])) - 1u == KAT_RM_COUNT,
               "katRingModeNames must list rng, fmA, fmB and fAB");
/* S099 P1: the chorus lists name every stored value (BbdChorus.h). */
_Static_assert((sizeof(fxTypeNames) / sizeof(fxTypeNames[0])) - 1u == ADV_FX_COUNT,
               "fxTypeNames must list off and chr (ADV_FX_*)");
/* S099 P2: dpt names its first three values, the Juno modes (BBD_DPT_*). */
_Static_assert((sizeof(fxDepthNames) / sizeof(fxDepthNames[0])) - 1u == BBD_DPT_VAR,
               "fxDepthNames must name dpt 0 .. BBD_DPT_VAR - 1 (I II 1+2)");
_Static_assert((sizeof(foldTypeNames) / sizeof(foldTypeNames[0])) - 1u ==
                   VOICE_FOLD_COUNT &&
               (sizeof(foldTypeLongNames) / sizeof(foldTypeLongNames[0])) - 1u ==
                   VOICE_FOLD_COUNT,
               "fold name tables must list every VOICE_FOLD_* type");
/* S087 B: the typ table and the OSC_TYPE_* list must stay in step. */
_Static_assert((sizeof(oscTypeNames) / sizeof(oscTypeNames[0])) - 1u == OSC_TYPE_COUNT,
               "oscTypeNames must list every OSC_TYPE");

/*
 * Format one per-track run-mode value into a three-character field.
 *
 * What: writes the fwd/rev/pip/rnd/onc/1fr token for stored values 0..5, and
 * clamps stale larger values to the last token. Inputs: raw stored value and a
 * three-character output. Outputs: exactly three characters, no terminator.
 * Why: the stored byte is the raw run-mode enum and has no DTYPE_MENU table
 * id (the nibble space is full), so the value/clamp is applied by static-param
 * special cases. The run mode is not morphable, so every view - including the
 * STEP SHIFT Morph view - shows its Normal value (S078 P4 rule; never `---`).
 * Affiliates: menu_formatCellValue3(), va_formatValue3(),
 * menu_clampCellValue(), the edit-view painter.
 */
static void menu_getPlayModeName(uint16_t value, char *buf)
{
    const char *p;
    uint8_t count = (uint8_t)trackPlayModeNames[0][0];

    if (count == 0u) {
        memcpy(buf, menuText_dash, 3);
        return;
    }
    if (value >= count)
        value = (uint16_t)(count - 1u);
    p = trackPlayModeNames[value + 1u];
    buf[0] = p[0];
    buf[1] = p[1] ? p[1] : ' ';
    buf[2] = p[2] ? p[2] : ' ';
}

/*
 * Format one step trigger condition into a three-character field (S079 §3;
 * S104 P1: 42 conditions).
 *
 * What: writes the 3-char condition label for values 0..41 (S080 B1 adds the
 * lop/!lp pair; fix 3 added track 7; S104 P1 adds !1- at 21). Values
 * 42..255 (undefined) display as the always-fire default. Inputs: raw stored
 * condition and a three-character output. Outputs: exactly three
 * characters, no terminator. Affiliates: conditionNames[] (MenuText.h),
 * va_formatValue3(), menu_formatCellValue3(), the edit-view painter.
 */
static void menu_getConditionName(uint16_t value, char *buf)
{
    const char *p;

    if (value > 41u)
        value = 0u;
    p = conditionNames[value + 1u];
    buf[0] = p[0];
    buf[1] = p[1] ? p[1] : ' ';
    buf[2] = p[2] ? p[2] : ' ';
}

/*
 * S080 E6/F10: name-table formatter and static-param resolver.
 *
 * What: menu_nameTable3() writes the 3-character label at value+1 of a
 * count-prefixed [count][entries...] name table (clamping out-of-range values
 * to entry 0, like the existing name formatters). menu_getS080StaticName()
 * resolves one of the S080 static cells - BAR overlay trigger type, overlay
 * note (def or a note name), scene change/queue division, queue action - and
 * returns 1 when it handled the cell.
 * Why: all DTYPE_MENU ids and DTYPE_* nibbles are occupied (S078), so these
 * cells render through static-param special cases instead of a dtype table,
 * exactly like the S078 run mode and S079 step specials.
 * Inputs: cell and its value. Outputs: 3 characters in buf. Accessors:
 * menu_formatCellValue3(), va_formatValue3(), the menu_repaintGeneric() edit
 * painter. Affiliates: perfBtnTypeNames/sceneChangeDivNames/
 * sceneQueueDivNames/sceneQueueActionNames (MenuText.h), setNoteName().
 */
static void menu_nameTable3(const char table[][4], uint8_t count,
                            uint16_t value, char *buf)
{
    const char *p;

    if (value >= count)
        value = 0u;
    p = table[value + 1u];
    buf[0] = p[0];
    buf[1] = p[1] ? p[1] : ' ';
    buf[2] = p[2] ? p[2] : ' ';
}

static uint8_t menu_getS080StaticName(const menu_cell_t *cell,
                                      uint16_t value, char *buf)
{
    if (!cell || cell->kind != MENU_CELL_STATIC)
        return 0u;
    switch (cell->static_param) {
    case PAR_PERF_BTN_LT:
    case PAR_PERF_BTN_RT:
        /* S084 P3: count from the table's own [0][0], so it cannot drift. */
        menu_nameTable3(perfBtnTypeNames, (uint8_t)perfBtnTypeNames[0][0],
                        value, buf);
        return 1u;
    case PAR_PERF_NOTE_LT:
    case PAR_PERF_NOTE_RT:
        /* 0 = the track's default note; otherwise a MIDI note name. */
        if (value == 0u) {
            buf[0] = 'd'; buf[1] = 'e'; buf[2] = 'f';
        } else {
            setNoteName((uint8_t)value, buf);
        }
        return 1u;
    case PAR_AUTOM_TRACK:
        /*
         * rtk display (S081 §11, B-5c): shows liveRec_recordTrack() + 1 (1..7).
         * Read live from LiveRecord, so there is no parameter_values[] mirror to
         * keep in sync when rtk follows the active track.
         */
        {
            uint8_t shown = (uint8_t)(liveRec_recordTrack() + 1u);

            buf[0] = (char)('0' + shown);
            buf[1] = ' ';
            buf[2] = ' ';
        }
        return 1u;
    case PAR_SCENE_CHANGE_DIV:
        menu_nameTable3(sceneChangeDivNames, 10u, value, buf);
        return 1u;
    case PAR_SCENE_QUEUE_DIV:
        /*
         * S080 P2: qcd uses its own list with the long bar counts (ins, 1/8,
         * 1/4, 1/2, 1b..9b, 12b, 15b, 16b, ens, enl).
         */
        menu_nameTable3(sceneQueueDivNames, 18u, value, buf);
        return 1u;
    case PAR_SCENE_QUEUE_ACTION:
        /* S080 P2 Defect 15: nrm mut mrp res u+r o+r mmr rld r+r. */
        menu_nameTable3(sceneQueueActionNames, 9u, value, buf);
        return 1u;
    case PAR_CHAIN_COND1:
    case PAR_CHAIN_COND2:
        menu_nameTable3(chainConditionNames, 79u, value, buf);
        return 1u;
    case PAR_CHAIN_NEXT1:
    case PAR_CHAIN_NEXT2:
        menu_nameTable3(chainNextNames, 44u, value, buf);
        return 1u;
    default:
        return 0u;
    }
}

/*
 * Format one per-step roll rate into a three-character field (S079 §4.1).
 *
 * What: writes the rlt label (off, the nine rates, sus, leg, s-l, rel)
 * for values 0..13 (S106 P4) and clamps larger values to 0 (off). Inputs:
 * raw stored rate and a three-character output. Outputs: exactly three
 * characters, no terminator.
 * Affiliates: stepRollRateNames[] (MenuText.h), va_formatValue3(),
 * menu_formatCellValue3(), the edit-view painter.
 */
static void menu_getRollRateName(uint16_t value, char *buf)
{
    const char *p;

    /* S081 §5.4: off and nine rates; S106 P4: and sus/leg/s-l/rel (0..13). */
    if (value > SEQ_ROLL_VALUE_MAX)
        value = 0u;
    p = stepRollRateNames[value + 1u];
    buf[0] = p[0];
    buf[1] = p[1] ? p[1] : ' ';
    buf[2] = p[2] ? p[2] : ' ';
}

/* S106 P4: one name per rlt value 0..SEQ_ROLL_VALUE_MAX, after the count. */
_Static_assert(sizeof(stepRollRateNames) / sizeof(stepRollRateNames[0]) ==
               SEQ_ROLL_VALUE_MAX + 2u,
               "stepRollRateNames must hold the count byte and one name per rlt value");

/*
 * Format one roll rhythm byte as the N-M/N+M cycle label (S079 §5.1; S079 P2
 * fix 3).
 *
 * What: decodes bits 7..4 (cycle), bit 3 (0 halve, 1 double), bits 2..0 (full
 * count), and writes "<full><dir><cycle>" for a listed pairing. Byte 0, cycle
 * 0, full 0, and full >= cycle never change velocity and display as "off"
 * (1-1/1+1 are equivalent to off and are not offered). Inputs: packed rhythm
 * byte and a three-character output. Outputs: exactly three characters.
 * Affiliates: stepRollRhythmBytes[], menu_rollRhythmStep().
 */
static void menu_getRollRhythmName(uint16_t value, char *buf)
{
    uint8_t r = (uint8_t)(value & 0xFFu);
    uint8_t cycle = (uint8_t)((r >> 4u) & 0x0Fu);
    uint8_t dir = (uint8_t)((r >> 3u) & 1u);
    uint8_t full = (uint8_t)(r & 0x07u);

    if (cycle < 2u || full == 0u || full >= cycle) {
        memcpy(buf, "off", 3);
        return;
    }
    buf[0] = (char)('0' + full);
    buf[1] = (dir == 0u) ? '-' : '+';
    buf[2] = (char)('0' + cycle);   /* cycle is 2..5 */
}

/*
 * Ordered roll-rhythm list (S079 P2 fix 3).
 *
 * What: the packed rhythm bytes the STEP rhythm cell cycles through: off,
 * then the ten halve ("-") patterns (cycle 2..5, full < cycle) in the requested
 * order, then the same ten as double ("+"). Why: equal pairs (full == cycle)
 * never change velocity and are omitted; the packed encoding is sparse, so the
 * editor steps this list instead of using raw value arithmetic. Inputs: none.
 * Affiliates: menu_rollRhythmStep(), menu_getRollRhythmName().
 */
static const uint8_t stepRollRhythmBytes[] = {
    0x00u,                                   /* off */
    0x21u, 0x31u, 0x32u, 0x41u, 0x42u,       /* 1-2 1-3 2-3 1-4 2-4 */
    0x43u, 0x51u, 0x52u, 0x53u, 0x54u,       /* 3-4 1-5 2-5 3-5 4-5 */
    0x29u, 0x39u, 0x3Au, 0x49u, 0x4Au,       /* 1+2 1+3 2+3 1+4 2+4 */
    0x4Bu, 0x59u, 0x5Au, 0x5Bu, 0x5Cu        /* 3+4 1+5 2+5 3+5 4+5 */
};

/*
 * Step the packed roll-rhythm byte along the ordered list (S079 P2 fix 3).
 *
 * What: finds the byte's list position (an unlisted byte maps to off), applies
 * the signed delta, clamps to the list ends, and returns the new packed byte.
 * Why: the rhythm must move through the offered list, not raw byte values.
 * Inputs: current packed byte and a signed delta. Output: the new packed byte.
 * Affiliates: menu_encoderChangeParameter(), menu_parseKnobDelta(),
 * menu_clampCellValue().
 */
static uint16_t menu_rollRhythmStep(uint16_t byte, int32_t delta)
{
    const int32_t count = (int32_t)(sizeof(stepRollRhythmBytes) /
                                    sizeof(stepRollRhythmBytes[0]));
    int32_t index = 0;
    int32_t i;

    for (i = 0; i < count; i++) {
        if (stepRollRhythmBytes[i] == (uint8_t)byte) {
            index = i;
            break;
        }
    }
    index += delta;
    if (index < 0)
        index = 0;
    else if (index >= count)
        index = count - 1;
    return (uint16_t)stepRollRhythmBytes[index];
}

/* -----------------------------------------------------------------------
** Mod target display helpers
** ----------------------------------------------------------------------- */
static void menu_displayModTargetFull(uint8_t curParmVal)
{
    if (modTargets[curParmVal].param == PAR_NONE) {
        memcpy(&editDisplayBuffer[1][0], menuText_off, 3);
        return;
    }
    uint8_t nameidx = modTargets[curParmVal].nameIdx;
    const char *cat = catNames[valueNames[nameidx].category];
    const char *lng = longNames[valueNames[nameidx].longName];
    uint8_t i;
    for (i=0;i<8&&cat[i];i++) editDisplayBuffer[1][i]=cat[i];
    for (i=0;i<8&&lng[i];i++) editDisplayBuffer[1][8+i]=lng[i];
}

static void menu_displayModTargetShort(uint8_t curParmVal, char *valueAsText)
{
    if (modTargets[curParmVal].param == PAR_NONE) {
        memcpy(valueAsText, menuText_off, 3);
    } else {
        const uint8_t name = modTargets[curParmVal].nameIdx;
        const char *sn = shortNames[valueNames[name].shortName];
        uint8_t k;
        /*
         * Legacy compact automation target text used to optionally replace the
         * first short-name column with a voice number, producing labels such as
         * "1wa" or "1co". That style is not used by the new descriptor target
         * selectors and should not be reintroduced while the Phase 4 automation
         * display rewrite is pending. This helper now always renders the plain
         * target short name only.
         */
        for (k=0; k<3; k++) valueAsText[k] = sn[k] ? sn[k] : ' ';
    }
}

static void menu_displayCpuUseEdit(void)
{
    static const char title[] = "CPU use time";
    uint8_t i;

    memset(&editDisplayBuffer[0][0], ' ', 16);
    memset(&editDisplayBuffer[1][0], ' ', 16);

    for (i = 0; i < sizeof(title) - 1u && i < 16u; i++)
        editDisplayBuffer[0][i] = title[i];
    menu_formatCpuUsePercent4(&editDisplayBuffer[1][12]);
}

/*
 * Render the read-only Pattern StoreUse click-in view.
 *
 * What: show the descriptive Pattern title and the retained occupancy value
 * with a percent suffix. Why: the virtual cell has no ParameterArray value or
 * editable range, so it needs a dedicated display path parallel to CPU use.
 * Inputs: menu_patStoreUsePercent. Output: both LCD edit rows are formatted;
 * no runtime state is mutated. Affiliates: PAR_PAT_STORE_USE and
 * menu_repaintGeneric().
 */
static void menu_displayPatStoreUseEdit(void)
{
    static const char title[] = "Pattern StoreUse";
    uint8_t i;

    memset(&editDisplayBuffer[0][0], ' ', 16u);
    memset(&editDisplayBuffer[1][0], ' ', 16u);
    for (i = 0u; i < sizeof(title) - 1u && i < 16u; i++)
        editDisplayBuffer[0][i] = title[i];
    menu_formatPatStoreUsePercent4(&editDisplayBuffer[1][12]);
}

/* -----------------------------------------------------------------------
** has2ndPage / checkScrollSign
** ----------------------------------------------------------------------- */
static uint8_t has2ndPage(uint8_t menuPage)
{
    menu_cell_t cell = menu_resolveCellAbsolute(menuPage, 4u);
    return (uint8_t)(!menu_cellIsEmpty(&cell));
}

/*
 * S080 A1/E3: populated static-subpage geometry helpers.
 *
 * What:  return the first / last selectable column of the current page's
 *        given sub-page (-1 when the sub-page has no selectable cell).
 * Why:   the S080 PERFORMANCE_PAGE and RECORDING_PAGE layouts put four (or
 *        fewer) active cells at columns 0..3 of each sub-page and use
 *        TEXT_EMPTY/PAR_NONE terminators for the rest. Encoder traversal must
 *        step across to the adjacent populated sub-page at those boundaries;
 *        the generic 8-cell checkvalid path only ever crosses at column 8
 *        (MENU_MIDI_PAGE) or stops at an empty cell. These helpers let the
 *        PERF/RECORDING step find the next/previous non-empty sub-page and
 *        its endpoint column.
 * Inputs: sub-page index 0..NUM_SUB_PAGES-1; resolves through the active
 *        page's static table via menu_resolveCellAbsolute().
 * Outputs: column 0..7, or -1 when empty.
 * Accessors: menu_moveToMenuItem() (S080 cross-subpage step).
 * Affiliates: menu_resolveCellAbsolute(), menu_cellIsEmpty(), has2ndPage().
 */
static int8_t menu_staticFirstPopulatedColumn(uint8_t subPage)
{
    uint8_t col;

    if (subPage >= NUM_SUB_PAGES)
        return -1;
    for (col = 0u; col < MENU_STATIC_SUBPAGE_CELLS; col++) {
        menu_cell_t cell = menu_resolveCellAbsolute(subPage, col);

        if (!menu_cellIsEmpty(&cell) &&
            !(cell.kind == MENU_CELL_STATIC && cell.text_id == TEXT_SKIP))
            return (int8_t)col;
    }
    return -1;
}

static int8_t menu_staticLastPopulatedColumn(uint8_t subPage)
{
    int8_t last = -1;
    uint8_t col;

    if (subPage >= NUM_SUB_PAGES)
        return -1;
    for (col = 0u; col < MENU_STATIC_SUBPAGE_CELLS; col++) {
        menu_cell_t cell = menu_resolveCellAbsolute(subPage, col);

        if (!menu_cellIsEmpty(&cell) &&
            !(cell.kind == MENU_CELL_STATIC && cell.text_id == TEXT_SKIP))
            last = (int8_t)col;
    }
    return last;
}

/*
 * Repaint the PERF SELECT row from looper state (S080 A5, P2 Defect 4).
 *
 * What:  lights the SELECT LED of the looper division while the looper is
 *        held or engaged, otherwise clears the SELECT row.
 * Why:   in PERF the SELECT row belongs to the performance looper; no SELECT
 *        LED is lit unless the looper is active (Defect 4). The S080 A5
 *        sub-page indication on SELECT1/SELECT2 is removed with it.
 * Inputs: buttonHandler_loopSelectLed().
 * Outputs: one SELECT LED lit, or the SELECT row dark.
 * Accessors: menu_switchPage() PERF LED block, the PERF cross-sub-page step in
 *        the encoder traversal, buttonHandler's looper release.
 * Affiliates: led_setActiveSelectButton(), led_clearSelectLeds().
 */
void menu_syncPerfSelectLed(void)
{
    uint8_t sel = buttonHandler_loopSelectLed();

    if (sel < 8u)
        led_setActiveSelectButton(sel);
    else
        led_clearSelectLeds();
}

static uint8_t menu_voiceAbsolutePositionSelectable(uint8_t subPage,
                                                    uint8_t position)
{
    menu_cell_t cell =
        menu_resolveVoiceCellAtScreen(
            subPage,
            (uint8_t)(position / MENU_COMPACT_SCREEN_CELLS),
            (uint8_t)(position % MENU_COMPACT_SCREEN_CELLS));

    /*
     * Decide whether one linear voice sub-page cell can receive focus.
     *
     * Inputs: SELECT sub-page and a linear position across all screens returned
     * by menu_voiceSubPageScreenCount(). Output: nonzero for a real cell, zero
     * for empty or skip cells. Scene-setting cells are naturally selectable
     * because menu_resolveVoiceCellAtScreen() returns them as real cells.
     */
    if (position >=
        (uint8_t)(menu_voiceSubPageScreenCount(subPage) *
                  MENU_COMPACT_SCREEN_CELLS)) {
        return 0u;
    }
    if (menu_cellIsEmpty(&cell))
        return 0u;
    if (cell.kind == MENU_CELL_STATIC && cell.text_id == TEXT_SKIP)
        return 0u;
    return 1u;
}

static uint8_t menu_voiceSubPageScreenExists(uint8_t subPage, uint8_t screen)
{
    uint8_t i;

    /*
     * Test whether one four-cell voice screen exists.
     *
     * Inputs: subPage is the SELECT button page and screen is 0..3. Output:
     * nonzero when any cell on that screen is selectable. Earlier code treated
     * the first cell as a screen sentinel, but sparse future layouts need to
     * allow screens such as "        pa4 pa5    ". The reader now uses the
     * same ordinary INSTRUMENT_MENU_EMPTY cells that the layout rows use, so no
     * additional empty-count flagging system is required.
     */
    if (subPage >= NUM_SUB_PAGES ||
        screen >= menu_voiceSubPageScreenCount(subPage))
        return 0u;
    for (i = 0u; i < MENU_COMPACT_SCREEN_CELLS; i++) {
        if (menu_voiceAbsolutePositionSelectable(
                subPage,
                (uint8_t)(screen * MENU_COMPACT_SCREEN_CELLS + i)))
            return 1u;
    }
    return 0u;
}

static uint8_t menu_voiceFirstSelectableColumn(uint8_t subPage,
                                               uint8_t screen)
{
    uint8_t i;
    uint8_t start;

    /*
     * Find the initial focus column for one visible voice screen.
     *
     * Inputs: SELECT sub-page and four-cell screen. Output: the first
     * selectable visible column, or zero when the screen is empty. SELECT uses
     * this after changing screens so sparse screens do not land the highlight
     * on a blank cell while the actual parameter sits later in the row.
     */
    if (subPage >= NUM_SUB_PAGES ||
        screen >= menu_voiceSubPageScreenCount(subPage))
        return 0u;
    start = (uint8_t)(screen * MENU_COMPACT_SCREEN_CELLS);
    for (i = 0u; i < MENU_COMPACT_SCREEN_CELLS; i++) {
        if (menu_voiceAbsolutePositionSelectable(subPage,
                                                 (uint8_t)(start + i)))
            return i;
    }
    return 0u;
}

static uint8_t checkScrollSign(uint8_t activePage, uint8_t activeParameter)
{
    const uint8_t is2ndPage = (uint8_t)(activeParameter > 3);

    /* Effect page: per-SELECT screen marker from menuEffects (step 7). */
    if (menu_activePage == EFFECT_PAGE)
        return menuEffects_scrollSign(activePage);

    if (menu_isVoicePage(menu_activePage)) {
        uint8_t screen;
        uint8_t hasNext;
        uint8_t total_screens;

        /*
         * Voice pages use up to four screens behind one SELECT sub-page.
         *
         * Screen 0 shows '>' when another screen exists, preserving the old
         * first-screen affordance. Later screens show '*' when there is still
         * another screen ahead or '<' when the next SELECT press will loop back
         * to the first screen. Single-screen sub-pages show no marker.
         *
         * menuIndex stores the sub-page in a shared bitfield used by voice,
         * MIDI, STEP, and other modes. During mode transitions that bitfield
         * can briefly contain a value outside the voice SELECT range; normalize
         * before indexing the voice-screen memory so stale mode state cannot
         * read or write past menu_voiceSubPageScreen[].
         */
        if (activePage >= NUM_SUB_PAGES)
            activePage = 0u;
        screen = menu_voiceSubPageScreen[activePage];
        total_screens = menu_voiceSubPageScreenCount(activePage);
        if (screen >= total_screens ||
            !menu_voiceSubPageScreenExists(activePage, screen)) {
            screen = 0u;
            menu_voiceSubPageScreen[activePage] = 0u;
        }
        if (activePage == MENU_VOICE_MIX_SUBPAGE && total_screens > 1u) {
            uint8_t instrument_screens =
                menu_voiceInstrumentScreenCount(activePage);
            /*
             * VOICE mix has two kinds of extra pages.
             *
             * Instrument-owned mix screens use '^' on the first screen and '*'
             * on later instrument screens. Scene-owned setting screens use '+'
             * and never '<', because SELECT cycling loops but the marker should
             * identify ownership instead of suggesting a back action.
             */
            if (screen >= instrument_screens)
                return '+';
            return (screen == 0u) ? '^' : '*';
        }
        hasNext = menu_voiceSubPageScreenExists(activePage,
                                                (uint8_t)(screen + 1u));
        if (screen == 0u)
            return hasNext ? '>' : 0u;
        return hasNext ? '*' : '<';
    }

    if (menu_activePage == MENU_MIDI_PAGE) {
        /*
         * S074 / S080 P2 settings cues.
         *
         * What: the Scene-owned compressor page (MENU_GLOBAL_SCENE_SUBPAGE,
         * the last populated sub-page) shows '+' for Scene ownership. The
         * last Global screen directly before it - the scd/qcd/qac sub-page,
         * which has no second half - shows '^' to say a Scene-settings page
         * follows (user, S080 P2). Other screens keep the existing first-
         * screen '^', next-page '*' and last-screen '<' rules. Inputs:
         * activePage, is2ndPage, has2ndPage(). Output: cue character.
         * Affiliates: menuPages.h MENU_MIDI_PAGE layout, menu_moveToMenuItem().
         */
        if (activePage == MENU_GLOBAL_SCENE_SUBPAGE && !is2ndPage)
            return '+';
        if (activePage + 1 == MENU_GLOBAL_SCENE_SUBPAGE && !is2ndPage &&
            !has2ndPage(activePage))
            return '^';
        if (is2ndPage) {
            if ((activePage < NUM_SUB_PAGES-1) &&
                (menu_pageRow(MENU_MIDI_PAGE, activePage + 1)->top1 != TEXT_EMPTY))
                return '*';
            else
                return '<';
        } else {
            if (has2ndPage(activePage)) {
                if (activePage > 0) return '*';
                else return '^';
            } else {
                if (activePage > 0) return '<';
                else return 0;
            }
        }
    }

    /*
     * STEP track settings (S106 P4): the second half of sub-page 0 leads both
     * ways ('*': the first half to the left, the sus screen to the right); the
     * sus screen leads back left ('<').
     */
    if (menu_activePage == SEQ_PAGE && activePage == 0u && is2ndPage)
        return '*';
    if (menu_activePage == SEQ_PAGE && activePage == MENU_SEQ_TRACK_SUS_SUBPAGE)
        return '<';

    /*
     * STEP specials lead to the live automation pages on the right. The
     * custom automation renderer takes ownership once the user scrolls past
     * micro-timing, so this affordance is limited to the four fixed cells
     * (S079).
     */
    if (menu_activePage == SEQ_PAGE && activePage == 1u &&
        !menu_stepAutoActive && activeParameter <= 3u)
        return '>';

    /*
     * Roll subpage leads right into the automation list (S079 P2 fix 2).
     *
     * What: shows '>' on SEQ subpage 2 positions 0..2, matching the subpage-1
     * affordance. Why: the roll page must advertise that the automation list
     * follows to its right. Affiliates: menu_moveToMenuItem() subpage chain.
     */
    if (menu_activePage == SEQ_PAGE && activePage == 2u &&
        !menu_stepAutoActive && activeParameter <= 2u)
        return '>';

    if (has2ndPage(activePage)) return is2ndPage ? '<' : '>';
    else return 0;
}

/* -----------------------------------------------------------------------
** sendDisplayBuffer — write changed characters to LCD.
**
** No hardware cursor used. Cursor state is rendered directly into
** editDisplayBuffer by the repaint functions (underscore char or brackets).
**
** Position tracking: after writing to (row, col) the LCD's internal address
** counter advances automatically. We omit lcd_setcursor when the next write
** position follows sequentially, keeping queue usage low.
** ----------------------------------------------------------------------- */
/* -----------------------------------------------------------------------
** Hardware cursor state.
** cur_want_*: desired state set each frame by menu_repaintLoadSavePage.
** cur_hw_on:  whether cursor was left on by the last sendDisplayBuffer.
**
** Invariant: cursor is ALWAYS turned off before character writes.
** This prevents the underline from following the DDRAM address counter
** across character write positions. Cursor is restored after writes.
**
** Cursor commands are only emitted when cursor is or was visible.
** When both cur_want_on and cur_hw_on are 0, no cursor commands are
** queued at all — the common case during normal menu navigation.
** ----------------------------------------------------------------------- */
static uint8_t cur_want_on  = 0;
static uint8_t cur_want_col = 0;
static uint8_t cur_want_row = 0;
static uint8_t cur_hw_on    = 0;

void sendDisplayBuffer(void)
{
    uint8_t i, j;
    uint8_t needed_ops = 0;

    if (cur_want_on || cur_hw_on)
        needed_ops++;

    for (i = 0; i < 2; i++) {
        for (j = 0; j < 16; j++) {
            char want = editDisplayBuffer[i][j];
            if (want == '\0') want = ' ';
            if (currentDisplayBuffer[i][j] != want)
                needed_ops = (uint8_t)(needed_ops + 2u);
        }
    }

    if (cur_want_on)
        needed_ops = (uint8_t)(needed_ops + 2u);

    /* The LCD queue drops individual bytes when full to protect audio. A
    ** menu frame is made of cursor/data pairs; dropping only one byte can
    ** desynchronise the LCD address and leave random-looking characters on
    ** screen. If the whole frame will not fit, skip it and retry from the
    ** main-loop poll path once TIM7 drains enough queue space. */
    if (needed_ops > lcd_queueFree()) {
        menu_lcdRefreshPending = 1;
        return;
    }

    /* If cursor is or was visible, turn it off before any character writes. */
    if (cur_want_on || cur_hw_on)
        lcd_turnOn(1, 0);

    for (i = 0; i < 2; i++) {
        for (j = 0; j < 16; j++) {
            char want = editDisplayBuffer[i][j];
            if (want == '\0') want = ' ';
            if (currentDisplayBuffer[i][j] == want) continue;

            /* Always emit setcursor before each data write. Verbatim
            ** original AVR behaviour. The position-tracking optimization
            ** that was here previously was removed because it loses sync
            ** if the LCD ever drops or mis-decodes a cursor-set command. */
            lcd_setcursor(j, (uint8_t)(i + 1));
            lcd_data((uint8_t)want);
            currentDisplayBuffer[i][j] = want;
        }
    }

    /* Restore cursor after all character writes. */
    if (cur_want_on) {
        lcd_setcursor(cur_want_col, cur_want_row);
        lcd_turnOn(1, 1);
        cur_hw_on = 1;
    } else {
        cur_hw_on = 0;
    }
    menu_lcdRefreshPending = 0;
}

/* -----------------------------------------------------------------------
** menu_repaintAll / menu_repaint
** ----------------------------------------------------------------------- */
void menu_repaintAll(void)
{
    memset(editDisplayBuffer,    ' ', 2*17);
    memset(currentDisplayBuffer, 127, 2*16);
    /* cur_hw_on stays as-is — sendDisplayBuffer will emit turnOn(off)
    ** before writes if it was on, then restore correctly after. */
    menu_repaint();
}

void menu_repaint(void)
{
    cur_want_on = 0; /* cleared here; save page sets it if needed */
    if (menu_activePage >= LOAD_PAGE && menu_activePage <= SAVE_PAGE)
        menu_repaintLoadSavePage();
    else
        menu_repaintGeneric();
    /*
     * S075 copy/clear menu overlay.
     *
     * What: while copy/clear shows a menu, every repaint replaces both LCD
     * shadow rows with the two menu rows after the page renderer ran (the
     * page state underneath is untouched). Why: page repaints (knob service,
     * search completion, mode changes) keep happening during an operation and
     * must not paint over the menu; the old menu wrote the LCD directly and
     * was overwritten. Inputs: copyClear_menuVisible(),
     * copyClear_formatMenu(). Output: two overlay rows without allocating
     * another frame. Affiliates: menu_copyClearMenuChanged()/Closed(),
     * va_queueMarkerTransaction().
     */
    if (copyClear_menuVisible())
        copyClear_formatMenu(editDisplayBuffer[0], editDisplayBuffer[1]);
    if ((menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
        !menu_loadSaveCursorVisible()) {
        uint8_t row;
        uint8_t col;

        /*
         * Suppress every generated selection mark during an explicit command.
         *
         * Inputs: fully rendered Load/Save frame. Outputs: no brackets, arrow,
         * or hardware underline remains while `...` owns the command surface.
         * Why: the page has several nested renderers; this final display-only
         * pass keeps their independent cursor geometry from leaking through a
         * command without changing the edited name/payload state itself.
         */
        for (row = 0u; row < 2u; row++) {
            for (col = 0u; col < 16u; col++) {
                if (editDisplayBuffer[row][col] == '[' ||
                    editDisplayBuffer[row][col] == ']' ||
                    editDisplayBuffer[row][col] == ARROW_SIGN)
                    editDisplayBuffer[row][col] = ' ';
            }
        }
        cur_want_on = 0u;
        menu_paintLoadSaveConfirmation(0u, 0u);
    }
    sendDisplayBuffer();
}

/*
 * Refresh the visible Bank child counter when its filesystem cursor advances.
 *
 * What: compares the live zero-based Bank child with the three command cells
 * last queued to the LCD and requests one ordinary incremental repaint only
 * when `00.`..`15.` differs. Why: the renderer already formats Bank progress,
 * but the asynchronous child transition does not otherwise invalidate the
 * Load/Save frame; the count therefore stayed at its first value until an
 * unrelated full repaint, such as screensaver exit. Inputs: accepted command
 * ownership, active Load/Save page, filesystem_bankChildCursor(), LCD shadow,
 * screensaver state, and the existing queue-retry latch. Output: at most one
 * edge-triggered menu_repaint(); no filesystem, transport, command, or cursor
 * state changes. A pending frame is left to the existing queue-space retry,
 * and an active screensaver remains the sole LCD owner. This reuses display
 * state and allocates no progress byte. Affiliates: menu_paintLoadSaveConfirmation(),
 * sendDisplayBuffer(), menu_lcdRefreshPending, and menu_pollPresetStatus().
 */
static void menu_refreshBankChildProgress(void)
{
    uint8_t child;
    char tens;
    char ones;

    if (!menu_loadSaveCommandActive ||
        (menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) ||
        screensaver_isActive() || menu_lcdRefreshPending) {
        return;
    }

    child = filesystem_bankChildCursor();
    if (child == 0xFFu || child >= 99u)
        return;
    /* S082 P3 D51: compare against the 1-based digits the paint writes. */
    child = (uint8_t)(child + 1u);
    tens = (char)('0' + (child / 10u));
    ones = (char)('0' + (child % 10u));
    if (currentDisplayBuffer[1][13] == tens &&
        currentDisplayBuffer[1][14] == ones &&
        currentDisplayBuffer[1][15] == '.') {
        return;
    }

    menu_repaint();
}

/*
 * SEQ LED repaint trigger for the background load fill (S082 P3 W4, D49).
 *
 * What: menu_bgLoadAvailCount holds the number of available Scenes last
 * painted during an unlocked load (0xFF = none). When the count changes, the
 * Scene row is repainted: PERF mode through menu_refreshPerfSceneLeds(), the
 * frozen Load:[Bank] screen through menu_refreshLoadSceneLeds(). When the
 * load stops being unlocked, one final repaint restores the normal rules.
 * Why: children complete inside filesystem_tick(), independent of beats and
 * of input; with the transport stopped there is no per-beat refresh at all.
 * During a load availability only grows, so a count is a sufficient change
 * test.
 * Inputs: preset_backgroundBankLoadUnlocked(), bank_sceneAvailableMask(),
 * buttonHandler_getMode(), menu_activePage.
 * Outputs: SEQ LEDs; menu_bgLoadAvailCount.
 * SRAM: 1 B, SRAM1 static, owner Menu (approved 2026-10-19, S082 P3 D47).
 * Accessors: menu_pollPresetStatus() (every pass, before early returns).
 * Affiliates: bank_noteLoadChildDone(), menu_residentPresentSceneMask().
 */
static uint8_t menu_bgLoadAvailCount = 0xFFu;

static void menu_refreshBackgroundLoadSceneLeds(void)
{
    uint8_t count = 0xFFu;

    if (preset_backgroundBankLoadUnlocked()) {
        uint16_t avail = bank_sceneAvailableMask();

        count = 0u;
        while (avail != 0u) {
            avail = (uint16_t)(avail & (uint16_t)(avail - 1u));
            count++;
        }
    }
    if (count == menu_bgLoadAvailCount)
        return;
    menu_bgLoadAvailCount = count;
    if (buttonHandler_getMode() == SELECT_MODE_PERF)
        menu_refreshPerfSceneLeds();
    else if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE)
        menu_refreshLoadSceneLeds();
}

/* -----------------------------------------------------------------------
** menu_repaintLoadSavePage — close port of original
** ----------------------------------------------------------------------- */
/* Paint the two-line Load/Save page into editDisplayBuffer.
 *
 * Why this needed a Phase 2 change: Kit existence/open identity and Load names
 * come from the resident `/Kit/.hcindex` cache, so number turns can publish a
 * name immediately even while an older payload drains. HCNAMES supplies the
 * separate seven-row resident-name scratch only at family entry and receives
 * accumulated committed changes only at family exit. The visible Kit number
 * is the direct 000..999 library slot; 000 is a real folder prefix.
 *
 * Inputs: menu_activePage, menu_saveOptions, menu_currentPresetNr[],
 * preset_currentName, editModeActive. Outputs: editDisplayBuffer plus optional
 * cursor intent for name editing. Clients: menu_repaint() whenever LOAD_PAGE or
 * SAVE_PAGE needs a redraw.
 */
static void menu_repaintLoadSavePage(void)
{
    /* Clear both rows so any indicator (>, [, ]) that moved from its
    ** previous position gets overwritten with a space and sent to the LCD.
    ** Without this, old indicators persist when using incremental repaint. */
    memset(&editDisplayBuffer[0][0], ' ', 16);
    memset(&editDisplayBuffer[1][0], ' ', 16);

    if (menu_testResultActive) {
        menu_showTestResult();
        return;
    }

    if (menu_instrumentLoadActive) {
        uint16_t count;
        uint16_t index;
        uint16_t display_index;

        /*
         * Paint nested Instrument Load/Save mode.
         *
         * What: This logic re-writes the visual representation of the Instrument Load menu
         * within the LCD editDisplayBuffer. It respects menu_saveOptions.state and
         * editModeActive to conditionally paint '[' ']' or '>' (ARROW_SIGN) on either
         * row 1 (Type) or row 2 (File), mirroring the original Load menu design.
         *
         * Why it must exist: Without conditional cursor painting, the user is blind to the 
         * active navigation state (Type vs File slot) and edit state (navigating rows vs
         * changing values). The prior UX hardcoded edit brackets '[]' on the bottom row
         * while defaulting interaction to the top row, which created a confusing and 
         * unusable menu.
         *
         * Inputs: selected type, destination Scene/slot, the resident name
         * copied from `/.hcnames`, optional Instrument/ pool item, cursor state,
         * and edit state.
         * Outputs: top row shows the type label; bottom row begins as
         * "kit  <name>" and changes to numbered pool display only after lower
         * row encoder movement; after a type step the lower row is `chg` until
         * committed. The three sources stay separate so selecting a new type
         * never performs an implicit file load or destroys the useful
         * kit-member identity on entry.
         * Clients: Called by menu_repaint() and menu_repaintAll() whenever menu_activePage
         * == LOAD_PAGE and a redraw is requested.
         * Accessors: filesystem_instrumentCount, filesystem_instrumentDisplayIndex, 
         * filesystem_instrumentName, instrumentManager_typeDisplayLabel.
         * Affiliates: menu_handleLoadSaveMenu drives the actual state changes this reflects.
         */
        if (menu_instrumentSaveMode) {
            /*
             * Paint nested Instrument Save mode.
             *
             * Inputs: source Scene/voice, source type, editable stem, cursor
             * state, Normal/Morph projection selector, and OK selection.
             * Output: a compact Save:[Type] page that uses the normal
             * eight-character encoder editor before writing a root
             * Instrument/<stem.ext> file. The source instrument type remains
             * fixed by the resident slot; the top row toggles only which
             * endpoint projection the writer uses.
             */
            memcpy(&editDisplayBuffer[0][0], "Save:", 5u);
            if (menu_saveOptions.state == SAVE_STATE_EDIT_TYPE) {
                /*
                 * Render the editable Normal/Morph projection row.
                 *
                 * Inputs: editModeActive and menu_instrumentLoadMorphMode.
                 * Output: brackets mean encoder movement toggles the save
                 * projection; an arrow means the row is selected but not being
                 * edited. The label itself is generated by the same helper used
                 * by Instrument Load so "DrumMrp" and similar rows stay padded
                 * and truncated identically.
                 */
                if (editModeActive) {
                    editDisplayBuffer[0][5] = '[';
                    editDisplayBuffer[0][14] = ']';
                } else {
                    editDisplayBuffer[0][5] = ARROW_SIGN;
                }
            }
            menu_instrumentLoadCopyTypeLabel(&editDisplayBuffer[0][6]);
            for (uint8_t i = 0u; i < MENU_INSTRUMENT_SAVE_NAME_LEN; i++) {
                char c = menu_instrumentSaveName[i];
                editDisplayBuffer[1][5u + i] = c ? c : ' ';
            }
            if (menu_saveOptions.state >= SAVE_STATE_EDIT_NAME1 &&
                menu_saveOptions.state <= SAVE_STATE_EDIT_NAME8) {
                uint8_t ci =
                    (uint8_t)(menu_saveOptions.state - SAVE_STATE_EDIT_NAME1);
                if (editModeActive) {
                    editDisplayBuffer[1][4u + ci] = '[';
                    editDisplayBuffer[1][6u + ci] = ']';
                } else {
                    cur_want_on = 1u;
                    cur_want_col = (uint8_t)(5u + ci);
                    cur_want_row = 2u;
                }
            }
            /*
             * Show root Instrument overwrite state in the nested Save surface.
             *
             * What: Reuses the shared Save identity query even though nested
             * Instrument Save returns before the generic Save-page renderer.
             *
             * Why: root Instrument overwrite is filename/type based rather
             * than numbered-slot based. The user must see `OW` for
             * case-insensitive matches such as `fiRstfile.snr` before OK
             * collapses all variants to the newly entered case.
             *
             * Inputs: menu_instrumentSaveName and source instrument type.
             * Outputs: bottom-right LCD affordance is either OK or OW.
             *
             * Affiliates/clients: menu_currentSaveWouldOverwrite(),
             * filesystem_instrumentTargetExists(), filesystem_saveInstrument_tick().
             */
            if (menu_currentSaveWouldOverwrite())
                memcpy(&editDisplayBuffer[1][14], "OW", 2u);
            else
                memcpy(&editDisplayBuffer[1][14], menuText_ok, 2u);
            if (menu_saveOptions.state == SAVE_STATE_OK)
                editDisplayBuffer[1][13] = ARROW_SIGN;
            return;
        }

        /*
         * Do not clamp against a cache currently borrowed by HCNAMES.
         *
         * While a load/update is busy, the encoder may hold a provisional
         * 0..999 desired row even though filesystem_instrumentCount() correctly
         * reports zero for the temporary HCNAMES cache domain. The restored
         * typed-index callback performs the real clamp before posting the
         * coalesced request.
         */
        if (!menu_storageBusy)
            menu_instrumentLoadClampIndex();
        count = filesystem_instrumentCount(menu_instrumentLoadShownType);
        if (count == 0u && menu_storageBusy)
            count = MENU_INSTRUMENT_PROVISIONAL_COUNT;
        index = menu_instrumentLoadShownIndex;
        if (count > 0u && index >= count)
            index = count - 1u;
        /* Pool rows are zero-based to make `kit` visibly precede `000`. */
        display_index = index;

        /* --- Top Row: Load Type --- */
        memcpy(&editDisplayBuffer[0][0], "Load:", 5);
        
        /* Render cursor/brackets for the top row if the state is editing the type */
        if (menu_saveOptions.state == SAVE_STATE_EDIT_TYPE) {
            if (editModeActive) {
                /* In edit mode, show brackets around the type name */
                editDisplayBuffer[0][5] = '[';
                editDisplayBuffer[0][14] = ']';
            } else {
                /* In selection mode, show a pointer arrow */
                editDisplayBuffer[0][5] = ARROW_SIGN;
            }
        }
        
        menu_instrumentLoadCopyTypeLabel(&editDisplayBuffer[0][6]);

        /* Render cursor/brackets for the kit-member/pool-source row. */
        if (menu_saveOptions.state == SAVE_STATE_EDIT_PRESET_NR) {
            if (editModeActive) {
                /* Bracket only the fixed Kit/list selector field, matching the
                 * normal `[000]name` Load geometry. The source name remains a
                 * read-only identity display, never part of the selection. */
                editDisplayBuffer[1][0] = '[';
                editDisplayBuffer[1][4] = ']';
            } else {
                /* In selection mode, use the same left-edge pointer as Load. */
                editDisplayBuffer[1][0] = ARROW_SIGN;
            }
        }

        /*
         * Render the `chg` row.
         *
         * What: `chg` in the three selector cells and the name of row 000 of the
         * selected type, read from its typed `.hcindex` (blank during the index
         * handoff, filled by the index completion repaint).
         * Why: shows what a commit will load; there is no snapshot of the new type, so
         * `kit` would be wrong (S082 item 2).
         * Inputs: menu_instrumentLoadType, the resident typed index.
         * Outputs: LCD cells 1..12 of row 2.
         * Accessors: menu_repaint(), menu_repaintAll().
         * Affiliates: filesystem_copyInstrumentDisplayName(), menu_instrumentIndexLoadComplete().
         */
        if (menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_CHANGE) {
            char first_name[MENU_INSTRUMENT_SAVE_NAME_LEN + 1u];

            memcpy(&editDisplayBuffer[1][1], "chg", 3u);
            filesystem_copyInstrumentDisplayName(first_name,
                                                  menu_instrumentLoadType, 0u);
            memcpy(&editDisplayBuffer[1][5], first_name, 8u);
        } else if (menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_KIT) {
            /* Preserve the normal `[slot]name` split: `kit` occupies the
             * three selector cells and the resident name used by this direct
             * Kit-source row starts after the closing bracket/spacing cell.
             * InstrumentMrp has no normal-load snapshot name, so it borrows
             * the selected slot's HCNAMES identity row directly. */
            memcpy(&editDisplayBuffer[1][1], "kit", 3u);
            memcpy(&editDisplayBuffer[1][5],
                   menu_instrumentLoadMorphMode
                       ? menu_instrumentSaveName
                       : menu_instrumentTempName,
                   8u);
        } else {
            char pool_display_name[MENU_INSTRUMENT_SAVE_NAME_LEN + 1u];

            /* Format the pool position only after lower-row movement selected
             * a concrete file. The decimal math is explicit to preserve the
             * fixed four-cell LCD field and saturates the non-semantic cursor
             * number at 999 for large per-type libraries. */
            if (display_index > 999u)
                display_index = 999u;
            /* Pool rows are always three digits: the first is `000`, directly
             * below the synthetic `kit` source instead of the former `  1`. */
            editDisplayBuffer[1][1] =
                (char)('0' + ((display_index / 100u) % 10u));
            editDisplayBuffer[1][2] =
                (char)('0' + ((display_index / 10u) % 10u));
            editDisplayBuffer[1][3] = (char)('0' + (display_index % 10u));
            /*
             * Pool number and typed-index identity render together, but the
             * visible stem is derived into this stack field from `.hcindex`.
             * Why: Menu must not overwrite the one retained Instrument
             * identity row while the reversible `kit` preview is active. The
             * stack field lasts only for this repaint, carries no filename key,
             * and naturally renders blank during an entry/exit cache handoff.
             * Affiliates: filesystem_copyInstrumentDisplayName(),
             * menu_invalidateInstrumentLoadTemp(), and HCNAMES session exit.
             */
            filesystem_copyInstrumentDisplayName(pool_display_name,
                                                  menu_instrumentLoadShownType,
                                                  index);
            memcpy(&editDisplayBuffer[1][5],
                   pool_display_name,
                   8u);
        }
        return;
    }

    /* Top row */
    if (menu_activePage == SAVE_PAGE)
        memcpy(&editDisplayBuffer[0][0], "Save:", 5);
    else
        memcpy(&editDisplayBuffer[0][0], "Load:", 5);

    const char *toptxt = "File    ";
    switch (menu_saveOptions.what) {
    case SAVE_TYPE_FILE:        toptxt = "File    "; break;
    case SAVE_TYPE_DIR:         toptxt = "Dir     "; break;
    case SAVE_TYPE_SIMPLE_DIR:  toptxt = "sDir    "; break;
    case SAVE_TYPE_KIT:         toptxt = "Kit     "; break;
    case SAVE_TYPE_KIT_MORPH:   toptxt = "KitMrp  "; break;
    case SAVE_TYPE_SCENE:       toptxt = "Scene   "; break;
    case SAVE_TYPE_BANK:        toptxt = "Bank    "; break;
    case SAVE_TYPE_PATTERN:     toptxt = "Pattern "; break;
    case SAVE_TYPE_GLO:         toptxt = "Settings"; break;
    case SAVE_TYPE_SAMPLES:     toptxt = "Samples "; break;
    }
    memcpy(&editDisplayBuffer[0][6], toptxt, 8);

    if (menu_saveOptions.state == SAVE_STATE_EDIT_TYPE) {
        if (editModeActive) {
            editDisplayBuffer[0][5] = '[';
            editDisplayBuffer[0][14] = ']';
        } else {
            editDisplayBuffer[0][5] = ARROW_SIGN;
        }
    }

    if (menu_saveOptions.what == SAVE_TYPE_FILE ||
        menu_saveOptions.what == SAVE_TYPE_DIR ||
        menu_saveOptions.what == SAVE_TYPE_SIMPLE_DIR) {
        const char *name = menu_currentTestName();
        uint8_t count = menu_testObjectCount(menu_saveOptions.what);

        /*
         * Temporary File/Dir test presentation.
         *
         * Load pages show the selected root object from the exact-case scan
         * cache; Save pages show the bounded filename editor. Both modes keep
         * the right-side OK affordance because the selected action is explicit
         * and no older instant-load behavior should survive this test surface.
         */
        if (menu_activePage == LOAD_PAGE) {
            uint16_t displayPreset = menu_currentPresetNr[menu_saveOptions.what];
            if (count != 0u && displayPreset >= count)
                displayPreset = (uint16_t)(count - 1u);
            menu_formatPresetNumber3(&editDisplayBuffer[1][1], displayPreset);
            if (menu_saveOptions.state == SAVE_STATE_EDIT_PRESET_NR) {
                if (editModeActive) {
                    editDisplayBuffer[1][0] = '[';
                    editDisplayBuffer[1][4] = ']';
                } else {
                    editDisplayBuffer[1][0] = ARROW_SIGN;
                }
            }
        }
        for (uint8_t i = 0u; i < 8u; i++) {
            char c = name[i];
            editDisplayBuffer[1][5u + i] = c ? c : ' ';
        }
        if (menu_activePage == SAVE_PAGE &&
            menu_saveOptions.state >= SAVE_STATE_EDIT_NAME1 &&
            menu_saveOptions.state <= SAVE_STATE_EDIT_NAME8) {
            uint8_t ci = (uint8_t)(menu_saveOptions.state - SAVE_STATE_EDIT_NAME1);
            if (editModeActive) {
                editDisplayBuffer[1][4u + ci] = '[';
                editDisplayBuffer[1][6u + ci] = ']';
            } else {
                cur_want_on = 1u;
                cur_want_col = (uint8_t)(5u + ci);
                cur_want_row = 2u;
            }
        }
        memcpy(&editDisplayBuffer[1][14], menuText_ok, 2u);
        if (menu_saveOptions.state == SAVE_STATE_OK)
            editDisplayBuffer[1][13] = ARROW_SIGN;
        return;
    }

    /* Bottom row */
    if (menu_saveOptions.what < SAVE_TYPE_GLO) {
        uint16_t displayPreset = menu_currentPresetNr[menu_saveOptions.what];
        const char *displayName = preset_currentName;

        /*
         * KitMrp reuses the Kit browser presentation.
         *
         * Both Kit entries use the same numbered Kit/ existence/open cache.
         * On Load, their visible name is the selected `/Kit/.hcindex` row,
         * published before payload work. HCNAMES is read once at family entry
         * and rewritten once at family exit when committed names are dirty, so
         * it is absent from each scroll/load/save operation.
         * The top-row type tells selection dispatch whether the staged Kit
         * replaces the resident kit or copies same-type normal endpoints into
         * morph storage.
         */
        if (menu_activePage == LOAD_PAGE && menu_saveOptions.what < SAVE_TYPE_GLO) {
            if (menu_saveOptions.what == SAVE_TYPE_BANK) {
                /*
                 * S082 P3 W2: the frozen Load:[Bank] screen shows the name
                 * captured with the request; the browser cache was cleared
                 * when the user left Load/Save mid-load.
                 */
                displayName = menu_bankLoadFrozenPageActive()
                    ? filesystem_bankLoadDisplayName()
                    : filesystem_bankSlotName(
                          menu_currentPresetNr[SAVE_TYPE_BANK]);
            } else if (menu_saveOptions.what == SAVE_TYPE_SCENE) {
                displayName = filesystem_sceneSlotName(
                    menu_currentPresetNr[SAVE_TYPE_SCENE]);
            } else if (menu_saveOptions.what == SAVE_TYPE_PATTERN) {
                displayName = filesystem_patternSlotName(
                    menu_currentPresetNr[SAVE_TYPE_PATTERN]);
            } else {
                /*
                 * Kit numbers and names come from the already-loaded index.
                 *
                 * preset_currentName receives the selected `/Kit/.hcindex`
                 * row before the payload request begins. During the short
                 * family entry/exit cache window a newly scrolled number is
                 * blank; during ordinary payload/apply work the Kit index stays
                 * resident and supplies the new name immediately.
                 */
                displayName = preset_currentName;
            }
        }

        menu_formatPresetNumber3(&editDisplayBuffer[1][1], displayPreset);
        if (menu_saveOptions.state == SAVE_STATE_EDIT_PRESET_NR) {
            if (editModeActive) {
                editDisplayBuffer[1][0] = '[';
                editDisplayBuffer[1][4] = ']';
            } else {
                editDisplayBuffer[1][0] = ARROW_SIGN;
            }
        }
        memcpy(&editDisplayBuffer[1][5], displayName, 8);
    }

    if (menu_activePage == SAVE_PAGE) {
        if (menu_saveOptions.what < SAVE_TYPE_GLO) {
            if (menu_saveOptions.state >= SAVE_STATE_EDIT_NAME1 &&
                menu_saveOptions.state <= SAVE_STATE_EDIT_NAME8) {
                uint8_t ci = (uint8_t)(menu_saveOptions.state - SAVE_STATE_EDIT_NAME1);
                if (editModeActive) {
                    editDisplayBuffer[1][4+ci] = '[';
                    editDisplayBuffer[1][6+ci] = ']';
                } else {
                    /* Hardware underscore cursor beneath the name character.
                    ** Character in DDRAM is untouched — LCD controller draws
                    ** the underline in the 8th pixel row below the character. */
                    cur_want_on  = 1;
                    cur_want_col = (uint8_t)(5 + ci);
                    cur_want_row = 2;
                }
            }
        }
        if (menu_bankPageActive() && menu_bankMergeOn() &&
            menu_currentSaveWouldOverwrite())
            memcpy(&editDisplayBuffer[1][14], "MR", 2);
        else if (menu_currentSaveWouldOverwrite())
            memcpy(&editDisplayBuffer[1][14], "OW", 2);
        else
            memcpy(&editDisplayBuffer[1][14], menuText_ok, 2);
        if ((menu_saveOptions.state == SAVE_STATE_OK) ||
            (menu_saveOptions.what >= SAVE_TYPE_GLO && menu_saveOptions.state > SAVE_STATE_EDIT_TYPE)) {
            editDisplayBuffer[1][13] = ARROW_SIGN;
        }
    } else {
        /* Load page */
        if (menu_saveOptions.what >= SAVE_TYPE_GLO ||
            menu_saveOptions.what == SAVE_TYPE_SCENE ||
            menu_saveOptions.what == SAVE_TYPE_BANK ||
            menu_saveOptions.what == SAVE_TYPE_PATTERN) {
            /*
             * Explicit Load commands need a visible confirmation affordance.
             *
             * Kit/KitMrp still live-load on slot scroll and therefore hide the
             * OK text. Scene and Bank do not live-load; their row must show OK
             * so the user can move to it and click to perform the load.
             */
            memcpy(&editDisplayBuffer[1][14],
                   (menu_bankPageActive() && menu_bankMergeOn()) ? "mr"
                                                                 : menuText_ok,
                   2);
            if ((menu_saveOptions.state == SAVE_STATE_OK) ||
                (menu_saveOptions.what >= SAVE_TYPE_GLO && menu_saveOptions.state > SAVE_STATE_EDIT_TYPE)) {
                editDisplayBuffer[1][13] = ARROW_SIGN;
            }
        } else {
            editDisplayBuffer[1][14] = 0;
            editDisplayBuffer[1][15] = 0;
        }
    }
}

/*
 * Identify the live custom STEP automation page.
 *
 * Inputs: Menu page/sub-page state. Output: nonzero only for SEQ_PAGE
 * subpage 1 while the automation editor is active. Keeping this predicate in
 * one helper prevents the ordinary eight-cell table from accidentally
 * handling the empty replacement row. Affiliates: renderer and input paths.
 */
static uint8_t menu_stepAutomationPageActive(void)
{
    return (uint8_t)(menu_stepAutoActive && menu_activePage == SEQ_PAGE &&
                     (((menuIndex & MASK_PAGE) >> PAGE_SHIFT) == 2u));
}

/*
 * Reset transient STEP automation cursor/action state.
 *
 * Inputs: none. Output: the next STEP editor entry starts on its first page
 * with DELETE selected. PatternData remains untouched; this is only Menu's
 * foreground navigation state. Affiliates: active-step, track, and page
 * transition helpers.
 */
static void menu_stepAutomationReset(void)
{
    menu_stepAutoPageIndex = 0u;
    menu_stepAutoDeleteMode = 0u;
    menu_stepAutoActive = 0u;
    menu_stepAutoCursor = 0u;
    menu_stepAutoNumberLocked = 0u;
    menu_stepAutoCategory = 0u;
}

/*
 * Upper-bound clamp for a 7-bit automation value based on target dtype.
 *
 * Inputs: resolved descriptor (may be NULL). Output: maximum valid value
 * in the 7-bit automation domain. DTYPE_MENU tables return count-1 so the
 * encoder cannot produce OOB indices; MENU_WAVEFORM is excluded because
 * indices beyond the built-in table address sample slots.
 */
static uint8_t menu_automationValueMax(const ParamDescriptor *descriptor)
{
    uint8_t dtype_lo;

    if (!descriptor)
        return 127u;
    dtype_lo = (uint8_t)(descriptor->dtype & 0x0fu);
    switch (dtype_lo) {
    case DTYPE_MENU: {
        uint8_t menuId = (uint8_t)(descriptor->dtype >> 4);

        switch (menuId) {
        case MENU_FILTER:     return (uint8_t)(filterTypes[0][0] - 1u);
        case MENU_TRANS:
            /* S087 P3: step automation reaches the user one-shots too. */
            return (uint8_t)(transient_entryCount() - 1u);
        case MENU_LFO_WAVES:  return (uint8_t)(lfoWaveNames[0][0] - 1u);
        case MENU_RETRIGGER:  return (uint8_t)(retriggerNames[0][0] - 1u);
        case MENU_SYNC_RATES: return (uint8_t)(syncRateNames[0][0] - 1u);
        case MENU_OSC_TYPE:
            /* S087 B: step automation of typ, one value per step. */
            return (uint8_t)(OSC_TYPE_SELECTABLE - 1u);
        default: return 127u;
        }
    }
    case DTYPE_ON_OFF:
        /*
         * S088 P0 §2.1 D12: tagged on/off automation max.
         *
         * What:       with a non-zero dtype high nibble the automation max is
         *             count-1 from the tag's name table
         *             (menu_onoffTagNames(): run modes, voice chains or the
         *             Alkaline type); a
         *             plain on/off stays 1.
         * Why:        step automation needs the max for its bar and for the
         *             encoder increment clamp (rst/fre/itp are three values).
         * Inputs:     descriptor->dtype.  Outputs: the uint8_t maximum.
         * Affiliates: menu_onoffTagNames(); ONOFF_TAG_* (MenuText.h).
         */
        /* S089 P2: the max follows the tag (run mode or voice chain). */
        if ((uint8_t)(descriptor->dtype >> 4) != 0u)
            return (uint8_t)(menu_onoffTagNames(
                (uint8_t)(descriptor->dtype >> 4))[0][0] - 1u);
        return 1u;
    case DTYPE_MIX_FM:
        /* S085 P1: osc2 mod mode 0..3; step automation may select snc/rng. */
        return (uint8_t)(mixFmNames[0][0] - 1u);
    case DTYPE_LFO_POLARITY:
        return 2u;
    default:
        return 127u;
    }
}

/*
 * Format a 7-bit automation value into 3 display characters by dtype.
 *
 * Inputs: resolved descriptor (may be NULL), 7-bit value, output buffer.
 * Output: 3 characters written to buf. Named dtypes show their short text;
 * numeric dtypes show a space-padded decimal. DTYPE_MENU values beyond the
 * table count fall through to numeric display.
 */
static void menu_formatAutomationValue3(const ParamDescriptor *descriptor,
                                        uint8_t value, char *buf)
{
    uint8_t dtype_lo;

    if (!descriptor) {
        numtostrpu(buf, value, ' ');
        return;
    }
    if (menu_formatDtype3(descriptor->dtype, value, buf))
        return;
    dtype_lo = (uint8_t)(descriptor->dtype & 0x0fu);
    switch (dtype_lo) {
    case DTYPE_MENU: {
        uint8_t menuId = (uint8_t)(descriptor->dtype >> 4);
        uint8_t max_val = menu_automationValueMax(descriptor);

        if (menuId == MENU_WAVEFORM || value <= max_val)
            getMenuItemNameForValue(menuId, value, buf);
        else
            numtostrpu(buf, value, ' ');
        return;
    }
    case DTYPE_ON_OFF:              /* untagged: tagged lists are above */
        memcpy(buf, value ? menuText_on : menuText_off, 3);
        return;
    default:
        numtostrpu(buf, value, ' ');
        return;
    }
}

/*
 * Format a voice parameter's 7-bit automation value (S087 P1; S087 P2).
 *
 * What:       for an oscillator wave row (DTYPE_MENU, MENU_WAVEFORM) of a voice
 *             target: menu_formatWaveValue3() on a cell built for the target
 *             (sNN/lNN/wNN, the stock name, or "---" when the value selects
 *             nothing). Every other row: menu_formatAutomationValue3().
 * Why:        S087 P0 §12.4 and impl. §10.7: the automation display must name
 *             the entry the value selects for that slot's oscillator. S087 P2:
 *             this function's 8-byte name buffer received the catalogue
 *             getters' terminating NUL one byte past its end; the shared helper
 *             now owns the buffers.
 * Inputs:     target (canonical voice parameter ID), descriptor, value, buf[3].
 * Outputs:    buf (3 characters, not terminated).
 * Accessors:  the step-automation amount display and the automation edit line.
 * Affiliates: menu_formatWaveValue3(), menu_formatAutomationValue3(),
 *             instrumentParam_slot()/instrumentParam_local().
 */
static void menu_formatVoiceAutomationValue3(uint16_t target,
                                             const ParamDescriptor *descriptor,
                                             uint8_t value, char *buf)
{
    if (descriptor &&
        (descriptor->dtype & 0x0fu) == DTYPE_MENU &&
        (uint8_t)(descriptor->dtype >> 4) == MENU_WAVEFORM &&
        instrumentParam_isVoiceParameter(target)) {
        menu_cell_t cell;

        memset(&cell, 0, sizeof(cell));
        cell.kind = MENU_CELL_INSTRUMENT;
        cell.slot = instrumentParam_slot(target);
        cell.descriptor_index = instrumentParam_local(target);
        cell.descriptor = descriptor;
        menu_formatWaveValue3(&cell, value, buf);
        return;
    }
    /* S101 P3: an Spc slot's spread and feedback automation texts. */
    if (instrumentParam_isVoiceParameter(target) &&
        menu_formatSpaceValue3(menu_spaceRole(instrumentParam_slot(target),
                                              descriptor), value, buf))
        return;
    /* S089 P2: a WFd slot's automated wav value names its fold type. */
    if (descriptor && instrumentParam_isVoiceParameter(target) &&
        strcmp(descriptor->file_key, "transient_wave") == 0 &&
        instrumentManager_slotVoiceChain(instrumentParam_slot(target)) ==
            VOICE_CHAIN_WAVEFOLDER) {
        memcpy(buf, foldTypeNames[1u + ((value < VOICE_FOLD_COUNT)
                                        ? value : VOICE_FOLD_COUNT - 1u)], 3);
        return;
    }
    menu_formatAutomationValue3(descriptor, value, buf);
}

/*
 * Return whether a target is already used by another automation page.
 *
 * Inputs: decoded list, count, candidate target, and an optional page to
 * exclude. Output: nonzero on a duplicate. This enforces the one-target-per-
 * step invariant for both descriptor and Scene target IDs.
 */
static uint8_t menu_stepAutomationTargetUsed(
    const pat_automation_entry_t *autos, uint8_t count,
    uint16_t target, uint8_t exclude)
{
    uint8_t i;

    for (i = 0u; i < count; i++)
        if (i != exclude && autos[i].target == target)
            return 1u;
    return 0u;
}

/*
 * `fx` step-automation helpers (Session 072 step 9; plan §10.2, View A).
 *
 * Category 7 lists the viewed Scene's AUTOMATABLE Effect rows in registry
 * order. WIDE8 rows display their expanded value; Pattern still stores seven
 * bits. The Pattern off sentinel is excluded before every block-7 test.
 */
static uint8_t menu_stepAutomationIsEffect(uint16_t target)
{
    return (uint8_t)(target != PAT_AUTOMATION_TARGET_OFF &&
                     effectTarget_isEffectId(target));
}

static const effect_param_descriptor_t *menu_stepAutomationEffectDescriptor(
    uint8_t scene, uint16_t target)
{
    return menu_stepAutomationIsEffect(target)
        ? effects_targetDescriptor(scene, target, INSTRUMENT_TARGET_AUTOMATION)
        : 0;
}

static uint8_t menu_effectAutomationIsWide(
    const effect_param_descriptor_t *descriptor)
{
    return (uint8_t)(descriptor &&
                     (descriptor->effect_flags & EFFECT_PARAM_FLAG_WIDE8) != 0u &&
                     descriptor->expand7);
}

static void menu_formatEffectAutomationValue3(
    uint8_t scene, uint16_t target,
    const effect_param_descriptor_t *descriptor, uint8_t value, char *buf)
{
    /*
     * S091 P3 (OQ5): the Scene type may name the value (CrumpBit's `sub`:
     * dly cmb pit grn rvb instead of 0..4); otherwise the generic text.
     */
    if (effects_formatTargetValue3(scene, target, value, buf))
        return;
    if (menu_effectAutomationIsWide(descriptor))
        numtostrpu(buf, descriptor->expand7(value), ' ');
    else
        menu_formatAutomationValue3(descriptor ? &descriptor->base : 0,
                                    value, buf);
}

static uint8_t menu_effectAutomationMax(
    const effect_param_descriptor_t *descriptor)
{
    uint8_t max_val;

    if (!descriptor || menu_effectAutomationIsWide(descriptor))
        return 127u;
    max_val = menu_automationValueMax(&descriptor->base);
    return (descriptor->max_value < max_val) ? descriptor->max_value : max_val;
}

/* Step the valid Effect target list while skipping duplicate page entries. */
static instrument_param_id_t menu_stepAutomationEffectNext(
    uint8_t scene, instrument_param_id_t current, int8_t direction,
    const pat_automation_entry_t *autos, uint8_t count, uint8_t exclude)
{
    instrument_param_id_t candidate = menu_stepAutomationIsEffect(current)
        ? current : INSTRUMENT_PARAM_INVALID;
    uint8_t i;

    for (i = 0u; i < EFFECT_PARAM_COUNT; i++) {
        instrument_param_id_t next = effects_stepTarget(
            scene, candidate, direction, INSTRUMENT_TARGET_AUTOMATION);

        if (next == candidate)
            return current;
        if (next == INSTRUMENT_PARAM_INVALID)
            return (direction < 0) ? INSTRUMENT_PARAM_INVALID : current;
        if (!menu_stepAutomationTargetUsed(autos, count, next, exclude))
            return next;
        candidate = next;
    }
    return current;
}

/*
 * Render an Effect target's category and long name into the detail target
 * row (S091 P6: named by the Scene's variant, effects_targetLabels(), so a
 * CrumpBit row reads e.g. "Comb Note" in a `cmb` Scene).
 */
static void menu_stepAutomationEffectLabel(uint8_t scene, uint16_t target)
{
    const char *cat = NULL;
    const char *lng = NULL;
    uint8_t i = 0u;
    uint8_t j = 0u;

    (void)effects_targetLabels(scene, target, INSTRUMENT_TARGET_AUTOMATION,
                               NULL, &cat, &lng);
    while (i < 14u && cat && cat[i]) {
        editDisplayBuffer[1][2u + i] = cat[i];
        i++;
    }
    while (i < 14u && lng && lng[j])
        editDisplayBuffer[1][2u + i++] = lng[j++];
}

/*
 * Find the first unused automatable descriptor for one target slot.
 *
 * Inputs: viewed Scene, zero-based slot, and current step list. Output: the
 * first registry target not already present, or INSTRUMENT_PARAM_INVALID when
 * the slot exposes no free automatable target. Affiliate:
 * instrumentManager_stepTargetForSlot().
 */
static instrument_param_id_t menu_stepAutomationFirstTarget(
    uint8_t scene_index, uint8_t slot,
    const pat_automation_entry_t *autos, uint8_t count)
{
    instrument_param_id_t candidate;
    uint8_t i;

    candidate = instrumentManager_stepTargetForSlot(
        scene_index, slot, INSTRUMENT_PARAM_INVALID, 1,
        INSTRUMENT_TARGET_AUTOMATION);
    for (i = 0u; i < INSTRUMENT_PARAM_COUNT &&
                candidate != INSTRUMENT_PARAM_INVALID; i++) {
        if (!menu_stepAutomationTargetUsed(autos, count, candidate, 0xffu))
            return candidate;
        {
            instrument_param_id_t next = instrumentManager_stepTargetForSlot(
                scene_index, slot, candidate, 1,
                INSTRUMENT_TARGET_AUTOMATION);
            if (next == candidate)
                break;
            candidate = next;
        }
    }
    return INSTRUMENT_PARAM_INVALID;
}

/*
 * Step one slot's valid target list while skipping duplicate page targets.
 *
 * Inputs: Scene/slot, current target, signed movement, decoded list, and the
 * page being edited. Output: the next unused canonical target or the current
 * target when the bounded registry walk cannot move. Voice descriptor order is
 * owned by InstrumentManager; Menu owns only uniqueness filtering.
 */
static instrument_param_id_t menu_stepAutomationNextTarget(
    uint8_t scene_index, uint8_t slot, instrument_param_id_t current,
    int8_t direction, const pat_automation_entry_t *autos, uint8_t count,
    uint8_t exclude)
{
    instrument_param_id_t candidate = current;
    uint8_t i;

    if (direction == 0)
        return current;
    if (direction < 0 &&
        (current == INSTRUMENT_PARAM_INVALID ||
         !instrumentManager_targetValid(scene_index, current,
                                        INSTRUMENT_TARGET_AUTOMATION)))
        return current;
    for (i = 0u; i < INSTRUMENT_PARAM_COUNT; i++) {
        instrument_param_id_t next = instrumentManager_stepTargetForSlot(
            scene_index, slot, candidate, direction,
            INSTRUMENT_TARGET_AUTOMATION);
        if (next == candidate || next == INSTRUMENT_PARAM_INVALID)
            return current;
        if (!menu_stepAutomationTargetUsed(autos, count, next, exclude))
            return next;
        candidate = next;
    }
    return current;
}

/*
 * Atomically replace a page target while preserving uniqueness.
 *
 * Inputs: old/new canonical targets, page value, and current list count.
 * Output: the new target is written before the old one is removed whenever
 * capacity permits. At the 63-entry limit the old entry is temporarily removed
 * and restored on failure so a full block can still change target without an
 * intermediate duplicate. On success the automation-presence search restarts
 * (S078 P3): this is the single path for every STEP-editor target change
 * (VOI/category cycling and PAR cycling in menu_stepAutomationEdit()), and a
 * changed target can add or remove a `len`/`scl`/`shf` name underline on the
 * STEP track-settings page. The editor only runs on SEQ_PAGE
 * (menu_stepAutomationPageActive()), so the restart selects the SEQ
 * active-track geometry, and the search, serviced on every SEQ subpage, has
 * finished before the user returns to the track settings. Accessor:
 * menu_stepAutomationEdit(). Affiliates: va_searchRestart(), va_scanService(),
 * patSvc_writeStepAutomation(), patSvc_removeStepAutomation().
 */
static uint8_t menu_stepAutomationReplaceTarget(
    uint8_t scene, uint8_t track, uint8_t step,
    uint16_t old_target, uint16_t new_target, uint8_t value, uint8_t count)
{
    /*
     * Normalize UI's wide invalid value to Pattern's nine-bit off entry.
     *
     * Inputs: canonical editor targets, where INSTRUMENT_PARAM_INVALID means
     * off. Output: all service/data mutations use PAT_AUTOMATION_TARGET_OFF;
     * no 0xffff value is truncated into a live pool record. This is the D17
     * storage boundary and is intentionally adjacent to replacement logic.
     */
    if (old_target == INSTRUMENT_PARAM_INVALID)
        old_target = PAT_AUTOMATION_TARGET_OFF;
    if (new_target == INSTRUMENT_PARAM_INVALID)
        new_target = PAT_AUTOMATION_TARGET_OFF;
    if (old_target == new_target)
        return 0u;
    if (count < PAT_BLOCK_AUTO_COUNT_MASK) {
        if (!patSvc_writeStepAutomation(scene, track, step, new_target, value))
            return 0u;
        (void)patSvc_removeStepAutomation(scene, track, step, old_target);
        /* S078 P3: a target change can move a track-settings name marker. */
        va_searchRestart();
        return 1u;
    }
    if (!patSvc_removeStepAutomation(scene, track, step, old_target))
        return 0u;
    if (patSvc_writeStepAutomation(scene, track, step, new_target, value)) {
        /* S078 P3: a target change can move a track-settings name marker. */
        va_searchRestart();
        return 1u;
    }
    (void)patSvc_writeStepAutomation(scene, track, step, old_target, value);
    return 0u;
}

/*
 * Add the default automation entry for the selected step.
 *
 * Inputs: current viewed Scene and active track. Output: a persistent row with
 * the nine-bit Pattern off sentinel and value zero. The user then chooses a
 * VOI category and PAR target explicitly, so opening/editing Add cannot
 * silently affect the first descriptor while playback is active. The
 * sentinel is accepted by PatternData but is skipped by sequencer playback.
 * Affiliate: PAT_AUTOMATION_TARGET_OFF and patSvc_writeStepAutomation().
 */
static uint8_t menu_stepAutomationAddDefault(void)
{
    uint8_t scene = menu_getViewedPattern();
    uint8_t track = menu_getActiveVoice();
    return patSvc_writeStepAutomation(scene, track,
                                      parameter_values[PAR_ACTIVE_STEP],
                                      PAT_AUTOMATION_TARGET_OFF, 0u);
}

/*
 * Ensure the selected automation page exists before a pot edits it.
 *
 * Inputs: current page cursor. Output: nonzero when the page is an existing
 * entry after optional default creation; a failed Add leaves PatternData and
 * the cursor unchanged. Affiliate: menu_stepAutomationHandleKnob().
 */
static uint8_t menu_stepAutomationEnsurePage(void)
{
    uint8_t count = pat_stepAutomationCount(
        menu_getViewedPattern(), menu_getActiveVoice(),
        parameter_values[PAR_ACTIVE_STEP]);

    if (menu_stepAutoPageIndex < count)
        return 1u;
    if (!menu_stepAutomationAddDefault())
        return 0u;
    count = pat_stepAutomationCount(menu_getViewedPattern(),
                                    menu_getActiveVoice(),
                                    parameter_values[PAR_ACTIVE_STEP]);
    if (count == 0u)
        return 0u;
    if (menu_stepAutoPageIndex >= count)
        menu_stepAutoPageIndex = (uint8_t)(count - 1u);
    return 1u;
}

/*
 * Classify one stored STEP automation target for VOI rendering/editing.
 *
 * Inputs: Pattern's canonical target or PAT_AUTOMATION_TARGET_OFF. Output:
 * 0..5 for voice slots, 6 for Scene targets, and 7 for the `fx` Effect
 * category (block 7, Session 072 step 9). The wide invalid sentinel and the
 * Pattern off value are accepted as aliases so stale editor state cannot be
 * mistaken for voice slot zero.
 */
static uint8_t menu_stepAutomationCategory(uint16_t target)
{
    if (instrumentParam_isVoiceParameter(target))
        return instrumentParam_slot(target);
    if (sceneModTarget_isSceneTarget(target))
        return 6u;
    return 7u;
}

/* Return nonzero for either UI off representation. */
static uint8_t menu_stepAutomationTargetOff(uint16_t target)
{
    return (uint8_t)(target == PAT_AUTOMATION_TARGET_OFF ||
                     target == INSTRUMENT_PARAM_INVALID);
}

/*
 * Read the current value for a newly selected step-automation target.
 *
 * Inputs: viewed Scene and a valid voice-descriptor or Scene target. Output:
 * the target's current value in Pattern's 7-bit automation storage domain.
 * Voice descriptor images and 7-bit Scene values are clamped to 127; Scene
 * Voice Morph is converted with the same endpoint-preserving halving used by
 * runtime automation. This keeps PAR selection immediately useful without
 * changing D17's category-change default of off/zero.
 */
static uint8_t menu_stepAutomationCurrentValue(
    uint8_t scene, instrument_param_id_t target)
{
    /* Effect rows use seven-bit storage, with WIDE8 inverse expansion. */
    if (menu_stepAutomationIsEffect(target)) {
        const effect_param_descriptor_t *descriptor =
            menu_stepAutomationEffectDescriptor(scene, target);
        uint8_t value;

        if (!descriptor)
            return 0u;
        value = effects_getParameter(scene, effectTarget_local(target),
                                     EFFECT_IMAGE_NORMAL);
        if (menu_effectAutomationIsWide(descriptor))
            return menu_morphAutomationStore(value);
        if (value > descriptor->max_value)
            value = descriptor->max_value;
        /* S091 P5: a ranged row's floor. */
        if (value < effects_descriptorMin(descriptor))
            value = effects_descriptorMin(descriptor);
        return (value > 127u) ? 127u : value;
    }
    if (instrumentParam_isVoiceParameter(target) &&
        instrumentManager_targetValid(scene, target,
                                      INSTRUMENT_TARGET_AUTOMATION)) {
        const kit_instrument_slot_t *instrument =
            scene_instrumentSlotConst(scene, instrumentParam_slot(target));
        uint8_t value = instrument
            ? instrument->parameter_images.instrument_parameters[
                  instrumentParam_local(target)]
            : 0u;
        return (value > 127u) ? 127u : value;
    }

    if (sceneModTarget_isSceneTarget(target)) {
        const scene_mod_target_descriptor_t *descriptor =
            sceneModTarget_descriptor(target);
        uint8_t value = 0u;

        if (!descriptor)
            return 0u;
        switch (descriptor->kind) {
        case SCENE_MOD_TARGET_KIND_VOICE_MORPH:
            return menu_morphAutomationStore(
                scene_getVoiceMorphAmount(scene, descriptor->voice_slot));
        case SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY:
            /* S104 P1: `7dc` addresses layer 0. */
            value = scene_getSlot6Track7Decay(scene, 0u);
            break;
        case SCENE_MOD_TARGET_KIND_FX_SEND:
            value = scene_getVoiceFxSendAmount(scene, descriptor->voice_slot);
            break;
        case SCENE_MOD_TARGET_KIND_EFFECT_MORPH:
            /* `fxm` stores seven bits like voice Morph. */
            return menu_morphAutomationStore(scene_getEffectMorphAmount(scene));
        case SCENE_MOD_TARGET_KIND_GEN_LANE:
            /* S106 P8 (W2, Q5): a new lane entry starts from the viewed
             * Scene's stored Normal lane byte, not 0. Lanes 3 and 4 are
             * packed (oct + nln, dir + vel), so the seed keeps both fields.
             * The clamp below passes it (lane rows have max_value 127). */
            (void)gen_laneStoredValue(scene, target, &value);
            break;
        default:
            value = 0u;
            break;
        }
        if (value > (uint8_t)descriptor->max_value)
            value = (uint8_t)descriptor->max_value;
        return (value > 127u) ? 127u : value;
    }
    return 0u;
}

/*
 * Edit one selected automation field with the main encoder.
 *
 * Inputs: signed encoder delta and the custom page/field cursor. Output:
 * nonzero when PatternData commits a target/value change. Field 0 is an
 * action selector; fields 1/2/3 edit voice/parameter/value respectively, with
 * duplicate target candidates skipped. Affiliate: menu_encoderChangeParameter.
 */
static uint8_t menu_stepAutomationEdit(uint8_t field, int8_t inc)
{
    pat_automation_entry_t autos[PAT_BLOCK_AUTO_COUNT_MASK];
    uint8_t scene;
    uint8_t track;
    uint8_t step;
    uint8_t count;
    uint8_t page;

    if (!menu_stepAutomationPageActive() || inc == 0)
        return 0u;
    scene = menu_getViewedPattern();
    track = menu_getActiveVoice();
    step = parameter_values[PAR_ACTIVE_STEP];
    count = pat_readStepAutomations(scene, track, step, autos,
                                    PAT_BLOCK_AUTO_COUNT_MASK);
    page = menu_stepAutoPageIndex;
    if (page >= count || field == 0u || field > 3u)
        return 0u;

    if (field == 1u) {
        /*
         * Step-edit VOI/category cycling.
         *
         * Inputs: signed movement and the current Pattern target. Output:
         * categories cycle voices 1..6, `scn`, `fx`; every transition writes
         * D17's off sentinel so PAR selection is explicit. Same-category
         * target retention is intentionally not attempted: a voice/category
         * change must never silently retarget a playing step.
         */
        instrument_param_id_t old_target = autos[page].target;
        instrument_param_id_t new_target;
        uint8_t old_category = menu_stepAutomationTargetOff(old_target)
            ? menu_stepAutoCategory
            : menu_stepAutomationCategory(old_target);
        uint8_t new_category = old_category;
        uint8_t movement = (uint8_t)(inc < 0 ? -inc : inc);

        while (movement--) {
            if (inc > 0)
                new_category = (uint8_t)((new_category + 1u) % 8u);
            else
                new_category = (new_category == 0u) ? 7u
                    : (uint8_t)(new_category - 1u);
        }
        if (new_category == old_category)
            return 0u;
        new_target = PAT_AUTOMATION_TARGET_OFF;
        menu_stepAutoCategory = new_category;
        return menu_stepAutomationReplaceTarget(
            scene, track, step, old_target, new_target, 0u,
            count);
    }

    if (field == 2u) {
        /*
         * Step-edit PAR cycling.
         *
         * Inputs: signed movement, current category, and duplicate target
         * list. Output: descriptor traversal for voice categories, filtered
         * Scene-target traversal for `scn`, and registry-ordered Effect
         * traversal for `fx`.
         * Movement from the D17 off sentinel selects the first available
         * target in the remembered category; movement backward from a first
         * target returns to the same sentinel.
         */
        instrument_param_id_t old_target = autos[page].target;
        instrument_param_id_t new_target;
        uint8_t new_value;

        if (menu_stepAutomationTargetOff(old_target)) {
            if (inc < 0)
                return 0u;
            if (menu_stepAutoCategory < 6u) {
                new_target = menu_stepAutomationFirstTarget(
                    scene, menu_stepAutoCategory, autos, count);
            } else if (menu_stepAutoCategory == 6u) {
                new_target = sceneModTarget_step(
                    INSTRUMENT_PARAM_INVALID, 1,
                    SCENE_MOD_TARGET_USE_AUTOMATION);
                while (new_target != INSTRUMENT_PARAM_INVALID &&
                       menu_stepAutomationTargetUsed(autos, count,
                                                     new_target, page)) {
                    instrument_param_id_t next = sceneModTarget_step(
                        new_target, 1, SCENE_MOD_TARGET_USE_AUTOMATION);
                    if (next == new_target)
                        break;
                    new_target = next;
                }
            } else if (menu_stepAutoCategory == 7u) {
                /* `fx`: first unused AUTOMATABLE Effect row. */
                new_target = menu_stepAutomationEffectNext(
                    scene, INSTRUMENT_PARAM_INVALID, 1, autos, count, page);
            } else {
                return 0u;
            }
        } else if (instrumentParam_isVoiceParameter(old_target)) {
            new_target = menu_stepAutomationNextTarget(
                scene, instrumentParam_slot(old_target), old_target, inc,
                autos, count, page);
        } else if (sceneModTarget_isSceneTarget(old_target)) {
            uint8_t tries;
            new_target = old_target;
            for (tries = 0u; tries < sceneModTarget_count(); tries++) {
                instrument_param_id_t candidate = sceneModTarget_step(
                    new_target, inc, SCENE_MOD_TARGET_USE_AUTOMATION);
                if (candidate == new_target)
                    break;
                if (candidate == INSTRUMENT_PARAM_INVALID) {
                    new_target = candidate;
                    break;
                }
                if (!menu_stepAutomationTargetUsed(autos, count,
                                                   candidate, page)) {
                    new_target = candidate;
                    break;
                }
                new_target = candidate;
            }
        } else if (menu_stepAutomationIsEffect(old_target)) {
            new_target = menu_stepAutomationEffectNext(
                scene, old_target, inc, autos, count, page);
        } else {
            return 0u;
        }
        if (new_target == INSTRUMENT_PARAM_INVALID)
            new_target = PAT_AUTOMATION_TARGET_OFF;
        if (new_target == old_target)
            return 0u;
        new_value = menu_stepAutomationTargetOff(new_target)
            ? 0u : menu_stepAutomationCurrentValue(scene, new_target);
        return menu_stepAutomationReplaceTarget(
            scene, track, step, old_target, new_target, new_value,
            count);
    }

    if (field == 3u) {
        instrument_param_id_t vt = autos[page].target;
        const ParamDescriptor *desc = 0;
        uint8_t max_val = 127u;
        /* min_val (S091 P5): a ranged Effect row's floor, else 0. */
        uint8_t min_val = 0u;
        int16_t next;

        if (instrumentParam_isVoiceParameter(vt) &&
            instrumentManager_targetValid(scene, vt,
                                          INSTRUMENT_TARGET_AUTOMATION)) {
            uint8_t s = instrumentParam_slot(vt);
            const kit_instrument_slot_t *inst =
                scene_instrumentSlotConst(scene, s);

            if (inst)
                desc = instrumentManager_descriptor(
                    inst->type, instrumentParam_local(vt));
        }
        if (menu_stepAutomationTargetOff(vt))
            return 0u;
        max_val = menu_automationValueMax(desc);
        /*
         * S089 P2: under WFd the transient wav byte is a fold type, so step
         * automation stops at the last fold type. menu_automationValueMax()
         * has no slot; this caller knows it. Values that arrive another
         * way are clamped by voiceFold_process() at render.
         */
        if (desc && instrumentParam_isVoiceParameter(vt) &&
            strcmp(desc->file_key, "transient_wave") == 0 &&
            instrumentManager_slotVoiceChain(instrumentParam_slot(vt)) ==
                VOICE_CHAIN_WAVEFOLDER)
            max_val = (uint8_t)(VOICE_FOLD_COUNT - 1u);
        /* S101 P3: under Spc the wav byte is the spread, 0..127. */
        if (desc && instrumentParam_isVoiceParameter(vt) &&
            menu_spaceRole(instrumentParam_slot(vt), desc) == MENU_SPC_SPREAD)
            max_val = 127u;
        if (sceneModTarget_isSceneTarget(vt)) {
            const scene_mod_target_descriptor_t *scene_desc =
                sceneModTarget_descriptor(vt);
            if (scene_desc)
                max_val = menu_sceneTargetIsMorph(scene_desc)
                    ? 127u : (uint8_t)scene_desc->max_value;
        } else if (menu_stepAutomationIsEffect(vt)) {
            /* Effect Pattern values remain seven-bit. */
            max_val = menu_effectAutomationMax(
                menu_stepAutomationEffectDescriptor(scene, vt));
            if (!menu_effectAutomationIsWide(
                    menu_stepAutomationEffectDescriptor(scene, vt)))
                min_val = effects_descriptorMin(
                    menu_stepAutomationEffectDescriptor(scene, vt));
        }
        next = (int16_t)autos[page].value + inc;
        if (next < (int16_t)min_val)
            next = (int16_t)min_val;
        if (next > (int16_t)max_val)
            next = (int16_t)max_val;
        if ((uint8_t)next == autos[page].value)
            return 0u;
        return patSvc_writeStepAutomation(scene, track, step, vt, (uint8_t)next);
    }
    return 0u;
}

/*
 * Edit one custom automation field from an endless pot.
 *
 * Inputs: pot column 0..3 and signed delta. Output: nonzero when the action,
 * target, or value changes. Any pot turn on the Add page creates the default
 * entry first; duplicate targets remain unavailable during target stepping.
 */
static uint8_t menu_stepAutomationHandleKnob(uint8_t knobNr, int8_t delta)
{
    if (!menu_stepAutomationPageActive() || delta == 0u)
        return 0u;
    if (knobNr == 0u) {
        menu_stepAutoDeleteMode = (uint8_t)(!menu_stepAutoDeleteMode);
        return 1u;
    }
    if (!menu_stepAutomationEnsurePage())
        return 0u;
    return menu_stepAutomationEdit(knobNr, delta);
}

/*
 * Execute the custom page's item-0 action.
 *
 * Inputs: selected automation page and DELETE/CLEAR mode. Output: Add creates
 * the default entry; DELETE removes the current entry; CLEAR removes every
 * automation from the selected step. The cursor is clamped to the resulting
 * page count. Affiliate: the encoder click path.
 */
static uint8_t menu_stepAutomationExecuteItem0(void)
{
    pat_automation_entry_t autos[PAT_BLOCK_AUTO_COUNT_MASK];
    uint8_t scene = menu_getViewedPattern();
    uint8_t track = menu_getActiveVoice();
    uint8_t step = parameter_values[PAR_ACTIVE_STEP];
    uint8_t count = pat_readStepAutomations(scene, track, step, autos,
                                            PAT_BLOCK_AUTO_COUNT_MASK);
    uint8_t page = menu_stepAutoPageIndex;

    if (page >= count) {
        if (!menu_stepAutomationAddDefault())
            return 0u;
        /*
         * A clicked Add becomes an assigned page at cursor item 0. Number
         * lock is cleared because the newly created page is now editable.
         */
        menu_stepAutoCursor = 0u;
        menu_stepAutoNumberLocked = 0u;
    } else if (menu_stepAutoDeleteMode) {
        (void)patSvc_removeTrackAutomationByTarget(scene, track, autos[page].target);
        /*
         * S066 / S078 P3: a target deletion can change the Pattern-wide name
         * marker. What: restart the presence search unconditionally. Why:
         * this editor only runs on SEQ_PAGE (menu_stepAutomationPageActive()),
         * so the former menu_isVoicePage() guard was never true and a deleted
         * `len`/`scl`/`shf` target kept its STEP track-settings underline.
         * Output: SEQ active-track search reset. Affiliates:
         * va_searchRestart(), va_scanService(), sa_applyTrackMarkers().
         */
        va_searchRestart();
    } else {
        (void)patSvc_removeStepAutomation(scene, track, step, autos[page].target);
        /* S066 / S078 P3: as above - unconditional SEQ_PAGE search restart. */
        va_searchRestart();
    }
    count = pat_stepAutomationCount(scene, track, step);
    if (menu_stepAutoPageIndex > count)
        menu_stepAutoPageIndex = count;
    return 1u;
}

/*
 * Render the variable-length STEP automation page.
 *
 * What: render the cursor-driven compact automation page or one selected
 * voice/parameter/amount detail view. Why: the normal Page table has no fixed
 * number of automation rows and cannot express the synthetic Add page.
 * Inputs: PatternData's decoded list, Menu cursor, and current target
 * descriptors. Output: two complete 16-column LCD rows with stale characters
 * cleared before every frame. Affiliates: menu_repaintGeneric(),
 * InstrumentManager, and SceneModTargets.
 */
static void menu_repaintStepAutomation(void)
{
    pat_automation_entry_t autos[PAT_BLOCK_AUTO_COUNT_MASK];
    uint8_t scene = menu_getViewedPattern();
    uint8_t track = menu_getActiveVoice();
    uint8_t step = parameter_values[PAR_ACTIVE_STEP];
    uint8_t count = pat_readStepAutomations(scene, track, step, autos,
                                            PAT_BLOCK_AUTO_COUNT_MASK);
    uint8_t page = menu_stepAutoPageIndex;
    uint8_t on_add = (uint8_t)(page >= count);

    memset(editDisplayBuffer[0], ' ', 16u);
    memset(editDisplayBuffer[1], ' ', 16u);

    if (editModeActive && !on_add && menu_stepAutoCursor >= 2u) {
        uint16_t target = autos[page].target;

        if (sceneModTarget_isSceneTarget(target))
            menu_stepAutoCategory = 6u;
        else if (menu_stepAutomationIsEffect(target))
            menu_stepAutoCategory = 7u;
        else if (instrumentParam_isVoiceParameter(target))
            menu_stepAutoCategory = instrumentParam_slot(target);

        if (menu_stepAutoCursor == 2u) {
            memcpy(&editDisplayBuffer[0][0], "Target  Voice", 13u);
            if (sceneModTarget_isSceneTarget(target)) {
                menu_copyPaddedField(&editDisplayBuffer[1][2], "scn", 3u);
            } else if (menu_stepAutomationIsEffect(target)) {
                menu_copyPaddedField(&editDisplayBuffer[1][2], "fx", 3u);
            } else if (instrumentParam_isVoiceParameter(target) &&
                instrumentManager_targetValid(scene, target,
                                              INSTRUMENT_TARGET_AUTOMATION)) {
                numtostru(&editDisplayBuffer[1][2],
                          (uint8_t)(instrumentParam_slot(target) + 1u));
            } else if (menu_stepAutomationTargetOff(target) &&
                       menu_stepAutoCategory < 6u) {
                numtostru(&editDisplayBuffer[1][2],
                          (uint8_t)(menu_stepAutoCategory + 1u));
            } else if (menu_stepAutomationTargetOff(target) &&
                       menu_stepAutoCategory == 6u) {
                menu_copyPaddedField(&editDisplayBuffer[1][2], "scn", 3u);
            } else if (menu_stepAutomationTargetOff(target) &&
                       menu_stepAutoCategory == 7u) {
                menu_copyPaddedField(&editDisplayBuffer[1][2], "fx", 3u);
            } else {
                menu_copyPaddedField(&editDisplayBuffer[1][2],
                                     "Invalid", 7u);
            }
        } else if (menu_stepAutoCursor == 3u) {
            const char *label = 0;
            uint8_t label_width = 0u;

            memcpy(&editDisplayBuffer[0][0], "Target  Parametr", 16u);
            if (menu_stepAutomationTargetOff(target)) {
                menu_copyPaddedField(&editDisplayBuffer[1][2], "---", 3u);
            } else if (sceneModTarget_isSceneTarget(target)) {
                /*
                 * S106 P7 (SD1): Scene target labels come from the formatter,
                 * because generator lane rows carry no strings. Category, a
                 * space, then the long name, trimmed of the formatter's
                 * padding, in 14 columns as before.
                 */
                if (sceneModTarget_descriptor(target)) {
                    char cat8[8];
                    char lng8[8];
                    uint8_t i = 0u;
                    uint8_t j;
                    uint8_t n;

                    sceneModTarget_formatFull(target, cat8, lng8);
                    for (n = 8u; n > 0u && cat8[n - 1u] == ' '; n--)
                        ;
                    for (j = 0u; j < n; j++)
                        editDisplayBuffer[1][2u + i++] = cat8[j];
                    editDisplayBuffer[1][2u + i++] = ' ';
                    for (n = 8u; n > 0u && lng8[n - 1u] == ' '; n--)
                        ;
                    for (j = 0u; j < n && i < 14u; j++)
                        editDisplayBuffer[1][2u + i++] = lng8[j];
                } else {
                    label = "Invalid";
                    label_width = 7u;
                }
            } else if (instrumentParam_isVoiceParameter(target) &&
                       instrumentManager_targetValid(
                           scene, target, INSTRUMENT_TARGET_AUTOMATION)) {
                uint8_t slot = instrumentParam_slot(target);
                const kit_instrument_slot_t *instrument =
                    scene_instrumentSlotConst(scene, slot);
                const ParamDescriptor *descriptor = instrument
                    ? instrumentManager_descriptor(
                          instrument->type, instrumentParam_local(target))
                    : 0;
                if (descriptor) {
                    /* S089 P2: WFd relabels the transient cells. */
                    const char *cat = menuLabel_cat(descriptor->cat_id);
                    const char *lng = menuLabel_long(descriptor->long_id);
                    uint8_t i = 0u;
                    uint8_t j = 0u;

                    menu_instrumentCellLabels(slot, descriptor, &cat, &lng);
                    while (i < 14u && cat && cat[i]) {
                        editDisplayBuffer[1][2u + i] =
                            cat[i];
                        i++;
                    }
                    while (i < 14u && lng && lng[j]) {
                        editDisplayBuffer[1][2u + i] =
                            lng[j++];
                        i++;
                    }
                } else {
                    label = "Invalid";
                    label_width = 7u;
                }
            } else if (menu_stepAutomationIsEffect(target)) {
                const effect_param_descriptor_t *effect_descriptor =
                    menu_stepAutomationEffectDescriptor(scene, target);

                if (effect_descriptor)
                    menu_stepAutomationEffectLabel(scene, target);
                else {
                    label = "Invalid";
                    label_width = 7u;
                }
            } else {
                label = "Invalid";
                label_width = 7u;
            }
            if (label)
                menu_copyPaddedField(&editDisplayBuffer[1][2], label,
                                     label_width);
        } else {
            uint8_t amt_value = autos[page].value;
            char *amt_out = &editDisplayBuffer[1][2];

            memcpy(&editDisplayBuffer[0][0], "Autom.  Amount", 14u);
            {
                const ParamDescriptor *desc = 0;

                if (instrumentParam_isVoiceParameter(target) &&
                    instrumentManager_targetValid(scene, target,
                                                  INSTRUMENT_TARGET_AUTOMATION)) {
                    uint8_t slot = instrumentParam_slot(target);
                    const kit_instrument_slot_t *inst =
                        scene_instrumentSlotConst(scene, slot);

                    if (inst)
                        desc = instrumentManager_descriptor(
                            inst->type, instrumentParam_local(target));
                }
                if (menu_stepAutomationTargetOff(target)) {
                    menu_copyPaddedField(amt_out, "off", 3u);
                } else if (sceneModTarget_isSceneTarget(target)) {
                    const scene_mod_target_descriptor_t *scene_descriptor =
                        sceneModTarget_descriptor(target);
                    uint8_t display_value = amt_value;
                    if (scene_descriptor && menu_sceneTargetIsMorph(
                            scene_descriptor))
                        display_value = menu_morphAutomationExpand(amt_value);
                    numtostrpu(amt_out, display_value, ' ');
                } else if (menu_stepAutomationIsEffect(target)) {
                    menu_formatEffectAutomationValue3(
                        scene, target,
                        menu_stepAutomationEffectDescriptor(scene, target),
                        amt_value, amt_out);
                } else {
                    menu_formatVoiceAutomationValue3(target, desc, amt_value,
                                                     amt_out);
                }
            }
        }
        return;
    }

    /* Compact view uses one selectable number, action, and three fields. */
    editDisplayBuffer[0][0] = menu_stepAutoNumberLocked ? '*'
        : (menu_stepAutoCursor == 0u ? '>' : ' ');
    editDisplayBuffer[0][1] = (char)('0' + (page / 10u));
    editDisplayBuffer[0][2] = (char)('0' + (page % 10u));
    memcpy(&editDisplayBuffer[0][4], "voi", 3u);
    memcpy(&editDisplayBuffer[0][8], "par", 3u);
    memcpy(&editDisplayBuffer[0][12], "amt", 3u);
    if (!on_add && menu_stepAutoCursor == 2u)
        upr_three(&editDisplayBuffer[0][4]);
    if (!on_add && menu_stepAutoCursor == 3u)
        upr_three(&editDisplayBuffer[0][8]);
    if (!on_add && menu_stepAutoCursor == 4u)
        upr_three(&editDisplayBuffer[0][12]);

    if (on_add) {
        editDisplayBuffer[1][0] = menu_stepAutoCursor == 1u ? '>' : ' ';
        memcpy(&editDisplayBuffer[1][1], "add", 3u);
        if (menu_stepAutoCursor == 1u)
            upr_three(&editDisplayBuffer[1][1]);
        memcpy(&editDisplayBuffer[1][5], "off", 3u);
        memcpy(&editDisplayBuffer[1][9], "off", 3u);
        memcpy(&editDisplayBuffer[1][13], "off", 3u);
    } else {
        uint16_t target = autos[page].target;
        uint8_t valid = (uint8_t)(!menu_stepAutomationTargetOff(target) &&
            instrumentManager_targetValid(scene, target,
                                          INSTRUMENT_TARGET_AUTOMATION));
        const ParamDescriptor *descriptor = 0;

        if (sceneModTarget_isSceneTarget(target))
            menu_stepAutoCategory = 6u;
        else if (menu_stepAutomationIsEffect(target))
            menu_stepAutoCategory = 7u;
        else if (valid && instrumentParam_isVoiceParameter(target))
            menu_stepAutoCategory = instrumentParam_slot(target);

        editDisplayBuffer[0][15] =
            (uint8_t)(page + 1u < count ||
                      (page + 1u == count &&
                       count < PAT_BLOCK_AUTO_COUNT_MASK)) ? '>' : ' ';
        editDisplayBuffer[1][0] = menu_stepAutoCursor == 1u ? '>' : ' ';
        if (menu_stepAutoDeleteMode)
            memcpy(&editDisplayBuffer[1][1], "clr", 3u);
        else
            memcpy(&editDisplayBuffer[1][1], "del", 3u);
        if (menu_stepAutoCursor == 1u)
            upr_three(&editDisplayBuffer[1][1]);
        if (sceneModTarget_isSceneTarget(target)) {
            memcpy(&editDisplayBuffer[1][5], "scn", 3u);
            sceneModTarget_formatShort(target, &editDisplayBuffer[1][9]);
        } else if (valid && instrumentParam_isVoiceParameter(target)) {
            uint8_t slot = instrumentParam_slot(target);
            const kit_instrument_slot_t *instrument =
                scene_instrumentSlotConst(scene, slot);

            if (instrument)
                descriptor = instrumentManager_descriptor(
                    instrument->type, instrumentParam_local(target));
            numtostru(&editDisplayBuffer[1][5], (uint8_t)(slot + 1u));
            if (descriptor)   /* S101 P3: an Spc cell's name */
                menu_copyPaddedField(&editDisplayBuffer[1][9],
                                     menu_instrumentShortLabel(slot, descriptor), 3u);
            else
                menu_copyPaddedField(&editDisplayBuffer[1][9], "inv", 3u);
        } else if (menu_stepAutomationIsEffect(target)) {
            /* View A `fx` row: category plus the Effect row short label. */
            const effect_param_descriptor_t *effect_descriptor =
                menu_stepAutomationEffectDescriptor(scene, target);

            memcpy(&editDisplayBuffer[1][5], "fx ", 3u);
            menu_copyPaddedField(&editDisplayBuffer[1][9],
                                 effect_descriptor
                                     ? menuLabel_short(effect_descriptor->base.short_id)
                                     : "inv", 3u);
        } else if (menu_stepAutoCategory < 6u) {
            numtostru(&editDisplayBuffer[1][5],
                      (uint8_t)(menu_stepAutoCategory + 1u));
            menu_copyPaddedField(&editDisplayBuffer[1][9], "off", 3u);
        } else if (menu_stepAutoCategory == 6u) {
            memcpy(&editDisplayBuffer[1][5], "scn", 3u);
            menu_copyPaddedField(&editDisplayBuffer[1][9], "off", 3u);
        } else {
            memcpy(&editDisplayBuffer[1][5], "fx ", 3u);
            menu_copyPaddedField(&editDisplayBuffer[1][9], "---", 3u);
        }
        if (menu_stepAutomationTargetOff(target)) {
            menu_copyPaddedField(&editDisplayBuffer[1][13], "off", 3u);
        } else if (sceneModTarget_isSceneTarget(target)) {
            const scene_mod_target_descriptor_t *scene_descriptor =
                sceneModTarget_descriptor(target);
            uint8_t display_value = autos[page].value;
            if (scene_descriptor && menu_sceneTargetIsMorph(scene_descriptor))
                display_value = menu_morphAutomationExpand(display_value);
            numtostrpu(&editDisplayBuffer[1][13], display_value, ' ');
        } else if (menu_stepAutomationIsEffect(target)) {
            menu_formatEffectAutomationValue3(
                scene, target,
                menu_stepAutomationEffectDescriptor(scene, target),
                autos[page].value, &editDisplayBuffer[1][13]);
        } else {
            menu_formatVoiceAutomationValue3(target, descriptor,
                                             autos[page].value,
                                             &editDisplayBuffer[1][13]);
        }
    }
}

/*
 * Write v as `digits` decimal digits, zero-padded (S104 P1, DJ screen).
 */
static void menu_djPutDec(char *dst, uint32_t v, uint8_t digits)
{
    while (digits-- != 0u) {
        dst[digits] = (char)('0' + (v % 10u));
        v /= 10u;
    }
}

/*
 * Paint the DJ screen into editDisplayBuffer (S104 P1).
 *
 * What: row 0 "BPM ddd.dd +n.n%" ("EXT" under external sync; whole BPM
 * right-aligned in 3 cells; the nudge in tenths of a percent, blank at 0),
 * row 1 "POS RRR.B.SS" (seq_getMasterPosition()). Why: the DJ screen
 * replaces the PERF cells while menu_djActive is set; painting through
 * menu_repaintGeneric() means every caller (menu_repaint(), the knob
 * service, the marker retry) shows it and sendDisplayBuffer() sends only the
 * changed characters. Inputs: seq_getTempoCenti(), seq_getTempoNudge(),
 * seq_getExtSync(), the master position. Outputs: both shadow rows; the
 * cursor off. Accessor: menu_repaintGeneric().
 */
static void menu_repaintDjPage(void)
{
    const uint16_t centi = seq_getTempoCenti();
    const uint16_t whole = (uint16_t)(centi / 100u);
    const float n = seq_getTempoNudge();
    const int32_t tenths = (int32_t)(n * 1000.0f + ((n >= 0.0f) ? 0.5f : -0.5f));
    uint16_t rep;
    uint8_t bar;
    uint8_t step;

    memset(editDisplayBuffer[0], ' ', 16u);
    memset(editDisplayBuffer[1], ' ', 16u);
    editDisplayBuffer[0][16] = '\0';
    editDisplayBuffer[1][16] = '\0';
    memcpy(&editDisplayBuffer[0][0], seq_getExtSync() ? "EXT" : "BPM", 3u);
    if (whole >= 100u)
        editDisplayBuffer[0][4] = (char)('0' + whole / 100u);
    if (whole >= 10u)
        editDisplayBuffer[0][5] = (char)('0' + (whole / 10u) % 10u);
    editDisplayBuffer[0][6] = (char)('0' + whole % 10u);
    editDisplayBuffer[0][7] = '.';
    menu_djPutDec(&editDisplayBuffer[0][8], centi % 100u, 2u);
    if (tenths != 0) {
        const uint32_t a = (uint32_t)((tenths < 0) ? -tenths : tenths);

        editDisplayBuffer[0][11] = (tenths < 0) ? '-' : '+';
        editDisplayBuffer[0][12] = (char)('0' + (a / 10u) % 10u);
        editDisplayBuffer[0][13] = '.';
        editDisplayBuffer[0][14] = (char)('0' + a % 10u);
        editDisplayBuffer[0][15] = '%';
    }
    seq_getMasterPosition(&rep, &bar, &step);
    memcpy(&editDisplayBuffer[1][0], "POS", 3u);
    menu_djPutDec(&editDisplayBuffer[1][4], rep, 3u);
    editDisplayBuffer[1][7] = '.';
    editDisplayBuffer[1][8] = (char)('0' + bar % 10u);
    editDisplayBuffer[1][9] = '.';
    menu_djPutDec(&editDisplayBuffer[1][10], step, 2u);
    cur_want_on = 0u;
}

/* -----------------------------------------------------------------------
** menu_repaintGeneric — exact port of original
** ----------------------------------------------------------------------- */
static void menu_repaintGeneric(void)
{
    const uint8_t activeParameter = menuIndex & MASK_PARAMETER;
    const uint8_t activePage      = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    char valueAsText[3];

    /* S104 P1: the DJ screen owns the PERF page's LCD while it is open. */
    if (menu_djActive && menu_activePage == PERFORMANCE_PAGE) {
        menu_repaintDjPage();
        return;
    }
    if (menu_stepAutomationPageActive()) {
        menu_repaintStepAutomation();
        return;
    }

    if (editModeActive) {
        menu_cell_t cell = menu_resolveCell(activePage, activeParameter);
        uint16_t curParmVal;
        uint8_t dtype;

        if (menu_cellIsEmpty(&cell))
            return;
        /* Effect manager cells paint their own full view; PARAM cells fall
         * through to Menu's descriptor renderer below. */
        if (cell.kind == MENU_CELL_EFFECT &&
            menuEffects_paintEditView(&cell.fx)) {
            menu_applyEffectMarkers();
            return;
        }
        if (cell.kind == MENU_CELL_STATIC &&
            cell.static_param == PAR_RUNTIME_CPU_USE) {
            menu_displayCpuUseEdit();
            return;
        }
        if (cell.kind == MENU_CELL_STATIC &&
            cell.static_param == PAR_PAT_STORE_USE) {
            menu_displayPatStoreUseEdit();
            return;
        }
        if (cell.kind == MENU_CELL_STATIC &&
            cell.static_param == PAR_BUS_COMP_GR) {
            menu_displayBusCompGrEdit();
            return;
        }

        curParmVal = menu_cellDisplayValue(&cell);
        dtype = (uint8_t)(menu_cellDtype(&cell) & 0x0f);
        if (dtype == DTYPE_TARGET_SELECTION_LFO &&
            cell.kind == MENU_CELL_INSTRUMENT) {
            curParmVal = menu_lfoTargetDisplayValue(&cell, curParmVal);
        } else if (dtype == DTYPE_TARGET_SELECTION_VELO &&
                   cell.kind == MENU_CELL_INSTRUMENT) {
            curParmVal = menu_velocityTargetDisplayValue(&cell, curParmVal);
        } else if (dtype == DTYPE_VOICE_LFO &&
                   menu_cellIsLfoTargetVoice(&cell)) {
            if (curParmVal < INSTRUMENT_TARGET_VOICE_FIRST)
                curParmVal = INSTRUMENT_TARGET_VOICE_FIRST;
            else if (curParmVal > INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST)
                curParmVal = INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST;
        }

        memset(&editDisplayBuffer[0][0], ' ', 16);
        memset(&editDisplayBuffer[1][0], ' ', 16);

        if (cell.kind == MENU_CELL_STATIC && dtype == DTYPE_AUTOM_TARGET) {
            uint8_t value = (curParmVal > 255u) ? 255u : (uint8_t)curParmVal;
            memcpy(&editDisplayBuffer[0][0], "AutDst", 6);
            numtostru(&editDisplayBuffer[0][7],
                      (uint8_t)(cell.static_param - PAR_P1_DEST + 1u));
            if (modTargets[value].param == PAR_NONE) {
                memcpy(&editDisplayBuffer[1][0], menuText_off, 3);
            } else {
                memcpy(&editDisplayBuffer[0][9], "Voice", 5);
                numtostru(&editDisplayBuffer[0][15], voiceFromModTargValue(value));
                menu_displayModTargetFull(value);
            }
        } else {
            uint8_t value = (curParmVal > 255u) ? 255u : (uint8_t)curParmVal;

            if (cell.kind == MENU_CELL_SCENE_SETTING) {
                menu_copyPaddedField(&editDisplayBuffer[0][0],
                                     "Scene", 8u);
                switch (cell.scene_setting) {
                case MENU_SCENE_SETTING_AUDIO_OUT:
                    menu_copyPaddedField(&editDisplayBuffer[0][8],
                                         "AudioOut", 8u);
                    break;
                case MENU_SCENE_SETTING_FX_SEND_AMOUNT:
                    menu_copyPaddedField(&editDisplayBuffer[0][8],
                                         "FX Send", 8u);
                    break;
                case MENU_SCENE_SETTING_FADER_SETTING:
                    menu_copyPaddedField(&editDisplayBuffer[0][8],
                                         "Fader", 8u);
                    break;
                case MENU_SCENE_SETTING_VOICE_MORPH:
                    menu_copyPaddedField(&editDisplayBuffer[0][8],
                                         "VcMorph", 8u);
                    break;
                default:
                    break;
                }
            } else if (cell.kind == MENU_CELL_INSTRUMENT ||
                       cell.kind == MENU_CELL_KIT_SETTING ||
                       cell.kind == MENU_CELL_EFFECT) {
                /* S089 P2: WFd relabels the transient cells. */
                const char *cat = menuLabel_cat(cell.descriptor->cat_id);
                const char *lng = menuLabel_long(cell.descriptor->long_id);

                if (cell.kind == MENU_CELL_INSTRUMENT)
                    menu_instrumentCellLabels(cell.slot, cell.descriptor,
                                              &cat, &lng);
                /* S091 P6: an Effect row named by the shown variant. */
                if (cell.kind == MENU_CELL_EFFECT)
                    menuEffects_cellLabels(&cell.fx, NULL, &cat, &lng);
                menu_copyPaddedField(&editDisplayBuffer[0][0], cat, 8u);
                menu_copyPaddedField(&editDisplayBuffer[0][8], lng, 8u);
            } else {
                const char *cat = catNames[valueNames[cell.text_id].category];
                const char *lng = longNames[valueNames[cell.text_id].longName];
                uint8_t ci;
                /* S106 P7: a Generator field is named by its type. */
                (void)menu_genCellLabels(&cell, 0, &cat, &lng);
                for (ci = 0u; ci < 8u && cat[ci]; ci++)
                    editDisplayBuffer[0][ci] = cat[ci];
                for (ci = 0u; ci < 8u && lng[ci]; ci++)
                    editDisplayBuffer[0][8u + ci] = lng[ci];
            }

            if (menu_learnName(&cell, &editDisplayBuffer[1][13])) {
                /* Learn target: LRN / FUL. */
            } else if (menu_getMidiStaticName(&cell, value,
                                       &editDisplayBuffer[1][13])) {
                /* S083 MIDI names: off / glb / on / channel / note. */
            } else if (menu_formatSpaceValue3(menu_cellSpaceRole(&cell), value,
                                              &editDisplayBuffer[1][13])) {
                /* S101 P3: the Spc spread (number) and feedback (bipolar). */
            } else switch (dtype) {
            case DTYPE_TARGET_SELECTION_VELO:
            case DTYPE_TARGET_SELECTION_LFO:
                if (cell.kind == MENU_CELL_INSTRUMENT) {
                    menu_displayInstrumentTargetFull(curParmVal);
                    /*
                     * S096 P1 SD3: a Tetrakt velocity group: '*' after the long
                     * name (columns 8-15), as the compact cell's tn*.
                     */
                    if (dtype == DTYPE_TARGET_SELECTION_VELO &&
                        instrumentManager_targetIsVelocityGroup(curParmVal)) {
                        uint8_t c = 15u;

                        while (c > 8u && editDisplayBuffer[1][c] == ' ')
                            c--;
                        editDisplayBuffer[1][(c < 15u) ? c + 1u : 15u] = '*';
                    }
                } else if (curParmVal == INSTRUMENT_PARAM_INVALID)
                    memcpy(&editDisplayBuffer[1][0], menuText_off, 3);
                else
                    menu_displayModTargetFull(value);
                break;
            case DTYPE_MIX_FM:
                /* S085 P1: fm / mix / snc / rng (menu_getMixFmName()). */
                menu_getMixFmName(value, &editDisplayBuffer[1][13]);
                break;
            case DTYPE_ON_OFF:
                /* S088 P0 §2.1 D12: tagged on/off step-edit display.
                 * The local `dtype` is the masked low nibble; read the high
                 * nibble from the cell itself (same rule as va_formatValue3()). */
                if ((uint8_t)(menu_cellDtype(&cell) >> 4) != 0u) {
                    /* S089 P2: the table follows the tag. */
                    const char (*names)[4] = menu_onoffTagNames(
                        (uint8_t)(menu_cellDtype(&cell) >> 4));
                    const uint8_t idx = (value < (uint8_t)names[0][0])
                        ? (uint8_t)value : 0u;
                    memcpy(&editDisplayBuffer[1][13], names[1 + idx], 3);
                } else if (value==1)
                    memcpy(&editDisplayBuffer[1][13], menuText_on, 3);
                else
                    memcpy(&editDisplayBuffer[1][13], menuText_off, 3);
                break;
            case DTYPE_LFO_POLARITY:
                menu_getLfoPolarityName(value, &editDisplayBuffer[1][13]);
                break;
            case DTYPE_0B15:
                if (cell.kind == MENU_CELL_SCENE_SETTING &&
                    cell.scene_setting == MENU_SCENE_SETTING_FADER_SETTING) {
                    menu_sceneSettingFaderName(value,
                                               &editDisplayBuffer[1][13]);
                    break;
                }
                numtostrpu(&editDisplayBuffer[1][13], value, ' ');
                break;
            case DTYPE_MENU: {
                uint8_t menuId = (uint8_t)(menu_cellDtype(&cell) >> 4);
                if (menuId == MENU_WAVEFORM) {
                    /* S087 D: name + s/l/w code from the cell's type/list. */
                    menu_formatWaveCell(&cell, (uint8_t)value,
                                        &editDisplayBuffer[1][0],
                                        &editDisplayBuffer[1][13]);
                    break;
                }
                /* S089 P2: a WFd wav cell: the long fold name on the left, the
                 * 3-character code on the right. */
                if (menu_cellIsFoldWave(&cell)) {
                    const uint8_t t = (value < VOICE_FOLD_COUNT)
                        ? (uint8_t)value : (uint8_t)(VOICE_FOLD_COUNT - 1u);

                    memcpy(&editDisplayBuffer[1][0], foldTypeLongNames[1u + t], 8);
                    memcpy(&editDisplayBuffer[1][13], foldTypeNames[1u + t], 3);
                    break;
                }
                /* S087 P3: a user one-shot transient shows its name on the
                 * left; the sNN code goes on the right as for every menu. */
                if (menuId == MENU_TRANS)
                    menu_formatTransientName((uint8_t)value,
                                             &editDisplayBuffer[1][0]);
                getMenuItemNameForValue(menuId, value, &editDisplayBuffer[1][13]);
                break; }
            case DTYPE_PM63:
                numtostrps(&editDisplayBuffer[1][13], (int8_t)(value - 63));
                break;
            case DTYPE_NOTE_NAME:
                setNoteName(value, &editDisplayBuffer[1][13]);
                break;
            case DTYPE_0b1:
                numtostrpu(&editDisplayBuffer[1][13], (uint8_t)(value+1), ' ');
                break;
            case DTYPE_0B127:
                /* S106 P7 (G13): the type's long and short names. */
                if (menu_genFullValue(&cell, value))
                    break;
                /* S080 E6/F10: overlay/scene-global static-param names. */
                if (menu_getS080StaticName(&cell, value,
                                           &editDisplayBuffer[1][13]))
                    break;
                /* S099 P2: the Effect Depth's Juno-mode names (0..2) */
                if (menu_formatDtype3(menu_cellDtype(&cell), (uint8_t)value,
                                      &editDisplayBuffer[1][13]))
                    break;
                /* Per-track play mode shows its 0..5 name (S078 §4.1). */
                if (cell.kind == MENU_CELL_STATIC &&
                    cell.static_param == PAR_TRACK_PLAY_MODE) {
                    menu_getPlayModeName(value, &editDisplayBuffer[1][13]);
                    break;
                }
                /* Step condition/roll labels (S079). */
                if (cell.kind == MENU_CELL_STATIC &&
                    cell.static_param == PAR_STEP_CONDITION) {
                    menu_getConditionName(value, &editDisplayBuffer[1][13]);
                    break;
                }
                if (cell.kind == MENU_CELL_STATIC &&
                    cell.static_param == PAR_STEP_ROLL) {
                    menu_getRollRateName(value, &editDisplayBuffer[1][13]);
                    break;
                }
                /* fall through */
            default:
            case DTYPE_0B255:
                /* Roll rhythm (step `rtm`, overlay pv</pv>) shows its
                 * N-M/N+M cycle label (S079; S083 follow-up). */
                if (cell.kind == MENU_CELL_STATIC &&
                    menu_paramIsRollRhythm(cell.static_param)) {
                    menu_getRollRhythmName(value, &editDisplayBuffer[1][13]);
                    break;
                }
                /* fall through */
            case DTYPE_1B16:
            case DTYPE_1B128:
            case DTYPE_VOICE_LFO:
                if (menu_cellIsLfoTargetVoice(&cell) &&
                    value == INSTRUMENT_TARGET_VOICE_SCENE) {
                    memcpy(&editDisplayBuffer[1][13], "scn", 3);
                } else if (menu_cellIsLfoTargetVoice(&cell) &&
                           value == INSTRUMENT_TARGET_VOICE_EFFECT) {
                    /* Effect parameter namespace (Session 072 step 9). */
                    memcpy(&editDisplayBuffer[1][13], "fx ", 3);
                } else {
                    numtostrpu(&editDisplayBuffer[1][13], value, ' ');
                }
                break;
            }
        }
        /*
         * Type value text in the full view (S074; Effect page only).
         *
         * What: after generic dtype text, an Effect PARAM row may be
         * relabelled by its format_value3 hook (CrumpBit: `sub` -> `dly`;
         * `rte` -> the Sync division while Sync is on). The raw value remains
         * unchanged. Inputs: the cell and displayed value. Output:
         * editDisplayBuffer[1][13..15] when the hook handles the row.
         * Affiliates: menuEffects_formatParamValue3(), held rendering.
         */
        if (cell.kind == MENU_CELL_EFFECT) {
            const uint8_t effect_value =
                (curParmVal > 255u) ? 255u : (uint8_t)curParmVal;

            (void)menuEffects_formatParamValue3(
                &cell.fx, effect_value, &editDisplayBuffer[1][13]);
        }
        /*
         * S074 bus compressor full-view value text: cmp becomes off/St1/St2
         * and csc becomes off/1..6. cam/ctm retain generic numeric text;
         * valueNames supplies their Scene category and long names.
         */
        if (cell.kind == MENU_CELL_STATIC) {
            const uint8_t bus_value =
                (curParmVal > 255u) ? 255u : (uint8_t)curParmVal;

            (void)menu_busCompValueText(
                cell.static_param, bus_value, &editDisplayBuffer[1][13]);
        }
    } else {
        /*
         * Clear stale text left by custom renderers before overview redraw.
         * The ordinary compact loop repopulates only its active cells.
         */
        memset(editDisplayBuffer[0], ' ', 16u);
        memset(editDisplayBuffer[1], ' ', 16u);
        const uint8_t is2ndPage = menu_isScreenPage(menu_activePage)
            ? 0u : (uint8_t)((activeParameter > 3) ? 4 : 0);
        uint8_t i;

        for (i = 0u; i < 4u; i++) {
            menu_cell_t cell = menu_resolveCell(activePage,
                                                (uint8_t)(i + is2ndPage));
            if (cell.kind == MENU_CELL_STATIC && cell.text_id == TEXT_SKIP) {
                memcpy(&editDisplayBuffer[0][4u * i], menuText_blank, 3);
            } else if (cell.kind == MENU_CELL_SCENE_SETTING) {
                menu_sceneSettingShortName(&cell,
                                           &editDisplayBuffer[0][4u * i]);
            } else if (cell.kind == MENU_CELL_EFFECT) {
                menuEffects_shortName(&cell.fx,
                                      &editDisplayBuffer[0][4u * i]);
            } else if (cell.kind == MENU_CELL_INSTRUMENT ||
                       cell.kind == MENU_CELL_KIT_SETTING) {
                /* S101 P3: the Spc cells' names (instrument cells only). */
                menu_copyPaddedField(&editDisplayBuffer[0][4u * i],
                                     (cell.kind == MENU_CELL_INSTRUMENT)
                                         ? menu_instrumentShortLabel(cell.slot, cell.descriptor)
                                         : menuLabel_short(cell.descriptor->short_id), 3u);
                /* S096 P1 SD2: a bit cell is named on + its layer: onA .. onD. */
                if (cell.kind == MENU_CELL_INSTRUMENT && cell.bit_plus1) {
                    editDisplayBuffer[0][4u * i]      = 'o';
                    editDisplayBuffer[0][4u * i + 1u] = 'n';
                    editDisplayBuffer[0][4u * i + 2u] = (char)('A' + cell.bit_plus1 - 1u);
                }
            } else if (cell.kind == MENU_CELL_STATIC) {
                const char *sh =
                    shortNames[valueNames[cell.text_id].shortName];

                /* S106 P7: a Generator field is named by its type. */
                (void)menu_genCellLabels(&cell, &sh, 0, 0);
                memcpy(&editDisplayBuffer[0][4u * i], sh, 3);
            } else {
                memcpy(&editDisplayBuffer[0][4u * i], menuText_blank, 3);
            }
        }

        upr_three(&editDisplayBuffer[0][(activeParameter % 4) * 4]);
        editDisplayBuffer[0][15] = (char)checkScrollSign(activePage, activeParameter);

        /*
         * Type-painted top row (S074; CrumpBit's data-line overlay).
         *
         * What: on a screen flagged in the type's select_layout->custom_row0,
         * the type replaces columns 0..14 (names and the uppercase cue) with
         * its own row; column 15 keeps the scroll marker written above. Why:
         * the overlay shows bit states instead of names. Inputs: sub-page and
         * editDisplayBuffer[0]. Output: row 0. Affiliates:
         * menuEffects_paintRow0(), menu_applyEffectMarkers().
         */
        if (menu_activePage == EFFECT_PAGE)
            menuEffects_paintRow0(activePage, editDisplayBuffer[0]);

        for (i = 0u; i < 4u; i++) {
            menu_cell_t cell = menu_resolveCell(activePage,
                                                (uint8_t)(i + is2ndPage));
            if (menu_cellIsEmpty(&cell) ||
                (cell.kind == MENU_CELL_STATIC && cell.text_id == TEXT_SKIP)) {
                memcpy(valueAsText, menuText_blank, 3);
            } else if (cell.kind == MENU_CELL_STATIC &&
                       cell.static_param == PAR_RUNTIME_CPU_USE) {
                menu_formatCpuUsePercent3(valueAsText);
            } else if (cell.kind == MENU_CELL_STATIC &&
                       cell.static_param == PAR_PAT_STORE_USE) {
                menu_formatPatStoreUsePercent3(valueAsText);
            } else if (cell.kind == MENU_CELL_STATIC &&
                       cell.static_param == PAR_BUS_COMP_GR) {
                menu_formatBusCompGr3(valueAsText);
            } else {
                menu_formatCellValue3(&cell, valueAsText);
            }
            memcpy(&editDisplayBuffer[1][4*i], valueAsText, 3);
        }
    }

    /* S066/S078 markers are applied only after the ordinary frame is fully
     * formatted, including the active-parameter capitalization above. The
     * STEP pass now also runs without its held-step overlay so stored
     * `len`/`scl`/`shf` automation can mark names on an ordinary SEQ frame. */
    va_applyVoiceMarkers();
    menu_applyEffectMarkers();
    menu_applyPerfMarkers();
    /*
     * S078 P2 §B / P3: the STEP track-cell markers are applied after the
     * ordinary SEQ frame is formatted, mirroring the VOICE pass above. It
     * returns immediately on any page but SEQ_PAGE and (S106 P8) the
     * Generator page; there it reports held values when the overlay is
     * active and stored-data name markers otherwise.
     */
    sa_applyTrackMarkers();
}

/* -----------------------------------------------------------------------
** menu_encoderChangeParameter — exact port of original
** ----------------------------------------------------------------------- */
static void menu_encoderChangeParameter(int8_t inc)
{
    const uint8_t activeParameter = menuIndex & MASK_PARAMETER;
    const uint8_t activePage      = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);

    if (menu_stepAutomationPageActive()) {
        /*
         * Number lock turns the encoder into a bounded page selector. The
         * synthetic Add page is included below the 63 assigned-entry limit.
         */
        if (menu_stepAutoNumberLocked) {
            uint8_t count = pat_stepAutomationCount(
                menu_getViewedPattern(), menu_getActiveVoice(),
                parameter_values[PAR_ACTIVE_STEP]);
            uint8_t max_page = (count < PAT_BLOCK_AUTO_COUNT_MASK)
                ? count
                : (count ? (uint8_t)(count - 1u) : 0u);

            if (inc > 0 && menu_stepAutoPageIndex < max_page)
                menu_stepAutoPageIndex++;
            else if (inc < 0 && menu_stepAutoPageIndex > 0u)
                menu_stepAutoPageIndex--;
        } else if (menu_stepAutoCursor >= 2u) {
            uint8_t field = (uint8_t)(menu_stepAutoCursor - 1u);
            (void)menu_stepAutomationEdit(field, inc);
        }
        return;
    }

    /*
     * S078 P2 §B: STEP held-step track automation overlay owns the encoder.
     *
     * What: a clicked-in turn on an automatable SEQ_PAGE subpage-0 cell
     * (length, scale, shuffle) writes that parameter to every held step
     * instead of committing the retained Pattern value. Why: this must run
     * before the generic commit path and the VOICE overlay check; a
     * non-automatable cell (play mode, MIDI channel, MIDI note) deliberately
     * falls through to the ordinary retained-value commit. Inputs: visible
     * cell position and signed increment. Output: Pattern automation writes
     * or an ordinary commit. Affiliates: menu_seqCellToTrackTarget(),
     * sa_writeAutomationFromKnob().
     */
    if (va_overlayActive && sa_pageActive() &&      /* S106 P8: + Generator */
        activePage == 0u &&
        sa_cellTarget(activeParameter) != INSTRUMENT_PARAM_INVALID) {
        sa_writeAutomationFromKnob(activeParameter, inc);
        return;
    }

    /*
     * Learn target selection by encoder (S083 C5, Q10, C-4). The touch
     * selects the visible cell's MIDI target and does not change its value.
     */
    if (midiLearn_selectingTarget()) {
        uint16_t lrnId;

        if (menu_cellMidiTargetAt(activePage, activeParameter, &lrnId)) {
            midiLearn_selectTarget(lrnId);
            return;
        }
    }

    menu_cell_t cell = menu_resolveCell(activePage, activeParameter);
    uint16_t value;

    /*
     * Held-step VOICE encoder edits are Pattern-only.
     *
     * What: redirects the clicked-in single-parameter adjustment before any
     * LFO/velocity/end-point branch can run. Why: an overlay edit must not
     * mutate normal or Morph images, runtime DSP, Menu mirrors, or Autosave.
     * Inputs: active visible parameter and signed encoder increment. Output:
     * best-effort automation writes plus the ordinary repaint requested by the
     * caller. Affiliate: va_writeAutomationFromKnob().
     */
    if (va_overlayActive && menu_isVoicePage(menu_activePage) &&
        (cell.kind == MENU_CELL_INSTRUMENT ||
         cell.kind == MENU_CELL_SCENE_SETTING)) {
        va_writeAutomationFromKnob(activeParameter, inc);
        return;
    }

    if (menu_cellIsEmpty(&cell))
        return;
    if (cell.kind == MENU_CELL_STATIC &&
        (cell.static_param == PAR_RUNTIME_CPU_USE ||
         cell.static_param == PAR_PAT_STORE_USE ||
         cell.static_param == PAR_BUS_COMP_GR))
        return;

    /* Held SEQ steps write lane locks, never retained menu values (D2). */
    if (cell.kind == MENU_CELL_EFFECT && menuEffects_seqHoldActive()) {
        (void)menuEffects_holdEdit(&cell.fx, inc);
        return;
    }

    /* `typ` changes only through its full view; turning browses candidates. */
    if (cell.kind == MENU_CELL_EFFECT &&
        cell.fx.kind == MENU_FX_CELL_TYPE) {
        menuEffects_typeBrowse(inc);
        return;
    }

    value = menu_cellDisplayValue(&cell);

    if (menu_cellIsLfoTargetVoice(&cell)) {
        (void)menu_lfoTargetEditVoice(&cell, inc);
        return;
    }
    if (menu_cellIsLfoTargetParam(&cell)) {
        (void)menu_lfoTargetEditParam(&cell, inc);
        return;
    }
    if (menu_cellIsVelocityTargetParam(&cell)) {
        (void)menu_velocityTargetEditParam(&cell, inc);
        return;
    }

    /*
     * Roll rhythm is a sparse packed byte, so it scrolls its own list (S079 P2
     * fix 3) instead of the generic value+delta arithmetic.
     */
    if (cell.kind == MENU_CELL_STATIC &&
        menu_paramIsRollRhythm(cell.static_param)) {
        value = menu_rollRhythmStep(value, inc);
        (void)menu_cellCommitValue(&cell, value);
        return;
    }

    /*
     * Apply encoder acceleration in a value-local domain before committing to
     * the owner. Static cells eventually write parameter_values[]; instrument
     * cells write SceneData through Preset so active/morph endpoints and DSP
     * side effects stay paired.
     */
    if ((menu_cellDtype(&cell) & 0x0f) == DTYPE_TARGET_SELECTION_VELO ||
        (menu_cellDtype(&cell) & 0x0f) == DTYPE_TARGET_SELECTION_LFO) {
        if (value == INSTRUMENT_PARAM_INVALID && inc > 0)
            value = 0u;
        else if (value == INSTRUMENT_PARAM_INVALID)
            return;
        else if (inc > 0)
            value = (value < 65535u - (uint16_t)inc)
                ? (uint16_t)(value + (uint16_t)inc) : 65535u;
        else if (inc < 0) {
            uint16_t step = (uint16_t)(-inc);
            value = (value > step) ? (uint16_t)(value - step)
                                   : INSTRUMENT_PARAM_INVALID;
        }
    } else if (inc > 0) {
        uint32_t sum = (uint32_t)value + (uint32_t)inc;
        value = (sum > 65535u) ? 65535u : (uint16_t)sum;
    } else if (inc < 0) {
        uint16_t step = (uint16_t)(-inc);
        value = (value > step) ? (uint16_t)(value - step) : 0u;
    }

    menu_clampCellValue(&cell, &value);
    (void)menu_cellCommitValue(&cell, value);
    /* S083 plan 3.9 C: panel encoder edits are transmitted, never echoed. */
    if (!voiceModeShowMorph && !menu_patternTrackMorphViewActive() &&
        !(menu_activePage == EFFECT_PAGE && menuEffects_showMorph())) {
        uint16_t txId;

        if (menu_cellMidiTargetAt(activePage, activeParameter, &txId))
            midiOut_parameterChanged(txId);
    }
    /*
     * Record an encoder edit (S081 §9.1 F-1b, P1B item 14).
     *
     * What: after the ordinary commit, a recordable encoder edit marks its
     * target in LiveRecord, exactly like a pot edit. Clamped edits count. Why:
     * F-1b was not hooked in P1, so encoder edits were never recorded.
     * Affiliates: menu_liveRecRecordCell(), menu_cellCommitValue().
     */
    menu_liveRecRecordCell(activePage, activeParameter);
}

/* -----------------------------------------------------------------------
** menu_moveToMenuItem — exact port of original (goto checkvalid logic)
** ----------------------------------------------------------------------- */
static void menu_moveToMenuItem(int8_t inc)
{
    int8_t activeParameter = (int8_t)(menuIndex & MASK_PARAMETER);
    int8_t activePage      = (int8_t)(menuIndex >> PAGE_SHIFT);
    uint8_t needLock = 0;
    uint8_t allowedSkips = 3;

    inc = (int8_t)(inc > 0 ? 1 : -1);

    /*
     * S080 A1/E3: cross-sub-page stepping for the two-sub-page static pages.
     *
     * What:  on PERFORMANCE_PAGE and RECORDING_PAGE, stepping past the last
     *        selectable column of a sub-page advances to the first selectable
     *        column of the next populated sub-page; stepping back past the
     *        first column returns to the last column of the previous populated
     *        sub-page. Movement is non-cyclic (it stops at the first/last
     *        populated sub-page).
     * Why:   the S080 A1/E3 layouts put only columns 0..3 (PERF) or 0..3/0
     *        (SHIFT+REC) on each sub-page, so the generic 8-cell path can never
     *        reach cells 4..7 and would otherwise strand the user on sub-page
     *        0. Within a sub-page the normal checkvalid path still runs.
     * Inputs: menu_activePage, activePage, activeParameter, inc.
     * Outputs: menuIndex moved to the adjacent sub-page; the PERF SELECT LED
     *        is re-mapped (A5).
     * Accessors: menu_moveToMenuItem() (encoder navigation).
     * Affiliates: menu_staticFirstPopulatedColumn()/menu_staticLastPopulated-
     *        Column(), menu_setPerfSelectLed().
     */
    /*
     * S080 P2: MENU_MIDI_PAGE joins the cross-sub-page step.
     *
     * What: the scd/qcd/qac sub-page ends after column 2, so the generic path
     * would stop on its empty column 3 and never reach the compressor page
     * that follows. With the step, scrolling past qac lands on cmp and
     * scrolling back from cmp lands on qac. Full 8-column global sub-pages
     * behave as before (the step fires at column 7 / column 0, where the
     * generic path also crossed); the only change is that scrolling no longer
     * wraps from the first to the last global sub-page, where it already
     * stopped on an empty cell. Affiliates: menuPages.h MENU_MIDI_PAGE,
     * MENU_GLOBAL_SCENE_SUBPAGE.
     */
    if (menu_activePage == PERFORMANCE_PAGE ||
        menu_activePage == RECORDING_PAGE ||
        menu_activePage == MENU_MIDI_PAGE) {
        int8_t firstCol = menu_staticFirstPopulatedColumn((uint8_t)activePage);
        int8_t lastCol  = menu_staticLastPopulatedColumn((uint8_t)activePage);

        if (firstCol >= 0) {
            if (inc > 0 && activeParameter >= lastCol) {
                uint8_t sub;

                for (sub = (uint8_t)(activePage + 1);
                     sub < NUM_SUB_PAGES; sub++) {
                    int8_t f = menu_staticFirstPopulatedColumn(sub);

                    if (f >= 0) {
                        menuIndex = (uint8_t)(((uint8_t)sub << PAGE_SHIFT) |
                                              (uint8_t)f);
                        if (menu_activePage == PERFORMANCE_PAGE)
                            menu_syncPerfSelectLed();
                        return;
                    }
                }
                return;   /* no later populated sub-page: stop (non-cyclic) */
            }
            if (inc < 0 && activeParameter <= firstCol) {
                int8_t sub;

                for (sub = (int8_t)(activePage - 1); sub >= 0; sub--) {
                    int8_t l = menu_staticLastPopulatedColumn((uint8_t)sub);

                    if (l >= 0) {
                        menuIndex = (uint8_t)(((uint8_t)sub << PAGE_SHIFT) |
                                              (uint8_t)l);
                        if (menu_activePage == PERFORMANCE_PAGE)
                            menu_syncPerfSelectLed();
                        return;
                    }
                }
                return;
            }
        }
    }

    /*
     * STEP subpage chain (S079 fix 1): sub 1 (vel/note/condition/timing) ->
     * sub 2 (roll/rhythm/fill) -> variable automation list. Scrolling right
     * from the last fixed cell of sub 1 advances to sub 2; from the last fixed
     * cell of sub 2 it enters the automation editor. Scrolling left reverses
     * the chain. The static table's empty cells remain unreachable.
     */
    if (menu_activePage == SEQ_PAGE && activePage == 1 &&
        !menu_stepAutoActive && activeParameter == 3 && inc > 0) {
        menuIndex = (uint8_t)(2u << PAGE_SHIFT);
        return;
    }
    if (menu_activePage == SEQ_PAGE && activePage == 2 &&
        !menu_stepAutoActive && activeParameter == 2 && inc > 0) {
        menu_stepAutoActive = 1u;
        menu_stepAutoPageIndex = 0u;
        menuIndex = (uint8_t)(2u << PAGE_SHIFT);
        return;
    }
    if (menu_activePage == SEQ_PAGE && activePage == 2 &&
        !menu_stepAutoActive && activeParameter == 0 && inc < 0) {
        menuIndex = (uint8_t)((1u << PAGE_SHIFT) | 3u);
        return;
    }

    /*
     * STEP track-settings chain (S106 P4; plan §4.6, Q3).
     *
     * What: scrolling right from the last cell of sub-page 0 (rmp, cell 7)
     * enters the third screen (sub-page 3, cell 0: sus); scrolling left from it
     * returns to rmp. Why: the generic path stops at column 8 and only the MIDI
     * page crosses sub-pages; the S079 chain above is the idiom. Sub-page 3's
     * empty cells stay unreachable (the generic path returns at an empty cell).
     */
    if (menu_activePage == SEQ_PAGE && activePage == 0 &&
        activeParameter == 7 && inc > 0) {
        menuIndex = (uint8_t)(MENU_SEQ_TRACK_SUS_SUBPAGE << PAGE_SHIFT);
        return;
    }
    if (menu_activePage == SEQ_PAGE &&
        activePage == (int8_t)MENU_SEQ_TRACK_SUS_SUBPAGE &&
        activeParameter == 0 && inc < 0) {
        menuIndex = 7u;
        return;
    }

    /*
     * Generator chain (S106 P8; plan §4, Q3).
     *
     * What: scrolling right from the last field (cell 7, nln) enters
     * sub-page 1 (ato), and scrolling left from ato returns to cell 7, when
     * both are shown for the active track's type. Why: SELECT now selects
     * bars as in STEP mode, so the sub-page needs STEP's own route to its
     * third screen (the chain above). Type off shows gen alone, so neither
     * arm fires. Affiliates: menu_genSubPageVisible(), menu_genCellVisible(),
     * menu_genCycleScreens() (the TRACK re-press route).
     */
    if (menu_activePage == GENERATOR_PAGE && activePage == 0 &&
        activeParameter == 7 && inc > 0 && menu_genSubPageVisible(1u)) {
        menuIndex = (uint8_t)(1u << PAGE_SHIFT);
        return;
    }
    if (menu_activePage == GENERATOR_PAGE && activePage == 1 &&
        activeParameter == 0 && inc < 0 &&
        menu_genCellVisible(PAR_GEN_FIELD6)) {
        menuIndex = 7u;
        return;
    }

    if (menu_stepAutomationPageActive()) {
        uint8_t count = pat_stepAutomationCount(
            menu_getViewedPattern(), menu_getActiveVoice(),
            parameter_values[PAR_ACTIVE_STEP]);
        uint8_t page = menu_stepAutoPageIndex;
        uint8_t on_add = (uint8_t)(page >= count);
        uint8_t max_cursor = on_add ? 1u : 4u;

        if (menu_stepAutoNumberLocked) {
            uint8_t max_page = (count < PAT_BLOCK_AUTO_COUNT_MASK)
                ? count
                : (count ? (uint8_t)(count - 1u) : 0u);

            if (inc > 0 && page < max_page)
                menu_stepAutoPageIndex++;
            else if (inc < 0 && page > 0u)
                menu_stepAutoPageIndex--;
            return;
        }

        if (inc > 0) {
            if (menu_stepAutoCursor < max_cursor) {
                menu_stepAutoCursor++;
            } else if (!on_add &&
                       (page + 1u < count ||
                        (page + 1u == count &&
                         count < PAT_BLOCK_AUTO_COUNT_MASK))) {
                menu_stepAutoPageIndex++;
                menu_stepAutoCursor = 0u;
            }
        } else if (menu_stepAutoCursor > 0u) {
            menu_stepAutoCursor--;
        } else if (page > 0u) {
            menu_stepAutoPageIndex--;
            menu_stepAutoCursor = 4u;
        } else {
            menu_stepAutoActive = 0u;
            menu_stepAutoNumberLocked = 0u;
            menuIndex = (uint8_t)((2u << PAGE_SHIFT) | 2u);
        }
        return;
    }

    if (menu_activePage == EFFECT_PAGE) {
        uint8_t sub_page = (uint8_t)activePage;
        uint8_t column = (uint8_t)activeParameter;

        /* Effect navigation crosses screens and SELECT buttons without wrap. */
        if (menuEffects_move(inc, &sub_page, &column)) {
            menuIndex = (uint8_t)((sub_page << PAGE_SHIFT) | column);
            /* S074: a type may own the SELECT row (CrumpBit's data lines). */
            menuEffects_renderSelectLeds(sub_page);
        }
        return;
    }

    if (menu_isVoicePage(menu_activePage)) {
        /*
         * Voice pages navigate real parameters across all populated screens.
         *
         * Inputs: encoder movement in compact-view navigation. Output:
         * activeParameter remains a visible column 0..3, but the remembered
         * sub-page screen changes when the next selectable cell lives on
         * another four-cell screen. Empty cells and INSTRUMENT_MENU_SKIP cells
         * are skipped. Unlike SELECT cycling, encoder navigation does not loop:
         * decrementing stops at the first selectable cell on screen 0, and
         * incrementing stops at the final selectable cell on the final populated
         * screen. On mix, those populated screens include appended Scene-owned
         * settings after the instrument descriptor screens.
         */
        uint8_t subPage = (uint8_t)activePage;
        uint8_t screen;
        int16_t candidate;

        if (subPage >= NUM_SUB_PAGES)
            subPage = 0u;
        screen = menu_voiceSubPageScreen[subPage];
        if (screen >= menu_voiceSubPageScreenCount(subPage) ||
            !menu_voiceSubPageScreenExists(subPage, screen)) {
            screen = 0u;
            menu_voiceSubPageScreen[subPage] = 0u;
        }
        if (activeParameter < 0 ||
            activeParameter >= (int8_t)MENU_COMPACT_SCREEN_CELLS) {
            activeParameter =
                (int8_t)menu_voiceFirstSelectableColumn(subPage, screen);
        }

        candidate = (int16_t)(screen * MENU_COMPACT_SCREEN_CELLS +
                              (uint8_t)activeParameter + inc);
        while (candidate >= 0 &&
               candidate < (int16_t)(menu_voiceSubPageScreenCount(subPage) *
                                      MENU_COMPACT_SCREEN_CELLS)) {
            if (menu_voiceAbsolutePositionSelectable(subPage,
                                                     (uint8_t)candidate)) {
                screen = (uint8_t)(candidate / MENU_COMPACT_SCREEN_CELLS);
                activeParameter =
                    (int8_t)(candidate % MENU_COMPACT_SCREEN_CELLS);
                menu_voiceSubPageScreen[subPage] = screen;
                menuIndex = (uint8_t)((subPage << PAGE_SHIFT) |
                                      (uint8_t)activeParameter);
                return;
            }
            candidate = (int16_t)(candidate + inc);
        }
        return;
    }

checkvalid:
    activeParameter = (int8_t)(activeParameter + inc);

    if (inc > 0) {
        if (activeParameter == 4) {
            needLock = 1;
        } else if (activeParameter == 8) {
            if (menu_activePage == MENU_MIDI_PAGE) {
                needLock = 1;
                activeParameter = 0;
                activePage++;
                if (activePage >= NUM_SUB_PAGES) activePage = 0;
            } else {
                return;
            }
        }
    } else {
        if (activeParameter == 3) {
            needLock = 1;
        } else if (activeParameter == -1) {
            if (menu_activePage == MENU_MIDI_PAGE) {
                needLock = 1;
                activeParameter = 7;
                activePage--;
                if (activePage < 0) activePage = NUM_SUB_PAGES - 1;
            } else {
                return;
            }
        }
    }

    {
        menu_cell_t cell =
            menu_resolveCell((uint8_t)activePage, (uint8_t)activeParameter);
        if (cell.kind == MENU_CELL_STATIC && cell.text_id == TEXT_SKIP) {
        if (allowedSkips--) goto checkvalid;
        else return;
        }
        if (menu_cellIsEmpty(&cell)) return;
    }

    menuIndex = (uint8_t)((activePage << PAGE_SHIFT) | activeParameter);
    (void)needLock; /* lockPotentiometerFetch stubbed */
}

/*
 * Paint a Load/Save type step while storage is busy (S090 P1, item 7).
 *
 * What: when menu_storageBusy is set after a type step, repaint the whole
 * page now: the new type label appears and its names are blank. For a
 * top-level Kit/KitMrp Load the name buffer is blanked first, because that
 * page shows preset_currentName rather than a cache row.
 * Why: the encoder path repaints only when storage is idle
 * (menu_parseEncoder() returns before its repaint while busy), so a type step
 * that started a read, or that was accepted while an older read runs, left
 * the previous type's frame on screen until the read completed. The user must
 * see each step at once. Blank names mean busy (user rule, S090 U18): the
 * other types' names are blank already, because their slot readers check the
 * cache domain and the step clears the cache.
 * S090 P3 (C2-5, Q1): the top-level Save page's Scene/Bank/Pattern name is
 * blanked too while that type's index is not resident, because the Save page
 * also paints preset_currentName (menu_blankLoadSaveNameWhileUnloaded()).
 * Inputs: menu_storageBusy, page, nested mode, menu_saveOptions.what.
 * Outputs: preset_currentName (top-level Kit Load; top-level Save
 * Scene/Bank/Pattern while unloaded) and the LCD frame.
 * Callers: menu_handleLoadSaveMenu() type-row branches (top-level and nested
 * Instrument Load). Affiliates: menu_repaintAll(),
 * menu_libraryIndexLoadComplete() (which fills the name when the read lands).
 */
static void menu_paintTypeStepWhileBusy(void)
{
    if (!menu_storageBusy)
        return;
    if (menu_activePage == LOAD_PAGE &&
        !menu_instrumentLoadActive &&
        (menu_saveOptions.what == SAVE_TYPE_KIT ||
         menu_saveOptions.what == SAVE_TYPE_KIT_MORPH))
        memset(preset_currentName, ' ', 8u);
    menu_blankLoadSaveNameWhileUnloaded();
    menu_repaintAll();
}

/* -----------------------------------------------------------------------
** menu_handleLoadSaveMenu
**
** Handles encoder and OK-button input while the active page is Load or Save.
**
** Inputs: inc is the signed encoder delta; btnClicked is nonzero for the OK
** button edge. Outputs: updates menu_saveOptions/menu_currentPresetNr, starts
** preset save/load requests, edits preset_currentName on the Save page, and
** requests display/name refreshes through menu_requestCurrentLoadSaveSelection.
**
** Phase 2 kit-load affiliate: when the Load page is editing a kit slot, encoder
** movement calls menu_requestCurrentLoadSaveSelection(1), which posts a
** Scene-mask-aware Kit directory request for Kit/NNN Name. KitMrp is adjacent
** to Kit in the promoted type cycle and reuses the same numbered Kit browser
** while dispatching to the Morph Save/Load projection.
** ----------------------------------------------------------------------- */
/*
 * Load/Save OK click bookkeeping (S097 P3).
 *
 * What: menu_parseEncoder() toggles editModeActive for every click before it
 * calls menu_handleLoadSaveMenu(). When this handler then drops the click
 * (command still running, name not read yet, Bank copy held) or the requested
 * Load/Save is refused (the filesystem is busy, for example with a name or
 * index read or a trace flush), menu_loadSaveDropClick() toggles the flag back,
 * so the next OK acts. Before S097 P3 the flag stayed flipped: the OK row sat
 * in "edit mode", where the encoder does nothing (seen as a freeze until a
 * mode change), and the next OK only toggled it back, so a Load or Save took
 * two or three presses. In DEV builds each Load/Save-page click outcome is
 * traced (stage 'k').
 * Inputs: outcome (MENU_LS_CLICK_*). Outputs: editModeActive restored for
 * every outcome except ACCEPTED and EDIT.
 */
/* MENU_LS_CLICK_*: defined with MENU_LS_OK_ATTEMPTS (S099 P2 moved them up
 * for the nested Instrument Save refusal path). */

static void menu_loadSaveTraceClick(uint8_t outcome)
{
#if DEV_MODE_LOGGING
    autosaveTrace_record(AUTOSAVE_TRACE_STAGE_LOADSAVE_CLICK, outcome,
                         (uint32_t)menu_activePage |
                         ((uint32_t)menu_saveOptions.what << 8u) |
                         ((uint32_t)menu_saveOptions.state << 16u) |
                         ((uint32_t)filesystem_status() << 24u));
#else
    (void)outcome;
#endif
}

static void menu_loadSaveDropClick(uint8_t outcome)
{
    editModeActive = (uint8_t)(1u - editModeActive);
    menu_loadSaveTraceClick(outcome);
}

/* Nonzero while the cursor is on a Load/Save OK row that a held press may
 * replay (numbered and test types; not Glo/Samples, not while a command
 * runs). Nested Instrument Load is excluded; nested Instrument Save is
 * included since S099 P2 (its OK posts one request, as the top-level rows'). */
static uint8_t menu_loadSaveOkRowHoldable(void)
{
    return (uint8_t)(
        (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
        menu_saveOptions.state == SAVE_STATE_OK &&
        menu_saveOptions.what < SAVE_TYPE_GLO &&
        (!menu_instrumentLoadActive ||
         (menu_instrumentSaveMode && menu_activePage == SAVE_PAGE)) &&
        !menu_loadSaveCommandActive);
}

/* Hold an OK press the storage-busy input gate would drop. */
static void menu_loadSaveHoldOk(void)
{
    if (!menu_loadSaveOkRowHoldable())
        return;
    menu_loadSaveOkRetry = MENU_LS_OK_ATTEMPTS;
    menu_loadSaveTraceClick(MENU_LS_CLICK_HELD);
}

/*
 * Replay a held OK press once storage and Preset are idle.
 *
 * What: with the cursor still on the OK row, sets edit mode as the click
 * toggle would and runs the ordinary OK path. An accepted request starts the
 * command; another refusal re-holds it with one attempt fewer. Called every
 * main-loop pass from menu_pollPresetStatus() before its early returns.
 */
static void menu_loadSaveRetryOk(void)
{
    uint8_t left;

    if (menu_loadSaveOkRetry == 0u)
        return;
    if (!menu_loadSaveOkRowHoldable()) {
        menu_loadSaveOkRetry = 0u;
        return;
    }
    if (menu_storageBusy || preset_getStatus() != PRESET_IDLE ||
        filesystem_status() == FS_STATUS_BUSY)
        return;
    left = (uint8_t)(menu_loadSaveOkRetry - 1u);
    menu_loadSaveTraceClick(MENU_LS_CLICK_RETRY);
    editModeActive = 1u;
    menu_handleLoadSaveMenu(0, 1u);
    if (menu_loadSaveOkRetry != 0u)
        menu_loadSaveOkRetry = left;
    menu_repaintAll();
}

static void menu_handleLoadSaveMenu(int8_t inc, uint8_t btnClicked)
{
    uint8_t commandAccepted = 0u;

    /* New input replaces a held OK; a refusal below may hold this one. */
    if (inc != 0 || btnClicked)
        menu_loadSaveOkRetry = 0u;

    if (menu_loadSaveCommandActive) {
        if (btnClicked)
            menu_loadSaveDropClick(MENU_LS_CLICK_COMMAND_ACTIVE);
        return;
    }

    if (menu_instrumentLoadActive) {
        if (menu_instrumentSaveMode) {
            /*
             * Encoder handling for nested Instrument Save.
             *
             * Inputs: Save-page encoder delta/click state after the global
             * edit-mode toggle. Output: the top row toggles Normal vs Morph
             * Save projection, name characters wrap through printable ASCII,
             * and OK posts one root Instrument Save. This intentionally
             * bypasses pool browsing because Save exports the selected resident
             * source slot, not a file selected from Instrument/.
             */
            if (btnClicked && editModeActive &&
                menu_saveOptions.state == SAVE_STATE_OK) {
                menu_instrumentSaveRequestSelection();
                return;
            }
            if (editModeActive) {
                if (inc != 0 &&
                    menu_saveOptions.state == SAVE_STATE_EDIT_TYPE) {
                    /*
                     * Toggle the nested Instrument Save projection.
                     *
                     * Inputs: any encoder delta while the top row is in edit
                     * mode. Output: zero selects normal Instrument Save; one
                     * selects InstrumentMrp. The resident source type is not
                     * changed here, so filename extension and overwrite checks
                     * remain tied to SceneData's current slot type.
                     */
                    menu_instrumentLoadMorphMode =
                        (uint8_t)!menu_instrumentLoadMorphMode;
                } else if (inc != 0 &&
                    menu_saveOptions.state >= SAVE_STATE_EDIT_NAME1 &&
                    menu_saveOptions.state <= SAVE_STATE_EDIT_NAME8) {
                    uint8_t ci = (uint8_t)(menu_saveOptions.state -
                                           SAVE_STATE_EDIT_NAME1);
                    char c = (char)(menu_instrumentSaveName[ci] + inc);
                    if (c < 0x20)
                        c = 0x7e;
                    else if (c > 0x7e)
                        c = 0x20;
                    menu_instrumentSaveName[ci] = c;
                    menu_instrumentSaveName[MENU_INSTRUMENT_SAVE_NAME_LEN] =
                        '\0';
                }
            } else {
                if (inc != 0) {
                    /*
                     * Move across only the visible Instrument Save fields.
                     *
                     * Inputs: signed encoder delta while the nested Save page
                     * is in selection mode. Output: the selection cursor can
                     * land on the top projection row, each name character, and
                     * OK/OW, but never on the hidden preset-number row used by
                     * top-level Kit/Scene save.
                     */
                    menu_saveOptions.state =
                        menu_instrumentSaveStepSelectionState(
                            menu_saveOptions.state, inc);
                }
            }
            return;
        }

        /*
         * Encoder handling for nested Instrument Load.
         *
         * Inputs: normal Load-page encoder delta/click state. Outputs: without
         * edit mode, the cursor moves between type and file rows; in edit mode,
         * the encoder steps selectable types without loading, or moves from
         * kit-member display to a concrete sorted pool item and loads that
         * item. The normal Save/Load type bitfield is bypassed because this is
         * a destination-slot submode, not a SAVE_TYPE_*.
         */
        /*
         * `chg` row click (Q17).
         *
         * What: an encoder click on the lower row while it shows `chg` commits the type
         * change (row 000) and leaves the row in edit mode for further browsing.
         * Why: the user asked for "clicked or changed"; the click otherwise only
         * toggles edit mode on this row.
         * Inputs: btnClicked, cursor row, lower-row source.
         * Outputs: menu_instrumentLoadCommitChange().
         * Accessors: menu_parseEncoder() -> menu_handleLoadSaveMenu().
         * Affiliates: A2.5(a).
         */
        if (btnClicked &&
            menu_saveOptions.state == SAVE_STATE_EDIT_PRESET_NR &&
            menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_CHANGE) {
            editModeActive = 1u;
            menu_instrumentLoadCommitChange();
            return;
        }
        if (editModeActive) {
            if (menu_saveOptions.state == SAVE_STATE_EDIT_TYPE) {
                if (inc != 0) {
                    menu_instrumentLoadStepType(inc);
                    /* S090 item 7: show the step at once while busy. */
                    menu_paintTypeStepWhileBusy();
                }
            } else {
                uint16_t cached_count = filesystem_instrumentCount(
                    menu_instrumentLoadType);
                uint16_t count = (cached_count == 0u && menu_storageBusy)
                    ? MENU_INSTRUMENT_PROVISIONAL_COUNT : cached_count;
                if (count > 0u && inc != 0) {
                    int32_t next;
                    /*
                     * `chg` row turns (Q17).
                     *
                     * What: a positive turn commits the type change by loading row 000 of the new
                     * type; a negative turn does nothing; the row stays `chg` until the commit.
                     * Why: the type change must be explicit and permanent, and row 000 is the row
                     * the `chg` label already names.
                     * Inputs: encoder delta while the lower row is in edit mode.
                     * Outputs: one Instrument Load request through menu_instrumentLoadCommitChange().
                     * Accessors: menu_handleLoadSaveMenu() nested Instrument Load branch.
                     * Affiliates: menu_instrumentLoadRequestSelection(), the deferred-selection
                     * retry in menu_pollPresetStatus() (POOL source).
                     */
                    if (menu_instrumentLoadSource ==
                        MENU_INSTRUMENT_SOURCE_CHANGE) {
                        if (inc > 0)
                            menu_instrumentLoadCommitChange();
                        if (!menu_storageBusy)
                            menu_repaintAll();
                        return;
                    }
                    if (menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_KIT ||
                        menu_instrumentLoadShownType != menu_instrumentLoadType) {
                        /*
                         * `kit` is a fixed row above pool 000, never a wrap
                         * sentinel. A negative turn while already on it must
                         * stay there; only a positive turn enters zero-based
                         * pool index 0, rendered as the three-digit `000`.
                         * This prevents the prior count-1 overflow/jump.
                         */
                        next = (inc < 0) ? -1 : 0;
                    } else {
                        next = (int32_t)menu_instrumentLoadShownIndex +
                               (int32_t)inc;
                    }
                    if (next >= (int32_t)count)
                        next = (int32_t)(count - 1u);
                    /*
                     * Clamp at row 000 when the session has no `kit` row (Q18).
                     *
                     * What: after a committed type change the snapshot is gone, so a negative
                     * turn at 000 stays at 000 instead of entering the `kit` restore branch.
                     * Why: restoring a snapshot that does not exist would post a refused request
                     * and leave the row labelled `kit` over a pool Instrument.
                     * Inputs: the computed next row, snapshot availability.
                     * Outputs: next clamped to 0.
                     * Accessors: the lower-row encoder handler.
                     * Affiliates: menu_instrumentLoadKitRowAvailable(), menu_restoreInstrumentLoadTemp().
                     */
                    if (next < 0 && !menu_instrumentLoadKitRowAvailable()) {
                        next = 0;
                    }
                    if (next < 0) {
                        /*
                         * Cross from pool row 000 back to the direct `kit` row,
                         * but make a turn while already on `kit` a no-op.
                         *
                         * Inputs: a negative lower-row turn, the current source
                         * row, and the still-valid one-voice normal-load
                         * snapshot. Output: only the first pool-to-`kit`
                         * crossing commits the snapshot restore; subsequent
                         * decrements while `kit` is already selected alter
                         * neither SceneData nor Preset state. Why: Load-number
                         * turns remain intentionally accepted while an earlier
                         * request drains. Re-running the restore from every
                         * detent of a large decrement would re-apply the voice
                         * on every detent and could leave a stale restore
                         * eligible after the user re-entered Instrument Load.
                         * The existing identity row remains its original
                         * HCNAMES stem, so no name copy or HCNAMES write is
                         * needed. Affiliates: menu_restoreInstrumentLoadTemp(),
                         * preset_restoreInstrumentSnapshot() (S090 P1), and the
                         * `kit` renderer in menu_repaintLoadSavePage().
                         *
                         * Rapid turns can reach this boundary while an older
                         * pool load still owns storage. Pool-to-pool turns
                         * coalesce their final requested row through
                         * menu_deferSelectionRequest, but `kit` is not a pool
                         * row and restores through menu_finishInstrumentApplySession().
                         * Therefore this boundary consumes/cancels that pool
                         * retry before either the idempotent `kit` return or
                         * the first restore request. Without the cancellation,
                         * the completed temporary restore leaves the obsolete
                         * retry armed; the generic idle dispatcher then tries
                         * to service it while the cursor is `kit`, which can
                         * reassert storage-busy state and lock number input.
                         * Input: the pending coalesced pool-selection flag.
                         * Output: no deferred pool request remains once the
                         * user's newest selection is `kit`. No payload,
                         * identity, index, or SRAM allocation is modified.
                         */
                        menu_deferSelectionRequest = 0u;
                        if (menu_instrumentLoadSource ==
                                MENU_INSTRUMENT_SOURCE_KIT &&
                            menu_instrumentLoadShownType ==
                                menu_instrumentLoadType) {
                            /*
                             * Already displaying `kit`: repeat the restore only
                             * when one is still genuinely owed.
                             *
                             * Input: menu_instrumentKitRestorePending, i.e. the
                             * resident slot still holds a previewed pool file
                             * rather than the entry snapshot. Output: a further
                             * decrement re-posts the restore instead of being
                             * discarded. Why: this branch is reached whenever
                             * the cursor is already on `kit`, including the case
                             * where the *crossing* below latched the source row
                             * but its restore could not post (busy filesystem,
                             * or a rejected request). Treating every repeat turn
                             * as a pure no-op is what made a dropped restore
                             * permanent — the display said `kit` while the
                             * parameters stayed on the previewed instrument, and
                             * no amount of further scrolling could recover it.
                             * Turns that arrive with nothing owed remain exactly
                             * as cheap as before: no filesystem or Preset state
                             * is touched. Affiliate: the owed-state declaration.
                             */
                            if (menu_instrumentKitRestorePending)
                                menu_restoreInstrumentLoadTemp();
                            if (!menu_storageBusy)
                                menu_repaintAll();
                            return;
                        }
                        menu_instrumentLoadSource = MENU_INSTRUMENT_SOURCE_KIT;
                        menu_instrumentLoadShownType = menu_instrumentLoadType;
                        menu_instrumentLoadShownIndex = 0u;
                        /*
                         * Attempt the restore for this first crossing. It may
                         * legitimately fail to post while the pool preview the
                         * user just scrolled through still owns the filesystem;
                         * menu_instrumentKitRestorePending stays set in that
                         * case, so both the repeat-turn branch above and the
                         * idle retry in menu_pollPresetStatus() will complete
                         * the work without any further user input.
                         */
                        menu_restoreInstrumentLoadTemp();
                        if (!menu_storageBusy)
                            menu_repaintAll();
                        return;
                    }
                    if (menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_KIT ||
                        menu_instrumentLoadShownType != menu_instrumentLoadType ||
                        (uint16_t)next != menu_instrumentLoadShownIndex) {
                        /* Every typed browser row is a new coordinate. */
                        menu_selectionGeneration++;
                        menu_instrumentLoadSource = MENU_INSTRUMENT_SOURCE_POOL;
                        menu_instrumentLoadShownType = menu_instrumentLoadType;
                        menu_instrumentLoadShownIndex = (uint16_t)next;
                        menu_instrumentLoadIndex[menu_instrumentLoadType] =
                            (uint16_t)next;
                        if (menu_storageBusy) {
                            /* Preserve only the latest desired pool number.
                             * Payload/apply work leaves the typed index in
                             * cache, so publish its selected name immediately.
                             * During the entry/exit HCNAMES window no typed
                             * row exists and the provisional name stays blank.
                             * Preset's active request coordinates remain
                             * untouched until the old operation completes. */
                            /* The pool label is derived by the renderer from
                             * the still-valid typed cache. Do not use the
                             * identity row as temporary UI storage: it is the
                             * sole retained original `kit` name for a later
                             * decrement back above row 000. */
                            menu_deferSelectionRequest = 1u;
                            menu_repaintAll();
                        } else {
                            menu_instrumentLoadRequestSelection();
                        }
                    }
                }
            }
        } else {
            if (inc < 0)
                menu_saveOptions.state = SAVE_STATE_EDIT_TYPE;
            else if (inc > 0)
                menu_saveOptions.state = SAVE_STATE_EDIT_PRESET_NR;
        }
        return;
    }

    /*
     * LSR-03: an all-space Load name is unresolved, not an empty slot.
     *
     * The encoder remains free to move to another coordinate, but OK must not
     * launch a command against a cache domain that has not answered yet. The
     * Save page is intentionally excluded: its editor is seeded from the
     * resident identity, so an empty target remains a valid Save destination.
     */
    if (btnClicked && menu_activePage == LOAD_PAGE &&
        menu_saveOptions.what < SAVE_TYPE_GLO) {
        const char *display_name = preset_currentName;
        uint8_t name_blank = 1u;
        uint8_t i;

        if (menu_saveOptions.what == SAVE_TYPE_KIT ||
            menu_saveOptions.what == SAVE_TYPE_KIT_MORPH) {
            display_name = filesystem_kitSlotName(
                menu_currentPresetNr[menu_saveOptions.what]);
        } else if (menu_saveOptions.what == SAVE_TYPE_SCENE) {
            display_name = filesystem_sceneSlotName(
                menu_currentPresetNr[SAVE_TYPE_SCENE]);
        } else if (menu_saveOptions.what == SAVE_TYPE_BANK) {
            display_name = filesystem_bankSlotName(
                menu_currentPresetNr[SAVE_TYPE_BANK]);
        } else if (menu_saveOptions.what == SAVE_TYPE_PATTERN) {
            display_name = filesystem_patternSlotName(
                menu_currentPresetNr[SAVE_TYPE_PATTERN]);
        }
        for (i = 0u; i < 8u; i++) {
            if (display_name[i] != ' ') {
                name_blank = 0u;
                break;
            }
        }
        if (name_blank) {
            btnClicked = 0u;
            menu_loadSaveDropClick(MENU_LS_CLICK_NAME_BLANK);
            /* The name may still be on its way: hold the press. */
            if (menu_loadSaveOkRowHoldable())
                menu_loadSaveOkRetry = MENU_LS_OK_ATTEMPTS;
        }
    }

    if (btnClicked && menu_bankPageActive() &&
        (menu_bankUiFlags & MENU_BANK_COPY_HELD)) {
        btnClicked = 0u;
        menu_loadSaveDropClick(MENU_LS_CLICK_COPY_HELD);
    }
    if (btnClicked) {
        if ((editModeActive && menu_saveOptions.state == SAVE_STATE_OK) ||
            (menu_saveOptions.what >= SAVE_TYPE_GLO && menu_saveOptions.state > SAVE_STATE_EDIT_TYPE)) {

            if (menu_activePage == SAVE_PAGE) {
                switch (menu_saveOptions.what) {
                case SAVE_TYPE_FILE:
                    if (preset_saveTestFile(menu_currentTestName()))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_DIR:
                    if (preset_saveTestDir(menu_currentTestName()))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_SIMPLE_DIR:
                    if (preset_saveTestSimpleDir(menu_currentTestName()))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_KIT:
                    if (preset_saveDrumset(
                            menu_currentPresetNr[SAVE_TYPE_KIT], 0u,
                            menu_loadSaveSourceScene))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_KIT_MORPH:
                    if (preset_saveDrumset(
                            menu_currentPresetNr[SAVE_TYPE_KIT_MORPH], 1u,
                            menu_loadSaveSourceScene))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_SCENE:
                    if (preset_saveScene(
                            menu_currentPresetNr[SAVE_TYPE_SCENE],
                            menu_loadSaveSourceScene))
                        commandAccepted = 1u;
                    break;
                /*
                 * Bank OK: compute the outcome masks and post the operation
                 * (S082 P0 §4.2, B2.10).
                 */
                case SAVE_TYPE_BANK: {
                    uint16_t act, empty;
                    /*
                     * OK disposes a running slot preview (Bank slot scroll).
                     *
                     * What: the Save-page preview only feeds the COPY-held
                     * slot view and no longer locks input, so OK can arrive
                     * while it runs. The scan is cancelled without a restart
                     * and this press is consumed; the next OK finds the card
                     * free. Why: posting now would be refused by the busy
                     * facade, and a restarted preview would refuse it again.
                     */
                    if (filesystem_scanBankScenesRunning()) {
                        filesystem_cancelScanBankScenes();
                        menu_deferSelectionRequest = 0u;
                        break;
                    }
                    menu_bankOperationMasks(&act, &empty);
                    if (menu_bankMergeOn() && act == 0u)
                        break;
                    autosaveTrace_record(
                        AUTOSAVE_TRACE_STAGE_SAVE_LIFECYCLE,
                        (AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_REQUEST <<
                         AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_SHIFT) |
                        AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_BANK,
                        (uint32_t)menu_currentPresetNr[SAVE_TYPE_BANK] <<
                        AUTOSAVE_TRACE_SAVE_LIFECYCLE_SLOT_SHIFT);
                    if (preset_saveBank(
                            menu_currentPresetNr[SAVE_TYPE_BANK],
                            act, empty))
                        commandAccepted = 1u;
                    break; }
                case SAVE_TYPE_PATTERN:
                    /* Pattern Save exports the active resident Scene's v4
                     * region into the selected numbered Pattern slot. */
                    if (preset_savePattern(
                            menu_currentPresetNr[SAVE_TYPE_PATTERN]))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_GLO:     commandAccepted = preset_saveGlobals(); break;
                default: break;
                }
            } else {
                switch (menu_saveOptions.what) {
                case SAVE_TYPE_FILE:
                    if (preset_loadTestFile(menu_currentTestName()))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_DIR:
                    if (preset_loadTestDir(menu_currentTestName()))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_SCENE:
                    /*
                     * S098 P2: the Scene Load goes through the background
                     * request. While the transport runs and a destination
                     * is played, playback first moves onto Scene 17 (as a
                     * Bank Load does); otherwise it is posted at once as
                     * before. A refusal (Preset or a load busy, slot
                     * missing) is held and replayed like any refused OK.
                     */
                    if (preset_requestBackgroundSceneLoad(
                            menu_currentPresetNr[SAVE_TYPE_SCENE],
                            menu_kitLoadSceneMask, PRESET_BG_KIND_SCENE)) {
                        commandAccepted = 1u;
                    }
                    break;
                /*
                 * Bank Load OK needs a valid preview of an existing slot
                 * (S082 B2.10, S082 P1 §4.1).
                 *
                 * What: a missing slot (shown `Empty`) is refused here, as it is
                 * in preset_requestBackgroundBankLoad(); its preview is valid
                 * with empty masks, so without this check OK would request a
                 * Replace that the filesystem refuses only after Scene 17 work.
                 */
                case SAVE_TYPE_BANK: {
                    uint16_t bslot = menu_currentPresetNr[SAVE_TYPE_BANK];
                    if (menu_bankLoadPreviewValid &&
                        menu_bankLoadPreviewSlot == bslot &&
                        filesystem_bankSlotExists(bslot)) {
                        uint16_t act, empty;
                        menu_bankOperationMasks(&act, &empty);
                        if (menu_bankMergeOn() && act == 0u)
                            break;
                        /*
                         * S082 C7: the Menu Bank Load goes through the
                         * background request so a running transport switches
                         * seamlessly to Scene 17 when a played Scene is
                         * replaced. Its phase 4 posts the ordinary two-mask
                         * Bank Load that this case used to call directly.
                         */
                        if (preset_requestBackgroundBankLoad(
                                bslot, act, empty,
                                (uint8_t)(PRESET_BANK_ORIGIN_MENU |
                                    (menu_bankMergeOn()
                                        ? PRESET_BANK_REQUEST_MERGE : 0u))))
                            commandAccepted = 1u;
                    }
                    break; }
                case SAVE_TYPE_PATTERN:
                    /* S098 P2: as the Scene Load above (Scene 17 when a
                     * played Pattern is replaced while running). */
                    if (preset_requestBackgroundSceneLoad(
                            menu_currentPresetNr[SAVE_TYPE_PATTERN],
                            menu_kitLoadSceneMask, PRESET_BG_KIND_PATTERN))
                        commandAccepted = 1u;
                    break;
                case SAVE_TYPE_GLO:
                    commandAccepted = preset_loadGlobals();
                    break;
                case SAVE_TYPE_SAMPLES:
                    menu_beginLoadSaveCommand();
                    menu_loadSamplesModal();
                    commandAccepted = 2u;   /* modal ran; not a refusal */
                    break;
                default: break;
                }
            }
            if (commandAccepted == 1u) {
                /* Freeze this committed coordinate against older callbacks. */
                menu_selectionGeneration++;
                menu_selectionGenerationSnapshot = menu_selectionGeneration;
                menu_beginLoadSaveCommand();
                menu_loadSaveTraceClick(MENU_LS_CLICK_ACCEPTED);
            } else if (commandAccepted == 0u) {
                menu_loadSaveDropClick(MENU_LS_CLICK_REFUSED);
                if (menu_loadSaveOkRowHoldable())
                    menu_loadSaveOkRetry = MENU_LS_OK_ATTEMPTS;
            }
        } else {
            menu_loadSaveTraceClick(MENU_LS_CLICK_EDIT);
        }
    }

    if (editModeActive) {
        switch (menu_saveOptions.state) {
        case SAVE_STATE_EDIT_TYPE:
            if (inc != 0) {
                uint8_t previous_type = menu_saveOptions.what;
                menu_saveOptions.what =
                    menu_nextRestoredLoadSaveType(menu_saveOptions.what, inc);
                if (menu_saveOptions.what != previous_type) {
                    menu_selectionGeneration++;
                    /*
                     * Dispose the index read for the type just left
                     * (S090 item 7): it stops at its next safe phase and its
                     * completion retires it quietly; only the type the user
                     * settles on is read. Affiliates:
                     * filesystem_cancelBrowseRead(),
                     * menu_libraryIndexLoadComplete().
                     */
                    filesystem_cancelBrowseRead();
                }
                /*
                 * A top-level type change is a name-session boundary only when
                 * it leaves Kit/KitMrp. The new type is installed first so an
                 * asynchronous exit flush can continue directly into its
                 * browser. Kit <-> KitMrp retains the seven-name scratch.
                 */
                if (menu_saveOptions.what != previous_type &&
                    menu_saveOptions.what != SAVE_TYPE_KIT &&
                    menu_saveOptions.what != SAVE_TYPE_KIT_MORPH &&
                    menu_endResidentNameScratchSession()) {
                    menu_resetLoadSaveSceneSelection();
                    menu_refreshLoadSceneLeds();
                    /* S090 item 7: the flush owns storage; show the step. */
                    menu_paintTypeStepWhileBusy();
                    break;
                }
                /*
                 * End a Scene name session before any later Kit-family payload
                 * can overwrite the operation-scoped identity block.
                 *
                 * What: flush a nonzero accumulated Scene dirty mask when the
                 * type row leaves SAVE_TYPE_SCENE, mirroring the Kit-family
                 * boundary condition above. The new type is installed first so
                 * an asynchronous flush completion continues directly into
                 * that type's browser.
                 * Why: filesystem publishes each committed Scene's embedded Kit
                 * name and six Instrument names into the single nine-row
                 * identity block, and the deferred exit writer later serializes
                 * that block into every Scene bit in
                 * menu_residentNameDirtySceneMask. A subsequent normal Kit Load
                 * overwrites the same block, so carrying Scene bits past this
                 * boundary (reachable via Scene -> KitMrp -> Kit) could publish
                 * the later Kit's identity for the Scene-loaded destinations.
                 * Inputs: previous_type captured before the type advance, the
                 * newly installed menu_saveOptions.what, and the accumulated
                 * mask.
                 * Outputs: at most one HCNAMES rewrite through
                 * filesystem_requestUpdateResidentKitNames(); on success
                 * menu_residentNameScratchFlushComplete() clears the mask and
                 * the completion resumes the new type's browser.
                 * Affiliates: menu_endResidentNameScratchSession(),
                 * menu_residentNameScratchFlushComplete(), and the equivalent
                 * Kit-family boundary condition directly above.
                 */
                if (previous_type == SAVE_TYPE_SCENE &&
                    menu_saveOptions.what != previous_type &&
                    menu_residentNameDirtySceneMask != 0u &&
                    menu_endResidentNameScratchSession()) {
                    menu_resetLoadSaveSceneSelection();
                    menu_refreshLoadSceneLeds();
                    /* S090 item 7: the flush owns storage; show the step. */
                    menu_paintTypeStepWhileBusy();
                    break;
                }
                if (menu_saveOptions.what != previous_type)
                    filesystem_clearNameCache();
            }
            if (menu_saveOptions.what == SAVE_TYPE_BANK)
                menu_currentPresetNr[SAVE_TYPE_BANK] = bank_restoreBankSlot();
            menu_resetLoadSaveSceneSelection();
            menu_requestCurrentLoadSaveSelection(0);
            menu_refreshLoadSceneLeds();
            /* S090 item 7: show the step at once while busy. */
            menu_paintTypeStepWhileBusy();
            break;
        case SAVE_STATE_EDIT_PRESET_NR: {
            if (menu_saveOptions.what == SAVE_TYPE_FILE ||
                menu_saveOptions.what == SAVE_TYPE_DIR ||
                menu_saveOptions.what == SAVE_TYPE_SIMPLE_DIR) {
                uint8_t count = menu_testObjectCount(menu_saveOptions.what);
                int16_t maxPreset = (count == 0u) ? 0 : (int16_t)(count - 1u);
                int16_t newPreset =
                    (int16_t)menu_currentPresetNr[menu_saveOptions.what] +
                    (int16_t)inc;

                /*
                 * File/Dir Load browser index.
                 *
                 * The exact names live in filesystem's scan cache. This
                 * saturating index is the only state Menu owns, so scrolling
                 * cannot synthesize paths or fallback names that asyncfatfs
                 * has not actually reported.
                 */
                if (menu_activePage == SAVE_PAGE) {
                    menu_saveOptions.state = SAVE_STATE_EDIT_NAME1;
                    break;
                }
                if (newPreset < 0)
                    newPreset = 0;
                else if (newPreset > maxPreset)
                    newPreset = maxPreset;
                menu_currentPresetNr[menu_saveOptions.what] =
                    (uint16_t)newPreset;
                if (inc != 0)
                    menu_selectionGeneration++;
                break;
            }
            /* Settings and Samples are unnumbered Load/Save choices. Keeping
             * this guard beside the kit-backed menu_currentPresetNr[] access
             * prevents their enum values from being treated as numbered preset
             * coordinates. Kit and KitMrp are the only entries below
             * SAVE_TYPE_GLO. */
            if (menu_saveOptions.what >= SAVE_TYPE_GLO) {
                menu_saveOptions.state = SAVE_STATE_EDIT_TYPE;
                break;
            }
            /* Saturating add - original `kit > 0` and `kit <= 125` checks
            ** assumed |inc|=1 and underflow/overflow on uint8_t wrap. Kit
            ** slots are now uint16_t because the directory layout exposes
            ** 000..999 folders, with 000 real, while the guard keeps non-kit
            ** menu entries away from the numbered-slot path. */
            int16_t maxPreset = (menu_saveOptions.what < SAVE_TYPE_GLO) ? 999 : 125;
            int16_t newPreset = (int16_t)menu_currentPresetNr[menu_saveOptions.what] + (int16_t)inc;
            if (newPreset < 0)        newPreset = 0;
            else if (newPreset > maxPreset) newPreset = maxPreset;
            menu_currentPresetNr[menu_saveOptions.what] = (uint16_t)newPreset;
            if (inc != 0) {
                menu_selectionGeneration++;
                if (menu_activePage == LOAD_PAGE) {
                    /* Kit load reads the name in its own phase 2 -
                    ** don't post a separate name load that would
                    ** block the kit load (filesystem is single-operation). */
                    menu_requestCurrentLoadSaveSelection(1);
                } else {
                    /* Save page - just load the name for display */
                    menu_requestCurrentLoadSaveSelection(0);
                }
            }
            break; }
        default:
            if (inc != 0 && menu_saveOptions.state >= SAVE_STATE_EDIT_NAME1 &&
                menu_saveOptions.state <= SAVE_STATE_EDIT_NAME8) {
                uint8_t ci = (uint8_t)(menu_saveOptions.state -
                                       SAVE_STATE_EDIT_NAME1);
                if (menu_saveOptions.what == SAVE_TYPE_FILE ||
                    menu_saveOptions.what == SAVE_TYPE_DIR ||
                    menu_saveOptions.what == SAVE_TYPE_SIMPLE_DIR) {
                    /*
                     * Temporary File/Dir save-name editor.
                     *
                     * The first eight characters are editable on the LCD. The
                     * buffer itself is long-name sized so future UI work can
                     * add horizontal scrolling without touching filesystem or
                     * asyncfatfs again.
                     */
                    char c = (char)(menu_testEditName[ci] + inc);
                    if (c < 0x20)
                        c = 0x7e;
                    else if (c > 0x7e)
                        c = 0x20;
                    menu_testEditName[ci] = c;
                    menu_testEditName[FS_TEST_NAME_MAX] = '\0';
                } else {
                    preset_currentName[ci] =
                        (char)(preset_currentName[ci] + inc);
                }
            }
            break;
        }
    } else {
        if (inc < 0) {
            if (menu_saveOptions.state != SAVE_STATE_EDIT_TYPE) {
                menu_saveOptions.state--;
                if (menu_activePage == LOAD_PAGE && menu_saveOptions.state >= SAVE_STATE_EDIT_NAME1)
                    menu_saveOptions.state = SAVE_STATE_EDIT_PRESET_NR;
            }
        } else if (inc > 0) {
            if (menu_saveOptions.state < SAVE_STATE_OK) {
                uint8_t previous_state = menu_saveOptions.state;
                menu_saveOptions.state++;
                if (menu_activePage == SAVE_PAGE &&
                    (menu_saveOptions.what == SAVE_TYPE_KIT ||
                     menu_saveOptions.what == SAVE_TYPE_KIT_MORPH ||
                     menu_saveOptions.what == SAVE_TYPE_SCENE ||
                     menu_saveOptions.what == SAVE_TYPE_BANK ||
                     menu_saveOptions.what == SAVE_TYPE_PATTERN) &&
                    previous_state == SAVE_STATE_EDIT_PRESET_NR &&
                    menu_saveOptions.state == SAVE_STATE_EDIT_NAME1) {
                    /*
                     * Seed Save name editing from resident identity, not from
                     * the selected library slot.
                     *
                     * Inputs: the user has just moved from slot number editing
                     * to character 1 on the Save page. Output: Scene and Bank
                     * copy their retained identities; Kit/KitMrp copies the
                     * already-retained Kit scratch row, loading `.hcindex` only
                     * if another browser replaced it. This matters for empty
                     * target slots: the
                     * browser row may display `Empty`, but the editor must
                     * begin with the currently loaded object name.
                     */
                    if (menu_saveOptions.what == SAVE_TYPE_BANK) {
                        memcpy(preset_currentName, bank_displayName(), 8u);
                    } else if (menu_saveOptions.what == SAVE_TYPE_SCENE) {
                        memcpy(preset_currentName,
                               filesystem_identityName(
                                   FS_IDENTITY_SCENE_ROW),
                               8u);
                    } else if (menu_saveOptions.what == SAVE_TYPE_PATTERN) {
                        memcpy(preset_currentName,
                               filesystem_residentPatternName(
                                   menu_loadSaveSourceScene),
                               8u);
                    } else {
                        /*
                         * The selected source Scene may have changed since
                         * Save-page entry. Ensure that Scene's seven-row entry
                         * scratch is active, then copy its retained Kit row.
                         * This performs no HCNAMES traversal when the Scene is
                         * unchanged.
                         */
                        menu_requestKitEntryNames();
                    }
                }
                if (menu_activePage == LOAD_PAGE) {
                    if (menu_saveOptions.state >= SAVE_STATE_EDIT_NAME1)
                        menu_saveOptions.state = SAVE_STATE_OK;
                    if (menu_saveOptions.state == SAVE_STATE_OK &&
                        menu_saveOptions.what < SAVE_TYPE_GLO &&
                        menu_saveOptions.what != SAVE_TYPE_SCENE &&
                        menu_saveOptions.what != SAVE_TYPE_BANK &&
                        menu_saveOptions.what != SAVE_TYPE_PATTERN &&
                        menu_saveOptions.what != SAVE_TYPE_FILE &&
                        menu_saveOptions.what != SAVE_TYPE_DIR)
                        menu_saveOptions.state = SAVE_STATE_EDIT_PRESET_NR;
                }
            }
        }
    }
}

/* -----------------------------------------------------------------------
** menu_parseEncoder — exact port of original
** ----------------------------------------------------------------------- */
void menu_parseEncoder(int8_t inc, uint8_t button)
{
    uint8_t btnClicked = 0;
    uint8_t oldPage = menu_activePage;
    uint8_t oldIndex = menuIndex;
    /* S090 P3 (C2-3): set when allow_browse_nav admitted this event while
     * storage is busy, so the tail paints it. */
    uint8_t browse_nav_admitted = 0u;

    /*
     * S104 P1: the encoder is inert on the DJ screen (its PERF cells are
     * hidden). The button state is still tracked so no stale click is seen
     * after the screen closes.
     */
    if (menu_djActive && menu_activePage == PERFORMANCE_PAGE) {
        lastEncoderButton = button;
        return;
    }

    /* S082 P3: an unlocked background Bank load blocks only Load/Save; other
     * pages take the encoder (menu_backgroundLoadReleasesPanel()). */
    if ((menu_storageBusy || preset_getStatus() != PRESET_IDLE) &&
        !menu_backgroundLoadReleasesPanel()) {
        /*
         * S090 P3 (C2-2): Kit/KitMrp Load and nested Instrument Load number
         * turns wait for the names. While a Menu index read runs
         * (filesystem_browseReadRunning()) the names are not resident, and a
         * turn on these rows would load a slot the user cannot see (user,
         * SD_CARD_TEST_3 defect 2). Turns during a payload load stay admitted,
         * so load-on-scroll is unchanged once names exist.
         */
        uint8_t allow_load_number_scroll = (uint8_t)(
            inc != 0 &&
            button == lastEncoderButton &&
            menu_activePage == LOAD_PAGE &&
            editModeActive &&
            menu_saveOptions.state == SAVE_STATE_EDIT_PRESET_NR &&
            !filesystem_browseReadRunning() &&
            ((menu_instrumentLoadActive && !menu_instrumentSaveMode) ||
             (!menu_instrumentLoadActive &&
              (menu_saveOptions.what == SAVE_TYPE_KIT ||
               menu_saveOptions.what == SAVE_TYPE_KIT_MORPH))));
        /*
         * Type steps never wait for a list (S090 P1, item 7; user U17).
         *
         * What: a plain turn of the type row in edit mode, on the Load or Save
         * page (top level) or the nested Instrument Load type row, is admitted
         * while the only storage work is a Menu `.hcindex` read.
         * Why: each read takes 2.4-3 s while playing, and the gate refused
         * every step until it finished, so reaching a type three steps away
         * cost three reads. The step installs the new type at once; the type
         * handlers cancel the running read and their refused requests leave
         * one deferred retry for the type the user settles on.
         * Guards (all must hold):
         * - filesystem_browseReadRunning(): the facade runs a Menu index read
         *   (Instrument or numbered library), which is cancellable and whose
         *   completion handlers retire a stale result. Writes, `.hcnames`
         *   reads, payload loads, previews and rebuilds keep the full lock;
         * - Preset idle, no Instrument apply and no Load/Save command: nothing
         *   else owns the coordinates this step changes;
         * - copy/clear does not own the encoder;
         * - nested Instrument Save is excluded: its type row only toggles
         *   Morph and never needs a read.
         * Pots (menu_handleLoadSaveKnobDelta()) keep their lock (S090 P1, kept
         * in S104 P1 although pot 1 now steps types only).
         * Affiliates: menu_handleLoadSaveMenu() type branches,
         * menu_paintTypeStepWhileBusy(), filesystem_cancelBrowseRead(),
         * menu_instrumentIndexLoadComplete(), menu_libraryIndexLoadComplete().
         */
        uint8_t allow_type_step = (uint8_t)(
            inc != 0 &&
            button == lastEncoderButton &&
            (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
            editModeActive &&
            menu_saveOptions.state == SAVE_STATE_EDIT_TYPE &&
            !(menu_instrumentLoadActive && menu_instrumentSaveMode) &&
            !menu_loadSaveCommandActive &&
            !menu_instrumentApplyActive &&
            preset_getStatus() == PRESET_IDLE &&
            !copyClear_ownsEncoder() &&
            filesystem_browseReadRunning());
        /*
         * Navigation and slot choice never wait for a list (S090 P3, C2-1;
         * user, SD_CARD_TEST_3 defect 2).
         *
         * What: while a Menu index read runs, under the same context guards
         * as allow_type_step, admits:
         * - a click on the type or number row (edit mode toggles only);
         * - a cursor move between the type and number rows (edit mode off);
         * - a slot-number turn on top-level Scene, Bank or Pattern, on either
         *   page (no scroll on these loads anything).
         * Why: after a type step the user could only keep stepping types; a
         * click, a move to the number and a number change were all refused
         * for the 2.4-3 s of the read. Rows where a scroll loads or commits
         * (Kit/KitMrp, nested Instrument Load, its `chg` row) admit the click
         * and the move but not the turn: their numbers wait for the names
         * (C2-2 above). Save:Kit/KitMrp turns also wait: their selection path
         * runs the Kit name session or preset_loadName(), neither of which may
         * run against a read. A click on the nested `chg` number row commits
         * a type change, so it waits too.
         * Still refused: OK/execute clicks (the state is limited to the type
         * and number rows), name rows, File/Dir/Settings/Samples (they have
         * no index read), and pots (P1 decision).
         * Inputs: button/inc, edit mode, state, type, nested source, page.
         * Outputs: admission; browse_nav_admitted for the tail repaint.
         * Affiliates: menu_handleLoadSaveMenu() (state moves, number branch),
         * menu_requestCurrentLoadSaveSelection() (refuses a non-resident
         * index without touching state), menu_libraryIndexLoadComplete()
         * (C1-1, C1-2, C2-4).
         */
        uint8_t allow_browse_nav = 0u;
        if ((menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
            !(menu_instrumentLoadActive && menu_instrumentSaveMode) &&
            !menu_loadSaveCommandActive &&
            !menu_instrumentApplyActive &&
            preset_getStatus() == PRESET_IDLE &&
            !copyClear_ownsEncoder() &&
            filesystem_browseReadRunning()) {
            fs_library_index_kind_t kind;
            uint8_t state = menu_saveOptions.state;
            uint8_t what = menu_saveOptions.what;
            /* Rows backed by an index read: nested Instrument Load, Kit,
             * KitMrp, Scene, Bank, Pattern. */
            uint8_t indexed_row = (uint8_t)(
                menu_instrumentLoadActive ||
                what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH ||
                menu_loadSaveSlotIndexKind(what, &kind));

            if (button != lastEncoderButton) {
                allow_browse_nav = (uint8_t)(
                    indexed_row &&
                    (state == SAVE_STATE_EDIT_TYPE ||
                     state == SAVE_STATE_EDIT_PRESET_NR) &&
                    !(menu_instrumentLoadActive &&
                      state == SAVE_STATE_EDIT_PRESET_NR &&
                      menu_instrumentLoadSource ==
                          MENU_INSTRUMENT_SOURCE_CHANGE));
                /* A click and a turn can arrive in one event; admit only the
                 * click, so a turn on a waiting row (Kit Load, nested
                 * Instrument) cannot ride along. */
                if (allow_browse_nav)
                    inc = 0;
            } else if (inc != 0 && !editModeActive) {
                allow_browse_nav = (uint8_t)(
                    indexed_row &&
                    ((state == SAVE_STATE_EDIT_TYPE && inc > 0) ||
                     (state == SAVE_STATE_EDIT_PRESET_NR && inc < 0)));
            } else if (inc != 0 && editModeActive &&
                       state == SAVE_STATE_EDIT_PRESET_NR &&
                       !menu_instrumentLoadActive) {
                allow_browse_nav = menu_loadSaveSlotIndexKind(what, &kind);
            }
        }
        browse_nav_admitted = allow_browse_nav;

        /*
         * Storage exclusivity blocks every control except Load-number turns
         * and, since S090, type steps and P3 browse navigation over an index
         * read (above).
         *
         * Kit and nested Instrument payloads can take long enough that a hard
         * encoder lock makes sparse libraries painful to browse. A plain turn
         * on the already-selected number field may therefore update only the
         * Menu-owned desired number while the immutable older request drains.
         * Clicks, Scene/voice changes, Save editing, and all non-Load pages
         * remain blocked. The handler leaves one existing defer flag. The
         * resident typed/Kit index normally stays active, so the latest number
         * and name repaint immediately; only entry/exit waits for shared-cache
         * restoration.
         */
        if (!allow_load_number_scroll && !allow_type_step &&
            !allow_browse_nav) {
            /* An OK press is held and replayed when storage is idle
             * (S097 P3 §11); a turn drops a held one. */
            if (button && button != lastEncoderButton)
                menu_loadSaveHoldOk();
            else if (inc != 0)
                menu_loadSaveOkRetry = 0u;
            lastEncoderButton = button;
            return;
        }
    }

    /* S081 H-2a (Q13): silent refusal of STEP edits of A while T != A.
     * S082 P3 D45: also while the viewed Scene is still being loaded. */
    if ((liveRec_activePatternLocked() || menu_viewedSceneLoadPending()) &&
        menu_activePage == SEQ_PAGE) {
        lastEncoderButton = button;
        return;
    }
    if (button != lastEncoderButton) {
        btnClicked = button;
        lastEncoderButton = button;
    } else if (inc == 0) {
        return; /* nothing changed */
    }

    screensaver_touch();

    /*
     * S075: while the copy/clear button is held, copy/clear owns the encoder.
     * A turn changes the menu selection when a menu is shown; clicks are
     * ignored (user, B18); no parameter value or edit mode changes.
     * Affiliates: copyClear_ownsEncoder(), copyClear_encoderTurned().
     */
    if (copyClear_ownsEncoder()) {
        if (!btnClicked && inc != 0)
            copyClear_encoderTurned(inc);
        return;
    }

    /*
     * STEP automation owns encoder clicks while its custom page is active.
     * Inputs: cursor item 0 toggles number lock, item 1 executes
     * DELETE/CLEAR/ADD, and items 2..4 enter or leave the corresponding detail
     * view. Output: only the selected action mutates PatternData; ordinary
     * menu edit mode is not used for the number/action items. Affiliates:
     * menu_stepAutomationExecuteItem0() and menu_stepAutomationEdit().
     */
    if (btnClicked && menu_stepAutomationPageActive()) {
        if (menu_stepAutoCursor == 0u) {
            menu_stepAutoNumberLocked =
                (uint8_t)(!menu_stepAutoNumberLocked);
        } else if (menu_stepAutoCursor == 1u) {
            if (!editModeActive) {
                (void)menu_stepAutomationExecuteItem0();
                menu_endlessPotMappingChanged();
            }
        } else {
            editModeActive = (uint8_t)(1u - editModeActive);
        }
        menu_repaintAll();
        return;
    }

    if (btnClicked)
        editModeActive = (uint8_t)(1 - editModeActive);

    /* S106 P7 (G13): the gen cell browses while clicked in. */
    if (btnClicked && menu_activePage == GENERATOR_PAGE)
        menu_genEditModeChanged(editModeActive);

    if (btnClicked && menu_activePage == EFFECT_PAGE) {
        menu_cell_t fx_cell = menu_resolveCell(
            menu_getSubPage(), menuIndex & MASK_PARAMETER);

        /* `typ` click-in browses; click-out commits the type transaction. */
        if (menuEffects_editModeChanged(
                editModeActive,
                fx_cell.kind == MENU_CELL_EFFECT ? &fx_cell.fx : NULL)) {
            menu_resetActiveParameter();
            menu_endlessPotMappingChanged();
        }
    }

    if (btnClicked && menu_isVoicePage(menu_activePage) &&
        va_overlayActive) {
        /* Entering/leaving the clicked-in view changes marker/LED geometry;
         * any pending value underline belongs to the old screen. */
        va_underlineSuppressed = 0u;
        va_refreshAutomationLeds();
    }

    /*
     * S078 P2 §B: same click-in/click-out handling for the STEP overlay.
     *
     * What: clicking into or out of an automatable track cell drops the
     * working-value/edit-flash cache and repaints the automation LED row.
     * Why: the marker and LED geometry changes between the overview and the
     * clicked-in single-parameter view, so a stale underline must not carry
     * over. Affiliates: sa_refreshAutomationLeds().
     */
    if (btnClicked && sa_pageActive() && va_overlayActive) {   /* S106 P8 */
        va_underlineSuppressed = 0u;
        sa_refreshAutomationLeds();
    }

    /* NOTE: original AVR did inc *= -1 here to correct encoder orientation.
    ** Our TIM1 input capture is wired for the same physical CW=positive sense
    ** so the inversion is NOT needed. */

    if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) {
        menu_handleLoadSaveMenu(inc, btnClicked);
    } else if (inc != 0) {
        if (editModeActive) {
            menu_encoderChangeParameter(inc);
        } else {
            menu_moveToMenuItem(inc);
        }
    }

    if (menu_storageBusy) {
        /*
         * Paint browse navigation admitted over a read (S090 P3, C2-3).
         *
         * What: an event admitted by allow_browse_nav is painted now, with a
         * not-yet-resident name blanked first.
         * Why: the tail otherwise skips painting while busy, so an admitted
         * click, move or number turn would stay invisible until the read
         * lands. Same treatment as the P1 type step
         * (menu_paintTypeStepWhileBusy()). The number appears at once and the
         * name stays blank until menu_libraryIndexLoadComplete() fills it
         * (load order: number, then name, then LEDs).
         */
        if (browse_nav_admitted) {
            menu_blankLoadSaveNameWhileUnloaded();
            menu_repaintAll();
        }
        return;
    }

    /* Full refresh only when edit mode toggled (layout changes completely).
    ** Encoder movement uses incremental repaint — only sends changed chars,
    ** keeping queue traffic minimal during fast spinning. On the original
    ** AVR, repaintAll on every event was fine (blocking). On async TIM7 it
    ** floods the queue and causes display corruption. */
    if (btnClicked)
        menu_repaintAll();
    else
        menu_repaint();

    if ((oldPage != menu_activePage || oldIndex != menuIndex) &&
        menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) {
        menu_endlessPotMappingChanged();
        if (menu_isVoicePage(menu_activePage) && va_overlayActive) {
            va_underlineSuppressed = 0u;
            va_refreshAutomationLeds();
        }
    }
}

/* -----------------------------------------------------------------------
** menu_parseKnobDelta — RV1-RV4 endless pots → parameter columns
**
** Sets menu_knobs_dirty=1 instead of calling menu_repaintAll directly.
** When all 4 knobs are turned simultaneously, the main loop's per-iter
** for-loop calls this function up to 4 times in a row; coalescing those
** to a single repaint keeps LCD queue pressure bounded. Caller (main
** loop) consumes the flag with menu_serviceKnobRepaint() after the
** RV1-4 read loop.
**
** Scope: this collapse applies ONLY to the RV1-4 read path. All other
** input handlers (buttons, main encoder, kit load) keep their direct
** menu_repaint*() calls — different code paths, different timing risks,
** out of scope for this minimal change.
** ----------------------------------------------------------------------- */
volatile uint8_t menu_knobs_dirty = 0;

static uint8_t menu_paramVisible(uint16_t paramNr)
{
    const uint8_t activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    const uint8_t activeParameter = menuIndex & MASK_PARAMETER;

    if (menu_activePage >= LOAD_PAGE && menu_activePage <= SAVE_PAGE)
        return 0;

    if (editModeActive) {
        menu_cell_t cell = menu_resolveCell(activePage, activeParameter);
        return (uint8_t)(cell.kind == MENU_CELL_STATIC &&
                         cell.static_param == paramNr);
    } else {
        const uint8_t is2ndPage = menu_isScreenPage(menu_activePage)
            ? 0u : (uint8_t)((activeParameter > 3) ? 4 : 0);
        uint8_t i;

        for (i = 0; i < 4; i++) {
            menu_cell_t cell =
                menu_resolveCell(activePage, (uint8_t)(i + is2ndPage));
            if (cell.kind == MENU_CELL_STATIC &&
                cell.static_param == paramNr)
                return 1;
        }
    }

    return 0;
}

/*
 * MIDI target ID of a menu cell (S083, Learn and parameter TX).
 *
 * What: like menu_cellClearTarget(), but every addressable parameter has an
 * ID, automatable or not: any Instrument descriptor (slot x 64 + index),
 * the Scene targets (Nou, Nfx, Nvm, 7dc, fxm, STEP len/scl/shf of the
 * active track), and Effect rows 0..62 and the Effect Morph. Cells with no
 * MIDI address (BPM, settings, step data, fader mode, `typ`) return 0.
 * Why: NRPN and Learn address the whole canonical ID space (plan C1);
 * recording still uses the automatable-only resolver. Inputs: cell.
 * Output: 1 with *id. Accessors: menu_cellMidiTargetAt(), the Learn
 * capture hook (F-9/F-10), the LRN display (F-11), the parameter TX hook
 * (G-7), menu_targetVisible().
 */
static uint8_t menu_cellMidiTarget(const menu_cell_t *cell, uint16_t *id)
{
    uint16_t target = INSTRUMENT_PARAM_INVALID;

    if (!cell || !id)
        return 0u;
    switch (cell->kind) {
    case MENU_CELL_INSTRUMENT:
        if (cell->descriptor)
            target = instrumentParam_make(cell->slot, cell->descriptor_index);
        break;
    case MENU_CELL_SCENE_SETTING:
        /* Nou, Nfx, Nvm; the fader mode has no target. */
        target = (uint16_t)menu_sceneSettingAutomationTarget(cell);
        break;
    case MENU_CELL_KIT_SETTING:
        /* S104 P1: a Tetrakt track-7 decay cell has no MIDI address: tracks 6
         * and 7 share slot 6, so an NRPN or a Learn row of tkt_decay_x
         * reaches track 6's row; the track-7 values are reached by step
         * automation, VOICE7 edits and live recording. */
        if (cell->kit_setting == MENU_KIT_SETTING_SLOT6_TRACK7_AMP_DECAY)
            target = sceneModTarget_slot6DecayId();
        break;
    case MENU_CELL_STATIC:
        if (cell->static_param >= PAR_VOICE1_MORPH &&
            cell->static_param <= PAR_VOICE6_MORPH)
            target = sceneModTarget_voiceMorphId(
                (uint8_t)(cell->static_param - PAR_VOICE1_MORPH));
        else if (cell->static_param == PAR_EFFECT_MORPH)
            target = sceneModTarget_effectMorphId();
        else if (menu_activePage == SEQ_PAGE &&
                 (cell->static_param == PAR_TRACK_LENGTH ||
                  cell->static_param == PAR_TRACK_SCALE ||
                  cell->static_param == PAR_SHUFFLE))
            /* STEP len/scl/shf of the active track (cell positions 0/1/2). */
            target = (uint16_t)menu_seqCellToTrackTarget(
                (cell->static_param == PAR_TRACK_LENGTH) ? 0u :
                (cell->static_param == PAR_TRACK_SCALE) ? 1u : 2u,
                menu_activeVoice);
        break;
    case MENU_CELL_EFFECT:
        if (cell->fx.kind == MENU_FX_CELL_MORPH_AMOUNT)
            target = sceneModTarget_effectMorphId();
        else if (cell->fx.kind == MENU_FX_CELL_PARAM &&
                 cell->fx.index < EFFECT_TARGET_PATTERN_LOCAL_LIMIT &&
                 effects_descriptor(effects_activeType(), cell->fx.index))
            target = effectTarget_id(cell->fx.index);
        break;
    default:
        break;
    }
    if (target == INSTRUMENT_PARAM_INVALID || target >= MIDI_TARGET_OFF)
        return 0u;
    *id = target;
    return 1u;
}

/* Position form (active page, cell position) of menu_cellMidiTarget(). */
static uint8_t menu_cellMidiTargetAt(uint8_t active_page, uint8_t position,
                                     uint16_t *id)
{
    menu_cell_t cell = menu_resolveCell(active_page, position);

    return menu_cellMidiTarget(&cell, id);
}

/*
 * Is target `id` shown on the current page? (S083 Q1 display rule)
 *
 * What: the target-ID twin of menu_paramVisible(): true when one of the
 * visible cells (the edited cell in edit mode) resolves to `id`.
 * Why: "if the parameter is being shown in the menu, the parameter should
 * update" (Q1); MIDI writes Instrument, Scene and Effect targets that have
 * no flat ParameterArray id. Inputs: id. Output: 0/1. Accessor:
 * menu_notifyTargetChanged().
 */
static uint8_t menu_targetVisible(uint16_t id)
{
    const uint8_t activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    const uint8_t activeParameter = menuIndex & MASK_PARAMETER;
    uint16_t cellId;
    uint8_t i;

    if (menu_activePage >= LOAD_PAGE && menu_activePage <= SAVE_PAGE)
        return 0u;
    if (editModeActive)
        return (uint8_t)(menu_cellMidiTargetAt(activePage, activeParameter,
                                               &cellId) && cellId == id);
    {
        const uint8_t is2ndPage = menu_isScreenPage(menu_activePage)
            ? 0u : (uint8_t)((activeParameter > 3) ? 4 : 0);

        for (i = 0u; i < 4u; i++) {
            if (menu_cellMidiTargetAt(activePage, (uint8_t)(i + is2ndPage),
                                      &cellId) && cellId == id)
                return 1u;
        }
    }
    return 0u;
}

/*
 * Repaint a target changed from outside the panel (S083 Q1; closes the
 * S075 open item "MIDI-entered values reach the LCD only at the next
 * repaint").
 *
 * What: sets the coalesced knob-repaint flag when the target is visible;
 * the main loop's LCD rate limit coalesces fast CC streams. Inputs: target
 * ID. Accessors: menu_commitTargetEdit(), menu_commitGlobalMorphFromMidi().
 * Affiliates: menu_targetVisible(), menu_serviceKnobRepaint().
 */
void menu_notifyTargetChanged(uint16_t id)
{
    if (menu_targetVisible(id))
        menu_knobs_dirty = 1u;
}

static uint8_t menu_paramIsMorphAmount(uint16_t paramNr)
{
    /*
     * Identify flat Scene Morph amount controls.
     *
     * Inputs: canonical ParameterArray id. Output: nonzero for the overall
     * Morph bulk-set control and the six per-slot Morph controls. Clients use
     * this to keep encoder/endless-pot behavior consistent across Morph
     * controls without teaching Menu about instrument descriptors or slot
     * parameter lists.
     */
    if (paramNr == PAR_MORPH)
        return 1u;
    if (paramNr == PAR_EFFECT_MORPH)
        return 1u;
    return (uint8_t)(paramNr >= PAR_VOICE1_MORPH &&
                     paramNr <= PAR_VOICE6_MORPH);
}

/*
 * S074 bus compressor cell helpers.
 *
 * menu_paramIsBusComp() identifies the four static page mirrors.
 * menu_busCompValueText() owns cmp/csc three-character labels while cam/ctm
 * use the generic numeric renderer. menu_commitBusCompParam() fans an edit to
 * every Scene in the VOICE edit mask and then resynchronizes the mirrors.
 * Affiliates: menu_cellCommitValue(), menu_clampCellValue(), Preset.
 */
static uint8_t menu_paramIsBusComp(uint16_t paramNr)
{
    return (uint8_t)(paramNr >= PAR_BUS_COMP_MODE &&
                     paramNr <= PAR_BUS_COMP_SIDECHAIN);
}

static uint8_t menu_busCompValueText(uint16_t paramNr, uint8_t value,
                                     char *dst)
{
    if (!dst)
        return 0u;
    if (paramNr == PAR_BUS_COMP_MODE) {
        if (value == SCENE_BUS_COMP_MODE_ST1)
            memcpy(dst, "St1", 3);
        else if (value == SCENE_BUS_COMP_MODE_ST2)
            memcpy(dst, "St2", 3);
        else
            memcpy(dst, menuText_off, 3);
        return 1u;
    }
    if (paramNr == PAR_BUS_COMP_SIDECHAIN) {
        if (value == SCENE_BUS_COMP_SIDECHAIN_OFF)
            memcpy(dst, menuText_off, 3);
        else
            numtostrpu(dst, value, ' ');
        return 1u;
    }
    return 0u;
}

static uint8_t menu_commitBusCompParam(uint16_t paramNr, uint8_t value)
{
    const uint8_t field = (uint8_t)(paramNr - PAR_BUS_COMP_MODE);
    const uint32_t edit_mask = bank_editTargetMask();
    uint8_t scene_index;

    /*
     * Commit one page edit to every masked Scene, then show the active Scene.
     * The active Scene may be outside the mask, so refreshing all mirrors is
     * required for a truthful page after a fan-out edit.
     */
    for (scene_index = 0u;
         scene_index < SCENE_SLOT_TOTAL;
         scene_index++) {
        if ((edit_mask & (1ul << scene_index)) != 0u)
            preset_setBusCompSetting(scene_index, field, value);
    }
    preset_syncBusCompMirrors();
    return 1u;
}

/*
 * Commit one PERF `fxm` edit (S075).
 *
 * What: writes the active Scene's Effect Morph through EffectsManager, which
 * fans the value out through the edit mask and marks retained Scene AutoSave,
 * then refreshes the flat PERF mirror. Settings Load replays the corresponding
 * flat id through the refresh-only path. Input: clamped 0..255 value. Output:
 * repaint requested. Affiliate: effects_setMorphAmount().
 */
static uint8_t menu_commitEffectMorphParam(uint8_t value)
{
    (void)effects_setMorphAmount(scene_getActiveIndex(), value);
    preset_syncEffectMorphMirror();
    return 1u;
}

static void menu_updateEndlessPotScales(void)
{
    uint8_t activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    uint8_t activeParameter = menuIndex & MASK_PARAMETER;
    uint8_t is2ndPage = menu_isScreenPage(menu_activePage)
        ? 0u : (uint8_t)((activeParameter > 3) ? 4 : 0);

    for (uint8_t knobNr = 0; knobNr < ENDLESS_POT_COUNT; knobNr++) {
        uint8_t useDouble = 0;
        if (menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE) {
            menu_cell_t cell =
                menu_resolveCell(activePage, (uint8_t)(knobNr + is2ndPage));
            useDouble = (uint8_t)(cell.kind == MENU_CELL_STATIC &&
                                  menu_paramIsMorphAmount(cell.static_param));
            /* Effect 0..255 cells (Morph amount and wide rows) use double rate. */
            if (cell.kind == MENU_CELL_EFFECT)
                useDouble = menuEffects_cellWantsDoublePot(&cell.fx);
        }
        endlessPots_setDouble(knobNr, useDouble);
    }
}

static void menu_endlessPotMappingChanged(void)
{
    menu_updateEndlessPotScales();
    endlessPots_snapshotAll();
}

/*
 * Resolve one visible endless-pot column to the canonical clear target.
 *
 * Inputs: physical pot number and output record. Output: Pattern target and,
 * for Effect cells, the optional FX-sequence lane; zero means this column has
 * no automatable owner. Clear mode calls this before consuming a delta so the
 * normal value-edit path is never entered. Pages: VOICE, PERF, Effect, and
 * (S078 P3) the STEP track settings, SEQ_PAGE subpage 0 (`len`/`scl`/`shf` of
 * the active track); COPYCLEAR_UTILITIES.md §8. Accessor:
 * menu_parseKnobDelta() copy/clear branch (only reached on SEQ_PAGE when the
 * held-step overlay is not active; with held steps the overlay's per-step
 * clear runs first). Affiliates: Menu cell resolution, SceneModTargets,
 * EffectsManager, menu_seqCellToTrackTarget(), and copyClearSession.
 */
/*
 * Resolve a menu cell position to its Pattern target and FX lane
 * (S075 pot clear; S081 P1B item 14).
 *
 * What: for the cell at (page, position) returns the Pattern automation
 * target (Instrument descriptor, Scene target incl. 7dc, STEP len/scl/shf,
 * PERF Morph, Effect row, Effect Morph) and the FX lane, or 0 when the cell
 * is not automatable. menu_knobClearTarget() is the pot wrapper (position =
 * knob + visible half). Why: pot clear, live-record recording and knob
 * erase need the same mapping, and the encoder edits a cell by position
 * rather than by knob. Inputs: page, cell position. Output: *out.
 * Accessors: menu_knobClearTarget(), menu_liveRecRecordCell(). Affiliates:
 * menu_resolveCell(), menu_sceneSettingAutomationTarget(),
 * menu_seqCellToTrackTarget().
 */
static uint8_t menu_cellClearTarget(uint8_t active_page, uint8_t position,
                                    cc_pot_target_t *out)
{
    menu_cell_t cell;

    if (!out)
        return 0u;
    out->pattern_target = 0xffffu;
    out->fx_lane = 0xffu;
    cell = menu_resolveCell(active_page, position);

    if (cell.kind == MENU_CELL_INSTRUMENT) {
        if (!cell.descriptor ||
            (cell.descriptor->flags & INSTRUMENT_PARAM_FLAG_AUTOMATABLE) == 0u)
            return 0u;
        out->pattern_target = instrumentParam_make(
            menu_voicePageToSlot(menu_activePage), cell.descriptor_index);
        return 1u;
    }
    if (cell.kind == MENU_CELL_SCENE_SETTING) {
        instrument_param_id_t target =
            menu_sceneSettingAutomationTarget(&cell);
        if (target == INSTRUMENT_PARAM_INVALID)
            return 0u;
        out->pattern_target = target;
        return 1u;
    }
    if (cell.kind == MENU_CELL_KIT_SETTING) {
        /* S104 P1: the Tetrakt track-7 decay cells' target is the slot-6
         * decay row itself; a lock recorded or cleared from VOICE7 lives on
         * track 7's steps and is routed by track. */
        {
            uint8_t idx;
            const uint8_t layer = menu_kitSettingT7Layer(&cell);

            if (layer < SCENE_TRACK7_DECAY_LAYERS) {
                const kit_instrument_slot_t *s6 =
                    scene_instrumentSlotConst(scene_getActiveIndex(), 5u);

                if (!s6 || !instrumentManager_track7DecayIndex(s6->type, layer, &idx))
                    return 0u;
                out->pattern_target = instrumentParam_make(5u, idx);
                return 1u;
            }
        }
        if (cell.kit_setting != MENU_KIT_SETTING_SLOT6_TRACK7_AMP_DECAY)
            return 0u;
        out->pattern_target = sceneModTarget_slot6DecayId();
        return (uint8_t)(out->pattern_target != INSTRUMENT_PARAM_INVALID);
    }
    if (cell.kind == MENU_CELL_STATIC) {
        /*
         * Generator field cells (S106 P8; W6, plan §6.3).
         *
         * What: on the Generator page's sub-page 0, a field cell resolves
         * to its lane target for the active track
         * (menu_genCellLaneTarget()); gen and ato (and any cell type off
         * hides) resolve to nothing. Why: this resolver is the one map from
         * a cell to a Pattern target for three paths - a field edit
         * recorded in LATCH/OVERDUB (menu_liveRecRecordCell(), G30),
         * SHIFT+COPY plus a pot (a whole-Scene lane clear), and live erase
         * by pot. A lane write records the whole lane byte, so recording
         * nln also stamps oct (they share lane 3; plan Q26). Inputs: the
         * sub-page and position. Output: out->pattern_target; fx_lane stays
         * 0xff. Affiliates: liveRec_targetValue7() (its GEN_LANE arm, W2),
         * menu_automationTargetCleared() (the underline).
         */
        if (menu_activePage == GENERATOR_PAGE && active_page == 0u) {
            out->pattern_target = menu_genCellLaneTarget(position,
                                                         menu_activeVoice);
            return (uint8_t)(out->pattern_target != INSTRUMENT_PARAM_INVALID);
        }
        /*
         * STEP track settings pot clear (S078 P3, Bug 2).
         *
         * What: on SEQ_PAGE subpage 0, maps the pot's cell (first half: 0
         * `len`, 1 `scl`, 2 `shf`; second half: 4..7, never automatable) to
         * the active track's length/scale/shuffle Scene target.
         * Why: these cells are MENU_CELL_STATIC (PAR_TRACK_LENGTH /
         * PAR_TRACK_SCALE / PAR_SHUFFLE), and this arm previously accepted
         * only the PERF Morph cells, so SHIFT+COPY + pot never queued a clear
         * for track automation. The `active_page == 0u` guard is required:
         * SEQ subpage 1 positions 0..3 (velocity, note, condition,
         * micro-timing, S079) are also
         * STATIC and must stay non-clearable. The SHIFT Morph endpoint view
         * changes only value resolution, not the cell, so the clear works in
         * both views, as on VOICE.
         * Inputs: knobNr, second_page (SEQ_PAGE is not a screen page, so it is
         * the half offset), menu_activeVoice. Output: out->pattern_target =
         * 405+t / 412+t / 419+t, fx_lane stays 0xff (no FX lane); return 1
         * for an automatable cell, 0 otherwise. Downstream:
         * copyClear_potTurned() -> ccClear_potTurned() -> ccSvc_registerAdd()
         * removes the target from every step of the active Scene,
         * menu_automationTargetCleared() drops the name underline at once,
         * and ccSvc_patternChangedUi() -> menu_patternContentChanged()
         * restarts the search on completion. Affiliates:
         * menu_seqCellToTrackTarget(), va_seqTrackSearchBit(),
         * sa_clearAutomationFromKnob() (held-step variant).
         */
        if (menu_activePage == SEQ_PAGE && active_page == 0u) {
            out->pattern_target = menu_seqCellToTrackTarget(
                position, menu_activeVoice);
            return (uint8_t)(out->pattern_target != INSTRUMENT_PARAM_INVALID);
        }
        if (cell.static_param >= PAR_VOICE1_MORPH &&
            cell.static_param <= PAR_VOICE6_MORPH) {
            out->pattern_target = sceneModTarget_voiceMorphId(
                (uint8_t)(cell.static_param - PAR_VOICE1_MORPH));
            return (uint8_t)(out->pattern_target != INSTRUMENT_PARAM_INVALID);
        }
        if (cell.static_param == PAR_EFFECT_MORPH) {
            out->pattern_target = sceneModTarget_effectMorphId();
            out->fx_lane = EFFECT_SEQ_LANE_MORPH;
            return (uint8_t)(out->pattern_target != INSTRUMENT_PARAM_INVALID);
        }
        return 0u;
    }
    if (cell.kind != MENU_CELL_EFFECT)
        return 0u;

    if (cell.fx.kind == MENU_FX_CELL_MORPH_AMOUNT) {
        out->pattern_target = sceneModTarget_effectMorphId();
        out->fx_lane = EFFECT_SEQ_LANE_MORPH;
        return (uint8_t)(out->pattern_target != INSTRUMENT_PARAM_INVALID);
    }
    if (cell.fx.kind != MENU_FX_CELL_PARAM ||
        !effects_paramAutomatable(effects_activeType(), cell.fx.index))
        return 0u;
    out->pattern_target = effectTarget_id(cell.fx.index);
    /* S091 P3: the active Scene record's lane table (per sub-type). */
    (void)effects_laneOfParam(scene_effectConst(scene_getActiveIndex()),
                              cell.fx.index, &out->fx_lane);
    return 1u;
}

/*
 * Resolve one endless-pot column to its clear target.
 *
 * Inputs: physical pot number and output record. Output: Pattern target and,
 * for Effect cells, the optional FX lane; zero means this column has no
 * automatable owner. Wrapper over menu_cellClearTarget() with
 * position = knob + visible half (S081 P1B item 14).
 */
static uint8_t menu_knobClearTarget(uint8_t knobNr, cc_pot_target_t *out)
{
    const uint8_t active_page =
        (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    const uint8_t active_parameter = (uint8_t)(menuIndex & MASK_PARAMETER);
    const uint8_t second_page = menu_isScreenPage(menu_activePage)
        ? 0u : (uint8_t)((active_parameter > 3u) ? 4u : 0u);

    if (knobNr >= ENDLESS_POT_COUNT)
        return 0u;
    return menu_cellClearTarget(active_page,
                                (uint8_t)(knobNr + second_page), out);
}

/*
 * Mark a recordable edit for live record (S081 §9.1, F-1a/b/c,
 * P1B items 14/19).
 *
 * What: in LATCH or OVERDUB, an edit of a cell that resolves to a Pattern
 * target is passed to liveRec_paramIn(), unless:
 *  - the page is RECORDING, global settings, Load or Save;
 *  - a Morph view is active (VOICE SHIFT view, STEP Morph view, Effect-page
 *    Morph view);
 *  - the target is a track length;
 *  - it is a STEP-page cell while the viewed Pattern is not the active
 *    Scene.
 * Why: Morph-view edits change endpoints, not the sounding value (Q16), so
 * the Effect view must be excluded like the others. The STEP page shows the
 * viewed Pattern, which with FOLLOW off can differ from the playing active
 * Scene; recording its scl/shf would store a value the user does not hear
 * (F-1c). Inputs: subPage = the sub-page index ((menuIndex & MASK_PAGE) >>
 * PAGE_SHIFT) and the cell position, both for the cell resolver only; the
 * page exclusions test menu_activePage (the top-level PageNames value). P1B
 * compared the sub-page with PageNames, so PERF edits were recorded and
 * some sub-pages were never recorded (P1C item 3). Output: liveRec_paramIn()
 * call. Accessors: menu_parseKnobDelta(), menu_encoderChangeParameter().
 * Affiliates: menu_cellClearTarget(), menuEffects_showMorph(),
 * menu_patternTrackMorphViewActive().
 * S081 P3 (FQ5): PERF edits are recorded. The PERF Morph cells resolve to
 * the same targets as the VOICE mix page (1VM..6VM -> Nvm) and the Effect
 * page (fxm), and commit the values liveRec_targetValue7() reads, so a
 * Morph is recorded the same way from every page. mrp (master morph) has no
 * target and is never recorded (FQ7).
 */
static void menu_liveRecRecordCell(uint8_t subPage, uint8_t position)
{
    cc_pot_target_t target;
    const scene_mod_target_descriptor_t *descriptor;

    if (liveRec_mode() != LIVEREC_MODE_LATCH &&
        liveRec_mode() != LIVEREC_MODE_OVERDUB)
        return;
    if (menu_activePage == RECORDING_PAGE ||
        menu_activePage == MENU_MIDI_PAGE   || menu_activePage == LOAD_PAGE ||
        menu_activePage == SAVE_PAGE)
        return;
    if (voiceModeShowMorph || menu_patternTrackMorphViewActive())
        return;
    if (menu_activePage == EFFECT_PAGE && menuEffects_showMorph())
        return;
    /* S106 P8 (W6, SD-2): the Generator page edits the viewed Scene, so it
     * records only when that is the active Scene - STEP's F-1c rule, which
     * liveRec_targetOwned() and the LATCH stamp (Scene A) rely on. */
    if ((menu_activePage == SEQ_PAGE || menu_activePage == GENERATOR_PAGE) &&
        menu_getViewedPattern() != scene_getActiveIndex())
        return;
    if (!menu_cellClearTarget(subPage, position, &target))
        return;
    if (target.pattern_target == 0xffffu)
        return;
    descriptor = sceneModTarget_descriptor(target.pattern_target);
    if (descriptor && descriptor->kind == SCENE_MOD_TARGET_KIND_TRACK_LENGTH)
        return;   /* track length is not recordable (R12) */
    liveRec_paramIn(target.pattern_target, 0u);
}

void menu_parseKnobDelta(uint8_t knobNr, int8_t delta)
{
    /* S082 P3: pots stay locked only on Load/Save during an unlocked load. */
    if (menu_storageBusy && !menu_backgroundLoadReleasesPanel()) return;

    /*
     * S104 P1: the DJ screen owns the four pots (tempo, hundredths, bar
     * jump, step jump) before Learn target selection, copy/clear and the
     * cell editor: the PERF cells are hidden, so no pot may edit them.
     */
    if (menu_djActive && menu_activePage == PERFORMANCE_PAGE) {
        if (knobNr < ENDLESS_POT_COUNT)
            menu_djKnob(knobNr, delta);
        return;
    }

    /*
     * Q13 silent refusal while T != A (S081 §7.5, H-2a).
     *
     * What: while the recording target Scene differs from the active Scene, a
     * STEP-page edit of A is refused before the display or value changes. No
     * message. Why: editing A's Pattern while recording into T would conflict.
     */
    /* S082 P3 D45: also while the viewed Scene is being loaded. */
    if ((liveRec_activePatternLocked() || menu_viewedSceneLoadPending()) &&
        menu_activePage == SEQ_PAGE)
        return;

    /*
     * Learn target selection by pot (S083 C5, Q10, C-4).
     *
     * What: while Learn waits for a target, turning a pot over a cell with
     * a MIDI address makes it the target (it shows LRN) without changing
     * its value; a touch elsewhere edits normally and Learn keeps waiting.
     * Inputs: knobNr, visible half. Affiliates: menu_cellMidiTargetAt(),
     * midiLearn_selectTarget().
     */
    if (midiLearn_selectingTarget() && knobNr < ENDLESS_POT_COUNT) {
        const uint8_t lrnPage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
        const uint8_t lrnParam = (uint8_t)(menuIndex & MASK_PARAMETER);
        const uint8_t lrnHalf = menu_isScreenPage(menu_activePage)
            ? 0u : (uint8_t)((lrnParam > 3u) ? 4u : 0u);
        uint16_t id;

        if (menu_cellMidiTargetAt(lrnPage, (uint8_t)(knobNr + lrnHalf), &id)) {
            midiLearn_selectTarget(id);
            return;
        }
    }

    /*
     * S078 P2 §B: STEP held-step track automation overlay owns the pots.
     *
     * What: while the overlay is active on SEQ_PAGE subpage 0, an endless-pot
     * turn on an automatable track cell (length, scale, shuffle) writes that
     * parameter to every held step; a turn while SHIFT+COPY is held in clear
     * mode removes that parameter's automation from the held steps only (not
     * the whole track the copy/clear default would clear). Turns on
     * non-automatable cells (play mode, MIDI channel, MIDI note) fall through
     * to the ordinary retained-value editor below. Why: this must run before
     * the copyClear_ownsPots() intercept so the per-held-step clear replaces
     * the track-wide clear. Inputs: physical pot number and signed delta.
     * Output: Pattern automation writes/removals or an ordinary commit.
     * Affiliates: copyClear_isClearMode(), sa_writeAutomationFromKnob(),
     * sa_clearAutomationFromKnob(), menu_seqCellToTrackTarget().
     */
    if (va_overlayActive && sa_pageActive() &&      /* S106 P8: + Generator */
        (menuIndex & MASK_PAGE) == 0u && knobNr < ENDLESS_POT_COUNT) {
        const uint8_t seqActiveParameter = (uint8_t)(menuIndex & MASK_PARAMETER);
        const uint8_t seqIs2ndPage =
            (uint8_t)((seqActiveParameter > 3u) ? 4u : 0u);
        const uint8_t seqCellPos = (uint8_t)(knobNr + seqIs2ndPage);
        const uint8_t seqAutomatable =
            (uint8_t)(sa_cellTarget(seqCellPos) !=
                      INSTRUMENT_PARAM_INVALID);

        if (copyClear_ownsPots()) {
            if (copyClear_isClearMode() && seqAutomatable &&
                !copyClear_menuVisible())
                sa_clearAutomationFromKnob(seqCellPos);
            return;
        }
        if (seqAutomatable) {
            sa_writeAutomationFromKnob(seqCellPos, delta);
            return;
        }
        /* Non-automatable cell: fall through to normal retained editing. */
    }

    /*
     * S075: while the copy/clear button is held, no pot changes a value.
     * In a clear operation with no menu shown, the turn is a pot clear of the
     * parameter under the pot (menu_knobClearTarget()); in a copy operation,
     * over a non-automatable cell, or while a clear menu is shown it does
     * nothing (spec §6). Affiliates: copyClear_ownsPots(),
     * copyClear_potTurned().
     */
    /*
     * Knob erase selects a target, it does not prove removal (S081 §10.2,
     * P1B item 27).
     *
     * What: the turn marks the target for progressive removal from rtk only;
     * the automation underline is left as is and recomputed when erase ends.
     * Why: menu_automationTargetCleared() is for whole-Scene removals
     * (MEMORY.md); live erase is per-track and progressive, so dropping the
     * underline at the first turn showed "no automation" while entries
     * remained. Affiliates: liveRec_eraseParam(), buttonHandler_liveEraseEnd().
     */
    if (liveRec_mode() == LIVEREC_MODE_ERASE) {
        cc_pot_target_t eraseTarget;

        if (knobNr < ENDLESS_POT_COUNT && delta != 0u &&
            menu_knobClearTarget(knobNr, &eraseTarget)) {
            liveRec_eraseParam(eraseTarget.pattern_target, eraseTarget.fx_lane);
        }
        return;
    }
    if (copyClear_ownsPots()) {
        cc_pot_target_t target;
        if (delta != 0 && menu_knobClearTarget(knobNr, &target))
            (void)copyClear_potTurned(&target);
        return;
    }

    if (knobNr >= ENDLESS_POT_COUNT) return;
    if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) {
        menu_handleLoadSaveKnobDelta(knobNr, delta);
        return;
    }

    /*
     * Endless pots map directly to the four custom STEP automation fields.
     * Inputs: RV1 action, RV2 target voice, RV3 parameter, RV4 amount. Output:
     * the custom handler creates the default entry on Add and requests one
     * coalesced foreground repaint; the ordinary empty Page row is bypassed.
     * Affiliate: menu_stepAutomationHandleKnob().
     */
    if (menu_stepAutomationPageActive()) {
        if (menu_stepAutomationHandleKnob(knobNr, delta))
            menu_knobs_dirty = 1u;
        return;
    }

    /*
     * VOICE held-step pot edits bypass every endpoint commit path.
     *
     * The helper resolves the pot column against the track voice, seeds from
     * the newest exact held automation value (or the read-only displayed
     * endpoint for first creation), and writes only Pattern pool entries.
     */
    if (va_overlayActive && menu_isVoicePage(menu_activePage)) {
        va_writeAutomationFromKnob(knobNr, delta);
        return;
    }

    const uint8_t activePage      = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    const uint8_t activeParameter = menuIndex & MASK_PARAMETER;
    const uint8_t is2ndPage       = menu_isScreenPage(menu_activePage)
        ? 0u : (uint8_t)((activeParameter > 3) ? 4 : 0);
    menu_cell_t cell =
        menu_resolveCell(activePage, (uint8_t)(knobNr + is2ndPage));
    uint16_t value;
    int32_t next;

    if (menu_cellIsEmpty(&cell)) return;
    /* The endless pot over `typ` is intentionally inert. */
    if (cell.kind == MENU_CELL_EFFECT && cell.fx.kind == MENU_FX_CELL_TYPE)
        return;
    /* Held SEQ steps write lane locks, never retained menu values (D2). */
    if (cell.kind == MENU_CELL_EFFECT && menuEffects_seqHoldActive()) {
        if (menuEffects_holdEdit(&cell.fx, delta))
            menu_knobs_dirty = 1u;
        return;
    }
    if (cell.kind == MENU_CELL_STATIC &&
        (cell.static_param == PAR_RUNTIME_CPU_USE ||
         cell.static_param == PAR_PAT_STORE_USE ||
         cell.static_param == PAR_BUS_COMP_GR)) return;

    value = menu_cellDisplayValue(&cell);
    if (menu_cellIsLfoTargetVoice(&cell)) {
        if (menu_lfoTargetEditVoice(&cell, delta))
            menu_knobs_dirty = 1;
        return;
    }
    if (menu_cellIsLfoTargetParam(&cell)) {
        if (menu_lfoTargetEditParam(&cell, delta))
            menu_knobs_dirty = 1;
        return;
    }
    if (menu_cellIsVelocityTargetParam(&cell)) {
        if (menu_velocityTargetEditParam(&cell, delta))
            menu_knobs_dirty = 1;
        return;
    }

    /* Roll rhythm scrolls its ordered list (S079 P2 fix 3). */
    if (cell.kind == MENU_CELL_STATIC &&
        menu_paramIsRollRhythm(cell.static_param)) {
        value = menu_rollRhythmStep(value, delta);
        if (menu_cellCommitValue(&cell, value))
            menu_knobs_dirty = 1;
        return;
    }

    if ((menu_cellDtype(&cell) & 0x0f) == DTYPE_TARGET_SELECTION_VELO ||
        (menu_cellDtype(&cell) & 0x0f) == DTYPE_TARGET_SELECTION_LFO) {
        if (value == INSTRUMENT_PARAM_INVALID && delta > 0)
            value = 0u;
        else if (value == INSTRUMENT_PARAM_INVALID)
            return;
        else {
            next = (int32_t)value + (int32_t)delta;
            if (next < 0) value = INSTRUMENT_PARAM_INVALID;
            else if (next > 65535) value = 65535u;
            else value = (uint16_t)next;
        }
    } else {
        next = (int32_t)value + (int32_t)delta;
        if (next < 0) next = 0;
        else if (next > 65535) next = 65535;
        value = (uint16_t)next;
    }

    menu_clampCellValue(&cell, &value);
    if (menu_cellCommitValue(&cell, value))
        menu_knobs_dirty = 1;
    /*
     * Parameter TX of a panel edit (S083 plan 3.9 C).
     *
     * What: a pot edit of a cell with a MIDI address is offered to MidiOut,
     * which sends the target's Normal value (learned CC or NRPN). Not in a
     * Morph view (the edit changed a Morph endpoint, not the value MIDI
     * addresses). MIDI-originated writes never come through here, so they
     * are never echoed. Affiliates: menu_cellMidiTargetAt(),
     * midiOut_parameterChanged().
     */
    if (!voiceModeShowMorph && !menu_patternTrackMorphViewActive() &&
        !(menu_activePage == EFFECT_PAGE && menuEffects_showMorph())) {
        uint16_t txId;

        if (menu_cellMidiTargetAt(activePage, (uint8_t)(knobNr + is2ndPage),
                                  &txId))
            midiOut_parameterChanged(txId);
    }
    /* S081 F-1a: every recordable pot edit marks its target. */
    menu_liveRecRecordCell(activePage, (uint8_t)(knobNr + is2ndPage));
}

/* Consume the knobs-dirty flag and repaint if set. Call once per main
** loop iteration AFTER the RV1-4 read loop. Multiple knob turns in the
** same iteration produce one repaint. */
void menu_serviceKnobRepaint(void)
{
    /* S082 P3: an unlocked background Bank load keeps menu_storageBusy set
     * but frees every page except Load/Save
     * (menu_backgroundLoadReleasesPanel()). */
    if (menu_storageBusy && !menu_backgroundLoadReleasesPanel())
        return;

    /*
     * Route the coalesced knob repaint to the page that owns the LCD.
     *
     * What: Load/Save pages render through menu_repaint() (which dispatches to
     * menu_repaintLoadSavePage() and sends the frame); every other page keeps the
     * generic renderer.
     * Why: Load/Save pots now use this coalesced path (A1.1). The generic renderer
     * would paint a parameter page over the Load/Save frame.
     * Inputs: menu_knobs_dirty, menu_activePage, menu_storageBusy (guard above,
     * unchanged: no repaint while storage owns the panel).
     * Outputs: at most one incremental LCD frame per 20 ms service tick.
     * Accessors: main.c service_knob_repaint().
     * Affiliates: menu_handleLoadSaveKnobDelta(), menu_repaint(),
     * menu_repaintLoadSavePage() (clears its rows first, so a diff repaint is
     * safe), sendDisplayBuffer().
     */
    if (menu_knobs_dirty) {
        menu_knobs_dirty = 0;
        if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) {
            menu_repaint();
            return;
        }
        menu_repaintGeneric();
        sendDisplayBuffer();
    }
}

static uint8_t menu_cpuUseWidgetVisible(void)
{
    uint8_t activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    uint8_t activeParameter = menuIndex & MASK_PARAMETER;

    if (menu_activePage != MENU_MIDI_PAGE)
        return 0;
    if (editModeActive) {
        menu_cell_t cell = menu_resolveCell(activePage, activeParameter);
        return (uint8_t)(cell.kind == MENU_CELL_STATIC &&
                         cell.static_param == PAR_RUNTIME_CPU_USE);
    }
    return (uint8_t)(activePage == 1u && activeParameter >= 4u);
}

/*
 * Report whether the Pattern StoreUse cell is the visible Global widget.
 *
 * What: mirror the CPU visibility predicate for the new virtual cell while
 * keeping the retained Pattern percentage out of the periodic CPU sampler.
 * Inputs: active Global page/cursor and menu cell resolution. Output: nonzero
 * when repainting the retained value is useful. Affiliates:
 * menu_serviceRuntimeWidgets(), PAR_PAT_STORE_USE, and menu_repaintGeneric().
 */
static uint8_t menu_patStoreUseWidgetVisible(void)
{
    uint8_t activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    uint8_t activeParameter = menuIndex & MASK_PARAMETER;

    if (menu_activePage != MENU_MIDI_PAGE)
        return 0u;
    if (editModeActive) {
        menu_cell_t cell = menu_resolveCell(activePage, activeParameter);
        return (uint8_t)(cell.kind == MENU_CELL_STATIC &&
                         cell.static_param == PAR_PAT_STORE_USE);
    }
    return (uint8_t)(activePage == 1u && activeParameter >= 7u);
}

/*
 * Report whether the compressor readout is visible (S095 P4 C5).
 *
 * What: the Scene settings sub-page's second screen (column 4) or the
 * readout's own click-in view. Output: nonzero when sampling and repainting
 * are useful. Affiliates: menu_serviceRuntimeWidgets(), PAR_BUS_COMP_GR.
 */
static uint8_t menu_busCompGrWidgetVisible(void)
{
    uint8_t activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    uint8_t activeParameter = menuIndex & MASK_PARAMETER;

    if (menu_activePage != MENU_MIDI_PAGE)
        return 0u;
    if (editModeActive) {
        menu_cell_t cell = menu_resolveCell(activePage, activeParameter);
        return (uint8_t)(cell.kind == MENU_CELL_STATIC &&
                         cell.static_param == PAR_BUS_COMP_GR);
    }
    return (uint8_t)(activePage == MENU_GLOBAL_SCENE_SUBPAGE &&
                     activeParameter >= 4u);
}

void menu_serviceRuntimeWidgets(void)
{
    uint16_t now = time_sysTick;
    uint8_t sample;

    /* S082 P3: an unlocked background Bank load keeps menu_storageBusy set
     * but frees every page except Load/Save
     * (menu_backgroundLoadReleasesPanel()). */
    if (menu_storageBusy && !menu_backgroundLoadReleasesPanel())
        return;

    /* S106 P7 (G29): repaint the SEQ row when the active track rebuilt.
     * S106 P8 (R13): not while steps are held - the row then shows STEP's
     * held view, and a held write rebuilds the track. */
    if (menu_activePage == GENERATOR_PAGE && !va_overlayActive &&
        ((gen_takeUiChanged() >> menu_activeVoice) & 1u) != 0u)
        led_updatePatternTrackView(menu_activeVoice,
                                   seq_getTrackPlayedScene(menu_activeVoice),
                                   0u, 0u);

    /*
     * S104 P1: the DJ screen's position follows the master clock. A repaint
     * every MENU_DJ_PAINT_MS (25 ms) through menu_repaint(); the diff paint
     * sends only the characters that changed (usually the step digits).
     * Paused under the screensaver, as the live Scene refresh is.
     */
    if (menu_djActive && menu_activePage == PERFORMANCE_PAGE &&
        !screensaver_isActive() &&
        (uint16_t)(time_sysTick - menu_djPaintTick) >= MENU_DJ_PAINT_MS) {
        menu_djPaintTick = time_sysTick;
        menu_repaint();
    }

    /*
     * VOICE overlay services run every foreground pass, independently of the
     * slower CPU-use widget cadence. Held-state polling is first so scan/value
     * resolution sees the latest raw SEQ mask; all LCD work remains foreground
     * only. Pattern-wide scans are four step reads per pass by configuration
     * (VOICE, SEQ, Effect, and PERF pages).
     */
    if (menu_isVoicePage(menu_activePage)) {
        /* The overlay's TRACK gesture belongs to the Effect editor. */
        if (!menu_fxVoiceMixOverlayActive())
            va_updateHeldState();
        va_scanService();
        va_underlineService();
    }

    /*
     * S078 P2 §B / P3: STEP track-settings services.
     *
     * What: on SEQ_PAGE, always advance the active-track automation-presence
     * search (S078 P3); with the held-step overlay armed, also poll the
     * physical held-step mask first and run the value-underline debounce, in
     * the same order as the VOICE pages above.
     * Why: the `len`/`scl`/`shf` name underlines come from the Pattern-wide
     * search, which must run whether or not steps are held (P3 Bug 1b: it
     * never ran on SEQ_PAGE). It also runs on SEQ subpage 1 and the
     * step-automation editor, so a search restarted there by an editor change
     * has finished when the user returns to the track settings.
     * va_updateHeldState() owns the one held-order list and its overlay-exit
     * path (mask -> 0), and va_underlineService() owns the edit-flash restore;
     * the second overlay test sees an exit made by the first call. Inputs:
     * menu_activePage == SEQ_PAGE, va_overlayActive. Outputs: held order and
     * LED refresh on a mask change, overlay exit, search progress (one repaint
     * on completion), and the debounced marker repaint. Cost: at most
     * VOICE_AUTOMATION_SCAN_STEPS_PER_PASS step reads per pass, as on a VOICE
     * page. Affiliates: va_updateHeldState(), va_scanService(),
     * va_underlineService(), sa_refreshAutomationLeds(),
     * sa_applyTrackMarkers().
     */
    if (menu_activePage == SEQ_PAGE) {
        if (va_overlayActive)
            va_updateHeldState();
        va_scanService();
        if (va_overlayActive)
            va_underlineService();
    }

    /*
     * Generator-page held-step services (S106 P8; Q3, SD-3, SD11).
     *
     * What: the first non-zero physical held mask with a non-off type
     * starts the held view: the shared overlay state is armed (as
     * menu_enterStepTrackAutomationOverlay() arms it for STEP), the held
     * order is built, and the SEQ row is repainted, which now shows STEP's
     * Pattern view (menu_genSeqRowShowsOutput() is 0 while the overlay is
     * active). While it is active the held order is polled, and the release
     * of the last step exits it through va_updateHeldState(), whose exit
     * repaint shows the output again - the restore on release. The search
     * (seven tracks, Q16) runs whether or not steps are held, and the
     * underline debounce runs while they are. Why: Q3 - the view is a hold,
     * a tap does nothing, so no hold timer is needed; Menu owns the va_*
     * state. Inputs: buttonHandler_seqHeldMask(), menu_genHeldStepsAllowed().
     * Outputs: va_overlayActive and the held order, the SEQ row, repaints.
     * Cost: as the SEQ_PAGE block above. Affiliates: va_updateHeldState(),
     * va_scanService(), va_underlineService(), led_updatePatternTrackView().
     */
    if (menu_activePage == GENERATOR_PAGE) {
        if (!va_overlayActive && buttonHandler_seqHeldMask() != 0u &&
            menu_genHeldStepsAllowed()) {
            va_overlayActive = 1u;
            va_underlineSuppressed = 0u;
            va_heldMask = 0u;
            va_heldCount = 0u;
            memset(va_workingValue, 0, sizeof(va_workingValue));
            /* S106 P8: paint the held view's base row first. A clicked-in
             * field's lane view (sa_refreshAutomationLeds(), through
             * va_updateHeldState()) must win on this first press. */
            led_updatePatternTrackView(menu_activeVoice, menu_shownPattern,
                                       0u, 0u);
            va_updateHeldState();
            menu_repaint();
        } else if (va_overlayActive) {
            va_updateHeldState();
        }
        va_scanService();
        if (va_overlayActive)
            va_underlineService();
    }

    if (menu_activePage == EFFECT_PAGE || menu_fxVoiceMixOverlayActive()) {
        uint8_t fx_actions = menuEffects_service();

        if (menu_fxVoiceMixOverlayActive()) {
            /* The Effect page is hidden; apply its service actions on return. */
            if (fx_actions & MENU_FX_ACT_REPAIR)
                menu_fxVoiceMixOverlay.flags |= MENU_FX_OVERLAY_REPAIR;
            if (fx_actions & MENU_FX_ACT_EXIT_EDIT)
                menu_fxVoiceMixOverlay.flags |= MENU_FX_OVERLAY_EXIT_EDIT;
        } else {
            /* Follow Scene switches and external type changes on the FX page. */
            if (fx_actions & MENU_FX_ACT_EXIT_EDIT)
                editModeActive = 0u;
            if (fx_actions & MENU_FX_ACT_REPAIR) {
                menu_resetActiveParameter();
                menu_endlessPotMappingChanged();
            }
        /*
         * Redraw after this pass's Effect state changes (S074 ordering fix).
         *
         * What: a SEQ hold transition (MENU_FX_ACT_HOLD_REPAINT) redraws with
         * menu_repaint(); a Scene or type change alone
         * (MENU_FX_ACT_REPAINT) keeps its forced full menu_repaintAll().
         * Why: menu_repaintAll() overwrites currentDisplayBuffer with 0x7F,
         * so va_queueMarkerTransaction() cannot find the LCD cell that still
         * shows a CGRAM marker slot. It then redefines the slot while that
         * cell still references it: on a hold, the new underlined value glyph
         * flashes in the name row; on release, the underlined name glyph
         * flashes in the value row, until the frame write reaches them.
         * menu_repaint() keeps the shadow equal to the LCD, so the transaction
         * restores the old cell to its plain character first, then redefines
         * the slot, then writes the new cell and the rest of the frame (row 0,
         * then row 1). A pass that reports both bits uses menu_repaint():
         * menu_repaintGeneric() rebuilds both rows of the Effect frame in
         * every view, so menu_repaintAll() would add only the forced resend
         * that breaks the ordering.
         * Inputs: fx_actions from menuEffects_service(). Output: at most one
         * repaint. Affiliates: va_queueMarkerTransaction(),
         * menu_applyEffectMarkers(), and va_updateHeldState() (the VOICE
         * precedent, S066 Fix 5).
         */
            if (fx_actions & MENU_FX_ACT_HOLD_REPAINT)
                menu_repaint();
            else if (fx_actions & MENU_FX_ACT_REPAINT)
                menu_repaintAll();
        /*
         * Effect-page automation-presence search (S074).
         *
         * What: advances the search shared with the VOICE pages, here over
         * all seven tracks of the viewed Pattern, four step reads per pass.
         * Why: the Effect page underlines parameter names automated in the
         * Pattern; the result feeds menu_effectCellAutomated() through
         * menu_applyEffectMarkers(). It runs after menuEffects_service() so
         * that pass's Scene/type handling comes first. Output: one
         * menu_repaint() when the search completes. Affiliates:
         * va_scanService(), va_searchRestart().
         */
            va_scanService();
        }
    }

    /*
     * PERF-page morph automation-presence search (S077 P6).
     *
     * What: advances the search over all seven tracks of the viewed Pattern,
     * four step reads per pass, classifying only voice morph and effect morph
     * Scene targets into va_searchPerfMorphMask. Why: PERF underlines morph
     * names whose automation exists in the Pattern; the result feeds
     * menu_applyPerfMarkers(). Output: one menu_repaint() when the search
     * completes. Affiliates: va_scanService(), va_searchRestart().
     */
    if (menu_activePage == PERFORMANCE_PAGE)
        va_scanService();

    /*
     * Retry a deferred marker transaction once the LCD queue has drained.
     *
     * What: repaints once when va_queueMarkerTransaction() had to defer its
     * CGRAM work (VA_MARKER_RETRY_BIT) and the queue has room again. Why:
     * the retry bit survives sendDisplayBuffer() clearing
     * menu_lcdRefreshPending, so underlines recover after a burst of rapid
     * encoder/pot events. The VOICE, Effect, and PERF pages share the
     * transaction, so all three need the retry; before S074 only VOICE had it,
     * and a deferred Effect marker stayed missing until an unrelated repaint;
     * the PERF page (S077 P6) joined the shared transaction for the same
     * reason. Inputs:
     * menu_activePage, va_cgramValid, lcd_queueFree(). Output: at most one
     * menu_repaint() per pass. Affiliates: va_queueMarkerTransaction(),
     * va_applyVoiceMarkers(), menu_applyEffectMarkers(),
     * menu_applyPerfMarkers().
     */
    if ((menu_isScreenPage(menu_activePage) ||
         menu_activePage == PERFORMANCE_PAGE) &&
        (va_cgramValid & VA_MARKER_RETRY_BIT) &&
        lcd_queueFree() >= 72u) {
        menu_repaint();
    }

    menu_sceneLiveRefreshService();

    /*
     * S095 P4 C5: feed the compressor readout's hold every pass while it is
     * shown (two float compares; nothing when hidden, the page test first).
     */
    if (menu_activePage == MENU_MIDI_PAGE && menu_busCompGrWidgetVisible())
        menu_busCompGrSample();

    if ((uint16_t)(now - menu_cpuUseLastRefresh) < MENU_CPU_USE_REFRESH_MS)
        return;
    menu_cpuUseLastRefresh = now;

    sample = audioCodec_getQueueFreePercent();
    if (menu_cpuUseSampleCount < MENU_CPU_USE_AVG_SAMPLES) {
        menu_cpuUseSamples[menu_cpuUseSampleIndex] = sample;
        menu_cpuUseSampleSum += sample;
        menu_cpuUseSampleCount++;
    } else {
        menu_cpuUseSampleSum -= menu_cpuUseSamples[menu_cpuUseSampleIndex];
        menu_cpuUseSamples[menu_cpuUseSampleIndex] = sample;
        menu_cpuUseSampleSum += sample;
    }

    menu_cpuUseSampleIndex++;
    if (menu_cpuUseSampleIndex >= MENU_CPU_USE_AVG_SAMPLES)
        menu_cpuUseSampleIndex = 0;

    if (menu_cpuUseSampleCount != 0u)
        menu_cpuUseAvgPercent = (uint8_t)((menu_cpuUseSampleSum + (menu_cpuUseSampleCount / 2u)) /
                                          menu_cpuUseSampleCount);

    /* A CPU cadence also provides a cheap repaint opportunity for the
     * retained Pattern value; no Pattern bitmap rescan occurs here. */
    if (!screensaver_isActive() &&
        (menu_cpuUseWidgetVisible() || menu_patStoreUseWidgetVisible() ||
         menu_busCompGrWidgetVisible()))
        menu_repaint();
}

/* -----------------------------------------------------------------------
** menu_pollPresetStatus — call from main loop each iteration.
**
** Checks if an async SD operation completed (preset_getStatus() ==
** PRESET_UPDATE_READY) and applies the post-load/save work that
** previously happened synchronously in the old blocking code.
**
** This replicates the natural delay the original LXR AVR/UART design
** provided: parameters arrive after the SD transfer completes, not
** before the function returns.
** ----------------------------------------------------------------------- */
void menu_pollPresetStatus(void)
{
    uint8_t retrySelectionAfterAck = 0;
    uint8_t retrySelectionLoadKit = 0;

    /*
     * Advance a background Bank Load before the Preset completion dispatch
     * (S082 C7/C10).
     *
     * What: one bounded orchestration phase per poll (decide Scene 17,
     * quiesce, build/switch, post the load, wait for acknowledgement).
     * Why: the request returns to the caller immediately; all card and
     * transport work must stay in this foreground service path.
     * Inputs: presetManager's background phase.
     * Outputs: Scene 17 state, a posted Bank Load, or AutoSave-yield release.
     * Accessors: main loop.
     * Affiliates: preset_tickBackgroundBankLoad(), preset_getStatus().
     */
    preset_tickBackgroundBankLoad();

    /*
     * Observe front-panel/MIDI transport before early-return-capable Menu work.
     * Input: accepted command and seq_isRunning(). Output: STOP enters and
     * START leaves on the first observing Menu poll. Why here: apply/retry
     * workers can return for many passes and must not starve transition.
     * Affiliates: transport owners and menu_updateNoPlaybackStorage().
    */
    menu_updateNoPlaybackStorage();

    /*
     * Publish Bank child progress before any worker below can return early.
     * Input: the filesystem cursor may have advanced in the preceding main-loop
     * filesystem_tick(). Output: only a changed `NN.` indicator is repainted;
     * unchanged children cost no LCD traffic. Why: filesystem progress and Menu
     * rendering are separate foreground phases, so the latter needs this
     * observer boundary to invalidate its frame. Affiliates:
     * menu_refreshBankChildProgress(), filesystem_tick(), and screensaver exit.
     */
    menu_refreshBankChildProgress();
    /*
     * Repaint the Scene row as background load children land (S082 P3 W4).
     * Before any worker below can return early; cheap when nothing changed.
     * Affiliates: menu_refreshBackgroundLoadSceneLeds().
     */
    menu_refreshBackgroundLoadSceneLeds();

    /*
     * Give a queued physical Load/Save exit priority over new browser work.
     * Input: a mode-button destination retained only while the previous owner
     * held menu_storageBusy. Output: invokes the ordinary page switch after
     * release, including its HCNAMES session finalization; an in-flight owner
     * remains untouched. Why: the user-visible exit is a durable intent, not
     * an input edge that may be dropped because a temporary file or index is
     * still closing. Affiliate: menu_switchPage() busy-path queue below.
     */
    menu_processPendingPageSwitch();

    /*
     * Complete an owed `kit` row restore once the filesystem falls idle.
     *
     * Input: menu_instrumentKitRestorePending together with a cursor that is
     * still resting on the `kit` row of an active nested Instrument Load.
     * Output: the snapshot restore is retried; the owed flag is left alone
     * here and cleared only when a restore is actually committed, so a restore
     * that still cannot run this pass is simply retried on the next one. Why:
     * the user may stop turning the moment they reach `kit`, so the restore
     * cannot depend on another detent arriving to carry it. This check
     * deliberately sits ahead of every tick function below because those
     * return early as soon as any one of them does work — in particular
     * preset_tickDrumsetApply(), whose Scene-switch quiet-gate can stay active
     * for seconds while a pattern keeps re-triggering the browsed voice, which
     * is exactly the condition under which this bug was reported. Placing the
     * retry here makes it unstarvable; since S090 the restore itself waits for
     * idle apply workers (preset_applyWorkersIdle()), so committing it here
     * cannot overlap one. menu_restoreInstrumentLoadTemp() is a no-op unless
     * the snapshot is valid and its type still matches, so an unusable
     * snapshot cannot spin. Morph mode is included through that function's
     * Morph branch. See S054_INST_RESTORE_FIX.md.
     */
    /* Replay a held Load/Save OK press once storage is idle (S097 P3 §11). */
    menu_loadSaveRetryOk();

    if (menu_instrumentKitRestorePending &&
        menu_instrumentLoadActive &&
        !menu_instrumentSaveMode &&
        menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_KIT &&
        preset_getStatus() == PRESET_IDLE &&
        !menu_storageBusy) {
        menu_restoreInstrumentLoadTemp();
    }

    /* Sound apply runs before globals because ALL/performance completion first
    ** installs loaded modulation routing, then starts any global apply that
    ** belongs to the container. Keep both paths one bounded unit per
    ** foreground pass. */
    if (menu_tickSoundApply())
        return;

    /*
     * Poll deferred Scene-slot commits outside the storage-busy path.
     *
     * Inputs: PERF Scene switching and runtime loads may leave instrument slots
     * pending until their old amp envelopes fall below the quiet threshold.
     * Output: one quiet slot can be committed per foreground pass even after the
     * load UI has been released; trigger-time force-apply remains handled in
     * MidiVoiceControl before individual notes fire.
     */
    if (!menu_soundApplyActive && preset_tickDrumsetApply())
        return;

    if (menu_tickInstrumentApply())
        return;

    if (menu_tickGlobalApply())
        return;

    if (menu_bootNoticeActive ||
        menu_bootNoticeBankFlag ||
        menu_bootNoticeSceneMask) {
        menu_drainAutosaveBootNotices();
        return;
    }

    if (menu_pendingAllStaleWarning) {
        /* ALL loads first finish kit/pattern/global application and allow the
        ** "Loading pattern" UI to settle. Only then show the stale-globals
        ** warning for the requested 2 seconds. */
        menu_pendingAllStaleWarning = 0u;
        menu_showStaleSettingsWarning(FS_STALE_WARNING_ALL);
        return;
    }

    if (menu_testResultActive &&
        (uint16_t)(time_sysTick - menu_testResultStart) >= MENU_TEST_RESULT_MS) {
        /*
         * End the nonblocking File/Dir result overlay.
         *
         * The storage operation is already complete; this timer only controls
         * how long the copied byte/Dir result remains on the LCD before the
         * ordinary test menu is repainted.
         */
        menu_testResultActive = 0u;
        if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE)
            menu_repaintAll();
        menu_testResultError = 0u;
    }

    if (menu_staleWarningActive) {
        if ((uint16_t)(time_sysTick - menu_staleWarningStart) >= MENU_STALE_WARNING_MS) {
            menu_staleWarningActive = 0;
            menu_storageBusy = 0;
            menu_repaintAll();
        } else {
            return;
        }
    }

    if (preset_getStatus() != PRESET_UPDATE_READY) {
        if (!screensaver_isActive() &&
            menu_lcdRefreshPending && lcd_queueFree() >= 72u) {
            menu_repaint();
        }
        /*
         * Do not dispatch a coalesced selection retry while the filesystem
         * facade is still executing somebody else's operation.
         *
         * Input: filesystem_status(), the authority on whether a new typed
         * request can be accepted at all. Output: the retry waits quietly and
         * fires once, on the first pass after the facade goes idle.
         *
         * Why this guard is required: menu_storageBusy and preset_getStatus()
         * only describe work *Menu* started. They are both clear while an
         * independent owner — most importantly the AutoSave writer, which
         * takes the facade for a full 34,768-byte A/B record after a Scene
         * Load marks thousands of bytes dirty — holds FS_STATUS_BUSY. Every
         * request Menu posts in that window is refused, and each refusal
         * re-arms menu_deferSelectionRequest, so this dispatcher used to
         * re-post the same doomed request on every single foreground pass for
         * as long as the other owner ran. That is a livelock, not a wait: it
         * burns the foreground at full rate, and because the Kit-entry retry
         * path returns before reaching any repaint, the LCD holds its last
         * frame throughout — the reported "frozen Load:[Kit] menu". Hardware
         * trace evidence: ~855 consecutive Kit-entry branch-A records with no
         * intervening progress, bracketed by an AutoSave admit and its
         * V/M/C/P/T completion. Root-caused in S054_KIT_LOAD_FREEZE_FIX.md.
         */
        if (menu_deferSelectionRequest &&
            preset_getStatus() == PRESET_IDLE &&
            !menu_storageBusy &&
            filesystem_status() != FS_STATUS_BUSY &&
            (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE)) {
            /*
             * A freely-scrolled nested Instrument number is not a top-level
             * Kit selection. Dispatch its one coalesced retry back to the typed
             * Instrument loader after `.hcindex` restoration; all other defer
             * reasons retain the existing top-level request path.
             */
            if (menu_instrumentLoadActive &&
                !menu_instrumentSaveMode &&
                menu_instrumentLoadSource == MENU_INSTRUMENT_SOURCE_POOL &&
                menu_saveOptions.state == SAVE_STATE_EDIT_PRESET_NR) {
                menu_instrumentLoadRequestSelection();
            } else if (menu_instrumentLoadActive) {
                /*
                 * Re-post a nested Instrument deferral to its own entry path
                 * (S082 review F6).
                 *
                 * What: any other deferral raised while nested Instrument
                 * Load/Save is open (HCNAMES seven-row read, typed index,
                 * a cancelled or stale read) resumes through menu_requestInstrumentEntryNames(),
                 * which skips the steps already complete.
                 * Why: the generic retry used the last top-level type, so a
                 * refused Instrument entry could be re-posted as, e.g., a Bank
                 * preview and the nested session never finished its entry.
                 * Inputs: nested mode flags. Outputs: one entry request.
                 * Affiliates: menu_requestInstrumentEntryNames(),
                 * menu_requestResidentNameScratch(), menu_prepareInstrumentLoadTemp().
                 */
                menu_requestInstrumentEntryNames();
            } else {
                menu_requestCurrentLoadSaveSelection(
                    menu_deferSelectionLoadKit);
            }
        }
        return;
    }

    if (!preset_getCompletedOk() &&
        !menu_completedOpIsTest(preset_getCompletedOp())) {
        /*
         * Failed OK/OW operations still return to the Load/Save type row.
         *
         * Ordinary filesystem failures used to collapse to PRESET_OP_NONE and
         * silently repaint/reset. Preserve the error from filesystem.c, but
         * reset the Load/Save cursor first whenever the busy flag proves the
         * user launched a command from OK/OW. Output after the overlay clears:
         * the pointer is back on the top row instead of stranded on OK or OW.
         * File/Dir test ops keep their detailed result branch below.
         */
        if (menu_loadSaveCommandActive) {
            /*
             * S082 P3 D46: a failed unlocked background Bank load that ends
             * off Load/Save finishes quietly: no Load/Save reset, no repaint
             * of another page, no error overlay. Playback stays where it is.
             * Affiliates: menu_finishBackgroundLoadCommandOffPage().
             */
            if (preset_getCompletedOp() == PRESET_OP_BANK_LOAD &&
                preset_backgroundBankLoadUnlocked() &&
                menu_activePage != LOAD_PAGE &&
                menu_activePage != SAVE_PAGE) {
                menu_finishBackgroundLoadCommandOffPage();
                preset_ackStatus();
                return;
            }
            filesystem_clearNameCache();
            menu_finishLoadSaveCommand();
        } else if (menu_storageBusy &&
            (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE)) {
            filesystem_clearNameCache();
            menu_resetSaveParameters();
        }
        menu_showFilesystemErrorOverlay();
        preset_ackStatus();
        return;
    }

    switch (preset_getCompletedOp()) {
    case PRESET_OP_KIT_LOAD:
    {
        uint8_t selection_stale = (uint8_t)(
            menu_selectionGenerationSnapshot != menu_selectionGeneration);

        if ((menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
            (!menu_isLoadSaveSelectionCurrent() || selection_stale)) {
            /*
             * The encoder selected a newer Kit number while this immutable
             * load was running. Still apply and record the Kit that really
             * committed, while the resident Kit index publishes the newer
             * desired row immediately and one retry is coalesced after the
             * bounded runtime apply drains. No per-load HCNAMES transaction
             * borrows that index.
             */
            menu_deferSelectionRequest = 1u;
            menu_deferSelectionLoadKit = 1u;
        }

        /*
         * Retain the full resident Kit identity for the Menu-exit write.
         *
         * Filesystem has atomically committed scene_t.kit for every Scene in
         * Preset's immutable request mask. That changes one Kit name and all
         * six Instrument source names per destination. Refresh the matching
         * Menu scratch block and accumulate the destination mask, but leave
         * HCNAMES and `/Kit/.hcindex` untouched until the user exits the shared
         * Kit/Instrument name session. Runtime apply can therefore begin
         * immediately without a root-file traversal and index reload.
         */
#if DEV_MODE_LOGGING
        /*
         * Witness a Kit Load that completes after Menu left Load:[Kit] (S082
         * review F5 evidence, 'h' KIT_LOAD_CONTEXT).
         *
         * What: one record when the committed Kit's Menu context (page/type)
         * no longer matches a Kit Load. Why: the Scene 2 Case-3 invalidation
         * followed a rapid all-pot spin with Kit loads and type changes; the
         * committed Kit's names are then accumulated into a name session the
         * user may already have left. Inputs: page, type, request mask.
         */
        if (menu_activePage != LOAD_PAGE ||
            (menu_saveOptions.what != SAVE_TYPE_KIT &&
             menu_saveOptions.what != SAVE_TYPE_KIT_MORPH) ||
            menu_instrumentLoadActive) {
            autosaveTrace_record(
                AUTOSAVE_TRACE_STAGE_HCNAMES_PROVENANCE,
                AUTOSAVE_TRACE_HCN_KIT_LOAD_CONTEXT,
                (uint32_t)menu_saveOptions.what |
                ((uint32_t)menu_activePage << 8u) |
                ((uint32_t)preset_getKitRequestSceneMask() << 16u));
        }
#endif
        menu_storageBusy = 1u;
        menu_refreshResidentNameScratchKit(
            preset_getKitRequestSceneMask());
        if (selection_stale || !menu_isLoadSaveSelectionCurrent())
            memset(preset_currentName, ' ', 8u);
        /* S097 P3: apply only what the Kit Load replaced. */
        menu_soundApplyLoadMask = preset_getKitRequestSceneMask();
        menu_startSoundApply(1u, 0u, 1u, 0u, 0u, 0u, 1u, 0u,
                             FS_STALE_WARNING_NONE);
        break;
    }

    case PRESET_OP_KIT_MORPH_LOAD:
    {
        uint8_t selection_stale = (uint8_t)(
            menu_selectionGenerationSnapshot != menu_selectionGeneration);

        if ((menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
            (!menu_isLoadSaveSelectionCurrent() || selection_stale)) {
            /* KitMrp also finishes the accepted endpoint apply and resident-
             * name read before the latest freely-scrolled number is posted. */
            menu_deferSelectionRequest = 1u;
            menu_deferSelectionLoadKit = 1u;
        }

        /*
         * KitMrp completion keeps the resident kit identity.
         *
         * The selected Kit/ directory has only been staged by filesystem.
         * Preset now copies same-type normal endpoint values into current morph
         * endpoints and drains the Morph worker without applying routing,
         * replacing types, or rebinding modulation targets.
         */
        menu_startKitMorphApply();
        break;
    }

    case PRESET_OP_SCENE_LOAD:
    {
        /*
         * Scene Load commits a complete embedded Kit image into each selected
         * resident Scene. The filesystem completion path has already copied
         * that image's Kit name, six Instrument names, and provenance into the
         * filesystem-owned identity block, and it has already handled the
         * Scene-name row. This Menu-side accumulation is the missing bridge
         * between that completed identity block and the existing deferred
         * HCNAMES writer: it records which committed Scene blocks need their
         * Kit-family rows rewritten when the shared Load/Save name session
         * exits.
         *
         * The mask is the immutable destination mask captured when the Scene
         * request was accepted, not the current encoder selection. Therefore
         * a user changing the selection while the asynchronous load runs
         * cannot cause the later HCNAMES write to serialize the wrong Scene.
         * This call performs no card I/O and creates no overlay or new cache;
         * menu_endResidentNameScratchSession() consumes the accumulated mask
         * through filesystem_requestUpdateResidentKitNames(). It is before the
         * selection-retry branch deliberately, so a deferred browser retry
         * cannot lose the identity of the load that actually committed.
         */
        menu_refreshResidentNameScratchKit(
            preset_getKitRequestSceneMask());
        if ((menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
            !menu_isLoadSaveSelectionCurrent()) {
            retrySelectionAfterAck = 1;
            retrySelectionLoadKit = 0;
            break;
        }

        /*
         * Scene Load completion applies the active Scene's runtime surface.
         *
         * filesystem.c already replaced selected resident SceneData atomically.
         * Menu now starts the same bounded sound-apply cursor used by Kit Load,
         * but also refreshes pattern/menu/global-facing Scene setting displays.
         * Inputs are retained SceneData; outputs are mixer routing, instrument
         * runtime cells, Morph images, and a repaint after the cursor drains.
         */
        {
            /*
             * Scene Load is an explicit OK/OW operation, unlike live Kit slot
             * browsing. When launched from Load/Save, resetSave returns the
             * cursor to the type row after the sound-apply cursor drains; boot
             * Scene Load passes 0 so early startup does not mutate menu state.
             */
            uint8_t reset_save =
                (uint8_t)(menu_activePage == LOAD_PAGE ||
                          menu_activePage == SAVE_PAGE);
            /* S097 P3: apply only what the Scene Load replaced. */
            menu_soundApplyLoadMask = preset_getKitRequestSceneMask();
            menu_startSoundApply(1u, reset_save, 1u, 0u, 1u, 0u, 1u, 0u,
                                 FS_STALE_WARNING_NONE);
        }
        break;
    }

    case PRESET_OP_BANK_LOAD:
    {
        /*
         * Bank Load completion: re-apply only a replaced active Scene (S25, S5).
         *
         * What: the shared Scene activation worker runs only when the active
         * Scene's content was loaded or emptied; otherwise the command goes
         * straight to its read-only index restore. A Merge that kept Scenes
         * re-marks the whole Bank so the AutoSave record describes the mixed
         * resident Bank under its new identity. The runtime empty-Bank fallback
         * ladder is gone: a Replace of an empty Bank empties the Bank (Q11).
         * Inputs: Preset request masks, active Scene, Scene 17 state.
         * Outputs: sound apply or final index restore; AutoSave marks.
         * Affiliates: menu_startSoundApply(),
         * menu_requestLoadCommandFinalIndexRestore(),
         * autosave_markResidentBankDirty(), bank_revalidateVoiceEditMasks().
         *
         * S082 P3 §5.10: an unlocked load never re-applies: the active Scene
         * is Scene 17, a kept Scene, or a loaded child the user switched to
         * after it completed (its activation already applied the loaded data);
         * a second activation would be audible. Off Load/Save the command
         * ends quietly (no Load/Save reset or repaint, no failure overlay,
         * D46); on the frozen screen it ends exactly as before (D7).
         * Inputs: + preset_backgroundBankLoadUnlocked(), menu_activePage.
         * Affiliates: + menu_finishBackgroundLoadCommandOffPage().
         */
        uint16_t replaced;
        uint8_t active;
        uint8_t active_replaced;
        uint8_t unlocked = preset_backgroundBankLoadUnlocked();
        uint8_t on_page = (uint8_t)(menu_activePage == LOAD_PAGE ||
                                    menu_activePage == SAVE_PAGE);

        if (on_page && !menu_isLoadSaveSelectionCurrent()) {
            retrySelectionAfterAck = 1;
            retrySelectionLoadKit = 0;
            break;
        }

        replaced = (uint16_t)(filesystem_lastBankLoadSceneMask() |
                              filesystem_lastBankLoadEmptyMask());
        active = scene_getActiveIndex();
        active_replaced = (uint8_t)(!unlocked && active < 16u &&
                                    (replaced & (uint16_t)(1u << active)));

        bank_revalidateVoiceEditMasks();

        if ((uint16_t)~replaced & 0xffffu)
            autosave_markResidentBankDirty();

        if (active_replaced) {
            uint8_t reset_save = on_page;
            menu_startSoundApply(1u, reset_save, 1u, 0u, 1u, 0u, 1u, 0u,
                                 FS_STALE_WARNING_NONE);
        } else {
            preset_ackStatus();
            if (!menu_requestLoadCommandFinalIndexRestore()) {
                if (menu_loadSaveCommandActive) {
                    if (unlocked && !on_page)
                        menu_finishBackgroundLoadCommandOffPage();
                    else
                        menu_finishLoadSaveCommand();
                } else {
                    menu_storageBusy = 0u;
                    menu_resetSaveParameters();
                    menu_repaintAll();
                }
            }
        }
        if (preset_bankLoadFailedSceneMask() != 0u && (!unlocked || on_page))
            menu_showFilesystemErrorOverlay();
        break;
    }

    case PRESET_OP_GLOBALS_LOAD:
    {
        fs_stale_warning_source_t stale_src = filesystem_takeStaleGlobalsWarning();
        menu_startGlobalApply((uint8_t)(menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE),
                              (uint8_t)(menu_activePage != LOAD_PAGE && menu_activePage != SAVE_PAGE));
        /*
         * settings.cfg has no legacy raw fallback warning. The stale-warning
         * path remains for .all compatibility, but standalone settings load
         * either applies keyed text or keeps defaults when the file is absent.
         */
        (void)stale_src;
        break;
    }

    case PRESET_OP_MORPH_LOAD:
        if ((menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
            !menu_isLoadSaveSelectionCurrent()) {
            retrySelectionAfterAck = 1;
            retrySelectionLoadKit = 1;
            break;
        }
        menu_normalizeSoundModTargets(parameters2);
        /*
         * Legacy morph-file load refreshes endpoint data. It must not call the
         * overall Morph bulk-set path because that would collapse distinct
         * per-voice Morph amounts. Rebuild from retained Scene values instead.
         */
        preset_rebuildMorph();
        menu_repaintAll();
        break;

    case PRESET_OP_NAME_LOAD:
        if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) {
            if (menu_isLoadSaveSelectionCurrent()) {
                preset_applyLoadedName();
                menu_repaintAll();
            } else {
                retrySelectionAfterAck = 1;
            }
        } else {
            preset_applyLoadedName();
        }
        break;

    case PRESET_OP_PATTERN_LOAD:
        pat_applyPatternSettingsToMenu(menu_getViewedPattern());
        pat_applyTrackSettingsToMenu(menu_getViewedPattern(),
                                     menu_getActiveVoice());
        if (!menu_requestLoadCommandFinalIndexRestore()) {
            if (menu_loadSaveCommandActive)
                menu_finishLoadSaveCommand();
            else {
                menu_storageBusy = 0u;
                menu_resetSaveParameters();
            }
        }
        break;

    case PRESET_OP_ALL_LOAD:
    {
        fs_stale_warning_source_t stale_src = filesystem_takeStaleGlobalsWarning();
        menu_normalizeSoundModTargets(parameter_values);
        menu_startSoundApply(0u, 1u, 1u, 1u, 1u, 0u, 1u,
                             (uint8_t)(stale_src == FS_STALE_WARNING_ALL),
                             stale_src);
        break;
    }

    case PRESET_OP_PERFORMANCE_LOAD:
        menu_normalizeSoundModTargets(parameter_values);
        menu_startSoundApply(0u, 1u, 1u, 0u, 1u, 1u, 1u, 0u,
                             FS_STALE_WARNING_NONE);
        break;

    case PRESET_OP_INSTRUMENT_LOAD:
    {
        uint8_t selection_stale = (uint8_t)(
            menu_selectionGenerationSnapshot != menu_selectionGeneration);

        if (selection_stale && menu_activePage == LOAD_PAGE &&
            menu_instrumentLoadActive && !menu_instrumentSaveMode) {
            /* The loaded payload is committed, but its coordinate is no longer
             * the displayed one; let the latest desired row win next. */
            menu_deferSelectionRequest = 1u;
            menu_deferSelectionLoadKit = 1u;
        }

        /*
         * Track whether the resident slot still matches the `kit` snapshot.
         *
         * Since S090 every completion here is a root-pool load: the `kit`
         * restore is committed from RAM by menu_restoreInstrumentLoadTemp()
         * and never passes through this completion. A successful pool load
         * therefore always makes a restore owed; a failed one never reaches
         * this case (the early failure return above), so whatever was owed
         * before it stays owed. Affiliate: the owed-state declaration.
         */
        if (preset_getCompletedOk())
            menu_instrumentKitRestorePending = 1u;

        /*
         * Single Instrument load completion.
         *
         * Inputs: Preset request slot retained when the Instrument/ file load
         * was posted. Output: only that slot is applied through Preset's
         * one-slot cursor. This must not call menu_startSoundApply(), because
         * that path is intentionally a whole-Kit/Scene apply operation. A
         * root-pool load replaces retained Instrument data, so its committed
         * payload is marked for AutoSave (the third argument, 1).
         */
        menu_startInstrumentApply(preset_getRequestScene(),
                                  preset_getRequestSlot(),
                                  1u);
        menu_refreshLoadSceneLeds();
        break;
    }

    case PRESET_OP_INSTRUMENT_MORPH_LOAD:
        if (menu_selectionGenerationSnapshot != menu_selectionGeneration &&
            menu_activePage == LOAD_PAGE && menu_instrumentLoadActive &&
            !menu_instrumentSaveMode) {
            menu_deferSelectionRequest = 1u;
            menu_deferSelectionLoadKit = 1u;
        }
        /*
         * Single InstrumentMrp completion.
         *
         * Inputs: the destination Scene/slot retained when the Instrument/ file
         * load was posted. Output: only that slot's morph endpoint is updated,
         * and only if the staged type still matches the resident slot type.
         */
        /*
         * A pool Morph preview leaves the slot's Morph endpoints differing
         * from the reversible InstrumentMrp snapshot, so the `kit` row owes a
         * restore for exactly the same reason the normal path does. Morph mode
         * shares the owed flag because only one nested Instrument session — and
         * therefore only one snapshot — can be open at a time.
         */
        if (preset_getCompletedOk())
            menu_instrumentKitRestorePending = 1u;
        menu_startInstrumentMorphApply(preset_getRequestScene(),
                                       preset_getRequestSlot());
        menu_refreshLoadSceneLeds();
        break;

    case PRESET_OP_TEST_SCAN:
        /*
         * Root File/Dir scan completion.
         *
         * Clamp the browser index to the newly scanned cache and repaint the
         * exact-case display names. No preset state is applied because this is
         * only the asyncfatfs test browser surface. Failed scans use the same
         * ERR overlay as failed opens so temporary storage diagnostics never
         * fail silently.
         */
        menu_storageBusy = 0u;
        if (!preset_getCompletedOk()) {
            menu_testResultError = 1u;
            menu_testResultActive = 1u;
            menu_testResultStart = time_sysTick;
            menu_repaintAll();
            break;
        }
        if ((menu_saveOptions.what == SAVE_TYPE_FILE ||
             menu_saveOptions.what == SAVE_TYPE_DIR) &&
            menu_currentPresetNr[menu_saveOptions.what] >=
                menu_testObjectCount(menu_saveOptions.what)) {
            uint8_t count = menu_testObjectCount(menu_saveOptions.what);
            menu_currentPresetNr[menu_saveOptions.what] =
                (count == 0u) ? 0u : (uint16_t)(count - 1u);
        }
        menu_repaintAll();
        break;

    case PRESET_OP_TEST_FILE_LOAD:
    case PRESET_OP_TEST_DIR_LOAD:
    case PRESET_OP_TEST_FILE_SAVE:
    case PRESET_OP_TEST_DIR_SAVE:
    {
        const uint8_t *bytes = filesystem_testResultBytes();
        uint8_t completed_ok = preset_getCompletedOk();

        /*
         * Snapshot the filesystem test result for a timed LCD overlay.
         *
         * The result storage in filesystem.c is reused by later requests, so
         * Menu copies it before acking Preset. The overlay is Menu-owned and
         * expires by wall-clock tick without blocking audio or filesystem
         * polling. Failed test operations deliberately keep their op identity
         * through Preset so this branch can show ERR instead of silently
         * repainting the browser.
         */
        menu_storageBusy = 0u;
        menu_testResultError = (uint8_t)!completed_ok;
        menu_testResultKind = completed_ok ? filesystem_testResultKind()
                                           : FS_TEST_RESULT_BYTES_READY;
        memcpy(menu_testResultBytes, bytes, FS_TEST_RESULT_BYTES);
        memset(menu_testResultName, 0, sizeof(menu_testResultName));
        strncpy(menu_testResultName, filesystem_testResultName(),
                FS_TEST_NAME_MAX);
        menu_testResultActive = 1u;
        menu_testResultStart = time_sysTick;
        if (menu_loadSaveCommandActive)
            menu_finishLoadSaveCommand();
        if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) {
            /*
             * File/Dir diagnostic load/save commands are launched from the
             * same OK/OW confirmation row as product loads and saves. The
             * timed result overlay is preserved, but the underlying
             * SaveOptions state is restored immediately so the next repaint
             * gives a visible completion cue on the type row.
             */
            filesystem_clearNameCache();
            menu_instrumentLoadActive = 0u;
            menu_instrumentSaveMode = 0u;
            editModeActive = 1u;
            menu_saveOptions.state = SAVE_STATE_EDIT_TYPE;
        }
        menu_repaintAll();
        break;
    }

    case PRESET_OP_INSTRUMENT_SAVE:
    case PRESET_OP_INSTRUMENT_MORPH_SAVE:
    {
        uint8_t source_scene = preset_getRequestScene();
        uint8_t source_slot = (uint8_t)preset_getRequestSlot();

        /*
         * Complete Instrument Save through the deferred name session.
         *
         * The normal save has already committed the edited source name into
         * resident Scene metadata and refreshed the typed `.hcindex`; Morph
         * Save preserves identity. Normal Save updates the matching scratch row
         * and dirty Scene bit without opening HCNAMES. Nested Save then returns
         * to the top-level Kit row; that menu transition may load `/Kit/.hcindex`
         * but the root resident-name file is written only when the combined
         * Kit/Instrument session is actually exited.
         */
        if (preset_getCompletedOp() == PRESET_OP_INSTRUMENT_SAVE &&
            source_scene < 16u) {
            menu_refreshResidentNameScratchInstrument(
                (uint16_t)(1u << source_scene), source_slot);
        }
        if (menu_loadSaveCommandActive)
            menu_finishLoadSaveCommand();
        else {
            menu_resetSaveParameters();
            menu_storageBusy = 0u;
        }
        menu_requestCurrentLoadSaveSelection(0u);
        if (!menu_storageBusy)
            menu_repaintAll();
        break;
    }

    case PRESET_OP_KIT_SAVE:
    case PRESET_OP_KIT_MORPH_SAVE:
    {
        uint8_t source_scene = preset_getRequestScene();

        /*
         * Complete Kit Save in the deferred resident-name session.
         *
         * filesystem.c has already written the physical Kit directory,
         * rescanned `/Kit/`, and flushed the complete `/Kit/.hcindex` before
         * Preset published this completion. Copy the saved library row into
         * the existing UI buffer. For normal Save, reaffirm the resident Kit
         * name from that durable index row, then refresh the seven-name scratch
         * and mark its Scene dirty without opening HCNAMES. Hardware showed
         * the correct source Scene's six
         * Instrument rows changing while its Kit row remained blank, proving
         * the mask/update path was correct and the resident Kit identity was
         * the missing input. KitMrp Save preserves resident identity and does
         * not mark the session dirty. The single HCNAMES rewrite happens only
         * when the Kit/Instrument menu family is exited.
         */
        menu_refreshSavedLibraryName(preset_getCompletedOp());
        if (preset_getCompletedOp() == PRESET_OP_KIT_SAVE &&
            source_scene < SCENE_COUNT) {
            filesystem_setIdentityName(FS_IDENTITY_KIT_ROW,
                                       preset_currentName);
            menu_refreshResidentNameScratchKit(
                (uint16_t)(1u << source_scene));
        }
        if (menu_loadSaveCommandActive)
            menu_finishLoadSaveCommand();
        else {
            menu_resetSaveParameters();
            menu_storageBusy = 0u;
        }
        menu_repaintAll();
        break;
    }

    case PRESET_OP_SCENE_SAVE:
    case PRESET_OP_BANK_SAVE:
    case PRESET_OP_GLOBALS_SAVE:
    case PRESET_OP_PATTERN_SAVE:
    case PRESET_OP_ALL_SAVE:
    case PRESET_OP_PERFORMANCE_SAVE:
        /*
         * Save completion cleanup.
         *
         * The remaining save families share the existing busy-state and Save
         * UI reset path. Instrument and Kit saves are handled above because
         * their completion must serialize affected resident-name rows before
         * releasing storage input.
        */
        menu_storageBusy = 0u;
        if (preset_getCompletedOp() == PRESET_OP_SCENE_SAVE ||
            preset_getCompletedOp() == PRESET_OP_BANK_SAVE ||
            preset_getCompletedOp() == PRESET_OP_PATTERN_SAVE) {
            /*
             * The filesystem callback is intentionally delayed until the
             * directory rescan and `.hcindex` rewrite are complete. Keep that
             * fresh cache alive, copy its current slot into the Save editor's
             * display buffer, and then reset/repaint without changing type or
             * slot. Other save families still dispose their unrelated cache.
             */
            menu_refreshSavedLibraryName(preset_getCompletedOp());
        } else {
            filesystem_clearNameCache();
        }
        if (menu_loadSaveCommandActive)
            menu_finishLoadSaveCommand();
        else
            menu_resetSaveParameters();
        break;

    default:
        if (menu_loadSaveCommandActive) {
            menu_finishLoadSaveCommand();
        } else if (menu_storageBusy) {
            menu_storageBusy = 0;
            menu_resetSaveParameters();
        } else if (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) {
            if (menu_isLoadSaveSelectionCurrent()) {
                menu_repaintAll();
            } else {
                retrySelectionAfterAck = 1;
            }
        }
        break;
    }

    preset_ackStatus();
    if (retrySelectionAfterAck) {
        menu_requestCurrentLoadSaveSelection(retrySelectionLoadKit);
    }
}

/* -----------------------------------------------------------------------
** menu_switchSubPage — exact port of original toggle logic
** ----------------------------------------------------------------------- */
void menu_switchSubPage(uint8_t subPageNr)
{
    lockPotentiometerFetch();
    editModeActive = 0;

    uint8_t activeParameter = menuIndex & MASK_PARAMETER;
    uint8_t activePage      = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);

    if (menu_activePage == EFFECT_PAGE) {
        /* Effect SELECT presses choose/cycle menuEffects screens. */
        uint8_t sub_page = activePage;
        uint8_t column = activeParameter;

        if (menuEffects_selectPressed(subPageNr, &sub_page, &column))
            menuIndex = (uint8_t)((sub_page << PAGE_SHIFT) | column);
        menu_endlessPotMappingChanged();
        return;
    }

    if (menu_isVoicePage(menu_activePage)) {
        /*
         * Voice SELECT buttons choose a sub-page and cycle its four-parameter screens.
         *
         * Inputs: subPageNr is the pressed SELECT button in VOICE mode. Output:
         * pressing a different SELECT button switches to that sub-page and
         * resets its screen to the first four parameters; pressing the same
         * SELECT button advances to the next four-parameter screen that
         * contains any selectable parameter, or loops back to the first when
         * no later screen contains one. The screen memory is per sub-page and
         * is not cleared by voice/mode changes.
         */
        if (subPageNr >= NUM_SUB_PAGES)
            subPageNr = 0u;
        if (activePage >= NUM_SUB_PAGES)
            activePage = subPageNr;
        if (subPageNr == activePage) {
            uint8_t screen = menu_voiceSubPageScreen[activePage];
            if (screen >= menu_voiceSubPageScreenCount(activePage) ||
                !menu_voiceSubPageScreenExists(activePage, screen)) {
                screen = 0u;
            }
            if (menu_voiceSubPageScreenExists(activePage,
                                              (uint8_t)(screen + 1u)))
                screen++;
            else
                screen = 0u;
            menu_voiceSubPageScreen[activePage] = screen;
            activeParameter =
                menu_voiceFirstSelectableColumn(activePage, screen);
        } else {
            activePage = subPageNr;
            menu_voiceSubPageScreen[activePage] = 0u;
            activeParameter =
                menu_voiceFirstSelectableColumn(activePage, 0u);
        }

        menuIndex = (uint8_t)((activePage << PAGE_SHIFT) | activeParameter);
        menu_endlessPotMappingChanged();
        va_underlineSuppressed = 0u;
        va_refreshAutomationLeds();
        return;
    }

    if (subPageNr == activePage) {
        /* toggle between 1st and 2nd half of this sub-page */
        if (activeParameter < 4) {
            if (has2ndPage(activePage))
                activeParameter = 4;
            else if (menu_activePage == MENU_MIDI_PAGE) {
                /*
                 * S080 P2: a global sub-page with no second half (scd/qcd/qac)
                 * advances to the next populated sub-page (the compressor
                 * page) instead of jumping back to sub-page 0, so the MODE
                 * MENU re-press cycle still reaches every settings screen.
                 * After the last populated sub-page it wraps to 0 as before.
                 */
                menu_cell_t nextCell =
                    menu_resolveCell((uint8_t)(activePage + 1u), 0u);
                if (activePage < NUM_SUB_PAGES-1 &&
                    !menu_cellIsEmpty(&nextCell))
                    activePage++;
                else
                    activePage = 0;
                activeParameter = 0;
            }
        } else {
            if (menu_activePage == MENU_MIDI_PAGE) {
                menu_cell_t nextCell =
                    menu_resolveCell((uint8_t)(activePage + 1u), 0u);
                if (activePage < NUM_SUB_PAGES-1 &&
                    !menu_cellIsEmpty(&nextCell))
                    activePage++;
                else
                    activePage = 0;
            }
            activeParameter = 0;
        }
    } else {
        activePage = subPageNr;
        if (activeParameter > 3 && has2ndPage(activePage))
            activeParameter = 4;
        else
            activeParameter = 0;
    }

    menuIndex = (uint8_t)((activePage << PAGE_SHIFT) | activeParameter);
    menu_endlessPotMappingChanged();
    va_refreshAutomationLeds();
}

/* -----------------------------------------------------------------------
** menu_resetActiveParameter — exact port
** ----------------------------------------------------------------------- */
void menu_resetActiveParameter(void)
{
    uint8_t activePage = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    if (menu_activePage == EFFECT_PAGE) {
        uint8_t sub_page = activePage;
        uint8_t column = menuIndex & MASK_PARAMETER;

        /* Repair the Effect cursor after registry/layout changes. */
        menuEffects_repairCursor(&sub_page, &column);
        menuIndex = (uint8_t)((sub_page << PAGE_SHIFT) | column);
        /* S074: a type may own the SELECT row (CrumpBit's data lines). */
        menuEffects_renderSelectLeds(sub_page);
        return;
    }
    if (menu_isVoicePage(menu_activePage)) {
        /*
         * Repair a remembered voice screen after instrument/page changes.
         *
         * Inputs: current SELECT sub-page and its remembered screen. Output:
         * when an instrument swap leaves that screen empty, fall back to the
         * first screen, which every voice sub-page is expected to define.
         * The sub-page guard covers cross-mode entry where menuIndex may still
         * hold a non-voice sub-page value; repairing it here keeps later
         * display and knob paths on the first valid voice screen.
         */
        if (activePage >= NUM_SUB_PAGES)
            activePage = 0u;
        if (!menu_voiceSubPageScreenExists(activePage,
                                           menu_voiceSubPageScreen[activePage]))
            menu_voiceSubPageScreen[activePage] = 0u;
        menuIndex = (uint8_t)(
            (activePage << PAGE_SHIFT) |
            menu_voiceFirstSelectableColumn(activePage,
                                            menu_voiceSubPageScreen[activePage]));
        return;
    }
    if (!has2ndPage(activePage))
        menuIndex &= (uint8_t)(~MASK_PARAMETER);
}

/*
 * Enter the frozen Load:[Bank] screen during an unlocked load
 * (S082 P3 W2, D49).
 *
 * What: shows the Bank Load page exactly as the background load presents it:
 * top-level Bank type with the bracketed type field (`Load:[Bank    ]`), the
 * loading slot, the captured Bank name and the live `NN.` progress; SEQ LEDs
 * as PERF. Nothing is requested, reset or reloaded.
 * Why: the normal Load entry resets the Load/Save state and posts a browser
 * request, which would change the screen and fight the busy card. The
 * command is still active, so every Load/Save input stays dropped by the
 * existing gates (no cursor, no encoder, no pots, no SEQ, no COPY).
 * Inputs: preset_getRequestSlot() (the loading Bank slot).
 * Outputs: menu_activePage = LOAD_PAGE and the Bank Load state; Scene LEDs.
 * Accessors: menu_switchPage(LOAD_PAGE) while
 * preset_backgroundBankLoadUnlocked().
 * Affiliates: menu_loadSaveEnterTopAt() (the state it mirrors),
 * filesystem_bankLoadDisplayName(), menu_refreshLoadSceneLeds().
 */
static void menu_enterFrozenBankLoadPage(void)
{
    menu_activePage = LOAD_PAGE;
    menu_instrumentLoadActive = 0u;
    menu_instrumentSaveMode = 0u;
    menu_saveOptions.what = SAVE_TYPE_BANK;
    menu_saveOptions.state = SAVE_STATE_EDIT_TYPE;
    editModeActive = 1u;
    menu_currentPresetNr[SAVE_TYPE_BANK] = preset_getRequestSlot();
    menu_bankUiFlags = 0u;
    led_setValue(0u, LED_COPY);
    lockPotentiometerFetch();
    menu_refreshLoadSceneLeds();
}

/* -----------------------------------------------------------------------
** menu_switchPage — exact port (sequencer/LED calls stubbed where needed)
** ----------------------------------------------------------------------- */
void menu_switchPage(uint8_t pageNr)
{
    uint8_t end_resident_name_session;
    uint8_t old_page = menu_activePage;
    uint8_t was_voice_page = menu_isVoicePage(menu_activePage);

    /*
     * Background Bank load gates (S082 P1 R7; S082 P3 W2, D38).
     *
     * What: while the load is locked (phases 1-4, 6, stopped loads) every
     * page request is dropped, as in P1. While it is unlocked, page switches
     * run immediately and are never queued; a Load/Save request while the
     * frozen Load:[Bank] screen is already shown does nothing (no Load/Save
     * toggle, D49).
     * Why: the P3 panel is free except for Load/Save itself; the queued-exit
     * mechanism below exists for short Load/Save transactions and would hold
     * every page change until the end of the load.
     * Inputs: preset_backgroundBankLoadLocked()/Unlocked(), pageNr,
     * menu_activePage. Outputs: none (drop) or fall through.
     * Affiliates: handleModeButtons(), menu_enterFrozenBankLoadPage().
     */
    if (preset_backgroundBankLoadLocked())
        return;
    /*
     * A page or mode change cancels Learn (S083 MIDI_SPEC 6.3). A
     * MIDI-started Bank load cancels it itself in
     * menu_backgroundBankLoadUiBegin(), because it does not change page when
     * Load/Save is already shown (assessment F-5).
     */
    if (pageNr != menu_activePage)
        midiLearn_cancel();
    if (preset_backgroundBankLoadUnlocked() && pageNr == LOAD_PAGE &&
        menu_activePage == LOAD_PAGE)
        return;
    if ((menu_storageBusy || preset_getStatus() != PRESET_IDLE) &&
        !preset_backgroundBankLoadUnlocked()) {
        /*
         * Retain every genuine physical exit requested during busy work.
         * Inputs: a requested page while Load/Save owns a filesystem/apply
         * transaction. Output: the one-byte slot stores the latest non-Load
         * destination plus one, without mutating the active page or in-flight
         * request.
         * Why: pressing any mode button is the normal way to leave Load/Save;
         * dropping that edge leaves the exit path and its required cleanup
         * unstarted. A Load target is the existing Load-to-Save toggle, not an
         * exit, and deliberately remains unavailable until the owner releases.
         * Affiliate: menu_processPendingPageSwitch() at the next safe poll.
         */
        if ((menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
            pageNr != LOAD_PAGE) {
            /* Invalidate any live browser completion before the queued exit. */
            if (menu_pendingPageSwitch == MENU_PENDING_PAGE_NONE)
                menu_selectionGeneration++;
            menu_pendingPageSwitch = (uint8_t)(pageNr + 1u);
        }
        return;
    }

    /*
     * Leaving or re-entering a Menu context invalidates the variable-length
     * STEP automation cursor. Inputs: the requested physical page. Output:
     * only transient automation navigation state is reset; PatternData and
     * the selected step remain unchanged. Affiliate: menu_showStepEditPage()
     * re-enables the custom page explicitly when appropriate.
     */
    /*
     * S104 P1: DJ mode lives on PERFORMANCE_PAGE only. A real switch to any
     * other page (a MIDI-origin Bank load, the chain editor, a mode press)
     * ends it; PERF re-entries (the PERF SHIFT release) keep it. Placed
     * after the busy/queued-exit returns, so only a page change that happens
     * closes it.
     */
    if (pageNr != PERFORMANCE_PAGE)
        menu_djActive = 0u;
    menu_stepAutomationReset();

    /*
     * A real page switch abandons the Effect-page voice mix overlay without
     * restoring the Effect page (S075 F2-F). The user chose the destination;
     * the later TRACK release therefore has nothing left to restore. Because
     * the overlay did not call menuEffects_leave(), do that when leaving FX.
     */
    if (menu_fxVoiceMixOverlay.flags & MENU_FX_OVERLAY_ACTIVE) {
        menu_fxVoiceMixOverlay.flags = 0u;
        if (pageNr != EFFECT_PAGE)
            menuEffects_leave();
    }

    /*
     * S078 P2 §B: the shared overlay state is reset on either boundary that
     * can end a held-step overlay - leaving a voice page (VOICE overlay) or
     * leaving SEQ_PAGE (STEP overlay). The original voice-only test missed
     * the SEQ_PAGE exit, so a STEP overlay could survive a mode change.
     */
    if ((was_voice_page && !menu_isVoicePage(pageNr)) ||
        (menu_activePage == SEQ_PAGE && pageNr != SEQ_PAGE) ||
        /* S106 P8: the Generator page's held view ends with the page. */
        (menu_activePage == GENERATOR_PAGE && pageNr != GENERATOR_PAGE))
        va_resetOverlay();

    /* Leaving the Effect page discards an open type candidate and Morph view. */
    if (menu_activePage == EFFECT_PAGE && pageNr != EFFECT_PAGE)
        menuEffects_leave();

    /*
     * Capture the old context before page mutation. Pressing the Load/Save
     * mode button toggles LOAD_PAGE/SAVE_PAGE through pageNr==LOAD_PAGE and
     * keeps the shared name session. Any other page target is the physical
     * exit boundary that must flush accumulated resident names once.
     *
     * What: the predicate now also admits a root Scene Load session. Its
     * completion accumulated menu_residentNameDirtySceneMask, but its
     * menu_saveOptions.what is SAVE_TYPE_SCENE, so the Kit-family type checks
     * alone never matched and the mask was silently dropped on exit.
     * Why: a nonzero mask means committed Scene payloads replaced resident Kit
     * and Instrument identities that still need their one deferred HCNAMES
     * rewrite; without this clause the Scene row changes while its Kit row and
     * six Instrument rows stay stale.
     * Inputs: the pre-switch menu_activePage, menu_saveOptions, and
     * menu_residentNameDirtySceneMask values, evaluated before any page
     * mutation below.
     * Outputs: end_resident_name_session, which posts exactly one
     * menu_endResidentNameScratchSession() call after the page mutation. The
     * deferred busy exit reenters here through menu_processPendingPageSwitch()
     * and sees the same condition.
     * Affiliates: menu_endResidentNameScratchSession(),
     * filesystem_requestUpdateResidentKitNames(),
     * menu_residentNameScratchFlushComplete(), and
     * menu_processPendingPageSwitch().
     */
    end_resident_name_session = (uint8_t)(
        (menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
        (menu_instrumentLoadActive ||
         menu_saveOptions.what == SAVE_TYPE_KIT ||
         menu_saveOptions.what == SAVE_TYPE_KIT_MORPH ||
         menu_residentNameDirtySceneMask != 0u) &&
        pageNr != LOAD_PAGE);

    if ((menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE) &&
        pageNr != LOAD_PAGE) {
        /* The page transition is a coordinate boundary for all callbacks. */
        menu_selectionGeneration++;
        /* Leaving Load/Save disposes a running Bank preview (scroll rule). */
        filesystem_cancelScanBankScenes();
        /*
         * Leaving the Load/Save surface disposes the shared browser names.
         * This covers top-level Kit/Scene/Bank exits as well as nested
         * Instrument exits; a later entry must reload the appropriate index
         * rather than inheriting names from the page that was left.
         */
        filesystem_clearNameCache();
        /*
         * Leaving Load/Save ends COPY and both Merge flags (S082 P0, B2.14).
         *
         * What: force-release any held Bank-page COPY gesture, clear Merge
         * and COPY flags, and turn off LED_COPY. Why: the Q3/Q13 retention
         * boundaries — no Bank-page state survives a page exit. Affiliates:
         * menu_bankCopyForceRelease(), menu_resetLoadSaveSceneSelection().
         */
        menu_bankCopyForceRelease();
        menu_bankUiFlags = 0u;
        led_setValue(0u, LED_COPY);
    }
    if (menu_instrumentLoadActive) {
        filesystem_clearNameCache();
        menu_instrumentLoadActive = 0u;
        menu_instrumentSaveMode = 0u;
    }

    led_clearSequencerLeds();

    switch (pageNr) {
    case MENU_MIDI_PAGE: {
        menu_instrumentLoadActive = 0u;
        uint8_t toggle = (menu_activePage == MENU_MIDI_PAGE);
        menu_setVoiceModeShowMorph(0u);
        menu_activePage = MENU_MIDI_PAGE;
        editModeActive = 0;
        lockPotentiometerFetch();
        if (toggle) {
            menu_switchSubPage(menu_getSubPage());
        } else {
            /* Entering globals from a different mode (voice / seq / etc).
            ** menuIndex's sub-page bits carry whatever sub-page the user was
            ** on in the previous mode. Voice sub-pages and global sub-pages
            ** are unrelated — landing on global sub-page 2 because the user
            ** was on voice AEG (sub-page 2) shows a non-existent page.
            ** Reset menuIndex so we always enter globals at sub-page 0. */
            menuIndex = 0;

            /*
             * Snapshot Pattern pool occupancy once on Global entry.
             *
             * What: retain the active Scene's backed bitmap usage for this
             * settings session. Why: Global access is a diagnostic read-only
             * surface; a single bounded scan avoids periodic Pattern work and
             * keeps the displayed value stable while the page is open. Inputs:
             * seq_activePattern and PatternData's resident bitmap. Output:
             * menu_patStoreUsePercent is 0..99. Affiliate: pat_poolUsagePercent().
             */
            menu_patStoreUsePercent =
                pat_poolUsagePercent(seq_activePattern);
        }
        break; }

    case PERFORMANCE_PAGE:
    case PATTERN_SETTINGS_PAGE:
    case SEQ_PAGE:
        menu_instrumentLoadActive = 0u;
        menu_setVoiceModeShowMorph(0u);
        menu_activePage = pageNr;
        editModeActive = 0;
        lockPotentiometerFetch();
        if (pageNr == PERFORMANCE_PAGE) {
            /* S075: refresh PERF `fxm` after Effect/copy/clear changes. */
            preset_syncEffectMorphMirror();
            /*
             * PERF-page morph automation-presence search (S077 P6).
             *
             * What: a fresh PERF entry restarts the seven-track search in
             * PERF mode (empty masks, track cursor at 0). Why: the shared
             * va_search* bytes may still hold a completed VOICE or Effect
             * result, which would underline the wrong PERF names.
             * menu_activePage is already set above because
             * va_searchRestart() selects the scan geometry from the page.
             * Affiliates: va_searchRestart(), va_scanService(),
             * menu_applyPerfMarkers().
             */
            va_searchRestart();
        }
        if (pageNr == SEQ_PAGE) {
            /*
             * STEP mode's front page is a track-settings view.
             *
             * menu_switchPage() repaints before returning, so the PatternData
             * values must be copied into parameter_values here, not only in the
             * button-layer LED refresh that runs after the page switch. If this
             * sync happens after repaint, the LCD appears one voice-button
             * press behind even though menu_activeVoice is already correct.
             */
            pat_applyTrackSettingsToMenu(menu_getViewedPattern(), menu_getActiveVoice());
            /*
             * STEP track-settings automation-presence search (S078 P3).
             *
             * What: entering SEQ_PAGE from any other page restarts the search
             * in SEQ geometry (active track; menu_activePage is already
             * SEQ_PAGE, which va_searchRestart() requires). Why: the shared
             * va_search* bytes may hold a completed VOICE, Effect, or PERF
             * result. A VOICE result for the same Pattern and track would
             * even pass va_scanService()'s mismatch test, which a completed
             * search never reaches anyway, so the `len`/`scl`/`shf` bits would
             * never be filled. The old_page guard keeps re-entries from
             * SEQ_PAGE (SHIFT release -> buttonHandler_enterSeqModeStepMode(),
             * STEP TRACK presses) from blanking valid underlines for a
             * 32-pass rescan. Inputs: old_page, menu_shownPattern,
             * menu_activeVoice. Output: va_search* reset. Affiliates:
             * va_searchRestart(), va_scanService(), sa_applyTrackMarkers(),
             * menu_enterStepTrackAutomationOverlay().
             */
            if (old_page != SEQ_PAGE)
                va_searchRestart();
        }
        break;

    case EFFECT_PAGE: {
        uint8_t sub_page;
        uint8_t column;

        /* Enter Effect at SELECT 1 `typ`; repeated entry toggles its screen. */
        menu_instrumentLoadActive = 0u;
        menu_setVoiceModeShowMorph(0u);
        if (menu_activePage == EFFECT_PAGE)
            menuEffects_toggleFirstScreen(&sub_page, &column);
        else
            menuEffects_enter(&sub_page, &column);
        menuEffects_setShowMorph(buttonHandler_getShift());
        menu_activePage = EFFECT_PAGE;
        /*
         * Effect-page automation-presence search (S074).
         *
         * What: a fresh entry restarts the search shared with the VOICE pages
         * in Effect mode (seven-track cursor from track 0, empty masks). Why:
         * the shared va_search* bytes may still hold a completed VOICE result,
         * which would mark the wrong Effect names. The restart runs after
         * menu_activePage is set because va_searchRestart() selects the scan
         * geometry from the page. A repeated SHIFT+PERF (screen toggle,
         * old_page == EFFECT_PAGE) keeps the running search. Input: old_page
         * (captured at the top of menu_switchPage()). Output: a restarted
         * search that va_scanService() completes and repaints. Affiliates:
         * va_searchRestart(), menuEffects_enter(),
         * menu_serviceRuntimeWidgets().
         */
        if (old_page != EFFECT_PAGE)
            va_searchRestart();
        editModeActive = 0u;
        lockPotentiometerFetch();
        menuIndex = (uint8_t)((sub_page << PAGE_SHIFT) | column);
        break; }

    case LOAD_PAGE:
        menu_setVoiceModeShowMorph(0u);
        /* S082 P3 W2: during an unlocked load only the frozen Bank screen. */
        if (preset_backgroundBankLoadUnlocked()) {
            menu_enterFrozenBankLoadPage();
            break;
        }
        if (menu_activePage == LOAD_PAGE) {
            menu_activePage = SAVE_PAGE;
            menu_instrumentLoadActive = 0u;
        } else {
            menu_activePage = LOAD_PAGE;
            /* Reset Kit targets on each fresh Load entry. The active Scene is
             * always selected so a current one-Scene build and future banks
             * share the same non-empty request invariant.
             *
             * S082 C3: with Scene 17 active the default bit is its home
             * Scene, because the Load mask is 16-bit and Kit/Scene/Pattern
             * loads never target Scene 17 (S082 P1 D18). Bank pages override
             * this default to 0xFFFF below (B2.4). */
            menu_kitLoadSceneMask =
                (uint16_t)(1u << scene_backgroundHomeIndex());
        }
        /* Load/Save page toggles are type transitions, so reload on entry.
         * Bank pages override the Kit scene mask above to 0xFFFF (B2.4). */
        filesystem_clearNameCache();
        menu_resetSaveParameters();
        menu_requestCurrentLoadSaveSelection(0);
        menu_refreshLoadSceneLeds();
        break;

    default: /* voice pages */
        menu_instrumentLoadActive = 0u;
        if (pageNr > VOICE7_PAGE)
            menu_setVoiceModeShowMorph(0u);
        menu_activePage = pageNr;
        if (!was_voice_page || old_page != pageNr) {
            va_resetOverlay();
            va_searchRestart();
        }
        if (pageNr < 7)
            menu_setActiveVoice(pageNr);
        editModeActive = 0;
        lockPotentiometerFetch();
        {
            /*
             * Entering a voice page also changes the active Pattern track view.
             *
             * Menu owns active voice/page state, ledHandler owns the physical
             * step/bar LEDs, and PatternData owns track edit parameters.
             * The old parser query has been replaced by those direct calls.
             *
             * Inputs: active voice from Menu and shown pattern from Menu.
             * Output: visible sequencer LEDs and track-scoped parameter_values
             * match the newly selected voice.
             */
            uint8_t trackNr = menu_getActiveVoice();
            uint8_t patternNr = menu_shownPattern;
            led_updatePatternTrack(trackNr, patternNr, buttonHandler_selectedStep);
            pat_applyTrackSettingsToMenu(patternNr, trackNr);
        }
        break;
    }

    /* LED updates */
    /*
     * S080 G8: the chain editor page keeps the PERF LED rows (mutes on VOICE,
     * Scene row on SEQ, looper on SELECT).
     */
    if (pageNr == PERFORMANCE_PAGE ||
        (pageNr == PATTERN_SETTINGS_PAGE && menu_chainMenuScene < 16u)) {
        /*
         * PERF owns the SEQ row as the 16-Scene selector/status display.
         *
         * menu_switchPage() clears sequencer LEDs before changing pages, so the
         * PERF Scene repaint must happen here, after the clear. Mute LEDs remain
         * on the VOICE row through buttonHandler_showMuteLEDs(); the SEQ row is
         * then repainted so steady LEDs show Scenes whose Pattern has active
         * steps and the active resident Scene blinks immediately on entry instead
         * of waiting for a later button press or async repaint.
         */
        buttonHandler_showMuteLEDs();
        menu_refreshPerfSceneLeds();
        /* S080 P2 Defect 4: the SELECT row shows only the looper division. */
        menu_syncPerfSelectLed();
    } else if (pageNr == EFFECT_PAGE) {
        /* Effect page owns mute/SELECT LEDs and the FX-sequencer row. */
        buttonHandler_showMuteLEDs();
        /* S074: a type may own the SELECT row (CrumpBit's data lines). */
        menuEffects_renderSelectLeds(menu_getSubPage());
        menuEffects_renderSeqLeds();
    } else {
        led_setActiveVoiceLeds((uint8_t)(1 << menu_getActiveVoice()));
        menu_muteModeActive = 0;
    }

    menu_resetActiveParameter();
    menu_endlessPotMappingChanged();
    if (end_resident_name_session) {
        /*
         * Detach page repaint from HCNAMES persistence.
         *
         * What: discard only the browser/session view and retain the dirty
         * Scene mask. Why: the destination page must become visible on this
         * pass, and the deferred write must not lock the Menu. The ~3 s card
         * write that filesystem_tick() schedules once the facade is idle runs
         * as a background operation: it holds the filesystem (as AutoSave
         * does) but never raises menu_storageBusy, so mode buttons, encoder,
         * pots, runtime widgets, and copy/clear remain responsive throughout.
         * Inputs: the pre-switch dirty mask.
         * Outputs: no new buffer, no identity mutation, and no page-exit wait.
         * Affiliates: menu_triggerDeferredHcnamesFlush(),
         * menu_residentNameDeferredFlushComplete(), and the next idle
         * filesystem scheduler rung.
         */
        menu_residentNameScratchValid = 0u;
        menu_residentNameScratchScene =
            MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;
        filesystem_clearNameCache();
    }
    /*
     * Do not paint this frame while an async entry request is still in flight.
     *
     * Input: menu_storageBusy as left by whichever branch above just ran.
     * Output: every non-Load/Save page target is unaffected — menu_switchPage()
     * refuses to even start its body while busy (see the guard at the top of
     * this function), and none of those case bodies touch menu_storageBusy, so
     * it is provably still 0 here for them and this check is a no-op. The one
     * case that changes it is LOAD_PAGE: entering (or toggling into) a Kit,
     * Scene, or Bank row calls filesystem_clearNameCache() and then posts an
     * async `.hcindex`/HCNAMES reload through
     * menu_requestCurrentLoadSaveSelection(), which raises menu_storageBusy for
     * the entire remaining span of this function.
     *
     * Why this matters: with the cache already cleared and the reload only
     * just requested, this frame's slot NUMBER is already correct (it comes
     * from menu_currentPresetNr[], set synchronously above), but the slot NAME
     * is read live from the shared cache at paint time
     * (filesystem_bankSlotName() / filesystem_sceneSlotName() /
     * filesystem_kitSlotName()) and that cache does not hold this Scene/Bank's
     * real rows yet. Painting here draws a genuinely wrong name next to a
     * correct number, using the exact same shared LCD frame buffers
     * (editDisplayBuffer / currentDisplayBuffer) that the reload's own
     * completion callback (menu_libraryIndexLoadComplete() and, for Bank, the
     * chained menu_bankLoadPreviewComplete()) will shortly repaint correctly.
     * Skipping this one premature paint removes the wrong frame instead of
     * requiring the user to scroll — which forces a fresh repaint against the
     * by-then-populated cache — to clear it manually. This is also why the
     * glitch is timing-dependent and does not reproduce right after boot: it
     * only appears when the shared cache still held a different Load/Save
     * type's data at the moment of entry, which boot's own synchronous
     * pre-audio index population does not leave behind on the very first
     * navigation into Load/Save. See S054_BANK_NAME_ENTRY_FIX.md.
     *
     * S082 P3: an unlocked background load keeps menu_storageBusy set for its
     * whole run; the destination page (or the frozen screen) must still paint.
     */
    if (!menu_storageBusy || preset_backgroundBankLoadUnlocked())
        menu_repaintAll();
}

static void menu_processPendingPageSwitch(void)
{
    uint8_t pending = menu_pendingPageSwitch;
    uint8_t pageNr;

    /*
     * Consume the one queued Load/Save exit only after its owner is idle.
     * Inputs: a page-plus-one destination held in the approved one-byte Menu
     * slot, current busy state, and Preset's terminal acknowledgement state.
     * Output: clears the slot before entering menu_switchPage(), so a new busy
     * period cannot replay a stale exit. Why: this routes deferred exits through
     * the sole existing cleanup/page-switch implementation after every callback
     * has installed its required retained state, instead of duplicating HCNAMES,
     * cache, LED, or trace policy in a completion callback. Affiliate:
     * menu_pollPresetStatus().
     */
    if (pending == MENU_PENDING_PAGE_NONE || menu_storageBusy ||
        preset_getStatus() != PRESET_IDLE)
        return;
    menu_pendingPageSwitch = MENU_PENDING_PAGE_NONE;
    pageNr = (uint8_t)(pending - 1u);
    menu_switchPage(pageNr);
}

/* -----------------------------------------------------------------------
** menu_resetSaveParameters
** ----------------------------------------------------------------------- */
/*
 * Keep the Bank Load selection and Merge after a completed Load (Q14, B8).
 *
 * What: a command completion on Load:[Bank] returns the cursor to the type row
 * but keeps the matrix selection and Load Merge; every other completion
 * (including Save:[Bank], B7) and every non-command reset behaves as before.
 * Why: the user keeps a Bank Load selection until a different source or
 * menu/mode is chosen; after a load the source slot is unchanged.
 * Inputs: after_command, page, type.
 * Outputs: cursor reset; selection reset unless retained.
 * Accessors: menu_finishLoadSaveCommand() (after_command = 1);
 * menu_resetSaveParameters() wrapper (0).
 * Affiliates: menu_resetLoadSaveSceneSelection(), menu_requestBankChildPreview().
 */
static void menu_resetSaveParametersEx(uint8_t after_command)
{
    /*
     * Reset Load/Save cursor state without reopening stale menu entries.
     *
     * Diagnostic entries and promoted musical entries are gated in the type
     * whitelist, so a completion from a legacy helper cannot leave the panel
     * parked on an unvalidated path. Kit is the fallback because it is a
     * real musical object on both Load and Save while File/Dir/sDir remain
     * retired. Every Load/Save entry resets to the selected top-row type
     * field; slot/name selection is always a deliberate second movement. The
     * shared browser cache is intentionally not disposed here: this helper is
     * also called immediately after a Save request is posted, and the
     * filesystem needs the active cache to update and rewrite `.hcindex`.
     * Callers that actually leave or change the Load/Save type dispose it
     * explicitly before invoking this cursor reset.
     */
    if (!menu_loadSaveTypeIsRestored(menu_saveOptions.what))
        menu_saveOptions.what = SAVE_TYPE_KIT;

    menu_instrumentLoadActive = 0u;
    menu_instrumentSaveMode = 0u;
    menu_loadSaveClearInstrumentVoiceBlinks();
    editModeActive = 1;
    menu_saveOptions.state = SAVE_STATE_EDIT_TYPE;
    if (menu_saveOptions.what == SAVE_TYPE_BANK)
        menu_currentPresetNr[SAVE_TYPE_BANK] = bank_restoreBankSlot();
    if (!(after_command && menu_activePage == LOAD_PAGE &&
          menu_saveOptions.what == SAVE_TYPE_BANK))
        menu_resetLoadSaveSceneSelection();
    menu_repaintAll();
}

void menu_resetSaveParameters(void)
{
    menu_resetSaveParametersEx(0u);
}

/* -----------------------------------------------------------------------
** menu_sendAllGlobals / menu_parseGlobalParam
** ----------------------------------------------------------------------- */
void menu_sendAllGlobals(void)
{
    uint16_t i;
    for (i = PAR_BEGINNING_OF_GLOBALS; i < NUM_PARAMS; i++)
        menu_parseGlobalParam(i, parameter_values[i]);
}

void menu_parseGlobalParam(uint16_t paramNr, uint8_t value)
{
    switch (paramNr) {
    case PAR_MIDI_CHAN_1:
    case PAR_MIDI_CHAN_2:
    case PAR_MIDI_CHAN_3:
    case PAR_MIDI_CHAN_4:
    case PAR_MIDI_CHAN_5:
    case PAR_MIDI_CHAN_6:
    case PAR_MIDI_CHAN_7:
    case PAR_MIDI_MODE:
        /*
         * Retired no-op slots (S083 plan 3.10).
         *
         * What: these ids keep their enum positions (no renumbering, the
         * S080 mirror precedent) but do nothing. Why: track channels live in
         * Scene settings (`chn`), and the trigger/note mode is gone; the
         * legacy per-voice channel mirror was a second source of truth.
         * menu_sendAllGlobals() still replays the ids; this case absorbs it.
         */
        break;

    case PAR_MIDI_CHAN_GLOBAL:
        /*
         * Global MIDI channel G (S083 M2).
         *
         * What: 1..16, 0 = off. With G off nothing is received or sent on a
         * global channel, and unassigned tracks have no channel. Inputs:
         * menu/settings value. Output: MidiIn configuration (MidiIn ends
         * every sounding track note when G changes). Affiliates:
         * midiIn_setGlobalChannel(), filesystem_sanitizeLoadedGlobals().
         */
        midiIn_setGlobalChannel(value);
        break;

    case PAR_MIDI_CHAN_OMNI:
        /*
         * MIDI Omni channel O (S104 P1).
         *
         * What: 1..16, 0 = off. A channel message on O acts on the selected
         * track as if that track were alone on its own channel; O wins over
         * G and track channels with the same number. Inputs: menu/settings
         * value. Output: MidiIn configuration; MidiIn releases every note
         * still held on the old O first. Affiliates: midiIn_setOmniChannel(),
         * midiIn_omniTrack(), filesystem_sanitizeLoadedGlobals().
         */
        midiIn_setOmniChannel(value);
        break;

    /*
     * PAR_POS_X, PAR_POS_Y, PAR_FLUX and PAR_SOM_FREQ have no action: the SOM
     * generator they drove is archived (S097, archive/som/). The ids stay so
     * every later PAR_* id keeps its value.
     */

    case PAR_TRACK_LENGTH:
        /*
         * Track length is per-pattern/per-track data.
         *
         * PatternData owns the mutation; Menu supplies the viewed pattern and
         * active voice because this edit targets what the user is looking at,
         * not necessarily the currently playing pattern.
         */
        pat_setTrackLength(menu_getViewedPattern(), menu_getActiveVoice(), value);
        /* Track length menu edit clears the step override (S081 §5.2). */
        menu_clearTrackTimingOverride(0u, PRESETMORPH_TRACK_LENGTH);
        break;

    case PAR_TRACK_SCALE:
        /*
         * Track scale is Pattern-owned runtime timing metadata. Menu supplies
         * the active track/viewed pattern because the STEP front page edits the
         * track currently in front of the user; PatternData stores the menu
         * index and Sequencer reads the exact ratio during playback scheduling.
         */
        pat_setTrackScale(menu_getViewedPattern(), menu_getActiveVoice(), value);
        /* Track scale menu edit clears the step override (S081 §5.2). */
        menu_clearTrackTimingOverride(1u, PRESETMORPH_TRACK_SCALE);
        break;

    case PAR_TRACK_MIDI_CHAN:
    {
        /*
         * Track MIDI channel `ch` for the STEP track settings (S083;
         * follow-up 2026-10-22).
         *
         * What: converts the menu-order value (0 off, 1 glb, 2..17 =
         * channel 1..16) to the stored value (17 off, 0 glb, 1..16), stores
         * it in the viewed Scene's track settings, and ends the track's
         * sounding MIDI note when it changes. Why: the legacy
         * PAR_MIDI_CHAN_* mirror and the MidiParser channel copy are retired
         * (plan 3.10); Scene settings are the only source. Inputs: active
         * track, viewed Scene, menu value. Affiliates:
         * menu_trackMidiChanFromMenu(), scene_setTrackMidiChannel(),
         * midiOut_trackNoteOff().
         */
        uint8_t track = menu_getActiveVoice();
        uint8_t scene = menu_getViewedPattern();
        uint8_t stored = menu_trackMidiChanFromMenu(value);

        if (scene_getTrackMidiChannel(scene, track) != stored)
            midiOut_trackNoteOff(track);
        scene_setTrackMidiChannel(scene, track, stored);
        break;
    }

    case PAR_TRACK_MIDI_NOTE:
    {
        /*
         * Track MIDI note `nte` (S083; follow-up 2026-10-22).
         *
         * What: converts the menu-order value (0 off, 1 on, 2..128 = note
         * 1..127) to the stored value (128 off, 0 on, 1..127), stores it,
         * and ends the track's sounding MIDI note when it changes. `on` (the
         * default) = no root, the track takes part in the stripe/split note
         * map; 1..127 = the root of its receive range (plan 3.3; not a
         * pitch: the root plays the default pitch); `off` = the track takes
         * no notes in and sends none out, its channel still carries
         * CC/NRPN/PC. Affiliates: menu_trackMidiNoteFromMenu(),
         * scene_setTrackMidiNote(), midiOut_trackNoteOff().
         */
        uint8_t track = menu_getActiveVoice();
        uint8_t scene = menu_getViewedPattern();
        uint8_t stored = menu_trackMidiNoteFromMenu(value);

        if (scene_getTrackMidiNote(scene, track) != stored)
            midiOut_trackNoteOff(track);
        scene_setTrackMidiNote(scene, track, stored);
        break;
    }

    case PAR_SHUFFLE:
        /*
         * Shuffle is a per-track Pattern timing setting.
         *
         * Menu supplies the viewed pattern and active track because the STEP
         * front-page second half edits the track currently in front of the
         * user. PatternData stores the value and Sequencer queries it per track
         * when scheduling due events. This replaces the old global
         * seq_shuffle bridge.
         */
        pat_setTrackShuffle(menu_getViewedPattern(), menu_getActiveVoice(), value);
        /* Track shuffle menu edit clears the step override (S081 §5.2). */
        menu_clearTrackTimingOverride(2u, PRESETMORPH_TRACK_SHUFFLE);
        break;

    case PAR_TRACK_PLAY_MODE:
        /*
         * Play mode is per-track Pattern playback state (S078 §4.1).
         *
         * Menu supplies the viewed pattern and active track because the STEP
         * front page edits the track currently in front of the user. PatternData
         * stores the 0..5 byte and the sequencer reads it per step boundary.
         */
        pat_setTrackPlayMode(menu_getViewedPattern(), menu_getActiveVoice(),
                             value);
        break;

    case PAR_TRACK_LOOPABLE:
    case PAR_TRACK_AUTO_SMOOTH:
    case PAR_TRACK_SUSTAIN:
    case PAR_CHAIN_COND1:
    case PAR_CHAIN_NEXT1:
    case PAR_CHAIN_COND2:
    case PAR_CHAIN_NEXT2:
        /*
         * S080 P2 (lop, chain; S081 P2 rmp; S106 P4 sus): display mirrors only.
         * menu_sendAllGlobals() replays every
         * id from PAR_BEGINNING_OF_GLOBALS on settings load; these mirrors
         * must never write PatternData or SceneData from that bulk path.
         * Page edits commit in menu_cellCommitValue().
         */
        break;

    /* S106 P7: Generator ids carry no value (SD10); the bulk replay must not
     * write anything. */
    case PAR_GEN_TYPE:
    case PAR_GEN_FIELD0: case PAR_GEN_FIELD1: case PAR_GEN_FIELD2:
    case PAR_GEN_FIELD3: case PAR_GEN_FIELD4: case PAR_GEN_FIELD5:
    case PAR_GEN_FIELD6:
    case PAR_GEN_ATO:
    case PAR_GEN_COMMIT:
    case PAR_GEN_AUX:       /* S106 P9 */
        break;

    case PAR_QUANTISATION:
        /*
         * Quantisation affects recording/playback timing, so it remains a
         * Sequencer setting and is called directly here.
         */
        seq_setQuantisation(value);
        break;
    case PAR_AUTOM_TRACK:
        /*
         * rtk commit (S081 §11, B-5c). Runtime only; each change is a new take.
         * Display is read live from LiveRecord (menu_getS080StaticName), so there
         * is no parameter_values[] mirror to update here.
         */
        liveRec_setRecordTrack(value);
        break;

    case PAR_SCREENSAVER_ON_OFF:
        break;

    case PAR_BPM:
    case PAR_BPM_FINE:
        /*
         * Tempo, to 1/100 BPM since S104 P1.
         *
         * What: PAR_BPM (the whole BPM, 1..255) and PAR_BPM_FINE (its
         * hundredths, 0..99) together set the sequencer's base tempo
         * through seq_setTempoCenti(). Either id applies both, so a bulk
         * Global apply (PAR_BPM first, PAR_BPM_FINE later in the id order)
         * and a single edit give the same result. Menu clamps a zero BPM to
         * one, because the sequencer cannot run at 0 BPM, and an
         * out-of-range fraction to 0.
         * Inputs: parameter_values[PAR_BPM], [PAR_BPM_FINE] (already stored
         * by the caller). Outputs: Sequencer base tempo; synced LFOs follow
         * the rounded whole BPM (seq_setTempoCenti()).
         * Affiliates: menu_djSetTempoCenti(), filesystem settings,
         * seq_setTempoCenti().
         */
        (void)value;
        if (parameter_values[PAR_BPM] == 0u)
            parameter_values[PAR_BPM] = 1u;
        if (parameter_values[PAR_BPM_FINE] > 99u)
            parameter_values[PAR_BPM_FINE] = 0u;
        seq_setTempoCenti((uint16_t)((uint16_t)parameter_values[PAR_BPM] * 100u +
                                     parameter_values[PAR_BPM_FINE]));
        break;

    case PAR_EXT_SYNC:
        /*
         * External sync source changes Sequencer clocking behavior. The menu
         * value is already the runtime enum value expected by Sequencer.
         */
        seq_setExtSyncSource(value);
        break;

    case PAR_MORPH:
    {
        uint32_t edit_mask = bank_editTargetMask();
        uint8_t scene_index;

        /*
         * Overall Morph is Scene performance state and follows the VOICE edit
         * Scene mask.
         *
         * Inputs: PERF Morph value and BankData's scene_mask_voice_edit.
         * Output: every masked Scene receives the bulk Morph amount; only the
         * active Scene updates the flat PERF mirrors and runtime Morph worker.
         */
        for (scene_index = 0u;
             scene_index < SCENE_SLOT_TOTAL;
             scene_index++) {
            if ((edit_mask & (1ul << scene_index)) != 0u)
                preset_morphScene(scene_index, value);
        }
        break;
    }

    case PAR_VOICE1_MORPH:
    case PAR_VOICE2_MORPH:
    case PAR_VOICE3_MORPH:
    case PAR_VOICE4_MORPH:
    case PAR_VOICE5_MORPH:
    case PAR_VOICE6_MORPH:
        /*
         * Per-voice Morph is Scene-level performance state.
         *
         * Inputs: flat PERF parameter id and 0..255 value. Output: Preset
         * updates only the selected slot's retained Morph amount and queues
         * only that slot in the descriptor-driven Morph worker. This belongs
         * here, not in descriptor VOICE pages, because the PERF cells are
         * static Scene controls rather than instrument parameter descriptors.
         */
    {
        uint32_t edit_mask = bank_editTargetMask();
        uint8_t scene_index;
        uint8_t slot = (uint8_t)(paramNr - PAR_VOICE1_MORPH);

        for (scene_index = 0u;
             scene_index < SCENE_SLOT_TOTAL;
             scene_index++) {
            if ((edit_mask & (1ul << scene_index)) != 0u)
                preset_morphVoiceScene(scene_index, slot, value);
        }
        break;
    }

    case PAR_EFFECT_MORPH:
        /*
         * S075 PERF `fxm` is refresh-only here. Settings/legacy loads replay
         * this id range; they must not write SceneData. Page edits commit via
         * menu_commitEffectMorphParam().
         */
        preset_syncEffectMorphMirror();
        break;

    case PAR_BUS_COMP_MODE:
    case PAR_BUS_COMP_AMOUNT:
    case PAR_BUS_COMP_TIME:
    case PAR_BUS_COMP_SIDECHAIN:
        /*
         * S074 bus compressor mirrors are refresh-only in Global apply.
         * Settings/legacy loads replay this range, but these ids must never
         * write SceneData or settings.cfg; restore the active Scene values
         * instead so a load cannot leave the page showing reset zeros.
         */
        preset_syncBusCompMirrors();
        break;

    case PAR_EUKLID_LENGTH:
    {
        /*
         * Euclidean generator length is generator state under Pattern.
         *
         * Length changes can constrain the effective number of steps, so this
         * preserves the old behavior by re-applying the current steps value
         * after length changes, then repainting the visible pattern track.
         *
         * Risk: LED repaint reads PatternData generated by Euklid. If Euklid
         * later stops writing directly to pattern steps, this repaint target
         * must follow that new interface.
         */
        uint8_t length = value;
        uint8_t pattern = menu_shownPattern;
        uint8_t steps;

        euklid_setLength(menu_getActiveVoice(), length);

        steps = parameter_values[PAR_EUKLID_STEPS];
        euklid_setSteps(menu_getActiveVoice(), steps, pattern);
        led_updatePatternTrack(menu_getActiveVoice(), pattern, buttonHandler_selectedStep);
        break;
    }

    case PAR_EUKLID_STEPS:
    {
        /*
         * Euclidean steps regenerate the active voice in the shown pattern.
         * Menu supplies active voice/shown pattern, EuklidGenerator mutates the
         * pattern, and ledHandler repaints the currently selected track view.
         */
        uint8_t steps = value;
        uint8_t pattern = menu_shownPattern;
        euklid_setSteps(menu_getActiveVoice(), steps, pattern);
        led_updatePatternTrack(menu_getActiveVoice(), pattern, buttonHandler_selectedStep);
        break;
    }

    case PAR_EUKLID_ROTATION:
    {
        /*
         * Euclidean rotation regenerates the active voice in the shown pattern.
         * This belongs in EuklidGenerator because it is generator logic, with
         * the LED repaint kept here as UI feedback.
         */
        uint8_t rotation = value;
        uint8_t pattern = menu_shownPattern;
        euklid_setRotation(menu_getActiveVoice(), rotation, pattern);
        led_updatePatternTrack(menu_getActiveVoice(), pattern, buttonHandler_selectedStep);
        break;
    }

    case PAR_PATTERN_BEAT:
        /*
         * Retired pattern-repeat edit hook.
         *
         * The Pattern Settings row no longer exposes this parameter, and
         * PatternData ignores stale writes. Scene-level switching must own any
         * future repeat/advance feature so Pattern and Scene parameters remain
         * aligned.
         */
        pat_setPatternChangeBar(menu_getViewedPattern(), value);
        break;

    case PAR_PATTERN_NEXT:
        /*
         * Retired pattern-next edit hook.
         *
         * Pattern-only next targets are disabled. This compatibility branch keeps
         * old parameter ids harmless until the Phase 4 Pattern rebuild removes or
         * replaces them.
         */
        pat_setPatternNext(menu_getViewedPattern(), value);
        break;

    case PAR_ACTIVE_STEP:
        /*
         * Active step changes reload step edit fields from PatternData.
         *
         * This does not mutate the step; it copies every step special
         * (note/velocity/condition/roll/timing/rhythm/fill) and automation
         * lane data for the selected step into menu parameters.
         */
        pat_applyStepToMenu(menu_getViewedPattern(), menu_getActiveVoice(), value);
        menu_stepAutomationReset();
        break;

    case PAR_STEP_CONDITION:
        /*
         * Step trigger condition mutates the selected Pattern step (or every
         * physically held step) for the active voice/viewed pattern (S079 §3).
         */
        menu_broadcastStepSpecial(menu_getViewedPattern(),
                                  menu_getActiveVoice(),
                                  (uint8_t)value, patSvc_setStepCondition);
        break;

    case PAR_STEP_TIMING:
        /*
         * Step micro-timing delay (S079 §7).
         */
        menu_broadcastStepSpecial(menu_getViewedPattern(),
                                  menu_getActiveVoice(),
                                  (uint8_t)value, patSvc_setStepTiming);
        break;

    case PAR_STEP_ROLL:
        /*
         * Step roll rate (S079 §4).
         */
        menu_broadcastStepSpecial(menu_getViewedPattern(),
                                  menu_getActiveVoice(),
                                  (uint8_t)value, patSvc_setStepRoll);
        break;

    case PAR_STEP_RHYTHM:
        /*
         * Step roll rhythm (S079 §5).
         */
        menu_broadcastStepSpecial(menu_getViewedPattern(),
                                  menu_getActiveVoice(),
                                  (uint8_t)value, patSvc_setStepRhythm);
        break;

    case PAR_STEP_FILL:
        /*
         * Step roll fill (S079 §6).
         */
        menu_broadcastStepSpecial(menu_getViewedPattern(),
                                  menu_getActiveVoice(),
                                  (uint8_t)value, patSvc_setStepFill);
        break;

    case PAR_STEP_NOTE:
        /*
         * Step note mutates the selected Pattern step (or every held step).
         * PatternData validates pattern/track/step coordinates and owns the
         * stored note value.
         */
        menu_broadcastStepSpecial(menu_getViewedPattern(),
                                  menu_getActiveVoice(),
                                  (uint8_t)value, patSvc_setStepNote);
        break;

    case PAR_STEP_VOLUME:
        /*
         * Step volume/velocity mutates the selected Pattern step (or every
         * held step). This direct call replaces the old sequencer-step opcode.
         */
        menu_broadcastStepSpecial(menu_getViewedPattern(),
                                  menu_getActiveVoice(),
                                  (uint8_t)value, patSvc_setStepVolume);
        break;

    case PAR_MIDI_ROUTING:
        /*
         * MIDI routing/filter parameters are MidiIn configuration. Menu is
         * the UI source of the new value; MidiIn owns runtime behavior.
         */
        midiIn_setRouting(value);
        break;

    case PAR_MIDI_FILT_TX:
        /*
         * MIDI transmit filter is MidiIn runtime configuration. Direction
         * 1 is TX by historical API convention.
         */
        midiIn_setFilter(1u, value);
        break;

    case PAR_MIDI_FILT_RX:
        /*
         * MIDI receive filter is MidiIn runtime configuration. Direction
         * 0 is RX by historical API convention.
         */
        midiIn_setFilter(0u, value);
        break;

    case PAR_PRESCALER_CLOCK_IN:
        /*
         * Trigger-jack prescalers are hardware trigger configuration, so Menu
         * writes them directly to the trigger-jack owner instead of routing a
         * parser command through the removed bridge.
         */
        triggerJacks_setClockInputPpq(value);
        break;

    case PAR_PRESCALER_CLOCK_OUT1:
        /*
         * Clock output 1 prescaler belongs to triggerJacks hardware state.
         */
        triggerJacks_setClockOut1Ppq(value);
        break;

    case PAR_PRESCALER_CLOCK_OUT2:
        /*
         * Clock output 2 prescaler belongs to triggerJacks hardware state.
         */
        triggerJacks_setClockOut2Ppq(value);
        break;

    case PAR_TRIG_GATE_MODE:
        /*
         * Gate mode belongs to the trigger output driver. Menu passes through
         * the selected value directly because no front-panel protocol boundary
         * remains.
         */
        trigger_setGatemode(value);
        break;

    case PAR_BAR_RESET_MODE:
        /*
         * pcr - the one PC reset (S080 P2 Defect 5).
         *
         * What: sets the Sequencer's legacy boundary-commit bar reset and is
         * read directly by the PERF scene-change executor: with pcr on, a
         * direct (SEQ) or chain-fired scene change restarts every track and
         * the master clock (seq_resetToPatternStart()). Queued (SHIFT+SEQ)
         * changes ignore pcr and use the reset bit of qac (Defect 15). Why:
         * one parameter, as before S080. Inputs: settings load / Global edit.
         * Outputs: seq_resetBarOnPatternChange. Affiliates:
         * menu_perfModeSceneButtonPressed(), menu_serviceDeferredSceneChange().
         */
        seq_resetBarOnPatternChange = value;
        break;

    case PAR_OSC_WAVE_INTERP:
        modNode_setWaveInterpEnabled((uint8_t)(value ? 1u : 0u));
        break;

    case PAR_AUTOSAVE_ENABLED:
        /*
         * AutoSave has no DSP/global-apply side effect at this bulk boundary.
         *
         * Input: normalized settings/Menu byte. Output: none here. Why:
         * menu_sendAllGlobals() also runs during boot/manual Settings Load and
         * must never start hidden file activity while that operation owns the
         * facade. User commits call filesystem_setAutosaveEnabled() above;
         * main.c applies the loaded preference at its explicit boot boundary.
         */
        break;

    default:
        break;
    }
}

void menu_sendAllParameters(void)
{
    uint16_t i;
    for (i = 0; i < END_OF_SOUND_PARAMETERS; i++)
        menu_sendSoundParameter(i, parameter_values[i]);
}

/* -----------------------------------------------------------------------
** Accessors
** ----------------------------------------------------------------------- */
uint8_t menu_getActivePage(void)   { return menu_activePage; }
/* Expose only the accepted-command busy window needed by filesystem tracing. */
uint8_t menu_isLoadSaveCommandActive(void) { return menu_loadSaveCommandActive; }
uint8_t menu_getActiveVoice(void)  { return menu_activeVoice; }
/*
 * Set the active track (voice) shown by Menu.
 *
 * What: a change restarts the custom STEP automation cursor at page zero,
 * releases the VOICE held-step overlay, and restarts the VOICE
 * automation-presence search for the new track. Why: those views are
 * track-scoped. The Effect page (reached here by SHIFT+TRACK) keeps its
 * search, which already covers all seven tracks; a restart would only blank
 * its Pattern underlines until a redundant 224-pass rescan completed (S074).
 * The next VOICE entry restarts the search regardless. Input: track 0..6.
 * Output: menu_activeVoice and the dependent transient state. Callers:
 * buttonHandler voice/track presses, menu_switchPage() voice entry.
 * Affiliates: menu_stepAutomationReset(), va_resetOverlay(),
 * va_searchRestart().
 */
void menu_setActiveVoice(uint8_t v)
{
    if (menu_activeVoice != v) {
        menu_stepAutomationReset();
        va_resetOverlay();
        menu_activeVoice = v;
        /* S106 P7 (G29): the Generator page's SEQ row shows the new track. */
        if (menu_activePage == GENERATOR_PAGE) {
            led_updatePatternTrackView(v, seq_getTrackPlayedScene(v), 0u, 0u);
            menu_genKeepCursorVisible();   /* S106 P9 (P8 assessment A4) */
        }
        /*
         * Active-track change updates rtk (S081 §11, §19.6, B-5a).
         *
         * What: rtk follows every active-track change (R7); re-selecting the same
         * track does not reset an rtk override, so the call is inside the != branch
         * only. Each change is a new take (latches reset). Inputs: new active track
         * v. Outputs: rtk updated in LiveRecord. Affiliates:
         * liveRec_onActiveTrackChanged, liveRec_setRecordTrack.
         */
        liveRec_onActiveTrackChanged(v);
        if (menu_activePage != EFFECT_PAGE)
            va_searchRestart();
        return;
    }
    menu_activeVoice = v;
}
uint8_t menu_areMuteLedsShown(void){ return menu_muteModeActive; }
uint8_t menu_getSubPage(void)      { return (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT); }
/*
 * Read / restore the exact menu cursor (S099 P3).
 *
 * What: menu_getMenuIndex() returns the subpage/column cursor; menu_restoreMenuIndex()
 * puts a saved one back (no screen cycling, unlike menu_switchSubPage()) and
 * repaints. Why: the VOICE step edit borrows SEQ_PAGE subpage 1; closing it
 * must return to the subpage the user was on, not leave menuIndex at subpage 1
 * (the voice AEG page). Caller: buttonHandler_voiceStepEditRelease().
 */
uint8_t menu_getMenuIndex(void)    { return menuIndex; }
void menu_restoreMenuIndex(uint8_t index)
{
    lockPotentiometerFetch();
    editModeActive = 0;
    menuIndex = index;
    menu_endlessPotMappingChanged();
    va_refreshAutomationLeds();
    menu_repaintAll();
}
void menu_setVoiceModeShowMorph(uint8_t onOff)
{
    /*
     * Set the voice-page morph endpoint overlay.
     *
     * Why: buttonHandler owns the SHIFT/latch gestures, but Menu owns the
     * parameter buffer used by repaint/edit code. Input onOff is boolean.
     * Output: voiceModeShowMorph is updated and the next repaint/edit resolves
     * voice-page sound and FX-send cells against the matching endpoint. Drivers
     * include VOICE SHIFT and the Effect-page voice mix overlay (S075 F2-F/G).
     * buttonHandler also owns the MODE1 blink feedback for the latch.
    */
    voiceModeShowMorph = (uint8_t)(onOff != 0u);
    menu_endlessPotMappingChanged();
    /* Morph changes endpoint display only; target identity/search results and
     * held-step values remain valid. Repaint the current VOICE frame so a
     * no-match parameter switches endpoints immediately. */
    if (menu_isVoicePage(menu_activePage))
        menu_repaint();
}

void menu_setPatternTrackMorphEndpoint(uint8_t onOff)
{
    /*
     * Set the STEP-page track Morph endpoint view (S078 §5.4).
     *
     * Why: buttonHandler owns the SHIFT gesture in SELECT_MODE_STEP, but Menu
     * owns which buffer the STEP front-page cells resolve against. Input onOff
     * is boolean. Output: menu_patternTrackMorphEndpoint is updated; the three
     * track timing cells on the SEQ page then read/edit the active Scene's Morph
     * endpoints. The page is repainted only while the SEQ page is visible so the
     * endpoint values appear immediately. This is a view/edit overlay only and
     * never affects the retained Pattern Normal values.
     */
    menu_patternTrackMorphEndpoint = (uint8_t)(onOff != 0u);
    if (menu_activePage == SEQ_PAGE)
        menu_repaintAll();
}

/*
 * Set the momentary Effect-page Morph endpoint view.
 *
 * Input: physical SHIFT state. Output: Morphable FX cells resolve against the
 * requested endpoint, while non-Morphable cells keep their normal value.
 * Endless-pot snapshots and the visible LCD are refreshed only when the FX
 * page owns the current display; VOICE morph state is independent.
 */
void menu_setEffectShowMorph(uint8_t onOff)
{
    menuEffects_setShowMorph(onOff);
    if (menu_activePage != EFFECT_PAGE)
        return;
    menu_endlessPotMappingChanged();
    menu_repaint();
}

/*
 * Show the Effect type's home screen after a hooked SELECT (S074).
 *
 * What: leaves the full view, moves the cursor to the type layout's home
 * screen, refreshes the pot mapping, re-renders the SELECT LEDs through the
 * type owner, and repaints with menu_repaint(), which preserves the LCD shadow
 * for ordered marker moves. Without a valid home it only re-renders and
 * repaints. Caller: buttonHandler FX SELECT paths.
 */
void menu_effectShowHome(void)
{
    uint8_t sub_page;
    uint8_t column;

    if (menu_fxVoiceMixOverlay.flags & MENU_FX_OVERLAY_ACTIVE) {
        /* Under the overlay only the saved Effect SELECT LEDs may change. */
        menuEffects_renderSelectLeds((uint8_t)(
            (menu_fxVoiceMixOverlay.fx_menu_index & MASK_PAGE) >> PAGE_SHIFT));
        return;
    }
    if (menu_activePage != EFFECT_PAGE)
        return;
    if (menuEffects_home(&sub_page, &column)) {
        editModeActive = 0u;
        menuIndex = (uint8_t)((sub_page << PAGE_SHIFT) | column);
        menu_endlessPotMappingChanged();
    }
    menuEffects_renderSelectLeds(menu_getSubPage());
    menu_repaint();
}

/*
 * Effect-page voice mix overlay (contract in menu.h, S075 F2-F).
 *
 * Begin swaps menu_activePage/menuIndex directly instead of calling
 * menu_switchPage(): Effect service and LEDs remain alive while the normal
 * VOICE screen resolves the selected track's mix cells. End restores the
 * saved Effect position and applies service actions latched during the
 * overlay.
 */
uint8_t menu_fxVoiceMixOverlayBegin(uint8_t track)
{
    uint8_t screen;

    if (track >= NUM_TRACKS)
        return 0u;
    if ((menu_fxVoiceMixOverlay.flags & MENU_FX_OVERLAY_ACTIVE) == 0u) {
        if (menu_activePage != EFFECT_PAGE)
            return 0u;
        menu_fxVoiceMixOverlay.flags = MENU_FX_OVERLAY_ACTIVE;
        menu_fxVoiceMixOverlay.fx_menu_index = menuIndex;
        menu_fxVoiceMixOverlay.fx_edit_mode = editModeActive;
        menu_fxVoiceMixOverlay.mix_screen =
            menu_voiceSubPageScreen[MENU_VOICE_MIX_SUBPAGE];
    } else if (!menu_isVoicePage(menu_activePage)) {
        return 0u;
    }
    lockPotentiometerFetch();
    editModeActive = 0u;
    menu_activePage = (uint8_t)(VOICE1_PAGE + track);
    va_resetOverlay();
    va_searchRestart();
    pat_applyTrackSettingsToMenu(menu_shownPattern, track);
    /* The first appended screen is the VOICE mix Scene-settings screen. */
    screen = menu_voiceInstrumentScreenCount(MENU_VOICE_MIX_SUBPAGE);
    menu_voiceSubPageScreen[MENU_VOICE_MIX_SUBPAGE] = screen;
    menuIndex = (uint8_t)((MENU_VOICE_MIX_SUBPAGE << PAGE_SHIFT) |
                          menu_voiceFirstSelectableColumn(
                              MENU_VOICE_MIX_SUBPAGE, screen));
    voiceModeShowMorph = (uint8_t)(buttonHandler_getShift() != 0u);
    menu_endlessPotMappingChanged();
    menu_repaintAll();
    return 1u;
}

void menu_fxVoiceMixOverlayEnd(void)
{
    const uint8_t flags = menu_fxVoiceMixOverlay.flags;

    if ((flags & MENU_FX_OVERLAY_ACTIVE) == 0u)
        return;
    menu_fxVoiceMixOverlay.flags = 0u;
    lockPotentiometerFetch();
    va_resetOverlay();
    voiceModeShowMorph = 0u;
    menu_voiceSubPageScreen[MENU_VOICE_MIX_SUBPAGE] =
        menu_fxVoiceMixOverlay.mix_screen;
    menu_activePage = EFFECT_PAGE;
    menuIndex = menu_fxVoiceMixOverlay.fx_menu_index;
    editModeActive = (flags & MENU_FX_OVERLAY_EXIT_EDIT)
        ? 0u : menu_fxVoiceMixOverlay.fx_edit_mode;
    va_searchRestart();
    if (flags & MENU_FX_OVERLAY_REPAIR)
        menu_resetActiveParameter();
    menuEffects_setShowMorph(buttonHandler_getShift());
    menu_endlessPotMappingChanged();
    menu_repaintAll();
}

uint8_t menu_fxVoiceMixOverlayActive(void)
{
    return (uint8_t)(menu_fxVoiceMixOverlay.flags & MENU_FX_OVERLAY_ACTIVE);
}

void menu_showStepTrackSettingsFirstHalf(void)
{
    /*
     * Show the first half of STEP's track-settings front page.
     *
     * Why: selecting a different track in STEP mode should land on the primary
     * settings row (length, scale, MIDI channel, note), while re-pressing the
     * same track can toggle to the second half. Inputs: current Menu state.
     * Output: menuIndex selects SEQ_PAGE subpage 0 parameter 0 and endless-pot
     * snapshots update for the visible columns.
     */
    menu_stepAutomationReset();
    menuIndex = 0u;
    menu_endlessPotMappingChanged();
}

void menu_showStepEditPage(void)
{
    /*
     * Switch to the per-step edit subpage (SEQ_PAGE subpage 1).
     *
     * Inputs: caller has already set PAR_ACTIVE_STEP. Output: menuIndex
     * selects SEQ_PAGE subpage 1 parameter 0 (velocity column), step
     * values are loaded from PatternData, endless-pot snapshots refresh,
     * and the LCD is repainted. Affiliate: buttonHandler_selectActiveStep.
     */
    menu_stepAutomationReset();
    menuIndex = (uint8_t)(1u << PAGE_SHIFT);
    pat_applyStepToMenu(menu_getViewedPattern(), menu_getActiveVoice(),
                        parameter_values[PAR_ACTIVE_STEP]);
    menu_endlessPotMappingChanged();
    menu_repaintAll();
}

void menu_toggleStepEditSubpage(void)
{
    /*
     * Alternate the STEP edit page between subpage 1 and subpage 2 (S079 P2).
     *
     * What: picks the other step-special subpage, selects its first cell, and
     * repaints; the automation editor cursor is reset so a later scroll into
     * the automation list starts clean. Why: repeated presses of the selected
     * step button must toggle the two pages. Inputs: current SEQ subpage.
     * Output: menuIndex on subpage 1 or 2 at parameter 0. Affiliates:
     * buttonHandler_seqButtonPressed(), menu_moveToMenuItem() (the scroll
     * chain is the other route between these subpages).
     */
    uint8_t sub = menu_getSubPage();
    uint8_t next = (uint8_t)((sub == 1u) ? 2u : 1u);

    menu_stepAutomationReset();
    menuIndex = (uint8_t)((next << PAGE_SHIFT) | 0u);
    menu_endlessPotMappingChanged();
    menu_repaintAll();
}

void menu_toggleStepTrackSettingsHalf(void)
{
    /*
     * Cycle STEP's track-settings front page through its screens (S106 P4
     * adds the third).
     *
     * Why: repeated VOICE presses in STEP mode should act like a compact page
     * toggle without entering the per-step editor. Inputs: current menuIndex.
     * Output: sub-page 0 first half (cells 0..3: len scl shf run) -> second
     * half (cells 4..7: ch nte lop rmp) -> sub-page 3 (sus, S106 P4 plan
     * §4.6) -> first half. From the step editor (sub-pages 1/2, cells 0..3)
     * a re-press goes to the second half, as before. Endless-pot mappings are
     * refreshed for the newly visible screen.
     */
    const uint8_t sub = (uint8_t)((menuIndex & MASK_PAGE) >> PAGE_SHIFT);
    const uint8_t activeParameter = (uint8_t)(menuIndex & MASK_PARAMETER);

    menu_stepAutomationReset();
    if (sub == MENU_SEQ_TRACK_SUS_SUBPAGE)
        menuIndex = 0u;
    else if (activeParameter < 4u)
        menuIndex = 4u;
    else
        menuIndex = (uint8_t)(MENU_SEQ_TRACK_SUS_SUBPAGE << PAGE_SHIFT);
    menu_endlessPotMappingChanged();
}
void    menu_setShownPattern(uint8_t p)
{
    /*
     * Stores the pattern slot currently being viewed/edited by the UI.
     *
     * This is intentionally Menu state, not Sequencer next-pattern state:
     * pattern view can differ from playback during performance/follow modes.
     * PatternData callers use menu_getViewedPattern() when an edit should
     * target what the user is looking at.
     *
     * Input: p is the viewed pattern index supplied by button/menu navigation.
     * Output: the UI Pattern index follows the resident Scene/Pattern slot when
     * valid, otherwise it falls back to Scene 0. A VOICE context change also
     * invalidates the held-step/search view before repainting it; on the
     * Effect page (S074) and the STEP track-settings page (SEQ_PAGE, S078 P3)
     * the automation-presence search restarts and the page repaints.
     */
    {
        uint8_t next = pat_patternValid(p) ? p : 0u;
        if (menu_shownPattern == next)
            return;
        menu_shownPattern = next;
        if (menu_isVoicePage(menu_activePage)) {
            va_resetOverlay();
            va_searchRestart();
            led_updatePatternTrack(menu_activeVoice, menu_shownPattern,
                                   buttonHandler_selectedStep);
            menu_repaint();
        } else if (menu_activePage == EFFECT_PAGE) {
            /*
             * Effect page (S074): the Pattern-wide presence result belongs to
             * the old Pattern. Restart at once so that no repaint before the
             * next service pass shows its underlines, then repaint (FX-lock
             * underlines are read live and stay correct). The Pattern check
             * in va_scanService() is the backstop, and its completion
             * repaints again. No Pattern LED update: the SEQ row belongs to
             * the FX sequencer on this page.
             */
            va_searchRestart();
            menu_repaint();
        } else if (menu_activePage == SEQ_PAGE) {
            /*
             * STEP track settings (S078 P3).
             *
             * What: restart the active-track search for the new Pattern and
             * repaint. Why: va_scanService() only checks the Pattern while a
             * search is still running, so a completed result for the old
             * Scene would keep underlining (or missing) `len`/`scl`/`shf`
             * names after a Scene change. The held-step overlay is
             * deliberately kept: its held values and LEDs already read
             * menu_shownPattern live, and its exit stays tied to the physical
             * step release. No Pattern LED update here: the STEP LED owners
             * refresh the row on Pattern change. Inputs: menu_shownPattern
             * (already updated). Output: va_search* reset and one repaint.
             * Affiliates: va_searchRestart(), va_scanService(),
             * sa_applyTrackMarkers().
             */
            va_searchRestart();
            menu_repaint();
        }
    }
}

/*
 * menu_setPlayedPattern — align the played-Pattern UI mirror.
 *
 * What: stores the Pattern slot that the sequencer is currently playing,
 * as a Menu-owned UI mirror. The chase renderer in led_updateCurrentStep()
 * compares menu_getViewedPattern() against this mirror to decide whether
 * the STEP-row chase LED should be visible: chase is shown only when the
 * viewed and played Patterns match.
 *
 * Why this exists: led_notifyPatternChanged() is the normal runtime writer
 * of menu_playedPattern, but that function carries follow-mode LED/menu
 * repaint, PERF Scene LED refresh, and foreground-only ownership assumptions
 * that are inappropriate during pre-audio boot or filesystem-driven Scene
 * realignment. This setter provides the state update alone, with no
 * side effects beyond the assignment.
 *
 * Input: patternNr is the Scene/Pattern slot to record as the played
 * Pattern. Validated through pat_patternValid(); an out-of-range value
 * falls back to 0.
 *
 * Output: menu_playedPattern is set to the validated value.
 *
 * Common callers: filesystem.c's three Scene/Bank realignment sites, each
 * of which already calls seq_alignActivePatternToScene() (sequencer state)
 * and menu_setShownPattern() (viewed-Pattern state). This setter completes
 * the triple by aligning played-Pattern state.
 *
 * Affiliates:
 *   - menu_playedPattern (this file) — the global this sets
 *   - menu_setShownPattern() (this file) — the viewed-Pattern counterpart
 *   - led_notifyPatternChanged() (ledHandler.c) — the runtime writer that
 *     also sets menu_playedPattern but with follow/PERF/LED side effects
 *   - led_updateCurrentStep() (ledHandler.c) — the chase renderer that
 *     reads menu_playedPattern to gate chase visibility
 *   - seq_alignActivePatternToScene() (sequencer.c) — the sequencer-state
 *     counterpart called at the same realignment sites
 */
void menu_setPlayedPattern(uint8_t patternNr)
{
    menu_playedPattern = pat_patternValid(patternNr) ? patternNr : 0u;
}

uint8_t menu_getViewedPattern(void) { return menu_shownPattern; }

#if DEV_MODE_DIAGNOSTIC
/*
 * BC18 diagnostic check: the Scene-owned compressor page stays last.
 *
 * What: verifies the named page holds cmp first (top1), cam/ctm/csc after it,
 * the `cgr` readout in top5 (S095 P4 C5) and nothing after it, and that no
 * populated settings page follows
 * it (S074 rule; S080 P2 moves the page to sub-page 3 with the four Scene
 * cells together). Why: menu cues and SELECT traversal rely on the
 * append-only placement rule. Output: silent success; on failure, a 1.5 s
 * LCD notice before boot continues. Production compiles the check out.
 * Affiliate: menuPages.h and MENU_GLOBAL_SCENE_SUBPAGE.
 */
static void menu_devCheckGlobalSceneSubPage(void)
{
    const Page *scene_page =
        menu_pageRow(MENU_MIDI_PAGE, MENU_GLOBAL_SCENE_SUBPAGE);
    uint8_t bad = (uint8_t)(scene_page->top1 != TEXT_BUS_COMP_MODE ||
                            scene_page->top4 != TEXT_BUS_COMP_SIDECHAIN ||
                            scene_page->top5 != TEXT_BUS_COMP_GR ||
                            scene_page->top6 != TEXT_EMPTY);
    uint8_t sub_page;
    uint16_t t0;

    for (sub_page = (uint8_t)(MENU_GLOBAL_SCENE_SUBPAGE + 1u);
         sub_page < NUM_SUB_PAGES; sub_page++) {
        if (menu_pageRow(MENU_MIDI_PAGE, sub_page)->top1 != TEXT_EMPTY)
            bad = 1u;
    }
    if (!bad)
        return;
    lcd_clear();
    lcd_setcursor(0, 1);
    lcd_string("Menu: cmp page  ");
    lcd_setcursor(0, 2);
    lcd_string("not last (BC18) ");
    lcd_waitForIdle();
    t0 = time_sysTick;
    while ((uint16_t)(time_sysTick - t0) < 1500u) {
        /* diagnostic hold */
    }
}
#endif

/* -----------------------------------------------------------------------
** menu_init — exact port
** ----------------------------------------------------------------------- */
void menu_init(void)
{
    paramToModTargetInit();

    memset(menu_currentPresetNr, 0, sizeof(menu_currentPresetNr));
    memset(parameter_values, 0, sizeof(parameter_values));
    memset(parameters2, 0, sizeof(parameters2));

    /*
     * Filesystem owns the sole 81-byte identity block. Clearing it here keeps
     * early Menu repaints blank without reintroducing Menu-local name storage.
     * Inputs: cold menu initialization. Output: no identity row is valid until
     * HCNAMES entry completes. Affiliates: filesystem_clearIdentityNames().
     */
    filesystem_clearIdentityNames();
    menu_residentNameScratchScene =
        MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;
    menu_residentNameScratchValid = 0u;
    menu_residentNameDirtySceneMask = 0u;
    menu_sceneResidentNameScratchScene =
        MENU_RESIDENT_NAME_SCRATCH_INVALID_SCENE;

    parameter_values[PAR_EUKLID_LENGTH] = 16;
    parameter_values[PAR_EUKLID_STEPS]  = 16;
    parameter_values[PAR_BPM]           = 120;
    parameter_values[PAR_TRACK_SCALE]   = TRACK_SCALE_DEFAULT;
    parameter_values[PAR_OSC_WAVE_INTERP] = 0;
    /*
     * Default AutoSave ON even when no settings file/card can be loaded.
     *
     * Input: cold Menu initialization after parameter_values[] is cleared.
     * Output: one normalized logical policy byte. Why: settings.cfg overlays
     * this value only on mounted-card boots, so Menu must own the universal
     * default. Affiliates: filesystem_resetSettingsToDefaults() and main.c's
     * post-settings autosave policy application.
     */
    parameter_values[PAR_AUTOSAVE_ENABLED] = 1u;
    /* S074 mirrors start at the Scene defaults until Scene apply runs. */
    parameter_values[PAR_BUS_COMP_AMOUNT] = SCENE_BUS_COMP_DEFAULT_AMOUNT;
    parameter_values[PAR_BUS_COMP_TIME] = SCENE_BUS_COMP_DEFAULT_TIME;
    /*
     * Wave interpolation is a sound-engine global that is applied immediately
     * at boot because there is no parser/global-apply pass between zeroed menu
     * defaults and the oscillator runtime state.
     */
    modNode_setWaveInterpEnabled(0);

    /* Switch to voice 1, light MODE1 and voice 1 LEDs */
    // led_setMode2(SELECT_MODE_VOICE);  /* MODE1 lit */
    // menu_switchPage(VOICE1_PAGE);
    menu_shownPattern = 0;
    menu_activeVoice = 0;
#if DEV_MODE_DIAGNOSTIC
    /* S074 BC18: verify the Scene-owned compressor page is still last. */
    menu_devCheckGlobalSceneSubPage();
#endif
    // lcd_clear();
    // led_setActiveVoice(0);

    // menu_repaintAll();
}

void menu_start(void)
{
    led_setActiveVoice(0);
    led_setMode2(SELECT_MODE_VOICE);  /* MODE1 lit */
    menu_switchPage(VOICE1_PAGE);
    lcd_clear();
    menu_repaintAll();
    /*
     * Consume pending boot-reader notices only after audio is live.
     *
     * What: reads (and clears) the boot latch's Case-3 Scene mask and
     * bank-fallback flag exactly once, after menu_start() is reached post
     * audioCodec_init(). Outputs: menu_bootNotice* seeded for the
     * non-blocking overlay sequencer; the accessors consume the latch so no
     * notice can replay on a later poll. Why: boot must never block on
     * notices (§9, S061_AUTOSAVE_READER.md), and these overlays must not
     * fight the pre-audio splash/menu initialization. Affiliates:
     * menu_drainAutosaveBootNotices(), filesystem_bootReaderNoticeSceneMask(),
     * filesystem_bootReaderNoticeBankFallback().
     */
    menu_bootNoticeSceneMask = filesystem_bootReaderNoticeSceneMask();
    menu_bootNoticeBankFlag = filesystem_bootReaderNoticeBankFallback();
}
