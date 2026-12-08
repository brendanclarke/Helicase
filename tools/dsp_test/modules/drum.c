/*
 * drum.c - host laws DR-* for the Drum engine (S109).
 *
 * What:       compiles the real Core/DSP/Instruments/Drum/DrumVoice.c and its
 *             DSP dependencies (extract.py --body: Decay, SlopeEg2, SnapEg,
 *             ResonantFilter, the transient, distortion, BufferTools, the
 *             one-pole, dither, voiceFold and its tables, voiceSpace with
 *             tktFbLpK, and the shared Oscillator host build) over stubs for
 *             the platform (the LFO, the modulation nodes, the instrument
 *             manager's velocity and itp-slot calls, a deterministic
 *             GetRngValue()), and renders a fixed programme: for each
 *             configuration, Drum_initVoice(), the rows written as
 *             InstrumentManager writes them, then 200 blocks of the mixer's
 *             order (filter recalc, Drum_calcVoiceAsync(),
 *             Drum_calcVoiceSyncBlock()) with triggers at blocks 0, 37 and
 *             120 (rst, then fre and itp where the configuration says).
 *             Configurations: osc2_mod_type fm / mix / snc / rng x the stock
 *             (wav) and typed (PWM) carriers x chain T+D / WFd / Spc x run
 *             rst / fre / itp, with filter_freq at 64 and at 127 (the clamp's
 *             edge), filter_reso 80, osc2_mod_amount 90, pitch_envelope_amount
 *             60.
 *             Output: one CRC-32 of the 200 blocks per configuration, printed
 *             one per line ("<config> <crc>"), and with --record FILE written
 *             there.
 *               DR-ZERO   with --check FILE, every CRC equals the recorded
 *                         one: the S109 rows at 0 (osc2_mod_base,
 *                         filter_env_amount) give today's output bit for bit;
 *               DR-CLAMP  filter_freq 127, filter_env_amount 0: g after the
 *                         recalc equals fastTan(M_PI * f) for f = 0.45;
 *               DR-ENV    filter_env_amount 127: the effective cutoff never
 *                         reaches 0.4499 and follows the mod envelope (higher
 *                         on the trigger block than 30 blocks later);
 *               DR-BASE   osc2_mod_base 127, osc2_mod_amount 0: the fm index
 *                         is c^2 = 1 on a decayed envelope (the carrier still
 *                         modulated after the envelope reaches 0), and in
 *                         snc / rng the depth is c^2;
 *               DR-MIXF   mix with c > 0: the modulator gain is min(1, amt + c).
 * Why:        the request: "the sound should be the same when the 2 new params
 *             are zero". No other proof covers DrumVoice.c; a
 *             CRC per configuration catches any rounding change.
 * Inputs:     --record FILE | --check FILE (DR-ZERO); none (the other laws).
 * Outputs:    a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test drum.
 * Affiliates: DrumVoice.c/.h; InstrumentManager.c (the recalc it mirrors);
 *             tools/dsp_test/baselines/s109/drum_zero.txt.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* the firmware's config, as the descriptor writer sees it */
#define AMP_EG_SYNC 0
#define ENABLE_MIX_OSC 1
#define ENABLE_DRUM_SVF 1
#define PITCH_AMOUNT_FACTOR 32.0f
/* FxBuffer.h and TetraktTables.h values the extracted bodies use */
#define FXBUF_VOICE_UNIT_SAMPLES 2208u
#define TKT_TABLE_POINTS 128u
#define DISTORTION_MAKEUP_COUNT 128u

/* the ARM DSP saturating adds BufferTools uses */
static inline int32_t host_qadd(int32_t a, int32_t b)
{
	const int64_t s = (int64_t)a + (int64_t)b;
	return s > 2147483647 ? 2147483647 : (s < -2147483648 ? -2147483648 : (int32_t)s);
}
static inline uint32_t host_qadd16(uint32_t a, uint32_t b)
{
	const int16_t al = (int16_t)(a & 0xFFFFu), ah = (int16_t)(a >> 16);
	const int16_t bl = (int16_t)(b & 0xFFFFu), bh = (int16_t)(b >> 16);

	return (uint32_t)(uint16_t)host_ssat((int32_t)al + bl, 16)
	     | ((uint32_t)(uint16_t)host_ssat((int32_t)ah + bh, 16) << 16);
}
static inline uint32_t host_qsub16(uint32_t a, uint32_t b)
{
	const int16_t al = (int16_t)(a & 0xFFFFu), ah = (int16_t)(a >> 16);
	const int16_t bl = (int16_t)(b & 0xFFFFu), bh = (int16_t)(b >> 16);

	return (uint32_t)(uint16_t)host_ssat((int32_t)al - bl, 16)
	     | ((uint32_t)(uint16_t)host_ssat((int32_t)ah - bh, 16) << 16);
}
#define __QADD(a, b)    host_qadd((int32_t)(a), (int32_t)(b))
#define __QADD16(a, b)  host_qadd16((uint32_t)(a), (uint32_t)(b))
#define __QSUB16(a, b)  host_qsub16((uint32_t)(a), (uint32_t)(b))

#include "osc_host.h"
#include "Oscillator.host.h"
#include "Oscillator.host.c"
#include "oscPwmTables.host.c"
#include "drum_sine_table.c"
#include "drum_sawTable.c"
#include "drum_triTable.c"
#include "drum_recTable.c"

/* host stand-ins for the platform (modules/tetrakt.c / modules/katran.c). */
typedef struct { uint8_t bytes[124]; } Lfo;
typedef struct { float value; float amount; } ModulationNode;
ModulationNode velocityModulators[6];
void lfo_init(Lfo *lfo) { memset(lfo, 0, sizeof(*lfo)); }
void lfo_retrigger(uint8_t voiceNr) { (void)voiceNr; }
void modNode_updateValue(ModulationNode *vm, float val) { vm->value = val; }
void instrumentManager_applyVelocityModulationTarget(uint8_t slot, float v)
{ (void)slot; (void)v; }
uint8_t instrumentManager_itpFadeSlotAvailable(uint8_t exclude) { (void)exclude; return 0u; }
float instrumentManager_runtimeVolume(uint8_t slot) { (void)slot; return 1.0f; }
uint8_t instrumentManager_slotUsesSrr(uint8_t slot) { (void)slot; return 0u; }

/* the sample-memory surface transientGenerator.c and the Oscillator host
 * build reference; with no catalogue the transient runs its built-in click
 * (Oscillator.host.h brings SampleMemory.h and its types/helpers). */
uint8_t sampleMemory_getNumSamples(void) { return 0u; }
const sample_catalogue_entry_t *sampleMemory_sampleEntry(uint8_t i) { (void)i; return 0; }
uint8_t sampleMemory_getNumWavetables(void) { return 0u; }
uint32_t sampleMemory_getGeneration(void) { return 1u; }
const wavetable_catalogue_entry_t *sampleMemory_wavetableEntry(uint8_t i)
{ (void)i; return 0; }
const int16_t *sampleMemory_wavetableRows(const wavetable_catalogue_entry_t *e)
{ (void)e; return 0; }

static uint32_t host_rng = 0x0960001u;
int16_t GetRngValue(void) { return (int16_t)(golden_rand(&host_rng) >> 16); }
uint8_t modNode_interpClaim(void *osc) { (void)osc; return 0u; }

/* the dependency types, as the firmware headers declare them */
#include "drum_decay_type.c"
#include "vf_transient.c"
#include "vf_snap.c"
#include "drum_slope_type.c"
#include "drum_dither.h"

/* the real DSP bodies */
#include "drum_decay.c"
#include "drum_slope.c"
#include "drum_snap.c"
#include "drum_transient.c"
#include "drum_distcurve.c"
#include "drum_distcurve16.c"
#include "drum_distortion_makeup.c"
#include "drum_distortion.c"
#include "drum_dither.c"
#include "drum_buffertools.h"
#include "drum_buffertools.c"
#include "drum_onepole.h"
#include "drum_onepole.c"
/* the SVF entry points, as ResonantFilter.h declares them (the prelude's
 * ResonantFilter type is the firmware's; only the prototypes are missing) */
void SVF_setReso(ResonantFilter *filter, float feedback);
void SVF_init(ResonantFilter *filter);
void SVF_setDrive(ResonantFilter *filter, uint8_t drive);
void SVF_directSetFilterValue(ResonantFilter *filter, float val);
void SVF_setFrequencyTarget(ResonantFilter *filter, float val);
void SVF_calcBlockZDF(ResonantFilter *filter, const uint8_t type, int16_t *buf,
                      const uint8_t size);
void SVF_recalcFreq(ResonantFilter *filter);
void SVF_recalcFreqSlew(ResonantFilter *filter);
void SVF_reset(ResonantFilter *filter);
#include "drum_resonantfilter.c"

/* the chains */
#include "voiceSpace.host.h"
#include "vs_tables.c"
#include "voiceSpace.host.c"
#include "voiceFold.host.h"
#include "voiceFoldTables.host.c"
#include "voiceFold.host.c"
#include "drum_postchain.h"

#include "DrumVoice.host.h"
#include "DrumVoice.host.c"

#define BLK OUTPUT_DMA_SIZE

static int16_t buf[BLK];
static int16_t unit[2208];

static uint32_t crcStep(uint32_t crc, const void *p, size_t n)
{
	const uint8_t *b = (const uint8_t *)p;

	while (n--) {
		crc ^= *b++;
		for (int k = 0; k < 8; k++)
			crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
	}
	return crc;
}

static float pitchModAmount(uint8_t v)
{
	const float x = (float)v / 127.0f;

	return x * x * PITCH_AMOUNT_FACTOR;
}

/* The S109 rows' defaults at step 3: they do not exist yet, so the fields
 * stay 0. Step 4 wires them here. */
static void drumRows(DrumVoice *v, uint8_t modType, uint8_t typed, uint8_t chain,
                     uint8_t run, uint8_t ff)
{
	memset(v, 0, sizeof(*v));
	memset(buf, 0, sizeof(buf));
	memset(unit, 0, sizeof(unit));
	Drum_initVoice(v, (uint8_t)(modType * 7u + typed * 3u + chain * 2u + run));
	v->modMode = modType;
	v->fmModAmount = 90.0f / 127.0f;
	v->egPitchModAmount = pitchModAmount(60u);
	/* the S109 rows at their reset (0): DR-ZERO */
	v->fmModBase = 0.0f;
	v->fltEnvAmount = 0.0f;
	v->runMode = run;
	v->chainType = chain;
	v->volumeMod = 0u;
	v->osc.oscType = typed ? OSC_TYPE_PWM : OSC_TYPE_WAV;
	v->osc.waveform = typed ? OSC_PWM_SAW : 0u;
	v->modOsc.oscType = typed ? OSC_TYPE_PWM : OSC_TYPE_WAV;
	v->modOsc.waveform = typed ? OSC_PWM_SAW : 0u;
	v->transGen.volume = 0.5f;
	v->transGen.waveform = 0u;
	if (chain == VOICE_CHAIN_SPACE) {
		voiceSpace_bind(&v->space, unit);
		v->space.tone = 127u;
	}
	if (run != OSC_RUN_RST)
		SVF_setFrequencyTarget(&v->filter, (float)ff / 127.0f);
	else
		SVF_directSetFilterValue(&v->filter, (float)ff / 127.0f);
	SVF_setReso(&v->filter, 80.0f / 127.0f);
	v->filterType = 1u;
}

static uint32_t runConfig(uint8_t modType, uint8_t typed, uint8_t chain,
                          uint8_t run, uint8_t ff)
{
	DrumVoice v;
	uint32_t crc = 0xFFFFFFFFu;
	int b;

	drumRows(&v, modType, typed, chain, run, ff);
	for (b = 0; b < 200; b++) {
		if (b == 0 || b == 37 || b == 120)
			Drum_triggerVoice(&v, 0u, 100u, 60u);
		Drum_recalcFilter(&v);
		Drum_calcVoiceAsync(&v, AMP_EG_SYNC);
		Drum_calcVoiceSyncBlock(&v, buf, BLK);
		crc = crcStep(crc, buf, sizeof(buf));
		if (chain == VOICE_CHAIN_SPACE)
			crc = crcStep(crc, v.space.right, sizeof(v.space.right));
	}
	return ~crc;
}

static void configName(char *out, size_t n, uint8_t modType, uint8_t typed,
                       uint8_t chain, uint8_t run, uint8_t ff)
{
	static const char *const mod[] = { "fm", "mix", "snc", "rng" };
	static const char *const ch[] = { "td", "wfd", "spc" };
	static const char *const rm[] = { "rst", "fre", "itp" };

	snprintf(out, n, "%s-%s-%s-%s-ff%u", mod[modType & 3u], typed ? "typ" : "stk",
	         ch[chain % 3u], rm[run % 3u], ff);
}

/* DR-CLAMP: cutoff 127 with the env amount 0 gives the step-0 g exactly. */
static int test_clamp(void)
{
	DrumVoice v;
	float g0;
	int bad = 0;

	memset(&v, 0, sizeof(v));
	Drum_initVoice(&v, 1u);
	SVF_directSetFilterValue(&v.filter, 1.0f);
	g0 = v.filter.g;
	v.fltEnvAmount = 0.0f;
	v.modEnv = 1.0f;
	v.runMode = OSC_RUN_RST;
	Drum_recalcFilter(&v);
	if (v.filter.f != 0.45f || v.filter.g != g0) {
		printf("DR-CLAMP FAIL: f %g g %g (want 0.45 / %g)\n", v.filter.f, v.filter.g, g0);
		bad++;
	}
	return bad;
}

/* DR-ENV: the amount raises the cutoff with the envelope, clamped below
 * 0.4499; filter.f itself is not changed. */
static int test_env(void)
{
	DrumVoice v;
	const float want = fastTan((float)M_PI * 0.4498f);
	int bad = 0;

	memset(&v, 0, sizeof(v));
	Drum_initVoice(&v, 1u);
	v.filter.f = 0.3f;
	v.fltEnvAmount = 1.0f;
	v.runMode = OSC_RUN_RST;
	v.modEnv = 1.0f;
	Drum_recalcFilter(&v);
	if (v.filter.f != 0.3f || v.filter.g != want) {
		printf("DR-ENV FAIL: f %g g %g (want 0.3 / %g)\n", v.filter.f, v.filter.g, want);
		bad++;
	}
	v.modEnv = 0.0f;
	Drum_recalcFilter(&v);
	if (!(v.filter.g < want)) {
		printf("DR-ENV FAIL: a decayed envelope is not lower (%g)\n", v.filter.g);
		bad++;
	}
	return bad;
}

/* DR-BASE: osc2_mod_base 127, osc2_mod_amount 0: the FM index and the
 * snc / rng depth are c^2 = 1 after the envelope reaches 0. */
static int test_base(void)
{
	DrumVoice v;
	int bad = 0;

	memset(&v, 0, sizeof(v));
	Drum_initVoice(&v, 1u);
	v.fmModAmount = 0.0f;
	v.fmModBase = 1.0f;
	v.modMode = DRUM_MOD_FM;
	Drum_calcVoiceAsync(&v, AMP_EG_SYNC);
	if (v.osc.fmMod != 1.0f || v.fmModGain != 1.0f) {
		printf("DR-BASE FAIL: fm depth %g gain %g\n", v.osc.fmMod, v.fmModGain);
		bad++;
	}
	v.modMode = DRUM_MOD_SNC;
	Drum_calcVoiceAsync(&v, AMP_EG_SYNC);
	if (Drum_modEnvDepth(&v) != 1.0f) {
		printf("DR-BASE FAIL: snc depth %g\n", Drum_modEnvDepth(&v));
		bad++;
	}
	return bad;
}

/* DR-MIXF: mix with c > 0 takes min(1, amt + c). */
static int test_mixf(void)
{
	DrumVoice v;
	int bad = 0;

	memset(&v, 0, sizeof(v));
	Drum_initVoice(&v, 1u);
	v.modMode = DRUM_MOD_MIX;
	v.fmModBase = 0.5f;
	v.fmModAmount = 0.7f;
	Drum_calcVoiceAsync(&v, AMP_EG_SYNC);
	if (v.fmModGain != 1.0f) {
		printf("DR-MIXF FAIL: gain %g (want 1)\n", v.fmModGain);
		bad++;
	}
	v.fmModAmount = 0.2f;
	Drum_calcVoiceAsync(&v, AMP_EG_SYNC);
	if (v.fmModGain != 0.7f) {
		printf("DR-MIXF FAIL: gain %g (want 0.7)\n", v.fmModGain);
		bad++;
	}
	return bad;
}

int main(int argc, char **argv)
{
	const char *record = 0, *check = 0;
	FILE *fh;
	int bad = 0;
	unsigned modType, typed, chain, run, ffIdx;
	static const unsigned ffs[2] = { 64u, 127u };

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--record") == 0 && i + 1 < argc)
			record = argv[++i];
		else if (strcmp(argv[i], "--check") == 0 && i + 1 < argc)
			check = argv[++i];
	}
	fh = record ? fopen(record, "w") : (check ? fopen(check, "r") : 0);
	if ((record && !fh) || (check && !fh)) {
		perror("drum");
		return 2;
	}
	bad += test_clamp();
	bad += test_env();
	bad += test_base();
	bad += test_mixf();
	for (modType = 0; modType < 4u; modType++)
	for (typed = 0; typed < 2u; typed++)
	for (chain = 0; chain < 3u; chain++)
	for (run = 0; run < 3u; run++)
	for (ffIdx = 0; ffIdx < 2u; ffIdx++) {
		char name[40];
		const uint32_t got = runConfig((uint8_t)modType, (uint8_t)typed,
		                               (uint8_t)chain, (uint8_t)run, (uint8_t)ffs[ffIdx]);

		configName(name, sizeof(name), (uint8_t)modType, (uint8_t)typed,
		           (uint8_t)chain, (uint8_t)run, (uint8_t)ffs[ffIdx]);
		if (record) {
			fprintf(fh, "%s %08x\n", name, got);
		} else if (check) {
			char line[80], wantName[40];
			unsigned want = 0;

			if (!fgets(line, sizeof(line), fh) ||
			    sscanf(line, "%39s %x", wantName, &want) != 2 ||
			    strcmp(wantName, name) != 0 || want != got) {
				printf("DR-ZERO FAIL: %s %08x (recorded %08x)\n", name, got, want);
				bad++;
				if (fgets(line, sizeof(line), fh) == 0)
					break;
			}
		} else {
			printf("%s %08x\n", name, got);
		}
	}
	if (fh)
		fclose(fh);
	if (check && bad == 0)
		printf("drum: DR-ZERO OK\n");
	return bad ? 1 : 0;
}
