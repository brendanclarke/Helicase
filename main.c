/*
 * main.c
 *
 *  Created on: 17.05.2026
 * ------------------------------------------------------------------------------------------------------------------------
 *  Copyright 2026 Brendan Clarke
 *  brendanpaulclarke@gmail.com
 *  https://www.brendanclarke.com
 * ------------------------------------------------------------------------------------------------------------------------
 *  This file is part of the LXR02 Open-Source software.
 * ------------------------------------------------------------------------------------------------------------------------
 *  Redistribution and use of the LXR02 Open-Source, hardware driver code, or any derivative works are permitted
 *  provided that the following conditions are met:
 *
 *       - The code may not be sold, nor may it be used in a commercial product or activity.
 *
 *       - Redistributions that are modified from the original source must include the complete
 *         source code, including the source code for all components used by a binary built
 *         from the modified sources. However, as a special exception, the source code distributed
 *         need not include anything that is normally distributed (in either source or binary form)
 *         with the major components (compiler, kernel, and so on) of the operating system on which
 *         the executable runs, unless that component itself accompanies the executable.
 *
 *       - Redistributions must reproduce the above copyright notice, this list of conditions and the
 *         following disclaimer in the documentation and/or other materials provided with the distribution.
 * ------------------------------------------------------------------------------------------------------------------------
 *   THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
 *   INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 *   DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 *   SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 *   SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 *   WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
 *   USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 * ------------------------------------------------------------------------------------------------------------------------
 */

#include "config.h"
#include "clocks.h"
#include "AudioCodecManager.h"
#include "mixer.h"
#include "lcd.h"
#include "ledHandler.h"
#include "encoder.h"
#include "din.h"
#include "dout.h"
#include "adcPots.h"
#include "endlessPots.h"
#include "buttonHandler.h"
#include "timebase.h"
#include "globals.h"

#include "DrumVoice.h"
#include "Snare.h"
#include "CymbalVoice.h"
#include "HiHat.h"
#include "modulationNode.h"
#include "random.h"
#include "triggerJacks.h"
#include "sequencer.h"
#include "LiveRecord.h"
#include "sequencerTimer.h"
#include "PatternStackService.h"
#include "copyClearSession.h"
#include "EuklidGenerator.h"

#include "MidiDin.h"
#include "MidiIn.h"
#include "MidiNoteModes.h"   /* S096 P3: the note-mode module */
#include "MidiVoiceControl.h"
#include "usb_manager.h"
#include "filesystem.h"
#include "SampleMemory.h"

#include "menu.h"
#include "screensaver.h"
#include "SplashAnimation.h"
#include "ParameterArray.h"
#include "presetManager.h"
#include "BankData.h"
#include "SceneData.h"
#include "InstrumentManager.h"
#include "FxBuffer.h"
#include "EffectsManager.h"

#include "memtest.h"
#include "flashImage.h"
#include <stdint.h>
#include "AutosaveTrace.h"


#define SCB_VTOR (*(volatile uint32_t*)0xE000ED08UL)
#define LCD_LIMIT_TICKS_PER_REFRESH 20 // lazy 20ms rate limit on time_sysTick
/*
 * Explicit production boot pacing at storage ownership boundaries.
 *
 * Developer boot diagnostics drain roughly one LCD frame before each
 * filesystem stage and therefore add incidental latency that production lacks.
 * These two fixed holds reproduce only the boundaries relevant to SD/mount and
 * initial Bank readiness; they do not slow each filesystem tick or runtime I/O.
 */
#define BOOT_SD_POST_MOUNT_SETTLE_MS 50u
#define BOOT_SD_PRE_BANK_SETTLE_MS 50u

static void dsp_init(void)
{
    uint8_t i;

    initRng();
    /*
     * Initialise the shared DTCM audio arena bookkeeping before any DSP
     * runtime exists.
     *
     * Inputs: linker symbols _sfxbuf/_efxbuf. Output: all voice units free,
     * Effect share = whole arena, handoff = "nothing valid". Arena bytes are
     * not touched (no system-level clear; owners clear what they claim).
     * Why here: InstrumentManager (Phase 7 buffer voices) and EffectsManager
     * (Phase 5 step 4) must find valid bookkeeping when they construct.
     * Pre-audio and foreground only. Affiliates: Core/DSP/Effects/FxBuffer.c,
     * STM32F765VIHx_FLASH.ld .dtcm_fxbuf, config.h
     * DEV_FXBUF_FORCE_VOICE_UNITS.
     */
    fxbuf_init();
    /*
     * Initialize InstrumentManager's complete tagged runtime ownership.
     *
     * Inputs: RNG plus the boot-resident active Scene type for each slot.
     * Output: one initialized engine union member per visible slot before any
     * kit/preset value is applied. No engine module owns a permanent native
     * voice, so startup delegates all DSP runtime construction to the manager.
    */
    instrumentManager_runtimeInit();
    /* Build the registry/runtime owner after FxBuffer and before audio. */
    effects_init();
    mixer_init();
    parameterArray_init();

    for (i = 0; i < 6; i++)
        modNode_init(&velocityModulators[i]);
}

static void boot_show_splash(void)
{
    lcd_clear();
    lcd_setcursor(0, 1);
    lcd_data(2);
    lcd_data(3);
    lcd_data(4);
    lcd_string("      voskomm");

    lcd_setcursor(0, 2);
    lcd_data(5);
    lcd_data(6);
    lcd_data(7);
    lcd_string("helicase 0.00");
}

static inline uint32_t irq_getBasepri(void)
{
    uint32_t value;
    __asm volatile("mrs %0, basepri" : "=r"(value));
    return value;
}

static inline void irq_setBasepri(uint32_t value)
{
    __asm volatile("msr basepri, %0" :: "r"(value) : "memory");
    __asm volatile("dsb");
    __asm volatile("isb");
}

static inline uint32_t dsp_maskLowPriorityIrqs(void)
{
    /* Protect only one 32-frame DSP/control subblock from low-priority
    ** service work. BASEPRI leaves the timing-critical sources unmasked:
    ** SysTick, TIM1 encoder capture, TIM3 sequencer, EXTI timestamp edges,
    ** USART3, USB priority above the threshold if configured, and audio DMA.
    ** Do not replace this with cpsid/cpsie around a whole DMA slot; that would
    ** trade audio CPU spikes for avoidable MIDI/UI/clock latency. */
    uint32_t old = irq_getBasepri();
    irq_setBasepri(6u << 4);
    return old;
}

#if DEV_MODE_LOGGING
/*
 * Permanent fault capture (S106 P7, E3; DEV_MODE_LOGGING builds only).
 *
 * What: a HardFault stores one 56-word capsule in the 4 KB backup SRAM at
 * 0x40024000 (it survives the software reset; SRAM2 does not on this device,
 * S106 P5 revisions §9.8) and requests a reset. At the next boot the capsule
 * is written to the AutoSave trace, word by word (stage 'y'), and consumed.
 * Why: the S106 Scene-change crash was found only with a scratch image that
 * did this; a future crash must never be silent (P5 question E3). MemManage,
 * BusFault and UsageFault are not enabled separately, so every fault
 * escalates here. No DWT watch, no DebugMonitor, no render cap (those were
 * for one hunt). Layout: the P5 Appendix A word map minus the watch words.
 * RAM: backup SRAM only (not SRAM1); r4..r11 are pushed on the faulting
 * stack. A logging-off build compiles none of this, and the vector stays the
 * startup file's weak Default_Handler.
 * Rule S099 P3 §0: the emission appends to the RAM trace ring at boot and
 * never blocks or reorders core work; the flush is the trace's own.
 */
#define FAULT_CAPSULE      ((volatile uint32_t *)0x40024000u)
#define FAULT_MAGIC        0x44494147u   /* "DIAG" */
#define FAULT_WORDS        56u
#define FAULT_W_MAGIC      0u
#define FAULT_W_KIND       1u   /* 1 = HardFault */
#define FAULT_W_EXCRET     2u
#define FAULT_W_SP         3u
#define FAULT_W_R0         4u   /* r0 r1 r2 r3 r12 lr pc xpsr: 4..11 */
#define FAULT_W_CFSR       12u
#define FAULT_W_HFSR       13u
#define FAULT_W_DFSR       14u
#define FAULT_W_BFAR       15u
#define FAULT_W_MMFAR      16u
#define FAULT_W_TICK       28u
#define FAULT_W_R4         29u  /* r4..r11: 29..36 */
#define FAULT_W_STACK      37u  /* 16 words above the frame: 37..52 */
#define FAULT_W_RCC_CSR    53u  /* the reset cause read at the next boot */

__attribute__((used, noinline, externally_visible))
void faultCapture_store(const uint32_t *frame, uint32_t exc_return,
                        const uint32_t *r4_r11)
{
    volatile uint32_t *const c = FAULT_CAPSULE;
    const uint32_t *above;
    uint32_t k;

    if (c[FAULT_W_MAGIC] != FAULT_MAGIC) {   /* keep the first fault */
        for (k = 0u; k < FAULT_WORDS; k++)
            c[k] = 0u;
        c[FAULT_W_KIND] = 1u;
        c[FAULT_W_EXCRET] = exc_return;
        c[FAULT_W_SP] = (uint32_t)frame;
        for (k = 0u; k < 8u; k++)
            c[FAULT_W_R0 + k] = frame[k];
        c[FAULT_W_CFSR]  = *(volatile uint32_t *)0xE000ED28u;
        c[FAULT_W_HFSR]  = *(volatile uint32_t *)0xE000ED2Cu;
        c[FAULT_W_DFSR]  = *(volatile uint32_t *)0xE000ED30u;
        c[FAULT_W_BFAR]  = *(volatile uint32_t *)0xE000ED38u;
        c[FAULT_W_MMFAR] = *(volatile uint32_t *)0xE000ED34u;
        c[FAULT_W_TICK]  = (uint32_t)time_sysTick;
        for (k = 0u; k < 8u; k++)
            c[FAULT_W_R4 + k] = r4_r11[k];
        /* the interrupted stack above the frame (26 words with FP state) */
        above = frame + (((exc_return & 0x10u) != 0u) ? 8u : 26u);
        if ((uint32_t)above >= 0x2007C000u &&
            (uint32_t)above + 64u <= 0x20080000u)
            for (k = 0u; k < 16u; k++)
                c[FAULT_W_STACK + k] = above[k];
        c[FAULT_W_MAGIC] = FAULT_MAGIC;
    }
    __asm volatile("dsb");
    *(volatile uint32_t *)0xE000ED0Cu = 0x05FA0004u;   /* AIRCR SYSRESETREQ */
    for (;;) { }
}

/*
 * The vector (overrides the weak alias in startup_stm32f765xx.s:233).
 * r0 = the stacked frame (MSP or PSP by EXC_RETURN bit 2), r1 = EXC_RETURN,
 * r2 = the pushed r4..r11. movw/movt are not needed: no literal is loaded.
 */
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile(
        "tst lr, #4          \n"
        "ite eq              \n"
        "mrseq r0, msp       \n"
        "mrsne r0, psp       \n"
        "push {r4-r11}       \n"
        "mov r2, sp          \n"
        "mov r1, lr          \n"
        "b faultCapture_store\n");
}

/*
 * Boot: enable backup SRAM, emit a capsule left by the last reset, consume it
 * (S106 P7, E3). Called once in main() after sysclk_init().
 * Inputs: the capsule and RCC_CSR. Outputs: up to 57 trace records (stage
 * 'y'); RCC_CSR's reset flags cleared (RMVF). Context: boot, before audio.
 */
static void faultCapture_bootEmit(void)
{
    volatile uint32_t *const c = FAULT_CAPSULE;
    uint32_t k;

    *(volatile uint32_t *)0x40023840u |= (1u << 28);   /* RCC_APB1ENR PWREN */
    (void)*(volatile uint32_t *)0x40023840u;
    *(volatile uint32_t *)0x40007000u |= (1u << 8);    /* PWR_CR1 DBP */
    *(volatile uint32_t *)0x40023830u |= (1u << 18);   /* RCC_AHB1ENR BKPSRAMEN */
    (void)*(volatile uint32_t *)0x40023830u;
    if (c[FAULT_W_MAGIC] == FAULT_MAGIC) {
        c[FAULT_W_RCC_CSR] = *(volatile uint32_t *)0x40023874u;
        for (k = 0u; k < FAULT_WORDS; k++)
            autosaveTrace_record(AUTOSAVE_TRACE_STAGE_FAULT_CAPSULE,
                                 (uint8_t)k, c[k]);
        c[FAULT_W_MAGIC] = 0u;                          /* consumed */
    }
    *(volatile uint32_t *)0x40023874u |= (1u << 24);   /* RCC_CSR RMVF */
}
#endif

static void audio_check_and_render(void)
{
    /*
     * Freeze foreground audio work while codec hardware is deliberately offline.
     *
     * Input: authoritative codec suspension. Output: when suspended, return
     * before querying/filling the queue, draining pending triggers, advancing
     * DSP/control blocks, or committing a buffer; when live, preserve the
     * complete render loop.
     *
     * Why: suspend leaves the queue empty, so without this guard main would
     * still calculate/commit unused slots, and DSP/trigger time must not advance
     * without a DMA consumer. Resume zeroes/restarts hardware and later calls
     * refill it. Affiliates: codec accessor/mutators,
     * voiceControl_processPending(), mixer, and Menu's no-playback lifecycle.
     */
    if (audioCodec_isSuspended())
        return;

    /* Audio render.
    ** Hardware DMA halves stay large enough for scheduling slack, while the
    ** legacy DSP advances in OUTPUT_DMA_SIZE chunks. This keeps EG/LFO/control
    ** cadence aligned with LXR-master even though the F765 codec queue presents
    ** one complete AUDIO_DMA_FRAMES buffer to the I2S DMA layer. */
    while (audioCodec_queueFreeSlots() > 0) {
        sample_mx_t *buf  = audioCodec_getRenderBuffer();
        sample_mx_t *buf2 = audioCodec_getRenderBuffer2();

        for (uint32_t frame = 0; frame < AUDIO_DMA_FRAMES; frame += OUTPUT_DMA_SIZE) {
            uint32_t basepri;
#if DEV_MODE_LOGGING
            /* S101 (S1): the cycle probe's span outside the mixer (the
            ** trigger drain and the ramps), DEV only; mixer.h. */
            const uint32_t probe_start = mixer_probeNow();
#endif
            voiceControl_processPending();
            /* S081 P2 / S087 A: ramps after the step values land (the drain
            ** runs inside voiceControl_processPending()). */
            seq_rampService();
#if DEV_MODE_LOGGING
            mixer_probeOutside(probe_start);
#endif
            basepri = dsp_maskLowPriorityIrqs();
            mixer_calcNextSampleBlock(&buf[frame * 2], &buf2[frame * 2]);
            irq_setBasepri(basepri);
        }
        audioCodec_commitRenderBuffer();
        /*
         * S101 (S101_P1_CPU_INVESTIGATION.md §3.2): the 500 Hz panel input scan
         * after every committed DMA half, so buttons are sampled about every
         * 2.2 ms even when one main-loop pass takes 20 ms or more (a 93 %
         * render load with a 1 ms SD burst in the pass). Returns at once when
         * no scan is due. After the commit, outside the 32-frame loop: no
         * render work moves, and the slot just committed is already queued.
         */
        timebase_serviceFrontPanelInput();
    }
}

/*
 * Give a background Bank load the idle time between audio renders
 * (S082 P2 fix 3), and since S090 P5 (F2) also Load/Save storage work.
 *
 * What: while a background Bank load runs and the filesystem facade is BUSY,
 * runs extra (stall-uncounted) filesystem steps as long as both render slots
 * are full, for at most BG_LOAD_IDLE_FS_BUDGET_US per call. It returns at once
 * when a render slot frees, the facade leaves BUSY, the load ends, or the
 * budget is spent.
 * Why: with audio playing (Scene 17), one filesystem step per main-loop pass
 * makes each Bank child take about a second; the full-queue window is
 * otherwise spent spinning through the loop. Rendering keeps priority: the
 * queue is tested before every step, so a render is delayed by at most one
 * bounded filesystem step, the same bound the main loop already relies on.
 * Limited to background Bank loads so no other workflow's timing changes. It
 * is foreground scheduling only; no DSP work is skipped (DSP CPU policy).
 * Inputs: preset_backgroundBankLoadRunning(), filesystem_status(),
 * audioCodec_isSuspended(), audioCodec_queueFreeSlots(), TIM2 microseconds.
 * Outputs: filesystem progress; completion callbacks may run, as in the
 * regular tick.
 * Accessors: the main loop, once per pass after the regular filesystem_tick().
 * Affiliates: filesystem_tickUncounted(), audio_check_and_render(),
 * BG_LOAD_IDLE_FS_BUDGET_US, preset_tickBackgroundBankLoad().
 */
static void main_serviceBackgroundLoadIdle(void)
{
    uint32_t start;
    uint32_t budget;

    if (audioCodec_isSuspended())
        return;
    /*
     * S090 P5 F2: the same window also serves Load/Save (page open or
     * command active) with LOADSAVE_IDLE_FS_BUDGET_US, the user's "50% more"
     * over the background Bank load budget. Identical render-first rule.
     */
    if (preset_backgroundBankLoadRunning())
        budget = BG_LOAD_IDLE_FS_BUDGET_US;
    else if (menu_loadSaveStorageWaiting())
        budget = LOADSAVE_IDLE_FS_BUDGET_US;
    else
        return;
    start = timebase_tim2Now();
    while (filesystem_status() == FS_STATUS_BUSY &&
           audioCodec_queueFreeSlots() == 0u &&
           timebase_tim2Delta(timebase_tim2Now(), start) < budget) {
        filesystem_tickUncounted();
    }
}

static void midi_service(void)
{
	/*
	 * MIDI receive/transmit service (S083: body moved to MidiIn).
	 *
	 * What: frames DIN input, takes USB input, dispatches consume-then-
	 * route, runs MidiOut's foreground service and flushes USB.
	 * Context: main loop only. Affiliates: midiIn_service().
	 */
	midiIn_service();
	/* S096 P3: the note-mode module's revalidation (MidiNoteModes.c) */
	midiNoteMode_service();
}

static uint8_t prevBtn;
static void main_encoder_check()
{
    int8_t delta = encode_read4();
    uint8_t btn  = encode_readButton();
    if (delta || btn != prevBtn) {
        menu_parseEncoder(delta, btn);
        prevBtn = btn;
    }
}

static void endless_pot_check(void)
{/* Endless pots RV1-RV4 */
    uint8_t i;
    for (i = 0; i < ENDLESS_POT_COUNT; i++) {
        /* endlessPots_getDelta() is int32_t, but RV1-RV4 cannot produce
        ** large single-pass movement in normal use. If main-loop latency
        ** ever grows enough to accumulate big deltas, widen this path. */
        int8_t d = endlessPots_getDelta(i);
        if (d) {
            screensaver_touch();
            menu_parseKnobDelta(i, d);
        }
    }
}

static uint32_t last_repaint_tick;
static void service_knob_repaint()
{
    uint32_t now = time_sysTick;
    if ((now - last_repaint_tick) >= LCD_LIMIT_TICKS_PER_REFRESH)
    {
        last_repaint_tick = now;
        menu_serviceKnobRepaint();
    }
}

static void boot_delayMs(uint16_t ms)
{
    uint16_t t0 = time_sysTick;
    while ((uint16_t)(time_sysTick - t0) < ms) { /* boot-only hold */ }
}

#if DEV_MODE_DIAGNOSTIC
/*
 * FxBf boot diagnostic (DEV_MODE_DIAGNOSTIC only; screen-only, no file I/O).
 *
 * What: shows the linked FX arena size, the Effect share after the dev knob,
 * units in use, and the FxBuffer self-test code for 1.5 s:
 *   "FxBf 124K u00   "
 *   "Shr  124K st0 r0"
 * `r` is the Effect registry self-check code; zero means pass. Why: step 4
 * adds a runtime registry without changing the screen's existing arena proof.
 * Inputs: FxBuffer getters and the immutable Effect registry. Output: LCD
 * rows 1-2 only; no FxBuffer state changes. The hold adds 1.5 s
 * to diagnostic boots only; production boots compile this out entirely.
 * Affiliates: DEV_MODES.md diagnostic list, config.h
 * DEV_FXBUF_FORCE_VOICE_UNITS. libc is discarded by the linker script
 * (/DISCARD/ libc.a), so digits are formatted by hand.
 */
static void boot_formatDec(char *dst, uint32_t value, uint8_t width)
{
    while (width--) {
        dst[width] = (char)('0' + (value % 10u));
        value /= 10u;
    }
}

static void boot_showFxBufDiagnostic(void)
{
    fx_share_t share;
    char row1[17] = "FxBf 000K u00 s0";
    char row2[17] = "Shr  000K st0 r0";
    uint8_t registry_code;

    fxbuf_effectShare(&share);
    boot_formatDec(&row1[5], fxbuf_arenaBytes() / 1024u, 3u);
    boot_formatDec(&row1[11], fxbuf_unitsInUse(), 2u);
    /*
     * S073 Step 2 special-tag self-check digit.
     *
     * What:       displays s<n>, where n is the clamped count of descriptor
     *             rows whose flash tag differs from the old key rules.
     * Why:        gives diagnostic boots an on-device proof of the stringless
     *             writer migration without adding a screen or RAM allocation.
     * Inputs:     instrumentManager_specialTagSelfCheck().
     * Outputs:    row1[15].
     * Accessors:  DEV_MODE_DIAGNOSTIC boot path only.
     * Affiliates: the tagged parameter tables and host tag checker.
     */
    row1[15] = (char)('0' + (int)instrumentManager_specialTagSelfCheck());
    boot_formatDec(&row2[5], share.bytes / 1024u, 3u);
    boot_formatDec(&row2[12], fxbuf_devSelfTestResult(), 1u);
    registry_code = effects_registryCheckResult();
    if (registry_code < 10u)
        row2[15] = (char)('0' + (int)registry_code);
    else
        row2[15] = (char)('A' + (int)registry_code - 10);
    lcd_clear();
    lcd_setcursor(0, 1);
    lcd_string(row1);
    lcd_setcursor(0, 2);
    lcd_string(row2);
    boot_delayMs(1500u);
}
#endif

/*
 * Development-only boot-screen instrumentation.
 *
 * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the user
 * to assess how operations are proceeding. It does not and should not ever add
 * additional file interaction steps, since the diagnostic may be used to
 * assess in-situ file procedures.
 *
 * What: DEV_MODE_DIAGNOSTIC compiles the Boot/FS, FOp/FPhs, FPhs/FSub,
 * and HPhs/HRow OLED observers used to isolate a blocking storage phase. Why:
 * each observer may deliberately drain the LCD queue before filesystem work,
 * which is useful for diagnosis but must never start, stop, or otherwise add
 * a filesystem operation. With screen diagnostic mode disabled, the
 * stage/active-operation macros below compile to no-ops and both filesystem
 * callback arguments become NULL; the underlying boot and `.hcnames` work
 * therefore runs in exactly the same order without any diagnostic display.
 */
#if DEV_MODE_DIAGNOSTIC
static void boot_showHcnamesDiagnostic(uint8_t phase, uint16_t row)
{
    static uint8_t last_phase = 0xffu;
    static uint16_t last_update_tick = 0u;
    uint16_t now = time_sysTick;

    /*
     * Display the live HCNAMES writer coordinate without flooding the async
     * LCD queue.
     *
     * Inputs: phase/row observations from the blocking filesystem wrapper.
     * Output: row 1 shows `HPhs` and the phase number; row 2 shows `HRow` and
     * the next fixed-order SRAM row. Phase changes are displayed immediately,
     * while a streaming/stalled phase refreshes at 100 ms. Requiring room for
     * the complete two-row frame prevents a partial diagnostic from obscuring
     * the coordinate needed after a freeze. This hook observes boot only; it
     * does not pump, acknowledge, or otherwise alter filesystem state.
     */
    if (phase == last_phase &&
        (uint16_t)(now - last_update_tick) < 100u)
        return;
    if (lcd_queueFree() < 34u)
        return;

    last_phase = phase;
    last_update_tick = now;
    /*
     * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the
     * user to assess how operations are proceeding. It does not and should not
     * ever add additional file interaction steps, since the diagnostic may be
     * used to assess in-situ file procedures.
     */
    lcd_diagDisplayInt("HPhs", (int32_t)phase,
                       "HRow", (int32_t)row);
}

static void boot_showFilesystemStage(uint8_t stage)
{
    /*
     * Publish one durable boot milestone before entering a blocking SD step.
     *
     * Input: the stage number documented in HCNAMES_IMPLEMENTATION.md. Output:
     * row 1 displays `Boot` plus that stage; row 2 displays the filesystem
     * facade status observed before the operation begins. lcd_waitForIdle()
     * is intentional diagnostic instrumentation: it guarantees the complete
     * marker has physically reached the OLED before firmware can stall inside
     * the following filesystem call. This helper does not start, pump,
     * acknowledge, or reorder any filesystem operation.
     */
    /*
     * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the
     * user to assess how operations are proceeding. It does not and should not
     * ever add additional file interaction steps, since the diagnostic may be
     * used to assess in-situ file procedures.
     */
    lcd_diagDisplayInt("Boot", (int32_t)stage,
                       "FS", (int32_t)filesystem_status());
    lcd_waitForIdle();
}

static void boot_showActiveFilesystemDiagnostic(void)
{
    static uint8_t last_op = 0xffu;
    static uint8_t last_phase = 0xffu;
    uint8_t op;
    uint8_t phase;

    /*
     * Flush each stage-12 filesystem transition before pumping it.
     *
     * Inputs: read-only operation/phase coordinates from filesystem.c.
     * Output: `FOp` identifies repair=1, Bank=2, Scene=3, Kit=4, flush=5,
     * other=0; `FPhs` is the active private phase. Repeated observations of
     * the same coordinate do nothing. On a transition, lcd_waitForIdle()
     * guarantees the marker is physically visible before filesystem_tick()
     * enters the next phase, including a phase whose first pump never returns.
     * The helper does not mutate or acknowledge filesystem state.
     */
    /*
     * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the
     * user to assess how operations are proceeding. It does not and should not
     * ever add additional file interaction steps, since the diagnostic may be
     * used to assess in-situ file procedures.
     */
    filesystem_getBootDiagnostic(&op, &phase);
    if (op == last_op && phase == last_phase)
        return;

    last_op = op;
    last_phase = phase;
    /*
     * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the
     * user to assess how operations are proceeding. It does not and should not
     * ever add additional file interaction steps, since the diagnostic may be
     * used to assess in-situ file procedures.
     */
    lcd_diagDisplayInt("FOp", (int32_t)op,
                       "FPhs", (int32_t)phase);
    lcd_waitForIdle();
}

static void boot_showFilesystemSubstep(uint8_t substep)
{
    static uint8_t last_substep = 0xffu;

    /*
     * Display the exact blocking component about to run inside repair phase 43.
     *
     * Input: stable FSub code reported synchronously by filesystem.c. Output:
     * row 1 retains the confirmed parent phase (43) and row 2 shows the
     * component substep. Duplicate reports are suppressed. lcd_waitForIdle()
     * guarantees the marker reaches the OLED before the component call begins,
     * so a call that never returns leaves its own number visible. This callback
     * performs no filesystem operation or acknowledgement.
     */
    if (substep == last_substep)
        return;
    last_substep = substep;
    /*
     * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the
     * user to assess how operations are proceeding. It does not and should not
     * ever add additional file interaction steps, since the diagnostic may be
     * used to assess in-situ file procedures.
     */
    lcd_diagDisplayInt("FPhs", 43,
                       "FSub", (int32_t)substep);
    lcd_waitForIdle();
}

#define BOOT_HCNAMES_DIAGNOSTIC_CALLBACK boot_showHcnamesDiagnostic
#define BOOT_SUBSTEP_DIAGNOSTIC_CALLBACK boot_showFilesystemSubstep
#else
/*
 * Production substitutions deliberately avoid evaluating filesystem status or
 * touching the LCD. NULL callbacks also prevent filesystem.c from entering any
 * observer path while preserving the writer and repair state machines.
 */
#define boot_showFilesystemStage(stage) ((void)(stage))
#define boot_showActiveFilesystemDiagnostic() ((void)0)
#define BOOT_HCNAMES_DIAGNOSTIC_CALLBACK NULL
#define BOOT_SUBSTEP_DIAGNOSTIC_CALLBACK NULL
#endif

/*
 * Sample catalogue boot notice (S087 stage C).
 *
 * What:       when sampleMemory_catalogueState() is STALE (a v1 install from
 *             an older firmware), show "Samples invalid" / "reload samples"
 *             for about two seconds; EMPTY and V2 show nothing.
 * Why:        S087 P0 §5.2: v1 data is not readable as catalogue v2; the user
 *             must reinstall from the card.
 * Inputs:     the catalogue state.  Outputs: the LCD notice.
 * Affiliates: SampleMemory.c sampleMemory_catalogueState();
 *             menu_loadSamplesModal().
 */
static void boot_showSampleCatalogueNotice(void)
{
    uint16_t t0;

    if (sampleMemory_catalogueState() != SAMPLE_CATALOGUE_STALE)
        return;
    lcd_clear();
    lcd_home();
    lcd_string("Samples invalid");
    lcd_setcursor(0, 2);
    lcd_string("reload samples");
    lcd_waitForIdle();
    t0 = time_sysTick;
    while ((uint16_t)(time_sysTick - t0) < 2000u) {
        /* Hold the notice long enough to read before the splash continues. */
    }
}

int main(void)
{
    #define EXTI_IMR (*((volatile uint32_t *)0x40013C00UL))
    #define EXTI_PR  (*((volatile uint32_t *)0x40013C14UL))
    uint8_t show_unsupported_card_warning = 0;

    EXTI_PR  = 0xFFFFFFFFUL;
    EXTI_IMR = 0x00000000UL;

    sysclk_init();
#if DEV_MODE_LOGGING
    /* S106 P7 (E3): emit and consume a fault capsule from before the reset. */
    faultCapture_bootEmit();
#endif
    SCB_VTOR = APP_FLASH_ORIGIN;
    __asm volatile("cpsie i" ::: "memory");
    time_initSysTick();

    lcd_init();
    lcd_tim7_init();
    boot_show_splash();
    // splashAnimation_play();
    encode_init();
    din_init();
    dout_init();

    endlessPots_init();
    adc_init();
    led_init();
    time_initTimer();

    /*
     * Verify the flash image before anything else depends on it (S073).
     *
     * Inputs: the stamped per-sector CRCs at the end of the load image.
     * Output: silent on success; otherwise an LCD report held until BAR1.
     * Why here: LCD, TIM6 ticks and PB7 (din_init) are live, and no sample,
     * DSP or storage code has run yet. Affiliates: flashImage.h.
     */
    flashImage_verifyAtBoot();

    triggerJacks_init();
    sampleMemory_init();
    boot_showSampleCatalogueNotice();
    /*
     * Establish retained Scene type ownership before constructing tagged DSP
     * runtime members.
     *
     * Inputs: power-on Scene/Bank SRAM. Outputs: scene_initAll() writes a
     * valid descriptor type into every resident instrument slot before
     * dsp_init() calls instrumentManager_runtimeInit(). This order is required
     * because DRM is enum value zero: initializing runtime first would mistake
     * raw BSS for six valid Drum assignments and let a loaded Snare/Cymbal/Hat
     * descriptor write through the wrong tagged member until a later switch.
     * Bank init remains adjacent because boot may load a Bank, an empty Bank,
     * a root Scene fallback, or a root Kit fallback from this defined state.
     * Affiliates: SceneData's default-type construction, BankData container
     * identity, InstrumentManager tagged slots, and Preset's post-load apply.
     */
    scene_initAll();
    bank_init();
    dsp_init();
#if DEV_MODE_DIAGNOSTIC
    /* Screen-only FxBuffer proof; see boot_showFxBufDiagnostic(). */
    boot_showFxBufDiagnostic();
#endif
    seq_init();
    euklid_init();

    midiDin_init();
    usb_init();
    adc_checkPots();

    /* Memory layout test (one-shot, gated on MEMTEST_ENABLED in config.h).
    ** Uncomment to enable: */
    // memtest_run();

    /* -----------------------------------------------------------------
    ** SD card init — BEFORE audioCodec_init().
    **
    ** filesystem_initCardAndMountBlocking() brings the card to SPI mode,
    ** initializes asyncfatfs, and polls until the filesystem is ready.
    ** Then the initial kit + globals are loaded. This is all blocking,
    ** but audio isn't running yet so there's nothing to starve.
    **
    ** After audioCodec_init(), all SD operations are non-blocking.
    ** ----------------------------------------------------------------- */
    {
        /*
         * Open the timeout-logging window around only pre-audio filesystem work.
         *
         * DEV_MODE_LOGGING writes operation codes to file for use in debugging.
         * It must never print anything to the screen or otherwise delay
         * operations unnecessarily since logging may be used to assess timing
         * failures in other modules that might otherwise be obscured by screen
         * write delays.
         *
         * Input is the idle boot storage facade; output enables eight-byte
         * operation capture and cooperative ten-second deadlines until the
         * common exit below. Why: runtime Menu/Preset/autosave work must never
         * inherit diagnostic dirty-abandon behavior. Affiliates:
         * filesystem_bootLoggingEnd() and audioCodec_init().
         */
        filesystem_bootLoggingBegin();
        /*
         * DEV_LOGGING_IWDG (config.h): starts the independent watchdog for
         * this boot and, only if the previous boot's reset cause was the
         * IWDG itself, replays its retained last-known boot-log code to
         * bootlog.bin before continuing. A no-op when the flag is 0.
         */
        filesystem_devIwdgBootCheck();
        /*
         * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for
         * the user to assess how operations are proceeding. It does not and
         * should not ever add additional file interaction steps, since the
         * diagnostic may be used to assess in-situ file procedures.
         */
        boot_showFilesystemStage(1u);  /* card init + asyncfatfs mount */
        uint8_t sd_ok = filesystem_initCardAndMountBlocking();
        show_unsupported_card_warning = filesystem_bootDetectedUnsupportedCard();

        /* Menu init — must be before preset load (memsets parameter_values) */
        menu_init();
        /*
         * Mount can publish a timeout before Menu initialization, but Menu is
         * still required by the runtime path reached after recovery. Input is
         * the latched mount result; output jumps to the one cleanup path only
         * after that mandatory initialization. Affiliate: MOUNTSD logging.
         */
        if (filesystem_bootLoggingTimedOut())
            goto boot_filesystem_timeout;

        if (sd_ok) {
            /*
             * Separate a ready mount from the first root-directory scan.
             *
             * Inputs: SD SPI initialization and asyncfatfs mount both reported
             * ready, and Menu initialization has completed. Output: a bounded
             * 50 ms pre-audio hold before filesystem_requestScanKits() starts
             * the first product traversal. This tests and covers cards whose
             * controller needs a short post-mount quiet interval; no cache,
             * filesystem status, or retained SRAM state changes during it.
             */
            timebase_holdPreAudioMs(BOOT_SD_POST_MOUNT_SETTLE_MS);

            /*
             * Repair directory tails before the first traversal (S090 P3).
             *
             * What: writes the FAT end marker after the last live entry of
             * the root, /Scene, /Kit, /Bank, /Pattern, /Instrument and every
             * /Instrument subdirectory when deleted entries follow it.
             * Why: a used card's root had 922 trailing deleted entries and no
             * marker, so every miss scanned 64 sectors and a Scene Save took
             * tens of seconds while playing (SD_CARD_TEST_3/4). Running first
             * makes every later boot read benefit too. No display change; a
             * deadline expiry takes the common timeout path like every other
             * pre-audio stage.
             * Affiliates: filesystem_trimDirectoryTailsBlocking(),
             * afatfs_trimDirectoryTailBegin()/Continue().
             */
            (void)filesystem_trimDirectoryTailsBlocking();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;

            /*
             * Make the library folders before anything reads them (S107 P3).
             *
             * What: creates /Bank, /Kit, /Scene, /Pattern, /Instrument and
             * every Instrument family root's folder that is missing, and
             * records which libraries are usable
             * (filesystem_ensureLibraryFoldersBlocking()). It only ever adds
             * a missing directory: nothing existing is deleted, renamed,
             * truncated or written inside; a same-name file refuses.
             * Why: a missing folder used to be found by the first browse, which
             * then ran the recovery chain under the Menu's input lock (S107 P3
             * plan §1). Here, after the trim (the trim stays the first
             * directory reader) and before settings, every scan, index and load
             * below sees the folders. A library that could not be made is
             * unavailable for the session; boot carries on. A deadline expiry
             * takes the common timeout path like the other pre-audio steps.
             * Affiliates: filesystem_libraryAvailable(), Menu's empty-list and
             * refusal paths.
             */
            (void)filesystem_ensureLibraryFoldersBlocking();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;

            /*
             * Load keyed settings before any initial Bank choice or autosave
             * file decision.
             *
             * Inputs: mounted card, initialized Menu parameter storage, and
             * the completed post-mount settle. Outputs: Global runtime values,
             * active_bank, and the AutoSave byte are available before their
             * first consumers. Why: the former late
             * stage loaded settings only after Bank/fallback selection, making
             * active_bank and AutoSave OFF ineffective during boot. Preset's
             * pre-audio completion applies Globals synchronously and a missing
             * file retains defaults. Affiliates: filesystem settings parser,
             * BankData restore slot, HCNAMES' later Bank-load publication, and
             * the policy call below.
             */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(2u);
            preset_loadGlobals();
            while (preset_getStatus() == PRESET_LOAD_IN_PROGRESS &&
                   !filesystem_bootLoggingTimedOut())
                filesystem_tick();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;
            menu_pollPresetStatus();  /* apply globals + ack */
            filesystem_setAutosaveEnabled(
                parameter_values[PAR_AUTOSAVE_ENABLED]);

            /*
             * Load the MIDI Learn table from midilrn.cfg (S083 §16).
             *
             * Inputs: mounted card, settings already applied. Output: the
             * Learn table, after a leftover midilrn.tmp is promoted or
             * discarded. A missing file is an empty table and a bad file
             * never fails boot (the op always completes DONE). Why here:
             * pre-audio, so the blocking poll is allowed, and before any
             * MIDI input can apply a learned CC. Affiliates:
             * filesystem_requestLoadMidiLearn(), filesystem_loadMidiLearn_tick().
             */
            if (filesystem_requestLoadMidiLearn(NULL)) {
                while (filesystem_status() == FS_STATUS_BUSY &&
                       !filesystem_bootLoggingTimedOut())
                    filesystem_tick();
                if (filesystem_bootLoggingTimedOut())
                    goto boot_filesystem_timeout;
                filesystem_ack();
            }

            /*
             * (The root-level `.hcindex` boot marker generation has been moved
             * to run after the Instrument scan so it can write the cache).
             */

            /* Synchronous kit scan (blocking at boot, OK) */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(3u);
            filesystem_requestScanKits(NULL);
            while (filesystem_status() == FS_STATUS_BUSY)
                filesystem_tick();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;
            filesystem_ack();

            /*
             * Persist the just-scanned Kit names in slot order.
             *
             * The filesystem owns one shared name cache, so this write must
             * happen before the Scene scan reuses that cache. Empty 000..999
             * rows are retained in `/Kit/.hcindex`; their position, not
             * alphabetic order, is the library identity used by Load/Save.
             */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
            */
            boot_showFilesystemStage(4u);
            /*
             * Do not discard the Kit-index result at boot.
             *
             * Inputs: completed repair/quarantine/index work. Output: timeout
             * and ordinary I/O abort both enter the bounded boot-failure record
             * path before later scans can conceal the retained KITQUAR detail.
             * Why: an interrupted quarantine is neither a valid empty library
             * nor authorization to continue into the Scene scan.
             */
            if (!filesystem_createLibraryIndexBlocking(
                    FS_LIBRARY_INDEX_KIT)) {
                if (filesystem_bootLoggingTimedOut())
                    goto boot_filesystem_timeout;
                goto boot_filesystem_failure;
            }
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;

            /*
             * Synchronous Scene/ scan.
             *
             * Inputs: mounted SD card before audio starts. Output: the root
             * Scene library cache is populated so Load:[Scene] can browse
             * numbered Scene folders without kicking off a scan from the menu
             * foreground. This mirrors Kit/ scan timing and is safe here
             * because audio rendering has not started yet.
             */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(5u);
            filesystem_requestScanScenes(NULL);
            while (filesystem_status() == FS_STATUS_BUSY)
                filesystem_tick();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;
            filesystem_ack();

            /*
             * Persist root Scene names before the shared cache is reused by
             * any later library operation. Scenes intentionally use the root
             * `/Scene/` directory; Bank-local child Scenes are not included in
             * this index and remain Bank operation scratch.
             */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(6u);
            (void)filesystem_createLibraryIndexBlocking(
                FS_LIBRARY_INDEX_SCENE);
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;

            /*
             * Synchronous Bank/ scan.
             *
             * Inputs: mounted SD card and the root Bank directory. Output:
             * filesystem's root Bank cache is ready before the boot load
             * chooses the first available Bank. This scan is separate from
             * Scene/ because Bank-local children use a two-digit namespace and
             * must not populate the root Scene library browser.
             */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(7u);
            filesystem_requestScanBanks(NULL);
            while (filesystem_status() == FS_STATUS_BUSY)
                filesystem_tick();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;
            filesystem_ack();

            /*
             * Persist the root Bank scan in slot order before the shared name
             * cache is reused by Instrument boot indexing. Bank-local child
             * Scenes are intentionally excluded; `/Bank/.hcindex` contains
             * only the root Bank display name for each 000..999 row.
             */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(8u);
            (void)filesystem_createLibraryIndexBlocking(
                FS_LIBRARY_INDEX_BANK);
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;

            /*
             * Synchronous Pattern/ scan.
             *
             * Inputs: the mounted card and the numbered `/Pattern/` root.
             * Output: the v4 Pattern library cache/index is ready before the
             * Load/Save menu is exposed. Pattern files are named
             * `NNN <name>.pat`; this pass preserves the same slot-ordered
             * blank rows as Kit, Scene, and Bank without entering any Scene
             * child directory.
             */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(9u);
            filesystem_requestScanPatterns(NULL);
            while (filesystem_status() == FS_STATUS_BUSY)
                filesystem_tick();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;
            filesystem_ack();
            if (!filesystem_createLibraryIndexBlocking(
                    FS_LIBRARY_INDEX_PATTERN)) {
                if (filesystem_bootLoggingTimedOut())
                    goto boot_filesystem_timeout;
                goto boot_filesystem_failure;
            }
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;

            /*
             * Scan and create fresh per-type `.hcindex` files one type at a
             * time. The filesystem owns one shared Instrument name cache, so
             * each scan is written before that cache is disposed for the next
             * registry type. The blocking helper is restricted to boot, before
             * audio starts; runtime Save refreshes use the same state machine
             * through filesystem_tick().
             */
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(10u);
            (void)filesystem_createBootIndexBlocking();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;

            /*
             * Settle the final boot index write before reloading/using Bank.
             *
             * Inputs: every root and typed Instrument `.hcindex` pass has
             * completed through its close/flush gate. Output: a fixed 50 ms
             * pre-audio boundary before `/Bank/.hcindex` is read and the
             * initial Bank payload begins. This mirrors the useful latency
             * formerly supplied by diagnostic stages 8/9 without inserting
             * sleeps into any Save, filesystem tick, or DSP/runtime path.
             */
            timebase_holdPreAudioMs(BOOT_SD_PRE_BANK_SETTLE_MS);

            /*
             * Boot through the current top-level container ladder.
             *
             * Inputs: scan caches populated above and settings.cfg already
             * loaded. Output: the last successfully loaded/saved Bank slot
             * loads first, defaulting to Bank 000 when settings are absent. If
             * that Bank
             * contains no child Scene, menu_pollPresetStatus() acknowledges the
             * successful Bank identity load and starts the root Scene/root Kit
             * fallback. The bounded two-pass loop below exists for that valid
             * empty-Bank case: first pass completes Bank, second pass completes
             * the fallback payload if one was posted.
             */
            {
                uint16_t boot_bank_slot = bank_restoreBankSlot();
                uint8_t boot_restored_winner = 0u;

                /*
                 * Instrument index generation above intentionally disposed
                 * the one shared name cache. Rehydrate the root Bank index
                 * before selecting the initial container; otherwise the Bank
                 * directory can exist on the card while the cache reports no
                 * valid Bank slot and the boot load silently falls through.
                 */
                /*
                 * DEV_MODE_DIAGNOSTIC displays runtime information on the
                 * screen for the user to assess how operations are proceeding.
                 * It does not and should not ever add additional file
                 * interaction steps, since the diagnostic may be used to
                 * assess in-situ file procedures.
                */
                boot_showFilesystemStage(10u);
                /*
                 * A failed Bank-index read is not an empty Bank index.
                 *
                 * Inputs: a mounted card and the preceding boot scan state.
                 * Output: only a completed successful index is acknowledged;
                 * rejection or terminal error enters the shared failure record
                 * path. Why: acknowledging here would discard the retained
                 * BIDXLOAD detail before Bank fallback could distinguish error
                 * from an intentionally empty library.
                 */
                if (!filesystem_requestLoadBankIndex(NULL))
                    goto boot_filesystem_failure;
                while (filesystem_status() == FS_STATUS_BUSY)
                    filesystem_tick();
                if (filesystem_bootLoggingTimedOut())
                    goto boot_filesystem_timeout;
                if (filesystem_status() != FS_STATUS_DONE)
                    goto boot_filesystem_failure;
                filesystem_ack();

                /*
                 * Stage 10b: validate autosave winner before Bank Load decision.
                 *
                 * What: streaming CRC32C validation of .hcprms1/.hcprms2 to
                 * determine if a valid Bank-matching autosave winner exists.
                 * Inputs: BankData with active_bank from settings.cfg (stage 2),
                 * mounted card with index files (stages 3-10). Outputs: internal
                 * filesystem winner state consulted by stage 11. Why: winner
                 * must be known before the Bank Load decision; the existing
                 * ensureAutosaveFilesBlocking (post-stage-12) only creates
                 * files, never validates. Affiliates: §4 S061_AUTOSAVE_READER.md,
                 * filesystem_validateAutosaveWinnerBlocking(),
                 * filesystem_autosaveBootReaderBlocking().
                 */
                if (filesystem_autosaveEnabled()) {
                    boot_showFilesystemStage(10u);
                    (void)filesystem_validateAutosaveWinnerBlocking();
                    if (filesystem_bootLoggingTimedOut())
                        goto boot_filesystem_timeout;
                }

                /*
                 * boot_bank_slot is the root Bank cache coordinate retained in
                 * BankData. It is read once so the existence check and load
                 * request use the same value. The Bank loader receives an
                 * all-Scenes mask because only the selected Bank folder knows
                 * which child Scenes actually exist; it intersects this
                 * request with the discovered child-present mask before
                 * loading.
                 */
                /*
                 * DEV_MODE_DIAGNOSTIC displays runtime information on the
                 * screen for the user to assess how operations are proceeding.
                 * It does not and should not ever add additional file
                 * interaction steps, since the diagnostic may be used to
                 * assess in-situ file procedures.
                 */
                filesystem_setBootSubstepDiagnostic(
                    BOOT_SUBSTEP_DIAGNOSTIC_CALLBACK);
                /*
                 * DEV_MODE_DIAGNOSTIC displays runtime information on the
                 * screen for the user to assess how operations are proceeding.
                 * It does not and should not ever add additional file
                 * interaction steps, since the diagnostic may be used to
                 * assess in-situ file procedures.
                */
                boot_showFilesystemStage(11u);
                /*
                 * Stage 11: autosave winner path or canonical library Bank Load.
                 *
                 * What: a valid Bank-slot-matching winner (stage 10b) makes
                 * this stage call filesystem_autosaveBootReaderBlocking() to
                 * populate resident SRAM from the winner record and .hcnames
                 * (Cases 1/2/3). When the reader declines (no winner, an
                 * empty-Bank record, or a restore failure) the canonical
                 * preset_loadBank() ladder runs instead and latches the
                 * whole-Bank dirty mark (§8) so it replays once mutation
                 * tracking enables — preserving today's unconditional
                 * ensure-time Bank re-mark. A boot-deadline timeout during
                 * the reader takes the timeout path. Inputs: fs_boot_winner
                 * from stage 10b, boot_bank_slot. Outputs: resident Scenes
                 * populated either way; boot latch (§8) populated on the
                 * canonical path. Affiliates: §4 S061_AUTOSAVE_READER.md,
                 * filesystem_autosaveBootReaderBlocking(),
                 * filesystem_setBootLatchBankFallback().
                 */
                if (filesystem_hasBootWinner()) {
                    boot_restored_winner =
                        filesystem_autosaveBootReaderBlocking();
                    if (filesystem_bootLoggingTimedOut())
                        goto boot_filesystem_timeout;
                }
                /*
                 * HCNAMES-authoritative boot load between reader and canonical fallback.
                 *
                 * What: when the winner reader could not restore (no valid winner, Bank
                 * mismatch, or reader decline), tries the special-case load driven
                 * entirely by .hcnames — valid only when the register Bank row equals
                 * the settings.cfg boot Bank and every register row is refreshed. Why:
                 * that is exactly the state left by "load Bank in menu, power off before
                 * menu exit", and in it the register fully names every library source;
                 * proceeding from it respects all Scene/Kit/Instrument overrides that a
                 * canonical wholesale Bank Load would discard. Inputs:
                 * boot_restored_winner. Outputs: either the authoritative load
                 * completes and the canonical ladder is skipped, or the ladder runs
                 * unchanged. Affiliates:
                 * filesystem_bootHcnamesAuthoritativeLoad(),
                 * filesystem_autosaveBootReaderBlocking(), main.c stage 11/12.
                 */
                if (!boot_restored_winner && filesystem_autosaveEnabled()) {
                    boot_restored_winner =
                        filesystem_bootHcnamesAuthoritativeLoad();
                    if (filesystem_bootLoggingTimedOut())
                        goto boot_filesystem_timeout;
                }
                if (!boot_restored_winner &&
                    filesystem_bankSlotExists(boot_bank_slot)) {
                    /*
                     * A rejected Bank Load has no callback to report it later.
                     *
                     * Inputs: the verified root Bank slot and all-children
                     * mask. Output: the accepted request enters Preset's normal
                     * completion path; rejection records a boot failure now.
                     * Why: silently entering the fallback ladder here would
                     * hide the retained BANKLOAD/BIDXLOAD diagnostic code.
                     */
                    if (!preset_loadBank(boot_bank_slot, 0xffffu, 0u,
                                        PRESET_BANK_LOAD_BOOT))
                        goto boot_filesystem_failure;
                    /*
                     * The canonical Bank Load fallback path was used.
                     *
                     * What: stage 11 restored through preset_loadBank(), so the
                     * whole-Bank dirty mark is deferred through the §8 latch
                     * and replayed by ensureAutosaveFilesBlocking() once
                     * mutation tracking enables. Inputs: an accepted Bank Load
                     * request with AutoSave policy enabled (an OFF session has
                     * no autosave context and a later runtime ON re-marks the
                     * whole Bank itself). Outputs: fs_boot_latch.bank_fallback
                     * set. Why: marker calls during boot are documented no-ops,
                     * and this preserves the former unconditional ensure-time
                     * Bank re-mark until the Phase 5 winner reader replaces
                     * this path for Bank-matching winners. Affiliates:
                     * filesystem_setBootLatchBankFallback(),
                     * filesystem_replayBootLatch().
                     */
                    if (filesystem_autosaveEnabled())
                        filesystem_setBootLatchBankFallback();
                } else if (!boot_restored_winner) {
                    /* No Bank is available: load the root Scene index before
                     * asking the existing fallback ladder to choose Scene/Kit.
                     * This cache transition is safe because no Bank payload is
                     * being loaded in this branch. */
                    /* A failed root Scene-index read is not an empty Scene
                     * library. Check request acceptance and terminal status
                     * before acknowledgement so failure logging retains the
                     * storage boundary instead of silently selecting Kit. */
                    if (!filesystem_requestLoadSceneIndex(NULL))
                        goto boot_filesystem_failure;
                    while (filesystem_status() == FS_STATUS_BUSY)
                        filesystem_tick();
                    if (filesystem_bootLoggingTimedOut())
                        goto boot_filesystem_timeout;
                    if (filesystem_status() != FS_STATUS_DONE)
                        goto boot_filesystem_failure;
                    filesystem_ack();
                    if (filesystem_sceneSlotExists(
                            filesystem_firstSceneSlot())) {
                        preset_loadFirstAvailableSceneOrKit();
                    } else {
                        /* The Scene index is empty, so replace it with the
                         * Kit index before asking the same fallback helper to
                         * choose the first available Kit. */
                        /* A failed root Kit-index read is not an empty Kit
                         * library. Preserve its terminal error before the
                         * fallback helper can treat the cache as empty. */
                        if (!filesystem_requestLoadKitIndex(NULL))
                            goto boot_filesystem_failure;
                        while (filesystem_status() == FS_STATUS_BUSY)
                            filesystem_tick();
                        if (filesystem_bootLoggingTimedOut())
                            goto boot_filesystem_timeout;
                        if (filesystem_status() != FS_STATUS_DONE)
                            goto boot_filesystem_failure;
                        filesystem_ack();
                        /*
                         * S107 P3 (D8): no Bank, no winner, no Scene and no
                         * Kit restored anything, so Scene 1 keeps
                         * scene_initAll()'s reset Drum x3, Snare, Cymbal,
                         * HiHat. Their rows get source `i`
                         * (filesystem_seedInitInstrumentNames()) and read
                         * `-init-`, not `Empty`. RAM only; the next HCNAMES
                         * write publishes them.
                         */
                        if (!preset_loadFirstAvailableSceneOrKit())
                            filesystem_seedInitInstrumentNames();
                    }
                }
            }
            /*
             * DEV_MODE_DIAGNOSTIC displays runtime information on the screen
             * for the user to assess how operations are proceeding. It does
             * not and should not ever add additional file interaction steps,
             * since the diagnostic may be used to assess in-situ file
             * procedures.
             */
            boot_showFilesystemStage(12u);
            for (uint8_t boot_load_pass = 0u;
                 boot_load_pass < 2u;
                 boot_load_pass++) {
                while (preset_getStatus() == PRESET_LOAD_IN_PROGRESS &&
                       !filesystem_bootLoggingTimedOut()) {
                    /*
                     * DEV_MODE_DIAGNOSTIC displays runtime information on the
                     * screen for the user to assess how operations are
                     * proceeding. It does not and should not ever add
                     * additional file interaction steps, since the diagnostic
                     * may be used to assess in-situ file procedures.
                     */
                    boot_showActiveFilesystemDiagnostic();
                    filesystem_tick();
                }
                /*
                 * Preset retains LOAD_IN_PROGRESS when its filesystem callback
                 * is deliberately abandoned. Input is the watchdog latch;
                 * output leaves before menu_pollPresetStatus() can apply an
                 * incomplete stage or post a fallback request. Affiliates:
                 * preset_ackStatus() in the common timeout cleanup.
                 */
                if (filesystem_bootLoggingTimedOut())
                    goto boot_filesystem_timeout;
                /*
                 * Distinguish failed Bank Load from successful empty Bank
                 * before Menu consumes Preset completion.
                 *
                 * Inputs: terminal Preset status and its filesystem-derived
                 * success bit. Output: a failure enters the bounded bootlog
                 * recovery; only success may let Menu post the Scene/Kit
                 * fallback for a valid empty Bank. Why: acknowledgement would
                 * otherwise hide a normal load error from file logging.
                 */
                if (preset_getStatus() == PRESET_UPDATE_READY &&
                    !preset_getCompletedOk()) {
                    goto boot_filesystem_failure;
                }
                menu_pollPresetStatus();  /* apply Bank/Scene/Kit + ack */
                if (preset_getStatus() != PRESET_LOAD_IN_PROGRESS)
                    break;
            }
            filesystem_setBootSubstepDiagnostic(NULL);

            /*
             * Do not regenerate `/.hcnames` from resident SRAM at boot.
             *
             * Inputs: the initial Bank/Scene/Kit fallback ladder above has
             * completed. Output: existing root HCNAMES Scene rows survive
             * boot unchanged. Scene names are now card-owned metadata and no
             * longer exist in scene_t, so the old snapshot writer would erase
             * every unselected Scene row after a mask-selective Bank Load.
             * Successful root Scene/Bank operations create or update only the
             * rows they own through the shared cache; no boot-time directory
             * scan or second SRAM name store is required. Affiliates:
             * filesystem_loadBankDirectory_tick(), root Scene updates, and
             * the retained diagnostic stage numbering (stage 12 is skipped).
             */

            /*
             * Restore per-Scene Pattern AutoSave files after the canonical
             * Scene/Bank Pattern loads and before runtime AutoSave setup.
             * Inputs: the mounted card's `.patNNa`/`.patNNb` pair, restored
             * HCNAMES provenance, and resident Bank Scene presence. Output:
             * only nonzero-generation `@`-provenance winners replace the
             * directory/default Pattern; every winner generation becomes the
             * next background-drain baseline. A Scene/Kit/default fallback is
             * deliberately not an autosave context, so its directory/default
             * Pattern remains authoritative. Affiliates:
             * filesystem_patternAutosaveBootReaderBlocking(),
             * filesystem_autosaveBootReaderBlocking(), and PatternData.
             */
            if (bank_hasResidentBank() && filesystem_autosaveEnabled()) {
                filesystem_patternAutosaveBootReaderBlocking();
                if (filesystem_bootLoggingTimedOut())
                    goto boot_filesystem_timeout;
            }

            /*
             * Establish the two working-Bank delta-register files only after
             * the complete Bank-or-fallback ladder and globals operation have
             * released filesystem ownership.  A Scene/Kit/default fallback is
             * deliberately not an autosave context: no Bank slot was loaded,
             * so the wrapper returns without card I/O.  This first pass creates
             * only missing baseline files; it neither reads an overlay nor
             * marks a record active before audio starts.
             */
            if (bank_hasResidentBank() && filesystem_autosaveEnabled()) {
                (void)filesystem_ensureAutosaveFilesBlocking();
                if (filesystem_bootLoggingTimedOut())
                    goto boot_filesystem_timeout;
            }
            /*
             * Release both autonomous writer gates only after blocking boot SD
             * ownership is complete.
             *
             * Inputs: successful settings/Bank/fallback and optional AutoSave
             * ensure. Outputs: boot provenance dirty events receive a fresh
             * one-second deadline, and runtime AutoSave setup may be queued if
             * an enabled resident Bank still lacks authorization. No file is
             * opened by this call. Why: background work must never interleave
             * with the pre-audio ladder. Affiliates: filesystem_tick()'s
             * settings and autosave schedulers.
             */
            filesystem_enableRuntimeSettingsWrites();
        } else {
            /* SD card not detected — menu_init already ran above */
            /*
             * No-card operation (S107 P3, D7/D8). Nothing to call here:
             * - no library is available and filesystem_cardMounted() is 0
             *   (fs_library_ready stays 0), so filesystem_start() refuses every
             *   operation and the Menu shows Bank / Kit / Scene / Pattern Load
             *   empty, offers only `-init-` for every Instrument type, and
             *   refuses Save and Samples with the error overlay;
             * - AutoSave, settings and MIDI Learn writes stay off (their gates
             *   open only in the card branch above);
             * - Scene 1 is scene_initAll()'s Drum x3, Snare, Cymbal, HiHat, all
             *   reset, and every Instrument row reads `-init-`
             *   (filesystem_residentInstrumentName()).
             */
        }

        goto boot_filesystem_done;

boot_filesystem_timeout:
        /*
         * Preserve timeout identity, then share the confirmed-failure cleanup.
         *
         * A watchdog timeout is one specific boot filesystem failure. It must
         * not apply Preset work or retry the failed storage ladder before the
         * bounded recovery writer records the retained operation/detail code.
         */
        goto boot_filesystem_failure;

boot_filesystem_failure:
        /*
         * Abandon the remaining SD boot ladder and make one bounded log attempt.
         *
         * DEV_MODE_LOGGING writes operation codes to file for use in debugging.
         * It must never print anything to the screen or otherwise delay
         * operations unnecessarily since logging may be used to assess timing
         * failures in other modules that might otherwise be obscured by screen
         * write delays.
         *
         * Inputs: a confirmed timeout or ordinary boot filesystem failure,
         * possibly an installed substep observer, and possibly
         * PRESET_LOAD_IN_PROGRESS. Outputs: observers and Preset ownership are
         * cleared, then the filesystem facade remounts once and attempts the
         * exact eight-byte `/bootlog.bin` write. Its result never gates startup.
         * Why: applying an abandoned Preset stage or retrying the storage ladder
         * could recreate the splash hang, while silently acknowledging an
         * ordinary failure would discard the only retained diagnostic detail.
         * Affiliates: filesystem_writeBootFailureLogBlocking() and the common
         * pre-audio continuation below.
         */
        filesystem_setBootSubstepDiagnostic(NULL);
        if (preset_getStatus() != PRESET_IDLE)
            preset_ackStatus();
        (void)filesystem_writeBootFailureLogBlocking();

boot_filesystem_done:
        /*
         * Disable logging abort semantics on every route to runtime.
         *
         * DEV_MODE_LOGGING writes operation codes to file for use in debugging.
         * It must never print anything to the screen or otherwise delay
         * operations unnecessarily since logging may be used to assess timing
         * failures in other modules that might otherwise be obscured by screen
         * write delays.
         *
         * Inputs: normal completion, no-card mount failure, or completed/failed
         * recovery. Output: the retained code remains observational, but no
         * runtime operation is armed or timed out. Why: the ten-second dirty
         * abandon policy is boot-only. Affiliates: stage 14, audio startup,
         * Menu/Preset requests, and background autosave.
         */
        filesystem_bootLoggingEnd();
    }


    /*
     * Initialize the unified Pattern stack service after boot loading.
     *
     * What: bind service_scene to the final seq_activePattern and recount its
     * live bitmap before runtime foreground ticks begin. Why: boot Scene/Bank
     * loading may replace every resident Pattern region, so initialization
     * must follow that complete filesystem ladder. Inputs: initialized
     * PatternData regions and Sequencer's active Scene. Output: an open,
     * empty service ready for menu/TIM3 admissions. Affiliate:
     * PatternStackService.c.
     */
    patSvc_init();

    /*
     * Initialize the S075 held-COPY owner after Pattern boot loading.
     *
     * Inputs: initialized Pattern/Scene state. Output: the bounded gesture
     * queue and session ledger are ready before front-panel service begins.
     */
    copyClear_init();

    /*
     * LiveRecord init at boot (S081 §19.12, B-9b).
     *
     * What: calls liveRec_init(menu_getActiveVoice()) after copyClear_init().
     * Why: initialises rtk to the boot-time active track and clears all bitmaps
     * and state. Must run after the menu and Pattern systems are initialised.
     * Inputs: initial active track. Outputs: LiveRecord ready. Affiliates:
     * liveRec_init, menu_getActiveVoice, copyClear_init.
     */
    liveRec_init(menu_getActiveVoice());
    /* S096 P3: the note-mode pools are empty before audio starts. */
    midiNoteMode_init();

    /*
     * Repair the directional VOICE edit masks before the AutoSave settle stage
     * (S090 P2, decision D3: moved from after audioCodec_init()).
     *
     * What: boot has restored Scene types and VOICE edit masks through
     * AutoSave, bankset.bcg, or Scene/Kit fallback; any directional member
     * whose layout diverged is dropped before the first live edit can fan out
     * (S072 Step 10 F5). This is RAM-only retained-state work; it marks the
     * Bank edit-mask AutoSave field only when it changes something.
     * Why here: a mark made after the settle stage would start an AutoSave
     * write after boot with no user action (R1). Running it first lets the
     * stage write any such mark before audio. The live runtime replay
     * (preset_startDrumsetApply()) stays after audioCodec_init(): it makes no
     * retained or AutoSave writes, and hardware proved it must run live.
     * Affiliates: bank_revalidateVoiceEditMasks(),
     * filesystem_settleAutosaveBlocking(), preset_startDrumsetApply().
     */
    bank_revalidateVoiceEditMasks();

    /*
     * AutoSave settle stage (S090 P2, R1): boot stage 13.
     *
     * What: performs every AutoSave job the runtime would otherwise start by
     * itself after boot (the boot recovery drain, Pattern repair and drains,
     * runtime setup, a pending settings.cfg write) synchronously, with the full
     * CPU, before the interface unlocks and audio starts. Returns the classes
     * still pending; failures are recorded in the DEV trace only (user D4: no
     * notice, the trace is the evidence) and owed work then waits for the
     * user's next change (Q2b). The result is deliberately unused here.
     * Why: the post-boot recovery drain held the SD card for 23.7 s while
     * playing (S090 P2 §1) and blocked Load/Save name reads.
     * Affiliates: filesystem_settleAutosaveBlocking(), config.h BOOT_SETTLE_*.
     */
    boot_showFilesystemStage(13u);  /* pre-audio AutoSave settle */
    (void)filesystem_settleAutosaveBlocking();

    /* Initialise audio path: PLLI2S, GPIO, DMA circular streams, I2S.
    ** AFTER all blocking SD operations. From this point forward, SD
    ** operations are non-blocking via filesystem_tick() in the main loop. */
    /*
     * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the
     * user to assess how operations are proceeding. It does not and should not
     * ever add additional file interaction steps, since the diagnostic may be
     * used to assess in-situ file procedures.
     */
    boot_showFilesystemStage(14u);  /* pre-audio filesystem boot completed */
    audioCodec_init();
    /*
     * Replay the selected boot Scene through the exact runtime Scene-switch
     * transaction once DMA audio is live.
     *
     * Inputs: the pre-audio loader has selected and image-applied the active
     * Scene; audioCodec_init() has brought up the DMA/I2S control lifecycle.
     * Output: the ordinary deferred worker clears the pre-audio modulation
     * graph, reapplies all six tagged members, and rebinds every LFO/velocity
     * source in the same order as a manual Scene switch. This must call the
     * public worker starter rather than reconstructing its pending mask here:
     * hardware proved pre-audio target installation differs from the live
     * target-edit path. The existing drumset_apply_* cursor owns the short
     * post-startup transition; no SRAM or new boot state is allocated.
     * Affiliates: preset_sendDrumsetParameters(),
     * preset_startDrumsetApply(), preset_tickDrumsetApply(), and
     * menu_pollPresetStatus().
     */
    /*
     * S090 P2 (D3): the VOICE edit-mask repair (bank_revalidateVoiceEditMasks())
     * that ran here now runs before the AutoSave settle stage, so any mark it
     * makes is written before audio starts. The live replay below stays here.
     */
    preset_startDrumsetApply();
#if DEV_MODE_DIAGNOSTIC && (DEV_EFFECT_FORCE_TYPE != 0u)
    /*
     * Force a diagnostic Effect type only after normal boot activation.
     *
     * Input: the active Scene and a configured registry id. Output: the
     * regular in-place type-change transaction, including defaults, AutoSave
     * token marking, and runtime switch. This bench hook is absent from
     * production builds. Since Step 10 the change fans out through the active
     * VOICE edit mask like a `typ` edit (masks are self-only at boot unless
     * restored), and it clears the forced Scenes' FX sequences (F3). Keep
     * DEV_EFFECT_FORCE_TYPE at 0 outside deliberate registry bench tests.
     */
    (void)effects_changeType(scene_getActiveIndex(),
                             (effect_type_id_t)DEV_EFFECT_FORCE_TYPE);
#endif
    prevBtn = 0;
    last_repaint_tick = 0;

	menu_start();
    if (show_unsupported_card_warning) {
        /* Session 025: FAT12/exFAT or non-MBR layouts can look like "card
        ** present" but are unsupported by LXR. Hold this modal warning long
        ** enough to read before normal boot UI resumes. */
        lcd_clear();
        lcd_setcursor(0, 1);
        lcd_string("Unsupported card");
        lcd_setcursor(0, 2);
        lcd_string("use MBR-FAT32");
        lcd_waitForIdle();
        boot_delayMs(5000u);
    }
	sequencerTimer_init();

	for (;;) {
		// audio check and render each operation
		// to see if there is one of 2 forward buffer slots free to calc
		audio_check_and_render();
		/*
		 * TIM3 owns MIDI realtime, CLK/RST jack events, and seq_tick(), so it
		 * can mark sequencer LED state dirty while playback advances.
		 *
		 * ledHandler owns physical LEDs and needs Menu/button context to know
		 * which track/pattern/step is visible. Drain those dirty flags here in
		 * the foreground main loop instead of doing LED/menu reads from the
		 * sequencer timer path.
		 */
		led_processSeqLedState();
        audio_check_and_render();        
        // foreground front-panel hardware service, scheduled by TIM6 at 500Hz
        timebase_serviceFrontPanel();
        audio_check_and_render();
        // service DIN/USB MIDI input and flush USB MIDI output
        midi_service();
        audio_check_and_render();
        // main encoder touch
        main_encoder_check();    
        audio_check_and_render();
        // 4 front endless pots touch NB: how expensive is tan calc?
        endless_pot_check();
        audio_check_and_render();
        // repaint visible knob/external-MIDI parameter changes at a capped LCD rate
        service_knob_repaint();
        audio_check_and_render();
        // refresh read-only runtime widgets at their own display cadence
        menu_serviceRuntimeWidgets();
        audio_check_and_render();
        // always-on slider gain refresh (applied as separate multiply in mixer)
        adc_checkPots();
        audio_check_and_render();
        // start screensaver?
        screensaver_check();
        audio_check_and_render();
        // tick the update leds async
        led_tickHandler();
        audio_check_and_render();
        // if a button changed, resolve it
        buttonHandler_processEvents();
        audio_check_and_render();
        // tick the update buttons async
        buttonHandler_tick();
        audio_check_and_render();
        /*
         * Drain one successor event after the hold-timer poll. A timer
         * cancellation can make the next queued release immediately eligible
         * for normal tap processing; keeping this second bounded drain here
         * preserves the audio interleave while doubling foreground throughput.
         */
        buttonHandler_processEvents();
        audio_check_and_render();
        // tick the preset change async
        menu_pollPresetStatus();
        audio_check_and_render();
        // tick one queued morph parameter
        preset_morphTick();
        audio_check_and_render();
        // tick the SD read async
        filesystem_tick();
        audio_check_and_render();
        /*
         * Background Bank load: use the full-queue idle window for extra
         * filesystem steps (S082 P2 fix 3); returns at once otherwise. The
         * loop returns to its render check at the top of the next pass, so a
         * slot that freed during the window is served promptly.
         */
        main_serviceBackgroundLoadIdle();
    }
}


// DIAGNOSTIC OPTIONS FOR MAIN LOOP
        /* -----------------------------------------------------------------
        ** BUFFER UNDER-RUN DIAGNOSTIC/LCD diagnostic display function example:
        ** Drop this into main loop or inline function and it 
        ** shows underrun and render counts on the LCD every 2 seconds.
        ** non-blocking, kinda dirty as far as menu refreshes go, but it won't
        ** hang anything permanently. Use with any labels/values you want to see
        ** ----------------------------------------------------------------- */
        // {
        //     static uint32_t last_tick = 0;
        //     uint32_t now = systick_ticks;

        //     if ((now - last_tick) >= (2000u * SYSTICK_TICKS_PER_MS)) {
        //         last_tick = now;
        //         lcd_diagDisplayInt("UNR", (int32_t)audioCodec_underrunCount,
        //                            "RND", (int32_t)audioCodec_renderCount);
        //     }
        // }
        /* -----------------------------------------------------------------
        ** FLOAT DISPLAY EXAMPLE
        ** Shows a float on the LCD every 2 seconds, exponential-style.
        ** ----------------------------------------------------------------- */
        // {
        //     static uint32_t last_tick = 0;
        //     uint32_t now = systick_ticks;

        //     if ((now - last_tick) >= (2000u * SYSTICK_TICKS_PER_MS)) {
        //         last_tick = now;
        //         lcd_diagDisplayInt("FL1", (float)some_float_var_1,
        //                            "FL2", (float)some_float_var_2);
        //     }
        // }

        /* =================================================================
        ** TEST FUNCTIONS
        ** =================================================================
        **
        ** The blocks below contain test code that can be enabled by
        ** uncommenting. They are not compiled out — they live here so their
        ** include dependencies are visible and their usage is documented.
        **
        ** TEST 1: Sine wave audio path test
        ** ----------------------------------
        ** Replaces mixer_calcNextSampleBlock() with a 440Hz sine generator
        ** on all four outputs. Useful to verify DMA, I2S, and DACs before
        ** the full mixer is running.
        **
        ** To use:
        **   1. Comment out the "Audio render" block above.
        **   2. Uncomment the block below.
        **
        ** audioCodec_renderSineBlock() is defined in AudioCodecManager.c.
        */
        /*
        if (audioCodec_queueFreeSlots() > 0)
            audioCodec_renderSineBlock();
        */
