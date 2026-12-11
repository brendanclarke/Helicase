/*
 * AdvFx.h - the Advanced types' insert effect, as a type table (S109 P2).
 *
 * What:       advFxTypes[fx] is the effect type fx (ADV_FX_*,
 *             InstrumentManager.h) as data: whether it claims a voice unit,
 *             and its functions:
 *               init(unit, mono, dpt)         clear the unit, seed the state
 *                                             (foreground: the fx writer);
 *               control(unit, ctl)            the block's control (render
 *                                             context: the slot's async);
 *               renderMono(unit, left, right) the Alkaline: mono in (left),
 *                                             stereo out (left, right);
 *               renderStereo(unit, l, r, src) the Colloid: in place on its
 *                                             two blocks (src BBD_SRC_LR /
 *                                             _MID: the chorus reads it; S109
 *                                             P3: the other types follow the
 *                                             form their control recorded,
 *                                             adv_fx_ctl_t.form);
 *               tailDone(unit)                1 once the host has been quiet
 *                                             long enough for the wet to end;
 *             and the menu's view of the three common rows (dpt, rte, mix):
 *               label3[row] / label8[row]     the cell's short and long names
 *                                             (NULL: the descriptor's own);
 *               valueText3(row, value, out)   the value text (0: the
 *                                             dtype's own text).
 *             Row 0 (off) claims nothing and has no functions; callers
 *             reach the functions only while a unit is bound.
 * S109 P3:    the list is off chr phs cmb oct and the Drum's eight fold types
 *             (Tri TrD Sin SnD Asn Chb TrI Fd2); fld is gone. Every row's
 *             third cell is a mix (0 dry, 127 wet).
 * Why:        S109 P2 adds four effects beside the chorus. One row per type
 *             replaces a switch in the writer, the unit claim, both
 *             engines' control and render, the quiet test, the labels and
 *             the value text ("a type is data", the Pattern generators'
 *             rule, S106).
 * Unit:       FXBUF_VOICE_UNIT_SAMPLES (2,208) int16 samples. Each type lays
 *             out its rings below ADVFX_STATE_OFS and its state (at most
 *             ADVFX_STATE_BYTES, asserted per type in AdvFx.c) at it, as the
 *             chorus does (BBD_STATE_OFS).
 * Accessors:  InstrumentManager.c (the fx writer, the unit claim, the
 *             clx / alx async and sync cases, the quiet test); menu.c
 *             (labels, value text).
 * Affiliates: BbdChorus.h (row 1); AdvFxTables.h; tools/dsp_test
 *             modules/advfx.c and advfx_cpu.py.
 */
#ifndef ADV_FX_H_
#define ADV_FX_H_

#include <stdint.h>
#include "config.h"
#include "FxBuffer.h"

#define ADVFX_STATE_OFS     2064u
#define ADVFX_STATE_BYTES   ((FXBUF_VOICE_UNIT_SAMPLES - ADVFX_STATE_OFS) * 2u)
/* The table's rows: every type id. ADV_FX_COUNT (the selectable list,
 * InstrumentManager.h) equals it (asserted in AdvFx.c). */
#define ADVFX_TYPE_COUNT    13u
/* The three common rows, in the menu's order (fx dpt rte mix). */
#define ADVFX_ROW_DPT       0u
#define ADVFX_ROW_RTE       1u
#define ADVFX_ROW_MIX       2u
#define ADVFX_ROWS          3u

/*
 * One block's control inputs (S109 P2).
 * What:       the three rows' bytes (dpt, rate, mix); quiet (1 while the
 *             host voice is quiet: Colloid_isQuiet() / Alkaline_isQuiet());
 *             drive (the Alkaline's post-filter drive byte, vcaDrive: the
 *             chorus's BBD drive; 0 on the Colloid); hz, note and midiFreq
 *             (the comb's pitch): hz the host's sounding pitch in Hz when it
 *             keeps one (the Alkaline's osc.freq: slide and Tuning in), else
 *             0 and the comb takes the note formula from note (the last
 *             trigger note) and midiFreq (the osc.midiFreq word, coarse in the
 *             high byte, fine in the low; the Colloid, whose slew is per
 *             oscillator).
 *             S109 P3: form (1: the one-channel form this block: always on
 *             the Alkaline; on the Colloid in a mono route, where its two
 *             outputs are the same signal; 0: the Colloid's stereo form);
 *             slew (the Colloid's slw byte: the shifter's glide; unused on the
 *             Alkaline, which glides at its slide's rate); trig (1 when the
 *             host started a note since the last block: the decaying folds'
 *             restart).
 * Why:        one 16-byte record in place of the chorus's eight arguments, so
 *             every type's control has one signature on both engines; the
 *             note formula only runs where a type needs the pitch.
 */
typedef struct {
	float    hz;
	uint8_t  dpt, rate, mix, quiet, drive, note;
	uint16_t midiFreq;
	uint8_t  form, slew, trig;
} adv_fx_ctl_t;

typedef struct {
	uint8_t units;
	void (*init)(int16_t *unit, uint8_t mono, uint8_t dpt);
	void (*control)(int16_t *unit, const adv_fx_ctl_t *c);
	void (*renderMono)(int16_t *unit, int16_t *left, int16_t *right);
	void (*renderStereo)(int16_t *unit, int16_t *left, int16_t *right, uint8_t src);
	uint8_t (*tailDone)(const int16_t *unit);
	const char *label3[ADVFX_ROWS];
	const char *label8[ADVFX_ROWS];
	uint8_t (*valueText3)(uint8_t row, uint8_t value, char out[3]);
} adv_fx_type_t;

extern const adv_fx_type_t advFxTypes[ADVFX_TYPE_COUNT];

/* The row of fx. The writer stores fx < ADVFX_TYPE_COUNT; a larger byte
 * reads as off (defensive). Inline: it is on the render path. */
static inline const adv_fx_type_t *advFx_type(uint8_t fx)
{
	return &advFxTypes[(fx < ADVFX_TYPE_COUNT) ? fx : 0u];
}

#endif /* ADV_FX_H_ */
