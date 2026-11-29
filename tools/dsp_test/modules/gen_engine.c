/*
 * gen_engine.c - host laws for GeneratorEngine (S106 P1).
 *
 * What:       compiles GeneratorEngine.h/.c from their own text
 *             (build/gen/GeneratorEngine.host.h/.c, extract.py --body) over
 *             the stand-ins of gen_host.h, and checks (part 1, step 4):
 *               GE-1  off everywhere: after gen_init() and seven
 *                     gen_service() passes every mask is 0 and gen_readStep()
 *                     returns 0 with the default specials
 *                     (63/100/0/0/0/0/100);
 *               GE-4  packing: a two-part field { {1,4,3}, {0,6,1} } (the
 *                     `in3` shape) set to every value 0..13 into lanes of 0x7F
 *                     reads back, changes only bits 4..6 of lane 1 and bit 6
 *                     of lane 0, returns the lane mask 0x03, and clamps 15 to
 *                     13;
 *               GE-5  Morph: an ordered field 2 -> 10 gives 2 / 6 / 10 at
 *                     amounts 0 / 128 / 255; a ZERO_OFF field 0 -> 5 gives 0
 *                     at 127 and 5 at 128; an unordered field switches at 128;
 *               GE-8  overrides: gen_setStepOverride(2, 1, 0x55) requests
 *                     track 2 and the effective lane 1 is 0x55;
 *                     gen_clearAllStepOverrides() requests it again and lane 1
 *                     returns to its Normal value.
 * Why:        the engine decides what every generator track plays; the field
 *             packing is the single rule the menu, automation and the arp
 *             share. The Makefile break drops a split field's second part and
 *             must fail GE-4.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test gen_engine.
 * Affiliates: gen_host.h, Core/Bank/Scene/Pattern/GeneratorEngine.c/.h.
 */
#include "gen_pd.h"
#include "gen_cfg.h"
#include "gen_cc.h"
#include "gen_host.h"
#include "GeneratorEngine.host.h"

/*
 * Stand-ins that need the engine header's constants (gen_host.h is included
 * before it): the SceneData type getter's clamp to GEN_TYPE_COUNT, and the
 * type setter, which notifies the engine as the firmware setter does.
 */
static uint8_t scene_getGenType(uint8_t s, uint8_t t)
{
	const uint8_t type = (uint8_t)(scene_getGenTypeRaw(s, t) & GEN_TYPE_MASK);

	return (type < GEN_TYPE_COUNT) ? type : (uint8_t)GEN_TYPE_OFF;
}

void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track);

static void scene_setGenType(uint8_t s, uint8_t t, uint8_t type)
{
	if (s >= GEN_HOST_SCENES || t >= 7u)
		return;
	host_type[s][t] = (uint8_t)((host_type[s][t] & GEN_ATO_BIT) |
	                            (type & GEN_TYPE_MASK));
	gen_sceneSettingChanged(s, t);
}

#include "GeneratorEngine.host.c"

static int failures;

static void expect(int cond, const char *msg, unsigned a, unsigned b)
{
	if (!cond) {
		printf("FAIL: %s (%u, %u)\n", msg, a, b);
		failures++;
	}
}

static void ge1_offEverywhere(void)
{
	pat_step_specials_t sp;
	uint8_t i;
	uint8_t trig;

	memset(host_type, 0, sizeof(host_type));
	host_resetPatterns();
	gen_init();
	for (i = 0u; i < 7u; i++)
		gen_service();
	expect(gen_activeMask == 0u, "GE-1: activeMask 0", gen_activeMask, 0u);
	expect(gen_readyMask == 0u, "GE-1: readyMask 0", gen_readyMask, 0u);
	expect(gen_passMask == 0u, "GE-1: passMask 0", gen_passMask, 0u);
	expect(gen_atoOffMask == 0u, "GE-1: atoOffMask 0", gen_atoOffMask, 0u);
	for (i = 0u; i < 7u; i++) {
		memset(&sp, 0xA5, sizeof(sp));
		trig = gen_readStep(i, 0u, 1u, &sp);
		expect(trig == 0u, "GE-1: readStep trigger 0", i, trig);
		expect(sp.note == 63u && sp.velocity == 100u && sp.condition == 0u &&
		       sp.roll == 0u && sp.timing == 0u && sp.rhythm == 0u &&
		       sp.fill == 100u, "GE-1: readStep default specials", i,
		       sp.note);
	}
}

static void ge4_packing(void)
{
	static const gen_field_desc_t in3 = {
		"in3", "Interval", 14u, 0u, 0u, 0, 0, 2u,
		{ { 1u, 4u, 3u }, { 0u, 6u, 1u } }
	};
	uint8_t v;

	for (v = 0u; v < 14u; v++) {
		uint8_t lane[GEN_LANES] = { 0x7Fu, 0x7Fu, 0x7Fu, 0x7Fu };
		uint8_t touched = gen_fieldSet(&in3, v, lane);

		expect(gen_fieldGet(&in3, lane) == v, "GE-4: value reads back", v,
		       gen_fieldGet(&in3, lane));
		expect((lane[0] & (uint8_t)~0x40u) == (0x7Fu & (uint8_t)~0x40u),
		       "GE-4: lane 0 only bit 6 changes", v, lane[0]);
		expect((lane[1] & (uint8_t)~0x70u) == (0x7Fu & (uint8_t)~0x70u),
		       "GE-4: lane 1 only bits 4..6 change", v, lane[1]);
		expect(lane[2] == 0x7Fu && lane[3] == 0x7Fu,
		       "GE-4: lanes 2 and 3 untouched", lane[2], lane[3]);
		expect(touched == 0x03u, "GE-4: touched mask 0x03", v, touched);
	}
	{
		uint8_t lane[GEN_LANES] = { 0u, 0u, 0u, 0u };

		(void)gen_fieldSet(&in3, 15u, lane);
		expect(gen_fieldGet(&in3, lane) == 13u, "GE-4: 15 clamps to 13",
		       gen_fieldGet(&in3, lane), 13u);
	}
}

static void ge5_morph(void)
{
	static const gen_field_desc_t fields[3] = {
		/* ordered 0..15 in lane 0 bits 0..3 */
		{ "ord", "Ordered ", 16u, 0u, GEN_FIELD_ORDERED, 0, 0, 1u,
		  { { 0u, 0u, 4u }, { 0u, 0u, 0u } } },
		/* ordered, index 0 = off, in lane 1 bits 0..3 */
		{ "zof", "ZeroOff ", 14u, 0u, GEN_FIELD_ORDERED | GEN_FIELD_ZERO_OFF,
		  0, 0, 1u, { { 1u, 0u, 4u }, { 0u, 0u, 0u } } },
		/* unordered 0..3 in lane 2 bits 0..1 */
		{ "uno", "Unorderd", 4u, 0u, 0u, 0, 0, 1u,
		  { { 2u, 0u, 2u }, { 0u, 0u, 0u } } },
	};
	static const gen_type_desc_t d = {
		"tst", "Test    ", 3u, fields, 0u, 0, { 0u, 0u, 0u, 0u }, 0u, 0u,
		0, 0, 0
	};
	uint8_t n[GEN_LANES] = { 0u, 0u, 0u, 0u };
	uint8_t m[GEN_LANES] = { 0u, 0u, 0u, 0u };
	uint8_t out[GEN_LANES];

	(void)gen_fieldSet(&fields[0], 2u, n);
	(void)gen_fieldSet(&fields[0], 10u, m);
	(void)gen_fieldSet(&fields[1], 0u, n);
	(void)gen_fieldSet(&fields[1], 5u, m);
	(void)gen_fieldSet(&fields[2], 1u, n);
	(void)gen_fieldSet(&fields[2], 3u, m);

	gen_morphLanes(&d, n, m, 0u, out);
	expect(gen_fieldGet(&fields[0], out) == 2u, "GE-5: ordered at 0 is 2",
	       gen_fieldGet(&fields[0], out), 2u);
	gen_morphLanes(&d, n, m, 128u, out);
	expect(gen_fieldGet(&fields[0], out) == 6u, "GE-5: ordered at 128 is 6",
	       gen_fieldGet(&fields[0], out), 6u);
	gen_morphLanes(&d, n, m, 255u, out);
	expect(gen_fieldGet(&fields[0], out) == 10u, "GE-5: ordered at 255 is 10",
	       gen_fieldGet(&fields[0], out), 10u);

	gen_morphLanes(&d, n, m, 127u, out);
	expect(gen_fieldGet(&fields[1], out) == 0u, "GE-5: zero-off at 127 is 0",
	       gen_fieldGet(&fields[1], out), 0u);
	expect(gen_fieldGet(&fields[2], out) == 1u,
	       "GE-5: unordered at 127 keeps Normal",
	       gen_fieldGet(&fields[2], out), 1u);
	gen_morphLanes(&d, n, m, 128u, out);
	expect(gen_fieldGet(&fields[1], out) == 5u, "GE-5: zero-off at 128 is 5",
	       gen_fieldGet(&fields[1], out), 5u);
	expect(gen_fieldGet(&fields[2], out) == 3u,
	       "GE-5: unordered at 128 switches",
	       gen_fieldGet(&fields[2], out), 3u);
}

static void ge8_overrides(void)
{
	const uint8_t s = 4u;
	uint8_t out[GEN_LANES];

	memset(host_type, 0, sizeof(host_type));
	gen_init();
	gen_requestMask = 0u;
	host_played[2] = s;
	host_lane[s][2][0] = 0x11u;
	host_lane[s][2][1] = 0x22u;
	host_lane[s][2][2] = 0x33u;
	host_lane[s][2][3] = 0x44u;

	gen_setStepOverride(2u, 1u, 0x55u);
	expect(((gen_requestMask >> 2) & 1u) == 1u,
	       "GE-8: an override requests its track", gen_requestMask, 0u);
	gen_effectiveLanes(2u, s, out);
	expect(out[1] == 0x55u, "GE-8: the overridden lane is effective",
	       out[1], 0x55u);
	expect(out[0] == 0x11u && out[2] == 0x33u && out[3] == 0x44u,
	       "GE-8: the other lanes stay Normal", out[0], out[2]);

	gen_requestMask = 0u;
	gen_clearAllStepOverrides();
	expect(((gen_requestMask >> 2) & 1u) == 1u,
	       "GE-8: clearing requests the track again", gen_requestMask, 0u);
	gen_effectiveLanes(2u, s, out);
	expect(out[1] == 0x22u, "GE-8: lane 1 returns to Normal", out[1], 0x22u);
}

int main(void)
{
	ge1_offEverywhere();
	ge4_packing();
	ge5_morph();
	ge8_overrides();

	if (failures) {
		printf("gen_engine: %d failure(s)\n", failures);
		return 1;
	}
	printf("gen_engine: GE-1, GE-4, GE-5, GE-8 pass\n");
	return 0;
}
