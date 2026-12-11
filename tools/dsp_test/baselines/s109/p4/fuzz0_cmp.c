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
/* oct at unison (P3: dpt 63, rte 63; P4: dpt 63, fuzz 0), mix 100, the three forms, noise in: dump */
int main(void)
{
	const adv_fx_type_t *t = advFx_type(ADV_FX_OCTAVE);
	uint32_t rng = 7u;
	for (int f = 0; f < 3; f++) {
		t->init(unit, (uint8_t)(f == 0), 0u);
		for (int b = 0; b < 200; b++) {
			int16_t l[BLK], r[BLK];
			adv_fx_ctl_t c; memset(&c, 0, sizeof c);
			c.dpt = 63u; c.rate = 63u * (uint8_t)P3; c.mix = 100u; c.form = (uint8_t)(f != 1);
			for (unsigned i = 0; i < BLK; i++) { rng = rng * 1664525u + 1013904223u; l[i] = (int16_t)((int32_t)((rng >> 8) % 60001u) - 30000); rng = rng * 1664525u + 1013904223u; r[i] = (f == 1) ? (int16_t)((int32_t)((rng >> 8) % 60001u) - 30000) : (f == 2 ? l[i] : 0); }
			t->control(unit, &c);
			if (f == 0) t->renderMono(unit, l, r); else t->renderStereo(unit, l, r, BBD_SRC_LR);
			fwrite(l, 2, BLK, stdout); fwrite(r, 2, BLK, stdout);
		}
	}
	return 0;
}
