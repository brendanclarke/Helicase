# S108 P1 — Implementation log: AutoSave quiet-window debounce and audio-yielding SD burst

**Date:** 2026-12-05. **Branch:** `dev-ph8-generators`.

**Plan:** `S108_P1_MORPH_MIDI_BURST_AUTOSAVE_FIX.md` (C1–C15, schedule §4).

**Base in the tree:** HEAD `f77b2e83` plus the uncommitted S108 P0 edits. The current build
before this work was byte-identical to Q
(`tools/dsp_test/baselines/s108p0/Q_lxr02.bin`).

**Status:**
- applied in the tree; steps 0 and 1 done; every measured gate equals the plan's expected
  figure;
- step 2 (device, `SD_CARD_S108_4`) done: underruns fixed, AutoSave durable. It exposed a
  bug in the quiet window (§8), **fixed 2026-12-05 (step 1b)**; a short re-check on the
  device is pending (§8.5);
- nothing committed (commits are yours).

**Scope:** only the four files the plan names (`config.h`, `Core/Bank/Scene/Autosave.c`,
`Core/Bank/Scene/Autosave.h`, `Core/Hardware/SD/filesystem.c`), +175 lines in all (+163 at
step 1, +12 with the step 1b fix, almost all comment), and the
gate records under `tools/dsp_test/baselines/s108p1/`. No `MEMORY.md` or `knowledge_files/`
edit (S093 rule).

---

## 1. Decisions taken

The plan's recommendations were taken as written; the request was "implement".

| # | Decision | As built |
|---|---|---|
| D1 | Parameter-record quiet window and ceiling | `AUTOSAVE_SCALAR_QUIET_WINDOW_MS 500u`, `AUTOSAVE_SCALAR_MAX_LATENCY_MS 5000u` |
| D2 | Which burst users yield to audio | all of them: the scalar and Pattern AutoSave drains, Flush Finish, and the two trace flushes (logging builds) |
| D3 | RAM | +4 B `autosave_last_scalar_mutation_us` (`Autosave.c`), +4 B `fs_scalar_first_dirty_us` (`filesystem.c`), SRAM1 `.bss`, in every build. Linked `.bss` 428,004 → 428,008 (+4 after alignment). |

---

## 2. Changes as landed

The edits were applied bottom-up within each file, with the plan's anchor lines checked
first: all matched at HEAD (none of the four files had changed since). Line numbers below
are **after** the change, including the step 1b fix (§8). Every change carries its own
comment block, quoted in full in the plan §3, and none cites a schedule or decision ID. The
step 1b fix changed the stamp and epoch expressions from the plan's `t | 1u` to
`(t - 1u) | 1u` and extended four comments (§8.3).

### 2.1 `config.h`

| ID | Line(s) now | Action | What |
|---|---|---|---|
| C3 | 600–602 | add (comment) | after `#define AUTOSAVE_WRITER_INTERVAL_MS 1000u` (599): after this interval comes due, a drain also waits for the scalar quiet window |
| C2 | 624–632 | add (comment) | after `#define AUTOSAVE_DRAIN_POLL_BUDGET_US 1000u` (623): the burst yields to audio while audio runs; full budget before audio and while suspended |
| C1 | 771–793 | add | comment block, then `AUTOSAVE_SCALAR_QUIET_WINDOW_MS 500u` (792) and `AUTOSAVE_SCALAR_MAX_LATENCY_MS 5000u` (793), after the Pattern drain's pair |

### 2.2 `Core/Bank/Scene/Autosave.h`

| ID | Line(s) now | Action | What |
|---|---|---|---|
| C4 | 728–741 | add | the contract comment and the prototype `uint32_t autosave_lastScalarMutationUs(void);` (741), after `autosave_lastPatternSemanticUs()` |

### 2.3 `Core/Bank/Scene/Autosave.c`

| ID | Line(s) now | Action | What |
|---|---|---|---|
| C9 | 230–243 | add | comment block and `static volatile uint32_t autosave_last_scalar_mutation_us;` (243), after the Pattern stamp |
| C8 | 364–369 | add | `autosave_lastScalarMutationUs()` (contract in `Autosave.h`) |
| C7 | 479–491 | add | in `autosave_markPayloadOffsetDirty()`, after the boot-hold release: comment, then `autosave_last_scalar_mutation_us = (timebase_tim2Now() - 1u) \| 1u;` (491) |
| C6 | 570–576 | add | in `autosave_maskPayloadRangeDirty()`, after its boot-hold release: comment, then the same stamp (576) |
| C5 | 1978–1979 | add | in `autosave_discardDirtyMask()`: reset the stamp with the Pattern stamp |

`timebase.h` was already included (`Autosave.c:23`).

### 2.4 `Core/Hardware/SD/filesystem.c`

| ID | Line(s) now | Action | What |
|---|---|---|---|
| C15 | 2232–2245 | add | comment block and `static uint32_t fs_scalar_first_dirty_us;` (2244), after `fs_pattern_scene_cursor` |
| C14 | 29273–29276 | add | at the writer's 0 → 1 arm edge: the epoch opens (`(timebase_tim2Now() - 1u) \| 1u`, 29276) |
| C13 | 29319–29351 | add | the quiet-window gate, after the existing due test and before `filesystem_start(FS_INTERNAL_OP_AUTOSAVE_PARAMETER_DRAIN, …)`; a 0 epoch opens as `(now_us - 1u) \| 1u` (29345) |
| C12 | 29388–29393 | add | after the `ADMITTED` trace record: the epoch closes (`= 0u`, 29393) |
| C11 | 30606–30629 | modify | the burst loop: comment block; `yield_to_audio = audioCodec_isInitialized() && !audioCodec_isSuspended()` (30620); `if (yield_to_audio && audioCodec_queueFreeSlots() != 0u) break;` (30628) before each extra poll |
| C10 | 31920–31926 | add | in `filesystem_settleMakeDue()`'s scalar branch: back-date the epoch past the ceiling |

`AudioCodecManager.h` and `timebase.h` were already included (`filesystem.c:88`, `:90`).

### 2.5 Not changed (as planned)

- trace records, the decoder, the Makefiles;
- the Pattern drain's window, `settings.cfg`'s debounce, the Load/Save page guard;
- the boot hold and the error re-arm.

---

## 3. Gates

### 3.1 Step 0: reference = Q

`tools/dsp_test/baselines/s108p1/step0_q.txt`; snapshot in
`tools/dsp_test/baselines/s108p0/ui_os_q/`.

- `make -C tools/dsp_test ui_os_snapshot FW_ELF=baselines/s108p0/Q_lxr02.elf
  UIOSBASE=baselines/s108p0/ui_os_q` gave 178 loops in 87 symbols and 26 path lines.
- Q: flash 693,876 / 753,664 (headroom 59,788); `.bss` 428,004.
- Q: CrumpBit worst 183.6, feed 203.6; Katran 379.9; Space `dly` 234.5, `rvb` 189.5,
  `ech` 205.5.

### 3.2 Step 1: C1–C15 applied

`tools/dsp_test/baselines/s108p1/step1_fix.txt`.

| Gate | Plan's expected | Measured | |
|---|---|---|---|
| `make all`, `make img` | builds | exit 0 / 0 | ✓ |
| Identity with the plan's prototype | — | the tree image is **byte-identical** to the scratch prototype the plan measured (the comment blocks change no code) | ✓ |
| Flash (`link_budget.py`) | 694,148, headroom 59,516 | **694,148 / 753,664, headroom 59,516**; ITCM 15,424 | ✓ |
| `.bss` | 428,008 | **428,008** (text 693,688, data 460) | ✓ |
| Build warnings | unchanged | no new warning (the incremental build only lists warnings of recompiled files, so some old ones are absent; none added) | ✓ |
| `ui_os_check` against Q, loops | 178 exact | **`178 baseline loops, 178 exact, 0 renamed, 0 missing`** | ✓ |
| `ui_os_check` against Q, paths | only `HiHat_triggerVoice` 277 → 264 | **exactly that line** | ✓ |
| `crumpbit_cpu_check` | 183.6 / 203.6 | **worst 183.6 ≤ 184, feed 203.6 ≤ 204**; every sub-type equal to Q | ✓ |
| `katran_cpu.py` | 379.9 | **379.9** | ✓ |
| `space_cpu_check` | 234.5 / 189.5 / 205.5 | **equal to Q** | ✓ |
| `elf_p4_check` (standing) | — | **84 / 84 exact; hot loops 37 equal, 0 grew** | ✓ |
| `elf_s099_check` (standing) | — | **16 / 16 exact** | ✓ |
| Interrupt handlers, render, MIDI dispatch, mixer bodies | identical to Q | identical (measured on the prototype, and the tree image is byte-identical to it) | ✓ |
| Host `scene_gen` (extracts `Autosave.c`) | pass | **SG-1..3, SG-5..7 pass; break caught** | ✓ |
| Host `storage_family` (extracts `Autosave.c`, `filesystem.c`) | pass | **pass; three breaks caught** | ✓ |

### 3.3 Images

| File | What |
|---|---|
| `build/LXRV2_lxr02.img` | **now the step 1b build (R2), for the card** |
| `tools/dsp_test/baselines/s108p1/R_LXRV2_lxr02.img` | R: the step 1 image, which `SD_CARD_S108_4` ran |
| `tools/dsp_test/baselines/s108p1/R_lxr02.elf` | its ELF |
| `tools/dsp_test/baselines/s108p1/R2_LXRV2_lxr02.img` | R2: the step 1b image (694,188 B, SHA-256 `caaa3832…8ead0d9`), kept |
| `tools/dsp_test/baselines/s108p1/R2_lxr02.elf` | its ELF |

Both images still contain the S108 P0 TIM3 probe (logging build), which the device tests
use.

---

## 4. Implementation notes

- **Order of checks in the writer:** the gate (C13) sits after the existing due test, so the
  existing checks run first and in the same order. Those are the interval and continuation,
  the Load/Save page guard (including its `'W'` witness and the 250 ms re-arm on leaving the
  page), the boot hold, card readiness and the clean-state early return. The gate never
  moves `fs_autosave_next_due_tick`. While edits continue it just returns, and repeats on
  later passes.
- **Epoch life cycle:**
  - opened at the arm edge (C14);
  - closed at admission (C12);
  - reopened by the gate itself whenever it finds 0, which covers the continuation after a
    drain (`filesystem.c:28869–28870`) and the error re-arm (`:28920–28921`), both of which set
    `armed = 1` without passing the arm edge;
  - back-dated by the boot settle (C10).
- **Recovery owed with no user edit:** the stamp is 0, so `timebase_tim2Delta(now, 0)` is
  the time since boot, far above 500 ms. The drain is not delayed.
- **Stamp coverage:**
  - the per-cell funnel restamps even when the bit was already dirty, so a sweep keeps the
    window open;
  - the range funnel stamps on every accepted call, including one that added no fresh bit;
  - rejected marks (tracking off, out of range) return before the stamp;
  - `autosave_maskRestoreCaptured()` and `autosave_maskMergeChunk()` set bits through
    `autosave_maskByteOr()` and do not stamp, as planned.
- **Concurrency:** marks can arrive from TIM3 context. The stamp is a single aligned 32-bit
  store of a `volatile`, read once per scheduler pass in the main loop: no tearing, and no
  critical section needed.
- **TIM2 wrap** (every ≈ 71.6 min): same arithmetic as the Pattern drain. A stamp more than
  one wrap old could alias as recent and delay one drain by at most 500 ms. This is
  accepted, as for the Pattern drain.
- **Burst yield:**
  - `yield_to_audio` is evaluated once per burst. The check sits before each **extra** poll,
    so the pass's ordinary first poll (or four, in fast-drain mode) always runs, and the
    operation's `_tick()` is unaffected.
  - Flush Finish's existing `afatfs_isFlushed()` exit is kept, ahead of the yield.
  - During the boot settle `audioCodec_isInitialized()` is 0; during sample install
    `audioCodec_isSuspended()` is 1. In both the full 1 ms burst applies, unchanged.
- **Gate invocation tip:** `ui_os_check` / `ui_os_snapshot` take `FW_ELF` unquoted, so pass a
  path relative to `tools/dsp_test` (the repository path contains a space), e.g.
  `FW_ELF=baselines/s108p0/Q_lxr02.elf`.
- **Comment left as it was:** the writer's older comment ending at `filesystem.c:29261` still
  says "the normal five-second debounce" (the interval has been 1 s since S099 P3). It is
  pre-existing and outside the plan's scope, so it was not edited.

---

## 5. Step 2: device test (done 2026-12-05, `SD_CARD_S108_4`; results and the bug in §8)

**Image:** `build/LXRV2_lxr02.img`. **Scene:** the heavy one from `SD_CARD_S108_3`. Delete
`asavetrc.bin` from the card first.

1. **Sweep:** CC1 sweeps on several channels for about a minute, then an endless pot on a
   Morph cell (and a Learned CC if you like).
   - **Pass:** no underrun after the boot one; nothing heard.
   - **Log check (I'll do it from the card):**
     - `'A'` (drain admitted) records come about every 5 s during the sweep and once after
       it, not back to back;
     - where `'D'` records survive the ring, each `'A'` follows the last `'D'` by ≥ 500 ms.
2. **Durability:** change one value from the menu, wait 5 s (about 10 s on the heavy Scene),
   power off, power on.
   - **Pass:** the value is kept.

**If underruns remain inside drain windows:** the plan's §2.3 next lever is to skip the
drain's `_tick()` for a pass when the burst ended on a free slot. It is not implemented.

---

## 6. Rollback

Revert the four files: `git checkout -- config.h Core/Bank/Scene/Autosave.c
Core/Bank/Scene/Autosave.h Core/Hardware/SD/filesystem.c`.

That returns to the Q image (S108 P0). This change has no switch: it is plain code, with
nothing in the Makefile.

---

## 7. Statements now out of date (for you)

- `knowledge_files/specification_reference/AUTOSAVE.md`:
  - the parameter writer's timing (1 s interval, 250 ms continuation; now also the 500 ms
    quiet window and 5 s ceiling);
  - `AUTOSAVE_DRAIN_POLL_BUDGET_US` (the burst now yields to audio while audio runs).
- `MEMORY.md`, Storage / Filesystem, if you want the rule recorded: "the parameter AutoSave
  waits for 500 ms quiet (5 s ceiling) after any edit; the SD poll burst yields to audio".
- `MEMORY.md`, Open Items, flash headroom: now 59,516 B (S108 P0 + P1).

---

## 8. Step 1b: the quiet-window stamp bug (found on the device, fixed 2026-12-05)

### 8.1 What the device showed (`SD_CARD_S108_4`, image R)

What worked:
- **Underruns:** 4 in 8.7 min, against 13 in 2.3 min before P1. None fell inside a
  parameter drain. The other four were at boot, at idle, and two during trace flushes (the
  logging build only).
- **SD passes:** 0 SLOW passes.
- **Saves:** 78, all DONE.
- **Durability:** generation 526 was saved, and the next boot validated it.

What did not:
- **8 of the 78 saves started less than 500 ms after an edit** (`'A'` close behind a
  `'D'`), while CC1 edits were still arriving.
- All 8 were follow-on drains: they started 250 ms after the previous save ended, and the
  previous admission was only 2.5–4 s earlier. So it was not the 5 s ceiling at work.
- The compiled gate matched the source, and the funnel stamped before every `'D'`. That
  left the arithmetic.

### 8.2 Root cause

Every stamp and epoch was written as `t | 1u`, to keep 0 meaning "never". When t is even,
`t | 1u` is t + 1, one microsecond **later** than the time it records.

The C13 gate reads `now` and opens a 0 epoch from the same `now`. For a follow-on drain, the
epoch is always 0 when the gate runs (C12 closed it at the last admission). So the gate's
first pass, with an even `now`, set `epoch = now + 1`. Then:
- `timebase_tim2Delta(now, epoch)` = `now − (now + 1)` = 2^32 − 1;
- that is above the 5 s ceiling, so the drain was admitted at once, however recent the last
  edit.

The other three sites carried the same flaw. A reader in the same microsecond as a mark
saw the same wrap: the per-cell funnel (C7), the range funnel (C6) and the arm edge (C14).
That is harmless in practice, but wrong all the same.

Evens are half of all `now` values, which matches about half of the follow-on drains seen
while edits continued. The step 1 gates could not catch this: it is a timing value, not
code shape, and the host tests do not exercise the gate.

### 8.3 Fix

At each site the value is now `(t - 1u) | 1u`:
- for odd t it is t; for even t it is t − 1;
- it is never 0 (bit 0 is set), so 0 still means "never";
- it is never later than t, so `now − stamp` cannot wrap.

| File | Line now | Site | Was → now |
|---|---|---|---|
| `Core/Bank/Scene/Autosave.c` | 491 | C7, per-cell funnel stamp | `timebase_tim2Now() \| 1u` → `(timebase_tim2Now() - 1u) \| 1u` |
| `Core/Bank/Scene/Autosave.c` | 576 | C6, range funnel stamp | same |
| `Core/Hardware/SD/filesystem.c` | 29276 | C14, epoch at the arm edge | same |
| `Core/Hardware/SD/filesystem.c` | 29345 | C13, epoch opened by the gate | `now_us \| 1u` → `(now_us - 1u) \| 1u` |

**Comments updated to the new convention:**
- `Autosave.c`: the C7 block (487–489, why plain `t | 1` was wrong), the C6 block (573–574)
  and the C9 block on the stamp variable;
- `Autosave.h`: C4, the contract now reads "(t - 1) | 1: never 0 once set, never later than
  the mark's TIM2 time, so now - stamp cannot wrap";
- `filesystem.c`: C15 on `fs_scalar_first_dirty_us`, C14, and a new closing paragraph in
  C13's block (29335–29339) recording the bug and the `SD_CARD_S108_4` evidence.

**Unchanged:**
- C10 (the settle back-date, 31925–31926) was already `(now_us - MAX*1000u - 1u) | 1u`:
  never after `now`, and safe.
- The Pattern drain's back-date (31931) has the same safe form.

**Arithmetic check:** a standalone check over t = 0, 1, 2, 3, and even and odd values near
2^32 and across the TIM2 wrap.
- New form: 0 failures. The stamp is never 0, and `now − stamp` is 0 or 1 for the same t.
- Old form: it wrapped to 2^32 − 1 for every even t, as diagnosed.

### 8.4 Gates (`tools/dsp_test/baselines/s108p1/step1b_stampfix.txt`)

| Gate | R (step 1) | R2 (step 1b) | |
|---|---|---|---|
| `make all`, `make img` | exit 0 | exit 0; no new warning | ✓ |
| Flash (`link_budget.py`) | 694,148, headroom 59,516 | **694,172 / 753,664, headroom 59,492** (+24 B: one extra subtract at each of the four sites, plus alignment) | ✓ |
| `.bss` | 428,008 | **428,008** (text 693,712, data 460); no RAM change | ✓ |
| `ui_os_check` against Q, loops | 178 exact | **178 exact, 0 renamed, 0 missing** | ✓ |
| `ui_os_check` against Q, paths | `HiHat_triggerVoice` 277 → 264 | the same line, **plus `audio_check_and_render` 250 → 211**: a tool artifact (below) | ✓ |
| `crumpbit_cpu_check` | 183.6 / 203.6 | **183.6 ≤ 184, feed 203.6 ≤ 204** | ✓ |
| `katran_cpu.py` | 379.9 | **379.9** | ✓ |
| `space_cpu_check` | 234.5 / 189.5 / 205.5 | **equal** | ✓ |
| `elf_p4_check` | 84/84; 37 hot loops equal | **84/84; 37 hot loops equal, 0 grew** | ✓ |
| `elf_s099_check` | 16/16 | **16/16** | ✓ |
| Interrupt handlers, render, MIDI dispatch, mixer, `timebase_serviceFrontPanelInput` | — | **identical to R**, with identical callees | ✓ |

**The `audio_check_and_render` 250 → 211 line is an `elf_blockpath.py` artifact, not a
change.**
- **The function is unchanged.** It sits at the same address (`0x0800bf6c`, 4,456 B,
  1,458 instructions) in R and R2. The only differences:
  - the 41 `bl` targets, because every callee after the change moved by 24 B;
  - three literal-pool words, flash addresses that moved by the same 0x18.

  Together these are the 51 bytes that differ. Each instruction's successors are the same
  in both, except at one `tbb`.
- **The `tbb` at `0x800c73c` has 4 cases:** `cmp r2, #3; bhi.w` before it, table bytes
  `34 10 40 3e`. The code then places a literal pool straight after those 4 bytes, at
  `0x800c744`–`0x800c75f`, which `ldr [pc]` reads from 24 sites.
- **The tool misreads that pool.** `elf_looppath.py` (`rows()` / `_table_targets()`) takes
  every data line up to the next instruction as table bytes, so it reads 32 cases. 28 of
  them are fake targets made from the pool's address bytes, and those move whenever the
  link moves. In R2 the byte `3c` became `54` (`0x0808a13c` → `0x0808a154`). That turned
  the fake target `0x800c7b8` into `0x800c7e8`, which changed the DFS edge set, a frame
  loop's membership (`0x800c22a`: 205 → 249) and therefore the count.
- **The real count is unchanged.** With the table cut to its 4 real cases, the per-block
  count is **250 in both R and R2**.
- R and Q gave the right count only because their fake targets happened to fall where they
  did. The count is not trustworthy for this function until the tool bounds `tbb`/`tbh`
  tables by the preceding `cmp`/`bhi` (or by `ldr` literal references). That is a tool fix,
  left as an open item, and not done here.

### 8.5 Device re-check (pending, short)

Use image R2 (`build/LXRV2_lxr02.img`) and delete `asavetrc.bin` first. Then do one CC1
sweep of about 30 s, stop, and pull the card.
- **Pass:** no `'A'` within 500 ms of a `'D'`, except a drain at the 5 s ceiling during the
  sweep. Nothing heard.

The durability result from `SD_CARD_S108_4` still holds: the commit path did not change.
