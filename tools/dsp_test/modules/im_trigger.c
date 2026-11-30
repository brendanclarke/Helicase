/*
 * im_trigger.c - host laws IT-1 .. IT-3 for the trigger funnel (S106 P4).
 *
 * What:       compiles the extracted firmware text (build/gen/imt_funcs.c:
 *             instrument_engine_of[], instrumentManager_typeEngine() and
 *             instrumentManager_triggerTrack()) with opaque engines and
 *             recorders, and checks:
 *               IT-1  a Colloid (COL and CLX) gets the open gate
 *                     0x7FFFFFFF for SEQ_TRIG_HOLD and COL_TRIG_LEGATO in
 *                     `first` for SEQ_TRIG_LEGATO; otherwise the triggering
 *                     track's step length; track 6 reads slot 5;
 *               IT-2  a Tetrakt gets only layers 0..3, and its MIDI TX gets
 *                     the same mask (or the runtime's layerOn for 0);
 *               IT-3  every other type gets exactly one trigger with the
 *                     given velocity and note, whatever the flags, and the
 *                     slot's gate fade is 1.0 after the call.
 * Why:        the flags ride in the ring entry's layers byte; a funnel that
 *             passed them through unmasked would read as a Tetrakt layer mask
 *             and a hold would be lost. The Makefile break build passes
 *             `layers` unmasked to the Tetrakt and IT-2 must fail.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test im_trigger.
 * Affiliates: Core/DSP/Instruments/InstrumentManager.c (the funnel),
 *             Core/Sequencer/sequencer.h (SEQ_TRIG_*),
 *             Core/DSP/Instruments/Colloid/ColloidVoice.h (COL_TRIG_*).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "imt_types.h"
#include "imt_scene.h"
#include "imt_flags.h"
#include "imt_col.h"

/* opaque engine types (the funnel only passes their pointers through) */
typedef struct { int unused; } DrumVoice;
typedef struct { int unused; } SnareVoice;
typedef struct { int unused; } CymbalVoice;
typedef struct { int unused; } HiHatVoice;
typedef struct { int unused; } AlkalineVoice;
typedef struct { int unused; } ColloidVoice;
typedef struct { int unused; } KatranVoice;
typedef struct { uint8_t layerOn; } TetraktVoice;

static DrumVoice hDrum;
static SnareVoice hSnare;
static CymbalVoice hCymbal;
static HiHatVoice hHiHat;
static AlkalineVoice hAlk;
static ColloidVoice hCol;
static TetraktVoice hTkt;
static KatranVoice hKat;

static float instrumentManager_gateFade[INSTRUMENT_SLOT_COUNT];
static float instrumentManager_gateFadeStep[INSTRUMENT_SLOT_COUNT];
static instrument_type_t host_type[INSTRUMENT_SLOT_COUNT];
static volatile uint8_t instrumentManager_gateRelease[INSTRUMENT_SLOT_COUNT];

static DrumVoice *instrumentManager_drumRuntime(uint8_t slot) { (void)slot; return &hDrum; }
static SnareVoice *instrumentManager_snareRuntime(uint8_t slot) { (void)slot; return &hSnare; }
static CymbalVoice *instrumentManager_cymbalRuntime(uint8_t slot) { (void)slot; return &hCymbal; }
static HiHatVoice *instrumentManager_hihatRuntime(uint8_t slot) { (void)slot; return &hHiHat; }
static AlkalineVoice *instrumentManager_alkalineRuntime(uint8_t slot) { (void)slot; return &hAlk; }
static ColloidVoice *instrumentManager_colloidRuntime(uint8_t slot) { (void)slot; return &hCol; }
static TetraktVoice *instrumentManager_tetraktRuntime(uint8_t slot) { (void)slot; return &hTkt; }
static KatranVoice *instrumentManager_katranRuntime(uint8_t slot) { (void)slot; return &hKat; }
static instrument_type_t instrumentManager_slotType(uint8_t slot) { return host_type[slot]; }
static void instrumentManager_applySlot6AlternateDecay(uint8_t alt) { (void)alt; }
static void instrumentManager_track7LayerDecays(uint8_t out[SCENE_TRACK7_DECAY_LAYERS])
{ memset(out, 0, SCENE_TRACK7_DECAY_LAYERS); }
static uint32_t seq_trackStepSamples(uint8_t track) { return 5000u + track; }
static uint8_t seq_getTrackPlayedScene(uint8_t t) { (void)t; return 0u; }

/* recorders */
static unsigned n_drum, n_snare, n_cym, n_hat, n_alk, n_col, n_tkt, n_kat, n_midi;
static uint8_t last_drum_note, last_alk_note, last_kat_note, last_hat_note;
static uint32_t last_col_step;
static uint8_t last_col_first, last_tkt_layers, last_midi_layers;
static uint8_t host_sounding;

static void Drum_triggerVoice(DrumVoice *v, uint8_t slot, uint8_t vel, uint8_t note)
{ (void)v; (void)slot; (void)vel; n_drum++; last_drum_note = note; }
static void Snare_triggerVoice(SnareVoice *v, uint8_t slot, uint8_t vel, uint8_t note)
{ (void)v; (void)slot; (void)vel; (void)note; n_snare++; }
static void Cymbal_triggerVoice(CymbalVoice *v, uint8_t slot, uint8_t vel, uint8_t note)
{ (void)v; (void)slot; (void)vel; (void)note; n_cym++; }
static void HiHat_triggerVoice(HiHatVoice *v, uint8_t slot, uint8_t vel,
                               uint8_t alt, uint8_t note)
{ (void)v; (void)slot; (void)vel; (void)alt; n_hat++; last_hat_note = note; }
static void Alkaline_triggerVoice(AlkalineVoice *v, uint8_t slot, uint8_t vel,
                                  uint8_t note, uint32_t steps)
{ (void)v; (void)slot; (void)vel; (void)steps; n_alk++; last_alk_note = note; }
static void Colloid_triggerVoice(ColloidVoice *v, uint8_t slot, uint8_t vel,
                                 uint8_t note, uint32_t stepSamples, uint8_t first)
{ (void)v; (void)slot; (void)vel; (void)note; n_col++;
  last_col_step = stepSamples; last_col_first = first; }
static void Tetrakt_triggerVoice(TetraktVoice *v, uint8_t slot, uint8_t vel,
                                 uint8_t note, uint8_t layers, const uint8_t *alt)
{ (void)v; (void)slot; (void)vel; (void)note; (void)alt; n_tkt++; last_tkt_layers = layers; }
static void Katran_triggerVoice(KatranVoice *v, uint8_t slot, uint8_t vel, uint8_t note)
{ (void)v; (void)slot; (void)vel; n_kat++; last_kat_note = note; }
static void midiOut_trackLayers(uint8_t track, uint8_t scene, uint8_t note,
                                uint8_t vel, uint8_t layers)
{ (void)track; (void)scene; (void)note; (void)vel; n_midi++; last_midi_layers = layers; }
uint8_t Colloid_isSounding(const ColloidVoice *v) { (void)v; return host_sounding; }
static unsigned gate_release_calls;
static uint8_t gate_release_brk;
static void Colloid_gateRelease(ColloidVoice *v, uint8_t brk)
{ (void)v; gate_release_calls++; gate_release_brk = brk; }

#include "imt_funcs.c"

static unsigned failures;

static void fail(const char *law, const char *what, unsigned got, unsigned want)
{
    printf("FAIL %s: %s (got %u, want %u)\n", law, what, got, want);
    failures++;
}

static void clear(void)
{
    n_drum = n_snare = n_cym = n_hat = n_alk = n_col = n_tkt = n_kat = n_midi = 0u;
    memset(host_type, 0, sizeof(host_type));
}

int main(void)
{
    static const uint8_t layers[4] = { 0u, SEQ_TRIG_HOLD, SEQ_TRIG_LEGATO,
                                       SEQ_TRIG_HOLD | SEQ_TRIG_LEGATO };
    unsigned i;

    /* IT-1: the Colloid's open gate and legato bit */
    clear(); host_type[2] = INSTRUMENT_TYPE_COL;
    for (i = 0u; i < 4u; i++) {
        const uint8_t wantFirst = (uint8_t)(COL_TRIG_FIRST |
            ((layers[i] & SEQ_TRIG_LEGATO) ? COL_TRIG_LEGATO : 0u));
        const uint32_t wantStep = (layers[i] & SEQ_TRIG_HOLD)
            ? 0x7FFFFFFFu : seq_trackStepSamples(2u);

        n_col = 0u; last_col_step = 0u; last_col_first = 0xFFu;
        instrumentManager_triggerTrack(2u, 60u, 100u, 1u, layers[i]);
        if (n_col != 1u) fail("IT-1", "colloid trigger count", n_col, 1u);
        if (last_col_step != wantStep) fail("IT-1", "colloid step length", last_col_step, wantStep);
        if (last_col_first != wantFirst) fail("IT-1", "colloid first bits", last_col_first, wantFirst);
    }
    n_col = 0u; last_col_first = 0xFFu;
    instrumentManager_triggerTrack(2u, 60u, 100u, 0u, SEQ_TRIG_LEGATO);
    if (last_col_first != COL_TRIG_LEGATO)
        fail("IT-1", "reset 0 legato first bits", last_col_first, COL_TRIG_LEGATO);
    clear(); host_type[3] = INSTRUMENT_TYPE_CLX;
    n_col = 0u; last_col_step = 0u;
    instrumentManager_triggerTrack(3u, 60u, 100u, 1u, 0u);
    if (n_col != 1u || last_col_step != seq_trackStepSamples(3u))
        fail("IT-1", "a CLX slot", last_col_step, seq_trackStepSamples(3u));
    clear(); host_type[5] = INSTRUMENT_TYPE_COL;
    n_col = 0u; last_col_step = 0u;
    instrumentManager_triggerTrack(6u, 60u, 100u, 1u, 0u);
    if (last_col_step != seq_trackStepSamples(6u))
        fail("IT-1", "track 6 takes its own step length", last_col_step,
             seq_trackStepSamples(6u));

    /* IT-2: only the layer bits reach the Tetrakt and its MIDI TX */
    clear(); host_type[2] = INSTRUMENT_TYPE_TKT; hTkt.layerOn = 9u;
    instrumentManager_triggerTrack(2u, 60u, 100u, 1u, 0x45u);
    if (n_tkt != 1u || last_tkt_layers != 5u)
        fail("IT-2", "Tetrakt layers 0x45", last_tkt_layers, 5u);
    if (n_midi != 1u || last_midi_layers != 5u)
        fail("IT-2", "MIDI TX layers 0x45", last_midi_layers, 5u);
    clear(); host_type[2] = INSTRUMENT_TYPE_TKT; hTkt.layerOn = 9u;
    instrumentManager_triggerTrack(2u, 60u, 100u, 1u, SEQ_TRIG_HOLD);
    if (last_tkt_layers != 0u)
        fail("IT-2", "Tetrakt layers from a hold flag", last_tkt_layers, 0u);
    if (last_midi_layers != 9u)
        fail("IT-2", "MIDI TX from a hold flag", last_midi_layers, 9u);
    clear(); host_type[2] = INSTRUMENT_TYPE_TKT; hTkt.layerOn = 9u;
    instrumentManager_triggerTrack(2u, 60u, 100u, 1u, SEQ_TRIG_LEGATO);
    if (last_tkt_layers != 0u || last_midi_layers != 9u)
        fail("IT-2", "Tetrakt layers from a legato flag", last_tkt_layers, 0u);

    /* IT-3: every other type is unchanged by the flags */
    {
        static const instrument_type_t others[7] = {
            INSTRUMENT_TYPE_DRM, INSTRUMENT_TYPE_SNR, INSTRUMENT_TYPE_CYM,
            INSTRUMENT_TYPE_HAT, INSTRUMENT_TYPE_ALK, INSTRUMENT_TYPE_ALX,
            INSTRUMENT_TYPE_KAT };
        unsigned k;
        for (k = 0u; k < 7u; k++) {
            clear(); host_type[2] = others[k];
            instrumentManager_gateFade[2] = 0.0f;
            instrumentManager_triggerTrack(2u, 61u, 90u, 1u,
                                           SEQ_TRIG_HOLD | SEQ_TRIG_LEGATO | 0x03u);
            if (n_drum + n_snare + n_cym + n_hat + n_alk + n_col + n_tkt + n_kat != 1u)
                fail("IT-3", "one trigger", others[k], 0u);
            if (instrumentManager_gateFade[2] != 1.0f)
                fail("IT-3", "gate fade restored", others[k], 1u);
            if (others[k] == INSTRUMENT_TYPE_DRM && (n_drum != 1u || last_drum_note != 61u))
                fail("IT-3", "DRM note", last_drum_note, 61u);
            if (others[k] == INSTRUMENT_TYPE_HAT && (n_hat != 1u || last_hat_note != 61u))
                fail("IT-3", "HAT note", last_hat_note, 61u);
            if (others[k] == INSTRUMENT_TYPE_ALK && (n_alk != 1u || last_alk_note != 61u))
                fail("IT-3", "ALK note", last_alk_note, 61u);
            if (others[k] == INSTRUMENT_TYPE_KAT && (n_kat != 1u || last_kat_note != 61u))
                fail("IT-3", "KAT note", last_kat_note, 61u);
        }
    }

    /* IT-4: the amp-stage accessor (S106 P4 R2, SD11). */
    clear(); host_type[2] = INSTRUMENT_TYPE_COL;
    host_sounding = 1u;
    if (instrumentManager_colloidAmpSounding(2u) != 1u)
        fail("IT-4", "a sounding COL", 0u, 1u);
    host_sounding = 0u;
    if (instrumentManager_colloidAmpSounding(2u) != 0u)
        fail("IT-4", "a silent COL", 1u, 0u);
    clear(); host_type[2] = INSTRUMENT_TYPE_CLX; host_sounding = 1u;
    if (instrumentManager_colloidAmpSounding(2u) != 1u)
        fail("IT-4", "a CLX slot as COL", 0u, 1u);
    clear(); host_type[2] = INSTRUMENT_TYPE_DRM; host_sounding = 1u;
    if (instrumentManager_colloidAmpSounding(2u) != 0u)
        fail("IT-4", "a DRM slot", 1u, 0u);
    clear(); host_type[2] = INSTRUMENT_TYPE_TKT; host_sounding = 1u;
    if (instrumentManager_colloidAmpSounding(2u) != 0u)
        fail("IT-4", "a TKT slot", 1u, 0u);
    clear(); host_type[2] = INSTRUMENT_TYPE_KAT; host_sounding = 1u;
    if (instrumentManager_colloidAmpSounding(2u) != 0u)
        fail("IT-4", "a KAT slot", 1u, 0u);
    clear(); host_type[5] = INSTRUMENT_TYPE_COL; host_sounding = 1u;
    if (instrumentManager_colloidAmpSounding(6u) != 1u)
        fail("IT-4", "track 6 reads slot 5", 0u, 1u);
    if (instrumentManager_colloidAmpSounding(7u) != 0u)
        fail("IT-4", "track 7 is out of range", 1u, 0u);

    /* IT-5: the pending release is applied before a key-hold trigger. */
    clear(); host_type[2] = INSTRUMENT_TYPE_COL;
    gate_release_calls = 0u; gate_release_brk = 0xFFu;
    instrumentManager_gateRelease[2] = 1u;
    instrumentManager_applyPendingRelease(2u);
    if (gate_release_calls != 1u || gate_release_brk != 0u ||
        instrumentManager_gateRelease[2] != 0u)
        fail("IT-5", "request 1 released unbroken", gate_release_brk, 0u);
    gate_release_calls = 0u;
    instrumentManager_gateRelease[2] = 2u;
    instrumentManager_applyPendingRelease(2u);
    if (gate_release_calls != 1u || gate_release_brk != 1u ||
        instrumentManager_gateRelease[2] != 0u)
        fail("IT-5", "request 2 released with brk", gate_release_brk, 1u);
    gate_release_calls = 0u;
    instrumentManager_applyPendingRelease(2u);
    if (gate_release_calls != 0u)
        fail("IT-5", "request 0 released", gate_release_calls, 0u);
    clear(); host_type[2] = INSTRUMENT_TYPE_CLX; gate_release_calls = 0u;
    instrumentManager_gateRelease[2] = 1u;
    instrumentManager_applyPendingRelease(2u);
    if (gate_release_calls != 1u)
        fail("IT-5", "a CLX slot releases", gate_release_calls, 1u);
    clear(); host_type[2] = INSTRUMENT_TYPE_TKT; gate_release_calls = 0u;
    instrumentManager_gateRelease[2] = 1u;
    instrumentManager_applyPendingRelease(2u);
    if (gate_release_calls != 0u || instrumentManager_gateRelease[2] != 0u)
        fail("IT-5", "a TKT request is dropped unread", gate_release_calls, 0u);
    clear(); host_type[5] = INSTRUMENT_TYPE_COL; gate_release_calls = 0u;
    instrumentManager_gateRelease[5] = 1u;
    instrumentManager_applyPendingRelease(6u);
    if (gate_release_calls != 1u || instrumentManager_gateRelease[5] != 0u)
        fail("IT-5", "track 6 acts on slot 5", gate_release_calls, 1u);

    printf("im_trigger failures: %u\n", failures);
    return failures ? 1 : 0;
}
