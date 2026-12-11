/*
 * mixer.c
 *
 *  Created on: 11.04.2012
 * ------------------------------------------------------------------------------------------------------------------------
 *  Copyright 2013 Julian Schmidt
 *  Julian@sonic-potions.com
 * ------------------------------------------------------------------------------------------------------------------------
 *  This file is part of the Sonic Potions LXR drumsynth firmware.
 * ------------------------------------------------------------------------------------------------------------------------
 *  Redistribution and use of the LXR code or any derivative works are permitted
 *  provided that the following conditions are met:
 *
 *       - The code may not be sold, nor may it be used in a commercial product or activity.
 *
 *       - Redistributions that are modified from the original source must include the complete
 *         source code, including the source code for all components used by a binary built
 *         from the modified sources. However, as a special exception, the source code distributed
 *         need not include anything that is normally distributed (in either source or binary form)
 *         with the major components (compiler, kernel, and so on) of the operating system on which
 *         the executable runs, unless that component itself accompanies the executable.
 *
 *       - Redistributions must reproduce the above copyright notice, this list of conditions and the
 *         following disclaimer in the documentation and/or other materials provided with the distribution.
 * ------------------------------------------------------------------------------------------------------------------------
 *   THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
 *   INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 *   DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 *   SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 *   SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 *   WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
 *   USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 * ------------------------------------------------------------------------------------------------------------------------
 */

/*
 *  Modified on: 17.05.2026
 * ------------------------------------------------------------------------------------------------------------------------
 *  Modifications Copyright 2026 Brendan Clarke
 *  brendanpaulclarke@gmail.com
 *  https://www.brendanclarke.com
 * ------------------------------------------------------------------------------------------------------------------------
 *  The modifications to this file are part of the LXR02 Open-Source software.
 *  The same license and restrictions on use for the LXR software apply.
 * ------------------------------------------------------------------------------------------------------------------------
 */


#include "mixer.h"
#include "config.h"
#include "AudioCodecManager.h"
#include "CymbalVoice.h"
#include "DrumVoice.h"
#include "Snare.h"
#include "HiHat.h"
#include "InstrumentManager.h"
#include "EffectsManager.h"
#include "BufferTools.h"
#include "squareRootLut.h"
#include "adcPots.h"
#include "SceneData.h"
#include "presetManager.h"
/* S074 master bus compressor: final stage of mixer_calcNextSampleBlock(). */
#include "BusCompressor.h"
#if DEV_MODE_LOGGING
#include "AutosaveTrace.h"
#include "sequencerTimer.h"   /* S108 P0: sequencerTimer_probeTakeMax() (code 29) */
#endif
// TODO DSP_PORT
// #include "../Hardware/TriggerOut.h"
//-----------------------------------------------------------------------
INCCMZ uint8_t mixer_audioRouting[6];
/*
 * Last applied per-slot output gain = slider_vol[slot] x voice volume.
 *
 * What: the gain used at the end of the previous 32-frame block, one float
 * per render slot (24 B DTCM, unchanged allocation; renamed from
 * mixer_slider_last_gain in Session 072 step 2 because it now also carries
 * channel volume). Why: mixer_addVoiceInt16ToOutput() ramps linearly from
 * this value to the current combined gain across the block, so slider AND
 * volume changes (knob, LFO, Morph, automation) are click-free. Inputs:
 * mixer_init() seeds it; mixer_calcNextSampleBlock() updates it after each
 * slot. Affiliates: adcPots.c slider_vol[],
 * instrumentManager_runtimeVolume().
 */
INCCMZ float mixer_voice_last_gain[6];
/*
 * Per-block FX bus storage shared by the voice send accumulation and Effect
 * processing stages.
 *
 * What: two 32-frame channels that are int32 sample_mx_t while voices sum and
 * float while the Effect runs (256 B DTCM). Why: the union keeps the fixed
 * bus allocation while making the conversion in-place. Inputs: decimated
 * voice samples and effective send/fader gains. Output: normalized float
 * buffers supplied to effects_process(). Affiliates: fxbuf_effectShare(),
 * EffectsManager, and mixer_addFxReturnToOutput().
 */
typedef union {
	sample_mx_t mx[2][OUTPUT_DMA_SIZE];
	float f[2][OUTPUT_DMA_SIZE];
} mixer_fx_bus_t;
static INDTCMZ mixer_fx_bus_t mixer_fx_bus;

/*
 * Last effective per-slot FX send gain at the end of the previous block.
 *
 * What: send amount x send-side fader, one float per slot (24 B DTCM). Why:
 * mixer_addVoiceInt16ToOutputAndFx() ramps send changes from knobs, automation, and
 * fader-mode edits without a zipper. Inputs: preset_getEffectiveFxSendAmount()
 * (the step override, otherwise Normal/Morph endpoints interpolated by the
 * voice's resolved Morph amount, S075 F2-H)
 * and SceneData fader_setting. Output: the current block's send ramp state.
 * Affiliate: mixer_calcNextSampleBlock().
 */
static INDTCMZ float mixer_send_last_gain[6];

/*
 * Last effective left/right FX return gains at the end of the previous block.
 *
 * What: level/balance gains for the two return channels (8 B DTCM). Why:
 * the return must remain click-free when the active Effect level, pan, or
 * output routing changes. Inputs: effects_commonRuntime(). Output: ramp
 * origins for mixer_addFxReturnToOutput().
 */
static INDTCMZ float mixer_fx_return_last_gain[2];

/*
 * Block-rate one-pole filter state for the six hardware faders (S088 P1).
 *
 * What: smoothed version of slider_vol[slot], converging toward the raw ADC
 *       LUT value at the audio block rate (1378 Hz) instead of the foreground
 *       main-loop rate (~460 Hz). Endpoints (0 and 1) snap immediately.
 * Why:  adc_checkPots() updates slider_vol[] once per main-loop pass. The
 *       mixer renders ~3 blocks per pass, so 2 out of 3 blocks see no change
 *       and the 3rd block's ramp carries the entire step. This staircase at
 *       ~460 Hz creates audible AM sidebands of the voice signal. Smoothing
 *       at the block rate distributes each step over several blocks, making
 *       the per-sample ramp continuous and eliminating the staircase energy.
 * Inputs:  slider_vol[slot] (raw fader), updated by adc_checkPots().
 * Outputs: the fader value used by mixer_faderGains() for gain computation.
 * Affiliates: mixer_init() (seed), mixer_faderGains() (filter tick).
 */
static INDTCMZ float mixer_fader_smooth[6];
#define MIXER_FADER_SMOOTH_ALPHA 0.15f

static volatile uint8_t mixer_out_l1_available = 1u; /* PD6 */
static volatile uint8_t mixer_out_r1_available = 1u; /* PD7 */
static volatile uint8_t mixer_out_l2_available = 1u; /* PB4 */
static volatile uint8_t mixer_out_r2_available = 1u; /* PB6 */
//-----------------------------------------------------------------------
#if USE_DECIMATOR
INCCMZ float mixer_decimation_rate[6];		/**<sets the per-voice sample rate decimation. 0..1 = full rate*/
INCCMZ float mixer_decimation_cnt[6];		/**<s'n'h counter for decimator*/
INCCMZ int16_t mixer_voice_samples[6];		/**< stores the last outputted sample of the 6 voices*/
#endif
//-----------------------------------------------------------------------
void mixer_init()
{
#if USE_DECIMATOR
	int i;
	for(i=0;i<6;i++)
	{
		mixer_decimation_rate[i] 	= 1;
		mixer_decimation_cnt[i] 	= 0;
		mixer_voice_samples[i] 		= 0;
		mixer_audioRouting[i]		= 0;
		/* Seed the ramp at the combined gain so the first block does not fade
		** in; requires instrumentManager_runtimeInit() first (dsp_init order). */
		mixer_voice_last_gain[i]    = slider_vol[i] * instrumentManager_runtimeVolume(i);
		mixer_fader_smooth[i]       = slider_vol[i];
	}
#endif
}
//-----------------------------------------------------------------------
void mixer_decimateBlock(const uint8_t voiceNr, int16_t* buffer)
{
	uint8_t i;
	for(i=0;i<OUTPUT_DMA_SIZE;i++)
	{
		/* S075: the retired global multiplier (former rate[6]) is gone. */
		mixer_decimation_cnt[voiceNr] += mixer_decimation_rate[voiceNr];
		if(mixer_decimation_cnt[voiceNr] >= 1.f)
		{
			mixer_decimation_cnt[voiceNr] -= 1.f;
			mixer_voice_samples[voiceNr] = buffer[i];

		}
		buffer[i] = mixer_voice_samples[voiceNr];
	}
}
//-----------------------------------------------------------------------
void mixer_setOutJackDetectPB(uint8_t pb4_high, uint8_t pb6_high)
{
	mixer_out_l2_available = (uint8_t)(pb4_high != 0u);
	mixer_out_r2_available = (uint8_t)(pb6_high != 0u);
}

void mixer_setOutJackDetectPD(uint8_t pd6_high, uint8_t pd7_high)
{
	mixer_out_l1_available = (uint8_t)(pd6_high != 0u);
	mixer_out_r1_available = (uint8_t)(pd7_high != 0u);
}

//-----------------------------------------------------------------------
uint8_t mixer_checkOutJackAvailable(uint8_t dest)
{
	//read input pins
	// for efficiency, the jack-detect pins are sampled by the 500Hz
	// foreground front-panel service and retained here as state.
	uint8_t l1_Available = mixer_out_l1_available;
	uint8_t r1_Available = mixer_out_r1_available;
	uint8_t l2_Available = mixer_out_l2_available;
	uint8_t r2_Available = mixer_out_r2_available;

	// switch needs some extra logic to deal with the assumption
	// that if NOTHING seems to be connected, we assume the 
	// headphone jack is being used and just throw everything
	// on DAC 1 in whatever L/R/stereo mode it had :p
	switch(dest)
		{

		case MIXER_ROUTING_DAC1_STEREO:
			// at least 1 of MAIN plugged in, route to main
			if(r1_Available || l1_Available) {
				return dest;
			} 
			// neither of MAIN isn't plugged in but something
			// on OUT2 is, route to OUT2
			else if (r2_Available || l2_Available)
			{
				return MIXER_ROUTING_DAC2_STEREO;
			}
			// nothing is plugged in, assume headphones,
			// route to MAIN
			else
			{
				return MIXER_ROUTING_DAC1_STEREO;
			}
			break;

		case MIXER_ROUTING_DAC2_STEREO:
			// at least one of OUT2 plugged in, route to
			// OUT2 
			if(r2_Available || l2_Available) {
				return dest;
			}
			// nothing on OUT2 is plugged in - either something
			// on MAIN or headphones, don't care which.  
			else 
			{
				return MIXER_ROUTING_DAC1_STEREO;
			}
			break;

		case MIXER_ROUTING_DAC1_L:
			// that output is available, send it
			if(l1_Available) {
				return dest;
			} 
			else if (r1_Available) {
				return MIXER_ROUTING_DAC1_R;
			} else if (l2_Available) {
				return MIXER_ROUTING_DAC2_L;
			} else if (r2_Available) {
				return MIXER_ROUTING_DAC2_R;
			}
			// nothing connected: default to MAIN for headphone 
			else return MIXER_ROUTING_DAC1_L;
			break;

		case MIXER_ROUTING_DAC1_R:
			if(r1_Available) {
				return dest;
			} else if (l1_Available) {
				return MIXER_ROUTING_DAC1_L;
			} else if (l2_Available) {
				return MIXER_ROUTING_DAC2_L;
			} else if (r2_Available) {
				return MIXER_ROUTING_DAC2_R;
			}
			// nothing connected: default to MAIN for headphone 
			else return MIXER_ROUTING_DAC1_R;
			break;

		case MIXER_ROUTING_DAC2_L:
			if(l2_Available) {
				return dest;
			} else if (r2_Available) {
				return MIXER_ROUTING_DAC2_R;
			} else if (l1_Available) {
				return MIXER_ROUTING_DAC1_L;
			} else if (r1_Available) {
				return MIXER_ROUTING_DAC1_R;
			}
			// nothing connected: default to MAIN for headphone 
			else return MIXER_ROUTING_DAC1_L;
			break;

		case MIXER_ROUTING_DAC2_R:
			if(r2_Available) {
				return dest;
			} else if (l2_Available) {
				return MIXER_ROUTING_DAC2_L;
			} else if (r1_Available) {
				return MIXER_ROUTING_DAC1_R;
			} else if (l1_Available) {
				return MIXER_ROUTING_DAC1_L;
			}
			// nothing connected: default to MAIN for headphone 
			else return MIXER_ROUTING_DAC1_R;
			break;
		}
	return dest;
}
//-----------------------------------------------------------------------
void mixer_moveDataToOutput(uint8_t dest, const float panL, const float panR, sample_mx_t* data,sample_mx_t* outL,sample_mx_t* outR,sample_mx_t* outL2, sample_mx_t* outR2)
{
	//check if a cable is in the selected out
	dest = mixer_checkOutJackAvailable(dest);

	uint8_t i;
	switch(dest)
	{

	case MIXER_ROUTING_DAC1_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outL2 = (sample_mx_t)((float)data[i] * panL);
			outL2 += 2;

			*outR2 = (sample_mx_t)((float)data[i] * panR);
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outL = (sample_mx_t)((float)data[i] * panL);
			outL += 2;

			*outR = (sample_mx_t)((float)data[i] * panR);
			outR += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outL2 = data[i];
			outL2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outR2 = data[i];
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outL = data[i];
			outL += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outR = data[i];
			outR += 2;
		}
		break;
	}
}
//-----------------------------------------------------------------------
void mixer_addDataToOutput(uint8_t dest, const float panL, const float panR,  sample_mx_t* data,sample_mx_t* outL,sample_mx_t* outR,sample_mx_t* outL2, sample_mx_t* outR2)
{
	//check if a cable is in the selected out
	dest = mixer_checkOutJackAvailable(dest);

	//TODO may be possible tooptimize here using both halfwordsof qadd for stereo mixing
	uint8_t i;
	switch(dest)
	{

	case MIXER_ROUTING_DAC1_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outL2 = bufferTool_satAdd32(*outL2, (sample_mx_t)((float)data[i] * panL));
			outL2 += 2;

			*outR2 = bufferTool_satAdd32(*outR2, (sample_mx_t)((float)data[i] * panR));
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outL = bufferTool_satAdd32(*outL, (sample_mx_t)((float)data[i] * panL));
			outL += 2;

			*outR = bufferTool_satAdd32(*outR, (sample_mx_t)((float)data[i] * panR));
			outR += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outL2 = bufferTool_satAdd32(*outL2, data[i]);
			outL2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outR2 = bufferTool_satAdd32(*outR2, data[i]);
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outL = bufferTool_satAdd32(*outL, data[i]);
			outL += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			*outR = bufferTool_satAdd32(*outR, data[i]);
			outR += 2;
		}
		break;

	}
}
//-----------------------------------------------------------------------
static void mixer_addVoiceInt16ToOutput(uint8_t dest,
		const float panL,
		const float panR,
		const int16_t* data,
		const float gain,
		const float lastGain,
		sample_mx_t* outL,
		sample_mx_t* outR,
		sample_mx_t* outL2,
		sample_mx_t* outR2)
{
	/* Session 023 fused three formerly separate per-voice passes:
	**   1. interpolate the output gain from the previous 32-frame block
	**      (slider_vol x channel volume since Session 072 step 2; `gain` and
	**      `lastGain` are that combined value),
	**   2. convert gained voice output directly into signed-24 sample_mx_t
	**      (S088 P1: the gain multiply and the x256 shift are one float
	**      expression, avoiding the int16 truncation that created
	**      signal-correlated intermodulation artifacts when gain changed),
	**   3. pan/route/add to the four output buses.
	**
	** Keeping this as one loop preserves sound quality while reducing memory
	** traffic and repeated routing work in the hot mixer path. */
	uint8_t i;
	const float inv_size = 1.f / (OUTPUT_DMA_SIZE - 1.f);
	const float gain_delta = gain - lastGain;

	switch(dest)
	{
	case MIXER_ROUTING_DAC1_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			*outL2 = bufferTool_satAdd32(*outL2, (sample_mx_t)((float)sm * panL));
			outL2 += 2;
			*outR2 = bufferTool_satAdd32(*outR2, (sample_mx_t)((float)sm * panR));
			outR2 += 2;
		}
		break;

	case MIXER_ROUTING_DAC2_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			*outL = bufferTool_satAdd32(*outL, (sample_mx_t)((float)sm * panL));
			outL += 2;
			*outR = bufferTool_satAdd32(*outR, (sample_mx_t)((float)sm * panR));
			outR += 2;
		}
		break;

	case MIXER_ROUTING_DAC1_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			*outL2 = bufferTool_satAdd32(*outL2, sm);
			outL2 += 2;
		}
		break;

	case MIXER_ROUTING_DAC1_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			*outR2 = bufferTool_satAdd32(*outR2, sm);
			outR2 += 2;
		}
		break;

	case MIXER_ROUTING_DAC2_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			*outL = bufferTool_satAdd32(*outL, sm);
			outL += 2;
		}
		break;

	case MIXER_ROUTING_DAC2_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			*outR = bufferTool_satAdd32(*outR, sm);
			outR += 2;
		}
		break;
	}
}

/*
 * Resolve the parallel dry-mix and FX-send gains for one voice slot.
 *
 * Inputs: zero-based Scene slot, active Scene index, and the retained or
 * step-overridden fader/send values. Output: mix_gain feeds the normal routed
 * output and send_gain feeds the FX bus. PRE scales both taps, POST scales
 * only the dry mix, FX scales only the send, and XFD (S074) crossfades: the
 * dry tap follows the fader and the send follows the mirrored fader.
 * S109 P3: under PRE the voice volume sits with the fader ahead of the
 * dry / send split (send = send x volume x fader), so the volume, its
 * modulation (LFO, velocity) and the fader move both taps together; under
 * POST, FX and XFD the send stays independent of the volume, as before.
 * Affiliate: mixer_calcNextSampleBlock().
 */
/* The Scene domain limit and the last mixer mode must agree (S074). */
_Static_assert(MIXER_FADER_XFD == SCENE_FADER_SETTING_MAX,
		"fader modes: SceneData domain and mixer modes differ");
static void mixer_faderGains(uint8_t slot,
		uint8_t scene_index,
		float *mix_gain,
		float *send_gain)
{
	const float fader_raw = slider_vol[slot];
	if (fader_raw <= 0.0f || fader_raw >= 1.0f)
		mixer_fader_smooth[slot] = fader_raw;
	else
		mixer_fader_smooth[slot] += MIXER_FADER_SMOOTH_ALPHA
				* (fader_raw - mixer_fader_smooth[slot]);
	const float fader = mixer_fader_smooth[slot];
	const float volume = instrumentManager_runtimeVolume(slot);
	const float send = (float)preset_getEffectiveFxSendAmount(scene_index, slot)
			/ 127.0f;
	const uint8_t mode = scene_getVoiceFaderSetting(scene_index, slot);

	/*
	 * S109 P3: the PRE send follows the volume (user, 2026-12-09).
	 *
	 * What:       vf = volume x fader is the one gain ahead of the dry / send
	 *             split; the dry is vf in every mode but FX (below), and under
	 *             PRE the send is send x vf. The other modes take the send
	 *             from the fader alone, as before (POST and XFD then replace it
	 *             below; FX keeps send x fader).
	 * Why:        an LFO (or velocity) on instrument_vol writes the voice's vol
	 *             field, the same field the menu, a load and Morph write; with
	 *             the send pre-volume, a volume LFO moved the dry only, which
	 *             under PRE (the fader acting on both taps) is not what a
	 *             player expects. The base volume and its modulation share one
	 *             field, so the user chose the volume as a whole ahead of the
	 *             split under PRE: turning vol down lowers the send too.
	 * Cost:       the multiply count is unchanged (volume x fader, then send x
	 *             the PRE / other factor); the factor is a select.
	 * Note:       a Scene saved in PRE with a volume below 127 now sends less to
	 *             the Effect than before, by its volume (no migration).
	 */
	{
		const float vf = volume * fader;

		*mix_gain = vf;
		*send_gain = send * ((mode == MIXER_FADER_PRE) ? vf : fader);
	}
	if (mode == MIXER_FADER_POST) {
		*send_gain = send;
	} else if (mode == MIXER_FADER_FX) {
		*mix_gain = volume;
	} else if (mode == MIXER_FADER_XFD) {
		/*
		 * xfd: crossfade between the FX bus (fader down) and the voice's
		 * normal output (fader up) (S074).
		 *
		 * The dry tap keeps the default volume x fader: at the bottom nothing
		 * reaches the output whatever the volume, and at the top the voice is
		 * at its normal level. The send uses the slider gain at the mirrored
		 * position: at the bottom it equals FX mode at full fader (send x 1,
		 * no volume, as in FX mode); moving the fader down raises it exactly
		 * as moving it up does in FX mode; at the top it is exactly 0. Both
		 * taps keep their existing per-block ramps, so fader moves and mode
		 * changes are click-free. Cost: one division per xfd slot per block.
		 * Affiliates: adc_sliderGainMirrored(), MIXER_FADER_XFD.
		 */
		*send_gain = send * adc_sliderGainMirrored(fader);
	}
	/*
	 * S079 P2 fix 4: fold the roll fill gate fade into both taps. The dry and
	 * the send follow the same duck; the caller's last-gain interpolation
	 * smooths the per-block steps.
	 */
	{
		const float gate = instrumentManager_gateGain(slot);
		*mix_gain *= gate;
		*send_gain *= gate;
	}
}

/*
 * Dry output and FX send in one pass (S073 Step 5).
 *
 * What:       for one decimated voice block, produces exactly what
 *             mixer_addVoiceInt16ToOutput() and the pre-S073
 *             mixer_addVoiceToFxBus() produced when both ran, reading each
 *             sample once:
 *             - dry: the voice gain ramp, float x 256 straight to
 *               sample_mx_t (S088 P1: same path as the send, avoiding the
 *               int16 truncation that created intermodulation artifacts),
 *               pan/route/saturating add to the routed DAC pair;
 *             - send: its own ramp, float x 256 straight to sample_mx_t
 *               types panned into bus L/R, mono-input types unpanned into L
 *               only, saturating adds. This is the click-free send ramp
 *               the removed mixer_addVoiceToFxBus() provided.
 *             Each expression keeps its original operand order.
 * Why:        audit F5: the send pass re-read every sample and recomputed
 *             a ramp. The user requires unchanged functionality (S0).
 * Inputs:     dest (jack-resolved routing), panL/panR (squareRootLut),
 *             data (decimated pre-volume block), gain/lastGain (dry ramp:
 *             vol x mix fader), sendGain/sendLastGain (send ramp:
 *             fxSend/127 x send fader), stereo (live Effect stereo-input
 *             flag), and the four interleaved output buses.
 * Outputs:    the output buses and mixer_fx_bus.mx[0..1].
 * Accessors:  mixer_calcNextSampleBlock(), only when the send is active
 *             (fx_active and either send gain > 0: the existing kept path).
 *             Otherwise the dry-only function runs unchanged.
 * Affiliates: mixer_addVoiceInt16ToOutput() (the dry-only path, whose dry
 *             expressions this copies exactly); the former
 *             mixer_addVoiceToFxBus(), removed in S073 Step 5, whose send
 *             expressions this copies exactly (its pre-S073 text is kept in
 *             tools/dsp_test/frozen/Core/DSPAudio/mixer.c as the test
 *             reference); the mixer_send_last_gain / mixer_voice_last_gain
 *             updates in the caller (unchanged); mixer_faderGains();
 *             tools/dsp_test/test_mixer.c.
 */
static void mixer_addVoiceInt16ToOutputAndFx(uint8_t dest,
		const float panL,
		const float panR,
		const int16_t* data,
		const float gain,
		const float lastGain,
		const float sendGain,
		const float sendLastGain,
		const uint8_t stereo,
		sample_mx_t* outL,
		sample_mx_t* outR,
		sample_mx_t* outL2,
		sample_mx_t* outR2)
{
	uint8_t i;
	const float inv_size = 1.f / (OUTPUT_DMA_SIZE - 1.f);
	const float gain_delta = gain - lastGain;
	const float send_delta = sendGain - sendLastGain;

/* The send half of one sample, identical to mixer_addVoiceToFxBus(). The
** stereo test is loop-invariant; GCC -Ofast unswitches it. */
#define MIXER_FX_SEND_SAMPLE()                                                \
	do {                                                                      \
		const float sendCurrentGain = sendLastGain                            \
				+ ((float)i * inv_size * send_delta);                         \
		const float sample = (float)data[i] * sendCurrentGain * 256.0f;       \
		if (stereo) {                                                         \
			mixer_fx_bus.mx[0][i] = bufferTool_satAdd32(                      \
					mixer_fx_bus.mx[0][i], (sample_mx_t)(sample * panL));     \
			mixer_fx_bus.mx[1][i] = bufferTool_satAdd32(                      \
					mixer_fx_bus.mx[1][i], (sample_mx_t)(sample * panR));     \
		} else {                                                              \
			mixer_fx_bus.mx[0][i] = bufferTool_satAdd32(                      \
					mixer_fx_bus.mx[0][i], (sample_mx_t)sample);              \
		}                                                                     \
	} while (0)

	switch(dest)
	{
	case MIXER_ROUTING_DAC1_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			MIXER_FX_SEND_SAMPLE();
			*outL2 = bufferTool_satAdd32(*outL2, (sample_mx_t)((float)sm * panL));
			outL2 += 2;
			*outR2 = bufferTool_satAdd32(*outR2, (sample_mx_t)((float)sm * panR));
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			MIXER_FX_SEND_SAMPLE();
			*outL = bufferTool_satAdd32(*outL, (sample_mx_t)((float)sm * panL));
			outL += 2;
			*outR = bufferTool_satAdd32(*outR, (sample_mx_t)((float)sm * panR));
			outR += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			MIXER_FX_SEND_SAMPLE();
			*outL2 = bufferTool_satAdd32(*outL2, sm);
			outL2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			MIXER_FX_SEND_SAMPLE();
			*outR2 = bufferTool_satAdd32(*outR2, sm);
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			MIXER_FX_SEND_SAMPLE();
			*outL = bufferTool_satAdd32(*outL, sm);
			outL += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)((float)data[i] * currentGain * 256.0f);
			MIXER_FX_SEND_SAMPLE();
			*outR = bufferTool_satAdd32(*outR, sm);
			outR += 2;
		}
		break;
	default:
		/* An unknown routing adds no dry signal (as the dry-only function's
		** switch falls through), but the send must still accumulate exactly
		** as mixer_addVoiceToFxBus() would. */
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
			MIXER_FX_SEND_SAMPLE();
		break;
	}
#undef MIXER_FX_SEND_SAMPLE
}

/*
 * A stereo voice's dry output (S095 P2, draft §5, C-D11).
 *
 * What:       for one pre-volume stereo block (dataL, dataR: the Colloid's
 *             left and right int16 blocks), the same per-sample law as
 *             mixer_addVoiceInt16ToOutput() for each side:
 *             - the gain ramp from lastGain to gain over the block;
 *             - smL = (sample_mx_t)(dataL x currentGain x 256) (S088 P1: the
 *               float gain and the x256 shift in one expression), and smR;
 *             - the stereo routes add smL x panL to the left bus and
 *               smR x panR to the right bus, with the mixer's own per-slot
 *               constant-power gains (squareRootLut[127 - pan],
 *               squareRootLut[pan]), exactly as for a mono voice: at the
 *               centre a stereo voice with L = R adds what a mono voice adds;
 *               towards an edge it acts as a balance;
 *             - a single-side route (DAC1_L ...) adds the mono sum
 *               (L + R) / 2 at unity, as a mono voice adds its block.
 * Why:        C-D11 (user): the voice's pan is the mixer's per-slot pan,
 *             applied to the stereo pair. A separate noinline function keeps
 *             the mono path and its inlined loops unchanged (the mixer gate,
 *             elf_p4_check: 0 grew).
 * Inputs:     dest (jack-resolved routing), panL/panR, dataL/dataR, gain,
 *             lastGain, the four interleaved output buses.
 * Outputs:    the output buses (saturating adds).
 * Accessors:  mixer_calcNextSampleBlock(), for a slot whose
 *             instrumentManager_slotRight() is not NULL and whose send is
 *             idle.
 * Affiliates: mixer_addVoiceInt16ToOutput() (the mono twin; with
 *             dataL == dataR the stereo routes give its result bit for bit:
 *             host law MX-ST); mixer_addVoiceStereoToOutputAndFx().
 */
static __attribute__((noinline)) void mixer_addVoiceStereoToOutput(uint8_t dest,
		const float panL,
		const float panR,
		const int16_t* dataL,
		const int16_t* dataR,
		const float gain,
		const float lastGain,
		sample_mx_t* outL,
		sample_mx_t* outR,
		sample_mx_t* outL2,
		sample_mx_t* outR2)
{
	uint8_t i;
	const float inv_size = 1.f / (OUTPUT_DMA_SIZE - 1.f);
	const float gain_delta = gain - lastGain;

/* The mono sum of one sample for a single-side route: (L + R) / 2. */
#define MIXER_STEREO_MONO(i) ((float)(((int32_t)dataL[i] + (int32_t)dataR[i]) >> 1))

	switch(dest)
	{
	case MIXER_ROUTING_DAC1_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t smL = (sample_mx_t)((float)dataL[i] * currentGain * 256.0f);
			const sample_mx_t smR = (sample_mx_t)((float)dataR[i] * currentGain * 256.0f);
			*outL2 = bufferTool_satAdd32(*outL2, (sample_mx_t)((float)smL * panL));
			outL2 += 2;
			*outR2 = bufferTool_satAdd32(*outR2, (sample_mx_t)((float)smR * panR));
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t smL = (sample_mx_t)((float)dataL[i] * currentGain * 256.0f);
			const sample_mx_t smR = (sample_mx_t)((float)dataR[i] * currentGain * 256.0f);
			*outL = bufferTool_satAdd32(*outL, (sample_mx_t)((float)smL * panL));
			outL += 2;
			*outR = bufferTool_satAdd32(*outR, (sample_mx_t)((float)smR * panR));
			outR += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)(MIXER_STEREO_MONO(i) * currentGain * 256.0f);
			*outL2 = bufferTool_satAdd32(*outL2, sm);
			outL2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)(MIXER_STEREO_MONO(i) * currentGain * 256.0f);
			*outR2 = bufferTool_satAdd32(*outR2, sm);
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)(MIXER_STEREO_MONO(i) * currentGain * 256.0f);
			*outL = bufferTool_satAdd32(*outL, sm);
			outL += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)(MIXER_STEREO_MONO(i) * currentGain * 256.0f);
			*outR = bufferTool_satAdd32(*outR, sm);
			outR += 2;
		}
		break;
	}
#undef MIXER_STEREO_MONO
}

/*
 * A stereo voice's dry output and FX send in one pass (S095 P2, draft §5).
 *
 * What:       the dry half of every sample exactly as
 *             mixer_addVoiceStereoToOutput(); the send half as
 *             mixer_addVoiceInt16ToOutputAndFx()'s, per side:
 *             - its own ramp from sendLastGain to sendGain;
 *             - a stereo-input Effect: L x send x panL into bus 0,
 *               R x send x panR into bus 1;
 *             - a mono-input Effect: (L + R) / 2 x send, unpanned, into
 *               bus 0 (as a mono voice's unpanned send).
 * Why:        the Colloid's stereo picture reaches the stereo-input Space
 *             Effects (S095 P1) intact; one read of each block. The Effect,
 *             its stopped-transport idle (effects_returnGain()) and its return
 *             are untouched: this only fills the FX bus.
 * Inputs:     as mixer_addVoiceStereoToOutput(), plus sendGain/sendLastGain
 *             and stereo (the live Effect's stereo-input flag).
 * Outputs:    the output buses and mixer_fx_bus.mx[0..1].
 * Accessors:  mixer_calcNextSampleBlock(), for a stereo slot when the send
 *             is active (fx_active and either send gain > 0: the existing
 *             condition).
 * Affiliates: mixer_addVoiceInt16ToOutputAndFx() (the mono twin; with
 *             dataL == dataR it gives the same dry result, and the same
 *             stereo-input send: host law MX-ST).
 */
static __attribute__((noinline)) void mixer_addVoiceStereoToOutputAndFx(uint8_t dest,
		const float panL,
		const float panR,
		const int16_t* dataL,
		const int16_t* dataR,
		const float gain,
		const float lastGain,
		const float sendGain,
		const float sendLastGain,
		const uint8_t stereo,
		sample_mx_t* outL,
		sample_mx_t* outR,
		sample_mx_t* outL2,
		sample_mx_t* outR2)
{
	uint8_t i;
	const float inv_size = 1.f / (OUTPUT_DMA_SIZE - 1.f);
	const float gain_delta = gain - lastGain;
	const float send_delta = sendGain - sendLastGain;

/* The mono sum of one sample: (L + R) / 2. */
#define MIXER_STEREO_MONO(i) ((float)(((int32_t)dataL[i] + (int32_t)dataR[i]) >> 1))
/* The send half of one sample. The stereo test is loop-invariant; GCC
** -Ofast unswitches it (as in the mono twin). */
#define MIXER_FX_SEND_STEREO_SAMPLE()                                         \
	do {                                                                      \
		const float sendCurrentGain = sendLastGain                            \
				+ ((float)i * inv_size * send_delta);                         \
		if (stereo) {                                                         \
			const float sl = (float)dataL[i] * sendCurrentGain * 256.0f;      \
			const float sr = (float)dataR[i] * sendCurrentGain * 256.0f;      \
			mixer_fx_bus.mx[0][i] = bufferTool_satAdd32(                      \
					mixer_fx_bus.mx[0][i], (sample_mx_t)(sl * panL));         \
			mixer_fx_bus.mx[1][i] = bufferTool_satAdd32(                      \
					mixer_fx_bus.mx[1][i], (sample_mx_t)(sr * panR));         \
		} else {                                                              \
			const float sm = MIXER_STEREO_MONO(i) * sendCurrentGain * 256.0f; \
			mixer_fx_bus.mx[0][i] = bufferTool_satAdd32(                      \
					mixer_fx_bus.mx[0][i], (sample_mx_t)sm);                  \
		}                                                                     \
	} while (0)

	switch(dest)
	{
	case MIXER_ROUTING_DAC1_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t smL = (sample_mx_t)((float)dataL[i] * currentGain * 256.0f);
			const sample_mx_t smR = (sample_mx_t)((float)dataR[i] * currentGain * 256.0f);
			MIXER_FX_SEND_STEREO_SAMPLE();
			*outL2 = bufferTool_satAdd32(*outL2, (sample_mx_t)((float)smL * panL));
			outL2 += 2;
			*outR2 = bufferTool_satAdd32(*outR2, (sample_mx_t)((float)smR * panR));
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_STEREO:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t smL = (sample_mx_t)((float)dataL[i] * currentGain * 256.0f);
			const sample_mx_t smR = (sample_mx_t)((float)dataR[i] * currentGain * 256.0f);
			MIXER_FX_SEND_STEREO_SAMPLE();
			*outL = bufferTool_satAdd32(*outL, (sample_mx_t)((float)smL * panL));
			outL += 2;
			*outR = bufferTool_satAdd32(*outR, (sample_mx_t)((float)smR * panR));
			outR += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)(MIXER_STEREO_MONO(i) * currentGain * 256.0f);
			MIXER_FX_SEND_STEREO_SAMPLE();
			*outL2 = bufferTool_satAdd32(*outL2, sm);
			outL2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC1_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)(MIXER_STEREO_MONO(i) * currentGain * 256.0f);
			MIXER_FX_SEND_STEREO_SAMPLE();
			*outR2 = bufferTool_satAdd32(*outR2, sm);
			outR2 += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_L:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)(MIXER_STEREO_MONO(i) * currentGain * 256.0f);
			MIXER_FX_SEND_STEREO_SAMPLE();
			*outL = bufferTool_satAdd32(*outL, sm);
			outL += 2;
		}
		break;
	case MIXER_ROUTING_DAC2_R:
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const float currentGain = lastGain + ((float)i * inv_size * gain_delta);
			const sample_mx_t sm = (sample_mx_t)(MIXER_STEREO_MONO(i) * currentGain * 256.0f);
			MIXER_FX_SEND_STEREO_SAMPLE();
			*outR = bufferTool_satAdd32(*outR, sm);
			outR += 2;
		}
		break;
	default:
		/* An unknown routing adds no dry signal, but the send still
		** accumulates (the mono twin's rule). */
		for(i=0;i<OUTPUT_DMA_SIZE;i++)
			MIXER_FX_SEND_STEREO_SAMPLE();
		break;
	}
#undef MIXER_FX_SEND_STEREO_SAMPLE
#undef MIXER_STEREO_MONO
}

/*
 * Convert one normalized Effect return sample, already multiplied by the
 * return scale, to the mixer's signed-24 representation (S101 P2 E1: was
 * mixer_floatToMx(value), which multiplied by 8,388,352 itself).
 *
 * Inputs: value = normalized float x 8,388,352 (1.0 normalized is int16 full
 * scale; mixer_addFxReturnToOutput() folds the scale into its ramps).
 * Output: saturated sample_mx_t with the same 8-bit fractional shift as
 * sampleMix_fromInt16(). The +-255 guard (normalized; +-2,139,029,760 here,
 * inside int32) contains Effect overshoot before the float-to-int conversion
 * and leaves the final output accumulation to satAdd32().
 * Affiliate: mixer_addFxReturnToOutput().
 */
static inline sample_mx_t mixer_floatToMxScaled(float value)
{
	if (value > 255.0f * 8388352.0f)
		value = 255.0f * 8388352.0f;
	else if (value < -255.0f * 8388352.0f)
		value = -255.0f * 8388352.0f;
	return (sample_mx_t)value;
}

/*
 * Apply, ramp, and route the processed FX return into the selected DAC bus.
 *
 * Inputs: jack-resolved destination, optional stereo return buffers, current
 * left/right return gains, and the four interleaved output buses. Stereo
 * destinations preserve both Effect channels; mono destinations sum stereo
 * returns at 0.5 per side and route mono returns from l. Output: saturated
 * sample_mx_t mix samples and updated two-channel return ramp origins.
 * Affiliate: mixer_calcNextSampleBlock().
 */
static void mixer_addFxReturnToOutput(uint8_t dest,
		const float *l,
		const float *r,
		float gainL,
		float gainR,
		sample_mx_t *outL,
		sample_mx_t *outR,
		sample_mx_t *outL2,
		sample_mx_t *outR2)
{
	sample_mx_t *mono = 0;
	sample_mx_t *stereoL = 0;
	sample_mx_t *stereoR = 0;
	uint8_t stereo_route = 0u;
	uint8_t i;
	const float inv_size = 1.f / (OUTPUT_DMA_SIZE - 1.f);
	/*
	 * S101 P2 E1 (S101_P2_REDUCTIONS.md §A.6b E1; S101_P2_IMPLEMENTATION.md
	 * §2.5): the return ramps' constants per block.
	 * What: both ramps carry the 8,388,352 scale of mixer_floatToMx()
	 * (lastK, dK), the sample index is a float count fi (exactly (float)i),
	 * and mixer_floatToMxScaled() clamps in the scaled domain (+-255 x
	 * 8,388,352). Why: the linked loop converted i to float and multiplied
	 * by 8,388,352 per channel per sample. 8,388,352 is not a power of two,
	 * so x (g x K) can differ from (x g) x K by one float rounding, at most
	 * one int16 LSB of the return (S1).
	 */
	const float lastKL = mixer_fx_return_last_gain[0] * 8388352.0f;
	const float lastKR = mixer_fx_return_last_gain[1] * 8388352.0f;
	const float deltaKL = (gainL - mixer_fx_return_last_gain[0]) * 8388352.0f;
	const float deltaKR = (gainR - mixer_fx_return_last_gain[1]) * 8388352.0f;
	float fi;

	switch (dest) {
	case MIXER_ROUTING_DAC1_STEREO:
		stereoL = outL2;
		stereoR = outR2;
		stereo_route = 1u;
		break;
	case MIXER_ROUTING_DAC2_STEREO:
		stereoL = outL;
		stereoR = outR;
		stereo_route = 1u;
		break;
	case MIXER_ROUTING_DAC1_L:
		mono = outL2;
		break;
	case MIXER_ROUTING_DAC1_R:
		mono = outR2;
		break;
	case MIXER_ROUTING_DAC2_L:
		mono = outL;
		break;
	case MIXER_ROUTING_DAC2_R:
		mono = outR;
		break;
	default:
		return;
	}

	for (i = 0u, fi = 0.0f; i < OUTPUT_DMA_SIZE; i++, fi += 1.0f) {
		const float currentL = lastKL + fi * inv_size * deltaKL;
		const float currentR = lastKR + fi * inv_size * deltaKR;
		if (stereo_route) {
			*stereoL = bufferTool_satAdd32(*stereoL,
					mixer_floatToMxScaled(l[i] * currentL));
			stereoL += 2;
			*stereoR = bufferTool_satAdd32(*stereoR,
					mixer_floatToMxScaled((r ? r[i] : l[i]) * currentR));
			stereoR += 2;
		} else {
			const float monoSample = r
					? (0.5f * (l[i] * currentL
							+ r[i] * currentR))
					: (l[i] * currentL);
			*mono = bufferTool_satAdd32(*mono, mixer_floatToMxScaled(monoSample));
			mono += 2;
		}
	}
	mixer_fx_return_last_gain[0] = gainL;
	mixer_fx_return_last_gain[1] = gainR;
}
//-----------------------------------------------------------------------
// Test Stub for Audio DMA
//-----------------------------------------------------------------------
// Sine generator state
// ----------------------------------------------------------------------- 
#define SINE_HZ   440.0f
#define SINE_AMP  16000
#define TWO_PI    6.28318530718f

static float sine_phase = 0.0f;
static const float sine_phase_inc = TWO_PI * SINE_HZ / 44108.0f;
void mixer_calcNextSampleBlockTest(sample_mx_t *output, sample_mx_t *output2)
{
    sample_mx_t sampleData[OUTPUT_DMA_SIZE];
    const uint8_t pos = 0;

    bufferTool_clearBuffer32(output,  OUTPUT_DMA_SIZE * 2);
    bufferTool_clearBuffer32(output2, OUTPUT_DMA_SIZE * 2);

    for (uint32_t i = 0; i < OUTPUT_DMA_SIZE; i++) {
        int16_t s = (int16_t)(sinf(sine_phase) * SINE_AMP);
        sine_phase += sine_phase_inc;
        if (sine_phase >= TWO_PI) sine_phase -= TWO_PI;
        sampleData[i] = sampleMix_fromInt16(s);
    }

    mixer_addDataToOutput(MIXER_ROUTING_DAC1_STEREO, 1.0f, 1.0f,
        sampleData, &output[pos], &output[pos+1], &output2[pos], &output2[pos+1]);
    mixer_addDataToOutput(MIXER_ROUTING_DAC2_STEREO, 1.0f, 1.0f,
        sampleData, &output[pos], &output[pos+1], &output2[pos], &output2[pos+1]);
}

// void mixer_calcNextSampleBlockTest(int16_t *output, int16_t *output2)
// {
//     for (uint32_t i = 0; i < OUTPUT_DMA_SIZE; i++) {
//         int16_t s = (int16_t)(sinf(sine_phase) * SINE_AMP);
//         sine_phase += sine_phase_inc;
//         if (sine_phase >= TWO_PI) sine_phase -= TWO_PI;
//         output [2*i + 0] = s;
//         output [2*i + 1] = s;
//         output2[2*i + 0] = s;
//         output2[2*i + 1] = s;
//     }
// }
//-----------------------------------------------------------------------
#if DEV_MODE_LOGGING
/*
 * Per-slot and per-section render cycle probe (S094 P2 §A/§12; DEV only).
 *
 * What:       DWT cycle counts per 32-frame block, attributed to every span
 *             of mixer_calcNextSampleBlock():
 *               per slot: block-rate work (filter recalc + calcSlotAsync)
 *                 and its render (calcSlotSyncBlock only);
 *               per section (mixer_probe_sec[], MIXER_PROBE_SEC_*): block
 *                 control up to the LFO dispatch, effects_service(), routing
 *                 and buffer set-up, the SRR decimators, the output/FX-send
 *                 adds, the Effect (bus conversion, process, return) and the
 *                 bus compressor;
 *               the whole block (average and maximum).
 *             Every MIXER_PROBE_WINDOW blocks it writes sixteen 'p' trace
 *             records and restarts: flags 0..5 = slot | runtime type << 3,
 *             value = block-rate average << 16 | render average (both
 *             saturated to 16 bits); flags 6 = whole-block average; flags 7
 *             = whole-block maximum; flags 6 | (section + 1) << 3 = that
 *             section's average; flags 6 | 8 << 3 = MPU region 0's RASR
 *             (which SRAM cache configuration ran). The whole block less
 *             the slots and
 *             sections is the probe's own overhead.
 *             S101 (S1, RAM approved by the user 2026-11-21: 84 B, logging
 *             builds only) adds per-block maxima and the span outside the
 *             mixer, fifteen more records per window:
 *               flags 6 | (9 + slot) << 3: that slot's largest block-rate
 *                 << 16 | largest render (each the largest single block's
 *                 sum, saturated to 16 bits);
 *               flags 6 | (16 + section) << 3: that section's largest block;
 *               flags 6 | 24 << 3 / 6 | 25 << 3: the average / largest block
 *                 of voiceControl_processPending() + seq_rampService()
 *                 (mixer_probeOutside(), measured in main.c).
 *             Each max word holds (this block's running sum << 16) | the
 *             window's maximum: the adds of a block (the slot's filter and
 *             async; six set-up, SRR and send-add spans) sum in the high
 *             half, and mixer_probeEnd() folds it into the low half at every
 *             block end. No call site in mixer_calcNextSampleBlock() changed:
 *             only the out-of-line bodies (S101: the mixer's loops stay).
 * Why:        the instruction-count model (S093) does not see flash wait
 *             states, cache misses or VDIV stalls; S094 P2 needs measured
 *             cycles per slot, and run 1 left a fifth of the block
 *             unattributed (user: hooks around the mixer and the Effect).
 * Inputs:     DWT_CYCCNT (enabled by audioCodec_initCycleCounter()).
 * Outputs:    AutosaveTrace records only; nothing on screen, no product
 *             state depends on them.
 * Cost:       94 B RAM, + 84 B since S101; ~30 out-of-line calls per block
 *             (noinline so LTO keeps them out of the inlined render loops),
 *             each now also a range test and a saturating add, and a 19-word
 *             fold per block in mixer_probeEnd() (after the block's own
 *             measurement).
 *             S101 P2 (Q-C9): the maxima (76 B, the range tests, the fold
 *             and records 6 | (9..22) << 3) compile only with
 *             MIXER_PROBE_MAX, off by default; they measured about 1.5k
 *             cycles a block inside the render.
 * Affiliates: AUTOSAVE_TRACE_STAGE_CPU_PROBE, decode_devlogs.py ('p').
 */
#define MIXER_PROBE_CYCCNT  (*(volatile uint32_t *)0xE0001004u)
#define MIXER_PROBE_WINDOW  2048u   /* blocks, about 1.5 s */
#define MIXER_PROBE_SEC_CTL    0u   /* itp count, modNode, velocity, LFO dispatch */
#define MIXER_PROBE_SEC_FXSVC  1u   /* effects_service() */
#define MIXER_PROBE_SEC_SETUP  2u   /* routing, buffer clears, slot-loop overhead */
#define MIXER_PROBE_SEC_SRR    3u   /* mixer_decimateBlock(), all slots */
#define MIXER_PROBE_SEC_MIX    4u   /* fader gains + dry/send adds, all slots */
#define MIXER_PROBE_SEC_FX     5u   /* bus convert, effects_process(), return */
#define MIXER_PROBE_SEC_COMP   6u   /* busComp_processBlock() */
#define MIXER_PROBE_SEC_COUNT  7u
static uint32_t mixer_probe_async[6];
static uint32_t mixer_probe_sync[6];
static uint32_t mixer_probe_sec[MIXER_PROBE_SEC_COUNT];
static uint32_t mixer_probe_total;
static uint32_t mixer_probe_max;
static uint32_t mixer_probe_start;
static uint32_t mixer_probe_last;
static uint16_t mixer_probe_blocks;
/* S101 (S1): the max words, (block sum << 16) | window max (48 + 28 B), and
 * the outside-mixer span's window sum and maximum (8 B).
 *
 * S101 P2 (Q-C9): the max words, their lookup, their fold and their records
 * compile only with MIXER_PROBE_MAX (config.h, off by default): they cost
 * about 1.5k cycles a block inside the render (S101_P2_REDUCTIONS.md §A.1b
 * item 7). The outside-mixer span stays with DEV_MODE_LOGGING: it is two
 * DWT reads per block, outside the mixer. */
#if MIXER_PROBE_MAX
static uint32_t mixer_probe_async_max[6];
static uint32_t mixer_probe_sync_max[6];
static uint32_t mixer_probe_sec_max[MIXER_PROBE_SEC_COUNT];
#endif
static uint32_t mixer_probe_outside_sum;
static uint32_t mixer_probe_outside_max;

static __attribute__((noinline)) void mixer_probeBegin(void)
{
	mixer_probe_start = MIXER_PROBE_CYCCNT;
	mixer_probe_last = mixer_probe_start;
}

#if MIXER_PROBE_MAX
/* S101: the max word that shadows one accumulator (by address: the call
 * sites pass only the accumulator), or NULL. */
static uint32_t *mixer_probeMaxWord(const uint32_t *acc)
{
	const uintptr_t a = (uintptr_t)acc;

	if (a - (uintptr_t)mixer_probe_async < sizeof(mixer_probe_async))
		return &mixer_probe_async_max[(a - (uintptr_t)mixer_probe_async) / 4u];
	if (a - (uintptr_t)mixer_probe_sync < sizeof(mixer_probe_sync))
		return &mixer_probe_sync_max[(a - (uintptr_t)mixer_probe_sync) / 4u];
	if (a - (uintptr_t)mixer_probe_sec < sizeof(mixer_probe_sec))
		return &mixer_probe_sec_max[(a - (uintptr_t)mixer_probe_sec) / 4u];
	return 0;
}
#endif

static __attribute__((noinline)) void mixer_probeAdd(uint32_t *acc)
{
	const uint32_t now = MIXER_PROBE_CYCCNT;
	const uint32_t d = now - mixer_probe_last;

	*acc += d;
	mixer_probe_last = now;
#if MIXER_PROBE_MAX
	/* S101: this block's running sum in the high half, saturated */
	{
		uint32_t *const mw = mixer_probeMaxWord(acc);

		if (mw) {
			uint32_t s = (*mw >> 16) + d;

			s = (s > 0xFFFFu) ? 0xFFFFu : s;
			*mw = (s << 16) | (*mw & 0xFFFFu);
		}
	}
#endif
}

#if MIXER_PROBE_MAX
/* S101: fold each word's block sum into its window maximum, clear the sum. */
static void mixer_probeFold(uint32_t *mw, const uint32_t n)
{
	for (uint32_t i = 0u; i < n; i++) {
		const uint32_t s = mw[i] >> 16;
		const uint32_t m = mw[i] & 0xFFFFu;

		mw[i] = (s > m) ? s : m;
	}
}
#endif

uint32_t mixer_probeNow(void)
{
	return MIXER_PROBE_CYCCNT;
}

void mixer_probeOutside(const uint32_t start)
{
	const uint32_t d = MIXER_PROBE_CYCCNT - start;

	mixer_probe_outside_sum += d;
	if (d > mixer_probe_outside_max)
		mixer_probe_outside_max = d;
}

static uint16_t mixer_probeAvg16(uint32_t sum)
{
	sum /= MIXER_PROBE_WINDOW;
	return (uint16_t)((sum > 0xFFFFu) ? 0xFFFFu : sum);
}

static __attribute__((noinline)) void mixer_probeEnd(void)
{
	const uint32_t block = MIXER_PROBE_CYCCNT - mixer_probe_start;

	mixer_probe_total += block;
	if (block > mixer_probe_max)
		mixer_probe_max = block;
#if MIXER_PROBE_MAX
	mixer_probeFold(mixer_probe_async_max, 6u);
	mixer_probeFold(mixer_probe_sync_max, 6u);
	mixer_probeFold(mixer_probe_sec_max, MIXER_PROBE_SEC_COUNT);
#endif
	if (++mixer_probe_blocks < MIXER_PROBE_WINDOW)
		return;
	for (uint8_t slot = 0u; slot < 6u; slot++) {
		autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE,
				(uint8_t)(slot | ((uint8_t)instrumentManager_runtimeType(slot) << 3)),
				((uint32_t)mixer_probeAvg16(mixer_probe_async[slot]) << 16)
				| mixer_probeAvg16(mixer_probe_sync[slot]));
		mixer_probe_async[slot] = 0u;
		mixer_probe_sync[slot] = 0u;
	}
	autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE, 6u,
			mixer_probe_total / MIXER_PROBE_WINDOW);
	autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE, 7u, mixer_probe_max);
	for (uint8_t sec = 0u; sec < MIXER_PROBE_SEC_COUNT; sec++) {
		autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE,
				(uint8_t)(6u | ((sec + 1u) << 3)),
				mixer_probe_sec[sec] / MIXER_PROBE_WINDOW);
		mixer_probe_sec[sec] = 0u;
	}
	/* Configuration witness: MPU region 0 (all SRAM) RASR; bit 18 (S) set
	 * means the M7 D-cache treats SRAM as non-cacheable (CACR.SIWT = 0). */
	*(volatile uint32_t *)0xE000ED98u = 0u;                 /* MPU_RNR */
	autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE, (uint8_t)(6u | (8u << 3)),
			*(volatile uint32_t *)0xE000EDA0u);                 /* MPU_RASR */
	/* S101 (S1): the maxima (MIXER_PROBE_MAX only, S101 P2) and the
	 * outside-mixer span, then restart them */
#if MIXER_PROBE_MAX
	for (uint8_t slot = 0u; slot < 6u; slot++) {
		autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE,
				(uint8_t)(6u | ((9u + slot) << 3)),
				(mixer_probe_async_max[slot] << 16) | mixer_probe_sync_max[slot]);
		mixer_probe_async_max[slot] = 0u;
		mixer_probe_sync_max[slot] = 0u;
	}
	for (uint8_t sec = 0u; sec < MIXER_PROBE_SEC_COUNT; sec++) {
		autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE,
				(uint8_t)(6u | ((16u + sec) << 3)), mixer_probe_sec_max[sec]);
		mixer_probe_sec_max[sec] = 0u;
	}
#endif
	autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE, (uint8_t)(6u | (24u << 3)),
			mixer_probe_outside_sum / MIXER_PROBE_WINDOW);
	autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE, (uint8_t)(6u | (25u << 3)),
			mixer_probe_outside_max);
	/*
	 * S108 P0: TIM3's longest execution in the window (code 29), read and
	 * cleared from sequencerTimer.c; the device gate for the -Os UI sources
	 * reachable from TIM3 (Makefile UI_OS).
	 */
	autosaveTrace_record(AUTOSAVE_TRACE_STAGE_CPU_PROBE, (uint8_t)(6u | (29u << 3)),
			sequencerTimer_probeTakeMax());
	mixer_probe_outside_sum = 0u;
	mixer_probe_outside_max = 0u;
	mixer_probe_total = 0u;
	mixer_probe_max = 0u;
	mixer_probe_blocks = 0u;
}
#define MIXER_PROBE_SEC(sec) mixer_probeAdd(&mixer_probe_sec[MIXER_PROBE_SEC_##sec])
#define MIXER_PROBE(call) call
#else
#define MIXER_PROBE(call) ((void)0)
#endif
void mixer_calcNextSampleBlock(sample_mx_t* output,sample_mx_t* output2)
{
	MIXER_PROBE(mixer_probeBegin());

	/*
	 * itp crossfade slot accounting (S088 P0 §3 Layer 3b).
	 *
	 * What:       counts the itp crossfades that are active for this block
	 *             across the six render slots and hands the count to
	 *             modNode_resetTargets(); that call reserves last block's
	 *             wavetable grants plus these fades, so modNode_interpClaim()
	 *             cannot give a fade's slot to a wavetable blend.
	 * Why:        the two interpolation slots are shared between wtb frame
	 *             blending and itp crossfades (S088 P0 §1.3). Priority per
	 *             block: ongoing itp (never cut), wavetable blending, new itp.
	 *             Two fades already fill the budget, so wtb steps (inaudible for
	 *             the 3 ms, R5).
	 * Inputs:     the six slots' snapshot.active flags through
	 *             instrumentManager_activeItpFadeCount().
	 * Outputs:    modNode_itpReserved, consumed by modNode_resetTargets().
	 * Cost:       six type reads per block (control rate, outside the inner
	 *             sample loops).
	 * Accessors:  this block-start sequence.
	 * Affiliates: modNode_setItpReserved(), modNode_resetTargets(),
	 *             OSC_WAVE_INTERP_MAX_ACTIVE.
	 */
	modNode_setItpReserved(instrumentManager_activeItpFadeCount());
	/*
	 * The slot control: target restores, velocity re-apply, LFO dispatch
	 * (S101 P2 A1: staggered).
	 *
	 * What:       modNode_controlBlock() replaces modNode_resetTargets() +
	 *             modNode_reassignVeloMod() + instrumentManager_
	 *             dispatchRuntimeLfos(): the interpolation-slot accounting
	 *             every block; the restores, the velocity re-apply and the LFO
	 *             dispatch (with the blocks they owe) every other block, all
	 *             six slots together; in between only the modulators whose
	 *             target an ordinary write refreshed.
	 * Why:        S101_P2_REDUCTIONS.md §A.3 A1: the control measured 7.0k
	 *             cycles a block; its per-slot part now runs once per 1.45 ms.
	 *             The LFOs, filters and async voice state still update on
	 *             whichever engine instance is loaded into each slot
	 *             (InstrumentManager owns the instrument-to-runtime selection).
	 */
	modNode_controlBlock();
	MIXER_PROBE(MIXER_PROBE_SEC(CTL));
	for(uint8_t slot=0u; slot<6u; slot++)
	{
		instrumentManager_recalcSlotFilter(slot);
		MIXER_PROBE(mixer_probeAdd(&mixer_probe_async[slot]));
	}
	for(uint8_t slot=0u; slot<6u; slot++)
	{
		instrumentManager_calcSlotAsync(slot);
		MIXER_PROBE(mixer_probeAdd(&mixer_probe_async[slot]));
	}

	/*
	 * Resolve the active Scene Effect before this block is rendered.
	 *
	 * Inputs: retained normal/Morph images and the active Scene Effect type.
	 * Output: common runtime values and type DSP state are current for the
	 * common runtime values and type DSP state are current for the send/process/
	 * return path below. The active registry row supplies the live I/O shape;
	 * EffectsManager owns type handoff and parameter resolution.
	 */
	effects_service();
	MIXER_PROBE(MIXER_PROBE_SEC(FXSVC));

	//calculate trigger io phase
	// TODO DSP_PORT
	// trigger_tickPhaseCounter();

	//an array to store intermediate voice samples
	//befor output distribution
	int16_t sampleData[OUTPUT_DMA_SIZE];
	uint8_t effectiveRouting[6];

	const uint8_t pos = 0;
	/* Snapshot jack-dependent routing once per 32-frame block. The cached
	** PD/PB detect inputs can change asynchronously, but per-sample routing
	** checks are unnecessary and costlier than one block-level decision. */
	for(uint8_t i=0;i<6;i++)
		effectiveRouting[i] = mixer_checkOutJackAvailable(mixer_audioRouting[i]);

	bufferTool_clearBuffer32(output,OUTPUT_DMA_SIZE*2);
	bufferTool_clearBuffer32(output2,OUTPUT_DMA_SIZE*2);

	/*
	 * Snapshot Effect I/O and return routing once per render block.
	 *
	 * Inputs: EffectsManager's active type flags/common runtime and cached jack
	 * detection. Output: an optional cleared two-channel FX bus and one stable
	 * resolved destination for the processed return. When the type is off, the
	 * bus is left untouched and no Effect work is performed. Affiliates:
	 * mixer_addVoiceInt16ToOutputAndFx(), effects_process(), and
	 * mixer_addFxReturnToOutput().
	 */
	const uint8_t fx_io = effects_activeIoFlags();
	const uint8_t fx_stereo_in = (uint8_t)((fx_io & EFFECT_IO_STEREO_IN) != 0u);
	const uint8_t fx_active = (uint8_t)(fx_io != 0u);
	const uint8_t fx_scene = scene_getActiveIndex();
	const effects_common_runtime_t *fx_common = effects_commonRuntime();
	const uint8_t fx_route = mixer_checkOutJackAvailable(fx_common->route);
	if (fx_active)
		bufferTool_clearBuffer32(&mixer_fx_bus.mx[0][0], OUTPUT_DMA_SIZE * 2);

	// //---------------------------------------
	// // TEST BLOCK - Calc and add test sine tone
	// for (uint32_t i = 0; i < OUTPUT_DMA_SIZE; i++) {
    //     int16_t s = (int16_t)(sinf(sine_phase) * SINE_AMP);
    //     sine_phase += sine_phase_inc;
    //     if (sine_phase >= TWO_PI) sine_phase -= TWO_PI;
    //     sampleData[i] = s;
    // }
    // mixer_addDataToOutput(MIXER_ROUTING_DAC1_STEREO, 1.0f, 1.0f,
    //     sampleData, &output[pos], &output[pos+1], &output2[pos], &output2[pos+1]);
    // mixer_addDataToOutput(MIXER_ROUTING_DAC2_STEREO, 1.0f, 1.0f,
    //     sampleData, &output[pos], &output[pos+1], &output2[pos], &output2[pos+1]);
	// // END TEST BLOCK
	// //----------------------------------------


	/*
	 * Render each storage slot with its loaded instrument type.
	 *
	 * Inputs: slot index chooses SceneData/instrument runtime through
	 * InstrumentManager; mixer state chooses routing, decimation (when the
	 * slot's chain includes it), channel
	 * volume, pan tables, and the combined slider x volume gain ramp. Output:
	 * each slot contributes one mono block to
	 * the routed stereo output pair. This replaces the fixed sequence of three
	 * drums, one snare, one cymbal, and one hihat without changing mixer-owned
	 * output behavior.
	 */
	for(uint8_t slot=0u; slot<6u; slot++)
	{
		uint8_t pan;
		const int16_t *right;   /* S095 P2: a stereo voice's right block, or NULL */
		float voiceGain;
		float sendGain;
		MIXER_PROBE(MIXER_PROBE_SEC(SETUP));
		instrumentManager_calcSlotSyncBlock(slot, sampleData, OUTPUT_DMA_SIZE);
		MIXER_PROBE(mixer_probeAdd(&mixer_probe_sync[slot]));
		/*
		 * S089 P0: SRR runs only when the slot's instrument chain includes it
		 * (instrumentManager_slotUsesSrr(); off by default, on for the four
		 * types' default chain). Decided by type/chain only, never by the
		 * srt value, so the worst case stays constant.
		 */
		if (instrumentManager_slotUsesSrr(slot))
		{
			mixer_decimateBlock(slot,sampleData);
			MIXER_PROBE(MIXER_PROBE_SEC(SRR));
		}
		/*
		 * sampleData is the pre-volume voice block (decimated when the chain
		 * includes SRR). The fader mode
		 * creates parallel dry/send gains: PRE scales both, POST scales only the
		 * dry mix, and FX scales only the send. The send tap is accumulated before
		 * channel volume, while the normal output keeps the combined voice ramp.
		 */
		/*
		 * S077 P2 §3.5: the per-voice FX send and fader mode resolve through the
		 * track's played Scene, which may differ from the global active Scene.
		 * The bus compressor remains scene-global and stays on fx_scene.
		 */
		mixer_faderGains(slot, preset_getSlotPlayedScene(slot),
				&voiceGain, &sendGain);
		pan = instrumentManager_runtimePan(slot);
		/*
		 * S095 P2: a stereo engine (the Colloid) leaves its right block in
		 * the voice; NULL for every mono type, whose path below is unchanged.
		 * One pointer test per slot per block.
		 */
		right = instrumentManager_slotRight(slot);
		/*
		 * One-pass dry + send when the send is active (S073 Step 5).
		 *
		 * What:       with an active send (the existing condition, kept by
		 *             user decision), the combined function produces the dry
		 *             output and the FX bus contribution in one read of
		 *             sampleData. Otherwise the dry-only function runs as
		 *             before.
		 * Why:        audit F5; S0 (see the combined function's contract).
		 * Inputs:     the per-slot gains, pan and routing resolved above.
		 * Outputs:    the output buses and mixer_fx_bus; the last-gain
		 *             updates below are unchanged and still run every block.
		 * Accessors:  this loop.
		 * Affiliates: mixer_addVoiceInt16ToOutputAndFx(),
		 *             mixer_addVoiceInt16ToOutput(); the send-only
		 *             mixer_addVoiceToFxBus() was removed in this step.
		 */
		if (right) {
			/*
			 * S095 P2 (draft §5, C-D11): the stereo dry path, and the stereo
			 * send under the same condition as the mono path's; the mixer's
			 * per-slot pan gains apply to the left and right blocks.
			 */
			if (fx_active && (sendGain > 0.0f || mixer_send_last_gain[slot] > 0.0f))
				mixer_addVoiceStereoToOutputAndFx(effectiveRouting[slot],
						squareRootLut[127-pan], squareRootLut[pan],
						sampleData, right, voiceGain, mixer_voice_last_gain[slot],
						sendGain, mixer_send_last_gain[slot], fx_stereo_in,
						&output[pos],&output[pos+1],&output2[pos],&output2[pos+1]);
			else
				mixer_addVoiceStereoToOutput(effectiveRouting[slot],
						squareRootLut[127-pan], squareRootLut[pan],
						sampleData, right, voiceGain, mixer_voice_last_gain[slot],
						&output[pos],&output[pos+1],&output2[pos],&output2[pos+1]);
		} else if (fx_active && (sendGain > 0.0f || mixer_send_last_gain[slot] > 0.0f))
			mixer_addVoiceInt16ToOutputAndFx(effectiveRouting[slot],
					squareRootLut[127-pan], squareRootLut[pan],
					sampleData, voiceGain, mixer_voice_last_gain[slot],
					sendGain, mixer_send_last_gain[slot], fx_stereo_in,
					&output[pos],&output[pos+1],&output2[pos],&output2[pos+1]);
		else
			mixer_addVoiceInt16ToOutput(effectiveRouting[slot],
					squareRootLut[127-pan], squareRootLut[pan],
					sampleData, voiceGain, mixer_voice_last_gain[slot],
					&output[pos],&output[pos+1],&output2[pos],&output2[pos+1]);
		mixer_voice_last_gain[slot] = voiceGain;
		mixer_send_last_gain[slot] = sendGain;
		MIXER_PROBE(MIXER_PROBE_SEC(MIX));
	}

	if (fx_active) {
		/*
		 * Convert the accumulated signed-24 bus in place, process one normalized
		 * block, then return the Effect through its live Scene route. A mono-input
		 * type has only l input; a mono-input/stereo-output type receives a zeroed
		 * r output channel so its process callback can write the second return.
		 */
		const uint8_t fx_stereo_out =
				(uint8_t)((fx_io & EFFECT_IO_STEREO_OUT) != 0u);
		const uint8_t fx_channels_in = fx_stereo_in ? 2u : 1u;
		const float inv_mx = 1.0f / 8388352.0f;
		const float fx_level = fx_common->level;
		const uint8_t fx_pan = fx_common->pan;
		fx_share_t share;
		effect_io_t io;
		float gainL;
		float gainR;

		for (uint8_t i = 0u; i < OUTPUT_DMA_SIZE; i++) {
			mixer_fx_bus.f[0][i] = (float)mixer_fx_bus.mx[0][i] * inv_mx;
			mixer_fx_bus.f[1][i] = (float)mixer_fx_bus.mx[1][i] * inv_mx;
		}
		if (!fx_stereo_in && fx_stereo_out)
			for (uint8_t i = 0u; i < OUTPUT_DMA_SIZE; i++)
				mixer_fx_bus.f[1][i] = 0.0f;

		fxbuf_effectShare(&share);
		io.l = mixer_fx_bus.f[0];
		io.r = (fx_stereo_in || fx_stereo_out) ? mixer_fx_bus.f[1] : 0;
		io.frames = OUTPUT_DMA_SIZE;
		io.channels = fx_channels_in;
		io.share = &share;
		effects_process(&io);

		/*
		 * Effect return pan (S075 F2-E, user decision F2-Q4).
		 *
		 * What: stereo output uses a balance law centred on stored 63: at 63
		 * both sides are unity, 0 silences the right side, and 127 silences the
		 * left side. Mono output keeps its existing constant-power law. Inputs:
		 * fx_pan 0..127 and fx_level. Outputs: gainL/gainR.
		 */
		/* S095 P1: the stopped-transport idle ramps the return (§S18). */
		const float fx_idle = effects_returnGain();

		if (fx_stereo_out) {
			gainL = fx_level * ((fx_pan <= 63u) ? 1.0f
					: (float)(127u - fx_pan) / 64.0f);
			gainR = fx_level * ((fx_pan >= 63u) ? 1.0f
					: (float)fx_pan / 63.0f);
		} else {
			gainL = fx_level * squareRootLut[127u - fx_pan];
			gainR = fx_level * squareRootLut[fx_pan];
		}
		gainL *= fx_idle;
		gainR *= fx_idle;
		mixer_addFxReturnToOutput(fx_route, mixer_fx_bus.f[0],
				fx_stereo_out ? mixer_fx_bus.f[1] : 0,
				gainL, gainR, &output[pos], &output[pos+1],
				&output2[pos], &output2[pos+1]);
	} else {
		/*
		 * Reset the FX return ramp origin while no Effect runs (S072 debt 8,
		 * closed in S074).
		 *
		 * What: holds both return gains' previous-block origin at 0 on every
		 * `off` block. Why: mixer_addFxReturnToOutput() ramps from
		 * mixer_fx_return_last_gain[] to the new gains. While `off` it is
		 * not called, so the origin kept the last active Effect's gains, and a
		 * type that outputs on its first block after init (CrumpBit's AC
		 * coupled 8-bit output is never silent) started from those stale gains,
		 * a click. From 0 the return fades in over one block. Cost: two stores
		 * per `off` block, unconditional. Inputs: fx_active == 0. Output:
		 * mixer_fx_return_last_gain[0..1] = 0. Affiliates:
		 * mixer_addFxReturnToOutput(), effects_activeIoFlags(),
		 * EFFECTS_MODULES_DSP_REFERENCE.md §3.3 item 2.
		 */
		mixer_fx_return_last_gain[0] = 0.0f;
		mixer_fx_return_last_gain[1] = 0.0f;
	}
	MIXER_PROBE(MIXER_PROBE_SEC(FX));

	/*
	 * Master bus compressor (S074), after all voices and the FX return.
	 *
	 * Mapping: St1 = DAC1 = output2 (MAIN/headphones); St2 = DAC2 = output
	 * (OUT2). No jack fallback is applied: the compressor stays on the Scene's
	 * selected physical pair. Cost is zero while cmp is off.
	 * Inputs: both summed output buffers and the active Scene snapshot.
	 * Output: only the selected buffer is compressed in place.
	 * Affiliate: BusCompressor.h and voiceControl_triggerNow().
	 */
	busComp_processBlock(&output2[pos], &output[pos], fx_scene);
	MIXER_PROBE(MIXER_PROBE_SEC(COMP));
	MIXER_PROBE(mixer_probeEnd());
}
