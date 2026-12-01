# S107 P1 — Sample install fix, host-metadata filtering, install trace and result screen: plan

**Date:** 2026-12-01 (R4; R1–R3 the same day; first written 2026-11-29). **Branch:**
`dev-ph8-generators`. **Base:** `a5cef9ee` code (HEAD `eef542ba` adds only the S107
documents). Line numbers are for that tree; each entry also gives a text anchor.
**Status:** plan. No source is changed by this document. D1–D11 adopted as recommended
(user, 2026-12-01). D12 and the flash budget were set by the user in R3; D13–D17 stand
as revised in R3 and R4. R4's corrections (schedule A10–A12) and the S7 flash target of
≤ 1,000 B (R1-F) were adopted by the user on 2026-12-01. **Schedule:**
`S107_P1_IMPLEMENTATION.md` (review R1).
**Gate:** device test (§8).

### R4 — review on the toolchain machine (2026-12-01)

The schedule was checked against the tree and compiled in a scratch copy (schedule §10,
§10a). Corrections to this plan:

1. **D14's durability mechanism did not work, and its end rule was unsafe.** AsyncFATFS
   keeps an open file's partly written sector locked in the cache, and `afatfs_flush()`
   skips locked sectors, so "flush after each item" left the newest records in RAM. A
   sector written from its start is not zero-filled, and an open file's size is
   cluster-rounded, so the card bytes after the last record are stale, possibly the
   previous install's log, `E` included. Revised D14: each sync writes a `Y` record
   (sequence, per-install nonce) and re-seeks the log to release its sector before
   flushing; the decoder trusts the log up to the last good `Y` (schedule A10).
2. **D14/D15: a leaked file handle would let the log change the install.** The log is
   kept only when no file slot is in use at its open. Otherwise an empty `smpload.bin` is
   left (schedule A11).
3. **S8 over its flash target.** As planned (two variables plus a second release branch)
   it measured 136 B against ≤ 64 B. Revised D16/D17: the modal starts the existing
   stale-settings hold (32 B, 0 B RAM; schedule A12).
4. **S7 over its flash target: R1-F.** Measured about 936–960 B against ≤ 512 B. The
   listed trims save under 100 B; the rest is the raw dump, the per-file parse reasons
   and the helpers. **User, 2026-12-01: accepted, the S7 target is now ≤ 1,000 B.** See
   §7.
5. **Smaller:** D16's log-state row and S7's state bullet follow the schedule's A4 (one
   pick position, plus the R4 nonce and counter: 536 B at bytes 4,096..4,631). S7's
   rule that a log failure "closes the handle" is replaced: the handle stays open, unused,
   until the normal close.

### R3 — user corrections (2026-12-01)

1. **D12: the log is `smpload.bin`, binary,** like every other trace (`bootlog.bin`,
   `asavetrc.bin`, `pattrace.bin`). R2's text format was wrong.
2. **Flash: R2's estimates are not approved.** The device dumps compact raw records. All
   formatting and decoding moves to a host Python decoder (new file
   `tools/smpload_decode.py`, standard library only; D18). **Target: a few hundred bytes
   for S7 and S8 together.** R2's text formatter, the `U32`/hex appenders, the
   per-field record lines and the local LFN shape re-check are all removed.
3. **The result screen already exists.** S8 is only the 2 s hold: one flag, one start
   tick, one branch in the display tick. R2's "Skip" line, the two skip counters and their
   accessors are removed. Skips are recorded in `smpload.bin` only. The screen keeps its
   current text (`Sxxx Wyyy`, or `Failed`).
4. **D5's reason code stays,** as a small `uint8_t` enum returned by value. One reason
   value per existing failure exit costs a load-immediate each, and the walker needs the
   I/O-vs-unusable class for S3 anyway. On the device the reason is only stored in a
   record; the decoder names it.

### R2 — user additions (2026-12-01)

1. **D1–D11 adopted as recommended.** D7 is superseded by item 3 (the user wants result
   feedback). D9's "stop after S3" branch is replaced by item 2: the trace gives the
   evidence whatever the cause turns out to be.
2. **Install trace (new S7).** In the DEV build (`DEV_MODE_LOGGING`, as for the other
   traces), `Load:[Samples]` writes a detailed log to the card while it runs (R3: binary
   `smpload.bin`, not text). If the
   failure turns out to have another cause, the evidence is captured anyway. The log
   includes a raw listing of every directory entry in each folder the walker enters, which
   settles §2.4 (whether `._*` entries exist and whether their VFAT chain parses).
   D12–D15.
3. **Result screen (new S8).** The final screen holds for 2 s (non-blocking) before the
   Load page is repainted; today it is painted over at once. (R2 also added a "Skip" line;
   R3 removed it.) D16–D17.
4. **D5 widened.** The three-way parse result becomes a reason code (I/O, or which check
   failed). The writing pass uses the class (S3), and the trace prints the reason (S7).
5. **Step 0 is no longer a gate.** It stays as a quick look that also gathers D1/D2
   evidence. The trace from the first S107 install is the evidence.
6. **Audit correction (§6):** `filesystem_scanTestObjects_tick`,
   `filesystem_loadTestDir_tick` and `filesystem_saveTestSimpleDir_tick` sit inside
   `#if 0` ("Retired generic asyncfatfs File/Dir test operations", after
   `filesystem.c:25947`). They aren't compiled, so they need no action.

### R1 — what changed since the 2026-11-29 draft

The draft was written against `adfdb720` plus uncommitted edits. S106 (P4–P8, `68694bb9`
… `a5cef9ee`) has landed since. Checked against the tree:

1. **No change to the code this plan edits.** `asyncfatfs.c`, `fat_standard.c/.h`,
   `SampleInstall.c` and the install walker are unchanged; asyncfatfs line numbers stand.
   S106's `filesystem.c` edits (shared Pattern track-header decode
   `filesystem_patternApplyTrackHeader()`, sceneset `gen_type`/`gen_lane`/`gen_lane_morph`
   lines 20–22, `scene_settingsReplaced()` calls, `FS_STAGE_CACHE_BYTES` 2,048 → 2,128)
   add no directory read. Anchors from `filesystem_deleteSlotDirectory_tick()` onward
   moved by +22 lines; all are re-anchored below.
2. **Audit re-run (§6).** `filesystem.c` still has 21 directory-reading sites on
   `afatfs_findNextObject()` / `filesystem_blockFindNextObject()` and one raw
   `afatfs_findNext()` scan (`filesystem_scanScenes_tick()`). No site was added or removed.
3. **AutoSave is v4 (S106 P7).** `AUTOSAVE_HEADER_FORMAT_VERSION` is 4; the `SD_CARD_WT`
   card's `.hcprms1/2` are HCPR **v3** (header bytes `48 43 50 52 03 a5`). The first boot
   of any S106+ image rejects them and creates a fresh baseline (no migration). The card's
   `sceneset` files have no `gen_*` keys (they load as generator off) and its `.pat` files
   have track-header byte 6 = 0 (sustain off). The card's `LXRV2_lxr02.img` is the S105
   build (710,796 B). §3 and §8 now account for this (D10).
4. **Flash headroom is 21,884 B** (731,780 / 753,664), was 42,884 B when the draft was
   written. `link_budget.py` warns below 16,384 B. §7 updated.
5. **Host suite:** the S106 close-out records two known host failures (`voice_control` 14,
   `alkaline` AL-OD0 golden file). "Host tests pass" in §5 means no failure beyond those.
6. **The local card copy is the git-tracked copy** (`SD_CARD_WT/`, committed in
   `68694bb9`, taken on a Mac). Git and a Finder copy cannot carry `._*` files or extended
   attributes, so the copy **cannot** confirm or rule out §2.4. It does show
   `.Spotlight-V100/` and `.fseventsd/` at the card root (evidence for D2). §2.2 and §3
   updated.
7. **Corrections to the draft's own reasoning:**
   - §2.4: a *well-formed* VFAT chain for `._choir_00.wav` resolves to the display name
     `._choir_00.wav` and is already filtered. The AppleDouble route needs a *malformed*
     chain (bad shape, ordinal or checksum; `afatfs_objectScanAppendLfn()`,
     `asyncfatfs.c:2840`/`2856`). That makes it a weaker hypothesis than the draft said.
   - §2.2 "names fit 8.3, no LFN": this can't be checked from a host copy. It is an
     inference, and is now marked as one.
   - S2's "also test `shortName` on the SFN-fallback branches" adds nothing: in both
     fallback branches `displayName` is copied from `shortName` (`asyncfatfs.c:2991`,
     `3024`). Removed.
   - S3 has a hole the draft missed: `filesystem_parseWav()` returns 0 for an I/O failure
     and for a non-WAV file alike. With "skip what fails", a transient read failure in the
     writing pass would be skipped instead of aborting. With more than
     `WAVETABLE_MAX_FRAMES` files, that could silently install the 129th frame. Raised as
     D5.

---

## 1. Problem

On the `SD_CARD_WT` card, `Load:[Samples]` installs the five `ak_*` wavetable folders but
not `ac_choir` or `ac_strings`. The request is to fix this, and to make sure no hidden file
written by a host operating system (macOS `._*`, `com.*` and the like) can interfere with
any product filesystem operation, anywhere on the card.

## 2. What the tree shows (checked)

Paths: `asyncfatfs.c` = `Core/Hardware/SD/asyncfatfs/asyncfatfs.c`; `filesystem.c` =
`Core/Hardware/SD/filesystem.c`.

### 2.1 The `._*` filter exists, and the installer already goes through it

- `afatfs_findNextObject()` (`asyncfatfs.c:2922`) skips every object whose resolved
  display name begins with `._` (anchor `object->id.displayName[1] == '_'`, line 3059).
  Added in S060 (`d2881d4f`).
- The sample/wavetable walker selects every file and folder through
  `filesystem_installPick()` (`filesystem.c:25501`), which calls `afatfs_findNextObject()`
  (line 25518). So sample load is **not** outside the `._` filter.

### 2.2 What is different about the two failing folders

From the tracked copy `SD_CARD_WT/wavetables/` (headers read with `xxd`):

| | `ac_choir`, `ac_strings` | `ak_*` (work) |
|---|---|---|
| Files | 32 × `choir_NN.wav` / `cello_NN.wav` | 8–18 × `AKWF_*.wav` |
| Format | mono 16-bit 44.1 kHz, `fmt ` + `data` only, file ends at data | same, plus 100 B of `smpl` + `acid` after data |
| Frame length | 1,024 points (`data` 2,048 B, files 2,092 B) | 600 points (`data` 1,200 B) |
| File names | lower-case, fit 8.3 (directory form **not** checkable from a copy: SFN + case bits or SFN + LFN) | long names, so LFN |
| Extended attributes (draft, seen on the Mac copy) | `com.apple.quarantine` on every file and both folders | none |

Each difference except the last is handled correctly (checked in this tree):
- **Frames:** 1,024 is inside `WAVETABLE_FRAME_MIN..MAX` (16..2,048,
  `SampleMemory.h:117`). A 1,024-point frame is written as it is
  (`sampleInstall_writeRow()`, `SampleInstall.c:537`, "already a row"). 32 frames is under
  `WAVETABLE_MAX_FRAMES` (128). `sampleInstall_writeFrame()` counts points, so a frame
  arriving in four 256-point calls is assembled correctly.
- **Space:** 2 × 32 × 2,048 B = 128 KB of rows. The samples are 701,304 B of `.wav` in
  the 1,302,528 B region.
- **Format:** `fmt ` + `data` ending at the data chunk is the same shape as every file in
  `samples/`, which install.
- **Names:** lower-case 8.3 names (`kick_01.wav`) already install from `samples/` through
  the same pick → `filesystem_parseWav(short alias)` → `filesystem_blockOpen(short alias)`
  path. This holds whichever directory form the host wrote, as long as `samples/` and
  `wavetables/` were written the same way.

The extended attributes are the only difference left. When macOS copies a file with
attributes to a FAT card it writes a hidden AppleDouble companion (`._choir_00.wav`). A
Finder copy back to a Mac disk folds those companions into attributes again, which is why
the Mac copy showed `@` and no `._` files, and why the git copy shows neither.

### 2.3 The weak point in the wavetable walker

`filesystem_installWavetableHere()` (`filesystem.c:25659`) reads a folder in two passes:

1. **Counting pass.** A `.wav` that fails `filesystem_parseWav()` is skipped: not counted,
   and the walk moves on (lines 25683–25720).
2. **Writing pass.** A `.wav` that fails `filesystem_parseWav()` **ends the pass**
   (anchor `if (!filesystem_parseWav(fs_install_best_short[depth],`, line 25739). Then
   `written != count`, `sampleInstall_abortItem()` runs (line 25758), and the whole table
   is dropped. Nothing is shown to the user: the result screen shows only the counts
   (`menu.c:1196`, `Sxxx Wyyy`).

So any `.wav`-named file that the counting pass skips makes the writing pass drop the whole
table, as soon as that file sorts before the last real frame. The sample walker doesn't
have this weakness: each file is its own item (`filesystem_installSampleFile()`), and a bad
one skips only itself.

`filesystem_parseWav()` (`filesystem.c:25389`) returns 0 both for "not a usable WAV"
(no `RIFF`/`WAVE`, rejected `fmt `, no `data`) and for I/O failures (open, read, tell,
seek). The two passes can't tell these apart (D5).

### 2.4 How an AppleDouble file could still get through (hypothesis)

The `._` test checks the *display name*. A well-formed VFAT chain for `._choir_00.wav`
gives that display name, and the object is filtered. Only when the chain is rejected
(`afatfs_objectScanAppendLfn()`: shape, ordinal or checksum, `asyncfatfs.c:2840`/`2856`;
final checksum at `2982`) does the display name fall back to the 8.3 alias, which for an
AppleDouble file has the form `_CHOIR~1.WAV`. That alias passes the `._` test, passes
`filesystem_isWavName()`, fails `filesystem_parseWav()`, and sorts before `choir_00.wav`
(`_` 0x5F < `c` 0x63). That gives exactly the reported symptom, **but it needs a damaged
chain**, and nothing found so far explains why a macOS-written chain would be damaged.
It is a hypothesis, not proven. Step 0 (§3) checks it on the physical card.

S3 removes the symptom whether or not this hypothesis is right, as long as the extra file
is not a valid WAV.

### 2.5 Other places where host files can interfere (checked)

1. **Delete leaves hidden files' clusters allocated.** `afatfs_deleteTreeContinue()`
   (`asyncfatfs.c:7446`, `case AFATFS_DELETE_TREE_SCAN:` line 7523, call at 7524) walks
   the tree through the filtered `afatfs_findNextObject()`. A `._*` entry inside a folder
   being deleted is never visited, so the directory looks empty and is retired, while the
   hidden file's cluster chain stays allocated in the FAT. Each Delete or replace of a
   Kit/Scene/Bank folder that holds AppleDouble files leaks card space. Its one caller is
   `filesystem_deleteSlotDirectory_tick()` (`filesystem.c:19739`, call `afatfs_deleteTree(`
   line 19956). Hiding a host file must not hide it from deletion.
2. **One raw directory scan skips the filter.** `filesystem_scanScenes_tick()`
   (`filesystem.c:23465`) reads `/Scene` with raw `afatfs_findNext()` (line 23503) and its
   own LFN helper (`filesystem_dirLfnAppendEntry()`, line 23525), not
   `afatfs_findNextObject()`. It records directories only, through
   `filesystem_recordSceneDirectory()` (line 11490), which accepts only `NNN Name` or a
   `NNN…` alias. So it is safe today because of the parser, not the filter.
3. **Product files start with `.` too:** `.hcindex`, `.hcnames`, `.hcnamtmp`, `.hcprms1`,
   `.hcprms2`, `.pat00a`…`.pat15b`, `.hctmp.<ext>`. Hiding every dot-name is not an option.
   The rule must list the host names it hides.
4. **Host directories are already on the card.** The tracked copy has `.Spotlight-V100/`
   (with a `Store-V2/` subtree) and `.fseventsd/` at the root. The root is read by
   `filesystem_hcnamesProbe_tick()` and `filesystem_ensureAutosaveFiles_tick()` (exact
   names only) and by the boot tail trim (raw, by design). They are harmless today; D2
   would hide them everywhere for consistency.

### 2.6 Rule now in force that this plan changes

`ASYNCFATFS_REFERENCE.md` §"Do not" (line 636) says: *"Extend the asyncfatfs hidden-object
policy beyond the narrow macOS AppleDouble `._*` filter without a separately justified
on-media rule."* This plan is that justification. Host systems write known names onto user
cards (§2.5 item 4; D1/D2). The product never creates those names, so hiding them from
product scanners cannot hide product data. Destructive traversal still sees them (S5).

## 3. Step 0 — quick look at the card (user; optional since R2)

Not a gate since R2: the S7 trace from the first S107 install records the same facts, and
the raw directory entries behind them. The `find` below is still worth running once, for
D1/D2 evidence and to keep a before-image of what the host wrote.

The git copy can't answer this (R1 item 6). Use the physical card, on this Windows
machine, where `._*` files show as ordinary files:

```
# Git Bash, card mounted as E: (adjust)
ls -la /e/wavetables/ac_choir | head
ls -la /e/wavetables | head
find /e \( -name '._*' -o -name 'com.*' -o -name '.com.*' -o -name '.DS_Store' \
          -o -name '.Trashes' -o -name '__MACOSX' \) | head -60
```

(On the Mac, `ls -la /Volumes/<card>/…` and the same `find` work too.) Don't run
`dot_clean` and don't reformat the card before this; hardware test 2 uses `dot_clean`
later.

Then flash nothing yet: with the card's current S105 image, note the `Load:[Samples]`
result screen. `W007` means both tables installed and the fault is in the list display.
`W005` means they did not.

| Card shows | Meaning | Plan (R2) |
|---|---|---|
| `._choir_*.wav` present, `W005` | §2.3 confirmed; the trace shows the §2.4 chain state | S1–S8 |
| no `._` files, `W005` | cause is not a host file | S1–S8; the trace shows which pass-2 step fails (pick, parse reason, open, read, begin, finish) |
| `W007` | tables installed | the fault is in the wave list (`menu_formatWaveCell()`); S1–S8 still apply as hardening, and the list gets its own investigation |

The `find` output also settles D1 and D2: it shows which host names actually appear.

## 4. Decisions for the user

D1–D11 were adopted as recommended (user, 2026-12-01). They are kept as written, with the
R2 changes marked. D12–D17 are new.

**D1 — the `com.*` rule.** A plain `com.*` prefix would hide product files: an Instrument
saved as `com` is `com.drm`, and a sample `com.wav` is legal. Recommended: hide a name when
it starts with `com.` or `.com.` **and** has at least two more dot-separated parts
(reverse-DNS form, e.g. `com.apple.quarantine`, `.com.apple.timemachine.donotpresent`).
`com.drm` / `com.wav` stay visible. If Step 0 finds no `com.*` objects, the alternative is
to leave `com.*` out entirely (attributes travel inside `._*` files on FAT).

**D2 — other host names.** Recommended: hide these exact names, case-insensitively,
anywhere on the card:

- macOS: `.DS_Store`, `.Spotlight-V100`, `.fseventsd`, `.Trashes`, `.TemporaryItems`,
  `.apdisk`, `.VolumeIcon.icns`, `__MACOSX` (zip extraction)
- Windows: `System Volume Information`, `$RECYCLE.BIN`, `Thumbs.db`, `desktop.ini`
- Linux desktops: `.Trash-*` (prefix)

None is a product name (checked against the dot-name literals in `Core/`). The first two
are on this card now. The alternative is `._*` plus D1 only, which is the minimum the
request names.

**D3 — what Delete does with host files.** Recommended: when a product folder is deleted,
delete the host files inside it too (S5), so its clusters are freed. The alternative,
refusing to delete a folder that holds hidden files, would block Kit, Scene and Bank
replacement on any Mac-touched card.

**D4 — iterator API shape (S5).** Recommended: keep one public iterator that hides host
names (`afatfs_findNextObject()`), with a file-static
`afatfs_findNextObjectPolicy(…, hideHost)` that only `afatfs_deleteTreeContinue()` calls
with 0. Alternative: a public `afatfs_findNextObjectAll()` in `asyncfatfs.h`. Not
recommended: no caller outside asyncfatfs needs it, and a public unfiltered iterator is the
route by which a future scanner would skip the rule.

**D5 — tell I/O failure from "not a frame" (S3).** `filesystem_parseWav()` returns 0 for
both. Recommended: make it three-way (usable / not a usable WAV / I/O failure). The writing
pass then skips only "not a usable WAV" and aborts the table on I/O failure, so a read
glitch can never install a table with a frame missing or shifted. The counting pass treats
I/O failure as "install nothing" (today it skips the file). `filesystem_installSampleFile()`
keeps "skip the item" for both. Alternative: plain skip-on-fail in both passes (the draft),
accepting that rare case. Cost: a small enum and two call sites. No RAM.
**Adopted. R2:** the result is a reason code, not just a class: `OK`; I/O (`open`,
`read`, `tell`, `seek`); not usable (`no RIFF/WAVE`, `fmt short`, `fmt rejected`,
`no fmt`, `no data`). A class helper maps reason → OK / not usable / I/O for the walker;
the trace (S7) prints the reason. The enum is in every build (the walker needs the
class), returned by value: no RAM.

**D6 — a stray valid `.wav` in a table folder.** Today a file that parses but has a
different frame length or format refuses the **whole** table in the counting pass (a
preview file or a Finder duplicate is enough). Recommended: keep it (one folder = one
table, one frame length, S087 A16), and keep it out of this plan's scope. Alternative:
skip non-matching files in both passes. That changes the S087 rule and needs its own
decision.

**D7 — tell the user when a table is refused.** Today the install is silent. The result
screen shows only `Sxxx Wyyy`. Recommended: no UI change in this plan (the Step 0 table and
the `W` count are enough to test it). Alternative: a refused-table count on the result
screen (`menu.c:1192`). That is a menu change with its own LCD layout.
**Superseded (R2):** the user asked for result feedback and a 2 s hold. See S8, D16, D17.

**D8 — the raw Scene scan (S4).** Recommended: add the predicate at the existing
`display_name` line, not convert the scan to `afatfs_findNextObject()` (conversion
re-tests every Scene-scan path for no gain here). Alternative: convert it now.

**D9 — proof method if Step 0 doesn't confirm §2.4.** Recommended: if Step 0 shows `._`
files *and* `W005`, implement S1–S6 and treat the hardware test as the proof; the chain
damage doesn't need to be explained to fix the symptom. If Step 0 shows *no* `._` files and
`W005`, stop after S3 and investigate pass 2 on the device first. Option: a host harness
that runs `afatfs_findNextObject()` over a raw image of the card's `wavetables/` directory
clusters, which would show exactly which objects reach the installer. It needs a
block-device shim behind `sdcard.h` and a new tool file, which you would have to name.
**Replaced (R2):** the gate is the device test. The S7 trace records the raw directory
entries and every walker decision, so the cause is visible whichever way it falls. No
host harness, no "stop after S3" branch.

**D10 — which card, and AutoSave v4.** The `SD_CARD_WT` card holds HCPR v3 AutoSave and
the S105 image. Flashing the S107 image rejects v3 and builds a fresh baseline on the first
boot. S106 P7 was confirmed only "after a card clear". Recommended: run Step 0 first, then
use the card as it is. Treat the first boot after flashing as the AutoSave rebuild, and
judge test 3's "no boot hold, no repair renames" on the **second** boot. Don't clear the
card on a Mac before Step 0 and tests 1/3/4: that can add or remove the very `._*` files
under test. Alternative: clear on the device first and recreate the host files by hand
(test 3 already does that for the other folders).

**D11 — scope.** Recommended out of scope, each for a later pass:
- the bootloader matching a `._LXRV2_~1.IMG` alias (`STORAGE_SRAM_MANIFEST.md:727`);
- converting `filesystem_scanScenes_tick()` to the object iterator (D8);
- hiding objects whose LFN chain is malformed (`lfnMalformed`). The current code keeps
  them browsable on purpose (`asyncfatfs.c:2988`), and rename/remove already refuse them
  (`asyncfatfs.c:5104`). Hiding them would hide damaged product files.

### New in R2, revised in R3

**D12 — the log file (user, R3).** Root `smpload.bin`, binary fixed records like every
other trace, truncated and rewritten by each install (`"w"`, as `bootlog.bin`). The name
fits 8.3 and matches no product name or D2 host name. Every root reader looks up exact
names, so a new root file disturbs nothing (§6). It is read with
`tools/smpload_decode.py` (D18).

**D13 — what the log records.** Raw bytes only. The device formats nothing.
- **Directory dump:** for each folder the walker enters, every 32-byte directory entry
  **verbatim** (LFN fragments, SFN, deleted, terminator), each behind an 8-byte header
  that gives its physical position. This settles §2.4: the decoder rebuilds the VFAT
  chains, checks ordinals and checksums, and shows the AppleDouble entries exactly as the
  card holds them.
- **Decisions:** one 8-byte record per walker decision (pick, parse reason, sample
  result, table pass result, frame written or skipped, commit, end). A pick names its
  object only by directory position; the decoder joins it to the dumped entry for the
  name.

Size on this card: 40 B per directory entry and 8 B per decision, roughly 15–25 KB, a
fraction of a second to about a second of SD writing.

**D14 — durability and the open-file budget (revised R4).** Recommended: open the log once
at the root before the walk and keep it open. Records go into a 512 B buffer (in the
borrowed name cache) that is written with `afatfs_fwrite()` when full. After each item
(sample, table, directory dump) the log is synced, so a hang or reset still leaves the log
up to the last item. A sync appends a `Y` record (sequence number, plus a nonce taken
from `timebase_tim2Now()` at open), writes the buffer, re-seeks the log to its own cursor
and loops `afatfs_flush()`. The re-seek is needed because asyncfatfs keeps the file's
partly written sector locked, and `afatfs_flush()` never writes a locked sector
(`asyncfatfs.c:1253`). While the file is open its size is cluster-rounded, and a sector
written from its start is not zero-filled, so after a cut-short install the bytes past the
last record are stale; they can be the previous install's log. The decoder therefore
trusts records only up to the last `Y` with this install's nonce and the next sequence
number. Close (and sync) at the end; the close writes the exact size. Cost: the walker's
worst case is three directory handles plus one item file, so the log makes **5 of
`AFATFS_MAX_OPEN_FILES` 5**. The facade is idle-checked and then held `BUSY`, but a
handle leaked by an earlier operation (the C3-3 hypothesis) could still hold a slot, so
the log is kept only when `afatfs_countOpenHandles()` is 0 at its open. Otherwise the
truncated file is closed at once, and the empty `smpload.bin` says "no trace this time".
If the open or any write fails, logging stops and the install carries on unchanged.
Alternative: write once at the end (no fifth handle, but a hang loses everything, and
4.9 KB can't hold the dump).

**D15 — exception to trace rule §0 (`DEV_MODES.md`).** §0 says diagnostics never delay
core work. Logging lengthens the modal install, which is core work. Recommended: record a
user-approved exception scoped to the modal `Load:[Samples]` only, with these limits:
- the log never changes the install's result, order or flash contents (logging build =
  release build for the install);
- a log failure disables only the log;
- nothing is written to the screen by logging;
- the release build (`DEV_MODE_LOGGING` 0) compiles every log call to nothing: no
  buffer, no file, no handle.

**D16 — RAM (sign-off given for 3 B; R4: 0 B now used).**

| Item | Bytes | Region | Owner | Lifetime | Builds |
|---|---|---|---|---|---|
| result hold: the existing `menu_staleWarningActive` / `menu_staleWarningStart` (R4) | 0 new | SRAM1 `.bss` (existing) | `menu.c` | the 2 s hold | all |
| log state (24 B: handle, one pick position, nonce, fill, sync count, flags) + record buffer (512 B) | 0 new | tail of the borrowed `fs_list_cache_name` (bytes 4,096..4,631 of 9,000; the frame buffer uses at most 0..4,095) | install, under the existing loan | the install | DEV only |
| log file handle | 0 new | one of the 5 existing asyncfatfs file slots (D14) | install | the install | DEV only |

The user approved 3 B for two new hold variables (`menu_sampleResultActive/Start`). R4
measured that design at 136 B of flash against S8's ≤ 64 B, so the schedule (A12) uses
the 0 B alternative without the rename this entry first described. The modal starts the
stale-settings hold (`menu.c:211–212`), whose release branch (`menu.c:19745–19753`)
already does exactly this: 2,000 ms, then clear `menu_storageBusy` and repaint. The
stale-warning code is not changed. Measured 32 B. Adopted (user, 2026-12-01).

**D17 — result screen (R3; hold mechanism R4).** No text change: the existing
`Sample upload` / `Sxxx Wyyy` or `Failed` screen (`menu.c:1184–1207`) is kept and held for
2 s by the stale-settings hold (D16). Skips are recorded in `smpload.bin` only.

**D18 — the decoder (new file, named here for approval):** `tools/smpload_decode.py`,
standard library only, read-only. It takes `smpload.bin` and prints one line per record:
- names for kinds, reasons and steps;
- the dumped directories as tables, with VFAT chains rebuilt and ordinal/checksum
  verdicts (the `afatfs_objectScanAppendLfn()` rules, `asyncfatfs.c:2840–2866`),
  SFN, case bits, attributes, size and first cluster;
- each pick resolved to its entry's long and short names;
- per-table and per-sample summaries.

It stops at the end record. For a cut-short file (R4) it stops at an all-zero header, an
unknown kind, or a `Y` that is not this install's next sync, and reports the last
confirmed sync point; an empty file means the install ran without a trace (D14). It is
the "read-only `/tools/` script" kind that `MEMORY.md` lists as deferred tooling.

## 5. Changes

Order: S1 → S2 → S3 → S4 → S5 → S6 → S7 → S8 → S9 (S7 uses S3's reason codes; S8 is
independent of S1–S7; S9 is the host decoder for S7's records). After each step: `make all && make img`, then
`make -C tools/dsp_test all`. No failure beyond the two known ones (`voice_control` 14,
`alkaline` AL-OD0). After S7, also build once with `DEV_MODE_LOGGING 0` (`config.h:88`)
to prove the release build compiles with no log code (restore it afterwards).

**S1 — one predicate.** Add `uint8_t fat_isHostMetadataName(const char *name)` to
`fat_standard.c` / `fat_standard.h` (`Core/Hardware/SD/asyncfatfs/`). It is pure and needs
only `<ctype.h>`, already included (`fat_standard.c:1`). It returns 1 for `._*`, the D1
form, and the D2 list (whatever is decided); otherwise 0. It goes in `fat_standard.c`
because `asyncfatfs.c` already includes `fat_standard.h` (line 30), while `storageTypes`
sits above asyncfatfs and must not be pulled down into it. `fat_standard.c` is in
`OS_SRCS` (`-Os`).

**S2 — use it in the object iterator.** In `afatfs_findNextObject()` replace the
two-character test (anchor `object->id.displayName[1] == '_'`, `asyncfatfs.c:3058–3062`)
with `fat_isHostMetadataName(object->id.displayName)`. One test covers all three
resolution branches: both SFN fallbacks copy `shortName` into `displayName`. The 8.3 alias
of a host name behind a damaged chain can't be recognised (`_CHOIR~1.WAV`), so S3 remains
the guarantee for the installer. Every product scanner in §6 gets the wider filter with no
change of its own. Update the comment block (what/why/inputs/outputs/affiliates) to
describe the list, not just AppleDouble.

**S3 — the wavetable writing pass skips what the counting pass skipped.** In
`filesystem_installWavetableHere()` (`filesystem.c:25659`):
- Move the counting pass's acceptance test into one static helper used by both passes.
  The test: parse OK, `block_align != 0`, frame count equals `frame_len` (writing pass) or
  is inside `WAVETABLE_FRAME_MIN..MAX` (counting pass), bits and channels equal the first
  frame's.
- In the writing pass, a file that the helper reports as "not a usable WAV" advances
  `fs_install_last[depth]` and continues, as in the counting pass.
- The writing pass ends early, and aborts the item, on a pick, open or read failure, and
  (D5) on a parse I/O failure.
- A folder whose usable files disagree (mixed length or format) is still refused in the
  counting pass, as today (D6).
- D5 (adopted, widened in R2): `filesystem_parseWav()` (line 25389) returns a reason code
  (`fs_wav_parse_t`) instead of 0/1. Each `goto fail` / `return 0u` gets its reason, and a
  static class helper maps it to OK / not usable / I/O. Callers:
  `filesystem_installSampleFile()` (line 25613; any non-OK skips the item, as today) and
  the two passes.

This fixes the symptom whatever Step 0 shows about host files, provided the extra file is
not a valid WAV.

**S4 — the raw Scene scan.** In `filesystem_scanScenes_tick()` (anchor
`display_name = op_lfn_valid ? op_lfn_name : short_name;`, `filesystem.c:23537`), skip the
entry when `fat_isHostMetadataName(display_name)` is true. This puts the one raw scan
under the same rule (D8).

**S5 — delete sees everything.** Split the iterator. A static
`afatfs_findNextObjectPolicy(directory, finder, object, uint8_t hideHost)` carries the
present body. `afatfs_findNextObject()` calls it with 1. `afatfs_deleteTreeContinue()`
calls it with 0 in its SCAN phase (`asyncfatfs.c:7524`), so host files inside a deleted
product folder are freed like any child (D3, D4). It uses no per-finder field, so
`afatfsObjectFinder_t` is unchanged. `afatfs_renameObjectContinue()` (call at 5453) and
`afatfs_removeObjectsContinue()` (call at 5916) keep the filtered call: they match product
display names, which are never host names, and their alias-collision check
(`afatfs_findNext()`, `asyncfatfs.c:5590`) is raw and already sees everything.

**S6 — host test.** New target `host_metadata` in `tools/dsp_test/Makefile`, added to
`all` (line 83). It extracts `fat_isHostMetadataName` from `fat_standard.c` with
`$(EX)` (`extract.py`), as the `samples` target (line 1204) does for `storageTypes.c`. New
file `tools/dsp_test/modules/host_metadata.c`. Cases:
- **Hidden (1):** `._x`, `._choir_00.wav`, each D2 name in mixed case,
  `com.apple.quarantine`, `.com.apple.timemachine.donotpresent`.
- **Visible (0):** every product dot-name in §2.5 item 3, `com.drm`, `com.wav`,
  `kick_01.wav`, `AKWF_hvoice_0001.wav`, `000 FluxTime`, `00`, `settings.cfg`,
  `midilrn.cfg`, `LXRV2_lxr02.img`, `.` and `..`.

Add a break target in the style of `samples_break`: a `sed` copy that turns the predicate
into `return 0;` must fail the test. The walker itself (S3, S7) is not host-testable
without an SD shim. Its proof is the device test (§8), which is the gate.

**S7 — install trace, DEV only (D12–D15, R3).** All in `filesystem.c`, all under
`#if DEV_MODE_LOGGING`. Each call site is a macro that compiles to nothing when logging
is off. **Flash target: ≤ 1,000 B for S7** (DEV image; R1-F, was ≤ 512 B), measured after
`make all`. If it is
over, trim in this order: drop the per-frame "written" records (keep skips and aborts),
then fold `H` into `C`. **R4: measured about 936–960 B, within the R1-F target.** The
schedule's §0 (A3–A12) refines the
items below; where they differ, the schedule is the text to implement.

- **Record format.** Every record starts with an 8-byte header, little-endian, the same
  geometry as `pattrace.bin`: byte 0 kind, byte 1 code, bytes 2–3 `a` (`uint16_t`),
  bytes 4–7 `b` (`uint32_t`). Only kind `R` is followed by a payload: the 32 directory
  entry bytes, verbatim. No text, no field formatting on the device.

  | Kind | code | a | b | Written at |
  |---|---|---|---|---|
  | `H` header | log format version (1) | `SAMPLE_CATALOGUE_VERSION` | `sampleInstall_bytesFree()` | after `sampleInstall_begin()` |
  | `D` directory | tree `'s'`/`'w'` | depth | 0 (schedule A5: written only when a folder is entered) | each folder the walker enters |
  | `R` raw entry (+32 B) | 0 | `entryIndex` | `sectorNumberPhysical` | dump pass, one per entry up to and including the terminator |
  | `P` pick | bit0 `hasLongName`, bit1 `lfnMalformed`, bit2 directory | `entryIndex` | `sectorNumberPhysical` | each object the walker takes |
  | `W` parse | D5 reason | `bits` \| `channels << 8` | `data_bytes` | each `filesystem_parseWav()` call in the walker |
  | `S` sample | step (0 installed, 1 parse, 2 no frames, 3 begin, 4 open, 5 stream, 6 finish) | 0 | `sampleInstall_bytesFree()` | end of `filesystem_installSampleFile()` |
  | `T` table | event (1 pass-1 skip, 2 pass-1 refused, 3 pass-1 done, 4 begin refused, 5 frame written, 6 frame skipped, 7 abort, 8 finish) | count / frame index / written | `frame_len` / abort step / result | the two passes of `filesystem_installWavetableHere()` |
  | `Y` sync (R4) | 0 | sequence (1, 2, …) | install nonce (`timebase_tim2Now()` at open) | each item end (D14) |
  | `C` commit | result | samples installed | wavetables installed | after `sampleInstall_commit()` |
  | `E` end | 0 | 0 | 0 | last record before close |

  A pick carries only the object's directory position (`afatfsObjectInfo_t.id.sfnEntry`,
  an `afatfsDirEntryPointer_t`, `asyncfatfs.h:87`). The decoder joins it to the `R`
  record at the same sector and index for the long and short names.
- **State** (DEV only, 0 new bytes): one `fs_install_log_t` (log handle, one
  `afatfsDirEntryPointer_t best_pos` and `best_flags` for the pick record (schedule A4),
  nonce `uint32_t`, buffer fill and sync count `uint16_t`, enable `uint8_t`; 24 B),
  followed by the 512 B record buffer, 536 B in all (bytes 4,096..4,631). Both live
  in the tail of the borrowed name cache at `((uint8_t *)fs_list_cache_name) + 4096`
  (4-byte aligned; the array is `aligned(4)`, `filesystem.c:1086`). Three
  `_Static_assert`s: `WAVETABLE_FRAME_MAX * 2u <= 4096u` (the frame assembled by
  `sampleInstall_writeFrame()` stays below the log);
  `sizeof(fs_list_cache_name) >= 4096u + sizeof(fs_install_log_t) + 512u`; and
  `_Alignof(fs_install_log_t) <= 4u`. The loan clears the cache on entry and returns it
  cleared (`filesystem_returnNameCacheScratch()`), so logging starts off and leaves
  nothing behind. `filesystem_installPick()` copies the selected object's `sfnEntry`
  into `best_pos` beside the name it already copies (DEV only).
- **Functions** (four, static, DEV only):
  - `filesystem_installLogRec(kind, code, a, b, raw32)`: copy 8 (+32) bytes into the
    buffer; when they won't fit, write the buffer first.
  - `filesystem_installLogSync()`: append `Y`, write the buffer (`afatfs_fwrite()` +
    `filesystem_blockPoll()`, stop on `afatfs_isFull()` or `!filesystem_blockFsOk()`),
    re-seek the log to its own cursor (`filesystem_blockTell()` +
    `filesystem_blockSeek()`, which releases its locked sector), then loop
    `afatfs_flush()`. Called at each item end (D14, R4).
  - `filesystem_installLogDump(dir)`: `afatfs_findFirst()` / `afatfs_findNext()`
    (pumped with `filesystem_blockPoll()` while in progress) / `afatfs_findLast()` on the
    walker's handle, with a local `afatfsFinder_t`. One `R` record per entry up to the
    terminator. It runs when a folder is entered, before its first
    `filesystem_installPick()`, which starts its own scan with `afatfs_findFirstObject()`,
    so the walker sees the same thing.
  - `filesystem_installLogOpenClose(open)` (split into `…LogOpen()` / `…LogClose(ok)`
    by schedule A3): open from the root with
    `afatfs_fopen_lfn("smpload.bin", "w", AFATFS_MATCH_CASE_SENSITIVE, NULL, cb)`, the
    call `filesystem_writeBootLog_tick()` uses for `bootlog.bin` (line 5995), pumped
    with `filesystem_blockPoll()`, and kept only when `afatfs_countOpenHandles()` was 0
    (R4, D14); or sync, then `filesystem_blockClose()`. The shared
    `filesystem_blockOpenMode()` (noinline, every install read) is not changed.
- **Open and close points:** in `filesystem_installUserContentBlocking()` (line 25887),
  open after the loan, before `sampleInstall_begin()`, in the current directory, which is
  the root (schedule A7: no extra `chdir`, so DEV and release don't differ). Close after
  the `C`/`E` records, before `filesystem_returnNameCacheScratch()`.
- **Rules (D15):** no record changes what the walker reads or decides. The dump pass ends
  with `afatfs_findLast()` before any pick. A log failure clears the enable flag; the
  handle stays open, unused, until the normal close (R4), and the install continues. The
  log never takes a file slot the walker could need (D14). Nothing is shown on screen.

**S8 — 2 s hold on the existing result screen (D16, D17, R3; R4).** `menu.c` only.
**Flash target: ≤ 64 B** (R4: 32 B measured).
- `menu_loadSamplesModal()` (line 1131): no change to the order or to the screen text
  (lines 1184–1207). After the screen is drawn, set `menu_storageBusy = 1`,
  `menu_staleWarningActive = 1` and `menu_staleWarningStart = time_sysTick`, which
  starts the stale-settings hold (R4, schedule A12).
- The existing release branch in the display tick (`menu_pollPresetStatus()`, lines
  19745–19753, before the pending-repaint path) ends it: under `MENU_STALE_WARNING_MS`
  (2,000 ms) it returns, then clears the flag and `menu_storageBusy` and calls
  `menu_repaintAll()`. That branch is not changed. Nothing busy-waits: the main loop,
  LEDs and the facade keep running, and audio was resumed before the screen is drawn.
  Inputs are held off by `menu_storageBusy`, as during the stale warning. (The R3 form,
  two new variables and a second branch, measured 136 B.)

**S9 — decoder (D18).** New `tools/smpload_decode.py`: standard library, read-only,
`python tools/smpload_decode.py <smpload.bin>`. It decodes the S7 table: kind, code, `a`
and `b`, plus the 32 raw bytes for `R`. It names the reasons, steps and events from the
same enum values S7 uses (the schedule lists them once, and both sides copy them). It
rebuilds VFAT chains per dumped directory and checks them by the
`afatfs_objectScanAppendLfn()` rules. It joins `P` records to `R` entries by
(sector, index). It stops at `E`, at an all-zero header, at an unknown kind, or at a `Y`
with another install's nonce or out of sequence; without `E` it reports which sync point
the log is confirmed up to (R4). An empty file is reported as "no trace". It is checked
against the first device log (§8 tests 1, 7 and 10).

## 6. Audit — every directory read on the card

Re-run on `a5cef9ee`: unchanged from the draft. "Covered" means the site uses
`afatfs_findNextObject()` (or `filesystem_blockFindNextObject()`, line ~24700, which wraps
it), so S2 applies with no edit. The "Accepts" column is what the site accepts after an
object arrives: the second defence, checked for each row.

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
| `filesystem_scanTestObjects_tick`, `filesystem_loadTestDir_tick`, `filesystem_saveTestSimpleDir_tick` (3) | any (dev browsers) | everything | inside `#if 0` (retired, not compiled): no action (R2) |
| S7 raw listing in `filesystem_installUserContentBlocking()` (new, DEV only) | `samples/`, `wavetables/` trees | everything, raw (diagnostic; decides nothing) | raw by design: must see host entries |
| `asyncfatfs.c` `afatfs_renameObjectContinue` / `afatfs_removeObjectsContinue` | cwd | product display name | covered (no change) |
| `asyncfatfs.c` `afatfs_deleteTreeContinue` | subtree | everything | **S5: must not filter** |
| `asyncfatfs.c` `afatfs_trimDirectoryTailContinue`, `afatfs_createFileContinue`, rename alias check | cwd | raw entries / exact SFN | raw by design: must see everything, no change |

Open-by-name paths (`filesystem_blockOpen*`, `afatfs_fopen`) look up one exact name the
product chose, so a host file can't be returned in its place. S106's new persistence
(sceneset `gen_*` lines, PAT4 byte 6, AutoSave v4 cells) reads and writes named files only
and adds no row.

## 7. Costs

- **RAM:** S1–S6: 0 B (S5 passes a flag as an argument, not in the finder; D5 adds a
  return value only). S7: 0 new bytes (name-cache tail plus one existing file slot).
  S8: 0 B (R4: reuses the stale-settings hold; the approved 3 B are not used, D16).
- **Flash (R3 targets; R4 measured on a compiled copy of the schedule, schedule §10):**
  - S7 log: ≤ 1,000 B (R1-F, was ≤ 512 B), DEV image only (six small functions plus
    call sites; no formatting). **Measured about 936–960 B;**
  - S8 hold: ≤ 64 B. Measured 32 B (136 B in the R3 form);
  - D5 reason codes: tens of bytes (one constant per existing failure exit, plus the
    class helper). Measured about 170 B together with S3's restructure;
  - S1–S6: the D2 name table (~200 B of strings) plus the predicate and the call-site
    changes, a few hundred bytes. Measured 416 B.

  DEV image with everything (S7 as written, S8 in the R4 form): 733,356 B, headroom
  20,308 B.

  `filesystem.c` and `fat_standard.c` are `-Os` (`OS_SRCS`); `filesystem.c` is
  `COLD_LAST`. Headroom is 21,884 B; `link_budget.py` warns below 16,384 B. The DEV image
  is the one that counts (`DEV_MODE_LOGGING 1` is the tree default). A step over its
  target is trimmed (S7 order in §5) before going on.
- **CPU:** none on the audio path. The predicate runs once per directory object, in scans
  already paced by `filesystem_batchHasTime()`, or in the modal install. The hold in S8 is
  one compare per display tick. Hot-body and loop gates should be unchanged (no DSP, TIM3
  or mixer source touched).
- **Time:** the DEV install gets longer by the log writing (D13: roughly 15–25 KB, up to
  about a second on this card; audio is suspended for the install, as today). The release
  install is unchanged. Every install ends with a 2 s result hold, with audio already
  running.
- **Card:** no format change, no migration. The DEV build writes one new root file,
  `smpload.bin` (D12), replaced by each install.

## 8. Hardware tests (user)

Card: `SD_CARD_WT` after Step 0, with the S107 image (D10). The first boot after flashing
rebuilds AutoSave (v3 → fresh v4 baseline). Power-cycle once before judging boot behaviour.

1. `SD_CARD_WT` as it is (with any `._` files): `Load:[Samples]` shows the usual
   `Sxxx W007` screen for 2 s, then the Load page returns; `ac_choir` / `ac_strings`
   appear in the `wtb` list and play all 32 frames. Copy `smpload.bin` off the card and
   run `python tools/smpload_decode.py smpload.bin`. The output ends with the `E` record.
   The decoded directory dump for `wavetables/ac_choir` shows whether `._choir_*` entries
   exist and whether their LFN chains are well formed (§2.4). The table events show each
   skipped frame with its reason. If the result is not `W007`, the `T` and `S` records
   name the failing step.
2. Same card after `dot_clean -m` (Mac): same result; the dump shows no `._` entries.
3. Put `._kick.drm`, `com.apple.test.drm`, `.DS_Store` and a `__MACOSX/` folder into an
   Instrument dir, `/Kit`, `/Scene`, `/Bank/NNN …` and `wavetables/`. Boot (second boot or
   later): no repair renames, no extra list rows, no boot hold. Load and Save each type.
4. Delete (or overwrite) a Kit, Scene and Bank slot whose folder holds `._*` files. Card
   free space measured afterwards matches the deleted size, and `fsck_msdos -n` (Mac) or
   `chkdsk E:` (Windows, read-only) reports no lost clusters.
5. An Instrument saved as `com` (`com.drm`) and a sample `com.wav` stay visible (D1).
6. The card root keeps `.Spotlight-V100/` and `.fseventsd/`. Boot, AutoSave and Load/Save
   behave as before (D2 hides them; nothing reads them).
7. Skips in the log: add `wavetables/zz_mixed/` holding one 600-point and one
   1,024-point `.wav`, and a `samples/bad.wav` that is a renamed text file. Install: the
   counts on screen are unchanged by them. The decoder shows a `T` pass-1 refusal for
   `zz_mixed` and a `W` "no RIFF/WAVE" plus an `S` parse skip for `bad.wav`. Remove them
   afterwards.
8. Result hold: during the 2 s, buttons, pots and the encoder do nothing and the screen
   is not repainted. Afterwards the Load page shows its type row, and LEDs and audio ran
   throughout. Repeat once with transport running before the install (the install stops
   it, as today).
9. Release build: set `DEV_MODE_LOGGING 0`, build, flash, delete `smpload.bin`, and
   install. Same screen and counts as test 1, and no `smpload.bin` is written. Restore
   `DEV_MODE_LOGGING 1`.
10. Truncated log: pull the card out of the device mid-install (DEV build; reinstall
    afterwards). The decoder reads what is there and stops at the stale bytes (an
    all-zero header, an unknown kind, or a `Y` from the earlier install). It reports "no
    end record" and the last confirmed sync point, which should be the last item that
    finished before the card was pulled (R4). Before this test, run one complete install,
    so the earlier log is on the card and the foreign-`Y` stop is exercised.

## 9. Statements this makes out of date (for the user to update)

Line numbers as of `a5cef9ee`. S106 left its own spec updates pending in some of the same
files (`FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`, `STORAGE_SRAM_MANIFEST.md`).

- `ASYNCFATFS_REFERENCE.md`: §"macOS AppleDouble (`._<name>`) filtering (Session 060)"
  (line 272 onward), the "Do not" entry at line 636 quoted in §2.6, and the "Current
  Production Users" line 656 "filters `._*` AppleDouble entries before callbacks".
- `FILESYSTEM_SPEC.md` lines 9, 22, 507–509, 651–653 (AppleDouble filtering).
- `MODULE_INTERCHANGE_SPEC.md` lines 425–426 and 2044–2045 ("Dot-prefixed files are
  ordinary objects except macOS AppleDouble `._*` entries").
- `STORAGE_SRAM_MANIFEST.md` line 727 (delete macOS `._*` files before a firmware update).
  That concerns the bootloader, which is out of scope (D11), and stays true.
- `FILESYSTEM_SPEC.md` `Load:[Samples]` sections (lines 2682 onward and 2879): the
  reason-coded parse, the wavetable two-pass skip rule, `smpload.bin` (DEV) and its
  record format (§5 S7), and the 5-of-5 file-slot budget during a DEV install.
- `DEV_MODES.md`: the trace rule §0 exception for the modal install (D15), and the new
  `smpload.bin` log next to `bootlog.bin` / `asavetrc.bin` / `pattrace.bin`, and its
  decoder `tools/smpload_decode.py`.
- `MENU_UI_SPEC.md`: the 2 s non-blocking hold on the `Load:[Samples]` result screen,
  shared with the stale-settings warning (R4).
- `STORAGE_SRAM_MANIFEST.md`: the DEV-only use of the name-cache tail (bytes
  4,096..4,631: 24 B log state plus 512 B buffer) during the install loan. No S8 SRAM1
  rows (R4).
- `MEMORY.md` has no statement on host-file filtering. One Binding Rule line under
  Storage / Filesystem may be wanted once D1–D5 are settled, plus a line for the D15
  exception.
