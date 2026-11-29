# S107 P1 — Sample install fix and host-metadata filtering: plan

**Date:** 2026-11-29. **Branch:** `dev-ph7-alkaline`. **Base:** the working tree on this
date (HEAD `adfdb720` plus uncommitted edits, including `filesystem.c` and
`storageTypes.c`). Line numbers are for that tree; each entry also gives a text anchor.
**Status:** plan. No source is changed by this document. Decisions D1–D3 (§4) need an
answer before implementation.

---

## 1. Problem

On the `SD_CARD_WT` card, `Load:[Samples]` installs the five `ak_*` wavetable folders
but not `ac_choir` or `ac_strings`. The request is to fix this, and to make sure no
hidden file written by a host operating system (macOS `._*`, `com.*` and the like) can
interfere with any product filesystem operation, anywhere on the card.

## 2. What the tree shows (checked)

### 2.1 The `._*` filter exists, and the installer already goes through it

- `afatfs_findNextObject()` (`asyncfatfs.c:2922`) skips every object whose resolved
  display name begins with `._` (anchor `object->id.displayName[1] == '_'`, line 3059).
  It was added in S060 (commit `d2881d4f`).
- The sample/wavetable walker selects every file and folder through
  `filesystem_installPick()` (`filesystem.c:25479`), which calls
  `afatfs_findNextObject()`. So sample load was **not** left out of the `._` filter.
  The earlier diagnosis in this session ("the installer lacks the filter") was wrong.

### 2.2 What is different about the two failing folders

Taken from the local copy `SD_CARD_WT/wavetables/`:

| | `ac_choir`, `ac_strings` | `ak_*` (work) |
|---|---|---|
| Files | 32 × `choir_NN.wav` / `cello_NN.wav` | 8–18 × `AKWF_*.wav` |
| Format | mono 16-bit 44.1 kHz, `fmt ` + `data` only | same, plus `smpl` + `acid` |
| Frame length | 1,024 points (2,092 B files) | 600 points |
| File names | fit 8.3, all lower case (SFN + case bits, no LFN) | LFN |
| Extended attributes | `com.apple.quarantine` on every file and both folders | none |

Each difference except the last has been checked against the code and is handled
correctly:
- **Frames:** the 1,024-point row is copied as it is (`sampleInstall_writeRow()`), and
  32 frames is under `WAVETABLE_MAX_FRAMES` (128).
- **Space:** 2 × 64 KB fits. Samples take ≈ 701 KB of the 1,302,528 B region.
- **Format:** the files are `fmt ` + `data` and end exactly at the data chunk, the same
  as every sample in `samples/`, which install.
- **Names:** lower-case 8.3 names (`kick_01.wav`) already install from `samples/`.

The extended attributes are the only difference left. When macOS copies such a file
to a FAT card it writes a hidden AppleDouble companion, `._choir_00.wav`, holding the
attributes. A Finder copy back to a Mac disk folds those companions into attributes
again, which is why the local copy shows `@` and no `._` files.

### 2.3 The weak point in the wavetable walker

`filesystem_installWavetableHere()` (`filesystem.c:25637`) reads a folder in two passes:

1. **Counting pass.** A `.wav` that fails `filesystem_parseWav()` is skipped: it is not
   counted, and the walk moves on.
2. **Writing pass.** A `.wav` that fails `filesystem_parseWav()` **ends the pass**
   (anchor `if (!filesystem_parseWav(fs_install_best_short[depth],`, line 25717).
   Then `written != count`, `sampleInstall_abortItem()` runs, and the whole table is
   dropped. Nothing is shown to the user.

So any `.wav`-named file the counting pass skips makes the writing pass drop the whole
table, as soon as that file sorts before the last real frame. The sample walker doesn't
have this weakness: each file is its own item, and a bad one skips only itself.

### 2.4 How an AppleDouble file can still get through

The `._` test checks the *display name*. When a file's long-name (VFAT) chain is
missing or fails its checks, the display name falls back to the 8.3 alias (the
`lfnMalformed` branch and the plain-SFN branch in `afatfs_findNextObject()`). For
`._choir_00.wav` that alias has the form `_CHOIR~1.WAV`: it passes the `._` test,
passes `filesystem_isWavName()`, fails `filesystem_parseWav()`, and sorts before
`choir_00.wav` (`_` 0x5F < `c` 0x63). That gives exactly the reported symptom. It is a
hypothesis, not proven; §3 checks it on the card.

### 2.5 Other places where host files can interfere (checked)

1. **Delete leaves hidden files' clusters allocated.** `afatfs_deleteTreeContinue()`
   (`asyncfatfs.c:7446`, `case AFATFS_DELETE_TREE_SCAN:` line 7523) walks the tree
   through the same filtered `afatfs_findNextObject()`. A `._*` entry inside a folder
   being deleted is never visited, so the directory looks empty and is retired, while
   the hidden file's cluster chain stays allocated in the FAT. Each Delete or replace of
   a Kit/Scene/Bank folder that holds AppleDouble files leaks card space. Its one caller
   is `filesystem_deleteSlotDirectory_tick()` (call `afatfs_deleteTree(`, line 19934).
   Hiding a host file must not hide it from deletion.
2. **One raw directory scan skips the filter.** `filesystem_scanScenes_tick()`
   (`filesystem.c:23443`) reads `/Scene` with raw `afatfs_findNext()` and its own LFN
   helper (`filesystem_dirLfnAppendEntry()`), not `afatfs_findNextObject()`. It records
   directories only, through `filesystem_recordSceneDirectory()`, which accepts only
   `NNN Name` or a `NNN…` alias. So it is safe today because of the parser, not the
   filter.
3. **Product files start with `.` too:** `.hcindex`, `.hcnames`, `.hcnamtmp`, `.hcprms1`,
   `.hcprms2`, `.pat00a`…`.pat15b`, `.hctmp.<ext>`. Hiding every dot-name is not an
   option. The rule must list the host names it hides.

### 2.6 Rule now in force that this plan changes

`ASYNCFATFS_REFERENCE.md` §"Do not" says: *"Extend the asyncfatfs hidden-object policy
beyond the narrow macOS AppleDouble `._*` filter without a separately justified
on-media rule."* This plan is that justification. Host systems write known names onto
user cards (§4, D1/D2). The product never creates those names, so hiding them from
product scanners cannot hide product data. Destructive traversal still sees them
(§5, S5).

## 3. Step 0 — check on the card (user, before any code)

With the card mounted on the Mac:

```
ls -la /Volumes/<card>/wavetables/ac_choir | head
ls -la /Volumes/<card>/wavetables | head
find /Volumes/<card> \( -name '._*' -o -name 'com.*' -o -name '.com.*' \) | head -40
```

Also note the `Load:[Samples]` result screen: `W007` means both tables did install
and the fault is in the list display; `W005` means they did not.

| Card shows | Meaning | Plan |
|---|---|---|
| `._choir_*.wav` present, `W005` | §2.3 confirmed | S1–S6 as written |
| no `._` files, `W005` | cause is not a host file | S3 still applies (it removes the weak point); open a separate investigation of pass-2 `open`/`read` failures before S1 |
| `W007` | tables installed | investigate the wave list (`menu_formatWaveCell()`) instead; S1–S6 still apply as hardening |

`find` output also settles D1: it shows which `com.*` names actually appear.

## 4. Decisions for the user

**D1 — the `com.*` rule.** A plain `com.*` prefix would hide product files: an
Instrument saved as `com` is `com.drm`, and a sample `com.wav` is legal. Recommended:
hide a name when it starts with `com.` or `.com.` **and** has at least two more
dot-separated parts (reverse-DNS form, e.g. `com.apple.quarantine`,
`.com.apple.timemachine.donotpresent`). `com.drm` / `com.wav` stay visible.

**D2 — other host names.** Recommended: hide these exact names, case-insensitively,
anywhere on the card:

- macOS: `.DS_Store`, `.Spotlight-V100`, `.fseventsd`, `.Trashes`, `.TemporaryItems`,
  `.apdisk`, `.VolumeIcon.icns`, `__MACOSX` (zip extraction)
- Windows: `System Volume Information`, `$RECYCLE.BIN`, `Thumbs.db`, `desktop.ini`
- Linux desktops: `.Trash-*` (prefix)

None is a product name (checked against the dot-name literals in `Core/`). The
alternative is `._*` plus D1 only, which is the minimum the request names.

**D3 — what Delete does with host files.** Recommended: when a product folder is
deleted, delete the host files inside it too (S5), so its clusters are freed. The
alternative, refusing to delete a folder that holds hidden files, would block Kit,
Scene and Bank replacement on any Mac-touched card.

## 5. Changes

Order: S1 → S2 → S3 → S4 → S5 → S6. Build (`make all && make img`) and host tests
(`make -C tools/dsp_test all`) after each.

**S1 — one predicate.** Add `uint8_t fat_isHostMetadataName(const char *name)` to
`fat_standard.c` / `fat_standard.h`. It is pure and needs only `<ctype.h>`, which is
already included. It returns 1 for `._*`, the D1 form, and the D2 list (whatever is
decided); otherwise 0. It goes in `fat_standard.c` because `asyncfatfs.c` already
includes `fat_standard.h`, while `storageTypes` sits above asyncfatfs and must not be
pulled down into it.

**S2 — use it in the object iterator.** In `afatfs_findNextObject()`, replace the
two-character `._` test with `fat_isHostMetadataName(object->id.displayName)`. Also
apply it to `object->id.shortName` when the display name came from the SFN fallback
(the `lfnMalformed` / no-LFN branches). The 8.3 alias of a host name can't always be
recognised (`_CHOIR~1.WAV`), so S3 remains the guarantee for the installer. Every
product scanner in §6 then gets the wider filter with no change of its own.

**S3 — the wavetable writing pass skips what the counting pass skipped.** In
`filesystem_installWavetableHere()`:
- Move the counting pass's acceptance test into one static helper used by both passes.
  The test is: parse OK, `block_align != 0`, frame count equals `frame_len`, bits and
  channels equal the first frame's.
- In the writing pass, a file that fails the helper advances `fs_install_last[depth]`
  and continues, as in the counting pass.
- The writing pass ends early only on a pick, open or read failure (I/O), which still
  aborts the item.
- A folder whose files disagree (mixed length or format) is still refused in the
  counting pass, as today.

This fixes the symptom whatever Step 0 shows about host files.

**S4 — the raw Scene scan.** In `filesystem_scanScenes_tick()` (anchor
`display_name = op_lfn_valid ? op_lfn_name : short_name;`, line 23515), skip the
directory when `fat_isHostMetadataName(display_name)` is true. This brings the one
raw scan under the same rule. Converting it to `afatfs_findNextObject()` is out of
scope.

**S5 — delete sees everything.** Split the iterator. A static
`afatfs_findNextObjectPolicy(directory, finder, object, uint8_t hideHost)` carries the
present body. `afatfs_findNextObject()` calls it with 1. `afatfs_deleteTreeContinue()`
calls it with 0 in its SCAN phase, so host files inside a deleted product folder are
freed like any child (D3). It uses no per-finder field, so `afatfsObjectFinder_t` is
unchanged. `afatfs_renameObjectContinue()` and `afatfs_removeObjectsContinue()` keep the
filtered call: they match product display names, which are never host names, and their
alias-collision check (`afatfs_findNext()`, `asyncfatfs.c:5590`) is raw and already sees
everything.

**S6 — host test.** New target `host_metadata` in `tools/dsp_test/Makefile`, added to
`all`. It extracts `fat_isHostMetadataName` from `fat_standard.c` with `extract.py`, as
the `samples` target does for `storageTypes.c`. New file
`tools/dsp_test/modules/host_metadata.c`. Cases:
- **Hidden (1):** `._x`, `._choir_00.wav`, each D2 name in mixed case,
  `com.apple.quarantine`, `.com.apple.timemachine.donotpresent`.
- **Visible (0):** every product dot-name in §2.5 item 3, `com.drm`, `com.wav`,
  `kick_01.wav`, `AKWF_hvoice_0001.wav`, `000 FluxTime`, `00`, `settings.cfg`,
  `midilrn.cfg`, `LXRV2_lxr02.img`, `.` and `..`.

Add a break target in the style of `samples_break`: a `sed` copy that turns the
predicate into `return 0;` must fail the test.

## 6. Audit — every directory read on the card

"Covered" means the site uses `afatfs_findNextObject()` (or
`filesystem_blockFindNextObject()`, which wraps it), so S2 applies with no edit. The
classifier column is what the site accepts after an object arrives. It is the second
defence and was checked for each row.

| Site (`filesystem.c` unless noted) | Reads | Accepts | Action |
|---|---|---|---|
| `filesystem_hcnamesProbe_tick` | root | exact `.hcnames` | covered |
| `filesystem_ensureAutosaveFiles_tick` | root | exact AutoSave targets | covered |
| `filesystem_repairNames_tick` | Instrument dirs | type by extension, reserved temp names out, `filesystem_instrumentStemIsUsable()` | covered; **renames files**, so S2 matters here |
| `filesystem_loadSceneDirectory_tick` | Scene slot | `NNN `-prefixed dir, `.pat` file | covered |
| `filesystem_loadBankDirectory_tick` | Bank slot | `storage_parseBankSceneFolder()` | covered |
| `filesystem_scanPatterns_tick` | `/Pattern` | `filesystem_recordPatternFile()` (digit-led) | covered |
| `filesystem_scanBankScenes_tick` (2 sites) | Bank slot | Bank Scene folder, `.pat` | covered |
| `filesystem_saveInstrument_tick` | `/Instrument` | exact type dir | covered |
| `filesystem_deleteSlotDirectory_tick` | slot parent | slot match, then `afatfs_deleteTree()` | covered for the match; **S5** for the tree |
| `filesystem_saveBankDirectory_tick` | `/Bank` | `storage_parseNumberedFolder()` | covered |
| `filesystem_scanKits_tick` | `/Kit` | `filesystem_recordKitDirectory()` (numbered, or `NNN…` alias) | covered |
| `filesystem_scanScenes_tick` | `/Scene` | `filesystem_recordSceneDirectory()` | **raw scan: S4** |
| `filesystem_scanBanks_tick` | `/Bank` | `filesystem_recordBankDirectory()` (numbered) | covered |
| `filesystem_scanInstruments_tick` | type dir | `filesystem_recordInstrumentFile()` | covered |
| `filesystem_trimInstrumentTreeBlocking` | `/Instrument` | every dir (tail trim only, no rename) | covered |
| `filesystem_quarantineScenesInParentBlocking` (2 sites) | Bank / Scene | numbered / Bank Scene dir, `Kit ` dir; **renames** | covered |
| `filesystem_bootNarrowLoadBank` | Bank slot | Bank Scene folder | covered |
| `filesystem_installPick` | `samples/`, `wavetables/` trees | any `.wav`, any folder | covered; **S3** for the writing pass |
| `filesystem_scanTestObjects_tick`, `filesystem_loadTestDir_tick`, `filesystem_saveTestSimpleDir_tick` (3) | any (dev browsers) | everything | covered |
| `asyncfatfs.c` `afatfs_renameObjectContinue` / `afatfs_removeObjectsContinue` | cwd | product display name | covered (no change) |
| `asyncfatfs.c` `afatfs_deleteTreeContinue` | subtree | everything | **S5: must not filter** |
| `asyncfatfs.c` `afatfs_trimDirectoryTailContinue`, `afatfs_createFileContinue`, rename alias check | cwd | raw entries / exact SFN | raw by design: must see everything, no change |

Open-by-name paths (`filesystem_blockOpen*`, `afatfs_fopen`) look up one exact name the
product chose, so a host file can't be returned in its place.

## 7. Costs

- **RAM:** 0 B. S5 passes a flag as an argument, not in the finder.
- **Flash:** small. The predicate is a short string table (D2) plus compares, in
  `fat_standard.c` / `asyncfatfs.c` / `filesystem.c` (`COLD_LAST`, `-Os` where in
  `OS_SRCS`). Measure with `link_budget.py` after `make all`.
- **CPU:** none on the audio path. The predicate runs once per directory object, in
  scans already paced by `filesystem_batchHasTime()`, or in the modal install.
- **Card:** no format change, no migration, no new files.

## 8. Hardware tests (user)

1. `SD_CARD_WT` as it is (with its `._` files): `Load:[Samples]` shows `W007`;
   `ac_choir` / `ac_strings` appear in the `wtb` list and play all 32 frames.
2. Same card after `dot_clean -m`: same result.
3. Put `._kick.drm`, `com.apple.test.drm`, `.DS_Store` and a `__MACOSX/` folder into
   an Instrument dir, `/Kit`, `/Scene`, `/Bank/NNN …` and `wavetables/`. Boot: no
   repair renames, no extra list rows, no boot hold. Load and Save each type.
4. Delete (or overwrite) a Kit, Scene and Bank slot whose folder holds `._*` files.
   Card free space measured on the Mac afterwards matches the deleted size, and
   `fsck_msdos -n` reports no lost clusters.
5. An Instrument saved as `com` (`com.drm`) and a sample `com.wav` stay visible (D1).

## 9. Statements this makes out of date (for the user to update)

- `ASYNCFATFS_REFERENCE.md`: §"macOS AppleDouble (`._<name>`) filtering (Session
  060)", the "Do not" entry quoted in §2.6, and the "Current Production Users" line
  "filters `._*` AppleDouble entries before callbacks".
- `FILESYSTEM_SPEC.md` lines 9, 22, 474, 613–618 (AppleDouble filtering).
- `MODULE_INTERCHANGE_SPEC.md` lines 399–400 and 1960–1961 ("Dot-prefixed files are
  ordinary objects except macOS AppleDouble `._*` entries").
- `STORAGE_SRAM_MANIFEST.md` line 645 (delete macOS `._*` files before a firmware
  update). That concerns the bootloader, which is out of scope, and stays true.
- `MEMORY.md` has no statement on host-file filtering; one Binding Rule line under
  Storage / Filesystem may be wanted once D1–D3 are settled.
