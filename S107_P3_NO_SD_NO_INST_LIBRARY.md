# S107 P3 — Library folders at boot, "-init-" Instruments, no-card operation: plan

**Date:** 2026-12-01. **Branch:** `dev-ph8-generators`. **Base:** HEAD `42cf3e9d` (S107
P2 committed: "S107 P2 colloid alkaline file type library merge"). Line numbers below are
for that commit. Every function and line cited was read from it and re-checked after the
commit. **Status:** plan, **adopted** (user, 2026-12-01: "recommendations sound fine; ram
and flash approved"). No source is changed by this document. **Next:** the code deep dive
and implementation schedule (`S107_P3_IMPLEMENTATION.md`); §10 holds the handoff notes
for that session. **Depends on:** S107 P2 (the Instrument file families: one folder per
family root).

**Request (user, 2026-12-01):**
> "check this crash I was experiencing where the device would lock up in the menu if there
> was an instrument folder missing on the card when trying to browse its load. Instead, it
> should check the library folders on boot:
> - Bank, Kit, Scene, Instrument folders created if not found (make *absolutely sure* they
>   cannot be overwritten). Individual Instrument folders within 'Instrument' created if
>   not found.
> - The Load items for Scene, Kit, and Bank may be empty. The Instrument Load menus may not
>   be empty. If (and only if) an instrument folder is empty, it gets an option "-init-".
>   This is not a file, this only changes the instrument to that type (and makes the
>   selected scene/kit non-empty), and sets every parameter to zero (as is done with a no
>   SD card boot).
> - This is also how the device should work if there is no SD card present: Load for Bank,
>   Kit, and Scene show nothing, Instruments may be changed with '-init-'. The first Scene
>   starts with 3 Drum, 1 Snare, 1 Cymbal, and 1 HiHat on "-init-"."

**Binding rules that apply** (`MEMORY.md`):
- no backward compatibility (no migration or converters);
- a slot's type only changes by loading a file (S093 P4 F1). "-init-" is the user's
  deliberate exception, recorded as D5;
- Load/Save never freezes;
- runtime SD work stays asynchronous; boot-only blocking work is allowed before audio;
- boot order: the directory tail trim runs after mount and before any index read;
- "Treating failed open as proof of absence" is a listed failed approach;
- Names in RAM (S090 P1);
- every code change carries an adjacent comment block.

No step here edits `MEMORY.md` or `knowledge_files/` (§9 lists what goes out of date).

---

## 1. The reported lockup: what the code does

No session log records this lockup (searched `knowledge_files/`), so it was traced in the
code. Two routes lead to a locked Load page. Neither is proven on the device to be the one
you saw.

### 1.1 Route A: no card, or a card that failed to mount

- **Boot:** `main.c:842` mounts. When `sd_ok` is 0, the no-card branch is empty
  (`main.c:1481–1483`: only a comment), so nothing marks the library as unavailable.
- **Every Load browse still starts an SD operation:**
  - `menu_requestInstrumentIndexLoad()` (`menu.c:9692`) raises `menu_storageBusy` and calls
    `filesystem_requestLoadInstrumentIndex()`;
  - `filesystem_start()` (`filesystem.c:30495`) has no mount check;
  - the operation's first open (`afatfs_opendir_lfn()`) needs sector reads that can't
    complete without a mounted card.
- **Result:** the operation fails or stalls. If it stalls, input stays locked until the
  Load/Save watchdog ends it after `FS_LOADSAVE_WATCHDOG_MS` (12 s, `config.h:1024`), and
  the overlay shows `W<op><phase>`.
- Kit, Scene and Bank browsing take the same route through their index requests.

### 1.2 Route B: a card with one Instrument type folder missing

The filesystem chain was traced and is bounded:
1. `filesystem_loadInstrumentIndex_tick()` finds the type folder missing (phase 7) and
   goes to phase 24, then `filesystem_beginInstrumentIndexRecovery()` (`:4641`).
2. A one-type rebuild scan finds no folder and finishes DONE with 0 rows.
3. `CREATE_BOOT_INDEX` creates the folder with `afatfs_mkdir_lfn()` (phase 6, `:4939`)
   and writes an empty `.hcindex`.
4. The Menu callback receives DONE.

Three weak points around it:
- **(a) Endless re-request.** `menu_instrumentIndexLoadComplete()` (`menu.c:8804–8807`) arms
  the deferred retry whenever an index read ends DONE but
  `filesystem_instrumentNameCacheLoaded()` is false. The retry re-requests the same index,
  so if that state repeats, the Menu loops forever: SD requests back to back, display
  frozen on its last frame. That matches "locks up in the menu".
- **(b) The boot pass never creates a missing type folder.** `filesystem_createBootIndex_tick()`
  phase 6 finishes DONE without the folder unless the operation is a runtime rebuild
  (`op_library_index_rebuild_kind`, `:4952`). Every later browse of that type therefore
  runs the recovery chain (scan, directory create, index write) as a write under the
  Menu's input lock. On a long directory that is seconds.
- **(c) Case mismatch.** The rebuild scan opens `/Instrument` case-sensitively
  (`filesystem_scanInstruments_tick()` phase 1, `:23787`, `AFATFS_MATCH_CASE_SENSITIVE` at
  `:23800`). The index
  reader opens it case-insensitively. A card whose folder is spelled `instrument` (made on
  a computer) is found by the reader, but the scan finds no Instrument folder at all.

**Which one you hit is not proven.** The design below removes all three regardless:
- folders are made at boot, so route B isn't reached on a mounted card;
- every library request refuses at once without a card (route A);
- weak point (a) gets a bound (D10).

Step 0 (§7) records the evidence the next time it happens.

---

## 2. What exists (checked)

| Item | Where | Fact |
|---|---|---|
| Boot SD block | `main.c:842–1483` | Mount, directory tail trim (`:884`), globals (`:911`), MIDI Learn, then per library: scan + `filesystem_createLibraryIndexBlocking()`. Instruments: `filesystem_createBootIndexBlocking()` (`:1131`). Then Bank / AutoSave / HCNAMES / Scene / Kit fallback loads |
| No-card branch | `main.c:1481–1483` | Empty (a comment only) |
| Default Scene content | `SceneData.c:1227` `scene_initialInstrumentTypes[]`; `scene_initAll()` `:1406` | All 16 Scenes are reset to Drum, Drum, Drum, Snare, Cymbal, HiHat with every slot through `instrumentManager_resetSlot()` (zeros, LFO voice `self`, target selectors off; S107 P2 adds the Colloid / Alkaline effect seed, not used by these four types) |
| Scene presence | `bank_init()` `BankData.c:173` | Present mask 1: only Scene 1 present at boot. `bank_setScenePresentMask()` publishes more |
| Root folder names | `storageTypes.h:44–48` | `Kit`, `Scene`, `Bank`, `Pattern`, `Instrument` |
| Instrument folders | registry, S107 P2 | One per family root: Drum, Snare, Cymbal, HiHat, Alkaline, Colloid, Tetrakt, Katran |
| Directory create | `afatfs_mkdir_lfn()` `asyncfatfs.c:6315` | Create **or open**. An existing directory is opened unchanged. A same-name **file** is refused (`asyncfatfs.c:4695`, "a type mismatch is a real collision"). A scan I/O failure refuses (`:4778`) instead of creating |
| Instrument Load sources | `menu.c:1941` | KIT (the `kit` undo row), POOL (a library row), CHANGE (the `chg` row: a type change not yet committed; it commits row 000, `menu_instrumentLoadCommitChange()` `:10652`) |
| Empty type today | `menu_instrumentLoadRequestSelection()` `:10571` | With 0 rows it returns and does nothing, so a `chg` to an empty type cannot be committed |
| Instrument commit | `preset_startInstrumentApplyImage()` `presetManager.c:2670` | Takes a staged slot and commits it to a Scene mask. It publishes the Scenes present (`:2736`), sets the image, rebinds, and AutoSave-marks when asked. Used by file loads and the RAM undo restore (`preset_restoreInstrumentSnapshot()`) |
| Instrument names | `filesystem_residentInstrumentName()` `filesystem.c:36901` | Reads the HCNAMES RAM mirror; returns `Empty   ` when the mirror is invalid (no card) or the row is blank |
| HCNAMES sources | `filesystem.h:982–1016`; parser `filesystem_parseResidentSourceToken()` `filesystem.c:6747` | Tokens `-` inherit, `?` unknown, `@` direct, `x` empty Scene, `bNNN` Bank child, `NNN` slot. None means "a reset Instrument of the row's type" |
| Load/Save watchdog | `config.h:1024`, `filesystem.c:29549` | 12 s without progress ends a covered operation with ERROR |

---

## 3. Decisions (adopted as recommended, user 2026-12-01)

| # | Decision | Recommendation |
|---|---|---|
| **D1** | Which root folders boot creates | `Bank`, `Kit`, `Scene`, `Instrument` as you asked, **plus `Pattern`**. Pattern is a library read at boot the same way (`filesystem_requestScanPatterns()`, `main.c:1100`); leaving it out would keep route A/B's shape for Pattern browsing |
| **D2** | "Absolutely sure they cannot be overwritten" | The boot step **only ever creates a missing directory**. It never deletes, renames, truncates or writes inside an existing object. For each folder: (1) `afatfs_opendir_lfn()`, which never creates; (2) only if that returns NULL with the filesystem READY and not FATAL, `afatfs_mkdir_lfn()`. That call scans the parent again, opens a directory that exists after all, refuses a same-name file, and refuses on any read failure. A refusal is final for the boot: the library is reported unavailable (D7), with a bootlog record in DEV, and no retry. This is case-insensitive, as the readers are. It never writes `.hcindex`; the existing index steps do that |
| **D3** | Which Instrument folders | Every family root's folder (eight). Family members (`clx`, `alx`) have none of their own (S107 P2) |
| **D4** | When "-init-" is offered | In the Instrument **Load** browser for a type, as the one and only row, exactly when that type's library has **no usable file**: the folder is empty, or there is no card. A type with files shows only its files, as today. Never in Save; never in InstrumentMrp (Morph) mode, which loads a file into the Morph endpoint of the same type, and "-init-" is a type change, not an endpoint |
| **D5** | What "-init-" does | Commits `instrumentManager_resetSlot(type)` (the no-card boot's image: every value 0 except the LFO voice `self` and the target selectors off; for Colloid / Alkaline also the S107 P2 effect seed `0/40/0/64`) to the destination slot of every Scene in the Load mask, through `preset_startInstrumentApplyImage()`. The path is the same as a file load's: modulation owners cleared, image set, runtime rebound, the Scenes made present (non-empty), AutoSave-marked. No SD access. The Advanced cap holds, because the type list already skips types the mask can't take. This is the one way a slot's type changes without a file (an exception to S093 P4 F1, at your request) |
| **D6** | The slot's name after "-init-" | The Instrument's HCNAMES row gets the name `-init-` and a **new source token `i`** ("reset Instrument of this row's type"). The boot reader resolves `i` by resetting the slot to the row's type, never by opening a file. The **source token, not the name, decides**. A user *can* save a file named `-init-` (`filesystem_instrumentStemIsUsable()`, `filesystem.c:11967`, accepts any printable stem, `-` included). Such a file is an ordinary library row with a numbered or `@` source and loads as a file. In the browser the virtual `-init-` row appears only when the type has no file at all (D4), so the two never show together. Kit and Scene rows are unchanged |
| **D7** | No card (or a library that couldn't be made) | `filesystem_libraryAvailable()` (new) is false. Every Bank, Kit, Scene and Pattern Load list shows no rows and issues **no** SD request. Every Instrument Load list shows only `-init-` (D4). Save, Load:[Samples], Glo load and MIDI Learn save are refused at once with the existing error overlay, never an SD request. Nothing is ever mounted at runtime (unchanged rule) |
| **D8** | First Scene | Unchanged content: 3 Drum, 1 Snare, 1 Cymbal, 1 HiHat, reset. **New:** whenever boot restores nothing (no card, or a card with no restorable Bank / Scene / Kit / AutoSave), the six Instrument rows of Scene 1 are named `-init-` with source `i` in the RAM mirror, so the screen shows `-init-` and not `Empty`. The mirror becomes valid in RAM even without a card; it is never flushed without one |
| **D9** | "Kit non-empty" | A Kit has no presence of its own; it is part of its Scene. "-init-" making the Scene present is what makes the Scene and its Kit non-empty (D5) |
| **D10** | Weak point 1.2(a) | `menu_instrumentIndexLoadComplete()` retries a "DONE but not loaded" completion **once**. A second one shows the filesystem error overlay and releases the page. One retry counter (1 B): borrowed from existing Menu state if one is free, otherwise new SRAM1 `.bss` (approved, §6) |
| **D11** | Weak point 1.2(c) | The Instrument scan opens `/Instrument` case-insensitively, as the reader and the new boot step do |

---

## 4. Design

### 4.1 Boot: make the library folders (D1–D3)

A new blocking boot step, `filesystem_ensureLibraryFoldersBlocking()`, in `main.c`:
- **when:** right after the directory tail trim (`main.c:884`) and before `preset_loadGlobals()` (`:911`),
  so every later scan, index and load sees the folders. That keeps the MEMORY boot-order
  rule: trim, then everything that reads directories;
- **order:** it walks root → `Bank`, `Kit`, `Scene`, `Pattern`, `Instrument`, then
  `Instrument/` → each family root's `storage_directory`, with D2's open-then-create rule
  for each;
- **failures:** it records per library whether it is available. A library whose folder
  couldn't be opened or made is unavailable for the session (D7). The other libraries
  carry on;
- **cost:** bounded: one open per folder (13) and, on a fresh card, 13 directory creates,
  before audio;
- **D11** goes in with it: the scan's open of `/Instrument` becomes case-insensitive.

The existing runtime recovery (route B) stays as the safety net for a card edited on a
computer mid-session. That isn't reachable without a power cycle (MEMORY: nothing remounts
at runtime), but it costs nothing to keep.

### 4.2 Library availability (D7)

- `filesystem_libraryAvailable(kind)` (new): false when the mount failed
  (`fs_last_mount_result != FS_MOUNT_RESULT_READY`, `filesystem.c:2263`) or when 4.1
  marked that library unavailable.
- Every library request checks it first and refuses without starting an operation:
  - the index loads (`filesystem_requestLoadInstrumentIndex()`, Kit / Scene / Bank /
    Pattern index requests);
  - the scans, loads and saves;
  - copy/clear's SD steps.
- On the Menu side, a refused browse publishes an empty list at once (Bank / Kit / Scene /
  Pattern) or the `-init-` row (Instruments), with no `...`, no input lock and no error
  overlay.
- Save, Samples, Glo and Learn save show the existing error overlay.

### 4.3 The "-init-" row (D4, D5)

- **Menu:** the Instrument Load browser's row count for a type is
  `max(1, files)` when the library has no file (the one row is `-init-`) and `files`
  otherwise. Row 0 of an empty type renders `-init-`.
- **Commit:** a click (or the `chg` commit's positive turn) on that row calls the new
  `preset_initInstrumentForScenes(mask, slot, type)`. It builds a staged slot with
  `instrumentManager_resetSlot()` and commits it through
  `preset_startInstrumentApplyImage(..., mark_autosave_whole_instrument = 1)`, then names
  the rows (4.4).
- **Empty type:** `menu_instrumentLoadRequestSelection()` no longer returns silently on 0
  rows; it posts this commit.
- **Morph mode:** the Morph (InstrumentMrp) type list skips `-init-` (D4).
- **Undo row:** the `kit` row works as today. Its snapshot is the slot before the
  "-init-", so the existing undo restores it.

### 4.4 Names and provenance (D6, D8)

- **Token:** a new Instrument-row source `FS_RESIDENT_SOURCE_INSTRUMENT_INIT`, card token
  `i`, valid on Instrument rows only. It is parsed and formatted beside `@`
  (`filesystem_parseResidentSourceToken()` `:6747`, `filesystem_formatResidentNameLine()`,
  `filesystem_residentSourceValid()` `:6544`).
- **Resolution:** `filesystem_resolveResidentSource()` (`:6617`) and the boot readers
  (`filesystem_bootHcnamesAuthoritativeLoad()` `:34308`,
  `filesystem_bootReaderNarrowLoadInstrument()` `:33204`) resolve it as "reset this slot to
  the row's type", with no file open.
- **Name:** the row's name cell is `-init-`.
- **AutoSave** already carries the slot's type and every stored cell, so a power cycle
  restores an "-init-" slot through the record. HCNAMES matters only when there is no
  AutoSave winner.
- **No card:** the RAM mirror is made valid with Scene 1's six rows as `-init-` / `i`.
  The mirror's flush is refused (4.2).

### 4.5 Boot with no card (D7, D8)

The empty branch at `main.c:1481–1483` gets:
- the no-card availability state;
- the RAM-only name mirror of D8.

Scene content is already right (2, `scene_initAll()`).

---

## 5. Change list (the schedule will give lines and comment blocks)

| # | File | Change |
|---|---|---|
| C1 | `filesystem.c/.h` | `filesystem_ensureLibraryFoldersBlocking()` (4.1); per-library availability; `filesystem_libraryAvailable()` |
| C2 | `main.c` | Call C1 after the trim (`:884`); fill the no-card branch (`:1481–1483`) |
| C3 | `filesystem.c` | The availability check at the head of every library request (4.2) |
| C4 | `filesystem.c` | `filesystem_scanInstruments_tick()` phase 1: case-insensitive `/Instrument` (D11) |
| C5 | `filesystem.c/.h` | Source token `i` (`FS_RESIDENT_SOURCE_INSTRUMENT_INIT`): parse, format, validate, resolve, boot readers; the no-card RAM mirror (4.4) |
| C6 | `presetManager.c/.h` | `preset_initInstrumentForScenes()` (4.3) |
| C7 | `menu.c` | Instrument Load: the `-init-` row (count, render, commit, `chg` path, Morph exclusion); empty lists without a request when a library is unavailable; Save / Samples / Glo refusal; D10's one-retry bound |
| C8 | host laws (new module, name in the schedule) | The token's parse / format round trip and row validity; the browser row count rule (`max(1, files)` only when there are no files); the staged "-init-" image equals `instrumentManager_resetSlot()`'s |

**Not changed:** the Instrument file format; AutoSave's format; the DSP; the Scene
defaults' content.

---

## 6. Costs

- **RAM (approved, user 2026-12-01):** at most 2 B SRAM1 `.bss`:
  - availability flags: 1 B (a bit per library: Bank, Kit, Scene, Pattern, Instrument
    root, plus one "card mounted" bit; the eight Instrument type folders share the
    Instrument bit or take a second byte only if the schedule shows a need, still within
    the approval);
  - D10's retry counter: 0–1 B (0 if an existing Menu byte can carry it).

  The schedule reports the exact figure and owner.
- **Flash (approved):** est. 1–2 KB (the boot step, the request checks, the token, the
  Menu row and commit). Headroom at `42cf3e9d` is 19,460 B (DEV image 734,204 B;
  `link_budget.py` warns below 16,384 B).
- **CPU:** none on the audio path. Boot: 13 directory opens; on a fresh card also 13
  creates.

---

## 7. Device steps and tests (user)

**Step 0 (evidence for §1, optional; on the current S107 P2 image, before flashing P3):**
1. Rename one Instrument folder on a copy of the card (e.g. `Katran` → `KatranX`).
2. Browse Load → Katran until it locks.
3. Power off and copy `asavetrc.bin` (DEV) off the card.

The AutoSave trace stage `INSTRUMENT_ENTRY` records each index request and completion:
- a repeating request / complete pair is route B(a);
- one request and then a `W…` error is a stall;
- nothing after the request is an SPI or AsyncFATFS hang.

**Tests on the P3 image:**
1. **Fresh card** (only `settings.cfg`, or empty): boot creates `Bank`, `Kit`, `Scene`,
   `Pattern`, `Instrument` and the eight Instrument folders. Load: Bank / Kit / Scene /
   Pattern lists are empty; every Instrument type shows only `-init-`.
2. **Nothing overwritten:** on a full card, list every file with its checksum on a computer
   before and after one boot. Example for Windows Git Bash:
   `find /e -type f | sort | xargs md5sum > before.txt`.
   The lists are identical apart from AutoSave / trace / settings files. Then:
   - put a **file** named `Kit` (no extension) at the root of a card with no `Kit` folder,
     and boot: the file is untouched, no second `Kit` appears, and Kit Load is empty;
   - repeat with a file named `Katran` inside `Instrument/`.
3. **Mixed case:** a card with `instrument/` (lower case): one folder, no duplicate, every
   type browses.
4. **"-init-" on an empty folder:** empty `Instrument/Katran/` and boot.
   - Load → Katran shows `-init-` only, and committing it makes the slot a Katran with
     reset values, named `-init-`.
   - With the Load mask on an empty Scene, that Scene becomes present (selectable, lit).
   - A power cycle keeps it (AutoSave); with AutoSave off, HCNAMES `i` restores it.
   - The `kit` row undoes it.
5. **Types with files:** no `-init-` row (D4).
6. **Advanced cap:** `-init-` of ColAdv in a Scene that already has two Advanced types:
   ColAdv isn't offered (the existing type-list rule).
7. **No card:**
   - boot shows Scene 1 with Drum ×3, Snare, Cymbal, HiHat, each named `-init-`;
   - Bank / Kit / Scene / Pattern Load lists are empty and respond at once;
   - each Instrument type offers `-init-`, which works;
   - Save, Samples and Glo show the error overlay at once;
   - no 12 s wait anywhere.
8. **Mid-session folder removal is not supported** (nothing remounts), but the runtime
   recovery still bounds it: rename a folder on a computer, boot, browse; the browse
   completes or errors within the watchdog, and never loops (D10).

---

## 8. Order of work (for the schedule)

| Step | What | Gate |
|---|---|---|
| 1 | C1, C2, C4 (boot folders, case fix) | build; test 1–3 on the device |
| 2 | C3 + the no-card branch of C2 (availability) | build; test 7's Bank / Kit / Scene part |
| 3 | C5 (token, resolution, RAM mirror) | host laws (C8 token part); build |
| 4 | C6, C7 ("-init-" commit and Menu) | host laws (C8 rest); build; tests 4–7 |
| 5 | D10 | build; test 8 |
| 6 | Whole suite, flash and RAM figures | `make -k -C tools/dsp_test all` (only the two known failures), `link_budget.py` |

---

## 9. Statements this makes out of date (for you to update, if adopted)

- `MEMORY.md`:
  - Boot / Init Order (a library-folder step after the trim);
  - "a slot's type only changes by loading a file" (now "or by `-init-`");
  - SD architecture (no-card operation);
  - a Binding Rule for D2's create-only folder rule.
- `FILESYSTEM_SPEC.md`: the boot folder step, library availability, the `i` source token,
  the case-insensitive `/Instrument` scan.
- `MENU_UI_SPEC.md`: the `-init-` row; empty libraries; no-card behaviour.
- `MODULE_INTERCHANGE_SPEC.md` "Boot / Init Order": the new step.
- `BANK_PRESET_ARCHITECTURE.md`: `preset_initInstrumentForScenes()`; Scene presence from
  `-init-`.

---

## 10. Handoff for the code deep dive (next session)

Everything below was read from `42cf3e9d` in the session that wrote this plan. The next
session starts from here and writes `S107_P3_IMPLEMENTATION.md`: every change by file,
line, and add / remove / modify, each with an adjacent comment block (what, why, inputs,
outputs, accessors, affiliates), in the form of `S107_P2_IMPLEMENTATION.md`.

### 10.1 State of the decisions

- D1–D11: adopted as recommended (user, 2026-12-01).
- RAM: up to 2 B SRAM1 `.bss` approved (§6). Flash: about 1–2 KB approved.
- The `-init-` row exists in Instrument **Load** only. Not in Save, not in InstrumentMrp.
- Card token for the new source: `i`. A free value for `FS_RESIDENT_SOURCE_INSTRUMENT_INIT`
  is **`0x1ffa`** (checked: no `0x1ffa` in `Core/`). It must stay inside the 13-bit value
  field (`FS_RESIDENT_SOURCE_VALUE_MASK 0x1fff`), above the Bank-child range
  (`0x1000..0x13E8`) and below the existing specials (`0x1ffb` EMPTY .. `0x1fff` INHERIT,
  `filesystem.h:982–1016`), so the REFRESHED (`0x2000`) and DIRTY (`0x8000`) flags are
  untouched. It is valid on Instrument rows only.

### 10.2 Code map (lines at `42cf3e9d`)

**Boot (`main.c`)**

| What | Line |
|---|---|
| `boot_showFilesystemStage()` (boot screen stage numbers 1..13) | 587 |
| `filesystem_initCardAndMountBlocking()` call; `sd_ok` | 842 |
| `filesystem_bootDetectedUnsupportedCard()` | 843 |
| `filesystem_trimDirectoryTailsBlocking()` call (insert C1's call after it) | 884 |
| `preset_loadGlobals()` | 911 |
| `filesystem_setAutosaveEnabled()`: AutoSave is enabled only inside the card branch, so it is already off without a card | 918 |
| Kit / Scene / Bank / Pattern scans and `filesystem_createLibraryIndexBlocking()` | 955–1113 |
| `filesystem_createBootIndexBlocking()` (Instrument indexes) | 1131 |
| `filesystem_enableRuntimeSettingsWrites()`, only with a card | 1480 |
| No-card branch (C2, D8) | 1481–1483 |

**Filesystem (`Core/Hardware/SD/filesystem.c` / `.h`)**

| What | Line |
|---|---|
| `filesystem_setIdentityName()` / `filesystem_identityName()`; identity rows `FS_IDENTITY_INSTRUMENT_ROW_0 + slot` (`filesystem.h:965`) | 1256 / 1291 |
| `FS_HCNAMES_MIRROR_INVALID / VALID / PUBLISH_PENDING`; `hcnames_mirror_valid` | 1123–1126 |
| `fs_last_mount_result` (set in `filesystem_initCardAndMountBlocking()`, 27875; values `filesystem.h:88–93`) | 2263 |
| `filesystem_residentInstrumentRow()` | 6399 |
| `filesystem_residentSourceValid()` | 6544 |
| `filesystem_setResidentSource()` | 6578 |
| `filesystem_resolveResidentSource()` | 6617 |
| `filesystem_parseResidentSourceToken()` (`-`, `?`, `@`, `x`, `bNNN`, `NNN`) | 6747 |
| `filesystem_setResidentRefreshed()` | 7046 |
| Formatter `filesystem_formatResidentNameLine()` (prototype 1751, body 24920; the HCNAMES writer calls it at 7837) | 24920 |
| `filesystem_beginInstrumentIndexRecovery()` | 4641 |
| `filesystem_createBootIndex_tick()` phase 6: the type-folder create (runtime rebuild only, `:4952`) | 4939 |
| `filesystem_loadInstrumentIndex_tick()` (phase 7 missing folder → phase 24) | 5208 |
| `filesystem_instrumentStemIsUsable()` (accepts `-`) | 11967 |
| A file Instrument Load publishes the identity name and `INSTRUMENT_DIRECT` source; `-init-` copies this pattern with `-init-` and the new token | 17916–17932 |
| The row is marked refreshed after the load | 17957–17961 |
| `filesystem_scanInstruments_tick()` phase 1, case-sensitive `/Instrument` (D11) | 23787 / 23800 |
| `filesystem_trimDirectoryTailsBlocking()`: the model for a blocking boot step (boot-log arm, poll loop, `filesystem_blockFsOk()`) | 24545 |
| `filesystem_installUserContentBlocking()` (Samples; already refuses when `!filesystem_blockFsOk()`, so the Menu shows "Failed" after its 1 s suspend window) | 26589 |
| The Load/Save watchdog | 29549 |
| `filesystem_start()`: no mount check today | 30495 |
| `filesystem_createBootIndexBlocking()` | 30668 |
| Boot readers: `filesystem_bootReaderNarrowLoadInstrument()`, `filesystem_bootHcnamesAuthoritativeLoad()` | 33204 / 34308 |
| `filesystem_createLibraryIndexBlocking()` | 34551 |
| `filesystem_requestMidiLearnWrite()` (called from `MidiLearn.c:278`, `:336`) | 35431 |
| `filesystem_requestScanKits/Scenes/Banks/Patterns()`, `filesystem_requestScanBankScenes()` | 35448–35499 |
| `filesystem_requestLoadInstrumentIndex()` (S107 P2 maps the type to its family) | 35937 |
| `filesystem_requestReloadLibraryIndex()` | 35971 |
| `filesystem_requestLoadKit/Scene/Bank/PatternIndex()` | 36014–36043 |
| `filesystem_residentInstrumentName()` (returns `Empty   ` when the mirror isn't VALID) | 36901 |
| `filesystem_bootDetectedUnsupportedCard()` | 37215 |

The C3 refusal sites are every public `filesystem_request*()` that starts an SD
operation. Enumerate them in the deep dive from `filesystem.h`; the list above holds the
library ones. Copy/clear reaches the facade through `filesystem_requestCopyResidentNames()`
(`copyClearService.c:1742`).

**AsyncFATFS (`asyncfatfs.c`)**

| What | Line |
|---|---|
| `afatfs_mkdir_lfn()`: create **or open**; a same-name file is refused | 6315; collision 4695 |
| Create path: a scan I/O failure refuses | 4778 |
| `afatfs_opendir_lfn()` (never creates) | 6362 |
| `afatfs_chdir(NULL)` returns at once even with no card; the first sector read is where a no-card operation stops | — |

**Menu (`Core/Menu/menu.c`)**

| What | Line |
|---|---|
| `MENU_INSTRUMENT_PROVISIONAL_COUNT` 1000 (the count shown while busy) | 248 |
| Instrument Load source enum (KIT / POOL / CHANGE) | 1942 |
| `menu_loadSamplesModal()` | 1134 |
| `menu_showFilesystemErrorOverlay()` | 8277 |
| `menu_instrumentIndexReady()` | 8679 |
| `menu_instrumentIndexLoadComplete()`; the D10 retry | 8721; 8804–8807 |
| `menu_requestInstrumentIndexLoad()` (index request at 9741) | 9692 |
| `menu_requestKitEntryNames()` (Kit index request at 9850) | 9766 |
| Scene index request | 10193 |
| `preset_loadBank()` | 10027 |
| Library index reloads | 8418, 10345 |
| `filesystem_requestScanBankScenes()` (Bank preview) | 10514 |
| `menu_instrumentLoadClampIndex()` | 10520 |
| `menu_instrumentLoadRequestSelection()` (returns on 0 rows at 10572; the load calls at 10578 / 10583) | 10543 |
| `menu_instrumentTypeSelectableForMask()` | 10621 |
| `menu_instrumentLoadCommitChange()` (`chg`) | 10652 |
| `menu_instrumentLoadRefreshBaseType()` | 10665 |
| `menu_instrumentLoadStepType()` | 10744 |
| Instrument Save calls | 10899–10907 |
| Bank Save | 11711 |
| Instrument browser render (empty count while busy → provisional) | 14745–14800 (count at 14763) |
| Other Save / Load OK switch (Drumset 17716, Scene 17728, Pattern 17772, Globals save 17776, Globals load 17846, Samples 17850) | 17700–17850 |
| Instrument lower-row knob handler (`chg` commit, count use) | 17440–17500 (count at 17463) |
| Kit loads | 8444 (Normal), 8624 (Morph) |

**Preset and Bank**

| What | Line |
|---|---|
| `on_instrument_load_complete()` | `presetManager.c:577` |
| `preset_startInstrumentApplyImage(staged, mask, slot, source_slot, expected_type, mark_autosave_whole_instrument)`; it marks the Scenes present at 2736 | `presetManager.c:2670` |
| `preset_restoreInstrumentSnapshot()`: the model for a staged-slot commit with no file (it passes `mark` 0; "-init-" passes 1) | `presetManager.c:2957` |
| `preset_loadInstrumentForScenes()` (the file path; it sets the `pm_*` request state) | `presetManager.c:4835` |
| `bank_init()`, present mask 1 | `BankData.c:159`, `:173` |
| `scene_initialInstrumentTypes[]`, `scene_initAll()` | `SceneData.c:1227`, `:1406` |

### 10.3 Open questions for the deep dive (answer from the code, not the user)

1. How the Menu learns the result of a Preset-side commit that has no filesystem
   operation (the `-init-` commit). Model it on the undo restore's flow through
   `menu_tickInstrumentApply()` (`menu.c:874`) / `menu_pollPresetStatus()` (`menu.c:19623`).
2. Where the exit-time HCNAMES writer reads the identity rows and sources, so a `-init-`
   row (name `-init-`, source `i`) reaches `.hcnames` on a card and stays RAM-only without
   one.
3. The exact refusal behaviour of each Menu entry point when
   `filesystem_libraryAvailable()` is false:
   - empty list with no request (Bank / Kit / Scene / Pattern browsers, the Bank preview);
   - `-init-` (Instrument);
   - error overlay (every Save, Glo load, Samples, Learn write).

   The Samples modal must check before its 1 s audio suspend.
4. How the Pattern library's Load list shows "no rows" today (it is included by D1).
5. Whether `filesystem_tick()` needs an early exit when no card is mounted; once every
   request refuses (C3), nothing should start an operation. Check the autonomous starters:
   AutoSave (already disabled), settings writes (already disabled), the trace flush
   (DEV), the Pattern AutoSave drain.
6. A byte for D10's retry counter: find a free bit in existing Menu state, or report the
   new byte against the §6 approval.

### 10.4 Method that worked for S107 P1 / P2 (reuse it)

- **Write the schedule's code into a scratch copy, not the repo.** Use
  `git archive HEAD | tar -x -C <scratch>`, plus `git init` there for diffs.
  - The scratchpad path contains spaces through the repo symlink: quote paths, and
    pass include lists with zsh `${=VAR}`.
  - Background builds must use the tool's background mode, not `&`.
- **Keep the edits in one Python spec** (id, change number, file, kind, anchor, text).
  The same spec applies the edits by exact anchor (each must match once in the base) and
  generates the schedule's code blocks and line numbers. A final check confirms every
  anchor and text is in the document.
- **Build and measure:**
  - `make -j8 all` DEV, then a release build (`DEV_MODE_LOGGING 0`, `config.h:88`) in a
    second copy;
  - compare the warning sets against the baseline logs;
  - `link_budget.py` figures (`make all` prints them);
  - `arm-none-eabi-size build/lxr02.elf` for `.bss`.
- **Baseline at `42cf3e9d`:**
  - DEV flash 734,204 B (headroom 19,460 B);
  - release 716,592 B;
  - ITCM 15,424 B;
  - `.bss` 428,028 B.
- **Host tests:**
  - `make -k -C tools/dsp_test all` has two known failures, `voice_control` (14) and
    `alkaline` AL-OD0;
  - `make -C tools/dsp_test special_tags`.
- **New host laws** follow `tools/dsp_test/modules/storage_family.c` (S107 P2):
  - extract the firmware text with `extract.py` (`--func`, `--object`, `--typedef`,
    `--macro`);
  - use stand-in types for anything holding a pointer (`ParamDescriptor` is 20 B on the
    target and larger on the 64-bit host, so the firmware headers don't compile there);
  - compile with `-fshort-enums`;
  - add break builds whose `sed` is checked to have applied.
- **Rules:** comment blocks name functions and sessions, never schedule IDs. A plan or
  schedule never edits `MEMORY.md` or `knowledge_files/`. The user commits; don't suggest
  commits.
