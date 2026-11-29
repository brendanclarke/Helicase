/*
 * autosave_scene.c - host laws AS-1 .. AS-3 for the AutoSave v4 Scene cells
 * (S106 P1: the generator groups 76..166).
 *
 * What:       compiles the extracted firmware getter and apply loop
 *             (build/gen/as_funcs.c: autosave_getSceneParameter(),
 *             autosave_applyScenePayload()) over the extracted
 *             scene_settings_t (as_sd.h), parameter enum (as_h.h) and
 *             constants, with raw-store stand-ins for the SceneData setters
 *             the apply loop calls, and checks:
 *               AS-1  the generator group bases are 76 / 83 / 111 / 139 and
 *                     the count is 167;
 *               AS-2  a payload with a distinct value in every generator cell
 *                     (type cells 0x81 on odd tracks, 0x01 on even tracks; the
 *                     others (i * 5 + 1) & 0x7F) applied to Scene 3 reads back
 *                     cell for cell through the getter, and cells 0..75 read
 *                     back what they held before the apply;
 *               AS-3  index 167 is out of range (the getter returns 0).
 * Why:        the AutoSave record is the only power-loss copy of live
 *             settings; a getter/apply mismatch in the new groups would
 *             silently restore the wrong lane. The Makefile break makes the
 *             getter read the next lane (the apply loop is untouched) and must
 *             fail AS-2.
 * Stand-ins:  scene_t (settings only), scene_get()/scene_getConst(), and the
 *             20 setters, each storing its value raw into the matching field.
 *             The two gen_type setters keep each other's part of the byte
 *             (GEN_TYPE_MASK / GEN_ATO_BIT), as the firmware setters do.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test autosave_scene.
 * Affiliates: Core/Bank/Scene/Autosave.c/.h, Core/Bank/Scene/SceneData.c/.h,
 *             Core/Bank/Scene/Pattern/GeneratorEngine.h.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "as_pd.h"
#include "as_im.h"
#include "as_sd.h"
#include "as_gen.h"
#include "as_h.h"

typedef struct {
	scene_settings_t settings;
} scene_t;

static scene_t host_scene[16];

static scene_t *scene_get(uint8_t i)
{
	return (i < 16u) ? &host_scene[i] : 0;
}

static const scene_t *scene_getConst(uint8_t i)
{
	return (i < 16u) ? &host_scene[i] : 0;
}

#define HS(i) (host_scene[(i)].settings)

static void scene_setMorphAmount(uint8_t s, uint8_t v) { HS(s).morph_amount = v; }
static void scene_setVoiceMorphAmount(uint8_t s, uint8_t i, uint8_t v) { HS(s).voice_morph_amount[i] = v; }
static void scene_setVoiceAudioOut(uint8_t s, uint8_t i, uint8_t v) { HS(s).audio_out[i] = v; }
static void scene_setVoiceFxSendAmount(uint8_t s, uint8_t i, uint8_t v) { HS(s).fx_send_amount[i] = v; }
static void scene_setVoiceFxSendMorph(uint8_t s, uint8_t i, uint8_t v) { HS(s).fx_send_morph[i] = v; }
static void scene_setVoiceFaderSetting(uint8_t s, uint8_t i, uint8_t v) { HS(s).fader_setting[i] = v; }
static void scene_setTrackMidiChannel(uint8_t s, uint8_t t, uint8_t v) { HS(s).midi_channel[t] = v; }
static void scene_setTrackMidiNote(uint8_t s, uint8_t t, uint8_t v) { HS(s).midi_note[t] = v; }
static void scene_setTrackMorphLength(uint8_t s, uint8_t t, uint8_t v) { HS(s).track_morph_length[t] = v; }
static void scene_setTrackMorphScale(uint8_t s, uint8_t t, uint8_t v) { HS(s).track_morph_scale[t] = v; }
static void scene_setTrackMorphShuffle(uint8_t s, uint8_t t, uint8_t v) { HS(s).track_morph_shuffle[t] = v; }
static void scene_setEffectMorphAmount(uint8_t s, uint8_t v) { HS(s).effect_morph_amount = v; }
static void scene_setBusCompSetting(uint8_t s, uint8_t i, uint8_t v) { HS(s).bus_comp[i] = v; }
static void scene_setChainCondition(uint8_t s, uint8_t i, uint8_t v) { HS(s).chain_condition[i] = v; }
static void scene_setChainNext(uint8_t s, uint8_t i, uint8_t v) { HS(s).chain_next[i] = v; }
static void scene_setGenType(uint8_t s, uint8_t t, uint8_t v)
{
	HS(s).gen_type[t] = (uint8_t)((HS(s).gen_type[t] & GEN_ATO_BIT) |
	                              (v & GEN_TYPE_MASK));
}
static void scene_setGenAto(uint8_t s, uint8_t t, uint8_t on)
{
	HS(s).gen_type[t] = (uint8_t)((HS(s).gen_type[t] & GEN_TYPE_MASK) |
	                              (on ? GEN_ATO_BIT : 0u));
}
static void scene_setGenLane(uint8_t s, uint8_t t, uint8_t l, uint8_t v) { HS(s).gen_lane[t][l] = v; }
static void scene_setGenLaneMorph(uint8_t s, uint8_t t, uint8_t l, uint8_t v) { HS(s).gen_lane_morph[t][l] = v; }
static void scene_setGenFixed(uint8_t s, uint8_t t, uint8_t l, uint8_t v) { HS(s).gen_fixed[t][l] = v; }

#include "as_funcs.c"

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
	uint8_t payload[AUTOSAVE_SCENE_PARAMETERS_OFFSET + 182u];
	uint8_t before[76];
	uint8_t want[91];
	uint8_t *raw;
	uint8_t v;
	unsigned i;

	(void)scene_get;

	/* AS-1 */
	expect(AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE == 76, "AS-1: type base 76",
	       AUTOSAVE_SCENE_PARAM_GEN_TYPE_BASE, 76u);
	expect(AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE == 83, "AS-1: lane base 83",
	       AUTOSAVE_SCENE_PARAM_GEN_LANE_BASE, 83u);
	expect(AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE == 111,
	       "AS-1: lane Morph base 111",
	       AUTOSAVE_SCENE_PARAM_GEN_LANE_MORPH_BASE, 111u);
	expect(AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE == 139, "AS-1: fixed base 139",
	       AUTOSAVE_SCENE_PARAM_GEN_FIXED_BASE, 139u);
	expect(AUTOSAVE_SCENE_PARAM_COUNT == 167, "AS-1: count 167",
	       AUTOSAVE_SCENE_PARAM_COUNT, 167u);

	/*
	 * AS-2. Scene 3 starts with a recognisable non-zero image of its
	 * pre-generator fields, so "unchanged" is a real comparison. Cells
	 * 0..75 of the payload carry what the getter reports for them now.
	 */
	raw = (uint8_t *)&host_scene[3].settings;
	for (i = 0u; i < (unsigned)offsetof(scene_settings_t, gen_type); i++)
		raw[i] = (uint8_t)(((i * 7u) + 3u) & 0x7Fu);
	memset(payload, 0, sizeof(payload));
	for (i = 0u; i < 76u; i++) {
		before[i] = 0xEEu;
		(void)autosave_getSceneParameter(&host_scene[3], (uint8_t)i,
		                                 &before[i]);
		payload[AUTOSAVE_SCENE_PARAMETERS_OFFSET + i] = before[i];
	}
	for (i = 0u; i < 91u; i++) {
		if (i < 7u)
			want[i] = (i & 1u) ? 0x81u : 0x01u;
		else
			want[i] = (uint8_t)((i * 5u + 1u) & 0x7Fu);
		payload[AUTOSAVE_SCENE_PARAMETERS_OFFSET + 76u + i] = want[i];
	}
	autosave_applyScenePayload(3u, payload);
	for (i = 0u; i < 91u; i++) {
		v = 0xEEu;
		expect(autosave_getSceneParameter(&host_scene[3],
		                                  (uint8_t)(76u + i), &v) == 1u,
		       "AS-2: generator cell in range", 76u + i, 0u);
		expect(v == want[i], "AS-2: generator cell reads back", 76u + i, v);
	}
	for (i = 0u; i < 76u; i++) {
		v = 0xEEu;
		(void)autosave_getSceneParameter(&host_scene[3], (uint8_t)i, &v);
		expect(v == before[i], "AS-2: earlier cell unchanged", i, v);
	}

	/* AS-3 */
	v = 0xEEu;
	expect(autosave_getSceneParameter(&host_scene[3], 167u, &v) == 0u,
	       "AS-3: index 167 is out of range", 167u, v);

	if (failures) {
		printf("autosave_scene: %d failure(s)\n", failures);
		return 1;
	}
	printf("autosave_scene: AS-1..AS-3 pass\n");
	return 0;
}
