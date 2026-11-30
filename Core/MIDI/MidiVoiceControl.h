/*
 * MidiVoiceControl.h
 *
 *  Created on: 03.04.2012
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



#ifndef MIDIVOICECONTROL_H_
#define MIDIVOICECONTROL_H_

#include "stm32f4xx.h"
#include "config.h"


//-------------- DEFINES ----------------------------
//Note numbers to trigger drum channels
// --AS these are not used anymore. the midi_note setting on each voice controls
// what note that voice responds to now
//#define NOTE_VOICE1		36 // C2
//#define NOTE_VOICE2		37
//#define NOTE_VOICE3		38
//#define NOTE_VOICE4		39
//#define NOTE_VOICE5		40
//#define NOTE_VOICE6		41
//#define NOTE_VOICE7		42 // F#2
//-------------- ENUMS ------------------------------

//--------------- VARS ------------------------------
extern uint8_t voiceStatus[NUM_VOICES];
//---------------------------------------------------
//------------- Functions ---------------------------
void voiceControl_noteOn(uint8_t voice, uint8_t note, uint8_t vel);
/* Enqueue a voice trigger without requesting an automation reset (S081 §5.8).
** Serves roll retriggers 2+; see voiceControl_noteOnNoReset() in the .c file. */
void voiceControl_noteOnNoReset(uint8_t voice, uint8_t note, uint8_t vel);
/* Enqueue a layer trigger with a Tetrakt mask (S096 P3 T1): no drop of the
** voice's queued triggers; the pending-reset bit is set as for a first hit.
** S106 P4: layers bits 6/7 may carry the trigger flags (SEQ_TRIG_HOLD,
** SEQ_TRIG_LEGATO, sequencer.h). See the full contract in MidiVoiceControl.c. */
void voiceControl_noteOnLayers(uint8_t voice, uint8_t note, uint8_t vel,
                               uint8_t layers);
/* S106 P4: clear SEQ_TRIG_HOLD on a voice's still-queued triggers; returns 1
** when any trigger of the voice was queued (plan §5.9). Foreground. */
uint8_t voiceControl_stripHold(uint8_t voice);
/* Request an automation reset for a voice with no trigger (S081 §5.8): a roll
** renewal carried across a step boundary. See voiceControl_resetOnly() in the
** .c file. */
void voiceControl_resetOnly(uint8_t voice);
void voiceControl_noteOff(uint8_t voice);//0xff == all voices
/* Consumes queued note-on triggers at the audio render boundary. Call before
** mixer_calcNextSampleBlock(); producers may be foreground MIDI/buttons or the
** TIM3 sequencer owner. */
void voiceControl_processPending(void);
uint8_t voiceControl_isVoicePlaying(uint8_t voice);
/* Chromatic keyboard note watch (S102 P1): sets the watched track (0xFF
** none) and returns the internal note + 1 of the latest trigger enqueued for
** the previously watched track since the last call (0 = none). Foreground. */
uint8_t voiceControl_noteWatch(uint8_t track);

#endif /* MIDIVOICECONTROL_H_ */
