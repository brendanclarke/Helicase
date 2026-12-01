# S107 P2 — One file type for Basic and Advanced Colloid / Alkaline: plan

**Date:** 2026-12-01. **Branch:** `dev-ph8-generators`. **Base:** HEAD `137c4d0e` (S107 P1
committed), clean tree. Every line number below is for that tree, and each one was read
from it. **Status:** plan. No source is changed by this document. **Source:**
`DRAFT_BASIC_ADVANCED_FILETYPE.md` (S103 P7 revision 2, written 2026-11-25 against the
S103 P6 tree); §R0 lists what had to change. **Gate:** host laws (§6), then the device
(§9).

**Requests (user):**
- **2026-11-24:** Colloid and Alkaline each get one library folder and one file type for
  their Basic and Advanced forms, with the extensions `.col` and `.alk`.
- **2026-11-25 (R-HOLD):** a Basic Colloid / Alkaline keeps the effect rows it loads,
  without showing, changing or using them, so a Basic load and re-save of an Advanced file
  doesn't overwrite them.
- **2026-12-01 (this objective):** "a single file that handles advanced and basic forms of
  alkaline and colloid — the effects should be pass-through for the basic type: ignored for
  the instrument's parameters, not appearing in the menu, but retained and saved the same
  as loaded if the basic type is saved."

**Binding rules that apply** (`MEMORY.md`): no backward compatibility, ever (no
migration, aliasing or converters); the type registry is the storage schema; a slot's type
only changes by loading a file; Load/Save never freezes, and runtime SD work stays
asynchronous; Names in RAM (S090 P1); AutoSave validators probe exact lengths; every code
change carries an adjacent comment block. No step here edits `MEMORY.md` or
`knowledge_files/` (§10 lists what goes out of date).

---

## R0 — What changed from the draft (checked against `137c4d0e`)

1. **Line numbers re-anchored.** S104–S107 moved most anchors. The registry, the engine
   map and the descriptor counts are unchanged: `col` 59, `clx` 63, `alk` 31, `alx` 35,
   with the effect rows at 59..62 / 31..34.
2. **New issue I10: the filename builder uses the token, not the registry's
   extension.** `storage_instrumentTypeExtension()` (`storageTypes.c:442`) returns
   `type_text`. Every Instrument filename the firmware builds comes from it:
   - Kit member leaves (`storage_makeSavedInstrumentFilename()`, `:466`, ext at `:473`;
     `storage_makeSavedInstrumentDisplayFilename()`, `:901`, ext at `:908`);
   - the root Instrument Save name (`filesystem_makeCanonicalInstrumentName()`,
     `filesystem.c:12221`);
   - the reserved temporary names (`filesystem.c:11809`, `:11865`, `:11946`).

   The draft changed only the registry row's `.extension`. A `clx` save would then have
   written `foo.clx` into `Colloid/`, and every Kit with a `clx` slot would have failed its
   own check (`storage_kitsetFinalize()` matches against the registry extension). C3 now
   changes the builder as well.
3. **The parser does not clamp.** `storage_instrumentParseLine()` stores the plain
   `storage_parseU8()` value (`storageTypes.c:2398`, stored at `:2405`, `:2411`), unlike what the draft's I9
   said. That is harmless here: the runtime write clamps `fx_type` to `ADV_FX_COUNT − 1`
   (`InstrumentManager.c:5396`; `ADV_FX_COUNT` 2, `InstrumentManager.h:345`), and a held
   row is never applied on a Basic slot.
4. **More registry-wide loops.** There are five iteration sites, not the draft's four
   (§2.8). The other `registryEntryAt()` uses look up one type and need no change.
5. **The browser fix is redesigned (C9).** The draft's "classify against the active
   cache type first" touched two record paths. Instead, the Instrument name cache becomes
   **per folder**: it is tagged with the file family, and the 15 sites that tag or compare
   `fs_list_cache_type` compare families. The classifier already returns the family
   (`col` is registry row 5 before `clx` at 7; `alk` is row 4 before `alx` at 8), and the
   self-check asserts that order. The Menu keeps passing `clx` / `alx` and is not changed.
6. **The load commit is verified, with no change.** A loaded Instrument reaches the
   Scene by whole-struct copy (`presetManager.c:2732`, `filesystem.c:33176`), and so does a
   slot copy (`presetManager.c:4005`). Held cells survive both.
7. **The AutoSave restore does not reset the slot** before copying
   (`autosave_applyInstrumentPayload()`, `Autosave.c:1765`, loop at `:1800`). It must
   widen, as the draft said. Otherwise, after a power cycle, an unsaved Basic load would
   come back holding the Kit file's effect values instead of the loaded ones.
8. **New question Q6 (seed both classes).** An Advanced slot can now load every
   pre-merge Basic file, and those carry no `fx_*` rows (for example
   `SD_CARD_WT/Instrument/Colloid/PsiDoom.col`). With the draft's zero reset such a load
   gets `fx_mix` 0, so switching the effect on later would make no sound. Recommended: the
   reset seeds the held seed for every family member (D4 revised). See §11.
9. **Card images.** `SD_CARD_WT/` holds `ColAdv/init.clx` and `AlkAdv/init.alx` as well
   as `SD_CARD/`. No `kitset.kcg` in either tracked image has an Advanced slot, so I7
   costs nothing on those cards. Your physical card may differ.
10. **Checks and tools.** The `special_tags` target (`tools/dsp_test/Makefile:1298`)
    names no Advanced file; only the generators' `OUT_ADV` jobs change
    (`make_init_col.py:51`, `:124`; `make_init_alk.py:40`). `check_special_tags.py` keeps
    its `CLX` / `ALX` table mapping (`:44`, `:48`).
11. **`S103_KATRAN_NOISE_SYNTH.md` no longer exists;** it is dropped from §10.
12. **A `MEMORY.md` inaccuracy:** the Colloid binding line says "63 descriptors (Basic;
    was 59 before S099)". The Basic type has 59 and the Advanced 63 (§10).

---

## 0. Decisions

D1–D6 were approved on 2026-11-25 (Q1 yes; Q2–Q5 as recommended; R-HOLD). They are
kept as written, except that D4 has an open revision (Q6). D7 is new.

| # | Decision |
|---|---|
| **D1 (Q1)** | Two Load / Save type entries per family remain (**Colloid** / **ColAdv**, **Alkaline** / **AlkAdv**), both over one folder. The entry you load from sets the slot's class; the two-per-Scene Advanced cap is unchanged |
| **D2 (Q2)** | The file header carries the family token (`type=col` / `type=alk`) for both classes. A header `clx` / `alx` is refused (no compatibility) |
| **D3 (Q3)** | The shipped `init.col` / `init.alk` carry the effect rows as `init.clx` / `init.alx` have them today: `fx_type` 1 (Juno I on), `fx_rate` 40, `fx_depth` 0, `fx_mix` 64 (checked: `SD_CARD/Instrument/ColAdv/init.clx:65–68`, `AlkAdv/init.alx:37–40`) |
| **D4 (Q4, revised by R-HOLD; Q6 open)** | A reset slot's effect rows start from a fixed seed: `fx_type` 0 (off), `fx_rate` 40, `fx_depth` 0, `fx_mix` 64; Morph `40 / 0 / 64`. As approved, Basic resets only. **Q6 (recommended): every family member's reset** |
| **D5 (Q5)** | Kits / Scenes / Banks holding a ColAdv or AlkAdv slot saved since S099 stop loading (I7). Accepted under the standing rule; no converter |
| **D6 (R-HOLD)** | A Basic slot **holds** the four effect cells. It loads them from the file, keeps them through AutoSave, the Instrument-Load undo snapshot and the load-time Morph fallback, and writes them back on every save, Morph Save included, exactly as loaded. It **never shows, changes or applies** them: every Menu, MIDI, modulation, automation, Morph and runtime path stays bounded by the Basic type's own row count |
| **D7 (new, R0 item 5)** | The filesystem's Instrument name cache is per folder: tagged with the file family and compared by family. `clx` / `alx` are mapped to their family at every comparison; the Menu is unchanged |

---

## 1. Summary

| Item | Plan |
|---|---|
| **What merges** | **Storage only.** `clx` / `alx` keep their runtime types (Advanced class, the cap, the effect), but read and write the family's folder, extension and header: `Instrument/Colloid/*.col`, `Instrument/Alkaline/*.alk` |
| **What stays distinct** | The slot's type token in `kitset.kcg` (`filesystem.c:19497`), HCNAMES, AutoSave and MIDI Learn: `col` / `clx`, `alk` / `alx` |
| **The key idea** | Two row counts per type. `descriptor_count` (unchanged) bounds everything a user or the DSP touches. A new **storage row count**, the family's widest table, bounds what storage carries: 63 for both Colloid types, 35 for both Alkaline types. Members share one descriptor array (`colloid_param_descriptors`, `alkaline_param_descriptors`), so the held rows have descriptors on a Basic type too. For every type outside the two families the two counts are equal, so nothing changes for them |
| **Load** | Both classes store all 63 (35) rows into the staging slot. A Basic slot then applies only its own 59 (31) |
| **Save** | Both classes write all 63 (35) rows. A Basic slot writes its held rows unchanged in `[params]` and `[morph]`, also on a Morph Save |
| **CPU / RAM** | No DSP change; 0 B RAM. Flash: one family table (11 B) plus code, est. under 1 KB. Headroom at `137c4d0e` is 20,308 B (DEV image) |

---

## 2. What exists (code, `137c4d0e`)

### 2.1 Registry, engine map, rows

- `instrument_registry[]` (`InstrumentManager.c:59–153`; struct
  `instrument_registry_entry_t`, `InstrumentManager.h`, fields `type type_text
  display_label extension storage_directory type_flags descriptors descriptor_count
  menu_pages menu_page_count switch_row_plus1`).

| Type | Row | Token | `.extension` | Folder | `descriptor_count` | Table |
|---|---|---|---|---|---:|---|
| `ALK` | `:85` | `alk` | `.alk` | `Alkaline` | 31 | `alkaline_param_descriptors` |
| `COL` | `:95` | `col` | `.col` | `Colloid` | 59 | `colloid_param_descriptors` |
| `CLX` | `:120` | `clx` | `.clx` | `ColAdv` | 63 (`ColloidParameters.h:31`) | the same array |
| `ALX` | `:131` | `alx` | `.alx` | `AlkAdv` | 35 (`AlkalineParameters.h:27`) | the same array |

- The `clx` / `alx` row comments still say "five chorus rows (64)" / "seven chorus rows
  (38)": stale since S099 P2. C2 corrects them.
- The effect rows follow `@advanced-rows` (`ColloidParameters.c:395`, rows at
  `:414–421`; `AlkalineParameters.c:313`, rows at `:323–329`). `fx_type` is
  `ROW_SELECT_FIXED_SPECIAL` (not morphable); `fx_rate`, `fx_depth`, `fx_mix` are `ROW`
  (morphable).
- The engine map: `instrument_engine_of[]` (`InstrumentManager.c:170–182`,
  `clx → col`, `alx → alk`).
- `instrumentManager_typeFromText()` `:796`; `filenameMatchesType()` `:892` (uses the
  registry `.extension`); `storageDirectory()` `:917`.

### 2.2 Filenames, header, Kit check

- **Builder:** `storage_instrumentTypeExtension()` (`storageTypes.c:442`) returns the
  token. It is used at `storageTypes.c:473`, `:908` and `filesystem.c:11809`, `:11865`,
  `:11946`, `:12221` (R0 item 2).
- **Header:** written as `type=<token>` (`storageTypes.c:1117`); checked
  `fromText(value) != expected_type` (`:2335`).
- **Kit check:** `storage_kitsetFinalize()` (`:2249`) rejects a Kit whose member's
  filename doesn't match its type's registry extension (`:2261`).

### 2.3 Load

- `storage_instrumentParseLine()` (`storageTypes.c:2293`) looks each key up through
  `instrumentManager_descriptorIndexByKey()` (`InstrumentManager.c:958`, bounded at
  `:968`, call at `storageTypes.c:2347`). An unknown key is skipped, so a Basic slot
  drops `fx_*` today. Values are not clamped (R0 item 3).
- The staging slot is reset first through `instrumentManager_resetSlot()`
  (`InstrumentManager.c:1146`): a `memset` of the whole slot, then a loop to
  `descriptor_count` (`:1164`) that seeds the target-selector rows.
- No `[morph]` section: `storage_instrumentCopyMainToMorphFallback()`
  (`storageTypes.c:2440`, loop `:2450`).
- Commit: whole-struct copy (R0 item 6).

### 2.4 Save

`storage_formatInstrumentLineView()` (`storageTypes.c:1074`) is the one writer: root
Instrument Save, Kit member files and InstrumentMrp Save. Its row walks are at `:1124`
(`[params]`) and `:1158` (`[morph]`). On a Morph Save,
`storage_valueForInstrumentSaveSection()` (`:1026`) writes
`storage_interpolateMorphEndpoint()` for every morphable row in both sections.

### 2.5 AutoSave (`Core/Bank/Scene/Autosave.c`)

- **The record:** 72 B per endpoint (`AUTOSAVE_INSTRUMENT_PARAMETER_BYTES`,
  `Autosave.h:75`), so 63 / 35 rows fit.
- **Bounded by `descriptor_count`:**
  - getter `autosave_getLivePayloadByte()` (`:1151`; Normal `:1407`, Morph `:1430`);
  - apply `autosave_applyInstrumentPayload()` (`:1765`, loop `:1800`, no reset first);
  - `autosave_instrumentMarkerBase()` (`:2007`, bound `:2025`);
  - the whole-instrument mark loops (`:2205`, `:2236`);
  - `autosave_markWholeInstrumentDirty()` (`:2243`, loops `:2276`, `:2297`).
- **The writer** (`filesystem.c:9709`) patches only the bytes the getter reports, so a
  byte reported nonexistent keeps what the record held before (I9).

### 2.6 The Instrument-Load undo snapshot

`pm_instrument_snapshot` (`presetManager.c:2875–2891`, 129 B) holds all 64 cells of both
endpoints. Its restores copy only the type's own rows:
`preset_restoreInstrumentSnapshot()` (`:2989`, reset then the loop) and
`preset_restoreInstrumentMorphSnapshot()` (`:3058`).

### 2.7 What keeps a Basic slot from showing, changing or using a row (no change)

Every lookup and write is bounded by `descriptor_count`:
- `instrumentManager_descriptor()` `:931`;
- `instrumentManager_descriptorByKey()` `:951`;
- `instrumentManager_descriptorIndexByKey()` `:958`;
- `instrumentManager_menuDescriptorIndex()` `:985`;
- `instrumentManager_descriptorIndexForBinding()` `:1106`;
- `instrumentManager_stepTargetForSlot()` `:1792`;
- `instrumentManager_descriptorIndexForPointer()` `:4083`;
- `instrumentManager_deltaOverlaySet()` `:6017`;
- `instrumentManager_writeRuntimeInternal()` `:504`;
- the Scene apply loops (`presetManager.c:1751`, `:1824`);
- the user copies Normal → Morph (`:2389`, `:5425`) and reset Morph to Normal (`:5367`).

The Basic pages list no effect cell. `instrumentManager_writeFxType()` (`:5394`)
switches on the slot type and returns 0 for anything but `clx` / `alx`.

### 2.8 Browser cache, scans, boot

- **One shared name cache with one type tag:** `fs_list_cache_type`
  (`filesystem.c:1952`). It is tagged or compared at `:2035`, `:4592`, `:11728`,
  `:12008`, `:12056`, `:12111`, `:12114`, `:12534`, `:12537`, `:23793`, `:23796`,
  `:30642`, `:35876` and `:35998`, plus its declaration.
- **The classifier** `filesystem_instrumentTypeFromFilename()` (`:11751`) returns the
  first registry row whose extension matches.
- **The record path** `filesystem_recordInstrumentFile()` (`:12063`) and the post-save
  refresh `filesystem_updateInstrumentCacheAfterSave()` (`:12484`) clear and re-tag the
  cache when the classified type differs.
- **`filesystem_cachedInstrumentCount()`** (`:11725`) returns 0 unless the tag equals
  the asked type: the ColAdv browser would count **0 files** (I2).
- **The five registry iteration sites** (each would visit the shared folder twice, I3):
  1. `filesystem_createBootIndex_tick()` all-types mode (advance at `:5060–5064`);
  2. `filesystem_scanInstruments_tick()` all-types mode (`:23786`; advance at `:23833`,
     `:23921`);
  3. `filesystem_createBootIndexBlocking()` (`:30602`, loop `:30631`);
  4. `filesystem_repairInstrumentNamesBlocking()` (`:31574`, loop `:31588`);
  5. the folder create in `filesystem_createBootIndex_tick()` (`:4942` `afatfs_mkdir_lfn`
     from the row; without a skip it would recreate `ColAdv/`).
- **Single-type lookups (no change; they follow the registry row's folder):**
  `:4581`, `:4869`, `:4885`, `:5002`, `:10685`, `:31514`.
- **Folder users** through `instrumentManager_storageDirectory()`: `:5172`, `:17667`,
  `:18081`, `:18097`, `:33145`, `:35871`.
- `.hcindex` rows are stems only (`filesystem_validateInstrumentIndexRow()`, `:11988`).
- The boot tail trim (`filesystem_trimInstrumentTreeBlocking()`, `:24403`) walks the
  card's real subfolders, not the registry.

---

## 3. Issues

| # | Issue | Effect if not handled | Resolution |
|---|---|---|---|
| **I1** | Two runtime types must remain | No way to make a slot Advanced | D1 |
| **I2** | The classifier picks the family row; the cache tag must match the asked type | The ColAdv / AlkAdv browser shows 0 files; each save or scan from the other class clears and re-tags the cache | D7, C9 |
| **I3** | Five registry loops would process each shared folder twice, and the folder create would recreate `ColAdv/` / `AlkAdv/` | Twice the boot SD work for those folders, a second identical `.hcindex` write, and empty Advanced folders on every card | C10 |
| **I4** | The header: `type=clx` in a `.col` file, and the strict equality check | Basic and Advanced couldn't read each other's files | D2, C3 |
| **I5** | A Basic save writes no effect rows; a Basic load drops them | A Basic load and re-save of an Advanced file loses its effect (what R-HOLD forbids) | D6: the storage row count (C2, C4–C7) |
| **I6** | One stem is one file now (`ColAdv/foo.clx` and `Colloid/foo.col` were two) | A same-named save from either class overwrites the other's file | Intended. With R-HOLD a Basic re-save keeps the effect it loaded |
| **I7** | No backward compatibility: `.clx` / `.alx` are no longer recognised | (a) `ColAdv/` / `AlkAdv/` files disappear from the browser. (b) Every Kit / Scene / Bank with an Advanced slot saved since S099 stops loading: its member `name<n>.clx` fails `storage_kitsetFinalize()`, and the Kit shows "-". (c) HCNAMES rows naming such files no longer resolve | D5; card preparation (§7). The tracked card images have no such Kit (R0 item 9) |
| **I8** | Storage paths that would drop held cells: `resetSlot()` (`memset`), AutoSave (getter, apply, marks), the snapshot restores, the Morph fallback | Held values vanish at the next power cycle, at an Instrument-Load undo, or in Morph for a file without `[morph]` | Each widened to the storage row count (C4–C7); `resetSlot()` seeds D4 (C5) |
| **I9** | Stale AutoSave bytes on the first boot after the update. Today the writer never patches a Basic slot's cells 59..62 (31..34), so the record holds whatever an earlier type in that slot, or the record's creation, left there | The first AutoSave restore after the update reads those bytes as held values. They are invisible and unused on the Basic slot, but a Basic save writes them, and an Advanced load of that file gets them. The runtime clamps `fx_type` (R0 item 3); `fx_rate` / `fx_depth` / `fx_mix` take any byte, as for any row | Accepted under the no-compatibility rule (Q7 gives the alternative). Card preparation §7 step 5. From the first mark after the update the record holds the real held values |
| **I10 (new)** | The filename builder returns the token (R0 item 2) | `clx` saves write `foo.clx` into `Colloid/`; every Kit with an Advanced slot fails its own check | C3 |

**No issue found in:** the `.hcindex` format; MIDI Learn; HCNAMES (slot token); the
Advanced cap; the DSP; the load commit (R0 item 6); every type outside the two families.

---

## 4. Design

### 4.1 The file family (C1)

`instrument_file_family_of[]`, beside the engine map (`InstrumentManager.c:170`). Every
type maps to itself, except `clx → col` and `alx → alk`. It is read through
`instrumentManager_typeFileFamily(type)`. It is a separate table from the engine map,
because "the same engine" and "the same file" are different promises.

### 4.2 The storage row count (C2)

`instrumentManager_storageRowCount(type)`: the largest `descriptor_count` among the
members of the type's family. That is 63 for `col` / `clx`, 35 for `alk` / `alx`, and
every other type's own count.

- It is valid only because a family's members share one descriptor array. The registry
  self-check asserts this.
- **`descriptor_count`** bounds what is shown, changed or used (§2.7, unchanged).
- **`storageRowCount()`** bounds what is stored, restored and written (§4.4–4.7).
- A **held row** is a row in `descriptor_count .. storageRowCount − 1`. Only a Basic
  member has any.

### 4.3 Folder, extension, header, filenames (C2, C3)

- The `clx` / `alx` registry rows take the family's extension and folder (`.col` /
  `Colloid`, `.alk` / `Alkaline`).
- `storage_instrumentTypeExtension()` returns the family's token, so every built
  filename uses the family's extension (I10).
- The header writer emits the family token. The header check accepts a header token
  only if it names a family root and that family equals the expected type's family (D2).
- `storage_instrumentTypeToText()` keeps returning the slot token, for Kit `type=`,
  HCNAMES, AutoSave and Learn.

### 4.4 Load (C4)

- `instrumentManager_storageDescriptorIndexByKey()` (new) searches
  `0..storageRowCount − 1`. The parser uses it, so a Basic slot finds `fx_*` and stores
  them in both endpoints of the staging slot.
- Nothing is applied at parse time. The later apply walks `descriptor_count`, so the
  held rows never reach the voice.
- With no `[morph]` section, the Morph fallback (C7) copies the held morphable rows too.
- A file without `fx_*` (every pre-merge Basic file) leaves D4's seed (C5).

### 4.5 Reset (C5)

`instrumentManager_resetSlot()` writes D4's seed into the family's effect rows: Normal
`0 / 40 / 0 / 64`; Morph and interpolation `40 / 0 / 64` for the three morphable rows.
As approved that applies to Basic resets only; with Q6 it applies to every family
member. The seed tables sit beside `@advanced-rows`: `colloid_fx_seed[4]` and
`alkaline_fx_seed[4]`, exported through each family's `Parameters.h`.

### 4.6 Save (C4)

`storage_formatInstrumentLineView()` walks `0..storageRowCount − 1` in both sections.
In `storage_valueForInstrumentSaveSection()`, the Morph-Save projection applies only to
rows below the type's `descriptor_count`. A held row writes Normal in `[params]` and
Morph in `[morph]`, as stored: a Basic slot doesn't use them, so it must not interpolate
them (D6). One writer serves Instrument Save, Kit members and InstrumentMrp Save.

### 4.7 AutoSave (C6) and the snapshot (C7)

- **AutoSave:** the getter (Normal and Morph), the apply, the marker base and the
  whole-instrument mark loops use `storageRowCount()` with the shared array's flags. For
  Advanced types and every other type the bound is unchanged.
- **The two snapshot restores and the Morph fallback** use `storageRowCount()`.

### 4.8 What stays bounded by `descriptor_count` (D6, no change)

Everything in §2.7: the Menu, the pages and every editor; MIDI CC / NRPN and Learn;
LFO / velocity targets and step automation; Morph and the user Normal ↔ Morph copies;
the Scene apply; `instrumentManager_writeFxType()` (type-gated).

### 4.9 Browser, scans, boot (C9, C10)

- **The cache is per folder (D7):** every tag write stores
  `typeFileFamily(type)`, and every tag compare compares
  `typeFileFamily(asked) == fs_list_cache_type`. The classifier's result is mapped
  through `typeFileFamily()` too, so it doesn't depend on registry order. The Menu still
  asks with `clx` / `alx` and gets the family's cache.
- **The registry loops (C10)** skip a row whose family is another type, including the
  folder create. A single-type request for `clx` / `alx` runs on the family's row
  (mapped at the request: `filesystem_requestLoadInstrumentIndex()` `:35854`, the
  rebuild `:4571`, the repair `:31499`).

### 4.10 Card image and generators (C11, C12)

- `make_init_col.py` / `make_init_alk.py` drop the `OUT_ADV` jobs and write one file
  each. `init.col` gets 63 rows and `init.alk` 35, under the header `col` / `alk`, with
  the effect as D3.
- `SD_CARD/Instrument/ColAdv/`, `AlkAdv/` and the same folders in `SD_CARD_WT/` are
  removed.
- `check_special_tags.py` keeps its `CLX` / `ALX` table mapping. The `special_tags`
  target is unchanged.

---

## 5. Change list (every edit with its adjacent comment block)

| # | File, place | Change |
|---|---|---|
| **C1** | `InstrumentManager.c` after `instrument_engine_of[]` (`:182`); `InstrumentManager.h` | `instrument_file_family_of[]`; `instrumentManager_typeFileFamily()` with its contract |
| **C2** | `InstrumentManager.c` / `.h` | `instrumentManager_storageRowCount()`. The registry rows `[CLX]` (`:120–124`) and `[ALX]` (`:131–135`) take the family's extension and folder, and their stale comments (`:113–119`, `:125–130`) are corrected. `instrumentManager_specialTagSelfCheck()` (`:5919`) asserts: each member shares its family root's descriptor array; the root is its own family; the root's registry row precedes its members |
| **C3** | `storageTypes.c` `storage_instrumentTypeExtension()` (`:442`); header writer (`:1117`); header check (`:2335`) | The family token as the extension (I10) and as the header; the family comparison with root-only header tokens (D2) |
| **C4** | `InstrumentManager.c` / `.h` (new lookup); `storageTypes.c` parser (`:2347`); writer walks (`:1124`, `:1158`); `storage_valueForInstrumentSaveSection()` (`:1026`) | `instrumentManager_storageDescriptorIndexByKey()`; the parser uses it; the two walks run to `storageRowCount()`; the Morph projection is limited to `index < descriptor_count` |
| **C5** | `InstrumentManager.c` `instrumentManager_resetSlot()` (`:1146`); `ColloidParameters.c/.h`, `AlkalineParameters.c/.h` | D4's seed; the two seed tables beside `@advanced-rows` |
| **C6** | `Autosave.c` `:1407`, `:1430` (getter), `:1800` (apply), `:2025` (marker base), `:2205`, `:2236`, `:2276`, `:2297` (marks) | `storageRowCount()` and the shared array's flags |
| **C7** | `presetManager.c` `preset_restoreInstrumentSnapshot()` (`:2989`), `preset_restoreInstrumentMorphSnapshot()` (`:3058`); `storageTypes.c` `storage_instrumentCopyMainToMorphFallback()` (`:2450`) | `storageRowCount()` (I8) |
| **C8** | `presetManager.c:2389`, `:5367`, `:5425` | **No code change.** One comment beside each loop: why it stays at `descriptor_count` (D6, held cells are never user-modified) |
| **C9** | `filesystem.c`, the 15 `fs_list_cache_type` sites (§2.8), and the classifier (`:11751`) | Family tag and family compare (D7, I2) |
| **C10** | `filesystem.c` the five iteration sites (§2.8) and the single-type request entry points `:4571`, `:31499`, `:35854` | Skip non-root rows; map a requested member to its root (I3) |
| **C11** | `tools/colloid/make_init_col.py`, `tools/alkaline/make_init_alk.py`; `SD_CARD/Instrument/`, `SD_CARD_WT/Instrument/` | §4.10 |
| **C12** | `tools/dsp_test/Makefile` | Target `storage_family` added to `all` and `.PHONY` |
| **C13** | `tools/dsp_test/modules/storage_family.c` (new) | The laws of §6. Extracted with `extract.py --func`, as `instrument_manager` (`Makefile:1130`) does: the registry accessors, `instrumentManager_resetSlot()`; from `storageTypes.c` the parser, the writer and their helpers (`storage_trimLeft` `:188`, `storage_streq` `:178`, `storage_splitKeyValue` `:220`, `storage_parseU8` `:250`, `storage_canonicalInstrumentKey` `:43`, `storage_formatLiteral` `:68`, `storage_formatAssignmentText` `:93`, `storage_formatAssignmentU8` `:157`, `storage_descriptorWritableInSection` `:1015`, `storage_valueForInstrumentSaveSection` `:1026`, `storage_interpolateMorphEndpoint` `:976`, `storage_instrumentTypeExtension` `:442`, `storage_kitsetFinalize` `:2249`); the AutoSave getter's instrument part and the apply; the two snapshot restores. The registry and the Colloid / Alkaline descriptor tables are compiled in; everything else is stubbed |

**Not changed:** the Menu; HCNAMES; MIDI Learn; the DSP; the load commit; every type
outside the two families.

---

## 6. Laws (C13)

| Law | What |
|---|---|
| **SF-FAM** | `typeFileFamily`: `clx → col`, `alx → alk`, every other type itself. Folder and extension are equal within a family. `storageRowCount`: 63 / 63 / 35 / 35 for `col clx alk alx`, `descriptor_count` for every other type. The self-check holds |
| **SF-NAME** | `storage_instrumentTypeExtension(clx)` is `col`, and `(alx)` is `alk`. A `clx` Kit member leaf ends `.col`. `filenameMatchesType("x.col", clx)` is 1 and `("x.clx", clx)` is 0 |
| **SF-HDR** | A `clx` slot's header is `type=col`. Parsing `type=col` with expected `clx` passes; `type=clx` with expected `col` or `clx` fails; `type=alk` with expected `col` fails |
| **SF-HOLD-LOAD** | An Advanced file (effect `1 / 77 / 2 / 99`, Morph rate 50) parsed into a `col` slot: cells 59..62 hold exactly those values, the Morph cells hold 50 (and, in the no-`[morph]` case, the fallback values), and every other cell is as for a `clx` parse |
| **SF-HOLD-SAVE** | That `col` slot saved: 63 `[params]` rows ending `fx_type=1 fx_rate=77 fx_depth=2 fx_mix=99`, and `fx_rate=50` in `[morph]`. A Morph Save at any amount writes the held cells unchanged. A load, save, load, save round trip is byte-stable |
| **SF-SEED** | `resetSlot(col)`: 59..62 = `0 / 40 / 0 / 64`, Morph `40 / 0 / 64`. `resetSlot(clx)`: the same with Q6, zeros without it. The same for Alkaline at 31..34 |
| **SF-HOLD-USE** | On a `col` slot holding `fx_type` 1: `instrumentManager_descriptor(col, 59)` is NULL; a runtime write to local 59 is refused; `instrumentManager_writeFxType()` returns 0; the Basic Normal → Morph copy leaves Morph 59..62 unchanged |
| **SF-HOLD-AS** | AutoSave: the getter reports a `col` slot's cells 59..62 and the three Morph cells; the apply restores them; `autosave_markWholeInstrumentDirty()` marks them |
| **SF-HOLD-SNAP** | Both snapshot restores return the held cells |
| **SF-KIT** | `kitset.kcg` `type=clx file=name1.col` finalises OK; `file=name1.clx` returns `STORAGE_STATUS_BAD_TYPE` (I7) |
| **SF-CACHE** | With the cache tagged from a `clx` request, a `.col` record keeps the tag and adds the row, and the count asked as `col` or `clx` is the same (I2) |
| **Init** | `make_init_col.py --check` / `make_init_alk.py --check` on one file each; `init.col`'s effect rows are `1 / 40 / 0 / 64` (D3) |
| **Break builds** | `storage_family_break_hold`: the parser back to `descriptorIndexByKey()`; must fail SF-HOLD-LOAD. `storage_family_break_as`: the AutoSave getter back to `descriptor_count`; must fail SF-HOLD-AS. `storage_family_break_ext`: the builder back to the token; must fail SF-NAME |

---

## 7. Card preparation (yours, once, before the device test)

1. Delete `Instrument/ColAdv/` and `Instrument/AlkAdv/`. To keep a sound, rebuild it on
   the new firmware and save it (files are not converted).
2. Kits, Scenes and Banks saved since S099 with an Advanced slot show "-" (I7). Rebuild
   and re-save them, or remove them.
3. Copy the new `init.col` and `init.alk` into `Colloid/` and `Alkaline/`.
4. If files were moved by hand, delete `Colloid/.hcindex` and `Alkaline/.hcindex`, so
   the boot scan rebuilds them.
5. **I9:** after the first boot, reload every Basic Colloid / Alkaline slot from its
   file once (or take Q7's alternative), so no stale byte is held.

---

## 8. Order of work

| Step | What | Gate |
|---|---|---|
| 1 | C1, C2, C3 (family, storage count, registry rows, self-check, extension, header) | SF-FAM, SF-NAME, SF-HDR, SF-KIT; `make all` |
| 2 | C4, C5 (load, save, seed) | SF-HOLD-LOAD, SF-HOLD-SAVE, SF-SEED; break builds `_hold`, `_ext` |
| 3 | C6, C7, plus C8's comments | SF-HOLD-AS, SF-HOLD-SNAP, SF-HOLD-USE; break build `_as` |
| 4 | C9, C10 (browser, boot loops) | SF-CACHE; `make all` |
| 5 | C11, C12 | `make -C tools/dsp_test special_tags` |
| 6 | Whole suite and image | `make -k -C tools/dsp_test all` (only `voice_control` 14 and `alkaline` AL-OD0); `link_budget.py` (est. under +1 KB, headroom stays above 16,384 B); `elf_s099_check`, `colloid_cpu_check`, `katran_cpu_check` unchanged (no DSP change); ITCM unchanged |
| 7 | Device (§9), after §7 | yours |

---

## 9. Device checks

- **ColAdv → Colloid → ColAdv:** save a ColAdv sound with the effect on. Load it into a
  Colloid slot: no effect is heard and no effect cell is shown. Save it, then load it
  from ColAdv: the effect is back as it was.
- **The same through a power cycle (AutoSave)** and through an Instrument-Load undo.
- **The same with a Morph Save** from the Colloid slot: the effect's Morph values come
  back unchanged.
- **A new Colloid** saved, then loaded from ColAdv: from a reset slot the effect is off
  (D4); from `init.col`, Juno I is on (D3, held through the Basic slot).
- **A pre-merge Basic file** (e.g. `PsiDoom.col`) loaded into ColAdv: the effect is
  off; switching it on is audible with Q6, silent (`fx_mix` 0) without it.
- **Browsers:** Colloid and ColAdv both list the one folder, before and after a save
  from each. The same for Alkaline / AlkAdv.
- **Kits:** a Kit with a ColAdv slot saves (member `name<n>.col`) and loads.
- **Boot:** no `ColAdv/` or `AlkAdv/` folder is created, and boot is no slower than
  before.

---

## 10. Statements this makes out of date (for you to update, if adopted)

- `FILESYSTEM_SPEC.md`, `BANK_PRESET_ARCHITECTURE.md`, `STORAGE_SRAM_MANIFEST.md`: the
  Instrument folders; `.clx` / `.alx` gone; the file family, the header rule and the
  family extension; the storage row count; AutoSave carrying held rows; the per-folder
  name cache (D7).
- `INSTRUMENTS_DSP_REFERENCE.md` §9.2 (add-a-type): the family table, the storage row
  count, the held rows of a Basic member, and the rule that a family root's registry
  row precedes its members.
- `MENU_UI_SPEC.md`: two Load / Save entries over one folder.
- `COLLOID_MODULE_REFERENCE.md`, `ALKALINE_MODULE_REFERENCE.md`: the files and the held
  rows.
- `MEMORY.md`:
  - the S099 Advanced-type lines (`/Instrument/ColAdv`, `AlkAdv`, `.clx`, `.alx`);
  - the Colloid line "63 descriptors (Basic; was 59 before S099)": Basic is 59,
    Advanced 63 (an existing inaccuracy, R0 item 12);
  - a Binding Rule for the file family and held rows, once adopted.
- `DRAFT_BASIC_ADVANCED_FILETYPE.md`: superseded by this plan.

---

## 11. Questions for you

**Q6 — seed the effect rows on every family member's reset (recommended).** As approved,
only a Basic reset seeds `0 / 40 / 0 / 64`, and an Advanced reset keeps zeros, because
its own files supplied the rows. After the merge an Advanced slot also loads pre-merge
Basic files, which have no `fx_*` rows. With zeros such a load gets `fx_mix` 0, so
switching the effect on later is silent. With the seed it gets `fx_mix` 64, `fx_rate`
40. Either way the effect starts off. Cost: none beyond C5's loop bound.

**Q7 — I9's stale AutoSave bytes.** Recommended: accept them and reload Basic slots once
(§7 step 5). They are invisible, unused on a Basic slot, `fx_type` is clamped at the
runtime write, and the first mark replaces them. The alternative is to bump
`AUTOSAVE_HEADER_FORMAT_VERSION` 4 → 5. Every card's first boot then builds a fresh
baseline and loses the AutoSaved session, as S106 P7 did, so the transition is clean
with no card step.
