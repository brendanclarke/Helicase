/*
 * AutosaveTrace.h -- bounded SRAM lifecycle trace for the autosave writer.
 *
 * This module owns a fixed-size ring of fixed-width diagnostic records and
 * the cursor bookkeeping that lets filesystem.c drain them to disk. It owns
 * no filesystem handle and performs no I/O. It exists only to show which
 * autosave lifecycle boundary was actually reached during a bench run.
 *
 * Every API is safe to call unconditionally. When DEV_MODE_LOGGING is 0 the
 * implementation supplies no-op/zero-return stubs, so production builds keep
 * no trace SRAM and perform no trace-file I/O while call sites stay simple.
 */
#ifndef AUTOSAVE_TRACE_H_
#define AUTOSAVE_TRACE_H_

#include <stdint.h>

/*
 * Fixed eight-byte record layout. Explicit offsets avoid packed-struct padding
 * questions in the on-card diagnostic stream: stage, flags, little-endian
 * tick16, and little-endian stage-specific value32 respectively.
 */
#define AUTOSAVE_TRACE_STAGE_OFFSET  0u
#define AUTOSAVE_TRACE_FLAGS_OFFSET  1u
#define AUTOSAVE_TRACE_TICK_OFFSET   2u
#define AUTOSAVE_TRACE_VALUE_OFFSET  4u
#define AUTOSAVE_TRACE_RECORD_BYTES  8u

/*
 * Retained ring capacity is owned by config.h. Keep a 64-record fallback for
 * consumers that include this header before config.h; filesystem.c drains a
 * larger configured ring in bounded staging-buffer batches.
 */
#ifndef AUTOSAVE_TRACE_RECORD_COUNT
#define AUTOSAVE_TRACE_RECORD_COUNT  64u
#endif
#define AUTOSAVE_TRACE_FILENAME      "asavetrc.bin"

/* One-byte stage codes make a raw trace readable without a separate decoder. */
typedef enum {
    AUTOSAVE_TRACE_STAGE_DIRTY = 'D',
    /*
     * One whole-Instrument dirty-mark outcome. Its flags and packed value are
     * defined below so a retained trace can distinguish "never requested"
     * from a rejected map/tracking gate even after its many D records wrap.
     */
    AUTOSAVE_TRACE_STAGE_INSTRUMENT_MARK = 'I',
    /*
     * One committed Instrument image's pre-marker gate. Preset emits this
     * after the SceneData assignment so it proves whether the caller requested
     * and invoked the whole-Instrument marker, independently of that marker's
     * own payload-map/tracking outcome record.
     */
    AUTOSAVE_TRACE_STAGE_INSTRUMENT_COMMIT = 'J',
    /*
     * One nested Instrument-menu entry milestone. It is a timing observer for
     * the `kit` label path, not an autosave mutation: Menu supplies the phase
     * in flags and the captured Scene/slot/type coordinate in value.
     */
    AUTOSAVE_TRACE_STAGE_INSTRUMENT_ENTRY = 'N',
    /* Terminal whole-Kit/Scene witness retained after a synchronous D-record burst. */
    AUTOSAVE_TRACE_STAGE_LOAD_MARK = 'L',
    AUTOSAVE_TRACE_STAGE_SCHEDULED = 'S',
    AUTOSAVE_TRACE_STAGE_ADMITTED = 'A',
    AUTOSAVE_TRACE_STAGE_VALIDATED = 'V',
    AUTOSAVE_TRACE_STAGE_MASK_MERGED = 'M',
    AUTOSAVE_TRACE_STAGE_CAPTURED = 'C',
    AUTOSAVE_TRACE_STAGE_PUBLISHED = 'P',
    AUTOSAVE_TRACE_STAGE_TERMINAL = 'T',
    /*
     * R: Scene-load completion callback entry; W: intentional writer
     * suppression on the Load/Save page; F: trace-flush suppression or
     * append error; G: changed ring dropped-count publication. These stages
     * are records only; they do not alter the production state machines.
     */
    AUTOSAVE_TRACE_STAGE_SCENE_LOAD_COMPLETE = 'R',
    AUTOSAVE_TRACE_STAGE_WRITER_SUPPRESSED = 'W',
    AUTOSAVE_TRACE_STAGE_TRACE_SUPPRESSED = 'F',
    AUTOSAVE_TRACE_STAGE_TRACE_DROPPED = 'G',
    /*
     * X: a foreground-pumped state machine crossed its cooperative stall
     * threshold. This is observation only: the owner may still complete
     * successfully. Flags select the call site; value32 carries its phase,
     * slot, and any site-specific progress coordinate.
     */
    AUTOSAVE_TRACE_STAGE_PHASE_STALL = 'X',
    /*
     * O: one Kit/Scene/Bank/Instrument Save lifecycle checkpoint. It proves
     * request, delete/create result, source staging, and terminal boundaries
     * without adding a new record shape or persistent storage class.
     */
    AUTOSAVE_TRACE_STAGE_SAVE_LIFECYCLE = 'O',
    /*
     * E: universal error-completion witness. Emitted exactly once, from
     * filesystem_complete() itself, whenever ANY internal filesystem
     * operation (every Save, every Load, every scan, HCNAMES, index rebuild
     * -- not only the four Save paths 'O' otherwise tracks) reaches
     * FS_STATUS_ERROR. This is deliberately the one hook a future failure
     * cannot bypass by occurring in a phase nobody thought to instrument by
     * hand: it fires from the single terminal completion point every state
     * machine in this file funnels through, not from a per-branch call site.
     * Point-specific records ('O' checkpoints, 'X' stalls, the delete-slot
     * reason packed into 'O' DELETE_RESULT) remain more informative when
     * present; this is the backstop that guarantees a trace file always
     * shows at least current_op/op_phase/op_slot for every failure, even one
     * nobody anticipated when writing this header.
     */
    AUTOSAVE_TRACE_STAGE_OPERATION_ERROR = 'E',
    /*
     * Y: RETIRED -- no longer producible. Was a one-shot diagnostic probe
     * for AFATFS_DELETE_TREE_FAILURE_SITE_SCAN_PARENT_FOR_SELF_EXHAUSTED,
     * emitted from filesystem.c whenever that asyncfatfs failure site
     * fired. That failure site's only producer (asyncfatfs.c's
     * AFATFS_DELETE_TREE_SCAN_PARENT_FOR_SELF/_LOOP) was removed entirely
     * once its "re-scan the parent to re-find myself by identity" premise
     * turned out to be unnecessary -- afatfs_retireObjectNameRun() never
     * needed a live re-scan, only the already-known object identity, which
     * AFATFS_DELETE_TREE_REOPEN_PARENT now uses directly. See that phase's
     * doc comment in asyncfatfs.c. The layout below is kept only so
     * Session 054 rounds 5/6's already-captured card evidence (which used
     * it) stays decodable; the backing filesystem.c call site, its two
     * accessor functions, and the asyncfatfsDeleteTree_t fields it read are
     * all gone, so this stage can never appear in a fresh trace again.
     * flags: the re-scan's candidate count (0..255, saturating). value32:
     * numbered slot in bits 0..9 (0..999 fits), the last directory-kind
     * candidate's near-miss detail in bits 14..15 (bit 14: its SFN entry
     * pointer matched the target; bit 15: its cluster matched; neither bit
     * alone means the recorded target's cluster reappeared under a
     * different directory-entry pointer or vice versa, both clear with a
     * nonzero candidate count means no directory-kind candidate was seen
     * at all that re-scan), the target cluster the re-scan was looking for
     * (truncated to its low 16 bits) in bits 16..31.
     */
    AUTOSAVE_TRACE_STAGE_SCAN_PARENT_DIAG = 'Y',
    /*
     * B: Bank present-mask lifecycle witness for the Session 052 persistence
     * investigation. One retained RAM-only trace point is emitted at the Bank
     * Load metadata commit and at the writer drain's present-mask capture.
     * flags bit 0 selects the site (0 = commit, 1 = drain); value32 packs the
     * resident present mask in bits 16..31 and site-specific data in bits
     * 0..15. Why: scalar D records prove only which payload offsets were
     * marked, not the mask value at the commit/capture boundary.
     */
    AUTOSAVE_TRACE_STAGE_BANK_PRESENT = 'B',
    /*
     * Q: boot-reader decision records (Phases 5/6, S061_AUTOSAVE_READER.md).
     * flags: bit 0 = Case-1 embedded-source mismatch (defense-in-depth),
     * bit 1 = Case-3 Scene invalidated/emptied, bit 2 = Case-2 single-level
     * reload completed, bit 7 = one end-of-reader summary. value32 packs the
     * Scene in bits 0..3, the HCNAMES row in bits 8..15, and (for mismatch
     * and reload records) the embedded/resolved source in bits 16..31; the
     * summary packs the Case-2 mask in bits 0..15 and the Case-3 mask in
     * bits 16..31.
     */
    AUTOSAVE_TRACE_STAGE_BOOT_READER = 'Q',
    /*
     * U: button event ring overflow witness. Emitted by
     * buttonHandler_processEvents() when evt_overflow_flag is set, proving
     * that at least one button edge was dropped. flags: the saturating drop
     * count since the last emission (0..255). value32: ring depth at the
     * moment of detection.
     *
     * Why: the ring overflow is the root cause of S068's silent step-toggle
     * failures. This record makes the condition visible in the trace file
     * without a user-facing message. Under the 64-entry ring this stage
     * should not appear in normal operation.
     */
    AUTOSAVE_TRACE_STAGE_EVT_OVERFLOW = 'U',
    /*
     * K: step toggle witness. Emitted by buttonHandler_setRemoveStep()
     * immediately before pat_toggleStep(). It proves that the input delivery
     * path reached the Pattern mutation call for a specific track, step, and
     * pattern.
     *
     * flags: 0 (reserved). value32 packs track, absolute step, pattern/Scene,
     * and pre-toggle trigger state using the shifts below. A bounded human
     * button-press rate makes this diagnostic producer safe for the existing
     * fixed-size trace ring.
     */
    AUTOSAVE_TRACE_STAGE_STEP_TOGGLE = 'K',
    /*
     * Z: DEV-only invariant witness for the scalar dirty-bit population.
     * flags carry the maintained count's high byte; value32 carries the
     * maintained count in bits 0..15 and the coherent full-scan count in
     * bits 16..31. This record is diagnostic only and has no production
     * storage or scheduler effect. Affiliate: Autosave.c.
    */
    AUTOSAVE_TRACE_STAGE_DIRTY_COUNT_MISMATCH = 'Z',
    /*
     * H: periodic shared-background-budget report. flags bits 0..1 select
     * repair/scalar/Pattern and bits 2..7 carry charged milliseconds capped
     * at 63. value32 bits 0..15 carry denied-slice count and bits 16..31
     * carry maximum charged slice microseconds. DEV logging only; no product
     * persistence or scheduler decision depends on this record.
     */
    AUTOSAVE_TRACE_STAGE_BUDGET_REPORT = 'H',
    /*
     * c: Phase 6 copy/clear lifecycle and risk witness (S075 trace debug).
     *
     * What: flags carries one AUTOSAVE_TRACE_CC_EVT_* event; value32 carries
     * that event's layout (knowledge_files/specification_reference/
     * COPYCLEAR_UTILITIES.md §15). Records are bounded per operation and per
     * job (no per-step or per-tick records). Why: copy/clear drops pastes
     * and clears silently by design and runs after the button is released,
     * so hardware tests need a durable witness of drops, stalls, guarded
     * "cannot happen" paths, suspension edges, early trigger writes,
     * trickle-rate work and the name write. While an operation runs the
     * trace flush is suspended (user rule), so these records reach the card
     * after it ends. Inputs: producer events. Outputs: one 8-byte record
     * each. DEV logging only; no product state depends on them (user D5:
     * kept after S075 testing). Producers: Core/Menu/CopyClear sources and
     * filesystem.c. Consumer: tools/decode_devlogs.py ('c' branch).
     */
    AUTOSAVE_TRACE_STAGE_COPY_CLEAR = 'c',
    /*
     * b: Bank child preview completion with both masks and elapsed time.
     *
     * What: one record per completed filesystem_scanBankScenes_tick() scan.
     * flags: elapsed scan time in units of 64 ms, saturated at 255 (~16 s;
     * S082 review F8). value32 packs present_mask in bits 0..15 and
     * content_mask in bits 16..31. DEV logging only; no product state depends
     * on this record. Why: R1 measurement on the slow and fast reference cards
     * (S082 B1). Consumer: tools/decode_devlogs.py ('b' branch).
     */
    AUTOSAVE_TRACE_STAGE_BANK_PREVIEW = 'b',
    /*
     * h: HCNAMES provenance and Load/Save input evidence (S082 review F5).
     *
     * What: records the transitions that can leave a resident identity row
     * "refreshed with an unknown source" - the state the boot reader treats as
     * Case 3 (empty the whole Scene) - plus Load/Save pot input dropped while
     * storage is busy. flags selects the event (AUTOSAVE_TRACE_HCN_*):
     *   0x01 REFRESHED_RESET: filesystem_prepareResidentNamesCache() turned
     *        refreshed, non-dirty rows into UNKNOWN before a register read.
     *        value32 = count (0..7) | first_row << 8 | current_op << 16 |
     *        op_phase << 24.
     *   0x02 WRITE_UNKNOWN_REFRESHED: the HCNAMES formatter wrote a Scene, Kit
     *        or Instrument row as `?` with the R witness. value32 = row |
     *        current_op << 16 | op_phase << 24.
     *   0x03 KIT_SOURCE_STAGED: a Kit row (17..32) source was staged.
     *        value32 = row | source << 16 (low 13 bits).
     *   0x04 REFRESH_ON_UNKNOWN: filesystem_setResidentRefreshed() raised R on
     *        a row whose source is UNKNOWN. value32 = row | current_op << 16 |
     *        op_phase << 24.
     *   0x05 KIT_LOAD_CONTEXT: a Kit/KitMrp Load completed while Menu was no
     *        longer on Load:[Kit]/[KitMrp]. value32 = what | page << 8 |
     *        request scene mask << 16.
     *   0x06 POT_DROPPED: a Load/Save pot delta was dropped while storage or
     *        Preset was busy (first of a burst). value32 = knob | what << 8 |
     *        page << 16 | menu_storageBusy << 24.
     * DEV logging only; no product state depends on these records.
     * Consumer: tools/decode_devlogs.py ('h' branch).
     */
    AUTOSAVE_TRACE_STAGE_HCNAMES_PROVENANCE = 'h',
    /*
     * m: midilrn.cfg (MIDI Learn table file) writes and boot recovery
     * (S083 §16).
     *
     * What: flags selects the event (AUTOSAVE_TRACE_MLRN_*):
     *   0x01 WRITE: one autonomous midilrn.cfg write finished.
     *        value32 = rows | failed << 8 | request flags after << 16
     *        (bit 0 PENDING = another write queued, bit 1 RETRIED).
     *   0x02 RECOVERY: a leftover midilrn.tmp was resolved at boot.
     *        value32 = outcome | lines << 8 | terminator N << 16 |
     *        terminator seen << 24; outcome 1 promoted, 2 discarded
     *        (invalid), 3 promote remove failed (tmp kept), 4 promote
     *        rename failed (tmp kept).
     *   0x03 LOAD: the boot load finished. value32 = rows | present << 8 |
     *        result << 16 | lines read << 24 (saturated 255); result 0 OK,
     *        1 wrong format/version (table emptied), 2 read error (rows
     *        read so far kept).
     * Why: Learn persistence is autonomous and silent; hardware tests need
     * a witness that each Learn reached the card and what boot restored.
     * DEV logging only; no product state depends on these records.
     * Producers: filesystem_midiLearnWriterCompleted(),
     * filesystem_loadMidiLearn_tick(). Consumer: tools/decode_devlogs.py
     * ('m' branch).
     */
    AUTOSAVE_TRACE_STAGE_MIDI_LEARN_FILE = 'm',

    /*
     * Pre-audio AutoSave settle stage (S090 P2, decisions D4/Q6). DEV logging
     * only; no product state depends on these records.
     * flags = event:
     *   0x01 START: value32 = classes pending when the stage began
     *        (AUTOSAVE_TRACE_SETTLE_CLASS_* bits).
     *   0x03 FAIL: one operation of a class ended in error. value32 = class
     *        bit | internal op << 8 | stage elapsed ms (saturated 0xFFFF)
     *        << 16. The stage then stops admitting work (one attempt).
     *   0x02 END: upper flag bits AUTOSAVE_TRACE_SETTLE_FLAG_* (FAILED,
     *        STALL, CAP, BUSY). value32 = stage elapsed ms (saturated
     *        0xFFFFFF) | classes still pending << 24. A nonzero pending byte
     *        means the boot-settle hold was set (Q2b).
     * Why: user D4: "no notice, trace is evidence"; also measures boot cost
     * (P3). Producer: filesystem_settleAutosaveBlocking(). Consumer:
     * tools/diagnostic_tools/decode_devlogs.py ('s' branch).
     */
    AUTOSAVE_TRACE_STAGE_BOOT_SETTLE = 's',
    /*
     * Boot directory tail trim (S090 P3, D3 root cause). DEV logging only.
     * Written only when a directory was repaired or its check failed.
     * flags = directory id (AUTOSAVE_TRACE_DIRTRIM_DIR_*, bits 0..3) |
     *         AUTOSAVE_TRACE_DIRTRIM_FLAG_TRIMMED (end marker written) |
     *         AUTOSAVE_TRACE_DIRTRIM_FLAG_FAILED (open/scan/write failed).
     * value32 = live entries (bits 0..15, LFN fragments included) |
     *           deleted entries cut from the tail (bits 16..31), both
     *           saturating. Every subdirectory of /Instrument shares the id
     *           AUTOSAVE_TRACE_DIRTRIM_DIR_INSTRUMENT_CHILD; its live count
     *           tells which one it was.
     * Producer: filesystem_trimDirectoryTailsBlocking(). Consumer:
     * tools/diagnostic_tools/decode_devlogs.py ('d' branch).
     */
    AUTOSAVE_TRACE_STAGE_DIR_TRIM = 'd',
    /*
     * Facade owner transition (S090 P5, F5). DEV logging only.
     * Written each time the filesystem facade changes owner, including the
     * direct hand-offs that bypass filesystem_start() (Save -> HCNAMES ->
     * Flush Finish -> scan -> index write -> Flush Finish), so consecutive
     * records time every step of a Load/Save chain from their own ticks.
     * flags = new owner (fs_internal_op_t; 0 = facade idle).
     * value32 = previous owner bits 0..7 | facade status bits 8..15
     *           (fs_status_t at the transition) | previous owner's last
     *           phase bits 16..23.
     * Only transitions with a Load/Save-covered owner on either side are
     * written (filesystem_traceOwnerCounted(): never a trace flush, AutoSave
     * or Flush Finish), so a record can never start the next trace flush
     * (SD_CARD_TEST_6 boot freeze). Flush Finish is attributed to the
     * operation that entered it: one record with new owner = Flush Finish,
     * and the next record shows that operation as previous owner with last
     * phase 0xFF ("in its final flush").
     * Producer: filesystem_traceOwnerTransition(). Consumer:
     * tools/diagnostic_tools/decode_devlogs.py ('w' branch).
     */
    AUTOSAVE_TRACE_STAGE_FS_OWNER = 'w',
    /*
     * p: per-slot and per-section render cycle probe (S094 P2, DEV only).
     * One window of 2048 audio blocks (about 1.5 s) writes sixteen records.
     * flags 0..5: slot in bits 0..2, instrument_type_t in bits 3..7;
     * value32 bits 16..31 = average DWT cycles per block of the slot's
     * block-rate work (filter recalc + calcSlotAsync), bits 0..15 = average
     * of its render (calcSlotSyncBlock), each saturated at 0xFFFF. flags 6:
     * value32 = average cycles of the whole mixer_calcNextSampleBlock();
     * flags 7: value32 = its maximum in the window. flags 6 | (n << 3),
     * n = 1..7: value32 = the average of mixer section n - 1
     * (MIXER_PROBE_SEC_*: control/LFO, effects_service, set-up, SRR,
     * output/send adds, Effect, compressor); n = 8: value32 = MPU region
     * 0's RASR (bit 18 S set: SRAM not D-cached). S101 (S1): fifteen more
     * records per window (31 in all): n = 9..14 (slot n - 9): value32 bits
     * 16..31 = that slot's largest single-block block-rate work, bits 0..15
     * = its largest render; n = 16..22: section n - 16's largest block;
     * n = 24: the average cycles per block of voiceControl_processPending()
     * + seq_rampService() (outside the mixer, main.c); n = 25: their
     * largest block. Maxima saturate at 0xFFFF. 216 MHz / 1378.4 blocks per
     * second = 156,705 cycles per block. Producer: mixer_probeEnd().
     * S106 P8 (SD-6): n = 26: the largest single generator build in the
     * window (cycles); n = 27: the largest switch-time gen_buildNow()
     * (cycles); n = 28: generator builds in the window. Producer:
     * gen_service() (GeneratorEngine.c), every 2,048 passes, independent of
     * the mixer window.
     * S108 P0: n = 29: the TIM3 interrupt's longest single execution in the
     * mixer window, in DWT cycles from entry to exit, any preemption by a
     * higher-priority interrupt included (TIM3 fires every 54,000 cycles).
     * Producer: mixer_probeEnd(), read from sequencerTimer_probeTakeMax().
     * Consumer: tools/diagnostic_tools/decode_devlogs.py ('p' branch).
     */
    AUTOSAVE_TRACE_STAGE_CPU_PROBE = 'p',
    /*
     * f: filesystem pass probe (S097 P3, DEV only).
     * Times every filesystem_tick() call (TIM2 microseconds) while audio
     * runs, tagged with the operation and phase it entered with.
     * flags 0 (slow pass): one call took >= FS_PASS_PROBE_SLOW_US.
     * flags 1 (operation maximum): the operation in bits 16..23 has ended (the
     * next call entered with another operation); its longest call.
     * flags 2 (underrun): audioCodec_underrunCount rose during or before this
     * call; bits 0..15 = the increase.
     * flags 3 (main-loop gap): once per second, the longest time between two
     * filesystem_tick() starts in that second (one main-loop pass, render
     * included), with the operation and phase at the call that ended it.
     * value32 = microseconds (flags 0/1/3) or underruns (flags 2), saturated at
     * 0xFFFF, in bits 0..15 | fs_internal_op_t bits 16..23 | op_phase bits
     * 24..31.
     * Never written for the trace-flush or boot-log operations, so a record
     * can never start the next trace flush (SD_CARD_TEST_6 boot freeze).
     * Producer: filesystem_passProbe(). Consumer:
     * tools/diagnostic_tools/decode_devlogs.py ('f' branch).
     */
    AUTOSAVE_TRACE_STAGE_FS_PASS = 'f',
    /*
     * k: one Load/Save page OK click and what happened to it (S097 P3, DEV
     * only). flags = outcome: 0 accepted (the Load/Save command started),
     * 1 dropped (a command was still running), 2 dropped (Load name still
     * blank), 3 dropped (Bank copy held), 4 refused (the Preset/filesystem
     * request returned 0), 5 an ordinary edit-mode toggle on a type/number
     * row, 6 held (storage busy; the OK is replayed when idle), 7 a held OK
     * replayed (its own outcome record follows). Outcomes 2 and 4 on the OK
     * row also hold the press. value32 = menu_activePage bits 0..7 | menu_saveOptions.what bits
     * 8..15 | menu_saveOptions.state bits 16..23 | filesystem_status() bits
     * 24..31. Producer: menu_loadSaveTraceClick() (menu.c). Consumer:
     * tools/diagnostic_tools/decode_devlogs.py ('k' branch).
     */
    AUTOSAVE_TRACE_STAGE_LOADSAVE_CLICK = 'k',
    /*
     * x: one executed whole-Scene change and what it kept (S098 P1, DEV
     * only). flags bits 0..6 = the keep mask (bit t = track t continued
     * untouched), bit 7 = the Effect was identical (rebound, not reset).
     * value32 = target Scene bits 0..7 | outgoing active Scene bits 8..15
     * (16 = Scene 17) | the identity compare time in microseconds bits
     * 16..31 (saturated at 0xFFFF). Producer: preset_sceneSwitchKeepMask()
     * (presetManager.c). Consumer: tools/diagnostic_tools/decode_devlogs.py
     * ('x' branch).
     */
    AUTOSAVE_TRACE_STAGE_SCENE_SWITCH = 'x',
    /*
     * y: one word of a fault capsule from before the last reset (S106 P7,
     * E3; DEV only). flags = the word index 0..55 (main.c FAULT_W_*), value32
     * = the word. Written once at boot when backup SRAM holds a capsule
     * (magic 'DIAG'); the capsule is then consumed. Producer:
     * faultCapture_bootEmit() (main.c). Consumer: the Appendix B decoder of
     * S106_P5_REVISIONS.md, with stage 'y' for 'Z' 0x40 + index.
     */
    AUTOSAVE_TRACE_STAGE_FAULT_CAPSULE = 'y',
} autosave_trace_stage_t;

#define AUTOSAVE_TRACE_MLRN_WRITE    0x01u
#define AUTOSAVE_TRACE_MLRN_RECOVERY 0x02u
#define AUTOSAVE_TRACE_MLRN_LOAD     0x03u

/* S090 P2 settle record events (low nibble of flags) and END flag bits. */
#define AUTOSAVE_TRACE_SETTLE_START          0x01u
#define AUTOSAVE_TRACE_SETTLE_END            0x02u
#define AUTOSAVE_TRACE_SETTLE_FAIL           0x03u
#define AUTOSAVE_TRACE_SETTLE_FLAG_FAILED    0x10u
#define AUTOSAVE_TRACE_SETTLE_FLAG_STALL     0x20u
#define AUTOSAVE_TRACE_SETTLE_FLAG_CAP       0x40u
#define AUTOSAVE_TRACE_SETTLE_FLAG_BUSY      0x80u

/* S090 P3 boot directory tail trim ('d') directory ids and flag bits. */
#define AUTOSAVE_TRACE_DIRTRIM_DIR_ROOT             0u
#define AUTOSAVE_TRACE_DIRTRIM_DIR_SCENE            1u
#define AUTOSAVE_TRACE_DIRTRIM_DIR_KIT              2u
#define AUTOSAVE_TRACE_DIRTRIM_DIR_BANK             3u
#define AUTOSAVE_TRACE_DIRTRIM_DIR_PATTERN          4u
#define AUTOSAVE_TRACE_DIRTRIM_DIR_INSTRUMENT       5u
#define AUTOSAVE_TRACE_DIRTRIM_DIR_INSTRUMENT_CHILD 6u
#define AUTOSAVE_TRACE_DIRTRIM_FLAG_TRIMMED         0x10u
#define AUTOSAVE_TRACE_DIRTRIM_FLAG_FAILED          0x20u
/*
 * S107 P3: the boot library-folder step (filesystem_ensureLibraryFoldersBlocking())
 * reuses the 'd' record and its directory ids. FLAG_CREATED alone: the folder
 * was missing and was created. FLAG_CREATED | FLAG_FAILED: it was missing and
 * the create was refused (a same-name file or a read failure), so that
 * library is unavailable for this boot. value32 = the instrument_type_t for an
 * Instrument type folder (DIR_INSTRUMENT_CHILD), else 0. A folder that already
 * existed writes nothing. DEV logging only, like the trim's records.
 */
#define AUTOSAVE_TRACE_DIRTRIM_FLAG_CREATED         0x40u
/* Work classes the settle stage drives (value bits of START/END/FAIL). */
#define AUTOSAVE_TRACE_SETTLE_CLASS_SCALAR      0x01u
#define AUTOSAVE_TRACE_SETTLE_CLASS_SETUP       0x02u
#define AUTOSAVE_TRACE_SETTLE_CLASS_PATTERN     0x04u
#define AUTOSAVE_TRACE_SETTLE_CLASS_NONSEMANTIC 0x08u
#define AUTOSAVE_TRACE_SETTLE_CLASS_REPAIR      0x10u
#define AUTOSAVE_TRACE_SETTLE_CLASS_SETTINGS    0x20u
#define AUTOSAVE_TRACE_SETTLE_CLASS_AUTOSAVE \
    (AUTOSAVE_TRACE_SETTLE_CLASS_SCALAR | AUTOSAVE_TRACE_SETTLE_CLASS_SETUP | \
     AUTOSAVE_TRACE_SETTLE_CLASS_PATTERN | \
     AUTOSAVE_TRACE_SETTLE_CLASS_NONSEMANTIC)

#define AUTOSAVE_TRACE_HCN_REFRESHED_RESET        0x01u
#define AUTOSAVE_TRACE_HCN_WRITE_UNKNOWN_REFRESHED 0x02u
#define AUTOSAVE_TRACE_HCN_KIT_SOURCE_STAGED      0x03u
#define AUTOSAVE_TRACE_HCN_REFRESH_ON_UNKNOWN     0x04u
#define AUTOSAVE_TRACE_HCN_KIT_LOAD_CONTEXT       0x05u
#define AUTOSAVE_TRACE_HCN_POT_DROPPED            0x06u

/*
 * V (VALIDATED) flags layout.
 *
 * What:      one record per complete A/B candidate decision, from the runtime
 *            drain (filesystem_autosaveParameterDrain_tick() phase 5, or
 *            phase 0 on the continuation path) and from the boot validator
 *            (filesystem_validateAutosaveWinner_tick() phase 5). value32 is
 *            the winner's generation, or 0 without a winner.
 * flags:     bit 0 WINNER          a valid winner exists;
 *            bit 1 winner index    0 = A (.hcprms1), 1 = B (.hcprms2), when
 *                                  bit 0 is set;
 *            bit 2 BANK_MISMATCH   the winner's Bank identity does not match
 *                                  (runtime: slot and display name; boot:
 *                                  settings.cfg slot only);
 *            bit 3 CACHED          continuation path: validation skipped, the
 *                                  winner restored from the previous drain;
 *            bit 4 A_OVERLONG      candidate A was rejected because its file
 *                                  continues past the 34,768-byte record;
 *            bit 5 B_OVERLONG      the same for candidate B (S074).
 * Why 4..5:  a publication interrupted while its target was open for writing
 *            leaves AsyncFATFS's cluster-rounded file size on the card. The
 *            record is invalid (commit byte 0) and the next drain republishes
 *            into it, so recovery needs no user action. These bits are the
 *            trace-only evidence that it happened (user policy: log, no error
 *            screen). Bits 6..7 are reserved as zero.
 * Producers: the two VALIDATED emitters in filesystem.c.
 * Consumers: tools/decode_devlogs.py (V branch). Bits 0..3 keep their
 *            pre-S074 meaning and numeric use at both emitters.
 * Affiliates: filesystem_autosaveValidateCandidateStep() (sets the
 *             per-candidate overlong bit), S074_AUTOSAVE_BOOT_BUG.md.
 */
#define AUTOSAVE_TRACE_VALIDATED_FLAG_WINNER         (1u << 0u)
#define AUTOSAVE_TRACE_VALIDATED_WINNER_INDEX_SHIFT  1u
#define AUTOSAVE_TRACE_VALIDATED_FLAG_BANK_MISMATCH  (1u << 2u)
#define AUTOSAVE_TRACE_VALIDATED_FLAG_CACHED         (1u << 3u)
#define AUTOSAVE_TRACE_VALIDATED_OVERLONG_SHIFT      4u
#define AUTOSAVE_TRACE_VALIDATED_FLAG_A_OVERLONG     (1u << 4u)
#define AUTOSAVE_TRACE_VALIDATED_FLAG_B_OVERLONG     (1u << 5u)

/*
 * X (PHASE_STALL) flags/value layout. Bits 0..3 select the observer site;
 * bit 4 identifies a stall inside native recursive delete. value32 stores
 * phase in bits 0..7, numbered slot in bits 8..17, and site-specific extra
 * data in bits 18..31. Why widened from 3 to 4 bits: §8.7 stall evidence
 * policy requires every state machine to carry its own stall detector, and
 * 3 bits (8 values) was insufficient for the full set of observers.
 *
 * Site 2 (runtime AutoSave drain) is progress-aware since S074: it fires
 * after 30,000 consecutive polls on which neither op_phase nor the drain's
 * progress word changed (filesystem_autosaveDrainStalled()). Every other site
 * still counts polls with an unchanged phase (filesystem_pollPhaseStall()).
 * For site 2, the extra field carries stream_offset / 16.
 */
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_MASK 0x0Fu
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_DELETE_SLOT 0u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_BANK_ENTRY 1u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_DRAIN 2u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_KIT_SAVE 3u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_SCENE_SAVE 4u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_KIT_LOAD 5u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_SCENE_LOAD 6u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_BANK_LOAD_ENTRY 7u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_SETTINGS 8u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_FLUSH 9u
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_BANK_PREVIEW 10u  /* S082 review F4 */
/*
 * Site 11 (S090 P3, C3-1/C3-2): HCNAMES read/update/publication
 * (filesystem_residentNames_tick()). It aborts with FS_STATUS_ERROR (named
 * error "HNst") after 50,000 polls in one phase and writes four records, one
 * per part (flags bits 5..6), instead of the common phase/slot/extra layout:
 * - part 0, summary: phase bits 0..7, current_op bits 8..15, AsyncFATFS
 *   rename phase bits 16..20, remove phase bits 21..23, rename active bit
 *   24, remove active bit 25, currentDirectory busy bit 26, filesystem state
 *   bits 27..28 (afatfsFilesystemState_e), last error bits 29..30;
 * - part 1, cache: slot counts, 4 bits each: locked 0..3, retained 4..7,
 *   dirty 8..11, reading 12..15, writing 16..19, empty 20..23; then
 *   currentDirectory retain index + 1 bits 24..27 and lock index + 1 bits
 *   28..31 (0 = none);
 * - part 2, SD transport: state bits 0..3, operation bits 4..5, callback
 *   pending bit 6, consecutive refused commands bits 7..15 (saturating 511),
 *   wait_ms bits 16..28 (saturating 8,191; the driver's longest wait is
 *   5,000 ms), open AsyncFATFS file handles bits 29..31 (S090 P5; 0..5);
 * - part 3, SD transport: the current/last block index (32 bits).
 */
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_HCNAMES 11u
/*
 * Site 12 (S090 P5, F4): the runtime Load/Save watchdog
 * (filesystem_loadSaveWatchdog()). It ends a Load/Save-owned facade
 * operation that made no progress for FS_LOADSAVE_WATCHDOG_MS and writes the
 * same four parts as site 11 (part 0 phase/current_op = the operation it
 * ended). It exists in every build; the records only with DEV logging.
 */
#define AUTOSAVE_TRACE_PHASE_STALL_SITE_LOADSAVE_WATCHDOG 12u
#define AUTOSAVE_TRACE_PHASE_STALL_PART_SHIFT 5u
#define AUTOSAVE_TRACE_PHASE_STALL_PART_MASK (3u << 5u)
#define AUTOSAVE_TRACE_PHASE_STALL_FLAG_IN_NATIVE_DELETE (1u << 4u)
#define AUTOSAVE_TRACE_PHASE_STALL_PHASE_SHIFT 0u
#define AUTOSAVE_TRACE_PHASE_STALL_SLOT_SHIFT 8u
#define AUTOSAVE_TRACE_PHASE_STALL_EXTRA_SHIFT 18u

/*
 * O (SAVE_LIFECYCLE) flags/value layout. Bits 0..1 select element type;
 * bits 2..4 select checkpoint; bit 7 reports a failed result. value32 stores
 * the numbered slot in bits 0..9 and a CREATE_RESULT CRC16 in bits 16..31.
 */
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_MASK 0x03u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_KIT 0u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_SCENE 1u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_BANK 2u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_TYPE_INSTRUMENT 3u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_SHIFT 2u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_REQUEST 0u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_DELETE_RESULT 1u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_CREATE_RESULT 2u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_SOURCE_STAGED 3u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_CHECKPOINT_FINISH 4u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_FLAG_FAILED (1u << 7u)
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_SLOT_SHIFT 0u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_CRC16_SHIFT 16u

/*
 * CREATE_RESULT Bank-child diagnostic fields in value32 bits 10..15.
 * These bits are unused by the slot number (0..999 fits in 10 bits) and
 * sit below the CRC16 at bits 16..31. Populated only for Bank Save's
 * per-child CREATE_RESULT records; zero for Kit/Scene/Instrument saves.
 * Child cursor (4 bits, 0..15) identifies which Bank-local Scene child
 * was just created. Handle count (2 bits, 0..3 displayed; saturates at
 * 3 so any nonzero value at this point proves a leak) is the number of
 * allocated AFATFS pool entries at CREATE_RESULT time — it should be
 * exactly 1 (the just-created child directory handle).
 */
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_BANK_CHILD_SHIFT 10u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_BANK_HANDLES_SHIFT 14u

/* Menu-only branch tags reuse O/REQUEST's otherwise-unused value high word. */
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_MENU_BRANCH_SHIFT 16u

/*
 * DELETE_RESULT-only fields, reusing the same otherwise-unused high word as
 * CRC16/the Menu branch tag above (each checkpoint owns its own high-word
 * meaning). Bits 16-19 carry filesystem.c's fs_delete_slot_reason_t (which
 * of the delete-slot resolver's several distinct failure branches actually
 * fired: scan I/O error, malformed LFN, wrong object kind, duplicate match,
 * the match-count backstop, a rejected native-delete start, a "." open
 * failure, a stall abandonment, or a non-OK native-delete result); bits
 * 20-23 carry the raw asyncfatfs afatfsResultCode_t when the reason is
 * DELETE_RESULT (0 for every other reason); bits 24-31 carry asyncfatfs's
 * own afatfsDeleteTreeFailureSite_e (asyncfatfs.c) -- which of the ~17
 * architecturally distinct checks inside afatfs_deleteTreeContinue()
 * produced that result code -- also only meaningful when the reason is
 * DELETE_RESULT. A DELETE_RESULT record with FAILED clear never sets any
 * of these three sub-fields.
 */
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_DELETE_REASON_SHIFT 16u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_DELETE_DETAIL_SHIFT 20u
#define AUTOSAVE_TRACE_SAVE_LIFECYCLE_DELETE_SITE_SHIFT   24u

/*
 * E (OPERATION_ERROR) flags/value layout. flags bit 0 is set when
 * filesystem.c's delete-slot resolver had already tagged a specific
 * fs_delete_slot_reason_t for this same failure (cross-reference the most
 * recent 'O' DELETE_RESULT record for that detail rather than duplicating
 * it here). flags bit 1 is set when this record came from
 * filesystem_completeLibraryIndexRebuild() (the deferred `.hcindex`/typed
 * Instrument index rebuild chain every Save path hands off to after its own
 * primary work succeeds) rather than from filesystem_complete() (every
 * operation's primary completion path); the two are separate terminal
 * functions with no shared call site, so a save whose main write succeeds
 * but whose subsequent index rebuild fails is only visible through the
 * bit-1 record. value32: bits 0..7 the fs_internal_op_t current_op that was
 * failing (filesystem.c's own FS_INTERNAL_OP_* enum -- 44 values as of this
 * writing, comfortably under 256; at a bit-1 record this is the rebuild
 * chain's own internal operation, e.g. a scan or index-write step, not
 * necessarily the original Save op that started the chain); bits 8..15 the
 * op_phase reached; bits 16..25 the numbered op_slot in effect (0..999,
 * matching every other packed slot field in this file).
 */
#define AUTOSAVE_TRACE_OPERATION_ERROR_FLAG_DELETE_REASON_SET (1u << 0u)
#define AUTOSAVE_TRACE_OPERATION_ERROR_FLAG_INDEX_REBUILD     (1u << 1u)
#define AUTOSAVE_TRACE_OPERATION_ERROR_OP_SHIFT    0u
#define AUTOSAVE_TRACE_OPERATION_ERROR_PHASE_SHIFT 8u
#define AUTOSAVE_TRACE_OPERATION_ERROR_SLOT_SHIFT  16u

/* Y (SCAN_PARENT_DIAG) value32 layout; flags is the raw seen-count byte. */
#define AUTOSAVE_TRACE_SCAN_PARENT_DIAG_SLOT_SHIFT    0u
#define AUTOSAVE_TRACE_SCAN_PARENT_DIAG_SFN_MATCH     (1u << 14u)
#define AUTOSAVE_TRACE_SCAN_PARENT_DIAG_CLUSTER_MATCH (1u << 15u)
#define AUTOSAVE_TRACE_SCAN_PARENT_DIAG_CLUSTER_SHIFT 16u

/*
 * Flags for AUTOSAVE_TRACE_STAGE_INSTRUMENT_MARK. The marker sets BASE_VALID
 * only after Scene presence, slot, live type, and descriptor zero resolve;
 * TRACKING_ENABLED snapshots the production gate; ALL_PUBLISHED proves every
 * expected byte reached the canonical dirty-mask funnel. Why: these three
 * independent facts identify the exact rejected boundary without enlarging
 * the fixed on-card record format.
 */
#define AUTOSAVE_TRACE_INSTRUMENT_MARK_FLAG_BASE_VALID        (1u << 0u)
#define AUTOSAVE_TRACE_INSTRUMENT_MARK_FLAG_TRACKING_ENABLED  (1u << 1u)
#define AUTOSAVE_TRACE_INSTRUMENT_MARK_FLAG_ALL_PUBLISHED     (1u << 2u)

/*
 * AUTOSAVE_TRACE_STAGE_INSTRUMENT_MARK value32 layout: Scene in bits 0..3,
 * slot in bits 4..6, expected dirty-byte count in bits 8..15, and accepted
 * dirty-byte count in bits 16..23. Bits 24..31 are reserved as zero. Why:
 * a terminal summary must remain readable in the existing eight-byte trace
 * record while the preceding per-byte D records may have wrapped.
 */
#define AUTOSAVE_TRACE_INSTRUMENT_MARK_SCENE_SHIFT      0u
#define AUTOSAVE_TRACE_INSTRUMENT_MARK_SLOT_SHIFT       4u
#define AUTOSAVE_TRACE_INSTRUMENT_MARK_EXPECTED_SHIFT   8u
#define AUTOSAVE_TRACE_INSTRUMENT_MARK_PUBLISHED_SHIFT  16u

/*
 * Flags for AUTOSAVE_TRACE_STAGE_INSTRUMENT_COMMIT. REQUESTED carries Menu's
 * immutable root-pool-versus-temporary decision into the committed-image
 * witness; CALLED proves Preset actually entered autosave_markWholeInstrumentDirty.
 * Why: an absent I record otherwise cannot distinguish a false provenance gate
 * from a marker that rejected its own map or tracking precondition.
 */
#define AUTOSAVE_TRACE_INSTRUMENT_COMMIT_FLAG_REQUESTED  (1u << 0u)
#define AUTOSAVE_TRACE_INSTRUMENT_COMMIT_FLAG_CALLED     (1u << 1u)

/*
 * AUTOSAVE_TRACE_STAGE_INSTRUMENT_COMMIT value32 layout matches the entry
 * observer: Scene in bits 0..3, slot in bits 4..6, and committed type in bits
 * 8..15. Higher bits remain zero so the two records can be joined without a
 * second diagnostic coordinate format.
 */
#define AUTOSAVE_TRACE_INSTRUMENT_COMMIT_SCENE_SHIFT  0u
#define AUTOSAVE_TRACE_INSTRUMENT_COMMIT_SLOT_SHIFT   4u
#define AUTOSAVE_TRACE_INSTRUMENT_COMMIT_TYPE_SHIFT   8u

/*
 * Low-seven-bit phases for AUTOSAVE_TRACE_STAGE_INSTRUMENT_ENTRY. A phase is
 * recorded only when its foreground request is accepted or its callback is
 * reached; FAILED means that request/callback reported failure. Why: paired
 * request/completion ticks expose which serialized HCNAMES, temporary-save,
 * or index step owns a visible `kit` label delay without adding Menu state.
 */
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_REQUEST           1u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_REQUEST   2u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_COMPLETE  3u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_FLUSH     4u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_HCNAMES_FLUSHED   5u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_TEMP_REQUEST      6u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_TEMP_COMPLETE     7u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_INDEX_REQUEST     8u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_PHASE_INDEX_COMPLETE    9u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_FLAG_FAILED             (1u << 7u)

/*
 * AUTOSAVE_TRACE_STAGE_INSTRUMENT_ENTRY value32 layout: Scene in bits 0..3,
 * slot in bits 4..6, and registered Instrument type in bits 8..15. Higher
 * bits are zero. Why: each phase must retain its immutable-looking UI
 * coordinate while free encoder or Scene-button input may change Menu state
 * before the next asynchronous callback runs.
 */
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_SCENE_SHIFT  0u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_SLOT_SHIFT   4u
#define AUTOSAVE_TRACE_INSTRUMENT_ENTRY_TYPE_SHIFT   8u

/* LOAD_MARK kind, tracking flag, and packed value shifts; Scene marks nest Kit marks. */
#define AUTOSAVE_TRACE_LOAD_MARK_KIND_KIT    0u
#define AUTOSAVE_TRACE_LOAD_MARK_KIND_SCENE  1u
#define AUTOSAVE_TRACE_LOAD_MARK_FLAG_TRACKING_ENABLED  (1u << 0u)
#define AUTOSAVE_TRACE_LOAD_MARK_KIND_SHIFT   0u
#define AUTOSAVE_TRACE_LOAD_MARK_SCENE_SHIFT  2u

/*
 * R flags: bit 0 means the Scene completion callback observed DONE. The R
 * value is the callback's immutable destination Scene mask, allowing the
 * callback-entry witness to be compared directly with later L/D/I records.
 */
#define AUTOSAVE_TRACE_SCENE_LOAD_COMPLETE_FLAG_STATUS_DONE (1u << 0u)

/*
 * F flags: bit 0 means the command-active gate retained pending trace records;
 * bit 1 means a started trace append terminated with ERROR. W uses bit 0 to
 * report that canonical mutation work was dirty while the writer was held by
 * the intentional Load/Save-page cache ownership rule. G carries no flags.
 */
#define AUTOSAVE_TRACE_TRACE_SUPPRESSED_FLAG_COMMAND_ACTIVE (1u << 0u)
#define AUTOSAVE_TRACE_TRACE_SUPPRESSED_FLAG_APPEND_ERROR   (1u << 1u)

/* B flags: bit 0 selects the writer-drain capture site; clear means the Bank
 * Load metadata commit site. */
#define AUTOSAVE_TRACE_BANK_PRESENT_FLAG_DRAIN (1u << 0u)

/* B value32 layout: bits 16..31 hold the resident Bank present mask. At the
 * commit site bits 0..15 hold the effective selected-child load mask; at the
 * drain site they hold the payload offset of the field's first byte (10). */
#define AUTOSAVE_TRACE_BANK_PRESENT_MASK_SHIFT 16u

/*
 * U (EVT_OVERFLOW) layout. flags is the saturating dropped-event count;
 * value32 stores the ring depth in its low byte at detection time.
 */

/*
 * K (STEP_TOGGLE) value32 layout. Track, absolute step, pattern, and
 * pre-toggle trigger state fit in the existing 32-bit trace value so the
 * coordinate needs no second record.
 */
#define AUTOSAVE_TRACE_STEP_TOGGLE_TRACK_SHIFT    0u
#define AUTOSAVE_TRACE_STEP_TOGGLE_STEP_SHIFT     8u
#define AUTOSAVE_TRACE_STEP_TOGGLE_PATTERN_SHIFT  16u
#define AUTOSAVE_TRACE_STEP_TOGGLE_TRIGGER_SHIFT  24u

/*
 * c (COPY_CLEAR) events, drop reasons and anomaly codes (S075 trace debug).
 *
 * What: the flags byte of a 'c' record selects the event; value32 layouts are
 * documented in knowledge_files/specification_reference/
 * COPYCLEAR_UTILITIES.md §15 and mirrored by tools/decode_devlogs.py.
 * JD = job descriptor: op 0..7, kind 8..10, Scene 11..14, track 15..17
 * (7 = none), start 18..24, end 25..31.
 * Why fixed codes: a raw dump stays readable and the decoder needs no
 * firmware symbols. Producers: copyClearSession.c, copyOps.c, clearOps.c,
 * copyClearService.c, filesystem.c. Consumer: tools/decode_devlogs.py.
 */
#define AUTOSAVE_TRACE_CC_EVT_OP_START       0x01u
#define AUTOSAVE_TRACE_CC_EVT_OP_REFUSED     0x02u
#define AUTOSAVE_TRACE_CC_EVT_SOURCE_SET     0x03u
#define AUTOSAVE_TRACE_CC_EVT_OP_RELEASE     0x04u
#define AUTOSAVE_TRACE_CC_EVT_OP_FINISH      0x05u
#define AUTOSAVE_TRACE_CC_EVT_JOB_START      0x10u
#define AUTOSAVE_TRACE_CC_EVT_JOB_STATS      0x11u
#define AUTOSAVE_TRACE_CC_EVT_JOB_END        0x12u
#define AUTOSAVE_TRACE_CC_EVT_JOB_STALL      0x13u
#define AUTOSAVE_TRACE_CC_EVT_CHECK_FAIL     0x14u
#define AUTOSAVE_TRACE_CC_EVT_QUEUE_FULL     0x15u
#define AUTOSAVE_TRACE_CC_EVT_PASTE_NOOP     0x16u
#define AUTOSAVE_TRACE_CC_EVT_JOB_TRICKLE    0x17u
#define AUTOSAVE_TRACE_CC_EVT_ANOMALY        0x18u
#define AUTOSAVE_TRACE_CC_EVT_EARLY_RESTORED 0x19u
#define AUTOSAVE_TRACE_CC_EVT_REG_ADD        0x20u
#define AUTOSAVE_TRACE_CC_EVT_REG_REFUSED    0x21u
#define AUTOSAVE_TRACE_CC_EVT_REG_DONE       0x22u
#define AUTOSAVE_TRACE_CC_EVT_FX_CLEAR       0x23u
#define AUTOSAVE_TRACE_CC_EVT_EARLY_TRIG     0x24u
#define AUTOSAVE_TRACE_CC_EVT_FANOUT         0x30u
#define AUTOSAVE_TRACE_CC_EVT_MASK_SET       0x31u
#define AUTOSAVE_TRACE_CC_EVT_SCRATCH        0x40u
#define AUTOSAVE_TRACE_CC_EVT_FS_REFUSED     0x41u
#define AUTOSAVE_TRACE_CC_EVT_NAMES          0x42u
#define AUTOSAVE_TRACE_CC_EVT_SUSPEND        0x50u
#define AUTOSAVE_TRACE_CC_EVT_SNAPSHOT_GATE  0x51u

#define AUTOSAVE_TRACE_CC_DROP_NONE             0u
#define AUTOSAVE_TRACE_CC_DROP_NO_ROOM          1u
#define AUTOSAVE_TRACE_CC_DROP_EVACUATE_FAILED  2u
#define AUTOSAVE_TRACE_CC_DROP_ADVANCED_LIMIT   3u
#define AUTOSAVE_TRACE_CC_DROP_FX_TYPE_MISMATCH 4u
#define AUTOSAVE_TRACE_CC_DROP_NO_SOURCE        5u
#define AUTOSAVE_TRACE_CC_DROP_NO_SCRATCH       6u
#define AUTOSAVE_TRACE_CC_DROP_BAD_SELECTION    7u
#define AUTOSAVE_TRACE_CC_DROP_BAD_GEOMETRY     8u
#define AUTOSAVE_TRACE_CC_DROP_SCENE17          9u
/* S082 P3 D41: the job's Scene is still being loaded by a background Bank load. */
#define AUTOSAVE_TRACE_CC_DROP_LOAD_PENDING    10u

#define AUTOSAVE_TRACE_CC_ANOM_GROW_UNPLACEABLE      1u
#define AUTOSAVE_TRACE_CC_ANOM_SWAP_RETURN_ABANDONED 2u
#define AUTOSAVE_TRACE_CC_ANOM_SWAP_OCCUPIED         3u
#define AUTOSAVE_TRACE_CC_ANOM_REGION_REWRITE_GREW   4u
#define AUTOSAVE_TRACE_CC_ANOM_CLAIM_OTHER_SCENE     5u
#define AUTOSAVE_TRACE_CC_ANOM_TEARDOWN_CLAIM_HELD   6u
#define AUTOSAVE_TRACE_CC_ANOM_STALL_PHASE           9u

/* Append one timestamped stage record without performing filesystem I/O. */
void autosaveTrace_record(autosave_trace_stage_t stage, uint8_t flags,
                          uint32_t value);
/* Return the bounded number of records not yet acknowledged durable. */
uint16_t autosaveTrace_pendingCount(void);
/* Copy one pending record by oldest-relative index; zero reports an invalid index. */
uint8_t autosaveTrace_peekRecord(uint16_t index,
                                 uint8_t out[AUTOSAVE_TRACE_RECORD_BYTES]);
/* Acknowledge only records whose serialized bytes have passed a sync gate. */
void autosaveTrace_advanceFlushCursor(uint16_t count);
/* Return the saturated count of records overwritten before a durable flush. */
uint16_t autosaveTrace_droppedCount(void);

#endif /* AUTOSAVE_TRACE_H_ */
