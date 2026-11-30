/*
 * vc_strip.c - host laws VS-1 .. VS-4 for the key hold's ring strip (S106 P4).
 *
 * What:       compiles the extracted firmware text (build/gen/vcs_funcs.c:
 *             voiceControl_stripHold()) over a real ring image and checks:
 *               VS-1  only the named voice's entries lose SEQ_TRIG_HOLD; its
 *                     bits 0..3 and SEQ_TRIG_LEGATO stay; other voices keep
 *                     theirs; the return is 1;
 *               VS-2  a voice not in the ring returns 0 and changes nothing;
 *               VS-3  a wrapped ring (tail 30, head 2) is scanned whole;
 *               VS-4  an empty ring returns 0; voice 7 returns 0.
 * Why:        a key-up before its trigger fired must give that trigger a plain
 *             gate without touching another voice's queued hold (plan §5.9).
 *             The Makefile break build strips every voice's entries and VS-1
 *             must fail.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test vc_strip.
 * Affiliates: Core/MIDI/MidiVoiceControl.c (voiceControl_stripHold()),
 *             Core/Sequencer/sequencer.h (SEQ_TRIG_*).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "vcs_types.h"
#include "vcs_flags.h"

static VoiceTriggerEvent voiceTriggerRing[VOICE_TRIGGER_RING_SIZE];
static uint8_t voiceTriggerHead, voiceTriggerTail;
static uint32_t host_primask;
static uint32_t sta_irqSave(void) { return host_primask; }
static void sta_irqRestore(uint32_t p) { host_primask = p; }

#include "vcs_funcs.c"

static unsigned failures;

static void fail(const char *law, const char *what, unsigned got, unsigned want)
{
    printf("FAIL %s: %s (got %u, want %u)\n", law, what, got, want);
    failures++;
}

static void entry(uint8_t i, uint8_t voice, uint8_t layers)
{
    memset(&voiceTriggerRing[i], 0, sizeof(voiceTriggerRing[i]));
    voiceTriggerRing[i].voice = voice;
    voiceTriggerRing[i].layers = layers;
}

int main(void)
{
    unsigned r;

    /* VS-1 */
    memset(voiceTriggerRing, 0, sizeof(voiceTriggerRing));
    voiceTriggerTail = 0u; voiceTriggerHead = 3u;
    entry(0u, 2u, (uint8_t)(SEQ_TRIG_HOLD | SEQ_TRIG_LEGATO | 0x03u));
    entry(1u, 1u, SEQ_TRIG_HOLD);
    entry(2u, 2u, 0u);
    host_primask = 0u;
    r = voiceControl_stripHold(2u);
    if (r != 1u) fail("VS-1", "strip found the voice", r, 1u);
    if (voiceTriggerRing[0].layers != (uint8_t)(SEQ_TRIG_LEGATO | 0x03u))
        fail("VS-1", "the named voice keeps its other bits",
             voiceTriggerRing[0].layers, SEQ_TRIG_LEGATO | 0x03u);
    if (voiceTriggerRing[1].layers != SEQ_TRIG_HOLD)
        fail("VS-1", "another voice's hold survived", voiceTriggerRing[1].layers, SEQ_TRIG_HOLD);
    if (voiceTriggerRing[2].layers != 0u)
        fail("VS-1", "a zero layers byte changed", voiceTriggerRing[2].layers, 0u);

    /* VS-2 */
    memset(voiceTriggerRing, 0, sizeof(voiceTriggerRing));
    voiceTriggerTail = 0u; voiceTriggerHead = 2u;
    entry(0u, 2u, SEQ_TRIG_HOLD);
    entry(1u, 1u, SEQ_TRIG_HOLD);
    r = voiceControl_stripHold(5u);
    if (r != 0u) fail("VS-2", "an absent voice reported a strip", r, 0u);
    if (voiceTriggerRing[0].layers != SEQ_TRIG_HOLD ||
        voiceTriggerRing[1].layers != SEQ_TRIG_HOLD)
        fail("VS-2", "an absent voice changed the ring", 0u, 0u);

    /* VS-3: wrapped ring */
    memset(voiceTriggerRing, 0, sizeof(voiceTriggerRing));
    voiceTriggerTail = 30u; voiceTriggerHead = 2u;
    entry(30u, 4u, SEQ_TRIG_HOLD);
    entry(31u, 4u, SEQ_TRIG_HOLD);
    entry(0u, 4u, SEQ_TRIG_HOLD);
    entry(1u, 4u, SEQ_TRIG_HOLD);
    r = voiceControl_stripHold(4u);
    if (r != 1u) fail("VS-3", "the wrapped ring reported no strip", r, 1u);
    if (voiceTriggerRing[30].layers != 0u || voiceTriggerRing[31].layers != 0u ||
        voiceTriggerRing[0].layers != 0u || voiceTriggerRing[1].layers != 0u)
        fail("VS-3", "a wrapped entry kept its hold", 0u, 0u);

    /* VS-4: empty ring and voice 7 */
    voiceTriggerTail = 5u; voiceTriggerHead = 5u;
    if (voiceControl_stripHold(2u) != 0u)
        fail("VS-4", "an empty ring reported a strip", 1u, 0u);
    if (voiceControl_stripHold(7u) != 0u)
        fail("VS-4", "voice 7 reported a strip", 1u, 0u);

    printf("vc_strip failures: %u\n", failures);
    return failures ? 1 : 0;
}
