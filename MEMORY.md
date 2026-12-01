# Helicase LXR — Project Context

This file is the working memory for Codex/Claude Code/LLM Agent sessions on this project.
Read it fully at the start of every session before touching any code.
Do not append session history or resolved-issue narrative to this file; those belong in `knowledge_files/log_archive/`.
Do not use `.claude` auto-memory. Project context lives in the root `MEMORY.md`. 
The agent working notes are `knowledge_files/volatile/memory/VOLATILE_MEMORY.md`.
Never create a file named `MEMORY.md` in any subdirectory.

## Document edits (user, S093, binding)

- **A turn that touches `MEMORY.md` and/or `knowledge_files/` must not
  touch any file outside those two.** A turn that touches a file outside
  `MEMORY.md` and `knowledge_files/` must not touch either of them.
- Plans and schedules must not contain a step that edits `MEMORY.md` or
  `knowledge_files/`. They may list the statements a change makes out of date,
  for the user to act on.

---

## Quick Start

```
# Repository root is the working tree root

# Build
make all && make img   →   build/LXRV2_lxr02.img   (use `make all`: bare `make`
# can stop at build/main.o in an incremental tree; see SCOPING S072 carried debt)

# Flash: copy LXRV2_lxr02.img to SD card root, hold main encoder, power on
```

**Commits belong to the user.** Do not suggest or prompt when to commit.

Session logs: `knowledge_files/log_archive/` (index `000_SESSION_INDEX.md`).
Host tests: `tools/dsp_test/modules/` (one file per module, `make -C tools/dsp_test all`);
effects retry kit (transient, filter drive, D+S): `tools/dsp_test/spike/README.md`.
No frozen snapshots are kept; copy the files to `build/` before an edit that needs a before/after.

## RAM and CPU Budget

Any new or enlarged RAM allocation needs user sign-off: identify the byte
count, memory region, and owner. Free DTCM is earmarked for future delay-line
buffers; free SRAM1 for future Pattern data — check before proposing reuse.

Logging/trace allocations require `DEV_MODE_LOGGING` enabled; a logging-off
build must not allocate those rings, cursors, or timing records.

## Binding Mandates

Before touching a module, read the mandates in its reference document.

| Policy | Document |
|--------|----------|
| DSP CPU: constant, predictable cost | `CPU_USE_DSP_AUDIT.md` §Binding Mandates |
| Oscillator work under the CPU rule | `INSTRUMENTS_DSP_REFERENCE.md` §12 |
| Load/Save slot scrolling | `FILESYSTEM_SPEC.md` §Binding Mandates |

---

## Binding Rules

Rules below are binding project constraints from confirmed sessions. Full detail
is in the referenced session logs and specification documents.

### Sequencer / Timing

- **Step reset (S081 §5.8):** once per step at first trigger; retriggers 2+
  never reset; live presses always reset. Reset in `voiceControl_pendingReset`.
  Render order: `voiceControl_processPending` (triggers + automation drain) →
  `seq_rampService` must not change. `PATTERN_DYNAMIC_STACK.md` §6.1.
- **Automation ramps (S081 P2):** held-bit writes, priority applies; end at
  next played step and every position break; never cross a loop wrap.
- **Scene switch = per-track identity (S098 P1):** a whole-Scene change
  compares per track: identical tracks/slots only change the Scene index;
  changed ones get the per-track reset, realign and voice apply. The Effect
  is rebound when identical (FX clock kept), activated when changed.
- **FX sequence = master clock (user, S081; S098 P1):** a Scene change with
  an identical Effect keeps the FX clock (rebind, no realign); a changed
  Effect realigns via `seq_fxRealignToMasterClock()`. Never
  `seq_fxPublishReset()`.
- **Per-track timing (S078):** read only `seq_effectiveTrack*[]`; never write
  the Pattern region from Morph/automation. DDA seed `interval − 256`;
  shuffle stored `delay − 1`. `PATTERN_DYNAMIC_STACK.md` §6.4.
- **Roll engine (S084):** window-based length, not hit count. Carry fires no
  hit; carry = same rate+rhythm, refused when previous step fill < 100%.
  PERF/MIDI overlay rolls fire in TIM3 first, before running gate. Types
  0..14 = singles, flams, then STEP rates (type − 5).
- **Automation priority (S075/S081 R12/S083 Q1):** step auto → menu edit;
  a MIDI write is a menu edit. R12 suppresses until next
  trigger/transport/Scene change. Effects: R13. Morphable writes via
  `presetMorph_writeRuntimeBase()`.
- **External clock interpolation (S084 A1):** first tick on edge, rest via
  tempo timer from `seq_extTicksOwed`; never back-to-back.
- **Pattern generators (S106):** type-agnostic engine
  (`GeneratorEngine.c/.h`); a type is data (registry row + field table +
  one `build()`) in its own file; no engine branches per type. Five
  automatable lanes per track (layout B targets). Registry order = storage
  schema: append only. Store 3,696 B (row S). Build budget 300 µs. The
  routed read (`seq_stepRead()`) routes trigger and specials together (V1).
  `gen_service()` rebuilds one track per 500 Hz pass. Full spec:
  `pattern_generators/PATTERN_GENERATORS.md`.

### Live Record

Full specification: `PERFORMANCE_RECORD_SPEC.md` §3 (modes, placement,
ownership, first-change switch, roll recording, Global Morph rule, echo marks).
Internal engine maths: `PATTERN_DYNAMIC_STACK.md` §6.7.

### Looper

Full specification: `PERFORMANCE_RECORD_SPEC.md` §1.2 (priority, overlay
interaction) and §11 (invariants). Internal engine maths:
`PATTERN_DYNAMIC_STACK.md` §6.5.

### Effects

- **CrumpBit sub-types (S091):**
  `EFFECTS_MODULES_DSP_REFERENCE.md` §6 (DSP and sub-type detail) and §6.2
  (binding rules: sub-type dispatch, lane maps, labels hook, dly delay time
  table, grn model, fin row, 170-cap, runtime 100 B, 24 rows, CB1–CB23).
- **Space effects (S095 P1/P4, S100 P2):** Delay, Reverb, Echo in the
  Space group. IDs: OFF 0, CrumpBit 1, Delay 2, Reverb 3, Echo 4
  (`EFFECT_TYPE_COUNT` 5). StereoFilter removed in P4. Arena prefix 512 B
  (`SK_PREFIX_BYTES`): 64 B `sk_ctl_t` + 424 B type state header (was 392).
  `SpaceRuntime` 96 B (was 88). Feed-through on type change; drain into OFF
  at −80 dBFS or 6 s. Slot lock during feed, charged to Advanced budget.
  Shared parameter table in `SpaceParameters.c`.
  **S100 P2 (Delay/Echo rewrite):** loop band-pass (TPT SVF, `ton` bipolar
  PM63/`wid`); side allpass for `xfb` (replaces rotation); `str` bipolar
  PM63 (replaces `hed`); `hld` with 50 ms crossfade and `fbk`-driven gain;
  `deg` without hiss (bit reduction 16→8 above row 63); `wow` as pitch;
  `spr` darkening on the Delay only. Delay 12 rows, Echo 15 rows.
  51 host laws, 12 break builds. Flash 732,536 B.
  Failed approaches: D2 (`makeup = 1/drive`, withdrew — stopped high
  feedback building); rotation `xfb` (polarity flip, mono fold loss);
  Hermite heads (+35–39 instr/frame, over cap); 30 s `hld` decay (replaced
  by growth law).
  Full reference: `SPACE_GROUP_EFFECTS_MODELLING_REFERENCE.md` and
  `SPACE_GROUP_EFFECTS_MODULE_REFERENCE.md`.
- **R13, Effect page, invariants:** `EFFECTS_BUS_REFERENCE.md` §6 (R13
  resolution), §8 (Effect page), §9 (invariants).

### Menu / UI

Full specification: `MENU_UI_SPEC.md` (page system, dtype, LCD, buttons,
LEDs, endless pots, Morph views, automation underline search, Active Scene
rule, Advanced instrument pages §2.1.4, step editing §2.1.5). Effect page
and R13: `EFFECTS_BUS_REFERENCE.md` §6, §8. PERF surface and latched menus:
`PERFORMANCE_RECORD_SPEC.md` §1, §5.

- **Advanced effect page (S099 P2):** `fx` / `dpt` / `rte` / `mix` on
  page 4 (5th SELECT click). Keys `fx_type`, `fx_depth`, `fx_rate`,
  `fx_mix`. `DTYPE_0B127_FX_DEPTH` tagged dtype: 0–2 = Juno I/II/1+2
  modes, 3–127 = variable→doubler. Old `chorus_*` keys no longer load.
- **Step edit (S099 P2):** screen order vel/nte/tim/fil then cdn/rol/rtm.
  `rfl` renamed `fil`. VOICE SHIFT+step opens step edit with cursor
  save/restore (`bh_voiceStepEdit`); held steps flash.
- **Chromatic keyboard overlay (S102):** SHIFT+BAR `<`/`>` from any mode.
  SEQ1..16 = chromatic keyboard on the selected track. Single types use
  `midiNoteMode_noteOn/Off()` (Colloid holds, paraphonic intervals);
  flam/roll use the overlay engine. BAR transposes ±3 octaves. Owned-LED
  composite (`led_ownedShow/Release`). Note-watch pulse at trigger enqueue
  (`voiceControl_watchTrack/watchNote`). `MENU_UI_SPEC.md` §5.5.

### Scene / Bank

- **Edit-mask intent (S075):** Scenes in mask match; child edits fan out;
  Pattern data never does. Scene morph fans out like kit/fx (S077 P4).
- **One PC reset (S080):** `pcr` = `PAR_BAR_RESET_MODE`; direct/chain-fired
  restart; queued use qac reset bit. No second reset param.
- **Automated Scenes (S083 Q2):** only via voice edit mask from active
  Scene/track. Unavailable target skipped.
- **Per-track Scene playback (S077):** `seq_perTrackPattern[7]`, atomic SRAM1.
  Live record via Stack target override; mixer via
  `preset_getSlotPlayedScene()`. LFO/velocity resolve through active Scene.
- **Background .hcnames (S077):** must not raise `menu_storageBusy`; use
  `menu_residentNameDeferredFlushComplete()`.
- **pat_background_region (S077; S098 P2):** 10,528 B, three non-concurrent
  uses (AutoSave snapshot, overlap paste, Scene 17 Pattern). Scene 17 now
  also serves Scene and Pattern Loads (not just Bank Loads).
  `filesystem_patternSnapshotInUse()` gates.
- **Scene 17 LED (S098 T3):** `LED_MODE4` fast-blinks whenever Scene 17
  exists, in every mode (same slot as the unlocked Bank Load blink).
- **Parameter mirrors (S080):** `PAR_CHAIN_*` / `PAR_TRACK_LOOPABLE` after
  Globals; commit in `menu_cellCommitValue()`, not `menu_parseGlobalParam()`.

### Storage / Filesystem

- **Copy/clear:** exclusive holder for raw block API; top 132 B = swap block;
  publish before free; `copyClear_backgroundSuspended()` blocks
  AutoSave/trace/settings/repair. Dedicated `filesystem_copy_clear_scratch_t`
  (+1,932 B SRAM1, S094 P3) replaces the former 9 KB name-cache loan; the
  D53 wait is removed. Name cache still lent for 161 B HCNAMES remap.
- **No backward compatibility, ever (user, standing):** no migration, aliasing,
  or converters.
- **Wording (user, S081):** stored data are *files*, not "cards."
- **Names in RAM (S090 P1):** reuse is allowed only through
  `hcnames_mirror_valid == FS_HCNAMES_MIRROR_VALID` for resident names, or the
  `fs_list_cache_name` domain/tag plus an idle facade after a DONE index load.
  Never infer validity from a cursor or from a request having started. Do not
  change AutoSave, Pattern, Bank, copy/clear or boot uses of either cache
  unless the speed-up directly needs it (user U12). A card edited on a computer
  is seen after a power cycle; nothing remounts at runtime.
- **Instrument `kit` snapshot (S090 P1):** `pm_instrument_snapshot` (129 B,
  Preset) owns the reversible `kit` row; `.hctmp.<ext>` is no longer written.
  The restore rebuilds a stack slot through `instrumentManager_resetSlot()` plus
  only the former file's cells and commits with AutoSave mark 0. Legacy
  `.hctmp` files stay filtered and are safe to delete.
- **Load/Save type steps (S090 P1):** a type turn is admitted over a running
  Menu `.hcindex` read, cancels it (`filesystem_cancelBrowseRead()`), and only
  the settled type is read. Names stay blank while busy. Writes, `.hcnames`
  reads/flushes, payload loads, previews, applies and pots keep the full lock.
- **Load/Save drops AutoSave (S090 P2):** entering `LOAD_PAGE`/`SAVE_PAGE`
  aborts a running scalar or Pattern drain at the next callback-free phase via
  the existing error close-down. Scalar cut set = Bank-load allow-list plus
  HCNAMES 70, 77, and 72 while rows remain; 73–76 are never cut (74 would
  leave a promotable `.hcnamtmp`). The 250 ms continuation restarts from
  phase 0 after exit, only if work is still owed. Never wait for the drain.
- **Start-up AutoSave settle (S090 P2):** boot stage 13
  (`filesystem_settleAutosaveBlocking()`) runs the recovery drain, runtime
  setup, both Pattern drains, the repair epoch and a pending `settings.cfg`
  synchronously before `audioCodec_init()`, with the budget lifted and
  debounces bypassed. It ends with an idle facade after each operation's final
  sync (R4/R5). Nothing AutoSave-related runs after boot without a user
  change; a failed settle sets `autosave_boot_hold` (1 B, SRAM1, `Autosave.c`),
  cleared only by an accepted scalar/Pattern mark or a tracking lifecycle
  change. `bank_revalidateVoiceEditMasks()` runs before the stage (D3).
- **Boot-time directory tail trim (S090 P3):**
  `filesystem_trimDirectoryTailsBlocking()` repairs FAT directories whose
  trailing deleted entries lost the end-of-directory marker. It scans root,
  `/Scene`, `/Kit`, `/Bank`, `/Pattern`, `/Instrument` and every Instrument
  subdirectory. One-time repair; subsequent boots skip clean directories.
  Without this, every FAT lookup that misses early reads the entire
  directory at 16 bytes per main-loop pass.
- **Stall detection (S090 P3/P5):** HCNAMES and Flush Finish have a 50,000-poll
  stall bound (DEV). The runtime Load/Save watchdog (12 s, every build) covers
  all chained operations and shows `W<op><phase>` on trip. Stall snapshots
  include the open AsyncFATFS handle count and the SD refused-command counter.
- **Load/Save never freezes (S090 P5, user):** covered facade operations end
  after `FS_LOADSAVE_WATCHDOG_MS` without progress (every build). Load/Save
  row/line/entry loops batch cached work per tick
  (`filesystem_batchHasTime()`); never go back to one row per tick. While
  playing there is no free render time (CPU widget was 99–100 % before
  S101; now 96–97 % after B1 SD poll burst gating and Package P): do not
  add SD polls per pass.
- **AutoSave (S074):** validators probe exact length; AsyncFATFS stores
  cluster-rounded size while open; self-recovering failures → trace only.
- **AutoSave trace rule §0 (S099 P3, binding, permanent):** diagnostics
  must NEVER take priority over core system functions (AutoSave,
  settings/MIDI Learn/HCNAMES, Load/Save, audio, sequencer, UI). Six
  sub-rules: last in queue; never block/delay/reorder core work; logging
  build = release for core functions; review every new diagnostic; core
  persistence designed against 5 s deadline; diagnostic must not start while
  core work is pending. `DEV_MODES.md` has the full text.
- **Bus compressor (S074; S095 P4 retune):** St1 (panel) = `output2` = DAC1;
  St2 (panel) = `output` = DAC2. Settings page last
  (`MENU_GLOBAL_SCENE_SUBPAGE` 3, `+`); `PAR_BUS_COMP_*` never commit
  through `menu_parseGlobalParam()`. S095 P4: threshold `−8 − 32a` dBFS
  (was `−3 − 27a`), makeup ref −20 dBFS (was −12), filter drive floor
  `1.0 + 5.4x²` (was `0.4 + 6x²`), half makeup on voice distortion
  (`distortion_makeup[128]`, 512 B flash), live GR readout (+8 B SRAM1).
  `MIXER_SYSTEM_DSP_REFERENCE.md` §4.
- **Blank names:** `none.drm`/`none.fx`; empty stem → `inst`.
- **One pan rule (S075):** 0..127, display − 63 (`DTYPE_PM63`), stored 63 =
  centre. Stereo/mono laws may differ; display and default must match.

### DSP

- **S073 invariants:** new rows need `IM_SPECIAL_*` tag; int16 voice filter
  and float Effect filter are twins; fused chains keep every
  truncation/saturation; DMA Normal non-cacheable + `DSB` after pack; ITCM
  growth = RAM under approval policy.
- **Measuring flash:** `link_budget.py` warns < 16 KiB. Use `make all` first.
- **CPU ceiling (S089 P2, binding):** no per-sample DSP cost may increase.
  Worst-case Scene reached 100 % on the `cpu` widget. Any new DSP feature
  must be paid for by an equal or larger measured saving, gated with
  `elf_loopdump.py`, `elf_hotloops.py`, and the inlined-set diff. The unused
  margin under WFd budgets is not headroom. `CPU_USE_DSP_AUDIT.md` item 64.
- **Cycle-based budget (S094 P2 §21, revised S101):** 144k cap
  (91.9 %) enforced from S101 P2. S094 §21 predicted 152,004 of
  156,705 cycles per block but device measurements showed the formula
  does not close: §21 omits LTO-sensitive shared work. S101 reconciled by
  device measurement: every Scene ≤ 144k on device after Package P
  reductions. Measured with the DWT_CYCCNT cycle probe
  (DEV_MODE_LOGGING only, trace stage `p`, 94 B).
- **QADD (S094 P2 §22):** `bufferTool_satAdd32()` replaced with
  `__QADD()` intrinsic in the mixer dry-add and send paths. Bit-exact.
  Stereo dry add: 41-42→26 instructions/sample; with send: 56-57→33-34.
- **Cost comparisons include per-block work (S093, binding):** a voice's
  cost per sample = audio loops + (control-rate work + render entry/exit) /
  32, measured the same way on both sides (static longest path with
  `elf_blockpath.py`/`elf_looppath.py`, loops × iterations, `bl` callees
  added). Count VDIV separately on both sides (≈ 14 cycles each; an
  instruction total alone misprices forms with different division counts).
  Never compare audio loops alone. Frozen S093 P3 (linked, after the Re3/Sw3
  removal): Drum dearest ≈ 222.5 loops + 922 per block / 32 + SRR 10 ≈ 261
  per sample, 3 VDIV (`093_SESSION_HANDOFF_LOG.md` §4, `CPU_USE_DSP_AUDIT.md`
  item 71); the per-block count tool is `tools/alkaline/control_cost.py`.
  `ALKALINE_MODULE_REFERENCE.md` §5.
- **Alkaline (S093 P4/P6/S094/S099, binding):** the voice is
  `AlkalineVoice` (640 B after S099; was 564 before chorus) in the fifth
  tagged slot; Basic. Its oscillator is a **table wave**: `sawTable`,
  `alkSqrTable[octave]` for `alk_wave` 1, or `alkTriTable` for `alk_wave` 2
  (S094 P4; `ALK_WAVE_COUNT` 3→4 with R-S at index 3, S099), set with
  `osc_setTableFreq()` — **never** `osc_setFreq()`. The oscillator read is
  fused into the B2R loop (`DiodeLadder_renderB2Osc`, bit-identical, AL-X;
  `ALK_FUSED_OSC 1`). `ALK_TYP_PWM 2u` (S094 P1 S5): fused mode 3,
  `DiodeLadder_renderB2OscPwm()`, read form 2, 204 instructions;
  `ALK_TYP_COUNT` 3→4 (R-S mode 5, 262.8 per sample, S099).
  S099 P1: R-S chopped PWM wave added; Advanced Alkaline (`alx`) adds
  BBD chorus (half-rate wet `BBD_ALK_HALF_RATE`, mono-in stereo-out,
  47.8 instr/sample; S101 D1). 35 descriptor rows (alx;
  28 Basic + 4 fx rows + 3 base rows). `ALK_NET_STATES` is
  **6** on one balanced basis common to every Res point (r6) at 64 samples;
  any model change regenerates the tables (`tools/alkaline/gen_alk_tables.py`)
  and re-checks P3 §9.3. A switchable sample/wavetable Alkaline oscillator
  is a **class decision** (P3 §9.5), not a parameter. The type registry is
  the storage schema: designated rows in enum order, 3-character tokens, one
  `TABLES` entry per type; the add-a-type checklist is
  `INSTRUMENTS_DSP_REFERENCE.md` §9.2. **Post-FX (S094 P1 S4):** VCA
  overdrive (`otaIn` = `gain[vcaDrive] * DL_INV_2VT`, gain ×1..×32) and
  one-pole low-pass tone (`toneC`; Tone 127 / Overdrive 0 = bit-identical).
  Drive gain/makeup from tables (`AlkalinePostTables.c/.h`). Rows 29
  `instrument_drive` and 30 `alk_tone` appended (30 total). Mix page:
  vol pan ton drv. Post-filter overdrive: `OVD_OCT` 5.0, `OVD_MAKEUP_OCT`
  −2.5. Accepted worst case ≈263.7 per sample (no slot).
- **Colloid (S095 P2/P3, S096 P2/P3, S099 P1/P2, S103 P6, binding):** 6th
  instrument type, Basic class. Token `col`, extension `.col`, folder
  `/Instrument/Colloid/`. 10 oscillators for wav/wtb (was 12 before S096
  B1-B6), 6 for pwm/wts/nos. Division-free TPT SVF
  (LP/BP/HP/Notch/UBP/off). Mid/side stereo (and mono route, S103 P6:
  `spr` controls A/B filter balance, `mot` morphs serial↔parallel).
  Three ADSR envelopes (amplitude, filter, pitch). 1,248 B voice struct
  (was 1,224 before S103; 1,236 before S099; 1,112 before S096; 1,220
  after S101 CL5). 63 descriptors (Basic; was 59 before S099), 8 pages.
  S096 added: C1 real note gate, C2a pitch envelope (±24 semitones), C2b
  noise source (hardware RNG, one-pole HP + TPT SVF), C2c wavetable scan
  (`wts`, COL_SCAN_COUNT 6), UBP/off filter types, filter envelope range
  widened. S099 P1: R-S chopped PWM wave added (mode 5; Alpha Juno ramp
  chopped by band-limited pulse at +1 octave); Sin wave removed from PWM
  (`oscPwmDRec` DP ratio 0.44 → 0.39 %); `col_chopPairAdd()` placed in
  ITCM (`.itcm.s099p1`, 306 B); amp-attack minimum removed. S099 P2:
  Advanced Colloid (`clx`) adds 4 fx rows (63 total). BBD chorus on
  Advanced (half-rate wet, `BBD_COL_HALF_RATE`). S101 P2 CL5:
  `col_svfControl2()` two-block filter stagger with `col_svfCarry()`.
  ITCM: pair-loop readers
  in `.itcm.s095p2`, 4 PWM warp loops in `.itcm.s095p3`, noise loop in
  `.itcm.s096p3`, chop pair in `.itcm.s099p1`. Full reference:
  `COLLOID_MODELLING_REFERENCE.md` and `COLLOID_MODULE_REFERENCE.md`.
- **Tetrakt (S096 P1, binding):** 7th instrument type, Basic class.
  Token `tkt`, extension `.tkt`, folder `/Instrument/Tetrakt/`. Four-layer
  sample player. Layer chain: read → decay × velocity → drive → SRR → tone
  (2-pole bipolar SVF) → level → pan/send. `lon` layer switch (one 4-bit
  row, 16 named stops). Fused sample read (§19): each layer's sample read
  folded into post loop, −44 instructions/sample, 0 B ITCM. Space stage:
  S1 (50 ms delay line, one FxBuffer voice unit) + W2 (envelope-derived
  allpass width). R1 fade-then-start retrigger (IDLE/PLAY/FADE/START).
  1,080 B voice struct (was 1,064 before S101 A2q). S101 P2: A2q
  `TKT_CTL_BLOCKS` 4 (layer control every 4th block), B1
  `TKT_SUB_BLOCK` 8 (4 sub-blocks per block for tone filter).
  64 descriptors, 8 pages. Full reference:
  `TETRAKT_MODELLING_REFERENCE.md` and `TETRAKT_MODULE_REFERENCE.md`.
- **Katran (S103 + S105 Part A, binding):** 10th instrument type (9th enum),
  Basic class. Token `kat`, extension `.kat`, folder `/Instrument/Katran/`.
  Dual feedback-core drone/noise synth. Core A at full rate (32
  samples/block), Core B at half rate (16 at fs/2). Q16 fixed-point delay
  with per-sample ramp, hard sync, TORCIDO shaper in feedback loop, four
  oscillator types per oscillator (wav/wtb/pwm/buf via
  `fxbuf_arenaView()`), band filter (one-pole HP → one-pole LP with
  resonance, replacing F1 SVF + F2 LC), ring/FM modes (rng/fmA/fmB/fAB),
  Osc 2 self-feedback (DX sidebands), output drive (cubic soft-clip in
  core loops), chaos envelopes (4 rows: chs/cyc/skw/imd), step-synced
  patch LFO rate with clock pull (`katPlfoInvTicks`, 21 stops /64..32 bars,
  `seq_getElapsedTicks()`), stereo rotation with no-collapse width law.
  Run/kick trigger model. 2 FxBuffer voice units per slot (2,048-sample
  int16 rings). **1,116 B** voice struct (gate 1,200). 58 descriptors,
  8 pages (S105 A1: 9 categories, naming rule, index map with 11 keys
  removed/11 added, `kat_rotate` moved 57→37, free 58–59). Compiled
  `-Ofast -fno-lto`. CPU **379.94** instr/sample (gate 380, margin 0.06).
  Part B (per-core coupling) not implemented — CPU exhausted by drive
  (+13.5/sample). Full reference: `KATRAN_MODELLING_REFERENCE.md` and
  `KATRAN_MODULE_REFERENCE.md`.
- **Sine table 1,024 points (S095 P2, binding):** reduced from 4,096.
  Readers >> 22, fraction mask 0x3fffff. All existing readers updated.
  −6,144 B flash.
- **Alkaline knob vs feedback (S093 P6, binding):** the C side takes the Res
  **knob** (0..1); the model and SPICE take the effective feedback
  `k_eff = ALK_RES_KMAX x knob` (`ALK_RES_KMAX` 1.5, a wiper transformer
  above k = 1). Every harness that hands a SPICE `res` to the C bench divides
  by `ALK_RES_KMAX`; a SPICE `dec` knob handed to the stretched decay model
  goes through `alk_model.decay_knob_303()`. `pos` 0 on Saw/Sqr is
  free-running, 1..127 is the note-start phase. Stored `dec` / `res` / `drv`
  bytes keep their keys and change meaning, with no migration.
- **CrumpBit 181-cap (S091 P5/S094 P2, binding):** resonant TPT SVF
  restored on `grn`/`rvb` in S094 P2 §23 (was one-pole since S091 P5 F1);
  cap raised 170→181. `EFFECTS_MODULES_DSP_REFERENCE.md` §6.2.
- **Mixer byte size is NOT a cost measure (S089 P0 F3).** LTO re-spends freed
  inline budget. Gate mixer-path changes on `elf_hotloops.py` + inlined-set
  symbol diff, not on the mixer function's byte size.
- **Voice chain (`voice_chain`, S089 P1 / S101 P3):** `chn` selector in
  each engine struct (`chainType` uint8_t). `VOICE_CHAIN_DEFAULT` (0, T+D) =
  bit-identical to pre-S089. `VOICE_CHAIN_WAVEFOLDER` (1, WFd) = wavefolder
  replaces transient + drive. `VOICE_CHAIN_SPACE` (2, Spc, S101) =
  spatializer replaces transient + drive; `voiceSpace.c/.h`, `VoiceSpace`
  80 B/voice, mirrored ring buffer (2,176 + 32 mirror), LP1 TPT SVF output,
  Form E 48/54 instr/sample, 5 cells (tim/fbk/spr + spt/spc). `chn` is not
  automatable. `VOICE_CHAIN_COUNT` 3. SRR gated by
  `instrumentManager_slotUsesSrr()` (returns 0 under Spc).
  `voiceFold.c/.h` owns WFd fold types and loops.
- **Drum FM ramp twins (S089 P3):** `osc_renderTypedFmRamp()` dispatches
  ramped FM copies for `slp`/`smp`/`wtb` in Drum `fm` only. Stock carriers
  keep the S088 pass. Originals are untouched (Cymbal/HiHat still use them).
  ITCM **15,424** / 16,384 B after S101 (was 15,432 at S099; S101 LTO
  effects −8 B; headroom **960 B**).
- **ITCM subsection order (S089):** linker script pins `.itcm.s089` then
  `.itcm.s089p3` then `.itcm.s094p1` then `.itcm.s095p2` then
  `.itcm.s095p3` then `.itcm.s096p3` then `.itcm.s099p1`. New ITCM code
  goes in a new `.itcm.sNNN` subsection after the last one. Never edit an
  existing ITCM function's section attribute.
- **Oscillator run modes (S088, `osc1_run`):** `rst` must stay bit-identical.
  `fre` never resets the carrier phase; `itp` resets it and crossfades the
  old carrier (`OscCarrierSnapshot`, 28 B) for 132 samples, rendered plain
  (no FM/sync/ring on the old copy). A decayed `itp` is exactly `rst`; a
  refused `itp` claim falls back to `fre`. The two interpolation slots are
  shared: ongoing `itp` fades are reserved in `modNode_resetTargets()` before
  wavetable blending. `ampRampArm` arms one block of post-chain/FM ramps;
  never pass unequal ramp endpoints when it is clear. Filter coefficient
  changes in `fre`/`itp` use `SVF_recalcFreqSlew()` (0.28 per block).
- **Interpolation slot claims in async only (S093 P8 item 79, binding):**
  a call that writes `modulationNode` state from an engine's sync render
  moves the mixer's register allocation. Engine-side interpolation-slot
  claims (e.g. Alkaline `modNode_interpClaim()`) belong in the async, never
  in the sync render.
- **Sample flash catalogue v3 (S093 P8, binding):** magic `LXC3`,
  version 3. Every wavetable frame is stored as a 1,024 × int16 row
  resampled at install time (H=32). `frame_len` is 1,024, `bits` is 16.
  8-bit WAV files are not installed (D10). A v2 card reads STALE and must
  be reinstalled via `Load:[Samples]`. `STORAGE_SRAM_MANIFEST.md` §4.
- **`OSC_SAMPLE_START` is 5 (S094 P1 S2; was 6 at S093 P3):** crash
  wave (`crashSample[32769]`) removed from firmware; card sample
  `SD_CARD/samples/02_crash.wav` replaces it. `OSC_STOCK_LAST` → `NOISE`.
  Savings: Drum/Snare −3, Cymbal/HiHat −6 per sample; ITCM −≈540 B;
  flash −32,769 B. Files saved at S093 that selected entry v ≥ 7 now
  play entry v − 1. No migration.
- **PWM oscillator type (S094 P1 S3; S099 P1):** `OSC_TYPE_PWM` 4u on
  Drum, Snare, Cymbal, HiHat. Hybrid: phase warp (W) for Tri, two-read (D)
  for Saw/Rec. Integer Q15/Q14 interpolation. `OSC_BIND_PWM` 3,
  `OSC_TYPE_MODLIST` 5 (never stored). Position law (S094 P4): pos 0 = 50 %
  (unmodified wave), pos 127 = narrowest. 128 widths from position-indexed
  tables. S099: Sin removed from Colloid PWM; R-S chop added to Colloid
  (mode 5) and Alkaline (mode 5, `ALK_PWM_WAVE_COUNT` 4). Colloid
  `COL_PWM_WAVE_COUNT` 4 (Tri/Saw/Rec/R-S).
- **LFO sync and rate table (S094 P1 S1):** `IM_SPECIAL_LFO_SYNC`
  (writer 23, count 24). `lfoRateHz[128]`: frq 0 = stopped, 1 = 100 s,
  semitone grid 63..127. `LFO_MAX_F` removed. Five `lfo_sync` rows become
  `ROW_MENU_SPECIAL`.
- **Cymbal/HiHat now Basic (S094 P2 §22):** `INSTRUMENT_FLAG_BASIC` set.
  Colloid (S095 P2), Tetrakt (S096 P1) and Katran (S103) are also Basic.
  Advanced Colloid (`clx`, S099 P1) and Advanced Alkaline (`alx`, S099 P1)
  are the first Advanced types. Engine map routes each to its Basic
  counterpart's engine.
- **SRAM D-cache fix (S094 P2 §13):** MPU region 0 had S=1 (shareable)
  since S013, which on Cortex-M7 with CACR.SIWT=0 disabled D-cache for
  all SRAM. Fix: clear S bit. Result: −14.8 % on same Scene.
- **Memory allocation speed-ups (S094 P3):** AsyncFATFS cache 8→16
  sectors (+4,224 B SRAM1); discardable hint for regular-file data reads;
  write-back stack region (MPU region 2 over SRAM2, `TEX 001 C1 B1 S0`,
  SRD `0x01`). SRAM1 free after S094: 87,404 B; after S095: ~87,388 B
  (handoff +16 B, compressor readout +8 B; partial offset from StereoFilter
  removal). After S096: SRAM1 .bss **288,900 B** (MidiNoteModes ~2,380 B,
  pressure Learn overlay 72 B, Tetrakt voice/tables). Flash after S096:
  743,016 B. After S101: **673,576 B** (headroom **80,088 B**); see
  flash headroom bullet above for breakdown.

---

## Open Items

Unresolved decisions, code gaps, and deferred work.

- **M1, Load/Save pot 1 (user, 2026-11-01, deferred):** knob 0 steps the
  combined `menu_loadSaveLogicalCount()` list; it must give the encoder's
  type sequence for the context (top level, or the selected track's
  Instrument types). `S090_P4_STILL_NOT_FIXED.md` §0.
- **C3-3, Scene Save hang root-cause fix (S090 P3/P5, carried):** the
  watchdog will show the stuck operation and phase (or the save will
  complete) on the next hardware test. The leading hypothesis is AsyncFATFS
  handle exhaustion. See `090_SESSION_HANDOFF_LOG.md` §4.4.
- **Flash headroom (S106):** **731,780 B** (headroom **21,884 B**). S101 flash
  reductions: F1 `FS_OS=1` default (−36,896 B), F3 stock tables merged
  (−4,096 B), F4 transients to card (−26,460 B); from 733,548→666,700 B.
  S101 P2 CPU reductions +1,832 B, P3 Spc spatializer +5,044 B → 673,576 B.
  S102 chromatic keyboard overlay +944 B → 674,520 B.
  S103 Katran +22,656 B → 697,176 B.
  S104 tune-ups +9,252 B → 706,428 B.
  S105 Katran Part A +4,352 B → 710,780 B.
  S106 Pattern generators +21,000 B → 731,780 B.
  ITCM 15,424 B (960 B free). `elf_s099_check` gates still apply.
- **Flash image check (D-C1):** keep permanently or remove — still undecided.
  `flashImage.c` checks a stamped CRC32 per sector; mismatch shows
  `Img BAD s:…` and waits for BAR1.
- **Rollback hazard:** pre-S073 firmware over a grown image plays program code
  as audio. Reinstall samples at low volume before rolling back past S073.
- **`AUTOSAVE_TRACE_RECORD_COUNT`** is still the temporary 2,048-record
  expansion in `config.h` (normal default 64). Needs a decision.
- **Production SD timing holds:** 250 ms pre-SD, paced ACMD41 (1 s timeout),
  50 ms post-mount, 50 ms pre-Bank. Motivating hang not reproducible.
- **Deferred tooling:** when logging formats settle, add a read-only `/tools/`
  script that turns copied card outputs into dated `dev_log_date.txt`.
- **Card preparation for older cards:** HCPR v2 and 145-row HCNAMES are
  rejected. Delete root `.hcnames`, `.hcnamtmp`, `.hcprms1`, `.hcprms2` once.
- **Carried small debt** (status in `074_SESSION_HANDOFF_LOG.md` §13.3):
  Makefile echoed comments and default goal; `mixer.c`/`ResonantFilter.c`
  duplicate comment lines; `presetManager.c` comment indentation; unreachable
  Scene Save phases 33–36.
- **S074 deferred:** BC11; F4 trace-ring priorities; saturator α 0.35 A/B;
  CrumpBit minimum-share run.

---

## References

- **Repository layout:** `knowledge_files/specification_reference/REPOSITORY_LAYOUT.md`
- **Session index / per-topic lookup:** `knowledge_files/log_archive/000_SESSION_INDEX.md`
- **Specification documents:** `knowledge_files/specification_reference/`
- **Open tests / hardware verification:** `knowledge_files/volatile/OPEN_TESTS.md`

---

## Project

Helicase LXR — new firmware for the LXR-02 hardware (STM32F765VIH6).
Not a port of preceding LXR-01 or LXR-02 firmware.

- This folder is the repository/codebase.
- `knowledge_files/LXR-master/` is read-only reference material from the
  original LXR (STM32F4 + ATmega644). Do not modify it.
- Session logs: `knowledge_files/log_archive/`. Specifications:
  `knowledge_files/specification_reference/`.

## General Process Reminders

- Always verify the local working repository directory before writing code.
- **Nothing needed goes in `build/` (user, S093):** `make clean` removes
  `build/`. Records, baselines, reference images and anything a later step
  or document points at live in the tree (measurement records and loop
  baselines: `tools/dsp_test/baselines/<session>/`). `build/` holds only
  outputs a command regenerates (images, objects, scratch).
- **No unverified items in a handed-over plan (user, S093):** anything that
  can be checked in the tree (a name, a line, a file format, a tool option, a
  include chain) is checked before the plan or schedule is handed over; "to
  confirm" lists are only for what needs the device or the user's ear.
- **Header dependency tracking is active (S070).** The Makefile uses
  `-MMD -MP` plus `-include $(OBJS:.o=.d)`, so editing a header triggers
  recompilation. `make clean` is no longer required after header edits.
- Blocking for 1 ms anywhere in the main loop or any ISR at priority ≤ 4 is unacceptable.
- Runtime SD/file work must remain asynchronous; boot-only synchronous polling is allowed before audio starts.

---

## Hardware

Full pin table, IRQ assignments and priorities, and encoder rules:
`knowledge_files/hardware_archive/HARDWARE_MAP.md`.

### MCU: STM32F765VIH6, TFBGA100

- SYSCLK = 216 MHz (HSE 16 MHz, PLLM=16, PLLN=432, PLLP=2)
- PCLK1 = 54 MHz (APB1/4) — TIM6, USART3, I2S2, I2S3
- PCLK2 = 108 MHz (APB2/2) — SPI1, ADC
- PLL48CLK = 48 MHz (PLLQ=9) — USB, RNG
- PLLI2S: N=271, R=2 → 135.5 MHz → Fs=44108 Hz
- Application origin: **0x08008000** — VTOR must be set at startup
- Stack top (SP): **0x20080000**
- DTCM 128 KB (not DMA-accessible) + SRAM1 368 KB + SRAM2 16 KB
- I-Cache / D-Cache enabled (16 KB each); MPU WT non-shareable for SRAM
  (S=0 since S094 P2; was S=1 since S013, which disabled D-cache), Normal
  non-cacheable for DMA (`.dma_nocache` region). MPU region 2: SRAM2
  write-back stack (S094 P3).
- `audioOutBuffer` lives in DTCM (`INDTCMZ`).

### Flash Sector Layout

| Sector | Range | Size | Use |
|--------|-------|------|-----|
| 0 | 0x08000000–0x08007FFF | 32 KB | LXRV2 Bootloader |
| 1–6 | 0x08008000–0x080BFFFF | 736 KB | Application |
| 7–11 | 0x080C0000–0x081FFFFF | 5×256 KB | Sample storage |

**Erase floor: sector 7** (`SAMPLE_FIRST_SECTOR`). `sampleFlash.c` rejects any
erase or write below sector 7 and refuses if `SAMPLE_ROM_START_ADDRESS` differs
from the linker's `__sample_flash_start`.

### Internal DAC — Must Never Be Enabled

PA4/PA5 are slider ADC inputs (RV5/RV6). The internal DAC must never be enabled;
`TIM6_DAC_IRQHandler` shares the vector by ST hardware design, not because the
DAC is in use.

---

## Audio Pipeline

Full signal path, costs, and render-loop reference:
`MIXER_SYSTEM_DSP_REFERENCE.md` (§3 mixer, render loop quick reference).
`EFFECTS_MODULES_DSP_REFERENCE.md` (per-module DSP, arena, binding rules).

**Main loop pattern** (`main.c` `audio_check_and_render()`):
```c
if (audioCodec_isSuspended()) return;
while (audioCodec_queueFreeSlots() > 0) {
    for (frame = 0; frame < AUDIO_DMA_FRAMES; frame += OUTPUT_DMA_SIZE) {
        voiceControl_processPending();        // triggers + automation drain
        // (seq_drainPendingAutomationTo() runs inside voiceControl)
        seq_rampService();                    // automation ramps (S081 P2)
        basepri = dsp_maskLowPriorityIrqs();  // BASEPRI 6
        mixer_calcNextSampleBlock(&buf[frame * 2], &buf2[frame * 2]);
        irq_setBasepri(basepri);
    }
    audioCodec_commitRenderBuffer();
}
```

- **OUTPUT_DMA_SIZE = 32** — DSP/control block (do NOT revert to 16).
- **AUDIO_DMA_FRAMES = 96** — DMA half; render budget 2.18 ms = 471,288 cycles.
- **SPSC queue**: 2 slots; `ready_head` ISR, `ready_tail` main loop.
- **DSP render must remain in the main loop.** DMA ISR = hard ceiling with no
  graceful degradation.
- **Mixer output names:** `output` = DAC2 = St2 (OUT2); `output2` = DAC1 = St1
  (MAIN/headphones). St1/St2 are panel labels; DAC1/DAC2 are the code names.
- **24-bit path:** `sample_mx_t` (int32_t) is signed-24; `int16 << 8` via
  `bufferTool_convertInt16ToSampleMix()`. Do NOT add `>> 8` at pack.
- **CPU-use widget:** `audioCodec_getQueueFreePercent()` — audio queue-free
  pressure, not generic MCU utilization.

---

## SD Card Architecture

**SD operations must never block the main loop or any ISR at priority ≤ 4.**

Architecture: `asyncfatfs` (Betaflight-derived), fronted by `filesystem.c`.
One operation at a time; request functions return immediately. Full spec:
`FILESYSTEM_SPEC.md`; low-level API: `ASYNCFATFS_REFERENCE.md`.

- **Hardware SPI impossible** — SD pins (PC12/PD2/PC8/PD0) have no free SPI
  mapping. Bit-bang only.
- **`afatfs_poll()`** from one context only (currently main loop). Future ISR
  migration: TIM5 at priority 6, 10 kHz.
- **Five open-file slots** (188 B each). Close directory handles after `chdir`.
  S057 disproved handle exhaustion; five suffice.

---

## Sample Flash

Samples and wavetables are installed from `Load:[Samples]`: walks `/samples`
(natural order, depth 3) and `/wavetables` (each subfolder = one wavetable),
erases sectors 7–11, installs, commits catalogue v3.

- **Accepted formats:** mono 16-bit 44.1 kHz PCM WAV.
- **Catalogue v3 (S093 P8):** 8 KB at `0x081FE000`. Magic `LXC3`,
  version 3. 1,024 × int16 wavetable frames resampled at install (H=32).
  A v2 card reads STALE. Details: `STORAGE_SRAM_MANIFEST.md` §4.
- Sort: natural order (`storage_naturalCompare()`). Display names: first 4 +
  last 4 for names over 8 chars; numeric prefix stripped.
- Audio payload from `0x080C0000` (sector 7) upward; catalogue at top of
  sample flash.
- Flash writes use `sampleFlash.c`; audio suspended before writes,
  reinitialized after. Pre-S073 installs are rejected.

---

## Encoder (SW42)

Full operational rules in `HARDWARE_MAP.md` "Main Encoder" section.
Dannegger difference algorithm; `encode_read1/read2` permanently removed.

---

## Display / Menu

Full specification: `MENU_UI_SPEC.md` (LCD queue, buttons, endless pots,
encoder saturation, knob repaint, runtime sound loading, all invariants).

---

## DSP / RNG Rules

- **Compiler**: global flags are `-O2 -flto`; DSP source files use the Makefile's more-specific `-Ofast` rule.
- **FPU**: explicitly enabled in `sysclk_init()` via CPACR
- **VLAs**: forbidden in DSP voice files. Use `static int16_t buf[OUTPUT_DMA_SIZE]`.
- **`GetRngValue()`**: returns `int16_t` (truncated RNG data register).
  Audio-rate noise uses the full signed value; sequencer masks `& 0x7FFF`.
  Hardware RNG is the accepted noise character (software PRNG rejected S073).
- **Constant CPU** (DSP CPU Policy above) and **special-writer tags**
  (`INSTRUMENTS_DSP_REFERENCE.md` §4.4) apply to every DSP change.
- **`RCC_AHB2ENR`**: address is `0x40023834` — NOT `0x40023830`
- **`RNG_CR`**: direct write `RNG_CR = RNG_CR_RNGEN` — NOT `|=`
- **DTCM**: not DMA-accessible

---

## Boot / Init Order

Full 58-step annotated boot sequence: `MODULE_INTERCHANGE_SPEC.md`
"Boot / Init Order". Critical ordering constraints:

1. `EXTI_IMR = 0` must be first.
2. `lcd_init()` before `lcd_tim7_init()`.
3. All SD boot ops complete before `audioCodec_init()`.
4. `filesystem_trimDirectoryTailsBlocking()` runs after mount, before
   `settings.cfg` and index reads (S090 P3).
5. `bank_revalidateVoiceEditMasks()` then boot stage 13
   (`filesystem_settleAutosaveBlocking()`) run between `liveRec_init()` and
   `audioCodec_init()`; `preset_startLoadApply()` stays after the codec.
6. `sequencerTimer_init()` (TIM3) after `audioCodec_init()`.

---

## Sequencer / PATGEN Reminders

- `seq_tick()` is owned by `TIM3_IRQHandler`. **Do NOT add it to the main loop.**
- `midiTransport_processRealtime()` and `triggerJacks_tick()` also TIM3-owned.
- `voiceControl_processPending()` only inside `audio_check_and_render()`.
- Sequencer LED feedback: `seq_ledState` → foreground `led_processSeqLedState()`.
- **S080/S084 TIM3 order:** live overlay ticks (first) → master boundary →
  chain service → deferred triggers → looper → per-track DDA → step rolls →
  FX clock.
- New pattern/track/step work through `pat_*` APIs in `PatternData.c/h`.
  `seq_patternSet`, `seq_tmpPattern`, `seq_selectedStep` are gone.
- **Per-track timing (S078):** read `seq_effectiveTrack*[]` only; never write
  the region from Morph/automation.
- DIN TX and USB MIDI writes from foreground use short critical sections.
- `EuklidGenerator.c` depends on `__CLZ(0) == 32`; do not replace the shim.
- `BUTTON_TIMEOUT` is milliseconds (`500u`), not original AVR ticks.

---

## MIDI / Clock Reminders

Full specification: `MIDI_SPEC.md` (Parts I–III). Module reference:
`MODULE_INTERCHANGE_SPEC.md` "Core/MIDI".

- `Core/MIDI/` rebuilt in S083 as single-role modules. `MidiParser`, `Uart`,
  `FIFO`, `MidiRealtime`, `MidiMessages`, `MidiNoteNumbers` are gone.
- **Consume-then-route:** `midiIn_dispatch()` offers to consumers first;
  forwards per MRT only if unconsumed. Never forward before parsing.
- **Channels 1..16, 0 = off** in MIDI code. G 0..16; track `ch` stores
  0 glb, 17 off.
- **Never cache a Scene index in MIDI code.**
- **A MIDI write is a menu edit (Q1):** through `menu_commitTargetEdit()`.
- **Note map:** `nte` is root of receive range, not a pitch. Lowest track
  wins. Default internal note 63. `MidiNoteMap` authority.
- **Track `ch`/`nte` (S083):** `ch` off/glb/1..16; `nte` off/on/notes.
  Scene stores `ch` 0..17, `nte` 0..128.
- **CC1:** on G = global Morph (fan-out, never recorded); on voice = that
  Morph (recorded). **CC2** (G only): sets PERF BAR overlay.
- **MIDI Learn:** 128 rows in `midilrn.cfg` (safe write); gesture
  SHIFT+PLAY+REC. S096 C4: channel pressure, note, velocity Learn sources
  with delta/absolute modes (72 B overlay).
- **Note modes (S096 P3e, S103 P6):** `MidiNoteModes.c/h` owns normal,
  layer4 (Tetrakt: four MIDI notes per track), paraphonic (Colloid on own
  channel: interval assignment). ~2,404 B SRAM1 fixed pools (was ~2,380
  before S103). S103 P6: paraphonic release hold — 50 ms deferred
  automation write on key release to prevent pitch tail (+24 B SRAM1).
- **Transport:** Start restarts, Continue resumes from `seq_resumeTick`, SPP
  while stopped; gated by `snc`. Received Start/Stop/Continue forwarded per
  MRT but never re-sent.
- **TIM2:** shared 1 µs counter. Never reset; unsigned subtraction for deltas.
- TIM5 reserved for future `afatfs_poll()` ISR migration.
- Realtime bytes (0xF8/FA/FB/FC) route to MidiTransport ring; must not
  disturb running-status parser.

---

### Morph / Endless-Pot Reminders
- `preset_morph()` is rate-limited by `preset_morphTick()`. Descriptor Morph now runs per voice from Scene-owned instrument images through `presetMorphEngine`; global `mrp` bulk-sets all six per-voice values and (S083) the Effect Morph as an `fxm` menu edit (`effects_setMorphAmountFromGlobal()`), and LFO Morph modulation is a hidden overlay centered on the retained per-voice base.
- Do not add a morph skip cache. The request/pass generation scheduler must send a full final pass at the latest morph value.
- Legacy MorphKit load/save still uses `parameters2[]` and flat `.SND` behavior. Do not treat it as the final descriptor instrument morph persistence path.
- **Endless pots and Morph views:** `MENU_UI_SPEC.md` §7 (driver, baselines,
  deadzone, double angular speed rule), §9 (SHIFT Morph views).

---

## Failed Approaches — Do Not Retry

- **Stock waveforms generated at Load:[Samples] into sample flash** (S086
  first P2): recipes in program flash, a generator, a validity tag,
  fallback tables and new variable-shift reader loops. Rejected by the user:
  not the mechanism of the existing waves. Use fixed `[11][1024]` tables
  played by the existing table loops (`tools/gen_stock_tables.py`).
- **A local variable live across a voice render** (S086 P3 as first
  delivered): LTO inlines the renders into `mixer_calcNextSampleBlock()`;
  the extra live register made two unrelated inlined per-sample loops
  reload values (+1/+2). Keep the state in the oscillator structure.

- **Boot-reader Instrument types in `fs_stage_workspace`, or six-type snapshots
  taken one Scene at a time**: Case-2 payload loads overwrite the shared union.
  Scene 0 may pass while later Scenes consume corrupt types. Retain all 96 in
  `op_bank_child_scratch.boot_reader_type` before the first load and through the
  last Scene. Do not borrow `fs_list_cache_name`; canonical fallback still
  needs its Bank index.
- **Reader-side scanning to hide stale HCNAMES child names**: durable identity
  must be corrected at the Load/Save commit boundary. Every hierarchy commit
  publishes all committed Scene/Kit/Instrument name, source, and `R` fields;
  the reader does not guess around an inconsistent register.
- **Rejecting all numeric Instrument resolutions**: only a numeric token
  directly on the Instrument row is invalid. A numeric slot inherited from its
  Kit, Scene, or Bank ancestor is valid; check the resolver's `resolved_row`.
- **Weakening the embedded-Kit filename contract to accept overlength stems**:
  `file=` stems are at most eight characters. Repair data explicitly with a
  collision-safe rename/reference update; never silently truncate.
- **Blind one-millisecond filesystem runtime pacing**: slowed Bank operations
  to tens of seconds/about a minute and delayed rather than eliminated two
  audible glitches. Bound the actual CRC/work loop by bytes across retained
  filesystem passes; do not sleep around unbounded work. Session 046, rolled
  back.
- **Bundled `/devlog.bin` consolidation and duplicate-safe append rewrite**:
  the hardware test timed out during boot, produced no DEVLOG, and left
  `/.hcprms2` at 32,768 bytes. Do not reapply the patch wholesale or allow
  logger recovery to hide the original operation failure. Session 046, rolled
  back.
- **Treating failed open as proof of absence**: AsyncFATFS append/write modes
  include CREATE, so error fall-through can create duplicate same-visible-name
  FAT entries. Complete and close a case-insensitive scan, classify
  zero/one/multiple matches, and preserve every scan/open error.
- **TIM7 idle gating**: wakeup race → freeze. Session 6.
- **Broad repaint coalescing**: freezes and lag. Session 6.
- **`val >>= 2` in `encode_read4()`**: asymmetric floor divide. Session 7.
- **`last = (new+3)&3` encoder seed**: wrong direction click. Session 4/5.
- **`RNG_CR |= RNG_CR_RNGEN`**: RMW on unpowered peripheral → stall. Session 8.
- **`ready_count` shared RMW in audio queue**: non-atomic. Session 8.
- **VLAs in DSP voice files**: silent stack overflow. Session 8.
- **DSP render in DMA ISR**: hard 2.18ms ceiling, no graceful degradation, system locks on overrun. Session 10.
- **Blocking SD calls in main loop**: f_open blocks 1–50ms, kills audio render. Session 10.
- **SD chunking at FatFS-call granularity in main loop**: f_open is still one blocking call, insufficient. Session 10.
- **Forking ChaN FatFS for async conversion**: 20+ functions need state machine conversion, 28 yield points, 6 levels of call nesting — unacceptable risk and complexity. Session 11.
- **NB_FatFS library**: C++ with heap allocation (new/delete), lambdas, global voidPtr for context, no _FS_TINY support, no FAT16, 9500 lines, designed for hardware DMA callbacks. Session 11.
- **preset_morph() sending index 127 through the old MIDI_CC packing**: `(127+1) & 0x7f = 0` → `paramNr = 0 - 1 = 65535` → wild write to `midiParser_originalCcValues[65536]`. Memory corruption. Must skip index 127. Session 12.
- **VLAs in HiHat_calcSyncBlock**: `int16_t mod1[size], mod2[size]` — silent stack corruption with -O2. Must use static arrays. Session 12.
- **SD_sendCommand() from sdcard_lxr02.c**: Deasserts CS after R1 response — breaks data transfer. Must use send_cmd_keep_cs() instead. Session 12.
- **Two back-to-back filesystem requests**: storage FSM is single-operation. Must wait for completion or ack. Session 12/17.
- **Old CC_VELO_TARGET/CC_LFO_TARGET bridge during kit load**: routing modulation-target changes through the removed parser path did not properly establish modulation targets in the merged single-MCU context. Use Preset modulation-target helpers instead. Session 13.
- **Morph skip cache**: can skip necessary DSP restores after returning to morph 0. Morph must send a complete final pass at the latest value. Session 16.
- **Endless-pot double speed for all `DTYPE_0B255`**: made global BPM drift more visible. Only `PAR_MORPH` gets double angular speed. Session 16.
- **Bare `n == 0` as asyncfatfs EOF test**: `afatfs_fread()` returns 0 while the SD buffer is still being populated — it is not an EOF signal. All EOF checks must use `n == 0 && afatfs_feof(op_file)`. Session 026.
- **A trace record that a trace flush itself can produce** (S090 P5 first
  image): the `w` owner witness recorded the trace flush's own
  `FLUSH_FINISH -> idle` edge, so every flush queued the next; boot froze at
  stage 12 with no bootlog (SD_CARD_TEST_6). Any record written from
  `filesystem_tick()` must be unable to schedule its own flush.
- **Caching every library index in RAM, or loading indexes at boot**: rejected
  in S090. Each slot-numbered type allows 1,000 entries (≈9 KB per index) and
  new Instrument types keep adding indexes, so a fixed pool is not a design;
  with one browser cache, boot loading is overwritten by the next entry or type
  change and saves nothing.

---

## Toolchain

```
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -O2 -flto
```

DSP source files are compiled by the Makefile's more-specific `-Ofast` rule.
Katran objects compile `-Ofast -fno-lto` (outside the LTO unit, S103).
Cold boot/install/FAT files in `OS_SRCS` compile at `-Os` (S097 P2).
`COLD_LAST` link order places cold UI/storage objects after DSP objects to
isolate DSP code generation from cold-code churn.

Image format: `[8B "LXRV2IMG"][4B payload size LE][4B checksum LE][payload]`
Boot: hold main encoder button while powering on.
