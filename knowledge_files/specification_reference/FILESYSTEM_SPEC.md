# Helicase SD Card Filesystem Specification

This is the authoritative product-level filesystem and instrument-file
reference through Session 084 (Session 069 for every phase before Phase 5;
the Session 072, 073, 074, 075, 078, 080, 081, 082, 083 and 084 additions
are noted below or in their sections). It includes the Session 058 Bank
I/O and stopped-playback speedups, the Session 059 typed Instrument-index
repair, and Session 060's `.hcnames` atomic safe-write/refreshed flag, the boot
Instrument `.hcindex` generation fix, and system-wide macOS AppleDouble
(`._<name>`) file filtering. Session 061 adds typed HCNAMES, AutoSave/HCNAMES
boot restore, complete committed-hierarchy identity publication, and the
root-CWD readiness contract. Session 063 adds the v4 binary PAT4 Pattern file
format, `pat_scene_region_t` packed struct,
`filesystem_requestLoadPatternForScenes()` scene-mask API, Pattern Load fan-out
copy, Pattern Save/Load bug fixes, and HCNAMES 145-row expansion (Pattern rows
129-144). Session 064 adds the per-Scene hidden PAT4 AutoSave pairs, Pattern
boot restore, Pattern-only `@` provenance, HCPR v2 identity coverage, and
complete Bank-child Pattern-name publication. Session 069 adds the non-semantic
Pattern maintenance scheduler rung, the shared elapsed-time background CPU
budget (`budget_state`), Pattern quiet window / max latency scheduling, the `H`
budget trace stage, and the Load/Save repair gate. Low-level FAT directory
reservation and lazy directory-cluster initialization, and the AppleDouble
filter itself, are authoritative in `ASYNCFATFS_REFERENCE.md`.

Session 072 ST6 adds `.fx` v2 Scene/Bank child storage, Effect HCNAMES rows
145..160, and the AutoSave v3 Effect source/live-reader contract.

Session 073 restores `Load:[Samples]` to the Load page (see "Current
Load/Save Menu Reachability") and moves the on-chip sample flash floor to
sector 7. The on-chip flash layout, the sample index and the install guards
are in `STORAGE_SRAM_MANIFEST.md` §4; nothing on the card changed.

Session 074 adds four optional `sceneset.scg` keys for the Scene-owned master
bus compressor (`bus_comp_mode`, `bus_comp_amount`, `bus_comp_time`,
`bus_comp_sidechain`). It widens `fader_setting` to 0..3 (the fourth mode,
`xfd`), and adds the Effect type token `cbt` (CrumpBit) to `.fx`. Nothing
else on the card changed. Two AutoSave facts relevant to every file on the
card were learned in S074:

Session 075 (Phase 6 copy/clear, `COPYCLEAR_UTILITIES.md`):

- the base pass retires `voice_decimation_all` (no longer written; accepted
  and ignored on load), adds the copy/clear HCNAMES rewrite `HNcU` and lends
  the 9,000 B name cache to copy/clear during an operation ("Copy/clear:
  name-buffer loan and the `HNcU` update");
- F2 adds the keyed `fx_send_morph` line (six 0..127 Morph send endpoints)
  after the bus compressor lines. A missing key loads zero (no migration,
  user). Fresh or cleared Scene voice routes default to St1, and bus
  compressor defaults are `off`, 0, 0, `off`;
- F3 makes external MIDI CC/NRPN a retained endpoint entry (saved with the
  Scene, AutoSave-marked, clamped to the menu domain) instead of a
  runtime-only write ("Morph, Modulation, and Automation").

Session 078 (per-track timing, `PATTERN_DYNAMIC_STACK.md` §6.4):

- PAT4 track header **byte 1 (`track_scale`) is now a step-scale CC 0..127**
  on the continuous 128-position curve (76 = `1/16`), and **byte 3 carries
  the run mode** (0 `fwd` .. 5 `1fr`; older files carry 0 = `fwd`). The file
  size, layout and CRC are unchanged. Old cards are **not migrated on
  device**: a pre-S078 `track_scale` byte 0..13 is read as a CC and plays
  near the fast end of the curve. `tools/convert_scene_scale.py` remaps the
  seven bytes offline (old index → CC 0, 16, 38, 54, 76, 83, 86, 93, 100,
  103, 110, 127, 127, 127; 1 bar and 2 bars clamp to `1/2` with a warning)
  and recomputes the CRC32C;
- `sceneset.scg` lines 15..17 add the Scene's track Morph endpoints
  `track_morph_length`, `track_morph_scale`, `track_morph_shuffle` (7 values
  each). Missing keys keep the staged defaults 16/76/0;
- `.fx` `step_scale` keeps its 14 symbolic tokens, each now naming a CC on
  the same curve, and also accepts a decimal CC 0..127 (see "`.fx` Effect
  files"). Old `.fx` files load at the same musical division with no
  migration.

Session 080 (PERF performance surface, `MODULE_INTERCHANGE_SPEC.md` "PERF
performance surface"):

- `settings.cfg` gains seven Global keys — `perf_btn_lt`, `perf_note_lt`,
  `perf_btn_rt`, `perf_note_rt` (BAR overlay trigger type 0..14 since S084
  P3 / note 0..127, 0 = the track's note), `scd` (direct scene change
  division 0..9),
  `qcd` (queued change division 0..17), `qac` (queue action 0..8) — and the
  terminator becomes `lines=24` (see "settings.cfg"). A P1-era file's `pcr=`
  line (a duplicate PC reset, removed) is skipped as an unknown key; the PC
  reset stays `bar_reset_mode`;
- `sceneset.scg` lines 18/19 add `chain_condition` and `chain_next` (Scene
  chaining, 2 values each); missing keys load 0 = no chaining;
- PAT4 track header **byte 4 carries the looper exclusion** (1 = track not
  loopable; older files carry 0 = loopable). Version, size, layout and CRC are
  unchanged; no card conversion is needed.

Session 081 (live record, automation ramps; `081_SESSION_HANDOFF_LOG.md`;
`PATTERN_DYNAMIC_STACK.md` §6.2b, §6.7, §7):

- PAT4 track header **byte 5 carries the automation-ramp flag `asm`** (1 =
  ramp, written 0/1 per track from `track_auto_smooth`, any nonzero byte
  reads as `on`; older files carry 0 = `off`). Version stays 2; size, layout
  and CRC unchanged. `tools/convert_pattern_autosmooth.py` normalises byte 5
  to 0 in every PAT4 file of a card tree (header + CRC32C validation, CRC
  rewritten at offset 14, `--dry-run`, non-PAT4 `.pat` files skipped); the
  card's 194 PAT4 files were already zero there, and the 229 legacy text
  `Bank/*/*/pattern.pat` files are not PAT4 and are left alone.
- `settings.cfg` `quantisation` may now be **5 = `trk`** (track-grid
  quantise, `QUANT_TRACK`); the parser does not clamp it, the Sequencer
  clamps 0..5.
- Stored step roll indices changed meaning (96-PPQ table: 1..9 =
  `1/8 8tr 16 16t 32 32t 64 64t 128`, the old `48` entry dropped); bytes are
  not migrated.
- The recording track `rtk` is runtime only; nothing new is saved for live
  record. Pattern AutoSave is gated only while live record is writing
  (armed and running), not merely armed.

Session 084 (roll fix-up; `084_SESSION_HANDOFF_LOG.md`):

- `settings.cfg` `perf_btn_lt`/`perf_btn_rt` range **0..14**: 0..3 single
  velocities, 4..5 flams, 6..14 the nine STEP roll rates (step-roll index =
  value − 5). Values 6..11 written by older firmware now name different
  rates; they are **not migrated** (user Q2). The parser does not clamp;
  a value above 14 plays as type 0 and the menu clamps it on the first
  edit.
- Live-recorded roll steps now store the overlay's `pv` velocity rhythm in
  the step's `rtm` special (PAT4 unchanged: the special already existed).
- Host-only import tools for LXR1 and LXR-02 card content write Kits,
  library Patterns and Banks in this document's formats ("Import tools").

Session 090 P5 (Load/Save speed and no-freeze; `S090_P5_IMPLEMENTATION.md`):

- **Row/entry batching:** the `.hcindex` readers and writer, the HCNAMES row
  read/write, `filesystem_writeTextLine()` and the Kit/Scene/Bank/Pattern
  scans handle rows, lines or directory entries in a loop per tick, on bytes
  AsyncFATFS already holds, until the first wait for the card or
  `FS_LOADSAVE_BATCH_BUDGET_US` (15 us; 500 us before audio). Formats and
  results are unchanged.
- **Runtime Load/Save watchdog:** once audio runs, a Load/Save-covered
  operation with no visible progress for `FS_LOADSAVE_WATCHDOG_MS` (12 s)
  finishes ERROR with code `W<op><phase>`; Menu shows its error overlay.
- **Idle window:** `main_serviceBackgroundLoadIdle()` also serves Load/Save
  (`menu_loadSaveStorageWaiting()`) with `LOADSAVE_IDLE_FS_BUDGET_US` (300 us),
  only while both render slots are full.

Session 090 P2 (Load/Save drops AutoSave, pre-audio settle;
`S090_P2_LOAD_SAVE_ATS_DROP_PRE-BOOT_WORK.md`):

- entering `LOAD_PAGE`/`SAVE_PAGE` **drops** an in-flight scalar or Pattern
  AutoSave drain through its existing error close-down at the next
  callback-free phase (scalar: Bank-load allow-list plus HCNAMES phases 70,
  77, and 72 only while rows remain; 73–76 never cut); the page guard still
  prevents a new start, and the 250 ms continuation restarts it from phase 0
  after exit only if work is still owed (`AUTOSAVE.md`);
- the boot recovery drain and Pattern/repair work no longer run after audio
  starts: boot stage 13 (`filesystem_settleAutosaveBlocking()`) drives them
  to completion before `audioCodec_init()`, with the background budget
  lifted and a pending `settings.cfg` write included;
- a failed settle keeps its owed state and sets `autosave_boot_hold`, so no
  AutoSave write follows boot until the user changes something.

- AsyncFATFS stores a cluster-rounded size while a file is open for writing,
  so an interrupted write leaves an overlong file;
- validators must therefore prove the exact length with a one-byte
  end-of-file probe (`ASYNCFATFS_REFERENCE.md`, "Open-file size on the
  card"; `AUTOSAVE.md`).

Session 093 (Alkaline instrument, wavetable reassessment;
`093_SESSION_HANDOFF_LOG.md`):

- **P4/P6:** Alkaline instrument type added (`alk`, `.alk`,
  `/Instrument/Alkaline/`). The type registry row is designated; 28
  descriptor keys. `SD_CARD/Instrument/Alkaline/init.alk` ships with the
  card image. Leading-part `.hcnames` headers accepted (K11 fix).
- **P3:** `Re3`/`Sw3` stock table waves removed. `OSC_SAMPLE_START` 8 → 6.
  A file saved between S086 and S093 that selected entry v ≥ 8 now plays
  entry v − 2 (no migration).
- **P8:** Sample flash catalogue v3 (`LXC3`, version 3). Every wavetable
  frame stored as a 1,024 × int16 row resampled at install time. 8-bit WAV
  files are no longer installed (D10). A v2 card reads STALE and must be
  reinstalled. Installer counts source points (S4 fix).

Session 094 (voice DSP adjustments, SRAM D-cache fix, cycle budget;
`094_SESSION_HANDOFF_LOG.md`):

- **P1 S2:** `crashSample[32769]` removed from firmware. `OSC_STOCK_LAST` →
  `NOISE`; `OSC_SAMPLE_START` 6 → 5. `Cym` removed from `waveformNames`
  (count 6 → 5). Card sample `SD_CARD/samples/02_crash.wav` replaces it
  (generated by `tools/samples/make_crash_wav.py` from the ROM data).
- **P1 S3:** `OSC_TYPE_PWM` 4u appended (`pwm`). `OSC_TYPE_MODLIST` 4 → 5
  (never stored). `OSC_BIND_PWM` 3.
- **P1 S4/S5:** Alkaline VCA overdrive + tone. Descriptor rows 29
  `instrument_drive` and 30 `alk_tone` appended. `ALK_TYP_PWM` 2u
  (`ALK_TYP_COUNT` 3). `ALK_WAVE_COUNT` 2 → 3 (Tri added as index 2).
- **P4:** PWM position law fix (position-indexed tables; `pos` 0 = 50 %,
  `pos` 127 = narrowest). Alkaline `wav` and `pwm` gain Tri (index 2).

Session 095 (Space effects, Colloid instrument, compressor improvements;
`095_SESSION_HANDOFF_LOG.md`):

- **P1:** Space effect types added: `dly` (Delay), `rvb` (Reverb), `ech`
  (Echo). All stored as `.fx` with the shared Space parameter keys.
- **P2/P3:** Colloid instrument type added (`col`, `.col`,
  `/Instrument/Colloid/`). 50 descriptor keys, 8 pages. Basic class (6th
  instrument type). `SD_CARD/Instrument/Colloid/init.col` ships with the
  card image.
- **P4 T3:** StereoFilter (`flt`) removed. Effect type IDs renumbered:
  CrumpBit 1, Delay 2, Reverb 3, Echo 4 (`EFFECT_TYPE_COUNT` = 5). Old
  `flt` files on card are parsed but map to `off`.
- **P2:** Sine table reduced from 4,096 to 1,024 points. Readers >> 22,
  fraction mask 0x3fffff.

Session 096 (Tetrakt instrument, Colloid extensions, MIDI note modes;
`096_SESSION_HANDOFF_LOG.md`):

- **P1:** Tetrakt instrument type added (`tkt`, `.tkt`,
  `/Instrument/Tetrakt/`). 64 descriptor keys, 8 pages. Basic class (7th
  instrument type). `SD_CARD/Instrument/Tetrakt/init.tkt` ships with the
  card image. Leading-part `.hcnames` headers accepted (same K11 rule as
  Alkaline). The `#types` header gains `tkt` as the 7th token.
- **P3:** Colloid descriptor table expanded to 59 rows (was 50). New
  oscillator types `wts` (wavetable scan) and `nos` (noise).

Session 097 (filesystem baseline fixes; `097_SESSION_HANDOFF_LOG.md`):

- **P3 §8:** `preset_startLoadApply(scene_mask)` replaces
  `preset_startDrumsetApply()` for runtime Loads — only applies the active
  Scene when the Load's destinations include it.
- **P3 §8.2:** `menu_loadSaveDropClick()` toggles `editModeActive` back on
  every OK drop; `menu_loadSaveOkRetry` holds and replays a refused OK
  (4 attempts, dropped by any user action).
- **P3 §9.2:** `filesystem_patternRealignPlayingTracks(scene_mask)` after
  Scene/Pattern/Bank Load prevents timing drift. Since S098 P2, a running
  Menu Scene, Pattern or Bank Load moves played tracks onto Scene 17 first,
  so the realign finds no track to adjust; it stays as a backstop for Loads
  posted while stopped and for the copy/clear reload job.
- **P3 §13:** Bank Save masks (`op_bank_save_written_mask`,
  `op_bank_scene_empty_mask`) set after `filesystem_start()`, not before.
- **P3 §14.3:** `menu_lcdOverlayRoom()` draws boot notices without blocking
  after audio starts (was 63 underruns from `lcd_waitForIdle()`).
- **P3 §14:** Background budget 25 → 30 µs/ms (3 % while playing).
- **P1:** `filesystem_saveGlobals_tick()` and `filesystem_saveMidiLearn_tick()`
  merged into `filesystem_safeTextWrite_tick(const fs_safe_text_write_t *w)`
  with two `static const` descriptors. Wrappers preserve the dispatcher.
  `filesystem_blockOpen()` / `blockOpenLfn()` / `blockOpenDirLfn()` →
  `filesystem_blockOpenMode(name, mode)`.

Session 099 (Advanced instrument types, chopped PWM, AutoSave trace fix;
`099_SESSION_HANDOFF_LOG.md`):

- **P1:** Advanced Colloid (`clx`, `.clx`, `/Instrument/ColAdv/`) and
  Advanced Alkaline (`alx`, `.alx`, `/Instrument/AlkAdv/`) instrument types
  added. `INSTRUMENT_TYPE_CLX` 7 (8th type, Advanced class) and
  `INSTRUMENT_TYPE_ALX` 8 (9th type, Advanced class). The `#types` header
  gains `clx` and `alx` as the 8th and 9th tokens. Engine map routes each to
  its Basic counterpart's engine. `SD_CARD/Instrument/ColAdv/init.clx` (63
  rows) and `SD_CARD/Instrument/AlkAdv/init.alx` (35 rows) ship with the
  card image. Colloid descriptors: 64 → 63 rows (after §10 simplification).
  Alkaline descriptors: 38 → 35 rows. Keys: `fx_type`, `fx_depth`,
  `fx_rate`, `fx_mix` (the old `chorus_*` keys no longer load).
- **P2 §3:** Nested Instrument Save freeze fixed. On refusal (filesystem
  busy), `menu_loadSaveDropClick(MENU_LS_CLICK_REFUSED)` restores
  `editModeActive`; `menu_loadSaveOkRowHoldable()` now admits nested
  Instrument Save. Same fix as S097 P3 for top-level Load/Save rows.
- **P3:** AutoSave trace starvation: three root causes fixed. Trace flush
  no longer runs ahead of the AutoSave writer in the background scheduler
  ladder. The AutoSave 5 s debounce + 128 B CRC chunk latency reduced.
  Diagnostic priority rule §0 established (binding, permanent; see
  `DEV_MODES.md`).

Session 103 (Katran instrument, Colloid mono route, release hold;
`103_SESSION_HANDOFF_LOG.md`):

- **P1–P5:** Katran instrument type added (`kat`, `.kat`,
  `/Instrument/Katran/`). `INSTRUMENT_TYPE_KAT` 9, the 10th instrument type,
  Basic class. The `#types` header gains `kat` as the 10th token.
  `SD_CARD/Instrument/Katran/init.kat` ships with the card image.

Session 101 (CPU/flash reductions, Spc spatializer;
`101_SESSION_HANDOFF_LOG.md`):

- **F1 `FS_OS=1`:** AsyncFATFS oversampling default changed from 0 to 1.
  `FS_OS=1` doubles the number of SD bytes pumped per `afatfs_poll()` call,
  halving directory-scan wall time. Flash saving: −36,896 B (the
  oversampling-0 specializations are compiled out). The `FS_OS` define in the
  build controls this; there is no runtime switch.
- **F3 stock tables merged:** `sawTable`, `recTable`, `alkTriTable` merged
  into `stockTableRows[31][1024]`; row-pointer macros select each. Saw and
  rec level 0 lifted from 0 to 1 (bit-exact zero suppressed). Flash
  −4,096 B.
- **F4 transients to card:** built-in 26,460 B click-loop array removed
  from firmware flash. Transient samples now live on the SD card at
  `SD_CARD/samples/LXR*.wav`. `TRANSIENT_USER_FIRST` changed from 1 to 2
  (index 0 = `{2}` silence, index 1 = `Snp`, index 2+ = card samples).
- **B1 SD poll burst:** `filesystem_drainPollEligible()` gates the 1 ms
  AutoSave drain poll burst: the burst runs only while `afatfs_isFlushed()`
  is false (a write is in progress). Saves ~6–8 k cycles/block when
  idle. `afatfs_isFlushed()` is a new read-only query on the AsyncFATFS
  cache (see `ASYNCFATFS_REFERENCE.md`).
- **P3 Spc:** `voiceSpace.c/.h` added (Spc voice chain spatializer). No
  filesystem changes; voice chain `chn` value 2 stored in instrument files
  as before.

AutoSave's hidden-record format, dirty ownership, and background writer are
authoritative only in `AUTOSAVE.md`. Development flags and diagnostic files are
authoritative only in `DEV_MODES.md`; this document names those facilities only
where they intersect the product filesystem.

Use this document to distinguish three things:

- Implemented now: root `Kit/NNN Name/` directory loading/saving, root
  `Instrument/` pool replacement into Scene-owned descriptor-indexed
  instrument parameter images, Kit/Instrument Morph Load, Kit/Instrument Morph
  Save, normal new-format Kit Save, root Instrument Save, root Scene
  Load/Save, 16-Scene root Bank scan/load/save, keyed settings.cfg,
  slot-ordered `.hcindex` name indexes for every Instrument type plus root Kit,
  Scene, and Bank, root `/.hcnames`, canonical eight-character name repair, a
  separate 2,048-byte non-Pattern validation stage, the reversible Instrument
  Load and InstrumentMrp `kit` rows backed by Preset's 129-byte RAM snapshot,
  and the root
  `/.hcprms1`/`/.hcprms2` AutoSave pair and boot readers, the 16 hidden
  Pattern A/B pairs specified in `AUTOSAVE.md`, and `.fx` v2 Scene/Bank Effect
  storage.
- Settled target shape: Bank, Scene, Kit, Pattern, Sample, Wavetable, Effect,
  Instrument, and `settings.cfg` filesystem layout.
- Not implemented yet: Effect library/browser persistence,
  crash-recoverable promotion into explicit Bank library files,
  descriptor-backed step automation playback,
  versioned/recoverable HCNAMES, and `/.hcrepair` roll-forward. The legacy
  `kitBrowser` map and File/Dir diagnostic caches are retired.

Historical session logs and drafts may describe older flat `.SND`/`GLO.CFG`
behavior. This file is the current source of truth for the intended filesystem
and current implemented state.

## Current Implementation Status

Implemented through Session 064:

- Normal kit loading scans root `Kit/` for numbered folders using asyncfatfs
  object iteration.
- Preferred kit folder names are `NNN Name`, for example `000 Init` or
  `001 Slak`.
- Compatibility kit folder names with a single underscore after the slot,
  `NNN_Name`, are accepted.
- FAT short-alias fallback accepts aliases beginning with a valid three-digit
  slot prefix, such as `000INI~1` or `001SLA~1`.
- Kit, root Scene, and root Bank scans store only the eight-character display
  name in the one generalized cache. A non-blank row is the slot-existence
  record; no per-slot presence, display-name, or short-alias arrays remain.
  Load reconstructs `NNN Name` and keeps any asyncfatfs alias only in
  operation-local scratch.
- The kit display name is the folder name after the three-digit slot prefix.
- `kitset.kcg` is parsed as the six-slot kit manifest.
- Six descriptor-keyed instrument text files are loaded from the kit folder.
- Root `Instrument/<type>/` is scanned one type at a time with asyncfatfs object
  iteration into the one shared 1,000-row alphanumeric browser cache. The cache
  is disposed between boot types; entering or changing the nested menu type
  opens that type's `.hcindex` directly, without a preliminary physical
  directory scan. Missing, empty, or structurally invalid metadata rebuilds
  only the selected type; fatal FAT/SD/read/scan/write errors remain errors.
  During a combined
  Kit/Instrument menu session the applicable index remains resident while
  payload validation uses a separate stage. Instrument rows use sorted
  positions; the cache is never multiplied by registry type.
  A selected file can then be loaded into one explicit Scene/voice slot.
- Loaded instrument values write into the active `scene_t.kit` descriptor
  images, not into the old flat `parameter_values[]` sound buffer.
- VOICE menu pages resolve through active instrument descriptor layouts in
  `Core/DSP/Instruments/*/*Parameters.c`.
- Preset/InstrumentManager applies descriptor image values back into the DSP
  runtime after load and menu edits.
- SceneData initializes every retained Instrument type before
  `instrumentManager_runtimeInit()` constructs the six tagged DSP members.
  Scene activation first clears outgoing targets and image-applies all six
  incoming types, then performs one all-source LFO/velocity rebind. Cold boot
  starts that exact ordinary Scene-switch worker after audio startup; no
  physical slot/type arrangement is assumed.
- Descriptor-backed Morph works from Scene-owned main/morph endpoint images.
- PERF Morph has been split into one Scene global setter plus six per-voice
  Morph amounts. The global Morph control bulk-sets the six per-voice values.
- LFO and velocity modulation can target active-slot descriptor parameters
  without hardcoded per-instrument parameter lists.
- LFO and velocity modulation can target the shared Scene modulation namespace:
  per-voice Morph targets `1vm..6vm` and Effect Morph `fxm` (Scene
  Decimation `srt` was retired in S075).
- Per-instrument `instrument_decimation` is a voice-local descriptor target and
  is morphable, modulatable, and marked automatable for the future automation
  pass.
- LFOs now expose two target selector pairs with shared oscillator settings and
  shared polarity.
- VOICE sub-pages can expose up to 16 descriptor cells as four-cell screens.
- Instrument registry metadata declares Basic, Advanced, and Choke loading
  policy. Drum/Snare are Basic; Cymbal is Advanced; HiHat is Advanced|Choke.
- Kit Load uses SEQ buttons as Scene target toggles; Instrument Load uses them
  as one-Scene selection. Load-menu SEQ LEDs show Scene step activity and blink
  the current target selection.
- Root Instrument parsing is staged. An active-Scene commit clears all current
  modulation owners before type replacement, rebuilds all six runtime Morph
  images, then normalizes and reinstalls all source target relationships.
- Filesystem Instrument parsing/staging never marks AutoSave. After Preset
  commits a successful root-pool Instrument into each destination, it marks
  that typed payload immediately; the RAM `kit` restore is non-marking.
  HCNAMES remains the independent identity/provenance owner and its deferred
  session rewrite is not a parameter-mutation hook.
- Kit Morph Load is a Load menu entry `Load:[KitMrp  ]`. It parses the same
  root Kit directory as normal Kit Load, but Preset copies source normal
  endpoint values into resident morph endpoints only for slots whose instrument
  types match. Mismatched source/destination slots are no-change.
- Instrument Morph Load is the nested Instrument Load type-row sibling for the
  currently loaded slot type only, shown as `<Type>Mrp`. It loads the selected
  root Instrument file through normal staging, then copies staged normal
  endpoint values into the destination slot's morph endpoint only when the
  slot type still matches. A successful compatible copy immediately marks only
  those Morphable destination endpoint bytes for AutoSave; it does not alter
  HCNAMES identity/source or the slot's Normal image.
  The Morph row label is the type label's first **five** characters followed
  by `Mrp`, so an eight-cell type name still shows the marker: `DrumMrp `,
  `HiHatMrp`, `CymbaMrp`, `AlkalMrp` (S093 P4).
- Normal `Save:[Kit     ]` writes the active Scene kit to the directory Kit
  format: a numbered `Kit/` folder, `kitset.kcg`, and six descriptor-keyed
  instrument files containing `[params]` and `[morph]`.
- Root Kit/Scene/Bank scan/load/save slot range is now direct `000..999`.
  Slot `000` is a real library slot for all numbered filetypes. Firmware
  library slot variables are `uint16_t`; voice slots remain byte-sized `0..5`.
- Root Instrument Save is implemented from nested Save-page VOICE mode. It
  writes one resident Scene voice to `Instrument/<stem.ext>` using the same
  descriptor-keyed instrument text writer used by Kit Save member files.
- SceneData retains no Bank, Scene, Kit, Instrument, filename, or stem text.
  Root `/.hcnames` is the resident identity authority. One 81-byte active
  identity block (BankData's Bank row plus filesystem's Scene, Kit, and six
  Instrument rows) survives while `.hcindex` owns the generalized cache.
  Instrument leaves are derived from an eight-cell identity/index stem and the
  registry type extension.
- Instrument text files accept `self` only for `lfo_target_voice` and
  `lfo_target_voice_2`. The parser resolves it immediately to the file's
  expected one-based destination slot; SceneData, Menu, Preset, and DSP runtime
  still see ordinary numeric voice selectors.
- Kit Save emits `self` for an LFO target voice when the stored numeric target
  equals the source instrument's own one-based slot. Cross-slot LFO targets
  remain decimal voice numbers.
- Descriptor-backed LFO targets use descriptor-owned parameter-domain metadata
  and apply temporary LFO-shaped values through the normal descriptor runtime
  writer. Negative polarity matches original LXR value-relative behavior in
  parameter space instead of subtracting a full raw runtime range.
- Scene settings now own per-voice `audio_out[6]`, `fx_send_amount[6]`, and
  `fader_setting[6]`. `kitset.kcg` never emits these values; legacy
  `audio_out=` lines are parse-only side data for old embedded Kits.
- Root Scene Load/Save is implemented for `Scene/NNN Name/` folders containing
  `sceneset.scg`, embedded `Kit <name>/`, exactly one `<Pattern name>.pat`,
  and the first optional `<Effect name>.fx` child. `effect_morph_amount` is
  optional in `sceneset.scg`.
  `sceneset.scg` never stores the Scene name.
- Root Scene and embedded Kit names originate in directory names, not fields of
  `scene_t` or `kit_t`. A successful root Scene Load publishes its Scene row
  inside the loader, accumulates the destination Scene mask in Menu, and the
  physical Load/Save exit now performs the existing deferred rewrite of the
  embedded Kit plus six Instrument HCNAMES rows. A Scene-to-Kit-family type
  boundary flushes first when needed so a later Kit payload cannot overwrite
  the operation-scoped identity block. Direct Scene/Bank transitions and
  deferred busy exits use the same writer; no second Scene-load writer exists.
- Root Bank scan/load/save uses the 16 resident Scene slots. Boot repairs,
  scans, and rebuilds `/Bank/.hcindex`, reloads it after Instrument index
  generation has disposed the shared cache, and tries BankData's restored slot
  (default 000) before root Scene/root Kit fallback. Empty Bank folders are
  valid and complete Bank selection before fallback.
- Bank-local Scene folders use two digits, `00..15`, not root-library
  three-digit numbering. Bank Save writes or removes every child named by its
  act/empty masks, and Bank Load iterates every requested/present local child.
  Both pages now use Replace (act on all 16 Scenes as they are) or Merge (act
  only on selected Scenes with pattern content); see the S082 Bank outcome
  table below.
- Scene/Bank Pattern files are exact binary PAT4 images. Version 1 placeholders
  and legacy v2/v3 text remain accepted for import only; current saves never
  emit them.
- `File`, `Dir`, and Save-only `sDir` menu diagnostics and their two 64-entry
  name caches are retired. Compatibility APIs return empty/failure without
  starting filesystem work.
- Kit, Instrument, and non-Pattern Scene validation share one independent,
  aligned 2,048-byte stage. The 9,000-byte name cache never aliases payload
  staging. Pattern streams directly to final Scene SRAM after Scene
  settings/Kit validation and commit.
- Instrument Load exposes a synthetic `kit` row above typed pool row `000`.
  Normal entry captures the original voice into Preset's 129-byte RAM snapshot
  (registry type plus the Normal and Morph parameter images) and retains one
  nine-byte label; no card file is written. Returning to `kit` rebuilds one
  `kit_instrument_slot_t` on the stack through
  `instrumentManager_resetSlot()` plus exactly the cells the former temp file
  carried, then commits it through `preset_startInstrumentApplyImage()` to the
  same destination Scene mask, without the whole-Instrument AutoSave mark.
  InstrumentMrp displays the selected slot's HCNAMES name directly and
  restores only the Morphable Morph endpoint cells through the shared Morph
  commit tail. Type, Normal image, HCNAMES name/source, and routing remain
  unchanged. `.hctmp.<ext>` files left by older firmware stay excluded from
  name repair and `.hcindex` (they are safe to delete). Entry, voice change and
  `kit` restore therefore perform no SD access.
- Explicit Scene/Bank OK commands keep `...`, cursor suppression, and the
  Menu input gate active through payload/HCNAMES work, shared runtime apply,
  and one final read-only reload of the unchanged root `.hcindex`. A pure Load
  does not physically scan or rewrite that index. Kit/Scene/Bank Saves alone
  own physical parent rescan plus complete index rebuild after namespace
  mutation. The final direct Scene/Bank index callback snapshots its terminal
  result and acknowledges the filesystem facade before it releases `...`; this
  returns the facade to `IDLE` so the deferred trace and AutoSave writers can
  run after Load-page exit.
- Entering top-level Load:Bank is not ready when `/Bank/.hcindex` alone has
  loaded. Menu immediately scans the highlighted Bank's immediate `00..15`
  children and holds input until that callback publishes the selectable mask.
  Only an accepted explicit OK request enters `...`.
- All four typed Instrument `.hcindex` files (`Drum`, `Snare`, `Cymbal`,
  `HiHat`) are generated at boot, not only `Drum`. The previous silent
  failure and its fix are described under "Slot-ordered `.hcindex` name
  indexes" below.
- macOS AppleDouble resource-fork files (`._<name>.<ext>`) are filtered at
  the lowest filesystem layer, `afatfs_findNextObject()`
  (`ASYNCFATFS_REFERENCE.md`), and are invisible to every directory
  consumer in the system — repair, scan, index, save, and load.
- `/.hcnames` writes use the same atomic temp-file safe-write pattern as
  `settings.cfg` and the `.hcprms` A/B pair, and rows carry an optional
  third `\tR` column (the AutoSave "refreshed" witness). See "Root
  resident-name register" below and `AUTOSAVE.md` for the flag's
  AutoSave-side semantics.

Current bridges and limitations:

- `SCENE_COUNT` is 16. There is no second full resident Scene. Filesystem owns
  a 2,048-byte non-Pattern stage containing either one Kit, one Instrument
  candidate, or Scene settings plus embedded Kit.
- Live Pattern storage is the Session 062 dynamic address-array/pool/bitmap
  system, now wrapped in `pat_scene_region_t` (10,519 B × 16 = 168,304 B).
  The v4 binary PAT4 format (10,656 B) serializes the complete address array,
  pool, bitmap, and per-track parameters with CRC32C integrity. Root Pattern
  Save/Load, embedded Scene Save/Load, and Bank Save/Load all use the v4
  format. The v3 text bridge is removed from Scene/Bank paths. Root Pattern
  Load supports multi-Scene fan-out via
  `filesystem_requestLoadPatternForScenes()`. Session 064 Pattern AutoSave
  persists each Scene independently in hidden root PAT4 A/B pairs.
- `FS_FILE_KIT` save now routes to the new Kit directory writer. The old flat
  `.snd` Kit writer is no longer the normal Kit Save path.
- `FS_FILE_MORPH` load/save still uses the legacy `.SND` morph-kit path.
- Globals load/save through root keyed-text `settings.cfg` version 1. Legacy
  `glo.cfg` is retired and is not a fallback input.
- Root Effect library-pool browsing remains deferred; Scene/Bank Effect child
  load/save is implemented by the Session 072 ST6 `.fx` path. Root
  Instrument, root Scene, and 16-Scene root Bank load/save exist.
- Descriptor-backed LFO and velocity modulation runtime paths are in place for
  direct descriptor targets, voice-local decimation, per-voice Morph, and Scene
  Decimation. LFO direct descriptor overlays now go through descriptor-domain
  adapters; the remaining target-runtime gap is step automation.
- (Historical, closed.) `AutomationNode` and the old narrow-ID step automation
  path were removed (commit `eb9ec46`); step automation uses the canonical
  9-bit targets in PAT4 (`PATTERN_DYNAMIC_STACK.md`).
- New Scene modulation target IDs are runtime/menu IDs. Scene folders persist
  Scene mix/routing settings in `sceneset.scg` and the Scene-owned Effect in
  one `<name>.fx` child (v2, Session 072).
- The 16-Scene workspace, present/edit masks, and linked Scene/Pattern PERF
  selection are implemented. The hidden A/B scalar AutoSave reader/writer and
  committed Load/Save publication exist as specified in `AUTOSAVE.md`;
  explicit-Bank promotion, root Effect browsing, and a separate background
  staging Scene remain future work.

## Root Layout

Settled target root directories:

```text
Bank/
Scene/
Kit/
Pattern/
Sample/
Wavetable/
Effect/
Instrument/
```

Settled target root file:

```text
settings.cfg
midilrn.cfg        (S083: MIDI Learn table; absent until the first Learn)
/.hcnames
/.hcprms1
/.hcprms2
/.pat00a ... /.pat15a
/.pat00b ... /.pat15b
```

### Slot-ordered `.hcindex` name indexes and the single SRAM cache

`.hcindex` is a directory-local name index, not an opaque root boot marker.
Firmware creates or rebuilds these files from physical directory scans:

```text
Instrument/Drum/.hcindex
Instrument/Snare/.hcindex
Instrument/Cymbal/.hcindex
Instrument/HiHat/.hcindex
Kit/.hcindex
Scene/.hcindex
Bank/.hcindex
```

Instrument indexes contain 1..1,000 compact, strictly increasing display stems,
one per line. A valid stem is 1..8 printable characters, contains at least one
  non-space character, is unique, and is not the selected type's reserved
  `.hctmp.<ext>` display (legacy files only; firmware no longer writes it) or
  generated short-alias form. Blank, non-printable,
overlength, duplicate, unsorted, and reserved rows invalidate the complete
typed index. Kit, root Scene, and root Bank indexes are slot ordered from 000
through 999; each line contains only the eight-character display name,
including blank lines for absent slots. The line number supplies the
three-digit slot prefix when Load/Save reconstructs `NNN Name`.

`fs_list_cache_name[1000][9]` is the one 9,000-byte browser-index cache. Its
active domain tag and count are separate small fields; it contains one typed
Instrument or numbered-library `.hcindex` domain. HCNAMES uses the dedicated
`hcnames_name_mirror[161][9]`, not this browser cache. No per-instrument-type,
per-library, presence, or open-alias cache is permitted. The legacy
`kitBrowser` compatibility map was retired in Session 042; Kit occupancy is
the active slot cache/index row.

The cache and payload stage are independent. An accepted Kit, Instrument, or
Scene payload may parse into the 2,048-byte `fs_stage_workspace` while the
active index continues to provide browser names. The rejected cache/stage union
erased index rows during request setup and produced blank `.hcindex` files,
`KitL00`, and scroll failures; it is not the current architecture.

Boot scans and writes Kit, root Scene, and root Bank indexes before audio
starts. Instrument types are then scanned/written one at a time. Because that
disposes the shared cache, boot reloads `/Bank/.hcindex` before selecting the
initial Bank. A successful Kit, Scene, or Bank Save performs the same physical
directory rescan and complete index rewrite before invoking the original Save
completion callback, so a newly created or renamed directory is immediately
visible without restarting.

Runtime Instrument browsing opens the selected type's `.hcindex` directly.
A valid file publishes its compact cache without a physical prescan. A missing,
empty, or structurally invalid file transfers the accepted request into the
existing selected-type physical scan -> index write -> sync chain, then invokes
the original callback once. Fatal FAT/SD state and real read, scan, close, or
write failures publish `FS_STATUS_ERROR` and never authorize repair. Menu
acknowledges either terminal result before releasing its storage owner; failure
clears the unusable cache and cancels any deferred Instrument payload request.
`tools/verify_instrument_indexes.py <card-root>` is the read-only host check for
the four registered typed directories and exact row/file correspondence.

**Boot Instrument `.hcindex` fix (Session 060).** Before Session 060, only
`Instrument/Drum/.hcindex` was ever generated at boot; the same
`filesystem_createBootIndexBlocking()` loop (`filesystem.c:23830`) iterates
all four registry types in order (Drum, Snare, Cymbal, HiHat) but bailed
silently after the first failure because its return value was discarded at
`main.c:727`. Root cause: macOS AppleDouble files (`._<name>.<ext>`, see
`ASYNCFATFS_REFERENCE.md`) passed the boot repair step's suffix-only type
classification but produced an empty display stem, causing the repair's
fallback canonical-name builder to collide and abort the entire instrument
repair pass before any scan or index write could run for any type. The fix
is layered: `afatfs_findNextObject()` now filters `._`-prefixed objects
system-wide (the primary fix — see `ASYNCFATFS_REFERENCE.md`), and the
repair step's stem-usability guard (`filesystem_repairBuildCandidate()`,
already present in the scan step) closes the same gap as defense-in-depth.
Two independent hygiene items from the same investigation were **not**
applied this session and remain open: normalizing the scan tick's
`/Instrument/` open from `AFATFS_MATCH_CASE_SENSITIVE` to
`AFATFS_MATCH_CASE_INSENSITIVE` (`filesystem.c:19636`), and checking
`filesystem_createBootIndexBlocking()`'s return value at `main.c:727` so a
future boot-index failure is observable instead of silent. See
`S060_HCINDEX_FIXUP.md` for the full candidate-elimination trail and
`AUTOSAVE_TEST_CASES_LOAD_SAVE_REVISIONS.md` for the retained forward test.

### Root resident-name register: `/.hcnames`

HCNAMES is resident identity, not a directory browser. It has 161 fixed
logical rows (expanded from 145 in Session 072 ST6):

```text
row 0          Bank
rows 1..16     resident Scene 0..15
rows 17..32    embedded Kit for resident Scene 0..15
rows 33..128   six Instruments per Scene
                row = 33 + scene * 6 + voice
rows 129..144  Pattern for resident Scene 0..15
                row = 129 + scene
rows 145..160  Effect for resident Scene 0..15
                row = 145 + scene
```

`FS_RESIDENT_NAMES_ROW_COUNT` and `AUTOSAVE_HCNAMES_ROW_COUNT` are both 161.
HCPR format v2 aligns its APIs/reader with this schema without changing its
34,768-byte scalar geometry; Pattern identity remains in HCNAMES rather than
HCPR payload cells. `filesystem_residentPatternRow(scene_index)`
returns `129 + scene_index`.

The first line is a header declaring the instrument type vocabulary:
`#types<TAB>drm<TAB>snr<TAB>cym<TAB>hat\n`. The tokens are instrument file
extensions in instrument_type_t enum order. If the header does not match the
firmware's registry, the file is invalid and must be regenerated.

Data rows follow (161 rows, 0..160):
Bank/Scene/Kit rows (0..32) use `name<TAB>source[<TAB>R]\n`.
Instrument rows (33..128) use `name<TAB>source<TAB>type[<TAB>R]\n`,
where `type` is a mandatory three-character token (drm/snr/cym/hat)
identifying the Instrument's typed directory. A missing or unrecognized
type token on an Instrument row fails the read.
Pattern rows (129..144) use `name<TAB>source[<TAB>R]\n` — the same format as
Bank/Scene/Kit rows, with no type field. One row per resident Scene.
Effect rows (145..160) use the same non-Instrument format and inherit through
the owning Scene; Effect rows do not accept the Pattern-only `@` source.

`name` is at most eight printable characters and may be empty; `source` is
`-` (inherit), `?` (unknown), `000` through `999` (direct root slot), or `@`
(direct root Instrument stem). The refresh witness is the optional field
immediately after the source column (third field for Bank/Scene/Kit/Pattern
rows, fourth field for Instrument rows): exactly the byte `R`; its presence
marks the row "refreshed" — see `AUTOSAVE.md` "HCNAMES atomic safe-write and
the refreshed flag" for what sets and clears it and why. Its absence is
backward compatible with every pre-Session-060 file. The fixed row class
supplies the namespace for a numeric slot. The 161-by-`uint16_t`
filesystem-owned source register follows Instrument -> Kit -> Scene -> Bank
until it finds a direct
source or reaches ordinary boot fallback. S082 adds two Scene-row-only source
tokens (rows 1..16 only):

| Token | Register value | Meaning |
|-------|----------------|---------|
| `bNNN` | `FS_RESIDENT_SOURCE_BANK_CHILD_BASE` (0x1000) + NNN, up to `…_END` 0x13E8 | This Scene's content is child NN (the row's own Scene index) of root Bank NNN, a Bank other than row 0's. Written for Scenes a Merge Load kept and for resident Scenes a Bank Save did not write. |
| `x` | `FS_RESIDENT_SOURCE_EMPTY` (0x1ffb) | The Scene was intentionally emptied (Replace Load, or non-present at a Replace Save). |

Both values sit in the 13-bit value field, above the direct slots 0..999 and
below the specials 0x1ffc..0x1fff, so the REFRESHED (0x2000) and DIRTY
(0x8000) flags are untouched. The resolver treats them as terminal sources.
The boot reader treats `x` as an empty Scene with no Case-3 notice and enters
`Bank/NNN <name>/NN <scene>/` for `bNNN` through the boot-resident Bank
`.hcindex` (unresolvable → Case 3). The HCNAMES-authoritative boot loader
extends the effective present mask from Scene rows (`b` sets the bit, `x`
clears it except for the active Scene). AutoSave carries the values as
ordinary `uint16_t` source fields. A legacy name-only line remains
readable as unknown; malformed extended records fail the read rather than
silently inheriting. The name cache remains space-padded and NUL-terminated.

Changing a row can change its physical byte length. Every targeted update
therefore reads all 161 name/source pairs into the shared cache/register,
overlays only the rows owned by the successful action, rewrites the complete
file, closes, and uses the normal flush gate. A staged source survives that
reread until the close succeeds, preventing stale on-card provenance from
overwriting a newly committed load. A missing file can be created by a targeted update from
blank rows plus the rows that action has proved valid, but only after a complete
case-insensitive root scan has proved zero matching HCNAMES entries. A NULL
read-open result is not proof of absence: one folded match permits one read
retry; multiple matches or any root-open/finder/close/FAT failure return an
error and authorize no creation or automatic repair.

As of Session 060, "rewrites the complete file" means the same atomic
temp-file safe-write `settings.cfg` and `.hcprms1/2` already use: stream all
161 rows to `.hcnamtmp` (`FS_RESIDENT_NAMES_TEMP_FILENAME`), close, sync the
temp durable, remove the old live `.hcnames`, rename the temp into place,
then take the final flush-gate sync. Every write path was converted — boot
full-write, runtime targeted update, Bank Load, Bank Save, and the new
AutoSave-driven post-drain convergence write (`AUTOSAVE.md`) — so a power
loss during any HCNAMES rewrite leaves either the intact prior register or a
recoverable `.hcnamtmp`. A boot recovery prelude inside
`filesystem_ensureAutosaveFiles_tick()` runs before any code path opens
`.hcnames` for read: it validates a leftover `.hcnamtmp` (the exact `#types`
header plus exactly 161 parseable rows) and either promotes or discards it, mirroring the
`settings.tmp` recovery prelude below.

A `.hcnamtmp` is current only when it starts with the `#types` header line
declared above; a pre-header temp or one with fewer/more vocabulary tokens
is discarded like any malformed temp.

Normal boot does not regenerate HCNAMES from resident SRAM. Scene identity is
not stored in `scene_t`, so a snapshot after a mask-selective Bank Load would
erase unselected Scene rows. Session 061 adds one precise exception: a
validated Bank-matching HCPR winner may regenerate absent/corrupt HCNAMES from
its own complete identity/source/type fields, marking all rows refreshed before
the winner reader proceeds. The HCNAMES-authoritative reader never uses this
exception because it has no valid register authority to start from.

The only active identity strings outside the cache are exactly 81 bytes:
BankData's 9-byte Bank name plus filesystem's 72-byte Scene/Kit/six-Instrument
block. Kit/Instrument menu entry reads one Scene's seven-row block once and
later loads the needed index. Normal actions edit those rows and accumulate a
dirty Scene mask; family exit performs at most one HCNAMES update. Scene menu
entry borrows one Scene row. Bank Load/Save borrow the complete HCNAMES image.
Bank Save rebuilds `/Bank/.hcindex` before releasing its filesystem callback
because Save may mutate the root namespace. Bank Load publishes its completed
payload result after HCNAMES is durable; Menu applies the selected Scene and
only then reloads the unchanged `/Bank/.hcindex` read-only as the explicit
command's final step.

Known UI durability/timing risk: Kit/Instrument HCNAMES publication is still
normally deferred to family/page exit even though changing the selected
browser item can dispose or reassign the `.hcindex` cache, and page exit can
leave the old screen visible while storage remains busy. A future revision
must snapshot/queue HCNAMES before such cache handoff without blocking repaint.
Names must be blank while the current index is not ready; `Empty` is reserved
for a valid index that proved absence. The full test and latest-selection-wins
preview contract is in `AUTOSAVE_TEST_CASES_LOAD_SAVE_REVISIONS.md`.

**Session 061 invariant: every committed Load or Save must mark, in
`/.hcnames`, the object it committed and every child it committed, for every
destination.**

- **Bank Load/Save** — the Bank row and, for every child Scene, the Scene
  row, its Kit row, and all six Instrument rows.
- **Scene Load/Save** — the Scene row, its Kit row, all six Instrument rows,
  the Pattern row, and the Effect row of every destination Scene.
- **Kit Load/Save** — the Kit row and all six Instrument rows of every
  destination Scene.
- **Instrument Load/Save** — its own Instrument row.

"Mark" means three things at once:

1. the **name cell** carries the committed object's true display name (the
   name the physical directory/file was just read from or written under);
2. the **source cell** carries the committed provenance (direct numbered
   slot, `-` INHERIT, or `@` INSTRUMENT_DIRECT);
3. the **refreshed witness** (`R`) is set on every marked row so the
   autosave writer treats the freshly committed payload as unproven until
   the drain captures it.

All three are staged before the one deferred HCNAMES rewrite so the old
register image cannot overwrite them (`FS_RESIDENT_SOURCE_DIRTY_FLAG`
protection in `filesystem_cacheResidentRecord()`), and they are published
through the single shared register writer. Scene actions publish the
complete committed hierarchy: the Scene-op register overlay
(`filesystem_cacheCurrentResidentSceneNames()` plus
`filesystem_cacheCurrentResidentSceneChildNames()`) replaces the Scene row
and, from the commit-staged identity store, the Kit row and six Instrument
rows of every selected destination. Scene Load stages the refreshed witness
at the shared loader's successful terminal boundary after Pattern/Effect
(alongside the Bank per-child equivalent); Scene Save stages it with its
source staging. This closes the Session 061 failure in which a root Scene
Load published only Scene-row names, leaving a previous Bank-embedded Kit
name in the Kit row; the boot reader's Case-2 narrow Kit path then built a
folder that did not exist in the library Scene and invalidated it
(`knowledge_files/log_archive/061_SESSION_HANDOFF_LOG.md`). Pattern and Effect
rows are now part of the Scene action's marked-children block. Pattern rows
use the PAT4 child identity and Effect rows use the named `.fx` child identity;
both are refreshed together with the Scene/Kit/Instrument hierarchy.

**Session 061 matching-winner boot load.** With AutoSave ON, boot stage 10b
validates both HCPR candidates before the canonical Bank request. If the
selected valid winner matches `settings.cfg`'s Bank,
`filesystem_autosaveBootReaderBlocking()` applies its Bank section and
evaluates every present Scene's Scene/Kit/six-Instrument rows. A row without
`R` is Case 1 and applies the winner payload; a refreshed resolvable row is
Case 2 and narrow-loads only that library level; a refreshed row that cannot be
resolved or loaded is Case 3 and empties the whole Scene. Numeric Instrument
sources are invalid only when the Instrument row supplied them directly;
numeric sources inherited from Kit/Scene/Bank are valid. The reader loads each
accepted Scene's Pattern best effort because HCPR has no Pattern bitmap, and
defers all dirty publication until mutation tracking is enabled. The full API,
policy, and diagnostic contract is in `AUTOSAVE.md`.

**Session 061 Phase 2: the HCNAMES-authoritative boot load.** Boot stage
11 has a middle path between the winner reader and the canonical
wholesale Bank Load: when no Bank-matching `.hcprms` winner restored,
`filesystem_bootHcnamesAuthoritativeLoad()` (main.c) parses `.hcnames`
and uses it to construct the entire resident state, but only when both
special-case checks hold:

1. **Bank agreement:** the register Bank row (row 0) carries a direct
   numeric slot equal to the settings.cfg boot Bank (`bank_restoreBankSlot()`).
2. **All refreshed:** every one of the 161 register rows carries the `R`
   witness.

This is the state "load a Bank in the menu, load more library items into
it, power off before exiting the menu" leaves behind (the page guard
holds the autosave writer, so `.hcprms` stays stale while `.hcnames` is
rewritten synchronously by every completed action). The authoritative
path never consults `.hcprms`. It narrow-loads the Bank container
(`filesystem_bootNarrowLoadBank()`: child scan builds the 00..15 present
mask, `bankset.bcg` supplies active Scene and voice-edit mask, BankData
is committed), then resolves every present Scene's nine rows in order
(Scene -> Kit -> six Instruments) with the same shared resolver the
winner reader uses (`filesystem_bootReaderResolveResidentRow()`): a row
whose source lands on the Bank row loads from `Bank/NNN/NN name/`, any
other direct source loads from its Scene/Kit/Instrument library
container through the single-level narrow loaders, and an unresolvable
child applies the unbreakable rule — the whole Scene is emptied
(`filesystem_bootReaderEmptyScene()`), noticed, and never partially
assembled. Patterns load per non-emptied present Scene; the register is
rewritten only when a Scene was emptied (or a `.hcnamtmp` prelude was
adopted); and the whole-Bank dirty replay latch plus the standard `Q`
trace summary are emitted. If either check fails or any hard I/O failure
occurs, the function returns 0 and the canonical ladder runs unchanged
(including its empty-Bank and no-Bank Scene/Kit fallback semantics).
`SD_CARD_READER_9` hardware-accepted this path from the Bank-plus-four-Scene
fixture: all 128 rows succeeded as Case 2, summary value was `0x0000ffff`, no
Scene was emptied, and HCNAMES `R` state agreed with every HCPR object mask.
The durable implementation record is
`knowledge_files/log_archive/061_SESSION_HANDOFF_LOG.md`.
`settings.cfg` replaces legacy `GLO.CFG`/`glo.cfg` as the current system-settings
file. It stores allowlisted system-level settings and the active Bank number,
not the Bank display name. At boot, the current firmware reads this numbered
Bank selector; legacy glo.cfg is not attempted.

The current writer emits keyed text with:

    format=helicase.settings
    version=1
    active_bank=<0..999>
    autosave=<0|1>

The remaining accepted/written keys are bpm, ext_sync, quantisation (0..5;
5 = `trk` since S081),
midi_chan_global (S083: 0 = off, 1..16), midi_filt_tx, midi_filt_rx,
midi_routing (S083: 0..7 = off UtD DtD DtU bth DtA AtD all),
screensaver_on_off, bar_reset_mode, prescaler_clock_in,
prescaler_clock_out1, prescaler_clock_out2, follow, and osc_wave_interp, and
since Session 080 `perf_btn_lt`, `perf_note_lt`, `perf_btn_rt`,
`perf_note_rt`, `scd`, `qcd`, `qac` (writer cases 17..23; defaults 0; the
`perf_btn_*` range is 0..14 since S084 P3 and older values are not
migrated), and
since the S083 follow-up `perf_vel_lt`, `perf_vel_rt` (cases 24/25: the
SHIFT+REC `pv<`/`pv>` overlay roll velocity rhythm, a packed roll-rhythm
byte as the step `rtm` special, 0 = off; the menu snaps an unlisted byte and
the roll treats an invalid one as off). The complete writer schema is 26
fixed data lines, then the `lines=26` terminator (24 before the S083
follow-up, 17 before S080; an older file loads with the new keys at 0). MIDI Learn rows are not in `settings.cfg`:
they live in `midilrn.cfg` (below). A `learn=` line left by the first S083
build is an unknown key, ignored on load and dropped by the next settings
write (no migration); a settings load does not touch the Learn table.
Load sanitizes out-of-range S080 values to 0: `qac` > 8,
`qcd` > 17, `scd` > 9. Value meanings: `scd` 0..9 = ins 1/8 1/4 1/2 1b 2b 3b
4b ens enl; `qcd` 0..17 = ins 1/8 1/4 1/2 1b..9b 12b 15b 16b ens enl; `qac`
0..8 = nrm mut mrp res u+r o+r mmr rld r+r. P1-era files storing qac 3/4 or
qcd 8/9 read with the new meanings (no migration). `bar_reset_mode` is the
one PC reset (pcr): with it on, direct and chain-fired scene changes restart
the tracks. Legacy `scene_source_NN` keys are
accepted and ignored so an existing settings file migrates without becoming an
error; provenance is now owned only by HCNAMES.
Unknown or out-of-scope keys are not a way to restore Scene state. In
particular, Morph, per-voice Morph, and Scene decimation belong to Scene
payloads, not global settings.

`settings.cfg` has a safe-write backer as of Session 057: the one-second
revision/debounce writer serializes to a plainly-visible sibling temp file
(`settings.tmp`, `STORAGE_SETTINGS_TEMP_FILENAME`), calls `afatfs_sync()` to
make it durable, then removes the old `settings.cfg` and renames the temp
file into place. A boot-time recovery prelude runs before the normal settings
load: a leftover `settings.tmp` is validated with the same
`filesystem_parseSettingsLine()` parser plus a self-checking terminator line
(`lines=N` with N = the number of data lines before it; 26 since the S083
follow-up, 24 since Session 080, 17 before) and either promoted (valid) or discarded
(invalid), leaving the prior `settings.cfg` untouched either way. Hardware-
tested via a deliberate mid-promotion power-cut simulation
(`057_SESSION_HANDOFF_LOG.md` §6). This is the same temp+sync+promote pattern
AutoSave's `.hcprms1/2` already use.

### `midilrn.cfg` — MIDI Learn table (S083)

The device-wide MIDI Learn table (`MIDI_SPEC.md` §6) is its own root
keyed-text file, so each Learn is written at once without rewriting
`settings.cfg`:

    format=helicase.midilearn
    version=1
    learn=020,g,v1,drm,filter_freq
    learn=023,g,scn,1vm
    lines=4

- **Rows:** `learn=CCC,<g|v>,<v1..v6|fx|scn>,<type>,<key>` (Scene rows omit
  `<type>`), at most 128. An unresolvable row is written as a `#` comment so
  the count stays exact. `lines=N` counts every line before it (2 + rows).
- **Write:** every stored or replaced Learn row rewrites the whole file, with
  no debounce: `midilrn.tmp` (`STORAGE_MIDILEARN_TEMP_FILENAME`), sync, remove
  the old `midilrn.cfg`, rename (`FS_INTERNAL_OP_SAVE_MIDILEARN`, error code
  `MlrS`, stall code `MlWr`). A refused Learn (`FUL`) writes nothing.
- **Write timing:** the write starts on the first idle `filesystem_tick()`
  after the boot gate (`filesystem_enableRuntimeSettingsWrites()`). It waits
  for any running operation (AutoSave, a Load/Save command, a background Bank
  load), for copy/clear suspension, and for `menu_isLoadSaveCommandActive()`.
  It runs before the debounced settings writer. A Learn made during a write
  queues exactly one more write. A failed write retries once; after that it
  waits for the next Learn.
- **State:** `fs_midilearn_write`, 1 B (PENDING, RETRIED).
- **Boot:** `main.c` runs `FS_INTERNAL_OP_LOAD_MIDILEARN` (boot code
  `MLRNLOAD`) right after the `settings.cfg` load, before audio.
  - A leftover `midilrn.tmp` is validated: no format/version error, and the
    last line is `lines=N` with N = lines − 1. A valid file is promoted
    (remove `midilrn.cfg`, rename); an invalid one is discarded.
  - The table is then cleared and `midilrn.cfg` is read.
  - A missing file is an empty table: a card has no file until its first
    Learn.
  - Malformed rows, lines without `=`, comments and unknown keys are
    skipped. Only the recovery prelude checks `lines=`, so editing the file
    by hand is safe.
  - A wrong `format`/`version` empties the table. A read error, such as an
    over-long line, keeps the rows read so far.
  - The load always completes DONE: a Learn file never fails boot.
- **Trace:** DEV_MODE_LOGGING stage `m` (write result, recovery outcome,
  load result; `DEV_MODES.md`).

Root-level entries outside the recognized list are ignored by normal
loader/browser code.

### Copy/clear: name-buffer loan and the `HNcU` update (S075)

- **Name-buffer loan.** `filesystem_borrowNameCacheScratch()` lends the whole
  9,000 B `.hcindex` name cache to copy/clear while an operation runs (only
  when the facade is idle). It is tagged `FS_NAME_CACHE_COPYCLEAR`, so every
  browser accessor reports "not loaded". While it is lent, cache disposal
  requests are ignored and `filesystem_start()` refuses every operation except
  the copy/clear name write (callers see the normal busy refusal).
  `filesystem_returnNameCacheScratch()` clears it; Load/Save reloads its index
  on the next entry.
- **Suspension.** While `copyClear_backgroundSuspended()` is nonzero,
  `filesystem_tick()` admits no background writer: `settings.cfg`,
  `midilrn.cfg` (S083), both trace
  flushes, the deferred Load/Save HCNAMES flush, scalar AutoSave, and both
  Pattern AutoSave drains. A writer already running finishes; dirty marks keep
  accumulating; the scalar writer resumes on its 250 ms continuation deadline.
- **`FS_INTERNAL_OP_UPDATE_HCNAMES_COPY` (`HNcU`).**
  `filesystem_requestCopyResidentNames(cb)` runs the shared resident-name
  update transaction: read `/.hcnames`, then (phase 3, or phase 7 for the
  failed-read bootstrap) `filesystem_cacheCopyClearRemap()` copies the
  original 161 names and sources to offsets 256 and 1,705 of the lent buffer
  and applies the remap held at offset 0 (`remap[row]` = original row whose
  name and source token the row takes; 0xFF unchanged; 0xFE content changed,
  name kept). Copied rows lose their refreshed flag `R`, so the boot reader
  never reloads a library object over pasted content. The register is then
  written to `.hcnamtmp` and swapped in as for every other update. Instrument
  type tokens are formatted from the resident slot and follow automatically.
  On a card error the previous `.hcnames` stays.
- `filesystem_identityRow(cls, scene, slot)` exposes the fixed row of a
  Scene/Kit/Instrument/Pattern/Effect identity; `FS_HCNAMES_ROW_COUNT` (161)
  is asserted against `FS_RESIDENT_NAMES_ROW_COUNT`.

## AsyncFATFS Directory Navigation

The underlying asyncfatfs layer uses a state-machine approach to navigate directories and open files. When writing filesystem traversal logic, several critical rules apply:

- **Case Sensitivity vs Insensitivity**: FAT filesystems are fundamentally case-insensitive but preserve case in Long File Names (LFN). When opening directories created by a user (e.g., instrument type folders like `Drum` or `Snare`), use `AFATFS_MATCH_CASE_INSENSITIVE` with `afatfs_opendir_lfn()` to tolerate manual lowercasing. Use `AFATFS_MATCH_CASE_SENSITIVE` only when strictly requiring an exact UI string match.
- **Directory Creation**: `afatfs_mkdir_lfn()` behaves as "open or create". If the directory exists, it resolves the handle; if missing, it creates the LFN fragments and generates an 8.3 alias. `afatfs_opendir_lfn()` strictly searches for an existing directory and will safely fail (return a NULL handle) if it does not exist.
- **Asynchronous Parent Traversal (`afatfs_chdirParent`)**: 
  - **WARNING:** `afatfs_chdirParent()` returns an `afatfsOperationStatus_e` enum (`SUCCESS` = 0, `IN_PROGRESS` = 1, `FAILURE` = 2), NOT a boolean.
  - Do **not** evaluate it as `if (!afatfs_chdirParent())`. Because `SUCCESS` is `0`, `!0` evaluates to true, which can cause state machines to incorrectly early-return upon success and get trapped in infinite traversal loops.
  - Correct usage must check explicitly: `if (st == AFATFS_OPERATION_IN_PROGRESS) return;`.
- **Absolute Root**: To jump back to the absolute root of the SD card, use `afatfs_chdir(NULL)`. This synchronously resets the global `afatfs.currentDirectory` to the FAT root directory without requiring an asynchronous block.

## Numbered Folders

`Bank`, `Scene`, `Kit`, and `Wavetable` contain meaningful numbered
subdirectories. Numbered folders use this form:

```text
000 <name>
001 <name>
002 <name>
003 <name>
...
```

The numeric prefix is the direct library slot number shown in the UI. Slot
`000` is a real slot, not a sentinel. Numbers do not need to be contiguous.
Browsers should scan slots sequentially and show missing slots as empty, for
example `003: Empty` when slot 3 has no matching folder.

Names after the numeric prefix are user-facing labels. The preferred separator
after the three-digit slot number is a space, as in `000 Init` or `001 Slak`,
but loaders may accept an underscore for compatibility with older generated
folders, as in `000_Init` or `001_Slak`. Spaces inside the displayed name are
valid. The numeric prefix is authoritative for slot order; folders should not
be sorted only by full filename.

For root Kit/Scene-style libraries, `NNN` is direct on disk and maps to the
same firmware library slot number. Do not add or subtract 1 for browser/library
slot identity. This is separate from instrument file voice coordinates, which
remain one-based `1..6` inside instrument text schemas.

### Canonical eight-character repair

Before root Kit/Scene/Bank index publication, the blocking index wrapper repairs
the selected namespace, rescans the physical parent, and writes `.hcindex` from
the repaired scan. Instrument boot indexing repairs each registry type before
its typed scan. Bank Load performs selected-Bank child repair as an internal
preflight and then continues into payload loading under the original callback.

Canonical physical components are:

```text
root numbered directory  NNN <up to 8 display characters>
Bank-local Scene         SS <up to 8 display characters>
typed Instrument         <up to 8 stem characters>.<extension>
```

Repair owns only one old/new candidate and one suffix retry. It closes iterator
ownership, renames one component, calls `afatfs_sync()`, and rescans from disk.
Trailing fixed-width display padding is trimmed when building FAT components.
When the canonical target collides, decimal suffix digits replace the shortest
possible tail inside the eight-character display stem.

`Instrument/<type>/.hctmp.<ext>` is legacy product scratch. Firmware no longer
writes it (S090 P1 replaced it with Preset's RAM snapshot), but the reserved
name filter and repair/index exclusion stay so files left by older firmware
remain invisible; they are safe to delete.

`/.hcrepair` roll-forward was planned but is not implemented. Current repair is
ordered rename/sync behavior, not a journal or power-loss recovery protocol.

### Boot-time directory tail trim (S090 P3)

FAT directories that accumulate trailing deleted entries with no
end-of-directory marker degrade every lookup: a create, absence probe,
remove rescan or rename collision scan that does not find its target early
must read the entire directory (at 16 bytes per SD burst, one burst per
main-loop pass while playing). The root cause is an older AsyncFATFS
allocator that placed every new name at the end marker, leaving deleted pairs
behind after each HCNAMES publication. The current allocator reuses deleted
holes first, but an affected card stays slow until the trailing entries are
cleaned.

`filesystem_trimDirectoryTailsBlocking()` runs at boot before any `.hcnames`
or index reads (before `settings.cfg`, before the settle stage). It calls
`asyncfatfs_trimDirectoryTailBegin()` / `asyncfatfs_trimDirectoryTailContinue()`
on each directory: root, `/Scene`, `/Kit`, `/Bank`, `/Pattern`,
`/Instrument`, and every subdirectory found in `/Instrument` (enumerated so
future instrument types need no code change; bound 64). The function scans
to the marker or allocated end; if deleted entries follow the last live entry,
it writes a zero (end-of-directory marker) in the first deleted slot (one
sector write). Only free entries change; no FAT change. A sync follows.

One-time repair: subsequent boots skip clean directories. Slot folders
(Scene/Bank/Kit numbered directories and their Kit subfolders) are not
visited — they are removed and recreated whole on overwrite, so they never
gain a tail.

Trace stage `d` records each repaired or failed directory (id, flags, live
entries, deleted entries cut).

RAM: 0 B (trim state on the stack; boot only).

**Kit/Scene/Bank content validation is lazy, not boot-blocking (Session 057).**
Boot no longer opens or parses any Kit/Instrument payload; it only
canonicalizes names and generates `.hcindex` (the old
`filesystem_quarantineKitLibraryBlocking()` full-content boot scan — 7
blocking file operations per Kit sharing one 10-second deadline for the whole
traversal — was deleted, closing a false-boot-failure risk that scaled with
library size). Content is validated only at the point of an actual Load
attempt, which already re-parses `kitset.kcg`/instrument files independently
of boot. A folder proven invalid by a real Load failure (not an I/O abort) is
renamed `err...` at that point instead of at boot:

- **Root Kit Load**: a bad Kit renames only that Kit's own folder.
- **Root Scene Load**: a bad *embedded Kit* renames both the Kit folder and
  the owning Scene folder (a Scene whose Kit cannot load is not usable); a
  bad *Scene-layer* failure (bad `sceneset.scg`, missing child) renames only
  the Scene folder.
- **Bank Load, Bank-local child**: never renames the Bank-local `SS Name`
  Scene folder (its identity is positional, not browsable — renaming would
  corrupt the Bank's slot mapping). An embedded Kit failure still renames the
  Kit folder. Only that one child is excluded from the load — the operation
  as a whole still completes `FS_STATUS_DONE`; a Bank-wide `FS_STATUS_ERROR`
  here would fail the entire boot when the boot Bank happens to include one
  bad child. The failed child(s) are surfaced via
  `filesystem_lastBankLoadFailedSceneMask()` / `preset_bankLoadFailedSceneMask()`,
  shown through the existing filesystem error overlay from Menu's normal
  `PRESET_OP_BANK_LOAD` success path — not through the completion status.

A previously-quarantined `errNNN ...` folder from the old boot-time
quarantine is untouched by this change and stays permanently inert; there is
no reverse-quarantine step. Full design, implementation deviations from the
original plan, and hardware-test coverage (partial — the actual
quarantine-rename/cascade/partial-failure behaviors are not yet
hardware-verified) are in `057_SESSION_HANDOFF_LOG.md` §8-§9.

## Bank

Status: implemented as a 16-resident-Scene Bank workspace. It has selected
child save/load and direct exact-object root-Bank delete/recreate; that explicit
Save flow is not a crash-recoverable transaction. The separate hidden A/B scalar
AutoSave record is specified in `AUTOSAVE.md`.

`Bank/` contains bank folders:

```text
Bank/
  000 <bank name>/
  001 <bank name>/
```

A bank represents all non-global data loaded as one performance set. The active
bank number is recorded in current `settings.cfg`; the bank display name is not
the persistent selector.

Each bank folder contains exactly one bank-level config file:

```text
bankset.bcg
```

`bankset.bcg` stores bank-level metadata/configuration. It also acts as the
validator, guard, and version marker for identifying a folder as a bank. A
folder without a valid `bankset.bcg` must not be loaded as a bank.

Each bank folder also contains up to 16 scene folders:

```text
Bank/000 <bank name>/
  bankset.bcg
  00 <scene name>/
  01 <scene name>/
  ...
  15 <scene name>/
```

Scene slot numbers inside a bank do not need to be contiguous. Bank-local
Scene folders use direct two-digit slots `00..15` for the 16 resident bank
scenes. This is intentionally different from root `Scene/NNN` library folders.
Missing scene slots are valid and will be shown as empty in the future UI. A
user may exchange scene folders between banks.

`bankset.bcg` v2:

```text
format=helicase.bankset
version=2
active_scene=0
scene_mask_voice_edit=0x0001
```

`active_scene` is a Bank-local `00..15` slot number and is not zero-padded in
the file. The Bank name is never stored in `bankset.bcg`; it comes only from
the `Bank/NNN <bank name>/` directory.

### Current Bank behavior (Session 082)

This is the authoritative description of Bank Load and Bank Save since S082
(`082_SESSION_HANDOFF_LOG.md` §2–§6 holds the decision history). Terms:
- **present**: `bank_scenePresent()`, a resident Scene with state;
- **content**: present and at least one active trigger step (`pat_sceneHasActiveSteps()`, the PERF lit rule);
- **available**: present and not pending in a running background load (`bank_sceneAvailable()`).

#### Outcome per Scene and the two masks

Menu turns the Bank page selection (16 bits, default `0xFFFF`) and the mode
into two masks at OK: `act_mask` (load/write) and `empty_mask` (Replace only:
empty/remove).

| Mode | Acted on when | Action | Otherwise |
|------|---------------|--------|-----------|
| Load Replace (default) | selected ∧ source child present | load the child exactly as it is (with or without triggers) | resident Scene **emptied** |
| Load Merge (COPY tap) | selected ∧ source child has content | load the child | resident Scene unchanged |
| Save Replace | selected ∧ resident Scene present | write the child exactly (Kit, partial Kit, Effect, settings) | slot child **removed** |
| Save Merge | selected ∧ resident Scene has content | write the child | slot child unchanged |

Rules:
- **Vanished child:** the filesystem intersects `act_mask` with the children it discovers. A child that vanished after the preview is emptied by Replace and kept by Merge.
- **Empty Replace and empty Merge:** a Replace of an empty Bank, or with nothing selected, is valid and empties all 16 Scenes. A Merge with nothing to act on is refused by Menu.
- **The active and viewed Scene never change** because of a runtime load or save (S9, S10, D26). Only a boot load (`FS_BANK_FLAG_BOOT`) applies the manifest `active_scene` and realigns playback and the view.
- **`active_scene` is legacy:** read only at boot without a usable AutoSave record; Bank Save still writes it (the home Scene while Scene 17 is active).
- **The active Scene is always present (S17):** a stopped Replace that empties it leaves it present with default content.
- **Re-apply:** Menu re-applies the active Scene (`menu_startSoundApply()`) only when its content was replaced, and never for a progressive (unlocked) load. A Merge that kept Scenes re-marks the whole Bank for AutoSave (`autosave_markResidentBankDirty()`). `bank_revalidateVoiceEditMasks()` runs after every Bank Load.

#### Requests and flags

- `preset_loadBank(slot, act, empty, flags)` →
  `filesystem_requestLoadBank(slot, act, empty, flags, cb)`;
  `preset_saveBank(slot, act, empty)` →
  `filesystem_requestSaveBank(slot, source, name, save_mask, empty_mask, ...)`.
- `op_bank_flags` (operation scratch, reset by `filesystem_start()`):

| Flag | Value | Meaning |
|------|------:|---------|
| `FS_BANK_FLAG_BOOT` | 0x01 | Boot load: apply the manifest `active_scene` and realign. |
| `FS_BANK_FLAG_REPLACE` | 0x02 | Replace: missing requested children are emptied. Passed explicitly (`PRESET_BANK_LOAD_REPLACE`) because a Replace of all 16 has `empty_mask = 0`. |
| `FS_BANK_FLAG_AUTOSAVE_YIELD` | 0x04 | Reserved; the yield itself is the persistent `fs_autosave_yield`. |
| `FS_BANK_FLAG_PREVIEW_CANCEL` | 0x08 | Child preview scan only: cancel request. |
| `FS_BANK_FLAG_PROGRESSIVE` | 0x10 | Progressive (unlocked) background Bank Load, below. |

The Preset flag values equal the filesystem ones; `_Static_assert`s in
`filesystem.c` enforce it.

#### Bank Load phases

1. **Request:** validate the slot (`filesystem_librarySlotExists()`) and masks, then start the Bank-name repair hand-off.
   - Capture `op_bank_display_name` and copy it to `preset_currentName`.
   - `op_bank_scene_empty_mask = empty & ~act`.
   - A progressive load starts the availability session (`bank_beginLoadAvailability(act | empty)`) here, synchronously with the acceptance.
2. **Repair, then the Bank container:** `bankset.bcg` is parsed and finalised into `op_bankset_state`, including the new Bank's per-Scene edit masks, before any child.
3. **Child discovery** (phases 15/16): one scan of the 00..15 children records presence and the lexical-winning display names (`op_bank_child_scratch.bank_child_display[]`).
4. **Phase 17:** Replace turns requested-but-missing children into empties; a BOOT-only active-Scene re-pick; route to phase 98 when the empty mask is set, else to the first child (phase 27) or the empty-Bank branch.
5. **Phase 98 (S082):** wait for `filesystem_patternServiceReady(empty)`, then `filesystem_bankEmptyScenes()`.
   - Each empty-mask Scene goes through the shared empty-Scene primitive `scene_resetResidentToEmpty()`: settings, Effect and Kit defaults, Pattern region init.
   - Its HCNAMES rows are staged by `filesystem_stageEmptySceneRows()`: Scene row `x`, Kit/six Instrument/Pattern/Effect rows inherit with blank names, all refreshed.
   - Then `filesystem_patternServiceFinish(empty)`, and on to the children or the empty-Bank branch. Boot's `filesystem_bootReaderEmptyScene()` reuses the same helpers.
6. **Children** (phases 27 → Scene loader → 72 → 20), in ascending slot order:
   - each child runs through the shared Scene loader, which commits settings and Kit (`filesystem_commitSceneStage()`) **before** its Pattern and Effect I/O;
   - a child is complete only when the loader returns DONE to phase 20;
   - a failed child is removed from `op_bank_scene_load_mask` and added to `op_bank_scene_failed_mask` (`filesystem_lastBankLoadFailedSceneMask()`; Menu shows the error overlay once);
   - successful children keep the Bank directory as parent CWD (S058 Option 1B).
7. **Metadata commit** after the last child (and in the two empty-Bank branches):
   - capture the old row-0 source;
   - Bank display name and row 0 = this slot;
   - kept Scenes whose Scene row inherits become `b<old Bank>` (`filesystem_stageKeptSceneSources()`);
   - present mask (below), edit masks (below);
   - `bank_setRestoreBankSlot()`, `settings.cfg` marked (`active_bank`), `bank_setHasResidentBank(1)`;
   - BOOT-only realign;
   - then the HCNAMES rewrite (phases 83 → 84 → 97 → 85, streamed from the dedicated mirror).
8. **Completion:** `on_bank_load_complete()` (Preset):
   - ends any availability session;
   - marks every completed child as a whole Scene with Pattern (range marking, `AUTOSAVE.md`);
   - publishes the card-clean authority for the completed mask;
   - records the background result;
   - Menu then applies the rules above.

#### Present mask after a Bank Load

The resident present mask is **assigned**, not OR-ed (changed in S082):

- non-progressive load:
  `present = (old & ~(load | empty)) | (load & ~failed)`, then the active Scene's bit;
- progressive load (each loaded child already set its bit when it completed):
  `present = live & ~empty`, then the active Scene's bit. So a Scene the user cleared mid-load stays cleared.

Failed children keep their previous bit in both forms. The setter marks the
AutoSave present-mask field when it changes, and the commit marks it
explicitly when the value is equal (B-stage witness).

#### Voice edit masks after a Bank operation

Scenes in one edit mask must stay equal, so a partial operation makes the masks
mutually exclusive (`BankData.c`):

- `bank_mergeVoiceEditEntry(entry, keep, n)` = `(entry & keep) | bit(n)`.
- **After a Load** (`bank_mergeVoiceEditMasksAfterLoad(src, seen, loaded, emptied)`):
  - a loaded Scene takes its source entry (or self if not seen) restricted to the loaded set;
  - an emptied Scene becomes self;
  - a kept Scene drops every loaded or emptied Scene.
- **Progressive load:** the merge runs **before the first child** (`filesystem_bankLoadMergeEditMasksEarly()` at the phase 17/98 first-child exits), so a child is usable at once.
  - Each completed child revalidates layouts among the available Scenes (`bank_revalidateVoiceEditMasksIn()`).
  - The end only removes failed children from every entry (`bank_stripFailedFromVoiceEditMasks()`), so mask edits made during the load survive.

#### Bank Save

- **Request** (`filesystem_requestSaveBank()`):
  - Save mask: the save mask is filtered against the present mask (empty Scenes never overwrite a slot child). `op_bank_save_written_mask` = the written set W; `op_bank_scene_empty_mask` = `empty & ~W` (the children to remove). Both masks are set **after** `filesystem_start()` (S097 P3 §13 fix: setting them before `start()` cleared them, so removed children were never visited and their folders stayed on the card).
  - Staged edit-mask entries: a written Scene's is `(ram & W) | self`; a removed child's is self; untouched entries are completed after reading the slot (Merge).
  - Manifest `active_scene`: the RAM active Scene (the home Scene while Scene 17 is active, D20), or the first written child when the active Scene is removed.
- **Phases 61–64** (Merge with untouched children and an existing slot directory):
  - read the slot's old `bankset.bcg` with `storage_banksetParseLineMasked(state, line, protect = W | E)`, which ignores the protected entries and `active_scene`;
  - each untouched entry becomes `bank_mergeVoiceEditEntry(old_or_self, W | E, n)`;
  - a missing or malformed manifest counts as "every untouched entry = self".
- **Per-child loop** (phases 11, 12, 20, 21):
  - visits written | removed children in slot order;
  - a removed child runs only the exact-object delete (`filesystem_deleteBankChildSlotDirectoryStart()`) and advances;
  - a written child is deleted and rewritten in place (S057); untouched children are never scanned, deleted or written;
  - the S058 clean-Scene skip still applies to written children.
- **Phase 45** publishes the slot and never changes the resident Bank:
  - row 0 and `active_bank` = the target slot;
  - written Scene rows inherit (`-`);
  - resident Scenes not written keep explicit provenance (`stageKeptSceneSources()`);
  - non-present removed Scenes get `x`;
  - each removed child loses its clean bit;
  - **no change** to the resident present mask, the active Scene or the RAM edit masks.
- **Index:** after the loop the root Bank directory is rescanned and `/Bank/.hcindex` rewritten before the callback.
- **Replace Save of an empty Scene:** a present Scene with only default content is written as a full default child (S23).

#### Bank child preview (Load source view, Save slot view)

`filesystem_requestScanBankScenes(slot)` (`FS_INTERNAL_OP_SCAN_BANK_SCENES`,
op 0x2b) returns two masks for the shown slot:
- `filesystem_bankChildSceneMask()`: children present;
- `filesystem_bankChildContentMask()`: children whose PAT4 has a trigger.

How it works:
1. The child iterator records presence and display names.
2. Probe phases 11–20 then visit each present child, one per pass:
   - open the child directory and find its first `.pat`;
   - seek past `PATTERN_FILE_HEADER_BYTES`;
   - stream the 1,792-byte address array in 160 B reads through `op_line_buf`;
   - set the content bit at the first odd byte with `0x80` (address bit 15);
   - close and go back to the Bank directory.

   Nothing is loaded or validated. `fs_stage_workspace` and `pat_background_region` are not touched.
3. A zero-byte read at EOF, or with the filesystem not ready, closes the file with no content bit.
4. The DEV stall observer (site 10, `BkPv`) closes the handles and finishes ERROR.

Cancellation (the Load/Save Slot Scrolling Policy, `MEMORY.md`):
- `filesystem_cancelScanBankScenes()` sets `FS_BANK_FLAG_PREVIEW_CANCEL` only while a scan runs (`filesystem_scanBankScenesRunning()`).
- The scan acts on it only at a phase with no callback outstanding: it closes through its own close phases, returns to root and finishes ERROR, so a partial mask is never taken as valid.
- The Bank folder name is captured at request time (`op_bank_display_name`), because the shared name cache may be cleared while the scan runs.
- Menu cancels a running preview on every new selection, on the Load/Save exit and on Bank Save OK. The preview never takes `menu_storageBusy`.

DEV trace `b` (`AUTOSAVE_TRACE_STAGE_BANK_PREVIEW`) records `present |
content << 16`, with the elapsed time in 64 ms units in `flags`.

#### Background Bank, Scene and Pattern Load and Scene 17 (filesystem side)

A Menu or MIDI Bank Load runs through `preset_requestBackgroundBankLoad()`;
since S098 P2 a Menu Scene or Pattern Load runs through
`preset_requestBackgroundSceneLoad()`.  Both use the same background
state machine (`MODULE_INTERCHANGE_SPEC.md`, "Background loads").
For the filesystem:

- **AutoSave gives way.**
  - Phase 2 of the request sets `filesystem_setAutosaveYield(1)` (`fs_autosave_yield`). Both AutoSave schedulers decline new drains while it is set.
  - An in-flight drain is **aborted at its next safe phase** through its own error close-down; the record is torn and stale, and the other A/B file keeps the last good record.
  - The scalar drain aborts only in phases listed by `filesystem_autosaveDrainAbortSafe()` (0, 1, 3, 5, 10, 13, 16, 17, 19, 21, 30, 32, 34, 36, 38, 39, 44, 50, 52, 54, 56, 62, 64, 65, 66, 67). Every open, close, remove or seek wait phase, the error close-down 40–46 and the HCNAMES publication 70–77 run on.
  - The Pattern drain aborts in phases 3–8 except 7 (a seek may be in progress).
  - **Never abort a phase whose AsyncFATFS callback is outstanding:** the late callback writes `op_file`/`op_file_ready`/`op_remove_done` into the *next* operation, or a second `fclose()` hangs the close-down.
- **AutoSave is suspended while Scene 17 exists** (`scene_backgroundExists()` gates both schedulers; D11). `settings.cfg` keeps writing (D24). The yield is released only when the load ends (`preset_bgEnd()`).
- **Nothing loads into Scene 17:** Bank Load writes `scenes[0..15]` and `pat_regions[0..15]` directly while playback reads Scene 17's own record and `pat_background_region`. Scene and Pattern Loads also write their destinations in place. Every other load targets the home Scene (`scene_backgroundHomeIndex()`).
- **Idle-time servicing (S082 P2):** while a background load runs, the codec is live, the facade is BUSY and both audio render slots are full, `main_serviceBackgroundLoadIdle()` calls `filesystem_tickUncounted()` for up to `BG_LOAD_IDLE_FS_BUDGET_US` (200 µs), re-testing the queue before every step.
  - Those ticks set `fs_stall_poll_uncounted` (DEV) so the poll-count stall observers neither count nor reset.
  - SD driver timeouts are time-based, so extra polls cannot shorten them.
  - Without this, one `filesystem_tick()` per main-loop pass moves one 16 B SPI burst, about a second per child while playing.

#### Progressive Bank Load (Session 082 P3)

A background load running on Scene 17, or a direct load with the transport
running, is posted with `FS_BANK_FLAG_PROGRESSIVE`. The user may then work
while it loads:

- **On acceptance:** `bank_beginLoadAvailability(act | empty)` marks every affected Scene unavailable.
- **Before the first child:** the new Bank's edit masks are merged.
- **Each successful child** (phase 20): `bank_noteLoadChildDone(cursor)` sets its present bit immediately, clears its unavailable bit and revalidates layouts among the available Scenes.
- **At the end:** the present mask keeps the live mask minus the emptied Scenes; only failed children are stripped from the edit masks; `on_bank_load_complete()` ends the session.
- **Frozen screen:** `filesystem_bankLoadDisplayName()` returns the name captured at the request, used by the frozen Load:[Bank] screen after the user left Load/Save (which cleared the browser cache).
- **Non-progressive loads** (boot, stopped) keep the original end-of-load present formula and merge.

#### Progress indicator

`filesystem_bankChildCursor()` returns the zero-based child slot (0..15)
while a Bank Load or Save runs, else `0xFF`. It is 0 before the first child
and stays on the last child after the loop. Menu displays it **1-based** as
`01.`–`16.` in place of `...` (S082 P3 D51, both Load and Save).

Pre-S082 behavior (historical):

- Boot scans `Bank/` and loads BankData's restored slot (default 000) before
  root Scene/root Kit fallback.
- Bank Load applies the v2 active Scene and edit mask, then loads only children
  selected by the caller and present in the two-digit local namespace. An empty
  requested/present intersection loads no Scene and never falls back to all
  present children. Unselected resident payloads, HCNAMES blocks, and presence
  bits remain unchanged.
- An empty Bank containing only valid `bankset.bcg` is valid; it completes Bank
  selection and then falls back to root Scene, root Kit, then defaults.
- Bank Save writes bankset.bcg and every child selected by the 16-bit mask,
  minus any child skipped as card-verified clean by Option 2's session-scoped
  authority (see the clean-Scene skip note below). If the active Scene is
  outside a nonempty save mask, the saved manifest selects the first saved
  child so it never points to an absent payload.
- Save scans `/Bank/` to prove zero or one exact same-slot directory and rejects
  duplicates, same-slot files, malformed product objects, and scan failures.
  Since Session 057 it reuses the root Bank directory itself (open-or-rename-
  then-open, create only if absent) and deletes/recreates only each selected
  child in place; the whole target Bank tree is never deleted at once. There
  are no temporary or `old*` promotion names; failure is non-atomic and
  publishes no replacement metadata.
- A full Bank Load resets Scene child discovery for every delegated child.
  Filenames discovered in one local folder must never be reused for another.
- Bank Load retains the `bank_child_display[16][9]` view of the 144-byte
  `op_bank_child_scratch` union (Session 058, Option 1A), captured during the
  one existing Bank child scan alongside the 16-bit occupancy mask. The same
  object visit sets the presence bit and stores the lexical-winning display
  name under the existing `filesystem_displayPrecedesCached()` duplicate
  winner; the old per-child rescan (former phases 27-30) is removed. The
  union's alternative 96-byte `boot_reader_type` view is private to the
  completed-before-Bank-Load Stage-11 readers and retains all 16-by-6 HCNAMES
  Instrument types while payload staging is overwritten by narrow loads.
- Bank Load retains the selected Bank directory as parent CWD between
  successful delegated children (Session 058, Option 1B). Scene Load phase 72
  calls `afatfs_chdirParent()` only after a **successful** child and sets
  `op_bank_cwd_at_parent`; a failed child restores root first. Bank Load phase
  20 then advances directly to the next child (phase 27) instead of reopening
  `/Bank/`. Standalone Scene Load keeps its root-return contract.
- Bank Load borrows the dedicated HCNAMES mirror (Session 058, Option 1C), not
  the shared 9,000-byte library cache, overlays exactly eight name/source pairs
  for each successfully committed selected child, updates the Bank row on
  successful metadata commit, and writes once. A child counts as loaded only
  after the shared Scene reader validates and commits it, not when its
  directory merely opens. The completed result reaches Preset/Menu before any
  later filesystem request resets operation scratch; after DSP apply, Menu
  reloads the unchanged `/Bank/.hcindex` read-only.

Both successful Bank Load and Bank Save commits mark the existing one-second
debounced `settings.cfg` writer immediately after updating the resident
restore slot. The writer later serializes `active_bank` from that live slot;
the completion mark performs no synchronous file I/O. Since S082 Bank Load
**assigns** the resident Scene-present mask (the outcome formula in "Current
Bank behavior" above); the pre-S082 rule OR-ed the retained mask with the
loaded children. An unchanged value is still explicitly re-marked for
AutoSave capture.

**Session 058 clean-Scene skip (Option 2).** A Bank Save skips a selected child
only when the target Bank slot equals the retained clean slot and the child's
clean bit is set; the effective write mask is `full & ~skip`. A clean bit is
established only by a completed Bank Load/Save on the current boot+mount (never
by Autosave recovery), is cleared at boot/remount, and is cleared by every
resident Scene/Kit/Instrument/Pattern mutation funnel. `force_save` bypasses
the skip. See `058_SESSION_HANDOFF_LOG.md` §5 and the BankData API in
`MODULE_INTERCHANGE_SPEC.md`.

## Scene

Status: root Scene Load/Save is implemented and promoted. Sixteen resident
Scenes are allocated for Bank workspace use; root Scene remains an explicit
numbered library/import-export pool.

`Scene/` is a root-level pool of user-copyable scene folders:

```text
Scene/
  000 <scene name>/
  001 <scene name>/
```

Scene folders in this pool can be loaded into a bank scene slot. They use the
same folder structure as scene folders inside a bank. Root `Scene/` is a
library/pool like root `Kit/` and root `Instrument/`: explicit Scene Save writes
there, explicit Scene Load imports from there, and root Scene files are not
autosaved.

A scene folder contains:

```text
sceneset.scg
Kit <kit name>/
pattern.pat
<effect name>.fx
```

`sceneset.scg` stores scene-level metadata/configuration and validates the
folder as a scene. Current v1 Scene settings include global/per-voice Morph
values, seven MIDI channel/note values, the
Scene-owned per-voice mix settings `audio_out[6]`, Normal/Morph FX-send
endpoints `fx_send_amount[6]`/`fx_send_morph[6]`, and `fader_setting[6]`, the
optional `effect_morph_amount`, and (S074) the four optional bus compressor
keys.

The writer emits one `key=value` line per field, in this order:

| Line | Key | Domain | Notes |
|---:|---|---|---|
| 0 | `format` | `helicase.sceneset` | identifies the file |
| 1 | `version` | `1` | |
| 2 | `morph_amount` | 0..255 | |
| 3 | `voice_morph_amount` | 6 × 0..255, comma-separated | |
| 4 | `midi_channel` | 7 values, each 0..17 | **S083: 0 = unassigned (`glb`, follows G), 17 = `off` (no MIDI channel); defaults 0.** |
| 5 | `midi_note` | 7 values, each 0..128 | **S083: 0 = `on` (no note root; shown `def` before 2026-10-22), 128 = `off` (no notes in or out); defaults 0.** |
| 6 | `audio_out` | 6 × 0..5 | |
| 7 | `fx_send_amount` | 6 × 0..127 | |
| 8 | `fader_setting` | 6 × 0..3 (`pre pst fx xfd`) | **3 = `xfd` since S074.** A value above the domain rejects the file, so firmware older than S074 rejects a Scene that uses `xfd` (downgrade only). |
| 9 | `effect_morph_amount` | 0..255 | optional on load (S072) |
| 10 | `bus_comp_mode` | 0..2 (`off`, `St1`, `St2`) | S074; optional on load |
| 11 | `bus_comp_amount` | 0..127 (`cam`) | S074; optional |
| 12 | `bus_comp_time` | 0..127 (`ctm`) | S074; optional |
| 13 | `bus_comp_sidechain` | 0..6 (`off`, voice 1..6) | S074; optional |
| 14 | `fx_send_morph` | 6 × 0..127 | S075 F2; missing loads 0 |
| 15 | `track_morph_length` | 7 × 1..128 | S078; missing keeps the staged default 16 |
| 16 | `track_morph_scale` | 7 × 0..127 (step-scale CC) | S078; missing keeps 76 (`1/16`) |
| 17 | `track_morph_shuffle` | 7 × 0..127 | S078; missing keeps 0 |
| 18 | `chain_condition` | 2 × 0..78 (cn1, cn2) | S080; missing loads 0 (`nul`) |
| 19 | `chain_next` | 2 × 0..43 (nx1, nx2; 43 = `stp`) | S080; missing loads 0 (`slf`) |

- **`voice_decimation_all` retired (S075).** Global `srt` is no longer a
  parameter: the key is not written, and an existing file that contains it
  loads with the key accepted and ignored. Lines after `voice_morph_amount`
  moved up by one (line numbers are the writer's order, not a file
  contract; the parser is key-based). Firmware older than S075 defaults a
  missing key to 127, its neutral value.

- **Bus compressor keys (S074):**
  - The four keys come from one table shared by the writer and parser
    (`storage_busCompKey()`), so the spellings cannot drift.
  - A parsed value is **clamped** to its field's domain
    (`scene_busCompClamp()`), not rejected.
  - A missing key keeps the defaults (`off`, 0, 0, `off`), which all three
    Scene stage-default paths set.
  - Older firmware ignores the keys as unknown.
  - The values are per Scene and travel with Scene and Bank load/save.
- Parsing is key-based, so line order does not matter on load; the writer
  is `filesystem_nextScenesetLine()` in `filesystem.c`.

`Kit <kit name>/` is the scene's embedded kit directory. It works like a kit
folder but is named without a numeric slot prefix because it belongs to the
scene. The word after `Kit` is the kit name. The kit name is not stored in
`kitset.kcg`, `sceneset.scg`, or any other metadata field.

`pattern.pat` is the v4 binary PAT4 format for all current Scene/Bank/root
Pattern save/load. Legacy text formats v1-v3 remain accepted for import only.

The current v4 binary format (Session 063):

The file is exactly 10,656 bytes: a 160-byte header (32B fixed + 16B pattern
params + 112B per-track params), a 1,792-byte address array, a 512-byte free
bitmap, and an 8,192-byte event pool. See `PATTERN_DYNAMIC_STACK.md` for the
live SRAM layout and `063_SESSION_HANDOFF_LOG.md` §1 for the complete byte
map.

```text
Magic:      "PAT4" (4 bytes)
Version:    1 (uint16_t LE)
Stack size: 256 (uint16_t LE, must match firmware PAT_STACK_SIZE)
Reserved:   2 bytes
Generation: uint32_t LE (0 for library saves, incremented by AutoSave)
CRC32C:     uint32_t LE (zeroed during computation, covers entire file)
Reserved:   10 bytes
Pattern:    pattern_change_bar(1), pattern_next(1), reserved(14)
Tracks:     7 × 16B: length(1), scale(1), shuffle(1), run_mode(1, S078),
            reserved(12)
Address:    7 × 128 × 2B (uint16_t LE, trigger/specials/offset encoding)
Bitmap:     512B (bit-packed chunk occupancy; first 256B cover 2,048 chunks,
            upper 256B are 0xFF reserved)
Pool:       8,192B (PAT_STACK_SIZE × 32 bytes)
```

In PAT4, each raw `track_scale` byte is a step-scale CC 0..127 on the shared
128-position StepScale curve (S078; 76 = `1/16`, the 14 musical stops are
listed in `PATTERN_DYNAMIC_STACK.md` §6.4) and is played per track. Bytes are
preserved on load with no automatic card rewrite; files written before S078
hold the old 14-entry index (0..13) and play near `1/64` until converted with
`tools/convert_scene_scale.py`. Byte 3 is the run mode (0..5; ≥ 6 plays as
`fwd`). Byte 4 is the looper exclusion (S080; written 0/1 per track from
`track_loop_exclude`, any nonzero byte reads as "not loopable"; older files
hold 0 = loopable). Byte 5 is the automation-ramp flag `asm` (S081; written
0/1 from `track_auto_smooth`, nonzero reads as `on`; older files hold 0 =
`off`). Bytes 6..15 are reserved zero. All three Pattern readers (root
Pattern Load, Scene Load Pattern, AutoSave Pattern boot) and the writer
handle bytes 1, 3, 4 and 5.

CRC32C is Castagnoli, computed over the entire file while treating the 4 bytes
at offset 14 as zero. This matches the HCPR AutoSave record CRC contract.

Root Pattern Load uses `filesystem_requestLoadPatternForScenes(slot,
scene_mask, cb)` with mask validation and fan-out copy: the reader streams
into the first selected Scene, validates CRC, then copies `pat_scene_region_t`
to every other selected Scene via `memcpy` after validation. Root Pattern Save
writes from the active Scene's `pat_sceneRegion()`.

Legacy text formats (import only):

The thin v1 placeholder:

```text
format=helicase.pattern
version=1
placeholder=1
```

The thin placeholder means the staged PatternSet uses PatternData's empty
bridge defaults.

The legacy v2 import payload:

```text
format=helicase.pattern
version=2
track1=<length>,<scale>,<128 active bits>
...
track7=<length>,<scale>,<128 active bits>
```

Only the final on/off bit field is imported for each of 128 steps on each of
seven tracks. The former per-track `length` and `scale` prefixes are discarded.
Velocity, note, probability, automation, rotation, shuffle, next-pattern,
change-bar, and the main-step shadow are not retained.

The legacy v3 text format:

```text
format=helicase.pattern
version=3
track1=<32 hexadecimal characters>
...
track7=<32 hexadecimal characters>
```

Each row is the literal sixteen bytes of one `PatternSet` track bitmap in
ascending byte order. Bit zero of each byte is the earlier chronological step.
All seven rows are required. The resulting file represents exactly 112 bytes
of persistent on/off Pattern state and no timing or per-step metadata. The v3
format is no longer written by Scene/Bank saves; it is accepted only for
legacy import.

`.fx` Scene children use the v2 Effect schema described below. A missing child
loads `off` with a blank Effect name; a v1 `placeholder=1` file remains a
legacy `off` source.
The as-built `.fx` grammar and naming are summarized in
`EFFECTS_BUS_REFERENCE.md` §12; this section remains the authoritative storage
contract.

### Effect child `.fx` v2 (Session 072 ST6)

```text
format=helicase.effect
version=2
type=flt

[params]
effect_audio_out=0
effect_level=127
effect_pan=63
filter_freq=40
filter_reso=90
filter_drive=0
filter_type=0

[morph]
...

[sequence]
run_mode=fwd|rev|pip|rnd|sel
length=1..16
step_scale=1/64|1/32t|1/32|1/16t|1/16|1/8t|1/16.|1/8|1/4t|1/8.|1/4|1/2|1bar|2bar|<CC 0..127>
lane.<key>=0x<16-bit-lock-mask>,<16 values 0..255>
```

Since S078 each `step_scale` token names a CC on the 128-position curve
(`storage_effectScaleTokens[]` in `storageTypes.c`): `1/64` 0, `1/32t` 16,
`1/32` 38, `1/16t` 54, `1/16` 76, `1/8t` 83, `1/16.` 86, `1/8` 93, `1/4t` 100,
`1/8.` 103, `1/4` 110, `1/2` 127, `1bar` 127, `2bar` 127 (the last two exceed
the curve's 8× maximum and clamp to `1/2`). The musical stops `d32` (CC 60)
and `d/4` (CC 120) have no token and are written as decimals, as is every
non-stop CC. The parser also accepts a decimal CC; the writer emits the token when one exists, else the decimal value. Old
`.fx` files therefore need no migration.

Registered `type` tokens are `off`, `cbt` (CrumpBit, S074; id moved from
2 to 1 in S095 P4), `dly` (Delay, S095 P1), `rvb` (Reverb, S095 P1) and
`ech` (Echo, S095 P1). StereoFilter (`flt`) was removed in S095 P4; its
files are still parseable (id unrecognised → treated as `off`).

A `cbt` file's `[params]` use the common keys plus
`crump_bit_off`, `crump_bit_invert` (0..255 masks), `crump_mix`,
`crump_feedback`, `crump_rate`, `crump_subtype` (0 only), `crump_sync` and
`crump_dly_pan`. Its lanes are written as `lane.<key>=` with the same keys.

A `dly`/`rvb`/`ech` file's `[params]` use the shared Space parameter keys
(see `SPACE_GROUP_EFFECTS_MODULE_REFERENCE.md` §5). Parameter visibility
and formatting vary by type through predicates. All three types share one
descriptor table in `SpaceParameters.c`.

Keys and tokens are permanent once saved (`EFFECTS_BUS_REFERENCE.md` §4.2a).

The parser clamps descriptor values to their registry maxima, copies `[params]`
into Morphable `[morph]` cells when `[morph]` is absent, and rejects unknown
types or malformed lane CSV. Scene Load stages Effect before Kit and commits
both atomically with Scene settings/Kit; a missing `.fx` is valid `off` state.
Scene and Bank Save write the HCNAMES Effect stem as `<name>.fx`; a blank stem
uses `none.fx` on card while the HCNAMES name cell remains blank. The
`sceneset.scg` key `effect_morph_amount=0..255` stores the Scene-level Effect
Morph amount separately from the `.fx` endpoint file.

Current `scene_t` ownership:

- `scene_settings_t settings`
- `effect_record_t effect` (retained `.fx` v2 record)
- `kit_t kit`

Pattern data is stored separately in `pat_scene_region_t` (one per Scene,
accessed via `pat_sceneRegion()` / `pat_sceneRegionMut()`), not inside
`scene_t`. Legacy text Pattern imports are converted directly into the dynamic
region; no retained `PatternSet` or discard object remains.

Current `scene_settings_t` fields:

- `morph_amount`
- `voice_morph_amount[INSTRUMENT_SLOT_COUNT]`
- `midi_channel[NUM_TRACKS]`
- `midi_note[NUM_TRACKS]`
- `audio_out[INSTRUMENT_SLOT_COUNT]`
- `fx_send_amount[INSTRUMENT_SLOT_COUNT]`
- `fx_send_morph[INSTRUMENT_SLOT_COUNT]` (Morph endpoint of the FX send)
- `track_morph_length/scale/shuffle[NUM_TRACKS]` (Morph endpoints of the
  Pattern's per-track length 1..128, scale CC 0..127 and shuffle 0..127;
  Session 078)
- `fader_setting[INSTRUMENT_SLOT_COUNT]` (0..`SCENE_FADER_SETTING_MAX` = 3)
- `effect_morph_amount` (0..255, Session 072)
- `bus_comp[SCENE_BUS_COMP_FIELD_COUNT]` (mode, amount, time, sidechain;
  Session 074)
- `scene_gen_settings_t gen` (Session 106): generator type/ato per track (7 B),
  Normal lanes (35 B), Morph lanes (35 B) = 77 B (`SCENE_GEN_BYTES`).
  Written through `scene_setGenByte()`. `sceneset.scg` keys: `gen_type`
  (7 × type byte), `gen_lane` (35 × lane byte), `gen_lane_morph`
  (35 × Morph lane byte). Missing keys load zero (off, no migration).
  AutoSave cells 76–77 (two 64-byte cells covering bytes 0–76); the
  stage cache grew from 2,048 to 2,122 B for the addition (AutoSave v4).

Scene file work stores scene-level metadata and settings in `sceneset.scg`.
These do not belong in `kitset.kcg` or instrument files.

## Kit

Status: root Kit folder load and new-format Kit save are implemented on the
Session 036 asyncfatfs LFN/case foundation.

`Kit/` is a root-level pool of numbered kit folders:

```text
Kit/
  000 <kit name>/
  001 <kit name>/
```

Kit folders can be loaded into the active scene and saved from the active Scene
kit. Slot numbers do not need to be contiguous, and missing slots are shown as
empty in the UI. Root Kit slots are addressed as direct `000..999` on disk and
in firmware library-slot state.

A kit folder contains:

```text
kitset.kcg
<instrument 1>.<type>
<instrument 2>.<type>
<instrument 3>.<type>
<instrument 4>.<type>
<instrument 5>.<type>
<instrument 6>.<type>
```

Concrete current test-card example:

```text
SD_CARD/
  Kit/
    000 Init/
      kitset.kcg
      ...
    001 Slak/
      kitset.kcg
      slakd1.drm
      slakd2.drm
      slakd3.drm
      slaks1.snr
      slakc1.cym
      slakh1.hat
```

`kitset.kcg` is the kit folder guard/version file plus the six-slot instrument
manifest. The kit name comes only from the folder name:

- Root kit pool: `Kit/NNN <kit name>/` where `NNN` is direct `000..999`
- Scene embedded kit: `Kit <kit name>/`

The kit name is never stored inside `kitset.kcg`.

Users should not copy instrument files into a kit folder manually. Users may
copy instrument files out of a kit folder into the root `Instrument/` pool.
Kit membership is controlled by `kitset.kcg`.

Initial instrument file types:

```text
.drm  drum
.snr  snare
.cym  cymbal
.hat  hi-hat
```

These correspond to the four existing original LXR instrument types. Additional
instrument types may be added later.

Implemented Kit save behavior: saving a Kit writes a folder in this same shape:
`kitset.kcg` plus six descriptor-keyed instrument files. Session 036 adds
asyncfatfs LFN component creation/object iteration, so firmware-created Kit
folders and member instrument files preserve display spaces and mixed case
through VFAT LFN entries while returning generated 8.3 aliases for existing
open paths and `kitset.kcg` references.

### `kitset.kcg`

`kitset.kcg` owns only:

- Format/version validation.
- Slot membership.
- Per-slot instrument type.
- Per-slot instrument filename.

Example:

```text
format=helicase.kitset
version=1

[slot1]
type=drm
file=slakd1.drm

[slot2]
type=drm
file=slakd2.drm

[slot3]
type=drm
file=slakd3.drm

[slot4]
type=snr
file=slaks1.snr

[slot5]
type=cym
file=slakc1.cym

[slot6]
type=hat
file=slakh1.hat
```

Required top-level fields:

- `format=helicase.kitset`
- `version=1`

Required per-slot fields:

- `[slot1]` through `[slot6]`
- `type=drm|snr|cym|hat|alk`
- `file=<8.3 instrument filename>`

Validation rules:

- All six slots must be present.
- Every slot must declare type and file.
- The filename stem must contain at most eight display characters. This is a
  binding parser contract for root and embedded Kits, not merely a FAT alias
  preference. A source tool must reject or deliberately rename an overlength
  stem and update every reference; firmware must not silently truncate it.
- File extension must match declared type: `.drm`, `.snr`, `.cym`, or `.hat`.
- A missing `audio_out` line defaults every voice to St1 (stored route 0;
  S075 F2). Legacy `audio_out=<0..5>` lines may still be parsed as compatibility side
  data. Scene Load imports them only when loading an embedded Kit inside an old
  Scene folder whose `sceneset.scg` lacks an `audio_out` line. Root Kit Load
  ignores them and preserves current Scene routing.

`kitset.kcg` does not own:

- Kit name.
- Pattern data.
- MIDI channel or MIDI note.
- Scene settings.
- Per-voice audio routing, FX send amount, or fader mode.
- Instrument parameter values.
- Instrument morph endpoint values.

## Instrument Files

Status: implemented for Kit-folder files, root `Instrument/` pool load, and
root Instrument Save.

Instrument files are text key/value files with a fixed header and one or two
parameter sections. Kit Save member files and root Instrument Save use the same
schema and the same `storage_formatInstrumentLine()` writer.

Example:

```text
format=helicase.instrument
version=1
type=drm

[params]
osc1_wave=0
osc1_pitch_coarse=31
osc1_pitch_fine=126
instrument_vol=127
instrument_pan=63

[morph]
osc1_wave=0
osc1_pitch_coarse=31
osc1_pitch_fine=126
instrument_vol=127
instrument_pan=63
```

Required top-level fields:

- `format=helicase.instrument`
- `version=1`
- `type=drm|snr|cym|hat|alk`

Section rules:

- `[params]` contains the main endpoint.
- `[morph]` contains the morph endpoint for morphable descriptor rows.
- Missing `[morph]` is allowed; the loader copies main values into morph values
  for descriptors flagged morphable.
- Unknown keys are skipped for forward compatibility.
- Known parameter and target rows parse as `uint8_t`. Target tokens use the
  compact byte selector domain; they are not packed 16-bit parameter IDs.
- `lfo_target_voice` and `lfo_target_voice_2` are menu/runtime destination
  selectors. Voices `1..6` select voice slots and the special display value
  `scn` selects the Scene modulation target namespace and `fx` (value 8)
  selects the active Scene's Effect namespace. The associated parameter value
  is a compact token: a local descriptor index, a Scene target index when the
  voice is scn, an Effect-local row index when the voice is fx, or 0xff for
  off. Runtime code resolves
  that token to a wide descriptor/Scene identity only at the apply boundary.
- `self` is accepted only for `lfo_target_voice` and `lfo_target_voice_2`.
  It is a storage-only relocation alias resolved by the parser with
  `storage_instrument_state_t.expected_slot` before writing Scene-owned
  descriptor images. It is never a Menu value, SceneData sentinel, packed
  wide parameter ID, or DSP runtime value.
- New save code must emit `self` only when the numeric LFO voice selector
  equals the source instrument's own one-based slot. Explicit cross-slot
  modulation remains a decimal voice number.

Instrument file metadata deliberately does not include:

- `slot`
- `kit_name`
- `source_name`
- `source_file`

The slot comes from `kitset.kcg`. The kit name comes from the kit folder.

The converter provides legacy compatibility by regenerating text files from
legacy `.SND` payloads. Storage keeps aliases for the prior HiHat decay text
keys because those names were shipped before the canonical Choke convention.

Legacy flat morph kit loads (`FS_FILE_MORPH`) remain legacy `.SND`.
`Load:[KitMrp]` and nested InstrumentMrp use new-format Kit/Instrument text
payloads for loading normal source endpoints into morph endpoints.
`Save:[KitMrp]` and nested InstrumentMrp Save also use the new-format text
payloads; their Morph Save projection writes the current interpolated value
into both normal and morph endpoint fields.

**Alkaline (S093 P4/P6).** Token `alk`, extension `.alk`, folder
`/Instrument/Alkaline/` (eight characters). The card image carries
`SD_CARD/Instrument/Alkaline/init.alk`, the first instrument of the type
(F1: Instrument Load lists files, so a type with no file could never be
selected). It uses the writer's exact form: `format`, `version=1`,
`type=alk`, `[params]` with all 30 keys in table order and `[morph]` with
the 24 MORPHABLE rows (all but `alk_wave`, `velo_mod_dest` and the four LFO
targets); the LFO voices are `self`, the target selectors `255`
(`INSTRUMENT_TARGET_TOKEN_OFF`), LF endings and the final blank line.
`tools/alkaline/make_init_alk.py --check` (run by
`make -C tools/dsp_test special_tags`) byte-compares it with the table.

**Colloid (S095 P2/P3).** Token `col`, extension `.col`, folder
`/Instrument/Colloid/` (seven characters). The card image carries
`SD_CARD/Instrument/Colloid/init.col`. It uses the writer's exact form:
`format`, `version=1`, `type=col`, `[params]` with all descriptor keys in
table order and `[morph]` with the MORPHABLE rows. The 6th instrument type;
Basic class. See `COLLOID_MODULE_REFERENCE.md` for the parameter table (63
rows after S099, 8 pages).

**Tetrakt (S096 P1).** Token `tkt`, extension `.tkt`, folder
`/Instrument/Tetrakt/`. 64 descriptor keys, 8 pages. Basic class (7th
instrument type). See `TETRAKT_MODULE_REFERENCE.md`.

**Advanced Colloid (S099 P1).** Token `clx`, extension `.clx`, folder
`/Instrument/ColAdv/` (six characters). `INSTRUMENT_TYPE_CLX` 7, the 8th
instrument type, Advanced class. Engine map routes `clx` to the Colloid
engine. The card image carries `SD_CARD/Instrument/ColAdv/init.clx` (63
rows). `format`, `version=1`, `type=clx`. Keys include the four `fx_*`
effect rows (`fx_type`, `fx_depth`, `fx_rate`, `fx_mix`); the old
`chorus_*` keys no longer load. `tools/init/make_init_col.py` generates
`init.clx`. See `COLLOID_MODULE_REFERENCE.md`.

**Advanced Alkaline (S099 P1).** Token `alx`, extension `.alx`, folder
`/Instrument/AlkAdv/` (six characters). `INSTRUMENT_TYPE_ALX` 8, the 9th
instrument type, Advanced class. Engine map routes `alx` to the Alkaline
engine. The card image carries `SD_CARD/Instrument/AlkAdv/init.alx` (35
rows). `tools/init/make_init_alk.py` generates `init.alx`. See
`ALKALINE_MODULE_REFERENCE.md`.

**Katran (S103).** Token `kat`, extension `.kat`, folder
`/Instrument/Katran/` (six characters). `INSTRUMENT_TYPE_KAT` 9, the 10th
instrument type, Basic class. The card image carries
`SD_CARD/Instrument/Katran/init.kat`. `format`, `version=1`, `type=kat`.
The `#types` header gains `kat` as the 10th token. Katran is a dual
feedback-core drone/noise synth; see `KATRAN_MODULE_REFERENCE.md`.

**The type registry is the schema authority.** `storage_instrumentTypeToText()`
reads the registry row's token, and the `.hcnames` header walks the type
values until it returns NULL. Registry rows are designated by type, one per
`instrument_type_t` value, in enum order, with 3-character lowercase tokens
(`check_special_tags.py registry_check()` enforces order and width). New
types are **appended** (before `INSTRUMENT_TYPE_UNKNOWN`). The header validator
accepts a header whose tokens are a leading part of the current list
(`#types drm snr cym hat` under five types), so a card's `/.hcnames` and
AutoSave survive a type addition; the next register write emits the full
header. A reordered, removed or unknown token, or more tokens than the
registry, is rejected. A rejected header regenerates `/.hcnames` from the
AutoSave winner with every row flagged `R`, which discards the record's
payload for every Scene (AUTOSAVE.md Case 2/3): before S093 P4's fix, adding
Alkaline did exactly that on the first boot.

## Canonical Instrument Keys

The physical SD-card key vocabulary lives in each instrument descriptor table:

- `Core/DSP/Instruments/Drum/DrumParameters.c`
- `Core/DSP/Instruments/Snare/SnareParameters.c`
- `Core/DSP/Instruments/Cymbal/CymbalParameters.c`
- `Core/DSP/Instruments/HiHat/HiHatParameters.c`
- `Core/DSP/Instruments/Alkaline/AlkalineParameters.c`
- `Core/DSP/Instruments/Colloid/ColloidParameters.c`

Current descriptor counts:

- Drum: 43 descriptors.
- Snare: 42 descriptors.
- Cymbal: 43 descriptors.
- HiHat: 43 descriptors.
- Alkaline: 30 descriptors (S094 P1 S4; `instrument_drive` 29 and
  `alk_tone` 30 appended after the 28 of S093 P6).
- Colloid: 63 descriptors (S099; was 59 Basic / 64 with chorus rows, then
  §10 simplified to 63). Advanced Colloid (`clx`) uses the same table.
- Tetrakt: 64 descriptors (S096 P1).
- Advanced Colloid (`clx`): 63 descriptors (same table as Basic Colloid
  plus `fx_type`, `fx_depth`, `fx_rate`, `fx_mix`; `csr`/`cbw`/`cdv`/`cwd`
  removed in §10).
- Advanced Alkaline (`alx`): 35 descriptors (same base as Basic Alkaline
  plus `fx_type`, `fx_depth`, `fx_rate`, `fx_mix`; `cbw`/`cdv`/`cwd`
  removed in §10).

Descriptor key lookup is type-local. The same key may exist in multiple
instrument types but resolves against the loaded slot type.

HiHat is the first Choke instrument. Its visible closed-hat row is canonical
`amp_envelope_decay`; its alternate track-7 row is
`amp_envelope_decay_choke`. The old `_closed` and `_open` spellings are load
aliases only and must not be emitted by new conversion/save code. A Choke
instrument may expose any number of `<base>_choke` descriptors. When it is in
slot 6, VOICE7 substitutes each available sibling for its base descriptor;
those siblings remain separate normal modulation targets.

Current keys by family:

- Oscillator and noise: `osc1_wave`, `osc1_pitch_coarse`,
  `osc1_pitch_fine`, `osc1_position`, `osc2_wave`, `osc2_pitch_coarse`,
  `osc2_mod_amount`, `osc2_mod_type`, `osc3_wave`,
  `osc3_pitch_coarse`, `osc3_mod_amount`, `noise_freq`,
  `osc1_noise_mix`.
  `osc1_position` (S086 P3) is 0..127 and moves osc1 by position/128 of the
  phase range (before S094, also the crash sample range). It is the last descriptor
  of each table (index 39; Snare 38), so no existing index moved. An
  absent key loads 0 (`instrumentManager_resetSlot()` zeroes the slot
  before parsing), preserving the old sound; older firmware skips the key.
  It is written in `[params]` and `[morph]` like any image row.
  `oscN_wave` values: 0 `Sin`, 1 `Tri`, 2 `Saw`, 3 `Rec`, 4 `Noi`
  (`OSC_STOCK_LAST` = `NOISE`), then installed catalogue entries from 5
  (`OSC_SAMPLE_START`): `s01..sNN` (samples), `l01..lNN` (looped),
  `w01..wNN` (wavetables). Under `typ` = `wav`, values ≥ 5 are ignored
  (clamped to `Noi`). **S094 P1 S2 removed `Cym` (5, the crash wave):**
  `crashSample[32769]` deleted from firmware; card sample
  `SD_CARD/samples/02_crash.wav` replaces it. A file saved before S094 that
  selected `Cym` (5) now plays the first catalogue entry; values ≥ 6 shift
  down by one. There is no migration. **S093 P3 removed `Re3`/`Sw3` (6/7,
  S086):** a file saved between S086 and S093 that selected entry v ≥ 8
  now plays entry v − 2's catalogue item (v − 2 ≥ 6); 6/7 as osc1 `wav`
  clamped to `Cym` (now removed — clamped to `Noi`). There is no migration.
  Under `smp`/`slp`/`wtb`, the entry type determines what plays.
  **Before S086 the user samples started at 6:** a file saved earlier that
  selected user sample *n* (value 6 + *n*) now plays `Re3`/`Sw3`
  (*n* ≤ 1) or catalogue entry *n* − 2. There is no migration.
  `osc1_type` (S087): 0 `wav`, 1 `smp`, 2 `slp`, 3 `wtb`, 4 `pwm`
  (`OSC_TYPE_PWM`, S094 P1 S3; `OSC_TYPE_MODLIST` = 5, never stored;
  `OSC_BIND_PWM` 3). Missing key defaults to 0 (`wav`).
  `INSTRUMENT_PARAM_FLAG_SELECTOR` — not morphable, stored single-ended.
  Step-automatable with no ramp.
  `osc1_run` (S088): 0 `rst`, 1 `fre`, 2 `itp`. Missing key defaults to 0
  (`rst`, the pre-S088 sound). `INSTRUMENT_PARAM_FLAG_SELECTOR` — not
  morphable, not an LFO/velocity target, stored single-ended, applied before
  the Morph image. Step-automatable with one value per step and no ramp.
  Values above 2 clamp to `itp`. Dtype: `DTYPE_ON_OFF` with the high-nibble
  tag `ONOFF_TAG_OSC_RUN` (1); the low nibble stays `DTYPE_ON_OFF`, so an
  older firmware that ignores the tag reads it as a 0/1 on/off cell.
  `voice_chain` (S089): 0 `T+D` (Trns+Drv, the default chain), 1 `WFd`
  (WavFldr, wavefolder). Missing key defaults to 0 (the pre-S089 sound).
  `INSTRUMENT_PARAM_FLAG_SELECTOR` — not morphable, not an LFO/velocity
  target, stored single-ended, applied before the Morph image. Step-
  automatable with one value per step and no ramp. Values above 1 clamp
  to WFd. Dtype: `DTYPE_ON_OFF` with high-nibble tag `ONOFF_TAG_VOICE_CHAIN`
  (2). Bound via `IM_SPECIAL_VOICE_CHAIN` to `chainType` in each engine
  struct. Under WFd the transient page's `wav`/`vol`/`frq` cells drive the
  fold type/depth/secondary control; the stored `transient_wave` byte is
  reinterpreted as a fold type index (0–7) and clamped only when rendered.
  `osc2_mod_type` (Drum) stores 0 `fm`, 1 `mix`, 2 `snc`, 3 `rng`
  (S085). 0 and 1 keep their pre-S085 meaning; the key is written by
  every save, so older files carry 0 or 1. A byte above 3 plays and shows
  `fm`. An older firmware plays 2/3 as `mix` (its boolean test).
- Filter: `filter_freq`, `filter_reso`, `filter_drive`, `filter_type`.
- Amp envelope: `amp_envelope_attack`, `amp_envelope_decay`,
  `amp_envelope_decay_choke`, `amp_envelope_slope`, `amp_attack_repeat`.
- Pitch envelope: `pitch_envelope_decay`, `pitch_envelope_amount`,
  `pitch_envelope_slope`.
- Voice: `instrument_vol`, `instrument_pan`, `instrument_drive`,
  `instrument_decimation`.
- LFO: `lfo_rate`, `lfo_amount`, `lfo_amount_2`, `lfo_wave`,
  `lfo_polarity`, `lfo_retrigger_voice`, `lfo_sync`, `lfo_offset`,
  `lfo_target_voice`, `lfo_target_param`, `lfo_target_voice_2`,
  `lfo_target_param_2`.
- Velocity: `velo_vol_on_off`, `velo_mod_amount`, `velo_mod_dest`.
- Transient: `transient_wave`, `transient_vol`, `transient_freq`.
- Alkaline (S093 P4/P6, S094 P1 S4; 30 rows, no filter object, distortion
  or transient): `alk_wave`, `osc1_pitch_coarse`, `alk_tuning`,
  `alk_slide`, `alk_cutoff`, `alk_reso`, `alk_envmod`, `alk_decay`,
  `alk_accent`, `alk_drive`, `instrument_vol`, `instrument_pan`, the eight
  LFO rows, `velo_mod_amount`, `velo_mod_dest`, the four LFO targets, then
  (S093 P6) `alk_attack` and `osc1_position`, then (S094 P1 S4)
  `instrument_drive` and `alk_tone`. Appended: stored cell indices, file
  keys before them, automation IDs and NRPN numbers are unchanged.
  `alk_wave`: 0 `Saw` (stock `sawTable`), 1 `Sqr` (the D8 per-octave Q8
  table), 2 `Tri` (S094 P4; `ALK_WAVE_COUNT` 2 → 3); `DTYPE_ON_OFF` with
  high-nibble tag `ONOFF_TAG_ALK_WAVE` (3), a SELECTOR, so automation
  steps between values and Morph never blends them. `alk_tuning` is
  0..127 with 63 centre (±700 cents); `alk_slide` is a latched on/off; the
  five 303 knobs and `alk_drive` (S093 P6: 16^drive, x1..x16) are 0..127.
  `alk_attack` is 0..127 (0 = the former 0.70 ms CPU trigger, 127 =
  0.55 ms) and `osc1_position` is 0..127 (0 free-running, 1..127 = start
  phase pos/128 of a cycle on Saw/Sqr). `instrument_drive` (S094 P1 S4):
  K1 shared key, Alkaline branch in the `IM_SPECIAL_INSTRUMENT_DRIVE`
  writer. Drive amount 0..127 (0 = unity, 127 = max overdrive). Post-VCA
  OTA input gain scaling. `alk_tone` (S094 P1 S4): Alkaline-only. Tone
  0..127 (127 = no filtering / bit-identical bypass, 0 = maximum low-pass).
  One-pole low-pass on OTA output. Mix page: vol pan ton drv.
  **Alkaline type enum:** `ALK_TYP_SAW` 0u, `ALK_TYP_SQR` 1u,
  `ALK_TYP_PWM` 2u (S094 P1 S5; `ALK_TYP_COUNT` 3).
  **Stored bytes keep their keys but change meaning, with no migration (the
  standing rule):** `alk_decay` now spans −20 % / +50 %, `alk_reso` runs
  feedback ×1.5 and `alk_drive` runs to ×16.

## Descriptor Ownership

`ParamDescriptor` is the source of meaning for an instrument parameter:

- SD-card key.
- Short menu label.
- Long edit label.
- Category label.
- Display dtype.
- Capability flags.
- Runtime binding kind and offset/type payload.

The descriptor arrays live next to each instrument implementation. They own
instrument-local meaning. `InstrumentManager` is the registry/lookup layer, not
the owner of parameter text or per-instrument page layout.

The registry also owns immutable load-policy metadata, not serialized file
data: Basic types may appear without limit, Advanced types are limited to two
per Kit, and Choke types opt into slot-6 VOICE7 `_choke` substitution. Current
types are Drum/Basic, Snare/Basic, Cymbal/Advanced, and HiHat/Advanced|Choke.

Descriptor flags:

- `INSTRUMENT_PARAM_FLAG_MORPHABLE`: the descriptor has main and morph endpoint
  values and participates in the morph worker.
- `INSTRUMENT_PARAM_FLAG_MODULATABLE`: the descriptor is allowed in
  velocity/LFO target pickers.
- `INSTRUMENT_PARAM_FLAG_AUTOMATABLE`: the descriptor is allowed in step
  automation target pickers.

Normal `ROW` and `ROW_MENU` descriptors use `FLAGS_IMAGE`:

```c
INSTRUMENT_PARAM_FLAG_MORPHABLE |
INSTRUMENT_PARAM_FLAG_MODULATABLE |
INSTRUMENT_PARAM_FLAG_AUTOMATABLE
```

`ROW_NOBIND` descriptors have `flags=0` and are single-endpoint supplemental
values. Target selectors remain `ROW_NOBIND`.

`ROW_NOBIND_IMAGE` is used for image parameters that are
morphable/modulatable/automatable but do not write through an instrument-struct
offset. `ROW_SLOT_DECIMATION` is an explicit wrapper around this pattern so the
voice-local `instrument_decimation` row advertises its morph/mod/automation
contract at the descriptor site without creating a second flagging system:

- `instrument_decimation`
- `velo_mod_amount`

These apply through binding kinds instead:

- `INSTRUMENT_BIND_SLOT_DECIMATION`
- `INSTRUMENT_BIND_VELOCITY_AMOUNT`

## Scene Instrument Storage

Each `scene_t` owns one `kit_t`. Each `kit_t` owns six
`kit_instrument_slot_t` records.

`scene_t` and `kit_t` deliberately retain no Bank, Scene, Kit, Instrument,
filename, or stem text. Their only contents are playable settings, Instrument
types, and parameter images; Pattern lives in separate `pat_scene_region_t`
storage. HCNAMES owns display identity; the
immediate filesystem operation derives a component from an identity/index stem,
slot context, and registry extension.

`storage_kitset_t` still carries six LFN-sized `file=` components while one
Kit/Scene manifest is actively parsed. That 312-byte parser object is bounded
operation state needed to open the six files named by that on-card manifest; it
is not copied into the resident Scene and is not a browser/key cache.

`kit_settings_t` owns generated Kit-level values, including the non-Choke
slot-6 track-7 alternate-decay main and Morph endpoints.

Each instrument slot owns:

- `type`
- `parameter_images.instrument_parameters[64]`
- `parameter_images.morph_instrument_parameters[64]`
- `parameter_images.morph_interpolation[64]`

Arrays are indexed by descriptor index for the slot's current instrument type.
Descriptor index `0` is valid; empty menu cells use `INSTRUMENT_MENU_EMPTY`
(`0xff`) and skip cells use `INSTRUMENT_MENU_SKIP` (`0xfe`).

Canonical wide instrument parameter IDs, used only for lookup/runtime
resolution rather than resident target storage:

```c
id = slot * INSTRUMENT_PARAM_COUNT + descriptor_index
```

Current bounds:

- `INSTRUMENT_SLOT_COUNT`: 6.
- `INSTRUMENT_PARAM_COUNT`: 64.
- Voice parameter IDs: `0..383`.
- Scene modulation IDs occupy block 6 from `INSTRUMENT_VOICE_ID_COUNT`
  (`384`): `384..389` `1vm..6vm`, `390` retired `srt` placeholder (S075;
  rejected by validation, existing entries do nothing), `392..397` `1ou..6ou`,
  `398..403` `1fx..6fx`, `404` `fxm` (Effect Morph).
- Block 7 `448..510` addresses Effect-local parameters `0..62` of the
  Scene's Effect type; `511` is the Pattern off sentinel. See
  `EFFECTS_BUS_REFERENCE.md` §11.

`morph_interpolation[]` is runtime-derived state and is not serialized.

Resident parameter values are `instrument_param_value_t` bytes. Resident
target selections are `instrument_target_token_t` bytes, with
`INSTRUMENT_TARGET_TOKEN_OFF` equal to 0xff. Local target values are compact
indices, LFO voice selection uses self/voice/Scene values, and storage/menu
code expands a token only when resolving or displaying it. A saved Scene/Kit
must not store the wide ID above as a target token.

## Current Kit Load Path

Boot library/index and initial-load path:

1. `scene_initAll()` writes valid default Instrument types into every retained
   Scene slot; `bank_init()` establishes the empty/default Bank identity.
2. `dsp_init()` calls `instrumentManager_runtimeInit()` only after those type
   records exist, so a zero-valued raw BSS slot is never mistaken for a valid
   Drum assignment.
3. `filesystem_initCardAndMountBlocking()` mounts the card.
4. `filesystem_requestScanKits()`, `filesystem_requestScanScenes()`, and
   `filesystem_requestScanBanks()` scan the three numbered root libraries.
5. Each root index wrapper repairs its namespace, performs any Kit quarantine,
   rescans, and writes `/Kit/.hcindex`, `/Scene/.hcindex`, or `/Bank/.hcindex`
   with all 1,000 slot rows preserved.
6. `filesystem_createBootIndexBlocking()` repairs every registry-owned
   Instrument namespace, then scans and writes each typed `.hcindex` one type
   at a time.
7. Boot reloads `/Bank/.hcindex`. With AutoSave ON, stage 10b validates the
   HCPR pair; stage 11 then tries the matching-winner reader, the gated
   HCNAMES-authoritative reader, and finally the canonical Bank/Scene/Kit
   ladder in that order. AutoSave OFF goes directly to the canonical ladder.
8. On canonical fallback, Boot checks BankData's restore coordinate (default
   slot 000 on cold initialization). If that row is absent, it loads the Scene
   or Kit index before requesting the existing fallback ladder.
9. `filesystem_loadKitDirectory_tick()` opens the cached kit folder, parses
   `kitset.kcg`, resets slots in `fs_stage_workspace.kit_stage`, then parses
   each listed instrument file into that staged descriptor-indexed storage.
10. After every file validates, filesystem copies the complete staged Kit into
   each selected Scene. It does not replace PatternData or Scene settings.
11. Completion callback sets `PRESET_OP_KIT_LOAD`.
12. `menu_pollPresetStatus()` starts sound apply.
13. Before audio starts, `menu_startSoundApply()` calls
   `preset_sendDrumsetParameters()` synchronously to clear the outgoing graph
   and reset/image-apply every active Scene slot.
14. After `audioCodec_init()`, `main.c` starts the complete ordinary deferred
   Scene worker. It repeats the live Scene-switch clear/image sequence and
   performs the all-source LFO/velocity rebind only after every tagged runtime
   member has its final type.
15. Normal boot does not call the resident-name snapshot writer. Existing
    HCNAMES rows survive unless a successful load operation owned and updated
    them.

Runtime kit loads use the same Scene-owned apply logic, but the post-load apply
is chunked through `preset_startLoadApply(scene_mask)` (S097 P3; was
`preset_startDrumsetApply()`) / `preset_tickDrumsetApply()` to avoid foreground
bursts after audio is running. `preset_startLoadApply` applies the active Scene
only when the Load's destinations include it; otherwise it re-arms only the
slots whose tracks play a loaded Scene. Every other caller (Bank, All/
Performance, Kit Morph, copy/clear, boot) passes `MENU_SOUND_APPLY_ALL_SCENES`.
The worker remains active through its final all-source rebind; reaching a zero
slot-pending mask does not by itself mean Scene activation is complete.

After a Scene or Pattern Load into a playing Scene, `filesystem_patternRealign
PlayingTracks(scene_mask)` calls `seq_refreshTrackEffectiveParams()` then
`seq_realignTrackToMasterClock(track)` for each track whose played Scene is in
the mask. This prevents Pattern timing drift when a region's defaults
(length 16, default scale) are picked up by `presetMorph_tick()` before the
header extension is read. Sites: Scene Load phase 52, Pattern Load phase 14
(success and error), Bank Load phase 17 (empty Scenes).

Current production boot also contains four pre-audio SD pacing boundaries:
250 ms before `SD_init()`, 1 ms between ACMD41 attempts with a one-second
timeout, 50 ms after mount before the first library scan, and 50 ms after index
generation before Bank reload/load. These were added after one intermittent
warm-boot report. They are boot-only timing policy, not asyncfatfs/runtime
pacing, and did not establish a reproducible root cause or verified fix. If a
hang recurs, localize its blocking stage without adding further blind delays.

## Current Root Instrument Load Transaction

Root Instrument Load is one explicit Scene, slot, type, and browser-index
request. Filesystem copies the selected typed-index key into immutable
operation scratch, validates the file into the one Instrument stage, and
publishes its display stem through the active identity row only after success.
Asynchronous parsing never resets or alters the live destination Scene slot.
The browser request first obtains a validated selected-type index through the
direct-open/recovery contract above; a failed index completion cannot dispatch
an Instrument payload load.

For an inactive destination Scene, Preset commits the slot image only. For the
active Scene, the ordered transaction is:

1. clear all six current LFO target pairs and velocity targets while outgoing
   Scene slot types still resolve their old runtime nodes;
2. copy the staged slot into SceneData and publish name identity separately;
3. reset only the new type's runtime instance and apply the loaded slot route;
4. rebuild all six retained descriptor Morph/runtime images;
5. normalize each source's LFO voice/parameter pairs and velocity target, then
   reinstall all six source relationships;
6. release Menu controls.

The all-source pass is required because any source may target the replaced
slot. Accepted Preset request coordinates remain immutable across filesystem
read, commit, Morph rebuild, and rebind. Menu may still accept number-only
encoder movement and coalesce the newest desired pool row while an older
request drains; Scene, voice, type, and mode changes remain session boundaries.
Filesystem remains single-operation, and completion must use the accepted
operation tag rather than the mutable cursor.

Normal Instrument Load entry captures the current voice into Preset's RAM
snapshot (type, Normal image, Morph image) and retains one nine-byte original
label. The synthetic `kit` row sits above pool `000`. Returning to it rebuilds
the staged slot from the snapshot and commits it through the ordered Preset
apply, waiting for the same idle point the former file restore's completion
used. Negative turns already clamped at `kit` are no-ops, and crossing to `kit`
cancels any obsolete deferred pool retry. Voice/type/mode/Scene/exit
invalidates the SRAM session. Legacy `.hctmp.<ext>` files may remain on SD but
are never indexed or authoritative.

## Runtime Apply Path

Loaded or edited descriptor values are applied through Preset and
InstrumentManager:

- Menu instrument-cell edits call `preset_setInstrumentParameter()` when the
  descriptor is morphable.
- Non-morphable cells call `preset_setSupplementalParameter()`.
- `presetMorph_tick()` calls `preset_applyInstrumentRuntimeValue()` for each
  morphable descriptor.
- `preset_applyInstrumentRuntimeValue()` resolves the slot type and descriptor
  and calls `instrumentManager_writeRuntime()`.
- `instrumentManager_writeRuntime()` applies either a runtime instance offset
  or a supplemental binding kind.

Runtime writer coverage added in Session 032:

- Oscillator coarse/fine rows update `OscInfo.midiFreq` high/low bytes and call
  `osc_recalcFreq()`.
- Snare `noise_freq` writes the noise oscillator frequency.
- Filter frequency/resonance/drive/type use the old value shapers/setters.
- Filter type preserves the old `value + 1` rule so DSP type `0` remains off.
- Amp envelope attack/decay/slope use envelope setters.
- HiHat base/Choke decay use `slopeEg2_calcDecay()`.
- Pitch envelope decay/slope/amount use the existing pitch-envelope semantics.
- Transient waveform/frequency use transient setter/old pitch formula.
- Instrument drive uses `setDistortionShape()`.
- LFO rate uses `lfo_setFreq()`.
- Decimation writes `mixer_decimation_rate[slot]` through the old taper.
- Velocity amount writes `velocityModulators[slot].amount`.
- Simple linear fields still use the generic offset writer.

## Voice Menu Pages

Static non-voice pages still use `Core/Menu/menuPages.h`.

Voice pages are now dynamic descriptor cells:

- `VOICE1_PAGE` through `VOICE6_PAGE` resolve the descriptor layout for the
  instrument type currently assigned to that logical slot.
- `VOICE7_PAGE` remains the alternate trigger/menu view for slot 6.
- For a slot-6 Choke type, VOICE7 replaces a displayed base descriptor with its
  available `_choke` sibling.
- For a non-Choke slot-6 type with `amp_envelope_decay`, VOICE7 exposes the
  generated Scene Kit alternate-decay setting; without that descriptor it uses
  the ordinary slot-6 page.

The menu resolver produces a `menu_cell_t`:

- `MENU_CELL_STATIC`
- `MENU_CELL_INSTRUMENT`
- `MENU_CELL_EMPTY`

Instrument cells carry:

- slot
- descriptor index
- descriptor pointer

Display text comes from the descriptor:

- normal view: `short_name`
- edit view: `category` and `long_name`
- dtype: `descriptor->dtype`

Values come from Scene storage:

- normal voice mode: `instrument_parameters[]`
- `SHIFT+VOICE` morph endpoint view: `morph_instrument_parameters[]`

The layouts are stored in instrument files as `instrument_menu_page_t` arrays.
They use instrument-local enum names such as `DRUM_PARAM_OSC1_PITCH_FINE`, not
raw descriptor numbers and not voice-instance-specific names.

Non-instrument cells from old voice pages, such as track MIDI channel/note,
pattern length, or audio output, are not forced into instrument files. They
remain owned by Menu/Scene/Pattern areas.

## Morph, Modulation, and Automation

Morph values are user-facing 0..255 parameters. Menu edits and future file
storage should preserve that 0..255 range. MIDI CC and step automation are
7-bit input paths; they need explicit conversion into the morph range:

- Input `0..126` maps to `value * 2`.
- Input `127` maps to `255`, so the endpoint is reachable.

Current descriptor Morph state after Session 033:

- Instrument files can carry `[morph]` endpoint values.
- Missing `[morph]` copies main endpoint values into morph endpoint values.
- Scene instrument slots store main endpoint, morph endpoint, and derived
  interpolation images.
- The Morph worker runs against Scene-owned descriptor images and applies one
  descriptor per foreground pass.
- The worker uses the active slot's current instrument type and descriptor
  table, so instrument swapping remains dynamic and the Morph engine does not
  own hardcoded parameter lists.
- **S075 F3 priority:** step automation wins until the voice's next trigger;
  a menu edit changes an endpoint and applies that parameter's resolved Morph
  interpolation immediately; external MIDI is lowest priority and stores the
  active Scene's Normal endpoint for the Morph worker. Held automation is not
  overwritten by a Morph-base runtime write.
- Per-voice Morph amounts live in `scene_settings_t.voice_morph_amount[6]`.
- PERF shows two four-cell screens: `mrp 1vm 2vm 3vm` and `4vm 5vm 6vm fxm`
  (S075: `fxm` is the active Scene's Effect Morph, committed like the Effect
  page's `mrp` and fanned out through the edit mask, double pot speed).
- Setting global `mrp` bulk-sets all six per-voice Morph values.
- Per-voice Morph is the actual Morph-engine control. Global Morph is only a
  convenience set operation.

Target selection stores compact byte tokens, not wide descriptor IDs or legacy
`modTargets[]` indices. Target display/resolution helpers enumerate active
Scene descriptors and convert the token to a wide ID only at that boundary.

Current working target state:

- Off targets use `INSTRUMENT_TARGET_TOKEN_OFF` (`0xff`).
- Target menu display expands compact local or Scene tokens to names only for
  presentation; SceneData stores the byte token.
- InstrumentManager validates resolved targets by descriptor/Scene flags. LFO
  namespace value 8 is `fx`: its parameter token is an Effect-local row index
  normalized against the Scene's current Effect type during rebind.
- The velocity target picker is self-scoped: it offers one `off`, modulatable
  descriptors for the source voice's current Instrument, and the source-voice
  Morph token 0x40 where applicable. It does not browse arbitrary other voices
  or the general Scene namespace.
- The LFO target picker shows self, voice destinations `1..6`, `scn`, and `fx`.
  Namespace value 8 (`fx`) stores an Effect-local row index and revalidates it
  against the Scene's current Effect type during rebind. For a voice
  destination, the compact parameter picker shows modulatable local
  descriptors; `scn` uses the Scene target token domain and `fx` uses the
  Effect-local token domain.
- The parameter picker skips non-modulatable descriptor rows. It does not show
  repeated `off` placeholders for skipped rows.
- If the selected target voice changes and the previous target parameter is not
  valid for the new destination, the parameter resets to `off`.

Current LFO shape:

- Each voice owns one LFO oscillator/configuration.
- That LFO has two target selector pairs and two amounts:
  `lfo_target_voice/lfo_target_param/lfo_amount` and
  `lfo_target_voice_2/lfo_target_param_2/lfo_amount_2`.
- `lfo_polarity` is shared by both target pairs and displays only `neg`, `pos`,
  and `bi`.
- Negative polarity applies original-LXR value-relative math in descriptor
  parameter space: `base * (1 - amount + amount * source)` for zero-based
  domains. It does not subtract a full raw runtime range.
- Positive polarity applies upward from the base/default value.
- Bipolar polarity applies equally around the base/default value where the
  destination range allows it.
- LFO VOICE menu short pages are:
  `frq snc wav ofs`, `rtg pol am1 am2`, and `vo1 ds1 vo2 ds2`.

Current velocity modulation behavior:

- Direct descriptor targets write through the descriptor-aware runtime path.
- Voice-local `instrument_decimation` is a descriptor target using the special
  `INSTRUMENT_BIND_SLOT_DECIMATION` binding.
- Scene per-voice Morph targets are retained set operations on
  `voice_morph_amount[slot]`, scaled by velocity and amount, and update the
  PERF menu value.

Current LFO modulation behavior:

- Direct descriptor targets install InstrumentManager adapters, not raw
  runtime pointers. The adapter captures the Scene/Morph base descriptor value
  and descriptor modulation domain, shapes the temporary parameter-domain value,
  and applies it through `instrumentManager_writeRuntime()` so envelopes,
  filters, pitch, transient, distortion, and LFO-rate writers keep their normal
  scaling and side effects.
- Voice-local `instrument_decimation` uses the special supplemental binding.
- Per-voice Morph LFO modulation is a hidden secondary layer using
  base-independent direction and normalized depth (Session 071). The
  InstrumentManager encodes polarity to direction (`NONE`/`MAIN`/`MORPH`) +
  depth without reading the morph base. The morph engine resolver computes
  signed deltas from the current effective base (step override if active, else
  retained) at resolution time: MORPH direction scales `depth` over `(255 - base)`,
  MAIN direction scales `-depth` over `base`. This eliminates stale-base errors
  when step automation changes the base between LFO sample and resolve. The
  layer does not move the PERF menu value.
- Multiple LFO sources targeting the same voice Morph sum their signed deltas
  around the effective base value, then clamp to `[0, 255]`.
- The Morph worker adds one extra foreground pass for each voice whose Morph is
  currently LFO-modulated. It still interpolates one descriptor per pass rather
  than trying to recalculate a whole voice immediately.
- The retired `srt` target (S075) does nothing as an LFO destination.

Current target limitations:

- (Closed) `AutomationNode` and the legacy MIDI CC/CC2 playback
  (`midiParser_ccHandler()`) no longer exist: `AutomationNode` was removed
  with the old pattern storage, and S083 deleted the legacy CC map with
  `MidiParser`.
- `preset_applyInstrumentRuntimeValueInternal()` currently ignores its
  `recordAutomation` argument.
- `seq_recordAutomation()` still accepts/narrows destination as `uint8_t`.

External MIDI parameter writes (NRPN, Learn, CC1) are menu edits since S083
(`menu_commitTargetEdit()`, `MIDI_SPEC.md` §5.6): the value is clamped to the
same menu domain as a VOICE edit, stored as the active Scene's Normal
endpoint, fanned out through the edit mask, marked for AutoSave and saved
with the Scene. Step automation, its storage, recording and display use the
canonical descriptor/Scene target IDs (`PATTERN_DYNAMIC_STACK.md`).

The main remaining modulation correctness follow-up is dynamic owner enumeration
for non-adapter paths: `modNode_resetTargets()` and
`modNode_directOriginalValueChanged()` still enumerate fixed global nodes rather
than all dynamic runtime-pool sources. Descriptor LFO targets no longer use the
raw runtime-float backend, but any future direct backend must not write shaped
DSP members such as `SlopeEg2.decay` for byte-domain descriptors.

## Pattern

Status: current pattern load/save is a bridge shape; final storage is deferred
to the dynamic stack Pattern implementation.

`Pattern/` is a root-level pool of pattern files:

```text
Pattern/
  <pattern name>.pat
```

Files are browsed alphanumerically. A pattern file can be loaded into a scene.
Current files are `NNN <name>.pat`; a Scene directory instead contains exactly
one `<name>.pat` child. Use the firmware's Load/Save operations rather than
renaming files to a fixed `pattern.pat` convention.

Current Pattern notes:

- Each resident Scene owns one 10,519-byte dynamic Pattern region.
- PAT4 persists trigger state, dynamic note/velocity/probability blocks,
  allocator state, and current Pattern/track parameters.
- Legacy v1-v3 text files are import-only and cannot represent the complete
  current object.
- Hidden per-Scene Pattern AutoSave files are root implementation artifacts,
  not browser/library entries.

## Sample

Status: catalogue v3 installed by `Load:[Samples]` (S087 initial; S093 P8
catalogue v3). Root pool naming is part of the future typed layout.

`/samples/` contains `.wav` files to write to flash. The installer walks
files first, then subfolders, in natural order (`storage_naturalCompare()`),
depth limit 3. Only mono 16-bit 44.1 kHz PCM WAV files are accepted (S093
P8 D10: 8-bit WAV files are skipped).

```text
/samples/
  01_kick.wav
  02_snare.wav
  subfolder/
    hat_open.wav
```

Numeric prefixes are stripped from display names (`01_kick.wav` → `kick`).
Names over 8 characters show first 4 + last 4 (`longfilename.wav` →
`longname`). Up to 128 samples.

**Stock card samples.** The card image ships with samples generated from
firmware ROM data that was removed:

- `02_crash.wav` (S094 P1 S2): 16-bit mono, 32,769 frames, `smpl` loop
  0..32,767. Generated by `tools/samples/make_crash_wav.py` from the
  deleted `crashSample[32769]` ROM array. Conversion `(u − 127) × 256`
  exact. Provenance: freesound, X-Act, CC0.

The `osc1_type` selector chooses how samples play: `smp` (one-shot), `slp`
(looped, from `smpl` loop or whole file), `wtb` (wavetable, see below).
The modulator `wav` list and the transient click list also reference
installed samples. Looping is determined by the `slp` type and the `.wav`
file's `smpl` loop chunk (loop 1 when present, else the whole sample).

## Wavetable

Status: catalogue v3 (S087 initial; S093 P8 catalogue v3 with 1,024-point
16-bit copies and 8-bit removal). The library/browser remains deferred.

`/wavetables/` contains one subfolder per wavetable; the `.wav` files inside
are frames. Natural order. At most 128 frames per wavetable, any source
frame length 16..2,048 points (A16). Up to 128 wavetables.

```text
/wavetables/
  000_saw_morph/
    001.wav
    002.wav
    ...
  001_pad_evolve/
    001.wav
    002.wav
```

Wavetables are loaded during the sample-load process. **S093 P8:** each
frame is resampled at install time to a 1,024-point 16-bit row by a
band-limited periodic resampler (H=32). The stored frame is always
1,024 × int16 (2,048 B); the catalogue entry's `frame_len` is 1,024 and
`bits` is 16 regardless of source. 8-bit WAV files are skipped (D10).
24-bit sources are converted to 16-bit; stereo to mono. This is catalogue
v3 (`LXC3`); a v2 card reads as STALE and must be reinstalled via
`Load:[Samples]`.

A `wtb` oscillator operates on one wavetable at a time; `pos` selects the
frame position, and frame blending uses the interpolation slots
(`OSC_INTERP_AUDIT.md`). The Alkaline instrument also reads wavetable
frames through its fused table loop (S093 P8 revision 3: blend with an
interpolation slot, claimed in the async). `w` entries in the modulator
`wav` list use the wavetable's first frame. The menu shows the wavetable
name.

## Effect

Status: Scene/Bank child storage implemented in Session 072 ST6; root library
browser remains deferred.

`Effect/` is a root-level pool of effect files:

```text
Effect/
  <effect name>.fx
```

Files are browsed alphanumerically when the Effect library is implemented. An
effect file can be loaded into a scene. Scene children use `<name>.fx`; the
blank-name fallback is `none.fx` while the HCNAMES cell stays blank.

Scene `<name>.fx` stores the scene's retained Effect settings and sequence in
the v2 schema. The library/browser and step automation UI remain future work.

## Instrument

Status: root browser with selected-type metadata repair, one-slot load,
Instrument Morph Load, and standalone root Instrument Save are implemented.

`Instrument/` is a root-level pool of instrument files:

```text
Instrument/
  <instrument name>.<type>
```

Files are browsed alphanumerically by type when loading into a kit in a scene.
Users may copy instrument files from a kit folder into this pool, or save one
resident voice to the pool from nested Save-page Instrument Save. Users should
not copy files from this pool directly into a kit folder; kit membership is
controlled by `kitset.kcg`.

Entering Instrument Load on a voice shows the current Kit membership stem.
Changing the type row is a non-destructive filter/policy operation. Moving the
lower row selects one root pool file and immediately starts the staged
transaction described above. Basic/Advanced assignment policy is defined by
the firmware registry, never by file contents.

Entering Instrument Save on a voice from the Save page shows the source slot's
current type and an eight-character editable stem. OK writes the selected
resident Scene/voice to `Instrument/<stem.ext>`, where the extension comes from
the source slot type. The source Scene, source voice slot, type, and visible
target filename are captured when the request is accepted so later UI movement
cannot retarget an in-flight save.

Initial recognized instrument types:

```text
.drm
.snr
.cym
.hat
```

## Current Load/Save Menu Reachability

Status through Session 073. The type rows each page cycles through are the
whitelists `menu_loadSaveLoadTypes[]` and `menu_loadSaveSaveTypes[]` in
`menu.c`:

- Load: Kit, KitMrp, Scene, Bank, Pattern, Samples.
- Save: Kit, KitMrp, Scene, Bank, Pattern.
- `Load:[Kit     ]`, `Load:[KitMrp  ]`, `Load:[Scene   ]`, and
  `Load:[Bank    ]` are promoted top-level entries.
- `Save:[Kit     ]`, `Save:[KitMrp  ]`, `Save:[Scene   ]`, and
  `Save:[Bank    ]` are promoted top-level entries.
- `Load:[File]`, `Save:[File]`, `Load:[Dir]`, `Save:[Dir]`, and
  `Save:[sDir]` are retired. Their compatibility calls return no result and
  cannot allocate/rebuild the removed diagnostic caches, even in Dev Mode.
  Two 49-byte Menu compatibility strings plus nine bytes of result-screen
  scalars remain linked but unreachable (107 bytes total); they are residual UI
  state, not filesystem list caches or musical identity.
- Scene and Bank load/save use explicit OK/OW confirmation. They do not
  live-load on scroll.
- An accepted OK/OW request changes the confirmation field to `...` (Bank
  Load/Save: the 1-based child progress `01.`–`16.`), suppresses every
  cursor/underline, and locks Load/Save input until all filesystem, DSP, and
  operation-specific terminal work completes. Completion always resets to the
  bracketed top-level type row and restores `ok` or `OW` (`mr`/`MR` in
  Merge). Preparatory index work may use the storage gate but never displays
  `...`. **Exception (S082 P3):** an unlocked background Bank Load frees every
  page except Load/Save from phase 5; Load/Save then shows only the frozen
  Bank Load screen (`MODULE_INTERCHANGE_SPEC.md`, "Background Bank load").
- Load:Bank entry continues a successful `/Bank/.hcindex` load directly into
  a child preview of the highlighted Bank. Since S082 P1 the preview **never
  holds the input gate** (Load/Save Slot Scrolling Policy, `MEMORY.md`): the
  number and name update at once, the SEQ LEDs stay dark until the preview of
  the shown slot completes, and every new selection cancels a running
  preview. Bank Load OK stays refused until a valid preview of the shown slot
  exists, so a zero-mask OK is still impossible; Bank Save OK during a preview
  cancels it and needs a second press.
- Kit and KitMrp keep live-on-scroll load behavior.
- VOICE press on the Load page enters nested Instrument Load.
- VOICE press on the Save page enters nested Instrument Save/InstrumentMrp Save.
- Root Kit, Scene, and Bank browser names use one shared 1,000-row SRAM cache.
  Save completion performs a physical rescan and durable `.hcindex` rebuild
  before returning control to Menu; entry/type changes dispose and reload that
  cache as described in the name-index section above.
- Root Scene and Bank Load do not use that Save rebuild. After payload/HCNAMES
  completion and shared DSP activation, Menu performs one read-only reload of
  the unchanged selected root index and only then terminates the command.
- Combined Kit/Instrument entry loads one Scene's Kit plus six Instrument
  identity rows into the dedicated HCNAMES mirror, then loads the requested
  browser index into `fs_list_cache_name`. Normal actions mark rows dirty;
  Scene Load actions accumulate their destination mask; leaving the family
  performs at most one HCNAMES rewrite.
- When `hcnames_mirror_valid` is VALID, the Menu's seven-row entry requests are
  served from that mirror and finish DONE on their first facade step with no
  card read (S090 P1). Every row overlay marks the mirror INVALID first and
  VALID is set only after a complete read or a writer's final sync, so VALID
  means the mirror equals the card. The Menu also writes its dirty rows before
  the entry read. This path does not reload `fs_resident_source[]` from the
  card; the RAM register is kept. Scope limit: a card edited on a computer is
  seen after a power cycle; the card is not hot-swappable.
- Within one Load/Save session, a VOICE change between two voices of the same
  Instrument type (and a Morph toggle) reuses the loaded Instrument index from
  `fs_list_cache_name` instead of reading `.hcindex` again (S090 P1, 6a-i).
  The reuse test requires the INSTRUMENT domain, the exact type and an idle
  facade, because the domain tag is set when a request starts. The cache is
  still cleared on Load/Save exit; A -> B -> A costs one read per switch.

- **`Load:[Samples]`** (Load page only; restored in Session 073, missing
  from `menu_loadSaveLoadTypes[]` since July): OK runs the modal
  `menu_loadSamplesModal()`. It first waits up to 10 s (`Waiting SD...`) for
  a storage operation that was already running, suspends audio, erases
  on-chip sample sectors 7–11, installs the card's `/samples` folder, then
  appends `/loops`, and reinitialises audio. Only mono 16-bit 44.1 kHz PCM
  WAV files are accepted; files are taken in whole-filename order with ASCII
  case folded. Save has no Samples action.

Still compiled but intentionally gated from the normal type cycler:

- `Settings` / Globals
- All
- Performance
- legacy Morph

Do not widen the type cycler by enum order. Promote one operation at a time
after retesting it on the Session 036 asyncfatfs foundation.

## Save Operations

Implemented:

- Kit save writes a `Kit/<NNN Name>/` folder in the same logical shape the
  current loader accepts: `kitset.kcg` plus six instrument files. The folder and
  member files are created through asyncfatfs LFN primitives, with returned 8.3
  aliases used for `kitset.kcg` references/open paths.
- Instrument save writes one resident Scene/voice slot to the root
  `Instrument/<type>/` pool. It creates/opens the typed registry directory with
  LFN/case-sensitive asyncfatfs APIs, opens the target display filename with
  `afatfs_fopen_lfn()`, streams the descriptor-keyed instrument schema, and
  updates the active typed browser cache without retaining a per-type array.
- KitMrp and InstrumentMrp Save use the same text schemas as normal saves, but
  for morphable parameters they write the current per-voice interpolated value
  into both `[params]` and `[morph]`. This is a flattened snapshot of the
  current morph position, not an inverted endpoint pair. Morph Save does not
  rename the resident kit or instruments.
- Scene Save writes a root `Scene/<NNN Name>/` directory. The writer streams
  `sceneset.scg`, creates `Kit <kit name>/`, streams embedded `kitset.kcg`
  without `audio_out`, writes six embedded Instrument files, writes the named
  v4 Pattern child, and writes `<effect name>.fx` v2 (blank uses `none.fx`).
  Scene and embedded Kit names are directory-owned; the Effect name is its
  independent HCNAMES filename stem.
- Bank Save writes bankset.bcg version 2, one local `SS <scene name>/`
  payload for every bit of the write mask (minus any Option 2 clean-Scene
  skip, Session 058), and since S082 **deletes every child in the empty
  mask** (Replace: deselected or non-present Scenes are "saved empty");
  children in neither mask are untouched. A Merge Save reads the slot's old
  manifest first so untouched children drop the written Scenes from their
  edit masks (phases 61–64), and Save never changes the resident present
  mask, active Scene or edit masks (see "Current Bank behavior"). A zero
  write mask is valid.
  **As of Session 057, the root Bank directory itself
  is scanned and reused (opened directly if the same slot/name already
  exists, renamed-then-opened if the name changed, created only if absent)
  rather than deleted and recreated, and each selected child is individually
  deleted-then-written in place** — replacing the earlier design where the
  entire target Bank tree was deleted before any replacement child was
  written. This closes two bugs: an `afatfs_deleteTree()` failure on a
  quarantined `errKit` directory's rewritten LFN entries could previously
  abort mid-delete and leave the Bank partially destroyed (`ErrS05`), and a
  partial `Save:[Bank]` (fewer than all resident Scenes selected) previously
  deleted every **non-selected** child along with the rest of the tree.
  Non-masked children are now never touched. Full detail in
  `057_SESSION_HANDOFF_LOG.md` §10.
- After Kit, root Scene, or root Bank Save completes its physical directory
  write and final FAT flush, firmware rescans that parent directory and
  rewrites the complete slot-ordered `.hcindex`. The original Save completion
  callback is delayed until this rebuild is durable; the Save menu then
  refreshes the current slot's displayed name from the active shared cache.
- Normal Kit and Instrument Save also update their active identity row(s) and
  mark the combined name session dirty; HCNAMES is rewritten once at the
  family boundary. Morph saves preserve resident identity. Scene and Bank
  operations own their targeted/full-register HCNAMES transaction as part of
  their completion chain.

Session 082 P1 — Scene 17 name capture and Saves from Scene 17:

- **Why a capture:** HCNAMES rows 1..16 describe resident Scenes only and
  are replaced by the very Bank load that created Scene 17, and the runtime
  identity block (`fs_identity_name`) holds eight rows and is cleared at
  every Menu session exit. Without the capture, every save from 17 would
  prefill and write `Empty` names (D29).
- **Name capture** (`fs_background_name[10][9]`, 90 B, rows
  `FS_BACKGROUND_NAME_SCENE`, `_KIT`, `_INSTRUMENT_0..5`, `_PATTERN`,
  `_EFFECT`): the fresh Scene 17 build calls
  `filesystem_backgroundNamesCaptureScene(active)`, which copies all ten rows
  of the active Scene from the **in-RAM HCNAMES mirror** (no card read; an
  invalid mirror gives `Empty`). Each slot copied on the per-track path (and
  each slot a rebuild copies) calls
  `filesystem_backgroundNameCaptureInstrument(dst_slot, src_scene, src_slot)`
  so the name follows the voice's data. The capture is valid while
  `scene_backgroundExists()`, left stale after the release and overwritten by
  the next build.
- **Reads for index 16:** `filesystem_residentInstrumentName()`,
  `filesystem_residentKitName()`, `filesystem_residentSceneName()`,
  `filesystem_residentPatternName()` and
  `filesystem_sceneComponentNameRaw(16, ...)` return the capture, never
  HCNAMES. Menu name scratch keyed to 16 is dropped after every build/rebuild
  (`menu_backgroundNamesChanged()`).
- **Saves from Scene 17** (Scene, Kit, KitMrp, Instrument, InstrumentMrp,
  Pattern): the HCNAMES publication mask is zero
  (`(scene < SCENE_COUNT) ? (1u << scene) : 0u`), so no resident row
  changes; the Scene Save writer names its Pattern child, `.fx` child and
  member files from the capture. After a successful **normal** save the
  matching capture row is renamed with `filesystem_backgroundNameSet(row,
  name)` so the next prefill shows the saved name; KitMrp and InstrumentMrp
  saves are identity-neutral, as for resident Scenes. Scene Save still runs
  `filesystem_prepareResidentNamesCache()` before its HCNAMES update on both
  paths (F9 ordering rule).
- **Register reset ordering (S082 F9, binding):** every HCNAMES request
  function calls `filesystem_prepareResidentNamesCache()` (which turns every
  non-dirty source UNKNOWN while keeping the refreshed witness) **only after
  `filesystem_start()` accepted the operation**. A refused start that had
  already reset the register would leave a `?` + R image for the next writer
  to persist, which boot then treats as Case 3 (the probable route of the
  S082 F5 Scene 2 invalidation).

Still future:

- Pattern save writes the final dynamic-stack pattern format once implemented.
- Effect save writes the selected effect stack/settings format once effects
  exist.
- `settings.cfg` save writes the strict allowlisted system/global settings and
  active Bank number. There is no current .settings.cfg backer.

The current legacy non-Kit save paths are implementation leftovers and should
not be used as the new-format specification.

### Save/Overwrite Safety

Root library replacement must be scoped by parent directory and product parser:

- Enter the correct root directory first, such as `/Kit/`, `/Scene/`, or
  `/Bank/`.
- Scan only immediate child objects in that parent.
- Parse visible display names with the correct parser:
  - root libraries use three-digit `NNN <name>`;
  - Bank-local child Scenes use two-digit `SS <name>`.
- Delete or replace only physical objects whose parsed slot equals the target
  slot.
- Never run a recursive delete from the filesystem root using a broad target
  string.

Kit Save may use short-alias fallback for older/converted Kit folders. Scene
Save deliberately disables short-alias fallback and accepts only visible names
that parse as the exact Scene slot, preventing the root Scene wipe class of
bug. The resolver continues scanning to reject duplicate directories, same-slot
files, malformed product objects, and scan failures before deleting. Native
deletion receives the complete captured `afatfsObjectInfo_t`, avoiding a second
ambiguous LFN lookup. Root Kit and root Scene Save still use direct delete/
recreate of the one target slot and do not claim power-loss atomicity. **Bank
Save is the exception (Session 057): it deletes and rewrites only each
selected child in place, leaving non-selected resident children untouched**
(see the Bank section above) — it still does not claim power-loss atomicity
for the child it is actively replacing.

**Empty-Scene/Bank overwrite guard (Session 057).** An empty (never
successfully loaded) Scene can never overwrite an occupied Library slot,
enforced at this save layer, not only by the SEQ LED selection UI.
`filesystem_requestSaveBank()` filters the save mask against
`bank_scenePresentMask()` (itself zeroed entirely when
`bank_hasResidentBank()` is false, so the boot-seeded Scene-0 present bit is
never trusted) before the state machine starts and before active-scene
relocation; empty Scenes are silently excluded rather than causing a refusal.
Root Scene Save's `case 0` additionally refuses (`FS_STATUS_ERROR`) outright
if the source Scene itself is not present. Both gates depend on Bank Save
never shrinking the resident present mask: Session 057 made Save OR in the
saved children, and since S082 Save does not touch the resident present mask
at all (phase 45), so a partial Save cannot make unselected resident Scenes
appear absent. The overwrite guards still need
a dedicated hardware acceptance matrix; that forward work is tracked under
LS-SAVE-01 in `AUTOSAVE_TEST_CASES_LOAD_SAVE_REVISIONS.md`.

All four Save paths (Kit, Scene, Bank, root Instrument) stage their HCNAMES
row's `source` alongside its name, mirroring the equivalent Load path exactly
(each stages `op_slot`/direct-source for its own row and
`FS_RESIDENT_SOURCE_INHERIT` for the rows it owns beneath it). This closed a
Session 053-054 defect where a saved row kept reporting its previously
*loaded* slot as source; root Instrument Save additionally required a new
hand-off into `FS_INTERNAL_OP_UPDATE_HCNAMES_INSTRUMENT`; it previously never
reached any HCNAMES publish path at all (see
`knowledge_files/log_archive/054_SESSION_HANDOFF_LOG.md`).

### asyncfatfs Boundary

The low-level asyncfatfs API, LFN/SFN alias rules, object iteration behavior,
filename sanitization, and caller checklist live in
`ASYNCFATFS_REFERENCE.md`. This product-level spec assumes callers go through
`filesystem.c` or those documented asyncfatfs primitives instead of rebuilding
FAT/VFAT traversal locally.

Current production replacement captures the complete object from an LFN-aware
immediate-parent scan and requests native `afatfs_deleteTree()` for one exact
same-slot directory. The native operation validates physical VFAT identity,
handles cross-sector LFN runs, frees child chains before name retirement,
returns through one structured result callback, and is bounded against cycles.
Deletion is non-transactional: partial media mutation is possible after an
I/O/layout failure, and no caller may mkdir, publish HCNAMES, or rebuild an
index after a non-OK result. No current path claims power-loss-safe commit
semantics.

## Stopped-playback fast drain and SD response timeouts (Session 058)

For eligible top-level Load/Save commands while sequencer playback is stopped,
Menu suspends codec hardware (stopping DMA/I2S/DSP) and the filesystem facade
performs four consecutive `afatfs_poll()` calls per busy `filesystem_tick()`
pass instead of one. The filesystem selector is `filesystem_setFastDrain()`
/`filesystem_fastDrainActive()` (private `FS_FAST_DRAIN_POLL_PASSES = 4`,
one-byte `fs_fast_drain_active`); codec observation is
`audioCodec_isSuspended()`. Eligibility is the Menu predicate
`menu_loadSaveCommandInNoPlaybackScope()`: stopped top-level Save
Kit/KitMrp/Scene/Bank and Load Scene/Bank. Load Kit/KitMrp, Settings/test,
Samples (own independent suspend), and nested Instrument Load/Save are
excluded. The renderer returns early while the codec is suspended. Detail and
ownership rules are in `MODULE_INTERCHANGE_SPEC.md` and
`058_SESSION_HANDOFF_LOG.md` §8.

The SD transport shim's read-token and write-program-busy abandonment is
real-time, not caller-poll-count, based (Session 058): `sdcard_lxr02.c` keeps a
two-byte `wait_started_tick` (repurposed from the old `retry_count`) and
compares against TIM6 `time_sysTick` with `SDCARD_TOKEN_TIMEOUT_MS = 1000` and
`SDCARD_BUSY_TIMEOUT_MS = 5000`. This is required precisely because the
stopped-playback fast drain changes foreground poll density; a poll-count
ceiling would time out a healthy busy card and make AsyncFATFS re-dirty/retry
the same sector forever. The low-level rule is authoritative in
`ASYNCFATFS_REFERENCE.md`.

## Import tools (host only; LXR1 and LXR-02 content)

Two Python tool sets convert legacy card content into the formats of this
document. They run on a computer, never on the device; nothing in the
firmware reads legacy formats ("no backward compatibility" applies to the
firmware only). Both are documented fully (usage, options, file formats,
mapping tables, troubleshooting, maintenance) in their own manuals:

| Tool set | Converts | Manual |
|---|---|---|
| `tools/lxr1_converters/` (2026-10-22) | Sonic Potions LXR: `pNNN.snd` → `Kit/NNN <name>/`; `pNNN.pat` (8 patterns) → `Pattern/NNN <name> <n>.pat` (PAT4); `pNNN.all`/`.prf` → `Bank/NNN <name>/` (Scenes 00..07, the same Kit in every Scene, all voice edit masks tied). | `LXR1_CONVERTERS.md` |
| `tools/lxr2_converters/` (2026-10-23) | Erica Synths LXR-02: `NN-NAME.snd` → Kit; `NN-NAME.pat` → PAT4; `projNN/` → Banks of 16 patterns (A..D); `NN-NAME.sng` → a Bank whose Scenes play the song through `xNN` chains. | `LXR2_CONVERTERS.md` |

**How they fit this filesystem.**
- Output defaults to `SD_CARD/<Library>`; library slots are allocated free
  (`--start-slot`) or kept (`--keep-numbers`, never overwriting unless
  `--overwrite`); `--dry-run` writes nothing.
- The Helicase writers (Kit/Instrument, PAT4 builder and verifier,
  `sceneset.scg`, `bankset.bcg`, slot allocator) live in
  `tools/lxr1_converters/lxr1_common.py`; the LXR-02 tools import them, so
  a change there affects both sets.
- Instrument keys, morphable rows, target validity and automation IDs are
  parsed from the firmware's `Core/DSP/Instruments/*/*Parameters.c` at run
  time; start-up fails, naming the keys, if the converter key map and the
  firmware disagree (`Firmware._check_key_coverage()`). **Adding,
  renaming or removing an Instrument key therefore needs the converters
  checked** (Drum 39, Snare 38, Cymbal 39, HiHat 39 rows at S084).
- Every PAT4 is re-decoded and verified (CRC32C, back-references, bitmap,
  specials, automation) before it is written. A PAT4 or `sceneset.scg`
  format change must be mirrored in `lxr1_common.py`.
- Scene settings that legacy files carry (voice audio out, track MIDI
  channel and note) go into `sceneset.scg`; BPM and other true globals are
  not converted. LXR-02 tracks left at the default MIDI note (48 on all
  seven) are written as `nte on`.
- Rolls: evenly spaced whole-step sub-step rolls (LXR1) and LXR-02 flams
  become step rolls at fill 100; adjacent roll steps carry evenly since the
  S084 roll engine (`PATTERN_DYNAMIC_STACK.md` §6).

Both sets are host-tested only (synthetic files built from the original
firmware sources; the factory LXR1 kits). Hardware checks and the full
design and test record: `084_SESSION_HANDOFF_LOG.md` §12–§13.

## Verification Anchors

Use these as smoke tests when changing filesystem, descriptor storage, or
instrument runtime propagation:

- Build with `make` and package with `make img` when an image is needed.
- Boot with `SD_CARD/Kit/001 Slak`.
- Confirm the Kit scan shows the folder-derived kit name.
- Confirm `kitset.kcg` slot type/file/audio routing is honored.
- Confirm canonical HiHat keys `amp_envelope_decay` and
  `amp_envelope_decay_choke` parse; legacy `_closed/_open` aliases remain
  compatible input only.
- Confirm VOICE pages populate from active instrument descriptors.
- Confirm Slak file values are visible on VOICE pages.
- Confirm loaded voices produce audio.
- Confirm editing `instrument_vol`, filter frequency, envelope decay, and
  waveform changes sound immediately.
- Confirm Morph reaches both endpoints for a simple audible descriptor.
- Confirm LFO and velocity targets show one `off`, skip non-modulatable
  descriptors, and apply to direct descriptor, voice-local decimation, and
  Scene targets.
- Confirm Instrument Load starts at `kit <stem>`, does not load while changing
  type, loads immediately only from lower-row pool movement, and respects the
  two-Advanced limit.
- Confirm a healthy typed `.hcindex` opens directly without a preliminary
  physical Instrument-directory scan. Confirm missing, empty, blank-row,
  overlength, non-printable, reserved-temporary, duplicate, and unsorted
  indexes rebuild only the selected type and then publish a scrollable cache.
  Confirm fatal/read/scan/close/write faults report ERROR, do not start a
  metadata writer, clear partial cache state, and cannot dispatch a deferred
  Instrument load.
- Confirm Instrument entry captures Preset's RAM snapshot and writes no
  `.hctmp.<ext>`, decrementing `000 -> kit` restores the original
  parameters/name, repeated negative detents remain clamped, and a rapid
  backspin still permits a later positive move into the pool.
- Confirm InstrumentMrp entry shows the current HCNAMES instrument name beside
  `kit`, captures the RAM snapshot, and `000 -> kit` restores only the entry
  Morphable Morph endpoint cells. Type, Normal image, HCNAMES name/source, and
  AutoSave's scope remain unchanged.
- Confirm an accepted Instrument transaction keeps immutable Scene/voice/type
  coordinates while number-only cursor movement coalesces the newest desired
  pool row; Scene, VOICE, type, and mode boundaries must invalidate the
  temporary session rather than retarget accepted work.
- Confirm Kit Save creates/opens the target Kit folder, writes `kitset.kcg`,
  writes six instrument files with one header, one `[params]`, and one `[morph]`
  section each, and can be loaded again.
- Confirm saved LFO self-targets emit `self` only on LFO voice selector keys
  whose numeric value equals the source slot.
- Confirm Kit slots `000`, above 255, and `999` display and save/load without
  wrapping or off-by-one mapping.
- Confirm boot creates or refreshes `/Kit/.hcindex`, `/Scene/.hcindex`,
  `/Bank/.hcindex`, and each registry-owned Instrument `.hcindex` after the
  appropriate repair pass. Confirm normal boot does not overwrite existing
  HCNAMES rows from a partial resident snapshot.
- Confirm entering each top-level Kit, Scene, and Bank Load/Save type reloads
  only its selected index into the one shared 9,000-byte name cache. Confirm
  combined Kit/Instrument entry uses the dedicated HCNAMES mirror, payload
  parsing uses the independent 2,048-byte stage, and dirty family exit performs
  one preserve/overlay/rewrite.
- Confirm entering Load:Bank without turning the initially highlighted number
  chains index completion into its selected-Bank child preview and never
  submits a zero-mask request; scrolling Bank slots never blocks (number,
  then name, then LEDs; the next detent cancels the running preview).
- Confirm explicit root Scene/Bank Load ordering is payload -> HCNAMES ->
  completed Preset result -> shared Scene DSP clear/image/all-source rebind ->
  read-only root-index reload -> terminal facade acknowledgement -> command
  reset. No root scan or index write may occur in a pure Load. The final
  acknowledgement is mandatory for the idle-only trace and AutoSave schedulers;
  it must occur after the callback captures its success/error result and before
  Menu command teardown.
- Confirm a root Scene Load followed by physical Load/Save exit rewrites the
  destination Kit row and all six Instrument rows with the embedded identity,
  preserves unrelated rows, and still flushes exactly once for deferred exits
  and Load/Save toggles. Confirm Scene -> KitMrp -> Kit flushes before the later
  Kit payload can replace the identity block, while failed Scene Loads flush
  nothing.
- Confirm an accepted OK/OW command displays `...` with no cursor through its
  complete terminal work and always returns to the bracketed type row.
- Confirm a Kit, Scene, or Bank Save makes a new or renamed directory visible
  immediately after its directory rescan and `.hcindex` rewrite, without a
  restart; the current Save slot display must also refresh.
- Confirm root Bank boot reloads `/Bank/.hcindex` after Instrument index
  generation and checks BankData's restore slot before fallback.
- Confirm the S082 Bank outcome table for the four modes × {all, partial,
  none selected} × {empty, Kit-only, full} children: Replace empties every
  Scene it does not load (`x` rows), Merge leaves them (kept Scenes get
  `b<old Bank>`), the active and viewed Scene never change, the emptied active
  Scene stays present, and reboot (HCNAMES-authoritative and AutoSave paths)
  reproduces the result. `tools/verify_bank_autosave.py` must pass.
- Confirm a running Bank Load that replaces a played Scene switches to Scene
  17 with no audible change (Effect included), loads progressively (PERF fill,
  loaded Scenes selectable), and finishes without an underrun or a second
  activation.
- Confirm the cold-boot selected Scene and a manual Scene return construct the
  same six runtime types/images and install both LFO target pairs plus velocity
  only after all incoming tagged members are valid.
- Confirm LFO negative polarity on envelope decay follows the visible parameter
  direction and amount scale through the descriptor writer.
- (Closed) Step automation is descriptor-aware (canonical 9-bit targets);
  the old AutomationNode no longer exists.

## AutoSave boundary

Status: the hidden A/B scalar reader/writer and the implemented retained-owner
mutation boundaries are complete through Session 069. Session 056 added a
page-exit expedite that resets the writer deadline to 250 ms after the user
leaves the Load/Save page, eliminating wasted debounce time. Session 060 added
a continuation-cycle winner cache (Phase A, roughly 3.1s -> 2.2s steady-state
drain), the `.hcnames` atomic safe-write and per-row "refreshed" witness with
AutoSave-driven post-drain convergence (Phase B/B2), and 2-byte HCNAMES source
fields for every Scene, Kit, and Instrument autosave sub-object absorbed into
existing reserved space with zero record growth (Phase C). Its complete format,
ownership, scheduling, power-loss behavior, bounded CRC contract, duplicate
rules, and extension process live only in `AUTOSAVE.md`. Session 061 added
stage-10b winner validation, matching-winner restore, the all-refreshed
HCNAMES-authoritative special path, per-row Case 1/2/3 behavior, deferred dirty
replay/notices, and best-effort Pattern loading from explicit Scene files.
Session 069 added the shared elapsed-time background CPU budget
(`budget_state` in `filesystem.c`; 8 bytes always-on, 28 bytes DEV accounting;
2.5 % during playback, 5 % stopped; signed credit with overshoot tracking),
the non-semantic Pattern maintenance scheduler rung (lowest priority, eligible
only when scalar and semantic Pattern masks are both clean), Pattern quiet
window (250 ms) and max latency (5000 ms) scheduling, the Load/Save repair
gate (`patSvc_tick()` repair suppressed on Load/Save pages), DEV-only `H`
budget trace reports every ~5 seconds, and an O(1) `autosave_maskHasDirty()`
via a maintained `uint16_t` dirty count with DEV `Z` audit.

The obsolete per-Instrument/Scene scalar dot-backer proposal formerly in this section
was never implemented and is removed to prevent two competing AutoSave
specifications. Current firmware writes the root `/.hcprms1`/`/.hcprms2`
scalar pair plus 16 Pattern A/B pairs; it does not create `.sceneset.scg`, `.kitset.kcg`,
`.pattern.pat`, named `.fx` children, `.bankset.bcg`, or `.settings.cfg` backers.
Explicit Bank/Scene/Kit/Instrument Load and Save continue to use the ordinary
product objects specified above.

Effect persistence and crash-recoverable promotion into explicit Bank files
remain future work. Less-common Load/Save/copy interactions and UI/cache
timing are regression/refactor targets in
`AUTOSAVE_TEST_CASES_LOAD_SAVE_REVISIONS.md`; they must be changed through the
single owner boundaries in `AUTOSAVE.md`, not by reviving the removed
dot-backer design.

## Example Target Layout

```text
settings.cfg
midilrn.cfg
Bank/
  000 Factory/
    bankset.bcg
    00 Breakbeat/
      sceneset.scg
      Kit 909ish/
        kitset.kcg
        909kik.drm
        dark.drm
        click.drm
        snap.snr
        metal.cym
        tight.hat
      pattern.pat
      <effect name>.fx
Scene/
  000 Loose Jam/
    sceneset.scg
    Kit Loose/
      kitset.kcg
      ...
    pattern.pat
    <effect name>.fx
Kit/
  000 909ish/
    kitset.kcg
    909kik.drm
    dark.drm
    click.drm
    snap.snr
    metal.cym
    tight.hat
Pattern/
  four_on_floor.pat
Sample/
  glass_hit.wav
Wavetable/
  000 Vowels/
    a.wav
    e.wav
    i.wav
Effect/
  short_room.fx
Instrument/
  909kik.drm
  snap.snr
```

---

## Binding Mandates — Load/Save Slot Scrolling

> **Any session that touches Load/Save UI or per-slot preview must read and
> follow these rules.** (User, repeated 2026-10-19)

- **Scrolling a slot number (encoder or endless pot) must never block or lag.**
  Every slot change runs, in this order and each asynchronously:
  1. **number** updates immediately;
  2. **name** loads (it may be blank briefly);
  3. **LED array** loads after the name.
- **The next turn disposes whatever is still running, in the same order.**
  It increments the number, blanks the name, cancels the LED load, and
  restarts the name load. Name and LEDs may be blank for a moment until the
  item settles. No stage may hold the input gate (`menu_storageBusy`) while
  the user scrolls.
- **Type steps never wait for a list (S090 P1, user U17).** While the only
  storage work is a Menu `.hcindex` read (`filesystem_browseReadRunning()`),
  a plain turn of the Load/Save type row (top level or nested Instrument Load)
  is admitted at once. The type label follows every step and names stay blank
  while their read runs (blank means busy, U18). A step to another type asks
  the running read to stop at its next callback-free phase
  (`filesystem_cancelBrowseRead()`); it finishes ERROR with the browser cache
  and its tag cleared, its completion retires it quietly, and one deferred
  retry reads the type the user settles on. Index rebuilds, `.hcnames`
  reads/flushes, payload loads, previews and applies keep the full input lock.
  Pots keep their existing lock.
- **Bank is the case that keeps breaking**, because its LED array is a card
  scan (the child preview: up to 16 child folders plus PAT4 reads). Since
  2026-10-19:
  - the Bank name comes from the resident Bank index;
  - the preview never takes `menu_storageBusy`;
  - each new selection cancels it (`filesystem_cancelScanBankScenes()`,
    called from `menu_requestCurrentLoadSaveSelection()`,
    `menu_requestBankChildPreview()` and the Load/Save exit);
  - the cancelled scan unwinds at a callback-free phase and finishes ERROR;
  - the latest slot is served by the deferred retry.
- **Bank OK stays gated** by a valid preview of the shown slot (Load). On
  Save, OK cancels a running preview and needs a second press.
- **Why:** the user has had to restate this rule several times; Scene and
  Kit scrolling already behave this way.
- **Load/Save entry drops a running AutoSave drain (S090 P2, user R2).** The
  scalar and Pattern drains abort at their next callback-free phase when
  `LOAD_PAGE`/`SAVE_PAGE` opens, so name and list reads get the facade at
  once. The restart after exit is the existing 250 ms continuation, from
  phase 0 and only if work is still owed. Do not make the drop wait for a
  drain to finish, and do not cut the HCNAMES live remove/rename window
  (`AUTOSAVE.md` has the exact scalar cut set).
- **A Load/Save step never freezes the page (S090 P5, user 2026-11-01).**
  Every covered facade operation is ended by the runtime watchdog after
  `FS_LOADSAVE_WATCHDOG_MS` without progress. Row, line and entry loops on
  the Load/Save chain batch cached work per tick; do not reintroduce
  one-row-per-tick loops there, and do not add per-pass SD polls while
  playing (the CPU widget reads 99-100 %: there is no free render time).
- **How to apply:** any new per-slot work (preview, probe, name read) must
  follow it; check the encoder gate (`menu_parseEncoder()`) and the pot gate
  (`menu_handleLoadSaveKnobDelta()`) for the page.
