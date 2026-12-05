#!/usr/bin/env python3
"""Read-only decoder for the LXR-02 development-mode trace files.

The firmware can produce these root *.bin traces:

- /bootlog.bin - an eight-byte printable operation token written after a
  pre-audio filesystem timeout/failure, optionally followed by the frozen
  64-byte HCPRMS capsule when the token is ASENSURE;
- /asavetrc.bin - a stream of eight-byte AutoSave lifecycle records
  (stage, flags, tick16, value32).
  Stage 'c' records (S075) witness Phase 6 copy/clear operations, jobs,
  drops, anomalies, early trigger writes and restores, trickle-rate work,
  suspension edges and the name-buffer loan.

With no arguments the decoder scans the repository-root SD_CARD/ for every
*.bin trace file, creates SD_CARD/logs/ when missing, and writes one
human-readable text file per trace:
<ssmmhhdaymonthyear>_<filename-without-.bin>.txt. The default SD_CARD is
resolved from this script's own location, so the scan works from any working
directory. One path argument instead decodes that single file to stdout and
writes nothing.

Every record's raw stage, flags, tick, and value bytes are preserved in the
text output next to the decoded function name, inputs, outputs, statuses, and
field meanings.

Format authorities: knowledge_files/specification_reference/DEV_MODES.md,
Core/Bank/Scene/AutosaveTrace.h, Core/Bank/Scene/Autosave.h, and
Core/Hardware/SD/filesystem.c. Session 072 Steps 3–4 add Scene parameter 40,
the live Effect type-token bytes, and the 419-cell Effect projection.
"""

from __future__ import annotations

import argparse
import time
from collections import Counter
from pathlib import Path


RECORD_BYTES = 8
CAPSULE_BYTES = 64


# ---------------------------------------------------------------------------
# /bootlog.bin: stable eight-byte operation tokens from
# filesystem_bootLogCodeForOperation(). The token carries no phase or payload;
# its meaning is the operation that reached the boot timeout/failure path.
# ---------------------------------------------------------------------------

BOOT_CODES = {
    "FSFLUSH ": ("filesystem_flushFinish_tick",
                 "final FAT sync gate after a completed operation"),
    "INSINDEX": ("filesystem_createBootIndex_tick",
                 "boot-time Instrument registry .hcindex creation"),
    "LIBINDEX": ("filesystem_createLibraryIndex_tick",
                 "library .hcindex creation/rewrite"),
    "HCNAMES ": ("filesystem_writeResidentNames_tick",
                 "root /.hcnames identity-register write"),
    "ASENSURE": ("filesystem_ensureAutosaveFiles_tick",
                 "hidden .hcprms1/.hcprms2 A/B pair ensure; a frozen "
                 "timeout appends the 64-byte capsule decoded below"),
    "KITLOAD ": ("filesystem_loadKitDirectory_tick",
                 "root Kit directory load"),
    "SCNELOAD": ("filesystem_loadSceneDirectory_tick",
                 "root Scene directory load"),
    "BANKLOAD": ("filesystem_loadBankDirectory_tick",
                 "root Bank directory load"),
    "GLOBLOAD": ("filesystem_loadGlobals_tick",
                 "root settings.cfg load"),
    "MLRNLOAD": ("filesystem_loadMidiLearn_tick",
                 "root midilrn.cfg (MIDI Learn) load + midilrn.tmp recovery"),
    "KITSCAN ": ("filesystem_scanKits_tick",
                 "/Kit directory scan"),
    "SCNSCAN ": ("filesystem_scanScenes_tick",
                 "/Scene directory scan"),
    "BNKSCAN ": ("filesystem_scanBanks_tick",
                 "/Bank directory scan"),
    "INSSCAN ": ("filesystem_scanInstruments_tick",
                 "Instrument library directory scan"),
    "NAMEREPR": ("filesystem_repairNames_tick",
                 "library display-name repair"),
    "BIDXLOAD": ("filesystem_loadLibraryIndex_tick",
                 "read-only /Bank/.hcindex reload"),
    "SIDXLOAD": ("filesystem_loadLibraryIndex_tick",
                 "read-only /Scene/.hcindex reload"),
    "KIDXLOAD": ("filesystem_loadLibraryIndex_tick",
                 "read-only /Kit/.hcindex reload"),
    # Historical token from older firmware; kept so old cards stay readable.
    "KITQUAR ": ("legacy Bank-child Kit quarantine",
                  "retired all-Bank quarantine probe from older builds"),
}


# ---------------------------------------------------------------------------
# /asavetrc.bin: eight-byte records (stage, flags, tick16, value32).
# Stage constants and flag/value layouts come from AutosaveTrace.h.
# ---------------------------------------------------------------------------

STAGE_ENUM = {
    "D": "AUTOSAVE_TRACE_STAGE_DIRTY",
    "I": "AUTOSAVE_TRACE_STAGE_INSTRUMENT_MARK",
    "J": "AUTOSAVE_TRACE_STAGE_INSTRUMENT_COMMIT",
    "N": "AUTOSAVE_TRACE_STAGE_INSTRUMENT_ENTRY",
    "L": "AUTOSAVE_TRACE_STAGE_LOAD_MARK",
    "S": "AUTOSAVE_TRACE_STAGE_SCHEDULED",
    "A": "AUTOSAVE_TRACE_STAGE_ADMITTED",
    "V": "AUTOSAVE_TRACE_STAGE_VALIDATED",
    "M": "AUTOSAVE_TRACE_STAGE_MASK_MERGED",
    "C": "AUTOSAVE_TRACE_STAGE_CAPTURED",
    "P": "AUTOSAVE_TRACE_STAGE_PUBLISHED",
    "T": "AUTOSAVE_TRACE_STAGE_TERMINAL",
    "R": "AUTOSAVE_TRACE_STAGE_SCENE_LOAD_COMPLETE",
    "W": "AUTOSAVE_TRACE_STAGE_WRITER_SUPPRESSED",
    "F": "AUTOSAVE_TRACE_STAGE_TRACE_SUPPRESSED",
    "G": "AUTOSAVE_TRACE_STAGE_TRACE_DROPPED",
    "B": "AUTOSAVE_TRACE_STAGE_BANK_PRESENT",
    "X": "AUTOSAVE_TRACE_STAGE_PHASE_STALL",
    "O": "AUTOSAVE_TRACE_STAGE_SAVE_LIFECYCLE",
    "E": "AUTOSAVE_TRACE_STAGE_OPERATION_ERROR",
    "Y": "AUTOSAVE_TRACE_STAGE_SCAN_PARENT_DIAG",
    "Q": "AUTOSAVE_TRACE_STAGE_BOOT_READER",
    "Z": "AUTOSAVE_TRACE_STAGE_DIRTY_COUNT_MISMATCH",
    # H: DEV-only shared background-budget interval summary.
    "H": "AUTOSAVE_TRACE_STAGE_BUDGET_REPORT",
    # c: S075 Phase 6 copy/clear lifecycle and risk witness.
    "c": "AUTOSAVE_TRACE_STAGE_COPY_CLEAR",
    # b: S082 Bank child preview completion with presence and content masks.
    "b": "AUTOSAVE_TRACE_STAGE_BANK_PREVIEW",
    # h: S082 review F5 HCNAMES provenance and Load/Save pot-drop evidence.
    "h": "AUTOSAVE_TRACE_STAGE_HCNAMES_PROVENANCE",
    # m: S083 midilrn.cfg (MIDI Learn table) writes and boot recovery.
    "m": "AUTOSAVE_TRACE_STAGE_MIDI_LEARN_FILE",
    # s: S090 P2 pre-audio AutoSave settle stage (START / FAIL / END).
    "s": "AUTOSAVE_TRACE_STAGE_BOOT_SETTLE",
    "d": "AUTOSAVE_TRACE_STAGE_DIR_TRIM",
    # w: S090 P5 F5 filesystem facade owner transitions (Load/Save timing).
    "w": "AUTOSAVE_TRACE_STAGE_FS_OWNER",
    "f": "AUTOSAVE_TRACE_STAGE_FS_PASS",
    "k": "AUTOSAVE_TRACE_STAGE_LOADSAVE_CLICK",
    # x: S098 P1 Scene switch decision (keep mask, Effect, compare time).
    "x": "AUTOSAVE_TRACE_STAGE_SCENE_SWITCH",
    # p: S094 P2 per-slot render cycle probe (DWT, DEV only).
    "p": "AUTOSAVE_TRACE_STAGE_CPU_PROBE",
}

STAGE_PRODUCER = {
    "D": "autosave_markPayloadOffsetDirty()",
    "I": "autosave_markWholeInstrumentDirty()",
    "J": "presetManager on_instrument_load_complete()",
    "N": "menu_traceInstrumentEntry()",
    "L": "autosave_markKitDirty() / autosave_markSceneWithoutPatternDirty()",
    "S": "filesystem_autosaveWriterSchedule_tick()",
    "A": "filesystem_autosaveWriterSchedule_tick()",
    "V": "filesystem_autosaveParameterDrain_tick()",
    "M": "filesystem_autosaveParameterDrain_tick()",
    "C": "filesystem_autosaveTraceCaptured()",
    "P": "filesystem_autosaveParameterDrain_tick()",
    "T": "filesystem_autosaveWriterCompleted()",
    "R": "on_scene_load_complete()",
    "W": "filesystem_autosaveWriterSchedule_tick()",
    "F": "filesystem_autosaveTraceFlushSchedule_tick() / "
         "filesystem_autosaveTraceFlushCompleted()",
    "G": "filesystem_autosaveTraceFlushCompleted()",
    "B": "filesystem_loadBankDirectory_tick() / autosave_getLivePayloadByte()",
    "X": "filesystem_pollPhaseStall() call sites (delete-slot / Bank Save "
         "entry / AutoSave drain)",
    "O": "Kit/Scene/Bank/Instrument Save request+tick functions, and "
         "menu_requestKitEntryNames()/menu_handleLoadSaveMenu()",
    "E": "filesystem_complete() / filesystem_completeLibraryIndexRebuild() "
         "-- fires for ANY internal operation's FS_STATUS_ERROR completion, "
         "not just Save",
    "Y": "RETIRED -- was filesystem_deleteSlotDirectory_tick() "
         "FS_DELETE_SLOT_DELETE_MATCH, only emitted when the native "
         "delete's failure site was SCAN_PARENT_FOR_SELF_EXHAUSTED; that "
         "producer no longer exists (the bug it was diagnosing was fixed "
         "by eliminating the code path), kept only to decode already-"
         "captured Session 054 evidence",
    "Z": "autosave_maskHasDirty() DEV population audit",
    "H": "filesystem_backgroundBudgetRefill()",
    "c": "Core/Menu/CopyClear/* and filesystem suspension/loan witnesses",
    "b": "filesystem_scanBankScenes_tick() probe completion",
    "h": "filesystem HCNAMES register / Menu Load/Save (S082 review F5)",
    "m": "filesystem_midiLearnWriterCompleted() / "
         "filesystem_loadMidiLearn_tick() (S083)",
    "s": "filesystem_settleAutosaveBlocking() (S090 P2)",
    "d": "filesystem_trimDirectoryTailsBlocking() (S090 P3)",
    "w": "filesystem_traceOwnerTransition() (S090 P5)",
    "f": "filesystem_passProbe() (S097 P3)",
    "k": "menu_loadSaveTraceClick() (S097 P3)",
    "x": "preset_sceneSwitchKeepMask() (S098 P1)",
    "p": "mixer_probeEnd() (S094 P2)",
}

# AUTOSAVE_TRACE_PHASE_STALL_SITE_* (AutosaveTrace.h). Session 057 widened the
# site field to four bits and added sites 3..9; this table lagged behind until
# S074. PHASE_STALL_BEHAVIOUR records what each observer does when it fires
# (DEV_MODES.md "Stall detection" table), so a decoded X record states whether
# the operation was aborted or only observed.
PHASE_STALL_SITES = {
    0: "delete-slot resolver (filesystem_deleteSlotDirectory_tick)",
    1: "Bank Save entry (filesystem_saveBankDirectory_tick)",
    2: "runtime AutoSave drain (filesystem_autosaveParameterDrain_tick)",
    3: "Kit Save (filesystem_saveKitDirectory_tick)",
    4: "Scene Save (filesystem_saveSceneDirectory_tick)",
    5: "Kit Load (filesystem_loadKitDirectory_tick)",
    6: "Scene Load (filesystem_loadSceneDirectory_tick)",
    7: "Bank Load entry (filesystem_loadBankDirectory_tick)",
    8: "settings write (filesystem_saveGlobals_tick)",
    9: "flush finish (filesystem_flushFinish_tick)",
    10: "Bank child preview (filesystem_scanBankScenes_tick)",
    11: "HCNAMES read/update/publication (filesystem_residentNames_tick)",
    12: "runtime Load/Save watchdog (filesystem_loadSaveWatchdog, S090 P5)",
}

PHASE_STALL_BEHAVIOUR = {
    0: ("partial abort: only the pre-delete scan phases abort; a native "
        "deleteTree() in progress is observed only"),
    1: "observation only (Session 057)",
    2: ("abort: 30,000 consecutive polls with no phase change and no cursor "
        "progress (progress-aware since S074) force FS_STATUS_ERROR; the "
        "writer retries after five seconds with the dirty mask intact"),
    3: "abort (FS_STATUS_ERROR)",
    4: "observation only (Session 057)",
    5: "abort (FS_STATUS_ERROR)",
    6: "abort (FS_STATUS_ERROR)",
    7: "abort (FS_STATUS_ERROR)",
    8: "abort (FS_STATUS_ERROR)",
    9: "abort (FS_STATUS_ERROR)",
    10: "abort: preview finishes with error BkPv after 20,000 polls (S082 review F4)",
    11: ("abort: HCNAMES operation finishes with error HNst after 50,000 polls "
         "in one phase; four snapshot records (parts 0..3) (S090 P3)"),
    12: ("abort: the covered Load/Save operation made no progress for "
         "FS_LOADSAVE_WATCHDOG_MS and finished FS_STATUS_ERROR with error "
         "W<op><phase>; four snapshot records (parts 0..3) (S090 P5)"),
}

# S090 P3 site-11 snapshot decoding (AutosaveTrace.h layout).
AFATFS_FS_STATES = {0: "UNKNOWN", 1: "FATAL", 2: "INITIALIZATION", 3: "READY"}
AFATFS_ERRORS = {0: "NONE", 1: "GENERIC", 2: "BAD_MBR", 3: "BAD_FILESYSTEM_HEADER"}
AFATFS_RENAME_PHASES = [
    "INITIAL", "FIND_SOURCE", "LOAD_SOURCE_ENTRY", "PREPARE_NEW_NAME",
    "COLLISION_SCAN_BEGIN", "COLLISION_SCAN", "PREPARE_NEW_RUN_SEEK",
    "PREPARE_NEW_RUN_TARGET", "WAIT_TARGET_PERSISTENCE",
    "RETIRE_OLD_TERMINATOR_TAIL", "WRITE_NEW_RUN", "RETIRE_OLD_RUN", "FINISH",
]
AFATFS_REMOVE_PHASES = [
    "INITIAL", "SCAN", "LOAD_ENTRY", "TRUNCATE_FILE", "RETIRE_NAME_RUN",
    "RESTART_SCAN", "FINISH",
]
SDCARD_STATES = [
    "IDLE", "SENDING_CMD", "READING_WAIT_TOKEN", "READING_DATA",
    "READING_CRC", "WRITING_TOKEN", "WRITING_DATA", "WRITING_CRC",
    "WRITING_WAIT_BUSY",
]
SDCARD_OPERATIONS = {0: "READ", 1: "WRITE", 2: "ERASE"}


def _nth(names, i):
    return names[i] if 0 <= i < len(names) else f"#{i}"


def decode_hcnames_stall(flags, value):
    """Decode one PHASE_STALL site-11 (S090 P3) or site-12 (S090 P5) part
    (flags bits 5..6). Part 2 carries wait_ms in bits 16..28 and the open
    AsyncFATFS handle count in bits 29..31 since S090 P5."""
    part = (flags >> 5) & 0x03
    if part == 0:
        return (f"part 0 summary: op_phase={value & 0xFF}, "
                f"current_op={(value >> 8) & 0xFF}, "
                f"rename active={(value >> 24) & 1} phase="
                f"{_nth(AFATFS_RENAME_PHASES, (value >> 16) & 0x1F)}, "
                f"remove active={(value >> 25) & 1} phase="
                f"{_nth(AFATFS_REMOVE_PHASES, (value >> 21) & 0x07)}, "
                f"cwd busy={(value >> 26) & 1}, fs_state="
                f"{AFATFS_FS_STATES.get((value >> 27) & 0x03)}, last_error="
                f"{AFATFS_ERRORS.get((value >> 29) & 0x03)}")
    if part == 1:
        def idx(v):
            return "none" if v == 0 else str(v - 1)
        # S094 P3: 16 cache slots, 5-bit fields (filesystem.c part 1).
        return (f"part 1 cache (of 16): locked={value & 0x1F}, "
                f"retained={(value >> 5) & 0x1F}, "
                f"dirty={(value >> 10) & 0x1F}, "
                f"empty={(value >> 15) & 0x1F}, reading={(value >> 20) & 1}, "
                f"writing={(value >> 21) & 1}; "
                f"cwd retain={idx((value >> 22) & 0x1F)}, "
                f"cwd lock={idx((value >> 27) & 0x1F)}")
    if part == 2:
        return (f"part 2 SD: state={_nth(SDCARD_STATES, value & 0xF)}, "
                f"operation={SDCARD_OPERATIONS.get((value >> 4) & 0x3)}, "
                f"callback_pending={(value >> 6) & 1}, consecutive refused "
                f"commands={(value >> 7) & 0x1FF}"
                f"{'+' if ((value >> 7) & 0x1FF) == 511 else ''}, "
                f"wait_ms={(value >> 16) & 0x1FFF}, "
                f"open AsyncFATFS handles={(value >> 29) & 0x7} of 5")
    return f"part 3 SD: block={value}"

SAVE_LIFECYCLE_TYPES = {0: "Kit", 1: "Scene", 2: "Bank", 3: "Instrument"}

SAVE_LIFECYCLE_CHECKPOINTS = {
    0: "REQUEST",
    1: "DELETE_RESULT",
    2: "CREATE_RESULT",
    3: "SOURCE_STAGED",
    4: "FINISH",
}

# fs_delete_slot_reason_t (filesystem.c), packed into a failed DELETE_RESULT
# record's value bits 16-19.
DELETE_SLOT_REASONS = {
    0: "NONE",
    1: "SCAN_IO (AFATFS_OPERATION_FAILURE from findNextObject)",
    2: "MALFORMED_LFN (matching candidate's LFN run failed validation)",
    3: "WRONG_KIND (matching candidate is not a directory)",
    4: "DUPLICATE (a second same-slot candidate was seen during the scan)",
    5: "MATCH_COUNT_BACKSTOP (match_count>1 with no per-match reason set "
       "-- should not normally happen independently of DUPLICATE)",
    6: "DELETE_REJECTED (afatfs_deleteTree() refused to start)",
    7: "DELETE_RESULT (native delete finished with a non-OK "
       "afatfsResultCode_t; see the detail field)",
    8: "DIR_OPEN_FAILED (the synchronous \".\" open resolved to a NULL "
       "handle -- open-handle-pool pressure or an invalid "
       "afatfs.currentDirectory, not a scan/match problem)",
    9: "STALL_ABANDONED (the 50,000-poll stall observer gave up on "
       "OPEN_SCAN/SCAN_NEXT/CLOSE_SCAN; see the paired X/PHASE_STALL "
       "record for the exact phase)",
}

# fs_internal_op_t (filesystem.c), in declaration order -- its numeric value
# is simply its index here since the enum assigns no explicit values.
# Packed into an E/OPERATION_ERROR record's value bits 0-7.
FS_INTERNAL_OPS = [
    "FS_INTERNAL_OP_NONE",
    "FS_INTERNAL_OP_FLUSH_FINISH",
    "FS_INTERNAL_OP_CREATE_BOOT_INDEX",
    "FS_INTERNAL_OP_CREATE_LIBRARY_INDEX",
    "FS_INTERNAL_OP_WRITE_HCNAMES",
    "FS_INTERNAL_OP_WRITE_BOOT_LOG",
    "FS_INTERNAL_OP_ENSURE_AUTOSAVE_FILES",
    "FS_INTERNAL_OP_AUTOSAVE_PARAMETER_DRAIN",
    "FS_INTERNAL_OP_AUTOSAVE_TRACE_FLUSH",
    "FS_INTERNAL_OP_PATTERN_TRACE_FLUSH",
    "FS_INTERNAL_OP_AUTOSAVE_PATTERN_DRAIN",
    "FS_INTERNAL_OP_VALIDATE_AUTOSAVE_WINNER",
    "FS_INTERNAL_OP_REGENERATE_HCNAMES_FROM_WINNER",
    "FS_INTERNAL_OP_PUBLISH_HCNAMES_REGISTER",
    "FS_INTERNAL_OP_LOAD_HCNAMES_INSTRUMENT",
    "FS_INTERNAL_OP_UPDATE_HCNAMES_INSTRUMENT",
    "FS_INTERNAL_OP_LOAD_HCNAMES_KIT",
    "FS_INTERNAL_OP_UPDATE_HCNAMES_KIT",
    "FS_INTERNAL_OP_LOAD_HCNAMES_SCENE",
    "FS_INTERNAL_OP_UPDATE_HCNAMES_SCENE",
    "FS_INTERNAL_OP_UPDATE_HCNAMES_PATTERN",
    "FS_INTERNAL_OP_UPDATE_HCNAMES_COPY",
    "FS_INTERNAL_OP_LOAD_KIT",
    "FS_INTERNAL_OP_LOAD_KIT_MORPH",
    "FS_INTERNAL_OP_LOAD_SCENE",
    "FS_INTERNAL_OP_LOAD_BANK",
    "FS_INTERNAL_OP_SAVE_KIT",
    "FS_INTERNAL_OP_SAVE_SCENE",
    "FS_INTERNAL_OP_SAVE_BANK",
    "FS_INTERNAL_OP_SAVE_INSTRUMENT_MORPH",
    "FS_INTERNAL_OP_LOAD_MORPH",
    "FS_INTERNAL_OP_LOAD_PATTERN",
    "FS_INTERNAL_OP_SAVE_PATTERN",
    "FS_INTERNAL_OP_LOAD_ALL",
    "FS_INTERNAL_OP_SAVE_ALL",
    "FS_INTERNAL_OP_LOAD_PERFORMANCE",
    "FS_INTERNAL_OP_SAVE_PERFORMANCE",
    "FS_INTERNAL_OP_LOAD_GLOBALS",
    "FS_INTERNAL_OP_SAVE_GLOBALS",
    "FS_INTERNAL_OP_SCAN_KITS",
    "FS_INTERNAL_OP_SCAN_SCENES",
    "FS_INTERNAL_OP_SCAN_BANKS",
    "FS_INTERNAL_OP_SCAN_PATTERNS",
    "FS_INTERNAL_OP_SCAN_BANK_SCENES",
    "FS_INTERNAL_OP_SCAN_INSTRUMENTS",
    "FS_INTERNAL_OP_REPAIR_NAMES",
    "FS_INTERNAL_OP_LOAD_INSTRUMENT",
    "FS_INTERNAL_OP_SAVE_INSTRUMENT",
    "FS_INTERNAL_OP_SAVE_INSTRUMENT_TEMP",
    "FS_INTERNAL_OP_LOAD_NAME",
    "FS_INTERNAL_OP_LOAD_INDEX",
    "FS_INTERNAL_OP_LOAD_LIBRARY_INDEX",
    "FS_INTERNAL_OP_LOAD_MIDILEARN",
    "FS_INTERNAL_OP_SAVE_MIDILEARN",
]
# NOTE: keep this list in sync with the fs_internal_op_t enum in
# filesystem.c by hand -- there is no automatic extraction here. If a
# decoded op name looks wrong, re-diff this list against the enum first.

# afatfsResultCode_t (asyncfatfs.h), packed into a failed DELETE_RESULT
# record's value bits 20-23 only when reason == 7 (DELETE_RESULT).
AFATFS_RESULT_CODES = {
    0: "AFATFS_RESULT_OK",
    1: "AFATFS_RESULT_NOT_FOUND",
    2: "AFATFS_RESULT_ALREADY_EXISTS",
    3: "AFATFS_RESULT_INVALID_NAME",
    4: "AFATFS_RESULT_UNSUPPORTED_NAME",
    5: "AFATFS_RESULT_NOT_EMPTY",
    6: "AFATFS_RESULT_NOT_DIRECTORY",
    7: "AFATFS_RESULT_NOT_FILE",
    8: "AFATFS_RESULT_IO_ERROR",
    9: "AFATFS_RESULT_CORRUPT_LFN_RUN",
    10: "AFATFS_RESULT_UNSUPPORTED_LAYOUT",
}

# afatfsDeleteTreeFailureSite_e (asyncfatfs.c), packed into a failed
# DELETE_RESULT record's value bits 24-31, only meaningful when reason == 7
# (DELETE_RESULT) -- i.e. which of the ~17 distinct checks inside
# afatfs_deleteTreeContinue() actually produced that afatfsResultCode_t.
ASYNCFATFS_DELETE_TREE_FAILURE_SITES = {
    0: "NONE",
    1: "OPEN_DIR_BAD_ROOT_ON_FAT32 (target's firstCluster==0 but "
       "filesystem isn't FAT16)",
    2: "OPEN_DIR_CLUSTER_OUT_OF_RANGE (target's firstCluster out of the "
       "volume's legal range)",
    3: "SCAN_ROOT_CLUSTER_MISMATCH (directory exhausted at what should be "
       "the delete root, but its firstCluster disagrees with the copied "
       "root identity)",
    4: "SCAN_MALFORMED_OBJECT (a scanned child failed "
       "afatfs_validateObjectInfo(), and is not simply a malformed-LFN "
       "case)",
    5: "SCAN_CHILD_CLUSTER_OUT_OF_RANGE (a scanned child's firstCluster is "
       "out of range or an end-of-chain marker)",
    6: "SCAN_STRUCTURAL_BUDGET_EXHAUSTED_DESCEND (the numClusters*2 "
       "structural budget hit zero before descending into a child "
       "directory)",
    7: "ASCEND_BAD_DOTDOT_ENTRY (a child directory's own \"..\" entry is "
       "missing/malformed)",
    8: "ASCEND_PARENT_CLUSTER_OUT_OF_RANGE (the cluster read from a "
       "child's \"..\" entry is out of the volume's legal range)",
    9: "ASCEND_PARENT_CLUSTER_MISMATCH (a child directory's own \"..\" "
       "cluster disagrees with the parent cluster recorded when this "
       "traversal descended into it -- the leading hypothesis for "
       "Session 054's slot-11 evidence; see the paired "
       "SCAN_PARENT_FOR_SELF_EXHAUSTED site)",
    10: "SCAN_PARENT_BAD_ROOT_ON_FAT32 (recovered parentCluster==0 but "
        "filesystem isn't FAT16)",
    11: "SCAN_PARENT_FOR_SELF_EXHAUSTED (re-scanning the recovered parent "
        "never found an entry whose exact SFN pointer AND firstCluster "
        "match what was recorded on descent -- the other half of the "
        "slot-11 pair with ASCEND_PARENT_CLUSTER_MISMATCH)",
    12: "SCAN_PARENT_FOR_SELF_MATCH_CLUSTER_OUT_OF_RANGE (found the exact "
        "matching entry in the parent, but its firstCluster is now out of "
        "range)",
    13: "RETIRE_ENTRIES_ROOT_CLUSTER_MISMATCH (finished retiring what "
        "should be the delete root's own name entries, but its "
        "firstCluster disagrees with the copied root identity)",
    14: "FREE_CLUSTERS_NONFILE_NONZERO_SIZE (currentCluster==0 but the "
        "target isn't a zero-length file -- an empty directory should "
        "never reach this check with a nonzero size)",
    15: "FREE_CLUSTERS_CLUSTER_OUT_OF_RANGE_OR_BUDGET (currentCluster out "
        "of range, or the structural budget hit zero while freeing a "
        "cluster chain)",
    16: "FREE_CLUSTERS_NEXT_CLUSTER_INVALID (the FAT's next-cluster link "
        "is free space, or out of range and not an end-of-chain marker)",
    17: "CORRUPT_PHASE (defensive catch-all: op->phase held a value no "
        "case matches -- should not be reachable)",
}

INSTRUMENT_TYPES = {0: "drm", 1: "snr", 2: "cym", 3: "hat"}

ENTRY_PHASES = {
    1: "request",
    2: "HCNAMES request",
    3: "HCNAMES complete",
    4: "HCNAMES flush",
    5: "HCNAMES flushed",
    6: "temp request",
    7: "temp complete",
    8: "index request",
    9: "index complete",
}

# AutoSave payload geometry (payload-relative), from Autosave.h/AUTOSAVE.md.
# Session 060 Phase C added 2-byte source fields after each 8-byte name,
# shifting parameters from offset 8 to 10 (Scene/Kit) and 11 to 13
# (Instrument).
BANK_BYTES = 128
VOICE_EDIT_MASK_OFFSET = 13
VOICE_EDIT_MASK_BYTES = 16 * 2
SCENE_BYTES = 1920
SCENE_NAME_BYTES = 8
SCENE_SOURCE_OFF = 8
SCENE_SOURCE_BYTES = 2
SCENE_PARAMS_OFF = 10
SCENE_PARAM_COUNT = 41
EFFECT_OFF = 128
EFFECT_BYTES = 512
KIT_OFF = 640
KIT_NAME_BYTES = 8
KIT_SOURCE_OFF = 8
KIT_SOURCE_BYTES = 2
KIT_PARAMS_OFF = 10
KIT_PARAM_COUNT = 2
KIT_INST_OFF = 128
INST_BYTES = 192
INST_TYPE_BYTES = 3
INST_NAME_OFF = 3
INST_NAME_BYTES = 8
INST_SOURCE_OFF = 11
INST_SOURCE_BYTES = 2
INST_NORMAL_OFF = 13
INST_NORMAL_BYTES = 72
INST_MORPH_OFF = 85
INST_MORPH_BYTES = 72

SCENE_PARAM_NAMES = {
    0: "mrp",
    1: "1vm", 2: "2vm", 3: "3vm", 4: "4vm", 5: "5vm", 6: "6vm",
    7: "srt",
    8: "1ou", 9: "2ou", 10: "3ou", 11: "4ou", 12: "5ou", 13: "6ou",
    14: "1fx", 15: "2fx", 16: "3fx", 17: "4fx", 18: "5fx", 19: "6fx",
    20: "fdr0", 21: "fdr1", 22: "fdr2", 23: "fdr3", 24: "fdr4", 25: "fdr5",
    26: "mch0", 27: "mch1", 28: "mch2", 29: "mch3", 30: "mch4", 31: "mch5",
    32: "mch6",
    33: "mnt0", 34: "mnt1", 35: "mnt2", 36: "mnt3", 37: "mnt4", 38: "mnt5",
    39: "mnt6",
    40: "fxm_amt",
}

KIT_PARAM_NAMES = {
    0: "7dc",
    1: "7dc_mrp",
}


def u16(data: bytes) -> int:
    return int.from_bytes(data, "little")


def u24(data: bytes) -> int:
    return int.from_bytes(data + b"\0", "little")


def u32(data: bytes) -> int:
    return int.from_bytes(data, "little")


def scene_mask_text(value: int) -> str:
    scenes = [i for i in range(16) if value & (1 << i)]
    return "{" + ",".join(str(i) for i in scenes) + "}" if scenes else "{}"


def instrument_type_text(value: int) -> str:
    if value in INSTRUMENT_TYPES:
        return f"{value} ({INSTRUMENT_TYPES[value]})"
    return f"{value} (unknown)"


def payload_region_text(offset: int) -> str:
    """Describe one payload-relative dirty byte using the on-card geometry."""
    if offset < BANK_BYTES:
        if offset < 2:
            return f"Bank restore_slot byte{offset}"
        if offset < 10:
            return f"Bank name byte{offset - 2}"
        if offset < 12:
            return f"Bank scene_present_mask byte{offset - 10}"
        if offset == 12:
            return "Bank active_scene"
        if offset < VOICE_EDIT_MASK_OFFSET + VOICE_EDIT_MASK_BYTES:
            return (f"Bank scene_mask_voice_edit Scene{(offset - VOICE_EDIT_MASK_OFFSET) // 2} "
                    f"byte{(offset - VOICE_EDIT_MASK_OFFSET) % 2}")
        return f"Bank reserved byte{offset}"
    scene = (offset - BANK_BYTES) // SCENE_BYTES
    rel = (offset - BANK_BYTES) % SCENE_BYTES
    if scene >= 16:
        return f"payload byte {offset} (outside the 16 Scene regions)"
    name = f"Scene{scene}"
    if rel < SCENE_NAME_BYTES:
        return f"{name} name byte{rel}"
    if rel < SCENE_SOURCE_OFF + SCENE_SOURCE_BYTES:
        return f"{name} source byte{rel - SCENE_SOURCE_OFF}"
    if rel < SCENE_PARAMS_OFF + SCENE_PARAM_COUNT:
        idx = rel - SCENE_PARAMS_OFF
        pname = SCENE_PARAM_NAMES.get(idx, f"[{idx}]")
        return f"{name} scene-param {pname}"
    if rel < EFFECT_OFF:
        return f"{name} scene reserved byte{rel}"
    if rel < EFFECT_OFF + EFFECT_BYTES:
        effect_rel = rel - EFFECT_OFF
        if effect_rel < 3:
            return f"{name} effect type-token byte{effect_rel}"
        if effect_rel < 11:
            return f"{name} effect name byte{effect_rel - 3}"
        parameter = effect_rel - 11
        if parameter == 0:
            return f"{name} effect seq run_mode"
        if parameter == 1:
            return f"{name} effect seq length"
        if parameter == 2:
            return f"{name} effect seq step_scale"
        if parameter < 67:
            return f"{name} effect normal[{parameter - 3}]"
        if parameter < 131:
            return f"{name} effect morph[{parameter - 67}]"
        if parameter < 419:
            step, field = divmod(parameter - 131, 18)
            if field == 0:
                return f"{name} effect step{step} mask_lo"
            if field == 1:
                return f"{name} effect step{step} mask_hi"
            return f"{name} effect step{step} lane{field - 2}"
        return f"{name} effect reserved byte{effect_rel}"
    if rel < KIT_OFF:
        return f"{name} scene padding byte{rel - EFFECT_OFF}"
    kit_rel = rel - KIT_OFF
    if kit_rel < KIT_NAME_BYTES:
        return f"{name} kit name byte{kit_rel}"
    if kit_rel < KIT_SOURCE_OFF + KIT_SOURCE_BYTES:
        return f"{name} kit source byte{kit_rel - KIT_SOURCE_OFF}"
    if kit_rel < KIT_PARAMS_OFF + KIT_PARAM_COUNT:
        idx = kit_rel - KIT_PARAMS_OFF
        pname = KIT_PARAM_NAMES.get(idx, f"[{idx}]")
        return f"{name} kit-param {pname}"
    if kit_rel < KIT_INST_OFF:
        return f"{name} kit reserved byte{kit_rel}"
    slot = (kit_rel - KIT_INST_OFF) // INST_BYTES
    ir = (kit_rel - KIT_INST_OFF) % INST_BYTES
    if slot >= 6:
        return f"{name} kit reserved byte{kit_rel}"
    base = f"{name} instrument[{slot}]"
    if ir < INST_TYPE_BYTES:
        return f"{base} type-token byte{ir}"
    if ir < INST_NAME_OFF + INST_NAME_BYTES:
        return f"{base} name byte{ir - INST_NAME_OFF}"
    if ir < INST_SOURCE_OFF + INST_SOURCE_BYTES:
        return f"{base} source byte{ir - INST_SOURCE_OFF}"
    if ir < INST_NORMAL_OFF + INST_NORMAL_BYTES:
        return f"{base} normal[{ir - INST_NORMAL_OFF}]"
    if ir < INST_MORPH_OFF + INST_MORPH_BYTES:
        return f"{base} morph[{ir - INST_MORPH_OFF}]"
    return f"{base} padding byte{ir - INST_MORPH_OFF - INST_MORPH_BYTES}"


# AUTOSAVE_TRACE_CC_* (AutosaveTrace.h; S075 trace debug).
CC_EVENTS = {
    0x01: "OP_START", 0x02: "OP_REFUSED", 0x03: "SOURCE_SET",
    0x04: "OP_RELEASE", 0x05: "OP_FINISH", 0x10: "JOB_START",
    0x11: "JOB_STATS", 0x12: "JOB_END", 0x13: "JOB_STALL",
    0x14: "CHECK_FAIL", 0x15: "QUEUE_FULL", 0x16: "PASTE_NOOP",
    0x17: "JOB_TRICKLE", 0x18: "ANOMALY", 0x19: "EARLY_RESTORED",
    0x20: "REG_ADD", 0x21: "REG_REFUSED", 0x22: "REG_DONE",
    0x23: "FX_CLEAR", 0x24: "EARLY_TRIG", 0x30: "FANOUT",
    0x31: "MASK_SET", 0x40: "SCRATCH", 0x41: "FS_REFUSED",
    0x42: "NAMES", 0x50: "SUSPEND", 0x51: "SNAPSHOT_GATE",
}
CC_KINDS = {1: "step", 2: "bar", 3: "track", 4: "scene", 5: "fx-step"}
CC_DROP = {0: "none", 1: "NO_ROOM", 2: "EVACUATE_FAILED",
           3: "ADVANCED_LIMIT", 4: "FX_TYPE_MISMATCH", 5: "NO_SOURCE",
           6: "NO_SCRATCH", 7: "BAD_SELECTION", 8: "BAD_GEOMETRY",
           9: "SCENE17", 10: "LOAD_PENDING"}
CC_ANOMALY = {1: "GROW_UNPLACEABLE", 2: "SWAP_RETURN_ABANDONED",
              3: "SWAP_OCCUPIED", 4: "REGION_REWRITE_GREW",
              5: "CLAIM_OTHER_SCENE", 6: "TEARDOWN_CLAIM_HELD",
              9: "STALL_PHASE"}
CC_REFUSAL = ["recording", "erasing", "storage busy",
              "Instrument transaction", "mode", "previous jobs queued"]
CC_FANOUT = {1: "copy instrument", 2: "copy kit", 3: "copy effect",
             4: "clear send", 5: "clear fx", 6: "FX step paste"}


def cc_job_text(v: int) -> str:
    """Decode a copy/clear job descriptor (JD)."""
    op = v & 0xFF
    cls = "paste" if (op & 0xF0) == 0x10 else (
        "clear" if (op & 0xF0) == 0x20 else f"class0x{op & 0xF0:02x}")
    kind = CC_KINDS.get((v >> 8) & 0x7, f"kind{(v >> 8) & 0x7}")
    track = (v >> 15) & 0x7
    return (f"{cls} sel={op & 0xF} {kind} Scene{(v >> 11) & 0xF} "
            f"track={'-' if track == 7 else track + 1} "
            f"start={(v >> 18) & 0x7F} end={(v >> 25) & 0x7F}")


def cc_record_text(flags: int, v: int) -> str:
    """Decode one stage-'c' value32 by its event (flags)."""
    ev = CC_EVENTS.get(flags, f"event0x{flags:02x}")
    if flags in (0x10, 0x13, 0x15, 0x16):
        return f"{ev}: {cc_job_text(v)}"
    if flags == 0x01:
        return (f"{ev}: phase={(v & 3)} mode={(v >> 2) & 7} "
                f"op#{(v >> 8) & 0xF} queued={(v >> 16) & 0xFF}")
    if flags == 0x02:
        why = [n for i, n in enumerate(CC_REFUSAL) if v & (1 << i)]
        return (f"{ev}: {', '.join(why) or 'none'} mode={(v >> 8) & 7} "
                f"queued={(v >> 16) & 0xFF}")
    if flags == 0x03:
        return (f"{ev}: {CC_KINDS.get(v & 7, v & 7)} Scene{(v >> 3) & 0xF} "
                f"track={((v >> 7) & 7) + 1} start={(v >> 10) & 0x7F} "
                f"end={(v >> 17) & 0x7F} mode={(v >> 24) & 7}")
    if flags == 0x04:
        return (f"{ev}: started={v & 1} menu={(v >> 1) & 1} "
                f"queued={(v >> 8) & 0xFF}")
    if flags == 0x05:
        names = ["none", "written", "error", "gave up"][(v >> 28) & 3]
        return (f"{ev}: done={v & 0xFF} dropped={(v >> 8) & 0xFF} "
                f"register passes={(v >> 16) & 0xFF} op#{(v >> 24) & 0xF} "
                f"names={names}")
    if flags == 0x11:
        return (f"{ev}: slides={v & 0xFF} swap rewrites={(v >> 8) & 0xFF} "
                f"retarget dropped={(v >> 16) & 0xFF} "
                f"evacuations={(v >> 24) & 0xF} claim wait={(v >> 28) & 0xF}")
    if flags == 0x12:
        res = {0: "DONE", 2: "DROP"}.get(v & 3, f"result{v & 3}")
        return (f"{ev}: {res} reason={CC_DROP.get((v >> 2) & 0x3F, '?')} "
                f"detail=0x{(v >> 8) & 0xFF:02x} ticks={(v >> 16) & 0xFFFF}")
    if flags == 0x14:
        return (f"{ev}: free={v & 0x7FF} step#{(v >> 11) & 0x7F} "
                f"new={(v >> 18) & 0x3F} old={(v >> 24) & 0x3F} chunks")
    if flags == 0x17:
        return f"{ev}: trickle ticks={v & 0xFFFF} calls={(v >> 16) & 0xFFFF}"
    if flags == 0x18:
        return (f"{ev}: {CC_ANOMALY.get(v & 0xFF, v & 0xFF)} "
                f"Scene{(v >> 12) & 0xF} track={(v >> 8) & 0xF} "
                f"step={(v >> 16) & 0xFF} extra=0x{(v >> 24) & 0xFF:02x}")
    if flags == 0x19:
        return (f"{ev}: restored={v & 0xFF} left alone={(v >> 8) & 0xFF} "
                f"slot={(v >> 16) & 3}")
    if flags in (0x20, 0x21):
        tail = (f"count={(v >> 20) & 0xF} lane={(v >> 24) & 0xF}"
                if flags == 0x20 else
                f"reason={['', 'full', 'other Scene', 'pending', 'no target'][(v >> 20) & 0xF] if ((v >> 20) & 0xF) < 5 else '?'}")
        return f"{ev}: target={v & 0xFFFF} Scene{(v >> 16) & 0xF} {tail}"
    if flags == 0x22:
        return (f"{ev}: target={v & 0xFFFF} steps={(v >> 16) & 0x3FF} "
                f"swap rewrites={(v >> 26) & 0x1F} dropped={(v >> 31) & 1}")
    if flags == 0x23:
        return (f"{ev}: mask=0x{v & 0xFFFF:04x} {scene_mask_text(v & 0xFFFF)} "
                f"Scene{(v >> 16) & 0xF} step={(v >> 20) & 0xF} "
                f"lane={(v >> 24) & 0xF} changed={(v >> 28) & 1}")
    if flags == 0x24:
        what = "paste" if (v >> 8) & 1 else "clear"
        return (f"{ev}: {what} steps={v & 0xFF} src mask={(v >> 9) & 1} "
                f"{CC_KINDS.get((v >> 16) & 7, '?')} Scene{(v >> 19) & 0xF} "
                f"track={((v >> 23) & 7) + 1} slot={(v >> 26) & 3}")
    if flags == 0x30:
        return (f"{ev}: {CC_FANOUT.get((v >> 20) & 0xF, '?')} "
                f"dst Scene{(v >> 16) & 0xF} mask=0x{v & 0xFFFF:04x} "
                f"{scene_mask_text(v & 0xFFFF)} active={(v >> 24) & 1} "
                f"slot={(v >> 25) & 0xF}")
    if flags == 0x31:
        how = "reset" if (v >> 20) & 1 else f"exchange from Scene{(v >> 21) & 0xF}"
        return (f"{ev}: Scene{(v >> 16) & 0xF} entry=0x{v & 0xFFFF:04x} "
                f"{scene_mask_text(v & 0xFFFF)} ({how})")
    if flags == 0x40:
        return f"{ev}: {'return' if v & 1 else 'borrow'} waited={(v >> 8) & 0xFFFF} ticks"
    if flags == 0x41:
        return f"{ev}: refused op={v & 0xFF} current op={(v >> 8) & 0xFF}"
    if flags == 0x42:
        what = ["requested", "written", "error", "gave up"][v & 3]
        extra = (f" reserved=0x{(v >> 16) & 0xFF:02x}"
                 if (v >> 16) & 0xFF else "")
        return (f"{ev}: {what} copied rows={(v >> 8) & 0xFF}{extra} "
                f"refusals={(v >> 24) & 0xFF}")
    if flags == 0x50:
        return (f"{ev}: {'end' if v & 1 else 'begin'} facade busy={(v >> 1) & 1} "
                f"current op={(v >> 8) & 0xFF}")
    return f"{ev}: raw value"


# Tick of the previous 'w' record, for the per-owner duration (S090 P5).
FS_OWNER_LAST_TICK = {}


def trace_record_text(index: int, stage: int, flags: int, tick: int,
                      value: int) -> str:
    """Decode one eight-byte AutoSave trace record into one text line."""
    ch = chr(stage) if 32 <= stage < 127 else f"0x{stage:02x}"
    enum_name = STAGE_ENUM.get(ch, f"unknown stage 0x{stage:02x}")
    producer = STAGE_PRODUCER.get(ch, "unknown producer")
    head = (f"#{index:06d} tick={tick:5d} stage={ch} "
            f"flags=0x{flags:02x} value=0x{value:08x}")
    detail = ""

    if ch == "D":
        detail = (f"{enum_name} via {producer}: "
                  f"payload offset {value} = {payload_region_text(value)}")
    elif ch == "I":
        scene = value & 0xF
        slot = (value >> 4) & 0x7
        expected = (value >> 8) & 0xFF
        published = (value >> 16) & 0xFF
        base = bool(flags & 0x01)
        tracking = bool(flags & 0x02)
        allpub = bool(flags & 0x04)
        detail = (
            f"{enum_name} via {producer}: Scene{scene} slot{slot} "
            f"expected={expected} published={published}; flags: "
            f"BASE_VALID={int(base)} TRACKING_ENABLED={int(tracking)} "
            f"ALL_PUBLISHED={int(allpub)}")
    elif ch == "J":
        scene = value & 0xF
        slot = (value >> 4) & 0x7
        typ = (value >> 8) & 0xFF
        requested = bool(flags & 0x01)
        called = bool(flags & 0x02)
        detail = (f"{enum_name} via {producer}: Scene{scene} slot{slot} "
                  f"type={instrument_type_text(typ)}; flags: "
                  f"REQUESTED={int(requested)} CALLED={int(called)}")
    elif ch == "N":
        scene = value & 0xF
        slot = (value >> 4) & 0x7
        typ = (value >> 8) & 0xFF
        phase = flags & 0x7F
        failed = bool(flags & 0x80)
        phase_name = ENTRY_PHASES.get(phase, f"phase {phase}")
        detail = (f"{enum_name} via {producer}: Scene{scene} slot{slot} "
                  f"type={instrument_type_text(typ)}; phase={phase} "
                  f"({phase_name}), FAILED={int(failed)}")
    elif ch == "L":
        kind = value & 0x3
        scene = (value >> 2) & 0xF
        tracking = bool(flags & 0x01)
        if kind == 0:
            kind_name = "Kit (nested autosave_markKitDirty)"
        elif kind == 1:
            kind_name = "Scene (outer autosave_markSceneWithoutPatternDirty)"
        else:
            kind_name = f"unknown kind {kind}"
        detail = (f"{enum_name} via {producer}: {kind_name}, Scene{scene}; "
                  f"TRACKING_ENABLED={int(tracking)}")
    elif ch == "R":
        done = bool(flags & 0x01)
        detail = (f"{enum_name} via {producer}: filesystem status "
                  f"{'DONE' if done else 'not DONE'}; destination Scene mask "
                  f"0x{value:04x} {scene_mask_text(value)}")
    elif ch == "S":
        detail = (f"{enum_name} via {producer}: writer armed once; "
                  f"five-second debounce deadline tick={value}")
    elif ch == "A":
        detail = (f"{enum_name} via {producer}: parameter drain admitted; "
                  f"the transform now owns the facade")
    elif ch == "V":
        # AUTOSAVE_TRACE_VALIDATED_* (AutosaveTrace.h): bit 0 winner exists,
        # bit 1 winner A/B, bit 2 winner Bank identity mismatch, bit 3
        # continuation cache (validation skipped), bits 4..5 candidate A/B
        # rejected as overlong - a publication torn by power loss; the next
        # drain republishes into it (S074). Records written before S074 never
        # set bits 4..5.
        has_winner = bool(flags & 0x01)
        winner = "A (.hcprms1)" if (flags & 0x02) == 0 else "B (.hcprms2)"
        detail = (f"{enum_name} via {producer}: "
                  f"winner_exists={int(has_winner)}, "
                  f"winner={winner if has_winner else 'none'}, "
                  f"winner generation={value}, "
                  f"bank_mismatch={int(bool(flags & 0x04))}, "
                  f"cached={int(bool(flags & 0x08))}")
        torn = [name for bit, name in ((0x10, "A (.hcprms1)"),
                                       (0x20, "B (.hcprms2)"))
                if flags & bit]
        if torn:
            detail += ("; overlong candidate rejected: " + ", ".join(torn) +
                       " (publication torn by power loss; AsyncFATFS left the "
                       "cluster-rounded size; the next drain republishes "
                       "into it)")
    elif ch == "M":
        dirty = bool(flags)
        detail = (f"{enum_name} via {producer}: post-merge canonical mask "
                  f"dirty={int(dirty)}; on-file mask bytes accepted={value}")
    elif ch == "C":
        detail = (f"{enum_name} via {producer}: "
                  f"budget_exhausted={int(bool(flags))}, "
                  f"patch_count={value}")
    elif ch == "Z":
        maintained = value & 0xFFFF
        scanned = (value >> 16) & 0xFFFF
        detail = (f"{enum_name} via {producer}: maintained_count="
                  f"{maintained}, full_scan_count={scanned}, "
                  f"maintained_high_byte=0x{flags:02x}")
    # H packs work class/charged milliseconds in flags and denied/max-slice
    # accounting in value32, matching AutosaveTrace.h's stage definition.
    elif ch == "H":
        work_class = flags & 0x03
        charged_ms = (flags >> 2) & 0x3F
        denied = value & 0xFFFF
        max_slice = (value >> 16) & 0xFFFF
        class_names = {0: "repair", 1: "scalar", 2: "pattern"}
        class_name = class_names.get(work_class,
                                     f"unknown({work_class})")
        detail = (f"{enum_name} via {producer}: class={class_name}, "
                  f"charged_ms={charged_ms}, denied_count={denied}, "
                  f"max_slice_us={max_slice}")
    elif ch == "P":
        target = "A (.hcprms1)" if flags == 0 else "B (.hcprms2)"
        detail = (f"{enum_name} via {producer}: newly active target "
                  f"{target}, new generation={value}")
    elif ch == "T":
        done = bool(flags & 0x01)
        detail = (f"{enum_name} via {producer}: terminal facade status "
                  f"{'DONE' if done else 'ERROR/other'}; value unused")
    elif ch == "W":
        detail = (f"{enum_name} via {producer}: armed writer held by the "
                  f"intentional Load/Save page guard; canonical mask "
                  f"dirty={int(bool(flags & 0x01))}; debounce deadline "
                  f"tick={value}")
    elif ch == "F":
        if flags & 0x01:
            detail = (f"{enum_name} via {producer}: command-active gate "
                      f"held pending trace records; pending count={value}")
        elif flags & 0x02:
            detail = (f"{enum_name} via {producer}: a started trace append "
                      f"reached ERROR; the ring retains the records for retry")
        else:
            detail = f"{enum_name} via {producer}: flags=0x{flags:02x}"
    elif ch == "G":
        detail = (f"{enum_name} via {producer}: ring dropped-count "
                  f"publication; dropped={value}")
    elif ch == "B":
        drain = bool(flags & 0x01)
        resident = (value >> 16) & 0xFFFF
        low = value & 0xFFFF
        if drain:
            detail = (f"{enum_name} via {producer}: drain capture; "
                      f"resident present mask 0x{resident:04x} "
                      f"{scene_mask_text(resident)}, payload offset {low}")
        else:
            detail = (f"{enum_name} via {producer}: Bank Load commit; "
                      f"resident present mask 0x{resident:04x} "
                      f"{scene_mask_text(resident)}, effective load mask "
                      f"0x{low:04x} {scene_mask_text(low)}")
    elif ch == "X":
        # AUTOSAVE_TRACE_PHASE_STALL_* (AutosaveTrace.h): flags bits 0..3 are
        # the observer site and bit 4 marks a stall inside native recursive
        # delete (Session 057 layout; this decoder read the pre-057 3-bit
        # layout until S074). value32: phase bits 0..7, slot bits 8..17,
        # site-specific extra bits 18..31.
        site = flags & 0x0F
        in_native_delete = bool(flags & 0x10)
        site_name = PHASE_STALL_SITES.get(site, f"unknown site {site}")
        phase = value & 0xFF
        slot = (value >> 8) & 0x3FF
        extra = (value >> 18) & 0x3FFF
        detail = (f"{enum_name} via {producer}: site={site_name}, "
                  f"phase={phase}, slot={slot}; "
                  f"IN_NATIVE_DELETE={int(in_native_delete)}")
        if site in (11, 12):
            detail = (f"{enum_name} via {producer}: site={site_name}; "
                      + decode_hcnames_stall(flags, value))
        elif site == 0 and in_native_delete:
            detail += f", afatfs_getDeleteTreePhase() subphase={extra & 0xFF}"
        elif site == 2:
            detail += f", stream_offset~={extra * 16} bytes"
        detail += ". " + PHASE_STALL_BEHAVIOUR.get(
            site, "behaviour unknown for this site") + "."
    elif ch == "O":
        elem_type = SAVE_LIFECYCLE_TYPES.get(flags & 0x03,
                                             f"unknown type {flags & 0x03}")
        checkpoint_id = (flags >> 2) & 0x07
        checkpoint = SAVE_LIFECYCLE_CHECKPOINTS.get(
            checkpoint_id, f"unknown checkpoint {checkpoint_id}")
        failed = bool(flags & 0x80)
        slot = value & 0x3FF
        high_word = (value >> 16) & 0xFFFF
        detail = (f"{enum_name} via {producer}: type={elem_type}, "
                  f"checkpoint={checkpoint}, slot={slot}, "
                  f"FAILED={int(failed)}")
        if checkpoint == "DELETE_RESULT" and failed:
            reason_id = (value >> 16) & 0xF
            detail_id = (value >> 20) & 0xF
            site_id = (value >> 24) & 0xFF
            reason_name = DELETE_SLOT_REASONS.get(
                reason_id, f"unknown reason {reason_id}")
            detail += f"; reason={reason_name}"
            if reason_id == 7:
                detail += (f", native afatfsResultCode_t="
                           f"{AFATFS_RESULT_CODES.get(detail_id, detail_id)}"
                           f", asyncfatfs failure site="
                           f"{ASYNCFATFS_DELETE_TREE_FAILURE_SITES.get(site_id, site_id)}")
        elif elem_type == "Instrument" and checkpoint == "CREATE_RESULT":
            detail += (f"; bits16-31=0x{high_word:04x} is the running "
                       f"(unfinished) CRC32C content fingerprint, top 16 "
                       f"bits")
        elif elem_type == "Kit" and checkpoint == "REQUEST" and high_word:
            detail += (f"; bits16-31=0x{high_word:04x} may be "
                       f"menu_requestKitEntryNames()'s local branch tag "
                       f"(1/2/3xxx) rather than the normal lifecycle field "
                       f"-- only true for Kit REQUEST records emitted from "
                       f"menu.c, ambiguous from the record alone")
        elif high_word:
            detail += f"; bits16-31=0x{high_word:04x}"
    elif ch == "E":
        op_id = value & 0xFF
        phase = (value >> 8) & 0xFF
        slot = (value >> 16) & 0x3FF
        op_name = (FS_INTERNAL_OPS[op_id] if op_id < len(FS_INTERNAL_OPS)
                   else f"unknown op {op_id}")
        from_rebuild = bool(flags & 0x02)
        has_delete_reason = bool(flags & 0x01)
        detail = (f"{enum_name} via {producer}: current_op={op_name}, "
                  f"op_phase={phase}, op_slot={slot}"
                  f"{' [from index-rebuild completion]' if from_rebuild else ''}")
        if has_delete_reason:
            detail += ("; see the most recent O/DELETE_RESULT record for "
                       "the specific delete-slot reason")
    elif ch == "Y":
        slot = value & 0x3FF
        sfn_match = bool(value & (1 << 14))
        cluster_match = bool(value & (1 << 15))
        target_cluster = (value >> 16) & 0xFFFF
        seen_count = flags
        detail = (f"{enum_name} via {producer}: slot={slot}, "
                  f"re-scan target cluster (low 16 bits)={target_cluster}, "
                  f"candidates examined before giving up={seen_count}")
        if seen_count == 0:
            detail += " (parent looked completely empty)"
        elif not sfn_match and not cluster_match:
            detail += (", last directory candidate: no SFN-pointer match, "
                       "no cluster match (or no directory-kind candidate "
                       "was seen at all despite other objects present)")
        elif sfn_match and not cluster_match:
            detail += (", last directory candidate: SFN pointer matched "
                       "but cluster did NOT -- same directory-entry slot "
                       "now reports a different firstCluster")
        elif cluster_match and not sfn_match:
            detail += (", last directory candidate: cluster matched but "
                       "SFN pointer did NOT -- the target cluster reappeared "
                       "under a different directory-entry pointer")
        else:
            detail += (", last directory candidate matched on BOTH SFN "
                       "pointer and cluster (unexpected at EXHAUSTED -- a "
                       "full match should have retired immediately)")
    elif ch == "Q":
        scene = value & 0xF
        row = (value >> 8) & 0xFF
        source = (value >> 16) & 0xFFFF
        case1_mismatch = bool(flags & 0x01)
        case3 = bool(flags & 0x02)
        case2 = bool(flags & 0x04)
        summary = bool(flags & 0x80)
        if flags == 0x08:
            reasons = {1: "unresolvable source", 2: "folder not entered",
                       3: "sceneset.scg not opened",
                       4: "sceneset.scg parse/finalize",
                       5: "kitset.kcg parse/finalize",
                       6: "Instrument member file", 7: "Scene storage missing",
                       9: "other loader"}
            raw = value & 0xFFFF
            reason = (value >> 16) & 0xFF
            sub = (value >> 24) & 0xFF
            detail = (f"{enum_name} via filesystem_bootReaderEvaluateScene(): "
                      f"case3 detail, raw source word=0x{raw:04x} "
                      f"(value=0x{raw & 0x1FFF:04x}, R={(raw >> 13) & 1}, "
                      f"dirty={(raw >> 15) & 1}), reason={reason} "
                      f"({reasons.get(reason, 'unknown')}), sub={sub}")
        elif summary:
            detail = (f"{enum_name} via {producer}: reader summary, "
                      f"case2_scene_mask=0x{value & 0xFFFF:04x}, "
                      f"case3_scene_mask=0x{(value >> 16) & 0xFFFF:04x}")
        else:
            kind = ("case1 source mismatch" if case1_mismatch else
                    "case3 scene invalidated" if case3 else
                    "case2 reload completed" if case2 else "reader event")
            detail = (f"{enum_name} via {producer}: {kind}, Scene{scene}, "
                      f"hcnames row {row}, source=0x{source:04x}")
    elif ch == "c":
        detail = f"{enum_name} via {producer}: {cc_record_text(flags, value)}"
    elif ch == "b":
        present = value & 0xFFFF
        content = (value >> 16) & 0xFFFF
        detail = (f"{enum_name} via {producer}: "
                  f"present=0x{present:04x} ({bin(present).count('1')} children) "
                  f"content=0x{content:04x} ({bin(content).count('1')} with triggers), "
                  f"elapsed~{flags * 64} ms" + (" (saturated)" if flags == 255 else ""))
    elif ch == "h":
        if flags == 0x01:
            detail = (f"{enum_name}: REFRESHED_RESET count={value & 0xFF} "
                      f"first_row={(value >> 8) & 0xFF} op={(value >> 16) & 0xFF} "
                      f"phase={(value >> 24) & 0xFF}")
        elif flags == 0x02:
            detail = (f"{enum_name}: WRITE_UNKNOWN_REFRESHED row={value & 0xFFFF} "
                      f"op={(value >> 16) & 0xFF} phase={(value >> 24) & 0xFF}")
        elif flags == 0x03:
            src = (value >> 16) & 0x1FFF
            detail = (f"{enum_name}: KIT_SOURCE_STAGED row={value & 0xFFFF} "
                      f"(Scene{(value & 0xFFFF) - 17}) source=0x{src:04x}")
        elif flags == 0x04:
            detail = (f"{enum_name}: REFRESH_ON_UNKNOWN row={value & 0xFFFF} "
                      f"op={(value >> 16) & 0xFF} phase={(value >> 24) & 0xFF}")
        elif flags == 0x05:
            detail = (f"{enum_name}: KIT_LOAD_CONTEXT what={value & 0xFF} "
                      f"page={(value >> 8) & 0xFF} "
                      f"request_mask=0x{(value >> 16) & 0xFFFF:04x}")
        elif flags == 0x06:
            detail = (f"{enum_name}: POT_DROPPED knob={value & 0xFF} "
                      f"what={(value >> 8) & 0xFF} page={(value >> 16) & 0xFF} "
                      f"storageBusy={(value >> 24) & 0xFF}")
        else:
            detail = f"{enum_name}: unknown event 0x{flags:02x}"
    elif ch == "m":
        if flags == 0x01:
            after = (value >> 16) & 0xFF
            detail = (f"{enum_name}: WRITE midilrn.cfg rows={value & 0xFF} "
                      f"{'FAILED' if (value >> 8) & 0xFF else 'ok'} "
                      f"pending={after & 1} retried={(after >> 1) & 1}")
        elif flags == 0x02:
            outcomes = {1: "promoted", 2: "discarded (invalid)",
                        3: "promote remove failed (tmp kept)",
                        4: "promote rename failed (tmp kept)"}
            outcome = value & 0xFF
            detail = (f"{enum_name}: RECOVERY midilrn.tmp "
                      f"{outcomes.get(outcome, f'outcome {outcome}')}, "
                      f"lines={(value >> 8) & 0xFF} N={(value >> 16) & 0xFF} "
                      f"terminator_seen={(value >> 24) & 0xFF}")
        elif flags == 0x03:
            results = {0: "ok", 1: "bad format/version (emptied)",
                       2: "read error (partial)"}
            result = (value >> 16) & 0xFF
            detail = (f"{enum_name}: LOAD midilrn.cfg rows={value & 0xFF} "
                      f"present={(value >> 8) & 0xFF} "
                      f"result={results.get(result, result)} "
                      f"lines={(value >> 24) & 0xFF}")
        else:
            detail = f"{enum_name}: unknown event 0x{flags:02x}"
    elif ch == "p":
        # S094 P2 cycle probe; layout in AutosaveTrace.h ('p'). One window
        # is 2048 blocks; 216 MHz / (44108.07 / 32) = 156,705 cycles a block.
        budget = 216e6 / (44108.07291666667 / 32.0)
        if (flags & 7) < 6:
            # S096 P1: the Colloid (5) and the Tetrakt (6) are named too
            # (the probe's type field is InstrumentManager.h's enum);
            # S099 P1: the Advanced Colloid (7) and Advanced Alkaline (8)
            # S103 P1: the Katran (9)
            types = {0: "drm", 1: "snr", 2: "cym", 3: "hat", 4: "alk", 5: "col", 6: "tkt",
                     7: "clx", 8: "alx", 9: "kat"}
            typ = flags >> 3
            blk = (value >> 16) & 0xFFFF
            ren = value & 0xFFFF
            sat = " (saturated)" if 0xFFFF in (blk, ren) else ""
            detail = (f"{enum_name} via {producer}: slot{flags & 7} "
                      f"{types.get(typ, f'type {typ}')}: block-rate {blk} + "
                      f"render {ren} = {blk + ren} cycles/block "
                      f"({100.0 * (blk + ren) / budget:.1f}% CPU, "
                      f"{(blk + ren) / 32.0:.1f} cycles/sample){sat}")
        elif flags in (6, 7):
            what = "average" if flags == 6 else "maximum"
            detail = (f"{enum_name} via {producer}: whole mixer block "
                      f"{what} {value} cycles ({100.0 * value / budget:.1f}% "
                      f"CPU)")
        else:
            sections = {1: "control (itp/modNode/velocity/LFO dispatch)",
                        2: "effects_service", 3: "set-up (routing, clears)",
                        4: "SRR decimators", 5: "output/FX-send adds",
                        6: "Effect (bus, process, return)",
                        7: "bus compressor"}
            n = flags >> 3
            if n == 8:
                cached = ("NOT D-cached (S=1)" if value & (1 << 18)
                          else "D-cached (S=0)")
                detail = (f"{enum_name} via {producer}: MPU region 0 RASR "
                          f"0x{value:08x}: SRAM {cached}")
            elif 9 <= n <= 14:
                # S101 (S1): one slot's largest single block in the window
                blk = (value >> 16) & 0xFFFF
                ren = value & 0xFFFF
                detail = (f"{enum_name} via {producer}: slot{n - 9} MAX "
                          f"block-rate {blk} / render {ren} cycles "
                          f"(largest single blocks; sum {blk + ren}, "
                          f"{100.0 * (blk + ren) / budget:.1f}% CPU)")
            elif 16 <= n <= 22:
                name = sections.get(n - 15, f"section {n - 15}")
                detail = (f"{enum_name} via {producer}: mixer {name} MAX "
                          f"block {value} cycles ({100.0 * value / budget:.1f}% "
                          f"CPU)")
            elif n in (24, 25):
                what = "average" if n == 24 else "maximum"
                detail = (f"{enum_name} via {producer}: outside the mixer "
                          f"(voiceControl_processPending + seq_rampService) "
                          f"{what} {value} cycles/block "
                          f"({100.0 * value / budget:.1f}% CPU)")
            elif n == 29:
                # S108 P0: the TIM3 sequencer interrupt's longest single
                # execution in the window (DWT cycles, entry to exit, any
                # preemption included), sequencerTimer.c. TIM3 fires at
                # 4 kHz: 54,000 cycles between interrupts.
                detail = (f"{enum_name} via {producer}: TIM3 interrupt "
                          f"maximum {value} cycles ({value / 216.0:.1f} us, "
                          f"{100.0 * value / 54000.0:.1f}% of its 250 us "
                          f"period)")
            elif n in (26, 27, 28):
                # S106 P8 (SD-6): generator build probe, GeneratorEngine.c
                if n == 28:
                    detail = (f"{enum_name} via {producer}: generator builds "
                              f"in the window {value}")
                else:
                    what = ("largest single build" if n == 26
                            else "largest switch-time build")
                    detail = (f"{enum_name} via {producer}: generator {what} "
                              f"{value} cycles ({value / 216.0:.1f} us)")
            else:
                name = sections.get(flags >> 3, f"section {flags >> 3}")
                detail = (f"{enum_name} via {producer}: mixer {name} average "
                          f"{value} cycles ({100.0 * value / budget:.1f}% "
                          f"CPU)")
    elif ch == "w":
        # S090 P5 F5 facade owner transition; layout in AutosaveTrace.h ('w').
        statuses = {0: "IDLE", 1: "BUSY", 2: "DONE", 3: "ERROR"}
        new_owner = _nth(FS_INTERNAL_OPS, flags) if flags else "idle"
        prev = value & 0xFF
        prev_owner = _nth(FS_INTERNAL_OPS, prev) if prev else "idle"
        last = FS_OWNER_LAST_TICK.get("tick")
        since = f"{(tick - last) & 0xFFFF} ms" if last is not None else "n/a"
        FS_OWNER_LAST_TICK["tick"] = tick
        detail = (f"{enum_name} via {producer}: {prev_owner} (last phase "
                  f"{(value >> 16) & 0xFF}) -> {new_owner}; status="
                  f"{statuses.get((value >> 8) & 0xFF, (value >> 8) & 0xFF)}; "
                  f"previous owner held the facade {since} "
                  f"(time since the previous 'w' record)")
    elif ch == "f":
        # S097 P3 filesystem pass probe; layout in AutosaveTrace.h ('f').
        low = value & 0xFFFF
        op = (value >> 16) & 0xFF
        phase = (value >> 24) & 0xFF
        op_name = _nth(FS_INTERNAL_OPS, op) if op else "idle"
        sat = "+" if low == 0xFFFF else ""
        if flags == 0:
            detail = (f"{enum_name} via {producer}: SLOW filesystem_tick() "
                      f"{low}{sat} us in {op_name} phase {phase}")
        elif flags == 1:
            detail = (f"{enum_name} via {producer}: {op_name} ended; longest "
                      f"filesystem_tick() {low}{sat} us in phase {phase}")
        elif flags == 2:
            detail = (f"{enum_name} via {producer}: UNDERRUN +{low}{sat} "
                      f"(audioCodec_underrunCount) seen in {op_name} phase "
                      f"{phase}")
        elif flags == 3:
            detail = (f"{enum_name} via {producer}: longest main-loop pass "
                      f"this second {low}{sat} us (gap between filesystem_tick() "
                      f"calls), at {op_name} phase {phase}")
        else:
            detail = f"{enum_name} via {producer}: flags {flags} value 0x{value:08x}"
    elif ch == "k":
        # S097 P3 Load/Save OK click outcome; layout in AutosaveTrace.h ('k').
        outcomes = {0: "ACCEPTED (command started)",
                    1: "DROPPED: a command was still running",
                    2: "DROPPED: Load name still blank",
                    3: "DROPPED: Bank copy held",
                    4: "REFUSED: Preset/filesystem request returned 0",
                    5: "edit-mode toggle (type/number row)",
                    6: "HELD: storage busy, OK held for replay",
                    7: "RETRY: held OK replayed (outcome follows)"}
        statuses = {0: "IDLE", 1: "BUSY", 2: "DONE", 3: "ERROR"}
        page = value & 0xFF
        what = (value >> 8) & 0xFF
        state = (value >> 16) & 0xFF
        fs = (value >> 24) & 0xFF
        detail = (f"{enum_name} via {producer}: "
                  f"{outcomes.get(flags, f'outcome {flags}')}; page={page} "
                  f"what={what} state={state} filesystem="
                  f"{statuses.get(fs, fs)}")
    elif ch == "x":
        # S098 P1 Scene switch decision; layout in AutosaveTrace.h ('x').
        keep = flags & 0x7F
        target = value & 0xFF
        prev = (value >> 8) & 0xFF
        us = (value >> 16) & 0xFFFF
        kept = ",".join(str(t + 1) for t in range(7) if keep & (1 << t))
        prev_name = "17" if prev == 16 else str(prev + 1)
        detail = (f"{enum_name} via {producer}: Scene {prev_name} -> "
                  f"{target + 1}; tracks kept: {kept or 'none'}; Effect "
                  f"{'kept' if flags & 0x80 else 'changed'}; compare "
                  f"{us}{'+' if us == 0xFFFF else ''} us")
    elif ch == "d":
        # S090 P3 boot directory tail trim; layout in AutosaveTrace.h ('d').
        dirs = {0: "SD root", 1: "/Scene", 2: "/Kit", 3: "/Bank",
                4: "/Pattern", 5: "/Instrument", 6: "/Instrument subdirectory"}
        dir_name = dirs.get(flags & 0x0F, f"dir {flags & 0x0F}")
        if flags & 0x20:
            detail = (f"{enum_name} via {producer}: {dir_name} check FAILED "
                      f"(live entries seen={value & 0xFFFF})")
        else:
            detail = (f"{enum_name} via {producer}: {dir_name} repaired: end "
                      f"marker written after {value & 0xFFFF} live entries, "
                      f"{(value >> 16) & 0xFFFF} trailing deleted entries cut")
    elif ch == "s":
        # S090 P2 settle stage; layout in AutosaveTrace.h ('s').
        classes = [(0x01, "scalar"), (0x02, "setup"), (0x04, "pattern"),
                   (0x08, "nonsemantic"), (0x10, "repair"),
                   (0x20, "settings")]

        def class_names(mask: int) -> str:
            names = [name for bit, name in classes if mask & bit]
            return ",".join(names) if names else "none"

        event = flags & 0x0F
        if event == 0x01:
            detail = (f"{enum_name}: START pending="
                      f"{class_names(value & 0xFF)}")
        elif event == 0x03:
            op = (value >> 8) & 0xFF
            op_name = (FS_INTERNAL_OPS[op] if op < len(FS_INTERNAL_OPS)
                       else f"op {op}")
            detail = (f"{enum_name}: FAIL class={class_names(value & 0xFF)} "
                      f"op={op_name} at {(value >> 16) & 0xFFFF} ms")
        elif event == 0x02:
            end_bits = [(0x10, "FAILED"), (0x20, "STALL"), (0x40, "CAP"),
                        (0x80, "BUSY")]
            outcome = [name for bit, name in end_bits if flags & bit]
            detail = (f"{enum_name}: END after {value & 0xFFFFFF} ms, "
                      f"still pending={class_names((value >> 24) & 0xFF)}"
                      f"{' (boot hold set)' if (value >> 24) & 0x0F else ''}, "
                      f"outcome={','.join(outcome) if outcome else 'ok'}")
        else:
            detail = f"{enum_name}: unknown event 0x{flags:02x}"
    else:
        detail = f"{enum_name}: no decoder for this stage"

    return f"{head} | {detail}"


def decode_trace(data: bytes) -> list[str]:
    lines = [f"AutoSave trace stream: {len(data)} bytes, "
             f"{len(data) // RECORD_BYTES} records of "
             f"{RECORD_BYTES} bytes each"]
    count = Counter()
    for index in range(0, len(data) - len(data) % RECORD_BYTES,
                       RECORD_BYTES):
        rec = data[index:index + RECORD_BYTES]
        stage = rec[0]
        flags = rec[1]
        tick = u16(rec[2:4])
        value = u32(rec[4:8])
        key = chr(stage) if 32 <= stage < 127 else f"0x{stage:02x}"
        count[key] += 1
        lines.append(trace_record_text(index // RECORD_BYTES, stage, flags,
                                       tick, value))
    if len(data) % RECORD_BYTES:
        lines.append(f"trailing {len(data) % RECORD_BYTES} bytes: "
                     f"{data[-(len(data) % RECORD_BYTES):].hex(' ')}")
    lines.append("stage totals: " + ", ".join(
        f"{key}={value}" for key, value in sorted(count.items())))
    return lines


def decode_capsule(capsule: bytes) -> list[str]:
    """Decode HCPRMS schemas 1/2; E7 is retry_count/wait_ms respectively."""
    if len(capsule) != CAPSULE_BYTES:
        raise ValueError("capsule must be exactly 64 bytes")
    rows = [capsule[offset:offset + 8] for offset in range(0, 64, 8)]
    expected = list(range(0xE0, 0xE8))
    schema = rows[0][1]
    if [row[0] for row in rows] != expected or schema not in (1, 2):
        return ["unknown HCPRMS capsule schema; raw:", capsule.hex(" ")]

    context, progress, chunk, cursor, allocation, owner, cache, transport = rows
    wait_name = "retry_count" if schema == 1 else "wait_ms"
    flags = context[7]
    allocation_flags = allocation[7]
    cluster_bytes = allocation[5] * 512
    if context[2] == 0:
        target = "A (.hcprms1)"
    elif context[2] == 1:
        target = "B (.hcprms2)"
    else:
        target = "unknown"
    return [
        f"HCPRMS capsule schema: {schema}",
        f"E0 context: target={target}, ensure_phase={context[3]}, "
        f"facade_status={context[4]}, file_operation={context[5]}, "
        f"append_phase={context[6]}, active={bool(flags & 0x80)}, "
        f"frozen={bool(flags & 1)}",
        f"E1 progress: bytes_done={u32(progress[1:5])}, "
        f"chunk_len={u16(progress[5:7])}, "
        f"zero_write_streak={progress[7]}",
        f"E2 last fwrite: written={u16(chunk[1:3])}, "
        f"chunk_offset={u16(chunk[3:5])}, requested={u16(chunk[5:7])}, "
        f"generation={chunk[7]}",
        f"E3 file: cursor={u32(cursor[1:5])}, "
        f"logical_size={u24(cursor[5:8])}",
        f"E4 allocator: search_cluster={u32(allocation[1:5])}, "
        f"sectors_per_cluster={allocation[5]}, cluster_bytes={cluster_bytes}, "
        f"wrapped={allocation[6]}, full={bool(allocation_flags & 1)}, "
        f"file_available={bool(allocation_flags & 2)}, "
        f"bytes_done_at_cluster_boundary={bool(allocation_flags & 4)}",
        f"E5 owner: previous_cluster={u32(owner[1:5])}, "
        f"cursor_cluster={u24(owner[5:8])}",
        f"E6 cache: dirty={cache[1]}, locked={cache[2]}, reading={cache[3]}, "
        f"writing={cache[4]}, flush={cache[5]}, "
        f"active_index={'none' if cache[6] == 0xFF else cache[6]}, "
        f"full={cache[7]}",
        f"E7 SD transport: state={transport[1]}, operation={transport[2]}, "
        f"offset={u16(transport[3:5])}, {wait_name}={u16(transport[5:7])}, "
        f"callback_pending={transport[7]}",
    ]


def decode_bootlog(data: bytes) -> list[str]:
    lines = [f"boot log: {len(data)} bytes"]
    if len(data) < RECORD_BYTES:
        lines.append(f"payload too short to hold a token: {data.hex(' ')}")
        return lines
    token = data[:RECORD_BYTES].decode("ascii", errors="replace")
    if token == "ASENSURE" and len(data) == RECORD_BYTES + CAPSULE_BYTES:
        lines.append("boot token: ASENSURE - frozen AutoSave-ensure timeout; "
                     "the 64-byte capsule follows")
        lines.extend(decode_capsule(data[RECORD_BYTES:]))
        return lines
    if token in BOOT_CODES:
        function, description = BOOT_CODES[token]
        lines.append(f"boot token: {token!r} - {function}: {description}")
    else:
        lines.append(f"boot token: {token!r} (unknown code)")
    if len(data) != RECORD_BYTES:
        lines.append(f"unexpected suffix ({len(data) - RECORD_BYTES} bytes): "
                     f"{data[RECORD_BYTES:].hex(' ')}")
    return lines


def sniff_format(name: str, data: bytes) -> str:
    """Choose a decoder for one trace file; filename takes priority."""
    lower = name.lower()
    if lower == "bootlog.bin":
        return "boot"
    if lower == "asavetrc.bin":
        return "trace"
    if len(data) in (RECORD_BYTES, RECORD_BYTES + CAPSULE_BYTES):
        token = data[:RECORD_BYTES].decode("ascii", errors="replace")
        if all(32 <= ord(ch) < 127 for ch in token):
            return "boot"
    if data and len(data) % RECORD_BYTES == 0:
        return "trace"
    return "boot"


def render(name: str, data: bytes) -> str:
    fmt = sniff_format(name, data)
    if fmt == "boot":
        lines = decode_bootlog(data)
    else:
        lines = decode_trace(data)
    header = [
        "LXR-02 development log decode",
        f"source file: {name}",
        f"decoder kind: {'bootlog.bin' if fmt == 'boot' else 'asavetrc.bin'}",
        "",
    ]
    return "\n".join(header + lines) + "\n"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "path", nargs="?", type=Path,
        help="decode this single trace file to stdout (no files are written)")
    parser.add_argument(
        "--sdcard", type=Path,
        default=Path(__file__).resolve().parent.parent / "SD_CARD",
        help="SD card directory to scan when no path is given "
             "(default: the repository-root SD_CARD)")
    args = parser.parse_args()

    if args.path:
        data = args.path.read_bytes()
        print(render(args.path.name, data), end="")
        return

    traces = sorted(args.sdcard.glob("*.bin"))
    if not traces:
        raise SystemExit(f"no *.bin trace files found in {args.sdcard}")
    logs_dir = args.sdcard / "logs"
    logs_dir.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime("%S%M%H%d%m%Y")
    for path in traces:
        data = path.read_bytes()
        out_path = logs_dir / f"{stamp}_{path.stem}.txt"
        out_path.write_text(render(path.name, data), encoding="utf-8")
        print(f"decoded {path.name} ({len(data)} bytes) -> {out_path}")


if __name__ == "__main__":
    main()
