/*
 * fader.c - host law for the mixer's fader / send gains (S109 P3).
 *
 * What:       builds the real mixer_faderGains() (extract.py --func, mixer.c)
 *             against stubs for its inputs (the slider, the voice volume, the
 *             send byte, the fader mode, the mirrored slider law, the gate),
 *             and checks:
 *               FD-PRE   under PRE: dry = volume x fader, send = send x volume
 *                        x fader, for volume, fader, send and the gate each at
 *                        0, a middle value and 1 (the gate also 0.37);
 *               FD-KEEP  under POST, FX and XFD: both gains exactly equal a
 *                        reference copy of the function as it was before S109
 *                        P3, and under PRE the dry is unchanged and the send at
 *                        volume 1 is the old send exactly.
 * Why:        S109 P3 (S109_P3_FX_FIXES.md §8): the PRE send follows the
 *             volume; the other modes must not move.
 * Breaks:     the Makefile's fader target removes the PRE factor (send x
 *             fader under PRE again): FD-PRE must fail.
 * Accessors:  make -C tools/dsp_test fader.
 */
#include <stdint.h>
#include <stdio.h>
#include <math.h>

#define MIXER_FADER_PRE   0u
#define MIXER_FADER_POST  1u
#define MIXER_FADER_FX    2u
#define MIXER_FADER_XFD   3u
#define MIXER_FADER_SMOOTH_ALPHA 0.15f

/* the function's inputs, set by each case */
static float slider_vol[6];
static float mixer_fader_smooth[6];
static float t_volume, t_gate;
static uint8_t t_send, t_mode;

static float instrumentManager_runtimeVolume(uint8_t slot) { (void)slot; return t_volume; }
static uint8_t preset_getEffectiveFxSendAmount(uint8_t scene, uint8_t slot) { (void)scene; (void)slot; return t_send; }
static uint8_t scene_getVoiceFaderSetting(uint8_t scene, uint8_t slot) { (void)scene; (void)slot; return t_mode; }
static float instrumentManager_gateGain(uint8_t slot) { (void)slot; return t_gate; }
/* the mirrored slider law: any fixed function serves (the reference uses the same one) */
static float adc_sliderGainMirrored(float g) { return (1.0f - g) * (1.0f - g); }

#include "fader_gains.host.c"     /* mixer_faderGains() from mixer.c */

/* the function before S109 P3 (the reference for FD-KEEP) */
static void ref_faderGains(uint8_t slot, uint8_t scene_index, float *mix_gain, float *send_gain)
{
	const float fader = mixer_fader_smooth[slot];
	const float volume = instrumentManager_runtimeVolume(slot);
	const float send = (float)preset_getEffectiveFxSendAmount(scene_index, slot) / 127.0f;
	const uint8_t mode = scene_getVoiceFaderSetting(scene_index, slot);

	*mix_gain = volume * fader;
	*send_gain = send * fader;
	if (mode == MIXER_FADER_POST)
		*send_gain = send;
	else if (mode == MIXER_FADER_FX)
		*mix_gain = volume;
	else if (mode == MIXER_FADER_XFD)
		*send_gain = send * adc_sliderGainMirrored(fader);
	*mix_gain *= t_gate;
	*send_gain *= t_gate;
}

static unsigned fails[2];

int main(void)
{
	static const float lv[] = { 0.0f, 0.37f, 1.0f };
	static const uint8_t sv[] = { 0u, 50u, 127u };
	static const float gv[] = { 0.0f, 0.37f, 1.0f };

	for (unsigned mode = 0u; mode < 4u; mode++)
		for (unsigned a = 0u; a < 3u; a++)          /* volume */
			for (unsigned b = 0u; b < 3u; b++)      /* fader (0 and 1 bypass the smoother) */
				for (unsigned c = 0u; c < 3u; c++)  /* send */
					for (unsigned d = 0u; d < 3u; d++) { /* gate */
						float m, s, rm, rs;

						t_volume = lv[a]; t_send = sv[c]; t_gate = gv[d]; t_mode = (uint8_t)mode;
						slider_vol[0] = lv[b];
						mixer_fader_smooth[0] = lv[b];
						mixer_faderGains(0u, 0u, &m, &s);
						ref_faderGains(0u, 0u, &rm, &rs);
						if (mode == MIXER_FADER_PRE) {
							const float want = (float)sv[c] / 127.0f * lv[a] * lv[b] * gv[d];

							if (m != rm)
								fails[1]++, printf("  FD-KEEP FAIL: PRE dry changed (%g, %g)\n", m, rm);
							if (fabsf(s - want) > 1e-6f)
								fails[0]++, printf("  FD-PRE FAIL: send %g, want %g (vol %g fader %g send %u gate %g)\n",
								                   s, want, lv[a], lv[b], sv[c], gv[d]);
							if (lv[a] == 1.0f && s != rs)
								fails[1]++, printf("  FD-KEEP FAIL: PRE send at volume 1 (%g, %g)\n", s, rs);
						} else if (m != rm || s != rs) {
							fails[1]++;
							printf("  FD-KEEP FAIL: mode %u (%g %g) against (%g %g)\n", mode, m, s, rm, rs);
						}
					}
	printf("fader FD-PRE  failures: %u\nfader FD-KEEP failures: %u\n", fails[0], fails[1]);
	return 0;
}
