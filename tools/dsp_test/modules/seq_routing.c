/*
 * seq_routing.c - host laws RO-1 .. RO-5 for the routed step read and the
 * `ato` automation gate (S106 P1, plan §4.5, G3, G22).
 *
 * What:       compiles the extracted firmware helpers (build/gen/
 *             seq_routing_funcs.c: seq_trackRouted(), seq_stepRead(),
 *             seq_trackReadsAutomation(), seq_stepAutomationCount()) over
 *             stand-ins for the GeneratorEngine masks, seq_perTrackPattern[]
 *             and the Pattern / generator readers, and checks:
 *               RO-1  an `off` track returns the Pattern trigger and specials
 *                     and never calls gen_readStep();
 *               RO-2  an active, non-pass track calls gen_readStep() exactly
 *                     once with the advanceLive it was given (0 and 1);
 *               RO-3  an active pass-through track reads the Pattern;
 *               RO-4  an active pass-through track with its live bit set
 *                     calls gen_readStep();
 *               RO-5  with gen_atoOffMask bit t set the automation count of a
 *                     step whose Pattern count is 3 is 0 (pass-through
 *                     included); with the bit clear it is 3.
 * Why:        every TIM3 playback read of a step goes through these helpers;
 *             with every generator off they must behave exactly as the former
 *             direct Pattern reads. The Makefile break drops the pass-through
 *             test of seq_trackRouted() and must fail RO-3.
 * Stand-ins:  the four masks, seq_perTrackPattern[7], pat_readStepSpecials(),
 *             pat_isStepActive(), pat_stepAutomationCount() (a Pattern image
 *             whose records carry note 11 = "from Pattern"), and gen_readStep()
 *             (records its arguments, returns note 99 = "from generator").
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test seq_routing.
 * Affiliates: Core/Sequencer/sequencer.c.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ro_pd.h"

#define RO_FROM_PATTERN   11u
#define RO_FROM_GENERATOR 99u

static volatile uint8_t gen_activeMask;
static volatile uint8_t gen_passMask;
static volatile uint8_t gen_liveMask;
static volatile uint8_t gen_atoOffMask;
static uint8_t seq_perTrackPattern[NUM_TRACKS];

static unsigned gen_calls;
static uint8_t gen_lastTrack, gen_lastStep, gen_lastAdvance;

static pat_step_specials_t pat_readStepSpecials(uint8_t scene, uint8_t track,
                                                uint8_t step)
{
	pat_step_specials_t sp;

	(void)scene; (void)track; (void)step;
	memset(&sp, 0, sizeof(sp));
	sp.note = RO_FROM_PATTERN;
	sp.velocity = 100u;
	sp.fill = 100u;
	return sp;
}

static uint8_t pat_isStepActive(uint8_t track, uint8_t step, uint8_t scene)
{
	(void)track; (void)scene;
	return (uint8_t)((step & 1u) == 0u);      /* even steps are on */
}

static uint8_t pat_stepAutomationCount(uint8_t scene, uint8_t track,
                                       uint8_t step)
{
	(void)scene; (void)track; (void)step;
	return 3u;
}

static uint8_t gen_readStep(uint8_t track, uint8_t step, uint8_t advanceLive,
                            pat_step_specials_t *sp)
{
	gen_calls++;
	gen_lastTrack = track;
	gen_lastStep = step;
	gen_lastAdvance = advanceLive;
	memset(sp, 0, sizeof(*sp));
	sp->note = RO_FROM_GENERATOR;
	return (uint8_t)((step & 1u) != 0u);      /* odd steps are on */
}

#include "seq_routing_funcs.c"

static int failures;

static void expect(int cond, const char *msg, unsigned a, unsigned b)
{
	if (!cond) {
		printf("FAIL: %s (%u, %u)\n", msg, a, b);
		failures++;
	}
}

static void reset(void)
{
	gen_activeMask = gen_passMask = gen_liveMask = gen_atoOffMask = 0u;
	gen_calls = 0u;
}

int main(void)
{
	pat_step_specials_t sp;
	uint8_t on;
	uint8_t adv;

	memset(seq_perTrackPattern, 3, sizeof(seq_perTrackPattern));

	/* RO-1 */
	reset();
	on = seq_stepRead(2u, 4u, 1u, &sp);
	expect(on == 1u && sp.note == RO_FROM_PATTERN,
	       "RO-1: off track reads the Pattern", on, sp.note);
	expect(gen_calls == 0u, "RO-1: off track never calls gen_readStep",
	       gen_calls, 0u);

	/* RO-2 */
	for (adv = 0u; adv < 2u; adv++) {
		reset();
		gen_activeMask = 1u << 2;
		on = seq_stepRead(2u, 5u, adv, &sp);
		expect(gen_calls == 1u, "RO-2: one gen_readStep call", gen_calls, adv);
		expect(gen_lastTrack == 2u && gen_lastStep == 5u &&
		       gen_lastAdvance == adv, "RO-2: arguments passed through",
		       gen_lastAdvance, adv);
		expect(on == 1u && sp.note == RO_FROM_GENERATOR,
		       "RO-2: the generator record is returned", on, sp.note);
	}

	/* RO-3 */
	reset();
	gen_activeMask = 1u << 2;
	gen_passMask = 1u << 2;
	on = seq_stepRead(2u, 4u, 1u, &sp);
	expect(on == 1u && sp.note == RO_FROM_PATTERN && gen_calls == 0u,
	       "RO-3: pass-through reads the Pattern", gen_calls, sp.note);

	/* RO-4 */
	reset();
	gen_activeMask = 1u << 2;
	gen_passMask = 1u << 2;
	gen_liveMask = 1u << 2;
	(void)seq_stepRead(2u, 4u, 1u, &sp);
	expect(gen_calls == 1u && sp.note == RO_FROM_GENERATOR,
	       "RO-4: a live hold on pass-through is routed", gen_calls, sp.note);

	/* RO-5 */
	reset();
	gen_activeMask = 1u << 3;
	gen_passMask = 1u << 3;
	gen_atoOffMask = 1u << 3;
	expect(seq_stepAutomationCount(3u, 7u) == 0u,
	       "RO-5: ato off reads no automation", seq_stepAutomationCount(3u, 7u),
	       0u);
	gen_atoOffMask = 0u;
	expect(seq_stepAutomationCount(3u, 7u) == 3u,
	       "RO-5: ato on reads the Pattern count",
	       seq_stepAutomationCount(3u, 7u), 3u);

	if (failures) {
		printf("seq_routing: %d failure(s)\n", failures);
		return 1;
	}
	printf("seq_routing: RO-1..RO-5 pass\n");
	return 0;
}
