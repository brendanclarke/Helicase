/*
 * AlkalineVoice.c - the Alkaline (TB-303) voice engine (S093 P0, P3, P8;
 * S094 P1/P4: pwm and the Tri wave; S099 P1: the chopped wave R-S (REx until S099 P2)
 * (mode 5)).
 * See AlkalineVoice.h. Behaviour: S092_P6_DSP_EQUATIONS.md §4.6 and the
 * validated pattern driver tools/alkaline/validate.py dsp_pattern().
 */
#include <math.h>
#include "AlkalineVoice.h"
#include "AlkalineTables.h"
#include "AlkalinePostTables.h"   /* S094 P1 S4: overdrive, tone, A3 drive */
#include "oscPwmTables.h"         /* S094 P1 S5: the pwm level table */
#include "wavetable.h"
#include "MidiPitch.h"
#include "modulationNode.h"     /* S093 P4: velocityModulators[], modNode_updateValue() */
#include "InstrumentManager.h"  /* S093 P4: instrumentManager_applyVelocityModulationTarget() */

/* slide lag: tau = 100 k x 0.22 uF = 22 ms (S092 P0 A9); kept per block */
#define ALK_SLIDE_KEEP   0.967561f      /* e^(-0.7255 ms / 22 ms) */
/* VCO -> volts at S1 (S092 P6 §3.6): sawTable ramps +-32,625 LSB for the
 * 303 saw's 5.35 V; the square table carries ALK_SQR_SCALE_V. */
#define ALK_SAW_SCALE_V  (2.675f / 32625.0f)
#define ALK_V561         3.263f

/* S093 P8: a wavetable row enters the ladder at the saw's scale: a
 * full-scale frame (+-32,767 LSB) swings as far as the stock saw (+-32,625
 * LSB = the 303 saw's 5.35 V), times the block's drive */
#define ALK_WTB_SCALE_V  ALK_SAW_SCALE_V

/*
 * The pwm pulse's input scale (S094 P1 S5, plan finding 3).
 *
 * What:       volts per LSB of the two-read pulse under Sqr: the saw's scale
 *             x 1.40.
 * Why:        the 303 square (alkSqrTable, ALK_SQR_SCALE_V) is tilted and
 *             carries more RMS than a flat pulse of the same peak: measured
 *             on rows 3 and 5, square 3.74 / 3.86 V RMS against the saw
 *             difference's 2.66 / 2.69 V, ratio 1.41 / 1.43 (1.09 on row 1).
 *             1.40 makes pos 0 under pwm (S094 P4; pos 64 under the S094 P1
 *             law) about as loud as Sqr under wav into the ladder. Saw under
 *             pwm keeps the saw's own scale (its sum at pos 0 is the
 *             octave-up saw at the same peak).
 * Accessors:  alk_renderPwm().
 */
#define ALK_PWM_SQR_SCALE_V  (ALK_SAW_SCALE_V * 1.40f)

/*
 * The triangle's input scale (S094 P4).
 *
 * What:       volts per LSB into the ladder for Tri (typ wav and pwm): the
 *             saw's scale x the RMS ratio, so a full-scale Tri drives the
 *             ladder as hard as the Saw does. The triangle's RMS is
 *             1/sqrt(3) of its peak, the saw's own, so the factor is 1.0;
 *             confirmed on the ladder input by AL-PW (Tri against Saw at
 *             the same octave row, within 0.5 dB; S094 P4 S9). The voice's
 *             own RMS is not the measure: the ladder colours the two
 *             spectra differently (measured at the golden knobs: +1.1 dB at
 *             Res 0, -5.7 dB at Res 0.75, the saw exciting the resonance
 *             more), and compensating for that would overdrive Tri at low
 *             resonance and high drive.
 * Why:        the drive, the overdrive and the ladder's own nonlinearity
 *             react to level; a matched RMS keeps every wave's knob ranges
 *             alike (as ALK_PWM_SQR_SCALE_V did for the pulse).
 * Accessors:  alk_renderWav(), alk_renderPwm().
 */
#define ALK_TRI_SCALE_V  (ALK_SAW_SCALE_V * 1.0f)

/*
 * The silent row (S093 P8).
 *
 * What:       one 1,024-point int16 row of zeros in flash (2,048 B).
 * Why:        typ wtb with no wavetable installed still runs its ladder (the
 *             resonance and the network ring out as on a rest): the bind
 *             points at this row as a one-frame table, so the table loop
 *             plays silence with no branch and no other loop.
 * Accessors:  alk_wtbBind().
 */
static const int16_t alk_zeroRow[WAVETABLE_ROW_POINTS] = { 0 };

/*
 * pos -> the frame position of a table (S093 P8 revision 3).
 *
 * What:       pos x (frames - 1) / 127 as a float, for pos 0..127: pos 0 is
 *             frame 0, pos 127 the last frame, and the values between fall
 *             between frames (pos 32 of a 5-frame table is 1.008: just past
 *             frame 1). 0 for a one-frame table.
 * Why:        revision 3 blends frames, so the position stays fractional
 *             (Drum's osc_wtbFramePos(): S087 impl. §11 F8, the frame index
 *             must not be rounded or no in-between frame is heard). The
 *             1/127 is a constant: a multiply, never a VDIV.
 * Inputs:     pos (osc.position & 127), frames (1..128).
 * Outputs:    the frame position, 0.0 .. frames - 1.
 * Accessors:  alk_wtbBind(), alk_wtbTrigger(), alk_renderWtb().
 */
static inline float alk_wtbFramePos(const uint32_t pos, const uint32_t frames)
{
	return (float)pos * (float)(frames - 1u) * (1.0f / 127.0f);
}

/*
 * Bind the wavetable (S093 P8).
 *
 * What:       records the key (ALK_BIND_WTB, the table = osc.waveform
 *             clamped to the last table, the catalogue generation), then
 *             sampleCacheSize = the table's frame count, sampleCacheData =
 *             the table's first 1,024-point row (sampleMemory_wavetableRows();
 *             frame f is at + f x 1,024) and waveInterpFrac = pos's frame
 *             position (revision 3: a new table starts at its pos, no glide
 *             from the old table's position). With no table installed:
 *             alk_zeroRow as a one-frame table (position 0).
 * Why:        S093 P8 §7: the Alkaline's own bind replaces Drum's
 *             osc_userBind() (a generic dispatch and the increment every
 *             block, P7 F3); it runs only when the key changes, has no
 *             division by a variable and no 64-bit operation. noinline keeps
 *             its registers out of the async's wav path; the cost gate counts
 *             it as if it ran every block.
 * Inputs:     voice->osc (waveform, position).
 * Outputs:    osc.sampleCacheLooped, sampleCacheIndex, sampleCacheGeneration,
 *             sampleCacheSize, sampleCacheData, waveInterpFrac.
 * Accessors:  alk_wtbControl() (the async), alk_wtbTrigger().
 * Affiliates: ALK_BIND_*; alk_wtbKeyChanged(); SampleMemory.h
 *             sampleMemory_wavetableEntry(), sampleMemory_wavetableRows().
 */
static __attribute__((noinline)) void alk_wtbBind(AlkalineVoice *voice)
{
	OscInfo *const osc = &voice->osc;
	const uint8_t count = sampleMemory_getNumWavetables();
	/* the table: the wav byte, clamped to the last one (0 with none) */
	const uint8_t index = (osc->waveform < count) ? osc->waveform
	                    : (uint8_t)(count ? count - 1u : 0u);
	const wavetable_catalogue_entry_t *e = sampleMemory_wavetableEntry(index);
	/* frames of the bound source: the table's, or 1 for the zero row */
	const uint32_t frames = e ? e->frame_count : 1u;

	osc->sampleCacheLooped = ALK_BIND_WTB;
	osc->sampleCacheIndex = index;
	osc->sampleCacheGeneration = sampleMemory_getGeneration();
	osc->sampleCacheSize = frames;
	/* revision 3: the table's first row; the render picks the frame pair
	 * (base + p x 1,024) from the position every block */
	osc->sampleCacheData = e ? sampleMemory_wavetableRows(e) : alk_zeroRow;
	/* the position jumps to pos's: a new table has no position to glide from */
	osc->waveInterpFrac = alk_wtbFramePos((uint32_t)(osc->position & 127u), frames);
}

/*
 * Whether the bound table no longer matches the voice (S093 P8).
 *
 * What:       1 when nothing is bound (ALK_BIND_NONE after a typ switch or a
 *             slot reset), the table (osc.waveform against the bound, clamped
 *             index) or the catalogue generation (an install since the bind)
 *             differ.
 * Why:        the bind runs on a change only. A waveform past the last table
 *             (a stored value after an install with fewer tables) never equals
 *             the clamped index, so it rebinds every block: the worst case the
 *             cost gate already counts, and the position then jumps to pos
 *             every block instead of gliding.
 * Accessors:  alk_wtbControl(), alk_wtbTrigger().
 */
static inline uint8_t alk_wtbKeyChanged(const OscInfo *osc)
{
	return (uint8_t)(osc->sampleCacheLooped != ALK_BIND_WTB ||
	                 osc->waveform != osc->sampleCacheIndex ||
	                 sampleMemory_getGeneration() != osc->sampleCacheGeneration);
}

/*
 * A non-legato note under typ wtb (S093 P8).
 *
 * What:       binds first when the key changed (a table chosen on this step
 *             by automation drains before the trigger), then sets the frame
 *             position to pos's at once (revision 3: the fractional position;
 *             the render blends from there). The phase runs on: the 303's VCO
 *             is free-running, and under wtb pos is the frame, not the start
 *             phase (P6's pos reset is the wav rule).
 * Why:        P8 D4: pos on wtb is the frame; a note starts on its position
 *             rather than gliding toward it. A legato note does not come
 *             here, so a slide keeps gliding.
 * Inputs:     voice->osc (position, the bind).
 * Outputs:    osc.waveInterpFrac.
 * Accessors:  Alkaline_triggerVoice() (main loop: voiceControl_processPending(),
 *             not the voice's per-block cost).
 */
static void alk_wtbTrigger(AlkalineVoice *voice)
{
	OscInfo *const osc = &voice->osc;

	if (alk_wtbKeyChanged(osc))
		alk_wtbBind(voice);
	osc->waveInterpFrac = alk_wtbFramePos((uint32_t)(osc->position & 127u),
	                                      osc->sampleCacheSize);
}

/*
 * The per-block control of typ wtb (S093 P8 §7).
 *
 * What:       binds when the key changed; phaseInc by osc_setTableFreq(),
 *             the stock waves' cycle law (a row is 1,024 points, 2^32 per
 *             cycle; the octave index it also sets is not used by a row);
 *             then (revision 3) claims an interpolation slot for this block
 *             when the table has two frames or more, and records the grant
 *             in voice->wtbSlot. The frame glide itself runs in the render
 *             (alk_renderWtb()).
 * Why:        the replacement for Drum's per-block typed path (P7 measured
 *             +670 per block): one key compare and the frequency.
 *             The claim is here, in the async, because the async runs after
 *             modNode_resetTargets() opened this block's slots (mixer.c, the
 *             resetTargets call before the calcSlotAsync loop) and before
 *             every sync render; and because a claim in the sync render moved
 *             two mixer hot loops by +1 (S093 P8 reassessment §14.1: bisected
 *             to the claim's global writes in the render). Claims are sticky
 *             (S087 A8): a voice that held a slot last block keeps it, so the
 *             blend does not flip on and off. A one-frame table (or no table:
 *             the zero row) has nothing to blend and never claims.
 * Inputs:     voice->osc (waveform, position, freq, pitchMod, modNodeValue,
 *             interpStamp, the bind); the global interpolation setting and
 *             slot counters (modulationNode.c).
 * Outputs:    osc.phaseInc, osc.tableOffset (unused), osc.interpStamp (a
 *             grant), voice->wtbSlot; the bind.
 * Accessors:  Alkaline_calcVoiceAsync().
 * Affiliates: modNode_interpClaim(), OSC_WAVE_INTERP_MAX_ACTIVE (2 slots,
 *             shared with Drum/Snare/Cymbal/HiHat wavetables and the itp
 *             fades); alk_renderWtb().
 */
static inline void alk_wtbControl(AlkalineVoice *voice)
{
	OscInfo *const osc = &voice->osc;

	if (alk_wtbKeyChanged(osc))
		alk_wtbBind(voice);
	osc_setTableFreq(osc);
	/* the slot for this block: only a table with a second frame can blend;
	 * && skips the claim (and its counters) for a one-frame table */
	voice->wtbSlot = (uint8_t)(osc->sampleCacheSize >= 2u && modNode_interpClaim(osc));
}

void Alkaline_initVoice(AlkalineVoice *voice)
{
	if (!voice)
		return;
	/* S093 P8: typ wav, wav Saw (init.alk osc1_type 0, osc1_wave 0). The
	 * stock SAW (2) set here before was only an octave-index hint that
	 * osc_setTableFreq() never read. */
	voice->osc.oscType = OSC_TYPE_WAV;
	voice->osc.waveform = ALK_WAVE_SAW;
	voice->osc.freq = 65.406f;
	voice->osc.pitchMod = 1.0f;
	voice->osc.modNodeValue = 1.0f;
	voice->osc.midiFreq = (uint16_t)((36u << 8) | 63u);   /* coa 36 = C2; fine at its centre */
	voice->osc.baseNote = MIDI_DEFAULT_TRIGGER_NOTE;
	DiodeLadder_init(&voice->ladder);
	alkMeg_init(&voice->meg);
	alkAcc_init(&voice->accNet);
	alkVeg_init(&voice->veg);
	lfo_init(&voice->lfo);

	/* S093 P4: the bytes of SD_CARD/Instrument/Alkaline/init.alk, as TYPE_FLT
	 * stores them (byte / 127), so a voice before its first apply and a
	 * freshly loaded init.alk are the same sound: the five 303 knobs at 64
	 * (the nearest byte to half rotation), Tuning at its centre 63, drive 0
	 * (x1), vol 100 */
	voice->cutoff = 64.0f / 127.0f;
	voice->reso = 64.0f / 127.0f;
	voice->envMod = 64.0f / 127.0f;
	voice->decay = 64.0f / 127.0f;
	voice->accent = 64.0f / 127.0f;
	voice->tuning = 63.0f / 127.0f;
	voice->drive = 0.0f;
	voice->attack = 0.0f;   /* S093 P6: init.alk alk_attack = 0, today's attack */
	/* S094 P1 S4: init.alk instrument_drive 0 (no overdrive) and alk_tone
	 * 127 (open): the neutral, bit-identical settings */
	voice->vcaDrive = 0u;
	voice->tone = 127u;
	voice->vol = 100.0f / 127.0f;
	voice->pan = 63u;
	voice->slide = 0u;

	voice->note = MIDI_DEFAULT_TRIGGER_NOTE;
	voice->slideLatch = 0u;
	voice->gliding = 0u;
	voice->accentOn = 0u;
	voice->pitchJump = 1u;
	/* S093 P8 r3: no interpolation slot until the async claims one (the
	 * stamp 0 means "never held": a stamp is 1..255, S087 F11) */
	voice->wtbSlot = 0u;
	voice->osc.interpStamp = 0u;
	voice->gateLeft = 0;
	voice->accentLeft = 0;
	voice->pitchLog2 = alk_log2f(65.406f);
	voice->v134 = ALK_V561;
	voice->iLadRaw = 7.375e-6f;   /* the expo warm start (T1-4): the calibration current */
	voice->iLadEnd = 0.0f;
	voice->iAbcEnd = 0.0f;
	voice->driveGain = 1.0f;
	voice->makeup = alk_exp2f(ALK_MAKEUP_OCT);
}

/*
 * S092 P0 §5.3 / §5.4: accent from velocity; legato when the previous note
 * was slide-flagged and its gate is still held; the slide flag is latched
 * for the next trigger; the gate is 7/12 of a step, or the whole step plus
 * the next step's gate after a slide-flagged note. S093 P4: the platform
 * part first, as Drum_triggerVoice(). Contract: AlkalineVoice.h.
 */
void Alkaline_triggerVoice(AlkalineVoice *voice, const uint8_t source_slot,
                           const uint8_t velocity, const uint8_t note,
                           const uint32_t stepSamples)
{
	/* the velocity as the modulation system's 0..1 value (Drum: vol/127.f) */
	const float vel = (float)velocity * (1.0f / 127.0f);
	/* S109 P3: a note started: the Advanced effect's decaying folds (TrD,
	 * SnD) restart on it; the slot's effect control reads and clears the
	 * flag (InstrumentManager.c instrumentManager_advFxControl*()). Every
	 * trigger sets it, a legato one included. */
	voice->fxTrig = 1u;
	/* the normal gate: 7/12 of the step (3.5 of 6 clocks, D11), rounded to
	 * the nearest sample; counted down by 32 per block, so it stays open for
	 * every block that starts before its end (S093 P0 §5.3) */
	const int32_t gate = (int32_t)((stepSamples * ALK_GATE_NUM + ALK_GATE_DEN / 2u)
	                               / ALK_GATE_DEN);
	/* legato: the previous note asked to slide (latched at its trigger) and
	 * its gate is still open; a slide into a rest closes the gate first */
	const uint8_t legato = (uint8_t)(voice->slideLatch && voice->gateLeft > 0);

	/* --- platform part (S093 P4): LFO and velocity, per slot --- */
	/* restart the slot's LFO phase when its rtg mode asks for it */
	lfo_retrigger(source_slot);
	/* the velocity node drives direct descriptor targets (velo_mod_dest) */
	modNode_updateValue(&velocityModulators[source_slot], vel);
	/* targets that are not direct nodes (slot decimation, Scene targets):
	 * InstrumentManager applies or ignores them; it stays beside the node
	 * update so no trigger client needs to know which kind is installed */
	instrumentManager_applyVelocityModulationTarget(source_slot, vel);

	/* --- the 303 rules (unchanged from S093 P0) --- */
	voice->note = note;
	/* D1: velocity 101+ is an accent; the default step velocity 100 is not */
	voice->accentOn = (uint8_t)(velocity >= ALK_ACCENT_VELOCITY);
	/* the ACCENT lane is high for one step (S092 P4 E3) */
	voice->accentLeft = (int32_t)stepSamples;
	voice->gliding = legato;
	if (!legato) {
		/* a new note: jump the pitch, strike the MEG, trigger the VEG */
		voice->pitchJump = 1u;
		alkMeg_trigger(&voice->meg);
		alkVeg_trigger(&voice->veg, voice->attack);
		/* S093 P8: typ wtb starts on pos's frame position (alk_wtbTrigger();
		 * revision 3: fractional, blended by the render); S094 P1 S5: typ pwm
		 * snaps the width index to pos and leaves the phase free-running (the
		 * 303's VCO; pos is the width, not a start phase; S094 P4: 0 = 50 %);
		 * Saw/Sqr/Tri keep the P6 start-phase rule below */
		if (voice->osc.oscType == OSC_TYPE_WTB) {
			alk_wtbTrigger(voice);
		} else if (voice->osc.oscType == OSC_TYPE_PWM) {
			voice->osc.positionApplied = (uint8_t)(voice->osc.position & 127u);
		} else
		/*
		 * S093 P6: pos, the note-start phase (user).
		 *
		 * What:       pos 0 leaves the oscillator free-running (the 303's VCO,
		 *             today's sound bit for bit); pos 1..127 sets the phase to
		 *             pos/128 of a cycle at every non-legato note, so each
		 *             note starts at the same point of the waveform (a
		 *             zero-crossing start and a peak start give a different
		 *             onset into the ladder). positionApplied re-anchors to
		 *             pos either way, so no bend follows the trigger.
		 * Why:        a phase offset on a free-running oscillator is not heard
		 *             (S093 P6 plan §8.1); the reset gives pos a sound.
		 * Inputs:     osc.position (osc1_position, 0..127).
		 * Outputs:    osc.phase (pos != 0), osc.positionApplied.
		 * Affiliates: the per-block bend in Alkaline_calcVoiceAsync(); the
		 *             fused loop's 32-bit cycle (DiodeLadder.c: index ph >> 22
		 *             of 1024), so pos << 25 is pos/128 of it.
		 */
		{
			const uint8_t pos = (uint8_t)(voice->osc.position & 127u);

			if (pos != 0u)
				voice->osc.phase = (uint32_t)pos << 25;
			voice->osc.positionApplied = pos;
		}
	}
	/* this note's slide flag decides the next trigger (A10) */
	voice->slideLatch = (uint8_t)(voice->slide != 0u);
	/* a slide-flagged note holds its gate through the next step's gate */
	voice->gateLeft = voice->slideLatch ? (int32_t)stepSamples + gate : gate;
}

void Alkaline_calcVoiceAsync(AlkalineVoice *voice)
{
	const uint8_t gateOn = (uint8_t)(voice->gateLeft > 0);
	float n53, vW4, iAcc, dv, iLad, target, k, f;
	uint8_t lo;

	/* the lanes are high for every block that starts before their end */
	if (voice->accentLeft <= 0)
		voice->accentOn = 0u;
	voice->gateLeft = (voice->gateLeft > OUTPUT_DMA_SIZE) ? voice->gateLeft - OUTPUT_DMA_SIZE : 0;
	voice->accentLeft = (voice->accentLeft > OUTPUT_DMA_SIZE) ? voice->accentLeft - OUTPUT_DMA_SIZE : 0;

	/* pitch: coarse + note + fine from the oscillator, slide lag in log2 Hz,
	 * Tuning +-700 cents; fast log2/exp2 (T1-6) and the direct table-wave
	 * setup (T1-7: osc_setFreq()'s cache misses every block of a glide) */
	/* S093 P3: log2 of osc_setBaseNote()'s frequency straight from the note
	 * (MidiNoteFrequencies is equal-tempered to 1e-4 cent) and the fine byte
	 * (midiPitch_detune() is 1 + x, |x| <= 0.03: log2 by its second order,
	 * within 5e-6); osc.baseNote is kept for the coarse writer's
	 * osc_recalcFreq() */
	{
		int16_t n = (int16_t)(voice->osc.midiFreq >> 8) + (int16_t)voice->note
		          - (int16_t)MIDI_DEFAULT_TRIGGER_NOTE;
		const float x = midiPitch_detune((uint8_t)(voice->osc.midiFreq & 0xffu)) - 1.0f;

		n = (n < 0) ? 0 : ((n > 127) ? 127 : n);
		voice->osc.baseNote = voice->note;
		target = 8.78135971f + ((float)n - 69.0f) * (1.0f / 12.0f)   /* log2(440) */
		       + x * (ALK_LOG2E - 0.5f * ALK_LOG2E * x);
	}
	if (voice->pitchJump || !voice->gliding)
		voice->pitchLog2 = target;
	else
		voice->pitchLog2 = target + (voice->pitchLog2 - target) * ALK_SLIDE_KEEP;
	voice->pitchJump = 0u;
	voice->osc.freq = alk_exp2f(voice->pitchLog2
	                        + (voice->tuning * 127.0f - 63.0f) * (7.0f / 12.0f / 63.0f));
	/* S093 P8: Saw/Sqr (typ wav) keep the table law and the P6 pos bend;
	 * S094 P1 S5: pwm takes the table law and the width slew; typ wtb takes
	 * its own per-block control (alk_wtbControl()) */
	if (voice->osc.oscType == OSC_TYPE_WAV) {
		osc_setTableFreq(&voice->osc);
		/*
		 * S093 P6: pos while it moves: the per-block bend (the stock waves' rule,
		 * Oscillator.h osc_positionBendApply(), INSTRUMENTS_DSP_REFERENCE §6.1.1).
		 *
		 * What:       d = the circular step from the applied position to pos,
		 *             -64..+63 (127 -> 0 is +1); positionApplied advances by d and
		 *             phaseInc gains d x OSC_POS_BEND_PER_STEP (2^25 / 32), which
		 *             held for the 32-sample block moves the phase by exactly d/128
		 *             of a cycle: the oscillator lands on the new offset, no drift.
		 * Why:        a pos change at a block edge would click; the bend spreads it
		 *             over the block as a small pitch excursion. The stock helper
		 *             is not used: it requires osc_positionBendRestore() after the
		 *             render, and Alkaline recomputes phaseInc every block
		 *             (osc_setTableFreq() above), so the bend clears itself. That is
		 *             S3 of the plan (§7.3), a saving shared with P7.
		 * Cost:       13 instructions per block (+0.41 per sample; the block
		 *             compiled alone for the M7 at -Ofast). The plan's +0.8
		 *             counted the stock apply/restore pair; the linked count
		 *             (control_cost.py) decides.
		 *             No cap: |d| <= 64 = OSC_POS_BEND_CAP.
		 * Constant:   at a steady pos d = 0 and phaseInc is unchanged (pos 0:
		 *             today's oscillator bit for bit).
		 */
		{
			const uint32_t u = ((uint32_t)(voice->osc.position & 127u) -
			                    (uint32_t)voice->osc.positionApplied + 64u) & 127u;
			const int32_t d = (int32_t)u - 64;

			voice->osc.positionApplied =
				(uint8_t)(((uint32_t)voice->osc.positionApplied + (uint32_t)d) & 127u);
			voice->osc.phaseInc += (uint32_t)(d * (int32_t)OSC_POS_BEND_PER_STEP);
		}
	} else if (voice->osc.oscType == OSC_TYPE_PWM) {
		/*
		 * S094 P1 S5: pwm control.
		 *
		 * What:       osc_setTableFreq() (phaseInc and the octave row, as
		 *             wav: the octave row of sawTable, or of triTable before
		 *             its lift); then the width slew: positionApplied moves
		 *             toward pos by at most OSC_PWM_SLEW_STEPS (2), linearly
		 *             (the drums' rule, osc_typedPositionApply()). pos is a
		 *             monotonic width index (S094 P4).
		 * Why:        a width jump is a waveform step at the block rate; the
		 *             slew keeps knob and LFO sweeps smooth (P-D7). No phase
		 *             bend: pos is not a phase under pwm.
		 * Cost:       per block: the table law (as wav) and about 6
		 *             instructions for the slew.
		 */
		osc_setTableFreq(&voice->osc);
		{
			int32_t d = (int32_t)(voice->osc.position & 127u) -
			            (int32_t)voice->osc.positionApplied;

			if (d > OSC_PWM_SLEW_STEPS)
				d = OSC_PWM_SLEW_STEPS;
			else if (d < -OSC_PWM_SLEW_STEPS)
				d = -OSC_PWM_SLEW_STEPS;
			voice->osc.positionApplied =
				(uint8_t)((int32_t)voice->osc.positionApplied + d);
		}
	} else {
		alk_wtbControl(voice);
	}

	/* control path (S092 P6 §4) */
	n53 = alkMeg_step(&voice->meg, voice->decay, voice->accentOn);
	/* S093 P6: the accent sweep's VR4b gang stays on the 303's pot: the
	 * knob's physical rotation is min(k_eff, 1), k_eff = ALK_RES_KMAX x knob
	 * (above 1 only VR4a's virtual wiper stage grows) */
	alkAcc_step(&voice->accNet, voice->accentOn, voice->accent,
	            fminf(ALK_RES_KMAX * voice->reso, 1.0f),
	            n53, voice->v134, &vW4, &iAcc);
	iLad = alk_expoCurrent(voice->cutoff, voice->envMod, n53, vW4, voice->iLadRaw, &dv);
	voice->v134 = ALK_V561 + dv;
	voice->iAbcEnd = alkVeg_step(&voice->veg, gateOn) + iAcc;
	voice->iLadRaw = iLad;
	voice->iLadEnd = iLad * alk_prewarp(iLad, voice->reso);

	/*
	 * Drive, overdrive and tone for this block (S093 P6 drive x1..x16;
	 * S094 P1 S4: A3 and the post-filter controls).
	 *
	 * What:       each knob (0..1) becomes a byte index 0..127 (x 127 + 0.5,
	 *             rounded down: a descriptor value k / 127 gives k exactly; a
	 *             modulated value rounds to the nearest byte, about 0.19 dB of
	 *             drive per step):
	 *               di (alk_drive): driveGain = alkDriveGain[di] (x1..x16, the
	 *                  input pair), the drive make-up alkDriveMakeup[di];
	 *               oi (instrument_drive, a byte 0..127 already): the OTA
	 *                  input gain alkOvdGain[oi] and its make-up
	 *                  alkOvdMakeup[oi], multiplied into the OTA current's
	 *                  make-up;
	 *               ti (alk_tone, a byte 0..127 already): the one-pole's c,
	 *                  alkToneC[ti].
	 *             The two post-filter bytes are masked to 0..127 (one AND
	 *             each), so no write path can index past a table.
	 * Why:        A3 (post-FX §5): two table reads replace two alk_exp2f()
	 *             calls (-40 per block, measured); bit-identical at drive 0
	 *             (both entries are the exact f = 0 evaluation). The overdrive
	 *             and tone are per-block constants of the loop (P9-A').
	 *             alkOvdMakeup[0] = 1.0f keeps the make-up exact at Overdrive 0.
	 * Inputs:     voice->drive, vcaDrive, tone.
	 * Outputs:    voice->driveGain, voice->makeup; ladder otaIn, toneC
	 *             (DiodeLadder_setPost()).
	 * Cost:       per block only; no VDIV.
	 */
	{
		const uint32_t di = (uint32_t)(fminf(fmaxf(voice->drive, 0.0f), 1.0f) * 127.0f + 0.5f);
		const uint32_t oi = (uint32_t)voice->vcaDrive & 127u;
		const uint32_t ti = (uint32_t)voice->tone & 127u;

		voice->driveGain = alkDriveGain[di];
		voice->makeup = alkDriveMakeup[di] * alkOvdMakeup[oi];
		DiodeLadder_setPost(&voice->ladder, alkOvdGain[oi], alkToneC[ti]);
	}

	/* Res-interpolated network for this block */
	k = fminf(fmaxf(voice->reso, 0.0f), 1.0f) * (float)(ALK_RES_POINTS - 1u);
	lo = (uint8_t)k;
	if (lo > ALK_RES_POINTS - 2u)
		lo = (uint8_t)(ALK_RES_POINTS - 2u);
	f = k - (float)lo;
	DiodeLadder_setNet(&voice->ladder, &alkResTable[lo], &alkResTable[lo + 1u], f);
}

/*
 * One block of typ wav: Saw, Sqr or Tri through the fused table loop (S093
 * P3; moved out of Alkaline_calcVoiceSyncBlock() in S093 P8).
 *
 * What:       the pre-P8 sync block body: the octave's row of the stock Saw,
 *             of the D8 square, or (S094 P4) of the stock triangle
 *             (tableOffset, set by osc_setTableFreq() in the async), each at
 *             its own scale, times the drive. Saw and Sqr are unchanged bit
 *             for bit (AL-X); Tri uses the same fused loop (AL-XT).
 * Why:        noinline, and the row computed here as before: the S093 P8
 *             spike measured the inlined table loop at 213 in this form, and
 *             at 216 when the row was a pointer read from the oscillator or
 *             when the type dispatch shared the function (register
 *             allocation, one extra float spill). Keeping the Saw/Sqr/Tri
 *             render in its own function, and the table loop out of line
 *             (DiodeLadder_renderB2Osc() has two callers, this and
 *             alk_renderWtb()), fixes the loop at the baseline's 214 whatever
 *             the wtb code does.
 * Inputs:     voice (the async ran this block); buf (output).
 * Outputs:    buf; osc.phase; the ladder state.
 * Accessors:  Alkaline_calcVoiceSyncBlock().
 * Affiliates: bench law AL-X (bit-identical to calcWavetableOscBlock() +
 *             DiodeLadder_renderB2()); control_cost.py ITERS (rank 1 of
 *             DiodeLadder_renderB2Osc is the audio loop).
 */
static __attribute__((noinline)) void alk_renderWav(AlkalineVoice *voice, int16_t *buf)
{
	/* S093 P8: Saw/Sqr is osc.waveform under typ wav; S094 P4: Tri (2) */
	const uint8_t wave = voice->osc.waveform;
	const int16_t (*const table)[1024] =
		(wave == ALK_WAVE_SQUARE) ? alkSqrTable
		: ((wave == ALK_WAVE_TRI) ? (const int16_t (*)[1024])triTable
		                          : (const int16_t (*)[1024])sawTable);
	const float scale = (wave == ALK_WAVE_SQUARE) ? ALK_SQR_SCALE_V
	                  : ((wave == ALK_WAVE_TRI) ? ALK_TRI_SCALE_V : ALK_SAW_SCALE_V);

	/* B2R (user, S093). The make-up scales the OTA current, which the kernel
	 * already ramps per sample and which feeds only the output, so the
	 * per-sample loop is the same with or without it. */
#if ALK_FUSED_OSC
	/* S093 P3: the oscillator's table read fused into the B2R loop (-9 per
	 * sample, bit-identical: bench law AL-X). This wrapper is only the [11][1024]
	 * Saw/Sqr/Tri path; typ wtb uses alk_renderWtb(). */
	/* S101 (wavetable.h): sawTable has no level 0 (sub-16.35 Hz only), so
	 * Saw reads level 1 there; the square and the triangle keep level 0. */
	DiodeLadder_renderB2Osc(&voice->ladder, buf,
	                        table[(voice->osc.tableOffset == 0u &&
	                               wave != ALK_WAVE_SQUARE && wave != ALK_WAVE_TRI)
	                              ? 1u : voice->osc.tableOffset],
	                        &voice->osc.phase, voice->osc.phaseInc,
	                        scale * voice->driveGain,
	                        voice->iLadEnd, voice->iAbcEnd * voice->makeup);
#else
	/* S101: the generic reader takes osc.tableOffset itself; lift Saw's 0 */
	if (voice->osc.tableOffset == 0u && wave != ALK_WAVE_SQUARE && wave != ALK_WAVE_TRI)
		voice->osc.tableOffset = 1u;
	calcWavetableOscBlock(&voice->osc, table, buf, OUTPUT_DMA_SIZE, 1.0f);
	DiodeLadder_renderB2(&voice->ladder, buf, scale * voice->driveGain,
	                     voice->iLadEnd, voice->iAbcEnd * voice->makeup);
#endif
}

/*
 * One block of typ wtb: the frame glide and the blend (S093 P8 revision 3).
 *
 * What:       1. The glide. start = osc.waveInterpFrac (where the last block
 *                ended, or pos's position after a bind or a note); target =
 *                pos's position; end = start moved toward target by at most
 *                one frame, and never past the next frame boundary in the
 *                direction of travel (from 2.4 upward the block ends at 3.0
 *                at the latest; from 3.0 it may reach 4.0). end is stored
 *                for the next block.
 *             2. With a slot (voice->wtbSlot, granted by the async) and two
 *                frames or more: the pair p = floor(min(start, end)), capped
 *                at frames - 2, is blended by DiodeLadder_renderB2Osc2(),
 *                the mix ramping from start - p to end - p across the block
 *                (ff0 = start - p, ffStep = (end - start) / 32).
 *             3. Without a slot (or one frame): DiodeLadder_renderB2Osc() on
 *                the nearest frame, round(end): the other instruments'
 *                no-slot fallback (S087 Q9).
 *             The row scale is ALK_WTB_SCALE_V (the Saw's), times the drive.
 *             With no table installed the bound row is alk_zeroRow (one
 *             frame): silence through the one-row loop.
 * Why:        reassessment §14 D12: the P8 stepping played only whole
 *             frames. Stopping each block on a frame boundary means one block
 *             always lies inside one frame pair, so a two-row read is enough
 *             (Drum splits such a block in two segments instead; the
 *             Alkaline's single fused loop cannot). The glide speed, one
 *             frame per block (32 samples), is P8-D4's: a full sweep of a
 *             104-frame table takes 103 blocks (75 ms).
 *             No VDIV: 1/127 and 1/32 are constants; floorf/ceilf are
 *             VRINTM/VRINTP on the M7.
 * Inputs:     voice (the async ran this block: the bind, phaseInc, wtbSlot);
 *             osc.position, osc.waveInterpFrac, osc.sampleCacheData /
 *             sampleCacheSize; buf (output).
 * Outputs:    buf; osc.phase; osc.waveInterpFrac (end); the ladder state.
 * Accessors:  Alkaline_calcVoiceSyncBlock().
 * Affiliates: alk_wtbControl() (the claim), alk_wtbFramePos();
 *             DiodeLadder_renderB2Osc2() / DiodeLadder_renderB2Osc();
 *             bench law AL-W.
 */
static __attribute__((noinline)) void alk_renderWtb(AlkalineVoice *voice, int16_t *buf)
{
	OscInfo *const osc = &voice->osc;
	const uint32_t frames = osc->sampleCacheSize;
	/* pos's frame position, and where the last block ended */
	const float target = alk_wtbFramePos((uint32_t)(osc->position & 127u), frames);
	const float start = osc->waveInterpFrac;
	/* at most one frame per block toward the target */
	float end = start + fminf(fmaxf(target - start, -1.0f), 1.0f);

	/* never past the next frame boundary: the block stays in one pair */
	if (end > start) {
		const float k = floorf(start) + 1.0f;   /* the boundary above start */

		if (end > k)
			end = k;
	} else if (end < start) {
		const float k = ceilf(start) - 1.0f;    /* the boundary below start */

		if (end < k)
			end = k;
	}
	osc->waveInterpFrac = end;

	if (frames >= 2u && voice->wtbSlot) {
		/* the pair holding the block: its lower frame, at most frames - 2
		 * (at the last frame the mix is 1 on the pair (frames-2, frames-1)) */
		uint32_t p = (uint32_t)fminf(start, end);

		if (p > frames - 2u)
			p = frames - 2u;
		{
			const int16_t *const a = osc->sampleCacheData + p * WAVETABLE_ROW_POINTS;
			/* the mix at sample 0 and its per-sample step */
			const float ff0 = start - (float)p;
			const float ffStep = (end - start) * (1.0f / (float)OUTPUT_DMA_SIZE);

			DiodeLadder_renderB2Osc2(&voice->ladder, buf, a, a + WAVETABLE_ROW_POINTS,
			                         &osc->phase, osc->phaseInc, ff0, ffStep,
			                         ALK_WTB_SCALE_V * voice->driveGain,
			                         voice->iLadEnd, voice->iAbcEnd * voice->makeup);
		}
		return;
	}
	/* no slot, or one frame: the nearest frame (round half up) */
	DiodeLadder_renderB2Osc(&voice->ladder, buf,
	                        osc->sampleCacheData + (uint32_t)(end + 0.5f) * WAVETABLE_ROW_POINTS,
	                        &osc->phase, osc->phaseInc,
	                        ALK_WTB_SCALE_V * voice->driveGain,
	                        voice->iLadEnd, voice->iAbcEnd * voice->makeup);
}

/*
 * One block of typ pwm (S094 P1 S5; S094 P4 law and Tri).
 *
 * What:       k = positionApplied (0..127: 0 the unmodified wave, 127 the
 *             narrowest; oscPwmTables.h). By wave:
 *               Saw -> mode 3 (DiodeLadder_renderB2OscPwm()) on the octave's
 *                      sawTable row, d = oscPwmDSaw[k], summed, at
 *                      ALK_SAW_SCALE_V x oscPwmLevelSawQ14[k] / 16384;
 *               Sqr -> mode 3, d = oscPwmDRec[k] (down to 0.39 %),
 *                      differenced, at ALK_PWM_SQR_SCALE_V x
 *                      oscPwmLevelRecQ14[k] / 16384;
 *               Tri -> mode 4 (DiodeLadder_renderB2OscPwmWt()) on
 *                      triTable[min(tableOffset + oscPwmTriLift[k], 10)],
 *                      W / ra / rb = oscPwmTri*[k], at ALK_TRI_SCALE_V;
 *               R-S (a stored 4, REx until S099 P2, too) ->
 *                      Alkaline_renderChop() (mode 5, S099 P1;
 *                      AlkalineChop.c);
 *             each times the drive.
 * Why:        S094 P4 (user): the same law as the drum instruments (pos 0 =
 *             50 %, no wrap; Sqr to 0.39 %, Saw and Tri to 2.54 %) and the
 *             triangle's warp form. No Sin: the ladder's low-pass makes a
 *             warped sine and a warped triangle practically the same (user).
 *             noinline, as alk_renderWav() and alk_renderWtb(): each type's
 *             render keeps its registers to itself.
 * Inputs:     voice (the async ran this block: phaseInc, tableOffset,
 *             positionApplied, driveGain, makeup, the post-filter controls);
 *             buf (output).
 * Outputs:    buf; osc.phase; the ladder state.
 * Accessors:  Alkaline_calcVoiceSyncBlock().
 * Affiliates: DiodeLadder_renderB2OscPwm/Wt(); oscPwmTables.h; the drum
 *             instruments' osc_pwmPlan() (the same tables); bench laws AL-PW,
 *             AL-PWW.
 */
static __attribute__((noinline)) void alk_renderPwm(AlkalineVoice *voice, int16_t *buf)
{
	OscInfo *const osc = &voice->osc;
	/* the applied width index, 0..127 (S094 P4: no clamp, no mirror) */
	const uint32_t k = (uint32_t)(osc->positionApplied & 127u);
	const float iAbc = voice->iAbcEnd * voice->makeup;

	/*
	 * S099 P1: R-S has its own render (fused mode 5,
	 * AlkalineChop.c, -fno-lto).
	 *
	 * What:       one compare per block before the Tri / Saw / Sqr forms.
	 * Cost:       about 2 instructions per block on those forms (≈ +0.06 per
	 *             sample); none of them is the Alkaline's dearest setting
	 *             (wtb with a slot, 276.7).
	 */
	if (osc->waveform >= ALK_WAVE_RS) {
		Alkaline_renderChop(voice, buf);
		return;
	}
	if (osc->waveform == ALK_WAVE_TRI) {
		uint32_t r = (uint32_t)osc->tableOffset + oscPwmTriLift[k];

		if (r > 10u)
			r = 10u;
		DiodeLadder_renderB2OscPwmWt(&voice->ladder, buf, triTable[r],
		                             &osc->phase, osc->phaseInc,
		                             oscPwmTriW[k], oscPwmTriRa[k], oscPwmTriRb[k],
		                             ALK_TRI_SCALE_V * voice->driveGain,
		                             voice->iLadEnd, iAbc);
	} else {
		/* Saw (sum) or Sqr (difference): the S094 P1 S5 mode 3 */
		const uint8_t square = (uint8_t)(osc->waveform == ALK_WAVE_SQUARE);
		/* the level 0.5..1 (Q14 / 16384: a multiply, never a VDIV) */
		const float level = (float)(square ? oscPwmLevelRecQ14[k]
		                                   : oscPwmLevelSawQ14[k]) * (1.0f / 16384.0f);

		/* S101: sawTable has no level 0 (wavetable.h) */
		DiodeLadder_renderB2OscPwm(&voice->ladder, buf,
		                           sawTable[osc->tableOffset ? osc->tableOffset : 1u],
		                           &osc->phase, osc->phaseInc,
		                           square ? oscPwmDRec[k] : oscPwmDSaw[k],
		                           square ? -1.0f : 1.0f,
		                           (square ? ALK_PWM_SQR_SCALE_V : ALK_SAW_SCALE_V)
		                               * level * voice->driveGain,
		                           voice->iLadEnd, iAbc);
	}
}

void Alkaline_calcVoiceSyncBlock(AlkalineVoice *voice, int16_t *buf, const uint8_t size)
{
	(void)size;   /* the ladder always renders OUTPUT_DMA_SIZE */
	/*
	 * S093 P8: the per-block type dispatch (S094 P1 S5: pwm added).
	 *
	 * What:       wtb -> alk_renderWtb() (the frame glide; a two-row blend
	 *             with a slot, the nearest frame without), pwm ->
	 *             alk_renderPwm() (Saw/Sqr mode 3, Tri mode 4), anything else
	 *             -> alk_renderWav() (Saw/Sqr/Tri).
	 * Why:        one branch per block, outside every loop; each type feeds
	 *             its own out-of-line table loop (S093 P8 spike: 214, mixer 0
	 *             grew; with the type code inlined beside it, 216).
	 */
	if (voice->osc.oscType == OSC_TYPE_WTB)
		alk_renderWtb(voice, buf);
	else if (voice->osc.oscType == OSC_TYPE_PWM)
		alk_renderPwm(voice, buf);
	else
		alk_renderWav(voice, buf);
}

uint8_t Alkaline_isQuiet(const AlkalineVoice *voice)
{
	return (uint8_t)(voice->gateLeft == 0 && !voice->accentOn &&
	                 voice->iAbcEnd < 1e-7f);
}

/*
 * Set the oscillator type from the typ byte (S093 P8; see the header).
 */
void Alkaline_setOscType(AlkalineVoice *voice, const uint8_t typ)
{
	OscInfo *const osc = &voice->osc;
	/* the byte -> the platform type: 0 wav, 1 wtb, 2 and above pwm */
	const uint8_t type = (typ == ALK_TYP_WAV) ? OSC_TYPE_WAV
	                   : ((typ == ALK_TYP_WTB) ? OSC_TYPE_WTB : OSC_TYPE_PWM);
	/* the number of entries of the new type's wav list (S094 P4; S099 P1):
	 * Saw Sqr Tri under wav, Saw Sqr Tri R-S under pwm (S099 P2: REx
	 * dropped), the installed tables under wtb; a stored byte past the list
	 * clamps to its last entry (a pwm R-S switched to wav plays Tri) */
	const uint8_t count = (type == OSC_TYPE_WTB) ? sampleMemory_getNumWavetables()
	                    : ((type == OSC_TYPE_PWM) ? (uint8_t)ALK_PWM_WAVE_COUNT
	                                              : (uint8_t)ALK_WAVE_COUNT);
	const uint8_t last = count ? (uint8_t)(count - 1u) : 0u;

	if (type == osc->oscType)
		return;
	/* the phase runs on: wav and wtb are both 2^32 per cycle */
	osc->oscType = type;
	/* the stored byte is used as it is, clamped to an entry that exists
	 * (the platform's typ rule, S087 P0 r8) */
	if (osc->waveform > last)
		osc->waveform = last;
	/* bind on the next block or trigger; under wav, pos re-anchors so no
	 * bend follows the switch (under wtb the bind sets the frame position) */
	osc->sampleCacheLooped = ALK_BIND_NONE;
	osc->positionApplied = (uint8_t)(osc->position & 127u);
	/* S093 P8 r3: a type change drops the interpolation slot, as Drum's
	 * osc_setType() does (S087 A18): stamp 0 is "never held", so the slot
	 * is not reserved for this voice next block; wav never claims, and a
	 * new wtb claims afresh in its first async */
	osc->interpStamp = 0u;
	voice->wtbSlot = 0u;
}
