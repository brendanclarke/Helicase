# S107 P1 — Implementation schedule: sample install fix, host-metadata filtering, install trace, result hold

**Date:** 2026-12-01 (review R1 the same day). **Branch:** `dev-ph8-generators`.
**Base:** `a5cef9ee` code; HEAD is `eef542ba`, which adds only the two S107 documents, so
every line number below still holds. **Plan:** `S107_P1_SAMPLE_FS_FIX.md` (R4); "P1 §n" and
"P1 Dn" below refer to that plan. **Status:** implemented 2026-12-01 (see §12).
**Gate:** device test (P1 §8).
**Decisions (user, 2026-12-01):** R1-F accepted, so the S7 flash target is now ≤ 1,000 B
(DEV image). A1–A12 are adopted as recommended.

### Review R1 (2026-12-01, on the machine with the toolchain)

Checked against the tree line by line, then compiled (§10a). Defects found and fixed in
this file:

1. **§3.1 would have deleted the iterator's opening brace.** It said to replace "the four
   signature lines" (2922–2925), but line 2925 is the `{` and the replacement text has
   none. Now: replace the three lines 2922–2924; the `{` stays.
2. **The per-item sync didn't make the log durable.** AsyncFATFS keeps an open file's
   partly written sector locked in the cache (`writeLockedCacheIndex`,
   `afatfs_fileLockCursorSectorForWrite()`), and `afatfs_flush()` skips locked sectors
   (`asyncfatfs.c:1253`). Each sync would have left the newest records, up to 511 B,
   only in RAM. Now `filesystem_installLogSync()` re-seeks the log to its own cursor
   (`filesystem_blockTell()` + `filesystem_blockSeek()`; `afatfs_fseek(SEEK_SET)`
   releases the lock), then flushes (A10).
3. **"Stop at the first all-zero header" didn't find the end of a cut-short log.** A sector
   that is written from its start is not read and not zero-filled
   (`asyncfatfs.c:2448`, no `AFATFS_CACHE_READ`; `afatfs_cacheSectorInit()` clears no
   memory). An open file's directory entry holds a cluster-rounded size. On the card, the
   bytes after the last record are therefore stale: an old cache slot's contents, or,
   because `"w"` frees the old chain and the allocator can hand it back, the previous
   install's log. That old log can include an `E` record. Now every sync writes a `Y`
   record (sequence number, plus a per-install nonce taken from `timebase_tim2Now()` at
   open). The decoder trusts the log only up to the last `Y` with that nonce and the next
   sequence number (A10).
4. **A leaked file handle would let the log change the install.** The walker needs four
   slots and the log takes the fifth. Handle exhaustion is the leading C3-3 hypothesis,
   so a leaked slot is a live possibility. If one is held, the DEV install would fail its
   deepest open where the release install succeeds, which breaks D15. Now the log is kept
   only when `afatfs_countOpenHandles()` is 0 at open. Otherwise the file is truncated
   and closed at once, so an empty `smpload.bin` records "no trace this time" and an old
   log is never left to be mistaken for this one (A11).
5. **Title:** the file was renamed from `S107_P2_IMPLEMENTATION.md`; the title now matches.
6. **Flash targets: S8 and S7 were both over (measured, §10).** S8 as first drafted cost
   136 B against ≤ 64 B. It now reuses the stale-warning hold: 32 B, 0 B RAM (A12, §7).
   **S7 costs about 936–960 B (LTO varies) against ≤ 512 B, and the trims listed in §1
   cannot close that gap.**
   Dropping the per-file `T` records saves 72 B (measured). Dropping `H` saves
   about 16 B. The bytes are in the four helpers (408 B), the open/close/`H` inlined into
   the install entry (+196 B), the `T` call sites (+180 B), the pick record (+74 B) and
   the dump/sync call sites. Reaching 512 B would mean dropping the raw directory dump or
   the per-file parse reasons, which are the evidence the trace exists for. **R1-F
   (user, 2026-12-01): accepted, S7 target raised to ≤ 1,000 B** (DEV image only;
   headroom 20,308 B with A12, above the 16,384 B warning). Nothing is trimmed.

**RAM approved (user, 2026-12-01):** 3 B SRAM1 `.bss` (up to 4 B with padding) in
`menu.c` for the result hold. Everything else adds 0 new bytes (P1 D16). **R1:** with A12
(§7) the hold reuses the stale-warning variables, and the 3 B are not used.

**Line numbers** are for `a5cef9ee` before any change. Within one file, apply the changes
bottom-up (highest line first), or locate each one by its quoted **anchor** text, which is
authoritative. Every code block below is the text to paste, comment blocks included.
Comment blocks name functions and sessions, never schedule entry IDs.

---

## 0. Decisions applied in this schedule (adopted, user 2026-12-01)

Found in the code deep dive. Each one keeps the plan's intent; none adds RAM.

| # | Plan said | Schedule does | Why |
|---|---|---|---|
| A1 | D1: hide `com.*` / `.com.*` names in reverse-DNS form (≥ 2 more dot parts) | Hide the prefixes `com.apple.` and `.com.apple.` only | The front-panel name editor steps raw characters (`menu.c:18019`, `preset_currentName[ci] + inc`), and saves keep `.` (`fat_lfnCharAllowed()`, `fat_standard.c:93`). A user can therefore save `com.ab` as `com.ab.drm`, which the D1 rule would hide. Stems are at most 8 characters, so no product name can reach the 10-character `com.apple.`. It covers every reverse-DNS name in the plan's evidence (`com.apple.quarantine`, `.com.apple.timemachine.donotpresent`). |
| A2 | `.Trash-*` prefix (D2) | Kept | A front-panel stem such as `.Trash-1` would also be hidden. That is the same class as `._` names, which have been hidden since S060. Recorded in the predicate's comment block. |
| A3 | S7: four log functions | Six small static functions: `…LogWrite`, `…LogRec`, `…LogSync`, `…LogDump`, `…LogOpen`, `…LogClose` | One shared write loop. Open and close have different call points. The flash target (≤ 1,000 B since R1-F) is measured. |
| A4 | Log state 32 B with `best_pos[FS_INSTALL_DEPTH]` | One `best_pos` and one `best_flags` (the pick record is written at the end of the same `filesystem_installPick()` call that chose it) | Only the latest pick is ever needed. With the R1 nonce and sync counter (A10) the state plus buffer is 536 B (bytes 4,096..4,631) in the borrowed name-cache tail. |
| A5 | `D` record `b` = 1 opened / 0 failed | `D` is written only when a folder is entered (`b` = 0) | A failed child open shows in the decoder as a directory `P` record with no `D` after it. This saves two call sites. |
| A6 | `C`/`E` at the call site | Written by `filesystem_installLogClose(ok)` | One call site. |
| A7 | Plan: open the log after `filesystem_blockChdir(NULL)` | No extra `chdir`; the log opens in the current directory | `filesystem_installUserContentBlocking()` already opens `"samples"` relative to the current directory, which is the root whenever the facade is idle (every operation ends with `afatfs_chdir(NULL)`, e.g. `filesystem.c:23557`). Adding a `chdir` only in the DEV build would make DEV and release differ (trace rule §0, D15). |
| A8 | D5: `filesystem_parseWav()` returns a reason | Renamed `filesystem_parseWavReason()`; returns `uint8_t` with **0 = usable** | The sense flips (the old function returned 1 = usable). The rename makes any missed caller a compile error, not a silent inversion. |
| A9 | D5 reason list | I/O is decided by `filesystem_blockFsOk()` at the moment of failure (plus a failed open). A short read, tell or seek while the filesystem is still ready is the file's own fault (truncated, or a chunk size past the end), so it is "not usable". | `filesystem_blockRead()` returns short at end of file as well as on failure (`filesystem.c:24556`). The filesystem state is the one signal that separates the two. |
| A10 (R1) | D14: "flush after each item; the decoder stops at the first all-zero header" | Each sync appends a `Y` record (`a` = sequence from 1, `b` = nonce, `timebase_tim2Now()` at open), writes the buffer, re-seeks the log to its own cursor with `filesystem_blockTell()` + `filesystem_blockSeek()`, then loops `afatfs_flush()`. The decoder trusts records up to the last `Y` with that nonce and the next sequence number. | Without the re-seek the log's partial sector stays locked and is never flushed (Review R1 item 2). Without the nonce the stale bytes after a cut-short log can't be told from records, and they can be the previous install's log, `E` included (item 3). Only `SEEK_SET` is used: `AFATFS_SEEK_CUR` forwards an absolute offset to the relative `afatfs_fseekInternal()` (`asyncfatfs.c:2662`) and has no caller in the tree. |
| A11 (R1) | D14: the log is the fifth of five file slots | The log is kept only when `afatfs_countOpenHandles()` is 0 before its open. Otherwise it is opened (truncated) and closed at once, and the install runs without a log. | A leaked handle (C3-3) would otherwise cost the walker its fourth slot in the DEV build only (Review R1 item 4). The empty file tells the reader that this install has no trace. |
| A12 (R1) | S8: two new variables (3 B) and a second release branch | The modal starts the existing stale-settings hold (`menu_staleWarningActive/Start`); no new variable, no new branch, stale path unchanged | Measured 32 B and 0 B RAM, against 136 B and 3 B for the draft (target ≤ 64 B). Same 2,000 ms, same release (clear `menu_storageBusy`, `menu_repaintAll()`). The variables have no other users. This is P1 D16's 0 B alternative without its rename. |

---

## 1. Order and gates

| Step | Files | Gate after the step |
|---|---|---|
| S1 predicate | `fat_standard.h`, `fat_standard.c` | `make all && make img` |
| S2 + S5 iterator policy | `asyncfatfs.c`, `asyncfatfs.h` | build |
| S4 raw Scene scan | `filesystem.c` | build |
| S6 host test | `tools/dsp_test/Makefile`, `tools/dsp_test/modules/host_metadata.c` (new) | `make -C tools/dsp_test host_metadata` passes, both breaks caught; `make -C tools/dsp_test all`: no failure beyond `voice_control` (14) and `alkaline` AL-OD0 |
| S3 + D5 reasons | `filesystem.c` | build |
| S7 install trace | `filesystem.c` | build; then build once with `DEV_MODE_LOGGING 0` (`config.h:88`) and restore 1 |
| S8 result hold | `menu.c` | build |
| S9 decoder | `tools/smpload_decode.py` (new) | `python tools/smpload_decode.py` prints usage; checked against the first device log |

S6 comes right after S1 so the predicate is proven before anything uses it on the
device. The step order in P1 §5 (S1 → … → S9) still holds for review.

**Flash measurement:** before S1, record `arm-none-eabi-size build/lxr02.elf` and
`link_budget.py`. After each step, record the delta in §10. Targets (P1 §7, R3), with
the R1 compile of the whole schedule beside them (§10):
- S7 ≤ 1,000 B (DEV image; R1-F, was ≤ 512 B): **measured about 936–960 B**;
- S8 ≤ 64 B: **measured 32 B** with A12 (136 B as first drafted);
- D5 reason codes and the S3 restructure: about 170 B together;
- S1–S6: a few hundred bytes (the name table): about 400 B.

If a step is over its target, trim it before going on. For S7 the trims, in order,
are: drop the per-file `T` records (`FS_INSTALL_T_PASS1_SKIP`, `_FRAME_WRITTEN`,
`_FRAME_SKIPPED`, `_BEGIN_REFUSED`; −72 B measured), then `H` (about −16 B). With the
measured 936–960 B neither should be needed; if the implemented S7 is over 1,000 B,
apply them and report it.

---

## 2. S1 — the host-metadata predicate

### 2.1 `Core/Hardware/SD/asyncfatfs/fat_standard.h` — **add** after line 182 (end of file)

Anchor: `void fat_convertFATStyleToFilename(const char *fatFilename, char *filename);`

```c

/*
 * Host-OS metadata names (S107).
 *
 * What: returns 1 when one directory component is a name a host operating
 * system writes onto removable FAT media for its own bookkeeping, 0 for every
 * other name. Matching is ASCII case-insensitive.
 *   Prefixes: "._" (macOS AppleDouble companions), ".Trash-" (Linux desktop
 *             trash), "com.apple." and ".com.apple." (macOS metadata files).
 *   Exact:    ".DS_Store", ".Spotlight-V100", ".fseventsd", ".Trashes",
 *             ".TemporaryItems", ".apdisk", ".VolumeIcon.icns", "__MACOSX",
 *             "System Volume Information", "$RECYCLE.BIN", "Thumbs.db",
 *             "desktop.ini".
 * Why: none of these objects is product content, but product scanners
 * classify by extension or numbered prefix, so a host file such as
 * `._kick.drm` or `._choir_00.wav` can be taken for user content (S060 boot
 * repair failure; S107 wavetable folders dropped by the installer). The list
 * is explicit because product files start with '.' too (`.hcindex`,
 * `.hcnames`, `.hcnamtmp`, `.hcprms1/2`, `.patNNx`, `.hctmp.<ext>`), so hiding
 * every dot-name is not possible.
 * Product names that could collide: product files are numbered folders, an
 * 8-character stem plus a product extension, the fixed dot-files above, or
 * user .wav files. No exact name can equal one of these, and no 8-character
 * stem can reach "com.apple." (10 characters). A stem typed on the front panel
 * that begins "._" or ".Trash-" is hidden like a host file ("._" has been
 * hidden since S060).
 * Inputs: one NUL-terminated display component, never a path; NULL -> 0.
 * Outputs: 1 hide, 0 show. Pure: no state, no I/O.
 * Accessors: afatfs_findNextObject() (through its hide policy) and
 * filesystem_scanScenes_tick() (the raw /Scene scan).
 * Affiliates: afatfs_deleteTreeContinue() deliberately iterates without this
 * filter, so host files inside a deleted product folder are freed with it;
 * tools/dsp_test/modules/host_metadata.c (host laws HM-1..HM-4);
 * tools/smpload_decode.py (mirrors the list to mark hidden entries).
 */
uint8_t fat_isHostMetadataName(const char *name);
```

### 2.2 `Core/Hardware/SD/asyncfatfs/fat_standard.c` — **add** after line 372 (end of file)

Anchor: the closing `}` of `fat_convertFATStyleToFilename()`.

```c

uint8_t fat_isHostMetadataName(const char *name)
{
    /*
     * One table, two match modes (S107; contract in fat_standard.h).
     *
     * What: entries [0, nprefix) match as prefixes, the rest only as whole
     * names. Each entry is compared with tolower() on both sides, so ".ds_store"
     * and "THUMBS.DB" are hidden too. Why one table: a single loop keeps the
     * flash cost to the strings plus a few instructions, and the host test
     * extracts this one function whole. Inputs: name (NULL or NUL-terminated).
     * Output: 1 on the first matching entry, else 0.
     */
    static const char *const hostNames[] = {
        "._", ".Trash-", "com.apple.", ".com.apple.",
        ".DS_Store", ".Spotlight-V100", ".fseventsd", ".Trashes",
        ".TemporaryItems", ".apdisk", ".VolumeIcon.icns", "__MACOSX",
        "System Volume Information", "$RECYCLE.BIN", "Thumbs.db",
        "desktop.ini"
    };
    const uint8_t nprefix = 4u;
    uint8_t i;

    if (!name)
        return 0u;
    for (i = 0u; i < (uint8_t)(sizeof(hostNames) / sizeof(hostNames[0])); i++) {
        const char *want = hostNames[i];
        const char *p = name;

        while (*want != '\0' &&
               tolower((unsigned char)*p) == tolower((unsigned char)*want)) {
            p++;
            want++;
        }
        if (*want == '\0' && (i < nprefix || *p == '\0'))
            return 1u;
    }
    return 0u;
}
```

`<ctype.h>` is already included (`fat_standard.c:1`). `uint8_t` comes through
`fat_standard.h` (`<stdint.h>`).

---

## 3. S2 + S5 — the iterator's hide policy, and delete sees everything

### 3.1 `Core/Hardware/SD/asyncfatfs/asyncfatfs.c` — **modify** lines 2922–2924 (signature)

Anchor: `afatfsOperationStatus_e afatfs_findNextObject(afatfsFilePtr_t directory,`

Replace the three signature lines (up to and including `afatfsObjectInfo_t *object)`)
with the text below. The `{` on line 2925 stays (R1: the first draft replaced it too).

```c
/*
 * Object iterator body with an explicit host-metadata policy (S107).
 *
 * What: the former afatfs_findNextObject() body, unchanged except that the
 * host-name filter at its end runs only when hideHost is nonzero.
 * Why: product scanners must never see host bookkeeping files
 * (fat_isHostMetadataName()), but destructive traversal must see every child
 * or a deleted folder's hidden files keep their clusters allocated after
 * the folder's entry is retired (a leak on every Mac-touched Kit, Scene or
 * Bank replace). Keeping one body with a flag, rather than a second public
 * iterator, means no future scanner can pick the unfiltered form by mistake.
 * Inputs: as afatfs_findNextObject(); hideHost 1 = hide host names, 0 = return
 * every concrete object.
 * Outputs: as afatfs_findNextObject().
 * Accessors: afatfs_findNextObject() (hideHost 1; every product scanner) and
 * afatfs_deleteTreeContinue() (hideHost 0; its SCAN phase only).
 * Affiliates: fat_isHostMetadataName(); afatfsObjectFinder_t is unchanged,
 * because the policy is an argument, not finder state.
 */
static afatfsOperationStatus_e afatfs_findNextObjectPolicy(
    afatfsFilePtr_t directory, afatfsObjectFinder_t *finder,
    afatfsObjectInfo_t *object, uint8_t hideHost)
```

The existing comment and body (lines 2926–3031) stay as they are.

### 3.2 `asyncfatfs.c` — **modify** lines 3032–3062 (the `._` filter block)

Anchor: `* Skip macOS AppleDouble resource-fork files.` … `object->id.displayName[1] == '_') {`

Replace the comment block and the two-line condition (keep the two body lines
`afatfs_objectScanReset(finder);` / `continue;` and the closing brace) with:

```c
        /*
         * Skip host-OS metadata objects (S060 AppleDouble filter; S107 list).
         *
         * What: when hideHost is set, rejects any object whose resolved
         * display name fat_isHostMetadataName() reports as host bookkeeping
         * (macOS `._*` AppleDouble companions, `.DS_Store`, `.Spotlight-V100`,
         * `.fseventsd`, `.Trashes`, `com.apple.*`, `__MACOSX`, Windows
         * `System Volume Information` / `$RECYCLE.BIN` / `Thumbs.db` /
         * `desktop.ini`, Linux `.Trash-*`, ...) and continues with the next
         * physical entry.
         * Why: these files often carry a product extension (`._kick.drm`
         * beside `kick.drm`, `._choir_00.wav` beside a wavetable frame), so
         * every classifier that matches by extension (Instrument type, library
         * scan, name repair, the sample installer) would take them for user
         * content. Filtering once here hides them from every directory
         * consumer. Product dot-files (`.hcindex`, `.hcnames`, `.patNNx`, ...)
         * are not on the list and stay visible.
         * Inputs: the finalized display name from any of the three resolution
         * paths above (verified LFN, malformed-LFN fallback, bare SFN; both
         * fallbacks copy shortName into displayName, so one test covers all
         * three). A host name behind a damaged VFAT chain resolves to its 8.3
         * alias (e.g. `_CHOIR~1.WAV`), which cannot be recognised; the
         * installer's own skip rule covers that case.
         * Output: the object is discarded and the finder advances.
         * Affiliates: fat_isHostMetadataName(), afatfs_isStructuralDotEntry()
         * (the analogous structural filter), afatfs_deleteTreeContinue()
         * (hideHost 0), filesystem_instrumentStemIsUsable() (backup guard in
         * filesystem_repairBuildCandidate()), filesystem_recordInstrumentFile().
         */
        if (hideHost && fat_isHostMetadataName(object->id.displayName)) {
```

### 3.3 `asyncfatfs.c` — **add** after line 3067 (end of the iterator body)

Anchor: the closing `}` of the function that ends with
`afatfs_objectScanReset(finder);` / `return AFATFS_OPERATION_SUCCESS;` / `}` / `}`,
directly before `void afatfs_findLastObject(`.

```c

afatfsOperationStatus_e afatfs_findNextObject(afatfsFilePtr_t directory,
                                              afatfsObjectFinder_t *finder,
                                              afatfsObjectInfo_t *object)
{
    /*
     * Public object iterator: host-metadata objects hidden (S107).
     *
     * What: afatfs_findNextObjectPolicy() with hideHost = 1. Contract and
     * outputs unchanged since S060, apart from the wider hidden list.
     * Why: every product scanner (filesystem.c, the boot reader, the sample
     * installer, rename/remove name matching) must see the same filtered view.
     * Inputs/outputs: as afatfs_findNextObjectPolicy().
     * Accessors: filesystem.c directory scans, filesystem_blockFindNextObject(),
     * afatfs_renameObjectContinue(), afatfs_removeObjectsContinue().
     * Affiliates: afatfs_deleteTreeContinue() is the one unfiltered caller.
     */
    return afatfs_findNextObjectPolicy(directory, finder, object, 1u);
}
```

### 3.4 `asyncfatfs.c` — **modify** line 7524 (delete-tree SCAN)

Anchor: `case AFATFS_DELETE_TREE_SCAN:` / `status = afatfs_findNextObject(file, &op->finder, &object);`

Replace the one call line with:

```c
            /*
             * Scan every child, host-metadata objects included (S107).
             *
             * What: the unfiltered iterator, so `._*`, `.DS_Store` and the
             * other fat_isHostMetadataName() objects inside a folder being
             * deleted are visited and freed like any other child.
             * Why: with the filter, such a folder scanned as empty and was
             * retired while its hidden files kept their cluster chains: lost
             * card space on every Delete or replace of a Mac-touched Kit,
             * Scene or Bank folder. Before S107 only `._*` was hidden here;
             * the other names were already visible to this scan.
             * Inputs/outputs: as before; a host child with a damaged VFAT run
             * still stops the delete through afatfs_validateObjectInfo()
             * below, exactly as a damaged product child does.
             * Affiliates: afatfs_findNextObjectPolicy(),
             * filesystem_deleteSlotDirectory_tick() (the only caller of
             * afatfs_deleteTree()).
             */
            status = afatfs_findNextObjectPolicy(file, &op->finder, &object, 0u);
```

### 3.5 `Core/Hardware/SD/asyncfatfs/asyncfatfs.h` — **add** before line 465

Anchor: `afatfsOperationStatus_e afatfs_findNextObject(afatfsFilePtr_t directory,`
(after `void afatfs_findFirstObject(...);`)

```c
/*
 * Next concrete object of a directory scan (S060; host list S107).
 *
 * Returns files and directories with LFN, deleted, volume-label, dot and
 * terminator records consumed, and with host-OS metadata objects hidden
 * (fat_isHostMetadataName(): macOS `._*`/`.DS_Store`/..., Windows
 * `System Volume Information`/..., Linux `.Trash-*`). Product dot-files stay
 * visible. afatfs_deleteTree() is the one internal walk that sees host
 * objects, so it can free them with their folder.
 */
```

---

## 4. S4 — the raw Scene scan

### 4.1 `Core/Hardware/SD/filesystem.c` — **modify** lines 23537–23538

Anchor: `display_name = op_lfn_valid ? op_lfn_name : short_name;` /
`filesystem_recordSceneDirectory(display_name, short_name);`

Replace the two lines with:

```c
            display_name = op_lfn_valid ? op_lfn_name : short_name;
            /*
             * Hide host-OS metadata folders from the Scene list (S107).
             *
             * What: a directory whose display name fat_isHostMetadataName()
             * reports (`.Spotlight-V100`, `.fseventsd`, `__MACOSX`, `._*`,
             * ...) is not offered to the Scene recorder.
             * Why: this is the one product scan that reads raw entries with
             * afatfs_findNext() instead of afatfs_findNextObject(), so the
             * iterator's filter does not reach it. Today
             * filesystem_recordSceneDirectory() refuses such names anyway
             * (it takes only `NNN Name` or a `NNN...` alias); the test makes
             * the rule hold here independently of that parser.
             * Inputs: display_name (verified LFN or case-flagged SFN).
             * Output: the entry is skipped; the LFN state is reset below as
             * for every entry.
             * Affiliates: fat_isHostMetadataName(), afatfs_findNextObject(),
             * filesystem_recordSceneDirectory().
             */
            if (!fat_isHostMetadataName(display_name))
                filesystem_recordSceneDirectory(display_name, short_name);
```

---

## 5. S6 — host test for the predicate

### 5.1 `tools/dsp_test/Makefile` — **modify** line 82 (`.PHONY`)

Anchor: `        gen_arp` (the last `.PHONY` continuation line)

Replace with:

```make
        gen_arp host_metadata
```

### 5.2 `tools/dsp_test/Makefile` — **modify** line 90 (`all`)

Anchor: `     gen_arp` (the last `all:` continuation line)

Replace with:

```make
     gen_arp host_metadata
```

### 5.3 `tools/dsp_test/Makefile` — **add** after line 1232 (end of the `samples` target)

Anchor: `else echo "samples_break_rows: caught (rows law 4 fails as expected)"; fi`

```make

# S107: the host-metadata name predicate (laws HM-* in modules/host_metadata.c),
# extracted from fat_standard.c. Break 1: every hidden verdict returns 0 (HM-1
# must fail). Break 2: exact names also match as prefixes (HM-3 must fail).
host_metadata: | $(GEN)
	$(EX) --src $(ROOT)/Core/Hardware/SD/asyncfatfs/fat_standard.c \
	  --func fat_isHostMetadataName --out $(GEN)/hm_func.c
	$(HOSTCC) $(HOSTFLAGS) modules/host_metadata.c -o build/host_metadata
	./build/host_metadata
	mkdir -p build/break_hm1 build/break_hm2
	sed 's/return 1u;/return 0u;/' $(GEN)/hm_func.c > build/break_hm1/hm_func.c
	@! grep -q 'return 1u;' build/break_hm1/hm_func.c || \
	  { echo "host_metadata_break1: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_hm1 $(HOSTFLAGS) modules/host_metadata.c \
	  -o build/host_metadata_break1
	@if ./build/host_metadata_break1 >/dev/null 2>&1; then \
	  echo "host_metadata_break1: FAILED (hidden names not caught)"; exit 1; \
	else echo "host_metadata_break1: caught (HM-1 fails as expected)"; fi
	sed 's/i < nprefix || \*p == [^)]*)/1)/' $(GEN)/hm_func.c \
	  > build/break_hm2/hm_func.c
	@! grep -q 'i < nprefix ||' build/break_hm2/hm_func.c || \
	  { echo "host_metadata_break2: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_hm2 $(HOSTFLAGS) modules/host_metadata.c \
	  -o build/host_metadata_break2
	@if ./build/host_metadata_break2 >/dev/null 2>&1; then \
	  echo "host_metadata_break2: FAILED (exact names matched as prefixes)"; exit 1; \
	else echo "host_metadata_break2: caught (HM-3 fails as expected)"; fi
```

(`-Ibuild/break_hmN` comes before `$(HOSTFLAGS)`'s `-I$(GEN)`, so the broken copy of
`hm_func.c` wins, as in `pat4_trackhdr`. Break 2 turns
`(i < nprefix || *p == '\0')` into `(1)`. Its pattern uses `[^)]*` instead of spelling
`'\0'`, so it needs no backslash escape and works the same in BSD `sed` (macOS, where
the host suite runs) and GNU `sed`. Both `sed` scripts were checked against the exact
predicate text in §2.2.)

### 5.4 `tools/dsp_test/modules/host_metadata.c` — **new file**

```c
/*
 * host_metadata.c - host laws HM-1 .. HM-4 for fat_isHostMetadataName() (S107).
 *
 * What:       compiles the extracted firmware text (build/gen/hm_func.c, the
 *             whole predicate from Core/Hardware/SD/asyncfatfs/fat_standard.c)
 *             and checks:
 *               HM-1  every host-OS metadata name on the S107 list is hidden,
 *                     in its own case and in folded case;
 *               HM-2  every product name stays visible: the dot-files,
 *                     Instrument/sample names (including `com.drm`, `com.wav`
 *                     and the front-panel-typable `com.ab.drm`), numbered
 *                     folders, root files, `.` and `..`;
 *               HM-3  exact names match only whole (a longer name that starts
 *                     with one stays visible);
 *               HM-4  NULL and the empty name are visible (0).
 * Why:        the predicate decides what every product scanner can see; a
 *             wrong entry either leaks host files into the browser and the
 *             installer or hides user content. The Makefile break builds turn
 *             every hit into 0 (HM-1 must fail) and every exact entry into a
 *             prefix (HM-3 must fail).
 * Inputs:     none.  Outputs: one line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test host_metadata.
 * Affiliates: fat_standard.c/.h (the predicate), asyncfatfs.c
 *             afatfs_findNextObject(), filesystem.c filesystem_scanScenes_tick(),
 *             tools/smpload_decode.py (mirrors the same list).
 */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>

#include "hm_func.c"

static unsigned failures;

static void expect(const char *law, const char *name, uint8_t want)
{
    uint8_t got = fat_isHostMetadataName(name);

    if (got != want) {
        printf("FAIL %s: \"%s\" -> %u, want %u\n",
               law, name ? name : "(null)", (unsigned)got, (unsigned)want);
        failures++;
    }
}

int main(void)
{
    static const char *const hidden[] = {
        "._", "._x", "._choir_00.wav", "._kick.drm", "._Kit 001",
        ".Trash-1000", ".trash-501",
        "com.apple.quarantine", "COM.APPLE.metadata",
        ".com.apple.timemachine.donotpresent",
        ".DS_Store", ".ds_store", ".Spotlight-V100", ".SPOTLIGHT-v100",
        ".fseventsd", ".Trashes", ".TemporaryItems", ".apdisk",
        ".VolumeIcon.icns", "__MACOSX", "__macosx",
        "System Volume Information", "SYSTEM VOLUME INFORMATION",
        "$RECYCLE.BIN", "$Recycle.Bin", "Thumbs.db", "THUMBS.DB",
        "desktop.ini", "Desktop.INI"
    };
    static const char *const visible[] = {
        ".hcindex", ".hcnames", ".hcnamtmp", ".hcprms1", ".hcprms2",
        ".pat00a", ".pat15b", ".hctmp.drm", ".hctmp.col",
        "com.drm", "com.wav", "com.ab.drm", "com.appl.drm",
        "kick_01.wav", "AKWF_hvoice_0001.wav", "choir_00.wav",
        "000 FluxTime", "001 Kit", "Kit 001", "00",
        "settings.cfg", "midilrn.cfg", "LXRV2_lxr02.img", "smpload.bin",
        "bootlog.bin", "asavetrc.bin", "pattrace.bin",
        "samples", "wavetables", "Instrument", "Scene", "Bank", "Pattern",
        ".", "..", "_CHOIR~1.WAV", "_x", ".x", ".Trash", "Trash-1"
    };
    static const char *const notExact[] = {
        ".DS_Store2", ".fseventsd.bak", "Thumbs.dbx", "desktop.ini.txt",
        "__MACOSX_", "$RECYCLE.BIN2", ".apdisks"
    };
    unsigned i;

    for (i = 0u; i < sizeof(hidden) / sizeof(hidden[0]); i++)
        expect("HM-1", hidden[i], 1u);
    for (i = 0u; i < sizeof(visible) / sizeof(visible[0]); i++)
        expect("HM-2", visible[i], 0u);
    for (i = 0u; i < sizeof(notExact) / sizeof(notExact[0]); i++)
        expect("HM-3", notExact[i], 0u);
    expect("HM-4", NULL, 0u);
    expect("HM-4", "", 0u);

    if (failures != 0u) {
        printf("host_metadata: %u failure(s)\n", failures);
        return 1;
    }
    printf("host_metadata: HM-1..HM-4 pass\n");
    return 0;
}
```

---

## 6. S3 + D5 + S7 — the installer (`Core/Hardware/SD/filesystem.c`)

All changes in this section are in `filesystem.c`. Apply bottom-up: §6.8 → §6.1.

### 6.1 **Add** at line 25352 (blank line before the "WAV chunk walker" comment)

Anchor: insert directly before
`/*` / ` * WAV chunk walker for the installer (S087 stage C).`

Two parts: the parse reasons and install record codes (every build), then the DEV
install trace.

```c
/*
 * WAV parse reasons (S107).
 *
 * What: filesystem_parseWavReason() returns one of these. FS_WAV_OK (0) is a
 * usable file. Values 1..0x0F are I/O failures: the open failed, or the
 * filesystem stopped being ready during the parse. Values from 0x10 say which
 * check the file's own bytes failed.
 * Why: the wavetable writing pass must skip a file that is merely not a frame
 * (an AppleDouble companion is a .wav-named non-RIFF file) but abort on I/O,
 * so a table never installs with a frame missing or shifted. The DEV trace
 * stores the reason so a refused file is explained.
 * Inputs/outputs: return values only (uint8_t by value; no RAM).
 * Accessors: filesystem_parseWavReason(), filesystem_installSampleFile(),
 * filesystem_installTableFile().
 * Affiliates: tools/smpload_decode.py (WAV_REASONS mirrors these values; keep
 * both in step).
 */
#define FS_WAV_OK               0x00u
#define FS_WAV_IO_OPEN          0x01u   /* blockOpen failed */
#define FS_WAV_IO_FS            0x02u   /* filesystem not ready at the failure */
#define FS_WAV_UNUSABLE_FIRST   0x10u
#define FS_WAV_SHORT_HEADER     0x10u   /* under 12 bytes */
#define FS_WAV_NOT_RIFF         0x11u   /* no RIFF/WAVE signature */
#define FS_WAV_CHUNK_RANGE      0x12u   /* chunk size overflows or passes EOF */
#define FS_WAV_FMT_SHORT        0x13u   /* fmt chunk under 16 bytes */
#define FS_WAV_FMT_TRUNCATED    0x14u   /* fmt chunk body cut off */
#define FS_WAV_FMT_REJECTED     0x15u   /* sampleInstall_acceptFormat() refused */
#define FS_WAV_NO_FMT           0x16u   /* end reached without fmt */
#define FS_WAV_NO_DATA          0x17u   /* end reached without (non-empty) data */
#define FS_WAV_IS_IO(r) \
    ((uint8_t)(r) != FS_WAV_OK && (uint8_t)(r) < FS_WAV_UNUSABLE_FIRST)

/*
 * Sample-install outcome codes (S107).
 *
 * What: the S (sample) step, the T (table) event and the table abort step
 * that the walker records, plus the per-file table verdict. They exist in
 * every build because the walker keeps the step in a local; in a build
 * without DEV_MODE_LOGGING nothing reads it and the compiler removes it.
 * Affiliates: filesystem_installSampleFile(), filesystem_installTableFile(),
 * filesystem_installWavetableHere(), tools/smpload_decode.py (SAMPLE_STEPS,
 * TABLE_EVENTS, ABORT_STEPS, TABLE_VERDICTS mirror these; keep in step).
 */
#define FS_INSTALL_S_INSTALLED      0u
#define FS_INSTALL_S_PARSE          1u
#define FS_INSTALL_S_NO_FRAMES      2u
#define FS_INSTALL_S_BEGIN          3u
#define FS_INSTALL_S_OPEN           4u
#define FS_INSTALL_S_STREAM         5u
#define FS_INSTALL_S_FINISH         6u

#define FS_INSTALL_T_PASS1_SKIP     1u
#define FS_INSTALL_T_PASS1_REFUSED  2u
#define FS_INSTALL_T_PASS1_DONE     3u
#define FS_INSTALL_T_BEGIN_REFUSED  4u
#define FS_INSTALL_T_FRAME_WRITTEN  5u
#define FS_INSTALL_T_FRAME_SKIPPED  6u
#define FS_INSTALL_T_ABORT          7u
#define FS_INSTALL_T_INSTALLED      8u

#define FS_INSTALL_STEP_PICK        1u
#define FS_INSTALL_STEP_PARSE_IO    2u
#define FS_INSTALL_STEP_CHANGED     3u   /* usable in pass 1, mismatched now */
#define FS_INSTALL_STEP_OPEN        4u
#define FS_INSTALL_STEP_STREAM      5u
#define FS_INSTALL_STEP_FINISH      6u

#define FS_TABLE_FILE_TAKE          0u   /* a usable frame of this table */
#define FS_TABLE_FILE_SKIP          1u   /* not a usable WAV: skipped */
#define FS_TABLE_FILE_IO            2u   /* I/O failure: refuse / abort */
#define FS_TABLE_FILE_MISMATCH      3u   /* usable, wrong length/format/range */

#if DEV_MODE_LOGGING
/*
 * DEV sample-install trace: root `smpload.bin` (S107).
 *
 * DEV_MODE_LOGGING writes operation codes to file for use in debugging. It
 * must never print anything to the screen or otherwise delay operations
 * unnecessarily since logging may be used to assess timing failures in other
 * modules that might otherwise be obscured by screen write delays.
 *
 * What: while Load:[Samples] runs, the walker appends fixed binary records to
 * root `smpload.bin` (truncated by each install). Every record starts with an
 * 8-byte little-endian header: byte 0 kind, byte 1 code, bytes 2..3 a
 * (uint16_t), bytes 4..7 b (uint32_t), the pattrace.bin geometry. Kind 'R' is
 * followed by the 32 directory-entry bytes verbatim. Kinds:
 *   'H' code log version, a SAMPLE_CATALOGUE_VERSION, b sample bytes free
 *   'D' code 's'/'w' tree, a depth (a folder was entered)
 *   'R' a entryIndex, b sectorNumberPhysical, + 32 raw bytes
 *   'P' code bit0 hasLongName, bit1 lfnMalformed, bit2 directory;
 *       a entryIndex, b sectorNumberPhysical of the picked object
 *   'W' code FS_WAV_* reason, a bits | channels << 8, b data bytes
 *   'S' code FS_INSTALL_S_* step, b sample bytes free
 *   'T' code FS_INSTALL_T_* event, a count / frame / written, b frame_len /
 *       verdict / abort step
 *   'Y' sync point: a sequence (1, 2, ...), b this install's nonce
 *   'C' code commit result, a samples, b wavetables
 *   'E' end of install (absent = the install never reached the end)
 * The device formats nothing; tools/smpload_decode.py names every value,
 * rebuilds the VFAT chains from the 'R' records and resolves each 'P' to its
 * entry's names by (sector, index). A log cut short by a hang or power loss
 * is trusted only up to its last 'Y' with this install's nonce and the next
 * sequence number: the bytes after it on the card are stale (see
 * filesystem_installLogSync()).
 * Why: the S107 wavetable failure could not be diagnosed from the card; the
 * raw directory entries plus every walker decision give the evidence whatever
 * the cause. User-approved exception to trace rule §0 (DEV_MODES.md), scoped
 * to this modal install: the log never changes what the install reads,
 * decides or writes to flash; a log failure only turns the log off; nothing
 * is shown on screen; without DEV_MODE_LOGGING none of this is compiled.
 * State (0 new bytes): fs_install_log_t lives in the tail of the name cache
 * that filesystem_installUserContentBlocking() already borrows for the whole
 * install, at byte FS_INSTALL_LOG_OFFSET. The wavetable frame assembled by
 * sampleInstall_writeFrame() uses at most bytes 0..4,095 (asserted). The loan
 * clears the cache on entry and on return, so the log starts off (on = 0)
 * and leaves nothing behind.
 * File slots: the walker holds at most three directory handles plus one item
 * file, so the open log is the fifth of AFATFS_MAX_OPEN_FILES (5). The log is
 * kept only when no slot is in use at its open; a slot held by anything else
 * (a leaked handle) would otherwise be taken from the walker in this build
 * only (filesystem_installLogOpen()).
 * Affiliates: filesystem_installUserContentBlocking(), the walker functions
 * below, filesystem_blockPoll(), filesystem_blockFsOk(),
 * filesystem_blockOpenCb(), filesystem_writeBootLog_tick() (the same "w" open
 * for bootlog.bin), tools/smpload_decode.py.
 */
#define FS_INSTALL_LOG_FILENAME   "smpload.bin"
#define FS_INSTALL_LOG_VERSION    1u
#define FS_INSTALL_LOG_OFFSET     4096u
#define FS_INSTALL_LOG_BUF_BYTES  512u
#define FS_INSTALL_LOG_HDR_BYTES  8u
#define FS_INSTALL_LOG_RAW_BYTES  32u

typedef struct {
    afatfsFilePtr_t file;                /* the open smpload.bin, or NULL */
    afatfsDirEntryPointer_t best_pos;    /* the last pick's SFN position */
    uint32_t nonce;                      /* TIM2 us at open: tags every 'Y' */
    uint16_t fill;                       /* bytes waiting in buf */
    uint16_t seq;                        /* 'Y' records written so far */
    uint8_t on;                          /* 1 = records are accepted */
    uint8_t best_flags;                  /* the last pick's 'P' code */
    uint8_t buf[FS_INSTALL_LOG_BUF_BYTES];
} fs_install_log_t;

_Static_assert(WAVETABLE_FRAME_MAX * sizeof(int16_t) <= FS_INSTALL_LOG_OFFSET,
               "the install log must sit above the wavetable frame buffer");
_Static_assert(FS_INSTALL_LOG_OFFSET + sizeof(fs_install_log_t) <=
                   sizeof(fs_list_cache_name),
               "the install log must fit the borrowed name cache");
_Static_assert(_Alignof(fs_install_log_t) <= 4u,
               "the name cache is only 4-byte aligned");
_Static_assert(FS_INSTALL_LOG_BUF_BYTES >=
                   FS_INSTALL_LOG_HDR_BYTES + FS_INSTALL_LOG_RAW_BYTES,
               "one R record must fit the log buffer");

#define FS_INSTALL_LOG_STATE \
    ((fs_install_log_t *)(void *)((uint8_t *)fs_list_cache_name + \
                                  FS_INSTALL_LOG_OFFSET))

/*
 * Write the buffered records to smpload.bin (S107 install trace).
 *
 * What: hands log->buf[0..fill) to afatfs_fwrite(), pumping the card with
 * filesystem_blockPoll() while it accepts nothing, then empties the buffer.
 * Why: the one write loop for the log, used when the buffer fills, at each
 * item end and at close.
 * Inputs: log (FS_INSTALL_LOG_STATE). Outputs: bytes in the file's cache;
 * fill = 0; on = 0 if the card is full or the filesystem stops being ready
 * (the rest of the install continues without a log).
 * Affiliates: filesystem_installLogRec(), filesystem_installLogSync(),
 * filesystem_installLogClose(), afatfs_isFull().
 */
static void filesystem_installLogWrite(fs_install_log_t *log)
{
    uint16_t done = 0u;

    while (log->file != NULL && done < log->fill) {
        uint32_t n = afatfs_fwrite(log->file, log->buf + done,
                                   (uint32_t)(log->fill - done));

        if (n != 0u) {
            done = (uint16_t)(done + n);
            continue;
        }
        if (afatfs_isFull() || !filesystem_blockFsOk()) {
            log->on = 0u;
            break;
        }
        filesystem_blockPoll();
    }
    log->fill = 0u;
}

/*
 * Append one record to the install trace (S107).
 *
 * What: copies the 8-byte header (kind, code, a, b; little-endian, the
 * Cortex-M7 byte order) and, for kind 'R', the 32 raw entry bytes into the
 * buffer, writing the buffer out first when they would not fit.
 * Why: every trace record goes through here; nothing is formatted.
 * Inputs: kind, code, a, b as in the record table above; raw NULL or 32
 * bytes owned by the caller (copied before any write, so it may point at a
 * cache sector only for the duration of this call).
 * Outputs: the record in the buffer; nothing when the log is off.
 * Accessors: FS_INSTALL_LOG(), filesystem_installLogDump(),
 * filesystem_installLogClose().
 * Affiliates: filesystem_installLogWrite().
 */
static void filesystem_installLogRec(uint8_t kind, uint8_t code, uint16_t a,
                                     uint32_t b, const uint8_t *raw)
{
    fs_install_log_t *log = FS_INSTALL_LOG_STATE;
    const uint16_t need = (uint16_t)(FS_INSTALL_LOG_HDR_BYTES +
                                     (raw ? FS_INSTALL_LOG_RAW_BYTES : 0u));
    uint8_t *p;

    if (!log->on)
        return;
    if ((uint32_t)log->fill + need > FS_INSTALL_LOG_BUF_BYTES) {
        filesystem_installLogWrite(log);
        if (!log->on)
            return;
    }
    p = log->buf + log->fill;
    p[0] = kind;
    p[1] = code;
    memcpy(p + 2, &a, sizeof(a));
    memcpy(p + 4, &b, sizeof(b));
    if (raw)
        memcpy(p + FS_INSTALL_LOG_HDR_BYTES, raw, FS_INSTALL_LOG_RAW_BYTES);
    log->fill = (uint16_t)(log->fill + need);
}

/*
 * Make the install trace durable up to now (S107).
 *
 * What: appends a 'Y' sync record (a = sequence from 1, b = this install's
 * nonce), writes the buffer, re-seeks the log to its own cursor, then loops
 * afatfs_flush() until every dirty cache sector (the log's data, and the
 * FAT/directory sectors that grew it) is on the card.
 * Why: called at the end of each item (sample, table, directory dump), so a
 * hang or a power cut mid-install still leaves the log up to the last item.
 * Re-seek: afatfs keeps an open file's partly written sector locked in the
 * cache (writeLockedCacheIndex) and afatfs_flush() never writes a locked
 * sector; afatfs_fseek(SEEK_SET), through filesystem_blockSeek(), releases
 * it, and the next record re-locks it from the cache. 'Y': while the file is
 * open its directory entry holds a cluster-rounded size, and a sector written
 * from its start is not zero-filled first, so the card bytes after the last
 * record are stale (an old cache slot, or the previous install's log in
 * reused clusters). The decoder trusts the log up to the last 'Y' with this
 * nonce and the next sequence number.
 * Inputs: none. Outputs: card writes; on = 0 if the filesystem stops being
 * ready or the re-seek fails. Another file's locked dirty sector would not
 * hold the loop (afatfs_flush() reports done once nothing flushable is left);
 * none is held here, since every pick ends with afatfs_findLastObject().
 * Accessors: FS_INSTALL_LOG_SYNC(), filesystem_installLogDump().
 * Affiliates: filesystem_installLogWrite(), filesystem_blockTell(),
 * filesystem_blockSeek(), afatfs_flush(), tools/smpload_decode.py.
 */
static void filesystem_installLogSync(void)
{
    fs_install_log_t *log = FS_INSTALL_LOG_STATE;
    uint32_t pos;

    if (!log->on)
        return;
    log->seq++;
    filesystem_installLogRec('Y', 0u, log->seq, log->nonce, NULL);
    filesystem_installLogWrite(log);
    if (!log->on)
        return;
    if (!filesystem_blockTell(log->file, &pos) ||
        !filesystem_blockSeek(log->file, pos)) {
        log->on = 0u;
        return;
    }
    while (!afatfs_flush()) {
        filesystem_blockPoll();
        if (!filesystem_blockFsOk()) {
            log->on = 0u;
            return;
        }
    }
}

/*
 * Dump one folder's raw directory entries to the install trace (S107).
 *
 * What: walks dir with the raw finder (afatfs_findFirst() / afatfs_findNext()
 * / afatfs_findLast()), one 'R' record per 32-byte entry (LFN fragments, SFN
 * entries, deleted entries, and the terminator, which ends the walk), then
 * makes the log durable.
 * Why: the raw entries are the evidence the object iterator hides: whether a
 * host companion such as `._choir_00.wav` exists, and whether its VFAT chain
 * is well formed (P1 §2.4). The decoder rebuilds the chains with the
 * afatfs_objectScanAppendLfn() rules.
 * Inputs: dir, the walker's open handle for the folder just entered. The
 * entry is copied to a local before the record call, so no cache pointer is
 * held across a log write.
 * Outputs: records only. The walk does not change what the walker sees:
 * afatfs_findLast() releases the retained sector, and the walker's next
 * filesystem_installPick() rewinds with afatfs_findFirstObject().
 * Accessors: FS_INSTALL_LOG_DUMP() in filesystem_installSampleFolder() and
 * filesystem_installWavetableFolder().
 * Affiliates: filesystem_scanScenes_tick() (the same raw finder pattern).
 */
static void filesystem_installLogDump(afatfsFilePtr_t dir)
{
    afatfsFinder_t finder;
    uint8_t raw[FS_INSTALL_LOG_RAW_BYTES];

    if (!FS_INSTALL_LOG_STATE->on)
        return;
    afatfs_findFirst(dir, &finder);
    for (;;) {
        fatDirectoryEntry_t *entry = NULL;
        afatfsOperationStatus_e st = afatfs_findNext(dir, &finder, &entry);

        if (st == AFATFS_OPERATION_IN_PROGRESS) {
            filesystem_blockPoll();
            if (!filesystem_blockFsOk())
                break;
            continue;
        }
        if (st != AFATFS_OPERATION_SUCCESS || entry == NULL)
            break;
        memcpy(raw, entry, sizeof(raw));
        filesystem_installLogRec('R', 0u, (uint16_t)finder.entryIndex,
                                 finder.sectorNumberPhysical, raw);
        if (raw[0] == 0x00u)   /* terminator: recorded, nothing follows */
            break;
    }
    afatfs_findLast(dir);
    filesystem_installLogSync();
}

/*
 * Open root `smpload.bin` for the install trace (S107).
 *
 * What: creates or truncates the file with afatfs_fopen_lfn("w",
 * case-sensitive), the open filesystem_writeBootLog_tick() uses for
 * bootlog.bin, pumped with filesystem_blockPoll() and completed through the
 * shared filesystem_blockOpenCb(); on success sets log->file and the nonce
 * and turns the log on. When a file slot was already in use before the
 * open, the truncated file is closed again at once and the log stays off.
 * Why: a separate helper, so the shared noinline filesystem_blockOpenMode()
 * (every install read) is not changed. The open happens before
 * sampleInstall_begin() so the erase and every walker step are inside the
 * log. Slot rule: the walker needs four of the five slots (three folders and
 * one item file), so the log may keep the fifth only if nothing else holds
 * one (a leaked handle, the C3-3 hypothesis); otherwise the DEV install could
 * fail an open that the release install does not. The empty file left in
 * that case tells the reader this install has no trace, instead of leaving
 * an older log in place.
 * Inputs: the current directory, which is the root (the facade is idle, and
 * the install opens "samples" relative to it too). The name cache must be
 * borrowed and cleared.
 * Outputs: log->file / log->nonce / log->on; nothing if the open fails (the
 * install runs without a log).
 * Accessors: filesystem_installUserContentBlocking().
 * Affiliates: filesystem_installLogClose(), afatfs_countOpenHandles(),
 * timebase_tim2Now(), block_file / block_file_ready.
 */
static void filesystem_installLogOpen(void)
{
    fs_install_log_t *log = FS_INSTALL_LOG_STATE;
    const uint8_t spare = (uint8_t)(afatfs_countOpenHandles() == 0u);

    block_file_ready = 0u;
    block_file = NULL;
    while (!afatfs_fopen_lfn(FS_INSTALL_LOG_FILENAME, "w",
                             AFATFS_MATCH_CASE_SENSITIVE, NULL,
                             filesystem_blockOpenCb)) {
        filesystem_blockPoll();
        if (!filesystem_blockFsOk())
            return;
    }
    while (!block_file_ready) {
        filesystem_blockPoll();
        if (!filesystem_blockFsOk())
            return;
    }
    if (block_file == NULL)
        return;
    if (!spare) {
        (void)filesystem_blockClose(block_file);   /* empty file: no trace */
        return;
    }
    log->file = block_file;
    log->nonce = timebase_tim2Now();
    log->on = 1u;
}

/*
 * Close the install trace (S107).
 *
 * What: appends 'C' (commit result, sample and wavetable counts) and 'E',
 * writes the buffer, closes the file (which writes its exact size) and drains
 * the cache to the card.
 * Why: the end record tells the decoder the install finished; the close and
 * drain make the file complete before audio resumes and the name cache is
 * returned (and cleared, which also clears this state).
 * Inputs: ok, the install result. Outputs: the closed file; log->file NULL,
 * log->on 0. No-op when the log never opened.
 * Accessors: filesystem_installUserContentBlocking().
 * Affiliates: filesystem_installLogWrite(), filesystem_blockClose(),
 * sampleMemory_getNumSamples(), sampleMemory_getNumWavetables().
 */
static void filesystem_installLogClose(uint8_t ok)
{
    fs_install_log_t *log = FS_INSTALL_LOG_STATE;

    if (log->file == NULL)
        return;
    filesystem_installLogRec('C', ok, (uint16_t)sampleMemory_getNumSamples(),
                             sampleMemory_getNumWavetables(), NULL);
    filesystem_installLogRec('E', 0u, 0u, 0u, NULL);
    filesystem_installLogWrite(log);
    (void)filesystem_blockClose(log->file);
    log->file = NULL;
    log->on = 0u;
    while (!afatfs_flush()) {
        filesystem_blockPoll();
        if (!filesystem_blockFsOk())
            break;
    }
}

#define FS_INSTALL_LOG(kind, code, a, b) \
    filesystem_installLogRec((uint8_t)(kind), (uint8_t)(code), \
                             (uint16_t)(a), (uint32_t)(b), NULL)
#define FS_INSTALL_LOG_SYNC()     filesystem_installLogSync()
#define FS_INSTALL_LOG_DUMP(dir)  filesystem_installLogDump(dir)
#else
/* Without DEV_MODE_LOGGING the trace compiles to nothing: no state, no file,
 * no slot; the arguments are discarded unevaluated. */
#define FS_INSTALL_LOG(kind, code, a, b) ((void)0)
#define FS_INSTALL_LOG_SYNC()     ((void)0)
#define FS_INSTALL_LOG_DUMP(dir)  ((void)0)
#endif

```

### 6.2 **Modify** lines 25373–25468 — `filesystem_parseWav()` becomes `filesystem_parseWavReason()`

Anchor: ` * Parse one WAV file for the installer (S087 stage C).` through the function's
closing `}` (after `fail:` / `(void)filesystem_blockClose(file);` / `return 0u;`).

Replace the comment block and the whole function with:

```c
/*
 * Parse one WAV file for the installer (S087 stage C; S107 reasons).
 *
 * What:       walks every RIFF chunk: fmt is accepted through
 *             sampleInstall_acceptFormat(), data records offset and bytes, and
 *             smpl's first loop records start and inclusive end (loop_end =
 *             dwEnd + 1). The chunk list is followed to the end of the file.
 *             S107: returns why a file is refused as an FS_WAV_* reason
 *             instead of 0/1, and FS_WAV_OK (0) for a usable file (the sense
 *             is inverted from the former filesystem_parseWav(), hence the new
 *             name). A failed open, or any failure while the filesystem is no
 *             longer ready, is I/O (FS_WAV_IS_IO()). A short read, tell or
 *             seek while it is still ready is the file's own fault (truncated,
 *             or a chunk size past the end).
 * Why:        S087 P0 §5.2/A15: PCM 8/16/24-bit mono/stereo installs without
 *             the host tool; many editors write smpl after data, so stopping at
 *             fmt+data lost the loop. S107: the wavetable writing pass skips a
 *             file that is merely not a frame but aborts on I/O; the old 0
 *             could not tell the two apart.
 * Inputs:     filename (short alias; cwd = its folder), kind, out.
 * Outputs:    out (zeroed first, so its fields read 0 after a refusal); the
 *             FS_WAV_* reason. DEV: one 'W' record (reason, bits | channels
 *             << 8, data bytes).
 * Accessors:  filesystem_installSampleFile(), filesystem_installTableFile().
 * Affiliates: sampleInstall_acceptFormat(), filesystem_le16/le32(),
 *             filesystem_blockFsOk(), tools/smpload_decode.py.
 */
static uint8_t filesystem_parseWavReason(const char *filename,
                                         sample_install_kind_t kind,
                                         fs_install_wav_t *out)
{
    afatfsFilePtr_t file;
    uint8_t hdr[16];
    uint8_t chunk[64];
    uint8_t fmt_ok = 0u;
    uint8_t data_ok = 0u;
    uint8_t reason;

    if (!out)
        return FS_WAV_IO_OPEN;
    memset(out, 0, sizeof(*out));
    file = filesystem_blockOpen(filename);
    if (file == NULL) {
        reason = FS_WAV_IO_OPEN;
        goto logged;
    }
    reason = FS_WAV_SHORT_HEADER;
    if (filesystem_blockRead(file, hdr, 12u) != 12u)
        goto fail;
    reason = FS_WAV_NOT_RIFF;
    if (!filesystem_chunkIdEquals(hdr, "RIFF") ||
        !filesystem_chunkIdEquals(hdr + 8u, "WAVE"))
        goto fail;

    for (;;) {
        uint32_t chunk_data_pos;
        uint32_t chunk_size;
        uint32_t next_chunk_pos;

        if (afatfs_feof(file))
            break;
        if (filesystem_blockRead(file, hdr, 8u) != 8u)
            break;
        chunk_size = filesystem_le32(hdr + 4u);
        reason = FS_WAV_IO_FS;
        if (!filesystem_blockTell(file, &chunk_data_pos))
            goto fail;
        next_chunk_pos = chunk_data_pos + chunk_size + (chunk_size & 1u);
        reason = FS_WAV_CHUNK_RANGE;
        if (next_chunk_pos < chunk_data_pos)
            goto fail;

        if (filesystem_chunkIdEquals(hdr, "fmt ")) {
            uint32_t to_read = chunk_size < 40u ? chunk_size : 40u;

            reason = FS_WAV_FMT_SHORT;
            if (chunk_size < 16u || to_read > sizeof(chunk))
                goto fail;
            reason = FS_WAV_FMT_TRUNCATED;
            if (filesystem_blockRead(file, chunk, to_read) != to_read)
                goto fail;
            reason = FS_WAV_FMT_REJECTED;
            if (!sampleInstall_acceptFormat(chunk, chunk_size, kind,
                                            &out->fmt))
                goto fail;
            out->fmt.block_align = (uint16_t)(out->fmt.channels *
                                              (out->fmt.bits / 8u));
            fmt_ok = 1u;
        } else if (filesystem_chunkIdEquals(hdr, "data")) {
            out->data_offset = chunk_data_pos;
            out->data_bytes = chunk_size;
            data_ok = (uint8_t)(chunk_size != 0u);
        } else if (filesystem_chunkIdEquals(hdr, "smpl") &&
                   chunk_size >= 60u) {
            if (filesystem_blockRead(file, chunk, 60u) == 60u &&
                filesystem_le32(chunk + 28u) >= 1u) {
                uint32_t start = filesystem_le32(chunk + 44u);
                uint32_t end = filesystem_le32(chunk + 48u);

                if (start < end) {
                    out->loop_start = start;
                    out->loop_end = end + 1u;
                    out->has_loop = 1u;
                }
            }
        }
        reason = FS_WAV_CHUNK_RANGE;
        if (!filesystem_blockSeek(file, next_chunk_pos))
            goto fail;
    }
    reason = !fmt_ok ? FS_WAV_NO_FMT
                     : (!data_ok ? FS_WAV_NO_DATA : FS_WAV_OK);

fail:
    (void)filesystem_blockClose(file);
    /* the same failure with the card gone is I/O, not the file's fault */
    if (reason != FS_WAV_OK && !filesystem_blockFsOk())
        reason = FS_WAV_IO_FS;
logged:
    FS_INSTALL_LOG('W', reason,
                   out->fmt.bits | (out->fmt.channels << 8), out->data_bytes);
    return reason;
}
```

Behaviour check against the old function:
- every path that returned 1 now returns `FS_WAV_OK`;
- every path that returned 0 now returns a nonzero reason;
- the success path closes the file as before (it falls into `fail:` with `FS_WAV_OK`);
- the `smpl` handling, the seeks and `block_align` are unchanged.

### 6.3 **Modify** lines 25537–25548 — `filesystem_installPick()` records its pick

Anchor: `filesystem_installCopyName(best_short, FS_INSTALL_SHORT_MAX,` /
`object.id.shortName);` / `found = 1u;` … `afatfs_findLastObject(dir, &fs_install_finder);` /
`*found_out = found;`

Replace lines 25541–25548 (from the `best_short` copy through `*found_out = found;`) with:

```c
            filesystem_installCopyName(best_short, FS_INSTALL_SHORT_MAX,
                                       object.id.shortName);
#if DEV_MODE_LOGGING
            /*
             * Keep the chosen object's position for its 'P' record (S107).
             *
             * What: the SFN entry position and the LFN flags of the current
             * best object, overwritten whenever a better one is found.
             * Why: the trace names a pick only by position; the decoder joins
             * it to the dumped 'R' entry for the long and short names, so no
             * name text is written by the device.
             * Inputs: object from afatfs_findNextObject(). Outputs:
             * FS_INSTALL_LOG_STATE->best_pos / best_flags (borrowed name-cache
             * tail; harmless when the log is off).
             * Affiliates: filesystem_installLogRec(), tools/smpload_decode.py.
             */
            FS_INSTALL_LOG_STATE->best_pos = object.id.sfnEntry;
            FS_INSTALL_LOG_STATE->best_flags = (uint8_t)(
                (object.hasLongName ? 1u : 0u) |
                (object.lfnMalformed ? 2u : 0u) |
                (want == AFATFS_OBJECT_DIRECTORY ? 4u : 0u));
#endif
            found = 1u;
        }
    }
    afatfs_findLastObject(dir, &fs_install_finder);
    if (found)
        FS_INSTALL_LOG('P', FS_INSTALL_LOG_STATE->best_flags,
                       (uint16_t)FS_INSTALL_LOG_STATE->best_pos.entryIndex,
                       FS_INSTALL_LOG_STATE->best_pos.sectorNumberPhysical);
    *found_out = found;
```

(Without `DEV_MODE_LOGGING` the `FS_INSTALL_LOG(...)` arguments are discarded unexpanded,
so `FS_INSTALL_LOG_STATE` is never referenced there.)

Also **modify** the function's comment block (lines 25486–25500): add after the
`Affiliates:` line:

```c
 * S107:       DEV: one 'P' record per selected object (position and LFN
 *             flags only; the decoder resolves the name).
```

### 6.4 **Modify** lines 25593–25641 — `filesystem_installSampleFile()`

Anchor: ` * Install one sample file (S087 stage C).` through the function's closing `}`.

Replace the comment block and the function with:

```c
/*
 * Install one sample file (S087 stage C; S107 outcome record).
 *
 * What:       parse, begin, stream, finish; a failure aborts only this item.
 *             S107: one exit per outcome so the DEV trace records which step
 *             stopped the item (FS_INSTALL_S_*), with the sample flash left.
 * Why:        S087 P0 §5.2: one unreadable file skips that item, not the
 *             install. The zero pad and gain code are written by
 *             SampleInstall.c. Any parse refusal, I/O included, still skips
 *             only this item (unlike a table frame, nothing else depends on
 *             it).
 * Inputs:     short alias (cwd is the containing folder), display name.
 * Outputs:    1 installed, 0 skipped. DEV: one 'S' record.
 * Accessors:  filesystem_installSampleFolder().
 * Affiliates: filesystem_parseWavReason(), SampleInstall.h,
 *             sampleInstall_bytesFree().
 */
static uint8_t filesystem_installSampleFile(const char *short_name,
                                            const char *display_name)
{
    fs_install_wav_t wav;
    afatfsFilePtr_t file;
    char name[SAMPLE_DISPLAY_NAME_LEN];
    uint32_t frames;
    uint8_t step __attribute__((unused));   /* read by the DEV trace only */

    step = FS_INSTALL_S_PARSE;
    if (filesystem_parseWavReason(short_name, SAMPLE_INSTALL_KIND_SAMPLE,
                                  &wav) != FS_WAV_OK)
        goto skipped;
    step = FS_INSTALL_S_NO_FRAMES;
    if (wav.fmt.block_align == 0u)
        goto skipped;
    frames = wav.data_bytes / wav.fmt.block_align;
    if (frames == 0u)
        goto skipped;
    storage_displayNameFromLfn(name, display_name, 1u);
    step = FS_INSTALL_S_BEGIN;
    if (!sampleInstall_beginSample(name, frames, &wav.fmt))
        goto skipped;
    step = FS_INSTALL_S_OPEN;
    file = filesystem_blockOpen(short_name);
    if (file == NULL)
        goto fail;
    step = FS_INSTALL_S_STREAM;
    if (!filesystem_installFrames(file, wav.data_offset, frames,
                                  wav.fmt.block_align,
                                  SAMPLE_INSTALL_KIND_SAMPLE)) {
        (void)filesystem_blockClose(file);
        goto fail;
    }
    (void)filesystem_blockClose(file);
    step = FS_INSTALL_S_FINISH;
    if (!sampleInstall_finishSample(wav.loop_start, wav.loop_end,
                                    wav.has_loop))
        goto fail;
    FS_INSTALL_LOG('S', FS_INSTALL_S_INSTALLED, 0u, sampleInstall_bytesFree());
    return 1u;

fail:
    sampleInstall_abortItem();
skipped:
    FS_INSTALL_LOG('S', step, 0u, sampleInstall_bytesFree());
    return 0u;
}
```

Behaviour check against the old function: the four early `return 0u` paths (parse,
`block_align` 0, no frames, begin refused) never called `sampleInstall_abortItem()`, and
`skipped:` doesn't either. The three `goto fail` paths call it exactly as before.

### 6.5 **Add** at line 25642 (after `filesystem_installSampleFile()`, before the "Install one wavetable folder" comment)

Anchor: insert directly before `/*` / ` * Install one wavetable folder (S087 stage C).`

```c
/*
 * Classify one file of a wavetable folder (S107).
 *
 * What:       parses the file and returns its table verdict:
 *             FS_TABLE_FILE_TAKE      a usable frame: frames in
 *                                     WAVETABLE_FRAME_MIN..MAX and, once the
 *                                     table's first frame is known
 *                                     (frame_len != 0), the same frame length,
 *                                     bits and channels as that frame;
 *             FS_TABLE_FILE_SKIP      not a usable WAV (any non-I/O parse
 *                                     reason, or block_align 0);
 *             FS_TABLE_FILE_IO        the parse hit I/O (FS_WAV_IS_IO());
 *             FS_TABLE_FILE_MISMATCH  usable, but its length is out of range
 *                                     or differs from the table's.
 * Why:        the counting pass and the writing pass must apply the same test.
 *             Before S107 the writing pass ended the table on any parse
 *             refusal, so a .wav-named file that the counting pass had
 *             skipped (an AppleDouble companion, `._choir_00.wav`, shown by
 *             its 8.3 alias when its VFAT chain is damaged) dropped the whole
 *             table whenever it sorted before the last frame.
 * Inputs:     short_name (cwd = the folder); first, the table's first frame
 *             (ignored while frame_len is 0); frame_len, 0 before the first
 *             frame is known; wav, the parse output.
 * Outputs:    the verdict; wav filled by the parse.
 * Accessors:  filesystem_installWavetableHere() (both passes).
 * Affiliates: filesystem_parseWavReason(), WAVETABLE_FRAME_MIN/MAX.
 */
static uint8_t filesystem_installTableFile(const char *short_name,
                                           const fs_install_wav_t *first,
                                           uint16_t frame_len,
                                           fs_install_wav_t *wav)
{
    const uint8_t reason = filesystem_parseWavReason(
        short_name, SAMPLE_INSTALL_KIND_WAVETABLE, wav);
    uint32_t frames;

    if (FS_WAV_IS_IO(reason))
        return FS_TABLE_FILE_IO;
    if (reason != FS_WAV_OK || wav->fmt.block_align == 0u)
        return FS_TABLE_FILE_SKIP;
    frames = wav->data_bytes / wav->fmt.block_align;
    if (frames < WAVETABLE_FRAME_MIN || frames > WAVETABLE_FRAME_MAX)
        return FS_TABLE_FILE_MISMATCH;
    if (frame_len != 0u &&
        ((uint16_t)frames != frame_len ||
         wav->fmt.bits != first->fmt.bits ||
         wav->fmt.channels != first->fmt.channels))
        return FS_TABLE_FILE_MISMATCH;
    return FS_TABLE_FILE_TAKE;
}

```

### 6.6 **Modify** lines 25643–25763 — `filesystem_installWavetableHere()`

Anchor: ` * Install one wavetable folder (S087 stage C).` through the function's closing `}`
(after `return 1u;`).

Replace the comment block and the function with:

```c
/*
 * Install one wavetable folder (S087 stage C; S107 shared skip rule).
 *
 * What:       pass 1 counts the folder's usable .wav files and fixes the frame
 *             length and source format (S093 P8: 16- or 24-bit; an 8-bit file
 *             is refused by sampleInstall_acceptFormat() and skipped); pass 2
 *             streams the frames in natural order. Both passes classify each
 *             file with filesystem_installTableFile():
 *               TAKE      pass 1 counts it, pass 2 writes it;
 *               SKIP      both passes step over it (S107: pass 2 used to end
 *                         the table here);
 *               IO        pass 1 refuses the table, pass 2 aborts it;
 *               MISMATCH  pass 1 refuses the table (mixed lengths or formats,
 *                         S087 A16, unchanged); in pass 2 it can only mean the
 *                         file changed since pass 1, so the table aborts.
 *             A folder with no usable frame installs nothing.
 * Why:        S087 P0 §5.2, A16, A24: one folder = one table, one frame length
 *             per table, first frame = the modulator list entry. S107: the
 *             SD_CARD_WT tables `ac_choir`/`ac_strings` were dropped because a
 *             file pass 1 skipped ended pass 2 (written != count ->
 *             sampleInstall_abortItem()).
 * Inputs:     open folder handle (cwd = that folder), folder display name,
 *             depth (index into the per-level name arrays).
 * Outputs:    1 installed, 0 nothing installed. DEV: 'T' records for each
 *             pass-1 skip or refusal, the pass-1 total, a begin refusal, each
 *             pass-2 frame written or skipped, an abort (with its step) and
 *             the installed table.
 * Accessors:  filesystem_installWavetableFolder().
 * Affiliates: filesystem_installTableFile(), filesystem_installPick(),
 *             storage_naturalCompare(), SampleInstall.h.
 */
static uint8_t filesystem_installWavetableHere(afatfsFilePtr_t dir,
                                               const char *display_name,
                                               uint8_t depth)
{
    fs_install_wav_t first;
    fs_install_wav_t wav;
    uint16_t frame_len = 0u;
    uint8_t count = 0u;
    uint8_t found = 0u;
    uint8_t ok = 1u;
    uint8_t pick_ok;
    uint8_t verdict;
    char name[SAMPLE_DISPLAY_NAME_LEN];

    memset(&first, 0, sizeof(first));
    fs_install_last[depth][0] = '\0';
    for (;;) {
        pick_ok = filesystem_installPick(dir, AFATFS_OBJECT_FILE, depth,
                                         fs_install_last[depth], &found);
        if (!pick_ok) {
            ok = 0u;
            break;
        }
        if (!found)
            break;
        verdict = filesystem_installTableFile(fs_install_best_short[depth],
                                              &first, frame_len, &wav);
        if (verdict == FS_TABLE_FILE_TAKE) {
            if (count == 0u) {
                first = wav;
                frame_len = (uint16_t)(wav.data_bytes / wav.fmt.block_align);
                count = 1u;
            } else if (count < WAVETABLE_MAX_FRAMES) {
                /*
                 * Frame cap without a stall (S087 P1).
                 *
                 * What:       counts frames up to WAVETABLE_MAX_FRAMES; files past
                 *             the cap are still taken (the "last" name below
                 *             advances) but not counted, and pass 2 installs
                 *             only the first `count` frames in natural order.
                 * Why:        S087 P0 impl. §11 F3: `continue` skipped the
                 *             advance, so the same file was picked forever and
                 *             the modal install hung with audio suspended.
                 * Affiliates: filesystem_installPick(); WAVETABLE_MAX_FRAMES.
                 */
                count++;
            }
        } else if (verdict == FS_TABLE_FILE_SKIP) {
            FS_INSTALL_LOG('T', FS_INSTALL_T_PASS1_SKIP, count, 0u);
        } else {
            /* I/O, or mixed length/format/range: install nothing */
            FS_INSTALL_LOG('T', FS_INSTALL_T_PASS1_REFUSED, count, verdict);
            ok = 0u;
            break;
        }
        filesystem_installCopyName(fs_install_last[depth],
                                   FS_INSTALL_NAME_MAX,
                                   fs_install_best[depth]);
    }
    FS_INSTALL_LOG('T', FS_INSTALL_T_PASS1_DONE, count, frame_len);
    if (!ok || count == 0u)
        return 0u;

    storage_displayNameFromLfn(name, display_name, 0u);
    if (!sampleInstall_beginWavetable(name, frame_len, count, &first.fmt)) {
        FS_INSTALL_LOG('T', FS_INSTALL_T_BEGIN_REFUSED, count, frame_len);
        return 0u;
    }
    fs_install_last[depth][0] = '\0';
    {
        uint8_t written = 0u;
        uint8_t step __attribute__((unused)) = FS_INSTALL_STEP_FINISH;

        while (written < count) {
            afatfsFilePtr_t file;

            pick_ok = filesystem_installPick(dir, AFATFS_OBJECT_FILE, depth,
                                             fs_install_last[depth], &found);
            if (!pick_ok || !found) {
                step = FS_INSTALL_STEP_PICK;
                break;
            }
            verdict = filesystem_installTableFile(fs_install_best_short[depth],
                                                  &first, frame_len, &wav);
            if (verdict == FS_TABLE_FILE_SKIP) {
                /*
                 * Skip what pass 1 skipped (S107).
                 *
                 * What: a file that is not a usable WAV advances the "last"
                 * name and is not written, exactly as in pass 1.
                 * Why: pass 1 did not count it, so written can still reach
                 * count; ending here dropped the table (the SD_CARD_WT
                 * ac_choir/ac_strings failure).
                 */
                FS_INSTALL_LOG('T', FS_INSTALL_T_FRAME_SKIPPED, written, 0u);
                filesystem_installCopyName(fs_install_last[depth],
                                           FS_INSTALL_NAME_MAX,
                                           fs_install_best[depth]);
                continue;
            }
            if (verdict != FS_TABLE_FILE_TAKE) {
                step = (verdict == FS_TABLE_FILE_IO) ? FS_INSTALL_STEP_PARSE_IO
                                                     : FS_INSTALL_STEP_CHANGED;
                break;
            }
            file = filesystem_blockOpen(fs_install_best_short[depth]);
            if (file == NULL) {
                step = FS_INSTALL_STEP_OPEN;
                break;
            }
            if (!filesystem_installFrames(file, wav.data_offset, frame_len,
                                          wav.fmt.block_align,
                                          SAMPLE_INSTALL_KIND_WAVETABLE)) {
                (void)filesystem_blockClose(file);
                step = FS_INSTALL_STEP_STREAM;
                break;
            }
            (void)filesystem_blockClose(file);
            FS_INSTALL_LOG('T', FS_INSTALL_T_FRAME_WRITTEN, written, 0u);
            filesystem_installCopyName(fs_install_last[depth],
                                       FS_INSTALL_NAME_MAX,
                                       fs_install_best[depth]);
            written++;
        }
        if (written != count || !sampleInstall_finishWavetable()) {
            FS_INSTALL_LOG('T', FS_INSTALL_T_ABORT, written, step);
            sampleInstall_abortItem();
            return 0u;
        }
    }
    FS_INSTALL_LOG('T', FS_INSTALL_T_INSTALLED, count, frame_len);
    return 1u;
}
```

Behaviour check against the old function, pass 1:
- a parse refusal or `block_align` 0 was skipped and still is (`SKIP`);
- out of range or mixed length/format refused the table and still does (`MISMATCH`);
- **change (D5):** a parse I/O failure used to be skipped and now refuses the table
  (`IO`);
- the frame cap is unchanged.

Pass 2:
- **change (S3):** a `SKIP` file is stepped over instead of ending the pass;
- **change (D5):** an I/O failure aborts the table, as it effectively did before;
- `MISMATCH` aborts, which can only happen if the file changed after pass 1;
- open, stream and finish failures are unchanged.

### 6.7 **Modify** — the two folder walkers: dump, directory record, item sync

**(a)** `filesystem_installSampleFolder()`, **add** after lines 25782–25783

Anchor: `if (!filesystem_blockChdir(dir))` / `return;` followed by
`fs_install_last[depth][0] = '\0';` (in `filesystem_installSampleFolder`).

```c
    /* S107 DEV trace: the folder was entered; dump its raw entries before the
     * first pick (filesystem_installLogDump()). */
    FS_INSTALL_LOG('D', 's', depth, 0u);
    FS_INSTALL_LOG_DUMP(dir);
```

**(b)** `filesystem_installSampleFolder()`, **modify** lines 25790–25791

Anchor: `(void)filesystem_installSampleFile(fs_install_best_short[depth],` /
`fs_install_best[depth]);`

Replace with:

```c
        (void)filesystem_installSampleFile(fs_install_best_short[depth],
                                           fs_install_best[depth]);
        FS_INSTALL_LOG_SYNC();   /* S107: the item's records reach the card */
```

**(c)** `filesystem_installWavetableFolder()`, **add** after lines 25839–25840

Anchor: `if (!filesystem_blockChdir(dir))` / `return;` followed by
`filesystem_installCopyName(name, sizeof(name), display_name);`

```c
    /* S107 DEV trace: the folder was entered; dump its raw entries before the
     * table's first pick (filesystem_installLogDump()). */
    FS_INSTALL_LOG('D', 'w', depth, 0u);
    FS_INSTALL_LOG_DUMP(dir);
```

**(d)** `filesystem_installWavetableFolder()`, **modify** line 25842

Anchor: `(void)filesystem_installWavetableHere(dir, name, depth);`

Replace with:

```c
    (void)filesystem_installWavetableHere(dir, name, depth);
    FS_INSTALL_LOG_SYNC();   /* S107: the table's records reach the card */
```

### 6.8 **Modify** `filesystem_installUserContentBlocking()` — open, header, close

**(a)** Comment block, line 25879. Anchor:
` * Outputs:    catalogue v3; counts for the result screen; 1 on success.`

Replace with:

```c
 * Outputs:    catalogue v3; counts for the result screen; 1 on success.
 *             S107 DEV: root smpload.bin, the install trace (opened before
 *             sampleInstall_begin(), closed before the name cache is
 *             returned; record table above filesystem_installLogWrite()).
```

**(b)** **Modify** lines 25923–25925. Anchor: `current_op = FS_INTERNAL_OP_NONE;` /
(blank) / `sampleInstall_begin();` (the first occurrence inside this function).

Replace with:

```c
    current_op = FS_INTERNAL_OP_NONE;

#if DEV_MODE_LOGGING
    /*
     * Start the install trace (S107).
     *
     * What: opens root smpload.bin in the borrowed (just cleared) name-cache
     * tail state, then records 'H' (log version, catalogue version, sample
     * flash free after the erase).
     * Why: the erase and every walker step are then inside the log; the
     * name cache is borrowed above, so the log state exists from here until
     * filesystem_installLogClose() below.
     * Inputs: cwd = root (idle facade; "samples" below opens relative to it
     * too). Outputs: the open log, or none (the install is unaffected).
     */
    filesystem_installLogOpen();
#endif
    sampleInstall_begin();
    FS_INSTALL_LOG('H', FS_INSTALL_LOG_VERSION, SAMPLE_CATALOGUE_VERSION,
                   sampleInstall_bytesFree());
```

**(c)** **Modify** lines 25939–25942. Anchor: `if (!sampleInstall_commit())` / `ok = 0u;` /
`/* S093 P8: return the name cache (cleared, domain NONE) */` /
`filesystem_returnNameCacheScratch();`

Replace with:

```c
    if (!sampleInstall_commit())
        ok = 0u;
#if DEV_MODE_LOGGING
    /* S107: 'C' and 'E', then close and drain smpload.bin while the name
     * cache (which holds the log state) is still borrowed. */
    filesystem_installLogClose(ok);
#endif
    /* S093 P8: return the name cache (cleared, domain NONE) */
    filesystem_returnNameCacheScratch();
```

---

## 7. S8 — 2 s hold on the existing result screen (`Core/Menu/menu.c`)

**R1 change (A12, adopted).** The first draft added two
variables and a release branch in `menu_pollPresetStatus()`. Compiled, that costs
**136 B** of flash (the 8.8 KB `menu_pollPresetStatus()` alone grows by 112 B, mostly
LTO register churn) against the ≤ 64 B target. The stale-settings warning already holds
the screen in exactly this way: 2,000 ms, `menu_storageBusy` set, then clear it and
`menu_repaintAll()` (`menu.c:19745–19753`). Its two variables have no other readers or
writers (`menu.c:211–212`, `514–515`, `19745–19747`). Starting that hold from the sample
modal costs **32 B** (measured) and **0 B RAM**. The stale-warning code and its variables
are not changed, not even renamed. The 3 B RAM approval is then unused.

### 7.1 **Modify** lines 1206–1208 — end of `menu_loadSamplesModal()`

Anchor: `lcd_string(counts);` / `}` / `}` (the end of `menu_loadSamplesModal()`, directly
before the `/* ----` "Parameter storage" banner).

Replace with:

```c
        lcd_string(counts);
    }
    /*
     * Hold the result screen for 2 s (S107).
     *
     * What: starts the stale-settings warning's timed hold over this screen:
     * menu_storageBusy holds input off, and menu_pollPresetStatus() returns
     * before its pending-repaint path until MENU_STALE_WARNING_MS (2,000 ms)
     * has passed, then clears menu_storageBusy and repaints the Load page.
     * Why: menu_finishLoadSaveCommand() / menu_resetSaveParameters() above
     * already repainted, or queued a repaint of, the Load page; without the
     * hold it replaced this screen at once. The hold is shared rather than
     * duplicated: same length, same release, no new RAM, and the stale path
     * is unchanged (a second copy of the branch cost 136 B of flash). The
     * screen text is unchanged. No busy-wait: the main loop, LEDs, audio and
     * the filesystem facade keep running.
     * Inputs: time_sysTick. Outputs: menu_storageBusy = 1,
     * menu_staleWarningActive = 1, menu_staleWarningStart.
     * Affiliates: menu_pollPresetStatus() (the stale-warning release branch),
     * menu_showStaleSettingsWarning() (the other starter of the same hold).
     */
    menu_storageBusy = 1u;
    menu_staleWarningActive = 1u;
    menu_staleWarningStart = time_sysTick;
}
```

### 7.2 **Add** a comment above line 211 (no code change)

Anchor: `static uint8_t menu_staleWarningActive = 0;`

Insert directly before it:

```c
/* Timed 2 s overlay hold: the stale-settings warning and, since S107, the
 * Load:[Samples] result screen (menu_loadSamplesModal()) start it;
 * menu_pollPresetStatus() releases it. */
```

## 8. S9 — the decoder (`tools/smpload_decode.py`, new file)

```python
#!/usr/bin/env python3
"""
Decode smpload.bin, the DEV sample-install trace (S107).

What: reads the binary trace that a DEV_MODE_LOGGING build writes to the card
root during Load:[Samples] and prints one line per record, with every code
named:
  - 'R' records (raw 32-byte FAT directory entries, one run per folder the
    installer entered) are printed as a table. VFAT long-name chains are
    rebuilt and judged by the firmware's own rules (asyncfatfs.c
    afatfs_objectScanAppendLfn() and the final checksum test in
    afatfs_findNextObject()), and each entry shows the display name the
    firmware resolves and whether the host-metadata filter hides it.
  - 'P' (pick) records are resolved to the picked entry's names by
    (sector, index).
  - 'W', 'S', 'T' records show the parse reason, sample step and table event.
Why: the device writes only fixed binary records (no text formatting in
firmware, user R3); all naming lives here.

Record format (filesystem.c, the comment above filesystem_installLogWrite()):
8-byte header, little-endian: kind (u8), code (u8), a (u16), b (u32); kind
'R' is followed by 32 raw directory-entry bytes. The file is truncated by each
install. A cleanly closed log has its exact size and ends with 'E'. A log cut
short by a hang or power loss keeps the open file's cluster-rounded size, and
the bytes after its last record are stale: an old cache sector, or the
previous install's log, 'E' included. Every 'Y' (sync) record carries a
sequence number and the install's nonce, so decoding stops at a 'Y' from
another install or out of sequence, at an unknown kind, or at an all-zero
header, and records after the last good 'Y' are flagged as unconfirmed.
An empty file means the install ran without a trace (a file slot was
already in use when it started).

Inputs: argv[1] = path to smpload.bin (read only).
Output: the decoded listing on stdout. Exit 0 when the 'E' end record is
present, 1 when it is missing, 2 on bad usage.
Keep in step with filesystem.c: FS_WAV_*, FS_INSTALL_S_*, FS_INSTALL_T_*,
FS_INSTALL_STEP_*, FS_TABLE_FILE_*, and fat_standard.c
fat_isHostMetadataName().
Standard library only.
"""
import struct
import sys

HEADER = struct.Struct('<BBHI')
RAW_BYTES = 32
LFN_OFFSETS = (1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30)
LFN_ENTRY_MAX = 4      # AFATFS_LONG_FILENAME_ENTRY_MAX
LFN_NAME_MAX = 48      # AFATFS_LONG_FILENAME_MAX

WAV_REASONS = {
    0x00: 'ok', 0x01: 'I/O: open failed', 0x02: 'I/O: filesystem not ready',
    0x10: 'under 12 bytes', 0x11: 'no RIFF/WAVE', 0x12: 'chunk past end',
    0x13: 'fmt chunk too short', 0x14: 'fmt chunk truncated',
    0x15: 'fmt rejected', 0x16: 'no fmt chunk', 0x17: 'no data chunk',
}
SAMPLE_STEPS = {
    0: 'installed', 1: 'skipped: parse', 2: 'skipped: no frames',
    3: 'skipped: begin refused', 4: 'failed: open', 5: 'failed: stream',
    6: 'failed: finish',
}
TABLE_VERDICTS = {0: 'take', 1: 'skip', 2: 'I/O', 3: 'mixed length/format/range'}
ABORT_STEPS = {
    1: 'pick', 2: 'parse I/O', 3: 'file changed since pass 1', 4: 'open',
    5: 'stream', 6: 'finish',
}

HOST_PREFIXES = ('._', '.trash-', 'com.apple.', '.com.apple.')
HOST_EXACT = {
    '.ds_store', '.spotlight-v100', '.fseventsd', '.trashes',
    '.temporaryitems', '.apdisk', '.volumeicon.icns', '__macosx',
    'system volume information', '$recycle.bin', 'thumbs.db', 'desktop.ini',
}


def host_hidden(name):
    low = name.lower()
    return low.startswith(HOST_PREFIXES) or low in HOST_EXACT


def lfn_checksum(sfn11):
    total = 0
    for byte in sfn11:
        total = (((total & 1) << 7) + (total >> 1) + byte) & 0xFF
    return total


def lfn_chars(raw):
    out = []
    for off in LFN_OFFSETS:
        ch = raw[off] | (raw[off + 1] << 8)
        if ch == 0x0000:
            break
        if ch == 0xFFFF:
            continue
        out.append(chr(ch) if ch < 0x80 else '_')
    return ''.join(out)


def lfn_shape_ok(raw):
    if raw[11] != 0x0F or raw[12] != 0 or raw[26] != 0 or raw[27] != 0:
        return False
    terminated = False
    for off in LFN_OFFSETS:
        ch = raw[off] | (raw[off + 1] << 8)
        if ch in (0x0000, 0xFFFF):
            terminated = True
        elif terminated:
            return False
    return True


def sfn_display(raw):
    """fat_convertFATStyleToFilename() + fat_applyFilenameCaseFlags()."""
    base = raw[0:8].decode('latin-1').replace(' ', '')
    ext = raw[8:11].decode('latin-1').split(' ')[0]
    if raw[12] & 0x08:
        base = base.lower()
    if raw[12] & 0x10:
        ext = ext.lower()
    return base + ('.' + ext if ext else '')


class Chain:
    def __init__(self):
        self.reset()

    def reset(self):
        self.valid = False
        self.malformed = False
        self.checksum = 0
        self.expected = 0
        self.count = 0
        self.parts = {}


def print_dir(entries, names):
    """Print one folder's raw entries; record SFN names by position."""
    chain = Chain()
    for index, sector, raw in entries:
        where = '[%d:%2d]' % (sector, index)
        first = raw[0]
        attrib = raw[11]
        if first == 0x00:
            print('  %s end of directory' % where)
            break
        if first == 0xE5:
            chain.reset()
            print('  %s deleted' % where)
            continue
        if (attrib & 0x0F) == 0x0F:
            seq = first & 0x1F
            note = ''
            if (seq == 0 or seq > LFN_ENTRY_MAX or (first & 0xA0)
                    or not lfn_shape_ok(raw)):
                chain.valid = False
                chain.malformed = True
                note = '  REJECTED (ordinal/shape)'
            elif first & 0x40:
                chain.reset()
                chain.valid = True
                chain.checksum = raw[13]
                chain.count = 1
                chain.expected = seq - 1
                chain.parts = {seq: lfn_chars(raw)}
            elif (not chain.valid or chain.expected != seq
                  or chain.checksum != raw[13]
                  or chain.count >= LFN_ENTRY_MAX):
                chain.valid = False
                chain.malformed = True
                note = '  REJECTED (out of sequence/checksum)'
            else:
                chain.parts[seq] = lfn_chars(raw)
                chain.count += 1
                chain.expected = seq - 1
            print("  %s LFN  ord=%02X cks=%02X '%s'%s"
                  % (where, first, raw[13], lfn_chars(raw), note))
            continue
        if attrib & 0x08:
            chain.reset()
            print('  %s volume label' % where)
            continue
        if attrib & 0x10 and raw[0:11] in (b'.          ', b'..         '):
            chain.reset()
            print('  %s %s' % (where, raw[0:2].decode('latin-1').strip()))
            continue
        sfn = sfn_display(raw)
        long_name = ''.join(chain.parts[k] for k in sorted(chain.parts))
        long_name = long_name[:LFN_NAME_MAX]
        sum_ok = chain.checksum == lfn_checksum(raw[0:11])
        if chain.malformed or (chain.valid and (chain.expected != 0
                                                or not sum_ok
                                                or long_name == '')):
            display, how = sfn, 'MALFORMED chain: SFN shown'
        elif chain.valid:
            display, how = long_name, 'LFN'
        else:
            display, how = sfn, 'SFN only'
        hidden = host_hidden(display)
        size = struct.unpack_from('<I', raw, 28)[0]
        cluster = (struct.unpack_from('<H', raw, 20)[0] << 16) | \
            struct.unpack_from('<H', raw, 26)[0]
        print("  %s %s sfn=%-12s attr=%02X nt=%02X size=%-8d clus=%-7d -> '%s' "
              '(%s%s)' % (where, 'DIR ' if attrib & 0x10 else 'FILE', sfn,
                          attrib, raw[12], size, cluster, display, how,
                          ', HIDDEN by host filter' if hidden else ''))
        names[(sector, index)] = (display, sfn)
        chain.reset()


def decode_table(code, a, b):
    if code == 1:
        return 'pass 1: file skipped (not a usable WAV), %d counted' % a
    if code == 2:
        return 'pass 1: table REFUSED (%s) after %d frames' % (
            TABLE_VERDICTS.get(b, b), a)
    if code == 3:
        return 'pass 1 done: %d frames of %d points' % (a, b)
    if code == 4:
        return 'begin REFUSED: %d frames of %d points (space, count or format)' % (a, b)
    if code == 5:
        return 'frame %d written' % a
    if code == 6:
        return 'pass 2: file skipped (not a usable WAV) before frame %d' % a
    if code == 7:
        return 'ABORT after %d frames: %s' % (a, ABORT_STEPS.get(b, b))
    if code == 8:
        return 'table INSTALLED: %d frames of %d points' % (a, b)
    return 'unknown table event %d (a=%d b=%d)' % (code, a, b)


def main(argv):
    if len(argv) != 2:
        print('usage: smpload_decode.py <smpload.bin>')
        return 2
    with open(argv[1], 'rb') as handle:
        data = handle.read()
    if not data:
        print('EMPTY LOG: this install ran without a trace '
              '(a file slot was already in use when it started)')
        return 1
    names = {}
    pending = None
    ended = False
    nonce = None
    syncs = 0
    offset = 0
    while offset + HEADER.size <= len(data):
        kind, code, a, b = HEADER.unpack_from(data, offset)
        if kind == 0 and code == 0 and a == 0 and b == 0:
            break
        if chr(kind) not in 'HDRPWSTYCE':
            print('?  unknown kind %02X at offset %d: stale bytes from here'
                  % (kind, offset))
            break
        offset += HEADER.size
        tag = chr(kind)
        if tag == 'R':
            if offset + RAW_BYTES > len(data):
                print('truncated R record')
                break
            if pending is None:
                pending = []
            pending.append((a, b, data[offset:offset + RAW_BYTES]))
            offset += RAW_BYTES
            continue
        if pending is not None:
            print_dir(pending, names)
            pending = None
        if tag == 'H':
            print('H  log v%d, catalogue v%d, sample flash free %d B' % (code, a, b))
        elif tag == 'D':
            print('D  entered %s folder, depth %d' % (
                'samples' if code == ord('s') else 'wavetables', a))
        elif tag == 'P':
            display, sfn = names.get((b, a), ('?', '?'))
            print("P  picked %s '%s' (sfn %s)%s%s  [%d:%d]" % (
                'folder' if code & 4 else 'file', display, sfn,
                ' long-name' if code & 1 else '',
                ' MALFORMED-LFN' if code & 2 else '', b, a))
        elif tag == 'W':
            if code == 0:
                print('W  parse ok: %d-bit, %d ch, data %d B' % (a & 0xFF, a >> 8, b))
            else:
                print('W  parse refused: %s' % WAV_REASONS.get(code, hex(code)))
        elif tag == 'S':
            print('S  sample %s (flash free %d B)' % (SAMPLE_STEPS.get(code, code), b))
        elif tag == 'T':
            print('T  ' + decode_table(code, a, b))
        elif tag == 'Y':
            if nonce is None and a == 1:
                nonce = b
            if b != nonce or a != syncs + 1:
                print('Y  sync record %d from another install or out of order: '
                      'stale bytes from here' % a)
                break
            syncs = a
            print('Y  sync point %d (on the card up to here)' % a)
        elif tag == 'C':
            print('C  commit %s: %d samples, %d wavetables' % (
                'ok' if code else 'FAILED', a, b))
        elif tag == 'E':
            print('E  end of install')
            ended = True
            break
    if pending is not None:
        print_dir(pending, names)
    if not ended:
        print('NO END RECORD: the install did not finish, or the log stopped. '
              'Lines after sync point %d are unconfirmed and may be stale.'
              % syncs)
    return 0 if ended else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
```

---

## 9. What each change leaves untouched (review list)

- `filesystem_blockOpenMode()`, `filesystem_blockRead()` and every other blocking helper:
  unchanged.
- `afatfs_renameObjectContinue()` / `afatfs_removeObjectsContinue()`: keep the filtered
  `afatfs_findNextObject()`. Their raw alias-collision check (`asyncfatfs.c:5590`)
  already sees everything.
- `afatfsObjectFinder_t`, `afatfsObjectInfo_t`, `fs_list_cache_name`, `sample_io_buf`:
  no size or layout change.
- The result screen text (`menu.c:1184–1205`), `menu_finishLoadSaveCommand()`, and the
  stale-warning branch and its variables: unchanged (A12 only starts the same hold).
- `SampleInstall.c` / `SampleMemory.c`: unchanged.
- The release build (`DEV_MODE_LOGGING 0`): it has the S1–S5 filter, S3 + D5 and the S8
  hold. It has no trace state, file, handle or code; the `step` locals are set but
  unused (marked `unused`) and the compiler drops them.

---

## 10. Measurements and checks

R1 compiled the whole schedule (first-draft S8, then A12) in a scratch copy of the tree:
`arm-none-eabi-gcc` 14.2.rel1, `make -j all`, the same Makefile. Flash is
`link_budget.py`'s figure. Step groups were measured by building partial copies, so a
few tens of bytes of LTO noise sit in each row. The implementation still records its own
row per step.

| Build | Flash (B) | Delta | Target | `.bss` | Notes |
|---|---|---|---|---|---|
| baseline `a5cef9ee`, DEV | 731,780 | — | — | — | headroom 21,884; matches MEMORY.md |
| S1 + S2/S5 + S4 (S6 is host only) | 732,196 | +416 | a few hundred | 0 | predicate 108 B + name strings; `afatfs_findNextObjectPolicy()` 660 B + 38 B wrapper (was 686 B) |
| + S3 + D5 (release build, no S8) | — | about +168 | tens of bytes plus S3 | 0 | release `filesystem_parseWavReason()` 508 B (was 436), `filesystem_installTableFile()` 84 B |
| + S7, DEV (no S8) | 733,324 | about +960 for S7 | ≤ 1,000 (R1-F) | 0 | within |
| + S8 first draft | 733,460 | +136 | ≤ 64 | +3 B variables (link: −4 net, padding) | over; replaced by A12 |
| + S8 A12 (schedule as now written) | **733,356** | +32 | ≤ 64 | 0 (link −8 net, padding) | **headroom 20,308 B**; re-applied from this file to a fresh copy and rebuilt: same figure |
| A12, S7 without per-file `T` records | about 733,284 | −72 | — | 0 | trim option, not needed after R1-F |
| release (`DEV_MODE_LOGGING 0`), first-draft S8 | 715,892 | +744 over release baseline 715,148 | S7 = 0 | 0 | builds clean, no S7 code |

Other R1 results:
- No new compiler or linker warnings: the warning set of the patched build equals the
  baseline's (20 pre-existing lines). ITCM unchanged at 15,424 B.
- `make -C tools/dsp_test host_metadata`: HM-1..HM-4 pass; break 1 caught (29 HM-1
  failures); break 2 caught (7 HM-3 failures). The break-2 build prints one harmless
  `-Wunused-variable` warning for `nprefix`, which the `sed` makes unused.
- `make -C tools/dsp_test -k all`: no failure beyond the two known ones (§10a).

Still to record during implementation: a row per step, `link_budget.py` after each
step; hot-body and loop gates unchanged (no DSP, TIM3 or mixer source touched).

Device test: P1 §8, tests 1–10.

---

## 10a. Checks done before hand-over

**First draft (Windows, no compiler):** the break `sed` scripts were checked against the
predicate text; a Python port of §2.2 passed HM-1..HM-4; the decoder ran on a synthetic
log.

**R1 (macOS, full toolchain, 2026-12-01).** Every code block in this file was applied to
a `git archive HEAD` copy in the scratchpad by its anchor text (each anchor matched
exactly once), and compiled. The repository was not touched.
- Firmware: DEV and release builds link with no errors and no new warnings (§10).
- Host test and both breaks: as §10.
- Host suite (`make -C tools/dsp_test -k all`): only the two known failures,
  `voice_control` (14 FAIL lines) and `alkaline` AL-OD0 (golden file missing).
  `host_metadata` runs inside `all` and passes with both breaks caught.
- Decoder (§8, as amended): run on five synthetic logs. Clean log: VFAT chains, the
  hidden well-formed `._choir_00.wav`, the malformed chain shown as `_CHOIR~2.WAV`, case
  bits, and `P` joins all decode; it ends at `E` with exit 0. Cut short with zero bytes:
  stops at the zero header and reports "unconfirmed after sync point 2" (exit 1). Cut
  short with an older install's `Y`, `C` and `E` behind it: stops at the foreign `Y`
  and does not report the old `E` (exit 1). Cut short with junk: stops at the unknown
  kind. Empty file: "EMPTY LOG". No argument: usage, exit 2.
- Not checkable here (device only): the re-seek releasing the log's sector on the card
  (test 10), and the open-handle guard.

## 11. Statements this makes out of date (for the user)

As P1 §9, plus:
- `FILESYSTEM_SPEC.md` `Load:[Samples]` section: the reason codes, the shared table-file
  verdicts, and the `smpload.bin` record table in §6.1 of this schedule;
- `DEV_MODES.md`: the six install-log functions, the §0 exception, the `Y` sync record
  and the rule that an empty `smpload.bin` means "no trace this time";
- P1 D1 as amended by A1 (the `com.apple.` prefixes);
- `MENU_UI_SPEC.md`: the Load:[Samples] result screen uses the stale-settings warning's
  2 s hold (A12);
- `ASYNCFATFS_REFERENCE.md` (optional): an open file's partly written sector stays locked
  and is not flushed by `afatfs_flush()` until the cursor leaves it, a seek, or close; a
  sector written from its start is not zero-filled; `AFATFS_SEEK_CUR` forward passes an
  absolute offset to `afatfs_fseekInternal()` (no caller today).

## 12. Implementation log (2026-12-01)

Implemented on the toolchain machine against `f52a2c4a`. Every code block in §2–§8 was
inserted from this file's own text (verified by substring match afterwards), so the
comment blocks and code are the schedule's, not a retyping. Builds: `make all` after
each step, `make img` at the end, `make -C tools/dsp_test` for S6 and the full suite.

### 12.1 Flash, per step (DEV image, `link_budget.py`)

| Step | Flash (B) | Delta | Target | Notes |
|---|---|---|---|---|
| baseline | 731,780 | — | — | headroom 21,884, matches P1 §7 |
| S1 predicate | 731,780 | 0 | — | unused at this point, LTO drops it |
| + S2/S5 (iterator policy) | 732,172 | +392 | — | policy body + wrapper + `.h` comment |
| + S4 (raw Scene scan) | 732,196 | +24 | — | +416 cumulative, matches R1 §10 exactly |
| + S3/D5/S7 (installer, DEV) | 733,324 | +1,128 | S7 ≤ 1,000 | S3/D5 ≈168, S7 ≈960; matches §10 |
| + S8 (A12 hold) | **733,356** | +32 | ≤ 64 | **matches §10; headroom 20,308 B** |
| release, `DEV_MODE_LOGGING 0` | 715,732 | — | S7 = 0 | builds clean, no trace code |

### 12.2 Host checks

- `make -C tools/dsp_test host_metadata`: HM-1..HM-4 pass; break 1 caught (HM-1 fails);
  break 2 caught (HM-3 fails, one expected `nprefix` unused-variable warning).
- `make -C tools/dsp_test -k all`: only the two known failures remain —
  `voice_control` (14 FAIL lines) and `alkaline` AL-OD0 (golden file missing).
- `tools/smpload_decode.py`: prints usage (exit 2) with no argument; on synthetic logs,
  a clean log ends at `E` (exit 0), an empty file reports EMPTY LOG, a zero header and a
  truncated tail report "no end record" with the last confirmed sync point, and a
  foreign/out-of-sequence `Y` stops decoding (all exit 1). An LFN + SFN directory dump
  resolves to its display name and is marked hidden by the host filter.

### 12.3 Notes

- The DEV build inserts the §6.1 block before the WAV chunk walker; `filesystem.c`
  therefore carries S3/D5/S7 together, as §6 intends. Release compiles the whole trace to
  nothing (macros discard arguments unevaluated); the release build above proves it.
- Two stale `filesystem_parseWav()` comment references (the `fs_install_wav_t` struct's
  Accessors line and `filesystem_installUserContentBlocking()`'s Affiliates line) were
  renamed to `filesystem_parseWavReason()` with the D5 rename; code references are all
  converted (no old symbol remains).
- Generated host artifacts under `tools/dsp_test/build/` (break copies, extracted
  fragments) were refreshed by running the suite; they are outputs, not source edits.
- Device gate (P1 §8, tests 1–10) is still required; nothing here was run on hardware.

### 12.4 Independent check of the implementation (2026-12-01)

Done by a second session on the toolchain machine, against the working tree on
`f52a2c4a` with the S107 edits uncommitted. The tree was copied to the scratchpad, so no
build or test output was written into the repository.

- **Code against the schedule.** Each changed or new file was diffed against a copy of
  the tree built from this schedule's own code blocks (§10a). The code is identical.
  The only differences are:
  - the two comment renames in §12.3 (`fs_install_wav_t` Accessors line;
    `filesystem_installUserContentBlocking()` Affiliates line), which are correct;
  - whitespace only. In `filesystem.c` the §6.1 block starts directly after the closing
    `}` of the LFN helper, with no blank line before its `/*`, and leaves two blank lines
    after its `#endif`. That is cosmetic; moving one blank line up restores the file's
    usual spacing. `asyncfatfs.c` has no stray blank line before the public wrapper,
    which is tidier than the reference copy.
- **Firmware builds.** Both builds link, and neither adds a warning (the warning set
  equals each baseline's):
  - DEV image: **733,356 B**, headroom 20,308 B. ITCM is 15,424 B, unchanged.
  - Release (`DEV_MODE_LOGGING 0`): 715,772 B. It contains no `filesystem_installLog*`
    symbol (the DEV image has four, the others being inlined).
- **Release row in §12.1.** The row reads 715,732 B. That is the release figure
  *without* S8 (R1 measured 715,732 B for that build). With S8, as now in the tree, the
  release image is 715,772 B: +624 B over the release baseline of 715,148 B.
- **Image.** `make img` on the copy produced a `LXRV2_lxr02.img` that is byte-identical
  to `build/LXRV2_lxr02.img` in the working tree (733,372 B). The image to be flashed
  matches this source.
- **Host tests.**
  - `make -C tools/dsp_test -k all`: only the two known failures remain, `voice_control`
    (14) and `alkaline` AL-OD0 (golden file missing).
  - `host_metadata`: HM-1..HM-4 pass, and both break builds are caught.
- **Decoder.** `tools/smpload_decode.py` is identical to §8. On R1's five synthetic logs:
  - clean log: ends at `E`, exit 0;
  - zero tail, foreign `Y`, junk tail: each stops at the stale bytes and reports "no end
    record" after sync point 2, exit 1;
  - empty file: reports EMPTY LOG, exit 1;
  - no argument: prints usage, exit 2.
- **Working-tree contents to note before the commit.**
  - `tools/dsp_test/build/break_replaced/Core/Hardware/SD/filesystem.c` is tracked in
    git and was regenerated by the host suite. It is a copy of `filesystem.c` (+791
    lines), not a source edit.
  - The new `tools/dsp_test/build/` outputs (`break_hm1/`, `break_hm2/`,
    `gen/hm_func.c`, the three `host_metadata*` binaries) are untracked and are
    regenerated by `make`.
  - Committing these is the user's choice. Under the S093 rule, nothing in `build/` is
    needed.
- **Still open:** the device gate (P1 §8, tests 1–10). Nothing has run on hardware. Two
  behaviours can only be checked there:
  - the re-seek writing the log's last sector to the card (test 10);
  - the open-handle guard leaving an empty `smpload.bin` when a slot is already held.
