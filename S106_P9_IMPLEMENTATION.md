# S106 P9 — The live arp: implementation notes

**Date:** 2026-11-30. **Branch:** `dev-ph7-alkaline`.
**Plan:** `S106_P9_REVISIONS.md` (diagnosis, design W1–W7, questions Q1–Q11; every
recommendation accepted, "sounds fine. go implement that directly").
**Base:** the P8 working tree as assessed in `S106_P8_IMPLEMENTATION.md` §9 (uncommitted on
`8b4418f1`; image 727,416 B, SHA-256 `7c1e7b43…1ba30ef`).
**Status:** implemented, built, gated; awaiting your device test (§7). Follow-ups F1–F3: §9. Step Multiple: §10.

**Conventions:** line numbers are those of the tree after P9. Every change carries its own
comment block in the code (tag `S106 P9`); this file says what each change is and where,
and records the measurements, deviations and known limits.

---

## 0. Summary

- **What now happens:**
  - On a track whose played Scene gives it the `arp` generator, held keys drive the arp: MIDI
    notes, chromatic-overlay singles, and BAR-overlay singles (PERF VOICE presses, or MIDI
    notes while the overlay is on).
  - The keys no longer trigger the voice. The sequencer plays one arp note **per step of the
    track**:
    - **transport running:** at the track's own step events, with shuffle and micro-timing;
    - **transport stopped:** on the master clock at the current tempo.
- **One key:** the key is the root, and the lane intervals, `oct`, `dir`, `vel` and `nln`
  apply, exactly as the Pattern arp plays one input. With every interval `off`, the key plays
  itself (pass, G22).
- **Two or more keys** (Q2 (b)): the held keys are the notes. The first four are taken in
  press order, sorted low to high; the lowest is the root. `oct`, `dir`, `vel` and `nln`
  apply; the lane intervals do not.
- **First note** (Q3 (b)): it plays on the next master tick after the press (≤ one tick, about
  5 ms at 120 BPM).
  - Running: a step event inside the next half step plays nothing, so the press and the next
    grid step never flam.
  - Stopped: the next note comes one step later.
- **Position:** it starts at 0 with a hold and is kept while keys are added or released. The
  last key-up ends the arp; the sounding note keeps its `nln` gate.
- **Recording** (Q5): live record still writes the keys as input (G30), unchanged.
- **P8 carry-over A4:** a track change on the Generator page now moves the cursor off a cell
  the new track's type hides.

**Measured (§5):**
- **Flash:** 730,180 B (+2,764 B against P8's 727,416 B; plan estimate 1.6–2.5 KB);
  headroom 23,484 B.
- **RAM:** 61 B SRAM1 (row L; plan ≈ 56 B, "with the dive's exact figure").
- **Loop gates:** exact.
- **Mixer:** all 49 loops identical to P8; the per-block slot loop is one instruction
  *shorter*.
- **TIM3:** three new calls to `seq_processLiveArpTicks()`.
- **Host:** every new law passes, and every new break is caught.

---

## 1. Files changed

| File | Change |
|---|---|
| `Core/Bank/Scene/Pattern/GeneratorArp.c` | shared sequence set-up; the live arp's note source |
| `Core/Bank/Scene/Pattern/GeneratorEngine.h` | the live note type and two prototypes |
| `Core/Sequencer/sequencer.c` | the live arp's clock, mailbox, routed-read branch, fire count, tick, API, call sites |
| `Core/Sequencer/sequencer.h` | the live arp API contract |
| `Core/MIDI/MidiNoteModes.c` | `MNM_ARP`: resolution, held set, mailbox publish, note-on/off hooks, service |
| `Core/MIDI/MidiNoteModes.h` | `MNM_ARP` (appended), the arp key API for the overlay |
| `Core/Hardware/frontPanel/buttonHandler.c` | overlay singles on arp tracks (Q6) |
| `Core/Menu/menu.c` | P8 A4: the Generator cursor after a track change |
| `tools/midi_test/notemode_host.h`, `notemode_test.c`, `Makefile` | NM-ARP1..8 and `notemode_break_arp` |
| `tools/dsp_test/modules/gen_arp.c`, `Makefile` | GA-15..GA-18 and `gen_arp_break_chord` |
| `tools/dsp_test/modules/seq_rollclass.c`, `Makefile` | LA-1..LA-7 and `seq_rollclass_break_livearp`; the live arp storage the extracted `seq_firePlainStep()` now needs |
| `tools/dsp_test/modules/gen_engine.c`, `Makefile` | GR-8 and `gen_engine_break_guard`; the live arp storage the extracted `seq_stepRead()` now needs |
| `tools/dsp_test/DSP_TEST.md` | the `gen_arp` and `seq_rollclass` rows |

No new source or test file. No AutoSave, `sceneset` or target-ID change.

---

## 2. Firmware changes, by file

### 2.1 `GeneratorArp.c` — the note source (W2)

- **`:55–64` (modify):** `ARP_MAX_NOTES` 15 → **20**, plus two new constants:
  - `ARP_LIVE_KEYS` 4 (the chord's key count);
  - `ARP_LIVE_SPAN` 63 (a chord key's distance from the root is capped at the intervals'
    limit, P1 G20).

  The Pattern arp still needs at most 15; the live chord needs 4 × 5 = 20. `gen_arp_seq_t`
  grows by 10 B of stack, with no static change.
- **`:316` `gen_arpSeqInit()` (add):** the set-up that S106 P8 had inline in `gen_arpBuild()`,
  moved verbatim. It builds U (offsets × octaves, low octave first) and S (U sorted, stable),
  and sets dir, seed and an empty shuffle cache. The caller is `gen_arpBuild()` at `:390`
  (modify: the inline block replaced by one call; its local `j` removed). The Pattern arp's
  laws GA-1..GA-14 pass unchanged on the moved text.
- **`:543` `gen_arpTrackIsArp()` (add):** the track's played-Scene type is `arp`.
- **`:551` `gen_arpLiveNote()` (add):**
  - **one key:** root + the set lane intervals; all intervals `off` returns 0 (pass);
  - **two or more keys:** the first four in press order, insertion-sorted, root = the lowest,
    offset = key − root (capped at +63);
  - then `gen_arpSeqInit()`, `gen_arpOffset(p)` and `gen_arpVelocity()` with W = one period N
    and k = p mod N (Q4); `fill` = the `nln` percent;
  - lanes come from `gen_effectiveLanes()` (Morph and lane automation included);
  - the seed is the engine's form (track, Scene, lanes), so `rnd`/`shf` repeat for the same
    hold; origin = the root;
  - `p` is `uint8_t`, so after 256 notes a period that does not divide 256 jumps phase once
    (§6 L4).

### 2.2 `GeneratorEngine.h` — the contract

- **`:192–210` (add):** `gen_arp_live_note_t {note, vel, fill}`, `gen_arpTrackIsArp()` and
  `gen_arpLiveNote()`, with the contract comment.

### 2.3 `sequencer.c` — the clock and the mailbox (W3)

**`:943–993` (add): the state block** (RAM row L, 51 B).
- `seq_liveArpMask`, `seq_liveArpNowMask`, `seq_liveArpTailMask`.
- The mailbox: `seq_liveArpNote/Vel/Fill[7]`.
- The stopped clock: `seq_liveArpRem[7]`, Q8.8 `uint16_t`. One step is
  `stepScale_ticksQ8()`, 1,536..49,152, so it fits.
- `seq_liveArpGuard[7]` (ticks).
- `seq_liveArpFired[7]` (notes played since the foreground last took the count).
- It is kept separate from the overlay engine's `seq_liveMode[]`, because every overlay
  gesture end calls `seq_liveStop()`, which would kill an arp kept there.

**`:4016–4033` `seq_firePlainStep()` (add):**
- While the track's arp is armed, every plain fire counts one arp note and restarts the stopped
  clock one step out.
- **Why there:** it is the one plain path for both the on-time step and the shuffle/micro-timing
  deferred fire. A deferred note is counted when it sounds, after its deferred re-read.
  Counting at the step event would let the foreground refill the mailbox under a pending
  deferral.

**`:4099–4123` `seq_stepRead()` (add, first branch):**
- While armed, every reader of the step gets a trigger carrying the mailbox's note, velocity and
  `fill`, with roll, timing, rhythm and condition 0. The readers are the step event, the
  deferred re-read, the ramp predictor and the muted probe.
- Inside the guard it reads as empty.
- The store and the Pattern are ignored under a hold (P1 §6.6). The existing machinery then
  applies shuffle, micro-timing deferral, the `nln` window (`seq_lenStart()`) and the step
  reset.

**`:4407–4409` (modify): the live-record ring's `pat_active`.** A live-arp track's fired bit
reads the input Pattern, as a routed generator track's does (P7 SD4). Otherwise LATCH would
treat every step as fired while the arp plays.

**`:7673` `seq_liveArpFire()` (add):**
- A resetting trigger with flags 0 (no `SEQ_TRIG_KEY`, no hold; V7), then
  `seq_lenStart(fill)`, then one count.
- A muted track neither plays nor counts, as its step events do not.

**`:7714` `seq_processLiveArpTicks()` (add):** once per master tick.
- **Stopped:** it counts the arp tracks' `nln` windows (`seq_processRollTicks()` runs only while
  the transport runs). A track in `seq_liveArpTailMask` keeps counting its last window after
  `seq_liveArpEnd()` until it closes or the transport starts.
- **Armed tracks:**
  - the guard counts down;
  - a pending first note fires at once, sets the accumulator to one step and the guard to half
    a step (`step >> 9` ticks);
  - otherwise, stopped: the accumulator counts 256 down and fires at ≤ 256, then adds one
    step and keeps the fraction (exact for triplet scales);
  - running: it counts down, never fires, and rests at 0, so a stop plays the next note at once
    when a whole step has passed.

**`:7766–7830` the API (add):** `seq_liveArpBegin/Set/End/TakeFired()`.
- Each writes under PRIMASK.
- `End` keeps the tail when stopped with a window running.

**`:8012`, `:8296` (add): the call sites,** directly after `seq_processLiveTicks()`:
- in `seq_processSchedulerTick()` before the running gate;
- in `seq_tick()`'s external-sync stopped branch.

So it runs stopped (internal sync, and external sync at the last measured tempo), and on
every scheduler tick while running. The TIM3 order is unchanged: the live ticks stay first.

### 2.4 `sequencer.h` — the API contract

**`:397–415` (add):** the contract for the four `seq_liveArp*` functions.

### 2.5 `MidiNoteModes.c` / `.h` — `MNM_ARP` (W1)

**`.h:15–19`, `:42` (modify):**
- the mode's description;
- `MNM_ARP` is **appended** to the enum, so the group `mode` byte keeps its values (0 = free).

**`.h:106–117` (add):** `midiNoteMode_arpKeyOn()` and `midiNoteMode_arpKeyOff()` for the
overlay. They make no LiveRecord report (the overlay reports).

**`.c:19` (add):** `#include "GeneratorEngine.h"`. The firmware branch only; the host stubs
the two calls.

**`.c:135–152` (add):** `midiNoteMode_arpPos[7]` (the mailbox note's sequence position) and
`midiNoteMode_arpArmed` (RAM row L, 8 B).
- The held keys use the existing pool: the slot's group with mode `MNM_ARP`, and
  `voice[slot].note0` = the track, because tracks 5 and 6 share slot 5. No new key storage.

**`.c:189–190` (modify):** `midiNoteMode_init()` clears both.

**`.c:196–206` (modify) `midiNoteMode_trackMode()`:** `MNM_ARP` first, from
`gen_arpTrackIsArp(track)` (the played Scene: the arp that sounds), ahead of `MNM_LAYER4` and
`MNM_PARA` (P1 §6.6). Never cached.

**`.c:666` `midiNoteMode_arpGroupOf()` (add):**
- the track's `MNM_ARP` group, created on demand;
- a slot already used by another mode, or by the slot's other track, gives none, and the key
  then plays as a normal note.

**`.c:702` `midiNoteMode_arpPublish()` (add):** the held keys (the first four), the newest
key's velocity and the position go to `gen_arpLiveNote()`, then:
- not armed and playable → `seq_liveArpBegin()` (position 0);
- armed → `seq_liveArpSet()`;
- not playable → `seq_liveArpEnd()`.

**`.c:736` `midiNoteMode_arpStop()`, `:756` `midiNoteMode_arpKeyOn()`, `:780`
`midiNoteMode_arpKeyOff()` (add):**
- the held set's add (a repeated key updates its velocity) and remove;
- the last key-up ends the arp and frees the group.

**`.c:864–890` `midiNoteMode_noteOn()` (modify), the normal block:**
- `MNM_ARP` keys go to `midiNoteMode_arpKeyOn()`. When it returns 1 there is no trigger and no
  key hold.
- The held count and the LiveRecord report stay as for a normal key (the sustain-mode hold and
  its recording end at the last key-up).
- A passing single plays as a normal key, key hold included.

**`.c:900–911` `midiNoteMode_noteOff()` (modify):**
- the mode is resolved once;
- `MNM_ARP` takes the key out of the held set, and the existing held-count decrement follows
  unchanged. The `notemode_break_count` sed still matches its line.

**`.c:960–990` `midiNoteMode_service()` (add):** per `MNM_ARP` group, every main-loop pass:
- a track that is no longer arp → the arp ends and the group is freed;
- else the position advances by `seq_liveArpTakeFired()` and the mailbox is republished, so
  lane edits, Morph and lane automation reach the next note at once.

**`.c:1006` (modify):** the paraphonic revalidation treats an arp track as not paraphonic. A
paraphonic hold open when the type changes to `arp` releases (sus off) instead of lingering.

### 2.6 `buttonHandler.c` — the overlay's singles (Q6, W5)

**`:446–470` (add):**
- `bh_overlayArpMask` (1 B, row L): bit t = track t's overlay single was handed to the arp;
- `buttonHandler_overlayArpRelease()` takes that key out of the held set.

**`:1247` (add):** a new gesture first releases an arp-held single. A MIDI note that replaces
the overlay's gesture would otherwise leave the old key held for ever.

**`:1272–1300` (add), in `buttonHandler_overlayStart()` before the key hold:**
- A non-layer single on an arp track goes to `midiNoteMode_arpKeyOn()`.
- When the arp plays it: the LiveRecord report as before, `heldMidiNote` kept so the MIDI
  note-off always ends it, no trigger, no key hold, return.
- Otherwise the mask bit is still set (a passing key stays in the set; a non-arp release is a
  no-op), and the single plays as before.
- Flams and rolls are unchanged.

**`:1402` (add):** `buttonHandler_overlayEndTrack()` releases the arp key first.

**`:1686–1693` (modify):** the overlay MIDI note-off for a single (`count` 0) releases the arp
key before `buttonHandler_overlayEndHold()`.
- **Deviation found while implementing:** singles never reach `buttonHandler_overlayEndTrack()`
  on a MIDI note-off, so without this the arp would keep a released MIDI key.

### 2.7 `menu.c` — P8 assessment A4

**`:2364` (add):** the prototype.

**`:5705–5737` `menu_genKeepCursorVisible()` (add):** after a track change, a cursor on a
hidden field cell, or on sub-page 1 when `ato` is hidden, moves to the `gen` cell. Edit mode
ends and the pots remap.

**`:21738–21741` (modify) `menu_setActiveVoice()`:** the Generator arm calls it.

---

## 3. Host tests

| Module | Laws | Break (must fail) |
|---|---|---|
| `tools/midi_test` `notemode_test` | **NM-ARP1** `MNM_ARP` ahead of PARA/LAYER4; **NM-ARP2** no direct trigger or key hold, arms at 0, reported as input; **NM-ARP3** a second key keeps the arp and position; **NM-ARP4** played notes advance the position; **NM-ARP5** a key-up keeps it, the last ends arp and hold; **NM-ARP6** a passing single plays itself, a second key arms the chord; **NM-ARP7** no longer arp → ended; **NM-ARP8** the overlay entry arms without a report and releases | `notemode_break_arp` (the arp key also triggers) → NM-ARP2 |
| `tools/dsp_test` `gen_arp` | **GA-15** one key + intervals; **GA-16** pass, chord as notes, first four sorted; **GA-17** the velocity window of one period; **GA-18** not arp, the +63 cap. GA-1..14 unchanged | `gen_arp_break_chord` (chord left unsorted) → GA-16 |
| `tools/dsp_test` `gen_engine` | **GR-8** an armed live arp reads its mailbox ahead of the store and the Pattern (a stored `sus` under it reads as the plain mailbox note), every step alike; inside the guard the step is empty; disarmed, the routed read is as before. GE-1..15, GR-1..7 unchanged | `gen_engine_break_guard` (guard ignored) → GR-8 |
| `tools/dsp_test` `seq_rollclass` | **LA-1** first note at once, `nln` window, guard; **LA-2** one note per 24 ticks stopped; **LA-2b** fractional step exact over 3,000 ticks, gaps floor/ceil; **LA-3** running: no tick fire, rests due, a stop plays at once; **LA-4** a step fire counts and restarts the clock; **LA-5** the stopped `nln` window and the tail after End; **LA-6** mute; **LA-7** Set, PRIMASK | `seq_rollclass_break_livearp` (step fraction dropped) → LA-2b |

**Notes on the tests:**
- **The note-mode host stubs** (`notemode_host.h:104–122`, `notemode_test.c:157–225`)
  stand in for the generator and sequencer calls. The laws are at `notemode_test.c:759–851`.
- **The `seq_rollclass` storage:** it now declares the live arp's storage with
  `sequencer.c`'s names and widths (`seq_rollclass.c:75–89`).
  - `extract.py --object` reads only initialised arrays, and the extracted
    `seq_firePlainStep()` reads the new state.
  - The tick, the fire and the API are extracted firmware text (Makefile `--func` list).
- **A break that would not fail:** the first break written for GA-16 (the chord root taken from
  the first pressed key) was **not** caught. It is not a real fault: every note is root +
  offset, so the pitches do not depend on which key is the root. The break that matters is the
  chord's ordering; it is caught.
- **A module that stopped compiling:** the first full-suite run after P9 found `gen_engine` no
  longer compiled. It extracts `seq_stepRead()`, which now reads the live arp's mailbox, and the
  module had no declaration of that storage. It was fixed as `seq_rollclass` was (the storage
  declared at `gen_engine.c:62–68`), and law GR-8 plus `gen_engine_break_guard` were added for
  the new branch. Its two existing breaks run again.
- **A law that was wrong:** the first LA-1/LA-3 checks read `ev[0]` and failed. The real
  `seq_triggerVoiceEx()` records drop, note-on and MIDI out, so the laws now search for the
  note-on. That was a law error, not a firmware one.

---

## 4. Decisions made while implementing (all inside the plan's recommendations)

| # | Decision | Why |
|---|---|---|
| I-1 | The live arp state is separate from `seq_liveMode[]` | `seq_liveStop()` at every overlay gesture end would kill it |
| I-2 | The fire is counted in `seq_firePlainStep()`, not at the step event | a shuffle-deferred note is counted when it sounds, after its re-read |
| I-3 | The stopped `nln` window counts in the live arp tick, with a tail after End | `seq_processRollTicks()` runs only while running; without it a stopped arp note with `nln` < 100 would never release (Colloid) |
| I-4 | The mailbox is republished every main-loop pass while armed | lane edits, Morph and lane automation reach the next note at once; the cost is one `gen_arpLiveNote()` per armed track per pass (N ≤ 20) |
| I-5 | The first note fires from the live tick (≤ one tick), not from the foreground | one fire path; `seq_lenStart()` is a TIM3-file static |
| I-6 | An arp-held overlay single always keeps `heldMidiNote` | a MIDI note-off must end the arp key whether or not sustain mode is on |
| I-7 | The overlay MIDI note-off releases the arp key itself (§2.6) | singles end in `buttonHandler_overlayEndHold()`, not `buttonHandler_overlayEndTrack()` |
| I-8 | The paraphonic revalidation treats an arp track as not paraphonic | a paraphonic hold open across a type change to `arp` must release |
| I-9 | A muted track's live arp neither plays nor advances (stopped and running alike) | matches a muted track's step events |

---

## 5. Measurements and gates

| Gate | Result |
|---|---|
| `make all && make img` | flash **730,180 / 753,664 B**, headroom **23,484 B**; ITCM 15,424; DTCM statics 4,396; FXBUF margin 3,776; `text` 729,720, `data` 460, `bss` 427,996; image `build/LXRV2_lxr02.img` (payload 730,180 B; file 730,196 B with its header), SHA-256 `5f18c7802baf22ea262af430821097b51d65460b6a3319892c63974b223792f7`. No firmware source changed after this build (only test files) |
| Flash vs P8 (727,416) | **+2,764 B** (plan estimate ≈ 1.6–2.5 KB; 264 B over its top). Practical ceiling left: 7,100 B |
| Compiler warnings | none in a changed file |
| RAM (row L) | 61 B: `seq_liveArpMask`/`NowMask`/`TailMask` 3, `seq_liveArpNote/Vel/Fill/Guard/Fired` 35, `seq_liveArpRem` 14, `midiNoteMode_arpPos` 7, `midiNoteMode_arpArmed` 1, `bh_overlayArpMask` 1. `.bss` +60 B against P8 |
| `elf_p4_check` | 84/84 exact; mixer 37 equal / 0 / 0 |
| `elf_s099_check` | 16/16 exact |
| `mixer_calcNextSampleBlock` vs P8 | 3,487 → 3,480 lines. **All 49 loops identical** (`elf_loopdump`, every loop compared, not only the 37 hot ones). Callees the same functions; three lost their `.lto_priv.0` suffix (the LTO partitioning moved). The only body change is register allocation in the per-block six-slot set-up loop: **32 instructions per pass against 33** (the probe argument now advances in a register), so per-block work went down |
| `TIM3_IRQHandler` vs P8 | 657 → 663 lines; **new callee `seq_processLiveArpTicks` (3 sites)**, as designed. The tempo block's float-store run went back to the base-register form P7 had (layout) |
| `audio_check_and_render.part.0` vs P8 | identical (call set and normalised body) |
| MIDI suite | PASS (0 failures, twice); 4 breaks caught (`notemap_break_omni`, `notemode_break_hold`, `notemode_break_count`, **`notemode_break_arp`**) |
| `gen_arp` | GA-1..GA-18 pass; 3 breaks caught |
| `seq_rollclass` | 0 failures (RC, KH, **LA-1..LA-7**); 5 breaks caught |
| Full host suite | see §5.1 |

### 5.1 Full host suite (`make -C tools/dsp_test -k all`, final run)

- **Failures:** only the two known ones, `voice_control` 14 and `alkaline` AL-OD0 (golden file).
- **Breaks caught: 143.** That is every one of P8's 140, plus three new ones:
  - `gen_arp_break_chord` (GA-16);
  - `gen_engine_break_guard` (GR-8);
  - `seq_rollclass_break_livearp` (LA-2b).

  The MIDI suite's new `notemode_break_arp` is counted separately (§5).
- **New laws:** `gen_engine` GE-1..GE-15 and GR-1..GR-8 pass; `gen_arp` GA-1..GA-18 pass;
  `seq_rollclass` 0 failures (RC, KH, LA-1..LA-7). `menu_genfield` MG-1..MG-12 and
  `scene_targets` ST-1..ST-8 are unchanged.
- **The first full run** stopped at `gen_engine` (§3, "A module that stopped compiling"); this
  is the run after its fix.

---

## 6. Known limits (accepted; for the device test)

- **L1 A deferral across a key release.** A live note deferred by shuffle or micro-timing whose
  hold ends before the deferred fire re-reads the Pattern's specials for that step, with the
  captured note and velocity. A stored `sus` there would hold. This needs a release inside a
  fraction of a step.
- **L2 A Pattern deferral across a key press.** A Pattern note deferred before the hold began,
  and firing after it, counts as an arp note: the position advances by one.
- **L3 Echo marks on a passing arp track.** When the lanes pass (all intervals off) and a chord
  drives the arp while recording, the normal echo-mark rule applies (V8 skips only routed
  tracks). Its pending-trigger cancel can drop one deferred arp note.
- **L4 Position wrap.** The position is 8-bit. After 256 notes, a sequence whose period does
  not divide 256 (for example `u-d` with N = 3, period 4 divides; `skp` with N = 3, period 6
  does not) jumps phase once.
- **L5 A chord leaving pass.** When a chord falls back to one key whose intervals are all off,
  the arp stops and the remaining key is silent: it was pressed without a direct trigger.
- **L6 Overlay MIDI keys are monophonic.** With the BAR overlay on, each MIDI note replaces the
  previous gesture on the track (unchanged overlay rule), so the overlay never builds a chord;
  chords come from the note modes (overlay off) or the chromatic keyboard.
- **L7 Tetrakt.** An arp Tetrakt plays the arp's notes as single triggers, not layers (P1
  §6.6 precedence).

---

## 7. Device test

`S106_P9_REVISIONS.md` §5, items 1–12. Also these:
- P8 assessment A4 (now fixed): from an `arp` track with the cursor on `vel`, and then on
  `ato`, press an `off` track's TRACK button. The cursor lands on `gen`;
- A5 (not changed): hold steps on the Generator page, change mode, release. Do the LEDs stop
  flashing?
- F-6: decode `'p'` n = 26..28 from the same run, for `GEN_BUILD_BUDGET_US`.

**Before flashing:** no AutoSave, `sceneset` or target-ID change.

---

## 8. Statements made out of date (for you to act on)

- **`MIDI_SPEC.md`:** `MNM_ARP` (resolution, precedence, the held set, the chord rule, pass)
  and the overlay singles on arp tracks.
- **`PERFORMANCE_RECORD_SPEC.md`:** keys on an arp track record as input. The live arp's notes
  are not recorded; the Pattern arp replays one root per input.
- **`PATTERN_DYNAMIC_STACK.md` / `MODULE_INTERCHANGE_SPEC.md`:**
  - the live arp clock (`seq_processLiveArpTicks()` after `seq_processLiveTicks()`, running and
    stopped);
  - the routed read's live branch;
  - `seq_liveArp*` and `gen_arpLiveNote()`.
- **`MENU_UI_SPEC.md`:** the Generator cursor after a track change.
- **`MEMORY.md`:**
  - the flash figure (730,180 B, headroom 23,484 B);
  - the TIM3 order note: live overlay ticks, then the live arp tick, then the master boundary.

---

## 9. Follow-ups F1–F3 (2026-11-30)

**Plan:** `S106_P9_REVISIONS.md` §9. Q12–Q16 are taken as recommended ("make those follow-up
fixes directly"). Q17 is answered: the velocity reaches the voice, and a second level source
was masking it.
**Base:** the P9 tree in §1–§8 (image 730,180 B).
**Status:** implemented, built, gated; awaiting your device test (§9.7).
**Code tag:** every change carries a comment block tagged `S106 P9 F1`, `F2` or `F3`.

### 9.0 Summary

- **F1, velocity per retrigger.** Every `vel` pattern now steps once per arp note, scaled from
  the input velocity as its maximum.
  - **Live arp:** k is the position p, the notes played since the hold began. So h-l alternates
    even with one interval (N = 1).
  - **Pattern arp:** k is the note's order in the loop, so consecutive plain steps alternate too.
  - **Ramps** (`rup`, `rdn`, `pk`, and the odd notes of `zig`/`zag`) run over a fixed 8
    retriggers (Q12).
  - **Removed:** P8's rule that a one-note window plays v.
- **F2, octaves 0 to +7.** `oct` n plays the interval set in each octave 0 … +n above the
  played note. A negative interval stays below its own octave's root. Example: `0`, `-5`,
  `oct +1` from 60 plays 60, 55, 72, 67. `oct` steps under Morph (Q13).
- **F3, `off` in the middle.** On each interval, raw 63 is `off`, 0..62 are −63..−1 and 64..127
  are 0..+63. Turning down from `off` reaches −1, and up reaches 0. The root shows `  0`
  (Q14). Morph steps intervals in semitones, so −2 → +2 passes through 0 and never through
  `off`.

> **Before you flash (Q16; no migration):** stored interval bytes change meaning.
> - An interval stored as `off` (raw 0) now reads **−63**, so an existing arp track will play
>   about five octaves down.
> - A negative interval moves one semitone toward 0.
> - `oct` values 4..7 (the old `-1 -2 +-1 +-2`) now mean +4..+7.
>
> **Fix:** re-choose `arp` on each existing arp track (the type change writes the new defaults),
> or set its intervals and `oct` again. There is no AutoSave format, `sceneset` key or target-ID
> change.

### 9.1 Files changed

| File | Change |
|---|---|
| `Core/Bank/Scene/Pattern/GeneratorEngine.h` | the `GEN_FIELD_OFF_MID` flag; prototypes for `gen_fieldIsOff()` and `gen_fieldNumber()`; the pass flag's comment |
| `Core/Bank/Scene/Pattern/GeneratorEngine.c` | the decode helpers; `gen_fieldText3()`, `gen_morphLanes()` and `gen_passes()` now use them |
| `Core/Bank/Scene/Pattern/GeneratorArp.c` | F1 velocity, F2 octaves and `int16_t` lists, F3 field rows and interval reads |
| `tools/dsp_test/modules/gen_arp.c` | GA-1, 7, 9, 11, 12, 14, 17 changed; GA-19 and GA-20 added; raw intervals through `OFF`/`IV()` |
| `tools/dsp_test/modules/gen_engine.c` | GE-16 added |
| `tools/dsp_test/Makefile` | `gen_arp_break_vel`, `gen_arp_break_oct`, `gen_engine_break_offmid` |
| `tools/dsp_test/DSP_TEST.md` | the `gen_engine` and `gen_arp` rows |

No change in `sequencer.c`, `MidiNoteModes.c`, `buttonHandler.c` or `menu.c`. The menu
reaches the new layout through the field table and `gen_fieldText3()`. No RAM change.

### 9.2 `GeneratorEngine.h` / `.c` — `GEN_FIELD_OFF_MID` (F3)

**`.h:65–79` (add) `GEN_FIELD_OFF_MID` 0x08.** For count c, the middle value m = c / 2 − 1
is off.
- Below m the number is value − m; above m it is value − m − 1.
- The comment block gives the count-128 table, the text rule, and the Morph and pass behaviour.
- It is not combined with `OFF_ZERO` or `SIGNED`.

**`.h:99` (modify):** the pass flag's comment now reads "every OFF_ZERO / OFF_MID field off".

**`.h:169–178` (add):** the `gen_fieldIsOff()` / `gen_fieldNumber()` contract.

**`.c:208–255` (add): the one decode of the off and sign flags.**
- `gen_fieldIsOff()` (`:221`): `OFF_MID`'s middle value, or `OFF_ZERO`'s 0.
- `gen_fieldNumber()` (`:230`):
  - `OFF_MID`: split at the middle;
  - `SIGNED`: value − 64;
  - else: the value.
- `gen_fieldFromNumber()` (`:249`, static) is its inverse, used by the Morph.

**`.c:259–265` `gen_fieldText3()` (modify):**
- `off` comes from `gen_fieldIsOff()`, and the number from `gen_fieldNumber()`.
- `OFF_MID` signs only non-zero numbers, so the root shows `  0`, −1 shows `- 1` and +12
  shows `+12`.
- `SIGNED` keeps `+ 0` (the host type's GE-6 is unchanged).

**`.c:442–449`, `:466–472` `gen_morphLanes()` (modify):**
- An `ORDERED` field whose endpoints are both not off steps in numbers. The same rounding
  formula is applied to `gen_fieldNumber()` and mapped back with `gen_fieldFromNumber()`.
- Off on either side switches at 50 %, as `OFF_ZERO` did.
- For `OFF_ZERO`, `SIGNED` and plain fields the number is linear in the value, so their Morph
  is bit-identical; GE-7 passes unchanged.
- For `OFF_MID`, stepping raw bytes would land on `off` between −1 and 0. At 100/255,
  −2 → +2 steps raw 61 → 63, which is `off`; in numbers it lands on 0. GA-14 checks this.

**`.c:536–550` `gen_passes()` (modify):** every field with `OFF_ZERO` or `OFF_MID` must be
off, tested through `gen_fieldIsOff()`. The `gen_engine_break` sed anchor
(`GEN_F_PASS_WHEN_EMPTY) == 0u`) is unchanged.

### 9.3 `GeneratorArp.c`

**File header (modify):** the sequence (octaves 0 .. oct), the velocity (the retrigger count)
and the cost line (≈140 B of locals).

**`:57–71` (modify/add):**
- `ARP_MAX_NOTES` 20 → **32**: 4 chord keys × 8 octaves; the Pattern arp needs 3 × 8 = 24.
  `skp`'s period of 64 still fits the 8-bit position.
- `ARP_VEL_RAMP` 8 (add): the ramp cycle (Q12).

**`:105–111` (modify):** `oct` names `  0` … ` +7`. The tables `gen_arpOctLo[]` and
`gen_arpOctCount[]` are **removed**; the octave count is now oct + 1.

**`:138–162` (modify), the field table:**
- `in1`..`in3`: default **63**, flags `ORDERED | OFF_MID` (were default 0,
  `ORDERED | OFF_ZERO | SIGNED`);
- `oct`: flags `ORDERED` (was 0; Q13);
- the comment block gives the raw layout and the Morph behaviour.

**`:166–184` (modify) `gen_arp_seq_t`:** `up[]` and `sorted[]` are now `int16_t`. +63 plus
seven octaves is +147, past `int8_t`.

**`:204–212` (modify) `gen_arpOffset()`:** it returns `int16_t`. Its body is unchanged; the
`shf` coprime search and the index arithmetic already hold for N ≤ 32 in `uint8_t`/`uint16_t`.

**`:274–329` (modify) `gen_arpVelocity(pat, v, k, seed)`:**
- the W argument is gone, along with the `w <= 1` rule;
- r = k mod 8;
- `rup` = 25 + 75 r / 7; `rdn` = 100 − 75 r / 7;
- `pk` rises to 100 at r = 4 and falls back: 25 43 62 81 100 82 63 44;
- `zig`/`zag`: even k plays v, odd k plays `rup`/`rdn` at r;
- the masks, `rha` and `rnd` are unchanged, at k.

The comment block records why P8's window-relative k was flat at N = 1.

**`:331–375` (modify) `gen_arpSeqInit()`:**
- N = nOfs × (oct + 1);
- U[i] = ofs[i mod nOfs] + 12 × (i / nOfs), octaves from 0 up;
- the `memcpy` copies `n × sizeof(int16_t)`;
- the insertion sort's temporary is `int16_t`.

The `gen_arpOffset()` callers are unchanged.

**`:405`, `:409–416` (modify) `gen_arpBuild()`:**
- `vk` (add) counts the notes in walk order;
- the interval read goes through `gen_fieldIsOff()` / `gen_fieldNumber()` (was `v != 0`,
  `v − 64`).

**`:507–517` (modify), the note loop:**
- the velocity is `gen_arpVelocity(velPat, in.vel, vk++, ctx->seed)`;
- the per-window `vseed` (and its local) is removed;
- the comment block covers Q15. The walk starts at the first reset input, so the order is the
  same at every build.

**`:555–580` (modify):** the `gen_arpLiveNote()` contract comment (velocity on p; N ≤ 32).

**`:613–620` (modify):** the live one-key interval read goes through the helpers.

**`:652–653` (modify):** the velocity is `gen_arpVelocity(vel pattern, vel, p, seed ^ root << 16)`
(was `p % q.n, q.n`).

### 9.4 Host tests

| Module | Change | Break (must fail) |
|---|---|---|
| `gen_arp` | `OFF` (63) and `IV(n)` (`:56–61`) for raw intervals. **GA-1:** defaults 63. **GA-7:** N 1..32, a 64-bit visited mask, `int16_t` lists. **GA-9** (`:289`): 0, −5, `oct +1` → 60 55 72 67. **GA-11** (`:319`): a 4-note sus window gives `rup` 25 35 46 57; `rup`/`rdn` k 0..8, `pk` 0..7, `zig`/`zag`, h-l, tre, `---`, `rha` at k 0, the floor of 1. **GA-12:** raw 0 builds (it is −63). **GA-14** (`:385`): `oct` steps (0 → 6 at 128 gives 3); −2 → +2 at 100 gives 0, not off; off holds below 50 % and switches at it. **GA-17** (`:454`): `rup` over a 3-note chord across 9 positions; one key with one interval alternates under h-l. **GA-19** (`:491`, new): four plain steps alternate 100 50 100 50. **GA-20** (new): `oct +7` from 24 gives 24..108; a 4-key chord at +7 gives p31 = 119 and wraps at 32; the text `off` / `  0` / `- 1` / `-63` / `+63` / ` +7` | `gen_arp_break_vel` (the velocity on the window index k) → GA-19; `gen_arp_break_oct` (the octave from `i % nOfs`) → GA-2, GA-9, GA-20 |
| `gen_engine` | **GE-16** (`:385`, new): `OFF_MID` — only 63 is off; numbers −63 / −1 / 0 / +63; text `off`, `  0`, `- 1`, `+12`; `OFF_ZERO` and `SIGNED` unchanged (`+ 0`) | `gen_engine_break_offmid` (the negatives one off) → GE-16 |

- **Makefile:** `:724` (`gen_engine_break_offmid`), `:869` (`gen_arp_break_vel`) and `:883`
  (`gen_arp_break_oct`), each with a "sed did not apply" guard. Each break was also run by hand
  to confirm which laws it fails.
- **First runs:** GA-1..GA-20 and GE-16 passed on their first run once the law edits applied.
  The first edit script stopped on an assertion before writing anything: GA-14's `setLanes()`
  had already been rewritten by an earlier replace. It was fixed and re-run.

### 9.5 Decisions and limits

| # | Decision / limit | Why |
|---|---|---|
| F-1 | **Morph in numbers for every `ORDERED` field** (not a special case for `OFF_MID`) | Identical for the linear encodings (GE-7 unchanged); one rule. |
| F-2 | **`SIGNED` keeps `+ 0`; only `OFF_MID` shows `  0`** | Q14 is about the arp's root; the host type `tst`'s GE-6 stays as it is. |
| F-3 | **The Pattern arp's `rnd`/`rha` velocity draws use the build seed at vk** (they were seeded per window) | Each note still draws its own value, repeatably per loop. The values differ from P8's for the same Pattern. |
| F-4 | **L8 — a loop's note count that is not a multiple of the pattern's length restarts the pattern at the loop.** Example: h-l over three plain steps plays H L H, H L H. | The order is "the note's order in the loop" (Q15). A running count across loops would need state outside the build. |
| F-5 | **L9 — 256-note phase jump.** The live arp's p is 8-bit. Masks of length 2, 4 or 8 and the 8-retrigger ramps keep their phase across the wrap (256 is a multiple of 8). The 3-long masks (`hll`, `hhl`, `lhl`) jump once per 256 notes. | Same as L4 for positions. |
| F-6 | **The live arp's velocity restarts at a new hold (p = 0) and continues across key changes.** A passing single key (intervals all off) plays itself at its own velocity. | p is the arp position (P9 Q3). |
| F-7 | **Stack:** `gen_arp_seq_t` lists 40 B → 128 B (+88 B; the plan's +64 B assumed `int8_t` lists of 32). | Foreground only (`gen_service()`, `gen_buildNow()`, `midiNoteMode_service()`). |

### 9.6 Measurements and gates

| Gate | Result |
|---|---|
| `make all && make img` | flash **730,732 / 753,664 B**, headroom **22,932 B**; ITCM 15,424; DTCM statics 4,396; FXBUF margin 3,776; `text` 730,272, `data` 460, `bss` 428,000; image `build/LXRV2_lxr02.img` (payload 730,732 B; file 730,748 B), SHA-256 `0c78c718897c03968ee871c970eb0ffff803e02859318877d3ac10598390ca65` |
| Flash vs P9 (730,180) | **+552 B** (plan estimate ±100 + 50–150 + 150–300 B, so 300–550 B) |
| `.bss` vs P9 | +4 B. No static was added, and the generator and live arp statics have the same sizes in `nm`. Layout padding, not traced further. |
| Compiler warnings | none in a changed file |
| `elf_p4_check` | 84/84 exact; mixer 37 hot loops equal / 0 / 0 |
| `elf_s099_check` | 16/16 exact |
| TIM3 / render | not re-dumped. No changed function is called from TIM3 or the render: `seq_stepRead()` reads the published `gen_trig`/`gen_spec`, not fields. |
| `gen_arp` | GA-1..GA-20 pass; 5 breaks caught |
| `gen_engine` | GE-1..GE-16, GR-1..GR-8 pass; 4 breaks caught |
| Full host suite (`make -C tools/dsp_test -k all`) | **146 breaks caught** (143 + the 3 new). The only failure is the known `alkaline` AL-OD0 golden file; `voice_control failures: 14` is its break binary, as before. `seq_rollclass`, `menu_genfield` MG-1..12 and `scene_targets` ST-1..8 are unchanged. |
| MIDI suite | PASS (0 failures, twice); 4 breaks caught, including `notemode_break_arp` |

### 9.7 Device test

**Do first:** re-choose `arp` on existing arp tracks (the warning in §9.0).

- **F1:**
  - Chromatic overlay, one interval (`  0`), `vel h-l`: the arp alternates loud and soft each
    step.
  - `rup`: an 8-step crescendo that restarts.
  - A softer BAR type (velocity 64) scales the whole pattern down.
  - Pattern arp: plain steps under `h-l` alternate.
  - Transport stopped and running alike.
- **F2:**
  - `in1 0`, `in2 -5`, `oct +1` plays the root, a fourth below, the octave, and a fourth below
    the octave.
  - `oct +7` from a high key clamps at 127.
  - Morph `oct` 0 → +6 steps through +3 at half.
- **F3:**
  - From `off`, one detent down shows `- 1` and one up shows `  0`; the ends are −63 and +63.
  - A new `arp` passes the key through (all `off`).
  - Morph an interval −2 → +2: no `off` gap mid-sweep.
- **Carried from P9:** §7 (A5, F-6).

### 9.8 Statements made out of date (for you to act on)

- **The generator/arp spec text** (wherever the P8 field table is quoted, e.g.
  `MENU_UI_SPEC.md`):
  - the interval layout (63 = `off`, −63..+63, the root `  0`);
  - `oct` 0..+7 with the octave repeat rule;
  - the velocity patterns per retrigger with the 8-retrigger ramp;
  - `GEN_FIELD_OFF_MID`.
- **`MEMORY.md`:** the flash figure (730,732 B, headroom 22,932 B).

---

## 10. Step Multiple — the arp's repeat interval (2026-12-01)

**Plan:** `S106_P9_REVISIONS.md` §10. Q18–Q25 are taken as recommended ("sounds good,
implement that directly").
**Base:** the tree after §9 (image 730,732 B).
**Status:** implemented, built, gated; awaiting your device test (§10.8).
**Code tag:** every change carries a comment block tagged `S106 P9 Step Multiple` (or `S106 P9`
in the engine and menu).

### 10.0 Summary

- **The parameter.** A new arp parameter, `mul` / `StepMult`, sits on the Generator page's
  sub-page 1 next to `ato`.
  - **Values** (Q18 (a)), in length order: `  1` (1 step, the default), ` 2t` (1⅓), ` 1d` (1½),
    `  2`, ` 4t` (2⅔), `  3`, ` 3d` (4½).
  - **Not automatable:** it is not a lane. It has no Pattern target, no Morph and no held-step
    value, and it is not recordable as a field edit.
  - **Reset:** a type change resets it to `1`.
- **Live arp, transport running:**
  - each step event decides once whether a repeat falls in that step, and where;
  - a repeat inside a step plays with micro-timing (`tim` 34, 50 or 67 %) through the existing
    deferral, and shuffle still applies on odd steps (Q21);
  - the first note still sounds at the press. The step after the half-step guard anchors the
    grid, and the second note comes M − 1 steps after that anchor.
- **Live arp, transport stopped:** the free clock waits M steps between notes.
  - **Transport start during a hold:** the stopped rhythm continues (Q24). The first running
    note falls where the stopped clock was due, rounded up to the next sixth of a step.
- **Pattern arp:** a `sus`…`rel` window repeats every M steps.
  - Each note sits on step ⌊k M⌋, with its position stored in two spare bits of the condition
    slot (Q22). The steps between repeats are silent.
  - The sequence position and the velocity counter advance per note.
  - A plain input is one note whatever M.
- **`nln`** stays a fraction of one step (Q23).

> **Before you flash:** no data needs redoing.
> - Existing arp tracks read Step Multiple `1`: the new bits are 0 in every stored type byte.
> - The type id is now bits 0..2 of that byte (8 types; two exist), and bits 3..6 hold the
>   aux field. There is no AutoSave format, `sceneset` key or target-ID change; this is
>   announced under the P7 rule because the stored byte means more.
> - The §9 warning (re-choose `arp` after F2/F3) still applies if you have not flashed §9 yet.

### 10.1 Files changed

| File | Change |
|---|---|
| `Core/Bank/Scene/Pattern/GeneratorEngine.h` | the type-byte layout (`GEN_TYPE_MASK` 0x07, `GEN_AUX_*`, `GEN_LANE_AUX`); `GEN_SLOT_COND_POS` and `gen_posTiming[]`; `ctx.aux`; `gen_type_desc_t.aux`; the aux accessors; `mul6` in the live note |
| `Core/Bank/Scene/Pattern/GeneratorEngine.c` | `gen_posTiming[]`; `gen_auxDesc/Get/Set()`; the slot decode; the aux default at a type change; `ctx.aux` |
| `Core/Bank/Scene/Pattern/GeneratorArp.c` | the value table, position codes and aux descriptor; the Pattern build's repeats; the registry row (slot and aux); `mul6` in the live note |
| `Core/Sequencer/sequencer.c` | the state (`Mul6`, `Phase`, `Tim`; `Rem` 32-bit); the per-step decision; the read's timing; the stopped clock × M; the API's `mul6` |
| `Core/Sequencer/sequencer.h` | the API contract (`mul6`) |
| `Core/MIDI/MidiNoteModes.c` | `mul6` passed at the arm and at every refill |
| `Core/Bank/Scene/Preset/ParameterArray.h` | `PAR_GEN_AUX` (appended) and its static assert |
| `Core/Menu/menu.h`, `menu.c`, `menuPages.h` | the `mul` cell and its hooks |
| `tools/dsp_test/modules/gen_arp.c`, `gen_engine.c`, `seq_rollclass.c`, `Makefile`, `DSP_TEST.md` | GA-21/22, GE-17, GR-9, LA-8..12 (LA-4 extended), GE-11 updated; three new breaks, two re-anchored |
| `tools/midi_test/notemode_host.h`, `notemode_test.c` | the `mul6` stand-ins and NM-ARP9 |

No new source file.

### 10.2 Engine (`GeneratorEngine.h` / `.c`)

**`.h:44–88` (modify/add), the type byte and the packed slot:**
- the type-byte comment block covers bits 0..2 (id), 3..6 (aux) and 7 (`ato`), and why every
  stored byte keeps its meaning;
- `GEN_TYPE_MASK` 0x7F → **0x07** (`:58`);
- `GEN_AUX_SHIFT` 3 and `GEN_AUX_MASK` 0x78;
- `GEN_LANE_AUX` 5 (`:68`): the aux descriptor's lane marker, never an index into a lane image;
- `GEN_SLOT_COND_POS` 0x80, `GEN_POS_SHIFT` 6 and `GEN_POS_COND_MASK` 0x3F (`:85`), plus
  `gen_posTiming[]`. The comment block covers the encoding and why: a fifth slot would cost
  896 B.

All ten `GEN_TYPE_MASK` reads (§10 of the revisions) need no change.

**`.h:162` (add):** `gen_build_ctx_t.aux`.

**`.h:174–177` (add):** `gen_type_desc_t.aux`, appended last, so positional initialisers
without it read NULL.

**`.h:229–239` (add):** the `gen_auxDesc()`, `gen_auxGet()` and `gen_auxSet()` contract.

**`.h:285–293` (modify):** `gen_arp_live_note_t.mul6`, and the contract text (velocity per
retrigger; `mul6`).

**`.c:105–117` (modify/add):** `gen_typeOff` gets `aux` 0. `gen_posTiming[4] = {0, 34, 50, 67}`
records why 34/67 round the third up: the deferral truncates, so this lands on the exact tick
for every even step length.

**`.c:445–489` (add): `gen_auxDesc()`, `gen_auxGet()`, `gen_auxSet()`.**
- `gen_auxGet()` clamps to count − 1.
- `gen_auxSet()` writes through `scene_setGenByte()`, keeping the id and `ato`. That gives
  AutoSave, card-clean and `gen_sceneSettingChanged()`, so the played Scene rebuilds.
- A type without an aux field (off) is left alone.

**`.c:660` (add):** `ctx.aux = gen_auxGet(scene, track)` in `gen_rebuildTrack()`.

**`.c:911–922` (add), `gen_applySpecial()`:** `GEN_SLOT_COND_POS` sets the condition from
bits 0..5. A non-zero code sets `timing` from `gen_posTiming[]` and the timing flag.

**`.c:965–971` (modify), `gen_setType()`:** the type byte now also takes the aux default
(`d->aux->def`), so every setting resets at a type change.

### 10.3 Arp (`GeneratorArp.c`)

**`:29–33` (modify):** the file header now describes the Step Multiple.

**`:81–115` (add): the value table.**
- `ARP_MUL_COUNT` 7.
- `gen_arpMulNames[]` and `gen_arpMul6[] = {6, 8, 9, 12, 16, 18, 27}`, with a comment on why the
  list is not the twelve names (Q18).
- `gen_arpPosCode[6]`, sixths → code. Only sixths 0, 2, 3 and 4 occur; 1 and 5 round to the
  nearer code for safety.
- `gen_arpAux` (`:112`): `mul` / `StepMult`, lane `GEN_LANE_AUX`, 4 bits, count 7, default 0.

**`:464` (add):** `m6` from `ctx->aux`, clamped.

**`:537–590` (modify): the window's notes.**
- Note k sits at pos6 = k × m6 sixths, on step `s + pos6 / 6`, for every pos6 inside 6w.
- The rel cap now tests the note's step (`off + 1u == w`).
- The fourth slot is `cond | posCode << GEN_POS_SHIFT`.
- `carry` advances by the note count k, not w.

The comment block covers the silent steps between repeats and W6 (a recording plays back like
the live arp). The F1 `vk++` line and the `rel` anchor line are unchanged, so the existing
`gen_arp_break_vel` and `gen_arp_break` seds still apply.

**`:600–614` (modify), the registry row:** slot 4 is `GEN_SLOT_COND_POS`; `aux` is
`&gen_arpAux`.

**`:726–731` (add), `gen_arpLiveNote()`:** `out->mul6` from the played Scene's aux value. The
contract comment is updated (`:568–569`).

### 10.4 Sequencer (`sequencer.c` / `.h`)

**`:984–1019` (add/modify): the state.**
- The comment block describes the three new arrays and their special values:
  - `SEQ_LIVE_ARP_NO_NOTE` 0xFF (`:1002`);
  - `SEQ_LIVE_ARP_ANCHOR` 0xFF;
  - `SEQ_LIVE_ARP_FROM_CLOCK` 0xFE.
- `seq_liveArpRem[]` becomes `uint32_t` (`:1011`).
- New: `seq_liveArpMul6[]`, `seq_liveArpPhase[]`, `seq_liveArpTim[]` (`:1014–1016`).
- Forward declarations of the two helpers (`:1017–1019`).
- The existing block comment is updated: "reset to one repeat".

**`:4058` (modify), `seq_firePlainStep()`:** the stopped clock restarts at one repeat
(`seq_liveArpInterval()`).

**`:4137–4160` (modify), `seq_stepRead()`'s live branch:**
- `timing` is the step's decision, with the timing flag when non-zero;
- `SEQ_LIVE_ARP_NO_NOTE` reads as an empty step;
- the guard line is unchanged, so the `gen_engine_break_guard` sed still applies.

**`:4341–4345` (add), `seq_advanceTrackStep()`:** `seq_liveArpStepEvent(track)`, right after the
index moves and before the muted probe, the main read and any deferred re-read of the step.

**`:7707–7718` (add) `seq_liveArpInterval()`:** M steps in Q8.8, `step × mul6 / 6`. The divide
truncates less than 1/256 tick per note, and only for a 2t or 4t over a step that is not a
multiple of 3/256 tick (§10.6 L11).

**`:7726` (add) `seq_liveArpSixthTim[6] = {0, 17, 34, 50, 67, 84}`.**

**`:7729–7790` (add) `seq_liveArpStepEvent()`:** the per-step decision.
- Inside the guard (or before the first note): no note, and the anchor stays pending.
- Phase < 6: a note at that sixth, then the phase becomes phase + mul6 − 6.
- Otherwise: no note, and the phase drops by 6.
- `ANCHOR` becomes mul6 − 6.
- `FROM_CLOCK` becomes ⌈Rem × 6 / step⌉, capped at mul6: one divide, only at a transport start.
- A phase ≥ mul6 (the multiple was shortened) is clamped to mul6 − 6.
- At M = 1 the phase stays 0, which is P9 exactly.
- A muted track's phase still advances with the grid.

**`:7829–7833` (modify), the tick's comment:** "one step" is one repeat; the anchor and
`FROM_CLOCK` marks.

**`:7871–7898` (modify) `seq_processLiveArpTicks()`:**
- every stopped tick marks `FROM_CLOCK`;
- the first note sets `Rem` to one repeat, plus `ANCHOR` when running;
- the stopped fire carries `Rem + interval − 256`;
- `step` is `uint32_t`.

**`:7905–7945` (modify), `seq_liveArpBegin()` / `seq_liveArpSet()`:**
- both take `mul6`, clamped to ≥ 6;
- `Begin` also sets `ANCHOR` and `NO_NOTE`;
- `Set` notes that a change applies from the next note.

**`sequencer.h:401–416` (modify):** the contract for `mul6`.

### 10.5 Note modes and menu

**`MidiNoteModes.c:690`, `:727–735` (modify):** `arpPublish()` passes `out.mul6` to `Begin` and
`Set`, so a changed `mul` reaches the next note at the next refill.

**`ParameterArray.h:387–393`, `:424` (add):** `PAR_GEN_AUX`, appended after `PAR_GEN_COMMIT`
(nothing renumbered), and its static assert.

**`menu.h:589–591` (add):** `DTYPE_TAG_GEN_AUX` 15 (tags 8..14 are fields).

**`menuPages.h:252–270` (modify):** sub-page 1, cell 1 = `TEXT_GEN_FIELD` / `PAR_GEN_AUX`. The
page comment records the deviation in §10.7.

**`menu.c` (modify/add):**

| Line | Change |
|---|---|
| `:1379` | the dtype |
| `:3576–3580` | the value text through `gen_fieldText3(gen_auxDesc())` |
| `:5361–5362` | `menu_isGenParam()` includes `PAR_GEN_AUX` |
| `:5378–5380` | visible when the type has an aux field |
| `:5397–5409` | labels from the aux descriptor |
| `:5437–5439` | the value (`gen_auxGet()`; no Morph view) |
| `:5486`, `:5504–5512` | the commit: `gen_auxSet()` on each edit-mask Scene of the same type. **The `ato` flip now keeps the aux bits:** it clears only bit 7, where it used to rebuild the byte from the id |
| `:5757–5760` | the cursor helper hides cell 1 for a type without an aux field |
| `:7703–7712` | the clamp to the aux count |
| `:21364` | the bulk replay writes nothing |

**Held steps:** sub-page 1 resolves to no Pattern target (`menu.c` near `:18787`, `active_page`
0 only). So `mul` edits the Scene value while steps are held, and it is never recorded as a
field edit: the same route as `ato`.

### 10.6 Tests

| Module | Laws | Break (must fail) |
|---|---|---|
| `gen_arp` | `setMul()` (`:97`). **GA-21** (`:553`): an 8-step `sus`..`rel` window under `1d` (0, ½ on steps 0 1 3 4 6 7), `2t` (0, ⅓, ⅔ on 0 1 2 4 5 6), `3d` (0, then ½ on 4); the rel caps the note on its step; 0/+12/+7 under `3` gives 60/72/67 (per note); a condition 5 beside the position bits; a plain input under `3d` is one note. **GA-22** (`:634`): the descriptor; text ` 2t`, ` 3d`; `mul6` for all seven; a stored 12 reads as `3d` | **`gen_arp_break_pos`** (`Makefile:916`; the position code replaced by 0) → GA-21 |
| `gen_engine` | `tstAux` (`:80`; default 1). **GE-11** now expects 0x89 (`ato` and the aux default). **GR-9** (`:547`): no note → empty; 50 → trigger with timing and its flag; 0 → no flag. **GE-17** (`:570`): `gen_auxSet()` keeps the id and `ato`; it clamps; a stored value past the count reads clamped; off has none | **`gen_engine_break_aux`** (`:742`; `gen_auxSet()` keeps only `ato`) → GE-17 |
| `seq_rollclass` | storage and prototypes (`:75–96`) and `rc_livearp.h` (extracted macros and `seq_liveArpSixthTim`). **LA-4** also checks the restart at `1d` = 9,216. **LA-8** (`:641`): running, all seven multiples, 8 step events each, plus nothing inside the guard. **LA-9**: one decision per step event. **LA-10**: stopped `3d` = 108 ticks and `2t` = 32 ticks between notes. **LA-11**: a start continues the stopped rhythm (the first note within a sixth after the clock's due time; the next one 27 sixths later). **LA-12**: `3` → `1` applies at the next step | **`seq_rollclass_break_phase`** (`:1045`; no phase advance on empty steps) → LA-8 |
| `midi_test` | **NM-ARP9** (`:854`): `mul6` at the arm and at a refill | — |

**Re-anchored breaks (found by their own guards):**
- **`gen_engine_break_ato`:** its sed matched the old one-line type-byte write. It now anchors
  on the `ato` term alone. The guard reported "sed did not apply", as it should.
- **`seq_rollclass_break_livearp`:** its sed targeted the old 16-bit carry. Its guard was a
  **negative** grep only, so it would have passed vacuously. The sed now targets the new carry,
  and the guard first checks that the anchor exists in the extracted text, then that it is gone.
  It is caught (LA-2b).

**A law that was wrong:** LA-8's first `4t` row was miscounted. The firmware places 4t notes at
1⅔, 4⅓ and 7 steps from the anchor (none, 67, none, none, 34, none, none, 0); the table had them
one step early. The row was corrected; it was not a firmware fault.

**Another guard error:** `gen_arp_break_pos`'s first guard grep had one parenthesis too many and
reported "sed did not apply". The sed had applied. The guard was fixed, and the break fails
GA-21 (checked by hand).

### 10.7 Decisions and deviations

| # | Decision / deviation | Why |
|---|---|---|
| M-1 | **The `mul` cell is cell 1 of sub-page 1, not cell 2** (plan §10.2) | static-page traversal stops at an empty cell (`menu.c` `menu_staticFirstPopulatedColumn()` comment, "the generic 8-cell checkvalid path … stops at an empty cell"), so cell 2 behind an empty cell 1 could not be reached. The reserved commit cell (AQ8) moves to cell 2 when it lands (`menuPages.h` comment) |
| M-2 | **The aux field is a separate descriptor** (`gen_type_desc_t.aux`), not an eighth entry of the field table | every field loop (Morph, pass, defaults, targets, the held-step paths) stays untouched, and the page's seven field cells stay seven |
| M-3 | **The `ato` flip clears only bit 7** | it rebuilt the byte from the id, which would have dropped the aux bits |
| M-4 | **The live arp's anchor is the first step event after the guard** (not the stopped clock) | keeps P9's grid rule; `FROM_CLOCK` is used only at a transport start (Q24) |
| M-5 | **`seq_liveArpSixthTim[]` in the sequencer and `gen_posTiming[]` in the engine** hold the same values for ⅓, ½ and ⅔ | the sequencer reads sixths (its phase), the store reads 2-bit codes; one table each keeps TIM3 to a byte read |
| L10 | **The ramp predictor reads the current step's decision for the next step** (`seq_rampPredict()`, revisions §10.10) | a live-arp track with automation ramps can end a ramp at the wrong sub-step time; accepted |
| L11 | **The stopped clock truncates under 1/256 tick per note** for 2t/4t on steps that are not multiples of 3/256 tick | `seq_liveArpInterval()`'s divide; under 3 ticks per 1,000 notes, free-running only |
| L12 | **A Pattern-arp repeat on an odd step also gets shuffle** (Q21) | the deferral adds both, as for any step with that `tim` |

### 10.8 Measurements and gates

| Gate | Result |
|---|---|
| `make all && make img` | flash **731,780 / 753,664 B**, headroom **21,884 B**; ITCM 15,424; DTCM statics 4,396; FXBUF margin 3,776; `text` 731,320, `data` 460, `bss` 428,040; image `build/LXRV2_lxr02.img` (payload 731,780 B; file 731,796 B), SHA-256 `55731f22f4cc00a91a7c2ccd9c9a42e67f9c267fc5f9094cf5316d9e8be4b76e`. No firmware source changed after this build |
| Flash vs §9 (730,732) | **+1,048 B** (plan 0.7–1.3 KB) |
| RAM | **35 B** of new statics (`nm`): `seq_liveArpMul6`, `Phase`, `Tim` 7 each, `seq_liveArpRem` 14 → 28 B. `.bss` +40 B; the 5 B over is alignment around the 4-byte `Rem` array. Plan ≈ 35 B (Q25) |
| `seq_liveArpSixthTim` | 6 B of flash (`.rodata`) |
| Compiler warnings | none in a changed file. The rebuild shows the existing warnings of `EuklidGenerator.c:54`, `PatternData.c:205` and `filesystem.c` (files rebuilt because a shared header changed) |
| `elf_p4_check` | 84/84 exact; mixer 37 hot loops equal / 0 / 0 |
| `elf_s099_check` | 16/16 exact |
| `TIM3_IRQHandler` | 664 lines (P9: 663). The call set is unchanged: `seq_processLiveArpTicks` still at 3 sites. `seq_advanceTrackStep()` with the new decision is inlined into `seq_processSchedulerTick.part.0` |
| `audio_check_and_render.part.0` | identical (normalised) to the `baselines/s106p8` body: 1,539 lines each |
| `gen_arp` | GA-1..GA-22 pass; 6 breaks caught |
| `gen_engine` | GE-1..GE-17, GR-1..GR-9 pass; 5 breaks caught |
| `seq_rollclass` | 0 failures (RC, KH, LA-1..LA-12); 6 breaks caught |
| Full host suite | **149 breaks caught** (146 + the 3 new). The only failure is the known `alkaline` AL-OD0 golden file (`voice_control failures: 14` is its break binary) |
| MIDI suite | PASS (0 failures, twice); 4 breaks caught |

### 10.9 Device test

**Generator page:**
- On an `arp` track, sub-page 1 shows `ato` and `mul`, and the encoder steps from one to the
  other.
- `mul` shows `  1`, ` 2t`, ` 1d`, `  2`, ` 4t`, `  3`, ` 3d`.
- Re-choosing `arp` sets it back to `  1`.
- Toggling `ato` keeps `mul`.
- On an `off` track sub-page 1 is hidden.

**Live, transport running** (chromatic overlay, one interval, 1/16 track):
- `1`: as before.
- `1d`: notes on the step, then half a step after the next one (dotted 16ths).
- `2t`: three notes across four steps (8th-note triplets).
- `3d`: dotted quarters.
- Against a straight hi-hat, the off-grid notes sit on ⅓, ½ and ⅔ of a step.
- Shuffle on: the odd-step repeats swing as well.

**First note:** it plays at the press. The second comes about M steps later, with no flam.

**Live, transport stopped:** the same spacing at the BPM. Start the transport during a hold and
the rhythm continues without a gap or a double note.

**Changing `mul` during a hold:** the change applies from the next note. Going from 3 to 1
resumes at the next step.

**Recording:** hold a key for a bar with LATCH and `mul 1d`. The next loop plays the recorded
`sus`…`rel` at 1d too.

**Pattern arp:** a `sus` on step 1 and `rel` on step 8 under `2t`: triplets inside the window,
silence between the repeats.

**Carried:** §9.7 and §7.

### 10.10 Statements made out of date (for you to act on)

- **The generator/arp spec text** (wherever the arp's field table or the Generator page is
  described, e.g. `MENU_UI_SPEC.md`):
  - `mul` on sub-page 1, cell 1;
  - the seven values;
  - the aux field;
  - the type-byte layout (`GEN_TYPE_MASK` 0x07, bits 3..6);
  - `GEN_SLOT_COND_POS`.
- **`PATTERN_DYNAMIC_STACK.md` / `MODULE_INTERCHANGE_SPEC.md`:**
  - the live arp's per-step decision in `seq_advanceTrackStep()`;
  - the `mul6` API;
  - the stopped clock × M;
  - the start-continues rule.
- **`STORAGE_SRAM_MANIFEST.md`:** row L +35 B (`seq_liveArpMul6/Phase/Tim`, `seq_liveArpRem`
  32-bit).
- **`MEMORY.md`:** the flash figure (731,780 B, headroom 21,884 B).
