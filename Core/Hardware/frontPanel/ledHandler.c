/*
 * Core/Hardware/frontPanel/ledHandler.c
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

/*
 * ledHandler.c — LXR-02 LED handler.
 * Ports original LXR ledHandler.c by Julian Schmidt.
 */
#include "ledHandler.h"
#include "timebase.h"
#include "dout.h"
#include "menu.h"
#include "buttonHandler.h"
#include "PatternData.h"
#include "GeneratorEngine.h"   /* S106 P7: the Generator page's output row */
#include <string.h>

/*
 * The foreground LED drain must consult the Sequencer transport state before
 * consuming a chase event. A stopped transport has no playback position, so
 * the drain clears any retained CHASE layer instead of installing one.
 */
#include "sequencer.h"

/*
 * Temporary LED effect capacities and periods.
 *
 * Pulsing is a one-shot temporary inversion: led_pulseLed() toggles the
 * physical output without changing the remembered/base LED state, then
 * led_tickHandler() restores that base state after LED_PULSE_TIME_MS.
 *
 * Blinking is persistent until cancelled: led_setBlinkLed(..., 1) puts an LED
 * into a slot, led_tickHandler() toggles it every LED_BLINK_TIME_MS, and
 * led_setBlinkLed(..., 0) or led_clearAllBlinkLeds() restores the base state.
 *
 * Clients/confederates: buttonHandler uses blink/pulse feedback for mode,
 * copy, step, and pattern-selection gestures; sequencer feedback uses direct
 * setters through led_processSeqLedState(). Inputs are logical LED IDs from
 * ledHandler.h, not raw shift-register bit numbers.
 */
#define NUM_OF_PULSABLE_LEDS   8
#define LED_PULSE_TIME_MS      50
#define NUM_OF_BLINKABLE_LEDS  8
#define LED_BLINK_TIME_MS      250
/*
 * Fast blink half-period (S080 P2 Defect 10): double the standard blink rate,
 * used by the queued-Scene indication and the background Bank load mode LED
 * (S082 P3 W1, LED_LAYER_FAST).
 */
#define LED_FAST_BLINK_TIME_MS 125
#define NUM_OF_FLASHABLE_LEDS  LED_FLASH_GROUP_COUNT
#define LED_FLASH_DURATION_TIME_MS 400
#define LED_FLASH_CYCLE_TIME_MS    80

/*
 * One-shot pulse slots.
 *
 * led_pulseEndTime stores the time_sysTick deadline for each active pulse
 * slot (start + LED_PULSE_TIME_MS, truncated to the 16-bit millisecond
 * clock). led_pulseLedNumber stores the logical LED ID that must be restored
 * when the deadline passes. led_pulsingLeds is the active-slot bitset: bit N
 * set means slot N is in use. led_tickHandler() is the only normal consumer;
 * it tests the deadline by signed 16-bit distance (S081 P4), so a pulse
 * started just before the clock wraps lasts its full time. The arrays are
 * volatile because effects are started and serviced from different call
 * sites of the main loop.
 */
static volatile uint16_t led_pulseEndTime[NUM_OF_PULSABLE_LEDS];
static volatile uint8_t  led_pulseLedNumber[NUM_OF_PULSABLE_LEDS];
static volatile uint8_t  led_pulsingLeds;
/* Short patterned flash slots.
 *
 * These are group slots, not arbitrary per-LED allocations. A new flash request
 * for SELECT, SEQ, MODE, VOICE, BAR, or the four function LEDs first cancels
 * that same group's previous mask and restores those LEDs to their current base
 * state. The new mask then runs through the existing 400 ms / 80 ms temporary
 * output pattern. led_setValue() may still change base LED state while the
 * flash is active; expiry uses led_renderFromStack(), so it restores the
 * highest remaining layer or the base state that is current at expiry rather
 * than a snapshot taken when the flash began.
 *
 * S081 P4: led_flashEndTime and led_flashNextTime are 16-bit time_sysTick
 * deadlines; led_tickHandler() compares them by signed 16-bit distance, so
 * a flash near the clock wrap neither ends at once nor steps its phase on
 * every tick.
 */
static volatile uint16_t led_flashEndTime[NUM_OF_FLASHABLE_LEDS];
static volatile uint16_t led_flashNextTime[NUM_OF_FLASHABLE_LEDS];
static volatile uint16_t led_flashMask[NUM_OF_FLASHABLE_LEDS];
static volatile uint8_t  led_flashPhase[NUM_OF_FLASHABLE_LEDS];
static volatile uint8_t  led_flashingLeds;

/*
 * Current chase LED state for sequencer playback display.
 *
 * 0xFF means no temporary chase LED is active. led_setActive_step() stores the
 * logical STEP LED currently inverted for chase feedback; led_clearActive_step()
 * restores it. This is distinct from stored pattern LEDs, which live in
 * led_originalLedState and are written with led_setValue().
 */
static volatile uint8_t  led_currentStepLed = 0xFFu;

/*
 * Dedicated BAR1/SW43 GPIO LED state.
 *
 * Most LEDs are on the 74HC595 output chain and can be represented in
 * dout_outputData[] plus led_originalLedState[]. LED_BAR1 is separate GPIO, so
 * it needs its own current value and base/original value for temporary pulse,
 * blink, and reset behavior.
 */
static uint8_t           led_sw43State;
static uint8_t           led_sw43OriginalState;

/*
 * Per-LED active-layer bitmap for priority-based fallback rendering.
 *
 * Inputs: layer start/end functions set and clear bits. Output:
 * led_renderFromStack() reads this bitmap to determine the highest active
 * layer when any layer expires, ensuring expiry falls back to the next active
 * layer rather than unconditionally restoring base state. Index 0..39 maps to
 * chain LEDs; index 40 maps to LED_BAR1. One byte per LED; bits are layer flags
 * from the LED_LAYER_* constants below.
 *
 * RAM cost: 41 bytes SRAM1 (approved in S070 plan, D11).
 * Common accessors: led_pulseLed(), led_setBlinkLed(), led_flashGroup(),
 * led_setActive_step(), led_clearActive_step(), led_renderFromStack().
 */
#define LED_LAYER_BLINK  (1u << 0)
#define LED_LAYER_CHASE  (1u << 1)
#define LED_LAYER_FLASH  (1u << 2)
#define LED_LAYER_PULSE  (1u << 3)
/*
 * S080 P2 Defect 10: fast-blink layer. Priority: pulse > fast > flash >
 * blink/chase > base. It is owned by led_setFastBlinkSlot() alone; blink
 * start/stop, led_clearAllBlinkLeds() and led_setValue() never clear it.
 */
#define LED_LAYER_FAST   (1u << 4)
#define LED_LAYER_COUNT  41u

static uint8_t led_activeLayers[LED_LAYER_COUNT];

/*
 * Flash-group lookup declarations used by led_renderFromStack(). The lookup
 * bodies remain beside the flash implementation below; these declarations keep
 * the priority renderer adjacent to its layer contract without reordering the
 * existing group helpers.
 */
static uint8_t led_flashGroupLedCount(LedFlashGroup group);
static uint8_t led_flashGroupLed(LedFlashGroup group, uint8_t bit);

/*
 * Persistent blink slots.
 *
 * led_nextBlinkTime is the next absolute time_sysTick when all active blink
 * slots should toggle. led_blinkLedNumber stores logical LED IDs and
 * led_blinkingLeds is the active-slot bitset. led_setBlinkLed() allocates or
 * frees slots; led_tickHandler() performs the periodic toggles.
 */
static uint16_t led_nextBlinkTime;
static volatile uint8_t led_blinkLedNumber[NUM_OF_BLINKABLE_LEDS];
static volatile uint8_t led_blinkingLeds;

/*
 * Fast blink state, two slots (S080 P2 Defect 10; S082 P3 W1).
 *
 * What: led_fastBlinkLed[slot] is the logical LED each slot drives with
 * LED_LAYER_FAST (0xFF = slot free); both slots share led_fastBlinkPhase and
 * the led_fastBlinkNext toggle deadline. Slot 0 is the queued Scene's SEQ LED;
 * slot 1 is the Load/Save mode LED while a background Bank load runs.
 * Why: both indications can be due at once in PERF (a queued change during a
 * load); one shared phase keeps them in step and costs one byte more than the
 * former single slot.
 * Inputs: led_setFastBlinkSlot(). Outputs: LED phase via
 * led_renderFromStack() and led_tickHandler().
 * RAM: 5 B SRAM1 (was 4 B; +1 B approved 2026-10-19, S082 P3 D47).
 * Affiliates: menu_syncQueuedSceneLed() (owner of both slots),
 * LED_FAST_BLINK_TIME_MS.
 */
static uint8_t  led_fastBlinkLed[LED_FAST_SLOT_COUNT] = { 0xFFu, 0xFFu };
static uint8_t  led_fastBlinkPhase = 0u;
static uint16_t led_fastBlinkNext  = 0u;

/*
 * Remembered/base state for all shift-register LEDs.
 *
 * Why this exported array exists: temporary operations such as pulse, blink,
 * and chase need to alter dout_outputData[] without forgetting the real UI LED
 * state they must restore. led_setValue() and led_toggle() update this array;
 * led_setValueTemp(), led_toggleTemp(), and led_reset() read it but do not
 * replace it. Common clients are all high-level LED helpers in this file; raw
 * external writes should avoid touching it directly.
 *
 * Indexing: array byte/bit positions are physical shift-register positions
 * after logical LED IDs have been mapped through led_logicalToPhysical[] and
 * btn_to_sr[].
 */
uint8_t led_originalLedState[NUM_OUTS / 8];  /* extern for ledHandler.c internal use */

/*
 * Deferred sequencer LED payload.
 *
 * Sequencer timing code writes this small struct from playback/record paths and
 * sets dirty bits; foreground code drains it in led_processSeqLedState(). It
 * exists to keep TIM3 sequencer timing from consulting menu/button state or
 * mutating the shift-register LED chain directly.
 */
SeqLedState seq_ledState = {0};

/* SR mapping: physical button index → SR chain bit */
/*
 * Physical button-index to shift-register bit mapping.
 *
 * Input: physical front-panel output index after logical-to-physical mapping.
 * Output: the bit position in the five-byte 74HC595 chain. led_arrayPos() and
 * led_bitPos() consume this table to locate the byte/bit in dout_outputData[].
 */
static const uint8_t btn_to_sr[NUM_OUTS] = {
    39,38,37,36,35,34,33,32,
    31,30,29,28,27,26,25,24,
    23,22,21,20,19,18,17,16,
    15,14,13,12,11,10, 9, 8,
     7, 6, 5, 4, 3, 2, 1, 0,
};

/*
 * Canonical public IDs are logical AVR IDs; map them to current physical
 * chain button indices (0..39). LED_BAR1 is the dedicated SW43 GPIO LED.
 */
/*
 * Logical LED ID to physical output-index mapping.
 *
 * The public API intentionally uses legacy AVR logical IDs (LED_MODE1,
 * LED_PART_SELECT1, LED_STEP1, etc.) because button/menu/sequencer code was
 * written around those names. The LXR-02 74HC595 chain is wired in a different
 * order, so this table maps a logical ID to the physical output index that
 * btn_to_sr[] can then convert to a shift-register bit. LED_BAR1 is not in
 * this table because it is a dedicated SW43 GPIO LED.
 */
static const uint8_t led_logicalToPhysical[NUM_OUTS] = {
    /* mode/transport row */
    31, 30, 29, 28, 39, 37, 38, 7,
    /* voice row */
    6, 5, 4, 3, 2, 1, 0, 36,
    /* part-select row */
    23, 22, 21, 20, 15, 14, 13, 12,
    /* step row */
    32, 33, 34, 35, 24, 25, 26, 27, 16, 17, 18, 19, 8, 9, 10, 11
};

/*
 * Convert a public logical LED ID to a physical output index.
 *
 * Input: ledNr is a logical LED value from LedNumbers/LedAliasNumbers. Output:
 * a physical chain index 0..NUM_OUTS-1, LED_BAR1 for the dedicated GPIO LED,
 * or 0xFF for invalid IDs. All low-level LED writers call this first so invalid
 * logical IDs fail silently instead of corrupting shift-register state.
 */
static uint8_t led_toPhysicalNumber(uint8_t ledNr)
{
    if (ledNr < NUM_OUTS) return led_logicalToPhysical[ledNr];
    if (ledNr == LED_BAR1) return LED_BAR1;
    return 0xFFu;
}

/*
 * Locate a physical output index inside dout_outputData[].
 *
 * Inputs: ledNr is already a physical chain index, not a logical public LED ID.
 * Outputs: led_arrayPos() returns the output byte and led_bitPos() returns the
 * bit within that byte. The byte expression mirrors the existing 74HC595 chain
 * order where logical byte 0 is physically the last shifted byte.
 */
static uint8_t led_arrayPos(uint8_t ledNr) { return (uint8_t)(4 - btn_to_sr[ledNr]/8); }
static uint8_t led_bitPos(uint8_t ledNr)   { return btn_to_sr[ledNr] % 8; }

/*
 * Restore one shift-register LED to its remembered/base state.
 *
 * Input: ledNr is a physical chain index. Output: dout_outputData[] is updated
 * to match led_originalLedState[] for that LED; led_originalLedState[] itself
 * is not changed. This is the subsidiary base-restore primitive for led_reset()
 * and led_renderFromStack() fallback paths.
 */
static void led_resetToOriginal(uint8_t ledNr)
{
    uint8_t ap = led_arrayPos(ledNr), bp = led_bitPos(ledNr);
    if (led_originalLedState[ap] & (1<<bp))
        dout_outputData[ap] |=  (uint8_t)(1<<bp);
    else
        dout_outputData[ap] &= (uint8_t)~(1<<bp);
}

/*
 * Re-render one LED from the highest active layer in its priority stack.
 *
 * Input: logical LED ID. Output: the physical LED output is set to the state
 * dictated by the highest active layer
 * (pulse > fast > flash > blink/chase > base).
 * When no temporary layer is active, the LED falls back to its base state from
 * led_originalLedState[] or led_sw43OriginalState. Pulse and blink/chase keep
 * the state already written by their owner; flash is re-applied from the
 * active group's current phase so a higher layer can expire without exposing
 * the base state.
 *
 * Common callers: expiry/cancellation paths that formerly called led_reset().
 * Affiliates: led_tickHandler(), led_setBlinkLed(), led_flashGroup(),
 * led_clearAllBlinkLeds(), led_setActive_step(), and led_clearActive_step().
 */
static void led_renderFromStack(uint8_t ledNr)
{
    uint8_t physLed = led_toPhysicalNumber(ledNr);
    uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
    uint8_t layers;

    if (index >= LED_LAYER_COUNT)
        return;
    layers = led_activeLayers[index];

    if (layers & LED_LAYER_PULSE)
        return;

    /*
     * S080 P2 Defect 10: the queued-scene fast blink owns its LED below pulse.
     * Re-applying the phase here is what makes it survive base writes
     * (led_setValue) and blink cancellation on the same LED.
     */
    if (layers & LED_LAYER_FAST) {
        led_setValueTemp(led_fastBlinkPhase, ledNr);
        return;
    }

    if (layers & LED_LAYER_FLASH) {
        uint8_t group;
        for (group = 0u; group < NUM_OF_FLASHABLE_LEDS; group++) {
            if (led_flashingLeds & (uint8_t)(1u << group)) {
                uint8_t bit;
                uint8_t count = led_flashGroupLedCount((LedFlashGroup)group);
                for (bit = 0u; bit < count; bit++) {
                    if (led_flashGroupLed((LedFlashGroup)group, bit) == ledNr &&
                        (led_flashMask[group] & (uint16_t)(1u << bit))) {
                        led_setValueTemp(
                            (uint8_t)((led_flashPhase[group] & 1u) == 0u),
                            ledNr);
                        return;
                    }
                }
            }
        }
        /* A stale flash bit is not allowed to mask lower active layers. */
        led_activeLayers[index] &= (uint8_t)~LED_LAYER_FLASH;
        layers = led_activeLayers[index];
    }

    if ((layers & LED_LAYER_CHASE) && !(layers & LED_LAYER_BLINK) &&
        led_currentStepLed == ledNr) {
        /* Chase has no periodic owner; reconstruct its inverted base state. */
        led_reset(ledNr);
        led_toggleTemp(ledNr);
        return;
    }
    if (layers & (LED_LAYER_BLINK | LED_LAYER_CHASE))
        return;

    led_reset(ledNr);
}

/*
 * Initialize LED presentation state.
 *
 * Why: boot must begin from a known LED state before menu/button/sequencer code
 * starts issuing high-level updates. Inputs: none. Outputs: effect slot bitsets,
 * the temporary chase LED, the BAR1 GPIO shadow, and the remembered/base
 * shift-register state are reset. Hardware shift-register bytes are initialized
 * elsewhere; this function owns the ledHandler-side mirrors.
 *
 * Common caller: main/front-panel initialization before normal UI service.
 */
void led_init(void)
{
    led_pulsingLeds = 0; led_blinkingLeds = 0; led_flashingLeds = 0;
    led_currentStepLed = 0xFFu;
    led_sw43State = 0;
    led_sw43OriginalState = 0;
    memset(led_originalLedState, 0, sizeof(led_originalLedState));
    memset(led_activeLayers, 0, sizeof(led_activeLayers));
}

/*
 * Set one LED's base state.
 *
 * Inputs: val is treated as boolean on/off; ledNr is a logical LED ID. Output:
 * the physical LED output is changed and the remembered/base state is updated
 * so future temporary effects restore to this value. For LED_BAR1 the GPIO
 * shadow state is updated and dout_setSw43Led() is called directly; for chain
 * LEDs this writes dout_outputData[] plus led_originalLedState[]. If a
 * temporary layer is active, led_renderFromStack() immediately reasserts that
 * layer over the new base state.
 *
 * Common callers: mode/page/voice selectors, buttonHandler transport LEDs,
 * sequencer LED foreground drain, and clear helpers. Invalid ledNr is ignored.
 */
void led_setValue(uint8_t val, uint8_t ledNr)
{
    uint8_t physLed = led_toPhysicalNumber(ledNr);
    if (physLed == LED_BAR1) {
        led_sw43State = (uint8_t)(val ? 1u : 0u);
        led_sw43OriginalState = led_sw43State;
        dout_setSw43Led(led_sw43State);
        led_renderFromStack(ledNr);
        return;
    }
    if (physLed >= NUM_OUTS) return;

    uint8_t ap = led_arrayPos(physLed), bp = led_bitPos(physLed);
    if (val) { dout_outputData[ap] |=  (uint8_t)(1<<bp); led_originalLedState[ap] |=  (uint8_t)(1<<bp); }
    else      { dout_outputData[ap] &= (uint8_t)~(1<<bp); led_originalLedState[ap] &= (uint8_t)~(1<<bp); }
    led_renderFromStack(ledNr);
}

/*
 * Set one LED temporarily without replacing its base state.
 *
 * Inputs: val is boolean on/off; ledNr is a logical LED ID. Output: the current
 * physical output changes, but led_originalLedState[] or led_sw43OriginalState
 * are left untouched. This is the primitive for pulse/blink/chase effects whose
 * whole point is to restore the previous UI state later.
 *
 * Common callers/confederates: led_toggleTemp(), led_tickHandler(), and any
 * temporary feedback effect that must not become the new steady-state LED.
 */
void led_setValueTemp(uint8_t val, uint8_t ledNr)
{
    uint8_t physLed = led_toPhysicalNumber(ledNr);
    if (physLed == LED_BAR1) {
        led_sw43State = (uint8_t)(val ? 1u : 0u);
        dout_setSw43Led(led_sw43State);
        return;
    }
    if (physLed >= NUM_OUTS) return;

    uint8_t ap = led_arrayPos(physLed), bp = led_bitPos(physLed);
    if (val) dout_outputData[ap] |=  (uint8_t)(1<<bp);
    else     dout_outputData[ap] &= (uint8_t)~(1<<bp);
    /* does not update led_originalLedState */
}

/*
 * Restore one LED to its remembered/base state.
 *
 * Input: ledNr is a logical LED ID. Output: the physical output is rewritten to
 * led_originalLedState[] or led_sw43OriginalState. No base state changes. This
 * is the explicit base-restore primitive; temporary effect expiry/cancellation
 * uses led_renderFromStack() so lower active layers are preserved.
 *
 * Common caller: led_renderFromStack(), plus any public client that explicitly
 * wants the current logical LED to return to its remembered base state.
 */
void led_reset(uint8_t ledNr)
{
    uint8_t physLed = led_toPhysicalNumber(ledNr);
    if (physLed == LED_BAR1) {
        led_sw43State = led_sw43OriginalState;
        dout_setSw43Led(led_sw43State);
        return;
    }
    if (physLed < NUM_OUTS) led_resetToOriginal(physLed);
}

/*
 * Toggle one LED's base state.
 *
 * Input: ledNr is a logical LED ID. Output: current physical state and
 * remembered/base state both invert. Use this for persistent UI toggles where
 * future resets should return to the toggled value.
 *
 * Common callers: step edit feedback where the visible LED is treated
 * as optimistic persistent state. Temporary effects should use led_toggleTemp()
 * instead.
 */
void led_toggle(uint8_t ledNr)
{
    uint8_t physLed = led_toPhysicalNumber(ledNr);
    if (physLed == LED_BAR1) {
        led_sw43State ^= 1u;
        led_sw43OriginalState = led_sw43State;
        dout_setSw43Led(led_sw43State);
        led_renderFromStack(ledNr);
        return;
    }
    if (physLed >= NUM_OUTS) return;

    uint8_t ap = led_arrayPos(physLed), bp = led_bitPos(physLed);
    dout_outputData[ap]      ^= (uint8_t)(1<<bp);
    led_originalLedState[ap] ^= (uint8_t)(1<<bp);
    led_renderFromStack(ledNr);
}

/*
 * Toggle one LED temporarily without replacing its base state.
 *
 * Input: ledNr is a logical LED ID. Output: physical output inverts, but the
 * remembered/base state is unchanged. This lets led_reset() later restore the
 * pre-effect value. Invalid logical IDs are ignored.
 *
 * Common callers: led_pulseLed(), led_setBlinkLed() slot start, periodic blink
 * toggles in led_tickHandler(), and sequencer chase highlighting.
 */
void led_toggleTemp(uint8_t ledNr)
{
    uint8_t physLed = led_toPhysicalNumber(ledNr);
    if (physLed == LED_BAR1) {
        led_sw43State ^= 1u;
        dout_setSw43Led(led_sw43State);
        return;
    }
    if (physLed >= NUM_OUTS) return;

    uint8_t ap = led_arrayPos(physLed), bp = led_bitPos(physLed);
    dout_outputData[ap] ^= (uint8_t)(1<<bp);
}

/*
 * Clear every LED and every remembered/base LED state.
 *
 * Inputs: none. Outputs: all shift-register output bytes and their base-state
 * mirrors are zeroed; the dedicated BAR1 GPIO LED and its base shadow are also
 * cleared. This is a global visual reset: temporary pulse, blink, flash, and
 * chase ownership is cancelled along with the visible/base state so a later
 * tick cannot resurrect an effect after screensaver or page teardown.
 *
 * Common callers: initialization and full-screen/UI reset paths.
 */
void led_clearAll(void)
{
    int i;
    for (i=0;i<NUM_OUTS/8;i++) { dout_outputData[i]=0; led_originalLedState[i]=0; }
    led_pulsingLeds = 0u;
    led_blinkingLeds = 0u;
    led_flashingLeds = 0u;
    led_currentStepLed = 0xFFu;
    led_sw43State = 0;
    led_sw43OriginalState = 0;
    memset(led_activeLayers, 0, sizeof(led_activeLayers));
    /* S080 P2 Defect 10: the fast-blink owner follows the cleared layers. */
    led_fastBlinkLed[LED_FAST_SLOT_QUEUED_SCENE] = 0xFFu;
    led_fastBlinkLed[LED_FAST_SLOT_BANK_LOAD] = 0xFFu;
    dout_setSw43Led(0);
}

/* Contract in ledHandler.h (S102 P1). */
void led_ownedShow(uint16_t seqBits, uint8_t bar1, uint8_t bar2)
{
    uint8_t mask[NUM_OUTS / 8];
    uint8_t data[NUM_OUTS / 8];
    uint8_t i;

    memset(mask, 0, sizeof(mask));
    memset(data, 0, sizeof(data));
    /* SEQ1..16, then BAR2 (a chain LED); BAR1 is the SW43 GPIO LED. */
    for (i = 0u; i < 17u; i++) {
        uint8_t ledNr = (i < 16u) ? (uint8_t)(LED_STEP1 + i) : (uint8_t)LED_BAR2;
        uint8_t on = (i < 16u) ? (uint8_t)((seqBits >> i) & 1u) : bar2;
        uint8_t physLed = led_toPhysicalNumber(ledNr);
        uint8_t ap = led_arrayPos(physLed), bp = led_bitPos(physLed);

        mask[ap] |= (uint8_t)(1u << bp);
        if (on)
            data[ap] |= (uint8_t)(1u << bp);
    }
    memcpy(dout_ownedData, data, sizeof(data));
    memcpy(dout_ownedMask, mask, sizeof(mask));
    dout_setSw43Owned(bar1 ? 2u : 1u);
}

/* Contract in ledHandler.h (S102 P1). */
void led_ownedRelease(void)
{
    memset(dout_ownedMask, 0, sizeof(dout_ownedMask));
    memset(dout_ownedData, 0, sizeof(dout_ownedData));
    dout_setSw43Owned(0u);
    dout_setSw43Led(led_sw43State);     /* BAR1 as this file now shows it */
}

/*
 * Start a one-shot temporary LED inversion.
 *
 * Input: ledNr is a logical LED ID. Output: if a pulse slot is available, the
 * LED is toggled temporarily, marked with LED_LAYER_PULSE, and scheduled to
 * render its next active layer after LED_PULSE_TIME_MS. The base state is not
 * changed. If all slots are busy, the request is dropped.
 *
 * Timing semantics: this is not a repeating pulse train. It is one inversion
 * lasting about 50 ms at the current LED_PULSE_TIME_MS value, after which
 * led_tickHandler() clears the pulse layer and calls led_renderFromStack().
 *
 * Common callers: short acknowledgements where "blip the current LED state" is
 * enough. Longer patterned flashes should use a dedicated flash path rather
 * than stretching this duration for every pulse client.
 */
void led_pulseLed(uint8_t ledNr)
{
    uint8_t physLed = led_toPhysicalNumber(ledNr);
    if ((physLed >= NUM_OUTS) && (physLed != LED_BAR1)) return;

    int i;
    for (i=0;i<NUM_OF_PULSABLE_LEDS;i++) {
        if (!(led_pulsingLeds & (1<<i))) {
            led_pulseLedNumber[i] = ledNr;
            led_pulsingLeds |= (uint8_t)(1<<i);
            led_pulseEndTime[i] = (uint16_t)(time_sysTick + LED_PULSE_TIME_MS);
            led_toggleTemp(ledNr);
            {
                uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
                if (index < LED_LAYER_COUNT)
                    led_activeLayers[index] |= LED_LAYER_PULSE;
            }
            break;
        }
    }
}

static uint8_t led_flashGroupLedCount(LedFlashGroup group)
{
    /*
     * Returns how many low bits are meaningful for one flash group. Keeping
     * this local to ledHandler preserves the public 16-bit mask API while
     * preventing callers from knowing row sizes or the BAR/function aliases.
     */
    switch (group) {
    case LED_FLASH_GROUP_SELECT:   return 8u;
    case LED_FLASH_GROUP_SEQ:      return 16u;
    case LED_FLASH_GROUP_MODE:     return 4u;
    case LED_FLASH_GROUP_VOICE:    return 7u;
    case LED_FLASH_GROUP_BAR:      return 2u;
    case LED_FLASH_GROUP_FUNCTION: return 4u;
    default:                       return 0u;
    }
}

static uint8_t led_flashGroupLed(LedFlashGroup group, uint8_t bit)
{
    /*
     * Maps a group bit to the existing logical LED ID. The function group uses
     * the requested order SHIFT, PLAY, REC, COPY; PLAY is the existing
     * START_STOP logical LED. Invalid bits return 0xFF and are ignored.
     */
    switch (group) {
    case LED_FLASH_GROUP_SELECT:
        return (bit < 8u) ? (uint8_t)(LED_PART_SELECT1 + bit) : 0xFFu;
    case LED_FLASH_GROUP_SEQ:
        return (bit < 16u) ? (uint8_t)(LED_STEP1 + bit) : 0xFFu;
    case LED_FLASH_GROUP_MODE:
        return (bit < 4u) ? (uint8_t)(LED_MODE1 + bit) : 0xFFu;
    case LED_FLASH_GROUP_VOICE:
        return (bit < 7u) ? (uint8_t)(LED_VOICE1 + bit) : 0xFFu;
    case LED_FLASH_GROUP_BAR:
        if (bit == 0u) return LED_BAR1;
        if (bit == 1u) return LED_BAR2;
        return 0xFFu;
    case LED_FLASH_GROUP_FUNCTION:
        if (bit == 0u) return LED_SHIFT;
        if (bit == 1u) return LED_START_STOP;
        if (bit == 2u) return LED_REC;
        if (bit == 3u) return LED_COPY;
        return 0xFFu;
    default:
        return 0xFFu;
    }
}

/* Clean a public flash-group mask to the number of LEDs in that group. */
static uint16_t led_cleanFlashMask(LedFlashGroup group, uint16_t mask)
{
    uint8_t count = led_flashGroupLedCount(group);
    if (count == 0u)
        return 0u;
    if (count >= 16u)
        return mask;
    return (uint16_t)(mask & (uint16_t)((1u << count) - 1u));
}

static void led_applyFlashMask(LedFlashGroup group, uint16_t mask, uint8_t value)
{
    uint8_t bit;
    uint8_t count = led_flashGroupLedCount(group);
    for (bit = 0; bit < count; bit++) {
        if (mask & (uint16_t)(1u << bit)) {
            uint8_t ledNr = led_flashGroupLed(group, bit);
            uint8_t physLed = led_toPhysicalNumber(ledNr);
            uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
            if (ledNr != 0xFFu && index < LED_LAYER_COUNT &&
                !(led_activeLayers[index] & LED_LAYER_PULSE))
                led_setValueTemp(value, ledNr);
        }
    }
}

/*
 * End one flash mask and reveal the next active LED layer.
 *
 * Inputs: flash group and its exact logical LED mask. Output: the FLASH bit is
 * cleared for each affected LED and led_renderFromStack() reveals pulse,
 * blink/chase, or current base state. The caller removes the group slot from
 * led_flashingLeds before calling this helper, so replacement/expiry cannot
 * accidentally reselect the old flash phase.
 */
static void led_restoreFlashMask(LedFlashGroup group, uint16_t mask)
{
    uint8_t bit;
    uint8_t count = led_flashGroupLedCount(group);
    for (bit = 0; bit < count; bit++) {
        if (mask & (uint16_t)(1u << bit)) {
            uint8_t ledNr = led_flashGroupLed(group, bit);
            if (ledNr != 0xFFu) {
                uint8_t physLed = led_toPhysicalNumber(ledNr);
                uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
                if (index < LED_LAYER_COUNT)
                    led_activeLayers[index] &= (uint8_t)~LED_LAYER_FLASH;
                led_renderFromStack(ledNr);
            }
        }
    }
}

void led_flashGroup(LedFlashGroup group, uint16_t mask)
{
    uint8_t slot = (uint8_t)group;

    /*
     * Start or replace the active flash for one LED group.
     *
     * Inputs: group selects a known LED row/set and mask selects which LEDs in
     * that group should flash. Bits beyond the group width are ignored. Output:
     * any previous flash for this group is cancelled and rendered through the
     * active-layer priority bitmap, then the new mask is forced into the
     * existing temporary flash pattern. The bitmap records FLASH membership;
     * the bounded group slots continue to own phase/timing state.
     */
    if (slot >= NUM_OF_FLASHABLE_LEDS)
        return;

    if (led_flashingLeds & (uint8_t)(1u << slot)) {
        led_flashingLeds &= (uint8_t)~(uint8_t)(1u << slot);
        led_restoreFlashMask(group, led_flashMask[slot]);
        led_flashMask[slot] = 0u;
    }

    mask = led_cleanFlashMask(group, mask);
    if (mask == 0u)
        return;

    led_flashMask[slot] = mask;
    led_flashPhase[slot] = 0u;
    led_flashingLeds |= (uint8_t)(1u << slot);
    led_flashNextTime[slot] = (uint16_t)(time_sysTick + LED_FLASH_CYCLE_TIME_MS);
    led_flashEndTime[slot] = (uint16_t)(time_sysTick + LED_FLASH_DURATION_TIME_MS);
    led_applyFlashMask(group, mask, 1u);
    {
        uint8_t bit;
        uint8_t count = led_flashGroupLedCount(group);
        for (bit = 0u; bit < count; bit++) {
            if (mask & (uint16_t)(1u << bit)) {
                uint8_t flashLed = led_flashGroupLed(group, bit);
                if (flashLed != 0xFFu) {
                    uint8_t physLed = led_toPhysicalNumber(flashLed);
                    uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
                    if (index < LED_LAYER_COUNT)
                        led_activeLayers[index] |= LED_LAYER_FLASH;
                }
            }
        }
    }
}

void led_flashLed(uint8_t ledNr)
{
    /*
     * Compatibility wrapper for older call sites that flash one logical LED.
     * The wrapper translates that LED into the group-mask API so single-LED
     * callers still get group cancellation semantics, especially on SELECT.
     */
    if (ledNr >= LED_PART_SELECT1 && ledNr <= LED_PART_SELECT8) {
        led_flashGroup(LED_FLASH_GROUP_SELECT,
                       (uint16_t)(1u << (ledNr - LED_PART_SELECT1)));
    } else if (ledNr >= LED_STEP1 && ledNr <= LED_STEP16) {
        led_flashGroup(LED_FLASH_GROUP_SEQ,
                       (uint16_t)(1u << (ledNr - LED_STEP1)));
    } else if (ledNr <= LED_MODE4) {
        led_flashGroup(LED_FLASH_GROUP_MODE,
                       (uint16_t)(1u << (ledNr - LED_MODE1)));
    } else if (ledNr >= LED_VOICE1 && ledNr <= LED_VOICE7) {
        led_flashGroup(LED_FLASH_GROUP_VOICE,
                       (uint16_t)(1u << (ledNr - LED_VOICE1)));
    } else if (ledNr == LED_BAR1) {
        led_flashGroup(LED_FLASH_GROUP_BAR, 0x0001u);
    } else if (ledNr == LED_BAR2) {
        led_flashGroup(LED_FLASH_GROUP_BAR, 0x0002u);
    } else if (ledNr == LED_SHIFT) {
        led_flashGroup(LED_FLASH_GROUP_FUNCTION, 0x0001u);
    } else if (ledNr == LED_START_STOP) {
        led_flashGroup(LED_FLASH_GROUP_FUNCTION, 0x0002u);
    } else if (ledNr == LED_REC) {
        led_flashGroup(LED_FLASH_GROUP_FUNCTION, 0x0004u);
    } else if (ledNr == LED_COPY) {
        led_flashGroup(LED_FLASH_GROUP_FUNCTION, 0x0008u);
    }
}

/*
 * Add or remove one LED from the persistent blink set.
 *
 * Inputs: ledNr is a logical LED ID; onOff nonzero requests blinking, zero
 * cancels blinking. Output on start: a free blink slot stores ledNr and the LED
 * is temporarily toggled immediately and marked as a BLINK layer. Output on
 * stop: matching blink slots and layer bits are cleared, then the next active
 * layer or base state is rendered. Full slot allocation drops a new start
 * request silently.
 *
 * Common callers: buttonHandler mode/step/copy gestures and performance-view
 * pattern indications. This function does not own blink timing; led_tickHandler()
 * performs the periodic toggles.
 */
void led_setBlinkLed(uint8_t ledNr, uint8_t onOff)
{
    uint8_t physLed = led_toPhysicalNumber(ledNr);
    if ((physLed >= NUM_OUTS) && (physLed != LED_BAR1)) return;

    int i;
    if (onOff) {
        /*
         * Treat "start blinking" as idempotent for a logical LED.
         *
         * Why: mode overlays may reassert their blink state after a SHIFT
         * release or repaint. Without this guard, the same LED can occupy two
         * blink slots and be toggled twice per blink tick, which looks like it
         * stopped blinking. Input is the public logical LED id; output is no
         * change when that LED is already in the blink set. Clients include
         * buttonHandler's SHIFT+VOICE, SHIFT+PERF/PATGEN, and global-menu mode
         * feedback.
         */
        for (i=0;i<NUM_OF_BLINKABLE_LEDS;i++) {
            if ((led_blinkingLeds & (1<<i)) && led_blinkLedNumber[i]==ledNr)
                return;
        }
        for (i=0;i<NUM_OF_BLINKABLE_LEDS;i++) {
            if (!(led_blinkingLeds & (1<<i))) {
                led_blinkLedNumber[i] = ledNr; led_blinkingLeds |= (uint8_t)(1<<i);
                {
                    uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
                    if (index < LED_LAYER_COUNT)
                        led_activeLayers[index] |= LED_LAYER_BLINK;
                    /* S080 P2: a fast-blink LED is never toggled by blink. */
                    if (index >= LED_LAYER_COUNT ||
                        !(led_activeLayers[index] &
                          (LED_LAYER_PULSE | LED_LAYER_FLASH | LED_LAYER_FAST)))
                        led_toggleTemp(ledNr);
                }
                break;
            }
        }
    } else {
        for (i=0;i<NUM_OF_BLINKABLE_LEDS;i++) {
            if ((led_blinkingLeds & (1<<i)) && led_blinkLedNumber[i]==ledNr) {
                led_blinkingLeds &= (uint8_t)~(1<<i);
                {
                    uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
                    if (index < LED_LAYER_COUNT)
                        led_activeLayers[index] &= (uint8_t)~LED_LAYER_BLINK;
                }
                led_renderFromStack(ledNr);
            }
        }
    }
}

/*
 * Cancel all persistent blinking LEDs.
 *
 * Inputs: none. Outputs: every active blink slot is cleared and every affected
 * LED is rendered from the next active layer or remembered/base state. Pulse
 * slots and the sequencer chase state are not altered.
 *
 * Common callers: mode changes and UI gesture transitions where old blink
 * feedback must be cleared before drawing a new page/state.
 */
void led_clearAllBlinkLeds(void)
{
    int i;
    for (i=0;i<NUM_OF_BLINKABLE_LEDS;i++) {
        if (led_blinkingLeds & (1<<i)) {
            uint8_t ledNr = led_blinkLedNumber[i];
            uint8_t physLed = led_toPhysicalNumber(ledNr);
            uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
            if (index < LED_LAYER_COUNT)
                led_activeLayers[index] &= (uint8_t)~LED_LAYER_BLINK;
            led_renderFromStack(ledNr);
            led_blinkingLeds &= (uint8_t)~(1<<i);
        }
    }
}

_Static_assert(LED_FAST_SLOT_COUNT == 2u,
               "the slot-partner index below assumes exactly two slots");

/*
 * Drive one fast-blink slot (S080 P2 Defect 10; S082 P3 W1).
 *
 * What: moves slot `slot` to logical LED ledNr (0xFF frees it). The old LED
 * loses LED_LAYER_FAST and re-renders; the new LED gains it. When no slot was
 * blinking, the shared phase restarts lit with a fresh deadline; otherwise
 * the new LED joins the running phase.
 * Why: the queued-Scene SEQ LED and the Load/Save mode LED flash at double
 * rate, independent of the eight blink slots, which the PERF refresh clears
 * every beat, and of led_setMode2(), which resets the mode LEDs on every mode
 * change.
 * Inputs: slot < LED_FAST_SLOT_COUNT, logical LED id or 0xFF.
 * Outputs: layer bits, fast-blink state, LED output.
 * Accessors: menu_syncQueuedSceneLed().
 * Affiliates: led_renderFromStack(), led_tickHandler(), led_clearAll().
 */
void led_setFastBlinkSlot(uint8_t slot, uint8_t ledNr)
{
    uint8_t old;
    uint8_t physLed;
    uint8_t index;

    if (slot >= LED_FAST_SLOT_COUNT)
        return;
    old = led_fastBlinkLed[slot];
    if (ledNr != 0xFFu) {
        physLed = led_toPhysicalNumber(ledNr);
        if (physLed >= NUM_OUTS && physLed != LED_BAR1)
            ledNr = 0xFFu;
    }
    if (ledNr == old)
        return;
    led_fastBlinkLed[slot] = 0xFFu;
    if (old != 0xFFu) {
        physLed = led_toPhysicalNumber(old);
        index = (physLed == LED_BAR1) ? 40u : physLed;
        if (index < LED_LAYER_COUNT)
            led_activeLayers[index] &= (uint8_t)~LED_LAYER_FAST;
        led_renderFromStack(old);
    }
    if (ledNr != 0xFFu) {
        uint8_t other = led_fastBlinkLed[slot ^ 1u];

        physLed = led_toPhysicalNumber(ledNr);
        index = (physLed == LED_BAR1) ? 40u : physLed;
        if (index < LED_LAYER_COUNT)
            led_activeLayers[index] |= LED_LAYER_FAST;
        if (other == 0xFFu) {
            led_fastBlinkPhase = 1u;
            led_fastBlinkNext =
                (uint16_t)(time_sysTick + LED_FAST_BLINK_TIME_MS);
        }
        led_fastBlinkLed[slot] = ledNr;
        led_renderFromStack(ledNr);
    }
}

/* Current LED of one fast-blink slot, or 0xFF (S082 P3). */
uint8_t led_getFastBlinkSlot(uint8_t slot)
{
    return (slot < LED_FAST_SLOT_COUNT) ? led_fastBlinkLed[slot] : 0xFFu;
}

/*
 * Report whether a logical LED holds a persistent blink slot (S080 P2).
 *
 * What: returns 1 when ledNr is in the blink set. Why: the PERF Scene refresh
 * re-asserts blinks on every beat; restarting an already blinking LED (clear
 * then set) resets its phase and makes the blink stutter, so the refresh asks
 * first and leaves running blinks alone. Accessors: menu_refreshPerfSceneLeds().
 */
uint8_t led_isBlinkLed(uint8_t ledNr)
{
    int i;

    for (i = 0; i < NUM_OF_BLINKABLE_LEDS; i++) {
        if ((led_blinkingLeds & (1 << i)) && led_blinkLedNumber[i] == ledNr)
            return 1u;
    }
    return 0u;
}

/*
 * Has a 16-bit millisecond deadline passed? (S081 P4)
 *
 * What: 1 once time_sysTick is past `deadline`, by signed 16-bit distance;
 * 0 while the deadline is up to 32,767 ms ahead, also across the clock wrap.
 * Why: time_sysTick wraps every 65.536 s, so a plain `now > deadline`
 * compare is wrong whenever the deadline has wrapped and the clock has not
 * (pulses lost, flashes ended or flickering). Matches the plain compare's
 * "strictly after" meaning, so effect durations are unchanged away from the
 * wrap. Inputs: deadline. Output: flag. Accessors: led_tickHandler() (pulse
 * and flash). Affiliates: the fast-blink test in led_tickHandler()
 * (the same rule, written inline), timebase.h time_sysTick.
 */
static uint8_t led_timeReached(uint16_t deadline)
{
    return (uint8_t)((int16_t)(uint16_t)(time_sysTick - deadline) > 0);
}

/*
 * Service time-based LED effects.
 *
 * Why: pulse, flash and blink effects are small slot tables so callers can
 * request visual feedback without blocking. Inputs are implicit global effect
 * state and time_sysTick. Outputs: expired pulse slots clear their layers and
 * render fallback state, flash groups step their phase and expire, active
 * blink slots toggle at LED_BLINK_TIME_MS intervals unless a higher layer owns
 * the LED, and the fast blink toggles its phase.
 *
 * Deadlines (S081 P4): every deadline is a 16-bit time_sysTick value. Pulse
 * and flash deadlines are tested with led_timeReached() (signed 16-bit
 * distance), the same rule the fast blink uses. The former `now > deadline`
 * test ended a pulse or flash started just before the 65.536 s clock wrap at
 * once (the pulse was never seen) and made a flash's phase step on every
 * tick.
 *
 * Call timing: the main loop (main.c), between audio render passes. It must
 * stay cheap and non-blocking. It does not drain sequencer LED dirty state;
 * that is led_processSeqLedState(), also in the main loop.
 */
void led_tickHandler(void)
{
    int i;
    for (i=0;i<NUM_OF_PULSABLE_LEDS;i++) {
        if ((led_pulsingLeds & (1<<i)) && led_timeReached(led_pulseEndTime[i])) {
            uint8_t ledNr = led_pulseLedNumber[i];
            uint8_t physLed = led_toPhysicalNumber(ledNr);
            uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
            led_pulsingLeds &= (uint8_t)~(1<<i);
            if (index < LED_LAYER_COUNT)
                led_activeLayers[index] &= (uint8_t)~LED_LAYER_PULSE;
            led_renderFromStack(ledNr);
        }
    }
    for (i=0;i<NUM_OF_FLASHABLE_LEDS;i++) {
        if (led_flashingLeds & (1<<i)) {
            if (led_timeReached(led_flashEndTime[i])) {
                led_flashingLeds &= (uint8_t)~(1<<i);
                led_restoreFlashMask((LedFlashGroup)i, led_flashMask[i]);
                led_flashMask[i] = 0u;
            } else if (led_timeReached(led_flashNextTime[i])) {
                led_flashPhase[i]++;
                led_flashNextTime[i] = (uint16_t)(led_flashNextTime[i] + LED_FLASH_CYCLE_TIME_MS);
                led_applyFlashMask((LedFlashGroup)i, led_flashMask[i],
                                   (uint8_t)((led_flashPhase[i] & 1u) == 0u));
            }
        }
    }
    if ((time_sysTick > led_nextBlinkTime) || ((led_nextBlinkTime - time_sysTick) > LED_BLINK_TIME_MS*2)) {
        led_nextBlinkTime = (uint16_t)(time_sysTick + LED_BLINK_TIME_MS);
        for (i=0;i<NUM_OF_BLINKABLE_LEDS;i++) {
            if (led_blinkingLeds & (1<<i)) {
                uint8_t ledNr = led_blinkLedNumber[i];
                uint8_t physLed = led_toPhysicalNumber(ledNr);
                uint8_t index = (physLed == LED_BAR1) ? 40u : physLed;
                /* S080 P2: a fast-blink LED is never toggled by blink. */
                if (index >= LED_LAYER_COUNT ||
                    !(led_activeLayers[index] &
                      (LED_LAYER_PULSE | LED_LAYER_FLASH | LED_LAYER_FAST)))
                    led_toggleTemp(ledNr);
            }
        }
    }

    /*
     * Fast blink, both slots (S080 P2 Defect 10; S082 P3 W1).
     *
     * What: while any slot is in use, toggles the shared phase every
     * LED_FAST_BLINK_TIME_MS and re-renders each slot's LED. Why: double-rate
     * flashing of the queued Scene and of the Load/Save mode LED during a
     * background load. The signed-distance test is wrap-safe on the 16-bit
     * clock. Affiliates: led_setFastBlinkSlot(), led_renderFromStack().
     */
    if ((led_fastBlinkLed[0] != 0xFFu || led_fastBlinkLed[1] != 0xFFu) &&
        (uint16_t)(time_sysTick - led_fastBlinkNext) < 0x8000u) {
        uint8_t s;

        led_fastBlinkNext = (uint16_t)(time_sysTick + LED_FAST_BLINK_TIME_MS);
        led_fastBlinkPhase ^= 1u;
        for (s = 0u; s < LED_FAST_SLOT_COUNT; s++)
            if (led_fastBlinkLed[s] != 0xFFu)
                led_renderFromStack(led_fastBlinkLed[s]);
    }
}

/* -----------------------------------------------------------------------
** High-level API — mirrors original
** ----------------------------------------------------------------------- */

/*
 * Show one active page on the SELECT LED row.
 *
 * Input: pageNr is a zero-based SELECT/page index 0..7. Output: the SELECT row
 * is rewritten through led_setActiveSelectButton(). This is a compatibility
 * helper for legacy menu/load-save code where page selection and SELECT LED
 * selection were the same concept.
 */
void led_setActivePage(uint8_t pageNr)
{
    if (pageNr < 8u) {
        led_setActiveSelectButton(pageNr);
    }
}

/* Light exactly one voice LED (LED_VOICE1..LED_VOICE7), clear others.
** voiceNr is 0-based. */
/*
 * Light exactly one voice LED and clear the rest.
 *
 * Input: voiceNr is zero-based, 0..6 for LED_VOICE1..LED_VOICE7. Output: all
 * voice LEDs are first cleared, the selected voice LED is set when valid, and
 * menu_muteModeActive is cleared because the row now represents active voice
 * selection rather than mute state.
 *
 * Common callers: buttonHandler voice selection and mode/page transitions.
 */
void led_setActiveVoice(uint8_t voiceNr)
{
    int i;
    for (i=0;i<7;i++) led_setValue(0, (uint8_t)(LED_VOICE1 + i));
    if (voiceNr < 7u) {
        led_setValue(1, (uint8_t)(LED_VOICE1 + voiceNr));
    }
    menu_muteModeActive = 0;
}

/*
 * Write an arbitrary bit pattern to the voice LED row.
 *
 * Input: pattern bit 0 controls LED_VOICE1, bit 6 controls LED_VOICE7. Output:
 * each voice LED is set/cleared from the corresponding bit. This is used when
 * the voice row represents a bitset, such as mute display, rather than one
 * selected voice.
 *
 * Common callers: buttonHandler mute-mode helpers.
 */
void led_setActiveVoiceLeds(uint8_t pattern)
{
    /* pattern bit 0 = voice 1, bit 6 = voice 7 */
    int i;
    for (i=0;i<7;i++)
        led_setValue((uint8_t)((pattern >> i) & 1u), (uint8_t)(LED_VOICE1 + i));
}

/* Light one SELECT LED (0-7), clear others */
/*
 * Light exactly one SELECT LED and clear the rest.
 *
 * Input: butNr is zero-based, 0..7 for LED_PART_SELECT1..8. Output: every
 * SELECT LED is cleared first, then the requested one is set if valid. This
 * writes base state, so temporary effects later restore to this selected row.
 *
 * Common callers: voice subpage selection, load/save page selection, and the
 * current bridge's bar indicator in STEP/PATTERN contexts.
 */
void led_setActiveSelectButton(uint8_t butNr)
{
    int i;
    for (i=0;i<8;i++) led_setValue(0, (uint8_t)(LED_PART_SELECT1 + i));
    if (butNr < 8u) led_setValue(1, (uint8_t)(LED_PART_SELECT1 + butNr));
}

/*
 * Write an inverted byte pattern to the SELECT LED row.
 *
 * Input: value bit 0 corresponds to LED_PART_SELECT1 before inversion. Output:
 * each SELECT LED receives the inverted bit value. This mirrors an original
 * LXR helper whose callers pass packed UI state where zero means LED on.
 *
 * Common callers: legacy mode/page code that wants a whole SELECT row pattern
 * rather than a single active select LED.
 */
void led_setMode2Leds(uint8_t value)
{
    uint8_t i;
    for (i = 0; i < 8; i++) {
        led_setValue((uint8_t)(((~value) >> i) & 1u), (uint8_t)(LED_PART_SELECT1 + i));
    }
}

/* Set MODE LEDs according to selectButtonMode (0-7) — exact port from original */
/*
 * Set the four MODE LEDs for the current select-button mode.
 *
 * Input: status is the buttonHandler selectButtonMode value. Outputs: all MODE
 * LEDs and their blink states are cleared, then the corresponding MODE LED is
 * lit or blinked according to the legacy mapping. Status 5 blinks MODE2 for
 * PAT_GEN-style mode; status 7 blinks MODE4 for global/menu mode.
 *
 * Common callers: buttonHandler mode changes. This function intentionally keeps
 * original LXR mode mapping rather than deriving it from enum names.
 */
void led_setMode2(uint8_t status)
{
    led_setValue(0, LED_MODE1); led_setValue(0, LED_MODE2);
    led_setValue(0, LED_MODE3); led_setValue(0, LED_MODE4);
    led_setBlinkLed(LED_MODE1, 0); led_setBlinkLed(LED_MODE2, 0);
    led_setBlinkLed(LED_MODE3, 0); led_setBlinkLed(LED_MODE4, 0);

    switch (status) {
    case 0: led_setValue(1, LED_MODE1); break;
    case 1: led_setValue(1, LED_MODE2); break;
    case 2: led_setValue(1, LED_MODE3); break;
    case 3: led_setValue(1, LED_MODE4); break;
    case 4: led_setValue(1, LED_MODE4); break;
    case 5: led_setBlinkLed(LED_MODE2, 1); break;
    case 6: led_setBlinkLed(LED_MODE3, 1); break;  /* S106 P7: Generator page */
    case 7: led_setBlinkLed(LED_MODE4, 1); break;  /* global/MENU page blinks MODE4 */
    default: break;
    }
}

/*
 * Clear the complete 16-LED sequencer/STEP row.
 *
 * Inputs: none. Output: LED_STEP1..LED_STEP16 base states are set off. Common
 * callers include mode changes, copy/clear operations, and pattern/page
 * repaints before a fresh sequencer row is drawn.
 */
void led_clearSequencerLeds(void)
{
    int i;
    for (i=0;i<16;i++) led_setValue(0, (uint8_t)(LED_STEP1 + i));
}

/*
 * Clear the first half of the sequencer/STEP row.
 *
 * Inputs: none. Output: LED_STEP1..LED_STEP8 base states are set off. This
 * exists for UI modes that partition the 16 step LEDs into two 8-button groups.
 */
void led_clearSequencerLeds1_8(void)
{
    int i;
    for (i=0;i<8;i++) led_setValue(0, (uint8_t)(LED_STEP1 + i));
}

/*
 * Clear the second half of the sequencer/STEP row.
 *
 * Inputs: none. Output: LED_STEP9..LED_STEP16 base states are set off. This
 * pairs with led_clearSequencerLeds1_8() for split-row UI modes.
 */
void led_clearSequencerLeds9_16(void)
{
    int i;
    for (i=0;i<8;i++) led_setValue(0, (uint8_t)(LED_STEP9 + i));
}

/*
 * Clear all SELECT LEDs.
 *
 * Inputs: none. Output: LED_PART_SELECT1..8 base states are set off. Common
 * callers are mode/page transitions, copy gestures, performance-page redraw,
 * and any UI state that will immediately redraw the SELECT row with a new
 * meaning.
 */
void led_clearSelectLeds(void)
{
    int i;
    for (i=0;i<8;i++) led_setValue(0, (uint8_t)(LED_PART_SELECT1 + i));
}

/*
 * Clear all voice LEDs.
 *
 * Inputs: none. Output: LED_VOICE1..7 base states are set off. Common callers
 * include copy setup and mode/page changes where the voice row will be redrawn
 * as active voice or mute state.
 */
void led_clearVoiceLeds(void)
{
    int i;
    for (i=0;i<7;i++) led_setValue(0, (uint8_t)(LED_VOICE1 + i));
}

/*
 * Move the temporary sequencer chase LED.
 *
 * Input: stepNr is the currently playing bridge step index 0..127. Output:
 * the previous chase LED is rendered from its next layer, then the STEP LED
 * for stepNr % 16 is marked with the CHASE layer and temporarily toggled. The
 * base step LED state is not changed.
 *
 * Common caller: led_updateCurrentStep() during foreground drain of sequencer
 * chase dirty state. The caller has already verified that stepNr is inside
 * menu_currentBar, so modulo maps it to STEP1..16.
 */
void led_setActive_step(uint8_t stepNr)
{
    uint8_t ledNr = (uint8_t)(LED_STEP1 + (stepNr % NUM_STEPS_PER_BAR));
    if (led_currentStepLed != ledNr) {
        if (led_currentStepLed != 0xFFu) {
            uint8_t oldPhys = led_toPhysicalNumber(led_currentStepLed);
            if (oldPhys < LED_LAYER_COUNT)
                led_activeLayers[oldPhys] &= (uint8_t)~LED_LAYER_CHASE;
            led_renderFromStack(led_currentStepLed);
        }
        led_currentStepLed = ledNr;
        {
            uint8_t newPhys = led_toPhysicalNumber(ledNr);
            if (newPhys < LED_LAYER_COUNT) {
                led_activeLayers[newPhys] |= LED_LAYER_CHASE;
                if (!(led_activeLayers[newPhys] &
                      (LED_LAYER_PULSE | LED_LAYER_FLASH)))
                    led_toggleTemp(ledNr);
            } else {
                led_toggleTemp(ledNr);
            }
        }
    }
}

/*
 * Remove any temporary sequencer chase LED.
 *
 * Inputs: none. Output: if a chase LED is active, it is restored to its base
 * state and the CHASE bit is cleared before led_currentStepLed returns to 0xFF.
 * This is used when the UI is not showing the played pattern or when a page
 * uses STEP LEDs for something else.
 */
void led_clearActive_step(void)
{
    if (led_currentStepLed != 0xFFu) {
        uint8_t physLed = led_toPhysicalNumber(led_currentStepLed);
        if (physLed < LED_LAYER_COUNT)
            led_activeLayers[physLed] &= (uint8_t)~LED_LAYER_CHASE;
        led_renderFromStack(led_currentStepLed);
        led_currentStepLed = 0xFFu;
    }
}

/*
 * Render sequencer chase/current-step feedback for the active UI context.
 *
 * Input: step is the playback bridge step index supplied through
 * seq_ledState.chaseStep. Outputs: if the viewed pattern matches the played
 * pattern and the current page allows chase feedback, led_setActive_step()
 * moves the temporary STEP LED; otherwise any chase LED is cleared.
 *
 * Common callers/accessors: led_processSeqLedState() calls this in foreground
 * after sequencer.c marks SEQ_LED_DIRTY_CHASE. It reads menu_getViewedPattern(),
 * menu_playedPattern, and menu_activePage because LED meaning depends on UI
 * page. PatternData supplies pat_stepValid() for defensive bounds.
 */
void led_updateCurrentStep(uint8_t step)
{
    /* Called by led_processSeqLedState() when sequencer.c marks
     * SEQ_LED_DIRTY_CHASE. The sequencer only knows the playback step; this
     * LED owner decides whether that chase light should be visible on the
     * current page and pattern. */
    /*
     * The Effect page owns the FX-sequencer chase layer, also while the
     * SHIFT+TRACK voice mix overlay is shown over it (S075 F2-F). Pattern
     * chase must neither draw nor clear that layer.
     */
    if (menu_activePage == EFFECT_PAGE || menu_fxVoiceMixOverlayActive())
        return;

    uint8_t shownPattern;
    uint8_t playedPattern;

    /* Defensive bound check because seq_ledState is cross-module state. A bad
     * value should fail silently instead of indexing LED state incorrectly. */
    if (!pat_stepValid(step))
        return;

    /* shownPattern is the pattern the UI is editing/viewing; playedPattern is
     * the pattern the sequencer is actually playing. The chase LED is only
     * meaningful when those match. */
    shownPattern = menu_getViewedPattern();
    playedPattern = menu_playedPattern;

    if ((shownPattern == playedPattern) &&
        (step >= (uint8_t)(menu_currentBar * NUM_STEPS_PER_BAR)) &&
        (step < (uint8_t)((menu_currentBar + 1u) * NUM_STEPS_PER_BAR))) {
        /* Show chase on voice, sequencer, and Euklid pages. PERF owns the SEQ
         * row as a Scene selector/status surface, and EFFECT owns it for the
         * future FX-step view, so current-step feedback is suppressed there. */
        if ((menu_activePage < MENU_MIDI_PAGE) ||
            (menu_activePage == SEQ_PAGE) ||
            (menu_activePage == EUKLID_PAGE)) {
            led_setActive_step(step);
        } else {
            led_clearActive_step();
        }
    } else {
        /* If follow mode is off and the user is viewing another pattern, clear
         * the temporary chase LED so it does not imply the viewed pattern is
         * currently playing this step. */
        led_clearActive_step();
    }
}

/*
 * Refresh the STEP-row LED after a live-recorded note changes pattern data.
 *
 * Inputs: activeTrack is the currently edited Menu voice/track; shownPattern is
 * the pattern slot currently shown by the UI; step is the recorded absolute step
 * 0..127 (S081 B-8c). Output: the corresponding STEP1..16 LED is set from
 * PatternData when step is inside menu_currentBar (step / 16 == menu_currentBar).
 * No pattern storage is mutated here.
 *
 * Common caller: led_processSeqLedState() after sequencer.c marks
 * SEQ_LED_DIRTY_REC_MAIN. Confederates: PatternData owns the step active bit
 * read by pat_isStepActive(); Menu owns page context and menu_currentBar.
 */
void led_updateRecordedMainStep(uint8_t activeTrack,
                                uint8_t shownPattern,
                                uint8_t step)
{
    /* Called after live recording or MIDI recording when one bridge step may
     * have changed. This belongs in ledHandler because it is strictly a physical
     * STEP1..16 presentation update; PatternData owns the active bit queried
     * below. */
    uint8_t mainStep = (uint8_t)(step % NUM_STEPS_PER_BAR);
    uint8_t on = 0;

    /* Performance page STEP LEDs select rotation/performance actions rather than
     * edit track step state, so recording feedback must not overwrite them. */
    if (menu_activePage == PERFORMANCE_PAGE ||
        menu_activePage == EFFECT_PAGE ||
        menu_fxVoiceMixOverlayActive())
        return;
    /* S081 B-8c: draw only when the absolute step is in the visible bar. */
    if ((step / NUM_STEPS_PER_BAR) != menu_currentBar)
        return;

    /* Query the PatternData owner for the actual bridge step bit. */
    if (pat_trackValid(activeTrack) && pat_patternValid(shownPattern))
        on = pat_isStepActive(activeTrack, step, shownPattern);

    /* STEP1 + mainStep is the physical 16-button row. */
    led_setValue(on, (uint8_t)(LED_STEP1 + mainStep));
}

/*
 * Removed: SEQ_LED_DIRTY_REC_SUB endpoint (S081 §19.8, B-8a/b).
 *
 * What: led_updateRecordedSubStep() and the recordSubStep field were a
 * compatibility no-op with no writer. The absolute-step recordMainStep stays.
 */

/*
 * Repaint sequencer LEDs for one visible track/pattern.
 *
 * Inputs: track is a PatternData track 0..6 and pattern is the viewed pattern
 * slot; selectedStepBase is ignored during the bridge. Outputs: STEP1..16 are
 * redrawn from the 16 steps in menu_currentBar, and SELECT1..8 identifies the
 * current bar.
 *
 * Common callers: buttonHandler and menu call this after track, pattern, page,
 * copy/clear, and generator changes. PatternData owns all pattern reads.
 * Callers that also need menu parameter_values refreshed must call
 * pat_applyTrackSettingsToMenu() separately.
 */
void led_updatePatternTrackView(uint8_t track, uint8_t pattern,
                                uint8_t selectedStepBase,
                                uint8_t updateSelectRow)
{
    /* Repaints the visible pattern STEP row for one track/pattern.
     *
     * Called from menu/button code after view changes, copy/clear, pattern
     * follow updates, and Euklid generation. This replaced LED_QUERY_SEQ_TRACK:
     * the LED part lives here; the hidden menu parameter refresh is now an
     * adjacent pat_applyTrackSettingsToMenu() call at each caller.
     *
     * updateSelectRow controls SELECT-row ownership. STEP-style views own
     * SELECT as a bar indicator and pass nonzero. VOICE views own SELECT as a
     * subpage indicator and pass zero, allowing flash to overlay the SELECT row
     * without changing the subpage base state.
     */
    uint8_t i;
    uint8_t start;

    /* Ignore invalid UI requests rather than lighting LEDs from bogus storage. */
    if (!pat_trackValid(track) || !pat_patternValid(pattern))
        return;

    start = (uint8_t)(menu_currentBar * NUM_STEPS_PER_BAR);
    /*
     * S106 P7 (G29) / S106 P8 (Q3, SD-8): in Generator mode the row shows
     * the track's output (gen_outputBit()) while its type is not off and no
     * steps are held; with type off, or while steps are held, it shows
     * STEP's view - the viewed Scene's Pattern. Every other mode is
     * unchanged. Affiliates: menu_genSeqRowShowsOutput(), gen_outputBit().
     */
    {
        const uint8_t genMode =
            (uint8_t)(buttonHandler_getMode() == SELECT_MODE_GEN);
        const uint8_t genOut =
            (uint8_t)(genMode && menu_genSeqRowShowsOutput(track));
        const uint8_t rowScene = genMode ? menu_getViewedPattern() : pattern;

        for (i = 0; i < NUM_STEPS_PER_BAR; i++) {
            uint8_t on = genOut
                ? gen_outputBit(track, (uint8_t)(start + i))
                : pat_isStepActive(track, (uint8_t)(start + i), rowScene);
            led_setValue(on, (uint8_t)(LED_STEP1 + i));
        }
    }

    if (updateSelectRow)
        led_setActiveSelectButton(menu_currentBar);
    (void)selectedStepBase;
}

void led_updatePatternTrack(uint8_t track, uint8_t pattern,
                            uint8_t selectedStepBase)
{
    led_updatePatternTrackView(track, pattern, selectedStepBase, 1u);
}

/*
 * Paint automation-bearing steps for the VOICE single-parameter overlay.
 *
 * What: reads each of the sixteen steps in menu_currentBar, lights exact
 * target matches, and forces every physically held step on. Why: the overlay
 * must make automation presence visible without hiding the user's current
 * multi-step edit selection. Inputs: track, viewed Pattern, canonical target,
 * and visible held mask. Output: STEP1..STEP16 LED base state. The read buffer
 * is stack-owned and bounded by the PatternData 63-entry ceiling; no ISR calls
 * this foreground-only function. Affiliate: led_updatePatternTrackView().
 */
void led_updateAutomationStepView(uint8_t track, uint8_t pattern,
                                  instrument_param_id_t target,
                                  uint16_t heldMask)
{
    uint8_t start = (uint8_t)(menu_currentBar * NUM_STEPS_PER_BAR);
    uint8_t i;
    pat_automation_entry_t autos[PAT_BLOCK_AUTO_COUNT_MASK];

    for (i = 0u; i < NUM_STEPS_PER_BAR; i++) {
        uint8_t on = (uint8_t)((heldMask & (uint16_t)(1u << i)) != 0u);
        uint8_t j;

        if (!on) {
            uint8_t count = pat_readStepAutomations(
                pattern, track, (uint8_t)(start + i), autos,
                PAT_BLOCK_AUTO_COUNT_MASK);
            for (j = 0u; j < count; j++) {
                if (autos[j].target == target) {
                    on = 1u;
                    break;
                }
            }
        }
        led_setValue(on, (uint8_t)(LED_STEP1 + i));
    }
}

/*
 * Apply the transport beat-pulse LED state.
 *
 * Input: on is boolean and comes from seq_ledState.beatPulse. Output:
 * LED_START_STOP base state is set on/off. The old firmware pulsed this through
 * reverse front-panel messages; this direct helper keeps the physical LED write
 * owned by ledHandler while Sequencer owns beat timing.
 *
 * Common caller: led_processSeqLedState() when SEQ_LED_DIRTY_BEAT is set.
 */
void led_setBeatPulse(uint8_t on)
{
    /* The old reverse LED pulse opcode toggled the START/STOP LED on quarter
     * beat boundaries. The sequencer now sets seq_ledState.beatPulse and this
     * LED-owned helper applies it in the foreground. */
    led_setValue((uint8_t)(on != 0u), LED_START_STOP);
}

/*
 * Update the SELECT LED bar chaselight during playback in STEP mode.
 *
 * What:       overlays a tempo-pulsed indicator on the SELECT row to show
 *             which bar the sequencer is currently playing, in addition to
 *             the steady-on indicator for the viewed bar (menu_currentBar).
 *             The pulse follows the same beat timing as the Play button:
 *             on at beat boundaries, off one step later.
 * Why:        gives the user visual bar-position feedback during playback
 *             without leaving STEP mode. The inverted-pulse rule ensures the
 *             chaselight is visible even when the playback bar and the viewed
 *             bar coincide (the LED blinks off instead of being a second on).
 * Inputs:     seq_ledState.chaseStep (the active voice's absolute step
 *             0..127, already reflecting the per-track length wrap),
 *             seq_ledState.beatPulse (1 at beat boundary, 0 between),
 *             menu_currentBar (the viewed bar 0..7),
 *             seq_isRunning() (transport state).
 *             Must only be called while SELECT_MODE_STEP is active.
 * Outputs:    SELECT LED base state: menu_currentBar on, all others off.
 *             When running and beat pulse is active:
 *               - playback bar == viewed bar: that LED turns OFF (inverted).
 *               - playback bar != viewed bar: that LED turns ON (normal pulse).
 *             When running and beat pulse is inactive:
 *               - base state only (viewed bar on, all others off).
 *             When stopped: base state only.
 * Accessors:  led_setValue(), seq_isRunning(), seq_ledState (ledHandler.h),
 *             menu_currentBar (menu.h), NUM_STEPS_PER_BAR (PatternData.h).
 * Affiliates: led_processSeqLedState() (the sole caller, via CHASE and BEAT
 *             dirty handlers), led_setActiveSelectButton() (base state writer
 *             called from buttonHandler_selectBar and led_updatePatternTrackView),
 *             led_setBeatPulse() (Play button pulse, same timing source).
 */
static void led_updateSelectBarChaselight(void)
{
    uint8_t i;
    uint8_t viewedBar = menu_currentBar;

    /* Write base state: viewed bar on, all others off. */
    for (i = 0u; i < 8u; i++)
        led_setValue((uint8_t)(i == viewedBar), (uint8_t)(LED_PART_SELECT1 + i));

    if (!seq_isRunning())
        return;

    {
        uint8_t playbackBar =
            (uint8_t)(seq_ledState.chaseStep / NUM_STEPS_PER_BAR);
        uint8_t pulse = seq_ledState.beatPulse;

        if (playbackBar >= NUM_BARS)
            return;

        if (pulse) {
            if (playbackBar == viewedBar) {
                /* Inverted pulse: the LED is already on for the viewed bar,
                 * so turn it OFF at the beat to create a visible blink. */
                led_setValue(0u, (uint8_t)(LED_PART_SELECT1 + playbackBar));
            } else {
                /* Normal pulse: light the playback bar LED at the beat. */
                led_setValue(1u, (uint8_t)(LED_PART_SELECT1 + playbackBar));
            }
        }
        /* When pulse is 0: base state only (the viewed bar on, others off).
         * A previous normal-pulse LED is extinguished by the base-state
         * write above; an inverted-pulse LED is restored the same way. */
    }
}

static uint8_t led_barPulseTrack = 0xFFu;
static uint8_t led_barPulseBar   = 0xFFu;

/*
 * VOICE-mode bar pulse state (S081 P4).
 *
 * What: the track and bar (0..7) last seen by led_updateVoiceBarPulse();
 * 0xFF = none (transport stopped, cursor not started, or never seen). Why:
 * the pulse fires when the active track's bar differs from the bar of the
 * last step seen on the SAME track; remembering in every mode keeps the
 * baseline current, so entering VOICE mode or changing the active voice never
 * pulses by itself. Writers/readers: led_updateVoiceBarPulse() only.
 * Lifetime: static, runtime-only. RAM: 2 B SRAM1 (approved, plan Q4).
 * Affiliates: led_processSeqLedState() (CHASE branch).
 */

/*
 * Pulse the SELECT LED of a new bar in VOICE mode (S081 P4).
 *
 * What: reads the active track's live step, effective length and play mode
 * (seq_captureTrackTime(), one PRIMASK copy) and, when its bar (step / 16)
 * differs from the bar last seen on the same track, pulses SELECT(bar + 1)
 * once with led_pulseLed(): a 50 ms inversion on the pulse layer that never
 * changes the SELECT row's base state, so the VOICE sub-page indicator keeps
 * working (spec 2). No pulse when:
 *  - the mode is not VOICE (STEP has its own bar chaselight; PERF never shows
 *    the bar);
 *  - the effective length is 16 or less (a single bar; also when a Morph or
 *    length automation shortens the track);
 *  - the play mode is rnd (3);
 *  - the bar is the one being left (pip boundary repeat, a wrap within one
 *    bar, a loop back to the same bar);
 *  - the active voice changed since the last call (re-baselined instead);
 *  - the transport is stopped: the bar is forgotten, so the first step after
 *    a start never pulses (plan Q2).
 * A jump into another bar (realign, looper resume, per-track Scene or length
 * change) pulses once like any bar change (plan Q3). The track and bar are
 * remembered in every mode.
 * Why: why not seq_ledState.chaseStep: it carries no track id, so a voice
 * change between the TIM3 write and this drain would compare two tracks and
 * pulse falsely. Inputs: menu_getActiveVoice(), seq_isRunning(), the
 * snapshot, buttonHandler_getMode(). Outputs: at most one led_pulseLed();
 * led_barPulseTrack/Bar. Context: foreground (main-loop drain). Accessors:
 * led_processSeqLedState() (CHASE branch, every mode). Affiliates:
 * led_pulseLed(), led_tickHandler() (expiry), led_setActiveSelectButton()
 * (the base state it must not disturb), led_updateSelectBarChaselight()
 * (STEP-mode counterpart).
 */
static void led_updateVoiceBarPulse(void)
{
    seq_track_time_t snap;
    uint8_t track = menu_getActiveVoice();
    uint8_t bar;

    if (!seq_isRunning() || track >= NUM_TRACKS) {
        led_barPulseTrack = 0xFFu;
        led_barPulseBar = 0xFFu;
        return;
    }
    seq_captureTrackTime(track, &snap);
    bar = (snap.stepIndex < 0)
        ? 0xFFu : (uint8_t)((uint8_t)snap.stepIndex / NUM_STEPS_PER_BAR);
    if (bar < NUM_BARS &&
        track == led_barPulseTrack &&
        led_barPulseBar != 0xFFu &&
        bar != led_barPulseBar &&
        snap.length > NUM_STEPS_PER_BAR &&
        snap.playMode != 3u &&                    /* 3 = rnd */
        buttonHandler_getMode() == SELECT_MODE_VOICE)
        led_pulseLed((uint8_t)(LED_PART_SELECT1 + bar));
    led_barPulseTrack = track;
    led_barPulseBar = bar;
}

/*
 * Notify the front-panel layer that playback has switched patterns.
 *
     * Input: playedPattern is the new sequencer pattern slot. Outputs:
     * menu_playedPattern is updated, follow mode may update menu_shownPattern,
     * sequencer LEDs and track settings may repaint, and PERF Scene LEDs are
     * refreshed when the UI is in performance mode.
 *
 * Common caller: sequencer.c after a pattern-boundary switch. Confederates:
 * Menu owns viewed/played pattern state and follow setting; PatternData owns
 * track settings; buttonHandler supplies current mode. This must run in
 * foreground context because it touches Menu and LED state.
 */
void led_notifyPatternChanged(uint8_t playedPattern)
{
    /*
     * Why: replaces reverse SEQ_CHANGE_PAT feedback without reintroducing a
     * bridge. Input: newly playing pattern. Outputs: menu played-pattern state,
     * optional follow-mode viewed pattern update, and visible LEDs. Risk:
     * foreground LED/menu functions must not be called from a high-priority ISR.
     */
    uint8_t patNr = pat_patternValid(playedPattern) ? playedPattern : 0u;
    menu_playedPattern = patNr;

    if (parameter_values[PAR_FOLLOW]) {
        menu_setShownPattern(patNr);
        /* Effect page's SEQ row is not a Pattern view, including its overlay. */
        if (menu_activePage != EFFECT_PAGE &&
            !menu_fxVoiceMixOverlayActive()) {
            led_clearSequencerLeds();
            led_updatePatternTrack(menu_getActiveVoice(), patNr,
                                   buttonHandler_selectedStep);
        }
    }

    if (buttonHandler_getMode() == SELECT_MODE_PERF) {
        led_clearAllBlinkLeds();
        menu_refreshPerfSceneLeds();
    }
}

/*
 * Drain deferred sequencer LED events in foreground context.
 *
 * Inputs are the volatile seq_ledState fields written by sequencer.c:
 * dirty selects which payloads are valid, chaseStep is the current playback
 * step, beatPulse is the START/STOP beat state, and recordSubStep/recordMainStep
 * identify recorded steps needing presentation refresh. Outputs are physical
 * LED updates and small Menu-side mirrors via helper functions in this file.
 *
 * Why this exists: Sequencer timing can discover LED-worthy events inside the
 * TIM3 playback path, but LED rendering needs Menu/Button state and shift-
 * register writes. This foreground drain is the ownership boundary between
 * timing and physical UI. Common caller: main loop after front-panel services.
 * Invariant: a CHASE event is rendered only while seq_isRunning() is nonzero;
 * when transport is stopped, the event clears the retained CHASE layer.
 * S081 P4: the CHASE branch also runs led_updateVoiceBarPulse(), which
 * pulses the SELECT LED of a new bar in VOICE mode and keeps its baseline
 * current in every mode.
 */
void led_processSeqLedState(void)
{
    /* Foreground drain for deferred sequencer LED events.
     *
     * Who writes seq_ledState:
     * - sequencer.c writes beatPulse/chaseStep/recordSubStep/recordMainStep and
     *   ORs SEQ_LED_DIRTY_* bits while advancing playback or recording.
     *
     * Why this lives in ledHandler and not Sequencer:
     * - Sequencer owns timing and playback indices.
     * - ledHandler owns physical LED interpretation, page-specific LED meaning,
     *   and calls into button/menu state needed to decide whether an LED should
     *   be touched.
     * - Keeping the drain here prevents a new generic bridge from replacing the
     *   removed parser.
     *
     * Call timing:
     * - main.c calls this in the foreground loop.
     * - It should stay out of TIM3 because it reads menu/button state and writes
     *   shift-register LED state.
     */
    uint8_t d = seq_ledState.dirty;
    /* activeTrack is the UI-selected voice/track. Recording feedback should
     * only repaint the track the user is currently editing. */
    uint8_t activeTrack;
    /* shownPattern is the UI-viewed pattern. It may differ from the currently
     * playing pattern when follow is off. */
    uint8_t shownPattern;

    /* Nothing marked dirty means sequencer.c has not queued any LED work since
     * the last foreground drain. */
    if (!d)
        return;
    /* Clear the dirty byte before performing work. If sequencer.c queues more
     * events while we are rendering, those bits can be set again for the next
     * foreground pass rather than being lost at the end of this function. */
    seq_ledState.dirty = 0;

    /* Snapshot UI context once so all record-related LED updates in this drain
     * use a consistent track/pattern. */
    activeTrack = menu_getActiveVoice();
    shownPattern = menu_getViewedPattern();

    /* Beat pulse: set/clear START_STOP according to seq_ledState.beatPulse. */
    if (d & SEQ_LED_DIRTY_BEAT) {
        led_setBeatPulse(seq_ledState.beatPulse);
        /*
         * PERF Scene LED tempo pulse (S077 P2 §5.1).
         *
         * What: repaint the PERF Scene row on each beat-phase change so the
         * active Scene's SEQ LED follows seq_ledState.beatPulse (the view that
         * menu_refreshPerfSceneLeds() reads). Why: without a per-beat refresh
         * the pulse would hold its last value. Affiliates:
         * menu_refreshPerfSceneLeds(), buttonHandler_getMode().
         */
        /* S082 P3 D49: the frozen Load:[Bank] screen shows the PERF Scene
         * row too, so it gets the same per-beat refresh. */
        if (buttonHandler_getMode() == SELECT_MODE_PERF ||
            menu_bankLoadFrozenPageActive())
            menu_refreshPerfSceneLeds();
        /*
         * What:       update the SELECT-row bar chaselight whenever the beat
         *             pulse phase changes (on -> off or off -> on).
         * Why:        the pulse phase controls whether the playback-bar LED
         *             is lit or dark. BEAT fires once per phase transition,
         *             which is exactly when the SELECT-row chaselight must
         *             repaint. The CHASE handler below covers bar-boundary
         *             changes; this handler covers pulse-phase changes within
         *             the same bar.
         * Inputs:     SELECT_MODE_STEP guard; the function reads
         *             seq_ledState.beatPulse internally.
         * Affiliates: led_updateSelectBarChaselight() above.
         */
        if (buttonHandler_getMode() == SELECT_MODE_STEP)
            led_updateSelectBarChaselight();
    }

    /* Chase light: install it only while playback has a valid position. When
     * stopped, remove any old chase inversion instead of rendering the queued
     * step; boot, stop, and stopped Scene changes all use this same cleanup. */
    if (d & SEQ_LED_DIRTY_CHASE) {
        if (seq_isRunning())
            led_updateCurrentStep(seq_ledState.chaseStep);
        else
            led_clearActive_step();
        /*
         * What:       update the SELECT-row bar chaselight whenever the
         *             playback step advances and may have crossed a bar
         *             boundary, or when transport stops (clearing the pulse).
         * Why:        the CHASE dirty bit fires at every step advance and at
         *             stop, which is exactly when the playback bar may change
         *             or disappear. Coupling the call here avoids a new dirty
         *             flag.
         * Inputs:     SELECT_MODE_STEP guard; the function reads
         *             seq_ledState.chaseStep and beatPulse internally.
         * Affiliates: led_updateSelectBarChaselight() above.
         */
        if (buttonHandler_getMode() == SELECT_MODE_STEP)
            led_updateSelectBarChaselight();

        /*
         * VOICE-mode bar pulse (S081 P4).
         *
         * What: one pulse of the new bar's SELECT LED when the active
         * track's bar changes in VOICE mode; in every other mode the call
         * only keeps the remembered track/bar current, and with the
         * transport stopped (the CHASE dirty at stop) it forgets them. Why:
         * the CHASE dirty bit fires at every step advance, at playhead jumps
         * and at stop, exactly when the bar can change. Inputs/outputs: see
         * led_updateVoiceBarPulse(). Affiliates: led_updateVoiceBarPulse(),
         * led_updateSelectBarChaselight() (STEP mode, above).
         */
        led_updateVoiceBarPulse();
    }

    /* Recorded step: update STEP1..16 for the visible bar unless performance
     * mode owns those LEDs. */
    if (d & SEQ_LED_DIRTY_REC_MAIN)
        led_updateRecordedMainStep(activeTrack, shownPattern,
                                   seq_ledState.recordMainStep);
}
