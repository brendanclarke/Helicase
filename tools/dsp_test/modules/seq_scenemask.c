/*
 * seq_scenemask.c - host laws SM-1 .. SM-6 for the 64-bit Scene automation
 * restore bitmap (S106 P7, F1).
 *
 * What:       compiles the extracted firmware functions (build/gen/
 *             seq_scenemask_funcs.c: seq_sceneAutoUpdate(),
 *             seq_sceneAutoRead(), seq_markSceneAutomationBit(),
 *             seq_clearSceneAutomationBit()) over this file's copy of the
 *             one static they touch, and checks:
 *               SM-1  from 0, mark 41 then 62: the mask is exactly
 *                     (1 << 41) | (1 << 62);
 *               SM-2  then clear 41: the mask is exactly 1 << 62;
 *               SM-3  mark 64 and clear 64 leave the mask unchanged;
 *               SM-4  marking each index 0..63 in turn sets all 64 bits;
 *               SM-5  the R12 clear of bit 45 clears it (the former 32 guard
 *                     skipped every index from 32);
 *               SM-6  a write leaves PRIMASK as it found it (0 and 1).
 * Why:        the Scene target table now fills indices 0..63 (the generator
 *             lanes); a 32-bit shift lost every index from 32 on the target.
 *             The index is read through a volatile so the shift happens at
 *             run time, as in the firmware. The break builds restore the 32
 *             guard (SM-5 fails) and the 32-bit shift (SM-1 fails).
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test seq_scenemask.
 * Affiliates: Core/Sequencer/sequencer.c (seq_scene_automation_dirty and
 *             the extracted helpers).
 */
#include <stdint.h>
#include <stdio.h>

static uint64_t seq_scene_automation_dirty;    /* the sequencer.c static */

/* CMSIS PRIMASK stand-ins (the extracted helpers use them). */
static uint32_t host_primask;
static uint32_t __get_PRIMASK(void) { return host_primask; }
static void __disable_irq(void) { host_primask = 1u; }
static void __set_PRIMASK(uint32_t p) { host_primask = p; }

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
/* A volatile seed so the PRIMASK values are not foldable constants. */
static volatile uint32_t pseed;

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
	expect(seq_sceneAutoRead() == ~0ull,
	       "SM-4: the snapshot reads every set bit");

	/* SM-5: the R12 menu-edit clear of a bit above the old 32 guard. */
	seq_scene_automation_dirty = 0u;
	mark(45u);
	clear(45u);
	expect(seq_scene_automation_dirty == 0u,
	       "SM-5: the R12 clear of bit 45 clears it");

	/* SM-6: the guarded write restores PRIMASK as it found it. */
	host_primask = pseed & 0u;              /* volatile read -> 0 */
	mark(3u);
	expect(host_primask == 0u, "SM-6: PRIMASK restored from 0");
	host_primask = (pseed & 0u) + 1u;       /* volatile read -> 1 */
	mark(4u);
	expect(host_primask == 1u, "SM-6: PRIMASK restored from 1");

	if (failures) {
		printf("seq_scenemask: %d failure(s)\n", failures);
		return 1;
	}
	printf("seq_scenemask: SM-1..SM-6 pass\n");
	return 0;
}
