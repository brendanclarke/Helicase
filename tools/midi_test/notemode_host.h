/* Host stand-ins for MidiNoteModes.c (S096 P3). */
#ifndef NOTEMODE_HOST_H_
#define NOTEMODE_HOST_H_

#include <stdint.h>
#include <string.h>

#include "nm_keys.h"   /* S106 P4: LIVEREC_KEY_* from LiveRecord.h */
#include "nm_trig.h"   /* S106 P4: SEQ_TRIG_* from sequencer.h */

typedef uint16_t instrument_param_id_t;

typedef enum { INSTRUMENT_TYPE_UNKNOWN = 0, INSTRUMENT_TYPE_COL = 1,
               INSTRUMENT_TYPE_TKT = 6 } instrument_type_t;
typedef struct {
	uint8_t type;
	struct { uint8_t instrument_parameters[64]; } parameter_images;
} kit_instrument_slot_t;

/* S103 P6: MidiNoteModes.c resolves a type to its engine (S099: clx plays the
 * Colloid's engine). The host has no Advanced types, so every type is its
 * own engine. This stand-in was missing since S099, so the harness no longer
 * compiled; the committed binary was stale. */
static inline instrument_type_t instrumentManager_typeEngine(instrument_type_t t)
{
	return t;
}

/* The Colloid row indices the paraphonic mode writes (ColloidParameters.h). */
#define COL_IDX_COARSE      0u
#define COL_IDX_SUSTAIN     10u
#define COL_IDX_INTERVAL_1  12u

extern uint8_t host_slot_type[16][6];
extern uint8_t host_slot_param[16][6][64];
extern uint8_t host_track_channel[16][7];
extern uint8_t host_active_scene;
extern uint8_t host_global_channel;
extern uint8_t host_overlay;
extern uint8_t host_epoch;

static inline const kit_instrument_slot_t *scene_instrumentSlotConst(
        uint8_t scene, uint8_t slot)
{
	static kit_instrument_slot_t s;

	if (scene > 15u || slot > 5u)
		return 0;
	s.type = host_slot_type[scene][slot];
	memcpy(s.parameter_images.instrument_parameters, host_slot_param[scene][slot],
	       64u);
	return &s;
}
static inline uint8_t scene_getActiveIndex(void) { return host_active_scene; }
static inline uint8_t scene_getTrackMidiChannel(uint8_t scene, uint8_t track)
{
	return (scene <= 15u && track < 7u) ? host_track_channel[scene][track] : 17u;
}
static inline uint8_t seq_getPlaybackEpoch(void) { return host_epoch; }
/* S103 P6: the release hold's clock. host_now_us stands in for TIM2 (the
 * laws move it by hand); the difference is the firmware's unsigned form
 * (timebase.c timebase_tim2Delta()), so a wrap behaves as on the device. */
extern uint32_t host_now_us;
static inline uint32_t timebase_tim2Now(void) { return host_now_us; }
static inline uint32_t timebase_tim2Delta(uint32_t newer, uint32_t older)
{
	return (uint32_t)(newer - older);
}
static inline instrument_param_id_t instrumentParam_make(uint8_t slot,
                                                         uint8_t index)
{
	return (instrument_param_id_t)((uint16_t)slot * 64u + index);
}

/* LiveRecord's hit record (the fields the module writes). */
enum { LIVEREC_HIT_SINGLE = 0, LIVEREC_HIT_AUTO = 5 };
enum { LIVEREC_SRC_OVERLAY = 0, LIVEREC_SRC_MIDI = 1 };
typedef struct {
	uint8_t track, note, velocity, kind, roll, rhythm, source, note_is_default;
	uint16_t age_us;
	uint8_t layers, autoCount;
	uint16_t autoTarget[4];
	uint8_t autoValue[4];
	uint8_t keyFlags;   /* S106 P4: LIVEREC_KEY_* */
} liveRec_trigger_t;

void seq_triggerVoice(uint8_t track, uint8_t vol, uint8_t note, uint8_t reset);
void seq_triggerVoiceEx(uint8_t voiceNr, uint8_t vol, uint8_t note,
                        uint8_t reset, uint8_t flags);
uint8_t seq_keyHoldFlags(uint8_t track);
void seq_keyHoldBegin(uint8_t track);
void seq_keyHoldEnd(uint8_t track);
void seq_triggerVoiceLayers(uint8_t track, uint8_t vol, uint8_t note,
                            uint8_t layers);
void liveRec_triggerIn(const liveRec_trigger_t *t);
void liveRec_gestureRelease(uint8_t track, uint8_t source, uint16_t ageUs);
uint8_t instrumentManager_colloidAmpSounding(uint8_t trigger_track);
uint8_t seq_queueForegroundAutomation(uint8_t track, uint16_t target,
                                      uint8_t value);
void instrumentManager_setMidiHold(uint8_t slot, uint8_t on);
uint8_t midiIn_globalChannel(void);
uint8_t buttonHandler_overlayActive(void);

/*
 * S106 P9: the live arp's dependencies (GeneratorEngine.h, sequencer.h),
 * declared with the firmware's names and widths. notemode_test.c backs
 * them: host_arp_tracks (bit t = track t is arp), host_arp_pass (a single
 * key passes), a deterministic note source, and recorders for the
 * sequencer's live arp API.
 */
typedef struct {
	uint8_t note;
	uint8_t vel;
	uint8_t fill;
	uint8_t mul6;       /* S106 P9 Step Multiple */
} gen_arp_live_note_t;
uint8_t gen_arpTrackIsArp(uint8_t track);
uint8_t gen_arpLiveNote(uint8_t track, const uint8_t *keys, uint8_t nKeys,
                        uint8_t vel, uint8_t p, gen_arp_live_note_t *out);
void seq_liveArpBegin(uint8_t track, uint8_t note, uint8_t vel, uint8_t fill,
                      uint8_t mul6);
void seq_liveArpSet(uint8_t track, uint8_t note, uint8_t vel, uint8_t fill,
                    uint8_t mul6);
void seq_liveArpEnd(uint8_t track);
uint8_t seq_liveArpTakeFired(uint8_t track);

/* Recorded calls. */
void host_reset_calls(void);
unsigned host_normal_calls(void);
unsigned host_layer_calls(void);
uint8_t host_last_mask(void);
uint8_t host_last_track(void);
uint8_t host_last_internal(void);
uint8_t host_last_vel(void);
const liveRec_trigger_t *host_last_lr(void);
unsigned host_release_calls(void);
uint8_t host_release_source(void);
uint16_t host_release_age(void);

#endif /* NOTEMODE_HOST_H_ */
