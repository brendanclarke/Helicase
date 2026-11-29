/*
 * seq_scenemask.c - host laws SM-1 .. SM-4 for the 64-bit Scene automation
 * restore bitmap (S106 P1, plan F1).
 *
 * What:       compiles the extracted firmware functions (build/gen/
 *             seq_scenemask_funcs.c: seq_clearSceneAutomationBit(),
 *             seq_markSceneAutomationBit()) over this file's copy of the one
 *             static they touch, and checks:
 *               SM-1  from 0, mark 41 then 62: the mask is exactly
 *                     (1 << 41) | (1 << 62);
 *               SM-2  then clear 41: the mask is exactly 1 << 62;
 *               SM-3  mark 64 and clear 64 leave the mask unchanged;
 *               SM-4  marking each index 0..63 in turn sets all 64 bits.
 * Why:        the Scene target table reaches index 62 (the generator lanes);
 *             the former 32-bit shift lost every index from 32 (on the
 *             target the register LSL gave 0). The index is read through a
 *             volatile so the shift happens at run time, as in the firmware.
 *             The Makefile break build restores the 32-bit shift and must
 *             fail SM-1 (the shift count wraps to 5 bits on the host).
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test seq_scenemask.
 * Affiliates: Core/Sequencer/sequencer.c (seq_scene_automation_dirty and
 *             the extracted helpers).
 */
#include <stdint.h>
#include <stdio.h>

static uint64_t seq_scene_automation_dirty;    /* the sequencer.c static */
#include "seq_scenemask_funcs.c"

static int failures;

static void expect(int cond, const char *msg)
{
	if (!cond) {
		printf("FAIL: %s (mask 0x%016llx)\n", msg,
		       (unsigned long long)seq_scene_automation_dirty);
		failures++;
	}
}

/* The index is loaded at run time so the compiler cannot fold the shift. */
static volatile uint8_t idx;

static void mark(uint8_t i)
{
	idx = i;
	seq_markSceneAutomationBit(idx);
}

static void clear(uint8_t i)
{
	idx = i;
	seq_clearSceneAutomationBit(idx);
}

int main(void)
{
	uint64_t before;
	unsigned i;

	/* SM-1 */
	seq_scene_automation_dirty = 0u;
	mark(41u);
	mark(62u);
	expect(seq_scene_automation_dirty == ((1ull << 41) | (1ull << 62)),
	       "SM-1: mark 41 and 62 set exactly bits 41 and 62");

	/* SM-2 */
	clear(41u);
	expect(seq_scene_automation_dirty == (1ull << 62),
	       "SM-2: clear 41 leaves exactly bit 62");

	/* SM-3 */
	before = seq_scene_automation_dirty;
	mark(64u);
	expect(seq_scene_automation_dirty == before, "SM-3: mark 64 is refused");
	clear(64u);
	expect(seq_scene_automation_dirty == before, "SM-3: clear 64 is refused");

	/* SM-4 */
	seq_scene_automation_dirty = 0u;
	for (i = 0u; i < 64u; i++)
		mark((uint8_t)i);
	expect(__builtin_popcountll(seq_scene_automation_dirty) == 64,
	       "SM-4: marking 0..63 sets all 64 bits");

	if (failures) {
		printf("seq_scenemask: %d failure(s)\n", failures);
		return 1;
	}
	printf("seq_scenemask: SM-1..SM-4 pass\n");
	return 0;
}
