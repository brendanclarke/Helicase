/*
 * notemode_test.c - host laws for Core/MIDI/MidiNoteModes.c (S096 P3).
 *
 * What: mode resolution, sub -> layer mask, the NORMAL and LAYER4 note-on
 * paths, six layer tracks, and repeated layer notes in one pass; S103 P6:
 * the paraphonic release hold (NM-HOLD1..7: a release's writes wait
 * MNM_RELEASE_HOLD_US, vanish when the chord ends, and go out early before
 * a new key, a Pattern trigger or a Scene change). The module
 * is linked alone with SceneData, the sequencer, LiveRecord and the overlay
 * stubbed (notemode_host.h).
 * Accessors: make -C tools/midi_test run.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "notemode_host.h"
#include "MidiNoteModes.h"

uint8_t host_slot_type[16][6];
uint8_t host_slot_param[16][6][64];
uint8_t host_track_channel[16][7];
uint8_t host_active_scene;
uint8_t host_global_channel;
uint8_t host_overlay;
uint8_t host_epoch;
/* S103 P6: the host TIM2 (notemode_host.h) */
uint32_t host_now_us;

static struct { uint8_t track; uint16_t target; uint8_t value; } qlog[128];
static unsigned qn;
static uint8_t holdSlot, holdOn;
/* S106 P4: the amp-stage read and the gesture release recorder. */
static uint8_t host_sounding;
static unsigned release_calls;
static uint8_t release_source, release_track;
static uint16_t release_age;
/* S106 P4: the key hold's calls and one shared order counter (NM-KEY6..8). */
static uint8_t host_keyhold;
static uint8_t last_flags;
static unsigned order_no, begin_seq, ex_seq, end_seq, release_seq;
static unsigned begin_calls, end_calls;
static uint8_t begin_track, end_track;

static unsigned failures;
static unsigned normal_calls, layer_calls;
static uint8_t last_mask, last_track, last_internal, last_vel;
static liveRec_trigger_t last_lr;

#define CHECK(cond, ...) do { if (!(cond)) { \
	if (failures < 30u) { printf("FAIL %s:%d: ", __FILE__, __LINE__); \
	printf(__VA_ARGS__); printf("\n"); } failures++; } } while (0)

void host_reset_calls(void)
{
	normal_calls = layer_calls = 0u;
	last_mask = last_track = last_internal = last_vel = 0u;
	memset(&last_lr, 0, sizeof(last_lr));
}
unsigned host_normal_calls(void) { return normal_calls; }
unsigned host_layer_calls(void) { return layer_calls; }
uint8_t host_last_mask(void) { return last_mask; }
uint8_t host_last_track(void) { return last_track; }
uint8_t host_last_internal(void) { return last_internal; }
uint8_t host_last_vel(void) { return last_vel; }
const liveRec_trigger_t *host_last_lr(void) { return &last_lr; }

void seq_triggerVoice(uint8_t track, uint8_t vol, uint8_t note, uint8_t reset)
{
	(void)reset;
	normal_calls++;
	last_track = track;
	last_internal = note;
	last_vel = vol;
}

void seq_triggerVoiceLayers(uint8_t track, uint8_t vol, uint8_t note,
                            uint8_t layers)
{
	layer_calls++;
	last_track = track;
	last_internal = note;
	last_vel = vol;
	last_mask = layers;
}

void liveRec_triggerIn(const liveRec_trigger_t *t)
{
	last_lr = *t;
}

uint8_t instrumentManager_colloidAmpSounding(uint8_t trigger_track)
{
	(void)trigger_track;
	return host_sounding;
}

void liveRec_gestureRelease(uint8_t track, uint8_t source, uint16_t ageUs)
{
	release_calls++;
	release_track = track;
	release_source = source;
	release_age = ageUs;
	release_seq = ++order_no;
}

void seq_triggerVoiceEx(uint8_t voiceNr, uint8_t vol, uint8_t note,
                        uint8_t reset, uint8_t flags)
{
	(void)reset;
	normal_calls++;
	last_track = voiceNr;
	last_internal = note;
	last_vel = vol;
	last_flags = flags;
	ex_seq = ++order_no;
}

uint8_t seq_keyHoldFlags(uint8_t track) { (void)track; return host_keyhold; }
void seq_keyHoldBegin(uint8_t track)
{
	begin_calls++;
	begin_track = track;
	begin_seq = ++order_no;
}
void seq_keyHoldEnd(uint8_t track)
{
	end_calls++;
	end_track = track;
	end_seq = ++order_no;
}

unsigned host_release_calls(void) { return release_calls; }
uint8_t host_release_source(void) { return release_source; }
uint16_t host_release_age(void) { return release_age; }

uint8_t seq_queueForegroundAutomation(uint8_t track, uint16_t target,
                                      uint8_t value)
{
	if (qn < 128u) {
		qlog[qn].track = track;
		qlog[qn].target = target;
		qlog[qn].value = value;
		qn++;
	}
	return 1u;
}

void instrumentManager_setMidiHold(uint8_t slot, uint8_t on)
{
	holdSlot = slot;
	holdOn = on;
}

uint8_t midiIn_globalChannel(void) { return host_global_channel; }
uint8_t buttonHandler_overlayActive(void) { return host_overlay; }

/*
 * S106 P9: the live arp's stand-ins (NM-ARP1..8).
 * gen_arpLiveNote(): note = keys[p % nKeys] + 100 * 0 (the key itself),
 * fill 50, velocity as given; returns 0 for one key when host_arp_pass.
 * It records the position, the key count and the first key it was given.
 * The seq_liveArp* calls are counted with their last values; the fired
 * count is scripted (host_arp_fired, taken once).
 */
static uint8_t host_arp_tracks;
static uint8_t host_arp_pass;
static uint8_t host_arp_fired;
static uint8_t arp_last_p, arp_last_n, arp_last_key0;
static unsigned arp_begin, arp_set, arp_end;
static uint8_t arp_last_note, arp_last_track;
/* S106 P9 Step Multiple: the stand-in's mul6, and the last one published. */
static uint8_t host_arp_mul6 = 6u;
static uint8_t arp_last_mul6;

uint8_t gen_arpTrackIsArp(uint8_t track)
{
	return (uint8_t)(track < 7u && ((host_arp_tracks >> track) & 1u));
}
uint8_t gen_arpLiveNote(uint8_t track, const uint8_t *keys, uint8_t nKeys,
                        uint8_t vel, uint8_t p, gen_arp_live_note_t *out)
{
	if (!gen_arpTrackIsArp(track) || nKeys == 0u ||
	    (nKeys == 1u && host_arp_pass))
		return 0u;
	arp_last_p = p;
	arp_last_n = nKeys;
	arp_last_key0 = keys[0];
	out->note = keys[p % nKeys];
	out->vel = vel;
	out->fill = 50u;
	out->mul6 = host_arp_mul6;
	return 1u;
}
void seq_liveArpBegin(uint8_t track, uint8_t note, uint8_t vel, uint8_t fill,
                      uint8_t mul6)
{
	(void)vel; (void)fill;
	arp_begin++;
	arp_last_track = track;
	arp_last_note = note;
	arp_last_mul6 = mul6;
}
void seq_liveArpSet(uint8_t track, uint8_t note, uint8_t vel, uint8_t fill,
                    uint8_t mul6)
{
	(void)vel; (void)fill;
	arp_set++;
	arp_last_track = track;
	arp_last_note = note;
	arp_last_mul6 = mul6;
}
void seq_liveArpEnd(uint8_t track)
{
	arp_end++;
	arp_last_track = track;
}
uint8_t seq_liveArpTakeFired(uint8_t track)
{
	uint8_t n = host_arp_fired;

	(void)track;
	host_arp_fired = 0u;
	return n;
}
static void reset_arp(void)
{
	host_arp_tracks = 0u;
	host_arp_pass = 0u;
	host_arp_fired = 0u;
	arp_last_p = arp_last_n = arp_last_key0 = 0xFFu;
	arp_begin = arp_set = arp_end = 0u;
	arp_last_note = arp_last_track = 0xFFu;
	host_arp_mul6 = 6u;
	arp_last_mul6 = 0u;
}

static void reset_scene(void)
{
	memset(host_slot_type, 0, sizeof(host_slot_type));
	memset(host_slot_param, 0, sizeof(host_slot_param));
	memset(host_track_channel, 0, sizeof(host_track_channel));
	host_active_scene = 0u;
	host_global_channel = 10u;
	host_overlay = 0u;
	host_epoch = 0u;
	host_now_us = 1000000u;
	qn = 0u;
	holdSlot = 0xFFu;
	holdOn = 0xFFu;
	host_keyhold = 0u;
	last_flags = 0u;
	order_no = begin_seq = ex_seq = end_seq = release_seq = 0u;
	begin_calls = end_calls = 0u;
	begin_track = end_track = 0xFFu;
	reset_arp();   /* S106 P9 */
	midiNoteMode_init();
	host_reset_calls();
}

int main(void)
{
	uint8_t t;

	/* Mode resolution. */
	reset_scene();
	host_slot_type[0][0] = INSTRUMENT_TYPE_COL;
	host_slot_type[0][1] = INSTRUMENT_TYPE_TKT;
	CHECK(midiNoteMode_trackMode(0u, 0u, 10u) == MNM_NORMAL,
	      "Colloid on G is NORMAL");
	CHECK(midiNoteMode_trackMode(0u, 1u, 10u) == MNM_LAYER4,
	      "Tetrakt on G is LAYER4");
	CHECK(midiNoteMode_trackMode(0u, 6u, 2u) == MNM_NORMAL,
	      "a non-Tetrakt slot 6 is NORMAL");
	host_slot_type[0][5] = INSTRUMENT_TYPE_TKT;
	CHECK(midiNoteMode_trackMode(0u, 6u, 10u) == MNM_LAYER4,
	      "track 7 plays slot 6 (Tetrakt)");
	CHECK(midiNoteMode_wideTracks(0u) == 0x62u,
	      "wide mask for T2, T6 and T7 (slot 6 plays both)");
	CHECK(midiNoteMode_wideTracks(1u) == 0u, "another Scene has none");

	/* sub -> mask, only on a layer track. */
	CHECK(midiNoteMode_layerMask(1u, 0u) == 1u &&
	      midiNoteMode_layerMask(1u, 2u) == 4u &&
	      midiNoteMode_layerMask(1u, 3u) == 8u, "sub -> layer mask");
	CHECK(midiNoteMode_layerMask(0u, 2u) == 0u, "no mask on a Colloid");
	CHECK(midiNoteMode_layerMask(1u, 4u) == 0u, "sub 4 refused");

	/* A layer note: one masked trigger and a LiveRecord hit with layers. */
	host_reset_calls();
	CHECK(midiNoteMode_noteOn(1u, 10u, 65u, 2u, 62u, 90u, 123u) == 1u,
	      "layer note consumed");
	CHECK(layer_calls == 1u && normal_calls == 0u, "one layer trigger");
	CHECK(last_mask == 4u && last_track == 1u && last_internal == 65u &&
	      last_vel == 90u, "layer trigger payload");
	CHECK(last_lr.layers == 4u && last_lr.kind == LIVEREC_HIT_SINGLE &&
	      last_lr.source == LIVEREC_SRC_MIDI && last_lr.age_us == 123u &&
	      last_lr.note == 65u && last_lr.velocity == 90u,
	      "layer hit reported");

	/* Two layer notes on one track in one pass both fire. */
	host_reset_calls();
	(void)midiNoteMode_noteOn(1u, 10u, 63u, 0u, 60u, 100u, 0u);
	(void)midiNoteMode_noteOn(1u, 10u, 63u, 1u, 61u, 100u, 0u);
	CHECK(layer_calls == 2u && last_mask == 2u, "two layers in one pass");

	/* A NORMAL note (Colloid on G): the S083 single trigger. */
	host_reset_calls();
	(void)midiNoteMode_noteOn(0u, 10u, 64u, 0u, 64u, 77u, 0u);
	CHECK(normal_calls == 1u && layer_calls == 0u, "normal trigger");
	CHECK(last_lr.layers == 0u && last_lr.note_is_default == 0u,
	      "normal hit has no layer mask");
	host_reset_calls();
	(void)midiNoteMode_noteOn(0u, 10u, 63u, 0u, 36u, 77u, 0u);
	CHECK(last_lr.note_is_default == 1u, "default note flagged");

	/* Six layer tracks, one chord each. */
	for (t = 0u; t < 6u; t++)
		host_slot_type[0][t] = INSTRUMENT_TYPE_TKT;
	host_reset_calls();
	for (t = 0u; t < 6u; t++)
		(void)midiNoteMode_noteOn(t, 10u, 63u, (uint8_t)(t & 3u), 60u, 100u, 0u);
	CHECK(layer_calls == 6u, "six layer tracks fire");

	/* Note-offs are consumed (the overlay rule already ran). */
	CHECK(midiNoteMode_noteOff(1u, 10u, 65u, 0u, 0u) == 1u, "note-off consumed");

	/* S096 P3 C3: the paraphonic Colloid. */
	reset_scene();
	host_slot_type[0][0] = INSTRUMENT_TYPE_COL;
	host_track_channel[0][0] = 2u;
	host_slot_param[0][0][COL_IDX_COARSE] = 48u;
	host_slot_param[0][0][COL_IDX_INTERVAL_1] = 63u;
	host_slot_param[0][0][COL_IDX_INTERVAL_1 + 1u] = 63u;
	host_slot_param[0][0][COL_IDX_INTERVAL_1 + 2u] = 63u;
	CHECK(midiNoteMode_trackMode(0u, 0u, 2u) == MNM_PARA, "Colloid ch 2 is PARA");
	CHECK(midiNoteMode_trackMode(0u, 0u, 10u) == MNM_NORMAL, "Colloid on G is NORMAL");
	host_overlay = 1u;
	CHECK(midiNoteMode_trackMode(0u, 0u, 2u) == MNM_NORMAL,
	      "the overlay falls back to NORMAL");
	host_overlay = 0u;

	/* first key: trigger + sus on */
	host_reset_calls();
	qn = 0u;
	(void)midiNoteMode_noteOn(0u, 2u, 60u, 0u, 48u, 100u, 7u);
	CHECK(normal_calls == 1u && layer_calls == 0u, "PARA first key triggers");
	CHECK(qn == 1u && qlog[0].target ==
	      instrumentParam_make(0u, COL_IDX_SUSTAIN) && qlog[0].value == 1u,
	      "PARA first key automates sus on");
	CHECK(holdSlot == 0u && holdOn == 1u, "PARA holds the voice");
	CHECK(last_lr.kind == LIVEREC_HIT_SINGLE && last_lr.autoCount == 1u &&
	      last_lr.autoTarget[0] == instrumentParam_make(0u, COL_IDX_SUSTAIN) &&
	      last_lr.autoValue[0] == 1u && last_lr.age_us == 7u,
	      "PARA first hit records sus");

	/* later keys take in1, in2, in3, then in1 again (round robin) */
	qn = 0u;
	(void)midiNoteMode_noteOn(0u, 2u, 64u, 0u, 52u, 90u, 0u);
	CHECK(qn == 1u && qlog[0].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1) &&
	      qlog[0].value == 67u, "key 2 -> in1 +4");
	CHECK(last_lr.kind == LIVEREC_HIT_AUTO && last_lr.autoCount == 1u &&
	      last_lr.autoValue[0] == 67u, "key 2 records the interval");
	qn = 0u;
	(void)midiNoteMode_noteOn(0u, 2u, 67u, 0u, 55u, 90u, 0u);
	CHECK(qn == 1u && qlog[0].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1 + 1u) &&
	      qlog[0].value == 70u, "key 3 -> in2 +7");
	qn = 0u;
	(void)midiNoteMode_noteOn(0u, 2u, 71u, 0u, 59u, 90u, 0u);
	CHECK(qn == 1u && qlog[0].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1 + 2u) &&
	      qlog[0].value == 74u, "key 4 -> in3 +11");
	qn = 0u;
	(void)midiNoteMode_noteOn(0u, 2u, 74u, 0u, 62u, 90u, 0u);
	CHECK(qn == 1u && qlog[0].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1) &&
	      qlog[0].value == 77u, "key 5 takes in1 (+14)");
	/* a repeated note-on updates the velocity and does nothing else */
	qn = 0u;
	(void)midiNoteMode_noteOn(0u, 2u, 64u, 0u, 52u, 70u, 0u);
	CHECK(qn == 0u, "a held key does not re-queue");

	/* release the fundamental: coa and every interval move to F' = 64 */
	qn = 0u;
	(void)midiNoteMode_noteOff(0u, 2u, 60u, 0u, 0u);
	/* S103 P6: the hand-over's writes wait for the release hold */
	CHECK(qn == 0u, "NM-HOLD: the fundamental's writes wait");
	host_now_us += 51000u;
	midiNoteMode_service();
	CHECK(qn == 4u, "fundamental release queues coa and 3 intervals");
	{
		unsigned hasCoa = 0u, has66 = 0u, has70 = 0u, has73 = 0u;
		unsigned i;

		for (i = 0u; i < qn; i++) {
			if (qlog[i].target == instrumentParam_make(0u, COL_IDX_COARSE) &&
			    qlog[i].value == 52u) hasCoa = 1u;
			if (qlog[i].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1 + 1u) &&
			    qlog[i].value == 66u) has66 = 1u;
			if (qlog[i].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1 + 2u) &&
			    qlog[i].value == 70u) has70 = 1u;
			if (qlog[i].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1) &&
			    qlog[i].value == 73u) has73 = 1u;
		}
		CHECK(hasCoa && has66 && has70 && has73,
		      "fundamental hand-over keeps every held pitch");
	}
	CHECK(last_lr.kind == LIVEREC_HIT_AUTO && last_lr.autoCount == 4u,
	      "hand-over records up to four entries");

	/* a non-fundamental release returns its group to the patch value */
	qn = 0u;
	(void)midiNoteMode_noteOff(0u, 2u, 71u, 0u, 0u);
	CHECK(qn == 0u, "NM-HOLD: an owner's restore waits");
	host_now_us += 51000u;
	midiNoteMode_service();
	CHECK(qn == 1u && qlog[0].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1 + 2u) &&
	      qlog[0].value == 63u, "non-fundamental release restores in3");

	/* all keys up: sus off, the hold cleared, the group freed */
	qn = 0u;
	(void)midiNoteMode_noteOff(0u, 2u, 64u, 0u, 0u);
	(void)midiNoteMode_noteOff(0u, 2u, 67u, 0u, 0u);
	(void)midiNoteMode_noteOff(0u, 2u, 74u, 0u, 0u);
	CHECK(qlog[qn - 1u].target == instrumentParam_make(0u, COL_IDX_SUSTAIN) &&
	      qlog[qn - 1u].value == 0u && holdOn == 0u, "all keys up: sus off");
	/* NM-HOLD1 (S103 P6): the chord was released inside the hold: only
	 * sus = off was queued, and nothing follows when the hold would end */
	CHECK(qn == 1u, "NM-HOLD1: a whole-chord release writes only sus = off");
	host_now_us += 100000u;
	midiNoteMode_service();
	CHECK(qn == 1u, "NM-HOLD1: no deferred write after the group is freed");
	host_reset_calls();
	(void)midiNoteMode_noteOn(0u, 2u, 60u, 0u, 48u, 100u, 0u);
	CHECK(normal_calls == 1u, "the freed group starts again");

	/* F' previously owned an interval: that group returns to the patch */
	(void)midiNoteMode_noteOn(0u, 2u, 64u, 0u, 52u, 90u, 0u);   /* in1 */
	(void)midiNoteMode_noteOn(0u, 2u, 67u, 0u, 55u, 90u, 0u);   /* in2 */
	qn = 0u;
	(void)midiNoteMode_noteOff(0u, 2u, 60u, 0u, 0u);
	host_now_us += 51000u;   /* S103 P6: after the release hold */
	midiNoteMode_service();
	{
		unsigned hasRestore = 0u, has66 = 0u, i;

		for (i = 0u; i < qn; i++) {
			if (qlog[i].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1) &&
			    qlog[i].value == 63u) hasRestore = 1u;
			if (qlog[i].target == instrumentParam_make(0u, COL_IDX_INTERVAL_1 + 1u) &&
			    qlog[i].value == 66u) has66 = 1u;
		}
		CHECK(hasRestore && has66,
		      "F''s old interval group returns to the patch");
	}
	/* leave this group */
	(void)midiNoteMode_noteOff(0u, 2u, 64u, 0u, 0u);
	(void)midiNoteMode_noteOff(0u, 2u, 67u, 0u, 0u);

	/* revalidation: a type change drops the group and clears the hold */
	host_reset_calls();
	(void)midiNoteMode_noteOn(0u, 2u, 60u, 0u, 48u, 100u, 0u);
	qn = 0u;
	host_slot_type[0][0] = 0u;
	midiNoteMode_service();
	/* S096 P3 assessment F4: after a type change nothing is queued (the
	 * Colloid's sus index would name another type's row); the hold clears */
	CHECK(qn == 0u && holdOn == 0u,
	      "a type change drops the group without writing the new instrument");
	host_slot_type[0][0] = INSTRUMENT_TYPE_COL;
	host_reset_calls();
	(void)midiNoteMode_noteOn(0u, 2u, 60u, 0u, 48u, 100u, 0u);
	CHECK(normal_calls == 1u, "the dropped group starts again");
	/* the overlay coming on (still a Colloid): sus = off is queued */
	qn = 0u;
	host_overlay = 1u;
	midiNoteMode_service();
	host_overlay = 0u;
	CHECK(qn == 1u && qlog[0].target == instrumentParam_make(0u, COL_IDX_SUSTAIN) &&
	      qlog[0].value == 0u && holdOn == 0u,
	      "the overlay drops a Colloid group with sus off");
	(void)midiNoteMode_noteOn(0u, 2u, 60u, 0u, 48u, 100u, 0u);

	/* a Scene change keeps the keys and re-asserts sus once */
	qn = 0u;
	host_epoch++;
	midiNoteMode_service();
	{
		unsigned hasSus = 0u, hasCoa2 = 0u, i;

		for (i = 0u; i < qn; i++) {
			if (qlog[i].target == instrumentParam_make(0u, COL_IDX_SUSTAIN) &&
			    qlog[i].value == 1u) hasSus = 1u;
			if (qlog[i].target == instrumentParam_make(0u, COL_IDX_COARSE)) hasCoa2 = 1u;
		}
		CHECK(hasSus && hasCoa2, "a Scene change re-asserts the live state");
	}
	qn = 0u;
	midiNoteMode_service();
	CHECK(qn == 0u, "the re-assert happens once per Scene change");

	/* six paraphonic Colloids at once */
	reset_scene();
	host_reset_calls();
	for (t = 0u; t < 6u; t++) {
		host_slot_type[0][t] = INSTRUMENT_TYPE_COL;
		host_track_channel[0][t] = (uint8_t)(2u + t);
	}
	for (t = 0u; t < 6u; t++)
		(void)midiNoteMode_noteOn(t, (uint8_t)(2u + t), 60u, 0u, 48u, 100u, 0u);
	CHECK(normal_calls == 6u, "six paraphonic Colloids trigger");

	/*
	 * S103 P6: the release hold, NM-HOLD2..7. Each starts a fresh group:
	 * C3 (60, the fundamental), E3 (64, in1 = 67), G3 (67, in2 = 70); the
	 * patch is coa 48, in1..in3 63.
	 */
#define HOLD_SETUP() do { \
	reset_scene(); \
	host_slot_type[0][0] = INSTRUMENT_TYPE_COL; \
	host_track_channel[0][0] = 2u; \
	host_slot_param[0][0][COL_IDX_COARSE] = 48u; \
	host_slot_param[0][0][COL_IDX_INTERVAL_1] = 63u; \
	host_slot_param[0][0][COL_IDX_INTERVAL_1 + 1u] = 63u; \
	host_slot_param[0][0][COL_IDX_INTERVAL_1 + 2u] = 63u; \
	(void)midiNoteMode_noteOn(0u, 2u, 60u, 0u, 48u, 100u, 0u); \
	(void)midiNoteMode_noteOn(0u, 2u, 64u, 0u, 52u, 100u, 0u); \
	(void)midiNoteMode_noteOn(0u, 2u, 67u, 0u, 55u, 100u, 0u); \
	qn = 0u; \
} while (0)
#define Q_IS(k, idx, val) (qlog[k].target == instrumentParam_make(0u, (idx)) && \
                           qlog[k].value == (val))

	/* NM-HOLD2: an owner's release waits 50 ms, then restores once */
	HOLD_SETUP();
	(void)midiNoteMode_noteOff(0u, 2u, 64u, 0u, 0u);
	host_now_us += 49000u;
	midiNoteMode_service();
	CHECK(qn == 0u, "NM-HOLD2: nothing before 50 ms");
	host_now_us += 2000u;
	midiNoteMode_service();
	CHECK(qn == 1u && Q_IS(0, COL_IDX_INTERVAL_1, 63u),
	      "NM-HOLD2: in1 back to the patch at 51 ms");
	CHECK(last_lr.kind == LIVEREC_HIT_AUTO && last_lr.autoCount == 1u &&
	      last_lr.autoValue[0] == 63u, "NM-HOLD2: reported once to LiveRecord");
	midiNoteMode_service();
	CHECK(qn == 1u, "NM-HOLD2: written once");

	/* NM-HOLD3: the fundamental's hand-over, deferred, same values */
	HOLD_SETUP();
	(void)midiNoteMode_noteOff(0u, 2u, 60u, 0u, 0u);
	host_now_us += 51000u;
	midiNoteMode_service();
	CHECK(qn == 3u && Q_IS(0, COL_IDX_COARSE, 52u) &&
	      Q_IS(1, COL_IDX_INTERVAL_1, 63u) && Q_IS(2, COL_IDX_INTERVAL_1 + 1u, 66u),
	      "NM-HOLD3: coa +4, in1 (F''s old group) to the patch, in2 +3");

	/* NM-HOLD4: a key pressed inside the hold flushes first, then lands */
	HOLD_SETUP();
	(void)midiNoteMode_noteOff(0u, 2u, 64u, 0u, 0u);
	host_now_us += 20000u;
	(void)midiNoteMode_noteOn(0u, 2u, 69u, 0u, 57u, 100u, 0u);
	CHECK(qn == 2u && Q_IS(0, COL_IDX_INTERVAL_1, 63u) &&
	      Q_IS(1, COL_IDX_INTERVAL_1, 72u),
	      "NM-HOLD4: the restore, then the new key's in1 (+9), in that order");
	host_now_us += 60000u;
	midiNoteMode_service();
	CHECK(qn == 2u, "NM-HOLD4: nothing left pending");

	/* NM-HOLD5: a Pattern trigger and a Scene change flush first */
	HOLD_SETUP();
	(void)midiNoteMode_noteOff(0u, 2u, 67u, 0u, 0u);
	midiNoteMode_prepareTrigger(0u);
	CHECK(qn >= 1u && Q_IS(0, COL_IDX_INTERVAL_1 + 1u, 63u),
	      "NM-HOLD5: a Pattern trigger writes the pending restore first");
	HOLD_SETUP();
	(void)midiNoteMode_noteOff(0u, 2u, 64u, 0u, 0u);
	host_epoch++;
	midiNoteMode_service();
	CHECK(qn >= 1u && Q_IS(0, COL_IDX_INTERVAL_1, 63u),
	      "NM-HOLD5: a Scene change writes the pending restore first");

	/* NM-HOLD6: the TIM2 wrap */
	HOLD_SETUP();
	host_now_us = 0xFFFFFFFFu - 10000u;
	(void)midiNoteMode_noteOff(0u, 2u, 64u, 0u, 0u);
	host_now_us += 40000u;   /* wraps past 0 */
	midiNoteMode_service();
	CHECK(qn == 0u, "NM-HOLD6: 40 ms across the wrap is still held");
	host_now_us += 11000u;
	midiNoteMode_service();
	CHECK(qn == 1u && Q_IS(0, COL_IDX_INTERVAL_1, 63u),
	      "NM-HOLD6: fires at 51 ms across the wrap");

	/* NM-HOLD7: each release restarts the hold; both then go out together */
	HOLD_SETUP();
	(void)midiNoteMode_noteOff(0u, 2u, 64u, 0u, 0u);
	host_now_us += 30000u;
	(void)midiNoteMode_noteOff(0u, 2u, 67u, 0u, 0u);
	host_now_us += 30000u;
	midiNoteMode_service();
	CHECK(qn == 0u, "NM-HOLD7: 30 ms after the latest release is still held");
	host_now_us += 21000u;
	midiNoteMode_service();
	CHECK(qn == 2u && Q_IS(0, COL_IDX_INTERVAL_1, 63u) &&
	      Q_IS(1, COL_IDX_INTERVAL_1 + 1u, 63u),
	      "NM-HOLD7: both restores at 51 ms after the latest release");
#undef HOLD_SETUP
#undef Q_IS

	/*
	 * S096 P3 assessment F10: every key, full detail. All 128 notes held on
	 * one group (one trigger, the hold on), then released in a shuffled
	 * order: no sus = off and the hold kept until the very last key, then
	 * exactly one sus = off and the hold cleared; the freed group starts
	 * again with a new trigger.
	 */
	reset_scene();
	host_slot_type[0][0] = INSTRUMENT_TYPE_COL;
	host_track_channel[0][0] = 2u;
	{
		uint8_t order[128];
		uint32_t rs = 0x2545F491u;
		unsigned k, early = 0u, lastOff = 0u, i;

		for (k = 0u; k < 128u; k++)
			(void)midiNoteMode_noteOn(0u, 2u, (uint8_t)k, 0u, (uint8_t)k, 100u, 0u);
		CHECK(normal_calls == 1u && holdOn == 1u,
		      "128 keys: one trigger, the hold on");
		for (k = 0u; k < 128u; k++)
			order[k] = (uint8_t)k;
		for (k = 127u; k > 0u; k--) {
			uint8_t tmp;
			unsigned j;

			rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5;
			j = rs % (k + 1u);
			tmp = order[k]; order[k] = order[j]; order[j] = tmp;
		}
		for (k = 0u; k < 128u; k++) {
			unsigned susOff = 0u;

			qn = 0u;
			(void)midiNoteMode_noteOff(0u, 2u, order[k], 0u, 0u);
			for (i = 0u; i < qn; i++)
				if (qlog[i].target == instrumentParam_make(0u, COL_IDX_SUSTAIN) &&
				    qlog[i].value == 0u)
					susOff++;
			if (k < 127u && (susOff != 0u || holdOn != 1u))
				early++;
			if (k == 127u)
				lastOff = susOff;
		}
		CHECK(early == 0u, "128 keys: no release before the last key");
		CHECK(lastOff == 1u && holdOn == 0u,
		      "128 keys: the last key releases once and clears the hold");
		(void)midiNoteMode_noteOn(0u, 2u, 60u, 0u, 60u, 100u, 0u);
		CHECK(normal_calls == 2u, "128 keys: the freed group triggers again");
	}

	/* S106 P4: the held-key count and the sustain-mode release entry
	 * (NM-KEY1..5). */
	{
		uint8_t firstFlags;

		/* NM-KEY1: two note-ons, the stage read on the second. */
		reset_scene();
		host_slot_type[0][2] = INSTRUMENT_TYPE_COL;
		host_sounding = 0u;
		(void)midiNoteMode_noteOn(2u, 10u, 64u, 0u, 64u, 77u, 0u);
		firstFlags = last_lr.keyFlags;
		host_sounding = 1u;
		(void)midiNoteMode_noteOn(2u, 10u, 67u, 0u, 67u, 77u, 0u);
		CHECK((firstFlags & LIVEREC_KEY_NOTE) != 0u &&
		      (firstFlags & LIVEREC_KEY_SOUNDING) == 0u,
		      "NM-KEY1: the first key is a note, silent at the read");
		CHECK((last_lr.keyFlags & LIVEREC_KEY_NOTE) != 0u &&
		      (last_lr.keyFlags & LIVEREC_KEY_SOUNDING) != 0u,
		      "NM-KEY1: a sounding Colloid marks the second key");

		/* NM-KEY2: only the last key-up releases, with its age. */
		release_calls = 0u;
		(void)midiNoteMode_noteOff(2u, 10u, 64u, 0u, 0u);
		CHECK(release_calls == 0u, "NM-KEY2: the first key-up releases nothing");
		(void)midiNoteMode_noteOff(2u, 10u, 67u, 0u, 300u);
		CHECK(release_calls == 1u && release_track == 2u &&
		      release_source == LIVEREC_KEY_NOTE && release_age == 300u,
		      "NM-KEY2: the last key-up releases once with its age");

		/* NM-KEY3: a stray note-off clamps at 0. */
		release_calls = 0u;
		(void)midiNoteMode_noteOff(2u, 10u, 60u, 0u, 0u);
		CHECK(release_calls == 0u, "NM-KEY3: a stray note-off writes nothing");
		(void)midiNoteMode_noteOn(2u, 10u, 60u, 0u, 60u, 77u, 0u);
		(void)midiNoteMode_noteOff(2u, 10u, 60u, 0u, 0u);
		CHECK(release_calls == 1u, "NM-KEY3: a new key pair releases once");

		/* NM-KEY4: a Tetrakt layer note is a note key with no SOUNDING. */
		reset_scene();
		host_slot_type[0][1] = INSTRUMENT_TYPE_TKT;
		host_sounding = 1u;
		release_calls = 0u;
		(void)midiNoteMode_noteOn(1u, 10u, 65u, 1u, 61u, 90u, 0u);
		CHECK(last_lr.keyFlags == LIVEREC_KEY_NOTE,
		      "NM-KEY4: a layer note has no SOUNDING flag");
		(void)midiNoteMode_noteOff(1u, 10u, 65u, 1u, 0u);
		CHECK(release_calls == 1u, "NM-KEY4: the layer track releases once");

		/* NM-KEY5: paraphonic mode reports no key and no release. */
		reset_scene();
		host_slot_type[0][0] = INSTRUMENT_TYPE_COL;
		host_track_channel[0][0] = 2u;
		host_sounding = 1u;
		release_calls = 0u;
		host_reset_calls();
		(void)midiNoteMode_noteOn(0u, 2u, 60u, 0u, 48u, 100u, 0u);
		CHECK(last_lr.keyFlags == 0u, "NM-KEY5: PARA reports no key flags");
		(void)midiNoteMode_noteOff(0u, 2u, 60u, 0u, 0u);
		CHECK(release_calls == 0u, "NM-KEY5: PARA releases nothing");
	}

	/* S106 P4: the key hold (NM-KEY6..8). */
	{
		/* NM-KEY6: begin before the trigger; a second key is legato. */
		reset_scene();
		host_slot_type[0][2] = INSTRUMENT_TYPE_COL;
		host_keyhold = SEQ_TRIG_HOLD;
		host_sounding = 0u;
		(void)midiNoteMode_noteOn(2u, 10u, 60u, 0u, 60u, 90u, 0u);
		CHECK(begin_calls == 1u && begin_track == 2u && begin_seq != 0u &&
		      begin_seq < ex_seq, "NM-KEY6: begin before the trigger");
		CHECK(last_flags == SEQ_TRIG_HOLD, "NM-KEY6: the first key holds");
		host_sounding = 1u;
		(void)midiNoteMode_noteOn(2u, 10u, 64u, 0u, 64u, 90u, 0u);
		CHECK(last_flags == (SEQ_TRIG_HOLD | SEQ_TRIG_LEGATO),
		      "NM-KEY6: an overlapping sounding key is legato");
		reset_scene();
		host_slot_type[0][2] = INSTRUMENT_TYPE_COL;
		host_keyhold = SEQ_TRIG_HOLD;
		host_sounding = 0u;
		(void)midiNoteMode_noteOn(2u, 10u, 65u, 0u, 65u, 90u, 0u);
		CHECK(last_flags == SEQ_TRIG_HOLD,
		      "NM-KEY6: an overlapping silent key is not legato");

		/* NM-KEY7: the last key-up ends the hold before the release write. */
		reset_scene();
		host_slot_type[0][2] = INSTRUMENT_TYPE_COL;
		host_keyhold = SEQ_TRIG_HOLD;
		host_sounding = 0u;
		(void)midiNoteMode_noteOn(2u, 10u, 60u, 0u, 60u, 90u, 0u);
		(void)midiNoteMode_noteOn(2u, 10u, 64u, 0u, 64u, 90u, 0u);
		end_calls = 0u; release_calls = 0u; end_seq = release_seq = 0u;
		(void)midiNoteMode_noteOff(2u, 10u, 60u, 0u, 0u);
		CHECK(end_calls == 0u && release_calls == 0u,
		      "NM-KEY7: the first key-up ends nothing");
		(void)midiNoteMode_noteOff(2u, 10u, 64u, 0u, 0u);
		CHECK(end_calls == 1u && end_track == 2u && release_calls == 1u &&
		      end_seq != 0u && end_seq < release_seq,
		      "NM-KEY7: the last key-up ends the hold first");

		/* NM-KEY8: sustain mode off changes nothing. */
		reset_scene();
		host_slot_type[0][2] = INSTRUMENT_TYPE_COL;
		host_keyhold = 0u;
		(void)midiNoteMode_noteOn(2u, 10u, 60u, 0u, 60u, 90u, 0u);
		CHECK(last_flags == 0u && begin_calls == 0u,
		      "NM-KEY8: no hold flag, no begin");
		(void)midiNoteMode_noteOff(2u, 10u, 60u, 0u, 0u);
		CHECK(end_calls == 0u, "NM-KEY8: no hold end");
	}

	/* S106 P9: the live arp (MNM_ARP, NM-ARP1..9). */
	{
		/* NM-ARP1: an arp track is MNM_ARP ahead of PARA and LAYER4. */
		reset_scene();
		host_slot_type[0][0] = INSTRUMENT_TYPE_COL;
		host_slot_type[0][1] = INSTRUMENT_TYPE_TKT;
		host_track_channel[0][0] = 2u;
		host_arp_tracks = 0x03u;
		CHECK(midiNoteMode_trackMode(0u, 0u, 2u) == MNM_ARP,
		      "NM-ARP1: an arp Colloid on its own channel is not PARA");
		CHECK(midiNoteMode_trackMode(0u, 1u, 10u) == MNM_ARP,
		      "NM-ARP1: an arp Tetrakt is not LAYER4");
		host_arp_tracks = 0u;
		CHECK(midiNoteMode_trackMode(0u, 0u, 2u) == MNM_PARA,
		      "NM-ARP1: not arp: PARA as before");

		/* NM-ARP2: a key on an arp track triggers nothing, arms the arp
		 * at position 0, counts and reports like a normal key. */
		reset_scene();
		host_slot_type[0][2] = INSTRUMENT_TYPE_COL;
		host_arp_tracks = 0x04u;
		host_keyhold = SEQ_TRIG_HOLD;
		(void)midiNoteMode_noteOn(2u, 10u, 60u, 0u, 60u, 90u, 0u);
		CHECK(normal_calls == 0u && begin_calls == 0u,
		      "NM-ARP2: no direct trigger, no key hold");
		CHECK(arp_begin == 1u && arp_last_track == 2u && arp_last_p == 0u &&
		      arp_last_note == 60u, "NM-ARP2: the arp arms at position 0");
		CHECK((last_lr.keyFlags & LIVEREC_KEY_NOTE) != 0u && last_lr.note == 60u,
		      "NM-ARP2: the key is reported as input (G30)");

		/* NM-ARP3: a second key keeps the arp armed and the position. */
		(void)midiNoteMode_noteOn(2u, 10u, 64u, 0u, 64u, 90u, 0u);
		CHECK(arp_begin == 1u && arp_set == 1u && arp_last_n == 2u &&
		      arp_last_p == 0u, "NM-ARP3: no new begin; two keys; same place");

		/* NM-ARP4: notes played advance the position before the refill. */
		host_arp_fired = 3u;
		midiNoteMode_service();
		CHECK(arp_last_p == 3u && arp_last_note == 64u,
		      "NM-ARP4: three notes played: position 3");
		midiNoteMode_service();
		CHECK(arp_last_p == 3u, "NM-ARP4: no notes played: position kept");

		/* NM-ARP5: a key-up keeps the arp; the last ends it and the hold. */
		release_calls = 0u;
		(void)midiNoteMode_noteOff(2u, 10u, 60u, 0u, 0u);
		CHECK(arp_end == 0u && arp_last_n == 1u && release_calls == 0u,
		      "NM-ARP5: one key left: the arp goes on");
		(void)midiNoteMode_noteOff(2u, 10u, 64u, 0u, 120u);
		CHECK(arp_end == 1u && release_calls == 1u && release_age == 120u,
		      "NM-ARP5: the last key-up ends the arp and the hold");

		/* NM-ARP6: a single key that passes plays itself; a second key
		 * makes a chord that arms the arp. */
		reset_scene();
		host_slot_type[0][2] = INSTRUMENT_TYPE_COL;
		host_arp_tracks = 0x04u;
		host_arp_pass = 1u;
		(void)midiNoteMode_noteOn(2u, 10u, 62u, 0u, 62u, 90u, 0u);
		CHECK(normal_calls == 1u && arp_begin == 0u,
		      "NM-ARP6: a passing key plays itself");
		(void)midiNoteMode_noteOn(2u, 10u, 65u, 0u, 65u, 90u, 0u);
		CHECK(normal_calls == 1u && arp_begin == 1u && arp_last_n == 2u &&
		      arp_last_key0 == 62u, "NM-ARP6: two keys arm the chord arp");

		/* NM-ARP7: the track stops being arp: the service ends it. */
		host_arp_tracks = 0u;
		midiNoteMode_service();
		CHECK(arp_end == 1u, "NM-ARP7: no longer arp: the arp ends");
		(void)midiNoteMode_noteOff(2u, 10u, 62u, 0u, 0u);
		(void)midiNoteMode_noteOff(2u, 10u, 65u, 0u, 0u);
		CHECK(arp_end == 1u, "NM-ARP7: later key-ups end nothing more");

		/* NM-ARP8: the overlay's entry (Q6) arms without a LiveRecord
		 * report and releases its key. */
		reset_scene();
		host_slot_type[0][3] = INSTRUMENT_TYPE_COL;
		host_arp_tracks = 0x08u;
		CHECK(midiNoteMode_arpKeyOn(3u, 70u, 100u) == 1u && arp_begin == 1u &&
		      last_lr.note == 0u, "NM-ARP8: the overlay key arms, no report");
		midiNoteMode_arpKeyOff(3u, 70u);
		CHECK(arp_end == 1u, "NM-ARP8: its release ends the arp");
		CHECK(midiNoteMode_arpKeyOn(4u, 70u, 100u) == 0u,
		      "NM-ARP8: a non-arp track does not take the key");

		/* NM-ARP9 (S106 P9 Step Multiple): the note source's mul6 reaches
		 * the sequencer at the arm and at every refill, so a changed
		 * multiple applies from the next note. */
		reset_scene();
		host_slot_type[0][3] = INSTRUMENT_TYPE_COL;
		host_arp_tracks = 0x08u;
		host_arp_mul6 = 9u;
		(void)midiNoteMode_arpKeyOn(3u, 70u, 100u);
		CHECK(arp_begin == 1u && arp_last_mul6 == 9u,
		      "NM-ARP9: the arm carries mul6");
		host_arp_mul6 = 16u;
		host_arp_fired = 1u;
		midiNoteMode_service();
		CHECK(arp_set >= 1u && arp_last_mul6 == 16u,
		      "NM-ARP9: a refill carries the new mul6");
		midiNoteMode_arpKeyOff(3u, 70u);
	}

	printf("%s (%u failures)\n", failures ? "FAIL" : "PASS", failures);
	return failures ? 1 : 0;
}
