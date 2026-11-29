/*
 * scene_targets.c - host laws ST-1 .. ST-4 for the Scene target table after
 * S106 P1 (shuffle rows out, 28 generator lanes in).
 *
 * What:       compiles the extracted firmware table and lookup
 *             (build/gen/st_funcs.c: SCENE_MOD_TARGET_BASE/_ID/_COUNT,
 *             scene_mod_targets[], sceneModTarget_genLaneId()) over the
 *             extracted descriptor types (st_types.h) and InstrumentManager
 *             constants (st_im.h), and checks:
 *               ST-1  63 rows; for every track t and lane l,
 *                     sceneModTarget_genLaneId(t, l) == 419 + 4t + l, and row
 *                     35 + 4t + l is a GEN_LANE row of voice_slot t, param l,
 *                     range 0..127, use flags exactly USE_AUTOMATION;
 *               ST-2  no row has the TRACK_SHUFFLE kind;
 *               ST-3  an invalid track (7) or lane (4) resolves to
 *                     INSTRUMENT_PARAM_INVALID;
 *               ST-4  every row i has id 384 + i (no earlier ID moved), and
 *                     rows 0..34 keep param 0.
 * Why:        stored Pattern automation and MIDI Learn rows address these
 *             IDs; a reordered or mis-tagged lane row would silently drive
 *             the wrong track's generator. The Makefile break swaps lane 1 of
 *             track 1 for lane 2 and must fail ST-1.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test scene_targets.
 * Affiliates: Core/Bank/Scene/SceneModTargets.c/.h.
 */
#include <stdint.h>
#include <stdio.h>
#include "st_im.h"
typedef uint16_t scene_mod_target_id_t;   /* SceneModTargets.h:7, not extractable */
#include "st_types.h"
#include "st_funcs.c"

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

	/* ST-1 */
	expect(SCENE_MOD_TARGET_COUNT == 63u, "ST-1: 63 rows",
	       (unsigned)SCENE_MOD_TARGET_COUNT, 63u);
	for (t = 0u; t < 7u; t++) {
		for (l = 0u; l < 4u; l++) {
			const unsigned row = 35u + 4u * t + l;
			const scene_mod_target_descriptor_t *d;

			expect(sceneModTarget_genLaneId((uint8_t)t, (uint8_t)l) ==
			       419u + 4u * t + l,
			       "ST-1: genLaneId(t, l) == 419 + 4t + l", t, l);
			if (row >= SCENE_MOD_TARGET_COUNT) {
				expect(0, "ST-1: lane row present", t, l);
				continue;
			}
			d = &scene_mod_targets[row];
			expect(d->kind == SCENE_MOD_TARGET_KIND_GEN_LANE,
			       "ST-1: row kind GEN_LANE", row, (unsigned)d->kind);
			expect(d->voice_slot == t, "ST-1: row voice_slot", row,
			       d->voice_slot);
			expect(d->param == l, "ST-1: row param", row, d->param);
			expect(d->min_value == 0u && d->max_value == 127u,
			       "ST-1: row range 0..127", d->min_value, d->max_value);
			expect(d->use_flags == SCENE_MOD_TARGET_USE_AUTOMATION,
			       "ST-1: row use flags exactly AUTOMATION", row,
			       d->use_flags);
		}
	}

	/* ST-2 */
	for (i = 0u; i < SCENE_MOD_TARGET_COUNT; i++)
		expect(scene_mod_targets[i].kind !=
		       SCENE_MOD_TARGET_KIND_TRACK_SHUFFLE,
		       "ST-2: no shuffle row", i, 0u);

	/* ST-3 */
	expect(sceneModTarget_genLaneId(7u, 0u) == INSTRUMENT_PARAM_INVALID,
	       "ST-3: track 7 is invalid", 7u, 0u);
	expect(sceneModTarget_genLaneId(0u, 4u) == INSTRUMENT_PARAM_INVALID,
	       "ST-3: lane 4 is invalid", 0u, 4u);

	/* ST-4 */
	for (i = 0u; i < SCENE_MOD_TARGET_COUNT; i++) {
		expect(scene_mod_targets[i].id == 384u + i, "ST-4: id == 384 + i",
		       i, scene_mod_targets[i].id);
		if (i < 35u)
			expect(scene_mod_targets[i].param == 0u,
			       "ST-4: base rows keep param 0", i,
			       scene_mod_targets[i].param);
	}

	if (failures) {
		printf("scene_targets: %d failure(s)\n", failures);
		return 1;
	}
	printf("scene_targets: ST-1..ST-4 pass\n");
	return 0;
}
