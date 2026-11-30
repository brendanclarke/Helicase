/*
 * scene_targets.c - host laws ST-1 .. ST-8 for the Scene target table after
 * S106 P7 (audio out and shuffle out, 35 generator lanes in, layout B).
 *
 * What:       compiles the extracted firmware table and lookups
 *             (build/gen/scene_targets_funcs.c) over the extracted descriptor
 *             types and checks:
 *               ST-1  64 rows, row i has ID 384 + i;
 *               ST-2  the surviving IDs did not move (morph 384..389, srt
 *                     390, 7dc 391, FX send 398..403, fxm 404, length
 *                     405..411, scale 412..418);
 *               ST-3  every k 0..34 encodes and decodes to index 8 + k or
 *                     29 + k;
 *               ST-4  the two removed kinds are gone (GEN_LANE is 7, the
 *                     table has no audio-out/shuffle row);
 *               ST-5  a lane is valid for automation exactly while
 *                     gen_laneInUse() says its track's type uses it (both
 *                     answers, through a host stub), never for velocity or
 *                     LFO; a non-lane automation target still is;
 *               ST-6  the formatters build 1g1..7g5 and Track / 1 Gen 1;
 *               ST-7  lane rows carry NULL name strings (MIDI Learn skips
 *                     them).
 * Why:        stored Pattern automation and MIDI Learn rows address these
 *             IDs; a reordered or mis-tagged lane row would silently drive
 *             the wrong track's generator. The Makefile break shifts the
 *             decode by one and must fail ST-3.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test scene_targets.
 * Affiliates: Core/Bank/Scene/SceneModTargets.c/.h.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define INSTRUMENT_PARAM_INVALID 0xFFFFu
#define INSTRUMENT_VOICE_ID_COUNT 384u
#define NUM_TRACKS 7u
static const char menuText_off[3] = { 'o', 'f', 'f' };
typedef uint16_t scene_mod_target_id_t;   /* SceneModTargets.h:7 (one-line) */

/*
 * S106 P7 assessment A1: sceneModTarget_valid() (extracted before
 * sceneModTarget_genLaneOf() in --func order) calls the lane decoder and the
 * engine's gen_laneInUse() since E-13. The prototype keeps the firmware text
 * compilable; the stub is the dependency, switched by ST-5 so the law sees
 * both answers of the engine.
 */
uint8_t sceneModTarget_genLaneOf(uint16_t id, uint8_t *track, uint8_t *lane);
static uint8_t host_laneInUse;            /* ST-5: the engine's answer */
static uint8_t gen_laneInUse(uint8_t track, uint8_t lane)
{
	(void)track;
	(void)lane;
	return host_laneInUse;
}

#include "scene_targets_types.h"
#include "scene_targets_funcs.c"

static int failures;

static void expect(int cond, const char *msg, unsigned a, unsigned b)
{
	if (!cond) {
		printf("FAIL: %s (%u, %u)\n", msg, a, b);
		failures++;
	}
}

int main(void)
{
	unsigned t, l, i;

	/* ST-1: 64 rows, row i has ID 384 + i. */
	expect(SCENE_MOD_TARGET_COUNT == 64u, "ST-1: 64 rows",
	       (unsigned)SCENE_MOD_TARGET_COUNT, 64u);
	for (i = 0u; i < SCENE_MOD_TARGET_COUNT; i++)
		expect(scene_mod_targets[i].id == 384u + i,
		       "ST-1: row i has ID 384 + i", i,
		       scene_mod_targets[i].id);

	/* ST-2: the surviving IDs did not move. */
	for (i = 0u; i < 6u; i++)
		expect(scene_mod_targets[i].kind == SCENE_MOD_TARGET_KIND_VOICE_MORPH &&
		       scene_mod_targets[i].id == 384u + i,
		       "ST-2: voice Morph 384..389", i, scene_mod_targets[i].id);
	expect(scene_mod_targets[6].kind == SCENE_MOD_TARGET_KIND_RETIRED &&
	       scene_mod_targets[6].id == 390u, "ST-2: srt stays 390", 6u,
	       scene_mod_targets[6].id);
	expect(scene_mod_targets[7].kind ==
	           SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY &&
	       scene_mod_targets[7].id == 391u, "ST-2: 7dc stays 391", 7u,
	       scene_mod_targets[7].id);
	for (i = 0u; i < 6u; i++)
		expect(scene_mod_targets[14u + i].kind ==
		           SCENE_MOD_TARGET_KIND_FX_SEND &&
		       scene_mod_targets[14u + i].id == 398u + i,
		       "ST-2: FX send 398..403", 14u + i,
		       scene_mod_targets[14u + i].id);
	expect(scene_mod_targets[20].kind ==
	           SCENE_MOD_TARGET_KIND_EFFECT_MORPH &&
	       scene_mod_targets[20].id == 404u, "ST-2: fxm stays 404", 20u,
	       scene_mod_targets[20].id);
	for (i = 0u; i < 7u; i++)
		expect(scene_mod_targets[21u + i].kind ==
		           SCENE_MOD_TARGET_KIND_TRACK_LENGTH &&
		       scene_mod_targets[21u + i].id == 405u + i,
		       "ST-2: length 405..411", 21u + i,
		       scene_mod_targets[21u + i].id);
	for (i = 0u; i < 7u; i++)
		expect(scene_mod_targets[28u + i].kind ==
		           SCENE_MOD_TARGET_KIND_TRACK_SCALE &&
		       scene_mod_targets[28u + i].id == 412u + i,
		       "ST-2: scale 412..418", 28u + i,
		       scene_mod_targets[28u + i].id);

	/* ST-3: layout B encode/decode. */
	for (t = 0u; t < 7u; t++) {
		for (l = 0u; l < SCENE_MOD_GEN_LANES; l++) {
			const unsigned k = 5u * t + l;
			const unsigned index = (k < 6u) ? (8u + k) : (29u + k);
			const uint16_t id =
			    sceneModTarget_genLaneId((uint8_t)t, (uint8_t)l);
			uint8_t dt = 0xFFu;
			uint8_t dl = 0xFFu;

			expect(id == 384u + index, "ST-3: lane ID is 384 + index",
			       k, id);
			expect(sceneModTarget_genLaneOf(id, &dt, &dl) != 0u,
			       "ST-3: lane ID decodes", k, id);
			expect(dt == t && dl == l,
			       "ST-3: decode gives (track, lane)", dt, dl);
		}
	}
	expect(sceneModTarget_genLaneId(7u, 0u) == INSTRUMENT_PARAM_INVALID,
	       "ST-3: track 7 is refused", 7u, 0u);
	expect(sceneModTarget_genLaneId(0u, SCENE_MOD_GEN_LANES) ==
	           INSTRUMENT_PARAM_INVALID,
	       "ST-3: lane 5 is refused", 0u, SCENE_MOD_GEN_LANES);

	/* ST-4: the removed kinds are gone. */
	expect(SCENE_MOD_TARGET_KIND_GEN_LANE == 7u,
	       "ST-4: GEN_LANE is the last kind (7)", 0u,
	       SCENE_MOD_TARGET_KIND_GEN_LANE);
	expect(SCENE_MOD_TARGET_KIND_TRACK_SCALE == 6u,
	       "ST-4: scale is 6 (no audio-out/shuffle kinds)", 0u,
	       SCENE_MOD_TARGET_KIND_TRACK_SCALE);
	for (i = 0u; i < SCENE_MOD_TARGET_COUNT; i++)
		expect(scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_GEN_LANE ||
		       scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_VOICE_MORPH ||
		       scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_RETIRED ||
		       scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_SLOT6_TRACK7_AMP_DECAY ||
		       scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_FX_SEND ||
		       scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_EFFECT_MORPH ||
		       scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_TRACK_LENGTH ||
		       scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_TRACK_SCALE,
		       "ST-4: row kind is one of the surviving kinds", i,
		       scene_mod_targets[i].kind);

	/*
	 * ST-5: a lane is valid for automation only while the engine says its
	 * track's type has a field on it (gen_laneInUse(), E-13); never for
	 * velocity or LFO. Both engine answers are tested (assessment A1).
	 */
	for (i = 0u; i < 2u; i++) {
		host_laneInUse = (uint8_t)i;
		for (t = 0u; t < 7u; t++) {
			for (l = 0u; l < SCENE_MOD_GEN_LANES; l++) {
				const uint16_t id =
				    sceneModTarget_genLaneId((uint8_t)t, (uint8_t)l);

				expect(sceneModTarget_valid(id,
				           SCENE_MOD_TARGET_USE_AUTOMATION) == i,
				       "ST-5: a lane is automatable exactly while in use",
				       t * 10u + l, i);
				expect(sceneModTarget_valid(id,
				           SCENE_MOD_TARGET_USE_VELOCITY) == 0u,
				       "ST-5: a lane is never velocity", t, l);
				expect(sceneModTarget_valid(id,
				           SCENE_MOD_TARGET_USE_LFO) == 0u,
				       "ST-5: a lane is never LFO", t, l);
			}
		}
	}
	host_laneInUse = 0u;
	expect(sceneModTarget_valid(412u,
	           SCENE_MOD_TARGET_USE_AUTOMATION) != 0u,
	       "ST-5: a surviving scale target is automatable", 412u, 0u);

	/* ST-6: the formatters build lane names. */
	for (t = 0u; t < 7u; t++) {
		for (l = 0u; l < SCENE_MOD_GEN_LANES; l++) {
			char s3[3];
			char cat8[8];
			char lng8[8];
			const uint16_t id =
			    sceneModTarget_genLaneId((uint8_t)t, (uint8_t)l);

			sceneModTarget_formatShort(id, s3);
			expect(s3[0] == (char)('1' + t) && s3[1] == 'g' &&
			       s3[2] == (char)('1' + l),
			       "ST-6: short name is <t>g<l>", t, l);
			sceneModTarget_formatFull(id, cat8, lng8);
			expect(memcmp(cat8, "Track   ", 8u) == 0,
			       "ST-6: category Track", t, l);
			expect(lng8[0] == (char)('1' + t) &&
			       memcmp(&lng8[1], " Gen ", 5u) == 0 &&
			       lng8[6] == (char)('1' + l),
			       "ST-6: long name is <t> Gen <l>", t, l);
		}
	}

	/* ST-7: lane rows carry no strings. */
	for (i = 8u; i <= 13u; i++)
		expect(scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_GEN_LANE &&
		       scene_mod_targets[i].short_name == 0 &&
		       scene_mod_targets[i].long_name == 0,
		       "ST-7: lane row has NULL names", i, 0u);
	for (i = 35u; i <= 63u; i++)
		expect(scene_mod_targets[i].kind ==
		           SCENE_MOD_TARGET_KIND_GEN_LANE &&
		       scene_mod_targets[i].short_name == 0 &&
		       scene_mod_targets[i].long_name == 0,
		       "ST-7: lane row has NULL names", i, 0u);

	/* ST-8 (S106 P8, W3): a track copy moves its own lanes and keeps the
	 * others; the lane index survives the layout-B boundary; a non-lane
	 * target is not handled here. */
	{
		uint16_t out = 0u;
		const uint16_t l23 = sceneModTarget_genLaneId(2u, 3u);
		const uint16_t l53 = sceneModTarget_genLaneId(5u, 3u);
		const uint16_t l41 = sceneModTarget_genLaneId(4u, 1u);
		const uint16_t l04 = sceneModTarget_genLaneId(0u, 4u);
		const uint16_t l34 = sceneModTarget_genLaneId(3u, 4u);

		expect(sceneModTarget_genLaneRetarget(l23, 2u, 5u, &out) == 1u &&
		       out == l53, "ST-8: own lane follows the copy", out, l53);
		expect(sceneModTarget_genLaneRetarget(l41, 2u, 5u, &out) == 1u &&
		       out == l41, "ST-8: another track's lane stays", out, l41);
		expect(sceneModTarget_genLaneRetarget(l04, 0u, 3u, &out) == 1u &&
		       out == l34, "ST-8: index 12 -> index 48 keeps lane 4", out,
		       l34);
		out = 0x1234u;
		expect(sceneModTarget_genLaneRetarget(384u + 21u, 2u, 5u, &out) == 0u &&
		       out == 0x1234u, "ST-8: a length target is not a lane", out,
		       0x1234u);
	}

	if (failures) {
		printf("scene_targets: %d failure(s)\n", failures);
		return 1;
	}
	printf("scene_targets: ST-1..ST-8 pass\n");
	return 0;
}
