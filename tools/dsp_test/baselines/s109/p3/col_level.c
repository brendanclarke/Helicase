/* S109 P3 (record, not a tree change): the Colloid's nominal peak at its init
 * settings, both routes, for the fold types' input gain (AdvFx.c
 * ADV_FOLD_IN_COL). Built on modules/colloid.c's harness (the landed sources):
 *   cc <the colloid target's flags> baselines/s109/p3/col_level.c <its sources>
 * Peaks of L and R over notes 63 (and 51 / 75), velocity 100 and 127. */
#define main col_harness_main
#include "modules/colloid.c"
#undef main

static void run(const char *name, uint8_t route, uint8_t note, uint8_t vel)
{
	double pk = 0.0, ss = 0.0;
	unsigned ns = 0u;

	voice_init();
	V.route = route;
	for (unsigned n = 0u; n < 8u; n++) {
		Colloid_triggerVoice(&V, 0u, vel, note, 5514u, COL_TRIG_FIRST);
		for (unsigned b = 0u; b < 5514u / BLK + 200u; b++) {
			block();
			for (unsigned i = 0u; i < BLK; i++) {
				const double l = L[i], r = V.right[i];

				pk = fmax(pk, fmax(fabs(l), fabs(r)));
				ss += l * l + r * r;
				ns += 2u;
			}
		}
	}
	printf("%-26s route %u note %u vel %3u: peak %6.0f (%.3f FS, %6.1f dBFS) rms %7.1f\n",
	       name, route, note, vel, pk, pk / 32768.0, 20.0 * log10(pk / 32768.0), sqrt(ss / ns));
}

int main(void)
{
	run("init, stereo route", COL_RTE_STR, 63u, 100u);
	run("init, stereo route", COL_RTE_STR, 51u, 100u);
	run("init, stereo route", COL_RTE_STR, 75u, 100u);
	run("init, stereo route", COL_RTE_STR, 63u, 127u);
	run("init, mono route (type 0)", 1u, 63u, 100u);
	run("init, mono route (type 0)", 1u, 63u, 127u);
	return 0;
}
