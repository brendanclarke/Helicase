/*
 * config.h
 *
 *  Created on: 17.05.2026
 * ------------------------------------------------------------------------------------------------------------------------
 *  Copyright 2026 Brendan Clarke
 *  brendanpaulclarke@gmail.com
 *  https://www.brendanclarke.com
 * ------------------------------------------------------------------------------------------------------------------------
 *  This file is part of the LXR02 Open-Source software.
 * ------------------------------------------------------------------------------------------------------------------------
 *  Redistribution and use of the LXR02 Open-Source, hardware driver code, or any derivative works are permitted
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
 * config.h
 *
 * LXR-02 hardware configuration for STM32F765.
 * All confirmed pin assignments in one place.
 * No code — #defines only.
 */

#ifndef CONFIG_H_
#define CONFIG_H_

/* -----------------------------------------------------------------------
** Feature flags
** ----------------------------------------------------------------------- */
#define USE_SD_CARD          1
/*
 * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the user
 * to assess how operations are proceeding. It does not and should not ever add
 * additional file interaction steps, since the diagnostic may be used to
 * assess in-situ file procedures.
 *
 * What: value 1 compiles only the existing boot OLED operation/phase
 * observers. Value 0 makes every boot display hook a no-op and passes NULL for
 * the filesystem observers. Why: screen instrumentation deliberately waits
 * for LCD completion so the last operation is visible if boot stalls; keeping
 * it independent prevents those waits from changing a file-timing diagnosis.
 * Inputs: main.c's pre-audio boot stages and read-only filesystem coordinates.
 * Outputs/effects: boot operation/phase information on the LCD only.
 * Affiliates: boot_showFilesystemStage(),
 * boot_showActiveFilesystemDiagnostic(), and the boot observer callbacks.
 */
#define DEV_MODE_DIAGNOSTIC 0

/*
 * DEV_MODE_LOGGING writes operation codes to file for use in debugging. It
 * must never print anything to the screen or otherwise delay operations
 * unnecessarily since logging may be used to assess timing failures in other
 * modules that might otherwise be obscured by screen write delays.
 *
 * What: value 1 compiles the eight-byte filesystem-operation register,
 * cooperative boot timeout, best-effort `/bootlog.bin` timeout writer, and
 * bounded autosave lifecycle trace. Value 0 removes those logging behaviors.
 * Why: a splash-screen stall or autosave regression otherwise loses the exact
 * operation coordinate when power is removed.
 * Inputs: main.c's pre-audio logging window and filesystem.c's foreground
 * polling paths. Outputs/effects: SRAM code capture during normal progress and
 * one bounded file write only after timeout recovery begins. This flag owns no
 * LCD calls or LCD waits. Affiliates: filesystem_bootLoggingBegin(),
 * filesystem_bootLoggingArm(), filesystem_tick(), AutosaveTrace.c, and the
 * LXR-02 SD shim.
 */
#define DEV_MODE_LOGGING    1

/*
 * MIXER_PROBE_MAX: the S101 (S1) per-slot and per-section maxima of the
 * mixer's cycle probe (S101 P2, S101_P2_REDUCTIONS.md Q-C9; user 2026-11-22:
 * "build option P as recommended").
 *
 * What: value 1 compiles, inside a DEV_MODE_LOGGING build, the max words of
 * mixer.c's probe (mixer_probe_async_max[], _sync_max[], _sec_max[]), the
 * range test and saturating add that every mixer_probeAdd() call makes on
 * them, their per-block fold and their fifteen trace records per window
 * (decoder codes 6 | (9..15) << 3 and 6 | (16..22) << 3). Value 0 removes
 * them; the averages, the whole-block maximum and the outside-mixer span
 * (codes 6 | 24 << 3, 6 | 25 << 3) stay with DEV_MODE_LOGGING.
 * Why: the maxima cost about 1.5k cycles a block inside the mixer (measured
 * on SD_CARD_S101_P2: the send-add section 10.7k -> 11.9k with no change to
 * its code, S101_P2_REDUCTIONS.md §A.1b item 7). That is diagnostic time
 * inside the audio render, which the trace rule says a diagnostic must not
 * take, and it made the logging build the user runs read about 1 % above a
 * release build. Off by default; set to 1 for an investigation that needs
 * the single-block maxima.
 * Inputs: none (compile time). Outputs: when 1, the S1 records and 76 B of
 * logging-only RAM. Affiliates: mixer_probeAdd(), mixer_probeEnd(),
 * decode_devlogs.py (decodes the codes whether or not they are present).
 */
#define MIXER_PROBE_MAX     0

/*
 * DEV_STALL_DETECTION enables cooperative stall detectors inside every
 * foreground filesystem state machine. Each detector fires once after its
 * phase stays unchanged for a site-specific tick threshold (20,000 to 50,000),
 * writes a diagnostic named error code visible in the menu error overlay,
 * records one AUTOSAVE_TRACE_STAGE_PHASE_STALL trace record (when
 * DEV_MODE_LOGGING is also 1), and aborts the operation with FS_STATUS_ERROR
 * so the menu is not frozen indefinitely.
 *
 * What: value 1 compiles all filesystem_pollPhaseStall() call sites, the
 * per-state-machine stall counter statics, and the counter resets in request
 * functions. Value 0 removes them entirely so no operation is ever aborted
 * on a tick-count basis. Why: during bench testing an operation may need to
 * run well beyond its normal threshold without being killed (e.g. a slow
 * card or a diagnostic pause), and stall detectors that abort would mask the
 * actual completion behavior. Inputs: none (compile-time only). Outputs:
 * when 1, each state machine can produce one bounded error-abort per request.
 * Affiliates: filesystem_pollPhaseStall(), every _tick function's stall
 * detector block, every request function's counter reset, AutosaveTrace.h
 * PHASE_STALL site constants.
 */
#define DEV_STALL_DETECTION 1

/*
 * Fixed boot-time AutoSave-ensure failure capsule geometry and schema.
 *
 * What: reserves eight fixed eight-byte records only in a logging build;
 * schema 2 changes E7 bytes 5..6 from schema 1's SD retry_count to elapsed
 * wait_ms. Why: SD response abandonment is now time-based and old captures
 * must remain distinguishable from new evidence. Inputs are logging-only
 * AsyncFATFS/SD snapshot producers. Output is the unchanged 64-byte suffix
 * after the eight-byte ASENSURE token. Ownership: filesystem.c; lifetime: one
 * boot attempt. No file is opened and no storage exists when logging is off.
 * Record size/count, linker placement, and product on-card formats do not
 * change. Affiliates: sdcardTransportSnapshot_t, DEV_MODES.md,
 * decode_devlogs.py, and devlog_unpack.py.
 */
#if DEV_MODE_LOGGING
#define HCPRMS_BOOT_CAPSULE_SCHEMA_VERSION 2u
#define HCPRMS_BOOT_CAPSULE_RECORD_BYTES   8u
#define HCPRMS_BOOT_CAPSULE_RECORD_COUNT   8u
#define HCPRMS_BOOT_CAPSULE_BYTES \
    (HCPRMS_BOOT_CAPSULE_RECORD_BYTES * HCPRMS_BOOT_CAPSULE_RECORD_COUNT)
#endif

/*
 * Maximum duration of one armed boot filesystem operation.
 *
 * What: supplies the millisecond deadline used only while DEV_MODE_LOGGING is
 * active before audio startup. Why: time_sysTick is a wrapping uint16_t, so the
 * interval must stay below 32,768 ms for unsigned elapsed-time comparison.
 * Inputs: one operation arm. Output: timeout after exactly ten seconds without
 * terminal completion. Affiliates: filesystem_bootLoggingArm(),
 * filesystem_tick(), and filesystem_blockPoll().
 */
#define BOOT_FILESYSTEM_TIMEOUT_MS 20000u

/*
 * DEV_LOGGING_IWDG: catch a genuine pre-audio hard lockup that the
 * cooperative BOOT_FILESYSTEM_TIMEOUT_MS deadline above cannot see -- a raw
 * blocking call (SD_init()'s command loop, the bit-bang SPI byte clocking,
 * or a fixed timebase_holdPreAudioMs() hold) that never returns skips every
 * cooperative poll, so nothing after it ever runs to notice or log it.
 *
 * What: value 1 starts the STM32F765's independent watchdog (IWDG) once,
 * early in main(), and feeds it from the two foreground pumps --
 * filesystem_tick() and filesystem_blockPoll() -- both reachable only from
 * ordinary foreground code, never from an ISR. If the
 * foreground genuinely stops calling filesystem_tick() (a blocking call
 * above never returns), or keeps calling it forever without ever finishing
 * boot, feeding stops and the IWDG resets the MCU on its own free-running
 * hardware timer, independent of interrupts or software state. On the next
 * boot, RCC_CSR's IWDGRSTF flag identifies that reset cause; if a small
 * retained SRAM2 capsule (see filesystem.c) still holds a valid last-known
 * boot-log code from before the reset, that code is written to bootlog.bin
 * exactly like an ordinary cooperative timeout would, through the existing
 * filesystem_writeBootFailureLogBlocking() path -- no new on-card format.
 * Value 0 leaves the IWDG peripheral untouched and never starts it.
 *
 * This owns no NVIC/interrupt configuration and changes none: the IWDG has
 * no interrupt line on this part, only a free-running hardware reset, so
 * enabling it does not touch vector priorities or any existing ISR. Once
 * started for a boot the IWDG cannot be stopped in software (only fed or
 * left to expire), so it remains armed for the rest of that session,
 * including all of runtime after boot completes.
 *
 * Affiliates: DEV_LOGGING_IWDG_EXPIRE below, filesystem.c's retained boot
 * capsule, and main.c's single call to filesystem_devIwdgBootCheck()
 * immediately after filesystem_bootLoggingBegin().
 *
 * DEFAULT IS 0 AFTER A REGRESSION (2026-08-21). The first version of this
 * feature hung the instrument indefinitely on the boot splash: the IWDG init
 * spun on IWDG_SR waiting for a PR/RLR write to cross into the LSI clock
 * domain before it had written the 0xCCCC key that starts the LSI, and this
 * firmware enables the LSI nowhere else. It produced no timeout, no bootlog,
 * and no trace, because it ran before the card was mounted and the watchdog
 * itself had not started. filesystem_devIwdgStart() is now ordered correctly,
 * bounds every handshake against TIM6 milliseconds, and starts nothing at all
 * if the LSI never reports ready, so that specific hang cannot recur.
 *
 * It is nevertheless left OFF by default so a normal build carries no
 * watchdog risk. Before setting it back to 1, confirm every foreground path
 * that can legitimately run longer than the ~32.8 s period still reaches a
 * feed. Both known pumps are covered — filesystem_tick() and
 * filesystem_blockPoll(), the latter specifically so the modal sample install
 * cannot be reset part-way through a sampleFlash erase/program — but that
 * audit should be repeated for any new long-running blocking operation.
 * Enable it deliberately, for a hang-hunting session, not as a standing
 * default.
 */
#define DEV_LOGGING_IWDG 0

/*
 * Software ceiling, in milliseconds, on how long the pre-audio boot window
 * may keep feeding the IWDG before deliberately letting it lapse.
 *
 * What: measured against the free-running 32-bit systick_ticks (0.25ms
 * resolution, ~12.4-day wrap) rather than the wrapping 16-bit time_sysTick
 * used elsewhere in this file, because 2 minutes exceeds time_sysTick's safe
 * 32,768ms comparison range. Why: a foreground loop that keeps calling
 * filesystem_tick() forever without ever reaching filesystem_bootLoggingEnd()
 * -- e.g. a state-machine retry loop that never reaches DONE and never trips
 * the per-operation BOOT_FILESYSTEM_TIMEOUT_MS deadline -- is a hang
 * BOOT_FILESYSTEM_TIMEOUT_MS cannot always bound end-to-end; this is the
 * backstop that intentionally stops feeding once it elapses, letting the
 * IWDG's own native period reset the MCU shortly after. A call that never
 * returns at all is caught sooner, by the IWDG's native period alone.
 * Only meaningful while DEV_LOGGING_IWDG is 1. Affiliate:
 * filesystem_tick()'s IWDG feed gate.
 */
#define DEV_LOGGING_IWDG_EXPIRE 120000u

/*
 * DEV_FXBUF_FORCE_VOICE_UNITS — screen-diagnostic test knob, default 0.
 *
 * What: when DEV_MODE_DIAGNOSTIC is 1, fxbuf_init() claims this many 4,416-
 * byte voice units at boot (two per slot, slots 0..5 in order) so the Effect
 * share can be exercised at its minimum size before any real voice buffer
 * user exists. Values 0..12. Ignored entirely when DEV_MODE_DIAGNOSTIC is 0,
 * so production can never lose arena to a stale test setting.
 *
 * Why: Phase 5 guarantees every Effect type works across the whole share
 * range (full arena down to arena - 12 units). Until Phase 7 voice types
 * allocate units, this is the only way to present the minimum share.
 *
 * Inputs: this constant. Outputs: fxbuf_unitsInUse()/fxbuf_effectShare()
 * report the reduced share; the FxBf boot diagnostic shows it. Affiliates:
 * Core/DSP/Effects/FxBuffer.c fxbuf_init(), main.c
 * boot_showFxBufDiagnostic(), DEV_MODES.md. Units forced here are owned by
 * the named slots; once Phase 7 voice buffer users exist, a nonzero value
 * will collide with them — keep 0 outside deliberate share tests.
 */
#define DEV_FXBUF_FORCE_VOICE_UNITS 0u
#if (DEV_FXBUF_FORCE_VOICE_UNITS > 12u)
#error "DEV_FXBUF_FORCE_VOICE_UNITS must be 0..12 (FXBUF_VOICE_UNIT_COUNT)"
#endif

/*
 * DEV_EFFECT_FORCE_TYPE — diagnostic boot type selector, default 0.
 *
 * When DEV_MODE_DIAGNOSTIC is enabled and this id is nonzero, main.c commits
 * it through effects_changeType() immediately after normal boot Scene
 * activation. Id 1 is CrumpBit (`cbt`). Production builds ignore this
 * hook. It exists so Steps 4–5 could exercise registry, AutoSave token, and
 * DSP initialization before a user path existed. From Step 7 the Effect
 * page's `typ` view is the normal path; the hook remains for bench diagnostics.
 */
#define DEV_EFFECT_FORCE_TYPE 0u

/*
 * ENABLE_EUKLID_PAGE — keep the retired Euklid/rotation UI compiled out.
 *
 * What: SHIFT+PERF (select mode 5) is the Effect page from Session 072 step 7.
 * The Euklid generator page, its SHIFT paths, and the empty
 * PATTERN_SETTINGS_PAGE/rotation entry are compiled out behind this switch;
 * their source, page tables, and EuklidGenerator stay in the tree. Setting it
 * to 1 is not supported without first giving Euklid another select mode,
 * because mode 5 now belongs to SELECT_MODE_FX.
 */
#define ENABLE_EUKLID_PAGE 0

/*
 * LIVEREC_AUTOMATION_FIRST_CHANGE — which value live record writes into a
 * step (S081 P2 follow-up, user 2026-10-14).
 *
 * What: 1 = the value written into step N of the recording track is the
 * parameter's value at its FIRST change during step N, written at once;
 * later changes in the same step are not written to it (the knob's resting
 * value is the menu value, or the next step's first change). A change made
 * while no step of the recording track is known (transport stopped, or
 * before the first step after a playhead break) is written at the start of
 * the next step. 0 = the S081 P1 rule: the value the parameter holds when
 * step N ends.
 * Why: a step's automation plays back at the step's start. The P1 rule
 * recorded the value at the step's end, so every recorded move played back
 * up to one step early; the first change sits at the beginning of the
 * step's motion. Both rules write at most one value per step and target.
 * Affiliates: LiveRecord.c liveRec_paramIn(), liveRec_drainRing(),
 * liveRec_stepEnd(). No RAM either way.
 */
#define LIVEREC_AUTOMATION_FIRST_CHANGE 1

/*
 * MIDI configuration (S083).
 *
 * What: compile-time sizes and budgets for the rebuilt Core/MIDI modules.
 *  - MIDI_USB_RX_RING_SIZE: entries in the USB-in message ring
 *    (usb_midi_core.c). Each entry is one 6-byte MidiMsg. Power of two,
 *    at most 256 (the read/write indices are uint8_t).
 *  - MIDI_USB_DRAIN_PER_PASS / MIDI_DIN_DRAIN_PER_PASS: messages (USB) and
 *    bytes (DIN) midiIn_service() takes per main-loop pass.
 *  - MIDI_ARRIVAL_MAX_AGE_US: oldest arrival age (us) used for live-record
 *    placement; older notes fall back to processing time (the 16-bit stamp
 *    wraps every 65.5 ms).
 * Why: S083 Q13 (b) keeps the USB ring scalable here. 128 entries hold
 * eight full USB packets of 16 events; with drop-newest on overflow and a
 * 16-message drain per pass a dense DAW stream is not lost.
 * RAM: MIDI_USB_RX_RING_SIZE x 6 B SRAM1 (768 B at 128, accepted
 * 2026-10-21). Raising it is a new RAM allocation and needs the user's
 * acknowledgement (MEMORY.md RAM Allocation Approval Policy).
 * Affiliates: usb_midi_core.c/h, MidiIn.c, MidiNotes.c (B), LiveRecord.c.
 */
#define MIDI_USB_RX_RING_SIZE      128u
#define MIDI_USB_DRAIN_PER_PASS    16u
#define MIDI_DIN_DRAIN_PER_PASS    16u
#define MIDI_ARRIVAL_MAX_AGE_US    20000u

/*
 * NRPN receive contexts per port (S083, plan 3.5). One context holds the
 * selected NRPN number of one channel (3 B). Only G and voice channels use
 * NRPN, so at most 8 channels are meaningful. RAM: 2 x 8 x 3 = 48 B SRAM1
 * (approved). Affiliate: MidiControl.c.
 */
#define MIDI_NRPN_CONTEXTS         8u

/*
 * MIDI Learn (S083 C4, F36). MIDI_LEARN_MAX_ENTRIES: table rows (4 B each,
 * 512 B SRAM1 at 128, approved). Raising it is a new RAM allocation and
 * also grows settings.cfg (24 + entries lines, uint8_t line count: at most
 * 231). MIDI_LEARN_FULL_SHOW_MS: how long `FUL` shows when a learn is
 * refused because the table is full. Affiliates: MidiLearn.c, filesystem.c.
 */
#define MIDI_LEARN_MAX_ENTRIES     128u
#define MIDI_LEARN_FULL_SHOW_MS    1000u

/*
 * MIDI note modes (S096 P3, plan §4.2; SRAM approved 2026-11-17, "every key,
 * full detail"). MIDI_NOTEMODE_KEYS: held keys per group (a note number can
 * be held once per group, so 128 never overflows). MIDI_NOTEMODE_GROUPS: one
 * per slot at most (a group needs at least one voice slot). RAM: 6 x (4 +
 * 128 x 3) + 6 x 8 + 4 = 2,380 B SRAM1. Affiliate: MidiNoteModes.c.
 */
#define MIDI_NOTEMODE_KEYS         128u
#define MIDI_NOTEMODE_GROUPS       6u

/*
 * Parameter transmit interval (S083 plan 3.9 C, R5): the minimum time
 * between two parameter messages of a knob sweep (the latest value of the
 * pending target is sent). A full NRPN is 9 bytes, ~2.9 ms on DIN; 10 ms
 * keeps clock and notes undisturbed in the 64-byte DIN FIFO.
 */
#define MIDI_OUT_PARAM_INTERVAL_MS 10u

//if 1 the amp EGs will be calculated on a per sample basis
//takes too much calcuklation time
//if 0 they are calculated for each dma buffer once, only a smoothing LP will be calculated in the sync loop
#define AMP_EG_SYNC 0

//if 1 the 3 drum voices will have the option to mix the mod osc with the main osc, instead of modulating it
#define ENABLE_MIX_OSC 1
#define ENABLE_DRUM_SVF 1

// TODO DSP_PORT - should be declared in sequencer.h, some oscillator junk needs this defined for now.
#define SEQ_DEFAULT_NOTE 63

/*
 * Session-062 dynamic Pattern storage sizing and playback defaults.
 *
 * PAT_STACK_SIZE is the number of 32-byte bitmap-tracking units reserved for
 * one Scene's future dynamic event pool. The pool therefore occupies
 * PAT_STACK_SIZE * 32 bytes, while PatternData keeps its free bitmap at the
 * full 512-byte width for the complete 14-bit address space. The initial 256
 * units provide an 8,192-byte pool; changing this to 512 later expands the
 * pool without changing the address-entry or bitmap representation.
 *
 * PAT_DEFAULT_NOTE and PAT_DEFAULT_VELOCITY are Pattern-owned values used by
 * the sequencer when a triggered step has no corresponding special. They are
 * intentionally separate from the legacy MIDI and roll constants even though
 * their initial numeric values match them.
 *
 * Inputs: compile-time configuration only. Outputs: PatternData region size,
 * bitmap initialization, and the Step-B½ sequencer trigger defaults.
 * Affiliates: PatternData.c and sequencer.c.
 */
#define PAT_STACK_SIZE           256u
/*
 * Permanent Pattern pool swap block (S075, updated S079).
 *
 * What: the top 34 chunks (136 B, one maximum dynamic block with 7 specials
 * and 63 automation entries) of every Scene pool are kept out of ordinary
 * allocation. Why: a copy/clear paste can always place one maximum block
 * even into a full pool (place via swap, free the old run, compact, return),
 * and the block is reserved for future uses. Inputs: PAT_RAW_BLOCK_MAX / 4
 * rounded up (S079). Outputs: allocator bound (PAT_POOL_ALLOC_CHUNKS), swap
 * byte offset, and the usage-percent denominator. Affiliates: PatternData.c
 * pat_poolAlloc()/pat_raw*, PatternStackService.c bounds.
 */
#define PAT_POOL_SWAP_CHUNKS      34u
#define PAT_POOL_SWAP_BYTES      (PAT_POOL_SWAP_CHUNKS * 4u)
#define PAT_POOL_ALLOC_CHUNKS    ((uint16_t)(PAT_STACK_SIZE * 8u - PAT_POOL_SWAP_CHUNKS))
#define PAT_POOL_SWAP_OFFSET     ((uint16_t)(PAT_POOL_ALLOC_CHUNKS * 4u))
#define PAT_DEFAULT_NOTE          63u
#define PAT_DEFAULT_VELOCITY     100u

/*
 * Pattern stack service maintenance policy.
 *
 * What: owned trailing-slack reservation with a latchable density level that
 * scales with pool occupancy, plus reactive-only compaction triggered by a
 * blocked allocation. Why: the former Tier 1/Tier 2 periodic relocation loop
 * is replaced by a finite bounded repair epoch that sleeps when converged.
 * Inputs: compile-time service policy. Outputs: bounded
 * PatternStackService.c repair and reactive work. Affiliates: patSvc_tick(),
 * patSvc_reactiveStep().
 *
 * PAT_COMPACT_SCAN_PER_TICK remains the reactive-recovery scan bound. The
 * former elastic-gap and periodic-compaction thresholds are retired because
 * repair now owns explicit trailing reservations and compaction is reactive.
 * A future resize of PAT_STACK_SIZE beyond 256 changes PATSVC_POOL_CHUNKS and
 * the backed/unbacked bitmap split. All new thresholds are expressed as
 * percentages of PATSVC_POOL_CHUNKS, so they remain valid without
 * re-architecture — only re-tuning. If this ever proves insufficient, add a
 * comment here and a note to PATTERN_DYNAMIC_STACK.md §12.
 */
#define PAT_COMPACT_SCAN_PER_TICK  16u

/*
 * Reservation-density policy thresholds (percent of PATSVC_POOL_CHUNKS).
 *
 * What: PAT_RESERVATION_REDUCE_THRESHOLD is the pool-occupancy percentage
 * above which the repair pass stops creating new trailing-chunk reservations.
 * PAT_RESERVATION_RESTORE_THRESHOLD is the percentage below which
 * reservations are re-enabled after a reduction. The gap between the two
 * provides hysteresis, preventing oscillation when occupancy hovers near a
 * boundary. Why: at high occupancy the pool cannot afford to hold chunks out
 * of general circulation; at low occupancy one reserved trailing chunk per
 * block makes in-place growth nearly free. Inputs: compile-time percentage
 * values. Outputs: PatternStackService.c density-latch transition decisions.
 * Affiliates: patSvc_updateDensityLevel(), patSvc_tick() repair epoch. A
 * future pool resize changes PATSVC_POOL_CHUNKS; these percentages remain
 * valid because the service computes absolute chunk counts at runtime.
 */
#define PAT_RESERVATION_REDUCE_THRESHOLD   70u
#define PAT_RESERVATION_RESTORE_THRESHOLD  50u

/*
 * Adaptive repair-tick budget bounds.
 *
 * What: PAT_REPAIR_SCAN_IDLE is the per-tick address-entry scan limit when no
 * AutoSave work is pending. PAT_REPAIR_SCAN_BUSY is the reduced limit when
 * AutoSave has pending semantic, non-semantic, or parameter dirty bits. Why:
 * yielding foreground cycles to the filesystem facade under AutoSave pressure
 * keeps file I/O responsive while still making bounded reservation progress.
 * Inputs: compile-time address-entry limits. Outputs: bounded
 * PatternStackService.c repair scans. Affiliates: patSvc_repairBudget(),
 * autosave_maskHasDirty(), autosave_patternDirtyMask(), and
 * autosave_nonSemanticPatternDirtyMask().
 */
#define PAT_REPAIR_SCAN_IDLE   16u
#define PAT_REPAIR_SCAN_BUSY    4u


#define EG_SPEED 	1;//0.04125f
#define PITCH_AMOUNT_FACTOR 32

/* MEMTEST_ENABLED: if 1, runs memtest_run() at boot before normal init
** of menu/preset, displaying flash sector layout, dual-bank status,
** application boundary, sample-region contents. Read-only by default;
** holding BAR1 (PB7 GPIO, the SW43 button) at boot enables a
** destructive erase+write probe of sector 11 only. Set to 0 for
** production builds. */
#define MEMTEST_ENABLED      1

/* -----------------------------------------------------------------------
** Firmware version
** ----------------------------------------------------------------------- */
#define FIRMWARE_VERSION     "0.01"

/* -----------------------------------------------------------------------
** Flash layout
** Bootloader: sector 0 @ 0x08000000 (32KB)
** Application: sector 1+ @ 0x08008000
** ----------------------------------------------------------------------- */
#define APP_FLASH_ORIGIN     0x08008000UL

/* -----------------------------------------------------------------------
** Clock
** Running on 16MHz internal HSI.
** SysTick: 4kHz canonical LXR mainboard tick (`systick_ticks`).
** TIM6: 1kHz front-panel/service heartbeat (`time_sysTick`).
** ----------------------------------------------------------------------- */
#define SYSCLK_HZ            216000000UL
#define TIMEBASE_HZ          4000
#define SYSTICK_HZ           TIMEBASE_HZ
#define FRONTPANEL_TICK_HZ   1000
#define SYSTICK_TICKS_PER_MS (SYSTICK_HZ / 1000)

/* -----------------------------------------------------------------------
** VOICE overlay, Effect-page underline, and UI hold-gesture timing.
**
** What: three tunable constants governing the VOICE-page held-step
** automation overlay (S066) and the automation-presence search shared by the
** VOICE and Effect pages (S074). BUTTON_HOLD_DELAY_MS is the common short
** long-press threshold shared by every UI gesture that distinguishes a hold
** from a tap; the current default is 200 ms. VOICE_AUTOMATION_UNDERLINE_QUIET_MS
** is the quiet period before reapplying a value underline after a rapid pot
** edit. VOICE_AUTOMATION_SCAN_STEPS_PER_PASS bounds the asynchronous Pattern
** search to four step reads per foreground pass on both pages: a VOICE page
** reads its one track (128 steps, 32 passes); the Effect page reads all
** seven tracks of the viewed Pattern (896 steps, 224 passes).
**
** Why: timing belongs in config.h so one clean rebuild applies the same
** thresholds to every UI path. The search budget also keeps the worst case at
** 4 * 63 = 252 automation-entry comparisons per pass on either page.
**
** Inputs: none (compile-time constants). Outputs: buttonHandler and Menu UI
** timing/search policy. Affiliates: time_sysTick, buttonHandler_tick(),
** va_scanService(), and menu_serviceRuntimeWidgets().
** ----------------------------------------------------------------------- */
#define BUTTON_HOLD_DELAY_MS                 200u
/*
 * Double-click detection window (S077 P2 §4.2, Q7).
 *
 * What: the maximum milliseconds between the first and second press of the same
 * button for the second press to count as a double-click. Why: PERF SEQ
 * double-click triggers realignment. The timeout is short enough to avoid false
 * positives during rapid Scene switching but long enough for a deliberate
 * double-tap. Inputs: time_sysTick. Output: the double-click detector's
 * wrap-safe comparison in buttonHandler.c. Domain: must stay below 32,768 for
 * unsigned 16-bit comparison. Affiliate: buttonHandler.c dblclick_onPress().
 */
#define DOUBLE_CLICK_TIMEOUT                 300u
/*
 * Per-step roll fill gate fade time (S079 P2).
 *
 * What: duration in milliseconds of the fast output-gain fade that ducks a
 * voice when a per-step roll's fill window ends before the step does
 * (roll fill < 100). Why: the roll fill must cut the sounding voice with a
 * short fade instead of altering the voice's decay parameter; keeping the
 * duration in config.h makes the feel easy to tune. Inputs: none. Outputs:
 * InstrumentManager's per-block fade step
 * (OUTPUT_DMA_SIZE / (ROLL_FILL_FADE_MS / 1000 * REAL_FS)). Affiliates:
 * instrumentManager_calcSlotAsync(), instrumentManager_requestGateDuck(),
 * InstrumentManager.c. RAM: none (compile-time).
 */
#define ROLL_FILL_FADE_MS       5u
#define VOICE_AUTOMATION_UNDERLINE_QUIET_MS  100u
#define VOICE_AUTOMATION_SCAN_STEPS_PER_PASS 4u

/*
 * Ordinary pause between autonomous autosave transactions.
 *
 * The writer compares this with the wrapping 16-bit `time_sysTick` using
 * unsigned subtraction, so it must remain below 32,768 ms. This five-second
 * cadence applies before the first runtime attempt and after an error,
 * recovery, read-only empty-mask check, or fully drained write. A successful
 * write that carries dirty bits forward uses the shorter continuation cadence
 * below instead. Neither cadence is a synchronous deadline: Load/Save pages
 * and ordinary filesystem work may defer the next background start.
 * S099 P3 (user's device test, 2026-11-20: edit, wait 5 s, power off, the
 * edit was lost): 5,000 -> 2,000 ms. The interval runs from the FIRST change,
 * and the save itself takes time after it, so a 5 s debounce could never make
 * an edit durable within 5 s. With 2 s and the faster drain
 * (AUTOSAVE_CRC_BYTES_PER_TICK, the kept winner cache) an edit is on the card
 * about 3-4 s after it is made. S099_P3_AUTOSAVE_TRACE_FIX.md §9.
 * S099 P3 §10 (device trace SD_CARD_ATS_4: still 14 s): 2,000 -> 1,000 ms,
 * with the trace flush held off while a save is pending and the drain polled
 * at full SD rate (AUTOSAVE_DRAIN_POLL_BUDGET_US).
 * S101 (device trace SD_CARD_S100, Bank 076 Scene 5 playing at a 93 % render
 * load): one parameter drain then takes 7.2-8.6 s (about 390 passes of at
 * least 1 ms each; the longest 16-20 s). The 3-4 s figure holds only at a
 * lower load: the drain's speed is bounded by the foreground share the render
 * leaves. S101_P1_CPU_INVESTIGATION.md §3.4.
 */
#define AUTOSAVE_WRITER_INTERVAL_MS 1000u
/* S108: after this interval comes due, a drain also waits for the scalar quiet
 * window (AUTOSAVE_SCALAR_QUIET_WINDOW_MS, at most AUTOSAVE_SCALAR_MAX_LATENCY_MS
 * from the epoch's first edit). */

/*
 * Lower-layer SD poll time per main-loop pass for core AutoSave storage work.
 *
 * What: while the AutoSave parameter drain, an AutoSave Pattern drain, or the
 * final sync after any operation owns the facade, filesystem_tick() repeats
 * afatfs_poll() until this many microseconds have passed, instead of polling
 * once. Why (S099 P3 §10, device trace SD_CARD_ATS_4): the bit-banged SD
 * driver clocks 16 bytes per poll, so a 512-byte sector takes 32 polls; at one
 * poll per 4-24 ms main-loop pass the 34,768-byte parameter copy took 7.2 s
 * and an edit was lost at power-off. About 1 ms moves one sector per pass.
 * A trace flush gets it only while core work waits (a save, or Load/Save),
 * to free the facade sooner; none starts while a save is pending (§0). S101: that
 * condition is now in the code (filesystem_drainPollEligible(); before S101
 * every trace flush got the burst), and Flush Finish ends its burst once
 * AsyncFATFS has nothing left to write (afatfs_isFlushed()). Each burst is
 * foreground time: at a 93 % render load 1 ms of it stretches one main-loop
 * pass to about 20 ms (S101_P1_CPU_INVESTIGATION.md §3.1). Inputs: TIM2 time.
 * Outputs: SD progress only. RAM: none (compile-time).
 */
#define AUTOSAVE_DRAIN_POLL_BUDGET_US 1000u
/*
 * S108: the burst yields to audio. While audio runs (initialised, not
 * suspended), filesystem_tick() ends the burst as soon as the audio queue has
 * a free slot, so SD polling uses only time the render does not need; the
 * pass's first poll still runs. Before audio (the boot settle) and while audio
 * is suspended (sample install) the full budget applies as before. Why: the
 * burst is outside the background CPU budget, and at an 88 % render load a run
 * of 1 ms bursts emptied the 2-slot queue during a Morph sweep.
 */

/*
 * Short pause between bounded writes while a durable backlog still exists.
 *
 * Input is Autosave.c's persistent canonical dirty record after a successful
 * target commit and normal filesystem flush. Output schedules the next complete
 * validation/drain transaction 250 ms later only when that owner still has a
 * dirty bit. Why: bounded backlog drains promptly without changing the
 * five-second debounce for new work, a complete record, or an error. This
 * remains below the 16-bit scheduler's 32,768 ms comparison limit. Affiliates:
 * filesystem_autosaveParameterDrain_tick() and its completion callback.
 */
#define AUTOSAVE_WRITER_CONTINUATION_INTERVAL_MS 250u

/*
 * Pre-audio AutoSave settle stage bounds (S090 P2, user decision D2).
 *
 * What: filesystem_settleAutosaveBlocking() drives every start-up AutoSave
 * operation to completion before audioCodec_init(). These three values bound
 * it without cutting legitimate work:
 * - BOOT_SETTLE_NO_PROGRESS_MS: an operation whose progress signature (phase,
 *   byte and row cursors, pending classes) has not changed for this long is
 *   treated as stalled. The stage then stops admitting work and lets the
 *   existing stall detectors and abort hooks unwind it; if nothing moves for
 *   another such window, boot continues with the operation still owning the
 *   facade (it finishes or aborts at runtime).
 * - BOOT_SETTLE_CAP_MS: the whole stage, about ten times the estimated worst
 *   case of legitimate pre-audio work (~10-12 s: a full scalar drain plus
 *   sixteen Pattern drains). It exists only so a card that keeps making tiny
 *   progress forever cannot hold boot indefinitely ("let the boot process
 *   finish").
 * - BOOT_SETTLE_ERROR_DUE_MS: how the stage tells a failed scalar drain from a
 *   successful one that still has work. filesystem_autosaveWriterCompleted()
 *   re-arms an ERROR with AUTOSAVE_WRITER_INTERVAL_MS (5,000 ms) and a DONE
 *   with remaining dirt with AUTOSAVE_WRITER_CONTINUATION_INTERVAL_MS (250 ms);
 *   1,000 ms lies safely between the two.
 * Why time, not polls: the existing stall detectors count polls, and the
 * pre-audio loop polls far faster than the runtime loop, so a poll threshold
 * would be a much shorter time there (S090 P2 §2.8).
 * Affiliates: filesystem_settleAutosaveBlocking(), main.c boot stage 13.
 * The 16-bit time_sysTick comparison limit (32,768 ms) does not apply: the
 * stage measures these with the 32-bit TIM2 microsecond counter.
 */
#define BOOT_SETTLE_NO_PROGRESS_MS  30000u
#define BOOT_SETTLE_CAP_MS         120000u
#define BOOT_SETTLE_ERROR_DUE_MS     1000u

/*
 * Trailing debounce for autonomous settings.cfg persistence.
 *
 * What: supplies the one-second delay restarted by every changed Global-menu
 * value or successful Bank/Scene provenance update. Why: bursts must coalesce
 * without making a synchronous SD write from Menu or Preset completion code.
 * Inputs: filesystem_markSettingsDirty() and the wrapping 16-bit time_sysTick.
 * Output/effects: the idle filesystem scheduler may start one complete keyed
 * settings write after the last change. Affiliates: filesystem_tick() and the
 * existing FS_INTERNAL_OP_SAVE_GLOBALS state machine. This interval must stay
 * nonzero and below the wrapping timer's 32,768 ms half range.
 */
#define SETTINGS_AUTOWRITE_DEBOUNCE_MS 1000u

/*
 * Bound live payload sampling inside one debounced autosave transaction.
 *
 * Input is Autosave.c's canonical mask after OR-merging the valid winner's
 * file-carried completeness bits. Output is at most this many stable payload
 * offset/value patches captured before the one transformed copy begins. Why:
 * parameter reads and patch-cache growth remain predictable even when a whole
 * Scene is dirty. The selected 1,536 entries occupy 4,608 filesystem-owned
 * bytes; beside Autosave.c's 3,856-byte canonical mask, combined storage stays
 * 8,464 bytes below the temporary 9,000-byte ceiling. It can capture about
 * three current Scenes per generation. Affiliates: Autosave.c's live-byte
 * projection and filesystem.c's parameter-drain cache.
 */
#define AUTOSAVE_PARAMETER_GETS_PER_WRITE 1536u

/*
 * Bound mutation-mask classification work performed by one foreground tick.
 *
 * Input is the retained payload scan cursor. Output advances by no more than
 * this many bit positions before returning to the main loop. This is distinct
 * from AUTOSAVE_PARAMETER_GETS_PER_WRITE: nonexistent/padding cells consume
 * scan work but no live get. Affiliates: filesystem_autosaveParameterDrain_tick().
 */
#define AUTOSAVE_MASK_BITS_PER_TICK 256u

/*
 * Bound CRC32C CPU work performed by one cooperative filesystem pass.
 *
 * Input is a contiguous interval of one 34,768-byte hidden AutoSave record.
 * Output limits initial-image generation, candidate validation, recovery, and
 * transformed-copy checksum work to this many bytes before filesystem.c yields
 * to the main loop. Why: a full-record CRC previously monopolized the
 * foreground long enough to starve audio rendering; this is a work budget, not
 * an SD transfer delay, timer interval, or filesystem pacing mechanism.
 * Affiliates: Autosave.c's bounded initial-image updater and filesystem.c's
 * AutoSave ensure/writer state machines.
 * S099 P3: 128 -> 512 bytes (the whole staging_buf, asserted in filesystem.c).
 * At 128 a 34,768-byte record took 272 passes: validating two candidates took
 * about 3.7 s and the copy about 4.8 s, so a save needed 8-9 s after its
 * debounce. The CRC is about 30 cycles a byte (bitwise CRC32C), so 512 bytes
 * is about 70 us of a pass that already runs 2-6 ms: audio keeps its main-loop
 * opportunities. S099_P3_AUTOSAVE_TRACE_FIX.md §9.
 */
#define AUTOSAVE_CRC_BYTES_PER_TICK 512u

/*
 * Retained autosave-trace capacity. The default is 64 records (512 bytes);
 * this diagnostic pass temporarily retains 2048 records (16,384 bytes) in
 * the DEV_MODE_LOGGING-only SRAM1 ring. Restore the effective value to the
 * default when the trace extension experiment is complete.
 */
#define AUTOSAVE_TRACE_RECORD_COUNT_DEFAULT 64u
#define AUTOSAVE_TRACE_RECORD_COUNT 2048u /* TEMPORARY approved expansion */

/*
 * Minimum idle interval between background autosave-trace append attempts.
 * Input is time_sysTick's wrapping millisecond clock; output keeps diagnostic
 * trace I/O below settings persistence and the autosave writer in the shared
 * filesystem scheduler. This is observability cadence only, never a writer
 * debounce or durability policy, and applies solely when DEV_MODE_LOGGING is 1.
 */
#define AUTOSAVE_TRACE_FLUSH_INTERVAL_MS 500u

/*
 * Pattern AutoSave semantic-drain timing.
 *
 * What: QUIET_WINDOW_MS is the required silence after the latest semantic
 * Pattern mutation before a snapshot is admitted; MAX_LATENCY_MS is the hard
 * ceiling from the first observed dirty-mask transition. Why: rapid editing
 * bursts should coalesce into one PAT4 generation, while sustained editing
 * must still converge. Inputs: Autosave.c's TIM2 mutation stamp and
 * filesystem.c's first-dirty stamp. Outputs: semantic Pattern scheduling
 * only; non-semantic relocation drains remain independent. These constants
 * consume no RAM and do not alter PAT4 geometry.
 */
#define AUTOSAVE_PATTERN_QUIET_WINDOW_MS  250u
#define AUTOSAVE_PATTERN_MAX_LATENCY_MS  5000u

/*
 * Scalar (parameter record) AutoSave quiet window and ceiling (S108).
 *
 * What: QUIET_WINDOW_MS is the silence required after the latest accepted
 * scalar edit before the parameter writer may start a drain; MAX_LATENCY_MS
 * is the ceiling from the first edit of the epoch, after which a drain starts
 * even while edits continue. Both are tested after the writer's own interval
 * (AUTOSAVE_WRITER_INTERVAL_MS / _CONTINUATION_INTERVAL_MS) has come due.
 * Why: a Morph, MIDI or knob sweep edits a saved value many times a second.
 * Without a quiet window the writer copied the 34,768-byte record back to back
 * for the whole sweep; on a heavy Scene those drains starved the render (13
 * underruns in a 2.3-minute CC1 sweep, SD_CARD_S108_3). With it, a sweep saves
 * once, 500 ms after it ends, and every 5 s while it lasts. One edit is saved
 * as before (the 1 s interval already exceeds the window).
 * Inputs: autosave_lastScalarMutationUs() (stamped by both scalar dirty
 * funnels, so every menu, MIDI, Morph or load edit counts), TIM2.
 * Outputs: parameter-drain admission only. No RAM (compile time).
 * Affiliates: filesystem_autosaveWriterSchedule_tick(),
 * filesystem_settleMakeDue(), AUTOSAVE_PATTERN_* (the Pattern drain's twin).
 */
#define AUTOSAVE_SCALAR_QUIET_WINDOW_MS  500u
#define AUTOSAVE_SCALAR_MAX_LATENCY_MS  5000u

/*
 * Background CPU budget for AutoSave drain and Pattern repair work.
 *
 * What: BACKGROUND_CPU_BUDGET_US_PER_MS_PLAYING is the microseconds of
 * background work allowed per millisecond of wall time while the sequencer
 * transport is running (3% CPU; 2.5% until S097 P3 §14). BACKGROUND_CPU_BUDGET_US_PER_MS_STOPPED
 * is the allowance while stopped (5% CPU). Zero disables the budget
 * (unlimited -- debugging only).
 *
 * Why: bounds aggregate background CPU so audio processing, sequencer timing,
 * and UI responsiveness are not impacted by AutoSave or Pattern maintenance.
 * Inputs: compile-time microsecond-per-millisecond rates. Outputs:
 * filesystem_backgroundBudgetAvailable() admission and
 * filesystem_backgroundBudgetCharge() accounting. Affiliates: filesystem.c
 * budget state/refill/drain gates, PatternStackService.c repair gating, and
 * seq_isRunning(). These constants consume no RAM.
 */
#define BACKGROUND_CPU_BUDGET_US_PER_MS_PLAYING  30u
#define BACKGROUND_CPU_BUDGET_US_PER_MS_STOPPED  50u

/*
 * Session-065 pending automation handoff and PatternTrace geometry.
 *
 * What: reserve one 4-byte pending automation record per queued ISR event and
 * one eight-byte DEV-only PatternTrace record per retained trace event. Why:
 * TIM3 must publish automation without doing descriptor/runtime work, while
 * foreground filesystem code needs a bounded diagnostic history. SRAM cost:
 * SEQ_PENDING_BUF_COUNT * 4 = 512 bytes in SRAM1 plus one 32-record trace ring
 * of 256 bytes only when DEV_MODE_LOGGING is enabled. Affiliates: sequencer.c,
 * PatternTrace.c, and filesystem.c.
 */
#define SEQ_PENDING_BUF_COUNT       128u
#define PAT_TRACE_RECORD_COUNT      32u
#define PAT_TRACE_FLUSH_INTERVAL_MS 1000u

/* -----------------------------------------------------------------------
** Display — WS0010 OLED 16×2, 4-bit parallel
**   RS  = PE12
**   E   = PE11
**   DB4 = PE7
**   DB5 = PE8
**   DB6 = PE9
**   DB7 = PE10
** ----------------------------------------------------------------------- */
#define LCD_COLS             16
#define LCD_ROWS             2

/* -----------------------------------------------------------------------
** Shift registers — SPI1 full-duplex
**   74HC595 × 5 (LED output, 40 LEDs, MSB first)
**   74HC165 × 5 (button input, 40 buttons, active HIGH)
**
**   MOSI = PA7  (AF5)
**   SCK  = PB3  (AF5)
**   MISO = PA6  (AF5)
**   LATCH/LOAD = PB2  (GPIO, active HIGH pulse)
**
**   LED bit = 39 - button_index
** ----------------------------------------------------------------------- */
#define NUM_INPUTS           40       /* shift-register buttons           */
#define NUM_OUTS             40       /* shift-register LEDs              */
#define SR_CHAIN_BYTES       5        /* 5 bytes = 40 bits                */

/* SW43 — separate GPIO (BAR1 button — new on LXR-02, no original LXR equivalent)
**   Switch = PB7  (input, active HIGH)
**   LED    = PB8  (output, active HIGH)
**
** Reserved for future firmware. Currently used at boot to gate the
** memtest write-probe (hold BAR1 at power-on → destructive sector-11
** test runs). No runtime function in normal operation.
** ----------------------------------------------------------------------- */
#define SW43_BUTTON_IDX      40       /* matches BUT_BAR1 in buttonHandler.h */

/* -----------------------------------------------------------------------
** Main encoder — digital quadrature + push switch
**   A  = PE13  (input, pull-up)
**   B  = PE14  (input, pull-up)
**   SW = PE15  (input, pull-up, active LOW)
** ----------------------------------------------------------------------- */

/* -----------------------------------------------------------------------
** Endless pots RV1-4 — analog sine/cosine outputs, sampled by ADC1
**
**   RV1: A=PB0/ADC1_IN8   B=PB1/ADC1_IN9
**   RV2: A=PC4/ADC1_IN14  B=PC5/ADC1_IN15
**   RV3: A=PC2/ADC1_IN12  B=PC3/ADC1_IN13
**   RV4: A=PC0/ADC1_IN10  B=PC1/ADC1_IN11
** ----------------------------------------------------------------------- */
#define ENDLESS_POT_COUNT       4
/* +/- raw ADC counts out of 4096 before a baselined endless pot is treated
** as intentionally moving. */
#define ENDLESS_POT_DEADZONE    10
/* Milliseconds before a moving endless pot is naively re-baselined from the
** current raw A/B values, regardless of whether it emitted a delta. TIM6
** samples at 1kHz, so this front-panel ms value is also the tick count. */
#define ENDLESS_POT_TIMEOUT_MS        10000
/* Milliseconds after the last emitted endless-pot delta before the current
** raw A/B values are cached as the new quiet baseline. */
#define ENDLESS_POT_DELTA_TIMEOUT_MS  50

/* -----------------------------------------------------------------------
** Sliders RV5-10 — single-ended linear, 0–3.3V → ADC1
**   RV5  = PA4 / ADC1_IN4
**   RV6  = PA5 / ADC1_IN5
**   RV7  = PA3 / ADC1_IN3
**   RV8  = PA2 / ADC1_IN2
**   RV9  = PA1 / ADC1_IN1
**   RV10 = PA0 / ADC1_IN0
**
**   All 14 ADC channels (sliders + endless-pot A/B) scanned continuously
**   via ADC1 DMA circular buffer.
** ----------------------------------------------------------------------- */
#define ADC_POT_COUNT        6        /* sliders RV5-RV10                 */
#define ADC_POT_HYSTERESIS   0       /* raw counts dead-band (~1%)       */
/* Deadzone for slider pots, in raw 12-bit ADC counts.
** Below this value output clamps to 0.0f; above (4095 - SLIDER_DEADZONE)
** output clamps to 1.0f. */
#define SLIDER_DEADZONE      50
/* Log taper depth for slider gain mapping (dB).
** 0 dB = linear. Higher values give more "audio taper":
** finer control near low volumes, steeper rise near the top.
**
** adcPots.c builds a 4096-entry LUT from this value at boot. Changing this
** define still changes the curve, but the main loop no longer pays repeated
** powf() cost while audio is running. */
#define SLIDER_LOG_TAPER_DB  30.0f

/* -----------------------------------------------------------------------
** ADC DMA buffer layout (14 channels total, indices into adc_dma_buf[])
**   [0]  IN0  PA0  RV10
**   [1]  IN1  PA1  RV9
**   [2]  IN2  PA2  RV8
**   [3]  IN3  PA3  RV7
**   [4]  IN4  PA4  RV5
**   [5]  IN5  PA5  RV6
**   [6]  IN8  PB0  RV1-A
**   [7]  IN9  PB1  RV1-B
**   [8]  IN10 PC0  RV4-A
**   [9]  IN11 PC1  RV4-B
**  [10]  IN12 PC2  RV3-A
**  [11]  IN13 PC3  RV3-B
**  [12]  IN14 PC4  RV2-A
**  [13]  IN15 PC5  RV2-B
** ----------------------------------------------------------------------- */
#define ADC_DMA_BUF_LEN      14

/* Slider indices into adc_dma_buf */
#define ADC_IDX_RV10         0
#define ADC_IDX_RV9          1
#define ADC_IDX_RV8          2
#define ADC_IDX_RV7          3
#define ADC_IDX_RV5          5   /* PA5 IN5 — physical RV5 slider */
#define ADC_IDX_RV6          4   /* PA4 IN4 — physical RV6 slider */

/* Endless-pot indices into adc_dma_buf */
#define ADC_IDX_RV1A         6
#define ADC_IDX_RV1B         7
#define ADC_IDX_RV4A         8
#define ADC_IDX_RV4B         9
#define ADC_IDX_RV3A         10
#define ADC_IDX_RV3B         11
#define ADC_IDX_RV2A         12
#define ADC_IDX_RV2B         13

/* Endless-pot A/B index pairs [pot][0=A, 1=B] */
#define ADC_IDX_ENDLESS_A(n)  ((const uint8_t[]){ADC_IDX_RV1A, ADC_IDX_RV2A, \
                                ADC_IDX_RV3A, ADC_IDX_RV4A}[n])
#define ADC_IDX_ENDLESS_B(n)  ((const uint8_t[]){ADC_IDX_RV1B, ADC_IDX_RV2B, \
                                ADC_IDX_RV3B, ADC_IDX_RV4B}[n])

/* -----------------------------------------------------------------------
** DSP / Audio configuration
**
** Mirrors original LXR mainboard config.h. Values match the original
** so the DSP source files port verbatim. Numbers below are NOT to be
** treated as LXR-02 specific defaults — they are the original LXR
** values, present here so the DSP code compiles unchanged.
**
** NUM_VOICES = 3 is the count of "drum" voices using DrumVoice.c. The
** total voice count is 6 (3 drums + 1 snare + 1 cymbal + 1 hihat). This
** discrepancy is original and intentional — keep as-is.
** ----------------------------------------------------------------------- */
#define NUM_VOICES           3
#define DMA_MODE_ACTIVE      1
/* OUTPUT_DMA_SIZE matches the effective LXR-master DSP/control block size.
** AudioCodecManager.h defines DMA_MODE_ACTIVE only after including config.h,
** so the reference's later #if DMA_MODE_ACTIVE override does not reduce this
** to 16 during the normal audio build. The F765 codec layer packs several of
** these reference blocks into one larger DMA half below. */
#define OUTPUT_DMA_SIZE      32   /* DSP frames per mixer block (0.73ms @ 44108Hz) */
/* Hardware frames per DMA half. 96 is the measured stable session-023
** compromise: enough queue slack for foreground UI/storage bursts while each
** hardware slot remains exactly three canonical 32-frame DSP/control blocks.
** 128 requires enlarging the 4KB .dma_nocache MPU/linker window; 64 reduced
** slack enough to freeze/glitch during pattern load testing. */
#define AUDIO_DMA_FRAMES     96   /* hardware frames per DMA half (2.18ms @ 44108Hz) */
#if (AUDIO_DMA_FRAMES % OUTPUT_DMA_SIZE) != 0
#error "AUDIO_DMA_FRAMES must be an integer multiple of OUTPUT_DMA_SIZE"
#endif
#define USE_DAC2             1
#define I2S_TEST_TONE        0   /* 1 = bypass DSP and emit four-output sine test */
#define I2S_TEST_TONE_HZ     440.0f
#define AUDIO_RENDER_IN_DMA_ISR 0 /* 1 = diagnostic only; full mixer in DMA ISR can starve UI */

/*
 * Idle-time filesystem budget during a background Bank load (S082 P2 fix 3).
 *
 * What: the longest stretch, in microseconds, that the main loop may spend
 * running extra filesystem_tick() calls in one pass while both audio render
 * slots are full and a background Bank load owns the busy facade.
 * Why: with audio playing, one filesystem step per main-loop pass makes a
 * 16-Scene Bank load take tens of seconds; the full-queue window (up to one
 * 2.18 ms slot) is otherwise spent spinning. The loop also stops the moment
 * a render slot frees, so audio is delayed by at most one filesystem step.
 * Tune only from hardware evidence (per-child load time, underrun count).
 * Accessors: main_serviceBackgroundLoadIdle() (main.c).
 */
#define BG_LOAD_IDLE_FS_BUDGET_US  200u

/*
 * Load/Save idle-time filesystem budget (S090 P5 F2).
 *
 * What: the same full-queue window as BG_LOAD_IDLE_FS_BUDGET_US, used while
 * a Load/Save page is open or a Load/Save command runs. 300 us is the
 * user's "50% more" (2026-11-01) over the background Bank load value.
 * Why: Load/Save browsing and saving wait on the card; the window runs only
 * while both render slots are full, so it never delays a render by more
 * than one bounded filesystem step. With the CPU widget at 99-100 % while
 * playing the window rarely opens; it costs nothing when closed.
 * Accessors: main_serviceBackgroundLoadIdle() (main.c).
 */
#define LOADSAVE_IDLE_FS_BUDGET_US 300u

/*
 * Per-tick text batch budget (S090 P5 F1).
 *
 * What: after the first row, directory entry or line of an operation tick,
 * the row/entry/line loops of the Load/Save chain keep going only while
 * less than this many microseconds (TIM2) have passed in that tick, and only
 * on bytes AsyncFATFS already holds in its cache (they stop at the first
 * wait for the card).
 * Why: those loops handled one row per main-loop pass. A 1,000-row
 * `.hcindex` therefore took >= 1,000 passes (about 2.2 s while playing) for
 * three sectors of data. 15 us is about half of one 16-byte SD burst, the
 * user's "50% more" per pass; it bounds how much longer one pass can get.
 * Before audio starts the pre-audio value applies (boot polls at loop
 * speed, nothing to protect).
 * Accessors: filesystem_batchHasTime() (filesystem.c).
 */
#define FS_LOADSAVE_BATCH_BUDGET_US  15u
#define FS_PREAUDIO_BATCH_BUDGET_US  500u

/*
 * Runtime Load/Save watchdog (S090 P5 F4).
 *
 * What: a Load/Save-owned facade operation that shows no progress (no
 * change of operation, phase, row/byte cursor, or SD block) for this long
 * while audio runs is ended with FS_STATUS_ERROR: Menu shows its error
 * overlay with the operation and phase, and the facade is released.
 * Why: user, 2026-11-01: a Scene Save that never completes is unacceptable;
 * no healthy step waits this long (the SD driver's longest wait is 5 s).
 * Kept in 64 ms units in one byte (FS_LOADSAVE_WATCHDOG_MS / 64 < 256).
 * Accessors: filesystem_loadSaveWatchdog() (filesystem.c).
 */
#define FS_LOADSAVE_WATCHDOG_MS  12000u

// wether to interpolate the oscillator wavetables or not
// TODO DAC_PORT - I think ok to leave this, setting to 0 will cause other ifndef
// errors further along, it isn't really a viable option any more.
#define INTERPOLATE_OSC 1
#define INTERPOLATE_FM_OSC 1

/* Maximum number of oscillator waveform targets that may use waveform
** interpolation in one 32-frame DSP block. Extra eligible targets snap to
** their integer waveform ID for that block to bound CPU cost. This keeps user
** samples eligible for interpolation while preventing every modulated voice
** from doubling oscillator render work at once. */
/* S095 P1: one of the two is locked while an Effect type-change feed runs
   (effects_feedSlotLock()). */
#define OSC_WAVE_INTERP_MAX_ACTIVE 2u


/* SYNTH_FS — omit. Original was the StdPeriph enum I2S_AudioFreq_44k passed
**           to CodecInit(SYNTH_FS). Our register-level I2S init in
**           audioTest.c writes I2SPR directly. Not used anywhere downstream. */

/* REAL_FS / REAL_FS2 — actual sample rate produced by our PLLI2S+prescaler.
**   PLLI2SCLK = 16MHz × 271 / 16 / 2 = 135.5 MHz
**   I2SPR: MCKOE=1, ODD=0, I2SDIV=6, 24-bit (CHLEN=1)
**   Fs = 135,500,000 / (256 × (2×6 + 0)) = 44108.0729 Hz
**   (NOT the original's 44002.76 — different PLLI2S config) */
#define REAL_FS    ((float)44108.07291666667f)
#define REAL_FS2   (REAL_FS / 2.f)

/* LED_BLINK_TIME — omit. Defined in original mainboard config.h but never
**                 referenced in any mainboard source file. The AVR side
**                 had its own definition (250ms / 16.384 tick ratio).
**                 Add a fresh one if/when our LED-blink logic needs it. */

/* -----------------------------------------------------------------------
** Memory placement attributes for DSP hot data
**
** Original LXR puts hot-path DSP state in CCM via INCCM (loaded from
** flash) and INCCMZ (zero-init). On STM32F765 the equivalent memory is
** DTCM — same single-cycle access, no DMA accessibility, smaller working
** set than the F4 CCM (128KB vs 64KB on F4 — bigger here).
**
** INDTCM  — placed in DTCM, initialised from a flash copy at startup
** INDTCMZ — placed in DTCM, zero-initialised at startup
**
** INCCM and INCCMZ are aliased to INDTCM/INDTCMZ so DSP source files
** that use the original LXR macros port verbatim. New LXR-02 code
** should use INDTCM/INDTCMZ directly to make the placement explicit.
**
** ⚠ DTCM is NOT DMA-accessible. Anything touched by DMA — audio
**   buffers, ADC scan buffer, USB endpoints — MUST stay in plain SRAM1.
**   Do not tag DMA buffers with INDTCM/INDTCMZ.
** ----------------------------------------------------------------------- */
#define INDTCM  __attribute__((section(".dtcm")))
#define INDTCMZ __attribute__((section(".dtcmz")))

/* ITCM hot-code placement switches.
**
** Oscillator placement is enabled for CPU monitor A/B testing. Filter and
** distortion placement stay disabled because the forced out-of-line ITCM pass
** measured worse on the hardware CPU monitor.
*/
#ifndef ENABLE_OSC_INITCM_CODE
#define ENABLE_OSC_INITCM_CODE 1
#endif

#ifndef ENABLE_EFFECT_INITCM_CODE
#define ENABLE_EFFECT_INITCM_CODE 0
#endif

#if ENABLE_OSC_INITCM_CODE
#define INITCM  __attribute__((section(".itcm")))
#else
#define INITCM
#endif

#if ENABLE_EFFECT_INITCM_CODE
#define INITCM_EFFECT __attribute__((section(".itcm")))
#define INITCM_EFFECT_NOINLINE __attribute__((section(".itcm"), noinline, noclone))
#else
#define INITCM_EFFECT
#define INITCM_EFFECT_NOINLINE
#endif

#define INITCM_NOINLINE INITCM_EFFECT_NOINLINE

/* Compatibility aliases for verbatim porting from original LXR DSP src. */
#define INCCM   INDTCM
#define INCCMZ  INDTCMZ

#endif /* CONFIG_H_ */
