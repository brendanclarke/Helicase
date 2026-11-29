/*
 * gen_host.h - host stand-ins for the GeneratorEngine laws (S106 P1).
 *
 * What:       the external symbols GeneratorEngine.c (and, from step 8,
 *             GeneratorArp.c) reference, backed by host arrays the laws set:
 *               host_type[17][7]      gen_type bytes (bit 7 = ato)
 *               host_lane/morph/fixed [17][7][4]
 *               host_played[7]        each track's played Scene
 *               host_active           the active Scene
 *               host_len[7]           the effective track lengths
 *               host_amount[17][6]    the resolved per-slot Morph amounts
 *               host_trig[17][7][128] Pattern trigger bits
 *               host_spec[17][7][128] Pattern specials
 *             and the Cortex-M intrinsics the engine uses for its PRIMASK
 *             sections (no-ops on the host).
 * Why:        the engine is compiled from its own text (extract.py --body);
 *             the rules of S106 P1 schedule §0.7 R2 allow stand-ins only for
 *             what the code calls or reads, never for the code under test.
 *             scene_setGenType() calls gen_sceneSettingChanged() as the
 *             firmware setter does (SceneData.c), so the engine sees the same
 *             notifications.
 * Inputs:     the laws write the host arrays directly.
 * Accessors:  modules/gen_engine.c (included after the generated gen_pd.h,
 *             gen_cfg.h and gen_cc.h, which carry no include guards).
 * Affiliates: Core/Bank/Scene/Pattern/GeneratorEngine.c/.h,
 *             Core/Bank/Scene/SceneData.c (the real setters/getters).
 */
#ifndef GEN_HOST_H
#define GEN_HOST_H

#include <stdint.h>
#include <string.h>
/* gen_pd.h and gen_cfg.h (unguarded, generated) are included before this. */

#define GEN_HOST_SCENES 17u

static uint8_t host_type[GEN_HOST_SCENES][7];
static uint8_t host_lane[GEN_HOST_SCENES][7][4];
static uint8_t host_morph[GEN_HOST_SCENES][7][4];
static uint8_t host_fixed[GEN_HOST_SCENES][7][4];
static uint8_t host_played[7];
static uint8_t host_active;
static uint8_t host_len[7] = { 16u, 16u, 16u, 16u, 16u, 16u, 16u };
static uint8_t host_amount[GEN_HOST_SCENES][6];
static uint8_t host_trig[GEN_HOST_SCENES][7][128];
static pat_step_specials_t host_spec[GEN_HOST_SCENES][7][128];

/* Cortex-M intrinsics (PRIMASK sections are no-ops on the host). */
static inline uint32_t __get_PRIMASK(void) { return 0u; }
static inline void __disable_irq(void) { }
static inline void __set_PRIMASK(uint32_t v) { (void)v; }

/* Sequencer */
static uint8_t seq_getTrackPlayedScene(uint8_t track)
{
	return (track < 7u) ? host_played[track] : host_active;
}

static uint8_t seq_getEffectiveTrackLength(uint8_t track)
{
	return (track < 7u && host_len[track] >= 1u) ? host_len[track] : 16u;
}

/* Preset Morph */
static uint8_t presetMorph_getResolvedVoiceAmount(uint8_t scene, uint8_t slot)
{
	return (scene < GEN_HOST_SCENES && slot < 6u) ? host_amount[scene][slot] : 0u;
}

/* SceneData */
static uint8_t scene_getActiveIndex(void) { return host_active; }

static uint8_t scene_getGenTypeRaw(uint8_t s, uint8_t t)
{
	return (s < GEN_HOST_SCENES && t < 7u) ? host_type[s][t] : 0u;
}

/* The firmware's type-count clamp is applied by the law header after the
 * engine header defines GEN_TYPE_COUNT; see gen_engine.c. */
static uint8_t scene_getGenType(uint8_t s, uint8_t t);

static uint8_t scene_getGenAto(uint8_t s, uint8_t t)
{
	return (uint8_t)((scene_getGenTypeRaw(s, t) & 0x80u) != 0u);
}

static uint8_t scene_getGenLane(uint8_t s, uint8_t t, uint8_t l)
{
	return (s < GEN_HOST_SCENES && t < 7u && l < 4u) ? host_lane[s][t][l] : 0u;
}

static uint8_t scene_getGenLaneMorph(uint8_t s, uint8_t t, uint8_t l)
{
	return (s < GEN_HOST_SCENES && t < 7u && l < 4u) ? host_morph[s][t][l] : 0u;
}

static uint8_t scene_getGenFixed(uint8_t s, uint8_t t, uint8_t l)
{
	return (s < GEN_HOST_SCENES && t < 7u && l < 4u) ? host_fixed[s][t][l] : 0u;
}

static void scene_setGenType(uint8_t s, uint8_t t, uint8_t type);

/* PatternData */
static uint8_t pat_isStepActive(uint8_t track, uint8_t step, uint8_t scene)
{
	return (scene < GEN_HOST_SCENES && track < 7u && step < 128u)
	       ? host_trig[scene][track][step] : 0u;
}

static pat_step_specials_t pat_readStepSpecials(uint8_t scene, uint8_t track,
                                                uint8_t step)
{
	pat_step_specials_t sp;

	if (scene < GEN_HOST_SCENES && track < 7u && step < 128u)
		return host_spec[scene][track][step];
	memset(&sp, 0, sizeof(sp));
	sp.note = PAT_DEFAULT_NOTE;
	sp.velocity = PAT_DEFAULT_VELOCITY;
	sp.fill = 100u;
	return sp;
}

/* Fill every Pattern special with the pat_readStepSpecials() defaults. */
static void host_resetPatterns(void)
{
	unsigned s, t, k;

	memset(host_trig, 0, sizeof(host_trig));
	for (s = 0u; s < GEN_HOST_SCENES; s++)
		for (t = 0u; t < 7u; t++)
			for (k = 0u; k < 128u; k++) {
				pat_step_specials_t *sp = &host_spec[s][t][k];

				memset(sp, 0, sizeof(*sp));
				sp->note = PAT_DEFAULT_NOTE;
				sp->velocity = PAT_DEFAULT_VELOCITY;
				sp->fill = 100u;
			}
}

#endif /* GEN_HOST_H */
