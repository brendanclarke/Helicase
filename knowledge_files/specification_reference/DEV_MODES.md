# Development Modes Specification

## Authority and scope

This is the authoritative reference for development-mode selection, current
diagnostic outputs, logging ownership, and future instrumentation. It does not
own AutoSave format/writer behavior, product filesystem layout, or low-level
AsyncFATFS semantics; those belong to `AUTOSAVE.md`, `FILESYSTEM_SPEC.md`, and
`ASYNCFATFS_REFERENCE.md` respectively.

This document describes the Session 048 logging baseline, the Session 051
Scene-follow-up build, the Session 057 stall-detection expansion
(`DEV_STALL_DETECTION`, ten `X`/`PHASE_STALL` sites), Session 061's
`Q` AutoSave boot-reader decisions, Session 067's PatternTrace stage codes
(see PatternTrace section below), Session 068's `U`/`K` AutoSaveTrace
stage codes, Session 075's copy/clear stage `c` (layouts in
`COPYCLEAR_UTILITIES.md` §15), and Session 098's Scene switch trace stage
`'x'`. Plans and failed working-tree experiments that mention a unified
`/devlog.bin` are not implemented state.

**Session 099 P3 (2026-11-20) — AutoSave trace starvation rule (binding,
permanent):** development logging, tracing, probes and every other
diagnostic must NEVER take priority over a core system function (AutoSave,
settings/MIDI Learn/HCNAMES, Load/Save, audio, sequencer, UI). Six
sub-rules: (1) last in every queue; (2) never block/delay/reorder core
work; (3) a logging build must behave like a release build for core
functions; (4) review every new diagnostic against 1–3 before shipping;
(5) core persistence is designed against a 5 s deadline; (6) a diagnostic
must not even start while core work is pending. This rule outranks any
earlier diagnostic design note (the S048 "pre-drain diagnostic witness"
ordering is removed). See `099_SESSION_HANDOFF_LOG.md` P3 §0 for the full
text.

Session 072 Step 4 adds the screen-only EffectsManager registry self-check
code and the `DEV_EFFECT_FORCE_TYPE` boot test knob described below. Session
073 adds the instrument special-writer tag self-check digit to the same
screen.

Session 074 adds:

- the BC18 settings-page check under `DEV_MODE_DIAGNOSTIC`;
- the progress-aware rule for the runtime AutoSave drain's stall observer;
- the `V` (VALIDATED) flag bits 4..5 for torn records;
- the decoder fixes in `tools/decode_devlogs.py` (the 4-bit `X` site field,
  all ten site names, `V` bits 2..5).

The diagnostic `fxbuf_init()` order was also fixed, so
`DEV_FXBUF_FORCE_VOICE_UNITS` now yields valid handoff rates.

The boot image check (`flashImage.c`, Session 073) is **not** a development
mode: it is production code that runs on every boot and is silent unless the
flash image is damaged (`STORAGE_SRAM_MANIFEST.md` §3.4).

The build has exactly two development modes:

| Flag | Output | Filesystem activity |
| --- | --- | --- |
| `DEV_MODE_DIAGNOSTIC` | Screen/OLED only | Must not add file operations |
| `DEV_MODE_LOGGING` | File records only | May schedule documented log writes |

Do not add a third mode. Trace is logging. A diagnostic that writes or appends
a file belongs to `DEV_MODE_LOGGING`; a diagnostic that renders on the display
belongs to `DEV_MODE_DIAGNOSTIC`.

The current `config.h` baseline is:

```c
#define DEV_MODE_DIAGNOSTIC 0
#define DEV_MODE_LOGGING 1
#define DEV_STALL_DETECTION 1
```

`DEV_STALL_DETECTION` (added Session 057) is a third compile-time flag but is
**not** a third development mode in the sense above — it governs whether the
cooperative stall detectors described under "Stall detection" below can
terminate a stuck state machine at all, independent of whether diagnostics
are visible (`DEV_MODE_DIAGNOSTIC`) or logged (`DEV_MODE_LOGGING`). See that
section for the full site list and current behavior per site.

## `DEV_MODE_DIAGNOSTIC`

This mode exists for information that must remain visible on the OLED when an
operation stalls. It may use documented operation/phase observers and bounded
LCD waits needed to make the last coordinate visible.

It must not:

- open, create, append, remove, scan for, or sync a diagnostic file;
- own a file trace ring;
- change filesystem outcomes or retry policy;
- be enabled merely because file logging is enabled.

Display waits perturb timing. Results obtained with this mode enabled must not
be represented as timing-neutral.

### FxBuffer boot diagnostic

Session 072 Step 1 adds one screen-only diagnostic at the end of `dsp_init()`
when `DEV_MODE_DIAGNOSTIC=1`. It performs no filesystem work and holds for
1.5 seconds so the LCD queue can display the linked arena and allocation state:

```text
FxBf 123K u00 s0
Shr  123K st0 r0
```

`FxBf` is the complete `.dtcm_fxbuf` arena in KiB, `u` is the number of
diagnostic-forced voice units, `s` is the instrument special-writer tag
self-check (Session 073: the number of descriptor rows, clamped to 9, whose
flash `IM_SPECIAL_*` tag differs from the pre-S073 key-string rules; `0`
means pass), `Shr` is the current contiguous Effect share, `st` is the
allocation self-test result (`0` means pass), and `r` is the EffectsManager
registry self-check result (`0` means pass). The screen is compiled out with
the diagnostic mode.

The `s` check (`instrumentManager_specialTagSelfCheck()`) keeps the old key
classifier compiled only in diagnostic builds and uses no RAM. Its host twin
is `make -C tools/dsp_test special_tags` (`tools/dsp_test/DSP_TEST.md`).

`DEV_FXBUF_FORCE_VOICE_UNITS` is a diagnostic-only test knob with an accepted
compile-time range of 0..12. With 12 it presents the minimum Effect share
(73,600 B since S074), which is how a buffer-using Effect such as CrumpBit is
tested at its minimum. Since S074 `fxbuf_init()` resets the handoff record
before the forced units are claimed, so they carry valid rates. It is ignored when `DEV_MODE_DIAGNOSTIC=0` and
defaults to 0. The self-test result codes are: 0 pass; 1 arena geometry;
2 empty share; 3 two-unit acquire; 4 per-slot cap; 5 full arena; 6 refill;
7 non-compacting release; 8 full release; 9 unit pointer bounds.

`DEV_EFFECT_FORCE_TYPE` is a diagnostic-only Effect registry test knob. It is
ignored when `DEV_MODE_DIAGNOSTIC=0`, defaults to 0, and currently accepts
`1` to force the `flt` type through the normal SceneData type-change and
FxBuffer handoff path after boot Scene activation. A zero value leaves the
retained Scene type unchanged. Since Session 072 Step 10, a forced type
change follows the normal `typ` edit path: it fans out through the active
VOICE edit mask (self-only at boot unless the mask was restored), clears the
FX sequence for every changed Scene, and marks AutoSave. Keep the knob at zero
for ordinary diagnostic runs.

### Settings-page placement check (BC18, Session 074)

With `DEV_MODE_DIAGNOSTIC=1`, boot runs a screen-only check. It verifies
that the Scene-owned bus compressor page (`cmp cam ctm csc`) is still the
last populated settings sub-page:

- `menuPages[MENU_MIDI_PAGE][MENU_GLOBAL_SCENE_SUBPAGE]` is the compressor
  page;
- its second half is empty;
- no later global sub-page is populated.

It is silent on success. On failure it shows `not last (BC18)` for 1.5 s.
It does no filesystem work and is compiled out of production builds. The
rule it guards: new global settings pages go **before** the compressor
page, and `MENU_GLOBAL_SCENE_SUBPAGE` (`menu.h`) moves with them. To test
the check, temporarily populate the sub-page after it; the message must
appear.

## `DEV_MODE_LOGGING`

This mode captures information in RAM and/or persists it without printing to
the screen. It must not call LCD functions or add arbitrary delays. Normal
runtime logging file work is lower priority than settings persistence,
AutoSave, and foreground Load/Save operations.

When the flag is zero:

- AutoSave trace producers are no-op/zero-return stubs;
- logging-only rings, cursors, and deadlines are not allocated;
- no normal diagnostic append is scheduled;
- the boot-timeout diagnostic write path is compiled out.

Any future retained logging allocation requires exact bytes, region, lifetime,
and owner in `STORAGE_SRAM_MANIFEST.md` before implementation.

## Current logging files

The current build has two producer-specific root files. There is no
`DEV_LOG_FILENAME`, `/devlog.bin`, `SaveFixTrace`, or `/savefix.bin` in the
current code.

### `/bootlog.bin`

The boot logger writes one eight-byte printable ASCII operation token after a
pre-audio filesystem operation reaches the configured timeout/failure path.
The path abandons the dirty filesystem state, remounts, opens `/bootlog.bin`
with direct write/create/truncate mode, writes the payload, closes, and flushes
on a bounded best-effort deadline.

Examples include `BANKLOAD`, `KITQUAR `, `HCNAMES `, `ASREADR ` (matching
AutoSave winner reader), and `HCAUTH  ` (HCNAMES-authoritative reader). The
record has no NUL and no newline. Current `tools/decode_devlogs.py` decodes the
raw eight bytes but does not yet give `ASREADR ` or `HCAUTH  ` a descriptive
lookup entry; this is a diagnostic-label gap, not a boot-format or reader gap.

For every ordinary failure, the payload is exactly the eight-byte token. A
frozen `ASENSURE` timeout appends a 64-byte, eight-record HCPRMS capsule, so
that specific payload is exactly 72 bytes. The raw suffix uses stages `0xE0`
through `0xE7`, all integers are little-endian, and it exists only when
`DEV_MODE_LOGGING` is enabled:

| Stage | Bytes after stage | Meaning |
| --- | --- | --- |
| `E0` | schema, target, ensure phase, facade status, file operation, append phase, flags | `flags bit 7=active`, `bit 0=frozen` |
| `E1` | `bytes_done:u32`, chunk length `u16`, zero-write streak | latest application progress |
| `E2` | last written `u16`, chunk offset `u16`, requested `u16`, target generation | latest `afatfs_fwrite()` call |
| `E3` | file cursor `u32`, logical size `u24` | pre-destroy file coordinates |
| `E4` | search cluster `u32`, sectors/cluster, wrapped flag, flags | flags: full, file available, `bytes_done` at cluster boundary |
| `E5` | append previous cluster `u32`, cursor cluster `u24` | allocator ownership |
| `E6` | dirty, locked, reading, writing, flush, active-cache-index, full | cache summary; cache index `0xff` means none |
| `E7` | SD state, operation, offset `u16`, `retry_count`/`wait_ms` `u16`, callback-pending | transport state before abort; the 5..6 bytes are schema-1 `retry_count` or schema-2 elapsed `wait_ms` (see below) |

**HCPRMS capsule schema.** The first E0 record byte is the schema version,
currently **2** (`HCPRMS_BOOT_CAPSULE_SCHEMA_VERSION` in `config.h`). Schema 2's
only semantic change is the E7 field: the two transport bytes that schema 1
called `retry_count` are now elapsed wait milliseconds (`wait_ms`), populated
only while the SD shim is in `READING_WAIT_TOKEN` or `WRITING_WAIT_BUSY` and
zero otherwise. The 64-byte geometry, byte order, and every other field are
unchanged. `tools/decode_devlogs.py` and `tools/devlog_unpack.py` both accept
schemas 1 and 2 and label E7 `retry_count` for schema 1 and `wait_ms` for
schema 2, preserving raw fallback for unknown versions so historical captures
still decode correctly.

The file is forensic evidence only. Failure to create it must not prevent boot
from continuing to the firmware's existing failure handling. Conversely, an
absent file does not prove that no boot failure occurred: the same SD/FAT layer
being diagnosed is also required to persist the record.

The completed read-only decoder is `tools/decode_devlogs.py`; it decodes both
`/bootlog.bin` and `/asavetrc.bin`. A second, low-token decoder,
`tools/devlog_unpack.py`, imports the same lookup tables and produces one
compact line per record instead of prose; it does not change the on-card
format. Update either only if the documented input schema or invocation
changes.

Operation codes come from `filesystem_bootLogCodeForOperation()`. Session
075 added `HNcU` for the copy/clear HCNAMES update
(`FS_INTERNAL_OP_UPDATE_HCNAMES_COPY`); it runs only at run time, after a
copy/clear operation, so it never appears in a pre-audio boot record.

### DEV_LOGGING_IWDG — genuine pre-audio hard-lockup backstop

Every case above still depends on the foreground making it back to a
cooperative check. A raw blocking call that never returns at all -- stuck
inside `SD_init()`'s command loop, the bit-bang SPI byte clocking, or a fixed
`timebase_holdPreAudioMs()` hold -- skips every cooperative poll, so nothing
after it ever runs to notice or log it, and a card pulled after that kind of
freeze shows neither `/bootlog.bin` nor a new `/asavetrc.bin` record (this
was the actual finding behind the 2026-08-21 session's "no bootlog.bin"
question).

`DEV_LOGGING_IWDG` (config.h) closes that gap with the STM32F765's
independent watchdog (IWDG), which resets the MCU on its own free-running
hardware timer regardless of interrupts or software state.

> **This flag defaults to 0 and is UNVERIFIED on hardware.** Its first version
> hung the instrument indefinitely on the boot splash (IWDG init spun on
> `IWDG_SR` before writing the `0xCCCC` key that starts the LSI, which nothing
> else in this firmware enables). `filesystem_devIwdgStart()` is now ordered
> correctly, bounds every handshake against TIM6 milliseconds, and starts
> nothing at all if `LSIRDY` never appears -- so it cannot hang, and it cannot
> arm the dangerous ~512 ms reset-default period. Enable it deliberately for a
> hang-hunting session, not as a standing default, and re-audit feed coverage
> first for any long-running blocking operation. Full analysis:
> `SCENE_LOAD_PAT_RESTORE.md`.

`filesystem.c` starts it once per boot (`filesystem_devIwdgBootCheck()`, called
from main.c immediately after `filesystem_bootLoggingBegin()`) and feeds it
from **both** foreground pumps -- `filesystem_tick()` and
`filesystem_blockPoll()` -- each reachable only from ordinary foreground code,
never an ISR. The second feed is mandatory, not defensive: the modal sample
install runs entirely through `filesystem_blockPoll()` (the blocking helpers
deliberately bypass `filesystem_tick()`) and can exceed the ~32.8 s period
while erasing six 256 KB sectors and streaming megabytes over bit-bang SPI.
Without it, that operation would be reset mid `sampleFlash` erase/program,
risking sample-FLASH corruption rather than a clean reboot.

Two distinct hangs are covered:

- A call that never returns: `filesystem_tick()` is simply never called
  again, feeding stops, and the IWDG's native ~32.8s period (max prescaler,
  max 12-bit reload, nominal 32kHz LSI) resets the MCU.
- A foreground loop that keeps calling `filesystem_tick()` forever without
  ever finishing boot (e.g. a state-machine retry that never reaches DONE and
  never trips its own `BOOT_FILESYSTEM_TIMEOUT_MS` deadline): feeding is
  deliberately stopped once `DEV_LOGGING_IWDG_EXPIRE` (2 minutes, measured
  against the free-running 32-bit `systick_ticks` rather than the wrapping
  16-bit `time_sysTick`) elapses since `filesystem_bootLoggingBegin()` without
  reaching `filesystem_bootLoggingEnd()`.

Once started for a boot the IWDG cannot be stopped in software, so it remains
armed for the rest of that session, including all of runtime after boot
completes -- it becomes a full-runtime hang backstop, not only a boot one.
It owns no NVIC/interrupt configuration: the IWDG has no interrupt line on
this part, only the hardware reset, so enabling it does not touch vector
priorities or any existing ISR.

Because the IWDG has no early-warning interrupt on this part, it cannot write
`/bootlog.bin` before it resets. Instead, a 12-byte capsule (`magic` +
mirrored `fs_boot_logging_code`) lives in the `.devwdg_noinit` linker section
(STM32F765VIHx_FLASH.ld, previously-unmapped SRAM2), explicitly excluded from
the startup zero-fill loop so it survives an IWDG-caused warm reset. On the
next boot, `filesystem_devIwdgBootCheck()` checks RCC_CSR's `IWDGRSTF` flag;
if it is set and the capsule's magic is still valid, the capsule's retained
code is copied into `fs_boot_logging_code` and written to `/bootlog.bin`
through the existing `filesystem_writeBootFailureLogBlocking()` path -- the
same 8-byte token format as an ordinary cooperative timeout, no new on-card
schema. `magic` alone is never trusted as proof of a watchdog reset; RCC_CSR's
hardware flag is the actual gate, and is cleared (`RMVF`) every boot after
being read so it cannot misattribute a later, unrelated reset. RAM allocation:
12 of a 32-byte approved ceiling (linker `ASSERT` enforces the ceiling),
DEV_MODE_LOGGING-and-DEV_LOGGING_IWDG-gated only, filesystem.c.

### `/asavetrc.bin`

`AutosaveTrace.c` owns a bounded SRAM ring when logging is enabled. The normal
default is 64 records (512 bytes); the current approved diagnostic build sets
`AUTOSAVE_TRACE_RECORD_COUNT` to 2,048 records (16,384 bytes). Producers append
RAM records; `filesystem.c` owns the AsyncFATFS append/close/flush operation.
The exact logging-only allocation is recorded in `STORAGE_SRAM_MANIFEST.md`.

Each record is eight bytes:

```text
stage:u8, flags:u8, tick16:u16, value:u32
```

Integer fields are little-endian. Stage bytes are uppercase
`D I J N L R W F G B S A V M C P T X O E Q U K Z H` (plus the retired `Y`),
and their meanings/values are owned by `AutosaveTrace.h`. **All 26 uppercase
letters are now taken**; lowercase stages `c d f k m s w x` are also assigned.
A new event must extend an existing stage's flag bits rather than add a
letter. S074 did exactly that for torn records
(`V` bits 4..5, below). `X`, `O`, and `E` were added in Session 054 while
chasing the recursive-delete `ScnS05` defect (see
`knowledge_files/log_archive/054_SESSION_HANDOFF_LOG.md`); a fourth stage,
`Y` (`SCAN_PARENT_DIAG`), was added and then fully retired in the same
session once its root cause was fixed outright — its layout stays documented
below only so any `asavetrc.bin` already captured during that window still
decodes; it has no live producer.

S075 adds stage `c` (`AUTOSAVE_TRACE_STAGE_COPY_CLEAR`) for bounded Phase 6
copy/clear witnesses. Its flags byte is one
`AUTOSAVE_TRACE_CC_EVT_*` event; the value layout is event-specific and is
owned by `Core/Bank/Scene/AutosaveTrace.h`. Live producers record operation
start/refusal/source/release/finish, queue and paste outcomes, early trigger
writes/restores, register and fan-out summaries, scratch/name-buffer loans,
filesystem refusals, and suspension edges. It deliberately does not record
individual Pattern moves or every tick. The decoder's stage-`c` branch is
`tools/decode_devlogs.py`; production builds compile the copy/clear trace
state and filesystem latches out when `DEV_MODE_LOGGING=0`.

S090 P5 adds lowercase `w` (`AUTOSAVE_TRACE_STAGE_FS_OWNER`): one record per
filesystem facade owner change, including the direct Save -> HCNAMES ->
Flush -> scan -> index hand-offs. `flags` = new owner (`fs_internal_op_t`,
0 idle); `value` = previous owner | status << 8 | previous owner's last phase
<< 16. The decoder prints how long the previous owner held the facade.
Only transitions with a Load/Save-covered owner on either side are written.
Flush Finish is attributed to the operation that entered it (last phase
0xFF). Recording a trace flush's own Flush Finish edge made each flush queue
the next and froze boot (SD_CARD_TEST_6). 2 B of state, logging only.

S090 P2 adds lowercase `s` (`AUTOSAVE_TRACE_STAGE_BOOT_SETTLE`) for the
pre-audio AutoSave settle stage. It is logging-only and compiles out with the
other `DEV_MODE_LOGGING` state. `flags` selects the event:

| Code | Event | value |
|------|-------|-------|
| 0x01 | START | classes pending at stage entry (bit 0 scalar, 1 setup, 2 semantic Pattern, 3 non-semantic Pattern, 4 repair, 5 settings) |
| 0x03 | FAIL | failed class bit, internal op << 8, stage elapsed ms (saturated 0xFFFF) << 16 |
| 0x02 | END | elapsed ms (saturated 0xFFFFFF) \| pending classes << 24; flags bit 4 FAILED, 5 STALL, 6 CAP, 7 BUSY |

A nonzero pending byte in END means `autosave_boot_hold` was set (owned work
waits for the next user mutation). The decoder's stage-`s` branch is in
`tools/diagnostic_tools/decode_devlogs.py`.

S090 P3 adds lowercase `d` (`AUTOSAVE_TRACE_STAGE_DIRTRIM`): one record per
repaired or failed directory during the boot-time FAT directory tail trim
(`filesystem_trimDirectoryTailsBlocking()`). `flags` = directory id (0 root,
1 /Scene, 2 /Kit, 3 /Bank, 4 /Pattern, 5 /Instrument, 6+ Instrument
subdirectories) | status bits. `value` = live entry count | deleted entries
cut << 16. The decoder's stage-`d` branch is in
`tools/diagnostic_tools/decode_devlogs.py`. 0 B of state (boot only, stack).

S097 P3 adds lowercase `f` (`AUTOSAVE_TRACE_STAGE_FS_PASS`): filesystem pass
timing from the DEV probe in `filesystem_tick()`. `filesystem_tickBody()` is
wrapped by TIM2 reads. Records:

| flags | Record | When |
|------:|--------|------|
| 0 | slow pass | `filesystem_tick()` call ≥ 1,000 µs |
| 1 | operation maximum | when the entered operation changes |
| 2 | underrun | every rise of `audioCodec_underrunCount` |
| 3 | main-loop gap | once per second: longest gap between two `filesystem_tick()` starts |

Rules: nothing recorded before `audioCodec_isInitialized()`; nothing recorded
for trace flush or boot-log operations (a record must not start the next
flush). Cost: two TIM2 reads and a few compares per pass; at most one record
per second. RAM: 20 B DEV `.bss` (filesystem.c, SRAM1). Decoder:
`tools/diagnostic_tools/decode_devlogs.py` stage-`f` branch.

S097 P3 adds lowercase `k` (`AUTOSAVE_TRACE_STAGE_LOADSAVE_CLICK`):
Load/Save page OK click outcomes. Records the disposition of every OK press
and replay on the Load/Save pages:

| flags | Outcome |
|------:|---------|
| 0 | accepted |
| 1 | dropped: command running |
| 2 | dropped: blank name |
| 3 | dropped: copy held |
| 4 | refused |
| 5 | edit-mode toggle |
| 6 | held (busy gate) |
| 7 | replayed |

The held-OK replay mechanism (`menu_loadSaveOkRetry`) holds a refused OK and
replays it at `menu_pollPresetStatus()` when storage, Preset and filesystem
are idle, the cursor is still on the OK row, and attempts remain
(`MENU_LS_OK_ATTEMPTS` = 4). Dropped by any encoder turn or click, leaving
the row or page, or attempts used up. 0 B new state (uses existing menu
variables). Decoder: `tools/diagnostic_tools/decode_devlogs.py` stage-`k`
branch.

S098 P1 adds lowercase `x` (`AUTOSAVE_TRACE_STAGE_SCENE_SWITCH`):
one record per executed whole-Scene change, recording what the per-track
identity compare decided and how long it took.

| field | Encoding |
|------:|----------|
| flags bits 0..6 | the keep mask: bit `t` = track `t` continued untouched |
| flags bit 7 | 1 = the Effect was identical (rebound, not reset) |
| value bits 0..7 | target Scene (0-based; 16 = Scene 17) |
| value bits 8..15 | outgoing active Scene (0-based; 16 = Scene 17) |
| value bits 16..31 | identity compare time in microseconds (saturated at 0xFFFF) |

Producer: `preset_sceneSwitchKeepMask()` (`presetManager.c`).
Consumer: `tools/diagnostic_tools/decode_devlogs.py` stage-`x` branch.
An all-identical switch (keep = 0x7F, Effect kept) is audibly silent; a
partial keep preserves the kept tracks and resets the changed ones.

The S075 value vocabulary is:

| Group | Codes |
|---|---|
| lifecycle/queue | `OP_START`, `OP_REFUSED`, `SOURCE_SET`, `OP_RELEASE`, `OP_FINISH`, `JOB_START`, `JOB_STATS`, `JOB_END`, `JOB_STALL`, `QUEUE_FULL`, `PASTE_NOOP`, `JOB_TRICKLE` |
| checks/trigger | `CHECK_FAIL`, `EARLY_TRIG`, `EARLY_RESTORED` |
| register/fan-out | `REG_ADD`, `REG_REFUSED`, `REG_DONE`, `FX_CLEAR`, `FANOUT`, `MASK_SET` |
| scratch/filesystem/names | `SCRATCH`, `FS_REFUSED`, `NAMES`, `SUSPEND` |
| guarded anomaly | `GROW_UNPLACEABLE`, `SWAP_RETURN_ABANDONED`, `SWAP_OCCUPIED`, `REGION_REWRITE_GREW`, `CLAIM_OTHER_SCENE`, `TEARDOWN_CLAIM_HELD`, `STALL_PHASE` |

Drop reasons are `NO_ROOM`, `EVACUATE_FAILED`, `ADVANCED_LIMIT`,
`FX_TYPE_MISMATCH`, `NO_SOURCE`, `NO_SCRATCH`, `BAD_SELECTION`,
`BAD_GEOMETRY`, and since S082 `SCENE17` (9, an overlapping paste while Scene
17 owns the background region) and `LOAD_PENDING` (10, the job's destination
or paste source is not yet available in a running background Bank load). `OP_REFUSED` values identify recording, erasing, storage
busy, Instrument transaction, mode, and a previous queued operation. The
exclusive Pattern mover is intentionally absent from PatternTrace per move;
the copy/clear stage records aggregate job statistics instead.

**Session 082 additions** (all logging-only, decoded by
`tools/decode_devlogs.py`; layouts owned by `AutosaveTrace.h`):

- **`b` (`AUTOSAVE_TRACE_STAGE_BANK_PREVIEW`)**: one record per completed
  Bank child preview. `value = present_mask | content_mask << 16`; `flags` =
  elapsed preview time in 64 ms units, saturated at 255 (start tick
  `op_bank_preview_start_tick`, 2 B DEV). A cancelled preview ends as an `E`
  record with op 0x2b (`FS_INTERNAL_OP_SCAN_BANK_SCENES`) at a close phase.
- **`h` (`AUTOSAVE_TRACE_STAGE_HCNAMES_PROVENANCE`)**: the evidence path for
  a Scene emptied as Case 3 at boot (S082 F5). `flags` selects the event:

  | Code | Producer | Fires when | value |
  |------|----------|------------|-------|
  | 0x01 REFRESHED_RESET | `filesystem_prepareResidentNamesCache()` | refreshed, non-dirty Scene/Kit/Instrument rows are about to become UNKNOWN | count, first row, `current_op`, `op_phase` |
  | 0x02 WRITE_UNKNOWN_REFRESHED | `filesystem_formatResidentNameLine()` | a present row is written to the card as `?` + R (the durable Case-3 precursor) | row, `current_op`, `op_phase` |
  | 0x03 KIT_SOURCE_STAGED | `filesystem_setResidentSource()` | a Kit row (17..32) source is staged | row, source |
  | 0x04 REFRESH_ON_UNKNOWN | `filesystem_setResidentRefreshed()` | R raised on a Scene/Kit/Instrument row whose source is UNKNOWN | row, `current_op`, `op_phase` |
  | 0x05 KIT_LOAD_CONTEXT | Menu `PRESET_OP_KIT_LOAD` completion | a Kit Load completed after Menu left Load:[Kit]/[KitMrp] | what, page, request mask |
  | 0x06 POT_DROPPED | `menu_handleLoadSaveKnobDelta()` | the first pot delta of a burst dropped by the Load/Save storage gate | knob, what, page, busy |

- **`Q` 0x08 Case-3 detail**: emitted right after every Case-3 record by
  `filesystem_bootReaderEvaluateScene()`. `value` = the raw register word of
  the failing row (value, R bit 13, dirty bit 15) | reason << 16 | sub << 24.
  Reasons (`FS_BOOT_FAIL()`): 1 unresolvable source, 2 folder not entered, 3
  `sceneset.scg` not opened, 4 sceneset parse/finalize, 5 `kitset.kcg`
  parse/finalize, 6 Instrument member file (sub = slot), 7 Scene storage
  missing, 9 other loader (sub = row index). The plain Case-3 record never
  carried the source (its "source" field was always zero).
- **`m` (`AUTOSAVE_TRACE_STAGE_MIDI_LEARN_FILE`, S083)**: `midilrn.cfg`
  (the MIDI Learn table file) writes and boot recovery. `flags` selects the
  event:

  | Code | Producer | Fires when | value |
  |------|----------|------------|-------|
  | 0x01 WRITE | `filesystem_midiLearnWriterCompleted()` | an autonomous `midilrn.cfg` write ends | rows, failed << 8, request flags after << 16 (bit 0 PENDING = one more write queued, bit 1 RETRIED) |
  | 0x02 RECOVERY | `filesystem_loadMidiLearn_tick()` | a leftover `midilrn.tmp` is resolved at boot | outcome (1 promoted, 2 discarded, 3 promote remove failed, 4 promote rename failed), lines << 8, N << 16, terminator seen << 24 |
  | 0x03 LOAD | `filesystem_loadMidiLearn_tick()` | the boot load ends | rows, present << 8, result << 16 (0 ok, 1 bad format/version = emptied, 2 read error = partial), lines read << 24 |

  A failed write also leaves the usual `E` record (op
  `FS_INTERNAL_OP_SAVE_MIDILEARN`). A Learn that never produces a WRITE
  record was refused (`FUL`) or never left the RAM ring (power-off before
  the next trace flush).
- **`L` per whole Scene (S082 P2):** a whole-Scene AutoSave mark now emits one
  `L` and no per-byte `D` or nested `I` records, so a Bank Load completion
  produces one `L` per loaded Scene instead of about 1,400 `D` each.
- **Trace-flush gap:** the flush is suppressed while an accepted Load/Save
  command runs (`F` bit 0). A background Bank load therefore leaves its own
  records in RAM until the next flush after the command ends; powering off
  first loses them (seen on the S082 P1 card).

The numeric event codes (0x01…0x50), every `value32` bit layout, the drop
reasons with their detail byte, the anomaly codes, the volume budget and the
expected record sequences for common cases are in `COPYCLEAR_UTILITIES.md`
§15 (moved there from the S075 trace plan). `AutosaveTrace.h` and
`tools/decode_devlogs.py` mirror those tables; change all three together.
Copy/clear records accumulate in the ring while an operation runs (trace
flushes are suspended) and reach the card afterwards. The ring stays at the
temporary 2,048 records while copy/clear is being tested (user D2).

`X` (`PHASE_STALL`) is an edge-triggered "this cooperative state machine's
phase stopped advancing" observer (`filesystem_pollPhaseStall()`). Through
Session 056 it existed at three sites; **Session 057 widened the site field
from 3 bits (8 values) to 4 bits (16 values) and added seven more sites**, and
**changed whether a stall trips an abort or only a trace record at two of the
original sites**. `flags` bits 0-3 select the site; `value` packs the stalled
phase, the numbered slot, and (site 0 only, when inside native delete) the
asyncfatfs subphase. Full table, current as of Session 057 and verified
directly against `filesystem.c` (not merely restated from that session's own
planning documents), is in the "Stall detection" section below, including one
confirmed asymmetry that session's own closeout document does not mention.

`O` (`SAVE_LIFECYCLE`) is an ordered per-save-type timeline —
`REQUEST`/`DELETE_RESULT`/`CREATE_RESULT`/`SOURCE_STAGED`/`FINISH` — for Kit,
Scene, Bank, and Instrument Save, plus three Menu-side `REQUEST`-tagged
branch witnesses for `menu_requestKitEntryNames()`'s cache-domain decision
(these three reuse the CRC16 bit range as a local branch tag 1/2/3, not a
CRC — decode with that call site in mind). Instrument's `CREATE_RESULT`
additionally packs a raw (unfinished, not `~crc32c`-complemented) CRC32C
content fingerprint, comparable only against another value produced the same
way.

`V` (`VALIDATED`) is one record per complete A/B candidate decision, from
the runtime drain (phase 5, or phase 0 on the continuation path) and from
the boot validator (phase 5). `value32` is the winner's generation (0
without a winner). Flags (`AUTOSAVE_TRACE_VALIDATED_*`):

- bit 0: a winner exists;
- bit 1: the winner index (0 = A `.hcprms1`, 1 = B `.hcprms2`);
- bit 2: the winner's Bank identity does not match (runtime: slot and
  display name; boot: the `settings.cfg` slot only);
- bit 3: continuation path (validation skipped, the winner restored from the
  previous drain);
- **bit 4: A rejected as overlong; bit 5: B rejected as overlong (S074).**
  That is the trace-only evidence of a publication torn by power loss; the
  next drain republishes into it;
- bits 6..7: reserved zero.

Examples from the S074 cards:

- `0x07`: winner B, Bank mismatch (the old firmware could not set bit 4);
- `0x17`: the same with a torn A;
- `0x03`: winner B with the Bank matching;
- `0x09`/`0x0b`: continuation-path winners A/B.

`E` (`OPERATION_ERROR`) is a universal backstop: both of filesystem.c's
shared terminal-completion functions (`filesystem_complete()` and
`filesystem_completeLibraryIndexRebuild()`) emit one record whenever an
operation ends in `FS_STATUS_ERROR`, regardless of which specific failure
branch was hit — by construction, not by having hand-instrumented every
branch. `value` packs the failing `current_op`/`op_phase`/`op_slot`; flag bit
0 reports whether the more specific delete-slot failure-reason field was
also set (cross-reference the paired `'O'` `DELETE_RESULT` record in that
case); flag bit 1 distinguishes the two hook sites.

**Known diagnostics gap (Session 055):** `N` (`INSTRUMENT_ENTRY`) is only
emitted while `menu_instrumentLoadActive` is true, so every refusal/entry
record on the *top-level* Kit or Scene Load/Save row is silently suppressed
— an absent `N` record does not prove no request was posted. Worse, the
Scene entry path (`menu_requestSceneEntryName()`) has no trace producer at
all. Both cost real investigation time chasing the Session 055 Load-menu
freeze (its absence looked like "nothing happened" when in fact the request
was being posted and refused every pass). A top-level equivalent of the `N`
entry trace, and a trace producer for the Scene entry path, are recommended
before the next Load/Save-family investigation; not yet implemented.

`D` is one accepted
payload-bit OR. `I` is one whole-Instrument marker outcome: flags report valid
payload-map base, live tracking, and whether all requested bytes reached the
dirty funnel; value packs Scene, slot, expected byte count, and accepted byte
count. It exists because a whole Instrument can produce enough `D` records to
wrap the small ring before a card is copied. Records are acknowledged only
after the file operation succeeds; overflow is reported by the ring's bounded
dropped-record counter.

`J` is the committed-Instrument pre-marker witness. It records the destination
Scene/slot/type and flags for “whole marker requested” and “whole marker
called.” It is emitted immediately after the SceneData assignment and follows
the marker's `I` record, allowing a failed provenance gate to be separated from
an internal marker rejection without changing persistence behavior.

`N` is a nested-Instrument-entry timing milestone. Its low flag bits select
entry, HCNAMES read/flush, temporary snapshot, or typed-index request and
completion; flag bit 7 reports a rejected request or failed callback. Its value
packs the Scene, slot, and selected type. The paired ticks expose the exact SD
operation behind a delayed blank `kit` name without changing Menu behavior or
adding any state.

`L` is the terminal whole-load marker. Flag bit 0 reports mutation tracking;
the value packs kind in bits 0..1 (`0` Kit, `1` Scene) and the destination
Scene in bits 2..5. It follows all subordinate `D`/`I` records for that scope.

`R` is the root Scene Load completion witness: it is emitted at callback entry;
flag bit 0 reports that filesystem status was `DONE`, and the value is the
destination Scene mask. `W` records the intentional Load/Save-page suppression
of an armed dirty writer; flag bit 0 reports dirty work and the value is the
debounce deadline. `F` records trace-flush suppression: bit 0 is the
command-active gate with pending-record count in the value, and bit 1 is an
append error. `G` reports a changed trace-ring dropped count in its value.

`B` is the Session 052 Bank present-mask witness. With flags bit 0 clear it
records the resident mask at Bank Load metadata commit and packs the effective
selected-child load mask in value bits 0..15. With bit 0 set it records the
resident mask at the AutoSave drain's first present-mask byte and packs the
payload offset (10) in bits 0..15. It is diagnostic-only and uses no new RAM.

`Q` is the Session 061 AutoSave boot-reader decision. Flags bit 0 (`0x01`) is a
Case-1 embedded-source mismatch, bit 1 (`0x02`) is a Case-3 whole-Scene
invalidation, bit 2 (`0x04`) is a completed Case-2 narrow load, and bit 7
(`0x80`) is the one reader summary. A non-summary value packs resident Scene
in bits 0..3, HCNAMES row in bits 8..15, and embedded/resolved source in bits
16..31 when applicable. The summary packs Case-2 Scene mask in bits 0..15 and
Case-3 mask in bits 16..31; all Case 2 with no Case 3 is therefore raw
`0x0000ffff`. Both boot readers request a synchronous trace flush after the
summary so later dirty replay cannot wrap this evidence.

The accepted `SD_CARD_READER_9` example contains 128 Q/`0x04` row records and
one Q/`0x80` summary (`case2=0xffff`, `case3=0`), with no `E` or `X`. It is the
reference signature for the HCNAMES-authoritative Bank-plus-four-Scene restore.

The 2026-08-16 root-Scene hardware fixture is the reference example for the
terminal publication chain: Scene 15 loaded root Scene 024 and produced
`R flags=0x01 value=0x00008000`, Kit `L=0x3c`, Scene `L=0x3d`, one
command-active `F`, one page-suppression `W`, then `A/V/M/C/P/T`; `P` reported
generation 6. The final root-index callback must acknowledge its captured
terminal result before Menu teardown, otherwise these RAM records and the
AutoSave writer remain blocked behind a non-idle filesystem facade.

`U` (`EVT_OVERFLOW`, Session 068) is the front-panel button-event-ring
overflow witness, emitted by `buttonHandler_processEvents()` when
`evt_overflow_flag` is set. `flags` is the saturating drop count since the
last emission (0..255, `DEV_MODE_LOGGING`-only counter); `value` is the ring
depth (`evt_producer - evt_consumer`) at the moment of detection. The ring is
64 entries, architecturally exceeding the 41-button hardware maximum, so this
stage should never appear during normal operation — its presence in a trace
proves a scenario beyond the architectural button-count ceiling, or (before
the Session 068 fix) the previous 16-entry ring dropping an edge during a
multi-button gesture. Overflow reconciliation (in the same
`buttonHandler_processEvents()` call) clears both the VOICE-Scene-mask and
Load-Scene SEQ press/release pairing masks and cancels the shared hold timer,
independent of whether logging is enabled.

`K` (`STEP_TOGGLE`, Session 068) is the diagnostic witness emitted by
`buttonHandler_setRemoveStep()` immediately before it calls
`pat_toggleStep()`. `flags` is reserved (0). `value` packs `trackNr` (bits
0..7), absolute step 0..127 (bits 8..15), Pattern/Scene index 0..15 (bits
16..23), and the trigger state before the toggle (bit 24, 0=was off,
1=was on). It fires only on actual SEQ taps (bounded by human button-press
rate) and touches only the static fixed-size address array — no pool,
allocation, or service interaction. Purpose: a future "step didn't toggle"
report can distinguish front-panel input delivery never reaching the
mutation call (no `K` record for that tap) from the Pattern mutation itself
failing (`K` present, trigger bit unchanged on the next read) without relying
on LED appearance. See `PATTERN_DYNAMIC_STACK.md` §5 for the call-site
contract; `K` is an AutoSaveTrace code, unrelated to `PatternTrace.h`'s own
stage-letter set below despite the shared single-letter convention.

### Cycle probe (S094 P2 §10)

`DEV_MODE_LOGGING`-only feature. Uses `DWT_CYCCNT` (Data Watchpoint and Trace
cycle counter) around each slot's async+sync render call. Measures per-slot
block-rate and render timing. Seven mixer sections are individually timed.
Trace stage character: `p`. RAM cost: 94 B (logging builds only; zero in
release). The probe feeds the cycle-based budget system adopted in S094 P2 §21.

### Probe maxima arrays (S101 P1 S1)

`MIXER_PROBE_MAX` (default 0). When enabled, three 6-element `uint32_t`
arrays record per-slot maxima for mixer cycle counts: `probeSlotMax[6]`
(per-slot render), `probeSectionMax[7]` (per-section), and
`probeWidgetMax` (widget peak). Values are never cleared at runtime; they
accumulate the worst case seen since boot. Displayed on the Q-C9 diagnostic
screen (`MIXER_PROBE_MAX` builds only). The arrays add 94 B .bss in
probe builds (zero in release). S101 P1 used this to identify the
worst-case Scene (Bank 076 Scene 5, mixer 146.4k, widget 99 %).

### Generator build probe (S106 P8)

`DEV_MODE_LOGGING`-only feature. Uses `DWT_CYCCNT` around each type
`build()` call and each `gen_buildNow()` burst. Three trace records
emitted every `GEN_PROBE_WINDOW` (2,048) `gen_service()` passes (~4 s):
stage `p`, n = 26 (largest single build, cycles), 27 (largest
`gen_buildNow()`, cycles), 28 (builds in the window). RAM: 12 B (.bss,
row P). Consumer: `tools/diagnostic_tools/decode_devlogs.py` (`p`,
n 26..28). Affiliates: `AutosaveTrace.h`
`AUTOSAVE_TRACE_STAGE_CPU_PROBE`, `audioCodec_initCycleCounter()`.

### HardFault capture (S106 E3)

`DEV_MODE_LOGGING`-only capsule in backup SRAM (`0x40024000`). On a
HardFault, `HardFault_Handler` saves the stacked PC, LR, CFSR and
HFSR into a 16-byte capsule in backup SRAM, then resets. On the next
boot, `filesystem_devHardFaultCheck()` reads the capsule (if its magic
is valid and `RCC_CSR` shows a software reset), writes the fault record
to `/bootlog.bin`, and clears the magic. Backup SRAM is battery-backed
when VBAT is supplied; without VBAT it survives only a warm reset (the
same constraint as the IWDG capsule in SRAM2). RAM: 16 B of backup
SRAM (never zero-filled by startup), DEV_MODE_LOGGING-gated.

## Stall detection (`DEV_STALL_DETECTION`)

Eleven sites currently exist (S082 added the Bank child preview). Each follows the same shape: poll for
`op_phase` staying unchanged across a threshold count of ticks, then either
only record one `X` trace entry ("observe"), or additionally write a named
error code via `filesystem_makeNamedErrorCode()` and call
`filesystem_finish(FS_STATUS_ERROR)` ("abort"). `DEV_STALL_DETECTION` (default
1, `config.h`) compiles every detector, its statics, and its counter resets
out of the build entirely when set to 0 — useful for bench-testing a
genuinely slow card without a detector killing the operation mid-test. Build
delta when disabled: -840 bytes text, -56 bytes BSS.

| Site | State machine | Threshold | Named code | Behavior |
|---|---|---|---|---|
| Delete-slot resolver | `filesystem_deleteSlotDirectory_tick()` | 50,000 polls | `TDel`/`TOut` | Partial abort — cannot abort a native `deleteTree()` in progress; only the pre-delete scan phases can abort |
| Bank Save entry/metadata | `filesystem_saveBankDirectory_tick()` | 20,000 polls | `BkSt` | **Observe only (Session 057)** — see below |
| AutoSave parameter drain | `filesystem_autosaveParameterDrain_tick()` | 30,000 polls **with no phase change and no cursor progress** (S074) | `DrSt` | Abort; the writer retries after 5 s with the dirty mask restored |
| Kit Save | `filesystem_saveKitDirectory_tick()` | 20,000 polls | `KtSv` | Abort (added Session 057) |
| Scene Save | `filesystem_saveSceneDirectory_tick()` | 20,000 polls | `ScSv` | **Observe only (Session 057)** — see below |
| Kit Load | `filesystem_loadKitDirectory_tick()` | 20,000 polls | `KtLd` | Abort (added Session 057) |
| Scene Load | `filesystem_loadSceneDirectory_tick()` | 20,000 polls | `ScLd` | Abort (added Session 057) |
| Bank Load entry | `filesystem_loadBankDirectory_tick()` | 20,000 polls | `BkLd` | Abort (added Session 057) |
| Settings write | `filesystem_saveGlobals_tick()` | 30,000 polls | `StWr` | Abort (added Session 057) |
| MIDI Learn write (site 8, shared with Settings; the two writers never overlap) | `filesystem_saveMidiLearn_tick()` | 30,000 polls | `MlWr` | Abort (S083) |
| Flush Finish | `filesystem_flushFinish_tick()` | 50,000 polls | `Flsh` | Abort (added Session 057) — shared completion gate for every successful operation |
| Bank child preview (site 10, `AUTOSAVE_TRACE_PHASE_STALL_SITE_BANK_PREVIEW`) | `filesystem_scanBankScenes_tick()` | 20,000 polls | `BkPv` | Abort (S082 F4): closes the preview's directory/file handles, returns to root and finishes ERROR, so a wedged probe never holds the facade. Observer storage 5 B, DEV only. |
| HCNAMES (site 11, S090 P3) | `filesystem_residentNames_tick()` | 50,000 polls | `HNst` | Abort; four snapshot records (parts 0..3) |
| Runtime Load/Save watchdog (site 12, S090 P5) | `filesystem_loadSaveWatchdog()` | 12 s (TIM6) with no progress signature change | `W<op><phase>` | Abort in **every build** (not DEV-only); closes held handles, finishes ERROR; DEV logging writes the site-11 snapshot layout, part 2 with the open-handle count. 2 B. |

**The drain is progress-aware since S074; every other site is not.**

- **Why:** the old observer counted polls with an unchanged `op_phase` even
  while bytes were moving. A long but progressing phase could therefore be
  killed, and was: the S074 torn-record case read a 30,768-byte overlong
  tail one byte per poll (`AUTOSAVE.md`, "Resolved: a torn record stopped
  AutoSave").
- **How it works:** `filesystem_autosaveDrainStalled()` resets its count
  whenever the phase *or* a 16-bit progress word changes. The word is the
  modulo-65,536 sum of `op_bytes_done`, `op_item_offset`, `stream_offset`,
  `chunk_written`, `mask_bytes_read`, `payload_scan_offset` and
  `patch_count`. The observer fires once, on poll 30,001 without either
  changing.
- **Storage:** 5 B, the same as before (`u8` phase, `u16` count, `u16`
  progress instead of `u8` + `u32`), in `DEV_STALL_DETECTION` builds only.
- **What it still catches:** a wedged read, a removed card, or a close that
  is never accepted. For site 2 the `X` value's extra field carries
  `stream_offset / 16`.
- The other ten observers still use `filesystem_pollPhaseStall()`.
- **Uncounted ticks (S082 P2):** `filesystem_tickUncounted()` sets
  `fs_stall_poll_uncounted` (1 B, `DEV_STALL_DETECTION` only) for the
  duration of one extra tick; while it is set `filesystem_pollPhaseStall()`
  and `filesystem_autosaveDrainStalled()` neither count nor reset. The main
  loop uses those ticks only to service a background Bank load in idle time
  (both audio render slots full, at most 200 µs per pass), so the observers
  keep their one-poll-per-pass calibration. Passes that spend the window make
  the loop run fewer passes per second, so a real stall takes slightly longer
  to declare; it never fires falsely. SD driver timeouts are time-based and
  unaffected. The
  Bank-save and delete-slot observers share the old poll-count rule and could
  in principle kill a long progressing phase; no case is known.

The Scene Save and Scene Load detectors each cover both their standalone
root operation and the equivalent path delegated from Bank Save/Load
(entered via `op_bank_payload_active`), since the Bank container-level
detectors do not fire while a child is delegated.

**Why Bank Save entry and Scene Save are observe-only.** Both were originally
implemented as abort sites in the same Session 057 that added the other seven
(`S057_TESTING.md` §8.6.8/§8.8), then reverted specifically for these two
after hardware evidence showed `filesystem_finish(FS_STATUS_ERROR)` aborting
a phase that still owns a pending AsyncFATFS callback is not safe
cancellation — it releases the shared facade without draining that callback,
letting it later fire and overwrite the next operation's shared `op_file`
(observed: trace-flush bytes landed inside an orphaned Bank instrument file).
Bank Save's own container phases and the per-child Scene writer delegated
during a Bank Save are the two places this was directly observed. **The other
six new sites (`KtSv`, `KtLd`, `ScLd`, `BkLd`, `StWr`, `Flsh`) were not
reverted and still abort** — confirmed by reading current source, not merely
restated from `S057_BANK_STALL_FIX.md`, whose own implementation record names
only `BkSt`/`ScSv`. Whether `BkLd`/`ScLd` share the same corruption risk as
`BkSt`/`ScSv` (the observed evidence was specifically about a *write*
redirecting into the wrong file; a stalled *Load* only reads) was not
investigated. Treat the current split as a real, deliberate-but-unproven
asymmetry, not an oversight to silently "fix" by symmetry — see
`057_SESSION_HANDOFF_LOG.md` §15 item 1.

**`BkHd` — a permanent, un-gated exception, not in the table above.** A
handle-pool census hard-check remains live at the entry to every Bank Save
per-child cycle, calling `afatfs_countOpenHandles()` and aborting
(`filesystem_finish(FS_STATUS_ERROR)`, named code `BkHd` + handle count) if
the count is nonzero. Unlike every detector above, it is **not** gated by
`DEV_STALL_DETECTION`. It was added during the Session 057 Bank Save freeze
investigation to test (and, per the trace evidence, disprove) a
handle-exhaustion hypothesis; it is safe by construction — the phase it
guards is reached only after navigation has already closed its own handles
and before the delete scanner opens one, so no callback can be pending — and
in practice can never fire on correct code, since the count it checks is
provably always zero at that point. It now functions as a permanent,
zero-cost regression guard rather than an active diagnostic.

**`BkTo` — historical only, do not reintroduce.** A total-duration watchdog
(`op_bank_total_ticks` / `FS_BANK_TOTAL_TICK_LIMIT`, 300,000) existed briefly
within Session 057 and was fully removed before the session closed; it is not
present in current code. It counted `filesystem_tick()` foreground polls and
treated the count as an elapsed-millisecond budget, which is invalid — poll
rate is workload- and build-dependent (measured ~7,600/s on this build), so
the limit fired at a fixed ~39.5 seconds of wall time regardless of Bank
size, aborting otherwise-healthy operations mid-write. Any future
total-duration safeguard must use an actual wall-clock/tick16 time source,
never a call counter, and must not abort a phase that may still own a
pending callback (see the `BkSt`/`ScSv` reasoning above) without first
implementing real cancellation (draining callbacks, closing handles,
returning to root, syncing) — AsyncFATFS currently exposes no primitive for
that. `asavetrc.bin` captures made during the brief window this existed may
still contain `BkTo`/site-`BANK_ENTRY` records from that build; they do not
indicate a currently-reachable code path.

## Current duplicate-name limitation

The two current log writers do not implement a complete duplicate-safe
singleton proof. In particular, AsyncFATFS append/write modes include CREATE,
so a direct open after an ambiguous lookup or filesystem failure can create a
second FAT directory entry with the same visible name. Duplicate
`bootlog.bin` and `asavetrc.bin` entries have been observed during hardware
testing; the same error pattern previously affected `.hcnames`.

The rollback intentionally preserves this known limitation rather than
claiming the failed replacement is active. Until a separately reviewed repair
lands:

- preserve duplicate entries as evidence before a host filesystem expunges
  them;
- do not interpret a failed open callback as proof that the name is absent;
- do not create a numbered or alternate fallback filename;
- do not silently select, merge, delete, or overwrite one duplicate;
- do not report logger success when scan/open/write/close/flush failed.

A correct future singleton append must complete and successfully close a
case-insensitive root scan, distinguish zero/one/multiple matching entries,
open a unique existing file without CREATE, seek to EOF, and create the
canonical name only after zero matches are proven. Multiple matches and every
scan/open/type error must remain visible failures. That design must be proven
without making the diagnostic path capable of masking the original failure.

## Failed unified-log experiment: do not reapply

An uncommitted Session 046 experiment attempted to consolidate all logging to
`/devlog.bin` and add duplicate-safe append handling in the same change. The
hardware result was a boot timeout, no `devlog.bin`, and a partial 32,768-byte
`/.hcprms2`. The repository was reset to `c9807fa`.

Do not copy that patch or describe unified DEVLOG as current behavior. If log
consolidation is reconsidered, it must be separated from AutoSave CRC changes,
settings persistence, Bank Save pacing, Bank Load behavior, and `.hcprms`
boot-lock diagnostics. First reproduce and localize the `.hcprms` failure with
bounded milestones that can survive or be displayed when the SD path cannot
write. Any older diagnosis plan that names `/devlog.bin` as current authority
is stale and must not be implemented as written.

## Scheduling and failure rules

- Runtime producers copy fixed records to bounded RAM only; they do no FAT or
  SD work.
- `filesystem.c` remains the sole owner of diagnostic file handles.
- Normal trace flushing starts only while the facade is idle and yields to
  settings persistence and foreground work. It is deferred while an accepted
  Load/Save command is active; after that command has finalized it may append
  on a Load/Save page, whereas the AutoSave writer remains page-suppressed
  until exit.
- Logging must not add a blind sleep, busy wait, LCD wait, or arbitrary pacing
  interval to the operation being observed.
- A trace cursor advances only after write, close, and flush succeed.
- Function failures in Load/Save or AutoSave paths must not be converted into
  success to keep logging moving.
- The exceptional boot logger runs only after the observed boot operation has
  already failed; logging failure must not replace or hide that original
  operation and substep.
- Logging to the same SD card cannot be the sole evidence channel for an SD
  boot lock. Pair file logging with `DEV_MODE_DIAGNOSTIC` screen coordinates or
  another separately approved non-SD witness when diagnosing that class.

## Adding or supplementing diagnostics

Before adding instrumentation:

1. choose `DEV_MODE_DIAGNOSTIC` for screen output or `DEV_MODE_LOGGING` for
   file output; do not add another mode;
2. identify the exact unresolved function/substep and evidence the hook will
   provide;
3. keep producer work bounded and preserve the original return/error value;
4. identify any RAM growth and obtain SRAM sign-off;
5. route all file ownership through `filesystem.c`;
6. define when a record becomes durable and when its RAM slot is acknowledged;
7. make duplicate/ambiguous-name failures explicit rather than creating a
   fallback;
8. build with logging both on and off and prove the off image contains no
   logging-only storage or diagnostic file activity.

Do not log every main-loop or filesystem tick. Record transitions, bounded
milestones, and errors so observing SD pressure does not become the pressure.
Do not combine a diagnostic change with a behavioral fix unless the evidence
already identifies that fix and the two cannot be separated safely.

## PatternTrace stage codes (Session 067)

`PatternTrace.h` defines a separate set of single-letter stage codes for the
Pattern Stack Service's diagnostic trace, written to `/pattrc.bin`. These are
distinct from the AutoSaveTrace codes in `AutosaveTrace.h` above — they share
the single-letter convention but have different code-point values, different
owning files, and different semantic contexts. Some letters overlap
(e.g. `Q`, `F`, `X`) between the two trace systems; the containing trace file
determines interpretation.

| Code | Meaning |
|------|---------|
| `Q` | Queue event — enqueue, dequeue, or drop (FIFO full) |
| `C` | Compaction — Tier 2 block relocation cycle |
| `F` | Free/gap — block freed, gap state change |
| `R` | Relocation — live block moved during Tier 2 compaction |
| `M` | Mutation — pool-mutating operation applied |
| `G` | Gap scan — Tier 1 trailing-gap examination result |
| `X` | Service state change — handover, mode transition |
| `W` | Live-record drop (S081, `PAT_TRACE_STAGE_LIVEREC_DROP`): flags = cause (1 handover / target not open, 2 ownership, 3/4 refused write — the code uses 4 for every refused record or automation write, 5 step-boundary ring full), value = `track << 8 | step`. Emitted by `LiveRecord.c` (`liveRec_drop()`, which also counts `liveRec_drops[cause]`) and, for cause 5, by `seq_recRingPush()` in `sequencer.c` (`seq_recRingDrops`). Logging builds only. |

The authoritative full stage list (including `H`, `V`, `L`, `D`) is
`PATTERN_DYNAMIC_STACK.md` §12.16. `tools/decode_devlogs.py` does not decode
stage `W` yet (S081 open item).

These codes use the same 8-byte record format as AutoSaveTrace
(`stage:u8, flags:u8, tick16:u16, value:u32`, little-endian) but are emitted
by `PatternStackService.c` through `PatternTrace.h` macros, not through
`autosaveTrace_record()`.

## Validation

For the current baseline:

- preserve raw captures before inspection;
- parse `/bootlog.bin` as one eight-byte token, with the HCPRMS suffix only
  when that token is `ASENSURE` and the file is exactly 72 bytes;
- parse `/asavetrc.bin` only in eight-byte boundaries using the layout above;
- treat a non-multiple-of-eight trace size as partial/corrupt evidence;
- test logging-on and logging-off builds;
- confirm the logging-off image has no AutoSave trace ring symbol and performs
  no diagnostic file write;
- test absent, unique, case-variant, duplicate, scan-failure, open-failure, and
  power-interruption cases before declaring any future singleton repair done.

`tools/decode_devlogs.py` is the decoder for ordinary boot tokens, the
conditional `ASENSURE` capsule, and `/asavetrc.bin` records. Since S074:

- it decodes `V` bits 2..5 (`bank_mismatch=`, `cached=`, "overlong candidate
  rejected: …");
- it reads the `X` site from 4 bits and the native-delete flag from bit 4.
  Before S074 it used the pre-Session-057 3-bit layout, so sites 3..9 and
  native-delete records were misread;
- it names all eleven stall sites with their behaviour (abort or observe).

Known decoder gaps: it misreads `/pattrace.bin` as the AutoSave format, and
it labels boot-reader `Q` records "unknown producer" (cosmetic). It does not
decode AutoSave record payloads or replace the later, intentionally deferred
general development-log converter. Its `FS_INTERNAL_OPS` table is positional
and must exactly match `fs_internal_op_t` in `filesystem.c`; Session 064
closeout synchronized all 50 entries, including Pattern drain/HCNAMES/boot
operations and Pattern scans.
