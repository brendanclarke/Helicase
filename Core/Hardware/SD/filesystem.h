/*
 * Core/Hardware/SD/filesystem.h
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
 * filesystem.h - public SD filesystem facade for the LXR-02 port.
 *
 * Non-SD client code should include this header only. The asyncfatfs,
 * raw SD, and bit-banged SPI headers are private implementation details.
 */
#ifndef FILESYSTEM_H_
#define FILESYSTEM_H_

#include <stdbool.h>
#include <stdint.h>
#include "InstrumentManager.h"
#include "SceneData.h"

typedef enum {
    FS_FILE_KIT = 0,
    FS_FILE_SCENE,
    FS_FILE_BANK,
    FS_FILE_PATTERN,
    FS_FILE_MORPH,
    FS_FILE_PERFORMANCE,
    FS_FILE_ALL,
    FS_FILE_SETTINGS,
    FS_FILE_SAMPLES,
} fs_file_type_t;

#define FS_TEST_NAME_MAX 48u
#define FS_TEST_RESULT_BYTES 4u

typedef enum {
    FS_TEST_RESULT_BYTES_READY = 0,
    FS_TEST_RESULT_DIRECTORY
} fs_test_result_kind_t;

typedef enum {
    FS_STATUS_IDLE,
    FS_STATUS_BUSY,
    FS_STATUS_DONE,
    FS_STATUS_ERROR,
} fs_status_t;

typedef enum {
    FS_OP_NONE,
    FS_OP_LOAD,
    FS_OP_SAVE,
    FS_OP_SCAN_KITS,
    FS_OP_SCAN_INSTRUMENTS,
    FS_OP_LOAD_NAME,
} fs_op_kind_t;

typedef enum {
    FS_MOUNT_RESULT_UNKNOWN = 0,
    FS_MOUNT_RESULT_READY,
    FS_MOUNT_RESULT_NO_CARD,
    FS_MOUNT_RESULT_CARD_INIT_FAILED,
    FS_MOUNT_RESULT_UNSUPPORTED_CARD,
    FS_MOUNT_RESULT_MOUNT_FAILED,
} fs_mount_result_t;

typedef enum {
    FS_STALE_WARNING_NONE = 0,
    FS_STALE_WARNING_ALL,
} fs_stale_warning_source_t;

/*
 * Root numbered-library domains served by the one generalized name cache.
 * Kit, root Scene, root Bank, and root Pattern indexes preserve slot order,
 * including blank slots, so
 * callers can reconstruct the visible `NNN Name` folder key. Instrument
 * indexes remain typed and are requested through their existing API because
 * their rows are alphabetically sorted files rather than numbered folders.
 */
typedef enum {
    FS_LIBRARY_INDEX_KIT = 0,
    FS_LIBRARY_INDEX_SCENE,
    /* Root Bank uses the same slot-preserving cache/index contract. */
    FS_LIBRARY_INDEX_BANK,
    /* Root Pattern uses numbered LFN files and the same slot cache. */
    FS_LIBRARY_INDEX_PATTERN,
} fs_library_index_kind_t;

typedef void (*fs_completion_cb_t)(void);

/*
 * Temporary boot diagnostic callback for the resident-name writer.
 *
 * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the user
 * to assess how operations are proceeding. It does not and should not ever add
 * additional file interaction steps, since the diagnostic may be used to
 * assess in-situ file procedures.
 *
 * phase identifies the live HCNAMES state: 0=root/open request, 1=open wait,
 * 2=row streaming, 3=close wait, 4=final media flush, 5=done, and 6=error.
 * row is the next fixed-order SRAM row to write (0..144). The callback is
 * observational only and must not start or acknowledge filesystem operations.
 * It exists to locate the current hardware boot freeze and should be removed
 * after the stalled phase has been confirmed.
 */
typedef void (*fs_hcnames_diag_cb_t)(uint8_t phase, uint16_t row);

/*
 * Temporary operation codes returned by filesystem_getBootDiagnostic().
 *
 * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the user
 * to assess how operations are proceeding. It does not and should not ever add
 * additional file interaction steps, since the diagnostic may be used to
 * assess in-situ file procedures.
 *
 * Stage 12 can contain a Bank-name repair followed by Bank, Scene, or Kit
 * payload loading and a final flush. Stable public codes keep the OLED output
 * interpretable without exposing the private fs_internal_op_t enum itself.
 * FS_BOOT_DIAG_OTHER means the active operation is outside that expected boot
 * chain. Remove this diagnostic surface after the hardware stall is located.
 */
typedef enum {
    FS_BOOT_DIAG_OTHER = 0u,
    FS_BOOT_DIAG_REPAIR_NAMES = 1u,
    FS_BOOT_DIAG_LOAD_BANK = 2u,
    FS_BOOT_DIAG_LOAD_SCENE = 3u,
    FS_BOOT_DIAG_LOAD_KIT = 4u,
    FS_BOOT_DIAG_FLUSH = 5u,
} fs_boot_diag_op_t;

/*
 * Temporary phase-43 substep callback used only during hardware diagnosis.
 *
 * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the user
 * to assess how operations are proceeding. It does not and should not ever add
 * additional file interaction steps, since the diagnostic may be used to
 * assess in-situ file procedures.
 *
 * The Bank embedded-Kit quarantine path contains synchronous component calls
 * inside one filesystem phase, so the ordinary operation/phase accessor cannot
 * identify which call fails to return. The callback receives a documented
 * substep immediately before that call begins. It must remain observational
 * and must not invoke filesystem APIs.
 */
typedef void (*fs_boot_substep_diag_cb_t)(uint8_t substep);

/*
 * Pre-audio filesystem timeout logger.
 *
 * DEV_MODE_LOGGING writes operation codes to file for use in debugging. It
 * must never print anything to the screen or otherwise delay operations
 * unnecessarily since logging may be used to assess timing failures in other
 * modules that might otherwise be obscured by screen write delays.
 *
 * What: Begin opens the diagnostic window, Arm copies exactly eight operation
 * bytes and restarts its deadline, TimedOut/Code expose the latched result,
 * the blocking writer abandons a timed-out owner and makes one bounded remount
 * attempt to replace `/bootlog.bin`, and End disables the policy before
 * runtime. Why: a splash-screen stall otherwise leaves no durable indication
 * of the last storage boundary entered. Inputs are fixed-width operation codes
 * and the existing filesystem/SD state; outputs are a timeout flag and, when
 * a caller confirms timeout or boot filesystem failure, an eight-byte root
 * file. A frozen `ASENSURE` timeout is the sole exception: it appends a
 * documented 64-byte RAM-only FAT/SD capsule after the same token, for a
 * 72-byte forensic file. These functions are boot/main-context APIs only, are
 * not ISR-safe, and a failed recovery never prevents startup from continuing.
 * Affiliates:
 * filesystem_tick(), the private blocking FAT helpers, main.c's pre-audio
 * ladder, and sdcard_abortTransferForBootLog().
 */
void        filesystem_bootLoggingBegin(void);
/* Public Arm starts a new operation deadline; private filesystem.c detail
 * capture may change only the retained eight-byte label inside that deadline. */
void        filesystem_bootLoggingArm(const char code[8]);
uint8_t     filesystem_bootLoggingTimedOut(void);
const uint8_t *filesystem_bootLoggingCode(void);
/* Write the retained boot failure code after either watchdog timeout or a
 * caller-confirmed boot filesystem failure; recovery is bounded and never
 * gates startup. */
uint8_t     filesystem_writeBootFailureLogBlocking(void);
void        filesystem_bootLoggingEnd(void);

/*
 * DEV_LOGGING_IWDG one-time boot entry point (config.h). Call exactly once,
 * immediately after filesystem_bootLoggingBegin(), before
 * filesystem_initCardAndMountBlocking(). It starts the STM32F765 independent
 * watchdog for this boot and, only if RCC_CSR shows the previous reset was
 * IWDG-caused and the retained SRAM2 capsule looks valid, replays that
 * capsule's boot-log code through filesystem_writeBootFailureLogBlocking()
 * before continuing. A no-op when DEV_LOGGING_IWDG is 0. Not ISR-safe; boot
 * context only. See DEV_LOGGING_IWDG in config.h for the full contract.
 */
void        filesystem_devIwdgBootCheck(void);

/*
 * Initialize and mount the SD card during pre-audio boot.
 *
 * Inputs: TIM6 millisecond timing is active and no runtime filesystem request
 * exists. Output: the bus is configured at initialization speed, held idle for
 * the warm-reset card-settle interval, initialized through the paced SD
 * command sequence, switched to transfer speed, and synchronously pumped until
 * asyncfatfs reports ready or fatal. Returns nonzero only for a ready mount.
 * This blocking API must not be called after audioCodec_init().
 */
uint8_t     filesystem_initCardAndMountBlocking(void);
void        filesystem_initAfterCardReady(void);
/*
 * Ensure the two root working-Bank autosave register files exist during
 * pre-audio boot.
 *
 * Inputs: a mounted card after the normal Bank-or-fallback ladder. Output:
 * when no resident Bank exists, return success without card I/O; otherwise
 * read HCNAMES and create only absent `/.hcprms1` or `/.hcprms2` records.
 *
 * New records are exact 34,768-byte baselines: a 64-byte validation header,
 * 3,856-byte mutation mask, 128-byte Bank section, and sixteen 1,920-byte
 * Scenes. Creation writes the current two-byte Bank restore slot plus names,
 * with mask/parameters/Effects/padding zero; `/.hcprms1` begins as the current
 * valid generation. An existing matching object is never opened for write.
 *
 * A successful return enables retained-owner dirty production and authorizes
 * filesystem_tick()'s private parameter drain. Mutation tracking is disabled
 * before setup, for no-Bank fallback, and on setup failure so boot population
 * cannot manufacture dirty work. Autosave.c owns one persistent 3,856-byte SRAM
 * record; one delayed runtime recovery validates the winner and ORs its carried
 * bits into that owner even when SRAM initially starts clean.
 *
 * Each write captures at most the configured live-byte count, makes one
 * transformed copy while calculating CRC, syncs that invalid copy, then
 * publishes/syncs CRC before writing the valid commit marker last. A successful
 * operation whose canonical mask remains dirty schedules the short 250 ms
 * continuation. Successful clean recovery/drain disarms the writer completely,
 * so no later validation, generation, CRC, or file write occurs until a retained
 * owner sets a bit; the first such bit receives the ordinary five-second
 * debounce. Errors retry after that ordinary interval. An empty merged mask
 * completes read-only: no inactive peer is replaced and generation/probe do not
 * advance.
 * If a complete FAT free-cluster search reports genuine exhaustion, partial
 * output is closed and this function returns zero rather than trapping boot in
 * a zero-byte fwrite retry.
 */
uint8_t     filesystem_ensureAutosaveFilesBlocking(void);

/*
 * Drive all start-up AutoSave work to completion before audio (S090 P2, R1).
 *
 * What: a blocking pre-audio stage, called once from main.c after
 * patSvc_init()/copyClear_init()/liveRec_init() and before
 * audioCodec_init(). It repeatedly calls patSvc_tick() and
 * filesystem_tickUncounted() with every AutoSave debounce made due and the
 * background CPU budget lifted (audio not started), until no start-up work
 * remains: the scalar recovery/dirty drain, runtime AutoSave setup, semantic
 * and non-semantic Pattern drains, the Pattern repair epoch, and a pending
 * settings.cfg write (Q3). The existing operations run unchanged and each
 * ends with its own final sync, so every record is complete and durable when
 * this returns with an idle facade (R4); a power loss at any point is covered
 * by their existing safe-write protocols (R5).
 * Bounds (D2): BOOT_SETTLE_NO_PROGRESS_MS without progress or
 * BOOT_SETTLE_CAP_MS overall stop admission and let the running operation
 * unwind (see config.h). One attempt per operation: the first failure stops
 * admission (Q2b).
 * Output: the classes still pending (0 normally). When AutoSave work is still
 * owed, the boot-settle hold is set (autosave_setBootHold()) so nothing runs
 * after boot until the user changes something. DEV logging records 's'
 * START/FAIL/END (D4: the trace is the evidence; nothing is displayed).
 * Affiliates: filesystem_backgroundBudgetAvailable(), patSvc_repairEpochIdle(),
 * autosave_bootHoldActive(), the four AutoSave/settings schedulers.
 */
uint8_t     filesystem_settleAutosaveBlocking(void);

/*
 * Repair directory tails at boot (S090 P3, D3 root cause): for the volume
 * root, /Scene, /Kit, /Bank, /Pattern, /Instrument and every subdirectory of
 * /Instrument, writes the FAT end marker right after the last live entry
 * when deleted entries follow it, so no lookup scans a tombstone tail.
 * Pre-audio only, idle facade, blocking; returns 1 when every check
 * completed. Caller: main.c after the post-mount settle.
 */
uint8_t     filesystem_trimDirectoryTailsBlocking(void);

/*
 * Library folders and library availability (S107 P3).
 *
 * filesystem_ensureLibraryFoldersBlocking(): boot only, right after the tail
 * trim. Makes /Bank, /Kit, /Scene, /Pattern, /Instrument and every Instrument
 * family root's folder exist. It only ever creates a missing directory: it
 * never deletes, renames, truncates or writes inside an existing object, and
 * a same-name file or a read failure refuses the create. Records which
 * libraries are usable. Returns 1 when every folder exists.
 *
 * filesystem_cardMounted(): nonzero when boot mounted a card (READY volume).
 *
 * filesystem_libraryAvailable() / filesystem_instrumentLibraryAvailable():
 * nonzero only with a mounted card and the library's folder confirmed by that
 * step (a family member reads its root's folder). Every library save and
 * index read refuses at once when zero; filesystem_start() refuses every
 * operation without a mounted card.
 *
 * filesystem_publishUnavailableLibraryIndex() /
 * filesystem_publishUnavailableInstrumentIndex(): when the library is not
 * available and the facade is idle, tag the shared browser cache as an empty
 * index of it (no card access) and return 1, so Menu's existing "index
 * resident" paths show an empty list. Return 0 and change nothing when the
 * library is available (or the facade is busy).
 *
 * filesystem_instrumentLibraryEmpty(): nonzero when the type's Load browser
 * has no file: the library is unavailable, or the cache holds the type's
 * complete index with no row. Menu offers the `-init-` row only then.
 *
 * filesystem_setLibraryUnavailableError(): loads the error code ("NoSD"
 * without a card, "NoDir" with one) that menu_showFilesystemErrorOverlay()
 * shows for a refused Save / Samples / Load command.
 *
 * filesystem_publishInstrumentSource(): RAM-only provenance for one voice slot
 * in every Scene of scene_mask: the source word (INSTRUMENT_INIT or
 * INSTRUMENT_DIRECT) plus the refreshed witness; INSTRUMENT_INIT also sets the
 * slot's identity row to FS_INSTRUMENT_INIT_NAME. The next HCNAMES rewrite
 * publishes it. Returns nonzero when a card is mounted (the Menu owes an
 * HCNAMES write), zero without one (nothing is ever written).
 *
 * filesystem_seedInitInstrumentNames(): boot only, card mounted and nothing
 * restored: stages INSTRUMENT_INIT on Scene 1's six Instrument rows.
 */
uint8_t     filesystem_ensureLibraryFoldersBlocking(void);
uint8_t     filesystem_cardMounted(void);
uint8_t     filesystem_libraryAvailable(fs_library_index_kind_t kind);
uint8_t     filesystem_instrumentLibraryAvailable(instrument_type_t type);
uint8_t     filesystem_publishUnavailableLibraryIndex(
                fs_library_index_kind_t kind);
uint8_t     filesystem_publishUnavailableInstrumentIndex(
                instrument_type_t type);
uint8_t     filesystem_instrumentLibraryEmpty(instrument_type_t type);
void        filesystem_setLibraryUnavailableError(void);
uint8_t     filesystem_publishInstrumentSource(uint16_t scene_mask,
                                               uint8_t slot,
                                               uint16_t source);
void        filesystem_seedInitInstrumentNames(void);

/*
 * Boot-time .hcprms candidate validation and winner selection.
 *
 * Returns nonzero when a valid winner matching the resident Bank exists.
 * Must be called after preset_loadGlobals() (active_bank known) and
 * before preset_loadBank() (reader needs the result). Inputs: mounted
 * card, BankData with active_bank set. Outputs: internal winner statics.
 * Affiliates: filesystem_autosaveBootReaderBlocking(), main.c.
 */
uint8_t filesystem_validateAutosaveWinnerBlocking(void);
/*
 * Query boot-time winner validation result.
 *
 * What: returns nonzero when validateAutosaveWinnerBlocking() found a valid
 * winner whose Bank slot agrees with settings.cfg's active_bank. Inputs:
 * internal boot-reader winner statics. Output: boolean used by main.c's
 * stage-11 decision gate. Affiliates: main.c, §4 S061_AUTOSAVE_READER.md.
 */
uint8_t filesystem_hasBootWinner(void);
/*
 * Record that the canonical Bank Load fallback path was taken at boot.
 *
 * What: sets the bank_fallback flag in the boot latch so the replay
 * function calls autosave_markResidentBankDirty() after tracking enables.
 * Inputs: called from main.c when stage 11 restores through the canonical
 * preset_loadBank() ladder instead of the autosave winner. Outputs: latch
 * flag consumed by filesystem_replayBootLatch(). Affiliates: §8
 * S061_AUTOSAVE_READER.md, filesystem_ensureAutosaveFilesBlocking().
 */
void filesystem_setBootLatchBankFallback(void);
/*
 * Boot-reader notice mask for the Menu post-boot sequencer (§9).
 *
 * What: returns AND clears the Case-3 Scene invalidation mask and the
 * bank-fallback flag. Inputs: the boot latch populated by the boot reader
 * and replay path. Outputs: the 16-bit Scene mask (each set bit = one
 * post-boot overlay) and the bank_fallback byte (1 = root notice for the
 * canonical Bank Load fallback); both latch fields clear on read so Menu's
 * one-shot sequencer drains each notice exactly once. Why: Menu must not
 * access filesystem internal state directly, and replay deliberately keeps
 * bank_fallback set until the notice sequencer consumes it (§8.3,
 * S061_AUTOSAVE_READER.md). Affiliates: menu_drainAutosaveBootNotices(),
 * fs_boot_latch, filesystem_replayBootLatch().
 */
uint16_t filesystem_bootReaderNoticeSceneMask(void);
uint8_t  filesystem_bootReaderNoticeBankFallback(void);
/*
 * Regenerate .hcnames from a validated winner record's identity fields.
 *
 * Boot-blocking recovery for a present-but-corrupt/absent .hcnames while a
 * valid .hcprms winner exists (§5.1, S061_AUTOSAVE_READER.md). Outputs:
 * nonzero after the register is rewritten via the atomic temp/rename
 * pattern with every row derived from the winner record (names, Phase C
 * sources, Instrument type text) and all refreshed flags set, and
 * fs_resident_source[]/hcnames_name_mirror[] repopulated to match.
 * Affiliates: filesystem_validateAutosaveWinnerBlocking(), the Phase 5
 * boot reader, filesystem_formatResidentNameLine().
 */
uint8_t filesystem_regenerateHcnamesFromWinnerBlocking(void);
/*
 * Boot-time autosave reader: populate resident SRAM from the winner record.
 *
 * Replaces the canonical preset_loadBank() when stage 10b proved a valid
 * Bank-matching winner: reads .hcnames (regenerating it from the record
 * when corrupt), applies the winner's Bank payload, then evaluates each
 * present Scene's nine identity rows independently — Case 1 applies the
 * winner payload, Case 2 narrow-loads a resolvable row from its library
 * source, and Case 3 empties the whole Scene when a refreshed row cannot
 * be resolved (P1). Returns nonzero when the winner restore completed;
 * zero falls back to the canonical Bank Load ladder. Affiliates: main.c
 * stage 11, validateAutosaveWinnerBlocking(), replayBootLatch(),
 * autosave_apply*(), filesystem_bootReaderNarrowLoad*().
 * Before any Case-2 narrow load, the reader preserves the complete 16-by-6
 * HCNAMES Instrument-type image for the whole traversal. Later payload
 * staging may not change the type used to resolve any remaining Instrument
 * row. This is an internal zero-growth lifetime guarantee; the public API and
 * on-card format are unchanged.
 */
uint8_t filesystem_autosaveBootReaderBlocking(void);
/*
 * Boot-blocking Pattern AutoSave reader.
 *
 * What: restores per-Scene Pattern data from the valid highest-generation
 * `.patNNa`/`.patNNb` candidate pair. Must run after the parameter reader and
 * normal Scene/Bank Pattern loads. Inputs: mounted filesystem, HCNAMES mirror,
 * and resident Pattern regions already populated by the canonical boot path.
 * Outputs: matching `@`-provenance Scenes update pat_regions[] and their
 * winning generation becomes the next drain baseline; nonmatching or invalid
 * pairs leave the existing directory/default Pattern authoritative while a
 * valid nonmatching winner still seeds the next drain baseline.
 * Affiliates: filesystem_autosaveBootReaderBlocking(),
 * filesystem_bootReaderReadPatternFile(), PatternData, and main.c.
 */
void filesystem_patternAutosaveBootReaderBlocking(void);
/*
 * Acknowledge a Pattern replacement for AutoSave continuity.
 *
 * What: invalidates sd-clean authority so the drain scheduler knows the
 * resident Pattern has diverged. The hidden-file generation is NOT reset:
 * the next drain produces a value one higher than the boot reader's winner,
 * ensuring the loaded Pattern beats any pre-existing A/B pair. Inputs: a
 * Scene index whose Pattern was just replaced by a load. Output: sd-clean
 * invalidated; no generation change and no file I/O. Affiliates: preset
 * Scene/Bank load completion, bank_invalidateSdCleanScene(), and the Pattern
 * drain scheduler.
 */
void filesystem_patternAutosaveOnLoad(uint8_t scene_index);
/*
 * Pattern drain snapshot-reading gate (S077).
 *
 * What: nonzero while the Pattern drain is reading the background region
 * snapshot (phases 2-6). Why: an overlapping paste must not overwrite pool
 * bytes while the drain streams them. The paste returns CC_RUN_WAIT at path
 * selection while this is true. Inputs: internal drain state. Output:
 * boolean. Affiliates: copyClearService.c, pat_snapshotScene(),
 * filesystem_autosavePatternDrain_tick().
 */
uint8_t filesystem_patternSnapshotInUse(void);
/*
 * Boot load driven entirely by .hcnames when it is authoritative.
 *
 * What: parses .hcnames (temp-file prelude first, then the register),
 * then requires the two special-case checks — the register Bank row is a
 * direct numeric slot equal to bank_restoreBankSlot() (the settings.cfg
 * boot Bank), and all 161 HCNAMES rows carry the refreshed witness. When both
 * hold, the register is authoritative: this function constructs the
 * whole resident state from it — the Bank container via
 * filesystem_bootNarrowLoadBank(), then every present Scene's nine rows
 * via resolve-plus-narrow-load, Bank-inherited rows from the Bank tree
 * and direct rows from their Scene/Kit/Instrument libraries, then the
 * v4 `<name>.pat` Pattern child per non-emptied Scene. Any unresolvable child of a Scene
 * applies the unbreakable rule: the Scene is not loaded, it is created
 * empty and noticed. Returns 1 on a completed authoritative load and 0
 * when either check fails or a hard failure occurs, in which case the
 * caller falls through to the canonical Bank Load unchanged.
 *
 * Why: after a menu Bank Load plus further Load/Save actions, a power
 * off before menu exit leaves every register row REFRESHED while the
 * autosave payload is still the pre-session capture (the page guard
 * holds the writer). The register is the freshest durable truth, so the
 * boot must not discard it: every correctly defined sub-child source —
 * Scene, Kit, and every single Instrument — must be respected, and a
 * partially loaded Scene must never be assembled for a later Save
 * (Session 061 Phase 2, SD_CARD_READER_4/5).
 *
 * Outputs: committed BankData and per-row resident SceneData;
 * case2/case3 latch masks, Q trace records, notice state; register
 * publication only for emptied Scenes. No new RAM. Affiliates: main.c
 * stage 11, filesystem_autosaveBootReaderBlocking() (the
 * winner-matching sibling), 061_READER_LOADED_SCENES_INVALID.md §16.
 * Before any Case-2 narrow load, the reader preserves the complete 16-by-6
 * HCNAMES Instrument-type image for the whole traversal. Later payload
 * staging may not change the type used to resolve any remaining Instrument
 * row. This is an internal zero-growth lifetime guarantee; the public API and
 * on-card format are unchanged.
 */
uint8_t filesystem_bootHcnamesAuthoritativeLoad(void);
/*
 * Flush the currently pending autosave lifecycle trace before a deliberate
 * bench-test power cycle.
 *
 * Inputs: an idle, mounted filesystem facade; output is nonzero only after
 * every pending trace batch has closed and passed the normal AsyncFATFS sync
 * gate. Why: a tester who removes power immediately after an observed
 * transaction needs a deterministic trace boundary rather than the background
 * 500 ms cadence. This is a test convenience, not a normal runtime path. When
 * DEV_MODE_LOGGING is 0 there are no pending records and this returns success
 * without opening a trace file. Affiliate: filesystem_autosaveTraceFlush_tick().
 */
uint8_t     filesystem_autosaveTraceFlushBlocking(void);
/*
 * Apply/query the persistent AutoSave policy without synchronous runtime I/O.
 *
 * Input: a settings/Menu byte normalized to OFF/ON. Output: OFF immediately
 * disables mutation production and prevents every new ensure, validation,
 * recovery, or drain start; ON retains the preference and queues asynchronous
 * setup once runtime has a resident Bank. Neither transition deletes or opens
 * a hidden file itself. An already-running autosave operation reaches its safe
 * close/flush boundary; a canonical-mask discard is deferred until an active
 * transform finishes. Why: aborting AsyncFATFS or changing CRC-covered mask
 * bytes mid-copy risks corruption. Affiliates: Menu's `ats` commit, main.c's
 * post-settings boot application, and filesystem_tick().
 */
void        filesystem_setAutosaveEnabled(uint8_t enabled);
/*
 * Suspend or resume AutoSave drain admission for a background Bank Load
 * (S082 C7, D1).
 *
 * What: one persistent flag that makes the scalar and Pattern AutoSave
 * schedulers decline new drains; an in-flight drain still reaches its next
 * safe boundary. Why: the Bank is about to be replaced and a record written
 * now would be torn. Inputs: nonzero = suspend, zero = resume.
 * Outputs: scheduler gate state. Accessors: preset background Bank Load.
 * Affiliates: filesystem_autosaveWriterSchedule_tick(),
 * filesystem_autosavePatternDrainSchedule_tick().
 */
void        filesystem_setAutosaveYield(uint8_t yield);
/*
 * Read the normalized in-memory AutoSave policy without touching storage.
 *
 * Input: none. Output: zero when hidden-record reads/writes are disabled and
 * one when they are authorized subject to the resident-Bank/runtime gates.
 * Why: boot and callers that only need policy state must not accidentally
 * trigger validation or file creation. Affiliates: main.c's optional blocking
 * ensure guard and filesystem_setAutosaveEnabled().
 */
uint8_t     filesystem_autosaveEnabled(void);
/*
 * Create/refresh one `.hcindex` file in every registry-defined Instrument
 * directory. This boot-only wrapper is valid before audio starts; normal
 * runtime SD work remains asynchronous through filesystem_tick(). It returns
 * nonzero only after every index file and the final FAT/data flush complete.
 */
uint8_t     filesystem_createBootIndexBlocking(void);
/*
 * Write the first-pass resident name register to `/.hcnames`.
 *
 * Inputs: resident BankData/Kit data after the boot load/fallback chain.
 * Output: a root SD-card text file containing fixed-order newline-delimited
 * names: one Bank row, sixteen Scene rows, sixteen embedded Kit rows, then
 * sixteen groups of six Instrument rows. Scene rows are deliberately blank in
 * this bootstrap writer because Scene identity is card-owned HCNAMES metadata,
 * not a scene_t field; successful root Scene and Bank operations subsequently
 * preserve/update them through the shared register cache. Rows with no loaded
 * object are blank. Before its create-capable write, the implementation makes
 * one read-only folded root scan: it creates only after proving HCNAMES absent,
 * refreshes one proven existing entry, and returns an error without changing
 * the card for duplicate entries or any scan/close failure. This is only a
 * bootstrap writer, not a second name store or a duplicate-repair policy.
 */
uint8_t filesystem_writeResidentNamesBlocking(
    fs_hcnames_diag_cb_t diagnostic_cb);
/*
 * Observe the active filesystem operation for the temporary boot-screen hook.
 *
 * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the user
 * to assess how operations are proceeding. It does not and should not ever add
 * additional file interaction steps, since the diagnostic may be used to
 * assess in-situ file procedures.
 *
 * Outputs: op receives one fs_boot_diag_op_t code and phase receives the
 * operation's current private state-machine phase. NULL outputs are allowed.
 * This function performs no polling, acknowledgement, or state mutation. For
 * Bank-name repair, phase 42 returns to root and phase 43 hands a successful
 * Bank Load into its payload reader without a second callback. The handoff
 * retains the original request callback; selected child Scene payloads then
 * progress through the ordinary foreground reader.
 */
void filesystem_getBootDiagnostic(uint8_t *op, uint8_t *phase);
/*
 * DEV_MODE_DIAGNOSTIC displays runtime information on the screen for the user
 * to assess how operations are proceeding. It does not and should not ever add
 * additional file interaction steps, since the diagnostic may be used to
 * assess in-situ file procedures.
 *
 * Register or clear the temporary phase-43 substep observer. Passing NULL
 * disables it. Registration changes no filesystem state or operation order.
 */
void filesystem_setBootSubstepDiagnostic(fs_boot_substep_diag_cb_t cb);
/*
 * Repair host-created long or duplicate product names before index generation.
 *
 * Inputs: a mounted card and one product namespace. Output: all accepted
 * objects in that namespace have canonical display components that can be
 * reconstructed from slot/type plus eight display cells. The implementation
 * performs one-object rename/flush steps and does not allocate a parallel
 * browser cache; FAT itself is not journaled, so this is ordered repair rather
 * than filesystem-level power-loss atomicity.
 */
uint8_t     filesystem_repairLibraryNamesBlocking(fs_library_index_kind_t kind);
uint8_t     filesystem_repairInstrumentNamesBlocking(void);
/*
 * Repair one root Bank folder and its Bank-local Scene children before load.
 *
 * Inputs: root Bank slot from the active Bank cache. Output: the selected Bank
 * directory and its immediate `00..15` children use canonical names before the
 * Bank payload reader captures Scene/Kit provenance. This prevents resident
 * state from inheriting long or duplicate host-created keys.
 */
bool filesystem_requestRepairBankNames(uint16_t slot, fs_completion_cb_t cb);
/*
 * Write one slot-ordered Kit, root Scene, root Bank, or root Pattern cache as
 * `.hcindex` at
 * boot. If the requested domain is not active in the one shared cache, the
 * implementation first performs the matching physical directory scan so a
 * missed caller scan cannot silently omit the index. Returns nonzero only
 * when the requested cache was produced and flushed; zero is not a successful
 * empty cache, including an interrupted Kit-quarantine pass.
 */
uint8_t     filesystem_createLibraryIndexBlocking(fs_library_index_kind_t kind);
/*
 * Advance the single foreground filesystem scheduler.
 *
 * What: pumps AsyncFATFS and admits one eligible background operation after
 * higher-priority work declines. Semantic Pattern AutoSave admission is
 * coalesced by the implementation's 250 ms quiet window and 5 s maximum
 * latency; non-semantic Pattern maintenance remains independently scheduled.
 * The elapsed-time background CPU budget is refilled in this scheduler and is
 * shared by scalar drain, Pattern drain, and Pattern repair: 3% while the
 * sequencer runs and 5% while stopped.
 * Input: current filesystem/runtime state and owner dirty registers. Output:
 * bounded progress with no blocking wait or filesystem ownership transfer to
 * callers. Affiliate: Autosave.c and PatternStackService.c.
 */
void        filesystem_tick(void);
/*
 * One extra filesystem step that the DEV stall observers do not count
 * (S082 P2 fix 3).
 * Inputs: none. Outputs: one filesystem_tick() step.
 * Accessors: main.c idle-time servicing during a background Bank load.
 */
void        filesystem_tickUncounted(void);
fs_status_t filesystem_status(void);
const char *filesystem_errorCode(void);
void        filesystem_ack(void);

/*
 * Select and observe the bounded runtime fast-drain policy.
 *
 * What: setFastDrain normalizes `on` to one facade-owned boolean. While set,
 * the BUSY/non-READY branch of filesystem_tick() performs the private fast
 * poll count instead of one. fastDrainActive returns that boolean.
 *
 * Why: after Menu suspends codec DMA/ISR/DSP work, released foreground time
 * can advance bit-banged SD while preserving AsyncFATFS's one-context rule and
 * the operation state machine's once-per-tick cadence.
 *
 * Inputs: zero selects ordinary drain; nonzero selects fast drain. Outputs:
 * accessor returns 0/1. Neither call polls, starts/acks an operation, changes
 * status, or invokes a callback. Foreground-only and not reference-counted.
 *
 * Ownership: Menu is the sole setter; it enables only after verified codec
 * suspend and clears before resume. Affiliates: filesystem_tick(), Menu's
 * no-playback helpers, and AudioCodecManager's suspended accessor.
 */
void        filesystem_setFastDrain(uint8_t on);
uint8_t     filesystem_fastDrainActive(void);

/*
 * Shared elapsed-time background CPU budget.
 *
 * What: filesystem_backgroundBudgetRefill() adds wall-time credit;
 * filesystem_backgroundBudgetAvailable() reports whether credit is positive;
 * filesystem_backgroundBudgetCharge() subtracts a measured work slice; and
 * filesystem_backgroundBudgetDeny() records a skipped slice for diagnostics.
 *
 * Why: scalar AutoSave drain, Pattern AutoSave staging, and Pattern repair
 * share one budget so their aggregate foreground CPU is bounded rather than
 * each subsystem independently spending the full allowance. The budget is
 * 3% during playback and 5% while stopped, as configured in config.h.
 *
 * Inputs: refill reads TIM2 and seq_isRunning(); charge reads TIM2 and takes
 * a work-class identifier. Outputs: an admission predicate and diagnostic
 * accounting only; no filesystem I/O is performed.
 * Work classes: 0 = repair, 1 = scalar drain, 2 = Pattern drain.
 * Callers: filesystem_tick(), filesystem.c drain phases, and
 * PatternStackService.c patSvc_tick().
 */
#define FS_BUDGET_CLASS_REPAIR   0u
#define FS_BUDGET_CLASS_SCALAR   1u
#define FS_BUDGET_CLASS_PATTERN  2u
#define FS_BUDGET_CLASS_COUNT    3u

void        filesystem_backgroundBudgetRefill(void);
uint8_t     filesystem_backgroundBudgetAvailable(void);
void        filesystem_backgroundBudgetCharge(uint32_t start_us,
                                              uint8_t work_class);
void        filesystem_backgroundBudgetDeny(uint8_t work_class);

/*
 * Bank operation child-progress query.
 *
 * Returns the zero-based Bank-local Scene slot currently being processed
 * by a Bank Save or Bank Load, or 0xFF when no Bank operation is active.
 * Inputs: current_op and op_bank_child_cursor. Output: the live child
 * cursor or the sentinel. Why: the Menu needs progress feedback during
 * long multi-child Bank operations so the LCD can distinguish "working"
 * from "stuck". Affiliates: menu_paintLoadSaveConfirmation(),
 * filesystem_saveBankDirectory_tick(), filesystem_loadBankDirectory_tick().
 */
uint8_t filesystem_bankChildCursor(void);
/*
 * Name of the Bank being loaded, captured at request (S082 P3 W2).
 * Accessors: the frozen Load:[Bank] screen.
 */
const char *filesystem_bankLoadDisplayName(void);

/*
 * Queue keyed settings persistence without taking filesystem ownership.
 *
 * filesystem_markSettingsDirty() records one changed Global value or durable
 * Bank/Scene provenance event and restarts the configured trailing debounce.
 * filesystem_enableRuntimeSettingsWrites() opens the autonomous settings and
 * AutoSave scheduler gates only after main.c's complete pre-audio filesystem
 * ladder; boot events remain queued until then. Inputs are current time and
 * live settings/lifecycle state. Outputs are scheduler flags only; neither
 * call opens, polls, or waits on a file. The idle filesystem_tick() later
 * reuses FS_INTERNAL_OP_SAVE_GLOBALS and its final flush gate, or begins an
 * eligible asynchronous AutoSave setup. Affiliates: Menu static Global
 * commits, Preset completion, and main.c's mounted-card boot exit.
 */
void filesystem_markSettingsDirty(void);
void filesystem_enableRuntimeSettingsWrites(void);

/*
 * MIDI Learn table persistence: midilrn.cfg (S083 §16).
 *
 * filesystem_requestMidiLearnWrite(): what: queue one full safe rewrite of
 * midilrn.cfg (midilrn.tmp, sync, remove old, rename). Why: every stored or
 * replaced Learn row must be durable at once, without a settings.cfg
 * rewrite per gesture. Inputs: none (the writer streams the live Learn
 * table). Outputs: one pending flag; no file is opened here. The idle
 * filesystem_tick() starts FS_INTERNAL_OP_SAVE_MIDILEARN as soon as the
 * facade is idle, no Load/Save command is active, copy/clear is not
 * suspending the card, and the boot gate (filesystem_enableRuntimeSettingsWrites())
 * is open. A request made during a write queues exactly one more write.
 * Caller: midiLearn_captureCc() after it stores a row (never on FUL).
 *
 * filesystem_requestLoadMidiLearn(): what: boot-only load of midilrn.cfg,
 * started by main.c right after the settings.cfg load, before audio.
 * A leftover midilrn.tmp is validated by its `lines=N` terminator and
 * promoted or discarded first; then the table is cleared and the file read.
 * A missing file is an empty table; malformed rows are skipped; a file
 * whose format/version is wrong leaves the table empty. Completion is
 * always DONE unless the facade itself fails. Inputs: completion callback
 * (NULL at boot; main.c polls and acks). Output: false if the facade is busy.
 */
void filesystem_requestMidiLearnWrite(void);
bool filesystem_requestLoadMidiLearn(fs_completion_cb_t cb);

bool filesystem_requestLoad(fs_file_type_t type, uint16_t slot, fs_completion_cb_t cb);
/*
 * Load one numbered Kit directory into every Scene selected by scene_mask.
 *
 * Inputs: direct Kit library slot 000..999, a bit per resident Scene, and completion
 * callback. Output: one asynchronous directory read whose staged payload is
 * copied into all selected Scene kits only after every instrument validates.
 * The selected index row is copied into existing operation scratch before the
 * separate typed stage begins, keeping the visible directory key stable for
 * the request. The 9,000-byte index cache remains dedicated to names; typed
 * staging is separate SRAM and does not alias the browser cache.
 * Clients: preset_loadKitForScenes() and boot through the same Preset API.
 * This cannot be folded into filesystem_requestLoad(): that generic request
 * has no scene-mask coordinate and must keep its historical active-Scene
 * compatibility behavior for non-UI callers.
 */
bool filesystem_requestLoadKitForScenes(uint16_t slot, uint16_t scene_mask,
                                        fs_completion_cb_t cb);
/*
 * Save one root Kit directory from a resident Scene.
 *
 * Inputs: direct root Kit slot, source Scene, eight-cell display name, Morph
 * projection flag, and completion callback. Output: asynchronous recursive
 * slot replacement in /Kit/. morph_projection=0 writes normal Kit endpoints;
 * morph_projection!=0 writes KitMrp's flattened current interpolation into
 * both normal and morph endpoint storage and does not rename the resident kit.
 * After the directory is durable, the filesystem rescans all of /Kit/ and
 * rewrites the complete slot-ordered `.hcindex` before invoking cb. This is
 * necessary for new, renamed, or removed numbered folders; patching only the
 * previously active cache row would leave stale index rows behind.
 */
bool filesystem_requestSaveKitDirectory(uint16_t slot,
                                        uint8_t source_scene,
                                        const char display_name[8],
                                        uint8_t morph_projection,
                                        fs_completion_cb_t cb);
/*
 * Save one root Scene directory from a resident Scene.
 *
 * Inputs: direct root Scene slot, source resident Scene, eight-cell display
 * name, and completion callback. Output: asynchronous replacement scoped to
 * same-number children under /Scene/: Scene/<NNN Name>/ with sceneset.scg,
 * embedded Kit directory, six instrument files, a named v4 Pattern child, and
 * named `.fx` v2 Effect content. The Pattern child stores the complete dynamic
 * address/pool/bitmap payload and its per-track settings. Other
 * numbered Scene directories must not be removed, regardless of how many nested
 * children they contain. The resident Scene display name updates only after the
 * directory save succeeds. After the directory is durable, the filesystem
 * rescans all of /Scene/ and rewrites the complete slot-ordered `.hcindex`
 * before invoking cb, so the index reflects the actual folder set rather than
 * only the selected save slot. The request first seeds the Kit and six
 * Instrument identity cells from the source Scene's own register rows (the
 * embedded "Kit <name>" folder and every member stem are then written from
 * those identities), so a Save entered without any prior Kit/Instrument menu
 * traversal still publishes a register that names exactly what was written
 * (Session 061, 061_READER_LOADED_SCENES_INVALID.md).
 */
bool filesystem_requestSaveSceneDirectory(uint16_t slot,
                                          uint8_t source_scene,
                                          const char display_name[8],
                                          fs_completion_cb_t cb);
/*
 * Stage one numbered Kit directory for a Preset-owned morph commit.
 *
 * Inputs: direct Kit library slot 000..999, resident Scene mask, and completion
 * callback. Output: one asynchronous directory read into filesystem-owned
 * staging with no live Scene replacement. The selected index row is retained
 * only in existing operation scratch before the separate typed stage begins;
 * this keeps the morph source immutable and does not change resident HCNAMES
 * identity. Preset reads the staged kit after
 * completion and copies only same-type morphable normal endpoints into the
 * currently loaded destination kit morph endpoints.
 */
bool filesystem_requestLoadKitMorphForScenes(uint16_t slot,
                                             uint16_t scene_mask,
                                             fs_completion_cb_t cb);
/*
 * Load one numbered root Scene directory into every selected resident Scene.
 *
 * Inputs: direct root Scene library slot 000..999, destination Scene mask, and
 * completion callback. Output: asynchronous staged Scene load; resident Scene
 * memory changes only after sceneset.scg, one embedded Kit directory, one
 * pattern file, and one effect file validate. Scene Load is explicit-OK from
 * the UI, unlike Kit Load's instant-on-scroll behavior. Its selected index row
 * is copied into existing operation scratch before separate Scene staging,
 * providing the two later directory opens and targeted HCNAMES source. The
 * name cache remains independently available throughout validation. After the
 * payload commits, the targeted HCNAMES update publishes the complete
 * committed hierarchy for every destination — the Scene row plus the embedded
 * Kit row and its six Instrument rows from the identity store — with the
 * refreshed witness staged at the same terminal boundary (Session 061).
 */
bool filesystem_requestLoadSceneForScenes(uint16_t slot,
                                          uint16_t scene_mask,
                                          fs_completion_cb_t cb);
bool filesystem_requestLoadPatternForScenes(uint16_t slot,
                                            uint16_t scene_mask,
                                            fs_completion_cb_t cb);
/*
 * Load one root Bank directory and its selected Bank-local Scene.
 *
 * Inputs: root Bank slot 000..999, resident destination Scene mask, and
 * completion callback. Output: asynchronous selected-child validation and,
 * when the Bank contains a usable child, a staged Scene load from
 * Bank/<NNN>/<SS Name>/.
 * The Bank cache remains intact through the asynchronous immediate-child name
 * repair; the child Scene stage is initialized only after that repair consumes
 * its selected row. The reader then validates only selected payloads, rather
 * than performing a recursive embedded-Kit preflight.
 * Every selected Bank-local Scene is an independent foreground-pumped
 * directory payload: its
 * embedded `Kit <name>` directory and its pattern/effect files are discovered
 * afresh before that child is read. This matters when a full Bank contains
 * different Kit names, because child `01` must never inherit child `00`'s
 * filenames. Empty Banks are successful Bank loads; callers inspect
 * filesystem_lastBankLoadLoadedScene() and run the fallback chain when no
 * child Scene was supplied. Runtime Bank Load never recursively quarantines
 * unselected embedded Kits; the shared Scene payload reader validates each
 * selected child before committing it, preserving the single callback and the
 * flexible declared Instrument/LFO payload mapping.
 */
bool filesystem_requestLoadBank(uint16_t slot,
                                uint16_t act_mask,
                                uint16_t empty_mask,
                                uint8_t flags,
                                fs_completion_cb_t cb);
/*
 * Scan one root Bank's Bank-local Scene children.
 *
 * Inputs: root Bank slot 000..999 and completion callback. Output:
 * filesystem_bankChildSceneMask() reports which two-digit 00..15 child Scene
 * folders are present after the async request completes. This is a preview
 * operation for Load:[Bank]; it does not read bankset.bcg or mutate resident
 * Scene/BankData state. Clients must verify they are still browsing the same
 * slot before applying the returned mask to LEDs.
 */
bool filesystem_requestScanBankScenes(uint16_t slot, fs_completion_cb_t cb);
uint16_t filesystem_bankChildSceneMask(void);
/* Content mask (present ∩ trigger steps) of the last Bank child preview;
 * same staleness rule as filesystem_bankChildSceneMask(). */
uint16_t filesystem_bankChildContentMask(void);
/*
 * Bank child preview scan state and disposal (Bank slot scroll).
 *
 * filesystem_scanBankScenesRunning(): nonzero while a preview scan owns the
 * facade. filesystem_cancelScanBankScenes(): asks a running scan to stop at
 * its next phase with no callback outstanding; it closes its handles, returns
 * to root and finishes ERROR (never a valid preview). No-op when none runs.
 * Accessors: Menu Bank slot, type and page changes; Bank Save OK; MIDI poll.
 */
uint8_t filesystem_scanBankScenesRunning(void);
void filesystem_cancelScanBankScenes(void);
/*
 * Menu `.hcindex` read state and disposal (S090 P1, item 7: type steps never
 * wait for a list).
 *
 * filesystem_browseReadRunning(): nonzero while the facade runs a typed
 * Instrument (FS_INTERNAL_OP_LOAD_INDEX) or numbered-library
 * (FS_INTERNAL_OP_LOAD_LIBRARY_INDEX) index read. Menu admits type steps only
 * then.
 * filesystem_cancelBrowseRead(): asks that read to stop at its next phase with
 * no callback outstanding; it closes its handle, returns to root, clears the
 * browser cache and finishes ERROR. A rebuild that the read handed off to is a
 * separate operation and is never cancelled. No-op when no index read runs.
 * filesystem_browseReadWasCancelled(): valid in the completion callback before
 * filesystem_ack(); nonzero when the read ended through that cancel.
 * Accessors: Menu's type-row handlers, the encoder gate, and
 * menu_instrumentIndexLoadComplete().
 */
uint8_t filesystem_browseReadRunning(void);
void filesystem_cancelBrowseRead(void);
uint8_t filesystem_browseReadWasCancelled(void);
/*
 * Save one root Bank directory from resident Scene memory.
 *
 * Inputs: root Bank slot, source Scene, eight-cell Bank display name, future
 * Bank-local Scene save mask, force-save selector, and completion callback.
 * Output: bankset.bcg plus selected two-digit child Scene folders. The force
 * selector bypasses card-clean child skipping; zero selects normal reuse.
 * This declaration matches the operation-scoped save policy in filesystem.c.
 */
bool filesystem_requestSaveBank(uint16_t slot,
                                uint8_t source_scene,
                                const char display_name[8],
                                uint16_t bank_scene_save_mask,
                                uint16_t empty_mask,
                                uint8_t force_save,
                                fs_completion_cb_t cb);
bool filesystem_requestSave(fs_file_type_t type, uint16_t slot, fs_completion_cb_t cb);
bool filesystem_requestLoadName(fs_file_type_t type, uint16_t slot, fs_completion_cb_t cb);
/*
 * Scan the physical Kit/, root Scene/, root Bank/, or root Pattern/
 * directory representation.
 *
 * What: clears and repopulates the single slot-ordered generalized name
 * cache from numbered directory entries. Why: boot/index maintenance still
 * needs to discover names from the card, while Load/Save browsing normally
 * enters through the corresponding `.hcindex`; a non-blank cache row is the
 * sole Kit/Scene/Bank/Pattern occupancy record. No 1,000-entry presence bitmap or FAT
 * alias table is retained. Inputs: completion callback. Output: cache rows
 * only. Kit, Scene, Bank, and Pattern no longer maintain parallel browser maps.
 */
bool filesystem_requestScanKits(fs_completion_cb_t cb);
bool filesystem_requestScanScenes(fs_completion_cb_t cb);
bool filesystem_requestScanBanks(fs_completion_cb_t cb);
bool filesystem_requestScanPatterns(fs_completion_cb_t cb);
bool filesystem_requestScanInstruments(fs_completion_cb_t cb);
/*
 * Operation-scoped authoritative identity rows.
 *
 * What: exposes logical Bank/Scene/Kit/six-Instrument identity rows shared by
 * Menu and filesystem completion code. The physical 81-byte total is BankData's
 * sole 9-byte Bank name plus this module's 72-byte Scene/Kit/Instrument block.
 * Why: resident Scene payloads deliberately contain no display names or
 * filename stems, while `.hcindex` owns its dedicated 9,000-byte name cache.
 *
 * Inputs: row 0..8 and a fixed-width eight-cell name. Outputs: Bank row zero
 * aliases BankData; other copied rows remain valid until session invalidation.
 * Affiliates: HCNAMES read/update, BankData, Kit/Instrument/Scene menus, and
 * derived filename formatting.
 */
enum {
    FS_IDENTITY_BANK_ROW = 0u,
    FS_IDENTITY_SCENE_ROW,
    FS_IDENTITY_KIT_ROW,
    FS_IDENTITY_INSTRUMENT_ROW_0,
    FS_IDENTITY_ROW_COUNT = FS_IDENTITY_INSTRUMENT_ROW_0 + 6u,
};

/*
 * Root HCNAMES provenance tokens.
 *
 * Direct numbered-library sources are 0..999 and inherit their library class
 * from the fixed HCNAMES row.  INHERIT walks Instrument -> Kit -> Scene ->
 * Bank; UNKNOWN requests ordinary boot fallback; INSTRUMENT_DIRECT uses the
 * row stem plus the committed type rather than an unstable browser index;
 * PATTERN_AUTOSAVE is a Pattern-row-only `@` provenance with no hierarchy
 * resolution as an Instrument source.
 * The value field is limited to 13 bits so bit 13 can record that the object
 * was refreshed by a completed library Load/Save while bit 15 remains the
 * asynchronous HCNAMES dirty marker.
 */
#define FS_RESIDENT_SOURCE_INHERIT           0x1fffu
#define FS_RESIDENT_SOURCE_UNKNOWN           0x1ffeu
#define FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT 0x1ffdu
/*
 * Pattern-row-only AutoSave provenance token.
 *
 * What: represents the serialized HCNAMES `@` source for a Pattern whose
 * payload lives in a hidden root `.patNNx` file. Why: the existing
 * INSTRUMENT_DIRECT token already serializes `@` for Instrument rows, but the
 * same numeric value must not make a Pattern row look like a direct
 * Instrument source during hierarchy resolution. Inputs/outputs: the token
 * is accepted only for rows 129..144 by filesystem.c's parser/validator and
 * formatter. Affiliates: Pattern AutoSave drain, boot reader, and HCNAMES.
 */
#define FS_RESIDENT_SOURCE_PATTERN_AUTOSAVE  0x1ffcu
/*
 * Scene-row provenance tokens added in S082 (no compatibility, S13).
 *
 * BANK_CHILD_BASE + NNN (`bNNN` on card): this Scene's content came from child
 * NN of root Bank NNN, which is not the Bank in row 0 — written for Scenes a
 * Merge Load kept, and for resident Scenes a Bank Save did not write.
 * EMPTY (`x` on card): the Scene was intentionally emptied by a Replace Bank
 * Load (or is non-present at a Replace Bank Save); boot treats it as an empty
 * Scene with no notice.
 * Both are valid only on Scene rows 1..16. The values sit inside the 13-bit
 * value field, above the direct-slot range (0..999) and below the existing
 * specials (0x1ffc..0x1fff), so the REFRESHED (0x2000) and DIRTY (0x8000)
 * flags are untouched.
 * Affiliates: filesystem_residentSourceValid(), _parseResidentSourceToken(),
 * _formatResidentNameLine(), _resolveResidentSource(), the boot reader,
 * AutoSave source fields (carried as plain uint16_t values).
 */
#define FS_RESIDENT_SOURCE_BANK_CHILD_BASE   0x1000u
#define FS_RESIDENT_SOURCE_BANK_CHILD_END    0x13E8u
#define FS_RESIDENT_SOURCE_EMPTY             0x1ffbu
#define FS_RESIDENT_SOURCE_REFRESHED_FLAG    0x2000u
#define FS_RESIDENT_SOURCE_DIRTY_FLAG        0x8000u
#define FS_RESIDENT_SOURCE_VALUE_MASK        0x1fffu
/*
 * "-init-" Instrument source (S107 P3; card token `i`).
 *
 * What:       FS_RESIDENT_SOURCE_INSTRUMENT_INIT marks an Instrument row whose
 *             slot holds instrumentManager_resetSlot()'s image of the row's
 *             type: an Instrument committed by the Load browser's `-init-`
 *             row, or Scene 1's boot default when nothing was restored. It
 *             names no file. FS_INSTRUMENT_INIT_NAME is the eight-cell name
 *             such a row shows and writes when it carries no name of its own.
 * Why:        S107 P3 (user, 2026-12-01): an Instrument type with no file
 *             still offers `-init-`, and a card-less session runs on reset
 *             Instruments. The boot readers rebuild such a slot without
 *             opening a file, so the source token decides, never the name: a
 *             user file named `-init-` keeps an `@` source and loads as a file
 *             (filesystem_instrumentStemIsUsable() accepts `-`).
 * Value:      0x1ffa lies inside the 13-bit value field, above the Bank-child
 *             range (0x1000..0x13E8) and below the other specials
 *             (0x1ffb..0x1fff), so REFRESHED (0x2000) and DIRTY (0x8000) are
 *             untouched. Valid on Instrument rows (33..128) only. AutoSave
 *             carries it as a plain uint16_t (autosave_extractPayloadSource()).
 * Affiliates: filesystem_residentSourceValid(), _parseResidentSourceToken(),
 *             _formatResidentNameLine(), _resolveResidentSource(),
 *             filesystem_residentInstrumentName(),
 *             filesystem_bootReaderNarrowLoadInstrument(), the two boot
 *             reader dispatch lists, filesystem_publishInstrumentSource(),
 *             preset_initInstrumentForScenes().
 */
#define FS_RESIDENT_SOURCE_INSTRUMENT_INIT   0x1ffau
#define FS_INSTRUMENT_INIT_NAME              "-init-  "

/* Read, stage, or resolve one logical HCNAMES source without direct file I/O. */
uint16_t filesystem_residentSource(uint16_t row);
uint8_t filesystem_setResidentSource(uint16_t row, uint16_t source);
/*
 * Clear one resident HCNAMES refresh witness after a Pattern mutation.
 *
 * Input: a fixed HCNAMES row. Output: the refreshed bit is cleared in the
 * filesystem-owned RAM register, or zero for an invalid row. This is a
 * RAM-only mutation; the existing HCNAMES safe-write path publishes it later.
 * Affiliate: Autosave.c Pattern dirty tracking.
 */
uint8_t filesystem_clearResidentRefreshed(uint16_t row);
uint16_t filesystem_resolveResidentSource(uint16_t row,
                                          uint16_t *resolved_row);

void filesystem_setIdentityName(uint8_t row, const char name[8]);
const char *filesystem_identityName(uint8_t row);
/*
 * Borrow one mutable identity row for the Menu character editor.
 *
 * Inputs: a valid 0..8 identity row. Output: the sole stored row, marked valid
 * before return, or NULL for an invalid selector. Why: character editing must
 * modify the authoritative operation copy directly instead of allocating a
 * second nine-byte edit buffer. Affiliates: menu_instrumentSaveName and the
 * deferred HCNAMES update at menu exit.
 */
char *filesystem_identityNameMutable(uint8_t row);
void filesystem_clearIdentityNames(void);
/*
 * Resident Instrument name-register access.
 *
 * What: the load request reads root `/.hcnames` into the dedicated 1,449-byte
 * `hcnames_name_mirror` so Menu can copy one Scene/voice name on nested
 * Instrument Load or Save entry. The update request performs the same read,
 * replaces only the Instrument row(s) selected by scene_mask/instrument_slot
 * from committed resident state, and streams the variable-length file back
 * before callback.
 *
 * Why the complete file is borrowed: `.hcnames` lines are trimmed, so changing
 * one name can change its byte length and cannot safely be overwritten at a
 * fixed byte offset. Unrelated rows are preserved from the file. No additional
 * SRAM array is allocated: both operations use the dedicated
 * `hcnames_name_mirror`, not the shared `fs_list_cache_name` browser cache.
 * A multi-Scene normal Instrument Load may set several scene_mask bits; a Save
 * passes one bit. All calls are asynchronous and return false when busy or when
 * coordinates are invalid.
 */
bool filesystem_requestLoadResidentInstrumentName(uint8_t scene_index,
                                                  uint8_t instrument_slot,
                                                  fs_completion_cb_t cb);
bool filesystem_requestUpdateResidentInstrumentNames(
    uint16_t scene_mask,
    uint8_t instrument_slot,
    fs_completion_cb_t cb);
/*
 * Browser slot-name state uses two explicit outcomes.
 *
 * What: a blank eight-cell string means the requested cache domain is not yet
 * ready; `Empty   ` means a valid loaded index proved that this slot is absent.
 * Why: UI commit gating must distinguish an unresolved coordinate from a
 * resolved empty slot. Inputs: the shared cache domain and slot row. Outputs:
 * the four numbered-library accessors below preserve that distinction.
 * Affiliates: filesystem_libraryNameCacheLoaded(), Menu's Load/Save renderer,
 * and the asynchronous index callbacks.
 */
/*
 * Borrow the selected eight-cell Instrument name after either request above.
 * The pointer is valid only while HCNAMES owns the shared cache; copy it before
 * requesting a typed `.hcindex`. Blank/invalid rows return `Empty   `.
 * Index 16 (Scene 17, while it exists) returns the S082 P1 D29 captured name.
 */
const char *filesystem_residentInstrumentName(uint8_t scene_index,
                                              uint8_t instrument_slot);
/*
 * Resident Kit name-register access.
 *
 * The load request reads `/.hcnames` into the dedicated `hcnames_name_mirror`
 * so Menu can copy one resident Scene's Kit name plus all six Instrument names
 * before `/Kit/.hcindex` replaces the shared `fs_list_cache_name` browser
 * cache. Menu retains those seven rows for the complete combined
 * Kit/Instrument session. Loads and saves only update the Menu scratch and an
 * accumulated dirty-Scene mask; they do not reopen HCNAMES. At session exit,
 * one update request replaces exactly the Kit row plus all six Instrument rows
 * for every bit in scene_mask from committed resident state, while preserving
 * every other logical row read from the variable-length file. A successful
 * request makes those seven rows
 * authoritative even when the source Scene's Bank-present bit is clear; this
 * prevents a valid Kit Save from serializing its new Kit name as a blank row.
 * Both requests are asynchronous, return false for busy/invalid input, and
 * allocate no additional persistent SRAM.
 */
bool filesystem_requestLoadResidentKitName(uint8_t scene_index,
                                           fs_completion_cb_t cb);
bool filesystem_requestUpdateResidentKitNames(uint16_t scene_mask,
                                              fs_completion_cb_t cb);
/*
 * Borrow the selected eight-cell Kit name after either Kit request above.
 * The pointer is valid only while HCNAMES owns the shared cache; callers must
 * copy it before requesting `/Kit/.hcindex`. Blank/invalid rows return
 * `Empty   `.
 * Index 16 (Scene 17, while it exists) returns the S082 P1 D29 captured name.
 */
const char *filesystem_residentKitName(uint8_t scene_index);
/*
 * Resident Scene name-register access.
 *
 * What: reads one requested Scene identity from root `/.hcnames`, or replaces
 * only Scene rows selected by scene_mask with one fixed eight-cell name. As of
 * Session 061 a Scene-op update (root Scene Load or Scene Save) additionally
 * overlays the committed Kit row and six Instrument rows of every destination
 * from the identity store, so the register names the complete hierarchy the
 * action just read or wrote; the boot reader's Case-2 Kit/Instrument narrow
 * paths build physical folder names from exactly these rows. Read-only load
 * requests are unchanged. Why: SceneData deliberately has no per-Scene
 * display-name mirror; Menu needs one name for one Scene Load/Save editor,
 * while a multi-target Scene Load must publish the one loaded directory name
 * for every destination. Inputs: Scene coordinate/mask, eight-cell display
 * name for update, optional callback. Outputs: async operations borrowing the
 * existing 1,000-row general cache; no additional cache or retained Scene-name
 * SRAM is allocated. Affiliates: Menu Scene entry, filesystem root Scene/Bank
 * load-save state machines, and filesystem_cacheCurrentResidentSceneChildNames().
 */
bool filesystem_requestLoadResidentSceneName(uint8_t scene_index,
                                             fs_completion_cb_t cb);
bool filesystem_requestUpdateResidentSceneNames(
    uint16_t scene_mask,
    const char name[8],
    fs_completion_cb_t cb);

/*
 * Copy/clear identity publication (S075).
 *
 * filesystem_identityRow(): fixed HCNAMES row of one Scene/Kit/Instrument/
 * Pattern/Effect identity (slot is used only for FS_ROW_INSTRUMENT), or
 * FS_HCNAMES_ROW_COUNT when invalid.
 * filesystem_requestCopyResidentNames(): one asynchronous HCNAMES rewrite
 * that reads `/.hcnames`, applies the copy/clear remap from
 * filesystem_copyClearRemapBegin() (remap[row] = original row whose name and
 * source the row takes, 0xFF = unchanged; copied rows lose their refreshed
 * flag), writes `.hcnamtmp` and swaps it in, then calls cb. Refused (false)
 * while the facade is busy or when no remap is active. On failure the
 * previous `.hcnames` stays intact. Client: copyClearService.c. Affiliates:
 * filesystem_copyClearRemapBegin()/End(), the shared HCNAMES update
 * transaction.
 *
 * filesystem_copyClearRemapBegin() / filesystem_copyClearRemapEnd() (S094 P3,
 * Proposal A): copy/clear's dedicated remap (161 B, inside the 1,932 B
 * fs_cc_scratch in filesystem.c). Begin clears it to 0xFF, marks it valid
 * and returns it; it always succeeds and never waits on the facade or a
 * Load/Save command. End marks it invalid. One interaction holds it from
 * its first name record to its teardown. Client: copyClearService.c.
 */
#define FS_HCNAMES_ROW_COUNT 161u
typedef enum {
    FS_ROW_SCENE = 0u,
    FS_ROW_KIT,
    FS_ROW_INSTRUMENT,
    FS_ROW_PATTERN,
    FS_ROW_EFFECT
} fs_identity_row_class_t;
uint16_t filesystem_identityRow(fs_identity_row_class_t cls, uint8_t scene,
                                uint8_t slot);
bool filesystem_requestCopyResidentNames(fs_completion_cb_t cb);
uint8_t *filesystem_copyClearRemapBegin(void);
void filesystem_copyClearRemapEnd(void);
/* Borrow the requested Scene row while HCNAMES owns the shared cache.
 * Index 16 (Scene 17, while it exists) returns the S082 P1 D29 captured name. */
const char *filesystem_residentSceneName(uint8_t scene_index);
/* Borrow the appended Pattern row for one resident Scene.
 * Index 16 (Scene 17, while it exists) returns the S082 P1 D29 captured name. */
const char *filesystem_residentPatternName(uint8_t scene_index);

/*
 * Scene 17 captured-name rows (S082 P1 D29).
 *
 * What: indices into the 10-row Scene 17 name capture: Scene, Kit, six
 * Instruments, Pattern, Effect.
 * Inputs/Outputs: row ids for filesystem_backgroundName*().
 * Accessors: Preset build (E4), filesystem save paths (E3), resident-name
 * readers for index 16 (E1.5).
 */
enum {
    FS_BACKGROUND_NAME_SCENE = 0u,
    FS_BACKGROUND_NAME_KIT,
    FS_BACKGROUND_NAME_INSTRUMENT_0,
    FS_BACKGROUND_NAME_PATTERN = FS_BACKGROUND_NAME_INSTRUMENT_0 + 6u,
    FS_BACKGROUND_NAME_EFFECT,
    FS_BACKGROUND_NAME_ROW_COUNT
};

/*
 * Capture every Scene-level name of one resident Scene into Scene 17.
 *
 * What: copies the Scene, Kit, six Instrument, Pattern and Effect rows of
 * src_scene from the HCNAMES mirror into the Scene 17 capture.
 * Inputs: resident Scene 0..15. Outputs: capture rows 0..9.
 * Accessors: preset_buildBackgroundScene() (fresh build).
 */
void filesystem_backgroundNamesCaptureScene(uint8_t src_scene);

/*
 * Capture one Instrument name into a Scene 17 slot.
 *
 * What: copies the Instrument row (src_scene, src_slot) into capture row
 * FS_BACKGROUND_NAME_INSTRUMENT_0 + dst_slot.
 * Inputs: Scene 17 slot 0..5, resident source Scene and slot.
 * Outputs: one capture row.
 * Accessors: preset_copyBackgroundSlot() (per-track build and rebuild).
 */
void filesystem_backgroundNameCaptureInstrument(uint8_t dst_slot,
                                                uint8_t src_scene,
                                                uint8_t src_slot);

/*
 * Replace one Scene 17 captured name.
 *
 * What: writes eight display cells into one capture row.
 * Inputs: row (FS_BACKGROUND_NAME_*), eight-cell name (NULL blanks it).
 * Outputs: one capture row.
 * Accessors: Kit, Instrument, Scene and Pattern Save from Scene 17 (E3).
 */
void filesystem_backgroundNameSet(uint8_t row, const char *name);

/*
 * Load or repair one registered Instrument type's browser index.
 *
 * Inputs: registered type and optional completion callback. Output: the one
 * shared cache contains that type's compact sorted stems. The fast path reads
 * `.hcindex`; a missing or structurally invalid file transparently performs a
 * selected-type physical scan and durable rewrite. The callback runs exactly
 * once after either path and observes ERROR for genuine read/scan/write faults.
 * The request performs no blocking runtime SD work and is refused only for an
 * invalid type or busy facade. Clients: nested Instrument Load, InstrumentMrp,
 * and Instrument Save entry/type transitions.
 */
bool filesystem_requestLoadInstrumentIndex(instrument_type_t type,
                                           fs_completion_cb_t cb);
/*
 * Reload one existing root-library `.hcindex` into the shared browser cache.
 *
 * Inputs: a numbered root-library kind and optional completion callback.
 * Output: the selected Kit, Scene, Bank, or Pattern slot-ordered index replaces the
 * previous cache domain while preserving blank rows. This is a read-only cache
 * restoration operation: it does not scan a directory or rewrite `.hcindex`.
 * Pure Loads use it only after their runtime apply has completed; Saves use
 * the separate filesystem-owned scan/rebuild chain after mutating a namespace.
 */
bool filesystem_requestReloadLibraryIndex(fs_library_index_kind_t kind,
                                          fs_completion_cb_t cb);
/*
 * Compatibility wrappers for callers that already name one root domain.
 * They delegate to filesystem_requestReloadLibraryIndex() and retain the same
 * read-only, slot-preserving contract.
 */
bool filesystem_requestLoadKitIndex(fs_completion_cb_t cb);
bool filesystem_requestLoadSceneIndex(fs_completion_cb_t cb);
bool filesystem_requestLoadBankIndex(fs_completion_cb_t cb);
/* Load the numbered root Pattern-file index into the shared browser cache. */
bool filesystem_requestLoadPatternIndex(fs_completion_cb_t cb);
/* True when the requested root library currently owns the shared cache. */
bool filesystem_libraryNameCacheLoaded(fs_library_index_kind_t kind);
/*
 * True when the shared cache holds a completed index of this Instrument type
 * and the facade is idle (S090 P1, 6a-i). Lets Menu reuse the index on a
 * same-type VOICE change or Morph toggle instead of reading it again.
 */
uint8_t filesystem_instrumentNameCacheLoaded(instrument_type_t type);
/* Dispose the single shared Instrument/Kit/Scene/Bank/Pattern browser cache or its
 * temporary 161-row HCNAMES view; no second name allocation exists. */
void filesystem_clearNameCache(void);

/*
 * The 9,000 B name cache as lent working storage (S075; S093 P8).
 *
 * What: the modal sample/wavetable installer (S093 P8) takes the whole
 * browser name array for one wavetable frame, tagged so every browser
 * accessor reports "not loaded" and Load/Save reloads its index on the next
 * entry. Return clears the bytes and the domain. While lent, name-cache
 * disposal requests are ignored and filesystem_start() refuses other
 * operations like a busy facade. Since S094 P3 copy/clear no longer borrows
 * it (filesystem_copyClearRemapBegin()); the loan is taken inline by
 * filesystem_installUserContentBlocking(), which is its only client.
 */
#define FS_NAME_SCRATCH_BYTES 9000u
void filesystem_returnNameCacheScratch(void);
/* Compatibility spelling retained for existing Instrument menu callers. */
void filesystem_clearInstrumentCache(void);
/*
 * Retired File/Dir diagnostic compatibility API.
 *
 * Inputs are accepted only to keep stale developer-only callers buildable.
 * Outputs are empty/false and no filesystem transaction or SRAM cache is
 * created. Affiliates: matching presetManager compatibility stubs; musical
 * Load/Save code must use its Kit/Scene/Bank/Pattern/Instrument requests instead.
 */
bool filesystem_requestScanTestFiles(fs_completion_cb_t cb);
bool filesystem_requestScanTestDirs(fs_completion_cb_t cb);
uint8_t filesystem_testFileCount(void);
uint8_t filesystem_testDirCount(void);
const char *filesystem_testFileName(uint8_t index);
const char *filesystem_testDirName(uint8_t index);
bool filesystem_requestLoadTestFile(const char *display_name, fs_completion_cb_t cb);
bool filesystem_requestLoadTestDir(const char *display_name, fs_completion_cb_t cb);
bool filesystem_requestSaveTestFile(const char *display_name, fs_completion_cb_t cb);
bool filesystem_requestSaveTestDir(const char *display_name, fs_completion_cb_t cb);
bool filesystem_requestSaveTestSimpleDir(const char *display_name, fs_completion_cb_t cb);
fs_test_result_kind_t filesystem_testResultKind(void);
const uint8_t *filesystem_testResultBytes(void);
const char *filesystem_testResultName(void);
/*
 * Load one root Instrument/ file into an explicit Scene slot.
 *
 * Inputs: resident Scene index, zero-based kit slot, registry type, shared-cache
 * index (0..999), and completion callback. Output: one asynchronous parse into
 * filesystem-owned staging; live SceneData and DSP state are unchanged until
 * Preset commits the validated payload. Client: preset_loadInstrument(). The
 * explicit Scene/slot coordinates remain immutable completion context even
 * though parsing itself is off-scene. Before staging aliases the typed cache,
 * the selected filename is copied into existing operation scratch; that one
 * request-stable key supplies the later open and HCNAMES update without an
 * additional cache or SRAM allocation.
 */
bool filesystem_requestLoadInstrument(uint8_t destination_scene,
                                      uint8_t destination_slot,
                                      instrument_type_t type,
                                      uint16_t browser_index,
                                      fs_completion_cb_t cb);
/*
 * Save one resident kit voice as a root Instrument/ file.
 *
 * Inputs: resident source Scene index, zero-based kit voice slot, display stem
 * from the Save UI, and completion callback. Output: asynchronous
 * Instrument/<stem.ext> write using the source slot's current type and
 * storageTypes instrument serializer. The source slot is a six-voice kit
 * coordinate; it is unrelated to the 000..999 library-slot numbering used by
 * Kit and Scene folders. Client: preset_saveInstrument().
 */
bool filesystem_requestSaveInstrument(uint8_t source_scene,
                                      uint8_t source_slot,
                                      const char *display_name,
                                      fs_completion_cb_t cb);
/*
 * Save one resident kit voice as a root Instrument Morph file.
 *
 * Inputs: resident source Scene/voice, edited display stem, and completion
 * callback. Output: asynchronous Instrument/<stem.ext> write using the source
 * slot's current type and Morph Save endpoint projection. The target filename
 * and overwrite rules match normal Instrument Save; retained Instrument source
 * name is not updated on completion.
 *
 * Affiliates/clients: preset_saveInstrumentMorph(), nested Save:[TypeMrp],
 * filesystem_saveInstrument_tick().
 */
bool filesystem_requestSaveInstrumentMorph(uint8_t source_scene,
                                           uint8_t source_slot,
                                           const char *display_name,
                                           fs_completion_cb_t cb);
struct kit_instrument_slot;
/*
 * Read the most recently validated staged Kit directory payload.
 *
 * Inputs: none; valid use begins after an FS_STATUS_DONE KitMrp callback.
 * Output: a filesystem-owned immutable kit image that remains valid until the
 * next filesystem operation starts. Client: Preset's morph-load commit copies
 * selected endpoint values from this staging image without letting filesystem
 * choose Scene or DSP lifecycle policy.
 */
const kit_t *filesystem_loadedKit(void);
/*
 * Read the most recently validated staged Instrument payload.
 *
 * Inputs: none; valid use begins after an FS_STATUS_DONE Instrument callback.
 * Outputs: a filesystem-owned immutable slot image that remains valid until
 * the next filesystem operation starts. The HCNAMES identity is published
 * separately through the one operation identity block; this accessor cannot
 * commit SceneData because storage must not choose DSP lifecycle order.
 */
const struct kit_instrument_slot *filesystem_loadedInstrumentSlot(void);
/*
 * Install samples/ and wavetables/ into catalogue v3 (S087 stage C; S093 P8).
 *
 * What:       one blocking pass, audio suspended by the caller: erase the
 *             sample sectors, walk samples/ (depth <= 3: files in natural
 *             order, then subfolders) into sample items, then walk wavetables/
 *             the same way where every folder holding .wav files is one table
 *             (frames in natural order), and commit the header last.
 * Why:        S087 P0 §5.2: natural order, folders, wavetables as folders; one
 *             unreadable file skips its item only; /loops is retired (every
 *             sample can loop, A6); wavetable frames are stored as 1,024-point
 *             16-bit rows and 8-bit sources are refused (S093 P8).
 * Inputs:     the card.  Outputs: catalogue v3; 1 on success.
 * Accessors:  menu_loadSamplesModal().
 * Affiliates: SampleInstall.h, storage_naturalCompare(),
 *             filesystem_parseWav(), filesystem_blockOpenDirLfn().
 * RAM:        per-depth last/best names and counters (R-C3); the existing
 *             9,000 B fs_list_cache_name is temporarily borrowed for one
 *             wavetable source frame (up to 4,096 B), then cleared and returned
 *             for Load/Save to reload (S093 P8, user-approved D8).
 */
uint8_t filesystem_installUserContentBlocking(void);

/* Return the most recent eight-character name produced by a load-name request.
 *
 * Input: none. Output: pointer to filesystem-owned storage that remains valid
 * until the next filesystem_requestLoadName() or filesystem_start() operation
 * reuses it. Client: presetManager.c legacy display-name browsing.
 */
const char *filesystem_loadedName(void);

/* Query the shared-cache-backed Kit occupancy map for a numbered kit folder.
 *
 * Input: slot is the direct Kit library index used by preset/menu code; SD
 * folder names are 000 Name through 999 Name, with underscore accepted as a
 * compatibility separator. Slot 000 is real. Output: nonzero when the active
 * shared Kit cache row is non-blank, whether it came from a scan or the
 * slot-ordered `.hcindex`. The row itself is the only occupancy record, so it
 * cannot disagree with filesystem_kitSlotName(). Clients: menu.c and any
 * future load/save UI that must show explicit Empty slots without trying to
 * open a missing directory.
 */
uint8_t     filesystem_kitSlotExists(uint16_t zero_based_slot);

/* Return the eight-character name from the shared slot-ordered Kit cache.
 *
 * Input: zero_based_slot as above. Output: filesystem-owned eight printable
 * characters plus NUL for existing kits, blank while the Kit cache domain is
 * unresolved, or the literal "Empty   " after a valid index proves absence.
 * Client: menu_repaintLoadSavePage().
 */
const char *filesystem_kitSlotName(uint16_t zero_based_slot);
/*
 * Query and read root Scene names from the same shared slot-ordered cache.
 * Scene is deliberately the standalone `/Scene/` library; Bank-local child
 * Scenes never enter this API or `/Scene/.hcindex`. A non-blank row is both
 * the display name and occupancy bit; no per-slot alias or presence storage
 * exists. A load may use one transient alias internally while reopening a
 * selected directory, but that alias is not exposed or retained per slot.
 */
uint8_t     filesystem_sceneSlotExists(uint16_t zero_based_slot);
/* Blank means unresolved Scene cache; Empty means a loaded index has no row. */
const char *filesystem_sceneSlotName(uint16_t zero_based_slot);
/*
 * Root Bank/ shared-cache queries and fallback helpers.
 *
 * Bank slots use root three-digit library numbering 000..999. The display name
 * and occupancy bit come from the active `FS_LIBRARY_INDEX_BANK` rows; no
 * per-slot presence or FAT-alias array is retained. Bank-local Scene slots are
 * not exposed here: they are two-digit child folders inside one selected Bank
 * and remain operation-local state in the Bank load/save state machines.
 */
uint8_t     filesystem_bankSlotExists(uint16_t zero_based_slot);
/* Blank means unresolved Bank cache; Empty means a loaded index has no row. */
const char *filesystem_bankSlotName(uint16_t zero_based_slot);
/* Root Pattern slots are numbered files (`NNN <name>.pat`) rather than folders. */
uint8_t     filesystem_patternSlotExists(uint16_t zero_based_slot);
/* Blank means unresolved Pattern cache; Empty means a loaded index has no row. */
const char *filesystem_patternSlotName(uint16_t zero_based_slot);
uint16_t    filesystem_firstKitSlot(void);
uint16_t    filesystem_firstSceneSlot(void);
uint16_t    filesystem_firstBankSlot(void);
uint16_t    filesystem_firstPatternSlot(void);
/*
 * Report whether the completed Bank Load committed at least one child Scene.
 *
 * The result becomes true only after the shared Scene reader validates and
 * commits a selected child, and remains available for the immediate Preset/
 * Menu completion decision. Pure Bank Load does not start an index rebuild
 * before that decision; Menu consumes this result before its later read-only
 * post-DSP Bank-index reload.
 */
uint8_t     filesystem_lastBankLoadLoadedScene(void);
/*
 * Report the exact resident Scene mask committed by the completed Bank Load.
 *
 * Inputs: the immediately completed Bank operation, after its requested mask
 * was intersected with actual 00..15 child presence. Output: a 16-bit mask of
 * successfully loaded resident Scenes, or zero for a valid empty Bank. Why:
 * Preset provenance must not relabel requested-but-missing children. The value
 * is operation scratch and must be consumed by the immediate completion
 * callback before another request starts. Affiliates:
 * filesystem_lastBankLoadLoadedScene() and on_bank_load_complete().
 */
uint16_t    filesystem_lastBankLoadSceneMask(void);
/* Bank Load children that failed with provably-invalid content.  Nonzero
 * signals Menu to show the existing filesystem error overlay after an
 * otherwise-successful FS_STATUS_DONE Bank Load. */
uint16_t    filesystem_lastBankLoadFailedSceneMask(void);
uint16_t    filesystem_lastBankLoadEmptyMask(void);
/*
 * Query whether a root Instrument save target already exists.
 *
 * What: Builds the same visible `stem.ext` component that root Instrument Save
 * will write, then checks the current Instrument/ scan cache for a
 * case-insensitive match of the same instrument type.
 *
 * Why: Menu must render persistent `OW` before the user confirms Save.
 * Numbered slots can answer from occupancy caches, but root Instrument Save is
 * filename-based and needs the extension/type rule owned by filesystem.
 *
 * Inputs: resident instrument type and the eight-character Save editor stem.
 * Outputs: nonzero when confirming would overwrite at least one on-card
 * same-casefold Instrument file.
 *
 * Affiliates/clients: menu_currentSaveWouldOverwrite(), root Instrument Save,
 * Instrument browser duplicate suppression.
 */
uint8_t     filesystem_instrumentTargetExists(instrument_type_t type,
                                              const char *display_stem);
/*
 * Query the active typed Instrument view of the one generalized 1,000-entry
 * name cache. The return value is 0..1000; it is not a per-type SRAM capacity.
 * Instrument type changes dispose/reload this same cache, so callers must not
 * retain names or create a second type-specific array.
 */
uint16_t    filesystem_instrumentCount(instrument_type_t type);
/*
 * Return the raw Instrument filename at a zero-based shared-cache row 0..999.
 *
 * Input: type/index in the active typed `.hcindex` cache. Output: an exact
 * filesystem filename used only to derive an open key; callers must not put it
 * directly in an eight-cell LCD/name field because a short stem would expose
 * `.ext`.  Use filesystem_copyInstrumentDisplayName() for UI/HCNAMES text.
 * Affiliates: filesystem_requestLoadInstrument() and Menu pool rendering.
 */
const char *filesystem_instrumentName(instrument_type_t type,
                                      uint16_t browser_index);
/*
 * Copy the UI/HCNAMES-safe eight-cell stem for one cached Instrument row.
 *
 * Inputs: active type/index and caller-owned nine-byte destination. Output:
 * the filename stem padded and NUL-terminated, never its extension. This
 * derives presentation text from the one `.hcindex` cache row and stores no
 * additional filename/key. Affiliates: nested Instrument Load display and
 * preview finalization before the existing HCNAMES exit-time write.
 */
void filesystem_copyInstrumentDisplayName(char destination[9],
                                          instrument_type_t type,
                                          uint16_t browser_index);
/* Return the one-based LCD position for a shared-cache row; LCD output caps at 999. */
uint16_t    filesystem_instrumentDisplayIndex(instrument_type_t type,
                                               uint16_t browser_index);
uint8_t     filesystem_diagOp(void);
uint8_t     filesystem_diagPhase(void);
uint32_t    filesystem_diagBytesDone(void);
fs_mount_result_t filesystem_lastMountResult(void);
uint8_t           filesystem_bootDetectedUnsupportedCard(void);

/* Session 025: stale globals are not fatal filesystem errors. The load path
** applies a safe subset/default fallback, then latches this one-shot source so
** menu.c can show "old settings" after the load UI is done. Reading clears it. */
fs_stale_warning_source_t filesystem_takeStaleGlobalsWarning(void);

#if FILESYSTEM_DIAGNOSTICS
uint8_t filesystem_diagRawCmd0(void);
#endif

#endif /* FILESYSTEM_H_ */
