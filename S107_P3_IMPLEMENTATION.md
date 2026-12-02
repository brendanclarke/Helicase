# S107 P3 — Implementation schedule: library folders at boot, "-init-" Instruments, no-card operation

**Date:** 2026-12-01. **Branch:** `dev-ph8-generators`. **Base:** HEAD `6c488981` ("s107 p3 pre
implement"). Its code is identical to `42cf3e9d` (the commit adds only the plan file), so
the plan's line numbers and the ones below agree. **Plan:** `S107_P3_NO_SD_NO_INST_LIBRARY.md`;
"plan §n" and "plan Dn" below refer to it. **Status:** **implemented** (2026-12-01): the
schedule below was applied to the working tree verbatim in the six gated steps; §15 records
the builds, host laws and figures. The device tests (§13) remain for the hardware. The
original gate is the host laws (§8), then the device (§13).

**Decisions in force:** D1–D11 as adopted in the plan (user, 2026-12-01), with the
schedule decisions in §0 (veto any). **RAM:** 2 B SRAM1 `.bss` (`fs_library_ready`, owner
`filesystem.c`), inside the approved 2 B. D10's retry flag borrows a spare bit of an
existing Menu byte (0 B). **Flash:** DEV +1,436 B, release +1,628 B (approved "about
1–2 KB").

**Line numbers** are for the base, before any change. Every edit quotes its anchor (the
current text, exact), and the anchor is authoritative. Within one file, apply the edits
bottom-up or locate each by its anchor. "modify" replaces the quoted lines. "add" inserts
text inside or beside the quoted lines and deletes nothing. Every code block is the text to
paste, comment blocks included. Comment blocks name functions and sessions, never schedule
entry IDs.

**Checked before hand-over (§12):** every edit below was applied by its anchor to a
`git archive` copy of the base in the scratchpad, from the same edit list that generates
this document's code blocks. The repository was not touched. Every anchor matched exactly
once. The copy then:
- built the DEV and release images with no error, and with warning sets equal to the
  base's;
- passed the new host laws (§8), with both break builds caught;
- passed the full host suite, apart from the two known failures (§12);
- passed `special_tags`.

---

## 0. Findings and decisions applied in this schedule (veto any of them)

### 0.1 Findings from the code deep dive

| # | Finding | Evidence | Consequence |
|---|---|---|---|
| F1 | **Route A has a concrete cause in DEV images.** The AutoSave trace flush scheduler (`filesystem_autosaveTraceFlushSchedule_tick()`, `filesystem.c:29003`) and the Pattern trace scheduler (`:6376`) test no mount state. Without a card the first due tick calls `filesystem_start(FS_INTERNAL_OP_AUTOSAVE_TRACE_FLUSH, ...)`; its open queues an AsyncFATFS request that `afatfs_poll()` never advances (`asyncfatfs.c:7212`: no progress unless the card is READY). The facade stays BUSY, the trace op is not covered by the Load/Save watchdog, and every Menu request is refused and deferred on every pass: a locked Load page. | `filesystem.c:29065`, `:6391`; `afatfs_poll()` | One mount test at the head of `filesystem_start()` (FS-2) closes it for every starter. In release images the same happens to the Menu's own first index request, bounded by the 12 s watchdog |
| F2 | **A fresh card cannot enter Kit or Instrument Load today.** Boot writes `/.hcnames` only through a Bank, Scene or Kit action. The Menu's entry read in load mode ends ERROR when the open fails (`filesystem.c:7672`, `filesystem_finish(FS_STATUS_ERROR)` for `!update`), and `menu_residentNameScratchLoaded()` shows the error overlay. Plan test 1 (fresh card, every type shows `-init-`) would fail | `filesystem.c:7653–7673` | FS-6 / FS-7: a load-mode read proves absence with the existing probe and treats an absent register as a blank one (VALID, nothing written) |
| F3 | **A multi-Scene Instrument file load stages `@` on one Scene only.** `filesystem_loadInstrument_tick()` case 13 sets INSTRUMENT_DIRECT on `op_instrument_load_destination_scene` (`filesystem.c:17928`); the other Scenes of the Load mask keep their old source. Over an `-init-` slot that old source is `i`, which a boot without an AutoSave record would rebuild as a reset Instrument | `filesystem.c:17928–17932`, `presetManager.c:2822` | PM-1 stages `@` on every Scene of the committed mask through the new `filesystem_publishInstrumentSource()` |
| F4 | **Plan test 4's "with AutoSave off, HCNAMES `i` restores it" cannot happen.** The HCNAMES-authoritative boot load runs only when AutoSave is on (`main.c:1288`, `filesystem_autosaveEnabled()`); with AutoSave off boot runs the canonical Bank Load. `i` restores a slot when AutoSave is on and the record does not cover it (Case 2) or there is no usable record (HCNAMES-authoritative path) | `main.c:1288` | §13 test 4 is corrected |
| F5 | **The `kit` row ends after a type-changing `-init-`.** `menu_finishInstrumentApplySession()` (Q18, `menu.c:9616`) disposes the snapshot when the applied slot's type differs from the session base type, exactly as after a type-changing file load. Plan test 4's "the `kit` row undoes it" holds for an `-init-` of the slot's own type | `menu.c:9612–9624` | §13 test 4 is corrected |
| F6 | **`fs_last_mount_result` costs a byte once read.** It has no reader today, so LTO removes it (absent from the base link map). Reading it would add a third RAM byte | `arm-none-eabi-nm` on the base ELF | The "card mounted" state is bit 15 of `fs_library_ready` (A3) |
| F7 | **Glo Load / Save are not reachable** from the Load/Save page: the type lists are Kit, KitMrp, Scene, Bank, Pattern and (Load) Samples (`menu_loadSaveLoadTypes[]` / `menu_loadSaveSaveTypes[]`, `menu.c:8085–8102`) | `menu.c:8085` | The refusal helper covers every non-library type generically (Samples, and Glo or the test types if they return) |
| F8 | **Loads already refuse an absent slot.** Kit, KitMrp, Scene, Pattern, Bank Load and the Bank preview test `filesystem_librarySlotExists()` before `filesystem_start()`; the Instrument file load tests `browser_index < count`. An empty published index has no slot and no row, so they need no new check | `filesystem.c:34716`, `:34948`, `:35060`, `:35108`, `:35158`, `:35514`, `:36385` | C3 adds checks only to the saves and index reads (A1) |

### 0.2 Decisions

| # | Plan said | Schedule does | Why |
|---|---|---|---|
| A1 | C3: an availability check "at the head of every library request" | (a) `filesystem_start()` refuses every operation without a mounted card (FS-2). (b) The library saves (FS-19..FS-22, FS-25) and the two index reads (FS-23, FS-24) refuse an unavailable library. (c) Loads are unchanged (F8). Copy/clear is unchanged: its name write is refused and its bounded retry (`CC_NAME_RETRY_TICKS` 1000, `copyClearService.c:37`) gives up | One mount test covers every starter, including the autonomous ones (F1). The per-library tests guard the only requests that would create or read a folder boot could not make |
| A2 | 4.2: "a refused browse publishes an empty list at once" | `filesystem_publishUnavailableLibraryIndex()` / `filesystem_publishUnavailableInstrumentIndex()` tag the shared cache as an empty index of the unavailable library (no card access). The Menu calls them before its existing "index resident" tests (MN-3, MN-8, MN-9), so the existing cache-hit paths show the list | No new Menu browse path: Kit Branch B, the Scene / Bank / Pattern "resident" path, the Instrument cache hit and the Bank preview's "slot absent" path already handle an empty index with no request. Busy facade: the publication waits (an AutoSave drain may be reading the cache, S054) |
| A3 | §6: availability 1 B, card bit inside it; D10 counter 0–1 B | `fs_library_ready` is a `uint16_t` (2 B): bits 0..3 the four numbered libraries, bit 4 `/Instrument`, bits 5..14 one per `instrument_type_t` (family roots set), bit 15 the mounted card. D10 borrows bit `0x10` of `menu_bankUiFlags` (0 B) | Eight Instrument folders need their own bits (a same-name file can block one type only). The card bit avoids reviving `fs_last_mount_result` (F6). Measured: the only new data symbol is `fs_library_ready` (2 B) |
| A4 | D8 / 4.4 / 4.5: "the RAM mirror is made valid with Scene 1's six rows as `-init-` / `i`" without a card | No mirror change. Without a card `filesystem_residentInstrumentName()` returns `-init-` for every Instrument row (FS-26); the Menu fills its seven names from it synchronously (MN-6). With a card and nothing restored, Scene 1's six rows get source `i` (`filesystem_seedInitInstrumentNames()`, MC-2), and a row with source `i` and no name reads and writes `-init-` (FS-13, FS-26) | Without a card every slot holds a reset image (`scene_initAll()`, `-init-` commits, copies of them), so `-init-` is the true name of each, and "VALID" keeps its one meaning: the mirror equals the card (Names in RAM, S090 P1). It also needs no seed and no RAM. Scope of the card seed: the boot ladder's own "no Scene, no Kit" end (`main.c:1364`). A card whose Bank loads with no child Scene and whose Menu-posted fallback then finds nothing keeps today's names |
| A5 | D6: the row's name cell is `-init-` | The `-init-` commit sets the identity row to `-init-` (as a file load sets the stem), so with a card the exit write stores the name. The token decides loading; a nameless `i` row shows `-init-` | A named row keeps its name: after a `kit` undo the original name returns while the source stays `i` (A11) |
| A6 | 4.3: the commit "calls the new `preset_initInstrumentForScenes(mask, slot, type)`" and names the rows | `preset_initInstrumentForScenes()` (PM-2) stages `instrumentManager_resetSlot()`, sets `pm_kit_request_scene_mask` to the mask (so the `kit` undo restores the same Scenes), commits through `preset_startInstrumentApplyImage(..., 1)`, and calls `filesystem_publishInstrumentSource(mask, slot, i)`. The Menu commits it from `menu_instrumentLoadRequestSelection()` (MN-11) through `menu_instrumentLoadCommitInit()` (MN-10), which arms the apply session as the RAM `kit` restore does | Plan §10.3 Q1: there is no filesystem operation, so no Preset completion; the existing `menu_tickInstrumentApply()` drain finishes it (§11) |
| A7 | 4.3: "count is `max(1, files)` when the library has no file" | `menu_instrumentLoadRowCount()` replaces `filesystem_instrumentCount()` in the renderer (MN-14) and the lower-row encoder (MN-17); row 000 of an empty type renders `-init-` in the pool row and the `chg` row (MN-15, MN-16). The rule is the pure `menu_instrumentRowCount()`, host law LI-ROW | With a count of 0 the encoder ignored every turn (`if (count > 0u && inc != 0)`), so `chg`, the `kit` crossing and landing on 000 never ran for an empty type. `-init-` commits when the cursor lands on it, as a file row loads on landing (Instrument Load is load-on-browse); the `chg` row's click or positive turn commits it too. A click on the landed row only toggles edit mode, as on a file row |
| A8 | D7: Save / Samples / Glo / Learn refused "with the existing error overlay" | Error codes "NoSD" (no card) and "NoDir" (card, folder not made) through `filesystem_setLibraryUnavailableError()` and `menu_showFilesystemErrorOverlay()`: top-level OK (MN-2, MN-18) and Instrument Save (MN-13). MIDI Learn: no overlay | The Learn write is a background writer with no overlay path; it never started without a card (`filesystem_midiLearnWriterSchedule_tick()` needs `fs_settings_runtime_ready` and a READY volume, `filesystem.c:28187`) and now also meets FS-2 |
| A9 | D2: "a bootlog record in DEV" for a refused create | One AutoSave trace 'd' record per created or refused folder, with the new flag `AUTOSAVE_TRACE_DIRTRIM_FLAG_CREATED` (ATH-1) | `bootlog.bin` is written only on a boot failure; a refused folder is not one. The 'd' record is the trim's existing evidence channel; no new stage |
| A10 | C8: three host laws | LI-VAL, LI-TOK, LI-FMT, LI-RES, LI-ROW (§8). The third plan item ("the staged `-init-` image equals `instrumentManager_resetSlot()`'s") is not a law | `preset_initInstrumentForScenes()` and the boot reader call `instrumentManager_resetSlot()` directly; `storage_family` SF-SEED already checks that image. The Preset commit needs the apply machinery no host harness carries |
| A11 | Plan test 4: "The `kit` row undoes it" | The `kit` undo restores the data and the name but leaves the source `i` (the snapshot holds no source). Recorded as a limit | Today's undo of a file preview leaves `@` the same way. AutoSave Case 1 restores the data whatever the source; the source matters only for Case 2 / the HCNAMES path. Storing the source would cost 2 B more (not approved) |
| A12 | D11 | FS-8 (case-insensitive `/Instrument` in the scan) | As planned |

---

## 1. Order and gates

| Step | Edits | Gate |
|---|---|---|
| 1 | Boot folders, the case fix and the new declarations: FSH-1, FSH-2, ATH-1, FS-1, FS-8, FS-9, FS-10, FS-11, FS-12, FS-27, MC-1 | `make all`; plan §7 tests 1–3 on the device |
| 2 | Availability and refusals: FS-2, FS-19..FS-25, MN-2, MN-3, MN-6, MN-8, MN-9, MN-18, MC-3 | `make all`; test 7 (Bank / Kit / Scene / Pattern part) |
| 3 | The `i` token: FS-3..FS-7, FS-13..FS-18, FS-26, MC-2 | `make all` |
| 4 | `-init-` commit and Menu, host laws: PMH-1, PM-1, PM-2, MN-7, MN-10, MN-11, MN-13..MN-17, MK-1..MK-3, the new `library_init.c` | `make all`; `make -C tools/dsp_test library_init` (LI-VAL..LI-ROW pass, both breaks caught; LI-ROW extracts `menu_instrumentRowCount()`, added here); tests 4–7 |
| 5 | D10: MN-1, MN-4, MN-5, MN-12 | `make all`; test 8 |
| 6 | Whole suite and figures | `make -k -C tools/dsp_test all` (only the two known failures), `make -C tools/dsp_test special_tags`, a release build (`DEV_MODE_LOGGING 0`, `config.h:88`, restore after), `link_budget.py` figures from `make all` |

FS-12 holds the functions of steps 1–3 in one block (the folder step, availability, the
empty-index publication, the provenance publisher, the boot seed); apply it whole in step 1.
Functions not yet called are public and compile without a warning. Checked in the scratchpad: the five steps were applied cumulatively to a copy of the base, and each step built (`make -j8 all`) with the base's warning set; DEV flash after each step was 734,580 / 735,076 / 735,260 / 735,568 / 735,640 B. The tree after step 5 is byte-identical to the tree measured in §12, and `library_init` passes on it.

---

## 2. Change index

Line numbers are for the base. "add" inserts and deletes nothing; its line is where the new
text starts.

| ID | Plan | File | Lines | Kind | What |
|---|---|---|---|---|---|
| FSH-1 | C5 | `filesystem.h` | after 1019 | add | the `i` source value and the `-init-` name |
| FSH-2 | C1, C3, C5 | `filesystem.h` | after 308 | add | declare the library-folder step, availability, empty-index publication, the error code, the provenance publisher and the boot seed |
| ATH-1 | C1 | `AutosaveTrace.h` | after 442 | add | the 'd' record's CREATED flag for the library-folder step |
| FS-1 | C1 | `filesystem.c` | after 2263 | add | `fs_library_ready`, its bit layout and asserts |
| FS-2 | C3 | `filesystem.c` | after 30501 | add | `filesystem_start()`: refuse every operation without a mounted card |
| FS-3 | C5 | `filesystem.c` | 6554–6556 | modify | `filesystem_residentSourceValid()`: `i` is valid on Instrument rows only |
| FS-4 | C5 | `filesystem.c` | 6643–6645 | modify | `filesystem_resolveResidentSource()`: `i` is a terminal source |
| FS-5 | C5 | `filesystem.c` | after 6770 | add | `filesystem_parseResidentSourceToken()`: read `i` |
| FS-6 | C5 | `filesystem.c` | 7668–7678 | modify | HCNAMES load-mode read: prove a missing register absent instead of failing |
| FS-7 | C5 | `filesystem.c` | before 7976 | add | HCNAMES probe phase 7: an absent register read in load mode is a blank register |
| FS-8 | C4 | `filesystem.c` | 23794–23800 | modify | `filesystem_scanInstruments_tick()` phase 1 opens `/Instrument` case-insensitively |
| FS-9 | C1 | `filesystem.c` | 24241–24243 | modify | blocking open: the create-or-open directory mode |
| FS-10 | C1 | `filesystem.c` | 24262–24266 | modify | `filesystem_blockOpenMode()`: dispatch the create-or-open mode |
| FS-11 | C1 | `filesystem.c` | after 24296 | add | `filesystem_blockMkdirLfn()` |
| FS-12 | C1, C3, C5 | `filesystem.c` | after 24615 | add | the library-folder step, availability, empty-index publication, the error code, the provenance publisher and the boot seed |
| FS-13 | C5 | `filesystem.c` | before 24969 | add | `filesystem_formatResidentNameLine()`: a nameless `i` row writes `-init-` |
| FS-14 | C5 | `filesystem.c` | after 24995 | add | `filesystem_formatResidentNameLine()`: write the `i` token |
| FS-15 | C5 | `filesystem.c` | before 33218 | add | `filesystem_bootReaderNarrowLoadInstrument()`: rebuild an `i` row by reset |
| FS-16 | C5 | `filesystem.c` | 34037–34041 | modify | AutoSave boot reader Case 2: dispatch `i` to the Instrument loader |
| FS-17 | C5 | `filesystem.c` | 34089 | modify | AutoSave boot reader Case 3 detail: `i` is a resolvable source |
| FS-18 | C5 | `filesystem.c` | 34456–34459 | modify | HCNAMES-authoritative boot load: dispatch `i` to the Instrument loader |
| FS-19 | C3 | `filesystem.c` | 34761–34763 | modify | `filesystem_requestSaveKitDirectory()`: refuse an unavailable Kit library |
| FS-20 | C3 | `filesystem.c` | 34823–34825 | modify | `filesystem_requestSaveSceneDirectory()`: refuse an unavailable Scene library |
| FS-21 | C3 | `filesystem.c` | 34997–35000 | modify | `filesystem_requestSave()` Pattern case: refuse an unavailable Pattern library |
| FS-22 | C3 | `filesystem.c` | 35245–35248 | modify | `filesystem_requestSaveBank()`: refuse an unavailable Bank library |
| FS-23 | C3 | `filesystem.c` | 35953–35956 | modify | `filesystem_requestLoadInstrumentIndex()`: refuse an unavailable Instrument folder |
| FS-24 | C3 | `filesystem.c` | 35987–35991 | modify | `filesystem_requestReloadLibraryIndex()`: refuse an unavailable library |
| FS-25 | C3 | `filesystem.c` | 36444–36447 | modify | `filesystem_requestSaveInstrumentMode()`: refuse an unavailable Instrument folder |
| FS-26 | C5 | `filesystem.c` | after 36926 | add | `filesystem_residentInstrumentName()`: `-init-` without a card, and for a nameless `i` row |
| FS-27 | C1 | `filesystem.c` | after 27937 | add | `filesystem_initCardAndMountBlocking()`: record the mounted card |
| PMH-1 | C6 | `presetManager.h` | after 384 | add | declare `preset_initInstrumentForScenes()` |
| PM-1 | C5 | `presetManager.c` | after 2845 | add | `preset_startInstrumentApply()`: stage `@` on every Scene of the committed mask |
| PM-2 | C6 | `presetManager.c` | before 3029 | add | `preset_initInstrumentForScenes()` |
| MN-1 | C7 (D10) | `menu.c` | after 1922 | add | the one-retry bit for a "DONE but not loaded" Instrument index read |
| MN-2 | C7 | `menu.c` | before 8327 | add | `menu_loadSaveLibraryRefused()` (after `menu_showFilesystemErrorOverlay()`) |
| MN-3 | C7 | `menu.c` | before 8509 | add | `menu_requestCurrentLoadSaveSelection()`: publish an unavailable library as an empty index |
| MN-4 | C7 (D10) | `menu.c` | after 8680 | add | `menu_instrumentIndexReady()`: clear the retry bit |
| MN-5 | C7 (D10) | `menu.c` | 8804–8811 | modify | `menu_instrumentIndexLoadComplete()`: retry "DONE but not loaded" once, then the overlay |
| MN-6 | C7 | `menu.c` | 9232–9233 | modify | `menu_requestResidentNameScratch()`: fill the seven names synchronously without a card |
| MN-7 | C7 | `menu.c` | after 9393 | add | `menu_requestAppliedInstrumentNameUpdate()`: no deferred HCNAMES rows without a card |
| MN-8 | C7 | `menu.c` | 9716–9719 | modify | `menu_requestInstrumentIndexLoad()`: an unavailable Instrument folder is a resident empty index |
| MN-9 | C7 | `menu.c` | before 9826 | add | `menu_requestKitEntryNames()`: publish an unavailable Kit library before Branch B |
| MN-10 | C7 | `menu.c` | before 10543 | add | the `-init-` row helpers and its commit (before `menu_instrumentLoadRequestSelection()`) |
| MN-11 | C7 | `menu.c` | 10571–10574 | modify | `menu_instrumentLoadRequestSelection()`: an empty list commits `-init-` |
| MN-12 | C7 (D10) | `menu.c` | after 10752 | add | `menu_instrumentLoadStepType()`: a type step clears the retry bit |
| MN-13 | C7 | `menu.c` | before 10903 | add | `menu_instrumentSaveRequestSelection()`: refuse an unavailable Instrument folder with the overlay |
| MN-14 | C7 | `menu.c` | 14763–14765 | modify | Instrument browser render: the row count includes `-init-` |
| MN-15 | C7 | `menu.c` | 14820–14821 | modify | Instrument browser render: the `chg` row names `-init-` for an empty type |
| MN-16 | C7 | `menu.c` | 14861–14863 | modify | Instrument browser render: the pool row shows `-init-` |
| MN-17 | C7 | `menu.c` | 17463–17464 | modify | lower-row encoder: the row count includes `-init-` |
| MN-18 | C7 | `menu.c` | 17701–17704 | modify | Load/Save OK: refuse a command whose library is unavailable |
| MC-1 | C2 | `main.c` | after 886 | add | boot: the library-folder step after the tail trim |
| MC-2 | C2 (D8) | `main.c` | 1363–1367 | modify | boot: a card that restores nothing names Scene 1 `-init-` |
| MC-3 | C2 (D7, D8) | `main.c` | 1481–1483 | modify | boot: document the no-card branch |
| MK-1 | C8 | `Makefile` | 82–83 | modify | `.PHONY`: add `library_init` |
| MK-2 | C8 | `Makefile` | 90–91 | modify | `all`: add `library_init` |
| MK-3 | C8 | `Makefile` | before 3010 | add | the `library_init` target, before `space_cpu_check` |

New file: `tools/dsp_test/modules/library_init.c` (§8). Nothing is removed outright.

---

## 3. Headers: `filesystem.h`, `AutosaveTrace.h`

The `i` value, the `-init-` name, the new public filesystem functions, and the trace flag.

### `Core/Hardware/SD/filesystem.h`

#### FSH-2 (C1, C3, C5) — declare the library-folder step, availability, empty-index publication, the error code, the provenance publisher and the boot seed

**add** after line 308 (anchor lines 308; nothing is deleted). Anchor (current text):

```c
uint8_t     filesystem_trimDirectoryTailsBlocking(void);
```

Becomes (anchor kept whole, new text added):

```c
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
```

#### FSH-1 (C5) — the `i` source value and the `-init-` name

**add** after line 1019 (anchor lines 1019; nothing is deleted). Anchor (current text):

```c
#define FS_RESIDENT_SOURCE_VALUE_MASK        0x1fffu
```

Becomes (anchor kept whole, new text added):

```c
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
```


### `Core/Bank/Scene/AutosaveTrace.h`

#### ATH-1 (C1) — the 'd' record's CREATED flag for the library-folder step

**add** after line 442 (anchor lines 442; nothing is deleted). Anchor (current text):

```c
#define AUTOSAVE_TRACE_DIRTRIM_FLAG_FAILED          0x20u
```

Becomes (anchor kept whole, new text added):

```c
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
```


---

## 4. `filesystem.c` (C1, C3, C4, C5)

The folder step and its blocking helper, availability, the mount gate, the per-library
refusals, empty-index publication, the `i` token through the validator, parser, formatter,
resolver, name getter and both boot readers, the fresh-card HCNAMES read, and D11.

### `Core/Hardware/SD/filesystem.c`

#### FS-1 (C1) — `fs_library_ready`, its bit layout and asserts

**add** after line 2263 (anchor lines 2263; nothing is deleted). Anchor (current text):

```c
static fs_mount_result_t fs_last_mount_result = FS_MOUNT_RESULT_UNKNOWN;
```

Becomes (anchor kept whole, new text added):

```c
static fs_mount_result_t fs_last_mount_result = FS_MOUNT_RESULT_UNKNOWN;
/*
 * Library availability (S107 P3; 2 B SRAM1 .bss, approved by the user on
 * 2026-12-01; owner filesystem.c).
 *
 * What:       one bit per usable library folder, written only by
 *             filesystem_ensureLibraryFoldersBlocking() at boot. Bits 0..3:
 *             FS_LIBRARY_INDEX_KIT / SCENE / BANK / PATTERN (the enum value
 *             is the bit). Bit 4: /Instrument. Bits 5..14: one per
 *             instrument_type_t; only family roots are ever set, a family
 *             member reads its root's bit. Bit 15 (FS_LIBRARY_READY_CARD):
 *             the card mounted (set by filesystem_initCardAndMountBlocking()
 *             with a READY volume). It is kept here, not read from
 *             fs_last_mount_result, because that byte has no reader and LTO
 *             removes it: reading it would add a third RAM byte.
 * Why:        a library whose folder is missing and could not be created (no
 *             card, a same-name file, a read failure) must refuse at once
 *             instead of starting an SD operation that fails or stalls (S107
 *             P3 plan §1). A Load browser of it shows an empty list.
 * Lifetime:   0 at reset (no card, no library). The mount sets the card
 *             bit; the folder step then adds the library bits, so a boot with
 *             no card, or one that times out before the step, has no library.
 *             Never changed at runtime (nothing remounts).
 * Accessors:  filesystem_cardMounted(), filesystem_libraryAvailable(),
 *             filesystem_instrumentLibraryAvailable().
 */
#define FS_LIBRARY_READY_INSTRUMENT_ROOT ((uint16_t)0x0010u)
#define FS_LIBRARY_READY_CARD            ((uint16_t)0x8000u)
#define FS_LIBRARY_READY_TYPE(type) \
    ((uint16_t)(1u << (5u + (unsigned)(type))))
_Static_assert(FS_LIBRARY_INDEX_PATTERN < 4,
               "library kinds must fit bits 0..3 of fs_library_ready");
_Static_assert(5u + (unsigned)INSTRUMENT_TYPE_UNKNOWN <= 15u,
               "every Instrument type needs a bit below the card bit");
static uint16_t fs_library_ready = 0u;
```

#### FS-3 (C5) — `filesystem_residentSourceValid()`: `i` is valid on Instrument rows only

**modify** lines 6554–6556. Anchor (current text, lines 6554–6556):

```c
    if (source == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT)
        return (uint8_t)(row >= FS_RESIDENT_NAMES_INSTRUMENT_BASE &&
                         row < FS_RESIDENT_NAMES_PATTERN_BASE);
```

Replace with:

```c
    /*
     * S107 P3: INSTRUMENT_INIT (`i`) shares INSTRUMENT_DIRECT's row class: it
     * describes one Instrument slot and has no meaning on a Bank, Scene, Kit,
     * Pattern or Effect row, so the parser and filesystem_setResidentSource()
     * refuse it there.
     */
    if (source == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
        source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT)
        return (uint8_t)(row >= FS_RESIDENT_NAMES_INSTRUMENT_BASE &&
                         row < FS_RESIDENT_NAMES_PATTERN_BASE);
```

#### FS-4 (C5) — `filesystem_resolveResidentSource()`: `i` is a terminal source

**modify** lines 6643–6645. Anchor (current text, lines 6643–6645):

```c
        if (source < FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT ||
            source == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
            source == FS_RESIDENT_SOURCE_EMPTY ||
```

Replace with:

```c
        /*
         * S107 P3: INSTRUMENT_INIT ends the walk on its own Instrument row
         * (resolved_row = that row), like INSTRUMENT_DIRECT: the slot is
         * rebuilt from the row's type by
         * filesystem_bootReaderNarrowLoadInstrument(), never from the
         * enclosing Kit, Scene or Bank.
         */
        if (source < FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT ||
            source == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
            source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT ||
            source == FS_RESIDENT_SOURCE_EMPTY ||
```

#### FS-5 (C5) — `filesystem_parseResidentSourceToken()`: read `i`

**add** after line 6770 (anchor lines 6769–6770; nothing is deleted). Anchor (current text):

```c
    else if (strcmp(token, "x") == 0)
        value = FS_RESIDENT_SOURCE_EMPTY;
```

Becomes (anchor kept whole, new text added):

```c
    else if (strcmp(token, "x") == 0)
        value = FS_RESIDENT_SOURCE_EMPTY;
    /*
     * S107 P3: `i` = FS_RESIDENT_SOURCE_INSTRUMENT_INIT (a reset Instrument of
     * the row's type). The row-class check below refuses it outside the
     * Instrument rows, as every other token is checked.
     */
    else if (strcmp(token, "i") == 0)
        value = FS_RESIDENT_SOURCE_INSTRUMENT_INIT;
```

#### FS-6 (C5) — HCNAMES load-mode read: prove a missing register absent instead of failing

**modify** lines 7668–7678. Anchor (current text, lines 7668–7678):

```c
                filesystem_hcnamesProbeBegin();
                op_phase = 7u;
                return;
            }
            filesystem_finish(FS_STATUS_ERROR);
            return;
        }
        op_item_offset = 0u;
        op_line_len = 0u;
        op_close_status = FS_STATUS_DONE;
        /* Line 0 is the instrument-type header; validate it before rows. */
```

Replace with:

```c
                filesystem_hcnamesProbeBegin();
                op_phase = 7u;
                return;
            }
            /*
             * A read-only (Menu entry) read proves absence too (S107 P3).
             *
             * What:       a load-mode open that returns NULL runs the same
             *             bounded root scan as update mode; phase 7 then ends
             *             an ABSENT register as a blank one (see there), and
             *             keeps ERROR for a scan failure or a duplicate.
             * Why:        a card that never held `/.hcnames` (a fresh card:
             *             boot writes it only after a Bank, Scene or Kit
             *             action) failed every Kit / Instrument Load entry with
             *             the error overlay, so a fresh card could not reach
             *             the `-init-` row (S107 P3 test 1). A failed open is
             *             not proof of absence (MEMORY failed approaches), so
             *             the probe proves it, exactly as for a write.
             * Outputs:    op_phase 7; nothing is written in load mode.
             */
            filesystem_hcnamesProbeBegin();
            op_phase = 7u;
            return;
        }
        op_item_offset = 0u;
        op_line_len = 0u;
        op_close_status = FS_STATUS_DONE;
        /* Line 0 is the instrument-type header; validate it before rows. */
```

#### FS-7 (C5) — HCNAMES probe phase 7: an absent register read in load mode is a blank register

**add** before line 7976 (anchor lines 7976; nothing is deleted). Anchor (current text):

```c
        /* Only an empty, successfully closed root scan reaches this create.
```

Becomes (anchor kept whole, new text added):

```c
        /*
         * Load mode: a proven-absent register reads as a blank one (S107 P3).
         *
         * What:       a read-only operation whose root scan found no
         *             `/.hcnames` resets the dedicated mirror (every row blank,
         *             every non-dirty source UNKNOWN), marks it VALID and ends
         *             DONE. It writes nothing; the first update write still
         *             bootstraps the file below.
         * Why:        an absent register and a register of blank rows are the
         *             same state, so VALID keeps its meaning (the mirror equals
         *             the card). Kit / Instrument Load entry on a fresh card
         *             now succeeds (blank Kit row, `-init-` for staged `i`
         *             rows through filesystem_residentInstrumentName()).
         * Affiliates: phase 1 (the load-mode probe), the menu entry callbacks
         *             menu_residentNameScratchLoaded() and
         *             menu_sceneResidentNameLoaded().
         */
        if (!update) {
            filesystem_prepareResidentNamesCache();
            hcnames_mirror_valid = FS_HCNAMES_MIRROR_VALID;
            filesystem_finish(FS_STATUS_DONE);
            return;
        }
        /* Only an empty, successfully closed root scan reaches this create.
```

#### FS-8 (C4) — `filesystem_scanInstruments_tick()` phase 1 opens `/Instrument` case-insensitively

**modify** lines 23794–23800. Anchor (current text, lines 23794–23800):

```c
         * Older code used the generated alias INSTRU~1. The restored
         * production browser must instead depend on asyncfatfs' case-preserved
         * LFN/SFN lookup so files saved under Instrument/ are scanned from the
         * directory the user sees on the card.
         */
        if (!afatfs_opendir_lfn(STORAGE_ROOT_INSTRUMENT,
                                AFATFS_MATCH_CASE_SENSITIVE,
```

Replace with:

```c
         * Older code used the generated alias INSTRU~1. The restored
         * production browser must instead depend on asyncfatfs' case-preserved
         * LFN/SFN lookup so files saved under Instrument/ are scanned from the
         * directory the user sees on the card.
         *
         * S107 P3 (D11): case-insensitive, as the index reader, the boot
         * index writer and filesystem_ensureLibraryFoldersBlocking() open it.
         * A card whose folder is spelled `instrument` (made on a computer)
         * was found by the reader but not by this scan, so a rebuild scanned
         * nothing. FAT names are case-insensitive; the folder step never
         * makes a second, differently cased folder.
         */
        if (!afatfs_opendir_lfn(STORAGE_ROOT_INSTRUMENT,
                                AFATFS_MATCH_CASE_INSENSITIVE,
```

#### FS-9 (C1) — blocking open: the create-or-open directory mode

**modify** lines 24241–24243. Anchor (current text, lines 24241–24243):

```c
#define FS_BLOCK_OPEN_8_3     0u
#define FS_BLOCK_OPEN_LFN     1u
#define FS_BLOCK_OPEN_DIR_LFN 2u
```

Replace with:

```c
#define FS_BLOCK_OPEN_8_3     0u
#define FS_BLOCK_OPEN_LFN     1u
#define FS_BLOCK_OPEN_DIR_LFN 2u
/*
 * S107 P3: create-or-open one directory with afatfs_mkdir_lfn()
 * (case-insensitive), for filesystem_ensureLibraryFoldersBlocking() only.
 * afatfs_mkdir_lfn() opens an existing directory unchanged, refuses a
 * same-name file ("a type mismatch is a real collision", asyncfatfs.c) and
 * refuses on a parent-scan read failure, so this mode can only ever add a
 * missing directory. Wrapper: filesystem_blockMkdirLfn().
 */
#define FS_BLOCK_OPEN_MKDIR_LFN 3u
```

#### FS-10 (C1) — `filesystem_blockOpenMode()`: dispatch the create-or-open mode

**modify** lines 24262–24266. Anchor (current text, lines 24262–24266):

```c
        else
            started = afatfs_opendir_lfn(filename,
                                         AFATFS_MATCH_CASE_INSENSITIVE,
                                         NULL,
                                         filesystem_blockOpenCb);
```

Replace with:

```c
        else if (mode == FS_BLOCK_OPEN_DIR_LFN)
            started = afatfs_opendir_lfn(filename,
                                         AFATFS_MATCH_CASE_INSENSITIVE,
                                         NULL,
                                         filesystem_blockOpenCb);
        else /* S107 P3: FS_BLOCK_OPEN_MKDIR_LFN, create-or-open */
            started = afatfs_mkdir_lfn(filename,
                                       AFATFS_MATCH_CASE_INSENSITIVE,
                                       NULL,
                                       filesystem_blockOpenCb);
```

#### FS-11 (C1) — `filesystem_blockMkdirLfn()`

**add** after line 24296 (anchor lines 24293–24296; nothing is deleted). Anchor (current text):

```c
static inline afatfsFilePtr_t filesystem_blockOpenDirLfn(const char *filename)
{
    return filesystem_blockOpenMode(filename, FS_BLOCK_OPEN_DIR_LFN);
}
```

Becomes (anchor kept whole, new text added):

```c
static inline afatfsFilePtr_t filesystem_blockOpenDirLfn(const char *filename)
{
    return filesystem_blockOpenMode(filename, FS_BLOCK_OPEN_DIR_LFN);
}

/*
 * Create a missing directory, or open the existing one (S107 P3).
 *
 * What: the blocking create-or-open (FS_BLOCK_OPEN_MKDIR_LFN) of one
 * component of the current directory. Output: the open directory handle, or
 * NULL when the create was refused (a same-name file, a scan read failure, no
 * free handle with the volume failing) or the boot deadline expired.
 * Caller: filesystem_ensureFolderBlocking() only (boot, pre-audio).
 */
static inline afatfsFilePtr_t filesystem_blockMkdirLfn(const char *filename)
{
    return filesystem_blockOpenMode(filename, FS_BLOCK_OPEN_MKDIR_LFN);
}
```

#### FS-12 (C1, C3, C5) — the library-folder step, availability, empty-index publication, the error code, the provenance publisher and the boot seed

**add** after line 24615 (anchor lines 24612–24616; nothing is deleted). Anchor (current text):

```c
    filesystem_bootLoggingOperationDone();
    return ok;
}

static uint8_t filesystem_blockSeek(afatfsFilePtr_t file, uint32_t offset)
```

Becomes (anchor kept whole, new text added):

```c
    filesystem_bootLoggingOperationDone();
    return ok;
}

/*
 * Make one library folder exist in the current directory (S107 P3, D2).
 *
 * What:       opens `name` as a directory with afatfs_opendir_lfn(), which
 *             never creates. Only when that returns NULL with the volume still
 *             READY does it call afatfs_mkdir_lfn(), which scans the parent
 *             again, opens a directory found after all, refuses a same-name
 *             file and refuses on any read failure. The handle is closed
 *             before return. Nothing existing is ever deleted, renamed,
 *             truncated or written inside; no `.hcindex` is written here.
 * Why:        user, S107 P3: "make absolutely sure they cannot be
 *             overwritten". A refusal is final for this boot: the caller
 *             leaves the library unavailable and never retries.
 * Inputs:     name (one component of the current directory), dir_id
 *             (AUTOSAVE_TRACE_DIRTRIM_DIR_*), trace_value (the
 *             instrument_type_t of an Instrument type folder, else 0).
 * Output:     1 when the directory exists and its handle closed.
 * Trace:      DEV only: one 'd' record with FLAG_CREATED for a created
 *             folder, FLAG_CREATED | FLAG_FAILED for a refused create;
 *             nothing for a folder that already existed.
 * Caller:     filesystem_ensureLibraryFoldersBlocking().
 */
static uint8_t filesystem_ensureFolderBlocking(const char *name,
                                               uint8_t dir_id,
                                               uint32_t trace_value)
{
    afatfsFilePtr_t dir = filesystem_blockOpenDirLfn(name);
    uint8_t created = 0u;

    if (!dir) {
        if (!filesystem_blockFsOk())
            return 0u;
        dir = filesystem_blockMkdirLfn(name);
        created = 1u;
    }
    if (!dir) {
        autosaveTrace_record(AUTOSAVE_TRACE_STAGE_DIR_TRIM,
                             (uint8_t)((dir_id & 0x0Fu) |
                                       AUTOSAVE_TRACE_DIRTRIM_FLAG_CREATED |
                                       AUTOSAVE_TRACE_DIRTRIM_FLAG_FAILED),
                             trace_value);
        return 0u;
    }
    if (created) {
        autosaveTrace_record(AUTOSAVE_TRACE_STAGE_DIR_TRIM,
                             (uint8_t)((dir_id & 0x0Fu) |
                                       AUTOSAVE_TRACE_DIRTRIM_FLAG_CREATED),
                             trace_value);
    }
    return filesystem_blockClose(dir);
}

uint8_t filesystem_ensureLibraryFoldersBlocking(void)
{
    /*
     * Make the library folders at boot (S107 P3, D1-D3; contract in
     * filesystem.h).
     *
     * What:       from the root, /Bank, /Kit, /Scene, /Pattern and
     *             /Instrument; then, inside /Instrument, the storage_directory
     *             of every registry row that is its own file family root
     *             (instrumentManager_typeFileFamily(type) == type; the S107 P2
     *             members clx / alx have no folder of their own). Each folder
     *             goes through filesystem_ensureFolderBlocking() (open, and
     *             create only when missing). Then one afatfs_sync() so a
     *             created directory is durable before the scans read it.
     * Why:        S107 P3 plan §1: a missing Instrument type folder sent every
     *             browse of that type through the runtime recovery chain (scan,
     *             directory create, index write) under the Menu's input lock,
     *             and the boot index pass never created it. With the folders
     *             made here, every later scan, index write and Load sees them.
     * When:       pre-audio, after filesystem_trimDirectoryTailsBlocking() and
     *             before preset_loadGlobals() (main.c), so the trim stays the
     *             first directory reader (MEMORY boot order).
     * Output:     fs_library_ready: one bit per folder that exists now. A
     *             library whose folder could not be made stays unavailable
     *             for the session (D7); the others carry on. Returns 1 when
     *             every folder exists.
     * Cost:       13 directory opens; on a fresh card also 13 creates; one
     *             sync. Boot deadline armed as "LIBDIRS " like the other
     *             pre-audio steps; an expiry leaves the rest unavailable.
     * Affiliates: filesystem_libraryAvailable(),
     *             filesystem_instrumentLibraryAvailable(),
     *             filesystem_trimEnterRootChild(), the boot index pass
     *             (filesystem_createBootIndexBlocking()), the runtime recovery
     *             (filesystem_beginInstrumentIndexRecovery(), unchanged).
     */
    static const struct {
        const char *name;
        uint8_t dir_id;
        uint16_t bit;
    } roots[] = {
        { STORAGE_ROOT_BANK,       AUTOSAVE_TRACE_DIRTRIM_DIR_BANK,
          (uint16_t)(1u << FS_LIBRARY_INDEX_BANK) },
        { STORAGE_ROOT_KIT,        AUTOSAVE_TRACE_DIRTRIM_DIR_KIT,
          (uint16_t)(1u << FS_LIBRARY_INDEX_KIT) },
        { STORAGE_ROOT_SCENE,      AUTOSAVE_TRACE_DIRTRIM_DIR_SCENE,
          (uint16_t)(1u << FS_LIBRARY_INDEX_SCENE) },
        { STORAGE_ROOT_PATTERN,    AUTOSAVE_TRACE_DIRTRIM_DIR_PATTERN,
          (uint16_t)(1u << FS_LIBRARY_INDEX_PATTERN) },
        { STORAGE_ROOT_INSTRUMENT, AUTOSAVE_TRACE_DIRTRIM_DIR_INSTRUMENT,
          FS_LIBRARY_READY_INSTRUMENT_ROOT },
    };
    uint16_t ready = 0u;
    uint16_t wanted = 0u;
    uint8_t i;

    /* Keep only the mount bit until this step's result is known. */
    fs_library_ready = (uint16_t)(fs_library_ready & FS_LIBRARY_READY_CARD);
    if (status == FS_STATUS_BUSY ||
        afatfs_getFilesystemState() != AFATFS_FILESYSTEM_STATE_READY)
        return 0u;
    filesystem_bootLoggingArm("LIBDIRS ");
    for (i = 0u; i < (uint8_t)(sizeof(roots) / sizeof(roots[0])); i++) {
        wanted = (uint16_t)(wanted | roots[i].bit);
        if (!filesystem_blockChdir(NULL))
            break;
        if (filesystem_ensureFolderBlocking(roots[i].name,
                                            roots[i].dir_id, 0u))
            ready = (uint16_t)(ready | roots[i].bit);
    }
    if ((ready & FS_LIBRARY_READY_INSTRUMENT_ROOT) != 0u &&
        filesystem_trimEnterRootChild(STORAGE_ROOT_INSTRUMENT)) {
        for (i = 0u; i < instrumentManager_registryCount(); i++) {
            const instrument_registry_entry_t *entry =
                instrumentManager_registryEntryAt(i);

            if (!entry || !entry->storage_directory ||
                instrumentManager_typeFileFamily(entry->type) != entry->type)
                continue;
            wanted = (uint16_t)(wanted | FS_LIBRARY_READY_TYPE(entry->type));
            if (filesystem_ensureFolderBlocking(
                    entry->storage_directory,
                    AUTOSAVE_TRACE_DIRTRIM_DIR_INSTRUMENT_CHILD,
                    (uint32_t)entry->type))
                ready = (uint16_t)(ready | FS_LIBRARY_READY_TYPE(entry->type));
        }
    }
    (void)filesystem_blockChdir(NULL);
    /* Make every created directory durable before the boot scans read it;
     * a volume that fails here leaves every library unavailable. */
    while (!afatfs_sync()) {
        filesystem_blockPoll();
        if (!filesystem_blockFsOk()) {
            ready = 0u;
            break;
        }
    }
    fs_library_ready = (uint16_t)(fs_library_ready | ready);
    filesystem_bootLoggingOperationDone();
    return (uint8_t)(ready == wanted &&
                     (ready & FS_LIBRARY_READY_INSTRUMENT_ROOT) != 0u);
}

uint8_t filesystem_cardMounted(void)
{
    /*
     * Did boot mount a card (S107 P3, D7)? Output: nonzero after
     * filesystem_initCardAndMountBlocking() reached a READY volume; zero with
     * no card, a card that failed to initialise or mount, or an unsupported
     * card. Never changes at runtime (nothing remounts). Callers:
     * filesystem_start(), the availability tests below, Menu's no-card paths.
     */
    return (uint8_t)((fs_library_ready & FS_LIBRARY_READY_CARD) != 0u);
}

uint8_t filesystem_libraryAvailable(fs_library_index_kind_t kind)
{
    /*
     * Is a numbered library usable (S107 P3, D7; contract in filesystem.h)?
     * Inputs: Kit, Scene, Bank or Pattern. Output: nonzero only with a
     * mounted card and the folder confirmed by the boot step. Callers: the
     * library save / index requests here, Menu's empty-list publication and
     * its command refusal.
     */
    return (uint8_t)(filesystem_cardMounted() &&
                     (unsigned)kind < 4u &&
                     (fs_library_ready & (uint16_t)(1u << kind)) != 0u);
}

uint8_t filesystem_instrumentLibraryAvailable(instrument_type_t type)
{
    /*
     * Is an Instrument type's folder usable (S107 P3, D7)? A family member
     * (clx, alx) reads its root's folder (S107 P2), so ColAdv and Colloid
     * always agree. Callers: the Instrument index / save requests, Menu's
     * `-init-` row and its Instrument Save refusal.
     */
    if (type >= INSTRUMENT_TYPE_UNKNOWN || !filesystem_cardMounted())
        return 0u;
    return (uint8_t)((fs_library_ready &
                      FS_LIBRARY_READY_TYPE(
                          instrumentManager_typeFileFamily(type))) != 0u);
}

uint8_t filesystem_publishUnavailableLibraryIndex(fs_library_index_kind_t kind)
{
    fs_name_cache_kind_t cache_kind;

    /*
     * Show an unavailable numbered library as an empty index (S107 P3, D7).
     *
     * What:       when `kind` is not available and the facade is idle, tags
     *             the shared browser cache with the library's domain and every
     *             slot blank (filesystem_prepareLibraryNameCache()), unless it
     *             already holds that domain. No card access, no operation.
     * Why:        Menu's Load/Save pages already treat a resident index as the
     *             whole truth: slot names read Empty, no slot exists, Kit Load
     *             on scroll and Bank preview start nothing. Publishing the
     *             empty index makes those paths serve an unavailable library
     *             with no request, no `...` and no input lock, where the
     *             request itself would be refused and deferred for ever.
     * Busy:       a busy facade returns 0 and leaves the cache alone (an
     *             AutoSave drain may be reading fs_list_cache_name, S054);
     *             Menu's normal path then defers and comes back when idle.
     * Output:     1 when the library is unavailable and its empty index is
     *             resident; 0 otherwise.
     * Callers:    menu_requestCurrentLoadSaveSelection(),
     *             menu_requestKitEntryNames().
     */
    if (filesystem_libraryAvailable(kind) || status == FS_STATUS_BUSY)
        return 0u;
    if (kind == FS_LIBRARY_INDEX_KIT)
        cache_kind = FS_NAME_CACHE_KIT;
    else if (kind == FS_LIBRARY_INDEX_SCENE)
        cache_kind = FS_NAME_CACHE_SCENE;
    else if (kind == FS_LIBRARY_INDEX_BANK)
        cache_kind = FS_NAME_CACHE_BANK;
    else if (kind == FS_LIBRARY_INDEX_PATTERN)
        cache_kind = FS_NAME_CACHE_PATTERN;
    else
        return 0u;
    if (fs_list_cache_kind != cache_kind)
        filesystem_prepareLibraryNameCache(cache_kind);
    return (uint8_t)(fs_list_cache_kind == cache_kind);
}

uint8_t filesystem_publishUnavailableInstrumentIndex(instrument_type_t type)
{
    instrument_type_t family;

    /*
     * Show an unavailable Instrument folder as an empty typed index (S107 P3).
     *
     * What:       as filesystem_publishUnavailableLibraryIndex() for one
     *             Instrument type: the cache is cleared and tagged INSTRUMENT
     *             with the type's file family root and no row, unless it
     *             already is. filesystem_instrumentNameCacheLoaded(type) is
     *             then true, so menu_requestInstrumentIndexLoad() takes its
     *             existing cache hit and the browser offers only `-init-`.
     * Busy:       a busy facade or a lent cache returns 0 and changes nothing.
     * Output:     1 when the type's folder is unavailable and its empty index
     *             is resident; 0 otherwise.
     * Caller:     menu_requestInstrumentIndexLoad().
     */
    if (type >= INSTRUMENT_TYPE_UNKNOWN ||
        filesystem_instrumentLibraryAvailable(type) ||
        status == FS_STATUS_BUSY || fs_name_cache_borrowed)
        return 0u;
    family = instrumentManager_typeFileFamily(type);
    if (fs_list_cache_kind != FS_NAME_CACHE_INSTRUMENT ||
        fs_list_cache_type != family) {
        filesystem_clearNameCacheStorage();
        fs_list_cache_kind = FS_NAME_CACHE_INSTRUMENT;
        fs_list_cache_type = family;
    }
    return 1u;
}

uint8_t filesystem_instrumentLibraryEmpty(instrument_type_t type)
{
    /*
     * Does the type's Load browser have no file (S107 P3, D4)?
     *
     * What:       nonzero when the type's folder is unavailable (no card, or
     *             a folder boot could not make), or when the shared cache
     *             holds this type's family index complete and with no row.
     * Why:        `-init-` is offered exactly when a type has no usable file;
     *             a type with files shows only its files. The cache tag is set
     *             when a read starts, so a tagged empty cache is not proof
     *             while an index read, a rebuild scan or the index write of
     *             the recovery chain runs (rows still to come). Any other
     *             busy owner (AutoSave, a trace) leaves the cache as it was,
     *             so the row stays offered through it.
     * Callers:    menu_instrumentInitRowOffered() (the row count, the render,
     *             the commit).
     */
    if (type >= INSTRUMENT_TYPE_UNKNOWN)
        return 0u;
    if (!filesystem_instrumentLibraryAvailable(type))
        return 1u;
    if (fs_list_cache_kind != FS_NAME_CACHE_INSTRUMENT ||
        fs_list_cache_type != instrumentManager_typeFileFamily(type) ||
        fs_list_cache_count != 0u)
        return 0u;
    return (uint8_t)!(status == FS_STATUS_BUSY &&
                      (current_op == FS_INTERNAL_OP_LOAD_INDEX ||
                       current_op == FS_INTERNAL_OP_SCAN_INSTRUMENTS ||
                       current_op == FS_INTERNAL_OP_CREATE_BOOT_INDEX));
}

void filesystem_setLibraryUnavailableError(void)
{
    /*
     * Name a refused library command for the Menu overlay (S107 P3, D7).
     * Output: fs_error_code = "NoSD" without a mounted card, "NoDir" when
     * the card is mounted but the library's folder could not be made. Read by
     * menu_showFilesystemErrorOverlay() through filesystem_errorCode(); the
     * next filesystem_start() clears it as usual. No state but the code.
     */
    const uint8_t mounted = filesystem_cardMounted();

    memset(fs_error_code, 0, sizeof(fs_error_code));
    memcpy(fs_error_code, mounted ? "NoDir" : "NoSD", mounted ? 5u : 4u);
}

uint8_t filesystem_publishInstrumentSource(uint16_t scene_mask,
                                           uint8_t slot,
                                           uint16_t source)
{
    uint8_t scene_index;

    /*
     * Stage one voice slot's provenance in every committed Scene (S107 P3).
     *
     * What:       for each Scene bit 0..15 in scene_mask, stages `source` on
     *             the slot's Instrument row (filesystem_setResidentSource():
     *             the DIRTY flag protects it through the next HCNAMES re-read)
     *             and raises its refreshed witness (the slot was replaced by a
     *             completed action). INSTRUMENT_INIT also sets the slot's
     *             identity row to FS_INSTRUMENT_INIT_NAME, which the Menu
     *             session shows and the exit write publishes, as a file load
     *             publishes the file's stem.
     * Why:        `-init-` must reach HCNAMES as `-init-<TAB>i`, so a boot
     *             without an AutoSave record rebuilds the slot (D6). The file
     *             Instrument Load staged its `@` on the request Scene only
     *             (filesystem_loadInstrument_tick() case 13), so after a
     *             multi-Scene load the other Scenes kept their old source;
     *             over an `-init-` slot that would have kept `i` and reset a
     *             loaded file at boot. preset_startInstrumentApply() now stages
     *             INSTRUMENT_DIRECT on every Scene of the mask through here.
     * Inputs:     scene_mask (Preset's committed mask), slot 0..5, source
     *             INSTRUMENT_INIT or INSTRUMENT_DIRECT (anything else: 0).
     * Output:     nonzero when a card is mounted, so the caller's Menu owes
     *             the exit HCNAMES write; zero without a card, where nothing
     *             is ever written (filesystem_residentInstrumentName() then
     *             shows `-init-` for every slot).
     * Callers:    preset_initInstrumentForScenes(),
     *             preset_startInstrumentApply().
     */
    if (slot >= STORAGE_KIT_SLOT_COUNT ||
        (source != FS_RESIDENT_SOURCE_INSTRUMENT_INIT &&
         source != FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT))
        return 0u;
    for (scene_index = 0u;
         scene_index < STORAGE_BANK_SCENE_MAX_SLOTS;
         scene_index++) {
        uint16_t row;

        if ((scene_mask & (uint16_t)(1u << scene_index)) == 0u)
            continue;
        row = filesystem_residentInstrumentRow(scene_index, slot);
        if (filesystem_setResidentSource(row, source))
            filesystem_setResidentRefreshed(row);
    }
    if (source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT)
        filesystem_setIdentityName(
            (uint8_t)(FS_IDENTITY_INSTRUMENT_ROW_0 + slot),
            FS_INSTRUMENT_INIT_NAME);
    return filesystem_cardMounted();
}

void filesystem_seedInitInstrumentNames(void)
{
    uint8_t slot;

    /*
     * Name Scene 1's boot default Instruments `-init-` (S107 P3, D8).
     *
     * What:       stages INSTRUMENT_INIT on the six Instrument rows of Scene 1
     *             (index 0). No name is written: a row with source `i` and no
     *             name of its own reads and writes FS_INSTRUMENT_INIT_NAME
     *             (filesystem_residentInstrumentName(),
     *             filesystem_formatResidentNameLine()). The DIRTY flag keeps
     *             the token through the first HCNAMES re-read; the next write
     *             publishes it.
     * Why:        when a mounted card restores nothing, Scene 1 is
     *             scene_initAll()'s 3 Drum, 1 Snare, 1 Cymbal, 1 HiHat, all
     *             reset; the screen shows `-init-` for them, not `Empty`.
     *             Without a card no seed is needed: every Instrument row reads
     *             `-init-` there.
     * When:       boot, after the fallback ladder found no Scene and no Kit
     *             (main.c), before audio. RAM only.
     */
    for (slot = 0u; slot < STORAGE_KIT_SLOT_COUNT; slot++)
        (void)filesystem_setResidentSource(
            filesystem_residentInstrumentRow(0u, slot),
            FS_RESIDENT_SOURCE_INSTRUMENT_INIT);
}

static uint8_t filesystem_blockSeek(afatfsFilePtr_t file, uint32_t offset)
```

#### FS-13 (C5) — `filesystem_formatResidentNameLine()`: a nameless `i` row writes `-init-`

**add** before line 24969 (anchor lines 24969–24970; nothing is deleted). Anchor (current text):

```c
    dst[0] = '\0';
    if (present && !filesystem_residentNameIsBlank(name)) {
```

Becomes (anchor kept whole, new text added):

```c
    /*
     * S107 P3: a row with source `i` and no name of its own (Scene 1's boot
     * seed, a fresh card's blank row) is written as `-init-`, the name
     * filesystem_residentInstrumentName() shows for it. A row that carries a
     * name (the `-init-` commit's identity row, or a name restored by the
     * `kit` undo) keeps it. Only Instrument rows reach here with `i`
     * (filesystem_residentSourceValid() above).
     */
    if (source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT &&
        (!present || filesystem_residentNameIsBlank(name))) {
        name = FS_INSTRUMENT_INIT_NAME;
        present = 1u;
    }
    dst[0] = '\0';
    if (present && !filesystem_residentNameIsBlank(name)) {
```

#### FS-14 (C5) — `filesystem_formatResidentNameLine()`: write the `i` token

**add** after line 24995 (anchor lines 24993–24995; nothing is deleted). Anchor (current text):

```c
    else if (source == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
             source == FS_RESIDENT_SOURCE_PATTERN_AUTOSAVE)
        token = "@";
```

Becomes (anchor kept whole, new text added):

```c
    else if (source == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
             source == FS_RESIDENT_SOURCE_PATTERN_AUTOSAVE)
        token = "@";
    /* S107 P3: the `-init-` Instrument source; the type field follows, as
     * for `@`, so the boot reader knows which type to reset to. */
    else if (source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT)
        token = "i";
```

#### FS-27 (C1) — `filesystem_initCardAndMountBlocking()`: record the mounted card

**add** after line 27937 (anchor lines 27936–27937; nothing is deleted). Anchor (current text):

```c
    if (afatfs_getFilesystemState() == AFATFS_FILESYSTEM_STATE_READY) {
        fs_last_mount_result = FS_MOUNT_RESULT_READY;
```

Becomes (anchor kept whole, new text added):

```c
    if (afatfs_getFilesystemState() == AFATFS_FILESYSTEM_STATE_READY) {
        fs_last_mount_result = FS_MOUNT_RESULT_READY;
        /*
         * S107 P3: the card is mounted (FS_LIBRARY_READY_CARD, read by
         * filesystem_cardMounted()). The library bits follow from
         * filesystem_ensureLibraryFoldersBlocking(). Every other return of
         * this function leaves fs_library_ready 0: no card, no library.
         */
        fs_library_ready = FS_LIBRARY_READY_CARD;
```

#### FS-2 (C3) — `filesystem_start()`: refuse every operation without a mounted card

**add** after line 30501 (anchor lines 30500–30502; nothing is deleted). Anchor (current text):

```c
    if (status == FS_STATUS_BUSY) return false;
    /*
     * S075: while the 9 kB name buffer is lent, no operation that could read
```

Becomes (anchor kept whole, new text added):

```c
    if (status == FS_STATUS_BUSY) return false;
    /*
     * No mounted card, no operation (S107 P3, D7).
     *
     * What:       every request is refused here, before the facade goes BUSY,
     *             when boot did not mount a card (filesystem_cardMounted():
     *             FS_LIBRARY_READY_CARD, set once by
     *             filesystem_initCardAndMountBlocking()).
     * Why:        without a card the first open of any operation waits for an
     *             AsyncFATFS callback that never comes (afatfs_poll() makes no
     *             progress), so the facade stayed BUSY until the 12 s Load/Save
     *             watchdog, or for ever for an operation it does not cover. The
     *             DEV trace flush has no mount test of its own and starts every
     *             500 ms, so a DEV image without a card held the facade for
     *             good and every Menu browse was deferred behind it (S107 P3
     *             plan §1.1, route A). One test here covers every starter:
     *             Menu, Preset, AutoSave, settings, MIDI Learn, both traces,
     *             copy/clear.
     * Callers:    every filesystem_request*() and autonomous scheduler; a
     *             refusal looks like a busy facade to each of them, and Menu
     *             no longer asks without a card (it publishes empty indexes
     *             and refuses commands with filesystem_setLibraryUnavailableError()).
     */
    if (!filesystem_cardMounted()) return false;
    /*
     * S075: while the 9 kB name buffer is lent, no operation that could read
```

#### FS-15 (C5) — `filesystem_bootReaderNarrowLoadInstrument()`: rebuild an `i` row by reset

**add** before line 33218 (anchor lines 33218–33219; nothing is deleted). Anchor (current text):

```c
    if (resolved_row == instrument_row) {
        /* Direct root-pool stem: Instrument/<Type>/<stem>.<ext>. */
```

Becomes (anchor kept whole, new text added):

```c
    /*
     * S107 P3 (D6): a `-init-` row (source `i` on this very row) is rebuilt
     * from its type alone: instrumentManager_resetSlot() into the staging
     * slot, as the `-init-` commit made it, with no folder entered and no
     * file opened. Inputs: `type` from the row's HCNAMES type field (the
     * retained boot-reader image). Output: staged slot committed below like a
     * loaded file. Reached from both boot readers (AutoSave Case 2 and the
     * HCNAMES-authoritative load).
     */
    if (resolved_row == instrument_row &&
        source_slot == FS_RESIDENT_SOURCE_INSTRUMENT_INIT) {
        instrumentManager_resetSlot(&op_staged_instrument, type);
        ok = 1u;
    } else if (resolved_row == instrument_row) {
        /* Direct root-pool stem: Instrument/<Type>/<stem>.<ext>. */
```

#### FS-16 (C5) — AutoSave boot reader Case 2: dispatch `i` to the Instrument loader

**modify** lines 34037–34041. Anchor (current text, lines 34037–34041):

```c
                resolved_row = filesystem_residentSceneRow(scene_index);
            }

            if (resolved < FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT ||
                resolved == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
```

Replace with:

```c
                resolved_row = filesystem_residentSceneRow(scene_index);
            }

            /* S107 P3: `i` resolves only on an Instrument row (index 2..7),
             * so it reaches filesystem_bootReaderNarrowLoadInstrument(). */
            if (resolved < FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT ||
                resolved == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
                resolved == FS_RESIDENT_SOURCE_INSTRUMENT_INIT ||
```

#### FS-17 (C5) — AutoSave boot reader Case 3 detail: `i` is a resolvable source

**modify** lines 34089. Anchor (current text, lines 34089):

```c
                        resolved != FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT &&
```

Replace with:

```c
                        resolved != FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT &&
                        /* S107 P3: `i` is resolvable (reason 9, not 1). */
                        resolved != FS_RESIDENT_SOURCE_INSTRUMENT_INIT &&
```

#### FS-18 (C5) — HCNAMES-authoritative boot load: dispatch `i` to the Instrument loader

**modify** lines 34456–34459. Anchor (current text, lines 34456–34459):

```c
                resolved_row = filesystem_residentSceneRow(scene_index);
            }
            if (resolved < FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT ||
                resolved == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
```

Replace with:

```c
                resolved_row = filesystem_residentSceneRow(scene_index);
            }
            /* S107 P3: `i` resolves only on an Instrument row (index 2..7),
             * so it reaches filesystem_bootReaderNarrowLoadInstrument(). */
            if (resolved < FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT ||
                resolved == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT ||
                resolved == FS_RESIDENT_SOURCE_INSTRUMENT_INIT ||
```

#### FS-19 (C3) — `filesystem_requestSaveKitDirectory()`: refuse an unavailable Kit library

**modify** lines 34761–34763. Anchor (current text, lines 34761–34763):

```c
    if (!scene || !display_name || slot >= STORAGE_KIT_MAX_SLOTS)
        return false;
    if (!filesystem_start(FS_INTERNAL_OP_SAVE_KIT, FS_FILE_KIT, slot, cb))
```

Replace with:

```c
    /* S107 P3 (D7): no Kit Save into a library boot could not make. */
    if (!scene || !display_name || slot >= STORAGE_KIT_MAX_SLOTS ||
        !filesystem_libraryAvailable(FS_LIBRARY_INDEX_KIT))
        return false;
    if (!filesystem_start(FS_INTERNAL_OP_SAVE_KIT, FS_FILE_KIT, slot, cb))
```

#### FS-20 (C3) — `filesystem_requestSaveSceneDirectory()`: refuse an unavailable Scene library

**modify** lines 34823–34825. Anchor (current text, lines 34823–34825):

```c
    if (!scene || !display_name || slot >= STORAGE_SCENE_MAX_SLOTS)
        return false;
    if (!filesystem_start(FS_INTERNAL_OP_SAVE_SCENE,
```

Replace with:

```c
    /* S107 P3 (D7): no Scene Save into a library boot could not make. */
    if (!scene || !display_name || slot >= STORAGE_SCENE_MAX_SLOTS ||
        !filesystem_libraryAvailable(FS_LIBRARY_INDEX_SCENE))
        return false;
    if (!filesystem_start(FS_INTERNAL_OP_SAVE_SCENE,
```

#### FS-21 (C3) — `filesystem_requestSave()` Pattern case: refuse an unavailable Pattern library

**modify** lines 34997–35000. Anchor (current text, lines 34997–35000):

```c
    case FS_FILE_PATTERN:
        if (slot >= STORAGE_PATTERN_MAX_SLOTS)
            return false;
        if (!filesystem_start(FS_INTERNAL_OP_SAVE_PATTERN, type, slot, cb))
```

Replace with:

```c
    case FS_FILE_PATTERN:
        /* S107 P3 (D7): no Pattern Save into a library boot could not make. */
        if (slot >= STORAGE_PATTERN_MAX_SLOTS ||
            !filesystem_libraryAvailable(FS_LIBRARY_INDEX_PATTERN))
            return false;
        if (!filesystem_start(FS_INTERNAL_OP_SAVE_PATTERN, type, slot, cb))
```

#### FS-22 (C3) — `filesystem_requestSaveBank()`: refuse an unavailable Bank library

**modify** lines 35245–35248. Anchor (current text, lines 35245–35248):

```c
    if (!scene_getConst(source_scene) || !display_name ||
        slot >= STORAGE_BANK_MAX_SLOTS)
        return false;
    bank_scene_save_mask =
```

Replace with:

```c
    /* S107 P3 (D7): no Bank Save into a library boot could not make. */
    if (!scene_getConst(source_scene) || !display_name ||
        slot >= STORAGE_BANK_MAX_SLOTS ||
        !filesystem_libraryAvailable(FS_LIBRARY_INDEX_BANK))
        return false;
    bank_scene_save_mask =
```

#### FS-23 (C3) — `filesystem_requestLoadInstrumentIndex()`: refuse an unavailable Instrument folder

**modify** lines 35953–35956. Anchor (current text, lines 35953–35956):

```c
    if (type >= INSTRUMENT_TYPE_UNKNOWN ||
        !instrumentManager_storageDirectory(type) ||
        status == FS_STATUS_BUSY)
        return false;
```

Replace with:

```c
    /*
     * S107 P3 (D7): an Instrument folder boot could not make (or no card) is
     * never read; Menu shows its `-init-` row from
     * filesystem_publishUnavailableInstrumentIndex() instead. Refusing here,
     * before the cache is cleared, leaves that published index intact.
     */
    if (type >= INSTRUMENT_TYPE_UNKNOWN ||
        !instrumentManager_storageDirectory(type) ||
        !filesystem_instrumentLibraryAvailable(type) ||
        status == FS_STATUS_BUSY)
        return false;
```

#### FS-24 (C3) — `filesystem_requestReloadLibraryIndex()`: refuse an unavailable library

**modify** lines 35987–35991. Anchor (current text, lines 35987–35991):

```c
    if (status == FS_STATUS_BUSY)
        return false;

    if (kind == FS_LIBRARY_INDEX_KIT)
        cache_kind = FS_NAME_CACHE_KIT;
```

Replace with:

```c
    /*
     * S107 P3 (D7): a library boot could not make (or no card) has no index
     * to read; Menu shows it as an empty list
     * (filesystem_publishUnavailableLibraryIndex()). Refused before the cache
     * is touched, so that published index stays resident.
     */
    if (status == FS_STATUS_BUSY || !filesystem_libraryAvailable(kind))
        return false;

    if (kind == FS_LIBRARY_INDEX_KIT)
        cache_kind = FS_NAME_CACHE_KIT;
```

#### FS-25 (C3) — `filesystem_requestSaveInstrumentMode()`: refuse an unavailable Instrument folder

**modify** lines 36444–36447. Anchor (current text, lines 36444–36447):

```c
    if (!instrument ||
        source_slot >= STORAGE_KIT_SLOT_COUNT ||
        instrument->type >= INSTRUMENT_TYPE_UNKNOWN)
        return false;
```

Replace with:

```c
    /* S107 P3 (D7): no Instrument Save (normal or Morph) into a type folder
     * boot could not make, or without a card. */
    if (!instrument ||
        source_slot >= STORAGE_KIT_SLOT_COUNT ||
        instrument->type >= INSTRUMENT_TYPE_UNKNOWN ||
        !filesystem_instrumentLibraryAvailable(instrument->type))
        return false;
```

#### FS-26 (C5) — `filesystem_residentInstrumentName()`: `-init-` without a card, and for a nameless `i` row

**add** after line 36926 (anchor lines 36926–36931; nothing is deleted). Anchor (current text):

```c
    row = filesystem_residentInstrumentRow(scene_index, instrument_slot);
    if (hcnames_mirror_valid != FS_HCNAMES_MIRROR_VALID ||
        row >= FS_RESIDENT_NAMES_ROW_COUNT ||
        filesystem_residentNameIsBlank(hcnames_name_mirror[row])) {
        return "Empty   ";
    }
```

Becomes (anchor kept whole, new text added):

```c
    row = filesystem_residentInstrumentRow(scene_index, instrument_slot);
    /*
     * `-init-` names (S107 P3, D6/D8).
     *
     * What:       returns FS_INSTRUMENT_INIT_NAME (1) for every resident
     *             Instrument row while no card is mounted, and (2) with a card,
     *             for a row whose source is `i` and that has no name of its own
     *             (the mirror is not VALID, or its row is blank).
     * Why:        (1) without a card nothing loads a file, so every slot holds
     *             a reset image (scene_initAll(), `-init-` commits, copies of
     *             them): `-init-` is the true name of each, and no RAM mirror
     *             is needed (D8). (2) Scene 1's boot seed and a fresh card's
     *             blank register carry the token but no name. A named row keeps
     *             its name: the `-init-` commit writes FS_INSTRUMENT_INIT_NAME
     *             through the identity row, and a `kit` undo restores the
     *             original name there.
     * Accessors:  menu_residentNameScratchLoaded(),
     *             menu_requestResidentNameScratch() (the identity rows the
     *             Instrument / Kit menus show), Scene Save member names.
     */
    if (row < FS_RESIDENT_NAMES_ROW_COUNT &&
        (!filesystem_cardMounted() ||
         (filesystem_residentSource(row) ==
              FS_RESIDENT_SOURCE_INSTRUMENT_INIT &&
          (hcnames_mirror_valid != FS_HCNAMES_MIRROR_VALID ||
           filesystem_residentNameIsBlank(hcnames_name_mirror[row]))))) {
        return FS_INSTRUMENT_INIT_NAME;
    }
    if (hcnames_mirror_valid != FS_HCNAMES_MIRROR_VALID ||
        row >= FS_RESIDENT_NAMES_ROW_COUNT ||
        filesystem_residentNameIsBlank(hcnames_name_mirror[row])) {
        return "Empty   ";
    }
```


---

## 5. Preset (C5, C6)

`preset_initInstrumentForScenes()` and the multi-Scene `@` fix (F3).

### `Core/Bank/Scene/Preset/presetManager.h`

#### PMH-1 (C6) — declare `preset_initInstrumentForScenes()`

**add** after line 384 (anchor lines 382–384; nothing is deleted). Anchor (current text):

```c
uint8_t preset_restoreInstrumentMorphSnapshot(uint8_t destination_scene,
                                              uint8_t destination_slot,
                                              instrument_type_t type);
```

Becomes (anchor kept whole, new text added):

```c
uint8_t preset_restoreInstrumentMorphSnapshot(uint8_t destination_scene,
                                              uint8_t destination_slot,
                                              instrument_type_t type);
/*
 * Commit `-init-` into one voice slot of a set of Scenes (S107 P3).
 *
 * Inputs: the Menu's Load Scene mask, voice slot 0..5 and the type shown in
 * the Instrument Load browser. Output: 1 when instrumentManager_resetSlot()'s
 * image of `type` is committed to the slot of every valid masked Scene
 * through the same path as a file load (modulation owners cleared, Scenes
 * made present, runtime rebound, whole-Instrument AutoSave mark) and the rows
 * carry source `i` and the name `-init-`; 0 with nothing changed for an
 * invalid slot/type, an empty mask or a Preset operation in flight. No SD
 * access. The caller drives preset_tickInstrumentApply() until it returns 0.
 * Caller: menu_instrumentLoadCommitInit().
 */
uint8_t preset_initInstrumentForScenes(uint16_t destination_scene_mask,
                                       uint8_t destination_slot,
                                       instrument_type_t type);
```


### `Core/Bank/Scene/Preset/presetManager.c`

#### PM-1 (C5) — `preset_startInstrumentApply()`: stage `@` on every Scene of the committed mask

**add** after line 2845 (anchor lines 2843–2846; nothing is deleted). Anchor (current text):

```c
    preset_startInstrumentApplyImage(staged, destination_mask, slot, slot,
                                     (instrument_type_t)pm_instrument_request_type,
                                     mark_autosave_whole_instrument);
}
```

Becomes (anchor kept whole, new text added):

```c
    preset_startInstrumentApplyImage(staged, destination_mask, slot, slot,
                                     (instrument_type_t)pm_instrument_request_type,
                                     mark_autosave_whole_instrument);
    /*
     * Every committed Scene now holds the loaded file (S107 P3).
     *
     * What:       stages INSTRUMENT_DIRECT (`@`) with the refreshed witness on
     *             the slot's Instrument row in every Scene of the committed
     *             mask; the loader already staged it on the request Scene.
     * Why:        filesystem_loadInstrument_tick() knows only the request
     *             Scene, so the other Scenes of a multi-Scene load kept their
     *             old source. Over a `-init-` slot that old source is `i`,
     *             which the next boot without an AutoSave record would rebuild
     *             as a reset Instrument instead of the file, and which shows
     *             `-init-` without a card name.
     * Guard:      only when the stage matched the request type, i.e. when
     *             preset_startInstrumentApplyImage() committed it.
     * Affiliates: filesystem_publishInstrumentSource(),
     *             preset_initInstrumentForScenes() (the `i` twin).
     */
    if (staged &&
        staged->type == (instrument_type_t)pm_instrument_request_type)
        (void)filesystem_publishInstrumentSource(
            destination_mask, slot, FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT);
}
```

#### PM-2 (C6) — `preset_initInstrumentForScenes()`

**add** before line 3029 (anchor lines 3029–3032; nothing is deleted). Anchor (current text):

```c
uint8_t preset_restoreInstrumentMorphSnapshot(uint8_t destination_scene,
                                              uint8_t destination_slot,
                                              instrument_type_t type)
{
```

Becomes (anchor kept whole, new text added):

```c
uint8_t preset_initInstrumentForScenes(uint16_t destination_scene_mask,
                                       uint8_t destination_slot,
                                       instrument_type_t type)
{
    /*
     * One staged slot on the foreground stack (196 B), as
     * preset_restoreInstrumentSnapshot(): preset_startInstrumentApplyImage()
     * copies it into every destination Scene before returning.
     */
    kit_instrument_slot_t staged;
    uint16_t valid_mask = 0u;
    uint8_t scene_index;

    /*
     * Commit `-init-`: a reset Instrument of `type` (S107 P3, D5; contract in
     * presetManager.h).
     *
     * What:       stages instrumentManager_resetSlot(type) (every value 0
     *             except the LFO voice `self` and the target selectors off;
     *             for Colloid / Alkaline and their Advanced members also the
     *             S107 P2 effect seed) and commits it to the slot of every
     *             valid Scene in the mask through
     *             preset_startInstrumentApplyImage() with the whole-Instrument
     *             AutoSave mark: modulation owners cleared, image set, Scenes
     *             made present (non-empty), runtime rebound, AutoSave-marked.
     *             Then stages `i` and the `-init-` name
     *             (filesystem_publishInstrumentSource()).
     * Why:        the Load browser offers `-init-` when a type has no file, and
     *             without a card. It is the one way a slot's type changes
     *             without a file (the user's exception to S093 P4 F1). No SD
     *             access, so it runs with or without a card.
     * Undo:       pm_kit_request_scene_mask becomes this mask, so the `kit`
     *             row's preset_restoreInstrumentSnapshot() restores the same
     *             Scenes, as after a file load.
     * Refused:    (0, nothing changed) for an invalid slot or type, an empty
     *             valid mask, or a Preset operation in flight. The Advanced cap
     *             is the Menu's type list (menu_instrumentTypeSelectableForMask()).
     * Inputs:     Scene mask (bits 0..15; Scene 17 is never a destination),
     *             voice slot 0..5, type.
     * Output:     1 when committed; the caller drives
     *             preset_tickInstrumentApply() until it returns 0.
     * Caller:     menu_instrumentLoadCommitInit().
     */
    if (destination_slot >= INSTRUMENT_SLOT_COUNT ||
        type >= INSTRUMENT_TYPE_UNKNOWN ||
        pm_status != PRESET_IDLE)
        return 0u;
    for (scene_index = 0u; scene_index < SCENE_COUNT && scene_index < 16u;
         scene_index++) {
        if ((destination_scene_mask & (uint16_t)(1u << scene_index)) != 0u &&
            scene_instrumentSlotConst(scene_index, destination_slot))
            valid_mask = (uint16_t)(valid_mask | (uint16_t)(1u << scene_index));
    }
    if (valid_mask == 0u)
        return 0u;
    instrumentManager_resetSlot(&staged, type);
    pm_kit_request_scene_mask = valid_mask;
    preset_startInstrumentApplyImage(&staged, valid_mask, destination_slot,
                                     destination_slot, type, 1u);
    (void)filesystem_publishInstrumentSource(
        valid_mask, destination_slot, FS_RESIDENT_SOURCE_INSTRUMENT_INIT);
    return 1u;
}

uint8_t preset_restoreInstrumentMorphSnapshot(uint8_t destination_scene,
                                              uint8_t destination_slot,
                                              instrument_type_t type)
{
```


---

## 6. Menu (C7)

The `-init-` row (count, render, commit, `chg`, Morph and Save exclusion), empty lists
without a request, the synchronous no-card name fill, the command refusals, and D10.

### `Core/Menu/menu.c`

#### MN-1 (C7 (D10)) — the one-retry bit for a "DONE but not loaded" Instrument index read

**add** after line 1922 (anchor lines 1922; nothing is deleted). Anchor (current text):

```c
#define MENU_BANK_COPY_PEEK    0x08u
```

Becomes (anchor kept whole, new text added):

```c
#define MENU_BANK_COPY_PEEK    0x08u
/*
 * One retry of a "DONE but not loaded" Instrument index read (S107 P3, D10).
 *
 * What:       set when menu_instrumentIndexLoadComplete() retries a read
 *             that ended DONE while the cache did not hold the selected type;
 *             a second such completion while it is set shows the filesystem
 *             error overlay and releases the page.
 * Why:        that branch re-requested the same index with no bound; a state
 *             that repeats it looped the Menu (requests back to back, the
 *             display frozen on its last frame): S107 P3 plan §1.2(a).
 * Storage:    a spare bit of menu_bankUiFlags (the Load/Save page's UI flag
 *             byte; bits 0x01..0x08 are the Bank flags), so no RAM is added.
 * Cleared:    by menu_instrumentIndexReady() (an index is resident), by every
 *             type step (menu_instrumentLoadStepType(): a new type is a new
 *             request), and when the overlay is shown.
 */
#define MENU_LS_INSTRUMENT_INDEX_RETRIED 0x10u
```

#### MN-2 (C7) — `menu_loadSaveLibraryRefused()` (after `menu_showFilesystemErrorOverlay()`)

**add** before line 8327 (anchor lines 8327–8328; nothing is deleted). Anchor (current text):

```c
static void menu_loadCommandFinalIndexComplete(void)
{
```

Becomes (anchor kept whole, new text added):

```c
/*
 * Refuse a Load/Save command whose library is not available (S107 P3, D7).
 *
 * What:       for the type on the Load/Save page, tests the library it needs:
 *             Kit / KitMrp the Kit library; Scene, Bank and Pattern their own;
 *             every other type (Samples, Settings, the retired test types)
 *             a mounted card. When it is not available, loads the error code
 *             (filesystem_setLibraryUnavailableError(): "NoSD" or "NoDir") and
 *             shows the error overlay, then returns 1; otherwise returns 0 and
 *             does nothing.
 * Why:        without a card, or with a library boot could not make, a Save,
 *             a Samples install or a Load command must fail at once and
 *             visibly, never start an SD operation and never wait (D7). The
 *             Samples check comes before menu_loadSamplesModal()'s one-second
 *             audio suspend.
 * Caller:     the OK branch of menu_handleLoadSaveMenu(), before its Save and
 *             Load switches.
 * Affiliates: filesystem_libraryAvailable(), filesystem_cardMounted(),
 *             menu_loadSaveSlotIndexKind(), menu_showFilesystemErrorOverlay().
 */
static uint8_t menu_loadSaveLibraryRefused(void)
{
    uint8_t what = menu_saveOptions.what;
    fs_library_index_kind_t kind;
    uint8_t available;

    if (what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH)
        available = filesystem_libraryAvailable(FS_LIBRARY_INDEX_KIT);
    else if (menu_loadSaveSlotIndexKind(what, &kind))
        available = filesystem_libraryAvailable(kind);
    else
        available = filesystem_cardMounted();
    if (available)
        return 0u;
    filesystem_setLibraryUnavailableError();
    menu_showFilesystemErrorOverlay();
    return 1u;
}

static void menu_loadCommandFinalIndexComplete(void)
{
```

#### MN-3 (C7) — `menu_requestCurrentLoadSaveSelection()`: publish an unavailable library as an empty index

**add** before line 8509 (anchor lines 8509–8513; nothing is deleted). Anchor (current text):

```c
    if ((what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH) &&
        !filesystem_libraryNameCacheLoaded(FS_LIBRARY_INDEX_KIT)) {
        menu_requestLibraryIndexLoad(what);
        return;
    }
```

Becomes (anchor kept whole, new text added):

```c
    /*
     * An unavailable library is an empty list (S107 P3, D7).
     *
     * What:       for Kit / KitMrp / Scene / Bank / Pattern, when the library
     *             is not available (no card, or a folder boot could not make)
     *             the shared cache becomes an empty index of it
     *             (filesystem_publishUnavailableLibraryIndex()), so the
     *             "index resident" tests below pass and the page shows Empty
     *             slots with no request, no `...` and no input lock. An
     *             available library is untouched (the call returns 0).
     * Why:        the index request would be refused (filesystem_start()'s
     *             mount test, filesystem_requestReloadLibraryIndex()'s library
     *             test) and deferred again on every pass.
     */
    if (what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH) {
        (void)filesystem_publishUnavailableLibraryIndex(FS_LIBRARY_INDEX_KIT);
    } else {
        fs_library_index_kind_t unavailable_kind;

        if (menu_loadSaveSlotIndexKind(what, &unavailable_kind))
            (void)filesystem_publishUnavailableLibraryIndex(unavailable_kind);
    }
    if ((what == SAVE_TYPE_KIT || what == SAVE_TYPE_KIT_MORPH) &&
        !filesystem_libraryNameCacheLoaded(FS_LIBRARY_INDEX_KIT)) {
        menu_requestLibraryIndexLoad(what);
        return;
    }
```

#### MN-4 (C7 (D10)) — `menu_instrumentIndexReady()`: clear the retry bit

**add** after line 8680 (anchor lines 8679–8681; nothing is deleted). Anchor (current text):

```c
static void menu_instrumentIndexReady(void)
{
    menu_instrumentLoadClampIndex();
```

Becomes (anchor kept whole, new text added):

```c
static void menu_instrumentIndexReady(void)
{
    /* S107 P3 (D10): an index is resident; a later failure starts a new
     * one-retry bound. */
    menu_bankUiFlags = (uint8_t)(menu_bankUiFlags &
                                 (uint8_t)~MENU_LS_INSTRUMENT_INDEX_RETRIED);
    menu_instrumentLoadClampIndex();
```

#### MN-5 (C7 (D10)) — `menu_instrumentIndexLoadComplete()`: retry "DONE but not loaded" once, then the overlay

**modify** lines 8804–8811. Anchor (current text, lines 8804–8811):

```c
    if (!filesystem_instrumentNameCacheLoaded(menu_instrumentLoadType)) {
        filesystem_clearNameCache();
        menu_storageBusy = 0u;
        menu_deferSelectionRequest = 1u;
        return;
    }
    menu_instrumentIndexReady();
}
```

Replace with:

```c
    if (!filesystem_instrumentNameCacheLoaded(menu_instrumentLoadType)) {
        filesystem_clearNameCache();
        menu_storageBusy = 0u;
        /*
         * Bound the retry to one (S107 P3, D10).
         *
         * What:       the first such completion arms the retry and sets
         *             MENU_LS_INSTRUMENT_INDEX_RETRIED; a second one with the
         *             bit still set (no type step and no resident index in
         *             between) shows the filesystem error overlay, cancels the
         *             retry and releases the page.
         * Why:        if the state that produces this completion repeats, the
         *             unbounded retry re-requested the same index for ever:
         *             SD requests back to back, input locked, the display
         *             frozen (plan §1.2(a), "locks up in the menu"). A type
         *             step clears the bit, so a user stepping through types
         *             while reads land is never shown an error.
         */
        if ((menu_bankUiFlags & MENU_LS_INSTRUMENT_INDEX_RETRIED) != 0u) {
            menu_bankUiFlags = (uint8_t)(menu_bankUiFlags &
                (uint8_t)~MENU_LS_INSTRUMENT_INDEX_RETRIED);
            menu_deferSelectionRequest = 0u;
            menu_showFilesystemErrorOverlay();
            return;
        }
        menu_bankUiFlags = (uint8_t)(menu_bankUiFlags |
                                     MENU_LS_INSTRUMENT_INDEX_RETRIED);
        menu_deferSelectionRequest = 1u;
        return;
    }
    menu_instrumentIndexReady();
}
```

#### MN-6 (C7) — `menu_requestResidentNameScratch()`: fill the seven names synchronously without a card

**modify** lines 9232–9233. Anchor (current text, lines 9232–9233):

```c
    if (scene == SCENE_BACKGROUND_INDEX && scene_backgroundExists()) {
        uint8_t slot;
```

Replace with:

```c
    /*
     * Without a card the same synchronous fill serves every resident Scene
     * (S107 P3, D7).
     *
     * What:       when no card is mounted, a resident Scene (0..15) takes the
     *             branch below too: the Kit row from filesystem_residentKitName()
     *             (`Empty`) and the six Instrument rows from
     *             filesystem_residentInstrumentName() (`-init-` without a
     *             card), with no HCNAMES read.
     * Why:        the read cannot run without a card (filesystem_start()
     *             refuses it), and its refusal deferred the Kit / Instrument
     *             entry on every pass. With no card no dirty name rows exist
     *             (menu_requestAppliedInstrumentNameUpdate()), so the flush
     *             step below never writes.
     */
    if ((scene == SCENE_BACKGROUND_INDEX && scene_backgroundExists()) ||
        (scene < 16u && !filesystem_cardMounted())) {
        uint8_t slot;
```

#### MN-7 (C7) — `menu_requestAppliedInstrumentNameUpdate()`: no deferred HCNAMES rows without a card

**add** after line 9393 (anchor lines 9391–9394; nothing is deleted). Anchor (current text):

```c
    if (!menu_instrumentLoadActive || menu_instrumentLoadMorphMode ||
        menu_instrumentLoadSource != MENU_INSTRUMENT_SOURCE_POOL)
        return 0u;
    scene_mask = menu_kitLoadSceneMask;
```

Becomes (anchor kept whole, new text added):

```c
    if (!menu_instrumentLoadActive || menu_instrumentLoadMorphMode ||
        menu_instrumentLoadSource != MENU_INSTRUMENT_SOURCE_POOL)
        return 0u;
    /*
     * S107 P3 (D7): without a card no HCNAMES write can ever run, so a
     * committed `-init-` (the only pool commit possible there) marks no Scene
     * dirty: the session ends clean and nothing is retried. Its name comes
     * from filesystem_residentInstrumentName() (`-init-` without a card).
     */
    if (!filesystem_cardMounted())
        return 0u;
    scene_mask = menu_kitLoadSceneMask;
```

#### MN-8 (C7) — `menu_requestInstrumentIndexLoad()`: an unavailable Instrument folder is a resident empty index

**modify** lines 9716–9719. Anchor (current text, lines 9716–9719):

```c
    if (filesystem_instrumentNameCacheLoaded(type)) {
        menu_instrumentIndexReady();
        return;
    }
```

Replace with:

```c
    /*
     * S107 P3 (D7): an Instrument folder that is not available (no card, or a
     * folder boot could not make) is published as an empty index of the type
     * (filesystem_publishUnavailableInstrumentIndex()) and taken through the
     * same cache hit, so the browser shows only `-init-` with no request.
     */
    if (filesystem_publishUnavailableInstrumentIndex(type) ||
        filesystem_instrumentNameCacheLoaded(type)) {
        menu_instrumentIndexReady();
        return;
    }
```

#### MN-9 (C7) — `menu_requestKitEntryNames()`: publish an unavailable Kit library before Branch B

**add** before line 9826 (anchor lines 9826–9827; nothing is deleted). Anchor (current text):

```c
    if (filesystem_libraryNameCacheLoaded(FS_LIBRARY_INDEX_KIT)) {
        /* Branch B: the existing shared cache is already a Kit index. */
```

Becomes (anchor kept whole, new text added):

```c
    /*
     * S107 P3 (D7): an unavailable Kit library is an empty index, served by
     * Branch B with no request. The name-scratch step above may have disposed
     * the cache (a clean session boundary), so it is published here again.
     */
    (void)filesystem_publishUnavailableLibraryIndex(FS_LIBRARY_INDEX_KIT);
    if (filesystem_libraryNameCacheLoaded(FS_LIBRARY_INDEX_KIT)) {
        /* Branch B: the existing shared cache is already a Kit index. */
```

#### MN-10 (C7) — the `-init-` row helpers and its commit (before `menu_instrumentLoadRequestSelection()`)

**add** before line 10543 (anchor lines 10543–10545; nothing is deleted). Anchor (current text):

```c
static void menu_instrumentLoadRequestSelection(void)
{
    uint16_t count;
```

Becomes (anchor kept whole, new text added):

```c
/*
 * The `-init-` row of the Instrument Load browser (S107 P3, D4/D5).
 *
 * menu_instrumentInitRowOffered(): nonzero when the nested browser is a Load
 * (not Save, not InstrumentMrp) and the type's Load list has no file
 * (filesystem_instrumentLibraryEmpty(): no card, a folder boot could not
 * make, or a complete empty index). `-init-` is then the one row, number 000.
 * A type with files shows only its files. InstrumentMrp is excluded because
 * it loads a file into the Morph endpoint of the same type; `-init-` is a
 * type change, not an endpoint.
 *
 * menu_instrumentRowCount(): the row-count rule, kept pure for the host law
 * LI-ROW: the files, or 1 when there are none and the row is offered.
 *
 * menu_instrumentLoadRowCount(): that rule for a type, used by the renderer
 * and the lower-row encoder in place of filesystem_instrumentCount().
 *
 * menu_copyInstrumentRowName(): row `index` of the type's list: `-init-` for
 * the offered row, else the file stem (filesystem_copyInstrumentDisplayName()).
 * Used by the pool row and the `chg` row (which names the row a commit
 * loads).
 */
static uint8_t menu_instrumentInitRowOffered(instrument_type_t type)
{
    return (uint8_t)(menu_instrumentLoadActive &&
                     !menu_instrumentSaveMode &&
                     !menu_instrumentLoadMorphMode &&
                     filesystem_instrumentLibraryEmpty(type));
}

static uint16_t menu_instrumentRowCount(uint16_t files, uint8_t init_offered)
{
    return (files == 0u && init_offered) ? 1u : files;
}

static uint16_t menu_instrumentLoadRowCount(instrument_type_t type)
{
    return menu_instrumentRowCount(filesystem_instrumentCount(type),
                                   menu_instrumentInitRowOffered(type));
}

static void menu_copyInstrumentRowName(char destination[9],
                                       instrument_type_t type,
                                       uint16_t index)
{
    if (index == 0u && filesystem_instrumentCount(type) == 0u &&
        menu_instrumentInitRowOffered(type)) {
        memcpy(destination, FS_INSTRUMENT_INIT_NAME, 8u);
        destination[8] = '\0';
        return;
    }
    filesystem_copyInstrumentDisplayName(destination, type, index);
}

/*
 * Commit the `-init-` row (S107 P3, D5).
 *
 * What:       commits preset_initInstrumentForScenes() for the browsed type
 *             into the voice slot of every Scene in the Load mask, then holds
 *             input through the bounded runtime apply exactly as a pool load
 *             does (menu_startInstrumentApply()); menu_tickInstrumentApply()
 *             releases it, marks the Scenes' names dirty (card only), and
 *             menu_finishInstrumentApplySession() ends the `kit` row if the
 *             type changed (Q18).
 * Why:        the commit has no filesystem operation, so it has no Preset
 *             completion; it runs from the selection request like the RAM
 *             `kit` restore (menu_restoreInstrumentLoadTemp()), with the same
 *             idle checks: an apply worker still busy defers it to the retry
 *             in menu_pollPresetStatus().
 * Outputs:    menu_instrumentKitRestorePending (the slot now differs from the
 *             `kit` snapshot), the apply-session state, menu_storageBusy.
 * Caller:     menu_instrumentLoadRequestSelection() (the encoder landing on
 *             the row, a `chg` commit, the deferred retry).
 */
static void menu_instrumentLoadCommitInit(void)
{
    if (menu_instrumentApplyActive || menu_soundApplyActive ||
        !preset_applyWorkersIdle()) {
        menu_deferSelectionRequest = 1u;
        return;
    }
    if (!preset_initInstrumentForScenes(menu_kitLoadSceneMask,
                                        menu_instrumentLoadSlot,
                                        menu_instrumentLoadType))
        return;
    menu_instrumentKitRestorePending = 1u;
    menu_selectionGenerationSnapshot = menu_selectionGeneration;
    menu_instrumentApplyActive = 1u;
    menu_instrumentApplySlot = menu_instrumentLoadSlot;
    menu_storageBusy = 1u;
    /* The committed image can change the slot's layout (S072 Step 10 F5). */
    bank_revalidateVoiceEditMasks();
    menu_refreshLoadSceneLeds();
}

static void menu_instrumentLoadRequestSelection(void)
{
    uint16_t count;
```

#### MN-11 (C7) — `menu_instrumentLoadRequestSelection()`: an empty list commits `-init-`

**modify** lines 10571–10574. Anchor (current text, lines 10571–10574):

```c
    count = filesystem_instrumentCount(menu_instrumentLoadType);
    if (count == 0u)
        return;
    index = menu_instrumentLoadIndex[menu_instrumentLoadType];
```

Replace with:

```c
    count = filesystem_instrumentCount(menu_instrumentLoadType);
    if (count == 0u) {
        /*
         * S107 P3 (D5): a type with no file commits its `-init-` row instead
         * of doing nothing, so a `chg` to an empty type, or the cursor landing
         * on `-init-`, is committed. InstrumentMrp and Save are not offered
         * the row (menu_instrumentInitRowOffered()) and keep returning here.
         */
        if (menu_instrumentInitRowOffered(menu_instrumentLoadType))
            menu_instrumentLoadCommitInit();
        return;
    }
    index = menu_instrumentLoadIndex[menu_instrumentLoadType];
```

#### MN-12 (C7 (D10)) — `menu_instrumentLoadStepType()`: a type step clears the retry bit

**add** after line 10752 (anchor lines 10750–10752; nothing is deleted). Anchor (current text):

```c
    /* S090 item 7: the type before this step, to tell a real type change
     * (which disposes a running index read) from a Morph toggle. */
    instrument_type_t previous_type = menu_instrumentLoadType;
```

Becomes (anchor kept whole, new text added):

```c
    /* S090 item 7: the type before this step, to tell a real type change
     * (which disposes a running index read) from a Morph toggle. */
    instrument_type_t previous_type = menu_instrumentLoadType;

    /* S107 P3 (D10): a user type step is a new request; the one-retry bound
     * of menu_instrumentIndexLoadComplete() starts again. */
    menu_bankUiFlags = (uint8_t)(menu_bankUiFlags &
                                 (uint8_t)~MENU_LS_INSTRUMENT_INDEX_RETRIED);
```

#### MN-13 (C7) — `menu_instrumentSaveRequestSelection()`: refuse an unavailable Instrument folder with the overlay

**add** before line 10903 (anchor lines 10903–10904; nothing is deleted). Anchor (current text):

```c
    accepted = menu_instrumentLoadMorphMode
        ? preset_saveInstrumentMorph(menu_instrumentLoadScene,
```

Becomes (anchor kept whole, new text added):

```c
    /*
     * S107 P3 (D7): no Instrument Save without a card or into a type folder
     * boot could not make. The click's edit toggle is restored and the error
     * overlay names the cause ("NoSD" / "NoDir"); no press is held for replay
     * (it would be refused again). The type is the source slot's own.
     */
    {
        const kit_instrument_slot_t *source_slot = scene_instrumentSlotConst(
            menu_instrumentLoadScene, menu_instrumentLoadSlot);

        if (!source_slot ||
            !filesystem_instrumentLibraryAvailable(source_slot->type)) {
            menu_loadSaveDropClick(MENU_LS_CLICK_REFUSED);
            filesystem_setLibraryUnavailableError();
            menu_showFilesystemErrorOverlay();
            return;
        }
    }
    accepted = menu_instrumentLoadMorphMode
        ? preset_saveInstrumentMorph(menu_instrumentLoadScene,
```

#### MN-14 (C7) — Instrument browser render: the row count includes `-init-`

**modify** lines 14763–14765. Anchor (current text, lines 14763–14765):

```c
        count = filesystem_instrumentCount(menu_instrumentLoadShownType);
        if (count == 0u && menu_storageBusy)
            count = MENU_INSTRUMENT_PROVISIONAL_COUNT;
```

Replace with:

```c
        /* S107 P3: the offered `-init-` row counts (menu_instrumentLoadRowCount()),
         * so it stays on screen through its own commit's apply. */
        count = menu_instrumentLoadRowCount(menu_instrumentLoadShownType);
        if (count == 0u && menu_storageBusy)
            count = MENU_INSTRUMENT_PROVISIONAL_COUNT;
```

#### MN-15 (C7) — Instrument browser render: the `chg` row names `-init-` for an empty type

**modify** lines 14820–14821. Anchor (current text, lines 14820–14821):

```c
            filesystem_copyInstrumentDisplayName(first_name,
                                                  menu_instrumentLoadType, 0u);
```

Replace with:

```c
            /* S107 P3: row 000 of an empty type is `-init-`. */
            menu_copyInstrumentRowName(first_name, menu_instrumentLoadType, 0u);
```

#### MN-16 (C7) — Instrument browser render: the pool row shows `-init-`

**modify** lines 14861–14863. Anchor (current text, lines 14861–14863):

```c
            filesystem_copyInstrumentDisplayName(pool_display_name,
                                                  menu_instrumentLoadShownType,
                                                  index);
```

Replace with:

```c
            /* S107 P3: row 000 of an empty type is `-init-`. */
            menu_copyInstrumentRowName(pool_display_name,
                                       menu_instrumentLoadShownType,
                                       index);
```

#### MN-17 (C7) — lower-row encoder: the row count includes `-init-`

**modify** lines 17463–17464. Anchor (current text, lines 17463–17464):

```c
                uint16_t cached_count = filesystem_instrumentCount(
                    menu_instrumentLoadType);
```

Replace with:

```c
                /* S107 P3: with the `-init-` row the empty type has one row,
                 * so `chg` turns, the `kit` crossing and the landing on 000
                 * work as for a type with files. */
                uint16_t cached_count = menu_instrumentLoadRowCount(
                    menu_instrumentLoadType);
```

#### MN-18 (C7) — Load/Save OK: refuse a command whose library is unavailable

**modify** lines 17701–17704. Anchor (current text, lines 17701–17704):

```c
            if (menu_activePage == SAVE_PAGE) {
                switch (menu_saveOptions.what) {
                case SAVE_TYPE_FILE:
                    if (preset_saveTestFile(menu_currentTestName()))
```

Replace with:

```c
            /*
             * S107 P3 (D7): a command whose library is unavailable (no card,
             * or a folder boot could not make) shows the error overlay at
             * once (menu_loadSaveLibraryRefused()) and starts nothing.
             * commandAccepted 2 means neither accepted nor held for replay.
             */
            if (menu_loadSaveLibraryRefused()) {
                menu_loadSaveDropClick(MENU_LS_CLICK_REFUSED);
                commandAccepted = 2u;
            } else if (menu_activePage == SAVE_PAGE) {
                switch (menu_saveOptions.what) {
                case SAVE_TYPE_FILE:
                    if (preset_saveTestFile(menu_currentTestName()))
```


---

## 7. Boot: `main.c` (C2)

### `main.c`

#### MC-1 (C2) — boot: the library-folder step after the tail trim

**add** after line 886 (anchor lines 884–886; nothing is deleted). Anchor (current text):

```c
            (void)filesystem_trimDirectoryTailsBlocking();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;
```

Becomes (anchor kept whole, new text added):

```c
            (void)filesystem_trimDirectoryTailsBlocking();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;

            /*
             * Make the library folders before anything reads them (S107 P3).
             *
             * What: creates /Bank, /Kit, /Scene, /Pattern, /Instrument and
             * every Instrument family root's folder that is missing, and
             * records which libraries are usable
             * (filesystem_ensureLibraryFoldersBlocking()). It only ever adds
             * a missing directory: nothing existing is deleted, renamed,
             * truncated or written inside; a same-name file refuses.
             * Why: a missing folder used to be found by the first browse, which
             * then ran the recovery chain under the Menu's input lock (S107 P3
             * plan §1). Here, after the trim (the trim stays the first
             * directory reader) and before settings, every scan, index and load
             * below sees the folders. A library that could not be made is
             * unavailable for the session; boot carries on. A deadline expiry
             * takes the common timeout path like the other pre-audio steps.
             * Affiliates: filesystem_libraryAvailable(), Menu's empty-list and
             * refusal paths.
             */
            (void)filesystem_ensureLibraryFoldersBlocking();
            if (filesystem_bootLoggingTimedOut())
                goto boot_filesystem_timeout;
```

#### MC-2 (C2 (D8)) — boot: a card that restores nothing names Scene 1 `-init-`

**modify** lines 1363–1367. Anchor (current text, lines 1363–1367):

```c
                        filesystem_ack();
                        preset_loadFirstAvailableSceneOrKit();
                    }
                }
            }
```

Replace with:

```c
                        filesystem_ack();
                        /*
                         * S107 P3 (D8): no Bank, no winner, no Scene and no
                         * Kit restored anything, so Scene 1 keeps
                         * scene_initAll()'s reset Drum x3, Snare, Cymbal,
                         * HiHat. Their rows get source `i`
                         * (filesystem_seedInitInstrumentNames()) and read
                         * `-init-`, not `Empty`. RAM only; the next HCNAMES
                         * write publishes them.
                         */
                        if (!preset_loadFirstAvailableSceneOrKit())
                            filesystem_seedInitInstrumentNames();
                    }
                }
            }
```

#### MC-3 (C2 (D7, D8)) — boot: document the no-card branch

**modify** lines 1481–1483. Anchor (current text, lines 1481–1483):

```c
        } else {
            /* SD card not detected — menu_init already ran above */
        }
```

Replace with:

```c
        } else {
            /* SD card not detected — menu_init already ran above */
            /*
             * No-card operation (S107 P3, D7/D8). Nothing to call here:
             * - no library is available and filesystem_cardMounted() is 0
             *   (fs_library_ready stays 0), so filesystem_start() refuses every
             *   operation and the Menu shows Bank / Kit / Scene / Pattern Load
             *   empty, offers only `-init-` for every Instrument type, and
             *   refuses Save and Samples with the error overlay;
             * - AutoSave, settings and MIDI Learn writes stay off (their gates
             *   open only in the card branch above);
             * - Scene 1 is scene_initAll()'s Drum x3, Snare, Cymbal, HiHat, all
             *   reset, and every Instrument row reads `-init-`
             *   (filesystem_residentInstrumentName()).
             */
        }
```


---

## 8. Host laws (C8)

### `tools/dsp_test/Makefile`

#### MK-1 (C8) — `.PHONY`: add `library_init`

**modify** lines 82–83. Anchor (current text, lines 82–83):

```make
        gen_arp host_metadata storage_family
all:```

Replace with:

```make
        gen_arp host_metadata storage_family library_init
all:```

#### MK-2 (C8) — `all`: add `library_init`

**modify** lines 90–91. Anchor (current text, lines 90–91):

```make
     gen_arp host_metadata storage_family

```

Replace with:

```make
     gen_arp host_metadata storage_family library_init

```

#### MK-3 (C8) — the `library_init` target, before `space_cpu_check`

**add** before line 3010 (anchor lines 3010–3011; nothing is deleted). Anchor (current text):

```make
# S095 P1 (§S18): the Space types' instructions per frame (space_cpu.py).
space_cpu_check:
```

Becomes (anchor kept whole, new text added):

```make
# S107 P3: the `-init-` Instrument source and the Load browser's `-init-`
# row, laws LI-* in modules/library_init.c. The firmware text under test is
# extracted whole: the HCNAMES source macros (filesystem.h), the row-class
# macros, the validator, parser, resolver and line formatter (filesystem.c),
# and the browser row-count rule (menu.c). Breaks: the parser without its
# `i` branch (LI-TOK must fail); the resolver without INSTRUMENT_INIT in its
# terminal list (LI-RES must fail).
LI_FS := $(ROOT)/Core/Hardware/SD/filesystem
library_init: | $(GEN)
	$(EX) --src $(LI_FS).h \
	  --macro FS_RESIDENT_SOURCE_INHERIT --macro FS_RESIDENT_SOURCE_UNKNOWN \
	  --macro FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT \
	  --macro FS_RESIDENT_SOURCE_PATTERN_AUTOSAVE \
	  --macro FS_RESIDENT_SOURCE_BANK_CHILD_BASE \
	  --macro FS_RESIDENT_SOURCE_BANK_CHILD_END \
	  --macro FS_RESIDENT_SOURCE_EMPTY \
	  --macro FS_RESIDENT_SOURCE_REFRESHED_FLAG \
	  --macro FS_RESIDENT_SOURCE_DIRTY_FLAG \
	  --macro FS_RESIDENT_SOURCE_VALUE_MASK \
	  --macro FS_RESIDENT_SOURCE_INSTRUMENT_INIT \
	  --macro FS_INSTRUMENT_INIT_NAME --out $(GEN)/li_fsh.h
	$(EX) --src $(LI_FS).c \
	  --macro FS_RESIDENT_NAMES_INSTRUMENT_BASE \
	  --macro FS_RESIDENT_NAMES_PATTERN_BASE \
	  --macro FS_RESIDENT_NAMES_EFFECT_BASE --macro FS_RESIDENT_NAMES_KIT_BASE \
	  --macro FS_RESIDENT_NAMES_ROW_COUNT \
	  --macro FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT \
	  --func filesystem_residentRowIsPattern \
	  --func filesystem_residentRowIsEffect \
	  --func filesystem_residentInstrumentRow \
	  --func filesystem_residentSourceValid --func filesystem_residentSource \
	  --func filesystem_resolveResidentSource \
	  --func filesystem_parseResidentSourceToken \
	  --func filesystem_residentNameIsBlank \
	  --func filesystem_appendInstrumentTypeField \
	  --func filesystem_formatResidentNameLine --out $(GEN)/li_fs.c
	$(EX) --src $(ROOT)/Core/Menu/menu.c --func menu_instrumentRowCount \
	  --out $(GEN)/li_menu.c
	$(HOSTCC) $(HOSTFLAGS) modules/library_init.c -o build/library_init
	./build/library_init
	mkdir -p build/break_li_tok build/break_li_res
	cp $(GEN)/li_fsh.h $(GEN)/li_menu.c build/break_li_tok/
	cp $(GEN)/li_fsh.h $(GEN)/li_menu.c build/break_li_res/
	sed 's/strcmp(token, "i") == 0/0/' $(GEN)/li_fs.c \
	  > build/break_li_tok/li_fs.c
	@! grep -q 'strcmp(token, "i") == 0' build/break_li_tok/li_fs.c || \
	  { echo "library_init_break_tok: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_li_tok $(HOSTFLAGS) modules/library_init.c \
	  -o build/library_init_break_tok
	@if ./build/library_init_break_tok >/dev/null 2>&1; then \
	  echo "library_init_break_tok: FAILED (the i token not caught)"; exit 1; \
	else echo "library_init_break_tok: caught (LI-TOK fails as expected)"; fi
	sed '/^uint16_t filesystem_resolveResidentSource/,/^}/s/source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT ||//' \
	  $(GEN)/li_fs.c > build/break_li_res/li_fs.c
	@cmp -s $(GEN)/li_fs.c build/break_li_res/li_fs.c && \
	  { echo "library_init_break_res: sed did not apply"; exit 1; } || true
	$(HOSTCC) -Ibuild/break_li_res $(HOSTFLAGS) modules/library_init.c \
	  -o build/library_init_break_res
	@if ./build/library_init_break_res >/dev/null 2>&1; then \
	  echo "library_init_break_res: FAILED (the i resolution not caught)"; exit 1; \
	else echo "library_init_break_res: caught (LI-RES fails as expected)"; fi

# S095 P1 (§S18): the Space types' instructions per frame (space_cpu.py).
space_cpu_check:
```


### New file: `tools/dsp_test/modules/library_init.c`

Follows `storage_family.c` / `host_metadata.c`: the firmware text is extracted whole
(`extract.py`), and stand-ins replace only what the extracted functions reach (one Drum
slot, the type token table, the AutoSave capture query, `FS_IDENTITY_BANK_ROW`).

```c
/*
 * library_init.c - host laws LI-* for the S107 P3 `-init-` Instrument source
 * and the Instrument Load browser's `-init-` row.
 *
 * What:       compiles the extracted firmware text and checks:
 *               LI-VAL  FS_RESIDENT_SOURCE_INSTRUMENT_INIT lies in the 13-bit
 *                       value field, apart from every other source and the
 *                       Bank-child range, and is valid on the 96 Instrument
 *                       rows (33..128) and on no other row;
 *               LI-TOK  the card token `i` parses to INSTRUMENT_INIT on every
 *                       Instrument row and is refused on every other row;
 *                       `@` still parses to INSTRUMENT_DIRECT;
 *               LI-FMT  the HCNAMES line of an `i` row is
 *                       `-init-<TAB>i<TAB><type>[<TAB>R]`: a nameless row
 *                       writes `-init-`, a named row keeps its name, the
 *                       refreshed witness is kept, a non-Instrument row is
 *                       refused, and the written token parses back to
 *                       INSTRUMENT_INIT (round trip);
 *               LI-RES  an `i` row resolves to itself (INSTRUMENT_INIT,
 *                       resolved_row = the row), flags ignored, and does not
 *                       walk up to its Kit even when the Kit row has a slot;
 *               LI-ROW  the browser row count is the file count, or 1 when a
 *                       type has no file and `-init-` is offered, never 1
 *                       when it is not offered.
 * Why:        the token decides how the boot readers rebuild a slot (D6); a
 *             wrong parse, format or resolution loads a file or a Kit member
 *             where a reset Instrument belongs, or empties the Scene (Case 3).
 *             The Makefile break builds remove the parser's `i` branch (LI-TOK
 *             must fail) and the resolver's INSTRUMENT_INIT test (LI-RES must
 *             fail).
 * Inputs:     build/gen/li_fsh.h (filesystem.h macros), build/gen/li_fs.c
 *             (filesystem.c macros and functions), build/gen/li_menu.c
 *             (menu_instrumentRowCount()). Stand-ins below replace the
 *             firmware types and calls those functions reach (one Drum slot,
 *             the type token table, the AutoSave capture query).
 * Outputs:    one line per failure; exit 1 on any.
 * Accessors:  make -C tools/dsp_test library_init.
 * Affiliates: filesystem.c filesystem_residentSourceValid(),
 *             _parseResidentSourceToken(), _resolveResidentSource(),
 *             _formatResidentNameLine(); menu.c menu_instrumentRowCount().
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Stand-ins for the firmware context of the extracted functions. */
#define DEV_MODE_LOGGING              0
#define STORAGE_BANK_SCENE_MAX_SLOTS  16u
#define STORAGE_KIT_SLOT_COUNT        6u
#define SCENE_OBJECT_DISPLAY_NAME_LEN 8u
#define INSTRUMENT_TYPE_DRM           0u
#define LI_ROW_COUNT                  161u
/* filesystem.h's anonymous enum: FS_IDENTITY_BANK_ROW = 0u (HCNAMES row 0). */
#define FS_IDENTITY_BANK_ROW          0u

typedef uint8_t storage_instrument_type_t;
typedef struct { uint8_t type; } kit_instrument_slot_t;
enum { FS_INTERNAL_OP_NONE = 0, FS_INTERNAL_OP_AUTOSAVE_PARAMETER_DRAIN = 1 };

static kit_instrument_slot_t li_slot = { INSTRUMENT_TYPE_DRM };
static uint16_t fs_resident_source[LI_ROW_COUNT];
static uint8_t current_op = FS_INTERNAL_OP_NONE;
static uint8_t op_file_version = 0u;

static const kit_instrument_slot_t *scene_instrumentSlotConst(uint8_t scene,
                                                              uint8_t slot)
{
    (void)scene;
    (void)slot;
    return &li_slot;
}

static const char *storage_instrumentTypeToText(storage_instrument_type_t t)
{
    return (t == 0u) ? "drm" : (t == 1u) ? "snr" : NULL;
}

static uint8_t autosave_objectFullyCaptured(uint16_t row)
{
    (void)row;
    return 0u;
}

#include "li_fsh.h"
#include "li_fs.c"
#include "li_menu.c"

_Static_assert(FS_RESIDENT_NAMES_ROW_COUNT == LI_ROW_COUNT,
               "stand-in register size must match the firmware's");

static unsigned failures;

#define CHECK(law, cond, ...)                                       \
    do {                                                            \
        if (!(cond)) {                                              \
            printf("FAIL %s: ", law);                               \
            printf(__VA_ARGS__);                                    \
            printf("\n");                                           \
            failures++;                                             \
        }                                                           \
    } while (0)

static uint8_t li_isInstrumentRow(uint16_t row)
{
    return (uint8_t)(row >= FS_RESIDENT_NAMES_INSTRUMENT_BASE &&
                     row < FS_RESIDENT_NAMES_PATTERN_BASE);
}

static void li_val(void)
{
    static const uint16_t others[] = {
        FS_RESIDENT_SOURCE_INHERIT, FS_RESIDENT_SOURCE_UNKNOWN,
        FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT,
        FS_RESIDENT_SOURCE_PATTERN_AUTOSAVE, FS_RESIDENT_SOURCE_EMPTY
    };
    const uint16_t init = FS_RESIDENT_SOURCE_INSTRUMENT_INIT;
    uint16_t row;
    unsigned i;

    CHECK("LI-VAL", (init & FS_RESIDENT_SOURCE_VALUE_MASK) == init,
          "0x%04x outside the value field", init);
    CHECK("LI-VAL", (init & (FS_RESIDENT_SOURCE_REFRESHED_FLAG |
                             FS_RESIDENT_SOURCE_DIRTY_FLAG)) == 0u,
          "0x%04x overlaps a flag", init);
    CHECK("LI-VAL", init >= FS_RESIDENT_SOURCE_BANK_CHILD_END &&
                    init >= FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT,
          "0x%04x inside a slot or Bank-child range", init);
    for (i = 0u; i < sizeof(others) / sizeof(others[0]); i++)
        CHECK("LI-VAL", init != others[i], "0x%04x equals another source",
              init);
    CHECK("LI-VAL", strlen(FS_INSTRUMENT_INIT_NAME) == 8u &&
                    memcmp(FS_INSTRUMENT_INIT_NAME, "-init-", 6u) == 0,
          "name \"%s\" is not the eight-cell -init-", FS_INSTRUMENT_INIT_NAME);
    for (row = 0u; row < FS_RESIDENT_NAMES_ROW_COUNT; row++)
        CHECK("LI-VAL",
              filesystem_residentSourceValid(row, init) ==
                  li_isInstrumentRow(row),
              "row %u valid=%u", (unsigned)row,
              (unsigned)filesystem_residentSourceValid(row, init));
}

static void li_tok(void)
{
    uint16_t row;

    for (row = 0u; row < FS_RESIDENT_NAMES_ROW_COUNT; row++) {
        uint16_t value = 0xffffu;
        uint8_t ok = filesystem_parseResidentSourceToken("i", row, &value);

        if (li_isInstrumentRow(row))
            CHECK("LI-TOK", ok && value == FS_RESIDENT_SOURCE_INSTRUMENT_INIT,
                  "row %u: ok=%u value=0x%04x", (unsigned)row, (unsigned)ok,
                  value);
        else
            CHECK("LI-TOK", !ok, "row %u accepted i", (unsigned)row);
    }
    {
        uint16_t value = 0u;
        uint8_t ok = filesystem_parseResidentSourceToken(
            "@", FS_RESIDENT_NAMES_INSTRUMENT_BASE, &value);

        CHECK("LI-TOK", ok && value == FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT,
              "@ on an Instrument row: ok=%u value=0x%04x", (unsigned)ok,
              value);
    }
}

/* Format one row and return the source token field (between the tabs). */
static void li_tokenOf(const char *line, char *out, size_t cap)
{
    const char *tab = strchr(line, '\t');
    size_t n = 0u;

    out[0] = '\0';
    if (!tab)
        return;
    tab++;
    while (tab[n] && tab[n] != '\t' && tab[n] != '\n' && n + 1u < cap) {
        out[n] = tab[n];
        n++;
    }
    out[n] = '\0';
}

static void li_fmt(void)
{
    const uint16_t row = (uint16_t)(FS_RESIDENT_NAMES_INSTRUMENT_BASE + 7u);
    char line[64];
    char token[8];
    uint16_t back = 0u;
    uint8_t len;

    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "        ", 1u,
        FS_RESIDENT_SOURCE_INSTRUMENT_INIT, row);
    CHECK("LI-FMT", len != 0u && strcmp(line, "-init-\ti\tdrm\n") == 0,
          "blank name: \"%s\"", len ? line : "(refused)");
    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "        ", 0u,
        (uint16_t)(FS_RESIDENT_SOURCE_INSTRUMENT_INIT |
                   FS_RESIDENT_SOURCE_REFRESHED_FLAG |
                   FS_RESIDENT_SOURCE_DIRTY_FLAG), row);
    CHECK("LI-FMT", len != 0u && strcmp(line, "-init-\ti\tdrm\tR\n") == 0,
          "absent, refreshed: \"%s\"", len ? line : "(refused)");
    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "Foo     ", 1u,
        FS_RESIDENT_SOURCE_INSTRUMENT_INIT, row);
    CHECK("LI-FMT", len != 0u && strcmp(line, "Foo\ti\tdrm\n") == 0,
          "named: \"%s\"", len ? line : "(refused)");
    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "        ", 1u,
        FS_RESIDENT_SOURCE_INSTRUMENT_INIT, FS_RESIDENT_NAMES_KIT_BASE);
    CHECK("LI-FMT", len == 0u, "Kit row accepted: \"%s\"", line);
    len = filesystem_formatResidentNameLine(
        line, sizeof(line), "        ", 1u,
        FS_RESIDENT_SOURCE_INSTRUMENT_INIT, row);
    li_tokenOf(line, token, sizeof(token));
    CHECK("LI-FMT",
          len != 0u &&
          filesystem_parseResidentSourceToken(token, row, &back) &&
          back == FS_RESIDENT_SOURCE_INSTRUMENT_INIT,
          "round trip: token \"%s\" -> 0x%04x", token, back);
}

static void li_res(void)
{
    const uint16_t row = (uint16_t)(FS_RESIDENT_NAMES_INSTRUMENT_BASE + 13u);
    const uint16_t kit_row = (uint16_t)(FS_RESIDENT_NAMES_KIT_BASE +
        (row - FS_RESIDENT_NAMES_INSTRUMENT_BASE) / STORAGE_KIT_SLOT_COUNT);
    uint16_t resolved_row = 0u;
    uint16_t source;

    memset(fs_resident_source, 0, sizeof(fs_resident_source));
    fs_resident_source[kit_row] = 5u;   /* a Kit slot the walk could reach */
    fs_resident_source[row] = (uint16_t)(FS_RESIDENT_SOURCE_INSTRUMENT_INIT |
                                         FS_RESIDENT_SOURCE_REFRESHED_FLAG |
                                         FS_RESIDENT_SOURCE_DIRTY_FLAG);
    source = filesystem_resolveResidentSource(row, &resolved_row);
    CHECK("LI-RES", source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT &&
                    resolved_row == row,
          "i row: source=0x%04x resolved_row=%u", source,
          (unsigned)resolved_row);
    fs_resident_source[row] = FS_RESIDENT_SOURCE_INHERIT;
    source = filesystem_resolveResidentSource(row, &resolved_row);
    CHECK("LI-RES", source == 5u && resolved_row == kit_row,
          "inherit row (control): source=0x%04x resolved_row=%u", source,
          (unsigned)resolved_row);
}

static void li_row(void)
{
    CHECK("LI-ROW", menu_instrumentRowCount(0u, 1u) == 1u, "0 files, offered");
    CHECK("LI-ROW", menu_instrumentRowCount(0u, 0u) == 0u,
          "0 files, not offered");
    CHECK("LI-ROW", menu_instrumentRowCount(3u, 1u) == 3u, "3 files, offered");
    CHECK("LI-ROW", menu_instrumentRowCount(3u, 0u) == 3u,
          "3 files, not offered");
    CHECK("LI-ROW", menu_instrumentRowCount(1000u, 1u) == 1000u,
          "1000 files, offered");
}

int main(void)
{
    li_val();
    li_tok();
    li_fmt();
    li_res();
    li_row();
    if (failures != 0u) {
        printf("library_init: %u failure(s)\n", failures);
        return 1;
    }
    printf("library_init: LI-VAL .. LI-ROW pass\n");
    return 0;
}
```

---

## 9. What stays unchanged (review list)

- **AsyncFATFS:** no change. `afatfs_mkdir_lfn()` / `afatfs_opendir_lfn()` are used as
  they are.
- **The directory tail trim** (`filesystem_trimDirectoryTailsBlocking()`): unchanged and
  still first. Its helper `filesystem_trimEnterRootChild()` is reused by the folder step.
- **The runtime Instrument index recovery** (`filesystem_beginInstrumentIndexRecovery()`,
  `filesystem_createBootIndex_tick()` phase 6): unchanged; the safety net for a card edited
  on a computer (plan §4.1).
- **The boot index pass** (`filesystem_createBootIndexBlocking()`): unchanged; it now finds
  every family folder.
- **Loads** (F8), **copy/clear** (A1), **the AutoSave record format**, **the HCNAMES
  format** (one more token value, same layout), **the Instrument file format**, **the
  DSP**, **`scene_initAll()`'s content**.
- **`filesystem_tick()`:** no early exit is needed (plan §10.3 Q5): every autonomous
  starter meets FS-2; AutoSave and settings never open their gates without a card
  (`filesystem_enableRuntimeSettingsWrites()` runs only in the card branch); `afatfs_poll()`
  keeps running each pass as today.
- **MIDI Learn** (A8), **Glo** (F7).
- **InstrumentMrp and Instrument Save** never show `-init-` (`menu_instrumentInitRowOffered()`).
- **The Advanced cap:** the type list already skips types the mask cannot take
  (`menu_instrumentTypeSelectableForMask()`); `-init-` commits the browsed type.

---

## 10. Plan items as implemented

| Plan | Where |
|---|---|
| C1 folder step, availability | FSH-2, ATH-1, FS-1, FS-9, FS-10, FS-11, FS-12, FS-27 |
| C2 `main.c` | MC-1 (step after the trim), MC-2 (D8 with a card), MC-3 (no-card branch) |
| C3 refusals | FS-2 (mount gate), FS-19..FS-25 (saves, index reads); loads unchanged (F8) |
| C4 case-insensitive scan (D11) | FS-8 |
| C5 token `i`, resolution, names | FSH-1, FS-3..FS-7, FS-13..FS-18, FS-26, PM-1; FS-12's `filesystem_publishInstrumentSource()` / `filesystem_seedInitInstrumentNames()` |
| C6 `preset_initInstrumentForScenes()` | PMH-1, PM-2 |
| C7 Menu | MN-1..MN-18 |
| C8 host laws | MK-1..MK-3, `library_init.c` (A10) |
| D1 Pattern folder too | FS-12 (`roots[]`) |
| D2 create-only | FS-9..FS-12 (`filesystem_ensureFolderBlocking()`) |
| D3 family roots only | FS-12 (`instrumentManager_typeFileFamily(type) == type`) |
| D4 when `-init-` is offered | MN-10 (`menu_instrumentInitRowOffered()`), FS-12 (`filesystem_instrumentLibraryEmpty()`) |
| D5 what `-init-` does | PM-2, MN-10, MN-11 |
| D6 name and token | FSH-1, FS-3..FS-5, FS-13..FS-18, FS-26 |
| D7 no card / unavailable library | FS-2, FS-19..FS-25, FS-12 publication, MN-2, MN-3, MN-6..MN-9, MN-13, MN-18 |
| D8 first Scene | MC-2, MC-3, FS-26 (A4) |
| D9 Kit non-empty | PM-2 (the Scenes are made present by `preset_startInstrumentApplyImage()`) |
| D10 one retry | MN-1, MN-4, MN-5, MN-12 |
| D11 | FS-8 |

---

## 11. Answers to the plan's open questions (§10.3)

1. **How the Menu learns the result of the `-init-` commit.** It needs no completion:
   `preset_initInstrumentForScenes()` commits synchronously, and
   `menu_instrumentLoadCommitInit()` arms the same apply session as the RAM `kit` restore
   (`menu_instrumentApplyActive`, `menu_storageBusy`). `menu_pollPresetStatus()` drives
   `menu_tickInstrumentApply()` (`menu.c:19733`) every pass. When Preset's worker drains it
   calls `menu_requestAppliedInstrumentNameUpdate()` (dirty names, card only, MN-7), releases
   input, and `menu_finishInstrumentApplySession()` ends the `kit` row on a type change.
2. **Where the exit-time HCNAMES writer reads names and sources.** At a session boundary
   `menu_endResidentNameScratchSession()` calls
   `filesystem_requestUpdateResidentKitNames(dirty mask)`. After re-reading the card,
   `filesystem_cacheCurrentResidentKitNames()` (`filesystem.c:7152`) copies the Kit and six
   Instrument names from the identity rows into the mirror for every dirty Scene, and
   `filesystem_formatResidentNameLine()` (`:24920`) writes each row with
   `fs_resident_source[row]`. The staged `i` survives the re-read through its DIRTY flag
   (`filesystem_setResidentSource()`). With a card a `-init-` row is written
   `-init-<TAB>i<TAB><type>[<TAB>R]`. Without a card no Scene is ever marked dirty (MN-7), so
   no write is attempted, and FS-2 would refuse one.
3. **Refusal behaviour per Menu entry point** when the library is unavailable:

   | Entry | Behaviour | Edit |
   |---|---|---|
   | Load / Save page, Kit, KitMrp, Scene, Bank, Pattern (browse) | empty index published, slots read `Empty`, no request, no `...` | MN-3, MN-9 |
   | Bank preview | no request (the slot does not exist in the empty index) | unchanged `menu_requestBankChildPreview()` |
   | Kit / Instrument name entry without a card | seven names filled synchronously | MN-6 |
   | Instrument Load browser | only `-init-` | MN-8, MN-10, MN-14..MN-17 |
   | Every Save, Samples, a Load OK on an unavailable library | error overlay "NoSD" / "NoDir", before any request and before the Samples audio suspend | MN-2, MN-18 |
   | Instrument Save (normal and Morph) | error overlay | MN-13 |
   | MIDI Learn write | not started (A8) | unchanged |
4. **How the Pattern library's Load list shows "no rows".** As every numbered library:
   the index holds 1,000 slots and an absent slot reads `Empty   `
   (`filesystem_patternSlotName()`, `filesystem.c:36730`, as `filesystem_kitSlotName()`,
   `:36618`).
   An unavailable Pattern library is the same list with every slot absent; OK on one is
   refused with the overlay (MN-18).
5. **`filesystem_tick()` early exit:** not needed (§9).
6. **D10's byte:** bit `0x10` of `menu_bankUiFlags` (`menu.c:1918`; bits `0x01..0x08` are
   the Bank flags, every writer of the byte masks only its own bits). 0 B.

---

## 12. Measurements and checks (scratch run, 2026-12-01)

Toolchain `arm-none-eabi-gcc` 14.2.rel1; `make -j all` from clean. Flash is
`link_budget.py`'s figure.

| Build | Flash (B) | Delta | Headroom | ITCM | `.bss` / `.data` (B) |
|---|---|---|---|---|---|
| base DEV | 734,204 | — | 19,460 | 15,424 | 428,028 / 460 |
| S107 P3 DEV | **735,640** | **+1,436** | 18,024 | 15,424 | 428,028 / 456 |
| base release | 716,592 | — | 37,072 | 15,424 | 411,060 / 464 |
| S107 P3 release | **718,220** | **+1,628** | 35,444 | 15,424 | 411,072 / 460 |

- **RAM:** the only new data symbol in either image is `fs_library_ready` (2 B, `.bss`,
  SRAM1). The sum of sized data/bss symbols grows by exactly 2 B in both builds; the
  release `.bss` section's +12 B (with `.data` −4 B) is alignment padding between objects.
  `fs_last_mount_result` stays removed by LTO (F6). DTCM statics 4,396 B and FXBUF
  126,656 B unchanged.
- **Warnings:** the DEV and release warning sets equal the base's (19 lines each).
- **`make -C tools/dsp_test library_init`:** `library_init: LI-VAL .. LI-ROW pass`, no
  compiler warning; `library_init_break_tok: caught (LI-TOK fails as expected)`;
  `library_init_break_res: caught (LI-RES fails as expected)`.
- **`make -k -C tools/dsp_test all`:** the only failures are the two known ones,
  `voice_control` (14 FAIL lines) and `alkaline` AL-OD0 (golden file missing).
  `storage_family` (S107 P2) and `library_init` pass inside `all`; all five break builds are
  caught.
- **`make -C tools/dsp_test special_tags`:** `special tags OK (489 rows, 0 mismatches)`;
  `init.alk`, `init.col`, `init.tkt`, `init.kat` and the Katran tables match.
- **No DSP, TIM3, mixer or ITCM source is touched**, so the hot-loop gates
  (`elf_s099_check`, the CPU checks) are unaffected; ITCM is unchanged.
- **Not checkable here:** everything in §13.

---

## 13. Device tests (plan §7, with the corrections of §0)

**Step 0** (optional evidence for plan §1, on the current image before flashing): as plan §7.
F1 predicts that a DEV image booted without a card shows a trace-flush owner holding the
facade; with a card and a renamed type folder, a repeating `INSTRUMENT_ENTRY`
request/complete pair is route B(a).

1. **Fresh card** (only `settings.cfg`, or empty): boot creates `Bank`, `Kit`, `Scene`,
   `Pattern`, `Instrument` and the eight Instrument folders (Drum, Snare, Cymbal, HiHat,
   Alkaline, Colloid, Tetrakt, Katran). Load: Bank / Kit / Scene / Pattern slots all read
   `Empty`; Kit and Instrument Load open without an error (F2); every Instrument type
   shows only `000 -init-`; Scene 1's six voices read `-init-` (MC-2).
2. **Nothing overwritten:** as plan §7 test 2 (checksums before and after one boot). With a
   **file** named `Kit` at the root: the file is untouched, no second `Kit` appears, Kit
   Load reads `Empty`, and Kit Save shows `NoDir`. The same with a file named `Katran`
   inside `Instrument/`: Katran Load shows only `-init-`; Katran Save shows `NoDir`. DEV:
   the trace holds one 'd' record with CREATED|FAILED for each.
3. **Mixed case:** a card with `instrument/` (lower case): one folder, no duplicate, every
   type browses, and a rebuild scan finds its files (D11).
4. **`-init-` on an empty folder:** empty `Instrument/Katran/`, boot.
   - Load → Katran shows `-init-` only; turning onto it (or `chg` + a positive turn /
     click from another type) makes the slot a Katran with reset values, named `-init-`.
   - With the Load mask on an empty Scene, that Scene becomes present (selectable, lit).
   - A power cycle keeps it (AutoSave). With AutoSave **on** and the record not covering
     the slot, HCNAMES `i` rebuilds it (F4: with AutoSave off boot runs the canonical Bank
     Load and `i` is not consulted).
   - The `kit` row undoes an `-init-` of the slot's own type. After a type-changing `-init-`
     the `kit` row ends, as after a type-changing file load (F5). After an undo the source
     stays `i` (A11).
5. **Types with files:** no `-init-` row (D4).
6. **Advanced cap:** as plan §7 test 6.
7. **No card:**
   - boot shows Scene 1 with Drum ×3, Snare, Cymbal, HiHat, each named `-init-`;
   - Bank / Kit / Scene / Pattern Load lists read `Empty` and respond at once;
   - each Instrument type offers `-init-`, which works; every voice of every Scene reads
     `-init-`;
   - Save, Samples and Instrument Save show `NoSD` at once (Samples before its audio
     suspend);
   - no 12 s wait and no `...` anywhere. DEV: no trace flush starts (F1).
8. **Mid-session folder removal** (unsupported, plan §7 test 8): the browse completes or
   errors within the watchdog and never loops (D10: at most one retry, then the overlay).

---

## 14. Statements this makes out of date (for the user)

As plan §9, plus:
- `MEMORY.md` SD Card Architecture / Boot order: the folder step `LIBDIRS ` after the trim;
  `filesystem_start()` refuses every operation without a card (F1).
- `MEMORY.md` Names in RAM: without a card every Instrument row reads `-init-` from
  `filesystem_residentInstrumentName()`; a nameless `i` row reads `-init-`. A load-mode
  HCNAMES read of a proven-absent register leaves a blank VALID mirror (F2).
- `FILESYSTEM_SPEC.md`: the `i` token and its type field; the 'd' record's CREATED flag
  (also `tools/diagnostic_tools/decode_devlogs.py`'s 'd' branch, which does not name it
  yet); error codes `NoSD` / `NoDir`; a multi-Scene Instrument load stages `@` on every
  Scene (F3).
- `MENU_UI_SPEC.md`: `menu_bankUiFlags` bit `0x10` (D10).
- Plan §7 test 4 (F4, F5) and plan §4.4 / D8's RAM-mirror wording (A4).

---

## 15. Implementation log (execution of this schedule, 2026-12-01)

Notes recorded while applying the edits above to the working tree at HEAD `5b7ee501`
(code identical to `42cf3e9d`). Every anchor below was re-read in the tree before its edit
and matched the text quoted in the schedule exactly once. The repository is the only tree
edited; `MEMORY.md` and `knowledge_files/` are untouched.

### Step 1 (complete) — FSH-1, FSH-2, ATH-1, FS-1, FS-8, FS-9, FS-10, FS-11, FS-12, FS-27, MC-1

Applied verbatim. Files touched: `Core/Hardware/SD/filesystem.h`,
`Core/Bank/Scene/AutosaveTrace.h`, `Core/Hardware/SD/filesystem.c`, `main.c`.

`make -j8 all` from the incremental tree: **Flash 734,580 B** (headroom 19,084 B), ITCM
15,424 B, `.bss` 428,028 B, DTCM statics 4,396 B, FXBUF 126,656 B — exactly the step-1
figure in §1 and the final DEV figure in §12. Source warnings are the base's six
`-Wunused-function` lines in `filesystem.c` (no new warning; the `fs_library_ready`
unused warning an earlier partial tree showed is gone because FS-12/FS-27 now read and
write it), plus the usual libc/lto link notes.

At this point FS-8 (case-insensitive `/Instrument` scan), the boot folder step (MC-1,
FS-12), the mount bit (FS-27) and the create-or-open helper (FS-9..FS-11) are live;
availability, the token and the Menu behaviour follow in steps 2–5.

### Step 2 — FS-2, FS-19..FS-25, MN-2, MN-3, MN-6, MN-8, MN-9, MN-18, MC-3

Applied verbatim (`filesystem.c`, `menu.c`, `main.c`). `make -j8 all`:
**Flash 735,076 B** (headroom 18,588 B), ITCM 15,424 B, `.bss` 428,028 B — exactly the
step-2 figure in §1. Source warning set unchanged (the same six `-Wunused-function`
lines; no new warning).

Notes from applying it:
- In `menu_requestKitEntryNames()` the publication is inserted before the Branch B test,
  after the name-scratch step, so a cache disposed at a session boundary is republished.
- `menu_loadSaveLibraryRefused()` is placed after `menu_showFilesystemErrorOverlay()` and
  before `menu_loadCommandFinalIndexComplete()`; it uses `menu_loadSaveSlotIndexKind()`,
  whose prototype is already at `menu.c:2179`, and the forward-declared
  `menu_loadSaveDropClick()`.
- MN-18 turns the OK branch into `if (refused) … else if (menu_activePage == SAVE_PAGE)`,
  so both Save and Load commands of an unavailable library are refused.

### Step 3 — FS-3..FS-7, FS-13..FS-18, FS-26, MC-2

Applied verbatim (`filesystem.c`, `main.c`). `make -j8 all`: **Flash 735,260 B**
(headroom 18,404 B), ITCM 15,424 B, `.bss` 428,028 B — exactly the step-3 figure in §1.
Source warning set unchanged.

Notes from applying it:
- MC-2 lands in the inner "no Bank, no Scene, no Kit" `else` of the fallback ladder
  (`main.c`), leaving the `filesystem_sceneSlotExists()` call above untouched.
- FS-7 adds the load-mode early exit in the HCNAMES probe before the create path; the
  update branch below it is unchanged.
- FS-16 and FS-18 add `INSTRUMENT_INIT` to the two boot-reader dispatch lists, so the
  loader's own FS-15 branch rebuilds the slot by reset.

### Step 4 — PMH-1, PM-1, PM-2, MN-7, MN-10, MN-11, MN-13..MN-17, MK-1..MK-3, `library_init.c`

Applied verbatim (`presetManager.h`, `presetManager.c`, `menu.c`,
`tools/dsp_test/Makefile`, new `tools/dsp_test/modules/library_init.c`).
`make -j8 all`: **Flash 735,568 B** (headroom 18,096 B), ITCM 15,424 B,
`.bss` 428,028 B — exactly the step-4 figure in §1. Source warning set unchanged.

`make -C tools/dsp_test library_init`: `library_init: LI-VAL .. LI-ROW pass`;
`library_init_break_tok: caught (LI-TOK fails as expected)`;
`library_init_break_res: caught (LI-RES fails as expected)`; no compiler warning.

Notes from applying it:
- PM-1's guard tests `staged && staged->type == pm_instrument_request_type`, so the
  `@` staging only follows a commit that `preset_startInstrumentApplyImage()` accepted.
- PM-2 reuses presetManager.c's existing stack-slot pattern (`kit_instrument_slot_t
  staged`) exactly as `preset_restoreInstrumentSnapshot()`; it sets
  `pm_kit_request_scene_mask` before the commit so the `kit` row restores the same Scenes.
- MN-10 is placed immediately before `menu_instrumentLoadRequestSelection()`, so the three
  helpers and `menu_instrumentLoadCommitInit()` see the state declared above them
  (`menu_instrumentApplyActive`, `menu_instrumentKitRestorePending`,
  `menu_selectionGeneration*`, `preset_applyWorkersIdle()`).
- MN-15/MN-16 route the `chg` and pool row names through `menu_copyInstrumentRowName()`, so
  both show `-init-` for row 000 of an empty type.

### Step 5 — MN-1, MN-4, MN-5, MN-12

Applied verbatim (`menu.c`). `make -j8 all`: **Flash 735,640 B** (headroom
18,024 B), ITCM 15,424 B, `.bss` 428,028 B, `.data` 456 B — the final DEV figures of
§12. Source warning set is the base's (the two unrelated `EuklidGenerator` /
`PatternData` warnings plus the seven `-Wunused-function` lines in `filesystem.c` and
the four libc link notes); no new warning.

The retry bound is 0 B: bit `0x10` of `menu_bankUiFlags`, cleared by
`menu_instrumentIndexReady()` and `menu_instrumentLoadStepType()`, set by the first
"DONE but not loaded" completion and consumed by the second.

### Step 6 — whole suite, release build, figures

**Host suite** (`make -k -C tools/dsp_test all`, exit 2): only the two known failures,
`voice_control` (14 FAIL lines) and `alkaline` AL-OD0 (`golden file missing or short
(0, 0)`). `storage_family`, `library_init` and the other modules pass. All break builds
were caught, including `library_init_break_tok` and `library_init_break_res`.

**Special tags** (`make -C tools/dsp_test special_tags`): `special tags OK (489 rows,
0 mismatches)`; `init.alk`, `init.col`, `init.tkt`, `init.kat` and the Katran
tables match.

**Release build** (`DEV_MODE_LOGGING 0` at `config.h:88`, restored to 1 afterwards):

| Build | Flash (B) | Delta | Headroom | ITCM | `.bss` / `.data` (B) |
|---|---|---|---|---|---|
| base DEV (before edits) | 734,204 | — | 19,460 | 15,424 | 428,028 / 460 |
| S107 P3 DEV | **735,640** | **+1,436** | 18,024 | 15,424 | 428,028 / 456 |
| S107 P3 release | **718,220** | +1,628 vs base release | 35,444 | 15,424 | 411,072 / 460 |

These are exactly the §12 figures. DTCM statics 4,396 B and FXBUF 126,656 B are unchanged.
`arm-none-eabi-nm -S` on the release image shows `fs_library_ready` (2 B, `.bss`, SRAM1)
as the only new data symbol; `fs_last_mount_result` is still removed by LTO (F6).

**Tree state:** the working tree holds the implementation, this log, and the host-test
artifacts the suite regenerated (`tools/dsp_test/build/break_replaced/…` is produced from
the current sources by the `scene_replaced` target; the new `build/li_*` files are the
`library_init` binaries and extracts). No file outside the schedule's change list was
edited by hand; `MEMORY.md` and `knowledge_files/` are untouched.

**Not done here:** the device tests of §13 (fresh card, nothing overwritten, mixed case,
`-init-` on an empty folder, types with files, Advanced cap, no card, mid-session folder
removal). They need the hardware.

---

## 16. Assessment of the completed implementation (2026-12-01)

Checked against HEAD `5b7ee501`, working tree uncommitted, after the remaining edits landed.
§15 described an earlier partial state (8 of 57 edits) and is superseded by this section. The
build and tests below ran on a copy of the tree in the scratchpad; the repository was not
written to apart from this section.

### 16.1 Code against the schedule

- **All 57 edits are applied, each verbatim.** Each edit's replacement text was found in its
  file and none of its anchors remain.
- **Every scheduled file is byte-identical to the scratch tree measured in §12:**
  `filesystem.c`, `filesystem.h`, `AutosaveTrace.h`, `presetManager.c`, `presetManager.h`,
  `menu.c`, `main.c`, `tools/dsp_test/Makefile`, and the new
  `tools/dsp_test/modules/library_init.c`.
- **Nothing outside the schedule changed.** The tracked source changes are exactly these
  eight files (+1,266 / −25 lines) plus the new host-test file. `config.h` is unchanged
  (`DEV_MODE_LOGGING 1`).
- The other entries in `git status` are build outputs: `build/LXRV2_lxr02.img`; the host
  suite's extraction copies under `tools/dsp_test/build/` (`break_replaced/...`, the new
  `li_*` and `library_init*` files).

### 16.2 Independent rebuild of the tree

`git archive HEAD` plus the working-tree files, built from clean with `make -j8 all`, then
`make img`.

| Build | Flash (B) | Headroom | ITCM | `.bss` / `.data` (B) | Warnings |
|---|---|---|---|---|---|
| tree DEV | **735,640** | 18,024 | 15,424 | 428,028 / 456 | base set (19) |
| §12 S107 P3 DEV | 735,640 | 18,024 | 15,424 | 428,028 / 456 | base set |

- The figures equal §12's exactly. The `fs_library_ready` unused-variable warning noted in
  §15 is gone.
- **RAM:** the only new data symbol is `fs_library_ready` (2 B, SRAM1 `.bss`), as approved.
- **Image:** `build/LXRV2_lxr02.img` in the tree (735,656 B: the 735,640 B payload plus the
  16 B header) is byte-identical to the image rebuilt from the tree. The image on disk is the
  image of this code.
- **`make -C tools/dsp_test library_init`:** `LI-VAL .. LI-ROW pass`, no compiler warning;
  `library_init_break_tok` and `library_init_break_res` both caught.
- **Release build, full host suite, `special_tags`:** not rerun. The sources are
  byte-identical to the tree §12 measured: release 718,220 B, warnings equal the base's; the
  suite shows only the two known failures (`voice_control` 14, `alkaline` AL-OD0); and
  `special_tags` passes.

### 16.3 Verdict

The implementation is the schedule, complete and exact. No defect was found and no
deviation needs review. What remains is the device (§13, with Step 0 optional before
flashing this image), then the documentation updates listed in §14 (yours to make).
