/* S109 P3 investigation (scratch, not a tree change): the Alkaline's level over notes and time. */
#define main alk_harness_main
#include "modules/alkaline.c"
#undef main
#include <math.h>

static void run(const char *name, float drive, uint8_t vca, int accent)
{
	AlkalineVoice v;
	int b, step = 0;
	const int nb = (int)(4.0 * 44108.0 / BLK);
	double pk = 0, ss = 0; int ns = 0, note = -1;

	memset(&v, 0, sizeof(v));
	Alkaline_initVoice(&v);
	v.drive = drive;
	v.vcaDrive = vca;
	printf("== %s (drive %.2f, vcaDrive %u, init cutoff %.2f reso %.2f env %.2f decay %.2f accent %.2f)\n",
	       name, drive, vca, v.cutoff, v.reso, v.envMod, v.decay, v.accent);
	for (b = 0; b < nb; b++) {
		int16_t buf[BLK];
		if ((double)step * ALK_STEP <= (double)b * BLK) {
			if (note >= 0 && note < 32 && (note < 6 || note % 4 == 0))
				printf("  note %2d: peak %6.0f rms %7.1f  makeup %.3f iAbcEnd %.3g\n", note, pk, sqrt(ss / (ns ? ns : 1)), v.makeup, v.iAbcEnd);
			note++; pk = ss = 0; ns = 0;
			Alkaline_triggerVoice(&v, 0u, accent ? 127u : 80u, 63u, ALK_STEP);
			step++;
		}
		block(&v, buf, K_B2R);
		for (int i = 0; i < BLK; i++) { double x = buf[i]; if (fabs(x) > pk) pk = fabs(x); ss += x * x; ns++; }
	}
}

int main(void)
{
	run("default", 0.0f, 0u, 0);
	run("alk_drive 0.5", 0.5f, 0u, 0);
	run("vcaDrive 64", 0.0f, 64u, 0);
	run("accented, drive 0", 0.0f, 0u, 1);
	return 0;
}
