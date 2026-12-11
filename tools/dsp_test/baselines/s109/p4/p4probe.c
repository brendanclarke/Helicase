/* S109 P4 planning probe: the prototype's phaser rate law, the folds' vol 0,
 * the oct interval table and fuzz. Built on the prototype's extracted AdvFx.c. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define FXBUF_VOICE_UNIT_SAMPLES 2208u
#define FXBUF_VOICE_UNIT_BYTES   (FXBUF_VOICE_UNIT_SAMPLES * 2u)
#define REAL_FS  44108.07291666667f
#include "advfx_ids.host.h"
#include "voicefold_ids.host.h"
#include "AlkalineControl.host.h"
#include "MidiPitch.host.h"
#include "AdvFx.host.h"
#include "AdvFxTables.host.h"
#include "BbdChorusTables.host.h"
#include "BbdChorus.host.h"
#include "AdvFxTables.host.c"
#include "BbdChorusTables.host.c"
#include "BbdChorus.host.c"
#include "voiceFoldTables.host.c"
#include "AdvFx.host.c"
#define BLK OUTPUT_DMA_SIZE
static int16_t unit[FXBUF_VOICE_UNIT_SAMPLES];
static uint32_t rng = 1u;
static int16_t noise(int32_t a) { rng = rng * 1664525u + 1013904223u; return (int16_t)((int32_t)((rng >> 8) % (uint32_t)(2 * a + 1)) - a); }
static adv_fx_ctl_t ctl(uint8_t d, uint8_t r, uint8_t m, float hz) { adv_fx_ctl_t c; memset(&c, 0, sizeof c); c.hz = hz; c.dpt = d; c.rate = r; c.mix = m; c.note = (uint8_t)MIDI_DEFAULT_TRIGGER_NOTE; c.midiFreq = (uint16_t)((69u << 8) | 63u); return c; }
enum { F_ALK, F_COL, F_COLM, F_N };
static void run(const adv_fx_type_t *t, int f, adv_fx_ctl_t c, int16_t *l, int16_t *r) { c.form = (uint8_t)(f != F_COL); t->control(unit, &c); if (f == F_ALK) t->renderMono(unit, l, r); else t->renderStereo(unit, l, r, BBD_SRC_LR); }
static double amp(const double *x, uint32_t n, double f) { double re = 0, im = 0, w = 2 * M_PI * f / (double)REAL_FS; for (uint32_t i = 0; i < n; i++) { re += x[i] * cos(w * i); im -= x[i] * sin(w * i); } return 2 * sqrt(re * re + im * im) / n; }

int main(void)
{
	unsigned bad = 0;
	/* 1. phaser rate */
	{
		const adv_fx_type_t *t = advFx_type(ADV_FX_PHASER);
		const AdvPhs *s = ADV_STATE(AdvPhs, unit);
		static const float notes[] = { 27.5f, 41.2f, 55.0f, 82.4f, 110.0f, 220.0f, 440.0f, 880.0f, 1760.0f, 2637.0f, 3520.0f };
		printf("== phs rate (Hz) per note: rte 2, 63, 64, 80, 96, 110, 120, 127; first tuned rte; monotonic\n");
		for (unsigned k = 0; k < sizeof notes / sizeof notes[0]; k++) {
			double hz[128]; int mono = 1, firstTuned = -1;
			for (unsigned r = 0; r < 128; r++) {
				adv_fx_ctl_t c = ctl(100u, (uint8_t)r, 127u, notes[k]); c.form = 1u;
				t->init(unit, 1u, 0u); t->control(unit, &c);
				hz[r] = (double)s->inc * (0.5 * (double)REAL_FS) / 4294967296.0;
				if (r >= 64 && firstTuned < 0) {
					double tun = notes[k] * pow(2.0, ((double)r - 103.0) / 12.0);
					if (fabs(hz[r] / fmin(tun, 0.25 * REAL_FS) - 1.0) < 2e-3) firstTuned = (int)r;
				}
				if (r > 2 && hz[r] < hz[r - 1] * (1.0 - 1e-6)) mono = 0;
			}
			printf("  note %7.1f: %.3g %.3g %.3g %.3g %.3g %.3g %.3g %.4g | tuned from rte %d | top/note %.4f | %s\n", notes[k],
			       hz[2], hz[63], hz[64], hz[80], hz[96], hz[110], hz[120], hz[127], firstTuned, hz[127] / notes[k], mono ? "rising" : "NOT MONOTONIC");
			if (!mono) bad++;
		}
		{ char o[4] = {0}; printf("  rte text: 0 \"%.3s\"", (t->valueText3(1, 0, o), o)); t->valueText3(1, 1, o); printf(", 1 \"%.3s\"", o); t->valueText3(1, 64, o); printf(", 64 \"%.3s\"", o); t->valueText3(1, 127, o); printf(", 127 \"%.3s\"\n", o); }
	}
	/* 2. folds: vol 0 is the input exactly; the wet share below 16 */
	{
		unsigned diffs = 0, runs = 0; static const uint8_t frqs[] = { 0, 40, 64, 100, 127 }, mixes[] = { 1, 64, 127 };
		for (uint8_t kind = 0; kind < VOICE_FOLD_COUNT; kind++)
			for (int f = 0; f < F_N; f++)
				for (unsigned a = 0; a < 5; a++) for (unsigned b = 0; b < 3; b++) {
					const adv_fx_type_t *t = advFx_type((uint8_t)(ADV_FX_FOLD_TRI + kind));
					t->init(unit, (uint8_t)(f == F_ALK), 0u); runs++;
					for (unsigned blk = 0; blk < 8; blk++) {
						int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
						adv_fx_ctl_t c = ctl(0u, frqs[a], mixes[b], 0.0f); c.trig = (uint8_t)(blk == 0);
						for (unsigned i = 0; i < BLK; i++) { l[i] = noise(32767); r[i] = (f == F_COL) ? noise(32767) : (f == F_COLM ? l[i] : 0); }
						memcpy(l0, l, sizeof l); memcpy(r0, r, sizeof r);
						run(t, f, c, l, r);
						for (unsigned i = 0; i < BLK; i++) if (l[i] != l0[i] || r[i] != (f == F_ALK ? l0[i] : r0[i])) diffs++;
					}
				}
		printf("== folds vol 0: %u runs (8 kinds x 3 forms x frq 0/40/64/100/127 x mix 1/64/127, 8 blocks, trig): %u samples differ from the input\n", runs, diffs);
		if (diffs) bad++;
		{
			const adv_fx_type_t *t = advFx_type(ADV_FX_FOLD_TRI); const AdvHdr *h = (const AdvHdr *)(const void *)(unit + ADVFX_STATE_OFS);
			printf("  wet share at mix 127 by vol:");
			for (unsigned v = 0; v <= 20; v += (v < 4 ? 1 : 4)) { t->init(unit, 1u, 0u); for (int b = 0; b < 3; b++) { adv_fx_ctl_t c = ctl((uint8_t)v, 64u, 127u, 0.0f); c.form = 1u; t->control(unit, &c); } printf(" %u:%d", v, h->mEnd); }
			printf("\n");
		}
	}
	/* 3. oct: interval table, head rate, text */
	{
		const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE); const AdvOct *s = ADV_STATE(AdvOct, unit);
		unsigned exact = 0, rateBad = 0; int seen[49] = {0};
		for (unsigned d = 0; d < 128; d++) {
			adv_fx_ctl_t c = ctl((uint8_t)d, 0u, 127u, 0.0f); c.form = 1u;
			t->init(unit, 1u, 0u); t->control(unit, &c);
			{
				const double semi = advOctSemi[d], r = pow(2.0, semi / 12.0);
				const uint32_t wq = ADV_OCT_W << 16; uint32_t p = 0x40000000u; const double d0 = (double)(((uint64_t)p * wq) >> 32) / 65536.0; double d1;
				p += (uint32_t)s->dph; d1 = (double)(((uint64_t)p * wq) >> 32) / 65536.0;
				if (fabs((1.0 - (d1 - d0)) - r) > 1e-3 * fmax(r, 1.0)) rateBad++;
				if (fabs(semi - round(semi)) < 1e-6) { exact++; seen[(int)round(semi) + 24] = 1; }
			}
		}
		{ int all = 1; for (int i = 0; i < 49; i++) all &= seen[i]; printf("== oct: dpt values on an exact semitone %u, all 49 semitones -24..+24 present: %s; head-rate errors over 1e-3: %u\n", exact, all ? "yes" : "NO", rateBad); if (!all || rateBad) bad++; }
		{ char o[4] = {0}; t->valueText3(0, 0, o); printf("  text: int 0 \"%.3s\"", o); t->valueText3(0, 63, o); printf(", 63 \"%.3s\"", o); t->valueText3(0, 127, o); printf(", 127 \"%.3s\"", o); t->valueText3(1, 127, o); printf("; fuz 127 \"%.3s\"; names %s/%s %s/%s\n", o, t->label3[0], t->label8[0], t->label3[1], t->label8[1]); }
	}
	/* 4. fuzz: THD and level of the shifted voice (int 0: a pure delay), mix 127 */
	{
		const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
		static double y[BLK * 400];
		static const struct { int f; double a; const char *what; } lv[] = {
			{ F_ALK, 4700, "alx, 4,700 peak (init, -16.9 dBFS)" }, { F_ALK, 9000, "alx, 9,000 peak (alk_drive 0.5)" }, { F_ALK, 16000, "alx, 16,000 peak" },
			{ F_COL, 12000, "clx, 12,000 peak" }, { F_COL, 23000, "clx, 23,000 peak (init, typical)" }, { F_COL, 32000, "clx, 32,000 peak" } };
		const double f0 = (double)REAL_FS / 100.0;   /* 441.08 Hz: 100 samples a cycle */
		printf("== fuzz: the shifted voice at int 0 (a delay), mix 127, a %.2f Hz sine: THD (h2..h9) and fundamental vs fuzz 0\n", f0);
		for (unsigned k = 0; k < sizeof lv / sizeof lv[0]; k++) {
			double a0 = 0;
			printf("  %-36s", lv[k].what);
			for (unsigned fz = 0; fz <= 127; fz += (fz == 0 ? 32 : (fz == 96 ? 31 : 32))) {
				unsigned n = 0; double ph = 0;
				t->init(unit, (uint8_t)(lv[k].f == F_ALK), 0u);
				for (unsigned b = 0; b < 400; b++) {
					int16_t l[BLK], r[BLK];
					for (unsigned i = 0; i < BLK; i++) { l[i] = (int16_t)lrint(lv[k].a * sin(ph)); r[i] = l[i]; ph += 2 * M_PI / 100.0; }
					run(t, lv[k].f, ctl(63u, (uint8_t)fz, 127u, 0.0f), l, r);
					if (b >= 100) for (unsigned i = 0; i < BLK; i++) y[n++] = l[i];
				}
				n = (n / 100) * 100;
				{
					double h1 = amp(y, n, f0), hh = 0;
					for (int h = 2; h <= 9; h++) { double ah = amp(y, n, f0 * h); hh += ah * ah; }
					if (fz == 0) a0 = h1;
					printf(" | fz %3u: %5.2f%% %+5.2f dB", fz, 100 * sqrt(hh) / h1, 20 * log10(h1 / a0));
				}
			}
			printf("\n");
		}
	}
	/* 5. fuzz 0 and mix 0 */
	{
		const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE); unsigned diffs = 0;
		for (int f = 0; f < F_N; f++) {
			t->init(unit, (uint8_t)(f == F_ALK), 0u);
			for (unsigned b = 0; b < 64; b++) {
				int16_t l[BLK], r[BLK], l0[BLK], r0[BLK];
				for (unsigned i = 0; i < BLK; i++) { l[i] = noise(30000); r[i] = (f == F_COL) ? noise(30000) : (f == F_COLM ? l[i] : 0); }
				memcpy(l0, l, sizeof l); memcpy(r0, r, sizeof r);
				run(t, f, ctl((uint8_t)(rng & 127u), 127u, 0u, 0.0f), l, r);
				for (unsigned i = 0; i < BLK; i++) if (l[i] != l0[i] || r[i] != (f == F_ALK ? l0[i] : r0[i])) diffs++;
			}
		}
		printf("== oct mix 0 with fuzz 127: %u samples differ from the input (the dry untouched)\n", diffs);
		if (diffs) bad++;
	}
	printf("probe: %u checks failed\n", bad);
	return 0;
}
