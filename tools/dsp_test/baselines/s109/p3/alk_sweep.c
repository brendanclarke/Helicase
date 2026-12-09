#define main alk_harness_main
#include "modules/alkaline.c"
#undef main
#include <math.h>
/* steady RMS of notes 8..23 (non-accent C2, 16ths) at one setting */
static double level(float drive, uint8_t vca, uint8_t wave)
{
	AlkalineVoice v; int b, step = 0; double ss = 0; long n = 0;
	const int nb = (int)(3.0 * 44108.0 / BLK);
	memset(&v, 0, sizeof(v)); Alkaline_initVoice(&v);
	v.drive = drive; v.vcaDrive = vca; v.osc.waveform = wave;
	for (b = 0; b < nb; b++) {
		int16_t buf[BLK];
		if ((double)step * ALK_STEP <= (double)b * BLK) { Alkaline_triggerVoice(&v, 0u, 80u, 63u, ALK_STEP); step++; }
		block(&v, buf, K_B2R);
		if (step > 8) for (int i = 0; i < BLK; i++) { ss += (double)buf[i] * buf[i]; n++; }
	}
	return sqrt(ss / n);
}
int main(void)
{
	const double r0 = level(0.5f, 0, 0);
	printf("reference: alk_drive 0.5, vcaDrive 0, saw: rms %.1f (0 dB)\n", r0);
	for (int w = 0; w < 2; w++) {
		printf("wave %d, alk_drive sweep (vcaDrive 0):\n ", w);
		for (int d = 0; d <= 127; d += 8) { double r = level(d / 127.0f, 0, (uint8_t)w); printf(" %3d:%+5.1f", d, 20*log10(r / r0)); }
		printf("\n wave %d, vcaDrive sweep (alk_drive 0):\n ", w);
		for (int d = 0; d <= 127; d += 8) { double r = level(0.0f, (uint8_t)d, (uint8_t)w); printf(" %3d:%+5.1f", d, 20*log10(r / r0)); }
		printf("\n");
	}
	return 0;
}
