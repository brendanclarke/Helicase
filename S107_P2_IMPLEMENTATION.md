# S107 P2 — Implementation schedule: one file type for Basic and Advanced Colloid / Alkaline

**Date:** 2026-12-01. **Branch:** `dev-ph8-generators`. **Base:** HEAD `137c4d0e` (S107 P1
committed), clean tree. **Plan:** `S107_P2_COLLOID_ALKALINE_COMBI_FILE.md`; "plan §n" and
"plan Dn" below refer to it. **Status:** implemented in this tree on 2026-12-01;
per-step notes and this tree's figures are in §14. **Gate:** the
host laws (§7), then the device (plan §9).

**Decisions in force:** D1–D7 as in the plan. **Q6 accepted (user, 2026-12-01):** every
family member's reset seeds the effect rows. **Q7 accepted (user, 2026-12-01):** no
AutoSave format bump; the stale bytes are accepted, and card preparation step 5 applies.
**RAM:** 0 new bytes.

**Line numbers** are for `137c4d0e`, before any change. Every edit below quotes its anchor
(the current text, exact). The anchor is authoritative. Within one file, apply the edits
bottom-up or locate each by its anchor. Every code block is the text to paste, comment
blocks included. Comment blocks name functions and sessions, never schedule entry IDs.

**Checked before hand-over (§11):** every edit in this file was applied, by its anchor, to
a `git archive` copy of `137c4d0e` in the scratchpad. The repository was not touched.
Every anchor matched exactly once. The copy then:
- built the DEV and release images with no error and no new warning;
- passed the new host laws, with all three break builds caught;
- passed the full host suite, apart from the two known failures;
- passed `special_tags` with the regenerated card files.

The schedule's code blocks are generated from the same edit list that was applied.

---

## 0. Decisions applied in this schedule (veto any of them)

Found in the code deep dive. Each keeps the plan's intent; none adds RAM.

| # | Plan said | Schedule does | Why |
|---|---|---|---|
| A1 | C2: `instrumentManager_specialTagSelfCheck()` asserts the family invariants | Two `_Static_assert`s (root row before member; member rows extend the root's) beside the family table, plus host law SF-FAM (shared table, same extension and folder, count order) | The self-check is compiled only under `DEV_MODE_DIAGNOSTIC` (`#if` at `InstrumentManager.c:5811`; the function at `:5919`) and runs on the boot screen. The enum order and counts are compile-time facts. The shared descriptor pointer is checked against the real extracted registry in every host-suite run |
| A2 | C6: widen eight AutoSave bounds one by one | One static rule, `autosave_instrumentCellStored()`, used by the getter (Normal, Morph), the apply and the marker base; the four whole-instrument loops run to `instrumentManager_storageRowCount()` | One rule means the getter, apply and markers can't disagree, and it is small enough to extract for the host law (the getter itself is ~300 lines over the whole payload). Break build `_as` reverts the rule |
| A3 | C5: seed tables "exported through the registry module" | `colloid_fx_seed[]` / `alkaline_fx_seed[]` live beside `@advanced-rows` and are declared in the family's `Parameters.h`; `instrumentManager_seedFamilyRows()` writes them into all three images after the reset loop, for every family member (Q6) | `InstrumentManager.c` already includes both headers. Indexing by `COL_PARAM_FX_*` / `ALK_PARAM_FX_*` with `_Static_assert`s ties the seed to the table order |
| A4 | C9: change the 15 `fs_list_cache_type` sites | 3 tag writers store the family root (the index request, the post-save index refresh, the classifier result), the loops visit only root rows, and 3 compares map the asked type (count, stem match, cache-loaded). The other 9 sites are unchanged, because they already see roots | Fewer edits, and one rule written beside the variable (FS-1). The Menu still passes `clx` / `alx` and is not changed |
| A5 | §6 SF-HOLD-SNAP, and SF-HOLD-USE's runtime-write, `writeFxType()` and user-copy parts | Not host laws. SF-HOLD-USE checks `instrumentManager_descriptor()`, `instrumentManager_descriptorIndexByKey()` and `instrumentManager_descriptorInEntry()`, the guard `instrumentManager_writeRuntimeInternal()` uses | The two snapshot restores, `writeFxType()` and the Preset copies need the Preset apply machinery and the voice runtime, which no host harness carries. The restores change only their loop bound to the same `storageRowCount()` the tested Morph fallback uses. The others are unchanged (C8 comments only). Plan §9's Instrument-Load undo check covers the restores on the device |
| A6 | C11: remove `ColAdv/` / `AlkAdv/` from `SD_CARD_WT/` | Also copy the new `init.col` / `init.alk` into `SD_CARD_WT/` (its copies are stale generator output: the Colloid file lacks the S096 P3 rows, and the Alkaline file still has the pre-S093 P8 key `alk_wave` and lacks five later rows) | `SD_CARD_WT/` is the tracked image of the test card; it then shows the card after plan §7 steps 1 and 3 |
| A7 | §4.6: limit the Morph-Save projection | The held-row test sits in `storage_valueForInstrumentSaveSection()` (ST-5): `descriptor_index >= own descriptor_count` writes the stored endpoint | That function is the one place that decides a cell's written value for both sections and both save modes |
| A8 | C13: extract functions with `extract.py` | Also the real `instrument_registry` and `instrument_file_family_of` objects and the two seed tables. The registry is compiled over stand-ins of its other eight types' tables (three rows each), and the test is built with `-fshort-enums`, as the firmware is | The real registry text proves the `clx` / `alx` rows' extension, folder and table. `ParamDescriptor` holds a pointer, so the firmware headers can't be compiled on the 64-bit host (their size asserts fail) |

---

## 1. Order and gates

| Step | Edits | Gate |
|---|---|---|
| 1 | §3 (InstrumentManager, Colloid / Alkaline parameters): IM-1..IM-5, IMH-1, IMH-2, COLH-1, COLC-1, COLC-2, ALKH-1, ALKC-1, ALKC-2 | `make all` |
| 2 | §4 (storageTypes, AutoSave, presetManager): ST-1..ST-8, AS-1..AS-9, PM-1..PM-5 | `make all` |
| 3 | §5 (filesystem.c): FS-1..FS-11 | `make all && make img` |
| 4 | §6 Makefile (MK-1..MK-3) and §7 the new `storage_family.c` | `make -C tools/dsp_test storage_family`: SF-* pass; the three break builds caught |
| 5 | §6 generators (GC-1..GC-4, GA-1..GA-4) and §8 card images | `make -C tools/dsp_test special_tags` |
| 6 | Whole suite and measurements | `make -k -C tools/dsp_test all`: no failure beyond `voice_control` (14) and `alkaline` AL-OD0. A release build (`DEV_MODE_LOGGING 0`, `config.h:88`, restore after). `link_budget.py`. ITCM unchanged. No DSP, TIM3 or mixer source is touched, so the hot-loop gates are unchanged |
| 7 | Card preparation (plan §7), then the device (plan §9) | yours |

The host test extracts functions from every file in steps 1–3, so it can only run after
step 3. Each step before it is gated by a build.

---

## 2. Change index

Line numbers are for `137c4d0e`. "modify" replaces the quoted lines; "add" inserts and
deletes nothing.

| ID | Plan | File | Lines | Kind | What |
|---|---|---|---|---|---|
| IM-1 | C2 | `InstrumentManager.c` | 112–132 | modify | the `clx` / `alx` registry rows take the family's extension and folder |
| IM-2 | C1, C2 | `InstrumentManager.c` | after 188 | add | the file family table, `instrumentManager_typeFileFamily()`, `instrumentManager_storageRowCount()` |
| IM-3 | C4 | `InstrumentManager.c` | after 976 | add | `instrumentManager_storageDescriptorIndexByKey()` |
| IM-4 | C5 | `InstrumentManager.c` | before 1146 | add | `instrumentManager_seedFamilyRows()` (static, before `instrumentManager_resetSlot()`) |
| IM-5 | C5 | `InstrumentManager.c` | 1197–1204 | modify | `instrumentManager_resetSlot()` seeds the family rows after its row loop |
| IMH-1 | C4 | `InstrumentManager.h` | after 563 | add | declare `instrumentManager_storageDescriptorIndexByKey()` |
| IMH-2 | C1, C2 | `InstrumentManager.h` | after 1236 | add | declare `instrumentManager_typeFileFamily()` and `instrumentManager_storageRowCount()` |
| COLH-1 | C5 | `ColloidParameters.h` | after 49 | add | declare `COLLOID_FX_ROW_COUNT` and `colloid_fx_seed[]` |
| COLC-1 | C5, C11 | `ColloidParameters.c` | 395–397 | modify | `@advanced-rows` comment: one file for both types |
| COLC-2 | C5 | `ColloidParameters.c` | after 430 | add | define `colloid_fx_seed[]` after the table's row-count assert |
| ALKH-1 | C5 | `AlkalineParameters.h` | after 43 | add | declare `ALKALINE_FX_ROW_COUNT` and `alkaline_fx_seed[]` |
| ALKC-1 | C5, C11 | `AlkalineParameters.c` | 313–315 | modify | `@advanced-rows` comment: one file for both types |
| ALKC-2 | C5 | `AlkalineParameters.c` | after 338 | add | define `alkaline_fx_seed[]` after the table's row-count assert |
| ST-1 | C3 | `storageTypes.c` | 444–450 | modify | `storage_instrumentTypeExtension()` returns the file family's token |
| ST-2 | C3, C4 | `storageTypes.c` | 1080–1084 | modify | writer: family token in the header; the storage row count for both walks |
| ST-3 | C4 | `storageTypes.c` | 1123–1124 | modify | writer `[params]` walk to `rows` |
| ST-4 | C4 | `storageTypes.c` | 1156–1158 | modify | writer `[morph]` walk to `rows` |
| ST-5 | C4 | `storageTypes.c` | 1058–1065 | modify | `storage_valueForInstrumentSaveSection()`: a held row is written as stored |
| ST-6 | C3 | `storageTypes.c` | 2334–2338 | modify | parser: the header must name the expected type's family root |
| ST-7 | C4 | `storageTypes.c` | 2346–2348 | modify | parser: storage-scope key lookup |
| ST-8 | C7 | `storageTypes.c` | 2447–2450 | modify | `storage_instrumentCopyMainToMorphFallback()` covers the storage rows |
| AS-1 | C6 | `Autosave.c` | before 1151 | add | `autosave_instrumentCellStored()` (static, before `autosave_getLivePayloadByte()`) |
| AS-2 | C6 | `Autosave.c` | 1405–1410 | modify | getter, Normal cells: the stored-cell rule |
| AS-3 | C6 | `Autosave.c` | 1428–1435 | modify | getter, Morph cells: the stored-cell rule |
| AS-4 | C6 | `Autosave.c` | 1797–1807 | modify | apply: restore every stored cell |
| AS-5 | C6 | `Autosave.c` | 2024–2027 | modify | marker base: accept every stored row |
| AS-6 | C6 | `Autosave.c` | 2204–2207 | modify | `autosave_markInstrumentNormalDirty()` loop to the storage rows |
| AS-7 | C6 | `Autosave.c` | 2235–2238 | modify | `autosave_markInstrumentMorphDirty()` loop to the storage rows |
| AS-8 | C6 | `Autosave.c` | 2273–2277 | modify | `autosave_markWholeInstrumentDirty()`: count loop |
| AS-9 | C6 | `Autosave.c` | 2296–2299 | modify | `autosave_markWholeInstrumentDirty()`: mark loop |
| PM-1 | C7 | `presetManager.c` | 2985–2989 | modify | `preset_restoreInstrumentSnapshot()` restores the storage rows |
| PM-2 | C7 | `presetManager.c` | 3057–3059 | modify | `preset_restoreInstrumentMorphSnapshot()` restores the storage rows |
| PM-3 | C8 | `presetManager.c` | 2386–2389 | modify | comment only: InstrumentMrp / KitMrp Normal-to-Morph copy stays at `descriptor_count` |
| PM-4 | C8 | `presetManager.c` | 5366–5367 | modify | comment only: reset Morph to Normal stays at `descriptor_count` |
| PM-5 | C8 | `presetManager.c` | 5424–5425 | modify | comment only: copy Normal to Morph stays at `descriptor_count` |
| FS-1 | C9 | `filesystem.c` | before 1952 | add | comment on `fs_list_cache_type`: the tag is a file family |
| FS-2 | C9 | `filesystem.c` | 11727–11729 | modify | `filesystem_cachedInstrumentCount()` compares families |
| FS-3 | C9 | `filesystem.c` | 11766–11769 | modify | the filename classifier returns the file family |
| FS-4 | C9 | `filesystem.c` | 12053–12056 | modify | `filesystem_instrumentCacheStemMatches()` compares families |
| FS-5 | C10 | `filesystem.c` | 4884–4890 | modify | boot index writer, all-types mode: skip a row that isn't its own family |
| FS-6 | C10 | `filesystem.c` | 23788–23791 | modify | Instrument scan, all-types mode: skip a row that isn't its own family |
| FS-7 | C10 | `filesystem.c` | 18345 | modify | the post-save index refresh runs on the family root |
| FS-8 | C10 | `filesystem.c` | 30633–30639 | modify | `filesystem_createBootIndexBlocking()`: skip family members |
| FS-9 | C10 | `filesystem.c` | 31589–31591 | modify | `filesystem_repairInstrumentNamesBlocking()`: skip family members |
| FS-10 | C9, C10 | `filesystem.c` | 35870–35877 | modify | `filesystem_requestLoadInstrumentIndex()` stores the family root |
| FS-11 | C9 | `filesystem.c` | 35996–35998 | modify | `filesystem_instrumentNameCacheLoaded()` compares families |
| GC-1 | C11 | `make_init_col.py` | 25–26 | modify | docstring: one file, every row |
| GC-2 | C11 | `make_init_col.py` | 50–51 | modify | remove the `init.clx` output path |
| GC-3 | C11 | `make_init_col.py` | 84–87 | modify | `INIT_ADV` comment |
| GC-4 | C11 | `make_init_col.py` | 124 | modify | one job: `init.col` with every row |
| GA-1 | C11 | `make_init_alk.py` | 16–17 | modify | docstring: one file, every row |
| GA-2 | C11 | `make_init_alk.py` | 39–40 | modify | remove the `init.alx` output path |
| GA-3 | C11 | `make_init_alk.py` | 69–71 | modify | `INIT_ADV` comment |
| GA-4 | C11 | `make_init_alk.py` | 109 | modify | one job: `init.alk` with every row |
| MK-1 | C12 | `Makefile` | 82 | modify | `.PHONY`: add `storage_family` |
| MK-2 | C12 | `Makefile` | 90–91 | modify | `all`: add `storage_family` |
| MK-3 | C12 | `Makefile` | after 1259 | add | the `storage_family` target, after `host_metadata` |
| — | C13 | `storage_family.c` | new file | add | §7 |
| — | C11 | `SD_CARD/`, `SD_CARD_WT/` | — | files | §8 |

Removed outright (no code is deleted): the `OUT_ADV` path line in each generator (GC-2,
GA-2), and the folders `SD_CARD/Instrument/ColAdv/`, `AlkAdv/` and their `SD_CARD_WT/`
copies (§8).

---

## 3. InstrumentManager and the Colloid / Alkaline parameter files (C1, C2, C4, C5)

The family table, the storage row count, the storage-scope key lookup and the reset seed.
After this step a `clx` / `alx` registry row names the family's extension and folder.

### `Core/DSP/Instruments/InstrumentManager.c`

Edits in line order; apply bottom-up (last first) or by anchor.

#### IM-1 (C2) — the `clx` / `alx` registry rows take the family's extension and folder

**modify** lines 112–132. Anchor (current text, lines 112–132):

```c
    /*
     * S099 P1: the Advanced Colloid. Token/extension "clx"/".clx"; directory
     * /Instrument/ColAdv (6 characters; SD_CARD/Instrument/ColAdv in the
     * card image with init.clx; filesystem.c creates the folder on a first
     * boot that lacks it). Advanced: at most two per Scene. Its rows are the
     * Colloid's table with the five chorus rows (64); the pages are the
     * Colloid's with the chorus on MIX's second screen.
     */
    [INSTRUMENT_TYPE_CLX] =
    { INSTRUMENT_TYPE_CLX, "clx", colloid_adv_instrument_display_label, ".clx", "ColAdv",
      COLLOID_ADV_INSTRUMENT_TYPE_FLAGS,
      colloid_param_descriptors, COLLOID_ADV_PARAM_DESCRIPTOR_COUNT,
      colloid_adv_menu_pages, COLLOID_MENU_PAGE_COUNT },
    /*
     * S099 P1 (P-E): the Advanced Alkaline. Token/extension "alx"/".alx";
     * directory /Instrument/AlkAdv (6 characters; SD_CARD/Instrument/AlkAdv
     * with init.alx). Advanced. Its rows are the Alkaline's table with the
     * seven chorus rows (38); the pages put the chorus on MIX.
     */
    [INSTRUMENT_TYPE_ALX] =
    { INSTRUMENT_TYPE_ALX, "alx", alkaline_adv_instrument_display_label, ".alx", "AlkAdv",
```

Replace with:

```c
    /*
     * S099 P1: the Advanced Colloid. S107 P2: one file type with the Colloid.
     *
     * What:       token "clx" (the slot's type: kitset.kcg type=, HCNAMES,
     *             AutoSave, MIDI Learn), Load/Save label "ColAdv", Advanced
     *             (at most two Advanced types per Scene). Its rows are the
     *             Colloid's table up to COLLOID_ADV_PARAM_DESCRIPTOR_COUNT
     *             (63: the Colloid's 59, then fx_type fx_rate fx_depth
     *             fx_mix); its pages are colloid_adv_menu_pages.
     * Why:        S107 P2 (user, 2026-11-24): Basic and Advanced Colloid are
     *             one file family (instrument_file_family_of[], clx -> col),
     *             so this row names the Colloid's extension ".col" and folder
     *             "Colloid". A ColAdv save writes the same file a Colloid
     *             save does, and either class loads it. ".clx" files and
     *             /Instrument/ColAdv are no longer read or created (no
     *             backward compatibility).
     * Affiliates: instrumentManager_typeFileFamily(),
     *             storage_instrumentTypeExtension() (the family's token is
     *             the extension of every built filename),
     *             instrumentManager_filenameMatchesType() (reads ".col"
     *             here), filesystem.c's per-folder Instrument name cache.
     */
    [INSTRUMENT_TYPE_CLX] =
    { INSTRUMENT_TYPE_CLX, "clx", colloid_adv_instrument_display_label, ".col", "Colloid",
      COLLOID_ADV_INSTRUMENT_TYPE_FLAGS,
      colloid_param_descriptors, COLLOID_ADV_PARAM_DESCRIPTOR_COUNT,
      colloid_adv_menu_pages, COLLOID_MENU_PAGE_COUNT },
    /*
     * S099 P1 (P-E): the Advanced Alkaline. S107 P2: one file type with the
     * Alkaline.
     *
     * What:       token "alx", Load/Save label "AlkAdv", Advanced. Its rows
     *             are the Alkaline's table up to
     *             ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT (35: the Alkaline's 31,
     *             then fx_type fx_rate fx_depth fx_mix); its pages are
     *             alkaline_adv_menu_pages.
     * Why:        as the clx row above: one family (alx -> alk), so the
     *             Alkaline's extension ".alk" and folder "Alkaline". ".alx"
     *             files and /Instrument/AlkAdv are no longer read or created.
     * Affiliates: as the clx row.
     */
    [INSTRUMENT_TYPE_ALX] =
    { INSTRUMENT_TYPE_ALX, "alx", alkaline_adv_instrument_display_label, ".alk", "Alkaline",
```

#### IM-2 (C1, C2) — the file family table, `instrumentManager_typeFileFamily()`, `instrumentManager_storageRowCount()`

**add** after line 188. Anchor (current text, lines 184–188):

```c
instrument_type_t instrumentManager_typeEngine(const instrument_type_t type)
{
    return (type <= INSTRUMENT_TYPE_UNKNOWN)
        ? (instrument_type_t)instrument_engine_of[type] : INSTRUMENT_TYPE_UNKNOWN;
}
```

Insert after the anchor:

```c

/*
 * The file family of each type (S107 P2). Contract: InstrumentManager.h.
 *
 * What:       instrument_file_family_of[type] = the type whose folder,
 *             extension and file-header token the type's Instrument files
 *             use: its family root. Every row is its own family except the
 *             Advanced types (clx -> col, alx -> alk). UNKNOWN maps to
 *             UNKNOWN.
 * Why:        Basic and Advanced Colloid (Alkaline) save and load one file
 *             type (S107 P2, user 2026-11-24). This is a separate table from
 *             instrument_engine_of[]: "runs the same engine" and "uses the
 *             same file" are different promises, and a later type may share
 *             one without the other.
 * Invariants: a root is its own family, and its registry row precedes its
 *             members' rows (asserted below), so a scan that meets a family
 *             folder first meets its root. Every member shares the root's
 *             descriptor array, the root's rows being a prefix of the
 *             member's (host law SF-FAM, storage_family.c).
 * Accessors:  instrumentManager_typeFileFamily(),
 *             instrumentManager_storageRowCount().
 * Affiliates: instrument_registry[] (a member's extension and folder are the
 *             root's), storageTypes.c (filename extension, file header),
 *             filesystem.c (per-folder name cache, registry-wide loops).
 */
static const uint8_t instrument_file_family_of[INSTRUMENT_TYPE_UNKNOWN + 1u] = {
    [INSTRUMENT_TYPE_DRM] = INSTRUMENT_TYPE_DRM,
    [INSTRUMENT_TYPE_SNR] = INSTRUMENT_TYPE_SNR,
    [INSTRUMENT_TYPE_CYM] = INSTRUMENT_TYPE_CYM,
    [INSTRUMENT_TYPE_HAT] = INSTRUMENT_TYPE_HAT,
    [INSTRUMENT_TYPE_ALK] = INSTRUMENT_TYPE_ALK,
    [INSTRUMENT_TYPE_COL] = INSTRUMENT_TYPE_COL,
    [INSTRUMENT_TYPE_TKT] = INSTRUMENT_TYPE_TKT,
    [INSTRUMENT_TYPE_CLX] = INSTRUMENT_TYPE_COL,
    [INSTRUMENT_TYPE_ALX] = INSTRUMENT_TYPE_ALK,
    [INSTRUMENT_TYPE_KAT] = INSTRUMENT_TYPE_KAT,
    [INSTRUMENT_TYPE_UNKNOWN] = INSTRUMENT_TYPE_UNKNOWN,
};

/* S107 P2: each family root's row precedes its members' (registry rows are
 * designated by type, so row order is enum order), and a member's table is
 * the root's with rows appended. */
_Static_assert(INSTRUMENT_TYPE_COL < INSTRUMENT_TYPE_CLX &&
               INSTRUMENT_TYPE_ALK < INSTRUMENT_TYPE_ALX,
               "a file family root must precede its members in the registry");
_Static_assert(COLLOID_PARAM_DESCRIPTOR_COUNT <= COLLOID_ADV_PARAM_DESCRIPTOR_COUNT &&
               ALKALINE_PARAM_DESCRIPTOR_COUNT <= ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT,
               "a file family member's rows must extend the root's");

instrument_type_t instrumentManager_typeFileFamily(const instrument_type_t type)
{
    return (type <= INSTRUMENT_TYPE_UNKNOWN)
        ? (instrument_type_t)instrument_file_family_of[type]
        : INSTRUMENT_TYPE_UNKNOWN;
}

uint8_t instrumentManager_storageRowCount(const instrument_type_t type)
{
    /*
     * The rows a type's storage carries (S107 P2). Contract:
     * InstrumentManager.h.
     *
     * What: the largest descriptor_count among the registry rows of the
     * type's file family: 63 for col and clx, 35 for alk and alx, and every
     * other type's own count. The rows from descriptor_count up to this
     * value are a Basic member's held rows.
     * Why: a Basic slot loads, keeps and writes back the effect rows of an
     * Advanced file without using them (R-HOLD). Members share one
     * descriptor array, so those rows have descriptors on the Basic type
     * too. Computed from the registry, so a later member needs no edit here.
     * Inputs: any type value. Output: the row count, 0 for UNKNOWN.
     * Cost: one pass over the registry (ten rows); called per AutoSave byte
     * and per Instrument file line, never on the audio path.
     */
    const instrument_type_t family = instrumentManager_typeFileFamily(type);
    uint8_t rows = 0u;
    uint8_t i;

    if (family >= INSTRUMENT_TYPE_UNKNOWN)
        return 0u;
    for (i = 0u; i < INSTRUMENT_REGISTRY_COUNT; i++) {
        if (instrument_file_family_of[instrument_registry[i].type] == family &&
            instrument_registry[i].descriptor_count > rows)
            rows = instrument_registry[i].descriptor_count;
    }
    return rows;
}
```

#### IM-3 (C4) — `instrumentManager_storageDescriptorIndexByKey()`

**add** after line 976. Anchor (current text, lines 966–976):

```c
    if (!entry || !file_key)
        return 0;
    for (i = 0u; i < entry->descriptor_count; i++) {
        if (strcmp(entry->descriptors[i].file_key, file_key) == 0) {
            if (index_out)
                *index_out = i;
            return &entry->descriptors[i];
        }
    }
    return 0;
}
```

Insert after the anchor:

```c

const ParamDescriptor *instrumentManager_storageDescriptorIndexByKey(
    instrument_type_t type, const char *file_key, uint8_t *index_out)
{
    /*
     * Storage-scope key lookup (S107 P2). Contract: InstrumentManager.h.
     *
     * What: instrumentManager_descriptorIndexByKey() over the type's storage
     * rows (0 .. instrumentManager_storageRowCount() - 1) instead of its own
     * descriptor_count. A Basic Colloid finds fx_type .. fx_mix (59..62), a
     * Basic Alkaline (31..34).
     * Why: the Instrument file parser stores a Basic slot's held effect rows
     * from an Advanced file (R-HOLD). Every use path (Menu, MIDI, automation,
     * runtime writes) keeps the descriptor_count-bounded lookups, so a held
     * row is found only by storage.
     * Inputs: type, file key, optional index output (0xff on failure).
     * Output: the descriptor of the shared table, or NULL.
     * Accessors: storage_instrumentParseLine().
     * Affiliates: instrumentManager_descriptorIndexByKey() (the use-scope
     * twin), instrumentManager_storageRowCount().
     */
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);
    const uint8_t rows = instrumentManager_storageRowCount(type);
    uint8_t i;

    if (index_out)
        *index_out = 0xffu;
    if (!entry || !file_key)
        return 0;
    for (i = 0u; i < rows; i++) {
        if (strcmp(entry->descriptors[i].file_key, file_key) == 0) {
            if (index_out)
                *index_out = i;
            return &entry->descriptors[i];
        }
    }
    return 0;
}
```

#### IM-4 (C5) — `instrumentManager_seedFamilyRows()` (static, before `instrumentManager_resetSlot()`)

**add** before line 1146. Anchor (current text, lines 1146–1147):

```c
void instrumentManager_resetSlot(struct kit_instrument_slot *raw_slot,
                                 instrument_type_t type)
```

Insert before the anchor:

```c
/*
 * Seed a family's effect rows on reset (S107 P2, D4 with Q6).
 *
 * What:       writes the family's seed into the rows a family member has
 *             beyond its root's descriptor_count (Colloid 59..62, Alkaline
 *             31..34: fx_type 0 off, fx_rate 40, fx_depth 0, fx_mix 64), in
 *             the Normal, Morph and interpolation images. Types outside the
 *             two families are untouched.
 * Why:        every family member's reset (user, Q6): an Advanced slot can
 *             load a Basic file that has no fx_* rows (every pre-S107 .col /
 *             .alk), and a Basic slot holds what it was seeded with until a
 *             file supplies the rows. With zeros, switching the effect on
 *             later would play at fx_mix 0 (silent). The effect still starts
 *             off.
 * Inputs:     the slot (already cleared by the caller) and its type.
 * Outputs:    the seeded cells; nothing else changes.
 * Accessors:  instrumentManager_resetSlot().
 * Affiliates: colloid_fx_seed[], alkaline_fx_seed[] (beside @advanced-rows);
 *             instrumentManager_typeFileFamily().
 */
static void instrumentManager_seedFamilyRows(kit_instrument_slot_t *slot,
                                             instrument_type_t type)
{
    const instrument_param_value_t *seed;
    uint8_t first;
    uint8_t count;
    uint8_t i;

    switch (instrumentManager_typeFileFamily(type)) {
    case INSTRUMENT_TYPE_COL:
        seed = colloid_fx_seed;
        first = COLLOID_PARAM_DESCRIPTOR_COUNT;
        count = COLLOID_FX_ROW_COUNT;
        break;
    case INSTRUMENT_TYPE_ALK:
        seed = alkaline_fx_seed;
        first = ALKALINE_PARAM_DESCRIPTOR_COUNT;
        count = ALKALINE_FX_ROW_COUNT;
        break;
    default:
        return;
    }
    for (i = 0u; i < count; i++) {
        slot->parameter_images.instrument_parameters[first + i] = seed[i];
        slot->parameter_images.morph_instrument_parameters[first + i] = seed[i];
        slot->parameter_images.morph_interpolation[first + i] = seed[i];
    }
}

```

#### IM-5 (C5) — `instrumentManager_resetSlot()` seeds the family rows after its row loop

**modify** lines 1197–1204. Anchor (current text, lines 1197–1204):

```c
        default:
            break;
        }
    }
}

/*
 * Highest legal value of an oscillator wave row (S087 stage B; typed in D-40).
```

Replace with:

```c
        default:
            break;
        }
    }
    /*
     * S107 P2: seed the family's effect rows (instrumentManager_seedFamilyRows()).
     * The loop above stops at the type's own descriptor_count, so a Basic
     * Colloid / Alkaline would otherwise keep the memset's zeros in the rows
     * it holds for the file; an Advanced type gets the same seed, which a
     * file with fx_* rows then overwrites.
     */
    instrumentManager_seedFamilyRows(slot, type);
}

/*
 * Highest legal value of an oscillator wave row (S087 stage B; typed in D-40).
```

### `Core/DSP/Instruments/InstrumentManager.h`

Edits in line order; apply bottom-up (last first) or by anchor.

#### IMH-1 (C4) — declare `instrumentManager_storageDescriptorIndexByKey()`

**add** after line 563. Anchor (current text, lines 562–563):

```c
const ParamDescriptor *instrumentManager_descriptorIndexByKey(
    instrument_type_t type, const char *file_key, uint8_t *index_out);
```

Insert after the anchor:

```c
/*
 * Storage-scope key lookup (S107 P2).
 *
 * What:       as instrumentManager_descriptorIndexByKey(), but over the
 *             type's storage rows (instrumentManager_storageRowCount()), so
 *             a Basic Colloid / Alkaline finds the effect rows it holds.
 * Why:        only the Instrument file parser may reach a held row; every
 *             use path keeps the descriptor_count-bounded lookup (R-HOLD).
 * Inputs:     type, file key, optional index output (0xff on failure).
 * Outputs:    the shared-table descriptor or NULL.
 * Accessors:  storageTypes.c storage_instrumentParseLine().
 */
const ParamDescriptor *instrumentManager_storageDescriptorIndexByKey(
    instrument_type_t type, const char *file_key, uint8_t *index_out);
```

#### IMH-2 (C1, C2) — declare `instrumentManager_typeFileFamily()` and `instrumentManager_storageRowCount()`

**add** after line 1236. Anchor (current text, lines 1235–1236):

```c
instrument_type_t instrumentManager_typeEngine(instrument_type_t type);
instrument_type_t instrumentManager_runtimeEngine(uint8_t slot);
```

Insert after the anchor:

```c
/*
 * The file family of a type (S107 P2).
 *
 * What:       the type whose folder, extension and file-header token a
 *             type's Instrument files use (its family root):
 *             INSTRUMENT_TYPE_CLX -> COL, ALX -> ALK; every other type is
 *             its own family; UNKNOWN and out-of-range values give UNKNOWN.
 * Why:        Basic and Advanced Colloid (Alkaline) share one file type:
 *             /Instrument/Colloid, .col, header "type=col". The slot's own
 *             type (token "clx") still decides class, cap and engine.
 * Accessors:  storageTypes.c (filename extension, header writer and check),
 *             filesystem.c (per-folder name cache, registry-wide loops),
 *             instrumentManager_storageRowCount(), the reset seed.
 * Affiliates: instrumentManager_typeEngine() (the engine, a different
 *             promise).
 */
instrument_type_t instrumentManager_typeFileFamily(instrument_type_t type);
/*
 * The rows a type's storage carries (S107 P2).
 *
 * What:       the largest descriptor_count in the type's file family: 63 for
 *             col / clx, 35 for alk / alx, every other type's own count, 0
 *             for UNKNOWN. Rows from descriptor_count up to this value are a
 *             Basic member's held rows: loaded, kept and saved as loaded,
 *             never shown, edited or applied (R-HOLD).
 * Why:        two bounds per type: descriptor_count bounds what a user or the
 *             DSP touches; this bounds what storage carries (the file parser
 *             and writer, AutoSave, the Instrument-Load undo snapshot, the
 *             load-time Morph fallback).
 * Accessors:  storageTypes.c, Autosave.c, presetManager.c snapshot restores,
 *             instrumentManager_storageDescriptorIndexByKey().
 */
uint8_t instrumentManager_storageRowCount(instrument_type_t type);
```

### `Core/DSP/Instruments/Colloid/ColloidParameters.h`

Edits in line order; apply bottom-up (last first) or by anchor.

#### COLH-1 (C5) — declare `COLLOID_FX_ROW_COUNT` and `colloid_fx_seed[]`

**add** after line 49. Anchor (current text, lines 47–49):

```c
/* S099 P1: the clx registry row's pages and label */
extern const instrument_menu_page_t colloid_adv_menu_pages[];
extern const char colloid_adv_instrument_display_label[];
```

Insert after the anchor:

```c
/*
 * The effect rows' reset seed (S107 P2, D4 / Q6).
 *
 * What:       COLLOID_FX_ROW_COUNT values for the rows after the Colloid's own
 *             (59..62: fx_type fx_rate fx_depth fx_mix): 0 (off), 40, 0, 64.
 * Why:        instrumentManager_resetSlot() seeds them for both Colloid
 *             types, so a Basic slot holds a sane effect until a file
 *             supplies one and an Advanced slot loading a file without fx_*
 *             rows gets mix 64, not 0.
 * Accessors:  InstrumentManager.c instrumentManager_seedFamilyRows().
 * Affiliates: the @advanced-rows rows and colloid_param_index_t
 *             (ColloidParameters.c, asserted there).
 */
#define COLLOID_FX_ROW_COUNT 4u
extern const instrument_param_value_t colloid_fx_seed[COLLOID_FX_ROW_COUNT];
```

### `Core/DSP/Instruments/Colloid/ColloidParameters.c`

Edits in line order; apply bottom-up (last first) or by anchor.

#### COLC-1 (C5, C11) — `@advanced-rows` comment: one file for both types

**modify** lines 395–397. Anchor (current text, lines 395–397):

```c
     * @advanced-rows: the rows below are the clx type's only (S099 P1;
     * DRAFT_ADVANCED_BBD_CHORUS.md §7.2). tools/colloid/make_init_col.py
     * writes init.col up to this marker and init.clx with every row.
```

Replace with:

```c
     * @advanced-rows: the rows below are the clx type's only (S099 P1;
     * DRAFT_ADVANCED_BBD_CHORUS.md §7.2). S107 P2: a Basic Colloid still
     * stores them (held rows: loaded, kept, saved as loaded, never shown,
     * edited or applied; instrumentManager_storageRowCount()), and
     * tools/colloid/make_init_col.py writes the one init.col with every row.
     * Their reset seed is colloid_fx_seed[] (below the table).
```

#### COLC-2 (C5) — define `colloid_fx_seed[]` after the table's row-count assert

**add** after line 430. Anchor (current text, lines 428–430):

```c
_Static_assert(sizeof(colloid_param_descriptors) / sizeof(colloid_param_descriptors[0]) ==
                   COL_PARAM_ADV_COUNT,
               "colloid_param_descriptors must have one row per index (59 col + 5 clx)");
```

Insert after the anchor:

```c

/*
 * The effect rows' reset seed (S107 P2, D4 / Q6). Contract:
 * ColloidParameters.h.
 *
 * What: fx_type ADV_FX_OFF, fx_rate 40, fx_depth 0 (Juno mode I when
 * switched on), fx_mix 64 (dry and wet at -3 dB), indexed from fx_type.
 * Why: the values init.col carries apart from fx_type (which init.col sets
 * to 1, the effect on), so a reset slot's effect is off but sane.
 * Accessors: InstrumentManager.c instrumentManager_seedFamilyRows().
 */
const instrument_param_value_t colloid_fx_seed[COLLOID_FX_ROW_COUNT] = {
    [COL_PARAM_FX_TYPE - COL_PARAM_FX_TYPE] = ADV_FX_OFF,
    [COL_PARAM_FX_RATE - COL_PARAM_FX_TYPE] = 40u,
    [COL_PARAM_FX_DEPTH - COL_PARAM_FX_TYPE] = 0u,
    [COL_PARAM_FX_MIX - COL_PARAM_FX_TYPE] = 64u,
};
_Static_assert(COL_PARAM_FX_TYPE == COLLOID_PARAM_DESCRIPTOR_COUNT &&
               COL_PARAM_ADV_COUNT - COL_PARAM_FX_TYPE == COLLOID_FX_ROW_COUNT,
               "colloid_fx_seed must cover exactly the rows after the Colloid's own");
```

### `Core/DSP/Instruments/Alkaline/AlkalineParameters.h`

Edits in line order; apply bottom-up (last first) or by anchor.

#### ALKH-1 (C5) — declare `ALKALINE_FX_ROW_COUNT` and `alkaline_fx_seed[]`

**add** after line 43. Anchor (current text, lines 42–43):

```c
extern const instrument_menu_page_t alkaline_adv_menu_pages[];
extern const char alkaline_adv_instrument_display_label[];
```

Insert after the anchor:

```c
/*
 * The effect rows' reset seed (S107 P2, D4 / Q6).
 *
 * What:       ALKALINE_FX_ROW_COUNT values for the rows after the Alkaline's
 *             own (31..34: fx_type fx_rate fx_depth fx_mix): 0 (off), 40, 0,
 *             64.
 * Why:        as colloid_fx_seed[]: both Alkaline types' resets seed them.
 * Accessors:  InstrumentManager.c instrumentManager_seedFamilyRows().
 * Affiliates: the @advanced-rows rows and alkaline_param_index_t
 *             (AlkalineParameters.c, asserted there).
 */
#define ALKALINE_FX_ROW_COUNT 4u
extern const instrument_param_value_t alkaline_fx_seed[ALKALINE_FX_ROW_COUNT];
```

### `Core/DSP/Instruments/Alkaline/AlkalineParameters.c`

Edits in line order; apply bottom-up (last first) or by anchor.

#### ALKC-1 (C5, C11) — `@advanced-rows` comment: one file for both types

**modify** lines 313–315. Anchor (current text, lines 313–315):

```c
     * @advanced-rows: the rows below are the alx type's only (S099 P1 P-E;
     * chorus draft §5.2, §7.2, Q-12). tools/alkaline/make_init_alk.py writes
     * init.alk up to this marker and init.alx with every row.
```

Replace with:

```c
     * @advanced-rows: the rows below are the alx type's only (S099 P1 P-E;
     * chorus draft §5.2, §7.2, Q-12). S107 P2: a Basic Alkaline still stores
     * them (held rows; instrumentManager_storageRowCount()), and
     * tools/alkaline/make_init_alk.py writes the one init.alk with every
     * row. Their reset seed is alkaline_fx_seed[] (below the table).
```

#### ALKC-2 (C5) — define `alkaline_fx_seed[]` after the table's row-count assert

**add** after line 338. Anchor (current text, lines 336–338):

```c
_Static_assert(sizeof(alkaline_param_descriptors) / sizeof(alkaline_param_descriptors[0]) ==
                   ALK_PARAM_ADV_COUNT,
               "alkaline_param_descriptors must have one row per index (31 alk + 7 alx)");
```

Insert after the anchor:

```c

/*
 * The effect rows' reset seed (S107 P2, D4 / Q6). Contract:
 * AlkalineParameters.h.
 *
 * What: fx_type ADV_FX_OFF, fx_rate 40, fx_depth 0, fx_mix 64, indexed from
 * fx_type: init.alk's values apart from fx_type (1 there).
 * Accessors: InstrumentManager.c instrumentManager_seedFamilyRows().
 */
const instrument_param_value_t alkaline_fx_seed[ALKALINE_FX_ROW_COUNT] = {
    [ALK_PARAM_FX_TYPE - ALK_PARAM_FX_TYPE] = ADV_FX_OFF,
    [ALK_PARAM_FX_RATE - ALK_PARAM_FX_TYPE] = 40u,
    [ALK_PARAM_FX_DEPTH - ALK_PARAM_FX_TYPE] = 0u,
    [ALK_PARAM_FX_MIX - ALK_PARAM_FX_TYPE] = 64u,
};
_Static_assert(ALK_PARAM_FX_TYPE == ALKALINE_PARAM_DESCRIPTOR_COUNT &&
               ALK_PARAM_ADV_COUNT - ALK_PARAM_FX_TYPE == ALKALINE_FX_ROW_COUNT,
               "alkaline_fx_seed must cover exactly the rows after the Alkaline's own");
```


---

## 4. Instrument files, AutoSave, the undo snapshot (C3, C4, C6, C7, C8)

### `Core/Hardware/SD/storageTypes.c`

Edits in line order; apply bottom-up (last first) or by anchor.

#### ST-1 (C3) — `storage_instrumentTypeExtension()` returns the file family's token

**modify** lines 444–450. Anchor (current text, lines 444–450):

```c
    /*
     * Convert runtime instrument type to the 8.3 file extension.
     *
     * The extension is kept beside the type text because save and load must
     * agree on the same storage-level type vocabulary.
     */
    return storage_instrumentTypeToText(type);
```

Replace with:

```c
    /*
     * Convert runtime instrument type to the 8.3 file extension.
     *
     * What: the token of the type's file family root (S107 P2:
     * instrumentManager_typeFileFamily(); clx -> "col", alx -> "alk", every
     * other type its own token). Every Instrument filename the firmware
     * builds takes its extension from here: Kit member leaves
     * (storage_makeSavedInstrumentFilename(),
     * storage_makeSavedInstrumentDisplayFilename()), the root Instrument
     * Save name (filesystem_makeCanonicalInstrumentName()) and the reserved
     * temporary names (filesystem.c).
     * Why: Basic and Advanced Colloid (Alkaline) write one file type. The
     * registry's ".col" extension for clx is what the Kit check and the
     * browser match (instrumentManager_filenameMatchesType()); building
     * names from the slot token would write ".clx" files that nothing reads.
     * Inputs: type. Output: the family token, or NULL for an unregistered
     * type. The slot's own token (Kit type=, HCNAMES, AutoSave, Learn) stays
     * storage_instrumentTypeToText().
     */
    return storage_instrumentTypeToText(instrumentManager_typeFileFamily(type));
```

#### ST-5 (C4) — `storage_valueForInstrumentSaveSection()`: a held row is written as stored

**modify** lines 1058–1065. Anchor (current text, lines 1058–1065):

```c
    if (!instrument)
        return 0u;
    normal = instrument->parameter_images.instrument_parameters[descriptor_index];
    morph =
        instrument->parameter_images.morph_instrument_parameters[descriptor_index];
    if (view->mode != STORAGE_INSTRUMENT_SAVE_MORPH) {
        return morph_section ? morph : normal;
    }
```

Replace with:

```c
    if (!instrument)
        return 0u;
    normal = instrument->parameter_images.instrument_parameters[descriptor_index];
    morph =
        instrument->parameter_images.morph_instrument_parameters[descriptor_index];
    /*
     * S107 P2: a held row (descriptor_index at or past the type's own
     * descriptor_count, i.e. a Basic slot's effect rows) is written as stored,
     * Normal in [params] and Morph in [morph], on a Morph Save too.
     * Why: the Basic slot never uses those rows, so the current Morph amount
     * says nothing about them; projecting them would change an Advanced
     * sound's effect on a Basic load and re-save (R-HOLD: saved as loaded).
     * Inputs: view->type's registry row. Affiliates:
     * storage_formatInstrumentLineView() (walks the storage rows).
     */
    {
        const instrument_registry_entry_t *own =
            instrumentManager_registryEntry(view->type);

        if (view->mode != STORAGE_INSTRUMENT_SAVE_MORPH ||
            !own || descriptor_index >= own->descriptor_count) {
            return morph_section ? morph : normal;
        }
    }
```

#### ST-2 (C3, C4) — writer: family token in the header; the storage row count for both walks

**modify** lines 1080–1084. Anchor (current text, lines 1080–1084):

```c
    const instrument_registry_entry_t *entry =
        view ? instrumentManager_registryEntry(view->type) : NULL;
    uint16_t descriptor_ordinal;
    uint8_t i;
    const char *type_text = view ? storage_instrumentTypeToText(view->type) : NULL;
```

Replace with:

```c
    const instrument_registry_entry_t *entry =
        view ? instrumentManager_registryEntry(view->type) : NULL;
    uint16_t descriptor_ordinal;
    uint8_t i;
    /*
     * S107 P2: the file family's token and storage rows.
     *
     * What: the header line carries the family root's token ("type=col" for a
     * clx slot too, D2), and both row walks below run to the type's storage
     * row count (instrumentManager_storageRowCount(): 63 for col / clx, 35 for
     * alk / alx, descriptor_count for every other type).
     * Why: one file type for Basic and Advanced; a Basic slot writes back the
     * effect rows it holds, exactly as loaded (R-HOLD). The rows exist in the
     * shared descriptor array, so entry->descriptors[i] is valid to rows - 1.
     * Affiliates: storage_instrumentParseLine() (accepts only a family-root
     * header), storage_valueForInstrumentSaveSection() (held rows bypass the
     * Morph-Save projection).
     */
    const char *type_text = view
        ? storage_instrumentTypeToText(instrumentManager_typeFileFamily(view->type))
        : NULL;
    const uint8_t rows = view ? instrumentManager_storageRowCount(view->type) : 0u;
```

#### ST-3 (C4) — writer `[params]` walk to `rows`

**modify** lines 1123–1124. Anchor (current text, lines 1123–1124):

```c
    descriptor_ordinal = (uint16_t)(line_index - 5u);
    for (i = 0u; i < entry->descriptor_count; i++) {
```

Replace with:

```c
    descriptor_ordinal = (uint16_t)(line_index - 5u);
    for (i = 0u; i < rows; i++) {   /* S107 P2: storage rows (held rows too) */
```

#### ST-4 (C4) — writer `[morph]` walk to `rows`

**modify** lines 1156–1158. Anchor (current text, lines 1156–1158):

```c
        return storage_formatLiteral(dst, capacity, "[morph]\n");
    descriptor_ordinal--;
    for (i = 0u; i < entry->descriptor_count; i++) {
```

Replace with:

```c
        return storage_formatLiteral(dst, capacity, "[morph]\n");
    descriptor_ordinal--;
    for (i = 0u; i < rows; i++) {   /* S107 P2: storage rows (held rows too) */
```

#### ST-6 (C3) — parser: the header must name the expected type's family root

**modify** lines 2334–2338. Anchor (current text, lines 2334–2338):

```c
        } else if (storage_streq(key, "type")) {
            if (storage_instrumentTypeFromText(value) != state->expected_type)
                return STORAGE_STATUS_BAD_TYPE;
            state->seen_type = 1u;
        }
```

Replace with:

```c
        } else if (storage_streq(key, "type")) {
            /*
             * S107 P2 (D2): the header names a file family root, and it must
             * be the expected type's family: "type=col" loads into a col or a
             * clx slot; "type=clx" (an S099 .clx header) and another family
             * are refused (no backward compatibility).
             * Inputs: the header token, state->expected_type (the slot type
             * the caller is loading as). Output: BAD_TYPE on any mismatch.
             * Affiliates: storage_formatInstrumentLineView() (writes the
             * root token), instrumentManager_typeFileFamily().
             */
            const storage_instrument_type_t header =
                storage_instrumentTypeFromText(value);

            if (header >= INSTRUMENT_TYPE_UNKNOWN ||
                instrumentManager_typeFileFamily(header) != header ||
                header != instrumentManager_typeFileFamily(state->expected_type))
                return STORAGE_STATUS_BAD_TYPE;
            state->seen_type = 1u;
        }
```

#### ST-7 (C4) — parser: storage-scope key lookup

**modify** lines 2346–2348. Anchor (current text, lines 2346–2348):

```c
        const ParamDescriptor *descriptor =
            instrumentManager_descriptorIndexByKey(state->expected_type,
                                                   canonical_key, &index);
```

Replace with:

```c
        /*
         * S107 P2: the storage-scope lookup, so a Basic Colloid / Alkaline
         * stores the effect rows of an Advanced file into the staging slot
         * (held rows, R-HOLD). Nothing is applied here; the later apply walks
         * the type's own descriptor_count, so held rows never reach the voice.
         */
        const ParamDescriptor *descriptor =
            instrumentManager_storageDescriptorIndexByKey(state->expected_type,
                                                          canonical_key, &index);
```

#### ST-8 (C7) — `storage_instrumentCopyMainToMorphFallback()` covers the storage rows

**modify** lines 2447–2450. Anchor (current text, lines 2447–2450):

```c
    (void)slot;
    if (!entry || !instrument)
        return;
    for (i = 0u; i < entry->descriptor_count; i++) {
```

Replace with:

```c
    (void)slot;
    if (!entry || !instrument)
        return;
    /*
     * S107 P2: the storage rows, so a Basic slot's held morphable effect rows
     * (fx_rate fx_depth fx_mix) get the file's Normal value as their Morph
     * endpoint too, as an Advanced slot's would, when the file has no
     * [morph] section.
     */
    for (i = 0u; i < instrumentManager_storageRowCount(type); i++) {
```

### `Core/Bank/Scene/Autosave.c`

Edits in line order; apply bottom-up (last first) or by anchor.

#### AS-1 (C6) — `autosave_instrumentCellStored()` (static, before `autosave_getLivePayloadByte()`)

**add** before line 1151. Anchor (current text, lines 1151–1152):

```c
uint8_t autosave_getLivePayloadByte(uint16_t payload_offset, uint8_t *value)
{
```

Insert before the anchor:

```c
/*
 * Which Instrument cells the AutoSave record carries (S107 P2).
 *
 * What:       1 when a type stores the Normal (morph 0) or Morph (morph 1)
 *             endpoint of descriptor_index: index below
 *             instrumentManager_storageRowCount(type) (and the 64-cell
 *             image), and for Morph only a morphable descriptor; else 0.
 * Why:        one rule for the live getter, the record apply and the dirty
 *             markers, so a Basic Colloid / Alkaline's held effect rows
 *             (59..62 / 31..34) are written, restored and marked like every
 *             other stored cell (R-HOLD; before S107 the bound was the type's
 *             own descriptor_count). An Advanced type and every other type
 *             keep their previous cell set.
 * Inputs:     the slot's type, descriptor index, endpoint flag.
 * Outputs:    1 stored / 0 not stored. Pure.
 * Accessors:  autosave_getLivePayloadByte(), autosave_applyInstrumentPayload(),
 *             autosave_instrumentMarkerBase() and the whole-instrument loops.
 * Affiliates: the Instrument text writer's [params] / [morph] rule
 *             (storage_formatInstrumentLineView()), host law SF-HOLD-AS.
 */
static uint8_t autosave_instrumentCellStored(instrument_type_t type,
                                             uint8_t descriptor_index,
                                             uint8_t morph)
{
    const instrument_registry_entry_t *entry =
        instrumentManager_registryEntry(type);

    if (!entry || descriptor_index >= INSTRUMENT_PARAM_COUNT ||
        descriptor_index >= instrumentManager_storageRowCount(type))
        return 0u;
    if (morph && (entry->descriptors[descriptor_index].flags &
                  INSTRUMENT_PARAM_FLAG_MORPHABLE) == 0u)
        return 0u;
    return 1u;
}

```

#### AS-2 (C6) — getter, Normal cells: the stored-cell rule

**modify** lines 1405–1410. Anchor (current text, lines 1405–1410):

```c
            descriptor_index = (uint8_t)(
                field_offset - AUTOSAVE_INSTRUMENT_NORMAL_OFFSET);
            if (descriptor_index >= entry->descriptor_count ||
                descriptor_index >= INSTRUMENT_PARAM_COUNT) {
                return 0u;
            }
```

Replace with:

```c
            descriptor_index = (uint8_t)(
                field_offset - AUTOSAVE_INSTRUMENT_NORMAL_OFFSET);
            /* S107 P2: the storage rows (held rows included). */
            if (!autosave_instrumentCellStored(instrument->type,
                                               descriptor_index, 0u)) {
                return 0u;
            }
```

#### AS-3 (C6) — getter, Morph cells: the stored-cell rule

**modify** lines 1428–1435. Anchor (current text, lines 1428–1435):

```c
            descriptor_index = (uint8_t)(
                field_offset - AUTOSAVE_INSTRUMENT_MORPH_OFFSET);
            if (descriptor_index >= entry->descriptor_count ||
                descriptor_index >= INSTRUMENT_PARAM_COUNT ||
                (entry->descriptors[descriptor_index].flags &
                 INSTRUMENT_PARAM_FLAG_MORPHABLE) == 0u) {
                return 0u;
            }
```

Replace with:

```c
            descriptor_index = (uint8_t)(
                field_offset - AUTOSAVE_INSTRUMENT_MORPH_OFFSET);
            /* S107 P2: the storage rows (held rows included). */
            if (!autosave_instrumentCellStored(instrument->type,
                                               descriptor_index, 1u)) {
                return 0u;
            }
```

#### AS-4 (C6) — apply: restore every stored cell

**modify** lines 1797–1807. Anchor (current text, lines 1797–1807):

```c
    instrument = &scene->kit.instruments[instrument_slot];
    instrument->type = type;
    for (descriptor_index = 0u;
         descriptor_index < entry->descriptor_count &&
         descriptor_index < INSTRUMENT_PARAM_COUNT;
         descriptor_index++) {
        instrument->parameter_images.instrument_parameters[descriptor_index] =
            (instrument_param_value_t)instrument_record[
                AUTOSAVE_INSTRUMENT_NORMAL_OFFSET + descriptor_index];
        if ((entry->descriptors[descriptor_index].flags &
             INSTRUMENT_PARAM_FLAG_MORPHABLE) != 0u) {
```

Replace with:

```c
    instrument = &scene->kit.instruments[instrument_slot];
    instrument->type = type;
    /*
     * S107 P2: restore every cell the record carries
     * (autosave_instrumentCellStored()), held rows included. This apply does
     * not reset the slot first, so a narrower bound would leave a Basic
     * slot's held rows as the boot-time file load set them, not as the
     * record (the live state at the last mark) has them.
     */
    for (descriptor_index = 0u;
         autosave_instrumentCellStored(type, descriptor_index, 0u);
         descriptor_index++) {
        instrument->parameter_images.instrument_parameters[descriptor_index] =
            (instrument_param_value_t)instrument_record[
                AUTOSAVE_INSTRUMENT_NORMAL_OFFSET + descriptor_index];
        if (autosave_instrumentCellStored(type, descriptor_index, 1u)) {
```

#### AS-5 (C6) — marker base: accept every stored row

**modify** lines 2024–2027. Anchor (current text, lines 2024–2027):

```c
    entry = instrumentManager_registryEntry(instrument->type);
    if (!entry || descriptor_index >= entry->descriptor_count ||
        descriptor_index >= INSTRUMENT_PARAM_COUNT)
        return NULL;
```

Replace with:

```c
    entry = instrumentManager_registryEntry(instrument->type);
    /* S107 P2: the storage rows (held rows included). */
    if (!entry ||
        !autosave_instrumentCellStored(instrument->type, descriptor_index, 0u))
        return NULL;
```

#### AS-6 (C6) — `autosave_markInstrumentNormalDirty()` loop to the storage rows

**modify** lines 2204–2207. Anchor (current text, lines 2204–2207):

```c
    for (descriptor_index = 0u;
         descriptor_index < entry->descriptor_count;
         descriptor_index++) {
        autosave_markInstrumentNormalParameterDirty(
```

Replace with:

```c
    for (descriptor_index = 0u;   /* S107 P2: the storage rows */
         descriptor_index < instrumentManager_storageRowCount(instrument->type);
         descriptor_index++) {
        autosave_markInstrumentNormalParameterDirty(
```

#### AS-7 (C6) — `autosave_markInstrumentMorphDirty()` loop to the storage rows

**modify** lines 2235–2238. Anchor (current text, lines 2235–2238):

```c
    for (descriptor_index = 0u;
         descriptor_index < entry->descriptor_count;
         descriptor_index++) {
        autosave_markInstrumentMorphParameterDirty(
```

Replace with:

```c
    for (descriptor_index = 0u;   /* S107 P2: the storage rows */
         descriptor_index < instrumentManager_storageRowCount(instrument->type);
         descriptor_index++) {
        autosave_markInstrumentMorphParameterDirty(
```

#### AS-8 (C6) — `autosave_markWholeInstrumentDirty()`: count loop

**modify** lines 2273–2277. Anchor (current text, lines 2273–2277):

```c
        expected_count = (uint8_t)(AUTOSAVE_INSTRUMENT_TYPE_BYTES +
                                   AUTOSAVE_SOURCE_BYTES);
        for (descriptor_index = 0u;
             descriptor_index < entry->descriptor_count;
             descriptor_index++) {
```

Replace with:

```c
        expected_count = (uint8_t)(AUTOSAVE_INSTRUMENT_TYPE_BYTES +
                                   AUTOSAVE_SOURCE_BYTES);
        /*
         * S107 P2: both loops run to the storage rows, so a whole-instrument
         * replacement (an Instrument Load) marks a Basic slot's held effect
         * cells with the rest; the trace's expected and published counts
         * stay equal.
         */
        for (descriptor_index = 0u;
             descriptor_index < instrumentManager_storageRowCount(entry->type);
             descriptor_index++) {
```

#### AS-9 (C6) — `autosave_markWholeInstrumentDirty()`: mark loop

**modify** lines 2296–2299. Anchor (current text, lines 2296–2299):

```c
        for (descriptor_index = 0u;
             descriptor_index < entry->descriptor_count;
             descriptor_index++) {
            published_count = (uint8_t)(published_count +
```

Replace with:

```c
        for (descriptor_index = 0u;   /* S107 P2: the storage rows */
             descriptor_index < instrumentManager_storageRowCount(entry->type);
             descriptor_index++) {
            published_count = (uint8_t)(published_count +
```

### `Core/Bank/Scene/Preset/presetManager.c`

Edits in line order; apply bottom-up (last first) or by anchor.

#### PM-3 (C8) — comment only: InstrumentMrp / KitMrp Normal-to-Morph copy stays at `descriptor_count`

**modify** lines 2386–2389. Anchor (current text, lines 2386–2389):

```c
    entry = instrumentManager_registryEntry(destination->type);
    if (!entry)
        return 0u;
    for (index = 0u; index < entry->descriptor_count; index++) {
```

Replace with:

```c
    entry = instrumentManager_registryEntry(destination->type);
    if (!entry)
        return 0u;
    /*
     * S107 P2: the type's own rows only, not instrumentManager_storageRowCount().
     * A Basic Colloid / Alkaline's held effect rows are kept as loaded and
     * never changed by a user action (R-HOLD); a Morph-endpoint import is one,
     * so it leaves them as the slot's own file set them.
     */
    for (index = 0u; index < entry->descriptor_count; index++) {
```

#### PM-1 (C7) — `preset_restoreInstrumentSnapshot()` restores the storage rows

**modify** lines 2985–2989. Anchor (current text, lines 2985–2989):

```c
     * preset_snapshotCellRestored()). The loop bound is the type's own
     * descriptor count, the same domain the loader and serializer walk.
     */
    instrumentManager_resetSlot(&staged, type);
    for (i = 0u; i < entry->descriptor_count && i < INSTRUMENT_PARAM_COUNT; i++) {
```

Replace with:

```c
     * preset_snapshotCellRestored()). The loop bound is the type's storage
     * row count, the same domain the loader and serializer walk.
     * S107 P2: the storage rows (instrumentManager_storageRowCount()), so an
     * Instrument-Load undo returns a Basic Colloid / Alkaline's held effect
     * rows with the rest; the snapshot already holds all 64 cells.
     */
    instrumentManager_resetSlot(&staged, type);
    for (i = 0u; i < instrumentManager_storageRowCount(type) &&
                 i < INSTRUMENT_PARAM_COUNT; i++) {
```

#### PM-2 (C7) — `preset_restoreInstrumentMorphSnapshot()` restores the storage rows

**modify** lines 3057–3059. Anchor (current text, lines 3057–3059):

```c
    if (destination->type == type) {
        for (i = 0u; i < entry->descriptor_count && i < INSTRUMENT_PARAM_COUNT; i++) {
            if (!preset_snapshotCellRestored(&entry->descriptors[i], 1u))
```

Replace with:

```c
    if (destination->type == type) {
        /* S107 P2: the storage rows, held morphable effect rows included
         * (as preset_restoreInstrumentSnapshot()). */
        for (i = 0u; i < instrumentManager_storageRowCount(type) &&
                     i < INSTRUMENT_PARAM_COUNT; i++) {
            if (!preset_snapshotCellRestored(&entry->descriptors[i], 1u))
```

#### PM-4 (C8) — comment only: reset Morph to Normal stays at `descriptor_count`

**modify** lines 5366–5367. Anchor (current text, lines 5366–5367):

```c
    images = &dst->parameter_images;
    for (i = 0u; i < entry->descriptor_count; i++) {
```

Replace with:

```c
    images = &dst->parameter_images;
    /* S107 P2: own rows only; a Basic slot's held effect rows are never
     * changed by a user action (R-HOLD). */
    for (i = 0u; i < entry->descriptor_count; i++) {
```

#### PM-5 (C8) — comment only: copy Normal to Morph stays at `descriptor_count`

**modify** lines 5424–5425. Anchor (current text, lines 5424–5425):

```c
    dst_images = &dst->parameter_images;
    for (i = 0u; i < entry->descriptor_count; i++) {
```

Replace with:

```c
    dst_images = &dst->parameter_images;
    /* S107 P2: own rows only; a Basic slot's held effect rows are never
     * changed by a user action (R-HOLD). */
    for (i = 0u; i < entry->descriptor_count; i++) {
```


---

## 5. `filesystem.c`: the per-folder name cache and the registry loops (C9, C10)

The rule (FS-1's comment): every tag write stores a family root, every tag compare maps
the asked type through `instrumentManager_typeFileFamily()`, and registry-wide loops visit
root rows only. Sites that need no edit, and why:

| Site | Line | Why no edit |
|---|---|---|
| `filesystem_clearNameCacheStorage()` | 2035 | writes `UNKNOWN` |
| rebuild scan start `filesystem_startInstrumentIndexRebuildScan()` | 4592 | writes `op_instrument_index_type`, a root since FS-10 / FS-7 |
| `filesystem_validateInstrumentIndexRow()` | 12008 | passes the tag to the reserved-name test, which builds the family extension (ST-1) |
| `filesystem_recordInstrumentFile()` | 12111, 12114 | compares and writes the classifier's result, a root since FS-3 |
| `filesystem_updateInstrumentCacheAfterSave()` | 12534, 12537 | the same |
| `filesystem_scanInstruments_tick()` | 23793, 23796 | `entry->type` is a root row (FS-6; a one-type scan starts on a root) |
| `filesystem_createBootIndexBlocking()` | 30642 | root rows only (FS-8) |
| the single-type registry lookups | 4581, 4869, 4885 (case 5 itself is FS-5), 5002, 10685, 31514 | they look up a root type |
| `instrumentManager_storageDirectory()` users | 5172, 17667, 18081, 18097, 33145, 35871 | the `clx` / `alx` rows name the root's folder (IM-1) |
| the repair candidate compare | 12386 | classifier result (root) against the root-only pass type (FS-9) |

### `Core/Hardware/SD/filesystem.c`

Edits in line order; apply bottom-up (last first) or by anchor.

#### FS-1 (C9) — comment on `fs_list_cache_type`: the tag is a file family

**add** before line 1952. Anchor (current text, line 1952):

```c
static instrument_type_t fs_list_cache_type = INSTRUMENT_TYPE_UNKNOWN;
```

Insert before the anchor:

```c
/*
 * The Instrument name cache's tag (S107 P2: a file family).
 *
 * What: while fs_list_cache_kind is FS_NAME_CACHE_INSTRUMENT, the family root
 * (instrumentManager_typeFileFamily()) whose folder the cached names list:
 * col for both Colloid types, alk for both Alkaline types, every other type
 * itself. The cache is per folder, not per type.
 * Why: Basic and Advanced Colloid (Alkaline) share one folder and one file
 * type. A per-type tag would make the ColAdv browser count 0 rows of a cache
 * filled from Colloid/, and every scan or save from the other class would
 * clear and refill the cache.
 * Rule: every write stores a family root; every compare maps the asked type
 * through instrumentManager_typeFileFamily(). Writers:
 * filesystem_requestLoadInstrumentIndex(), the rebuild scan start,
 * filesystem_recordInstrumentFile() / filesystem_updateInstrumentCacheAfterSave()
 * (classifier result, a root), the Instrument scan and the boot index loop
 * (root rows only). Compares: filesystem_cachedInstrumentCount(),
 * filesystem_instrumentCacheStemMatches(),
 * filesystem_instrumentNameCacheLoaded().
 */
```

#### FS-5 (C10) — boot index writer, all-types mode: skip a row that isn't its own family

**modify** lines 4884–4890. Anchor (current text, lines 4884–4890):

```c
    case 5: /* OPEN registry-defined Instrument subdirectory */
        entry = instrumentManager_registryEntryAt(
            op_instrument_scan_registry_index);
        if (!entry || !entry->storage_directory) {
            filesystem_finish(FS_STATUS_ERROR);
            return;
        }
```

Replace with:

```c
    case 5: /* OPEN registry-defined Instrument subdirectory */
        entry = instrumentManager_registryEntryAt(
            op_instrument_scan_registry_index);
        if (!entry || !entry->storage_directory) {
            filesystem_finish(FS_STATUS_ERROR);
            return;
        }
        /*
         * S107 P2: one folder per file family. In the all-types mode
         * (op_instrument_index_type UNKNOWN) a family member's row (clx,
         * alx) names its root's folder, which the root's own pass handles:
         * skip it, exactly as phase 12 advances, so the folder is neither
         * written twice nor created under the member's old name. The
         * single-type mode always arrives here on a root row
         * (op_instrument_index_type is stored as a family root).
         */
        if (op_instrument_index_type == INSTRUMENT_TYPE_UNKNOWN &&
            instrumentManager_typeFileFamily(entry->type) != entry->type) {
            if ((uint8_t)(op_instrument_scan_registry_index + 1u) >=
                    instrumentManager_registryCount())
                op_phase = 14u;
            else
                op_instrument_scan_registry_index++;
            return;
        }
```

#### FS-2 (C9) — `filesystem_cachedInstrumentCount()` compares families

**modify** lines 11727–11729. Anchor (current text, lines 11727–11729):

```c
    if (fs_list_cache_kind != FS_NAME_CACHE_INSTRUMENT ||
        type >= INSTRUMENT_TYPE_UNKNOWN || type != fs_list_cache_type)
        return 0u;
```

Replace with:

```c
    /* S107 P2: the cache is per folder; a clx (alx) request reads the
     * Colloid (Alkaline) cache. */
    if (fs_list_cache_kind != FS_NAME_CACHE_INSTRUMENT ||
        type >= INSTRUMENT_TYPE_UNKNOWN ||
        instrumentManager_typeFileFamily(type) != fs_list_cache_type)
        return 0u;
```

#### FS-3 (C9) — the filename classifier returns the file family

**modify** lines 11766–11769. Anchor (current text, lines 11766–11769):

```c
        if (entry &&
            instrumentManager_filenameMatchesType(filename, entry->type)) {
            return entry->type;
        }
```

Replace with:

```c
        /*
         * S107 P2: return the file family root. A ".col" file is a Colloid
         * file for both Colloid types (the clx row matches ".col" too); the
         * root's row comes first, and the mapping keeps the result a root
         * whatever the registry order. Callers tag and compare the per-folder
         * name cache with it, and the name repair compares it with its
         * root-only pass type.
         */
        if (entry &&
            instrumentManager_filenameMatchesType(filename, entry->type)) {
            return instrumentManager_typeFileFamily(entry->type);
        }
```

#### FS-4 (C9) — `filesystem_instrumentCacheStemMatches()` compares families

**modify** lines 12053–12056. Anchor (current text, lines 12053–12056):

```c
    return (uint8_t)(
        fs_list_cache_kind == FS_NAME_CACHE_INSTRUMENT &&
        type < INSTRUMENT_TYPE_UNKNOWN &&
        type == fs_list_cache_type &&
```

Replace with:

```c
    /* S107 P2: identity is per file family (one folder), so a clx stem and a
     * col stem with the same name are the same file. */
    return (uint8_t)(
        fs_list_cache_kind == FS_NAME_CACHE_INSTRUMENT &&
        type < INSTRUMENT_TYPE_UNKNOWN &&
        instrumentManager_typeFileFamily(type) == fs_list_cache_type &&
```

#### FS-7 (C10) — the post-save index refresh runs on the family root

**modify** line 18345. Anchor (current text, line 18345):

```c
        op_instrument_index_type = op_instrument_save_type;
```

Replace with:

```c
        /* S107 P2: the family root, so a ColAdv save refreshes
         * Colloid/.hcindex on the Colloid row (one folder per family). */
        op_instrument_index_type =
            instrumentManager_typeFileFamily(op_instrument_save_type);
```

#### FS-6 (C10) — Instrument scan, all-types mode: skip a row that isn't its own family

**modify** lines 23788–23791. Anchor (current text, lines 23788–23791):

```c
        if (!entry) {
            op_phase = 12; // all types scanned
            return;
        }
```

Replace with:

```c
        if (!entry) {
            op_phase = 12; // all types scanned
            return;
        }
        /*
         * S107 P2: one folder per file family. In the all-types mode a family
         * member's row names its root's folder, already scanned on the root's
         * row: skip it and stay in this phase for the next row. A one-type
         * scan always starts on a root row (filesystem_requestLoadInstrumentIndex()
         * and the boot loop store roots).
         */
        if (!op_instrument_scan_one_type &&
            instrumentManager_typeFileFamily(entry->type) != entry->type) {
            op_instrument_scan_registry_index++;
            return;
        }
```

#### FS-8 (C10) — `filesystem_createBootIndexBlocking()`: skip family members

**modify** lines 30633–30639. Anchor (current text, lines 30633–30639):

```c
        if (!entry) {
            op_instrument_scan_one_type = 0u;
            filesystem_clearInstrumentCacheStorage();
            return 0u;
        }

        op_instrument_scan_registry_index = i;
```

Replace with:

```c
        if (!entry) {
            op_instrument_scan_one_type = 0u;
            filesystem_clearInstrumentCacheStorage();
            return 0u;
        }
        /*
         * S107 P2: one folder per file family. A member's row (clx, alx)
         * names its root's folder, which the root's pass scans and indexes;
         * skipping it saves a second scan and a second identical .hcindex
         * write at boot, and never recreates /Instrument/ColAdv or AlkAdv.
         */
        if (instrumentManager_typeFileFamily(entry->type) != entry->type)
            continue;

        op_instrument_scan_registry_index = i;
```

#### FS-9 (C10) — `filesystem_repairInstrumentNamesBlocking()`: skip family members

**modify** lines 31589–31591. Anchor (current text, lines 31589–31591):

```c
        if (!entry ||
            !filesystem_startRepairInstrumentNames(entry->type, NULL))
            return 0u;
```

Replace with:

```c
        if (!entry)
            return 0u;
        /*
         * S107 P2: one folder per file family; the root's pass repairs the
         * shared folder (the classifier returns the root, which the repair
         * compares with its pass type), so a member's pass would only
         * repeat the walk.
         */
        if (instrumentManager_typeFileFamily(entry->type) != entry->type)
            continue;
        if (!filesystem_startRepairInstrumentNames(entry->type, NULL))
            return 0u;
```

#### FS-10 (C9, C10) — `filesystem_requestLoadInstrumentIndex()` stores the family root

**modify** lines 35870–35877. Anchor (current text, lines 35870–35877):

```c
    if (type >= INSTRUMENT_TYPE_UNKNOWN ||
        !instrumentManager_storageDirectory(type) ||
        status == FS_STATUS_BUSY)
        return false;
    filesystem_clearInstrumentCacheStorage();
    fs_list_cache_kind = FS_NAME_CACHE_INSTRUMENT;
    fs_list_cache_type = type;
    op_instrument_index_type = type;
```

Replace with:

```c
    if (type >= INSTRUMENT_TYPE_UNKNOWN ||
        !instrumentManager_storageDirectory(type) ||
        status == FS_STATUS_BUSY)
        return false;
    /*
     * S107 P2: the cache and the index work are per file family. A ColAdv
     * (AlkAdv) request reads Colloid/.hcindex (Alkaline/) into a cache tagged
     * with the root, which filesystem_cachedInstrumentCount() then serves to
     * either class; the rebuild scan and index write start on the root row.
     */
    type = instrumentManager_typeFileFamily(type);
    filesystem_clearInstrumentCacheStorage();
    fs_list_cache_kind = FS_NAME_CACHE_INSTRUMENT;
    fs_list_cache_type = type;
    op_instrument_index_type = type;
```

#### FS-11 (C9) — `filesystem_instrumentNameCacheLoaded()` compares families

**modify** lines 35996–35998. Anchor (current text, lines 35996–35998):

```c
    return (uint8_t)(type < INSTRUMENT_TYPE_UNKNOWN &&
                     fs_list_cache_kind == FS_NAME_CACHE_INSTRUMENT &&
                     fs_list_cache_type == type &&
```

Replace with:

```c
    /* S107 P2: per file family (one folder); see fs_list_cache_type. */
    return (uint8_t)(type < INSTRUMENT_TYPE_UNKNOWN &&
                     fs_list_cache_kind == FS_NAME_CACHE_INSTRUMENT &&
                     fs_list_cache_type == instrumentManager_typeFileFamily(type) &&
```


---

## 6. Generators and the host-test Makefile (C11, C12)

### `tools/colloid/make_init_col.py`

Edits in line order; apply bottom-up (last first) or by anchor.

#### GC-1 (C11) — docstring: one file, every row

**modify** lines 25–26. Anchor (current text, lines 25–26):

```python
            S096 P3: pitch envelope 0/40/0/40 with pam 63 (none); noise 0,
            tone 63, width 127, pan 63.
```

Replace with:

```python
            S096 P3: pitch envelope 0/40/0/40 with pam 63 (none); noise 0,
            tone 63, width 127, pan 63.
            S107 P2: one file for both Colloid types (one file family):
            init.col carries every row of the table, the @advanced-rows
            effect rows too (INIT_ADV: fx_type 1, the Juno I chorus on,
            fx_rate 40, fx_depth 0, fx_mix 64), under the header type=col.
            A Basic slot holds those rows unused; a ColAdv slot loading
            init.col plays the effect. init.clx and the ColAdv folder are
            gone.
```

#### GC-2 (C11) — remove the `init.clx` output path

**modify** lines 50–51. Anchor (current text, lines 50–51):

```python
OUT = os.path.join(ROOT, "SD_CARD", "Instrument", "Colloid", "init.col")
OUT_ADV = os.path.join(ROOT, "SD_CARD", "Instrument", "ColAdv", "init.clx")
```

Replace with:

```python
OUT = os.path.join(ROOT, "SD_CARD", "Instrument", "Colloid", "init.col")
```

#### GC-3 (C11) — `INIT_ADV` comment

**modify** lines 84–87. Anchor (current text, lines 84–87):

```python
# S099 P1: the clx type's rows (after the @advanced-rows marker); S099 P2:
# the effect's rows: fx chr, dpt 0 (I, the Juno-60's mode I, the S099 P1
# init's sound), rte 40 (for dpt 3..127), mix 64 (dry and wet at -3 dB each);
# no csr (S099 P2: the source follows the route); by ear in the D-G6 listening
```

Replace with:

```python
# S099 P1: the clx type's rows (after the @advanced-rows marker); S099 P2:
# the effect's rows: fx chr, dpt 0 (I, the Juno-60's mode I, the S099 P1
# init's sound), rte 40 (for dpt 3..127), mix 64 (dry and wet at -3 dB each);
# no csr (S099 P2: the source follows the route); by ear in the D-G6 listening.
# S107 P2: written into the one init.col (both Colloid types; D3).
```

#### GC-4 (C11) — one job: `init.col` with every row

**modify** line 124. Anchor (current text, line 124):

```python
    jobs = [(OUT, "col", basic, INIT), (OUT_ADV, "clx", basic + adv, {**INIT, **INIT_ADV})]
```

Replace with:

```python
    # S107 P2: one file family, one file: every row (the effect rows held by
    # a Basic slot), the family root's header token "col".
    jobs = [(OUT, "col", basic + adv, {**INIT, **INIT_ADV})]
```

### `tools/alkaline/make_init_alk.py`

Edits in line order; apply bottom-up (last first) or by anchor.

#### GA-1 (C11) — docstring: one file, every row

**modify** lines 16–17. Anchor (current text, lines 16–17):

```python
            selectors 255 (INSTRUMENT_TARGET_TOKEN_OFF).
Why:        S093 P4 F1 (user): Instrument Load only lists files and a slot's
```

Replace with:

```python
            selectors 255 (INSTRUMENT_TARGET_TOKEN_OFF).
            S107 P2: one file for both Alkaline types (one file family):
            init.alk carries every row, the @advanced-rows effect rows too
            (INIT_ADV: fx_type 1, fx_rate 40, fx_depth 0, fx_mix 64), under
            the header type=alk. init.alx and the AlkAdv folder are gone.
Why:        S093 P4 F1 (user): Instrument Load only lists files and a slot's
```

#### GA-2 (C11) — remove the `init.alx` output path

**modify** lines 39–40. Anchor (current text, lines 39–40):

```python
OUT = os.path.join(ROOT, "SD_CARD", "Instrument", "Alkaline", "init.alk")
OUT_ADV = os.path.join(ROOT, "SD_CARD", "Instrument", "AlkAdv", "init.alx")
```

Replace with:

```python
OUT = os.path.join(ROOT, "SD_CARD", "Instrument", "Alkaline", "init.alk")
```

#### GA-3 (C11) — `INIT_ADV` comment

**modify** lines 69–71. Anchor (current text, lines 69–71):

```python
# S099 P1 (P-E): the alx rows (after the @advanced-rows marker); S099 P2: fx
# chr, dpt 0 (I), rte 40 (for dpt 3..127), mix 64 (dry and wet at -3 dB); the
# cbw cdv cwd rows are gone (tone fixed, drive and width derived)
```

Replace with:

```python
# S099 P1 (P-E): the alx rows (after the @advanced-rows marker); S099 P2: fx
# chr, dpt 0 (I), rte 40 (for dpt 3..127), mix 64 (dry and wet at -3 dB); the
# cbw cdv cwd rows are gone (tone fixed, drive and width derived).
# S107 P2: written into the one init.alk (both Alkaline types; D3).
```

#### GA-4 (C11) — one job: `init.alk` with every row

**modify** line 109. Anchor (current text, line 109):

```python
    jobs = [(OUT, "alk", basic, INIT), (OUT_ADV, "alx", basic + adv, {**INIT, **INIT_ADV})]
```

Replace with:

```python
    # S107 P2: one file family, one file: every row (the effect rows held by
    # a Basic slot), the family root's header token "alk".
    jobs = [(OUT, "alk", basic + adv, {**INIT, **INIT_ADV})]
```

### `tools/dsp_test/Makefile`

Edits in line order; apply bottom-up (last first) or by anchor.

#### MK-1 (C12) — `.PHONY`: add `storage_family`

**modify** line 82. Anchor (current text, line 82):

```make
        gen_arp host_metadata
all:
```

Replace with:

```make
        gen_arp host_metadata storage_family
all:
```

#### MK-2 (C12) — `all`: add `storage_family`

**modify** lines 90–91. Anchor (current text, lines 90–91):

```make
     gen_arp host_metadata

```

Replace with:

```make
     gen_arp host_metadata storage_family

```

#### MK-3 (C12) — the `storage_family` target, after `host_metadata`

**add** after line 1259. Anchor (current text, line 1259):

```make
	else echo "host_metadata_break2: caught (HM-3 fails as expected)"; fi
```

Insert after the anchor:

```make

# S107 P2: one file type for Basic and Advanced Colloid / Alkaline, laws
# SF-* in modules/storage_family.c. The firmware text under test is
# extracted whole: the registry object, the file family table and its
# accessors, the reset seed, the Instrument file parser and writer, the
# AutoSave stored-cell rule and record apply, and the per-folder name
# cache. Breaks: the parser back to the use-scope key lookup (SF-HOLD-LOAD
# must fail); the AutoSave rule back to descriptor_count (SF-HOLD-AS must
# fail); the filename builder back to the slot token (SF-NAME must fail).
SF_IM  := $(ROOT)/Core/DSP/Instruments/InstrumentManager
SF_COL := $(ROOT)/Core/DSP/Instruments/Colloid/ColloidParameters
SF_ALK := $(ROOT)/Core/DSP/Instruments/Alkaline/AlkalineParameters
storage_family: | $(GEN)
	$(EX) --src $(SF_IM).h \
	  --macro INSTRUMENT_PARAM_COUNT --macro INSTRUMENT_SLOT_COUNT \
	  --macro INSTRUMENT_TARGET_TOKEN_OFF --macro INSTRUMENT_TARGET_VOICE_FIRST \
	  --macro INSTRUMENT_TARGET_VOICE_EFFECT \
	  --macro INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST \
	  --macro INSTRUMENT_PARAM_FLAG_MORPHABLE --macro ADV_FX_OFF \
	  --typedef instrument_type_t --typedef instrument_binding_kind_t \
	  --out $(GEN)/sf_imh.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneData.h \
	  --typedef instrument_parameter_images_t --typedef kit_instrument_slot_t \
	  --out $(GEN)/sf_scene.h
	$(EX) --src $(SF_COL).h --macro COLLOID_PARAM_DESCRIPTOR_COUNT \
	  --macro COLLOID_ADV_PARAM_DESCRIPTOR_COUNT --macro COLLOID_FX_ROW_COUNT \
	  --out $(GEN)/sf_colh.h
	$(EX) --src $(SF_ALK).h --macro ALKALINE_PARAM_DESCRIPTOR_COUNT \
	  --macro ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT --macro ALKALINE_FX_ROW_COUNT \
	  --out $(GEN)/sf_alkh.h
	$(EX) --src $(SF_COL).c --typedef colloid_param_index_t \
	  --object colloid_fx_seed --out $(GEN)/sf_colc.c
	$(EX) --src $(SF_ALK).c --typedef alkaline_param_index_t \
	  --object alkaline_fx_seed --out $(GEN)/sf_alkc.c
	$(EX) --src $(ROOT)/Core/Hardware/SD/storageTypes.h \
	  --macro STORAGE_KIT_SLOT_COUNT --macro STORAGE_KIT_MEMBER_FILENAME_MAX \
	  --macro STORAGE_KIT_DISPLAY_NAME_LEN --macro STORAGE_INSTRUMENT_HAT \
	  --typedef storage_status_t --typedef storage_kitset_t \
	  --typedef storage_instrument_state_t \
	  --typedef storage_instrument_save_mode_t \
	  --typedef storage_instrument_write_view_t --out $(GEN)/sf_sth.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Autosave.h \
	  --macro AUTOSAVE_SCENE_COUNT --macro AUTOSAVE_INSTRUMENTS_PER_KIT \
	  --macro AUTOSAVE_INSTRUMENT_PARAMETER_BYTES \
	  --macro AUTOSAVE_INSTRUMENT_TYPE_OFFSET --macro AUTOSAVE_INSTRUMENT_TYPE_BYTES \
	  --macro AUTOSAVE_INSTRUMENT_NORMAL_OFFSET \
	  --macro AUTOSAVE_INSTRUMENT_MORPH_OFFSET --out $(GEN)/sf_ash.h
	$(EX) --src $(SF_IM).c \
	  --macro INSTRUMENT_REGISTRY_COUNT \
	  --object instrument_registry --object instrument_file_family_of \
	  --func instrumentManager_lower --func instrumentManager_registryEntry \
	  --func instrumentManager_registryCount --func instrumentManager_registryEntryAt \
	  --func instrumentManager_typeFromText --func instrumentManager_filenameMatchesType \
	  --func instrumentManager_storageDirectory --func instrumentManager_descriptor \
	  --func instrumentManager_descriptorIndexByKey \
	  --func instrumentManager_typeFileFamily --func instrumentManager_storageRowCount \
	  --func instrumentManager_storageDescriptorIndexByKey \
	  --func instrumentManager_seedFamilyRows --func instrumentManager_resetSlot \
	  --func instrumentManager_descriptorInEntry --out $(GEN)/sf_im.c
	$(EX) --src $(ROOT)/Core/Hardware/SD/storageTypes.c \
	  --macro STORAGE_SECTION_TOP --macro STORAGE_SECTION_PARAMS \
	  --macro STORAGE_SECTION_MORPH --macro STORAGE_INSTRUMENT_KEY_MAX \
	  --func storage_formatLiteral --func storage_formatAssignmentText \
	  --func storage_formatAssignmentU16 --func storage_formatAssignmentU8 \
	  --func storage_streq --func storage_trimLeft --func storage_trimRight \
	  --func storage_splitKeyValue --func storage_parseU8 \
	  --func storage_canonicalInstrumentKey --func storage_instrumentTypeFromText \
	  --func storage_instrumentFilenameMatchesType --func storage_instrumentTypeToText \
	  --func storage_instrumentTypeExtension --func storage_filenameChar \
	  --func storage_displayFilenameChar \
	  --func storage_makeSavedInstrumentDisplayFilename \
	  --func storage_interpolateMorphEndpoint \
	  --func storage_descriptorWritableInSection \
	  --func storage_valueForInstrumentSaveSection \
	  --func storage_formatInstrumentLineView --func storage_kitsetFinalize \
	  --func storage_instrumentStateInit --func storage_instrumentParseLine \
	  --func storage_instrumentFinalize \
	  --func storage_instrumentCopyMainToMorphFallback --out $(GEN)/sf_st.c
	$(EX) --src $(ROOT)/Core/Bank/Scene/Autosave.c \
	  --func autosave_instrumentCellStored --func autosave_applyInstrumentPayload \
	  --out $(GEN)/sf_as.c
	$(EX) --src $(ROOT)/Core/Hardware/SD/filesystem.c \
	  --func filesystem_instrumentTypeFromFilename \
	  --func filesystem_cachedInstrumentCount \
	  --func filesystem_instrumentCacheStemMatches \
	  --func filesystem_instrumentNameCacheLoaded --out $(GEN)/sf_fs.c
	$(HOSTCC) $(HOSTFLAGS) -fshort-enums modules/storage_family.c \
	  -o build/storage_family
	./build/storage_family
	mkdir -p build/break_sf_hold build/break_sf_as build/break_sf_ext
	sed 's/instrumentManager_storageDescriptorIndexByKey(state->expected_type,/instrumentManager_descriptorIndexByKey(state->expected_type,/' \
	  $(GEN)/sf_st.c > build/break_sf_hold/sf_st.c
	@grep -q 'instrumentManager_descriptorIndexByKey(state->expected_type,' \
	  build/break_sf_hold/sf_st.c || \
	  { echo "storage_family_break_hold: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sf_hold $(HOSTFLAGS) -fshort-enums \
	  modules/storage_family.c -o build/storage_family_break_hold
	@if ./build/storage_family_break_hold >/dev/null 2>&1; then \
	  echo "storage_family_break_hold: FAILED (held rows dropped on load not caught)"; exit 1; \
	else echo "storage_family_break_hold: caught (SF-HOLD-LOAD fails as expected)"; fi
	sed 's/descriptor_index >= instrumentManager_storageRowCount(type))/descriptor_index >= entry->descriptor_count)/' \
	  $(GEN)/sf_as.c > build/break_sf_as/sf_as.c
	@grep -q 'descriptor_index >= entry->descriptor_count)' \
	  build/break_sf_as/sf_as.c || \
	  { echo "storage_family_break_as: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sf_as $(HOSTFLAGS) -fshort-enums \
	  modules/storage_family.c -o build/storage_family_break_as
	@if ./build/storage_family_break_as >/dev/null 2>&1; then \
	  echo "storage_family_break_as: FAILED (held rows dropped by AutoSave not caught)"; exit 1; \
	else echo "storage_family_break_as: caught (SF-HOLD-AS fails as expected)"; fi
	sed 's/storage_instrumentTypeToText(instrumentManager_typeFileFamily(type))/storage_instrumentTypeToText(type)/' \
	  $(GEN)/sf_st.c > build/break_sf_ext/sf_st.c
	@grep -q 'return storage_instrumentTypeToText(type);' \
	  build/break_sf_ext/sf_st.c || \
	  { echo "storage_family_break_ext: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sf_ext $(HOSTFLAGS) -fshort-enums \
	  modules/storage_family.c -o build/storage_family_break_ext
	@if ./build/storage_family_break_ext >/dev/null 2>&1; then \
	  echo "storage_family_break_ext: FAILED (token filenames not caught)"; exit 1; \
	else echo "storage_family_break_ext: caught (SF-NAME fails as expected)"; fi
```


---

## 7. New file: `tools/dsp_test/modules/storage_family.c` (C13)

**Add** the file below. The laws and break builds are as plan §6, apart from the scope
changes in A5. The `storage_family` target (MK-3) extracts the firmware text into
`build/gen/sf_*` and compiles this file with `-fshort-enums`.

```c
/*
 * storage_family.c - host laws SF-* for one file type per Colloid / Alkaline
 * family (S107 P2).
 *
 * What:       compiles the extracted firmware text (build/gen/sf_*.c / .h:
 *             the registry object and the file family table with their
 *             accessors, the reset seed, the Instrument file parser and
 *             writer, the AutoSave stored-cell rule and record apply, the
 *             per-folder name cache) over host stand-ins for the types the
 *             64-bit host can't take from the firmware headers
 *             (ParamDescriptor holds a pointer) and for the other eight
 *             types' tables, and checks:
 *               SF-FAM        clx -> col, alx -> alk, every other type
 *                             itself; storage rows 63 / 63 / 35 / 35 and the
 *                             own count elsewhere; a member's registry row
 *                             has the root's extension, folder and table;
 *               SF-NAME       the built extension is the family's; ".col"
 *                             matches clx, ".clx" matches nothing;
 *               SF-HDR        the writer's header is the root token; the
 *                             parser takes only the expected family's root;
 *               SF-SEED       every family member's reset seeds 0/40/0/64
 *                             in all three images; other types untouched;
 *               SF-HOLD-LOAD  a Basic slot stores an Advanced file's effect
 *                             rows, with and without a [morph] section;
 *               SF-HOLD-SAVE  it writes them back as loaded, on a Morph Save
 *                             too, and a load / save round trip is stable;
 *               SF-HOLD-USE   the use-scope lookups don't reach a held row;
 *               SF-HOLD-AS    AutoSave stores, restores and bounds the held
 *                             cells;
 *               SF-KIT        a clx Kit member must be a .col file;
 *               SF-CACHE      the name cache is per folder.
 * Why:        a Basic Colloid / Alkaline must carry an Advanced file's effect
 *             through load, AutoSave and save unchanged without ever using
 *             it (R-HOLD), and both classes must share one folder and file.
 * Inputs:     none.  Outputs: a line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test storage_family.
 * Affiliates: InstrumentManager.c/.h, ColloidParameters.c/.h,
 *             AlkalineParameters.c/.h, storageTypes.c/.h, Autosave.c/.h,
 *             filesystem.c, S107_P2_COLLOID_ALKALINE_COMBI_FILE.md §6.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>

/* --- firmware enums and macros (extracted) ---------------------------- */
#include "sf_imh.h"
typedef uint8_t instrument_param_value_t;   /* InstrumentManager.h, one line */
#include "sf_scene.h"
#include "sf_colh.h"
#include "sf_alkh.h"

/* --- stand-ins for the types the host can't take from the headers ----- */
typedef struct {
    const char *file_key;
    uint8_t flags;
    struct { instrument_binding_kind_t kind; } runtime;
} ParamDescriptor;
typedef struct { uint8_t descriptor_index[16]; } instrument_menu_page_t;
typedef struct {                 /* field order as InstrumentManager.h */
    instrument_type_t type;
    const char *type_text;
    const char *display_label;
    const char *extension;
    const char *storage_directory;
    uint8_t type_flags;
    const ParamDescriptor *descriptors;
    uint8_t descriptor_count;
    const instrument_menu_page_t *menu_pages;
    uint8_t menu_page_count;
    uint8_t switch_row_plus1;
} instrument_registry_entry_t;
typedef instrument_type_t storage_instrument_type_t;

/* The other eight types' rows: three-row stand-in tables. */
#define SF_OTHER_ROWS 3u
#define SF_STUB(lc)                                                      \
    static const char lc##_instrument_display_label[] = #lc;              \
    static ParamDescriptor lc##_param_descriptors[SF_OTHER_ROWS];        \
    static const instrument_menu_page_t lc##_menu_pages[1];
SF_STUB(drum) SF_STUB(snare) SF_STUB(cymbal) SF_STUB(hihat)
SF_STUB(tetrakt) SF_STUB(katran)
#define DRUM_INSTRUMENT_TYPE_FLAGS     1u
#define DRUM_PARAM_DESCRIPTOR_COUNT    SF_OTHER_ROWS
#define DRUM_MENU_PAGE_COUNT           1u
#define SNARE_INSTRUMENT_TYPE_FLAGS    1u
#define SNARE_PARAM_DESCRIPTOR_COUNT   SF_OTHER_ROWS
#define SNARE_MENU_PAGE_COUNT          1u
#define CYMBAL_INSTRUMENT_TYPE_FLAGS   1u
#define CYMBAL_PARAM_DESCRIPTOR_COUNT  SF_OTHER_ROWS
#define CYMBAL_MENU_PAGE_COUNT         1u
#define HIHAT_INSTRUMENT_TYPE_FLAGS    1u
#define HIHAT_PARAM_DESCRIPTOR_COUNT   SF_OTHER_ROWS
#define HIHAT_MENU_PAGE_COUNT          1u
#define TETRAKT_INSTRUMENT_TYPE_FLAGS  1u
#define TETRAKT_PARAM_DESCRIPTOR_COUNT SF_OTHER_ROWS
#define TETRAKT_MENU_PAGE_COUNT        1u
#define TETRAKT_PARAM_LAYER_ON_INDEX   0u
#define KATRAN_INSTRUMENT_TYPE_FLAGS   1u
#define KATRAN_PARAM_DESCRIPTOR_COUNT  SF_OTHER_ROWS
#define KATRAN_MENU_PAGE_COUNT         1u

/* The two families' shared tables: the real row counts (extracted), keys
 * filled in main(): own rows "c00".. / "a00".., then the four fx_* rows. */
static ParamDescriptor colloid_param_descriptors[COLLOID_ADV_PARAM_DESCRIPTOR_COUNT];
static ParamDescriptor alkaline_param_descriptors[ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT];
static const char colloid_instrument_display_label[] = "Colloid";
static const char colloid_adv_instrument_display_label[] = "ColAdv";
static const char alkaline_instrument_display_label[] = "Alkaline";
static const char alkaline_adv_instrument_display_label[] = "AlkAdv";
static const instrument_menu_page_t colloid_menu_pages[1];
static const instrument_menu_page_t colloid_adv_menu_pages[1];
static const instrument_menu_page_t alkaline_menu_pages[1];
static const instrument_menu_page_t alkaline_adv_menu_pages[1];
#define COLLOID_INSTRUMENT_TYPE_FLAGS      1u
#define COLLOID_ADV_INSTRUMENT_TYPE_FLAGS  2u
#define COLLOID_MENU_PAGE_COUNT            1u
#define ALKALINE_INSTRUMENT_TYPE_FLAGS     1u
#define ALKALINE_ADV_INSTRUMENT_TYPE_FLAGS 2u
#define ALKALINE_MENU_PAGE_COUNT           1u

/* AutoSave: one Scene's Kit; filesystem: the shared name cache. */
#include "sf_ash.h"
typedef struct { struct { kit_instrument_slot_t instruments[6]; } kit; } scene_t;
static scene_t host_scenes[AUTOSAVE_SCENE_COUNT];
static scene_t *scene_get(uint8_t index)
{
    return (index < AUTOSAVE_SCENE_COUNT) ? &host_scenes[index] : NULL;
}
enum { FS_NAME_CACHE_NONE = 0, FS_NAME_CACHE_INSTRUMENT = 1 };
enum { FS_STATUS_IDLE = 0, FS_STATUS_BUSY = 1 };
#define FS_LIBRARY_NAME_CACHE_MAX 1000u
static uint8_t fs_list_cache_kind;
static instrument_type_t fs_list_cache_type = INSTRUMENT_TYPE_UNKNOWN;
static uint16_t fs_list_cache_count;
static char fs_list_cache_name[FS_LIBRARY_NAME_CACHE_MAX][9];
static uint8_t status;
static int8_t fat_compareDisplayName(const char *a, const char *b,
                                     bool case_sensitive)
{
    int r = case_sensitive ? strcmp(a, b) : strcasecmp(a, b);
    return (int8_t)((r > 0) - (r < 0));
}

/* --- the firmware text under test (extracted) ------------------------- */
#include "sf_sth.h"
#include "sf_colc.c"
#include "sf_alkc.c"
#include "sf_im.c"
#include "sf_st.c"
#include "sf_as.c"
#include "sf_fs.c"

static unsigned failures;
#define CHECK(law, cond) do { if (!(cond)) { \
    printf("FAIL %s: %s (line %d)\n", law, #cond, __LINE__); failures++; } } while (0)

static char col_keys[COLLOID_PARAM_DESCRIPTOR_COUNT][8];
static char alk_keys[ALKALINE_PARAM_DESCRIPTOR_COUNT][8];
static char other_keys[SF_OTHER_ROWS][4];

/* Own rows: morphable, except row 0 (a selector-like single-endpoint row);
 * then fx_type (not morphable) and fx_rate / fx_depth / fx_mix (morphable),
 * the flags of the @advanced-rows macros. */
static void fill_table(ParamDescriptor *t, uint8_t own, uint8_t rows,
                       char (*keys)[8], char prefix)
{
    static const char *const fx[4] = { "fx_type", "fx_rate", "fx_depth", "fx_mix" };
    uint8_t i;

    for (i = 0u; i < own; i++) {
        snprintf(keys[i], 8, "%c%02u", prefix, (unsigned)i);
        t[i].file_key = keys[i];
        t[i].flags = (i == 0u) ? 0u : INSTRUMENT_PARAM_FLAG_MORPHABLE;
    }
    for (i = own; i < rows; i++) {
        t[i].file_key = fx[i - own];
        t[i].flags = (i == own) ? 0u : INSTRUMENT_PARAM_FLAG_MORPHABLE;
    }
}

static void setup(void)
{
    ParamDescriptor *others[] = { drum_param_descriptors, snare_param_descriptors,
                                  cymbal_param_descriptors, hihat_param_descriptors,
                                  tetrakt_param_descriptors, katran_param_descriptors };
    uint8_t t, i;

    fill_table(colloid_param_descriptors, COLLOID_PARAM_DESCRIPTOR_COUNT,
               COLLOID_ADV_PARAM_DESCRIPTOR_COUNT, col_keys, 'c');
    fill_table(alkaline_param_descriptors, ALKALINE_PARAM_DESCRIPTOR_COUNT,
               ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT, alk_keys, 'a');
    for (i = 0u; i < SF_OTHER_ROWS; i++)
        snprintf(other_keys[i], sizeof(other_keys[i]), "k%u", (unsigned)i);
    for (t = 0u; t < 6u; t++)
        for (i = 0u; i < SF_OTHER_ROWS; i++) {
            others[t][i].file_key = other_keys[i];
            others[t][i].flags = INSTRUMENT_PARAM_FLAG_MORPHABLE;
        }
}

/* Parse a NUL-separated list of lines into a freshly reset slot. */
static storage_status_t load(kit_instrument_slot_t *slot, instrument_type_t type,
                             const char *const *lines, unsigned n)
{
    storage_instrument_state_t st;
    unsigned i;

    instrumentManager_resetSlot(slot, type);
    storage_instrumentStateInit(&st, type, 1u);
    for (i = 0u; i < n; i++) {
        storage_status_t r = storage_instrumentParseLine(&st, lines[i], slot);
        if (r != STORAGE_STATUS_OK)
            return r;
    }
    return storage_instrumentFinalize(&st);
}

/* Write a slot through the firmware writer into one text buffer. */
static void save(const kit_instrument_slot_t *slot, instrument_type_t type,
                 storage_instrument_save_mode_t mode, uint8_t amount,
                 char *out, size_t cap)
{
    storage_instrument_write_view_t view = { slot, type, 1u, amount, mode };
    char line[96];
    uint16_t idx;

    out[0] = '\0';
    for (idx = 0u; storage_formatInstrumentLineView(line, sizeof(line), &view, idx); idx++)
        strncat(out, line, cap - strlen(out) - 1u);
}

/* Split a writer buffer into lines (newlines removed) for the parser. */
static unsigned split(char *text, const char **lines, unsigned cap)
{
    unsigned n = 0u;
    char *p = text;

    while (*p && n < cap) {
        char *nl = strchr(p, '\n');
        lines[n++] = p;
        if (!nl)
            break;
        *nl = '\0';
        p = nl + 1;
    }
    return n;
}

/* Value of key=... inside one section of a writer buffer, or -1. */
static int value_in(const char *text, const char *section, const char *key)
{
    const char *s = strstr(text, section);
    char pat[40];
    const char *k;

    if (!s)
        return -1;
    snprintf(pat, sizeof(pat), "\n%s=", key);
    k = strstr(s, pat);
    if (!k)
        return -1;
    if (strcmp(section, "[params]") == 0) {
        const char *m = strstr(s, "[morph]");
        if (m && k > m)
            return -1;
    }
    return atoi(k + strlen(pat));
}

static unsigned count_lines(const char *from, const char *to)
{
    unsigned n = 0u;

    for (; from < to && *from; from++)
        n += (*from == '=');
    return n;
}

int main(void)
{
    static kit_instrument_slot_t slot, again;
    static char text[8192], text2[8192], scratch[8192];
    const char *lines[160];
    char adv[160][24];
    unsigned n, i;
    const instrument_type_t col = INSTRUMENT_TYPE_COL, clx = INSTRUMENT_TYPE_CLX;
    const instrument_type_t alk = INSTRUMENT_TYPE_ALK, alx = INSTRUMENT_TYPE_ALX;
    const uint8_t C0 = COLLOID_PARAM_DESCRIPTOR_COUNT;   /* 59: fx_type */
    const uint8_t A0 = ALKALINE_PARAM_DESCRIPTOR_COUNT;  /* 31: fx_type */

    setup();

    /* SF-FAM */
    CHECK("SF-FAM", instrumentManager_typeFileFamily(clx) == col);
    CHECK("SF-FAM", instrumentManager_typeFileFamily(alx) == alk);
    for (i = 0u; i < INSTRUMENT_TYPE_UNKNOWN; i++)
        if (i != clx && i != alx)
            CHECK("SF-FAM", instrumentManager_typeFileFamily((instrument_type_t)i) == i);
    CHECK("SF-FAM", instrumentManager_typeFileFamily(INSTRUMENT_TYPE_UNKNOWN) ==
                    INSTRUMENT_TYPE_UNKNOWN);
    CHECK("SF-FAM", instrumentManager_storageRowCount(col) == 63u);
    CHECK("SF-FAM", instrumentManager_storageRowCount(clx) == 63u);
    CHECK("SF-FAM", instrumentManager_storageRowCount(alk) == 35u);
    CHECK("SF-FAM", instrumentManager_storageRowCount(alx) == 35u);
    CHECK("SF-FAM", instrumentManager_storageRowCount(INSTRUMENT_TYPE_DRM) == SF_OTHER_ROWS);
    CHECK("SF-FAM", instrumentManager_storageRowCount(INSTRUMENT_TYPE_UNKNOWN) == 0u);
    for (i = 0u; i < INSTRUMENT_TYPE_UNKNOWN; i++) {
        const instrument_registry_entry_t *m = instrumentManager_registryEntry((instrument_type_t)i);
        const instrument_registry_entry_t *r = instrumentManager_registryEntry(
            instrumentManager_typeFileFamily((instrument_type_t)i));
        CHECK("SF-FAM", m && r && m->descriptors == r->descriptors);
        CHECK("SF-FAM", m && r && strcmp(m->extension, r->extension) == 0);
        CHECK("SF-FAM", m && r && strcmp(m->storage_directory, r->storage_directory) == 0);
        CHECK("SF-FAM", m && r && r->descriptor_count <= m->descriptor_count);
        CHECK("SF-FAM", instrumentManager_typeFileFamily((instrument_type_t)i) <= i);
    }
    CHECK("SF-FAM", strcmp(instrumentManager_storageDirectory(clx), "Colloid") == 0);
    CHECK("SF-FAM", strcmp(instrumentManager_storageDirectory(alx), "Alkaline") == 0);

    /* SF-NAME */
    CHECK("SF-NAME", strcmp(storage_instrumentTypeExtension(clx), "col") == 0);
    CHECK("SF-NAME", strcmp(storage_instrumentTypeExtension(alx), "alk") == 0);
    CHECK("SF-NAME", strcmp(storage_instrumentTypeExtension(INSTRUMENT_TYPE_DRM), "drm") == 0);
    storage_makeSavedInstrumentDisplayFilename(scratch, 32u, "Pad", clx, 1u, 1u);
    CHECK("SF-NAME", strlen(scratch) > 4u &&
                     strcmp(scratch + strlen(scratch) - 4u, ".col") == 0);
    CHECK("SF-NAME", instrumentManager_filenameMatchesType("name1.col", clx) == 1u);
    CHECK("SF-NAME", instrumentManager_filenameMatchesType("name1.clx", clx) == 0u);
    CHECK("SF-NAME", instrumentManager_filenameMatchesType("x.alk", alx) == 1u);

    /* SF-SEED */
    {
        const instrument_type_t fams[4] = { col, clx, alk, alx };
        for (i = 0u; i < 4u; i++) {
            const uint8_t b = (fams[i] == col || fams[i] == clx) ? C0 : A0;
            instrumentManager_resetSlot(&slot, fams[i]);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b] == 0u);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b + 1u] == 40u);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b + 2u] == 0u);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b + 3u] == 64u);
            CHECK("SF-SEED", slot.parameter_images.morph_instrument_parameters[b + 1u] == 40u);
            CHECK("SF-SEED", slot.parameter_images.morph_instrument_parameters[b + 3u] == 64u);
            CHECK("SF-SEED", slot.parameter_images.morph_interpolation[b + 3u] == 64u);
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[b + 4u] == 0u);
        }
        instrumentManager_resetSlot(&slot, INSTRUMENT_TYPE_DRM);
        for (i = 0u; i < INSTRUMENT_PARAM_COUNT; i++)
            CHECK("SF-SEED", slot.parameter_images.instrument_parameters[i] == 0u);
    }

    /* SF-HOLD-LOAD: an Advanced file (effect 1/77/2/99, Morph rate 50) into
     * a Basic Colloid. */
    n = 0u;
    lines[n++] = "format=helicase.instrument";
    lines[n++] = "version=1";
    lines[n++] = "type=col";
    lines[n++] = "[params]";
    for (i = 0u; i < C0; i++) {
        snprintf(adv[i], sizeof(adv[i]), "%s=%u", col_keys[i], (unsigned)(i + 1u));
        lines[n++] = adv[i];
    }
    lines[n++] = "fx_type=1";
    lines[n++] = "fx_rate=77";
    lines[n++] = "fx_depth=2";
    lines[n++] = "fx_mix=99";
    lines[n++] = "[morph]";
    lines[n++] = "c05=100";
    lines[n++] = "fx_rate=50";
    lines[n++] = "fx_mix=90";
    CHECK("SF-HOLD-LOAD", load(&slot, col, lines, n) == STORAGE_STATUS_OK);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[C0] == 1u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[C0 + 1u] == 77u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[C0 + 2u] == 2u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[C0 + 3u] == 99u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.morph_instrument_parameters[C0 + 1u] == 50u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.morph_instrument_parameters[C0 + 3u] == 90u);
    CHECK("SF-HOLD-LOAD", slot.parameter_images.instrument_parameters[5] == 6u);
    CHECK("SF-HOLD-LOAD", load(&again, clx, lines, n) == STORAGE_STATUS_OK);
    CHECK("SF-HOLD-LOAD", memcmp(&again.parameter_images, &slot.parameter_images,
                                 sizeof(slot.parameter_images)) == 0);
    /* no [morph] section: the fallback copies the held morphable rows too */
    CHECK("SF-HOLD-LOAD", load(&again, col, lines, n - 4u) == STORAGE_STATUS_OK);
    storage_instrumentCopyMainToMorphFallback(col, 1u, &again);
    CHECK("SF-HOLD-LOAD", again.parameter_images.morph_instrument_parameters[C0 + 1u] == 77u);
    CHECK("SF-HOLD-LOAD", again.parameter_images.morph_instrument_parameters[C0 + 3u] == 99u);

    /* SF-HDR */
    save(&slot, clx, STORAGE_INSTRUMENT_SAVE_NORMAL, 0u, text, sizeof(text));
    CHECK("SF-HDR", strstr(text, "\ntype=col\n") != NULL);
    {
        const char *hdr[3] = { "format=helicase.instrument", "version=1", "type=clx" };
        CHECK("SF-HDR", load(&again, clx, hdr, 3u) == STORAGE_STATUS_BAD_TYPE);
        CHECK("SF-HDR", load(&again, col, hdr, 3u) == STORAGE_STATUS_BAD_TYPE);
        hdr[2] = "type=alk";
        CHECK("SF-HDR", load(&again, col, hdr, 3u) == STORAGE_STATUS_BAD_TYPE);
        CHECK("SF-HDR", load(&again, alx, hdr, 3u) != STORAGE_STATUS_BAD_TYPE);
    }

    /* SF-HOLD-SAVE */
    save(&slot, col, STORAGE_INSTRUMENT_SAVE_NORMAL, 0u, text, sizeof(text));
    CHECK("SF-HOLD-SAVE", strstr(text, "\ntype=col\n") != NULL);
    CHECK("SF-HOLD-SAVE", count_lines(strstr(text, "[params]"), strstr(text, "[morph]")) == 63u);
    CHECK("SF-HOLD-SAVE", value_in(text, "[params]", "fx_type") == 1);
    CHECK("SF-HOLD-SAVE", value_in(text, "[params]", "fx_rate") == 77);
    CHECK("SF-HOLD-SAVE", value_in(text, "[params]", "fx_depth") == 2);
    CHECK("SF-HOLD-SAVE", value_in(text, "[params]", "fx_mix") == 99);
    CHECK("SF-HOLD-SAVE", value_in(text, "[morph]", "fx_rate") == 50);
    CHECK("SF-HOLD-SAVE", value_in(text, "[morph]", "fx_type") == -1);
    /* Morph Save at half: own morphable rows interpolate, held rows don't */
    save(&slot, col, STORAGE_INSTRUMENT_SAVE_MORPH, 128u, text2, sizeof(text2));
    CHECK("SF-HOLD-SAVE", value_in(text2, "[params]", "c05") != 6);
    CHECK("SF-HOLD-SAVE", value_in(text2, "[params]", "fx_rate") == 77);
    CHECK("SF-HOLD-SAVE", value_in(text2, "[morph]", "fx_rate") == 50);
    CHECK("SF-HOLD-SAVE", value_in(text2, "[params]", "fx_mix") == 99);
    CHECK("SF-HOLD-SAVE", value_in(text2, "[morph]", "fx_mix") == 90);
    /* round trip: load the written file, write it again, byte for byte */
    memcpy(scratch, text, sizeof(scratch));
    n = split(scratch, lines, 160u);
    CHECK("SF-HOLD-SAVE", load(&again, col, lines, n) == STORAGE_STATUS_OK);
    save(&again, col, STORAGE_INSTRUMENT_SAVE_NORMAL, 0u, text2, sizeof(text2));
    CHECK("SF-HOLD-SAVE", strcmp(text, text2) == 0);

    /* SF-HOLD-USE */
    CHECK("SF-HOLD-USE", instrumentManager_descriptor(col, C0) == NULL);
    CHECK("SF-HOLD-USE", instrumentManager_descriptor(clx, C0) != NULL);
    CHECK("SF-HOLD-USE", instrumentManager_descriptorIndexByKey(col, "fx_type", NULL) == NULL);
    CHECK("SF-HOLD-USE", instrumentManager_descriptorIndexByKey(alk, "fx_mix", NULL) == NULL);
    CHECK("SF-HOLD-USE", instrumentManager_descriptorInEntry(
              instrumentManager_registryEntry(col), &colloid_param_descriptors[C0]) == 0u);
    CHECK("SF-HOLD-USE", instrumentManager_descriptorInEntry(
              instrumentManager_registryEntry(clx), &colloid_param_descriptors[C0]) != 0u);

    /* SF-HOLD-AS */
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(col, C0, 0u) == 1u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(col, C0, 1u) == 0u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(col, C0 + 1u, 1u) == 1u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(col, C0 + 4u, 0u) == 0u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(alk, A0 + 3u, 0u) == 1u);
    CHECK("SF-HOLD-AS", autosave_instrumentCellStored(INSTRUMENT_TYPE_DRM, SF_OTHER_ROWS, 0u) == 0u);
    {
        uint8_t record[192];
        kit_instrument_slot_t *dst = &host_scenes[2].kit.instruments[3];

        memset(record, 0, sizeof(record));
        memcpy(record + AUTOSAVE_INSTRUMENT_TYPE_OFFSET, "col", 3u);
        for (i = 0u; i < 63u; i++) {
            record[AUTOSAVE_INSTRUMENT_NORMAL_OFFSET + i] = (uint8_t)(i + 1u);
            record[AUTOSAVE_INSTRUMENT_MORPH_OFFSET + i] = (uint8_t)(200u - i);
        }
        memset(dst, 0, sizeof(*dst));
        CHECK("SF-HOLD-AS", autosave_applyInstrumentPayload(2u, 3u, record) == 1u);
        CHECK("SF-HOLD-AS", dst->type == col);
        CHECK("SF-HOLD-AS", dst->parameter_images.instrument_parameters[C0] == C0 + 1u);
        CHECK("SF-HOLD-AS", dst->parameter_images.instrument_parameters[C0 + 3u] == C0 + 4u);
        CHECK("SF-HOLD-AS", dst->parameter_images.morph_instrument_parameters[C0 + 1u] ==
                            (uint8_t)(200u - (C0 + 1u)));
        CHECK("SF-HOLD-AS", dst->parameter_images.morph_instrument_parameters[C0] == 0u);
        CHECK("SF-HOLD-AS", dst->parameter_images.instrument_parameters[C0 + 4u] == 0u);
    }

    /* SF-KIT */
    {
        storage_kitset_t kit;

        memset(&kit, 0, sizeof(kit));
        kit.seen_format = 1u;
        kit.seen_version = 1u;
        kit.seen_type_mask = (uint8_t)((1u << STORAGE_KIT_SLOT_COUNT) - 1u);
        kit.seen_file_mask = kit.seen_type_mask;
        for (i = 0u; i < STORAGE_KIT_SLOT_COUNT; i++) {
            kit.instrument_type[i] = clx;
            snprintf(kit.instrument_file[i], STORAGE_KIT_MEMBER_FILENAME_MAX,
                     "name%u.col", (unsigned)(i + 1u));
        }
        CHECK("SF-KIT", storage_kitsetFinalize(&kit) == STORAGE_STATUS_OK);
        strcpy(kit.instrument_file[0], "name1.clx");
        CHECK("SF-KIT", storage_kitsetFinalize(&kit) == STORAGE_STATUS_BAD_TYPE);
    }

    /* SF-CACHE */
    CHECK("SF-CACHE", filesystem_instrumentTypeFromFilename("PAD.COL") == col);
    CHECK("SF-CACHE", filesystem_instrumentTypeFromFilename("pad.alk") == alk);
    CHECK("SF-CACHE", filesystem_instrumentTypeFromFilename("pad.clx") == INSTRUMENT_TYPE_UNKNOWN);
    fs_list_cache_kind = FS_NAME_CACHE_INSTRUMENT;
    fs_list_cache_type = col;
    fs_list_cache_count = 2u;
    strcpy(fs_list_cache_name[0], "Pad     ");
    strcpy(fs_list_cache_name[1], "Strings ");
    status = FS_STATUS_IDLE;
    CHECK("SF-CACHE", filesystem_cachedInstrumentCount(clx) == 2u);
    CHECK("SF-CACHE", filesystem_cachedInstrumentCount(col) == 2u);
    CHECK("SF-CACHE", filesystem_cachedInstrumentCount(alx) == 0u);
    CHECK("SF-CACHE", filesystem_instrumentCacheStemMatches(clx, 0u, "pad     ") == 1u);
    CHECK("SF-CACHE", filesystem_instrumentNameCacheLoaded(clx) == 1u);
    CHECK("SF-CACHE", filesystem_instrumentNameCacheLoaded(alk) == 0u);

    if (failures != 0u) {
        printf("storage_family: %u failure(s)\n", failures);
        return 1;
    }
    printf("storage_family: SF-FAM .. SF-CACHE pass\n");
    return 0;
}
```

---

## 8. Card images (C11)

Run from the repository root after GC-1..GC-4 and GA-1..GA-4:

```
python3 tools/colloid/make_init_col.py
python3 tools/alkaline/make_init_alk.py
git rm -r SD_CARD/Instrument/ColAdv SD_CARD/Instrument/AlkAdv \
          SD_CARD_WT/Instrument/ColAdv SD_CARD_WT/Instrument/AlkAdv
cp SD_CARD/Instrument/Colloid/init.col SD_CARD_WT/Instrument/Colloid/init.col
cp SD_CARD/Instrument/Alkaline/init.alk SD_CARD_WT/Instrument/Alkaline/init.alk
```

Result (checked in the scratch run):
- `SD_CARD/Instrument/Colloid/init.col`: 63 `[params]` rows under `type=col`, ending
  `fx_type=1 fx_rate=40 fx_depth=0 fx_mix=64`, and `[morph]` ending `fx_rate=40
  fx_depth=0 fx_mix=64`. Apart from the header line, it is byte-identical to the removed
  `init.clx` (D3).
- `SD_CARD/Instrument/Alkaline/init.alk`: 35 rows under `type=alk`; apart from the
  header, byte-identical to the removed `init.alx`.
- `make -C tools/dsp_test special_tags` passes (the generators' `--check` now covers one
  file each).

---

## 9. What stays unchanged (review list)

- **The Menu** (`menu.c`): the Load / Save entries Colloid, ColAdv, Alkaline, AlkAdv and
  their labels (`ColloidParameters.c:47`, `AlkalineParameters.c:38`). It passes the slot
  type to the filesystem, which maps it (A4).
- **HCNAMES, `kitset.kcg` `type=`, AutoSave's type token, MIDI Learn:** the slot token,
  through `storage_instrumentTypeToText()` (unchanged).
- **Every use path bounded by `descriptor_count`** (plan §2.7): the descriptor lookups,
  the Menu pages, automation, LFO / velocity targets, `instrumentManager_writeRuntimeInternal()`
  (guarded by `instrumentManager_descriptorInEntry()`), `instrumentManager_writeFxType()`
  (type-gated), the Scene apply loops, and the three Preset copy loops (PM-3..PM-5, comment
  only).
- **The load commit:** whole-struct copies (`presetManager.c:2732`, `filesystem.c:33176`,
  slot copy `presetManager.c:4005`).
- **`pm_instrument_snapshot`** (129 B), the AutoSave record (72 B per endpoint) and the
  file format version: unchanged in size and layout.
- **The Advanced cap**, the engine map and the DSP.
- **`check_special_tags.py`:** its `CLX` / `ALX` table mapping stays.
- **Every type outside the two families:** their two row counts are equal, so every
  widened bound is unchanged for them (SF-FAM, SF-SEED's Drum check).

---

## 10. Plan items as implemented

| Plan | Where |
|---|---|
| C1 family table | IM-2, IMH-2 |
| C2 storage rows, registry rows, invariants | IM-1, IM-2, IMH-2 (A1) |
| C3 extension and header | ST-1, ST-2, ST-6 |
| C4 load and save | IM-3, IMH-1, ST-2, ST-3, ST-4, ST-5, ST-7 |
| C5 seed | IM-4, IM-5, COLH-1, COLC-2, ALKH-1, ALKC-2 (and COLC-1, ALKC-1 comments) |
| C6 AutoSave | AS-1..AS-9 (A2) |
| C7 snapshot, Morph fallback | PM-1, PM-2, ST-8 |
| C8 comments | PM-3, PM-4, PM-5 |
| C9 per-folder cache | FS-1, FS-2, FS-3, FS-4, FS-10, FS-11 (A4) |
| C10 loops | FS-5, FS-6, FS-7, FS-8, FS-9, FS-10 |
| C11 generators and card images | GC-1..GC-4, GA-1..GA-4, §8 (A6) |
| C12 Makefile | MK-1..MK-3 |
| C13 host laws | §7 (A5, A8) |

---

## 11. Measurements and checks (scratch run, 2026-12-01)

Toolchain `arm-none-eabi-gcc` 14.2.rel1; `make -j all`. Flash is `link_budget.py`'s
figure.

| Build | Flash (B) | Delta | Headroom | Notes |
|---|---|---|---|---|
| `137c4d0e` DEV | 733,356 | — | 20,308 | baseline (S107 P1 implemented) |
| S107 P2 DEV | **734,204** | +848 | 19,460 | plan estimate "under 1 KB"; ITCM 15,424 B (unchanged) |
| `137c4d0e` release | 715,772 | — | 37,892 | `DEV_MODE_LOGGING 0` |
| S107 P2 release | 716,592 | +820 | 37,072 | builds clean |

- **Warnings:** the warning set equals the baseline's in both builds.
- **`.bss`:** no new variable. The link shows `.bss` 428,028 B against 428,032 B (−4 B, padding).
- **`make -C tools/dsp_test storage_family`:** `SF-FAM .. SF-CACHE pass`, no compiler
  warning. Each break build fails only its target law:
  - `break_hold`: SF-HOLD-LOAD (9) and SF-HOLD-SAVE (9);
  - `break_as`: SF-HOLD-AS (6);
  - `break_ext`: SF-NAME (3).
- **`make -C tools/dsp_test special_tags`:** passes: `special tags OK (489 rows, 0 mismatches)`, `init.alk matches the table (35 rows)`, `init.col matches the table (63 rows)`, Tetrakt and Katran unchanged.
- **`make -k -C tools/dsp_test all`:** no failure beyond the two known ones, `voice_control` (14 FAIL lines) and `alkaline` AL-OD0 (golden file missing); `host_metadata` and `storage_family` pass inside `all`.
- **Not checkable here (device, plan §9):**
  - ColAdv → Colloid → ColAdv;
  - the same through AutoSave and an Instrument-Load undo;
  - Morph Save from a Basic slot;
  - both browsers over one folder;
  - a Kit with a ColAdv slot (`name<n>.col`);
  - boot without `ColAdv/` / `AlkAdv/`.

Record the implementation's own figures per step beside these.

---

## 12. Card preparation and device test

As plan §7 (card preparation, steps 1–5; step 5 per Q7) and plan §9 (device checks). With
Q6 accepted, plan §9's "pre-merge Basic file into ColAdv" check expects the effect, once
switched on, to be audible (`fx_mix` 64).

---

## 13. Statements this makes out of date (for the user)

As plan §10, plus:
- `INSTRUMENTS_DSP_REFERENCE.md` §9.2 (add-a-type): a family member needs a row in
  `instrument_file_family_of[]`, a seed table beside `@advanced-rows`, and a case in
  `instrumentManager_seedFamilyRows()`.
- `FILESYSTEM_SPEC.md`: the Instrument name cache is tagged with the file family (FS-1);
  the boot index, scan and repair passes visit family roots only.
- `STORAGE_SRAM_MANIFEST.md` / AutoSave notes: the record carries a Basic Colloid /
  Alkaline's effect cells (the stored-cell rule, AS-1).
- Plan Q6 / Q7: accepted (user, 2026-12-01); the plan file still shows them as open.

---

## 14. Implementation log (this session)

Working notes, appended as each step lands. Figures are this tree's own.

### Step 1 — §3 InstrumentManager + Colloid / Alkaline parameters (C1, C2, C4, C5)

Applied by anchor: IM-1, IM-2, IM-3, IM-4, IM-5, IMH-1, IMH-2, COLH-1, COLC-1,
COLC-2, ALKH-1, ALKC-1, ALKC-2. Every anchor matched exactly once.

- `InstrumentManager.c`: `clx`/`alx` rows now `.col`/`Colloid` and `.alk`/`Alkaline`;
  `instrument_file_family_of[]` + two `_Static_assert`s;
  `instrumentManager_typeFileFamily()`, `instrumentManager_storageRowCount()`;
  `instrumentManager_storageDescriptorIndexByKey()`;
  `instrumentManager_seedFamilyRows()` called at the end of
  `instrumentManager_resetSlot()`.
- `InstrumentManager.h`: the three new declarations with their comment blocks.
- `ColloidParameters.c/.h`, `AlkalineParameters.c/.h`: `*_FX_ROW_COUNT`,
  `*_fx_seed[]`, the seed `_Static_assert`s, and the `@advanced-rows` comments.

Gate: `make all` — built with no error and no new warning. Flash `733,396 B`
(baseline `137c4d0e` `733,356 B`, so +40 B so far), ITCM `15,424 B` unchanged,
.bss `428,032 B`, headroom `20,268 B`.

### Step 2 — §4 storageTypes, AutoSave, presetManager (C3, C4, C6, C7, C8)

Applied by anchor: ST-1..ST-8, AS-1..AS-9, PM-1..PM-5. Every anchor matched
exactly once.

- `storageTypes.c`: the extension is the family token; the writer header is the
  family token and both walks run to `storageRowCount()`; a held row is written
  as stored on a Morph Save; the header check accepts only the expected family's
  root; the parser uses the storage-scope lookup; the Morph fallback covers the
  storage rows.
- `Autosave.c`: `autosave_instrumentCellStored()` (one rule for getter Normal /
  Morph, apply, marker base); the two whole-instrument loops run to the storage
  rows.
- `presetManager.c`: both snapshot restores run to the storage rows; three
  comment-only edits (PM-3..PM-5) explain why the user copies stay at
  `descriptor_count`.

Gate: `make all` — no error, no new warning. Flash `733,868 B` (+472 B vs the
baseline so far), ITCM `15,424 B` unchanged, headroom `19,796 B`.

### Step 3 — §5 filesystem.c (C9, C10)

Applied by anchor: FS-1..FS-11. Every anchor matched exactly once.

- `fs_list_cache_type` documented as a file family (FS-1); the count, stem and
  loaded compares map the asked type (FS-2, FS-4, FS-11); the classifier
  returns the family root (FS-3); the post-save index refresh and
  `filesystem_requestLoadInstrumentIndex()` store the root (FS-7, FS-10); the
  boot-index, Instrument-scan and repair loops skip non-root rows (FS-5, FS-6,
  FS-8, FS-9).

Gate: `make all && make img` — no error, no new warning (the DEV build's
`-Wunused-function` set is the baseline's). Flash `734,204 B` — exactly the
plan's scratch figure — ITCM `15,424 B` unchanged, headroom `19,460 B`;
`build/LXRV2_lxr02.img` written (`734,204 b`).

### Step 4 — §6 Makefile and §7 the new host law file (C12, C13)

Applied: MK-1..MK-3 (`storage_family` in `.PHONY`, in `all`, and its target after
`host_metadata`); added `tools/dsp_test/modules/storage_family.c` exactly as §7.

Gate: `make -C tools/dsp_test storage_family` —
`storage_family: SF-FAM .. SF-CACHE pass`, no compiler warning; the three break
builds caught their target laws:
`storage_family_break_hold: caught (SF-HOLD-LOAD fails as expected)`,
`storage_family_break_as: caught (SF-HOLD-AS fails as expected)`,
`storage_family_break_ext: caught (SF-NAME fails as expected)`.

### Step 5 — §6 generators and §8 card images (C11)

Applied: GC-1..GC-4, GA-1..GA-4. Regenerated `init.col` / `init.alk`; removed
`SD_CARD/Instrument/ColAdv/`, `AlkAdv/` and the `SD_CARD_WT/` copies (the tree's
`.git` is read-only to the sandbox, so the files were deleted from the working
tree rather than through `git rm`; git shows them as deletions and they stay
recoverable from `HEAD`); copied the new `init.col` / `init.alk` into
`SD_CARD_WT/Instrument/Colloid/` and `Alkaline/`.

- `init.col`: 63 `[params]` rows under `type=col`, ending
  `fx_type=1 fx_rate=40 fx_depth=0 fx_mix=64`; byte-identical to the removed
  `init.clx` apart from the header, as the plan predicted.
- `init.alk`: 35 rows under `type=alk`; identical to the removed `init.alx`
  apart from the header.

Gate: `make -C tools/dsp_test special_tags` — `special tags OK (489 rows, 0
mismatches)`, `init.alk matches the table (35 rows)`, `init.col matches the
table (63 rows)`, Tetrakt and Katran unchanged.

### Step 6 — whole suite, release build, measurements

- `make -k -C tools/dsp_test all`: the only failures are the two known ones —
  `voice_control` (14 FAIL lines) and `alkaline` `AL-OD0` (golden file missing).
  `storage_family` passes inside `all`, breaks caught.
- Release build (`DEV_MODE_LOGGING 0`, restored to `1` after): flash
  `716,592 B`, headroom `37,072 B`, ITCM `15,424 B` — exactly the plan's
  scratch figures. Rebuilt DEV afterwards: `734,204 B`, headroom `19,460 B`,
  ITCM `15,424 B`, DTCM statics `4,396 B`, FXBUF `126,656 B`.
- `elf_s099_check`: `16 baseline loops, 16 exact, 0 renamed, 0 missing`.
  `colloid_cpu_check`: `plain10-par 373.5`, `clx-pwm6-par 447.7`, etc. —
  unchanged. `katran_cpu_check`: `379.9` — unchanged. No DSP source touched.

### Final state of this tree

- All edits C1–C13 are in. Source changes: `InstrumentManager.c/.h`,
  `ColloidParameters.c/.h`, `AlkalineParameters.c/.h`, `storageTypes.c`,
  `Autosave.c`, `presetManager.c`, `filesystem.c`, the two generators,
  `tools/dsp_test/Makefile` and the new `storage_family.c`. No `.h` change is
  without its comment block; every `.c` change carries one adjacent.
- DEV flash `734,204 B` (+848 B against `137c4d0e`, matching the schedule's
  scratch delta); release `716,592 B`. `.bss` unchanged by design (0 B RAM).
- `build/LXRV2_lxr02.img` regenerated (`734,204 b`). Running the host suite
  also refreshed the tracked extraction copies under `tools/dsp_test/build/`
  (`break_replaced/...presetManager.c`, `...filesystem.c`); the new `sf_*`
  extraction outputs and test binaries are untracked, as other targets'
  outputs are before a commit. This session did not stage or commit anything.
- `config.h` was returned to `DEV_MODE_LOGGING 1` after the release build.
- Not done here (device, plan §7 and §9): the card preparation on the physical
  card and the ColAdv ↔ Colloid / AlkAdv ↔ Alkaline checks, AutoSave across a
  power cycle, the Instrument-Load undo, Morph Save, both browsers over one
  folder, and a Kit with an Advanced slot.

---

## 15. Independent check of the implementation (2026-12-01)

Done by a second session on the toolchain machine, against the working tree on
`33baf61b` with the S107 P2 edits uncommitted. The tree was copied to the scratchpad,
so no build or test output was written into the repository.

**Code against the schedule.** Every changed file was diffed against the scratch tree
that §11's figures came from, which was built from this schedule's own edit list:
- **Identical:**
  - `InstrumentManager.c/.h`, `ColloidParameters.c/.h`, `AlkalineParameters.c/.h`;
  - `storageTypes.c`, `Autosave.c`, `presetManager.c`;
  - both generators, `tools/dsp_test/Makefile` and `storage_family.c`;
  - the four regenerated card files (`SD_CARD/` and `SD_CARD_WT/` `init.col` /
    `init.alk`).
- **`filesystem.c`:** one placement difference, no code difference. FS-3's comment
  block sits inside the `if`, directly above the changed
  `return instrumentManager_typeFileFamily(entry->type);`, instead of above the `if`.
  That reads better next to the line it explains; the code is the same.
- **Card folders:** `ColAdv/` and `AlkAdv/` are gone from both images, including the
  two `SD_CARD_WT` `.hcindex` files the scratch run removed with them.
  `SD_CARD_WT/Instrument/Colloid/` keeps `PsiDoom.col` and its `.hcindex`.
- **`config.h`:** unchanged against `HEAD` (`DEV_MODE_LOGGING 1`).

**Builds (independent rebuild of the copy).**

| Build | Flash (B) | Headroom | ITCM | Warnings |
|---|---|---|---|---|
| DEV | 734,204 (+848 vs `137c4d0e`) | 19,460 | 15,424 | the baseline's set; none new |
| Release (`DEV_MODE_LOGGING 0`) | 716,592 (+820) | 37,072 | 15,424 | none new |

- `.bss` is 428,028 B: no new variable, as designed.
- `make img` on the copy gives a `LXRV2_lxr02.img` byte-identical to
  `build/LXRV2_lxr02.img` in the working tree. The image to be flashed matches this
  source.
- **Size correction to §14:** the image is 734,220 B (the 734,204 B payload plus the
  16-byte header). §14's Step 3 gives the payload figure as the image size.

**Host checks (independent run).**
- `make -C tools/dsp_test special_tags`: passes.
- `make -k -C tools/dsp_test all`: only the two known failures, `voice_control` (14) and
  `alkaline` AL-OD0.
- `storage_family`: `SF-FAM .. SF-CACHE pass`, and the three break builds are caught
  (`_hold`, `_as`, `_ext`).
- `host_metadata`: passes.

**To note before the commit:**
- `tools/dsp_test/build/break_replaced/Core/Hardware/SD/filesystem.c` and `.../Preset/presetManager.c`
  are tracked and were regenerated by the host suite. They are copies, not source edits.
- The new `tools/dsp_test/build/` outputs (`gen/sf_*`, `break_sf_*/`, the
  `storage_family*` binaries) are untracked; `make` regenerates them.
- Committing either is your choice; under the S093 rule nothing in `build/` is needed.

**Assessment.** The implementation is the schedule as verified, with no defect found.
Still open: card preparation (plan §7, step 5 per Q7) and the device checks (plan §9,
with §12 of this file). Two of those checks are covered on the device only (A5):
- the Instrument-Load undo carrying a Basic slot's held effect rows;
- the user copies leaving them unchanged.
