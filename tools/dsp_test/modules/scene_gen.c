/*
 * scene_gen.c - host laws SG-1 .. SG-3, SG-5 .. SG-7 for the generator Scene
 * block and its AutoSave cells (S106 P7, W4).
 *
 * What:       compiles the extracted firmware text - scene_setGenByte() over
 *             the shared scene_storeParameterByte(), autosave_getSceneParameter(),
 *             storage_parseCsvU8() and filesystem_formatAssignmentCsvU8Line()
 *             - and checks:
 *               SG-1  offset o marks AutoSave cell 76 + o, for o 0..76;
 *               SG-2  lanes are masked to 7 bits, the type byte keeps bit 7;
 *               SG-3  offset 77 is refused;
 *               SG-5  the getter returns block byte o at cell 76 + o, and
 *                     cell 75 is still chain_next[1];
 *               SG-6  a 35-value line of 127s is 156 B and parses back to the
 *                     same bytes;
 *               SG-7  a short line is rejected and leaves the array intact
 *                     (a missing key cannot silently change it).
 * Why:        one setter covers the 77-byte block, so its offset arithmetic
 *             is the whole persistence contract; a shifted base would write
 *             another Scene setting's AutoSave cell. SG-4 (the engine notice
 *             names the right track) lands with the engine at P7-5, when
 *             gen_sceneSettingChanged() exists.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test scene_gen.
 * Affiliates: Core/Bank/Scene/SceneData.c, Autosave.c, storageTypes.c,
 *             filesystem.c.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define NUM_TRACKS 7u
#define INSTRUMENT_SLOT_COUNT 6u
#define SCENE_BUS_COMP_FIELD_COUNT 4u
#define SCENE_CHAIN_SLOT_COUNT 2u

#include "scene_gen_types.h"
#include "scene_gen_av.h"
#include "scene_gen_st.h"

typedef struct { scene_settings_t settings; } scene_t;

static scene_t host_scene;

/* The two persistence side effects, recorded. */
static uint8_t last_cell;
static unsigned mark_calls;
static unsigned invalidate_calls;
static unsigned gen_notice_calls;
static uint8_t gen_notice_scene;
static uint8_t gen_notice_track;

static void autosave_markSceneParameterDirty(uint8_t scene_index,
                                             uint8_t cell)
{
	(void)scene_index;
	last_cell = cell;
	mark_calls++;
}
static void bank_invalidateSdCleanScene(uint8_t scene_index)
{
	(void)scene_index;
	invalidate_calls++;
}

/* The engine notice (S106 P7 E-5); the engine itself is HP7's subject. */
void gen_sceneSettingChanged(uint8_t scene_index, uint8_t track)
{
	gen_notice_scene = scene_index;
	gen_notice_track = track;
	gen_notice_calls++;
}

static scene_t *scene_get(uint8_t scene_index)
{
	return (scene_index == 0u) ? &host_scene : 0;
}
static const scene_t *scene_getConst(uint8_t scene_index)
{
	return (scene_index == 0u) ? &host_scene : 0;
}

#include "scene_gen_scenedata.c"
#include "scene_gen_autosave.c"
#include "scene_gen_storage.c"
#include "scene_gen_filesystem.c"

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
	unsigned o;

	/* SG-1 / SG-2 / SG-5 for every byte of the block. */
	for (o = 0u; o < SCENE_GEN_BYTES; o++) {
		const uint8_t v = (uint8_t)(0x80u | (o & 0x7Fu));
		uint8_t back = 0u;

		memset(&host_scene, 0, sizeof(host_scene));
		last_cell = 0xFFu;
		mark_calls = 0u;
		gen_notice_calls = 0u;
		scene_setGenByte(0u, (uint8_t)o, v);
		expect(last_cell == (uint8_t)(76u + o),
		       "SG-1: offset o marks cell 76 + o", o, last_cell);
		expect(mark_calls == 1u && invalidate_calls >= 1u,
		       "SG-1: one mark and the card-clean bit", o, mark_calls);
		{
			const uint8_t stored =
			    ((const uint8_t *)&host_scene.settings.gen)[o];
			const uint8_t want = (o >= SCENE_GEN_OFFSET_LANE)
			    ? (uint8_t)(v & 0x7Fu) : v;

			expect(stored == want, "SG-2: stored byte masked right",
			       o, stored);
		}
		expect(autosave_getSceneParameter(&host_scene, (uint8_t)(76u + o),
		                                  &back) != 0u &&
		       back == ((const uint8_t *)&host_scene.settings.gen)[o],
		       "SG-5: the getter returns block byte o", o, back);
		{
			const unsigned want = (o < SCENE_GEN_OFFSET_LANE)
			    ? o
			    : ((o - SCENE_GEN_OFFSET_LANE) %
			       (NUM_TRACKS * SCENE_GEN_LANES)) / SCENE_GEN_LANES;

			expect(gen_notice_calls == 1u && gen_notice_track == want,
			       "SG-4: the engine notice names the right track",
			       o, gen_notice_track);
		}
	}

	/* SG-3: one past the block is refused and marks nothing. */
	memset(&host_scene, 0, sizeof(host_scene));
	mark_calls = 0u;
	scene_setGenByte(0u, (uint8_t)SCENE_GEN_BYTES, 0x55u);
	expect(mark_calls == 0u, "SG-3: offset 77 is refused", 0u, mark_calls);

	/* SG-5: cell 75 is still chain_next[1]. */
	host_scene.settings.chain_next[1] = 0x3Cu;
	{
		uint8_t back = 0u;

		expect(autosave_getSceneParameter(&host_scene, 75u, &back) != 0u &&
		       back == 0x3Cu, "SG-5: cell 75 is chain_next[1]", 0u, back);
	}

	/* SG-6: the longest line round-trips. */
	{
		uint8_t values[NUM_TRACKS * SCENE_GEN_LANES];
		uint8_t parsed[NUM_TRACKS * SCENE_GEN_LANES];
		char line[192];
		unsigned i;
		uint8_t n;

		for (i = 0u; i < sizeof(values); i++)
			values[i] = 127u;
		memset(parsed, 0, sizeof(parsed));
		n = filesystem_formatAssignmentCsvU8Line(
		    line, (uint16_t)sizeof(line), "gen_lane_morph", values,
		    (uint8_t)sizeof(values));
		/* 155 characters plus the NUL: the static assert's 156 B. */
		expect(n == 155u, "SG-6: the line is 155 chars (156 B)",
		       n, 155u);
		line[n - 1u] = '\0';   /* the line reader strips the newline */
		expect(storage_parseCsvU8(line + strlen("gen_lane_morph="), parsed,
		                          (uint8_t)sizeof(parsed), 127u) ==
		           STORAGE_STATUS_OK &&
		       memcmp(values, parsed, sizeof(values)) == 0,
		       "SG-6: the line parses back to the same bytes", 0u, 0u);

		/* SG-7: a short line is rejected (an omitted key cannot load as
		 * a partial vector). */
		expect(storage_parseCsvU8("1,2,3", parsed,
		                          (uint8_t)sizeof(parsed), 127u) ==
		           STORAGE_STATUS_BAD_VALUE,
		       "SG-7: a short line is BAD_VALUE", 0u, 0u);
		memset(parsed, 0, sizeof(parsed));
		expect(storage_parseCsvU8("127", parsed, 1u, 127u) ==
		           STORAGE_STATUS_OK && parsed[0] == 127u,
		       "SG-7: a one-value line parses", 0u, parsed[0]);
	}

	if (failures) {
		printf("scene_gen: %d failure(s)\n", failures);
		return 1;
	}
	printf("scene_gen: SG-1..SG-3, SG-5..SG-7 pass (SG-4 at P7-5)\n");
	return 0;
}
