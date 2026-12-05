# S108 — AutoSave under Morph / MIDI / menu sweeps: quiet-window debounce and audio-yielding SD burst

**Date:** 2026-12-05. **Branch:** `dev-ph8-generators`.

**Base:** the working tree with S108 P0 applied (HEAD `f77b2e83` plus the P0 edits). None of
the files this plan touches (`config.h`, `Autosave.c/.h`, `filesystem.c`) was changed by P0,
so every line number below is also valid at HEAD.

**Status:** plan and implementation schedule, **not applied**. No file in the tree was
changed.

**Request (user, 2026-12-05):** "we shouldn't be getting any underruns during just CC1 morph
sweeps, right? should we debounce the autosave dirty record drain? … and we need to make sure
that the debounce apply works for any MIDI or menu adjustment."

**Method:**
- **Code reading:** every claim about the code was read at the cited line.
- **Prototype:** the whole change (code only, without the comment blocks) was applied to a
  scratch copy of the current tree and built.
- **Measured against Q** (the S108 P0 image, byte-identical to
  `tools/dsp_test/baselines/s108p0/Q_lxr02.elf`):
  - flash, `.bss`;
  - all 178 gated DSP loops;
  - the 26 gated paths;
  - CrumpBit, Katran, Space;
  - the 15 interrupt handlers;
  - the render, MIDI-dispatch and mixer bodies.

  Figures marked *measured* come from that build.

**Rules that apply:**
- the S099 P3 trace rule §0: diagnostics never take priority over core work;
- the CPU ceiling (no per-sample DSP cost increase);
- the RAM sign-off rule;
- adjacent comment blocks, no schedule IDs in comments;
- the S093 edit rule: no step edits `MEMORY.md` or `knowledge_files/`.

---

## 0. Summary

| | |
|---|---|
| **The fault** | On a heavy Scene (render ≈ 88 % of each block), a CC1 Morph sweep gave **13 underruns in 2.3 min** (`SD_CARD_S108_3`). Every earlier session had 1–3. |
| **Cause** (§1) | Two existing AutoSave behaviours meet a dense stream of edits. (1) The parameter writer has **no quiet window**: it starts 1 s after the first edit and continues every 250 ms while anything is dirty, so a sweep keeps it draining back to back. (2) Each drain pass spends a fixed **1 ms of SD polling** that never looks at the audio queue, and that burst sits outside the 3 % background CPU budget. At 88 % render load, runs of 1 ms bursts empty the 2-slot audio queue. |
| **Not the cause** | The S108 P0 `-Os` change: the slow passes and their phases are the same in all three S108 sessions; only the density of drains differed. |
| **Fix A, debounce** | A quiet window for the **parameter (scalar) record**, as the Pattern drain already has. A drain starts only after **500 ms without an edit**, or **5 s** after the first edit of the epoch, whichever comes first. The edit time is stamped in the **two scalar dirty funnels** in `Autosave.c`, which every Scene, Kit, Instrument, Effect, Bank, source and generator change passes through, whatever its origin (menu, pots, encoder, MIDI CC / NRPN / Learn / program change, Morph, global Morph, loads). So the debounce applies to **any MIDI or menu adjustment** by construction (§2). |
| **Fix B, burst yield** | The 1 ms SD burst stops as soon as the audio queue has a free slot (`audioCodec_queueFreeSlots() != 0`), while audio runs. The SD work then uses only time the render does not need. Before audio starts (the boot settle) and while audio is suspended (sample install), the burst is unchanged. This covers every burst user: both AutoSave drains, Flush Finish, and the logging build's trace flushes. |
| **Cost** (measured) | Flash **+272 B** (693,876 → 694,148; headroom 59,516 B). `.bss` +4 B as linked (+8 B declared: two `uint32_t`). **0 DSP change:** 178 / 178 loops exact against Q; CrumpBit 183.6, Katran 379.9, Space unchanged; all 15 handlers and the render, MIDI-dispatch and mixer bodies identical. One path shorter: `HiHat_triggerVoice` 277 → 264. |
| **Behaviour change** | A single edit is still on the card about as soon as today (the 1 s writer interval already exceeds the 500 ms quiet window). A sweep or knob turn saves once, 500 ms after it ends, and every 5 s during a long one. On heavy Scenes a drain takes somewhat longer, because its SD work now waits for render slack. |
| **Not changed** | `settings.cfg` (Global values) already has a trailing 1 s debounce (`SETTINGS_AUTOWRITE_DEBOUNCE_MS`). The Pattern drain already has its 250 ms / 5 s window. Load/Save page suppression, the boot settle, the boot hold and the error re-arm are untouched. |
| **Decisions** | §6: D1 (500 ms / 5 s), D2 (yield for Flush Finish and trace flushes too), D3 (+8 B RAM). |

---

## 1. Code dive: what happens during a sweep

### 1.1 Producers: every edit marks the scalar record through two funnels

| Funnel | What sets it | Lines |
|---|---|---|
| `autosave_markPayloadOffsetDirty()` | every typed marker: `autosave_markSceneParameterDirty`, `…KitParameterDirty`, `…InstrumentNormal/MorphParameterDirty`, `…EffectParameterDirty`, `…BankFieldDirty`, `…SourceDirty`, `…WholeInstrumentDirty`, `…EffectDirty` (one bit per cell) | `Autosave.c:441` (calls at `:1993`, `:2013`, `:2034`, `:2095`, `:2122`, `:2145`, `:2223`, `:2335–2353`, `:2438`) |
| `autosave_maskPayloadRangeDirty()` | whole-Scene replacement (`autosave_markSceneWithoutPatternDirty()`, loads) | `Autosave.c:499` (call at `:2484`) |

- **Its own comment calls the per-cell funnel "the sole scalar dirty-production funnel"**
  (`Autosave.c:458–465`).
- **Who calls the typed markers:** `SceneData.c`'s setters (`:87`, `:119`, `:145`, `:843`,
  `:871`, `:978`, `:1346`, `:1402`), `presetManager.c` (10 sites) and `menu.c` (1).
- **The only other writers of scalar bits** are not user edits, and must not restart a quiet
  window:
  - `autosave_maskRestoreCaptured()` (`:2718`, a drain's error restore);
  - `autosave_maskMergeChunk()` (`:2539`, OR-merging the on-card winner's completeness bits).

**The MIDI paths into the funnels:**

| Source | Path |
|---|---|
| CC / NRPN | `midiControl_writeTarget()` → `menu_commitTargetEdit()` (`MidiControl.c:155`) |
| MIDI Learn | `midiLearn_applySource()` → `midiControl_writeTarget()` |
| CC1 global Morph | `menu_commitGlobalMorphFromMidi()` (`MidiControl.c:307`) |

All of these commit through the menu's cell commit and `SceneData` setters, as panel edits
do.

### 1.2 The scalar writer (`filesystem_autosaveWriterSchedule_tick()`, `filesystem.c:29132`)

- **Arming:** on the first dirty bit it arms with `due = now + AUTOSAVE_WRITER_INTERVAL_MS`
  (1,000 ms, `:29255–29267`).
- **Admission:** at `due` it starts `FS_INTERNAL_OP_AUTOSAVE_PARAMETER_DRAIN` (`:29299–29301`).
- **Re-arming:** after a drain that leaves bits dirty, it re-arms at
  `+AUTOSAVE_WRITER_CONTINUATION_INTERVAL_MS` (250 ms, `:28856–28858`).
- **There is no test of when the last edit happened.** During a sweep the record is copied
  again and again. Each drain copies the 34,768-byte record; S101 measured one drain at
  7.2–8.6 s at a 93 % load.
- **The Pattern drain already has the missing piece:** a 250 ms quiet window and a 5 s
  ceiling (`filesystem.c:29407–29418`, stamp `autosave_last_pattern_semantic_us`,
  `Autosave.c:228`, `:292`).

### 1.3 The SD burst (`filesystem_tick()`, `filesystem.c:30547–30557`)

- **What it does:** while a drain, Flush Finish or (logging) a trace flush owns the facade,
  `afatfs_poll()` repeats for `AUTOSAVE_DRAIN_POLL_BUDGET_US` (1,000 µs) per pass
  (`config.h:620`). It doesn't look at the audio queue.
- **It sits outside the CPU budget:** the 3 % background budget
  (`BACKGROUND_CPU_BUDGET_US_PER_MS_PLAYING`, `config.h:777`) charges only the drains' CPU
  slices. The `'H'` records show ≤ 10 ms a second charged.
- **What the trace shows:** in all three S108 sessions, the parameter drain's passes are
  1.0–1.4 ms ("SLOW" `'f'` records, phases 13 / 56 / 24), 90–170 of them per 1.5 s window.
- **When the queue is full:** the main loop renders immediately before `filesystem_tick()`
  (`main.c:1787–1790`), so the queue is full when the burst starts. The next slot frees
  within 2.18 ms. With the render at 88 %, only ≈ 0.26 ms of each 2.18 ms is free.

### 1.4 The evidence (`SD_CARD_S108_3`, the CC1 sweep)

| | Menu session | Kit Save session | CC1 sweep |
|---|---|---|---|
| Minutes | 5.0 | 8.2 | 2.3 |
| Underruns | 4 | 3 | **13** |
| Trace records dropped | 664 | 2,403 | 27,453 |

- **Where the sweep's underruns fall:**
  - 8 inside trace flushes (logging work that takes the burst while a save is pending);
  - 4 inside parameter drains;
  - 1 at boot (every boot has one).
- **What the sweep windows look like:**
  - mixer average 136.5k–139.6k cycles a block (≈ 88 %);
  - main-loop gap 17–28 ms in drain windows, ≈ 4 ms in quiet ones.

---

## 2. The design

### 2.1 Fix A: a scalar quiet window that every edit feeds

**Stamp (`Autosave.c`):** `autosave_last_scalar_mutation_us = timebase_tim2Now() | 1u` in
both funnels, at the point where each already clears the boot hold, i.e. only for marks that
passed the tracking and range guards.
- **`| 1u`** keeps 0 meaning "never".
- **Cost:** one TIM2 read and a 32-bit store per accepted mark. That store is atomic on the
  M7, so marks reached from TIM3 context are safe.
- **Reset** in `autosave_discardDirtyMask()`, with the Pattern stamp.

**Epoch (`filesystem.c`):** `fs_scalar_first_dirty_us`.
- **Set** at the writer's 0 → 1 arm edge (the first edit after a clean state).
- **Cleared** when a drain is admitted.
- **Re-set** on the next scheduler pass when it is 0: the continuation after a drain, an
  error re-arm, or a settle.

**Gate:** after the existing due test and before `filesystem_start()`, a drain is admitted
only if

```
now − first_dirty ≥ AUTOSAVE_SCALAR_MAX_LATENCY_MS   (5,000 ms)
or  now − last_scalar_mutation ≥ AUTOSAVE_SCALAR_QUIET_WINDOW_MS   (500 ms)
```

This has the same form, and the same wrap-safe `timebase_tim2Delta()`, as the Pattern drain's
gate. The existing interval, continuation, Load/Save page guard, boot hold and error re-arm
are unchanged and still apply first.

**The boot settle** (`filesystem_settleMakeDue()`) back-dates the epoch past the ceiling,
exactly as it already does for the Pattern drain. Before audio there is nothing to wait out.

**Results:**

| Case | When the drain starts | Change from today |
|---|---|---|
| One edit | 1 s after it (the interval; the edit is > 500 ms old by then) | none |
| A burst of edits under 5 s | 500 ms after the last one | once instead of repeatedly |
| A continuous sweep | every 5 s (the ceiling), then once 500 ms after it ends | instead of back to back |
| Recovery owed with no user edit (stamp 0) | as today | none |
| Edits during a running drain | their bits wait for a quiet 500 ms, or 5 s from the next epoch | |
| The drain's error restore or merge | does not restamp | none |

### 2.2 Fix B: the burst yields to audio

**Inside the burst loop:**

```c
if (yield_to_audio && audioCodec_queueFreeSlots() != 0u)
    break;
```

with `yield_to_audio = audioCodec_isInitialized() && !audioCodec_isSuspended()`, evaluated
once per burst.

**What still runs:**
- the pass's first poll (one, or four in fast-drain mode), so the drain always progresses;
- the operation's own `_tick()`.

**What it changes:** the burst now uses only the time the queue is full, i.e. render slack.
- When a slot frees, the burst ends and the main loop gets back to `audio_check_and_render()`
  after the pass's own work.
- With the queue full at the start of the burst and a slot freeing every 2.18 ms at a random
  phase, the burst still averages about 0.77 ms of its 1 ms *(est.)*. Drains slow modestly;
  step 2 measures it.

**Who it applies to:** every burst user: the scalar and Pattern drains, Flush Finish, and
(logging) the trace flushes.

### 2.3 Residual risk

After the burst ends, the pass's own work still runs (CRC ≤ 512 B ≈ 70 µs, mask scan,
parameter reads: ≈ 0.15–0.4 ms by the `'f'` records). That is the same kind of foreground
time as any other main-loop service, and it is what drains cost before S099 P3 added the
burst.

If step 2 still shows underruns inside drain windows on the heavy Scene, the next lever is to
skip the drain's `_tick()` for a pass when the burst ended on a free slot. That is not
scheduled here, because it would also slow Load/Save's Flush Finish.

---

## 3. The changes

Line numbers are for the current tree. Within a file, apply the edits **from the bottom up**.
The code of C1–C15 is exactly what was built and measured; the comments are added text.

### 3.1 `config.h`

#### C1 — **add** after line 758 (`#define AUTOSAVE_PATTERN_MAX_LATENCY_MS  5000u`)

```c

/*
 * Scalar (parameter record) AutoSave quiet window and ceiling (S108).
 *
 * What: QUIET_WINDOW_MS is the silence required after the latest accepted
 * scalar edit before the parameter writer may start a drain; MAX_LATENCY_MS
 * is the ceiling from the first edit of the epoch, after which a drain starts
 * even while edits continue. Both are tested after the writer's own interval
 * (AUTOSAVE_WRITER_INTERVAL_MS / _CONTINUATION_INTERVAL_MS) has come due.
 * Why: a Morph, MIDI or knob sweep edits a saved value many times a second.
 * Without a quiet window the writer copied the 34,768-byte record back to back
 * for the whole sweep; on a heavy Scene those drains starved the render (13
 * underruns in a 2.3-minute CC1 sweep, SD_CARD_S108_3). With it, a sweep saves
 * once, 500 ms after it ends, and every 5 s while it lasts. One edit is saved
 * as before (the 1 s interval already exceeds the window).
 * Inputs: autosave_lastScalarMutationUs() (stamped by both scalar dirty
 * funnels, so every menu, MIDI, Morph or load edit counts), TIM2.
 * Outputs: parameter-drain admission only. No RAM (compile time).
 * Affiliates: filesystem_autosaveWriterSchedule_tick(),
 * filesystem_settleMakeDue(), AUTOSAVE_PATTERN_* (the Pattern drain's twin).
 */
#define AUTOSAVE_SCALAR_QUIET_WINDOW_MS  500u
#define AUTOSAVE_SCALAR_MAX_LATENCY_MS  5000u
```

#### C2 — **add** after line 620 (`#define AUTOSAVE_DRAIN_POLL_BUDGET_US 1000u`)

```c
/*
 * S108: the burst yields to audio. While audio runs (initialised, not
 * suspended), filesystem_tick() ends the burst as soon as the audio queue has
 * a free slot, so SD polling uses only time the render does not need; the
 * pass's first poll still runs. Before audio (the boot settle) and while audio
 * is suspended (sample install) the full budget applies as before. Why: the
 * burst is outside the background CPU budget, and at an 88 % render load a run
 * of 1 ms bursts emptied the 2-slot queue during a Morph sweep.
 */
```

#### C3 — **add** after line 599 (`#define AUTOSAVE_WRITER_INTERVAL_MS 1000u`)

```c
/* S108: after this interval comes due, a drain also waits for the scalar quiet
 * window (AUTOSAVE_SCALAR_QUIET_WINDOW_MS, at most AUTOSAVE_SCALAR_MAX_LATENCY_MS
 * from the epoch's first edit). */
```

### 3.2 `Core/Bank/Scene/Autosave.h`

#### C4 — **add** after line 726 (`uint32_t autosave_lastPatternSemanticUs(void);`)

```c

/*
 * Read the latest accepted scalar (parameter record) mutation timestamp (S108).
 *
 * What: the TIM2 microsecond value (| 1, never 0 once set) stamped by the
 * latest mark accepted by either scalar dirty funnel
 * (autosave_markPayloadOffsetDirty(), autosave_maskPayloadRangeDirty()), or 0
 * before any mark and after autosave_discardDirtyMask(). Why: filesystem.c's
 * parameter writer waits for AUTOSAVE_SCALAR_QUIET_WINDOW_MS of silence, and
 * every Scene / Kit / Instrument / Effect / Bank / source edit, whatever its
 * origin (menu, MIDI, Morph, load), passes one of the two funnels.
 * Affiliate: filesystem_autosaveWriterSchedule_tick().
 */
uint32_t autosave_lastScalarMutationUs(void);
```

### 3.3 `Core/Bank/Scene/Autosave.c`

#### C5 — **add** after line 1936 (`autosave_last_pattern_semantic_us = 0u;` in `autosave_discardDirtyMask()`)

```c
    /* S108: the scalar quiet-window stamp goes with its dirty record. */
    autosave_last_scalar_mutation_us = 0u;
```

#### C6 — **add** after line 535 (`autosave_boot_hold = 0u;` in `autosave_maskPayloadRangeDirty()`)

```c
    /*
     * S108: an accepted range mark (a Scene or Bank replaced by a load) is an
     * edit for the scalar quiet window too; the parameter writer waits for
     * AUTOSAVE_SCALAR_QUIET_WINDOW_MS after the latest one. | 1 keeps 0
     * meaning "never".
     */
    autosave_last_scalar_mutation_us = timebase_tim2Now() | 1u;
```

#### C7 — **add** after line 457 (`autosave_boot_hold = 0u;` in `autosave_markPayloadOffsetDirty()`)

```c
    /*
     * S108: stamp the scalar quiet window. Every accepted per-cell mark reaches
     * here: menu and pot edits, MIDI CC / NRPN / Learn / program change, Morph
     * and global Morph, generator and source changes, all through the typed
     * markers above. A re-mark of an already dirty cell still restamps (a sweep
     * keeps the window open). The drain's error restore and the winner merge
     * use autosave_maskByteOr() directly and do not restamp. One TIM2 read and
     * one aligned 32-bit store: atomic when a mark comes from TIM3 context.
     */
    autosave_last_scalar_mutation_us = timebase_tim2Now() | 1u;
```

#### C8 — **add** after line 347 (the closing `}` of `autosave_lastPatternSemanticUs()`)

```c

/* Contract in Autosave.h (S108). */
uint32_t autosave_lastScalarMutationUs(void)
{
    return autosave_last_scalar_mutation_us;
}
```

#### C9 — **add** after line 228 (`static volatile uint32_t autosave_last_pattern_semantic_us;`)

```c

/*
 * TIM2 timestamp of the latest accepted scalar mutation (S108).
 *
 * What: stamped by both scalar dirty funnels for every mark that passed their
 * tracking/range guards (| 1, so 0 means "never"); read through
 * autosave_lastScalarMutationUs(). Why: the parameter writer's quiet window
 * (AUTOSAVE_SCALAR_QUIET_WINDOW_MS) must see every edit, whatever its source,
 * and the two funnels are the only user-edit producers of scalar bits.
 * Lifetime: static SRAM1 .bss, reset by autosave_discardDirtyMask().
 * RAM: 4 bytes (S108 sign-off). Affiliate:
 * filesystem_autosaveWriterSchedule_tick().
 */
static volatile uint32_t autosave_last_scalar_mutation_us;
```

### 3.4 `Core/Hardware/SD/filesystem.c`

#### C10 — **add** after line 31844 (`fs_autosave_next_due_tick = now;` in `filesystem_settleMakeDue()`)

```c
        /*
         * S108: back-date the scalar quiet window's epoch past its ceiling (the
         * Pattern drain's rule below), so the settle admits the drain at once:
         * before audio there is no editing to wait out. | 1 keeps it nonzero.
         */
        fs_scalar_first_dirty_us =
            (uint32_t)(now_us - (uint32_t)AUTOSAVE_SCALAR_MAX_LATENCY_MS * 1000u - 1u) | 1u;
```

#### C11 — `filesystem.c:30547–30557`, **modify** (the burst loop)

Old:
```c
        if (status == FS_STATUS_BUSY && filesystem_drainPollEligible()) {
            const uint32_t poll_start_us = timebase_tim2Now();

            while (timebase_tim2Delta(timebase_tim2Now(), poll_start_us) <
                   AUTOSAVE_DRAIN_POLL_BUDGET_US) {
                if (current_op == FS_INTERNAL_OP_FLUSH_FINISH &&
                    afatfs_isFlushed())
                    break;
                afatfs_poll();
            }
        }
```
New:
```c
        if (status == FS_STATUS_BUSY && filesystem_drainPollEligible()) {
            const uint32_t poll_start_us = timebase_tim2Now();
            /*
             * S108: the burst yields to audio. What: while audio runs
             * (initialised and not suspended), the burst ends as soon as the
             * audio queue has a free slot; the pass's first poll above still
             * ran, so the operation keeps moving. Before audio (the boot
             * settle) and while audio is suspended (sample install) the full
             * budget applies. Why: the burst is outside the background CPU
             * budget; at an 88 % render load a run of 1 ms bursts emptied the
             * 2-slot queue during a Morph sweep (SD_CARD_S108_3). The main loop
             * renders just before this call, so the queue is full when the
             * burst starts and the burst keeps the render's slack, not its
             * time. Applies to every burst user: both AutoSave drains, Flush
             * Finish and the trace flushes.
             */
            const uint8_t yield_to_audio = (uint8_t)(audioCodec_isInitialized() &&
                                                     !audioCodec_isSuspended());

            while (timebase_tim2Delta(timebase_tim2Now(), poll_start_us) <
                   AUTOSAVE_DRAIN_POLL_BUDGET_US) {
                if (current_op == FS_INTERNAL_OP_FLUSH_FINISH &&
                    afatfs_isFlushed())
                    break;
                if (yield_to_audio && audioCodec_queueFreeSlots() != 0u)
                    break;
                afatfs_poll();
            }
        }
```
(`AudioCodecManager.h` is already included, `filesystem.c:90`.)

#### C12 — **add** after line 29336 (`autosaveTrace_record(AUTOSAVE_TRACE_STAGE_ADMITTED, 0u, 0u);`)

```c
        /*
         * S108: this admission ends the scalar quiet-window epoch. Edits made
         * while the drain runs start the next one on the next scheduler pass,
         * so their bits wait for a quiet window or the ceiling again.
         */
        fs_scalar_first_dirty_us = 0u;
```

#### C13 — **add** after line 29300 (the `return;` of the due test, before `if (filesystem_start(FS_INTERNAL_OP_AUTOSAVE_PARAMETER_DRAIN,`)

```c
    /*
     * The scalar quiet window (S108).
     *
     * What: once the interval is due, admit the drain only when the latest
     * accepted scalar edit is AUTOSAVE_SCALAR_QUIET_WINDOW_MS old, or the
     * epoch's first edit is AUTOSAVE_SCALAR_MAX_LATENCY_MS old (the ceiling).
     * An epoch left at 0 (after an admission, an error re-arm or a
     * continuation) starts here. A stamp of 0 (recovery owed, no user edit)
     * counts as quiet. Why: a sweep of any saved value (Morph, MIDI CC / NRPN /
     * Learn, pots, encoder) must not keep the writer draining back to back;
     * every such edit stamps autosave_lastScalarMutationUs() in one of the two
     * scalar funnels. Same form and wrap-safe arithmetic as the Pattern drain's
     * gate (filesystem_autosavePatternDrainSchedule_tick()).
     * Inputs: fs_scalar_first_dirty_us, autosave_lastScalarMutationUs(), TIM2.
     * Outputs: admission only; the due tick is not moved, so this test simply
     * repeats on later passes.
     */
    {
        const uint32_t now_us = timebase_tim2Now();

        if (fs_scalar_first_dirty_us == 0u)
            fs_scalar_first_dirty_us = now_us | 1u;
        if (timebase_tim2Delta(now_us, fs_scalar_first_dirty_us) <
                (uint32_t)AUTOSAVE_SCALAR_MAX_LATENCY_MS * 1000u &&
            timebase_tim2Delta(now_us, autosave_lastScalarMutationUs()) <
                (uint32_t)AUTOSAVE_SCALAR_QUIET_WINDOW_MS * 1000u)
            return;
    }
```

#### C14 — **add** after line 29258 (`fs_autosave_writer_armed = 1u;` in the arm branch)

```c
        /* S108: the first edit after a clean state opens the scalar
         * quiet-window epoch (its ceiling runs from here). */
        fs_scalar_first_dirty_us = timebase_tim2Now() | 1u;
```

#### C15 — **add** after line 2230 (`static uint8_t fs_pattern_scene_cursor;`)

```c

/*
 * The scalar quiet window's epoch (S108).
 *
 * What: TIM2 time of the first edit of the current parameter-record epoch
 * (| 1; 0 = no epoch). Set at the writer's arm edge, or on the first gated
 * pass when 0; cleared at drain admission; back-dated by the boot settle.
 * Why: AUTOSAVE_SCALAR_MAX_LATENCY_MS runs from it, so a continuous sweep
 * still saves every 5 s. RAM: 4 bytes SRAM1 (S108 sign-off).
 * Affiliates: filesystem_autosaveWriterSchedule_tick(),
 * filesystem_settleMakeDue(), autosave_lastScalarMutationUs().
 */
static uint32_t fs_scalar_first_dirty_us;
```

**Nothing else changes:** no trace record is added, no decoder change, no Makefile change.
The existing `'S'` (SCHEDULED), `'A'` (ADMITTED), `'D'` (DIRTY) and `'f'` records are enough
to verify both fixes (§4).

---

## 4. Implementation schedule

| Step | Work | Gate (expected, measured on the prototype) |
|---|---|---|
| **0** | Take a Q-based gate snapshot: `make -C tools/dsp_test ui_os_snapshot FW_ELF=baselines/s108p0/Q_lxr02.elf UIOSBASE=baselines/s108p0/ui_os_q`. | `loops.txt` (178 loops, 87 symbols) and `paths.txt` (26 lines) under `baselines/s108p0/ui_os_q/`. |
| **1** | Apply **C1–C15** (bottom-up per file). `make all && make img`. Then `make -C tools/dsp_test ui_os_check UIOSBASE=baselines/s108p0/ui_os_q`, `crumpbit_cpu_check`, `katran_cpu_check`, `space_cpu_check`, `python3 tools/diagnostic_tools/link_budget.py arm-none-eabi-nm build/lxr02.elf`. | Flash **694,148 / 753,664**, headroom 59,516. `.bss` 428,008. Build warnings unchanged. Loops: `178 baseline loops, 178 exact, 0 renamed, 0 missing`. Paths: exactly one line, `HiHat_triggerVoice` 277 → 264. CrumpBit worst 183.6, feed 203.6. Katran 379.9. Space `dly` 234.5, `rvb` 189.5, `ech` 205.5. |
| **2** | Device: the two short tests in §4.1, on the heavy Scene used for `SD_CARD_S108_3`. | §4.1 |

### 4.1 Device tests (step 2)

Delete `asavetrc.bin` from the card first, so the log holds this session only.

1. **Sweep.** Playing, send CC1 sweeps on several channels for about a minute. Then do the
   same with an endless pot on a Morph cell, and the same with a Learned CC if you like.
   - **Pass:** no underrun after the boot one, and nothing heard.
   - **In the log I'll check:**
     - drains (`'A'` records) come about every 5 s during the sweep and once after it,
       not back to back;
     - where the `'D'` records survive, each `'A'` follows the last `'D'` by ≥ 500 ms. A
       sweep can overflow the ring, so missing `'D'` records are expected.
2. **Durability.** Change one value from the menu, wait 5 s, power off, power on.
   - **Pass:** the value is kept.
   - Do it once on a light Scene. On the heavy Scene allow about 10 s, since drains there
     take longer by design.

---

## 5. What this does not do

- **Diagnostic load stays:** it does not shorten the logging build's `'D'` record flood. One
  record per accepted mark filled the 2,048-record ring and dropped 27,453 records during the
  sweep. That is diagnostic load only (a release build has no trace), and the trace flushes
  it causes now yield to audio like every other burst.
- **The Pattern drain's window is unchanged** (250 ms / 5 s).
- **`settings.cfg` is unchanged** (trailing 1 s).
- **Load/Save is untouched:** its own operations do not use the parameter writer.

---

## 6. Decisions

| # | Question | Recommendation |
|---|---|---|
| D1 | Quiet window 500 ms and ceiling 5,000 ms for the parameter record (the Pattern drain uses 250 ms / 5,000 ms). Longer quiet means fewer saves during gestures; the ceiling bounds the loss on power-off during a long sweep. | 500 ms / 5,000 ms |
| D2 | The burst yields for **every** burst user (both drains, Flush Finish, trace flushes), not only the parameter drain. Flush Finish closes every Load/Save operation, so Load/Save finishes slightly later on a heavy Scene. | yes, all |
| D3 | RAM: +4 B `Autosave.c` (`autosave_last_scalar_mutation_us`) and +4 B `filesystem.c` (`fs_scalar_first_dirty_us`), SRAM1 `.bss`, both always present (not logging-only). Measured `.bss` +4 B after alignment. | approve |

---

## 7. Statements this makes out of date (for you)

- **`knowledge_files/specification_reference/AUTOSAVE.md`**, where it describes:
  - the writer's 1 s interval and 250 ms continuation (add the quiet window and ceiling);
  - `AUTOSAVE_DRAIN_POLL_BUDGET_US` (the burst now yields to audio).
- **`MEMORY.md`, Storage / Filesystem:** an AutoSave line, if you want the quiet window and
  the yielding burst recorded beside "Load/Save drops AutoSave (S090 P2)".
- **The source comments** that describe the old behaviour are updated by C2 and C3 in
  `config.h`.
